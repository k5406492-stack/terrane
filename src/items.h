/* What you can carry (survival): blocks, and things that aren't blocks
 * (sticks, coal, ore pieces, picks). What a broken block gives, how long breaking takes
 * with what's in your hand, the bag of 24 slots and the recipes. Platform-free. */
#pragma once
#include <stdint.h>
#include "world.h"

/* Item numbers: 1 .. B_COUNT-1 are the blocks themselves; the rest start at ITEM_FIRST
 * (at 64 in saves before version 4: save.c). */
#define ITEM_FIRST 96
enum {
    I_STICK = ITEM_FIRST, I_COAL, I_AMBER, I_IRON, I_COPPER, I_CRYSTAL,
    I_WOOD_PICK, I_STONE_PICK, I_IRON_PICK,
    I_UMBRITE, I_UMBRITE_PICK,    /* part F: from the Hollow */
    I_WOOD_AXE, I_STONE_AXE, I_IRON_AXE, I_UMBRITE_AXE,
    I_WOOD_SPADE, I_STONE_SPADE, I_IRON_SPADE, I_UMBRITE_SPADE,
    I_WOOD_SWORD, I_STONE_SWORD, I_IRON_SWORD, I_UMBRITE_SWORD,
    I_END
};
#define ICON_COUNT (I_END - ITEM_FIRST)

#define STACK_MAX 64
#define HOTBAR_SLOTS 8
#define BAG_SLOTS 24          /* 0-7 the hotbar, 8-23 the backpack */
#define GRID_CELLS 9          /* the crafting grid, 3 x 3 */

typedef struct { uint8_t item, count; } Slot;

static inline int item_is_block(int i) { return i > B_AIR && i < B_COUNT; }
/* Is this a real item: a block you can hold (not air, water or a door's top half) or one of I_STICK..? */
int item_valid(int i);
const char *item_name(int i);
/* How many fit in a slot: 1 for tools, STACK_MAX for the rest. */
int item_stack(int i);

/* What breaking `block` gives (0: nothing). (x, y, z) picks the odd stick from leaves. */
int item_drop(int block, int x, int y, int z);
/* The pick a block needs: 0 none (hand is fine), 1 wood, 2 stone, 3 iron (4 umbrite: none
 * needs it, it is just the quickest). */
int block_needs(int block);
/* What kind of tool an item is, and its level in *level (1 wood .. 4 umbrite; 0: none). */
enum { TOOL_NONE, TOOL_PICK, TOOL_AXE, TOOL_SPADE, TOOL_SWORD };
int item_tool(int item, int *level);
/* How hard a blow with it is, in points of a creature's health (foes.h): 1 with bare hands. */
int item_blow(int item);
/* The tool that breaks `block` quicker (TOOL_NONE: none does). */
int block_tool(int block);
/* The pick level of what's held (0 for anything else). */
int item_pick(int item);
/* ms to break `block` with `held` in hand; -1 if it can't be broken with that. */
int break_ms(int block, int held);

/* The bag. inv_add puts n of item in (filling stacks of it first, then empty slots, hotbar
 * first) and returns how many didn't fit. */
int inv_add(Slot *inv, int item, int n);
int inv_room(const Slot *inv, int item);              /* how many more of item fit */
int inv_count(const Slot *inv, int want);             /* want may be a group (RG_...) */
void inv_take(Slot *inv, int want, int n);            /* takes from the backpack first */

/* Recipes. An ingredient may be a group: any log, any sand. */
enum { RG_ANY_LOG = 250, RG_ANY_SAND };
typedef struct {
    uint8_t item, count;          /* what you get */
    uint8_t need[3], need_n[3];   /* up to three ingredients (need 0: none) */
    const char *shape;            /* how they lie in the grid: nine of A, B, C (need[0..2])
                                   * and space, row by row; 0: any way round */
} Recipe;
extern const Recipe RECIPES[];
extern const int RECIPE_COUNT;
#define RECIPES_MAX 35        /* what the recipe book has room for */
const char *group_name(int want);                     /* "LOG", "SAND" or the item's name */
int recipe_ok(const Slot *inv, const Recipe *r);      /* the ingredients are there, and room */
int recipe_make(Slot *inv, const Recipe *r);          /* 0 made, -1 not */
/* The same, making what's missing first when it can be made (sticks for a pick, planks for
 * the sticks): 0 made, -1 not (nothing is changed then). */
int recipe_make_all_parts(Slot *inv, const Recipe *r);
enum { CAN_NOT, CAN_WITH_PARTS, CAN_NOW };
int recipe_can(const Slot *inv, const Recipe *r);

/* The crafting grid. */
void recipe_layout(const Recipe *r, uint8_t want[GRID_CELLS]);   /* what goes where (0: nothing) */
int grid_match(const Slot *grid);                     /* the recipe laid out there, or -1 */
/* Make the one laid out there, into the bag: 0 made, -1 nothing is laid out, -2 no room. */
int grid_make(Slot *inv, Slot *grid);
/* Everything in the grid back into the bag. There is always room (what's in the grid came
 * out of the bag, and grid_make keeps it so). Returns how many didn't fit: 0. */
int grid_return(Slot *inv, Slot *grid);
