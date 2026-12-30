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
def frame(kind,payload):
    msg=bytes([kind])+payload
    return msp(0x11,bytes([0xC8,len(msg)+1])+msg+bytes([crc(msg)]))
def sticks(channels):
    raw=sum(v<<(11*i) for i,v in enumerate(channels))
    return frame(0x16,raw.to_bytes(22,'little'))
def telemetry(m,armed,roll):
    name=('%d-%d'%(m//10,m%10)).encode().ljust(6,b' ')
    fc=bytes([100,0,200 if roll>1500 else 100,100,1 if armed else 0,0,0,0,0,0,10,0,0,1,154,0])+bytes(8)
    return frame(0x0C,bytes([0xF2])+name)+frame(0x0C,bytes([0xF1])+fc)
channels=[992,992,172,992]+[172]*12
channels[9]=1812
last=-1
armed=False
send_controls=any(w in ['right','centre','arm','disarm','wheelL','wheelR','up','down'] for t,w in plan)
log=open('/tmp/bench/radio.log','w')
while True:
    t=time.monotonic()-t0
    while plan and t>=plan[0][0]:
        w=plan.pop(0)[1]
        print('%.6f send %s'%(time.monotonic(),w),file=log,flush=True)
        if w[:3]=='rec': c.sendall(msp(0x305,bytes([int(w[3]),0,0]))); continue
        if w in ['right','centre','up','down']:
            channels[0]=1812 if w=='right' else 992
            channels[1]=1812 if w=='up' else 172 if w=='down' else 992
            continue
        if w in ['arm','disarm']:
            armed=w=='arm'
            channels[4]=1812 if armed else 172
            continue
        if w in ['wheelL','wheelR']:
            channels[9]=172 if w=='wheelL' else 1812
            continue
        m=int(w); print('%.1f model %d'%(time.clock_gettime(time.CLOCK_MONOTONIC),m),file=log,flush=True)
    try:
        if m is not None and t-last>=0.22:
            c.sendall(frame(0x0C,bytes([0xF3,m])))
            if send_controls:c.sendall(telemetry(m,armed,channels[0]))
            last=t
        if m is not None and send_controls:c.sendall(sticks(channels))
    except OSError: break
    time.sleep(.04 if send_controls else .25)
