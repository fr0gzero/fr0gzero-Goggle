"""Original fr0gOS art, part two: the WICKLING (a living candle) and the CROAKER (the frog's pump gun). Output art2.inc and preview sheets"""
import cairocffi as C, numpy as np, math, cv2
h=lambda s: tuple(int(s[i:i+2],16)/255 for i in (0,2,4))
def ell(c,x,y,a,b,col,rot=0,grad=None):
    c.save(); c.translate(x,y); c.rotate(rot); c.scale(a,b); c.arc(0,0,1,0,7)
    if grad:
        g=C.RadialGradient(-.35,-.45,.05,0,0,1.05); g.add_color_stop_rgb(0,*h(grad[0])); g.add_color_stop_rgb(.55,*h(col)); g.add_color_stop_rgb(1,*h(grad[1])); c.set_source(g)
    else: c.set_source_rgb(*h(col))
    c.fill(); c.restore()
def limb(c,p,w,col):
    c.set_source_rgb(*h(col)); c.set_line_width(w); c.set_line_cap(C.LINE_CAP_ROUND); c.set_line_join(C.LINE_JOIN_ROUND); c.move_to(*p[0]); [c.line_to(*q) for q in p[1:]]; c.stroke()
def shape(c,pts,col,grad=None):   # smooth closed curve
    n=len(pts); c.new_path(); c.move_to((pts[-1][0]+pts[0][0])/2,(pts[-1][1]+pts[0][1])/2)
    for i in range(n):
        a=pts[i]; b=pts[(i+1)%n]; m=((a[0]+b[0])/2,(a[1]+b[1])/2); x0,y0=c.get_current_point(); c.curve_to(x0+2/3*(a[0]-x0),y0+2/3*(a[1]-y0),m[0]+2/3*(a[0]-m[0]),m[1]+2/3*(a[1]-m[1]),*m)
    c.close_path()
    if grad:
        g=C.LinearGradient(*grad[0]); [g.add_color_stop_rgb(o,*h(k)) for o,k in grad[1]]; c.set_source(g)
    else: c.set_source_rgb(*h(col))
    c.fill()
def poly(c,pts,col): c.set_source_rgb(*h(col)); c.move_to(*pts[0]); [c.line_to(*q) for q in pts[1:]]; c.close_path(); c.fill()
def flame(c,x,y,s,f,cols=('2a6cff','58d8ff','f4ffff')):
    sw=[-5,3,6,-3][f%4]; ht=[34,40,36,42][f%4]
    for k,(w,hh) in zip(cols,((15,1),(10,.74),(5,.45))):
        shape(c,[(x-w*s,y-6*s),(x-w*.9*s,y-hh*ht*.45*s),(x+sw*.5*s,y-hh*ht*.8*s),(x+sw*s,y-hh*ht*1.25*s),(x+(w*.5+sw*.4)*s,y-hh*ht*.7*s),(x+w*s,y-hh*ht*.4*s),(x+w*.9*s,y-4*s),(x,y+5*s)],k)
