/* What Doom does when a level is done: how many you got, how long it took, and on to the next. All of its pictures come from DOOM1.WAD on the card, and one page
 * makes way for the next the way Doom's do: it melts, in strips, down the screen. Nothing in here touches the game or the screen by itself */
#ifndef AR_TALLY_H
#define AR_TALLY_H
#include "ar_wad.h"
enum { AT_W = 320, AT_H = 200, AT_ACTORS = 20, AT_GUNS = 9, AT_BEST = 5 };
typedef struct {
    int kills, shots, landed, rams, hurt, deaths, dropped, taken, streak, run, boss, soul;
    uint32_t score, secs;
    int by_actor[AT_ACTORS], by_gun[AT_GUNS];
} at_stats;
typedef struct { uint32_t score; int kills, hits, secs; } at_line;   /* hits: percent */
typedef enum { ATS_NONE, ATS_TICK, ATS_BANG, ATS_NEXT, ATS_MELT } at_sound;
bool at_load(aw_wads *w, const char *scores, int boss);   /* slow. boss: who plays him (ar_cast.h) */
bool at_ready(void);
void at_show(const at_stats *s, int level, int next, uint32_t ms);   /* level, next: 0..8, E1M1 to E1M9. The score goes on the card */
void at_leave(uint32_t ms, bool quick);
bool at_up(void);                                                    /* on the screen, or on its way off */
/* a step; pull: the trigger has just gone down. out: AT_W x AT_H pixels, 0 = see through; true if any of them changed */
bool at_step(uint32_t ms, bool pull, uint32_t *out, int stride, at_sound *snd);
#endif
