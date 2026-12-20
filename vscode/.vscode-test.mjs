// npm run test:integration: a real VS Code (pinned) on the kit folder, the extension under test, mocha in the
// extension host (test/integration). No device, no network: diag/upload talk to a local fake server, tasks are swapped.
import { defineConfig } from '@vscode/test-cli';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

export default defineConfig({
  files: 'test/integration/*.test.js',
  version: '1.95.3',
  workspaceFolder: '..',
  launchArgs: ['--disable-extensions', '--disable-workspace-trust'],
  // gate.sh judge appends to GATE_LOG (default .gate/diag.tsv): keep the fake device out of the real log.
  env: { GATE_LOG: join(mkdtempSync(join(tmpdir(), 'smalltv-it-')), 'diag.tsv') },
  mocha: { ui: 'bdd', timeout: 60000 },
});
