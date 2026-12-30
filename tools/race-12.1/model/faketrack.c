/* stands in for the tracker: the box in view, the camera circling it, 60 pictures a second. faketrack seconds wall */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "ar/ar_share.h"
static void unit(float*a){ const float l=1/sqrtf(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]); a[0]*=l,a[1]*=l,a[2]*=l; } static void crs(const float*a,const float*b,float*c){ c[0]=a[1]*b[2]-a[2]*b[1],c[1]=a[2]*b[0]-a[0]*b[2],c[2]=a[0]*b[1]-a[1]*b[0]; }
int main(int c,char**v){ ar_share*s=ar_share_open(); if(!s){puts("no share");return 1;} static ar_room r; ar_room_load(&r,"/mnt/extsd/AR/room.txt"); int w=-1; for(int i=0;i<r.ntag;i++)if(r.tag_id[i]==48)w=r.tag_wall[i]; const int N=atoi(v[1])*60; uint32_t code=0; for(int f=0;f<N;f++){ const float t=f/60.f,a=t*1.1f,rr=1.6f; const float E[3]={sinf(a)*rr,-1.0f,cosf(a)*rr}; float z[3]={-E[0],-1.0f-E[1],-E[2]},u[3]={0,1,0},x[3],y[3]; unit(z); crs(z,u,x),unit(x),crs(z,x,y); ar_motion m; memset(&m,0,sizeof m); for(int k=0;k<3;k++)m.p.R[k]=x[k],m.p.R[3+k]=y[k],m.p.R[6+k]=z[k],m.c[k]=E[k]; for(int k=0;k<3;k++)m.p.t[k]=-(m.p.R[3*k]*E[0]+m.p.R[3*k+1]*E[1]+m.p.R[3*k+2]*E[2]); m.t=ar_now_us(); s->seq++; __sync_synchronize(); s->motion=m,s->wall=w,s->sok=0,s->valid=1,s->tags=2,s->frames++,s->period_us=16667,s->track_us=5000,s->wait_us=500; s->tick=s->pic=(uint32_t)m.t; s->code=code++&15; __sync_synchronize(); s->seq++; usleep(16300); } return 0; }
