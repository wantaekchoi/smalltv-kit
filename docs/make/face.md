# Make a face

English · [한국어](face.ko.md)

A face is one JSON screen file. It changes without rebuilding the firmware: make it in the studio, upload it, and the device draws it with the components built into its firmware.

Two things to know before you start. An animated background that redraws the whole screen costs load that comes from the SPI bus alone ([face budget](../reference/face-budget.ko.md)), and the screen file is at most 2,048 B ([budgets](../reference/budgets.ko.md)).

## In the VS Code studio

The extension picks the board, builds, uploads, diagnoses, previews and simulates, and has a layout editor, a pixel editor, a feature picker and a data adapter editor ([vscode/README.md](../../vscode/README.md)).

```sh
cd vscode && npm ci && npm run compile && npx -y @vscode/vsce@3.2.1 package   # -> smalltv-studio-0.0.1.vsix
code --install-extension smalltv-studio-0.0.1.vsix
```

## In the browser studio

Without VS Code, run `studio/serve.py <device address>` (Python 3 standard library; it builds `studio/renderer.wasm` when missing or older than its sources, which needs `zig`) and open `http://127.0.0.1:8240/` (`--port` to change). It listens on this computer only.

The page starts from [chuva12.json](../screens/chuva12.json) and previews with the device's own renderer: pick the data (rainy day, clear, Wi-Fi lost, time not synced, old forecast) and the time; add, delete and reorder items; drag an item on the preview or type its values; set the background. Every change runs the device's parser: a file the device would refuse shows its error name (`bounds`, `too_many`, `field`, ...), the preview keeps the last good file and the upload button stays off. "Upload to device" sends the file through the server as `PUT /api/screen` with `X-SmallTV: 1` and shows the device's answer. A device that is off or a wrong address answers `502 {"error":"device",...}` within 5 s; the edits stay in the page. The server forwards nothing else, and the device is addressed by its IP (the `Host` check). Reloading the page starts over from `chuva12.json`.

## The file

- Items and keys: [screen.schema.json](../reference/screen.schema.json). Examples: [docs/screens/](../screens/).
- Items listed later draw over earlier ones, so `{"t":"jelly"},{"t":"clock",...}` puts a clock on top of the jellyfish. A background item such as `jelly` has no position.
- Slot layout and inheritance: [ADR-0008](../adr/0008-layouts-and-inheritance.md).
- An item whose component is not in the build is left out and listed under `dropped` in the answer of `PUT /api/screen`.
- Charts take their data from relay adapters ([make a chart](adapters.ko.md)); the transit views take it from the area pack ([show what moves nearby](../use/transit.md)).

The file is written to `/screen.tmp` and renamed to `/screen.json`, so a power cut during the write leaves the old file or none.

## A face that needs new code

A new component or animated background is a feature: [make a feature](feature.md).
