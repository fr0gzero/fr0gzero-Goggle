/*
 * fr0gOS 6.6 Spray: 4-1's HUD, sprayed onto a dark wall (Tom's FR0GZERO spray kit).
 *
 * Every letter is painted on along its own stroke paths (strokes.json from the kit): a reveal map per glyph and size
 * says when the nozzle passes each pixel, so the paint builds along the stroke with a soft edge while a mist puff
 * rides the nozzle and throws a few speckles. When a value changes, only the characters that changed are redone:
 * the old paint fades, the new one is sprayed over it. Big readouts sometimes run a drip. Bars spray out from the
 * left with mist at the head and fade back when they drop; the four little cells drain and charge; the sticks are
 * a bright paint dot dragging a fading mist trail, splattering when they hit the gate. At boot the panels are
 * sprayed round their edges and every label follows.
 *
 * Two canvases per resolution (one per bar), each over a base layer (wall + panels) that dirty rectangles restore
 * from. Only what moves is redrawn, and only its rectangle is invalidated.
 */
#include "fr0g_spray.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "spray_assets.inc"

#define HX(h) lv_color_hex(h)
#define P_GREEN 0x91FF00
#define P_MINT 0x24F5AD
#define P_AMBER 0xFFB000
#define P_RED 0xFF3845
#define P_WHITE 0xFFFFFF
#define P_CYAN 0x31DFFF
#define P_PINK 0xFF49B3
#define P_VIOLET 0xB699FF
#define P_DIM 0x8C8F96
#define P_DARK 0x3A3C42

static inline float clampf_(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float cut_lo = -1e9f;   // stamps: also draw only right of (or below) this, px
static inline int nibv(const uint8_t *b, int i) { return (b[i >> 1] >> ((i & 1) * 4)) & 15; }
static uint32_t now;
static uint32_t hash32(uint32_t x) {
    x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
    return x;
}

// ---------------------------------------------------------------- surfaces
typedef struct {
    lv_color_t *b, *base;   // what's shown; wall + panels underneath, restored from
    int w, h;
    lv_obj_t *cv;
    bool argb;              // the pop surface over the picture: transparent base
    int cx0, cy0, cx1, cy1; // what put() may touch now (a damaged rectangle, or all of it)
} surf_t;
static void clip(surf_t *s, int x0, int y0, int x1, int y1) {
    s->cx0 = x0 < 0 ? 0 : x0, s->cy0 = y0 < 0 ? 0 : y0, s->cx1 = x1 > s->w ? s->w : x1, s->cy1 = y1 > s->h ? s->h : y1;
}

static inline void put(surf_t *s, int x, int y, lv_color_t c, int a) {   // a 0..255
    if (x < s->cx0 || y < s->cy0 || x >= s->cx1 || y >= s->cy1 || a <= 1)
        return;
    lv_color_t *p = &s->b[y * s->w + x];
    if (a > 255)
        a = 255;
    if (!s->argb) {
        *p = lv_color_mix(c, *p, (lv_opa_t)a);
        return;
    }
    const int da = p->ch.alpha, na = a + da * (255 - a) / 255;
    if (na <= 0)
        return;
    lv_color_t o = lv_color_mix(c, *p, (lv_opa_t)(a * 255 / na));
    o.ch.alpha = (uint8_t)na;
    *p = o;
}
static void restore(surf_t *s, int x0, int y0, int x1, int y1) {
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > s->w)
        x1 = s->w;
    if (y1 > s->h)
        y1 = s->h;
    for (int y = y0; y < y1; y++)
        memcpy(&s->b[y * s->w + x0], &s->base[y * s->w + x0], sizeof(lv_color_t) * (x1 - x0));
}
static void inval(surf_t *s, int x0, int y0, int x1, int y1) {
    lv_area_t a;
    lv_obj_get_coords(s->cv, &a);
    lv_area_t r = {a.x1 + (x0 < 0 ? 0 : x0), a.y1 + (y0 < 0 ? 0 : y0), a.x1 + (x1 > s->w ? s->w : x1) - 1, a.y1 + (y1 > s->h ? s->h : y1) - 1};
    if (r.x2 >= r.x1 && r.y2 >= r.y1)
        lv_obj_invalidate_area(s->cv, &r);
}

// a 4-bit stamp (w x h master) drawn into a box, bilinear, coverage times alpha
static void stamp(surf_t *s, const uint8_t *nb, int mw, int mh, float x, float y, float w, float h, lv_color_t c, float alpha,
                  float cut_x /* draw only left of this, px; <0 = all */) {
    const int x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + w), y1 = (int)ceilf(y + h);
    for (int yy = y0; yy < y1; yy++) {
        const float my = (yy + 0.5f - y) / h * mh - 0.5f;
        const int iy = (int)floorf(my);
        const float fy = my - iy;
        if (iy < -1 || iy >= mh)
            continue;
        for (int xx = x0; xx < x1; xx++) {
            float cut = clampf_(xx + 1 - cut_lo);
            if (cut_x >= 0)
                cut *= clampf_(cut_x - xx);
            if (cut <= 0)
                continue;
            const float mx = (xx + 0.5f - x) / w * mw - 0.5f;
            const int ix = (int)floorf(mx);
            const float fx = mx - ix;
            if (ix < -1 || ix >= mw)
                continue;
            float v = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const int px = ix + i, py = iy + j;
                    if (px < 0 || py < 0 || px >= mw || py >= mh)
                        continue;
                    v += nibv(nb, py * mw + px) * (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
                }
            if (v > 0.2f)
                put(s, xx, yy, c, (int)(v * 17 * alpha * cut));
        }
    }
}
// vertical use of the horizontal spray lines: sample transposed
static void stamp_v(surf_t *s, const uint8_t *nb, int mw, int mh, float x, float y, float w, float h, lv_color_t c, float alpha, float cut_y) {
    const int x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + w), y1 = (int)ceilf(y + h);
    for (int yy = y0; yy < y1; yy++) {
        float cut = clampf_(yy + 1 - cut_lo);
        if (cut_y >= 0)
            cut *= clampf_(cut_y - yy);
        if (cut <= 0)
            continue;
        const int px = (int)((yy + 0.5f - y) / h * mw);
        if (px < 0 || px >= mw)
            continue;
        for (int xx = x0; xx < x1; xx++) {
            const int py = (int)((xx + 0.5f - x) / w * mh);
            if (py < 0 || py >= mh)
                continue;
            const int v = nibv(nb, py * mw + px);
            if (v > 0)
                put(s, xx, yy, c, (int)(v * 17 * alpha * cut));
        }
    }
}
static void disc(surf_t *s, float cx, float cy, float r, lv_color_t c, float a) {
    for (int y = (int)floorf(cy - r - 1); y <= (int)ceilf(cy + r + 1); y++)
        for (int x = (int)floorf(cx - r - 1); x <= (int)ceilf(cx + r + 1); x++) {
            const float cov = r + 0.5f - hypotf(x + 0.5f - cx, y + 0.5f - cy);
            if (cov > 0)
                put(s, x, y, c, (int)(255 * a * clampf_(cov)));
        }
}
static void mist(surf_t *s, int which, float cx, float cy, float r, lv_color_t c, float a) {
    stamp(s, SP_MIST[which % 6], 32, 32, cx - r, cy - r, 2 * r, 2 * r, c, a, -1);
}

