#include "ar_tally.h"
#include "ar_cast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TIC = 35, STRIPS = AT_W / 2, NONE = -1000 };
enum { P_STATS, P_KILLS, P_MAP, P_SCORES, PAGES };
static const uint16_t STAY[PAGES] = {9 * TIC, 8 * TIC, 5 * TIC, 25 * TIC};   /* tics, once everything on it has been counted */
static aw_pic back, fin, kil, itm, sec, tim, par, pct, colon, enter, total, splat, here[2], num[10], level_[9], rank_[5], font[64], who_[AT_ACTORS], face[3];
static const char *const GUN[AT_GUNS] = {"SHOTGUN", "MINIGUN", "ROCKETS", "SUPER SG", "PLASMA", "LIGHTNING", "RAILGUN", "BFG", "CHAINSAW"};   /* as in ar_game.h */
static const char *score_file;
static at_line best[AT_BEST];
static int n_best, mine;               /* mine: this flight's place in there, or -1 */
static volatile bool ready;
static at_stats S;
static int lev, nxt, page, tic, held, kinds, order[AT_ACTORS];
static int c_kills, c_items, c_secret, c_time, c_par, stage;
static uint32_t from, seed = 1;
static uint32_t now_[AT_W * AT_H], old_[AT_W * AT_H];
static int drop[STRIPS];               /* how far down each strip has got; NONE: not melting */
static bool melting, bare, up, going, fast;   /* bare: melting over the live picture, there was no page before it */

static const struct { uint8_t id; const char *sprite, *name; } CAST[] = {
    {A_ZOMBIE, "POSS", "ZOMBIE"}, {A_SHOT, "SPOS", "SERGEANT"}, {A_HEAVY, "CPOS", "GUNNER"}, {A_SS, "SSWV", "TROOPER"}, {A_IMP, "TROO", "IMP"}, {A_DEMON, "SARG", "PINKY"},
    {A_SOUL, "SKUL", "LOST SOUL"}, {A_CACO, "HEAD", "CACO"}, {A_KNIGHT, "BOS2", "KNIGHT"}, {A_BARON, "BOSS", "BARON"}, {A_ARACH, "BSPI", "ARACH"}, {A_REVENANT, "SKEL", "REVENANT"},
    {A_MANCUBUS, "FATT", "MANCUBUS"}, {A_VILE, "VILE", "ARCHVILE"}, {A_CYBER, "CYBR", "CYBER"}, {A_SPIDER, "SPID", "BOSS"}};
