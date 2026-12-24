#include "fr0g_ar_cowl.h"
#include "fr0g_police.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

uint32_t cowl_px[COWL_H][1280];
int16_t cowl_x[COWL_H][2][2];
static uint32_t looks[2][COWL_H][1280];   // the empty panels: the game's, the police's
static uint32_t (*base)[1280] = looks[0];
static bool made;

// the outline: a rounded dome. Left one, in the picture's own pixels; the right one is its mirror image
#define DOME_X 288.0f
#define DOME_Y 742.0f
#define DOME_RX 312.0f
#define DOME_RY 184.0f
#define DOME_N 2.7f
#define PIC_X0 160
#define PIC_X1 1120

#define C_BODY 0xff0e0f1au
#define C_BODY2 0xff171a2cu
#define C_LINE 0xff3b4062u
#define C_EDGE 0xff6f779fu
#define C_LABEL 0xffa3a9cbu
#define C_OFF 0xff23263cu
#define C_WHITE 0xfffff4cfu
#define C_AMBER 0xffffbf39u
#define C_RED 0xffff5048u
#define C_GREEN 0xff9bee42u

static const uint8_t ABC[26][7] = {
    {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30}, {14, 17, 16, 16, 16, 17, 14}, {30, 17, 17, 17, 17, 17, 30}, {31, 16, 16, 30, 16, 16, 31}, {31, 16, 16, 30, 16, 16, 16}, {14, 17, 16, 23, 17, 17, 14},
    {17, 17, 17, 31, 17, 17, 17}, {14, 4, 4, 4, 4, 4, 14}, {7, 2, 2, 2, 2, 18, 12}, {17, 18, 20, 24, 20, 18, 17}, {16, 16, 16, 16, 16, 16, 31}, {17, 27, 21, 21, 17, 17, 17}, {17, 25, 21, 19, 17, 17, 17}, {14, 17, 17, 17, 17, 17, 14},
    {30, 17, 17, 30, 16, 16, 16}, {14, 17, 17, 17, 21, 18, 13}, {30, 17, 17, 30, 20, 18, 17}, {15, 16, 16, 14, 1, 1, 30}, {31, 4, 4, 4, 4, 4, 4}, {17, 17, 17, 17, 17, 17, 14}, {17, 17, 17, 17, 17, 10, 4}, {17, 17, 17, 21, 21, 27, 17},
    {17, 17, 10, 4, 10, 17, 17}, {17, 17, 10, 4, 4, 4, 4}, {31, 1, 2, 4, 8, 16, 31}};
static const uint8_t NUM[10][7] = {{14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 6, 8, 16, 31}, {31, 2, 4, 2, 1, 17, 14}, {2, 6, 10, 18, 31, 2, 2}, {31, 16, 30, 1, 1, 17, 14}, {6, 8, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8}, {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 2, 12}};

static void fill(int x, int y, int w, int h, uint32_t c) {   // screen pixels
    for (int j = y - COWL_Y0; j < y - COWL_Y0 + h; j++)
        for (int i = x; i < x + w; i++)
            if (j >= 0 && j < COWL_H && i >= 0 && i < 1280 && base[j][i])   // never outside the dome
                cowl_px[j][i] = c;
}
static int glyph(int x, int y, int k, const uint8_t *g, uint32_t hi, uint32_t lo) {
    for (int j = 0; j < 7; j++)
        for (int i = 0; i < 5; i++)
            if (g[j] >> (4 - i) & 1)
                fill(x + i * k, y + j * k, k, k, j < 4 ? hi : lo);
    return x + 6 * k;
}
const uint8_t *cowl_glyph(char c) {
    static const uint8_t DASH[7] = {0, 0, 0, 31, 0, 0, 0}, COLON[7] = {0, 4, 4, 0, 4, 4, 0};
    return c >= 'A' && c <= 'Z' ? ABC[c - 'A'] : c >= '0' && c <= '9' ? NUM[c - '0'] : c == '-' ? DASH : c == ':' ? COLON : NULL;
}
static int words(int x, int y, int k, const char *t, uint32_t hi, uint32_t lo) {
    for (; *t; t++) {
        const uint8_t *g = cowl_glyph(*t);
        if (g)
            x = glyph(x, y, k, g, hi, lo);
        else
            x += 4 * k;
    }
    return x;
}
static void clear(cowl_box b) {
    for (int y = b.y0 - COWL_Y0; y < b.y1 - COWL_Y0; y++)
        memcpy(&cowl_px[y][b.x0], &base[y][b.x0], sizeof(uint32_t) * (size_t)(b.x1 - b.x0));
}
static void well(int x, int y, int w, int h) {   // a sunk window, as in Doom's bar
    fill(x, y, w, h, C_BODY), fill(x, y, w, 2, 0xff05060bu), fill(x, y, 2, h, 0xff05060bu), fill(x, y + h - 2, w, 2, C_LINE), fill(x + w - 2, y, 2, h, C_LINE);
}
static float dome(float x, float y) {   // below 1 = inside
    return powf(fabsf(x - DOME_X) / DOME_RX, DOME_N) + powf(fabsf(y - DOME_Y) / DOME_RY, DOME_N);
}

