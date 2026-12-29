/* the other half of ar_vox.inc: from where he is seen, bending his pictures to it, and burning them */
static float vox_ox, vox_oy;
static struct { ar_lens l; bool on; float fx, fy, cx, cy, t[258]; } vox_glass;   /* the lens, by the cosine of the angle: no arc tangents for a thousand corners */
enum { GLASS_N = 256 };
static void vox_lens(const ar_lens *l) {
    if (vox_glass.on && !memcmp(l, &vox_glass.l, sizeof *l)) return;
    static const ar_se3 HERE = {{1, 0, 0, 0, 1, 0, 0, 0, 1}, {0, 0, 0}};
    float u0 = l->cx, v0 = l->cy, u, v;
    vox_glass.l = *l, vox_glass.on = true, vox_glass.fx = l->fx, vox_glass.fy = l->fy, vox_glass.cx = u0, vox_glass.cy = v0;
    for (int i = 0; i <= GLASS_N + 1; i++) {   /* cosine .13 (82 degrees) to 1: how far from the middle, over the sine */
        const float c = fminf(.99999f, .13f + .87f * (float)i / GLASS_N), s = sqrtf(1 - c * c), X[3] = {s, 0, c};
        vox_glass.t[i] = ar_project(l, &HERE, X, &u, &v) ? (u - u0) / (l->fx * s) : 1;
    }
}
static void vox_dress(const ar_game *g, int i) {   /* is there a body for him? Only while nobody is looking: he never changes before your eyes */
    const ag_monster *m = &g->m[i];
    struct vox_view *q = &VIEW[i];
    vox_first = g->m;
    /* fr0g, 29 Dec: "anything that's on a wall should be a sprite with some depth aligned to the wall". Bodies are for doorways, gaps and the boss: what you can pass through or fly round */
    const bool body = m->through || m->turns || m->spot == 5;
    const char *who = body && is_card(m) && models[m->actor][0] ? vox_plays(m->actor) : NULL;
    if (q->w && who && !memcmp(q->w->h.who, who, 4)) return;
    if (m->vis > 0 && !q->w) return;
    const int n = atomic_load_explicit(&vox_n, memory_order_acquire);
    q->w = NULL, q->known = false;
    for (int k = 0; k < n && who; k++) if (!memcmp(VOX[k].h.who, who, 4)) q->w = &VOX[k];
    if (!q->w) return;
    q->cell = models[m->actor][0]->k * m->tall;
    q->out = m->turns || m->through ? 0 : fminf(.6f * q->w->h.back * q->cell, VOX_WALL * g->unit) + .01f * g->unit;
}
static int vox_near(int was, float v, int n) {   /* v: in steps. The nearest, but the one there was for a little longer */
    if (was >= 0 && fabsf(v - (float)was) < VOX_STEP) return was;
    const int k = (int)floorf(v + .5f);
    return k < 0 ? 0 : k >= n ? n - 1 : k;
}
/* From where do you see him? Which picture that is, and where its plane stands. X: where he stands (where()). near: the plane on the screen, for whoever asks in squares. 0: he is a sprite.
 * -1: not to be seen from there */
