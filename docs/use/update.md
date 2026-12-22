# Update the firmware over the LAN

English · [한국어](update.ko.md)

A new build goes on over the home Wi-Fi in normal mode: no power cycles, no recovery access point. To go back to an older build or reinstall the same build on an ESP8266 board, use [recovery](recovery.md). The SDC2 has no recovery mode: never power-cycle it for this.

## What the device requires

`POST /update` needs `X-SmallTV: 1` and an `X-Manifest` header (the build's seq, size and SHA-256) ([ADR-0010](../adr/0010-one-model-clean-architecture.md)). It and every other write (`POST /api/settings`, `PUT /api/screen`, `POST` and `DELETE /api/asset`, `POST /api/area-pack`, `POST /api/measure`) also need the `Host` header to be the device's IP or its mDNS name `smalltv-xxxx.local` (bare or with `:80`), else 403 `{"error":"host"}`: address the device by one of those two, as `curl http://<ip>/...` does.

**What that is, and is not.** Updates on the home LAN are not authenticated. The device checks integrity only: the SHA-256 in the manifest against the bytes received, which catches a truncated or corrupted upload, not an attacker. Anyone on the same network can flash the device, as with the stock firmware, and the transport is plain HTTP. The image they send need not contain recovery, so three power cycles may not bring the device back; then only serial does. The device stores the home Wi-Fi password, which a flashed image can read and send out. The `Host` check stops a browser page that reached the device through DNS rebinding, not a program on the local network. Keep the device on a trusted network; put guests and other people's devices on a separate Wi-Fi.

The device checks the manifest before it writes anything, takes only a seq larger than its own (`fw_seq` in `/api/diag`), and commits the image only when the bytes received match the manifest's size and hash. Any refusal answers 400, 403 or 500 with `{"error":"<name>"}` and the device keeps running the firmware it had, without a restart; `/api/diag` `upd_last` shows the last result. A connection lost mid-upload, or a power cut during it, commits nothing: the next boot is the old firmware with its settings.

Not covered on the ESP8266 boards: a power cut in the few seconds after the 200, while the bootloader copies the new image over the old one. That can leave a half-copied image that only serial can fix; leave the power alone until `/api/diag` answers again.

The SDC2 copies nothing: the image goes to the app slot not running, and after the restart it must keep Wi-Fi, the clock and its web server up for 3 minutes. A hang or a power cut before that boots the image it replaced. So leave the power on until `GET /api/stock` says `"guard":"kept"` ([ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)). It has no recovery mode, so an older build goes on only as a new commit.

## With `scripts/lan-update.sh`

Commit first: the seq is the commit time, and a dirty tree is refused. A rebuild of the same commit has the same seq and is refused as `seq`, also when only `secrets.env` or `location.env` changed (they are not committed): make a new commit, `git commit --allow-empty -m 'rebuild'`. Then:

```sh
ENV_NAME=geekmagic_ultra scripts/lan-update.sh <device address>
```

`ENV_NAME` is required (`geekmagic_ultra`, `juzipi_sdpro` for the SD Pro, `juzipi_sdc2` for the SDC2). The script:

1. builds `$ENV_NAME`, runs `gate.sh pre`, and checks the image against what the running firmware takes (`/api/diag` `bin_max`; a firmware without it is taken to be on the board's first-install cap `kFirstInstallMax` when the board has one, else `kBinMax`). It stops before sending when the image is over, naming the `<board>-first` env;
2. makes the manifest with `tools/make_manifest.py` (not printed);
3. compares `/api/diag` `"board"` with the env's board and stops when they differ, or when `"board"` is missing. `--other-board` sends anyway, for a device you know is that board;
4. uploads with `X-Board` = the env's board (`ENV_NAME` up to the first `-`).

On a refusal (4xx) it prints the answer and `fw_seq`, `up` and `upd_last` from `/api/diag` (same `fw_seq`, `up` still counting = no restart) and exits 2. On anything else once the whole image was sent (a 200, a 5xx, or no answer: the device can restart before its 200 reaches the computer) it prints "DO NOT UNPLUG" and polls `/api/diag` for up to 90 s: exit 0 when `fw_seq` is the new seq; "not installed" when the device answers with the old `fw_seq`; when it never answers, it says so and exits 3: leave the power on for a few more minutes and check `/api/diag` before touching the power. Every other stop (usage, board check, dirty tree, build, gate, a cut-short upload, not installed) exits 1.

## From a browser

Open `http://<device address>/update` (the settings page links to it). Make the files on the computer first, from a clean commit: `pio run -e <env>`, then `tools/make_manifest.py .pio/build/<env>/firmware.bin`. It prints the manifest and writes `.pio/build/<env>/firmware.manifest` (the manifest on line 1, the board on line 2). On the page pick `firmware.bin` and `firmware.manifest`.

The page shows the device's board (`/api/diag` `"board"`) and the file's, and sends nothing when they differ or when the file has no board line. Otherwise it sends the files with `X-SmallTV: 1`, `X-Manifest` and `X-Board`, so the device checks Host, header, manifest, seq, size and hash exactly as for the script. The page shows `fw_seq` before, the device's answer (`{"ok":true,...}`, or a refusal such as `{"error":"seq"}` 403 or `{"error":"hash"}` 400), and after a 200 or no answer polls `/api/diag` every 3 s for up to 90 s like the script. It warns not to cut the power while uploading, and how to recover if it fails. It does not run `gate.sh pre`: run it yourself before uploading.

## Check that the device refuses what it must

After `export ENV_NAME=<env> HOST=<device IP>`. Each check is followed by `/api/diag` showing the same `fw_seq` and `up` still counting.

1. Without the header: `curl -s -w ' %{http_code}\n' -F firmware=@.pio/build/$ENV_NAME/firmware.bin http://$HOST/update` returns `{"error":"header"} 403`.
2. Without a board: the same with `-H 'X-SmallTV: 1'` returns `{"error":"board"} 400`; so does `-H 'X-Board: other'`.
3. Without a manifest: the same with `-H 'X-SmallTV: 1' -H "X-Board: ${ENV_NAME%%-*}"` returns `{"error":"base64"} 400`.
4. A cut-short or altered image: the manifest's size or SHA-256 does not match the bytes, so the device returns `{"error":"length"}` or `{"error":"hash"}` and writes nothing. `make lanuptest` proves this rule on the host.
5. A wrong manifest: `-H 'X-SmallTV: 1' -H "X-Board: ${ENV_NAME%%-*}" -H 'X-Manifest: QUJDRA=='` returns `{"error":"length"} 400`.
6. The running build again: `scripts/lan-update.sh $HOST` right after it installed returns `{"error":"seq"} 403`.
7. A changed image: on a commit newer than the device, `scripts/lan-update.sh --tamper $HOST` uploads a copy with one byte flipped under the real image's manifest; the device returns `{"error":"hash"} 400` and the script exits 0.
8. Power cut during the upload (on an SDC2 only once `GET /api/stock` says `"guard":"kept"`, and leave the power on for 3 minutes after it is back): `scripts/lan-update.sh --limit-rate 20k $HOST` takes about 20 s; pull the power in the middle and plug it back. `/api/diag` shows the old `fw_seq` and `reset` `Power On`, settings and screen as before. The same command at full speed then installs.
9. Wrong host: `curl -s -w ' %{http_code}\n' -H 'X-SmallTV: 1' -H 'Host: rebind.example' -d tz=KST-9 http://$HOST/api/settings` returns `{"error":"host"} 403`; the same without `-H 'Host: ...'` returns 200.
