#include "ar_fx.h"

#include <math.h>
#include <string.h>

#define N 96
#define G0 224                 /* palette numbers of the green light, dark to white; the art uses fewer than this */
#define E0 236                 /* and of the embers */
#define STEPS 10
static uint8_t cloud[N * N];   /* 0..255, every value equally often, in soft clumps: the order in which things come and go */
static uint8_t lump[N * N];    /* the same in bigger, smoother patches, for what burns or forms */
static uint8_t grain[N * N];   /* the same without clumps, for light */
static bool ready;
static uint32_t rnd(uint32_t *s) {
    *s ^= *s << 13, *s ^= *s >> 17, *s ^= *s << 5;
    return *s;
}
static void even_out(const uint16_t *v, uint8_t *o) {   /* by rank, so a level of 30 % shows 30 % */
    static uint16_t n[1024];
    memset(n, 0, sizeof n);
    for (int i = 0; i < N * N; i++) n[v[i] & 1023]++;
    int sum = 0;
    for (int i = 0; i < 1024; i++) { const int c = n[i]; n[i] = (uint16_t)(sum * 255 / (N * N)), sum += c; }
    for (int i = 0; i < N * N; i++) o[i] = (uint8_t)n[v[i] & 1023];
}
static void start(void) {
    static uint16_t v[N * N];
    static uint8_t c[17 * 17], d[33 * 33];
    uint32_t s = 0x9e3779b9u;
    for (int i = 0; i < 17 * 17; i++) c[i] = (uint8_t)(rnd(&s) >> 9);
    for (int i = 0; i < 33 * 33; i++) d[i] = (uint8_t)(rnd(&s) >> 9);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            const int X = x / 6, Y = y / 6, fx = x % 6, fy = y % 6, U = x / 3, V = y / 3;
            const int a = (c[Y * 17 + X] * (6 - fx) + c[Y * 17 + X + 1] * fx) * (6 - fy) + (c[Y * 17 + 17 + X] * (6 - fx) + c[Y * 17 + 18 + X] * fx) * fy;   /* 0..9180 */
            v[y * N + x] = (uint16_t)(a / 18 + d[V * 33 + U] + (rnd(&s) >> 9 & 255));   /* 0..1020 */
        }
    even_out(v, cloud);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            const int X = (x + 3) / 8, Y = (y + 5) / 8, fx = (x + 3) % 8, fy = (y + 5) % 8, U = x / 4, V = y / 4, gx = x % 4, gy = y % 4;
            const int a = (c[Y * 17 + X] * (8 - fx) + c[Y * 17 + X + 1] * fx) * (8 - fy) + (c[Y * 17 + 17 + X] * (8 - fx) + c[Y * 17 + 18 + X] * fx) * fy;   /* 0..16320 */
            const int b = (d[V * 33 + U] * (4 - gx) + d[V * 33 + U + 1] * gx) * (4 - gy) + (d[V * 33 + 33 + U] * (4 - gx) + d[V * 33 + 34 + U] * gx) * gy;       /* 0..4080 */
            v[y * N + x] = (uint16_t)(a * 600 / 16320 + b * 340 / 4080 + (rnd(&s) >> 9 & 63));
        }
    even_out(v, lump);
    for (int i = 0; i < N * N; i++) v[i] = (uint16_t)(rnd(&s) >> 9 & 1023);
    even_out(v, grain);
    ready = true;
}
bool fx_solid(float here, int x, int y) {
    if (!ready) start();
    return here >= 1 || cloud[(y & 63) * N + (x & 63)] < here * 256;
}
uint8_t fx_lump(int x, int y) {
    if (!ready) start();
    return lump[y % N * N + x % N];
}
static float ease(float a, float b, float x) {
    const float t = x <= a ? 0 : x >= b ? 1 : (x - a) / (b - a);
    return t * t * (3 - 2 * t);
}
const ad_sprite *fx_make(const ad_sprite *s, float size, const fx_state *f) {
    static uint8_t px[N * N];
    static uint32_t pal[256];
    static ad_sprite out = {{{N, px}}, 1, pal};
    static const uint32_t LIGHT[STEPS] = {0xff0b3d12, 0xff12601a, 0xff1b8a24, 0xff2fb52c, 0xff58d63a, 0xff8cee4c, 0xffc3fb6b, 0xffe9ff9c, 0xfff8ffd2, 0xffffffff};
    static const uint32_t EMBER[STEPS + 1] = {0xff3a0702, 0xff6a1004, 0xff9a1d05, 0xffc93409, 0xffee5a10, 0xffff8a1e, 0xffffb63a, 0xffffdb6a, 0xfffff3b0, 0xffffffff, 0xff160a08};
    if (!ready) start();
    int t = 0;
    while (t < s->tiers - 1 && s->tier[t].n < f->grid) t++;   /* always the cubes */
    (void)size;
    const ad_art *a = &s->tier[t];
    const int n = a->n, st = N / n;
    if (n > N || st < 1) return s;
    out.tier[0].n = (uint8_t)n, ad_fresh[0].px = px, ad_fresh[0].box[0] = ad_fresh[0].box[1] = 0, ad_fresh[0].box[2] = ad_fresh[0].box[3] = (uint8_t)n;
    memcpy(pal, s->pal, sizeof pal), memcpy(pal + G0, LIGHT, sizeof LIGHT), memcpy(pal + E0, EMBER, sizeof EMBER);
    /* beaming in: a thread of light opens into a glow, the body forms in it from the feet up with a bright edge, the glow dies down */
    const float open = ease(0, .16f, f->in), glow = f->in >= 1 ? 0 : ease(0, .10f, f->in) * (1 - ease(.34f, .92f, f->in));
    const int up = f->in >= 1 ? 100000 : (int)(ease(.12f, .88f, f->in) * 330) - 36;      /* how far along the body is */
    const int gone = f->out <= 0 ? -100000 : (int)(f->out * 330) - 40;                    /* and how far the burning is */
    const int here = f->here >= 1 ? 100000 : (int)(f->here * 300) - 30;
    const int rx = (int)(3 + 41 * open), flick = (int)(f->ms / 40), rise = (int)(f->ms / 11);
    const int inv = rx * rx;
    const uint8_t *in = ad_filled(a);          /* the body's own top and bottom */
    const int top = in[1], tall = in[3] - in[1] > 0 ? in[3] - in[1] : 1;
    float ex[N], ey[N];                         /* the light's outline: how far across, and how high each column reaches, a little different every moment */
    for (int x = 0; x < n && glow > 0; x++) {
        const int X = x * st, dx = X + st / 2 - N / 2, ry = 32 + (cloud[((X * 5 + flick) % N) + 40 * N] >> 4);
        ex[x] = (float)(dx * dx) / (float)inv, ey[x] = 1 / (float)(ry * ry);
    }
    for (int y = 0; y < n; y++) {
        const int Y = y * st, low = y <= top ? 0 : y >= top + tall ? 255 : (y - top) * 255 / tall;   /* 0 at the head, 255 at the feet */
        const uint8_t *src = a->px + y * n, *c = cloud + Y * N, *big = lump + Y * N, *g = grain + ((Y + flick * 29) % N) * N, *wisp = cloud + ((Y + rise) % N) * N;
        uint8_t *d = px + y * n;
        const float dy2 = (float)((Y + st / 2 - N / 2) * (Y + st / 2 - N / 2));
        for (int x = 0; x < n; x++) {
            const int X = x * st, o = c[X], q = big[X];
            int v = src[x];
            if (v) {
                int e = here - o;                      /* thinning out: greenish at the rim, nothing else */
                if (e < 0) v = 0;
                else if (e < 18) v = G0 + 2;
                if (v && f->in < 1) {
                    const int w = up - ((q * 5 + (255 - low) * 8) / 13);   /* mostly from the feet up, ragged */
                    if (w < 0) v = 0;
                    else if (w < 60) v = G0 + STEPS - 1 - w * STEPS / 60;
                }
                if (v && gone > -1000) {
                    const int w = (q * 10 + low * 3) / 13 - gone;         /* in patches, the top a little first: white-hot at the rim, charred further in */
                    if (w < 0) v = 0;
                    else if (w < 34) v = E0 + STEPS - 1 - w * (STEPS - 1) / 34;
                    else if (w < 34 + 40 && (o & 127) < 150 - (w - 34) * 3) v = E0 + STEPS;
                }
            }
            if (!v && glow > 0) {
                const float r = ex[x] + dy2 * ey[x];
                const bool body = src[x] != 0;       /* the shape that is about to be there shines through */
                if (r < 1 || body) {
                    const int w = (wisp[X] * 5 + g[X] * 2) / 7;
                    const float b = glow * (body ? 1.55f - .8f * (r < 1 ? r : 1) : 1.2f - r) - (float)w * (1 / 300.0f);
                    if (b > 0) v = G0 + (b > .95f ? STEPS - 1 : (int)(b * STEPS));
                    if (v > G0 + STEPS - 1) v = G0 + STEPS - 1;
                }
            }
            d[x] = (uint8_t)v;
        }
    }
    /* sparks: up out of the light, and ash off what burns */
    const bool burn = f->out > 0;
    const float p = burn ? f->out : f->in;
    if ((burn && p < 1) || (!burn && p < 1 && f->here >= .5f))
        for (uint32_t i = 0; i < (burn ? 14u : 6u); i++) {
            uint32_t h = (i + 1) * 2654435761u ^ f->seed * 40503u;
            rnd(&h);
            const float from = (float)(h >> 4 & 255) / 255 * .55f, q = (p - from) / .45f;
            if (q <= 0 || q >= 1) continue;
            float x0, y0;
            if (burn) {   /* starts on the body: look down its column for something solid */
                const int cx = n / 12 + (int)(h >> 12 & 127) * (n - n / 6) / 128;
                int cy = 0;
                while (cy < n && !a->px[cy * n + cx]) cy++;
                if (cy >= n) continue;
                x0 = (float)cx, y0 = (float)cy + (float)(h >> 20 & 15) * (float)n / 192;
            } else
                x0 = (float)n * (.2f + .6f * (float)(h >> 12 & 255) / 255), y0 = (float)n * (.55f + .4f * (float)(h >> 20 & 255) / 255);
            const float X = x0 + sinf(q * 5 + (float)i) * (float)n * .03f, Y = y0 - q * (float)n * (burn ? .30f + .30f * (float)(h >> 25 & 63) / 63 : .55f);
            const int c = (burn ? E0 : G0) + (int)((1 - q) * (STEPS - 1)), w = n >= 96 && q < (burn ? .35f : .6f) ? 2 : 1;
            for (int j = 0; j < w * (burn ? 1 : 2); j++)
                for (int k = 0; k < w; k++) {
                    const int u = (int)X + k, v = (int)Y + j;
                    if (u >= 0 && v >= 0 && u < n && v < n) px[v * n + u] = (uint8_t)c;
                }
        }
    return &out;
}
const ad_sprite *fx_ball(int colour, float size, uint32_t ms) {
    enum { B = 24 };
    static uint8_t px[B * B];
    static const uint32_t FIRE[STEPS + 1] = {0, 0xff5a0c02, 0xff9c1c04, 0xffd63a08, 0xfff8620e, 0xffff8e1c, 0xffffb832, 0xffffdc5c, 0xfffff2a0, 0xfffffbe0, 0xffffffff};
    static const uint32_t PLASMA[STEPS + 1] = {0, 0xff06104e, 0xff0a1c88, 0xff1234c8, 0xff1e58f4, 0xff3a86ff, 0xff62b0ff, 0xff92d2ff, 0xffc4ecff, 0xffe8faff, 0xffffffff};
    static const uint32_t ACID[STEPS + 1] = {0, 0xff04300a, 0xff08500e, 0xff0e7a14, 0xff1ca61c, 0xff3ccc2c, 0xff6ce84a, 0xff9cf870, 0xffccffa0, 0xffeeffd8, 0xffffffff};
    static uint32_t pal[3][256];
    static ad_sprite out = {{{B, px}}, 1, pal[0]};
    (void)size;
    if (!ready) start();
    memcpy(pal[0], FIRE, sizeof FIRE), memcpy(pal[1], PLASMA, sizeof PLASMA), memcpy(pal[2], ACID, sizeof ACID);
    out.pal = pal[colour], ad_fresh[0].px = px, ad_fresh[0].box[0] = ad_fresh[0].box[1] = 0, ad_fresh[0].box[2] = ad_fresh[0].box[3] = B;
    const int up = (int)(ms / 7), side = (int)(ms / 23);
    for (int y = 0; y < B; y++) {
        const uint8_t *w = lump + ((y * 4 + up) % N) * N, *g = grain + ((y + up) % N) * N;
        for (int x = 0; x < B; x++) {
            const float dx = (float)(x - B / 2) * 2 + 1, dy = (float)(y - B / 2) * 2 - 3;
            const float lick = dy < 0 ? .62f : 1;                          /* flames lick upwards */
            const float r2 = (dx * dx + dy * dy * lick * lick) / 324;      /* 1 at 18 px */
            float b = 1.25f - r2 - (float)w[(x * 4 + side) % N] * (r2 * .9f + .1f) / 255 - (float)g[x] * .0006f;
            b = b * 11;
            px[y * B + x] = (uint8_t)(b < 1 ? 0 : b > STEPS ? STEPS : b);
        }
    }
    return &out;
}

