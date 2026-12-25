// The update page script (kUpdatePage, src/net/web_page.cpp) against a fake DOM, fetch and clock. node --test test/page/
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import vm from 'node:vm';
import { submitForms } from './form_scope.mjs';

const src = readFileSync(new URL('../../src/net/web_page.cpp', import.meta.url), 'utf8');
const html = src.split('kUpdatePage[] PROGMEM')[1].split(')HTML";')[0];
const script = html.split('<script>')[1].split('</script>')[0];

// The file make_manifest.py writes: base64 of <4I32sI (magic, fmt 2, seq, size, sha256, flags), a newline,
// the board, a newline. Board names here are made up (scripts/boundary.sh: tests name no real board).
const BOARD = 'zz_board_a';
function b64(seq) {
  const b = Buffer.alloc(52);
  b.writeUInt32LE(0x34565453, 0); b.writeUInt32LE(2, 4); b.writeUInt32LE(seq, 8); b.writeUInt32LE(4, 12);
  return b.toString('base64');
}
function manifest(seq, board = BOARD) { return b64(seq) + '\n' + (board == null ? '' : board + '\n'); }

// update: what POST /update does (a Promise of {status, body}, or a rejection); diags: fw_seq answers in order
// (null = no answer), the first one is the page load.
function page(update, diags) {
  const el = {}, posts = [], timers = [], diagCalls = [];
  const $ = (id) => (el[id] ??= { textContent: '', files: [] });
  const ctx = {
    atob, JSON, AbortSignal,
    FormData: class { constructor() { this.parts = []; } append(...a) { this.parts.push(a); } },
    document: { getElementById: $ },
    setTimeout: (f) => timers.push(f),
    fetch: (u, o) => {
      if (u === '/api/diag') {
        const s = diags[diagCalls.push(u) - 1];
        return s == null ? Promise.reject(new Error('down')) : Promise.resolve({ json: async () => ({ fw_seq: s, upd_last: 'none', board: BOARD }) });
      }
      posts.push({ u, o });
      return update().then((r) => ({ status: r.status, text: async () => r.body }));
    },
  };
  vm.runInNewContext(script, ctx);
  const flush = () => new Promise((r) => setImmediate(r));
  const pick = (m) => { $('bin').files = [{ name: 'firmware.bin' }]; $('man').files = [{ text: async () => m }]; };
  const tick = async () => { await flush(); timers.splice(0).forEach((f) => f()); await flush(); };
  return { ctx, $, posts, timers, diagCalls, pick, flush, tick };
}

test('sends the bin to the existing POST /update with X-SmallTV, the manifest line and X-Board', async () => {
  const p = page(() => new Promise(() => {}), [100]);
  await p.flush();   // the page-load /api/diag (its board)
  p.pick(manifest(200));
  await p.flush();   // the page-load /api/diag
  assert.equal(p.ctx.go(), false);   // the form never submits itself
  await p.flush();
  assert.equal(p.posts.length, 1);
  assert.equal(p.posts[0].u, '/update');
  assert.equal(p.posts[0].o.method, 'POST');
  assert.deepEqual({ ...p.posts[0].o.headers }, { 'X-SmallTV': '1', 'X-Manifest': b64(200), 'X-Board': BOARD });
  assert.equal(p.$('b').textContent, BOARD);
  assert.equal(p.$('fb').textContent, BOARD);
  assert.equal(p.posts[0].o.body.parts[0][0], 'firmware');
  assert.match(p.$('m').textContent, /100 → 200/);
});

test('a seq refusal (403) shows the answer and the device fw_seq again, and does not poll', async () => {
  const p = page(async () => ({ status: 403, body: '{"error":"seq"}' }), [100, 100]);
  await p.flush();   // the page-load /api/diag (its board)
  p.pick(manifest(100));
  p.ctx.go();
  await p.flush(); await p.flush();
  assert.match(p.$('m').textContent, /거절: 기기에 같거나 더 새 펌웨어/);
  assert.match(p.$('r').textContent, /403 \{"error":"seq"\}/);
  assert.equal(p.diagCalls.length, 2);
  assert.equal(p.timers.length, 0);
});

