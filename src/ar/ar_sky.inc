/* Sky Cube. Game state and pixel art only. All distances below are virtual. */
#define SKY_RAGE_MS 12000u
/* Marker 08 measures range to the floating weapon, independent of the roof cube. */
#define SKY_WEAPON_REACH_M 0.55f
#define SKY_WEAPON_RESET_M 0.90f
#define SKY_GIFT_MS 8000u     /* so long until the next thing is there */
static void eye_at(const ar_se3 *p, float c[3]);
static bool sky_hide(const ar_game *g, int i) {
    const sky_state *s = &g->sky;
    if (!s->on) return false;
    if (s->phase == SKY_OPEN) return true;
    if (i+1==s->supply) return true;
    if (i == s->roof) return s->phase != SKY_BOSS;
    if (s->phase == SKY_BOSS) return true;   /* the other places are ammo stations now */
    if (i == s->door && s->phase >= SKY_KEY) return true;
    return g->m[i].kind == AG_BOSS;
}
static void sky_reset(ar_game *g) {
    sky_state *s = &g->sky;
    const int roof = s->roof, door = s->door, start = s->start>2 ? s->start : 2;
    *s = (sky_state){.on=true, .roof=roof, .door=door, .start=start, .unlocked=start, .base_n=s->base_n, .supply=s->supply};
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
    m->kind = AG_BOSS;
    m->actor=A_SPIDER;
    g->sky.base_n=g->n;
    m->any = false;
    ag_size(g,roof,1);
    for (int k = 0; k < 3; k++)
        m->home[k] += g->up[k] * (top - m->tall * (48 - BODY[AG_BOSS].top) / 48);
    g->sky.roof = roof;
    g->sky.door = door;
    if (!g->respawn_ms) g->respawn_ms = 5000;
    sky_reset(g);
    return true;
}
static bool sky_ready(const sky_state *s) {
    return s->phase==SKY_GUNS && !s->supplied && (s->unlocked<AG_WEAPONS || (s->supply && s->stocked));
}
static void supply_point(const ar_game *g,float X[3]) {
    const ag_monster *m=&g->m[g->sky.supply-1];
    for(int k=0;k<3;k++) X[k]=m->home[k]+m->tall*.5f*g->up[k];
}
/* The boss. Shooting only wears him down: at the end he staggers and stays that way until you fly through him */
#define SKY_LOW 10   /* percent of his health */
#define SKY_PACK_M .55f
#define SKY_PACK_MS 200u
#define SKY_PACK_BACK_MS 3000u
static bool sky_boss(const ar_game *g, const ag_monster *m) { return g->sky.on && m == &g->m[g->sky.roof]; }
static bool sky_low(const ar_game *g) { return g->sky.on && g->sky.phase == SKY_BOSS && g->m[g->sky.roof].hp * 100 <= enemy[A_SPIDER].hp * SKY_LOW; }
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
static bool sky_angry(const ar_game *g) {
    return g->sky.on && g->sky.phase == SKY_BOSS && g->m[g->sky.roof].hp * 5 < enemy[A_SPIDER].hp;
}
static void sky_kill(ar_game *g, int i, int gun, uint32_t ms) {
    sky_state *s = &g->sky;
    if (!s->on || g->down) return;
    if (i+1==s->supply) return;
    if (i == s->roof) {
        s->phase = SKY_KEY;
        s->phase_at = ms;
        s->away = s->touching = false;
        sky_clear(g, ms);
        memset(g->ball,0,sizeof g->ball);
        return;
    }
    if (s->phase != SKY_GUNS || (unsigned)gun >= AG_WEAPONS || !owns(g,gun)) return;
    s->credited |= 1u << gun;
    if (s->credited == (1u<<AG_WEAPONS)-1) {
        s->phase = SKY_BOSS;
        s->phase_at = ms;
        s->rage_at = 0;
        s->pack = 0, memset(s->taken, 0, sizeof s->taken);
        memcpy(g->ammo,LOAD,sizeof LOAD);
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
static void pack_point(const ar_game *g, int i, float X[3]) {
    const ag_monster *m = &g->m[i];
    for (int k = 0; k < 3; k++) X[k] = m->home[k] + m->tall * .5f * g->up[k];
}
/* The boss is here: there is a backpack at every other place, and it fills up everything. Back again soon after */
static void packs_step(ar_game *g, const ar_se3 *pose, uint32_t ms) {
    sky_state *s = &g->sky;
    for (int i = 0; i < g->n; i++) {
        if (i != s->roof && (g->m[i].alive || g->m[i].drop_at)) { sky_clear(g, ms); break; }   /* and nobody else */
    }
    for (int i = 0; i < s->base_n; i++) if (s->taken[i] && ms - s->taken[i] >= SKY_PACK_BACK_MS) s->taken[i] = 0;
    g->over_at = g->down ? g->over_at : 0;   /* there is always more to be had */
    int near = 0;
    if (g->gun && !g->down && pose && memcmp(g->ammo, LOAD, sizeof LOAD)) {
        float c[3], best = SKY_PACK_M * SKY_PACK_M * g->unit * g->unit;
        eye_at(pose, c);
        for (int i = 0; i < s->base_n; i++) {
            if (i == s->roof || g->m[i].wall != g->wall || g->m[i].wall == g->m[s->roof].wall || s->taken[i]) continue;
            float X[3], d = 0;
            pack_point(g, i, X);
            for (int k = 0; k < 3; k++) d += (c[k] - X[k]) * (c[k] - X[k]);
            if (d < best) best = d, near = i + 1;
        }
    }
    if (near) {
        if (s->pack != near) s->pack = near, s->pack_at = ms;
        s->pack_seen = ms;
        if (ms - s->pack_at < SKY_PACK_MS) return;
        memcpy(g->ammo, LOAD, sizeof LOAD);
        s->taken[near - 1] = s->refill_at = ms ? ms : 1;
        s->pack = 0;
        say(g, AGE_BOX);
    } else if (s->pack && (ms - s->pack_seen > 250 || g->down)) s->pack = 0;   /* a marker lost for a moment doesn't matter */
}
static void sky_step(ar_game *g, const ar_se3 *pose, uint32_t ms) {
    sky_state *s = &g->sky;
    if (!s->on) return;
    if (s->phase == SKY_BOSS) { s->touching = false; packs_step(g, pose, ms); return; }
    if (s->rage_at && ms-s->rage_at >= SKY_RAGE_MS) s->rage_at = 0;
    /* Only one pickup per approach. Brief tracking gaps do not restock it. */
    if(s->supply && s->phase==SKY_GUNS) {
        float X[3];
        supply_point(g,X);
        bool here=g->gun && !g->down && pose && g->wall==g->m[s->supply-1].wall;
        if(here && sky_near(g,pose,X,SKY_WEAPON_RESET_M)) s->supply_seen=ms;
        else if(ms-s->supply_seen>=800) s->supplied=false;
        s->stocked=!s->gift_at || ms-s->gift_at>=SKY_GIFT_MS;
        if(s->unlocked>=AG_WEAPONS && !s->supply_at) {   /* nothing you have no use for */
            if(s->gift==0 && !memcmp(g->ammo,LOAD,sizeof LOAD)) s->gift=1;
            if(s->gift==1 && g->hp>=100) s->gift=2;
        }
        if(sky_ready(s) && here && sky_near(g,pose,X,SKY_WEAPON_REACH_M)) {
            if(!s->supply_at) s->supply_at=ms;
            if(ms-s->supply_at>=250) {
                s->supplied=true;
                s->supply_at=0;
                if(s->unlocked<AG_WEAPONS) {
                    g->next=(ag_weapon)AG_ORDER[s->unlocked++];
                    g->ammo[GUN[g->next].pool]=LOAD[GUN[g->next].pool];
                    g->flip_at=ms;
                    say(g,AGE_BOX);
                } else {
                    if(s->gift==0) memcpy(g->ammo,LOAD,sizeof LOAD), s->refill_at=ms?ms:1, say(g,AGE_BOX);
                    else if(s->gift==1) g->hp=100, g->got=AG_HEALTH, g->got_amount=0, g->got_at=ms?ms:1, say(g,AGE_BOX);
                    else s->rage_at=ms?ms:1, g->charge_at=0, g->want=false, say(g,AGE_ROAR);
                    s->gift=(s->gift+1)%3, s->gift_at=ms?ms:1, s->stocked=false;
                }
            }
        } else s->supply_at=0;
    }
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
    if (!(exit || (hub && (s->phase == SKY_GUNS || (s->phase == SKY_KEY && s->away))))) {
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
    } else if (s->phase == SKY_KEY) {
        g->keys = 2;
        s->phase = SKY_EXIT;
        s->phase_at = ms;
        say(g,AGE_BOX);
    } else {
        if (!s->supply && sky_ready(s)) {
            g->next = (ag_weapon)AG_ORDER[s->unlocked++];
            g->flip_at = ms;
            say(g,AGE_BOX);
        }
    }
    s->touching = false;
}
static ad_box sky_saw(const ar_game *g, uint32_t ms, const ad_plane *p) {
    const bool cutting=g->held || (g->sky.saw_at && ms-g->sky.saw_at<150);
    const int f=(cutting?2:0)+(ms/(cutting?58:145)%2);
    const float k=1-g->lift;
    return put(p,P_SAW+f,(p->clip.x0+p->clip.x1)/2,p->clip.y1-(g->cowl?17:0)+(cutting?(int)(ms/21%3):0)+(int)(k*k*80*GZ));
}
/* No words along the top any more (9.9.1): the bar at the bottom underlines each gun that has had its kill. Only the boss's health is up there, while he is about */
static void sky_hud(ar_game *g,uint32_t ms,const ad_plane *p,ad_box *all) {
    sky_state *s=&g->sky;
    const ag_monster *b=&g->m[s->roof];
    const int x=p->clip.x0+6, y=5;
    if (s->phase != SKY_BOSS) return;
    if (g->wall == b->wall) s->met_at = ms ? ms : 1;
    if (!s->met_at || ms-s->met_at >= 15000) return;
    const int max=enemy[A_SPIDER].hp;
    if (b->hp < s->chip_hp && !s->chip_at) s->chip_at=ms;
    if (s->chip_at && ms-s->chip_at > 360) s->chip_hp=b->hp,s->chip_at=0;
    fd_blit(p,FD_WELL,x,y,198,13,0);
    block(p,x+2,y+2,194,9,0xff481225);
    block(p,x+2,y+2,194*s->chip_hp/max,9,0xffffd78b);
    block(p,x+2,y+2,194*b->hp/max,9,ms-b->hurt_at<85?0xffffeddd:sky_angry(g)?0xfff73717:0xffca2350);
    for(int k=1;k<10;k++) block(p,x+2+194*k/10,y+2,1,9,0xff401b30);
    g->hud_box[4]=fit(p,(ad_box){x,y,x+198,y+13});
    keep(g,g->hud_box[4],all);
}
static void packs_draw(ar_game *g, uint32_t ms, const ar_se3 *pose, const ad_plane *p, ad_box *all) {
    const sky_state *s = &g->sky;
    for (int i = 0; i < s->base_n && g->nbox < AG_BOXES - 12; i++) {
        const ag_monster *m = &g->m[i];
        if (i == s->roof || m->wall != g->wall || m->wall == g->m[s->roof].wall) continue;
        const uint32_t away = s->taken[i] ? ms - s->taken[i] : SKY_PACK_BACK_MS;
        if (away < SKY_PACK_BACK_MS - 800) continue;
        float X[3], u, v;
        pack_point(g, i, X);
        if (!ar_project(&g->lens, pose, X, &u, &v) || u < -40 || u > 520 || v < -40 || v > 400) continue;
        const float depth = pose->R[6] * X[0] + pose->R[7] * X[1] + pose->R[8] * X[2] + pose->t[2];
        const int size = (int)fminf(84, fmaxf(28, 58 * g->unit / fmaxf(.01f, depth))), x = (int)(u + g->ox), y = (int)(v + g->oy) + (int)(3 * sinf((float)ms * .005f));
        ad_box area;
        if (away < SKY_PACK_BACK_MS) area = fd_sprite(p, FD_TFOGA0 + (int)(away - (SKY_PACK_BACK_MS - 800)) / 80 % 10, x, y, size, size);
        else {
            const bool full = !memcmp(g->ammo, LOAD, sizeof LOAD);
            area = fd_sprite(p, FD_BPAKA0, x, y, size, size);
            if (!full) area = ad_join(area, text(p, "AMMO", x - text_w("AMMO", 1) / 2, y + size / 2 + 3, 1, 0xffffcb65u));
        }
        keep(g, area, all);
    }
}
static void sky_draw(ar_game *g,uint32_t ms,const ar_se3 *pose,const ad_plane *p,ad_box *all) {
    sky_state *s=&g->sky;
    if (!s->on || !g->gun || !pose || g->nbox>=AG_BOXES-12) return;
    if (s->phase==SKY_BOSS) { packs_draw(g,ms,pose,p,all); return; }
    const ag_monster *door=&g->m[s->door];
    const bool exit=g->wall==door->wall && s->phase>=SKY_KEY;
    bool supply=s->supply && g->wall==g->m[s->supply-1].wall;
    if(supply && !sky_ready(s)) return;
    if (!exit && !supply && (g->wall!=g->m[s->roof].wall || s->phase>=SKY_EXIT)) return;
    float X[3],u,v;
    for(int k=0;k<3;k++) X[k]=exit?door->home[k]+g->up[k]*door->tall*.5f:s->hub[k];
    if(supply) supply_point(g,X);
    const bool offer=(supply || !s->supply) && sky_ready(s);
    if(!exit && !offer && s->phase!=SKY_KEY) return;   /* no ammo at the cube */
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
        ad_box area={0};
        if(s->phase==SKY_KEY) {
            area=fd_sprite(p,FD_BKEYA0+(ms/180)%2,x,y,46,50);
        } else if(offer) {
            static const struct { int pic; const char *name; } GIFT[3]={{FD_BPAKA0,"AMMO"},{FD_MEDIA0,"HEALTH"},{FD_PSTRA0,"BERSERK"}};
            const bool gun=s->unlocked<AG_WEAPONS;
            const int arm=gun?AG_ORDER[s->unlocked]:0,id=gun?fd_weapon(arm):0;
            if(!gun) {
                area=fd_sprite(p,GIFT[s->gift].pic,x,y,48,48);
                area=ad_join(area,text(p,GIFT[s->gift].name,x-text_w(GIFT[s->gift].name,1)/2,y+27,1,0xffffcb65u));
            } else if(id>=0) area=fd_sprite(p,id,x,y,94,48);
            else {
                int k=s->unlocked-1;
                area=pixels(p,BAR_GUN[k].px,BAR_GUN[k].w,BAR_GUN[k].h,
                            x-BAR_GUN[k].w,y-BAR_GUN[k].h,2,false);
            }
        }
        keep(g,area,all);
    }
}
