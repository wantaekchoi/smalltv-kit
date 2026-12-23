# Build the firmware

English · [한국어](build.ko.md)

You need PlatformIO (`pio`), git and Python 3. The full test run (`make check`) also needs zig, node, uv and a host C++ compiler.

## 1. Make your two config files

Copy the examples at the repository root and fill them in. Neither file is committed (`.gitignore`).

```sh
cp secrets.env.example secrets.env       # required
cp location.env.example location.env     # required
```

`secrets.env`:

| Key | What |
|---|---|
| `RECOVERY_AP_PASS` | Password of the recovery Wi-Fi `SmallTV-Recovery` ([recovery](../use/recovery.md)) |
| `SETUP_AP_PASS` | Password of the setup Wi-Fi `SmallTV-Setup` ([join Wi-Fi](wifi.md)). A different value from the recovery password |
| `RELAY_HOST`, `RELAY_TOKEN` | Optional. The relay's LAN address (optional `:port`) and its token ([relay](../use/relay.ko.md)). Left empty, the transit views, the aircraft takeover and the charts stay off |
| `FEEDS_HOST`, `FEEDS_TOKEN` | Optional. A separate relay for the charts; they use the `RELAY_*` pair when empty |

Both passwords are 8 to 63 characters of `A-Za-z0-9` and ``!#%&()*+,./:;<=>?@^_{|}~-``. The build stops on the example values and on a missing or equal pair. An environment variable of the same name wins over the file, so one device can be built for another relay: `RELAY_HOST=… RELAY_TOKEN=… pio run -e <env>`.

`location.env` holds `LAT` and `LON` (decimal degrees): the starting place for the weather and the transit views. The settings page changes it later ([settings](../use/settings.md)).

## 2. Build

Build from a git checkout: the LAN update sequence `FW_SEQ` is the HEAD commit time ([ADR-0003](../adr/0003-fw-seq-commit-time.md)).

```sh
pio run -e geekmagic_ultra                   # -> .pio/build/geekmagic_ultra/firmware.bin (raw, first byte 0xE9)
ENV_NAME=geekmagic_ultra scripts/gate.sh pre # recovery path hash locks, size budgets, raw image, FS bounds
make boards                                  # every board built and gated
```

The env is `<board>-first` for the first install from stock firmware and `<board>` for every update after it; the board is `geekmagic_ultra` or `juzipi_sdpro` ([boards](../reference/boards.md)). The file to upload is `.pio/build/<env>/firmware.bin`, raw. The build makes no `.gz`.

`firmware.bin` holds the recovery password in plain text: do not hand it out. CI artifacts are built with a public dummy password: do not flash them.

## 3. Choose the features

Features are picked at build time: `custom_features` in `platformio.ini` lists them ([ADR-0005](../adr/0005-feature-modules.md)). To build without one, write the list again without it in your env. Without `companion` (the TV buddy, a small television walking round the screen edge), its code stays out of the image, and a `{"t":"companion"}` item in a screen file is accepted and not drawn (`PUT /api/screen` lists it under `dropped`).

Next: [flash it](flash.md).
