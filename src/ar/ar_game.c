#include "ar_game.h"
#include "ar_wad.h"
#include "fd_draw.h"
#include "fd_assets.inc"
#include "ar_fx.h"
#include "ar_gore.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art3.inc"
#include "art4.inc"
#include "art5.inc"
#include "art_med.inc"
#include "art6.inc"
#include "art_rest.inc"

/* art: 0-3 walk, 4 hurt, then die_n pictures of dying, mess_n of dying messily, bite_n of lunging */
static const struct { const ad_sprite *art; float tall; int hp; uint32_t pts; int die_n, die_ms, mess_n, bite_n; uint32_t lie_ms; float reel, bob; } KIND[AG_KINDS] = {
    {AR_CENTIPEDE, .36f, 16, 200, 5, 110, 8, 3, 1700, 1, 0},
    /* floaters: the art hangs in a bigger square, so `tall` is more than the body */
    {AR_EYE, .85f, 92, 300, 6, 110, 0, 3, 1000, 1, 0}, {AR_MAW, .85f, 92, 400, 6, 100, 0, 3, 0, 1, 0},
    {AR_SKULL, .75f, 64, 350, 6, 100, 0, 3, 0, 1, 0}, {AR_GUARD, 1, 64, 1000, 6, 100, 0, 3, 0, 1, 0},
    {AR_ZOMBIE, 1.9f, 48, 250, 6, 100, 0, 3, 0, 1, 0}, {AR_SERPENT, 2.1f, 92, 350, 6, 100, 0, 3, 0, 1, 0},
    {AR_BOSS, 1.75f, 480, 5000, 6, 100, 0, 3, 0, 1, 0}};   /* lie_ms: the body stays this long, from the shot. reel: it flinches before it falls. bob: metres it floats up and down */
enum { FIRE_MS = 140, HURT_MS = 110, BITE_EVERY = 3200, BITE_MS = 170, RAISE_MS = 300, LOWER_MS = 380, REEL_MS = 190, WIND_MS = 380 };   /* REEL_MS: it flinches this long before it falls, so the hits can be seen */
#define MESSY_M 1.4f

/* a dead one falls, lies there a moment, and burns away to nothing */
static uint32_t lie_ms(const ag_monster *m) {   /* until the burning starts */
    const uint32_t a = (uint32_t)((m->messy ? KIND[m->kind].mess_n : KIND[m->kind].die_n) * KIND[m->kind].die_ms) + (KIND[m->kind].reel > 0 ? REEL_MS : 0);
    return a > KIND[m->kind].lie_ms ? a : KIND[m->kind].lie_ms;
}
static uint32_t burn_ms(const ag_monster *m) { return m->kind == AG_MAW ? 620 : 950; }   /* the maw has blown itself to bits already */
static bool bodies;          /* the floaters are bodies made of cubes, and come apart as such */
static bool solid_kind(ag_kind k) { return bodies && k >= AG_EYE; }
static bool boss(const ag_monster *m) { return m->kind == AG_BOSS && m->through; }   /* one you can't fly into dies like any other */
#include "ar_profiles.inc"
static int brink(const ag_monster *m) { return full_hp(m) * (boss(m) ? AG_BOSS_STAGGER : AG_STAGGER); }   /* health times a hundred: below this it staggers */
/* it isn't killed by the first hit, however hard: it staggers, so that he can fly into it. In the full game only the one in the door's hole is like that */
static bool spared(const ar_game *g, const ag_monster *m) { return (!g->sky.on || m->actor == A_SOUL) && m->through && !m->stag_at && m->hp * 100 > brink(m); }
static int go_kind(const ag_monster *m) { return m->kind - AG_EYE; }
static bool dm_on;
static uint32_t dm_gone_ms(const ag_monster *m);
static uint32_t gone_ms(const ag_monster *m) { return dm_on && m->actor ? dm_gone_ms(m) : m->gibbed ? 0 : solid_kind(m->kind) ? AG_BURN_MS : lie_ms(m) + burn_ms(m); }
static int picture(const ag_monster *m, uint32_t ms) {
    const int dn = KIND[m->kind].die_n, mn = KIND[m->kind].mess_n, bn = KIND[m->kind].bite_n;
    if (!m->alive) {
        const uint32_t s = ms - m->dead_at, reel = KIND[m->kind].reel > 0 ? REEL_MS : 0;
        if (solid_kind(m->kind)) return 4;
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
void ag_size(ar_game *g, int i, float scale) { g->m[i].mu = g->unit * scale, g->m[i].tall = KIND[g->m[i].kind].tall * g->m[i].mu; }
/* the first and the last row of 48 with something in it, as in ar_share.c; and how many times bigger it has to be to look alive beside a man. up: it floats */
static const struct { uint8_t top, low; float life; bool up; } BODY[AG_KINDS] = {{0, 47, 4.8f, false}, {13, 46, 2.6f, true}, {13, 45, 2.6f, true}, {4, 43, 1.4f, true}, {3, 45, 1.95f, false}, {3, 47, 1, false}, {3, 47, 1, false}, {2, 46, 1.15f, false}};
void ag_spot(ar_game *g, int i, int spot, float free) {
    ag_monster *m = &g->m[i];
    m->spot = (uint8_t)spot, m->free = free;
    for (int k = 0; k < 3; k++) m->floor[k] = m->home[k] + g->up[k] * m->tall * .5f;   /* level with the sheets, until ag_life knows of a floor */
}
void ag_life(ar_game *g, int i, float under) {   /* under: from the markers down to the floor, in metres */
    ag_monster *m = &g->m[i];
    if (under > 0) {
        m->life = under;
        for (int k = 0; k < 3; k++) m->floor[k] = m->home[k];
    }
    ag_size(g, i, BODY[m->kind].life);
    const float row = m->tall / 48, top = (m->life - .16f) * g->unit;   /* its head stays clear of the sheets */
    const float hang = fminf(top, (m->kind == AG_SKULL ? 1.95f : 2.1f) * g->unit) - row * (float)(48 - BODY[m->kind].top), stand = -row * (float)(47 - BODY[m->kind].low);
    for (int k = 0; k < 3; k++) m->home[k] = m->floor[k] + g->up[k] * (BODY[m->kind].up ? fmaxf(hang, 0) : stand);
}
/* where it is: always on its spot. They used to come at you and sidestep, up to 70 cm, and that looked like bad tracking and took them across their own marker */
static float vox_stands(const ar_game *g, int i);
static void where(const ar_game *g, int i, uint32_t ms, float X[3]) {
    (void)ms;
    memcpy(X, g->m[i].home, 12);
    const float out = vox_stands(g, i);   /* one with depth stands in front of his wall, not in it */
    if (out <= 0) return;
    const float *a = g->m[i].side, *u = g->up;
    X[0] += (a[1] * u[2] - a[2] * u[1]) * out, X[1] += (a[2] * u[0] - a[0] * u[2]) * out, X[2] += (a[0] * u[1] - a[1] * u[0]) * out;
}
static void say_by(ar_game *g, ag_event e, int who) {
    if (g->nev < AG_EVENTS) g->ev_who[g->nev] = (uint8_t)who, g->ev[g->nev++] = e;
}
static void say(ar_game *g, ag_event e) { say_by(g, e, 0); }
/* the floaters have depth: how far out every pixel of their art is, and how it catches the light, beside the art itself */
#define OUT_M (dm_on ? .085f : .18f)  /* how thick they are, in body heights: enough to see that they aren't flat */
#define GAP_M 0.02f
static uint8_t DEEP[sizeof AR_ART], LIT[sizeof AR_ART];
#define LEVELS 7             /* cubes deep, at the most: that makes them as deep as they are wide */
static void make_bodies(void) {
    for (int k = AG_EYE; k < AG_KINDS; k++) {
        const ad_sprite *s = KIND[k].art;
        for (int i = 0; i < (int)(sizeof AR_EYE / sizeof *AR_EYE); i++) {
            const ad_art *big = &s[i].tier[s[i].tiers - 1];
            const size_t at = (size_t)(big->px - AR_ART);
            ad_make_body(big, s[i].pal, (float)big->n * .24f, DEEP + at, LIT + at);
            for (int t = 0; t < s[i].tiers - 1; t++) {
                const size_t o = (size_t)(s[i].tier[t].px - AR_ART);
                ad_half_body(big, &s[i].tier[t], DEEP + at, LIT + at, DEEP + o, LIT + o);
                ad_cubes(s[i].tier[t].n, LEVELS * s[i].tier[t].n / 24, DEEP + o, LIT + o);
            }
        }
    }
    bodies = true;
}
enum { SMALL = 1 };          /* the floaters' art comes in 24, 48 and 96 pixels; the second one is the cubes */
#include "ar_models.inc"
#include "ar_vox.inc"
/* Without a Doom file only the free monsters can be drawn. Each of the cast then borrows the one that suits it best, as tall as the one
 * before it and with its feet in the same place. */
static void look(ar_game *g,int i) {
    static const uint8_t as[A_ITEMS]={
        [A_CACO]=AG_MAW,[A_SOUL]=AG_SKULL,[A_SHOT]=AG_ZOMBIE,[A_ZOMBIE]=AG_ZOMBIE,[A_HEAVY]=AG_ZOMBIE,[A_SS]=AG_ZOMBIE,
        [A_IMP]=AG_IMP,[A_KNIGHT]=AG_IMP,[A_BARON]=AG_IMP,[A_REVENANT]=AG_IMP,[A_VILE]=AG_SKULL,[A_ARACH]=AG_EYE,
        [A_DEMON]=AG_GUARD,[A_MANCUBUS]=AG_GUARD,[A_CYBER]=AG_GUARD
    };
    ag_monster *m=&g->m[i];
    if(dm_on) { dm_cast(m),dm_place(g,i),m->hp=full_hp(m); return; }
    if(m->actor<=0 || m->actor>=A_ITEMS || !as[m->actor] || as[m->actor]==m->kind) return;
    const int was=m->kind,now=as[m->actor];
    m->kind=(ag_kind)now;
    if(m->life>0) {ag_life(g,i,0);return;}
    const float row=m->tall/48,to=row*(BODY[was].low-BODY[was].top+1)/(BODY[now].low-BODY[now].top+1);
    ag_size(g,i,to*48/KIND[now].tall/g->unit);
    for(int k=0;k<3;k++) m->home[k]+=g->up[k]*(row*(47-BODY[was].low)-to*(47-BODY[now].low));
}
void ag_looks(ar_game *g) {
    for(int i=0;i<g->n;i++) if(!g->sky.on || i!=g->sky.roof || dm_on) look(g,i);
}
void ag_room(ar_game *g, int wall, float free) {
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (m->wall != wall || m->free <= 0 || fabsf(m->free - free) < .03f) continue;
        m->free = free;
        if (dm_on && m->actor) dm_place(g, i);
    }
}
static ad_body body_of(const ad_sprite *s, const ag_monster *m, uint32_t ms) {
    (void)m, (void)ms;
    const size_t at = (size_t)(s->tier[SMALL].px - AR_ART);
    const ad_art *fine = &s->tier[SMALL + 1];   /* the next finer size of the sprite: two pixels to a cube, each way */
    return (ad_body){&s->tier[SMALL], s->pal, DEEP + at, LIT + at, fine->px, NULL, fine->n / s->tier[SMALL].n, 1};
}
static go_wounds WOUND[AG_MAX];
static void make_pics(void);
static void load_new(FILE *f);
bool ag_art_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char id[4];
    uint32_t h[2], sum = 0;
    const bool ok = fread(id, 1, 4, f) == 4 && !memcmp(id, "FRA1", 4) && fread(h, 4, 2, f) == 2 && h[0] == sizeof AR_ART && fread(AR_ART, 1, sizeof AR_ART, f) == sizeof AR_ART;
    for (size_t i = 0; ok && i < sizeof AR_ART; i++) sum += AR_ART[i];
    bool rest = ok && sum == h[1] && fread(h, 4, 2, f) == 2 && h[0] == AR_REST_BYTES;   /* the guns, and the centipede */
    sum = 0;
    for (size_t k = 0; rest && k < sizeof AR_REST / sizeof *AR_REST; k++) {
        const uint8_t *b = AR_REST[k].to;
        rest = fread(AR_REST[k].to, 1, AR_REST[k].n, f) == AR_REST[k].n;
        for (uint32_t i = 0; rest && i < AR_REST[k].n; i++) sum += b[i];
    }
    static uint8_t gore[8 + 2 * GO_KINDS * GO_N * GO_N];
    const bool meat = rest && sum == h[1] && fread(gore, 1, sizeof gore, f) == sizeof gore && go_load(gore, sizeof gore);
    if (meat) load_new(f);
    fclose(f);
    if (meat) return make_bodies(), make_pics(), true;
    memset(AR_ART, 0, sizeof AR_ART);
    return false;
}
/* The guns, at the size they are drawn: one of Doom's pixels is one and a half of ours, so each is worked out once, at the start, and then only copied */
typedef struct { uint32_t *px; int w, h, x, y; } ag_pic;    /* x, y: from the gun's own middle, bottom edge */
enum { P_SG = 0, P_GAT_A = 15, P_GAT_B, P_GATF_A, P_GATF_B, P_RL, P_SS = P_RL + 6, P_PL = P_SS + 10, P_BFG = P_PL + 4, P_ZAP = P_BFG + 4, P_RAIL, P_SAW, P_N = P_SAW + 4 };
#define GZ 1.5f
static ag_pic PIC[P_N];
static ag_pic scaled(const uint32_t *px, int w, int h, int x, int y) {
    ag_pic o = {NULL, 0, 0, (int)floorf((float)x * GZ), (int)floorf((float)y * GZ)};
    o.w = (int)ceilf((float)(x + w) * GZ) - o.x, o.h = (int)ceilf((float)(y + h) * GZ) - o.y;
    if (!(o.px = calloc((size_t)(o.w * o.h), 4))) return o.w = o.h = 0, o;
    for (int v = 0; v < o.h; v++)
        for (int u = 0; u < o.w; u++) {   /* the average of what is under it */
            const float x0 = (float)(o.x + u) / GZ - (float)x, y0 = (float)(o.y + v) / GZ - (float)y;
            float sum[4] = {0};
            for (int j = (int)floorf(y0); (float)j < y0 + 1 / GZ - 1e-3f; j++)
                for (int i = (int)floorf(x0); (float)i < x0 + 1 / GZ - 1e-3f; i++) {
                    const float a = (fminf((float)i + 1, x0 + 1 / GZ) - fmaxf((float)i, x0)) * (fminf((float)j + 1, y0 + 1 / GZ) - fmaxf((float)j, y0)) * GZ * GZ;
                    if (i < 0 || j < 0 || i >= w || j >= h || !px[j * w + i]) continue;
                    const uint32_t c = px[j * w + i];
                    sum[0] += a, sum[1] += a * (float)(c >> 16 & 255), sum[2] += a * (float)(c >> 8 & 255), sum[3] += a * (float)(c & 255);
                }
            if (sum[0] < .5f) continue;
            uint32_t r = (uint32_t)(sum[1] / sum[0]), g = (uint32_t)(sum[2] / sum[0]), b = (uint32_t)(sum[3] / sum[0]);
            if (r - 0x74u < 0x17u && g - 0x74u < 0x17u && b - 0x74u < 0x17u) r = g = b = 0x70;   /* the see-through grey */
            o.px[v * o.w + u] = 0xff000000u | r << 16 | g << 8 | b;
        }
    return o;
}
/* the newer guns' pictures (guns.py), as they come off the card. The first 20 are guns and are drawn like the others; then the cells and what flies */
enum { N_CELLS = 20, N_BOLT, N_PLX = N_BOLT + 2, N_BALL = N_PLX + 5, N_BOOM = N_BALL + 2, N_LIGHT = N_BOOM + 6, N_PICS };   /* the last is lightning: how strong it is stands in the top byte */
static struct { int16_t w, h, x, y; } NEWP[N_PICS];
static const uint32_t *NEWPX[N_PICS];
static void load_new(FILE *f) {
    static uint32_t *all;
    char id[4];
    uint32_t n = 0, h[2], sum = 0, at = 0;
    if (all) return;
    if (fread(id, 1, 4, f) != 4 || memcmp(id, "FRG2", 4) || fread(&n, 4, 1, f) != 1 || n != N_PICS || fread(NEWP, sizeof *NEWP, N_PICS, f) != N_PICS || fread(h, 4, 2, f) != 2 || h[0] > 400000) return;
    if (!(all = malloc(h[0] * 4))) return;
    bool ok = fread(all, 4, h[0], f) == h[0];
    for (size_t i = 0; ok && i < h[0] * 4; i++) sum += ((uint8_t *)all)[i];
    for (int i = 0; i < N_PICS; i++) {
        const int w=NEWP[i].w, height=NEWP[i].h;
        if(w<=0 || height<=0 || (uint32_t)(w*height)>h[0]-at) { ok=false; break; }
        at+=(uint32_t)(w*height);
    }
    if (!ok || sum != h[1] || at != h[0]) { free(all), all = NULL; return; }
    at = 0;
    for (int i = 0; i < N_PICS; i++) NEWPX[i] = all + at, at += (uint32_t)(NEWP[i].w * NEWP[i].h);
}
static const uint32_t *solid_pal(void);
#include "saw.inc"
static void free_saw(void) {
    for (int i = 0; i < 4; i++) free(PIC[P_SAW + i].px), PIC[P_SAW + i] = scaled(sawframe[i].px, sawframe[i].w, sawframe[i].h, sawframe[i].x, sawframe[i].y);
}
#include "ar_doom_art.inc"
static void make_pics(void) {
    static uint32_t t[128 * 128];
    for (int i = 0; i < P_N; i++) free(PIC[i].px), PIC[i].px = NULL;
    for (int i = 0; i < 15; i++) {
        const ar_piece *a = &AR_SHOTGUN[i];
        const bool gun = i < 6;   /* the rest are thrown about: they have no place of their own */
        for (int k = 0; k < a->w * a->h; k++) t[k] = a->px[k] ? solid_pal()[a->px[k]] : 0;
        PIC[P_SG + i] = scaled(t, a->w, a->h, gun ? a->x : 0, gun ? a->y : 0);
    }
    const ar_pic *g[4] = {&AR_GAT_A, &AR_GAT_B, &AR_GATF_A, &AR_GATF_B};
    for (int i = 0; i < 4; i++) PIC[P_GAT_A + i] = scaled(g[i]->px, g[i]->w, g[i]->h, g[i]->x, g[i]->y);
    /* the fire at the muzzle: red hot instead of yellow (8.3). What was white stays the brightest, so it still lights up */
    static const uint8_t HOT[] = {P_SG + 4, P_SG + 5, P_GATF_A, P_GATF_B, P_RL + RL_F0, P_RL + RL_F0 + 1, P_RL + RL_F0 + 2, P_RL + RL_F0 + 3};
    for (int i = 0; i < 6; i++) {
        const ar_cpic *a = &AR_RL[i];
        for (int k = 0; k < a->w * a->h; k++) t[k] = AR_RL_PAL[AR_ART[a->at + k]];
        PIC[P_RL + i] = scaled(t, a->w, a->h, a->x, a->y);
    }
    for (int i = 0; i < N_CELLS - 2 && NEWPX[i]; i++) PIC[P_SS + i] = scaled(NEWPX[i], NEWP[i].w, NEWP[i].h, NEWP[i].x, NEWP[i].y);
    free_saw();
    for (unsigned i = 0; i < sizeof HOT; i++) {
        const ag_pic *a = &PIC[HOT[i]];
        for (int k = 0; k < a->w * a->h; k++) {
            const uint32_t c = a->px[k], r = c >> 16 & 255, g2 = c >> 8 & 255, b2 = c & 255;
            if (!c || r < b2 + 24) continue;   /* smoke and steel stay as they are */
            const uint32_t l = (r * 2 + g2 + b2) / 4, R = r < 200 ? r + (255 - r) / 3 : 255, G = l > 170 ? (l - 170) * 2 : 10 + l / 12, B = l > 200 ? (l - 200) * 2 : 8 + l / 16;
            a->px[k] = 0xff000000u | R << 16 | (G > 190 ? 190 : G) << 8 | (B > 130 ? 130 : B);
        }
    }
}
static ad_box put(const ad_plane *p, int which, int x, int y) {
    const ag_pic *a = &PIC[which];
    x += a->x, y += a->y;
    const ad_box c = p->clip, b = {x < c.x0 ? c.x0 : x, y < c.y0 ? c.y0 : y, x + a->w > c.x1 ? c.x1 : x + a->w, y + a->h > c.y1 ? c.y1 : y + a->h};
    if (b.x1 <= b.x0 || b.y1 <= b.y0 || !a->px) return (ad_box){0, 0, 0, 0};
    for (int v = b.y0; v < b.y1; v++) {
        const uint32_t *from = a->px + (v - y) * a->w - x;
        uint32_t *to = p->px + v * p->stride;
        for (int u = b.x0; u < b.x1; u++) to[u] = from[u] ? from[u] : to[u];
    }
    return b;
}
static uint32_t dice(ar_game *g) {
    g->rng ^= g->rng << 13, g->rng ^= g->rng >> 17, g->rng ^= g->rng << 5;
    return g->rng >> 8;
}
/* ---- loose cubes: bits of monster, fire, blood. They fly about in the wall's own world, fall, and bounce off the wall ---- */
#define BITS 420
enum { BIT_GIB, BIT_FIRE, BIT_BLOOD, BIT_EMBER, BIT_STAIN };   /* STAIN: blood that has hit the wall, and runs down it */
typedef struct { float p[3], v[3], size; uint32_t c, at; uint16_t life; uint8_t kind; bool on; int16_t mon; } bit_t;   /* mon: whose wall it bounces off, -1 = none */
static bit_t BIT[BITS];
/* what a rocket leaves of a monster: three big lumps of it, each a solid thing made of cubes, tumbling */
#define CHUNKS 6
#define LUMP_MAX 420
typedef struct { int n; float cell; struct { int8_t p[3], n[3]; uint8_t when; uint32_t c; } q[LUMP_MAX]; } lump_t;   /* only the cubes on its outside. n: which way they face */
typedef struct { bool on; int16_t mon; float p[3], v[3], R[9], spin[3]; uint32_t at, drip; lump_t l; } chunk_t;
static chunk_t CHUNK[CHUNKS];
static const int LOAD[AG_POOLS] = {AG_SHELLS, AG_BULLETS, AG_ROCKETS, AG_CELLS};
const uint8_t AG_ORDER[AG_WEAPONS] = {AG_SAW, AG_SHOTGUN, AG_SUPER, AG_MINIGUN, AG_ROCKET, AG_PLASMA, AG_BFG};
const uint8_t AG_PLACE[AG_DIAL] = {AG_SAW, AG_SHOTGUN, AG_SUPER, AG_MINIGUN, AG_ROCKET, AG_PLASMA, AG_PLASMA, AG_BFG, AG_BFG};
const char *const AG_NAME[AG_WEAPONS] = {"SHOTGUN", "CHAINGUN", "ROCKET LAUNCHER", "SUPER SHOTGUN", "PLASMA RIFLE", "BFG 9000", "CHAINSAW"};
/* what it eats and how much of it a shot, ms from shot to shot, ms before it can be put away. keeps: it goes on for as long as the trigger is down */
static const struct { uint8_t pool, cost; uint16_t every, busy; bool keeps; } GUN[AG_WEAPONS] = {
    {AG_SHELL, 1, AG_GUN_MS, 440, false}, {AG_BULLET, 1, AG_GAT_MS, AG_GAT_MS, true}, {AG_RKT, 1, AG_ROCKET_MS, AG_GAT_MS, false}, {AG_SHELL, 2, 1400, 420, false},
    {AG_CELL, 1, 100, 100, true}, {AG_CELL, 40, 2000, 1100, false}, {AG_SHELL,0,0,0,true}};
static bool owns(const ar_game *g, int w) {
    if ((unsigned)w>=AG_WEAPONS) return false;
    if (!g->sky.on) return w!=AG_SAW;
    for (int i = 0; i < g->sky.unlocked; i++) if (AG_ORDER[i] == w) return true;
    return false;
}
void ag_select(ar_game *g, int w) {
    if ((unsigned)w >= AG_WEAPONS) return;
    if (g->sky.on) {
        if (g->sky.wheel_set && g->sky.wheel == w) return;
        g->sky.wheel_set = true, g->sky.wheel = w;
        if (!owns(g, w)) {   /* not found yet: the best one below it */
            int k = 0, best = AG_SHOTGUN;
            for (; k < AG_WEAPONS && AG_ORDER[k] != w; k++) if (k && owns(g, AG_ORDER[k])) best = AG_ORDER[k];
            w = best;
        }
    }
    g->next = (ag_weapon)w;
}
/* Spread unlocked slots across the full physical travel. Source switches,
 * a newly collected weapon and a stationary wheel are not scroll events. */
