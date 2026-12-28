#include "ar/ar_game.h"
#include "fr0g_trigger.h"

#define OSD_GONE_MS 1000    // no OSD text at all for this long: let go
#define BLANK_MS 300        // the numbers may be missing this long, while the OSD is being redrawn
#define TAP_MS 350          // two pulls that start this close together change gun
#define APART_MS 200
#define ROWS 18
#define COLS 50

static uint16_t text[ROWS][COLS];                       // only the OSD's thread touches this
static int at_row = -1, at_end;                         // where the four numbers stand: the first one's row, and the column of their last digit
static volatile int osd_trig, osd_gun;                  // -1000 to 1000, about
static volatile bool found, two;                        // two: the gun has a switch of its own
static volatile uint32_t row_ms, bad_ms;
static uint32_t stamps[ROWS];
static uint32_t apart;                                  // since when the two differ. For a moment they always do, while one half has come in and the other hasn't

// "%5d" ending at column e. -1000 to 1000 is 1000 to 2000 us, but ELRS goes from 988 to 2012, and Betaflight prints that as it is
static bool number(const uint16_t *l, int e, int *v) {
    if (e < 4 || e >= COLS || l[e] < '0' || l[e] > '9' || (e + 1 < COLS && l[e + 1] != ' '))
        return false;
    int x = 0, m = 1, i = e;
    for (; i > e - 5 && l[i] >= '0' && l[i] <= '9'; i--, m *= 10)
        x += (l[i] - '0') * m;
    if (i > e - 5 && l[i] == '-')
        x = -x, i--;
    for (; i > e - 5; i--)
        if (l[i] != ' ')
            return false;
    *v = x;
    return x >= -1250 && x <= 1250;
}
static bool near(int a, int b) { return a - b <= 8 && b - a <= 8; }   // a channel can tremble by one or two
static bool four(int r, int e, uint32_t ms) {   // the trigger twice, the gun switch twice
    int v[4];
    for (int i = 0; i < 4; i++)
        if (!stamps[r+i] || ms-stamps[r+i]>=OSD_GONE_MS || !number(text[r + i], e, &v[i]))
            return false;
    if (!near(v[0], v[1]) || !near(v[2], v[3]))
        return false;
    if (at_row < 0 && v[0] > -900 && v[0] < 900)
        return false;   // to be found, the trigger must be at one end: four noughts in someone's OSD are no switches
    if (near(v[0], v[2]))
        apart = 0;
    else if (!apart)
        apart = ms;
    else if (ms - apart > APART_MS)
        two = true;
    osd_trig = v[0], osd_gun = v[2];
    row_ms=stamps[r];
    for(int i=1;i<4;i++) if(ms-stamps[r+i]>ms-row_ms) row_ms=stamps[r+i];
    return true;
}
void fr0g_trig_row(uint16_t *l, int n, int row, uint32_t ms) {
    ms = ms ? ms : 1;
    if (row < 0 || row >= ROWS)
        return;
    if(at_row>=0 && ms-row_ms>=OSD_GONE_MS) {
        at_row=-1; found=two=false; apart=bad_ms=0;
    }
    stamps[row]=ms;
    for (int i = 0; i < COLS; i++)
        text[row][i] = i < n ? l[i] : ' ';
    if (at_row >= 0 && row >= at_row && row < at_row + 4) {
        int v;
        if (four(at_row, at_end, ms))
            bad_ms = 0;
        else if (!bad_ms)
            bad_ms = ms;   // for a moment that is nothing: one half has come in, the other hasn't
        if (!bad_ms || ms - bad_ms < BLANK_MS) {
            for (int i = at_end - 4; i <= at_end && i < n && number(text[row], at_end, &v); i++)
                l[i] = ' ';
            return;
        }
        at_row = -1, found = two = false, apart = 0;   // they have moved or gone
    }
    if (at_row >= 0)
        return;
    for (int r = row > 3 ? row - 3 : 0; r <= row && r + 3 < ROWS; r++)
        for (int e = 4; e < COLS; e++)
            if (four(r, e, ms)) {
                at_row = r, at_end = e, bad_ms = 0, found = true;
                for (int i = e - 4; i <= e && i < n; i++)
                    l[i] = ' ';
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

// Where each of them is on the gun channel, -1..1. MK5-1's LEDs know three kinds of flash and go by the same channel: over .6 a strobe, round the middle a
// rocket, anything else one burst. So the guns that hammer away are at the top, the ones that go boom in the middle and the ones with one bang at the bottom
static const float PLACE[6] = {-1, 1, 0, -.88f, .92f, .12f};   // in the order of ag_weapon
/* Pocket S1 on an ordinary proportional channel, low to high. Hysteresis
 * keeps a stationary dial from oscillating on a slot boundary. */
static int dial(float w) {
    static int slot = -1;
    float x = (w + 1.f) * 4.5f;
    if (slot < 0 || x < slot - .09f || x >= slot + 1.09f)
        slot = x < 0 ? 0 : x >= AG_DIAL ? AG_DIAL-1 : (int)x;
    return AG_PLACE[slot];
}
static int by_switch(float w) {
    for (int i = 0; i < 6; i++)
        if (w - PLACE[i] < .04f && PLACE[i] - w < .04f)
            return i;
    return w > .6f ? 1 : w > -.3f && w < .3f ? 2 : 0;   // a plain switch with three places
}
static int after(int gun, const bool *can) {   // the next one that can shoot; if none can, simply the next
    int at = 0;
    bool any = false;
    for (int i = 0; i < AG_WEAPONS; i++) {
        any |= can[i];
        if (AG_ORDER[i] == gun)
            at = i;
    }
    for (int i = 1; i <= AG_WEAPONS; i++)
        if (can[AG_ORDER[(at + i) % AG_WEAPONS]] || !any)
            return AG_ORDER[(at + i) % AG_WEAPONS];
    return gun;
}
/* One gun on for every move of the switch: up, down, up... Two things must not count. The Pocket sends the last light used on this channel for as long as
 * the trigger is down, so nothing is looked at then and just after; and the first second, while the channels are still coming in one by one */
static int stepped(uint32_t ms, bool fire, float w, const bool *can, int held) {
    static int gun;
    static float at, cand;
    static uint32_t first, still, since;
    if (!first || ms - first < 1000) {
        first = first ? first : ms ? ms : 1, at = cand = w, still = ms;
        return gun;
    }
    if (fire)
        still = ms;
    if (fire || ms - still < 250 || (w - at < .1f && at - w < .1f)) {
        cand = at, since = ms;
        return gun;
    }
    if (w - cand >= .1f || cand - w >= .1f) {
        cand = w, since = ms;
        return gun;
    }
    if (ms - since < 70)
        return gun;
    at = w;
    return gun = after(held, can);
}
fr0g_trig_t fr0g_trig(uint32_t ms, bool radio, float trigger, float w, const bool *can, int held) {
    static int gun;
    static bool was, wait;             // wait: that pull changed the gun, so it doesn't fire
    static uint32_t pull_at;
    const uint32_t heard = row_ms, bad = bad_ms;   // the OSD's thread can be a moment ahead of `ms`
    const bool osd = found && (int32_t)(ms - heard) < OSD_GONE_MS && !(bad && (int32_t)(ms - bad) > BLANK_MS), down = osd && osd_trig > 300;
    if (radio) {
        const bool fire = trigger > .3f;
        if (osd)
            measure(ms, fire, down);
        gun = held == -2 ? dial(w) : held >= 0 ? stepped(ms, fire, w, can, held) : by_switch(w);
        was = down, wait = false, pull_at = 0;
        return (fr0g_trig_t){fire,w,held==-2,gun,1};
    }
    if (!osd) {
        was = wait = false, pull_at = 0;
        return (fr0g_trig_t){false,0,false,gun,0};
    }
    if (two) {
        gun = held == -2 ? dial((float)osd_gun / 1000) : by_switch((float)osd_gun / 1000), was = down, wait = false, pull_at = 0;
        return (fr0g_trig_t){down,(float)osd_gun/1000,held==-2,gun,2};
    }
    if (down && !was) {
        wait = pull_at && ms - pull_at < TAP_MS, pull_at = wait ? 0 : ms ? ms : 1;
        if (wait)
            gun = after(gun, can);
    }
    was = down;
    if (!down)
        wait = false;
    return (fr0g_trig_t){down && !wait,0,false,gun,2};
}
