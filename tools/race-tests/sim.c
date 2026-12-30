#include "ar/ar_race.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static rc_race R; static uint64_t T=1000000; static uint32_t sq; static int bad;
static float nz(void){return (rand()/(float)RAND_MAX-.5f)*.03f;}
static char ev[600];
static void st(void){ rc_step(&R,T+12000); if(R.ev.seq!=sq){ sq=R.ev.seq; static const char*W[]={"-","START","CP","LAP","CANCEL","back"}; char b[60]; sprintf(b,"%s%d ",W[R.ev.what],R.ev.id); strcat(ev,b);} }
static void fly(const float P[][4],int k,int id){ const uint64_t t0=T; for(;;T+=16667){ float t=(T-t0)/1e6f; int i=0; while(i<k-1&&P[i+1][0]<t)i++; if(i>=k-1)break; float q=(t-P[i][0])/(P[i+1][0]-P[i][0]),c[3]; for(int a=0;a<3;a++)c[a]=P[i][1+a]*(1-q)+P[i+1][1+a]*q; float d=sqrtf(c[0]*c[0]+c[1]*c[1]+c[2]*c[2]); int see=c[2]>.12f&&atan2f(hypotf(c[0],c[1]),c[2])<1.1f&&d<5&&P[i][3]<50&&P[i+1][3]<50; if(see&&rand()%10){ float x[3]={c[0]+nz(),c[1]+nz(),c[2]+nz()}; rc_see(&R,id,x,T);} st(); } for(int f=0;f<100;f++,T+=16667)st(); }
static void through(int id,float v){ const float w=6/v; const float P[][4]={{0,.3,-.3,4},{w,.2,-.3,-2}}; fly(P,2,id); }
static void want(const char*n,const char*w){ int ok=!strcmp(ev,w); bad+=!ok; printf("%s %-44s %s%s%s\n",ok?"ok ":"BAD",n,ev,ok?"":"  wanted ",ok?"":w); ev[0]=0; }
#define F(n,w,...) do{ static const float P[][4]={__VA_ARGS__}; rc_reset(&R); fly(P,sizeof P/16,80); want(n,w);}while(0)
int main(void){ rc_reset(&R); strcpy(R.quad,"T-1");
 F("straight through, 1 m/s","START80 ",{0,0,-.3,3},{4,0,-.3,-1}); F("5 m/s, half a metre beside it","START80 ",{0,.5,0,5},{2,.5,0,-5}); F("slow, crooked","START80 ",{0,.8,-.2,2},{2,.3,-.3,.6},{3.5,.1,-.3,-.7}); F("hover, then through","START80 ",{0,0,-.2,2},{1.5,0,-.2,.6},{4.5,.05,-.25,.6},{6,.1,-.3,-1.2});
 F("past it, a metre in front","",{0,-3,0,1},{2,3,0,1}); F("along the wall, close","",{0,-2,0,.4},{2,2,0,.4}); F("up to it and hover","",{0,0,-.2,2.5},{2,0,-.2,.5},{6,.02,-.2,.5}); F("up to 0.4 m and back","",{0,0,-.2,2.5},{2,0,-.2,.4},{2.3,0,-.2,.4},{4,0,-.2,2}); F("turn away at 1.5 m","",{0,0,-.2,3},{1,0,-.2,1.5},{1.05,0,0,99},{3,0,0,99});
 rc_reset(&R); through(83,2); want("a checkpoint before the start","");
 through(80,2); through(83,2); through(85,2); through(81,2); want("track A: 83 85","START80 CP83 CP85 LAP81 "); if(!R.ev.fresh||R.ev.place!=1)bad++,puts("BAD fresh");
 through(80,2); through(85,3); through(83,3); if(R.ev.known)bad++,puts("BAD knows an order nobody flew"); through(81,2); want("track B: 85 83","START80 CP85 CP83 LAP81 "); if(!R.ev.fresh)bad++,puts("BAD not fresh");
 through(80,3); through(83,3); if(!R.ev.known||R.ev.delta>=0)bad++,puts("BAD split"); if(rc_next(&R)!=85)bad++,puts("BAD next"); through(85,3); through(81,3); want("track A again, faster","START80 CP83 CP85 LAP81 "); if(R.ev.fresh||!R.ev.best||R.ev.delta>=0)bad++,puts("BAD best");
 through(80,2); through(83,2); rc_cancel(&R,T); st(); rc_reset(&R); through(85,2); through(81,2); want("put down half way, up again","START80 CP83 CANCEL0 ");
 through(80,2); through(83,2); through(80,2); through(81,2); want("start again in the middle, straight home","START80 CP83 START80 LAP81 "); if(!R.ev.fresh)bad++,puts("BAD sprint");
 through(80,2); through(83,2); through(83,2); through(85,2); through(83,2); through(81,2); want("twice the same; and there and back","START80 CP83 CP85 CP83 LAP81 ");
 int n=0; for(int i=0;i<RC_TRACKS;i++)n+=R.now.c[i].end!=0; if(n!=4)bad++; printf("tracks %d\n",n); rc_save(R.now.c,"t.txt"); static rc_race Q; rc_load(&Q,"t.txt"); rc_save(Q.now.c,"t2.txt"); if(system("cmp t.txt t2.txt"))bad++;
 for(int i=0;i<20;i++){ through(80,3); for(int b=0;b<5;b++)if((i+1)>>b&1)through(90+b,3); through(81,3); } n=0; for(int i=0;i<RC_TRACKS;i++)n+=R.now.c[i].end!=0; if(n!=RC_TRACKS)bad++; printf("after 20 more: %d\n%s, %d bad\n",n,bad?"FAILED":"all good",bad); return bad; }
