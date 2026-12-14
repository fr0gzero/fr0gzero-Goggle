/* Frog Zero FPV | Arcade sidebars. Logical pixels 160x720.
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
enum {FACE,THR,GFORCE,MOT,BRAND,TIMER,PACK,LINK,TEMP,MODE,COUNT};
static const int ypos[]={0,176,416,504, 0,54,190,366,502,586};
static const int heights[]={176,240,88,216, 54,136,176,136,84,134};
typedef struct {
    lv_obj_t *obj;
    lv_color_t *pixels;
    int key[6],w,h;
    bool valid;
} Panel;
typedef struct {
    Panel p[COUNT];
    lv_obj_t *seam;
    int gap,mode,prior;
    uint32_t enter,lastpop,celebrate;
    bool pb;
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
static void cell(int x,int y,int level,int color){
    rect(x+2,y,32,22,INK);rect(x,y+2,36,18,INK);rect(x+36,y+7,3,8,INK);
    rect(x+2,y+2,32,18,BG);
    int w=limit((level*28+50)/100,0,28);
    rect(x+4,y+4,w,14,color);
    if(w>4)rect(x+5,y+5,2,3,INK);
}
static void tower(int x,int y,int color){
    for(int a=0;a<3;a++)for(int t=-10;t<=10;t++){
        int r=7+5*a,d=(r*(100-t*t/2))/100,v=t*r/10;
        rect(x-d,y+v,2,2,color);rect(x+d-1,y+v,2,2,color);
    }
    rect(x-2,y-2,5,5,color);
    for(int j=0;j<40;j++){
        int w=j/3;
        rect(x-w,y+j+3,2,1,INK);rect(x+w,y+j+3,2,1,INK);
        if(j==36)rect(x-w,y+j+3,w*2,2,INK);
        if(j>9){int a=j<21?(j-10)-4:j-21-8;
            rect(x+a,y+j+3,2,1,INK);rect(x-a,y+j+3,2,1,INK);}
    }
}
static void cpu(int x,int y){
    rect(x,y,28,28,INK);rect(x+3,y+3,22,22,BG);
    for(int i=5;i<28;i+=6){rect(x+i,y-4,2,5,INK);rect(x+i,y+27,2,5,INK);
        rect(x-4,y+i,5,2,INK);rect(x+27,y+i,5,2,INK);}
}
static void portrait(int n){
    int w=scale(144),h=scale(150),x0=scale(8),y0=scale(18);
    for(int y=0;y<h;y++){
        const uint8_t *src=portraits[n]+(y*150/h)*144;
        lv_color_t *dst=pen->pixels+(y+y0)*pen->w+x0;
        for(int x=0;x<w;x++){
            unsigned i=src[x*144/w];
            if(i)dst[x].full=portrait_rgb[i];
        }
    }
}
static int mixrgb(int c1,int c2,int t,int n){   /* c2 weighted t/n */
    int r=((c1>>16&255)*(n-t)+(c2>>16&255)*t)/n,g=((c1>>8&255)*(n-t)+(c2>>8&255)*t)/n,b=((c1&255)*(n-t)+(c2&255)*t)/n;
    return r<<16|g<<8|b;
}
static void draw(int k,const int *v){
    char b[48];
    int a=v[0],z=v[1],h=heights[k];
    rect(0,0,160,h,BG);
    /* fr0gOS 6.1: low cell beats in the pack panel's frame (lub-dub, the 5.9 heartbeat) */
    bevel(3,2,154,h-4,k==FACE&&z==2?AMBER:k==FACE&&z==0?0x33814b:k==PACK&&v[3]?mixrgb(EDGE,RED,v[3],15):EDGE,3);
    switch(k){
    case FACE:
        portrait(a);
        if(z!=1){
            rect(12,9,34,12,BG);
            label(30,11,36,1,1,z==2?AMBER:GREEN,z==2?"CRASH":"SAFE");
        }
        break;
    case THR:
        for(int i=0;i<12;i++)rect(30,178-15*i,100,12,i*100+50<a*12?GREEN:DARK);
        for(int i=0;i<2;i++){int x=23+112*i;rect(x,16,2,171,INK);rect(x-i*4,13,6,3,INK);rect(x-i*4,187,6,3,INK);}
        snprintf(b,sizeof b,"%d%%",a);label(80,195,140,8,5,INK,b);break;
    case GFORCE:
        label(23,16,23,4,4,VIOLET,"G");
        snprintf(b,sizeof b,"%d.%dG",a/10,a%10);label(99,16,99,5,4,INK,b);
        bevel(13,52,134,24,INK,2);
        for(int i=0;i<10;i++)rect(17+13*i,56,11,16,i*5+2<a?VIOLET:DARK);
        break;
    case MOT:
        label(80,16,130,2,2,INK,"MOTOR RPM");
        for(int i=0;i<4;i++){
            int y=46+i*41,r=limit(v[i],0,99999);
            snprintf(b,sizeof b,"M%d",i+1);label(28,y,30,2,2,INK,b);
            snprintf(b,sizeof b,"%d",r);label(111,y,76,2,2,r?INK:0x909098,b);
            for(int j=0;j<16;j++)rect(16+j*8,y+19,7,9,j*ZERO_RPM_MAX<r*16?(v[4]?AMBER:GREEN):DARK);
        }break;
    case BRAND:
        flag(13,20);flag(125,20);label(80,16,86,2,3,GREEN,"fr0gOS");break;
    case TIMER:
        if(a==1){rect(18,16,12,8,RED);rect(20,14,8,12,RED);}
        label(a?62:80,14,100,2,2,a==1?RED:a?AMBER:INK,a==1?"REC":a?"NO SD":"FLIGHT");
        snprintf(b,sizeof b,"%d:%02d",z/60,z%60);
        label(80,47,136,7,10,INK,b);break;
    case PACK:{
        int col=v[2]==2?RED:v[2]==1?AMBER:a<=350?AMBER:GREEN;
        int amount=limit((a-330)*400/90,0,400);
        for(int i=0;i<4;i++)cell(13,19+i*38,limit(amount-(3-i)*100,0,100),col);
        if(a>0)snprintf(b,sizeof b,"%d.%02dV",a/100,a%100);
        else strcpy(b,"--V");
        label(103,39,92,4,4,v[2]?col:INK,b);
        rect(59,85,88,2,INK);
        snprintf(b,sizeof b,"%d",z);
        label(87,110,58,3,3,INK,b);label(133,115,33,2,2,INK,"mAh");
        break;}
    case LINK:{
        int col=a<50?RED:a<70?AMBER:GREEN;
        tower(30,51,col);
        for(int i=0;i<4;i++)rect(50+i*7,67-8*i,5,8+i*8,a>i*25?col:DARK);
        snprintf(b,sizeof b,"LQ %d",a);
        label(113,33,68,2,3,a<70?col:INK,b);
        rect(83,73,61,2,INK);
        if(v[2])snprintf(b,sizeof b,"ANALOG");
        else if(z<0)strcpy(b,"VIDEO --");
        else snprintf(b,sizeof b,"VIDEO %d/8",z);
        label(99,91,100,2,2,!v[2]&&z<4?RED:INK,b);
        break;}
    case TEMP:
        cpu(18,28);
        if(a>0)snprintf(b,sizeof b,"FC %d\260C",a);
        else strcpy(b,"FC --");
        label(101,32,93,2,3,a>80?RED:INK,b);break;
    case MODE:{
        const char *mode=(a&64)?"CRASH":!(a&1)?"SAFE":(a&8)?"ANGLE":(a&16)?"HORZ":"ACRO";
        int c=(a&64)?AMBER:GREEN;
        bevel(11,18,83,48,c,2);label(52,32,76,3,3,c,mode);
        bevel(99,18,50,48,(a&32)?GREEN:EDGE,2);label(124,32,44,2,3,(a&32)?GREEN:0x92939b,"AIR");
        rect(15,80,130,2,DARK);label(80,95,133,2,2,INK,"FROG ZERO");
        label(80,114,45,1,1,GREEN,"FPV");
        break;}
    }
}
static void update(Arcade *u,int k,int a,int b,int c,int d,int e){
    Panel *p=&u->p[k];
    int key[6]={a,b,c,d,e,0};
    if(p->valid&&!memcmp(p->key,key,sizeof key))return;
    memcpy(p->key,key,sizeof key);p->valid=true;pen=p;draw(k,key);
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
        lv_obj_set_pos(p->obj,k>=BRAND?w*7:0,scale(ypos[k]));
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
void zero_tick(int f,uint32_t ms,int core,int battery,uint32_t recovered,int beat){
    Arcade *u=&ui[f];
    int gap=f?(D.analog?15:8):(D.analog?10:5);
    if(gap!=u->gap){
        u->gap=gap;lv_obj_set_size(u->seam,gap,f?1080:720);
        lv_obj_set_pos(u->seam,(f?1680:1120)-gap,0);
    }
    int mode=(D.flags&64)?2:(D.flags&1)?1:0;
    int frame=face(u,ms,mode,battery,recovered);
    int thr=fr0g_rs_fresh()?(int)lrintf((fr0g_rs(1)+1)*50):D.thr;
    float cv=fr0g_batt_cv();
    int voltage=cv>0?(int)lrintf(cv*100):D.cv;
    update(u,FACE,frame,mode,0,0,0);
    update(u,THR,limit(thr,0,100),0,0,0,0);
    update(u,GFORCE,limit(D.g10,0,999),0,0,0,0);
    update(u,MOT,D.mot[0],D.mot[1],D.mot[2],D.mot[3],mode==2);
    update(u,BRAND,0,0,0,0,0);
    update(u,TIMER,FG.nosd?2:FG.rec?1:0,limit(D.tenths/10,0,59999),0,0,0);
    update(u,PACK,limit(voltage,0,999),limit(D.mah,0,99999),battery,limit(beat,0,15),0);
    update(u,LINK,limit(D.lq,0,100),limit(FG.vlq,-1,8),D.analog,0,0);
    update(u,TEMP,core,0,0,0,0);
    update(u,MODE,D.flags&121,0,0,0,0);
}
