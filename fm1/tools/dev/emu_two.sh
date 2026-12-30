# emu_two.sh: the longest block with the second track beside each engine, a new beat and bass line under them: none, OPL with 4 notes, ACID. After build_both.sh.
# GLOSS as the second track (r75), a run of its own: TWOS="gloss:19 gloss:14 gloss:16" (its preset: HARP PLUCK, HYPER CHORD, GLASS KEYS; ALGORITHM to the left from OFF is GLOSS, and a knob turns a click in 8 ms: 58 would not be there in time), beside the engines it plays beside
# (ORBIT, WOB, and OPL's ORGAN and an ACID line, which only these runs have).
# PUNCH as for emu_drums.sh; FXON=1: the delay and the reverb too; TWOS="none opl:17 acid:3" (its SOUND: 17 is ORGAN, 18 plays one note only); ENGS picks some of the rows. V=-v: when, in blocks before the end
export FW=/home/claude/ref/fm1-diag/pumpapp/build/pump.fwsc MHZ=245; DEV=$(cd "$(dirname "$0")" && pwd)
H="${PUNCH:+,3480:FX}"; for q in $PUNCH; do H="$H,3500:$q@100"; done
c(){ o=""; t=3500; for q in "$@"; do for n in $q; do o="$o $n:$t"; done; t=$((t+400)); done; echo $o; }
C4="$(c '30 34 37 3C' '32 35 39 3E' '35 39 3C 41')"; C6="$(c '30 34 37 3C 40 43' '32 35 39 3E 42 45' '30 34 37 3C 40 43')"
for s in ${TWOS:-none opl:17 acid:3}; do
  K="1150:FX,1190:FX^"; [ -n "$FXON" ] && K="$K,1250:e5:+40"; K="$K,1650:SEL,1690:SEL^"; [ -n "$FXON" ] && K="$K,1750:e5:+40"
  K="$K,2050:GLO,2080:GLO^,2130:SEQ,2160:SEQ^,2210:SEQ,2240:SEQ^"; [ ${s%%:*} = gloss ] && K="$K,2260:e1:-1,2290:e2:+${s#*:}"; [ $s != none ] && [ ${s%%:*} != gloss ] && K="$K,2300:e2:+${s#*:}"; K="$K,2450:HOME,2480:HOME^"
  K="$K,2600:SEQ,2630:SEQ^,2643:SEQ,2668:SEQ^,2680:SEQ,2710:SEQ^,2760:SEL,2790:SEL^,2840:SEL,2870:SEL^,2920:SEL,2950:SEL^,3000:e2:+1,3050:D#4@100,3100:D#4^,3150:e2:+1,3250:PLAY,3290:PLAY^${SOUND:+,3310:HOME,3340:HOME^}"
  t=3495; T=""; [ $s != none ] && for q in "3C 40 43 47" "3E 41 45 48" "3C 40 43 47"; do for n in $q; do T="$T,$t:m91${n}64"; [ ${s%%:*} != opl ] && break; done; t=$((t+400)); done
  for e in "a_shim -74 4" "b_bell -65 4" "c_bowed +26 6" "d_pad -87 6" "e_hyper -11 6" "f_fizz -2 6" "g_orbit +1 6" "h_wob +40 6" "i_organ -47 4" "j_acid -61 4"; do set -- $e; case " ${ENGS:-$1} " in *" $1 "*) ;; *) continue;; esac
    case "${s%%:*} $1" in gloss\ [g-j]_*) ;; gloss\ *) continue;; *\ [ij]_*) [ -z "$ENGS" ] && continue;; esac      # (GLOSS: only beside those; these two rows: only beside GLOSS, unless asked for)
    N=${s%%:*}; [ $N = gloss ] && N=${s/:/}; C=$C6; [ $3 = 4 ] && C=$C4; echo "${N}_$1|e6:$2|$K$T$H|$C|${MS:-5000}"; done
done > /tmp/jobs2; [ -n "$LIST" ] && { cat /tmp/jobs2; exit; }
rm -f /tmp/emu/r/*.*; set -o pipefail
timeout 590 xargs -P2 -d '\n' -I{} bash "$DEV/emu_one.sh" {} < /tmp/jobs2 > /tmp/jobs2.out; bad=$?; grep -v 'Halves":0' /tmp/jobs2.out; [ $bad = 0 ] || { echo "the emulator failed"; exit 1; }
python3 "$DEV/ring.py" $V /tmp/emu/r/*.ram
