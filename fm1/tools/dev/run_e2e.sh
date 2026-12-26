#!/bin/bash
# The presets page against the firmware (/tmp/midi.wasm) and Thunder Plus; its status is e2e.js's
export THUNDER=${THUNDER:-/home/claude/matthettich/thunder-plus}; D=$(cd "$(dirname "$0")" && pwd); cd "$D/../../presets"
python3 -m http.server 8123 >/dev/null 2>&1 & P1=$!; (cd "$THUNDER/beta" && exec python3 -m http.server 8124 >/dev/null 2>&1) & P2=$!
trap 'kill $P1 $P2 2>/dev/null' EXIT; sleep 2
kill -0 $P1 && kill -0 $P2 || { echo "port 8123 or 8124 is taken, or there is no Thunder Plus at $THUNDER"; exit 1; }
RENDER=web_render timeout 200 node "$D/e2e.js" > /tmp/e2e.txt 2>&1; s=$?
grep -v "agent-proxy\|accounts.google\|officially\|Allowed domains\|README" /tmp/e2e.txt | cut -c1-900; exit $s
