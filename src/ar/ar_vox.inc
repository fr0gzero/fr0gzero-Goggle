/* Monsters with depth, for the price of a sprite. Voxel Doom (Cheello's models, made for exactly these monsters) is far too much to draw here. But there are 400 MB nobody uses: so on a PC every
 * monster was looked at from every side and several heights, once (tool/mkvox.py), and all that is done in flight is to take the right picture. Two things make it look like a body and not
 * like a slide show. With every picture comes a coarse map of how far out he is at each place, and with that it is bent to where you really are, between two pictures too: his gun moves
 * against his chest, and he stays on his feet to the pixel. And every corner of that map goes through the real lens.
 * vox.bin lies beside the Doom file. Without it, or for a monster it hasn't got, or until it has been read, everything is as it was: sprites */
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#define VOX_WALL .15f          /* he stands so far out from his wall, metres, or less if he isn't that deep. Further out and he gets in front of his own sheets when you come from the side */
#define VOX_STEP .62f          /* the picture changes when it is this many steps off, not at a half: no flickering between two */
enum { VOX_WHO = 16, VOX_FRAMES = 12, VOX_UPS = 8, VOX_SLOTS = 10, VOX_GRID = (CM_N + 1) * (CM_N + 1), VOX_ROOM = VOX_GRID + CM_W * CM_H };
typedef struct { uint32_t at, size, half, half_size; int16_t w, h, ox, oy; int32_t out; uint32_t none; } vox_pic;   /* as it is in the file. ox, oy: the pixel where his axis meets the floor; out: how far out of that axis the picture lies, voxels * 256 */
typedef struct {               /* the same. Lengths in voxels, which are Doom's own pixels */
    char who[4];
    uint32_t pal[256];
    char letter[VOX_FRAMES];
    uint8_t frames, yaws, ups, res;   /* res: pixels to a voxel */
    float far_, tall, back, front, wide, yaw0, step, up[VOX_UPS];   /* far_: seen from so far away. back, front: how deep he is, from his axis */
    uint32_t table, first;
} vox_head;
typedef struct { vox_head h; vox_pic *pic; uint8_t *b; uint32_t from, size; } vox_who;
static vox_who VOX[VOX_WHO];
static atomic_int vox_n;       /* so many are ready to be used */
static char vox_said[96];
static atomic_int vox_done;
static struct { char path[128]; char want[VOX_WHO][4]; int n; } vox_ask;
/* bytes as they are, and copies of what was there before. False if anything about it is wrong: a card can have bad spots */
static bool vox_unpack(const uint8_t *s, uint32_t n, uint8_t *out, uint32_t want) {
    const uint8_t *const e = s + n;
    uint8_t *o = out, *const oe = out + want;
    while (s < e) {
        const uint32_t t = *s++;
        uint32_t l = t >> 4, m = t & 15;
        if (l == 15) for (uint32_t k = 255; k == 255; l += k) { if (s >= e) return false; k = *s++; }
        if (l > (uint32_t)(e - s) || l > (uint32_t)(oe - o)) return false;
        memcpy(o, s, l), o += l, s += l;
        if (s >= e) break;
        if (e - s < 2) return false;
        const uint32_t d = (uint32_t)s[0] | (uint32_t)s[1] << 8;
        s += 2;
        if (m == 15) for (uint32_t k = 255; k == 255; m += k) { if (s >= e) return false; k = *s++; }
        m += 4;
        if (!d || d > (uint32_t)(o - out) || m > (uint32_t)(oe - o)) return false;
        const uint8_t *f = o - d;
        if (d >= 8) for (; m >= 8; m -= 8, o += 8, f += 8) memcpy(o, f, 8);
        while (m--) *o++ = *f++;
    }
    return o == oe;
}
static bool vox_fair(const vox_who *w) {   /* nothing in the table points anywhere it shouldn't */
    const vox_head *h = &w->h;
    if (!h->frames || h->frames > VOX_FRAMES || !h->yaws || !h->ups || h->ups > VOX_UPS || !h->res || h->res > 8 || !(h->far_ > 1) || !(h->step > .01f)) return false;
    for (int i = 0; i < h->frames * h->yaws * h->ups; i++) {
        const vox_pic *p = &w->pic[i];
        if (p->w < CM_G || p->h < CM_G || p->w > CM_W || p->h > CM_H || p->w % CM_G || p->h % CM_G) return false;
        if (p->at < w->from || p->half < w->from || p->size > w->size || p->half_size > w->size || p->at - w->from > w->size - p->size || p->half - w->from > w->size - p->half_size) return false;
    }
    return true;
}
/* In its own time, behind everything else: a piece, a rest, a piece. A monster is there as soon as all of him is */
static void *vox_load(void *arg) {
    (void)arg;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    FILE *f = fopen(vox_ask.path, "rb");
    uint32_t id[4] = {0}, all = 0;
    static vox_head h[VOX_WHO];
    bool ok = f && fread(id, 4, 4, f) == 4 && !memcmp(id, "FRVX", 4) && id[1] == 1 && id[2] && id[2] <= VOX_WHO && fread(h, sizeof *h, id[2], f) == id[2];
    for (int k = 0; ok && k < vox_ask.n; k++)
        for (uint32_t i = 0; i < id[2]; i++) {
            const int n = atomic_load(&vox_n);
            if (memcmp(h[i].who, vox_ask.want[k], 4) || n >= VOX_WHO) continue;
            vox_who *w = &VOX[n];
            const uint32_t pics = (uint32_t)h[i].frames * h[i].yaws * h[i].ups;
            if (pics > 4000) break;
            *w = (vox_who){.h = h[i], .from = h[i].first, .size = (i + 1 < id[2] ? h[i + 1].first : id[3]) - h[i].first};
            bool good = w->size && w->size < 64u << 20 && (w->pic = malloc(pics * sizeof *w->pic)) && (w->b = malloc(w->size)) && !fseek(f, (long)h[i].table, SEEK_SET) && fread(w->pic, sizeof *w->pic, pics, f) == pics && !fseek(f, (long)h[i].first, SEEK_SET);
            for (uint32_t q = 0; good && q < w->size;) {
                const uint32_t m = w->size - q < 1u << 18 ? w->size - q : 1u << 18;
                good = fread(w->b + q, 1, m, f) == m, q += m;
                nanosleep(&(struct timespec){0, 500000}, NULL);
            }
            if (good && vox_fair(w)) all += w->size, atomic_store_explicit(&vox_n, n + 1, memory_order_release);
            else free(w->pic), free(w->b), memset(w, 0, sizeof *w);
            break;
        }
    if (f) fclose(f);
    clock_gettime(CLOCK_MONOTONIC, &b);
    if (f) snprintf(vox_said, sizeof vox_said, "monsters with depth: %d of them, %u MB, read in %.1f s", atomic_load(&vox_n), (unsigned)(all >> 20), (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9);
    atomic_store(&vox_done, 1);
    return NULL;
}
const char *ag_vox_said(void) {   /* once, when it is through; NULL otherwise, and when there is no pack */
    static bool told;
    if (told || !atomic_load(&vox_done)) return NULL;
    told = true;
    return vox_said[0] ? vox_said : NULL;
}
static const char *vox_plays(int id) { return DM[id == A_SPIDER ? dm_boss : id].who; }
void ag_vox_load(const ar_game *g, const char *path) {   /* after ag_doom_load and ag_looks. Only those who live here, the big ones first */
    if (!dm_on || vox_ask.n) return;
    snprintf(vox_ask.path, sizeof vox_ask.path, "%s", path);
    for (int i = -2; i < g->n; i++) {
        const int id = i == -2 ? A_SPIDER : i == -1 ? A_MANCUBUS : g->m[i].actor;
        const char *who = id ? vox_plays(id) : NULL;
        bool have = !who || vox_ask.n >= VOX_WHO;
        for (int k = 0; k < vox_ask.n && !have; k++) have = !memcmp(vox_ask.want[k], who, 4);
        if (!have) memcpy(vox_ask.want[vox_ask.n++], who, 4);
    }
    pthread_t t;
    if (!pthread_create(&t, NULL, vox_load, NULL)) pthread_detach(t);
}
/* ---- how each monster is seen at the moment ---- */
typedef struct vox_slot {      /* a picture, unpacked */
    vx_frame f;
    cd_mesh mesh;
    bool bent;                 /* the mesh is right for this picture and this moment */
    int32_t key;
    int owner, slot;
    uint32_t used;
    const vox_pic *pic;
    float lift;                /* his soles are so far above the lower edge of his square, voxels */
    uint8_t room[VOX_ROOM];    /* the map of depths, then the picture */
} vox_slot;
static vox_slot VSLOT[VOX_SLOTS];
static struct vox_view {
    const vox_who *w;          /* NULL = he is a sprite */
    bool known;                /* he has been seen from somewhere */
    int yaw, up, half;
    float cell, out;           /* room units to a voxel, and how far his axis is from the wall */
    float eye[2];              /* how far away you are, along the floor, and how high above his soles, voxels: in the picture's own direction */
    float at[3], r[3], u[3], o[3];   /* in the camera: his soles, a voxel to the right, up, and towards you */
    float P[3], R[3], O[3];    /* in the room: the middle of the foot of his square, on the picture's own upright plane, and its axes */
} VIEW[AG_MAX];
static const ag_monster *vox_first;
static int vox_index(const ag_monster *m) { const ptrdiff_t i = vox_first ? m - vox_first : -1; return i < 0 || i >= AG_MAX ? -1 : (int)i; }
static const struct vox_view *vox_seen(const ag_monster *m) {
    const int i = vox_index(m);
    return i >= 0 && VIEW[i].w && VIEW[i].known ? &VIEW[i] : NULL;
}
static float vox_stands(const ar_game *g, int i) { return vox_first == g->m && VIEW[i].w ? VIEW[i].out : 0; }   /* out from the wall */
