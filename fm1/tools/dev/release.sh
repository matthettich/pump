#!/bin/bash
# release.sh N: builds app/, for the browser and as firmware/pump-fm1-rN.fwsc with its checksum. A released file never changes.
set -e; N=$1; H=$(cd "$(dirname "$0")/../.." && pwd); export FM1_BASE=${FM1_BASE:-/home/claude/ref/fm1-base}; . "$(cd "$(dirname "$0")" && pwd)/env.sh"
grep -q "^#define RELEASE $N\$" "$H/app/user.h" || { echo "RELEASE in app/user.h is not $N"; exit 1; }
bash "$H/tools/dev/build_both.sh" one; cp "$FM1_BASE/pumpapp/build/pump.fwsc" /tmp/r$N.fwsc
F=pump-fm1-r$N.fwsc; cd "$H/firmware"
if [ -e $F ] && ! cmp -s /tmp/r$N.fwsc $F; then echo "$F is out already, and another one"; exit 1; fi
cd "$FM1_BASE"; rm -rf pumpapp; cp -r "$H/app" pumpapp; FM1B_EMU= PATH=/tmp/shim:$PATH python3 tools/build.py pumpapp --web > /tmp/web.txt 2>&1 || { tail -5 /tmp/web.txt; exit 1; }
cp pumpapp/build/emu/app.wasm "$H/site/app.wasm"
cd "$H/firmware"; cp /tmp/r$N.fwsc $F; grep -q " $F\$" SHA256SUMS || sha256sum $F >> SHA256SUMS
sha256sum --quiet -c SHA256SUMS && echo "sums ok"
