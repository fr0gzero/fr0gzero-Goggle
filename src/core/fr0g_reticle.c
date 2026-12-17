#include "fr0g_reticle.h"
#include <string.h>
/* 6.9l: battery data older than this shows the "?" (Orbit default was 500 ms; loosened for slower analog telemetry) */
#ifndef RET_STALE_MS
#define RET_STALE_MS 1500u
#endif
/* 6.9n: ring is full at RET_MV_FULL and empty at RET_MV_EMPTY (the skull voltage), smoothed over RET_MV_TAU
   so throttle sag doesn't make it jump. Alerts and the skull still use the qualified 3.60/3.50/3.40/3.30 steps. */
#ifndef RET_MV_FULL
#define RET_MV_FULL 4200
#endif
#ifndef RET_MV_EMPTY
#define RET_MV_EMPTY 3300
#endif
#ifndef RET_MV_TAU
#define RET_MV_TAU 3000
#endif
#if LV_COLOR_DEPTH != 32
#error "Requires LV_COLOR_DEPTH 32"
#endif
/* Native pixel masks. All dimensions are odd so the aim point is exact. */
enum { MAXSIDE=43, CLEAR=0, BLACK, WHITE, DIM, GAUGE, GATE, RED };
/* Palette indexes start at zero. */
typedef struct { int from, to, value; uint32_t at, duration; } tween_t;
typedef struct {
    lv_obj_t base;
    bool large, active, visible;
    unsigned pending, band;
    uint32_t since[5], last, pop;
    tween_t fuel, strain, alarm, centre;
    int fmv; uint32_t fat;   /* 6.9n: smoothed cell mV for the continuous ring */
    uint8_t pixels[MAXSIDE*MAXSIDE];
    uint32_t color;
} ret_t;
static const lv_obj_class_t ret_class={.base_class=&lv_obj_class,.instance_size=sizeof(ret_t)};
static int side(const ret_t *r){return r->large?43:31;}
static int scale(const ret_t *r,int x){return r->large?(3*x+1)/2:x;}
static int mix(int a,int b,int t){return (a*(256-t)+b*t+128)/256;}
static int animate(tween_t *a,int target,uint32_t now,unsigned duration,bool reset)
{
    if(reset) a->from=a->value=a->to=target;
    uint32_t dt=now-a->at;
    if(dt>=a->duration || a->value==a->to) a->value=a->to;
    else {
        int t=(int)(dt*256/a->duration);
        a->value=mix(a->from,a->to,(t*t*(768-2*t)+32768)>>16);
    }
    if(a->to!=target){
        a->from=a->value; a->to=target; a->at=now; a->duration=duration;
    }
    return a->value;
}
static void qualify(ret_t *r,uint32_t ms,int mv)
{
    if(ms-r->last>100) r->pending=0;
    r->last=ms;
    while(r->band && mv>=3720-100*(int)r->band) --r->band;
    for(unsigned i=0;i<4;i++){
        unsigned bit=1u<<i;
        if(i<r->band || mv>3600-100*(int)i) r->pending&=~bit;
        else if(!(r->pending&bit)){r->pending|=bit;r->since[i]=ms;}
        else if(ms-r->since[i]>=300) r->band=i+1;
    }
}
static void dot(ret_t *r,int x,int y,int ink)
{
    int n=side(r);
    x+=n/2; y+=n/2;
    if(x<1 || y<1 || x>=n-1 || y>=n-1) return;
    int i=y*n+x;
    for(int j=-1;j<=1;j++) for(int k=-1;k<=1;k++)
        if(!r->pixels[i+j*n+k]) r->pixels[i+j*n+k]=BLACK;
    r->pixels[i]=(uint8_t)ink;
}
static const char *const small[]={
  "...#####...","..#######..",".#########.","###########",
  "#...###...#","#....#....#",".##..#..##.",".####.####.",
  "..##...##..","..#######..","..#.#.#.#.."
};
static const char *const large[]={
  ".....#######.....","...###########...","..#############..",
  ".###############.",".###############.","#################",
  "##...#######...##","##.....###.....##","##.....###.....##",
  ".##...#####...##.",".#######.#######.","..#####...#####..",
  "...####...####...","...###########...","....##.###.##....",
  "....##.###.##....","....##.###.##...."
};
/* 6.9m: native centred key poses, all offsets relative to the aim pixel. The skull grows out of the centre. */
static void skull(ret_t *r,int t)
{
    static const char *const k3[]={".#.","#.#",".#."};
    static const char *const k5[]={".###.","#####","#...#",".###.",".#.#."};
    static const char *const k7[]={"..###..",".#####.","#######","#..#..#",".#####.",".##.##.","..#.#.."};
    static const char *const k9[]={"..#####..",".#######.","#########","##..#..##",
        "#...#...#",".#######.",".###.###.","..#####..","..#.#.#.."};
    static const char *const k13[]={"....#####....","..#########..",".###########.",
        "#############","#############","##...###...##","##....#....##",
        ".##..###..##.",".#####.#####.","..###...###..","...#######...",
        "...#.#.#.#...","...#.#.#.#..."};
    static const char *const k15[]={"....#######....","..###########..",
        ".#############.",".#############.","###############","###..#####..###",
        "##....###....##","##.....#.....##",".##...###...##.",".######.######.",
        "..####...####..","...#########...","...#########...","....##.#.##....","....##.#.##...."};
    const char *const *poses[]={k3,k5,k7,k9,small,k13,k15,large};
    int maxrad=r->large?8:5;
    int radius=1+((maxrad-1)*t+128)/256;
    const char *const *rows=poses[radius-1];
    for(int y=-radius;y<=radius;y++)
        for(int x=-radius;x<=radius;x++)
            if(rows[y+radius][x+radius]=='#') dot(r,x,y,RED);
}
/* 6.9n: one continuous 360 degree ring (no quarter gaps) that drains a single pixel at a time:
   24 steps at 720p, 40 at 1080p. Each quadrant starts on its axis pixel. */
