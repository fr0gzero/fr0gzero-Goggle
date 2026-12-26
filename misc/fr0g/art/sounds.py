"""Freedoom sounds (BSD licence, see FREEDOOM_LICENCE.txt) packed as 8-bit mono. The lightning gun's and the railgun's are from Xonotic
(GPL v2 or later, arc_loop.ogg and minstanexfire.ogg), both made 11025 Hz, 8 bit, mono first.
usage: sounds.py <freedoom checkout> <arc.wav> <rail.wav>"""
import sys,wave,numpy as np
S=[('SHOT','dsshotgn'),('RACK','dssgcock'),('THUD','dspunch'),('HURT','dsdmpain'),('DIE','dsbgdth2'),('BURST','dsslop'),('SPOT','dsbgsit1'),('GOT','dsitemup'),('EMPTY','dsnoway'),('GAT','dspistol'),('TELE','dstelept'),('FIRE','dsfirsht'),('BOOM','dsfirxpl'),('PAIN','dsplpain'),('GUN','dswpnup'),('LAUNCH','dsrlaunc'),('BLAST','dsbarexp'),('BURN','dsflame'),('SUPER','dsdshtgn'),('OPEN','dsdbopn'),('LOAD','dsdbload'),('SHUT','dsdbcls'),('PLASMA','dsplasma'),('BFG','dsbfg'),('BIG','dsrxplod'),('ZAP',sys.argv[2]),('RAIL',sys.argv[3]),('ROAR','dscybsit'),('FALL','dscybdth'),('GATE','dstink'),('LAP','dsgetpow'),('BEST','dsradio')]
# sounds.bin: "FRS1", then for each sound int32 length, int32 rate, and the signed 8-bit samples
import struct
o=open('sounds.bin','wb'); o.write(b'FRS1')
for n,f in S:
    w=wave.open(f if f.endswith('.wav') else f'{sys.argv[1]}/sounds/{f}.wav'); assert w.getsampwidth()==1 and w.getnchannels()==1
    a=np.frombuffer(w.readframes(w.getnframes()),np.uint8).astype(int)-128; e=np.where(abs(a)>1)[0][-1]+1; a=a[:min(e,int(w.getframerate()*1.9)) if n in ('BFG','BIG','ROAR','FALL') else e].copy(); k=min(200,len(a)); a[-k:]=(a[-k:]*np.linspace(1,0,k)).astype(int)
    o.write(struct.pack('<ii',len(a),w.getframerate())+a.clip(-127,127).astype(np.int8).tobytes())
