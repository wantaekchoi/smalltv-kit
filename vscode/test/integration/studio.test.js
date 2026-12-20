// Integration tests in a real VS Code (npm run test:integration, .vscode-test.mjs): the kit folder is the workspace,
// webview pages report through the extension's test hook (src/extension.ts testHookJs). Nothing leaves the machine:
// prompts are stubbed to cancel, tasks are swapped for `exit 3`, the device is a local HTTP server.
const assert = require('node:assert');
const cp = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { EventEmitter } = require('node:events');
const vscode = require('vscode');
const out = (m) => require(path.join(__dirname, '..', '..', 'out', m));

const root = vscode.workspace.workspaceFolders[0].uri.fsPath;
const ini = path.join(root, 'platformio.ini');
const pkg = require('../../package.json');
let api, server, port, hits = [];
const restore = [];
const stub = (obj, key, fn) => { const orig = obj[key]; obj[key] = fn; restore.push(() => { obj[key] = orig; }); return orig; };
const cfg = () => vscode.workspace.getConfiguration('smalltv', vscode.Uri.file(root));
const settings = path.join(root, '.vscode', 'settings.json');
const hadVscodeDir = fs.existsSync(path.dirname(settings));
const settingsBefore = fs.existsSync(settings) ? fs.readFileSync(settings, 'utf8') : null;

// The next panel the extension opens with this id, with its messages collected from the start.
function nextPanel(id) {
  return new Promise((resolve) => {
    const sub = api.opened((e) => {
      if (e.id !== id) return;
      sub.dispose();
      const box = { msgs: [], seen: 0, wake: [] };
      e.panel.webview.onDidReceiveMessage((m) => { box.msgs.push(m); box.wake.splice(0).forEach((f) => f()); });
      box.next = (type, ms = 30000) => new Promise((res, rej) => {
        const timer = setTimeout(() => rej(new Error(`${id}: no ${type} in ${ms} ms, got ${JSON.stringify(box.msgs.map((m) => m.type))}`)), ms);
        const look = () => {
          while (box.seen < box.msgs.length) {
            const m = box.msgs[box.seen++];
            if (m.type === '__error') { clearTimeout(timer); return rej(new Error(`${id} webview: ${m.text}`)); }
            if (m.type === type) { clearTimeout(timer); return res(m); }
          }
          box.wake.push(look);
        };
        look();
      });
      box.test = (m = {}) => { e.panel.webview.postMessage({ type: '__test', ...m }); return box.next('__state'); };
      resolve({ panel: e.panel, box });
    });
  });
}
const until = async (f, ms = 10000) => { const end = Date.now() + ms; while (!f()) { if (Date.now() > end) throw new Error('timed out: ' + f); await new Promise((r) => setTimeout(r, 50)); } };
const changed = (doc) => new Promise((r) => { const s = vscode.workspace.onDidChangeTextDocument((e) => { if (e.document === doc) { s.dispose(); r(); } }); });
const saved = (doc) => new Promise((r) => { const s = vscode.workspace.onDidSaveTextDocument((d) => { if (d === doc) { s.dispose(); r(); } }); });
// tasks.executeTask that records the task and runs `exit 3` in its place (no pio, no ssh).
function fakeTasks() {
  const ran = [];
  const orig = stub(vscode.tasks, 'executeTask', (t) => {
    ran.push(t);
    return orig(new vscode.Task(t.definition, t.scope, t.name, t.source, new vscode.ShellExecution('exit 3')));
  });
  return ran;
}
function prompts(key, answer) {
  const got = [];
  stub(vscode.window, key, async (...a) => { got.push(a); return typeof answer === 'function' ? answer(...a) : answer; });
  return got;
}

