#include "fr0g_ar_cowl.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

uint32_t cowl_px[COWL_H][1280];
int16_t cowl_x[COWL_H][2][2];
static uint32_t base[COWL_H][1280];   // the empty panels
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
static const uint8_t *letter(char c) { return c >= 'A' && c <= 'Z' ? ABC[c - 'A'] : c >= '0' && c <= '9' ? NUM[c - '0'] : NULL; }
static int words(int x, int y, int k, const char *t, uint32_t hi, uint32_t lo) {
    for (; *t; t++) {
        const uint8_t *g = letter(*t);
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
enum { P_HP, P_HPBAR, P_SCORE, P_KILLS, P_AMMO, P_ARMS, P_TABLE, P_ALL };
static const cowl_box AT[] = {
    [P_HP] = {188, 612, 330, 662}, [P_HPBAR] = {188, 670, 468, 684}, [P_SCORE] = {188, 690, 330, 712}, [P_KILLS] = {384, 612, 500, 662},
    [P_AMMO] = {950, 598, 1092, 648}, [P_ARMS] = {780, 634, 936, 700}, [P_TABLE] = {950, 656, 1092, 712},
};
static uint32_t was[8];

void cowl_init(void) {
    if (made)
        return;
    made = true;
    for (int j = 0; j < COWL_H; j++) {
        cowl_x[j][0][0] = PIC_X0, cowl_x[j][0][1] = PIC_X0, cowl_x[j][1][0] = PIC_X1, cowl_x[j][1][1] = PIC_X1;
        for (int i = PIC_X0; i < 640; i++) {
            const float x = (float)i + .5f, y = (float)(j + COWL_Y0) + .5f, d = dome(x, y);
            if (d >= 1)
                continue;
            // how many pixels in from the edge: the rim is drawn in steps of that
            const float gx = dome(x + 1, y) - d, gy = dome(x, y + 1) - d, in = (1 - d) / (hypotf(gx, gy) + 1e-6f);
            const uint32_t c = in < 2 ? 0xff05060bu : in < 5 ? C_EDGE : in < 8 ? C_LINE : in < 11 ? 0xff05060bu : ((i ^ (j + COWL_Y0)) & 7) == 0 && in > 14 ? 0xff12141fu : C_BODY2;
            base[j][i] = base[j][1279 - i] = c;
            if (i + 1 > cowl_x[j][0][1])
                cowl_x[j][0][1] = (int16_t)(i + 1), cowl_x[j][1][0] = (int16_t)(1279 - i);
        }
    }
    memcpy(cowl_px, base, sizeof base);
    // what never changes: the windows' names
    words(190, 594, 2, "HEALTH", C_LABEL, C_LABEL);
    words(390, 594, 2, "KILLS", C_LABEL, C_LABEL);
    words(828, 616, 2, "ARMS", C_LABEL, C_LABEL);
    memcpy(base, cowl_px, sizeof base);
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
    const bool low = w == AG_MINIGUN ? am <= 20 : am <= 1;
    const uint32_t c = hp > 60 ? C_GREEN : hp > 30 ? C_AMBER : C_RED;
    const uint32_t now[P_ALL] = {
        [P_HP] = (uint32_t)hp | (uint32_t)hit << 8, [P_HPBAR] = (uint32_t)(hp + 9) / 10 | (uint32_t)(hp > 60 ? 0 : hp > 30 ? 1 : 2) << 8,
        [P_SCORE] = g->score, [P_KILLS] = g->kills, [P_AMMO] = (uint32_t)am | (uint32_t)w << 8 | (uint32_t)dry << 12, [P_ARMS] = (uint32_t)w | (uint32_t)!g->ammo[0] << 4 | (uint32_t)!g->ammo[1] << 5 | (uint32_t)!g->ammo[2] << 6,
        [P_TABLE] = (uint32_t)g->ammo[0] | (uint32_t)g->ammo[1] << 8 | (uint32_t)g->ammo[2] << 16 | (uint32_t)w << 24,
    };
    char t[12];
    for (int p = 0; p < P_ALL; p++) {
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
                fill(b.x0 + i * 28, b.y0 + 1, 25, 11, i < (hp + 9) / 10 ? c : C_OFF), fill(b.x0 + i * 28, b.y0 + 1, 25, 3, i < (hp + 9) / 10 ? C_WHITE : C_OFF);
            break;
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
