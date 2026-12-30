"""Quantitative DVR checks. Does not write pictures."""
import numpy as np, subprocess, pathlib, sys
for n in sys.argv[1:]:
    src = pathlib.Path('D:/Downloads') / ('hdz_'+n+'.ts')
    f = subprocess.Popen(['ffmpeg','-loglevel','error','-threads','4','-i',str(src),'-an','-vf','crop=960:720','-fps_mode','passthrough','-pix_fmt','yuv420p','-f','rawvideo','-'],stdout=subprocess.PIPE)
    rows=[]
    ysz=960*720
    last = None
    while True:
        b=f.stdout.read(ysz*3//2)
        if not b: break
        y=np.frombuffer(b,np.uint8,count=ysz).reshape(720,960)
        c=np.frombuffer(b,np.uint8,offset=ysz).reshape(2,360,480)
        # Sampled adjacent pixels. For each of 12 x 9 tiles estimate the density
        # of large jumps. Large widespread jumps are less likely to be motion.
        y1=y[::4,::4].astype(np.int16)
        yj=np.abs(y1-y[::4,1::4])
        c1=c[:,::2,::2].astype(np.int16)
        cj=np.abs(c1-c[:,::2,1::2])
        tiles=(yj>24).reshape(9,20,12,20).mean(axis=(1,3))
        rows.append((y1.mean(),y1.std(),yj.mean(),(yj>24).mean(),(tiles>0.05).mean(),cj.mean(),(cj>16).mean(),(np.abs(c1-128)>45).mean(),np.abs(y1-last).mean() if last is not None else 0))
        last=y1
    assert f.wait()==0
    d=np.array(rows)
    np.save(pathlib.Path(__file__).parent/(n+'.npy'),d)
    print(n,d.shape,flush=True)
    print('p50 p90 p99 p99.9 max',np.percentile(d,[50,90,99,99.9,100],axis=0),flush=True)
    for k in [2,4,5,6,7,8]:
        print(k,'time and level:',[(round(int(i)/60,3),round(float(d[i,k]),4)) for i in d[:,k].argsort()[-10:][::-1]],flush=True)