static void paint(ret_t *r,int fuel,int strain,int alarm,int pop)
{
    static const int8_t q5[][2]={{0,5},{1,5},{2,5},{3,4},{4,3},{5,2},{5,1}};
    static const int8_t q7[][2]={{0,7},{1,7},{2,7},{3,6},{4,6},{5,5},{6,4},{6,3},{7,2},{7,1}};
    const int8_t (*q)[2]=r->large?q7:q5;
    int n=r->large?10:7;
    int morph=r->centre.value;
    int remain=(4*n*fuel+5000)/10000;   /* fuel is 0..10000 */
    if(fuel && !remain) remain=1;
    remain=mix(remain,0,LV_MIN(256,2*morph));
    for(int i=4*n-remain;i<4*n;i++){
        int x=q[i%n][0], y=-q[i%n][1];
        for(int a=0;a<i/n;a++){int u=x;x=-y;y=u;}
        dot(r,x*pop/256,y*pop/256,GAUGE);
    }
    if(strain>0 && morph<128){
        int gap=scale(r,12)-mix(0,scale(r,5),strain);
        int h=mix(0,scale(r,2),strain);
        for(int sign=-1;sign<=1;sign+=2){
            for(int y=-h;y<=h;y++) dot(r,sign*gap,y,GATE);
            if(strain>180) for(int sign2=-1;sign2<=1;sign2+=2)
                dot(r,sign*(gap+1),sign2*h,GATE);
        }
    }
    (void)alarm;   /* 6.9n: landing bracket removed - colour and the skull carry the alert */
    if(morph) skull(r,morph);
    dot(r,0,0,WHITE);
}
static uint32_t tint(int a)
{
    static const int g[]={255,217,119,38},b[]={255,46,20,45};
    int i=LV_MIN(2,a/256),t=a-256*i;
    return 0xff0000u|((unsigned)mix(g[i],g[i+1],t)<<8)|(unsigned)mix(b[i],b[i+1],t);
}
static void blit(const ret_t *r,lv_draw_ctx_t *dc,const lv_area_t *a)
{
    const lv_area_t *b=dc->buf_area,*c=dc->clip_area;
    if(!b||!c||!dc->buf) return;
    int n=side(r);
    int x0=LV_MAX(a->x1,LV_MAX(b->x1,c->x1)),y0=LV_MAX(a->y1,LV_MAX(b->y1,c->y1));
    int x1=LV_MIN(a->x1+n-1,LV_MIN(a->x2,LV_MIN(b->x2,c->x2)));
    int y1=LV_MIN(a->y1+n-1,LV_MIN(a->y2,LV_MIN(b->y2,c->y2)));
    if(x0>x1||y0>y1) return;
    uint32_t rgb[]={0,0,0xffffff,0x848484,r->color,0x5defff,0xff262d};
    lv_color_t pal[7];
    for(unsigned i=0;i<7;i++){
        pal[i]=lv_color_make(rgb[i]>>16,(rgb[i]>>8)&255,rgb[i]&255);
        pal[i].ch.alpha=255;
    }
    for(int y=y0;y<=y1;y++){
        lv_color_t *line=(lv_color_t*)dc->buf+(size_t)(y-b->y1)*(b->x2-b->x1+1)+(x0-b->x1);
        for(int x=x0;x<=x1;x++){
            int p=r->pixels[(y-a->y1)*n+x-a->x1];
            if(p) line[x-x0]=pal[p];
        }
    }
}
static void draw_cb(lv_event_t *e)
{
    ret_t *r=(ret_t *)lv_event_get_target(e);
    lv_draw_ctx_t *dc=lv_event_get_draw_ctx(e);
    if(!dc || !r->visible) return;
    lv_area_t a;
    lv_obj_get_coords(&r->base,&a);
    blit(r,dc,&a);
}

