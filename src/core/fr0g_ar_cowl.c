#include "fr0g_ar_cowl.h"
#include "fr0g_ar_bar_art.h"

#include <stdio.h>
#include <string.h>

uint32_t cowl_px[COWL_H][1280];
int16_t cowl_x[COWL_H][2][2];
static uint32_t base[COWL_H][1280];   // the empty bar
static bool made;

#define PIC_X0 160   // the picture: the bar goes right across it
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
            if (j >= 0 && j < COWL_H && i >= 0 && i < 1280 && base[j][i])   // never outside the bar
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
// where everything sits. The name of the gun in hand is in the middle
enum { P_AMMO, P_ARMS, P_NAME, P_ARMS2, P_HP, P_KEYS, P_ALL };   // guns 1 to 4 to the left of the name, 5 to 8 to the right
static const cowl_box AT[] = {[P_AMMO] = {166, 670, 274, 716}, [P_ARMS] = {280, 670, 508, 716}, [P_NAME] = {514, 670, 640, 716}, [P_ARMS2] = {772, 670, 1000, 716}, [P_HP] = {1008, 670, 1114, 693}, [P_KEYS] = {1008, 693, 1114, 716}};
#define SLOTS 8
static const uint8_t POOL[AG_WEAPONS] = {AG_SHELL, AG_BULLET, AG_RKT, AG_SHELL, AG_CELL, AG_CELL, AG_CELL, AG_CELL};   // what each gun eats
static uint32_t was[P_ALL];

void cowl_init(void) {
    if (made)
        return;
    made = true;
    for (int j = 0; j < COWL_H; j++) {
        cowl_x[j][0][0] = PIC_X0, cowl_x[j][0][1] = 640, cowl_x[j][1][0] = 640, cowl_x[j][1][1] = PIC_X1;
        for (int i = PIC_X0; i < PIC_X1; i++)   // a straight bar with a raised edge along the top
            base[j][i] = j < 1 ? 0xff05060bu : j < 3 ? C_EDGE : j < 4 ? C_LINE : ((i ^ j) & 7) == 0 ? 0xff12141fu : C_BODY2;
    }
    memcpy(cowl_px, base, sizeof base);
    static const int CUT[] = {276, 509, 768, 1002};
    for (int k = 0; k < 4; k++)
        fill(CUT[k], COWL_Y0 + 4, 2, COWL_H - 4, 0xff05060bu), fill(CUT[k] + 2, COWL_Y0 + 4, 1, COWL_H - 4, C_LINE);
    memcpy(base, cowl_px, sizeof base);
    memset(was, 0xff, sizeof was);
}

// lit: 2 as it is, 1 dim (no ammo)
static void picture(const uint32_t *px, int w, int h, int x, int y, int lit) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const uint32_t c = px[j * w + i];
            if (c)
                fill(x + i, y + j, 1, 1, lit == 2 ? c : lit ? 0xff000000u | ((c >> 1 & 0x7f7f7fu) + 0x040408u) : 0xff3d425du);
        }
}

