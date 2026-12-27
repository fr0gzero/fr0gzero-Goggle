#include <time.h>
static int compare_us(const void *a,const void *b) {
    return *(const int *)a-*(const int *)b;
}
static void roster(int grid) {
    int times[540],count=0,total=0;
    for(int id=1;id<A_ITEMS;id++) {
        if(id==A_PAIN || id==A_SOUL) continue;
        init(grid);
        int i=0;
        while(i<g.n && g.m[i].actor!=id) i++;
        assert(i<g.n);
        ag_monster *m=&g.m[i];
        if(id==A_SPIDER) g.sky.phase=SKY_BOSS;
        g.wall=m->wall;
        g.hostile=false;
        g.sky.unlocked=AG_WEAPONS;
        g.lift=1;
        g.last_ms=980;
        m->beam=m->vis=1; m->sight=6; m->shown_at=980;
        view.t[0]=-m->home[0];
        view.t[1]=m->home[1]+m->tall*.5f;
        view.t[2]=m->home[2]+m->tall*1.22f+.06f;
        if(vx_roster) assert(vx_select(m,1000));
        for(int j=0;j<(getenv("BENCH")?30:3);j++) {
            struct timespec start,end;
            clock_gettime(CLOCK_MONOTONIC,&start);
            frame(1000+j*17,&view,false);
            clock_gettime(CLOCK_MONOTONIC,&end);
            int us=(int)((end.tv_sec-start.tv_sec)*1000000+(end.tv_nsec-start.tv_nsec)/1000);
            times[count++]=us; total+=us;
            assert(g.shown);
        }
        char file[24]; snprintf(file,sizeof file,"enemy%02d",id);
        if(grid==48 && getenv("FRAMES")) {
            g.gun=false;
            frame(1520,&view,false);
            shot(file);
            g.gun=true;
        }
        const uint32_t t=2100;
        m->fire_at=t-1;
        float from[3]={0,0,0},eye[3]={0,0,2};
        g.hostile=true;
        bool bites=id==A_DEMON || id==A_SPECTRE;
        enemy_attack(&g,i,from,eye,bites?.9f:2,t,&plane);
        assert(m->wind_at);
        enemy_attack(&g,i,from,eye,bites?.9f:2,t+enemy[id].wind,&plane);
        assert(!m->wind_at);
        if(bites || id==A_VILE) assert(g.hp<100);
        else assert(g.ball[0].on);
        if(id==A_REVENANT) assert(g.ball[0].homing);
        if(id==A_SPIDER) assert(g.ball[0].reflect);
        if(id==A_SHOT) assert(g.ball[2].shot);
        if(id==A_CYBER || id==A_MANCUBUS) assert(m->burst==2);
        if(id==A_MANCUBUS) assert(g.ball[1].on);
        if(id==A_ARACH || id==A_HEAVY) assert(m->burst==4);
        if(id==A_VILE) {
            kill_one(&g,0,4100,2,NULL,AG_SHOTGUN);
            assert(g.sky.corpse);
            m->wind_at=4300;
            enemy_attack(&g,i,from,eye,2,5900,&plane);
            assert(!g.sky.corpse && g.m[g.n-1].summoned && g.m[g.n-1].actor==A_SHOT);
        }
        if(id!=A_SPIDER) {
            kill_one(&g,i,6400,2,NULL,AG_SHOTGUN);
            assert(m->drop_at==6400 && m->drops==ammo_for(id));
            if(id==A_SHOT) assert(m->drops==AG_SHELL);
            if(id==A_HEAVY) assert(m->drops==AG_BULLET);
            if(id==A_ZOMBIE || id==A_SS) assert(m->item==ITEM_CLIP+1);
            frame(6450,&view,false);
            frame(7100,&view,false);
        }
    }
    if(getenv("BENCH")) {
        qsort(times,count,sizeof *times,compare_us);
        printf("Synthetic host ag_frame+cowl %d grid, %d frames, mean %d us, p95 %d us\n",grid,count,total/count,times[count*95/100]);
    }
    printf("PASS %d cubes: all 16 active actors, windups, attacks, drops, resurrection\n",grid);
}
static void contact(int grid) {
    init(grid);
    ag_monster *m=g.m;
    g.wall=m->wall; g.weapon=g.next=g.asked=AG_SAW; g.lift=1;
    g.hostile=false; g.last_ms=980;
    view.t[0]=0; view.t[1]=m->home[1]+m->tall*.5f+.24f; view.t[2]=2;
    m->sight=6; m->vis=m->beam=1; m->shown_at=980;
    frame(1000,&view,false); assert(m->hp==30);
    view.t[2]=1;
    frame(1050,&view,false); assert(m->hp==6);
    frame(1100,&view,false); assert(m->hp==6);
    frame(1210,&view,false); assert(!m->alive);
    frame(1350,&view,false); assert(!m->alive && g.sky.credited==(1<<AG_SAW));
    assert(!g.shots && g.ammo[AG_SHELL]==AG_SHELLS);
    printf("PASS %d cubes: saw range, automatic contact, tick spacing, kill credit, no ammo\n",grid);
}

