// Screen editor logic shared by the extension host, the webview (embedded with String(fn)) and the tests.
// No vscode import, no module-level constants: every function must stand alone once stringified.
// The device parser (renderer.wasm's parse = lib/core screenParse) has the last word on every edit; the schema
// (docs/reference/screen.schema.json) is checked first only because it can name the field.

export type Item = { t: string; [k: string]: unknown };
export type ScreenModel = { v: number; bg: string; items: Item[]; layout?: string; h12?: boolean; c?: string };
// renderer.wasm exports this file uses (scripts/build_wasm.sh).
export type Wasm = { memory: { buffer: ArrayBuffer }; in_buf(): number; parse(n: number): number; err_name(e: number): number; item_box(i: number, p: number): number };

// The subset of JSON Schema docs/reference/screen.schema.json uses: $ref, const, enum, oneOf, anyOf (one of its required sets), type, pattern, minimum, maximum,
// maxItems, required, properties, additionalProperties false, items. Returns "path: why" lines, empty when valid.
export function schemaErrors(root: any, v: any, node: any = root, at = ''): string[] {
  if (node.$ref) node = node.$ref.slice(2).split('/').reduce((o: any, k: string) => o[k], root);
  const p = at || '/';
  if ('const' in node && v !== node.const) return [`${p}: ${JSON.stringify(node.const)} 이어야 해요`];
  if (node.enum && !node.enum.includes(v)) return [`${p}: ${node.enum.join(', ')} 중 하나`];
  if (node.oneOf) {
    const errs = node.oneOf.map((s: any) => schemaErrors(root, v, s, at));
    if (errs.filter((e: string[]) => e.length === 0).length === 1) return [];
    return errs.reduce((a: string[], b: string[]) => (b.length < a.length ? b : a));
  }
  const isObj = typeof v === 'object' && v !== null && !Array.isArray(v);
  if (node.anyOf && isObj) {
    const errs = node.anyOf.map((s: any) => schemaErrors(root, v, s, at));
    if (!errs.some((e: string[]) => e.length === 0)) return errs[0];
  }
  const types: Record<string, boolean> = { object: isObj, array: Array.isArray(v), string: typeof v === 'string', integer: Number.isInteger(v), boolean: typeof v === 'boolean' };
  if (node.type && !types[node.type]) return [`${p}: ${node.type} 이어야 해요`];
  const e: string[] = [];
  if (node.pattern && !new RegExp(node.pattern).test(v)) e.push(`${p}: ${node.pattern} 형식이 아니에요`);
  if (node.minimum !== undefined && v < node.minimum) e.push(`${p}: ${node.minimum} 이상`);
  if (node.maximum !== undefined && v > node.maximum) e.push(`${p}: ${node.maximum} 이하`);
  if (Array.isArray(v)) {
    if (node.maxItems !== undefined && v.length > node.maxItems) e.push(`${p}: ${node.maxItems}개까지`);
    if (node.items) v.forEach((x, i) => e.push(...schemaErrors(root, x, node.items, `${at}/${i}`)));
  }
  if (isObj) {
    for (const k of node.required ?? []) if (!(k in v)) e.push(`${p}: ${k} 가 없어요`);
    for (const k of Object.keys(v)) {
      if (node.properties?.[k]) e.push(...schemaErrors(root, v[k], node.properties[k], `${at}/${k}`));
      else if (node.additionalProperties === false) e.push(`${p}: 모르는 키 ${k}`);
    }
  }
  return e;
}

// Device parser on text: "ok" or its ScrErr name (screen_file.cpp scrErrName). Over 2,048 B it answers too_big
// from the length alone, so only what fits is copied.
export function fwParse(w: Wasm, text: string): string {
  const b = new TextEncoder().encode(text);
  new Uint8Array(w.memory.buffer, w.in_buf(), Math.min(b.length, 2048)).set(b.subarray(0, 2048));
  const e = w.parse(b.length);
  if (e === 0) return 'ok';
  const m = new Uint8Array(w.memory.buffer, w.err_name(e), 16);
  return new TextDecoder().decode(m.subarray(0, m.indexOf(0) < 0 ? 16 : m.indexOf(0)));
}

// Box [x, y, w, h] of every item of the last screen the device parser took (componentBox: what the firmware draws in).
export function boxes(w: Wasm): number[][] {
  const p = w.in_buf(), out: number[][] = [];
  for (let i = 0; i < w.item_box(i, p); i++) {
    const v = new DataView(w.memory.buffer);
    out.push([0, 2, 4, 6].map((o) => v.getInt16(p + o, true)));
  }
  return out;
}

// Items that fill the screen with their own picture and have no keys: the jelly and the generated backgrounds.
export const BACKDROPS = ['jelly', 'fish', 'birds', 'ridges', 'lenia', 'sand', 'fire', 'aurora'];

