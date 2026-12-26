cd /home/claude/pump/fm1/presets; python3 -m http.server 8123 >/dev/null 2>&1 & P1=$!; (cd /home/claude/matthettich/thunder-plus/beta && exec python3 -m http.server 8124 >/dev/null 2>&1) & P2=$!; sleep 2
RENDER=web_render timeout 200 node /home/claude/pump/fm1/tools/dev/e2e.js > /tmp/e2e.txt 2>&1; S=$?; kill $P1 $P2; cut -c1-900 /tmp/e2e.txt; exit $S
