// node --test test/  (after tsc). Pixel editor host side: the page wrapper, the upload (only against a fake HTTP
// server here, never a device) and the video script the extension runs.
import test from 'node:test';
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { execFileSync, spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { assetPart, bytesOf, pixelHtml, sendAsset, uploadPrompt, videoArgs } from '../out/pixel.js';

const root = new URL('../../', import.meta.url);

test('pixel page: CSP with the nonce, base at studio/, module script allowed', () => {
  const h = pixelHtml(readFileSync(new URL('studio/pixel.html', root), 'utf8'), { base: 'https://w/studio', csp: 'vscode-src', nonce: 'N' });
  assert.match(h, /<head>\n<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-N' vscode-src 'wasm-unsafe-eval'; connect-src vscode-src;/);
  assert.match(h, /<base href="https:\/\/w\/studio\/">/);
  assert.match(h, /<script nonce="N" type="module" src="pixel.js">/);
  assert.match(h, /id="upload" hidden/);
  assert.match(h, /id="video" hidden/);
});

test('part from the file name; confirm names device, file and size', () => {
  assert.equal(assetPart('/w/assets/companion.stv'), 'companion');
  assert.equal(assetPart('picture.stv'), 'picture');
  assert.equal(assetPart('/w/my.stv'), undefined);
  assert.equal(assetPart('/w/xcompanion.stv'), undefined);
  const p = uploadPrompt('smalltv-ab12.local', 'assets/picture.stv', 'picture', 12345);
  assert.match(p, /smalltv-ab12\.local/); assert.match(p, /assets\/picture\.stv/); assert.match(p, /12,345 B/); assert.match(p, /\/picture\.stv/);
  assert.doesNotMatch(uploadPrompt('h', 'f', 'companion', 1), /토마/);
});

test('bytes from a webview message in any of the shapes VS Code uses', () => {
  const b = new Uint8Array([1, 2, 255]);
  for (const x of [b, b.buffer, [1, 2, 255], { 0: 1, 1: 2, 2: 255 }]) assert.deepEqual([...bytesOf(x)], [1, 2, 255]);
  assert.equal(bytesOf(undefined), undefined);
});

test('upload: POST /api/asset, X-SmallTV, one multipart part named for the file, bytes as they are (fake server)', async () => {
  const got = [];
  const srv = createServer((req, res) => {
    const chunks = [];
    req.on('data', (c) => chunks.push(c));
    req.on('end', () => {
      got.push({ m: req.method, u: req.url, h: req.headers['x-smalltv'], t: req.headers['content-type'], b: Buffer.concat(chunks) });
      const refuse = got.length > 1;
      res.writeHead(refuse ? 400 : 200, { 'Content-Type': 'application/json' });
      res.end(refuse ? '{"error":"crc"}' : '{"saved":true}');
    });
  });
  await new Promise((r) => srv.listen(0, '127.0.0.1', r));
  const host = `127.0.0.1:${srv.address().port}`;
  try {
    const bytes = Uint8Array.from({ length: 300 }, (_, i) => i & 255);   // every byte value, CR LF and 0 included
    const r = await sendAsset(host, 'companion', bytes);
    assert.deepEqual(r, { ok: true, text: 'POST /api/asset companion 300 B -> 200 {"saved":true}' });
    const g = got[0];
    assert.deepEqual([g.m, g.u, g.h], ['POST', '/api/asset', '1']);
    const boundary = /^multipart\/form-data; boundary=(.+)$/.exec(g.t)[1];
    const parts = g.b.toString('latin1').split(`--${boundary}`).slice(1, -1);
    assert.equal(parts.length, 1);
    const [head, body] = parts[0].split('\r\n\r\n');
    assert.match(head, /Content-Disposition: form-data; name="companion"; filename="companion.stv"/);
    assert.deepEqual([...Buffer.from(body.slice(0, -2), 'latin1')], [...bytes]);
    const no = await sendAsset(host, 'picture', bytes);
    assert.equal(no.ok, false); assert.match(no.text, /-> 400 \{"error":"crc"\}/);
  } finally { srv.close(); }
});

test('video: tools/video_frames.sh with the args the extension passes makes an APNG', { skip: spawnSync('sh', ['-c', 'command -v ffmpeg']).status !== 0 && 'no ffmpeg' }, () => {
  const d = mkdtempSync(join(tmpdir(), 'stv-video-'));
  try {
    const mp4 = join(d, 'in.mp4'), png = join(d, 'in.png');
    execFileSync('ffmpeg', ['-hide_banner', '-loglevel', 'error', '-f', 'lavfi', '-i', 'testsrc=size=64x48:rate=20:duration=1', '-pix_fmt', 'yuv420p', mp4]);
    const out = execFileSync('sh', videoArgs(mp4, png, { fps: 5 }), { cwd: new URL('.', root).pathname, encoding: 'utf8' });
    assert.match(out, /video_frames: 5 frames/);
    const b = readFileSync(png);
    assert.equal(b.subarray(1, 4).toString(), 'PNG');
    assert.ok(b.includes(Buffer.from('acTL')), 'animated');
  } finally { rmSync(d, { recursive: true, force: true }); }
});
