/* Out of the Doom file on the player's card. The shareware has five of them; whoever isn't in it is played by another, and a Baron is the boss */
enum { DM_BURN_MS = 820, DM_BLOWN_MS = 480, DM_BOSS_MS = 2300, DM_FLASH_MS = 60 };
static bool dm_on;
static int dm_boss;           /* who plays the boss */
static struct { uint8_t top, low, tall; } dm_box[A_ITEMS];   /* the rows of 48 it stands in, and how many of Doom's pixels that is */
/* walk 0-3, hurt 4, attack 5-7, more walking 8-9, more attack 13-19. How it falls and lies there isn't needed: whoever dies here turns to ash */
static const struct { const char *who, *seq; } DM[A_ITEMS] = {
    [A_CACO] = {"HEAD", "A---EBCD"},       [A_SHOT] = {"SPOS", "ABCDGEFE"},          [A_ZOMBIE] = {"POSS", "ABCDGEFE"},       [A_IMP] = {"TROO", "ABCDHEFG"},
    [A_SOUL] = {"SKUL", "ABABECDC"},       [A_SPIDER] = {"SPID", "ABCDIAGHEF"},      [A_HEAVY] = {"CPOS", "ABCDGEFE"},        [A_KNIGHT] = {"BOS2", "ABCDHEFG"},
    [A_BARON] = {"BOSS", "ABCDHEFG"},      [A_DEMON] = {"SARG", "ABCDHEFG"},         [A_ARACH] = {"BSPI", "ABCDIAGHEF"},      [A_REVENANT] = {"SKEL", "ABCDLGHIEF---JK"},
    [A_MANCUBUS] = {"FATT", "ABCDJGHIEF"}, [A_VILE] = {"VILE", "ABCDQGHOEF---IJKLMN"}, [A_CYBER] = {"CYBR", "ABCDGEFE"},      [A_SS] = {"SSWV", "ABCDHEFG"}};
