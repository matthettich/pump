#!/usr/bin/env python3
# ring.py DUMP HALVES...: every block's time in a run of emu_one.sh (diag.patch keeps the last 512: 3 s): the longest, how many over 97 %, and with -v when
import sys,subprocess,os
E='/home/claude/ref/fm1-diag/pumpapp/build/pump.elf'; nm=os.environ.get('JIELI_TOOLCHAIN','/home/claude/tc/tcx/toolchain')+'/pi32v2/bin/nm'
sy={l.split()[-1]:int(l.split()[0],16) for l in subprocess.run([nm,E],capture_output=True,text=True).stdout.splitlines() if len(l.split())==3}
v='-v' in sys.argv
for f in [a for a in sys.argv[1:] if a!='-v']:
    d=open(f,'rb').read(); a=(sy['fm1b_ring']&0xFFFFF); h=(sy['fm1b_dbg']&0xFFFFF)+4; n=int.from_bytes(d[h:h+4],'little')
    u=int.from_bytes(d[h+24:h+28],'little'); r=[d[a+((n-511+i)&511)] for i in range(512)]; s=sorted(r)
    print('%-14s longest %3d  95 of 100 under %3d  over 97: %d  screens %d'%(os.path.basename(f)[:-4],s[-1],s[486],sum(x>97 for x in r),u)+('  '+' '.join('%d:%d'%(i-511,x) for i,x in enumerate(r) if x>90) if v else ''))
