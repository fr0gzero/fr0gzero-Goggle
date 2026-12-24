#include "fr0g_trigger.h"

#define OSD_GONE_MS 1000    // no OSD text at all for this long: let go
#define TAP_MS 350          // two pulls that start this close together change gun
#define MIDDLE_MS 250       // a three-position switch only runs through its middle; held there it means it

static volatile int seen;               // the profile, 1 to 3; 0 = never seen
static volatile uint32_t row_ms, seen_ms;

void fr0g_trig_row(uint16_t *l, int n, bool hide, uint32_t ms) {
    row_ms = ms ? ms : 1;
    for (int i = 0; i + 4 < n; i++) {
        if (l[i] != 'O' || l[i + 1] != 'S' || l[i + 2] != 'D' || l[i + 3] != '_' || l[i + 4] < '1' || l[i + 4] > '3')
            continue;
        if (i + 5 < n && l[i + 5] != ' ')
            continue;
        const int s = l[i + 4] - '0';
        if (s != seen)
            seen_ms = ms, seen = s;
        for (int k = 0; k < 5 && hide; k++)
            l[i + k] = ' ';
        return;
    }
}

static int lag_n, lag_sum, lag_max;
static void measure(uint32_t ms, bool radio, bool osd) {   // both ways in at once: how far behind is the OSD?
    static bool was_r, was_o;
    static uint32_t at;
    static bool to;
    if (radio != was_r)
        at = ms ? ms : 1, to = radio;
    if (osd != was_o && at && osd == to) {
        const int d = (int)(ms - at);
        if (d < 1500)
            lag_n++, lag_sum += d, lag_max = d > lag_max ? d : lag_max;
        at = 0;
    }
    was_r = radio, was_o = osd;
}
bool fr0g_trig_lag(int *mean, int *worst, int *n) {
    if (!lag_n)
        return false;
    *mean = lag_sum / lag_n, *worst = lag_max, *n = lag_n;
    return true;
}

fr0g_trig_t fr0g_trig(uint32_t ms, bool radio, float trigger, float w, const int ammo[3]) {
    static int gun;
    static bool was, wait;             // wait: that pull changed the gun, so it doesn't fire
    static uint32_t pull_at, changed;
    const bool osd = seen && row_ms && ms - row_ms < OSD_GONE_MS, down = osd && seen == 3;
    if (radio) {
        const bool fire = trigger > .3f;
        if (osd)
            measure(ms, fire, down);
        // the right trim: left 2000 = minigun, right 1508 = rocket launcher, anything else = shotgun. MK5-1's LEDs go by the very same rule
        gun = w > .6f ? 1 : w > -.3f && w < .3f ? 2 : 0;
        was = down, wait = false, pull_at = 0;
        return (fr0g_trig_t){fire, gun, 1};
    }
    if (!osd) {
        was = wait = false, pull_at = 0;
        return (fr0g_trig_t){false, gun, 0};
    }
    bool next = false;
    if (down && !was) {
        next = pull_at && ms - pull_at < TAP_MS;
        wait = next, pull_at = next ? 0 : ms ? ms : 1;
    }
    was = down;
    if (!down)
        wait = false;
    if (seen == 2 && ms - seen_ms >= MIDDLE_MS && changed != seen_ms)
        next = true, changed = seen_ms;   // once each time it is put there
    if (next)
        for (int i = 1; i <= 3; i++) {    // the next one with something in it; if all are empty, simply the next
            const int g = (gun + i) % 3;
            if (ammo[g] || !(ammo[0] | ammo[1] | ammo[2])) { gun = g; break; }
        }
    return (fr0g_trig_t){down && !wait, gun, 2};
}
