#!/bin/bash
# Every check; each one's findings, and a status that is 0 only if all went well.
export FM1_BASE=${FM1_BASE:-/home/claude/ref/fm1-base}; H=$(cd "$(dirname "$0")/../.." && pwd); D=$H/tools/dev; bad=0; O=/tmp/checks; mkdir -p $O /tmp/out
no() { echo "FAILED: $1"; bad=1; }
cd "$H/tools/check"
for t in seq play mod grow fuzz shed punch two; do
  rm -f $O/$t; gcc -O1 -g -w -fsanitize=address,undefined -DPLAT_HOST -I"$FM1_BASE/include" $t.c ../../app/zip_frames.c -o $O/$t -lm || { no "$t doesn't build"; continue; }
  timeout 300 $O/$t > $O/$t.txt 2>&1 || no "$t ($?)"
  grep -v fastmath $O/$t.txt | grep -E "clock out|FAIL|not finite|runtime|Address|error"; if grep -v fastmath $O/$t.txt | grep -qE "FAIL|runtime error|AddressSanitizer"; then no $t; fi
done
gcc -O2 -w -DPLAT_HOST -I"$FM1_BASE/include" share.c ../../app/zip_frames.c -o $O/share -lm && $O/share > $O/share.txt || { no "shared memory"; cat $O/share.txt; }
gcc -O2 -w -DPLAT_HOST -I"$FM1_BASE/include" tracks.c ../../app/zip_frames.c -o $O/tracks -lm && $O/tracks > $O/tracks.txt || { no "two tracks at once"; grep FAIL $O/tracks.txt; }
gcc -O2 -w -DPLAT_HOST -I"$FM1_BASE/include" bass.c ../../app/zip_frames.c -o $O/bass -lm && $O/bass > $O/bass.txt || { no "the bass"; cat $O/bass.txt; }
gcc -O2 -w -DPLAT_HOST -I"$FM1_BASE/include" low.c ../../app/zip_frames.c -o $O/low -lm && $O/low > $O/low.txt || { no "the low end"; cat $O/low.txt; }
gcc -O2 -w -DPLAT_HOST -I"$FM1_BASE/include" kitlev.c ../../app/zip_frames.c -o $O/kitlev -lm && $O/kitlev > $O/kitlev.txt || { no "the kits' levels"; grep FAIL $O/kitlev.txt; }
gcc -O2 -w -DPLAT_HOST -I"$FM1_BASE/include" loud.c ../../app/zip_frames.c -o $O/loud -lm && $O/loud check > $O/loud.txt || no loudness; grep -E "==|FAIL" $O/loud.txt
cd "$H"
./run.sh > $O/run.txt 2>&1 || no "the simulator"; grep -cE '^ *ok' $O/run.txt; grep FAIL $O/run.txt && no "the simulator's checks"
./run.sh "$D/fz.txt" > $O/fz.txt 2>&1 || no "the simulator's wild turns"; tail -1 $O/fz.txt
cd "$FM1_BASE"; rm -rf pumpapp; cp -r "$H/app" pumpapp; FM1B_EMU="midi" PATH=/tmp/shim:$PATH python3 tools/build.py pumpapp --web > $O/web.txt 2>&1 || no "the web build"; grep -E "error|emu  " $O/web.txt
if [ -f pumpapp/build/emu/app.wasm ]; then cp pumpapp/build/emu/app.wasm /tmp/midi.wasm; bash "$D/run_e2e.sh" || no "the presets page"; else no "no app.wasm"; fi
[ $bad = 0 ] && echo "all well"; exit $bad
