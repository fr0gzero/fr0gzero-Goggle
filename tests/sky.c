/* Run from the repo root. Synthetic game frames only. */
#include <assert.h>
#include "ar/ar_game.c"
#include "ar/ar_share.h"
#include "core/fr0g_ar_cowl.h"
#include "core/fr0g_trigger.h"
static ar_game g;
static ar_room room;
static uint32_t px[640*360];
static const ad_plane plane={px,640,{80,0,560,360}};
static ar_se3 view={{1,0,0,0,-1,0,0,0,-1},{0,0,1.2f}};
static int roof,door;
static void init(int size) {
    ag_init(&g,&room.lens,80,0,room.up,1);
    g.grid=size; g.gun=g.flat=g.hostile=true;
    g.cowl=cowl_x; g.cowl_h=COWL_H; g.cowl_y=COWL_Y0;
    roof=door=-1;
    for(int i=0;i<room.nmon;i++) {
        assert(ag_add(&g,room.mon_kind[i],room.mon[i],room.mon[i]+3,room.mon[i][6]));
        ag_monster *m=g.m+i;
        m->wall=room.mon_wall[i]; m->through=room.mon_through[i]; m->turns=room.mon_turns[i];
        m->any=room.mon_any[i]; ag_size(&g,i,room.mon_scale[i]);
        if(room.mon_life[i]>0) ag_life(&g,i,room.mon_life[i]);
        for(int j=0;j<room.ntag;j++) if(room.tag_wall[j]==m->wall) {
            ag_cast(&g,i,room.tag_id[j]);
            if(room.tag_id[j]==room.roof_id) roof=i;
            if(room.tag_id[j]==room.exit_id) door=i;
        }
    }
    assert(!ag_sky_start(&g,door,roof));
    assert(ag_sky_start(&g,roof,door));
    assert(!ag_can(&g,AG_SUPER) && ag_can(&g,AG_SHOTGUN));
    assert(g.m[roof].hp==3000 && (getenv("PLAY") || g.m[0].hp==30));
}
static void frame(uint32_t t,const ar_se3 *pose,bool fire_button) {
    memset(px,0,sizeof px);
    ag_frame(&g,t,pose,fire_button,320,234,&plane);
    assert(g.nbox<=AG_BOXES);
    cowl_box cb[COWL_PARTS];
    assert(cowl_step(&g,t,cb)<=COWL_PARTS);
}
static void shot(const char *name) {
    if (g.grid!=48 || !getenv("FRAMES")) return;
    char path[128]; snprintf(path,sizeof path,"%s/%s.ppm",getenv("FRAMES"),name);
    FILE *f=fopen(path,"wb"); assert(f); fprintf(f,"P6\n960 720\n255\n");
    for(int y=0;y<720;y++) for(int x=160;x<1120;x++){
        uint32_t v= y>=666 ? cowl_px[y-666][x] : px[(y/2)*640+x/2];
        if (!v) v=0x232731;
        fputc(v>>16,f);fputc(v>>8,f);fputc(v,f);
    }
    fclose(f);
}
static void weapon_range(int grid) {
    init(grid);
    float X[3];
    assert(g.sky.supply>0);
    supply_point(&g,X);
    g.wall=g.m[g.sky.supply-1].wall;
    view.t[0]=-X[0]; view.t[1]=X[1];
    view.t[2]=X[2]+1.20f;
    frame(100,&view,false); frame(500,&view,false);
    assert(g.sky.unlocked==2 && !g.sky.supply_at);
    view.t[2]=X[2]+.74f;
    frame(600,&view,false); frame(849,&view,false);
    assert(g.sky.unlocked==2 && g.sky.supply_at);
    view.t[2]=X[2]+.76f;
    frame(850,&view,false); frame(1200,&view,false);
    assert(g.sky.unlocked==2 && !g.sky.supply_at);
    view.t[2]=X[2]+.74f;
    view.t[0]=-X[0]+.16f;
    frame(1210,&view,false); frame(1490,&view,false);
    assert(g.sky.unlocked==2 && !g.sky.supply_at);
    view.t[0]=-X[0];
    frame(1500,&view,false); frame(1749,&view,false);
    assert(g.sky.unlocked==2);
    frame(1750,&view,false);
    assert(g.sky.unlocked==3 && g.sky.supplied);
    view.t[2]=X[2]+1.09f;
    frame(1800,&view,false); frame(3000,&view,false);
    assert(g.sky.supplied && g.sky.unlocked==3);
    view.t[2]=X[2]+1.11f;
    frame(3010,&view,false); frame(3799,&view,false);
    assert(g.sky.supplied);
    frame(3810,&view,false);
    assert(!g.sky.supplied);
    view.t[2]=X[2]+.72f;
    frame(3900,&view,false); frame(4150,&view,false);
    assert(g.sky.unlocked==4);
    printf("PASS %d cubes: marker 08 range, offset, dwell, reset and re-entry\n",grid);
}
static void campaign(int grid) {
    init(grid);
    int locker=g.sky.supply-1;
    assert(locker>=0 && sky_hide(&g,locker));
    float X[3];
    supply_point(&g,X);
    g.wall=g.m[locker].wall; view.t[0]=-X[0]; view.t[1]=X[1]; view.t[2]=X[2]+.70f;
    ag_select(&g,AG_RAIL); assert(g.next==AG_SHOTGUN);
    uint32_t t=100;
    for(int k=2;k<AG_WEAPONS;k++) {
        frame(t,&view,false);
        if(k==2) shot("supply");
        frame(t+260,&view,false);
        assert(g.sky.unlocked==k+1 && g.next==AG_ORDER[k] && !sky_ready(&g.sky));
        assert(!g.sky.credited);
        frame(t+850,&view,false);
        frame(t+1000,NULL,false);
        frame(t+1150,&view,false);
        assert(g.sky.unlocked==k+1);
        frame(t+2100,NULL,false);
        t+=2300;
    }
    g.wall=g.m[roof].wall;
    view.t[0]=0; view.t[1]=g.sky.hub[1]; view.t[2]=1.2f;
    for(int k=0;k<AG_WEAPONS;k++) {
        const ag_weapon gun=AG_ORDER[k];
        assert(ag_can(&g,gun));
        int target=k<locker?k:k+1;
        g.m[target].hp=1;
        harm(&g,target,t,50,0,NULL,0,gun);
        assert(!g.m[target].alive && (g.sky.credited&(1<<gun)));
        t+=500;
    }
    assert(g.sky.phase==SKY_BOSS);
    ag_monster *b=&g.m[roof];
    g.next=g.weapon=AG_SHOTGUN; view.t[2]=2;
    for(int j=0;j<65;j++) frame(t+=17,&view,false);
    assert(b->beam==1 && g.shown>0);
    harm(&g,roof,t,60,0,NULL,0,AG_RAIL); assert(b->hp==2940 && !b->stag_at);
    frame(t+=17,&view,false); shot("boss");
    frame(t+=20000,NULL,false); assert(g.hud_box[4].x1>0 && b->hp==2940);
    for(int phase=0;phase<2;phase++) {
        memset(g.ball,0,sizeof g.ball);
        b->beam=b->vis=1; b->wind_at=t-500; b->fire_at=t-1;
        throw_step(&g,t,&view,&roof,1,&plane);
        ag_ball *q=&g.ball[0]; assert(q->on && q->reflect && q->colour==1);
        if(phase) assert(b->fire_at-t<1000);
        float u,v; assert(ar_project(&g.lens,&view,q->p,&u,&v));
        assert(pop_ball(&g,t,&view,u+80,v,8) && q->returning);
        balls_step(&g,t+320,17,&view,&plane);
        assert(b->stag_at && !q->on);
        t+=650; frame(t,&view,false);
        if (phase) {
            shot("finish");
            if (models[AG_BOSS][0]) {
                ad_body clean=body_of(&g,&KIND[AG_BOSS].art[0],false,b,t), torn;
                go_dress(&WOUND[roof],go_kind(b),&clean,ad_filled(clean.art),&torn);
                assert(!torn.art->px[(grid/2)*grid+grid/2]);
            }
        }
        b->sight=6; b->vis=1; view.t[2]=.3f;
        ram_step(&g,t+20,&view,&plane);
        view.t[2]=2;
        if(!phase) {
            assert(g.sky.pierced && sky_angry(&g) && b->alive && WOUND[roof].pierced && !b->stag_at);
            t+=1900; frame(t,&view,false);
        }
    }
    assert(g.sky.phase==SKY_KEY && !b->alive && !g.keys);
    assert(b->drop_at && b->drops==AG_BULLET);
    t+=1300; frame(t,NULL,false); view.t[2]=1.15f;
    frame(t+=40,&view,false); shot("key"); frame(t+=300,&view,false);
    assert(g.keys==2 && g.sky.phase==SKY_EXIT);
    g.wall=g.m[door].wall; view.t[1]=g.m[door].home[1]+g.m[door].tall*.5f;
    frame(t+=350,&view,false); shot("locked"); frame(t+=300,&view,false);
    assert(g.sky.phase==SKY_OPEN && g.nev && g.ev[0]==AGE_BEST);
    frame(t+=500,&view,false); shot("open");
    new_run(&g); assert(!g.keys && g.sky.unlocked==2 && !g.sky.pierced && b->hp==3000);
    printf("PASS %d cubes: progression, boss, reflections, both rams, key, exit, reset\n",grid);
}
static void rage(int size) {
    init(size);
    ag_monster *m=g.m; g.wall=m->wall;
    view.t[1]=m->home[1]+m->tall*.5f; view.t[2]=1.2f;
    m->actor=A_IMP; int dropped=0;
    for(int i=1;i<=2000;i++) {
        m->alive=true; m->drop_at=0; g.alive=g.n; g.nev=0;
        kill_one(&g,0,i,2,NULL,AG_SHOTGUN);
        if(m->rage_drop) dropped++;
        m->rage_drop=false;
    }
    assert(dropped>60 && dropped<145);
    m->drop_at=3000; m->rage_drop=true; m->drop_seen=3900;
    memcpy(m->drop,m->home,sizeof m->drop);
    g.ammo[AG_SHELL]=1;
    shells_step(&g,3880,&view);
    assert(!g.sky.rage_at && m->drop_at && g.ammo[AG_SHELL]==1);
    view.t[2]=.45f;
    shells_step(&g,3900,&view);
    view.t[2]=1.2f;
    assert(g.got_amount==4 && g.ammo[AG_SHELL]==5);
    assert(g.sky.rage_at==3900);
    g.sky.credited=0; m->alive=true; m->hp=64; m->beam=m->vis=1;
    m->sight=6; m->shown_at=3890; m->dead_at=0;
    g.lift=1; g.last_ms=3880; view.t[1]+=.31f;
    frame(3920,&view,true);
    assert(!m->alive && g.sky.credited==(1<<AG_SAW));
    shot("saw");
    frame(15901,NULL,false); assert(!g.sky.rage_at);
    printf("PASS %d cubes: Berserk %d/2000, saw, expiry\n",size,dropped);
}
static void combat(int grid) {
    for (int k=0;k<AG_WEAPONS;k++) {
        init(grid);
        const ag_weapon gun=AG_ORDER[k];
        g.sky.unlocked=k?k+1:2;
        ag_monster *m=g.m;
        g.wall=m->wall; g.weapon=g.next=g.asked=gun; g.lift=1;
        g.hostile=false; g.last_ms=980;
        view.t[1]=m->home[1]+m->tall*.5f+.35f; view.t[2]=k?1.4f:1.f;
        m->sight=6; m->vis=m->beam=1; m->shown_at=980;
        assert(m->actor==A_SHOT && m->hp==30);
        m->through=true;
        WOUND[0].any=true;
        memset(WOUND[0].cut,255,sizeof WOUND[0].cut);
        for(int i=0;i<360 && !g.kills;i++) frame(1000+i*17,&view,true);
        if(!(g.sky.credited & (1u<<gun))) fprintf(stderr,"missed %s hp=%d shots=%u shown=%d\n",AG_NAME[gun],m->hp,g.shots,g.shown);
        assert(g.sky.credited & (1u<<gun));
    }
    printf("PASS %d cubes: nine weapons kill wounded 30 HP sergeant on a fly-through marker\n",grid);
}
#include "enemies.inc"
#include "core/fr0g_packet.h"
/* every gun from the start: no pick-up marker, no trip to the cube for guns, the same way on to the boss */
static void all_guns(int grid) {
    init(grid);
    const int n=g.n;
    ag_init(&g,&room.lens,80,0,room.up,1);
    g.grid=grid; g.gun=g.flat=g.hostile=true;
    g.sky.start=AG_WEAPONS;
    int r=-1,d=-1,eight=-1;
    for(int i=0;i<room.nmon;i++) {
        assert(ag_add(&g,room.mon_kind[i],room.mon[i],room.mon[i]+3,room.mon[i][6]));
        ag_monster *m=g.m+i;
        m->wall=room.mon_wall[i]; m->through=room.mon_through[i]; m->turns=room.mon_turns[i]; m->any=room.mon_any[i];
        ag_size(&g,i,room.mon_scale[i]);
        if(room.mon_life[i]>0) ag_life(&g,i,room.mon_life[i]);
        for(int j=0;j<room.ntag;j++) if(room.tag_wall[j]==m->wall) {
            ag_cast(&g,i,room.tag_id[j]);
            if(room.tag_id[j]==room.roof_id) r=i;
            if(room.tag_id[j]==room.exit_id) d=i;
            if(room.tag_id[j]==8) eight=i;
        }
    }
    assert(g.n==n && ag_sky_start(&g,r,d));
    ag_looks(&g);
    assert(!g.sky.supply && eight>=0 && g.m[eight].actor==A_DEMON && !sky_hide(&g,eight));
    for(int round=0;round<2;round++) {
        assert(g.sky.unlocked==AG_WEAPONS && !sky_ready(&g.sky));
        for(int w=0;w<AG_WEAPONS;w++) assert(owns(&g,w) && ag_can(&g,(ag_weapon)w));
        for(int p=0;p<4;p++) assert(g.ammo[p]==LOAD[p]);
        for(int w=0;w<AG_WEAPONS;w++) { assert(g.sky.phase==SKY_GUNS); sky_kill(&g,eight,w,1000+w); }
        assert(g.sky.phase==SKY_BOSS);
        /* a full turn of the wheel reaches all nine */
        g.dial.source=0; unsigned seen=0; ag_scroll(&g,1,1,-1);
        for(int k=0;k<=200;k++) { ag_scroll(&g,2+k,1,-1+k*.01f); seen|=1u<<g.next; }
        assert((seen|1u<<AG_SAW)==(1u<<AG_WEAPONS)-1);
        new_run(&g);
    }
    /* the whole cast goes past on every marker, feet on the same spot */
    for(int i=0;i<g.n;i++) for(int k=0;k<40;k++) {
        ag_monster *m=g.m+i;
        if(!m->actor || i==r) continue;
        const float f0=m->home[1]+m->tall/48*(47-BODY[m->kind].low)*g.up[1];
        next_actor(m); look(&g,i);
        const float f1=m->home[1]+m->tall/48*(47-BODY[m->kind].low)*g.up[1];
        assert(m->kind!=AG_BOSS && m->tall>.05f && m->tall<6 && (m->life>0 || fabsf(f0-f1)<.002f));
    }
    printf("PASS %d cubes: all nine guns from the start, 08 is a monster, cast without a pack\n",grid);
}
/* ten minutes of play in the room people get: random views, trigger and dial, from the first kill to the open door and round again */
static void play(int grid) {
    init(grid); all_guns(grid);
    uint32_t ms=5000,seed=12345; int opened=0,bosses=0; sky_phase was=g.sky.phase;
    ar_se3 v=view;
    for(int f=0;f<36000;f++) {
        seed=seed*1103515245u+12345u; const uint32_t q=seed>>16;
        ms+=16+q%3;
        if(f%45==0) {
            g.wall=q%7==0?-1:g.m[g.sky.phase==SKY_BOSS && q%2?g.sky.roof:(int)(q%(uint32_t)g.n)].wall;
            const ag_monster *m=&g.m[q%(uint32_t)g.n];
            for(int k=0;k<g.n;k++) if(g.m[k].wall==g.wall) m=&g.m[k];
            const float d=.5f+(q%200)*.01f, up=m->home[1]+m->tall*.5f;
            v=(ar_se3){{1,0,0,0,-1,0,0,0,-1},{-m->home[0]+((int)(q%40)-20)*.01f,up,m->home[2]+d}};
        }
        ag_scroll(&g,ms,1,sinf(f*.011f));
        ag_frame(&g,ms,g.wall<0?NULL:&v,f%50>8,320,234,&plane);
        cowl_box cb[COWL_PARTS]; assert(cowl_step(&g,ms,cb)<=COWL_PARTS);
        assert(g.nbox<=AG_BOXES && g.n<=AG_MAX && g.hp<=200 && g.sky.unlocked==AG_WEAPONS);
        for(int k=0;k<4;k++) assert(g.ammo[k]>=0 && g.ammo[k]<=LOAD[k]*2);
        for(int k=0;k<g.n;k++) assert(isfinite(g.m[k].home[0]+g.m[k].home[1]+g.m[k].move[0]) && g.m[k].tall>.05f && g.m[k].tall<6);
        if(g.sky.phase!=was) { bosses+=g.sky.phase==SKY_BOSS; opened+=g.sky.phase==SKY_OPEN; was=g.sky.phase; }
        if(f%9000==4000) { for(int w=0;w<AG_WEAPONS;w++) sky_kill(&g,0,w,ms); }
        if(f%9000==8999) new_run(&g);
    }
    printf("PASS %d cubes: 36000 pictures of play, %d bosses, %d doors\n",grid,bosses,opened);
}
int main(int argc,char **argv) {
    assert(argc==2 && ar_room_load(&room,argv[1]) && room.sky && room.wheel);
    assert(ag_art_load("misc/fr0g/ar/art.bin"));
    const char *vx=getenv("VOXELS");
    if(vx) {
        assert(ag_voxels_load(vx));
        assert(models[AG_BOSS][0] && models[AG_BOSS][7]);
        assert(!ag_voxels_load("tests/sky-room.txt") && models[AG_BOSS][0]);
        for(int t=0;t<=1;t++) {
            const vx_frame *v=models[AG_BOSS][0];
            const int n=t?48:24,off=t?0:VX_P;
            ad_body b={&v->pic[t],v->pal,v->dep+off,v->lit+off,NULL,NULL,1,1,v->volume+(t?0:VX_C)};
            ad_flat wall={.ok=true,.to={1,0,0,0,1,0,0,0,1}};
            ad_solid solid={wall,wall};
            float u,vv;
            for(int y=0;y<n;y++) for(int x=0;x<n;x++)
                assert(ad_hit_solid(&b,&solid,(x+.5f)/n,(y+.5f)/n,&u,&vv)==(b.art->px[y*n+x]!=0));
        }
        puts("PASS voxel frames, malformed pack fallback, both grids and hit silhouettes");
    }
    cowl_init();fx_splash_make(&plane);
    bool ok[AG_WEAPONS]={true};
    for(int k=0;k<AG_WEAPONS;k++) {
        float x=-1.f+(2*k+1)/9.f;
        assert(fr0g_trig(1000+k,true,-1,x,ok,-2).weapon==AG_ORDER[k]);
    }
    for (int k=0;k<AG_WEAPONS;k++) {
        for (int pass=0;pass<3;pass++) for(int row=0;row<4;row++) {
            uint16_t line[50]; char value[12];
            snprintf(value,sizeof value,"%5d",row<2?-1000:-1000+(2*k+1)*1000/9);
            for(int i=0;i<50;i++) line[i]=i<5?value[i]:' ';
            fr0g_trig_row(line,50,row,2000+k*600+pass*220);
        }
        fr0g_trig_t f=fr0g_trig(2450+600*k,false,0,0,ok,-2);
        assert(f.from==2 && f.weapon==AG_ORDER[k] && !f.fire);
    }
    puts("PASS nine wheel positions on radio and OSD");
    uint16_t stock[50];
    for(int i=0;i<50;i++) stock[i]=' ';
    stock[23]=0x1fd;
    assert(!fr0g_packet(17,stock,50));
    for(int i=24;i<=36;i++) stock[i]=0x130;
    assert(fr0g_packet(17,stock,50) && !fr0g_packet(17,stock,42) && !fr0g_packet(12,stock,50));
    stock[30]=0x195;
    assert(!fr0g_packet(17,stock,50));
    for(int r=0;r<4;r++) {
        for(int i=0;i<50;i++) stock[i]=i<5?(uint16_t)" 1000"[i]:' ';
        fr0g_trig_row(stock,50,r,7800);
    }
    assert(fr0g_trig(7900,false,0,0,ok,-2).fire);
    for(int i=0;i<50;i++) stock[i]=' ';
    stock[0]='V';
    for(int t=7900;t<=8900;t+=100) fr0g_trig_row(stock,50,12,t);
    assert(stock[0]=='V' && !fr0g_trig(8900,false,0,0,ok,-2).from);
    assert(!strcmp(fr0g_feed_name(true,2,0),"DisplayPort only"));
    assert(!strcmp(fr0g_feed_name(true,0,0),"no OSD rows"));
    assert(!strcmp(fr0g_feed_name(true,2,1),"fr0g telemetry"));
    puts("PASS stock OSD, fr0g packet recognition, stale trigger release");
    if(getenv("PLAY")) { play(24); play(48); return 0; }
    for(int size=24;size<=48;size+=24) {weapon_range(size); all_guns(size); campaign(size); rage(size); combat(size); contact(size); verify95(size); if(room.nmon>=18) {roster(size); if(!getenv("BENCH")) exercise(size);} pickup97(size); scroll97(size);}
}
