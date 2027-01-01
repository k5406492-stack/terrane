/* What 3.1 brought to find and to put up (S_TROVE and on, shapes.h): dark skulls, beacons, loose sand and what lies in
 * it, pots with pictures, the trials' cages and vaults. home.c hands these blocks on to here. Platform-free. */
#pragma once
#include "world.h"
#include "items.h"

struct Game;
#define LOOSE_MS 900                     /* a brush takes so long for each of the LOOSE_STEPS */

/* (as home_lay, home_laid, home_lost, home_use and home_hint) */
int trove_lay(struct Game *g, int item, int side, int against, int up, const char **note);
void trove_laid(struct Game *g, Block b, int x, int y, int z);
void trove_lost(struct Game *g, Block b, int x, int y, int z, int fall);
int trove_use(struct Game *g, Block b, int press);
const char *trove_hint(const struct Game *g, Block b);

/* Enter held with a brush in your hand: 1 if that was for it. */
int trove_brush(struct Game *g, int press, int dt);
/* What lies in the loose sand or gravel there, by the seed and by where it is (FIND_*, worldgen.h). */
Slot trove_find(uint32_t seed, int where, int x, int y, int z);
/* The pictures of a pot made of what lies in the grid (items.h, I_VASE): 4 bits a side. */
uint32_t vase_of_grid(const Slot *grid);
/* A pot the land came with: its pictures, and what is in it. */
int vase_wild(int x, int y, int z);
