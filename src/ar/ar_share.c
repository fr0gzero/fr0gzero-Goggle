#include "ar_share.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

uint64_t ar_now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
ar_share *ar_share_open(void) {
    const int fd = open(AR_SHARE_PATH, O_RDWR | O_CREAT, 0666);
    if (fd < 0)
        return NULL;
    if (ftruncate(fd, 4096) != 0) {
        close(fd);
        return NULL;
    }
    void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED)
        return NULL;
    ar_share *s = (ar_share *)p;
    if (s->magic != AR_MAGIC) {
        memset(s, 0, sizeof *s);
        s->magic = AR_MAGIC;
    }
    return s;
}
// the monsters' pictures, 48 rows each: how tall the whole picture is in metres, and the first and the last row with something in it. As in ar_game.c
static const struct { float tall; int top, low; } BODY[8] = {{.36f, 0, 47}, {.85f, 13, 46}, {.85f, 13, 45}, {.75f, 4, 43}, {1, 3, 45}, {1.9f, 3, 47}, {2.1f, 3, 47}, {1.75f, 2, 46}};
static int kind_of(const char *k) { return !strcmp(k, "caco") ? 1 : k[0] == 'b' || !strncmp(k, "cy", 2) ? 7 : k[0] == 'c' ? 0 : k[0] == 'm' ? 2 : k[0] == 's' ? 3 : k[0] == 'g' ? 4 : k[0] == 'z' ? 5 : k[0] == 'i' ? 6 : 1; }   // centipede, eye, maw, skull, guard, zombie, imp (Freedoom's serpent), boss (or cyber)
bool ar_room_load(ar_room *r, const char *path) {
    char l[512];
    memset(r, 0, sizeof *r);
    r->nquad = 1;
    r->up[1] = -1, r->unit = 1, r->lead_us = 45000, r->trigger_ch = 9, r->weapon_ch = 10, r->panels = 1, r->glass = true, r->beam = true, r->wait_us = 13500, r->start_guns = 2, r->boss_kills = 10, r->dvr_sound = 100, r->music = 100, r->dvr_music = true, r->tally = 2;
    for (int i = 0; i < AR_MONS; i++) r->mon_scale[i] = 1;
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    int lens = 0;
    float half = .085f;   // half a black square, metres
    while (fgets(l, sizeof l, f)) {
        float v[12];
        int id;
        unsigned mask;
        char k[16];
        bool over = false;
        ar_quad *who = &r->quad[0];
        char name[8];
        int skip = 0;
        if (sscanf(l, "for %7s %n", name, &skip) == 1 && skip) {   // for <quad> lens ... or for <quad> front ...: only for the quad with that name
            int q = 1;
            while (q < r->nquad && strcmp(r->quad[q].name, name)) q++;
            if (q >= AR_QUADS || (strncmp(l + skip, "lens ", 5) && strncmp(l + skip, "front ", 6))) continue;
            if (q == r->nquad) snprintf(r->quad[q].name, sizeof r->quad[q].name, "%s", name), r->nquad++;
            who = &r->quad[q];
            memmove(l, l + skip, strlen(l + skip) + 1);
        }
        if (sscanf(l, "lens %f %f %f %f %f %f %f %f", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7) == 8) {
            who->lens = (ar_lens){v[0], v[1], v[2], v[3], {v[4], v[5], v[6], v[7]}}, who->has_lens = true;
            if (who == &r->quad[0]) r->lens = who->lens, lens = 1;
        }
        else if (sscanf(l, "up %f %f %f", v, v + 1, v + 2) == 3)
            memcpy(r->up, v, 12);
        else if (sscanf(l, "unit %f", v) == 1 && v[0] > 0)
            r->unit = v[0];
        else if (sscanf(l, "lead_ms %f", v) == 1 && v[0] >= 0 && v[0] <= 100)
            r->lead_us = (int)(v[0] * 1000);
        else if (sscanf(l, "dvr_sound %d", &id) == 1)
            r->dvr_sound = id < 0 ? 0 : id > 200 ? 200 : id;
        else if (sscanf(l, "dvr_music %d", &id) == 1)
            r->dvr_music = id != 0;
        else if (sscanf(l, "music %d", &id) == 1)
            r->music = id < 0 ? 0 : id > 200 ? 200 : id;
        else if (sscanf(l, "tally %d", &id) == 1)
            r->tally = id < 0 ? 0 : id;
        else if (sscanf(l, "flat %d", &id) == 1)
            r->flat = id != 0;
        else if (sscanf(l, "glass %d", &id) == 1)
            r->glass = id != 0;
        else if (sscanf(l, "beam %d", &id) == 1)
            r->beam = id != 0;
        else if (sscanf(l, "panels %d", &id) == 1)
            r->panels = id < 0 || id > 2 ? 1 : id;
        else if (sscanf(l, "weapon_cycle %d", &id) == 1)
            r->cycle = id != 0;
        else if (sscanf(l, "green %d", &id) == 1)
            r->green = id != 0;
        else if (sscanf(l, "fireballs %d", &id) == 1)
            r->hostile = id != 0;
        else if (sscanf(l, "shade %d", &id) == 1)
            r->shade = id != 0;
        else if (!strncmp(l,"buddy ",6)) {
            /* One smaller 70 mm tag on the same sheet as an existing 170 mm
             * tag. Centre offset measured in mm, positive right and down. */
            int parent, small, x, y, j = -1;
            if (sscanf(l,"buddy %d %d %d %d",&parent,&small,&x,&y)!=4 ||
                r->ntag>=AR_TAGS || small<0 || small>=100 || x<-200 || x>200 || y<-200 || y>200 ||
                x*x+y*y<125*125) continue;
            for (int t=0;t<r->ntag;t++) {
                if (r->tag_id[t]==small) { j=-1; break; }
                if (r->tag_id[t]==parent) j=t;
            }
            if (j<0 || !r->walls) continue;
            const float (*q)[3]=r->tag[j];
            if (fabsf(q[1][0]-q[0][0]-2*half)>.001f || fabsf(q[0][1]-q[3][1]-2*half)>.001f) continue;
            int n=r->ntag++;
            r->tag_id[n]=small;
            r->tag_wall[n]=r->tag_wall[j];
            for (int a=0;a<4;a++) {
                r->tag[n][a][0]=(q[0][0]+q[2][0])*.5f+x*.001f+((a==0||a==3)?-.035f:.035f);
                r->tag[n][a][1]=(q[0][1]+q[2][1])*.5f-y*.001f+(a<2?.035f:-.035f);
                r->tag[n][a][2]=q[a][2];
            }
        }
        else if (sscanf(l, "name %d %n", &id, &skip) == 1 && skip && r->nname < AR_NAMES && id >= 0 && id < 100) {
            const size_t w = strcspn(l + skip, "\r\n#");
            snprintf(r->name[r->nname].s, sizeof r->name[0].s, "%.*s", (int)(w < 13 ? w : 13), l + skip);
            r->name[r->nname++].id = id;
        }
        else if (sscanf(l, "sky %d", &r->roof_id) == 1)   /* it used to have a second number, for the way out */
            r->sky = true;
        else if (!strncmp(l, "fit ", 4)) {
            // fit <sheet> <tall> [<feet> [<right>]]: whoever belongs to this sheet is so tall, his feet so far above (or, below 0, under) the middle of his sheets, and so far to the right. Metres
            v[1] = v[2] = 0;
            if (sscanf(l, "fit %d %f %f %f", &id, v, v + 1, v + 2) < 2 || !(v[0] >= .1f && v[0] <= 4) || !(fabsf(v[1]) <= 4) || !(fabsf(v[2]) <= 3)) continue;
            for (int t = 0; t < r->ntag; t++)
                for (int m = 0; m < r->nmon; m++)
                    if (r->tag_id[t] == id && r->mon_wall[m] == r->tag_wall[t]) memcpy(r->mon_fit[m], v, 12);
        } else if (!strncmp(l, "front ", 6) && who->nfront < AR_FRONTS) {   // the corners of something of the quad's own that is always in the camera's picture, in 960 x 720
            int n = 0;
            char *at = l + 6;
            for (char *e; n < 32; n++, at = e) {
                const float x = strtof(at, &e);
                if (e == at) break;
                at = e;
                const float y = strtof(at, &e);
                if (e == at) break;
                who->front[who->nfront][n][0] = x, who->front[who->nfront][n][1] = y;
            }
            if (n > 2) who->front_n[who->nfront++] = n;
        } else if (sscanf(l, "corners %d %f %f %f %f %f %f %f %f %f %f %f %f", &id, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10, v + 11) == 13) {
            // corners <sheet> x y z, four times: a box made by hand is never quite square. Where the corners of the black really are, metres from the box's middle, the same way round as a "tag" line. After the "cube" line
            for (int t = 0; t < r->ntag; t++)
                if (r->tag_id[t] == id) memcpy(r->tag[t], v, 48);
        }
        else if (sscanf(l, "start_guns %d", &id) == 1)
            r->start_guns = id < 2 ? 2 : id > 7 ? 7 : id;
        else if (sscanf(l, "boss_kills %d", &id) == 1 && id > 0 && id < 1000)
            r->boss_kills = id;
        else if (sscanf(l, "wheel %d", &id) == 1)
            r->wheel = id != 0;
        else if (sscanf(l, "marker_mm %d", &id) == 1 && id >= 60 && id <= 400)   // for the lines below it. The cube has its own
            half = (float)id * .0005f;
        else if (sscanf(l, "osd_trigger %d", &id) == 1)
            r->osd_trigger = id < 0 ? 0 : id > 2 ? 2 : id;
        else if (sscanf(l, "gun %d", &id) == 1)
            r->gun = id != 0;
        else if (sscanf(l, "respawn_ms %d", &id) == 1 && id >= 400 && id <= 60000)
            r->respawn_ms = id;
        else if (sscanf(l, "weapons %d", &id) == 1 && id >= 5 && id <= 16)
            r->weapon_ch = id;
        else if ((sscanf(l, "wall %d %15s", &id, k) == 2 || (over = sscanf(l, "over %d %15s", &id, k) == 2)) && r->ntag < AR_TAGS && r->nmon < AR_MONS && id >= 0 && id < 100) {
            // the marker is the middle of its own little world: x right along the wall, y up, z out into the room. Black square 170 mm, or what marker_mm says
            const float sq[4][3] = {{-half, half, 0}, {half, half, 0}, {half, -half, 0}, {-half, -half, 0}};
            float m[7] = {0, -.90f, .005f, 1, 0, 0, 0};   // hangs under the marker, tight to the wall. Higher, or further off the wall, and from below it covers the marker, which can then not be read
            r->walls = true, r->mon_wall[r->nmon] = r->tag_wall[r->ntag] = r->nwall++, r->mon_kind[r->nmon] = kind_of(k);
            r->mon_through[r->nmon] = over;   // "over": the marker is over an opening and the monster stands in it
            r->mon_any[r->nmon] = strncmp(k, "any", 3) == 0;   // another monster every time, or something for one of the guns
            const int kd = kind_of(k), more = sscanf(l, "%*s %*d %*s %f %f %f %f", v, v + 1, v + 2, v + 3);
            if (kd > 2)
                m[1] = -(.28f + BODY[kd].tall * (float)(48 - BODY[kd].top) / 48);
            if (more >= 2 && v[0] >= .08f && v[0] <= 3 && v[1] >= -.5f && v[1] <= 3) {   // its height, and the gap between the black square and its top; then how far to the right, and how far out from the wall (less than 0: behind it, as in a doorway). Metres
                const float row = v[0] / (float)(BODY[kd].low - BODY[kd].top + 1);
                r->mon_scale[r->nmon] = row * 48 / BODY[kd].tall, m[1] = -(half + v[1] + v[0] + row * (float)(47 - BODY[kd].low)) * r->unit;
                if (more >= 3 && fabsf(v[2]) <= 3)
                    m[0] = v[2] * r->unit;
                if (more >= 4 && fabsf(v[3]) <= 3)
                    m[2] += v[3] * r->unit;
            }
            if (!over) r->mon_spot[r->nmon] = 4;   // a sheet by itself on a wall: in the full game there are things to pick up under it, and nobody
            if (sscanf(l, "%*s %*d %*s floor %f", v) == 1 && v[0] >= 1 && v[0] <= 4)   // "wall 7 zombie floor 1.60": it stands on the floor under the sheet, as big as life. Metres from the floor to the sheet's middle
                r->mon_life[r->nmon] = v[0], m[0] = 0, m[1] = -v[0] * r->unit;
            memcpy(r->mon[r->nmon++], m, sizeof(m));
            r->tag_id[r->ntag] = id, memcpy(r->tag[r->ntag++], sq, sizeof(sq));
        } else if (strncmp(l, "ring ", 5) == 0 || strncmp(l, "gate ", 5) == 0) {   // a gate: the same, round an opening to fly through
            // ring <monster> <width> <height> <markers>: four round the monster (top left, top right, bottom left, bottom right) or two either side of it.
            // "caco" and two sheets: always a Cacodemon, as big as fits between them
            // Metres between the middles of the sheets. Near enough is fine: the tracker works out where they really hang
            int m[4];
            const int n = sscanf(l, "%*s %15s %f %f %d %d %d %d", k, v, v + 1, m, m + 1, m + 2, m + 3) - 3;
            bool ok = (n == 2 || n == 4) && v[0] >= .3f && v[0] <= 3 && v[1] >= 0 && v[1] <= 3 && r->ntag + n <= AR_TAGS && r->nmon < AR_MONS;
            for (int i = 0; i < n && ok; i++) ok = m[i] >= 0 && m[i] < 100;
            if (!ok)
                continue;
            for (int i = 0; i < n; i++) {
                const float x = (i & 1 ? .5f : -.5f) * v[0], y = n == 2 ? 0 : (i & 2 ? -.5f : .5f) * v[1], h = half;
                const float sq[4][3] = {{x - h, y + h, 0}, {x + h, y + h, 0}, {x + h, y - h, 0}, {x - h, y - h, 0}};
                r->tag_wall[r->ntag] = r->nwall, r->tag_id[r->ntag] = m[i], memcpy(r->tag[r->ntag++], sq, sizeof(sq));
            }
            const float at[7] = {0, -BODY[kind_of(k)].tall / 2, .005f, 1, 0, 0, 0};   // right in the middle
            if (n == 2) r->mon_spot[r->nmon] = strcmp(k, "caco") ? 2 : 3, r->mon_free[r->nmon] = fmaxf(.3f, v[0] * .96f - .25f);   // sheets of paper are 21 cm wide, and seldom hang quite as far apart as that
            r->mon_through[r->nmon] = l[0] == 'g', r->mon_any[r->nmon] = strncmp(k, "any", 3) == 0;
            r->walls = true, r->mon_wall[r->nmon] = r->nwall++, r->mon_kind[r->nmon] = kind_of(k);
            memcpy(r->mon[r->nmon++], at, sizeof(at));
        } else if (strncmp(l, "stand ", 6) == 0 || strncmp(l, "door ", 5) == 0) {
            // stand <monster> <height> <gap> <left> <right>: as big as life, its feet on the floor, between and under two markers that hang above its head. Metres:
            // from the floor to the middle of the sheets, and from the middle of one to the middle of the other. door: the same over a doorway, to fly through
            int m[2];
            if (sscanf(l, "%*s %15s %f %f %d %d", k, v, v + 1, m, m + 1) != 5 || v[0] < 1 || v[0] > 4 || v[1] < .3f || v[1] > 3 || m[0] < 0 || m[0] > 99 || m[1] < 0 || m[1] > 99 || r->ntag + 2 > AR_TAGS || r->nmon >= AR_MONS)
                continue;
            for (int i = 0; i < 2; i++) {
                const float x = (i ? .5f : -.5f) * v[1], h = half, sq[4][3] = {{x - h, h, 0}, {x + h, h, 0}, {x + h, -h, 0}, {x - h, -h, 0}};
                r->tag_wall[r->ntag] = r->nwall, r->tag_id[r->ntag] = m[i], memcpy(r->tag[r->ntag++], sq, sizeof(sq));
            }
            const float at[7] = {0, -v[0], .005f, 1, 0, 0, 0};
            r->mon_spot[r->nmon] = 1, r->mon_free[r->nmon] = fmaxf(.3f, v[1] * .96f - .25f);
            r->mon_through[r->nmon] = l[0] == 'd', r->mon_any[r->nmon] = strncmp(k, "any", 3) == 0, r->mon_life[r->nmon] = v[0];
            r->walls = true, r->mon_wall[r->nmon] = r->nwall++, r->mon_kind[r->nmon] = kind_of(k);
            memcpy(r->mon[r->nmon++], at, sizeof(at));
        } else if (strncmp(l, "cube ", 5) == 0 || strncmp(l, "box ", 4) == 0) {
            // cube <monster> <black> <width> <height> <depth> <front> <right> <back> <left> [<bottom>]: a box hanging from the roof with a marker on each side, the
            // monster right under it. Millimetres: the black square, then the box itself. Each marker is round the corner to the right of the one before.
            // box: the same, standing on the floor with the monster on it; the fifth marker is the one on top
            const bool hangs = l[0] == 'c';
            int m[5];
            const int n = sscanf(l, "%*s %15s %f %f %f %f %d %d %d %d %d", k, v, v + 1, v + 2, v + 3, m, m + 1, m + 2, m + 3, m + 4) - 5;
            bool ok = n >= 4 && v[0] >= 50 && v[0] <= 1000 && r->ntag + n <= AR_TAGS && r->nmon < AR_MONS;
            for (int i = 1; i < 4 && ok; i++) ok = v[i] >= v[0] && v[i] <= 1500;
            for (int i = 0; i < n && ok; i++) ok = m[i] >= 0 && m[i] < 100;
            if (!ok)
                continue;
            const float h = v[0] * .0005f, W = v[1] * .0005f, H = v[2] * .0005f, D = v[3] * .0005f;   // halves, in metres
            for (int i = 0; i < n; i++) {
                static const float RI[4][2] = {{1, 0}, {0, -1}, {-1, 0}, {0, 1}};   // which way is right, x and z, when you look at that side
                float (*c)[3] = r->tag[r->ntag];
                for (int q = 0; q < 4; q++) {
                    const float a = q == 1 || q == 2 ? h : -h, b = q < 2 ? h : -h;
                    if (i < 4) {
                        const float out = i & 1 ? W : D;
                        c[q][0] = RI[i][0] * a - RI[i][1] * out, c[q][1] = b, c[q][2] = RI[i][1] * a + RI[i][0] * out;
                    } else   // its top edge is the one nearest to you when you come from the front and look up; on a box on the floor, the far one
                        c[q][0] = a, c[q][1] = hangs ? -H : H, c[q][2] = hangs ? b : -b;
                }
                r->tag_wall[r->ntag] = r->nwall, r->tag_id[r->ntag++] = m[i];
            }
            const int kd = kind_of(k);
            const float row = BODY[kd].tall / 48;
            const float at[7] = {0, hangs ? -H - .04f - row * (float)(48 - BODY[kd].top) : H + .04f - row * (float)(47 - BODY[kd].low), 0, 1, 0, 0, 0};
            r->walls = true, r->mon_turns[r->nmon] = r->mon_through[r->nmon] = true, r->mon_any[r->nmon] = strncmp(k, "any", 3) == 0, r->mon_wall[r->nmon] = r->nwall++, r->mon_kind[r->nmon] = kd;
            memcpy(r->mon[r->nmon++], at, sizeof(at));
        } else if (strncmp(l, "pack ", 5) == 0) {
            // pack <black> <box> <feet> <tall> <radius> <how many> <front> <right> <back> <left>: a small box round a post, under a bed or a table, with a marker on each of its four sides,
            // and small ones standing on the floor round it, off its corners. Millimetres: the black square, how wide the box is, from the middle of the markers down to the floor, how
            // tall they are, and how far from the post
            int m[4], n;
            if (sscanf(l, "%*s %f %f %f %f %f %d %d %d %d %d", v, v + 1, v + 2, v + 3, v + 4, &n, m, m + 1, m + 2, m + 3) != 10) continue;
            bool ok = v[0] >= 50 && v[1] >= v[0] && v[1] <= 600 && v[2] >= 40 && v[2] <= 2000 && v[3] >= 100 && v[3] <= 1200 && v[4] >= 100 && v[4] <= 2000 && n >= 1 && n <= 4 && r->ntag + 4 <= AR_TAGS && r->nmon + n <= AR_MONS;
            for (int i = 0; i < 4 && ok; i++) ok = m[i] >= 0 && m[i] < 100;
            if (!ok) continue;
            const float h = v[0] * .0005f, W = v[1] * .0005f;
            static const float RI[4][2] = {{1, 0}, {0, -1}, {-1, 0}, {0, 1}};   // which way is right, x and z, when you look at that side
            for (int i = 0; i < 4; i++) {
                float (*c)[3] = r->tag[r->ntag];
                for (int q = 0; q < 4; q++) {
                    const float a = q == 1 || q == 2 ? h : -h;
                    c[q][0] = RI[i][0] * a - RI[i][1] * W, c[q][1] = q < 2 ? h : -h, c[q][2] = RI[i][1] * a + RI[i][0] * W;
                }
                r->tag_wall[r->ntag] = r->nwall, r->tag_id[r->ntag++] = m[i];
            }
            for (int i = 0; i < n; i++) {
                static const float AT[4][2] = {{1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
                const float x = AT[i][0] * .7071f * v[4] * .001f, z = AT[i][1] * .7071f * v[4] * .001f, at[7] = {x, -v[2] * .001f, z, 1, 0, 0, 0}, fit[4] = {v[3] * .001f, -v[2] * .001f, x, z};
                r->mon_turns[r->nmon] = r->mon_through[r->nmon] = true, r->mon_spot[r->nmon] = 1, r->mon_wall[r->nmon] = r->nwall, r->mon_kind[r->nmon] = kind_of("imp"), r->mon_pack[r->nmon] = (uint8_t)(i + 1);
                memcpy(r->mon_fit[r->nmon], fit, sizeof fit), memcpy(r->mon[r->nmon++], at, sizeof at);
            }
            r->walls = true, r->nwall++;
        } else if (sscanf(l, "wait_ms %f", v) == 1 && v[0] >= 5 && v[0] <= 16)
            r->wait_us = (int)(v[0] * 1000);
        else if (sscanf(l, "trigger %d", &id) == 1 && id >= 5 && id <= 16)
            r->trigger_ch = id;
        else if (sscanf(l, "tag %d %f %f %f %f %f %f %f %f %f %f %f %f", &id, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10, v + 11) == 13 && r->ntag < AR_TAGS && id >= 0 && id < 100)
            r->tag_id[r->ntag] = id, memcpy(r->tag[r->ntag++], v, 48);
        else if (sscanf(l, "monster %15s %f %f %f %f %f %f %f", k, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6) == 8 && r->nmon < AR_MONS)
            r->mon_kind[r->nmon] = kind_of(k), r->mon_wall[r->nmon] = -1, memcpy(r->mon[r->nmon++], v, 28);
        else if (sscanf(l, "see %f %f %f %x", v, v + 1, v + 2, &mask) == 4 && r->nsee < 256)
            memcpy(r->see[r->nsee], v, 12), r->see_mask[r->nsee++] = mask;
    }
    fclose(f);
    r->ok = lens && r->ntag > 0;
    return r->ok;
}
/* "MK4-1", "mk41" and "4-1" are the same quad: its number counts. Without one, the whole name */
static bool same_quad(const char *a, const char *b) {
    char q[2][8] = {{0}};
    for (int k = 0; k < 2; k++) {
        int n = 0;
        for (const char *c = k ? b : a; *c && n < 7; c++)
            if (*c >= '0' && *c <= '9') q[k][n++] = *c;
    }
    return q[0][0] && q[1][0] ? !strcmp(q[0], q[1]) : !strcasecmp(a, b);
}
const ar_quad *ar_room_quad(ar_room *r, const char *name) {
    int q = 0;
    for (int i = 1; i < r->nquad; i++)
        if (name && *name && same_quad(r->quad[i].name, name)) q = i;
    if (r->quad[q].has_lens || r->quad[0].has_lens) r->lens = r->quad[r->quad[q].has_lens ? q : 0].lens;
    return &r->quad[q];
}
/* A frog face or a letter that hasn't been shown yet is still on the card. Fetching it while the card is busy with the DVR can hold everything up for
 * a third of a second. So load the whole program at the start, bit by bit, on a thread of its own, and keep it. */
static void *stay(void *arg) {
    char me[256], l[512];
    const ssize_t n = readlink("/proc/self/exe", me, sizeof me - 1);
    FILE *f = n > 0 ? fopen("/proc/self/maps", "r") : NULL;
    if (!f) return arg;
    me[n] = 0;
    while (fgets(l, sizeof l, f)) {
        unsigned long a, b;
        if (!strstr(l, me) || sscanf(l, "%lx-%lx", &a, &b) != 2) continue;
        for (; a < b; a += 262144) {   /* small bites: other threads must wait while one is being locked */
            mlock((const void *)a, b - a < 262144 ? b - a : 262144);
            usleep(2000);
        }
    }
    fclose(f);
    return arg;
}
void ar_stay_in_memory(void) {
    pthread_t t;
    if (!pthread_create(&t, NULL, stay, NULL)) pthread_detach(t);
}
