// Screen studio. The model is a screen file; every change goes through the device's own parser (renderer.wasm,
// lib/core) and the preview is only the renderer's RGB565 output copied into ImageData. Edit marks go on #over.
const START = {"v":1,"bg":"#000000","items":[{"t":"rainbars","y":166},{"t":"status","y":0},{"t":"clock","x":30,"y":16,"c":"#F2F2F2","size":76},{"t":"datetemp","y":62},{"t":"rainmsg","y":78},{"t":"forecast","y":110},{"t":"companion"}]}; // docs/screens/chuva12.json
const FIELDS = { rect: ['x', 'y', 'w', 'h', 'c'], clock: ['x', 'y', 'c', 'h12', 'size'], companion: [], jelly: [] };  // the others: y only; the companion and the backgrounds (BACKDROP) have none, time places them
const BACKDROP = ['jelly', 'fish', 'birds', 'ridges', 'lenia', 'sand', 'fire', 'aurora'];   // fill the screen, no keys
for (const t of BACKDROP) FIELDS[t] = [];
const NEW = { rect: { x: 20, y: 20, w: 60, h: 40, c: '#3D8BFD' }, clock: { x: 16, y: 30, c: '#F2F2F2', size: 76 }, companion: {}, jelly: {} };
for (const t of BACKDROP) NEW[t] = {};

const w = (await WebAssembly.instantiate(await (await fetch('renderer.wasm')).arrayBuffer(), {})).instance.exports;
const $ = (id) => document.getElementById(id);
const model = structuredClone(START);
let sel = 0, ok = false, drag = null, time = [9, 15];

const cstr = (p) => { const m = new Uint8Array(w.memory.buffer, p); return new TextDecoder().decode(m.subarray(0, m.indexOf(0))); };

// 0 or a ScrErr; on an error the wasm keeps the last good screen. Over 2048 bytes the parser answers too_big
// from the length alone, so only what fits is copied.
function parse(json) {
  const b = new TextEncoder().encode(json);
  new Uint8Array(w.memory.buffer, w.in_buf(), 2048).set(b.subarray(0, 2048));
  return w.parse(b.length);
}

// The renderer's box of item i in the last good screen (in_buf is scratch once parsed), or null.
function box(i) {
  const p = w.in_buf(), v = new DataView(w.memory.buffer);
  return i < w.item_box(i, p) ? [0, 2, 4, 6].map((o) => v.getInt16(p + o, true)) : null;
}

function paint() {
  const t = $('time').value.split(':').map(Number);   // empty or partial input: keep the last valid time
  if (t.length >= 2 && t[0] >= 0 && t[0] < 24 && t[1] >= 0 && t[1] < 60) time = t;
  w.set_frame(+$('scenario').value, time[0], time[1]);
  w.set_theme(+$('theme').value);
  const px = new Uint16Array(w.memory.buffer, w.render(), 240 * 240);  // wasm memory is little-endian
  const img = new ImageData(240, 240), d = img.data;
  for (let i = 0; i < px.length; i++) {   // RGB565 -> RGB888, low bits zero
    const p = px[i];
    d[i * 4] = (p >> 11) << 3; d[i * 4 + 1] = ((p >> 5) & 63) << 2; d[i * 4 + 2] = (p & 31) << 3; d[i * 4 + 3] = 255;
  }
  $('screen').getContext('2d').putImageData(img, 0, 0);
  const o = $('over').getContext('2d'), b = ok && box(sel);
  o.clearRect(0, 0, 720, 720);
  if (b) { o.strokeStyle = getComputedStyle(document.documentElement).getPropertyValue('--lcd-accent').trim(); o.lineWidth = 2; o.setLineDash([6, 4]); o.strokeRect(b[0] * 3 + 1, b[1] * 3 + 1, b[2] * 3 - 2, b[3] * 3 - 2); }
}

function update() {
  const e = parse(JSON.stringify(model));
  ok = e === 0;
  $('err').textContent = ok ? '' : `The device would refuse this: ${cstr(w.err_name(e))}`;
  $('upload').disabled = !ok;
  paint();
}

const label = (it, i) => `${i + 1}. ${it.t}  ${'x' in it ? `x ${it.x} ` : ''}${'y' in it ? `y ${it.y}` : ''}`;

