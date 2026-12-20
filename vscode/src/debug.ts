// Pure parts of the debug commands (no vscode import), so node:test can load them from out/.
import * as path from 'path';

// One env:native Unity test (a test/test_* directory), built with debug info and not run.
// -O0 -g goes in through PLATFORMIO_BUILD_FLAGS: platformio.ini stays as it is, and the next plain
// `pio test -e native` rebuilds without it.
export const validTest = (s: string) => /^test_[A-Za-z0-9_]+$/.test(s);
export function nativeTestCommand(test: string): string {
  if (!validTest(test)) throw new Error(`bad test ${test}`);
  return `PLATFORMIO_BUILD_FLAGS="-O0 -g" pio test -e native -f ${test} --without-testing`;
}

// cppdbg is ms-vscode.cpptools (PlatformIO IDE installs it), with its bundled lldb-mi: no CodeLLDB needed.
// pio leaves the test binary at .pio/build/native/program; the debug info stays in the .o files next to it.
export function debugConfig(root: string, test: string) {
  return {
    type: 'cppdbg', request: 'launch', name: `SmallTV: ${test} (native)`, MIMode: 'lldb',
    program: path.join(root, '.pio', 'build', 'native', 'program'), cwd: root, args: [], stopAtEntry: false,
  };
}

const esc = (s: string) => s.replace(/[&<>"']/g, c => `&#${c.charCodeAt(0)};`);
const cell = (v: unknown) => typeof v === 'object' && v !== null ? JSON.stringify(v) : String(v);

// /api/diag as a two-column table, in the device's key order; the gate.sh judge output under it.
// dummy != 0 (public recovery password) and EXC_SAVED stand out.
export function diagHtml(d: Record<string, unknown>, source: string, judge: string, csp: string, css = ''): string {
  const bad = (k: string, v: unknown) => (k === 'dummy' && v !== 0) || (k === 'flags' && Array.isArray(v) && v.includes('EXC_SAVED')) || k === 'exc';
  const rows = Object.entries(d).map(([k, v]) => `<tr${bad(k, v) ? ' class="bad"' : ''}><th>${esc(k)}</th><td>${esc(cell(v))}</td></tr>`).join('\n');
  return `<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src ${csp} 'unsafe-inline';">
<title>SmallTV 진단</title><style>
${css}
body { padding: var(--ui-s3) var(--ui-s4); }
table { width: auto; min-width: 50%; } th, td { font-family: var(--ui-mono); font-size: 12px; padding-right: var(--ui-s4); } td { word-break: break-all; }
.bad td, .bad th { color: var(--ui-err); } .bad th::before { content: "! "; font-weight: 600; }
pre { white-space: pre-wrap; margin: 0; } .src { margin: 0 0 var(--ui-s3); }
</style></head><body>
<h1 class="title">진단</h1>
<p class="src note">/api/diag — ${esc(source)}, ${Object.keys(d).length}개 필드</p>
<table>${rows}</table>
<h2>gate.sh judge</h2><pre>${esc(judge)}</pre>
</body></html>`;
}