before(async () => {
  const ext = vscode.extensions.getExtension(`${pkg.publisher}.${pkg.name}`);
  api = await ext.activate();
  // The fake device runs in its own process: smalltv.diag runs gate.sh judge with spawnSync, which blocks this one.
  const code = `const http = require('http'), fs = require('fs');
    const s = http.createServer((req, res) => { console.log('HIT ' + req.method + ' ' + req.url);
      if (req.url === '/api/diag') { res.setHeader('content-type', 'application/json'); res.end(fs.readFileSync(process.argv[1])); }
      else { res.statusCode = 404; res.end(); } });
    s.listen(0, '127.0.0.1', () => console.log('PORT ' + s.address().port));`;
  server = cp.spawn(process.execPath, ['-e', code, path.join(__dirname, '..', 'diag-sample.json')], { env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' } });
  let buf = '';
  server.stdout.on('data', (b) => {
    buf += b; const ls = buf.split('\n'); buf = ls.pop();
    for (const l of ls) { if (l.startsWith('PORT ')) port = +l.slice(5); if (l.startsWith('HIT ')) hits.push(l.slice(4)); }
  });
  await until(() => port);
  await cfg().update('host', `127.0.0.1:${port}`, vscode.ConfigurationTarget.Workspace);
});
afterEach(async () => {
  while (restore.length) restore.pop()();
  await vscode.commands.executeCommand('workbench.action.closeAllEditors');
});
after(async () => {
  server.kill();
  if (settingsBefore !== null) fs.writeFileSync(settings, settingsBefore);
  else if (!hadVscodeDir) fs.rmSync(path.dirname(settings), { recursive: true, force: true });
});

describe('활성화', () => {
  it('kit 폴더에서 켜지고 package.json 명령 13개가 다 등록된다', async () => {
    assert.ok(api && typeof api.opened === 'function');
    const want = pkg.contributes.commands.map((c) => c.command);
    assert.strictEqual(want.length, 13);
    const have = new Set(await vscode.commands.getCommands(true));
    assert.deepStrictEqual(want.filter((c) => !have.has(c)), []);
  });
});

describe('웹뷰가 오류 없이 뜨고 ready 를 보낸다', () => {
  for (const [cmd, id] of [['smalltv.preview', 'preview'], ['smalltv.simulate', 'sim'], ['smalltv.storyboard', 'storyboard'], ['smalltv.pixelEditor', 'pixel'], ['smalltv.features', 'features']]) {
    it(cmd, async () => {
      const p = nextPanel(id);
      await vscode.commands.executeCommand(cmd);
      const { box } = await p;
      const r = await box.next('__ready');
      assert.strictEqual(r.data.painted, '1');
    });
  }
  it('smalltv.adapter (btc.json)', async () => {
    prompts('showQuickPick', 'btc.json');
    const p = nextPanel('adapter');
    await vscode.commands.executeCommand('smalltv.adapter');
    await (await p).box.next('__ready');
  });
  it('smalltv.screenEditor (파일 고르기 → 커스텀 편집기)', async () => {
    const f = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'smalltv-it-')), 'pick.json');
    fs.copyFileSync(path.join(root, 'docs', 'screens', 'clock.json'), f);
    prompts('showOpenDialog', [vscode.Uri.file(f)]);
    const p = nextPanel('screenEditor');
    await vscode.commands.executeCommand('smalltv.screenEditor');
    const r = await (await p).box.next('__ready');
    assert.strictEqual(r.data.text, fs.readFileSync(f, 'utf8'));
  });
  it('smalltv.diag: smalltv.host = 가짜 기기 → 표가 채워진다', async () => {
    prompts('showQuickPick', async (items) => (await items)[0]);
    hits = [];
    const p = nextPanel('diag');
    await vscode.commands.executeCommand('smalltv.diag');
    const { panel } = await p;
    const html = panel.webview.html;
    assert.match(html, /geekmagic_ultra/);
    assert.match(html, /Power On/);
    assert.match(html, /recorded:/);   // gate.sh judge read the same fake device (into GATE_LOG, .vscode-test.mjs)
    await until(() => hits.filter((h) => h === 'GET /api/diag').length >= 2);   // the extension, then gate.sh's curl
  });
});

