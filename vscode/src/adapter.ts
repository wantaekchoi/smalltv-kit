// 「SmallTV: 데이터 어댑터」: one relay adapter (relay/adapters/<name>.json, docs/make/adapters.ko.md) made by trying it. The
// request and the reshaping run in relay/relay.py itself (try / transform), so the page shows what the relay will
// send; the device renderer (renderer.wasm, features/feeds) draws that answer on the five chart components.
// No vscode import: the host part (extension.ts) and the tests call these.
import * as cp from 'child_process';
import * as path from 'path';
import { paintJs } from './preview';

export type Adapter = { name: string; url: string; about?: string; headers?: Record<string, string>; every?: number; limit?: number; out: Record<string, unknown> };
export const OUT_KEYS: [string, string][] = [['k', '그리는 방식'], ['d', '값 열(바이트)'], ['l', '라벨'], ['t', '큰 글'], ['c', '변화'], ['u', '단위'], ['m', '띠 글·표']];
// The four ways a screen draws an answer (features/feeds components) and the marks of each.
export const FAMILIES: Record<string, string[]> = { series: ['line', 'area', 'step', 'bar', 'dot', 'candle'], grid: ['heat'],
  radial: ['gauge', 'ring', 'donut', 'pie'], text: ['big', 'ticker', 'table'] };
// Presets: a mark and the d spec around the path the user picked (P). The relay does the arithmetic they name.
export const PRESETS: { name: string; k: string; d?: unknown; m?: unknown; hint: string }[] = [
  { name: '시세 캔들', k: 'candle', d: { ohlc: 'P', n: 24, axis: true, dec: 0 }, hint: '값 열을 24칸으로 묶어 시가·고가·저가·종가' },
  { name: '기온 선', k: 'line', d: { path: 'P', n: 48, axis: true, dec: 0 }, hint: '48점 평균, 왼쪽에 최저·최고' },
  { name: '영역 스파크라인', k: 'area', d: { path: 'P', n: 96, base: 'first' }, hint: '처음 값에 기준선' },
  { name: '막대(히스토그램)', k: 'bar', d: { path: 'P', n: 24, axis: true, dec: 0 }, hint: '24칸 평균' },
  { name: '누적 막대', k: 'bar', d: [{ path: 'P', n: 24 }, { path: 'P', n: 24 }], hint: '두 번째 줄의 경로를 바꿔요' },
  { name: '잔디 히트맵', k: 'heat', d: { path: 'P', grid: [12, 7], order: 'col', min: 0 }, hint: '12주 × 7일, 열부터 채움' },
  { name: '진행 고리', k: 'ring', d: { path: 'P', min: 0, max: 100 }, hint: '0–100 → 한 바퀴' },
  { name: '게이지', k: 'gauge', d: { path: 'P', min: 0, max: 100 }, hint: '0–100 → 반원' },
  { name: '도넛 비율', k: 'donut', d: { path: 'P', min: 0 }, hint: '배열 값마다 한 조각' },
  { name: '큰 숫자', k: 'big', hint: 't·c·l 칸을 써요' },
  { name: '글 띠', k: 'ticker', m: 'P', hint: 'm 칸이 흘러가요' },
  { name: '작은 표', k: 'table', m: { table: [['NOW', 'P']] }, hint: '행 ≤ 6, 왼쪽;오른쪽' },
];