static const char *name_of(int id) {
    for (unsigned i = 0; i < sizeof CAST / sizeof *CAST; i++) if (CAST[i].id == id) return CAST[i].name;
    return "";
}
static void rank_in(at_line l) {   /* the best first */
    int i = n_best < AT_BEST ? n_best++ : AT_BEST - 1;
    if (i == AT_BEST - 1 && n_best == AT_BEST && best[i].score >= l.score && (best[i].score || best[i].kills)) { mine = -1; return; }
    for (; i && best[i - 1].score < l.score; i--) best[i] = best[i - 1];
    best[i] = l, mine = i;
}
bool at_load(aw_wads *w, const char *scores, int boss) {
    char s[9];
    bool ok = aw_get(w, "WIMAP0", &back) && back.w == AT_W && back.h == AT_H && aw_get(w, "WIF", &fin) && aw_get(w, "WIOSTK", &kil) && aw_get(w, "WIOSTI", &itm) && aw_get(w, "WISCRT2", &sec) && aw_get(w, "WITIME", &tim) &&
              aw_get(w, "WIPAR", &par) && aw_get(w, "WIPCNT", &pct) && aw_get(w, "WICOLON", &colon) && aw_get(w, "WIENTER", &enter) && aw_get(w, "WIMSTT", &total) && aw_get(w, "WISPLAT", &splat) && aw_get(w, "WIURH0", &here[0]) && aw_get(w, "WIURH1", &here[1]);
    for (int i = 0; i < 10 && ok; i++) snprintf(s, sizeof s, "WINUM%d", i), ok = aw_get(w, s, &num[i]);
    for (int i = 0; i < 9 && ok; i++) snprintf(s, sizeof s, "WILV0%d", i), ok = aw_get(w, s, &level_[i]);
    static const char *const RANK[5] = {"M_JKILL", "M_ROUGH", "M_HURT", "M_ULTRA", "M_NMARE"}, *const FACE[3] = {"STFST01", "STFEVL0", "STFDEAD0"};
    for (int i = 0; i < 5 && ok; i++) ok = aw_get(w, RANK[i], &rank_[i]);
    for (int i = 0; i < 3 && ok; i++) ok = aw_get(w, FACE[i], &face[i]);
    for (int i = 0; i < 64; i++) snprintf(s, sizeof s, "STCFN%03d", i + 32), aw_get(w, s, &font[i]);
    for (unsigned i = 0; i < sizeof CAST / sizeof *CAST; i++) {
        const char *p = CAST[i].sprite;
        if (CAST[i].id == A_SPIDER) for (unsigned k = 0; k < sizeof CAST / sizeof *CAST; k++) if (CAST[k].id == boss) p = CAST[k].sprite;
        aw_frame(w, p, 'A', &who_[CAST[i].id]);
    }
    score_file = scores;
    FILE *f = fopen(scores, "r");
    char l[120];
    while (f && fgets(l, sizeof l, f)) {
        at_line q;
        if (sscanf(l, "%u %d %d %d", &q.score, &q.kills, &q.hits, &q.secs) == 4 && q.kills >= 0 && q.kills < 10000 && q.hits >= 0 && q.hits <= 100 && q.secs >= 0 && q.secs < 36000) rank_in(q);
    }
    if (f) fclose(f);
    mine = -1;
    __sync_synchronize();
    return ready = ok;
}
bool at_ready(void) { return ready; }
bool at_up(void) { return up; }

