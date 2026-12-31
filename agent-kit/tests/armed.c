// Host test of the kit's own logic: how it decides that the quad is armed. Run agent-kit/tests/run.sh
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../files/src/core/fr0g_kit.c"

static uint64_t now = 1000000;
uint64_t ar_now_us(void) { return now; }
#if KIT_MONSTERS   // the game's own parts that a row passes through
volatile bool fr0g_ar_osd_trigger;
uint32_t time_ms(void) { return (uint32_t)(now / 1000); }
void fr0g_trig_row(uint16_t *line, int n, int row, uint32_t ms) { (void)line, (void)n, (void)row, (void)ms; }
#endif

static void say(int row, const char *text) {
    uint16_t line[50];
    for (int i = 0; i < 50; i++)
        line[i] = ' ';
    for (int i = 0; text[i] && 10 + i < 50; i++)
        line[10 + i] = (uint16_t)text[i];
    kit_osd_row(line, 50, row);
}
static void fr0g_row(int flags) {   // the data row of fr0g's own Betaflight build
    uint16_t line[50];
    for (int i = 0; i < 50; i++)
        line[i] = 0x130;
    line[23] = 0x1fd, line[23 + 13] = (uint16_t)(0x130 + flags);
    kit_osd_row(line, 50, 17);
}
static void forget(void) {
    fr0g_at = 0, rec_state = -1, osd_seen = false, cfg.armed = A_AUTO;
    memset((void *)said_at, 0, sizeof said_at);
}

int main(void) {
    forget();
    assert(armed_now() == -1);   // nothing heard

    say(9, "DISARMED");
    assert(armed_now() == 0);
    say(9, "");                  // the text goes when the quad arms
    assert(armed_now() == 1);
    say(3, "--- STATS ---");
    assert(armed_now() == 0);
    say(3, "4.01V");
    assert(armed_now() == 1);

    kit_rec_switch(0);           // the record switch counts before the OSD text
    assert(armed_now() == 0);
    say(9, "DISARMED");
    kit_rec_switch(1);
    assert(armed_now() == 1);

    fr0g_row(0);                 // and fr0g's own data row before both, while it is fresh
    assert(armed_now() == 0);
    fr0g_row(1);
    assert(armed_now() == 1);
    now += 3000000;
    kit_rec_switch(0);
    assert(armed_now() == 0);

    forget(), cfg.armed = A_SWITCH;
    say(9, "DISARMED");
    assert(armed_now() == 0 && rec_state == -1);
    kit_rec_switch(1);
    assert(armed_now() == 1);
    forget(), cfg.armed = A_OSD;
    kit_rec_switch(0);
    say(9, "DISARMED");
    assert(armed_now() == 0);
    say(9, "");
    assert(armed_now() == 1);
    forget(), cfg.armed = A_ALWAYS;
    say(9, "DISARMED");
    assert(armed_now() == 1);
    forget(), cfg.armed = A_FR0G;
    assert(armed_now() == 0);

    forget();                    // a DISARMED row that is never drawn again stops counting once other rows have kept coming
    say(9, "DISARMED");
    now += 1500000, say(2, "4.01V");
    assert(armed_now() == 0);
    now += 1000000, say(2, "4.01V");
    assert(armed_now() == 1);
    forget();                    // but losing the video (no rows at all) changes nothing
    say(9, "DISARMED");
    now += 60000000;
    assert(armed_now() == 0);

    forget();                    // a row outside the screen is ignored
    say(-1, "DISARMED"), say(40, "DISARMED");
    assert(armed_now() == -1);
    puts("armed: all passed");
    return 0;
}
