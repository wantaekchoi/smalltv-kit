// Pixel studio: draw or import frames, see them on the device's own renderer (renderer.wasm, lib/core), save the
// file the device reads (/companion.stv or /picture.stv, docs/reference/asset-format.md). The encoder is studio/asset.js.
import { encode, budget, importFrames, hex, from565, COMPANION_PX, COMPANION_TICK_MS, MAX_COLORS } from './asset.js';

const w = (await WebAssembly.instantiate(await (await fetch('renderer.wasm')).arrayBuffer(), {})).instance.exports;
const $ = (id) => document.getElementById(id);
const cstr = (p) => { const m = new Uint8Array(w.memory.buffer, p); return new TextDecoder().decode(m.subarray(0, m.indexOf(0))); };
const ID = { companion: 0, picture: 1 };
// Inside the VS Code extension (vscode/src/pixel.ts): save, upload and video import go through the host.
const vsc = globalThis.acquireVsCodeApi?.();

const blank = (W, H) => new Uint8Array(W * H);
let doc = { w: 36, h: 36, palette: ['#000000', '#eef2f7', '#4068a8', '#f2c14e', '#e05a47', '#222222'], frames: [blank(36, 36)], transparent: true };
let cur = 0, color = 1, tool = 'pen', undo = [], src = null, tick = 0, bytes = null;

// --- the drawing ---
const zoom = () => Math.max(1, +$('zoom').value || 1);
function drawEditor() {
  const z = zoom(), c = $('edit'), g = c.getContext('2d');
  c.width = doc.w * z; c.height = doc.h * z;
  const paint = (px, alpha) => {
    g.globalAlpha = alpha;
    for (let y = 0; y < doc.h; y++) for (let x = 0; x < doc.w; x++) {
      const i = px[y * doc.w + x];
      if (doc.transparent && i === 0) continue;
      g.fillStyle = doc.palette[i]; g.fillRect(x * z, y * z, z, z);
    }
    g.globalAlpha = 1;
  };
  for (let y = 0; y < doc.h; y++) for (let x = 0; x < doc.w; x++) {   // checker under transparent cells
    g.fillStyle = (x + y) & 1 ? '#c8c8c8' : '#eeeeee'; g.fillRect(x * z, y * z, z, z);
  }
  if ($('onion').checked && cur > 0) paint(doc.frames[cur - 1], 0.3);
  paint(doc.frames[cur], $('onion').checked && cur > 0 ? 0.85 : 1);
  if ($('grid').checked && z >= 6) {
    g.strokeStyle = 'rgba(0,0,0,.15)'; g.lineWidth = 1; g.beginPath();
    for (let x = 0; x <= doc.w; x++) { g.moveTo(x * z + 0.5, 0); g.lineTo(x * z + 0.5, doc.h * z); }
    for (let y = 0; y <= doc.h; y++) { g.moveTo(0, y * z + 0.5); g.lineTo(doc.w * z, y * z + 0.5); }
    g.stroke();
  }
}

function thumb(px) {
  const c = document.createElement('canvas'), s = Math.max(1, Math.floor(48 / Math.max(doc.w, doc.h)));
  c.width = doc.w; c.height = doc.h; c.style.width = doc.w * s + 'px'; c.style.height = doc.h * s + 'px';
  const img = new ImageData(doc.w, doc.h);
  px.forEach((i, k) => {
    if (doc.transparent && i === 0) return;
    const v = parseInt(doc.palette[i].slice(1), 16);
    img.data.set([v >> 16, (v >> 8) & 255, v & 255, 255], k * 4);
  });
  c.getContext('2d').putImageData(img, 0, 0);
  return c;
}

function drawFrames() {
  $('frames').replaceChildren(...doc.frames.map((px, i) => {
    const c = thumb(px);
    if (i === cur) c.className = 'on';
    c.title = `frame ${i + 1}`; c.tabIndex = 0; c.setAttribute('role', 'button'); c.setAttribute('aria-pressed', i === cur);
    c.onclick = () => { cur = i; refresh(); };
    c.onkeydown = (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); c.onclick(); $('frames').children[i]?.focus(); } };
    return c;
  }));
  $('fcount').textContent = `${cur + 1} / ${doc.frames.length}`;
}

function drawPalette() {
  $('pal').replaceChildren(...doc.palette.map((c, i) => {
    const b = document.createElement('button');
    b.style.background = c; b.title = doc.transparent && i === 0 ? '0: transparent' : `${i}: ${c}`;
    if (doc.transparent && i === 0) b.className = 'clear';
    if (i === color) b.classList.add('on');
    b.setAttribute('aria-label', `colour ${b.title}`); b.setAttribute('aria-pressed', i === color);
    b.onclick = () => { color = i; $('color').value = doc.palette[i]; drawPalette(); };
    return b;
  }));
  $('color').value = doc.palette[color] || '#000000';
}

