"""Convert selected local KVX models to a fr0gOS FRV1 pack. Python 3.9+, no imports from the mod."""
from collections import Counter
from pathlib import Path
from struct import pack, unpack_from
from zipfile import ZipFile
import argparse
NAMES = ('', 'eye', 'maw', 'skull', 'guard', 'zombie', 'imp', 'boss')
LIMIT = 16*1024*1024

def require(cond,msg):
    if not cond: raise ValueError(msg)

def kvx(data, turn, fixed=None):
    require(802<=len(data)<=LIMIT, 'Invalid KVX size')
    nb,nx,ny,nz=unpack_from('<4I',data)
    require(0<nx<=512 and 0<ny<=512 and 0<nz<=256 and nx*ny*nz<=LIMIT,'Invalid dimensions')
    xs=(nx+1)*4
    hdr=xs+nx*(ny+1)*2
    require(hdr+24<=nb<=len(data)-772,'Invalid mip size')
    off=unpack_from('<%dI'%(nx+1),data,28)
    require(off[0]==hdr and off[-1]==nb-24,'Invalid column extent')
    # Pass over the highest-resolution mip. Normalize to the same bounding box
    # for the renderer and collision. The vertical axis in KVX points down.
    w,d=(ny,nx) if turn%2 else (nx,ny)
    cols=[-1]*(48*48*14)
    scale=min(48/w,48/nz)
    if fixed: scale=fixed[0]
    def bounds(a,count,sz,f,pivot=None,anchor=None):
        lo=(sz/2 if anchor is None else anchor)+(a-(count/2 if pivot is None else pivot))*f
        if lo+f<=0 or lo>=sz: return range(0)
        first=max(0,min(sz-1,round(lo)))
        return range(first,max(first+1,min(sz,round(lo+f))))
    xx=[bounds(i,w,48,scale,fixed[1] if fixed else None) for i in range(w)]
    yy=[bounds(i,d,14,14/d) for i in range(d)]
    zz=[bounds(i,nz,48,scale,fixed[2] if fixed else None,fixed[3] if fixed else None) for i in range(nz)]
    for x in range(nx):
        row=unpack_from('<%dH'%(ny+1),data,28+xs+x*(ny+1)*2)
        require(row[0]==0 and row[-1]+off[x]==off[x+1],'Invalid KVX row')
        for y in range(ny):
            start=28+off[x]+row[y]
            end=28+off[x]+row[y+1]
            require(start<=end<=nb+4,'Invalid span')
            a,b=((x,y),(ny-1-y,x),(nx-1-x,ny-1-y),(y,nx-1-x))[turn]
            prev=0
            while start<end:
                require(start+3<=end,'Truncated slab')
                top,n,flags=data[start:start+3]
                start+=3
                require(n and prev<=top and top+n<=nz and start+n<=end,'Invalid KVX slab')
                # Unstored interior cells between slabs have no exposed top.
                for z in range(top if flags & 16 or not prev else prev,top+n):
                    val=data[start+max(0,z-top)]+b*256
                    for l in yy[b]:
                        for j in zz[z]:
                            for i in xx[a]:
                                q=l*2304+j*48+i
                                if val>cols[q]: cols[q]=val
                prev=top+n
                start+=n
    freq=Counter(v&255 for v in cols if v>=0)
    require(freq,'Empty KVX')
    raw=data[-768:]
    pal=[tuple(min(255,c*4) for c in raw[i:i+3]) for i in range(0,768,3)]
    used=[i for i,count in freq.most_common(223)]
    lut={v:i+1 for i,v in enumerate(used)}
    for v in freq:
        if v not in lut:
            nearest=min(used,key=lambda j:sum((a-b)**2 for a,b in zip(pal[j],pal[v])))
            lut[v]=lut[nearest]
    colors=[0]+[0xff000000|(pal[i][0]<<16)|(pal[i][1]<<8)|pal[i][2] for i in used]
    return pack('<256I',*(colors+[0]*(256-len(colors))))+bytes(0 if v<0 else lut[v&255] for v in cols)

def convert(path,mapping,out,turn):
    if path.suffix.lower()=='.kvx':
        require(path.stat().st_size<=LIMIT,'Model too large')
        data={path.name:path.read_bytes()}
    else:
        with ZipFile(path) as z:
            files={i.filename:i for i in z.infolist() if i.filename.lower().endswith('.kvx')}
            if not mapping:
                print('\n'.join(sorted(files)) or 'No KVX models found')
                return
            wanted={v.split('=',1)[1] for v in mapping}
            require(wanted<=files.keys(),'Check the exact KVX path inside the archive')
            require(all(files[k].file_size<=LIMIT for k in wanted) and sum(files[k].file_size for k in wanted)<=64*1024*1024,'Too much model data')
            data={k:z.read(files[k]) for k in wanted}
    if not mapping: mapping=['boss='+path.name]
    payload=bytearray()
    seen=set()
    for item in mapping:
        target,file=item.split('=',1)
        name,_,frame=target.partition('.')
        idx=NAMES.index(name)
        slot=int(frame or 0)
        require(idx and 0<=slot<8 and (idx,slot) not in seen,'Invalid or duplicate slot')
        seen.add((idx,slot))
        payload.extend(bytes([idx,slot])+kvx(data[file],turn))
    require(all((i,0) in seen for i,s in seen),'Each monster needs slot zero')
    checksum=2166136261
    for c in payload: checksum=((checksum^c)*16777619)&0xffffffff
    with out.open('xb') as f: f.write(pack('<4sII',b'FRV1',len(seen),checksum)+payload)
    print('Wrote',len(seen),'frames to',out)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('source',type=Path,help='Local PK3, ZIP, or KVX')
    p.add_argument('slots',nargs='*',help='e.g. boss=voxels/core.kvx boss.1=voxels/pulse.kvx')
    p.add_argument('-o','--output',type=Path,default=Path('voxels.bin'))
    p.add_argument('--turn',type=int,choices=range(4),default=0,help='Horizontal quarter turns')
    a=p.parse_args()
    try: convert(a.source,a.slots,a.output,a.turn)
    except (ValueError,KeyError,OSError) as e: p.error(str(e))
