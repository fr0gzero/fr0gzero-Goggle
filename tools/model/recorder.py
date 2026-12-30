"""Stands in for the recorder: does what gogglecmd asks, with the files the real one leaves. argument: seconds it takes to close a recording"""
import sys,time,os
close=float(sys.argv[1]) if len(sys.argv)>1 else .3; L='/tmp/bench/chips.log'; pos=0; now='/tmp/now_recording'
if os.path.exists(now): os.unlink(now)
t0=time.time()
while time.time()-t0<120:
    try:
        if os.path.getsize(L)<pos: pos=0
        with open(L) as f: f.seek(pos); d=f.read(); pos=f.tell()
    except OSError: d=''
    for l in d.splitlines():
        if 'gogglecmd -rec start' in l: open('/tmp/record.dat','w').write('1'); open(now,'w').write('x')
        elif 'chkfixsd.sh' in l: open('/tmp/fsck.log','w').write('fsck result: 0\n'); open('/tmp/fsck.result','w').write('0')   # the card check at every power-on
        elif 'gogglecmd -rec stop' in l and os.path.exists(now): time.sleep(.05+close); open('/tmp/record.dat','w').write('0'); os.unlink(now)
    time.sleep(.05)
