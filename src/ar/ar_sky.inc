/* Sky Cube. Game state and pixel art only. All distances below are virtual. */
#define SKY_RAGE_MS 12000u
#define SKY_REACH_M .55f      /* so near to pick something up, */
#define SKY_AWAY_M .95f       /* and so far away, or out of sight, before there is anything new */
#define SKY_GIFT_MS 6000u     /* so long until the next thing is there */
#define SKY_NEED 10           /* kills until the boss comes */
#define SKY_HALF 50           /* percent of his health: he staggers for the first time, */
#define SKY_LOW 10            /* and for the last */
static void eye_at(const ar_se3 *p, float c[3]);
static bool sky_store(const ar_game *g, int i) { return g->sky.on && g->m[i].spot == 4; }   /* a place with things */
static bool sky_hide(const ar_game *g, int i) {
    const sky_state *s = &g->sky;
    if (!s->on) return false;
    if (s->phase == SKY_OPEN) return true;
    if (sky_store(g, i)) return true;
    if (i == s->roof) return s->phase != SKY_BOSS;
    if (s->phase == SKY_BOSS) return true;   /* he fights alone. Everywhere else there are things to pick up */
    if (i == s->guard) return s->phase != SKY_GUNS;
    if (i == s->door && s->phase >= SKY_KEY) return true;
    return g->m[i].kind == AG_BOSS;
}
static void sky_reset(ar_game *g) {
    sky_state *s = &g->sky;
    const int roof = s->roof, door = s->door, start = s->start>2 ? s->start : 2;
    const float U[3] = {s->under[0], s->under[1], s->under[2]};
    *s = (sky_state){.on=true, .roof=roof, .door=door, .guard=s->guard, .shop=s->shop, .start=start, .unlocked=start, .base_n=s->base_n, .need=s->need, .under={U[0], U[1], U[2]}};
    g->n=s->base_n;
    g->dial.at=0; g->dial.source=0;
    g->want=false;
    g->spin_at=g->spun_at=g->charge_at=0;
    memset(g->ball,0,sizeof g->ball);
    memset(g->bolt,0,sizeof g->bolt);
    memset(g->splash,0,sizeof g->splash);
    g->keys = 0;
    g->weapon = g->next = g->asked = AG_SHOTGUN;
    g->last_shot = g->flip_at = g->got_at = 0;
    g->rocket.on = false;
    g->alive = g->n;
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        m->rage_drop=m->summoned=false;
        m->burst=m->item=m->seen_ms=0;
        m->alive = true;
        m->hp = full_hp(m);
        m->ram_ms = m->stag_at = m->zap_at = m->fire_at = m->wind_at = 0;
        m->hurt_at = m->dead_at = m->drop_at = m->shown_at = m->nhit = 0;
        m->turn_ms = 0, m->rot = 0;
        m->beam = m->vis = m->burnt = m->lean = m->squash = m->lean_v = m->squash_v = 0;
        m->gibbed = m->rammed = m->treat = false;
        go_clear(&WOUND[i]);
    }
    ag_monster *b = &g->m[roof];
    for (int k = 0; k < 3; k++) s->hub[k] = b->home[k] + g->up[k] * b->tall * .5f;
    s->chip_hp = b->hp;
}
bool ag_sky_start(ar_game *g, int roof, int door) {
    if (roof < 0 || door < 0 || roof >= g->n || door >= g->n || roof == door ||
        !g->m[roof].turns || !g->m[door].through || g->m[door].turns) return false;
    ag_monster *m = &g->m[roof];
    if (m->home[1] >= 0) return false; /* reject a floor box */
    const float top = m->tall * (48 - BODY[m->kind].top) / 48;
    for (int k = 0; k < 3; k++) g->sky.under[k] = m->home[k] + g->up[k] * top;
    m->kind = AG_BOSS;
    m->actor=A_SPIDER;
    g->sky.base_n=g->n;
    m->any = false;
    ag_size(g,roof,1);
    for (int k = 0; k < 3; k++)
        m->home[k] += g->up[k] * (top - m->tall * (48 - BODY[AG_BOSS].top) / 48);
    g->sky.roof = roof;
    g->sky.door = door;
    g->sky.guard = -1;
    if (g->sky.need < 1) g->sky.need = SKY_NEED;
    if (g->n < AG_MAX) {   /* until the boss comes, one of the big ones keeps his place under the box */
        ag_monster *b = &g->m[g->n];
        *b = *m, b->kind = AG_GUARD, b->actor = A_MANCUBUS, b->spot = 5, b->through = b->turns = true, b->life = b->free = 0, b->dressed = 0;
        g->sky.guard = g->n++, g->sky.base_n = g->n;
    }
    if (!g->respawn_ms) g->respawn_ms = 5000;
    sky_reset(g);
    return true;
}
/* The boss. Shooting only wears him down: at half he staggers, and stays that way until you have been at him with the saw. Then he goes on, a wreck, until there
 * is a tenth left, and the second time is the end of him */