static void exercise(int grid) {
    /* Track each room long enough for pursuit, a full attack and a lost pose. */
    for(int id=1;id<A_ITEMS;id++) {
        if(id==A_PAIN || id==A_SOUL) continue;
        init(grid);
        int i=0;
        while(i<g.n && g.m[i].actor!=id) i++;
        assert(i<g.n);
        ag_monster *m=g.m+i;
        if(id==A_SPIDER) g.sky.phase=SKY_BOSS;
        g.wall=m->wall;
        view.t[0]=-m->home[0]; view.t[1]=m->home[1]+m->tall*.5f;
        view.t[2]=m->home[2]+2.f;
        g.last_ms=990;
        m->sight=6; m->vis=m->beam=1; m->shown_at=980; m->fire_at=1350;
        int activity=0;
        for(int k=0;k<95;k++) {
            frame(1000+k*50,&view,false);
            if(m->wind_at || g.hp<100 || g.n>g.sky.base_n) activity++;
        }
        assert(activity>0);
        if(id!=A_SPIDER) assert(m->move[0] || m->move[1] || m->move[2]);
        frame(5800,NULL,false);
        assert(!m->wind_at && !m->burst);
        new_run(&g);
        assert(g.n==g.sky.base_n && g.hp==100);
    }
    printf("PASS %d cubes: sustained tracking, movement, attack scheduling, lost pose and reset\n",grid);
}

static void verify95(int grid) {
    init(grid);
    uint64_t seen=0;
    assert(!ag_visible(&seen,100000,false));
    assert(ag_visible(&seen,120000,true));
    assert(ag_visible(&seen,3119999,false));
    assert(!ag_visible(&seen,3120000,false));
    assert(ag_visible(&seen,3120001,true));
    g.wall=g.m[0].wall; g.weapon=g.next=g.asked=AG_SAW;
    g.last_ms=800; g.lift=1; g.sky.unlocked=6;
    frame(850,NULL,false);
    assert(g.nbox>0);
    shot("sawidle");
    ag_hide(&g);
    assert(!g.nbox && !g.lift && !g.gun_box.x1 && !g.nev && g.sky.unlocked==6);
    ag_monster *m=g.m;
    unsigned ids=0;
    uint32_t t=10000;
    for(int i=0;i<15;i++,t+=6000) {
        assert(m->alive && m->actor!=A_PAIN && m->actor!=A_SOUL && m->actor!=A_SPIDER);
        assert(!(ids&(1u<<m->actor)));
        ids|=1u<<m->actor;
        int old=m->actor;
        kill_one(&g,0,t,2,NULL,AG_SHOTGUN);
        assert(m->drop_at && m->drops==ammo_for(old));
        m->drop_seen=t+4990;
        frame(t+4999,NULL,false);
        assert(m->drop_at && !m->alive);
        frame(t+5000,NULL,false);
        assert(!m->drop_at);
        frame(t+5017,NULL,false);
        assert(m->alive && m->actor!=old && m->hp==full_hp(m));
    }
    assert(m->actor==A_SHOT);
    puts("PASS 3s visibility, idle saw, HUD clear, retained progress, 15 unique spawns and 5s drops");
}