// Everything that shows the doc; the file is encoded once here and shared by the preview and the stats.
let sized = '';
function refresh() {
  if (sized !== `${doc.w}x${doc.h}`) {   // a new size: a zoom that shows it whole
    sized = `${doc.w}x${doc.h}`;
    $('zoom').value = Math.max(1, Math.min(40, Math.floor(440 / Math.max(doc.w, doc.h))));
  }
  cur = Math.min(cur, doc.frames.length - 1);
  color = Math.min(color, doc.palette.length - 1);
  $('transparent').checked = doc.transparent;
  drawEditor(); drawFrames(); drawPalette(); build();
}

const at = (e) => {
  const r = $('edit').getBoundingClientRect(), z = zoom();
  return [Math.floor((e.clientX - r.left) / z), Math.floor((e.clientY - r.top) / z)];
};
function flood(px, x, y, to) {
  const from = px[y * doc.w + x];
  if (from === to) return;
  const st = [[x, y]];
  while (st.length) {
    const [a, b] = st.pop();
    if (a < 0 || b < 0 || a >= doc.w || b >= doc.h || px[b * doc.w + a] !== from) continue;
    px[b * doc.w + a] = to;
    st.push([a + 1, b], [a - 1, b], [a, b + 1], [a, b - 1]);
  }
}
let down = false;
function apply(e) {
  const [x, y] = at(e);
  if (x < 0 || y < 0 || x >= doc.w || y >= doc.h) return;
  const px = doc.frames[cur], erase = tool === 'erase' || e.buttons === 2;
  if (tool === 'pick') { color = px[y * doc.w + x]; drawPalette(); return; }
  if (tool === 'fill') flood(px, x, y, erase ? 0 : color);
  else px[y * doc.w + x] = erase ? 0 : color;
  drawEditor();
}
$('edit').oncontextmenu = (e) => e.preventDefault();
$('edit').onpointerdown = (e) => {
  undo.push({ f: cur, px: doc.frames[cur].slice() }); if (undo.length > 100) undo.shift();
  down = true; $('edit').setPointerCapture(e.pointerId); apply(e);
};
$('edit').onpointermove = (e) => {
  const [x, y] = at(e);
  $('pos').textContent = x >= 0 && y >= 0 && x < doc.w && y < doc.h ? `${x}, ${y}` : '';
  if (down && (tool === 'pen' || tool === 'erase')) apply(e);
};
$('edit').onpointerup = () => { if (down) { down = false; refresh(); } };
const undoOnce = () => {
  const u = undo.pop();
  if (u && doc.frames[u.f] && u.px.length === doc.frames[u.f].length) { doc.frames[u.f] = u.px; cur = u.f; refresh(); }
};
$('undo').onclick = undoOnce;

const setTool = (t) => { tool = t; document.querySelectorAll('#tools [data-tool]').forEach((b) => b.setAttribute('aria-pressed', b.dataset.tool === t)); };
document.querySelectorAll('#tools [data-tool]').forEach((b) => (b.onclick = () => setTool(b.dataset.tool)));
addEventListener('keydown', (e) => {
  if (e.target.tagName === 'INPUT' || e.target.tagName === 'SELECT') return;
  if ((e.ctrlKey || e.metaKey) && e.key === 'z') { e.preventDefault(); undoOnce(); return; }
  const t = { b: 'pen', e: 'erase', g: 'fill', i: 'pick' }[e.key];
  if (t) setTool(t);
});
for (const id of ['zoom', 'onion', 'grid']) $(id).oninput = drawEditor;

$('new').onclick = () => {
  const W = Math.min(240, Math.max(1, +$('nw').value)), H = Math.min(240, Math.max(1, +$('nh').value));
  doc = { ...doc, w: W, h: H, frames: [blank(W, H)] }; cur = 0; undo = []; refresh();
};

// palette
$('color').oninput = () => { if (!(doc.transparent && color === 0)) { doc.palette[color] = $('color').value; refresh(); } };
$('padd').onclick = () => { if (doc.palette.length < MAX_COLORS) { doc.palette.push($('color').value); color = doc.palette.length - 1; refresh(); } };
$('pdel').onclick = () => {   // pixels of the removed colour become 0; the ones above move down by one
  if (doc.palette.length < 2) return;
  const k = color;
  doc.palette.splice(k, 1);
  for (const f of doc.frames) f.forEach((v, i) => { f[i] = v === k ? 0 : v > k ? v - 1 : v; });
  refresh();
};
$('transparent').onchange = () => { doc.transparent = $('transparent').checked; refresh(); };