/* ---- drawing on a page ---- */
static void put(const aw_pic *a, int x, int y) {
    if (!a->px) return;
    for (int j = y < 0 ? -y : 0; j < a->h && y + j < AT_H; j++)
        for (int i = x < 0 ? -x : 0; i < a->w && x + i < AT_W; i++)
            if (a->px[j * a->w + i]) now_[(y + j) * AT_W + x + i] = a->px[j * a->w + i];
}
static void fit(const aw_pic *a, int cx, int foot, int w, int h) {   /* a monster, made small enough, standing at cx, foot */
    if (!a->px) return;
    float s = 1;
    if ((float)a->w * s > (float)w) s = (float)w / (float)a->w;
    if ((float)a->h * s > (float)h) s = (float)h / (float)a->h;
    const int W = (int)((float)a->w * s), H = (int)((float)a->h * s);
    for (int j = 0; j < H; j++)
        for (int i = 0; i < W; i++) {
            const uint32_t c = a->px[(int)(((float)j + .5f) / s) * a->w + (int)(((float)i + .5f) / s)];
            const int x = cx - W / 2 + i, y = foot - H + j;
            if (c && x >= 0 && y >= 0 && x < AT_W && y < AT_H) now_[y * AT_W + x] = c;
        }
}
static int wide(const char *s, int big) {
    int w = 0;
    for (; *s; s++) w += big * (*s > ' ' && *s < 96 && font[*s - 32].px ? font[*s - 32].w - (big < 2) : 4);
    return w;
}
static void say(const char *s, int x, int y, bool gold, int big) {   /* Doom's small letters, a little closer together, with a shadow so they stand out from the ground */
    for (; *s; s++) {
        const aw_pic *a = *s > ' ' && *s < 96 ? &font[*s - 32] : NULL;
        if (!a || !a->px) { x += 4 * big; continue; }
        for (int k = 0; k < 2; k++)
            for (int j = 0; j < a->h * big; j++)
                for (int i = 0; i < a->w * big; i++) {
                    uint32_t c = a->px[j / big * a->w + i / big];
                    const int X = x + i + 1 - k, Y = y + j - a->y * big + 1 - k;
                    if (!c || X < 0 || Y < 0 || X >= AT_W || Y >= AT_H) continue;
                    if (gold) c = 0xff000000u | (c & 0xff0000u) | (c >> 16 & 255) * 13 / 16 << 8 | (c >> 16 & 255) / 5;
                    now_[Y * AT_W + X] = k ? c : 0xff000000u;
                }
        x += big * (a->w - (big < 2));
    }
}
static void say_to(const char *s, int right, int y, bool gold) { say(s, right - wide(s, 1), y, gold, 1); }
static void say_mid(const char *s, int x, int y, bool gold) { say(s, x - wide(s, 1) / 2, y, gold, 1); }
static int number(int v, int right, int y, int least) {   /* as Doom: from the right. Returns where it begins */
    v = v < 0 ? 0 : v;
    for (int k = 0; k < least || v; k++, v /= 10) right -= num[0].w, put(&num[v % 10], right, y);
    return right;
}
static void percent(int v, int right, int y) {
    if (v < 0) return;
    put(&pct, right, y), number(v, right, y, 1);
}
static void clock_(int t, int right, int y) {
    if (t < 0) return;
    for (int k = 0; k < 2; k++, t /= 60) {
        right = number(t % 60 + (k ? t / 60 * 60 : 0), right, y, k ? 1 : 2);
        if (!k) right -= colon.w, put(&colon, right, y);
        if (k) break;
    }
}
static void ground(bool dark) {   /* the picture of Phobos, darker under small print */
    if (!dark) { memcpy(now_, back.px, sizeof now_); return; }
    for (int i = 0; i < AT_W * AT_H; i++) now_[i] = 0xff000000u | ((back.px[i] >> 2 & 0x3f3f3fu) + (back.px[i] >> 3 & 0x1f1f1fu));
}
static int hits(void) { return S.shots > 0 ? S.landed >= S.shots ? 100 : S.landed * 100 / S.shots : 0; }
static int items(void) { return S.dropped > 0 ? S.taken >= S.dropped ? 100 : S.taken * 100 / S.dropped : 0; }
static int secret(void) { return ((S.rams > 0) + (S.soul > 0) + (S.boss > 0)) * 100 / 3 + (S.rams && S.soul && S.boss); }   /* a glory kill, the Lost Soul, the boss */
static int rank(void) { return S.boss || S.kills >= 30 ? 4 : S.kills >= 18 ? 3 : S.kills >= 10 ? 2 : S.kills >= 5 ? 1 : 0; }
static const uint8_t PAR[9] = {30, 75, 120, 90, 165, 180, 180, 30, 165};   /* seconds: Doom's own */

