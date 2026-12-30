import numpy as np
import pathlib
base = pathlib.Path(__file__).parent
times=np.loadtxt(base/'pts.csv',delimiter=',',usecols=0)
print('delta',np.diff(times).min(),np.diff(times).max(),np.max(np.abs(times - np.arange(len(times))/60)))
for n in ['0460','0459']:
    if not (base/(n+'.npy')).exists(): continue
    d=np.load(base/(n+'.npy'))
    # remove startup, disarm and loss of signal at power down
    t=np.arange(len(d))/60
    active=(t>10) & (t<(65 if n=='0460' else t[-1]-10))
    bad=(d[:,4]>=.9) & (d[:,3]>.2) & active
    idx=np.nonzero(bad)[0]
    print('clip',n,'active',active.sum(),'bad',bad.sum())
    print('level stats',np.percentile(d[active][:,[2,3,4,6,8]],[50,90,95,99,100],axis=0))
    print('bad frames by second',np.unique(idx//60,return_counts=True))
    groups=[g for g in np.split(idx,np.where(np.diff(idx)>1)[0]+1) if len(g)]
    print('groups',len(groups),'single',sum(len(g)==1 for g in groups),'max',max([len(g) for g in groups],default=0))
    if n=='0460':
        period=.1024
        v=times[idx]
        phase=np.angle(np.exp(2j*np.pi*v[v<35]/period).mean())*period/(2*np.pi)%period
        near=lambda x:np.abs((x-phase+period/2)%period-period/2)<=1/60
        print('beacon hypothesis, exploratory',phase,near(v[v>=35]).sum(),len(v[v>=35]),near(times[(times>=35)&(times<65)]).mean())
        print('top isolated events', [round(float(t[g[0]]),3) for g in groups if len(g)==1][:25])
        for x in [1343.469812,1361.000066,1378.920970,1382.208039,1383.731639,1390.092333]:
            sec=x-1337.191084
            j=idx[np.argmin(abs(t[idx]-sec))]
            print('wifi',round(sec,3),'nearest',round(t[j],3),'distance',round(t[j]-sec,3))
        for x in [20.967,23.083,23.617,35.7,37.417,44.383,46.333,48.783]:
            i=round(x*60)
            print('t',x,'[change%, coverage%, frame diff]', np.round(d[i-1:i+2][:,[3,4,8]]*[100,100,1],1))
