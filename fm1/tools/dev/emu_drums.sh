export FW=/home/claude/ref/fm1-diag/pumpapp/build/pump.fwsc MHZ=245; . "$(cd "$(dirname "$0")" && pwd)/env.sh"; DEV=$(cd "$(dirname "$0")" && pwd); bash "$DEV/build_both.sh" || exit 1; rm -f /tmp/emu/r/*.*
c(){ o=""; t=2600; for q in "$@"; do for n in $q; do o="$o $n:$t"; done; t=$((t+400)); done; echo $o; }
H="${PUNCH:+,2580:FX}"; for q in $PUNCH; do H="$H,2600:$q@100"; done         # (PUNCH="F3 G3": punch-ins held down from the first chord on)
C4="$(c '30 34 37 3C' '32 35 39 3E' '35 39 3C 41')"; C6="$(c '30 34 37 3C 40 43' '32 35 39 3E 42 45' '30 34 37 3C 40 43')"
D="1150:SEQ,1190:SEQ^,1205:SEQ,1235:SEQ^,1250:SEQ,1290:SEQ^,1350:SEL,1390:SEL^,1450:SEL,1490:SEL^,1550:SEL,1590:SEL^,1650:e2:+1,1700:D#4@100,1750:D#4^,1800:e2:+1,1900:PLAY,1940:PLAY^$H"
FXD="1150:FX,1190:FX^,1250:e5:+40,1650:SEL,1690:SEL^,1750:e5:+40,2100:SEQ,2140:SEQ^,2155:SEQ,2185:SEQ^,2200:SEQ,2240:SEQ^,2260:SEL,2290:SEL^,2320:SEL,2350:SEL^,2380:SEL,2410:SEL^,2420:e2:+1,2440:D#4@100,2480:D#4^,2500:e2:+1,2540:PLAY,2580:PLAY^$H"
printf '%s\n' "a_shim|e6:-74|$D|$C4|4200" "b_bowed|e6:+26|$D|$C6|4200" "c_bell|e6:-65|$D|$C4|4200" "d_pad|e6:-87|$D|$C6|4200" "e_shim_fx|e6:-74|$FXD|$C4|4200" "f_pad_fx|e6:-87|$FXD|$C6|4200" "g_hyper|e6:-11|$D|$C6|4200" "h_glass|e6:-9|$D|$C6|4200" "i_robot|e6:-14|$D|$C6|4200" "j_harp|e6:-6|$D|$C6|4200" "k_fizz|e6:-2|$D|$C6|4200" "l_hyper_fx|e6:-11|$FXD|$C6|4200" | timeout 540 xargs -P2 -d '\n' -I{} bash "$DEV/emu_one.sh" {} || { echo "the emulator failed"; exit 1; }
python3 -c "
from PIL import Image
o=Image.new('RGB',(1500,240));import glob
for i,f in enumerate(sorted(glob.glob('/tmp/emu/r/*.ppm'))): o.paste(Image.open(f).crop((370,475,850,525)),((i%3)*495,(i//3)*60))
o.save('/tmp/emu/s2.png')"
