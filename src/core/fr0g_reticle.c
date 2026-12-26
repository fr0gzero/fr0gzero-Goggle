#include "fr0g_reticle.h"
#include <math.h>
#include <string.h>
/* 6.9l: battery data older than this shows the "?" (Orbit default was 500 ms; loosened for slower analog telemetry) */
#ifndef RET_STALE_MS
#define RET_STALE_MS 1500u
#endif
/* 6.9n: ring is full at RET_MV_FULL and empty at RET_MV_EMPTY (the skull voltage), smoothed over RET_MV_TAU
   so throttle sag doesn't make it jump. Alerts and the skull still use the qualified 3.60/3.50/3.40/3.30 steps. */
#ifndef RET_MV_FULL
#define RET_MV_FULL 4100   /* 6.9s: arms are longest at 4.10 V */
#endif
#ifndef RET_MV_EMPTY
#define RET_MV_EMPTY 3400   /* 6.9r: arms reach full length at 3.40 V */
#endif
/* 6.9p: bloom starts at RET_SAG_MIN mV below the resting voltage and is full at RET_SAG_FULL.
   The resting voltage jumps up instantly and decays at RET_REST_DECAY mV/s, so it tracks the pack draining. */
/* 6.9r: below RET_MV_FLOOR (live voltage) the cross goes fully bloomed and red. */
#ifndef RET_MV_FLOOR
#define RET_MV_FLOOR 3400
#endif
#ifndef RET_BLOOM
#define RET_BLOOM 3
#endif
#ifndef RET_SAG_MIN
#define RET_SAG_MIN 40
#endif
#ifndef RET_SAG_FULL
#define RET_SAG_FULL 250
#endif
/* 6.9t: bloom is a spring driven every frame. The target comes from the throttle stick (66 Hz, the demand) and is
   corrected by measured sag (slow telemetry), so it opens the moment you punch and does not wait for the battery
   packet. RET_W_ATTACK / RET_W_RELEASE are the spring speeds (rad/s), RET_ZETA the damping (<1 = a little overshoot). */
#ifndef RET_W_ATTACK
#define RET_W_ATTACK 110.0f
#endif
#ifndef RET_W_RELEASE
#define RET_W_RELEASE 45.0f
#endif
#ifndef RET_ZETA
#define RET_ZETA 0.8f
#endif
#ifndef RET_GAIN0
#define RET_GAIN0 200.0f   /* mV of sag at full throttle until it has learned this pack */
#endif
#ifndef RET_REST_DECAY
#define RET_REST_DECAY 50
#endif
/* 6.9q: colour = pack health. Each punch is scored as sag / allowed sag, where the allowance is
   RET_HEALTH_EMPTY mV on an empty pack rising to RET_HEALTH_FULL mV on a full one. The worst moment of the
   punch sets the colour, which holds until the next punch: green good, yellow tired, red sagging too hard. */
#ifndef RET_HEALTH_EMPTY
#define RET_HEALTH_EMPTY 220
#endif
#ifndef RET_HEALTH_FULL
#define RET_HEALTH_FULL 420
#endif
#ifndef RET_MV_TAU
#define RET_MV_TAU 1500   /* 6.9s: charge, colour and the 3.40 floor use this smoothed voltage, so a punch dip does not change them */
#endif
#if LV_COLOR_DEPTH != 32
#error "Requires LV_COLOR_DEPTH 32"
#endif
/* Native pixel masks. All dimensions are odd so the aim point is exact. */
enum { MAXSIDE=189, CLEAR=0, BLACK, WHITE, DIM, GAUGE, GATE, RED };
/* Palette indexes start at zero. */
typedef struct { int from, to, value; uint32_t at, duration; } tween_t;
typedef struct {
    lv_obj_t base;
    bool large, active, visible;
    unsigned pending, band;
    uint32_t since[5], last, pop;
    tween_t fuel, strain, alarm, centre, health;
    int hpk, cb; bool punching;
    float bx, bv, gain, fmvf; uint32_t bms;   /* 6.9t: bloom spring (position 0..1, velocity), learned mV of sag at full throttle */   /* 6.9q: worst sag-for-charge seen in the current punch */
    int fmv, rest; uint32_t fat;   /* 6.9n: smoothed cell mV for the continuous ring */
    uint8_t pixels[MAXSIDE*MAXSIDE];
    uint32_t color;
} ret_t;
static const lv_obj_class_t ret_class={.base_class=&lv_obj_class,.instance_size=sizeof(ret_t)};
static int side(const ret_t *r){return r->large?189:125;}   /* 6.9r: room for double-range arms plus a 3x bloom */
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
/* 6.9s: dynamic plus, two jobs only.
   Arm length + colour = charge (smoothed cell volts): long green >= 3.70 V, yellow >= 3.50, orange >= 3.40, short red under 3.40.
   Gap (bloom) = live sag, what the pack cannot deliver this instant: opens to 32 px (1080p) in ~25 ms, closes in ~60 ms.
   Under 3.40 V the bloom is pinned open and red. At 3.30 V the 6.9m skull grows out of the centre and collapses back on recovery.
   All sizes below are 1080p pixels; 720p gets two thirds of them. */
