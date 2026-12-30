"""Load only display resources and settings for this specific stock JFFS2 image.
Called inside a network-isolated model with ephemeral /mnt and /tmp directories.
"""
from pathlib import Path
import struct, zlib

src=Path('/input/app.fex').read_bytes()
folders={1:Path('/mnt/app')}
files={}
offset=0
while offset+12<=len(src):
    magic,kind,n=struct.unpack_from('<HHI',src,offset)
    if magic!=0x1985 or n<12 or offset+n>len(src):
        offset+=4
        continue
    end=offset+n
    if kind==0xe001:
        parent,ver,inode=struct.unpack_from('<III',src,offset+12)
        name=src[offset+40:offset+40+src[offset+28]].decode()
        if '/' in name or name in ('.','..'):raise ValueError('unexpected name')
        if parent in folders:
            path=folders[parent]/name
            if src[offset+29]==4:
                folders[inode]=path
            elif path.parts[3] in ('language','resource','version') or path==Path('/mnt/app/app/record/confs/record.conf'):
                files[inode]=path
                path.parent.mkdir(parents=True,exist_ok=True)
    elif kind==0xe002:
        inode=struct.unpack_from('<I',src,offset+12)[0]
        if inode in files:
            pos,clen,ulen,ctype=struct.unpack_from('<IIIB',src,offset+44)
            assert pos<32*1024*1024 and ulen<=4096
            data=src[offset+68:offset+68+clen]
            if ctype==6:data=zlib.decompress(data)
            if ctype==1:data=bytes(ulen)
            assert len(data)==ulen,(files[inode],ctype)
            p=files[inode]
            with p.open('r+b' if p.exists() else 'wb') as f:
                f.seek(pos)
                f.write(data)
    offset=(end+3)&~3
print('Model resources loaded:',len(files))
