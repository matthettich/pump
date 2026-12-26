#!/bin/bash
# The firmware, and the one whose CPU field shows the longest block (diag.patch)
. /home/claude/tc/env.sh; H=$(cd "$(dirname "$0")/../.." && pwd); bad=0
for d in fm1-base fm1-diag; do
  cd /home/claude/ref/$d || exit 1; rm -rf pumpapp; cp -r "$H/app" pumpapp; python3 tools/build.py pumpapp > /tmp/build-$d.txt 2>&1 || { bad=1; echo "$d: the build failed"; tail -5 /tmp/build-$d.txt; }
  grep -E 'FAIL|image|error|failed' /tmp/build-$d.txt
done; exit $bad
