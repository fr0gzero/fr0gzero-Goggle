"""Private hardware-in-loop alternative, no device or network access."""
from pathlib import Path
import math, os,re, subprocess,tempfile
root=Path(__file__).resolve().parent.parent
script=(root/'transfer/goggles.ps1').read_text()
remote=script.split("function Get-TransferScript",1)[1].split("@'\n",1)[1].split("\n'@",1)[0]
# Only the mounted paths and the PID check are mocked. Run the actual read loop.
with tempfile.TemporaryDirectory() as t:
    p=Path(t)
    (p/'run').mkdir()
    (p/'card').mkdir()
    remote=remote.replace('/tmp/',str(p/'run')+'/').replace('/mnt/extsd/DCIM/100HDZRO',str(p/'card')).replace('/proc/uptime',str(p/'uptime')).replace('pidof record','test -e '+str(p/'pid'))
    (p/'uptime').write_text('100.9 42\n')
    (p/'pid').touch()
    (p/'run/record.dat').write_bytes(b'0\0')
    name='hdz_0123.ts'
    payload=bytes(range(251))*7410
    (p/'card'/name).write_bytes(payload)
    def state(v):
        (p/'run/fr0g_copy.state').write_text(v+'\n')
    def request(size=len(payload),block=0,s=remote):
        x=subprocess.run(['sh','-s','--',name,str(size),str(block),str(math.ceil(size/65536)),'guard'],input=s.encode(),capture_output=True)
        return x.returncode,x.stdout
    assert request()==(42,b'')
    state("100 idle"); assert request()==(0,payload)
    assert request(block=8)==(0,payload[524288:])
    assert request(size=len(payload)+1)==(43,b'')
    (p/'run/record.dat').write_text('1\n')
    assert request()==(41,b'')
    (p/'run/record.dat').write_text('0\n')
    state('100 busy');assert request()==(41,b'')
    for v in ['100 unknown','98 idle','103 idle','bad idle']:
        state(v);assert request()==(42,b'')
    state('100 idle')
    mid=remote.replace('block=$((block + 8))','block=$((block + 8))\n    echo "100 busy" > '+str(p/'run/fr0g_copy.state'))
    assert request(s=mid)==(41,payload[:524288])
    state('100 idle');(p/'pid').unlink()
    assert request()==(42,b'')
print('PASS actual transfer shell, 12 cases including a mid-copy pause, odd final block and exact resume')