// frames
$('fadd').onclick = () => { doc.frames.splice(cur + 1, 0, blank(doc.w, doc.h)); cur++; refresh(); };
$('fdup').onclick = () => { doc.frames.splice(cur + 1, 0, doc.frames[cur].slice()); cur++; refresh(); };
$('fdel').onclick = () => { if (doc.frames.length > 1) { doc.frames.splice(cur, 1); refresh(); } };
const move = (d) => {
  const j = cur + d;
  if (j < 0 || j >= doc.frames.length) return;
  [doc.frames[cur], doc.frames[j]] = [doc.frames[j], doc.frames[cur]]; cur = j; refresh();
};
$('fleft').onclick = () => move(-1);
$('fright').onclick = () => move(1);

// --- the device ---
const target = () => $('target').value;
function load(id, b) {
  if (b.length > 262144) return 'size';   // asset_buf holds kAssetMaxFileB
  new Uint8Array(w.memory.buffer, w.asset_buf(id), b.length).set(b);
  return cstr(w.asset_load(id, b.length));
}
function screenJson() {
  const items = [];
  if (target() === 'picture') items.push({ t: 'picture', x: +$('px').value || 0, y: +$('py').value || 0 });
  if (target() === 'companion' || $('clock').checked) items.push({ t: 'clock', x: 30, y: 60, c: '#F2F2F2', size: 76 });
  if (target() === 'companion') items.push({ t: 'companion' });
  return JSON.stringify({ v: 1, bg: '#000000', items });
}
function paintDevice() {
  const b = new TextEncoder().encode(screenJson());
  new Uint8Array(w.memory.buffer, w.in_buf(), b.length).set(b);
  w.parse(b.length);
  w.set_frame(1, 9, 15);
  w.set_companion(tick);
  const px = new Uint16Array(w.memory.buffer, w.render(), 240 * 240), img = new ImageData(240, 240), d = img.data;
  for (let i = 0; i < px.length; i++) { const p = px[i]; d[i * 4] = (p >> 11) << 3; d[i * 4 + 1] = ((p >> 5) & 63) << 2; d[i * 4 + 2] = (p & 31) << 3; d[i * 4 + 3] = 255; }
  $('device').getContext('2d').putImageData(img, 0, 0);
}

function build() {
  const t = target(), fps = Math.max(1, +$('fps').value || 1);
  $('picpos').hidden = t !== 'picture';
  const st = $('stats');
  let why = '';
  if (t === 'companion' && (doc.w > COMPANION_PX || doc.h > COMPANION_PX)) why = `a companion is at most ${COMPANION_PX} x ${COMPANION_PX}: make it smaller (Import: size) or save it as a picture`;
  try { bytes = encode({ ...doc, ms: 1000 / fps, loop: $('loop').value }); } catch (e) { bytes = null; why = e.message; }
  w.asset_load(0, 0); w.asset_load(1, 0);
  if (bytes && !why) { const e = load(ID[t], bytes); if (e !== 'ok') why = `the device refuses it: ${e}`; }
  paintDevice();
  if (!bytes) { st.textContent = why; st.className = 'bad'; $('save').disabled = $('upload').disabled = true; return; }
  const b = budget(bytes.length, { target: t, ms: 1000 / fps, other: (+$('other').value || 0) * 1024 });
  why ||= b.why;
  const n = $('loop').value === 'pingpong' ? Math.max(1, 2 * doc.frames.length - 2) : doc.frames.length;
  st.textContent = [
    `${doc.w} x ${doc.h}, ${doc.palette.length} colours, ${n} frames on the device`,
    `file ${(bytes.length / 1024).toFixed(1)} KB (raw RGB565 would be ${(doc.w * doc.h * n * 2 / 1024).toFixed(1)} KB)`,
    t === 'companion' ? `${b.fps.toFixed(1)} fps drawn, ${b.deviceFps.toFixed(1)} fps on the device (the companion moves every ${COMPANION_TICK_MS} ms)` : 'still: frame 0 is the picture',
    `FS left after it: ${(b.free / 1024).toFixed(0)} KB of 2016 KB`,
    why ? `cannot save: ${why}` : 'ok to save',
  ].join('\n');
  st.className = why ? 'bad' : '';
  $('save').disabled = $('upload').disabled = !!why;
  $('hint').innerHTML = why ? '' : `Put it on the device: <code>curl -H 'X-SmallTV: 1' -F ${t}=@${t}.stv http://DEVICE/api/asset</code>`;
}
for (const id of ['fps', 'target', 'loop', 'px', 'py', 'clock', 'other']) $(id).oninput = build;