def wick(c,f,mode):
    w=[0,3,0,-3][f%4]; bob=[0,-2,0,-2][f%4]; hurt=mode=='hurt'
    wax=(((40,0,92,0)),[(0,'a09ad8'),(.35,'fff4e4'),(.7,'f0dcd8'),(1,'7a6cb0')]) if not hurt else (((40,0,92,0)),[(0,'ff8a5a'),(.4,'ffffff'),(1,'d04828')])
    # puddle of wax feet
    shape(c,[(30,124),(34,112),(46,108+bob),(64,111),(84,108+bob),(94,112),(100,124),(64,127)],'',wax)
    # arms: thin twisted wire with dripping mitts
    for sx in(-1,1):
        up=(-22 if sx>0 else 2)+w*sx; p=[(64+sx*20,72+bob),(64+sx*36,80+bob+up*.3),(64+sx*44,64+bob+up)]
        limb(c,p,7,'3a2c58'); limb(c,p,3.5,'8a78c0'); x,y=p[2]; ell(c,x,y,9,8.5,'f0dcd8',0,('ffffff','7a6cb0'))
        for k in(-1,0,1): limb(c,[(x+k*5,y+4),(x+k*6,y+13+abs(k)*-2)],3.6,'f0dcd8')
    # candle body with uneven rim and drips
    shape(c,[(40,118),(41,90),(38,60+bob),(42,42+bob),(52,38+bob),(64,43+bob),(77,37+bob),(87,42+bob),(90,62+bob),(87,92),(89,118),(64,122)],'',wax)
    for x,l in((44,20),(53,9),(76,14),(85,26)): limb(c,[(x,44+bob),(x,44+l+bob)],6.5,'fffaf0' if x<60 else 'dcc8d8'); ell(c,x,46+l+bob,4.2,5,'fffaf0' if x<60 else 'dcc8d8')
    ell(c,64,42+bob,20,5.5,'4a2a68'); limb(c,[(64,43+bob),(64+w*.4,30+bob)],3.5,'1a1024')
    flame(c,64+w*.4,33+bob,.82,f,('ff5a1e','ffc23a','ffffff') if hurt else ('2a6cff','58d8ff','f4ffff'))
    # face: hollow, lit from inside
    for sx in(-1,1):
        if hurt: limb(c,[(64+sx*17,62+bob),(64+sx*8,68+bob),(64+sx*17,74+bob)],4,'2a1238')
        else: shape(c,[(64+sx*5,70+bob),(64+sx*9,61+bob),(64+sx*20,57+bob),(64+sx*19,70+bob),(64+sx*12,76+bob)],'2a1238'); ell(c,64+sx*12+w*.5,68+bob,4,5,'58d8ff',0,('ffffff','2a6cff'))
    m=[9,12,9,7][f%4] if not hurt else 5
    shape(c,[(48,86+bob),(56,84+bob),(64,87+bob),(72,84+bob),(80,86+bob),(74,88+m+bob),(64,91+m+bob),(54,88+m+bob)],'2a1238'); ell(c,64,88+m*.8+bob,7,m*.32,'2a8cff',0,('b0f4ff','1a3cb0'))
def melt(c,k):
    r=np.random.default_rng(9); wd=[30,40,48,50][k]; top=[70,88,104,114][k]
    if k<3: flame(c,64,top-4,[1.15,.8,.4][k],k,('ff5a1e','ffc23a','ffffff') if k==0 else ('2a6cff','58d8ff','f4ffff'))
    shape(c,[(64-wd,126),(64-wd*.9,116),(64-wd*.5,top+8),(64,top),(64+wd*.5,top+10),(64+wd*.9,116),(64+wd,126),(64,128)],'',((64-wd,0,64+wd,0),[(0,'a09ad8'),(.4,'fff4e4'),(1,'7a6cb0')]))
    for i in range(20):
        a=r.uniform(math.pi,2*math.pi); d=r.uniform(.4,1)*(24+k*17); s=max(1.2,r.uniform(3,7)*(1-k*.2)); ell(c,64+math.cos(a)*d,82+math.sin(a)*d*.8+k*k*5,s,s*1.2,('fff4e4','58d8ff','dcc8d8','ff9a3a')[i%4])
    if k<2: ell(c,64-9,top+16,4,6,'2a1238'); ell(c,64+11,top+18,5,4,'2a1238')
N=512
def mon(fn): s=C.ImageSurface(C.FORMAT_ARGB32,N,N); c=C.Context(s); c.scale(4,4); fn(c); return np.frombuffer(bytes(s.get_data()),np.uint8).reshape(N,N,4).astype(float)
M=[mon(lambda c,f=f: wick(c,f,'idle')) for f in range(4)]+[mon(lambda c: wick(c,1,'hurt'))]+[mon(lambda c,k=k: melt(c,k)) for k in range(4)]

# the CROAKER: swamp-tech pump gun seen from behind, coming in from the lower right, held in two webbed hands
GW,GH=200,160
def lerp(a,b,t): return (a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t)
def tube(c,a,b,wa,wb,cols,n):
    dx,dy=b[0]-a[0],b[1]-a[1]; L=math.hypot(dx,dy); ux,uy=-dy/L,dx/L
    if uy>0 and ux<0: ux,uy=-ux,-uy
    c.move_to(a[0]-ux*wa,a[1]-uy*wa); c.line_to(b[0]-ux*wb,b[1]-uy*wb); c.line_to(b[0]+ux*wb,b[1]+uy*wb); c.line_to(a[0]+ux*wa,a[1]+uy*wa); c.close_path()
    m=lerp(a,b,.4); w=wa*.6+wb*.4; g=C.LinearGradient(m[0]-ux*w,m[1]-uy*w,m[0]+ux*w,m[1]+uy*w); [g.add_color_stop_rgb(o,*h(k)) for o,k in cols]; c.set_source(g); c.fill()
