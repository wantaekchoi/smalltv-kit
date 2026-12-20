// node --test test/  (after tsc). 「기능 고르기」: custom_features in platformio.ini, the rows, the sizes.
import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { adrSizes, envFeatures, featuresData, measuredFrom, setEnvFeatures } from '../out/features.js';

const root = fileURLToPath(new URL('../../', import.meta.url));
const ini = readFileSync(join(root, 'platformio.ini'), 'utf8');

test('uncheck one feature: the env gets its own custom_features line; check it again: the file it was', () => {
  const kit = envFeatures(ini, 'geekmagic_ultra');   // [kit] custom_features, whatever the kit lists now
  assert.equal(kit.own, false);
  assert.ok(kit.list.includes('jelly') && kit.list.length > 1);
  const rest = kit.list.filter(f => f !== 'jelly');
  const off = setEnvFeatures(ini, 'geekmagic_ultra', rest);
  assert.notEqual(off, ini);
  assert.match(off, new RegExp(`\\[env:geekmagic_ultra\\]\nextends = kit\ncustom_board = geekmagic_ultra\nboard_build\\.ldscript = [^\n]+\ncustom_features = ${rest.join(', ')}\n\n; Ultra first`));
  assert.deepEqual(envFeatures(off, 'geekmagic_ultra'), { list: rest, own: true });
  // the rehearsal env extends env:geekmagic_ultra, so it follows
  assert.deepEqual(envFeatures(off, 'geekmagic_ultra-rehearsal').list, rest);
  assert.deepEqual(envFeatures(off, 'example_generic').list, kit.list);
  assert.equal(setEnvFeatures(off, 'geekmagic_ultra', kit.list), ini);
  // the panel sends a re-checked feature last (rows: the env's list, then the rest of [kit]): still the file it was
  assert.equal(setEnvFeatures(off, 'geekmagic_ultra', [...rest, ...kit.list.filter((x) => !rest.includes(x))]), ini);
  // an env with its own line (native: ${kit.custom_features}) is rewritten in place
  assert.deepEqual(envFeatures(ini, 'native'), { list: kit.list, own: true });
  assert.match(setEnvFeatures(ini, 'native', ['weather', '../my-features/hello']), /\ncustom_features = weather, \.\.\/my-features\/hello\nlib_deps/);
});

test('entries that would split the list or reach a shell are refused', () => {
  for (const bad of ['a,b', 'x y', "it's", '$(id)', 'Weather', '../dir/Bad-Name']) assert.throws(() => setEnvFeatures(ini, 'geekmagic_ultra', [bad]), /기능 항목/);
});

test('rows: every features/ directory (a new one shows by itself), desc, needs, sizes from the ADR', () => {
  const d = mkdtempSync(join(tmpdir(), 'feat-'));
  try {
    for (const f of ['weather', 'jelly', 'zed']) mkdirSync(join(d, 'features', f), { recursive: true });
    writeFileSync(join(d, 'features', 'weather', 'feature.json'), '{"desc": "날씨", "face": "날씨"}');
    writeFileSync(join(d, 'features', 'zed', 'feature.json'), '{"needs": ["weather"]}');
    mkdirSync(join(d, 'boards', 'b1'), { recursive: true }); mkdirSync(join(d, 'boards', 'b2')); mkdirSync(join(d, 'scripts')); mkdirSync(join(d, 'docs', 'adr'), { recursive: true });
    writeFileSync(join(d, 'boards', 'b1', 'board.h'), 'static constexpr uint32_t kBinMax = 1000000;\n');
    writeFileSync(join(d, 'boards', 'b2', 'board.h'), 'static constexpr uint32_t kBinMax = 1;\nstatic constexpr uint32_t kFirstInstallMax = 0x7E000;\n');
    writeFileSync(join(d, 'scripts', 'gate.sh'), 'DATA_MAX="${DATA_MAX:-49152}"\n');
    writeFileSync(join(d, 'docs', 'adr', '0005-feature-modules.md'), readFileSync(join(root, 'docs', 'adr', '0005-feature-modules.md')));
    const x = '[kit]\ncustom_features = weather, jelly\n[env:b1]\nextends = kit\n';
    const D = featuresData(d, x, 'b1', ['../out/hello']);
    assert.deepEqual(D.features.map(f => [f.entry, f.checked, f.external]), [['weather', true, false], ['jelly', true, false], ['zed', false, false], ['../out/hello', false, true]]);
    assert.deepEqual(D.features[2].needs, ['weather']);
    assert.equal(D.features[0].desc, '날씨');
    assert.deepEqual(D.features[0].cost, { bin: 10096, ram: 644 });
    assert.equal(D.features[2].cost, undefined);
    assert.deepEqual(D.limits.map(l => [l.label, l.max]), [['펌웨어 bin (b1 한도)', 1000000], ['RAM data+rodata+bss', 49152]]);
    // the first-install cap holds only the <board>-first env; the board's update env goes by kBinMax alone
    assert.deepEqual(featuresData(d, x + '[env:b2]\nextends = kit\n', 'b2').limits.map(l => l.label), ['펌웨어 bin (b2 한도)', 'RAM data+rodata+bss']);
    assert.deepEqual(featuresData(d, x + '[env:b2-first]\nextends = kit\n', 'b2-first').limits.map(l => [l.label, l.max]),
      [['펌웨어 bin (b2 한도)', 1], ['RAM data+rodata+bss', 49152], ['b2 첫 설치 한도 (순정·옛 배치에서 처음)', 0x7E000]]);
  } finally { rmSync(d, { recursive: true, force: true }); }
});

test('the kit features all have a description', () => {
  const D = featuresData(root, ini, 'geekmagic_ultra');
  for (const f of D.features.filter(r => D.kit.includes(r.entry))) assert.ok(f.desc, `${f.name}: feature.json desc`);
});

test('ADR sizes and gate.sh pre output', () => {
  const a = adrSizes('| 7 `93f344a` flight (+ 검사·정리 `a320a07`) | 492688 | 47632 |\n| jelly | 473488 (−19200) | 47632 (0) | −18848 / +12 |\n');
  assert.deepEqual(a, { base: { bin: 492688, ram: 47632 }, cost: { jelly: { bin: 19200, ram: 0 } } });
  const m = measuredFrom('sizes: iram=1/2 data+rodata+bss=47000/49152 bin=480000/1000000\nfirst install: bin=480000/516096 (kFirstInstallMax)\n통과 / pre: PASS\n', ['weather'], '10:00');
  assert.deepEqual(m, { list: ['weather'], sizes: { bin: 480000, ram: 47000 }, first: 516096, pass: true, when: '10:00' });
  assert.equal(measuredFrom('error: compile', [], ''), undefined);
});
