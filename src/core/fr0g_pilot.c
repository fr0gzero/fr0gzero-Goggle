/*
 * fr0gOS 6.7: the FR0GZERO pilot in the Apex bars, on every quad (Tom's FlatStrap frog: 165 frames, 144 x 150).
 *
 * He reacts to the real flight: wakes up at boot and rests while parked, launches on arm, and while you're on the
 * throttle or pulling G he's blown back (the wind-swept GRIN frames looping), settling back to his flying face
 * when you ease off - once the hold has played round, so he never snaps out of it. Crash, link, heat and battery
 * take the portrait over; a PB gets the podium, a trick a win.
 */
#include "fr0g_pilot.h"
#include "fr0g_ar_show.h"

#include <math.h>
#include <string.h>

typedef struct {
    uint16_t end;
    uint8_t id;
} pilot_key_t;
typedef struct {
    const pilot_key_t *k;
    uint8_t n;
} pilot_clip_t;
#include "pilot_clips.inc"
#include "zero_sprites.inc"   // portraits[165][144 * 150] and portrait_rgb (index 0 = clear)

#define FRAMES (int)(sizeof(portraits) / sizeof(portraits[0]))

// ---- live AR: his face in the light of the muzzle flash (Tom's sheet, misc/fr0g/pilot/muzzle_sheet.png): three faces, each lit three ways, with
// their own colours. On the card: the app has no room for them. Everything else he does in the game is his own frames
static const uint8_t *lit_art;
static lv_color_t lit_pal[3][256];
static int kick_x;
void pilot_faces(const uint8_t *art, const uint32_t *pal) {   // 3 faces x 3 lights of 144 x 150; 256 colours for each light
    for (int l = 0; l < 3; l++)
        for (int i = 0; i < 256; i++)
            lit_pal[l][i] = lv_color_make((pal[l * 256 + i] >> 16) & 255, (pal[l * 256 + i] >> 8) & 255, pal[l * 256 + i] & 255);
    __sync_synchronize();
    lit_art = art;
}
int pilot_kick(void) { return kick_x; }
// 8.3: his own frames in the light of a police car: the same pictures, red for half a round and blue for the other half
#define POL_SPR 1000   // frame + 1000 = red, + 2000 = blue
static lv_color_t pol_pal[2][256];
static void pol_colours(void) {
    for (int i = 0; i < 256; i++) {
        const int r = (portrait_rgb[i] >> 16) & 255, g = (portrait_rgb[i] >> 8) & 255, b = portrait_rgb[i] & 255, l = (r * 3 + g * 5 + b * 2) / 10;
        const int R[3] = {l * 115 / 100 + r * 25 / 100, g * 30 / 100 + l * 8 / 100, b * 35 / 100 + l * 10 / 100}, B[3] = {r * 25 / 100 + l * 10 / 100, g * 45 / 100 + l * 12 / 100, l * 125 / 100 + b * 25 / 100 + 6};
#define TOP(v) (uint8_t)((v) > 255 ? 255 : (v))
        pol_pal[0][i] = lv_color_make(TOP(R[0]), TOP(R[1]), TOP(R[2])), pol_pal[1][i] = lv_color_make(TOP(B[0]), TOP(B[1]), TOP(B[2]));
    }
}

static uint32_t clen(int c) { return PILOT_CLIP[c].k[PILOT_CLIP[c].n - 1].end; }
static int sprite_at(int c, uint32_t age, bool loop) {
    const pilot_clip_t *p = &PILOT_CLIP[c];
    if (loop)
        age %= clen(c);
    for (int i = 0; i < p->n; i++)
        if (age < p->k[i].end)
            return p->k[i].id;
    return p->k[p->n - 1].id;
}

static int game_face(void) {   // a frame number, or -1: nothing going on
    static const uint8_t DARK[3] = {0, 86, 92};        // the same three faces without the light: shotgun = scowl, minigun = grin, rocket = smirk
    static const uint16_t HOLD[3] = {680, 300, 900};   // how long he keeps it up after the shot
    const fr0g_mood_t m = fr0g_ar_mood();
    kick_x = 0;
    if (m.hurt < 1100 && m.hurt <= m.kill) {   // a fireball in the face: rocked, seeing stars, shaking it off
        kick_x = m.hurt < 420 ? (int)(420 - m.hurt) / 45 * ((m.hurt / 45) & 1 ? 1 : -1) : 0;
        return m.hurt < 200 ? 35 : m.hurt < 800 ? 36 + (int)(m.hurt / 110) % 3 : 41;
    }
    const int w = m.weapon < 3 ? m.weapon : 0;
    if (m.light && lit_art)
        return FRAMES + w * 3 + (m.light > 3 ? 3 : m.light) - 1;
    if (m.kill < 1500 && m.kill <= m.got)
        return sprite_at(PC_WIN, m.kill, false);
    if (m.got < 1500)
        return sprite_at(PC_SMILE, m.got, false);
    return m.shot < HOLD[w] ? DARK[w] : -1;
}

