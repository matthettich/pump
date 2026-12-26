# every check; ends with ALL OK, or 1
export FM1_BASE=/home/claude/ref/fm1-base; H=/home/claude/pump/fm1; bad=0; cd $H/tools/check || exit 1
for t in seq play fuzz shed; do
  rm -f /tmp/$t.t; gcc -O1 -g -w -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include $t.c ../../app/zip_frames.c -o /tmp/$t.t -lm && timeout 280 /tmp/$t.t > /tmp/$t.txt 2>&1 || { bad=1; echo "FAILED $t"; }
  grep -E "FAIL|clock out|not finite|Address" /tmp/$t.txt
done
cd $H; ./run.sh > /tmp/o.txt 2>&1 || { bad=1; echo "FAILED run.sh"; }; grep FAIL /tmp/o.txt; echo "$(grep -cE '^ *ok' /tmp/o.txt) ok in the simulator"
cd $FM1_BASE; rm -rf pumpapp; cp -r $H/app pumpapp; FM1B_EMU=midi PATH=/tmp/shim:$PATH python3 tools/build.py pumpapp --web > /tmp/web.txt 2>&1 && cp pumpapp/build/emu/app.wasm /tmp/midi.wasm && bash $H/tools/dev/run_e2e.sh || { bad=1; echo "FAILED the presets page"; }
[ $bad = 0 ] && echo ALL OK; exit $bad
