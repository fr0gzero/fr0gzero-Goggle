#include "ar_game.h"
#include "ar_fx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "art3.inc"
#include "art4.inc"
#include "art5.inc"

/* art: 0-3 walk, 4 hurt, then die_n pictures of dying, mess_n of dying messily, bite_n of lunging */
static const struct { const ad_sprite *art; float tall; int hp; uint32_t pts; int die_n, die_ms, mess_n, bite_n; uint32_t lie_ms; float reel, bob; ag_weapon drops; } KIND[AG_KINDS] = {
    {AR_CENTIPEDE, .36f, 3, 200, 5, 110, 8, 3, 1700, 1, 0, AG_SHOTGUN},
    /* floaters: the art hangs in a bigger square, so `tall` is more than the body */
    {AR_EYE, .85f, 8, 300, 6, 110, 0, 3, 1000, 1, 0, AG_SHOTGUN}, {AR_MAW, .85f, 8, 400, 6, 100, 0, 3, 0, 1, 0, AG_MINIGUN}};   /* lie_ms: the body stays this long, from the shot. reel: it flinches before it falls. bob: metres it floats up and down */
enum { FIRE_MS = 140, HURT_MS = 110, BITE_EVERY = 3200, BITE_MS = 170, RAISE_MS = 300, LOWER_MS = 380, REEL_MS = 190, WIND_MS = 380 };   /* REEL_MS: it flinches this long before it falls, so the hits can be seen */
#define MESSY_M 1.4f

