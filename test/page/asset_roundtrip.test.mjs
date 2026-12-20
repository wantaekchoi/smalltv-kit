// studio/asset.js encodes, the device's decoder (lib/core/src/asset.cpp in studio/renderer.wasm) reads it back.
// Needs the wasm: scripts/build_wasm.sh. node --test test/page/
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { encode, head, sequence, to565, unhex, importFrames, timeline, budget } from '../../studio/asset.js';

const w = (await WebAssembly.instantiate(readFileSync(new URL('../../studio/renderer.wasm', import.meta.url)), {})).instance.exports;
const cstr = (p) => { const m = new Uint8Array(w.memory.buffer, p); return new TextDecoder().decode(m.subarray(0, m.indexOf(0))); };
function load(id, bytes) {
  new Uint8Array(w.memory.buffer, w.asset_buf(id), bytes.length).set(bytes);
  return cstr(w.asset_load(id, bytes.length));
}
const frameBack = (id, f, wd, ht, under) => Array.from(new Uint16Array(w.memory.buffer, w.asset_frame(id, f, under), wd * ht));

let seed = 7;
const rnd = (n) => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) % n);

test('random frames with repeated rows come back pixel for pixel, rows shared', () => {
  const W = 37, H = 23, palette = ['#000000', '#ff0000', '#00ff00', '#0000ff', '#ffffff', '#808080'];
  const frames = [];
  for (let f = 0; f < 5; f++) {
    const px = new Uint8Array(W * H);
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) px[y * W + x] = y % 3 === 0 ? (x >> 3) % 6 : rnd(6);
    if (f > 0) px.set(frames[f - 1].subarray(0, W * 10));   // the top 10 rows did not change
    frames.push(px);
  }
  for (const transparent of [false, true]) {
    const bytes = encode({ w: W, h: H, palette, frames, ms: 125, transparent, loop: 'loop' });
    assert.equal(load(1, bytes), 'ok');
    for (let f = 0; f < 5; f++) {
      const got = frameBack(1, f, W, H, 0x1234);
      const want = Array.from(frames[f], (i) => (transparent && i === 0 ? 0x1234 : to565(unhex(palette[i]))));
      assert.deepEqual(got, want, `frame ${f}`);
    }
    // 40 of the 115 rows repeat earlier ones (the unchanged top rows and the every-third pattern rows).
    const flat = 16 + 2 * palette.length + 4 * 5 * H + 4;
    assert.ok(bytes.length < flat + 2 * 5 * H * W * 0.75, `${bytes.length} B`);
  }
});

test('pingpong plays back through shared rows; once and the head', () => {
  const frames = [0, 1, 2, 3].map((v) => new Uint8Array(4).fill(v));
  const pal = ['#000000', '#111111', '#222222', '#333333'];
  const loop = encode({ w: 2, h: 2, palette: pal, frames, ms: 100, loop: 'loop' });
  const pp = encode({ w: 2, h: 2, palette: pal, frames, ms: 100, loop: 'pingpong' });
  assert.deepEqual(sequence(4, 'pingpong'), [0, 1, 2, 3, 2, 1]);
  assert.equal(pp.length - loop.length, 2 * 2 * 4);   // two more frames: their row tables only
  assert.equal(load(0, pp), 'ok');
  assert.deepEqual([0, 1, 2, 3, 4, 5].map((f) => frameBack(0, f, 2, 2, 0)[0]), [0, 1, 2, 3, 2, 1].map((i) => to565(unhex(pal[i]))));
  const once = encode({ w: 2, h: 2, palette: pal, frames, ms: 100, loop: 'once' });
  assert.deepEqual(head(once), { flags: 2, w: 2, h: 2, n: 4, ms: 100, nc: 4 });
});

test('the device check refuses what it should', () => {
  const frames = [new Uint8Array(40 * 40)];
  const big = encode({ w: 40, h: 40, palette: ['#ffffff'], frames, ms: 100 });
  assert.equal(load(0, big), 'range');   // a companion is at most 36 x 36
  assert.equal(load(1, big), 'ok');      // a picture may be
  big[30] ^= 1;
  assert.equal(load(1, big), 'crc');
  assert.equal(load(1, new Uint8Array(0)), 'ok');   // no file
  assert.equal(w.asset_frame(1, 0, 0), 0);
});

test('import: speed, range and fps pick the frames; transparency and colour count hold', () => {
  assert.deepEqual(timeline([100, 100, 100, 100], { fps: 10 }), [0, 1, 2, 3]);
  assert.deepEqual(timeline([100, 100, 100, 100], { fps: 10, speed: 2 }), [0, 2]);
  assert.deepEqual(timeline([100, 100, 100, 100], { fps: 20, start: 1, end: 2 }), [1, 1, 2, 2]);
  // 8x8 source, a 2x2 grid of colours blown up 4x and one clear quarter -> fit to 2x2, 2 colours + clear.
  const src = { width: 8, height: 8, ms: 100, data: new Uint8ClampedArray(8 * 8 * 4) };
  for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) {
    const q = (y >> 2) * 2 + (x >> 2), c = [[255, 0, 0, 255], [0, 0, 255, 255], [250, 5, 0, 255], [0, 0, 0, 0]][q];
    src.data.set(c, (y * 8 + x) * 4);
  }
  const doc = importFrames([src], { crop: { x: 0, y: 0, w: 8, h: 8 }, w: 2, h: 2, colors: 3, fps: 10, loop: 'loop', transparent: true });
  assert.equal(doc.palette.length, 3);
  assert.deepEqual(Array.from(doc.frames[0]).map((i) => (i ? 'x' : '.')).join(''), 'xxx.');
  assert.equal(doc.frames[0][0], doc.frames[0][2]);   // red and almost-red merge into one colour
  assert.equal(load(0, encode(doc)), 'ok');
  assert.equal(budget(300000, { target: 'picture', ms: 100 }).ok, false);
  assert.equal(budget(1000, { target: 'companion', ms: 50 }).deviceFps, 5);
});
