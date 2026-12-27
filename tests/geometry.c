#include "ar/ar_share.h"
#include "ar/ar_live.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static ar_live live;
int main(int argc,char **argv){
    ar_room r;
    assert(argc==2 && ar_room_load(&r,argv[1]));
    ar_live_init(&live,&r.lens,r.ntag,r.tag_id,r.tag);
    ar_live_walls(&live,r.tag_wall);
    int count=0,group=-1;
    for(int i=0;i<r.ntag;i++) {
        int tag=r.tag_id[i];
        if(tag!=58 && tag!=59 && tag!=70 && tag!=71) continue;
        if (group<0) group=r.tag_wall[i];
        assert(group==r.tag_wall[i]);
        float x=(live.X[i][0][0]+live.X[i][1][0])*.5f;
        float w=live.X[i][1][0]-live.X[i][0][0];
        assert(fabsf(x-(tag%2?1:-1)*(tag>=70?.613f:.75f))<.0001f);
        assert(fabsf(w-(tag>=70?.07f:.17f))<.0001f);
        count++;
    }
    assert(count==4 && live.wall[group].m>AR_WM);
    puts("PASS mixed sizes, shared wall, offsets and fixed geometry");
}
