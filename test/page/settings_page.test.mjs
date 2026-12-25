// The settings page script (src/net/web_page.cpp) against a fake DOM, fetch and clock. node --test test/page/
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import vm from 'node:vm';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { submitForms } from './form_scope.mjs';

// The page with the generated face macros (tools/features.py, [kit] custom_features) put in, as the compiler does.
const gen = JSON.parse(execFileSync('python3', [fileURLToPath(new URL('../../tools/features.py', import.meta.url)), 'page'], { encoding: 'utf8' }));
const src = readFileSync(new URL('../../src/net/web_page.cpp', import.meta.url), 'utf8')
  .replace(/\)HTML"((?: \w+)+) R"HTML\(/g, (_, names) => names.trim().split(' ').map((n) => gen[n]).join(''));
const script = src.split('<script>')[1].split('</script>')[0];

function page(screen = new Promise(() => {}), putStatus = 200) {
  const el = {}, posts = [], timers = [], puts = [];
  const $ = (id) => (el[id] ??= { value: '', textContent: '' });
  let answer;   // resolves the fetch in flight
  const ctx = {
    URLSearchParams, FormData: class {},
    document: { getElementById: $, querySelectorAll: () => [] },
    fetch: (u, o) => {
      if (u === '/api/state') return new Promise(() => {});
      if (u === '/api/screen' && !o) return screen.then((t) => ({ ok: true, text: async () => t }));
      if (u === '/api/screen') { puts.push(o); return Promise.resolve({ ok: putStatus === 200, json: async () => putStatus === 200 ? { saved: true } : { error: 'bounds' } }); }
      posts.push(String(o.body));
      return new Promise((r) => { answer = () => r({ ok: true, json: async () => ({ saved: true }) }); });
    },
    setTimeout: (f) => timers.push(f), clearTimeout: () => timers.splice(0),   // ponytail: one pending timer at a time
  };
  vm.runInNewContext(script, ctx);
  ctx.fill({ bri: 50, night_bri: 5, night_from: 22, night_to: 7, tz: 'KST-9', city: 'x', lat: 0, lon: 0, rotate_min: 0, h12: 0, theme: 0 });
  const slide = (v) => { $('bri').value = v; $('bri').oninput?.(); };
  const change = (v) => { slide(v); $('bri').onchange(); };
  const tick = () => timers.splice(0).forEach((f) => f());
  return { ctx, posts, puts, slide, change, tick, answer: async () => { answer(); await new Promise((r) => setImmediate(r)); } };
}

test('a saved slider remembers the value it sent, not the one under the thumb when the answer came', async () => {
  const p = page();
  p.change('40'); p.tick();
  p.slide('60');   // moving again before the answer
  await p.answer();
  assert.deepEqual(p.posts, ['bri=8']);
  assert.equal(p.ctx.O.bri, '40');
});

test('holding an arrow key sends one write for the last value', async () => {
  const p = page();
  for (const v of ['30', '40', '50', '60', '70']) p.change(v);
  p.tick();
  assert.deepEqual(p.posts, ['bri=44']);
});

test('brightness steps are logarithmic: 5% is level 1, 100% is 255, and 0-255 reads as the nearest step', () => {
  const p = page();
  const $ = p.ctx.document.getElementById;
  assert.equal($('bri').value, 70);            // 50 -> 44
  assert.equal($('o_bri').textContent, '70%');
  assert.equal($('night_bri').value, 25);      // 5 is lit: not shown as off
  assert.equal($('o_night_bri').textContent, '25%');
  p.ctx.fill({ bri: 1, night_bri: 255, night_from: 0, night_to: 0, tz: '', city: '', lat: 0, lon: 0 });
  assert.equal($('bri').value, 5);             // the dimmest lit level
  assert.equal($('o_bri').textContent, '5%');
  assert.equal($('night_bri').value, 100);
  p.change('100'); p.tick(); p.change('5'); p.tick(); p.change('0'); p.tick();
  assert.deepEqual(p.posts, ['bri=255', 'bri=1', 'bri=0']);
  $('night_bri').value = '0'; $('night_bri').onchange(); p.tick();
  assert.equal(p.posts.at(-1), 'night_bri=0');
  assert.equal($('o_night_bri').textContent, '100%');
  const levels = [];
  for (let v = 0; v <= 100; v += 5) { p.change(String(v)); p.tick(); p.ctx.O.bri = ''; levels.push(+p.posts.at(-1).slice(4)); }
  assert.equal(levels.length, 21);
  for (let i = 1; i < 21; i++) assert.ok(levels[i] > levels[i - 1], levels.join());
  for (const [i, bri] of levels.entries()) {   // what a step wrote reads back as that step
    p.ctx.fill({ bri, night_bri: bri, night_from: 0, night_to: 0, tz: '', city: '', lat: 0, lon: 0 });
    assert.equal($('bri').value, i * 5);
  }
});