// ---------------------------------------------------------------- glyphs at a size, with their reveal maps
typedef struct {
    uint8_t g;
    uint16_t cap;
    int w, h;          // cell px
    float sc;          // px per master px
    uint8_t *a, *t;    // coverage; when the nozzle reaches it (0..240, 255 never)
    int np;
    int16_t *px, *py;  // stroke points in cell px
    uint8_t *pt;       // their time 0..240
} gc_t;
#define NGC 400   // glyphs at a size; the least recently drawn makes way when it's full
#define GCAP 72   // largest cap, px
static gc_t gcache[NGC];
static int ngc;
static int16_t gmap[SPG_N][GCAP + 1];   // (glyph, cap) -> cache slot + 1
static uint32_t gused[NGC];
static int gidx(char c) {
    for (int i = 0; i < SPG_N; i++)
        if (SPG_M[i].ch == (uint8_t)c)
            return i;
    return -1;
}
static gc_t *gget(int g, int cap) {
    if (g < 0 || g >= SPG_N || cap < 1 || cap > GCAP)
        return NULL;
    if (gmap[g][cap]) {
        const int i = gmap[g][cap] - 1;
        gused[i] = now | 1;
        return &gcache[i];
    }
    int slot = ngc;
    if (ngc >= NGC) {   // full: the one drawn longest ago goes
        slot = 0;
        for (int i = 1; i < NGC; i++)
            if (gused[i] < gused[slot])
                slot = i;
        gc_t *o = &gcache[slot];
        gmap[o->g][o->cap] = 0;
        free(o->a), free(o->t), free(o->px), free(o->py), free(o->pt);
        memset(o, 0, sizeof(*o));
    }
    gc_t *c = &gcache[slot];
    const float sc = cap / (float)SPG_CAP;
    c->g = (uint8_t)g, c->cap = (uint16_t)cap, c->sc = sc;
    c->w = (int)ceilf(SPG_W * sc) + 4, c->h = (int)ceilf(SPG_H * sc) + 4;
    c->a = malloc(c->w * c->h), c->t = malloc(c->w * c->h);
    const spg_meta_t *m = &SPG_M[g];
    c->np = m->np;
    c->px = malloc(sizeof(int16_t) * (m->np ? m->np : 1)), c->py = malloc(sizeof(int16_t) * (m->np ? m->np : 1));
    c->pt = malloc(m->np ? m->np : 1);
    if (!c->a || !c->t || !c->px || !c->py || !c->pt)
        return NULL;
    const uint8_t *nb = SPG_A[g];
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++) {
            const float mx = (x - 2 + 0.5f) / sc - 0.5f, my = (y - 2 + 0.5f) / sc - 0.5f;
            const int ix = (int)floorf(mx), iy = (int)floorf(my);
            const float fx = mx - ix, fy = my - iy;
            float v = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const int qx = ix + i, qy = iy + j;
                    if (qx < 0 || qy < 0 || qx >= SPG_W || qy >= SPG_H)
                        continue;
                    v += nibv(nb, qy * SPG_W + qx) * (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
                }
            c->a[y * c->w + x] = (uint8_t)(v * 17 > 255 ? 255 : v * 17);
            c->t[y * c->w + x] = 255;
        }
    // stroke points: arc length across all strokes (pen-up jumps don't count) -> time 0..240
    float tot = 0;
    for (int i = 1; i < m->np; i++) {
        const uint8_t *p = SPG_P[m->p0 + i], *q = SPG_P[m->p0 + i - 1];
        if (p[0] != 255)
            tot += hypotf((float)(p[1] - q[1]), (float)(p[2] - q[2]));
    }
    float acc = 0;
    for (int i = 0; i < m->np; i++) {
        const uint8_t *p = SPG_P[m->p0 + i];
        if (i && p[0] != 255) {
            const uint8_t *q = SPG_P[m->p0 + i - 1];
            acc += hypotf((float)(p[1] - q[1]), (float)(p[2] - q[2]));
        }
        c->px[i] = (int16_t)lrintf(p[1] * 0.5f * sc + 2), c->py[i] = (int16_t)lrintf(p[2] * 0.5f * sc + 2);
        c->pt[i] = (uint8_t)(tot > 0 ? 240 * acc / tot : 0);
    }
    // splat a brush along the strokes: each pixel takes the earliest time the nozzle came within reach
    const float R = 8.0f * sc + 1.0f;
    for (int i = 0; i < m->np; i++) {
        const int cx = c->px[i], cy = c->py[i], r = (int)ceilf(R);
        for (int y = cy - r; y <= cy + r; y++)
            for (int x = cx - r; x <= cx + r; x++) {
                if ((unsigned)x >= (unsigned)c->w || (unsigned)y >= (unsigned)c->h)
                    continue;
                const float d = hypotf((float)(x - cx), (float)(y - cy));
                if (d > R)
                    continue;
                const int v = c->pt[i] + (int)(d / R * 14);
                uint8_t *t = &c->t[y * c->w + x];
                if (v < *t)
                    *t = (uint8_t)(v > 254 ? 254 : v);
            }
    }
    for (int i = 0; i < c->w * c->h; i++)   // overspray out of reach of the brush lands at the end
        if (c->a[i] && c->t[i] == 255)
            c->t[i] = 244;
    if (slot == ngc)
        ngc++;
    gmap[g][cap] = (int16_t)(slot + 1), gused[slot] = now | 1;
    return c;
}
static float gadv(int g, float sc) { return (SPG_M[g].rx - SPG_M[g].lx) * sc; }

// draw glyph g with its left ink at x, baseline y. mode: p = spray progress (>=1 done), fade = 1 full .. 0 gone
static void gdraw(surf_t *s, gc_t *c, float x, float y, lv_color_t col, float p, float fade, uint32_t seed) {
    const spg_meta_t *m = &SPG_M[c->g];
    const int ox = (int)lrintf(x - m->lx * c->sc - 2), oy = (int)lrintf(y - SPG_BASE * c->sc - 2);
    const int pr = (int)(p * 240), soft = 16;
    for (int yy = 0; yy < c->h; yy++)
        for (int xx = 0; xx < c->w; xx++) {
            const int i = yy * c->w + xx, a = c->a[i];
            if (!a)
                continue;
            int cov = a;
            if (p < 1.2f) {
                const int d = pr - c->t[i];
                if (d <= 0)
                    continue;
                if (d < soft)
                    cov = cov * d / soft;
            }
            put(s, ox + xx, oy + yy, col, (int)(cov * fade));
        }
    if (p > 0 && p < 1 && c->np > 0 && fade > 0.5f) {   // the nozzle: a mist puff, brighter than the paint, and a few speckles
        int k = 0;
        while (k < c->np - 1 && c->pt[k] < pr)
            k++;
        const float nx = ox + c->px[k], ny = oy + c->py[k], r = 9.5f * c->sc + 2;
        const lv_color_t hot = lv_color_mix(lv_color_white(), col, 90);
        mist(s, (int)(seed + k), nx, ny, r * 1.4f, hot, 0.55f);
        for (int j = 0; j < 4; j++) {
            const uint32_t h = hash32(seed * 977 + k * 31 + j + (now / 33) * 7);
            const float an = (h & 1023) / 1023.0f * 6.2831853f, rr = r * (0.5f + ((h >> 10) & 255) / 255.0f * 1.4f);
            disc(s, nx + cosf(an) * rr, ny + sinf(an) * rr, 0.6f + ((h >> 18) & 3) * 0.25f * c->sc, col, 0.75f);
        }
    }
}

// ---------------------------------------------------------------- items
enum { K_TEXT, K_BAR, K_ICON, K_BATT, K_PIPS, K_STICK };
typedef struct {
    char ch, old;
    float x, ox;
    uint32_t t0, tf;   // spray start, fade start (0 = none)
    uint16_t dur;
    uint8_t drip;      // 0 none, else length factor
    uint32_t dt0;
    int16_t dx, dy;    // drip origin, px from the glyph's left ink / baseline
} slot_t;
#define NSL 20
typedef struct {
    uint8_t used, side, kind, align, drips, stag;   // stag: % of a letter's spray time before the next one starts
    int16_t x, y, w, h;   // anchor (text: x edge and baseline) or box, px
    int16_t r0x, r0y, r1x, r1y;   // dirty rectangle, px
    uint16_t cap, dur, hold, fade;
    lv_color_t col, col_drawn;
    char cur[NSL + 1], pend[NSL + 1];
    bool has_pend, dirty;
    uint32_t last_change;
    slot_t sl[NSL];
    int n;
    // bars, batteries, pips, icons
    float v, shown, pk;   // target, shown, peak marker (bars)
    uint32_t t_in;        // spray-in start (icons, batteries, pips) or grow start
    int icon, sub;        // icon id; sub = stick index / line stamp / pip count
    uint32_t hit_t[4];    // stick: gate hits
    bool need, growing, chg;   // redraw this tick; bar's head spraying; cell charging
    float lv, sx, sy;          // cell level; stick position
    int lit;                   // pips lit
} item_t;
#define NIT 72

typedef struct {
    surf_t sf[3];   // left bar, right bar, the pop over the picture
    item_t it[NIT];
    int nit;
    float s;
    int BAR, SW, SH;
    bool on, made;
    uint32_t intro;   // when the bars were first shown: panels spray round, labels follow
    float intro_q;    // how far round the panels are (-1: the wall isn't laid yet)
    float nzx[12], nzy[12];   // the panels' nozzles during the intro (x < 0: not spraying)
    // panels (sprayed into the base)
    struct {
        uint8_t side;
        int16_t x0, y0, x1, y1;
        uint8_t line;
    } pn[12];
    int npn;
    bool base_done;
    // sticks' paint trails
    float tx[2][24], ty[2][24];
    uint32_t t_last;
    int pop_it;
    float amt[4];   // the four little cells' shown charge
} spray_t;
static spray_t SP[2];

