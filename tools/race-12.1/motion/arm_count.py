"""Count ARM-state instruction slots in the search function using QEMU basic blocks.

The number counts instructions, including conditional instructions, in this
function only. It is neither a clock-cycle count nor a measurement of time.
"""
from pathlib import Path
import os, re, subprocess
nm = os.environ.get("NM", Path.home()/"FrogZero/dive-lab/live/toolchain/bin/arm-linux-nm")
qemu = os.environ.get("QEMU","../model/usr/bin/qemu-arm")
table=subprocess.check_output([nm,"-S","test_arm"],text=True)
def count(name, pattern):
    start,size=re.search(r"(?m)^([0-9a-f]+) ([0-9a-f]+) T "+name+"$",table).groups()
    cmd=[qemu,"-cpu","cortex-a7","-d","in_asm,exec,nochain","-dfilter",f"0x{start}+0x{size}","./test_arm",str(pattern)]
    if name=="ref_search":cmd.append("reference")
    cache={}
    slots=0
    with subprocess.Popen(cmd,stderr=subprocess.PIPE,stdout=subprocess.DEVNULL) as proc:
        for line in proc.stderr:
            if line.startswith(b"0x"):
                address=int(line.split(b":")[0],16)
                cache[address]=0
            elif line.startswith(b"OBJD-T:"):
                n=len(line.split()[1]); assert n%8==0
                cache[address]+=n//8
            elif line.startswith(b"Trace "):
                pc=int(line.split(b"[")[1].split(b"/")[1],16)
                assert cache[pc]>0
                slots+=cache[pc]
        assert proc.wait()==0
    return slots
for name,pattern in [("flat",0),("marker",6),("edge noise",7),("gradient",4)]:
    before=count("ref_search",pattern);after=count("ar_tags_search",pattern)
    print(name,before,after,round((1-after/before)*100,2),"% fewer slots",flush=True)
