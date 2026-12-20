// node --test test/  (after tsc). Gate output below is scripts/gate.sh pre on geekmagic_ultra, as printed.
import test from 'node:test';
import assert from 'node:assert/strict';
import { parseGate, listEnvs, buildCommand, uploadCommand, uploadConfirm } from '../out/gate.js';

const head = 'ok: recovery path hashes match boot.lock\nok: recovery path hashes match boards/geekmagic_ultra/boot.lock\n';
const tail = 'symbols: _FS_end=405f8000\nledger: sector 0x3FA000, FS 0x200000-0x3F8000\nsettings: sector 0x3F8000\nsettings: sector 0x3F9000\n';

test('gate within budget', () => {
  const g = parseGate(head + 'sizes: iram=28707/32768 data+rodata+bss=47652/49152 bin=485216/1000000\n' + tail + '통과 / pre: PASS\n');
  assert.equal(g.sizesLine, 'sizes: iram=28707/32768 data+rodata+bss=47652/49152 bin=485216/1000000');
  assert.deepEqual(g.sizes, { iram: 28707, iramMax: 32768, data: 47652, dataMax: 49152, bin: 485216, binMax: 1000000 });
  assert.equal(g.overBudget, false);
  assert.deepEqual(g.fails, []);
  assert.equal(g.pass, true);
});

test('gate over budget (IRAM_MAX=1000)', () => {
  const g = parseGate(head + 'sizes: iram=28707/1000 data+rodata+bss=47652/49152 bin=485216/1000000\nFAIL: IRAM text over budget\n' + tail + 'pre: FAIL\n');
  assert.equal(g.overBudget, true);
  assert.deepEqual(g.fails, ['FAIL: IRAM text over budget']);
  assert.equal(g.pass, false);
});

test('command lines', () => {
  assert.equal(buildCommand('juzipi_sdpro'), 'pio run -e juzipi_sdpro && ENV_NAME=juzipi_sdpro scripts/gate.sh pre');
  assert.equal(uploadCommand('geekmagic_ultra', '192.0.2.1'), 'ENV_NAME=geekmagic_ultra scripts/lan-update.sh 192.0.2.1');
  assert.throws(() => uploadCommand('geekmagic_ultra', '1.2.3.4; rm -rf ~'));
  assert.throws(() => buildCommand('x $(id)'));
  // A personal project with the kit in kit/: the kit's scripts gate and send the project's build.
  assert.equal(buildCommand('geekmagic_ultra', 'kit'), 'pio run -e geekmagic_ultra && ENV_NAME=geekmagic_ultra BUILD_DIR="$PWD/.pio/build/geekmagic_ultra" kit/scripts/gate.sh pre');
  assert.equal(uploadCommand('geekmagic_ultra', '192.0.2.1', 'kit'), 'SMALLTV_PROJECT="$PWD" ENV_NAME=geekmagic_ultra kit/scripts/lan-update.sh 192.0.2.1');
  assert.throws(() => buildCommand('geekmagic_ultra', 'kit; id'));
  assert.match(uploadConfirm('192.0.2.1', 'juzipi_sdpro-first', 512000), /192\.0\.2\.1 .*juzipi_sdpro-first .*보드 juzipi_sdpro, 이미지 마지막 빌드 512,000 B/);
  assert.match(uploadConfirm('192.0.2.1', 'geekmagic_ultra'), /아직 빌드 안 됨/);
});

test('envs come from platformio.ini, only those with a boards/ directory', () => {
  const ini = '[kit]\n[env:geekmagic_ultra]\n[env:geekmagic_ultra-rehearsal]\n[env:juzipi_sdpro]\n[env:native]\n';
  assert.deepEqual(listEnvs(ini, ['geekmagic_ultra', 'juzipi_sdpro']), ['geekmagic_ultra', 'geekmagic_ultra-rehearsal', 'juzipi_sdpro']);
});

test('lan-update.sh exit codes', async () => {
  const { uploadOutcome } = await import('../out/gate.js');
  assert.deepEqual([0, 1, 2, 3, undefined].map(uploadOutcome), ['installed', 'failed', 'refused', 'noAnswer', 'failed']);
});
