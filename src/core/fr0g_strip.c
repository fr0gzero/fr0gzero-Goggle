/* Drawn in C like the race clock: plates and letters, and only the cells that changed */
#include "fr0g_strip.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"
#include "fr0g_menu.h"

#include "fr0g_brush.inc"

enum { CELLS = 5 };
#define GONE_MS 2500u   // nothing new from the quad for this long: what is on screen is old
typedef struct { char head[12], val[16]; uint32_t c; } cell;
typedef struct {
    lv_obj_t base;
    float s;
    int x[CELLS], w[CELLS], y, h;
    bool lost;
    cell now[CELLS];
    const lv_font_t *big, *small;
} strip_t;
static const lv_obj_class_t strip_class = {.base_class = &lv_obj_class, .instance_size = sizeof(strip_t)};
#define S(v) ((int)lrintf((v) * o->s))
static void draw_cb(lv_event_t *e) {
    const strip_t *o = (const strip_t *)lv_event_get_target(e);
    lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e);
    if (!dc || !dc->buf || !dc->clip_area || !dc->buf_area)
        return;
    const lv_area_t *a = dc->buf_area, *c = dc->clip_area;
    lv_area_t me;
    lv_obj_get_coords(&o->base, &me);
    brush b = {(lv_color_t *)dc->buf, LV_MAX(LV_MAX(a->x1, c->x1), me.x1), LV_MAX(LV_MAX(a->y1, c->y1), me.y1), LV_MIN(LV_MIN(a->x2, c->x2), me.x2), LV_MIN(LV_MIN(a->y2, c->y2), me.y2), a->x2 - a->x1 + 1};
    if (b.x0 > b.x1 || b.y0 > b.y1)
        return;
    b.p += (ptrdiff_t)(b.y0 - a->y1) * b.w + (b.x0 - a->x1);
    const int all = o->x[CELLS - 1] + o->w[CELLS - 1] - o->x[0];
    plate(&b, o->x[0] - S(2), o->y - S(2), all + S(4), o->h + S(4), 0x000000);
    for (int i = 0; i < CELLS; i++) {
        const cell *k = &o->now[i];
        const int x = o->x[i], base = o->y + o->h / 2;
        plate(&b, x, o->y, o->w[i] - S(2), o->h, PLATE);
        plate(&b, x, o->y, S(3), o->h, o->lost && i ? C_RED : k->c);
        letters(&b, o->small, x + S(12), base + tall(o->small) / 2, k->head, FAINT, PLATE);
        letters(&b, o->big, x + o->w[i] - S(12) - long_(o->big, k->val), base + tall(o->big) / 2, k->val, o->lost && i ? C_RED : INK, PLATE);
    }
}
lv_obj_t *strip_create(lv_obj_t *parent, int w, int h, float s) {
    LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tbi_30); LV_FONT_DECLARE(fr0g_tb_11); LV_FONT_DECLARE(fr0g_tb_16);
    lv_obj_t *q = lv_obj_class_create_obj(&strip_class, parent);
    if (!q)
        return NULL;
    lv_obj_class_init_obj(q);
    strip_t *o = (strip_t *)q;
    const bool f = s >= 1.25f;
    o->s = s, o->big = f ? &fr0g_tbi_30 : &fr0g_tbi_20, o->small = f ? &fr0g_tb_16 : &fr0g_tb_11;
    static const int W[CELLS] = {150, 124, 104, 118, 104};
    int x = w / 2 - S(300);
    for (int i = 0; i < CELLS; x += S(W[i]), i++)
        o->x[i] = x, o->w[i] = S(W[i]);
    o->h = S(28), o->y = h - S(44);
    lv_obj_remove_style_all(q);
    lv_obj_clear_flag(q, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(q, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(q, w, h), lv_obj_set_pos(q, 0, 0);
    lv_obj_add_event_cb(q, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    return q;
}
void strip_draw(lv_obj_t *q, uint32_t ms, bool armed, bool hide) {
    strip_t *o = (strip_t *)q;
    if (!o)
        return;
    const bool on = armed && !hide && fr0g_menu_v(MN_STRIP);
    static uint32_t since;
    if (!armed)
        since = 0;
    else if (!since)
        since = ms | 1;
    if (lv_obj_has_flag(q, LV_OBJ_FLAG_HIDDEN) == on)
        on ? lv_obj_clear_flag(q, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    if (!on)
        return;
    cell k[CELLS];
    memset(k, 0, sizeof k);
    const uint32_t age = fr0g_batt_age_ms(), t = ms - since;
    const bool lost = age > GONE_MS;
    strcpy(k[0].head, "T+"), snprintf(k[0].val, sizeof k[0].val, "%02u:%02u.%u", (unsigned)(t / 60000), (unsigned)(t / 1000 % 60), (unsigned)(t / 100 % 10)), k[0].c = C_CYA;
    strcpy(k[1].head, "ALT"), strcpy(k[2].head, "LOAD"), strcpy(k[3].head, "CELL"), strcpy(k[4].head, "LINK");
    if (lost) {   // old numbers are worse than none
        for (int i = 1; i < CELLS; i++)
            strcpy(k[i].val, "--");
        strcpy(k[1].head, "SIGNAL"), snprintf(k[1].val, sizeof k[1].val, "LOST");
        strcpy(k[2].head, "FOR");
        age == UINT32_MAX ? (void)0 : (void)snprintf(k[2].val, sizeof k[2].val, "%u S", (unsigned)(age / 1000));
    } else {
        D.alt_dm > -99999 ? snprintf(k[1].val, sizeof k[1].val, "%.1f M", D.alt_dm / 10.0) : snprintf(k[1].val, sizeof k[1].val, "--");
        D.g10 > 0 ? snprintf(k[2].val, sizeof k[2].val, "%d.%d G", D.g10 / 10, D.g10 % 10) : snprintf(k[2].val, sizeof k[2].val, "--");
        snprintf(k[3].val, sizeof k[3].val, "%d.%02d V", D.cv / 100, D.cv % 100);
        snprintf(k[4].val, sizeof k[4].val, "%d", D.lq);
        const int b = fr0g_batt_level();
        k[1].c = k[2].c = C_CYA, k[3].c = b >= 3 ? C_RED : b == 2 ? C_YEL : C_GRN, k[4].c = D.lq < 50 ? C_RED : D.lq < 80 ? C_YEL : C_GRN;
    }
    for (int i = 0; i < CELLS; i++)
        if (memcmp(&k[i], &o->now[i], sizeof k[i]) || lost != o->lost) {
            const int lean = o->h / 2 / LEAN + S(3);
            const lv_area_t a = {o->x[i] - lean, o->y - S(2), o->x[i] + o->w[i] + lean, o->y + o->h + S(2)};
            lv_obj_invalidate_area(q, &a);
        }
    memcpy(o->now, k, sizeof k), o->lost = lost;
}
