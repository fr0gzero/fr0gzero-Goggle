"""Freedoom sounds (BSD licence, see FREEDOOM_LICENCE.txt) packed as 8-bit mono. usage: sounds.py <freedoom checkout>"""
import sys,wave,numpy as np
S=[('SHOT','dsshotgn'),('RACK','dssgcock'),('THUD','dspunch'),('HURT','dsdmpain'),('DIE','dsbgdth2'),('BURST','dsslop'),('SPOT','dsbgsit1'),('GOT','dsitemup'),('EMPTY','dsnoway'),('GAT','dspistol'),('TELE','dstelept'),('FIRE','dsfirsht'),('BOOM','dsfirxpl'),('PAIN','dsplpain'),('GUN','dswpnup'),('LAUNCH','dsrlaunc'),('BLAST','dsbarexp'),('BURN','dsflame')]
# sounds.bin: "FRS1", then for each sound int32 length, int32 rate, and the signed 8-bit samples
import struct
o=open('sounds.bin','wb'); o.write(b'FRS1')
for n,f in S:
    w=wave.open(f'{sys.argv[1]}/sounds/{f}.wav'); assert w.getsampwidth()==1 and w.getnchannels()==1
    a=np.frombuffer(w.readframes(w.getnframes()),np.uint8).astype(int)-128; e=np.where(abs(a)>1)[0][-1]+1; a=a[:e].copy(); k=min(200,len(a)); a[-k:]=(a[-k:]*np.linspace(1,0,k)).astype(int)
    o.write(struct.pack('<ii',len(a),w.getframerate())+a.clip(-127,127).astype(np.int8).tobytes())