bool ag_scroll(ar_game *g,uint32_t ms,int source,float value) {
    const int count=AG_DIAL;   /* all nine places, had or not: every gun is always at the same place of the wheel, and the quad's lights agree */
    if(!source || !isfinite(value) || !g->sky.on) {
        g->dial.source=0;
        return false;
    }
    value=fmaxf(-1,fminf(value,1));
    const float pos=(value+1)*.5f*count;
    const int slot=pos>=count?count-1:(int)pos;
    if(source!=g->dial.source || count!=g->dial.count) {
        const bool woke=source!=g->dial.source;
        g->dial.source=source; g->dial.count=count;
        g->dial.anchor=value; g->dial.slot=slot;
        /* 9.9.2: the gun is the one the wheel is on from the first moment. MK5-1's lights go by where the wheel is, so a
         * shotgun until the wheel was touched meant the wrong light for every shot until then */
        if(woke) g->sky.wheel_set=false, ag_select(g,AG_PLACE[slot]);
        return false;
    }
    const float margin=.003f*count;   /* the quad has none at all: any more and the two disagree at the edges. The wheel trembles by a third of this */
    bool crossed=pos<g->dial.slot-margin || pos>=g->dial.slot+1+margin;
    if(!crossed && fabsf(value-g->dial.anchor)<.045f) return false;
    if(crossed) g->dial.slot=slot;
    g->dial.anchor=value;
    g->dial.at=ms?ms:1;
    g->dial.moves++;
    g->sky.wheel_set=false;
    ag_select(g,AG_PLACE[g->dial.slot]);
    return true;
}
static void sky_reset(ar_game *g);
static float sky_ammo(const ar_game *g, int *pool);
static void side_of(const ar_game *g, const ag_monster *m, float out[3]);
bool ag_can(const ar_game *g, ag_weapon w) { return owns(g,w) && (g->opt.ammo || g->ammo[GUN[w].pool] >= GUN[w].cost) && (w==AG_SAW || w < AG_SUPER || NEWPX[0]); }
/* all three guns, loaded */
static void new_run(ar_game *g) {
    if (g->sky.on) sky_reset(g);
    memcpy(g->ammo, LOAD, sizeof LOAD), g->down = false;
    g->weapon = g->next, g->hp = 100, g->over_at = 0, g->score = g->kills = 0;
    g->ram_at = g->rams = g->charge_at = 0;
    for (int i = 0; i < AG_BOLTS; i++) g->bolt[i].on = g->splash[i].on = false;
    for (int i = 0; i < AG_BALLS; i++) g->ball[i].on = false;
    for (int i = 0; i < g->n; i++) g->m[i].fire_at = g->m[i].wind_at = g->m[i].drop_at = 0, g->m[i].treat = false;
}
void ag_init(ar_game *g, const ar_lens *l, float ox, float oy, const float up[3], float unit) {
    memset(g, 0, sizeof *g);
    g->lens = *l, g->ox = ox, g->oy = oy, g->unit = unit;
    memcpy(g->up, up, sizeof g->up);
    memset(BIT, 0, sizeof BIT), memset(CHUNK, 0, sizeof CHUNK), memset(WOUND, 0, sizeof WOUND);
    g->rng = 0x6b8b4567u, g->wall = -1;
    g->opt = (ag_options_t){.need = -1, .skill = 1};   /* -1: what the room file says */
    new_run(g);
}
bool ag_add(ar_game *g, ag_kind k, const float feet[3], const float side[3], float wander_m) {
    if (g->n >= AG_MAX || (unsigned)k >= AG_KINDS) return false;
    ag_monster *m = &g->m[g->n++];
    memset(m, 0, sizeof *m);
    m->kind = k, m->hp = KIND[k].hp, m->alive = true, m->wall = -1, m->mu = g->unit, m->tall = KIND[k].tall * g->unit, m->wander = wander_m * g->unit;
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
static void remember(ar_game *g,ad_box b) {
    if(g->nbox<AG_BOXES) g->box[g->nbox++]=b;
    else g->box[AG_BOXES-1]=ad_join(g->box[AG_BOXES-1],b);
}
static void keep(ar_game *g, ad_box b, ad_box *all) {
    if (b.x1 > b.x0) remember(g,b), *all = ad_join(*all, b);
}
/* The minigun: two pictures of the barrels, swapped faster as it spins up and slower as it runs down */
static void block(const ad_plane *p, int x, int y, int w, int h, uint32_t c);
static ad_box fit(const ad_plane *p, ad_box b);
static bool gat_fires(const ar_game *g, uint32_t ms) { return g->last_shot && ms - g->last_shot < AG_GAT_MS && g->spin_at; }
static ad_box draw_gat(ar_game *g, uint32_t ms, const ad_plane *p) {
    const bool fires = gat_fires(g, ms);
    const uint32_t s = ms - g->last_shot, since = ms - g->spun_at;
    const bool turning = g->spun_at && since < 450;
    const int step = fires ? AG_GAT_MS / 2 : since < 40 ? 70 : 90 + (int)since / 3;
    const bool b = turning && (fires ? s >= AG_GAT_MS / 2 : ms / (uint32_t)step & 1);
    const float k = 1 - g->lift;
    const int sway = fires || g->lift < 1 ? 0 : (int)lrintf(sinf((float)ms * .0021f)), jolt = fires ? (s < 45 ? 4 : 2) : 0;
    const int x = (p->clip.x0 + p->clip.x1) / 2 + sway + (fires ? (int)(g->shots % 3) - 1 : 0), y = p->clip.y1 + (int)lrintf(((float)jolt + k * k * 60) * GZ);
    ad_box all = {0, 0, 0, 0};
    keep(g, put(p, b ? P_GAT_B : P_GAT_A, x, y), &all);
    if (fires && s < 60) keep(g, put(p, g->shots & 1 ? P_GATF_A : P_GATF_B, x, y), &all);
    if (!dm_has.gat && (fires || (g->last_shot && s < 300))) {   /* brass */
        ad_box c = {0, 0, 0, 0};
        for (int i = 0; i < 3; i++) {
            const float t = (float)(s + (uint32_t)i * AG_GAT_MS) * .001f;
            if (t > .3f) break;
            const int u = x + 60 + (int)(350 * t) + (int)((g->shots - (uint32_t)i) * 37 % 11), v = p->clip.y1 - 60 - (int)(260 * t - 950 * t * t);
            c=ad_join(c,fd_sprite(p,FD_CLIPA0,u,v,5,8));
        }
        keep(g, c, &all);
    }
    return all;
}
/* The rocket launcher: a kick back, fire round the muzzle, and the next one goes in */
static ad_box draw_launcher(ar_game *g, uint32_t ms, const ad_plane *p) {
    const uint32_t s = g->last_shot ? ms - g->last_shot : 100000;
    const float l = g->lift, k = 1 - l;
    const float back = s < 60 ? 10 : s < 340 ? 10 * (1 - (float)(s - 60) / 280) : s > 560 && s < 860 ? 9 * sinf((float)(s - 560) / 300 * 3.1416f) : 0;
    const int x = (p->clip.x0 + p->clip.x1) / 2 + (l < 1 || s < 900 ? 0 : (int)lrintf(sinf((float)ms * .0021f))), y = p->clip.y1 + (int)lrintf((back + k * k * 66) * GZ);
    ad_box all = {0, 0, 0, 0};
    if (s < 190 && !dm_has.rocket) keep(g, put(p, P_RL + RL_F0 + (int)(s / 48), x, y), &all);
    keep(g, put(p, P_RL + (s < (dm_has.rocket ? 400 : 160) ? RL_KICK : RL_GUN), x, y), &all);
    if (s < 400 && dm_has.rocket) keep(g, put(p, P_RL + RL_F0 + (int)(s < 85 ? 0 : s < 200 ? 1 : s < 300 ? 2 : 3), x, y), &all);
    return all;
}
/* the newer ones. All of them come up, sway and kick the same way */
static ad_box draw_new(ar_game *g, uint32_t ms, const ad_plane *p) {
    const uint32_t s = g->last_shot ? ms - g->last_shot : 100000;
    const float k = 1 - g->lift;
    const int sway = g->lift < 1 || s < 300 ? 0 : (int)lrintf(sinf((float)ms * .0021f));
    int x = (p->clip.x0 + p->clip.x1) / 2 + sway, pic, flash = -1;
    float down = k * k * 80;
    switch (g->weapon) {
    case AG_SUPER: {   /* kick, break it open, two new ones in, shut */
        static const struct { uint16_t until; uint8_t pic; } B[] = {{170, 0}, {330, 1}, {500, 2}, {690, 3}, {860, 4}, {1030, 5}, {1170, 6}, {1290, 7}, {1400, 0}};
        pic = P_SS;
        for (unsigned i = 0; i < sizeof B / sizeof *B; i++)
            if (s < B[i].until) { pic = P_SS + B[i].pic; break; }
        flash = s < 45 ? P_SS + 8 : s < 100 ? P_SS + 9 : -1;
        down += s < 60 ? 16 : s < 170 ? 16 * (1 - (float)(s - 60) / 110) : 0;
        break;
    }
    case AG_PLASMA:
        pic = s >= 130 && s < 480 ? P_PL + 1 : P_PL;   /* it cools off */
        flash = s < 60 ? P_PL + 2 + (int)(g->shots & 1) : -1, down += s < 60 ? 2 : 0;
        break;
    default:
        pic = P_BFG;
        if (g->charge_at) {
            const uint32_t c = ms - g->charge_at;
            pic = P_BFG + 1, flash = c > 380 && (c > 650 || c / 50 & 1) ? P_BFG + 2 + (c > 650) : -1, x += c > 300 ? (int)(ms / 17 * 7 % 3) - 1 : 0;
        } else if (s < AG_CHARGE_MS + 330) down += 22 * (1 - (float)(s - AG_CHARGE_MS) / 330);
    }
    const int y = p->clip.y1 + (int)lrintf(down * GZ);
    ad_box all = {0, 0, 0, 0};
    if (flash >= 0 && g->weapon == AG_SUPER && !dm_has.super) keep(g, put(p, flash, x, y), &all);
    keep(g, put(p, pic, x, y), &all);
    if (flash >= 0 && (g->weapon != AG_SUPER || dm_has.super)) keep(g, put(p, flash, x, y), &all);   /* those are the whole gun again, lit up */
    return all;
}
static ad_box sky_saw(const ar_game *g, uint32_t ms, const ad_plane *p);
static bool sawing(const ar_game *g, uint32_t ms);
static ad_box draw_gun(ar_game *g, uint32_t ms, const ad_plane *p) {
    if (g->sky.rage_at || g->weapon==AG_SAW || sawing(g,ms)) {
        ad_box b = sky_saw(g,ms,p), used = {0};
        keep(g,b,&used);
        return used;
    }
    if (g->weapon >= AG_SUPER) return draw_new(g, ms, p);
    if (g->weapon == AG_MINIGUN) return draw_gat(g, ms, p);
    if (g->weapon == AG_ROCKET) return draw_launcher(g, ms, p);
    const int mx = (p->clip.x0 + p->clip.x1) / 2, by = p->clip.y1;
    const uint32_t s = g->last_shot ? ms - g->last_shot : 100000;
    beat b = {0, 0, -1, 0, 0};
    static const beat REAL[] = {{50, 0, 4, 0, 7}, {115, 0, 4, 0, 3}, {200, 0, 5, 0, 1}, {330, 1, -1, 0, 0}, {450, 2, -1, 0, 0}, {580, 3, -1, 0, 0}, {700, 2, -1, 0, 0}, {830, 1, -1, 0, 0}};   /* Doom's own: A, B C D C B, A */
    const beat *B = dm_has.shotgun ? REAL : BEAT;
    for (unsigned i = 0; i < (dm_has.shotgun ? sizeof REAL : sizeof BEAT) / sizeof *BEAT; i++)
        if (s < B[i].until) { b = B[i]; break; }
    /* coming up it swings a touch past its place and settles; going down it just drops away */
    const float l = g->lift, k = 1 - l, up = l >= 1 ? 0 : k * k * (1 - 1.2f * l) * 74;
    const int sway = l < 1 ? 0 : (int)lrintf(sinf((float)ms * .0021f)), x = mx + (int)lrintf((float)b.x * GZ) + sway, y = by + (int)lrintf(((float)b.y + up) * GZ);
    ad_box all = {0, 0, 0, 0};
    if (b.flash >= 0 && !dm_has.shotgun) keep(g, put(p, P_SG + b.flash, x, y), &all);
    keep(g, put(p, P_SG + b.pic, x, y), &all);
    if (dm_has.shotgun) {
        if (b.flash >= 0) keep(g, put(p, P_SG + b.flash, x, y), &all);
        return all;
    }
    if (s >= 90 && s < 440) {   /* smoke off the muzzle */
        keep(g,fd_sprite(p,FD_PUFFA0+(s-90)/120,mx-16,by-94-(s-90)/16,18,18),&all);
    }
    if(s>=440 && s<900) {
        float t=(s-440)*.001f;
        keep(g,fd_sprite(p,FD_SHELA0,mx+15+(int)(310*t),by-95-(int)(280*t-875*t*t),12,9),&all);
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
static bool is_card(const ag_monster *m) { return dm_on && m->actor; }
static bool dm_hit(const ag_monster *m, const ad_flat *f, float x, float y, uint32_t ms, int near_, float *u, float *v);
static int blast(ar_game *g, ag_monster *m, uint32_t *off, const ad_sprite *s, const ad_spot *a, const ad_flat *f, const ad_solid *so, float x, float y, uint32_t ms, int n, float wide) {
    const ad_body body = so->near.ok ? body_of(s, m, ms) : (ad_body){0};
    const float ux = a->hx - a->fx, uy = a->hy - a->fy, q = 1 / (ux * ux + uy * uy);
    uint32_t r = (g->shots * 2654435761u ^ ms) | 1;
    int hits = 0;
    for (int i = 0; i < n; i++) {
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        const float t = (float)i * 2.4f + (float)(r & 255) * (n > 1 ? .003f : .0246f), d = n > 1 ? (i ? 6 + wide * sqrtf((float)i / 9) * (.75f + (float)(r >> 8 & 255) * .001f) : 0) : wide * (float)(r >> 8 & 255) / 255;
        const float px = x + cosf(t) * d, py = y + sinf(t) * d * .8f;
        float u, v;
        if (f->ok) {
            if (is_card(m)) {
                if (!dm_hit(m, f, px, py, ms, 1, &u, &v)) continue;
            } else if (so->near.ok) {
                if (!ad_hit_solid(&body, so, px, py, &u, &v)) continue;
            } else {
                if (!ad_hit_flat(s, f, px, py)) continue;
                ad_flat_map(f->to, px, py, &u, &v);
            }
            const float across = u, down = v;
            m->last_hit[0] = u, m->last_hit[1] = v;
            if (so->near.ok) {
                const int z = go_hit(&WOUND[m - g->m], go_kind(m), u, v, n > 1 ? .062f : .078f, n > 1 ? 74 : 125, r);
                if (z) *off |= 1u << z;
                m->last_hit[0] = u, m->last_hit[1] = v;
                m->lean_v += (u - .5f) * (n > 1 ? 1.7f : 5), m->squash_v += n > 1 ? .33f : .7f;
            }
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
static bool vox_to(const ag_monster *m, uint32_t ms, float u, float w, float *x, float *y);
static ad_box draw_hits(const ad_plane *p, const ag_monster *m, const ad_spot *a, const ad_flat *q, const ad_body *body, const ad_solid *so, uint32_t ms, ad_box b) {
    enum { STEP = 165 };
    const float ux = a->hx - a->fx, uy = a->hy - a->fy;
    float z = a->size * .0215f;
    z = z < .9f ? .9f : z > 5.5f ? 5.5f : z;
    for (int i = 0; i < m->nhit && i < 24; i++) {
        const int32_t s = (int32_t)(ms - m->hit_ms[i]);
        if (dm_has.blood) {
            const int k = s / 115;
            if (s < 0 || k > 2) continue;
            float x = a->fx + ux * m->hit[i][0] - uy * m->hit[i][1], y = a->fy + uy * m->hit[i][0] + ux * m->hit[i][1];
            if (so) ad_solid_at(body, so, m->hit[i][0], m->hit[i][1], &x, &y);
            else if (is_card(m) && vox_to(m, ms, m->hit[i][0], m->hit[i][1], &x, &y)) (void)0;
            else if (q->ok) ad_flat_map(q->from, m->hit[i][0], m->hit[i][1], &x, &y);
            const float zoom = fmaxf(.6f, fminf(4, a->size / 60));
            const int w = (int)((float)fd_img[FD_BLUD + k].w * zoom) + 1, h = (int)((float)fd_img[FD_BLUD + k].h * zoom) + 1;
            b = ad_join(b, fd_blit(p, FD_BLUD + k, (int)x - w / 2, (int)(y + (float)s * .02f) - h / 2, w, h, 0));
            continue;
        }
        if (s < 0 || s >= (so ? 75 : 4 * STEP)) continue;   /* on a body made of cubes only the splash: what is left of the shot is the hole it made */
        const ar_piece *c = &AR_SHOTGUN[15 + s / STEP];
        const float u = m->hit[i][0], v = m->hit[i][1];
        float x = a->fx + ux * u - uy * v, y = a->fy + uy * u + ux * v;
        if (so) ad_solid_at(body, so, u, v, &x, &y);
        else if (q->ok) ad_flat_map(q->from, u, v, &x, &y);
        b = ad_join(b, stain(p, c, x + (float)c->x * z, y + ((float)c->y + (float)(s / 60) * .5f) * z, z));
    }
    return b;
}
/* ---- shells ---- */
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
static int text_w(const char *t,int k) { return fd_width(t,k); }
static ad_box text(const ad_plane *p,const char *t,int x,int y,int k,uint32_t c) {
    fd_write(p,t,x,y,k,c);
    return fit(p,(ad_box){x,y,x+fd_width(t,k)+1,y+7*k+1});
}
/* 11.3: every word is along the foot of the picture, between the windows (fr0g, 29 Dec: "the text goes at the bottom of the screen, not the top") */
#define WORDS_Y(p) ((p)->clip.y1 - 21)
/* the windows leave this much between them. Longer than that goes above them */
static int words_y(const ad_plane *p, const char *t) { return WORDS_Y(p) - (text_w(t, 2) > 226 ? 31 : 0); }
ad_box ag_notice(const ad_plane *p, const char *top, const char *under) {
    const int mid = (p->clip.x0 + p->clip.x1) / 2;
    const ad_box a = text(p, top, mid - text_w(top, 2) / 2, under[0] ? WORDS_Y(p) - 22 : WORDS_Y(p), 2, 0xff9bee42u);
    return under[0] ? ad_join(a, text(p, under, mid - text_w(under, 2) / 2, WORDS_Y(p), 2, 0xffffffffu)) : a;
}
static void draw_ammo(ar_game *g,uint32_t ms,const ad_plane *p,ad_box *all) {
    int x=p->clip.x1-104,y=p->clip.y1-50+(int)((1-g->lift)*55);
    int w=g->sky.rage_at?AG_SAW:g->weapon;
    char a[16];
    snprintf(a,sizeof a,"%d",g->ammo[GUN[w].pool]);
    ad_box b=fd_blit(p,FD_AMMOWELL,x,y,98,44,0);
    if(w==AG_SAW) fd_sprite(p,FD_CSAWA0,x+49,y+17,60,26);
    else text(p,a,x+49-text_w(a,3)/2,y+5,3,0xffffbc78u);
    keep(g,g->hud_box[0]=b,all);
    if(!g->hostile) return;
    x=p->clip.x0+6;
    b=fd_blit(p,FD_HEALTHWELL,x,y,98,44,0);
    (void)ms;
    snprintf(a,sizeof a,"%d",g->hp>0?g->hp:0);
    text(p,a,x+49-text_w(a,3)/2,y+5,3,0xffffbc78u);
    keep(g,g->hud_box[2]=b,all);
}
static bool wall_thing(ar_game *g, const ag_monster *m, int what, int arg, bool box, const float X[3], const ar_se3 *pose, const ad_plane *p, uint32_t ms, ad_box *b);
#include "ar_sky.inc"
static void draw_words(ar_game *g, uint32_t ms, const ad_plane *p, ad_box *all) {
    if (g->sky.on) sky_hud(g, ms, p, all);
    const int mid = (p->clip.x0 + p->clip.x1) / 2;
    ad_box b = {0, 0, 0, 0};
    if (g->took_at && ms - g->took_at < 150 && !g->down) {   /* the thing itself: into your hands, in no time */
        const float t = (float)(ms - g->took_at) / 150;
        keep(g, thing(p, g->took, g->took_arg, true, g->took_xy[0] + ((float)mid - g->took_xy[0]) * t, g->took_xy[1] + ((float)p->clip.y1 - 20 - g->took_xy[1]) * t * t, g->took_metre * (1 + .5f * t), ms), all);
    }
    if (g->got_at && ms - g->got_at < AG_GOT_MS && !g->down) {   /* what he has just picked up: there in the same picture as the light and the sound, big for a moment */
        const uint32_t t = ms - g->got_at;
        b = text(p, g->got, mid - text_w(g->got, 2) / 2, words_y(p, g->got), 2, t < 200 ? 0xfffffbe0u : t < 1300 ? 0xffffd23fu : 0xffb08a20u);
    }
    else if (g->over_at && (g->lift > 0 || g->down)) {
        const char *w = g->down ? "YOU DIED" : "OUT OF AMMO";
        b = text(p, w, mid - text_w(w, 3) / 2, WORDS_Y(p) - 62, 3, 0xffff3b30u);
        if (ms - g->over_at >= 1500) b = ad_join(b, text(p, "PULL TRIGGER TO TRY AGAIN", mid - text_w("PULL TRIGGER TO TRY AGAIN", 2) / 2, WORDS_Y(p) - 31, 2, 0xffffffffu));
    }
    if (g->flip_at && !g->cowl && ms - g->flip_at < 1600 && g->lift > 0 && !g->down) {   /* which one you have picked. The bar says so too, and there it isn't in front of anything */
        const char *w = AG_NAME[g->next];
        const ad_box t = text(p, w, mid - text_w(w, 2) / 2, WORDS_Y(p) - 22, 2, ag_can(g, g->next) ? 0xffffbf39u : 0xffff5048u);
        if (b.x1 > b.x0) keep(g, t, all);
        else b = t;
    }
    g->hud_box[1] = b, keep(g, b, all);
    if (!g->hostile || g->down || g->hp >= AG_LOW_HP || g->opt.god) return;
    /* nearly dead: this stays, gun or no gun, until there is some health again */
    const char *w = "LOW HEALTH";
    const bool lit = ms % 700 < 450;
    const int tw = text_w(w, 2), x = mid - tw / 2, y = WORDS_Y(p) - (g->got_at && ms - g->got_at < AG_GOT_MS ? 22 : 0);
    b = text(p, w, x, y, 2, lit ? 0xffff5048u : 0xffa3181fu);
    keep(g, g->hud_box[3] = b, all);
}
/* how bright the gun's own fire is right now, 0 to 3: from the same times as the pictures of it above */
int ag_light(const ar_game *g, uint32_t ms) {
    if (!g->last_shot || g->lift <= 0) return 0;
    const uint32_t s = ms - g->last_shot;
    if (g->weapon == AG_MINIGUN) return !gat_fires(g, ms) ? 0 : s < 60 ? 3 - (int)(g->shots & 1) : 1;
    if (g->charge_at) return 1 + (int)((ms - g->charge_at) * 2 / AG_CHARGE_MS);
    if (g->weapon == AG_PLASMA) return s < 60 ? 2 : 0;
    if (g->weapon == AG_ROCKET) return s < 96 ? 3 : s < 144 ? 2 : s < 190 ? 1 : 0;
    return s < 45 ? 3 : s < 90 ? 2 : s < 130 ? 1 : 0;
}
/* 11.3: and he feels it: the whole picture goes red for a moment, from the edges in, more for a rocket than for a bullet. 0 to 255 */
int ag_hurt(const ar_game *g, uint32_t ms) {
    const uint32_t h = ms - g->hurt_at, len = g->down ? 1100 : AG_HURT_MS;
    if (!g->hurt_at || h >= len) return 0;
    const float left = 1 - (float)h / (float)len, hard = fminf(1, .55f + (float)g->hurt * .015f);
    return (int)(255 * hard * left * left * fminf(1, .5f + (float)h / 50));   /* up within two pictures, then it drains away */
}
/* 10.9: nothing lies over the picture any more. The bar says it: the health lights up red when he is hit, and what he has picked up lights up gold. 0 to 4 */
int ag_lit(const ar_game *g, uint32_t ms, bool health) {
    const uint32_t s = ms - g->got_at, h = ms - g->hurt_at;
    if (health && g->hurt_at && h < AG_HURT_MS) return -4 + (int)(h * 4 / AG_HURT_MS);   /* less than 0: red */
    if (!g->got_at || s >= AG_FLASH_MS || (g->took == GIFT_HEALTH) != health) return 0;
    return 4 - (int)(s * 4 / AG_FLASH_MS);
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
static float from_me(const ar_game *g, int wall, const float X[3], uint32_t ms);
static void take(ar_game *g, int what, int arg, bool full, uint32_t ms);
static void drop_out(ag_monster *m) { m->drop_at = m->drop_seen = 0, m->item = 0, m->treat = false; }
/* what they have left behind. It stays where it is until he has it, or until he has been somewhere else for a while */
static void drops_step(ar_game *g, uint32_t ms) {
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (!m->drop_at) continue;
        if (m->actor) {
            const uint32_t last = m->drop_seen ? m->drop_seen : m->drop_at;
            if (ms - m->drop_at >= (m->item == GIFT_GUN ? AG_GUN_MS_LEFT : AG_PICKUP_MS) && ms - last > 4000) { g->expired++, drop_out(m); continue; }
        } else if (m->drop_seen || !m->treat ? ms - (m->drop_seen ? m->drop_seen : m->drop_at) > AG_LEFT_MS + (m->drop_seen ? 0 : DROP_MS) : ms - m->drop_at > AG_TREAT_MS) {
            if (m->treat && m->drop_seen) m->dead_at = ms;
            drop_out(m), m->plain = true;
            continue;
        }
        if (!g->gun || g->down || ms - m->drop_at < DROP_MS) continue;
        float D[3];
        drop_pos(g, m, ms, D);
        if (from_me(g, m->wall, D, ms) >= AG_TAKE_M) continue;
        g->took_from[0] = D[0], g->took_from[1] = D[1], g->took_from[2] = D[2];
        take(g, m->actor ? m->item : m->drops == AG_HEALTH ? GIFT_HEALTH : GIFT_AMMO, m->item == GIFT_GUN ? m->arg : (int)m->drops, !m->actor, ms);
        if (g->respawn_ms > 4000 && ms - m->dead_at > g->respawn_ms - 4000) m->dead_at = ms - (g->respawn_ms - 4000);   /* not on top of what he is picking up */
        drop_out(m);
    }
    if (g->down || (g->sky.on && g->sky.phase >= SKY_BOSS)) return;
    bool any = g->rocket.on || g->charge_at || lying(g);
    for (int w = 0; w < AG_WEAPONS && !any; w++) any = ag_can(g, (ag_weapon)w);
    if (any)
        g->over_at = 0;
    else if (!g->over_at && (!g->last_shot || ms - g->last_shot >= AG_GUN_MS))
        g->over_at = ms ? ms : 1, say(g, AGE_OVER);
}
static ad_box thing(const ad_plane *p, int what, int arg, bool box, float x, float y, float metre, uint32_t ms);
static int thing_looks(int what, int arg, bool box, float *wide);
static ad_box fog(const ad_plane *p, float t, float x, float y, int size) {   /* the teleport fog, t: 0..1. All its pictures at the same scale: the last ones are only a spark */
    const int id = FD_TFOGA0 + (t < 0 ? 0 : t > .99f ? 9 : (int)(t * 10)), w = size * fd_img[id].w / fd_img[FD_TFOGA0].w, h = size * fd_img[id].h / fd_img[FD_TFOGA0].w;
    return w > 0 && h > 0 ? fd_blit(p, id, (int)x - w / 2, (int)y - h / 2, w, h, 0) : (ad_box){0, 0, 0, 0};
}
static ad_box draw_drops(ar_game *g, uint32_t ms, const ar_se3 *pose, int wall, const ad_plane *p, ad_box used) {
    if (pose == &g->gpose || (pose == &g->spose ? g->hold_side : g->hold)) return used;   /* a thing doesn't stay behind on the screen once its place has gone */
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (!m->drop_at || m->wall != wall || ms - m->drop_at < DROP_MS) continue;
        float X[3], u, v;
        drop_pos(g, m, ms, X);
        if (!ar_project(&g->lens, pose, X, &u, &v) || u < -90 || u > 570 || v < -90 || v > 450) continue;
        const float metre = g->lens.fx * g->unit / fmaxf(.05f, pose->R[6] * X[0] + pose->R[7] * X[1] + pose->R[8] * X[2] + pose->t[2]);
        if (m->treat && !m->drop_seen) say(g, AGE_BEAM);
        m->drop_seen = ms ? ms : 1;
        ad_box flat = {0, 0, 0, 0};
        if (wall_thing(g, m, m->actor ? m->item : m->drops == AG_HEALTH ? GIFT_HEALTH : GIFT_AMMO, m->item == GIFT_GUN ? m->arg : (int)m->drops, !m->actor || m->drops == AG_BULLET, X, pose, p, ms, &flat)) {
            keep(g, flat, &used);
            continue;
        }
        keep(g, thing(p, m->actor ? m->item : m->drops == AG_HEALTH ? GIFT_HEALTH : GIFT_AMMO, m->item == GIFT_GUN ? m->arg : (int)m->drops, !m->actor || m->drops == AG_BULLET, u + g->ox, v + g->oy, metre, ms), &used);
    }
    return used;
}
/* The cut. He flies into one that staggers: the saw comes across, everything stands still for a moment, white hot, and then the two halves of him come apart and go past on
 * either side, Doom's own pixels, bigger and bigger, in a spray of blood. Some of it lands on the glass near the edges and runs down. The middle is clear again in a
 * quarter of a second: he is flying */
static struct { uint32_t at; float x, y, size, up[2]; vx_frame half[2]; uint8_t ix[2][CM_W * CM_H]; bool two; } SPLIT;
enum { SPLIT_MS = 560, SPLIT_HOLD = 60 };
#define CUT_X .86f            /* which way the saw goes through him */
#define CUT_Y .51f
static void cut_up(ar_game *g, int i, uint32_t ms) {
    const ag_monster *m = &g->m[i];
    const vx_frame *v = vox_frame(m, models[m->actor][4] ? 4 : 0, ms);   /* as you see him now */
    if (!v) v = models[m->actor][4] ? models[m->actor][4] : models[m->actor][0];
    SPLIT.at = 0;
    if (!v || v->w > (v->cell ? CM_W : CD_W) || v->h > (v->cell ? CM_H : CD_H)) return;
    const float fine = v->cell ? models[m->actor][0]->k / v->k : 1;   /* so many of its pixels are one of Doom's */
    float d = 0;
    const float high = m->tall * (float)(dm_box[m->actor].low - dm_box[m->actor].top + 1) / 48;
    for (int k = 0; k < 3; k++) { const float e = g->eye[k] - m->home[k] - g->up[k] * m->tall * .5f; d += e * e; }
    SPLIT.size = fminf(330, fmaxf(150, g->lens.fx * high / fmaxf(.42f * g->unit, sqrtf(d)))) * 48 / (float)(dm_box[m->actor].low - dm_box[m->actor].top + 1);
    SPLIT.x = g->ram_xy[0], SPLIT.y = g->ram_xy[1], SPLIT.at = ms ? ms : 1;
    float up[3], l;
    for (int k = 0; k < 3; k++) up[k] = g->last_pose.R[3 * k] * g->up[0] + g->last_pose.R[3 * k + 1] * g->up[1] + g->last_pose.R[3 * k + 2] * g->up[2];
    l = hypotf(up[0], up[1]);
    SPLIT.up[0] = l > .2f ? up[0] / l : 0, SPLIT.up[1] = l > .2f ? up[1] / l : -1;
    for (int k = 0; k < 2; k++) SPLIT.half[k] = *v, SPLIT.half[k].ix = SPLIT.ix[k], SPLIT.half[k].rim = NULL, SPLIT.half[k].vox = NULL;
    for (int y = 0; y < v->h; y++)
        for (int x = 0; x < v->w; x++) {   /* the edges are meat */
            const float q = (((float)y - (float)v->h * .46f) * CUT_X - ((float)x - (float)v->w * .5f) * CUT_Y) / fine;
            const uint8_t c = v->ix[y * v->w + x], e = !c || fabsf(q) > 3.2f ? c : fabsf(q) > 1.6f ? MEAT + 2 : ((int)((float)x / fine) * 7 + (int)((float)y / fine) * 3) % 5 ? MEAT + 1 : MEAT;
            SPLIT.ix[0][y * v->w + x] = q < 0 ? e : 0, SPLIT.ix[1][y * v->w + x] = q < 0 ? 0 : e;
        }
}
static void dm_card(ar_game *g, const vx_frame *v, const ad_flat *front, const ad_flat *back, const ad_plane *p, const uint32_t tone[3][256], int thin, ad_box *b);
static const vx_frame *burn_pic(const vx_frame *v, float t, float u, float w, int seed);
static void hot_colours(uint32_t *tone, uint32_t ms);
static void mix(uint32_t *to, const uint32_t *from, uint32_t c, int much);
static void halves(ar_game *g, uint32_t ms, const ad_plane *p, ad_box *all) {
    const float t = (float)(ms - SPLIT.at);
    if (!SPLIT.at || t >= SPLIT_MS || g->ncard > AG_CARDS - 2 || !SPLIT.half[0].w || !SPLIT.half[0].pal) return;
    const float s = fmaxf(0, t - SPLIT_HOLD), off = 1 - expf(-s / 190), grow = 1 + 1.25f * powf(s / (SPLIT_MS - SPLIT_HOLD), 1.4f);
    static uint32_t tone[3][256];
    mix(tone[0], SPLIT.half[0].pal, 0xffffffffu, t < SPLIT_HOLD ? 190 : t < 150 ? (int)(190 - (t - SPLIT_HOLD) * 2) : 0);
    hot_colours(tone[0], ms);
    tone[0][MEAT + 2] = 0xffc01810u, tone[0][MEAT + 1] = 0xff7c0a08u, tone[0][MEAT] = 0xffe8c8a8u;
    for (int k = 0; k < 2; k++) {
        const float way = k ? -1 : 1, a = way * .42f * off, ca = cosf(a), sa = sinf(a), ux = SPLIT.up[0], uy = SPLIT.up[1];
        const float rx = -uy, ry = ux, far = SPLIT.size * (.05f * (s > 0) + .42f * off) * grow;   /* up and to the right of the cut, or down and to the left */
        const float x = SPLIT.x + way * far * (rx * CUT_Y + ux * CUT_X), y = SPLIT.y + way * far * (ry * CUT_Y + uy * CUT_X) + (k ? .10f : -.02f) * SPLIT.size * off;
        const ad_flat f = ad_place_card(x, y, SPLIT.size * grow, ux * ca - uy * sa, ux * sa + uy * ca, false);
        dm_card(g, burn_pic(&SPLIT.half[k], (t - 130) / (SPLIT_MS - 130), .5f, .46f, 3 + k), &f, NULL, p, tone, 16, all);   /* and they turn to ash on the way */
    }
}
static ad_box melee(ar_game *g, uint32_t ms, const ad_plane *whole) {   /* 10.9: only his own two halves. The blood is Doom's, and flies about in the room (blood()) */
    ad_box all = {0, 0, 0, 0};
    halves(g, ms, whole, &all);
    return all;
}
static ad_box shout(ar_game *g, uint32_t ms, const ad_plane *p, ad_box used) {
    if (g->ram_at && SPLIT.at && ms - SPLIT.at < AG_RAM_MS && g->nbox < AG_BOXES - 30) used = ad_join(used, melee(g, ms, p));
    return used;
}
static ad_solid solid(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, float dist, uint32_t ms);
static void side_of(const ar_game *g, const ag_monster *m, float out[3]) {   /* straight out from the wall */
    const float *a = m->side, *u = g->up;
    out[0] = a[1] * u[2] - a[2] * u[1], out[1] = a[2] * u[0] - a[0] * u[2], out[2] = a[0] * u[1] - a[1] * u[0];
}
static float chance(ar_game *g) { return (float)(dice(g) & 1023) / 1023; }
static bit_t *bit_new(void) {
    static unsigned next;
    /* Bound the work during heavy explosions even if every slot is active. */
    for(unsigned n=0;n<8;n++) {
        bit_t *bit=&BIT[next];
        if(++next==BITS) next=0;
        if(!bit->on || n==7) return bit;
    }
    return BIT;
}
/* s: to its right, u: up, o: out of the front. They stand flat against their wall, or in their doorway, whatever you do */
static void face(const ar_game *g, const ag_monster *m, float s[3], float u[3], float o[3]) { side_of(g, m, o), memcpy(s, m->side, 12), memcpy(u, g->up, 12); }
/* how it stands at this moment: leaning and squashed by what hit it, and, when it is dead, slumping a little. X: its feet. Everything turns round its middle */
static void lean(const ar_game *g, const ag_monster *m, uint32_t ms, const float X[3], float P[3], float r[3], float u[3]) {
    float a = m->lean, q = m->squash, sink = 0;
    if (dm_on && m->actor) a = q = 0;   /* Doom's stand where they stand, whatever happens to them. Anything that moves them looks like the sheet has slipped */
    if (!m->alive && !(dm_on && m->actor)) {
        const float t = fminf(1, (float)(ms - m->dead_at) / AG_BURN_MS);
        sink += .07f * t * (2 - t) * m->mu, a += (m->last_hit[0] < .5f ? -.12f : .12f) * t * (2 - t);
    }
    const float c = cosf(a), s = sinf(a), w = 1 + q * .8f, h = 1 - q;
    float right[3], up[3], o[3];
    face(g, m, right, up, o);
    for (int k = 0; k < 3; k++) {
        const float mid = X[k] + g->up[k] * (m->tall * .5f - sink);
        r[k] = (right[k] * c - up[k] * s) * w, u[k] = (up[k] * c + right[k] * s) * h;
        P[k] = mid - u[k] * m->tall * .5f;
    }
}
/* a loose cube from the place x, y (on the fine grid) of the body, `cells` of them wide, thrown with v; out: 0 = off the wall .. 1 = off the front */
typedef struct { float P[3], r[3], u[3], o[3]; } frame_t;
static frame_t frame_of(const ar_game *g, int i, uint32_t ms) {
    frame_t f;
    float X[3];
    where(g, i, ms, X), lean(g, &g->m[i], ms, X, f.P, f.r, f.u);
    float s[3], u[3];
    face(g, &g->m[i], s, u, f.o);
    const struct vox_view *q = vox_seen(&g->m[i]);
    if (q) memcpy(f.P, q->P, 12), memcpy(f.r, q->R, 12), memcpy(f.o, q->O, 12);   /* what flies off him starts where you see it */
    return f;
}
static bit_t *loose(ar_game *g, int i, uint32_t ms, const frame_t *f, int x, int y, float cells, float out, const float v[3], uint32_t c) {
    const ag_monster *m = &g->m[i];
    bit_t *b = bit_new();
    const float a = ((float)x + .5f) / GO_N - .5f, d = 1 - ((float)y + .5f) / GO_N, w = GAP_M + out * OUT_M;
    for (int k = 0; k < 3; k++) b->p[k] = f->P[k] + m->tall * (f->r[k] * a + f->u[k] * d + f->o[k] * w), b->v[k] = v[k];
    b->size = m->tall / GO_N * cells, b->c = c, b->at = ms, b->life = (uint16_t)(420 + dice(g) % 380), b->kind = BIT_GIB, b->mon = (int16_t)i, b->on = true;
    return b;
}
static uint32_t inside(ar_game *g, int kind, int x, int y, uint8_t skin, const uint32_t *pal) {   /* its colour all the way through: skin outside, meat and bone in */
    const uint32_t d = dice(g) & 15;
    if (d < 7 && skin) return pal[skin];   /* skin 0: it has none left */
    const uint8_t u = go_under(kind, x, y);
    return pal[u && d < 12 && u < 255 ? u : AD_GORE + 1 + (d & 1)];
}
/* cubes off the whole body (piece = 0) or one piece of it, away from `from` */
static void gibs(ar_game *g, int i, uint32_t ms, const float from[3], float force, float share, int piece) {
    ag_monster *m = &g->m[i];
    const ad_sprite *s = &KIND[m->kind].art[4];
    const bool body = solid_kind(m->kind);
    const ad_art *a = &s->tier[body ? SMALL : 0];
    const int n = a->n, kind = go_kind(m), z = body ? GO_N / n : 0;
    const uint8_t *deep = body ? DEEP + (a->px - AR_ART) : NULL;
    const uint32_t *pal = body ? go_pal(kind, s->pal) : s->pal;
    const go_wounds *w = &WOUND[i];
    const frame_t f = frame_of(g, i, ms);
    if (z == 1) share *= .34f;   /* the small cubes are four times as many: fewer of them, and in lumps */
    float common[3];
    for (int k = 0; k < 3; k++) common[k] = m->mu * (f.o[k] * (.15f + .3f * chance(g)) + f.u[k] * (.4f + .7f * chance(g)) + f.r[k] * (chance(g) - .5f) * .8f);   /* a piece flies as one, more or less */
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const uint8_t c = a->px[y * n + x];
            const int X = z ? x * z : x * GO_N / n, Y = z ? y * z : y * GO_N / n;
            if (!c || (piece && go_piece(kind, X, Y) != piece) || chance(g) > share) continue;
            if (z && go_piece(kind, X, Y) <= GO_LIMBS && w->cut[Y * GO_N + X] > 200) continue;   /* long gone */
            float v[3], d = 0;
            bit_t *b = loose(g, i, ms, &f, X, Y, (z == 1 ? 1.5f : z == 2 ? 2 : (float)GO_N / (float)n) * (1 + (z == 1 ? .7f : .9f) * chance(g)), (deep ? (float)deep[y * n + x] / 255 : .1f) * (.3f + .7f * chance(g)), (float[3]){0, 0, 0}, z ? inside(g, kind, X, Y, c, pal) : pal[c]);
            for (int k = 0; k < 3; k++) v[k] = b->p[k] - from[k], d += v[k] * v[k];
            d = sqrtf(d) + .05f * m->mu;
            const float q = force * (.35f + chance(g)) * m->mu;
            for (int k = 0; k < 3; k++)
                b->v[k] = piece ? common[k] + v[k] / d * q * .4f + (chance(g) - .5f) * .4f * m->mu : v[k] / d * q + m->mu * (g->up[k] * (.3f + 1.3f * chance(g)) + f.o[k] * (.2f + 1.5f * chance(g)) + (chance(g) - .5f) * .9f);
        }
}
/* a piece comes off */
static void tear(ar_game *g, int i, uint32_t ms, uint32_t which) {
    if (dm_on && g->m[i].actor) return;   /* they stay in one piece until they die */
    ag_monster *m = &g->m[i];
    const int kind = go_kind(m);
    const frame_t f = frame_of(g, i, ms);
    for (int z = 1; z < GO_ZONES; z++) {
        if (!(which >> z & 1) || WOUND[i].off >> z & 1) continue;
        float mid[3];
        for (int k = 0; k < 3; k++) mid[k] = f.P[k] + m->tall * (f.r[k] * (m->last_hit[0] - .5f) + f.u[k] * (1 - m->last_hit[1]));
        gibs(g, i, ms, mid, .8f, z <= GO_LIMBS ? .42f : .25f, z), go_break(&WOUND[i], kind, z);
        m->lean_v += m->last_hit[0] < .5f ? -2.2f : 2.2f, m->squash_v += 1.2f, g->score += 25;
        say(g, AGE_RIP);
    }
}
static void blood(ar_game *g, int i, uint32_t ms, float across, float down, int n) {
    static const uint32_t RED[4] = {0xffb00c0c, 0xff8a0808, 0xffd42a1a, 0xff640404};
    ag_monster *m = &g->m[i];
    const frame_t f = frame_of(g, i, ms);
    const float *o = f.o;
    if (dm_has.blood) n = n > 10 ? 5 + n / 6 : n > 3 ? 4 : n;   /* one picture says more than five cubes */
    while (n--) {
        bit_t *b = bit_new();
        for (int k = 0; k < 3; k++) {
            b->p[k] = f.P[k] + m->tall * (f.r[k] * (across - .5f) + f.u[k] * (1 - down) + o[k] * .26f);
            b->v[k] = m->mu * (o[k] * (.2f + .6f * chance(g)) + m->side[k] * (chance(g) - .5f) * 2 + g->up[k] * (chance(g) * 1.6f - .2f));
        }
        b->size = m->mu * (.018f + .018f * chance(g)), b->c = RED[dice(g) & 3], b->at = ms, b->life = (uint16_t)(350 + dice(g) % 350), b->kind = BIT_BLOOD, b->mon = (int16_t)i, b->on = true;
        if (dm_has.blood) {   /* a spray: out of him to all sides and up, and down again in an arc, some of it onto the wall behind him */
            const float a = 6.2832f * chance(g), q = .5f + 1.5f * chance(g);
            for (int k = 0; k < 3; k++) b->v[k] = m->mu * (m->side[k] * cosf(a) * q + g->up[k] * (.9f + sinf(a) * q) + o[k] * (chance(g) * 1.5f - .9f));
            b->size = m->mu * (.10f + .10f * chance(g)), b->life = (uint16_t)(520 + dice(g) % 380);
        }
    }
}
static void fire(ar_game *g, uint32_t ms, const float at[3], int mon) {
    for (int n = 0; n < 34; n++) {
        bit_t *b = bit_new();
        float d[3], l = 0;
        for (int k = 0; k < 3; k++) d[k] = chance(g) - .5f, l += d[k] * d[k];
        l = sqrtf(l) + .01f;
        const float f = (.6f + 2.2f * chance(g)) * g->unit;
        for (int k = 0; k < 3; k++) b->p[k] = at[k] + d[k] * .16f * g->unit, b->v[k] = d[k] / l * f;
        b->size = g->unit * (.025f + .035f * chance(g)), b->c = 0, b->at = ms, b->life = (uint16_t)(220 + dice(g) % 300), b->kind = BIT_FIRE, b->mon = (int16_t)mon, b->on = true;
    }
}
/* halfway to dead it has lost a limb, and near the end two: the one nearest to where it was hit goes, if no shot has taken one off by itself */
static uint32_t overdue(const ar_game *g, int i) {
    const ag_monster *m = &g->m[i];
    int gone = 0, best = 0;
    float near = 9;
    for (int z = 1; z <= GO_LIMBS; z++) gone += WOUND[i].off >> z & 1;
    const int full = full_hp(m);
    if (gone >= (m->hp * 100 <= full * 28 ? 2 : m->hp * 100 <= full * 55 ? 1 : 0)) return 0;
    for (int y = 0; y < GO_N; y += 2)
        for (int x = 0; x < GO_N; x += 2) {
            const int z = go_piece(go_kind(m), x, y);
            if (z > GO_LIMBS || WOUND[i].off >> z & 1 || !KIND[m->kind].art[0].tier[1].px[y * GO_N + x]) continue;
            const float a = (float)x / GO_N - m->last_hit[0], b = (float)y / GO_N - m->last_hit[1], d = a * a + b * b;
            if (d < near) near = d, best = z;
        }
    return best ? 1u << best : 0;
}
/* an ember: tiny, drifts up, cools down, and some flash once more before they go */
static void ember(ar_game *g, int mon, uint32_t ms, const float at[3], const float out[3]) {
    bit_t *b = bit_new();
    for (int k = 0; k < 3; k++) b->p[k] = at[k], b->v[k] = g->m[mon].mu * (out[k] * .22f * chance(g) + g->up[k] * (.02f + .30f * chance(g)) + (chance(g) - .5f) * .34f);
    b->size = g->m[mon].mu * (.009f + .014f * chance(g)), b->c = dice(g), b->at = ms, b->life = (uint16_t)(320 + dice(g) % 780), b->kind = BIT_EMBER, b->mon = (int16_t)mon, b->on = true;
}
typedef struct { ar_game *g; int i; uint32_t ms; const frame_t *f; } burn_t;
static void burn_off(void *me, int x, int y) {
    burn_t *b = me;
    if (chance(b->g) > .24f) return;
    float P[3];
    const float a = ((float)x + .5f) / GO_N - .5f, d = 1 - ((float)y + .5f) / GO_N, w = GAP_M + OUT_M * .7f * chance(b->g);
    for (int k = 0; k < 3; k++) P[k] = b->f->P[k] + b->g->m[b->i].tall * (b->f->r[k] * a + b->f->u[k] * d + b->f->o[k] * w);
    ember(b->g, b->i, b->ms, P, b->f->o);
}
/* ---- the big lumps ---- */
static float bumps(int x, int y, int z, int s) { return (float)fx_lump(x * 5 + z * 3 + s * 23 + 40, y * 5 + z * 4 + s * 41 + 40) / 255; }
/* which: 0 a haunch with the bone sticking out, 1 a piece of the face and what is behind it, 2 a long bit of limb. u, v: the part of the monster it is */
static void make_lump(ar_game *g, lump_t *l, int which, int kind, float u, float v, const ad_sprite *s, float mu) {
    enum { S = 21, H = S / 2 };
    static uint8_t in[S][S][S];   /* 0 nothing, 1 meat, 2 bone */
    static const float HALF[3][3] = {{.165f, .135f, .120f}, {.190f, .150f, .120f}, {.100f, .190f, .095f}};
    const uint32_t *pal = go_pal(kind, s->pal);
    l->n = 0, l->cell = .034f * mu;
    const float c = .034f, hx = HALF[which][0] / c, hy = HALF[which][1] / c, hz = HALF[which][2] / c;
    const int seed = (int)(dice(g) & 15);
    memset(in, 0, sizeof in);
    for (int z = -H; z <= H; z++)
        for (int y = -H; y <= H; y++)
            for (int x = -H; x <= H; x++) {
                const float X = (float)x / hx, Y = (float)y / hy, Z = (float)z / hz, d = X * X + Y * Y + Z * Z, along = which == 2 ? (float)y : (float)x, r2 = which == 2 ? (float)(x * x + z * z) : (float)(y * y + z * z), reach = which == 2 ? hy : hx;
                if (d < .72f || (d < 1.27f && d < .72f + .55f * bumps(x + H, y + H, z + H, seed))) in[z + H][y + H][x + H] = 1;
                if (which == 1) continue;
                const float end = reach * 1.45f;   /* the bone, with a knob on its end */
                if ((along > 0 && along < end && r2 < 1.6f) || (r2 + (along - end) * (along - end) < 3.4f && along <= (float)H)) in[z + H][y + H][x + H] = 2;
            }
    for (int z = -H; z <= H; z++)
        for (int y = -H; y <= H; y++)
            for (int x = -H; x <= H; x++) {
                if (!in[z + H][y + H][x + H]) continue;
                int n[3] = {0, 0, 0}, open = 0;
                for (int k = 0; k < 6; k++) {
                    const int t = k & 1 ? 1 : -1, a = x + (k / 2 == 0) * t, b = y + (k / 2 == 1) * t, e = z + (k / 2 == 2) * t;
                    if (a < -H || b < -H || e < -H || a > H || b > H || e > H || !in[e + H][b + H][a + H]) n[k / 2] += t, open++;
                }
                if (!open || l->n >= LUMP_MAX) continue;
                const float f = bumps(x + 2 * H, z + H, y + H, seed + 3);
                int col = AD_GORE + (f < .14f ? 0 : f < .36f ? 1 : f < .78f ? 2 : 3);   /* meat, dark to wet */
                if (f > .95f) col = AD_GORE + 5;                                       /* a bit of fat */
                if (in[z + H][y + H][x + H] == 2) col = AD_GORE + (dice(g) & 3 ? 6 : 7);
                else if (which == 1 && z < 0 && (x + 30) % 3 == 0 && f > .3f) col = AD_GORE + 6;   /* ribs */
                else if (z >= 0 && n[2] >= 0) {   /* its old outside */
                    const int px = (int)((u + (float)x * c / .85f) * GO_N), py = (int)((v - (float)y * c / .85f) * GO_N);
                    const uint8_t q = px < 0 || py < 0 || px >= GO_N || py >= GO_N ? 0 : s->tier[1].px[py * GO_N + px];
                    if (q && q < AD_GLOWS && f < .58f) col = q;
                }
                l->q[l->n].p[0] = (int8_t)x, l->q[l->n].p[1] = (int8_t)y, l->q[l->n].p[2] = (int8_t)z;
                for (int k = 0; k < 3; k++) l->q[l->n].n[k] = (int8_t)n[k];
                l->q[l->n].when = (uint8_t)(fx_lump(x * 6 + 60, y * 6 + z * 5 + 120) * 3 / 4 + (dice(g) & 63)), l->q[l->n++].c = pal[col];
            }
}
static void turn(float R[9], const float w[3], float t) {   /* turned on by w radians a second for t; kept square */
    float o[9];
    for (int c = 0; c < 3; c++) {
        const float x = R[c], y = R[3 + c], z = R[6 + c];
        o[c] = x + t * (w[1] * z - w[2] * y), o[3 + c] = y + t * (w[2] * x - w[0] * z), o[6 + c] = z + t * (w[0] * y - w[1] * x);
    }
    for (int c = 0; c < 2; c++) {   /* the columns are its axes */
        const float d = c ? o[0] * o[1] + o[3] * o[4] + o[6] * o[7] : 0;
        for (int k = 0; k < 3; k++) o[3 * k + c] -= c ? d * o[3 * k] : 0;
        const float l = 1 / sqrtf(o[c] * o[c] + o[3 + c] * o[3 + c] + o[6 + c] * o[6 + c]);
        for (int k = 0; k < 3; k++) o[3 * k + c] *= l;
    }
    o[2] = o[3] * o[7] - o[6] * o[4], o[5] = o[6] * o[1] - o[0] * o[7], o[8] = o[0] * o[4] - o[3] * o[1];
    memcpy(R, o, sizeof o);
}
static void blood(ar_game *g, int i, uint32_t ms, float across, float down, int n);
static void blow_up(ar_game *g, int i, uint32_t ms) {   /* a rocket: three chunks, and a splash */
    ag_monster *m = &g->m[i];
    const frame_t f = frame_of(g, i, ms);
    static const float FROM[3][2] = {{.30f, .58f}, {.52f, .36f}, {.70f, .62f}}, GO[3][3] = {{-.80f, 1.35f, .30f}, {.10f, 1.95f, .45f}, {.85f, 1.10f, .25f}};   /* where in the body; across, up, out of the wall */
    int next = CHUNK[0].on ? 3 : 0;
    if (CHUNK[0].on && CHUNK[3].on && CHUNK[0].at < CHUNK[3].at) next = 0;
    for (int k = 0; k < 3; k++) {
        chunk_t *c = &CHUNK[next + k];
        const float u = FROM[k][0], v = FROM[k][1];
        c->on = true, c->mon = (int16_t)i, c->at = c->drip = ms;
        make_lump(g, &c->l, k, go_kind(m), u, v, &KIND[m->kind].art[4], m->mu);
        for (int q = 0; q < 3; q++) {
            c->p[q] = f.P[q] + m->tall * (f.r[q] * (u - .5f) + f.u[q] * (1 - v) + f.o[q] * .16f);
            c->v[q] = m->mu * (f.r[q] * (GO[k][0] + (chance(g) - .5f) * .4f) + g->up[q] * (GO[k][1] + (chance(g) - .5f) * .5f) + f.o[q] * GO[k][2]);
            c->R[3 * q] = f.r[q], c->R[3 * q + 1] = g->up[q], c->R[3 * q + 2] = f.o[q];
            c->spin[q] = (chance(g) < .5f ? -1.0f : 1.0f) * (2.5f + 4.5f * chance(g));
        }
    }
    blood(g, i, ms, .5f, .5f, 22);
}
static void chunks_step(ar_game *g, uint32_t ms, uint32_t dt) {
    const float t = (float)dt * .001f;
    for (int i = 0; i < CHUNKS; i++) {
        chunk_t *c = &CHUNK[i];
        if (!c->on) continue;
        const uint32_t age = ms - c->at;
        if (age >= AG_CHUNK_MS) { c->on = false; continue; }
        const ag_monster *m = &g->m[c->mon];
        float o[3], d = 0, v = 0;
        side_of(g, m, o);
        for (int k = 0; k < 3; k++) c->v[k] -= g->up[k] * 3.7f * m->mu * t, c->p[k] += c->v[k] * t, d += (c->p[k] - m->home[k]) * o[k], v += c->v[k] * o[k];
        if (!m->through && d < .09f * m->mu && v < 0)
            for (int k = 0; k < 3; k++) c->p[k] += o[k] * (.09f * m->mu - d), c->v[k] -= 1.4f * v * o[k];
        turn(c->R, c->spin, t);
        if (m->wall != g->wall) continue;
        if (age < 900 && ms - c->drip >= 42) {   /* it bleeds as it goes */
            c->drip = ms;
            bit_t *b = bit_new();
            for (int k = 0; k < 3; k++) b->p[k] = c->p[k] + (chance(g) - .5f) * .1f * m->mu, b->v[k] = c->v[k] * .25f + (chance(g) - .5f) * .3f * m->mu;
            b->size = m->mu * (.014f + .016f * chance(g)), b->c = dice(g) & 1 ? 0xff8a0808 : 0xffb00c0c, b->at = ms, b->life = (uint16_t)(260 + dice(g) % 260), b->kind = BIT_BLOOD, b->mon = c->mon, b->on = true;
        } else if (age > 950)
            for (int n = 0; n < 2 && dt; n++) {
                float P[3];
                for (int k = 0; k < 3; k++) P[k] = c->p[k] + (chance(g) - .5f) * .2f * m->mu;
                ember(g, c->mon, ms, P, o);
            }
    }
}
static void sparks(ar_game *g, int i, uint32_t ms, float from, float to, float u, float w, int most);
/* the monsters' own movement under fire, and what happens to a dead one: it burns away where it hangs, from the last wound outwards */
static void gore_step(ar_game *g, uint32_t ms, uint32_t dt) {
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (!solid_kind(m->kind)) continue;
        const float most = 7;
        m->lean_v = m->lean_v > most ? most : m->lean_v < -most ? -most : m->lean_v, m->squash_v = m->squash_v > 5 ? 5 : m->squash_v;
        for (uint32_t t = dt; t;) {   /* two springs, in steps they stay calm at */
            const float h = (float)(t > 8 ? 8 : t) * .001f;
            t -= t > 8 ? 8 : t;
            m->lean_v += (-800 * m->lean - 17 * m->lean_v) * h, m->lean += m->lean_v * h;
            m->squash_v += (-900 * m->squash - 20 * m->squash_v) * h, m->squash += m->squash_v * h;
        }
        if (fabsf(m->lean) + fabsf(m->squash) < .002f && fabsf(m->lean_v) + fabsf(m->squash_v) < .06f) m->lean = m->lean_v = m->squash = m->squash_v = 0;   /* and then it is still */
        go_wounds *w = &WOUND[i];
        if (m->alive) {
            if (dm_on || !w->any || m->wall != g->wall || m->vis < 1 || m->hp >= full_hp(m) - 2 || (m->drip_at && ms - m->drip_at < 170)) continue;
            m->drip_at = ms ? ms : 1;
            for (int k = 0; k < 12; k++) {   /* it drips from wherever it is open */
                const uint32_t d = dice(g);
                const int x = (int)(d % GO_N), y = (int)(d / 64 % GO_N);
                if (w->cut[y * GO_N + x] < 20 || !KIND[m->kind].art[0].tier[1].px[y * GO_N + x]) continue;
                blood(g, i, ms, ((float)x + .5f) / GO_N, ((float)y + .5f) / GO_N, 1);
                break;
            }
            continue;
        }
        if (is_card(m)) {
            const float t = dm_burnt(m, ms);
            if (m->wall == g->wall && m->vis > 0 && !m->rammed && t > m->burnt) sparks(g, i, ms, m->burnt, t, m->last_hit[0], m->last_hit[1], m->actor == A_SPIDER ? 10 : m->gibbed ? 12 : 8);
            m->burnt = t;
            if (m->actor == A_SPIDER && t < .75f && dt && m->wall == g->wall && ms / 270 != (ms - dt) / 270) {   /* the boss blows up bit by bit while he burns */
                const frame_t f = frame_of(g, i, ms);
                const int k = (int)(ms / 270 & 1);
                g->boom[k].on = true, g->boom[k].wall = m->wall, g->boom[k].at = ms;
                const float a = (chance(g) - .5f) * .4f, c = .25f + .5f * chance(g);
                for (int q = 0; q < 3; q++) g->boom[k].p[q] = f.P[q] + m->tall * (f.r[q] * a + f.u[q] * c) + f.o[q] * .15f * g->unit;
                fire(g, ms, g->boom[k].p, i), say(g, AGE_BLAST);
            }
            continue;
        }
        if (m->gibbed || m->burnt >= 1) continue;
        const float t = fminf(1, (float)(ms - m->dead_at) / AG_BURN_MS);
        if (m->wall == g->wall && t > m->burnt) {
            const frame_t f = frame_of(g, i, ms);
            burn_t b = {g, i, ms, &f};
            go_burnt(w, go_kind(m), KIND[m->kind].art[4].tier[1].px, m->last_hit[0], m->last_hit[1], m->burnt, t, burn_off, &b);
        }
        m->burnt = t;
    }
}
static void bits_step(ar_game *g, uint32_t ms, uint32_t dt) {
    const float t = (float)dt * .001f;
    g->cubes = 0;
    for (int i = 0; i < BITS; i++) {
        bit_t *b = &BIT[i];
        if (!b->on) continue;
        if (ms - b->at >= b->life) { b->on = false; continue; }
        const bool light = b->kind == BIT_FIRE || b->kind == BIT_EMBER;
        if (b->kind == BIT_STAIN) {   /* it runs, slower and slower */
            const float slow = g->m[b->mon].mu * .10f * t * fmaxf(0, 1 - (float)(ms - b->at) / 900);
            for (int k = 0; k < 3; k++) b->p[k] -= g->up[k] * slow;
            continue;
        }
        const float mu = b->mon >= 0 && !(light && b->kind == BIT_FIRE) ? g->m[b->mon].mu : g->unit;   /* a small monster is a small world of its own; an explosion is not */
        const float pull = (b->kind == BIT_EMBER ? -.55f : light ? -.5f : b->kind == BIT_GIB ? 5.2f : 7) * mu * t, drag = light ? fmaxf(0, 1 - (b->kind == BIT_EMBER ? 1.6f : 4.5f) * t) : 1;
        for (int k = 0; k < 3; k++) b->v[k] = b->v[k] * drag - g->up[k] * pull, b->p[k] += b->v[k] * t;
        if (b->kind == BIT_EMBER) {   /* on the warm air: to and fro, each its own way */
            const float a = (float)(ms - b->at) * .009f + (float)(b->c & 63), s = sinf(a) * 1.1f * mu * t;
            const ag_monster *m = &g->m[b->mon];
            for (int k = 0; k < 3; k++) b->v[k] += m->side[k] * s;
        } else if (b->mon >= 0 && !g->m[b->mon].through) {   /* off the wall. One in an opening has none behind it */
            const ag_monster *m = &g->m[b->mon];
            float o[3], d = 0, v = 0;
            side_of(g, m, o);
            for (int k = 0; k < 3; k++) d += (b->p[k] - m->home[k]) * o[k], v += b->v[k] * o[k];
            if (b->kind == BIT_BLOOD && dm_has.blood && d < .01f * g->unit && v < 0) {
                for (int k = 0; k < 3; k++) b->p[k] += o[k] * (.01f * g->unit - d);
                b->kind = BIT_STAIN, b->at = ms, b->life = (uint16_t)(1600 + dice(g) % 1400);
                continue;
            }
            if (d < b->size * .5f && v < 0)
                for (int k = 0; k < 3; k++) b->p[k] += o[k] * (b->size * .5f - d), b->v[k] = (b->v[k] - 1.4f * v * o[k]) * .75f;
        }
        g->cubes++;
    }
}
typedef struct { float x, y, z, s; uint32_t c; } seen_t;
static int further(const void *a, const void *b) { const float x = ((const seen_t *)a)->z, y = ((const seen_t *)b)->z; return (x < y) - (x > y); }
static bool see_cube(const ar_game *g, const ar_se3 *pose, const float P[3], float size, float most, uint32_t c, seen_t *o) {
    const float z = pose->R[6] * P[0] + pose->R[7] * P[1] + pose->R[8] * P[2] + pose->t[2];
    if (z < .12f * g->unit || !ar_project(&g->lens, pose, P, &o->x, &o->y)) return false;
    o->x += g->ox, o->y += g->oy, o->z = z, o->s = fminf(most, size * g->lens.fx / z), o->c = c;
    return true;
}
/* what flies about, the rocket on its way with its smoke, and explosions */
static void eye_at(const ar_se3 *p, float c[3]);
static ad_box draw_bits(ar_game *g, uint32_t ms, const ar_se3 *pose, const ad_plane *p, ad_box used) {
    enum { BINS = 8 };
    static seen_t v[BITS + 64 + CHUNKS * LUMP_MAX];
    ad_box bin[BINS] = {{0, 0, 0, 0}};
    int n = 0;
    for (int k = 0; k < 2; k++) {   /* the ball of fire itself, behind the cubes it throws */
        if (!g->boom[k].on || g->boom[k].wall != g->wall) continue;
        const uint32_t s = ms - g->boom[k].at;
        if (dm_has.boom) {   /* a rocket's own blast: B, C, D */
            const int q = s < 230 ? 0 : s < 400 ? 1 : s < 515 ? 2 : -1;
            float x, y;
            const float z = pose->R[6] * g->boom[k].p[0] + pose->R[7] * g->boom[k].p[1] + pose->R[8] * g->boom[k].p[2] + pose->t[2];
            if (q < 0 || z < .15f * g->unit || g->nbox >= 2 * AG_MAX || !ar_project(&g->lens, pose, g->boom[k].p, &x, &y)) continue;
            const float zoom = fminf(4, g->lens.fx * .016f * g->unit / z);
            const int w = (int)((float)fd_img[FD_MISLB0 + q].w * zoom) + 1, h = (int)((float)fd_img[FD_MISLB0 + q].h * zoom) + 1;
            keep(g, fd_blit(p, FD_MISLB0 + q, (int)(x + g->ox) - w / 2, (int)(y + g->oy) - h / 2, w, h, 0), &used);
            continue;
        }
        if (s >= 3 * 95) continue;
        const ad_sprite *a = &AR_BOOMX[s / 95], one = {{a->tier[1]}, 1, a->pal};
        const float tall = 1.25f * g->unit;
        float X[3];
        for (int z = 0; z < 3; z++) X[z] = g->boom[k].p[z] - g->up[z] * tall * .5f;
        const ad_spot at = ad_place(&g->lens, g->ox, g->oy, pose, X, g->up, tall);
        if (at.ok && at.size < 700 && g->nbox < 2 * AG_MAX) keep(g, ad_draw(p, &one, &at, 256), &used);
    }
    for (int i = 0; i < BITS; i++) {
        const bit_t *b = &BIT[i];
        if (!b->on || (b->mon >= 0 && g->m[b->mon].wall != g->wall)) continue;
        const float q = (float)(ms - b->at) / (float)b->life;
        if ((b->kind == BIT_BLOOD || b->kind == BIT_STAIN) && dm_has.blood) {   /* Doom's own three pictures of it: a splash, then drops */
            const float z = pose->R[6] * b->p[0] + pose->R[7] * b->p[1] + pose->R[8] * b->p[2] + pose->t[2];
            float x, y;
            if (z < .25f * g->unit || !ar_project(&g->lens, pose, b->p, &x, &y)) continue;
            const int k = b->kind == BIT_STAIN ? (q < .75f ? 0 : q < .9f ? 1 : 2) : q < .45f ? 0 : q < .75f ? 1 : 2, id = FD_BLUD + k;
            const float zoom = fminf(60, b->size * g->lens.fx / z) / (float)fd_img[FD_BLUD].w;   /* never a big one in your face */
            const int w = (int)((float)fd_img[id].w * zoom + .5f), h = (int)((float)fd_img[id].h * zoom + .5f);
            if (w < 1 || h < 1) continue;
            const ad_box a = fd_blit(p, id, (int)(x + g->ox) - w / 2, (int)(y + g->oy) - h / 2, w, h, 0);
            if (a.x1 <= a.x0 || a.y1 <= a.y0) continue;
            const int c = (a.x0 - p->clip.x0) * BINS / (p->clip.x1 - p->clip.x0);
            bin[c] = ad_join(bin[c], a);
            continue;
        }
        static const uint32_t HOT[8] = {0xfffffbe0, 0xffffdc5c, 0xffffb832, 0xffff8e1c, 0xfff8620e, 0xffc93409, 0xff5a1c10, 0xff2c2422};
        static const uint32_t EMB[8] = {0xffffffff, 0xfffff3b0, 0xffffdb6a, 0xffffb63a, 0xffff8a1e, 0xffee5a10, 0xffb02a08, 0xff5a1408};
        static const float MOST[5] = {9, 13, 5, 3.4f, 5};   /* no big blocks in your face */
        uint32_t c = b->c;
        float size = b->size;
        if (b->kind == BIT_EMBER) {
            const bool ash = (b->c & 7) == 0, flash = (b->c >> 3 & 3) == 0 && q > .80f && q < .92f;
            c = flash ? 0xffffffffu : ash ? (q < .25f ? 0xffb02a08u : 0xff241c1au) : EMB[(int)(q * 8) & 7], size *= flash ? 1.6f : 1.15f - .6f * q;
        } else if (b->kind == BIT_FIRE) c = HOT[(int)(q * 8) & 7], size *= 1.25f - q;
        else {
            if (b->kind == BIT_GIB && q > .62f) c = HOT[4 + (int)((q - .62f) * 10) % 4];   /* it burns out too */
            size *= q < .62f ? 1 : (1 - q) / .38f;
        }
        n += see_cube(g, pose, b->p, size, MOST[b->kind], c, &v[n]);
    }
    for (int i = 0; i < CHUNKS; i++) {
        const chunk_t *k = &CHUNK[i];
        if (!k->on || g->m[k->mon].wall != g->wall) continue;
        float eye[3];
        eye_at(pose, eye);
        const float *R = k->R, to[3] = {eye[0] - k->p[0], eye[1] - k->p[1], eye[2] - k->p[2]}, far = 1 / (sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]) + 1e-4f);
        const uint32_t age = ms - k->at;
        const int gone = age < 900 ? -1000 : (int)((age - 900) * 300 / (AG_CHUNK_MS - 900)) - 44;
        for (int e = 0; e < k->l.n; e++) {
            const int w = k->l.q[e].when - gone;
            if (w < 0) continue;
            const int8_t *a = k->l.q[e].p, *h = k->l.q[e].n;
            float P[3], N[3], face = 0, up = 0, l = 1 / sqrtf((float)(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]) + .01f);
            for (int q = 0; q < 3; q++) {
                P[q] = k->p[q] + k->l.cell * (R[3 * q] * (float)a[0] + R[3 * q + 1] * (float)a[1] + R[3 * q + 2] * (float)a[2]);
                N[q] = (R[3 * q] * (float)h[0] + R[3 * q + 1] * (float)h[1] + R[3 * q + 2] * (float)h[2]) * l;
                face += N[q] * to[q] * far, up += N[q] * g->up[q];
            }
            if (face < -.2f && w >= 44) continue;   /* round the back */
            static const uint32_t GLOW[4] = {0xfffff3b0, 0xffffb63a, 0xffee5a10, 0xff6a1004};
            uint32_t c = k->l.q[e].c;
            if (w < 44) c = GLOW[w / 11];
            else {
                const int f = (int)(225 + 75 * up);
                uint32_t x = (c >> 16 & 255) * (uint32_t)f >> 8, y = (c >> 8 & 255) * (uint32_t)f >> 8, z = (c & 255) * (uint32_t)f >> 8;
                c = 0xff000000u | (x > 255 ? 255 : x) << 16 | (y > 255 ? 255 : y) << 8 | (z > 255 ? 255 : z);
            }
            n += see_cube(g, pose, P, k->l.cell * 1.18f, 22, c, &v[n]);
        }
    }
    if (dm_has.fly && g->rocket.on && g->rocket.wall == g->wall) {   /* Doom's own rocket, from behind */
        const float t = (float)(ms - g->rocket.at) / AG_FLY_MS, w = t * (.55f + .45f * t);
        float P[3], x, y;
        for (int k = 0; k < 3; k++) P[k] = g->rocket.a[k] + (g->rocket.b[k] - g->rocket.a[k]) * w;
        const float z = pose->R[6] * P[0] + pose->R[7] * P[1] + pose->R[8] * P[2] + pose->t[2];
        if (z > .15f * g->unit && ar_project(&g->lens, pose, P, &x, &y)) {
            const float zoom = fminf(3, g->lens.fx * .0085f * g->unit / z);
            const int a = (int)((float)fd_img[FD_BLUD + 3].w * zoom) + 1, h = (int)((float)fd_img[FD_BLUD + 3].h * zoom) + 1;
            keep(g, fd_blit(p, FD_BLUD + 3, (int)(x + g->ox) - a / 2, (int)(y + g->oy) - h / 2, a, h, 0), &used);
        }
    } else if (g->rocket.on && g->rocket.wall == g->wall) {
        const float t = (float)(ms - g->rocket.at) / AG_FLY_MS;
        for (int i = 0; i < 12; i++) {   /* front to back: nose, body, fins and flame, then a short wisp of smoke */
            float P[3], len = 0, w;
            for (int k = 0; k < 3; k++) len += (g->rocket.b[k] - g->rocket.a[k]) * (g->rocket.b[k] - g->rocket.a[k]);
            len = sqrtf(len) + 1e-4f;
            const float back = i < 7 ? (float)i * .035f * g->unit / len : 0;
            w = i < 7 ? t * (.55f + .45f * t) - back : 0;
            uint32_t c = i == 0 ? 0xffd43020u : i < 5 ? (i & 1 ? 0xffc8ccd4u : 0xffa2a8b4u) : i == 5 ? 0xffffdc5cu : ms / 30 & 1 ? 0xffff8e1cu : 0xfffffbe0u;
            float size = (i < 5 ? .05f : .062f) * g->unit;
            if (i >= 7) {
                const float then = t - (float)(i - 6) * .035f, age = (float)(i - 6) / 6;
                if (then <= 0) break;
                w = then * (.55f + .45f * then), size = (.026f + .018f * age) * g->unit;
                c = age < .12f ? 0xffffb832u : age < .3f ? 0xffb0a49cu : age < .6f ? 0xff6a6462u : 0xff46424au;
            }
            if (w < 0) continue;
            for (int k = 0; k < 3; k++) P[k] = g->rocket.a[k] + (g->rocket.b[k] - g->rocket.a[k]) * w + (i >= 7 ? sinf((float)(i * (k + 3))) * .02f * g->unit : 0);
            const bool ok = see_cube(g, pose, P, size, 30, c, &v[n]);
            n += ok && (i < 5 || v[n].z > .75f * g->unit);   /* no smoke in your eyes */
        }
    }
    qsort(v, (size_t)n, sizeof *v, further);
    const int wide = p->clip.x1 - p->clip.x0;
    for (int i = 0; i < n; i++) {
        const ad_box b = ad_cube(p, v[i].x, v[i].y, v[i].s, v[i].c);
        if (b.x1 <= b.x0) continue;
        const int k = (b.x0 - p->clip.x0) * BINS / wide;
        bin[k] = ad_join(bin[k], b);
    }
    for (int k = 0; k < BINS && g->nbox < 2 * AG_MAX + 8; k++) keep(g, bin[k], &used);
    return used;
}
/* it leaves a little below your eye and goes where the crosshair was: to the monster there, or else to the wall the monsters hang on */
/* what is under the crosshair: a monster, or else the wall behind them. b: that place, in the room */
static void aim(ar_game *g, uint32_t ms, const ar_se3 *pose, float ax, float ay, const int *ord, int n, const ad_spot *at, const ad_flat *fl, float b[3]) {
    float r[3], d[3], c[3];
    ar_ray(&g->lens, ax - g->ox, ay - g->oy, r);
    const float l = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    for (int k = 0; k < 3; k++) d[k] = (pose->R[k] * r[0] + pose->R[3 + k] * r[1] + pose->R[6 + k] * r[2]) / l;
    eye_at(pose, c);
    float far = 4 * g->unit;
    for (int q = n - 1; q >= -1; q--) {   /* the nearest one under the crosshair; at last, the wall behind the first */
        const int i = q >= 0 ? ord[q] : n ? ord[n - 1] : -1;
        if (i < 0) break;
        const ag_monster *m = &g->m[i];
        float X[3], o[3], top = 0, down = 0;
        where(g, i, ms, X), side_of(g, m, o);
        if (q >= 0) {
            float u, v;
            if (!m->alive || m->beam < .5f) continue;
            if (is_card(m)) { if (!dm_hit(m, &fl[i], ax, ay, ms, 2, &u, &v)) continue; }
            else {
                const ad_solid so = solid(g, pose, X, m, at[i].dist, ms);
                const ad_body b = body_of(&KIND[m->kind].art[0], m, ms);
                if (!so.near.ok || !ad_hit_solid(&b, &so, ax, ay, &u, &v)) continue;
            }
        }
        const float out = q >= 0 ? m->tall * OUT_M * .7f : .03f * g->unit;
        for (int k = 0; k < 3; k++) top += (X[k] + o[k] * out - c[k]) * o[k], down += d[k] * o[k];
        if (down > -.05f) break;
        far = top / down;
        break;
    }
    far = far < .4f * g->unit ? .4f * g->unit : far > 7 * g->unit ? 7 * g->unit : far;
    for (int k = 0; k < 3; k++) b[k] = c[k] + d[k] * far;
}
static void launch(ar_game *g, uint32_t ms, const ar_se3 *pose, float ax, float ay, const int *ord, int n, const ad_spot *at, const ad_flat *fl) {
    float c[3];
    g->rocket.on = true, g->rocket.at = ms, g->rocket.wall = -99;   /* no idea where we are: it is only heard */
    if (!pose) return;
    eye_at(pose, c), aim(g, ms, pose, ax, ay, ord, n, at, fl, g->rocket.b);
    g->rocket.wall = g->wall;
    for (int k = 0; k < 3; k++) g->rocket.a[k] = c[k] + g->unit * (pose->R[k] * .02f + pose->R[3 + k] * .13f + pose->R[6 + k] * .5f);   /* right, down, ahead */
}
/* something falls out: ammo for a gun that is less than half full, or a health pack for someone who is badly hurt. Never two of a kind at once. Just
 * off the wall and a little below the body */
