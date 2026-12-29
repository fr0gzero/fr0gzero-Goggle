#include "ar_slide.h"

#include <stdlib.h>
#include <string.h>

#define W 1280
#define H 720
#define SIZE (W * H)
#define L 160     /* the camera's picture is from here */
#define R 1120    /* to here */
#define TOL 9
static int fdiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
int ar_slide_colour(int off) {   /* half as many rows, but just as far along the row */
    const int lost = -off, r = fdiv(lost, W), x = lost - r * W;
    return -(fdiv(r, 2) * W + (x & ~1));
}
/* how much of the bars' empty edges has the bars' colour, if the picture is off by this much. 0 to 1000 */
static const int16_t COL[] = {0, 1, 2, 1277, 1278, 1279, L - 4, L - 3, L - 2, R + 1, R + 2, R + 3};
#define NC ((int)(sizeof COL / sizeof *COL))
static int bars(const uint8_t *y, int off, int bg, int step) {
    int in = 0, n = 0;
    for (int r = 70; r < 660; r += step)
        for (int i = 0; i < NC; i++) {
            const int o = r * W + COL[i] + off;
            if (o >= 0 && o < SIZE)
                n++, in += abs(y[o] - bg) <= TOL;
        }
    return n ? in * 1000 / n : 0;
}
/* the exact column: where the bars end and the picture starts is the sharpest line there is */
static int edge(const uint8_t *y, int off) {
    int sum = 0;
    for (int r = 70; r < 660; r += 13) {
        const int a = r * W + L + off, b = r * W + R + off;
        if (a < 1 || b >= SIZE)
            continue;
        const int d = abs(y[a] - y[a - 1]), e = abs(y[b] - y[b - 1]);
        sum += (d > 40 ? 40 : d) + (e > 40 ? 40 : e);
    }
    return sum;
}
static int sharpen(const uint8_t *y, int off) {
    int best = off, top = edge(y, off) + 60;   /* it has to be clearly better to move */
    for (int d = -3; d <= 3; d++) {
        const int e = edge(y, off + d);
        if (d && e > top)
            top = e, best = off + d;
    }
    return best;
}
static void writing(const uint8_t *y, int off, int bg, float *to) {   /* rows that aren't in the picture: -1 */
    for (int r = 0; r < H; r++) {
        const int o = r * W + off;
        if (o + R + 10 < 0 || o + W > SIZE) {
            to[r] = -1;
            continue;
        }
        int n = 0;
        for (int x = R + 10; x < W - 8; x += 2)
            n += y[o + x] > bg + 40;
        to[r] = (float)n;
    }
}
/* the column is known: which row? */
static bool which_row(const ar_slide *s, const uint8_t *y, int x, int *off) {
    static float t[H];
    writing(y, x, s->bg, t);   /* x: 0..1279 back from the right place, so t[r] is the row r - n */
    float best = 1e9f, next = 1e9f, flat = 0;
    int at = -999;
    for (int n = -140; n <= -8; n++) {
        float e = 0;
        int m = 0;
        for (int r = 60; r < 640; r++) {
            const int q = r + n;
            if (q < 0 || q >= H || t[q] < 0)
                continue;
            const float d = t[q] - s->text[r];
            e += d < 0 ? -d : d, m++;
        }
        if (m < 300)
            continue;
        e /= (float)m;
        if (e < best) {
            if (abs(n - at) > 2)
                next = best;
            best = e, at = n;
        } else if (e < next && abs(n - at) > 2)
            next = e;
    }
    for (int r = 60; r < 640; r++)
        flat += s->text[r];
    if (flat / 580 < .5f || best > next * .8f)
        return false;
    *off = x + at * W;
    return true;
}
static bool search(const ar_slide *s, const uint8_t *y, int *off) {   /* no idea where it is: every column, then the row */
    int top = 0, x = 0;
    for (int c = 0; c < W; c++) {
        const int v = bars(y, c, s->bg, 59);
        if (v > top)
            top = v, x = c;
    }
    if (top < 700)
        return false;
    /* several columns can be as good: the sharpest edge of them */
    int e0 = -1, at = x;
    for (int c = x - 12; c <= x + 12; c++) {
        const int e = bars(y, c, s->bg, 59) >= top - 120 ? edge(y, c) : -1;
        if (e > e0)
            e0 = e, at = c;
    }
    return which_row(s, y, at < 0 ? at + W : at, off);
}
/* From one picture to the next it only ever takes one of five places, 256 pixels apart: that is exactly one row, so the column alone tells which one,
 * once it is known where the five begin */
