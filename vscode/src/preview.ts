// Preview webview page (no vscode import): the device renderer (studio/renderer.wasm, lib/core) draws
// each face's screen file. vscode/test/webview_pages.mjs writes the same page for a plain browser.

export interface Face { name: string; screen: string }   // screen = screen file JSON text

// The four faces the wasm renders today. 파일 = the user's own screen; this one is the storyboard
// prototype's sample (research 07) unless the command passes the JSON open in the editor.
export const sampleFileScreen = '{"v":1,"bg":"#102030","items":[{"t":"rect","x":0,"y":0,"w":240,"h":40,"c":"#204060"},{"t":"clock","x":30,"y":60,"c":"#9CDCFE","size":76},{"t":"datetemp","y":150},{"t":"status","y":0}]}';
export const faceFiles: [string, string][] = [['날씨', 'docs/screens/chuva12.json'], ['시계', 'docs/screens/clock.json'], ['해파리', 'docs/screens/jelly.json']];

// Page-side JS shared by the webviews: RGB565 pixels from the wasm onto a 240x240 canvas.
export const paintJs = `function paint565(cx, px) {
  const img = cx.createImageData(240, 240), d = img.data;
  for (let i = 0; i < 240 * 240; i++) { const p = px[i]; d[i*4] = (p >> 11) << 3; d[i*4+1] = ((p >> 5) & 63) << 2; d[i*4+2] = (p & 31) << 3; d[i*4+3] = 255; }
  cx.putImageData(img, 0, 0);
}`;

export function previewHtml(o: { wasmUri: string; csp: string; nonce: string; faces: Face[]; time?: string; css?: string }): string {
  const data = JSON.stringify(o.faces).replace(/</g, '\\u003c');
  const time = /^\d\d:\d\d$/.test(o.time ?? '') ? o.time : '09:15';
  return `<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${o.nonce}' 'wasm-unsafe-eval'; connect-src ${o.csp}; style-src 'unsafe-inline';">
<title>SmallTV 미리보기</title><style>
${o.css ?? ''}
body { padding: var(--ui-s3) var(--ui-s4); }
#faces { display: flex; gap: var(--ui-s5) var(--ui-s4); flex-wrap: wrap; margin-bottom: var(--ui-s4); }
figure { margin: 0; } figcaption { margin-top: 6px; font-weight: 600; } figcaption.err { font-weight: normal; }
canvas { width: 240px; height: 240px; }
#status { margin-left: auto; }
</style></head><body>
<div id="faces"></div>
<div class="row">
  <label>시각 <input id="t" type="time" value="${time}"></label>
  <label>데이터 <select id="scenario"><option value="0">비 오는 날</option><option value="1">맑음</option><option value="2">와이파이 끊김</option><option value="3">시각 못 맞춤</option><option value="4">오래된 예보</option></select></label>
  <span id="status" class="note" role="status"></span>
</div>
<script nonce="${o.nonce}">
${paintJs}
const faces = ${data};
const status = document.getElementById('status');
const cvs = faces.map((f) => {
  const fig = document.createElement('figure'), c = document.createElement('canvas'), cap = document.createElement('figcaption');
  c.width = c.height = 240; c.className = 'device'; c.setAttribute('aria-label', f.name + ' 화면'); cap.textContent = f.name; fig.append(c, cap); document.getElementById('faces').append(fig);
  return { c, cap, f };
});
(async () => {
  let w;
  try { w = (await WebAssembly.instantiate(await (await fetch(${JSON.stringify(o.wasmUri)})).arrayBuffer(), {})).instance.exports; }
  catch (e) { status.className = 'err'; status.textContent = 'renderer.wasm 을 못 읽음: ' + e; return; }
  status.textContent = '기기 렌더러 wasm(lib/core) 출력';
  const enc = new TextEncoder();
  function paint() {
    const [hh, mm] = document.getElementById('t').value.split(':').map(Number);
    for (const { c, cap, f } of cvs) {
      const b = enc.encode(f.screen);
      if (b.length > 2048) { cap.textContent = f.name + ' — 2,048 B 넘음'; cap.className = 'err'; continue; }
      new Uint8Array(w.memory.buffer, w.in_buf(), b.length).set(b);
      const e = w.parse(b.length);
      if (e !== 0) {   // the renderer keeps the last good screen; say why this one was refused
        const n = new Uint8Array(w.memory.buffer, w.err_name(e), 16);
        cap.textContent = f.name + ' — 파싱 거절: ' + new TextDecoder().decode(n.subarray(0, n.indexOf(0) < 0 ? 16 : n.indexOf(0)));
        cap.className = 'err'; c.getContext('2d').clearRect(0, 0, 240, 240); continue;
      }
      cap.textContent = f.name; cap.className = '';
      w.set_frame(+document.getElementById('scenario').value, hh || 0, mm || 0);
      paint565(c.getContext('2d'), new Uint16Array(w.memory.buffer, w.render(), 240 * 240));
    }
    document.body.dataset.painted = '1';
  }
  document.getElementById('t').oninput = paint;
  document.getElementById('scenario').onchange = paint;
  paint();
})();
</script></body></html>`;
}
