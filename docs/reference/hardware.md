# SmallTV-Ultra hardware notes

English · [한국어](hardware.ko.md)

This page is about the GeekMagic SmallTV-Ultra; the ESP32-C2 SD PRO has its own section at the end. The JUZIPi-tech SD Pro differs in one pin (display CS on GPIO15, held LOW): see `boards/juzipi_sdpro/board.h` and [adr/0006-sdpro-flash-layout.md](../adr/0006-sdpro-flash-layout.md). Both boards side by side: [datasheet.html](datasheet.html).

There is no official schematic for the GeekMagic SmallTV-Ultra. Everything below comes from community sources and from reading the stock firmware. Every line carries an evidence level:

- **[D]** verified by disassembling the stock firmware (what the stock image actually does to the pin)
- **[C]** community sources (ESPHome device page and custom firmwares; most copy the ESPHome values, so this is not independent confirmation)
- **[S]** datasheet only (the document says it, nobody has measured it on this device)
- **[L]** read from the Arduino core's linker script / source

## Where the pin map comes from

1. The ESPHome device page for this model gives a working display config (the first community source).
2. The stock firmware image, disassembled: its GPIO setup code shows which pins are configured, as what, and the reset timing.
3. No probing with instruments. The pull-up resistors on the strap pins are not confirmed directly. The stock firmware boots with the same pins, which is indirect evidence they are fine.

## Module

ESP8266 (ESP-12F module) [C], 4 MB SPI flash [D: stock image header says 4 MB], 240x240 ST7789 SPI display, no PSRAM, no SD. Visible area: all 240 columns and all 240 rows show (Ultra and SD Pro, seen straight on); the case covers a few edge rows when the screen is seen at an angle (a ruler screen on the Ultra lost rows 230..239 seen from above) or where the panel sits off centre in its case (one SD Pro covers part of the top rows). Rule for drawing (`lib/core/src/render.h` `kSafeH`, `kPaintH`): pictures and backgrounds (generated faces, the flight bands) fill all 240 rows; anything that must be read (text, numbers, icons, a sprite) stays in rows 0..229. `test_screen_file` `readable_items_stay_in_the_whole_rows` checks the built-in faces, `docs/screens/*.json` and the layout slots.

## Pins

| GPIO | Function | Level | Evidence |
|---|---|---|---|
| 0 | Display DC (data/command) | Must be HIGH at reset (flash boot) | [D] stock uses it as DC; [C] ESPHome; strap role [S] |
| 2 | Display RST | Must be HIGH at reset. Stock reset pulse timing 5 / 20 / 150 ms | [D] |
| 5 | Backlight | Active-low: LOW = on, HIGH = off | [D] stock; [C] most firmwares |
| 13 | HSPI MOSI to display SDA | Fixed by the chip | [S] datasheet p.10, p.19; [C] |
| 14 | HSPI CLK to display SCL | Fixed by the chip | [S] datasheet p.10, p.19; [C] |
| 15 | Strap: must be LOW at reset | Stock drives it as output LOW. Do not touch it | [D] stock; [S] |
| - | Display CS | Not connected (module strapped; ST7789 allows CS permanently low) | [D] no CS in stock setup; [C]; [S] ST7789V p.136 allows it |
| - | MISO | Not connected, display cannot be read back | [D]; [C] |
| 4 | Button (one project reports it) | Unknown | [C] single report, unverified |

Consequence of having no CS: if the bit stream gets out of step, only a hardware reset (RST) resynchronizes the display. Firmware must be able to reset and re-initialize the panel.

## Boot strap risk

GPIO0, GPIO2 and GPIO15 select the boot mode [S: datasheet p.11, TR p.21-22, HW p.16]. The UART download mode is (GPIO15, GPIO0, GPIO2) = (0, 0, 1); normal flash boot is (0, 1, 1). GPIO0 is also the display DC line, so display code that leaves DC LOW across a soft restart may put the chip into download mode, where it waits for a serial programmer that does not exist, and the only way out is a power cycle. Whether the chip re-samples the strap pins on a soft restart is not documented by Espressif (see esp8266/Arduino issue 1722). Rule for this firmware: drive GPIO0 and GPIO2 HIGH as the first action at boot and before any restart or in the crash callback. Never drive GPIO15.

## Flash map