static void pickup97(int grid) {
    const int ids[]={A_SHOT,A_ZOMBIE,A_HEAVY,A_CYBER,A_CACO};
    const ag_pool pools[]={AG_SHELL,AG_BULLET,AG_BULLET,AG_RKT,AG_CELL};
    const int counts[]={4,5,10,1,20};
    for(int i=0;i<5;i++) {
        init(grid);
        ag_monster *m=g.m;
        m->actor=ids[i]; g.wall=m->wall; g.hostile=false;
        m->sight=6; m->vis=1; m->beam=1; m->shown_at=980;
        kill_one(&g,0,1000,2,NULL,AG_SHOTGUN);
        m->rage_drop=false;
        ag_pool pool=pools[i];
        assert(m->drops==pool && g.dropped==1);
        float X[3]; drop_pos(&g,m,1380,X);
        view.t[0]=-X[0]; view.t[1]=X[1]; view.t[2]=X[2]+.49f;
        g.ammo[pool]=0;
        shells_step(&g,1379,&view);
        g.wall++; shells_step(&g,1380,&view); g.wall--;
        view.t[2]=X[2]+.51f; shells_step(&g,1380,&view);
        assert(!g.ammo[pool] && !g.got_at && m->drop_at);
        view.t[2]=X[2]+.49f; g.ammo[pool]=LOAD[pool];
        shells_step(&g,1380,&view);
        assert(!g.got_at && m->drop_at && !g.collected);
        g.ammo[pool]=0;
        shells_step(&g,1380,&view); shells_step(&g,1381,&view);
        assert(g.got_amount==counts[i] && g.ammo[pool]==counts[i] && g.collected==1 && !m->drop_at);
        m->drop_at=1000; g.ammo[pool]=LOAD[pool]-1;
        shells_step(&g,1381,&view);
        assert(g.got_amount==1 && g.ammo[pool]==LOAD[pool] && g.collected==2);
        if(i<2) {
            g.ammo[AG_CELL]=189; g.weapon=g.next=g.asked=AG_PLASMA; g.sky.unlocked=6; g.lift=1;
            m->drop_at=1000; g.got_at=0;
            if(!i) g.ammo[pool]=3;
            drop_pos(&g,m,2200,X);
            view.t[0]=-X[0]; view.t[1]=X[1]; view.t[2]=X[2]+.8f;
            frame(2200,&view,false);
            shot(i?"bullets":"shells");
            assert(g.ammo[AG_CELL]==189);
        }
    }
    view.t[0]=view.t[1]=0; view.t[2]=1.2f;
    puts("PASS five drop amounts, 380 ms, wall, 50 cm, full pool, partial and single credit");
}
static void scroll97(int grid) {
    init(grid);
    bool can[AG_WEAPONS]={true};
    assert(!ag_scroll(&g,1000,1,0) && !ag_wheel_open(&g,1000));
    assert(!ag_scroll(&g,1030,1,-.01f));
    assert(ag_scroll(&g,1050,1,-.12f) && g.next==AG_SAW);
    assert(ag_scroll(&g,1100,1,.15f) && g.next==AG_SHOTGUN);
    for(int t=1100;t<=1400;t+=20) frame(t,NULL,false);
    shot("wheel2");
    assert(g.lift>0 && g.shots==0);
    assert(ag_scroll(&g,1500,1,.26f));
    assert(!ag_scroll(&g,3000,1,.27f));
    assert(!ag_scroll(&g,3010,0,0) && !ag_scroll(&g,3020,2,-.97f));
    assert(ag_wheel_open(&g,6499) && !ag_wheel_open(&g,6500));
    ag_hide(&g);
    assert(!g.nbox && !g.lift);
    for(int count=2;count<=9;count++) {
        g.sky.unlocked=count;
        assert(!ag_scroll(&g,7000,0,0) && !ag_scroll(&g,7001,1,1));
        for(int k=0;k<count;k++) {
            float pos=-1.f+(2*k+1.f)/count;
            fr0g_trig_t in=fr0g_trig(7100+k*300,true,-1,pos,can,-2);
            assert(in.has_dial && in.dial_value==pos && !in.fire);
            uint32_t now=7100+count*4000+k*300;
            assert(ag_scroll(&g,now,in.from,in.dial_value));
            assert((int)g.next==AG_ORDER[k]);
            for(int j=0;j<14;j++) frame(now+j*20,NULL,false);
            assert(g.weapon==g.next && !g.shots);
            if(count==9 && k==5) shot("wheel");
        }
    }
    g.dial.at=UINT32_MAX-2999;
    assert(ag_wheel_open(&g,1999) && !ag_wheel_open(&g,2000));
    puts("PASS S1, markerless preview, 2-9 slots, same-slot refresh, jitter, reconnect, five seconds and wrap");
}