test('a hash refusal (400) is shown as one', async () => {
  const p = page(async () => ({ status: 400, body: '{"error":"hash"}' }), [100, 100]);
  await p.flush();   // the page-load /api/diag (its board)
  p.pick(manifest(200));
  p.ctx.go();
  await p.flush(); await p.flush();
  assert.match(p.$('m').textContent, /거절: firmware\.bin 이 firmware\.manifest 와 짝이 아니에요/);
  assert.equal(p.timers.length, 0);
});

test('after a 200 it polls /api/diag through the restart until fw_seq is the manifest seq', async () => {
  const p = page(async () => ({ status: 200, body: '{"ok":true,"seq":200}' }), [100, null, null, 200]);
  await p.flush();   // the page-load /api/diag (its board)
  p.pick(manifest(200));
  p.ctx.go();
  await p.flush(); await p.flush();
  assert.match(p.$('m').textContent, /전원을 끄지 마세요/);
  for (let i = 0; i < 3; i++) await p.tick();
  assert.match(p.$('m').textContent, /설치했어요 \(펌웨어 번호 200\)/);
});

test('no answer to the POST also polls; the old fw_seq means not installed', async () => {
  const p = page(() => Promise.reject(new Error('reset')), [100, 100]);
  await p.flush();   // the page-load /api/diag (its board)
  p.pick(manifest(200));
  p.ctx.go();
  await p.flush(); await p.flush();
  await p.tick();
  assert.match(p.$('m').textContent, /설치되지 않았어요/);
});

test('a file that is not a manifest sends nothing', async () => {
  const p = page(async () => ({ status: 200, body: '' }), [100]);
  await p.flush();   // the page-load /api/diag (its board)
  p.pick('hello');
  p.ctx.go();
  await p.flush();
  assert.equal(p.posts.length, 0);
  assert.equal(p.$('m').textContent, 'firmware.manifest 파일이 아니에요');
});

test('a manifest for another board is not sent and both boards are shown', async () => {
  const p = page(async () => ({ status: 200, body: '' }), [100]);
  await p.flush();
  p.pick(manifest(200, 'zz_board_b'));
  p.ctx.go();
  await p.flush();
  assert.equal(p.posts.length, 0);
  assert.equal(p.$('b').textContent, BOARD);
  assert.equal(p.$('fb').textContent, 'zz_board_b');
  assert.match(p.$('m').textContent, /다른 기기의 펌웨어예요: 이 기기는 zz_board_a, 파일은 zz_board_b/);
});

test('a manifest without the board line (older make_manifest.py) is not sent', async () => {
  const p = page(async () => ({ status: 200, body: '' }), [100]);
  await p.flush();
  p.pick(manifest(200, null));
  p.ctx.go();
  await p.flush();
  assert.equal(p.posts.length, 0);
  assert.equal(p.$('fb').textContent, '없음');
  assert.match(p.$('m').textContent, /다른 기기의 펌웨어예요: .*기기 종류 없음/);
});

test('a board refusal from the device (400 board) is shown as one', async () => {
  const p = page(async () => ({ status: 400, body: '{"error":"board"}' }), [100, 100]);
  await p.flush();
  p.pick(manifest(200));
  p.ctx.go();
  await p.flush(); await p.flush();
  assert.match(p.$('m').textContent, /거절: 다른 기기의 펌웨어예요/);
});

test('pressing 올리기 runs the page go() and keeps the form from submitting itself (form scope)', async () => {
  const p = page(async () => ({ status: 200, body: '' }), [100]);
  await p.flush();
  assert.deepEqual(submitForms(html, p.ctx).map((f) => f.result), [false]);
  assert.equal(p.$('m').textContent, '두 파일을 모두 고르세요');
});
