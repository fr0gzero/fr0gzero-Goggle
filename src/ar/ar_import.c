#include "ar_import.h"

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- unpacking (RFC 1951), a piece at a time so that a big file never has to fit in memory ---- */
typedef struct {
    FILE *f;
    uint32_t left;                  /* packed bytes still to read */
    uint8_t in[8192];
    int at, have;
    uint32_t bits;
    int nbits;
    uint8_t win[32768];
    uint32_t wat;                   /* bytes made so far */
    uint32_t want, crc;
    FILE *to;                       /* where it goes: a file, or memory */
    uint8_t *mem;
    bool bad;
} unz;
static uint32_t crc_tab[256];
static void crc_init(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ c >> 1 : c >> 1;
        crc_tab[i] = c;
    }
}
static int byte_in(unz *u) {
    if (u->at >= u->have) {
        const size_t n = u->left < sizeof u->in ? u->left : sizeof u->in;
        u->have = n ? (int)fread(u->in, 1, n, u->f) : 0, u->at = 0, u->left -= (uint32_t)u->have;
        if (u->have <= 0) return u->bad = true, 0;
    }
    return u->in[u->at++];
}
static uint32_t bits(unz *u, int n) {
    while (u->nbits < n) u->bits |= (uint32_t)byte_in(u) << u->nbits, u->nbits += 8;
    const uint32_t v = u->bits & ((1u << n) - 1);
    u->bits >>= n, u->nbits -= n;
    return v;
}
static void flush(unz *u, uint32_t n) {   /* the last n bytes of the window, which end at its end */
    if (u->to && n && fwrite(u->win, 1, n, u->to) != n) u->bad = true;
}
static void put(unz *u, uint8_t c) {
    if (u->wat >= u->want) { u->bad = true; return; }
    if (u->mem) u->mem[u->wat] = c;
    u->win[u->wat++ & 32767] = c, u->crc = crc_tab[(u->crc ^ c) & 255] ^ u->crc >> 8;
    if (!(u->wat & 32767)) flush(u, 32768);
}
typedef struct { uint16_t count[16], sym[288]; } huff;
static bool huff_make(huff *h, const uint8_t *len, int n) {
    uint16_t at[16];
    memset(h, 0, sizeof *h);
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    int left = 1;
    for (int i = 1; i < 16; i++) if ((left = left * 2 - h->count[i]) < 0) return false;
    at[1] = 0;
    for (int i = 1; i < 15; i++) at[i + 1] = at[i] + h->count[i];
    for (int i = 0; i < n; i++) if (len[i]) h->sym[at[len[i]]++] = (uint16_t)i;
    h->count[0] = 0;
    return true;
}
static int symbol(unz *u, const huff *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= (int)bits(u, 1);
        const int n = h->count[len];
        if (code - n < first) return h->sym[index + code - first];
        index += n, first = (first + n) << 1, code <<= 1;
    }
    u->bad = true;
    return 0;
}
static void block(unz *u, const huff *l, const huff *d) {
    static const uint16_t LB[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t LX[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t DB[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t DX[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    while (!u->bad) {
        int s = symbol(u, l);
        if (s < 256) { put(u, (uint8_t)s); continue; }
        if (s == 256) return;
        if ((s -= 257) >= 29) { u->bad = true; return; }
        int n = LB[s] + (int)bits(u, LX[s]);
        const int q = symbol(u, d);
        if (q >= 30) { u->bad = true; return; }
        const uint32_t back = DB[q] + bits(u, DX[q]);
        if (back > u->wat) { u->bad = true; return; }
        while (n-- && !u->bad) put(u, u->win[(u->wat - back) & 32767]);
    }
}
static bool inflate_all(unz *u) {
    bool last = false;
    while (!last && !u->bad) {
        last = bits(u, 1);
        const uint32_t type = bits(u, 2);
        huff l, d;
        uint8_t len[320];
        if (type == 0) {
            u->bits = 0, u->nbits = 0;
            uint32_t n = (uint32_t)byte_in(u);
            n |= (uint32_t)byte_in(u) << 8;
            byte_in(u), byte_in(u);
            while (n-- && !u->bad) put(u, (uint8_t)byte_in(u));
        } else if (type == 1) {
            for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            huff_make(&l, len, 288), memset(len, 5, 30), huff_make(&d, len, 30), block(u, &l, &d);
        } else if (type == 2) {
            static const uint8_t ORD[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const int nl = (int)bits(u, 5) + 257, nd = (int)bits(u, 5) + 1, nc = (int)bits(u, 4) + 4;
            memset(len, 0, sizeof len);
            for (int i = 0; i < nc; i++) len[ORD[i]] = (uint8_t)bits(u, 3);
            if (nl > 286 || nd > 30 || !huff_make(&l, len, 19)) return false;
            memset(len, 0, sizeof len);
            for (int i = 0; i < nl + nd && !u->bad;) {
                const int s = symbol(u, &l);
                if (s < 16) { len[i++] = (uint8_t)s; continue; }
                if (s == 16 && !i) return false;
                const uint8_t v = s == 16 ? len[i - 1] : 0;
                int n = s == 16 ? 3 + (int)bits(u, 2) : s == 17 ? 3 + (int)bits(u, 3) : 11 + (int)bits(u, 7);
                if (i + n > nl + nd) return false;
                while (n--) len[i++] = v;
            }
            if (!len[256] || !huff_make(&l, len, nl) || !huff_make(&d, len + nl, nd)) return false;
            block(u, &l, &d);
        } else
            return false;
    }
    return !u->bad;
}

/* ---- the zip around it ---- */
#define MAX_FILE (16u << 20)
typedef struct { char tag[12]; uint32_t at, packed, size, crc; uint16_t how; } entry;
static uint32_t g16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t g32(const uint8_t *p) { return g16(p) | g16(p + 2) << 16; }
static bool ends(const char *s, const char *with) {
    const size_t a = strlen(s), b = strlen(with);
    if (a < b) return false;
    for (size_t i = 0; i < b; i++) if (tolower((unsigned char)s[a - b + i]) != with[i]) return false;
    return true;
}
/* the .kvx models in a zip, by name without folder and ending; or the one .pk3 inside it, as inner. -1: not a zip */
static int list(FILE *f, entry *e, int max, entry *inner) {
    uint8_t *tail = malloc(66000), h[46];
    if (!tail || fseek(f, 0, SEEK_END)) return free(tail), -1;
    const long size = ftell(f), from = size > 65600 ? size - 65600 : 0;
    long end = -1;
    if (size >= 22 && !fseek(f, from, SEEK_SET) && fread(tail, 1, (size_t)(size - from), f) == (size_t)(size - from))
        for (long i = size - from - 22; i >= 0 && end < 0; i--)
            if (g32(tail + i) == 0x06054b50u) end = i;
    const uint32_t count = end < 0 ? 0 : g16(tail + end + 10), dir = end < 0 ? 0 : g32(tail + end + 16);
    free(tail);
    if (end < 0 || fseek(f, (long)dir, SEEK_SET)) return -1;
    int n = 0;
    for (uint32_t i = 0; i < count; i++) {
        char name[512];
        if (fread(h, 1, 46, f) != 46 || g32(h) != 0x02014b50u) return -1;
        const uint32_t ln = g16(h + 28), skip = g16(h + 30) + g16(h + 32);
        const size_t keep = ln < sizeof name - 1 ? ln : sizeof name - 1;
        if (fread(name, 1, keep, f) != keep || fseek(f, (long)(ln - keep + skip), SEEK_CUR)) return -1;
        name[keep] = 0;
        entry x = {.at = g32(h + 42), .packed = g32(h + 20), .size = g32(h + 24), .crc = g32(h + 16), .how = (uint16_t)g16(h + 10)};
        if (g16(h + 8) & 1) continue;   /* locked with a password */
        if (ends(name, ".pk3")) *inner = x;
        if (!ends(name, ".kvx") || n >= max) continue;
        const char *b = strrchr(name, '/');
        b = b ? b + 1 : name;
        const size_t len = strlen(b) - 4;
        if (len >= sizeof x.tag) continue;
        for (size_t k = 0; k < len; k++) x.tag[k] = (char)toupper((unsigned char)b[k]);
        e[n++] = x;
    }
    return n;
}
static bool unpack(FILE *f, const entry *e, FILE *to, uint8_t *mem) {
    uint8_t h[30];
    if (fseek(f, (long)e->at, SEEK_SET) || fread(h, 1, 30, f) != 30 || g32(h) != 0x04034b50u || fseek(f, (long)(g16(h + 26) + g16(h + 28)), SEEK_CUR)) return false;
    unz *u = calloc(1, sizeof *u);
    if (!u) return false;
    u->f = f, u->left = e->packed, u->want = e->size, u->crc = 0xffffffffu, u->to = to, u->mem = mem;
    bool ok = e->how == 8 || e->how == 0;
    if (e->how == 8) ok = inflate_all(u);
    else if (ok)
        for (uint32_t i = 0; i < e->size && !u->bad; i++) put(u, (uint8_t)byte_in(u));
    flush(u, u->wat & 32767);
    ok = ok && !u->bad && u->wat == e->size && ~u->crc == e->crc;
    free(u);
    return ok;
}

/* ---- the models: Ken Silverman's KVX, made into 48 x 48 x 14 cells. The same sums as misc/fr0g/ar/voxel_pack.py, down to the last bit ---- */
enum { N = 48, D = 14, CELLS = N * N * D };
typedef struct { bool on; double scale, px, pz, foot; } fixing;
typedef struct { int a, b; } span;
static span bounds(int a, int count, int sz, double f, const double *pivot, const double *anchor) {
    const double lo = (anchor ? *anchor : sz / 2.) + (a - (pivot ? *pivot : count / 2.)) * f;
    if (lo + f <= 0 || lo >= sz) return (span){0, 0};
    int first = (int)rint(lo), last = (int)rint(lo + f);
    first = first < 0 ? 0 : first > sz - 1 ? sz - 1 : first, last = last > sz ? sz : last;
    return (span){first, last > first + 1 ? last : first + 1};
}
static const char *model(const uint8_t *d, uint32_t len, int turn, const fixing *fix, uint32_t *pal, uint8_t *vol) {
    static const char *const BAD = "a model in it is damaged";
    if (len < 802) return BAD;
    const uint32_t nb = g32(d), nx = g32(d + 4), ny = g32(d + 8), nz = g32(d + 12);
    if (!nx || nx > 512 || !ny || ny > 512 || !nz || nz > 256 || (uint64_t)nx * ny * nz > MAX_FILE) return BAD;
    const uint32_t xs = (nx + 1) * 4, hdr = xs + nx * (ny + 1) * 2;
    if (nb < hdr + 24 || nb > len - 772) return BAD;
#define OFF(i) g32(d + 28 + 4 * (i))
    if (OFF(0) != hdr || OFF(nx) != nb - 24) return BAD;
    const uint32_t w = turn & 1 ? ny : nx, dd = turn & 1 ? nx : ny;
    double scale = 48. / w < 48. / nz ? 48. / w : 48. / nz;
    if (fix->on) scale = fix->scale;
    span *sx = malloc((w + dd + nz) * sizeof *sx), *sy = sx + w, *sz = sy + dd;
    int32_t *col = malloc(CELLS * sizeof *col);
    if (!sx || !col) return free(sx), free(col), "out of memory";
    for (int i = 0; i < CELLS; i++) col[i] = -1;
    for (uint32_t i = 0; i < w; i++) sx[i] = bounds((int)i, (int)w, N, scale, fix->on ? &fix->px : NULL, NULL);
    for (uint32_t i = 0; i < dd; i++) sy[i] = bounds((int)i, (int)dd, D, 14. / dd, NULL, NULL);
    for (uint32_t i = 0; i < nz; i++) sz[i] = bounds((int)i, (int)nz, N, scale, fix->on ? &fix->pz : NULL, fix->on ? &fix->foot : NULL);
    const char *bad = NULL;
    for (uint32_t x = 0; x < nx && !bad; x++) {
        const uint8_t *row = d + 28 + xs + x * (ny + 1) * 2;
        if (g16(row) || OFF(x) > nb || g16(row + 2 * ny) + OFF(x) != OFF(x + 1)) { bad = BAD; break; }
        for (uint32_t y = 0; y < ny && !bad; y++) {
            uint32_t at = 28 + OFF(x) + g16(row + 2 * y), prev = 0;
            const uint32_t end = 28 + OFF(x) + g16(row + 2 * y + 2);
            if (at > end || end > nb + 4) { bad = BAD; break; }
            const uint32_t a = turn == 1 ? ny - 1 - y : x, b = turn == 1 ? x : y;
            while (at < end) {
                if (at + 3 > end) { bad = BAD; break; }
                const uint32_t top = d[at], n = d[at + 1], flags = d[at + 2];
                at += 3;
                if (!n || prev > top || top + n > nz || at + n > end) { bad = BAD; break; }
                for (uint32_t z = flags & 16 || !prev ? top : prev; z < top + n; z++) {   /* cells between two slabs have no picture of their own */
                    const int32_t val = d[at + (z > top ? z - top : 0)] + (int32_t)b * 256;
                    for (int l = sy[b].a; l < sy[b].b; l++)
                        for (int j = sz[z].a; j < sz[z].b; j++)
                            for (int i = sx[a].a; i < sx[a].b; i++) {
                                int32_t *q = &col[l * N * N + j * N + i];
                                if (val > *q) *q = val;
                            }
                }
                prev = top + n, at += n;
            }
        }
    }
#undef OFF
    free(sx);
    /* the 223 colours used most; the game keeps the rest of the table for itself */
    uint32_t count[256] = {0};
    int seen[256], ns = 0, used[256];
    for (int i = 0; i < CELLS && !bad; i++)
        if (col[i] >= 0 && !count[col[i] & 255]++) seen[ns++] = col[i] & 255;
    if (!bad && !ns) bad = "a model in it is empty";
    if (!bad) {
        for (int i = 0; i < ns; i++) {   /* most first, and those used equally often in the order they came */
            int j = i;
            for (; j && count[used[j - 1]] < count[seen[i]]; j--) used[j] = used[j - 1];
            used[j] = seen[i];
        }
        const int keep = ns < 223 ? ns : 223;
        const uint8_t *raw = d + len - 768;
        uint8_t lut[256] = {0};
        int rgb[256][3];
        for (int i = 0; i < 768; i++) rgb[i / 3][i % 3] = raw[i] * 4 > 255 ? 255 : raw[i] * 4;
        memset(pal, 0, 1024);
        for (int i = 0; i < keep; i++)
            lut[used[i]] = (uint8_t)(i + 1), pal[i + 1] = 0xff000000u | (uint32_t)rgb[used[i]][0] << 16 | (uint32_t)rgb[used[i]][1] << 8 | (uint32_t)rgb[used[i]][2];
        for (int i = keep; i < ns; i++) {
            int best = 0, bd = 1 << 30;
            for (int j = 0; j < keep; j++) {
                int s = 0;
                for (int k = 0; k < 3; k++) s += (rgb[used[j]][k] - rgb[used[i]][k]) * (rgb[used[j]][k] - rgb[used[i]][k]);
                if (s < bd) bd = s, best = j;
            }
            lut[used[i]] = (uint8_t)(best + 1);
        }
        for (int i = 0; i < CELLS; i++) vol[i] = col[i] < 0 ? 0 : lut[col[i] & 255];
    }
    free(col);
    return bad;
}

/* who is who: ar_cast.h's numbers, and Doom's names for their pictures. 0..3 walk, 4 hurt, 5..7 attack, 8..9 more walking, 10..12 dying. '-' = none */
static const struct { uint8_t id; char name[5]; const char *pose; } CAST[] = {
    {1, "HEAD", "A---EBCD--FGH"},    {4, "SPOS", "ABCDGEFE--HIJ"},    {5, "POSS", "ABCDGEFE--HIJ"},    {6, "TROO", "ABCDHEFG--IJK"},
    {7, "SPID", "ABCDIAGHEFJKL"},    {8, "CPOS", "ABCDGEFE--HIJ"},    {9, "BOS2", "ABCDHEFG--IJK"},    {10, "BOSS", "ABCDHEFG--IJK"},
    {11, "SARG", "ABCDHEFG--IJK"},   {13, "BSPI", "ABCDIAGHEFJKL"},   {14, "SKEL", "ABCDLGHIEFMNOJK"}, {15, "FATT", "ABCDJGHIEFKLM"},
    {16, "VILE", "ABCDQGHOEFRSTIJKLMN"}, {17, "CYBR", "ABCDGEFE--HIJ"}, {18, "SSWV", "ABCDHEFG--IJK"}};
static const char *const ITEM[13] = {"SHOTA", "MGUNA", "LAUNA", "SGN2A", "PLASA", NULL, NULL, "BFUGA", "CSAWA", "BKEYA", "PSTRA", "CLIPA", "MISLA"};
enum { KINDS = sizeof CAST / sizeof *CAST, POSES = 19 };
static uint32_t sum_on(uint32_t h, const uint8_t *p, size_t n) {
    while (n--) h = (h ^ *p++) * 16777619u;
    return h;
}
static const char *convert(FILE *z, FILE *o, volatile int *percent) {
    entry *e = calloc(2048, sizeof *e), inner = {.size = 0};
    uint8_t *vol = malloc(CELLS);
    const int n = e && vol ? list(z, e, 2048, &inner) : -1;
    uint32_t head[3] = {0, 0, 2166136261u}, pal[256];
    const char *bad = !e || !vol ? "out of memory" : n <= 0 ? "it is not Voxel Doom" : fwrite(head, 4, 3, o) != 3 ? "the card is full" : NULL;
    int total = 0, done = 0;
    for (int k = 0; k < KINDS; k++) total += (int)strlen(CAST[k].pose);
    total += 13;
    for (int k = 0; k <= KINDS && !bad; k++) {
        const bool items = k == KINDS;
        const int id = items ? 19 : CAST[k].id, np = items ? 13 : (int)strlen(CAST[k].pose);
        uint8_t *data[POSES] = {0};
        uint32_t len[POSES] = {0};
        double width = 0, tall = 0;
        for (int i = 0; i < np && !bad; i++) {
            char tag[8] = "";
            if (items) { if (ITEM[i]) snprintf(tag, sizeof tag, "%s", ITEM[i]); }
            else if (CAST[k].pose[i] != '-') snprintf(tag, sizeof tag, "%s%c", CAST[k].name, CAST[k].pose[i]);
            if (!tag[0]) continue;
            int at = -1;
            for (int j = 0; j < n; j++) if (!strcmp(e[j].tag, tag)) at = j;   /* the last one of a name counts, as in GZDoom */
            if (at < 0) { bad = "a model is missing: use version 2.4"; break; }
            if (e[at].size < 802 || e[at].size > MAX_FILE) { bad = "a model in it is damaged"; break; }
            data[i] = malloc(len[i] = e[at].size);
            if (!data[i]) bad = "out of memory";
            else if (!unpack(z, &e[at], NULL, data[i])) bad = "the download is damaged";
            else {
                const double x = (int32_t)g32(data[i] + 4), a = (int32_t)g32(data[i] + 16) / 256., h = (int32_t)g32(data[i] + 12), m = (x - a > a ? x - a : a) * 2;
                width = m > width ? m : width, tall = h > tall ? h : tall;
            }
        }
        const double side = width > tall ? width : tall;
        const bool middle = id == 7 || id == 13 || id <= 3;   /* those that float and the wide ones stay centred, the rest keep their feet in one place */
        for (int i = 0; i < np; i++) {
            if (data[i] && !bad) {
                const fixing fix = {!items, 48 / side, (int32_t)g32(data[i] + 16) / 256., middle ? (int32_t)g32(data[i] + 12) / 2. : (int32_t)g32(data[i] + 12), middle ? 24 : 47};
                const uint8_t mark[2] = {(uint8_t)id, (uint8_t)i};
                bad = model(data[i], len[i], items && (i == 8 || i == 12) ? 1 : 0, &fix, pal, vol);
                if (!bad && (fwrite(mark, 1, 2, o) != 2 || fwrite(pal, 1, 1024, o) != 1024 || fwrite(vol, 1, CELLS, o) != CELLS)) bad = "the card is full";
                head[1]++, head[2] = sum_on(sum_on(sum_on(head[2], mark, 2), (uint8_t *)pal, 1024), vol, CELLS);
            }
            free(data[i]);
            *percent = 10 + ++done * 89 / total;
        }
    }
    memcpy(head, "FRV2", 4);
    if (!bad && (fseek(o, 0, SEEK_SET) || fwrite(head, 4, 3, o) != 3)) bad = "the card is full";
    free(e), free(vol);
    return bad;
}
bool ai_find(const char *dir, char *path, size_t n) {
    DIR *d = opendir(dir);
    bool found = false;
    for (struct dirent *e; d && !found && (e = readdir(d));) {
        char low[256];
        size_t i = 0;
        for (; e->d_name[i] && i < sizeof low - 1; i++) low[i] = (char)tolower((unsigned char)e->d_name[i]);
        low[i] = 0;
        if (low[0] == '.' || !strstr(low, "voxel") || !(ends(low, ".pk3") || ends(low, ".zip"))) continue;   /* ._names are leavings of a Mac */
        found = snprintf(path, n, "%s/%s", dir, e->d_name) < (int)n;
    }
    if (d) closedir(d);
    return found;
}
const char *ai_import(const char *src, const char *out, volatile int *percent) {
    char tmp[300], inside[300];
    snprintf(tmp, sizeof tmp, "%s.part", out), snprintf(inside, sizeof inside, "%s.pk3.part", out);
    *percent = 0;
    crc_init();
    FILE *z = fopen(src, "rb"), *o = NULL;
    if (!z) return "the file is not readable";
    const char *bad = NULL;
    entry *none = calloc(1, sizeof *none), inner = {.size = 0};
    const int n = none ? list(z, none, 1, &inner) : -1;
    free(none);
    if (n < 0) bad = "the download is not whole";
    else if (!n && inner.size) {   /* the .pk3 is in a .zip: take it out first */
        FILE *p = fopen(inside, "w+b");
        if (!p) bad = "the card is full or locked";
        else if (!unpack(z, &inner, p, NULL)) bad = ferror(p) ? "the card is full" : "the download is damaged";
        fclose(z), z = p;
    }
    *percent = 10;
    if (!bad && !(o = fopen(tmp, "w+b"))) bad = "the card is full or locked";
    if (!bad) bad = convert(z, o, percent);
    if (o && (fflush(o) || fsync(fileno(o))) && !bad) bad = "the card is full";
    if (o && fclose(o) && !bad) bad = "the card is full";
    if (z) fclose(z);
    remove(inside);
    if (!bad && rename(tmp, out)) bad = "the card is full or locked";
    if (bad) remove(tmp);
    else *percent = 100;
    return bad;
}
