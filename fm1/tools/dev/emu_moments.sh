# emu_moments.sh TREE: six punch-ins on the two heaviest sounds, the chords at six moments (needs env as emu_drums.sh; panels in /tmp/emu/r). TREE holds fm1/
cd "$1/fm1" || exit 1; bash tools/dev/build_both.sh >/dev/null || exit 1; export FW=/home/claude/ref/fm1-diag/pumpapp/build/pump.fwsc MHZ=245; rm -f /tmp/emu/r/*.*
H=",2580:FX"; for q in F3 G3 A3 D4 B3 D5; do H="$H,2600:$q@100"; done
D="1150:SEQ,1190:SEQ^,1205:SEQ,1235:SEQ^,1250:SEQ,1290:SEQ^,1350:SEL,1390:SEL^,1450:SEL,1490:SEL^,1550:SEL,1590:SEL^,1650:e2:+1,1700:D#4@100,1750:D#4^,1800:e2:+1,1900:PLAY,1940:PLAY^$H"
for d in 0 7 14 21 28 35; do for p in "bell -65" "shim -74"; do set -- $p; o=""; t=$((2600+d)); for q in '30 34 37 3C' '32 35 39 3E' '35 39 3C 41'; do for n in $q; do o="$o $n:$t"; done; t=$((t+400)); done; echo "$1$d|e6:$2|$D|$o|4000"; done; done > /tmp/jobs
xargs -P2 -d '\n' -I{} bash tools/dev/emu_one.sh {} < /tmp/jobs >/dev/null
