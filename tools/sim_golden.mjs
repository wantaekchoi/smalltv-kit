// usage: node sim_golden.mjs NATIVE.rgb565 NATIVE.csv screen.json forecast.json near.json
// The wasm half of scripts/sim_golden.sh: tools/sim_dump.cpp's script through renderer.wasm, frame bytes and states
// compared; then what the script must show (preview -> flight -> clock) and that one x3600-style jump lands on the
// same state and frame as 1 s calls, at the end and inside Flight (where the trail shows when the ticks fell).
// SIM_GOLDEN_FLIP=1 flips one wasm pixel: must fail.
import { readFileSync } from 'node:fs';

const [nativeRgb, nativeCsv, screen, forecast, near] = process.argv.slice(2);
const bytes = readFileSync(new URL('../studio/renderer.wasm', import.meta.url));
const w = (await WebAssembly.instantiate(bytes, {})).instance.exports;
const load = (f) => { const b = readFileSync(f); new Uint8Array(w.memory.buffer, w.sim_buf(), b.length).set(b); return b.length; };
const frame = () => Buffer.from(new Uint8Array(w.memory.buffer, w.sim_draw(0), 240 * 240 * 2));
const utc0 = 1794798000, tz = 9 * 3600;
function start() {
  w.sim_set(160, 40, 0, 6, 1);
  w.sim_reset();
  if (w.sim_screen(load(screen)) !== 0 || w.sim_weather(load(forecast)) !== 0) throw new Error('screen or forecast refused');
  w.sim_step(utc0, tz, 0);
  if (w.sim_fix(load(near), 0) !== 1) throw new Error('relay answer refused');
}

let fail = 0;
const ok = (cond, what) => { console.log(`${cond ? 'ok  ' : 'FAIL'} ${what}`); if (!cond) fail++; };
start();
const want = readFileSync(nativeRgb), csv = [], modes = [];
let bad = 0;
let mid;
for (let s = 0; s <= 360; s++) {
  const st = w.sim_step(utc0 + s, tz, s * 1000);
  if (modes.at(-1)?.[0] !== (st & 3)) modes.push([st & 3, s]);
  if (s % 5) continue;
  const got = frame();
  if (process.env.SIM_GOLDEN_FLIP && s === 60) got[0] ^= 1;
  const i = s / 5;
  if (!got.equals(want.subarray(i * 115200, (i + 1) * 115200))) { bad++; if (bad < 4) console.log(`FAIL frame ${s} s`); }
  if (s === 200) mid = got;
  csv.push(`${s},${st},${w.sim_turns()}`);
}
const last = frame();
ok(bad === 0, `73 frames native = wasm (${bad} differ)`);
ok(csv.join('\n') + '\n' === readFileSync(nativeCsv, 'utf8'), 'states native = wasm');
const names = ['clock', 'preview', 'flight'];
console.log(`     modes: ${modes.map(([m, s]) => `${names[m]}@${s}s`).join(' -> ')}`);
ok(modes.map(([m]) => names[m]).join(' ') === 'preview flight clock', 'preview -> flight -> clock');

// Noon to midnight at 1 min a face: every face comes up, and none reads as night or held (the state's other bits);
// each has its own number and label.
w.sim_reset();
let wrong = 0;
const seen = new Map(), dec = new TextDecoder();
for (let m = 0; m < 720; m++) {
  const st = w.sim_step(utc0 + m * 60, tz, m * 60000);
  if (st & 48) wrong++;
  const b = new Uint8Array(w.memory.buffer, w.sim_face_label?.() ?? 0, 16);
  seen.set(st >> 6, dec.decode(b.slice(0, b.indexOf(0))));
}
ok(wrong === 0, `noon to midnight is not night on any face (${wrong} of 720 minutes said so)`);
ok(seen.size > 4 && new Set(seen.values()).size === seen.size, `${seen.size} faces, each with its label: ${[...seen.values()].join(', ')}`);

// Fast forward: after the fix, one call to the end (and one to 200 s, in Flight). The loop above calls 0 s again
// after the fix (the frame drawn as it arrives); the jump does too, so both tick at the same instants.
for (const [to, seen] of [[360, last], [200, mid]]) {
  start(); w.sim_step(utc0, tz, 0);
  const st = w.sim_step(utc0 + to, tz, to * 1000);
  ok(st === +csv[to / 5].split(',')[1] && frame().equals(seen), `one ${to} s jump = ${to} x 1 s`);
}

// The storyboard's day (night 0-6, rotation 30 min), each minute at its last second: the first face change after
// the night is 06:29, not 06:00 (the hold ends at 05:59:59 and gives a whole interval).
w.sim_set(160, 40, 0, 6, 30); w.sim_reset();
const day0 = 1794754800;   // 2026-11-16 00:00 KST
let turns = -1, first = -1;
for (let m = 0; m < 1440 && first < 0; m++) {
  const ms = m * 60000 + 59000, st = w.sim_step(day0 + ms / 1000, tz, ms), t = w.sim_turns();
  if (m >= 360 && !(st & 16) && turns >= 0 && t > turns) first = m;
  turns = t;
}
ok(first === 6 * 60 + 29, `first change after the night ${String(Math.floor(first / 60)).padStart(2, '0')}:${String(first % 60).padStart(2, '0')}`);

if (fail) { console.error(`sim_golden: ${fail} FAILED`); process.exit(1); }
console.log('sim_golden: OK');
