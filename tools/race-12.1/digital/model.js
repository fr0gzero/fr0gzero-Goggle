'use strict';
// fr0gOS 12. All time in the scheduler is in microseconds. No device access.
const Lab = (() => {
 const profiles={
  '4-1':{board:'BETAFPVG473_V2',soc:'STM32G474',gyro:'BMI270',rate:3172,load:33,source:'Analog',model:41,hz:500,ratio:16},
  '5-1':{board:'CRAZYBEE473',soc:'STM32G474',gyro:'ICM42688P',rate:7987,load:33,source:'HDZero',model:51,hz:null,ratio:null},
  '6-1':{board:'TBS_LUCID_FC',soc:'AT32F435M',gyro:'ICM42688P',rate:8052,load:35,source:'Analog',model:61,hz:250,ratio:64}
 };
 const pct=(a,p)=>a.length?[...a].sort((x,y)=>x-y)[Math.floor((a.length-1)*p)]:null;
 const bound=(v,l,h)=>{if(!Number.isFinite(v)||v<l||v>h)throw Error('Input outside model range');return v;};
 function simulate(quad,options={}){
   const board=profiles[quad]; if(!board) throw Error('Unrecognised quad');
   const o=Object.assign({refresh:60,input:60,work:14.7,draw:2,row:50,phase:0,response:null,skip:0},options);
   const fp=1e6/bound(o.input,20,120), period=o.refresh===60?16669:1e6/bound(o.refresh,20,120);
   const work=1000*bound(o.work,0.01,250), draw=1000*bound(o.draw,0,100);
   const phase=period*bound(o.phase,0,100)/100, scan=period*bound(o.row,0,100)/100;
   const optical=o.response===null?null:1000*bound(o.response,0,100);
   const skip=bound(o.skip,0,10000);
   const gps=1e6/board.rate, tx=board.hz?1e6/board.hz:null, replies=tx&&tx*board.ratio;
   // One consumer and one replaceable pending frame in the tap. Display
   // snapshots the newest completed observation when its draw begins.
   const events=[],add=(t,kind,id=0)=>events.push({t,kind,id});
   const n=600, end=n*fp;
   for(let i=0;i<n;i++)add(i*fp,'camera',i+1);
   for(let i=0;i*period+phase<end;i++)add(i*period+phase,'begin');
   const rank={complete:0,camera:1,begin:2};
   events.sort((a,b)=>a.t-b.t||rank[a.kind]-rank[b.kind]);
   let busy=null,next=null,complete=null,prev=0,slot=0,miss=0,drop=0,ignored=0,repeated=0,empty=0,drawEnd=0;
   const age=[],lines=[];
   function start(ev,t){
     busy=ev;
     const due=t+work;
     if(due>=end)return;
     let j=slot;
     while(j<events.length && events[j].t<due)j++;
     events.splice(j,0,{t:due,kind:'complete',id:ev.id});
   }
   while(slot<events.length){
     const e=events[slot++],t=e.t;
     if(e.kind==='camera'){
        if(skip&&e.id%skip===0){ignored++;continue;}
        if(!busy)start(e,t);else{if(next)drop++;next=e;}
     }else if(e.kind==='complete'){
        complete=busy;busy=null;
        if(next){start(next,t);next=null;}
     }else{
        if(t<drawEnd){miss++;continue;}
        if(!complete){empty++;continue;}
        const ready=t+draw,target=phase+Math.ceil((ready-phase)/period-1e-9)*period;
        const at=target+scan,delta=at-complete.t;
        drawEnd=ready;
        if(complete.id===prev)repeated++;
        prev=complete.id;
        // Report only after warm-up. No simulated wait is added to the live path.
        if(t>fp*10){
           age.push(delta/1000);
           if(lines.length<36)lines.push({input:complete.t,draw:t,edge:target,row:at,id:prev});
        }
     }
   }
   return {n,drop,ignored,miss,empty,repeated,median:pct(age,.5),p95:pct(age,.95),
     optical95:optical===null||!age.length?null:pct(age,.95)+optical/1000,
     gyroUs:gps,txUs:tx,replyMs:replies&&replies/1000,period,lines};
 }
 function numberRows(t,header,end,cols,cap){
    const lines=t.replace(/\r/g,'').split('\n');
    let ix=lines.findLastIndex(x=>x.startsWith(header+' ')&&x.trim()!==end);
    if(ix<0)return null;
    const s=lines[ix],rows=[];
    for(let j=ix+1;j<lines.length;j++){
      let line=lines[j].trim();
      if(line===end)return {s,rows};
      if(!line)continue;
      const fields=line.split(/\s+/);
      if(fields.length!==cols||rows.length>=cap||!fields.every(x=>/^-?\d+$/.test(x)&&Number.isSafeInteger(+x)))throw Error('Invalid '+header+' row');
      rows.push(fields.map(Number));
    }
    throw Error('Truncated '+header+' report');
 }
 function inspect(text){
   if(text.length>16000000)throw Error('Choose smaller reports');
   const rf=numberRows(text,'RF12','RF END',17,7200),noise=numberRows(text,'NOISE12','NOISE END',4,1024),
     motion=numberRows(text,'MOTION','MOTION END',21,30000);
   if(!rf&&!noise&&!motion)throw Error('No complete RF12, NOISE12 or MOTION sections found');
   const result={};
   if(motion){
     const r=motion.rows;
     if(+motion.s.split(' ')[1]!==r.length)throw Error('Motion count mismatch');
     result.motion={quad:motion.s.split(' ')[3],count:r.length,
        distinct:new Set(r.map(row=>row.slice(5,9).join(' '))).size,
        fresh100:r.filter(p=>p[2]>=0&&p[2]<=100).length,ageMin:pct(r.map(p=>p[2]),0),ageMax:pct(r.map(p=>p[2]),1)};
   }
   let boot,rfRows;
   if(rf){
     const m=/^RF12 (\S+) (\d+)(?: boot (\S+))? \|/.exec(rf.s);
     if(!m||+m[2]!==rf.rows.length)throw Error('Radio count mismatch');
     boot=m[3];rfRows=rf.rows;
     const r=rfRows;
     if(r.some((p,i)=>p[0]<0||(i&&p[0]<=r[i-1][0])||![0,1].includes(p[1])))throw Error('Invalid radio time or input');
     const fresh=(p,k)=>p[1]===0&&p[k+4]>=0&&p[k+4]<=1000&&p.slice(k,k+4).every(v=>v>=0&&v<=255);
     const sides=[5,11].map(k=>{
       const good=r.filter(p=>fresh(p,k));
       return {count:good.length,raw:[0,1].map(x=>pct(good.map(p=>p[k+x]),.5)),dlq10:pct(good.map(p=>p[k+2]),.1),
          crcChange:r.length?(r.at(-1)[k+5]-r[0][k+5])>>>0:0};
     });
     result.radio={quad:m[1],count:r.length,analog:r.filter(p=>p[1]===1).length,sides,
        trackerMedianUs:pct(r.filter(p=>p[3]>0).map(p=>p[3]),.5),sticksOver100:r.filter(p=>p[2]>100||p[2]<0).length};
   }
   if(noise){
     const m=/^NOISE12 checked (\d+) events (\d+)(?: boot (\S+) from (\d+) to (\d+))? \|/.exec(noise.s);
     if(!m||+m[2]>+m[1]||Math.min(1024,+m[2])!==noise.rows.length)throw Error('Noise count mismatch');
     const r=noise.rows;
     if(r.some((p,i)=>(i&&p[0]<=r[i-1][0])||p[3]<=8640||p[3]>43200||(m[4]&&(p[0]<+m[4]||p[0]>+m[5]))))throw Error('Invalid noise event');
     const paired=!!(rfRows?.length&&/^[a-f0-9]{8}$/.test(boot)&&boot===m[3]&&+m[1]>0&&+m[4]<=rfRows.at(-1)[0]&&+m[5]>=rfRows[0][0]);
     const matched=[];
     if(paired){
       let ix=0;
       for(const p of r){
         if(p[0]<rfRows[0][0]||p[0]>rfRows.at(-1)[0])continue;
         while(ix+1<rfRows.length&&rfRows[ix+1][0]<=p[0])ix++;
         let row=rfRows[ix],lag=(p[0]-row[0])/1000;
         if(lag>120||row[1]!==0)continue;
         // Only pre-event observations, both paths sampled within 200 ms.
         if([9,15].some(k=>row[k]<0||row[k]+lag>200))continue;
         if([5,6,7,8,11,12,13,14].some(k=>row[k]<0||row[k]>255))continue;
         matched.push({t:p[0],frame:p[2],jumps:p[3],lagMs:lag,raw:[row[5],row[6],row[11],row[12]],dlq:[row[7],row[13]]});
       }
     }
     result.noise={checked:+m[1],events:+m[2],retained:r.length,paired,matched};
   }
   return result;
 }
 return {profiles,simulate,inspect};
})();
if(typeof module!=='undefined')module.exports=Lab;