test('an untouched form sends nothing, even where the step rounds the stored value', () => {
  const p = page();
  p.ctx.save();
  assert.deepEqual(p.posts, []);
});

test('night hours are time inputs: 22 shows as 22:00 and 23:00 saves as 23', () => {
  const p = page();
  const $ = p.ctx.document.getElementById;
  assert.equal($('night_from').value, '22:00');
  assert.equal($('night_to').value, '07:00');
  $('night_from').value = '23:00';
  p.ctx.save();
  assert.deepEqual(p.posts, ['night_from=23']);
});

test('face rotation is one select, off by default in the list, saved on change', async () => {
  const p = page();
  const $ = p.ctx.document.getElementById;
  assert.equal(String($('rotate_min').value), '0');
  const opts = [...src.split('<select id=rotate_min>')[1].split('</select>')[0].matchAll(/value=(\d+)>([^<]*)/g)].map((m) => [m[1], m[2]]);
  assert.deepEqual(opts, [['0', '끔'], ['255', '30초마다'], ['1', '1분마다'], ['5', '5분마다'], ['10', '10분마다'], ['30', '30분마다']]);
  assert.match(src, /<label for=rotate_min>화면 자동으로 넘기기<\/label>/);
  $('rotate_min').value = '5'; $('rotate_min').onchange(); p.tick();
  assert.deepEqual(p.posts, ['rotate_min=5']);
  await p.answer();
  assert.equal(p.ctx.O.rotate_min, '5');
  p.ctx.save();
  assert.equal(p.posts.length, 1);   // already saved: the form has nothing new
});

