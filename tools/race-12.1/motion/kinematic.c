/* Independent checks of the predictor. Flat T and rotation are separate cases. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "ar_steady.h"
static const float X[]={0,0,0};
static ar_se3 pos(float linear, float theta){
    float c=cosf(theta), s=sinf(theta);
    return (ar_se3){{c,0,s,0,1,0,-s,0,c},{2*(linear/413.f+s),0,2*c}};
}
int main(void){
    for(int m=0;m<3;m++) {
        ar_steady f={0};
        float vx=(m==1?10:0), omega=(m==2?.05235987756f:0);
        ar_se3 p, q;
        assert(!ar_steady_next(&f,2,&q));
        for(int i=-12;i<=0;i++){
            p=pos(vx*i,omega*i);
            ar_steady_step(&f,&p,1000000+(i+12)*16667,X);
        }
        printf("linear %2.1f px/frame yaw %.1f deg/s errors: ",vx,omega*60*180/3.14159265);
        for(int h=1;h<=4;h++){
            p=pos(vx*h,omega*h);
            assert(ar_steady_next(&f,h,&q));
            float err=413.f*(q.t[0]/q.t[2]-p.t[0]/p.t[2]);
            assert(isfinite(err));
            printf(" h=%d %+.3f px",h,err);
            if(m==0) assert(fabsf(err)<.001f);
        }
        printf("\n");
        ar_steady prior=f;
        ar_steady_step(&f,&p,prior.t,X);
        assert(!memcmp(&f,&prior,sizeof f));
        ar_steady_step(&f,&p,prior.t+250000,X);
        assert(f.nh==1);
        p.t[2]=-2;
        ar_steady_step(&f,&p,f.t+16667,X);
        assert(!ar_steady_next(&f,2,&q));
    }
}