#define S_(v) ((int)lrintf((v) * u->s))
static item_t *it_new(spray_t *u, int side, int kind) {
    if (u->nit >= NIT)
        return &u->it[NIT - 1];
    item_t *it = &u->it[u->nit++];
    memset(it, 0, sizeof(*it));
    it->used = 1, it->side = (uint8_t)side, it->kind = (uint8_t)kind, it->dirty = true;
    return it;
}
// text: x = left edge (align 0) or right edge (align 1), baseline y, cap and widest width in 720 units
static item_t *tx_new(spray_t *u, int side, float x, float y, float cap, float wmax, int align, uint32_t col, int dur, int hold, bool drips) {
    item_t *it = it_new(u, side, K_TEXT);
    it->x = (int16_t)S_(x), it->y = (int16_t)S_(y), it->cap = (uint16_t)S_(cap), it->align = (uint8_t)align;
    it->col = it->col_drawn = HX(col), it->dur = (uint16_t)dur, it->hold = (uint16_t)hold, it->fade = 110, it->drips = drips, it->stag = 35;
    const int W = S_(wmax), c = it->cap;
    it->r0x = (int16_t)(align ? it->x - W - c / 4 : it->x - c / 3);
    it->r1x = (int16_t)(align ? it->x + c / 3 : it->x + W + c / 4);
    it->r0y = (int16_t)(it->y - c * 1.42f - 3);
    it->r1y = (int16_t)(it->y + c * 0.3f + 3 + (drips ? c * 0.75f : 0));
    return it;
}
static item_t *box_new(spray_t *u, int side, int kind, float x, float y, float w, float h, uint32_t col) {
    item_t *it = it_new(u, side, kind);
    it->x = (int16_t)S_(x), it->y = (int16_t)S_(y), it->w = (int16_t)S_(w), it->h = (int16_t)S_(h), it->col = it->col_drawn = HX(col);
    const int pad = S_(4);
    it->r0x = (int16_t)(it->x - pad), it->r0y = (int16_t)(it->y - pad), it->r1x = (int16_t)(it->x + it->w + pad), it->r1y = (int16_t)(it->y + it->h + pad);
    return it;
}

// lay a string out: x of each character's left ink, px
static int layout(const item_t *it, const char *t, float *xs) {
    const float sc = it->cap / (float)SPG_CAP, gap = it->cap * 0.1f, sp = it->cap * 0.42f;
    int n = 0;
    float w = 0;
    for (const char *p = t; *p && n < NSL; p++, n++) {
        const int g = gidx(*p);
        xs[n] = w;
        w += (g < 0 ? sp : gadv(g, sc)) + gap;
    }
    w -= gap;
    if (it->align)
        for (int i = 0; i < n; i++)
            xs[i] += it->x - w;
    else
        for (int i = 0; i < n; i++)
            xs[i] += it->x;
    return n;
}

// set a text: only the characters that change are redone - the old one fades while the new one is sprayed over it
static void tx_set(item_t *it, const char *t) {
    char nt[NSL + 1];
    snprintf(nt, sizeof(nt), "%s", t ? t : "");
    for (char *p = nt; *p; p++)   // the kit is capitals only
        if (*p >= 'a' && *p <= 'z')
            *p = (char)(*p - 32);
    if (!strcmp(nt, it->cur) && !it->has_pend)
        return;
    if (!strcmp(nt, it->cur)) {
        it->has_pend = false;
        return;
    }
    if (it->hold && now - it->last_change < it->hold) {   // fast numbers: hold each value long enough to read
        snprintf(it->pend, sizeof(it->pend), "%s", nt), it->has_pend = true;
        return;
    }
    it->has_pend = false, it->last_change = now;
    float xs[NSL];
    const int n = layout(it, nt, xs);
    const int on = it->n;
    // compare from the anchored end, so a right-aligned number keeps its units digit in place
    slot_t ns[NSL];
    memset(ns, 0, sizeof(ns));
    int changed = 0;
    for (int i = 0; i < n; i++) {
        const int j = it->align ? on - (n - i) : i;   // the old slot in the same place
        slot_t *o = (j >= 0 && j < on) ? &it->sl[j] : NULL;
        slot_t *d = &ns[i];
        d->ch = nt[i], d->x = xs[i];
        if (o && o->ch == nt[i] && fabsf(o->x - xs[i]) < 0.6f && !o->tf) {
            *d = *o, d->x = xs[i];   // unchanged: keep its paint (and its drip)
            continue;
        }
        d->old = o ? o->ch : 0, d->ox = o ? o->x : xs[i], d->tf = (o && o->ch && o->ch != ' ') ? now : 0;
        if (o && o->ch == nt[i]) {   // same character, moved: no spray, just there
            d->old = 0, d->tf = 0, d->t0 = now - 2000, d->dur = 1;
            continue;
        }
        d->t0 = now + (d->tf ? 40 : 0) + changed * it->dur * it->stag / 100;   // a word sprays along, one letter after another
        d->dur = (uint16_t)(it->dur * (0.85f + (hash32(now + i) & 63) / 210.0f));
        if (it->drips && (hash32(now * 13 + i * 7 + nt[i]) % 100) < 28)
            d->drip = (uint8_t)(6 + hash32(now + i) % 10);
        changed++;
    }
    // gone characters: append fading ghosts after the new ones
    int m = n;
    for (int j = 0; j < on && m < NSL; j++) {
        const int i = it->align ? j - (on - n) : j;
        if (i >= 0 && i < n)
            continue;
        if (!it->sl[j].ch || it->sl[j].ch == ' ' || it->sl[j].t0 == 0xFFFFFFFF)
            continue;
        slot_t *d = &ns[m++];
        memset(d, 0, sizeof(*d));
        d->ch = 0, d->old = it->sl[j].ch, d->ox = it->sl[j].x, d->tf = now, d->t0 = 0xFFFFFFFF;
    }
    memcpy(it->sl, ns, sizeof(ns));
    it->n = m;
    snprintf(it->cur, sizeof(it->cur), "%s", nt);
    it->dirty = true;
}
static void tx_col(item_t *it, lv_color_t c) {
    if (it->col.full != c.full)
        it->col = c, it->dirty = true;
}

// does an item still animate?
static bool tx_anim(const item_t *it) {
    if (it->has_pend)
        return true;
    for (int i = 0; i < it->n; i++) {
        const slot_t *l = &it->sl[i];
        if (l->tf && now - l->tf < it->fade)
            return true;
        if (l->t0 != 0xFFFFFFFF && l->ch && (int32_t)(now - l->t0) < l->dur + 40)
            return true;
        if (l->drip && l->t0 != 0xFFFFFFFF && (int32_t)(now - l->t0 - l->dur) < 900)
            return true;
    }
    return false;
}
// before drawing: fades that have run out go (one more clean draw), finished ghosts drop out
static void tx_update(item_t *it) {
    int m = 0;
    for (int i = 0; i < it->n; i++) {
        slot_t *l = &it->sl[i];
        if (l->tf && now - l->tf >= it->fade)
            l->tf = 0, l->old = 0, it->dirty = true;
        if (l->ch || l->tf)
            it->sl[m++] = *l;
    }
    it->n = m;
}
static void tx_render(spray_t *u, item_t *it) {
    surf_t *s = &u->sf[it->side];
    const float sc = it->cap / (float)SPG_CAP;
    for (int i = 0; i < it->n; i++) {
        slot_t *l = &it->sl[i];
        if (l->old && l->old != ' ' && l->tf) {   // the old paint fading
            const float q = (float)(now - l->tf) / it->fade;
            const int g = gidx(l->old);
            gc_t *c = g >= 0 ? gget(g, it->cap) : NULL;
            if (c && q < 1)
                gdraw(s, c, l->ox, it->y, it->col_drawn, 9, 1 - q, 0);
        }
        if (!l->ch || l->ch == ' ' || l->t0 == 0xFFFFFFFF)
            continue;
        const int32_t e = (int32_t)(now - l->t0);
        if (e < 0)
            continue;
        const float p = e >= l->dur ? 9 : (float)e / l->dur;
        const int g = gidx(l->ch);
        gc_t *c = g >= 0 ? gget(g, it->cap) : NULL;
        if (!c)
            continue;
        gdraw(s, c, l->x, it->y, it->col, p, 1, (uint32_t)(i * 131 + l->ch));
        if (l->drip && p >= 1 && c->np) {   // a drip runs from the lowest bit of the letter
            if (!l->dt0) {
                int best = 0;
                for (int k = 0; k < c->np; k++)
                    if (c->py[k] > c->py[best] || (c->py[k] == c->py[best] && (hash32(k) & 1)))
                        best = k;
                l->dx = (int16_t)(c->px[best] - 2 - SPG_M[g].lx * sc), l->dy = (int16_t)(c->py[best] - 2 - SPG_BASE * sc);
                l->dt0 = now | 1;
            }
            const float q = clampf_((now - l->dt0) / 850.0f), L = it->cap * 0.08f * l->drip * (1 - (1 - q) * (1 - q));
            const float dw = fmaxf(2, it->cap * 0.14f);
            if (L > 1)
                stamp(s, SP_DRIP[(l->ch + i) & 3], 12, 48, l->x + l->dx - dw / 2, it->y + l->dy - dw * 0.3f, dw, L + dw * 0.6f, it->col, 0.95f, -1);
        }
    }
}

