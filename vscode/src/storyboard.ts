// Storyboard webview (spec 7; research 07's prototype moved in): scene list + one day as a bar + system and
// component settings. The day is not a JS copy of the rules: studio/sim_api.cpp in renderer.wasm runs lib/core's
// FaceRotate, FlightPlan and night rule minute by minute, and the screen is the device renderer's output.
// The edit handles leave through storyboardRequests (POST /api/settings, PUT /api/screen); the extension shows
// them and sends only after a confirm. No vscode import: vscode/test/webview_pages.mjs writes it for a browser.
import { paintJs } from './preview';

export interface StoryData { faces: Record<'weather' | 'clock' | 'jelly' | 'file', string>; forecast: string; near: string; dayUtc: number; tz: number }
// Local midnight of the forecast sample's first day (2026-11-16 KST), so its hours line up with the bar.
export const storyDayUtc = 1794754800;

export interface StorySys { bri: number; nightBri: number; nightFrom: number; nightTo: number; rotateMin: number; h12: boolean }
export interface DeviceRequest { method: 'POST' | 'PUT'; path: string; type: string; body: string }

const int = (v: unknown, lo: number, hi: number, k: string) => {
  if (!Number.isInteger(v) || (v as number) < lo || (v as number) > hi) throw new Error(`${k}: ${lo}..${hi} 정수가 아니에요`);
  return String(v);
};

// What the storyboard can change on today's device: the settings record keys (docs/reference/api.yaml postSettings) and the
// saved screen file (putScreen, 2,048 B), sent as edited: a clock without h12 follows the system h12 on the device.
// Rotation order and built-in faces' bg have no device key (the device turns in kFaces order), so they stay in the
// studio; rotation members are the device's rotate_faces, which the storyboard does not send yet.
export function storyboardRequests(sys: StorySys, fileScreen: string): DeviceRequest[] {
  if (![0, 255, 1, 5, 10, 30].includes(sys.rotateMin)) throw new Error('rotate_min: 0, 255(30초), 1, 5, 10, 30 중 하나');
  const form = new URLSearchParams({
    bri: int(sys.bri, 0, 255, 'bri'), night_bri: int(sys.nightBri, 0, 255, 'night_bri'),
    night_from: int(sys.nightFrom, 0, 23, 'night_from'), night_to: int(sys.nightTo, 0, 23, 'night_to'), rotate_min: String(sys.rotateMin),
    h12: sys.h12 ? '1' : '0',
  });
  if (Buffer.byteLength(fileScreen) > 2048) throw new Error('화면 파일이 2,048 B 를 넘어요');
  JSON.parse(fileScreen);   // the device parser has the last word; this only stops a broken message
  return [
    { method: 'POST', path: '/api/settings', type: 'application/x-www-form-urlencoded', body: form.toString() },
    { method: 'PUT', path: '/api/screen', type: 'application/json', body: fileScreen },
  ];
}

// One after another, stopping at the first answer that is not 2xx. Returns "METHOD path -> status body" lines.
export async function sendRequests(host: string, reqs: DeviceRequest[], timeoutMs = 5000): Promise<string[]> {
  const out: string[] = [];
  for (const r of reqs) {
    const res = await fetch(`http://${host}${r.path}`, { method: r.method, headers: { 'X-SmallTV': '1', 'Content-Type': r.type }, body: r.body, signal: AbortSignal.timeout(timeoutMs) });
    out.push(`${r.method} ${r.path} -> ${res.status} ${(await res.text()).slice(0, 200)}`);
    if (!res.ok) break;
  }
  return out;
}

