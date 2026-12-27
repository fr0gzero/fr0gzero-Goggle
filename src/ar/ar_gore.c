#include "ar_gore.h"
#include "ar_fx.h"

#include <math.h>
#include <string.h>

enum { DEEP = AD_GORE, DARK, RED, WET, SHADE, DULL, BONE, PALE, HOLE };   /* meat, bone, and the dark inside */
enum { ASH = AD_GORE - 12, HOT, WHITE = HOT + 9, CHAR };   /* burning: glowing ash, the embers dark to white, charred */
#define SKIN 14          /* a cut deeper than this shows meat, */
#define MEAT 44          /* and deeper than this whatever is under it */
static uint8_t UNDER[GO_KINDS][GO_N * GO_N], PIECE[GO_KINDS][GO_N * GO_N], HALF[GO_KINDS][GO_N * GO_N / 4];
static uint8_t NOISE[GO_N * GO_N];
static uint8_t NOW[GO_N * GO_N], THICK[GO_N * GO_N], LIGHT[GO_N * GO_N];   /* the body with its wounds, as go_dress made it last */
static bool ready;

bool go_load(const uint8_t *b, uint32_t n) {
    uint32_t sum = 0, want;
    ready = false;
    if (n != 8 + 2 * GO_KINDS * GO_N * GO_N || memcmp(b, "FRU4", 4)) return false;
    memcpy(&want, b + 4, 4);
    for (uint32_t i = 8; i < n; i++) sum += b[i];
    if (sum != want) return false;
    for (int k = 0; k < GO_KINDS; k++) {
        memcpy(UNDER[k], b + 8 + k * 2 * GO_N * GO_N, GO_N * GO_N), memcpy(PIECE[k], b + 8 + (k * 2 + 1) * GO_N * GO_N, GO_N * GO_N);
        for (int i = 0; i < GO_N * GO_N; i++) {
            if (PIECE[k][i] >= GO_ZONES) return false;
            if (UNDER[k][i] && UNDER[k][i] < AD_GORE) return false;
        }
        for (int y = 0; y < GO_N / 2; y++)   /* the big cubes: of the four, the one that says most: the dark, then bone, then meat */
            for (int x = 0; x < GO_N / 2; x++) {
                const uint8_t *q = &UNDER[k][2 * y * GO_N + 2 * x];
                const uint8_t c[4] = {q[0], q[1], q[GO_N], q[GO_N + 1]};
                int holes = 0, own = 0;
                uint8_t top = 0;
                for (int i = 0; i < 4; i++) holes += c[i] == HOLE, own += !c[i], top = c[i] != HOLE && c[i] > top ? c[i] : top;
                HALF[k][y * GO_N / 2 + x] = own >= 2 ? 0 : holes >= 2 ? HOLE : top;
            }
    }
    uint32_t s = 0x2545f491u;
    for (int i = 0; i < GO_N * GO_N; i++) s ^= s << 13, s ^= s >> 17, s ^= s << 5, NOISE[i] = (uint8_t)(s >> 11);
    return ready = true;
}
bool go_ready(void) { return ready; }
const uint32_t *go_pal(int kind, const uint32_t *pal) {
    static uint32_t p[GO_KINDS][256];
    static const uint32_t GORE[9] = {0xff3a0404, 0xff6e0a0a, 0xffa31414, 0xffd8362a, 0xff5a4030, 0xff9a7a56, 0xffd2b88c, 0xfff2e4c0, 0xff120808};
    static const uint32_t HEAT[12] = {0xff2a100a, 0xff3a0702, 0xff6a1004, 0xff9a1d05, 0xffc93409, 0xffee5a10, 0xffff8a1e, 0xffffb63a, 0xffffdb6a, 0xfffff3b0, 0xffffffff, 0xff160a08};
    static const uint32_t *last[GO_KINDS];
    if (last[kind]!=pal) last[kind]=pal, memcpy(p[kind], pal, sizeof p[kind]), memcpy(p[kind] + AD_GORE, GORE, sizeof GORE), memcpy(p[kind] + ASH, HEAT, sizeof HEAT);
    return p[kind];
}
void go_clear(go_wounds *w) {
    if (w->any) memset(w, 0, sizeof *w);
}
int go_piece(int kind, int x, int y) { return PIECE[kind][y * GO_N + x]; }
uint8_t go_under(int kind, int x, int y) { return UNDER[kind][y * GO_N + x]; }