STEEL=[(0,'0c2228'),(.22,'2c6a70'),(.38,'b8f0e4'),(.55,'2f7478'),(1,'06141a')]; BRASS=[(0,'5a2c08'),(.35,'ffe08a'),(.6,'d08a20'),(1,'4a2006')]; PUMP=[(0,'5a1408'),(.3,'ff8a3a'),(.6,'d84a18'),(1,'3a0a06')]
def pad(c,x,y,r): ell(c,x,y,r,r*.95,'8ad83c',0,('e8ffa0','2f6a1a'))
def gun(fr):
    s=C.ImageSurface(C.FORMAT_ARGB32,GW*4,GH*4); c=C.Context(s); c.scale(4,4)
    kick=[0,15,11,6,2,3,2][fr]; slide=[0,0,0,0,.13,.25,.13][fr]; rot=[0,.05,.035,.015,-.02,-.035,-.02][fr]
    c.translate(120,160); c.rotate(rot); c.translate(-120+kick*.35,-160+kick)
    B=(150,176); F=(84,42); m0=(84,42)
    # back hand and cuff on the grip
    limb(c,[(196,176),(172,150)],36,'7a1418'); limb(c,[(194,172),(173,149)],28,'d8242c'); limb(c,[(180,140),(166,158)],4,'f4f4ec')
    # tube under the barrel, then the barrel
    tube(c,(138,182),(82,58),15,7.5,STEEL,0); tube(c,B,F,21,10.5,STEEL,0)
    for t in(.10,.93): tube(c,lerp(F,B,t),lerp(F,B,t+.045),11+t*10.5,10.7+t*10.5,BRASS,0)
    # vent slots, sight
    for t in(.22,.29,.36): a=lerp(F,B,t); limb(c,[(a[0]-1,a[1]-3),(a[0]+3,a[1]+4)],2.6,'041014')
    ell(c,F[0]+1,F[1]-9,3.4,3.4,'ff4326',0,('ffe0c0','8a0a08'))
    # muzzle
    ell(c,F[0]-.5,F[1]+.5,11,9,'d08a20',-.45,('ffe08a','5a2c08')); ell(c,F[0]-1,F[1],8,6.4,'05080a',-.45); ell(c,83,60,6,4.6,'14343a',-.45)
    # the pump, sliding back towards us, with ribs, and the front hand over it
    p0=lerp((82,58),(138,182),.20+slide); p1=lerp((82,58),(138,182),.46+slide)
    tube(c,p1,p0,20,15.5,PUMP,0)
    for k in range(5):
        a=lerp(p0,p1,.12+k*.19); limb(c,[(a[0]-13-k*.8,a[1]+6),(a[0]+11+k*.8,a[1]-5)],2,'5a1408')
    q=lerp(p0,p1,.55)
    limb(c,[(18,190),(q[0]-34,q[1]+34)],34,'7a1418'); limb(c,[(18,188),(q[0]-35,q[1]+33)],27,'d8242c'); limb(c,[(q[0]-50,q[1]+26),(q[0]-30,q[1]+46)],4,'f4f4ec')
    ell(c,q[0]-21,q[1]+17,18,15,'5aa82c',-.6,('b8ec6a','24581a'))
    for k,(ax,ay) in enumerate(((-16,-14),(-1,-13),(13,-7),(20,5))):
        limb(c,[(q[0]-19+k*4,q[1]+10+k*2),(q[0]+ax*.7,q[1]+ay*.6+2)],8.5,'2f6a1a'); limb(c,[(q[0]-19+k*4,q[1]+10+k*2),(q[0]+ax*.7,q[1]+ay*.6+2)],6,'6cbc34'); pad(c,q[0]+ax,q[1]+ay,6.2)
    # receiver, thumb of the back hand
    shape(c,[(132,150),(150,134),(176,140),(188,164),(180,190),(140,190)],'',((130,150,186,170),STEEL)); ell(c,158,158,8,8,'d08a20',0,('ffe08a','5a2c08')); ell(c,158,158,4,4,'58d8ff',0,('ffffff','1a3cb0'))
    limb(c,[(186,160),(170,148)],11,'2f6a1a'); limb(c,[(186,160),(170,148)],8,'6cbc34'); pad(c,167,146,7)
    if fr==5:   # spent shell
        c.save(); c.translate(182,112); c.rotate(.7); c.rectangle(-5,-10,10,16); c.set_source_rgb(*h('d8242c')); c.fill(); c.rectangle(-5,6,10,5); c.set_source_rgb(*h('ffd060')); c.fill(); c.restore()
    if fr==4: ell(c,170,126,4,4,'c8d8d8'); ell(c,176,118,3,3,'98a8a8')
    if fr in(1,2):
        R=[0,38,20][fr]; x,y=F[0]-5,F[1]-9
        for rr,k in((1,'ff6a1c'),(.74,'ffc83a'),(.42,'ffffff')):
            pts=[]
            for i in range(18): a=i*math.pi/9-1.9; d=R*rr*((1.0 if i%2 else .5)*(1.15 if i in(17,1) else 1)); pts.append((x+math.cos(a)*d,y+math.sin(a)*d*.95))
            poly(c,pts,k)
    return np.frombuffer(bytes(s.get_data()),np.uint8).reshape(GH*4,GW*4,4).astype(float)
