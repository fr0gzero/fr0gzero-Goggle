#pragma once
// fr0gOS live AR: the game's sounds, as recordings from the headphone jack
#include <stdbool.h>
#include <stdint.h>
typedef enum { ARS_SHOT, ARS_RACK, ARS_THUD, ARS_HURT, ARS_DIE, ARS_BURST, ARS_SPOT, ARS_GOT, ARS_EMPTY, ARS_GAT, ARS_TELE, ARS_FIRE, ARS_BOOM, ARS_PAIN, ARS_GUN, ARS_LAUNCH, ARS_BLAST, ARS_BURN, ARS_SUPER, ARS_OPEN, ARS_LOAD, ARS_SHUT, ARS_PLASMA, ARS_BFG, ARS_BIG, ARS_ZAP, ARS_RAIL, ARS_ROAR, ARS_FALL, ARS_GATE, ARS_LAP, ARS_BEST, ARS_KINDS } ar_sound;
void fr0g_ar_snd_start(void);                                   // once
void fr0g_ar_snd_live(bool playing);                            // the game is on: the sound card is only held while it is
void fr0g_ar_snd_play(ar_sound s, int delay_ms, float volume);  // from any thread; never waits
void fr0g_ar_snd_mix(int16_t *out, int frames);                 // 48 kHz stereo; for the player thread and tests
bool fr0g_ar_snd_load(const char *path);                        // the recordings; for the player thread and tests
