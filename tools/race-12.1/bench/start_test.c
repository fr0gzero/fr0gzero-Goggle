/* Synthetic trajectories. Times are camera exposure time estimates, in us. */
#include "ar/ar_race.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int failures, starts, laps, splits, undos, early;
static rc_race r;
static unsigned seen;
static uint64_t stamp, truth;
static void reset(float d) {
    memset(&r, 0, sizeof r); rc_reset(&r); r.confirm_m=d;
    starts=laps=splits=undos=seen=early=0; stamp=truth=0;
}
static void advance(uint64_t t) {
    rc_step(&r,t);
    if (r.ev.seq==seen) return;
    seen=r.ev.seq;
    switch (r.ev.what) {
    case RE_START: starts++; stamp=r.now.lap_at; if(t<truth) early++; break;
    case RE_SPLIT: splits++; break;
    case RE_LAP: laps++; break;
    case RE_UNDO: undos++; break;
    default: break;
    }
}
static void check(const char *label,int ok) {
    printf("%s %s\n",ok?"PASS":"FAIL",label);
    failures+=!ok;
}
static void observe(int id, float x,float z,uint64_t t) {
    float c[]={x,-.2f,z}; rc_see(&r,id,c,t);
}
enum { BOTH, ONE, WITNESS, AT_LINE, BRAKE, REVERSE, SKIP, WIDE, LOST, PAUSE, FROZEN, BAD_X, ROLL, CORRUPT, GLIMPSE, HOVER };
static unsigned seed=12;
static float noise(void) {seed=seed*1664525u+1013904223u;return ((int)(seed>>16)-32768)/32768.f;}
static void trial(int mode, float v,int fps,float jitter,float x,uint64_t when,int id) {
    truth=when;
    for (int i=-2*fps;i<=fps;i++) {
        uint64_t t=when+(int64_t)i*1000000/fps;
        float z=-v*i/fps;
        if (mode==ROLL) z+=.0005f;
        if (mode==BRAKE && z<.24f) z=.24f;
        if (mode==HOVER) z=.20f;
        if (mode==REVERSE) z=fabsf(z)+.2f;
        if (mode==FROZEN && z<.20f) {
            if(z<.19f)rc_drop_views(&r);
            advance(t); continue;
        }
        int drop=jitter>0 && noise()>.93f;
        float cut=mode==LOST?.58f:.19f;
        if (mode!=WITNESS && z>cut && z<4 && !drop) {
            float zz=z+noise()*jitter;
            observe(id,mode==WIDE?1.75f:x,zz,t);
            observe(id,-x,zz-.13f,t); /* an identical timestamp must not create another read */
            if (mode==CORRUPT) observe(id,x,NAN,t+1);
        }
        if (mode!=ONE && mode!=LOST && mode!=CORRUPT && mode!=PAUSE && id==RC_START && !drop) {
            float q=z+(mode==AT_LINE?0:r.confirm_m)+noise()*jitter;
            if(mode==SKIP && fabsf(z)<.15f)q=-1;
            if(mode==GLIMPSE && i>1)q=-1;
            if(q>.1f && q<4) observe(88,mode==BAD_X?1.6f:-x,q,t);
        }
        if(mode==PAUSE && z<.2f && i<fps*.93f) continue;
        advance(t+9000);
    }
}
static void one(const char*name,float d,int mode,int count){
    reset(d);trial(mode,1,60,0,.28f,4000000,80);
    check(name,starts==count&&!early&&!splits&&!undos&&!laps&&(!count||llabs((long long)stamp-4000000)<2000));
}
static void conf(const char*s,float expected) {
    FILE *f=fopen("test-config.txt","w"); if(!f)abort();fputs(s,f);fclose(f);
    if(fabsf(rc_setback("test-config.txt")-expected)>.0001f){printf("FAIL config %s\n",s);failures++;}
}
int main(void) {
    one("single close pass",0,ONE,1);
    one("parked in front of 80",0,HOVER,0);
    one("brake short of the line",0,BRAKE,0);
    one("back out of the gate",0,REVERSE,0);
    one("loss of 80 at 58 cm",0,LOST,0);
    one("camera stalled",0,FROZEN,0);
    one("worker stalled",0,PAUSE,0);
    one("gate outside the lane",0,WIDE,0);
    one("nonfinite and duplicate reads ignored",0,CORRUPT,1);
    one("88 confirms the crossing",1,BOTH,1);
    one("88 absent, never predict",1,ONE,0);
    one("80 absent, never start",1,WITNESS,0);
    one("88 in wrong plane",1,AT_LINE,0);
    one("crossing not observed across video gap",1,SKIP,0);
    one("88 too far to the side",1,BAD_X,0);
    one("only one frame on far side",1,GLIMPSE,0);
    one("strict passing across the line with jitter-free subframe offset",1,ROLL,1);
    one("strict brake",1,BRAKE,0);
    one("strict back away",1,REVERSE,0);
    one("malformed configuration", -1,BOTH,0);
    reset(1);
    trial(BOTH,1,60,0,.25,4000000,80);
    trial(ONE,1,60,0,.25,8000000,88);
    trial(ONE,1,60,0,.25,12000000,83);
    trial(ONE,1,60,0,.25,16000000,81);
    check("strict 80 > 83 > 81, no phantom split from 88",starts==1&&splits==1&&laps==1&&r.now.last_lap==12000);
    rc_reset(&r); check("arm reset clears race and retains configuration and history",r.now.state==RC_IDLE&&r.confirm_m==1&&!r.crossed&&r.ev.what==RE_NONE&&rc_shown(&r)>=0);
    reset(0); trial(ONE,1,60,0,.25,4000000,80); trial(ONE,1,60,0,.25,8000000,88);
    check("88 still a checkpoint on legacy courses",starts==1&&splits==1&&r.ev.id==88);
    reset(0); for(int i=0;i<20;i++)observe(80,0,.3f,1000000);
    observe(80,0,.1f,500000); observe(100,0,.1f,1100000);advance(1600000);
    check("cloned and out-of-order pictures",!starts);
    check("absent opt-in remains single sheet",rc_setback("missing-88-file.txt")==0);
    conf("confirm 88 1.00\n",1);conf("confirm 88 .60\r\n",.6);conf("confirm 88 2.5",2.5);
    conf("confirm 88 0",-1);conf("confirm 88 nan",-1);conf("confirm 88 0.599",-1);conf("confirm 88 2.51",-1);
    conf("confirm 88 1.00 extra",-1);conf("",-1);conf("confirm 88 1..3",-1);conf("confirm 89 1",-1);
    int n=0,hits=0,negative=0,false_starts=0,too_early=0;long long peak=0;
    const float speeds[]={.4f,.6f,.9f,1.5f,2.5f,3.5f,5.f};
    for (int k=0;k<7;k++) for(int fps=30;fps<=90;fps+=30) for(int a=0;a<10;a++){
        const float v=speeds[k],x=(a%2?-1:1)*(.16f+.045f*a);
        reset(1);trial(BOTH,v,fps,.009f,x,4500000,80);n++;too_early+=early;
        if(starts==1&&!splits&&!undos){hits++; long long err=llabs((long long)stamp-4500000);if(err>peak)peak=err;}
        const int bad_modes[]={ONE,BAD_X,HOVER,WITNESS,REVERSE,BRAKE,AT_LINE};
        for(int i=0;i<7;i++){
            reset(1);trial(bad_modes[i],v,fps,.009f,x,4500000,80);
            negative++; false_starts+=starts;
        }
    }
    printf("Synthetic paired starts %d/%d, largest timing error %.3f ms, early %d, false starts %d/%d\n",hits,n,peak/1000.,too_early,false_starts,negative);
    check("paired sweep, 30/60/90 Hz and 0.4 to 5 m/s",hits>=n*95/100&&peak<40000&&!too_early&&!false_starts);
    printf("Failures %d\n",failures);return failures!=0;
}
