/* Reads Cheello's Voxel Doom straight from the file he hands out (the .pk3, or the .zip it comes in), on the card, and makes AR/voxels.bin of it: only the
 * monsters and pick-ups the game uses. The download is only read, never changed, and nothing of it is part of this program. */
#ifndef AR_IMPORT_H
#define AR_IMPORT_H
#include <stdbool.h>
#include <stddef.h>
/* the first .pk3 or .zip in dir with "voxel" in its name. false: there is none */
bool ai_find(const char *dir, char *path, size_t n);
/* takes a while (half a minute or so on the goggles). *percent counts up while it works. out is only replaced when everything went well.
 * NULL = done, else what went wrong, in a few words */
const char *ai_import(const char *src, const char *out, volatile int *percent);
#endif
