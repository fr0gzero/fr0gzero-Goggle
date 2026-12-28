#ifndef AR_CAST_H
#define AR_CAST_H
/* IDs in the FRV2 model directory. Geometry and wound masks stay independent. */
enum ag_actor {
    A_LEGACY, A_CACO, A_PAIN, A_SOUL, A_SHOT, A_ZOMBIE, A_IMP, A_SPIDER, A_HEAVY,
    A_KNIGHT, A_BARON, A_DEMON, A_SPECTRE, A_ARACH, A_REVENANT, A_MANCUBUS,
    A_VILE, A_CYBER, A_SS, A_ITEMS, A_COUNT
};
enum ag_item { ITEM_KEY=9, ITEM_RAGE, ITEM_CLIP, ITEM_MISSILE, ITEM_GUN };
#endif
