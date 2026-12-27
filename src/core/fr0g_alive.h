// A black box for live AR. AR/alive.txt: every few seconds, what the goggles see and which threads still turn. AR/crash.txt: where the program died
#ifndef FR0G_ALIVE_H
#define FR0G_ALIVE_H
#include <stdint.h>
enum { ALIVE_MAIN, ALIVE_WATCH, ALIVE_HUD, ALIVE_GAME, ALIVE_OSD, ALIVE_PACKET, ALIVE_N };   // main loop, signal watch, HUD, game, OSD rows received
extern volatile uint32_t fr0g_beat[ALIVE_N];
void fr0g_alive_crash(void);   // first thing in main: catch crashes
void fr0g_alive_start(void);
#endif