$('save').onclick = () => {
  if (!bytes) return;
  if (vsc) { vsc.postMessage({ type: 'save', name: `${target()}.stv`, bytes }); return; }
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([bytes], { type: 'application/octet-stream' }));
  a.download = `${target()}.stv`; a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
};

let timer = null;
const play = (on) => {
  clearInterval(timer); timer = null;
  $('play').setAttribute('aria-pressed', on);
  if (on) timer = setInterval(() => { tick++; paintDevice(); }, COMPANION_TICK_MS);
};
$('play').onclick = () => play(!timer);

// --- import ---
const msg = (t, bad) => { $('msg').textContent = t; $('msg').className = bad ? 'bad' : ''; };
const toData = (img, x = 0, y = 0, W = img.width ?? img.displayWidth, H = img.height ?? img.displayHeight) => {
  const c = new OffscreenCanvas(W, H), g = c.getContext('2d', { willReadFrequently: true });
  g.drawImage(img, x, y, W, H, 0, 0, W, H);
  return g.getImageData(0, 0, W, H);
};
async function framesOf(file) {
  if ('ImageDecoder' in window && /gif|png|webp/.test(file.type)) {   // animated GIF, APNG, WebP: every frame
    const dec = new ImageDecoder({ data: await file.arrayBuffer(), type: file.type });
    await dec.tracks.ready;
    const n = dec.tracks.selectedTrack.frameCount, out = [];
    for (let i = 0; i < n; i++) {
      const { image } = await dec.decode({ frameIndex: i });
      const d = toData(image);
      out.push({ data: d.data, width: d.width, height: d.height, ms: Math.max(10, (image.duration || 100000) / 1000) });
      image.close();
    }
    return out;
  }
  const bmp = await createImageBitmap(file), d = toData(bmp);   // JPG, BMP, or a browser without ImageDecoder
  return [{ data: d.data, width: d.width, height: d.height, ms: 100 }];
}
// Aseprite "Export Sprite Sheet" JSON: frames as a hash or an array, each {frame: {x, y, w, h}, duration}.
async function aseprite(json, png) {
  const j = JSON.parse(await json.text()), bmp = await createImageBitmap(png);
  const list = Array.isArray(j.frames) ? j.frames : Object.values(j.frames);
  return list.map((f) => { const d = toData(bmp, f.frame.x, f.frame.y, f.frame.w, f.frame.h); return { data: d.data, width: d.width, height: d.height, ms: f.duration || 100 }; });
}
// A .stv back into palette and frames, read through the device decoder: drawn over two colours, a pixel that
// changes with them is transparent.
function fromStv(b) {
  const e = load(1, b);
  if (e !== 'ok') throw new Error(`not a good .stv: ${e}`);
  const v = new DataView(b.buffer, b.byteOffset), W = v.getUint16(6, true), H = v.getUint16(8, true), n = v.getUint16(10, true), nc = b[14];
  const pal565 = [...Array(nc).keys()].map((i) => v.getUint16(16 + 2 * i, true)), transparent = !!(b[5] & 1);
  const frames = [];
  for (let f = 0; f < n; f++) {
    const a = Array.from(new Uint16Array(w.memory.buffer, w.asset_frame(1, f, 0x0000), W * H));
    const c = new Uint16Array(w.memory.buffer, w.asset_frame(1, f, 0xFFFF), W * H);
    frames.push(Uint8Array.from(a, (p, i) => (transparent && p !== c[i] ? 0 : Math.max(0, pal565.indexOf(p, transparent ? 1 : 0)))));
  }
  return { doc: { w: W, h: H, palette: pal565.map((p) => hex(from565(p))), frames, transparent }, fps: Math.round(1000 / v.getUint16(12, true)), once: !!(b[5] & 2) };
}