// Why the relay would refuse a, in Korean; null when it is fine to save.
export function adapterProblem(a: any): string | null {
  if (!a || typeof a !== 'object') return '어댑터가 객체가 아니에요';
  if (!/^[a-z0-9_-]{1,11}$/.test(a.name ?? '')) return '이름은 소문자·숫자·_·- 11자까지(화면 파일 src 와 같은 규칙)';
  if (!/^https?:\/\/[^\s]+$/.test(a.url ?? '')) return 'URL 은 http:// 또는 https:// 로 시작해야 해요';
  if (a.every !== undefined && !(Number.isInteger(a.every) && a.every >= 30)) return '주기는 30초 이상 정수';
  if (a.limit !== undefined && !(Number.isInteger(a.limit) && a.limit >= 1)) return '한도는 1 이상 정수(분당 기기 요청)';
  if (!a.out || typeof a.out !== 'object' || !Object.keys(a.out).length) return '기기로 보낼 칸(out)이 하나도 없어요';
  for (const k of Object.keys(a.out)) if (!OUT_KEYS.some(([o]) => o === k)) return `모르는 칸 ${k} (k d l t c u m)`;
  if ('k' in a.out && !Object.values(FAMILIES).flat().includes(a.out.k)) return `k 는 ${Object.values(FAMILIES).flat().join(' ')} 중 하나`;
  return null;
}

// relay/relay.py try (fetch once) or transform (no network), JSON in on stdin, JSON out. Errors as { error }.
export function relayRun(root: string, mode: 'try' | 'transform', payload: unknown, python = 'python3'): any {
  const r = cp.spawnSync(python, [path.join(root, 'relay', 'relay.py'), mode, '-'], { cwd: root, input: JSON.stringify(payload), encoding: 'utf8', timeout: 20000 });
  if (r.error) return { error: String(r.error.message) };
  try { return JSON.parse(r.stdout); } catch { return { error: (r.stderr || r.stdout || `exit ${r.status}`).trim().slice(-300) }; }
}

// The command that copies the relay to host and installs it there (relay/deploy.sh): run only after a modal confirm.
export function deployArgs(root: string, host: string): string[] {
  if (!/^[A-Za-z0-9._@-]{1,64}$/.test(host)) throw new Error('중계 호스트 이름이 잘못됐어요');
  return ['sh', path.join(root, 'relay', 'deploy.sh'), host];
}

// Page helpers (stringified into the page, so each stands alone).
// A JSONPath (relay.py path_get) for a key chain: ["prices", 3, 1] -> $.prices[3][1].
export function pathOf(keys: (string | number)[]): string {
  return '$' + keys.map((k) => typeof k === 'number' ? `[${k}]` : /^[A-Za-z_][\w-]*$/.test(k) ? `.${k}` : `["${k}"]`).join('');
}
// The first index made [*] (every element): what a series (s) or a ticker (m) wants from a click on one element.
export function starPath(p: string): string { return p.replace(/\[\d+\]/, '[*]'); }

