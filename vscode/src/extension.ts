import * as vscode from 'vscode';
import * as cp from 'child_process';
import * as crypto from 'crypto';
import * as fs from 'fs';
import * as os from 'os';
import * as path from 'path';
import { buildCommand, listEnvs, parseGate, uploadCommand, uploadConfirm, uploadOutcome, validHost } from './gate';
import { debugConfig, diagHtml, nativeTestCommand, validTest } from './debug';
import { faceFiles, previewHtml, sampleFileScreen } from './preview';
import { simHtml, simStartUtc, simTz } from './sim';
import { sendRequests, storyboardHtml, storyboardRequests, storyDayUtc } from './storyboard';
import { screenEditorHtml } from './editor';
import { refusal, Wasm } from './screen';
import { featuresData, featuresHtml, Measured, measuredFrom, setEnvFeatures, validEntry } from './features';
import { AssetPart, assetPart, bytesOf, pixelHtml, sendAsset, uploadPrompt, videoArgs } from './pixel';
import { Adapter, adapterHtml, adapterProblem, deployArgs, relayRun } from './adapter';

// Integration tests (test/integration) drive the webviews through this: every panel goes out on `opened`, and each page
// with a script gets a first script that reports {type:'__ready'} once the page sets body[data-painted], {type:'__error'}
// on an uncaught error, and answers {type:'__test', click|key at sel} with {type:'__state', data: body.dataset}.
// It shares the page's acquireVsCodeApi (one per webview) and does nothing else.
const testHookJs = `(() => {
  if (typeof acquireVsCodeApi !== 'function') return;
  const api = acquireVsCodeApi(); globalThis.acquireVsCodeApi = () => api;
  const state = (type) => api.postMessage({ type, data: { ...document.body.dataset } });
  addEventListener('error', (e) => api.postMessage({ type: '__error', text: String(e.message) }));
  addEventListener('unhandledrejection', (e) => api.postMessage({ type: '__error', text: String(e.reason) }));
  addEventListener('message', (e) => {
    const m = e.data;
    if (m?.type !== '__test') return;
    const el = m.sel ? document.querySelector(m.sel) : null;
    if (m.sel && !el) { api.postMessage({ type: '__error', text: 'no element ' + m.sel }); return; }
    if (m.click) el.click();
    if (m.key) el.dispatchEvent(new KeyboardEvent('keydown', { key: m.key, bubbles: true }));
    setTimeout(() => state('__state'), 0);
  });
  const t = setInterval(() => { if (document.body?.dataset.painted) { clearInterval(t); state('__ready'); } }, 50);
})();`;
const withTestHook = (html: string) => html.replace(/<script nonce="([^"]+)"/, (s, n) => `<script nonce="${n}">${testHookJs}</script>\n${s}`);

