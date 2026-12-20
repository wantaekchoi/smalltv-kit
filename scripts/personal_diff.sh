#!/bin/sh
# ADR-0010 2.8: a personal repository is this kit plus an `upstream` remote, and its own commits add files under
# personal/ only, so `git fetch upstream && git rebase upstream/main` never conflicts. This lists what a commit range
# changes outside personal/ and exits 1 when anything is, which is what a pre-push hook of that repository runs:
#   scripts/personal_diff.sh [UPSTREAM_REF]      default upstream/main; compares HEAD (what is pushed), not the work tree
#   scripts/personal_diff.sh --selftest
# Exit: 0 nothing outside personal/ differs, 1 a kit file differs (listed, one per line, status and path), 2 no such ref.
set -u
if [ "${1:-}" = --selftest ]; then
  T=$(mktemp -d "${TMPDIR:-/tmp}/personal.XXXXXX") && [ -d "$T" ] || exit 2; trap 'rm -rf "$T"' EXIT
  cp "$0" "$T/personal_diff.sh"; S=$T/scripts/personal_diff.sh; f=0   # the script works in the repo above its own directory
  cd "$T" && git init -q . && git config user.name t && git config user.email t@t.invalid && git config commit.gpgsign false
  mkdir scripts && mv personal_diff.sh scripts/ && echo kit > kit.txt && echo ini > scripts/a.sh && git add -A && git commit -q -m kit
  git update-ref refs/remotes/upstream/main HEAD
  t() { out=$("$S" "${2:-}" 2>&1); got=$?; if [ $got -eq "$1" ] && { [ "$3" = - ] && [ -z "$out" ] || printf '%s' "$out" | grep -q -- "$3"; }; then echo "ok:   $4"; else echo "FAIL: $4 (exit $got, want $1: $out)"; f=1; fi; }
  t 0 "" - "same as upstream"
  mkdir personal && echo p > personal/x.ini && git add -A && git commit -q -m p
  t 0 "" - "a commit under personal/ only"
  echo more >> kit.txt && git commit -q -am kit2
  t 1 "" "^M.kit.txt" "a kit file changed is listed"
  git reset -q --hard HEAD~1; echo n > personal/new.ini; git add -A && git commit -q -m p2; echo dirty >> kit.txt
  t 0 "" - "the work tree is not what is pushed"
  git checkout -q kit.txt; git rm -q scripts/a.sh && git commit -q -m rm
  t 1 "" "^D.scripts/a.sh" "a kit file deleted is listed"
  t 2 nosuch/ref "no such ref" "a missing ref"
  [ $f = 0 ] && echo "personal_diff selftest ok"; exit $f
fi
cd "$(dirname "$0")/.." || exit 2
REF=${1:-upstream/main}
git rev-parse --verify -q "$REF^{commit}" >/dev/null || { echo "no such ref: $REF (git remote add upstream <the kit> && git fetch upstream)"; exit 2; }
OUT=$(git diff --name-status "$REF" HEAD -- . ':!personal') || exit 2
[ -z "$OUT" ] || { printf '%s\n' "$OUT"; echo "personal_diff: the lines above differ from $REF outside personal/" >&2; exit 1; }