/* a dead one falls, lies there a moment, and burns away to nothing */
static uint32_t lie_ms(const ag_monster *m) {   /* until the burning starts */
    const uint32_t a = (uint32_t)((m->messy ? KIND[m->kind].mess_n : KIND[m->kind].die_n) * KIND[m->kind].die_ms) + (KIND[m->kind].reel > 0 ? REEL_MS : 0);
    return a > KIND[m->kind].lie_ms ? a : KIND[m->kind].lie_ms;
}
static uint32_t burn_ms(const ag_monster *m) { return m->kind == AG_MAW ? 620 : 950; }   /* the maw has blown itself to bits already */
static uint32_t gone_ms(const ag_monster *m) { return lie_ms(m) + burn_ms(m); }
static int picture(const ag_monster *m, uint32_t ms) {
    const int dn = KIND[m->kind].die_n, mn = KIND[m->kind].mess_n, bn = KIND[m->kind].bite_n;
    if (!m->alive) {
        const uint32_t s = ms - m->dead_at, reel = KIND[m->kind].reel > 0 ? REEL_MS : 0;
        if (s < reel) return 4;
        const int f = (int)(s - reel) / KIND[m->kind].die_ms, n = m->messy ? mn : dn;
        return 5 + (m->messy ? dn : 0) + (f < n ? f : n - 1);
    }
    if (m->hurt_at && ms - m->hurt_at < HURT_MS) return 4;
    if (m->wind_at && bn && ms - m->wind_at < WIND_MS + 200) {   /* rearing up: the warning */
        const uint32_t w = ms - m->wind_at;
        return 5 + dn + mn + (w < 130 ? 0 : w < WIND_MS + 90 ? 1 : 2);
    }
    if (m->wander <= 0) return 0;   /* it stands still: one picture, held. Changing pictures shift its outline a little, which looks like bad tracking */
    if (bn) {
        const uint32_t b = ms % BITE_EVERY;
        if (b < (uint32_t)(bn * BITE_MS)) return 5 + dn + mn + (int)b / BITE_MS;
    }
    return (int)(ms / 130) & 3;
}
/* where it is at this moment: walking to and fro, or floating */
float ag_middle(ag_kind k) { return KIND[k].tall * .5f; }
static void where(const ar_game *g, int i, uint32_t ms, float X[3]) {
    const ag_monster *m = &g->m[i];
    const float t = (float)(m->alive ? ms : m->dead_at), s = sinf(t * .0011f + (float)i * 1.7f) * m->wander, b = sinf(t * .0023f + (float)i * 2.1f) * KIND[m->kind].bob * g->unit;
    for (int k = 0; k < 3; k++) X[k] = m->home[k] + m->side[k] * s + g->up[k] * b;
}
static void say(ar_game *g, ag_event e) {
    if (g->nev < AG_EVENTS) g->ev[g->nev++] = e;
}
bool ag_art_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char id[4];
    uint32_t h[2], sum = 0;
    const bool ok = fread(id, 1, 4, f) == 4 && !memcmp(id, "FRA1", 4) && fread(h, 4, 2, f) == 2 && h[0] == sizeof AR_ART && fread(AR_ART, 1, sizeof AR_ART, f) == sizeof AR_ART;
    fclose(f);
    for (size_t i = 0; ok && i < sizeof AR_ART; i++) sum += AR_ART[i];
    if (ok && sum == h[1]) return true;
    memset(AR_ART, 0, sizeof AR_ART);
    return false;
}
static uint32_t dice(ar_game *g) {
    g->rng ^= g->rng << 13, g->rng ^= g->rng >> 17, g->rng ^= g->rng << 5;
    return g->rng >> 8;
}
/* a shotgun and nothing else. One of the first few kills, the second to the fourth, leaves a chaingun */
static void new_run(ar_game *g) {
    g->ammo[AG_SHOTGUN] = AG_SHELLS, g->ammo[AG_MINIGUN] = 0, g->has_gat = g->gat_out = g->down = false;
    g->weapon = g->next = AG_SHOTGUN, g->hp = 100, g->over_at = 0, g->score = g->kills = 0, g->gat_kill = 2 + dice(g) % 3;
    for (int i = 0; i < AG_BALLS; i++) g->ball[i].on = false;
    for (int i = 0; i < g->n; i++) g->m[i].fire_at = g->m[i].wind_at = 0, g->m[i].drop_at = g->m[i].drops == AG_DROP_GAT ? 0 : g->m[i].drop_at;
}
void ag_init(ar_game *g, const ar_lens *l, float ox, float oy, const float up[3], float unit) {
    memset(g, 0, sizeof *g);
    g->lens = *l, g->ox = ox, g->oy = oy, g->unit = unit;
    memcpy(g->up, up, sizeof g->up);
    fx_crack_clear();
    g->rng = 0x6b8b4567u, g->reach = .5f, g->wall = -1;
    new_run(g);
}
bool ag_add(ar_game *g, ag_kind k, const float feet[3], const float side[3], float wander_m) {
    if (g->n >= AG_MAX || k >= AG_KINDS) return false;
    ag_monster *m = &g->m[g->n++];
    memset(m, 0, sizeof *m);
    m->kind = k, m->hp = KIND[k].hp, m->alive = true, m->wall = -1, m->tall = KIND[k].tall * g->unit, m->wander = wander_m * g->unit;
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
/* The minigun: two pictures of the barrels, swapped faster as it spins up and slower as it runs down */
static ad_box pic(const ad_plane *p, const ar_pic *a, int x, int y, int z);
static void block(const ad_plane *p, int x, int y, int w, int h, uint32_t c);
static ad_box fit(const ad_plane *p, ad_box b);
static bool gat_fires(const ar_game *g, uint32_t ms) { return g->last_shot && ms - g->last_shot < AG_GAT_MS && g->spin_at; }
static ad_box draw_gat(ar_game *g, uint32_t ms, const ad_plane *p) {
    enum { Z = 3 };
    const bool fires = gat_fires(g, ms);
    const uint32_t s = ms - g->last_shot, since = ms - g->spun_at;
    const bool turning = g->spun_at && since < 450;
    const int step = fires ? AG_GAT_MS / 2 : since < 40 ? 70 : 90 + (int)since / 3;
    const bool b = turning && (fires ? s >= AG_GAT_MS / 2 : ms / (uint32_t)step & 1);
    const float k = 1 - g->lift;
    const int sway = fires || g->lift < 1 ? 0 : (int)lrintf(sinf((float)ms * .0021f) * 2), jolt = fires ? (s < 45 ? 4 : 2) : 0;
    const int x = (p->clip.x0 + p->clip.x1) / 2 + sway + (fires ? (int)(g->shots % 3) * 2 - 2 : 0), y = p->clip.y1 + (jolt + (int)lrintf(k * k * 60)) * Z;
    ad_box all = {0, 0, 0, 0};
    keep(g, pic(p, b ? &AR_GAT_B : &AR_GAT_A, x, y, Z), &all);
    if (fires && s < 60) keep(g, pic(p, g->shots & 1 ? &AR_GATF_A : &AR_GATF_B, x, y, Z), &all);
    if (fires || (g->last_shot && s < 300)) {   /* brass */
        ad_box c = {0, 0, 0, 0};
        for (int i = 0; i < 3; i++) {
            const float t = (float)(s + (uint32_t)i * AG_GAT_MS) * .001f;
            if (t > .3f) break;
            const int u = x + 120 + (int)(700 * t) + (int)((g->shots - (uint32_t)i) * 37 % 23), v = p->clip.y1 - 120 - (int)(520 * t - 1900 * t * t);
            block(p, u, v, 12, 6, 0xffe0b040u), block(p, u, v, 4, 6, 0xffa06a18u), c = ad_join(c, fit(p, (ad_box){u, v, u + 12, v + 6}));
        }
        keep(g, c, &all);
    }
    return all;
}
static ad_box draw_gun(ar_game *g, uint32_t ms, const ad_plane *p) {
    if (g->weapon == AG_MINIGUN) return draw_gat(g, ms, p);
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
/* A mark that rides along with the body, and a drop or two thrown off beside it. u, v: up the body and across it, in body heights */
static void mark(ag_monster *m, float u, float v, uint32_t ms, int spray, uint32_t *r) {
    for (int i = 0; i <= spray; i++) {
        float du = 0, dv = 0;
        if (i) *r ^= *r << 13, *r ^= *r >> 17, *r ^= *r << 5, du = ((float)(*r & 255) - 150) * .0005f, dv = ((float)(*r >> 8 & 255) - 128) * .0006f;
        const int k = m->nhit++ % 24;
        m->hit[k][0] = u + du, m->hit[k][1] = v + dv, m->hit_ms[k] = ms + (uint32_t)i * 35;
    }
}
/* n pellets, scattered afresh every shot; wide: screen pixels. The ones that land on the body leave a mark; misses leave nothing. */
static int blast(ar_game *g, ag_monster *m, const ad_sprite *s, const ad_spot *a, const ad_flat *f, float x, float y, uint32_t ms, int n, float wide) {
    const float ux = a->hx - a->fx, uy = a->hy - a->fy, q = 1 / (ux * ux + uy * uy);
    uint32_t r = (g->shots * 2654435761u ^ ms) | 1;
    int hits = 0;
    for (int i = 0; i < n; i++) {
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        const float t = (float)i * 2.4f + (float)(r & 255) * (n > 1 ? .003f : .0246f), d = n > 1 ? (i ? 12 + wide * sqrtf((float)i / 9) * (.75f + (float)(r >> 8 & 255) * .001f) : 0) : wide * (float)(r >> 8 & 255) / 255;
        const float px = x + cosf(t) * d, py = y + sinf(t) * d * .8f;
        float u, v;
        if (f->ok) {
            if (!ad_hit_flat(s, f, px, py)) continue;
            ad_flat_map(f->to, px, py, &u, &v);
            const float across = u, down = v;
            mark(m, across, down, ms + (uint32_t)i * 9, n > 1 ? 1 : 2, &r);
        } else {
            if (!ad_hit(s, a, px, py)) continue;
            const float dx = px - a->fx, dy = py - a->fy;
            u = (dx * ux + dy * uy) * q, v = (dy * ux - dx * uy) * q;
            mark(m, u, v, ms + (uint32_t)i * 9, n > 1 ? 1 : 2, &r);
        }
        hits++;
    }
    return hits;
}
static ad_box draw_hits(const ad_plane *p, const ag_monster *m, const ad_spot *a, const ad_flat *q, uint32_t ms, ad_box b) {
    enum { STEP = 165 };
    const float ux = a->hx - a->fx, uy = a->hy - a->fy;
    float z = a->size * .0215f;
    z = z < 1.8f ? 1.8f : z > 11 ? 11 : z;
    for (int i = 0; i < m->nhit && i < 24; i++) {
        const int32_t s = (int32_t)(ms - m->hit_ms[i]);
        if (s < 0 || s >= 4 * STEP) continue;
        const ar_piece *c = &AR_SHOTGUN[15 + s / STEP];
        const float u = m->hit[i][0], v = m->hit[i][1];
        float x = a->fx + ux * u - uy * v, y = a->fy + uy * u + ux * v;
        if (q->ok) ad_flat_map(q->from, u, v, &x, &y);
        b = ad_join(b, stain(p, c, x + (float)c->x * z, y + ((float)c->y + (float)(s / 60) * .5f) * z, z));
    }
    return b;
}
/* ---- shells ---- */
static const uint8_t ABC[26][7] = {   /* 5 x 7 */
    {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30}, {14, 17, 16, 16, 16, 17, 14}, {30, 17, 17, 17, 17, 17, 30}, {31, 16, 16, 30, 16, 16, 31}, {31, 16, 16, 30, 16, 16, 16}, {14, 17, 16, 23, 17, 17, 15},
    {17, 17, 17, 31, 17, 17, 17}, {14, 4, 4, 4, 4, 4, 14}, {7, 2, 2, 2, 2, 18, 12}, {17, 18, 20, 24, 20, 18, 17}, {16, 16, 16, 16, 16, 16, 31}, {17, 27, 21, 21, 17, 17, 17}, {17, 25, 21, 19, 17, 17, 17},
    {14, 17, 17, 17, 17, 17, 14}, {30, 17, 17, 30, 16, 16, 16}, {14, 17, 17, 17, 21, 18, 13}, {30, 17, 17, 30, 20, 18, 17}, {15, 16, 16, 14, 1, 1, 30}, {31, 4, 4, 4, 4, 4, 4}, {17, 17, 17, 17, 17, 17, 14},
    {17, 17, 17, 17, 17, 10, 4}, {17, 17, 17, 21, 21, 27, 17}, {17, 17, 10, 4, 10, 17, 17}, {17, 17, 10, 4, 4, 4, 4}, {31, 1, 2, 4, 8, 16, 31}};
static const uint8_t NUM[10][7] = {{14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 6, 8, 16, 31}, {31, 2, 4, 2, 1, 17, 14}, {2, 6, 10, 18, 31, 2, 2}, {31, 16, 30, 1, 1, 17, 14}, {6, 8, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8}, {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 2, 12}};
static void block(const ad_plane *p, int x, int y, int w, int h, uint32_t c) {
    const int x0 = x < p->clip.x0 ? p->clip.x0 : x, x1 = x + w > p->clip.x1 ? p->clip.x1 : x + w, y0 = y < p->clip.y0 ? p->clip.y0 : y, y1 = y + h > p->clip.y1 ? p->clip.y1 : y + h;
    for (int v = y0; v < y1; v++)
        for (int u = x0; u < x1; u++) p->px[v * p->stride + u] = c;
}
static ad_box fit(const ad_plane *p, ad_box b) {
    const ad_box c = p->clip;
    b = (ad_box){b.x0 < c.x0 ? c.x0 : b.x0, b.y0 < c.y0 ? c.y0 : b.y0, b.x1 > c.x1 ? c.x1 : b.x1, b.y1 > c.y1 ? c.y1 : b.y1};
    return b.x1 > b.x0 && b.y1 > b.y0 ? b : (ad_box){0, 0, 0, 0};
}
static int text_w(const char *t, int k) { return (int)strlen(t) * 6 * k - k; }
static ad_box text(const ad_plane *p, const char *t, int x, int y, int k, uint32_t c) {   /* capitals, digits and spaces */
    const int x0 = x;
    for (int pass = 0; pass < 2; pass++) {   /* the shadow first */
        x = x0 + (pass ? 0 : k);
        for (const char *q = t; *q; q++, x += 6 * k) {
            const uint8_t *g = *q >= 'A' && *q <= 'Z' ? ABC[*q - 'A'] : *q >= '0' && *q <= '9' ? NUM[*q - '0'] : NULL;
            for (int j = 0; g && j < 7; j++)
                for (int i = 0; i < 5; i++)
                    if (g[j] >> (4 - i) & 1) block(p, x + i * k, y + j * k + (pass ? 0 : k), k, k, pass ? c : 0xff101010u);
        }
    }
    return fit(p, (ad_box){x0, y, x0 + text_w(t, k) + k, y + 8 * k});
}
static ad_box pixels(const ad_plane *p, const uint32_t *a, int w, int h, int x, int y, int k, bool spent) {
    const ad_box c = p->clip, b = fit(p, (ad_box){x, y, x + w * k, y + h * k});
    for (int j = 0; j < h && b.x1 > b.x0; j++) {
        const int y0 = y + j * k < c.y0 ? c.y0 : y + j * k, y1 = y + (j + 1) * k > c.y1 ? c.y1 : y + (j + 1) * k;
        if (y0 >= y1) continue;
        for (int i = 0; i < w; i++) {
            if (!a[j * w + i]) continue;
            const uint32_t v = spent ? 0xff241c1cu : a[j * w + i];
            const int x0 = x + i * k < c.x0 ? c.x0 : x + i * k, x1 = x + (i + 1) * k > c.x1 ? c.x1 : x + (i + 1) * k;
            for (int r = y0; r < y1; r++)
                for (int u = x0; u < x1; u++) p->px[r * p->stride + u] = v;
        }
    }
    return b;
}
static ad_box pic(const ad_plane *p, const ar_pic *a, int x, int y, int z) { return pixels(p, a->px, a->w, a->h, x + a->x * z, y + a->y * z, z, false); }
/* numbers in two tones, and a panel like the HUD's own: cut corners, a border, a stripe of colour */
static ad_box number(const ad_plane *p, int v, int x, int y, int k, uint32_t hi, uint32_t lo) {
    char s[8];
    int n = 0;
    for (int d = v > 99 ? 100 : v > 9 ? 10 : 1; d; d /= 10) s[n++] = (char)('0' + v / d % 10);
    for (int c = 0; c < n; c++)
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < 5; i++)
                if (NUM[s[c] - '0'][j] >> (4 - i) & 1) {
                    const int X = x + (c * 6 + i) * k, Y = y + j * k;
                    block(p, X + k / 2, Y + k / 2, k, k, 0xff05060fu);
                }
    for (int c = 0; c < n; c++)
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < 5; i++)
                if (NUM[s[c] - '0'][j] >> (4 - i) & 1) block(p, x + (c * 6 + i) * k, y + j * k, k, k, j < 3 ? hi : lo);
    return fit(p, (ad_box){x, y, x + n * 6 * k, y + 8 * k});
}
static ad_box panel(const ad_plane *p, int x, int y, int w, int h, uint32_t accent) {
    for (int j = 0; j < h; j++) {
        const int c = j < 8 ? 8 - j : j >= h - 8 ? j - (h - 9) : 0, edge = j < 2 || j >= h - 2;
        block(p, x + c, y + j, w - 2 * c, 1, 0xff424766u);
        if (!edge) block(p, x + c + 2, y + j, w - 2 * c - 4, 1, j < 5 || j >= h - 5 ? 0xff1d203bu : 0xff0b0c19u);
    }
    for (int j = 0; j < 5; j++)
        for (int i = 0; i < 3; i++) block(p, x + 16 + 9 * i - j, y + j, 6, 1, accent);
    return fit(p, (ad_box){x, y, x + w, y + h});
}
enum { PANEL_W = 196, PANEL_H = 86 };
static void bar(const ad_plane *p, int x, int y, int n, int of, int w, int h, uint32_t c) {
    for (int i = 0; i < of; i++) {
        block(p, x + i * (w + 2), y, w, h, i < n ? c : 0xff23233eu);
        if (i < n) block(p, x + i * (w + 2), y, w, 2, 0xfffff4cfu);
    }
}
/* bottom right, the ammo; bottom left, your health. They come and go with the gun */
static void draw_ammo(ar_game *g, uint32_t ms, const ad_plane *p, ad_box *all) {
    const int drop = (int)((1 - g->lift) * 110), x = p->clip.x1 - 12 - PANEL_W, y = p->clip.y1 - 10 - PANEL_H + drop, n = g->ammo[g->weapon];
    const bool dry = !n && ms % 400 < 200, gat = g->weapon == AG_MINIGUN, low = gat ? n <= 20 : n <= 1;
    ad_box b = panel(p, x, y, PANEL_W, PANEL_H, low ? 0xffff5048u : 0xffffbf39u);
    text(p, gat ? "BULLETS" : "SHELLS", x + 14, y + 11, 2, dry ? 0xffff5048u : 0xffa3a9cbu);
    if (gat) {
        pixels(p, AR_MGUN.px, AR_MGUN.w, AR_MGUN.h, x + PANEL_W - 14 - AR_MGUN.w, y + 9, 1, !n);
        for (int i = 0; i < 4; i++) {   /* a short belt, running while it fires */
            const int run = g->last_shot && ms - g->last_shot < 140 ? (int)(ms / 25) % 9 : 0, X = x + 14 + i * 9 + run;
            if (X > x + 44) continue;
            block(p, X, y + 38, 6, 20, n > i ? 0xffc9952au : 0xff23233eu), block(p, X + 1, y + 32, 4, 6, n > i ? 0xffe07a3cu : 0xff23233eu);
            if (n > i) block(p, X + 1, y + 38, 2, 20, 0xffffe08au);
        }
        number(p, n, x + 62, y + 28, 5, low ? 0xffff9a90u : 0xfffff4cfu, low ? 0xffff5048u : 0xffffbf39u);
        bar(p, x + 14, y + PANEL_H - 15, (n + 9) / 10, 20, 6, 7, low ? 0xffff5048u : 0xffffbf39u);
    } else
        for (int i = 0; i < AG_SHELLS; i++) pixels(p, AR_SHELL, SHELL_W, SHELL_H, x + 20 + i * 42, y + 28, 5, i >= n);
    keep(g, g->hud_box[0] = b, all);
    if (!g->hostile) return;
    const int hx = p->clip.x0 + 12, hp = g->hp < 0 ? 0 : g->hp;
    const bool hit = g->hurt_at && ms - g->hurt_at < 500 && ms % 160 < 80;
    const uint32_t c = hp > 60 ? 0xff9bee42u : hp > 30 ? 0xffffbf39u : 0xffff5048u;
    static const uint8_t HEART[7] = {0x36, 0x7f, 0x7f, 0x7f, 0x3e, 0x1c, 0x08};
    b = panel(p, hx, y, PANEL_W, PANEL_H, hit ? 0xffff5048u : c);
    text(p, "HEALTH", hx + 14, y + 11, 2, hit ? 0xffff5048u : 0xffa3a9cbu);
    const int beat = hp <= 30 && ms % 500 < 120 ? 1 : 0;
    for (int j = 0; j < 7; j++)
        for (int i = 0; i < 7; i++)
            if (HEART[j] >> (6 - i) & 1) block(p, hx + 16 + i * 5 - beat, y + 29 + j * 5 - beat, 5 + beat, 5 + beat, j < 2 && i > 0 && i < 3 ? 0xffffb0a8u : j > 4 ? 0xffa3181fu : 0xffe8323cu);
    number(p, hp, hx + 66, y + 28, 5, hit ? 0xffff9a90u : 0xfffff4cfu, hit ? 0xffff5048u : c);
    bar(p, hx + 14, y + PANEL_H - 15, (hp + 9) / 10, 10, 14, 7, c);
    keep(g, g->hud_box[2] = b, all);
}
static void draw_words(ar_game *g, uint32_t ms, const ad_plane *p, ad_box *all) {
    const int mid = (p->clip.x0 + p->clip.x1) / 2;
    ad_box b = {0, 0, 0, 0};
    if (g->got_at && ms - g->got_at < 1800)
        b = g->got == AG_DROP_GAT ? text(p, "YOU GOT THE CHAINGUN", p->clip.x0 + 24, 138, 4, 0xffff8e1cu)
                                  : text(p, g->got == AG_DROP_BULLETS ? "YOU GOT 50 BULLETS" : "YOU GOT 4 SHOTGUN SHELLS", p->clip.x0 + 24, 138, 3, 0xffffd23fu);
    else if (g->over_at && (g->lift > 0 || g->down)) {
        const char *w = g->down ? "YOU DIED" : "OUT OF AMMO";
        b = text(p, w, mid - text_w(w, 6) / 2, 150, 6, 0xffff3b30u);
        if (ms - g->over_at >= 1500) b = ad_join(b, text(p, "PULL TRIGGER TO TRY AGAIN", mid - text_w("PULL TRIGGER TO TRY AGAIN", 3) / 2, 212, 3, 0xffffffffu));
    }
    g->hud_box[1] = b, keep(g, b, all);
}
int ag_flash(const ar_game *g, uint32_t ms, bool *red) {
    const uint32_t s = ms - g->got_at, h = ms - g->hurt_at;
    *red = g->hurt_at && h < AG_FLASH_MS + 60 && (!g->got_at || h <= s);
    if (*red) return h < 130 ? 4 : 8;
    return !g->got_at || s >= AG_FLASH_MS ? 0 : s < 110 ? 4 : 8;
}
static bool lying(const ar_game *g) {
    for (int i = 0; i < g->n; i++)
        if (g->m[i].drop_at) return true;   /* on any wall */
    return false;
}
#define DROP_MS 380   /* the body is seen to give first, then the ammo falls out of it */
/* where a drop is now: it falls out of the body and stays put. What floated leaves it hanging at half its height, still near the marker, so
 * the marker is in view all the way to it */
