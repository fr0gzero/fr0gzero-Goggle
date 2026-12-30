"""Measure the composed camera region separately from the Apex columns."""
from pathlib import Path
import sys,struct,collections
d=Path(sys.argv[1])
for i in range(6):
    words=memoryview((d/f'fb{i}.raw').read_bytes()).cast('I')
    assert len(words)>=1280*720
    base=words[100*1280+340]
    changes=collections.Counter()
    for y in range(720):
        for x in range(160,1120):
            if words[y*1280+x]==base: continue
            if x>=1110:changes['analog_edge']+=1 # existing Apex analog edge fill
            elif 615<=x<665 and 335<=y<385:changes['reticle']+=1
            elif 558<=x<722 and 678<=y<712:changes['time']+=1
            else:changes['other']+=1
    print(f'frame {i}, analog edge {changes["analog_edge"]}, reticle {changes["reticle"]}, time {changes["time"]}, other {changes["other"]}')
    assert changes['analog_edge']==7200
    assert bool(changes['time'])==(i in (3,4))
    assert changes['other']==0 and changes['time']<1850
print('PASS camera region. Time pixels only on split and finish. Existing reticle and analog edge counted separately.')

