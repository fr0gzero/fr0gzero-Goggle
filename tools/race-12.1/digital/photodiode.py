"""Process one captured optical transition per trace. No device access.
CSV columns: trace,row,time_us,light plus an optional reference_us column.
Use a fixed analogue gain. The reference is the electrical trigger time."""
import csv,sys,statistics as st, math
from collections import defaultdict
def measure(pairs):
    if len(pairs)<50 or not all(math.isfinite(x) and math.isfinite(y) for x,y in pairs):
        raise ValueError('need at least 50 finite samples')
    diffs=[b[0]-a[0] for a,b in zip(pairs,pairs[1:])]
    if min(diffs)<=0:raise ValueError('unsorted timestamps')
    n=len(pairs)//8
    y=[v for t,v in pairs]
    low,high=st.median(y[:n]),st.median(y[-n:])
    swing=high-low
    if not swing or abs(swing)<=10*max(st.pstdev(y[:n]),st.pstdev(y[-n:])):
        raise ValueError('poor separation or unstable baselines')
    v=[(a-low)/swing for a in y]
    def crossing(f):
        for i in range(1,len(y)-2):
            if v[i-1]<f<=min(v[i:i+3]):
                return pairs[i-1][0]+(f-v[i-1])/(v[i]-v[i-1])*diffs[i-1]
        raise ValueError('no sustained crossing')
    a,b,c=map(crossing,(.1,.5,.9))
    if not (a<b<c) or c-a<4*max(diffs):
        raise ValueError('transition unresolved, shorten the sampling interval')
    if any(b-a < -.06 for a,b in zip(v,v[1:])):
        raise ValueError('multiple edges, flicker or noise')
    return ('rise' if swing>0 else 'fall'),b,c-a
def report(path):
    rows=defaultdict(list);summary=defaultdict(list)
    with open(path,encoding='utf-8-sig',newline='') as f:
        for r in csv.DictReader(f):
            rows[(r['trace'],r['row'],r.get('reference_us',''))].append((float(r['time_us']),float(r['light'])))
    for (trace,row,ref),x in rows.items():
        try:direction,half,delta=measure(x)
        except ValueError as e:print(trace,'excluded',e);continue
        summary[row,direction].append(delta)
        print(trace,row,direction,'10 to 90% us',round(delta,3),'trigger to half us',round(half-float(ref),3) if ref else 'unavailable')
    for k,v in sorted(summary.items()):
        print(*k,'n',len(v),'median us',round(st.median(v),3),'p90 us',round(sorted(v)[math.ceil(.9*len(v))-1],3))
if __name__=='__main__':
    if sys.argv[1:] == ['--test']:
        for d in [1,-1]:
            data=[(t,d*min(1,max(0,(t-25)/50))) for t in range(101)]
            assert measure(data)==('rise' if d>0 else 'fall',50,40)
        for bad in [[(i,0) for i in range(100)],[(i,i>50) for i in range(100)], list(reversed(data))]:
            try:measure(bad)
            except ValueError:continue
            raise AssertionError()
        print('PASS synthetic rise, fall, flat, undersampled edge and reversed timestamps. No OLED measurements supplied.')
    else:report(sys.argv[1])

