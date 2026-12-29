/* The full game: the places with things to pick up, the big one under the box, the boss, and what he leaves you with. All distances below are virtual. */
#define SKY_RAGE_MS 12000u
#define SKY_NEED 10           /* kills until the boss comes */
#define SKY_HALF 50           /* percent of his health: he staggers for the first time, */
#define SKY_LOW 10            /* and for the last */
#define SKY_BACK_MS 10000u    /* so long until there is something at an empty place again, */
#define SKY_BACK_BOSS_MS 9000u /* and while the boss is there */
#define SKY_AGAIN_MS 60000u   /* the boss is back this long after he fell */
#define SKY_CLEAR_M 1.4f      /* nothing ever appears nearer to you than this */
#define SKY_WON_MS 6000u
static void eye_at(const ar_se3 *p, float c[3]);
static float to_him(const ar_game *g, int i, uint32_t ms);
static bool sky_store(const ar_game *g, int i) { return g->sky.on && g->m[i].spot == 4; }   /* a place with things */
static bool sky_hide(const ar_game *g, int i) {   /* a place with nobody. Whoever is on a wall is always there, boss or no boss */
    const sky_state *s = &g->sky;
    if (!s->on) return false;
    if (sky_store(g, i)) return true;
    if (i == s->roof) return s->phase != SKY_BOSS && !(s->won_at && !g->m[i].alive);   /* he is seen to fall */
    if (i == s->guard) return s->phase != SKY_GUNS || (s->won_at && !g->m[s->roof].alive);
    return g->m[i].kind == AG_BOSS;
}
static void sky_begin(ar_game *g, uint32_t ms) {   /* here he comes */
    sky_state *s = &g->sky;
    ag_monster *b = &g->m[s->roof];
    s->phase = SKY_BOSS, s->phase_at = ms, s->rage_at = 0, s->cuts = 0, s->won_at = 0;
    b->hp = s->chip_hp = full_hp(b), b->alive = true, b->beam = b->vis = b->burnt = 0;
    b->turn_ms = b->shown_at = b->stag_at = b->hurt_at = b->dead_at = b->drop_at = b->fire_at = b->wind_at = b->ram_ms = 0;
    b->burst = 0, b->gibbed = b->rammed = false, b->nhit = 0;
    if (s->guard >= 0) g->m[s->guard].drop_at = 0;
    memset(g->ball, 0, sizeof g->ball);
}
static void sky_comes(ar_game *g, uint32_t ms) {   /* and whoever kept his place goes */
    ag_monster *b = g->sky.guard >= 0 ? &g->m[g->sky.guard] : NULL;
    sky_begin(g, ms);
    if (b && b->alive) b->alive = false, g->alive--, b->gibbed = true, b->dead_at = ms;
    say(g, AGE_ROAR);
}
/* seconds until he is back, 0 = that is not what he waits for */
int ag_boss_in(const ar_game *g) {
    const sky_state *s = &g->sky;
    const uint32_t t = g->last_ms - s->phase_at;
    return !s->on || s->phase != SKY_GUNS || !s->wins ? 0 : t < SKY_AGAIN_MS ? (int)((SKY_AGAIN_MS - t + 999) / 1000) : 1;
}
static void sky_reset(ar_game *g) {
    sky_state *s = &g->sky;
    const int start = g->opt.guns ? AG_WEAPONS : s->start > 2 ? s->start < AG_WEAPONS ? s->start : AG_WEAPONS : 2;
    const float U[3] = {s->under[0], s->under[1], s->under[2]};
    *s = (sky_state){.on=true, .roof=s->roof, .guard=s->guard, .shop=s->shop, .start=s->start, .unlocked=start, .base_n=s->base_n, .need=s->need, .under={U[0], U[1], U[2]}};
    g->n=s->base_n;
    g->dial.source=0;
    g->want=false;
    g->spin_at=g->spun_at=g->charge_at=0;
    memset(g->ball,0,sizeof g->ball);
    memset(g->bolt,0,sizeof g->bolt);
    memset(g->splash,0,sizeof g->splash);
    g->weapon = g->next = g->asked = AG_SHOTGUN;
    g->last_shot = g->flip_at = g->got_at = 0;
    g->rocket.on = false;
    g->alive = g->n;
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        m->burst=m->item=m->seen_ms=0;
        m->alive = true;
        m->hp = full_hp(m);
        m->ram_ms = m->stag_at = m->fire_at = m->wind_at = 0;
        m->hurt_at = m->dead_at = m->drop_at = m->shown_at = m->nhit = 0;
        m->turn_ms = 0, m->rot = 0;
        m->beam = m->vis = m->burnt = m->lean = m->squash = m->lean_v = m->squash_v = 0;
        m->gibbed = m->rammed = m->treat = false;
        go_clear(&WOUND[i]);
    }
    s->chip_hp = g->m[s->roof].hp;
    if (g->opt.need == 0) sky_begin(g, g->last_ms);
}
bool ag_sky_start(ar_game *g, int roof) {
    if (roof < 0 || roof >= g->n || !g->m[roof].turns) return false;
    ag_monster *m = &g->m[roof];
    if (m->home[1] >= 0) return false; /* reject a floor box */
    const float top = m->tall * (48 - BODY[m->kind].top) / 48;
    for (int k = 0; k < 3; k++) g->sky.under[k] = m->home[k] + g->up[k] * top;
    m->kind = AG_BOSS;
    m->actor=A_SPIDER;
    g->sky.on = true;
    g->sky.base_n=g->n;
    m->any = false;
    ag_size(g,roof,1);
    for (int k = 0; k < 3; k++)
        m->home[k] += g->up[k] * (top - m->tall * (48 - BODY[AG_BOSS].top) / 48);
    g->sky.roof = roof;
    g->sky.guard = -1;
    if (g->sky.need < 1) g->sky.need = SKY_NEED;
    if (g->opt.need < 0) g->opt.need = g->sky.need;
    if (g->n < AG_MAX) {   /* until the boss comes, one of the big ones keeps his place under the box */
        ag_monster *b = &g->m[g->n];
        *b = *m, b->kind = AG_GUARD, b->actor = A_MANCUBUS, b->spot = 5, b->through = b->turns = true, b->life = b->free = 0, b->dressed = 0;
        g->sky.guard = g->n++, g->sky.base_n = g->n;
    }
    if (!g->respawn_ms) g->respawn_ms = 10000;
    new_run(g);
    return true;
}
void ag_options(ar_game *g, const ag_options_t *o) {
    const bool again = g->opt.guns != o->guns || g->opt.need != o->need || g->opt.skill != o->skill;
    g->opt = *o;
    if (o->need > 0) g->sky.need = o->need;
    if (again && g->sky.on) new_run(g);
}
/* The boss. Shooting only wears him down: at half he staggers, and stays that way until you have been at him with the saw. Then he goes on, a wreck, until there
 * is a tenth left, and the second time is the end of him */