static void take(go_wounds *w, int i, int c) {
    c += w->cut[i];
    w->cut[i] = (uint8_t)(c > 255 ? 255 : c);
}
int go_hit(go_wounds *w, int kind, float u, float v, float wide, int deep, uint32_t seed) {
    if (!ready) return 0;
    const float cx = u * GO_N, cy = v * GO_N, r = wide * GO_N, q = 1 / (r * r);
    const int x0 = (int)fmaxf(0, cx - r), x1 = (int)fminf(GO_N - 1, cx + r), y0 = (int)fmaxf(0, cy - r), y1 = (int)fminf(GO_N - 1, cy + r);
    w->any = true;
    const uint32_t turn = seed % (GO_N * GO_N);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const int i = y * GO_N + x;
            const float dx = (float)x + .5f - cx, dy = (float)y + .5f - cy, d = (dx * dx + dy * dy) * q + (float)(NOISE[(i + (int)turn) % (GO_N * GO_N)] - 128) * .0022f;
            if (d >= 1) continue;
            take(w, i, (int)((float)deep * (1 - d) * (PIECE[kind][i] <= GO_LIMBS ? 1.7f : 1)) + 6);
        }
    const int X = (int)fminf(GO_N - 1, fmaxf(0, cx)), Y = (int)fminf(GO_N - 1, fmaxf(0, cy)), z = PIECE[kind][Y * GO_N + X];
    if (!z || w->off >> z & 1) return 0;
    if (w->hurt[z] < 200) w->hurt[z]++;
    return w->hurt[z] >= (z <= GO_LIMBS ? 3 : 5) ? z : 0;
}
void go_break(go_wounds *w, int kind, int z) {
    w->any = true, w->off |= (uint16_t)(1u << z);
    for (int y = 0; y < GO_N; y++)
        for (int x = 0; x < GO_N; x++) {
            const int i = y * GO_N + x;
            if (PIECE[kind][i] == z) {
                if (z <= GO_LIMBS) w->cut[i] = 255;
                else if (w->cut[i] < MEAT + 12) w->cut[i] = (uint8_t)(MEAT + 4 + (NOISE[i] & 7));
            } else if (z <= GO_LIMBS && w->cut[i] < SKIN + 8 && NOISE[i] < 150)   /* the stump: raw, where the next piece begins */
                for (int k = 0; k < 4; k++) {
                    const int a = x + (k == 0) - (k == 1), b = y + (k == 2) - (k == 3);
                    if (a >= 0 && b >= 0 && a < GO_N && b < GO_N && PIECE[kind][b * GO_N + a] == z) { w->cut[i] = SKIN + 8; break; }
                }
        }
}
#define RIM 26          /* how wide the glowing edge is, */
#define BLACK 62        /* and the charred part ahead of it, in steps of 255 for the whole body */
static const uint8_t *order(float u, float v) {   /* when each cube goes: from the last wound outwards, but in patches */
    static uint8_t o[GO_N * GO_N];
    static float at[2] = {-9, -9};
    if (at[0] == u && at[1] == v) return o;
    at[0] = u, at[1] = v;
    for (int y = 0; y < GO_N; y++)
        for (int x = 0; x < GO_N; x++) {
            const float d = hypotf(((float)x + .5f) / GO_N - u, ((float)y + .5f) / GO_N - v);
            o[y * GO_N + x] = (uint8_t)(fminf(1, d * 1.25f) * 125 + (float)fx_lump(2 * x, 2 * y) * .44f + (float)(NOISE[y * GO_N + x] & 15));
        }
    return o;
}
static int front(float t) { return (int)(t * (255 + RIM + BLACK)) - RIM - BLACK; }
void go_burn(ad_body *b, float u, float v, float t, uint32_t ms) {
    if (b->art->px != NOW || b->art->n != GO_N) return;
    const uint8_t *o = order(u, v);
    const int f = front(t), beat = (int)(ms / 45);
    for (int i = 0; i < GO_N * GO_N; i++) {
        if (!NOW[i]) continue;
        const int w = o[i] - f;
        if (w >= RIM + BLACK) continue;
        if (w < 0) { NOW[i] = THICK[i] = 0; continue; }
        const int q = (NOISE[i] + beat * 37) & 63;   /* it flickers */
        if (w < RIM) {
            const int h = WHITE - w * 8 / RIM - (q < 18);
            NOW[i] = (uint8_t)(h < HOT + 1 ? HOT + 1 : h);
            THICK[i] = (uint8_t)(1 + (THICK[i] - 1) * (w + 8) / (RIM + 8));   /* thinner and thinner */
        } else if (NOISE[i] * BLACK > (w - RIM) * 256) {   /* black, the more the nearer the fire is, with cracks that glow */
            const bool crack = ((fx_lump(2 * (i % GO_N) + 31, 2 * (i / GO_N) + 17) >> 3) & 3) == 0;
            NOW[i] = (uint8_t)(crack ? HOT + 1 + (q >> 4) : NOISE[i] & 1 ? CHAR : ASH);
        }
    }
}
void go_burnt(const go_wounds *w, int kind, const uint8_t *px, float u, float v, float from, float to, void (*off)(void *, int, int), void *me) {
    if (!ready) return;
    const uint8_t *o = order(u, v);
    const int a = front(from), b = front(to);
    for (int i = 0; i < GO_N * GO_N; i++)
        if (px[i] && o[i] >= a && o[i] < b && !(PIECE[kind][i] <= GO_LIMBS && w->cut[i] > 200)) off(me, i % GO_N, i / GO_N);
}
void go_dress(const go_wounds *w, int kind, const ad_body *a, const uint8_t *in, ad_body *o) {
    uint8_t *px = NOW, *deep = THICK, *lit = LIGHT;
    static ad_art art = {0, NOW};
    const int n = a->art->n, z = GO_N / n, levels = 7 * n / 24;
    const uint8_t *under = z == 1 ? UNDER[kind] : HALF[kind];
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const int i = y * n + x, j = (y * GO_N + x) * z;
            int c = w->cut[j], d = a->deep[i];
            uint8_t v = a->art->px[i];
            if (z == 2) c = (c + w->cut[j + 1] + w->cut[j + GO_N] + w->cut[j + GO_N + 1] + 2) >> 2;
            if (w->pierced) {
                const int dx=x*z-24, dy=y*z-25;
                if (dx*dx+dy*dy < 40) { px[i]=deep[i]=0; continue; }
            }
            if (!v || c < SKIN / 2) { px[i] = v, deep[i] = (uint8_t)d; continue; }
            const bool limb = PIECE[kind][j] <= GO_LIMBS;
            if (limb && c > 90 && c >= d) { px[i] = deep[i] = 0; continue; }   /* through and through */
            const int most = d * 3 / 5;   /* the rest of it never goes: the skull stays until it dies */
            d -= c < most ? c : most;
            const int q = (d * levels + 127) / 255;
            deep[i] = (uint8_t)((q < 1 ? 1 : q) * 255 / levels);
            if (v < AD_GLOWS && c >= SKIN) {
                const uint8_t raw = NOISE[j] < 40 ? DEEP : NOISE[j] < 120 ? DARK : NOISE[j] < 215 ? RED : WET;
                v = c < MEAT ? raw : under[i] ? under[i] : v;
            } else if (v < AD_GLOWS && (NOISE[j] & 3) == 0)
                v = DARK;   /* spattered round the edge */
            px[i] = v;
        }
    /* the light falls differently where the shape has changed */
    const float k = (float)n * .11f / 255;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const int i = y * n + x;
            const int l = x ? deep[i - 1] : 0, r = x < n - 1 ? deep[i + 1] : 0, t = y ? deep[i - n] : 0, b = y < n - 1 ? deep[i + n] : 0;
            if (deep[i] == a->deep[i] && (!x || l == a->deep[i - 1]) && (x == n - 1 || r == a->deep[i + 1]) && (!y || t == a->deep[i - n]) && (y == n - 1 || b == a->deep[i + n])) { lit[i] = a->lit[i]; continue; }
            const float nx = (float)(l - r) * k, ny = (float)(t - b) * k, s = .52f + .62f * (.66f - .42f * nx - .62f * ny) / sqrtf(nx * nx + ny * ny + 1);
            const int g = 4 + (int)(fmaxf(0, fminf(1, (s - .35f) / .87f)) * 11);
            lit[i] = (uint8_t)(g > 15 ? 15 : g);
        }
    art.n = (uint8_t)n;
    ad_fresh[1].px = px, memcpy(ad_fresh[1].box, in, 4);
    *o = *a, o->art = &art, o->deep = deep, o->lit = lit, o->under = z > 1 ? UNDER[kind] : NULL, o->under_z = z;
}
