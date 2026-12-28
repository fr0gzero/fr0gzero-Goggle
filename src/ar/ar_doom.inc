/* Doom's own monsters, out of the Doom file on the player's card. Every frame becomes a model: the sprite itself on a body of
 * cubes that bulges out a little. The shareware has five of them; the others then stay away, and a Baron is the boss */
enum { DM_DIE_MS = 145, DM_LIE_MS = 900, DM_BURN_MS = 1100, DM_FINE = 4 };
static bool dm_on;
static int dm_boss;           /* who plays the boss */
static struct { uint8_t top, low, tall; } dm_box[A_ITEMS];   /* the rows of 48 it stands in, and how many of Doom's pixels that is */
/* walk 0-3, hurt 4, attack 5-7, more walking 8-9, more attack 13-19; then how it dies, and how it is blown to bits */
static const struct { const char *who, *seq, *die, *gib; } DM[A_ITEMS] = {
    [A_CACO] = {"HEAD", "A---EBCD", "GHIJKL", ""},          [A_SHOT] = {"SPOS", "ABCDGEFE", "HIJKL", "MNOPQRSTU"},
    [A_ZOMBIE] = {"POSS", "ABCDGEFE", "HIJKL", "MNOPQRSTU"}, [A_IMP] = {"TROO", "ABCDHEFG", "IJKLM", "NOPQRSTU"},
    [A_SOUL] = {"SKUL", "ABABECDC", "FGHIJK", ""},
    [A_SPIDER] = {"SPID", "ABCDIAGHEF", "JKLMNOPQRS", ""},   [A_HEAVY] = {"CPOS", "ABCDGEFE", "HIJKLMN", "OPQRST"},
    [A_KNIGHT] = {"BOS2", "ABCDHEFG", "IJKLMNO", ""},        [A_BARON] = {"BOSS", "ABCDHEFG", "IJKLMNO", ""},
    [A_DEMON] = {"SARG", "ABCDHEFG", "IJKLMN", ""},          [A_ARACH] = {"BSPI", "ABCDIAGHEF", "JKLMNOP", ""},
    [A_REVENANT] = {"SKEL", "ABCDLGHIEF---JK", "LMNOPQ", ""}, [A_MANCUBUS] = {"FATT", "ABCDJGHIEF", "KLMNOPQRST", ""},
    [A_VILE] = {"VILE", "ABCDQGHOEF---IJKLMN", "QRSTUVWXYZ", ""}, [A_CYBER] = {"CYBR", "ABCDGEFE", "HIJKLMNOP", ""},
    [A_SS] = {"SSWV", "ABCDHEFG", "IJKLM", "NOPQRSTUV"}};
