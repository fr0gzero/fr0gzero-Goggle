const L=require('./model.js'), assert=require('node:assert/strict'), fs=require('node:fs');
for(let q of Object.keys(L.profiles)) for(let hz of [50,60,90]){
 const normal=L.simulate(q,{work:9,refresh:hz}), tardy=L.simulate(q,{work:32,refresh:hz});
 assert.equal(normal.drop,0);assert(tardy.drop>200);
 assert.equal(normal.optical95,null);
 assert(normal.lines.every(l=>l.input<l.draw&&l.draw<=l.edge&&l.edge<=l.row));
 const slow=L.simulate(q,{work:9,draw:40,row:100,refresh:hz,response:2.1,skip:8});
 assert.equal(slow.ignored,75);assert(slow.miss>0);
 assert(Math.abs(slow.optical95-slow.p95-2.1)<.0001);
}
assert.equal(L.simulate('6-1').replyMs,256);
assert.equal(L.simulate('4-1').replyMs,32);
assert.equal(L.simulate('5-1').replyMs,null);
assert.throws(()=>L.simulate('5-1',{refresh:0}));
const sample='RF12 MK5-1 2 boot 1234abcd | ...\n'+
 '1000000 0 24 16030 140 85 80 94 0 23 0 90 74 98 0 10 0\n'+
 '1110000 0 155 19500 115 78 69 92 0 19 1 94 95 87 0 21 0\nRF END\n'+
 'NOISE12 checked 60 events 1 boot 1234abcd from 980000 to 1390000 | ...\n1050000 9900 3 9920\nNOISE END\n';
let out=L.inspect(sample);
assert.equal(out.noise.matched.length,1);assert.equal(out.noise.matched[0].lagMs,50);assert.equal(out.radio.sticksOver100,1);
assert.equal(out.radio.sides[0].crcChange,1);
assert.equal(L.inspect(sample.replace('boot 1234abcd','boot 00000000')).noise.paired,false);
assert.equal(L.inspect(sample.replace('0 23 0','0 160 0')).noise.matched.length,0);
assert.equal(L.inspect(sample.replace('1000000 0','1000000 1')).noise.matched.length,0);
assert.throws(()=>L.inspect(sample.replace('NOISE END','')));
assert.throws(()=>L.inspect(sample.replace('9920','89000')));
assert.throws(()=>L.inspect(sample.replace('1110000','999999')));
console.log('PASS 3 airframes x 3 rates, delays, skips, row timing, guardrails, corrupt reports, stale/analog exclusion, cross-boot rejection and event joins');
if(process.argv[2]) {
 const path=process.argv[2],r=L.inspect(fs.readFileSync(path+'/AR/radio.txt','utf8')+'\n'+fs.readFileSync(path+'/AR/motion.txt','utf8'));
 assert(r.radio.count>20&&r.radio.analog===r.radio.count&&r.radio.sides.every(x=>!x.count)); assert(r.motion.count>100);
 console.log('PASS actual ARM model reports',JSON.stringify(r));
}
if(process.argv[3]) {
 const m=L.inspect(fs.readFileSync(process.argv[3],'utf8')).motion;
 assert.equal(m.count,1498);assert.equal(m.distinct,1);assert.equal(m.fresh100,0);
 console.log('PASS historical stale-input regression',JSON.stringify(m));
}

