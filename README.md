# smalltv-kit

English · [한국어](README.ko.md)

Unofficial firmware for ESP8266 and ESP32-C2 desk clocks with a 240×240 screen. It shows the weather, animated background faces, and what moves near your home: subway, trains, buses and the aircraft passing overhead. To change how it looks you edit a JSON file; the firmware does not need a rebuild.

<table align="center">
<tr><td><img src="docs/images/grid-weather.png" width="240" alt="Weather clock"></td><td><img src="docs/images/grid-map.png" width="240" alt="Nearby map: trains and an aircraft"></td><td><img src="docs/images/grid-board.png" width="240" alt="Arrival board: trains and a bus"></td></tr>
<tr><td><img src="docs/images/grid-flight.png" width="240" alt="Aircraft takeover"></td><td><img src="docs/images/grid-fish.gif" width="240" alt="An animated face"></td><td><img src="docs/images/grid-map-light.png" width="240" alt="The map, light theme"></td></tr>
</table>

## What it does

The default face is the weather: time, date, temperature, 12-hour rain bars and a 5-day forecast from Open-Meteo, no key needed. There is a big clock face too. The animated background faces are fish, a murmuration of birds, falling sand, ink-wash mountains, aurora, jellyfish, fire and Lenia. The settings page can rotate through the faces every 30 seconds up to every 30 minutes.

The `transit` feature draws a map of one place with subway, trains, trams, buses, ferries and aircraft moving on it. It also has a departure board counted down on the device, and an aircraft takeover that replaces any face while a plane passes overhead. It needs a relay on your home network and an area pack you make on your computer ([show what moves nearby](docs/use/transit.md)). With data adapters on the relay, the device also draws charts: line, candles, heat map, gauge and more ([make a chart](docs/make/adapters.ko.md)).

A face is one JSON screen file of at most 2,048 B. Upload it with `PUT /api/screen` and the device draws it with the components in its firmware ([make a face](docs/make/face.md)). The VS Code studio has a board picker, build, upload, diagnostics, preview, a simulator, a layout editor and a pixel editor ([vscode/README.md](vscode/README.md)).

The settings page at `http://<device address>/` works without the internet. It has the face buttons, face rotation, 12/24-hour time, a dark, light or automatic theme, day and night brightness, time zone and the place, and it takes the area pack and firmware updates ([settings](docs/use/settings.md)). Once the kit firmware is installed, updates go over Wi-Fi ([update](docs/use/update.md)). The ESP8266 boards also have a recovery mode inside the firmware ([recovery](docs/use/recovery.md)).

The device's own text (settings page, screen labels) is in Korean. The full list of features and faces: [features](docs/reference/features.md).

## Devices

| Board | Chip | PlatformIO env | Notes |
|---|---|---|---|
| GeekMagic SmallTV-Ultra | ESP8266 (ESP-12F, 4 MB) | `geekmagic_ultra-first` (first install), `geekmagic_ultra` (updates) | All default features |
| JUZIPi-tech SD Pro (Smart Weather Clock) | ESP8266 (ESP-12F, 4 MB) | `juzipi_sdpro-first` (first install), `juzipi_sdpro` (updates) | All default features |
| JUZIPi SD PRO, ESP32-C2 revision (seller firmware `SDC2 V1.2.x`) | ESP32-C2 | `juzipi_sdc2` | **Experimental, do not install.** Two devices were lost: once the seller firmware started on a volume the kit had written or formatted, it never joined the network again. Weather only. Installed once as `SDC2_smalltv.bin` on the seller firmware's `/update_ota`; after that LAN update (`POST /update`) into the other app slot, the first one over the seller firmware. No recovery mode: a new image that does not stay up for 3 minutes falls back to the slot it replaced ([ADR-0011](docs/adr/0011-sdc2-stock-slot-and-fs.md)) |

None of the three boards has a usable serial port. Details: [boards](docs/reference/boards.md), [hardware](docs/reference/hardware.md), [memory map](docs/reference/memory-map.ko.md). A new board: [port a board](docs/make/porting.ko.md).

## What you need