static int u(const ret_t *r,int x){return r->large?x:(2*x+1)/3;}
static void paint(ret_t *r,int fuel,int strain,int alarm,int pop)
{
    (void)alarm;
    int morph=r->centre.value;
    int t=LV_MIN(256,LV_MAX(0,fuel*256/10000));
    bool red=r->cb==3;
    (void)t; (void)red;
    /* 9.2: as in Doom: a small plus of fat square pixels with a dot in the middle, black round it. Its colour is still the battery, and at 3.30 V the
       skull still grows out of it. On a hard punch it only opens by one fat pixel */
    const int w=r->large?3:2, o=(w-1)/2;
    const int gap=2+(strain>=150), len=mix(3,0,LV_MIN(256,2*morph));
    for(int i=gap;i<gap+len;i++){
        const int d=i*w*pop/256;
        for(int a=0;a<w;a++) for(int b=0;b<w;b++){
            dot(r,a-o,-d+b-o,GAUGE); dot(r,a-o,d+b-o,GAUGE); dot(r,-d+b-o,a-o,GAUGE); dot(r,d+b-o,a-o,GAUGE);
        }
    }
    if(morph) skull(r,morph);
    else for(int y=0;y<w;y++) for(int x=0;x<w;x++) dot(r,x-o,y-o,GAUGE);
}
static const uint32_t CB_RGB[4]={0x3ceb6e,0xffde28,0xff8014,0xff2028};
static __attribute__((unused)) uint32_t tint(int a)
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
        if(fresh) r->fmv=r->rest=mv, r->fmvf=mv;
        else {
            uint32_t dr=LV_MIN(ms-r->fat,1000u);
            r->rest=mv>r->rest?mv:r->rest-(int)((RET_REST_DECAY*dr+500)/1000);
            uint32_t dt=LV_MIN(ms-r->fat,1000u);
            /* 7.0: float - in whole mV each 16 ms step rounded to 0 within ~95 mV of the target, so the charge
               stuck high and red came late. Falls over RET_MV_TAU, recovers quicker (a punch dip isn't charge used) */
            float tau=mv>r->fmvf?400.0f:(float)RET_MV_TAU;
            r->fmvf+=((float)mv-r->fmvf)*(float)dt/(tau+(float)dt);
            r->fmv=(int)(r->fmvf+0.5f);
        }
        r->fat=ms;
        int pct=in->remaining_pct;
        bool known=pct>=0&&pct<=100;
        int vpct=LV_MAX(0,LV_MIN(100,(r->fmv-RET_MV_EMPTY)*100/(RET_MV_FULL-RET_MV_EMPTY)));
        int charge=known?pct:(r->band>=4?0:vpct);
        int alert=LV_MAX(0,(int)r->band-1);
        if(known) alert=LV_MAX(alert,pct<=10?3:pct<=20?2:pct<=30?1:0);
        int smv=in->sag_mv>=0?in->sag_mv:LV_MAX(0,r->rest-mv);   /* sag = resting voltage minus now */
        float meas=(float)(LV_MAX(RET_SAG_MIN,LV_MIN(RET_SAG_FULL,smv))-RET_SAG_MIN)/(float)(RET_SAG_FULL-RET_SAG_MIN);
        /* 6.9s: colour band from the smoothed voltage, with 20 mV hysteresis on the way back up */
        static const int CB_AT[3]={3700,3500,RET_MV_FLOOR};
        if(fresh) r->cb=r->fmv<CB_AT[2]?3:r->fmv<CB_AT[1]?2:r->fmv<CB_AT[0]?1:0;
        while(r->cb<3 && r->fmv<CB_AT[r->cb]) r->cb++;
        while(r->cb>0 && r->fmv>=CB_AT[r->cb-1]+20) r->cb--;
        /* 6.9t: demand from the stick, scaled by what this pack has been seen to sag at full throttle */
        float dt=fresh?0.016f:LV_MIN(ms-r->bms,100u)/1000.0f;
        r->bms=ms;
        if(fresh) r->gain=RET_GAIN0, r->bx=r->bv=0;
        float x=in->thr>=0?LV_MIN(100,in->thr)/100.0f:0, f=0.5f*x+0.5f*x*x;
        if(f>0.3f && in->age_ms<300 && smv>=RET_SAG_MIN/2){
            float est=LV_MAX(40.0f,LV_MIN(500.0f,(float)smv/f));
            r->gain+=(est-r->gain)*(1-expf(-dt/0.6f));
        }
        float pred=(r->gain*f-RET_SAG_MIN)/(float)(RET_SAG_FULL-RET_SAG_MIN);
        /* with a live stick the bloom follows the stick only: measured sag arrives late and would hold it open after the
           punch is over, so it just teaches `gain`. Without sticks it falls back to measured sag. */
        float tgt=in->thr>=0?LV_MAX(0.0f,LV_MIN(1.0f,pred)):meas;
        if(r->cb==3) tgt=1;                        /* under 3.40 V = bloom pinned open */
        if(fresh) r->bx=tgt;
        {   /* critically-ish damped spring, fast out, quick back; sub-stepped so it is stable at any frame rate */
            float w=tgt>r->bx?RET_W_ATTACK:RET_W_RELEASE;
            int n=(int)(dt/0.004f)+1; float h=dt/n;
            for(int i=0;i<n;i++){
                r->bv+=(w*w*(tgt-r->bx)-2*RET_ZETA*w*r->bv)*h;
                r->bx+=r->bv*h;
            }
            if(r->bx<0) r->bx=0, r->bv=0;
            if(r->bx>1.05f) r->bx=1.05f, r->bv=0;
        }
        int strain=(int)(256*LV_MIN(1.0f,r->bx)+0.5f);
        int fuel=animate(&r->fuel,charge*100,ms,350,fresh);
        int alarm=animate(&r->alarm,alert*256,ms,alert==3?400:350,fresh);
        animate(&r->centre,alert==3?256:0,ms,400,fresh);
        uint32_t age=ms-r->pop;
        int pop=age>=160?256:age>=120?293:(int)(age*256/120);
        r->color=CB_RGB[r->cb];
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
    ret_power_t p={*in,-1,-1,0,-1};
    ret_tick_power(obj,ms,&p);
}
