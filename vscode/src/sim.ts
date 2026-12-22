// Simulator webview page (no vscode import; spec 5): studio/sim_api.cpp in renderer.wasm runs lib/transit's flight
// plan, face rotation and night rule on a virtual clock. One synthetic aircraft (studio/sim_near.json) goes in at
// the start: preview strip -> flight view -> back to the face. vscode/test/webview_pages.mjs writes it for a browser.
import { paintJs } from './preview';
import { feedFake, srcNames } from './screen';

// The forecast sample's first hour (test/data/open-meteo-forecast.json): 2026-11-16 12:00 KST, as tools/sim_dump.cpp.
export const simStartUtc = 1794798000, simTz = 9 * 3600;

export interface SimData { screen: string; forecast: string; near: string; startUtc: number; tz: number }

export function simHtml(o: { wasmUri: string; csp: string; nonce: string; css?: string } & SimData): string {
  const data = JSON.stringify({ screen: o.screen, forecast: o.forecast, near: o.near, utc0: o.startUtc, tz: o.tz }).replace(/</g, '\\u003c');
  return `<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${o.nonce}' 'wasm-unsafe-eval'; connect-src ${o.csp}; style-src 'unsafe-inline';">
<title>SmallTV 시뮬레이터</title><style>
${o.css ?? ''}
body { padding: var(--ui-s3) var(--ui-s4); display: flex; gap: var(--ui-s5); flex-wrap: wrap; }
.row { margin: var(--ui-s2) 0; } .row + .row { margin-top: 0; }
#screen { width: 480px; height: 480px; }
#clock { font: 600 20px var(--ui-mono); font-variant-numeric: tabular-nums; }
#settings { margin-top: var(--ui-s3); padding-top: var(--ui-s2); border-top: 1px solid var(--ui-line); }
ol { margin: var(--ui-s1) 0; padding-left: 20px; font: 12px var(--ui-mono); }
#logbox h2 { margin-top: 0; }
</style></head><body>
<main>
  <canvas id="screen" class="device" width="240" height="240" aria-label="기기 화면"></canvas>
  <div class="row"><span id="clock">--:--:--</span><span id="state" class="note"></span></div>
  <div class="row"><button id="play" class="icon" aria-label="재생/멈춤">❚❚</button><span class="note">배속</span><span id="speeds" class="group"></span>
    <button id="fly" class="primary" style="margin-left:auto">합성 비행 하나 넣기</button><button id="restart">처음부터</button></div>
  <div class="row" id="settings"><label>돌리기 <select id="rot"><option value="0">꺼짐</option><option value="255">30초</option><option value="1" selected>1분</option><option value="5">5분</option><option value="10">10분</option><option value="30">30분</option></select></label>
    <label>밤 <input id="nf" type="number" min="0" max="23" value="0" style="width:3.5em">시 ~ <input id="nt" type="number" min="0" max="23" value="6" style="width:3.5em">시</label>
    <label>테마 <select id="th"><option value="0" selected>자동 (06~18시)</option><option value="1">어두움</option><option value="2">밝음</option></select></label></div>
  <p id="status" class="note" role="status"></p>
</main>
<section id="logbox" style="flex: 1 1 260px">
  <h2>전환 기록 <span class="note">(가상 시각)</span></h2><ol id="log"></ol>
  <p class="note">합성 비행: 동쪽 12 km, 서쪽으로 180 kt, 2,500 ft, 지도 없음(위치 없음). 날씨는 test/data 표본. 차트(src)는 가짜 중계 응답. 시간대는 고정 오프셋.</p>
</section>
<script nonce="${o.nonce}">
${paintJs}
${srcNames}
${feedFake}
const D = ${data};
const $ = (id) => document.getElementById(id);
const MODES = ['시계(페이스)', '비행 예고 띠', '비행기 화면'];
const cstr = (p) => { const b = new Uint8Array(w.memory.buffer, p); return new TextDecoder().decode(b.slice(0, b.indexOf(0))); };
const enc = new TextEncoder(), cx = $('screen').getContext('2d');
let w, ms = 0, speed = 1, playing = true, prev = -1, last = performance.now();
const put = (t) => { const b = enc.encode(t); new Uint8Array(w.memory.buffer, w.sim_buf(), b.length).set(b); return b.length; };
const hms = (s) => { const t = ((s % 86400) + 86400) % 86400; return [t / 3600, t / 60 % 60, t % 60].map((v) => String(Math.floor(v)).padStart(2, '0')).join(':'); };
const now = () => hms(D.utc0 + D.tz + Math.floor(ms / 1000));
function log(text) { const li = document.createElement('li'); li.textContent = now() + '  ' + text; $('log').append(li); }
function fly() { const r = w.sim_fix(put(D.near), ms); log(r === -2 ? '비행 응답 없음: 밤·백라이트 0 이라 폴하지 않음' : r < 0 ? '비행 응답 거절' : '합성 비행 응답 도착'); }
function restart() {
  w.sim_set(160, 40, +$('nf').value, +$('nt').value, +$('rot').value);
  if (w.sim_theme) w.sim_theme(+$('th').value);   // an older renderer.wasm: the look before themes
  w.sim_reset(); ms = 0; prev = -1; $('log').textContent = '';
  if (w.sim_screen(put(D.screen)) !== 0) $('status').textContent = '화면 파일 파싱 거절';
  try { feedFake(w, JSON.parse(D.screen)); } catch (e) {}   // charts: made-up relay answers per src
  w.sim_step(D.utc0, D.tz, 0);
  w.sim_weather(put(D.forecast));
  frame(); fly();
}
function frame() {
  const st = w.sim_step((D.utc0 + Math.floor(ms / 1000)) >>> 0, D.tz, ms >>> 0), mode = st & 3;
  if (mode !== prev) { if (prev >= 0) log(MODES[prev] + ' → ' + MODES[mode]); prev = mode; }
  paint565(cx, new Uint16Array(w.memory.buffer, w.sim_draw(0), 240 * 240));
  const bl = w.sim_backlight();
  $('screen').style.filter = bl >= 160 ? '' : 'brightness(' + (bl / 160).toFixed(2) + ')';
  $('clock').textContent = now();
  $('state').textContent = MODES[mode] + (mode === 2 ? '' : ' · ' + (cstr(w.sim_face_label()) || '직접 만든 페이스')) + (st & 16 ? ' · 밤' : '') + ' · 백라이트 ' + bl + ' · ' + (ms / 1000).toFixed(0) + ' s';
  document.body.dataset.mode = mode;
}
$('speeds').innerHTML = [1, 60, 600, 3600].map((s) => '<button data-s="' + s + '">×' + s + '</button>').join('');
const mark = () => document.querySelectorAll('#speeds button').forEach((b) => b.classList.toggle('on', +b.dataset.s === speed));
document.querySelectorAll('#speeds button').forEach((b) => b.onclick = () => { speed = +b.dataset.s; mark(); });
(async () => {
  try { w = (await WebAssembly.instantiate(await (await fetch(${JSON.stringify(o.wasmUri)})).arrayBuffer(), {})).instance.exports; }
  catch (e) { $('status').className = 'err'; $('status').textContent = 'renderer.wasm 을 못 읽음: ' + e; return; }
  if (!w.sim_face_label) { $('status').className = 'err'; $('status').textContent = 'renderer.wasm 에 시뮬레이터가 없음: scripts/build_wasm.sh 를 다시 돌려 주세요'; return; }
  $('status').textContent = '기기 코드(lib/core) wasm: 비행 계획·돌리기·밤 규칙·렌더러';
  $('play').onclick = () => { playing = !playing; $('play').textContent = playing ? '❚❚' : '▶'; };
  $('fly').onclick = fly; $('restart').onclick = restart;
  for (const id of ['rot', 'nf', 'nt', 'th']) $(id).onchange = restart;
  restart();
  // Address hash for a fixed screenshot: #ms=70000&play=0 (then 1 s steps up to that moment, as at x1).
  const q = new URLSearchParams(location.hash.slice(1));
  if (q.get('play') === '0') { playing = false; $('play').textContent = '▶'; }
  if (q.get('ms')) { const end = +q.get('ms'); while (ms < end) { ms = Math.min(end, ms + 1000); frame(); } }
  mark();
  (function tick(t) { if (playing) { ms += (t - last) * speed; frame(); } last = t; requestAnimationFrame(tick); })(last);
  document.body.dataset.painted = '1';
})();
</script></body></html>`;
}