static void draw_stats(void) {
    ground(0);
    put(&level_[lev], (AT_W - level_[lev].w) / 2, 2), put(&fin, (AT_W - fin.w) / 2, 2 + level_[lev].h * 5 / 4);
    put(&kil, 50, 42);
    if (c_kills >= 0) number(c_kills, 283, 42, 1);
    put(&itm, 50, 59), percent(c_items, 270, 59);
    put(&sec, 50, 76), percent(c_secret, 270, 76);
    if (stage > 6) {   /* the small print, all at once, on a darker patch */
        for (int y = 96; y < 160; y++)
            for (int x = 20; x < 300; x++) now_[y * AT_W + x] = 0xff000000u | (now_[y * AT_W + x] >> 2 & 0x3f3f3fu);
        char a[24];
        int gun = 0;
        for (int i = 1; i < AT_GUNS; i++) if (S.by_gun[i] > S.by_gun[gun]) gun = i;
        const struct { const char *k; int v; const char *s, *unit; } L[10] = {
            {"SCORE", (int)S.score, NULL, ""}, {"ACCURACY", hits(), NULL, "%"}, {"SHOTS FIRED", S.shots, NULL, ""}, {"SHOTS HIT", S.landed < S.shots ? S.landed : S.shots, NULL, ""}, {"BEST GUN", 0, GUN[gun], ""},
            {"GLORY KILLS", S.rams, NULL, ""}, {"BEST STREAK", S.streak, NULL, ""}, {"TIMES HIT", S.hurt, NULL, ""}, {"DEATHS", S.deaths, NULL, ""}, {"KILLS A MINUTE", S.secs ? (int)((uint32_t)S.kills * 600 / S.secs) : 0, NULL, "."}};
        for (int i = 0; i < 10; i++) {
            const int x = i < 5 ? 28 : 168, y = 100 + i % 5 * 12;
            say(L[i].k, x, y, false, 1);
            if (L[i].s) snprintf(a, sizeof a, "%s", L[i].s);
            else if (*L[i].unit == '.') snprintf(a, sizeof a, "%d.%d", L[i].v / 10, L[i].v % 10);
            else snprintf(a, sizeof a, "%d%s", L[i].v, L[i].unit);
            say_to(a, x + 124, y, true);
        }
    }
    put(&tim, 16, 172), clock_(c_time, 146, 172);
    put(&par, 176, 172), clock_(c_par, 304, 172);
}
static void draw_kills(void) {
    ground(1);
    put(&kil, (AT_W - kil.w) / 2, 5);
    const int n = kinds > 10 ? 10 : kinds, rows = n > 5 ? 2 : 1, seen = tic / 6 + 1;
    for (int i = 0; i < n && i < seen; i++) {
        const int in = rows == 1 ? n : i < (n + 1) / 2 ? (n + 1) / 2 : n / 2, at = rows == 1 ? i : i < (n + 1) / 2 ? i : i - (n + 1) / 2, row = rows == 2 && i >= (n + 1) / 2;
        const int cx = AT_W * (2 * at + 1) / (2 * in), foot = rows == 1 ? 104 : row ? 134 : 68, id = order[i];
        char a[12];
        fit(&who_[id], cx, foot, 58, rows == 1 ? 74 : 44);
        say_mid(name_of(id), cx, foot + 3, false);
        snprintf(a, sizeof a, "X %d", S.by_actor[id]), say_mid(a, cx, foot + 11, true);
    }
    if (seen > n) {
        put(&total, 50, 153), number(S.kills, 270, 153, 1);
        say_mid("YOUR RANK", AT_W / 2, 169, true);
        const aw_pic *r = &rank_[rank()];
        put(r, (AT_W - r->w) / 2, 177);
    }
}
static void draw_map(void) {
    static const uint8_t AT[9][2] = {{185, 164}, {148, 143}, {69, 122}, {209, 102}, {116, 89}, {166, 55}, {71, 56}, {135, 29}, {71, 24}};   /* where the bases are in the picture */
    ground(0);
    put(&enter, (AT_W - enter.w) / 2, 2), put(&level_[nxt], (AT_W - level_[nxt].w) / 2, 2 + level_[nxt].h * 5 / 4);
    put(&splat, AT[lev][0] - splat.x, AT[lev][1] - splat.y);
    if (tic & 16 || tic > 4 * TIC) {
        const int x = AT[nxt][0] - here[0].x, y = AT[nxt][1] - here[0].y, k = x < 0 || x + here[0].w >= AT_W || y < 0 || y + here[0].h >= AT_H;   /* as Doom: the one that fits */
        put(&here[k], AT[nxt][0] - here[k].x, AT[nxt][1] - here[k].y);
    }
}
static void draw_scores(void) {
    ground(1);
    say("HIGH SCORES", (AT_W - wide("HIGH SCORES", 2)) / 2, 6, true, 2);
    put(&face[S.deaths ? 2 : mine == 0 ? 1 : 0], 16, 4), put(&face[S.deaths ? 2 : mine == 0 ? 1 : 0], AT_W - 40, 4);
    say_mid(mine == 0 ? "NEW HIGH SCORE!" : mine > 0 ? "YOU MADE THE LIST" : "NOT THIS TIME", AT_W / 2, 26, false);
    static const char *const HEAD[4] = {"SCORE", "KILLS", "HITS", "TIME"};
    static const int RIGHT[4] = {130, 184, 236, 296};
    for (int i = 0; i < 4; i++) say_to(HEAD[i], RIGHT[i], 44, false);
    for (int i = 0; i < AT_BEST; i++) {
        char a[16];
        const int y = 60 + i * 18;
        const bool me = i == mine;
        if (me && tic / 9 & 1) continue;   /* yours blinks */
        snprintf(a, sizeof a, "%d.", i + 1), say(a, 24, y, me, 1);
        if (i >= n_best) { say_to("- - -", RIGHT[0], y, false); continue; }
        snprintf(a, sizeof a, "%u", best[i].score), say_to(a, RIGHT[0], y, me);
        snprintf(a, sizeof a, "%d", best[i].kills), say_to(a, RIGHT[1], y, me);
        snprintf(a, sizeof a, "%d%%", best[i].hits), say_to(a, RIGHT[2], y, me);
        snprintf(a, sizeof a, "%d:%02d", best[i].secs / 60, best[i].secs % 60), say_to(a, RIGHT[3], y, me);
    }
    char a[48];
    snprintf(a, sizeof a, "THIS FLIGHT  %u", S.score), say_mid(a, AT_W / 2, 158, true);
    say_mid("ARM TO PLAY AGAIN", AT_W / 2, 180, false);
}
static void draw(void) {
    if (page == P_STATS) draw_stats();
    else if (page == P_KILLS) draw_kills();
    else if (page == P_MAP) draw_map();
    else draw_scores();
}