static int vox_look(const ar_game *g, const ar_se3 *pose, const float X[3], const ag_monster *m, ad_flat *near) {
    const int i = (int)(m - g->m);
    struct vox_view *q = &VIEW[i];
    if (vox_first != g->m || !q->w) return 0;
    const vox_head *h = &q->w->h;
    const vx_frame *s0 = models[m->actor][0];
    q->cell = s0->k * m->tall;
    float o[3], c[3], ex = 0, ey = 0, ez = 0;
    side_of(g, m, o), eye_at(pose, c);
    for (int k = 0; k < 3; k++) { const float e = c[k] - X[k]; ex += e * m->side[k], ey += e * g->up[k], ez += e * o[k]; }
    if (!m->turns && ez + q->out < .02f * g->unit) return -1;   /* behind his wall */
    const float ground = (1 - s0->by - s0->k * (float)s0->h) * m->tall, C = 1 / q->cell, far_ = fmaxf(hypotf(ex, ez) * C, 1), high = (ey - ground) * C;
    const float a = atan2f(ex, ez), v = (high - h->tall * .5f) / far_;
    int up = 0;
    while (up < h->ups - 2 && v > h->up[up + 1]) up++;
    q->yaw = vox_near(q->known ? q->yaw : -1, (a - h->yaw0) / h->step, h->yaws);
    q->up = vox_near(q->known ? q->up : -1, (float)up + (v - h->up[up]) / (h->up[up + 1] - h->up[up]), h->ups);
    const float big = 2 * g->lens.fx / (far_ * (float)h->res);   /* screen pixels to one of his */
    q->half = m->turns || big < (q->known && q->half ? 1.5f : 1.35f), q->known = true;   /* the big ones under the box: half the pixels is still one for each of Doom's, and a fight with them has no time to spare */
    const float A = h->yaw0 + h->step * (float)q->yaw, ca = cosf(A), sa = sinf(A), out = (float)q->w->pic[q->yaw * h->ups + q->up].out / 256;
    q->eye[0] = (ez * ca + ex * sa) * C, q->eye[1] = high;
    for (int k = 0; k < 3; k++) q->R[k] = m->side[k] * ca - o[k] * sa, q->O[k] = o[k] * ca + m->side[k] * sa;
    for (int k = 0; k < 3; k++) {
        const float *R = pose->R + 3 * k;
        q->P[k] = X[k] + q->O[k] * out * q->cell;
        q->at[k] = R[0] * X[0] + R[1] * X[1] + R[2] * X[2] + pose->t[k];
        q->r[k] = (R[0] * q->R[0] + R[1] * q->R[1] + R[2] * q->R[2]) * q->cell, q->u[k] = (R[0] * g->up[0] + R[1] * g->up[1] + R[2] * g->up[2]) * q->cell, q->o[k] = (R[0] * q->O[0] + R[1] * q->O[1] + R[2] * q->O[2]) * q->cell;
    }
    vox_lens(&g->lens), vox_ox = g->ox, vox_oy = g->oy;
    for (int k = 0; k < VOX_SLOTS; k++) if (VSLOT[k].owner == i + 1) VSLOT[k].bent = false;
    *near = ad_place_flat(&g->lens, g->ox, g->oy, pose, q->P, q->R, g->up, m->tall);
    return 1;
}
/* his picture, slot: which of his poses (as in models). NULL: he has none like that */
static const vx_frame *vox_frame(const ag_monster *m, int slot, uint32_t ms) {
    const int i = vox_index(m);
    if (!vox_seen(m)) return NULL;
    const struct vox_view *q = &VIEW[i];
    const vox_head *h = &q->w->h;
    const vx_frame *s = models[m->actor][slot] ? models[m->actor][slot] : models[m->actor][0];
    const char c = DM[m->actor == A_SPIDER ? dm_boss : m->actor].seq[slot];
    int f = 0;
    while (f < h->frames && h->letter[f] != c) f++;
    if (f == h->frames) f = 0;
    const int32_t key = (int32_t)(q->w - VOX) << 20 | (((f * h->yaws + q->yaw) * h->ups + q->up) << 1 | q->half);
    vox_slot *t = NULL, *old = &VSLOT[0];
    for (int k = 0; k < VOX_SLOTS && !t; k++) {
        if (VSLOT[k].owner == i + 1) t = &VSLOT[k];
        else if (ms - VSLOT[k].used > ms - old->used || !VSLOT[k].owner) old = &VSLOT[k];
    }
    if (!t) t = old;
    if (t->owner != i + 1 && t->owner && t->used == ms) return NULL;   /* ten of them at once: the others are sprites */
    if (t->owner == i + 1 && t->key == key && t->slot == slot) return t->used = ms, &t->f;
    const vox_pic *p = &q->w->pic[(f * h->yaws + q->yaw) * h->ups + q->up];
    const uint32_t n = (uint32_t)((p->w / CM_G + 1) * (p->h / CM_G + 1)), z = q->half ? 2 : 1;
    t->owner = 0;
    if (!vox_unpack(q->w->b + ((q->half ? p->half : p->at) - q->w->from), q->half ? p->half_size : p->size, t->room, n + (uint32_t)p->w * (uint32_t)p->h / (z * z))) return NULL;
    t->owner = i + 1, t->key = key, t->slot = slot, t->used = ms, t->pic = p, t->bent = false;
    vx_frame *v = &t->f;
    v->w = p->w / (int)z, v->h = p->h / (int)z, v->ix = t->room + n, v->rim = NULL, v->pal = h->pal, v->vox = t, v->cell = (uint8_t)(CM_G / z);
    const float foot = s->by + s->k * (float)s->h, k = models[m->actor][0]->k / (float)h->res;   /* Doom hangs some of his poses a pixel higher or lower: so do we */
    v->k = k * (float)z, v->bx = .5f - k * (float)p->ox, v->by = foot - k * (float)p->oy;
    t->lift = (1 - foot) / models[m->actor][0]->k;
    t->mesh.nx = p->w / CM_G, t->mesh.ny = p->h / CM_G;
    cd_mesh_full(&t->mesh, v->w, v->h, v->ix);
    for (int y = 0; y < 48; y++) {
        const int b = (int)floorf((((float)y + .5f) / 48 - v->by) / v->k);
        for (int x = 0; x < 48; x++) {
            const int a = (int)floorf((((float)x + .5f) / 48 - v->bx) / v->k);
            v->px[y * 48 + x] = a < 0 || b < 0 || a >= v->w || b >= v->h ? 0 : v->ix[b * v->w + a];
        }
    }
    return v;
}
/* where every corner of his picture is on the screen: the place in the room it was seen at when it was made, seen from where you are now */
static const cd_mesh *vox_bend(vox_slot *t) {
    const struct vox_view *q = t->owner ? &VIEW[t->owner - 1] : NULL;
    if (!q || !q->w || !q->known) return NULL;
    if (t->bent) return &t->mesh;
    const vox_head *h = &q->w->h;
    const vox_pic *p = t->pic;
    const int nx = t->mesh.nx, ny = t->mesh.ny;
    const int8_t *d = (const int8_t *)t->room;
    const float zp = (float)p->out / 256, ev = h->tall * .5f + h->up[q->up] * h->far_, one = 1 / (float)h->res, over = 1 / (h->far_ - zp);
    int most = -127;
    for (int k = 0; k < (nx + 1) * (ny + 1); k++) most = d[k] > most ? d[k] : most;
    /* right in front of him he gets flatter, so that you never end up inside */
    const float front = zp + (float)most * .5f, flat = front > .42f * q->eye[0] ? fmaxf(0, .42f * q->eye[0]) / front : 1;
    for (int j = 0; j <= ny; j++) {
        const float V = (float)(p->oy - j * CM_G) * one;
        float *restrict X = t->mesh.x[j], *restrict Y = t->mesh.y[j];
        for (int i = 0; i <= nx; i++, d++) {
            const float Z = zp + (float)*d * .5f, k = (h->far_ - Z) * over, a = (float)(i * CM_G - p->ox) * one * k, b = ev + (V - ev) * k + t->lift, z = Z * flat;
            const float x = q->at[0] + q->r[0] * a + q->u[0] * b + q->o[0] * z, y = q->at[1] + q->r[1] * a + q->u[1] * b + q->o[1] * z, w = q->at[2] + q->r[2] * a + q->u[2] * b + q->o[2] * z;
            const float n = 1 / sqrtf(x * x + y * y + w * w + 1e-12f), c = (fminf(1, fmaxf(.13f, w * n)) - .13f) * (GLASS_N / .87f);
            const int e = (int)c;
            const float s = (vox_glass.t[e] + (vox_glass.t[e + 1] - vox_glass.t[e]) * (c - (float)e)) * n;
            X[i] = 2 * (vox_glass.fx * x * s + vox_glass.cx + vox_ox), Y[i] = 2 * (vox_glass.fy * y * s + vox_glass.cy + vox_oy);
        }
    }
    t->bent = true;
    return &t->mesh;
}
/* which place on his square is that on the plane, and back */
static bool vox_at(const vx_frame *v, float x, float y, float *u, float *w) {
    const cd_mesh *q = vox_bend(v->vox);
    float a, b;
    if (!q || !cd_mesh_at(q, 2 * x + 1, 2 * y + 1, &a, &b)) return false;
    const float k = v->k * (float)v->cell / CM_G;
    return *u = v->bx + k * a, *w = v->by + k * b, true;
}
static bool vox_to(const ag_monster *m, uint32_t ms, float u, float w, float *x, float *y) {
    const vx_frame *v = vx_select(m, ms);
    const cd_mesh *q = v && v->vox ? vox_bend(v->vox) : NULL;
    if (!q) return false;
    const float k = 1 / (v->k * (float)v->cell / CM_G);
    cd_mesh_to(q, (u - v->bx) * k, (w - v->by) * k, x, y);
    return *x *= .5f, *y *= .5f, true;
}
/* Burning, in lumps as big as his voxels: the fire eats Doom's own pixels, as it does with the sprites */
static uint8_t vox_ash[AG_CARDS][CM_W * CM_H];
static const vx_frame *vox_burn(const vx_frame *v, float t, float u, float w, int seed) {
    static vx_frame F[AG_CARDS];
    static int next;
    vx_frame *f = &F[next];
    uint8_t *to = vox_ash[next];
    next = (next + 1) % AG_CARDS;
    const int z = v->cell == CM_G ? 3 : 2, W = v->w, H = v->h;
    const float T = t * (1 + CHAR) - CHAR, ku = (u - v->bx) / (v->k * (float)W), kv = (w - v->by) / (v->k * (float)H);
    for (int y = 0; y < H; y += z)
        for (int x = 0; x < W; x += z) {
            const int x1 = x + z < W ? x + z : W, y1 = y + z < H ? y + z : H, m = (y + z / 2 < H ? y + z / 2 : y) * W + (x + z / 2 < W ? x + z / 2 : x);
            uint8_t any = v->ix[y * W + x] | v->ix[m] | v->ix[(y1 - 1) * W + x1 - 1] | v->ix[y * W + x1 - 1] | v->ix[(y1 - 1) * W + x];
            const float left = any ? burns_at(x / z, y / z, W / z, H / z, ku, kv, seed) - T : -1;
            const uint32_t r = fx_lump(x / z * 5 + 31, y / z * 5) > 150;
            for (int b = y; b < y1; b++) {
                const uint8_t *s = v->ix + b * W;
                uint8_t *o = to + b * W;
                if (left < 0) for (int a = x; a < x1; a++) o[a] = 0;
                else if (left >= CHAR) for (int a = x; a < x1; a++) o[a] = s[a];
                else for (int a = x; a < x1; a++) o[a] = s[a] ? burning(left, s[a], v->pal, r) : 0;
            }
        }
    *f = *v, f->ix = to;
    return f;
}
