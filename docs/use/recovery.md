# Recover a device

English · [한국어](recovery.ko.md)

The recovery mode is inside the firmware and is hash-locked, so a bad update can be replaced without opening the case. Upload rules for every image: [flash it](../start/flash.md#upload-rules).

## Enter recovery

**ESP8266 boards only (Ultra, SD Pro). Never do this on an SDC2**: it has no recovery mode, and one power cut within 3 minutes of a start boots its other app slot. While that slot still holds the seller firmware and the kit has written to the volume, only a serial cable brings the device back ([README](../../README.md#recovery-and-going-back-to-stock), [ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)).

Cut power and restore it three times in a row, each time within 30 seconds of boot. On the third boot the firmware starts the access point `SmallTV-Recovery`, protected by the `RECOVERY_AP_PASS` you built in, and serves an upload page that accepts an unsigned image. The screen turns on and shows a join QR with `SmallTV-Recovery` and `192.168.4.1/update` under it ([ADR-0004](../adr/0004-recovery-screen-qr.md)): scan it with a phone, or join with the password from your `secrets.env`. The QR contains the recovery password, which is acceptable because the screen shows it only after three power cycles by someone holding the device. The access point and the upload page start before the screen is drawn, so they come up even if the display does not.

Open `http://192.168.4.1/update` and upload a known-good raw `firmware.bin`. Leave the power on until the new firmware's screen appears: a power cut while the image is being copied leaves a device only serial can fix. A healthy boot marks itself normal after 30 seconds of uptime and clears the boot count.

Normal mode also takes an update on the LAN, unauthenticated and checked by SHA-256 only ([update](update.md)). The `geekmagic_ultra-rehearsal` image is the exception: it serves the raw handler at `/update-test` on the LAN, unauthenticated. Flash it only to rehearse the handler and never leave it installed.

## Return to the stock firmware

Enter recovery and upload the vendor image you downloaded and checked before the first install ([flash it](../start/flash.md)), as a raw `.bin`. The recovery uploader rejects a `.bin.gz` with 400; the Ultra's vendor zips hold a raw `.bin`. This has been tried only on the author's own devices; try it on a spare or low-risk device before relying on it.

## When recovery cannot help

- The new image crashes or hangs before the recovery decision code runs (the reason that code is minimal and locked).
- The display driver (`src/display/st7789.cpp`, not hash-locked) hangs while recovery draws its screen. The access point is already up then, but the upload page is not served until the drawing returns. Normal mode runs the same driver on every boot.
- GPIO0 is held low at reset, so the chip enters UART download mode and waits for a programmer.
- The flash is written outside the application range (for example over the SDK area at 0x3FC000), losing RF calibration or the boot ledger layout.
- Power is lost in the middle of the bootloader or an OTA copy.
- The recovery password was lost and the device is not on a known Wi-Fi network.

In those cases the remedy is opening the case and attaching a serial programmer to the module's pads, which this project does not document.
