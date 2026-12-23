# Documentation

English · [한국어](README.ko.md)

Start from what you want to do. Each branch of the tree goes one level down.

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 150, "nodeSpacing": 20, "rankSpacing": 36, "padding": 6}}}%%
flowchart TD
  root["SmallTV kit docs"]
  start["<b>start</b><br/>get it running"]
  use["<b>use</b><br/>run it every day"]
  make["<b>make</b><br/>build your own"]
  ref["<b>reference</b><br/>look a fact up"]
  exp["<b>explain</b><br/>why it is so"]
  s1["build · flash · join Wi-Fi"]
  u1["settings · update · recover · relay · nearby · check"]
  m1["face · feature · chart · board · private copy"]
  r1["API · schema · budgets · architecture · hardware · checks"]
  e1["security · ADRs"]
  root --> start --> s1
  root --> use --> u1
  root --> make --> m1
  root --> ref --> r1
  root --> exp --> e1
```

## I want to…

| Goal | Page |
|---|---|
| Build the firmware | [start/build.md](start/build.md) |
| Flash it the first time | [start/flash.md](start/flash.md) |
| Join it to my Wi-Fi | [start/wifi.md](start/wifi.md) |
| Pick a face, set brightness, rotate faces | [use/settings.md](use/settings.md) |
| Pick a place and show what moves near it (subway, bus, aircraft) | [use/transit.md](use/transit.md) |
| Update the firmware over Wi-Fi | [use/update.md](use/update.md) |
| Get a broken device back | [use/recovery.md](use/recovery.md) |
| Turn the relay on at home | [use/relay.ko.md](use/relay.ko.md) |
| Check that the device does what it should | [use/verify.md](use/verify.md) |
| See what is where in the code | [module trees](reference/architecture.md#module-tree) |
| Make a face | [make/face.md](make/face.md) |
| Add a feature | [make/feature.md](make/feature.md) |
| Add a chart or a data source | [make/adapters.ko.md](make/adapters.ko.md) |
| Port a new board | [make/porting.ko.md](make/porting.ko.md) |
| Keep my own features and places in a private copy | [make/personal.md](make/personal.md) |

## Reference

- [boards.md](reference/boards.md), [hardware.md](reference/hardware.md) ([datasheet](reference/datasheet.html)), [memory-map.ko.md](reference/memory-map.ko.md): the boards, their pins, flash and RAM
- [features.md](reference/features.md): the features and faces
- [api.yaml](reference/api.yaml): the device HTTP API (OpenAPI)
- [relay-api.ko.md](reference/relay-api.ko.md) and [contract/](../contract/): what the relay answers, the bundle and area schemas
- [screen.schema.json](reference/screen.schema.json) and [docs/screens/](screens/): the screen file
- [asset-format.md](reference/asset-format.md): the picture file `.stv`
- [budgets.ko.md](reference/budgets.ko.md) and [face-budget.ko.md](reference/face-budget.ko.md): device resource limits and face load
- [architecture.md](reference/architecture.md): layers, parts and data flow
- [design-tokens.ko.md](reference/design-tokens.ko.md) and [glossary.ko.md](reference/glossary.ko.md): colours, type, wording
- [checks.md](reference/checks.md): the tests and checks
- [release-checklist.ko.md](reference/release-checklist.ko.md) and [sources.md](reference/sources.md): what must not be public, licences and data sources

## Explain

- [explain/security.ko.md](explain/security.ko.md): what leaves the house, what travels in plain text
- [adr/](adr/): the decisions
