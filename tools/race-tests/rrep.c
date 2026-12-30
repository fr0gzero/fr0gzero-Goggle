#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ar/ar_live.h"
#include "ar/ar_share.h"
#include "ar/ar_race.h"
static ar_live L; static ar_room r; static rc_race R; static uint8_t y[720*960];
int main(int n,char**v){ if(!ar_room_load(&r,v[1]))return 1; ar_room_quad(&r,v[2]);
 static int id[AR_WALL],wall[AR_WALL]; static float X[AR_WALL][4][3]; int m=0; const float h=.095f;
 for(int i=0;i<100&&m<AR_WALL;i++){ bool u=false; for(int k=0;k<r.ntag;k++)u|=r.tag_id[k]==i; if(u)continue; for(int a=0;a<4;a++)X[m][a][0]=a==0||a==3?-h:h,X[m][a][1]=a<2?h:-h,X[m][a][2]=0; id[m]=i,wall[m]=m,m++; }
 ar_live_init(&L,&r.lens,m,id,(const float(*)[4][3])X); ar_live_walls(&L,wall); if(v[3])rc_load(&R,v[3]); rc_reset(&R); uint32_t sq=0; int was=-1; uint64_t since=0;
 for(int f=0;fread(y,1,sizeof y,stdin)==sizeof y;f++){ const uint64_t t=1000000+(uint64_t)f*16667; const ar_img im={y,960,720,960}; ar_live_frame(&L,&im,NULL,t);
  ar_motion q[2]; int who[2]={-1,-1},w; if(ar_live_motion(&L,&q[0])&&L.at>=0&&L.last>0)who[0]=L.id[L.at]; if(ar_live_side(&L,&q[1],&w))who[1]=L.id[w];
  for(int i=0;i<2;i++)if(who[i]>=0){ const ar_se3*e=&q[i].p; float c[3]; for(int k=0;k<3;k++)c[k]=-(e->R[k]*e->t[0]+e->R[3+k]*e->t[1]+e->R[6+k]*e->t[2]); rc_see(&R,who[i],c,q[i].t); }
  rc_step(&R,t+20000); float d; const int a=rc_ahead(&R,t+20000,&d);
  if(a!=was){ if(a>=0)printf("%7.2f  sees %d, %.1f m\n",f/60.,a,d); was=a; }
  if(R.ev.seq!=sq){ sq=R.ev.seq; static const char*W[]={"-","START","PASSED","FINISH","CANCELLED","TAKEN BACK"}; printf("%7.2f  %s %d at %.2f split %.3f part %.3f known %d %+.3f fresh %d place %d next %d\n",f/60.,W[R.ev.what],R.ev.id,(R.ev.at-1000)/1e3,R.ev.split/1e3,R.ev.sector/1e3,R.ev.known,R.ev.delta/1e3,R.ev.fresh,R.ev.place,rc_next(&R)); } }
 if(v[3])rc_save(R.now.c,"tracks_out.txt"); return 0; }
