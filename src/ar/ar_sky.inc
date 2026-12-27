/* Sky Cube. Game state and pixel art only. All distances below are virtual. */
#define SKY_RAGE_MS 12000u
/* Marker 08 measures range to the floating weapon, independent of the roof cube. */
#define SKY_WEAPON_REACH_M 0.75f
#define SKY_WEAPON_RESET_M 1.10f
static void eye_at(const ar_se3 *p, float c[3]);
static bool sky_hide(const ar_game *g, int i) {
    const sky_state *s = &g->sky;
    if (!s->on) return false;
    if (s->phase == SKY_OPEN) return true;
    if (i+1==s->supply) return true;
    if (i == s->roof) return s->phase != SKY_BOSS;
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
        memset(m->move,0,sizeof m->move);
        m->alive = true;
        m->hp = full_hp(m);
        m->ram_ms = m->stag_at = m->zap_at = m->fire_at = m->wind_at = 0;
        m->hurt_at = m->dead_at = m->drop_at = m->shown_at = m->nhit = 0;
        m->beam = m->vis = m->burnt = m->lean = m->squash = m->lean_v = m->squash_v = 0;
        m->gibbed = m->treat = false;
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
    g->race.off = true;
    if (!g->respawn_ms) g->respawn_ms = 5000;
    sky_reset(g);
    return true;
}
static bool sky_ready(const sky_state *s) {
    return s->phase==SKY_GUNS && s->unlocked<AG_WEAPONS && !s->supplied;
}
static void supply_point(const ar_game *g,float X[3]) {
    const ag_monster *m=&g->m[g->sky.supply-1];
    for(int k=0;k<3;k++) X[k]=m->home[k]+m->tall*.5f*g->up[k];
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
        g->m[s->door].stag_at = 0;
        memset(g->ball,0,sizeof g->ball);
        return;
    }
    if (s->phase != SKY_GUNS || (unsigned)gun >= AG_WEAPONS || !owns(g,gun)) return;
    s->credited |= 1u << gun;
    if (s->credited == (1u<<AG_WEAPONS)-1) {
        s->phase = SKY_BOSS;
        s->phase_at = ms;
        s->rage_at = 0;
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
static void sky_step(ar_game *g, const ar_se3 *pose, uint32_t ms) {
    sky_state *s = &g->sky;
    if (!s->on) return;
    if (s->rage_at && ms-s->rage_at >= SKY_RAGE_MS) s->rage_at = 0;
    /* Only one pickup per approach. Brief tracking gaps do not restock it. */
    if(s->supply && s->phase==SKY_GUNS) {
        float X[3];
        supply_point(g,X);
        bool here=g->gun && !g->down && pose && g->wall==g->m[s->supply-1].wall;
        if(here && sky_near(g,pose,X,SKY_WEAPON_RESET_M)) s->supply_seen=ms;
        else if(ms-s->supply_seen>=800) s->supplied=false;
        if(sky_ready(s) && here && sky_near(g,pose,X,SKY_WEAPON_REACH_M)) {
            if(!s->supply_at) s->supply_at=ms;
            if(ms-s->supply_at>=250) {
                g->next=(ag_weapon)AG_ORDER[s->unlocked++];
                g->ammo[GUN[g->next].pool]=LOAD[GUN[g->next].pool];
                g->flip_at=ms;
                s->supplied=true;
                s->supply_at=0;
                say(g,AGE_BOX);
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
    if (!(exit || (hub && (s->phase <= SKY_BOSS || (s->phase == SKY_KEY && s->away))))) {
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
        if(memcmp(g->ammo,LOAD,sizeof LOAD)) {
            memcpy(g->ammo,LOAD,sizeof LOAD);
            if(!s->refill_at || ms-s->refill_at>=1100) say(g,AGE_BOX);
            s->refill_at=ms?ms:1;
        }
        g->over_at = 0;
    }
    s->touching = false;
}
#include "saw.inc"
static ad_box sky_saw(const ar_game *g, uint32_t ms, const ad_plane *p) {
    const bool cutting=g->held || (g->sky.saw_at && ms-g->sky.saw_at<150);
    const int f=(cutting?2:0)+(ms/(cutting?58:145)%2);
    const int w=sawframe[f].w,h=sawframe[f].h;
    const int x=(p->clip.x0+p->clip.x1-w)/2;
    const int y=p->clip.y1-h-(g->cowl?17:0)+(cutting?(int)(ms/21%3):0);
    const ad_box b=fit(p,(ad_box){x,y,x+w,y+h});
    const uint8_t *src=sawframe[f].px;
    const uint32_t *pal=sawframe[f].pal;
    for(int j=b.y0;j<b.y1;j++) {
        uint32_t *row=p->px+j*p->stride;
        for(int i=b.x0;i<b.x1;i++) {
            uint8_t c=src[(j-y)*w+i-x];
            if(c) row[i]=pal[c];
        }
    }
    return b;
}
static void sky_hud(ar_game *g,uint32_t ms,const ad_plane *p,ad_box *all) {
    sky_state *s=&g->sky;
    const ag_monster *b=&g->m[s->roof];
    char msg[48];
    uint32_t colour=0xffffd057;
    int x=p->clip.x0+6, y=5;
    /* the bar stays up for a while after you turn away. After that it says where the boss is */
    if (s->phase == SKY_BOSS && g->wall == b->wall) s->met_at = ms ? ms : 1;
    if (s->phase == SKY_BOSS && s->met_at && ms-s->met_at < 15000) {
        const bool hot=sky_angry(g);
        const char *hint=b->stag_at ? (s->pierced ? "FINISH HIM" : "RAM IT") :
            hot ? "ENRAGED  REFLECT" : "SHOOT BLUE ORBS";
        const int max=enemy[A_SPIDER].hp;
        if (b->hp < s->chip_hp && !s->chip_at) s->chip_at=ms;
        if (s->chip_at && ms-s->chip_at > 360) s->chip_hp=b->hp,s->chip_at=0;
        fd_blit(p,FD_WELL,x,y,198,13,0);
        block(p,x+2,y+2,194,9,0xff481225);
        block(p,x+2,y+2,194*s->chip_hp/max,9,0xffffd78b);
        block(p,x+2,y+2,194*b->hp/max,9,ms-b->hurt_at<85?0xffffeddd:hot?0xfff73717:0xffca2350);
        for(int k=1;k<10;k++) block(p,x+2+194*k/10,y+2,1,9,0xff401b30);
        ad_box a=text(p,hint,x+205,y,2,hot?0xffff7444u:0xff81dbffu);
        g->hud_box[4]=ad_join(a,fit(p,(ad_box){x,y,x+198,y+13}));
        keep(g,g->hud_box[4],all);
        return;
    }
    if (s->phase==SKY_OPEN && ms-s->phase_at>4200) return;
    if (s->phase==SKY_OPEN) snprintf(msg,sizeof msg,"DOOR UNLOCKED   RETURN HOME");
    else if (s->phase==SKY_BOSS) snprintf(msg,sizeof msg,"BOSS AT THE ROOF CUBE");
    else if (s->phase==SKY_EXIT) snprintf(msg,sizeof msg,"BLUE KEY   FIND THE DOOR");
    else if (s->phase==SKY_KEY) snprintf(msg,sizeof msg,"BLUE KEY AT ROOF CUBE");
    else if (s->rage_at) {
        snprintf(msg,sizeof msg,"BERSERK   CHAINSAW   %u",(unsigned)((SKY_RAGE_MS-(ms-s->rage_at)+999)/1000));
        colour=0xffff7047;
    } else {
        int done=0;
        for (int k=0;k<AG_WEAPONS;k++) done+=(s->credited>>k)&1;
        int missing=0;
        while(missing<s->unlocked && (s->credited&(1u<<AG_ORDER[missing]))) missing++;
        if(s->supply && g->wall==g->m[s->supply-1].wall && s->supplied)
            snprintf(msg,sizeof msg,"%d OF 9   GOT %s",done,AG_NAME[AG_ORDER[s->unlocked-1]]);
        else if(sky_ready(s))
            snprintf(msg,sizeof msg,"%d OF 9   PICKUP 08  %s",done,AG_NAME[AG_ORDER[s->unlocked]]);
        else if(missing<s->unlocked)
            snprintf(msg,sizeof msg,"%d OF 9   KILL WITH %s",done,AG_NAME[AG_ORDER[missing]]);
        else snprintf(msg,sizeof msg,"%d OF 9   RETURN TO 08",done);
    }
    g->hud_box[4]=text(p,msg,x,y,2,colour);
    keep(g,g->hud_box[4],all);
}
static void sky_draw(ar_game *g,uint32_t ms,const ar_se3 *pose,const ad_plane *p,ad_box *all) {
    sky_state *s=&g->sky;
    if (!s->on || !g->gun || !pose || g->nbox>=AG_BOXES-12) return;
    const ag_monster *door=&g->m[s->door];
    const bool exit=g->wall==door->wall && s->phase>=SKY_KEY;
    bool supply=s->supply && g->wall==g->m[s->supply-1].wall;
    if(supply && !sky_ready(s)) return;
    if (!exit && !supply && (g->wall!=g->m[s->roof].wall || s->phase==SKY_BOSS || s->phase>=SKY_EXIT)) return;
    float X[3],u,v;
    for(int k=0;k<3;k++) X[k]=exit?door->home[k]+g->up[k]*door->tall*.5f:s->hub[k];
    if(supply) supply_point(g,X);
    const bool offer=(supply || !s->supply) && sky_ready(s);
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
            int arm=AG_ORDER[s->unlocked],id=fd_weapon(arm);
            if(id>=0) area=fd_sprite(p,id,x,y,94,48);
            else {
                int k=s->unlocked-1;
                area=pixels(p,BAR_GUN[k].px,BAR_GUN[k].w,BAR_GUN[k].h,
                            x-BAR_GUN[k].w,y-BAR_GUN[k].h,2,false);
            }
        } else {
            area=fd_sprite(p,FD_BPAKA0,x,y,44,48);
            const char *msg=memcmp(g->ammo,LOAD,sizeof LOAD)?"AMMO":"FULL";
            area=ad_join(area,text(p,msg,x-text_w(msg,1)/2,y+27,1,0xffffcb65u));
        }
        keep(g,area,all);
    }
}
