// node --test test/  (after tsc; needs studio/renderer.wasm from scripts/build_wasm.sh). The editor's drop and move
// results, round-tripped through the schema and the device parser (renderer.wasm's parse = lib/core screenParse).
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { boxes, dropped, fwParse, placed, refusal, schemaErrors } from '../out/screen.js';
import { screenEditorHtml } from '../out/editor.js';

const root = new URL('../../', import.meta.url);
const rd = (f) => readFileSync(new URL(f, root), 'utf8');
const schemaText = rd('docs/reference/screen.schema.json'), S = JSON.parse(schemaText);
const w = (await WebAssembly.instantiate(readFileSync(new URL('studio/renderer.wasm', root)), {})).instance.exports;
const TYPES = S.properties.items.items.oneOf.map((r) => r.$ref.split('/').pop());

// Saved text = what the page sends: it must pass both checks and parse back to the same model.
function roundTrip(m) {
  const text = JSON.stringify(m);
  assert.deepEqual(schemaErrors(S, JSON.parse(text)), []);
  assert.equal(fwParse(w, text), 'ok');
  assert.deepEqual(JSON.parse(text), m);
  return text;
}

test('the built-in faces pass the schema and the device parser unchanged', () => {
  for (const f of ['chuva12', 'clock', 'jelly']) {
    const text = rd(`docs/screens/${f}.json`);
    assert.equal(refusal(w, S, JSON.parse(text)), null, f);
    assert.equal(JSON.stringify(JSON.parse(text)), text, `${f}: the editor writes the file byte for byte as it was`);
  }
});

test('every palette component dropped on an empty screen: schema + device parser, box where it was dropped', () => {
  const empty = { v: 1, bg: '#000000', items: [] };
  for (const t of TYPES) {
    const r = dropped(w, S, empty, t, 120, 100);
    assert.equal(r.reason, null, t);
    roundTrip(r.model);
    const it = r.model.items[r.index], b = boxes(w)[r.index];
    if (t === 'picture') {   // no /picture.stv loaded: its box is empty, the top-left goes where it was dropped
      assert.deepEqual([it.x, it.y, b[2], b[3]], [120, 100, 0, 0]);
      continue;
    }
    if ('y' in S.$defs[t].properties) assert.ok(Math.abs(b[1] + b[3] / 2 - 100) <= 1, `${t} centred on the drop row`);
    if ('x' in S.$defs[t].properties) assert.ok(Math.abs(b[0] + b[2] / 2 - 120) <= 1, `${t} centred on the drop column`);
    assert.deepEqual(Object.keys(it).filter((k) => !(k in S.$defs[t].properties)), [], `${t}: only schema keys`);
  }
});

test('drop near the edge is clamped inside the screen; move between bands; order keeps the companion last', () => {
  const chuva = JSON.parse(rd('docs/screens/chuva12.json'));
  const r = dropped(w, S, chuva, 'rect', 239, 239);
  assert.equal(r.reason, null);
  assert.equal(r.index, chuva.items.length - 1, 'in front of the trailing companion');
  assert.equal(r.model.items.at(-1).t, 'companion');
  assert.deepEqual(r.model.items[r.index], { t: 'rect', x: 180, y: 200, w: 60, h: 40, c: '#F2F2F2' });
  roundTrip(r.model);
  const clock = chuva.items.findIndex((it) => it.t === 'clock');
  const mv = placed(w, S, chuva, clock, 300, 0);   // dragged past the right edge: 180 px wide at size 76 -> x 60
  assert.equal(mv.reason, null);
  assert.equal(mv.model.items[clock].x, 60);
  assert.equal(mv.model.items[clock].y, 0);
  roundTrip(mv.model);
  const j = dropped(w, S, { v: 1, bg: '#000000', items: [{ t: 'clock', x: 12, y: 88, c: '#FFFFFF' }] }, 'jelly', 10, 10);
  assert.equal(j.index, 0, 'jelly goes under everything');
  roundTrip(j.model);
  for (const t of ['fish', 'birds', 'ridges', 'lenia', 'sand', 'fire', 'aurora']) {   // the generated backgrounds too
    const g = dropped(w, S, j.model, t, 10, 10);
    assert.equal(g.index, 0, t + ' goes under everything');
    assert.match(refusal(w, S, dropped(w, S, g.model, t, 10, 10).model) ?? '', /한 번만/, t + ' once a screen');
  }
  const p = dropped(w, S, chuva, 'picture', 10, 10);
  assert.equal(p.index, 0, 'picture goes under everything');
  roundTrip(p.model);
  const old = { v: 1, bg: '#000000', items: [{ t: 'clock', x: 12, y: 88, c: '#FFFFFF' }, { t: 'tomato' }] };   // before the rename
  assert.equal(refusal(w, S, old), null, 'the old name still parses');
  assert.equal(dropped(w, S, old, 'rect', 10, 10).index, 1, 'in front of an old-name companion too');
});

