#include "fr0g_ar_cowl.h"
#include "ar/fd_draw.h"
#include <stdio.h>
#include <string.h>

uint32_t cowl_px[COWL_H][1280];
int16_t cowl_x[COWL_H][2][2];
static const ad_plane screen={&cowl_px[0][0],1280,{160,0,1120,COWL_H}};
static const uint8_t pool[AG_WEAPONS]={AG_SHELL,AG_BULLET,AG_RKT,AG_SHELL,AG_CELL,AG_CELL,AG_SHELL};
enum { AMMO,LEFT,NAME,RIGHT,HEALTH,BOSS,PARTS };
enum { HALF=4 };                                   /* so many guns to the left of the name, the others to the right */
static const int start[]={160,266,526,783,978,1078,1120};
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
/* a panel lights up: gold for what he has just picked up, red when he is hit */
static void wash(int x,int w,int lit) {
    const uint32_t c=lit<0?0xff2010u:0xffc030u; const int k=(lit<0?-lit:lit)*3;   /* of 16 */
    if(!lit) return;
    for(int j=3;j<COWL_H-3;j++) for(int i=x+3;i<x+w-3;i++) {
        const uint32_t p=cowl_px[j][i], rb=((p&0xff00ffu)*(16-k)+(c&0xff00ffu)*k)>>4&0xff00ffu, g=((p&0xff00u)*(16-k)+(c&0xff00u)*k)>>4&0xff00u;
        cowl_px[j][i]=0xff000000u|rb|g;
    }
}
static void digits(int num,int mid,int y,int w,int h,int base) {
    char s[12];
    int n=snprintf(s,sizeof s,"%d",num);
    for(int i=0;i<n;i++) fd_blit(&screen,base+s[i]-'0',mid-n*w/2+i*w,y,w,h,0);
}
/* The guns you have, in a row, and the one in your hands stands out: that is how you see which one you are switching to */
static void slot(const ar_game *g,int pos,int x,int width,int current,bool fresh) {
    const int weapon=AG_ORDER[pos], mid=x+width/2;
    const bool active=weapon==current,locked=g->sky.on && pos>=g->sky.unlocked;
    fd_blit(&screen,FD_WELL,x,0,width,COWL_H,0);
    if(active)
        for(int j=1;j<COWL_H-1;j++) for(int i=x+1;i<x+width-1;i++) {
            const bool edge=j<4 || j>=COWL_H-4 || i<x+4 || i>=x+width-4;
            cowl_px[j][i]=edge?(fresh?0xfffff6d0u:0xffffbd40u):fresh?0xffa85a10u:0xff4a2808u;
        }
    fd_sprite(&screen,fd_weapon(weapon),mid,20,width-(active?6:14),active?26:21);
    if(!active)
        for(int j=4;j<COWL_H-4;j++) for(int i=x+3;i<x+width-3;i++) {   /* not yours yet: only its shape. Yours, but put away: a little darker */
            const uint32_t c=cowl_px[j][i];
            cowl_px[j][i]=0xff000000u|(locked?(c>>1)&0x7f7f7fu:((c>>1)&0x7f7f7fu)+((c>>2)&0x3f3f3fu));
        }
    if(!locked && weapon!=AG_SAW) digits(g->ammo[pool[weapon]],mid,36,9,13,FD_STYSNUM0);
}
int cowl_step(const ar_game *g,uint32_t ms,cowl_box out[COWL_PARTS]) {
    const bool rage=g->sky.rage_at!=0;
    const int weapon=rage?AG_SAW:ag_can(g,g->next)?g->next:g->weapon,hp=g->hp>0?g->hp:0;   /* at once, not when the gun has come up */
    const bool fresh=g->flip_at && ms-g->flip_at<350;
    const int count=weapon==AG_SAW?0:g->ammo[pool[weapon]];
    const uint64_t inv=(uint64_t)g->ammo[0]|(uint64_t)g->ammo[1]<<8|(uint64_t)g->ammo[2]<<16|
        (uint64_t)g->ammo[3]<<24|(uint64_t)weapon<<32|(uint64_t)g->sky.unlocked<<36|
        (uint64_t)g->sky.on<<50|(uint64_t)fresh<<51;
    const int wait=ag_boss_in(g), left=!g->sky.on?0:g->sky.phase==SKY_GUNS?1+g->sky.kills:250;   /* the kills so far, until the boss comes; after his first time, the seconds */
    const int la=ag_lit(g,ms,false), lh=ag_lit(g,ms,true);
    const uint64_t now[PARTS]={count+256*weapon+((uint64_t)(uint8_t)la<<40),inv,weapon+16*rage,inv,hp+256*g->opt.god+((uint64_t)(uint8_t)lh<<40),left+256*g->sky.need+65536*wait};
    int n=0;
    for(int part=0;part<PARTS;part++) {
        if(now[part]==prev[part]) continue;
        prev[part]=now[part];
        const int x=start[part],w=start[part+1]-x,mid=x+w/2;
        if(part==LEFT || part==RIGHT) {
            const int first=part==RIGHT?HALF:g->sky.on?0:1, end=part==LEFT?HALF:AG_WEAPONS;
            for(int i=first;i<end;i++) {
                int a=x+(i-first)*w/(end-first);
                slot(g,i,a,x+(i-first+1)*w/(end-first)-a,weapon,fresh);
            }
        } else {
            int bg=part==AMMO?FD_AMMOWELL:part==HEALTH?FD_HEALTHWELL:FD_WELL;
            fd_blit(&screen,bg,x,0,w,COWL_H,0);
            wash(x,w,part==AMMO?la:part==HEALTH?lh:0);
            if(part==NAME) {
                const char *name=AG_NAME[weapon];
                int k=fd_width(name,3)<=w-8?3:2;
                centred(name,mid,(54-7*k)/2,k,rage?0xffff6b4bu:0xffffd680u);
            }
            if(part==AMMO) {
                if(weapon==AG_SAW) fd_sprite(&screen,FD_CSAWA0,mid,19,76,31);
                else digits(count,mid,5,24,29,FD_STTNUM0);
            }
            if(part==HEALTH) {
                if(g->opt.god) centred("GOD",mid,14,3,0xffffd43au);
                else digits(hp,mid,5,24,29,FD_STTNUM0);
            }
            if(part==BOSS) {
                centred("BOSS",mid,left==250?22:15,1,left==250?0xffff5a30u:0xffa89c8cu);
                if(left && left<250) {
                    char t[12];
                    if(wait) snprintf(t,sizeof t,"0:%02d",wait>59?59:wait);
                    else snprintf(t,sizeof t,"%d/%d",g->sky.kills,g->sky.need);
                    centred(t,mid,29,fd_width(t,2)<=w-4?2:1,0xffe0b860u);
                }
            }
        }
        if(part==NAME) out[n++]=(cowl_box){640,COWL_Y0,x+w,720};
        out[n++]=(cowl_box){x,COWL_Y0,part==NAME?640:x+w,720};
    }
    return n;
}
