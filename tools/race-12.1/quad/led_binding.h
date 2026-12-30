#ifndef FR0G_LED_BINDING_H
#define FR0G_LED_BINDING_H
#include <stdint.h>
#include <stdbool.h>
/* Bench integration boundary for Betaflight. Map the proportional S1 / CH10
 * output to one of seven visual effects. This code has no FC I/O, mixer,
 * pin, DMA, arm-state or motor dependencies. A caller must supply a fresh
 * normalized channel and use the board's own, verified LED colour routine. */
typedef enum { LIGHT_NONE, LIGHT_SAW, LIGHT_SHOTGUN, LIGHT_SUPER, LIGHT_MINIGUN,
               LIGHT_ROCKET, LIGHT_PLASMA, LIGHT_BFG } frog_light;
typedef struct { int slot; } frog_dial;
static inline frog_light frog_light_select(frog_dial *dial,int ch10,bool valid) {
    static const frog_light map[9] = {LIGHT_SAW,LIGHT_SHOTGUN,LIGHT_SUPER,LIGHT_MINIGUN,
        LIGHT_ROCKET,LIGHT_PLASMA,LIGHT_PLASMA,LIGHT_BFG,LIGHT_BFG};
    if (!valid || ch10 < -1024 || ch10 > 1024) {
        dial->slot=0;
        return LIGHT_NONE;
    }
    /* Slot 0 is invalid. Compare at the same .027-slot margin as ag_scroll.
     * 9*(ch10+1024) / 2048 yields the normalized zero-based wheel position. */
    const int q=(ch10+1024)*9, k=dial->slot-1;
    if (k<0 || k>8 || q*1000<(k*1000-27)*2048 || q*1000>=((k+1)*1000+27)*2048)
        dial->slot=q==18432?9:q/2048+1;
    return map[dial->slot-1];
}
#endif