static uint32_t dm_burn_ms(const ag_monster *m) { return m->actor == A_SPIDER ? DM_BOSS_MS : m->gibbed ? DM_BLOWN_MS : DM_BURN_MS; }
static uint32_t dm_gone_ms(const ag_monster *m) { return DM_FLASH_MS + dm_burn_ms(m); }
static float dm_burnt(const ag_monster *m, uint32_t ms) {   /* he stands there white hot for a moment, and then he burns: 0 = whole .. 1 = gone */
    const int32_t t = (int32_t)(ms - m->dead_at - DM_FLASH_MS);
    return t <= 0 ? 0 : fminf(1, (float)t / (float)dm_burn_ms(m));
}
static vx_frame *dm_frame(const aw_pic *a, uint8_t *ix, float s, float feet, float row, const uint32_t *pal) {   /* s: rows of 48 to one of Doom's pixels; row: where his feet are. Takes ix */
    vx_frame *v = calloc(1, sizeof *v);
    uint8_t *rim = malloc((size_t)(a->w * a->h));
    if (!v || !rim) return free(v), free(rim), free(ix), NULL;
    *v = (vx_frame){.w = a->w, .h = a->h, .ix = ix, .rim = rim, .k = s / 48, .bx = .5f - (float)a->x * s / 48, .by = (row - ((float)a->y + feet) * s) / 48, .pal = pal};
    cd_rim(ix, a->w, a->h, 5, rim);
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 48; x++) {
            const int i = (int)floorf((((float)x + .5f) / 48 - v->bx) / v->k), j = (int)floorf((((float)y + .5f) / 48 - v->by) / v->k);
            v->px[y * 48 + x] = i < 0 || j < 0 || i >= a->w || j >= a->h ? 0 : ix[j * a->w + i];
        }
    return v;
}
/* its colours by number, once: this has to be quick, the goggles are starting up. Most pixels are the colour of the one before */
static uint8_t *dm_numbers(const aw_pic *a, const uint32_t *pal, int used) {
    uint8_t *ix = calloc((size_t)(a->w * a->h), 1);
    static struct { uint32_t c; uint8_t k; } know[1024];
    memset(know, 0, sizeof know);
    for (int q = 0; ix && q < a->w * a->h; q++) {
        const uint32_t c = a->px[q];
        if (!c) continue;
        const uint32_t h = (c * 2654435761u) >> 22;
        if (know[h].c != c) {
            int best = 1, far = 1 << 30;
            for (int z = 1; z < used && far; z++) {
                const int r = (int)(c >> 16 & 255) - (int)(pal[z] >> 16 & 255), g = (int)(c >> 8 & 255) - (int)(pal[z] >> 8 & 255), b = (int)(c & 255) - (int)(pal[z] & 255), d = r * r + g * g + b * b;
                if (d < far) far = d, best = z;
            }
            know[h].c = c, know[h].k = (uint8_t)best;
        }
        ix[q] = know[h].k;
    }
    return ix;
}
static void dm_clear_out(int id) {
    for (int k = 0; k < VX_FRAMES; k++)
        if (models[id][k]) free(models[id][k]->ix), free(models[id][k]->rim), free(models[id][k]), models[id][k] = NULL;
}
static bool dm_actor(aw_wads *w, int id, int as) {   /* as: whose pictures */
    enum { L = 26 };
    static aw_pic p[L];
    memset(p, 0, sizeof p);
    if (!DM[as].who || !aw_frame(w, DM[as].who, 'A', &p[0])) return false;
    dm_clear_out(id);   /* all of whoever was there before: two of his frames were left over once, and the boss flickered between two monsters */
    uint32_t *pal = dm_pal[id];
    memset(pal, 0, sizeof dm_pal[id]);
    int used = 1;
    float wide = 0, high = 0;
    const float feet = (float)(p[0].h - p[0].y);
    for (const char *c = DM[as].seq; *c; c++) {
        if (*c == '-') continue;
        aw_pic *a = &p[*c - 'A'];
        if (!a->px && !aw_frame(w, DM[as].who, *c, a)) continue;
        wide = fmaxf(wide, 2 * fmaxf((float)a->x, (float)(a->w - a->x))), high = fmaxf(high, (float)a->y + feet);
        for (int i = 0; i < a->w * a->h; i++) {
            int q = 1;
            if (!a->px[i]) continue;
            while (q < used && pal[q] != a->px[i]) q++;
            if (q == used && used < ASH_0) pal[used++] = a->px[i];
        }
    }
    const float s = 48 / fmaxf(wide, high), rows = (float)p[0].h * s;
    float row = 47.75f;                                   /* its feet */
    if (id == A_SPIDER) row = 2 + rows;                   /* the boss hangs right under his box */
    else if (id == A_CACO || id == A_SOUL) row = 24 + rows / 2;
    if (row > 47.75f) row = 47.75f;
    for (int i = 0; DM[as].seq[i] && i < VX_FRAMES; i++) {
        if (DM[as].seq[i] == '-' || !p[DM[as].seq[i] - 'A'].px) continue;
        const aw_pic *a = &p[DM[as].seq[i] - 'A'];
        uint8_t *ix = dm_numbers(a, pal, used);
        if (ix) models[id][i] = dm_frame(a, ix, s, feet, row, pal);
    }
    for (int i = 0; i < L; i++) free(p[i].px);
    if (!models[id][0]) return false;
    const int low = (int)row, top = (int)(row - rows);
    dm_box[id].low = (uint8_t)(low > 47 ? 47 : low), dm_box[id].top = (uint8_t)(top < 0 ? 0 : top), dm_box[id].tall = (uint8_t)(rows / s);
    return true;
}
/* The one under the box and the boss: he stands there and he aims, each from all eight sides. A Mancubus always has both his guns ready, that is what he looks like */
static void dm_blocks(aw_wads *w, int id, int as) {
    char pose[VX_POSES + 1] = {as == A_MANCUBUS ? DM[as].seq[5] : DM[as].seq[0], DM[as].seq[5], 0};
    int used = 1;
    while (used < ASH_0 && dm_pal[id][used]) used++;
    for (int k = 0; k < VX_POSES && (!k || pose[k] != pose[0]); k++) {
        free(vox[id][k].b), vox[id][k] = (vox_model){0};
        aw_pic a[8] = {{0}};
        vox_view v[8];
        uint8_t *ix[8] = {NULL};
        bool all = true;
        float wide = 1, low = 0;
        for (int q = 0; q < 8 && all; q++) {
            all = aw_frame_side(w, DM[as].who, pose[k], q + 1, &a[q]) && (ix[q] = dm_numbers(&a[q], dm_pal[id], used));
            if (all) wide = fmaxf(wide, 2 * fmaxf((float)a[q].x, (float)(a[q].w - a[q].x))), low += (float)(a[q].h - a[q].y) / 8;
        }
        for (int q = 0; q < 8 && all; q++) v[q] = (vox_view){a[q].w, a[q].h, a[q].x, a[q].y + (int)lrintf(low), ix[q]};
        const float unit = fmaxf((float)dm_box[id].tall / (VOX_N - 2), as == A_CYBER ? 0 : wide / (VOX_N + 4));   /* the same for both, or he would grow */
        static float same;
        if (!k) same = unit;
        if (all) vox_make(&vox[id][k], v, same, dm_pal[id]);
        for (int q = 0; q < 8; q++) free(a[q].px), free(ix[q]);
        if (!all) return;
    }
}
static int dm_monsters(aw_wads *w) {
    int n = 0;
    for (int id = 1; id < A_ITEMS; id++) n += dm_actor(w, id, id);
    if (!n) return 0;
    dm_boss = models[A_CYBER][0] ? A_CYBER : models[A_SPIDER][0] ? A_SPIDER : A_BARON;
    if (dm_boss != A_SPIDER) dm_actor(w, A_SPIDER, dm_boss);
    dm_blocks(w, A_SPIDER, dm_boss);
    const int big = models[A_MANCUBUS][0] ? A_MANCUBUS : A_BARON;
    dm_blocks(w, big, big);
    dm_on = true;
    return n;
}
/* somebody who isn't in this file sends the one who is most like him */
static void dm_cast(ag_monster *m) {
    static const uint8_t LIKE[A_ITEMS] = {[A_CACO] = A_IMP, [A_SOUL] = A_ZOMBIE, [A_HEAVY] = A_SHOT, [A_SS] = A_ZOMBIE, [A_KNIGHT] = A_BARON, [A_ARACH] = A_SHOT, [A_REVENANT] = A_IMP, [A_MANCUBUS] = A_BARON, [A_VILE] = A_BARON, [A_CYBER] = A_BARON,
        [A_SHOT] = A_ZOMBIE, [A_BARON] = A_IMP, [A_DEMON] = A_IMP, [A_IMP] = A_ZOMBIE, [A_ZOMBIE] = A_IMP};
    for (int k = 0; k < 4 && m->actor && !models[m->actor][0]; k++) m->actor = LIKE[m->actor];
    m->hp = full_hp(m);
}
/* does he keep clear of the sheets either side? y: from the floor, or from the middle of the sheets where there is none. cell: how big one of his 48 rows is; foot: where they stand */
static bool dm_clear(int id, float cell, float foot, float y, float side) {
    for (int f = 0; f < 5; f++)   /* as he stands there, or is hit. An arm thrown up for a moment is cut off at the sheet, that does no harm */
        for (int r = 0; models[id][f] && r < 48; r++) {
            if (fabsf(foot + ((float)(dm_box[id].low - r) + .5f) * cell - y) > .17f) continue;   /* not level with them */
            const uint8_t *q = models[id][f]->px + r * 48;
            for (int c = 0; c < 48; c++)
                if (q[c] && fabsf((float)c - 23.5f) * cell > side) return false;
        }
    return true;
}
static float dm_wide(int id) {   /* how wide he stands, in rows of his 48 */
    int lo = 48, hi = 0;
    for (int i = 0; models[id][0] && i < VX_P; i++)
        if (models[id][0]->px[i]) lo = i % 48 < lo ? i % 48 : lo, hi = i % 48 > hi ? i % 48 : hi;
    return hi < lo ? 1 : (float)(hi - lo + 1);
}
/* On the floor he is as big as a man in his doorway: a zombie is 1.40 m, a real door is two metres high and eighty centimetres wide. Under one sheet he only just reaches up to it, between two he
 * fits. What flies hangs under the sheet, or right between the two. "fit" in the room file says exactly how big and where, for this place and nobody else's.
 * Where there is only the marker to go by he goes where the one before him was, his head as far under it and his feet in the same place */
