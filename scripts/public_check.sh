#!/bin/sh
# What must not be public (ADR-0010 2.9): scans the tracked files of this repo and prints one line per hit,
#   file:line: kind: <the line, the value masked>
# and exits 1 on any hit. Kinds: tracked (a file that must not be tracked), coord, lan-ip, mac, host, token, tunnel.
# Deliberate examples are listed with a reason each in scripts/public_check.allow (a stale entry is a hit too).
#   scripts/public_check.sh [ROOT]     ROOT: a git work tree (default: this one)
#   scripts/public_check.sh --selftest
exec python3 -I "$(dirname "$0")/public_check.py" "$@"