static bool leave(ar_game *g, int i, uint32_t ms) {
    ag_monster *m = &g->m[i];
    int need[AG_POOLS + 1], n = 0;
    for (int w = 0; w <= AG_HEALTH; w++) {
        bool lies = w == AG_HEALTH ? !g->hostile || g->down || g->hp >= AG_HURT_HP : g->ammo[w] * 2 >= LOAD[w];   /* half gone is enough */
        for (int k = 0; k < g->n && !lies; k++) lies = g->m[k].drop_at && g->m[k].drops == (ag_pool)w;
        if (!lies) need[n++] = w;
    }
    if (!n) return false;
    float X[3], o[3];
    where(g, i, ms, X), side_of(g, m, o);
    m->drops = (ag_pool)(need[n - 1] == AG_HEALTH && g->hp < AG_LOW_HP ? AG_HEALTH : need[dice(g) % (uint32_t)n]);   /* nearly dead: health first */
    for (int q = 0; q < 3; q++) m->drop[q] = X[q] + g->unit * (o[q] * .05f - g->up[q] * .02f);
    m->drop_at = ms ? ms : 1, m->drop_seen = 0, m->treat = false;
    return true;
}
/* a pick-up in a monster's place, whether you are out of it or not: for any gun that isn't full, or health */
static bool gift(ar_game *g, int i, uint32_t ms) {
    ag_monster *m = &g->m[i];
    int can[AG_POOLS + 1], n = 0;
    for (int w = 0; w <= AG_HEALTH; w++) {
        bool no = w == AG_HEALTH ? !g->hostile || g->down || g->hp >= 100 : g->ammo[w] >= LOAD[w];
        for (int k = 0; k < g->n && !no; k++) no = g->m[k].drop_at && g->m[k].drops == (ag_pool)w;
        if (!no) can[n++] = w;
    }
    if (!n) return false;
    float X[3], o[3];
    where(g, i, ms, X), side_of(g, m, o);
    m->drops = (ag_pool)can[dice(g) % (uint32_t)n];
    for (int q = 0; q < 3; q++) m->drop[q] = X[q] + g->unit * (o[q] * .05f - g->up[q] * .02f);
    m->drop_at = ms ? ms : 1, m->drop_seen = 0;
    return true;
}
/* one that is different every time. Its head stays where it was, just under the marker */
static void other_kind(ar_game *g, ag_monster *m) {
    static const ag_kind K[3] = {AG_EYE, AG_MAW, AG_SKULL}, L[5] = {AG_ZOMBIE, AG_IMP, AG_MAW, AG_ZOMBIE, AG_EYE};
    if (m->life > 0) {
        m->kind = L[dice(g) % 5], ag_life(g, (int)(m - g->m), 0);
        return;
    }
    const float was = m->tall * (float)(48 - BODY[m->kind].top) / 48;
    m->kind = K[dice(g) % 3], m->tall = KIND[m->kind].tall * m->mu;
    const float is = m->tall * (float)(48 - BODY[m->kind].top) / 48;
    for (int q = 0; q < 3; q++) m->home[q] += g->up[q] * (was - is);
}
#include "ar_enemies.inc"
static void lands(ar_game *g) { if (g->landed_at != g->shots) g->landed_at = g->shots, g->landed++; }   /* one shot counts once, whatever it hits */
static void kill_one(ar_game *g, int i, uint32_t ms, float dist, const float *from, int gun) {   /* from: what blew it to bits, or NULL */
    ag_monster *m = &g->m[i];
    float X[3], o[3];
    where(g, i, ms, X), side_of(g, m, o);
    if (dm_on && m->actor) from = gun == AG_ROCKET || gun == AG_BFG || gun == AG_SAW || m->rammed || m->hp < -full_hp(m) ? X : NULL;   /* blown to bits: as in Doom, by a lot more than it had left */
    m->messy = KIND[m->kind].mess_n && dist < MESSY_M * g->unit;
    m->alive = false, m->dead_at = ms, g->alive--, g->kills++, g->score += KIND[m->kind].pts, m->gibbed = from != NULL;
    float mid[3];
    for (int k = 0; k < 3; k++) mid[k] = X[k] + g->up[k] * m->tall * .5f;
    if (dm_on && m->actor) blood(g, i, ms, .5f, .45f, m->rammed ? 8 : from ? 20 : 12);
    else if (!solid_kind(m->kind)) gibs(g, i, ms, from ? from : mid, from ? 2.6f : 1.1f, from ? 1 : .16f, 0);
    else if (from) blow_up(g, i, ms);
    else WOUND[i].any = true, say(g, AGE_BURN);
    m->burnt = 0;
    if (dm_on && m->actor && m->actor != A_SPIDER) say(g, AGE_BURN);   /* he goes up in flames */
    say_by(g, dm_on && m->actor ? from ? AGE_BURST : AGE_KILL : m->messy || from ? AGE_BURST : AGE_KILL, m->actor);
    if (m->kind == AG_BOSS) say_by(g, AGE_FALL, m->actor);
    g->hp = g->hp + 10 > 100 ? 100 : g->hp + 10;
    if(m->actor && gun==AG_SAW && !m->rammed) cut_up(g,i,ms);   /* the saw in your hands does what it did when you flew into them */
    sky_kill(g,i,ms);
    drop_out(m);
    if(m->actor && g->sky.on && i!=g->sky.roof) {
        /* What is any use to you, and otherwise nothing: ammo for the gun that has the least in it, or health. The big one always has another gun; when you have them all, the berserk */
        int pool;
        const float ammo=sky_ammo(g,&pool);
        const bool big=i==g->sky.guard;
        int what=GIFT_NONE;
        if(big) what=g->sky.unlocked<AG_WEAPONS?GIFT_GUN:GIFT_RAGE;
        else if(g->hp<=AG_LOW_HP) what=GIFT_HEALTH;
        else if(ammo<.6f) what=GIFT_AMMO;
        else if(g->hp<=60) what=GIFT_HEALTH;
        else if(dice(g)%12==0 && g->sky.phase==SKY_GUNS) what=GIFT_RAGE;
        if(what!=GIFT_NONE && !g->down) {
            m->item=(uint8_t)what, m->drops=(ag_pool)(what==GIFT_HEALTH?AG_HEALTH:pool), m->arg=AG_ORDER[g->sky.unlocked<AG_WEAPONS?g->sky.unlocked:AG_WEAPONS-1];
            g->dropped++;
            memcpy(m->drop,X,sizeof X);
            m->drop_at=ms?ms:1, m->drop_seen=0;
        }
    } else if (!m->actor && g->gun && !leave(g, i, ms) && dice(g) % 5 < 2) gift(g, i, ms);
    if (!g->alive && !g->sky.on) say(g, AGE_CLEAR);
}
/* little left in it: it staggers, and waits for the saw */
static void reels(ar_game *g, ag_monster *m, uint32_t ms, ag_weapon source) {
    if (sky_boss(g, m)) {
        if (!m->alive || m->stag_at || !sky_low(g)) return;
        memset(g->ball, 0, sizeof g->ball);
    } else if (!m->alive || m->stag_at || m->hp <= 0 || m->hp * 100 > brink(m)) return;
    m->staggered_by = source;
    m->stag_at = ms ? ms : 1, m->ram_ms = 0, m->wind_at = m->fire_at = 0;
    say_by(g, AGE_STAGGER, m->actor);
}
/* That is the moment: the saw goes through him. m stays where he is; what you see is on the screen, not in the room */
static void ram(ar_game *g, int i, uint32_t ms, const ad_plane *p) {
    ag_monster *m = &g->m[i];
    float X[3], mid[3], u, v;
    where(g, i, ms, X);
    for (int k = 0; k < 3; k++) mid[k] = X[k] + g->up[k] * m->tall * .5f;
    g->rams = g->ram_at && ms - g->ram_at < AG_RAM_ROW_MS ? g->rams + 1 : 1, g->ram_at = ms ? ms : 1;
    g->ram_xy[0] = (float)(p->clip.x0 + p->clip.x1) * .5f, g->ram_xy[1] = (float)(p->clip.y0 + p->clip.y1) * .5f - 10;
    if (m->wall == g->eye_wall && ar_project(&g->lens, &g->last_pose, mid, &u, &v)) {   /* where he is, but well in the picture */
        const float w = (float)(p->clip.x1 - p->clip.x0) * .13f, h = (float)(p->clip.y1 - p->clip.y0) * .08f;
        g->ram_xy[0] += fmaxf(-w, fminf(w, u + g->ox - g->ram_xy[0])), g->ram_xy[1] += fmaxf(-h, fminf(h, v + g->oy - g->ram_xy[1]));
    }
    g->hp = g->hp + AG_RAM_HP > 100 ? 100 : g->hp + AG_RAM_HP;
    int pool;
    if (sky_ammo(g, &pool) < 1) g->ammo[pool] = LOAD[pool];   /* and the gun with the least in it is full again */
    g->score += KIND[m->kind].pts * (g->rams < 5 ? g->rams : 5);
    m->stag_at = 0;
    lands(g);
    say(g, AGE_RAM), say(g, AGE_REV);
    g->ram_boss = sky_boss(g, m);
    SPLIT.at = g->ram_at;
    if (g->ram_boss && !g->sky.cuts) {   /* the first time: it nearly cuts him in two, and he is furious */
        SPLIT.half[0].w = SPLIT.half[1].w = 0;
        g->sky.cuts = 1;
        m->hp = full_hp(m) * 34 / 100;
        m->hurt_at = ms ? ms : 1, m->ram_ms = m->wind_at = 0, m->burst = 0;
        m->fire_at = ms + 1500;
        memset(g->ball, 0, sizeof g->ball);
        for (int k = 0; k < 3; k++) blood(g, i, ms, .3f + .2f * (float)k, .3f + .15f * (float)k, 14);
        say_by(g, AGE_ROAR, m->actor);
        return;
    }
    if (g->ram_boss) SPLIT.half[0].w = SPLIT.half[1].w = 0;   /* he burns where he stands */
    else if (dm_on && m->actor) cut_up(g, i, ms);
    m->rammed = !g->ram_boss;   /* his two halves are all there is to be seen of him. The boss still blows up */
    kill_one(g, i, ms, 0, mid, m->staggered_by);
    if (dm_on && m->actor) return;
    gibs(g, i, ms, mid, 2.4f, .10f, 0);
}
/* How far is it to the nearest bit of him, metres: head, knee or shoulder. Not to his middle: some are as tall as you, and some are no bigger than a ball */
static float to_him(const ar_game *g, int i, uint32_t ms) {
    const ag_monster *m = &g->m[i];
    float a[3], b[3], X[3], o[3], best = 1e9f;
    if (!my_way(g, m->wall, ms, a, b)) return 99;
    where(g, i, ms, X), side_of(g, m, o);
    const bool dm = dm_on && m->actor;
    const float cell = m->tall / 48, top = m->tall - cell * (float)(dm ? dm_box[m->actor].top : BODY[m->kind].top), low = cell * (float)(47 - (dm ? dm_box[m->actor].low : BODY[m->kind].low)), wide = (dm ? dm_wide(m->actor) * cell : m->tall * .5f) * .42f;
    for (int q = 0; q <= 2; q++) {   /* on the way there too, not only where he is now */
        float x = 0, y = 0, z = 0;
        for (int k = 0; k < 3; k++) { const float e = a[k] + (b[k] - a[k]) * (float)q * .5f - X[k]; x += e * m->side[k], y += e * g->up[k], z += e * o[k]; }
        const float h = y > top ? y - top : y < low ? low - y : 0;
        const float s = m->turns || vox_seen(m) ? fmaxf(0, hypotf(x, z) - wide * .8f) : hypotf(fmaxf(0, fabsf(x) - wide), z);
        best = fminf(best, hypotf(h, s));
    }
    return best / g->unit;
}
static void ram_step(ar_game *g, uint32_t ms, const ad_plane *p) {
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (!m->alive || !m->stag_at || g->down || sky_hide(g,i)) continue;
        if (ms - m->stag_at > AG_STAGGER_MS && !(sky_boss(g, m) && sky_low(g))) {   /* it has got over it */
            m->stag_at = 0;
            m->hp = full_hp(m) * 70 / 100;
            continue;
        }
        if (ms - m->stag_at > 120 && (m->vis > 0 || ms - m->shown_at < 600) && to_him(g, i, ms) < AG_RAM_M) ram(g, i, ms, p);
    }
}
/* it is hit for hp, by one of the newer guns. off: pieces that came loose. from: what blows it to bits if this kills it, or NULL: it burns away */
/* from behind he feels it twice as much */
static float behind(const ag_monster *m);
static int worth(const ag_monster *m, int hp) { return behind(m) > 1.9f ? hp * 2 : behind(m) > 1.2f ? hp * 3 / 2 : hp; }
static void harm(ar_game *g, int i, uint32_t ms, int hp, uint32_t off, const float *from, int splat, ag_weapon source) {
    lands(g);
    ag_monster *m = &g->m[i];
    const bool fresh = spared(g, m);
    m->hurt_at = ms ? ms : 1, m->hp -= worth(m, hp);
    if ((fresh || boss(m) || sky_boss(g, m)) && m->hp <= 0) m->hp = 1;
    sky_hold(g, m);
    reels(g, m, ms, source);
    if (splat && dice(g) % 3 == 0) blood(g, i, ms, m->last_hit[0], m->last_hit[1], splat);
    if (m->hp <= 0) { kill_one(g, i, ms, 0, from, source); return; }
    if (!is_card(m) && solid_kind(m->kind)) off |= overdue(g, i);
    if (off) tear(g, i, ms, off);
    g->score += 10;
}
enum { PLASMA_FLY = 230, BFG_FLY = 620, PLX_MS = 45, BOOM_MS = 75 };
static void bolt(ar_game *g, uint32_t ms, ag_weapon w, const float *b) {   /* b NULL: we don't know where we are, it is only to be seen */
    int k = 0;
    for (int i = 0; i < AG_BOLTS; i++) {
        if (!g->bolt[i].on) { k = i; break; }
        if (ms - g->bolt[i].at > ms - g->bolt[k].at) k = i;
    }
    g->bolt[k] = (ag_bolt){true, w, b ? g->wall : -99, {0, 0, 0}, ms};
    if (b) memcpy(g->bolt[k].b, b, sizeof g->bolt[k].b);
}
static void bolt_step(ar_game *g, uint32_t ms) {
    for (int k = 0; k < AG_BOLTS; k++) {
        ag_bolt *b = &g->bolt[k];
        if (g->splash[k].on && ms - g->splash[k].at >= (g->splash[k].w == AG_BFG ? 6u * BOOM_MS : 5u * PLX_MS)) g->splash[k].on = false;
        if (!b->on || ms - b->at < (b->w == AG_BFG ? BFG_FLY : PLASMA_FLY)) continue;
        b->on = false;
        if (b->wall == -99) continue;
        const bool big = b->w == AG_BFG;
        g->splash[k] = *b, g->splash[k].on = true, g->splash[k].at = ms, say(g, big ? AGE_BFGHIT : AGE_SIZZLE);
        for (int i = 0; i < g->n; i++) {
            ag_monster *m = &g->m[i];
            if (sky_hide(g,i) || m->wall != b->wall || !m->alive || m->beam < .5f) continue;
            const frame_t f = frame_of(g, i, ms);
            float X[3], d = 0, u = 0, v = 0;
            where(g, i, ms, X);
            for (int q = 0; q < 3; q++) { const float e = X[q] + g->up[q] * m->tall * .5f - b->b[q]; d += e * e, u += (b->b[q] - f.P[q]) * f.r[q], v += (b->b[q] - f.P[q]) * f.u[q]; }
            d = sqrtf(d) / g->unit, u = u / m->tall + .5f, v = 1 - v / m->tall;
            if (d > (big ? 3 : .20f + .5f * m->tall / g->unit)) continue;
            uint32_t off = 0;
            if (!is_card(m) && solid_kind(m->kind) && u > 0 && u < 1 && v > 0 && v < 1) {
                const int z = go_hit(&WOUND[i], go_kind(m), u, v, big ? .3f : .085f, big ? 200 : 110, ms * 2654435761u | 1);
                if (z) off = 1u << z;
                m->last_hit[0] = u, m->last_hit[1] = v, m->lean_v += (u - .5f) * (big ? 16 : 5), m->squash_v += big ? 4 : .8f;
            }
            harm(g, i, ms, big ? 800 : 5*(1+(int)(dice(g)%8)), off, big ? b->b : NULL, big ? 20 : 3, b->w);
        }
    }
}
/* one of the pictures that fly, any size, its middle at x, y */
static ad_box fly(const ad_plane *p, int pic, float x, float y, float wide) {
    const uint32_t *a = NEWPX[pic];
    const int w = NEWP[pic].w, h = NEWP[pic].h;
    const float z = wide / (float)w, x0 = x - wide / 2, y0 = y - (float)h * z / 2;
    if (!a || z < .02f) return (ad_box){0, 0, 0, 0};
    const ad_box b = fit(p, (ad_box){(int)floorf(x0), (int)floorf(y0), (int)ceilf(x0 + wide), (int)ceilf(y0 + (float)h * z)});
    const int st = (int)(65536 / z);
    for (int v = b.y0; v < b.y1; v++) {
        const int j = (int)(((float)v + .5f - y0) / z);
        if (j < 0 || j >= h) continue;
        int i = (int)(((float)b.x0 + .5f - x0) / z * 65536);
        for (int u = b.x0; u < b.x1; u++, i += st) {
            const int q = i >> 16;
            if (q >= 0 && q < w && a[j * w + q]) p->px[v * p->stride + u] = a[j * w + q];
        }
    }
    return b;
}
/* what the newer guns throw. It starts at the gun, which is a place on the screen, and ends at a place in the room */
static ad_box draw_shots(ar_game *g, uint32_t ms, const ar_se3 *pose, float ax, float ay, const ad_plane *p, ad_box used) {
    const float mx = (float)(p->clip.x0 + p->clip.x1) * .5f, my = (float)p->clip.y1;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < AG_BOLTS; k++) {
            const ag_bolt *b = pass ? &g->bolt[k] : &g->splash[k];
            if (!b->on || g->nbox >= 2 * AG_MAX + 8 || (!pass && (!pose || b->wall != g->wall))) continue;
            const bool big = b->w == AG_BFG;
            float u = ax, v = ay, z = 2.5f * g->unit;
            if (pose && b->wall == g->wall) {
                z = pose->R[6] * b->b[0] + pose->R[7] * b->b[1] + pose->R[8] * b->b[2] + pose->t[2];
                if (z < .15f * g->unit || !ar_project(&g->lens, pose, b->b, &u, &v)) continue;
                u += g->ox, v += g->oy;
            }
            const float f = g->lens.fx * g->unit / z;
            if (!pass) {
                const int q = (int)((ms - b->at) / (big ? BOOM_MS : PLX_MS));
                keep(g, fly(p, (big ? N_BOOM : N_PLX) + (q > (big ? 5 : 4) ? (big ? 5 : 4) : q), u, v, fminf(460, f * (big ? 1.9f : .30f))), &used);
                continue;
            }
            const float t = (float)(ms - b->at) / (big ? BFG_FLY : PLASMA_FLY), near_ = .45f * g->unit / z, w = t / (t + (1 - t) / (near_ < 1 ? near_ : 1) + 1e-4f);   /* going away at an even speed: fast at first on the screen */
            const float x0 = mx, y0 = my - (big ? 92 : 100), at = 1 - (1 - w) * (1 - t);
            keep(g, fly(p, (big ? N_BALL : N_BOLT) + (int)(ms / 50 & 1), x0 + (u - x0) * at, y0 + (v - y0) * at, fminf(big ? 150 : 40, fmaxf(big ? 14 : 5, (1 - at) * (big ? 130 : 34) + at * f * (big ? .42f : .13f)))), &used);
        }
    return used;
}
static void rocket_step(ar_game *g, uint32_t ms) {
    for (int k = 0; k < 2; k++)
        if (g->boom[k].on && ms - g->boom[k].at > 1200) g->boom[k].on = false;
    if (!g->rocket.on || ms - g->rocket.at < AG_FLY_MS) return;
    g->rocket.on = false, say(g, AGE_BLAST);
    if (g->rocket.wall == -99) return;
    const int k = g->boom[0].on ? 1 : 0;
    g->boom[k].on = true, g->boom[k].wall = g->rocket.wall, g->boom[k].at = ms, memcpy(g->boom[k].p, g->rocket.b, sizeof g->boom[k].p);
    int near = -1;
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (sky_hide(g,i) || m->wall != g->rocket.wall) continue;
        near = i;
        if (!m->alive || m->beam < .5f) continue;
        float X[3], d = 0;
        where(g, i, ms, X);
        float at = 0;   /* whichever part of him is nearest, knee or head: he can be as big as life */
        for (int q = 0; q < 3; q++) at += (g->rocket.b[q] - X[q]) * g->up[q];
        at = fmaxf(m->tall * .3f, fminf(at, m->tall * .75f));
        for (int q = 0; q < 3; q++) { const float e = X[q] + g->up[q] * at - g->rocket.b[q]; d += e * e; }
        d = sqrtf(d) / g->unit;
        if (d >= AG_BLAST_M) continue;
        const bool fresh = spared(g, m);
        m->hurt_at = ms ? ms : 1, m->hp -= d < .45f ? 200 : (int)(128 * (1 - d / AG_BLAST_M)) + 1;   /* two in the middle leave an eye or a maw staggering */
        lands(g);
        if ((fresh || boss(m) || sky_boss(g, m)) && m->hp <= 0) m->hp = 1;
        sky_hold(g, m);
        reels(g, m, ms, AG_ROCKET);
        if (m->hp <= 0) kill_one(g, i, ms, 0, g->rocket.b, AG_ROCKET);
        else {   /* it lives, but not all of it */
            g->score += 10;
            const frame_t f = frame_of(g, i, ms);
            float u = 0, v = 0;
            for (int q = 0; q < 3; q++) u += (g->rocket.b[q] - f.P[q]) * f.r[q], v += (g->rocket.b[q] - f.P[q]) * f.u[q];
            u = u / m->tall + .5f, v = 1 - v / m->tall;
            m->last_hit[0] = u = u < .1f ? .1f : u > .9f ? .9f : u, m->last_hit[1] = v = v < .2f ? .2f : v > .85f ? .85f : v;
            uint32_t off = 0;
            for (int q = 0; q < 14 && !is_card(m) && solid_kind(m->kind); q++) {
                const int z = go_hit(&WOUND[i], go_kind(m), u + (chance(g) - .5f) * .4f, v + (chance(g) - .5f) * .4f, .08f, 110, dice(g));
                if (z) off |= 1u << z;
            }
            if (off) tear(g, i, ms, off);
            m->lean_v += u < .5f ? -5 : 5, m->squash_v += 3;
        }
    }
    fire(g, ms, g->rocket.b, near);
}
const uint32_t *ag_icon(ag_pool w, int *wide, int *tall) {
    static uint32_t rbox[64 * 32];
    if (w == AG_RKT) {
        const ar_cpic *rb = &AR_RL[RL_BOX];
        *wide = rb->w, *tall = rb->h;
        for (int k = 0; k < rb->w * rb->h && k < 64 * 32; k++) rbox[k] = AR_RL_PAL[AR_ART[rb->at + k]];
        return rbox;
    }
    const ar_pic *c = w == AG_BULLET ? &AR_BOX : &AR_SBOX;
    return *wide = c->w, *tall = c->h, c->px;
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
    const uint32_t since = g->last_shot ? ms - g->last_shot : 100000;
    const bool busy = since < GUN[g->weapon].busy;
    /* the gun is the one that was picked, unless that is empty: then the next best one, until there is ammo for the first again. The last shot is seen to
     * the end first, and one that was only just picked is shown, empty or not */
    ag_weapon use = g->next;
    if (!ag_can(g, use) && !g->down && !(g->flip_at && ms - g->flip_at < 1500)) {
        static const uint8_t THEN[AG_WEAPONS] = {AG_SHOTGUN, AG_MINIGUN, AG_PLASMA, AG_SUPER, AG_ROCKET, AG_BFG, AG_SAW};
        const bool rest = g->weapon != g->next || since >= (GUN[g->weapon].busy + 180u > 450u ? GUN[g->weapon].busy + 180u : 450u);
        for (int k = 0; k < AG_WEAPONS && rest && !ag_can(g, use); k++)
            if (ag_can(g, (ag_weapon)THEN[k])) use = (ag_weapon)THEN[k];
    }
    if (use != g->weapon && !busy) {   /* the other one comes up in its place */
        g->weapon = use, g->last_shot = g->spin_at = g->spun_at = g->charge_at = 0, g->want = false;
        if (g->lift > 0) g->lift = .01f, say(g, AGE_SWAP);
    }
    const bool cut = sawing(g, ms);
    if (cut) g->sawed = true, g->lift = 1;
    else if (g->sawed) g->sawed = false, g->lift = g->weapon == AG_SAW ? 1 : .01f, say(g, AGE_SWAP);   /* and the gun he had comes back up */
    const bool shown = cut || g->sky.rage_at || g->weapon==AG_SAW || (g->flip_at && ms - g->flip_at < AG_FLIP_MS);   /* he has just picked it: up it comes, monster or not */
    const bool up = !g->down && (shown || (g->seen_at && ms - g->seen_at < AG_GUN_HOLD && (g->lift > 0 || g->seen_at - g->seen_from >= 80)));
    if (up && g->lift <= 0) say(g, AGE_RAISE);
    if (up) g->lift += (float)dt / RAISE_MS;
    else if (!busy) g->lift -= (float)dt / LOWER_MS;
    g->lift = g->lift < 0 ? 0 : g->lift > 1 ? 1 : g->lift;
    if (g->lift > 0) g->gun_box = draw_gun(g, ms, p), used = ad_join(used, g->gun_box);
    draw_words(g, ms, p, &used);   /* in front of the gun: they are down there with it now */
    if (g->cowl && 2 * used.y1 > g->cowl_y)   /* the bar is in front of all that, the gun too, as in Doom: what is picked can always be seen */
        for (int y = (g->cowl_y + 1) / 2 > p->clip.y0 ? (g->cowl_y + 1) / 2 : p->clip.y0; y < p->clip.y1 && 2 * y - g->cowl_y < g->cowl_h; y++)
            for (int k = 0; k < 2; k++) {
                const int16_t *e = g->cowl[2 * y - g->cowl_y][k];
                const int x0 = (e[0] + 1) / 2 > used.x0 ? (e[0] + 1) / 2 : used.x0, x1 = e[1] / 2 < used.x1 ? e[1] / 2 : used.x1;
                if (x1 > x0) memset(p->px + y * p->stride + x0, 0, sizeof(uint32_t) * (size_t)(x1 - x0));
            }
    if (g->lift <= 0) return shout(g, ms, p, used);
    used = shout(g, ms, p, used);
    if (!g->cowl) draw_ammo(g, ms, p, &used);
    return used;
}
enum { LAYERS = 3 };
/* the two pictures a floater's body hangs between. Close up it flattens a little, so you never end up inside it */
/* Doom's monsters are pictures. They hang flat on their wall, or stand flat in their doorway, and are seen from wherever you are, so that they belong there like a poster does; and
 * behind each lies the same picture again, darker, a hand's breadth back, so that you see how thick he is when you move. Two things would spoil that. From very close by a flat picture is
 * all lens: so there he turns into one held up to you, always whole and straight. And the tracker can be wrong about the wall's angle for a moment: whatever would look bent does the same.
 * near: a picture held up to you, where his middle is, as big as the angle he fills */
