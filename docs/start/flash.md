# Flash it for the first time

English · [한국어](flash.ko.md)

The device has no usable serial port. Once a bad image is on it, only the recovery mode inside the firmware gets you back ([recovery](../use/recovery.md)). This page is for the Ultra and the SD Pro. The SDC2 has no recovery mode and other rules; do not install on it ([README](../../README.md#devices)). Read [hardware](../reference/hardware.md) first. Flashing from stock firmware and returning to stock have been tried only on the author's own devices.

## 1. Keep a way back to stock

The device's own image cannot be read out without serial. Write down the stock version the stock web page shows (for example `9.0.50`) and download the same version from the vendor:

- GeekMagic SmallTV-Ultra: the vendor repository [GeekMagicClock/smalltv-ultra](https://github.com/GeekMagicClock/smalltv-ultra) has one folder per version, `Ultra-V9.0.24` … `Ultra-V9.0.50`. Take the raw `FW-Smalltv-Ultra-V<version>.bin` from it, as a file in the folder or from the zip there, and check it with `md5 -r FW-Smalltv-Ultra-V<version>.bin` (Linux: `md5sum`):

  | Version | Image | Published md5 |
  |---|---|---|
  | 9.0.24, 9.0.26 | `.bin` | `md5.txt` in the folder |
  | 9.0.31 | `.bin`, and a zip of it | `md5.txt` in the folder |
  | 9.0.40 | zip with the `.bin` only | none; the vendor file's md5 is `2cb55f1baec41e6bc4b043bb8d6f1103` (510,496 B) |
  | 9.0.46, 9.0.50 | zip | `md5sum.txt` in the zip |

  The md5 must match. Keep the `.bin`.
- JUZIPi-tech SD Pro: no vendor repository publishes its images. The seller's download drive had `SDPro_V1.0.6`, older than the `SD V1.1.7` the devices show, and no image of `SD V1.1.7` is published. Without an image of your version, returning to your exact stock firmware is not possible.

This repository does not ship vendor images.

## 2. Build the first-install image

After [building](build.md), run `pio run -e geekmagic_ultra-first` (or `juzipi_sdpro-first`). It carries the clock and weather only, because the stock updaters cap the image size. The stock firmware keeps its file system at 0x100000 and stages our image below it, so the first-install image must be at most `kFirstInstallMax` in `boards/<board>/board.h`; `ENV_NAME=<board>-first scripts/gate.sh pre` fails over that cap. Once our firmware runs, the device is on our layout (file system at 0x200000) and takes the full image.

- GeekMagic SmallTV-Ultra: the stock updater takes at most `((0x100000 − stock image size rounded up to 4 KiB) − 0x1000)` rounded down to 4 KiB: 540,672 B (9.0.24, 9.0.26, 9.0.46), 536,576 B (9.0.50) and 532,480 B (9.0.31, 9.0.40). `kFirstInstallMax` is the smallest, 532,480 B, so the first-install image goes on from any of them.
- JUZIPi-tech SD Pro: the stock page is `POST /update_ota` (field `update`), and the file name must start with `SDP` (for example `SDP_smalltv.bin`). `kFirstInstallMax` is 0x7E000 = 516,096 B. The first write to the file system formats it; the seller's files are not kept ([ADR-0006](../adr/0006-sdpro-flash-layout.md)).

## 3. Put the image on

1. Put the device on your home Wi-Fi with the stock firmware. On a new or reset Ultra the stock firmware opens the access point `GIFTV`: join it, open `http://192.168.4.1` and pick your home network (2.4 GHz only; the ESP8266 has no 5 GHz). The SD Pro's stock firmware has its own setup access point; follow its screen or manual.
2. Find the device's address: the stock screen shows it once it has joined; otherwise look in your router's DHCP client list, or from a computer on the same network run `arp -a` or `nmap -sn <your network>/24` and pick the new entry.
3. Open the stock firmware's update page at `http://<device address>/update` (the SD Pro's is above) and upload `.pio/build/<board>-first/firmware.bin` in the Firmware field. The device reboots into the new firmware. Leave the power on until the new firmware's screen appears: a power cut while the image is being copied leaves a device only serial can fix.

The same applies when you come from the pomodoro fork's firmware: upload the raw `firmware.bin` only. If the stock updater refuses the image (size, format), there is no other safe path without serial access; do not bypass it.

Next: [join Wi-Fi](wifi.md). After that, put the full image on over the LAN ([update](../use/update.md)).

## Upload rules

These apply to every upload: first install, the recovery round trip and rollback.

- Upload the raw `.pio/build/<env>/firmware.bin` only, never a `.gz`. The pomodoro fork's recovery accepts only gzip with an 8 KB window (ours uses 32 KB and is rejected); a gzip upload makes the bootloader rewrite sector 0, and our DIO header differs from the DOUT one the updater would leave in place (the updater patches the flash mode only for a raw `.bin`); and the pomodoro fork's and stock updaters do not refuse it for you. Our own recovery rejects any upload whose first byte is not `0xE9` (gzip `1f 8b` included) with HTTP 400, writes nothing and keeps running.
- On another firmware's update page, use the Firmware field only; a Filesystem field there overwrites 0x200000 to 0x3F9FFF. Our recovery page has no Filesystem field.
- CI artifacts are dummy builds with a public recovery password. Never flash them.
- `firmware.bin` contains the recovery password in plain text. Do not share it.