// where everything sits. L = the left panel, R = the right one
enum { P_HP, P_HPBAR, P_KEYS, P_SCORE, P_KILLS, P_AMMO, P_ARMS, P_TABLE };
static const cowl_box AT[] = {
    [P_HP] = {188, 612, 330, 662}, [P_HPBAR] = {188, 670, 400, 684}, [P_KEYS] = {424, 634, 500, 700}, [P_SCORE] = {188, 690, 330, 712}, [P_KILLS] = {338, 612, 414, 662},
    [P_AMMO] = {950, 598, 1092, 648}, [P_ARMS] = {780, 634, 936, 700}, [P_TABLE] = {950, 656, 1092, 712},
};
static uint32_t was[8];

void cowl_init(void) {
    if (made)
        return;
    made = true;
    // how far round the rim each direction is, so that the police's chequers are all the same size
    static float arc[1025];
    for (int k = 1; k <= 1024; k++) {
        const float a0 = 3.1415927f * (float)(k - 1) / 1024, a1 = 3.1415927f * (float)k / 1024;
        const float r0 = powf(powf(fabsf(cosf(a0)) / DOME_RX, DOME_N) + powf(sinf(a0) / DOME_RY, DOME_N), -1 / DOME_N), r1 = powf(powf(fabsf(cosf(a1)) / DOME_RX, DOME_N) + powf(fabsf(sinf(a1)) / DOME_RY, DOME_N), -1 / DOME_N);
        arc[k] = arc[k - 1] + hypotf(r1 * cosf(a1) - r0 * cosf(a0), r1 * sinf(a1) - r0 * sinf(a0));
    }
    for (int j = 0; j < COWL_H; j++) {
        cowl_x[j][0][0] = PIC_X0, cowl_x[j][0][1] = PIC_X0, cowl_x[j][1][0] = PIC_X1, cowl_x[j][1][1] = PIC_X1;
        for (int i = PIC_X0; i < 640; i++) {
            const float x = (float)i + .5f, y = (float)(j + COWL_Y0) + .5f, d = dome(x, y);
            if (d >= 1)
                continue;
            // how many pixels in from the edge: the rim is drawn in steps of that
            const float gx = dome(x + 1, y) - d, gy = dome(x, y + 1) - d, in = (1 - d) / (hypotf(gx, gy) + 1e-6f);
            const uint32_t c = in < 2 ? 0xff05060bu : in < 5 ? C_EDGE : in < 8 ? C_LINE : in < 11 ? 0xff05060bu : ((i ^ (j + COWL_Y0)) & 7) == 0 && in > 14 ? 0xff12141fu : C_BODY2;
            looks[0][j][i] = looks[0][j][1279 - i] = c;
            float a = atan2f(DOME_Y - y, x - DOME_X);
            a = a < 0 ? 0 : a;
            const int col = (int)(arc[(int)(a / 3.1415927f * 1024)] / 9), row = (int)((in - 8) / 9);
            looks[1][j][i] = looks[1][j][1279 - i] = in < 2 ? 0xff05060bu : in < 5 ? 0xffdfe8ffu : in < 8 ? 0xff05060bu : in < 26 ? ((col ^ row) & 1 ? 0xfff2f6ffu : 0xff1a3fc4u) : in < 28 ? 0xff05060bu : in < 30 ? 0xff4a6fd8u
                : ((i ^ (j + COWL_Y0)) & 7) == 0 ? 0xff0a1430u : 0xff0c1a40u;
            if (i + 1 > cowl_x[j][0][1])
                cowl_x[j][0][1] = (int16_t)(i + 1), cowl_x[j][1][0] = (int16_t)(1279 - i);
        }
    }
    pol_init();
    memcpy(cowl_px, looks[1], sizeof cowl_px), base = looks[1];
    words(290, 618, 5, "POLICE", 0xffffffffu, 0xffb8ccffu);
    words(290, 700, 2, "FR0GZERO PD", 0xff7f9cf0u, 0xff7f9cf0u);
    words(908, 606, 2, "PURSUIT", 0xff9fb6ffu, 0xff9fb6ffu);
    memcpy(looks[1], cowl_px, sizeof cowl_px);
    memcpy(cowl_px, looks[0], sizeof cowl_px), base = looks[0];
    // what never changes: the windows' names
    words(190, 594, 2, "HEALTH", C_LABEL, C_LABEL);
    words(344, 594, 2, "KILLS", C_LABEL, C_LABEL);
    words(430, 616, 2, "KEYS", C_LABEL, C_LABEL);
    words(828, 616, 2, "ARMS", C_LABEL, C_LABEL);
    memcpy(looks[0], cowl_px, sizeof cowl_px);
    memset(was, 0xff, sizeof was);
}