static bool held_up(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, ad_flat *near) {
    const float *R = pose->R, tall = m->tall;
    float P[3], c[3], up[3], a[3], b[3], q[2][2][2], mid[2], d = 0, along = 0;
    for (int k = 0; k < 3; k++) P[k] = X[k] + g->up[k] * tall * .5f;
    for (int k = 0; k < 3; k++) c[k] = R[3 * k] * P[0] + R[3 * k + 1] * P[1] + R[3 * k + 2] * P[2] + pose->t[k], up[k] = R[3 * k] * g->up[0] + R[3 * k + 1] * g->up[1] + R[3 * k + 2] * g->up[2], d += c[k] * c[k];
    d = sqrtf(d);
    if (d < .04f * g->unit || !ar_project(&g->lens, pose, P, &mid[0], &mid[1])) return false;
    for (int k = 0; k < 3; k++) c[k] /= d, along += up[k] * c[k];
    for (int k = 0; k < 3; k++) a[k] = up[k] - c[k] * along;
    float l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    const float trust = fmaxf(0, fminf(1, (l - .2f) / .3f));   /* right over him there is no up to be seen */
    if (l < .05f) a[0] = 1 - c[0] * c[0], a[1] = -c[0] * c[1], a[2] = -c[0] * c[2], l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    for (int k = 0; k < 3; k++) a[k] /= l;
    b[0] = c[1] * a[2] - c[2] * a[1], b[1] = c[2] * a[0] - c[0] * a[2], b[2] = c[0] * a[1] - c[1] * a[0];
    for (int i = 0; i < 2; i++)   /* a little up, down, left and right of there: how big is a metre? */
        for (int j = 0; j < 2; j++) {
            const float *v = i ? b : a, e = (j ? .02f : -.02f) * d;
            float Q[3];
            for (int k = 0; k < 3; k++) Q[k] = P[k] + e * (R[k] * v[0] + R[3 + k] * v[1] + R[6 + k] * v[2]);
            if (!ar_project(&g->lens, pose, Q, &q[i][j][0], &q[i][j][1])) return false;
        }
    const float ax = q[0][1][0] - q[0][0][0], ay = q[0][1][1] - q[0][0][1], bx = q[1][1][0] - q[1][0][0], by = q[1][1][1] - q[1][0][1], la = hypotf(ax, ay), lb = hypotf(bx, by);
    const float size = (la + lb) * .5f / .04f * 2 * atanf(tall * .5f / d);   /* by the angle he fills, so he never blows up in your face */
    float ux = up[0], uy = up[1], lu = hypotf(ux, uy);
    if (lu > .05f) ux /= lu, uy /= lu;
    else ux = 0, uy = -1;
    ux += trust * (ax / la - ux), uy += trust * (ay / la - uy), lu = hypotf(ux, uy);
    if (lu < .1f) ux = 0, uy = -1, lu = 1;
    *near = ad_place_card(mid[0] + g->ox, mid[1] + g->oy, size, ux / lu, uy / lu, false);
    return near->ok;
}
static float step(float from, float to, float v) { v = fmaxf(0, fminf(1, (v - from) / (to - from))); return v * v * (3 - 2 * v); }
static int vox_look(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, ad_flat *near);
static bool vox_at(const vx_frame *v, float x, float y, float *u, float *w);
static bool dm_flat(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, ad_flat *near, ad_flat *far) {
    ad_flat up_;
    const int deep = vox_look(g, pose, X, m, near);   /* he has depth: ar_vox_draw.inc */
    if (deep < 0) return false;
    if (deep && far) far->ok = false;
    if (deep && near->ok) return true;
    if (!held_up(g, pose, X, m, &up_)) return false;
    if (deep) return *near = up_, true;
    if (m->turns) {   /* one you can fly round: his picture always faces you, and which of the eight it is goes by where you are */
        *near = up_;
        if (far) far->ok = false;
        return true;
    }
    float r[3], u[3], o[3], P[3], z = 0, d = 0;
    face(g, m, r, u, o);
    for (int k = 0; k < 3; k++) { const float e = pose->R[3 * k] * (X[0] + g->up[0] * m->tall * .5f) + pose->R[3 * k + 1] * (X[1] + g->up[1] * m->tall * .5f) + pose->R[3 * k + 2] * (X[2] + g->up[2] * m->tall * .5f) + pose->t[k]; d += e * e; }
    d = sqrtf(d);
    for (int k = 0; k < 3; k++) z += (-(pose->R[k] * pose->t[0] + pose->R[3 + k] * pose->t[1] + pose->R[6 + k] * pose->t[2]) - X[k]) * o[k];   /* how far you are off his wall */
    if (z < .02f * g->unit) return false;   /* behind it */
    const float out = fminf(m->tall * OUT_M, z * .3f), at = m->through ? out * .5f : out + .01f * g->unit;
    for (int k = 0; k < 3; k++) P[k] = X[k] + o[k] * at;
    ad_flat f = ad_place_flat(&g->lens, g->ox, g->oy, pose, P, r, u, m->tall);
    float hold = 1;
    if (f.ok) {
        const float (*q)[2] = (const float(*)[2])f.q;
        const float e0 = hypotf(q[1][0] - q[0][0], q[1][1] - q[0][1]), e1 = hypotf(q[2][0] - q[1][0], q[2][1] - q[1][1]), e2 = hypotf(q[3][0] - q[2][0], q[3][1] - q[2][1]), e3 = hypotf(q[0][0] - q[3][0], q[0][1] - q[3][1]);
        const float bent = fmaxf(fabsf(e0 - e2) / (e0 + e2), fabsf(e1 - e3) / (e1 + e3));
        if (!m->through) hold = 0;   /* 11.4: on a wall he stays on it, close up and from the side too */
        else hold = fmaxf(1 - step(.52f, .95f, d / g->unit / fmaxf(.6f, fminf(1.2f, m->tall / g->unit))), step(.34f, .58f, bent));
    } else if (z > 1.2f * g->unit) return false;   /* seen edge on, from far off */
    if (hold <= 0) *near = f;
    else if (hold >= 1) *near = up_;
    else {
        float q[4][2];
        for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) q[i][k] = f.q[i][k] + (up_.q[i][k] - f.q[i][k]) * hold;
        *near = ad_place_quad((const float(*)[2])q);
        if (!near->ok) *near = up_;
    }
    if (!far) return near->ok;
    far->ok = false;
    if (!near->ok) return false;
    for (int k = 0; k < 3; k++) P[k] = X[k] + o[k] * (at - out);
    const ad_flat back = ad_place_flat(&g->lens, g->ox, g->oy, pose, P, r, u, m->tall);
    if (!back.ok || !f.ok) return true;
    float q[4][2];
    for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) q[i][k] = near->q[i][k] + (back.q[i][k] - f.q[i][k]) * (1 - .6f * hold);
    *far = ad_place_quad((const float(*)[2])q);
    return true;
}
/* which of his pixels, on the square of 48, is at x, y on the screen? near_: so many beside it count as well */
static bool dm_hit(const ag_monster *m, const ad_flat *f, float x, float y, uint32_t ms, int near_, float *u, float *v) {
    const vx_frame *k = vx_select(m, ms);
    if (!k || !f->ok) return false;
    if (k->vox) { if (!vox_at(k, x, y, u, v)) return false; }
    else ad_flat_map(f->to, x, y, u, v);
    if (!(*u > -.05f && *v > -.05f && *u < 1.05f && *v < 1.05f)) return false;
    const int i = (int)(*u * 48), j = (int)(*v * 48);
    for (int b = j - near_; b <= j + near_; b++)
        for (int a = i - near_; a <= i + near_; a++)
            if (a >= 0 && b >= 0 && a < 48 && b < 48 && k->px[b * 48 + a]) return true;
    return false;
}
/* the see-through grey: keep clear of it, or he gets holes */
static uint32_t solid_colour(uint32_t v) { return ((v >> 16) & 255) - 0x74u < 0x17u && ((v >> 8) & 255) - 0x74u < 0x17u && (v & 255) - 0x74u < 0x17u ? v - 0x181818u : v; }
static void mix(uint32_t *to, const uint32_t *from, uint32_t c, int much) {   /* much: of 256 */
    for (int k = 1; k < 256; k++) {
        const uint32_t a = from[k], w = (uint32_t)(256 - much), q = (uint32_t)much;
        to[k] = a ? solid_colour(0xff000000u | ((((a & 0xff00ff) * w + (c & 0xff00ff) * q) >> 8) & 0xff00ff) | ((((a & 0xff00) * w + (c & 0xff00) * q) >> 8) & 0xff00)) : 0;
    }
}
static void lit_by(uint32_t *to, const uint32_t *from, int light) {   /* of 256 */
    for (int k = 1; k < 256; k++) {
        const uint32_t c = from[k], r = (c >> 16 & 255) * (uint32_t)light >> 8, g = (c >> 8 & 255) * (uint32_t)light >> 8, b = (c & 255) * (uint32_t)light >> 8;
        to[k] = c ? solid_colour(0xff000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b)) : 0;
    }
}
static void yellow(uint32_t *to, const uint32_t *from, int y) {   /* staggering: lit up, on and off. His light and dark stay, so he still has a shape */
    for (int k = 1; k < 256; k++) {
        const uint32_t c = from[k], lum = ((c >> 16 & 255) * 5 + (c >> 8 & 255) * 9 + (c & 255) * 2) >> 4, w = (uint32_t)(256 - y), R = 150u + lum * 105 / 256, G_ = 112u + lum * 130 / 256, B = lum * 70 / 256;
        to[k] = c ? solid_colour(0xff000000u | ((c >> 16 & 255) * w + R * (uint32_t)y) >> 8 << 16 | ((c >> 8 & 255) * w + G_ * (uint32_t)y) >> 8 << 8 | ((c & 255) * w + B * (uint32_t)y) >> 8) : 0;
    }
}
/* How they come and how they go. It eats through him in patches from a place u, v: his skin turns to ash first, then an edge of fire runs over that, and behind the edge there is nothing.
 * Backwards, that is how they arrive. t: 0 = whole .. 1 = gone. It is done to the picture itself, before it is drawn, so there is less to draw of him with every step */