- PlatformIO (`pio`), git and Python 3. Build from a git checkout: the update sequence number is the commit time. The full test run (`make check`) also needs zig, node, uv and a host C++ compiler.
- A 2.4 GHz Wi-Fi network (the ESP8266 has no 5 GHz).
- No serial cable and no opened case: the first install goes through the stock firmware's own web updater (`http://<device address>/update` on the Ultra; `POST /update_ota` on the SD Pro).
- For the nearby views and the charts: a Linux or Mac computer that stays on at home to run the relay (`relay/relay.py`, Python 3.9+ standard library only).

## Quick start

For the Ultra:

1. Copy `secrets.env.example` to `secrets.env` and fill in the recovery and setup Wi-Fi passwords and the relay address; copy `location.env.example` to `location.env` and fill in your place. Then run `pio run -e geekmagic_ultra-first`. Details: [build](docs/start/build.md).
2. Put the device on your home Wi-Fi with the stock firmware first (a new or reset Ultra opens the access point `GIFTV`; join it, open `http://192.168.4.1` and pick your network) and note its address. Write down the stock version and download the same stock image: you need it to go back to stock. Then upload `.pio/build/geekmagic_ultra-first/firmware.bin` on the stock firmware's update page, `http://<device address>/update`. The first-install image carries the clock and weather only, because the stock updater limits the size it takes. Details: [flash](docs/start/flash.md).
3. With no saved Wi-Fi, or none joined within 3 minutes, the device opens `SmallTV-Setup` and shows a QR code for it. Join, open `http://192.168.4.1/` and pick your home network. Then put the full image on over the LAN: `ENV_NAME=geekmagic_ultra scripts/lan-update.sh <device address>`. Details: [join Wi-Fi](docs/start/wifi.md), [update](docs/use/update.md).

For the SD Pro, use `juzipi_sdpro-first` and `juzipi_sdpro`; its stock page is `POST /update_ota`, and the file name must start with `SDP` (for example `SDP_smalltv.bin`). **Do not install on the SDC2 yet** (see the table above). If you are testing on a device you can afford to lose, build `juzipi_sdc2`; the first install uploads `.pio/build/juzipi_sdc2/SDC2_smalltv.bin` on the seller firmware's `/update_ota`, every later one is the LAN update as on the other boards.

## Recovery and going back to stock

On the ESP8266 boards (Ultra, SD Pro): turn the power off and on three times in a row, each within 30 seconds of boot. On the third boot the device opens the access point `SmallTV-Recovery` (password: your `RECOVERY_AP_PASS`) and shows a QR code. Open `http://192.168.4.1/update` and upload a raw `firmware.bin` known to work.

To go back to stock, upload the vendor image you downloaded before the first install the same way, as a raw `.bin`. For the Ultra the vendor publishes its images; for the SD Pro no image of the version on the devices is published, so going back to your exact stock firmware is not possible.

Recovery cannot help when the new image crashes before the recovery code runs, when flash outside the application area is overwritten, or when power is lost during the bootloader's copy. Then only a serial programmer on the module's pads helps, which this project does not document. Details: [recovery](docs/use/recovery.md).

The SDC2 has no recovery mode. Every boot first points the next boot at the other app slot, and points it back only after the kit firmware has kept Wi-Fi, the clock and its web server up for 3 minutes; so a crash, a hang or a power cut within 3 minutes of a boot starts the other slot's image: the seller firmware until your first LAN update overwrites it, then the kit image that update replaced.

`POST /update` writes the slot not running now and restarts; `GET /api/stock` shows the guard (`trial`, `kept`, `updated`, `unarmed`). Settings, the screen and pictures are saved only after you have read the seller's volume once as a backup: `curl -o sdc2-fs.bin http://<device>/api/stock/fs` (2,555,904 B); until then `/api/diag` says `"fs":"stock"`, after it `"shared"`. While the other slot still holds the seller firmware, `curl -o sdc2-app0.bin http://<device>/api/stock/image` (786,432 B) keeps a copy of it.