static uint32_t dm_dying(const ag_monster *m) {
    vx_frame **s = models[m->actor] + (m->gibbed && models[m->actor][VX_GIB] ? VX_GIB : VX_DIE);
    uint32_t n = 0;
    while (n < 10 && s[n]) n++;
    return n * DM_DIE_MS;
}
static uint32_t dm_gone_ms(const ag_monster *m) { return dm_dying(m) + (m->actor == A_SOUL ? 0 : DM_LIE_MS + DM_BURN_MS); }   /* a Lost Soul goes up in smoke, there is nothing to lie about */
static float dm_burnt(const ag_monster *m, uint32_t ms) {   /* it falls, lies there a while, and then glows away */
    const int32_t t = (int32_t)(ms - m->dead_at - dm_dying(m) - DM_LIE_MS);
    return t <= 0 || m->actor == A_SOUL ? 0 : fminf(1, (float)t / DM_BURN_MS);
}
static const vx_frame *dm_dead(const ag_monster *m, uint32_t ms) {
    vx_frame **s = models[m->actor] + (m->gibbed && models[m->actor][VX_GIB] ? VX_GIB : VX_DIE);
    int k = (int)fminf(9, (float)((ms - m->dead_at) / DM_DIE_MS));
    while (k > 0 && !s[k]) k--;
    return s[k] ? s[k] : models[m->actor][0];
}
static vx_frame *dm_frame(const aw_pic *a, const uint8_t *ix, float s, float floor_y, float floor_row, const uint32_t *pal, bool whole) {   /* s: fine pixels to one of Doom's */
    enum { F = 48 * DM_FINE };
    vx_frame *v = calloc(1, sizeof *v);
    if (!v || !(v->skin = calloc(F, F))) return free(v), NULL;
    memcpy(v->pal, pal, sizeof v->pal);
    for (int j = 0; j < F; j++) {
        const int y = (int)floorf(((float)j + .5f - floor_row) / s + floor_y) + a->y;
        if (y < 0 || y >= a->h) continue;
        for (int i = 0; i < F; i++) {
            const int x = (int)floorf(((float)i + .5f - F / 2) / s) + a->x;
            if (x >= 0 && x < a->w) v->skin[j * F + i] = ix[y * a->w + x];
        }
    }
    enum { n = 48, z = F / n };
    v->pic = (ad_art){n, v->px};
    for (int y = 0; y < n; y++)   /* the cubes under it: whatever there is most of */
        for (int x = 0; x < n; x++) {
            uint8_t many[256] = {0};
            int full = 0, top = 0;
            for (int j = 0; j < z; j++)
                for (int i = 0; i < z; i++) {
                    const uint8_t c = v->skin[(y * z + j) * F + x * z + i];
                    if (c && (full++, ++many[c] > many[top])) top = c;
                }
            v->px[y * n + x] = (uint8_t)(full * 5 >= z * z * 2 ? top : 0);
        }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            for (int j = y < 2 ? 0 : y - 2; j < n && j <= y + 2 && !v->close[y * n + x]; j++)
                for (int i = x < 2 ? 0 : x - 2; i < n && i <= x + 2; i++) v->close[y * n + x] |= v->px[j * n + i] != 0;
    if (!whole) return memset(v->lit, 14, sizeof v->lit), v;   /* only ever drawn as the picture */
    ad_make_body(&v->pic, pal, (float)n * .24f, v->dep, v->lit);
    ad_cubes(n, 14, v->dep, v->lit);
    for (int i = 0; i < n * n; i++) v->lit[i] = (uint8_t)(11 + (v->lit[i] - 10) / 4);   /* the shading is in the sprite already */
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
static bool dm_actor(aw_wads *w, int id, int as) {   /* as: whose pictures */
    enum { F = 48 * DM_FINE, L = 26 };
    static aw_pic p[L];
    const char *part[3] = {DM[as].seq, DM[as].die, DM[as].gib};
    memset(p, 0, sizeof p);
    if (!DM[as].who || !aw_frame(w, DM[as].who, 'A', &p[0])) return false;
    uint32_t pal[256] = {0};
    int used = 1;
    float wide = 0, high = 0;
    const float feet = (float)(p[0].h - p[0].y);
    for (int k = 0; k < 3; k++)
        for (const char *c = part[k]; *c; c++) {
            if (*c == '-') continue;
            aw_pic *a = &p[*c - 'A'];
            if (!a->px && !aw_frame(w, DM[as].who, *c, a)) continue;
            if (!k || as == A_SOUL) wide = fmaxf(wide, 2 * fmaxf((float)a->x, (float)(a->w - a->x))), high = fmaxf(high, (float)a->y + feet);
            for (int i = 0; i < a->w * a->h; i++) {
                int q = 1;
                if (!a->px[i]) continue;
                while (q < used && pal[q] != a->px[i]) q++;
                if (q == used && used < AD_GLOWS - 1) pal[used++] = a->px[i];
            }
        }
    static aw_pic side_[7][VX_TURNED];
    const bool round = id == A_SPIDER || id == A_MANCUBUS || id == A_KNIGHT || id == A_BARON || id == A_ARACH;
    memset(side_, 0, sizeof side_);
    for (int r = 0; r < 7 && round; r++)
        for (int k = 0; k < VX_TURNED && DM[as].seq[k]; k++) {
            aw_pic *a = &side_[r][k];
            if (DM[as].seq[k] == '-' || !aw_frame_side(w, DM[as].who, DM[as].seq[k], r + 2, a)) continue;
            wide = fmaxf(wide, 2 * fmaxf((float)a->x, (float)(a->w - a->x))), high = fmaxf(high, (float)a->y + feet);
        }
    const float s = (float)F / fmaxf(wide, high), rows = (float)(p[0].h) * s / DM_FINE;
    float row = 47.75f * DM_FINE;                                  /* its feet */
    if (id == A_SPIDER) row = (2 + rows) * DM_FINE;                 /* the boss hangs right under his cube */
    else if (id == A_CACO || id == A_SOUL) row = (24 + rows / 2) * DM_FINE;
    if (row > 47.75f * DM_FINE) row = 47.75f * DM_FINE;
    for (int k = 0; k < 3; k++)
        for (int i = 0; part[k][i]; i++) {
            const int slot = (k == 1 ? VX_DIE : k == 2 ? VX_GIB : 0) + i;
            if (part[k][i] == '-' || !p[part[k][i] - 'A'].px || slot >= VX_FRAMES) continue;
            const aw_pic *a = &p[part[k][i] - 'A'];
            uint8_t *ix = dm_numbers(a, pal, used);
            if (ix) models[id][slot] = dm_frame(a, ix, s, feet, row, pal, true);
            free(ix);
        }
    for (int r = 0; r < 7; r++)
        for (int k = 0; k < VX_TURNED; k++) {
            const aw_pic *a = &side_[r][k];
            if (!a->px) continue;
            uint8_t *ix = dm_numbers(a, pal, used);
            if (ix) turned[id][r][k] = dm_frame(a, ix, s, feet, row, pal, false);
            free(ix), free(side_[r][k].px);
        }
    for (int i = 0; i < L; i++) free(p[i].px);
    if (!models[id][0]) return false;
    const int low = (int)(row / DM_FINE), top = (int)(row / DM_FINE - rows);
    dm_box[id].low = (uint8_t)(low > 47 ? 47 : low), dm_box[id].top = (uint8_t)(top < 0 ? 0 : top), dm_box[id].tall = (uint8_t)(rows * DM_FINE / s);
    return true;
}
static int dm_monsters(aw_wads *w) {
    int n = 0;
    for (int id = 1; id < A_ITEMS; id++) n += dm_actor(w, id, id);
    if (!n) return 0;
    dm_boss = models[A_CYBER][0] ? A_CYBER : models[A_SPIDER][0] ? A_SPIDER : A_BARON;
    if (dm_boss != A_SPIDER) dm_actor(w, A_SPIDER, dm_boss);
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
/* On the floor he is as big as life: a zombie is 1.80 m. Under one sheet he only just reaches up to it, between two he fits. What flies hangs under the sheet, or right between the two.
 * Where there is only the marker to go by he goes where the one before him was, his head as far under it and his feet in the same place */
static void dm_place(ar_game *g, int i) {
    ag_monster *m = &g->m[i];
    const int id = m->actor;
    if (!id || !models[id][0]) return;
    const int t1 = dm_box[id].top, l1 = dm_box[id].low;
    float to, lift;
    if (m->spot == 5 || id == A_SPIDER) {   /* under the box: his head right below it, as big as life if there is room for that down to the floor */
        const float h = fminf((float)dm_box[id].tall * 1.8f / 55, id == A_SPIDER ? 1.95f : 1.75f);
        to = fminf(h * g->unit / (float)(l1 - t1 + 1), 2 * g->unit / dm_wide(id));
        for (int k = 0; k < 3; k++) m->home[k] = g->sky.under[k] - g->up[k] * to * (float)(48 - t1);
        ag_size(g, i, to * 48 / KIND[m->kind].tall / g->unit);
        m->dressed = (uint8_t)id;
        if (id == A_SPIDER) for (int k = 0; k < 3; k++) g->sky.hub[k] = g->sky.under[k] - g->up[k] * h * .5f * g->unit;
        return;
    }
    if (m->life > 0 || m->free > 0) {
        const float under = m->life - .18f;   /* half a sheet of paper, and a little */
        const bool fly = flies(id);
        const bool door = m->spot == 1 && m->through;   /* a real door is two metres high and eighty centimetres wide: he stands in it, with some room over his head */
        float h = fly ? (m->spot == 3 ? 1.6f : id == A_CACO ? .85f : .60f) : fminf((float)dm_box[id].tall * (door ? 1.5f : 1.8f) / 55, door ? 1.7f : m->free > 0 ? 2 : under), foot = 0;
        if (!fly) h = fminf(h, (door ? 1.05f : 1.7f) / dm_wide(id) * (float)(l1 - t1 + 1));
        for (int k = 0; k < 40; k++, h *= .97f) {
            foot = m->life > 0 ? fly ? fmaxf(0, under - h) : 0 : -h / 2;
            if (m->free <= 0 || dm_clear(id, h / (float)(l1 - t1 + 1), foot, m->life > 0 ? m->life : 0, m->free * (m->spot == 3 ? .45f : .5f))) break;
        }
        if (m->spot == 3 && h < .95f) h = 1.1f, foot = -h - .17f;   /* the sheets hang too close together for a big one: then right below them */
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
