#pragma once
#include "ar/ar_race.h"
#include <string.h>
/* Owned by the race clock mutex. Capture completed runs immediately. On
 * disarm the existing engine resets its live counters before the HUD reads. */
typedef struct {
    bool valid, best, fresh;
    int lap, n, id[RC_CPS+2];
    uint32_t sector[RC_CPS+1], split[RC_CPS+1], total, record, previous;
    char quad[8];
} rr_result;
typedef struct {
    rr_result last, prior;
    uint32_t seq;
    bool armed, can_undo;
} rr_store;
static inline void rr_update(rr_store *s, const rc_race *r, bool armed) {
    const rc_event *e=&r->ev;
    if (!armed) {
        s->armed=false;
        s->seq=e->seq;
        return;
    }
    if (!s->armed) {
        memset(s,0,sizeof *s);
        s->armed=true;
        s->seq=e->seq;
        return;
    }
    if (e->seq==s->seq) return;
    s->seq=e->seq;
    if (s->can_undo && e->what==RE_UNDO && e->id==RC_FINISH)
        s->last=s->prior;
    s->can_undo=false;
    if (e->what!=RE_LAP || e->track<0 || e->track>=RC_TRACKS ||
        r->now.state!=RC_WAIT || r->now.n<0 || r->now.n>RC_CPS) return;
    const rc_now *a=&r->now;
    const rc_course *c=&a->c[e->track];
    if (a->n!=c->n || c->end!=RC_FINISH || a->id[0]!=RC_START ||
        !e->split || e->split!=a->split[a->n] || !c->top[0].ms) return;
    rr_result out={.valid=true,.best=e->best,.fresh=e->fresh,.lap=a->lap,.n=a->n,
                   .total=e->split,.record=c->top[0].ms};
    if(e->known)out.previous=(uint32_t)((int64_t)e->split-e->delta);
    memcpy(out.quad,r->quad,sizeof out.quad-1);
    uint32_t previous=0;
    for(int i=0;i<=a->n;i++){
        if(c->id[i]!=a->id[i] || a->split[i]<previous)return;
        out.id[i]=a->id[i];
        out.sector[i]=a->split[i]-previous;
        previous=out.split[i]=a->split[i];
    }
    out.id[a->n+1]=RC_FINISH;
    s->prior=s->last;
    s->last=out;
    s->can_undo=true;
}
