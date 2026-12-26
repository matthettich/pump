IFS='|' read n turn pre notes ms <<< "$1"; k="900:pot:512"; [ -n "$turn" ] && k="$k,1000:$turn"; [ -n "$pre" ] && k="$k,$pre"
for x in $notes; do IFS=: read nn at <<< "$x"; k="$k,$at:m90${nn}64"; done
cd /tmp/emu/r || exit 1; rm -f $n.json; FM1_STRICT=1 FM1_BENCH_KEYS="$k" FM1_BENCH_JSON=$n.json FM1_BENCH_PANEL=$n.ppm FM1_BENCH_WAV=$n.raw timeout 540 /home/claude/ref/fm1-emu/target/release/fm1-live --fwsc $FW --mhz ${MHZ:-245} --bench $ms > $n.log 2>&1 && [ -s $n.json ] || { echo "$n FAILED: /tmp/emu/r/$n.log"; exit 1; }
echo "$n $(grep -o 'starvedHalves.*' $n.json)"