/* ---- the cracked visor ---- */
#define CR_MAX 9000            /* dots in one crack; everything here is in the game's own pixels, two of the screen's */
#define CR_CLEAR 65           /* this far round the middle of the picture stays whole */
typedef struct { int16_t x, y; uint8_t far, kind; } cr_dot;      /* far: 0 at the hit, 255 at the tips. kind: 0 shadow, 1 glass, 2 bright edge */
static struct { cr_dot d[CR_MAX]; int n; uint32_t at; bool on; } CR[3];
void fx_crack_clear(void) {
    for (int i = 0; i < 3; i++) CR[i].on = false;
}
typedef struct { int k; ad_box c; float mx, my, hx, hy, reach; } cr_pen;
static bool cr_line(const cr_pen *q, float x0, float y0, float x1, float y1, int wide) {   /* false: it ran into the clear middle or off the picture */
    const float len = hypotf(x1 - x0, y1 - y0), sx = (x1 - x0) / len, sy = (y1 - y0) / len;
    for (float t = 0; t < len; t += .75f) {
        const float x = x0 + sx * t, y = y0 + sy * t, far = hypotf(x - q->hx, y - q->hy) / q->reach * 255;
        if (hypotf(x - q->mx, y - q->my) < CR_CLEAR || x < (float)q->c.x0 || y < (float)q->c.y0 || x >= (float)q->c.x1 - 2 || y >= (float)q->c.y1 - 2) return false;
        for (int w = -1; w <= wide && CR[q->k].n < CR_MAX; w++)   /* across: shadow, bright edge, glass */
            CR[q->k].d[CR[q->k].n++] = (cr_dot){(int16_t)(x - sy * (float)w), (int16_t)(y + sx * (float)w), (uint8_t)(far > 255 ? 255 : far), w < 0 ? 0 : w ? 1 : 2};
    }
    return true;
}
void fx_crack_add(const ad_plane *p, uint32_t ms, uint32_t seed) {
    enum { ARMS = 9 };
    int k = 0;
    for (int i = 0; i < 3; i++) {   /* a free one, or the oldest */
        if (!CR[i].on) { k = i; break; }
        if (ms - CR[i].at > ms - CR[k].at) k = i;
    }
    uint32_t h = (seed + 1) * 2654435761u | 1;
    for (int i = 0; i < 4; i++) rnd(&h);
#define R01 ((float)(rnd(&h) >> 8 & 1023) / 1023)
    cr_pen q = {k, p->clip, (float)(p->clip.x0 + p->clip.x1) * .5f, (float)(p->clip.y0 + p->clip.y1) * .5f, 0, 0, 215};
    q.hx = q.mx + (R01 < .5f ? -1.0f : 1.0f) * (115 + 55 * R01), q.hy = q.my + (R01 < .7f ? -1.0f : .6f) * (55 + 65 * R01);   /* mostly high up, clear of the gun */
    CR[k].n = 0, CR[k].at = ms, CR[k].on = true;
    float web[3][ARMS][2];
    bool has[3][ARMS] = {{false}};
    static const float RING[3] = {11, 26, 48};
    for (int a = 0; a < ARMS; a++) {
        const float dir = ((float)a + .7f * R01) * 6.2832f / ARMS, reach = 65 + 150 * R01 * R01 + (a % 3 ? 0 : 45);
        float x = q.hx, y = q.hy, go = dir, d = 0;
        int ring = 0;
        while (d < reach) {
            const float st = ring < 3 ? RING[ring] - d : 13 + 13 * R01, nx = x + cosf(go) * st, ny = y + sinf(go) * st;
            if (!cr_line(&q, x, y, nx, ny, d < 25 ? 1 : 0)) break;
            x = nx, y = ny, d += st;
            if (ring < 3) web[ring][a][0] = x, web[ring][a][1] = y, has[ring][a] = true, ring++;
            else if (R01 < .28f) {   /* a splinter off to the side */
                const float g2 = go + (R01 < .5f ? -.8f : .8f), l = 12 + 23 * R01;
                cr_line(&q, x, y, x + cosf(g2) * l, y + sinf(g2) * l, 0);
            }
            go = dir + (R01 - .5f) * .75f;
        }
    }
    for (int r = 0; r < 3; r++)   /* the web round the hit, with gaps */
        for (int a = 0; a < ARMS; a++) {
            const int b = (a + 1) % ARMS;
            if (has[r][a] && has[r][b] && R01 < (r ? .62f : .9f)) cr_line(&q, web[r][a][0], web[r][a][1], web[r][b][0], web[r][b][1], r ? 0 : 1);
        }
#undef R01
}
int fx_crack_draw(const ad_plane *p, uint32_t ms, ad_box *out) {
    static const uint32_t COL[3] = {0xff0c1016, 0xffa8c4d8, 0xfff6fcff};
    enum { GX = 6, GY = 4 };
    ad_box cell[GX * GY];
    for (int i = 0; i < GX * GY; i++) cell[i] = (ad_box){32767, 32767, 0, 0};
    const int cw = (p->clip.x1 - p->clip.x0 + GX - 1) / GX, ch = (p->clip.y1 - p->clip.y0 + GY - 1) / GY;
    bool any = false;
    if (!ready) start();
    for (int k = 0; k < 3; k++) {
        if (!CR[k].on) continue;
        const uint32_t age = ms - CR[k].at;
        if (age >= FX_CRACK_MS) { CR[k].on = false; continue; }
        /* shoots out in 80 ms, holds, then closes from the tips while it crumbles */
        const float heal = age < 1500 ? 0 : (float)(age - 1500) / (FX_CRACK_MS - 1500);
        const int lim = age < 80 ? (int)age * 255 / 80 : (int)(256 * (1 - heal * heal)), keep = heal <= 0 ? 256 : (int)(256 * (1 - heal));
        for (int pass = 0; pass < 3; pass++)   /* shadows first, bright edges last */
            for (int i = 0; i < CR[k].n; i++) {
                const cr_dot *d = &CR[k].d[i];
                if (d->kind != pass || d->far > lim) continue;
                if (d->x < p->clip.x0 || d->y < p->clip.y0 || d->x + 1 > p->clip.x1 || d->y + 1 > p->clip.y1) continue;
                if (cloud[d->y % N * N + d->x % N] >= keep) continue;
                p->px[d->y * p->stride + d->x] = COL[pass];
                ad_box *c = &cell[(d->y - p->clip.y0) / ch * GX + (d->x - p->clip.x0) / cw];
                if (d->x < c->x0) c->x0 = d->x;
                if (d->y < c->y0) c->y0 = d->y;
                if (d->x + 1 > c->x1) c->x1 = d->x + 1;
                if (d->y + 1 > c->y1) c->y1 = d->y + 1;
                any = true;
            }
    }
    int n = 0;
    for (int i = 0; any && i < GX * GY; i++)
        if (cell[i].x1 > cell[i].x0) out[n++] = cell[i];
    return n;
}

