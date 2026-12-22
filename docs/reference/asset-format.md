# Picture files (.stv)

English · [한국어](asset-format.ko.md)

The companion (`/companion.stv`) and the picture face component (`/picture.stv`) on LittleFS. The studio
(`studio/pixel.html`, encoder `studio/asset.js`) does all the work; the device only copies runs
(`lib/core/src/asset.cpp`, the same code in `studio/renderer.wasm`).

| offset | bytes | what |
|---|---|---|
| 0 | 4 | `STVA` |
| 4 | 1 | version, 1 |
| 5 | 1 | flags: bit 0 index 0 is transparent, bit 1 play once (hold the last frame) |
| 6 | 2 | w, 1..240 (companion: 1..36) |
| 8 | 2 | h, 1..240 (companion: 1..36) |
| 10 | 2 | n frames, 1..255 |
| 12 | 2 | ms per frame |
| 14 | 1 | nc colours, 1..64 |
| 15 | 1 | 0 |
| 16 | 2·nc | palette, RGB565 |
| 16+2·nc | 4·n·h | row table: file offset of frame f row y's runs at index f·h + y |
| … | | runs: `(count − 1, index)` byte pairs, w pixels per row |
| end − 4 | 4 | crc32 of everything before |

All little-endian. File at most 262,144 B.

- **Frame delta = shared rows.** The encoder stores each distinct row once; a row that did not change since an
  earlier frame (or repeats anywhere) is only a table entry. Pingpong is baked in as extra frames whose rows are all shared.
- **No frame buffer.** The renderer reads the palette (≤ 128 B on the stack) and, per sprite row that touches
  the tile band, one table entry and the runs in 64 B reads, writing straight into `g_tile`. Static RAM: two heads
  and two open `File`s.
- **Companion clock.** The companion moves on the 200 ms tick, so its frames change at most 5 times a second;
  frame k is shown from k·ms.
- **Checks.** Head ranges, size and crc at boot and on upload (`AssetCheck`); a run with an index past the palette
  or an offset past the file ends that row.

Upload: `curl -H 'X-SmallTV: 1' -F companion=@companion.stv http://DEVICE/api/asset` (or `picture=`);
`curl -X DELETE -H 'X-SmallTV: 1' 'http://DEVICE/api/asset?name=companion'` goes back to the built-in TV buddy.
Video: `tools/video_frames.sh in.mp4 out.png --from 1 --to 4 --speed 2 --fps 10` makes an APNG to import.
