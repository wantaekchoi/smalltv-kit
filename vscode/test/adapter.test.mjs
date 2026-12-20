// node --test test/  (after tsc). 「데이터 어댑터」: relay.py try/transform from the studio, the save checks, the deploy
// command (DRY_RUN only: nothing is copied anywhere), the page's path helpers.
import test from 'node:test';
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { execFile, spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { FAMILIES, PRESETS, adapterHtml, adapterProblem, deployArgs, pathOf, relayRun, starPath } from '../out/adapter.js';

const root = fileURLToPath(new URL('../../', import.meta.url));
const RAW = { prices: [[0, 100], [1, 150], [2, 125]], now: { v: 42.42 } };
const A = { name: 'test', url: 'http://127.0.0.1:1/', out: { l: 'Test', t: { path: '$.now.v', dec: 1 }, d: '$.prices[*][1]',
  c: { path: '$.prices[*][1]', expr: '(last-first)/first*100', dec: 0, suf: '%', sign: true } } };

test('transform: the relay\'s own reshaping, no network', () => {
  const r = relayRun(root, 'transform', { adapter: A, raw: RAW });
  assert.equal(r.body, 'l=TEST\nt=42.4\nc=+25%\nd=00ff80\n');
  assert.match(relayRun(root, 'transform', { adapter: { ...A, out: { t: { path: '$.now.v', expr: 'os.system(1)' } } }, raw: RAW }).error, /expr/);
});

test('try: a real request to a fake upstream; its 401 reason comes back', async () => {
  const srv = createServer((req, res) => {
    if (req.url === '/401') { res.writeHead(401); res.end('{"error":"invalid api key"}'); return; }
    res.setHeader('content-type', 'application/json'); res.end(JSON.stringify(RAW));
  });
  await new Promise((ok) => srv.listen(0, '127.0.0.1', ok));
  const base = `http://127.0.0.1:${srv.address().port}`;
  try {
    // relayRun is synchronous (spawnSync) and the fake server runs on this event loop: run it in a child node.
    const run = (url) => new Promise((ok, no) => execFile(process.execPath, ['-e',
      `import(${JSON.stringify(new URL('../out/adapter.js', import.meta.url).href)}).then(m => process.stdout.write(JSON.stringify(m.relayRun(${JSON.stringify(root)}, 'try', ${JSON.stringify({ ...A, url })}))))`],
      (e, out) => e ? no(e) : ok(JSON.parse(out))));
    const ok = await run(base + '/ok');
    assert.equal(ok.status, 'ok');
    assert.deepEqual(ok.raw, RAW);
    assert.equal(ok.body, 'l=TEST\nt=42.4\nc=+25%\nd=00ff80\n');
    const bad = await run(base + '/401');
    assert.equal(bad.status, 'http 401 {"error":"invalid api key"}');
  } finally { srv.close(); }
});

test('save refuses what the relay or the screen file would', () => {
  assert.equal(adapterProblem(A), null);
  assert.match(adapterProblem({ ...A, name: 'Bad Name' }), /이름/);
  assert.match(adapterProblem({ ...A, name: 'twelve-chars' }), /11자/);
  assert.match(adapterProblem({ ...A, url: 'ftp://x' }), /URL/);
  assert.match(adapterProblem({ ...A, every: 5 }), /30초/);
  assert.match(adapterProblem({ ...A, out: {} }), /칸/);
  assert.match(adapterProblem({ ...A, out: { z: 'x' } }), /모르는 칸 z/);
});

test('deploy: relay/deploy.sh to the host; dry run lists the copies, never secrets.env', () => {
  const args = deployArgs(root, 'relay-box');
  assert.deepEqual(args.slice(-1), ['relay-box']);
  assert.throws(() => deployArgs(root, 'relay-box; rm -rf ~'), /호스트/);
  const r = spawnSync(args[0], args.slice(1), { env: { ...process.env, DRY_RUN: '1' }, encoding: 'utf8' });
  assert.equal(r.status, 0, r.stderr);
  assert.match(r.stdout, /^ssh relay-box mkdir -p smalltv-relay\/adapters smalltv-relay\/providers$/m);
  assert.match(r.stdout, /scp -q .*relay\.py .*relay-box:smalltv-relay\/$/m);
  assert.match(r.stdout, /adapters\/btc\.json/);
  assert.match(r.stdout, /^ssh relay-box sh smalltv-relay\/install\.sh$/m);
  assert.doesNotMatch(r.stdout, /secrets\.env(?!\.example)/);
});

test('page: a click path, [*] for a series, and the page itself', () => {
  assert.equal(pathOf(['prices', 287, 1]), '$.prices[287][1]');
  assert.equal(pathOf(['rates', '2026-10-20', 'KRW']), '$.rates["2026-10-20"].KRW');
  assert.equal(starPath('$.prices[287][1]'), '$.prices[*][1]');
  const html = adapterHtml({ wasmUri: 'renderer.wasm', csp: "'self'", nonce: 'n0', adapter: { ...A, about: '</script><b>' }, file: 'relay/adapters/test.json', relayHost: 'relay-box' });
  for (const id of ['id="try"', 'id="tree"', 'id="out"', 'id="screen"', 'id="save"', 'id="deploy"']) assert.ok(html.includes(id), id);
  assert.ok(!html.includes('</script><b>'), 'data is escaped');
});

test('presets: each gives a mark of the four components and a d or m the relay takes', () => {
  const raw = { v: Array.from({ length: 100 }, (_, i) => 50 + Math.sin(i / 7) * 20) };
  for (const p of PRESETS) {
    assert.ok(Object.values(FAMILIES).flat().includes(p.k), p.name);
    const put = (v) => JSON.parse(JSON.stringify(v).replace(/"P"/g, '"$.v"'));
    const out = { k: p.k, l: 'X', t: { path: '$.v' }, ...(p.d ? { d: put(p.d) } : {}), ...(p.m ? { m: put(p.m) } : {}) };
    assert.equal(adapterProblem({ name: 'p', url: 'https://x.invalid/', out }), null, p.name);
    const r = relayRun(root, 'transform', { adapter: { out }, raw });
    assert.ok(r.body && !r.error, `${p.name}: ${r.error}`);
    assert.match(r.body, new RegExp(`^k=${p.k}$`, 'm'));
    if (p.d) assert.match(r.body, /^d=[0-9a-f]+$/m, p.name);
    if (p.k === 'candle') assert.equal(r.body.match(/^d=/gm).length, 4);
    if (p.k === 'heat') assert.match(r.body, /^g=12$/m);
  }
});
