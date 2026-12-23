# Architecture

English · [한국어](architecture.ko.md)

The kit is four layers. An inner layer never includes or imports an outer one: L1 entities (the model of what moves,
stops and departures, distance and time), L2 use cases (choosing what is in range, counting down, moving a vehicle
along its line, the screens' logic), L3 interface adapters (formats: the relay's answer, the area pack, a provider's
bytes), L4 frameworks and drivers (Arduino and the ESP8266 SDK, the display, the file system, Wi-Fi, the relay's HTTP
server, the PC tools). `scripts/arch.py` holds the table of which path is which layer and the headers and modules each
layer may use; `make boundary` fails on a break, with the file and line.

Each diagram answers one question, asked just above it, in at most 12 boxes. The module trees, the layers and the dependencies are made by `make archdoc`. The trees come from the directories git lists
(`SUBSYSTEMS` in `scripts/arch.py`), a box a directory; the layers and dependencies from that table and the code's own `#include` and `import` lines: a box is a part (`PARTS` in `scripts/arch.py`), and
`make boundary` fails when they differ from the code or a diagram grows past 12 boxes. The last four are drawn by hand:
they show what those lines cannot (when data moves, how a personal copy follows the kit, and what an update or a power cut does to each chip).

## Module tree

<!-- generated:treekit -->
**What are the kit's parts?**

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TD
  k["kit<br/><small>four subsystems, by the directories git lists</small>"]
  g1["firmware<br/><small>195 files</small>"]
  k --> g1
  n2["src/<br/><small>45 files · app/, boot/, display/, hal/, net/</small>"]
  g1 --> n2
  n3["boards/<br/><small>16 files · example_generic/, geekmagic_ultra/, juzipi_sdc2/, juzipi_sdpro/</small>"]
  g1 --> n3
  n4["lib/<br/><small>57 files · core/, model/, transit/</small>"]
  g1 --> n4
  n5["features/<br/><small>77 files · aurora/, birds/, companion/, feeds/, fire/, fish/, jelly/ +5</small>"]
  g1 --> n5
  n6["relay/<br/><small>29 files · adapters/, areas/, providers/</small>"]
  k --> n6
  n7["studio/<br/><small>14 files · stub/</small>"]
  k --> n7
  g8["tools<br/><small>79 files</small>"]
  k --> g8
  n9["tools/<br/><small>29 files</small>"]
  g8 --> n9
  n10["scripts/<br/><small>22 files</small>"]
  g8 --> n10
  n11["vscode/<br/><small>28 files · src/, test/</small>"]
  g8 --> n11
```
<!-- /generated:treekit -->

<!-- generated:treefirmware -->
**What is in the firmware?**

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TD
  k["firmware<br/><small>src, boards, lib, features</small>"]
  n1["src/<br/><small>45 files · app/, boot/, display/, hal/, net/</small>"]
  k --> n1
  n2["boards/<br/><small>16 files · example_generic/, geekmagic_ultra/, juzipi_sdc2/, juzipi_sdpro/</small>"]
  k --> n2
  n3["lib/<br/><small>57 files · core/, model/, transit/</small>"]
  k --> n3
  n4["core/<br/><small>48 files · src/</small>"]
  n3 --> n4
  n5["model/<br/><small>4 files</small>"]
  n3 --> n5
  n6["transit/<br/><small>5 files</small>"]
  n3 --> n6
  n7["features/<br/><small>77 files · aurora/, birds/, companion/, feeds/, fire/, fish/, jelly/ +5</small>"]
  k --> n7
```
<!-- /generated:treefirmware -->

<!-- generated:treerelay -->
**What is in the relay?**

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TD
  k["relay/<br/><small>29 files · contract.py, model.py, plan.py, relay.py</small>"]
  n1["adapters/<br/><small>4 files</small>"]
  k --> n1
  n2["areas/<br/><small>2 files</small>"]
  k --> n2
  n3["providers/<br/><small>8 files</small>"]
  k --> n3
