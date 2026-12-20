// Picture files for the device (docs/reference/asset-format.md, lib/core/src/asset.h): everything heavy happens here, on the
// PC, so the device only copies runs. No DOM: test/page/asset_roundtrip.test.mjs runs it in node against the wasm decoder.

export const MAX_W = 240, MAX_H = 240, MAX_FRAMES = 255, MAX_COLORS = 64, MAX_FILE = 262144;
export const COMPANION_PX = 36, COMPANION_TICK_MS = 200;   // render.h: the companion box and its frame clock
export const FS_BYTES = 2016 * 1024;                       // LittleFS on every board (.ld _FS_start.._FS_end)

const CRC = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xEDB88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; });
export function crc32(b) {
  let c = 0xFFFFFFFF;
  for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

export const to565 = ([r, g, b]) => ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
export const from565 = (p) => [((p >> 11) << 3) | (p >> 13), (((p >> 5) & 63) << 2) | ((p >> 9) & 3), ((p & 31) << 3) | ((p >> 2) & 7)];
export const hex = ([r, g, b]) => '#' + [r, g, b].map((v) => v.toString(16).padStart(2, '0')).join('');
export const unhex = (s) => [1, 3, 5].map((i) => parseInt(s.slice(i, i + 2), 16));

// The frame order the device plays: loop and once as drawn, pingpong as 0..n-1 then n-2..1 (rows shared, so the
// way back costs only its row table).
export function sequence(n, loop) {
  const s = [...Array(n).keys()];
  if (loop === 'pingpong') for (let i = n - 2; i > 0; i--) s.push(i);
  return s;
}

// doc: { w, h, palette: ['#rrggbb', ...], frames: [Uint8Array(w*h) of palette indices], ms, transparent, loop }
// -> Uint8Array. Each distinct row's runs are stored once; every frame row points at them.
export function encode(doc) {
  const { w, h, palette, frames, ms } = doc;
  const seq = sequence(frames.length, doc.loop);
  if (w < 1 || w > MAX_W || h < 1 || h > MAX_H) throw new Error(`size ${w}x${h}: 1..240 each`);
  if (seq.length < 1 || seq.length > MAX_FRAMES) throw new Error(`${seq.length} frames: 1..${MAX_FRAMES}`);
  if (palette.length < 1 || palette.length > MAX_COLORS) throw new Error(`${palette.length} colors: 1..${MAX_COLORS}`);
  const nc = palette.length, table = 16 + 2 * nc;
  const rows = new Map(), runs = [];
  let at = table + 4 * seq.length * h;
  const offs = new Uint32Array(seq.length * h);
  seq.forEach((f, k) => {
    const px = frames[f];
    for (let y = 0; y < h; y++) {
      const r = [];
      for (let x = 0; x < w;) {
        const v = px[y * w + x];
        let n = 1;
        while (x + n < w && n < 256 && px[y * w + x + n] === v) n++;
        r.push(n - 1, v);
        x += n;
      }
      const key = String.fromCharCode(...r);
      if (!rows.has(key)) { rows.set(key, at); runs.push(r); at += r.length; }
      offs[k * h + y] = rows.get(key);
    }
  });
  const out = new Uint8Array(at + 4), v = new DataView(out.buffer);
  out.set([83, 84, 86, 65, 1, (doc.transparent ? 1 : 0) | (doc.loop === 'once' ? 2 : 0)]);
  v.setUint16(6, w, true); v.setUint16(8, h, true); v.setUint16(10, seq.length, true);
  v.setUint16(12, Math.max(1, Math.min(65535, Math.round(ms))), true); out[14] = nc;
  palette.forEach((c, i) => v.setUint16(16 + 2 * i, to565(unhex(c)), true));
  offs.forEach((o, i) => v.setUint32(table + 4 * i, o, true));
  let p = table + 4 * seq.length * h;
  for (const r of runs) { out.set(r, p); p += r.length; }
  v.setUint32(at, crc32(out.subarray(0, at)), true);
  return out;
}

export function head(b) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  if (b.length < 20 || String.fromCharCode(...b.subarray(0, 4)) !== 'STVA') throw new Error('not a .stv file');
  return { flags: b[5], w: v.getUint16(6, true), h: v.getUint16(8, true), n: v.getUint16(10, true), ms: v.getUint16(12, true), nc: b[14] };
}

// What the device makes of it: bytes, the frame rate it can show, room left on the FS. other: bytes of the other
// files (screen, area pack, settings, the other picture file); LittleFS rounds every file up to its 8 KB blocks.
export function budget(bytes, { target, ms, other = 64 * 1024 }) {
  const fps = 1000 / ms, deviceFps = target === 'companion' ? Math.min(fps, 1000 / COMPANION_TICK_MS) : 0;
  const used = Math.ceil(bytes / 8192) * 8192;
  const free = FS_BYTES - other - used;
  const why = bytes > MAX_FILE ? `over the device's ${MAX_FILE / 1024} KB file cap` : free < 0 ? 'does not fit on the FS' : '';
  return { bytes, fps, deviceFps, free, ok: !why, why };
}

// --- import: source frames (RGBA) -> indexed doc ---

