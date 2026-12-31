// 13.0: do the shots go where the crosshair is drawn? The real game with a real room file: the camera looks at one monster and tilts slowly past him, and at every tilt he gets one shot.
// Usage: aim <room.txt> <art.bin> <folder with a Doom file> <quad>. aim.sh builds it
#include <assert.h>
#define layer game_layer
#include "ar/ar_game.c"
#undef layer
#undef W
#undef H
#include "core/fr0g_ar_show.c"
static ar_se3 look_at(const float at[3], float az, float far_, float up, float tilt) {   // from so far off, tilt: how far above him the camera's middle points
    const float E[3] = {at[0] + sinf(az) * far_, at[1] + up, at[2] + cosf(az) * far_};
    const float pitch = atan2f(-up, far_) + tilt, s = sinf(az), c = cosf(az), a = sinf(pitch), b = cosf(pitch);
    const float X[3] = {c, 0, -s}, Z[3] = {-s * b, a, -c * b}, Y[3] = {-(X[1] * Z[2] - X[2] * Z[1]), -(X[2] * Z[0] - X[0] * Z[2]), -(X[0] * Z[1] - X[1] * Z[0])};
    ar_se3 p;
    memcpy(p.R, X, 12), memcpy(p.R + 3, Y, 12), memcpy(p.R + 6, Z, 12);
    if (p.R[4] > 0) for (int i = 3; i < 6; i++) p.R[i] = -p.R[i];
    for (int i = 0; i < 3; i++) p.t[i] = -(p.R[3 * i] * E[0] + p.R[3 * i + 1] * E[1] + p.R[3 * i + 2] * E[2]);
    return p;
}
int main(int c, char **v) {
    assert(c > 4 && ar_room_load(&room, v[1]));
    ar_room_quad(&room, v[4]);
    plane = calloc(GW * GH, 4);
    ag_init(&game, &room.lens, GX0, 0, room.up, room.unit);
    game.flat = true, game.gun = true;
    int bed = -1;
    for (int i = 0; i < room.nmon; i++) {
        ag_add(&game, (ag_kind)room.mon_kind[i], room.mon[i], room.mon[i] + 3, room.mon[i][6]);
        ag_monster *m = &game.m[i];
        m->wall = room.mon_wall[i], m->through = room.mon_through[i], m->turns = room.mon_turns[i], m->any = room.mon_any[i];
        ag_size(&game, i, room.mon_scale[i]), memcpy(m->fit, room.mon_fit[i], sizeof m->fit), ag_spot(&game, i, room.mon_spot[i], room.mon_free[i]);
        if (room.mon_life[i] > 0) ag_life(&game, i, room.mon_life[i]);
        for (int j = 0; j < room.ntag; j++) if (room.tag_wall[j] == m->wall) ag_cast(&game, i, room.tag_id[j]);
        if (room.mon_pack[i]) ag_pack(&game, i, room.mon_pack[i]), bed = i;
    }
    const char *dir[1] = {v[3]};
    assert(ag_art_load(v[2]) && ag_doom_load(dir, 1));
    ag_looks(&game);
    static ar_game start;
    start = game;
    const int aim_row = 2 * AR_AIM_Y(GH);
    int wrong = 0;
    for (int who = 0; who < 2; who++) {
        const int id = who ? 0 : bed;
        if (id < 0) continue;
        int first = 9999, last = -1, shots = 0, hits = 0;
        for (float tilt = -.35f; tilt < .55f; tilt += .01f) {
            game = start;
            ag_monster *m = &game.m[id];
            const float size = m->tall / room.unit;
            float at[3], top[3], feet[3];
            where(&game, id, 1000, at);
            for (int k = 0; k < 3; k++) feet[k] = at[k] + game.up[k] * m->tall * .1f, top[k] = at[k] + game.up[k] * m->tall * .8f, at[k] += game.up[k] * m->tall * .45f;
            const float far_ = LV_MAX(.55f, size * 1.6f) * room.unit;
            const ar_se3 p = look_at(at, atan2f(m->pack ? at[0] : 0, m->pack ? at[2] : 1), far_, .05f * room.unit, tilt);
            float u, y0, y1;
            if (!ar_project(&room.lens, &p, top, &u, &y0) || !ar_project(&room.lens, &p, feet, &u, &y1)) continue;
            game.wall = m->wall;
            ad_plane pl = {plane, GW, {GX0, 0, GX1, GH}};
            uint32_t ms = 1000;
            for (int f = 0; f < 150; f++, ms += 17) game.wall = m->wall, game.ncard = game.nbox = 0, ag_frame(&game, ms, &p, false, GW / 2, AR_AIM_Y(GH), &pl);
            const uint32_t was = game.landed + game.kills;
            for (int f = 0; f < 12; f++, ms += 17) game.wall = m->wall, game.ncard = game.nbox = 0, ag_frame(&game, ms, &p, f < 2, GW / 2, AR_AIM_Y(GH), &pl);
            const bool on = 2 * y0 < aim_row && 2 * y1 > aim_row, hit = game.landed + game.kills > was;
            shots++, hits += hit;
            if (hit) first = LV_MIN(first, (int)(y0 + y1)), last = LV_MAX(last, (int)(y0 + y1));
            if (on && !hit) wrong++, printf("BAD: the crosshair is on him (rows %.0f to %.0f) and the shot missed\n", 2 * y0, 2 * y1);
            const float away = 2 * (y1 - y0);
            if (hit && (2 * y1 + away * .6f < aim_row || 2 * y0 - away * .6f > aim_row)) wrong++, printf("BAD: hit from %.0f rows away\n", fmaxf(aim_row - 2 * y1, 2 * y0 - aim_row));
        }
        printf("%s: %d shots, %d hit. His middle was on rows %d to %d when they did, the crosshair is on row %d of 720\n", who ? "somebody at a wall" : "the one under the bed", shots, hits, first, last, aim_row);
        wrong += !hits;
    }
    printf("%s\n", wrong ? "FAILED" : "all good");
    return wrong;
}
