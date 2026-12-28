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