export function storyboardHtml(o: { wasmUri: string; csp: string; nonce: string; css?: string } & StoryData): string {
  const data = JSON.stringify({ faces: o.faces, forecast: o.forecast, near: o.near, utc0: o.dayUtc, tz: o.tz }).replace(/</g, '\\u003c');
  return `<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${o.nonce}' 'wasm-unsafe-eval'; connect-src ${o.csp}; style-src 'unsafe-inline';">
<title>SmallTV 스토리보드</title>
<style>
${o.css ?? ''}
  body { display: grid; grid-template: "list stage side" 1fr "time time time" auto / 220px auto minmax(320px, 1fr); height: 100vh; }
  #list { grid-area: list; border-right: 1px solid var(--ui-line); overflow: auto; padding: 0 var(--ui-s2) var(--ui-s3); }
  #stagewrap { grid-area: stage; padding: var(--ui-s3) var(--ui-s4); display: flex; flex-direction: column; gap: var(--ui-s2); align-items: center; }
  #side { grid-area: side; overflow: auto; padding: 0 var(--ui-s3) var(--ui-s3); border-left: 1px solid var(--ui-line); }
  #time { grid-area: time; border-top: 1px solid var(--ui-line); padding: var(--ui-s2) var(--ui-s3); }
  .scene.now::after { content: "● 지금"; margin-left: auto; color: var(--ui-ok); font-size: var(--ui-text-s); }
  .sw { width: 12px; height: 12px; border-radius: 2px; flex: none; }
  .lock { color: var(--ui-muted); font-size: var(--ui-text-s); }
  .item.sel .lock { color: inherit; }
  #screen { width: 480px; height: 480px; }
  #clock { font: 600 20px var(--ui-mono); font-variant-numeric: tabular-nums; }
  th { font-size: var(--ui-text-s); }
  .layer { font-size: var(--ui-text-s); padding: 0 4px; border-radius: 3px; background: var(--ui-code-bg); white-space: nowrap; }
  #tl { width: 100%; height: 86px; cursor: crosshair; display: block; }
  #first { color: var(--ui-ok); }
  pre { white-space: pre-wrap; font-size: var(--ui-text-s); margin: var(--ui-s1) 0; }
  #scene p { margin: var(--ui-s1) 0 var(--ui-s2); }
</style>
</head>
<body>
<nav id="list" class="panel" aria-label="장면"></nav>
<main id="stagewrap">
  <canvas id="screen" class="device" width="240" height="240" aria-label="기기 화면 미리보기"></canvas>
  <div class="row"><span id="clock">00:00</span><span id="why" class="note"></span></div>
  <div class="row"><button id="play" class="icon" aria-label="재생/멈춤">▶</button><span class="note">배속</span><span id="speeds" class="group"></span></div>
  <div class="note" id="render"></div>
</main>
<aside id="side">
  <h3>선택한 장면</h3><div id="scene"></div>
  <h3>전환 조건</h3><table id="trans"></table>
  <h3>시스템 설정 → 상속</h3><table id="settings"></table>
  <h3>기기로</h3><div class="row"><button id="send" class="primary">설정·화면 파일 보내기…</button><span class="note">요청을 먼저 보여 주고, 확인해야 보내요</span></div><pre id="sent"></pre>
</aside>
<footer id="time" class="panel">
  <div class="row" style="justify-content:space-between"><span class="note">하루 24시간 — 위: 화면에 뜨는 장면, 가운데: 밤, 아래: 비행(합성). 누르면 그 시각으로. <b id="first"></b></span>
    <span class="row"><button id="addFl">지금 시각에 합성 비행 추가</button><button id="clrFl">비행 지우기</button></span></div>
  <canvas id="tl" width="1440" height="86" aria-label="하루 24시간 막대: 누르면 그 시각으로"></canvas>
</footer>
<script nonce="${o.nonce}">
${paintJs}
(async () => {
const D = ${data};
const vsc = typeof acquireVsCodeApi === 'function' ? acquireVsCodeApi() : null;
// ---- 장면(08 용어): 페이스 5개 + 고정 장면 3개 ----------------------------------------------------------
const FACES = [
  { id: 'weather', name: '날씨', color: '#3d8bfd', screen: JSON.parse(D.faces.weather) },
  { id: 'clock', name: '시계', color: '#e5c07b', screen: JSON.parse(D.faces.clock) },
  { id: 'jelly', name: '해파리', color: '#c678dd', screen: JSON.parse(D.faces.jelly) },
  { id: 'file', name: '직접 만든 페이스', color: '#4ec9b0', screen: JSON.parse(D.faces.file) },
  { id: 'flight', name: '비행', color: '#f44747', cond: true },
];
const FIXED = [
  { id: 'portal', name: '설정 포털 QR', trig: '부팅 후 60 s 안에 와이파이 접속 못 함' },
  { id: 'ip', name: 'IP 안내', trig: '와이파이 연결 직후 10 s' },
  { id: 'recovery', name: '복구 QR', trig: '짧은 부팅 3회 연속' },
];
const byId = Object.fromEntries([...FACES, ...FIXED].map((s) => [s.id, s]));
// 내장 페이스 화면에 h12 가 박혀 있으면 상속으로 시작한다(09: 키를 빼면 상속).
for (const f of FACES) if (f.screen) for (const it of f.screen.items) if (it.t === 'clock' && f.id !== 'file') delete it.h12;

// ---- 스토리보드 상태 -------------------------------------------------------------------------------
const sys = { tz: D.tz / 3600, bri: 160, nightBri: 40, nightFrom: 0, nightTo: 6, rotateMin: 30, h12: false };
const rotation = ['weather', 'clock', 'jelly'];   // 기기는 rotate_faces 로 고른 내장 페이스를 kFaces 순서로 돈다(face_rotate.h)
const saved = 'file';                             // 돌리기 꺼짐이면 저장된 화면
let flights = [2 * 60 + 10, 7 * 60 + 40, 12 * 60 + 15, 18 * 60 + 50];   // 합성 비행 응답이 오는 분(가짜)
let selId = 'weather', vt = 9 * 3600, speed = 60, playing = false, fixedNow = null;

// ---- 기기 코드(lib/core) 시뮬레이터: studio/sim_api.cpp ---------------------------------------------------
let w = null;
try { w = (await WebAssembly.instantiate(await (await fetch(${JSON.stringify(o.wasmUri)})).arrayBuffer(), {})).instance.exports; } catch (e) { console.warn(e); }
if (w && !w.sim_step) w = null;
document.getElementById('render').innerHTML = w ? '하루 막대·미리보기: 기기 코드(lib/core) wasm — FaceRotate·FlightPlan·밤 규칙·렌더러' : '<span class="err">renderer.wasm(시뮬레이터 포함)을 못 읽음 — scripts/build_wasm.sh</span>';
const enc = new TextEncoder(), cx = document.getElementById('screen').getContext('2d');
const put = (t) => { const b = enc.encode(t); new Uint8Array(w.memory.buffer, w.sim_buf(), b.length).set(b); return b.length; };
const utc = (ms) => (D.utc0 + Math.floor(ms / 1000)) >>> 0;
let cur = 0, next = 0, blocked = new Set(), fl = [];
function restart() {
  w.sim_set(sys.bri, sys.nightBri, sys.nightFrom, sys.nightTo, sys.rotateMin);
  w.sim_reset(); w.sim_screen(put(JSON.stringify(byId.file.screen)));
  w.sim_step(D.utc0, D.tz, 0); w.sim_weather(put(D.forecast));
  cur = 0; next = 0; fl = [...flights].sort((a, b) => a - b);
}
// Virtual clock to ms; each synthetic relay answer arrives at its minute (held at night: the device does not poll).
function advance(ms) {
  if (ms < cur) restart();
  for (; next < fl.length && fl[next] * 60000 <= ms; next++) {
    const t = fl[next] * 60000;
    w.sim_step(utc(t), D.tz, t); cur = t;
    if (w.sim_fix(put(D.near), t) === -2) blocked.add(fl[next]);
  }
  cur = ms;
  return w.sim_step(utc(ms), D.tz, ms);
}
const rotName = (v) => v === 255 ? '30초' : v ? v + '분' : '꺼짐';   // 255: face_rotate.h kRotate30s
const faceFor = (turns) => sys.rotateMin && rotation.length && turns > 0 ? rotation[(turns - 1) % rotation.length] : saved;

let day = [];   // [{scene, mode, night, why}] x 1440, each minute as its last second (the device checks once a second)
function simulate() {
  day = []; blocked = new Set();
  if (!w) return;
  restart();
  for (let m = 0; m < 1440; m++) {
    const st = advance(m * 60000 + 59000), mode = st & 3, night = !!(st & 16), turns = w.sim_turns();
    const why = mode === 2 ? '비행기 진입(6도 이상)' : night ? '밤 ' + sys.nightFrom + '–' + sys.nightTo + '시: 돌리기 멈춤·밝기 ' + sys.nightBri
      : sys.rotateMin ? '돌리기 ' + rotName(sys.rotateMin) + (mode === 1 ? ' + 비행 예고 띠' : '') : '돌리기 꺼짐 → 직접 만든 페이스';
    day.push({ scene: mode === 2 ? 'flight' : faceFor(turns), mode, night, turns, why });
  }
  // 밤 뒤 첫 전환: 밤이 끝난 뒤 처음으로 돌리기가 넘어간 분
  const end = day.findIndex((d, m) => m > 0 && day[m - 1].night && !d.night);
  const first = end < 0 ? -1 : day.findIndex((d, m) => m >= end && d.turns > day[m - 1].turns);
  document.getElementById('first').textContent = first < 0 ? '' : '밤 뒤 첫 전환 ' + String(Math.floor(first / 60)).padStart(2, '0') + ':' + String(first % 60).padStart(2, '0');
  document.body.dataset.first = first;
}

// 상속 펼치기(09, ADR-0008): h12 는 항목 → 페이스 → 시스템. 페이스 키는 기기 파서가 풀고 시스템 값은 그릴 때 푼다.
const resolve = (s) => ({ ...s, items: s.items.map((it) => it.t === 'clock' ? { ...it, h12: it.h12 ?? s.h12 ?? sys.h12 } : it) });

function mockFixed(s) {   // 고정 장면은 시뮬레이터에 없다: 목업
  cx.fillStyle = '#000'; cx.fillRect(0, 0, 240, 240); cx.textAlign = 'center';
  for (let y = 0; y < 21; y++) for (let x = 0; x < 21; x++) if ((x * 7 + y * 13 + x * y) % 3 === 0 || (x < 7 && y < 7) || (x > 13 && y < 7) || (x < 7 && y > 13)) { cx.fillStyle = '#fff'; cx.fillRect(57 + x * 6, 30 + y * 6, 6, 6); }
  cx.fillStyle = '#fff'; cx.font = '14px sans-serif';
  cx.fillText(s.id === 'ip' ? '192.0.2.10 (가짜)' : s.id === 'portal' ? 'SmallTV-setup 에 접속' : '복구 모드 — /update', 120, 180);
  cx.fillStyle = '#888'; cx.font = '11px sans-serif'; cx.fillText('고정 장면 · 꾸밀 수 없음 (목업)', 120, 200);
}

function paint() {
  const t = Math.floor(vt / 60) % 1440, hh = Math.floor(t / 60), mm = t % 60, d = day[t] ?? { scene: saved, why: '', night: false };
  let s = fixedNow ? byId[fixedNow] : byId[d.scene], bl = sys.bri;
  if (fixedNow || !w) { mockFixed(s); }
  else {
    const st = advance(Math.floor(vt) * 1000), mode = st & 3;
    s = byId[mode === 2 ? 'flight' : faceFor(w.sim_turns())];
    if (s.screen) w.sim_screen(put(JSON.stringify(resolve(s.screen))));
    paint565(cx, new Uint16Array(w.memory.buffer, w.sim_draw(1), 240 * 240));
    bl = w.sim_backlight();
  }
  document.getElementById('screen').style.filter = bl < sys.bri ? 'brightness(' + (bl / Math.max(sys.bri, 1)).toFixed(2) + ')' : '';
  document.getElementById('clock').textContent = String(hh).padStart(2, '0') + ':' + String(mm).padStart(2, '0') + ':' + String(Math.floor(vt) % 60).padStart(2, '0');
  document.getElementById('why').textContent = fixedNow ? '고정 장면: ' + byId[fixedNow].trig : s.name + ' — ' + d.why;
  document.querySelectorAll('.scene').forEach((e) => e.classList.toggle('now', e.dataset.id === (fixedNow || s.id)));
  drawTimeline(t);
  document.body.dataset.painted = '1';
}

// ---- 시간 막대 -------------------------------------------------------------------------------------
const tl = document.getElementById('tl'), tx = tl.getContext('2d');
function drawTimeline(now) {
  tx.clearRect(0, 0, 1440, 86);
  for (let m = 0; m < day.length; m++) {
    const d = day[m];
    tx.fillStyle = byId[d.scene].color; tx.fillRect(m, 0, 1, 34);
    if (d.night) { tx.fillStyle = '#4b5bab'; tx.fillRect(m, 38, 1, 14); }
    if (d.mode) { tx.fillStyle = d.mode === 2 ? '#f44747' : '#f4a447'; tx.fillRect(m, 56, 1, 12); }
  }
  for (const f of blocked) { tx.fillStyle = '#777'; tx.fillRect(f, 56, 3, 12); }   // 밤에 막힌 비행(폴 없음)
  const ink = getComputedStyle(document.body);   // axis and the now marker in the theme's text colours
  tx.fillStyle = ink.color; tx.globalAlpha = .7; tx.font = '11px sans-serif'; tx.textAlign = 'center';
  for (let h = 0; h <= 24; h += 2) { tx.fillRect(Math.min(h * 60, 1439), 70, 1, 4); tx.fillText(h, Math.min(Math.max(h * 60, 6), 1432), 84); }
  tx.globalAlpha = 1; tx.fillStyle = ink.color; tx.fillRect(now - 1, 0, 3, 70);
}
tl.onclick = (e) => { vt = Math.floor(e.offsetX / tl.clientWidth * 1440) * 60; fixedNow = null; paint(); };

// ---- 왼쪽 장면 목록 ---------------------------------------------------------------------------------
function renderList() {
  const el = (id, extra) => '<div class="item scene' + (id === selId ? ' sel' : '') + '" role="option" tabindex="0" aria-selected="' + (id === selId) + '" data-id="' + id + '"><span class="sw" style="background:' + (byId[id].color || '#666') + '"></span>' + byId[id].name + extra + '</div>';
  document.getElementById('list').innerHTML = '<h3>페이스</h3>' +
    FACES.map((f) => el(f.id, f.cond ? ' <span class="lock">조건 진입</span>' : rotation.includes(f.id) ? ' <span class="lock">돌리기 ' + (rotation.indexOf(f.id) + 1) + '</span>' : '')).join('') +
    '<h3>고정 장면</h3>' + FIXED.map((f) => el(f.id, ' <span class="lock">🔒</span>')).join('') +
    '<p class="note">고정 장면은 스토리보드에서 바꿀 수 없어요. 누르면 미리보기만 해요. 페이스를 두 번 누르면(Shift+Enter) 레이아웃 편집기.</p>';
  document.querySelectorAll('.scene').forEach((e) => e.onclick = () => { selId = e.dataset.id; fixedNow = byId[selId].trig ? selId : null; renderAll(); });
  // Keyboard: Enter / Space = a click (select), Shift+Enter = a double click (screen editor).
  document.querySelectorAll('.scene').forEach((e) => e.onkeydown = (ev) => {
    if (ev.key !== 'Enter' && ev.key !== ' ') return;
    ev.preventDefault();
    const id = e.dataset.id;
    if (ev.shiftKey && ev.key === 'Enter') e.ondblclick(); else { e.onclick(); document.querySelector('.scene[data-id="' + id + '"]')?.focus(); }
  });
  // 두 번 누르면 그 페이스의 화면 파일을 레이아웃 편집기로(확장이 연다). 비행·고정 장면은 화면 파일이 없다.
  document.querySelectorAll('.scene').forEach((e) => e.ondblclick = () => {
    const s = byId[e.dataset.id];
    if (!s.screen) { document.getElementById('why').textContent = s.name + ': 화면 파일이 없어 편집기로 못 연다(펌웨어 고정)'; return; }
    if (vsc) vsc.postMessage({ type: 'editFace', id: s.id }); else document.body.dataset.editFace = s.id;
  });
}

// ---- 오른쪽: 장면·전환·설정 ---------------------------------------------------------------------------
const H12 = (v) => v === undefined ? '상속' : v ? '12' : '24';
function renderScene() {
  const s = byId[selId], box = document.getElementById('scene');
  if (s.trig) { box.innerHTML = '<p><b>' + s.name + '</b> 🔒<br><span class="note">진입: ' + s.trig + '. 시스템이 띄우고 꾸밀 수 없어요.</span></p>'; return; }
  if (!s.screen) { box.innerHTML = '<p><b>' + s.name + '</b><br><span class="note">조건으로만 들어온다(아래 전환 조건). 칸·컴포넌트는 펌웨어 고정, 그림은 기기 flightRender(지도 없음).</span></p>'; return; }
  const inRot = rotation.includes(s.id);
  let h = '<p><b>' + s.name + '</b> <label><input type="checkbox" id="inrot" ' + (inRot ? 'checked' : '') + '> 돌리기에 넣기</label>' +
    (inRot ? ' <button id="up">↑</button><button id="dn">↓</button>' : '') +
    (s.id === 'file' ? '<br><span class="note">지금 기기는 직접 만든 페이스를 자동 전환에 못 넣어요(face_rotate.h — 파일을 다시 읽어야 함). 이 페이스가 PUT /api/screen 으로 나가요.</span>'
      : '<br><span class="note">내장 페이스: bg·시계별 h12 편집과 돌리기 구성원·순서는 스튜디오 미리보기에만(기기 키 없음).</span>') + '</p>';
  const sc = s.screen, opt = (cls, i, v) => '<select data-i="' + i + '" class="' + cls + '">' + ['상속', '12', '24'].map((o) => '<option ' + (o === H12(v) ? 'selected' : '') + '>' + o + '</option>').join('') + '</select> ';
  h += '<table><tr><th>키</th><th>층</th><th>값</th></tr><tr><td>bg</td><td><span class="layer">페이스</span></td><td><input type="color" id="bg" value="' + sc.bg + '"></td></tr>' +
    '<tr><td>layout</td><td><span class="layer">페이스</span></td><td>' + (sc.layout ?? '없음 (x·y)') + ' <span class="note">(레이아웃 편집기에서)</span></td></tr>' +
    '<tr><td>h12</td><td><span class="layer">페이스</span></td><td>' + opt('h12', -1, sc.h12) + '<span class="inh">' + (sc.h12 === undefined ? '= ' + (sys.h12 ? 12 : 24) + '시 ← 시스템' : '덮어씀') + '</span></td></tr>' +
    '<tr><td>c</td><td><span class="layer">페이스</span></td><td>' + (sc.c ?? '없음') + '</td></tr>';
  sc.items.forEach((it, i) => {
    if (it.t !== 'clock') return;
    const up = sc.h12 !== undefined ? '페이스' : '시스템', eff = it.h12 ?? sc.h12 ?? sys.h12;
    h += '<tr><td>clock #' + (i + 1) + ' h12</td><td><span class="layer">컴포넌트</span></td><td>' + opt('h12', i, it.h12) +
      '<span class="inh">' + (it.h12 === undefined ? '= ' + (eff ? 12 : 24) + '시 ← ' + up : '덮어씀') + '</span></td></tr>' +
      '<tr><td>clock #' + (i + 1) + ' c</td><td><span class="layer">컴포넌트</span></td><td>' + (it.c ?? sc.c) + ' <span class="inh">' + (it.c === undefined ? '← 페이스' : '덮어씀') + '</span>' + (it.slot ? ' · 칸 ' + it.slot : '') + '</td></tr>';
  });
  box.innerHTML = h + '</table>';
  document.getElementById('inrot').onchange = (e) => { e.target.checked ? rotation.push(s.id) : rotation.splice(rotation.indexOf(s.id), 1); changed(); };
  const mv = (d) => { const i = rotation.indexOf(s.id), j = i + d; if (j < 0 || j >= rotation.length) return; [rotation[i], rotation[j]] = [rotation[j], rotation[i]]; changed(); };
  if (inRot) { document.getElementById('up').onclick = () => mv(-1); document.getElementById('dn').onclick = () => mv(1); }
  document.getElementById('bg').oninput = (e) => { s.screen.bg = e.target.value.toUpperCase(); paint(); };
  box.querySelectorAll('.h12').forEach((e) => e.onchange = () => { const it = +e.dataset.i < 0 ? s.screen : s.screen.items[+e.dataset.i]; if (e.value === '상속') delete it.h12; else it.h12 = e.value === '12'; changed(); });
}

function renderTrans() {
  const rows = [
    ['페이스 → 다음 페이스', '돌리기 <select id="rot">' + [0, 255, 1, 5, 10, 30].map((v) => '<option value="' + v + '" ' + (v === sys.rotateMin ? 'selected' : '') + '>' + rotName(v) + '</option>').join('') + '</select> 순서: ' + (rotation.map((r) => byId[r].name).join(' → ') || '(없음)'), '시스템'],
    ['모든 페이스 (멈춤)', '밤 <input type="number" id="nf" min="0" max="23" value="' + sys.nightFrom + '" style="width:4em">시 ~ <input type="number" id="nt" min="0" max="23" value="' + sys.nightTo + '" style="width:4em">시: 돌리기 멈춤, 비행 막힘, 밝기 <input type="number" id="nb" min="0" max="255" value="' + sys.nightBri + '" style="width:4em">', '시스템'],
    ['지금 페이스 + 띠', '비행 예고: 6도 이상으로 지날 비행기가 16 km 앞 (띠만 덮음)', '빌드 상수'],
    ['지금 페이스 → 비행', '비행기가 지평선 위 6도 이상, 최소 30 s, 5도 아래면 돌아옴', '빌드 상수'],
    ['지금 페이스 (상태 띠)', '와이파이 끊김: 장면은 그대로, 상태 칸만 바뀜', '—'],
    ...FIXED.map((f) => ['→ ' + f.name + ' 🔒', f.trig, '고정']),
  ];
  document.getElementById('trans').innerHTML = '<tr><th>전환</th><th>조건</th><th>정하는 곳</th></tr>' + rows.map((r) => '<tr><td>' + r[0] + '</td><td>' + r[1] + '</td><td><span class="layer">' + r[2] + '</span></td></tr>').join('');
  document.getElementById('rot').onchange = (e) => { sys.rotateMin = +e.target.value; changed(); };
  for (const [id, k, hi] of [['nf', 'nightFrom', 23], ['nt', 'nightTo', 23], ['nb', 'nightBri', 255]]) document.getElementById(id).onchange = (e) => { sys[k] = Math.max(0, Math.min(hi, Math.round(+e.target.value) || 0)); changed(); };
}

function renderSettings() {
  const users = FACES.filter((f) => f.screen).flatMap((f) => f.screen.items.filter((it) => it.t === 'clock' && it.h12 === undefined && f.screen.h12 === undefined).map(() => f.name));
  const rows = [
    ['tz', 'UTC+' + sys.tz + ' (고정 오프셋 — 남은 질문 5)', '시각을 쓰는 모든 것'],
    ['bri', sys.bri, '모든 장면'], ['night_from/to·night_bri', sys.nightFrom + '–' + sys.nightTo + '시, ' + sys.nightBri, '돌리기·비행·밝기'],
    ['rotate_min', rotName(sys.rotateMin), '돌리기'],
    ['h12', '<select id="sh12"><option ' + (!sys.h12 ? 'selected' : '') + '>24</option><option ' + (sys.h12 ? 'selected' : '') + '>12</option></select>', users.length ? '상속하는 시계: ' + users.join(', ') : '상속하는 시계 없음'],
  ];
  document.getElementById('settings').innerHTML = '<tr><th>시스템 키</th><th>값</th><th>내려받는 곳</th></tr>' + rows.map((r) => '<tr><td>' + r[0] + '</td><td>' + r[1] + '</td><td class="inh">' + r[2] + '</td></tr>').join('') +
    '<tr><td colspan="3" class="note">시각·위치·밤·밝기·돌리기·폴 주기는 함께 보는 조건이라 시스템 전용, 아래에서 못 덮어씀. h12 만 페이스·컴포넌트가 덮어씀(항목 → 페이스 → 시스템), 색 c 는 항목 → 페이스(ADR-0008).</td></tr>';
  document.getElementById('sh12').onchange = (e) => { sys.h12 = e.target.value === '12'; changed(); };
}

// ---- 기기로: 확장이 storyboardRequests 로 요청을 만들고, 보여 준 뒤 확인을 받아 보낸다 -----------------------
document.getElementById('send').onclick = () => {
  const msg = { type: 'send', sys: { bri: sys.bri, nightBri: sys.nightBri, nightFrom: sys.nightFrom, nightTo: sys.nightTo, rotateMin: sys.rotateMin, h12: sys.h12 },
    fileScreen: JSON.stringify(byId.file.screen) };   // 상속은 기기가 그릴 때 푼다
  if (vsc) vsc.postMessage(msg); else document.getElementById('sent').textContent = '(브라우저: 확장 없음) ' + JSON.stringify(msg);
};
window.addEventListener('message', (e) => { if (e.data?.type === 'sent') document.getElementById('sent').textContent = e.data.text; });

// ---- 빨리 감기 ---------------------------------------------------------------------------------------
document.getElementById('speeds').innerHTML = [1, 60, 600, 3600].map((s) => '<button data-s="' + s + '">×' + s + '</button>').join('');
const markSpeed = () => document.querySelectorAll('#speeds button').forEach((b) => b.classList.toggle('on', +b.dataset.s === speed));
document.querySelectorAll('#speeds button').forEach((b) => b.onclick = () => { speed = +b.dataset.s; markSpeed(); });
document.getElementById('play').onclick = (e) => { playing = !playing; e.target.textContent = playing ? '❚❚' : '▶'; if (playing) fixedNow = null; };
document.getElementById('addFl').onclick = () => { flights.push(Math.floor(vt / 60) % 1440); changed(); };
document.getElementById('clrFl').onclick = () => { flights = []; changed(); };
let last = performance.now();
(function tick(now) { if (playing) { vt = (vt + (now - last) / 1000 * speed) % 86400; paint(); } last = now; requestAnimationFrame(tick); })(last);

function changed() { simulate(); renderAll(); }
function renderAll() { renderList(); renderScene(); renderTrans(); renderSettings(); paint(); }
// 주소 해시로 시작 상태(스크린샷용): #t=06:29&sel=clock
const q = new URLSearchParams(location.hash.slice(1));
if (q.get('t')) { const [h, m] = q.get('t').split(':').map(Number); vt = (h * 60 + m) * 60 + 59; }
if (q.get('sel')) { selId = q.get('sel'); fixedNow = byId[selId]?.trig ? selId : null; }
markSpeed(); simulate(); renderAll();
})();
</script>
</body>
</html>`;
}
