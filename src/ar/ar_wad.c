#include "ar_wad.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { char name[8]; uint32_t at, size; } lump;
enum { FILES = 5 };
struct aw_wads {
    int n;
    char names[FILES * 14];
    struct { FILE *f; lump *l; int n, worth; char name[13]; uint8_t pal[768]; } w[FILES];
};
static bool rd(FILE *f, uint32_t at, void *to, size_t n) { return !fseek(f, (long)at, SEEK_SET) && fread(to, 1, n, f) == n; }
static uint32_t u32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
static int s16(const uint8_t *b) { return (int16_t)(b[0] | b[1] << 8); }
static bool picture(FILE *f, lump l, const uint8_t *pal, aw_pic *o) {
    if (l.size < 12 || l.size > 200000) return false;
    uint8_t *b = malloc(l.size);
    bool ok = b && rd(f, l.at, b, l.size);
    if (ok) {
        o->w = s16(b), o->h = s16(b + 2), o->x = s16(b + 4), o->y = s16(b + 6);
        ok = o->w > 0 && o->h > 0 && o->w <= 320 && o->h <= 200 && l.size >= 8 + 4 * (uint32_t)o->w && (o->px = calloc((size_t)(o->w * o->h), 4));
    }
    for (int x = 0; ok && x < o->w; x++) {
        uint32_t q = u32(b + 8 + 4 * x);
        while (ok && q < l.size && b[q] != 255) {   /* posts: from which row, how many, one to skip, the pixels, one to skip */
            if (q + 4 > l.size || q + 4 + b[q + 1] > l.size) { ok = false; break; }
            for (int j = 0; j < b[q + 1]; j++)
                if (b[q] + j < o->h) {
                    const uint8_t *c = pal + 3 * b[q + 3 + (uint32_t)j];
                    o->px[(b[q] + j) * o->w + x] = 0xff000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
                }
            q += b[q + 1] + 4u;
        }
        ok = ok && q < l.size;
    }
    free(b);
    if (!ok) free(o->px), o->px = NULL;
    return ok;
}

