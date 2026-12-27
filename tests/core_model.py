"""Original articulated flying reactor. Build four idle poses, hurt and three firing poses as KVX."""
from struct import pack
from zipfile import ZipFile, ZIP_DEFLATED
import sys
palette=['000000','101322','222a40','374464','596983','91abc0','dce7ea','5e2019','b23a17','ef6220','ffb732','fff5a3','044e73','00c3ef','94ffff','ffffff','e82531','710928']
def model(p):
    a=bytearray(48*48*14)
    pulse=[13,14,15,14,16,10,11,15][p]
    lift=[0,1,2,1,0,-1,-2,0][p]
    def block(x,y,w,h,d,f,c,bevel=0):
        for i in range(max(x,0),min(x+w,48)):
            for j in range(max(y,0),min(y+h,48)):
                e=min(i-x,x+w-1-i)+min(j-y,y+h-1-j)
                if e<bevel: continue
                for k in range(d,f+1): a[(i*14+k)*48+j]=c
    def disc(x,y,r,d,f,c):
        for i in range(48):
            for j in range(48):
                if (i-x)**2+(j-y)**2<=r*r: block(i,j,1,1,d,f,c)
    # Twin split pylons, ceramic armour, copper coils and underslung jets.
    for sign in (-1,1):
        def sym(x,y,w,h,d,f,c,b=0): block(x if sign<0 else 48-x-w,y,w,h,d,f,c,b)
        sym(9,10,9,20,1,4,2,2)
        sym(6,1+lift,4,18,2,5,1,1)
        sym(6,2+lift,3,14,4,6,4,1)
        sym(7,2+lift,1,7,6,7,13)
        sym(3,8+lift,11,19,2,6,1,3)
        sym(4,9+lift,9,15,4,7,8,2)
        sym(4,9+lift,8,5,6,8,9,2)
        sym(5,10+lift,5,1,8,8,10)
        for j in range(3): sym(5,14+2*j+lift,6,1,7,8,2)
        sym(9,28,8,10,2,5,2,2)
        sym(10,32,5,5,5,6,5,1)
        sym(10,36,5,3,5,7,1)
        sym(11,39,3,4+lift,4,5,13,1)
        sym(12,39,1,5+lift,5,6,14)
        sym(1,19+lift,11,12,6,9,2,3)
        x=6 if sign<0 else 41
        for j,(r,c) in enumerate([(5.5,1),(4.6,5),(4,3),(3,1),(2,12),(1,pulse)]):
            disc(x,24+lift,r,7+j,7+j,c)
        sym(12,4,5,6,3,6,3,1)
        sym(14,2,2,9,5,7,5)
        sym(14,1,2,2,7,7,16)
    block(15,5,18,32,1,6,1,4)
    block(16,6,16,28,3,7,4,4)
    block(17,6,14,5,4,8,5,2)
    block(18,7,12,1,8,9,6)
    block(15,10,18,8,7,9,1,2)
    block(17,12,14,3,9,10,17,1)
    block(18,12,12,2,10,11,16)
    block(21,12,6,1,11,12,11)
    block(19,32,10,9,1,5,2,2)
    for i in range(3): block(20,34+i*2,8,1,5,6,9 if i==0 else 8)
    block(21,40,6,4,2,4,12,1)
    block(22,40,4,6-lift,4,5,pulse,1)
    for i,(r,c) in enumerate([(11.4,1),(10.4,3),(9.4,8),(8.6,9),(7.6,2),(6.6,1),(5.5,12),(4.6,13),(3.6,pulse),(2.2,15)]):
        disc(23.5,24.5,r,3+i,4+i,c)
    for x in (15,31):
        for y in (19,29): block(x,y,2,2,9,10,6)
    rows=bytearray()
    runs=bytearray()
    offsets=[]
    base=49*4+48*15*2
    for x in range(48):
        start=len(runs)
        offsets.append(base+start)
        for y in range(14):
            rows+=pack('<H',len(runs)-start)
            col=a[(x*14+y)*48:(x*14+y+1)*48]
            j=0
            while j<48:
                if not col[j]: j+=1;continue
                z=j
                while j<48 and col[j]: j+=1
                runs+=bytes([z,j-z,63])+col[z:j]
        rows+=pack('<H',len(runs)-start)
    offsets.append(base+len(runs))
    pal=bytes(c//4 for h in palette for c in bytes.fromhex(h)).ljust(768,b'\0')
    return pack('<7I',24+offsets[-1],48,14,48,24*256,7*256,48*256)+pack('<49I',*offsets)+rows+runs+pal
with ZipFile(sys.argv[1],'w',ZIP_DEFLATED) as z:
    for i in range(8): z.writestr('voxels/core%d.kvx'%i,model(i))
