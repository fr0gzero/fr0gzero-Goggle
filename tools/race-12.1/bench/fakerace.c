/* Exercise the actual HUD across the recorder shared-memory boundary.
 * Stand-in for the camera, two poses per picture. No device input. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include "ar/ar_share.h"
static ar_motion pose(uint64_t now,float x,float z) {
    ar_motion m={0}; m.t=now;
    m.p.R[0]=1; m.p.R[4]=-1; m.p.R[8]=-1;
    m.p.t[0]=-x; m.p.t[1]=-.23; m.p.t[2]=z;
    m.c[0]=x; m.c[1]=-.23; m.c[2]=z;
    return m;
}
int main(void){
    ar_share*s=ar_share_open(); if(!s)return 1;
    const size_t bytes=1280*720*4*2;
    int fd=open("/tmp/bench/fb.raw",O_RDONLY);
    unsigned char *fb=mmap(NULL,bytes,PROT_READ,MAP_SHARED,fd,0);
    if(fb==MAP_FAILED)return 2;
    unsigned char *all=calloc(6,bytes);
    if(!all)return 3;
    uint64_t start=ar_now_us();
    int snapshot=0;
    while(ar_now_us()-start<24200000){
        uint64_t now=ar_now_us(); float t=(now-start)/1.e6f;
        int id=t<16.5?80:t<19.5?83:81;
        float z=(t<12.8?11.4:t<16.5?15:t<19.5?18:21)-t;
        int one=s->race && z>.22f && z<1.8f;
        int two=s->race && t>=13 && t<16 && z>-.65f && z<1.3f;
        s->seq++; __sync_synchronize();
        s->rid=one?id:-1;s->rsid=two?88:-1;
        s->motion=pose(now,.27,z);s->side=pose(now,-.27,z+1);
        s->valid=s->tags=one;s->wall=one?id-80:-1;
        s->sok=two;s->swall=two?8:-1;
        s->frames++;s->period_us=16667;s->track_us=4000;
        s->tick=s->pic=(uint32_t)now;
        __sync_synchronize();s->seq++;
        const float at[]={12.1,14.55,16.0,18.65,21.65,23.0};
        if(snapshot<6 && t>at[snapshot]){
            memcpy(all+snapshot*bytes,fb,bytes);
            printf("t=%.2f race=%d\n",t,s->race);fflush(stdout);snapshot++;
        }
        usleep(16000);
    }
    for(int i=0;i<snapshot;i++) {
        char path[80];snprintf(path,sizeof path,"/result/fb%d.raw",i);
        FILE *b=fopen(path,"wb"); if(!b)return 4;
        if(fwrite(all+i*bytes,1,bytes,b)!=bytes)return 5;
        fclose(b);
    }
    free(all);munmap(fb,bytes);close(fd);return 0;
}
