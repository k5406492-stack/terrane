/* What grows: wheat on tilled soil, saplings into trees. A look at each growing thing near you
 * once a second, with a throw of the dice, so nothing is kept for them. Platform-free. */
#pragma once
#include <stdint.h>
#include "world.h"

typedef struct {
    uint32_t rng;
    int ms;
} Growth;

#define WHEAT_STAGE_S 300         /* seconds a stage takes on wet soil, about; twice on dry */
#define WART_STAGE_S 600          /* and of the wart, which needs neither */
#define SAPLING_S 900             /* until a sapling is a tree, where it has room */

void growth_reset(Growth *g, uint32_t seed);
/* rain: the open fields are watered. Returns how many blocks changed (each a world_edit). */
int growth_update(Growth *g, World *w, int x, int z, int rain, int dt_ms);
/* Is there water within 4 blocks of the soil at (x, y, z)? */
int growth_wet(const World *w, int x, int y, int z);
/* May a plant (a shaped block) stand on ground? */
int growth_holds(Block plant, Block ground);
/* A tree of this kind (SAP_*) from the sapling at (x, y, z): 1, or 0 with no room for it. */
int growth_tree(World *w, int x, int y, int z, int kind, uint32_t rnd);
