#include "fr0g_police.h"
#include "fr0g_ar_cowl.h"

#include <math.h>
#include <string.h>

static uint32_t beacon[2][POL_TURNS][POL_BW * POL_BH];
static const uint32_t RAMP[2][10] = {
    {0xff2a0409u, 0xff4a0710u, 0xff750b18u, 0xffa51020u, 0xffd61a2au, 0xffff2f3au, 0xffff5a50u, 0xffff9078u, 0xffffc8a8u, 0xfffff3e0u},
    {0xff050b34u, 0xff08145cu, 0xff0c2090u, 0xff1433c8u, 0xff1f4cf4u, 0xff3b73ffu, 0xff6397ffu, 0xff94bbffu, 0xffc6dcffu, 0xfff2f8ffu}};
static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

void pol_init(void) {   // the beacon: a glass dome with a lamp and its mirror turning inside
    const float cx = (POL_BW - 1) / 2.0f;
    for (int t = 0; t < POL_TURNS; t++) {
        const float a = 6.2831853f * (float)t / POL_TURNS, lx = sinf(a) * .6f, face = cosf(a) > 0 ? cosf(a) : 0;
        for (int y = 0; y < POL_BH; y++)
            for (int x = 0; x < POL_BW; x++) {
                const float dx = (float)x - cx, fy = (float)y;
                uint32_t c[2] = {0, 0};
                const float w = y < 6 ? 0 : y < 18 ? 17 * powf(1 - powf((18 - fy) / 12.15f, 2.3f), 1 / 2.3f) : y < 42 ? 17 : 0;
                if (w > 0 && fabsf(dx) <= w) {
                    const float u = dx / w, deep = sqrtf(1 - u * u > 0 ? 1 - u * u : 0), v = (fy - 27) / 10;
                    float l = .12f + .22f * deep + (.42f + .25f * face) * expf(-(u - lx) * (u - lx) / .35f) * expf(-v * v * .35f);
                    l += (.35f + .65f * face) * expf(-(u - lx) * (u - lx) / .05f - v * v);
                    if ((x + 1) % 4 == 0)   // the ribs of the glass
                        l *= .86f;
                    if (fabsf(dx) > w - 1.2f)
                        l *= .5f;
                    if (u > -.72f && u < -.5f && y > 12 && y < 31)   // the room in the glass
                        l += .30f;
                    int k = (int)(l * 10 + ((float)BAYER[y & 3][x & 3] - 7.5f) / 22);
                    k = k < 0 ? 0 : k > 9 ? 9 : k;
                    c[0] = RAMP[0][k], c[1] = RAMP[1][k];
                } else if ((y >= 42 && y < 46 && fabsf(dx) < 20) || (y >= 46 && y < 54 && fabsf(dx) < 23)) {   // chrome ring, black foot
                    const float u = dx / 23, s = .5f + .5f * cosf((u + .25f) * 4.2f);
                    const int g = y < 46 ? 70 + (int)(150 * s) - (y - 42) * 12 : 22 + (int)(38 * s) + (y == 46 ? 30 : 0);
                    c[0] = c[1] = 0xff000000u | (uint32_t)g << 16 | (uint32_t)(g + 2) << 8 | (uint32_t)(g + 10);
                    const float hot = y < 46 ? expf(-(u - lx * .8f) * (u - lx * .8f) / .08f) * (.3f + .7f * face) : 0;
                    if (hot > .45f)
                        c[0] = RAMP[0][5 + (int)(hot * 3)], c[1] = RAMP[1][5 + (int)(hot * 3)];
                } else if (fabsf(sinf(a)) > .3f && dx * sinf(a) > 0 && y > 4 && y < 42) {   // the beam leaving the glass, sideways
                    const float out = fabsf(dx) - 17, spread = 5 + out * .9f, d = fabsf(fy - 27) / spread;
                    const float l = (1 - d) * fabsf(sinf(a)) * (1 - out / 14) * 17;
                    if (d < 1 && l > (float)BAYER[y & 3][x & 3])
                        c[0] = RAMP[0][l > 10 ? 6 : 4], c[1] = RAMP[1][l > 10 ? 6 : 4];
                }
                beacon[0][t][y * POL_BW + x] = c[0], beacon[1][t][y * POL_BW + x] = c[1];
            }
    }
}
const uint32_t *pol_beacon(int turn, bool blue) { return beacon[blue][turn & (POL_TURNS - 1)]; }

static int beat(uint32_t ms) { return (int)(ms / POL_BEAT_MS % 16); }
int pol_side(uint32_t ms) { return beat(ms) < 8 ? 1 : 2; }
uint32_t pol_key(uint32_t ms, uint32_t since) {
    const uint32_t t = ms - since;
    return (uint32_t)beat(ms) | (t < POL_TAPE_MS + 100 ? (t / 16 + 1) << 8 : 0);
}

