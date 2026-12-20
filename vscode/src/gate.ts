// Pure parts of the extension (no vscode import), so node:test can load them from out/.

export interface Sizes { iram: number; iramMax: number; data: number; dataMax: number; bin: number; binMax: number }
export interface GateResult { sizesLine?: string; sizes?: Sizes; overBudget: boolean; fails: string[]; pass: boolean }

// Output of `scripts/gate.sh pre`: "sizes: iram=A/B data+rodata+bss=C/D bin=E/F", "FAIL: ..." lines,
// and "pre: PASS" or "pre: FAIL" (pio stderr may arrive after it).
export function parseGate(out: string): GateResult {
  const lines = out.split(/\r?\n/);
  const sizesLine = lines.find(l => l.startsWith('sizes:'));
  const m = sizesLine?.match(/iram=(\d+)\/(\d+) data\+rodata\+bss=(\d+)\/(\d+) bin=(\d+)\/(\d+)/);
  const sizes = m ? { iram: +m[1], iramMax: +m[2], data: +m[3], dataMax: +m[4], bin: +m[5], binMax: +m[6] } : undefined;
  const overBudget = !!sizes && (sizes.iram > sizes.iramMax || sizes.data > sizes.dataMax || sizes.bin > sizes.binMax);
  return { sizesLine, sizes, overBudget, fails: lines.filter(l => l.startsWith('FAIL')), pass: lines.some(l => /pre: PASS$/.test(l)) };
}

// Envs that have a board directory (board = env name up to the first "-", the ENV_NAME rule of
// gate.sh and lan-update.sh). Leaves out env:native.
export function listEnvs(ini: string, boards: string[]): string[] {
  return [...ini.matchAll(/^\[env:([^\]]+)\]/gm)].map(m => m[1]).filter(e => boards.includes(e.split('-')[0]));
}

// Both go to a shell: allow only what env names and host addresses need.
export const validEnv = (s: string) => /^[A-Za-z0-9_-]+$/.test(s);
export const validHost = (s: string) => /^[A-Za-z0-9.-]+(:\d{1,5})?$/.test(s);

// kit: the kit's directory relative to the project, '' when the project is the kit (a personal project keeps it in a
// subdirectory, docs/make/personal.md): its scripts then gate and send the project's build.
const validKit = (s: string) => /^[A-Za-z0-9_./-]*$/.test(s);

export function buildCommand(env: string, kit = ''): string {
  if (!validEnv(env) || !validKit(kit)) throw new Error(`bad env ${env}`);
  if (kit) return `pio run -e ${env} && ENV_NAME=${env} BUILD_DIR="$PWD/.pio/build/${env}" ${kit}/scripts/gate.sh pre`;
  return `pio run -e ${env} && ENV_NAME=${env} scripts/gate.sh pre`;
}

export function uploadCommand(env: string, host: string, kit = ''): string {
  if (!validEnv(env) || !validKit(kit)) throw new Error(`bad env ${env}`);
  if (!validHost(host)) throw new Error(`bad host ${host}`);
  if (kit) return `SMALLTV_PROJECT="$PWD" ENV_NAME=${env} ${kit}/scripts/lan-update.sh ${host}`;
  return `ENV_NAME=${env} scripts/lan-update.sh ${host}`;
}

// The modal before an upload: device, board (env) and image. bytes = the last build's firmware.bin, if there is one
// (lan-update.sh builds again from this commit, and stops before sending when the image is over the device's cap).
export function uploadConfirm(host: string, env: string, bytes?: number): string {
  const img = bytes === undefined ? '아직 빌드 안 됨(올리기 전에 빌드해요)' : `마지막 빌드 ${bytes.toLocaleString('en-US')} B(지금 커밋으로 다시 빌드해요)`;
  return `SmallTV: 기기 ${host} 에 ${env} 펌웨어를 올려요. 보드 ${env.split('-')[0]}, 이미지 ${img}. 올리는 동안과 그 뒤 90초는 전원을 빼지 마세요.`;
}

// scripts/lan-update.sh exit codes: 0 installed, 2 refused (4xx, old firmware still running),
// 3 no /api/diag answer within 90 s (may still be copying), 1 anything else.
export type UploadOutcome = 'installed' | 'refused' | 'noAnswer' | 'failed';
export function uploadOutcome(code: number | undefined): UploadOutcome {
  return code === 0 ? 'installed' : code === 2 ? 'refused' : code === 3 ? 'noAnswer' : 'failed';
}
