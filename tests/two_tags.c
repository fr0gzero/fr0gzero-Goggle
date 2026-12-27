/* Compare the existing mark and one with a smaller neighbour on a synthetic
   480x300 camera. Read square-on across a gap until the large tag clips. */
#include "ar/ar_tags.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static const uint64_t ids[]={
#include "ar/ar_codes.inc"
};
static unsigned char image[300][480];
static void tag(int id,float cx,float width) {
    for(int j=0;j<300;j++) for(int i=0;i<480;i++) {
        int x=(int)floorf((i-cx)*8/width+4), y=(int)floorf((j-150)*8/width+4);
        if(x<0||y<0||x>=8||y>=8) continue;
        image[j][i]=x&&x<7&&y&&y<7&&((ids[id]>>(35-((y-1)*6+x-1)))&1)?245:18;
    }
}
int main(int argc,char **argv) {
    if (argc==3) {
        for (int k=0;k<2;k++) {
            FILE *f=fopen(argv[k+1],"rb");
            if (!f || fread(image,1,sizeof image,f)!=sizeof image) return 1;
            fclose(f);
            const ar_img im={image[0],480,300,480};
            int expected[]={58+k,70+k};
            ar_tag found[8];
            int n=ar_tags_search(&im,NULL,expected,2,found,8);
            if(n!=2 || found[0].id==found[1].id) return 2;
            printf("PASS PDF page %d: tags %d %d\n",k+1,found[0].id,found[1].id);
        }
    }
    int want[]={58,59,70,71};
    for(int both=0;both<2;both++) {
        ar_img im={image[0],480,300,480};
        int hits=0,small=0,near=0;
        for(int mm=250;mm<=3000;mm+=10) {
            float scale=207.f/mm;
            memset(image,245,sizeof image);
            for(int k=0;k<2;k++) {
                int sign=k?1:-1;
                tag(58+k,240+sign*750*scale,170*scale);
                if(both)tag(70+k,240+sign*613*scale,70*scale);
            }
            ar_tag out[8];
            int n=ar_tags_search(&im,NULL,want,both?4:2,out,8);
            if(n>0) {
                if(!near)near=mm;
                hits++;
                int big=0;
                for(int i=0;i<n;i++) big+=out[i].id<70;
                small+=!big;
            }
        }
        printf("big%s: read %d/276, small only %d, closest %d mm\n",both?"+small":"",hits,small,near);
    }
}