```
<!-- /generated:treerelay -->

## Layers and directories

<!-- generated:layers -->
**Which way may code depend?** Each layer may use only the layers below it; the one exception: L3 may use the core's contract.

```mermaid
block-beta
  columns 3
  L4name["L4<br/>frameworks<br/>and drivers"] pc["PC tools<br/><small>studio,<br/>tools,<br/>vscode,<br/>feature.py</small>"] contract["Core's<br/>contract<br/><small>L3 may use<br/>it: src/<br/>feature_api.h,<br/>board_api.h,<br/>write_guard.h</small>"]
  L4more[" "] shell["Firmware<br/>shell<br/><small>src, boards</small>"] server["Relay server<br/><small>relay/relay.py</small>"]
  L3name["L3<br/>interface<br/>adapters"] adapt["Device<br/>adapters<br/><small>feature.cpp,<br/>transit pack<br/>and bundle</small>"] providers["Providers<br/>(gtfs,<br/>gtfs-rt, …),<br/>bundle format<br/><small>relay/<br/>providers,<br/>contract.py</small>"]
  L2name["L2 use<br/>cases"] core["Screen core<br/><small>lib/core</small>"] logic["Transit logic<br/><small>lib/transit,<br/>features/transit,<br/>relay/plan.py</small>"]
  L2more[" "] scenes["11 screen<br/>features<br/>(aurora,<br/>birds, …)<br/><small>features/*</small>"]:2
  L1name["L1 entities"] model["Transit model<br/><small>lib/model,<br/>relay/model.py</small>"]:2
  classDef l4 fill:#E8EEF7,stroke:#8A96A3
  class pc,contract,shell,server l4
  classDef l3 fill:#E6F2EA,stroke:#8A96A3
  class adapt,providers l3
  classDef l2 fill:#FBF1DC,stroke:#8A96A3
  class core,logic,scenes l2
  classDef l1 fill:#F6E3E3,stroke:#8A96A3
  class model l1
  classDef band fill:none,stroke:none,font-weight:bold
  class L4name,L3name,L2name,L1name,L4more,L2more band