// a horizontal spray bar: grows with mist at the head, falls back fading; optional peak tick
static void bar_update(item_t *it, float dt) {
    const float grow = 2.8f;   // full widths a second, sprayed
    it->growing = it->v > it->shown;
    if (it->growing)
        it->shown = fminf(it->v, it->shown + grow * dt);
    else
        it->shown += (it->v - it->shown) * (1 - expf(-dt / 0.12f));
}
static void bar_render(spray_t *u, item_t *it) {
    surf_t *s = &u->sf[it->side];
    stamp(s, SP_LINE[it->sub % 3], 256, 24, it->x, it->y, it->w, it->h, HX(P_DARK), 0.55f, -1);   // the dry trace
    const float cut = it->x + it->w * clampf_(it->shown);
    stamp(s, SP_LINE[it->sub % 3], 256, 24, it->x, it->y, it->w, it->h, it->col, 1, cut);
    if (it->growing && it->shown > 0.01f)
        mist(s, (int)(now / 40), cut, it->y + it->h / 2.0f, it->h * 1.3f + 2, lv_color_mix(lv_color_white(), it->col, 80), 0.6f);
    if (it->pk > it->shown + 0.02f) {
        const float px = it->x + it->w * clampf_(it->pk);
        stamp(s, SP_DRIP[1], 12, 48, px - it->h * 0.35f, it->y - it->h * 0.3f, it->h * 0.7f, it->h * 1.9f, HX(P_AMBER), 0.9f, -1);
    }
}
static bool bar_anim(const item_t *it) { return fabsf(it->v - it->shown) > 0.002f; }

// an icon sprayed in from its centre out
static void icon_render(spray_t *u, item_t *it) {
    surf_t *s = &u->sf[it->side];
    const float q = it->t_in ? clampf_((now - it->t_in) / 320.0f) : 0;
    if (q > 0) {
        const float cx = it->x + it->w / 2.0f, cy = it->y + it->h / 2.0f, R = hypotf(it->w, it->h) * 0.55f * q;
        const uint8_t *nb = SP_ICON[it->icon];
        for (int yy = it->y; yy < it->y + it->h; yy++)
            for (int xx = it->x; xx < it->x + it->w; xx++) {
                const float d = hypotf(xx + 0.5f - cx, yy + 0.5f - cy);
                if (d > R + 2)
                    continue;
                const int mx = (int)((xx - it->x + 0.5f) / it->w * 32), my = (int)((yy - it->y + 0.5f) / it->h * 32);
                if (mx < 0 || my < 0 || mx > 31 || my > 31)
                    continue;
                const int v = nibv(nb, my * 32 + mx);
                if (v)
                    put(s, xx, yy, it->col, (int)(v * 17 * clampf_((R + 2 - d) / 3)));
            }
        if (q < 1)
            mist(s, (int)(now / 50), cx + cosf(q * 9) * R * 0.6f, cy + sinf(q * 9) * R * 0.6f, it->w * 0.35f, lv_color_mix(lv_color_white(), it->col, 90), 0.5f);
    }
}
static bool icon_anim(const item_t *it) { return it->t_in && now - it->t_in < 360; }

// a little cell: the battery icon, filled to its charge with a bright edge while it charges
static void batt_render(spray_t *u, item_t *it) {
    surf_t *s = &u->sf[it->side];
    const float level = it->lv;
    const bool charging = it->chg;
    const float q = it->t_in ? clampf_((now - it->t_in) / 320.0f) : 0;
    stamp(s, SP_ICON[SPI_BATTERY], 32, 32, it->x, it->y - it->h * 0.6f, it->w, it->h * 2.2f, HX(P_WHITE), 0.9f * q, it->x + it->w * q);
    // the inside of the kit's battery: about 16..74 % across, 36..64 % down (of the stretched stamp)
    const float ix0 = it->x + it->w * 0.16f, ix1 = it->x + it->w * 0.74f, iy0 = it->y + it->h * 0.18f, iy1 = it->y + it->h * 0.82f;
    const float fx = ix0 + (ix1 - ix0) * clampf_(level) * q;
    for (int yy = (int)iy0; yy < (int)ceilf(iy1); yy++)
        for (int xx = (int)ix0; xx < (int)ceilf(fx); xx++) {
            const uint32_t h = hash32(xx * 73856093u ^ yy * 19349663u);
            put(s, xx, yy, it->col, 200 + (h & 55));
        }
    if (charging && level > 0.02f && level < 0.98f)
        mist(s, (int)(now / 40), fx, (iy0 + iy1) / 2, it->h * 0.6f, lv_color_white(), 0.55f);
}

// five pips: sprayed dots, lit to the charge
static void pips_render(spray_t *u, item_t *it) {
    surf_t *s = &u->sf[it->side];
    const float step = it->w / 5.0f, r = fminf(step * 0.42f, it->h * 0.6f);
    for (int i = 0; i < 5; i++) {   // a lit pip is a sprayed dot with its own mist; an empty one a dark spot
        const float x = it->x + step * (i + 0.5f), y = it->y + it->h / 2.0f;
        if (i < it->lit)
            mist(s, i + it->sub, x, y, r * 1.6f, it->col, 0.55f), disc(s, x, y, r * 0.72f, it->col, 1);
        else
            disc(s, x, y, r * 0.6f, HX(P_DARK), 0.9f);
    }
}