describe('레이아웃 편집기', () => {
  it('놓기 → 문서 변경 → undo → 텍스트 변경이 웹뷰로 → 저장한 JSON 이 스키마·파서 통과', async () => {
    const f = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'smalltv-it-')), 'edit.json');
    const orig = fs.readFileSync(path.join(root, 'docs', 'screens', 'clock.json'), 'utf8');
    fs.writeFileSync(f, orig);
    const uri = vscode.Uri.file(f);
    const p = nextPanel('screenEditor');
    await vscode.commands.executeCommand('vscode.openWith', uri, 'smalltv.screenEditor');
    const { box } = await p;
    await box.next('__ready');
    const doc = await vscode.workspace.openTextDocument(uri);
    const n0 = JSON.parse(doc.getText()).items.length;

    // 놓기: Enter on a palette entry drops it at the centre (the page's own drop path), the host edits the document.
    let ch = changed(doc);
    await box.test({ sel: '.comp:not(.off)', key: 'Enter' });
    await ch;
    assert.strictEqual(JSON.parse(doc.getText()).items.length, n0 + 1);
    assert.ok(doc.isDirty);

    // undo (VS Code's, on the TextDocument) brings the file text back, and the page follows.
    ch = changed(doc);
    await vscode.commands.executeCommand('undo');
    await ch;
    assert.strictEqual(doc.getText(), orig);
    assert.strictEqual((await box.test()).data.text, orig);

    // The text changes elsewhere (text editor): the page shows the new state.
    const next = JSON.stringify({ ...JSON.parse(orig), bg: '#102030' });
    const edit = new vscode.WorkspaceEdit();
    edit.replace(uri, new vscode.Range(0, 0, doc.lineCount, 0), next);
    await vscode.workspace.applyEdit(edit);
    assert.strictEqual((await box.test()).data.text, next);

    // Drop again and save with the page's button: the file on disk passes the schema and the device parser (wasm).
    ch = changed(doc);
    await box.test({ sel: '.comp:not(.off)', key: 'Enter' });
    await ch;
    const sv = saved(doc);
    await box.test({ sel: '#save', click: true });
    await sv;
    const disk = JSON.parse(fs.readFileSync(f, 'utf8'));
    assert.strictEqual(disk.items.length, n0 + 1);
    assert.strictEqual(disk.bg, '#102030');
    const w = (await WebAssembly.instantiate(fs.readFileSync(path.join(root, 'studio', 'renderer.wasm')), {})).instance.exports;
    assert.strictEqual(out('screen.js').refusal(w, JSON.parse(fs.readFileSync(path.join(root, 'docs', 'reference', 'screen.schema.json'), 'utf8')), disk), null);
  });
});

describe('기능 고르기', () => {
  it('체크 해제 → 저장 → platformio.ini 변경 → 다시 켜고 저장 → 원래 텍스트', async () => {
    const before = fs.readFileSync(ini, 'utf8');
    try {
      const env = out('gate.js').listEnvs(before, fs.readdirSync(path.join(root, 'boards')))[0];
      const fs0 = out('features.js').featuresData(root, before, env).features;
      const on = fs0.filter((x) => x.checked);
      const leaf = on.find((x) => !on.some((y) => y.needs.includes(x.name)));   // nothing switched on needs it
      assert.ok(leaf, 'a checked feature nothing else needs');
      prompts('showWarningMessage', '그래도 저장');
      const p = nextPanel('features');
      await vscode.commands.executeCommand('smalltv.features');
      const { box } = await p;
      await box.next('__ready');
      await box.test({ sel: `#f_${leaf.name}`, click: true });
      await box.test({ sel: '#save', click: true });
      await until(() => fs.readFileSync(ini, 'utf8') !== before);
      const offData = out('features.js').featuresData(root, fs.readFileSync(ini, 'utf8'), env).features;
      assert.strictEqual(offData.find((x) => x.name === leaf.name).checked, false);
      await box.test({ sel: `#f_${leaf.name}`, click: true });
      await box.test({ sel: '#save', click: true });
      await until(() => fs.readFileSync(ini, 'utf8') === before);
    } finally {
      fs.writeFileSync(ini, before);
    }
  });
});

