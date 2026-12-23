# Boards

English · [한국어](boards.ko.md)

| Board | env | Directory |
|---|---|---|
| GeekMagic SmallTV-Ultra | `geekmagic_ultra` (updates), `geekmagic_ultra-first` (first install from stock) | [boards/geekmagic_ultra/](../../boards/geekmagic_ultra/) |
| JUZIPi-tech SD Pro (Smart Weather Clock) | `juzipi_sdpro` (updates), `juzipi_sdpro-first` (first install from stock) | [boards/juzipi_sdpro/](../../boards/juzipi_sdpro/) |
| JUZIPi SD PRO, ESP32-C2 revision (seller firmware `SDC2 V1.2.x`) | `juzipi_sdc2` (installed by the seller's `/update_ota` as `SDC2_smalltv.bin`; weather only) | [boards/juzipi_sdc2/](../../boards/juzipi_sdc2/) |
| Made-up board (porting example, no hardware) | `example_generic` | [boards/example_generic/](../../boards/example_generic/) |

The SDC2 board is an ESP32-C2 with two app slots. A start that does not stay healthy for 3 minutes is followed by the other slot's image: the seller firmware until the first LAN update overwrites it, then the kit image that update replaced. Never let the seller firmware boot once `/api/diag` says anything but `"fs":"stock"` ([ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)). The two ESP8266 boards are ESP-12F (4 MB flash) with no usable serial port, so after a bad flash their only way back is the recovery mode inside the firmware ([recover a device](../use/recovery.md)). Hardware facts: [hardware](hardware.md); flash and RAM layout: [memory map](memory-map.ko.md). To add a board: [port a board](../make/porting.ko.md).
