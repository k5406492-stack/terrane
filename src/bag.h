/* The Tab screen. Survival: the recipe book, the crafting grid with what it makes, and the
 * bag. Creative: every block, to put in the picked hotbar slot.
 *
 * Keys: the arrows go to the next box that way; Enter picks a stack up, puts it down, or
 * makes the recipe picked (in the book straight from the bag, making missing parts first;
 * at the result from what lies in the grid); times makes as many as can be, or sends a
 * stack across the bag; with a stack picked up, plus puts down one and divide half.
 *
 * With a chest open (g->chest) it is the chest over the bag, in both modes, and times sends a
 * stack from one to the other. */
#pragma once
#include "game.h"

/* where the cursor (g->bag_cur) is: a recipe, or one of these and on */
enum {
    BAG_AT_SLOTS = 40,                    /* 24: two rows of backpack, then the hotbar */
    BAG_AT_GRID = BAG_AT_SLOTS + BAG_SLOTS,
    BAG_AT_RESULT = BAG_AT_GRID + GRID_CELLS,
    BAG_AT_CHEST = BAG_AT_RESULT + 1,     /* 24, while a chest is open: three rows of 8 */
    BAG_AT_END = BAG_AT_CHEST + CHEST_SLOTS
};
/* what is picked up (g->bag_held): a bag slot, BAG_SLOTS and on: the grid's, or
 * BAG_SLOTS + GRID_CELLS and on: the open chest's */

void bag_update(Game *g, const Input *in);
/* Drawn on the picture under it (bag_draw covers all it drew before). */
void bag_draw(Game *g, uint16_t *fb);
/* All that bag_draw shows, as a number: the same, the same picture. */
uint32_t bag_key(const Game *g);
/* Close it: what lies in the grid goes back in the bag. */
void bag_close(Game *g);
/* Creative's list: every block you can hold, in order. Returns how many. */
int bag_creative_blocks(uint8_t *out);