static void icon(const uint32_t *px, int w, int h, int x, int y, int W, int Hh, bool dim) {   // a picture of the game's in a window of W x Hh, as big as fits in whole pixels
    int k = W / w < Hh / h ? W / w : Hh / h;
    k = k < 1 ? 1 : k > 2 ? 2 : k;
    x += (W - w * k) / 2, y += (Hh - h * k) / 2;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            uint32_t c = px[j * w + i];
            if (!c)
                continue;
            if (dim)
                c = 0xff000000u | ((c >> 2 & 0x3f3f3fu) + 0x0a0b14u);
            fill(x + i * k, y + j * k, k, k, c);
        }
}

int cowl_step(const ar_game *g, uint32_t ms, cowl_box out[COWL_PARTS]) {
    int n = 0;
    const int hp = g->hp < 0 ? 0 : g->hp, w = g->weapon, am = g->ammo[w];
    const bool hit = g->hurt_at && ms - g->hurt_at < 500 && ms % 160 < 80, dry = !am && ms % 400 < 200;
    const bool low = w == AG_MINIGUN ? am <= 20 : am <= 1, keyed = g->keys_at && ms - g->keys_at < 900 && ms % 180 < 90;
    const uint32_t c = hp > 60 ? C_GREEN : hp > 30 ? C_AMBER : C_RED;
    const uint32_t now[8] = {
        [P_HP] = (uint32_t)hp | (uint32_t)hit << 8, [P_HPBAR] = (uint32_t)(hp + 9) / 10 | (uint32_t)(hp > 60 ? 0 : hp > 30 ? 1 : 2) << 8, [P_KEYS] = (uint32_t)g->keys | (uint32_t)keyed << 8,
        [P_SCORE] = g->score, [P_KILLS] = g->kills, [P_AMMO] = (uint32_t)am | (uint32_t)w << 8 | (uint32_t)dry << 12, [P_ARMS] = (uint32_t)w | (uint32_t)!g->ammo[0] << 4 | (uint32_t)!g->ammo[1] << 5 | (uint32_t)!g->ammo[2] << 6,
        [P_TABLE] = (uint32_t)g->ammo[0] | (uint32_t)g->ammo[1] << 8 | (uint32_t)g->ammo[2] << 16 | (uint32_t)w << 24,
    };
    char t[12];
    for (int p = 0; p < 8; p++) {
        if (now[p] == was[p])
            continue;
        was[p] = now[p];
        const cowl_box b = AT[p];
        clear(b);
        switch (p) {
        case P_HP: {
            static const uint8_t HEART[7] = {0x36, 0x7f, 0x7f, 0x7f, 0x3e, 0x1c, 0x08};
            for (int j = 0; j < 7; j++)
                for (int i = 0; i < 7; i++)
                    if (HEART[j] >> (6 - i) & 1)
                        fill(b.x0 + i * 5, b.y0 + 8 + j * 5, 5, 5, hit ? C_WHITE : j < 2 && i > 0 && i < 3 ? 0xffffb0a8u : j > 4 ? 0xffa3181fu : 0xffe8323cu);
            snprintf(t, sizeof t, "%d", hp);
            words(b.x0 + 44, b.y0 + 4, 5 + (hp > 99 ? 0 : 1), t, hit ? 0xffff9a90u : C_WHITE, hit ? C_RED : c);
            break;
        }
        case P_HPBAR:
            for (int i = 0; i < 10; i++)
                fill(b.x0 + i * 21, b.y0 + 1, 18, 11, i < (hp + 9) / 10 ? c : C_OFF), fill(b.x0 + i * 21, b.y0 + 1, 18, 3, i < (hp + 9) / 10 ? C_WHITE : C_OFF);
            break;
        case P_KEYS: {   // three key cards, as in Doom: blue, yellow, red
            static const uint32_t K[3][2] = {{0xff3f7bffu, 0xffa8c6ffu}, {0xffffc92au, 0xfffff0a8u}, {0xffff3b30u, 0xffffb0a8u}};
            for (int i = 0; i < 3; i++) {
                const int x = b.x0 + 4 + i * 23, y = b.y0 + 6;
                const bool has = g->keys >> i & 1;
                well(x - 3, y - 4, 22, 46);
                fill(x + 1, y + 2, 14, 32, has ? (keyed ? C_WHITE : K[i][0]) : C_OFF);
                if (has)
                    fill(x + 1, y + 2, 14, 3, K[i][1]), fill(x + 3, y + 9, 10, 5, 0xff16182au), fill(x + 3, y + 26, 3, 5, 0xff16182au), fill(x + 9, y + 26, 3, 5, 0xff16182au);
            }
            break;
        }
        case P_SCORE:
            snprintf(t, sizeof t, "%05u", g->score > 99999u ? 99999u : g->score);
            words(b.x0 + 2, b.y0 + 3, 2, "SCORE", C_LABEL, C_LABEL), words(b.x0 + 70, b.y0 + 3, 2, t, C_GREEN, C_GREEN);
            break;
        case P_KILLS:
            snprintf(t, sizeof t, "%u", g->kills > 999u ? 999u : g->kills);
            words(b.x0 + 6, b.y0 + 8, g->kills > 99 ? 4 : 5, t, C_WHITE, C_AMBER);
            break;
        case P_AMMO:
            snprintf(t, sizeof t, "%d", am);
            words(b.x1 - 6 - (int)strlen(t) * 36, b.y0 + 4, 6, t, low ? 0xffff9a90u : C_WHITE, dry ? C_WHITE : low ? C_RED : C_AMBER);
            break;
        case P_ARMS:
            for (int i = 0; i < AG_WEAPONS; i++) {
                int pw, ph;
                const uint32_t *px = ag_icon((ag_weapon)i, &pw, &ph);
                const int x = b.x0 + i * 52, y = b.y0 + 2;
                const bool on = i == w, none = !g->ammo[i];
                well(x, y, 49, 58);
                if (on)
                    fill(x, y, 49, 3, C_AMBER), fill(x, y + 55, 49, 3, C_AMBER), fill(x, y, 3, 58, C_AMBER), fill(x + 46, y, 3, 58, C_AMBER);
                t[0] = (char)('1' + i), t[1] = 0;
                words(x + 7, y + 7, 2, t, on ? C_WHITE : none ? 0xff4a4f70u : C_AMBER, on ? C_AMBER : none ? 0xff4a4f70u : C_AMBER);
                if (px)
                    icon(px, pw, ph, x + 4, y + 22, 41, 32, none);
            }
            break;
        case P_TABLE: {
            static const char *NAME[AG_WEAPONS] = {"SHELLS", "BULLETS", "ROCKETS"};
            static const int MOST[AG_WEAPONS] = {AG_SHELLS, AG_BULLETS, AG_ROCKETS};
            for (int i = 0; i < AG_WEAPONS; i++) {
                const int y = b.y0 + i * 19;
                const uint32_t q = i == w ? C_WHITE : g->ammo[i] ? C_LABEL : C_RED;
                words(b.x0, y, 2, NAME[i], i == w ? C_AMBER : C_LABEL, i == w ? C_AMBER : C_LABEL);
                snprintf(t, sizeof t, "%d", g->ammo[i]);
                words(b.x1 - 4 - (int)strlen(t) * 12, y, 2, t, q, q);
                (void)MOST;
            }
            break;
        }
        }
        out[n++] = b;
    }
    return n;
}

