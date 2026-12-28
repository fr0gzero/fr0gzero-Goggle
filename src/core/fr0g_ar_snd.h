#pragma once
// fr0gOS live AR: the game's sounds, as recordings from the headphone jack
#include <stdbool.h>
#include <stdint.h>
typedef enum { ARS_SHOT, ARS_RACK, ARS_THUD, ARS_HURT, ARS_DIE, ARS_BURST, ARS_SPOT, ARS_GOT, ARS_EMPTY, ARS_GAT, ARS_TELE, ARS_FIRE, ARS_BOOM, ARS_PAIN, ARS_GUN, ARS_LAUNCH, ARS_BLAST, ARS_BURN, ARS_SUPER, ARS_OPEN, ARS_LOAD, ARS_SHUT, ARS_PLASMA, ARS_BFG, ARS_BIG, ARS_ZAP, ARS_RAIL, ARS_ROAR, ARS_FALL, ARS_GATE, ARS_LAP, ARS_BEST, ARS_KINDS } ar_sound;
typedef enum { ARM_SEE, ARM_PAIN, ARM_DIE, ARM_ATTACK, ARM_BITE, ARM_KINDS } ar_voice;
void fr0g_ar_snd_start(int music, bool dvr_music, int boss);    // once. music: how loud, percent; dvr_music: in the recording as well; boss: who plays him (ar_cast.h)
void fr0g_ar_snd_ready(void);                                   // often, while the game could start any moment: the sound card is held from then on
void fr0g_ar_snd_live(bool playing);                            // the game is on: the sound card is only held while it is
void fr0g_ar_snd_play(ar_sound s, int delay_ms, float volume);  // from any thread; never waits
void fr0g_ar_snd_mix(int16_t *out, int16_t *rec, int frames);   // 48 kHz stereo; rec: what goes into the recording, or NULL. For the player thread and tests
void fr0g_ar_snd_volume(int music);                             // percent, any time; 0 = no music
void fr0g_ar_snd_music(int song);                               // ar_mus.h; -1 = none
bool fr0g_ar_snd_doom(void);                                    // the sounds are Doom's own, from the file on the card
bool fr0g_ar_snd_voice(int actor, ar_voice v, int delay_ms, float volume);   // what this monster (ar_cast.h) says; false = we haven't got it
void fr0g_ar_snd_saw(void);                                     // the chainsaw bites
bool fr0g_ar_snd_load(const char *path);                        // the recordings; for the player thread and tests
