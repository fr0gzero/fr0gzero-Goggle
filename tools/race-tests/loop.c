// 13.0: does our own drawing get in the tracker's way? What is drawn over the picture is in the picture the tracker reads next. So: a made-up room with a sheet, the real tracker reads it, the real
// race screens draw by what it read, and that is painted into the picture two later, as on the goggles. Every flight once with and once without. loop.sh builds and runs it
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>
#include "core/fr0g_race_ui.c"
#include "ar/ar_live.h"
enum { W = 1280, H = 720, PW = 960 };
static uint64_t T = 5000000;
static lv_color_t *fb;
static lv_obj_t *ro;
uint64_t __wrap_ar_now_us(void) { return T; }
uint32_t time_ms(void) { return (uint32_t)(T / 1000); }
int fr0g_menu_mode(void) { return MODE_RACE; }
int fr0g_menu_v(int i) { return i == MN_POPUP; }
bool fr0g_menu_open(void) { return false; }
uint32_t fr0g_menu_wipe(void) { return 0; }
void beep_dur(int m) { (void)m; }
void fr0g_log_c(uint32_t ms, const char *n, const char *v, lv_color_t c) { (void)ms, (void)n, (void)v, (void)c; }
void fr0g_note(const char *p, const char *f, ...) { (void)p, (void)f; }
static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) {
    for (int y = a->y1; y <= a->y2; y++, c += lv_area_get_width(a))
        memcpy(fb + y * W + a->x1, c, sizeof *c * (size_t)lv_area_get_width(a));
    lv_disp_flush_ready(d);
}
static const ar_lens L = {206.898827f, 206.379665f, 239.5f, 179.5f, {.143718302f, -.0686195374f, .00809450565f, .00247017504f}};
static float ray[PW * H][3];
static uint8_t pic[PW * H], over[3][PW * H];   // over: what we had drawn, one, two and three pictures ago. 0 = nothing there
static ar_live live;
void passed(rc_race *r, int id, uint64_t t);
static unsigned seed;
static int rnd(int n) { return (int)((seed = seed * 1103515245u + 12345u) >> 16) % n; }
static void render(int id, const float C[3], float yaw) {
    const uint64_t bits = ar_tag_code(id);
    const float c = cosf(yaw), s = sinf(yaw);
    for (int i = 0; i < PW * H; i++) {
        const float *q = ray[i], dx = c * q[0] + s * q[2], dy = -q[1], dz = s * q[0] - c * q[2];
        int v = 60 + (i / PW) / 12;   // past the wall
        if (dz < -.02f && C[2] > 0) {
            const float t = -C[2] / dz, x = C[0] + dx * t, y = C[1] + dy * t;
            const int a = (int)floorf(x * 7 + 50), b = (int)floorf(y * 7 + 50);
            v = 120 + (a * 37 + b * 91 + a * b * 13) % 60;   // a wall with something on it to follow
            if (fabsf(x) < .105f && fabsf(y) < .1485f) {   // A4
                const int m = (int)floorf(4 + x * (8 / .19f)), n = (int)floorf(4 - y * (8 / .19f));
                v = 225;
                if (m >= 0 && m < 8 && n >= 0 && n < 8)
                    v = m > 0 && m < 7 && n > 0 && n < 7 && (bits >> (35 - (n - 1) * 6 - (m - 1)) & 1) ? 225 : 28;
            }
        }
        pic[i] = (uint8_t)LV_MAX(0, LV_MIN(255, v + rnd(9) - 4));
    }
}
typedef struct { int seen, reads, passed; float last, late, off; int offs; } result;
static result fly(int id, float v, float x, float y, float swing, bool draw) {
    static const int ids[8] = {80, 81, 82, 83, 84, 85, 86, 87}, walls[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    float X[8][4][3];
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 4; k++)
            X[i][k][0] = k == 0 || k == 3 ? -.095f : .095f, X[i][k][1] = k < 2 ? .095f : -.095f, X[i][k][2] = 0;
    ar_live_init(&live, &L, 8, ids, (const float(*)[4][3])X), ar_live_walls(&live, walls);
    memset(over, 0, sizeof over);
    seed = 7;
    T += 5000000;
    fr0g_race_step(T, false, "T"), T += 100000, fr0g_race_step(T, true, "T");
    if (id != RC_START) {   // a race is on, with a few times at the left
        pthread_mutex_lock(&mx);
        passed(&R, RC_START, T - 40000000);
        for (int i = 0; i < 5; i++)
            passed(&R, i & 1 ? 84 : 85, T - 30000000 + 5000000 * i);
        R.last_id = -1;
        pthread_mutex_unlock(&mx);
    }
    uint32_t seq = R.ev.seq;
    result r = {0};
    r.last = 99;
    const float from = 4.2f;
    const uint64_t t0 = T, line = t0 + (uint64_t)(from / v * 1e6f);
    for (float t = 0; t < from / v + 1.2f; t += 1 / 60.f) {
        const float z = from - v * t, C[3] = {x, y, z}, yaw = swing * sinf(t * 5);
        T = t0 + (uint64_t)(t * 1e6f);
        render(id, C, yaw);
        if (draw)
            for (int i = 0; i < PW * H; i++)
                if (over[1][i])
                    pic[i] = over[1][i];
        if (draw) {
            int16_t b[RACE_COVERS][4];
            fr0g_race_covers(b);
            live.pose.nmask = 0;
            for (int i = 0; i < RACE_COVERS; i++)
                if (b[i][2] > b[i][0]) {
                    int16_t *m = live.pose.mask[live.pose.nmask++];
                    m[0] = (int16_t)((b[i][0] - 160) / 2 - 4), m[1] = (int16_t)(b[i][1] / 2 - 4), m[2] = (int16_t)((b[i][2] - 160) / 2 + 4), m[3] = (int16_t)(b[i][3] / 2 + 4);
                }
        }
        ar_img im = {pic, PW, H, PW};
        const int swaps = live.swaps;
        ar_live_frame(&live, &im, NULL, T);
        ar_motion m;
        const uint64_t shot = T;
        T += 15000;
        const bool good = ar_live_motion(&live, &m) && live.at >= 0 && swaps == live.swaps;
        r.seen += z > .15f && z < 3;
        if (good) {
            const bool read = live.last > 0;
            fr0g_race_aim(ids[live.at], &m.p, m.t, read, &L, 1);
            if (read && ids[live.at] == id) {
                float c[3];
                for (int k = 0; k < 3; k++)
                    c[k] = -(m.p.R[k] * m.p.t[0] + m.p.R[3 + k] * m.p.t[1] + m.p.R[6 + k] * m.p.t[2]);
                fr0g_race_look(id, c, m.t), r.reads += z > .15f && z < 3, r.last = c[2];
            }
        }
        fr0g_race_step(T, true, "T");
        if (R.ev.seq != seq) {
            seq = R.ev.seq;
            if (R.ev.id == id || (id == RC_FINISH && R.ev.what == RE_LAP))
                r.passed += R.ev.what == RE_UNDO ? -1 : 1, r.late = ((float)(R.ev.what == RE_START ? R.now.lap_at : R.ev.what == RE_LAP ? line : R.now.part_at) - (float)line) / 1000;
        }
        race_draw(ro, (uint32_t)(T / 1000), true, false), lv_refr_now(NULL);
        const outline *k = &((race_t *)ro)->out;
        if (k->on && z > .3f) {   // how far is the line's middle from where the sheet will be when it is seen, 33 ms after this picture?
            const float t2 = t + 2 / 60.f, y2 = swing * sinf(t2 * 5), cc = cosf(y2), ss = sinf(y2), z2 = from - v * t2, D[3] = {-x, -y, -z2};
            ar_se3 p = {{cc, 0, ss, 0, -1, 0, ss, 0, -cc}, {0}};
            for (int a = 0; a < 3; a++)
                p.t[a] = p.R[3 * a] * D[0] + p.R[3 * a + 1] * D[1] + p.R[3 * a + 2] * D[2];
            float u, w, mx_ = 0, my = 0, tx = 0, ty = 0;
            for (int a = 0; a < 4; a++) {
                const float g = 1.62f, Q[3] = {(a == 0 || a == 3 ? -.095f : .095f) * g, (a < 2 ? .095f : -.095f) * g, 0};
                if (ar_project(&L, &p, Q, &u, &w))
                    tx += (2 * u + 160.5f) / 4, ty += (2 * w + .5f) / 4;
                mx_ += (float)k->x[a] / 4, my += (float)k->y[a] / 4;
            }
            r.off += hypotf(mx_ - tx, my - ty), r.offs++;
        }
        memcpy(over[2], over[1], sizeof over[0]), memcpy(over[1], over[0], sizeof over[0]);
        for (int j = 0; j < H; j++)
            for (int i = 0; i < PW; i++) {
                const lv_color_t c = fb[j * W + i + 160];
                over[0][j * PW + i] = c.ch.red == 255 && c.ch.blue == 255 && !c.ch.green ? 0 : (uint8_t)LV_MAX(1, (c.ch.red * 77 + c.ch.green * 150 + c.ch.blue * 29) >> 8);
            }
        T = shot;
    }
    T += 3000000;
    return r;
}
int main(void) {
    fb = calloc(W * H, sizeof *fb);
    lv_init();
    lv_color_t *buf = malloc(W * H * sizeof *buf);
    static lv_disp_draw_buf_t db;
    lv_disp_draw_buf_init(&db, buf, NULL, W * H);
    static lv_disp_drv_t d;
    lv_disp_drv_init(&d);
    d.draw_buf = &db, d.flush_cb = flush, d.hor_res = W, d.ver_res = H;
    lv_disp_drv_register(&d);
    lv_obj_set_style_bg_opa(lv_scr_act(), 255, 0), lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0xff00ff), 0);
    ro = race_create(lv_scr_act(), W, H, 1);
    for (int i = 0; i < PW * H; i++) {
        ar_ray(&L, ((float)(i % PW) - .5f) * .5f, ((float)(i / PW) - .5f) * .5f, ray[i]);
    }
    fr0g_race_step(T, false, "T");
    while (!loaded)
        usleep(1000);
    // where the sheet hangs, seen from the way through: to his right, and to his left and above, where the times are
    static const struct { int id; float x, y; const char *where; } G[] = {{80, .45f, -.1f, "start, left"}, {83, -.4f, 0, "gate, right"}, {83, .5f, -.35f, "gate, top left: under the times"}, {81, 0, .3f, "finish, low: under the clock"}};
    static const float V[] = {.8f, 1.6f, 3, 5}, SW[] = {0, .25f};
    int bad = 0, n = 0, reads[2] = {0}, passes[2] = {0};
    for (size_t g = 0; g < sizeof G / sizeof *G; g++)
        for (int v = 0; v < 4; v++)
            for (int s = 0; s < 2; s++) {
                result r[2];
                for (int k = 0; k < 2; k++)
                    r[k] = fly(G[g].id, V[v], G[g].x, G[g].y, SW[s], k), reads[k] += r[k].reads, passes[k] += r[k].passed == 1;
                const bool ok = r[1].passed == r[0].passed && r[1].reads >= r[0].reads * .95f - 2;
                bad += !ok, n++;
                printf("%s %-32s %.1f m/s, %s: read in %3d of %3d without our drawing, %3d with it | counted %d, %d | off by %.0f, %.0f ms | the line is %.0f px off\n", ok ? "ok " : "BAD", G[g].where, (double)V[v], s ? "swinging" : "straight",
                       r[0].reads, r[0].seen, r[1].reads, r[0].passed, r[1].passed, (double)r[0].late, (double)r[1].late, r[1].offs ? (double)(r[1].off / (float)r[1].offs) : -1.);
            }
    printf("%d flights: passes counted %d without, %d with. Pictures read %d without, %d with. %d bad\n", n, passes[0], passes[1], reads[0], reads[1], bad);
    return bad;
}
