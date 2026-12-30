/* Deliberately force track loss during straight, closing approaches.
 * Same observations, same gate stand-off and same noise for each build. */
#include "ar_race.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned seed;
static float random_unit(void){seed=seed*1664525u+1013904223u;return (seed>>16)/65536.f;}
int main(void){
    const float speeds[]={.45,.65,.9,1.2,1.6,2,2.5,3,4,5};
    const char *label[]={"through","lost_0.70m","lost_0.46m","lost_0.26m","brake","reverse","hover"};
    for(int mode=0;mode<7;mode++){
        int n=0,triggered=0,undone=0,early=0;
        for(int speed=0;speed<10;speed++)for(int a=0;a<40;a++){
            const float v=speeds[speed],side=(a%2?-1:1)*(.22f+.01f*(a%15));
            const float minz=mode==1?.7f:mode==2?.46f:mode==3?.26f:.125f;
            seed=4050+speed*40+a;
            rc_race r={0};rc_reset(&r);int event=0;unsigned seq=0;
            for(int f=-120;f<=96;f++){
                uint64_t t=4000000+(int64_t)f*1000000/60;
                float z=-f*v/60.f;
                if(mode==4)z=fmaxf(.32f,z);
                if(mode==5)z=fabsf(z)+.32f;
                if(mode==6)z=.3f;
                if(z>minz&&z<4.0f&&atan2f(fabsf(side),z)<1.1f&&random_unit()>.04f){
                    float c[]={side+.012f*(random_unit()-.5f),-.08f,z+.018f*(random_unit()-.5f)};
                    rc_see(&r,80,c,t);
                }
                rc_step(&r,t+11000);
                if(r.ev.seq!=seq){seq=r.ev.seq;
                    if(r.ev.what==RE_START){event=1;if(!mode&&f<0)early++;}
                    if(r.ev.what==RE_UNDO)undone++;
                }
            }
            n++;triggered+=event;
        }
        printf("%-14s start=%3d/%d undo=%d early_on_true_pass=%d\n",label[mode],triggered,n,undone,early);
    }
}
