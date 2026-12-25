# side view of a gun model: Quake (mdl), Quake 3 (md3) or Inter-Quake (iqm), flat lit
import struct,sys,numpy as np
from PIL import Image
PAL=None
def load(f):
    b=open(f,'rb').read(); h=struct.unpack('<4si3f3ff3f8i f',b[:84]); sc=np.array(h[2:5]); tr=np.array(h[5:8])
    ns,sw,sh,nv,nt,nf=h[12:18]; o=84
    skin=None
    for i in range(ns):
        g,=struct.unpack_from('<i',b,o); o+=4
        assert g==0; s=np.frombuffer(b,np.uint8,sw*sh,o).reshape(sh,sw); o+=sw*sh
        skin=s if skin is None else skin
    st=np.frombuffer(b,'<i4',nv*3,o).reshape(-1,3); o+=nv*12
    tri=np.frombuffer(b,'<i4',nt*4,o).reshape(-1,4); o+=nt*16
    t,=struct.unpack_from('<i',b,o); o+=4
    assert t==0; o+=8+16
    v=np.frombuffer(b,np.uint8,nv*4,o).reshape(-1,4)[:,:3]*sc+tr
    return v,tri,st,skin,sw,sh
def md3(f):
    b=open(f,'rb').read(); h=struct.unpack_from('<4si64s9i',b,0); V=[];T=[];n=0; o=h[10]
    for s in range(h[6]):
        k=struct.unpack_from('<4s64s10i',b,o); nf,nsh,nv,nt,ot,osh,ost,ov,oe=k[3:12]
        print(k[1].split(b'\0')[0],nv,nt)
        T.append(np.frombuffer(b,'<i4',nt*3,o+ot).reshape(-1,3)+n); V.append(np.frombuffer(b,'<i2',nv*4,o+ov).reshape(-1,4)[:,:3]/64.); n+=nv; o+=oe
    return np.vstack(V),np.vstack(T)
def draw(v,tri,W,ax,col=None,ss=6):
    # ax: (right, up, towards us)
    p=np.stack([v[:,ax[0][0]]*ax[0][1],-v[:,ax[1][0]]*ax[1][1],v[:,ax[2][0]]*ax[2][1]],1); p[:,:2]-=p[:,:2].min(0); k=(W*ss-1)/p[:,0].max(); p*=k
    H=int(p[:,1].max())+2; H+=(-H)%ss; Z=np.full((H,W*ss),-1e9); I=np.zeros((H,W*ss,4),np.float32)
    for n,t in enumerate(tri):
        a,b,c=p[t]; x0,x1=int(min(a[0],b[0],c[0])),int(max(a[0],b[0],c[0]))+1; y0,y1=int(min(a[1],b[1],c[1])),int(max(a[1],b[1],c[1]))+1
        d=(b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1])
        if abs(d)<1e-6: continue
        N=np.cross(b-a,c-a); N/=np.linalg.norm(N)+1e-9; l=.45+.55*max(0,abs(N[2])*.5+(-N[1]*np.sign(N[2]) if N[2] else 0)*.7)
        X,Y=np.meshgrid(np.arange(x0,min(x1+1,W*ss)),np.arange(y0,min(y1+1,H)))
        u=((X-a[0])*(c[1]-a[1])-(c[0]-a[0])*(Y-a[1]))/d; w=((b[0]-a[0])*(Y-a[1])-(X-a[0])*(b[1]-a[1]))/d; m=(u>=-1e-3)&(w>=-1e-3)&(u+w<=1.001)
        z=a[2]+u*(b[2]-a[2])+w*(c[2]-a[2]); m&=z>Z[Y,X]; Z[Y[m],X[m]]=z[m]
        cc=np.array([190,195,210]) if col is None else col(n,u[m],w[m]); I[Y[m],X[m],:3]=cc*l; I[Y[m],X[m],3]=1
    q=I.reshape(H//ss,ss,W,ss,4).mean((1,3)); a=q[...,3:]; rgb=np.where(a>0,q[...,:3]/np.maximum(a,1e-6),0)
    return Image.fromarray(np.dstack([np.clip(rgb,0,255),(a[...,0]>.45)*255]).astype(np.uint8),'RGBA')
def iqm(f):
    b=open(f,'rb').read(); h=struct.unpack_from('<27I',b,16); nva,nv,ova,nt,ot=h[7:12]
    for i in range(nva):
        ty,fl,fo,sz,o=struct.unpack_from('<5I',b,ova+20*i)
        if ty==0: v=np.frombuffer(b,'<f4',nv*3,o).reshape(-1,3).astype(float)
    return v,np.frombuffer(b,'<u4',nt*3,ot).reshape(-1,3)