A device on kit firmware without its own `/update` (it answers 409 `via_stock`) can only move on through the seller firmware, and **only while its `/api/diag` still says exactly `"fs":"stock"`**. Once the volume is `"shared"` (kit files written to it), the seller firmware no longer gets onto the network when it boots: tried on a second device, it stopped before Wi-Fi exactly like the first one, and only a serial cable brings it back. Leave such a device on the kit firmware it runs, and never cut its power within 3 minutes of a start (wait until `GET /api/stock` says `"guard":"kept"`): an early power cut starts the seller firmware too. The same power rule holds for every SDC2 whose other slot still holds the seller firmware. On such firmware reading the backup `/api/stock/fs` itself turns `"stock"` into `"shared"`, so do not read it before the move ([ADR-0011](docs/adr/0011-sdc2-stock-slot-and-fs.md)).

An image that stops before the kit's code starts cannot fall back, and the device then needs its case opened.

## Relay and privacy

The device makes plain HTTP requests only. HTTPS, API keys and trimming the answers are done by the relay on your home computer. The relay answers only loopback and private-network clients: do not set up port forwarding on your router to it, and do not tunnel it ([run the relay](docs/use/relay.ko.md)).

What leaves the house:

- Open-Meteo gets the weather place rounded to 0.01° (about 1.1 km).
- adsb.lol or adsb.fi (whichever the area names) gets the area's point rounded to 0.01° and the radius in whole nautical miles; hexdb.io gets a callsign only.
- GTFS feeds get the feed URL only; the filtering happens inside the relay. The Korean sources get line names (Seoul subway), main station names (Korail) or route ids (`kr-bus`), never the stops you picked, unless the area names a `kr-bus-stop` source: that one asks about each chosen stop. The map is made on your computer from a country-wide OpenStreetMap extract.
- The example chart adapter `pm25` sends `PLACE_LAT` and `PLACE_LON` from the relay's `secrets.env` to air-quality-api.open-meteo.com every 30 minutes, **not rounded**. The relay loads every file in `relay/adapters/` and polls each one whether or not a device asks; with `PLACE_LAT` and `PLACE_LON` empty the request still goes out, with no place in it. Remove `pm25.json` if you do not want it.
- The relay keeps its cache in memory; on disk it keeps only the GTFS static zips with their `ETag` and `Last-Modified` (public data) and the area file (mode 600). It logs the method, path and status code of each request, and the result of each upstream call (with the start of a refusal's body): no query, place or token.

What to know:

- The relay token travels in plain HTTP inside your home network.
- Updates on the home LAN are not authenticated. The device checks integrity (SHA-256) only, so anyone on the same network can flash it, as with the stock firmware. Keep the device on a network you trust.
- `firmware.bin` holds the recovery password in plain text: do not share it. CI artifacts are built with a public dummy password: never flash them.

Details: [security and privacy](docs/explain/security.ko.md).

## Limits

- Flashing from stock and going back to stock have been tried only on the author's own devices. Try them on a spare or low-risk device first.
- That saved Wi-Fi survives a first install from stock is expected, not verified on hardware.
- The ESP8266 boards have no usable serial port: after a bad flash, the recovery mode is the only way back.
- A power cut in the few seconds after an update's HTTP 200 response, while the bootloader copies the new image, can leave a device that only serial can fix.
- `relay.py` is a small server on Python's `http.server`, not as hardened as a proven web server.
- SDC2: Arduino's `nvs_flash_init` erases the NVS partition when it is full or in a newer format, and with it the Wi-Fi credentials the seller firmware saved (the device is not bricked). A network entered in the setup portal is kept in RAM only: after a reboot the device goes back to the network the seller firmware saved ([ADR-0011](docs/adr/0011-sdc2-stock-slot-and-fs.md)).

## Documentation

- [docs/start/](docs/start/build.md): build, flash, join Wi-Fi
- [docs/use/](docs/use/settings.md): settings, update, recovery, relay, nearby views, checking a device
- [docs/make/](docs/make/): your own face, feature, chart, board or private copy
- [docs/reference/](docs/README.md#reference): API, schemas, budgets, architecture, hardware, checks
- [docs/explain/](docs/explain/security.ko.md): security and privacy; [docs/adr/](docs/adr/): the decisions

The full structure: [docs/](docs/README.md).

## Licence and sources

MIT ([LICENSE](LICENSE)). Third-party notices are in [licenses/](licenses/). Fonts, code taken from other projects and the data sources (with the credit each one asks for): [docs/reference/sources.md](docs/reference/sources.md).
