#include <stdio.h>
#include <string.h>
#include "ar/ar_tags.h"
int main(void){
    int w,h,top,ids[100]; unsigned char data[480*300];ar_tag out[8];
    if(scanf("P5 %d %d %d",&w,&h,&top)!=3||w<65||w>211||h<92||h>298||top!=255)return 1;
    getchar(); memset(data,255,sizeof data);
    for(int i=0;i<h;i++) if(fread(data+480*(i+(300-h)/2)+(480-w)/2,1,w,stdin)!=(unsigned)w)return 2;
    ar_img im={data,480,300,480};for(int i=0;i<100;i++)ids[i]=i;
    int n=0;
    for (int k=0;k<4 && !n;k++) n=ar_tags_search(&im,NULL,ids,100,out,8);
    const int native=n;
    if(!n) {
        /* Large, perfectly black shapes can have too little edge contrast per tile.
         * Try the second search scale with full resolution corner refinement. */
        unsigned char small[240*150];
        for(int y=0;y<150;y++)for(int x=0;x<240;x++){
            int i=2*x+960*y;
            small[y*240+x]=(data[i]+data[i+1]+data[i+480]+data[i+481]+2)/4;
        }
        ar_img half={small,240,150,240};
        for(int k=0;k<4 && !n;k++) n=ar_tags_search(&half,&im,ids,100,out,8);
    }
    printf("A4 page %dx%d on white with 100 possible IDs. Scale 1/%d, reads %d, ID %d\n",w,h,native?1:2,n,n?out[0].id:-1);
    return n!=1||out[0].id!=88;
}