static void dm_place(ar_game *g, int i) {
    ag_monster *m = &g->m[i];
    const int id = m->actor;
    if (!id || !models[id][0]) return;
    const int t1 = dm_box[id].top, l1 = dm_box[id].low;
    float to, lift;
    if (m->spot == 5 || id == A_SPIDER) {   /* under the box: his head right below it */
        const bool him = id == A_SPIDER;
        const float h = m->fit[0] > 0 ? m->fit[0] * (him ? 1 : .86f) : him ? 1.3f : 1.12f;
        to = h * g->unit / (float)(l1 - t1 + 1);
        for (int k = 0; k < 3; k++) m->home[k] = g->sky.under[k] - g->up[k] * (to * (float)(48 - t1) + .01f * g->unit);   /* as high as can be: you go round him level with the box */
        ag_size(g, i, to * 48 / KIND[m->kind].tall / g->unit);
        m->dressed = (uint8_t)id;
        return;
    }
    if (m->fit[0] > 0) {   /* measured: so tall, his feet there, so far to the right */
        to = m->fit[0] * g->unit / (float)(l1 - t1 + 1);
        for (int k = 0; k < 3; k++) m->home[k] = m->side[k] * m->fit[2] * g->unit + g->up[k] * (m->fit[1] * g->unit - to * (float)(47 - l1));
        ag_size(g, i, to * 48 / KIND[m->kind].tall / g->unit);
        m->dressed = (uint8_t)id;
        return;
    }
    if (m->life > 0 || m->free > 0) {
        const float under = m->life - .18f;   /* half a sheet of paper, and a little */
        const bool fly = flies(id);
        const bool door = m->spot == 1 && m->through;
        float h = fly ? (m->spot == 3 ? 1.1f : id == A_CACO ? .75f : .50f) : fminf((float)dm_box[id].tall * (door ? 1.42f : 1.65f) / 55, door ? 1.55f : m->free > 0 ? 1.85f : under), foot = 0;
        if (!fly) h = fminf(h, (door ? 1.0f : 1.6f) / dm_wide(id) * (float)(l1 - t1 + 1));
        for (int k = 0; k < 40; k++, h *= .97f) {
            foot = m->life > 0 ? fly ? fmaxf(0, under - h) : 0 : -h / 2;
            if (m->free <= 0 || dm_clear(id, h / (float)(l1 - t1 + 1), foot, m->life > 0 ? m->life : 0, m->free * (m->spot == 3 ? .45f : .5f))) break;
        }
        if (m->spot == 3 && h < .85f) h = .95f, foot = -h - .17f;   /* the sheets hang too close together for a big one: then right below them */
        to = h * g->unit / (float)(l1 - t1 + 1), lift = foot * g->unit - to * (float)(47 - l1);
        for (int k = 0; k < 3; k++) m->home[k] = m->floor[k];
    } else {
        const int t0 = m->dressed ? dm_box[m->dressed].top : BODY[m->kind].top, l0 = m->dressed ? dm_box[m->dressed].low : BODY[m->kind].low;
        const float row = m->tall / 48;
        to = row * (float)(l0 - t0 + 1) / (float)(l1 - t1 + 1), lift = row * (float)(47 - l0) - to * (float)(47 - l1);
    }
    for (int k = 0; k < 3; k++) m->home[k] += g->up[k] * lift;
    ag_size(g, i, to * 48 / KIND[m->kind].tall / g->unit);
    m->dressed = (uint8_t)id;
}
