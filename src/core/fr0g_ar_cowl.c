#include "fr0g_ar_cowl.h"
#include "ar/fd_draw.h"
#include <string.h>

uint32_t cowl_px[COWL_H][1280];
int16_t cowl_x[COWL_H][2][2];
static const ad_plane screen={&cowl_px[0][0],1280,{160,0,1120,COWL_H}};
static const uint8_t pool[AG_WEAPONS]={AG_SHELL,AG_BULLET,AG_RKT,AG_SHELL,AG_CELL,AG_CELL,AG_SHELL};
/* 11.3: no more bar. Three small windows in the corners, and the rest of the picture is his (fr0g, 29 Dec: "back to minimal hud, based on recent doom") */
enum { HEALTH,WEAPON,AMMO,PARTS };
static const int box[PARTS][2]={{170,290},{872,992},{996,1110}};
static uint64_t prev[PARTS];

void cowl_init(void) {
    for(int i=0;i<COWL_H;i++) {
        cowl_x[i][0][0]=box[HEALTH][0]; cowl_x[i][0][1]=box[HEALTH][1];
        cowl_x[i][1][0]=box[WEAPON][0]; cowl_x[i][1][1]=box[AMMO][1];
    }
    memset(cowl_px,0,sizeof cowl_px);
    memset(prev,0xff,sizeof prev);
}
static uint32_t mix(uint32_t p,uint32_t c,int k) {   /* k of 16 */
    const uint32_t rb=((p&0xff00ffu)*(16-k)+(c&0xff00ffu)*k)>>4&0xff00ffu, g=((p&0xff00u)*(16-k)+(c&0xff00u)*k)>>4&0xff00u;
    return 0xff000000u|rb|g;
}
/* dark glass with its corners cut off, a line in the window's own colour along the foot. It lights up: gold for what he has just picked up, red when he is hit */
static void window_(int part,uint32_t line,int lit) {
    const int x0=box[part][0],x1=box[part][1];
    const uint32_t c=lit<0?0xffff2010u:0xffffc030u; const int k=(lit<0?-lit:lit)*3;
    for(int j=0;j<COWL_H;j++) for(int i=x0;i<x1;i++) {
        const int l=i-x0,r=x1-1-i,t=j,b=COWL_H-1-j,h=l<r?l:r,v=t<b?t:b;
        uint32_t p=0;
        if(h+v>=8) {
            const bool edge=h<2 || v<2 || h+v<10;
            p=j>=COWL_H-5&&j<COWL_H-2&&h>7?line:edge?0xff4a4f58u:0xff101318u+0x010101u*(uint32_t)((COWL_H-j)/5);
            if(k && !edge) p=mix(p,c,k>14?14:k);
        }
        cowl_px[j][i]=p;
    }
}
static void digits(int num,int mid,uint32_t c) {   /* Doom's own red ones are too dark this small */
    char s[12];
    int n=11;
    s[n]=0;
    if(num<0) num=0;
    do s[--n]=(char)('0'+num%10); while((num/=10)>0 && n);
    fd_write(&screen,s+n,mid-fd_width(s+n,4)/2,12,4,c);
}
static void cross(int x,int y,uint32_t c) {
    for(int j=0;j<18;j++) for(int i=0;i<18;i++) if((i>=6&&i<12)||(j>=6&&j<12)) cowl_px[y+j][x+i]=c;
}
int cowl_step(const ar_game *g,uint32_t ms,cowl_box out[COWL_PARTS]) {
    const bool rage=g->sky.rage_at!=0;
    const int weapon=rage?AG_SAW:ag_can(g,g->next)?g->next:g->weapon,hp=g->hp>0?g->hp:0;   /* at once, not when the gun has come up */
    const bool fresh=g->flip_at && ms-g->flip_at<350, low=!g->opt.god && hp<AG_LOW_HP;
    const int count=weapon==AG_SAW?0:g->ammo[pool[weapon]];
    const int la=ag_lit(g,ms,false), lh=ag_lit(g,ms,true);
    const bool blink=low && ms%700<450;
    const uint64_t now[PARTS]={(uint64_t)hp|(uint64_t)g->opt.god<<16|(uint64_t)(uint8_t)lh<<24|(uint64_t)blink<<32|(uint64_t)low<<33,
        (uint64_t)weapon|(uint64_t)fresh<<8|(uint64_t)rage<<9, (uint64_t)count|(uint64_t)weapon<<16|(uint64_t)(uint8_t)la<<24};
    int n=0;
    for(int part=0;part<PARTS;part++) {
        if(now[part]==prev[part]) continue;
        prev[part]=now[part];
        const int x0=box[part][0],x1=box[part][1],mid=(x0+x1)/2;
        if(part==HEALTH) {
            window_(part,low?0xffff3020u:0xff35c0ffu,lh?lh:blink?-2:0);
            cross(x0+11,16,low?0xffff5040u:0xffe8f4ffu);
            if(g->opt.god) fd_write(&screen,"GOD",mid+12-fd_width("GOD",3)/2,14,3,0xffffd43au);
            else digits(hp,mid+13,low?0xffff6a5au:0xfff4f0e0u);
        } else if(part==WEAPON) {
            window_(part,rage?0xffff5030u:0xffffb030u,fresh?2:0);
            fd_sprite(&screen,fd_weapon(weapon),mid,24,104,32);
        } else {
            window_(part,0xffffb030u,la);
            if(weapon==AG_SAW) for(int j=22;j<27;j++) for(int i=mid-14;i<mid+14;i++) cowl_px[j][i]=0xffb8a890u;   /* it needs none */
            else digits(count,mid,count?0xffffe6a8u:0xffff5a48u);
        }
        out[n++]=(cowl_box){x0,COWL_Y0,x1,720};
    }
    return n;
}
