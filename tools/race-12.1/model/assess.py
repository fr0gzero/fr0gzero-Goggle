"""Check the model's observable outputs. No timing figures are target performance."""
from pathlib import Path
from collections import Counter
import configparser, re, struct, sys

def assess(dir):
    d=Path(dir)
    scenario=next(k for k in ['menu','noion','reject','dvr'] if d.name.startswith(k))
    def read(name):
        p=d/name
        return p.read_text(errors='replace') if p.exists() else ''
    def require(condition,reason):
        if not condition: errors.append(reason)
    errors=[]
    prefix=d.name.split('-')[0]
    print(prefix, read("hash.txt").split()[0])
    alive=read('AR/alive.txt')
    run=read('run.txt')
    show=read('AR/show.txt')
    version=alive.splitlines()[0]
    print(' ',version)
    require(re.search(r'fr0gOS [\w.]+ started',version),'missing boot marker')
    require(not read('AR/crash.txt') and not re.search(r'uncaught target|Segmentation fault|DIED|Aborted',run),'crash')
    require(re.search(r'HUD [1-9]\d*, game [1-9]',alive),'no live HUD/game heartbeat')
    if scenario != 'dvr': require('wheel CH10 radio' in show and 'selected CHAINSAW' in show,'no wheel selection')
    require('card 1' in alive and 'radio model 41 -> analog' in run and 'radio model 51 -> HDZero' in run, 'missing card or expected radio selection')
    ev=[]
    for line in read('chips.log').splitlines():
        raw,event=line.split(None,1)
        ev.append((float(raw),event))
    ev.sort(key=lambda e:e[0])
    base=next(e for _,e in ev if e.startswith('START '))
    sec,ns=struct.unpack('<II',bytes.fromhex(base.split(' ',1)[1]))
    t0=sec+ns/1e9
    radio=[((float(w[0])-t0)*1000,w[2]) for line in read('radio.log').splitlines() if (w:=line.split())[1]=='send']
    nack=Counter(' '.join(e.split()[1:3]) for t,e in ev if e.startswith('NACK '))
    print('  simulated NACKs:',dict(nack))
    require(not any(e.startswith('BAD ') for t,e in ev),'unexpected layer parameters')
    on=False
    video=True
    present=[]
    changes=[]
    for t,e in ev:
        if e.startswith('GLASS '):
            on=e.split()[1]=='1'
            changes.append((round(t),int(on)))
        elif e=='PICTURE OFF':
            require(not on, 'layer still enabled while display restarts')
            video=False
        elif e=='PICTURE ON':video=True
        elif e.startswith('PRESENT '):
            require(video, 'layer submission during display restart')
            present.append((t,int(e.split()[1],16),int(e.split()[2],16)))
    require(video and any(e=='PICTURE ON' for _,e in ev),'no simulated video')
    print('  layer changes (ms,enabled):',changes[:10])
    if scenario=='noion':
        require('DENY ION' in read('chips.log') and not present and "the game is on the HUD's picture" in show,'missing ION fallback')
    else:
        require(len([e for t,e in ev if e=='ION ALLOC'])==3,'expected 3 allocations')
        require('display layer of its own' in show,'layer did not initialize')
        require(len(present)>80,'insufficient layer frames')
        print('  layer submissions:',len(present),'buffers:',dict(Counter(b for _,b,_ in present)))
        require(all(b==1+i%3 for i,(_,b,_) in enumerate(present)),'unexpected triple-buffer order')
        require(any(code for _,_,code in present),'no frame-code layer during tracking')
    if scenario=='reject':
        require('REJECT LAYER' in read('chips.log') and 'display layer was refused' in show and len(present)==119 and not on,'no recovery after refusal')
    if scenario in ('menu','dvr'):
        require('recording=1, cmd=1' in run,'simulated recorder did not start')
        closed=re.search(r'recording closed after (\d+) ms',run)
        require(closed and (1100 if scenario=='dvr' else 300)<=int(closed[1])<3000,'missing or premature recorder close')
        if closed:print('  simulated close wait:',closed[1],'ms')
    if scenario in ('menu','reject','noion'):
        motion=read('AR/motion.txt').strip().splitlines()
        require(len(motion)>28 and motion[-1]=='MOTION END' and motion[0].split()[:2]==['MOTION',str(len(motion)-2)],'no complete disarm trace')
        if motion:print('  motion rows:',len(motion)-2)
        if '12.' in version:
            rows=read('AR/radio.txt').strip().splitlines()
            require(len(rows)>3 and rows[-1]=='RF END' and int(rows[0].split()[2])==len(rows)-2,'missing RF report')
            require(all(len(r.split())==17 for r in rows[1:-1]),'bad RF row')
            require(bool(read('copy.state')),'no flight heartbeat')
    if scenario=='menu':
        require('radio model 61 -> analog' in run,'missing 6-1')
        config=configparser.ConfigParser()
        config.read_string(read('theme.ini'))
        require(config.get('game','skill',fallback='')=='2','right-stick change to skill did not persist')
        start=next(t for t,n in radio if n=='right')+1600
        end=next(t for t,n in radio if n=='arm')
        masked=sum(start<t<end for t,b,c in present)
        print('  submissions during confirmed menu interval:',masked)
        require(any(start-1900<t<start-650 for t,b,c in present),'no live overlay before menu')
        require(any(end<t<end+2500 for t,b,c in present),'overlay did not resume after simulated arm')
        require(masked==0,'layer still active during settings panel')
    print(' ', 'FAIL: '+', '.join(sorted(set(errors))) if errors else 'PASS')
    return not errors

if __name__=='__main__':
    status=[assess(name) for name in sys.argv[1:]]
    sys.exit(0 if status and all(status) else 1)