```

<details><summary>Which layer each path is</summary>

| Path | Layer |
|---|---|
| `lib/model/*` | L1 entities |
| `relay/model.py` | L1 entities |
| `lib/core/*` | L2 use cases |
| `lib/transit/*` | L2 use cases |
| `relay/plan.py` | L2 use cases |
| `features/*/feature.cpp` | L3 interface adapters |
| `features/*/feature.py` | L4 frameworks and drivers |
| `features/transit/pack.*` | L3 interface adapters |
| `features/transit/bundle.*` | L3 interface adapters |
| `features/*` | L2 use cases |
| `relay/contract.py` | L3 interface adapters |
| `relay/providers/*` | L3 interface adapters |
| `src/*` | L4 frameworks and drivers |
| `boards/*` | L4 frameworks and drivers |
| `relay/*` | L4 frameworks and drivers |
| `studio/*` | L4 frameworks and drivers |
| `tools/*` | L4 frameworks and drivers |
| `vscode/*` | L4 frameworks and drivers |

</details>
<!-- /generated:layers -->

## Module dependencies

<!-- generated:deps -->
**Which part uses which?** An arrow means "includes or imports". One arrow per pair of parts, and none that two others already give; every module pair is in the table below.

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TB
  shell["Firmware shell<br/><small>L4 · src, boards</small>"]
  contract["Core's contract<br/><small>L4 · L3 may use it: src/ feature_api.h, board_api.h, write_guard.h</small>"]
  scenes["11 screen features (aurora, birds, …)<br/><small>L2 · features/*</small>"]
  core["Screen core<br/><small>L2 · lib/core</small>"]
  adapt["Device adapters<br/><small>L3 · feature.cpp, transit pack and bundle</small>"]
  logic["Transit logic<br/><small>L2 · lib/transit, features/transit, relay/plan.py</small>"]
  model["Transit model<br/><small>L1 · lib/model, relay/model.py</small>"]
  providers["Providers (gtfs, gtfs-rt, …), bundle format<br/><small>L3 · relay/ providers, contract.py</small>"]
  server["Relay server<br/><small>L4 · relay/relay.py</small>"]
  pc["PC tools<br/><small>L4 · studio, tools, vscode, feature.py</small>"]
  adapt --> contract
  adapt --> logic
  adapt --> scenes
  contract --> core
  logic --> core
  logic --> model
  pc --> adapt
  pc --> providers
  providers --> model
  scenes --> core
  server --> logic
  server --> providers
  shell --> contract
```

<details><summary>All 46 module dependencies</summary>

| From | Uses |
|---|---|
| `boards` | `lib/core` |
| `boards` | `src` |
| `boards` | `src/board_api.h` |
| `features/aurora` | `lib/core` |
| `features/birds` | `lib/core` |
| `features/companion` | `lib/core` |
| `features/feeds` | `lib/core` |
| `features/feeds/feature.cpp` | `features/feeds` |
| `features/feeds/feature.cpp` | `src/feature_api.h` |
| `features/fire` | `lib/core` |
| `features/fish` | `lib/core` |
| `features/jelly` | `lib/core` |
| `features/lenia` | `lib/core` |
| `features/ridges` | `lib/core` |
| `features/sand` | `lib/core` |
| `features/transit` | `lib/core` |
| `features/transit` | `lib/transit` |
| `features/transit/feature.cpp` | `features/transit` |
| `features/transit/feature.cpp` | `src/feature_api.h` |
| `features/transit/feature.cpp` | `src/net/write_guard.h` |
| `features/weather` | `lib/core` |
| `features/weather/feature.cpp` | `features/weather` |
| `features/weather/feature.cpp` | `src/feature_api.h` |
| `lib/transit` | `lib/core` |
| `lib/transit` | `lib/model` |
| `relay/plan.py` | `relay/model.py` |
| `relay/providers` | `relay/model.py` |
| `relay/relay.py` | `relay/contract.py` |
| `relay/relay.py` | `relay/model.py` |
| `relay/relay.py` | `relay/plan.py` |
| `relay/relay.py` | `relay/providers` |
| `src` | `boards` |
| `src` | `lib/core` |
| `src` | `src/feature_api.h` |
| `src` | `src/net/write_guard.h` |
| `src/feature_api.h` | `lib/core` |
| `src/net/write_guard.h` | `lib/core` |
| `studio` | `features/companion` |
| `studio` | `features/transit` |
| `studio` | `features/weather` |
| `studio` | `lib/core` |
| `studio` | `relay/model.py` |
| `studio` | `relay/providers` |
| `tools` | `features/transit` |
| `tools` | `lib/core` |
| `tools` | `studio` |

</details>
<!-- /generated:deps -->

## Data flow

Where does a train's position go, from the agency to the screen?

<!-- hand:dataflow -->
```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TB
  tt["Agency timetable<br/><small>GTFS static zip</small>"]
  live["Agency live feed<br/><small>GTFS-realtime</small>"]
  read["Relay reads the bytes<br/><small>relay/providers</small>"]
  place["Relay puts each train on its line<br/><small>relay/plan.py</small>"]
  send["Relay packs one answer, at most 2,048 B<br/><small>relay/contract.py</small>"]
  move["Device moves it along the track each second<br/><small>lib/transit</small>"]
  screen["Map view<br/><small>features/transit</small>"]
  area["Area tool on your PC: the lines' shape<br/><small>studio/area.py, area.pack</small>"]
  tt -- "once a day" --> read
  live -- "every 30-60 s, only while a device asks" --> read
  read --> place --> send
  send -- "GET /t, next poll in 10-300 s" --> move
  area -- "uploaded once" --> move
  move --> screen
```
<!-- /hand:dataflow -->

## Kit and personal copy

What is in the public kit, and what only in your personal copy?

<!-- hand:repos -->
```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TB
  kit["Public kit<br/><small>firmware, relay, studio, made-up examples</small>"]
  mine["Your personal copy (private)<br/><small>the kit's history plus personal/: your area, devices, keys script</small>"]
  fw["Device image<br/><small>personal/*.ini, keys from the environment</small>"]
  host["Relay host<br/><small>secrets.env, mode 600</small>"]
  keys["Your key store<br/><small>macOS keychain</small>"]
  kit -- "git rebase upstream/main" --> mine
  mine -- "pio run" --> fw
  mine -- "relay/deploy.sh" --> host
  keys -- "personal/keys/" --> host
```

`scripts/personal_diff.sh` checks that the personal copy changes nothing outside `personal/`.
<!-- /hand:repos -->

## SDC2 boot and update flow (as observed)

Companion to [ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md). Every arrow below is something a device did, with the count; nothing is
inferred. Red boxes are dead ends: no network request or power cycle leaves them, only a serial cable does.

Where does a power cut, an update or a restart take an SDC2 from each state?

```mermaid
flowchart TD
  P([power on / restart]) --> O{otadata points at}
  O -->|kit slot| K1[kit firmware boots<br/>first: otadata -> other slot]
  O -->|seller slot| S{how did the seller start,<br/>and is its volume untouched?}

  K1 --> K2{healthy for 180 s?}
  K2 -->|yes| KEPT[kept: otadata -> kit slot<br/>one power cut is safe; the next start counts 180 s again]
  K2 -->|power cut or hang within 180 s| O

  S -->|power-on, volume untouched<br/>4 of 4 OK| SOK[seller joins Wi-Fi]
  S -->|software restart from kit<br/>2 of 2 stuck| SST[seller shows setup QR, no network]
  SST -->|power cycle<br/>2 of 2 recovered| S
  S -->|volume formatted or written by kit<br/>2 of 2| DEAD[seller: 1970 date, no clock font,<br/>never joins Wi-Fi]:::dead
  DEAD -->|power cycle: seller again| DEAD

  SOK -->|/update_ota: writes the other slot,<br/>software restart; kit joined Wi-Fi 3 of 4,<br/>once only after a power cycle| K1
  KEPT -->|old kit ccb18c5: POST /api/stock<br/>soft restart into seller| S
  KEPT -->|new kit 35faf9f: POST /update<br/>writes the other slot, restart| K1

  classDef dead fill:#fdd,stroke:#c00
```

What the chart says before any device step:

- A kit firmware older than 35faf9f, whose volume is already `shared`, has **no safe way forward**. Its only exit to the seller ends in the
  dead box. It must stay where it is, powered for at least 180 s after every start (until `GET /api/stock` says `kept`): an earlier power cut
  sends it there too.
- The seller is only a safe step while its volume is untouched: `/api/diag` says exactly `"fs":"stock"`. Any other value (`shared`, `shared_full`, `mounted`,
  `none`) is not safe. On ccb18c5 a full `GET /api/stock/fs` turns `stock` into `shared`.
- The cause of the dead box: the seller pins LittleFS disk version 2.0, and a kit up to 35faf9f raised the volume to 2.1 with its
  first write. The seller's mount then fails and its setup ends before Wi-Fi. The kit now writes 2.0 too (ADR-0011).

## ESP8266 boot and update flow (from the code)

Read from the code, not from devices: the boot ledger (`lib/core/src/boot_ledger.cpp`), its use (`src/app_main.cpp`), the update handlers
(`src/net/lan_update.cpp`, `src/boot/raw_upload.cpp`) and the core's eboot; addresses are in the [memory map](memory-map.ko.md), and
[recover a device](../use/recovery.md) has the steps for a user. The red boxes are dead ends: only a serial cable leaves them.

Where does a power cut, an update or a restart take an ESP8266 board from each state?

```mermaid
flowchart TD
  P([power on / restart]) --> E{eboot: is a copy<br/>asked for in RTC memory?}
  E -->|no| L{boot ledger: third boot<br/>in a row not marked healthy?}
  E -->|yes| C[eboot copies the staged image<br/>over the running one]
  C -->|copied, request cleared| L
  C -->|power cut: half a copy,<br/>and the request is gone| DEAD[does not boot]:::dead
  L -->|no| N[normal mode]
  N -->|crash or power cut within 30 s| P
  N -->|runs for 30 s: marked healthy,<br/>even with broken Wi-Fi| H[marked healthy]
  H -->|crash or restart: the count<br/>starts at 1, no recovery by itself| P
  H -->|three power cuts, the 2nd and 3rd<br/>within 30 s of boot| R
  H -->|POST /update| V{header, board, newer seq,<br/>size and SHA-256 all right?}
  V -->|no, or upload cut off:<br/>nothing asked for, old firmware runs on| H
  V -->|yes: copy asked for, restart| P
  L -->|yes, or ledger unreadable| R[recovery mode: own Wi-Fi network,<br/>/update takes a raw .bin]
  R -->|image header all right:<br/>copy asked for, restart| P
  R -->|power cycle: normal mode again| P
  R -->|display driver hangs<br/>while drawing the join screen| HANG[network up,<br/>but no upload page]:::dead

  classDef dead fill:#fdd,stroke:#c00
```

What the chart says before any device step:

- There is **one firmware slot and no way back by itself**. A new image that crashes early ends in recovery mode on its third boot; the
  old image is gone once the copy ran. (The SDC2 has two slots and falls back.)
- **A bad image that runs longer than 30 s never reaches recovery by itself**: it is marked healthy at 30 s, whatever its Wi-Fi does, and each
  later crash starts the count again. The way out is by hand: cut the power three times, the second and third time within 30 s of boot
  ([recover a device](../use/recovery.md)).
- Recovery serves its upload page only after it has drawn the join screen (`src/boot/recovery.cpp`). A display driver that hangs there leaves
  the network up and no page; normal mode starts the same driver before its web server, so it does not help either.
- Recovery mode is part of the image. One that crashes before it reaches the ledger never gets there: serial only.
- The only step where a power cut kills the device is the copy, which starts as soon as an update restarts and lasts a few seconds. A cut during the upload costs nothing.
- Recovery checks the image's header only, no manifest or board: the right file is the user's care.
