/* The room tracker gives each wall its own coordinate system. Keep movement,
 * projectiles and temporary actors in that system. No heap work per frame. */
static float behind(const ag_monster *m);
static void player_hit(ar_game *g,int damage,uint32_t ms) {
    if(g->down || !damage) return;
    g->hurt_at=ms?ms:1;
    g->hp-=damage;
    say(g,AGE_OUCH);
    if(g->hp<=0) {
        g->hp=0;
        g->down=true;
        g->over_at=g->hurt_at;
        g->want=false;
        say(g,AGE_OVER);
    }
}
static bool summon(ar_game *g,int parent,int actor,ag_kind kind,float offset,uint32_t ms) {
    const ag_monster *a=&g->m[parent];
    int index=-1,live=0;
    for(int i=g->sky.base_n;i<g->n;i++) {
        ag_monster *m=&g->m[i];
        if(m->alive && m->wall==a->wall) live++;
        if(!m->alive && !m->drop_at && ms-m->dead_at>=AG_BURN_MS) index=i;
    }
    if(live>=5 || !g->sky.base_n) return false;
    if(index<0) {
        if(g->n==AG_MAX) return false;
        index=g->n++;
    }
    ag_monster *m=&g->m[index];
    *m=(ag_monster){.actor=actor,.kind=kind,.wall=a->wall,.summoned=true,
                    .alive=true,.born=ms,.shown_at=ms,.sight=6,.vis=1,
                    .fire_at=ms+920,.mu=a->mu*.72f};
    m->hp=full_hp(m);
    m->tall=a->tall*.79f;
    for(int k=0;k<3;k++) {
        m->side[k]=a->side[k];
        m->home[k]=a->home[k]+a->tall*offset*a->side[k];
    }
    go_clear(&WOUND[index]);
    g->alive++;
    say(g,AGE_BEAM);
    return true;
}
static ag_ball *enemy_bolt(ar_game *g,ag_monster *m,const float s[3],const float c[3],
                           float d,uint32_t ms,float speed,float spread,int colour) {
    for(int j=0;j<AG_BALLS;j++) {
        ag_ball *q=&g->ball[j];
        if(q->on) continue;
        *q=(ag_ball){.on=true,.at=ms,.from=m->mu/g->unit,.colour=colour,
                     .damage=enemy[m->actor].damage};
        /* where you will be when it gets there, or most of the way to that: fly on straight and it meets you, change your mind and it misses */
        const float t=speed>8?0:fminf(1.2f,d/speed)*.7f;
        float to[3],l=0;
        for(int z=0;z<3;z++) to[z]=c[z]+fmaxf(-1.1f*g->unit,fminf(1.1f*g->unit,g->eye_v[z]*t))-s[z], l+=to[z]*to[z];
        l=sqrtf(l)/g->unit;
        for(int z=0;z<3;z++) {
            q->p[z]=s[z];
            q->v[z]=speed*(to[z]/fmaxf(l,.05f)+spread*m->side[z]*g->unit);
        }
        return q;
    }
    return NULL;
}
static void enemy_attack(ar_game *g,int i,const float s[3],const float c[3],float d,
                         uint32_t ms,const ad_plane *p) {
    ag_monster *m=&g->m[i];
    const int id=m->actor;
    const ag_profile *a=&enemy[id];
    const bool hot=id==A_SPIDER && sky_angry(g);
    if(behind(m)>1.0f) {   /* you are at his side or behind him: he can't, he has to turn round first */
        m->burst=m->wind_at=0;
        m->fire_at=ms+350;
        return;
    }
    if(d>7) {
        m->burst=m->wind_at=0;
        m->fire_at=ms+300;
        return;
    }
    if(!m->burst && !m->wind_at) {
        m->melee=d<1.12f && (id==A_DEMON || id==A_SOUL || id==A_REVENANT ||
                 id==A_IMP || id==A_KNIGHT || id==A_BARON || id==A_CACO);
        if(!m->melee && (id==A_DEMON || id==A_SOUL)) {
            m->fire_at=ms+130;
            return;
        }
        m->wind_at=ms?ms:1;
        if(id==A_VILE) say_by(g,AGE_CHARGE,id);
        return;
    }
    if(!m->burst && ms-m->wind_at<a->wind) return;
    m->wind_at=0;
    const bool first=!m->burst;
    if(first) m->burst=a->count;
    m->burst--;
    m->fire_at=ms+(m->burst?(hot?a->gap*3/4:a->gap):hot?a->rest*3/5:a->rest+dice(g)%320);
    if(m->melee) {
        if(d<1.28f) player_hit(g,a->damage+3,ms);
        say_by(g,AGE_RIP,id);
        return;
    }
    if(id==A_SPIDER && dm_on && dm_boss!=A_SPIDER) {   /* a Baron throws green fire, a Cyberdemon rockets */
        const bool cy=dm_boss==A_CYBER;
        ag_ball *q=enemy_bolt(g,m,s,c,d,ms,cy?(hot?4.4f:3.8f):2.7f,((int)m->burst-1)*(cy?.05f:.14f),cy?0:2);
        if(q) q->damage=cy?16:11,q->missile=cy,q->big=true;
        say_by(g,AGE_FIRE,dm_boss);
        return;
    }
    switch(id) {
    case A_SHOT: case A_ZOMBIE: case A_HEAVY: case A_SS: case A_SPIDER: {
        /* Hitscan pellets. The small tracers are visual only. */
        int n=id==A_SHOT?3:1,damage=0;
        for(int k=0;k<n;k++) {
            float spread=(chance(g)-.5f)*(id==A_SHOT?.38f:.29f);
            if(fabsf(spread)*d<.23f) damage+=a->damage;
            ag_ball *q=enemy_bolt(g,m,s,c,d,ms,10,spread,0);
            if(q) q->shot=true,q->damage=0;
        }
        player_hit(g,damage,ms);
        say_by(g,id==A_SHOT?AGE_SHOT:AGE_GAT,id);
        return;
    }
    case A_VILE:
        if(g->sky.corpse) {
            if(summon(g,i,g->sky.corpse,g->sky.corpse_kind,.56f,ms)) {
                g->sky.corpse=0;
                say_by(g,AGE_RAISE,id);
                break;
            }
        }
        player_hit(g,a->damage,ms);
        say_by(g,AGE_BURN,id);
        break;
    case A_MANCUBUS:
        for(int k=-1;k<=1;k+=2)
            enemy_bolt(g,m,s,c,d,ms,2.55f,.12f*k+((int)m->burst-1)*.12f,0);
        break;
    default: {
        int colour=id==A_KNIGHT || id==A_BARON?2:id==A_ARACH || id==A_CACO?1:0;
        float speed=id==A_ARACH?3.8f:id==A_CYBER?3.5f:id==A_REVENANT?2.7f:id==A_IMP?1.65f:2.15f;
        ag_ball *q=enemy_bolt(g,m,s,c,d,ms,speed,0,colour);
        if(q) {
            q->homing=id==A_REVENANT;
            q->missile=id==A_CYBER || id==A_REVENANT;
            q->big=id==A_CYBER || id==A_BARON;
        }
        break;
    }
    }
    say_by(g,AGE_FIRE,id);
}
