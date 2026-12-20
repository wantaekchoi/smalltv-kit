// node test/webview_pages.mjs OUTDIR  (after tsc): writes the webview pages for a plain browser.
// preview.html + sim.html + storyboard.html + editor.html + editor-chuva.html + pixel.html (+ its js) + features.html + renderer.wasm (copied from studio/) and diag.html from test/diag-sample.json.
// Serve OUTDIR over http (fetch of the wasm), or write with FILE=1 and open the files directly.
import { copyFileSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { previewHtml, faceFiles, sampleFileScreen } from '../out/preview.js';
import { diagHtml } from '../out/debug.js';
import { simHtml, simStartUtc, simTz } from '../out/sim.js';
import { storyboardHtml, storyDayUtc } from '../out/storyboard.js';
import { screenEditorHtml } from '../out/editor.js';
import { pixelHtml } from '../out/pixel.js';
import { featuresData, featuresHtml } from '../out/features.js';
import { adapterHtml, relayRun } from '../out/adapter.js';
import { fileURLToPath } from 'node:url';

const out = process.argv[2] ?? (console.error('usage: node test/webview_pages.mjs OUTDIR'), process.exit(2));
const root = new URL('../../', import.meta.url);
mkdirSync(out, { recursive: true });
copyFileSync(new URL('studio/renderer.wasm', root), `${out}/renderer.wasm`);
// FILE=1: the wasm inlined as a data: URL so the pages open from file:// (no server; headless Chrome screenshots).
const wasm = process.env.FILE ? 'data:application/wasm;base64,' + readFileSync(new URL('studio/renderer.wasm', root)).toString('base64') : 'renderer.wasm';
const csp = process.env.FILE ? 'data:' : "'self'";
const css = readFileSync(new URL('studio/ui.css', root), 'utf8');
const faces = [...faceFiles.map(([name, f]) => ({ name, screen: readFileSync(new URL(f, root), 'utf8') })), { name: '파일 (예시)', screen: sampleFileScreen }];
writeFileSync(`${out}/preview.html`, previewHtml({ wasmUri: wasm, csp, nonce: 'n0', faces, time: '09:15', css }));
const d = JSON.parse(readFileSync(new URL('diag-sample.json', import.meta.url)));
writeFileSync(`${out}/diag.html`, diagHtml(d, '파일 diag-sample.json (기기 판정 아님)', '(gate.sh judge 출력 자리)', "'self'", css));
const rd = (f) => readFileSync(new URL(f, root), 'utf8');
writeFileSync(`${out}/sim.html`, simHtml({ wasmUri: wasm, csp, nonce: 'n0', screen: rd('docs/screens/clock.json'),
  forecast: rd('test/data/open-meteo-forecast.json'), near: rd('studio/sim_near.json'), startUtc: simStartUtc, tz: simTz, css }));
writeFileSync(`${out}/storyboard.html`, storyboardHtml({ wasmUri: wasm, csp, nonce: 'n0',
  faces: { weather: rd('docs/screens/chuva12.json'), clock: rd('docs/screens/clock.json'), jelly: rd('docs/screens/jelly.json'), file: sampleFileScreen },
  forecast: rd('test/data/open-meteo-forecast.json'), near: rd('studio/sim_near.json'), dayUtc: storyDayUtc, tz: simTz, css }));
writeFileSync(`${out}/editor.html`, screenEditorHtml({ wasmUri: wasm, csp, nonce: 'n0', schema: rd('docs/reference/screen.schema.json'), text: rd('docs/screens/clock.json'), name: 'clock.json', css }));
writeFileSync(`${out}/editor-chuva.html`, screenEditorHtml({ wasmUri: wasm, csp, nonce: 'n0', schema: rd('docs/reference/screen.schema.json'), text: rd('docs/screens/chuva12.json'), name: 'chuva12.json', css }));
writeFileSync(`${out}/editor-layout.html`, screenEditorHtml({ wasmUri: wasm, csp, nonce: 'n0', schema: rd('docs/reference/screen.schema.json'), text: rd('test/data/layout_bands.json'), name: 'layout_bands.json', css }));
// Pixel editor as the extension shows it (needs http: a module script), with a stand-in host so its buttons show.
for (const f of ['pixel.js', 'asset.js', 'ui.css']) copyFileSync(new URL(`studio/${f}`, root), `${out}/${f}`);
writeFileSync(`${out}/pixel.html`, pixelHtml(rd('studio/pixel.html'), { base: './', csp: "'self'", nonce: 'n0' })
  .replace('<script nonce="n0" type="module"', '<script nonce="n0">window.acquireVsCodeApi = () => ({ postMessage: (m) => { document.body.dataset.sent = m.type; } });</script>\n<script nonce="n0" type="module"'));
// Feature picker over this checkout's platformio.ini (geekmagic_ultra), as the extension opens it.
writeFileSync(`${out}/features.html`, featuresHtml({ csp: "'self'", nonce: 'n0', css, data: featuresData(fileURLToPath(root), rd('platformio.ini'), 'geekmagic_ultra') }));
// Data: the example data screen in the editor and the simulator (made-up answers), and the btc adapter page with a
// saved CoinGecko answer (test/data/coingecko-btc-sample.json) reshaped by relay.py as if 요청 해보기 had run.
writeFileSync(`${out}/editor-feeds.html`, screenEditorHtml({ wasmUri: wasm, csp, nonce: 'n0', schema: rd('docs/reference/screen.schema.json'), text: rd('docs/screens/feeds.json'), name: 'feeds.json', css }));
const marks = '{"v":1,"bg":"#101820","items":[{"t":"series","x":6,"y":4,"w":228,"h":96,"src":"btc-candle","mark":"candle"},{"t":"radial","x":6,"y":106,"w":70,"h":70,"src":"usdkrw","mark":"donut"},{"t":"radial","x":84,"y":106,"w":70,"h":70,"src":"pm25","mark":"ring"},{"t":"grid","x":162,"y":110,"w":72,"h":62,"src":"pm25"},{"t":"series","x":6,"y":182,"w":110,"h":54,"src":"usdkrw","mark":"step"},{"t":"text","x":124,"y":182,"w":110,"h":54,"src":"btc-candle","mark":"table"}]}';
writeFileSync(`${out}/editor-marks.html`, screenEditorHtml({ wasmUri: wasm, csp, nonce: 'n0', schema: rd('docs/reference/screen.schema.json'), text: marks, name: 'marks.json', css }));
writeFileSync(`${out}/sim-feeds.html`, simHtml({ wasmUri: wasm, csp, nonce: 'n0', screen: rd('docs/screens/feeds.json'),
  forecast: rd('test/data/open-meteo-forecast.json'), near: rd('studio/sim_near.json'), startUtc: simStartUtc, tz: simTz, css }));
{
  const a = JSON.parse(rd('relay/adapters/btc.json')), raw = JSON.parse(rd('test/data/coingecko-btc-sample.json'));
  const r = relayRun(fileURLToPath(root), 'transform', { adapter: a, raw });
  const tried = JSON.stringify({ type: 'tried', status: 'ok', raw, ...r }).replace(/</g, '\\u003c');
  writeFileSync(`${out}/adapter.html`, adapterHtml({ wasmUri: wasm, csp, nonce: 'n0', css, adapter: a, file: 'relay/adapters/btc.json', relayHost: 'relay-box' })
    .replace('</body>', `<script nonce="n0">setTimeout(() => window.postMessage(${tried}, '*'), 50);</script></body>`));
}
console.log(`webview_pages: ${out}/adapter.html ${out}/editor-feeds.html ${out}/sim-feeds.html`);
console.log(`webview_pages: ${out}/features.html`);
console.log(`webview_pages: ${out}/editor-chuva.html ${out}/pixel.html`);
console.log(`webview_pages: ${out}/preview.html ${out}/diag.html ${out}/sim.html ${out}/storyboard.html ${out}/editor.html`);
