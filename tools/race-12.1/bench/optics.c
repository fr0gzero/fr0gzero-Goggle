/* Two parallel printed targets seen through a synthetic equidistant lens.
 * Render fresh luma pixels and use the actual tracker on every frame. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ar/ar_live.h"
#include "ar/ar_race.h"
static ar_live camera;
static rc_race race;
static float dx[960*720],dy[960*720];
static unsigned char pixels[960*720],pattern[2][64];
static const ar_lens lens={236,236,239.75,179.75,{0,0,0,0}};
static const int ids[]={80,88},walls[]={0,1};
static float xyz[2][4][3];
static void init(void) {
    for(int i=0;i<2;i++){
        uint64_t bits=ar_tag_code(ids[i]);
        for(int k=0;k<4;k++){
            xyz[i][k][0]=(k==0||k==3)?-.095f:.095f;
            xyz[i][k][1]=k<2?.095f:-.095f;
        }
        for(int y=1;y<=6;y++)for(int x=1;x<=6;x++)
            pattern[i][y*8+x]=(bits>>(35-(y-1)*6-(x-1)))&1;
    }
    for(int y=0;y<720;y++)for(int x=0;x<960;x++){
        float ray[3];ar_ray(&lens,(x-.5f)*.5f,(y-.5f)*.5f,ray);
        dx[y*960+x]=ray[0]/ray[2];dy[y*960+x]=ray[1]/ray[2];
    }
}
static void render(int marker,float offset,float depth){
    if(depth<=.01f)return;
    float scale=8.f/.19f;
    for(int i=0;i<960*720;i++){
        float u=4+(dx[i]*depth-offset)*scale;
        if(u<0||u>=8)continue;
        float v=4+(dy[i]*depth+.035f)*scale;
        if(v>=0&&v<8)pixels[i]=pattern[marker][8*(int)v+(int)u]?230:22;
    }
}
static int run(float speed,float x,int mode){
    memset(&race,0,sizeof race);rc_reset(&race);race.confirm_m=1;
    ar_live_init(&camera,&lens,2,ids,xyz);ar_live_walls(&camera,walls);
    int reads[2]={0},count=0; unsigned seq=0;float last=99,lag=0;
    int pre=120; uint64_t line=4000000;
    for (int f=-pre;f<=58;f++){
        float z=-speed*f/60.f;
        if(mode==2)z=fmaxf(z,.18f);
        memset(pixels,230,sizeof pixels);
        if(mode!=3)render(1,x,z+1);
        if(mode!=4)render(0,-x,z);
        uint64_t t=line+(int64_t)f*1000000/60;
        ar_img im={pixels,960,720,960};
        int swaps=camera.swaps;
        ar_live_frame(&camera,&im,NULL,t);
        ar_motion m[2];int who[2]={-1,-1},w;
        if(swaps==camera.swaps){
            if(ar_live_motion(&camera,&m[0])&&camera.at>=0&&camera.last>0)who[0]=camera.at;
            if(ar_live_side(&camera,&m[1],&w)&&!camera.side.miss)who[1]=w;
        }
        for(int k=0;k<2;k++)if(who[k]>=0&&who[k]<2){
            ar_se3*e=&m[k].p;float c[3];
            for(int a=0;a<3;a++) c[a]=-(e->R[a]*e->t[0]+e->R[3+a]*e->t[1]+e->R[6+a]*e->t[2]);
            if(who[k]==0)last=c[2];
            reads[who[k]]++;
            rc_see(&race,ids[who[k]],c,m[k].t);
#ifdef TRACE
            if(f>-40&&f<14)printf("f=%d z=%f id=%d x=%.3f y=%.3f depth=%.3f t=%lld\n",f,z,ids[who[k]],c[0],c[1],c[2],(long long)(m[k].t-line));
#endif
        }
        rc_step(&race,t+8000);
        if(race.ev.seq!=seq) {
            seq=race.ev.seq;if(race.ev.what==RE_START){count++;lag=((int64_t)race.now.lap_at-(int64_t)line)/1000.f;}
        }
    }
    int ok=count==(mode==1)&&fabsf(lag)<75;
    printf("%s %s v=%.1f lateral=%+.2f reads=%d/%d last80=%.3f starts=%d error_ms=%.2f\n",ok?"PASS":"MISS",mode==1?"pass":mode==2?"stop":mode==3?"80 only":"88 only",speed,x,reads[0],reads[1],last,count,lag);fflush(stdout);
    return !ok;
}
int main(void){
    init();int bad=0;
    float speeds[]={.6f,1.2f,2.5f,4};
    for(int k=0;k<4;k++)for(int a=-1;a<=1;a+=2)bad+=run(speeds[k],a*.28f,1);
    for(int i=2;i<=4;i++)bad+=run(1.2,.28f,i);
    printf("%d/11 cases outside criteria\n",bad);return !!bad;
}
