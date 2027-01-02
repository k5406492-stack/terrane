/* What grows: wheat, carrots, potatoes, melons and pumpkins on tilled soil, reeds, saplings into trees. A look at each growing thing near you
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
#define FRUIT_S 300               /* and a grown stem has a melon or a pumpkin beside it */
#define KELP_S 300                /* kelp a block higher */
#define REEDS_S 600               /* reeds put by water, or cut, a block higher: up to three */

/* Leaves fall when no log holds them: each within LEAF_REACH steps through leaves of one. Those round
 * what was taken away wait here and are looked at one after another; where one falls, those round it wait. */
#define LEAF_REACH 6
#define LEAF_WAITS 192
#define LEAF_MS 90
typedef struct {
    struct { int32_t x, z; uint8_t y, realm; } at[LEAF_WAITS];
    int n, ms;
    uint32_t rng;
} Leaves;
void leaves_reset(Leaves *l, uint32_t seed);
/* (x, y, z) isn't what it was: the leaves round it wait to be looked at. */
void leaves_poke(Leaves *l, const World *w, int x, int y, int z);
/* 1: the leaves at (*x, *y, *z) have to fall (what they were in *was); the caller takes them away. */
int leaves_update(Leaves *l, const World *w, int dt_ms, int *x, int *y, int *z, Block *was);
/* Does a log hold the leaves there? */
int leaves_held(const World *w, int x, int y, int z);

/* A void bloom you planted grows up when there is room for it: 1. */
int growth_void(World *w, int x, int y, int z, uint32_t r);
void growth_reset(Growth *g, uint32_t seed);
/* rain: the open fields are watered. Returns how many blocks changed (each a world_edit). */
int growth_update(Growth *g, World *w, int x, int z, int rain, int dt_ms);
/* Is there water within 4 blocks of the soil at (x, y, z)? */
int growth_wet(const World *w, int x, int y, int z);
/* May a plant (a shaped block) stand on ground? */
int growth_holds(Block plant, Block ground);
/* A tree of this kind (SAP_*) from the sapling at (x, y, z): 1, or 0 with no room for it. */
/* A small fungus at (x, y, z) becomes a big one. 0: no room. */
int growth_fungus(World *w, int x, int y, int z, int blue, uint32_t r);
int growth_tree(World *w, int x, int y, int z, int kind, uint32_t rnd);