// a stick: a bright paint dot dragging a fading mist trail; a splatter where it hits the gate; throttle veil
static void stick_update(item_t *it, float sx, float sy) {
    const float e[4] = {sx, -sx, sy, -sy};
    for (int j = 0; j < 4; j++) {
        if (e[j] > 0.95f && !(it->hit_t[j] && now - it->hit_t[j] < 2000))
            it->hit_t[j] = now | 1;
        if (e[j] < 0.85f && it->hit_t[j] && now - it->hit_t[j] > 450)
            it->hit_t[j] = 0;
    }
    it->sx = sx, it->sy = sy;
}
static void stick_render(spray_t *u, item_t *it) {
    surf_t *s = &u->sf[it->side];
    const int k = it->sub;
    const float sx = it->sx, sy = it->sy;
    const float m = it->w * 0.09f, half = it->w / 2.0f - m, halfy = it->h / 2.0f - m, cx = it->x + it->w / 2.0f, cy = it->y + it->h / 2.0f;
    const float X = cx + sx * half, Y = cy - sy * halfy;
    if (k == 0)   // throttle: the wall darkens a touch with fresh paint from the floor up to the throttle line
        for (int yy = (int)Y; yy < it->y + it->h - 2; yy += 2)
            for (int xx = it->x + 3; xx < it->x + it->w - 3; xx++)
                put(s, xx, yy, it->col, 22);
    // gate hits: a splatter on the edge
    const float e[4] = {sx, -sx, sy, -sy};
    for (int j = 0; j < 4; j++) {
        if (it->hit_t[j] && (k == 1 || j != 3)) {
            const float q = clampf_((now - it->hit_t[j]) / 450.0f), a = e[j] > 0.9f ? 0.9f : 0.9f * (1 - q);
            const float hx = j == 0 ? it->x + it->w - 2 : j == 1 ? it->x + 2 : X, hy = j == 2 ? it->y + 2 : j == 3 ? it->y + it->h - 2 : Y;
            const float r = it->w * 0.13f * (0.7f + 0.3f * q);
            stamp(s, SP_SPLAT[(j + k * 2) % 6], 32, 32, hx - r, hy - r, 2 * r, 2 * r, it->col, a, -1);
        }
    }
    // crosshair: faint dashes through the dot
    for (int xx = it->x + 4; xx < it->x + it->w - 4; xx += 5)
        put(s, xx, (int)Y, HX(P_DIM), 70), put(s, xx + 1, (int)Y, HX(P_DIM), 70);
    for (int yy = it->y + 4; yy < it->y + it->h - 4; yy += 5)
        put(s, (int)X, yy, HX(P_DIM), 70), put(s, (int)X, yy + 1, HX(P_DIM), 70);
    // the trail: mist puffs, fading and shrinking back along the path
    const float R = it->w * 0.075f;
    for (int i = 23; i >= 1; i--) {
        const float t = 1 - i / 24.0f;
        const float x = cx + u->tx[k][i] * half, y = cy - u->ty[k][i] * halfy;
        if (fabsf(x - X) + fabsf(y - Y) < 1.5f)
            continue;
        mist(s, i, x, y, R * (0.5f + 0.8f * t), it->col, 0.18f + 0.5f * t * t);
    }
    // the dot: a soft halo, the paint, a hot core
    mist(s, (int)(now / 70), X, Y, R * 2.1f, it->col, 0.6f + 0.15f * sinf(now / 380.0f));
    disc(s, X, Y, R * 0.75f, it->col, 1);
    disc(s, X - R * 0.2f, Y - R * 0.2f, R * 0.32f, lv_color_white(), 0.85f);
}
static void render(spray_t *u, item_t *it) {
    switch (it->kind) {
    case K_TEXT: tx_render(u, it); break;
    case K_BAR: bar_render(u, it); break;
    case K_ICON: icon_render(u, it); break;
    case K_BATT: batt_render(u, it); break;
    case K_PIPS: pips_render(u, it); break;
    default: stick_render(u, it); break;
    }
}
// redraw what changed: each changed item's rectangle is put back from the base, then every item that reaches into
// it is drawn again, clipped to it, so neighbours that overlap never cut each other
static void composite(spray_t *u, bool full) {
    for (int side = 0; side < 3; side++) {
        surf_t *s = &u->sf[side];
        for (int i = 0; i < u->nit; i++) {
            item_t *d = &u->it[i];
            if (d->side != side || !(d->need || full))
                continue;
            const int x0 = full ? 0 : d->r0x, y0 = full ? 0 : d->r0y, x1 = full ? s->w : d->r1x, y1 = full ? s->h : d->r1y;
            clip(s, x0, y0, x1, y1);
            if (s->cx1 <= s->cx0 || s->cy1 <= s->cy0)
                continue;
            restore(s, s->cx0, s->cy0, s->cx1, s->cy1);
            for (int j = 0; j < u->nit; j++) {
                item_t *o = &u->it[j];
                if (o->side == side && o->r0x < s->cx1 && o->r1x > s->cx0 && o->r0y < s->cy1 && o->r1y > s->cy0)
                    render(u, o);
            }
            inval(s, s->cx0, s->cy0, s->cx1, s->cy1);
            if (full)
                break;   // one pass covers the whole surface
        }
        clip(s, 0, 0, s->w, s->h);
    }
    for (int i = 0; i < u->nit; i++)
        u->it[i].need = u->it[i].dirty = false, u->it[i].col_drawn = u->it[i].col;
}

// ---------------------------------------------------------------- the base: wall + panels (sprayed round at boot)
static void wall_fill(spray_t *u, int side, lv_color_t *dst) {
    const int W = u->BAR, H = u->SH;
    const uint8_t *nb = SP_WALL[side];
    for (int y = 0; y < H; y++) {
        const float my = (y + 0.5f) * SP_WALL_H / H - 0.5f;
        const int iy = my < 0 ? 0 : (int)my >= SP_WALL_H ? SP_WALL_H - 1 : (int)my;
        for (int x = 0; x < W; x++) {
            const int ix = (int)((x + 0.5f) * SP_WALL_W / W);
            const int v = SP_WALL_LO + nibv(nb, iy * SP_WALL_W + (ix < SP_WALL_W ? ix : SP_WALL_W - 1)) * (SP_WALL_HI - SP_WALL_LO) / 15;
            dst[y * W + x] = lv_color_make((uint8_t)v, (uint8_t)v, (uint8_t)v);
        }
    }
}
// a panel: four spray lines round a box, sprayed clockwise from the top left. Draws the stretch of the way round
// from q0 to q1 (fractions) into the base, so the intro adds a little each frame; gives the nozzle's position
static void panel_draw(spray_t *u, int i, float q0, float q1, float *hx, float *hy) {
    surf_t *s = &u->sf[u->pn[i].side];
    lv_color_t *keep = s->b;
    s->b = s->base;   // panels live in the base
    const int x0 = u->pn[i].x0, y0 = u->pn[i].y0, x1 = u->pn[i].x1, y1 = u->pn[i].y1, th = S_(7), ln = u->pn[i].line;
    const float W = (float)(x1 - x0), H = (float)(y1 - y0), P = 2 * (W + H), d0 = q0 * P, d1 = q1 * P;
    const lv_color_t c = HX(P_WHITE);
    const float a = 0.85f;
    for (int k = 0; k < 4; k++) {   // the four runs: where each starts along the way round
        const float st = k == 0 ? 0 : k == 1 ? W : k == 2 ? W + H : 2 * W + H, len = k & 1 ? H : W;
        const float a0 = fmaxf(d0, st) - st, a1 = fminf(d1, st + len) - st;   // this run's new stretch
        if (a1 <= a0)
            continue;
        if (k == 0)
            cut_lo = x0 + a0, stamp(s, SP_LINE[ln % 3], 256, 24, x0, y0 - th / 2.0f, W, th, c, a, x0 + a1);
        else if (k == 1)
            cut_lo = y0 + a0, stamp_v(s, SP_LINE[(ln + 1) % 3], 256, 24, x1 - th / 2.0f, y0, th, H, c, a, y0 + a1);
        else if (k == 2)
            cut_lo = x1 - a1, stamp(s, SP_LINE[(ln + 2) % 3], 256, 24, x0, y1 - th / 2.0f, W, th, c, a, x1 - a0);
        else
            cut_lo = y1 - a1, stamp_v(s, SP_LINE[ln % 3], 256, 24, x0 - th / 2.0f, y0, th, H, c, a, y1 - a0);
    }
    cut_lo = -1e9f;
    s->b = keep;
    const float d = fminf(d1, P);
    *hx = d < W ? x0 + d : d < W + H ? x1 : d < 2 * W + H ? x1 - (d - W - H) : x0;
    *hy = d < W ? y0 : d < W + H ? y0 + (d - W) : d < 2 * W + H ? y1 : y1 - (d - 2 * W - H);
}
static void panel(spray_t *u, int side, float x0, float y0, float x1, float y1) {
    if (u->npn >= 12)
        return;
    u->pn[u->npn].side = (uint8_t)side;
    u->pn[u->npn].x0 = (int16_t)S_(x0), u->pn[u->npn].y0 = (int16_t)S_(y0), u->pn[u->npn].x1 = (int16_t)S_(x1), u->pn[u->npn].y1 = (int16_t)S_(y1);
    u->pn[u->npn].line = (uint8_t)u->npn;
    u->npn++;
}

// ---------------------------------------------------------------- layout
enum {
    I_NAME, I_FROG, I_MODEL, I_THR_L, I_THR, I_THR_BAR, I_G_L, I_G, I_GPK, I_G_BAR,
    I_SL0, I_SL1, I_STL,
    I_MOT_L, I_QUAD, I_M0, I_M1, I_M2, I_M3, I_MB0, I_MB1, I_MB2, I_MB3,
    I_LOG_L, I_LT0, I_LT1, I_LT2, I_LT3, I_LE0, I_LE1, I_LE2, I_LE3,
    I_WATCH, I_TIME, I_MODE, I_AIR,
    I_QUAD_L, I_DRAW, I_CELL, I_CELL_V, I_B0, I_B1, I_B2, I_B3,
    I_RIC, I_RL, I_RP, I_RV, I_GIC, I_GL, I_GP, I_GV,
    I_SIG, I_LQ_L, I_LQ, I_DBM, I_TEMP_IC, I_TEMP,
    I_SR0, I_SR1, I_STR,
    I_SPEC0, I_SPEC1, I_SPEC2, I_BRAND, I_POP, I_POP2,
    I_COUNT
};
static item_t *I[2][I_COUNT];