lv_obj_t *ret_create(lv_obj_t *parent,int cx,int cy,float s)
{
    lv_obj_t *o=lv_obj_class_create_obj(&ret_class,parent);
    if(!o) return NULL;
    lv_obj_class_init_obj(o);
    ((ret_t *)o)->large=s>=1.25f;
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(o,LV_OBJ_FLAG_FLOATING);
    int n=side((ret_t *)o); lv_obj_set_size(o,n,n);
    lv_obj_set_pos(o,cx-n/2,cy-n/2);
    lv_obj_add_event_cb(o,draw_cb,LV_EVENT_DRAW_MAIN,NULL);
    return o;
}

void ret_tick_power(lv_obj_t *obj,uint32_t ms,const ret_power_t *in)
{
    if(!obj||!in) return;
    ret_t *r=(ret_t*)obj;
    int n=side(r);
    uint8_t prev[MAXSIDE*MAXSIDE];
    memcpy(prev,r->pixels,n*n);
    uint32_t old=r->color;
    memset(r->pixels,0,n*n);
    float v=in->base.cell;
    bool valid=v>0 && v<6 && in->age_ms<RET_STALE_MS;
    if(!in->base.armed || !valid){
        r->active=false; r->band=r->pending=0;
        dot(r,0,0,in->base.armed?WHITE:DIM);
        if(in->base.armed){
            static const char *const mark[]={"###","..#",".##",".#.","...",".#."};
            for(int j=0;j<6;j++) for(int i=0;i<3;i++)
                if(mark[j][i]=='#') dot(r,i-1,3+j,WHITE);
        }
    }else{
        bool fresh=!r->active;
        if(fresh) r->pop=ms;
        r->active=true;
        int mv=(int)(v*1000+0.5f);
        qualify(r,ms,mv);
        if(fresh) r->fmv=mv;
        else {
            uint32_t dt=LV_MIN(ms-r->fat,1000u);
            r->fmv+=(int)((int64_t)(mv-r->fmv)*(int64_t)dt/(RET_MV_TAU+(int64_t)dt));
        }
        r->fat=ms;
        int pct=in->remaining_pct;
        bool known=pct>=0&&pct<=100;
        int vpct=LV_MAX(0,LV_MIN(100,(r->fmv-RET_MV_EMPTY)*100/(RET_MV_FULL-RET_MV_EMPTY)));
        int charge=known?pct:(r->band>=4?0:vpct);
        int alert=LV_MAX(0,(int)r->band-1);
        if(known) alert=LV_MAX(alert,pct<=10?3:pct<=20?2:pct<=30?1:0);
        int sag=LV_MAX(80,LV_MIN(400,in->sag_mv))-80;
        int fuel=animate(&r->fuel,charge*100,ms,350,fresh);
        int strain=animate(&r->strain,sag*256/320,ms,sag*256/320>r->strain.value?80:250,fresh);
        int alarm=animate(&r->alarm,alert*256,ms,alert==3?400:350,fresh);
        animate(&r->centre,alert==3?256:0,ms,400,fresh);
        uint32_t age=ms-r->pop;
        int pop=age>=160?256:age>=120?293:(int)(age*256/120);
        r->color=tint(alarm);
        paint(r,fuel,strain,alarm,pop);
    }
    if(in->base.show!=r->visible || (r->visible && (r->color!=old||memcmp(prev,r->pixels,n*n)))){
        r->visible=in->base.show;
        lv_obj_invalidate(obj);
    }
}
void ret_tick(lv_obj_t *obj,uint32_t ms,const ret_in_t *in)
{
    if(!in) return;
    ret_power_t p={*in,-1,-1,0};
    ret_tick_power(obj,ms,&p);
}