// Why the device (or the schema) would refuse m, in Korean; null when it takes it. Leaves m parsed in the wasm.
export function refusal(w: Wasm, schema: any, m: ScreenModel): string | null {
  const max = schema.properties.items.maxItems;
  if (m.items.length > max) return `항목은 ${max}개까지 — 기기 RAM 의 Screen 은 ${max}칸 고정(264 B)`;
  const once = ['datetemp', 'rainmsg', 'rainbars', 'status', 'forecast', 'companion', ...BACKDROPS, 'picture'];   // screen_file.cpp: it.t > Clock
  const kind = (t: string) => (t === 'tomato' ? 'companion' : t);   // the old name is the same item
  const dup = m.items.find((it, i) => once.includes(kind(it.t)) && m.items.findIndex((o) => kind(o.t) === kind(it.t)) !== i);
  if (dup) return `${dup.t} 는 한 화면에 한 번만 — 펌웨어 파서가 둘째를 거절(field)`;
  const se = schemaErrors(schema, m);
  if (se.length) return `스키마: ${se[0]}`;
  const text = JSON.stringify(m), n = new TextEncoder().encode(text).length;
  const e = fwParse(w, text);
  const why: Record<string, string> = { ok: '', too_big: `화면 파일 ${n} B — 2,048 B 넘음`, bounds: '240×240 화면 밖으로 나가요', too_many: `항목 ${max}개 넘음` };
  return e === 'ok' ? null : `펌웨어 파서 거절: ${e}${why[e] ? ' — ' + why[e] : ''}`;
}

// A new item of type t with the keys its schema requires, placed by x, y (the first anyOf set), and the colour it
// would otherwise take from the face when the face has none (position 0, 60 x 40, colour #F2F2F2, src "btc": the
// example adapter relay/adapters/btc.json).
export function newItem(schema: any, t: string, face?: ScreenModel): Item {
  const def = schema.$defs[t], it: Item = { t };
  const keys = [...def.required, ...(def.anyOf?.[0].required ?? [])];
  for (const k of Object.keys(def.properties)) if (def.properties[k].inherits === 'face' && face?.[k as 'c'] === undefined) keys.push(k);
  for (const k of keys) if (k !== 't') {
    const ref = def.properties[k].$ref ?? '';
    it[k] = k === 'w' ? 60 : k === 'h' ? 40 : ref.endsWith('color') ? '#F2F2F2' : ref.endsWith('/src') ? 'btc' : 0;
  }
  return it;
}

// The screen's src names in the device's slot order (screen_file.cpp getSrc: first appearance).
export function srcNames(m: ScreenModel | null): string[] {
  const out: string[] = [];
  for (const it of m?.items ?? []) if (typeof it.src === 'string' && !out.includes(it.src)) out.push(it.src);
  return out.slice(0, 3);
}

// Made-up answers in the device data format (docs/reference/relay-api.ko.md) for each src slot of m, into the wasm's feeds slots
// (features/feeds feed_set), so charts show something in the editor and the simulator. bodies[name] wins (a real
// answer from the adapter page). No feeds feature in the wasm: nothing.
export function feedFake(w: any, m: ScreenModel | null, bodies: Record<string, string> = {}): void {
  if (!w.feed_set) return;
  // by the example adapters' names (relay/adapters/), else by slot
  const fake: Record<string, string> = {
    btc: 'k=area\nl=BTC USD\nt=$62,160\nc=-1.5%\nb=159\nr=61,502|63,938\nd=9f737680837b6f70658e9cb4bcbfd0d2cac4bbbfc9d0cfe1ddd5d7e0e6e1d8e5ece9f0f2f2eff2ede6f5fff6eae7eff2ede2e6fef9f8f9e1cdb98c9ea3a2aa7b599e968282a89f897b7c6a5149333c37210003061b3a49403528252f383c353a\n',
    usdkrw: 'k=bar\nl=USD KRW\nt=1,328.5\nc=+2.9\nm=USD KRW 1,328.5 +2.9  30D 1,324.5 - 1,358.7\nd=080100061977605089966997ffa66c5d485e4e573b1e\n',
    pm25: 'k=gauge\nl=PM2.5\nt=17\nu=UG/M3\ng=12\nd=2d4c53425882726d77734f6c3f7163432b34150b251010210f0c0a1f350f1e412c64715f5d794e798051527260343c50163f390c12151a262508212d3d272e4d5c57577e508566555052644b46583e4a373c1111\n',
    'btc-candle': 'k=candle\nl=BTC 24H\nt=$61,967\nr=61,520|63,880\nm=NOW;61,967|HIGH;63,880|LOW;61,520\nd=7f8a84cddcf1f0e9c58d8100\nd=7f8ac4d2ebf6f0ffc5998132\nd=778384cddcf1efe9ab8d4d00\nd=7783c4d2ebf6efffab994d30\n',
  };
  const bySlot = Object.values(fake);
  const names = srcNames(m), enc = new TextEncoder();
  for (let i = 0; i < 3; i++) {
    const b = enc.encode(names[i] ? bodies[names[i]] ?? fake[names[i]] ?? bySlot[i] : '');
    new Uint8Array(w.memory.buffer, w.feed_buf(), b.length).set(b);
    w.feed_set(i, b.length);
  }
}

