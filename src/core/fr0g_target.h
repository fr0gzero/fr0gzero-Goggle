#pragma once
/* What differs between the goggles fr0gOS runs on, in one place. Constants, so the compiler leaves out what a goggle never uses. */
#if defined(HDZBOXPRO)
#define FR0G_ONLY_720 1   /* its panel is 1280 x 720: there is no 1080p layout, and no fonts, pictures or objects for one */
#define FR0G_LCD 1        /* nothing burns in, so the picture never has to shift. Every shift meant drawing the whole screen again */
#else
#define FR0G_ONLY_720 0
#define FR0G_LCD 0
#endif