export function activate(ctx: vscode.ExtensionContext) {
  const opened = new vscode.EventEmitter<{ id: string; panel: vscode.WebviewPanel }>();
  const show = (id: string, panel: vscode.WebviewPanel, html: string) => { panel.webview.html = withTestHook(html); opened.fire({ id, panel }); };
  const folder = vscode.workspace.workspaceFolders?.find(f => fs.existsSync(path.join(f.uri.fsPath, 'platformio.ini')));
  if (!folder) return { opened: opened.event };
  const root = folder.uri.fsPath;
  // The kit: this folder, or kit/ under it (a personal project with the kit as a submodule, docs/make/personal.md).
  // Kit files (boards, studio, scripts, relay, docs) come from it; platformio.ini, .pio and git are the folder's.
  const kit = fs.existsSync(path.resolve(root, 'boards')) ? root : path.join(root, 'kit');
  const kitRel = path.relative(root, kit);
  const ini = path.join(root, 'platformio.ini');
  const envs = () => listEnvs(fs.readFileSync(ini, 'utf8'), fs.readdirSync(path.join(kit, 'boards')));
  // pio lives in PlatformIO IDE's penv or ~/.local/bin (pipx); a VS Code started from the Dock may have neither on PATH.
  const PATH = [path.join(os.homedir(), '.platformio', 'penv', 'bin'), path.join(os.homedir(), '.local', 'bin'), process.env.PATH ?? ''].join(path.delimiter);

  let env = ctx.workspaceState.get<string>('smalltv.env') ?? envs()[0];
  const bar = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left);
  bar.command = 'smalltv.selectEnv';
  bar.tooltip = 'SmallTV: 보드(env) 고르기';
  const showEnv = () => { bar.text = `$(circuit-board) ${env ?? '보드 없음'}`; };
  showEnv(); bar.show();
  const diags = vscode.languages.createDiagnosticCollection('smalltv');
  const out = vscode.window.createOutputChannel('SmallTV');
  ctx.subscriptions.push(bar, diags, out);

  const pickedEnv = () => {
    if (env && envs().includes(env)) return env;
    vscode.window.showErrorMessage(`SmallTV: platformio.ini 에 env ${env} 가 없어요. 상태 표시줄에서 보드를 고르세요.`);
    return undefined;
  };

  // Shell task in the terminal; resolves with its exit code.
  const runTask = async (name: string, cmd: string, extraEnv: Record<string, string> = {}) => {
    const task = new vscode.Task({ type: 'smalltv', action: name }, folder, name, 'smalltv',
      new vscode.ShellExecution(cmd, { cwd: root, env: { PATH, ...extraEnv } }));
    task.presentationOptions = { reveal: vscode.TaskRevealKind.Always, panel: vscode.TaskPanelKind.Dedicated, clear: true };
    const run = await vscode.tasks.executeTask(task);
    return new Promise<number | undefined>(resolve => {
      const sub = vscode.tasks.onDidEndTaskProcess(ev => { if (ev.execution === run) { sub.dispose(); resolve(ev.exitCode); } });
      ctx.subscriptions.push(sub);
    });
  };

  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.selectEnv', async () => {
    const e = await vscode.window.showQuickPick(envs(), { placeHolder: '보드(env)' });
    if (!e) return;
    env = e; await ctx.workspaceState.update('smalltv.env', e); showEnv();
  }));

  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.build', () => {
    const e = pickedEnv();
    if (!e) return;
    const cmd = buildCommand(e, kitRel);
    out.show(true); out.appendLine(`$ ${cmd}`);
    diags.clear();
    return vscode.window.withProgress({ location: vscode.ProgressLocation.Notification, title: `SmallTV: 빌드 ${e}` }, () =>
      new Promise<void>(resolve => {
        let text = '';
        const p = cp.spawn('sh', ['-c', cmd], { cwd: root, env: { ...process.env, PATH } });
        const take = (b: Buffer) => { const s = b.toString(); text += s; out.append(s); };
        p.stdout.on('data', take); p.stderr.on('data', take);
        p.on('error', err => { out.appendLine(String(err)); });
        p.on('close', code => {
          const g = parseGate(text);
          const iniText = fs.readFileSync(ini, 'utf8').split(/\r?\n/);
          const line = Math.max(0, iniText.findIndex(l => l.startsWith(`[env:${e}]`)));
          const at = new vscode.Range(line, 0, line, iniText[line]?.length ?? 0);
          const list: vscode.Diagnostic[] = [];
          if (g.sizesLine) list.push(new vscode.Diagnostic(at, `${e} ${g.sizesLine}`, g.overBudget ? vscode.DiagnosticSeverity.Error : vscode.DiagnosticSeverity.Information));
          for (const f of g.fails) list.push(new vscode.Diagnostic(at, `${e} ${f}`, vscode.DiagnosticSeverity.Error));
          if (code !== 0 && !g.sizesLine) list.push(new vscode.Diagnostic(at, `${e}: pio run 실패 (exit ${code}), 출력 창 SmallTV 확인`, vscode.DiagnosticSeverity.Error));
          diags.set(vscode.Uri.file(ini), list);
          if (code === 0 && g.pass) vscode.window.showInformationMessage(`SmallTV: ${e} 빌드·게이트 통과. ${g.sizesLine ?? ''}`);
          else vscode.window.showErrorMessage(`SmallTV: ${e} 빌드 또는 게이트 실패 (문제 패널)`);
          resolve();
        });
      }));
  }));

  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.upload', async () => {
    const e = pickedEnv();
    if (!e) return;
    const cfg = vscode.workspace.getConfiguration('smalltv', folder.uri);
    const host = await vscode.window.showInputBox({
      prompt: `기기 주소 (${e} 기기의 IP 또는 호스트 이름)`, value: cfg.get<string>('host') ?? '',
      validateInput: v => validHost(v) ? undefined : 'IP 또는 호스트 이름(선택: :포트)',
    });
    if (!host) return;
    if (host !== cfg.get<string>('host')) await cfg.update('host', host, vscode.ConfigurationTarget.Workspace);
    let bytes: number | undefined;
    try { bytes = fs.statSync(path.join(root, '.pio', 'build', e, 'firmware.bin')).size; } catch { /* not built yet */ }
    if (await vscode.window.showWarningMessage(uploadConfirm(host, e, bytes), { modal: true }, '올리기') !== '올리기') return;
    // lan-update.sh exits 0 only when /api/diag fw_seq equals this commit time, so this is the new fw_seq.
    let seq = '?';
    try { seq = cp.execFileSync('git', ['log', '-1', '--no-show-signature', '--format=%ct'], { cwd: root }).toString().trim(); } catch { /* the script says why */ }
    // Board mismatch, dirty tree and the build all happen inside lan-update.sh (board check before the build).
    const code = await runTask(`업로드 ${e} → ${host}`, uploadCommand(e, host, kitRel));
    switch (uploadOutcome(code)) {
      case 'installed': vscode.window.showInformationMessage(`SmallTV: ${host} 설치됨, 새 fw_seq ${seq}`); break;
      case 'refused': vscode.window.showWarningMessage(`SmallTV: ${host} 가 거절했어요(4xx). 옛 펌웨어가 그대로 돌아요. 이유는 터미널의 upd_last 에 있어요.`); break;
      case 'noAnswer': vscode.window.showErrorMessage(`SmallTV: ${host} 가 90초 안에 답하지 않았어요. 전원을 빼지 마세요: 아직 복사 중일 수 있어요. 몇 분 뒤 /api/diag 를 확인하세요.`, { modal: true }); break;
      default: vscode.window.showErrorMessage(`SmallTV: 업로드 안 됨 (exit ${code}). 이유는 터미널 문구.`);
    }
  }));
  // env:native test under lldb: build one test with -O0 -g, then launch it with the editor's breakpoints.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.debugTest', async () => {
    if (!vscode.extensions.getExtension('ms-vscode.cpptools')) {
      const go = await vscode.window.showErrorMessage('SmallTV: 디버그에는 C/C++ 확장(ms-vscode.cpptools, lldb-mi 포함)이 필요해요. PlatformIO IDE 가 같이 설치해요.', '설치');
      if (go) vscode.commands.executeCommand('workbench.extensions.installExtension', 'ms-vscode.cpptools');
      return;
    }
    const tests = fs.readdirSync(path.join(kit, 'test'), { withFileTypes: true }).filter(d => d.isDirectory() && validTest(d.name)).map(d => d.name).sort();
    const t = await vscode.window.showQuickPick(tests, { placeHolder: 'env:native 테스트 (중단점은 편집기에서 먼저 거세요)' });
    if (!t) return;
    const code = await runTask(`디버그 빌드 ${t}`, nativeTestCommand(t));
    if (code !== 0) { vscode.window.showErrorMessage(`SmallTV: ${t} 빌드 실패 (exit ${code})`); return; }
    await vscode.debug.startDebugging(folder, debugConfig(root, t));
  }));

  // /api/diag as a table: from the device (and recorded by gate.sh judge into .gate/diag.tsv), or from a
  // saved JSON (gate.sh judge --from-file, which logs to .gate/diag-fromfile.tsv only).
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.diag', async () => {
    const cfg = vscode.workspace.getConfiguration('smalltv', folder.uri);
    const host = cfg.get<string>('host') ?? '';
    const src = await vscode.window.showQuickPick([
      ...(validHost(host) ? [{ label: `기기 ${host}`, id: 'host' }] : []),
      { label: '다른 기기 주소…', id: 'ask' }, { label: '저장된 diag JSON 파일…', id: 'file' }], { placeHolder: '/api/diag 를 어디서' });
    if (!src) return;
    let text: string, source: string, args: string[], env: NodeJS.ProcessEnv = { ...process.env, PATH };
    try {
      if (src.id === 'file') {
        const f = (await vscode.window.showOpenDialog({ filters: { JSON: ['json'] }, defaultUri: folder.uri }))?.[0];
        if (!f) return;
        text = fs.readFileSync(f.fsPath, 'utf8'); source = `파일 ${path.basename(f.fsPath)} (기기 판정 아님)`;
        args = ['judge', '--from-file', f.fsPath];
      } else {
        const h = src.id === 'host' ? host : await vscode.window.showInputBox({ prompt: '기기 주소', validateInput: v => validHost(v) ? undefined : 'IP 또는 호스트 이름(선택: :포트)' });
        if (!h) return;
        const r = await fetch(`http://${h}/api/diag`, { signal: AbortSignal.timeout(5000) });
        if (!r.ok) throw new Error(`HTTP ${r.status}`);
        text = await r.text(); source = `기기 ${h}`;
        args = ['judge']; env = { ...env, HOST: h };
      }
      const d = JSON.parse(text);
      if (typeof d !== 'object' || d === null || Array.isArray(d)) throw new Error('JSON 객체가 아니에요');
      // gate.sh judge asks the device too: async, so the extension host keeps running meanwhile.
      const j = await new Promise<string>(resolve => cp.execFile('sh', [path.join(kit, 'scripts', 'gate.sh'), ...args], { cwd: root, env, encoding: 'utf8', timeout: 15000 },
        (err, stdout, stderr) => resolve(`${stdout ?? ''}${stderr ?? ''}(exit ${err ? (typeof err.code === 'number' ? err.code : err.signal ?? 1) : 0})`)));
      const panel = vscode.window.createWebviewPanel('smalltv.diag', `SmallTV 진단 — ${source}`, vscode.ViewColumn.Active, {});
      show('diag', panel, diagHtml(d, source, j, panel.webview.cspSource, read('studio/ui.css')));
    } catch (e) {
      vscode.window.showErrorMessage(`SmallTV: /api/diag 를 못 읽음 (${e instanceof Error ? e.message : e})`);
    }
  }));
  // Four faces through the device renderer (studio/renderer.wasm, built by scripts/build_wasm.sh, not committed).
  // 파일 = the JSON in the active editor when there is one, else a sample screen.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.preview', async () => {
    const studio = vscode.Uri.file(path.join(kit, 'studio'));
    if (!fs.existsSync(path.join(kit, 'studio', 'renderer.wasm'))) {
      const code = await runTask('wasm 빌드', path.join(kitRel, 'scripts', 'build_wasm.sh'));
      if (code !== 0) { vscode.window.showErrorMessage(`SmallTV: scripts/build_wasm.sh 실패 (exit ${code}, zig 필요)`); return; }
    }
    const ed = vscode.window.activeTextEditor?.document;
    const mine = ed?.languageId === 'json' ? { name: `파일 (${path.basename(ed.fileName)})`, screen: ed.getText() } : { name: '파일 (예시)', screen: sampleFileScreen };
    const faces = [...faceFiles.map(([name, f]) => ({ name, screen: fs.readFileSync(path.join(kit, f), 'utf8') })), mine];
    const panel = vscode.window.createWebviewPanel('smalltv.preview', 'SmallTV 미리보기', vscode.ViewColumn.Beside,
      { enableScripts: true, localResourceRoots: [studio] });
    const now = new Date();
    show('preview', panel, previewHtml({
      wasmUri: panel.webview.asWebviewUri(vscode.Uri.joinPath(studio, 'renderer.wasm')).toString(), csp: panel.webview.cspSource,
      nonce: crypto.randomBytes(16).toString('base64'), faces,
      time: `${String(now.getHours()).padStart(2, '0')}:${String(now.getMinutes()).padStart(2, '0')}`, css: read('studio/ui.css'),
    }));
  }));

  // renderer.wasm with the simulator in it (scripts/build_wasm.sh), built when missing.
  const studioWasm = async () => {
    if (fs.existsSync(path.join(kit, 'studio', 'renderer.wasm'))) return true;
    const code = await runTask('wasm 빌드', path.join(kitRel, 'scripts', 'build_wasm.sh'));
    if (code !== 0) vscode.window.showErrorMessage(`SmallTV: scripts/build_wasm.sh 실패 (exit ${code}, zig 필요)`);
    return code === 0;
  };
  const read = (f: string) => fs.readFileSync(path.join(kit, f), 'utf8');

  // Virtual clock over lib/core (studio/sim_api.cpp): one synthetic aircraft, preview -> flight -> face, fast forward.
  // Saved screen = the JSON in the active editor when there is one, else docs/screens/clock.json.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.simulate', async () => {
    if (!await studioWasm()) return;
    const studio = vscode.Uri.file(path.join(kit, 'studio'));
    const ed = vscode.window.activeTextEditor?.document;
    const panel = vscode.window.createWebviewPanel('smalltv.sim', 'SmallTV 시뮬레이터', vscode.ViewColumn.Beside,
      { enableScripts: true, localResourceRoots: [studio] });
    show('sim', panel, simHtml({
      wasmUri: panel.webview.asWebviewUri(vscode.Uri.joinPath(studio, 'renderer.wasm')).toString(), csp: panel.webview.cspSource,
      nonce: crypto.randomBytes(16).toString('base64'),
      screen: ed?.languageId === 'json' ? ed.getText() : read('docs/screens/clock.json'),
      forecast: read('test/data/open-meteo-forecast.json'), near: read('studio/sim_near.json'), startUtc: simStartUtc, tz: simTz, css: read('studio/ui.css'),
    }));
  }));

  // Storyboard: the day as a bar from the simulator, settings and the saved screen out to the device on a confirm.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.storyboard', async () => {
    if (!await studioWasm()) return;
    const studio = vscode.Uri.file(path.join(kit, 'studio'));
    const ed = vscode.window.activeTextEditor?.document;
    const fileUri = ed?.languageId === 'json' ? ed.uri : undefined;
    const panel = vscode.window.createWebviewPanel('smalltv.storyboard', 'SmallTV 스토리보드', vscode.ViewColumn.Active,
      { enableScripts: true, localResourceRoots: [studio], retainContextWhenHidden: true });
    show('storyboard', panel, storyboardHtml({
      wasmUri: panel.webview.asWebviewUri(vscode.Uri.joinPath(studio, 'renderer.wasm')).toString(), csp: panel.webview.cspSource,
      nonce: crypto.randomBytes(16).toString('base64'),
      faces: { weather: read('docs/screens/chuva12.json'), clock: read('docs/screens/clock.json'), jelly: read('docs/screens/jelly.json'),
        file: ed?.languageId === 'json' ? ed.getText() : sampleFileScreen },
      forecast: read('test/data/open-meteo-forecast.json'), near: read('studio/sim_near.json'), dayUtc: storyDayUtc, tz: simTz, css: read('studio/ui.css'),
    }));
    panel.webview.onDidReceiveMessage(async (m) => {
      // Double-click on a face: its screen file in the screen editor (the file face = the JSON the storyboard came from).
      if (m?.type === 'editFace') {
        const f = ({ weather: 'docs/screens/chuva12.json', clock: 'docs/screens/clock.json', jelly: 'docs/screens/jelly.json' } as Record<string, string>)[m.id];
        const uri = f ? vscode.Uri.file(path.join(root, f)) : m.id === 'file' ? fileUri ?? (await vscode.window.showOpenDialog({ filters: { JSON: ['json'] }, defaultUri: vscode.Uri.file(path.join(kit, 'docs', 'screens')) }))?.[0] : undefined;
        if (uri) await vscode.commands.executeCommand('vscode.openWith', uri, 'smalltv.screenEditor', vscode.ViewColumn.Beside);
        return;
      }
      if (m?.type !== 'send') return;
      try {
        const reqs = storyboardRequests(m.sys, m.fileScreen);
        out.show(true);
        for (const r of reqs) out.appendLine(`(보낼 요청) ${r.method} ${r.path} ${r.type}\n${r.body}`);
        const host = vscode.workspace.getConfiguration('smalltv', folder.uri).get<string>('host') ?? '';
        if (!validHost(host)) { panel.webview.postMessage({ type: 'sent', text: '보내지 않음: smalltv.host 가 없어요. 요청은 출력 창 SmallTV 에 있어요.' }); return; }
        const go = await vscode.window.showWarningMessage(`SmallTV: 설정과 직접 만든 페이스를 ${host} 에 보내요(출력 창의 요청 ${reqs.length}개).`, { modal: true }, '보내기');
        const text = go ? (await sendRequests(host, reqs)).join('\n') : '보내지 않음(취소). 요청은 출력 창 SmallTV 에.';
        out.appendLine(text); panel.webview.postMessage({ type: 'sent', text });
      } catch (e) {
        panel.webview.postMessage({ type: 'sent', text: `보내지 않음: ${e instanceof Error ? e.message : e}` });
      }
    });
  }));

  // Screen editor: a custom editor over the JSON's TextDocument, so the text editor, ⌘Z and ⌘S stay VS Code's.
  // The page only sends text the device would take; the host checks again (schema + device parser in Node) before
  // it edits the document.
  const schemaText = () => read('docs/reference/screen.schema.json');
  let wasm: Wasm | undefined;
  const nodeWasm = async () => wasm ??= (await (globalThis as any).WebAssembly.instantiate(fs.readFileSync(path.join(kit, 'studio', 'renderer.wasm')), {})).instance.exports as unknown as Wasm;
  ctx.subscriptions.push(vscode.window.registerCustomEditorProvider('smalltv.screenEditor', {
    async resolveCustomTextEditor(doc, panel) {
      const studio = vscode.Uri.file(path.join(kit, 'studio'));
      panel.webview.options = { enableScripts: true, localResourceRoots: [studio] };
      if (!await studioWasm()) { panel.webview.html = 'renderer.wasm 없음: scripts/build_wasm.sh'; return; }
      show('screenEditor', panel, screenEditorHtml({
        wasmUri: panel.webview.asWebviewUri(vscode.Uri.joinPath(studio, 'renderer.wasm')).toString(), csp: panel.webview.cspSource,
        nonce: crypto.randomBytes(16).toString('base64'), schema: schemaText(), text: doc.getText(), name: path.basename(doc.fileName), css: read('studio/ui.css'),
      }));
      const post = () => panel.webview.postMessage({ type: 'doc', text: doc.getText(), dirty: doc.isDirty });
      const sub = vscode.workspace.onDidChangeTextDocument(e => { if (e.document === doc) post(); });
      const saved = vscode.workspace.onDidSaveTextDocument(d => { if (d === doc) post(); });
      panel.onDidDispose(() => { sub.dispose(); saved.dispose(); });
      panel.webview.onDidReceiveMessage(async (m) => {
        if (m?.type === 'save') { await doc.save(); return; }
        if (m?.type !== 'edit' || typeof m.text !== 'string') return;
        let why: string | null;
        try { why = refusal(await nodeWasm(), JSON.parse(schemaText()), JSON.parse(m.text)); } catch (e) { why = String(e); }
        if (why) { vscode.window.showErrorMessage(`SmallTV: 화면 파일을 안 바꿈 — ${why}`); post(); return; }
        const keepNl = doc.getText().endsWith('\n') ? '\n' : '';
        const edit = new vscode.WorkspaceEdit();
        edit.replace(doc.uri, new vscode.Range(0, 0, doc.lineCount, 0), m.text + keepNl);
        await vscode.workspace.applyEdit(edit);
      });
    },
  }, { webviewOptions: { retainContextWhenHidden: true } }));
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.screenEditor', async () => {
    const ed = vscode.window.activeTextEditor?.document;
    const uri = ed?.languageId === 'json' ? ed.uri
      : (await vscode.window.showOpenDialog({ filters: { JSON: ['json'] }, defaultUri: vscode.Uri.file(path.join(kit, 'docs', 'screens')), openLabel: '레이아웃 편집기로 열기' }))?.[0];
    if (uri) await vscode.commands.executeCommand('vscode.openWith', uri, 'smalltv.screenEditor');
  }));

  // Pixel editor: studio/pixel.html in a webview. Save = a .stv in the workspace, video = tools/video_frames.sh here,
  // upload = 「SmallTV: 그림 올리기」 with the page's bytes.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.pixelEditor', async () => {
    if (!await studioWasm()) return;
    const studio = vscode.Uri.file(path.join(kit, 'studio'));
    const panel = vscode.window.createWebviewPanel('smalltv.pixel', 'SmallTV 픽셀 편집기', vscode.ViewColumn.Active,
      { enableScripts: true, localResourceRoots: [studio], retainContextWhenHidden: true });
    show('pixel', panel, pixelHtml(read('studio/pixel.html'), {
      base: panel.webview.asWebviewUri(studio).toString(), csp: panel.webview.cspSource, nonce: crypto.randomBytes(16).toString('base64'),
    }));
    const say = (text: string, bad = false) => panel.webview.postMessage({ type: 'msg', text, bad });
    panel.webview.onDidReceiveMessage(async (m) => {
      const bytes = bytesOf(m?.bytes);
      try {
        if (m?.type === 'save' && bytes) {
          const uri = await vscode.window.showSaveDialog({ defaultUri: vscode.Uri.file(path.join(root, String(m.name))), filters: { SmallTV: ['stv'] } });
          if (!uri) return;
          await vscode.workspace.fs.writeFile(uri, bytes);
          say(`saved ${vscode.workspace.asRelativePath(uri)} (${bytes.length} B)`);
        } else if (m?.type === 'upload' && bytes && assetPart(`${m.part}.stv`)) {
          await vscode.commands.executeCommand('smalltv.uploadAsset', { part: m.part, bytes, file: `편집 중인 ${m.part}.stv` });
        } else if (m?.type === 'video') {
          const v = (await vscode.window.showOpenDialog({ defaultUri: folder.uri, filters: { 영상: ['mp4', 'mov', 'webm', 'mkv', 'avi', 'gif'] } }))?.[0];
          if (!v) { say(''); return; }
          const outPng = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'smalltv-video-')), path.basename(v.fsPath).replace(/\.[^.]*$/, '') + '.png');
          const r = cp.spawnSync('sh', videoArgs(v.fsPath, outPng, { fps: Number(m.fps) || 10 }), { cwd: root, env: { ...process.env, PATH: `/opt/homebrew/bin${path.delimiter}/usr/local/bin${path.delimiter}${PATH}` }, encoding: 'utf8', timeout: 120000 });
          out.appendLine(`${r.stdout ?? ''}${r.stderr ?? ''}`);
          if (r.status !== 0) { say(`video_frames.sh failed (exit ${r.status}): ${(r.stderr || '').trim()}`, true); return; }
          panel.webview.postMessage({ type: 'file', name: path.basename(outPng), bytes: new Uint8Array(fs.readFileSync(outPng)) });
          fs.rmSync(path.dirname(outPng), { recursive: true, force: true });
        }
      } catch (e) { say(String(e instanceof Error ? e.message : e), true); }
    });
  }));

  // Features in the picked env's image (custom_features in platformio.ini). 빌드해 보기 = this selection through
  // SMALLTV_FEATURES (tools/features.py), nothing saved; its gate.sh pre sizes replace the estimate.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.features', () => {
    const e = pickedEnv();
    if (!e) return;
    const key = `smalltv.featureSizes.${e}`;
    const extra: string[] = [];
    const data = () => featuresData(root, fs.readFileSync(ini, 'utf8'), e, extra, ctx.workspaceState.get<Measured>(key), kit);
    const panel = vscode.window.createWebviewPanel('smalltv.features', `SmallTV 기능 — ${e}`, vscode.ViewColumn.Active,
      { enableScripts: true, retainContextWhenHidden: true });
    show('features', panel, featuresHtml({ csp: panel.webview.cspSource, nonce: crypto.randomBytes(16).toString('base64'), css: read('studio/ui.css'), data: data() }));
    const say = (text: string, bad = false) => panel.webview.postMessage({ type: 'msg', text, bad });
    panel.webview.onDidReceiveMessage(async (m) => {
      try {
        const list: string[] = Array.isArray(m?.list) ? m.list.map(String) : [];
        if (m?.type === 'save') {
          const text = setEnvFeatures(fs.readFileSync(ini, 'utf8'), e, list);   // throws on a bad entry
          if (Array.isArray(m.over) && m.over.length) {
            const go = await vscode.window.showWarningMessage(`SmallTV: 이 선택은 한도를 넘어요 — ${m.over.join(', ')}. 그래도 저장하면 gate.sh pre 가 실패해요.`, { modal: true }, '그래도 저장');
            if (!go) return;
          }
          fs.writeFileSync(ini, text);
          panel.webview.postMessage({ type: 'data', data: data(), saved: true });
          say(`저장: [env:${e}] custom_features = ${list.join(', ') || '(없음)'}`);
        } else if (m?.type === 'addExternal') {
          const d = (await vscode.window.showOpenDialog({ canSelectFolders: true, canSelectFiles: false, defaultUri: vscode.Uri.file(path.dirname(root)), openLabel: '기능 디렉터리' }))?.[0];
          if (!d) return;
          let rel = path.relative(root, d.fsPath);
          if (!rel.includes('/')) rel = `./${rel}`;   // a bare name would mean features/<name>
          if (!validEntry(rel)) { say(`${rel}: 디렉터리 이름은 소문자로 시작하는 [a-z0-9_] 15자 이하, 경로에 쉼표·공백·따옴표 없이`, true); return; }
          extra.push(rel);
          panel.webview.postMessage({ type: 'data', data: data(), add: [rel] });
        } else if (m?.type === 'try') {
          if (list.some(x => !validEntry(x))) throw new Error('기능 항목이 잘못됐어요');
          const log = path.join(root, '.pio', 'features-try.gate');
          fs.rmSync(log, { force: true });
          const code = await runTask(`기능 빌드 ${e}`, `${buildCommand(e, kitRel)} | tee .pio/features-try.gate`, { SMALLTV_FEATURES: list.join(',') });
          const text = fs.existsSync(log) ? fs.readFileSync(log, 'utf8') : '';
          const got = measuredFrom(text, list, new Date().toLocaleTimeString('ko-KR', { hour: '2-digit', minute: '2-digit' }));
          if (got) await ctx.workspaceState.update(key, got);
          panel.webview.postMessage({ type: 'data', data: data() });
          say(got ? text.split('\n').filter(l => /^(sizes|first install|FAIL|.*pre: )/.test(l)).join('\n') : `pio run 실패 (exit ${code}) — 터미널 확인`, !got?.pass);
        }
      } catch (err) { say(String(err instanceof Error ? err.message : err), true); }
    });
  }));

  // A relay adapter (relay/adapters/<name>.json): try the request and the reshaping through relay/relay.py, see the
  // answer on the device's chart components, save; deploy the relay (relay/deploy.sh) only after a modal confirm.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.adapter', async () => {
    const dir = path.join(kit, 'relay', 'adapters');
    const have = fs.existsSync(dir) ? fs.readdirSync(dir).filter(f => f.endsWith('.json')).sort() : [];
    const pick = await vscode.window.showQuickPick(['+ 새 어댑터', ...have], { placeHolder: '어댑터 고르기 (relay/adapters/)' });
    if (!pick) return;
    let adapter: Adapter = { name: '', url: '', every: 300, limit: 30, out: {} };
    if (pick !== '+ 새 어댑터') adapter = JSON.parse(fs.readFileSync(path.join(dir, pick), 'utf8'));
    const cfg = vscode.workspace.getConfiguration('smalltv', folder.uri);
    let relayHost = cfg.get<string>('relayHost') || '';
    const panel = vscode.window.createWebviewPanel('smalltv.adapter', `SmallTV 어댑터 — ${adapter.name || '새'}`, vscode.ViewColumn.Active,
      { enableScripts: true, retainContextWhenHidden: true, localResourceRoots: [vscode.Uri.file(path.join(kit, 'studio'))] });
    const wasmUri = panel.webview.asWebviewUri(vscode.Uri.file(path.join(kit, 'studio', 'renderer.wasm'))).toString();
    show('adapter', panel, adapterHtml({ wasmUri, csp: panel.webview.cspSource, nonce: crypto.randomBytes(16).toString('base64'), css: read('studio/ui.css'),
      adapter, file: pick === '+ 새 어댑터' ? '저장 전' : `relay/adapters/${pick}`, relayHost }));
    const say = (text: string, bad = false) => panel.webview.postMessage({ type: 'msg', text, bad });
    panel.webview.onDidReceiveMessage(async (m) => {
      try {
        if (m?.type === 'try') {
          const r = relayRun(kit, 'try', m.adapter);
          panel.webview.postMessage(r.error ? { type: 'tried', status: r.error } : { type: 'tried', ...r });
        } else if (m?.type === 'transform') {
          panel.webview.postMessage({ type: 'out', ...relayRun(kit, 'transform', { adapter: m.adapter, raw: m.raw }) });
        } else if (m?.type === 'save') {
          const why = adapterProblem(m.adapter);
          if (why) { say(`저장 안 함: ${why}`, true); return; }
          const file = path.join(dir, `${m.adapter.name}.json`);
          if (fs.existsSync(file) && `${m.adapter.name}.json` !== pick) {
            const go = await vscode.window.showWarningMessage(`SmallTV: relay/adapters/${m.adapter.name}.json 이 이미 있어요. 덮어쓸까요?`, { modal: true }, '덮어쓰기');
            if (!go) return;
          }
          fs.mkdirSync(dir, { recursive: true });
          fs.writeFileSync(file, JSON.stringify(m.adapter, null, 2) + '\n');
          say(`저장: relay/adapters/${m.adapter.name}.json — 기기에 보이려면 중계로 배포하고 화면 파일에 src "${m.adapter.name}"`);
        } else if (m?.type === 'deploy') {
          if (!relayHost) {
            relayHost = (await vscode.window.showInputBox({ prompt: '중계를 돌릴 리눅스(systemd) 호스트의 ssh 이름', placeHolder: 'ssh 별칭 또는 user@host' }))?.trim() || '';
            if (!relayHost) return;
            await cfg.update('relayHost', relayHost, vscode.ConfigurationTarget.Workspace);
          }
          const args = deployArgs(kit, relayHost);
          const go = await vscode.window.showWarningMessage(`SmallTV: ${relayHost} 에 relay/relay.py 와 어댑터 ${have.length}개 이상을 scp 로 복사하고 ssh 로 install.sh(systemd 사용자 서비스 재시작)를 돌려요. secrets.env 는 보내지 않아요(그쪽에서 손으로).`, { modal: true }, '배포');
          if (!go) return;
          const code = await runTask(`중계 배포 ${relayHost}`, args.map(a => `'${a.replace(/'/g, "'\\''")}'`).join(' '));
          say(code === 0 ? `배포 끝: ${relayHost}` : `배포 실패 (exit ${code}) — 터미널 확인`, code !== 0);
        }
      } catch (err) { say(String(err instanceof Error ? err.message : err), true); }
    });
  }));

  // A .stv to the device at smalltv.host (POST /api/asset), only after a modal confirm naming device, file and size.
  // From the pixel editor: its bytes; from the palette: a .stv picked in the workspace.
  ctx.subscriptions.push(vscode.commands.registerCommand('smalltv.uploadAsset', async (a?: { part: AssetPart; bytes: Uint8Array; file: string }) => {
    const host = vscode.workspace.getConfiguration('smalltv', folder.uri).get<string>('host') ?? '';
    if (!validHost(host)) { vscode.window.showErrorMessage('SmallTV: smalltv.host 가 없다(「SmallTV: 업로드」 가 적거나 설정에서).'); return; }
    if (!a) {
      const f = (await vscode.window.showOpenDialog({ defaultUri: folder.uri, filters: { SmallTV: ['stv'] }, openLabel: '올리기' }))?.[0];
      if (!f) return;
      const part = assetPart(f.fsPath) ?? (await vscode.window.showQuickPick(['companion', 'picture'], { placeHolder: '기기에서 이 파일은' })) as AssetPart | undefined;
      if (!part) return;
      a = { part, bytes: fs.readFileSync(f.fsPath), file: vscode.workspace.asRelativePath(f) };
    }
    const go = await vscode.window.showWarningMessage(uploadPrompt(host, a.file, a.part, a.bytes.length), { modal: true }, '올리기');
    if (!go) return;
    try {
      const r = await sendAsset(host, a.part, a.bytes);
      out.appendLine(r.text);
      if (r.ok) vscode.window.showInformationMessage(`SmallTV: ${host} 에 ${a.part}.stv 올림`);
      else vscode.window.showErrorMessage(`SmallTV: ${host} 가 거절했다 — ${r.text}`);
    } catch (e) {
      vscode.window.showErrorMessage(`SmallTV: ${host} 에 못 보냄 (${e instanceof Error ? e.message : e})`);
    }
  }));
  return { opened: opened.event };
}

export function deactivate() {}