test('rotation faces are checkboxes in kFaces order, all checked for "" and posted as names on change', async () => {
  const names = [...gen.FACES_CHECKS.matchAll(/id=rf_(\w+) /g)].map((m) => m[1]);
  assert.deepEqual(names, [...gen.FACES_NAMES.matchAll(/(\w+):'/g)].map((m) => m[1]));
  assert.ok(names.length >= 3 && names[1] === 'clock');
  const group = src.split("<div class=c role=group aria-label='자동으로 넘길 화면'>")[1].split('</div>')[0];
  assert.equal(group, gen.FACES_CHECKS);
  assert.ok(src.indexOf('<select id=rotate_min>') < src.indexOf('id=rf_clock'));   // under 화면 자동으로 넘기기
  const p = page();
  const $ = p.ctx.document.getElementById;
  p.ctx.fill({ bri: 50, night_bri: 5, night_from: 22, night_to: 7, tz: 'KST-9', city: 'x', lat: 0, lon: 0, rotate_min: 5, h12: 0, theme: 0, rotate_faces: '' });
  assert.ok(names.every((n) => $('rf_' + n).checked));   // "" = every face
  $('rf_clock').checked = false; $('rf_clock').onchange.call($('rf_clock')); p.tick();
  assert.deepEqual(p.posts, ['rotate_faces=' + encodeURIComponent(names.filter((n) => n !== 'clock').join(','))]);
  await p.answer();
  p.ctx.save();
  assert.equal(p.posts.length, 1);   // already saved
  p.ctx.fill({ bri: 50, night_bri: 5, night_from: 22, night_to: 7, tz: 'KST-9', city: 'x', lat: 0, lon: 0, rotate_min: 5, h12: 0, theme: 0, rotate_faces: names[2] + ',clock' });
  assert.deepEqual(names.filter((n) => $('rf_' + n).checked), ['clock', names[2]]);
  $('rf_clock').checked = false; $('rf_clock').onchange.call($('rf_clock')); p.tick();
  assert.equal(p.posts.at(-1), 'rotate_faces=' + names[2]);
  await p.answer();
  const last = $('rf_' + names[2]);
  last.checked = false; last.onchange.call(last); p.tick();   // the last one stays
  assert.equal(last.checked, true);
  assert.equal(p.posts.length, 2);
  assert.equal($('m').textContent, '화면을 하나는 남겨 두세요');
});

test('rotation boxes come checked and disabled until /api/state fills them; all checked again saves ""', async () => {
  const boxes = [...gen.FACES_CHECKS.matchAll(/<input ([^>]*)>/g)].map((m) => m[1]);
  assert.ok(boxes.length >= 3);
  for (const b of boxes) assert.match(b, /^type=checkbox id=rf_\w+ checked disabled$/);   // all = the default, no tap while loading
  const p = page();   // fill() ran: enabled
  const $ = p.ctx.document.getElementById;
  const names = boxes.map((b) => b.match(/id=rf_(\w+)/)[1]);
  assert.ok(names.every((n) => $('rf_' + n).disabled === false));
  $('rf_clock').checked = false; $('rf_clock').onchange.call($('rf_clock')); p.tick();
  await p.answer();
  $('rf_clock').checked = true; $('rf_clock').onchange.call($('rf_clock')); p.tick();
  assert.equal(p.posts.at(-1), 'rotate_faces=');   // every face again: 0, not the explicit list
});

test('12-hour clock is one select, 24-hour first, saved on change', async () => {
  const p = page();
  const $ = p.ctx.document.getElementById;
  assert.equal(String($('h12').value), '0');
  const opts = [...src.split('<select id=h12>')[1].split('</select>')[0].matchAll(/value=(\d+)>/g)].map((m) => m[1]);
  assert.deepEqual(opts, ['0', '1']);
  $('h12').value = '1'; $('h12').onchange(); p.tick();
  assert.deepEqual(p.posts, ['h12=1']);
  await p.answer();
  assert.equal(p.ctx.O.h12, '1');
});

test('theme is one select, auto first, saved on change', async () => {
  const p = page();
  const $ = p.ctx.document.getElementById;
  assert.equal(String($('theme').value), '0');
  const opts = [...src.split('<select id=theme>')[1].split('</select>')[0].matchAll(/value=(\d+)>/g)].map((m) => m[1]);
  assert.deepEqual(opts, ['0', '1', '2']);
  $('theme').value = '2'; $('theme').onchange(); p.tick();
  assert.deepEqual(p.posts, ['theme=2']);
  await p.answer();
  assert.equal(p.ctx.O.theme, '2');
});

test('the markup uses the native input types', () => {
  const html = src.split('<form onsubmit="return save()">')[1].split('</form>')[0];
  for (const re of [/type=range id=bri min=0 max=100 step=5/, /type=range id=night_bri min=0 max=100 step=5/,
    /type=time id=night_from step=3600 required/, /type=time id=night_to step=3600 required/,
    /type=number id=lat [^>]*step=any/, /type=number id=lon [^>]*step=any/, /inputmode=decimal/,
    /<label for=tzs>/, /<label for=lat>/])
    assert.match(html, re);
  assert.doesNotMatch(html, /city/);   // nothing uses it; /api/settings still takes and returns it
});

const doc = (n) => readFileSync(new URL(`../../docs/screens/${n}.json`, import.meta.url), 'utf8');
const settle = () => new Promise((r) => setImmediate(r));

test('each face button PUTs its docs/screens file with the write header', async () => {
  for (const [k, n] of [['weather', 'chuva12'], ['clock', 'clock'], ['jelly', 'jelly']]) {
    const p = page(); p.ctx.face(k); await settle();
    assert.equal(p.puts[0].method, 'PUT');
    assert.equal(p.puts[0].body, doc(n));
    assert.equal(p.puts[0].headers['X-SmallTV'], '1');
  }
  assert.match(src, /face\('jelly'\)">해파리/);
});

test('the page names the current face from GET /api/screen, else custom', async () => {
  for (const [n, name] of [['chuva12', '날씨'], ['clock', '시계'], ['jelly', '해파리']]) {
    const p = page(Promise.resolve(doc(n) + '\n')); await settle();
    assert.equal(p.ctx.document.getElementById('f').textContent, name);
  }
  const p = page(Promise.resolve('{"v":1,"items":[]}')); await settle();
  assert.equal(p.ctx.document.getElementById('f').textContent, '직접 만든 화면');
});

test('a set face updates the name; a refused one says so and keeps it', async () => {
  const ok = page(Promise.resolve(doc('clock'))); await settle();
  ok.ctx.face('jelly'); await settle();
  assert.equal(ok.ctx.document.getElementById('f').textContent, '해파리');
  const bad = page(Promise.resolve(doc('clock')), 400); await settle();
  bad.ctx.face('jelly'); await settle();
  assert.equal(bad.ctx.document.getElementById('f').textContent, '시계');
  assert.equal(bad.ctx.document.getElementById('m').textContent, '화면을 바꾸지 못했어요');
});

test('time zone: a listed zone selects its name, an unlisted one opens the typing box, and picking a name fills the box', () => {
  const p = page();
  const $ = p.ctx.document.getElementById;
  assert.equal($('tz').hidden, true);   // KST-9 is listed (the fake select keeps any value; the real one answers '' for an unlisted zone)
  const opts = [...src.split('<select id=tzs>')[1].split('</select>')[0].matchAll(/value=(\S+?)>/g)].map((m) => m[1]);
  assert.ok(opts.includes('KST-9') && opts.includes('x'));
  $('tzs').value = 'JST-9'; $('tzs').onchange.call($('tzs'));
  assert.equal($('tz').value, 'JST-9');
  assert.equal($('tz').hidden, true);
  p.ctx.save();
  assert.deepEqual(p.posts, ['tz=JST-9']);
});

// The transit feature's note (features/transit/feature.json): a form that a plain browser cannot send as is (the write
// guard wants X-SmallTV), so its onsubmit posts the form through api() and then shows /api/diag's tr_v.
test('the area pack form posts part "pack" to /api/area-pack with the write header, then shows the reply and tr_v', async () => {
  const m = gen.FACES_NOTES.match(/<form action=\/api\/area-pack onsubmit="([^"]*)">/);
  assert.ok(m, 'the transit note has the pack form');
  assert.match(gen.FACES_NOTES, /<input type=file id=apack name=pack accept=\.pack required>/);
  for (const [status, reply, shown] of [[400, { error: 'crc' }, '올리지 못했어요 (crc) · 지금 파일 번호: 7'], [200, { saved: true }, '올렸어요 · 지금 파일 번호: 7']]) {
    const p = page();
    const sent = [];
    p.ctx.FormData = function (f) { this.form = f; };
    p.ctx.fetch = (u, o) => {
      sent.push([u, o]);
      if (u === '/api/diag') return Promise.resolve({ ok: true, json: async () => ({ tr_v: 7 }) });
      return Promise.resolve({ ok: status === 200, json: async () => reply });
    };
    const form = { action: 'http://h/api/area-pack' };
    assert.equal(vm.runInContext(`(function(){${m[1]}})`, p.ctx).call(form), false);
    await settle(); await settle(); await settle();
    assert.equal(sent[0][0], 'http://h/api/area-pack');
    assert.equal(sent[0][1].method, 'POST');
    assert.equal(sent[0][1].headers['X-SmallTV'], '1');
    assert.equal(sent[0][1].body.form, form);
    assert.equal(sent[1][0], '/api/diag');
    assert.equal(p.ctx.document.getElementById('ap').textContent, shown);
  }
});

test('the transit feature has two faces, the map and the board next to it, each with a button', async () => {
  const names = [...gen.FACES_NAMES.matchAll(/(\w+):'([^']*)'/g)].map((m) => [m[1], m[2]]);
  const i = names.findIndex(([n]) => n === 'transit');
  assert.deepEqual(names.slice(i, i + 2), [['transit', '지하철·기차 지도'], ['board', '버스·지하철 도착']]);
  const p = page(); p.ctx.face('board'); await settle();
  assert.deepEqual(JSON.parse(p.puts[0].body).items, [{ t: 'board' }]);
});

test('a build without the transit feature has no pack form on its page', () => {
  const env = { ...process.env, SMALLTV_FEATURES: 'weather' };
  const g = JSON.parse(execFileSync('python3', [fileURLToPath(new URL('../../tools/features.py', import.meta.url)), 'page'], { encoding: 'utf8', env }));
  assert.doesNotMatch(Object.values(g).join(''), /area-pack/);
  assert.doesNotMatch(src.replace(gen.FACES_NOTES, ''), /area-pack/);   // the core page names no feature endpoint
});

test('every form on the page runs its handler and does not submit itself (form scope)', () => {
  const p = page();
  const forms = submitForms(src.split('kSettingsPage[] PROGMEM')[1].split('kUpdatePage[]')[0], p.ctx);
  assert.equal(forms.length, 2);   // settings, and the transit feature's pack upload
  for (const f of forms) assert.equal(f.result, false, f.handler);
});
