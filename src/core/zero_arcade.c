/* Frog Zero FPV | Arcade sidebars. Logical pixels 160x720.
 * fr0gOS 6.2: the "Max" layout Tom picked - the kit's panels fused with everything Apex showed: both sticks with
 * trails, the combat log, G trace, cell trend, draw, link history and temps, specs and the goggle; no antenna
 * tower; the throttle labelled; FR0GZERO as one word in the footer.
 * Each panel has a separate change key and opaque canvas. No LVGL shadow,
 * transform, per-pixel alpha, asset loader, heap allocation or file I/O in tick.
 */
#include "zero_arcade.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "zero_font.inc"
#include "zero_sprites.inc"
#include "zero_clips.inc"
#include <stdlib.h>
#define BG 0x07080a
#define INK 0xfff1d5
#define EDGE 0x474951
#define DARK 0x303138
#define GREEN 0x25f438
#define VIOLET 0xba32f9
#define AMBER 0xffba34
#define RED 0xff3030
#ifndef ZERO_RPM_MAX
#define ZERO_RPM_MAX 45000
#endif
#ifndef ZERO_IDLE
#define ZERO_IDLE 1
#endif
#define GREY 0x909098
enum {FACE,THR,GFORCE,STL,MOT,SPEC, TIMER,PACK,LINK,STR,LOGP,MODE,COUNT};
#define RIGHT0 TIMER
/* 6.5: the stick panels grow (176, the gimbal 118 across), the pack panel takes the four little cells back */
static const int ypos[]={0,144,210,310,486,614, 0,104,254,378,554,654};
static const int heights[]={144,66,100,176,128,106, 104,150,124,176,100,66};
typedef struct {
    lv_obj_t *obj;
    lv_color_t *pixels;
    int key[8],w,h;
    bool valid;
} Panel;
typedef struct {
    Panel p[COUNT];
    lv_obj_t *seam;
    int gap,mode,prior;
    uint32_t enter,lastpop,celebrate;
    bool pb;
    float tx[2][16],ty[2][16]; /* the sticks' trails (6.5: 16 samples, 25 ms apart) */
    float amt;                 /* 6.5: the four little cells' shown charge 0..400, eases (drains, charges up) */
    float pk;                  /* 6.5: throttle peak hold */
    uint32_t pk_t;
    uint32_t tlast;
    int tseq;
} Arcade;
static Arcade ui[2];
static lv_color_t hd[320*720],full[480*1080];
static Panel *pen;
static int scale(int x){return pen->w==160?x:(3*x+1)/2;}
static int limit(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static void rect(int x,int y,int w,int h,int rgb){
    int x1=limit(scale(x),0,pen->w),x2=limit(scale(x+w),0,pen->w);
    int y1=limit(scale(y),0,pen->h),y2=limit(scale(y+h),0,pen->h);
    lv_color_t color=lv_color_hex(rgb);
    for(int j=y1;j<y2;j++)for(int i=x1;i<x2;i++)pen->pixels[j*pen->w+i]=color;
}
static void bevel(int x,int y,int w,int h,int c,int d){
    rect(x+6,y,w-12,h,c);rect(x+3,y+3,w-6,h-6,c);rect(x,y+6,w,h-12,c);
    rect(x+6,y+d,w-12,h-2*d,BG);rect(x+3+d,y+3,w-6-2*d,h-6,BG);
    rect(x+d,y+6,w-2*d,h-12,BG);
}
static int glyph(int x,int y,unsigned char ch,int sx,int sy,int color,bool draw){
    int a=5,b=0;
    for(int i=0;i<5;i++)for(int r=0;r<7;r++)
        if(font[ch][r]&(16>>i)){if(i<a)a=i;if(i>b)b=i;}
    if(a>b)return 3*sx;
    if(draw)for(int i=a;i<=b;i++)for(int r=0;r<7;r++)
        if(font[ch][r]&(16>>i))rect(x+(i-a)*sx,y+r*sy,sx,sy,color);
    return (b-a+2)*sx;
}
static int length(const char *str,int sx){
    int w=0;while(*str)w+=glyph(0,0,(unsigned char)*str++,sx,1,0,false);
    return w?w-sx:0;
}
static void label(int cx,int y,int maxw,int sx,int sy,int color,const char *str){
    while(sx>1&&length(str,sx)>maxw)sx--;
    int x=cx-length(str,sx)/2;
    while(*str)x+=glyph(x,y,(unsigned char)*str++,sx,sy,color,true);
}
static void flag(int x,int y){
    for(int j=0;j<3;j++)for(int i=0;i<5;i++)
        if((i+j)%2==0)rect(x+i*4+(2-j),y+j*4,4,4,0xb0b0b0);
}
/* 6.2: the kit's big cell, antenna tower and CPU chip are gone; Max draws smaller ones below */
static const zero_in_t *zin;   /* this tick's extra telemetry (histories, sticks, specs) */
static Arcade *cur;
static void portrait(int n,int y0u,int rows){   /* the face, cropped to rows, top at y0u */
    int w=scale(144),h=scale(rows),x0=scale(8),y0=scale(y0u);
    for(int y=0;y<h;y++){
        const uint8_t *src=portraits[n]+(y*rows/h)*144;
        lv_color_t *dst=pen->pixels+(y+y0)*pen->w+x0;
        for(int x=0;x<w;x++){
            unsigned i=src[x*144/w];
            if(i)dst[x].full=portrait_rgb[i];
        }
    }
}
static int txt(int x,int y,int sx,int sy,int color,const char *str,bool right){   /* left (or right) aligned */
    if(right)x-=length(str,sx);
    while(*str)x+=glyph(x,y,(unsigned char)*str++,sx,sy,color,true);
    return x;
}
static void cpu_s(int x,int y,int n){
    rect(x,y,n,n,INK);rect(x+3,y+3,n-6,n-6,BG);
    for(int i=5;i<n;i+=6){rect(x+i,y-4,2,5,INK);rect(x+i,y+n-1,2,5,INK);
        rect(x-4,y+i,5,2,INK);rect(x+n-1,y+i,5,2,INK);}
}
static void bars4(int x,int y,int lq,int color,int h){   /* signal bars, no tower */
    for(int i=0;i<4;i++){int bh=8+i*(h-8)/3;rect(x+i*7,y+h-bh,5,bh,lq>i*25?color:DARK);}
}
static void chip(int x,int y,int w,int h,int c,const char *t,int sx,int sy,bool on){
    bevel(x,y,w,h,on?c:EDGE,2);
    label(x+w/2,y+(h-7*sy)/2,w-8,sx,sy,on?c:0x92939b,t);
}
static int mixc(int a,int b,int t){   /* b weighted t/255 */
    return (((a>>16&255)*(255-t)+(b>>16&255)*t)/255)<<16|(((a>>8&255)*(255-t)+(b>>8&255)*t)/255)<<8|(((a&255)*(255-t)+(b&255)*t)/255);
}
static void gimbal(int x,int y,int n,float sx,float sy,int k){   /* 6.5: bigger, a pixel comet trail, more life */
    rect(x,y,n,n,INK);rect(x+2,y+2,n-4,n-4,BG);
    int m=n/2;
    float r=(n-18)/2.0f;
    int px=(int)lrintf(x+m+sx*r),py=(int)lrintf(y+m-sy*r);
    if(k==0){   /* throttle: a dithered fill rising from the floor to the throttle line */
        for(int yy=py+1;yy<y+n-3;yy+=2)rect(x+3,yy,n-6,1,0x10301a);
    }
    for(int i=4;i<n-4;i+=6){rect(x+i,y+m,3,1,DARK);rect(x+m,y+i,1,3,DARK);}
    for(int q=n/4;q<n;q+=n/2){rect(x+q,y+4,1,2,DARK);rect(x+q,y+n-6,1,2,DARK);rect(x+4,y+q,2,1,DARK);rect(x+n-6,y+q,2,1,DARK);}
    /* dotted crosshair through the puck, and rulers on the frame at its x and y */
    for(int i=4;i<n-4;i+=4){rect(x+i,py,2,1,0x2a3a2c);rect(px,y+i,1,2,0x2a3a2c);}
    rect(px-2,y+3,5,2,GREEN);rect(px-2,y+n-5,5,2,GREEN);rect(x+3,py-2,2,5,GREEN);rect(x+n-5,py-2,2,5,GREEN);
    /* the stop: full deflection lights the frame's edge */
    if(sx>0.93f)rect(x+n-3,py-14,2,28,GREEN);
    if(sx<-0.93f)rect(x+1,py-14,2,28,GREEN);
    if(sy>0.93f)rect(px-14,y+1,28,2,GREEN);
    if(sy<-0.93f&&k)rect(px-14,y+n-3,28,2,GREEN);
    /* the trail: joined segments, oldest dimmest, thickening toward the puck */
    int ox=-1,oy=-1;
    for(int i=15;i>=0;i--){
        const int tx=(int)lrintf(x+m+cur->tx[k][i]*r),ty=(int)lrintf(y+m-cur->ty[k][i]*r);
        if(ox>=0){
            const int c=mixc(BG,GREEN,(int)(40+200*(15-i)/15)),w=i<5?3:2;
            const int st=abs(tx-ox)>abs(ty-oy)?abs(tx-ox):abs(ty-oy);
            for(int j=0;j<=st;j++){const int qx=ox+(tx-ox)*j/(st?st:1),qy=oy+(ty-oy)*j/(st?st:1);rect(qx-w/2,qy-w/2,w,w,c);}
        }
        ox=tx,oy=ty;
    }
    /* on a fast move, two ghost pucks hang back along the path */
    const float sp=fabsf(cur->tx[k][0]-cur->tx[k][4])+fabsf(cur->ty[k][0]-cur->ty[k][4]);
    if(sp>0.35f)for(int g=4;g<=8;g+=4){
        const int gx=(int)lrintf(x+m+cur->tx[k][g]*r),gy=(int)lrintf(y+m-cur->ty[k][g]*r);
        rect(gx-4,gy-4,8,8,g==4?0x1f6b32:0x154a23);
    }
    rect(px-7,py-7,14,14,BG);rect(px-6,py-6,12,12,GREEN);rect(px-4,py-4,8,8,INK);rect(px-2,py-2,4,4,GREEN);
    if(sp>0.35f){rect(px-9,py-1,2,2,GREEN);rect(px+7,py-1,2,2,GREEN);rect(px-1,py-9,2,2,GREEN);rect(px-1,py+7,2,2,GREEN);}
}
static void cell_small(int x,int y,int level,int color){
    rect(x+1,y,24,16,INK);rect(x,y+1,26,14,INK);rect(x+26,y+5,2,6,INK);
    rect(x+2,y+2,22,12,BG);
    int w=limit((level*20+50)/100,0,20);
    rect(x+3,y+3,w,10,color);
}
static void trace(int x,int y,int w,int h,const float *v,int n,float lo,float hi,int color,int fillc){
    rect(x,y,w,h,0x101116);
    for(int k=0;k<w;k+=8)rect(x+k,y+h/2,3,1,DARK);
    if(!v||n<2)return;
    int prev=-1;
    for(int i=0;i<w;i++){
        float f=v[i*(n-1)/(w>1?w-1:1)];
        f=f<lo?lo:f>hi?hi:f;
        int yy=y+h-2-(int)((f-lo)/(hi-lo)*(h-4));
        if(fillc>=0)rect(x+i,yy,1,y+h-yy,fillc);
        if(prev>=0){int a=prev<yy?prev:yy,b=prev<yy?yy:prev;rect(x+i,a,1,b-a+1,color);}
        else rect(x+i,yy,1,1,color);
        prev=yy;
    }
}
static void draw(int k,const int *v){
    char b[48];
    int a=v[0],z=v[1],h=heights[k];
    rect(0,0,160,h,BG);
    /* low cell beats in the pack panel's frame (lub-dub, the 5.9 heartbeat) */
    bevel(3,2,154,h-4,k==FACE&&z==2?AMBER:k==FACE&&z==0?0x33814b:k==PACK&&(v[3]&15)?mixc(EDGE,RED,(v[3]&15)*17):EDGE,3);
    switch(k){
    case FACE:
        portrait(a,10,128);   /* cropped at the chest so the whole head fits the frame */
        if(z!=1){
            rect(12,9,34,12,BG);
            label(30,11,36,1,1,z==2?AMBER:GREEN,z==2?"CRASH":"SAFE");
        }
        break;
    case THR:
        txt(14,12,1,2,INK,"THROTTLE",false);
        snprintf(b,sizeof b,"%d%%",a);txt(147,8,3,3,INK,b,true);
        {   /* 6.5: the top lit segment burns white, a peak-hold segment hangs for a second, a punch lights the lot */
            int top=-1;
            for(int i=0;i<12;i++)if(i*100+50<a*12)top=i;
            for(int i=0;i<12;i++){
                int c=i<=top?(i==top?INK:(v[2]?mixc(GREEN,INK,110):GREEN)):(i==z&&z>top?AMBER:DARK);
                rect(14+i*11,38,9,18,c);
            }
        }
        break;
    case GFORCE:
        txt(14,14,3,3,VIOLET,"G",false);
        snprintf(b,sizeof b,"%d.%dG",a/10,a%10);txt(108,14,3,3,INK,b,true);
        txt(145,13,1,1,GREY,"PK",true);
        if(z>10){snprintf(b,sizeof b,"%d.%d",z/10,z%10);txt(145,23,1,2,VIOLET,b,true);}
        for(int i=0;i<10;i++)rect(14+13*i,46,11,12,i*5+2<a?VIOLET:DARK);
        trace(14,66,132,h-78,zin?zin->hg:NULL,zin?zin->hn:0,0.5f,3.0f,VIOLET,0x3a1450);
        break;
    case STL:case STR:{
        bool L=k==STL;
        txt(14,12,1,2,INK,"STICK",false);txt(147,12,1,2,GREY,L?"THR/YAW":"ROLL/PITCH",true);
        float sx=zin?zin->st[L?0:2]:0,sy=zin?zin->st[L?1:3]:0;
        gimbal(21,30,118,sx,sy,L?0:1);
        int yy=156;
        int q0=L?(int)lrintf((sy+1)*50):(int)lrintf(sx*100),q1=L?(int)lrintf(sx*100):(int)lrintf(sy*100);
        txt(14,yy,1,2,GREY,L?"THR":"ROL",false);
        if(L)snprintf(b,sizeof b,"%d",q0);else snprintf(b,sizeof b,"%+d",q0);
        txt(72,yy,2,2,INK,b,true);
        txt(86,yy,1,2,GREY,L?"YAW":"PIT",false);
        snprintf(b,sizeof b,q1>=-1&&q1<=1?"0":"%+d",q1);txt(147,yy,2,2,INK,b,true);
        break;}
    case MOT:
        txt(14,11,1,2,INK,"MOTOR RPM",false);flag(125,11);
        for(int i=0;i<4;i++){
            int cy=32+i*24,r=limit(v[i],0,99999);
            snprintf(b,sizeof b,"M%d",i+1);txt(14,cy,1,2,GREY,b,false);
            snprintf(b,sizeof b,"%d",r);txt(80,cy-1,1,2,r?INK:GREY,b,true);
            for(int j=0;j<8;j++)rect(86+j*8,cy,7,13,j*ZERO_RPM_MAX<r*8?(v[4]?AMBER:GREEN):DARK);
        }break;
    case SPEC:
        flag(13,14);
        if(zin){
            label(92,14,96,1,2,INK,zin->model);
            label(80,34,136,1,2,GREY,zin->spec1);
            label(80,52,136,1,2,GREY,zin->spec2);
            snprintf(b,sizeof b,"GOG %s   %s",FG.gbat,FG.clock);label(80,70,136,1,2,GREY,b);
        }
        break;
    case TIMER:
        flag(13,14);flag(125,14);label(80,11,86,2,2,GREEN,"fr0gOS");
        if(a==1){rect(18,40,10,8,RED);rect(20,38,6,12,RED);}
        txt(a==1?34:18,38,2,2,a==1?RED:a?AMBER:INK,a==1?"REC":a?"NO SD":"FLIGHT",false);
        snprintf(b,sizeof b,".%d",v[2]);txt(146,38,1,2,GREY,b,true);
        snprintf(b,sizeof b,"%d:%02d",z/60,z%60);
        label(80,54,136,6,6,INK,b);break;
    case PACK:{   /* 6.4 power cluster (Tom's pick C): the quad's cell is the hero, radio and goggle ride below as pips */
        int col=v[2]==2?RED:v[2]==1?AMBER:a<=350?AMBER:GREEN;
        txt(14,12,1,2,GREY,"QUAD",false);
        snprintf(b,sizeof b,"%d.%dA  %d mAh",v[4]/10,v[4]%10,z);txt(147,19,1,1,GREY,b,true);
        if(a>0)snprintf(b,sizeof b,"%d.%02dV",a/100,a%100);
        else strcpy(b,"--V");
        txt(14,30,3,4,v[2]?col:INK,b,false);
        {   /* 6.5: the four little cells are back - they drain left to right, and charge up when the pack goes in */
            const int amount=v[3]>>4,charging=(v[3]>>14)&1;
            for(int i=0;i<4;i++){
                const int lv=limit(amount-i*100,0,100);
                cell_small(14+i*34,64,lv,col);
                if(charging&&lv>0&&lv<100)rect(14+i*34+3+limit((lv*20+50)/100,0,20)-1,67,1,10,INK);   /* the filling edge glints */
            }
        }
        for(int k=0;k<2;k++){   /* RAD, GOG: v[5] radio cV, v[6] goggle cV, v[7] bits: have, low (radio 1/2, goggle 4/8), cells */
            const int y=88+k*26,cv=v[5+k],have=(v[7]>>(k*2))&1,low=(v[7]>>(k*2+1))&1,cells=(v[7]>>(8+k*4))&15;
            const int c=low?RED:GREY;
            static const char *const ic[2][5]={{"..1..","..1..","11111","1.1.1","11111"},{".....","11111","1.1.1","11111","....."}};
            for(int j=0;j<5;j++)for(int i=0;i<5;i++)if(ic[k][j][i]=='1')rect(14+i*2,y+3+j*2,2,2,low?RED:GREY);
            txt(28,y,1,2,c,k?"GOG":"RAD",false);
            if(!have){txt(147,y,2,2,DARK,"--",true);for(int i=0;i<5;i++)rect(52+i*11,y+4,9,6,DARK);continue;}
            const int pct=limit((cv*10/(cells?cells:1)-3300)*100/900,0,100);
            if(low){snprintf(b,sizeof b,"LOW %d%%",pct);txt(52,y,1,2,RED,b,false);}
            else{const int lit=(pct*5+50)/100;for(int i=0;i<5;i++)rect(52+i*11,y+4,9,6,i<lit?(pct<=25?AMBER:GREEN):DARK);}
            snprintf(b,sizeof b,"%d.%d",cv/100,cv%100/10);txt(147,y,2,2,low?RED:INK,b,true);
        }
        break;}
    case LINK:{
        int col=a<50?RED:a<70?AMBER:GREEN;
        bars4(14,12,a,col,30);
        snprintf(b,sizeof b,"LQ %d",a);txt(147,11,2,3,a<70?col:INK,b,true);
        if(v[3]){snprintf(b,sizeof b,"%ddBm",v[3]);txt(147,35,1,2,GREY,b,true);}
        rect(14,50,133,2,DARK);
        txt(14,56,2,2,INK,v[2]?"ANALOG":"VIDEO",false);
        if(!v[2]){if(z<0)strcpy(b,"--");else snprintf(b,sizeof b,"%d/8",z);txt(147,56,2,2,z>=0&&z<4?RED:INK,b,true);}
        if(zin&&zin->hl){   /* the last 32 LQ samples */
            int n=zin->hn;
            for(int i=0;i<32;i++){
                int q=(int)zin->hl[n-32+i],bh=limit(q/10,1,10);
                rect(15+i*4,88-bh,3,bh,q>=70?GREEN:q>=50?AMBER:RED);
            }
        }
        rect(14,91,133,2,DARK);
        cpu_s(19,99,15);
        if(v[4]>0)snprintf(b,sizeof b,"FC %d",v[4]);else strcpy(b,"FC --");
        txt(46,99,2,2,v[4]>80?RED:INK,b,false);
        if(zin&&zin->vtx8>0){snprintf(b,sizeof b,"VTX %d/8",zin->vtx8);txt(147,100,1,2,zin->vtx8>=7?RED:GREY,b,true);}
        break;}
    case LOGP:
        txt(14,12,1,2,INK,"LOG",false);flag(125,12);
        for(int i=0;i<4&&i<n_ev;i++){
            int y=30+i*16;
            char e[24];
            snprintf(b,sizeof b,"%d:%02d",EV[i].tenths/600,(EV[i].tenths/10)%60);
            txt(14,y,1,2,GREY,b,false);
            snprintf(e,sizeof e,"%.23s",EV[i].e);
            char *md=strstr(e," MODE");if(md)*md=0;
            bool pb=strstr(EV[i].e,"PB")!=NULL,bad=strstr(EV[i].e,"CRASH")||strstr(EV[i].e,"IMPACT")||strstr(EV[i].e,"LOST");
            bool on=!strcmp(EV[i].v,"ON");
            int c=bad?RED:pb?VIOLET:on?GREEN:INK;
            int x=txt(44,y,1,2,c,e,false);
            if(EV[i].v[0]){int w=length(EV[i].v,1);if(147-w>x+4)txt(147,y,1,2,pb?AMBER:on?GREEN:GREY,EV[i].v,true);}
        }
        break;
    case MODE:{
        const char *mode=(a&64)?"CRASH":!(a&1)?"SAFE":(a&8)?"ANGLE":(a&16)?"HORZ":"ACRO";
        int c=(a&64)?AMBER:GREEN;
        chip(11,8,83,32,c,mode,3,3,true);
        chip(99,8,50,32,GREEN,"AIR",2,3,(a&32)!=0);
        /* FR0GZERO as one word, the zero lit green so it reads as a zero; FPV after it */
        static const char *pt[4]={"FR","0","GZERO"," FPV"};
        static const int pc[4]={INK,GREEN,INK,GREEN},ps[4]={2,2,2,1};
        int w=0;for(int i=0;i<4;i++)w+=length(pt[i],ps[i])+ps[i];
        int x=80-(w-1)/2;
        for(int i=0;i<4;i++)x=txt(x,46,ps[i],2,pc[i],pt[i],false)+ps[i];
        break;}
    }
}
static void update_(Arcade *u,int k,const int *key){   /* redraw a panel only when its key moved */
    Panel *p=&u->p[k];
    if(p->valid&&!memcmp(p->key,key,sizeof p->key))return;
    memcpy(p->key,key,sizeof p->key);p->valid=true;pen=p;cur=u;draw(k,key);
    lv_obj_invalidate(p->obj);
}
void zero_create(int f,lv_obj_t *root){
    Arcade *u=&ui[f];
    memset(u,0,sizeof *u);u->mode=-1;
    lv_color_t *mem=f?full:hd;
    int w=f?240:160;
    u->seam=lv_obj_create(root);lv_obj_remove_style_all(u->seam);
    lv_obj_set_style_bg_color(u->seam,lv_color_hex(BG),0);
    lv_obj_set_style_bg_opa(u->seam,255,0);
    for(int k=0;k<COUNT;k++){
        Panel *p=&u->p[k];p->w=w;pen=p;p->h=scale(heights[k]);
        p->pixels=mem;mem+=w*p->h;
        p->obj=lv_canvas_create(root);
        lv_canvas_set_buffer(p->obj,p->pixels,w,p->h,LV_IMG_CF_TRUE_COLOR);
        lv_obj_set_pos(p->obj,k>=RIGHT0?w*7:0,scale(ypos[k]));
    }
}
static int play(int clip,uint32_t t){
    const Animation *a=&clips[clip];
    t%=a->duration;
    int l=0,r=a->count-1;
    while(l<r){int m=(l+r)/2;if(t<a->seq[m].end)r=m;else l=m+1;}
    return a->seq[l].id;
}
static int face(Arcade *u,uint32_t ms,int mode,int bat,uint32_t rec){
    if(mode!=u->mode){
        u->prior=u->mode;u->mode=mode;u->enter=ms;u->pb=false;
        u->lastpop=(uint32_t)F3.pop_seq;
    }
    uint32_t t=ms-u->enter;
    if(mode==2){
        if(t<clips[IMPACT].duration)return play(IMPACT,t);
        return play(CRASH_LOOP,t-clips[IMPACT].duration);
    }
    if(mode==0){
        if(!ZERO_IDLE)return 16;
        if(t<clips[PARK].duration)return play(PARK,t);
        return play(REST,t-clips[PARK].duration);
    }
    if(u->lastpop!=(uint32_t)F3.pop_seq){
        u->lastpop=(uint32_t)F3.pop_seq;
        if(F3.pop_kind==F3_POP_PB||F3.pop_kind==F3_POP_TRICK)
            u->pb=true,u->celebrate=ms;
    }
    if(bat==2)return play(WARNING,t);
    if(rec&&ms-rec<clips[RECOVER].duration)return play(RECOVER,ms-rec);
    if(t<clips[LAUNCH].duration)return play(LAUNCH,t);
    if(u->pb&&ms-u->celebrate<clips[WIN].duration)return play(WIN,ms-u->celebrate);
    if(bat)return play(CAUTION,t);
    if(D.g10>=35)return play(LOAD,t);
    return ZERO_IDLE?play(FLIGHT,t-clips[LAUNCH].duration):0;
}
void zero_show(int f,bool on){
    Arcade *u=&ui[f];
    if(!u->p[0].obj)return;
    for(int k=0;k<COUNT;k++)
        if(lv_obj_has_flag(u->p[k].obj,LV_OBJ_FLAG_HIDDEN)==on){
            if(on)lv_obj_clear_flag(u->p[k].obj,LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(u->p[k].obj,LV_OBJ_FLAG_HIDDEN);
        }
    if(lv_obj_has_flag(u->seam,LV_OBJ_FLAG_HIDDEN)==on){
        if(on)lv_obj_clear_flag(u->seam,LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(u->seam,LV_OBJ_FLAG_HIDDEN);
    }
}
#define update(u,k,...) update_(u,k,(const int[8]){__VA_ARGS__})
static int qs(float v){return (int)lrintf(v*100);}
void zero_tick(int f,uint32_t ms,const zero_in_t *in){
    Arcade *u=&ui[f];
    zin=in;cur=u;
    int gap=f?(D.analog?15:8):(D.analog?10:5);
    if(gap!=u->gap){
        u->gap=gap;lv_obj_set_size(u->seam,gap,f?1080:720);
        lv_obj_set_pos(u->seam,(f?1680:1120)-gap,0);
    }
    if(!u->tlast||ms-u->tlast>=25){   /* the sticks' trails: a sample every 25 ms */
        for(int k=0;k<2;k++){
            memmove(u->tx[k]+1,u->tx[k],sizeof(float)*15);memmove(u->ty[k]+1,u->ty[k],sizeof(float)*15);
            u->tx[k][0]=in->st[k*2];u->ty[k][0]=in->st[k*2+1];
        }
        u->tlast=ms|1;u->tseq++;
    }
    int mode=(D.flags&64)?2:(D.flags&1)?1:0;
    int frame=face(u,ms,mode,in->battery,in->recovered);
    int thr=fr0g_rs_fresh()?(int)lrintf((fr0g_rs(1)+1)*50):D.thr;
    float cv=fr0g_batt_cv();
    int voltage=cv>0?(int)lrintf(cv*100):D.cv;
    bool moving[2];
    for(int k=0;k<2;k++)moving[k]=fabsf(u->tx[k][15]-in->st[k*2])+fabsf(u->ty[k][15]-in->st[k*2+1])>0.02f;
    update(u,FACE,frame,mode,0,0,0);
    {   /* 6.5: throttle peak hold (falls after a second) and punch */
        static int lthr;static uint32_t lms,punch;
        thr=limit(thr,0,100);
        if(thr>=u->pk)u->pk=thr,u->pk_t=ms;
        else if(ms-u->pk_t>1000)u->pk=u->pk-0.06f*(ms-lms)<thr?thr:u->pk-0.06f*(ms-lms);
        if(lms&&ms>lms&&(thr-lthr)*1000/(int)(ms-lms)>300)punch=ms|1;
        lthr=thr,lms=ms;
        const int pseg=(int)(u->pk*12/100.0f-0.5f);
        update(u,THR,thr,pseg,punch&&ms-punch<250,0,0);
    }
    update(u,GFORCE,limit(D.g10,0,999),F3.peak_g10,in->seq,0,0);
    update(u,STL,qs(in->st[0]),qs(in->st[1]),moving[0]?u->tseq:0,0,0);
    update(u,MOT,D.mot[0],D.mot[1],D.mot[2],D.mot[3],mode==2);
    {   /* specs change rarely: key on a hash of the strings */
        unsigned hsh=5381;const char *ss[5]={in->model,in->spec1,in->spec2,FG.gbat,FG.clock};
        for(int i=0;i<5;i++)for(const char *c=ss[i];c&&*c;c++)hsh=hsh*33+(unsigned char)*c;
        update(u,SPEC,(int)(hsh&0x7fffffff),0,0,0,0);
    }
    update(u,TIMER,FG.nosd?2:FG.rec?1:0,limit(D.tenths/10,0,59999),D.tenths%10,0,0);
    {   /* 6.4: the radio's and goggle's packs ride in the pack panel too */
        const int bits=(in->radio.have?1:0)|(in->radio.low?2:0)|(in->gog.have?4:0)|(in->gog.low?8:0)|
                       ((in->radio.cells&15)<<8)|((in->gog.cells&15)<<12);
        /* the four little cells: ease toward the charge (a drain), and sweep up from empty when the pack goes in */
        static uint32_t lms;
        const float tgt=(float)limit((voltage-330)*400/90,0,400),dt=lms&&ms>lms?fminf((ms-lms)/1000.0f,0.1f):0;
        lms=ms;
        if(voltage<=0)u->amt=0;
        bool charging=false;
        if(u->amt<tgt-1){u->amt+=fminf(tgt-u->amt,700*dt);charging=true;}
        else u->amt+=(tgt-u->amt)*(1-expf(-dt/0.6f));
        update(u,PACK,limit(voltage,0,999),limit(D.mah,0,99999),in->battery,limit(in->beat,0,15)|((int)u->amt<<4)|(charging?1<<14:0),limit(in->da10,0,9999),
               in->radio.have?(int)lrintf(in->radio.v*100):0,in->gog.have?(int)lrintf(in->gog.v*100):0,bits);
    }
    update(u,LINK,limit(D.lq,0,100),limit(FG.vlq,-1,8),D.analog,D.rssi_dbm,in->core,in->vtx8,in->seq);
    update(u,STR,qs(in->st[2]),qs(in->st[3]),moving[1]?u->tseq:0,0,0);
    update(u,LOGP,n_ev,n_ev?(int)(EV[0].born&0x7fffffff):0,0,0,0);
    update(u,MODE,D.flags&121,0,0,0,0);
}
