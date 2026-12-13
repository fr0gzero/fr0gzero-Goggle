/*
 * fr0gOS 5.1 shared effects over the side bars (Apex and Fortu):
 *
 *  - Surge edges. The viewer is in the cockpit: when the quad speeds up along where the camera looks, they are
 *    pushed back and the cockpit closes in (the bar edges slide in over the picture, a soft shadow falls off them);
 *    when it brakes along the view, they are thrown forward (the edges pull back to the true picture edge and the
 *    rim catches the light). The surge is worked out from attitude, thrust (G), camera uptilt, gravity and a drag
 *    model: the rate of change of the velocity along the camera axis, not the accelerometer. Spring-settled, and
 *    still at a steady speed. Pixels are computed into small ARGB strips over each edge (a CPU "shader").
 *  - Horizon bridge. Where the real horizon meets the picture edge, a short fading line carries it into each bar
 *    at its angle. Fisheye camera model (equidistant), per-craft uptilt and field of view (CAMS below).
 *  - Flight barcode. A column of 48 grey blocks down the outer edge of each bar (both carry the same frame):
 *    4 reference blocks (black, dark, light, white), then 88 bits, 2 per block: frame counter, the four sticks,
 *    roll, pitch, G, cell, LQ, flags, average RPM, CRC-8. Big blocks and 4 levels so it survives YouTube.
 *    misc/fr0g/bbdecode.py reads it back out of any recording.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

// ---- per-craft camera: uptilt (deg), horizontal FOV of the 4:3 picture (deg). Tune: hover level, the bridge
// should meet the real horizon at the picture edge. Unknown crafts use the default.
typedef struct {
    const char *craft;
    float uptilt, hfov;
} cam_t;
static const cam_t CAMS[] = {
    {"4-1", 15, 125}, {"4-2", 20, 125}, {"5-1", 25, 125}, {"6-1", 30, 120}, {"6-2", 30, 120}, {"7", 30, 115},
};
static const cam_t CAM_DEFAULT = {"", 20, 125};

#define SW_MAX 112    // strip width at 1080p (75 at 720p): 42 px over the picture, 70 into the bar
#define BC_N 48       // barcode blocks per column

typedef struct {
    float s;
    int SW, SH, BAR, W;
    lv_obj_t *root, *edge[2], *bc[2];
    lv_color_t *eb[2], *bb[2];
    int bw, bh, by0, bpitch;
    int gap_now, P;
} fx_t;
static fx_t X[2];
static bool made[2];
static lv_color_t eb_l[2][SW_MAX * 1080], eb_s[2][75 * 720];
static lv_color_t bb_l[2][12 * 1080], bb_s[2][8 * 720];

static lv_obj_t *box(lv_obj_t *p) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

void fr0g_fx_create(uint8_t fhd, lv_obj_t *parent) {
    fx_t *u = &X[fhd];
    const float s = fhd ? 1.5f : 1.0f;
    u->s = s;
    u->SW = fhd ? 1920 : 1280, u->SH = fhd ? 1080 : 720, u->BAR = (int)lrintf(160 * s), u->W = fhd ? SW_MAX : 75;
    u->P = fhd ? 42 : 28;   // strip columns over the picture
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    u->bw = fhd ? 12 : 8, u->bh = fhd ? 18 : 12, u->by0 = fhd ? 30 : 20, u->bpitch = fhd ? 21 : 14;
    for (int k = 0; k < 2; k++) {
        u->eb[k] = fhd ? eb_l[k] : eb_s[k];
        memset(u->eb[k], 0, sizeof(lv_color_t) * u->W * u->SH);
        u->edge[k] = lv_canvas_create(u->root);
        lv_canvas_set_buffer(u->edge[k], u->eb[k], u->W, u->SH, LV_IMG_CF_TRUE_COLOR_ALPHA);
        u->bb[k] = fhd ? bb_l[k] : bb_s[k];
        memset(u->bb[k], 0, sizeof(lv_color_t) * u->bw * u->SH);
        u->bc[k] = lv_canvas_create(u->root);
        lv_canvas_set_buffer(u->bc[k], u->bb[k], u->bw, u->SH, LV_IMG_CF_TRUE_COLOR_ALPHA);
        lv_obj_set_pos(u->bc[k], k ? u->SW - u->bw - (fhd ? 2 : 1) : (fhd ? 2 : 1), 0);
    }
    lv_obj_set_pos(u->edge[0], u->BAR - (u->W - u->P), 0);
    u->gap_now = -1;
    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    made[fhd] = true;
}

// ---------------- horizon (fisheye) ----------------
typedef struct {
    bool ok;
    float y, slope;   // where it meets the edge (screen y) and dy/dx going outward into the bar
} hz_hit_t;
static void cross3(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0]; }
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
// screen coordinates of the horizon crossing the left (side 0) and right (side 1) picture edges
static void horizon_hits(const fx_t *u, const cam_t *cam, int vx, int vw, hz_hit_t out[2]) {
    out[0].ok = out[1].ok = false;
    if (!D.att_ok)
        return;
    const float r = D.roll * 0.00174533f, p = D.pitch * 0.00174533f, ut = cam->uptilt * 0.0174533f;
    // body: x forward, y right, z down. "down" in the body frame for roll r (right +), pitch p (nose up +)
    const float dn[3] = {-sinf(p), sinf(r) * cosf(p), cosf(r) * cosf(p)};
    const float cz[3] = {cosf(ut), 0, -sinf(ut)}, cxv[3] = {0, 1, 0}, cy[3] = {sinf(ut), 0, cosf(ut)};
    float e1[3] = {1, 0, 0};
    if (fabsf(dn[0]) > 0.9f)
        e1[0] = 0, e1[2] = 1;
    {
        const float k = dot3(e1, dn);
        for (int i = 0; i < 3; i++)
            e1[i] -= k * dn[i];
        const float n = sqrtf(dot3(e1, e1));
        for (int i = 0; i < 3; i++)
            e1[i] /= n;
    }
    float e2[3];
    cross3(dn, e1, e2);
    const float f = (vw / 2.0f) / (cam->hfov * 0.5f * 0.0174533f), cxp = vx + vw / 2.0f, cyp = u->SH / 2.0f;
    const float tmax = 1.6f;   // ~92 deg off axis: past the lens' edge
    float px_prev = 0, py_prev = 0;
    bool prev_ok = false;
    float best[2] = {1e9f, 1e9f};
    const int N = 240;
    for (int i = 0; i <= N; i++) {
        const float a = i * 6.2831853f / N, h[3] = {cosf(a) * e1[0] + sinf(a) * e2[0], cosf(a) * e1[1] + sinf(a) * e2[1], cosf(a) * e1[2] + sinf(a) * e2[2]};
        const float Xc = dot3(h, cxv), Yc = dot3(h, cy), Zc = dot3(h, cz);
        const float th = acosf(Zc > 1 ? 1 : Zc < -1 ? -1 : Zc), rho = sqrtf(Xc * Xc + Yc * Yc);
        const bool ok = th < tmax && rho > 1e-5f;
        float px = 0, py = 0;
        if (ok)
            px = cxp + f * th * Xc / rho, py = cyp + f * th * Yc / rho;
        if (ok && prev_ok)
            for (int sd = 0; sd < 2; sd++) {
                const float ex = sd ? vx + vw : vx;
                if ((px_prev - ex) * (px - ex) <= 0 && px != px_prev) {
                    const float t = (ex - px_prev) / (px - px_prev), y = py_prev + t * (py - py_prev);
                    const float dist = fabsf(y - cyp);
                    if (y > 4 && y < u->SH - 4 && dist < best[sd]) {
                        best[sd] = dist;
                        const float sl = (py - py_prev) / (px - px_prev);
                        out[sd].ok = true, out[sd].y = y, out[sd].slope = sd ? sl : -sl;   // outward: left goes -x
                    }
                }
            }
        px_prev = px, py_prev = py, prev_ok = ok;
    }
}

// ---------------- the edge "shader" ----------------
static uint8_t clamp8(float v) { return v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)v; }
// one strip, x = 0 at the picture edge, negative over the picture, positive into the bar. in = how far the
// cockpit edge sits in over the picture (px, >= 0), shade = pushed-back shadow 0..1, rim = braking highlight 0..1
static void edge_draw(fx_t *u, int k, float in, float shade, float rim, lv_color_t bg, lv_color_t acc, const hz_hit_t *hz) {
    lv_color_t *b = u->eb[k];
    const int W = u->W, H = u->SH, P = u->P;
    const float s = u->s, fall = 11 * s, cover = 2 * s;   // shadow falloff; also hide the theme's own edge line
    lv_color_t row[SW_MAX];
    memset(row, 0, sizeof(row));
    const float bnd = -in, core = 0.26f + 0.6f * rim;
    for (int i = 0; i < W; i++) {
        const float x = i - P + 0.5f;   // pixel centre
        lv_color_t c = {0};
        float a = 0;
        if (x < bnd) {   // over the picture: the shadow the cockpit edge casts as it closes in
            a = 0.38f * shade * expf(-(bnd - x) / fall);
            c = lv_color_hex(0x000000);
        } else if (x < cover) {
            c = bg, a = 1;
        }
        const float d = fabsf(x - bnd);   // the rim line, anti-aliased, on top
        const float la = d < 0.75f * s ? core : d < 1.75f * s ? core * (1.75f * s - d) / s : 0;
        if (la > 0) {
            const float m = la;
            c.ch.red = (uint8_t)(c.ch.red * (1 - m) + acc.ch.red * m), c.ch.green = (uint8_t)(c.ch.green * (1 - m) + acc.ch.green * m),
            c.ch.blue = (uint8_t)(c.ch.blue * (1 - m) + acc.ch.blue * m);
            a = a + la * (1 - a);
        }
        c.ch.alpha = clamp8(a * 255);
        row[k ? i : W - 1 - i] = c;
    }
    for (int y = 0; y < H; y++)
        memcpy(b + y * W, row, sizeof(lv_color_t) * W);
    // horizon bridge: a 2 px line from the cockpit edge into the bar, fading out over ~45 px
    if (hz && hz->ok) {
        const float L = 45 * s, sl = hz->slope > 4 ? 4 : hz->slope < -4 ? -4 : hz->slope;
        const float nx = 1 / sqrtf(1 + sl * sl);
        for (float q = 0; q < L; q += 0.5f) {
            const float x = bnd + q * nx, y = hz->y + (q * nx - in) * sl, fade = 0.55f * (1 - q / L);
            for (int w = -1; w <= 1; w++) {
                const int yy = (int)lrintf(y) + w, xi = (int)lrintf(x) + P;
                if (yy < 0 || yy >= H || xi < 0 || xi >= W)
                    continue;
                const float a = fade * (w == 0 ? 1 : 0.35f);
                lv_color_t *px = &b[yy * W + (k ? xi : W - 1 - xi)];
                const float m = a;
                px->ch.red = (uint8_t)(px->ch.red * (1 - m) + acc.ch.red * m), px->ch.green = (uint8_t)(px->ch.green * (1 - m) + acc.ch.green * m),
                px->ch.blue = (uint8_t)(px->ch.blue * (1 - m) + acc.ch.blue * m);
                px->ch.alpha = clamp8(255 * (a + px->ch.alpha / 255.0f * (1 - a)));
            }
        }
    }
}

// ---------------- surge: d/dt of the velocity along the camera axis ----------------
// World frame NED with yaw held at 0 (the goggle has no heading); body x forward, y right, z down.
static float surge_g(float dt, float uptilt_deg, bool reset) {
    static float v[3], vc_prev, out;
    static bool init;
    if (reset) {
        v[0] = v[1] = v[2] = 0, init = false, out = 0;
        return 0;
    }
    const float r = D.roll * 0.00174533f, p = D.pitch * 0.00174533f, u = uptilt_deg * 0.0174533f;
    const float cr = cosf(r), sr = sinf(r), cp = cosf(p), sp = sinf(p);
    const float zb[3] = {cr * sp, -sr, cr * cp}, xb[3] = {cp, 0, -sp};   // body z (down) and x (forward) in the world
    const float cz[3] = {cosf(u) * xb[0] - sinf(u) * zb[0], cosf(u) * xb[1] - sinf(u) * zb[1], cosf(u) * xb[2] - sinf(u) * zb[2]};
    const float T = (D.g10 / 10.0f) * 9.81f;   // specific thrust along body up
    const float spd = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), kd = 0.055f * spd;   // quadratic drag, whoop-ish
    float a[3];
    for (int i = 0; i < 3; i++)
        a[i] = -zb[i] * T - kd * v[i];
    a[2] += 9.81f;
    for (int i = 0; i < 3; i++)
        v[i] += a[i] * dt;
    const float vc = v[0] * cz[0] + v[1] * cz[1] + v[2] * cz[2];
    if (!init)
        vc_prev = vc, init = true;
    float raw = (vc - vc_prev) / (dt > 0.005f ? dt : 0.005f) / 9.81f;
    vc_prev = vc;
    {   // flips and rolls swing the camera axis through the velocity: that isn't a surge you feel, so fade it out
        static float czp[3];
        const float dc = (cz[0] - czp[0]) * (cz[0] - czp[0]) + (cz[1] - czp[1]) * (cz[1] - czp[1]) + (cz[2] - czp[2]) * (cz[2] - czp[2]);
        const float rate = sqrtf(dc) / (dt > 0.005f ? dt : 0.005f) * 57.3f;   // deg/s, roughly
        raw /= 1 + rate / 250.0f;
        czp[0] = cz[0], czp[1] = cz[1], czp[2] = cz[2];
    }
    out += (raw - out) * (1 - expf(-dt / 0.08f));
    return out;
}

// ---------------- barcode ----------------
static uint8_t crc8(const uint8_t *bits, int n) {
    uint8_t r = 0;
    for (int i = 0; i < n; i += 8) {
        uint8_t v = 0;
        for (int j = 0; j < 8; j++)
            v = (uint8_t)(v << 1 | (i + j < n ? bits[i + j] : 0));
        r ^= v;
        for (int k = 0; k < 8; k++)
            r = (uint8_t)(r & 0x80 ? (r << 1) ^ 0x07 : r << 1);
    }
    return r;
}
static int put(uint8_t *bits, int n, int v, int w) {
    for (int b = w - 1; b >= 0; b--)
        bits[n++] = (uint8_t)(v >> b & 1);
    return n;
}
static int ci(float v, int lo, int hi) { int x = (int)lrintf(v); return x < lo ? lo : x > hi ? hi : x; }
static void barcode_bits(uint8_t lv[BC_N], uint32_t frame) {
    uint8_t bits[96];
    int n = 0;
    n = put(bits, n, frame & 255, 8);
    for (int k = 0; k < 4; k++)   // yaw, throttle, roll, pitch: 0..199 -> 0..127
        n = put(bits, n, ci(fr0g_stick(k) * 127.0f / 199.0f, 0, 127), 7);
    n = put(bits, n, ci(fmodf(D.roll / 10.0f + 360.0f, 360.0f) * 256 / 360.0f, 0, 255), 8);
    n = put(bits, n, ci(fmodf(D.pitch / 10.0f + 360.0f, 360.0f) * 256 / 360.0f, 0, 255), 8);
    n = put(bits, n, ci((D.g10 / 10.0f + 2) * 5, 0, 63), 6);
    n = put(bits, n, ci((D.cv - 300) / 2.0f, 0, 63), 6);
    n = put(bits, n, ci(D.lq * 31 / 100.0f, 0, 31), 5);
    n = put(bits, n, (D.flags & 1) | (D.flags & 64 ? 2 : 0) | (D.flags & 32 ? 4 : 0), 3);
    const int ravg = (D.mot[0] + D.mot[1] + D.mot[2] + D.mot[3]) / 4;
    n = put(bits, n, ci(ravg * 255 / 50000.0f, 0, 255), 8);   // 80 bits so far
    n = put(bits, n, crc8(bits, 80), 8);
    lv[0] = 0, lv[1] = 1, lv[2] = 2, lv[3] = 3;   // reference blocks
    for (int i = 0; i < 44; i++)
        lv[4 + i] = (uint8_t)(bits[2 * i] << 1 | bits[2 * i + 1]);
}
static void barcode_draw(fx_t *u, const uint8_t lv[BC_N]) {
    static const uint8_t G[4] = {0, 85, 170, 255};
    for (int k = 0; k < 2; k++) {
        lv_color_t *b = u->bb[k];
        memset(b, 0, sizeof(lv_color_t) * u->bw * u->SH);
        for (int i = 0; i < BC_N; i++) {
            const uint8_t g = G[lv[i]];
            for (int y = u->by0 + i * u->bpitch, ye = y + u->bh; y < ye; y++)
                for (int x = 0; x < u->bw; x++) {
                    lv_color_t *p = &b[y * u->bw + x];
                    p->ch.red = p->ch.green = p->ch.blue = g, p->ch.alpha = 255;
                }
        }
        lv_obj_invalidate(u->bc[k]);
    }
}

// ---------------- tick ----------------
void fr0g_fx_tick(uint32_t ms, bool show, int theme, bool analog) {
    for (int f = 0; f < 2; f++)
        if (made[f] && lv_obj_has_flag(X[f].root, LV_OBJ_FLAG_HIDDEN) == show) {
            if (show)
                lv_obj_clear_flag(X[f].root, LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(X[f].root, LV_OBJ_FLAG_HIDDEN);
        }
    if (!show)
        return;
    static uint32_t last = 0, frame = 0;
    const float dt = last && ms - last < 200 ? (ms - last) / 1000.0f : 0.033f;
    last = ms;
    frame++;
    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    const cam_t *cam = &CAM_DEFAULT;
    for (size_t i = 0; i < sizeof(CAMS) / sizeof(CAMS[0]); i++)
        if (!strcmp(cn, CAMS[i].craft))
            cam = &CAMS[i];
    const bool armed = D.flags & 1, crash = D.flags & 64;
    const float sg = surge_g(dt, cam->uptilt, !armed || crash || !D.att_ok);
    // spring the cockpit edge: + pushed back (edge in, shadow), - thrown forward (edge out to the picture, rim)
    static float ex = 0, ev = 0;
    const float tgt = sg > 1.5f ? 1.5f : sg < -1.0f ? -1.0f : sg;
    ev += (160 * (tgt - ex) - 16 * ev) * dt;
    ex += ev * dt;
    const lv_color_t acc = theme == 1 ? lv_color_hex(0xE0B12F) : lv_color_hex(0xF2F4F7);
    const lv_color_t bg = theme == 1 ? lv_color_hex(0x120A1C) : lv_color_hex(0x0C0D10);

    uint8_t lv[BC_N];
    barcode_bits(lv, frame);

    for (int f = 0; f < 2; f++) {
        if (!made[f])
            continue;
        fx_t *u = &X[f];
        if (lv_obj_has_flag(lv_obj_get_parent(u->root), LV_OBJ_FLAG_HIDDEN) && made[!f])
            continue;   // only the resolution on screen does the work
        const int gap = theme == 1 ? (int)lrintf(5 * u->s) : (int)lrintf((analog ? 10 : 5) * u->s);
        if (gap != u->gap_now)
            lv_obj_set_pos(u->edge[1], u->SW - u->BAR - gap - u->P, 0), u->gap_now = gap;
        const int vx = u->BAR, vw = u->SW - 2 * u->BAR;
        hz_hit_t hz[2];
        horizon_hits(u, cam, vx, vw, hz);
        // at rest the cockpit edge sits 4 px (1080p) in over the picture, so it has room to pull back when braking
        const float rest = 4 * u->s, inmax = 14 * u->s;
        const float in = ex >= 0 ? rest + (inmax - rest) * (ex / 1.5f) : rest * (1 + ex);
        const float shade = ex > 0 ? (ex > 1 ? 1 : ex) : 0, rim = ex < 0 ? (-ex > 1 ? 1 : -ex) : 0;
        static float li[2] = {-99, -99}, lsh[2], lr[2], lhy[2][2];
        static bool lho[2][2];
        const bool dirty = fabsf(in - li[f]) > 0.15f || fabsf(shade - lsh[f]) > 0.02f || fabsf(rim - lr[f]) > 0.02f ||
                           hz[0].ok != lho[f][0] || hz[1].ok != lho[f][1] || fabsf(hz[0].y - lhy[f][0]) > 0.5f ||
                           fabsf(hz[1].y - lhy[f][1]) > 0.5f;
        if (dirty) {
            li[f] = in, lsh[f] = shade, lr[f] = rim;
            for (int k = 0; k < 2; k++) {
                lho[f][k] = hz[k].ok, lhy[f][k] = hz[k].y;
                edge_draw(u, k, in, shade, rim, bg, acc, &hz[k]);
                lv_obj_invalidate(u->edge[k]);
            }
        }
        barcode_draw(u, lv);
    }
}