$('file').onchange = () => importFiles([...$('file').files]);
async function importFiles(list) {
  const files = list.sort((a, b) => a.name.localeCompare(b.name));
  if (!files.length) return;
  try {
    const stv = files.find((f) => f.name.endsWith('.stv'));
    if (stv) {
      const r = fromStv(new Uint8Array(await stv.arrayBuffer()));
      doc = r.doc; cur = 0; undo = [];
      $('fps').value = r.fps; $('loop').value = r.once ? 'once' : 'loop';
      $('target').value = doc.w <= COMPANION_PX && doc.h <= COMPANION_PX ? 'companion' : 'picture';
      $('imp').hidden = true; msg(`${stv.name}: ${doc.frames.length} frames back in the editor`); refresh();
      return;
    }
    const json = files.find((f) => f.name.endsWith('.json'));
    let frames;
    if (json) {
      const png = files.find((f) => f !== json);
      if (!png) throw new Error('an Aseprite JSON needs its sheet image selected with it');
      frames = await aseprite(json, png);
    } else {
      frames = [];
      for (const f of files) frames.push(...await framesOf(f));
      const cw = +$('cellw').value, ch = +$('cellh').value;
      if (frames.length === 1 && cw > 0 && ch > 0) {   // a plain sheet: cells in reading order
        const s = frames[0], img = new ImageData(s.data, s.width, s.height), bmp = await createImageBitmap(img);
        frames = [];
        for (let y = 0; y + ch <= s.height; y += ch) for (let x = 0; x + cw <= s.width; x += cw) {
          const d = toData(bmp, x, y, cw, ch); frames.push({ data: d.data, width: cw, height: ch, ms: 100 });
        }
      }
    }
    if (!frames.length) throw new Error('no frames in that');
    src = frames;
    const f0 = frames[0], alpha = frames.some((f) => f.data.some((v, i) => i % 4 === 3 && v < 128));
    $('isrc').textContent = `${files.map((f) => f.name).join(', ')}: ${frames.length} frames, ${f0.width} x ${f0.height}`;
    $('istart').value = 0; $('iend').value = frames.length - 1; $('istart').max = $('iend').max = frames.length - 1;
    $('cx').value = 0; $('cy').value = 0; $('cw').value = f0.width; $('ch').value = f0.height;
    $('itrans').checked = alpha;
    const avg = frames.reduce((a, f) => a + f.ms, 0) / frames.length;
    $('ifps').value = Math.max(1, Math.min(50, Math.round(1000 / avg)));
    fit();
    $('imp').hidden = false;
    msg('adjust the settings, then Apply');
  } catch (e) { msg(e.message, true); }
}

// Size from the crop, inside the target's box (companion 36, picture 240), aspect kept.
function fit() {
  const m = target() === 'companion' ? COMPANION_PX : 240, cw = +$('cw').value, ch = +$('ch').value, s = Math.min(1, m / Math.max(cw, ch));
  $('iw').value = Math.max(1, Math.round(cw * s)); $('ih').value = Math.max(1, Math.round(ch * s));
}
$('ifit').onclick = fit;

$('iapply').onclick = () => {
  if (!src) return;
  const n = src.length - 1, num = (id, lo, hi) => Math.min(hi, Math.max(lo, +$(id).value || 0));
  const o = {
    start: num('istart', 0, n), end: num('iend', 0, n), speed: Math.max(0.05, +$('ispeed').value || 1), fps: num('ifps', 1, 50),
    loop: $('iloop').value, w: num('iw', 1, 240), h: num('ih', 1, 240), colors: num('icolors', 1, MAX_COLORS),
    dither: $('idither').checked, transparent: $('itrans').checked,
    key: $('ikeyon').checked ? [1, 3, 5].map((i) => parseInt($('ikey').value.slice(i, i + 2), 16)) : null, tol: num('itol', 0, 765),
  };
  if (o.end < o.start) [o.start, o.end] = [o.end, o.start];
  const W = src[0].width, H = src[0].height, cx = num('cx', 0, W - 1), cy = num('cy', 0, H - 1);
  o.crop = { x: cx, y: cy, w: num('cw', 1, W - cx), h: num('ch', 1, H - cy) };
  if (src.some((f) => f.width !== W || f.height !== H)) { msg('frames of different sizes: import them one size at a time', true); return; }
  const t0 = performance.now(), d = importFrames(src, o);
  doc = { w: d.w, h: d.h, palette: d.palette, frames: d.frames, transparent: d.transparent };
  $('fps').value = o.fps; $('loop').value = o.loop; cur = 0; undo = [];
  refresh();
  msg(`imported ${d.frames.length} frames in ${Math.round(performance.now() - t0)} ms`);
};

if (vsc) {
  for (const id of ['upload', 'video']) $(id).hidden = false;
  $('upload').onclick = () => bytes && vsc.postMessage({ type: 'upload', part: target(), bytes });
  $('video').onclick = () => { msg('tools/video_frames.sh ...'); vsc.postMessage({ type: 'video', fps: +$('ifps').value || 10 }); };
  window.addEventListener('message', (e) => {
    const m = e.data;
    if (m?.type === 'file') importFiles([new File([m.bytes], m.name, { type: 'image/png' })]);
    if (m?.type === 'msg') msg(m.text, m.bad);
  });
}
refresh();
play(true);
document.body.dataset.painted = '1';
