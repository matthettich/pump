#!/bin/bash
# emu_one.sh "name|preset turns|keys|notes, hex:ms|ms", FW=<.fwsc>: one run in fm1-emu; the panel, sound and log go to /tmp/emu/r
IFS='|' read n turn pre notes ms <<< "$1"; k="900:pot:512"; [ -n "$turn" ] && k="$k,1000:$turn"; [ -n "$pre" ] && k="$k,$pre"
for x in $notes; do IFS=: read nn at <<< "$x"; k="$k,$at:m90${nn}64"; done
mkdir -p /tmp/emu/r; cd /tmp/emu/r; rm -f "$n".json
FM1_STRICT=1 FM1_BENCH_KEYS="$k" FM1_BENCH_JSON=$n.json FM1_BENCH_PANEL=$n.ppm FM1_BENCH_WAV=$n.raw FM1_DUMPRAM=$n.ram timeout 540 ${FM1_LIVE:-/home/claude/ref/fm1-emu/target/release/fm1-live} --fwsc "$FW" --mhz ${MHZ:-245} --bench $ms > $n.log 2>&1 && [ -s $n.json ] || { echo "$n: the emulator failed, see /tmp/emu/r/$n.log"; exit 1; }
echo "$n $(grep -o 'starvedHalves.*' $n.json)"