/* ---- the melt ---- */
static int dice(void) { return (int)((seed = seed * 1103515245u + 12345u) >> 16 & 0x7fff); }
static void melt(bool from_nothing) {   /* what is there now runs down; from here on now_ is what comes out from under it */
    drop[0] = -(dice() % 16);
    for (int i = 1; i < STRIPS; i++) {
        const int d = drop[i - 1] + dice() % 3 - 1;
        drop[i] = d > 0 ? 0 : d == -16 ? -15 : d;
    }
    if ((bare = from_nothing)) memset(old_, 0, sizeof old_);
    else memcpy(old_, now_, sizeof old_);
    melting = true;
}
static bool melt_tic(void) {
    bool busy = false;
    for (int i = 0; i < STRIPS; i++) {
        if (drop[i] < 0) drop[i]++, busy = true;
        else if (drop[i] < AT_H) {
            const int d = drop[i] < 16 ? drop[i] + 1 : 8;
            drop[i] = drop[i] + d > AT_H ? AT_H : drop[i] + d, busy = true;
        }
    }
    return busy;
}
static void out_(uint32_t *o, int stride) {
    for (int y = 0; y < AT_H; y++) {
        uint32_t *r = o + y * stride;
        if (!melting) {
            if (going) memset(r, 0, AT_W * 4);
            else memcpy(r, now_ + y * AT_W, AT_W * 4);
            continue;
        }
        for (int i = 0; i < STRIPS; i++) {
            const int d = drop[i] < 0 ? 0 : drop[i];
            const uint32_t *f = y < d ? going ? NULL : now_ + y * AT_W + 2 * i : old_ + (y - d) * AT_W + 2 * i;
            uint32_t a = f ? f[0] : 0, b = f ? f[1] : 0;
            if (bare && y >= d && d && d < AT_H && y - d < 5 + (i * 7 & 7)) a = b = y - d < 2 ? 0xff5a0000u : 0xff8c0404u;   /* over the live picture there is nothing to run down but this */
            r[2 * i] = a, r[2 * i + 1] = b;
        }
    }
}

