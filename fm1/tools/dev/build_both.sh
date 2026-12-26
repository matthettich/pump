. /home/claude/tc/env.sh; bad=0
for d in fm1-base fm1-diag; do cd /home/claude/ref/$d; rm -rf pumpapp; cp -r /home/claude/pump/fm1/app pumpapp; python3 tools/build.py pumpapp > /tmp/$d.txt 2>&1 || bad=1; grep -E 'FAIL|image|error|failed' /tmp/$d.txt; done; exit $bad