static const lump *look_up(const aw_wads *w, int k, const char *name) {   /* a name that is there twice: the last one counts, as in Doom */
    for (int i = w->w[k].n - 1; i >= 0; i--)
        if (!strncasecmp(w->w[k].l[i].name, name, 8)) return &w->w[k].l[i];
    return NULL;
}
static bool open_one(aw_wads *w, const char *path, const char *name) {
    if (w->n == FILES) return false;
    uint8_t h[12], d[16];
    FILE *f = fopen(path, "rb");
    lump *l = NULL;
    uint32_t count = 0;
    bool ok = f && rd(f, 0, h, 12) && (!memcmp(h, "IWAD", 4) || !memcmp(h, "PWAD", 4)) && (count = u32(h + 4)) && count <= 20000 && !fseek(f, (long)u32(h + 8), SEEK_SET) && (l = malloc(count * sizeof *l));
    for (uint32_t i = 0; ok && i < count; i++) ok = fread(d, 1, 16, f) == 16, l[i].at = u32(d), l[i].size = u32(d + 4), memcpy(l[i].name, d + 8, 8);
    const int k = w->n;
    if (ok) {
        w->w[k].f = f, w->w[k].l = l, w->w[k].n = (int)count;
        snprintf(w->w[k].name, sizeof w->w[k].name, "%s", name);
        const lump *p = look_up(w, k, "PLAYPAL");
        ok = p && p->size >= 768 && rd(f, p->at, w->w[k].pal, 768);
    }
    static const char *const WORTH[] = {"POSSA1", "SPOSA1", "TROOA1", "SARGA1", "BOSSA1", "HEADA1", "BOS2A1", "CPOSA1", "SKELA1", "FATTA1", "VILEA1", "BSPIA1", "CYBRA1", "SPIDA1D1", "SHT2A0", "PLSGA0", "BFGGA0", "SHTGA0", "SAWGA0"};
    int worth = 0;
    for (unsigned i = 0; ok && i < sizeof WORTH / sizeof *WORTH; i++) worth += look_up(w, k, WORTH[i]) != NULL;
    if (!ok || !worth) {
        free(l);
        if (f) fclose(f);
        memset(&w->w[k], 0, sizeof w->w[k]);
        return false;
    }
    w->w[k].worth = worth, w->n++;
    for (int i = k; i && w->w[i].worth > w->w[i - 1].worth; i--) {
        static char t[sizeof w->w[0]];
        memcpy(t, &w->w[i], sizeof t), w->w[i] = w->w[i - 1], memcpy(&w->w[i - 1], t, sizeof t);
    }
    return true;
}
aw_wads *aw_open(const char *const *dirs, int n) {
    aw_wads *w = calloc(1, sizeof *w);
    char path[300];
    for (int k = 0; w && k < n; k++) {
        DIR *d = opendir(dirs[k]);
        for (struct dirent *e; d && (e = readdir(d));) {
            const size_t c = strlen(e->d_name);
            if (c < 5 || e->d_name[0] == '.' || strcasecmp(e->d_name + c - 4, ".wad") || snprintf(path, sizeof path, "%s/%s", dirs[k], e->d_name) >= (int)sizeof path) continue;
            open_one(w, path, e->d_name);
        }
        if (d) closedir(d);
    }
    if (w && !w->n) free(w), w = NULL;
    for (int i = 0; w && i < w->n; i++) strcat(w->names, i ? " " : ""), strcat(w->names, w->w[i].name);
    return w;
}
void aw_close(aw_wads *w) {
    for (int i = 0; w && i < w->n; i++) fclose(w->w[i].f), free(w->w[i].l);
    free(w);
}
const char *aw_names(const aw_wads *w) { return w->names; }
bool aw_has(const aw_wads *w, const char *name) {
    for (int i = 0; w && i < w->n; i++) if (look_up(w, i, name)) return true;
    return false;
}
bool aw_get(aw_wads *w, const char *name, aw_pic *o) {
    memset(o, 0, sizeof *o);
    for (int i = 0; w && i < w->n; i++) {
        const lump *l = look_up(w, i, name);
        if (l && picture(w->w[i].f, *l, w->w[i].pal, o)) return true;
    }
    return false;
}
/* POSSA1 is frame A from the front, POSSA0 from everywhere, and SPIDA1D1 is A from the front and, turned round, D */
/* side: 1 = from the front, then round him to his left, 45 degrees at a time, up to 8. Some sides are another one in the mirror */
bool aw_frame_side(aw_wads *w, const char *who, char frame, int side, aw_pic *o) {
    const char q = (char)('0' + side);
    memset(o, 0, sizeof *o);
    for (int i = 0; w && i < w->n; i++)
        for (int k = w->w[i].n - 1; k >= 0; k--) {
            const lump *l = &w->w[i].l[k];
            if (strncasecmp(l->name, who, 4)) continue;
            const bool plain = l->name[4] == frame && (l->name[5] == q || (side == 1 && l->name[5] == '0')), turned = l->name[6] == frame && (l->name[7] == q || (side == 1 && l->name[7] == '0'));
            if ((!plain && !turned) || !picture(w->w[i].f, *l, w->w[i].pal, o)) continue;
            if (!plain) {
                for (int y = 0; y < o->h; y++)
                    for (int a = 0, b = o->w - 1; a < b; a++, b--) { const uint32_t t = o->px[y * o->w + a]; o->px[y * o->w + a] = o->px[y * o->w + b], o->px[y * o->w + b] = t; }
                o->x = o->w - o->x;
            }
            return true;
        }
    return false;
}
bool aw_frame(aw_wads *w, const char *who, char frame, aw_pic *o) { return aw_frame_side(w, who, frame, 1, o); }
/* format 3, the rate, how many, 16 bytes of padding, the samples (0..255), 16 more */
bool aw_sound(aw_wads *w, const char *name, int8_t **v, int *n, int *rate) {
    for (int i = 0; w && i < w->n; i++) {
        const lump *l = look_up(w, i, name);
        uint8_t h[8];
        if (!l || l->size < 48 || l->size > 400000 || !rd(w->w[i].f, l->at, h, 8) || h[0] != 3 || h[1]) continue;
        const uint32_t all = u32(h + 4);
        const int r = h[2] | h[3] << 8;
        if (all < 40 || all > l->size - 8 || r < 4000 || r > 48000) continue;
        const int c = (int)all - 32;
        uint8_t *b = malloc((size_t)c);
        if (!b || !rd(w->w[i].f, l->at + 24, b, (size_t)c)) { free(b); continue; }
        for (int k = 0; k < c; k++) b[k] ^= 128;
        return *v = (int8_t *)b, *n = c, *rate = r, true;
    }
    return false;
}
/* a lump as it is. file: only from the one by this name, or NULL. with: only from a file that has this one as well */
bool aw_raw(aw_wads *w, const char *file, const char *with, const char *name, uint8_t **b, uint32_t *n) {
    for (int i = 0; w && i < w->n; i++) {
        const lump *l = (!file || !strcasecmp(w->w[i].name, file)) && look_up(w, i, with) ? look_up(w, i, name) : NULL;
        if (!l || !l->size || l->size > 400000 || !(*b = malloc(l->size))) continue;
        if (rd(w->w[i].f, l->at, *b, l->size)) return *n = l->size, true;
        free(*b);
    }
    return *b = NULL, false;
}
