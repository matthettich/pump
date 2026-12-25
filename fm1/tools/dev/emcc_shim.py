#!/usr/bin/env python3
# emcc's arguments -> zig's clang for wasm32-wasi (enough for fm1-base's --web build)
import re,sys,subprocess
z='/tmp/zig/ziglang/zig'; a=sys.argv[1:]
if '--version' in a: print('zig cc shim'); sys.exit(0)
link='-c' not in a; o=[x for x in a if not (x.startswith('-s') and x[2:3].isupper()) and x!='--no-entry']
if link:
    ex=sorted(set(re.findall(r'^[A-Za-z][^\n;=]*\b(web_[a-z0-9_]+)\(',re.sub(r'(?m)^static.*$','',open('/home/claude/ref/fm1-base/web/emu/emu_web.c').read()),re.M)))
    o+=['-mexec-model=reactor','-Wl,--initial-memory=33554432','-Wl,-z,stack-size=1048576','-lm','-rdynamic']+['-Wl,--export-if-defined='+n for n in ex]
sys.exit(subprocess.run([z,'cc','--target=wasm32-wasi','-fno-sanitize=undefined',*o]).returncode)