function list() {
  $('items').replaceChildren(...model.items.map((it, i) => new Option(label(it, i), i, false, i === sel)));
  const f = $('props'), it = model.items[sel];
  f.replaceChildren(f.querySelector('legend'));
  if (!it) return;
  for (const k of FIELDS[it.t] || ['y']) {
    const lab = document.createElement('label');
    let inp;
    if (k === 'size') {
      inp = document.createElement('select');
      inp.append(new Option('88', 88), new Option('76', 76));
      inp.value = it.size ?? 88;
    } else if (k === 'h12') {   // left out = the system h12 (the preview draws that as 24-hour)
      inp = document.createElement('select');
      inp.append(new Option('inherit', ''), new Option('on', 'true'), new Option('off', 'false'));
      inp.value = it.h12 === undefined ? '' : String(it.h12);
    } else {
      inp = document.createElement('input');
      inp.type = k === 'c' ? 'color' : 'number';
      inp.value = it[k];
    }
    inp.id = lab.htmlFor = `p-${k}`;
    lab.textContent = k;
    inp.oninput = () => {
      // No clamping: an off-screen or malformed value is the parser's to refuse (bounds, type, ...).
      if (k === 'h12' && inp.value === '') delete it.h12;
      else it[k] = k === 'c' ? inp.value.toUpperCase() : k === 'h12' ? inp.value === 'true' : inp.value === '' ? null : Number(inp.value);
      $('items').options[sel].text = label(it, sel);
      update();
    };
    f.append(lab, inp);
  }
}

$('over').onpointerdown = (ev) => {
  const x = Math.floor(ev.offsetX / 3), y = Math.floor(ev.offsetY / 3);
  if (ok) {   // topmost item under the pointer, by the renderer's boxes; with a refused model, the selected item
    let hit = -1;
    for (let i = model.items.length - 1; i >= 0 && hit < 0; i--) {
      const b = box(i);
      if (x >= b[0] && x < b[0] + b[2] && y >= b[1] && y < b[1] + b[3]) hit = i;
    }
    if (hit < 0) return;
    sel = hit;
  }
  const it = model.items[sel];
  if (!it) return;
  if (it.t === 'companion' || BACKDROP.includes(it.t)) { list(); update(); return; }   // selectable, nothing to drag: time places it
  drag = { x, y, ix: it.x, iy: it.y, it };
  $('over').setPointerCapture(ev.pointerId);
  list(); update();
};
$('over').onpointermove = (ev) => {
  if (!drag) return;
  const { it } = drag;
  if ('x' in it) it.x = drag.ix + Math.floor(ev.offsetX / 3) - drag.x;
  it.y = drag.iy + Math.floor(ev.offsetY / 3) - drag.y;
  list(); update();
};
$('over').onpointerup = $('over').onpointercancel = () => { drag = null; };

$('items').onchange = () => { sel = +$('items').value; list(); paint(); };
$('add').onclick = () => {
  const t = $('newType').value;
  model.items.push({ t, ...(NEW[t] ?? { y: 0 }) });
  sel = model.items.length - 1; list(); update();
};
$('del').onclick = () => { model.items.splice(sel, 1); sel = Math.max(0, Math.min(sel, model.items.length - 1)); list(); update(); };
const move = (d) => {
  const j = sel + d;
  if (j < 0 || j >= model.items.length) return;
  [model.items[sel], model.items[j]] = [model.items[j], model.items[sel]];
  sel = j; list(); update();
};
$('up').onclick = () => move(-1);
$('down').onclick = () => move(1);
$('bg').value = model.bg;
$('bg').oninput = () => { model.bg = $('bg').value.toUpperCase(); update(); };
$('scenario').onchange = $('theme').onchange = $('time').oninput = paint;

$('upload').onclick = async () => {
  $('upload').disabled = true;
  $('result').textContent = 'Uploading...';
  try {
    const r = await fetch('/api/screen', { method: 'PUT', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(model) });
    $('result').textContent = `${r.status} ${await r.text()}`;
  } catch (e) {
    $('result').textContent = `No answer from studio/serve.py: ${e.message}`;
  }
  $('upload').disabled = !ok;
};

list(); update();
