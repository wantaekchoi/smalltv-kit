# Tests and checks

English · [한국어](checks.ko.md)

| Command | What |
|---|---|
| `pio test -e native` (`make test`) | Host unit tests (`test/test_*`). One suite: `pio test -e native -f test_frame_ring` |
| `make check` | Every `make` check below that is not marked "not in `make check`". Needs zig, node, uv and a host C++ compiler besides `pio` |
| `make pagetest` | The settings and update pages and the picture editor's file round trip, in node (`test/page/`) |
| `make vscodetest` | `pagetest`, then the VS Code extension's unit tests (`vscode/test/*.test.mjs`) |
| `make wasmcheck` `make wasmgolden` `make simgolden` | The renderer builds as wasm; native and wasm draw the same frames; the simulator gives the same frames and states in both |
| `make wifiqr` | The recovery and setup QR codes decode to the right network (`test/test_wifi_qr.py`) |
| `make noalloc` | No heap allocation in the drawing path (`scripts/no_alloc_check.sh`) |
| `make boundary` | No board name or address outside `boards/`, the core knows no feature, the layers' include and import rule, region names, the generated diagrams of [architecture](architecture.md), the contract's constants (`tools/contract.py check`) |
| `make archdoc` | Not in `make check`. Rewrites the generated diagrams of [architecture](architecture.md) |
| `make build` | Not in `make check`. Every board built, without the gate |
| `make boards` | Not in `make check`. Every board built and gated: hash locks, size budgets, raw image, FS bounds |
| `make budgets` | Not in `make check`. Rewrites "지금 크기" in [budgets](budgets.ko.md) from the gate output of the images `make boards` built. `make budgets ARGS=--check` fails when the table differs. Its self-test, `make budgetstest`, is in `make check` |
| `make features` | Not in `make check`. The default feature list minus any one feature still builds |
| `make schemacheck` | The committed [screen.schema.json](screen.schema.json) matches the generated one and every screen file passes |
| `make tokencheck` | Colours and type steps match [design-tokens](design-tokens.ko.md). After an edit there, `make tokens` (not in `make check`) rewrites `lib/core/src/ui_tokens.h` and `studio/ui.css` |
| `make gatetest` `make lanuptest` `make measuretest` `make relaydeploytest` | Self-tests of `gate.sh`, the LAN update (script, manifest maker and the device's MAC rule), `measure_faces.py` and `relay/deploy.sh` (no device) |
| `make publiccheck` | Nothing in the tracked files that must not be public: home-like coordinates, private LAN addresses, MACs, hosts outside `scripts/public_check.allow`, key-shaped strings, env files, `personal/`. Also the self-test of `scripts/personal_diff.sh` ([personal copy](../make/personal.md)) |
| `make doclinks` | Every relative link and image in `.md` files exists, the reader docs carry no change dates or before/after wording, every document is reachable from the README, a Mermaid block sits only where the rule allows, and the Korean user docs end their sentences in the polite form (합니다체) and put no space before a particle after a Latin word, number or code, and every English document has a Korean version (`X.md` and `X.ko.md`), and the two link to each other and have the same headings, code blocks, number of table rows, inline code and numbers in each section |
| `make maptest` | The area tool (`studio/area.py`) on made-up maps, routes and a feed: rows, route rules, the golden area and pack |
| `cd relay && python3 -m unittest test_relay.py test_unit.py test_model.py test_providers.py test_transit.py test_regions.py` | Not in `make check`. The relay, its providers and the hardened unit |
| `python3 -m unittest test/studio/test_studio_py.py` | Not in `make check`. The studio server (`studio/serve.py`) |

To run the light checks before each push (`schemacheck boundary lanuptest gatetest noalloc tokencheck doclinks`), turn the hook on: `git config core.hooksPath .githooks`. CI also lints [api.yaml](api.yaml) (`npx -y @redocly/cli@2.72.1 lint docs/reference/api.yaml`) and runs the extension inside VS Code (`npm run test:integration` in `vscode/`): [.github/workflows/ci.yml](../../.github/workflows/ci.yml).