#define SKY_PACK_M .55f
#define SKY_PACK_MS 200u
#define SKY_PACK_BACK_MS 3000u
static bool sky_boss(const ar_game *g, const ag_monster *m) { return g->sky.on && m == &g->m[g->sky.roof]; }
static int sky_floor(const ar_game *g) { return enemy[A_SPIDER].hp * (g->sky.cuts ? SKY_LOW : SKY_HALF) / 100; }   /* shots can't take him below this */
static bool sky_low(const ar_game *g) { return g->sky.on && g->sky.phase == SKY_BOSS && g->m[g->sky.roof].hp <= sky_floor(g); }
static void sky_hold(const ar_game *g, ag_monster *m) { if (sky_boss(g, m) && m->hp < sky_floor(g)) m->hp = sky_floor(g); }
/* everybody else leaves when he comes, and is back a moment after he has gone */
static void sky_clear(ar_game *g, uint32_t ms) {
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (i == g->sky.roof) continue;
        if (m->alive) m->alive = false, g->alive--;
        m->gibbed = true, m->dead_at = ms - 3000u;
        m->drop_at = m->drop_seen = m->item = m->stag_at = m->wind_at = m->burst = 0;
        m->treat = m->rage_drop = false, m->vis = 0;
    }
}
static bool sky_angry(const ar_game *g) { return g->sky.on && g->sky.phase == SKY_BOSS && g->sky.cuts; }
static float turn_speed(const ar_game *g, const ag_monster *m) {   /* radians a second */
    return !g->sky.on ? 3.5f : sky_boss(g, m) ? (sky_angry(g) ? .75f : .55f) : .45f;
}
static void sky_kill(ar_game *g, int i, int gun, uint32_t ms) {
    sky_state *s = &g->sky;
    (void)gun;
    if (!s->on || g->down) return;
    if (i == s->roof) {
        s->phase = SKY_KEY;
        s->phase_at = ms;
        s->away = s->touching = false;
        sky_clear(g, ms);
        memset(g->ball,0,sizeof g->ball);
        return;
    }
    if (s->phase != SKY_GUNS) return;
    if (++s->kills >= s->need) {
        s->phase = SKY_BOSS;
        s->phase_at = ms;
        s->rage_at = 0;
        s->cuts = 0, s->chip_hp = g->m[s->roof].hp = full_hp(&g->m[s->roof]);
        g->m[s->roof].turn_ms = 0;
        sky_clear(g, ms);
        say(g,AGE_ROAR);
    }
}
static bool sky_near(const ar_game *g, const ar_se3 *pose, const float X[3], float reach) {
    float c[3], u, v, d = 0;
    eye_at(pose,c);
    for (int k=0;k<3;k++) d += (c[k]-X[k])*(c[k]-X[k]);
    return d < reach*reach*g->unit*g->unit && ar_project(&g->lens,pose,X,&u,&v) &&
        u >= 0 && u < 480 && v >= 0 && v < 360;
}
/* Another gun: the next one you haven't got, loaded, and in your hands */
static void sky_gun(ar_game *g, uint32_t ms) {
    sky_state *s = &g->sky;
    if (s->unlocked >= AG_WEAPONS) return;
    g->next = (ag_weapon)AG_ORDER[s->unlocked++];
    g->ammo[GUN[g->next].pool] = LOAD[GUN[g->next].pool];
    s->wheel_set = false;   /* in his hands until he turns the wheel */
    g->flip_at = s->new_at = ms ? ms : 1;
    say(g, AGE_BOX);
}
/* how full are the guns you have? the emptiest pool, and how full that is */
static float sky_ammo(const ar_game *g, int *pool) {
    float least = 1;
    int p = AG_SHELL;
    for (int w = 0; w < AG_WEAPONS; w++) {
        if (w == AG_SAW || !owns(g, w)) continue;
        const float q = (float)g->ammo[GUN[w].pool] / (float)LOAD[GUN[w].pool];
        if (q < least) least = q, p = GUN[w].pool;
    }
    if (pool) *pool = p;
    return least;
}
/* What do you need most? Each place gives another one of those, so there is a choice. gun: this is where the guns are */
static int sky_wish(const ar_game *g, int nth, bool gun) {
    int w[8], n = 0;
    const bool guns = g->sky.unlocked < AG_WEAPONS;
    const float ammo = sky_ammo(g, NULL);
    if (g->hp <= 35) w[n++] = GIFT_HEALTH;
    if (gun && guns && !(g->hp <= 35 && nth == 0)) return GIFT_GUN;
    if (ammo < .3f) w[n++] = GIFT_AMMO;
    if (guns) w[n++] = GIFT_GUN;
    if (g->hp <= 70 && g->hp > 35) w[n++] = GIFT_HEALTH;
    if (ammo < .8f && ammo >= .3f) w[n++] = GIFT_AMMO;
    if (!n) {
        if (g->hp < 100) w[n++] = GIFT_HEALTH;
        if (ammo < 1) w[n++] = GIFT_AMMO;
        w[n++] = g->sky.phase == SKY_BOSS ? GIFT_NONE : GIFT_RAGE;
    }
    return w[nth % n];
}
static void sky_give(ar_game *g, int what, uint32_t ms) {
    sky_state *s = &g->sky;
    if (what == GIFT_GUN) sky_gun(g, ms);
    if (what == GIFT_GUN || what == GIFT_AMMO) {   /* there is ammo in the box with the gun as well */
        memcpy(g->ammo, LOAD, sizeof LOAD);
        if (what == GIFT_AMMO) s->refill_at = ms ? ms : 1, say(g, AGE_BOX);
    } else if (what == GIFT_HEALTH) g->hp = 100, g->got = AG_HEALTH, g->got_amount = 0, g->got_at = ms ? ms : 1, say(g, AGE_BOX);
    else if (what == GIFT_RAGE) s->rage_at = ms ? ms : 1, g->charge_at = 0, g->want = false, say(g, AGE_ROAR);
}
static void store_point(const ar_game *g, int i, float X[3]) {   /* under a sheet with things: right below it, and a little out from the wall. Anywhere else: where he stands */
    const ag_monster *m = &g->m[i];
    float o[3];
    side_of(g, m, o);
    for (int k = 0; k < 3; k++) X[k] = sky_store(g, i) ? (o[k] * .16f - g->up[k] * .36f) * g->unit : m->home[k] + m->tall * .5f * g->up[k];
}
static bool store_open(const ar_game *g, int i) {   /* are there things here at all just now? */
    if (i == g->sky.roof || i == g->sky.guard || i >= g->sky.base_n) return false;
    return sky_store(g, i) ? g->sky.phase != SKY_OPEN : g->sky.phase == SKY_BOSS;
}
/* The places with things: every sheet by itself on a wall; and while the boss is there, all the others too */
static void stores_step(ar_game *g, const ar_se3 *pose, uint32_t ms) {
    sky_state *s = &g->sky;
    float c[3] = {0};
    if (pose) eye_at(pose, c);
    int nth = 0;
    for (int i = 0; i < s->base_n; i++) {
        if (!store_open(g, i)) { s->place[i].what = GIFT_NONE, s->place[i].at = 0; continue; }
        const int me = nth++;
        const bool here = g->gun && !g->down && pose && g->wall == g->m[i].wall;
        float d = 99;
        if (here) {
            float X[3], q = 0;
            store_point(g, i, X);
            for (int k = 0; k < 3; k++) q += (c[k] - X[k]) * (c[k] - X[k]);
            d = sqrtf(q) / g->unit;
            if (d < SKY_AWAY_M) s->place[i].seen = ms;
        }
        s->place[i].near = s->place[i].seen && ms - s->place[i].seen < 500;
        const bool boss_ = s->phase == SKY_BOSS;
        if (s->place[i].taken && (ms - s->place[i].taken < (boss_ ? SKY_PACK_BACK_MS : SKY_GIFT_MS) || (s->place[i].near && !boss_))) { s->place[i].at = 0; continue; }
        s->place[i].taken = 0;
        if (!s->place[i].near && (!s->place[i].look || ms - s->place[i].look > 400)) {   /* it follows what you need, but never changes under your nose */
            s->place[i].look = ms ? ms : 1;
            s->place[i].what = (uint8_t)sky_wish(g, me, i + 1 == s->shop);
        }
        if (d < SKY_REACH_M && s->place[i].what != GIFT_NONE) {
            if (!s->place[i].at) s->place[i].at = ms ? ms : 1;
            if (ms - s->place[i].at < SKY_PACK_MS) continue;
            const int what = s->place[i].what;
            sky_give(g, what, ms);
            s->place[i].taken = ms ? ms : 1, s->place[i].what = GIFT_NONE, s->place[i].at = s->place[i].look = 0;
        } else s->place[i].at = 0;
    }
}
static void sky_step(ar_game *g, const ar_se3 *pose, uint32_t ms) {
    sky_state *s = &g->sky;
    if (!s->on) return;
    stores_step(g, pose, ms);
    if (s->phase == SKY_BOSS) {
        s->touching = false, g->over_at = g->down ? g->over_at : 0;   /* there is always more to be had */
        for (int i = 0; i < g->n; i++) if (i != s->roof && (g->m[i].alive || g->m[i].drop_at)) { sky_clear(g, ms); break; }   /* and nobody else */
        return;
    }
    if (s->rage_at && ms-s->rage_at >= SKY_RAGE_MS) s->rage_at = 0;
    if (!g->gun || g->down || !pose || s->phase == SKY_OPEN) {
        s->touching = false;
        if (g->gun && s->phase == SKY_KEY && ms-s->phase_at > 600) s->away = true;
        return;
    }
    const ag_monster *b = &g->m[s->roof], *door = &g->m[s->door];
    const bool hub = g->wall == b->wall && sky_near(g,pose,s->hub,1.55f);
    if (s->phase == SKY_KEY && !hub && ms-s->phase_at > 600) s->away = true;
    float D[3];
    for (int k=0;k<3;k++) D[k] = door->home[k] + g->up[k]*door->tall*.5f;
    const bool exit = s->phase == SKY_EXIT && g->wall == door->wall && sky_near(g,pose,D,1.75f);
    if (!(exit || (hub && s->phase == SKY_KEY && s->away))) {
        s->touching = false;
        return;
    }
    if (!s->touching) s->touching = true, s->touch_at = ms;
    if (ms-s->touch_at < 250) return;
    if (exit) {
        s->phase = SKY_OPEN;
        s->phase_at = ms;
        g->charge_at = g->ram_at = 0;
        for(int i=0;i<g->n;i++) g->m[i].drop_at=0;
        memset(g->ball,0,sizeof g->ball);
        say(g,AGE_BEST);
    } else {
        g->keys = 2;
        s->phase = SKY_EXIT;
        s->phase_at = ms;
        say(g,AGE_BOX);
    }
    s->touching = false;
}
/* the saw is out: for good, for the berserk, or for the one cut */
static bool sawing(const ar_game *g, uint32_t ms) { return g->ram_at && ms - g->ram_at < AG_SAW_MS; }
static ad_box sky_saw(const ar_game *g, uint32_t ms, const ad_plane *p) {
    const bool one = sawing(g, ms), cutting=one || g->held || (g->sky.saw_at && ms-g->sky.saw_at<150);
    const int f=(cutting?2:0)+(ms/(cutting?42:145)%2);
    float k=1-g->lift, dx=0;
    if (one) {   /* up in no time, a swing across, and away again */
        const float t=(float)(ms-g->ram_at);
        k=t<60?1-t/60:t>AG_SAW_MS-130?(t-(AG_SAW_MS-130))/130:0;
        dx=t<70?70:t<230?70-150*(t-70)/160:-80+60*fminf(1,(t-230)/200);
    }
    return put(p,P_SAW+f,(p->clip.x0+p->clip.x1)/2+(int)dx,p->clip.y1-(g->cowl?17:0)-(one?22:0)+(cutting?(int)(ms/21%3):0)+(int)(k*k*110*GZ));
}
/* The boss's health, along the top. The part he has just lost stays bright for a moment and then runs out, and there is a mark where you have to go at him */
static void sky_hud(ar_game *g,uint32_t ms,const ad_plane *p,ad_box *all) {
    sky_state *s=&g->sky;
    const ag_monster *b=&g->m[s->roof];
    if (s->phase != SKY_BOSS) return;
    const int w=252, h=15, x=(p->clip.x0+p->clip.x1)/2-w/2, y=17, in=w-6, max=enemy[A_SPIDER].hp;
    const float dt=g->last_ms && ms-g->last_ms<100?(float)(ms-g->last_ms):16;
    if (b->hp < s->chip_hp && !s->chip_at) s->chip_at=ms;
    if (s->chip_at && ms-s->chip_at > 320) {
        s->chip_hp-=(int)(dt*(float)max*.0007f)+1;
        if (s->chip_hp<=b->hp) s->chip_hp=b->hp,s->chip_at=0;
    }
    const uint32_t in_=ms-s->phase_at;   /* it fills up when he comes */
    const int show=in_<900?max*(int)in_/900:max, hp=b->hp<show?b->hp:show, chip=s->chip_hp<show?s->chip_hp:show;
    const char *name=dm_boss==A_CYBER?"CYBERDEMON":dm_boss==A_BARON?"BARON OF HELL":"SPIDER MASTERMIND";
    ad_box a=text(p,name,x+w/2-text_w(name,1)/2,y-11,1,0xffffd27au);
    block(p,x,y,w,h,0xff0a0606u), block(p,x+1,y+1,w-2,h-2,0xff6b625au), block(p,x+2,y+2,w-4,h-4,0xff150808u);
    const int full=in*hp/max, lost=in*chip/max;
    const bool hit=b->hurt_at && ms-b->hurt_at<90, down=b->stag_at!=0;
    static const uint32_t RED[5]={0xffff6a4au,0xffe8301cu,0xffc81c10u,0xffa0120au,0xff700a06u}, GOLD[5]={0xfffff0a0u,0xffffd848u,0xfff0b41cu,0xffc88a10u,0xff8a5a08u};
    for(int r=0;r<h-6;r++) {
        const uint32_t *c=down && ms/160&1?GOLD:RED;
        if(lost>full) block(p,x+3+full,y+3+r,lost-full,1,r<3?0xffffe9b0u:0xffe0a050u);
        block(p,x+3,y+3+r,full,1,hit?0xffffd8c8u:c[r*5/(h-6)]);
    }
    for(int k=1;k<20;k++) block(p,x+3+in*k/20,y+3,1,h-6,0xff2a0c0cu);
    if(!s->cuts) block(p,x+3+in*SKY_HALF/100-1,y,2,h,0xffffd27au);
    block(p,x+3+in*SKY_LOW/100-1,y,2,h,0xffffd27au);
    g->hud_box[4]=fit(p,ad_join(a,(ad_box){x,y,x+w,y+h}));
    keep(g,g->hud_box[4],all);
}
/* what lies at the places of this wall */
static void stores_draw(ar_game *g, uint32_t ms, const ar_se3 *pose, const ad_plane *p, ad_box *all) {
    static const struct { uint8_t pic; const char *name; } GIFT[] = {{0, ""}, {0, ""}, {FD_BPAKA0, "AMMO"}, {FD_MEDIA0, "HEALTH"}, {FD_PSTRA0, "BERSERK"}};
    const sky_state *s = &g->sky;
    for (int i = 0; i < s->base_n && g->nbox < AG_BOXES - 12; i++) {
        const ag_monster *m = &g->m[i];
        if (m->wall != g->wall || !store_open(g, i)) continue;
        const uint32_t back = s->phase == SKY_BOSS ? SKY_PACK_BACK_MS : SKY_GIFT_MS, away = s->place[i].taken ? ms - s->place[i].taken : back;
        const int what = s->place[i].what;
        if (away < back - 800 || (away >= back && what == GIFT_NONE) || (s->place[i].taken && s->place[i].near)) continue;
        float X[3], u, v;
        store_point(g, i, X);
        if (!ar_project(&g->lens, pose, X, &u, &v) || u < -40 || u > 520 || v < -40 || v > 400) continue;
        const float depth = pose->R[6] * X[0] + pose->R[7] * X[1] + pose->R[8] * X[2] + pose->t[2];
        const int size = (int)fminf(84, fmaxf(28, 58 * g->unit / fmaxf(.01f, depth))), x = (int)(u + g->ox), y = (int)(v + g->oy) + (int)(3 * sinf((float)ms * .005f));
        ad_box area;
        if (away < back) area = fd_sprite(p, FD_TFOGA0 + (int)(away - (back - 800)) / 80 % 10, x, y, size, size);
        else if (what == GIFT_GUN) {
            const int arm = AG_ORDER[s->unlocked < AG_WEAPONS ? s->unlocked : AG_WEAPONS - 1], id = fd_weapon(arm);
            if (id >= 0) area = fd_sprite(p, id, x, y, size * 3 / 2, size * 4 / 5);
            else {
                const int k = s->unlocked - 1;
                area = pixels(p, BAR_GUN[k].px, BAR_GUN[k].w, BAR_GUN[k].h, x - BAR_GUN[k].w, y - BAR_GUN[k].h, 2, false);
            }
            area = ad_join(area, text(p, AG_NAME[arm], x - text_w(AG_NAME[arm], 1) / 2, y + size / 2 + 3, 1, 0xffffcb65u));
        } else {
            area = fd_sprite(p, GIFT[what].pic, x, y, size, size);
            area = ad_join(area, text(p, GIFT[what].name, x - text_w(GIFT[what].name, 1) / 2, y + size / 2 + 3, 1, 0xffffcb65u));
        }
        keep(g, area, all);
    }
}
static void sky_draw(ar_game *g,uint32_t ms,const ar_se3 *pose,const ad_plane *p,ad_box *all) {
    sky_state *s=&g->sky;
    if (!s->on || !g->gun || !pose || g->nbox>=AG_BOXES-12) return;
    stores_draw(g,ms,pose,p,all);
    if (s->phase==SKY_BOSS) return;
    const ag_monster *door=&g->m[s->door];
    const bool exit=g->wall==door->wall && s->phase>=SKY_KEY;
    if (!exit && (g->wall!=g->m[s->roof].wall || s->phase!=SKY_KEY)) return;
    float X[3],u,v;
    for(int k=0;k<3;k++) X[k]=exit?door->home[k]+g->up[k]*door->tall*.5f:s->hub[k];
    if(!ar_project(&g->lens,pose,X,&u,&v) || u < -60 || u>540 || v < -80 || v>440) return;
    int x=(int)(u+g->ox),y=(int)(v+g->oy);
    if (exit) {
        const uint32_t elapsed=ms-s->phase_at;
        if (s->phase==SKY_OPEN && elapsed>1100) return;
        int w=48,h=68;
        const ad_spot a=ad_place(&g->lens,g->ox,g->oy,pose,door->home,g->up,door->tall);
        if(a.ok) h=(int)fminf(124,fmaxf(26,a.size*.5f)),w=(int)(h*.65f);
        const int shift=s->phase==SKY_OPEN?(int)fmaxf(0,((float)elapsed-420)*.12f):0;
        /* Keep the aperture transparent, even if the animated door is locked. */
        ad_box area=fd_blit(p,FD_DOORTRAK,x-w-shift-6,y-h,7,h*2,0);
        area=ad_join(area,fd_blit(p,FD_DOORTRAK,x+w+shift-1,y-h,7,h*2,0));
        area=ad_join(area,fd_blit(p,s->phase>=SKY_EXIT?FD_EXIT_GRN:FD_EXIT_RED,x-24,y-h-9,48,24,0));
        if(s->phase==SKY_OPEN) {
            area=ad_join(area,fd_sprite(p,FD_TFOGA0+(elapsed/110)%10,x,y,46,60));
        } else {
            area=ad_join(area,fd_sprite(p,FD_BKEYA0+(ms/180)%2,x,y,24,32));
            const char *msg=s->phase==SKY_EXIT?"ENTER":"LOCKED";
            area=ad_join(area,text(p,msg,x-text_w(msg,1)/2,y+18,1,0xffffd66bu));
        }
        keep(g,area,all);
    } else {
        y+=(int)(3*sinf(ms*.005f));
        ad_box area=fd_sprite(p,FD_BKEYA0+(ms/180)%2,x,y,46,50);
        keep(g,area,all);
    }
}
