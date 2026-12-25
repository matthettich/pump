. /home/claude/tc/env.sh
for d in fm1-base fm1-diag; do cd /home/claude/ref/$d; rm -rf pumpapp; cp -r /home/claude/pump/fm1/app pumpapp; python3 tools/build.py pumpapp 2>&1 | grep -E 'FAIL|image|error|failed'; done
