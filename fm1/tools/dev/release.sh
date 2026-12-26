# rel.sh N "table text" ; expects /tmp/rN.fwsc built from fm1/app, README edited, on branch fm1-next
set -e; N=$1; export FM1_BASE=/home/claude/ref/fm1-base; . /home/claude/tc/env.sh
cd $FM1_BASE; rm -rf pumpapp; cp -r /home/claude/pump/fm1/app pumpapp; FM1B_EMU= PATH=/tmp/shim:$PATH python3 tools/build.py pumpapp --web 2>&1 | grep -E "error|emu  .*wasm"; cp pumpapp/build/emu/app.wasm /home/claude/pump/fm1/site/app.wasm
cd /home/claude/pump/fm1; F=pump-fm1-r$N.fwsc; [ $N -le 18 ] && F=pump-fm1-5-engines-r$N.fwsc; 
if [ -e firmware/$F ]; then cmp /tmp/r$N.fwsc firmware/$F || { echo "$F is out already"; exit 1; }; else cp /tmp/r$N.fwsc firmware/$F; (cd firmware; sha256sum $F >> SHA256SUMS); fi
 cp /tmp/r$N.fwsc /home/claude/pump-fm1/pump.fwsc; cd firmware; sha256sum -c SHA256SUMS | grep -v OK || echo sums ok
