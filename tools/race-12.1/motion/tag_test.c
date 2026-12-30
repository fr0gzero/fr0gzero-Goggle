#include "ar_tags.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ref_search(const ar_img *,const ar_img *,const int *,int,ar_tag *,int);
static uint8_t full[960*720], img[1024*360+16];
static uint32_t state=198271;
static uint8_t noise(void){state=1664525*state+1013904223;return state>>24;}
static const int want[]={0,1,2,7,11,13,14,20,31,34,37,55,60,61,98,99};

static void pattern(ar_img *im,int k){
    uint8_t *p=(uint8_t *)im->px;
    int id=want[k%16], cell=3+k%9, x0=24+k%69, y0=im->h<200 ? 13 : 68+k%49;
    uint64_t code=ar_tag_code(id);
    for(int y=0;y<im->h;y++)for(int x=0;x<im->w;x++){
        int value=225;
        switch(k%9){
        case 0:value=0;break;
        case 1:value=255;break;
        case 2:value=(x^y)&1?255:0;break;
        case 3:value=noise();break;
        case 4:value=75+(x+y)/12+noise()%10;break;
        case 5:value=((x>>2)^(y>>2))&1?81:116;break;
        default:{
            if(x>=x0&&x<x0+cell*8&&y>=y0&&y<y0+cell*8){
                int u=(x-x0)/cell,v=(y-y0)/cell;
                if(!u||u==7||!v||v==7||!(code & (1ull<<(35-((v-1)*6+u-1)))))value=23;
            }
            if(k%9==7)value+=noise()%8;
            if(k%9==8)value=80+value/5+noise()%3;
        }}
        p[y*im->stride+x]=(uint8_t)value;
        const int scale=im->w==240 ? 4 : 2;
        for(int j=0;j<scale;j++){
            int i=(y*scale+j)*960+x*scale;
            memset(full+i,value,scale);
        }
    }
}

int main(int argc,char **argv){
    ar_img a={img,480,300,480},b={full,960,600,960};
    ar_tag m[12],r[12];int found=0,frames=0;
    if(argc>1){
        int k=atoi(argv[1]);
        pattern(&a,k);
        int n=argc>2?ref_search(&a,NULL,want,16,m,12):ar_tags_search(&a,NULL,want,16,m,12);
        printf("%d tags\n",n);return 0;
    }
    for(int k=0;k<180;k++){
        a.px=img+k%16;
        a.stride=k%3==0?480:k%3==1?960:487;
        a.w=k<54?480:k<90?480-(k%39):k<120?240:480;
        a.h=k<54?300:k<90?300-(k%11):k<120?180:k<150?132:110;
        b.h=(a.w==240?4:2)*a.h;
        pattern(&a,k);
        for(int f=0;f<2;f++){
            const ar_img *big=f?&b:NULL;
            memset(r,0,sizeof r); memset(m,0,sizeof m);
            int n=ref_search(&a,big,want,16,r,12);
            int o=ar_tags_search(&a,big,want,16,m,12);
            assert(n==o); assert(!memcmp(m,r,sizeof m));
            frames++;found+=n;
        }
    }
    assert(found>20);
    printf("%d differential searches passed, %d exact tag matches\n",frames,found);
    return 0;
}
