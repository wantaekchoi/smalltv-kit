// node --test test/  (after tsc)
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { nativeTestCommand, debugConfig, diagHtml } from '../out/debug.js';

test('native test build and launch config', () => {
  assert.equal(nativeTestCommand('test_face_rotate'), 'PLATFORMIO_BUILD_FLAGS="-O0 -g" pio test -e native -f test_face_rotate --without-testing');
  assert.throws(() => nativeTestCommand('test_x; id'));
  const c = debugConfig('/r', 'test_face_rotate');
  assert.equal(c.type, 'cppdbg'); assert.equal(c.MIMode, 'lldb'); assert.equal(c.program, '/r/.pio/build/native/program');
});

test('diag table: every field a row, escaped, dummy flagged', () => {
  const d = JSON.parse(readFileSync(new URL('diag-sample.json', import.meta.url)));
  const h = diagHtml(d, 'sample', 'recorded: x\n<b>', 'vscode-resource:');
  assert.equal((h.match(/<tr/g) || []).length, Object.keys(d).length);
  assert.match(h, /<th>drops<\/th><td>\[\[1200,8\]\]<\/td>/);
  assert.match(h, /&#60;b&#62;/);
  assert.doesNotMatch(h, /class="bad"/);
  assert.match(diagHtml({ ...d, dummy: 1, ip: '<x>' }, 's', '', 'c'), /<tr class="bad"><th>dummy<\/th>/);
});

test('preview page: CSP lets the wasm run, screens embedded safely', async () => {
  const { previewHtml } = await import('../out/preview.js');
  const h = previewHtml({ wasmUri: 'u/renderer.wasm', csp: 'vscode-src', nonce: 'N', faces: [{ name: 'x', screen: '{"a":"</script>"}' }] });
  assert.match(h, /script-src 'nonce-N' 'wasm-unsafe-eval'; connect-src vscode-src;/);
  assert.doesNotMatch(h, /<\/script>"/);
  assert.match(h, /value="09:15"/);
});

test('simulator page: CSP lets the wasm run, data embedded safely', async () => {
  const { simHtml, simStartUtc } = await import('../out/sim.js');
  const h = simHtml({ wasmUri: 'u/renderer.wasm', csp: 'vscode-src', nonce: 'N', screen: '{"a":"</script>"}', forecast: '{}', near: '{}', startUtc: simStartUtc, tz: 32400 });
  assert.match(h, /script-src 'nonce-N' 'wasm-unsafe-eval'; connect-src vscode-src;/);
  assert.doesNotMatch(h, /<\/script>"/);
  assert.match(h, /"utc0":1794798000,"tz":32400/);
});