#define BAR_W 220
#define BAR_H 19
#define LAMP_W 19
#define TAPE_H 26
static ad_box bar(uint32_t *plane, int stride, int x0, int y0, uint32_t ms) {
    const int b = beat(ms), phase = b % 8, lit = phase < 6 && !(phase & 1) ? phase / 2 : -1;
    for (int y = 0; y < BAR_H; y++)
        for (int x = 0; x < BAR_W; x++) {
            uint32_t c;
            const int in = x < BAR_W - 1 - x ? x : BAR_W - 1 - x;   // from the nearer end
            if (y >= BAR_H - 5) {   // the rail it sits on
                if (in < 6 + (y - BAR_H + 5))
                    continue;
                c = y == BAR_H - 5 ? 0xff7d859fu : y == BAR_H - 4 ? 0xff3b4058u : 0xff14161fu;
                if ((x / 3 + y) % 9 == 0 && y == BAR_H - 2)
                    c = 0xff4a5070u;
            } else if (in + y < 4 || in < 1)
                continue;   // rounded shoulders
            else if (in < 3 || y == 0)
                c = 0xff10121bu;
            else if (in >= 3 + 5 * LAMP_W) {   // the middle: a chequered plate
                const int m = x - (3 + 5 * LAMP_W);
                c = ((m / 4 + (y - 1) / 4) & 1) ? 0xfff2f6ffu : 0xff1a3fc4u;
                if (y == 1)
                    c = 0xffffffffu;
            } else {
                const bool blue = x > BAR_W / 2;
                const int n = (in - 3) / LAMP_W, i = (in - 3) % LAMP_W;
                if (i == LAMP_W - 1) {
                    c = 0xff0a0b12u;   // the gap between two lamps
                } else {
                    const bool mine = blue == (b >= 8), on = mine && lit >= 0 && (lit == 2 || (n & 1) == lit), after = mine && !on;
                    const float dx = ((float)i - 8.5f) / 9, dy = ((float)y - 7) / 7, r = dx * dx + dy * dy;
                    float l = on ? 1.02f - r * .42f : (after ? .36f : .22f) - r * .12f;
                    if (i % 6 == 2 && y % 4 == 3)   // the little lights in it
                        l += on ? .3f : .12f;
                    if (y == 2 && i > 2 && i < 12)
                        l += .2f;   // the shine on the glass
                    const int k = (int)(l * 10);
                    c = RAMP[blue][k < 0 ? 0 : k > 9 ? 9 : k];
                }
            }
            plane[(y0 + y) * stride + x0 + x] = c;
        }
    // its light on the air below
    if (lit >= 0) {
        const bool blue = b >= 8;
        const int a = blue ? BAR_W - 3 - 5 * LAMP_W : 3;
        for (int y = 0; y < 9; y++)
            for (int x = a + y; x < a + 5 * LAMP_W - y; x++)
                if (BAYER[y & 3][x & 3] < 9 - y)
                    plane[(y0 + BAR_H + y) * stride + x0 + x] = RAMP[blue][5];
    }
    return (ad_box){x0, y0, x0 + BAR_W, y0 + BAR_H + 9};
}
static ad_box wash(uint32_t *plane, int stride, int edge, int dir, int h, bool blue) {   // light down one side of the picture, thinning out inwards
    enum { DEEP = 22 };
    for (int y = 0; y < h; y++) {
        const float v = fabsf((float)y - (float)h * .45f) / ((float)h * .62f);
        const int far = (int)(DEEP * (1 - v * v));
        for (int i = 0; i < far; i++)
            if (BAYER[y & 3][i & 3] < 13 - i * 13 / far)
                plane[y * stride + edge + dir * i] = RAMP[blue][i < 3 ? 6 : i < 9 ? 5 : 4];
    }
    return dir > 0 ? (ad_box){edge, 0, edge + DEEP, h} : (ad_box){edge - DEEP + 1, 0, edge + 1, h};
}
static ad_box tape(uint32_t *plane, int stride, int x0, int x1, int y0, uint32_t t) {   // rolls out from the right, runs, and is pulled away to the left
    static const char SAY[] = "POLICE LINE   DO NOT CROSS   FR0GZERO   ";
    const int w = x1 - x0, run = (int)(t / 9), n = (int)sizeof SAY - 1;
    const float in = t < 320 ? (float)t / 320 : 1, out = t > POL_TAPE_MS - 320 ? (float)(t - (POL_TAPE_MS - 320)) / 320 : 0;
    const int a = x0 + (int)((float)w * (1 - in) * (1 - in)), b = x1 - (int)((float)w * out * out);
    if (b <= a)
        return (ad_box){0, 0, 0, 0};
    for (int y = 0; y < TAPE_H; y++)
        for (int x = a; x < b; x++) {
            uint32_t c;
            const int s = x - x0 + run;
            if (y < 6 || y >= TAPE_H - 6)
                c = ((s / 3 + (y < 6 ? y : y - TAPE_H + 6) / 3) & 1) ? 0xfff2f6ffu : 0xff1a3fc4u;
            else {
                const int gx = s % 12 / 2, gy = y - 6, ch = s / 12 % n;   // letters of 5 x 7, twice as wide as they are fine
                const uint8_t *g = cowl_glyph(SAY[ch]);
                const bool ink = g && gx < 5 && gy < 14 && (g[gy / 2] >> (4 - gx) & 1);
                c = ink ? 0xff12131cu : gy == 0 ? 0xffffe27au : gy > 11 ? 0xffe0a512u : 0xffffc72cu;
            }
            plane[(y0 + y) * stride + x] = c;
        }
    return (ad_box){a, y0, b, y0 + TAPE_H};
}
int pol_draw(uint32_t *plane, int stride, int x0, int x1, int h, uint32_t ms, uint32_t since, ad_box out[4]) {
    const uint32_t t = ms - since;
    int n = 0;
    const bool blue = pol_side(ms) == 2;
    if (beat(ms) % 8 < 6)   // one long glow a side: the fast flashes stay up in the bar, where they are small
        out[n++] = blue ? wash(plane, stride, x1 - 1, -1, h, true) : wash(plane, stride, x0, 1, h, false);
    const int up = t < 260 ? (int)((260 - t) * 30 / 260) : 0;   // slides in from above
    if (!up)
        out[n++] = bar(plane, stride, (x0 + x1 - BAR_W) / 2, 2, ms);
    if (t > 120 && t < POL_TAPE_MS + 120) {
        const ad_box b = tape(plane, stride, x0, x1, 32, t - 120 < POL_TAPE_MS ? t - 120 : POL_TAPE_MS);
        if (b.x1 > b.x0)
            out[n++] = b;
    }
    return n;
}