static bool near(ar_slide *s, const uint8_t *y, int *off) {
    int top = 0, at = 0;
    for (int k = 0; k < 5; k++) {
        const int o = s->from + k * 256, v = bars(y, o, s->bg, 23);
        if (v > top)
            top = v, at = o;
    }
    if (top < 720)
        return false;
    const int o = sharpen(y, at);
    s->from += o - at;   /* it creeps, a pixel in half a minute */
    *off = o;
    return true;
}
/* where do the five begin? The writing in the bar gives the row of this very picture */
static void anchor(ar_slide *s, const uint8_t *y, int o) {
    int p;
    if (!which_row(s, y, o - fdiv(o, W) * W, &p))
        return;
    const int k = (p - s->from) >= 0 ? (p - s->from) / 256 : -((s->from - p + 255) / 256), by = k < 0 ? k : k > 4 ? k - 4 : 0;
    if (!by)
        s->agree = 0;
    else if (s->agree && (by < 0) == (s->cand < 0)) {
        s->cand = abs(by) < abs(s->cand) ? by : s->cand;
        if (++s->agree >= 2)
            s->from += s->cand * 256, s->agree = 0;
    } else
        s->cand = by, s->agree = 1;
}
static int middle(const uint8_t *y) {   /* the colour most of the edges have, if they are where they belong */
    int h[256] = {0}, n = 0;
    for (int r = 70; r < 660; r += 11)
        for (int i = 0; i < NC; i++)
            h[y[r * W + COL[i]]]++, n++;
    for (int i = 0, c = 0; i < 256; i++)
        if ((c += h[i]) * 2 >= n)
            return i;
    return 0;
}
int ar_slide_look(ar_slide *s, const uint8_t *y, int stride) {
    if (stride != W)
        return s->off = 0;
    s->tick++;
    if (!s->off) {
        const int bg = s->known ? s->bg : middle(y), v = bars(y, 0, bg, 23);
        if (v > 900) {   /* all is well: learn what well looks like, now and then */
            s->lost = 0, s->agree = 0;
            if (!(s->tick & 15) || s->seen < 4) {
                static float t[H];
                writing(y, 0, bg, t);
                const float a = s->seen < 8 ? 1.f / (float)(s->seen + 1) : .1f;
                for (int r = 0; r < H; r++)
                    s->text[r] += (t[r] - s->text[r]) * a;
                s->bg = bg, s->known = ++s->seen >= 4;
            }
            return 0;
        }
        if (!s->known)
            return 0;
        /* Not where they were. A slide, or other bars (a menu, another theme)? A slide shows the old bars somewhere else, several pictures running */
        s->lost++;
        if (s->lost > 60 && (s->tick & 31))
            return 0;
        int o;
        if (s->agree && near(s, y, &o)) {
            if (++s->agree >= 3)
                s->off = o, s->agree = 0, s->lost = 0, s->age = 0, s->n_found++;
        } else {
            s->agree = 0;
            if ((s->lost & 3) == 1 && search(s, y, &o))
                s->from = o - 512, s->agree = 1;
        }
        if (!s->off && s->lost > 600 && middle(y) != s->bg && bars(y, 0, middle(y), 23) > 950)
            s->known = false, s->seen = 0, s->lost = 0;   /* ten seconds of other bars, in the right place: these are the ones now */
        if (s->off)
            s->n_slid++;
        return s->off;
    }
    s->n_slid++;
    int o;
    if (near(s, y, &o)) {
        s->lost = 0, s->age++;
        if (s->age < 300 ? !(s->age & 7) : !(s->age & 63))
            anchor(s, y, o);
        s->off = o < s->from ? o + W : o >= s->from + W ? o - W : o;
    } else {
        s->n_unsure++;
        if (bars(y, 0, s->bg, 23) > 900) {   /* back where it belongs, twice running */
            if (++s->lost >= 2)
                s->off = 0, s->lost = 0, s->agree = 0;
        } else if (++s->lost > 30)
            s->off = 0, s->lost = 0, s->agree = 0;
    }
    return s->off;
}