// Source frame indices for the output frames: frames[i] lasts durs[i] ms; play [start, end] at speed x, sampled at fps.
export function timeline(durs, { start = 0, end = durs.length - 1, speed = 1, fps = 10 }) {
  const seg = durs.slice(start, end + 1), total = seg.reduce((a, b) => a + b, 0);
  const n = Math.max(1, Math.min(MAX_FRAMES, Math.round((total / speed) * fps / 1000)));
  const out = [];
  for (let i = 0; i < n; i++) {
    let t = (i * 1000 / fps) * speed, k = 0;
    while (k < seg.length - 1 && t >= seg[k]) t -= seg[k++];
    out.push(start + k);
  }
  return out;
}

// Nearest sample at each output cell's centre: crop {x, y, w, h} of src {data, width} onto w x h. That is also the
// grid fit: pixel art blown up or smeared lands back on its cells when w x h is its real size.
export function resample(src, crop, w, h) {
  const out = new Uint8ClampedArray(w * h * 4);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const sx = Math.min(src.width - 1, Math.floor(crop.x + (x + 0.5) * crop.w / w));
      const sy = Math.min(src.height - 1, Math.floor(crop.y + (y + 0.5) * crop.h / h));
      out.set(src.data.subarray((sy * src.width + sx) * 4, (sy * src.width + sx) * 4 + 4), (y * w + x) * 4);
    }
  return out;
}

// Transparent: alpha under 128, or within tol of the key colour.
const clear = (d, i, key, tol) => d[i + 3] < 128 || (key && Math.abs(d[i] - key[0]) + Math.abs(d[i + 1] - key[1]) + Math.abs(d[i + 2] - key[2]) <= tol);

// Median cut over the opaque pixels of all frames -> up to n colours [r, g, b].
export function quantize(frames, n, key, tol) {
  const px = [], all = frames.reduce((a, d) => a + d.length / 4, 0), step = Math.max(1, Math.floor(all / 60000)) * 4;   // ponytail: sampled, a big video still quantizes in a second
  for (const d of frames)
    for (let i = 0; i < d.length; i += step) if (!clear(d, i, key, tol)) px.push([d[i], d[i + 1], d[i + 2]]);
  if (!px.length) return [[0, 0, 0]];
  let boxes = [px];
  while (boxes.length < n) {
    let best = -1, ch = 0, spread = 0;
    boxes.forEach((b, i) => {
      for (let c = 0; c < 3; c++) {
        let lo = 255, hi = 0;
        for (const p of b) { lo = Math.min(lo, p[c]); hi = Math.max(hi, p[c]); }
        if (hi - lo > spread) { spread = hi - lo; best = i; ch = c; }
      }
    });
    if (best < 0) break;   // every box is one colour
    const b = boxes[best].sort((p, q) => p[ch] - q[ch]), m = b.length >> 1;
    boxes.splice(best, 1, b.slice(0, m), b.slice(m));
  }
  return boxes.map((b) => [0, 1, 2].map((c) => Math.round(b.reduce((a, p) => a + p[c], 0) / b.length)));
}

const nearest = (pal, r, g, b) => {
  let best = 0, bd = Infinity;
  pal.forEach((p, i) => { const d = (p[0] - r) ** 2 + (p[1] - g) ** 2 + (p[2] - b) ** 2; if (d < bd) { bd = d; best = i; } });
  return best;
};

// RGBA -> palette indices (+base, so index 0 can be the transparent slot), Floyd-Steinberg when dither.
export function mapFrame(d, w, h, pal, { dither = false, key = null, tol = 0, base = 0 } = {}) {
  const out = new Uint8Array(w * h), err = new Float32Array(w * h * 3);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const i = y * w + x;
      if (clear(d, i * 4, key, tol)) { out[i] = 0; continue; }
      const c = [0, 1, 2].map((k) => Math.max(0, Math.min(255, d[i * 4 + k] + err[i * 3 + k])));
      const q = nearest(pal, c[0], c[1], c[2]);
      out[i] = q + base;
      if (!dither) continue;
      for (let k = 0; k < 3; k++) {
        const e = c[k] - pal[q][k];
        const add = (dx, dy, f) => { const xx = x + dx, yy = y + dy; if (xx >= 0 && xx < w && yy < h) err[(yy * w + xx) * 3 + k] += e * f; };
        add(1, 0, 7 / 16); add(-1, 1, 3 / 16); add(0, 1, 5 / 16); add(1, 1, 1 / 16);
      }
    }
  return out;
}

// src: [{data, width, height, ms}] -> doc. o: start, end, speed, fps, loop, crop, w, h, colors, dither, key, tol, transparent.
export function importFrames(src, o) {
  const pick = timeline(src.map((f) => f.ms || 100), o);
  const rgba = pick.map((k) => resample(src[k], o.crop, o.w, o.h));
  const transparent = o.transparent;
  if (!transparent) o = { ...o, key: null };
  const pal = quantize(rgba, Math.max(1, o.colors - (transparent ? 1 : 0)), o.key, o.tol);
  const frames = rgba.map((d) => mapFrame(d, o.w, o.h, pal, { dither: o.dither, key: o.key, tol: o.tol, base: transparent ? 1 : 0 }));
  if (!transparent) frames.forEach((f, i) => f.forEach((v, j) => { if (rgba[i][j * 4 + 3] < 128) f[j] = nearest(pal, 0, 0, 0); }));
  const palette = (transparent ? [[0, 0, 0]] : []).concat(pal).map(hex);
  return { w: o.w, h: o.h, palette, frames, ms: 1000 / o.fps, transparent, loop: o.loop };
}
