/* Replay per-frame camera positions taken by the marker tracker. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ar/ar_race.h"
static rc_race r;
int main(int argc,char **argv){
    FILE *f=argc>1?fopen(argv[1],"r"):stdin; if(!f)return 1;
    int j=0, id, n=0; unsigned long long t; float x[3]; unsigned seq=0;
    int seen[100]={0}; rc_reset(&r);
    int got=fscanf(f,"%d %d %llu %f %f %f",&j,&id,&t,x,x+1,x+2);
    const int frames=argc>1&&strstr(argv[1],"0527")?7720:7581;
    for (int i=0;i<frames;i++){
        while(got==6&&j<=i){
          if(id>=0&&id<100){rc_see(&r,id,x,t);seen[id]++;n++;}
          got=fscanf(f,"%d %d %llu %f %f %f",&j,&id,&t,x,x+1,x+2);
        }
        uint64_t now=1020000+(uint64_t)i*16667;
        if(argc>2) for(int k=0;k<4;k++){
          const rc_track *a=&r.t[k]; if(a->id<0||!a->n||!a->due||!a->away)continue;
          const rc_look *last=&a->l[a->n-1];
          if(now>last->t+250000&&now>a->due+125000)printf("  candidate %d  %.3f s   n %d  x %.3f y %.3f z %.3f   fit %.3f dt %.3f offset %.3f\n",a->id,(a->due-1000000)/1e6,a->n,last->c[0],last->c[1],last->c[2],a->left,a->dt,a->miss);
        }
        rc_step(&r,now);
        if (r.ev.seq!=seq){
            seq=r.ev.seq;
            const char*events[]={"NONE","START","SPLIT","FINISH","CANCEL","UNDO"};
            printf("%s %d %.3f s, elapsed %.3f s, notified %.3f s\n",events[r.ev.what],r.ev.id,(r.ev.at-1000)/1000.,r.ev.split/1000.,i/60.);
        }
    }
    printf("Observations %d. 80=%d 81=%d 83=%d\n",n,seen[80],seen[81],seen[83]);fclose(f);return !n;
}
