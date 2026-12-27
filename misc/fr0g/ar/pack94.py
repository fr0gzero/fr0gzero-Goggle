"""Build the Sky Cube cast from a locally supplied Voxel Doom II 2.4 pack.
Models by Cheello (Daniel Peterson). Only KVX data are read. No mod scripts run.
Slot 0..3 walk, 4 hurt, 5..7 attacks, 8..9 extra walk, 10..12 death.
"""
from pathlib import Path
import sys, struct, zipfile, io
from voxel_pack import kvx, require, LIMIT
# File IDs match ar_cast.h. Spectre shares the Demon model.
FRAMES={
 1:('HEAD','A---EBCD--FGH'),  2:('PAIN','ABCBGDEF--HIJ'),
 3:('SKUL','AB--ECDC--FGH'),  4:('SPOS','ABCDGEFE--HIJ'),
 5:('POSS','ABCDGEFE--HIJ'),  6:('TROO','ABCDHEFG--IJK'),
 7:('SPID','ABCDIAGHEFJKL'),  8:('CPOS','ABCDGEFE--HIJ'),
 9:('BOS2','ABCDHEFG--IJK'), 10:('BOSS','ABCDHEFG--IJK'),
 11:('SARG','ABCDHEFG--IJK'), 13:('BSPI','ABCDIAGHEFJKL'),
 14:('SKEL','ABCDLGHIEFMNOJK'), 15:('FATT','ABCDJG HIEFKLM'.replace(' ','')),
 16:('VILE','ABCDQGHOEFRSTIJKLMN'), 17:('CYBR','ABCDGEFE--HIJ'),
 18:('SSWV','ABCDHEFG--IJK')}
ITEMS=['SHOTA','MGUNA','LAUNA','SGN2A','PLASA',None,None,'BFUGA','CSAWA','BKEYA','PSTRA','CLIPA','MISLA']
def build(src,out):
    with zipfile.ZipFile(src) as raw:
        inner=[i for i in raw.infolist() if i.filename.lower().endswith('.pk3')]
        if inner:
            require(len(inner)==1 and inner[0].file_size<64*1024**2,'Expected a single PK3')
            f=zipfile.ZipFile(io.BytesIO(raw.read(inner[0])))
        else: f=raw
        index={Path(i.filename).stem.upper():i for i in f.infolist() if i.filename.lower().endswith('.kvx')}
        payload=bytearray()
        count=0
        for kind in [*FRAMES,19]:
            if kind==19: seq=ITEMS
            else:
                name,s=FRAMES[kind]
                seq=[name+a if a!='-' else None for a in s]
            frames={}
            for tag in dict.fromkeys(seq):
                if not tag: continue
                item=index[tag]
                require(item.file_size<LIMIT,'Large KVX')
                data=f.read(item)
                frames[tag]=data
            # Stable feet and pivots across walk and fire poses. Flying actors and
            # wide arachnids stay centred. Fit each pickup independently.
            bounds=[struct.unpack_from('<7i',data) for data in frames.values()]
            width=max(max(x-a/256,a/256)*2 for _,x,y,z,a,b,c in bounds)
            side=max(width,max(v[3] for v in bounds))
            for slot,tag in enumerate(seq):
                if not tag: continue
                data=frames[tag]
                _,x,y,z,a,b,c=struct.unpack_from('<7i',data)
                center=kind in (1,2,3,7,13,19)
                fixed=None if kind==19 else (48/side,a/256,z/2 if center else z,24 if center else 47)
                payload+=bytes([kind,slot])+kvx(data,1 if tag in ('CSAWA','MISLA') else 0,fixed)
                count+=1
        h=2166136261
        for c in payload: h=((h^c)*16777619)&0xffffffff
        with open(out,'xb') as w: w.write(struct.pack('<4sII',b'FRV2',count,h)+payload)
        print('FRV2',count,'frames',len(payload)+12,'bytes')
if __name__=='__main__': build(sys.argv[1],sys.argv[2])