G=[gun(i) for i in range(7)]
def boil(a,w,hh,ol=True):
    al=a[...,3]/255; A=cv2.resize(al,(w,hh),interpolation=cv2.INTER_AREA); P=cv2.resize(a[...,:3],(w,hh),interpolation=cv2.INTER_AREA)/np.maximum(A,1e-3)[...,None]; m=A>.5; P=np.clip((P-128)*1.10+130,0,255)
    if ol: e=m&~cv2.erode(m.astype(np.uint8),np.array([[0,1,0],[1,1,1],[0,1,0]],np.uint8),borderValue=1).astype(bool); P[e]*=.25
    return P,m
def palette(L,n,seed):
    x=np.concatenate([p[m] for p,m in L]).astype(np.float32); x=x[np.random.default_rng(0).permutation(len(x))[:40000]]; cv2.setRNGSeed(seed); _,_,cen=cv2.kmeans(x,n,None,(3,40,.5),2,cv2.KMEANS_PP_CENTERS); return np.round(cen).clip(0,255).astype(int)
def index(P,m,pal): d=((P[...,None,:]-pal)**2).sum(-1).argmin(-1)+1; d[~m]=0; return d
T=(16,32,64,128); mb=[[boil(a,n,n,n>=32) for n in T] for a in M]; gb=[boil(a,GW,GH) for a in G]
mp=palette([x for r in mb for x in r],63,3); gp=palette(gb,95,4)
def cpal(nm,p): return 'static const uint32_t %s[256] = {0, %s};\n'%(nm,', '.join('0xff%02x%02x%02x'%(q[2],q[1],q[0]) for q in p))
o=open('art2.inc','w'); o.write('/* generated by art2.py: original fr0gOS art, the WICKLING and the CROAKER */\n'+cpal('AR_WPAL',mp)+cpal('AR_GPAL',gp)); mi=[]
for i,r in enumerate(mb):
    q=[index(P,m,mp) for P,m in r]; mi.append(q)
    for n,d in zip(T,q): o.write('static const uint8_t AR_W%d_%d[%d] = {%s};\n'%(i,n,n*n,','.join(map(str,d.ravel()))))
o.write('static const ad_sprite AR_WICKLING[9] = {\n'+',\n'.join('  {{%s}, 4, AR_WPAL}'%', '.join('{%d, AR_W%d_%d}'%(n,f,n) for n in T) for f in range(9))+'};\n')
gi=[index(P,m,gp) for P,m in gb]; o.write('#define AR_GUN_W %d\n#define AR_GUN_H %d\nstatic const uint8_t AR_GUN[7][%d] = {\n'%(GW,GH,GW*GH)+',\n'.join('{%s}'%','.join(map(str,d.ravel())) for d in gi)+'};\n'); o.close()
bg=np.array([[70,58,48]])
mpp=np.vstack([bg,mp]).astype(np.uint8); gpp=np.vstack([bg,gp]).astype(np.uint8)
cv2.imwrite('w.png',np.hstack([cv2.resize(mpp[q[3]],(256,256),interpolation=cv2.INTER_NEAREST) for q in mi]))
cv2.imwrite('g.png',np.vstack([np.hstack([cv2.resize(gpp[d],(600,480),interpolation=cv2.INTER_NEAREST) for d in (gi+[gi[0]*0])[k:k+4]]) for k in (0,4)]))
