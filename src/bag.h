/* The Tab screen. Survival: the recipe book, the crafting grid with what it makes, and the
 * bag. Creative: every block, to put in the picked hotbar slot.
 *
 * Keys: the arrows go to the next box that way; Enter picks a stack up, puts it down, or
 * makes the recipe picked (in the book straight from the bag, making missing parts first;
 * at the result from what lies in the grid); times makes as many as can be, or sends a
 * stack across the bag; with a stack picked up, plus puts down one and divide half.
 *
 * Armour goes on in the four slots beside what the grid makes (times on it, or Enter with it in
 * your hand, puts it on). There are more recipes than rows: the book moves with the cursor.
 *
 * The bag has a grid of 2 x 2; at a workbench (g->bench) it is 3 x 3, for what is bigger.
 *
 * At a furnace (g->oven) it is its three slots over the bag, and at a rune table (g->runes)
 * three runes for what you hold. At a brewing stand (g->stand) it is three bottles, what goes into
 * them, and the ember powder that burns under it.
 *
 * With a chest open (g->chest) it is the chest over the bag, in both modes, and times sends a
 * stack from one to the other. */
#pragma once
#include "game.h"

/* where the cursor (g->bag_cur) is: a recipe, or one of these and on */
enum {
    BAG_AT_SLOTS = RECIPES_MAX,                    /* 36: three rows of backpack, then the hotbar */
    BAG_AT_GRID = BAG_AT_SLOTS + BAG_SLOTS,
    BAG_AT_RESULT = BAG_AT_GRID + GRID_CELLS,
    BAG_AT_CHEST = BAG_AT_RESULT + 1,     /* 27, while a chest is open: three rows of 9 */
    BAG_AT_WORN = BAG_AT_CHEST + CHEST_SLOTS,
    BAG_AT_OVEN = BAG_AT_WORN + WORN_SLOTS,     /* OVEN_IN .. */
    BAG_AT_STAND = BAG_AT_OVEN + OVEN_SLOTS,    /* three bottles, BREW_IN, BREW_FUEL (brew.h) */
    BAG_AT_END = BAG_AT_STAND + BREW_SLOTS
};
/* what is picked up (g->bag_held): a bag slot, BAG_SLOTS and on: the grid's, or
 * BAG_SLOTS + GRID_CELLS and on: the open chest's, then what you wear, the furnace's, the stand's */

void bag_update(Game *g, const Input *in);
/* Drawn on the picture under it (bag_draw covers all it drew before). */
void bag_draw(Game *g, uint16_t *fb);
/* All that bag_draw shows, as a number: the same, the same picture. */
uint32_t bag_key(const Game *g);
/* Close it: what lies in the grid goes back in the bag. */
void bag_close(Game *g);
/* Creative's list: every block and thing you can hold, in order (at most 256). Returns how many. */
int bag_creative_blocks(Item *out);
/* ... and only the part under one of its tabs (g->all_tab; times and divide go through them). */
enum { TAB_ALL, TAB_BLOCKS, TAB_TOOLS, TAB_FOOD, TAB_REST, ALL_TABS };
#define ALL_TABS ALL_TABS
int bag_creative_tab(int tab, Item *out);
/* What the rune table offers for item now, k 0 .. 2: the enchantment (0: none fits), and the
 * level it asks for, the levels and the crystals it takes. */
typedef struct { uint8_t enchant; int from, levels, crystals; } Rune;
Rune bag_rune(const Game *g, int item, int k);
/* What one of the folk trades, by its work (JOB_*): TRADES of them, each `wants` of want for
 * `gives` of give; amber is their money. */
typedef struct { Item want; uint8_t wants; Item give; uint8_t gives; } Trade;
extern const Trade BAG_TRADES[FOLK_JOBS][TRADES];
