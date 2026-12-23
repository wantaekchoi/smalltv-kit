.PHONY: budgets budgetstest archdoc publiccheck maptest relaydeploytest vscodetest tokens tokencheck features schemacheck test pagetest wifiqr noalloc build boards boundary check gatetest lanuptest wasmcheck wasmgolden simgolden measuretest doclinks budgetstest
# Every env that names a board (custom_board in platformio.ini), so a new board joins without editing this file.
ENVS = $(shell awk '/^\[env:/ {e = substr($$1, 6, length($$1) - 6)} /^custom_board *=/ {print e}' platformio.ini)
test:
	pio test -e native
# The VS Code extension's unit tests (CI vscode-integration runs them too): pagetest builds the wasm they load.
vscodetest: pagetest
	cd vscode && npm ci --silent && npx tsc -p . && node --test test/*.test.mjs
pagetest:
	scripts/build_wasm.sh
	node --test test/page/*.mjs
wifiqr:
	uv run --with opencv-python-headless==4.12.0.88 python test/test_wifi_qr.py
noalloc:
	scripts/no_alloc_check.sh
build:
	for e in $(ENVS); do pio run -e $$e || exit 1; done
# Build every board and run its gate (hash locks, budgets, raw image, _FS_end, ledger outside the FS).
boards: boundary
	mkdir -p .pio/gate; for e in $(ENVS); do pio run -e $$e || exit 1; ENV_NAME=$$e scripts/gate.sh pre > .pio/gate/$$e.txt; s=$$?; cat .pio/gate/$$e.txt; [ $$s = 0 ] || { rm -f .pio/gate/$$e.txt; exit 1; }; done
# ADR-0001: no board macro, board name or flash address literal outside boards/ (scripts/boundary.sh).
# ADR-0010 2.1: the layers' include and import rule, region names, and docs/reference/architecture.md's generated diagrams (scripts/arch.py).
# The recovery path's hash locks too, so a changed locked file fails before the boards are built.
boundary:
	shasum -a 256 -c --quiet boot.lock boards/*/boot.lock
	scripts/boundary.sh
	python3 scripts/arch.py --selftest
	python3 scripts/arch.py --check
	python3 tools/contract.py check
# ADR-0010 2.9: nothing in the tracked files that must not be public (scripts/public_check.sh, allowlist scripts/public_check.allow).
publiccheck:
	scripts/public_check.sh --selftest
	scripts/public_check.sh
	scripts/personal_diff.sh --selftest
archdoc:
	python3 scripts/arch.py --write
gatetest:
	scripts/gate_selftest.sh
lanuptest:
	scripts/lan_update_selftest.sh
	scripts/manifest_selftest.sh
# relay/deploy.sh in dry run: the user unit by default, the hardened system unit with --system.
relaydeploytest:
	scripts/relay_deploy_selftest.sh
# The area tool (studio/area.py) on made-up maps, routes and a feed: rows, route rules, the golden area and pack.
maptest:
	uv run -q --with osmium==4.0.2 --with pillow==13.0.0 python3 -m unittest studio/test_area.py
wasmcheck:
	scripts/wasm_check.sh
# The face measurement tool's bootstrap, fit and reply parser (scripts/measure_faces.py, docs/reference/face-budget.ko.md).
measuretest:
	python3 scripts/measure_faces.py --selftest
# docs/reference/budgets.ko.md "지금 크기": the sizes table from scripts/gate.sh pre on what `make boards` built. make budgets rewrites it,
# make budgets ARGS=--check fails when it differs (CI, after make boards); make budgetstest (its self-test) is part of make check.
budgets:
	python3 scripts/budgets.py $(ARGS) $(ENVS)
budgetstest:
	python3 scripts/budgets.py --selftest
# Every relative link in the .md files points at a file that exists, and the Korean user docs are in the polite form (scripts/doc_links.py).
doclinks:
	python3 scripts/doc_links.py --selftest
	python3 scripts/doc_links.py
check: test publiccheck maptest pagetest vscodetest wifiqr noalloc gatetest lanuptest relaydeploytest boundary wasmcheck wasmgolden simgolden schemacheck tokencheck measuretest doclinks budgetstest
# ADR-0005 F1 + F2: the core knows no feature; the default list minus any one feature still builds and gates.
features:
	scripts/boundary.sh --builds
# ADR-0005: the committed schema is the one the default custom_features generate (tools/features.py schema).
schemacheck:
	python3 tools/features.py schema "$${TMPDIR:-/tmp}/screen.schema.json" && cmp docs/reference/screen.schema.json "$${TMPDIR:-/tmp}/screen.schema.json"
	npx -y ajv-cli@5 validate --spec=draft2020 -c ./tools/ajv-keywords.cjs -s docs/reference/screen.schema.json -d 'docs/screens/*.json'
# docs/reference/design-tokens.ko.md is the one source of the colour roles, type steps and spacing: ui_tokens.h and ui.css are made
# from it, and the device's UI code and pages use no colour literal of their own (tools/tokens.py).
tokens:
	python3 tools/tokens.py write
tokencheck:
	python3 tools/tokens.py check
wasmgolden:
	scripts/build_wasm.sh
	scripts/wasm_golden.sh
# Simulator (studio/sim_api.cpp): native vs wasm frames and states, preview -> aircraft takeover -> clock.
simgolden:
	scripts/build_wasm.sh
	scripts/sim_golden.sh