test('drops the device would refuse are stopped with a reason', () => {
  const chuva = JSON.parse(rd('docs/screens/chuva12.json'));
  assert.match(dropped(w, S, chuva, 'forecast', 120, 120).reason, /한 번만/);
  assert.match(dropped(w, S, chuva, 'companion', 120, 120).reason, /한 번만/);
  assert.match(refusal(w, S, { v: 1, bg: '#000000', items: [{ t: 'tomato' }, { t: 'companion' }] }), /한 번만/, 'old and new name are one item');
  const full = { v: 1, bg: '#000000', items: Array.from({ length: 16 }, (_, i) => ({ t: 'rect', x: i, y: 0, w: 10, h: 10, c: '#FFFFFF' })) };
  assert.equal(refusal(w, S, full), null);
  assert.match(dropped(w, S, full, 'rect', 120, 120).reason, /16개까지/);
  // A rect taller than the room under it: the schema allows h 240 at y 100, the device parser does not.
  const tall = { v: 1, bg: '#000000', items: [{ t: 'rect', x: 0, y: 100, w: 10, h: 240, c: '#FFFFFF' }] };
  assert.deepEqual(schemaErrors(S, tall), []);
  assert.match(refusal(w, S, tall), /bounds/);
  assert.match(refusal(w, S, { ...tall, items: [{ t: 'clock', x: 0, y: 0, c: 'red' }] }), /스키마/);
});

