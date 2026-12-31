// 13.0: the race screens on a PC, with the real drawing code, real LVGL and a made-up camera. Every picture is drawn the way the goggles do it (only what changed) and compared with drawing
// all of it again. ui.sh builds and runs it. Writes a few .ppm files to look at
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>
#include "core/fr0g_race_ui.c"
static int W, H, mode = MODE_RACE, opt = 1, bad, shots;
static bool armed, menu;
static lv_color_t *fb;
static uint64_t T = 5000000, px, most, pictures, sum;
static uint32_t wipe;
static lv_obj_t *ro;
uint64_t __wrap_ar_now_us(void) { return T; }
uint32_t time_ms(void) { return (uint32_t)(T / 1000); }
int fr0g_menu_mode(void) { return mode; }
int fr0g_menu_v(int i) { return i == MN_POPUP ? opt : 1; }
bool fr0g_menu_open(void) { return menu; }
uint32_t fr0g_menu_wipe(void) { return wipe; }
void beep_dur(int m) { (void)m; }
void fr0g_log_c(uint32_t ms, const char *n, const char *v, lv_color_t c) { (void)ms, (void)n, (void)v, (void)c; }
static char noted[400];
void fr0g_note(const char *p, const char *f, ...) {
    va_list a;
    va_start(a, f);
    (void)p, vsnprintf(noted, sizeof noted, f, a);
    va_end(a);
    printf("  log: %s", noted);
}
static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) {
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++)
            fb[y * W + x] = *c++;
    px += lv_area_get_size(a);
    lv_disp_flush_ready(d);
}
static void same(const char *n) {   // drawn in parts against drawn whole
    lv_color_t *was = malloc((size_t)W * H * sizeof *was);
    memcpy(was, fb, (size_t)W * H * sizeof *was);
    lv_obj_invalidate(lv_scr_act()), lv_refr_now(NULL);
    for (int i = 0; i < W * H; i++)
        if (was[i].full != fb[i].full) {
            printf("BAD %s: left behind at %d %d\n", n, i % W, i / W), bad++;
            break;
        }
    for (int y = 0; y < H; y++)   // and nothing in the side bars
        for (int x = 0; x < W; x++)
            if ((x < W / 8 || x >= W * 7 / 8) && fb[y * W + x].full != fb[0].full) {
                printf("BAD %s: in the side bar at %d %d\n", n, x, y), bad++;
                y = H;
                break;
            }
    free(was);
}
static void shot(const char *n) {
    same(n), shots++;
    char p[90];
    snprintf(p, sizeof p, "%s_%d.ppm", n, W);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        const unsigned char q[3] = {fb[i].ch.red, fb[i].ch.green, fb[i].ch.blue};
        fwrite(q, 1, 3, f);
    }
    fclose(f);
}
static void picture(void) {
    fr0g_race_step(T, armed, "MK4-1");
    px = 0;
    race_draw(ro, (uint32_t)(T / 1000), armed, false);
    lv_refr_now(NULL);
    sum += px, pictures++, most = px > most ? px : most;
    if (pictures % 97 == 0)
        same("any picture");
    T += 16667;
}
static void rest(float s) { for (int i = 0; i < (int)(s * 60); i++) picture(); }
static const ar_lens LENS = {233.95f, 245.05f, 241.4f, 156.9f, {.139f, -.107f, 0, 0}};
static void see(int id, float x, float y, float z, float yaw) {   // the camera, metres from the sheet, turned by yaw
    if (z < .12f || fabsf(x) > z * 1.2f)
        return;
    const float c = cosf(yaw), s = sinf(yaw), C[3] = {x, y, z};
    ar_se3 p = {{c, 0, s, 0, -1, 0, s, 0, -c}, {0}};
    for (int i = 0; i < 3; i++)
        p.t[i] = -(p.R[3 * i] * C[0] + p.R[3 * i + 1] * C[1] + p.R[3 * i + 2] * C[2]);
    fr0g_race_aim(id, &p, T - 15000, true, &LENS, 1);
    fr0g_race_look(id, C, T - 15000);
}
// the line about the code, after the first start: scrambled, typing, all there, leaving, gone
static int stage;
static void cta_shots(void) {
    static const struct { uint32_t at; const char *n; } P[] = {{250, "21_cta_scramble"}, {720, "22_cta_typing"}, {2000, "23_cta_there"}, {3720, "24_cta_leaving"}, {4100, "25_cta_gone"}};
    if (!started || stage >= 5 || (uint32_t)(T / 1000) - start_ms < P[stage].at)
        return;
    const int cta = ((race_t *)ro)->cta;
    if (stage == 2) {
        int16_t cb[RACE_COVERS][4];
        fr0g_race_covers(cb);
        bad += cta < CTA_IN || !(cb[4][2] > cb[4][0] && cb[4][3] <= 73);
    }
    if (stage == 4)
        bad += cta != -1;
    shot(P[stage++].n);
}
// flies at it and through it at v metres a second. at: when it is z metres off, a picture called s
static bool flown;
static void gate(int id, float v, const char *s, float at) {
    bool done = false;
    for (float z = 3.4f; z > -.9f * v; z -= v / 60) {
        see(id, .55f, -.25f + .1f * sinf(z * 3), z, .12f * sinf(z * 2));
        picture();
        cta_shots();
        const int fly = ((race_t *)ro)->fly;
        if (!flown && fly > 130 && fly < 200)
            shot("02_frames"), flown = true;
        if (s && !done && z < at)
            shot(s), done = true;
    }
}
int main(int c, char **v) {
    (void)c;
    W = atoi(v[1]), H = W * 9 / 16, fb = calloc((size_t)W * H, sizeof *fb);
    remove(RACE_FILE);
    lv_init();
    lv_color_t *buf = malloc((size_t)W * H * sizeof *buf);
    static lv_disp_draw_buf_t db;
    lv_disp_draw_buf_init(&db, buf, NULL, (uint32_t)(W * H));
    static lv_disp_drv_t d;
    lv_disp_drv_init(&d);
    d.draw_buf = &db, d.flush_cb = flush, d.hor_res = W, d.ver_res = H;
    lv_disp_drv_register(&d);
    lv_obj_t *s = lv_scr_act();
    lv_obj_set_style_bg_opa(s, 255, 0), lv_obj_set_style_bg_color(s, lv_color_hex(0x8a8f86), 0);
    ro = race_create(s, W, H, W / 1280.f);
    fr0g_race_name(82, "TOAD HOLE"), fr0g_race_name(83, "JEDDA"), fr0g_race_name(85, "his own name for it");   // as in the file on his card, and one of his own
    char q[14];
    bad += strcmp(name_of(82, q), "OPS") || strcmp(name_of(83, q), "JEDDA'S WATCH") || strcmp(name_of(85, q), "HIS OWN NAME ") || strcmp(name_of(84, q), "GATE 84");
    for (int i = 0; i < 200 && !loaded; i++)
        picture(), usleep(2000);
    rest(.5f), shot("00_nothing");
    see(80, 0, 0, 2, 0), rest(.1f);
    armed = true, rest(.5f);
    for (int i = 0; i < 60; i++)
        see(83, .3f, 0, 2.5f, 0), picture();
    bad += ((race_t *)ro)->out.on;   // before a race only the start gets a line
    bad += ((race_t *)ro)->cta != -1;   // not before the start
    gate(80, 2, "01_start", 1.5f);
    bad += !started;
    while (started && stage < 5)
        picture(), cta_shots();
    rest(.1f);
    rest(3), shot("03_running");
    gate(83, 2, "04_jedda", 1.6f), rest(.05f), shot("05_passed");
    rest(4), gate(82, 2.4f, "06_ops_far", 2.9f), rest(6), gate(86, 1.6f, "07_bottom_near", .7f), rest(2), shot("08_tower");
    gate(83, 2, NULL, 0), rest(3), gate(87, 2, NULL, 0), rest(2), gate(81, 2, "09_finish_near", 1.2f), rest(.6f), shot("10_finish"), rest(9), shot("11_after");
    // the same parts in another order: a new track, but every part of it has a time to beat
    gate(80, 2.2f, NULL, 0), rest(2), gate(83, 2.2f, NULL, 0), rest(5), gate(82, 2, "12_leg", 1), rest(.4f), shot("13_leg_passed"), gate(81, 2, NULL, 0), rest(.5f), shot("14_finish_2");
    armed = false, rest(.4f), shot("15_report_cta_typing"), rest(1.5f), bad += ((race_t *)ro)->cta != CTA_IN, shot("15_report");
    menu = true, rest(.1f), shot("16_menu"), menu = false, rest(13), bad += ((race_t *)ro)->cta != -1, shot("17_report_gone");
    // up to it, not through it: the log says why
    armed = true, rest(.5f), gate(80, 2, NULL, 0), rest(2);
    for (float z = 3; z > .9f; z -= .03f)
        see(86, .3f, -.2f, z, 0), picture();
    noted[0] = 0, rest(2.5f), bad += !strstr(noted, "not counted (sheet 86)");
    armed = false, rest(.3f), shot("18_cancelled"), rest(4);
    for (int k = 0; k < 14; k++) {   // twelve gates and back: more than there is room for
        if (!k) armed = true, rest(.3f), gate(80, 3, NULL, 0);
        gate(k & 1 ? 83 : 86, 3, NULL, 0);
    }
    shot("19_twelve"), gate(81, 3, NULL, 0), rest(1), armed = false, rest(.4f), shot("20_report_twelve");
    printf("%d x %d: %d screens, %llu pictures, %.1f%% of the screen drawn a picture, %.1f%% at most. %s, %d bad\n", W, H, shots, (unsigned long long)pictures, 100. * (double)sum / (double)pictures / W / H, 100. * (double)most / W / H, bad ? "FAILED" : "all good", bad);
    return bad;
}
