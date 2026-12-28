#include "fr0g_ar_cowl.h"
#include "fr0g_ar_bar_art.h"
#include "ar/fd_draw.h"
#include <stdio.h>
#include <string.h>

uint32_t cowl_px[COWL_H][1280];
int16_t cowl_x[COWL_H][2][2];
static const ad_plane screen={&cowl_px[0][0],1280,{160,0,1120,COWL_H}};
static const uint8_t pool[AG_WEAPONS]={AG_SHELL,AG_BULLET,AG_RKT,AG_SHELL,AG_CELL,AG_CELL,AG_CELL,AG_CELL,AG_SHELL};
enum { AMMO,LEFT,NAME,RIGHT,HEALTH,KEY,PARTS };
static const int start[]={160,266,521,759,978,1078,1120};
static uint64_t prev[PARTS];

void cowl_init(void) {
    for(int i=0;i<COWL_H;i++) {
        cowl_x[i][0][0]=160; cowl_x[i][0][1]=640;
        cowl_x[i][1][0]=640; cowl_x[i][1][1]=1120;
    }
    memset(prev,0xff,sizeof prev);
}
static void centred(const char *s,int mid,int y,int k,uint32_t color) {
    fd_write(&screen,s,mid-fd_width(s,k)/2,y,k,color);
}
static void digits(int num,int mid,int y,int w,int h,int base) {
    char s[12];
    int n=snprintf(s,sizeof s,"%d",num);
    for(int i=0;i<n;i++) fd_blit(&screen,base+s[i]-'0',mid-n*w/2+i*w,y,w,h,0);
}
static void slot(const ar_game *g,int pos,int x,int width,int current) {
    const int weapon=AG_ORDER[pos], mid=x+width/2;
    bool active=weapon==current,locked=g->sky.on && pos>=g->sky.unlocked;
    fd_blit(&screen,FD_WELL,x,0,width,COWL_H,0);
    if(active) {
        for(int i=x+2;i<x+width-2;i++) cowl_px[1][i]=cowl_px[2][i]=0xffffbd40u;
    }
    const int id=fd_weapon(weapon);
    if(id>=0) fd_sprite(&screen,id,mid,19,width-6,22);
    else {
        /* Lightning and rail use their matching LibreQuake and Xonotic side views. */
        const int j=pos-1,w=BAR_GUN[j].w,h=BAR_GUN[j].h;
        for(int v=0;v<h;v++) for(int u=0;u<w;u++) {
            uint32_t color=BAR_GUN[j].px[v*w+u];
            if(color) cowl_px[19-h/2+v][mid-w/2+u]=color;
        }
    }
    if(locked) {
        for(int j=4;j<32;j++) for(int i=x+2;i<x+width-2;i++)
            cowl_px[j][i]=0xff000000u|((cowl_px[j][i]>>1)&0x7f7f7fu);
        centred("--",mid,36,1,0xffb5a99du);
    } else if(weapon==AG_SAW) centred("ON",mid,34,2,0xffffd475u);
    else digits(g->ammo[pool[weapon]],mid,34,9,13,FD_STYSNUM0);
    digits(pos+1, x+7,4,8,10,FD_STYSNUM0);
}
int cowl_step(const ar_game *g,uint32_t ms,cowl_box out[COWL_PARTS]) {
    const bool rage=g->sky.rage_at!=0;
    const int weapon=rage?AG_SAW:g->weapon,hp=g->hp>0?g->hp:0;
    const int count=weapon==AG_SAW?0:g->ammo[pool[weapon]];
    (void)ms;
    const uint64_t inv=(uint64_t)g->ammo[0]|(uint64_t)g->ammo[1]<<8|(uint64_t)g->ammo[2]<<16|
        (uint64_t)g->ammo[3]<<24|(uint64_t)weapon<<32|(uint64_t)g->sky.unlocked<<36|
        (uint64_t)g->sky.on<<50;
    const int left=g->sky.on && g->sky.phase==SKY_GUNS?1+g->sky.kills:0;   /* the kills so far, until the boss comes */
    const uint64_t now[PARTS]={count+256*weapon,inv,weapon+16*rage,inv,hp,g->keys+256*left};
    int n=0;
    for(int part=0;part<PARTS;part++) {
        if(now[part]==prev[part]) continue;
        prev[part]=now[part];
        const int x=start[part],w=start[part+1]-x,mid=x+w/2;
        if(part==LEFT || part==RIGHT) {
            int first=part==RIGHT?5:g->sky.on?0:1, end=part==LEFT?5:9;
            for(int i=first;i<end;i++) {
                int a=x+(i-first)*w/(end-first);
                slot(g,i,a,x+(i-first+1)*w/(end-first)-a,weapon);
            }
        } else {
            int bg=part==AMMO?FD_AMMOWELL:part==HEALTH?FD_HEALTHWELL:FD_WELL;
            fd_blit(&screen,bg,x,0,w,COWL_H,0);
            if(part==NAME) {
                const char *name=AG_NAME[weapon];
                int k=fd_width(name,3)<=w-8?3:2;
                centred(name,mid,(54-7*k)/2,k,rage?0xffff6b4bu:0xffffd680u);
            }
            if(part==AMMO) {
                if(weapon==AG_SAW) fd_sprite(&screen,FD_CSAWA0,mid,19,76,31);
                else digits(count,mid,5,24,29,FD_STTNUM0);
            }
            if(part==HEALTH) digits(hp,mid,5,24,29,FD_STTNUM0);
            if(part==KEY) {
                if(g->keys&2) fd_sprite(&screen,FD_BKEYA0,mid,27,29,42);
                else if(left) {
                    char t[12];
                    snprintf(t,sizeof t,"%d/%d",g->sky.kills,g->sky.need);
                    centred("BOSS",mid,15,1,0xffa89c8cu), centred(t,mid,29,fd_width(t,2)<=w-4?2:1,0xffe0b860u);
                } else centred("KEY",mid,23,1,0xffc2bcb2u);
            }
        }
        if(part==NAME) out[n++]=(cowl_box){640,COWL_Y0,x+w,720};
        out[n++]=(cowl_box){x,COWL_Y0,part==NAME?640:x+w,720};
    }
    return n;
}