#define CHAR .34f
static float burns_at(int x, int y, int w, int h, float u, float v, int seed) {   /* 0..1: his turn */
    const float n = (float)fx_lump(x * 3 / 2 + seed * 7, y * 3 / 2 + seed * 13) / 255, f = (float)(((uint32_t)(x * 7919) ^ (uint32_t)(y * 104729 + seed)) * 2654435761u >> 24) / 255;
    const float a = (float)x / (float)w - u, b = (float)y / (float)h - v;
    return .50f * n + .14f * f + .36f * fminf(1, sqrtf(a * a + b * b));
}
static uint8_t burning(float left, uint8_t c, const uint32_t *pal, uint32_t r) {   /* left: how long until his turn. What is to be seen there now */
    if (left < 0) return 0;
    if (left < .030f) return EMB_0 + 2;
    if (left < .070f) return EMB_0 + 1;
    if (left < .125f) return EMB_0;
    const uint32_t p = pal[c], lum = ((p >> 16 & 255) * 5 + (p >> 8 & 255) * 9 + (p & 255) * 2) >> 4;
    return left < CHAR ? (uint8_t)(ASH_0 + (lum > 130 ? 2 : lum > 60) + (r & 1)) : c;
}
static void hot_colours(uint32_t *tone, uint32_t ms) {
    static const uint32_t ASH[ASH_N] = {0xff14110fu, 0xff231f1cu, 0xff38332eu, 0xff57504au};
    const bool f = ms / 45 & 1;   /* it flickers */
    memcpy(tone + ASH_0, ASH, sizeof ASH);
    tone[EMB_0] = f ? 0xffa82408u : 0xff8c1a06u, tone[EMB_0 + 1] = f ? 0xffff7a18u : 0xfff05c10u, tone[EMB_0 + 2] = f ? 0xfffff2b0u : 0xffffd860u;
}
#include "ar_vox_draw.inc"
static const vx_frame *burn_pic(const vx_frame *v, float t, float u, float w, int seed) {
    static uint8_t B[8][2][CD_W * CD_H];
    static vx_frame F[8];
    static int next;
    if (t > 0 && v->cell) return vox_burn(v, t, u, w, seed);
    if (t <= 0 || v->w > CD_W || v->h > CD_H) return v;
    vx_frame *f = &F[next];
    uint8_t *ix = B[next][0], *rim = B[next][1];
    next = (next + 1) & 7;
    const float T = t * (1 + CHAR) - CHAR;
    for (int y = 0, i = 0; y < v->h; y++)
        for (int x = 0; x < v->w; x++, i++) {
            const uint8_t c = v->ix[i];
            ix[i] = rim[i] = 0;
            if (!c) continue;
            ix[i] = burning(burns_at(x, y, v->w, v->h, u, w, seed) - T, c, v->pal, (uint32_t)(fx_lump(x * 5 + 31, y * 5) > 150));
            if (v->rim) rim[i] = v->rim[i] ? ix[i] : 0;
        }
    f->w = v->w, f->h = v->h, f->ix = ix, f->rim = v->rim ? rim : NULL, f->k = v->k, f->bx = v->bx, f->by = v->by, f->pal = v->pal;
    return f;
}
/* what the fire has just reached flies up as embers */
static void sparks(ar_game *g, int i, uint32_t ms, float from, float to, float u, float w, int most) {
    const ag_monster *m = &g->m[i];
    const vx_frame *v = vx_select(m, ms);
    if (!v || to <= from) return;
    const frame_t f = frame_of(g, i, ms);
    const float a = from * (1 + CHAR) - CHAR, b = to * (1 + CHAR) - CHAR;
    const uint32_t r = dice(g);
    for (int n = 0, tries = 0; n < most && tries < most * 14; tries++) {
        const uint32_t q = (r + (uint32_t)tries) * 2654435761u;
        const int x = (int)((q >> 8 & 0xfff) * (uint32_t)v->w >> 12), y = (int)((q >> 20) * (uint32_t)v->h >> 12);
        if (!v->ix[y * v->w + x]) continue;
        const float t = burns_at(x, y, v->w, v->h, u, w, i);
        if (t < a - .04f || t > b) continue;
        float P[3];
        const float U = v->bx + v->k * (float)x - .5f, V = 1 - v->by - v->k * (float)y, o = m->tall * OUT_M * .5f;
        for (int k = 0; k < 3; k++) P[k] = f.P[k] + m->tall * (f.r[k] * U + f.u[k] * V) + f.o[k] * o;
        ember(g, i, ms, P, f.o), n++;
    }
}
/* one of his pictures, ready for ar_card.c. The screen has twice the plane's pixels each way */
static void dm_card(ar_game *g, const vx_frame *v, const ad_flat *front, const ad_flat *back, const ad_plane *p, const uint32_t tone[3][256], int thin, ad_box *b) {
    if (g->ncard >= AG_CARDS || !v->w) return;
    cd_card *c = &g->card[g->ncard];
    const int clip[4] = {p->clip.x0 * 2, p->clip.y0 * 2, p->clip.x1 * 2, p->clip.y1 * 2};
    if (v->cell) {
        const cd_mesh *q = v->vox ? vox_bend(v->vox) : NULL;
        if (!v->vox) {   /* one of his halves: held up flat */
            static cd_mesh flat[AG_CARDS];
            const float *f = front->from, k = v->k * (float)v->cell / CM_G;
            float m[9];
            for (int r = 0; r < 3; r++) {
                const float z = r < 2 ? 2 : 1;
                m[3 * r] = f[3 * r] * k * z, m[3 * r + 1] = f[3 * r + 1] * k * z, m[3 * r + 2] = (f[3 * r] * v->bx + f[3 * r + 1] * v->by + f[3 * r + 2]) * z;
            }
            cd_mesh *to = &flat[g->ncard];
            cd_mesh_flat(to, v->w / v->cell * CM_G, v->h / v->cell * CM_G, m), cd_mesh_full(to, v->w, v->h, v->ix), q = to;
        }
        if (!q || !cd_bend(c, q, v->ix, v->cell != CM_G, clip, tone[0], thin)) return;
        g->ncard++;
        *b = ad_join(*b, (ad_box){c->x0 / 2, c->y0 / 2, (c->x1 + 1) / 2, (c->y1 + 1) / 2});
        return;
    }
    float M[2][9];
    for (int q = 0; q < (back && back->ok ? 2 : 1); q++) {
        const float *f = q ? back->from : front->from;
        for (int r = 0; r < 3; r++) {
            const float z = r < 2 ? 2 : 1;
            M[q][3 * r] = f[3 * r] * v->k * z, M[q][3 * r + 1] = f[3 * r + 1] * v->k * z, M[q][3 * r + 2] = (f[3 * r] * v->bx + f[3 * r + 1] * v->by + f[3 * r + 2]) * z;
        }
    }
    const cd_pic pic = {v->w, v->h, v->ix, v->rim};
    if (!cd_place(c, &pic, M[0], back && back->ok ? M[1] : NULL, clip, tone, thin)) return;
    g->ncard++;
    *b = ad_join(*b, (ad_box){c->x0 / 2, c->y0 / 2, (c->x1 + 1) / 2, (c->y1 + 1) / 2});
}
/* 11.4: what there is to pick up hangs flat on its wall, a hand's breadth out and as thick as it would be, and stays that way wherever you look from. In a doorway it goes on facing you */
static const vx_frame *thing_pic(int id) {
    enum { N = 24 };
    static struct { int id; vx_frame f; uint32_t pal[256]; uint8_t *ix; } T[N];
    static int n;
    for (int i = 0; i < n; i++) if (T[i].id == id) return T[i].ix ? &T[i].f : NULL;
    if (n >= N) return NULL;
    const fd_pic a = fd_img[id];
    const int w = a.w, h = a.h;
    int colours = 1;
    T[n].id = id;
    uint8_t *ix = w > 0 && h > 0 && w <= CD_W && h <= CD_H ? calloc(2, (size_t)(w * h)) : NULL;
    for (int i = 0; ix && i < w * h; i++) {
        const int q = a.px[i];
        if (!q) continue;
        const uint32_t c = fd_pal[q] | 0xff000000u;
        int k = 1;
        while (k < colours && T[n].pal[k] != c) k++;
        if (k == colours) { if (colours == 256) k = 255; else T[n].pal[colours++] = c; }
        ix[i] = (uint8_t)k;
    }
    if (ix) {
        cd_rim(ix, w, h, 3, ix + w * h);
        T[n].ix = ix, T[n].f = (vx_frame){.w = w, .h = h, .ix = ix, .rim = ix + w * h, .k = 1.f / (float)h, .bx = .5f - .5f * (float)w / (float)h, .by = 0, .pal = T[n].pal};
    }
    return n++, ix ? &T[n - 1].f : NULL;
}
static bool wall_thing(ar_game *g, const ag_monster *m, int what, int arg, bool box, const float X[3], const ar_se3 *pose, const ad_plane *p, uint32_t ms, ad_box *b) {
    if (m->through || m->turns || m->spot == 5) return false;
    float wide, r[3], u[3], o[3], P[2][3], z = 0;
    const vx_frame *v = thing_pic(thing_looks(what, arg, box, &wide));
    if (!v || g->ncard >= AG_CARDS) return false;
    face(g, m, r, u, o);
    for (int k = 0; k < 3; k++) z += (-(pose->R[k] * pose->t[0] + pose->R[3 + k] * pose->t[1] + pose->R[6 + k] * pose->t[2]) - X[k]) * o[k];
    if (z < 0) return true;   /* from behind its wall there is nothing to see */
    float at = 0;
    for (int k = 0; k < 3; k++) at += X[k] * o[k];   /* so far out it is now: the wall itself is at 0 */
    const float tall = wide * (float)v->h / (float)v->w * g->unit, front = fminf(.075f * g->unit, .6f * (z + at)), thick = fminf(.045f * g->unit, front * .7f), bob = .008f * g->unit * sinf((float)ms * .004f);
    for (int q = 0; q < 2; q++)
        for (int k = 0; k < 3; k++) P[q][k] = X[k] + o[k] * (front - (q ? thick : 0) - at) + g->up[k] * (bob - tall * .5f);
    const ad_flat near = ad_place_flat(&g->lens, g->ox, g->oy, pose, P[0], r, u, tall), far = ad_place_flat(&g->lens, g->ox, g->oy, pose, P[1], r, u, tall);
    if (!near.ok) return false;
    static uint32_t tone[3][256];
    lit_by(tone[0], v->pal, 256), lit_by(tone[1], v->pal, 133), lit_by(tone[2], v->pal, 82);
    dm_card(g, v, &near, far.ok ? &far : NULL, p, (const uint32_t(*)[256])tone, 16, b);
    return true;
}
/* the prop guards are nearer than anybody in the room: what he has there goes again */
static void behind_props(const ar_game *g, const ad_plane *p, ad_box b) {
    if (!g->prop) return;
    for (int y = b.y0; y < b.y1; y++)
        for (int k = 0; k < AG_PROPS; k += 2) {
            const int x0 = g->prop[y][k] > b.x0 ? g->prop[y][k] : b.x0, x1 = g->prop[y][k + 1] < b.x1 ? g->prop[y][k + 1] : b.x1;
            if (x1 > x0) memset(p->px + y * p->stride + x0, 0, (size_t)(x1 - x0) * 4);
        }
}
#include "ar_sprite_floor.inc"
static ad_box dm_draw(ar_game *g, int i, uint32_t ms, const ar_se3 *pose, const ad_spot *at, const ad_flat *fl, const ad_plane *p) {
    const ag_monster *m = &g->m[i];
    const vx_frame *v = vx_select(m, ms);
    ad_box b = {0, 0, 0, 0};
    if (!v || m->vis <= 0 || (m->rammed && !m->alive)) return b;
    const float d = at->dist / g->unit, in = m->alive ? m->beam : 1;
    float X[3], mx, my;
    where(g, i, ms, X);
    const int light = d < 2.5f ? 256 : d > 9 ? 150 : (int)(256 - (d - 2.5f) * 16.3f);   /* as in Doom: darker, the further off */
    const uint32_t hurt = m->alive && m->hurt_at ? ms - m->hurt_at : 1000;
    static uint32_t tone[3][256], t[256];
    if (m->alive && m->stag_at) {   /* on and off, and faster when he is about to get over it. That is all: he never moves */
        const uint32_t s = ms - m->stag_at, beat = s > AG_STAGGER_MS - 1800 && !sky_boss(g, m) ? 160 : 320;
        yellow(t, v->pal, s < 120 ? 245 : (int)(245 * fmaxf(0, fminf(1, 1.8f * sinf((float)(s % beat) / (float)beat * 6.2832f)))));
    } else if (hurt < 70) mix(t, v->pal, 0xffffffffu, 110 - (int)hurt);
    else memcpy(t, v->pal, sizeof t);
    if (!m->alive && ms - m->dead_at < DM_FLASH_MS + 60) mix(t, v->pal, 0xffffffffu, 200);   /* that was the last one: white hot */
    lit_by(tone[0], t, light), lit_by(tone[1], t, light * 52 / 100), lit_by(tone[2], t, light * 32 / 100);
    for (int k = 0; k < 3; k++) hot_colours(tone[k], ms);
    const float gone = m->alive ? 1 - in : dm_burnt(m, ms), from_u = m->alive ? .5f : m->last_hit[0], from_v = m->alive ? 0 : m->last_hit[1];   /* he comes from his feet up; he goes from where the last shot hit him */
    const int thin = (int)(16 * m->vis + .5f);
    if (gone >= 1) return b;
    ad_flat near, far;
    if (floor_sprite(g,m,pose,X,v,fl,&near,&far) || dm_flat(g, pose, X, m, &near, &far))
        dm_card(g, burn_pic(v, gone, from_u, from_v, i), &near, &far, p, (const uint32_t(*)[256])tone, thin, &b);
    ad_flat_map(fl->from, .5f, (float)(dm_box[m->actor].top + dm_box[m->actor].low) / 96, &mx, &my);
    if (m->alive && m->arrives && in < .8f) {   /* Doom's own teleport fog, for one who wasn't here before */
        const int s = (int)fmaxf(20, fminf(230, at->size * .75f));
        b = ad_join(b, fog(p, in * 1.24f, mx, my, s));
    }
    if (m->vis >= 1) b = draw_hits(p, m, at, fl, NULL, NULL, ms, b);
    if (m->actor == A_VILE && m->wind_at && m->alive) b = ad_join(b, fd_sprite(p, FD_FIREA0 + (int)(ms / 65) % 4, (p->clip.x0 + p->clip.x1) / 2, p->clip.y0 + 60, 40, 40));
    if (b.x1 > b.x0 && b.y1 > b.y0) remember(g, b);
    return b;
}
static ad_solid solid(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, float dist, uint32_t ms) {
    ad_solid s = {{.ok = false}, {.ok = false}};
    if (!solid_kind(m->kind) || is_card(m)) return s;
    float F[3], r[3], u[3], o[3], s_[3], u_[3];
    lean(g, m, ms, X, F, r, u), face(g, m, s_, u_, o);
    if (m->life > 0) {   /* its feet are a lot further away than the rest of it */
        float c[3], q = 0;
        for (int k = 0; k < 3; k++) c[k] = -(pose->R[k] * pose->t[0] + pose->R[3 + k] * pose->t[1] + pose->R[6 + k] * pose->t[2]), q += (c[k] - X[k]) * o[k];
        dist = fmaxf(fminf(dist, q), .05f);
    }
    const float out = fminf(m->tall * OUT_M, dist * .35f);
    for (int i = 0; i < 2; i++) {
        const float t = m->through ? (i ? -.5f : .5f) * out : m->tall * GAP_M + (i ? 0 : out);   /* in an opening: right in the middle of it */
        const float P[3] = {F[0] + o[0] * t, F[1] + o[1] * t, F[2] + o[2] * t};
        *(i ? &s.far : &s.near) = ad_place_flat(&g->lens, g->ox, g->oy, pose, P, r, u, m->tall);
    }
    s.near.ok &= s.far.ok;
    return s;
}
static ad_flat layer(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, int i);
/* the same as a spot: his feet, his head, how big, how far */
static ad_spot spot_at(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, ad_flat *cached) {
    ad_flat f;
    if (cached) cached->ok = false;
    if (!is_card(m)) return ad_place(&g->lens, g->ox, g->oy, pose, X, g->up, m->tall);
    ad_spot a = {.ok = false};
    if (!(f = layer(g, pose, X, m, LAYERS - 1)).ok) return a;
    if (cached && g->flat) *cached=f;
    float d2 = 0;
    for (int i = 0; i < 3; i++) {
        const float c = pose->R[3 * i] * X[0] + pose->R[3 * i + 1] * X[1] + pose->R[3 * i + 2] * X[2] + pose->t[i];
        d2 += c * c;
    }
    a.hx = (f.q[0][0] + f.q[1][0]) * .5f, a.hy = (f.q[0][1] + f.q[1][1]) * .5f, a.fx = (f.q[2][0] + f.q[3][0]) * .5f, a.fy = (f.q[2][1] + f.q[3][1]) * .5f;
    a.dist = sqrtf(d2), a.size = f.size, a.ok = true;
    return a;
}
/* one slice of a monster lying against the wall: 0 on it, LAYERS - 1 the front */
static ad_flat layer(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, int i) {
    if (is_card(m)) {
        ad_flat f = {.ok = false};
        return dm_flat(g, pose, X, m, &f, NULL) ? f : (ad_flat){.ok = false};
    }
    float r[3], u[3], o[3], P[3];
    face(g, m, r, u, o);
    for (int k = 0; k < 3; k++) P[k] = X[k] + (g->up[k] - u[k]) * m->tall * .5f + o[k] * m->tall * .015f * (float)i;
    return ad_place_flat(&g->lens, g->ox, g->oy, pose, P, r, u, m->tall);
}
static ad_box draw_one(ar_game *g, int i, uint32_t ms, const ar_se3 *pose, const ad_spot *at, const ad_flat *fl, const ad_plane *p) {
    const ag_monster *m = &g->m[i];
    if (is_card(m)) return dm_draw(g, i, ms, pose, at, fl, p);
    const float d = at->dist / g->unit;
    const int light = d < 2 ? 256 : d > 9 ? 120 : (int)(256 - (d - 2) * 19.4f);
    const ad_sprite *art = &KIND[m->kind].art[picture(m, ms)];
    const uint32_t dead = m->alive ? 0 : ms - m->dead_at, lie = m->alive ? 0 : lie_ms(m);
    const fx_state f = {m->alive ? m->beam : 1, dead > lie && !solid_kind(m->kind) ? (float)(dead - lie) / (float)burn_ms(m) : 0, m->vis, ms, (uint32_t)i * 7 + (m->alive ? 0 : m->dead_at), solid_kind(m->kind) ? GO_N : 24};
    const bool fx = f.in < 1 || f.out > 0 || f.here < 1;
    ad_box b = {0, 0, 0, 0};
    if (f.out >= 1 || f.here <= 0 || (m->rammed && d < .8f)) return b;   /* flown into: not all over the screen while you are inside it */
    float X0[3];
    where(g, i, ms, X0);
    const ad_solid so = fl->ok ? solid(g, pose, X0, m, at->dist, ms) : (ad_solid){{.ok = false}, {.ok = false}};
    if (so.near.ok) {
        const int kind = go_kind(m);
        const ad_body whole = body_of(art, m, ms);
        ad_body body = whole;
        if (WOUND[i].any) go_dress(&WOUND[i], kind, &whole, ad_filled(whole.art), &body);
        if (!m->alive) go_burn(&body, m->last_hit[0], m->last_hit[1], (float)dead / AG_BURN_MS, ms);
        body.pal = go_pal(kind, whole.pal);
        if (fx) {
            const ad_sprite cubes = {{*body.art}, 1, body.pal}, *now = fx_make(&cubes, fl->size, &f);
            body.art = &now->tier[0], body.pal = now->pal;
        }
        if (g->shade && f.in >= .7f && f.here >= 1) {   /* the light comes from above and a little from the left: its shadow lies on the wall, down and to the right */
            float P[3], r[3], u[3];
            lean(g, m, ms, X0, P, r, u);
            for (int k = 0; k < 3; k++) P[k] += m->tall * (m->side[k] * .085f - g->up[k] * .045f);
            const ad_flat wall = ad_place_flat(&g->lens, g->ox, g->oy, pose, P, r, u, m->tall);
            b = ad_draw_shade(p, &body, &wall);
        }
        b = ad_join(b, ad_draw_solid(p, &body, &so, light));
        if (f.here >= 1) b = draw_hits(p, m, at, fl, &body, &so, ms, b);
        if (!g->sky.on && m->alive && boss(m) && f.here >= 1 && f.in >= 1 && at->size > 60) {   /* what it has left before it staggers, over its head */
            const int w = 90, x = (int)((at->fx + at->hx) * .5f) - w / 2, y = (int)fmaxf(at->hy - 4, 8), left = m->stag_at ? 0 : (m->hp * 100 - brink(m)) * (w - 4) / (full_hp(m) * 100 - brink(m));
            block(p, x, y, w, 7, 0xff101010u), block(p, x + 1, y + 1, w - 2, 5, 0xff4a1210u);
            block(p, x + 2, y + 2, left < 0 ? 0 : left, 3, 0xffff4630u);
            b = ad_join(b, fit(p, (ad_box){x, y, x + w, y + 7}));
        }
        if (b.x1 > b.x0 && b.y1 > b.y0) remember(g,b);
        return b;
    }
    if (fx) art = fx_make(art, fl->ok ? fl->size : at->size, &f);
    if (fl->ok) {   /* the same shape a few times, dark at the back: from the side you see how thick it is */
        float X[3];
        where(g, i, ms, X);
        for (int q = 0; q < LAYERS - 1 && !fx; q++) {
            const ad_flat l = layer(g, pose, X, m, q);
            float peek = 0;   /* how far it sticks out from behind the front one */
            for (int c = 0; l.ok && c < 4; c++) peek = fmaxf(peek, hypotf(l.q[c][0] - fl->q[c][0], l.q[c][1] - fl->q[c][1]));
            if (peek < (q ? 3 : 1.3f)) continue;   /* seen from the front it is all hidden, and a small step needs only one */
            b = ad_join(b, ad_draw_flat(p, art, &l, light * (24 + 20 * q) / 100, true));
        }
        b = ad_join(b, ad_draw_flat(p, art, fl, light, false));
    } else
        b = ad_draw(p, art, at, light);
    if (f.here >= 1) b = draw_hits(p, m, at, fl, NULL, NULL, ms, b);
    if (b.x1 > b.x0 && b.y1 > b.y0) remember(g,b);
    return b;
}
/* the monsters, and any ammo, on the wall that has just gone out of view */
static ad_box draw_ghosts(ar_game *g, uint32_t ms, const ad_plane *p, ad_box used) {
    for (int i = 0; i < g->n && g->nbox < 8; i++) {
        const ag_monster *m = &g->m[i];
        if (sky_hide(g,i) || m->wall != g->gwall || m->vis <= 0 || m->sight < 3 || (!m->alive && ms - m->dead_at >= gone_ms(m))) continue;
        float X[3];
        where(g, i, ms, X);
        ad_flat fl = {0};
        const ad_spot at = spot_at(g, &g->gpose, X, m, &fl);
        if (!at.ok) continue;
        if (g->flat && !fl.ok && !(fl = layer(g, &g->gpose, X, m, LAYERS - 1)).ok) continue;
        used = ad_join(used, draw_one(g, i, ms, &g->gpose, &at, &fl, p));
    }
    return g->gun ? draw_drops(g, ms, &g->gpose, g->gwall, p, used) : used;
}
/* He comes into view. One who wasn't here before arrives, out of the fog, in his own time. One who was here all along is only quickly there again */
static void come(ag_monster *m) { m->arrives = !m->shown_at || !(dm_on && m->actor), m->beam = m->arrives ? 0 : .58f; }
/* A second wall in view: whoever stands there is there as well, and so are the things to pick up. He waits until you turn to him */
static void side_step(ar_game *g, int i, uint32_t ms, uint32_t dt) {
    ag_monster *m = &g->m[i];
    const bool gone = !m->alive && ms - m->dead_at >= gone_ms(m);
    m->wind_at = m->burst = 0;
    if (m->fire_at) m->fire_at = ms + 700;
    if (sky_hide(g, i) || (gone && !m->drop_at)) { m->vis = 0; return; }
    m->sight += m->sight < 6;
    if (m->sight < 3) return;
    if (m->vis <= 0 && g->hold_side) return;
    if (m->vis <= 0 && !gone) {
        if (!m->shown_at || ms - m->shown_at > AG_AWAY_MS) come(m);
        float X[3];
        where(g, i, ms, X);
        const ad_spot a = spot_at(g, &g->spose, X, m, NULL);
        if (!a.ok || a.fx < -20 || a.fx > 660) return;
    }
    m->vis = m->vis + (float)dt / 150 < 1 ? m->vis + (float)dt / 150 : 1, m->shown_at = ms ? ms : 1;
    if (m->alive && m->beam < 1) {
        if (m->beam <= 0) say_by(g, AGE_BEAM, m->actor);
        m->beam = m->beam + (float)(dt ? dt : 1) / AG_BEAM_MS < 1 ? m->beam + (float)(dt ? dt : 1) / AG_BEAM_MS : 1;
    }
}
static void stores_draw(ar_game *g, uint32_t ms, const ar_se3 *pose, const ad_plane *p, ad_box *all);
static ad_box draw_side(ar_game *g, uint32_t ms, const ad_plane *p, ad_box used) {
    for (int i = 0; i < g->n && g->nbox < 12; i++) {
        const ag_monster *m = &g->m[i];
        if (sky_hide(g, i) || m->wall != g->swall || m->vis <= 0 || m->sight < 3 || (!m->alive && ms - m->dead_at >= gone_ms(m))) continue;
        float X[3];
        where(g, i, ms, X);
        ad_flat fl = {0};
        const ad_spot at = spot_at(g, &g->spose, X, m, &fl);
        if (!at.ok || (g->flat && !fl.ok && !(fl = layer(g, &g->spose, X, m, LAYERS - 1)).ok)) continue;
        used = ad_join(used, draw_one(g, i, ms, &g->spose, &at, &fl, p));
    }
    if (!g->gun) return used;
    used = draw_drops(g, ms, &g->spose, g->swall, p, used);
    if (g->sky.on) {   /* the same places, seen from there */
        const int w = g->wall;
        g->wall = g->swall;
        stores_draw(g, ms, &g->spose, p, &used);
        g->wall = w;
    }
    return used;
}
static void eye_at(const ar_se3 *p, float c[3]) {
    for (int k = 0; k < 3; k++) c[k] = -(p->R[k] * p->t[0] + p->R[3 + k] * p->t[1] + p->R[6 + k] * p->t[2]);
}
/* One you can fly round. He turns to face you, but slowly: be quicker, and you are at his side, and then behind him. s: his own left to right as you see it from in front of him */
static float turn_speed(const ar_game *g, const ag_monster *m);
static void look_at_you(const ar_game *g, ag_monster *m, const ar_se3 *pose, const float X[3], uint32_t dt, uint32_t ms) {
    float c[3], *s = m->side, up = 0;
    const float *u = g->up;
    eye_at(pose, c);
    for (int k = 0; k < 3; k++) c[k] -= X[k], up += c[k] * u[k];
    for (int k = 0; k < 3; k++) c[k] -= up * u[k];
    const float l = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (l < .15f * g->unit) return;   /* right under or over it: no way to tell */
    const float r[3] = {(u[1] * c[2] - u[2] * c[1]) / l, (u[2] * c[0] - u[0] * c[2]) / l, (u[0] * c[1] - u[1] * c[0]) / l};
    const float co = r[0] * s[0] + r[1] * s[1] + r[2] * s[2], si = (c[0] * s[0] + c[1] * s[1] + c[2] * s[2]) / l;   /* how far it still has to turn */
    const float a = atan2f(si, co), most = turn_speed(g, m) * (float)(dt < 100 ? dt + 1 : 100) * .001f;
    const bool new_here = !m->turn_ms || m->turn_ms < m->born;
    const float left = !new_here && most < 1e3f ? (a > most ? a - most : a < -most ? a + most : 0) : 0, cs = cosf(left), sn = sinf(left);
    for (int k = 0; k < 3; k++) s[k] = r[k] * cs + c[k] / l * sn;
    m->turn_ms = ms ? ms : 1, m->turning = fabsf(left) > .12f;
    if (!m->alive) return;   /* he burns the way he stood */
    const int was = m->rot;
    const float eighth = left / .7854f, off = eighth - (float)(was > 4 ? was - 8 : was), near_ = off - 8 * roundf(off / 8);
    if (fabsf(near_) > .62f) m->rot = (uint8_t)((int)roundf(eighth) & 7);   /* and no flickering between two of them */
}
/* 0 = right in front of him, pi = behind him */
static float behind(const ag_monster *m) { return m->turns ? fabsf((float)(m->rot > 4 ? m->rot - 8 : m->rot)) * .7854f : 0; }
/* they rear up, and throw it at where you are at that moment: keep moving and it misses */
static void throw_step(ar_game *g, uint32_t ms, const ar_se3 *pose, const int *ord, int n, const ad_plane *p) {
    float c[3];
    eye_at(pose, c);
    for (int k = 0; k < n; k++) {
        ag_monster *m = &g->m[ord[k]];
        if (!m->alive || m->stag_at || m->beam < 1 || m->vis < 1 || g->down) { m->burst=0; m->fire_at = m->wind_at = 0; continue; }
        if (!m->fire_at) m->fire_at = ms + 1300 + dice(g) % 1200;
        if (!m->actor && m->wind_at && ms - m->wind_at > 900) m->wind_at = 0;
        if ((int32_t)(ms - m->fire_at) < 0) continue;
        float s[3], d2 = 0, X[3];
        where(g, ord[k], ms, X);
        const float *a = m->side, *u = g->up, out[3] = {a[1] * u[2] - a[2] * u[1], a[2] * u[0] - a[0] * u[2], a[0] * u[1] - a[1] * u[0]};
        for (int q = 0; q < 3; q++) s[q] = X[q] + u[q] * m->tall * .5f + out[q] * .12f * g->unit, d2 += (c[q] - s[q]) * (c[q] - s[q]);
        const float d = sqrtf(d2) / g->unit;
        if(m->actor) {
            enemy_attack(g,ord[k],s,c,d,ms,p);
            continue;
        }
        if (!m->wind_at) {
            if (d < .8f || d > (m->life > 0 ? 7 : 5)) m->fire_at = ms + 400;   /* not in your face, and not across the house */
            else m->wind_at = ms ? ms : 1;
            continue;
        }
        if (ms - m->wind_at < WIND_MS) continue;
        m->fire_at=ms+(m->kind==AG_BOSS?1500+dice(g)%900:2600+dice(g)%2000);
        m->wind_at = 0;
        for (int b = 0; b < AG_BALLS; b++) {
            ag_ball *q = &g->ball[b];
            if (q->on) continue;
            float v = d / 1.25f;
            v = v < 1.1f ? 1.1f : v > 2.4f ? 2.4f : v;
            if (m->kind == AG_ZOMBIE) v = 7;   /* a gun: hardly time to get out of the way, but it hurts less */
            memset(q, 0, sizeof *q), q->on = true, q->colour = m->kind == AG_EYE || m->kind == AG_SKULL ? 1 : m->kind == AG_GUARD ? 2 : 0, q->from = m->mu / g->unit, q->at = ms, q->shot = m->kind == AG_ZOMBIE, q->big = m->kind == AG_BOSS;
            q->damage=q->shot?AG_BALL_HURTS/2:q->big?AG_BALL_HURTS*3/2:AG_BALL_HURTS;
            for (int z = 0; z < 3; z++) q->p[z] = s[z], q->v[z] = (c[z] - s[z]) / fmaxf(d,.05f) * v;
            say(g, m->kind == AG_ZOMBIE ? AGE_GAT : AGE_FIRE);
            break;
        }
    }
}
#define BALL_M .24f       /* across */
#define BALL_HIT .27f     /* closer than this to the camera is a hit */
enum { BURST_MS = 85 };
static void balls_step(ar_game *g, uint32_t ms, uint32_t dt, const ar_se3 *pose, const ad_plane *p) {
    float c[3] = {0};
    if (pose) eye_at(pose, c);
    for (int b = 0; b < AG_BALLS; b++) {
        ag_ball *q = &g->ball[b];
        if (!q->on) continue;
        if (q->burst_at) { q->on = ms - q->burst_at < 3 * BURST_MS; continue; }
        if (ms-q->at>5000) { q->on=false; continue; }
        const float t = (float)dt * .001f;
        float v2 = 0, was[3];
        for (int k = 0; k < 3; k++) v2 += q->v[k] * q->v[k];
        if (q->missile && !q->homing && v2 < 36 * g->unit * g->unit)   /* a rocket gathers speed */
            for (int k = 0; k < 3; k++) q->v[k] *= 1 + .9f * t;
        if(q->homing && pose && ms-q->at<1700 && !q->missed) {
            float len2=0;
            for(int k=0;k<3;k++) len2+=(c[k]-q->p[k])*(c[k]-q->p[k]);
            const float scale=2.7f*g->unit/fmaxf(.05f*g->unit,sqrtf(len2));
            for(int k=0;k<3;k++) q->v[k]+=dt*.003f*((c[k]-q->p[k])*scale-q->v[k]);
        }
        for (int k = 0; k < 3; k++) was[k] = q->p[k], q->p[k] += q->v[k] * t;
        if (!pose) continue;
        /* how near did it get on the way, not only where it is now: at five metres a second it is eight centimetres further every picture, and so are you */
        float along = 0, d2 = 0, step2 = 0, at = 0;
        v2 = 0;
        for (int k = 0; k < 3; k++) {
            const float e = q->p[k] - c[k], w = was[k] - c[k], st = q->v[k] * t - g->eye_v[k] * t;
            along += e * q->v[k], v2 += q->v[k] * q->v[k], step2 += st * st, at -= w * st;
        }
        at = step2 > 1e-9f ? fmaxf(0, fminf(1, at / step2)) : 1;
        for (int k = 0; k < 3; k++) { const float e = was[k] - c[k] + (q->v[k] - g->eye_v[k]) * t * at; d2 += e * e; }
        const float r=(q->missile?.30f:BALL_HIT)*g->unit;
        if(!g->down && !q->missed && d2<r*r) {
            q->on=false;
            player_hit(g,q->damage,ms);
            if(q->missile) say(g,AGE_BLAST);
        } else if (along > 0 && !q->missed) q->missed = true, g->score += 50;   /* gone past: well dodged */
        if (along > .6f * g->unit * sqrtf(v2)) q->on = false;
    }
}
static ad_box draw_balls(ar_game *g, uint32_t ms, const ar_se3 *pose, const ad_plane *p, ad_box used) {
    for (int b = 0; b < AG_BALLS; b++) {
        const ag_ball *q = &g->ball[b];
        if (!q->on || q->missed) continue;
        ad_box all = {0, 0, 0, 0};
        const float grown = fminf(1, q->from + (float)(ms - q->at) * .0012f), base = BALL_M * g->unit * (q->big ? 1.5f : 1) * (q->from < 1 ? grown : 1);   /* from a small monster it starts small */
        const float speed = sqrtf(q->v[0] * q->v[0] + q->v[1] * q->v[1] + q->v[2] * q->v[2]) + 1e-4f;
        const int tail = q->burst_at || q->shot ? (q->shot ? 2 : 0) : q->missile ? 7 : 3;
        for (int k = tail; k >= 0; k--) {   /* what it leaves behind first, the oldest at the back */
            const float back = q->missile ? .13f * g->unit * (float)k : q->shot ? speed * .012f * (float)k : speed * .05f * (float)k;
            if (k && back > speed * (float)(ms - q->at) * .001f) continue;   /* it hasn't come from there */
            const bool smoke = q->missile && k > 0;
            const float tall = q->burst_at ? base * 3.6f : smoke ? base * (.55f + .11f * (float)k) : base * (q->shot ? .4f : k ? .8f - .16f * (float)k : 1.25f);
            float X[3], u, v;
            for (int z = 0; z < 3; z++) X[z] = q->p[z] - q->v[z] / speed * back + g->up[z] * (smoke ? .012f * (float)k * g->unit : 0);
            if (!ar_project(&g->lens, pose, X, &u, &v)) continue;
            const float depth = pose->R[6] * X[0] + pose->R[7] * X[1] + pose->R[8] * X[2] + pose->t[2];
            const int most = q->burst_at ? 190 : q->missile ? 92 : 100, span = (int)fminf((float)most, fmaxf(k ? 2 : 6, g->lens.fx * tall / fmaxf(.08f * g->unit, depth)));
            const int flip = (int)(ms / 85 + (uint32_t)(b + k)) & 1;
            if (smoke && !((ms / 34 + (uint32_t)k) & 1) && k > 4) continue;   /* it thins out */
            const int art = q->burst_at ? (q->colour ? FD_PLSEA0 : FD_MISLB0) + (int)((ms - q->burst_at) / BURST_MS) % 3
                          : smoke ? FD_PUFFA0 + (k < 3 ? 0 : k < 5 ? 1 : 2) : q->missile ? FD_MISLA1 : q->colour == 2 ? FD_APLSA0 + flip : q->colour ? FD_BAL2A0 + flip : FD_BAL1A0 + flip;
            all = ad_join(all, fd_sprite(p, art, (int)(u + g->ox), (int)(v + g->oy), span, span));
            if (q->missile && !k && !q->burst_at) all = ad_join(all, fd_sprite(p, FD_MISLB0 + flip, (int)(u + g->ox), (int)(v + g->oy) + span / 5, span * 2 / 3, span * 2 / 3)), all = ad_join(all, fd_sprite(p, art, (int)(u + g->ox), (int)(v + g->oy), span, span));   /* the fire it rides on shows round it */
        }
        if (g->nbox < 2 * AG_MAX) keep(g, all, &used);
    }
    return used;
}
void ag_hide(ar_game *g) {
    g->nbox=g->shown=g->nev=g->ncard=0;
    g->gun_box=(ad_box){0};
    memset(g->hud_box,0,sizeof g->hud_box);
    if(!g->last_ms) return;
    g->last_ms=g->last_shot=g->charge_at=g->spin_at=g->spun_at=0;
    g->lift=0;
    g->want=g->held=g->rocket.on=g->ghost=false;
    g->seen_at=g->seen_from=g->flip_at=g->ram_at=0;
    memset(g->ball,0,sizeof g->ball);
    memset(g->bolt,0,sizeof g->bolt);
    memset(g->splash,0,sizeof g->splash);
    memset(BIT,0,sizeof BIT);
    memset(CHUNK,0,sizeof CHUNK);
    for(int i=0;i<g->n;i++) {
        ag_monster *m=&g->m[i];
        m->wind_at=m->fire_at=m->burst=m->ram_ms=0;
        m->vis=m->beam=0;
    }
}
/* The hit marker, as Battlefield has it (fr0g, 29 Dec: "too intense, make them subtle"): four thin short lines round the crosshair, there and gone. No edge, no jump.
 * A kill is the same in a quiet red and stays a moment longer */
