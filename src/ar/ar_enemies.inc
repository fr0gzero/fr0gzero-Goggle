/* The room tracker gives each wall its own coordinate system. Keep movement,
 * projectiles and temporary actors in that system. No heap work per frame. */
static void player_hit(ar_game *g,int damage,uint32_t ms,const ad_plane *p) {
    if(g->down || !damage) return;
    g->hurt_at=ms?ms:1;
    g->hp-=damage;
    say(g,AGE_OUCH);
    fx_crack_add(p,ms,dice(g));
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
        m->home[k]=a->home[k]+a->move[k]+a->tall*offset*a->side[k];
    }
    go_clear(&WOUND[index]);
    g->alive++;
    say(g,AGE_BEAM);
    return true;
}
static void enemy_move(ar_game *g,ag_monster *m,const float eye[3],uint32_t ms,uint32_t dt) {
    if(!m->actor || !m->alive || m->stag_at || !dt || m->beam<1 || m->vis<1 ||
       g->down || m->actor==A_SPIDER || m->actor==A_DEMON || m->actor==A_SOUL ||   /* 9.9.2: the pinky keeps its place. It bites whoever comes close, but no longer charges out of the wall */
       (m->zap_at && ms-m->zap_at<400)) return;
    float v[3],h=0,d2=0,r2=0;
    for(int k=0;k<3;k++) {
        v[k]=eye[k]-m->home[k]-m->move[k]-.5f*m->tall*g->up[k];
        h+=v[k]*g->up[k];
        d2+=v[k]*v[k];
    }
    const bool flying=m->actor==A_CACO;
    const float d=sqrtf(d2)/g->unit;
    if(m->wind_at || m->burst) return;
    float chase=d>1.9f?1:d<.68f?-1:0;
    float step=dt*.001f*enemy[m->actor].speed*g->unit;
    float strafe=.58f*sinf(.0027f*ms+m->actor);
    for(int k=0;k<3;k++) {
        const float delta=(v[k]-(flying?0:h*g->up[k]))/fmaxf(.05f*g->unit,d*g->unit);
        m->move[k]+=step*(chase*delta+strafe*m->side[k]);
        r2+=m->move[k]*m->move[k];
    }
    const float radius=.72f*g->unit;
    if(r2>radius*radius) {
        const float scale=radius/sqrtf(r2);
        for(int k=0;k<3;k++) m->move[k]*=scale;
    }
}
static ag_ball *enemy_bolt(ar_game *g,ag_monster *m,const float s[3],const float c[3],
                           float d,uint32_t ms,float speed,float spread,int colour) {
    for(int j=0;j<AG_BALLS;j++) {
        ag_ball *q=&g->ball[j];
        if(q->on) continue;
        *q=(ag_ball){.on=true,.at=ms,.from=m->mu/g->unit,.colour=colour,
                     .damage=enemy[m->actor].damage};
        for(int z=0;z<3;z++) {
            q->p[z]=s[z];
            q->v[z]=speed*((c[z]-s[z])/fmaxf(d,.05f)+spread*m->side[z]*g->unit);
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
    m->fire_at=ms+(m->burst?(hot?85:a->gap):hot?550:a->rest+dice(g)%320);
    if(m->melee) {
        if(d<1.28f) player_hit(g,a->damage+3,ms,p);
        say_by(g,AGE_RIP,id);
        return;
    }
    if(id==A_SPIDER && first && (!g->sky.last_reflect || ms-g->sky.last_reflect>=(hot?1250u:3100u))) {
        ag_ball *q=enemy_bolt(g,m,s,c,d,ms,fminf(2.4f,fmaxf(1.1f,d*.8f)),0,1);
        if(q) {
            q->big=q->reflect=true;
            q->damage=20;
            g->sky.last_reflect=ms;
        }
        m->burst=0;
        m->fire_at=ms+(hot?520:1100);
        say_by(g,AGE_FIRE,id);
        return;
    }
    if(id==A_SPIDER && dm_on && dm_boss!=A_SPIDER) {   /* a Baron throws green fire, a Cyberdemon rockets */
        ag_ball *q=enemy_bolt(g,m,s,c,d,ms,2.7f,(chance(g)-.5f)*.22f,dm_boss==A_CYBER?0:2);
        if(q) q->damage=9,q->missile=dm_boss==A_CYBER;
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
        player_hit(g,damage,ms,p);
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
        player_hit(g,a->damage,ms,p);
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
