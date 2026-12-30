#!/bin/bash
# emu_store.sh OLD.fwsc OLD.elf NEW.fwsc NEW.elf: do two versions keep each other's saves? In fm1-emu: OLD saves, both load it; NEW saves
# (playing), both load that; then NEW's save with the power cut at each CUTS'th flash write: every object must load whole, as before
# or as after. Since r75 NEW's save has GLOSS as the second track, with a note: an OLD that doesn't know it (r74 and before) must start with
# the track off and keep its notes (TWO=0: don't look). (--flash holds the app too, and wins over --fwsc: so the store, 0xC8000 up, is put behind each version's own app.)
O=$(realpath "$1") OE=$(realpath "$2") N=$(realpath "$3") NE=$(realpath "$4") || exit 1; L=${FM1_LIVE:-/home/claude/ref/fm1-emu/target/release/fm1-live}; NM=${JIELI_TOOLCHAIN:-/home/claude/tc/tcx/toolchain}/pi32v2/bin/nm
W=/tmp/emu/st; rm -rf $W; mkdir -p $W; cd $W || exit 1; $NM -S "$OE" > o.nm; $NM -S "$NE" > n.nm; bad=0
run() { env FM1_STRICT=1 FM1_BENCH_KEYS="$4" FM1_DUMPRAM=$1.ram FM1_BENCH_JSON=$1.json ${6:+FM1_FLASH_CUT=$6} timeout 300 $L --fwsc $2 --flash $3 --mhz 245 --bench $5 > $1.log 2>&1; }
ok() { run "$@" || { echo "$1: the emulator failed, see $W/$1.log"; echo $1 >> failed; }; }        # (a run that is not cut has to end well)
splice() { python3 -c "import sys; a=bytearray(open(sys.argv[1],'rb').read()); a[0xC8000:]=open(sys.argv[2],'rb').read()[0xC8000:]; open(sys.argv[3],'wb').write(a)" "$@"; }
cat > c.py <<'P'
import sys   # c.py A.ram A.nm B.ram B.nm [C.ram]: the saved things as A and B hold them; with C (B's symbols): each as A's or as C's
def syms(f): return {p[3]: (int(p[0], 16) - 0x1c00000, int(p[1], 16)) for p in (l.split() for l in open(f)) if len(p) == 4}
a, b = open(sys.argv[1], 'rb').read(), open(sys.argv[3], 'rb').read(); sa, sb = syms(sys.argv[2]), syms(sys.argv[4]); c = open(sys.argv[5], 'rb').read() if len(sys.argv) > 5 else None; o = []
for n in ['dsp_pat', 'dsp_lock', 'dsp_pat2', 'dsp_lock2', 'dsp_drum', 'set', 'gr', 'dsp_mod']:
    x, y = a[sa[n][0]:][:sa[n][1]], b[sb[n][0]:][:sb[n][1]]
    o.append(n + (':same' if x == y else ':new' if c and y == c[sb[n][0]:][:sb[n][1]] else ':DIFFERENT'))
print(' '.join(o)); sys.exit(any('DIFF' in s for s in o))
P
K1="900:pot:512,1000:e6:-74,1150:SEQ,1190:SEQ^,1205:SEQ,1235:SEQ^,1250:SEQ,1290:SEQ^,1350:SEL,1390:SEL^,1450:SEL,1490:SEL^,1550:SEL,1590:SEL^,1650:e2:+1,1700:D#4@100,1750:D#4^,1800:e2:+1,2000:C4@100,2050:C4^,2100:E4@100,2150:E4^,2300:GLO,2340:GLO^,2400:e2:+9,2800:SAVE,2850:SAVE^"
K2="900:pot:512,1000:e6:+26,1150:SEQ,1190:SEQ^,1300:C4@100,1350:C4^,1400:G4@100,1450:G4^,1500:REC,1540:REC^,1600:PLAY,1640:PLAY^,1700:D4@100,1900:D4^,2100:F4@100,2300:F4^,2340:SEQ,2370:SEQ^,2390:e1:-1,2420:e2:+19,2460:A4@100,2540:A4^,2600:GLO,2640:GLO^,2700:e2:-5,3000:SAVE,3050:SAVE^"
B="900:pot:512"
ok o0 $O o0.bin "$B" 1500; ok n0 $N n0.bin "$B" 1500                    # each version's own flash
cp o0.bin s1o.bin; ok s1 $O s1o.bin "$K1" 5000; splice n0.bin s1o.bin s1n.bin
ok l1o $O s1o.bin "$B" 2500 & ok l1n $N s1n.bin "$B" 2500 & wait
r=$(python3 c.py l1o.ram o.nm l1n.ram n.nm) || bad=1; echo "the old one's save, in both:  $r"
python3 c.py n0.ram n.nm l1n.ram n.nm > /dev/null && { echo "  (nothing was saved: the keys no longer do what this script thinks)"; bad=1; }
cp s1n.bin s2n.bin; ok s2 $N s2n.bin "$K2" 6000; splice o0.bin s2n.bin s2o.bin; echo "  the new one's save while it plays: late blocks $(grep -o 'starvedHalves[^}]*' s2.json | tr -dc 0-9), $(grep -o 'flash: .*' s2.log)"
ok l2o $O s2o.bin "$B" 2500 & ok l2n $N s2n.bin "$B" 2500 & wait
r=$(python3 c.py l2o.ram o.nm l2n.ram n.nm) || bad=1; echo "the new one's save, in both:  $r"
[ "${TWO:-1}" = 1 ] && { python3 - <<'P' || bad=1
def two(ram, nm):        # the second track's settings as loaded: eng1, preset, level, mute, fx, ch
    at = [int(l.split()[0], 16) - 0x1c00000 for l in open(nm) if l.split()[-1:] == ['two'] and len(l.split()) == 4][0]; return list(open(ram, 'rb').read()[at:at + 6])
o, n = two('l2o.ram', 'o.nm'), two('l2n.ram', 'n.nm'); old = o[0] != 8
print("  the second track after it: the old one's", o, "the new one's", n, "(GLOSS is 8; an old one that doesn't know it: off, level 80, channel 2)")
raise SystemExit(not (n[0] == 8 and n[1] == 19 and (o == n or o == [0, 0, 80, 0, 1, 2])))
P
}
python3 c.py l1n.ram n.nm l2n.ram n.nm > /dev/null && { echo "  (the second save changed nothing: the keys no longer do what this script thinks)"; bad=1; }
one() { cp s1n.bin k$1.bin; run k$1 $N k$1.bin "$K2" 6000 $1; ok kl$1 $N k$1.bin "$B" 2500; python3 c.py l1n.ram n.nm kl$1.ram n.nm l2n.ram > k$1.txt || echo "cut at $1: $(cat k$1.txt)" >> cutbad.txt; }
for n in ${CUTS:-1 2 3 5 7 9 11 13 15 17 19 21 23 25 27 29 31 33 35 37 38}; do one $n & [ $(jobs -r | wc -l) -ge 4 ] && wait -n; done; wait
[ -s cutbad.txt ] && { cat cutbad.txt; bad=1; } || echo "power cuts: every object whole, as before or as after ($(cat k*.txt | grep -c new) of $(ls k*.txt | wc -l) cuts left something new)"
grep -q new k*.txt || { echo "  (no cut left anything new: were they cut at all?)"; bad=1; }; [ -s failed ] && bad=1
exit $bad
