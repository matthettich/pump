#!/bin/bash
# emu_prof.sh "name|preset turns|keys|notes" FROM TO: where both cores' time goes between two moments (ms), by function. A line as emu_two.sh makes them (LIST=1 prints its lines instead of running them)
IFS='|' read n turn pre notes _ <<< "$1"; . "$(cd "$(dirname "$0")" && pwd)/env.sh"; k="900:pot:512"; [ -n "$turn" ] && k="$k,1000:$turn"; [ -n "$pre" ] && k="$k,$pre"
for x in $notes; do IFS=: read nn at <<< "$x"; k="$k,$at:m90${nn}64"; done
mkdir -p /tmp/v/prof && cd /tmp/v/prof || exit 1
FM1_STRICT=1 FM1_TPROF=$PWD/$n.prof,$2,$3 FM1_BENCH_KEYS="$k" /home/claude/ref/fm1-emu/target/release/fm1-live --fwsc /home/claude/ref/fm1-diag/pumpapp/build/pump.fwsc --mhz 245 --shot $(($3+60)) > $n.log 2>&1 || { tail -3 $n.log; exit 1; }
$JIELI_TOOLCHAIN/pi32v2/bin/nm /home/claude/ref/fm1-diag/pumpapp/build/pump.elf | grep -i ' [tT] ' | sort > $n.sym
python3 - $n $(($3-$2)) <<'P'
import sys,bisect
n,ms=sys.argv[1],int(sys.argv[2]); S=[(int(l.split()[0],16),l.split()[2]) for l in open(n+'.sym')]; A=[a for a,_ in S]; T={}
for l in open(n+'.prof'):
    c,a,v=l.split()[:3]; f=S[max(0,bisect.bisect_right(A,int(a,16))-1)][1]; T.setdefault(f,{}).setdefault(c,0); T[f][c]+=int(v)
tot=ms*245000/64
print(n,'% of the time: core 0, core 1, misses')
for f,d in sorted(T.items(),key=lambda x:-x[1].get('0',0)-x[1].get('1',0))[:16]: print('  %-18s %5.1f %5.1f %6d'%(f,100*d.get('0',0)/tot,100*d.get('1',0)/tot,d.get('m',0)))
P