The kit's flash layout (both ESP8266 boards, with this kit's settings sectors and boot ledger) is in [memory-map.ko.md](memory-map.ko.md). The one hardware fact that matters here: 0x3FC000 to 0x3FFFFF holds RF calibration data and SDK parameters (saved Wi-Fi credentials, PHY mode). Never erase it.

Uploading a new application does not erase the SDK area, so saved Wi-Fi credentials survive. The PHY mode also persists there: a mode forced once stays in effect for later firmwares until explicitly set again, so set it explicitly.

## Datasheet constraints that shaped the design

Sources: ESP8266EX Datasheet v7.1 (DS), Technical Reference v1.7 (TR), Hardware Design Guidelines v2.8 (HW), Sitronix ST7789VW datasheet (ST). Page numbers refer to those documents. Evidence level for all rows is [S], from the documents, not measured on the device.

| Topic | Constraint | Source |
|---|---|---|
| Strap pins | GPIO0/2/15 choose boot mode; GPIO15 low at power-up | DS p11, TR p21-22, HW p16 |
| Software PWM | Timer-interrupt PWM only between 100 Hz and 1 kHz; conflicts with FRC1 NMI | DS p21, TR p12, p92-93 |
| HSPI clock | DS says 20 MHz max, TR says up to 80 MHz (documents disagree); measure | DS p19, TR p28 |
| Heap | About 50 kB available with Wi-Fi station active | DS p13 |
| CPU | 160 MHz, about 80% for the application | DS p12 |
| Supply | 2.5 to 3.6 V, 500 mA recommended, ripple under 80 mV | DS p24, HW p12, p25 |
| Flash pins | GPIO6 to 11 are the flash bus, do not use | TR p13 |
| ISR | Keep short and in IRAM, no flash-resident calls | TR p97, p34 |
| Display reset | RESX at least 10 us, wait 5 ms after release, 120 ms after Sleep Out | ST p48-49 |
| Display write clock | Cycle at least 16 ns | ST p44 |
| Display CS | May be grounded permanently; recovery from lost sync only via RESX | ST p136, 56, 66 |
| Display read | Not possible here (no MISO) | ST p44, 58 |
| Tearing | Full-frame write at 40 MHz is about 23 ms, longer than the 16.7 ms scan | ST p132-135 |

Not documented anywhere: flash erase endurance, watchdog period, brownout threshold, RTC memory layout. The backlight timer-PWM finding below comes from measurement on the device, not the datasheet: **a 20 kHz timer PWM on the backlight pin starved the Wi-Fi 4-way handshake** (disconnect reasons 15 and 204). 1 kHz worked. Hence T0 uses no PWM.

## Device facts relevant to firmware

- Stock firmware identifies itself as SmallTV-Ultra, version family 9.0.x.
- No serial access is assumed: nobody has attached a programmer to this unit, so plan as if there is none.
- The stock web server has no authentication. Do not put the device on a guest network.

## SD PRO, ESP32-C2 revision (`juzipi_sdc2`)

Not measured by us: public sources, listed in [ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md) (andrewng77/sdc2-desk-clock `docs/DEVICE-FACTS.md`, from a flash dump and its own device; giovi321/smalltv-mod `src/board_esp32c2.h`). Measured on our device: the seller firmware's updater wants file names starting `SDC2`, and `/photo/list` reports an FS total of 2,555,904 B.

| Item | Value |
|---|---|
| Chip | ESP32-C2 (ESP8684H), RV32IMC (no atomic instructions), 26 MHz crystal, 4 MB flash DIO |
| USB | Power only: no serial over it, so with the case closed the only way back is the other app slot |
| Display | ST7789 240×240, SPI mode 3, no CS: SCLK GPIO1, MOSI GPIO2, DC GPIO0, RST GPIO3, backlight GPIO5 active-low |
| Partitions (seller's, kept; `boards/juzipi_sdc2/partitions.csv`) | nvs 0x9000, otadata 0xE000, app0 0x10000 and app1 0xD0000, 0xC0000 each: two slots an update writes in turn, app0 the seller's until our first LAN update overwrites it; spiffs 0x190000–0x3FFFFF (2,555,904 B, the seller's LittleFS volume, shared with our files) |
| Seller's updater | `POST /update_ota`, field `update`, writes the slot it does not run from, about 778,240 B at most; otadata written UNDEFINED: no bootloader rollback |
