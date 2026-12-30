#!/bin/sh
# Replaces pumpapp in that fm1-base checkout with a copy of app/ (don't keep work there).
# Build the app in fm1-base's host simulator and run its checks: ./run.sh [script] [outdir]
set -e
B=${FM1_BASE:?set FM1_BASE to an fm1-base checkout}; H=$(cd "$(dirname "$0")" && pwd); O=${2:-/tmp/out}; mkdir -p "$O"; O=$(cd "$O" && pwd)
rsync -a --delete --exclude build "$H/app/" "$B/pumpapp/" 2>/dev/null || { mkdir -p "$B/pumpapp"; cp -r "$H/app/." "$B/pumpapp/"; }
cd "$B" && python3 tools/build.py pumpapp --host > "$O/build.log" 2>&1 || { tail -15 "$O/build.log"; exit 1; }
grep -E 'pumpapp/.*(warning|error)' "$O/build.log" || true
cd "$H"
case ${1:-} in "") set -- app/tests/basic.txt app/tests/buttons.txt app/tests/seq.txt app/tests/locks.txt app/tests/taps.txt app/tests/presets.txt app/tests/song.txt app/tests/drums.txt app/tests/bass.txt app/tests/dlocks.txt app/tests/punch.txt app/tests/prec.txt app/tests/panew.txt app/tests/pfull.txt app/tests/views.txt app/tests/kits.txt app/tests/psong.txt app/tests/snap.txt app/tests/two.txt app/tests/twomidi.txt app/tests/dflare.txt app/tests/mod.txt app/tests/grow.txt app/tests/speed.txt app/tests/twogloss.txt;; *) set -- "$1";; esac
for t; do "$(ls "$B"/pumpapp/build/host/*_host | head -1)" "$t" "$O"; done
