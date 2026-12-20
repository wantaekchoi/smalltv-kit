// node --test test/  (after tsc). Dry run of the storyboard's way out: a fake device on 127.0.0.1 records the requests.
import test from 'node:test';
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { storyboardRequests, sendRequests, storyboardHtml, storyDayUtc } from '../out/storyboard.js';

const sys = { bri: 160, nightBri: 40, nightFrom: 0, nightTo: 6, rotateMin: 30, h12: true };
const screen = '{"v":1,"bg":"#102030","items":[{"t":"clock","x":30,"y":60,"c":"#9CDCFE","size":76,"h12":false}]}';

test('requests: settings form keys of docs/reference/api.yaml, the saved screen as is', () => {
  const r = storyboardRequests(sys, screen);
  assert.deepEqual(r.map((x) => `${x.method} ${x.path} ${x.type}`), ['POST /api/settings application/x-www-form-urlencoded', 'PUT /api/screen application/json']);
  assert.equal(r[0].body, 'bri=160&night_bri=40&night_from=0&night_to=6&rotate_min=30&h12=1');
  assert.equal(r[1].body, screen);
  assert.throws(() => storyboardRequests({ ...sys, rotateMin: 7 }, screen), /rotate_min/);
  assert.throws(() => storyboardRequests({ ...sys, nightTo: 24 }, screen), /night_to/);
  assert.throws(() => storyboardRequests({ ...sys, bri: 1.5 }, screen), /bri/);
  assert.throws(() => storyboardRequests(sys, '{"v":1,"pad":"' + 'x'.repeat(2048) + '"}'), /2,048/);
});

test('send: X-SmallTV header, bodies arrive, stops at the first refusal', async () => {
  const got = [];
  const srv = createServer((req, res) => {
    let b = '';
    req.on('data', (c) => { b += c; });
    req.on('end', () => {
      got.push({ m: req.method, u: req.url, h: req.headers['x-smalltv'], t: req.headers['content-type'], b });
      const refuse = req.url === '/api/settings' && b.includes('bri=0');
      res.writeHead(refuse ? 400 : 200, { 'Content-Type': 'application/json' });
      res.end(refuse ? '{"error":"bri"}' : '{"saved":true}');
    });
  });
  await new Promise((r) => srv.listen(0, '127.0.0.1', r));
  const host = `127.0.0.1:${srv.address().port}`;
  try {
    const lines = await sendRequests(host, storyboardRequests(sys, screen));
    assert.deepEqual(lines, ['POST /api/settings -> 200 {"saved":true}', 'PUT /api/screen -> 200 {"saved":true}']);
    assert.deepEqual(got.map((g) => [g.m, g.u, g.h, g.t]), [['POST', '/api/settings', '1', 'application/x-www-form-urlencoded'], ['PUT', '/api/screen', '1', 'application/json']]);
    assert.equal(got[0].b, 'bri=160&night_bri=40&night_from=0&night_to=6&rotate_min=30&h12=1');
    assert.equal(got[1].b, screen);
    got.length = 0;
    const stop = await sendRequests(host, storyboardRequests({ ...sys, bri: 0 }, screen));
    assert.equal(stop.length, 1); assert.match(stop[0], /-> 400/); assert.equal(got.length, 1);
  } finally { srv.close(); }
});

test('storyboard page: CSP, data embedded safely, sim exports used', () => {
  const h = storyboardHtml({ wasmUri: 'u/renderer.wasm', csp: 'vscode-src', nonce: 'N', faces: { weather: '{}', clock: '{}', jelly: '{}', file: '{"x":"</script>"}' }, forecast: '{}', near: '{}', dayUtc: storyDayUtc, tz: 32400 });
  assert.match(h, /script-src 'nonce-N' 'wasm-unsafe-eval'; connect-src vscode-src;/);
  assert.doesNotMatch(h, /<\/script>"/);
  assert.match(h, /w\.sim_turns\(\)/);
});

test('30 s rotation: the request carries rotate_min=255 and the device code (wasm) turns twice a minute', async () => {
  const { readFileSync } = await import('node:fs');
  const r = storyboardRequests({ ...sys, rotateMin: 255 }, screen);
  assert.match(JSON.stringify(r), /rotate_min=255|"rotate_min":"255"/);
  const w = (await WebAssembly.instantiate(readFileSync(new URL('../../studio/renderer.wasm', import.meta.url)), {})).instance.exports;
  w.sim_set(160, 40, 0, 0, 255);   // no night
  w.sim_reset();
  w.sim_step(storyDayUtc + 12 * 3600, 0, 0);
  const t0 = w.sim_turns();
  w.sim_step(storyDayUtc + 12 * 3600 + 120, 0, 120000);
  assert.equal(w.sim_turns() - t0, 4);   // 120 s / 30 s
});
