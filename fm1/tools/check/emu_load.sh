# One timed run in fm1-emu's fm1-live: FM1_LIVE=<fm1-live> FW=<absolute .fwsc> bash emu_load.sh 'name|e6:-16|24 30 37 3C|2600'
# (name | detents of PRESET | notes, hex | ms). The panel, sound and log go to /tmp/emu/r; the panel's CPU is the load.
IFS='|' read n turn notes ms <<< "$1"; L=${FM1_LIVE:-fm1-live}; k="900:pot:512"
[ -n "$turn" ] && k="$k,1000:$turn"
for x in $notes; do k="$k,1500:m90${x}64"; done
mkdir -p /tmp/emu/r; cd /tmp/emu/r; rm -f "$n".json; FM1_STRICT=1 FM1_BENCH_KEYS="$k" FM1_BENCH_JSON=$n.json FM1_BENCH_PANEL=$n.ppm FM1_BENCH_WAV=$n.raw timeout 540 $L --fwsc "$FW" --mhz 360 --bench $ms > $n.log 2>&1 && [ -s "$n.json" ] || { echo "$n: the emulator failed, see /tmp/emu/r/$n.log"; exit 1; }
echo "$n $(cat $n.json | tr -d '\n' | cut -c1-300)"
