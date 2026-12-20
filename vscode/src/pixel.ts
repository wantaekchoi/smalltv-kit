// Pixel editor in a webview (no vscode import): studio/pixel.html as it is, with a CSP and a <base> at studio/ so
// pixel.js, asset.js, ui.css and renderer.wasm load from there. pixel.js talks to the host when acquireVsCodeApi exists:
// save -> a workspace .stv, upload -> POST /api/asset after a confirm, video -> tools/video_frames.sh.

export function pixelHtml(page: string, o: { base: string; csp: string; nonce: string }): string {
  const meta = `<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${o.nonce}' ${o.csp} 'wasm-unsafe-eval'; connect-src ${o.csp}; img-src ${o.csp} blob: data:; style-src ${o.csp} 'unsafe-inline';">
<base href="${o.base.replace(/\/?$/, '/')}">`;
  return page.replace('<head>', `<head>\n${meta}`).replace('<script type="module"', `<script nonce="${o.nonce}" type="module"`);
}

// The part name is the file the device keeps (/companion.stv or /picture.stv, docs/reference/api.yaml postAsset).
export type AssetPart = 'companion' | 'picture';
export const assetPart = (file: string): AssetPart | undefined => (/(^|[\\/])(companion|picture)\.stv$/.exec(file)?.[2] as AssetPart | undefined);

export function uploadPrompt(host: string, file: string, part: AssetPart, n: number): string {
  return `SmallTV: 기기 ${host} 에 ${file} (${n.toLocaleString('en-US')} B) 를 /${part}.stv 로 올려요. 지금 보이는 ${part === 'companion' ? '컴패니언 그림' : '그림'}이 바뀌어요.`;
}

// POST /api/asset, one multipart part named `part` with a filename (ESP8266WebServer only streams parts that have one).
export async function sendAsset(host: string, part: AssetPart, bytes: Uint8Array, timeoutMs = 30000): Promise<{ ok: boolean; text: string }> {
  const fd = new FormData();
  fd.append(part, new Blob([bytes]), `${part}.stv`);
  const res = await fetch(`http://${host}/api/asset`, { method: 'POST', headers: { 'X-SmallTV': '1' }, body: fd, signal: AbortSignal.timeout(timeoutMs) });
  return { ok: res.ok, text: `POST /api/asset ${part} ${bytes.length} B -> ${res.status} ${(await res.text()).slice(0, 200)}` };
}

// tools/video_frames.sh arguments (the script's own options; it checks for ffmpeg).
export function videoArgs(input: string, output: string, o: { fps?: number; width?: number } = {}): string[] {
  return ['tools/video_frames.sh', input, output, '--fps', String(o.fps ?? 10), '--width', String(o.width ?? 240)];
}

// Bytes from a webview message: VS Code passes a Uint8Array through, an older one JSON-copies it to {0: .., 1: ..}.
export function bytesOf(x: unknown): Uint8Array | undefined {
  if (x instanceof Uint8Array) return x;
  if (x instanceof ArrayBuffer) return new Uint8Array(x);
  if (Array.isArray(x)) return Uint8Array.from(x);
  if (x && typeof x === 'object') return Uint8Array.from(Object.values(x as Record<string, number>));
  return undefined;
}