// m with items[i] moved so its box is centred on (cx, cy), clamped inside the screen. The box size comes from the
// device parser (componentBox), not a JS copy. Keys the type does not have (status x, companion) are left out.
// Returns { model, reason }: reason null = the device takes it.
export function placed(w: Wasm, schema: any, m: ScreenModel, i: number, cx: number, cy: number): { model: ScreenModel; reason: string | null } {
  const model: ScreenModel = JSON.parse(JSON.stringify(m)), it = model.items[i], props = schema.$defs[it.t].properties;
  const pre = refusal(w, schema, model);
  if (pre) return { model, reason: pre };
  const b = boxes(w)[i];
  const clamp = (v: number, hi: number) => Math.max(0, Math.min(hi, Math.round(v)));
  if ('slot' in it) {   // out of its slot: x, y (and the size it had there) of its own
    delete it.slot;
    if ('w' in props && !('w' in it)) { it.w = b[2]; it.h = b[3]; }
  }
  if ('x' in props) it.x = clamp(cx - b[2] / 2, 240 - b[2]);
  if ('y' in props) it.y = clamp(cy - b[3] / 2, 240 - b[3]);
  return { model, reason: refusal(w, schema, model) };
}

// The slot of m's layout under (x, y) (schema $defs.layout.slots), or null: no layout, or outside every slot.
export function slotAt(schema: any, m: ScreenModel, x: number, y: number): string | null {
  const slots = m.layout ? schema.$defs.layout.slots[m.layout] ?? {} : {};
  for (const [n, r] of Object.entries(slots) as [string, number[]][]) if (x >= r[0] && y >= r[1] && x < r[0] + r[2] && y < r[1] + r[3]) return n;
  return null;
}

// m with items[i] put in slot (the device centres it there): its x, y go, and so do w, h, so a rect fills the slot.
export function slotted(w: Wasm, schema: any, m: ScreenModel, i: number, slot: string): { model: ScreenModel; reason: string | null } {
  const model: ScreenModel = JSON.parse(JSON.stringify(m)), it = model.items[i];
  for (const k of ['x', 'y', 'w', 'h']) delete it[k];
  it.slot = slot;
  return { model, reason: refusal(w, schema, model) };
}

// m with the layout name ('' = none). Items whose slot the new layout lacks keep where the device drew them, by x, y
// (and the w, h they had there): the device would refuse a slot that is not in the face's layout.
export function relaid(w: Wasm, schema: any, m: ScreenModel, name: string): ScreenModel {
  const model: ScreenModel = JSON.parse(JSON.stringify(m)), keep = name ? schema.$defs.layout.slots[name] ?? {} : {};
  if (name) model.layout = name; else delete model.layout;
  const bx = refusal(w, schema, m) ? [] : boxes(w);
  model.items.forEach((it, i) => {
    if (typeof it.slot !== 'string' || it.slot in keep || !bx[i]) return;
    const props = schema.$defs[it.t].properties;
    delete it.slot;
    if ('x' in props) it.x = bx[i][0];
    if ('y' in props) it.y = bx[i][1];
    if ('w' in props && !('w' in it)) { it.w = bx[i][2]; it.h = bx[i][3]; }
  });
  return model;
}

// Drop a new t from the palette at (cx, cy), into the slot there when given one (slotAt). The backgrounds (BACKDROPS) and picture go first (backgrounds, later items draw over them);
// the rest go in front of a trailing companion ("tomato" in older files) so it still walks over everything.
export function dropped(w: Wasm, schema: any, m: ScreenModel, t: string, cx: number, cy: number, slot: string | null = null): { model: ScreenModel; index: number; reason: string | null } {
  const model: ScreenModel = JSON.parse(JSON.stringify(m)), n = model.items.length;
  const last = model.items[n - 1]?.t, walker = last === 'companion' || last === 'tomato';
  const at = BACKDROPS.includes(t) || t === 'picture' ? 0 : t === 'companion' || !walker ? n : n - 1;
  model.items.splice(at, 0, newItem(schema, t, model));
  if (slot && 'slot' in schema.$defs[t].properties) return { ...slotted(w, schema, model, at, slot), index: at };
  return { ...placed(w, schema, model, at, cx, cy), index: at };
}