void at_show(const at_stats *s, int level, int next, uint32_t ms) {
    S = *s, lev = level < 0 || level > 8 ? 0 : level, nxt = next < 0 || next > 8 ? 0 : next;
    page = P_STATS, tic = held = stage = 0, from = ms, seed = ms | 1;
    c_kills = c_items = c_secret = c_time = c_par = -1, kinds = 0;
    for (int i = 0; i < AT_ACTORS; i++) if (S.by_actor[i] > 0) order[kinds++] = i;
    for (int i = 1; i < kinds; i++)
        for (int k = i; k && S.by_actor[order[k]] > S.by_actor[order[k - 1]]; k--) { const int t = order[k]; order[k] = order[k - 1], order[k - 1] = t; }
    const at_line l = {S.score, S.kills, hits(), (int)S.secs};
    rank_in(l);
    going = fast = false, up = true;
    melt(true);
}
void at_leave(uint32_t ms, bool quick) {
    (void)ms;
    if (!up || going) return;
    melt(false), going = true, fast = quick;
}
static at_sound count(void) {   /* Doom's own order: kills, items, secrets, the time, with a pause after each */
    static const int SPEED = 2;
    if (stage & 1) {
        if (++held >= TIC) stage++, held = 0;
        return ATS_NONE;
    }
    int *c = stage == 0 ? &c_kills : stage == 2 ? &c_items : stage == 4 ? &c_secret : &c_time;
    const int end = stage == 0 ? S.kills : stage == 2 ? items() : stage == 4 ? secret() : (int)S.secs;
    if (stage > 6) return ATS_NONE;
    bool full;
    if (stage == 6) {
        c_time = c_time + 3 > end ? end : c_time + 3, c_par = c_par + 3 > PAR[lev] ? PAR[lev] : c_par + 3;
        full = c_time >= end && c_par >= PAR[lev];
    } else {
        *c += stage ? SPEED : tic % 3 == 0;   /* there are never hundreds of kills: one at a time, so you can count along */
        full = *c >= end;
        if (full) *c = end;
    }
    if (full) { stage++, held = 0; if (stage == 7) stage = 8; return ATS_BANG; }
    return tic & 3 ? ATS_NONE : ATS_TICK;
}
bool at_step(uint32_t ms, bool pull, uint32_t *o, int stride, at_sound *snd) {
    *snd = ATS_NONE;
    if (!up) return false;
    const int todo = (int)((ms - from) * TIC / 1000);
    if (todo <= 0 && !pull) return false;
    from += (uint32_t)todo * 1000 / TIC;
    bool change = false;
    for (int k = 0; k < (todo > 4 ? 4 : todo); k++) {
        if (melting) {
            change = true;
            for (int q = 0; q < (fast ? 2 : 1) && melting; q++) melting = melt_tic();
            if (!melting && going) { up = false; break; }
        }
        if (going) continue;
        tic++;
        const at_sound a = page == P_STATS && !melting ? count() : ATS_NONE;
        *snd = a ? a : *snd, change |= a || page != P_STATS || stage < 8;
        const bool done = page == P_STATS ? stage >= 8 : !melting;
        if (page == P_KILLS && done && tic % 6 == 0 && tic / 6 < kinds) *snd = ATS_TICK;
        held += done;
        if (held >= STAY[page] && done) {
            if (page == P_SCORES) { at_leave(ms, false); break; }
            melt(false), page++, tic = held = 0, *snd = ATS_NEXT;
        }
    }
    if (pull && !going && !melting) {   /* the trigger hurries it along, as it does in Doom */
        if (page == P_STATS && stage < 8) c_kills = S.kills, c_items = items(), c_secret = secret(), c_time = (int)S.secs, c_par = PAR[lev], stage = 8, held = 0, *snd = ATS_BANG;
        else if (page == P_SCORES) at_leave(ms, false);
        else melt(false), page++, tic = held = 0, *snd = ATS_NEXT;
        change = true;
    }
    if (!change) return false;
    if (up && !going) draw();
    out_(o, stride);
    return true;
}