enum { TICK_MS = 110, TICK_KILL_MS = 260 };
static void stroke(const ad_plane *p, int cx, int cy, int from, int to, uint32_t c) {
    for (int q = 0; q < 4; q++)
        for (int i = from; i < to; i++) {
            const int x = q & 1 ? cx + i : cx - 1 - i, y = q & 2 ? cy + i : cy - 1 - i;
            if (x >= p->clip.x0 && x < p->clip.x1 && y >= p->clip.y0 && y < p->clip.y1) p->px[y * p->stride + x] = c;
        }
}
static void draw_tick(ar_game *g, uint32_t ms, float ax, float ay, const ad_plane *p, ad_box *all) {
    if (g->kills < g->tick.kills) g->tick.kills = g->kills, g->tick.at = 0;   /* a new run */
    const bool dead = g->kills > g->tick.kills;
    bool hit = dead;
    for (int i = 0; i < g->n && !hit; i++) hit = g->m[i].hurt_at && (int32_t)(g->m[i].hurt_at - g->tick.seen) > 0;
    if (hit && (dead || !g->tick.at || !g->tick.dead || ms - g->tick.at >= TICK_KILL_MS)) g->tick.at = ms ? ms : 1, g->tick.dead = dead;   /* red is not cut short by the next hit */
    g->tick.seen = ms ? ms : 1, g->tick.kills = g->kills;
    const uint32_t s = ms - g->tick.at, len = g->tick.dead ? TICK_KILL_MS : TICK_MS;
    if (!g->tick.at || s >= len || g->down) return;
    const int cx = (int)(ax + .5f), cy = (int)(ay + .5f), left = (int)(len - s) * 100 / (int)len;   /* the last of it fades: shorter and dimmer */
    const int from = 4, to = from + (g->tick.dead ? 5 : 4) - (left < 20 ? 2 : left < 40 ? 1 : 0), r = to + 2;
    stroke(p, cx, cy, from, to, g->tick.dead ? left < 40 ? 0xff963430u : 0xffc8443cu : left < 40 ? 0xffa8a8a8u : 0xffe4e4e4u);
    keep(g, fit(p, (ad_box){cx - r, cy - r, cx + r, cy + r}), all);
}
static ad_box whole_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float ax, float ay, const ad_plane *p) {
    ad_box used = {0, 0, 0, 0};
    g->nev = 0;
    g->seen_pose = pose != NULL;
    if (pose) {
        float was[3];
        memcpy(was, g->eye, 12), eye_at(pose, g->eye);
        const uint32_t since = ms - g->eye_ms;
        memcpy(g->eye_was, since < 120 && g->eye_wall == g->wall ? was : g->eye, 12);
        for (int k = 0; k < 3; k++) {   /* how fast he flies, for whoever aims at him */
            const float now = since && since < 120 ? (g->eye[k] - was[k]) / (float)since * 1000 : 0;
            g->eye_v[k] = g->eye_wall != g->wall || since >= 120 ? 0 : since ? g->eye_v[k] + (now - g->eye_v[k]) * .15f : g->eye_v[k];
        }
        g->last_pose = *pose, g->eye_ms = ms, g->eye_wall = g->wall, g->eye_on = true;
    }
    if (atomic_load_explicit(&vox_n,memory_order_acquire))
        for (int i = 0; i < g->n; i++) vox_dress(g, i);
    sky_step(g,ms);
    const ag_weapon arm = g->weapon;
    const bool gat = g->gun && arm == AG_MINIGUN, rl = g->gun && arm == AG_ROCKET, keeps = g->gun && GUN[arm].keeps, tap = trigger && !g->held;
    if (g->next != g->asked) g->flip_at = g->last_ms ? (ms ? ms : 1) : 0, g->asked = g->next;
    bool pull;
    if (g->gun && !keeps) {   /* a pull is remembered for a moment, so a quick tap near the end of a reload still counts */
        if (tap) g->want = true, g->want_at = ms;
        if (g->want && ms - g->want_at > 300) g->want = false;
        pull = trigger || g->want;
    } else
        pull = trigger && (keeps || !g->held || ms - g->last_shot >= FIRE_MS * 2);   /* tap for speed, hold to keep firing */
    g->let_go = g->let_go && trigger;
    if (g->let_go) g->want = pull = false;
    g->held = trigger, g->nbox = g->shown = 0;
    g->ncard = 0;
    g->hud_box[0] = g->hud_box[1] = g->hud_box[2] = g->hud_box[3] = g->hud_box[4] = (ad_box){0, 0, 0, 0};
    if (g->down) {
        const uint32_t s = ms - g->over_at;
        if ((tap && s >= 1500) || s >= AG_DOWN_MS) g->let_go = trigger, new_run(g), say(g, AGE_AGAIN);
        g->want = pull = false;
    } else if (g->gun && tap && !ag_can(g, arm) && g->lift >= 1 && (keeps || !g->last_shot || ms - g->last_shot >= GUN[arm].every)) {
        g->want = pull = false;
        if (g->over_at && ms - g->over_at >= 1500) g->let_go = true, new_run(g), say(g, AGE_AGAIN);
        else say(g, AGE_EMPTY);
    }
    if (gat && pull && g->lift >= 1) {   /* the barrels turn as long as it's held, loaded or not */
        if (!g->spin_at) g->spin_at = ms ? ms : 1;
        g->spun_at = ms ? ms : 1;
    } else
        g->spin_at = 0;
    if (!g->last_ms)   /* the first picture: the clock is never the same twice */
        for (int i = (g->rng ^= ms * 2654435761u, g->rng |= 1, 0); i < g->n; i++)
            if (g->m[i].any) other_kind(g, &g->m[i]), g->m[i].hp = KIND[g->m[i].kind].hp;
    trigger |= g->opt.trigger && g->gun && g->on_him && !g->down;
    if (g->opt.trigger && g->on_him) pull |= trigger && !g->let_go;
    const bool ready = !g->gun ? pose != NULL && (!g->last_shot || ms - g->last_shot >= FIRE_MS)
                     : gat     ? g->spin_at && ms - g->spin_at >= AG_SPIN_MS && (!g->last_shot || ms - g->last_shot >= AG_GAT_MS)
                     : rl      ? g->lift >= 1 && !g->rocket.on && (!g->last_shot || ms - g->last_shot >= AG_ROCKET_MS)
                               : g->lift >= 1 && (!g->last_shot || ms - g->last_shot >= GUN[arm].every);
    const bool fire = arm!=AG_SAW && !sawing(g, ms) && (!g->sky.on || g->gun) && !g->sky.rage_at && pull && ready && (!g->gun || ag_can(g, arm));
    if (fire) {   /* the minigun keeps its own beat: 100 ms a bullet even though the screen comes round every 17 or 20 */
        const uint32_t due = g->last_shot + GUN[arm].every;
        g->last_shot = keeps && g->last_shot && ms - due < GUN[arm].every / 2u ? due : ms ? ms : 1;
        g->shots++, g->want = false;
        if (g->gun && !g->opt.ammo) g->ammo[GUN[arm].pool] -= GUN[arm].cost;
        static const uint8_t BANG[AG_WEAPONS] = {AGE_SHOT, AGE_GAT, AGE_LAUNCH, AGE_SUPER, AGE_PLASMA, AGE_CHARGE};
        say(g, !g->gun ? AGE_SHOT : (ag_event)BANG[arm]);
        if (g->gun && arm == AG_BFG) g->charge_at = ms ? ms : 1;
    }
    for (int i = 0; i < g->n && g->respawn_ms; i++) {
        ag_monster *m = &g->m[i];
        if (sky_boss(g, m) || sky_hide(g,i) || m->alive || m->drop_at) continue;   /* a monster never comes back on top of what the last one left, */
        static const uint8_t SOON[4] = {130, 100, 75, 50};
        if (ms - m->dead_at < (g->sky.on ? g->respawn_ms * SOON[g->opt.skill & 3] / 100 : g->respawn_ms * (m->kind == AG_BOSS ? 6 : 1)) || (g->sky.on && to_him(g, i, ms) < 1.0f)) continue;   /* nor in your face */
        if (!m->actor && g->gun && !m->plain && (m->any ? dice(g) % 5 < 2 && gift(g, i, ms) : (dice(g) & 1) && leave(g, i, ms))) {   /* you need something: every other time that comes instead of the monster */
            m->treat = true, m->vis = 0;
            continue;
        }
        if (m->any) other_kind(g, m);
        m->nhit=m->drip_at=m->ram_ms=m->shown_at=0;
        m->turn_ms=0, m->rot=0;
        m->burst=m->item=m->seen_ms=0;
        m->plain = false, m->alive = true, m->hp = full_hp(m), m->stag_at = 0, m->hurt_at = 0, m->beam = 0, m->gibbed = m->rammed = false, m->fire_at = m->wind_at = 0, m->lean = m->lean_v = m->squash = m->squash_v = m->burnt = 0, go_clear(&WOUND[i]), g->alive++;
    }
    const bool loose = g->charge_at && ms - g->charge_at >= AG_CHARGE_MS;   /* the BFG has wound up: off it goes */
    if (loose) g->charge_at = 0, say(g, AGE_BFG);
    if (g->gun && (!fire || g->sky.on)) drops_step(g, ms);
    const uint32_t dt = g->last_ms && ms - g->last_ms < 100 ? ms - g->last_ms : 0;
    rocket_step(g, ms);
    if (g->gun) bolt_step(g, ms);
    if (g->gun) ram_step(g, ms, p);
    gore_step(g, ms, dt);
    const uint32_t slow = g->ram_at && ms - g->ram_at < 160 ? (dt * 2 + 4) / 5 : dt;   /* flown into one: for a moment everything hangs in the air */
    chunks_step(g, ms, slow);
    bits_step(g, ms, slow);
    if (g->side_on && pose && g->swall == g->wall) g->side_on = false;
    /* what was in view a moment ago thins out where it was */
    const bool gone_by = g->ghost && !(pose && g->gwall == g->wall);
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (pose && m->wall == g->wall) continue;
        if (g->side_on && m->wall == g->swall) { side_step(g, i, ms, dt); continue; }
        if(m->actor) {
            m->wind_at=m->fire_at=m->burst=0;
        }
        m->vis = gone_by && m->wall == g->gwall ? m->vis - (float)dt / AG_FADE_MS : 0;
        if (m->vis < 0) m->vis = 0;
    }
    if (gone_by && !(g->side_on && g->gwall == g->swall)) used = draw_ghosts(g, ms, p, used);
    if (g->side_on) used = draw_side(g, ms, p, used);
    if (pose && g->ball_wall != g->wall) {   /* another wall, another map */
        for (int i = 0; i < AG_BALLS; i++) g->ball[i].on = false;
        g->ball_wall = g->wall;
    }
    const bool boss_here = g->sky.on;
    if (g->hostile || boss_here) balls_step(g, ms, dt, pose, p);
    if (!pose) {
        g->on_him = false;
        if (fire && rl) launch(g, ms, NULL, ax, ay, NULL, 0, NULL, NULL);
        if ((fire && arm == AG_PLASMA) || loose) bolt(g, ms, loose ? AG_BFG : arm, NULL);
        if (g->gun) used = draw_shots(g, ms, NULL, ax, ay, p, used), draw_tick(g, ms, ax, ay, p, &used);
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
    float camera[3];
    eye_at(pose,camera);
    ad_spot at[AG_MAX];
    ad_flat fl[AG_MAX];
    int ord[AG_MAX], n = 0;
    for (int i = 0; i < g->n; i++) {
        ag_monster *m = &g->m[i];
        if (m->wall != g->wall) continue;
        if (sky_hide(g,i)) continue;
        const bool gone = !m->alive && ms - m->dead_at >= gone_ms(m);
        if (gone && !m->drop_at) continue;
        if (mask >> i & 1) m->sight += m->sight < 6;
        else m->sight -= m->sight > 0;
        if (gone) {   /* what it left thins out and comes back like the monsters do */
            m->vis = m->vis + (float)dt / 150 < 1 ? m->vis + (float)dt / 150 : 1, m->shown_at = ms ? ms : 1;
            continue;
        }
        if (m->sight < 3) { m->wind_at=m->burst=0; continue; }
        if(m->actor && m->seen_ms && ms-m->seen_ms>160) {
            m->wind_at=m->burst=m->fire_at=0;
        }
        float X[3];
        where(g, i, ms, X);
        if (m->turns && m->alive) look_at_you(g, m, pose, X, dt, ms);
        at[i] = spot_at(g, pose, X, m, &fl[i]);
        if (!at[i].ok) { m->wind_at=m->burst=0; continue; }
        if (g->flat && !fl[i].ok) {
            fl[i] = layer(g, pose, X, m, LAYERS - 1);
            if (!fl[i].ok) { m->wind_at=m->burst=0; continue; }
        }
        /* it beams in where you can see it: once its middle is in the picture. A short absence only fades back */
        const float mx = (at[i].fx + at[i].hx) * .5f, my = (at[i].fy + at[i].hy) * .5f;
        bool outside=mx<p->clip.x0 || mx>=p->clip.x1 || my<p->clip.y0 || my>=p->clip.y1;
        if((outside || g->hold) && m->vis<=0) continue;
        if(m->actor && outside) {
            m->wind_at=m->burst=0;
            m->fire_at=ms+400;
        }
        if (m->vis <= 0 && (!m->shown_at || ms - m->shown_at > AG_AWAY_MS)) come(m), m->vis = 1;
        m->vis = m->vis + (float)dt / 150 < 1 ? m->vis + (float)dt / 150 : 1, m->shown_at = ms ? ms : 1;
        if (m->alive && m->beam < 1) {
            if (m->beam <= 0) say_by(g, AGE_BEAM, m->actor);
            if (m->beam <= 0 && m->kind == AG_BOSS) say_by(g, AGE_ROAR, m->actor);
            m->beam = m->beam + (float)(dt ? dt : 1) / AG_BEAM_MS < 1 ? m->beam + (float)(dt ? dt : 1) / AG_BEAM_MS : 1;
        }
        m->seen_ms=ms;
        int j = n++;
        for (; j && at[ord[j - 1]].dist < at[i].dist; j--) ord[j] = ord[j - 1];   /* far ones first */
        ord[j] = i;
    }
    if ((g->hostile || boss_here) && g->gun) throw_step(g, ms, pose, ord, n,p);
    if (g->gun && (g->sky.rage_at || (arm==AG_SAW && (g->next==AG_SAW || !ag_can(g,g->next)))) &&
        !g->down && ms-g->sky.saw_at>=120) {
        for(int k=n-1;k>=0;k--) {
            const int i=ord[k];
            ag_monster *m=&g->m[i];
            const ad_spot *a=&at[i];
            if(!m->alive || boss(m) || m->beam<.5f || m->vis<.5f) continue;
            float u,v,point[3];
            if(!dm_hit(m,&fl[i],ax,ay,ms,6,&u,&v)) continue;
            if(to_him(g,i,ms)>(g->sky.rage_at?1.05f:.80f)) continue;
            where(g,i,ms,point);
            for(int j=0;j<3;j++) point[j]+=g->up[j]*(1-v)*m->tall;
            g->sky.saw_at=ms;
            say(g,AGE_SAW);
            m->last_hit[0]=u;
            m->last_hit[1]=v;
            lands(g);
            if(!sky_boss(g,m) && (g->sky.rage_at || m->hp<=40)) g->ram_xy[0]=ax, g->ram_xy[1]=ay-20, g->ram_boss=false, g->ram_at=ms?ms:1, kill_one(g,i,ms,a->dist,point,AG_SAW);
            else harm(g,i,ms,40,0,NULL,6,AG_SAW);
            break;
        }
    }
    if (g->sky.on && g->gun) stores_draw(g,ms,pose,p,&used);
    /* 11.3: what they throw can't be shot down, as in Doom: bullets, rockets and blasts go through it. Get out of its way */
    if (loose || (fire && arm == AG_PLASMA)) {
        float end[3];
        aim(g, ms, pose, ax, ay, ord, n, at, fl, end);
        bolt(g, ms, loose ? AG_BFG : arm, end);
    } else if (fire && rl) launch(g, ms, pose, ax, ay, ord, n, at, fl);
    else if (fire && arm != AG_BFG) {
        for (int k = n - 1; k >= 0; k--) {   /* nearest first */
            ag_monster *m = &g->m[ord[k]];
            const ad_sprite *art = &KIND[m->kind].art[picture(m, ms)];
            float X[3];
            where(g, ord[k], ms, X);
            const ad_solid so = fl[ord[k]].ok ? solid(g, pose, X, m, at[ord[k]].dist, ms) : (ad_solid){{.ok = false}, {.ok = false}};
            uint32_t off = 0;
            const int hits = !m->alive || m->beam < .5f ? 0 : g->gun ? blast(g, m, &off, &KIND[m->kind].art[4], &at[ord[k]], &fl[ord[k]], &so, ax, ay, ms, gat ? 1 : arm == AG_SUPER ? 20 : 10, gat ? 8 : arm == AG_SUPER ? 24 : 23)   /* against the flinch it goes into, so every mark sits on the body */
                                          : fl[ord[k]].ok ? ad_hit_flat(art, &fl[ord[k]], ax, ay) : ad_hit(art, &at[ord[k]], ax, ay);
            if (!hits) continue;
            lands(g);
            const bool fresh = spared(g, m);
            /* Damage and cosmetic cuts are independent. Each pellet rolls 5, 10 or 15. */
            int damage=0;
            for(int pellet=0;pellet<hits;pellet++) damage+=5*(1+(int)(dice(g)%3));
            m->hurt_at=ms?ms:1;
            m->hp-=worth(m,damage);
            if ((fresh || boss(m) || sky_boss(g, m)) && m->hp <= 0) m->hp = 1;   /* never past the staggering: he is to have his chance */
            sky_hold(g,m);
            reels(g, m, ms, arm);
            if (g->gun && fl[ord[k]].ok) {
                const float *h = m->hit[(m->nhit - 1) % 24];
                blood(g, ord[k], ms, h[0], h[1], gat ? 3 : 14);
            }
            if (!is_card(m) && solid_kind(m->kind) && m->hp > 0) off |= overdue(g, ord[k]);
            if (off && m->hp > 0) tear(g, ord[k], ms, off);
            if (m->hp > 0) {
                g->score += 10;
                say_by(g, AGE_HIT, m->actor);
            } else {
                float c[3], X2[3], close = at[ord[k]].dist < 1.1f * g->unit && !gat && !solid_kind(m->kind);   /* a shotgun in its face */
                eye_at(pose, c);
                for (int q = 0; q < 3; q++) X2[q] = X[q] + g->up[q] * m->tall * .5f + (c[q] - X[q]) * .4f;
                kill_one(g, ord[k], ms, at[ord[k]].dist, close ? X2 : NULL, arm);
            }
            break;
        }
    }
    for (int k = 0; k < n; k++) {
        const ad_box b = draw_one(g, ord[k], ms, pose, &at[ord[k]], &fl[ord[k]], p);
        if (b.x1 > b.x0 && b.y1 > b.y0) g->shown++;
        used = ad_join(used, b);
    }
    g->on_him = false;   /* for whoever lets the gun do the shooting: is there somebody under the crosshair now? */
    for (int k = 0; k < n && !g->on_him; k++) {
        const ag_monster *m = &g->m[ord[k]];
        float u, v;
        g->on_him = is_card(m) && m->alive && m->beam >= 1 && !(m->stag_at && sky_boss(g, m)) && dm_hit(m, &fl[ord[k]], ax, ay, ms, 2, &u, &v);
    }
    if (g->gun) used = draw_drops(g, ms, pose, g->wall, p, used), used = draw_balls(g, ms, pose, p, used), used = draw_bits(g, ms, pose, p, used), used = draw_shots(g, ms, pose, ax, ay, p, used), draw_tick(g, ms, ax, ay, p, &used);
    return gun_last(g, ms, p, used, g->shown > 0);
}

/* Among the small ones round a post everything that is so many metres is less: how near they come back to you, how big what they throw is and how near it has to be to hit, how far the saw reaches */
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float ax, float ay, const ad_plane *p) {
    const float full = g->unit;
    for (int i = 0; i < g->n; i++) if (g->m[i].pack && g->m[i].wall == g->wall) { g->unit = full * AG_SMALL; break; }
    const ad_box used = whole_frame(g, ms, pose, trigger, ax, ay, p);
    g->unit = full;
    return used;
}
