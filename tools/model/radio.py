"""The Pocket and its ELRS backpack as the goggles hear them: a list of 'seconds model' on the command line"""
import socket,sys,time,os,threading
def crc(b):
    c=0
    for a in b:
        c^=a
        for _ in range(8): c=((c<<1)^0xD5)&255 if c&0x80 else (c<<1)&255
    return c
def msp(fn,p): h=bytes([0,fn&255,fn>>8,len(p)&255,len(p)>>8])+p; return b'$X<'+h+bytes([crc(h)])
S='/tmp/bench/uart3.sock'
if os.path.exists(S): os.unlink(S)
s=socket.socket(socket.AF_UNIX); s.bind(S); s.listen(1); c,_=s.accept(); t0=time.monotonic()
threading.Thread(target=lambda:[None for _ in iter(lambda:c.recv(512),b'')],daemon=True).start()
plan=[(float(a.split(':')[0]),a.split(':')[1]) for a in sys.argv[1:]]   # second:model, second:rec1 (start recording), second:rec0
m=None
log=open('/tmp/bench/radio.log','w')
while True:
    t=time.monotonic()-t0
    while plan and t>=plan[0][0]:
        w=plan.pop(0)[1]
        if w[:3]=='rec': c.sendall(msp(0x305,bytes([int(w[3]),0,0]))); continue
        m=int(w); print('%.1f model %d'%(time.clock_gettime(time.CLOCK_MONOTONIC),m),file=log,flush=True)
    try:
        if m is not None: c.sendall(msp(0x11,bytes([0xC8,4,0x0C,0xF3,m,0])))
    except OSError: break
    time.sleep(.25)
