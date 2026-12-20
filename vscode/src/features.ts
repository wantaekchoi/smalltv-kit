// 「SmallTV: 기능 고르기」 (spec 10, docs/adr/0005-feature-modules.md): the features in an env's image, as checkboxes.
// The list is an env's custom_features in platformio.ini (the one place the ADR gives it); an env without its own line
// inherits [kit]'s through extends. Sizes: the ADR's 「구현 기록」 tables (scripts/boundary.sh --builds, geekmagic_ultra)
// until a 「빌드해 보기」 measures the selection. No vscode import: node:test and webview_pages.mjs load it from out/.
import * as fs from 'fs';
import * as path from 'path';

export interface Cost { bin: number; ram: number }
export interface Sizes { bin: number; ram: number }
export interface FeatureRow { entry: string; name: string; desc: string; needs: string[]; face?: string; external: boolean; missing: boolean; checked: boolean; cost?: Cost }
export interface Limit { label: string; key: 'bin' | 'ram'; max: number }
export interface Measured { list: string[]; sizes: Sizes; first?: number; pass: boolean; when: string }
export interface FeaturesData { env: string; own: boolean; kit: string[]; features: FeatureRow[]; base?: Sizes; limits: Limit[]; measured?: Measured }

// ---- platformio.ini -------------------------------------------------------------------------------------------------
const lines = (t: string) => t.split(/\r?\n/);
const header = (l: string) => l.match(/^\[([^\]]+)\]/)?.[1];

// [start, end) lines of a section's body, the header excluded.
function section(ls: string[], name: string): [number, number] | undefined {
  const h = ls.findIndex(l => header(l) === name);
  if (h < 0) return undefined;
  let e = h + 1;
  while (e < ls.length && header(ls[e]) === undefined) e++;
  return [h + 1, e];
}

// [first, end) lines of `key = value` in a section, continuation lines (indented) included.
function keyLines(ls: string[], sec: [number, number], key: string): [number, number] | undefined {
  for (let i = sec[0]; i < sec[1]; i++) {
    if (!new RegExp(`^${key}\\s*=`).test(ls[i])) continue;
    let e = i + 1;
    while (e < sec[1] && /^\s+\S/.test(ls[e]) && !/^\s*;/.test(ls[e])) e++;
    return [i, e];
  }
  return undefined;
}

function rawValue(ls: string[], name: string, key: string): string | undefined {
  const sec = section(ls, name);
  if (!sec) return undefined;
  const k = keyLines(ls, sec, key);
  if (k) return ls.slice(k[0], k[1]).join('\n').replace(/^[^=]*=/, '').replace(/\s;.*$/gm, '')
    .replace(/\$\{([^.}]+)\.([^}]+)\}/g, (m, s, kk) => s === 'this' ? m : rawValue(ls, s, kk) ?? '');
  return inherited(ls, name, key);
}

// What a section gets for a key from what it extends (PlatformIO: extends = a section, first one with the key wins).
function inherited(ls: string[], name: string, key: string): string | undefined {
  const sec = section(ls, name);
  const ext = sec && keyLines(ls, sec, 'extends');
  if (!ext) return undefined;
  for (const s of ls[ext[0]].replace(/^[^=]*=/, '').replace(/\s;.*$/, '').split(',').map(x => x.trim()).filter(Boolean)) {
    const v = rawValue(ls, s, key);
    if (v !== undefined) return v;
  }
  return undefined;
}

export const entries = (raw: string | undefined) => (raw ?? '').split(/[,\n]/).map(e => e.trim()).filter(Boolean);

export function envFeatures(ini: string, env: string): { list: string[]; own: boolean } {
  const ls = lines(ini);
  const sec = section(ls, `env:${env}`);
  if (!sec) throw new Error(`platformio.ini 에 [env:${env}] 가 없어요`);
  return { list: entries(rawValue(ls, `env:${env}`, 'custom_features')), own: !!keyLines(ls, sec, 'custom_features') };
}