test('editor page: CSP, data embedded safely, shared logic inlined', () => {
  const h = screenEditorHtml({ wasmUri: 'u/renderer.wasm', csp: 'vscode-src', nonce: 'N', schema: schemaText, text: '{"x":"</script>"}', name: 'a.json' });
  assert.match(h, /script-src 'nonce-N' 'wasm-unsafe-eval'; connect-src vscode-src;/);
  assert.doesNotMatch(h, /<\/script>"/);
  for (const f of ['function refusal', 'function dropped', 'function placed', 'function schemaErrors']) assert.ok(h.includes(f), f);
});

test('the page script runs: every exports.NAME the stringified functions use is defined', () => {
  const html = screenEditorHtml({ wasmUri: 'r.wasm', csp: "'self'", nonce: 'n0', schema: readFileSync(new URL('docs/reference/screen.schema.json', root), 'utf8'), text: '{"v":1,"bg":"#000000","items":[]}', name: 'x.json' });
  const used = new Set([...html.matchAll(/exports\.([A-Za-z_]+)/g)].map((m) => m[1]));
  const def = html.match(/const exports = (\{[^\n]*\});/);
  assert.ok(def || !used.size, 'exports used but not defined (the editor page would stop at its first refusal())');
  for (const k of used) assert.ok(k in JSON.parse(def[1].replace(/(\w+):/g, '"$1":')), k);
});

test('feeds: a data screen parses, srcNames keeps the device slot order', async () => {
  const { srcNames } = await import('../out/screen.js');
  const m = JSON.parse(readFileSync(new URL('docs/screens/feeds.json', root), 'utf8'));
  assert.deepEqual(srcNames(m), ['btc', 'pm25', 'usdkrw']);
  assert.deepEqual(schemaErrors(JSON.parse(readFileSync(new URL('docs/reference/screen.schema.json', root), 'utf8')), m), []);
});

test('layout: drop into a slot, move between slots and out, change the layout: schema + device parser each time', async () => {
  const { slotAt, slotted, relaid } = await import('../out/screen.js');
  const m = { v: 1, bg: '#000000', layout: 'bands', c: '#F2F2F2', items: [] };
  assert.equal(slotAt(S, m, 120, 10), 'top');
  assert.equal(slotAt(S, m, 120, 120), 'main');
  assert.equal(slotAt(S, { ...m, layout: undefined }, 120, 120), null);
  // A rect dropped on the main slot: no x, y, w, h, no c (the face has one); the device fills the slot with it.
  const r = dropped(w, S, m, 'rect', 120, 120, 'main');
  assert.equal(r.reason, null);
  assert.deepEqual(r.model.items[r.index], { t: 'rect', slot: 'main' });
  roundTrip(r.model);
  assert.deepEqual(boxes(w)[r.index], S.$defs.layout.slots.bands.main);
  // Every component that has a place takes every slot it fits (the device centres it there).
  for (const t of TYPES) {
    if (!('slot' in S.$defs[t].properties)) continue;
    const d = dropped(w, S, m, t, 120, 120, 'main');
    assert.equal(d.reason, null, t);
    roundTrip(d.model);
    const b = boxes(w)[d.index], s = S.$defs.layout.slots.bands.main;
    if (t !== 'picture') assert.ok(b[1] >= s[1] && b[1] + b[3] <= s[1] + s[3], t + ' inside the slot');
  }
  const c = dropped(w, S, m, 'clock', 120, 120, 'main');
  const top = slotted(w, S, c.model, c.index, 'top');
  assert.match(top.reason ?? '', /bounds/, 'a clock taller than the 32 px band does not fit it');
  const out = placed(w, S, c.model, c.index, 120, 60);   // dragged with Alt: out of the slot, x, y of its own
  assert.equal(out.reason, null);
  assert.equal(out.model.items[c.index].slot, undefined);
  roundTrip(out.model);
  // halves has no main: the rect keeps where it was drawn, by x, y, w, h; the old file shape comes back.
  const h = relaid(w, S, r.model, 'halves');
  const [mx, my, mw, mh] = S.$defs.layout.slots.bands.main;   // the slot it filled, from the schema (rows 0..229 since 2863175)
  assert.deepEqual(h.items[r.index], { t: 'rect', x: mx, y: my, w: mw, h: mh });
  roundTrip(h);
  const none = relaid(w, S, h, '');
  assert.equal(none.layout, undefined);
  roundTrip(none);
});

test('inherits: a new rect or clock takes the face c when there is one; the schema names where a key comes from', async () => {
  const { newItem } = await import('../out/screen.js');
  assert.equal(newItem(S, 'rect', { v: 1, bg: '#000000', items: [] }).c, '#F2F2F2');
  assert.equal(newItem(S, 'clock', { v: 1, bg: '#000000', c: '#FF0000', items: [] }).c, undefined);
  assert.equal(S.$defs.clock.properties.h12.inherits, 'face, system');
  assert.equal(S.properties.h12.inherits, 'system');
  assert.equal(refusal(w, S, { v: 1, bg: '#000000', items: [{ t: 'clock', x: 0, y: 0 }] }) ?? '', '펌웨어 파서 거절: field');
  assert.equal(refusal(w, S, { v: 1, bg: '#000000', c: '#FF0000', items: [{ t: 'clock', x: 0, y: 0 }] }), null);
  assert.match(refusal(w, S, { v: 1, bg: '#000000', items: [{ t: 'clock', slot: 'main', c: '#FFFFFF' }] }), /field/, 'a slot needs a layout');
});
