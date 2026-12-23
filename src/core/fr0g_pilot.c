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

// ---- live AR: he plays along. Teeth gritted while the gun goes, a wide grin for a kill, beaming when he picks ammo up
static const uint8_t *extra;
static int n_extra, kick_x, kick_y;
enum { GF_FLINCH0, GF_FLINCH, GF_GLARE, GF_SQUINT, GF_GRIN0, GF_GRIN1, GF_GRIN, GF_JOY0, GF_JOY, GF_JOY2, GF_WINK, GF_N };
void pilot_faces(const uint8_t *art, int n) {
    if (n >= GF_N)
        extra = art, n_extra = n;
}
void pilot_kick(int *dx, int *dy) { *dx = kick_x, *dy = kick_y; }
static int game_face(uint32_t now) {   // a frame number, or -1: nothing going on
    static const uint8_t PLAIN[GF_N] = {34, 35, 51, 34, 109, 118, 119, 110, 110, 145, 111};   // without the card's faces: the nearest of his own
    const fr0g_mood_t m = fr0g_ar_mood();
    const uint32_t shot = m.shot, kill = m.kill, got = m.got;
    const bool gat = m.gat;
    int g = -1;
    kick_x = kick_y = 0;
    if (m.hurt < 1100 && m.hurt <= kill) {   // a fireball in the face: rocked, seeing stars, shaking it off
        kick_x = m.hurt < 420 ? (int)(420 - m.hurt) / 45 * ((m.hurt / 45) & 1 ? 1 : -1) : 0;
        return m.hurt < 200 ? 35 : m.hurt < 800 ? 36 + (int)(m.hurt / 110) % 3 : 41;
    }
    if (kill < 1500 && kill <= got) {
        g = kill < 60 ? GF_GRIN0 : kill < 130 ? GF_GRIN1 : kill < 700 ? ((kill / 140) & 1 ? GF_GRIN1 : GF_GRIN) : kill < 1380 ? GF_GRIN : GF_GRIN0;
        if (kill < 700)
            kick_y = (kill / 140) & 1 ? 0 : -4;   // he chuckles
    } else if (got < 1500) {
        g = got < 70 ? GF_JOY0 : got < 820 ? ((got / 150) & 1 ? GF_JOY2 : GF_JOY) : got < 1300 ? GF_WINK : GF_JOY0;
        if (got < 820)
            kick_y = (got / 150) & 1 ? -6 : 0;    // and hops for joy
    } else if (gat && shot < 240) {               // the minigun rattles him
        static const uint8_t RATTLE[4] = {GF_FLINCH, GF_SQUINT, GF_FLINCH, GF_GLARE};
        g = RATTLE[now / 70 % 4], kick_x = (now / 35) & 1 ? 3 : -3, kick_y = (now / 70) & 1 ? 2 : 0;
    } else if (shot < (gat ? 420u : 680u)) {      // a shell: it knocks him back, then he glares down the barrel
        g = gat ? GF_GLARE : shot < 40 ? GF_FLINCH0 : shot < 230 ? GF_FLINCH : shot < 560 ? GF_GLARE : GF_FLINCH0;
        if (!gat && shot < 230)
            kick_x = -(int)(230 - shot) / 28, kick_y = (int)(230 - shot) / 40;
    }
    return g < 0 ? -1 : extra ? FRAMES + g : PLAIN[g];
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

typedef struct {
    lv_obj_t *cv;
    lv_color_t *buf, bg;
    int w, h, drawn, spr;
    bool headless;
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
    kick_x = kick_y = 0;
    if (!in->crash && !in->link_lost && !in->hot && in->bat_lvl < 2) {   // a warning always comes before the game
        const int g = game_face(now);
        spr = g >= 0 ? g : spr;
    }
    u->spr = spr;
    if (u->headless || spr == u->drawn)
        return;
    u->drawn = spr;
    // nearest-neighbour into the canvas, his feet on the bottom edge
    const uint8_t *src = pilot_art(spr);
    for (int y = 0; y < u->h; y++) {
        const uint8_t *row = src + (y * 150 / u->h) * 144;
        lv_color_t *d = &u->buf[y * u->w];
        for (int x = 0; x < u->w; x++) {
            const uint8_t v = row[x * 144 / u->w];
            d[x] = v ? PAL[v] : u->bg;
        }
    }
    lv_obj_invalidate(u->cv);
}

int pilot_frame(int f, bool *wind) {
    *wind = P[f].wind == 1;
    return P[f].spr;
}
const uint8_t *pilot_art(int sprite) {
    if (extra && sprite >= FRAMES && sprite < FRAMES + n_extra)
        return extra + (sprite - FRAMES) * 144 * 150;
    return portraits[sprite >= 0 && sprite < FRAMES ? sprite : 0];
}
const uint32_t *pilot_rgb(void) { return portrait_rgb; }
void pilot_headless(int f, bool on) { P[f].headless = on; }