void spray_create(int f, lv_obj_t *root) {
    spray_t *u = &SP[f];
    memset(u, 0, sizeof(*u));
    u->s = f ? 1.5f : 1.0f, u->BAR = f ? 240 : 160, u->SW = f ? 1920 : 1280, u->SH = f ? 1080 : 720;
    for (int side = 0; side < 3; side++) {
        surf_t *s = &u->sf[side];
        s->w = side < 2 ? u->BAR : S_(600), s->h = side < 2 ? u->SH : S_(92), s->argb = side == 2;
        s->b = calloc((size_t)s->w * s->h, sizeof(lv_color_t)), s->base = calloc((size_t)s->w * s->h, sizeof(lv_color_t));
        if (!s->b || !s->base)
            return;
        clip(s, 0, 0, s->w, s->h);
        s->cv = lv_canvas_create(root);
        lv_canvas_set_buffer(s->cv, s->b, s->w, s->h, s->argb ? LV_IMG_CF_TRUE_COLOR_ALPHA : LV_IMG_CF_TRUE_COLOR);
        lv_obj_set_pos(s->cv, side == 0 ? 0 : side == 1 ? u->SW - u->BAR : u->BAR + S_(24), side == 2 ? S_(20) : 0);
        lv_obj_add_flag(s->cv, LV_OBJ_FLAG_HIDDEN);
    }
    item_t **A = I[f];
    // ---- left bar (720 units; the spray kit's capitals run about 1.1 cap a letter, so the widths are measured)
    A[I_NAME] = tx_new(u, 0, 14, 50, 38, 104, 0, P_GREEN, 300, 0, true);
    A[I_FROG] = box_new(u, 0, K_ICON, 120, 16, 30, 30, P_GREEN), A[I_FROG]->icon = SPI_FROG;
    A[I_MODEL] = tx_new(u, 0, 14, 78, 10, 130, 0, P_WHITE, 170, 0, false);
    panel(u, 0, 6, 88, 154, 218);
    A[I_THR_L] = tx_new(u, 0, 16, 108, 10, 40, 0, P_DIM, 150, 0, false);
    A[I_THR] = tx_new(u, 0, 146, 138, 30, 114, 1, P_WHITE, 95, 110, false);
    A[I_THR_BAR] = box_new(u, 0, K_BAR, 16, 146, 128, 11, P_GREEN), A[I_THR_BAR]->sub = 0;
    A[I_G_L] = tx_new(u, 0, 16, 186, 10, 12, 0, P_VIOLET, 150, 0, false);
    A[I_G] = tx_new(u, 0, 31, 186, 20, 62, 0, P_WHITE, 110, 160, false);
    A[I_GPK] = tx_new(u, 0, 146, 186, 9, 54, 1, P_VIOLET, 130, 0, false);
    A[I_G_BAR] = box_new(u, 0, K_BAR, 16, 196, 128, 9, P_VIOLET), A[I_G_BAR]->sub = 1;
    panel(u, 0, 6, 228, 154, 432);
    A[I_SL0] = tx_new(u, 0, 14, 246, 9, 62, 0, P_WHITE, 90, 120, false);
    A[I_SL1] = tx_new(u, 0, 146, 246, 9, 70, 1, P_WHITE, 90, 120, false);
    A[I_STL] = box_new(u, 0, K_STICK, 12, 254, 136, 170, P_GREEN), A[I_STL]->sub = 0;
    panel(u, 0, 6, 442, 154, 552);
    A[I_MOT_L] = tx_new(u, 0, 16, 458, 9, 90, 0, P_DIM, 150, 0, false);
    A[I_QUAD] = box_new(u, 0, K_ICON, 61, 474, 38, 38, P_WHITE), A[I_QUAD]->icon = SPI_QUAD;
    static const float MY[4] = {484, 484, 532, 532};
    for (int k = 0; k < 4; k++) {
        A[I_M0 + k] = tx_new(u, 0, k & 1 ? 146 : 14, MY[k], 11, 42, k & 1, P_WHITE, 90, 260, false);
        A[I_MB0 + k] = box_new(u, 0, K_BAR, k & 1 ? 104 : 14, MY[k] + 5, 42, 6, P_GREEN), A[I_MB0 + k]->sub = k;
    }
    panel(u, 0, 6, 562, 154, 706);
    A[I_LOG_L] = tx_new(u, 0, 16, 578, 9, 40, 0, P_DIM, 150, 0, false);
    for (int k = 0; k < 4; k++) {
        A[I_LT0 + k] = tx_new(u, 0, 16, 602 + k * 26, 8, 30, 0, P_DIM, 120, 0, false);
        A[I_LE0 + k] = tx_new(u, 0, 50, 602 + k * 26, 10, 96, 0, P_WHITE, 160, 0, false);
    }
    // ---- right bar
    A[I_WATCH] = box_new(u, 1, K_ICON, 10, 18, 26, 26, P_WHITE), A[I_WATCH]->icon = SPI_STOPWATCH;
    A[I_TIME] = tx_new(u, 1, 148, 48, 30, 108, 1, P_WHITE, 220, 0, true);
    A[I_MODE] = tx_new(u, 1, 14, 80, 16, 92, 0, P_WHITE, 200, 0, false);
    A[I_AIR] = tx_new(u, 1, 146, 80, 12, 40, 1, P_PINK, 200, 0, false);
    panel(u, 1, 6, 92, 154, 246);
    A[I_QUAD_L] = tx_new(u, 1, 16, 108, 8, 36, 0, P_DIM, 150, 0, false);
    A[I_DRAW] = tx_new(u, 1, 146, 108, 8, 86, 1, P_DIM, 110, 400, false);
    A[I_CELL] = tx_new(u, 1, 16, 144, 28, 100, 0, P_WHITE, 230, 400, true);
    A[I_CELL_V] = tx_new(u, 1, 120, 144, 13, 16, 0, P_DIM, 200, 0, false);
    for (int k = 0; k < 4; k++)
        A[I_B0 + k] = box_new(u, 1, K_BATT, 16 + k * 33, 166, 29, 13, P_GREEN);
    for (int k = 0; k < 2; k++) {
        const float y = 204 + k * 28;
        A[k ? I_GIC : I_RIC] = box_new(u, 1, K_ICON, 14, y - 15, 18, 18, P_DIM), A[k ? I_GIC : I_RIC]->icon = k ? SPI_GOGGLES : SPI_RADIO;
        A[k ? I_GL : I_RL] = tx_new(u, 1, 36, y, 9, 32, 0, P_DIM, 150, 0, false);
        A[k ? I_GP : I_RP] = box_new(u, 1, K_PIPS, 70, y - 10, 36, 9, P_GREEN), A[k ? I_GP : I_RP]->sub = k * 3;
        A[k ? I_GV : I_RV] = tx_new(u, 1, 146, y, 11, 36, 1, P_WHITE, 120, 400, false);
    }
    panel(u, 1, 6, 256, 154, 320);
    A[I_SIG] = box_new(u, 1, K_ICON, 12, 264, 20, 20, P_GREEN), A[I_SIG]->icon = SPI_SIGNAL;
    A[I_LQ_L] = tx_new(u, 1, 36, 284, 9, 20, 0, P_DIM, 150, 0, false);
    A[I_LQ] = tx_new(u, 1, 116, 286, 20, 58, 1, P_WHITE, 120, 250, false);
    A[I_DBM] = tx_new(u, 1, 16, 310, 8, 64, 0, P_DIM, 120, 500, false);
    A[I_TEMP_IC] = box_new(u, 1, K_ICON, 96, 294, 14, 18, P_DIM), A[I_TEMP_IC]->icon = SPI_THERMOMETER;
    A[I_TEMP] = tx_new(u, 1, 146, 310, 12, 34, 1, P_WHITE, 140, 600, false);
    panel(u, 1, 6, 330, 154, 534);
    A[I_SR0] = tx_new(u, 1, 14, 348, 9, 70, 0, P_WHITE, 90, 120, false);
    A[I_SR1] = tx_new(u, 1, 146, 348, 9, 68, 1, P_WHITE, 90, 120, false);
    A[I_STR] = box_new(u, 1, K_STICK, 12, 356, 136, 170, P_CYAN), A[I_STR]->sub = 1;
    for (int k = 0; k < 2; k++) {   // the sticks' rectangles are their boxes: their splatters stay inside
        item_t *it = A[k ? I_STR : I_STL];
        it->r0x = it->x, it->r0y = it->y, it->r1x = (int16_t)(it->x + it->w), it->r1y = (int16_t)(it->y + it->h);
    }
    A[I_SPEC0] = tx_new(u, 1, 14, 604, 8, 136, 0, P_DIM, 150, 0, false);
    A[I_SPEC1] = tx_new(u, 1, 14, 624, 8, 136, 0, P_DIM, 150, 0, false);
    A[I_SPEC2] = tx_new(u, 1, 14, 644, 8, 136, 0, P_DIM, 150, 0, false);
    A[I_BRAND] = tx_new(u, 1, 16, 690, 14, 128, 0, P_GREEN, 260, 0, true);
    // ---- the pop over the picture (transparent surface)
    A[I_POP] = tx_new(u, 2, 10, 50, 32, 560, 0, P_RED, 120, 0, true);   // pops land fast: ~0.4 s for "AIR MODE ON"
    A[I_POP2] = tx_new(u, 2, 12, 82, 13, 300, 0, P_CYAN, 100, 0, false);
    A[I_POP]->stag = A[I_POP2]->stag = 20;
    for (int k = I_POP; k <= I_POP2; k++) {
        A[k]->fade = 380, A[k]->r0x = 0, A[k]->r1x = (int16_t)u->sf[2].w;
        A[k]->r0y = (int16_t)(k == I_POP ? 0 : S_(62)), A[k]->r1y = (int16_t)(k == I_POP ? S_(62) : u->sf[2].h);
    }
    u->made = true;
}