typedef struct {
    lv_obj_t *cv;
    lv_color_t *buf, bg;
    int w, h, drawn, spr, own;   // own: what he'd be doing without the game
    bool headless, plays;
    // the show
    int a, b;                // clip a once, then b on repeat
    uint32_t t, arm_t, disarm_t, show_t, crash_t, pop_t;
    int pop_seen, pop_kind;
    bool was_armed;
    int wind;                // 0 still, 1 blown back, 2 letting go
    uint32_t calm_t, out_at;
    uint32_t idle_next, rest_t;   // 6.7d: when the next little idle moment plays; since when he's been parked
    int last_fill;
} pilot_t;
static pilot_t P[2];
static lv_color_t PAL[256];
static bool pal_ok;

lv_obj_t *pilot_create(int f, lv_obj_t *parent, int x, int y, int w, int h, lv_color_t bg) {
    pilot_t *u = &P[f];
    memset(u, 0, sizeof(*u));
    if (!pal_ok) {
        for (int i = 0; i < 256; i++)
            PAL[i] = lv_color_make((portrait_rgb[i] >> 16) & 255, (portrait_rgb[i] >> 8) & 255, portrait_rgb[i] & 255);
        pol_colours();
        pal_ok = true;
    }
    u->w = w, u->h = h, u->bg = bg, u->drawn = -1, u->a = -1, u->b = PC_REST;
    u->buf = lv_mem_alloc(sizeof(lv_color_t) * w * h);
    if (!u->buf)
        return NULL;
    for (int i = 0; i < w * h; i++)
        u->buf[i] = bg;
    u->cv = lv_canvas_create(parent);
    lv_canvas_set_buffer(u->cv, u->buf, w, h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(u->cv, x, y);
    return u->cv;
}

static void want(pilot_t *u, uint32_t now, int a, int b) {
    if (a != u->a || b != u->b)
        u->a = a, u->b = b, u->t = now;
}
// 6.7d: the calm moments use all his idle frames - the base loop (flying face, or resting when parked) with a
// different little moment dropped in every 4-9 s: a blink, a scan round, a smile, a nod, a wink...
static uint32_t rnd(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}
static void idle(pilot_t *u, uint32_t now, int base, const int *fill, int nf) {
    static uint32_t seed = 0x5EED;
    if (u->b != base || (u->a >= 0 && u->a != PC_LAUNCH && u->a != PC_GRIN_OUT && u->a != PC_PARK && u->a != PC_WAKE && !(u->a == fill[0] || u->a == fill[1] || u->a == fill[2] || u->a == fill[3] || u->a == fill[4] || u->a == fill[5]))) {
        if (u->b != base)
            want(u, now, -1, base);
        u->idle_next = now + 3000 + rnd(&seed) % 3000;
        return;
    }
    const uint32_t age = now - u->t;
    if (now < u->idle_next || (u->a >= 0 && age < clen(u->a)))
        return;
    int c = fill[rnd(&seed) % nf];
    if (c == u->last_fill)
        c = fill[(rnd(&seed) + 1) % nf];
    u->last_fill = c;
    u->a = c, u->b = base, u->t = now;
    u->idle_next = now + clen(c) + 4000 + rnd(&seed) % 5000;
}

static void paint(pilot_t *u) {
    kick_x = 0;
    const int g = u->plays ? game_face() : -1, pol = u->plays ? fr0g_ar_police() : 0, spr = pol ? u->own + pol * POL_SPR : g >= 0 ? g : u->own;
    u->spr = spr;
    if (u->headless || spr == u->drawn)
        return;
    u->drawn = spr;
    // nearest-neighbour into the canvas, his feet on the bottom edge
    const uint8_t *src = pilot_art(spr);
    const lv_color_t *pal = pilot_pal(spr) ? pilot_pal(spr) : PAL;
    for (int y = 0; y < u->h; y++) {
        const uint8_t *row = src + (y * 150 / u->h) * 144;
        lv_color_t *d = &u->buf[y * u->w];
        for (int x = 0; x < u->w; x++) {
            const uint8_t v = row[x * 144 / u->w];
            d[x] = v ? pal[v] : u->bg;
        }
    }
    lv_obj_invalidate(u->cv);
}

void pilot_tick(int f, uint32_t now, const pilot_in_t *in) {
    pilot_t *u = &P[f];
    if (!u->cv)
        return;
    if (!u->show_t)
        u->show_t = now | 1;
    if (in->armed && !u->was_armed)
        u->arm_t = now | 1;
    if (!in->armed && u->was_armed)
        u->disarm_t = now | 1;
    u->was_armed = in->armed;
    if (in->pop_seq != u->pop_seen) {
        if (u->pop_seen && (in->pop_kind == F3_POP_PB || in->pop_kind == F3_POP_TRICK))
            u->pop_t = now | 1, u->pop_kind = in->pop_kind;
        u->pop_seen = in->pop_seq;
    }
    if (in->crash && !u->crash_t)
        u->crash_t = now | 1;
    if (!in->crash)
        u->crash_t = 0;
    // the wind: on the throttle (over 45 %) or pulling over 1.8 G he's blown back; it holds until you've been under
    // 35 % and 1.5 G for a moment, then waits for the hold loop to come round before he lets go
    const bool push = in->thr >= 70 || in->g10 >= 20, calm = in->thr < 55 && in->g10 < 16;   // 6.7d: only a real push
    if (!in->armed || in->crash)
        u->wind = 0;
    else if (u->wind != 1 && push)
        u->wind = 1, u->calm_t = 0, u->out_at = 0;
    else if (u->wind == 1) {
        if (!calm)
            u->calm_t = 0, u->out_at = 0;
        else if (!u->calm_t)
            u->calm_t = now | 1;
        else if (!u->out_at && now - u->calm_t > 250) {
            if (u->a == PC_GRIN_IN && u->b == PC_GRIN_HOLD) {
                const uint32_t in_len = clen(PC_GRIN_IN), hold = clen(PC_GRIN_HOLD), age = now - u->t;
                u->out_at = now + (age < in_len ? in_len - age + hold : hold - (age - in_len) % hold);
            } else
                u->wind = 0;   // something else had the portrait: just drop it
        }
        if (u->out_at && now >= u->out_at)
            u->wind = 2;
    }
    // what he does, most important first
    if (in->crash)
        want(u, now, PC_IMPACT, PC_CRASH_LOOP);
    else if (in->link_lost)
        want(u, now, -1, PC_LINK_LOST);
    else if (in->hot)
        want(u, now, -1, PC_OVERHEAT);
    else if (in->bat_lvl >= 2)
        want(u, now, -1, PC_WARNING);
    else if (in->bat_lvl == 1 && !in->armed)
        want(u, now, -1, PC_CAUTION);
    else if (in->recovered && now - in->recovered < clen(PC_RECOVER))
        want(u, now, -1, PC_RECOVER);
    else if (in->armed) {
        if (u->arm_t && now - u->arm_t < clen(PC_LAUNCH))
            want(u, now, PC_LAUNCH, PC_FLIGHT);
        else if (u->pop_t && now - u->pop_t < (u->pop_kind == F3_POP_PB ? clen(PC_PODIUM) : clen(PC_WIN)))
            want(u, now, -1, u->pop_kind == F3_POP_PB ? PC_PODIUM : PC_WIN);
        else if (u->wind == 1)
            want(u, now, PC_GRIN_IN, PC_GRIN_HOLD);
        else if (u->wind == 2)
            want(u, now, PC_GRIN_OUT, PC_FLIGHT), u->wind = 0;
        else {
            static const int FLY[6] = {PC_SCAN, PC_BLINK, PC_SMILE, PC_WINK, PC_NOD, PC_BLINK};
            idle(u, now, PC_FLIGHT, FLY, 6);
        }
        u->rest_t = 0;
    } else if (now - u->show_t < clen(PC_WAKE))
        want(u, now, PC_WAKE, PC_REST);
    else if (u->disarm_t && now - u->disarm_t < clen(PC_PARK) + 600)
        want(u, now, PC_PARK, PC_REST);
    else {
        if (!u->rest_t)
            u->rest_t = now | 1;
        if (now - u->rest_t > 25000)   // 6.7e: parked 25 s, he nods off (whoops can't sit powered long) - wakes when you arm
            want(u, now, u->b == PC_SLEEP ? u->a : -1, PC_SLEEP);
        else {
            static const int PARKED[6] = {PC_BLINK, PC_NOD, PC_SMILE, PC_SCAN, PC_WINK, PC_LOAD};
            idle(u, now, PC_REST, PARKED, 6);
        }
    }
    const uint32_t age = now - u->t;
    int spr = u->a >= 0 && age < clen(u->a) ? sprite_at(u->a, age, false) : sprite_at(u->b, u->a >= 0 ? age - clen(u->a) : age, true);
    if (spr < 0 || spr >= FRAMES)
        spr = 0;
    u->own = spr, u->plays = !in->crash && !in->link_lost && !in->hot && in->bat_lvl < 2;   // a warning always comes before the game
    paint(u);
}
// between two whole pictures of the HUD: only the light on his face. True = he looks different now
bool pilot_relight(int f) {
    pilot_t *u = &P[f];
    const int was = u->spr;
    if (u->cv)
        paint(u);
    return u->spr != was;
}

int pilot_frame(int f, bool *wind) {
    *wind = P[f].wind == 1;
    return P[f].spr;
}
const uint8_t *pilot_art(int sprite) {
    sprite %= POL_SPR;
    if (lit_art && sprite >= FRAMES && sprite < FRAMES + 9)
        return lit_art + (sprite - FRAMES) * 144 * 150;
    return portraits[sprite >= 0 && sprite < FRAMES ? sprite : 0];
}
const lv_color_t *pilot_pal(int sprite) { return sprite >= POL_SPR ? pol_pal[sprite / POL_SPR - 1] : lit_art && sprite >= FRAMES && sprite < FRAMES + 9 ? lit_pal[(sprite - FRAMES) % 3] : NULL; }
const uint32_t *pilot_rgb(void) { return portrait_rgb; }
void pilot_headless(int f, bool on) { P[f].headless = on; }