static bool police;
static uint32_t pwas[4];
void cowl_dress(bool p) {
    if (p == police)
        return;
    police = p, base = looks[p];
    memcpy(cowl_px, base, sizeof cowl_px);
    memset(was, 0xff, sizeof was), memset(pwas, 0xff, sizeof pwas);
}
int cowl_police(const char *unit, uint32_t ms, uint32_t since, cowl_box out[COWL_PARTS]) {
    static const cowl_box LEFT = {172, 604, 172 + 2 * POL_BW, 716}, RIGHT = {1108 - 2 * POL_BW, 604, 1108, 716}, UNIT = {290, 662, 480, 684}, TIME = {800, 628, 994, 672}, CODE = {860, 684, 994, 706};
    const uint32_t turn = ms / 55 % POL_TURNS, s = (ms - since) / 1000, blink = ms / 480 & 1;
    int n = 0;
    char t[16];
    if (pwas[0] != turn) {
        pwas[0] = turn;
        for (int side = 0; side < 2; side++) {
            const cowl_box b = side ? RIGHT : LEFT;
            clear(b);
            const uint32_t *p = pol_beacon(side ? (int)(POL_TURNS + 5 - turn) : (int)turn, side);
            for (int y = 0; y < POL_BH; y++)
                for (int x = 0; x < POL_BW; x++)
                    if (p[y * POL_BW + x])
                        fill(b.x0 + 2 * x, b.y0 + 2 * y, 2, 2, p[y * POL_BW + x]);
            out[n++] = b;
        }
    }
    uint32_t h = 5381;
    for (const char *c = unit; *c; c++)
        h = h * 33 + (uint8_t)*c;
    if (pwas[1] != h) {
        pwas[1] = h, clear(UNIT);
        snprintf(t, sizeof t, "UNIT %.4s", !strncmp(unit, "MK", 2) ? unit + 2 : unit);
        words(UNIT.x0, UNIT.y0, 3, t, C_AMBER, C_AMBER), out[n++] = UNIT;
    }
    if (pwas[2] != s) {
        pwas[2] = s, clear(TIME);
        snprintf(t, sizeof t, "%u:%02u", s / 60 % 100, s % 60);
        words(TIME.x1 - 4 - (int)strlen(t) * 36, TIME.y0 + 1, 6, t, 0xffffffffu, 0xffb8ccffu), out[n++] = TIME;
    }
    if (pwas[3] != blink) {
        pwas[3] = blink, clear(CODE);
        words(CODE.x1 - 4 - 104, CODE.y0, 3, "CODE 3", blink ? 0xffff4048u : 0xff5c8cffu, blink ? 0xffff4048u : 0xff5c8cffu), out[n++] = CODE;
    }
    return n;
}
bool cowl_police_on(void) { return police; }
