// usage: node wasm_golden.mjs NATIVE_DIR screen.json...   (WASM_GOLDEN_FLIP=1 flips one wasm pixel: must fail)
import { readFileSync } from 'node:fs';
const basename = (f) => f.replaceAll('/', '_');   // render_dump's names: every features/<name>/face.json is face.json

const [dir, ...files] = process.argv.slice(2);
const wasmPath = new URL('../studio/renderer.wasm', import.meta.url);
let bytes;
try { bytes = readFileSync(wasmPath); } catch { console.error('wasm_golden: studio/renderer.wasm missing (scripts/build_wasm.sh)'); process.exit(1); }
const { instance } = await WebAssembly.instantiate(bytes, {});
const w = instance.exports;
const mem = () => new Uint8Array(w.memory.buffer);
const parse = (buf) => { mem().set(buf, w.in_buf()); return w.parse(buf.length); };
const frame = () => Buffer.from(mem().slice(w.render(), w.render() + 240 * 240 * 2));

let fail = 0;
for (const f of files) {
  const json = readFileSync(f);
  if (parse(json) !== 0) { console.error(`parse failed: ${f}`); fail++; continue; }
  for (const [hh, mm] of [[9, 15], [13, 5]]) for (let sc = 0; sc < 5; sc++) {   // same times as render_dump
    w.set_frame(sc, hh, mm);
    const got = frame();
    if (process.env.WASM_GOLDEN_FLIP) got[0] ^= 1;
    const t = String(hh * 100 + mm).padStart(4, '0');
    const want = readFileSync(`${dir}/${basename(f)}.${t}.${sc}.rgb565`);
    const ok = got.equals(want);
    console.log(`${ok ? 'ok  ' : 'FAIL'} ${basename(f)} ${t} scenario ${sc}`);
    if (!ok) fail++;
  }
  // The run (render_dump): leave the face, enter it at 3779000 ms, then 40 frames 100 ms apart.
  parse(Buffer.from('{"v":1,"bg":"#000000","items":[]}')); w.render();
  parse(json); w.set_frame(0, 9, 15);
  let got;
  for (let i = 0; i <= 40; i++) { w.set_ms(3779000 + i * 100); got = frame(); }
  if (process.env.WASM_GOLDEN_FLIP) got[0] ^= 1;
  const ok = got.equals(readFileSync(`${dir}/${basename(f)}.run.rgb565`));
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${basename(f)} run (entered at 3779000 ms, 40 frames)`);
  if (!ok) fail++;
}

// parse_error_keeps_last: a bad file is refused with a name and the previous screen still renders identically.
const good = readFileSync(files[0]);
parse(good); w.set_frame(0, 9, 15);
const before = frame();
const bad = Buffer.from('{"v":1,'); // syntax error
const e = parse(bad);
const name = Buffer.from(mem().slice(w.err_name(e), w.err_name(e) + 16)).toString().split('\0')[0];
const same = e !== 0 && frame().equals(before);
console.log(`${same ? 'ok  ' : 'FAIL'} parse_error_keeps_last (${name})`);
if (!same) fail++;

// item_box: in range writes the box, out of range writes nothing; both return the item count.
parse(Buffer.from('{"v":1,"bg":"#000000","items":[{"t":"clock","x":0,"y":86,"c":"#FFFFFF","h12":false},{"t":"rect","x":0,"y":200,"w":240,"h":4,"c":"#303030"}]}'));   // [clock, rect 0,200,240,4]
const p = w.in_buf();
const box = () => Array.from(new Int16Array(w.memory.buffer, p, 4));
const boxes = [1, 2, -1, 16].map((i) => { new Int16Array(w.memory.buffer, p, 4).fill(-7); return [w.item_box(i, p), box()]; });
const boxOk = JSON.stringify(boxes) === JSON.stringify([[2, [0, 200, 240, 4]], ...[2, -1, 16].map(() => [2, [-7, -7, -7, -7]])]);
console.log(`${boxOk ? 'ok  ' : 'FAIL'} item_box ${JSON.stringify(boxes)}`);
if (!boxOk) fail++;

if (fail) { console.error(`wasm_golden: ${fail} FAILED`); process.exit(1); }
console.log('wasm_golden: OK');
