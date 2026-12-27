#!/bin/bash
# emu_misses.sh NAME APP: the flash cache's misses in a chord's blocks, drums and two punch-ins on: BELL SPRING, SHIMMER CLUSTER, SOFT ZIPPER PAD, BOWED STRING (APP: a folder like app/)
. "$(cd "$(dirname "$0")" && pwd)/env.sh"; case $1 in ""|*[!A-Za-z0-9_-]*) echo "NAME: letters, digits, - and _"; exit 1;; esac; mkdir -p /tmp/v; W=/tmp/v/w_$1
if [ -n "$2" ]; then
  A=$(cd "$2" && pwd) || exit 1; cd /home/claude/ref/fm1-diag || exit 1
  rm -rf pumpapp; cp -r "$A" pumpapp || exit 1; python3 tools/build.py pumpapp > "/tmp/v/$1.txt" 2>&1 || { tail -3 "/tmp/v/$1.txt"; exit 1; }
  rm -f "/tmp/v/$1.fwsc"; cp pumpapp/build/pump.fwsc "/tmp/v/$1.fwsc" || exit 1
fi
rm -rf "$W"; mkdir -p "$W/work" || exit 1
D="1150:SEQ,1190:SEQ^,1205:SEQ,1235:SEQ^,1250:SEQ,1290:SEQ^,1350:SEL,1390:SEL^,1450:SEL,1490:SEL^,1550:SEL,1590:SEL^,1650:e2:+1,1700:D#4@100,1750:D#4^,1800:e2:+1,1900:PLAY,1940:PLAY^,2580:FX,2600:F3@100,2600:D5@100"
for q in "bell -65 30.34.37.3C" "shim -74 30.34.37.3C" "pad -87 30.34.37.3C.40.43" "bow +26 30.34.37.3C.40.43"; do set -- $1 $q; k="900:pot:512,1000:e6:$3,$D"; for n in ${4//./ }; do k="$k,2606:m90${n}64"; done; echo "$2|$k"; done | (cd $W; xargs -P2 -d '\n' -I{} bash -c 'IFS="|" read n k <<< "{}"; FM1_STRICT=1 FM1_TPROF='$W'/$n.prof,2600,2640 FM1_BENCH_KEYS="$k" /home/claude/ref/fm1-emu/target/release/fm1-live --fwsc /tmp/v/'$1'.fwsc --mhz 245 --shot 2700 > $n.log 2>&1') || { echo "the emulator failed, see $W"; exit 1; }
for n in bell shim pad bow; do [ -s $W/$n.prof ] || { echo "no $W/$n.prof"; exit 1; }; done
echo "$1 $(grep -o 'image [0-9]*' /tmp/v/$1.txt 2>/dev/null | tail -1) $(grep -o 'free [0-9]*' /tmp/v/$1.txt 2>/dev/null| tail -1) $(for n in bell shim pad bow; do awk -v n=$n '/^m/{s+=$3} END{printf "%s %d  ",n,s}' $W/$n.prof; done)"
