#include "ar_game.h"

#include <math.h>
#include <string.h>

#include "monsters.inc"

static const struct { const ad_sprite *art; float tall; int hp; uint32_t pts; } KIND[AG_KINDS] = {
    {AR_BOGBOT, .75f, 2, 100}, {AR_GULPER, .95f, 4, 250}};
enum { FIRE_MS = 140, HURT_MS = 110, BOOM_MS = 360 };

static void say(ar_game *g, ag_event e) {
    if (g->nev < AG_EVENTS) g->ev[g->nev++] = e;
}
void ag_init(ar_game *g, const ar_lens *l, float ox, float oy, const float up[3], float unit) {
    memset(g, 0, sizeof *g);
    g->lens = *l, g->ox = ox, g->oy = oy, g->unit = unit;
    memcpy(g->up, up, sizeof g->up);
}
bool ag_add(ar_game *g, ag_kind k, const float feet[3], const float side[3], float wander_m) {
    if (g->n >= AG_MAX || k >= AG_KINDS) return false;
    ag_monster *m = &g->m[g->n++];
    memset(m, 0, sizeof *m);
    m->kind = k, m->hp = KIND[k].hp, m->alive = true, m->tall = KIND[k].tall * g->unit, m->wander = wander_m * g->unit;
    memcpy(m->home, feet, sizeof m->home), memcpy(m->side, side, sizeof m->side);
    g->alive++;
    return true;
}
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float ax, float ay, const ad_plane *p) {
    ad_box used = {0, 0, 0, 0};
    const bool pull = trigger && (!g->held || ms - g->last_shot >= FIRE_MS * 2);   /* tap for speed, hold to keep firing */
    g->held = trigger, g->nev = 0, g->nbox = 0;
    if (!pose) return used;
    /* walls: everything about them was worked out beforehand; in the air it is one look at the nearest look-out point */
    uint32_t mask = ~0u;
    if (g->nsee) {
        const float *R = pose->R, *t = pose->t, c[3] = {-(R[0] * t[0] + R[3] * t[1] + R[6] * t[2]), -(R[1] * t[0] + R[4] * t[1] + R[7] * t[2]), -(R[2] * t[0] + R[5] * t[1] + R[8] * t[2])};
        float best = 1e30f;
        for (int i = 0; i < g->nsee; i++) {
            const float x = g->see[i][0] - c[0], y = g->see[i][1] - c[1], z = g->see[i][2] - c[2], d = x * x + y * y + z * z;
            if (d < best) best = d, mask = g->see_mask[i];
        }
    }
    ad_spot at[AG_MAX];
    int ord[AG_MAX], n = 0;
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (!m->alive && ms - m->dead_at >= BOOM_MS) continue;
        if (mask >> i & 1) m->sight += m->sight < 6;
        else m->sight -= m->sight > 0;
        if (m->sight < 3) continue;
        const float ph = (float)(m->alive ? ms : m->dead_at) * .0011f + (float)i * 1.7f, s = sinf(ph) * m->wander;
        const float X[3] = {m->home[0] + m->side[0] * s, m->home[1] + m->side[1] * s, m->home[2] + m->side[2] * s};
        at[i] = ad_place(&g->lens, g->ox, g->oy, pose, X, g->up, m->tall);
        if (!at[i].ok) continue;
        int j = n++;
        for (; j && at[ord[j - 1]].dist < at[i].dist; j--) ord[j] = ord[j - 1];   /* far ones first */
        ord[j] = i;
    }
    const bool fire = pull && (!g->last_shot || ms - g->last_shot >= FIRE_MS);
    if (fire) {
        g->last_shot = ms ? ms : 1, g->shots++;
        say(g, AGE_SHOT);
        for (int k = n - 1; k >= 0; k--) {   /* nearest first */
            ag_monster *m = &g->m[ord[k]];
            if (!m->alive || !ad_hit(&KIND[m->kind].art[(ms / 130) & 3], &at[ord[k]], ax, ay)) continue;
            m->hurt_at = ms ? ms : 1;
            if (--m->hp > 0) {
                g->score += 10;
                say(g, AGE_HIT);
            } else {
                m->alive = false, m->dead_at = ms, g->alive--, g->kills++, g->score += KIND[m->kind].pts;
                say(g, AGE_KILL);
                if (!g->alive) say(g, AGE_CLEAR);
            }
            break;
        }
    }
    for (int k = 0; k < n; k++) {
        const ag_monster *m = &g->m[ord[k]];
        const int f = !m->alive ? 5 + (int)((ms - m->dead_at) * 4 / BOOM_MS) : m->hurt_at && ms - m->hurt_at < HURT_MS ? 4 : (int)(ms / 130) & 3;
        const float d = at[ord[k]].dist / g->unit;
        const int light = d < 2 ? 256 : d > 9 ? 120 : (int)(256 - (d - 2) * 19.4f);
        const ad_box b = ad_draw(p, &KIND[m->kind].art[f > 8 ? 8 : f], &at[ord[k]], light);
        if (b.x1 > b.x0 && b.y1 > b.y0) g->box[g->nbox++] = b;
        used = ad_join(used, b);
    }
    return used;
}
