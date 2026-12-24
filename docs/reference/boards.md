# Boards

English · [한국어](boards.ko.md)

| Board | env | Directory |
|---|---|---|
| GeekMagic SmallTV-Ultra | `geekmagic_ultra` (updates), `geekmagic_ultra-first` (first install from stock) | [boards/geekmagic_ultra/](../../boards/geekmagic_ultra/) |
| JUZIPi-tech SD Pro (Smart Weather Clock) | `juzipi_sdpro` (updates), `juzipi_sdpro-first` (first install from stock) | [boards/juzipi_sdpro/](../../boards/juzipi_sdpro/) |
| JUZIPi SD PRO, ESP32-C2 revision (seller firmware `SDC2 V1.2.x`) | `juzipi_sdc2` (**experimental, do not install**, see the [README](../../README.md#devices); weather only) | [boards/juzipi_sdc2/](../../boards/juzipi_sdc2/) |
| Made-up board (porting example, no hardware) | `example_generic` | [boards/example_generic/](../../boards/example_generic/) |

The SDC2 board is an ESP32-C2 with two app slots. If it does not stay healthy for 3 minutes after a start, the next start boots the other slot's image. That is the seller firmware until the first LAN update overwrites it, and after that the kit image that was running before the update. Never let the seller firmware boot once `/api/diag` says anything but `"fs":"stock"` ([ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)). The two ESP8266 boards are ESP-12F (4 MB flash) with no usable serial port, so after a bad flash their only way back is the recovery mode inside the firmware ([recover a device](../use/recovery.md)). Pins and chips are in [hardware](hardware.md), the flash and RAM layout in the [memory map](memory-map.ko.md). To add a board, see [port a board](../make/porting.ko.md).
