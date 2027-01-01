/* What lies in the chests. A chest is a block like any other (B_CHEST); what is in it is
 * kept here, by where it stands, from the first time you change it. Before that it is worked
 * out: the chests the land comes with (worldgen.c) hold things that fit the place, from the
 * seed and the spot, and one you put down yourself is empty. Platform-free. */
#pragma once
#include <stdint.h>
#include "items.h"

#define PACK_Y 255                        /* what a donkey carries is one too, at (its number, PACK_Y, 0) of the surface */
#define CHEST_SLOTS 27                    /* three rows of nine */

typedef struct {
    int32_t x, z;
    uint8_t y, realm;
    Slot s[CHEST_SLOTS];
} Chest;

typedef struct {
    Chest *all;
    int n, cap;
} Chests;

/* what kind of place a chest of the land stands in, for what it holds */
enum { LOOT_WILD, LOOT_HOME, LOOT_STORE, LOOT_FORGE, LOOT_HOLLOW, LOOT_EMBER, LOOT_TREASURE, LOOT_WRECK,
       LOOT_MINE, LOOT_ROOM, LOOT_CITY /* 2.5: under the ground */, LOOT_STRONGHOLD, LOOT_END /* 2.7 */, LOOT_HOLD, LOOT_VAULT, LOOT_FAR_CITY /* 3.0 */,
       LOOT_TRIALS, LOOT_KEYED /* 3.1: a chest in the trial chambers, and what a vault there throws out */, LOOT_MANSION, LOOTS };
void chest_loot(uint32_t seed, int loot, int x, int y, int z, Slot s[CHEST_SLOTS]);

/* Which one stands there: its number, -1 if none is kept. */
int chests_find(const Chests *c, int realm, int x, int y, int z);
/* Keep one there (empty): its number, -1 if memory ran out. */
int chests_add(Chests *c, int realm, int x, int y, int z);
void chests_drop(Chests *c, int i);       /* the last one takes its number */
void chests_free(Chests *c);
/* Put all of s in the bag, if every bit of it and `also` (an item, 0 none) fits: 0, or -1
 * and nothing is moved. */
int chest_into_bag(const Slot s[CHEST_SLOTS], int also, Slot *inv);