// An entry goes into an ini line and SMALLTV_FEATURES: a name or a path, nothing that splits or comments the list.
export const validEntry = (e: string) => /^[^,;\s'"$`\\]+$/.test(e) && /^[a-z][a-z0-9_]{0,14}$/.test(path.basename(e));

// The ini with the env's custom_features set to list. The same list as it inherits = no line of its own (so checking a
// box back gives the file it was).
export function setEnvFeatures(ini: string, env: string, list: string[]): string {
  const bad = list.find(e => !validEntry(e));
  if (bad !== undefined) throw new Error(`기능 항목 ${JSON.stringify(bad)}: 이름(features/<이름>) 또는 경로, 쉼표·공백·따옴표 없이`);
  const eol = ini.includes('\r\n') ? '\r\n' : '\n';
  const ls = lines(ini);
  const sec = section(ls, `env:${env}`);
  if (!sec) throw new Error(`platformio.ini 에 [env:${env}] 가 없어요`);
  const own = keyLines(ls, sec, 'custom_features');
  const from = inherited(ls, `env:${env}`, 'custom_features');
  // The same set as inherited = inherit (the panel lists a re-checked feature last, the build keeps the inherited order).
  const same = from !== undefined && [...entries(from)].sort().join(',') === [...list].sort().join(',');
  const line = same ? [] : [`custom_features = ${list.join(', ')}`];
  if (own) ls.splice(own[0], own[1] - own[0], ...line);
  else if (line.length) {
    let at = sec[1];
    while (at > sec[0] && /^\s*(;.*)?$/.test(ls[at - 1])) at--;   // after its last key, before the next section's comments
    ls.splice(at, 0, ...line);
  }
  return ls.join(eol);
}

// ---- what the page shows -------------------------------------------------------------------------------------------
// feature.json keys this page reads (tools/features.py reads the others): "desc" one line, "needs" [names].
function meta(dir: string): { desc?: string; needs?: string[]; face?: string } {
  try { return JSON.parse(fs.readFileSync(path.join(dir, 'feature.json'), 'utf8')); } catch { return {}; }
}

// The ADR's F2 table rows "| weather | 482592 (−10096) | 46988 (−644) | …" = what dropping one costs; the step table's
// last "| 7 `…` | bin | ram |" row = the default build those were measured against.
export function adrSizes(adr: string): { base?: Sizes; cost: Record<string, Cost> } {
  const cost: Record<string, Cost> = {};
  let base: Sizes | undefined;
  for (const l of lines(adr)) {
    const m = l.match(/^\| ([a-z][a-z0-9_]*) \| \d+ \(([−+-]?\d+)\) \| \d+ \(([−+-]?\d+)\) \|/);
    if (m) { cost[m[1]] = { bin: 0 - Number(m[2].replace('−', '-')) || 0, ram: 0 - Number(m[3].replace('−', '-')) || 0 }; continue; }
    const b = l.match(/^\| \d+ `[0-9a-f]+`[^|]*\| (\d+) \| (\d+) \|$/);
    if (b) base = { bin: +b[1], ram: +b[2] };
  }
  return { base, cost };
}

const num = (s: string | undefined) => s === undefined ? undefined : Number(s);
const boardConst = (root: string, board: string, k: string) =>
  num(fs.readFileSync(path.join(root, 'boards', board, 'board.h'), 'utf8').match(new RegExp(`^\\s*static constexpr uint32_t ${k}\\s*=\\s*(0x[0-9A-Fa-f]+|\\d+)\\s*;`, 'm'))?.[1]);

// gate.sh pre's budgets: bin = the env's board kBinMax, RAM = DATA_MAX, and for a first-install env (<board>-first) the
// board's kFirstInstallMax (the seller firmware stages the image below its own FS). An update image has no such cap.
export function limits(root: string, env: string): Limit[] {
  const board = env.split('-')[0];
  const out: Limit[] = [];
  const bin = boardConst(root, board, 'kBinMax');
  if (bin) out.push({ label: `펌웨어 bin (${board} 한도)`, key: 'bin', max: bin });
  const ram = num(fs.readFileSync(path.join(root, 'scripts', 'gate.sh'), 'utf8').match(/DATA_MAX="\$\{DATA_MAX:-(\d+)\}"/)?.[1]);
  if (ram) out.push({ label: 'RAM data+rodata+bss', key: 'ram', max: ram });
  const first = env.endsWith('-first') ? boardConst(root, board, 'kFirstInstallMax') : undefined;
  if (first) out.push({ label: `${board} 첫 설치 한도 (순정·옛 배치에서 처음)`, key: 'bin', max: first });
  return out;
}

// Rows in the order a saved list keeps: the env's list, the rest of [kit]'s, the other kit features/ directories
// (a new one shows up by itself), then paths added in this panel.
// kitDir: the kit's directory (root itself, or a submodule under a personal project); a "/" entry is relative to root.
export function featuresData(root: string, ini: string, env: string, extra: string[] = [], measured?: Measured, kitDir = root): FeaturesData {
  const { list, own } = envFeatures(ini, env);
  const kit = entries(rawValue(lines(ini), 'kit', 'custom_features'));
  const dirs = fs.readdirSync(path.join(kitDir, 'features'), { withFileTypes: true }).filter(d => d.isDirectory()).map(d => d.name).sort();
  let adr = '';
  try { adr = fs.readFileSync(path.join(kitDir, 'docs', 'adr', '0005-feature-modules.md'), 'utf8'); } catch { /* no sizes then */ }
  const { base, cost } = adrSizes(adr);
  const rows: FeatureRow[] = [];
  for (const entry of [...list, ...kit, ...dirs, ...extra]) {
    const external = entry.includes('/');
    const name = path.basename(entry);
    if (rows.some(r => r.name === name)) continue;
    const dir = external ? path.resolve(root, entry) : path.join(kitDir, 'features', entry);
    const m = meta(dir);
    rows.push({ entry, name, desc: m.desc ?? '', needs: Array.isArray(m.needs) ? m.needs : [], face: m.face, external,
      missing: !fs.existsSync(dir), checked: list.includes(entry), cost: external ? undefined : cost[name] });
  }
  return { env, own, kit, features: rows, base, limits: limits(kitDir, env), measured };
}

// gate.sh pre output -> the sizes the table shows (null when the build did not get that far).
export function measuredFrom(out: string, list: string[], when: string): Measured | undefined {
  const s = out.match(/data\+rodata\+bss=(\d+)\/\d+ bin=(\d+)\//);
  if (!s) return undefined;
  const f = out.match(/^first install: bin=\d+\/(\d+)/m);
  return { list, sizes: { bin: +s[2], ram: +s[1] }, first: f ? +f[1] : undefined, pass: /pre: PASS$/m.test(out), when };
}

// ---- the page ------------------------------------------------------------------------------------------------------
export function featuresHtml(o: { csp: string; nonce: string; css?: string; data: FeaturesData }): string {
  const data = JSON.stringify(o.data).replace(/</g, '\\u003c');
  return `<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${o.nonce}'; style-src 'unsafe-inline';">
<title>SmallTV 기능 고르기</title>
<style>
${o.css ?? ''}
body { padding: var(--ui-s4) var(--ui-s5) var(--ui-s5); max-width: 760px; }
header { display: flex; gap: var(--ui-s3); align-items: flex-end; justify-content: space-between; flex-wrap: wrap; margin-bottom: var(--ui-s3); }
header .note { margin: 0; }
#list { list-style: none; margin: 0; padding: 0; border-top: 1px solid var(--ui-line); }
#list li { display: grid; grid-template-columns: auto 1fr auto; gap: 2px var(--ui-s3); align-items: baseline; padding: var(--ui-s2) var(--ui-s1); border-bottom: 1px solid var(--ui-line); }
#list li:hover { background: var(--ui-hover); }
#list input { align-self: center; width: 16px; height: 16px; }
#list label { font-size: var(--ui-text-l); font-weight: 600; cursor: pointer; display: inline; }
#list .desc { grid-column: 2; color: var(--ui-fg); }
#list .meta { grid-column: 2 / 4; }
#list .cost { font-family: var(--ui-mono); font-size: 12px; text-align: right; font-variant-numeric: tabular-nums; white-space: nowrap; }
#list li.off label, #list li.off .desc { color: var(--ui-muted); }
#list li.off .cost { text-decoration: line-through; color: var(--ui-muted); }
.tag { font-size: var(--ui-text-s); padding: 0 4px; border-radius: 3px; background: var(--ui-code-bg); margin-left: var(--ui-s1); font-weight: normal; vertical-align: 2px; }
#notice { min-height: 1.4em; margin: var(--ui-s2) 0 0; }
#totals td, #totals th { font-variant-numeric: tabular-nums; vertical-align: middle; }
#totals td.n { font-family: var(--ui-mono); font-size: 12px; text-align: right; }
.bar { height: 4px; background: var(--ui-code-bg); border-radius: 2px; min-width: 120px; }
.bar i { display: block; height: 100%; background: var(--ui-primary); border-radius: 2px; }
tr.over .bar i { background: var(--ui-err); } tr.over td, tr.over th { color: var(--ui-err); }
pre { white-space: pre-wrap; margin: var(--ui-s1) 0; }
</style></head><body>
<header>
  <div><h1 class="title">기능 고르기 — <span id="env"></span></h1>
  <p class="note" id="where"></p></div>
  <div class="row"><button id="add">밖의 기능 추가…</button><button id="try">빌드해 보기</button><button id="save" class="primary">저장</button></div>
</header>
<ul id="list" aria-label="기능"></ul>
<p id="notice" class="note" role="status"></p>
<h2>합계 · 한도 <span id="how" class="note" style="text-transform:none;letter-spacing:0;font-weight:normal"></span></h2>
<table id="totals"></table>
<h2>세부</h2>
<div class="note" id="detail"></div>
<script nonce="${o.nonce}">
const vsc = typeof acquireVsCodeApi === 'function' ? acquireVsCodeApi() : null;
let D = ${data};
const on = new Set(D.features.filter(f => f.checked).map(f => f.name));
const saved = () => D.features.filter(f => f.checked).map(f => f.entry).join(',');
const $ = (id) => document.getElementById(id);
const esc = (s) => String(s).replace(/[&<>"']/g, c => '&#' + c.charCodeAt(0) + ';');
const fmt = (n) => n.toLocaleString('en-US');
const kb = (n) => n >= 1024 ? (n / 1024).toFixed(1) + ' KB' : n + ' B';
const byName = (n) => D.features.find(f => f.name === n);
const selection = () => D.features.filter(f => on.has(f.name)).map(f => f.entry);
// Everything switched on that needs n, through needs of needs.
function needers(n, acc = new Set()) {
  for (const f of D.features) if (on.has(f.name) && f.needs.includes(n) && !acc.has(f.name)) { acc.add(f.name); needers(f.name, acc); }
  return acc;
}
function needed(n, acc = new Set()) {
  for (const m of byName(n)?.needs ?? []) if (!acc.has(m)) { acc.add(m); needed(m, acc); }
  return acc;
}
// Sizes: the measured build when it is this selection, else the ADR default build minus what is off plus what is on.
function totals() {
  const sel = selection();
  if (D.measured && D.measured.list.join(',') === sel.join(',')) return { s: D.measured.sizes, how: '실측 (' + D.measured.when + ', gate.sh pre ' + (D.measured.pass ? 'PASS' : 'FAIL') + ')', unknown: [] };
  if (!D.base) return { s: null, how: '크기 기록 없음 — 빌드해 보기', unknown: [] };
  const s = { ...D.base }, unknown = [];
  for (const f of D.features) {
    const inKit = D.kit.includes(f.entry), isOn = on.has(f.name);
    if (inKit === isOn) continue;
    if (!f.cost) { if (isOn) unknown.push(f.name); continue; }
    const sign = isOn ? 1 : -1;
    s.bin += sign * f.cost.bin; s.ram += sign * f.cost.ram;
  }
  return { s, how: '추정 (ADR-0005 기록, geekmagic_ultra)' + (unknown.length ? ' + 크기 모름: ' + unknown.join(', ') : ''), unknown };
}
function over() {
  const t = totals();
  if (!t.s) return [];
  return D.limits.filter(l => t.s[l.key] > l.max).map(l => l.label + ' ' + fmt(t.s[l.key] - l.max) + ' B 넘음');
}
function render() {
  $('env').textContent = D.env;
  const dirty = selection().join(',') !== saved();
  $('where').innerHTML = 'platformio.ini <code>[env:' + esc(D.env) + ']</code> custom_features' + (D.own ? '' : ' (지금은 [kit] 것을 물려받음)') + (dirty ? ' · <b>저장 안 한 변경</b>' : '');
  $('list').innerHTML = D.features.map(f => {
    const isOn = on.has(f.name);
    const tags = (f.face ? '<span class="tag">페이스 ' + esc(f.face) + '</span>' : '') + (f.external ? '<span class="tag">밖</span>' : '') + (f.missing ? '<span class="tag err">디렉터리 없음</span>' : '');
    const cost = f.cost ? 'bin ' + kb(f.cost.bin) + ' · RAM ' + kb(f.cost.ram) : '크기 모름';
    const meta = [f.external ? esc(f.entry) : '', f.needs.length ? '필요: ' + f.needs.map(esc).join(', ') : ''].filter(Boolean).join(' · ');
    return '<li class="' + (isOn ? '' : 'off') + '"><input type="checkbox" id="f_' + f.name + '" data-n="' + f.name + '"' + (isOn ? ' checked' : '') + '>'
      + '<label for="f_' + f.name + '">' + esc(f.name) + tags + '</label><span class="cost">' + cost + '</span>'
      + '<span class="desc">' + (f.desc ? esc(f.desc) : '<span class="note">설명 없음 (feature.json "desc")</span>') + '</span>'
      + (meta ? '<span class="meta note">' + meta + '</span>' : '') + '</li>';
  }).join('');
  const t = totals();
  $('how').textContent = '— ' + t.how;
  $('totals').innerHTML = '<tr><th></th><th style="text-align:right">선택</th><th style="text-align:right">한도</th><th style="text-align:right">남음</th><th></th></tr>' + D.limits.map(l => {
    const v = t.s ? t.s[l.key] : null;
    const pct = v === null ? 0 : Math.min(100, v / l.max * 100);
    return '<tr class="' + (v !== null && v > l.max ? 'over' : '') + '"><th>' + esc(l.label) + '</th><td class="n">' + (v === null ? '?' : fmt(v)) + '</td><td class="n">' + fmt(l.max) + '</td><td class="n">' + (v === null ? '?' : fmt(l.max - v)) + '</td><td><div class="bar"><i style="width:' + pct.toFixed(1) + '%"></i></div></td></tr>';
  }).join('');
}
$('list').addEventListener('change', (e) => {
  const n = e.target.dataset?.n;
  if (!n) return;
  if (e.target.checked) {
    const add = [...needed(n)].filter(m => !on.has(m) && byName(m));
    on.add(n); add.forEach(m => on.add(m));
    $('notice').textContent = add.length ? n + ' 에 필요한 ' + add.join(', ') + ' 도 같이 켰어요.' : '';
  } else {
    const off = [...needers(n)];
    on.delete(n); off.forEach(m => on.delete(m));
    $('notice').textContent = off.length ? n + ' 를 끄면 ' + off.join(', ') + ' 도 못 돌아요 — 같이 껐어요.' : '';
  }
  render();
});
const send = (m) => { if (vsc) vsc.postMessage(m); else document.body.dataset.sent = JSON.stringify(m); };
$('save').onclick = () => send({ type: 'save', list: selection(), over: over() });
$('try').onclick = () => { $('detail').textContent = '빌드 중… (터미널)'; send({ type: 'try', list: selection() }); };
$('add').onclick = () => send({ type: 'addExternal' });
window.addEventListener('message', (e) => {
  const m = e.data;
  if (m?.type === 'data') {   // after save / add / build: keep this panel's unsaved checks
    const keep = new Set(on); D = m.data; on.clear();
    for (const f of D.features) if (keep.has(f.name) || (m.add && m.add.includes(f.entry))) on.add(f.name);
    if (m.saved) { on.clear(); D.features.filter(f => f.checked).forEach(f => on.add(f.name)); }
    render();
  }
  if (m?.type === 'msg') { $('detail').innerHTML = '<pre class="' + (m.bad ? 'err' : '') + '">' + esc(m.text) + '</pre>'; }
});
$('detail').textContent = '저장하면 platformio.ini 에 써요(되돌리기는 git). 빌드해 보기는 저장하지 않고 이 선택으로 pio run + gate.sh pre 를 돌려 위 표를 실측으로 바꿔요. 한 기능을 끈 빌드에서 줄어드는 크기가 그 기능의 몫이에요.';
render();
document.body.dataset.painted = '1';
</script>
</body></html>`;
}
