// Screen editor webview page (no vscode import): palette | 240x240 canvas drawn by the device renderer
// (renderer.wasm, lib/core) with the items' boxes over it | layer list and a form from docs/reference/screen.schema.json.
// Every drop, move, resize, delete, reorder and field change goes through refusal() (schema, then the device
// parser) before it is kept; a refused one is not applied and the reason is shown. The host owns the file:
// it gets {type:'edit', text} and answers with {type:'doc', text, dirty}. vscode/test/webview_pages.mjs writes
// the same page for a plain browser (no host: edits stay in the page, body[data-text] shows the result).
import { paintJs } from './preview';
import { BACKDROPS, boxes, dropped, feedFake, fwParse, newItem, placed, refusal, relaid, schemaErrors, slotAt, slotted, srcNames } from './screen';

export function screenEditorHtml(o: { wasmUri: string; csp: string; nonce: string; schema: string; text: string; name: string; css?: string }): string {
  const data = JSON.stringify({ schema: JSON.parse(o.schema), text: o.text, name: o.name }).replace(/</g, '\\u003c');
  // tsc writes a module constant as exports.NAME inside the functions: the page defines that object.
  const lib = `const exports = { BACKDROPS: ${JSON.stringify(BACKDROPS)} };\n` + [schemaErrors, fwParse, boxes, refusal, newItem, placed, slotAt, slotted, relaid, dropped, srcNames, feedFake].map(String).join('\n');
  return `<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${o.nonce}' 'wasm-unsafe-eval'; connect-src ${o.csp}; style-src 'unsafe-inline';">
<title>SmallTV 레이아웃 편집기</title><style>
${o.css ?? ''}
body { display: grid; grid-template-columns: 184px auto minmax(280px, 1fr); height: 100vh; user-select: none; }
#pal, #side { overflow: auto; padding: 0 var(--ui-s2) var(--ui-s3); } #pal { border-right: 1px solid var(--ui-line); } #side { border-left: 1px solid var(--ui-line); padding: 0 var(--ui-s3) var(--ui-s3); }
#stage { padding: var(--ui-s3) var(--ui-s4); display: flex; flex-direction: column; gap: var(--ui-s2); align-items: flex-start; overflow: auto; }
#head { width: 100%; gap: var(--ui-s3); } #head #save { margin-left: auto; }
.comp { cursor: grab; flex-wrap: wrap; word-break: keep-all; } .comp.off { opacity: .45; cursor: not-allowed; } .comp small { color: var(--ui-muted); font-size: var(--ui-text-s); margin-left: auto; font-family: var(--ui-mono); white-space: nowrap; }
#wrap { position: relative; touch-action: none; }
#wrap canvas { position: absolute; left: 0; top: 0; width: 100%; height: 100%; image-rendering: pixelated; }
#why { min-height: 1.4em; font-size: var(--ui-text); } #why.note { font-size: var(--ui-text-s); }
#view { margin-top: var(--ui-s2); }
.layer { cursor: grab; } .layer.over { box-shadow: inset 0 2px 0 var(--ui-focus); }
.layer button { margin-left: auto; min-height: 18px; padding: 0 6px; }
#props td { vertical-align: middle; } #props td:first-child { color: var(--ui-muted); width: 5.5em; font-family: var(--ui-mono); font-size: 12px; }
#ghost { position: fixed; pointer-events: none; padding: 3px 8px; border-radius: var(--ui-radius); background: var(--ui-primary); color: var(--ui-primary-fg); display: none; z-index: 9; }
</style></head><body>
<nav id="pal" class="panel" aria-label="컴포넌트"></nav>
<main id="stage">
  <div class="row" id="head"><span class="title" id="name"></span><span id="dirty" class="note"></span><button id="save" class="primary">저장 (⌘S)</button></div>
  <div id="wrap" class="device" tabindex="0" aria-label="240×240 화면. 띠를 누르거나 목록에서 고른 뒤 화살표로 옮긴다(Shift 는 10 px)"><canvas id="screen" width="240" height="240"></canvas><canvas id="over" width="960" height="960"></canvas></div>
  <div id="why" class="note" role="status"></div>
  <div class="row" id="view"><label>확대 <select id="zoom"><option value="1">1×</option><option value="2" selected>2×</option><option value="3">3×</option></select></label>
    <label>시각 <input id="t" type="time" value="09:15"></label>
    <label>데이터 <select id="scenario"><option value="0">비 오는 날</option><option value="1">맑음</option><option value="2">와이파이 끊김</option><option value="3">시각 못 맞춤</option><option value="4">오래된 예보</option></select></label></div>
  <div class="note">팔레트에서 끌어 화면에 놓기(Enter 는 가운데에) · 화면의 띠를 끌어 옮기기(화살표) · 사각형 아래 모서리를 끌어 높이 · 레이아웃이 있으면 칸에 끌어 놓기(Alt 는 자유 배치) · 화면 밖으로 끌거나 Delete 로 지우기 · 목록에서 Alt+↑↓ 로 순서 · ⌘Z 되돌리기</div>
</main>
<aside id="side"><h3>띠 (그리는 순서, 아래가 위에 그려짐)</h3><div id="layers" role="listbox" aria-label="띠"></div><h3 id="ptitle">속성</h3><div id="props"></div></aside>
<div id="ghost"></div>
<script nonce="${o.nonce}">
${paintJs}
${lib}
(async () => {
const D = ${data}, S = D.schema, $ = (id) => document.getElementById(id);
const vsc = typeof acquireVsCodeApi === 'function' ? acquireVsCodeApi() : null;
const NAME = { rect: '사각형', clock: '시계', datetemp: '날짜·기온', rainmsg: '비 문장', rainbars: '비 막대', status: '상태', forecast: '5일 예보', companion: '티비 친구', tomato: '티비 친구', jelly: '해파리', fish: '물고기 떼', birds: '새 떼', ridges: '산수화', lenia: '레니아', sand: '모래', fire: '불꽃', aurora: '오로라', picture: '그림', series: '계열(선·막대·캔들)', grid: '격자(히트맵)', radial: '원형(게이지·도넛)', text: '글(숫자·띠·표)' };   // tomato: 옛 파일의 companion
const GROUP = { companion: '컴패니언', tomato: '컴패니언', jelly: '배경', fish: '배경', birds: '배경', ridges: '배경', lenia: '배경', sand: '배경', fire: '배경', aurora: '배경' };   // 08: 컴패니언은 칸 없이 돌아다닌다, 해파리는 화면을 채운다
const DEFAULT = { size: 88 };                        // screen_file.cpp parseItem: a missing key is this (h12: the system h12, at draw time)
const TYPES = S.properties.items.items.oneOf.map((r) => r.$ref.split('/').pop());
const label = (it) => NAME[it.t] ?? it.t;
let w, model = null, text = D.text, sel = -1, drag = null, preview = null;
$('name').textContent = D.name;
try { w = (await WebAssembly.instantiate(await (await fetch(${JSON.stringify(o.wasmUri)})).arrayBuffer(), {})).instance.exports; }
catch (e) { $('why').className = 'err'; $('why').textContent = 'renderer.wasm 을 못 읽음: ' + e; return; }

function say(t, cls) { $('why').textContent = t; $('why').className = cls || 'note'; document.body.dataset.reason = cls === 'err' ? t : ''; }
// The file changed (host) or the page started: show it; refused text stays as is until it is fixed in the text editor.
function load(t) {
  text = t; document.body.dataset.text = t;
  try { model = JSON.parse(t); } catch (e) { model = null; say('텍스트가 JSON 이 아니에요(' + e.message + ') — 텍스트 편집기에서 고치면 다시 그려요', 'err'); return all(); }
  const r = refusal(w, S, model);
  if (r) say('지금 파일: ' + r + ' — 텍스트 편집기에서 고쳐 주세요', 'err'); else say(new TextEncoder().encode(t).length + ' B · 펌웨어 파서 통과', 'ok');
  if (sel >= model.items.length) sel = -1;
  all();
}
// Keep m only if the device takes it.
function commit(m) {
  const r = refusal(w, S, m);
  if (r) { say('막음: ' + r, 'err'); paint(); return false; }
  const t = JSON.stringify(m);
  if (vsc) vsc.postMessage({ type: 'edit', text: t }); else load(t);
  model = m; text = t; document.body.dataset.text = t; all();
  return true;
}

// ---- 그리기: 기기 렌더러 + 띠 ----------------------------------------------------------------------
const K = 4, ox = $('over').getContext('2d');
// Box outlines sit on the LCD (always dark): the device's own role colours (--lcd-*, docs/reference/design-tokens.ko.md).
const lcd = (n) => getComputedStyle(document.documentElement).getPropertyValue('--lcd-' + n).trim();
// componentBox gives a picture an empty box (its size is in /picture.stv on the device, not in the screen file):
// own() puts it at the item's x, y; shown() adds a stand-in square to see and pick it by. Moves keep the grab
// point against own(), so placed() gets the top-left the device would use.
const PH = 48, bare = (it, b) => it.t === 'picture' && b && !(b[2] && b[3]);
const own = (it, b) => bare(it, b) ? [it.x ?? 0, it.y ?? 0, 0, 0] : b;
const shown = (it, b) => bare(it, b) ? [it.x ?? 0, it.y ?? 0, PH, PH] : b;
function paint() {
  const m = preview && !preview.reason ? preview.model : model;   // a refused drop shows what is kept, with the red reason
  if (m) fwParse(w, JSON.stringify(m));
  feedFake(w, m);   // charts: made-up answers per src (docs/reference/relay-api.ko.md format)
  const [hh, mm] = $('t').value.split(':').map(Number);
  w.set_frame(+$('scenario').value, hh || 0, mm || 0);
  paint565($('screen').getContext('2d'), new Uint16Array(w.memory.buffer, w.render(), 240 * 240));
  ox.clearRect(0, 0, 960, 960);
  if (!m) return;
  const bx = boxes(w);
  ox.font = '600 22px system-ui'; ox.lineWidth = 2;
  const slots = m.layout ? S.$defs.layout.slots[m.layout] ?? {} : {}, over = drag && preview?.slot;
  for (const [n, r] of Object.entries(slots)) {   // the layout's slots under the boxes; the one a drop would take, solid
    ox.setLineDash(n === over ? [] : [2, 6]); ox.strokeStyle = lcd(n === over ? 'ok' : 'fg') + (n === over ? '' : '50');
    ox.strokeRect(r[0] * K + 3, r[1] * K + 3, r[2] * K - 6, r[3] * K - 6);
    ox.fillStyle = ox.strokeStyle; ox.fillText(n, (r[0] + r[2]) * K - ox.measureText(n).width - 10, (r[1] + r[3]) * K - 10);
  }
  m.items.forEach((it, i) => {
    if (GROUP[it.t] || !bx[i]) return;
    const [x, y, bw, bh] = shown(it, bx[i]), on = preview ? i === preview.index : i === sel;
    ox.setLineDash(on ? [] : [8, 6]);
    ox.strokeStyle = preview && on ? (preview.reason ? lcd('err') : lcd('ok')) : on ? lcd('accent') : lcd('fg') + '70';
    ox.strokeRect(x * K + 1, y * K + 1, bw * K - 2, bh * K - 2);
    ox.fillStyle = ox.strokeStyle; ox.fillText((i + 1) + ' ' + label(it) + (bare(it, bx[i]) ? ' (크기 모름)' : ''), x * K + 6, y * K + 24);
  });
  if (preview?.reason && preview.at) { ox.fillStyle = lcd('err'); ox.beginPath(); ox.arc(preview.at[0] * K, preview.at[1] * K, 10, 0, 7); ox.fill(); }
}

// ---- 팔레트 ---------------------------------------------------------------------------------------
function renderPalette() {
  const groups = {};
  for (const t of TYPES) (groups[GROUP[t] || (S.$defs[t].properties.src ? '데이터(중계 어댑터)' : '컴포넌트')] ??= []).push(t);
  $('pal').innerHTML = Object.entries(groups).map(([g, ts]) => '<h3>' + g + '</h3>' + ts.map((t) => {
    const r = model ? dropped(w, S, model, t, 120, 120).reason : '파일을 못 읽음';
    return '<div class="item comp' + (r ? ' off' : '') + '" role="button" tabindex="0"' + (r ? ' aria-disabled="true"' : '') + ' data-t="' + t + '" title="' + (r || S.$defs[t].description || '').replace(/"/g, '&quot;') + '">' + NAME[t] + '<small>' + t + (r ? ' · 놓을 수 없음' : '') + '</small></div>';
  }).join('')).join('') + '<p class="note">회색 = 지금 놓으면 기기가 거절한다(마우스를 올리면 이유).</p>';
  if (model) fwParse(w, JSON.stringify(model));
  document.querySelectorAll('.comp').forEach((e) => e.onpointerdown = (ev) => {
    if (e.classList.contains('off')) { say('막음: ' + e.title, 'err'); return; }
    drag = { kind: 'new', t: e.dataset.t }; ghost(ev, NAME[e.dataset.t]); ev.preventDefault();
  });
  // Keyboard: Enter / Space drops it at the screen's centre, through the same check as a drop.
  document.querySelectorAll('.comp').forEach((e) => e.onkeydown = (ev) => {
    if (ev.key !== 'Enter' && ev.key !== ' ') return;
    ev.preventDefault();
    if (e.classList.contains('off')) { say('막음: ' + e.title, 'err'); return; }
    const p = dropped(w, S, model, e.dataset.t, 120, 120);
    if (p.reason) { say('막음: ' + p.reason, 'err'); paint(); return; }
    sel = p.index; commit(p.model);
    document.querySelector('.comp[data-t="' + e.dataset.t + '"]')?.focus();
  });
}
function ghost(ev, t) { const g = $('ghost'); if (t !== undefined) g.textContent = t; g.style.display = t === null ? 'none' : 'block'; g.style.left = ev.clientX + 12 + 'px'; g.style.top = ev.clientY + 8 + 'px'; }

// ---- 끌기: 새로 놓기 · 옮기기 · 높이 · 지우기 ------------------------------------------------------------
function at(ev) { const r = $('over').getBoundingClientRect(); return [(ev.clientX - r.left) / r.width * 240, (ev.clientY - r.top) / r.height * 240]; }
const inside = ([x, y]) => x >= 0 && y >= 0 && x < 240 && y < 240;
$('over').onpointerdown = (ev) => {
  if (!model || refusal(w, S, model)) return;
  const [x, y] = at(ev), bx = boxes(w);
  let hit = -1;
  for (let i = model.items.length - 1; i >= 0 && hit < 0; i--) { const b = shown(model.items[i], bx[i]); if (!GROUP[model.items[i].t] && x >= b[0] && x < b[0] + b[2] && y >= b[1] && y < b[1] + b[3]) hit = i; }
  sel = hit; all();
  if (hit < 0) return;
  const it = model.items[hit], b = own(it, bx[hit]);
  drag = it.t === 'rect' && y >= b[1] + b[3] - 3 ? { kind: 'h', i: hit, y0: b[1] } : { kind: 'move', i: hit, dx: x - (b[0] + b[2] / 2), dy: y - (b[1] + b[3] / 2) };
  ev.preventDefault();
};
document.onpointermove = (ev) => {
  if (!drag) return;
  const p = at(ev);
  if (drag.kind === 'new') ghost(ev);
  if (drag.kind !== 'h' && !inside(p)) {
    preview = drag.kind === 'move' ? { model: { ...model, items: model.items.filter((_, i) => i !== drag.i) }, index: -1, reason: null, del: true } : null;
    say(drag.kind === 'move' ? '놓으면 ' + label(model.items[drag.i]) + ' 를 지워요' : '화면 위에 놓아요');
  } else if (drag.kind === 'new') {
    const slot = ev.altKey ? null : slotAt(S, model, p[0], p[1]);
    preview = { ...dropped(w, S, model, drag.t, p[0], p[1], slot), at: p, slot: slot && 'slot' in S.$defs[drag.t].properties ? slot : null };
  } else if (drag.kind === 'move') {
    const slot = ev.altKey || !('slot' in S.$defs[model.items[drag.i].t].properties) ? null : slotAt(S, model, p[0], p[1]);
    preview = { ...(slot ? slotted(w, S, model, drag.i, slot) : placed(w, S, model, drag.i, p[0] - drag.dx, p[1] - drag.dy)), index: drag.i, at: p, slot };
  } else {
    const m = JSON.parse(JSON.stringify(model));
    m.items[drag.i].h = Math.max(1, Math.round(p[1] - drag.y0));
    preview = { model: m, index: drag.i, reason: refusal(w, S, m), at: p };
  }
  if (preview && !preview.del) say(preview.reason ? '놓을 수 없음: ' + preview.reason : '놓으면 ' + JSON.stringify(preview.model.items[preview.index]), preview.reason ? 'err' : 'ok');
  paint();
};
document.onpointerup = () => {
  if (!drag) return;
  const p = preview; drag = null; preview = null; ghost({}, null);
  if (!p) { paint(); return; }
  if (p.reason) { say('막음: ' + p.reason, 'err'); paint(); return; }
  if (p.del) sel = -1; else sel = p.index;
  commit(p.model);
};
function remove(i) { const m = JSON.parse(JSON.stringify(model)); m.items.splice(i, 1); sel = -1; commit(m); }
document.onkeydown = (ev) => {
  if (ev.target.closest && ev.target.closest('input, select')) return;
  if ((ev.key === 'Delete' || ev.key === 'Backspace') && model && sel >= 0) { remove(sel); ev.preventDefault(); }
  if (ev.key === 'Escape' && drag) { drag = null; preview = null; ghost({}, null); paint(); }
  const step = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[ev.key];
  if (step && !ev.altKey && model && sel >= 0 && !drag && !GROUP[model.items[sel].t] && !refusal(w, S, model)) {
    const b = own(model.items[sel], boxes(w)[sel]), k = ev.shiftKey ? 10 : 1;
    const p = placed(w, S, model, sel, b[0] + b[2] / 2 + step[0] * k, b[1] + b[3] / 2 + step[1] * k);
    if (p.reason) say('막음: ' + p.reason, 'err'); else commit(p.model);
    ev.preventDefault();
  }
};

// ---- 오른쪽: 띠 목록(끌어서 순서) · 속성 폼 ------------------------------------------------------------
function renderLayers() {
  if (!model) { $('layers').innerHTML = ''; return; }
  const row = (i, on, body) => '<div class="item layer' + (on ? ' sel' : '') + '" role="option" tabindex="' + (on ? 0 : -1) + '" aria-selected="' + on + '" data-i="' + i + '">' + body + '</div>';
  $('layers').innerHTML = row(-1, sel < 0, '페이스 <span class="note">bg ' + model.bg + (model.layout ? ' · 레이아웃 ' + model.layout : '') + '</span>') + model.items.map((it, i) =>
    row(i, i === sel, (i + 1) + '. ' + label(it) + (it.slot ? ' <span class="note">칸 ' + it.slot + '</span>' : '') + (GROUP[it.t] ? ' <span class="note">' + GROUP[it.t] + '</span>' : '') + '<button data-del="' + i + '" title="지우기" aria-label="' + (i + 1) + '. ' + label(it) + ' 지우기">×</button>')).join('');
  let from = null;
  document.querySelectorAll('.layer').forEach((e) => {
    const i = +e.dataset.i;
    e.onpointerdown = (ev) => { if (ev.target.dataset.del !== undefined) return; sel = i; from = i; all(); };
    e.onpointerenter = () => { if (from !== null && i >= 0) e.classList.add('over'); };
    e.onpointerleave = () => e.classList.remove('over');
    // Keyboard: ↑↓ walk the list, Enter / Space pick, Alt+↑↓ move the item one place (the same reorder as a drag).
    e.onkeydown = (ev) => {
      if (ev.target !== e) return;
      const d = ev.key === 'ArrowUp' ? -1 : ev.key === 'ArrowDown' ? 1 : 0;
      if (d && ev.altKey && i >= 0) {
        const j = i + d;
        if (j >= 0 && j < model.items.length) { const m = JSON.parse(JSON.stringify(model)), [it] = m.items.splice(i, 1); m.items.splice(j, 0, it); sel = j; if (commit(m)) focusLayer(); }
      } else if (d) { const n = e.parentNode.children[Math.max(0, Math.min(model.items.length, i + 1 + d))]; if (n) { sel = +n.dataset.i; all(); focusLayer(); } }
      else if (ev.key === 'Enter' || ev.key === ' ') { sel = i; all(); focusLayer(); }
      else return;
      ev.preventDefault(); ev.stopPropagation();
    };
    e.onpointerup = () => {
      if (from !== null && from >= 0 && i >= 0 && i !== from) {
        const m = JSON.parse(JSON.stringify(model)), [it] = m.items.splice(from, 1);
        m.items.splice(i, 0, it); sel = i; commit(m);
      }
      from = null;
    };
  });
  document.querySelectorAll('[data-del]').forEach((b) => b.onclick = () => remove(+b.dataset.del));
}
function focusLayer() { document.querySelector('.layer.sel')?.focus(); }
// Where a left-out key comes from (the schema's "inherits": face, system), with the value it has there.
function from(k, def, it) {
  if (!it) return k === 'h12' ? '시스템 h12' : '';   // the face's own keys: h12 from the system
  if (k === 'h12') return model.h12 !== undefined ? '페이스 h12 = ' + (model.h12 ? '12시' : '24시') : '페이스 없음 → 시스템 h12';
  if (k === 'c') return model.c !== undefined ? '페이스 c ' + model.c : '페이스 c 없음 — 기기가 거절';
  return def.inherits;
}
function field(k, def, v, required, it) {
  const r = def.$ref ? S.$defs[def.$ref.split('/').pop()] : def, d = DEFAULT[k];
  const none = def.inherits ? '상속' : d !== undefined ? '기본값' : '없음';
  const inh = !required && v === undefined;
  let inp;
  if (r.enum || r.type === 'boolean') {
    // a slot: the face layout's slots only (the device refuses the others)
    const opts = k === 'slot' ? Object.keys(S.$defs.layout.slots[model.layout] ?? {}) : r.enum ?? [true, false];
    inp = '<select data-k="' + k + '" aria-label="' + k + '">' + (required ? '' : '<option value="">' + none + '</option>') + opts.map((o) => '<option value="' + o + '"' + (v === o ? ' selected' : '') + '>' + (o === true ? '켬' : o === false ? '끔' : o) + '</option>').join('') + '</select>';
  } else if (def.$ref?.endsWith('color')) {
    inp = '<input type="color" data-k="' + k + '" aria-label="' + k + '" value="' + (v ?? '#000000') + '"> <code>' + (v ?? '—') + '</code>' + (inh || required ? '' : ' <button data-clear="' + k + '" title="키를 빼서 ' + none + '">' + none + '으로</button>');
  } else if (def.$ref?.endsWith('/src')) {   // an adapter name (relay/adapters/<name>.json)
    inp = '<input type="text" data-k="' + k + '" aria-label="' + k + ' (어댑터 이름)" maxlength="11" spellcheck="false" value="' + (v ?? '') + '">';
  } else {
    inp = '<input type="number" data-k="' + k + '" aria-label="' + k + '" min="' + r.minimum + '" max="' + r.maximum + '" step="1" value="' + (v ?? '') + '">';
  }
  const why = def.inherits ? ' ← ' + from(k, def, it) : d !== undefined ? ' = ' + d + ' (기본값)' : it?.slot && 'xywh'.includes(k) ? ' ← 칸 ' + it.slot : '';
  return '<tr><td title="' + (def.description || '').replace(/"/g, '&quot;') + '">' + k + '</td><td>' + inp + (inh && why ? ' <span class="inh">' + none + why + '</span>' : '') + '</td></tr>';
}
function renderProps() {
  if (!model) { $('props').innerHTML = ''; return; }
  const it = sel >= 0 ? model.items[sel] : null, def = it ? S.$defs[it.t] : S;
  $('ptitle').textContent = it ? '속성 — ' + (sel + 1) + '. ' + label(it) + ' (' + it.t + ')' : '속성 — 페이스';
  const keys = Object.keys(def.properties).filter((k) => k !== 't' && k !== 'items' && k !== 'v');
  $('props').innerHTML = (keys.length ? '<table>' + keys.map((k) => field(k, def.properties[k], (it ?? model)[k], def.required.includes(k), it)).join('') + '</table>' : '<p class="note">키 없음 — 위치는 시간이 정해요.</p>') +
    '<p class="note">' + (it ? (S.$defs[it.t].description || '') : '화면 파일 v' + model.v + ' · ' + new TextEncoder().encode(text).length + ' / 2,048 B · 항목 ' + model.items.length + ' / ' + S.properties.items.maxItems) + '</p>';
  $('props').querySelectorAll('[data-clear]').forEach((e) => e.onclick = () => {
    const m = JSON.parse(JSON.stringify(model));
    delete (sel >= 0 ? m.items[sel] : m)[e.dataset.clear];
    if (!commit(m)) renderProps();
  });
  $('props').querySelectorAll('[data-k]').forEach((e) => e.onchange = () => {
    const k = e.dataset.k;
    if (k === 'layout' && !it) { if (!commit(relaid(w, S, model, e.value))) renderProps(); return; }   // slots it lacks: x, y where they were
    if (k === 'slot' && it) {   // into a slot, or out of it at the same place
      const b = boxes(w)[sel], p = e.value ? slotted(w, S, model, sel, e.value) : placed(w, S, model, sel, b[0] + b[2] / 2, b[1] + b[3] / 2);
      if (p.reason) { say('막음: ' + p.reason, 'err'); renderProps(); } else commit(p.model);
      return;
    }
    const m = JSON.parse(JSON.stringify(model)), tgt = sel >= 0 ? m.items[sel] : m, d = (it ? S.$defs[it.t] : S).properties[k];
    if (e.value === '' && e.tagName === 'SELECT') delete tgt[k];
    else tgt[k] = d.type === 'boolean' ? e.value === 'true' : d.enum ? (typeof d.enum[0] === 'number' ? +e.value : e.value) : e.type === 'color' ? e.value.toUpperCase() : e.type === 'text' ? e.value : Number(e.value);
    if (!commit(m)) renderProps();
  });
}
function all() { renderPalette(); renderLayers(); renderProps(); paint(); }

$('zoom').onchange = () => { $('wrap').style.width = $('wrap').style.height = 240 * +$('zoom').value + 12 + 'px'; };
$('t').oninput = $('scenario').onchange = paint;
$('save').onclick = () => vsc ? vsc.postMessage({ type: 'save' }) : say('(브라우저: 확장 없음) 저장할 파일이 없어요');
window.addEventListener('message', (e) => { if (e.data?.type === 'doc') { $('dirty').textContent = e.data.dirty ? '● 저장 안 됨' : ''; if (e.data.text !== text) load(e.data.text); } });
$('zoom').onchange();
load(text);
document.body.dataset.painted = '1';
})();
</script></body></html>`;
}
