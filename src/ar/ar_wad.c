#include "ar_wad.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { uint32_t at, size; } lump;
static bool rd(FILE *f, uint32_t at, void *to, size_t n) { return !fseek(f, (long)at, SEEK_SET) && fread(to, 1, n, f) == n; }
static uint32_t u32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
static int s16(const uint8_t *b) { return (int16_t)(b[0] | b[1] << 8); }
static bool look_up(FILE *f, const char *const *name, lump *l, int n) {   /* a name that is there twice: the last one counts, as in Doom */
    uint8_t h[12], d[16];
    if (!rd(f, 0, h, 12) || (memcmp(h, "IWAD", 4) && memcmp(h, "PWAD", 4))) return false;
    const uint32_t count = u32(h + 4);
    if (count > 100000 || fseek(f, (long)u32(h + 8), SEEK_SET)) return false;
    memset(l, 0, sizeof *l * (size_t)n);
    for (uint32_t i = 0; i < count; i++) {
        if (fread(d, 1, 16, f) != 16) return false;
        for (int k = 0; k < n; k++)
            if (!strncasecmp((const char *)d + 8, name[k], 8)) l[k].at = u32(d), l[k].size = u32(d + 4);
    }
    return true;
}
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
static const char *const NAME[6] = {"SAWGA0", "SAWGB0", "SAWGC0", "SAWGD0", "PLAYPAL", "CSAWA0"};
bool aw_saw(const char *path, aw_pic hand[4], aw_pic *item) {
    lump l[6];
    uint8_t pal[768];
    memset(hand, 0, sizeof *hand * 4), memset(item, 0, sizeof *item);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    bool ok = look_up(f, NAME, l, 6) && l[4].size >= 768 && rd(f, l[4].at, pal, 768);
    for (int i = 0; ok && i < 4; i++) ok = picture(f, l[i], pal, &hand[i]);
    if (ok) picture(f, l[5], pal, item);   /* nice to have */
    fclose(f);
    if (!ok)
        for (int i = 0; i < 4; i++) free(hand[i].px), hand[i].px = NULL;
    return ok;
}
const char *aw_find(const char *dir, char *path, int n) {
    DIR *d = opendir(dir);
    if (!d) return NULL;
    bool got = false;
    for (struct dirent *e; !got && (e = readdir(d));) {
        const size_t k = strlen(e->d_name);
        if (k < 5 || e->d_name[0] == '.' || strcasecmp(e->d_name + k - 4, ".wad") || snprintf(path, (size_t)n, "%s/%s", dir, e->d_name) >= n) continue;
        lump l[6];
        FILE *f = fopen(path, "rb");
        got = f && look_up(f, NAME, l, 6) && l[0].size && l[1].size && l[2].size && l[3].size && l[4].size;
        if (f) fclose(f);
    }
    closedir(d);
    return got ? path : NULL;
}
