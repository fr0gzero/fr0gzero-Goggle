// Plates and letters painted straight into the picture LVGL is putting together. For fr0g_race_ui.c and fr0g_strip.c
enum { INK = 0xF2F4F7, FAINT = 0x7C8391, C_RED = 0xFF2A3A, C_GRN = 0x2FE28A, C_YEL = 0xFFD23F, C_PUR = 0xB05CFF, C_CYA = 0x35C6FF, PLATE = 0x131519, DEEP = 0x0C0D10 };
typedef struct { lv_color_t *p; int x0, y0, x1, y1, w; } brush;   // where we may paint, on the screen's own numbers
static lv_color_t rgb(uint32_t c) {
    lv_color_t k = lv_color_make((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c);
    k.ch.alpha = 255;
    return k;
}
#define LEAN 5   // everything leans like the letters: one to the side for five up
static void plate(const brush *b, int x, int y, int w, int h, uint32_t c) {   // x: its left edge in the middle of its height
    const lv_color_t k = rgb(c);
    for (int r = y > b->y0 ? y : b->y0; r < y + h && r <= b->y1; r++) {
        const int s = (h / 2 - (r - y)) / LEAN, a = x + s > b->x0 ? x + s : b->x0, e = x + s + w - 1 < b->x1 ? x + s + w - 1 : b->x1;
        lv_color_t *p = b->p + (ptrdiff_t)(r - b->y0) * b->w - b->x0;
        for (int i = a; i <= e; i++)
            p[i] = k;
    }
}
typedef struct { uint32_t fg, bg; lv_color_t mix[16]; } ink;
static const ink *mixed(uint32_t fg, uint32_t bg) {
    static ink I[16];
    static int next;
    for (int i = 0; i < 16; i++)
        if (I[i].fg == fg && I[i].bg == bg && I[i].mix[15].ch.alpha)
            return &I[i];
    ink *k = &I[next++ & 15];
    k->fg = fg, k->bg = bg;
    for (int a = 0; a < 16; a++) {
        uint32_t o = 0;
        for (int s = 0; s < 24; s += 8)
            o |= (((fg >> s & 255) * (uint32_t)a + (bg >> s & 255) * (uint32_t)(15 - a) + 7) / 15) << s;
        k->mix[a] = rgb(o);
    }
    return k;
}
static int wide(const lv_font_t *f, char c) {   // figures all as wide as a nought: the clock doesn't dance about
    lv_font_glyph_dsc_t g;
    if (c >= '1' && c <= '9')
        c = '0';
    return lv_font_get_glyph_dsc(f, &g, (uint32_t)c, 0) ? g.adv_w : 0;
}
static int long_(const lv_font_t *f, const char *t) {
    int w = 0;
    while (*t)
        w += wide(f, *t++);
    return w;
}
static int tall(const lv_font_t *f) {   // of a capital
    lv_font_glyph_dsc_t g;
    return lv_font_get_glyph_dsc(f, &g, 'H', 0) ? g.box_h : 0;
}
static void letters(const brush *b, const lv_font_t *f, int x, int y, const char *t, uint32_t fg, uint32_t bg) {   // y: the foot of the letters
    const ink *k = mixed(fg, bg);
    for (; *t; t++) {
        lv_font_glyph_dsc_t g;
        const int adv = wide(f, *t);
        if (!lv_font_get_glyph_dsc(f, &g, (uint32_t)*t, 0)) {
            x += adv;
            continue;
        }
        const int gx = x + (adv - g.adv_w) / 2 + g.ofs_x, gy = y - g.box_h - g.ofs_y;
        const uint8_t *m = g.box_w ? lv_font_get_glyph_bitmap(f, (uint32_t)*t) : NULL;
        x += adv;
        if (!m || gx > b->x1 || gx + g.box_w <= b->x0 || gy > b->y1 || gy + g.box_h <= b->y0 || g.bpp != 4)
            continue;
        for (int r = 0; r < g.box_h; r++) {
            const int sy = gy + r;
            if (sy < b->y0 || sy > b->y1)
                continue;
            lv_color_t *p = b->p + (ptrdiff_t)(sy - b->y0) * b->w - b->x0;
            uint32_t at = (uint32_t)(r * g.box_w);
            for (int i = 0; i < g.box_w; i++, at++) {
                const int a = at & 1 ? m[at >> 1] & 15 : m[at >> 1] >> 4;
                if (a && gx + i >= b->x0 && gx + i <= b->x1)
                    p[gx + i] = k->mix[a];
            }
        }
    }
}