static bool sky_boss(const ar_game *g, const ag_monster *m) { return g->sky.on && m == &g->m[g->sky.roof]; }
static int sky_floor(const ar_game *g) { return enemy[A_SPIDER].hp * (g->sky.cuts ? SKY_LOW : SKY_HALF) / 100; }   /* shots can't take him below this */
static bool sky_low(const ar_game *g) { return g->sky.on && g->sky.phase == SKY_BOSS && g->m[g->sky.roof].hp <= sky_floor(g); }
static void sky_hold(const ar_game *g, ag_monster *m) { if (sky_boss(g, m) && m->hp < sky_floor(g)) m->hp = sky_floor(g); }
static bool sky_angry(const ar_game *g) { return g->sky.on && g->sky.phase == SKY_BOSS && g->sky.cuts; }
static float turn_speed(const ar_game *g, const ag_monster *m) {   /* radians a second */
    (void)m;
    return g->sky.on ? 1e6f : 3.5f;   /* 10.9: he always faces you, at once (fr0g, 29 Dec: "take away the turning rate") */
}
static void sky_kill(ar_game *g, int i, uint32_t ms) {
    sky_state *s = &g->sky;
    if (!s->on || g->down) return;
    if (i == s->roof) {   /* he is dead: the next round, with all you have */
        s->phase = SKY_GUNS, s->phase_at = ms, s->won_at = ms ? ms : 1, s->wins++, s->kills = 0;
        memset(g->ball,0,sizeof g->ball);
        if (s->guard >= 0) { ag_monster *b = &g->m[s->guard]; if (b->alive) b->alive = false, g->alive--; b->gibbed = true, b->dead_at = ms, b->drop_at = 0; }
        say(g, AGE_BEST);
        return;
    }
    if (s->phase != SKY_GUNS || s->wins || g->opt.need == 0) return;   /* the first time it takes kills, after that only time */
    if (++s->kills >= s->need) {
        sky_comes(g, ms);
    }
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
/* You have it. The sound, the light at the edges of the picture and the words all come from here, so they come together, and at whatever there is: it can always
 * be taken, full or not. full: all of that kind of ammo */
static void take(ar_game *g, int what, int arg, bool full, uint32_t ms) {
    static const char *const AMMO[AG_POOLS] = {"SHOTGUN SHELLS", "BULLETS", "ROCKETS", "ENERGY CELLS"};
    static const int some[AG_POOLS] = {8, 50, 4, 50};
    g->got_at = g->took_at = ms ? ms : 1, g->collected++;
    g->took = (uint8_t)what, g->took_arg = (uint8_t)arg;
    float u, v;
    if (g->seen_pose && ar_project(&g->lens, &g->last_pose, g->took_from, &u, &v)) g->took_xy[0] = u + g->ox, g->took_xy[1] = v + g->oy, g->took_metre = g->lens.fx / .5f;
    else g->took_at = 0;
    switch (what) {
    case GIFT_GUN: {
        if (!owns(g, arg)) {
            for (int k = 0; k < AG_WEAPONS; k++) if (AG_ORDER[k] == arg && k >= g->sky.unlocked) g->sky.unlocked = k + 1;
            g->sky.wheel_set = false;
            /* 10.9: with the wheel in use the gun is always the one it is on, a new one too. It used to be put in his hands, and MK5-1's lights, which only know the wheel, showed another gun until
             * he turned it */
            if (g->dial.source) ag_select(g, AG_PLACE[g->dial.slot]);
            else g->next = (ag_weapon)arg, g->flip_at = g->got_at;
        }
        g->ammo[GUN[arg].pool] = LOAD[GUN[arg].pool];
        snprintf(g->got, sizeof g->got, "YOU GOT THE %s!", AG_NAME[arg]);
        say(g, AGE_BOX);
        break;
    }
    case GIFT_AMMO:
        if (arg >= AG_POOLS) { memcpy(g->ammo, LOAD, sizeof LOAD), snprintf(g->got, sizeof g->got, "A BACKPACK FULL OF AMMO!"); say(g, AGE_GOT); break; }
        g->ammo[arg] = full || g->ammo[arg] + some[arg] > LOAD[arg] ? LOAD[arg] : g->ammo[arg] + some[arg];
        snprintf(g->got, sizeof g->got, "PICKED UP %s", AMMO[arg]);
        say(g, AGE_GOT);
        break;
    case GIFT_RAGE:
        g->sky.rage_at = g->got_at, g->charge_at = 0, g->want = false;
        snprintf(g->got, sizeof g->got, "BERSERK!");
        say(g, AGE_BEST), say(g, AGE_REV);
        break;
    default:
        g->hp = full || g->hp + AG_MED_HP > 100 ? 100 : g->hp + AG_MED_HP;
        snprintf(g->got, sizeof g->got, "PICKED UP A MEDIKIT");
        say(g, AGE_GOT);
    }
}
/* Is he at X? Not only where he is in this picture, but on his way there from the last one, and a little ahead: it takes that long to be seen. This close to a wall its sheets
 * are often out of the picture, so for a moment he goes on the way he was flying */
static bool my_way(const ar_game *g, int wall, uint32_t ms, float a[3], float b[3]) {   /* from there to there, by this wall */
    const uint32_t age = ms - g->eye_ms;
    if (!g->eye_on || g->eye_wall != wall || age > 350) return false;
    for (int k = 0; k < 3; k++) a[k] = g->eye_was[k], b[k] = g->eye[k] + g->eye_v[k] * ((float)age * .001f + .05f);
    return true;
}
static float from_me(const ar_game *g, int wall, const float X[3], uint32_t ms) {   /* metres */
    float a[3], b[3], d = 0, t = 0, l = 0;
    if (!my_way(g, wall, ms, a, b)) return 99;
    for (int k = 0; k < 3; k++) t += (X[k] - a[k]) * (b[k] - a[k]), l += (b[k] - a[k]) * (b[k] - a[k]);
    t = l > 1e-9f ? fmaxf(0, fminf(1, t / l)) : 1;
    for (int k = 0; k < 3; k++) { const float e = a[k] + (b[k] - a[k]) * t - X[k]; d += e * e; }
    return sqrtf(d) / g->unit;
}
/* What do you need most? Each place gives another one of those, so there is a choice. gun: this is where the guns are */
static int sky_wish(const ar_game *g, int nth, bool gun) {
    int w[8], n = 0;
    const bool guns = g->sky.unlocked < AG_WEAPONS, fight = g->sky.phase == SKY_BOSS;
    const float ammo = sky_ammo(g, NULL);
    if (gun && guns && !fight) return GIFT_GUN;
    if (g->hp <= 35) w[n++] = GIFT_HEALTH;
    if (ammo < .35f) w[n++] = GIFT_AMMO;
    if (guns) w[n++] = GIFT_GUN;
    if (g->hp <= 75 && g->hp > 35) w[n++] = GIFT_HEALTH;
    if (ammo < .8f && ammo >= .35f) w[n++] = GIFT_AMMO;
    if (!n || (!guns && n < 3 && !fight)) w[n++] = fight ? GIFT_AMMO : GIFT_RAGE;
    if (n < 3 && g->hp > 75) w[n++] = GIFT_HEALTH;
    return w[nth % n];
}
static void store_point(const ar_game *g, int i, float X[3]) {   /* right below its sheet, and a little out from the wall */
    const ag_monster *m = &g->m[i];
    float o[3];
    side_of(g, m, o);
    for (int k = 0; k < 3; k++) X[k] = (o[k] * .14f - g->up[k] * .34f) * g->unit;
}
/* The places with things: every sheet by itself on a wall. What lies there stays the same until you have it, or until you have been away for a while and don't need it any more */
static void stores_step(ar_game *g, uint32_t ms) {
    sky_state *s = &g->sky;
    int nth = 0;
    for (int i = 0; i < s->base_n; i++) {
        if (!sky_store(g, i)) continue;
        const int me = nth++;
        const bool here = g->eye_on && g->eye_wall == g->m[i].wall && ms - g->eye_ms < 350;
        float X[3];
        store_point(g, i, X);
        const float d = here ? from_me(g, g->m[i].wall, X, ms) : 99;
        if (here) s->place[i].seen = ms ? ms : 1;
        const bool away = !s->place[i].seen || ms - s->place[i].seen > 6000;
        if (s->place[i].what == GIFT_NONE) {
            if (s->place[i].taken && (ms - s->place[i].taken < (s->phase == SKY_BOSS ? SKY_BACK_BOSS_MS : SKY_BACK_MS) || d < SKY_CLEAR_M)) continue;
        } else if (!(away && ms - s->place[i].since > 6000)) goto there;
        s->place[i].what = (uint8_t)sky_wish(g, me, i + 1 == s->shop);
        s->place[i].arg = s->place[i].what == GIFT_GUN ? AG_ORDER[s->unlocked < AG_WEAPONS ? s->unlocked : 1 + (int)(dice(g) % (AG_WEAPONS - 1))] : AG_POOLS;
        s->place[i].since = ms ? ms : 1;
    there:
        if (g->gun && !g->down && d < AG_TAKE_M && ms - s->place[i].since > 500) {
            memcpy(g->took_from, X, sizeof X);
            take(g, s->place[i].what, s->place[i].arg, true, ms);
            s->place[i].what = GIFT_NONE, s->place[i].taken = ms ? ms : 1;
        }
    }
}
static void sky_step(ar_game *g, uint32_t ms) {
    sky_state *s = &g->sky;
    if (!s->on) return;
    if (g->last_ms) stores_step(g, ms);
    if (s->won_at && ms - s->won_at > SKY_WON_MS + 4000) {
        s->won_at = 0;
    }
    if (s->phase == SKY_GUNS && s->wins && !g->down && ms - s->phase_at >= SKY_AGAIN_MS && to_him(g, s->roof, ms) > SKY_CLEAR_M) sky_comes(g, ms);
    if (s->rage_at && ms-s->rage_at >= SKY_RAGE_MS) s->rage_at = 0;
}
/* the saw is out: for good, for the berserk, or for the one cut */
static bool sawing(const ar_game *g, uint32_t ms) { return g->ram_at && ms - g->ram_at < AG_SAW_MS; }
static ad_box sky_saw(const ar_game *g, uint32_t ms, const ad_plane *p) {
    const bool one = sawing(g, ms), cutting=one || g->held || (g->sky.saw_at && ms-g->sky.saw_at<150);
    const int f=(cutting?2:0)+(ms/(cutting?42:145)%2);
    float k=1-g->lift, dx=0, dy=0;
    if (one) {   /* up in no time, right through him from one side to the other, and away again */
        const float t=(float)(ms-g->ram_at);
        k=t<45?1-t/45:t>AG_SAW_MS-130?(t-(AG_SAW_MS-130))/130:0;
        const float q=t<40?0:t<250?(t-40)/210:1, e=1-(1-q)*(1-q)*(1-q);
        dx=118-216*e+(t>300?60*fminf(1,(t-300)/200):0), dy=-12*sinf(3.1416f*e);
    }
    return put(p,P_SAW+f,(p->clip.x0+p->clip.x1)/2+(int)dx,p->clip.y1-(one?6:0)+(int)dy+(cutting?(int)(ms/21%3):0)+(int)(k*k*110*GZ));
}
/* The boss's health, along the top. The part he has just lost stays bright for a moment and then runs out, and there is a mark where you have to go at him */
static void sky_hud(ar_game *g,uint32_t ms,const ad_plane *p,ad_box *all) {
    sky_state *s=&g->sky;
    const ag_monster *b=&g->m[s->roof];
    const char *name=dm_boss==A_CYBER?"CYBERDEMON":dm_boss==A_BARON?"BARON OF HELL":"SPIDER MASTERMIND";
    if (s->phase != SKY_BOSS) {
        if (s->won_at && ms-s->won_at<SKY_WON_MS && !g->down) {
            char line[48];
            snprintf(line,sizeof line,"%s IS DEAD",name);
            const int mid=(p->clip.x0+p->clip.x1)/2;
            ad_box a=text(p,line,mid-text_w(line,2)/2,WORDS_Y(p)-31,2,ms/220&1?0xffffd43au:0xfffff2c0u);
            snprintf(line,sizeof line,"ROUND %d",s->wins+1);
            if (ms-s->won_at>1500) a=ad_join(a,text(p,line,mid-text_w(line,2)/2,WORDS_Y(p),2,0xffff5a30u));
            keep(g,g->hud_box[4]=a,all);
        }
        return;
    }
    const int w=252, h=13, x=(p->clip.x0+p->clip.x1)/2-w/2, y=12, in=w-6, max=enemy[A_SPIDER].hp;
    const float dt=g->last_ms && ms-g->last_ms<100?(float)(ms-g->last_ms):16;
    if (b->hp < s->chip_hp && !s->chip_at) s->chip_at=ms;
    if (s->chip_at && ms-s->chip_at > 320) {
        s->chip_hp-=(int)(dt*(float)max*.0007f)+1;
        if (s->chip_hp<=b->hp) s->chip_hp=b->hp,s->chip_at=0;
    }
    const uint32_t in_=ms-s->phase_at;   /* it fills up when he comes */
    const int show=in_<900?max*(int)in_/900:max, hp=b->hp<show?b->hp:show, chip=s->chip_hp<show?s->chip_hp:show;
    ad_box a=text(p,name,x+w/2-text_w(name,1)/2,y-9,1,0xffffd27au);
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
static ad_box fog(const ad_plane *p, float t, float x, float y, int size);
/* one thing to pick up, as big as it is: metres across. Nothing is written under it, everybody knows what these are */
static int thing_looks(int what, int arg, bool box, float *wide) {   /* its picture, and how wide it is, metres */
    *wide = .26f;
    if (what == GIFT_GUN) return *wide = .52f, fd_weapon(arg);
    if (what == GIFT_HEALTH) return *wide = .27f, FD_MEDIA0;
    if (what == GIFT_RAGE) return *wide = .27f, FD_PSTRA0;
    if (arg < AG_POOLS) return *wide = box ? .27f : .2f, (box ? FD_SBOXA0 : FD_SHELA0) + arg;
    return FD_BPAKA0;
}
static ad_box thing(const ad_plane *p, int what, int arg, bool box, float x, float y, float metre, uint32_t ms) {
    float wide;
    const int pic = thing_looks(what, arg, box, &wide);
    const int w = (int)fminf(230, fmaxf(what == GIFT_GUN ? 26 : 13, wide * metre)), h = (w * fd_img[pic].h + fd_img[pic].w / 2) / fd_img[pic].w;
    return fd_blit(p, pic, (int)x - w / 2, (int)(y + 2.5f * sinf((float)ms * .005f)) - h / 2, w, h, 0);
}
/* what lies at the places of this wall */
static void stores_draw(ar_game *g, uint32_t ms, const ar_se3 *pose, const ad_plane *p, ad_box *all) {
    const sky_state *s = &g->sky;
    if (pose == &g->spose ? g->hold_side : g->hold) return;
    for (int i = 0; i < s->base_n && g->nbox < AG_BOXES - 12; i++) {
        const ag_monster *m = &g->m[i];
        if (m->wall != g->wall || !sky_store(g, i) || s->place[i].what == GIFT_NONE) continue;
        float X[3], u, v;
        store_point(g, i, X);
        if (!ar_project(&g->lens, pose, X, &u, &v) || u < -90 || u > 570 || v < -90 || v > 450) continue;
        const float metre = g->lens.fx * g->unit / fmaxf(.05f, pose->R[6] * X[0] + pose->R[7] * X[1] + pose->R[8] * X[2] + pose->t[2]);
        const uint32_t new_ = ms - s->place[i].since;
        ad_box a = {0};
        if (new_ > 260 && !wall_thing(g, m, s->place[i].what, s->place[i].arg, true, X, pose, p, ms, &a)) a = thing(p, s->place[i].what, s->place[i].arg, true, u + g->ox, v + g->oy, metre, ms);
        if (new_ < 700) a = ad_join(a, fog(p, (float)new_ / 700, u + g->ox, v + g->oy, (int)fminf(200, .5f * metre)));
        keep(g, a, all);
    }
}
