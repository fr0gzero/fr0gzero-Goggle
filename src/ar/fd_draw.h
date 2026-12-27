#pragma once
#include "fd_assets.h"
#include "fr0g_ar_draw.h"

/* Embedded Freedoom patches. All calls clip to the game plane or the status bar.
 * The display uses grey as its video key. Source art is adjusted at build time. */
static inline ad_box fd_blit(const ad_plane *p,int id,int x,int y,int w,int h,uint32_t ink) {
    const fd_pic a=fd_img[id];
    const ad_box c=p->clip;
    const ad_box b={x<c.x0?c.x0:x,y<c.y0?c.y0:y,x+w>c.x1?c.x1:x+w,y+h>c.y1?c.y1:y+h};
    if(b.x1<=b.x0 || b.y1<=b.y0) return (ad_box){0};
    const int dx=(a.w<<16)/w,dy=(a.h<<16)/h;
    int v=(b.y0-y)*dy+dy/2;
    for(int j=b.y0;j<b.y1;j++,v+=dy) {
        const uint16_t *row=a.px+(v>>16)*a.w;
        int u=(b.x0-x)*dx+dx/2;
        for(int i=b.x0;i<b.x1;i++,u+=dx) {
            int n=row[u>>16];
            if(!n) continue;
            uint32_t colour=fd_pal[n];
            if(ink) {
                /* STCFN patches include their own dark bevel. Preserve its contrast. */
                int red=(colour>>16)&255;
                unsigned f=red<=103?30:red>=190?256:120+(red-104)*136/86;
                colour=0xff000000u|((((ink&0xff00ffu)*f)>>8)&0xff00ffu)|((((ink&0xff00u)*f)>>8)&0xff00u);
            }
            p->px[j*p->stride+i]=colour;
        }
    }
    return b;
}
static inline ad_box fd_sprite(const ad_plane *p,int id,int x,int y,int width,int height) {
    const fd_pic a=fd_img[id];
    int w=width,h=(width*a.h+a.w/2)/a.w;
    if(h>height) h=height,w=(height*a.w+a.h/2)/a.h;
    return fd_blit(p,id,x-w/2,y-h/2,w,h,0);
}
static inline int fd_letter(char q) {
    return (unsigned char)q<128?fd_glyph[(unsigned char)q]:0;
}
static inline int fd_width(const char *s,int k) {
    int w=0;
    for(;*s;s++) {
        int a=fd_letter(*s);
        w+=a?(k==1?fd_img[a].w:((fd_img[a].w+1)*k*3+2)/4):4*k;
    }
    return w;
}
static inline void fd_write(const ad_plane *p,const char *s,int x,int y,int k,uint32_t ink) {
    for(;*s;s++) {
        int a=fd_letter(*s);
        if(!a) { x+=4*k; continue; }
        int advance=(k==1?fd_img[a].w:((fd_img[a].w+1)*k*3+2)/4);
        int w=advance-(k>1?k/2:0);
        fd_blit(p,a,x+1,y+1,w,7*k,0xff0a0809u);
        fd_blit(p,a,x,y,w,7*k,ink);
        x+=advance;
    }
}
static inline int fd_face(int hp,bool hurt,bool rage) {
    if(hp<=0) return FD_STFDEAD0;
    if(rage) return FD_STFGOD0;
    int tier=hp>100?0:(100-hp)/20;
    return (hurt?FD_STFOUCH0:FD_STFST00)+tier;
}
static inline int fd_weapon(int arm) {
    static const int icons[]={FD_SHOTA0,FD_MGUNA0,FD_LAUNA0,FD_SGN2A0,FD_PLASA0,-1,-1,FD_BFUGA0,FD_CSAWA0};
    return icons[arm];
}
