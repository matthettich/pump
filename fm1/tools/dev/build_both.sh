#!/bin/bash
# The firmware (in FM1_BASE), and the one whose CPU field shows the longest block (diag.patch)
. "$(cd "$(dirname "$0")" && pwd)/env.sh"; H=$(cd "$(dirname "$0")/../.." && pwd); bad=0; B=${FM1_BASE:-/home/claude/ref/fm1-base}
[ "$1" = one ] && set -- "$B" || set -- "$B" /home/claude/ref/fm1-diag       # (one: without the second)
for p; do
  d=$(basename "$p"); cd "$p" || exit 1; rm -f pumpapp/build/pump.fwsc; rm -rf pumpapp; cp -r "$H/app" pumpapp; python3 tools/build.py pumpapp > /tmp/build-$d.txt 2>&1 || { bad=1; echo "$d: the build failed"; tail -5 /tmp/build-$d.txt; }
  grep -E 'FAIL|image|error|failed' /tmp/build-$d.txt
done; exit $bad
