# Tests and checks

| Command | What |
|---|---|
| `pio test -e native` (`make test`) | Host unit tests (`test/test_*`). One suite: `pio test -e native -f test_frame_ring` |
| `make check` | `make test` and every check below except `features`, `boards` and `budgets`: settings page, wasm and simulator goldens, Wi-Fi QR |
| `make boundary` | No board name or address outside `boards/`, the core knows no feature, the layers' include and import rule, region names, the generated diagrams of [architecture](architecture.md), the contract's constants (`tools/contract.py check`) |
| `make archdoc` | Rewrites the generated diagrams of [architecture](architecture.md) |
| `make boards` | Every board built and gated: hash locks, size budgets, raw image, FS bounds |
| `make budgets` | Rewrites "지금 크기" in [budgets](budgets.md) from the gate output of the images `make boards` built. `make budgets ARGS=--check` fails when the table differs |
| `make features` | The default feature list minus any one feature still builds |
| `make schemacheck` | The committed [screen.schema.json](screen.schema.json) matches the generated one and every screen file passes |
| `make tokencheck` | Colours and type steps match [design-tokens](design-tokens.md) |
| `make gatetest` `make lanuptest` `make measuretest` `make relaydeploytest` | Self-tests of `gate.sh`, the LAN update (script, signer and the device's MAC rule), `measure_faces.py` and `relay/deploy.sh` (no device) |
| `make publiccheck` | Nothing in the tracked files that must not be public: home-like coordinates, private LAN addresses, MACs, hosts outside `scripts/public_check.allow`, key-shaped strings, env files, `personal/` |
| `make doclinks` | Every relative link and image in `.md` files exists, the reader docs carry no change dates or before/after wording, every document is reachable from the README, a Mermaid block sits only where the rule allows, and the Korean user docs end their sentences in the polite form (합니다체) and put no space before a particle after a Latin word, number or code |
| `make maptest` | The area tool (`studio/area.py`) on made-up maps, routes and a feed: rows, route rules, the golden area and pack |
| `cd relay && python3 -m unittest test_relay.py test_unit.py test_model.py test_providers.py test_transit.py test_regions.py` | The relay, its providers and the hardened unit |

To run the light checks before each push, turn the hook on: `git config core.hooksPath .githooks`. CI: [.github/workflows/ci.yml](../../.github/workflows/ci.yml).