describe('기기로 보내는 명령은 확인에서 멈춘다(취소)', () => {
  it('smalltv.upload: 기기 주소 입력창에서 취소 → task 없음', async () => {
    const ran = fakeTasks();
    const asked = prompts('showInputBox', undefined);
    await vscode.commands.executeCommand('smalltv.upload');
    assert.strictEqual(asked.length, 1);
    assert.match(asked[0][0].prompt, /기기 주소/);
    assert.deepStrictEqual(ran, []);
  });
  it('smalltv.upload: 주소 다음 확인창(모달: 기기·보드·이미지)에서 취소 → task 없음', async () => {
    const ran = fakeTasks();
    prompts('showInputBox', (o) => o.value);   // the saved smalltv.host, unchanged
    const asked = prompts('showWarningMessage', undefined);
    await vscode.commands.executeCommand('smalltv.upload');
    assert.strictEqual(asked.length, 1);
    assert.match(asked[0][0], /기기 127\.0\.0\.1:\d+ 에 .* 펌웨어를 올려요\. 보드 /);
    assert.deepStrictEqual(asked[0][1], { modal: true });
    assert.deepStrictEqual(ran, []);
  });
  it('smalltv.uploadAsset: 확인창(모달)에서 취소 → POST 없음', async () => {
    const asked = prompts('showWarningMessage', undefined);
    hits = [];
    const bytes = new Uint8Array([1, 2, 3]);
    await vscode.commands.executeCommand('smalltv.uploadAsset', { part: 'picture', bytes, file: 'it.stv' });
    assert.strictEqual(asked.length, 1);
    assert.strictEqual(asked[0][0], out('pixel.js').uploadPrompt(`127.0.0.1:${port}`, 'it.stv', 'picture', 3));
    assert.deepStrictEqual(asked[0][1], { modal: true });
    await new Promise((r) => setTimeout(r, 300));
    assert.deepStrictEqual(hits, []);
  });
  it('smalltv.adapter 중계로 배포: 확인창(모달)에서 취소 → task 없음', async () => {
    await cfg().update('relayHost', 'relay-test.invalid', vscode.ConfigurationTarget.Workspace);
    try {
      const ran = fakeTasks();
      prompts('showQuickPick', 'btc.json');
      let asked; const askedP = new Promise((r) => { asked = r; });
      stub(vscode.window, 'showWarningMessage', async (...a) => { asked(a); return undefined; });
      const p = nextPanel('adapter');
      await vscode.commands.executeCommand('smalltv.adapter');
      const { box } = await p;
      await box.next('__ready');
      await box.test({ sel: '#deploy', click: true });
      const a = await askedP;
      assert.match(a[0], /relay-test\.invalid/);
      assert.deepStrictEqual(a[1], { modal: true });
      await new Promise((r) => setTimeout(r, 200));
      assert.deepStrictEqual(ran, []);
    } finally {
      await cfg().update('relayHost', undefined, vscode.ConfigurationTarget.Workspace);
    }
  });
});

describe('빌드·디버그 (pio 는 돌리지 않는다)', () => {
  it('smalltv.build: pio run + gate.sh pre 를 띄우고, 실패면 platformio.ini 에 진단', async () => {
    const env = out('gate.js').listEnvs(fs.readFileSync(ini, 'utf8'), fs.readdirSync(path.join(root, 'boards')))[0];
    const spawned = [];
    const spawn = stub(cp, 'spawn', (...a) => {
      if (a[0] !== 'sh') return spawn(...a);   // the built-in git extension shares this process
      spawned.push(a);
      const p = new EventEmitter(); p.stdout = new EventEmitter(); p.stderr = new EventEmitter();
      setTimeout(() => { p.stdout.emit('data', Buffer.from('fake pio\n')); p.emit('close', 1); }, 10);
      return p;
    });
    const errs = prompts('showErrorMessage', undefined);
    await vscode.commands.executeCommand('smalltv.build');
    assert.strictEqual(spawned.length, 1);
    assert.deepStrictEqual(spawned[0].slice(0, 2), ['sh', ['-c', out('gate.js').buildCommand(env)]]);
    const d = vscode.languages.getDiagnostics(vscode.Uri.file(ini));
    assert.ok(d.some((x) => /pio run 실패 \(exit 1\)/.test(x.message)), JSON.stringify(d.map((x) => x.message)));
    assert.match(errs[0][0], /빌드 또는 게이트 실패/);
  });
  it('smalltv.debugTest: 디버그 빌드 task 를 만든다(대신 exit 3) → 실패 알림, 디버거는 안 띄움', async () => {
    const getExt = stub(vscode.extensions, 'getExtension', (id) => id === 'ms-vscode.cpptools' ? { id } : getExt(id));
    prompts('showQuickPick', async (items) => (await items)[0]);
    const ran = fakeTasks();
    const errs = prompts('showErrorMessage', undefined);
    const dbg = []; stub(vscode.debug, 'startDebugging', async (...a) => { dbg.push(a); return true; });
    await vscode.commands.executeCommand('smalltv.debugTest');
    assert.strictEqual(ran.length, 1);
    const t = ran[0].name.replace('디버그 빌드 ', '');
    assert.strictEqual(ran[0].execution.commandLine, out('debug.js').nativeTestCommand(t));
    assert.match(errs[0][0], new RegExp(`${t} 빌드 실패 \\(exit 3\\)`));
    assert.deepStrictEqual(dbg, []);
  });
});