export function adapterHtml(o: { wasmUri: string; csp: string; nonce: string; css?: string; adapter: Adapter; file: string; relayHost: string }): string {
  const data = JSON.stringify({ a: o.adapter, file: o.file, keys: OUT_KEYS, host: o.relayHost, presets: PRESETS, families: FAMILIES }).replace(/</g, '\\u003c');
  return `<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${o.nonce}' 'wasm-unsafe-eval'; connect-src ${o.csp}; style-src 'unsafe-inline';">
<title>SmallTV 데이터 어댑터</title><style>
${o.css ?? ''}
body { padding: var(--ui-s3) var(--ui-s4); }
#grid { display: grid; grid-template-columns: minmax(300px, 1fr) minmax(320px, 1.2fr) 268px; gap: var(--ui-s4); align-items: start; }
@media (max-width: 1000px) { #grid { grid-template-columns: 1fr; } }
section > h2:first-child { margin-top: 0; }
.field { display: grid; grid-template-columns: 5.5em 1fr; gap: var(--ui-s1) var(--ui-s2); align-items: center; margin-bottom: var(--ui-s2); }
.field input, .field textarea { width: 100%; box-sizing: border-box; }
textarea { font: 12px var(--ui-mono); background: var(--ui-input); color: var(--ui-input-fg); border: 1px solid var(--ui-input-border); border-radius: var(--ui-radius); padding: var(--ui-s1); resize: vertical; }
#tree { font: 12px var(--ui-mono); max-height: 60vh; overflow: auto; border: 1px solid var(--ui-line); padding: var(--ui-s2); background: var(--ui-panel); }
#tree ul { list-style: none; margin: 0; padding-left: 14px; } #tree > ul { padding-left: 0; }
#tree .k { color: var(--ui-muted); }
#tree button.v { min-height: 0; padding: 0 3px; font: inherit; background: none; border: 1px dashed transparent; color: var(--ui-fg); cursor: pointer; }
#tree button.v:hover, #tree button.v:focus-visible { border-color: var(--ui-focus); background: var(--ui-hover); }
#tree .more { color: var(--ui-muted); }
#out td { padding: 2px var(--ui-s1) 2px 0; } #out td:first-child { white-space: nowrap; }
#out input[type=text] { width: 100%; box-sizing: border-box; font: 12px var(--ui-mono); }
#out tr.target td { background: var(--ui-selected); color: var(--ui-selected-fg); }
#out tr.target td:first-child { box-shadow: inset 2px 0 0 var(--ui-selected-line); }
#screen { width: 240px; height: 240px; }
pre#body { margin: var(--ui-s2) 0 0; padding: var(--ui-s2); background: var(--ui-code-bg); white-space: pre-wrap; word-break: break-all; min-height: 4em; }
.actions { display: flex; gap: var(--ui-s2); margin-top: var(--ui-s3); flex-wrap: wrap; }
</style></head><body>
<div class="row" style="margin-bottom:var(--ui-s3)"><h1 class="title" id="title">어댑터</h1><span class="note" id="file"></span><span id="why" class="note" role="status" style="margin-left:auto"></span></div>
<div id="grid">
<section aria-labelledby="h-req">
  <h2 id="h-req">요청</h2>
  <div class="field"><label for="name">이름</label><input id="name" type="text" maxlength="11" spellcheck="false" aria-describedby="name-n"></div>
  <p class="note" id="name-n" style="margin:-4px 0 var(--ui-s2) 6.2em">화면 파일 항목의 <code>src</code> 와 같은 이름</p>
  <div class="field"><label for="url">URL</label><input id="url" type="text" spellcheck="false" placeholder="https://…"></div>
  <div class="field"><label for="hdr">헤더</label><textarea id="hdr" rows="3" spellcheck="false" placeholder="x-api-key: \${MY_KEY}"></textarea></div>
  <p class="note" style="margin:-4px 0 var(--ui-s2) 6.2em"><code>\${이름}</code> 은 중계의 secrets.env 값 — 키는 파일에 적지 않아요</p>
  <div class="field"><label for="every">주기(초)</label><input id="every" type="number" min="30" step="30"></div>
  <div class="field"><label for="limit">한도</label><span><input id="limit" type="number" min="1"> <span class="note">기기 요청 / 분</span></span></div>
  <div class="actions"><button id="try" class="primary">요청 해보기</button></div>
  <h2>응답 <span class="note" id="rawn"></span></h2>
  <div id="tree" role="tree" aria-label="응답 JSON — 값을 누르면 고른 칸의 경로가 돼요"><p class="note">요청 해보기를 누르면 실제 응답이 여기 나와요.</p></div>
</section>
<section aria-labelledby="h-out">
  <h2 id="h-out">기기로 보낼 칸</h2>
  <div class="row" style="margin-bottom:var(--ui-s2)"><label for="preset">프리셋</label><select id="preset" aria-describedby="preset-n"><option value="">고르기…</option></select><span class="note" id="preset-n">값 열(d)의 경로를 먼저 고른 뒤 적용하면 그 경로를 써요</span></div>
  <p class="note">줄을 고르고(파란 줄) 왼쪽 응답의 값을 누르면 경로가 들어가요. 경로가 <code>$</code> 로 시작하지 않으면 그 글 그대로. 옵션은 JSON: <code>{"dec":1,"suf":"%","sign":true}</code>, <code>{"expr":"(last-first)/first*100"}</code>, d 에는 <code>{"n":48,"axis":true}</code>·<code>{"min":0,"max":75}</code>. 계산(0–255 정규화·리샘플·OHLC)은 전부 중계가 해요.</p>
  <table id="out"><thead><tr><th>칸</th><th>경로</th><th>옵션</th></tr></thead><tbody></tbody></table>
  <h2>기기 형식 <span class="note" id="bodyn"></span></h2>
  <pre id="body" aria-live="polite"></pre>
</section>
<section aria-labelledby="h-dev">
  <h2 id="h-dev">기기 화면</h2>
  <canvas id="screen" class="device" width="240" height="240" aria-label="이 어댑터의 응답을 그린 기기 화면"></canvas>
  <p class="note" id="scrn">features/feeds 렌더러(wasm)가 위 기기 형식을 그린 것.</p>
  <div class="actions"><button id="save">저장</button><button id="deploy">중계로 배포…</button></div>
  <p class="note" id="deployn"></p>
</section>
</div>
<script nonce="${o.nonce}">
${paintJs}
${pathOf}
${starPath}
const D = ${data}, $ = (id) => document.getElementById(id);
const vsc = typeof acquireVsCodeApi === 'function' ? acquireVsCodeApi() : null;
const post = (m) => vsc ? vsc.postMessage(m) : (document.body.dataset.sent = m.type);
let a = D.a, raw = null, target = 'd', w = null, body = '', t0 = performance.now();
$('file').textContent = D.file; $('deployn').textContent = '확인창 뒤 relay/deploy.sh ' + (D.host || '<ssh 호스트>') + ' (어댑터 전부 + relay.py, secrets.env 는 보내지 않아요)';
function say(t, cls) { $('why').textContent = t; $('why').className = cls || 'note'; }
function fromForm() {
  const headers = {};
  for (const ln of $('hdr').value.split('\\n')) { const i = ln.indexOf(':'); if (i > 0) headers[ln.slice(0, i).trim()] = ln.slice(i + 1).trim(); }
  const out = {};
  document.querySelectorAll('#out tbody tr').forEach((tr) => {
    const k = tr.dataset.k, p = tr.querySelector('.p').value.trim(), opt = tr.querySelector('.o').value.trim();
    if (!p) return;
    let spec = p.startsWith('$') ? { path: p } : { text: p }, o = null;
    if (opt) { try { o = JSON.parse(opt); tr.querySelector('.o').classList.remove('err'); } catch { tr.querySelector('.o').classList.add('err'); } }
    if (k === 'k') { out.k = p; return; }
    if (Array.isArray(o)) { out[k] = o.map((r, i) => ({ path: p, ...r })); return; }   // rows (d): the first path fills those without one
    if (o && o.ohlc) { const { ohlc, ...rest } = o; out[k] = { ohlc: p, ...rest }; return; }
    if (o && o.table) { out[k] = o; return; }
    spec = { ...spec, ...(o || {}) };
    out[k] = Object.keys(spec).length === 1 && spec.path ? p : spec;
  });
  a = { ...a, name: $('name').value.trim(), url: $('url').value.trim(), headers, every: +$('every').value || 300, limit: +$('limit').value || 30, out };
  if (!Object.keys(headers).length) delete a.headers;
  $('title').textContent = '어댑터 ' + (a.name || '(이름 없음)');
  return a;
}
function toForm() {
  $('name').value = a.name || ''; $('url').value = a.url || ''; $('every').value = a.every ?? 300; $('limit').value = a.limit ?? 30;
  $('hdr').value = Object.entries(a.headers || {}).map(([k, v]) => k + ': ' + v).join('\\n');
  $('out').tBodies[0].innerHTML = D.keys.map(([k, name]) => {
    const s = a.out?.[k];
    let spec = typeof s === 'string' ? (s.startsWith('$') ? { path: s } : { text: s }) : s || {};
    if (Array.isArray(s)) spec = { path: s[0]?.path, rows: s };
    if (s && s.ohlc) spec = { ...s, path: s.ohlc };
    let { path, text, rows, ...opt } = spec;
    if (rows) opt = rows.map(({ path: rp, ...r }) => (rp && rp !== path ? { path: rp, ...r } : r));
    if (spec.ohlc) { const { ohlc: _o, ...r } = opt; opt = { ...r, ohlc: true }; }
    const esc = (v) => String(v ?? '').replace(/&/g, '&amp;').replace(/"/g, '&quot;');
    return '<tr data-k="' + k + '"' + (k === target ? ' class="target"' : '') + '><td><label><input type="radio" name="tg" value="' + k + '"' + (k === target ? ' checked' : '') + '> ' + k + ' <span class="note">' + name + '</span></label></td>' +
      '<td><input class="p" type="text" spellcheck="false" aria-label="' + name + ' 경로" value="' + esc(path ?? text) + '"></td>' +
      '<td><input class="o" type="text" spellcheck="false" aria-label="' + name + ' 옵션" value="' + esc(Object.keys(opt).length ? JSON.stringify(opt) : '') + '"></td></tr>';
  }).join('');
  document.querySelectorAll('#out input[name=tg]').forEach((r) => r.onchange = () => { target = r.value; document.querySelectorAll('#out tr[data-k]').forEach((tr) => tr.classList.toggle('target', tr.dataset.k === target)); });
  document.querySelectorAll('#out input.p, #out input.o').forEach((e) => e.oninput = changed);
  fromForm();
}
// The response as a tree; a value click puts its path into the chosen row ([*] for s and m: every element).
function tree(v, keys) {
  if (v === null || typeof v !== 'object') {
    const shown = typeof v === 'string' ? JSON.stringify(v.length > 40 ? v.slice(0, 40) + '…' : v) : String(v);
    return '<button class="v" role="treeitem" data-p="' + pathOf(keys).replace(/"/g, '&quot;') + '">' + shown.replace(/</g, '&lt;') + '</button>';
  }
  const ents = Array.isArray(v) ? v.map((x, i) => [i, x]) : Object.entries(v);
  const cut = Array.isArray(v) && ents.length > 6 ? [...ents.slice(0, 3), null, ...ents.slice(-2)] : ents;
  return (Array.isArray(v) ? '<span class="note">[' + v.length + ']</span>' : '') + '<ul role="group">' + cut.map((e) => e === null ? '<li class="more">… ' + (ents.length - 5) + '개 더</li>' :
    '<li><span class="k">' + String(e[0]).replace(/</g, '&lt;') + ':</span> ' + tree(e[1], [...keys, e[0]]) + '</li>').join('') + '</ul>';
}
function showRaw() {
  $('tree').innerHTML = raw === null ? '<p class="note">응답 없음</p>' : tree(raw, []);
  $('tree').querySelectorAll('button.v').forEach((b) => b.onclick = () => {
    const tr = document.querySelector('#out tr[data-k="' + target + '"]');
    tr.querySelector('.p').value = target === 'd' || target === 'm' ? starPath(b.dataset.p) : b.dataset.p;
    changed(); tr.querySelector('.p').focus();
  });
}
let timer = 0;
function changed() { fromForm(); clearTimeout(timer); timer = setTimeout(() => raw !== null && post({ type: 'transform', adapter: a, raw }), 150); }
// The device screen: this answer (slot 0) drawn the way its k= says, with the big number under it.
function screenFor(k) {
  const fam = Object.keys(D.families).find((f) => D.families[f].includes(k)) || 'series';
  const main = fam === 'text' && k !== 'big' ? { t: 'text', x: 8, y: 8, w: 224, h: k === 'table' ? 110 : 20, src: 'x' }
    : fam === 'text' ? { t: 'series', x: 8, y: 8, w: 224, h: 140, src: 'x', mark: 'area' }
    : { t: fam, x: 8, y: 8, w: 224, h: 140, src: 'x' };
  return JSON.stringify({ v: 1, bg: '#101820', items: [main, { t: 'text', x: 8, y: 160, w: 224, h: 72, src: 'x', mark: 'big' }] });
}
function draw() {
  if (!w) return;
  const enc = new TextEncoder(), s = enc.encode(screenFor(a.out?.k)), b = enc.encode(body);
  new Uint8Array(w.memory.buffer, w.in_buf(), s.length).set(s); w.parse(s.length);
  new Uint8Array(w.memory.buffer, w.feed_buf(), b.length).set(b); w.feed_set(0, b.length);
  w.set_frame(0, 9, 15); w.set_companion(Math.floor((performance.now() - t0) / 100));   // the frame's clock: the ticker moves
  paint565($('screen').getContext('2d'), new Uint16Array(w.memory.buffer, w.render(), 240 * 240));
}
$('preset').innerHTML += D.presets.map((p, i) => '<option value="' + i + '">' + p.name + ' — ' + p.k + '</option>').join('');
$('preset').onchange = () => {
  const p = D.presets[+$('preset').value];
  if (!p) return;
  fromForm();
  const at = typeof a.out.d === 'string' ? a.out.d : a.out.d?.path ?? a.out.d?.ohlc ?? a.out.d?.[0]?.path ?? a.out.m?.path ?? (typeof a.out.m === 'string' ? a.out.m : '') ?? '';
  const put = (v) => JSON.parse(JSON.stringify(v).replace(/"P"/g, JSON.stringify(at || '$')));
  a.out = { ...a.out, k: p.k };
  if (p.d) a.out.d = put(p.d);
  if (p.m) a.out.m = put(p.m);
  toForm(); changed(); $('scrn').textContent = p.name + ': ' + p.hint;
  $('preset').value = '';
};
function showBody(b, err) {
  body = b || ''; $('body').textContent = err ? err : body || '(빈 응답 — 칸을 채워 주세요)'; $('body').className = err ? 'err' : '';
  $('bodyn').textContent = err ? '' : new TextEncoder().encode(body).length + ' / 1,024 B'; draw();
  document.body.dataset.body = body;
}
window.addEventListener('message', (ev) => {
  const m = ev.data;
  if (m.type === 'tried') {
    $('try').disabled = false;
    raw = m.raw ?? null; showRaw();
    $('rawn').textContent = m.status === 'ok' ? 'HTTP 200' : '';
    say(m.status === 'ok' ? '응답 받음 — 값을 눌러 칸에 넣어요' : '요청 실패: ' + m.status, m.status === 'ok' ? 'ok' : 'err');
    showBody(m.body, m.status.startsWith('out:') ? m.status : '');
  } else if (m.type === 'out') showBody(m.body, m.error ? '변환 실패: ' + m.error : '');
  else if (m.type === 'msg') say(m.text, m.bad ? 'err' : 'ok');
});
for (const id of ['name', 'url', 'hdr', 'every', 'limit']) $(id).oninput = changed;
$('try').onclick = () => { fromForm(); if (!a.url) { say('URL 을 적어 주세요', 'err'); return; } $('try').disabled = true; say('요청 중… (relay.py try, 이 맥에서)'); post({ type: 'try', adapter: a }); };
$('save').onclick = () => post({ type: 'save', adapter: fromForm() });
$('deploy').onclick = () => post({ type: 'deploy' });
toForm(); showRaw();
(async () => {
  try { w = (await WebAssembly.instantiate(await (await fetch(${JSON.stringify(o.wasmUri)})).arrayBuffer(), {})).instance.exports; }
  catch (e) { say('renderer.wasm 을 못 읽음: ' + e, 'err'); return; }
  if (!w.feed_set) { say('renderer.wasm 에 feeds 기능이 없다(custom_features 에 feeds, scripts/build_wasm.sh)', 'err'); return; }
  draw();
  setInterval(draw, 100);
  document.body.dataset.painted = '1';
})();
</script></body></html>`;
}