int cowl_step(const ar_game *g, uint32_t ms, cowl_box out[COWL_PARTS]) {
    int n = 0;
    const int hp = g->hp < 0 ? 0 : g->hp, w = g->weapon, am = g->ammo[POOL[w]];
    const bool hit = g->hurt_at && ms - g->hurt_at < 500 && ms % 160 < 80, dry = !am && ms % 400 < 200;
    const bool low = POOL[w] == AG_BULLET || POOL[w] == AG_CELL ? am <= 40 : am <= 3;
    const uint32_t c = hp > 60 ? C_GREEN : hp > 30 ? C_AMBER : C_RED;
    const uint32_t arms = (uint32_t)w | (uint32_t)g->ammo[0] << 3 | (uint32_t)g->ammo[1] << 8 | (uint32_t)g->ammo[2] << 16 | (uint32_t)g->ammo[3] << 20;   // every gun shows what it has left
    const uint32_t now[P_ALL] = {
        [P_AMMO] = (uint32_t)am | (uint32_t)w << 8 | (uint32_t)dry << 12, [P_HP] = (uint32_t)hp | (uint32_t)hit << 8,
        [P_ARMS] = arms, [P_NAME] = (uint32_t)w | (uint32_t)!ag_can(g, g->weapon) << 4, [P_ARMS2] = arms, [P_KEYS] = g->keys,
    };
    char t[12];
    for (int p = 0; p < P_ALL; p++) {
        if (now[p] == was[p])
            continue;
        was[p] = now[p];
        const cowl_box b = AT[p];
        clear(b);
        switch (p) {
        case P_AMMO: {
            snprintf(t, sizeof t, "%d", am);
            words(b.x0 + 56 - ((int)strlen(t) * 30 - 5) / 2, b.y0 + 6, 5, t, low ? 0xffff9a90u : C_WHITE, dry ? C_WHITE : low ? C_RED : C_AMBER);
            break;
        }
        case P_NAME: {   // the gun in hand, in the middle
            const cowl_box r = {640, b.y0, 766, b.y1};   // a box never crosses the middle of the screen
            const bool none = !ag_can(g, g->weapon);
            const int k = (int)strlen(AG_NAME[w]) > 9 ? 3 : 4, wide = (int)strlen(AG_NAME[w]) * 6 * k - k;
            clear(r);
            words(640 - wide / 2, b.y0 + (46 - 7 * k) / 2, k, AG_NAME[w], none ? 0xffff9a90u : C_WHITE, none ? C_RED : C_AMBER);
            out[n++] = r;
            break;
        }
        case P_HP: {
            static const uint8_t HEART[7] = {0x36, 0x7f, 0x7f, 0x7f, 0x3e, 0x1c, 0x08};
            for (int j = 0; j < 7; j++)
                for (int i = 0; i < 7; i++)
                    if (HEART[j] >> (6 - i) & 1)
                        fill(b.x0 + 8 + i * 3, b.y0 + 1 + j * 3, 3, 3, hit ? C_WHITE : j < 2 && i > 0 && i < 3 ? 0xffffb0a8u : j > 4 ? 0xffa3181fu : 0xffe8323cu);
            snprintf(t, sizeof t, "%d", hp);
            words(b.x0 + 38, b.y0 + 1, 3, t, hit ? 0xffff9a90u : C_WHITE, hit ? C_RED : c);
            break;
        }
        case P_ARMS:
        case P_ARMS2:
            for (int i = 0; i < SLOTS / 2; i++) {
                const int k = i + (p == P_ARMS2 ? SLOTS / 2 : 0), x = b.x0 + 1 + i * 57, y = b.y0 + 1, W = 55, Hh = 44, have = AG_ORDER[k];
                const bool on = have == w, none = !ag_can(g, (ag_weapon)have);
                const uint32_t nc = on ? C_WHITE : none ? 0xff4a4f70u : C_LABEL;
                well(x, y, W, Hh);
                if (on)
                    fill(x, y, W, Hh, C_AMBER), fill(x + 3, y + 3, W - 6, Hh - 6, 0xff3a2f14u);
                picture(BAR_GUN[k].px, BAR_GUN[k].w, BAR_GUN[k].h, x + (W - BAR_GUN[k].w) / 2 + 2, y + 3 + (22 - BAR_GUN[k].h) / 2, none ? 1 : 2);
                {   // what is left for it, under it
                    char a[12];
                    snprintf(a, sizeof a, "%d", g->ammo[POOL[have]]);
                    const bool few = POOL[have] == AG_BULLET || POOL[have] == AG_CELL ? g->ammo[POOL[have]] <= 40 : g->ammo[POOL[have]] <= 3;
                    words(x + (W - ((int)strlen(a) * 12 - 2)) / 2, y + 26, 2, a, none ? 0xff4a4f70u : few ? 0xffff9a90u : C_WHITE, none ? 0xff4a4f70u : few ? C_RED : C_AMBER);
                }
                t[0] = (char)('1' + k), t[1] = 0;
                words(x + 6, y + 6, 1, t, nc, nc);
            }
            break;
        case P_KEYS:   // red, blue, green. For later: nothing hands them out yet, so they are only their shadows
            for (int k = 0; k < 3; k++) {
                static const uint32_t FULL[3] = {0x010000u, 0x000001u, 0x000100u}, GHOST[3] = {0xff4a1f2au, 0xff232c5eu, 0xff1f4430u};
                const int x = b.x0 + 12 + k * 30, y = b.y0 + 1;
                for (int j = 0; j < BAR_KEY_H; j++)
                    for (int i = 0; i < BAR_KEY_W; i++) {
                        const uint32_t v = BAR_KEY[j * BAR_KEY_W + i];
                        if (!v)
                            continue;
                        const uint32_t r = (v >> 16 & 255) > 235 ? 235 : v >> 16 & 255, dull = (v >> 8 & 255) > 60 ? (v >> 8 & 255) : 0;   // its red is what gets the key's own colour, the grey middle stays
                        fill(x + i, y + j, 1, 1, g->keys >> k & 1 ? 0xff000000u | (dull ? dull * 0x010101u : r * FULL[k] + 0x101010u) : GHOST[k]);
                    }
            }
            break;
        }
        out[n++] = b;
    }
    return n;
}
