#include "ar_game.h"

#include <math.h>
#include <string.h>

#include "monsters.inc"
#include "art2.inc"
#include "art3.inc"

/* art: 0-3 walk, 4 hurt, then die_n pictures of dying, mess_n of dying messily, bite_n of lunging */
static const struct { const ad_sprite *art; float tall; int hp; uint32_t pts; int die_n, die_ms, mess_n, bite_n; uint32_t lie_ms; } KIND[AG_KINDS] = {
    {AR_BOGBOT, .75f, 2, 100, 4, 90, 0, 0, 0}, {AR_GULPER, .95f, 4, 250, 4, 90, 0, 0, 0}, {AR_WICKLING, .30f, 1, 150, 4, 90, 0, 0, 0},
    {AR_CENTIPEDE, .36f, 3, 200, 5, 110, 8, 3, 1700}};   /* lie_ms: the body stays this long, from the shot */
enum { FIRE_MS = 140, HURT_MS = 110, BITE_EVERY = 3200, BITE_MS = 170, RAISE_MS = 300, LOWER_MS = 380, REEL_MS = 190 };   /* REEL_MS: it flinches this long before it falls, so the hits can be seen */
#define MESSY_M 1.4f

static uint32_t gone_ms(const ag_monster *m) {
    const uint32_t a = (uint32_t)((m->messy ? KIND[m->kind].mess_n : KIND[m->kind].die_n) * KIND[m->kind].die_ms);
    return a > KIND[m->kind].lie_ms ? a : KIND[m->kind].lie_ms;
}
static int picture(const ag_monster *m, uint32_t ms) {
    const int dn = KIND[m->kind].die_n, mn = KIND[m->kind].mess_n, bn = KIND[m->kind].bite_n;
    if (!m->alive) {
        const uint32_t s = ms - m->dead_at, reel = KIND[m->kind].mess_n ? REEL_MS : 0;
        if (s < reel) return 4;
        const int f = (int)(s - reel) / KIND[m->kind].die_ms, n = m->messy ? mn : dn;
        return 5 + (m->messy ? dn : 0) + (f < n ? f : n - 1);
    }
    if (m->hurt_at && ms - m->hurt_at < HURT_MS) return 4;
    if (bn) {
        const uint32_t b = ms % BITE_EVERY;
        if (b < (uint32_t)(bn * BITE_MS)) return 5 + dn + mn + (int)b / BITE_MS;
    }
    return (int)(ms / 130) & 3;
}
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
/* The shotgun. Times are ours: kick, settle, tip it in, rack it back, slam it home, back on aim. x, y in gun pixels, 3 to a screen pixel. */
typedef struct { uint16_t until; int8_t pic, flash, x, y; } beat;
static const beat BEAT[] = {{45, 0, 5, 0, 5}, {90, 0, 4, 0, 13}, {140, 0, -1, 0, 9}, {200, 0, -1, 0, 4}, {250, 0, -1, 2, 14}, {300, 1, -1, 10, 62}, {350, 1, -1, 4, 40}, {430, 2, -1, 0, 44}, {470, 3, -1, 2, 38}, {600, 3, -1, 2, 33}, {640, 2, -1, -2, 48}, {740, 2, -1, 0, 43}, {800, 1, -1, 4, 40}, {850, 1, -1, 10, 64}, {900, 0, -1, 2, 16}, {940, 0, -1, 0, 5}};
/* the gun's metal is full of mid greys, and the screen takes 0x7f7f7f for "show the video here": move those to the nearest safe grey */
static const uint32_t *solid_pal(void) {
    static uint32_t o[256];
    if (!o[1])
        for (int i = 255; i > 0; i--) {   /* 1 last: it says the table is done */
            const uint32_t c = AR_SPAL[i], r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
            if (r - 0x74u < 0x17u && g - 0x74u < 0x17u && b - 0x74u < 0x17u) {
                const uint32_t lo = r < g ? (r < b ? r : b) : (g < b ? g : b), hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
                o[i] = r + g + b < 3 * 0x7f ? c - (hi - 0x73u) * 0x010101u : c + (0x8bu - lo) * 0x010101u;
            } else
                o[i] = c;
        }
    return o;
}
static ad_box stain(const ad_plane *p, const ar_piece *a, float x, float y, float z) {   /* like piece, any size, x y = where the art's 0 0 goes */
    const ad_box c = p->clip;
    const uint32_t *pal = solid_pal();
    ad_box b = {(int)x, (int)y, (int)x + (int)ceilf((float)a->w * z), (int)y + (int)ceilf((float)a->h * z)};
    if (b.x0 < c.x0) b.x0 = c.x0;
    if (b.y0 < c.y0) b.y0 = c.y0;
    if (b.x1 > c.x1) b.x1 = c.x1;
    if (b.y1 > c.y1) b.y1 = c.y1;
    if (b.x1 <= b.x0 || b.y1 <= b.y0) return (ad_box){0, 0, 0, 0};
    const int st = (int)(65536 / z);
    for (int v = b.y0; v < b.y1; v++) {
        const int j = (v - (int)y) * st >> 16;
        if (j >= a->h) break;
        for (int u = b.x0; u < b.x1; u++) {
            const int i = (u - (int)x) * st >> 16;
            if (i < a->w && a->px[j * a->w + i]) p->px[v * p->stride + u] = pal[a->px[j * a->w + i]];
        }
    }
    return b;
}
static ad_box piece(const ad_plane *p, const ar_piece *a, int x, int y, int z) {   /* z screen pixels to one of the art's */
    const uint32_t *pal = solid_pal();
    const ad_box c = p->clip;
    ad_box b = {x, y, x + a->w * z, y + a->h * z};
    for (int j = 0; j < a->h; j++) {
        const uint8_t *s = a->px + j * a->w;
        const int y0 = y + j * z < c.y0 ? c.y0 : y + j * z, y1 = y + (j + 1) * z > c.y1 ? c.y1 : y + (j + 1) * z;
        if (y0 >= y1) continue;
        for (int i = 0; i < a->w; i++) {
            if (!s[i]) continue;
            const int x0 = x + i * z < c.x0 ? c.x0 : x + i * z, x1 = x + (i + 1) * z > c.x1 ? c.x1 : x + (i + 1) * z;
            for (int v = y0; v < y1; v++)
                for (int u = x0; u < x1; u++) p->px[v * p->stride + u] = pal[s[i]];
        }
    }
    if (b.x0 < c.x0) b.x0 = c.x0;
    if (b.y0 < c.y0) b.y0 = c.y0;
    if (b.x1 > c.x1) b.x1 = c.x1;
    if (b.y1 > c.y1) b.y1 = c.y1;
    return b.x1 > b.x0 && b.y1 > b.y0 ? b : (ad_box){0, 0, 0, 0};
}
static void keep(ar_game *g, ad_box b, ad_box *all) {
    if (b.x1 > b.x0) g->box[g->nbox++] = b, *all = ad_join(*all, b);
}
static ad_box draw_gun(ar_game *g, uint32_t ms, const ad_plane *p) {
    enum { Z = 3 };
    const int mx = (p->clip.x0 + p->clip.x1) / 2, by = p->clip.y1;
    const uint32_t s = g->last_shot ? ms - g->last_shot : 100000;
    beat b = {0, 0, -1, 0, 0};
    for (unsigned i = 0; i < sizeof BEAT / sizeof *BEAT; i++)
        if (s < BEAT[i].until) { b = BEAT[i]; break; }
    /* coming up it swings a touch past its place and settles; going down it just drops away */
    const float l = g->lift, k = 1 - l, up = l >= 1 ? 0 : k * k * (1 - 1.2f * l) * 74;
    const int sway = l < 1 ? 0 : (int)lrintf(sinf((float)ms * .0021f) * 2), x = mx + b.x * Z + sway, y = by + (b.y + (int)lrintf(up)) * Z;
    ad_box all = {0, 0, 0, 0};
    if (b.flash >= 0) keep(g, piece(p, &AR_SHOTGUN[b.flash], x + AR_SHOTGUN[b.flash].x * Z, y + AR_SHOTGUN[b.flash].y * Z, Z), &all);
    keep(g, piece(p, &AR_SHOTGUN[b.pic], x + AR_SHOTGUN[b.pic].x * Z, y + AR_SHOTGUN[b.pic].y * Z, Z), &all);
    if (s >= 90 && s < 440) {   /* smoke off the muzzle */
        const int f = (int)(s - 90) / 70;
        keep(g, piece(p, &AR_SHOTGUN[10 + f], mx - 13 * Z + f * 3, by - 74 * Z - (int)(s - 90) / 7, Z), &all);
    }
    if (s >= 440 && s < 900) {  /* the spent shell, thrown out to the right */
        const float t = (float)(s - 440) * .001f;
        keep(g, piece(p, &AR_SHOTGUN[6 + (s / 55) % 4], mx + 30 + (int)(620 * t), by - 190 - (int)(560 * t - 1750 * t * t), Z), &all);
    }
    return all;
}
/* Ten pellets, scattered afresh every shot. The ones that land on the body are kept, so their marks ride along with it; misses leave nothing. */
static int blast(ar_game *g, ag_monster *m, const ad_sprite *s, const ad_spot *a, const ad_flat *f, float x, float y, uint32_t ms) {
    const float ux = a->hx - a->fx, uy = a->hy - a->fy, q = 1 / (ux * ux + uy * uy);
    uint32_t r = g->shots * 2654435761u ^ ms;
    int n = 0;
    for (int i = 0; i < 10; i++) {
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        const float t = (float)i * 2.4f + (float)(r & 255) * .003f, d = i ? 12 + 46 * sqrtf((float)i / 9) * (.75f + (float)(r >> 8 & 255) * .001f) : 0;
        const float px = x + cosf(t) * d, py = y + sinf(t) * d * .8f;
        if (f->ok) {
            if (!ad_hit_flat(s, f, px, py)) continue;
            ad_flat_map(f->to, px, py, &m->hit[n][0], &m->hit[n][1]), n++;
            continue;
        }
        if (!ad_hit(s, a, px, py)) continue;
        const float dx = px - a->fx, dy = py - a->fy;
        m->hit[n][0] = (dx * ux + dy * uy) * q, m->hit[n][1] = (dy * ux - dx * uy) * q, n++;
    }
    if (n) m->nhit = n, m->hit_at = ms;
    return n;
}
static ad_box draw_hits(const ad_plane *p, const ag_monster *m, const ad_spot *a, const ad_flat *q, uint32_t ms, ad_box b) {
    const uint32_t s = ms - m->hit_at;
    if (!m->nhit || s >= 520) return b;
    const float ux = a->hx - a->fx, uy = a->hy - a->fy;
    float z = a->size * .0247f;
    z = z < 1.3f ? 1.3f : z > 8 ? 8 : z;
    for (int i = 0; i < m->nhit; i++) {
        const uint32_t late = (uint32_t)i * 9;   /* not all in the same instant */
        if (s < late) continue;
        const int f = (int)(s - late) / 125;
        const ar_piece *c = &AR_SHOTGUN[15 + (f > 3 ? 3 : f)];
        const float u = m->hit[i][0], v = m->hit[i][1];
        float x = a->fx + ux * u - uy * v, y = a->fy + uy * u + ux * v;
        if (q->ok) ad_flat_map(q->from, u, v, &x, &y);
        b = ad_join(b, stain(p, c, x + (float)c->x * z, y + ((float)c->y + (float)(s / 60) * .5f) * z, z));
    }
    return b;
}
/* Flying: nothing in the way. A monster shows: the gun comes up. Gone for a while: it goes down again, once it has finished pumping. */
static ad_box gun_last(ar_game *g, uint32_t ms, const ad_plane *p, ad_box used, bool seen) {
    g->gun_box = (ad_box){0, 0, 0, 0};
    const uint32_t dt = g->last_ms && ms - g->last_ms < 100 ? ms - g->last_ms : 0;
    g->last_ms = ms;
    if (!g->gun) return g->lift = 0, used;
    if (seen) {
        if (!g->seen_from || ms - g->seen_at > 400) g->seen_from = ms ? ms : 1;
        g->seen_at = ms ? ms : 1;
    }
    const bool busy = g->last_shot && ms - g->last_shot < AG_GUN_MS;
    const bool up = g->seen_at && ms - g->seen_at < AG_GUN_HOLD && (g->lift > 0 || g->seen_at - g->seen_from >= 80);
    if (up && g->lift <= 0) say(g, AGE_RAISE);
    if (up) g->lift += (float)dt / RAISE_MS;
    else if (!busy) g->lift -= (float)dt / LOWER_MS;
    g->lift = g->lift < 0 ? 0 : g->lift > 1 ? 1 : g->lift;
    if (g->lift <= 0) return used;
    g->gun_box = draw_gun(g, ms, p);
    return ad_join(used, g->gun_box);
}
enum { LAYERS = 4 };
/* one slice of a monster lying against the wall: 0 on it, LAYERS - 1 the front */
static ad_flat layer(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, int i) {
    const float *r = m->side, *u = g->up, t = m->tall * .024f * (float)i;
    const float P[3] = {X[0] + (r[1] * u[2] - r[2] * u[1]) * t, X[1] + (r[2] * u[0] - r[0] * u[2]) * t, X[2] + (r[0] * u[1] - r[1] * u[0]) * t};
    return ad_place_flat(&g->lens, g->ox, g->oy, pose, P, r, u, m->tall);
}
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float ax, float ay, const ad_plane *p) {
    ad_box used = {0, 0, 0, 0};
    bool pull;
    if (g->gun) {   /* a pull is remembered for a moment, so a quick tap near the end of a reload still counts */
        if (trigger && !g->held) g->want = true, g->want_at = ms;
        if (g->want && ms - g->want_at > 300) g->want = false;
        pull = trigger || g->want;
    } else
        pull = trigger && (!g->held || ms - g->last_shot >= FIRE_MS * 2);   /* tap for speed, hold to keep firing */
    g->held = trigger, g->nev = 0, g->nbox = 0;
    const bool fire = pull && (g->gun ? g->lift >= 1 : pose != NULL) && (!g->last_shot || ms - g->last_shot >= (uint32_t)(g->gun ? AG_GUN_MS : FIRE_MS));
    if (fire) g->last_shot = ms ? ms : 1, g->shots++, g->want = false, say(g, AGE_SHOT);
    for (int i = 0; i < g->n && g->respawn_ms; i++) {
        ag_monster *m = &g->m[i];
        if (!m->alive && ms - m->dead_at >= g->respawn_ms) m->alive = true, m->hp = KIND[m->kind].hp, m->hurt_at = 0, g->alive++;
    }
    if (!pose) return gun_last(g, ms, p, used, false);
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
    ad_flat fl[AG_MAX];
    int ord[AG_MAX], n = 0;
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (!m->alive && ms - m->dead_at >= gone_ms(m)) continue;
        if (mask >> i & 1) m->sight += m->sight < 6;
        else m->sight -= m->sight > 0;
        if (m->sight < 3) continue;
        const float ph = (float)(m->alive ? ms : m->dead_at) * .0011f + (float)i * 1.7f, s = sinf(ph) * m->wander;
        const float X[3] = {m->home[0] + m->side[0] * s, m->home[1] + m->side[1] * s, m->home[2] + m->side[2] * s};
        at[i] = ad_place(&g->lens, g->ox, g->oy, pose, X, g->up, m->tall);
        if (!at[i].ok) continue;
        fl[i].ok = false;
        if (g->flat) {
            fl[i] = layer(g, pose, X, m, LAYERS - 1);
            if (!fl[i].ok) continue;
        }
        int j = n++;
        for (; j && at[ord[j - 1]].dist < at[i].dist; j--) ord[j] = ord[j - 1];   /* far ones first */
        ord[j] = i;
    }
    if (fire) {
        for (int k = n - 1; k >= 0; k--) {   /* nearest first */
            ag_monster *m = &g->m[ord[k]];
            const ad_sprite *art = &KIND[m->kind].art[picture(m, ms)];
            const int hits = !m->alive ? 0 : g->gun ? blast(g, m, &KIND[m->kind].art[4], &at[ord[k]], &fl[ord[k]], ax, ay, ms)   /* against the flinch it goes into, so every mark sits on the body */
                                          : fl[ord[k]].ok ? ad_hit_flat(art, &fl[ord[k]], ax, ay) : ad_hit(art, &at[ord[k]], ax, ay);
            if (!hits) continue;
            m->hurt_at = ms ? ms : 1, m->hp -= hits;
            if (m->hp > 0) {
                g->score += 10;
                say(g, AGE_HIT);
            } else {
                m->messy = KIND[m->kind].mess_n && at[ord[k]].dist < MESSY_M * g->unit;
                m->alive = false, m->dead_at = ms, g->alive--, g->kills++, g->score += KIND[m->kind].pts;
                say(g, m->messy ? AGE_BURST : AGE_KILL);
                if (!g->alive) say(g, AGE_CLEAR);
            }
            break;
        }
    }
    for (int k = 0; k < n; k++) {
        const ag_monster *m = &g->m[ord[k]];
        const float d = at[ord[k]].dist / g->unit;
        const int light = d < 2 ? 256 : d > 9 ? 120 : (int)(256 - (d - 2) * 19.4f);
        const ad_sprite *art = &KIND[m->kind].art[picture(m, ms)];
        ad_box b = {0, 0, 0, 0};
        if (fl[ord[k]].ok) {   /* the same shape a few times, dark at the back: from the side you see how thick it is */
            const float s = sinf((float)(m->alive ? ms : m->dead_at) * .0011f + (float)ord[k] * 1.7f) * m->wander;
            const float X[3] = {m->home[0] + m->side[0] * s, m->home[1] + m->side[1] * s, m->home[2] + m->side[2] * s};
            for (int i = 0; i < LAYERS - 1; i++) {
                const ad_flat f = layer(g, pose, X, m, i);
                b = ad_join(b, ad_draw_flat(p, art, &f, light * (22 + 14 * i) / 100));
            }
            b = ad_join(b, ad_draw_flat(p, art, &fl[ord[k]], light));
        } else
            b = ad_draw(p, art, &at[ord[k]], light);
        b = draw_hits(p, m, &at[ord[k]], &fl[ord[k]], ms, b);
        if (b.x1 > b.x0 && b.y1 > b.y0) g->box[g->nbox++] = b;
        used = ad_join(used, b);
    }
    return gun_last(g, ms, p, used, g->nbox > 0);
}