void spray_show(int f, bool on) {
    spray_t *u = &SP[f];
    if (!u->made)
        return;
    for (int i = 0; i < 3; i++)
        if (lv_obj_has_flag(u->sf[i].cv, LV_OBJ_FLAG_HIDDEN) == on) {
            if (on)
                lv_obj_clear_flag(u->sf[i].cv, LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(u->sf[i].cv, LV_OBJ_FLAG_HIDDEN);
        }
    if (on && !u->on)
        u->intro = 0;   // the next tick sprays everything on again
    u->on = on;
}

static void rpm_txt(char *b, size_t n, int r) {
    if (r < 300)
        snprintf(b, n, "0");
    else
        snprintf(b, n, "%d.%d", r / 1000, r % 1000 / 100);
}
static lv_color_t pct_col(float p, bool low) { return low ? HX(P_RED) : p <= 0.25f ? HX(P_AMBER) : HX(P_GREEN); }

void spray_tick(int f, uint32_t ms, const spray_in_t *in) {
    spray_t *u = &SP[f];
    if (!u->made || !u->on)
        return;
    static uint32_t last[2];
    const float dt = last[f] && ms > last[f] ? fminf((ms - last[f]) / 1000.0f, 0.1f) : 0.016f;
    last[f] = ms;
    now = ms;
    item_t **A = I[f];
    // ---- intro: the panels spray round, then the labels go on one after another
    bool full = false;
    if (!u->intro) {
        u->intro = ms | 1, u->base_done = false, u->intro_q = -1;
        for (int i = 0; i < u->nit; i++) {
            item_t *it = &u->it[i];
            it->n = 0, it->cur[0] = 0, it->has_pend = false, it->last_change = 0, it->shown = 0, it->t_in = 0, it->dirty = true;
        }
    }
    const int ia = (int)(ms - u->intro);
    if (!u->base_done) {
        if (u->intro_q < 0) {   // a clean wall
            for (int side = 0; side < 2; side++)
                wall_fill(u, side, u->sf[side].base);
            u->intro_q = 0;
        }
        const float q = clampf_(ia / 900.0f), span = 1 - 0.035f * 11;
        for (int i = 0; i < u->npn; i++) {   // each panel a little behind the one before
            const float lag = i * 0.035f, p0 = clampf_((u->intro_q - lag) / span), p1 = clampf_((q - lag) / span);
            panel_draw(u, i, p0, p1, &u->nzx[i], &u->nzy[i]);
            if (p1 >= 1 || p1 <= 0)
                u->nzx[i] = -1;
        }
        u->intro_q = q;
        if (q >= 1 && ia > 1000)
            u->base_done = true;
        full = true;
    }
    const bool live = ia > 350;   // items start spraying once the panels are on their way
    if (!live)
        return;
    // the order things arrive at boot: stagger by item index
    char b[40];
    // ---- texts
    #define SET(id, str) do { if (ia > 350 + (id) * 22) tx_set(A[id], str); } while (0)
    SET(I_NAME, in->name);
    SET(I_MODEL, in->model);
    SET(I_THR_L, "THR");
    snprintf(b, sizeof(b), "%d%%", in->thr);
    SET(I_THR, b);
    SET(I_G_L, "G");
    snprintf(b, sizeof(b), "%d.%d", in->g10 / 10, in->g10 % 10);
    SET(I_G, b);
    if (in->gpk10 > 12)
        snprintf(b, sizeof(b), "PK %d.%d", in->gpk10 / 10, in->gpk10 % 10);
    else
        b[0] = 0;
    SET(I_GPK, b);
    snprintf(b, sizeof(b), "THR %d", (int)lrintf((in->st[1] + 1) * 50));
    SET(I_SL0, b);
    {
        const int v = (int)lrintf(in->st[0] * 100);
        snprintf(b, sizeof(b), v >= -1 && v <= 1 ? "YAW 0" : "YAW %+d", v);
        SET(I_SL1, b);
    }
    SET(I_MOT_L, "MOTORS K");
    for (int k = 0; k < 4; k++) {
        rpm_txt(b, sizeof(b), in->rpm[k]);
        SET(I_M0 + k, b);
    }
    SET(I_LOG_L, "LOG");
    for (int k = 0; k < 4; k++) {
        if (k < n_ev) {
            char e[24];
            snprintf(e, sizeof(e), "%.23s", EV[k].e);
            char *md = strstr(e, " MODE");
            if (md)
                *md = 0;
            for (char *p = e; *p; p++)
                if (*p >= 'a' && *p <= 'z')
                    *p -= 32;
            snprintf(b, sizeof(b), "%d:%02d", EV[k].tenths / 600, (EV[k].tenths / 10) % 60);
            SET(I_LT0 + k, b);
            snprintf(b, sizeof(b), "%s%s%s", e, EV[k].v[0] ? " " : "", EV[k].v);
            SET(I_LE0 + k, b);
            const bool bad = strstr(EV[k].e, "CRASH") || strstr(EV[k].e, "IMPACT") || strstr(EV[k].e, "LOST"), pb = strstr(EV[k].e, "PB") != NULL;
            tx_col(A[I_LE0 + k], HX(bad ? P_RED : pb ? P_VIOLET : !strcmp(EV[k].v, "ON") ? P_GREEN : P_WHITE));
        } else
{
            SET(I_LT0 + k, "");
            SET(I_LE0 + k, "");
        }
    }
    {
        const int sec = in->tenths / 10;
        snprintf(b, sizeof(b), "%d:%02d", sec / 60, sec % 60);
        SET(I_TIME, b);
    }
    {
        const char *md = in->crash ? "CRASH" : !in->armed ? "SAFE" : in->angle ? "ANGLE" : in->horizon ? "HORZ" : "ACRO";
        SET(I_MODE, md);
        tx_col(A[I_MODE], HX(in->crash ? P_AMBER : !in->armed ? P_MINT : P_WHITE));
        SET(I_AIR, in->air && !in->crash ? "AIR" : "");
    }
    SET(I_QUAD_L, "QUAD");
    snprintf(b, sizeof(b), "%d.%dA %dMAH", in->da10 / 10, in->da10 % 10, in->mah);
    SET(I_DRAW, b);
    SET(I_CELL, in->cell && in->cell[0] ? in->cell : "-");
    SET(I_CELL_V, "V");
    {   // the cell beats red when low (colour only, no re-spray)
        const lv_color_t base = in->bat_lvl == 2 ? HX(P_RED) : in->bat_lvl == 1 ? HX(P_AMBER) : HX(P_WHITE);
        tx_col(A[I_CELL], in->beat > 0.02f ? lv_color_mix(HX(P_RED), base, (uint8_t)(255 * clampf_(in->beat))) : base);
    }
    const fr0g_pack_t *pk[2] = {&in->radio, &in->gog};
    for (int k = 0; k < 2; k++) {
        const fr0g_pack_t *p = pk[k];
        const bool low = p->have && p->low;
        SET(k ? I_GL : I_RL, low ? "LOW" : k ? "GOG" : "RAD");
        tx_col(A[k ? I_GL : I_RL], HX(low ? P_RED : P_DIM));
        if (p->have)
            snprintf(b, sizeof(b), "%.1f", p->v);
        else
            snprintf(b, sizeof(b), "-");
        SET(k ? I_GV : I_RV, b);
        tx_col(A[k ? I_GV : I_RV], HX(low ? P_RED : P_WHITE));
    }
    SET(I_LQ_L, "LQ");
    snprintf(b, sizeof(b), "%d", in->lq);
    SET(I_LQ, b);
    tx_col(A[I_LQ], HX(in->lq < 50 ? P_RED : in->lq < 70 ? P_AMBER : P_WHITE));
    if (in->dbm)
        snprintf(b, sizeof(b), "%d DBM", in->dbm);
    else
        b[0] = 0;
    SET(I_DBM, b);
    if (in->core > 0)
        snprintf(b, sizeof(b), "%d~", in->core);
    else
        snprintf(b, sizeof(b), "-");
    SET(I_TEMP, b);
    tx_col(A[I_TEMP], HX(in->core > 80 ? P_RED : P_WHITE));
    {
        int v = (int)lrintf(in->st[2] * 100);
        snprintf(b, sizeof(b), v >= -1 && v <= 1 ? "ROL 0" : "ROL %+d", v);
        SET(I_SR0, b);
        v = (int)lrintf(in->st[3] * 100);
        snprintf(b, sizeof(b), v >= -1 && v <= 1 ? "PIT 0" : "PIT %+d", v);
        SET(I_SR1, b);
    }
    SET(I_SPEC0, in->spec1);
    SET(I_SPEC1, in->spec2);
    snprintf(b, sizeof(b), "GOG %s", in->clock ? in->clock : "");
    SET(I_SPEC2, b);
    SET(I_BRAND, "FR@GZERO");
    {
        static const uint32_t PK[4] = {P_RED, P_VIOLET, P_GREEN, P_WHITE};
        const bool up = in->popa > 0.05f && in->pop && in->pop[0];
        if (up && strcasecmp(in->pop, A[I_POP]->cur))   // a new pop takes its own colour
            A[I_POP]->col = HX(PK[in->pop_kind & 3]);
        tx_set(A[I_POP], up ? in->pop : "");
        tx_set(A[I_POP2], up && in->pop2 ? in->pop2 : "");
    }
    #undef SET
    // ---- icons, bars, cells, pips: values and spray-in times
    static const int ICONS[] = {I_FROG, I_QUAD, I_WATCH, I_RIC, I_GIC, I_SIG, I_TEMP_IC};
    for (size_t i = 0; i < sizeof(ICONS) / sizeof(ICONS[0]); i++)
        if (!A[ICONS[i]]->t_in && ia > 380 + ICONS[i] * 22)
            A[ICONS[i]]->t_in = ms | 1, A[ICONS[i]]->dirty = true;
    for (int k = 0; k < 2; k++) {
        const fr0g_pack_t *p = pk[k];
        item_t *ic = A[k ? I_GIC : I_RIC];
        const lv_color_t c = HX(p->have && p->low ? P_RED : P_DIM);
        if (ic->col.full != c.full)
            ic->col = c, ic->dirty = true;
    }
    A[I_THR_BAR]->v = in->thr / 100.0f, A[I_THR_BAR]->pk = in->thr_pk / 100.0f;
    A[I_THR_BAR]->col = HX(in->thr > 85 ? P_RED : in->thr > 60 ? P_AMBER : P_GREEN);
    A[I_G_BAR]->v = clampf_(in->g10 / 50.0f);
    for (int k = 0; k < 4; k++)
        A[I_MB0 + k]->v = in->rpm_full > 0 ? clampf_((float)in->rpm[k] / in->rpm_full) : 0;
    // ---- the sticks' trails
    if (!u->t_last || ms - u->t_last >= 20) {
        for (int k = 0; k < 2; k++) {
            memmove(u->tx[k] + 1, u->tx[k], sizeof(float) * 23), memmove(u->ty[k] + 1, u->ty[k], sizeof(float) * 23);
            u->tx[k][0] = in->st[k * 2], u->ty[k][0] = in->st[k * 2 + 1];
        }
        u->t_last = ms | 1;
    }
    // ---- what needs drawing
    for (int i = 0; i < u->nit; i++) {
        item_t *it = &u->it[i];
        switch (it->kind) {
        case K_TEXT:
            if (it->has_pend && now - it->last_change >= it->hold) {
                char p[NSL + 1];
                snprintf(p, sizeof(p), "%s", it->pend);
                it->has_pend = false;
                tx_set(it, p);
            }
            tx_update(it);
            it->need = it->dirty || tx_anim(it) || it->col.full != it->col_drawn.full;
            break;
        case K_BAR:
            it->need = it->dirty || bar_anim(it) || ia < 1600;
            bar_update(it, dt);
            break;
        case K_ICON:
            it->need = it->dirty || icon_anim(it) || it->col.full != it->col_drawn.full;
            break;
        default:
            break;
        }
    }
    {   // the four little cells: drain left to right, charge up from empty when the pack goes in
        const float tgt = clampf_((in->cell_v - 3.30f) / 0.90f) * 4;
        static float shown[2];
        static bool was_on[2];
        if (!was_on[f] || ia < 400)
            shown[f] = 0;
        was_on[f] = true;
        bool charging = false;
        if (shown[f] < tgt - 0.01f)
            shown[f] = fminf(tgt, shown[f] + 1.8f * dt), charging = true;
        else
            shown[f] += (tgt - shown[f]) * (1 - expf(-dt / 0.6f));
        const lv_color_t c = pct_col(tgt / 4, in->bat_lvl == 2);
        for (int k = 0; k < 4; k++) {
            item_t *it = A[I_B0 + k];
            if (!it->t_in && ia > 700 + k * 90)
                it->t_in = ms | 1;
            const float lv = clampf_(shown[f] - k);
            if (it->dirty || fabsf(lv - u->amt[k]) > 0.004f || (it->t_in && ms - it->t_in < 360) || it->col.full != c.full || it->chg != charging)
                it->col = c, it->lv = lv, it->chg = charging, it->need = true, u->amt[k] = lv;
        }
    }
    for (int k = 0; k < 2; k++) {   // radio and goggle pips
        const fr0g_pack_t *p = pk[k];
        item_t *it = A[k ? I_GP : I_RP];
        const int lit = p->have && !p->low ? (int)(p->pct * 5 + 0.5f) : 0;
        const lv_color_t c = pct_col(p->pct, false);
        const int key = lit * 7 + (p->have ? 1 : 0) + (p->low ? 2 : 0);
        if (it->dirty || it->icon != key || it->col.full != c.full)
            it->icon = key, it->col = c, it->lit = lit, it->need = true;
    }
    {   // sticks: redraw while they move, and gently while they rest (the dot breathes)
        static float lsx[2][2], lsy[2][2];
        static uint32_t lms[2][2];
        for (int k = 0; k < 2; k++) {
            item_t *it = A[k ? I_STR : I_STL];
            const float sx = in->st[k * 2], sy = in->st[k * 2 + 1];
            const bool moved = fabsf(sx - lsx[f][k]) + fabsf(sy - lsy[f][k]) > 0.002f ||
                               fabsf(u->tx[k][23] - sx) + fabsf(u->ty[k][23] - sy) > 0.01f;
            stick_update(it, sx, sy);
            if (moved || ms - lms[f][k] > 66 || it->hit_t[0] || it->hit_t[1] || it->hit_t[2] || it->hit_t[3])
                it->need = true, lsx[f][k] = sx, lsy[f][k] = sy, lms[f][k] = ms;
        }
    }
    composite(u, full);
    if (full && !u->base_done)   // the intro: a mist at each panel's nozzle (gone next frame, when it all redraws)
        for (int i = 0; i < u->npn; i++)
            if (u->nzx[i] >= 0)
                mist(&u->sf[u->pn[i].side], (int)(ms / 40) + i, u->nzx[i], u->nzy[i], S_(13), lv_color_white(), 0.8f);
}