static void drop_pos(const ar_game *g, const ag_monster *m, uint32_t ms, float X[3]) {
    const float t = (float)(ms - m->drop_at - DROP_MS) * .001f, rest = m->kind == AG_CENTIPEDE ? .012f * g->unit : m->tall * .42f;
    const float fall = m->tall * .55f - 1.8f * g->unit * t * t, lift = fall > rest ? fall : rest;
    for (int i = 0; i < 3; i++) X[i] = m->drop[i] + g->up[i] * lift;
}
static void shells_step(ar_game *g, uint32_t ms, const ar_se3 *pose) {
    if (pose) {
        const float *R = pose->R, *t = pose->t, c[3] = {-(R[0] * t[0] + R[3] * t[1] + R[6] * t[2]), -(R[1] * t[0] + R[4] * t[1] + R[7] * t[2]), -(R[2] * t[0] + R[5] * t[1] + R[8] * t[2])};
        for (int i = 0; i < g->n; i++) {
            ag_monster *m = &g->m[i];
            if (!m->drop_at || m->wall != g->wall || ms - m->drop_at < DROP_MS + 450) continue;   /* let it land first */
            float D[3];
            drop_pos(g, m, ms, D);
            const float x = D[0] - c[0], y = D[1] - c[1], z = D[2] - c[2], r = g->reach * g->unit;
            if (x * x + y * y + z * z > r * r) continue;
            m->drop_at = 0, g->got = m->drops, g->got_at = ms ? ms : 1;
            if (g->got == AG_DROP_SHELLS) g->ammo[AG_SHOTGUN] = AG_SHELLS;
            else if (g->got == AG_DROP_GAT) g->has_gat = true, g->gat_out = false, g->ammo[AG_MINIGUN] = AG_BULLETS_MAX, g->next = AG_MINIGUN;   /* straight into your hands */
            else g->ammo[AG_MINIGUN] = g->ammo[AG_MINIGUN] + AG_BULLETS > AG_BULLETS_MAX ? AG_BULLETS_MAX : g->ammo[AG_MINIGUN] + AG_BULLETS;
            say(g, g->got == AG_DROP_SHELLS ? AGE_GOT : g->got == AG_DROP_GAT ? AGE_GUN : AGE_BOX);
        }
    }
    if (g->down) return;
    if (g->ammo[AG_SHOTGUN] || g->ammo[AG_MINIGUN] || lying(g))
        g->over_at = 0;
    else if (!g->over_at && (!g->last_shot || ms - g->last_shot >= AG_GUN_MS))
        g->over_at = ms ? ms : 1, say(g, AGE_OVER);
}
static ad_box draw_drops(ar_game *g, uint32_t ms, const ar_se3 *pose, int wall, const ad_plane *p, ad_box used) {
    for (int i = 0; i < g->n; i++) {
        const ag_monster *m = &g->m[i];
        if (!m->drop_at || m->wall != wall || m->sight < 3 || m->vis <= 0 || ms - m->drop_at < DROP_MS) continue;
        float X[3];
        drop_pos(g, m, ms, X);
        const ar_pic *c = m->drops == AG_DROP_GAT ? &AR_MGUN : m->drops == AG_DROP_BULLETS ? &AR_BOX : &AR_SBOX;
        static const float WIDE[3] = {.26f, .15f, .42f};   /* metres: shells, bullets, chaingun */
        const float tall = WIDE[m->drops] * (float)c->h / (float)c->w;
        const ad_spot a = ad_place(&g->lens, g->ox, g->oy, pose, X, g->up, tall * g->unit);
        if (!a.ok) continue;
        float z = a.size / (float)c->h;
        z = z < 1.2f ? 1.2f : z > 20 ? 20 : z;
        const float w = (float)(c->w + 2) * z, h = (float)(c->h + 2) * z, x = a.fx - w / 2, y = a.fy - h;
        const ad_box b = fit(p, (ad_box){(int)floorf(x), (int)floorf(y), (int)ceilf(x + w), (int)ceilf(y + h)});
        /* a rim of light round it, breathing, and a gleam that runs across now and then */
        const float beat = .5f + .5f * sinf((float)ms * .009f);
        const uint32_t rim = m->drops == AG_DROP_GAT ? (beat > .5f ? 0xffffb832u : 0xfff8620eu) : beat > .5f ? 0xfffff4cfu : 0xffffbf39u;
        const int gleam = (int)(ms % 1300) / 12 - 20;
#define AT(i, j) ((i) >= 0 && (j) >= 0 && (i) < c->w && (j) < c->h ? c->px[(j) * c->w + (i)] : 0)
        int8_t col[960];
        for (int u = b.x0; u < b.x1; u++) col[u - p->clip.x0] = (int8_t)((int)(((float)u + .5f - x) / z) - 1);
        for (int v = b.y0; v < b.y1; v++) {
            const int j = (int)(((float)v + .5f - y) / z) - 1;
            for (int u = b.x0; u < b.x1; u++) {
                const int k = col[u - p->clip.x0];
                uint32_t q = AT(k, j);
                if (!q) q = AT(k - 1, j) | AT(k + 1, j) | AT(k, j - 1) | AT(k, j + 1) ? rim : 0;
                else if ((unsigned)(k + j / 2 - gleam) < 3) q |= 0x00606060u;
                if (q && fx_solid(m->vis, k * 3 + 3, j * 3 + 3)) p->px[v * p->stride + u] = q;
            }
        }
#undef AT
        keep(g, b, &used);
    }
    return used;
}
/* Flying: nothing in the way. A monster shows: the gun comes up. Gone for a while: it goes down again, once it has finished pumping. */
/* the visor is in front of everything but the panels and the words */
static ad_box cracks(ar_game *g, uint32_t ms, const ad_plane *p, ad_box used) {
    ad_box b[FX_CRACK_BOXES];
    for (int i = 0, n = fx_crack_draw(p, ms, b); i < n && g->nbox < AG_BOXES; i++) keep(g, b[i], &used);
    return used;
}
static ad_box gun_last(ar_game *g, uint32_t ms, const ad_plane *p, ad_box used, bool seen) {
    g->gun_box = (ad_box){0, 0, 0, 0};
    const uint32_t dt = g->last_ms && ms - g->last_ms < 100 ? ms - g->last_ms : 0;
    g->last_ms = ms;
    if (!g->gun) return g->lift = 0, used;
    if (seen) {
        if (!g->seen_from || ms - g->seen_at > 400) g->seen_from = ms ? ms : 1;
        g->seen_at = ms ? ms : 1;
    }
    const bool busy = g->last_shot && ms - g->last_shot < (g->weapon == AG_SHOTGUN ? AG_GUN_MS : AG_GAT_MS);
    if (!g->has_gat && g->next == AG_MINIGUN) g->next = AG_SHOTGUN;
    if (!g->ammo[g->weapon] && !busy && g->has_gat && g->next == g->weapon) {   /* empty: the other one, if there is anything in it */
        const ag_weapon o = g->weapon == AG_SHOTGUN ? AG_MINIGUN : AG_SHOTGUN;
        if (g->ammo[o]) g->next = o;
    }
    if (g->next != g->weapon && !busy) {   /* the other one comes up in its place */
        g->weapon = g->next, g->last_shot = g->spin_at = g->spun_at = 0, g->want = false;
        if (g->lift > 0) g->lift = .01f, say(g, AGE_SWAP);
    }
    const bool up = !g->down && g->seen_at && ms - g->seen_at < AG_GUN_HOLD && (g->lift > 0 || g->seen_at - g->seen_from >= 80);
    if (up && g->lift <= 0) say(g, AGE_RAISE);
    if (up) g->lift += (float)dt / RAISE_MS;
    else if (!busy) g->lift -= (float)dt / LOWER_MS;
    g->lift = g->lift < 0 ? 0 : g->lift > 1 ? 1 : g->lift;
    if (g->lift <= 0) return cracks(g, ms, p, used);
    g->gun_box = draw_gun(g, ms, p);
    used = cracks(g, ms, p, used);
    draw_ammo(g, ms, p, &used);
    return ad_join(used, g->gun_box);
}
enum { LAYERS = 3 };
/* one slice of a monster lying against the wall: 0 on it, LAYERS - 1 the front */
static ad_flat layer(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, int i) {
    const float *r = m->side, *u = g->up, t = m->tall * .015f * (float)i;
    const float P[3] = {X[0] + (r[1] * u[2] - r[2] * u[1]) * t, X[1] + (r[2] * u[0] - r[0] * u[2]) * t, X[2] + (r[0] * u[1] - r[1] * u[0]) * t};
    return ad_place_flat(&g->lens, g->ox, g->oy, pose, P, r, u, m->tall);
}
static ad_box draw_one(ar_game *g, int i, uint32_t ms, const ar_se3 *pose, const ad_spot *at, const ad_flat *fl, const ad_plane *p) {
    const ag_monster *m = &g->m[i];
    const float d = at->dist / g->unit;
    const int light = d < 2 ? 256 : d > 9 ? 120 : (int)(256 - (d - 2) * 19.4f);
    const ad_sprite *art = &KIND[m->kind].art[picture(m, ms)];
    const uint32_t dead = m->alive ? 0 : ms - m->dead_at, lie = m->alive ? 0 : lie_ms(m);
    const fx_state f = {m->alive ? m->beam : 1, dead > lie ? (float)(dead - lie) / (float)burn_ms(m) : 0, m->vis, ms, (uint32_t)i * 7 + (m->alive ? 0 : m->dead_at)};
    const bool fx = f.in < 1 || f.out > 0 || f.here < 1;
    ad_box b = {0, 0, 0, 0};
    if (f.out >= 1 || f.here <= 0) return b;
    if (fx) art = fx_make(art, fl->ok ? fl->size : at->size, &f);
    if (fl->ok) {   /* the same shape a few times, dark at the back: from the side you see how thick it is */
        float X[3];
        where(g, i, ms, X);
        for (int q = 0; q < LAYERS - 1 && !fx; q++) {
            const ad_flat l = layer(g, pose, X, m, q);
            float peek = 0;   /* how far it sticks out from behind the front one */
            for (int c = 0; l.ok && c < 4; c++) peek = fmaxf(peek, hypotf(l.q[c][0] - fl->q[c][0], l.q[c][1] - fl->q[c][1]));
            if (peek < (q ? 6 : 2.5f)) continue;   /* seen from the front it is all hidden, and a small step needs only one */
            b = ad_join(b, ad_draw_flat(p, art, &l, light * (24 + 20 * q) / 100, true));
        }
        b = ad_join(b, ad_draw_flat(p, art, fl, light, false));
    } else
        b = ad_draw(p, art, at, light);
    if (f.here >= 1) b = draw_hits(p, m, at, fl, ms, b);
    if (b.x1 > b.x0 && b.y1 > b.y0) g->box[g->nbox++] = b;
    return b;
}
/* the monsters, and any ammo, on the wall that has just gone out of view */
static ad_box draw_ghosts(ar_game *g, uint32_t ms, const ad_plane *p, ad_box used) {
    for (int i = 0; i < g->n && g->nbox < 8; i++) {
        const ag_monster *m = &g->m[i];
        if (m->wall != g->gwall || m->vis <= 0 || m->sight < 3 || (!m->alive && ms - m->dead_at >= gone_ms(m))) continue;
        float X[3];
        where(g, i, ms, X);
        const ad_spot at = ad_place(&g->lens, g->ox, g->oy, &g->gpose, X, g->up, m->tall);
        ad_flat fl = {0};
        if (!at.ok) continue;
        if (g->flat && !(fl = layer(g, &g->gpose, X, m, LAYERS - 1)).ok) continue;
        used = ad_join(used, draw_one(g, i, ms, &g->gpose, &at, &fl, p));
    }
    return g->gun ? draw_drops(g, ms, &g->gpose, g->gwall, p, used) : used;
}
static void eye_at(const ar_se3 *p, float c[3]) {
    for (int k = 0; k < 3; k++) c[k] = -(p->R[k] * p->t[0] + p->R[3 + k] * p->t[1] + p->R[6 + k] * p->t[2]);
}
/* they rear up, and throw it at where you are at that moment: keep moving and it misses */
static void throw_step(ar_game *g, uint32_t ms, const ar_se3 *pose, const int *ord, int n) {
    float c[3];
    eye_at(pose, c);
    for (int k = 0; k < n; k++) {
        ag_monster *m = &g->m[ord[k]];
        if (!m->alive || m->beam < 1 || m->vis < 1 || g->down) { m->fire_at = m->wind_at = 0; continue; }
        if (!m->fire_at) m->fire_at = ms + 1300 + dice(g) % 1200;
        if (m->wind_at && ms - m->wind_at > 900) m->wind_at = 0;
        if ((int32_t)(ms - m->fire_at) < 0) continue;
        float s[3], d2 = 0, X[3];
        where(g, ord[k], ms, X);
        const float *a = m->side, *u = g->up, out[3] = {a[1] * u[2] - a[2] * u[1], a[2] * u[0] - a[0] * u[2], a[0] * u[1] - a[1] * u[0]};
        for (int q = 0; q < 3; q++) s[q] = X[q] + u[q] * m->tall * .5f + out[q] * .12f * g->unit, d2 += (c[q] - s[q]) * (c[q] - s[q]);
        const float d = sqrtf(d2) / g->unit;
        if (!m->wind_at) {
            if (d < .8f || d > 5) m->fire_at = ms + 400;   /* not in your face, and not across the house */
            else m->wind_at = ms ? ms : 1;
            continue;
        }
        if (ms - m->wind_at < WIND_MS) continue;
        m->fire_at = ms + 2600 + dice(g) % 2000;
        for (int b = 0; b < AG_BALLS; b++) {
            ag_ball *q = &g->ball[b];
            if (q->on) continue;
            float v = d / 1.25f;
            v = v < 1.1f ? 1.1f : v > 2.4f ? 2.4f : v;
            memset(q, 0, sizeof *q), q->on = true, q->blue = m->kind == AG_EYE;
            for (int z = 0; z < 3; z++) q->p[z] = s[z], q->v[z] = (c[z] - s[z]) / d * v;
            say(g, AGE_FIRE);
            break;
        }
    }
}
#define BALL_M .24f       /* across */
#define BALL_HIT .27f     /* closer than this to the camera is a hit */
enum { BURST_MS = 85 };
static void balls_step(ar_game *g, uint32_t ms, uint32_t dt, const ar_se3 *pose, const ad_plane *p) {
    float c[3];
    if (pose) eye_at(pose, c);
    for (int b = 0; b < AG_BALLS; b++) {
        ag_ball *q = &g->ball[b];
        if (!q->on) continue;
        if (q->burst_at) { q->on = ms - q->burst_at < 3 * BURST_MS; continue; }
        float d2 = 0, along = 0, v2 = 0;
        for (int k = 0; k < 3; k++) q->p[k] += q->v[k] * (float)dt * .001f;
        if (!pose) continue;
        for (int k = 0; k < 3; k++) { const float e = q->p[k] - c[k]; d2 += e * e, along += e * q->v[k], v2 += q->v[k] * q->v[k]; }
        const float r = BALL_HIT * g->unit;
        if (!g->down && !q->missed && d2 < r * r) {
            q->on = false, g->hurt_at = ms ? ms : 1, g->hp -= AG_BALL_HURTS, say(g, AGE_OUCH), fx_crack_add(p, ms, dice(g));
            if (g->hp <= 0) g->hp = 0, g->down = true, g->over_at = ms ? ms : 1, g->want = false, say(g, AGE_OVER);
        } else if (along > 0 && !q->missed) q->missed = true, g->score += 50;   /* gone past: well dodged */
        if (along > .6f * g->unit * sqrtf(v2)) q->on = false;
    }
}
static ad_box draw_balls(ar_game *g, uint32_t ms, const ar_se3 *pose, const ad_plane *p, ad_box used) {
    for (int b = 0; b < AG_BALLS; b++) {
        const ag_ball *q = &g->ball[b];
        if (!q->on || q->missed) continue;
        ad_box all = {0, 0, 0, 0};
        for (int k = q->burst_at ? 0 : 3; k >= 0; k--) {   /* a tail of smaller ones behind it, oldest first */
            const float tall = (q->burst_at ? 3.4f : k ? .62f - .13f * (float)k : 1) * BALL_M * g->unit * (q->burst_at ? 1 : 1.25f);
            float X[3];
            for (int z = 0; z < 3; z++) X[z] = q->p[z] - q->v[z] * .055f * (float)k - g->up[z] * tall * .5f;
            const ad_spot a = ad_place(&g->lens, g->ox, g->oy, pose, X, g->up, tall);
            if (!a.ok || a.size > 700) continue;
            const ad_sprite *s = q->burst_at ? &(q->blue ? AR_PLASX : AR_FIREX)[(ms - q->burst_at) / BURST_MS % 3] : fx_ball(q->blue, a.size, ms + (uint32_t)(k * 90 + b * 777));
            all = ad_join(all, ad_draw(p, s, &a, 256 - k * 30));
        }
        if (g->nbox < 2 * AG_MAX) keep(g, all, &used);
    }
    return used;
}
/* shot down: a pellet or bullet near enough to it on the screen */
static bool pop_ball(ar_game *g, uint32_t ms, const ar_se3 *pose, float x, float y, float wide) {
    for (int b = 0; b < AG_BALLS; b++) {
        ag_ball *q = &g->ball[b];
        float u, v;
        if (!q->on || q->burst_at || q->missed || !ar_project(&g->lens, pose, q->p, &u, &v)) continue;
        const ad_spot a = ad_place(&g->lens, g->ox, g->oy, pose, q->p, g->up, BALL_M * g->unit);
        if (!a.ok || hypotf(u + g->ox - x, v + g->oy - y) > a.size * .5f + wide) continue;
        q->burst_at = ms ? ms : 1, g->score += 25, say(g, AGE_BOOM);
        return true;
    }
    return false;
}
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float ax, float ay, const ad_plane *p) {
    ad_box used = {0, 0, 0, 0};
    const bool gat = g->gun && g->weapon == AG_MINIGUN, tap = trigger && !g->held;
    bool pull;
    if (g->gun && !gat) {   /* a pull is remembered for a moment, so a quick tap near the end of a reload still counts */
        if (tap) g->want = true, g->want_at = ms;
        if (g->want && ms - g->want_at > 300) g->want = false;
        pull = trigger || g->want;
    } else
        pull = trigger && (gat || !g->held || ms - g->last_shot >= FIRE_MS * 2);   /* tap for speed, hold to keep firing */
    g->let_go = g->let_go && trigger;
    if (g->let_go) g->want = pull = false;
    g->held = trigger, g->nev = 0, g->nbox = g->shown = 0;
    g->hud_box[0] = g->hud_box[1] = g->hud_box[2] = (ad_box){0, 0, 0, 0};
    if (g->down) {
        const uint32_t s = ms - g->over_at;
        if ((tap && s >= 1500) || s >= AG_DOWN_MS) g->let_go = trigger, new_run(g), say(g, AGE_AGAIN);
        g->want = pull = false;
    } else if (g->gun && tap && !g->ammo[g->weapon] && g->lift >= 1 && (gat || !g->last_shot || ms - g->last_shot >= AG_GUN_MS)) {
        g->want = pull = false;
        if (g->over_at && ms - g->over_at >= 1500) g->let_go = true, new_run(g), say(g, AGE_AGAIN);
        else say(g, AGE_EMPTY);
    }
    if (gat && pull && g->lift >= 1) {   /* the barrels turn as long as it's held, loaded or not */
        if (!g->spin_at) g->spin_at = ms ? ms : 1;
        g->spun_at = ms ? ms : 1;
    } else
        g->spin_at = 0;
    const bool ready = !g->gun ? pose != NULL && (!g->last_shot || ms - g->last_shot >= FIRE_MS)
                     : gat     ? g->spin_at && ms - g->spin_at >= AG_SPIN_MS && (!g->last_shot || ms - g->last_shot >= AG_GAT_MS)
                               : g->lift >= 1 && (!g->last_shot || ms - g->last_shot >= AG_GUN_MS);
    const bool fire = pull && ready && (!g->gun || g->ammo[g->weapon] > 0);
    if (fire) {   /* the minigun keeps its own beat: 100 ms a bullet even though the screen comes round every 17 or 20 */
        const uint32_t due = g->last_shot + AG_GAT_MS;
        g->last_shot = gat && g->last_shot && ms - due < AG_GAT_MS / 2 ? due : ms ? ms : 1;
        g->shots++, g->want = false;
        if (g->gun) g->ammo[g->weapon]--;
        say(g, gat ? AGE_GAT : AGE_SHOT);
    }
    for (int i = 0; i < g->n && g->respawn_ms; i++) {
        ag_monster *m = &g->m[i];
        if (!m->alive && ms - m->dead_at >= g->respawn_ms) m->alive = true, m->hp = KIND[m->kind].hp, m->hurt_at = 0, m->beam = 0, m->fire_at = m->wind_at = 0, g->alive++;
    }
    if (g->gun && !fire) shells_step(g, ms, pose);
    const uint32_t dt = g->last_ms && ms - g->last_ms < 100 ? ms - g->last_ms : 0;
    /* what was in view a moment ago thins out where it was */
    const bool gone_by = g->ghost && !(pose && g->gwall == g->wall);
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (pose && m->wall == g->wall) continue;
        m->vis = gone_by && m->wall == g->gwall ? m->vis - (float)dt / AG_FADE_MS : 0;
        if (m->vis < 0) m->vis = 0;
    }
    if (gone_by) used = draw_ghosts(g, ms, p, used);
    if (g->hostile) balls_step(g, ms, dt, pose, p);
    if (pose && g->ball_wall != g->wall) {   /* another wall, another map */
        for (int i = 0; i < AG_BALLS; i++) g->ball[i].on = false;
        g->ball_wall = g->wall;
    }
    if (!pose) {
        if (g->gun) draw_words(g, ms, p, &used);
        return gun_last(g, ms, p, used, false);
    }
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
        if (m->wall != g->wall) continue;
        const bool gone = !m->alive && ms - m->dead_at >= gone_ms(m);
        if (gone && !m->drop_at) continue;
        if (mask >> i & 1) m->sight += m->sight < 6;
        else m->sight -= m->sight > 0;
        if (gone) continue;
        if (m->sight < 3) continue;
        float X[3];
        where(g, i, ms, X);
        at[i] = ad_place(&g->lens, g->ox, g->oy, pose, X, g->up, m->tall);
        if (!at[i].ok) continue;
        fl[i].ok = false;
        if (g->flat) {
            fl[i] = layer(g, pose, X, m, LAYERS - 1);
            if (!fl[i].ok) continue;
        }
        /* it beams in where you can see it: once its middle is in the picture. A short absence only fades back */
        const float mx = (at[i].fx + at[i].hx) * .5f, my = (at[i].fy + at[i].hy) * .5f;
        if (m->vis <= 0 && (mx < (float)p->clip.x0 || mx >= (float)p->clip.x1 || my < (float)p->clip.y0 || my >= (float)p->clip.y1)) continue;
        if (m->vis <= 0 && (!m->shown_at || ms - m->shown_at > AG_AWAY_MS)) m->beam = 0, m->vis = 1;
        m->vis = m->vis + (float)dt / 150 < 1 ? m->vis + (float)dt / 150 : 1, m->shown_at = ms ? ms : 1;
        if (m->alive && m->beam < 1) {
            if (m->beam <= 0) say(g, AGE_BEAM);
            m->beam = m->beam + (float)(dt ? dt : 1) / AG_BEAM_MS < 1 ? m->beam + (float)(dt ? dt : 1) / AG_BEAM_MS : 1;
        }
        int j = n++;
        for (; j && at[ord[j - 1]].dist < at[i].dist; j--) ord[j] = ord[j - 1];   /* far ones first */
        ord[j] = i;
    }
    if (g->hostile && g->gun) throw_step(g, ms, pose, ord, n);
    if (fire && !pop_ball(g, ms, pose, ax, ay, gat ? 22 : 40)) {
        for (int k = n - 1; k >= 0; k--) {   /* nearest first */
            ag_monster *m = &g->m[ord[k]];
            const ad_sprite *art = &KIND[m->kind].art[picture(m, ms)];
            const int hits = !m->alive || m->beam < .5f ? 0 : g->gun ? blast(g, m, &KIND[m->kind].art[4], &at[ord[k]], &fl[ord[k]], ax, ay, ms, gat ? 1 : 10, gat ? 16 : 46)   /* against the flinch it goes into, so every mark sits on the body */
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
                g->hp = g->hp + 10 > 100 ? 100 : g->hp + 10;
                if (g->gun && !(m->drop_at && m->drops == AG_DROP_GAT)) {   /* a refill, just off the wall and a little below the body */
                    m->drops = !g->has_gat && !g->gat_out && g->kills >= g->gat_kill ? AG_DROP_GAT : g->has_gat && dice(g) & 1 ? AG_DROP_BULLETS : AG_DROP_SHELLS;
                    if (m->drops == AG_DROP_GAT) g->gat_out = true;
                    const float *a = m->side, *u = g->up;
                    float X[3];
                    where(g, ord[k], ms, X);
                    const float out[3] = {a[1] * u[2] - a[2] * u[1], a[2] * u[0] - a[0] * u[2], a[0] * u[1] - a[1] * u[0]};
                    for (int q = 0; q < 3; q++) m->drop[q] = X[q] + g->unit * (out[q] * .05f - u[q] * .02f);
                    m->drop_at = ms ? ms : 1;
                }
                if (!g->alive) say(g, AGE_CLEAR);
            }
            break;
        }
    }
    for (int k = 0; k < n; k++) {
        const ad_box b = draw_one(g, ord[k], ms, pose, &at[ord[k]], &fl[ord[k]], p);
        if (b.x1 > b.x0 && b.y1 > b.y0) g->shown++;
        used = ad_join(used, b);
    }
    if (g->gun) used = draw_drops(g, ms, pose, g->wall, p, used), used = draw_balls(g, ms, pose, p, used), draw_words(g, ms, p, &used);
    return gun_last(g, ms, p, used, g->shown > 0);
}
