"""After a run: how long the picture was off at start-up and after each model change on the radio (ms)"""
ev=[]
for l in open('/tmp/bench/chips.log'):
    a,b=l.split(None,1); ev.append((float(a),b.strip()))
import re
T=[]; day=None
for l in open('run.txt'):
    m=re.match(r'\S+ (\d+):(\d+):([\d.]+) .*?(radio model .*|HDZero: \w+|OLED: Display \w+|DIED.*|recording closed.*|dvr_cmd: .*|no response.*)',l)
    if m: T.append((int(m[1])*3600+int(m[2])*60+float(m[3]),m[4]))
# both clocks share the first "OLED: Display off" / a3 80
off=[t for t,e in ev if e=='i2c2 64 a3 80']; o2=[t for t,e in T if e.endswith('off')]
sh=(o2[0]*1000-off[0]) if off and o2 else 0
A=sorted([(t,e) for t,e in ev if e.startswith('PICTURE')]+[(t*1000-sh,e) for t,e in T])
t0=0; first=True
for t,e in A:
    if e.startswith('radio'): t0=t; print(e)
    else: print('   +%6.0f %s'%(t-t0,e))