/* ---- flown into one: the visor gets it ---- */
#define SP_MAX 20000
#define SP_BLOBS 30
typedef struct { int16_t x, y; uint8_t blob, col; } sp_dot;
static struct { sp_dot d[SP_MAX]; int n; float run[SP_BLOBS]; } SPS[3], *sp = SPS;
static uint32_t sp_at;
static bool sp_on, sp_made;
void fx_splash_clear(void) { sp_on = false; }
static void sp_put(int x, int y, int blob, int col) {
    if (sp->n < SP_MAX && x >= 0 && y >= 0) sp->d[sp->n++] = (sp_dot){(int16_t)x, (int16_t)y, (uint8_t)blob, (uint8_t)col};
}
static void sp_make(const ad_plane *p, uint32_t seed) {
    uint32_t h = (seed + 3) * 2654435761u | 1;
    for (int i = 0; i < 4; i++) rnd(&h);
#define R01 ((float)(rnd(&h) >> 8 & 1023) / 1023)
    const float mx = (float)(p->clip.x0 + p->clip.x1) * .5f, my = (float)(p->clip.y0 + p->clip.y1) * .5f, wx = (float)(p->clip.x1 - p->clip.x0) * .5f, wy = (float)(p->clip.y1 - p->clip.y0) * .5f;
    sp->n = 0;
    for (int b = 0; b < SP_BLOBS; b++) {
        const float a = ((float)b + .9f * R01) * 6.2832f / SP_BLOBS, ca = cosf(a), sa = sinf(a), out = b % 3 ? .74f + .28f * R01 : .60f + .15f * R01;   /* out: towards the edge of the picture, 1 = on it */
        const float x = mx + ca * wx * out, y = my + sa * wy * out, big = b % 3 ? 7 + 15 * R01 * R01 : 3 + 4 * R01, l = hypotf(ca * wx, sa * wy), dx = ca * wx / l, dy = sa * wy / l;   /* thrown outwards */
        sp->run[b] = big > 9 ? 10 + 26 * R01 : 0;
        const float lob = 5 + (float)(rnd(&h) % 4), lob2 = 11 + (float)(rnd(&h) % 5), ph = 6.2832f * R01, tail = 1.3f + 1.5f * R01;
        const int r = (int)(big * (tail + .5f)) + 2;
        for (int j = -r; j <= r; j++)
            for (int i = -r; i <= r; i++) {
                const float u = (float)i * dx + (float)j * dy, v = -(float)i * dy + (float)j * dx, uu = u > 0 ? u / tail : u, d = hypotf(uu, v), an = atan2f(v, uu), e = big * (.86f + .20f * sinf(an * lob + ph) + .13f * sinf(an * lob2 + 2 * ph));   /* ragged, and drawn out where it was going */
                if (d >= e) continue;
                const float q = d / e, lit = (-(float)i - (float)j) / (big * 1.4f);
                sp_put((int)x + i, (int)y + j, b, q > .90f ? 0 : big > 12 && lit > .34f && lit < .43f && q < .55f ? 3 : lit > .15f ? 2 : lit < -.35f ? 0 : 1);
            }
        for (int k = 0; k < 9 && big > 6; k++) {   /* small ones that came off it */
            const float f = big * (tail + .1f + 1.6f * R01), t = (R01 - .5f) * big * 2.6f;
            const int cx = (int)(x + dx * f - dy * t), cy = (int)(y + dy * f + dx * t), s = (int)(2.7f * R01 * R01);
            for (int j = -s; j <= s; j++)
                for (int i = -s; i <= s; i++)
                    if (i * i + j * j <= s * s + 1) sp_put(cx + i, cy + j, b, i + j < 0 ? 2 : 1);
        }
    }
#undef R01
}
void fx_splash_make(const ad_plane *p) {
    for (int i = 0; i < 3; i++) sp = &SPS[i], sp_make(p, (uint32_t)i * 77 + 5);
    sp_made = true;
}
void fx_splash_add(const ad_plane *p, uint32_t ms, uint32_t seed) {
    if (!sp_made) fx_splash_make(p);
    sp = &SPS[seed % 3], sp_at = ms, sp_on = true;
}
int fx_splash_draw(const ad_plane *p, uint32_t ms, ad_box *out) {
    static const uint32_t COL[4] = {0xff4c0505, 0xff8c0b0b, 0xffb51512, 0xffff8c78};
    enum { GX = 6, GY = 4 };
    if (!sp_on) return 0;
    const uint32_t age = ms - sp_at;
    if (age >= FX_SPLASH_MS) return sp_on = false, 0;
    if (!ready) start();
    ad_box cell[GX * GY];
    for (int i = 0; i < GX * GY; i++) cell[i] = (ad_box){32767, 32767, 0, 0};
    const int cw = (p->clip.x1 - p->clip.x0 + GX - 1) / GX, ch = (p->clip.y1 - p->clip.y0 + GY - 1) / GY;
    const float t = (float)age / 1000, wind = age < 900 ? 0 : (float)(age - 900) / (FX_SPLASH_MS - 900);
    const int keep = (int)(256 * (1 - wind * wind));   /* holds, then the wind takes it off in patches */
    int down[SP_BLOBS];
    for (int b = 0; b < SP_BLOBS; b++) down[b] = t < .25f ? 0 : (int)(sp->run[b] * (t - .25f) * (t - .25f));   /* the fat ones run */
    for (int i = 0; i < sp->n; i++) {
        const sp_dot *d = &sp->d[i];
        const int x = d->x, y = d->y + down[d->blob];
        if (x < p->clip.x0 || y < p->clip.y0 || x >= p->clip.x1 || y >= p->clip.y1 || cloud[d->y % N * N + x % N] >= keep) continue;   /* the dot's own place: a drop keeps its holes as it runs */
        p->px[y * p->stride + x] = COL[d->col];
        ad_box *c = &cell[(y - p->clip.y0) / ch * GX + (x - p->clip.x0) / cw];
        if (x < c->x0) c->x0 = x;
        if (y < c->y0) c->y0 = y;
        if (x + 1 > c->x1) c->x1 = x + 1;
        if (y + 1 > c->y1) c->y1 = y + 1;
    }
    int n = 0;
    for (int i = 0; i < GX * GY; i++)
        if (cell[i].x1 > cell[i].x0) out[n++] = cell[i];
    return n;
}
ad_box fx_rush(const ad_plane *p, uint32_t age) {
    enum { LINES = 44, MS = 260 };
    if (age >= MS) return (ad_box){0, 0, 0, 0};
    const float mx = (float)(p->clip.x0 + p->clip.x1) * .5f, my = (float)(p->clip.y0 + p->clip.y1) * .5f, t = (float)age / MS;
    uint32_t h = 0x51f15ee5u;
    for (int i = 0; i < LINES; i++) {
        const uint32_t q = rnd(&h);
        const float a = ((float)i + (float)(q >> 8 & 255) / 300) * 6.2832f / LINES, from = 95 + (float)(q >> 16 & 63) + 230 * t, to = from + (30 + (float)(q >> 22 & 63)) * (1 - .5f * t), c = cosf(a), s = sinf(a);
        const uint32_t col = q & 16 ? 0xfffff4cfu : q & 32 ? 0xffffd23fu : 0xffffffffu;
        for (float r = from; r < to; r += .8f) {
            const int x = (int)(mx + c * r), y = (int)(my + s * r);
            if (x < p->clip.x0 || y < p->clip.y0 || x + 1 >= p->clip.x1 || y >= p->clip.y1) break;
            p->px[y * p->stride + x] = col;
            if (r > (from + to) * .5f) p->px[y * p->stride + x + 1] = col;   /* thicker towards you */
        }
    }
    return p->clip;
}
