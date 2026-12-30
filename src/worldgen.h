/* Making the world from a seed, a chunk at a time: sixteen biomes, hills,
 * lakes, beaches, layers of rock, caves, ore, trees and buildings.
 *
 * Every block is worked out from its position and the seed alone (things that reach
 * across chunk borders, like trees, are worked out from their own position), so chunks
 * can be made in any order and always come out the same. Integer maths only, so a seed
 * gives the same world on the PC and the calculator. */
#pragma once
#include "world.h"

/* Start a world from seed: empty the window and make it around the spawn point. */
void worldgen(World *w, uint32_t seed);
/* The same, but keep the changes already remembered (a saved world) and make the window
 * around block column (x, z) instead. */
void worldgen_at(World *w, uint32_t seed, int x, int z);

/* The Netherglow's floor height at (x, z): the first open block over its cinder (part F). */
int worldgen_hollow_floor(uint32_t seed, int x, int z);

/* The ember world's (2.0): lava stands up to EMBER_LAVA; at (x, z) the first open block over its
 * ground (under the lava, or in it, where that is lower) and the first of its rock sky. */
#define EMBER_LAVA 10
int worldgen_ember_floor(uint32_t seed, int x, int z, int *ceil);
/* The fortress of 128 x 128 area (ax, az), if it has one: its middle, and its floor's height. */
#define FORT_FLOOR 24
int worldgen_fortress(uint32_t seed, int ax, int az, int *x, int *z);

/* The World's End (2.7): the great island is level at END_FLOOR (the first open block) round the
 * fountain at (0, 0); you arrive at (END_X, END_Z). The first open block over its rock at (x, z)
 * (without towers and pillars; the great island only), -1 for the void; and pillar i's middle, y
 * over its top, and its reach (returned). */
#define END_FLOOR 28
#define END_X 40
#define END_Z 0
#define END_PILLARS 8
int worldgen_end_floor(uint32_t seed, int x, int z);
int worldgen_end_pillar(uint32_t seed, int i, int *x, int *y, int *z);

/* What kind of place (LOOT_*, chests.h) a chest the land came with at (x, z) stands in. */
int worldgen_loot(uint32_t seed, int realm, int x, int y, int z);
/* The kind of cave under (x, z) (under_gen.h), and what kind of place (LOOT_*) is at height wy, the Deeps' below 0. */
enum { UNDER_PLAIN, UNDER_LUSH, UNDER_DRIP, UNDER_DARK };
#define DARK_TOP (-6)                   /* the dark is only below this */
int worldgen_under(uint32_t seed, int x, int z);
int worldgen_under_place(uint32_t seed, int x, int wy, int z);
/* The middle of stronghold n's gate (hold_gen.h), at its floor; 0: there are no more. wy as above. */
int worldgen_stronghold(uint32_t seed, int n, int *x, int *wy, int *z);

/* Areas of 64 x 64 blocks that never get a village: a world from before there were any keeps
 * the land you built on. For the world in use; a new one starts with none. */
#define AREA_LOG 6
int worldgen_keep_land(int ax, int az);        /* 0, or -1 if memory ran out */
void worldgen_free_land(void);                 /* forget them all */
int worldgen_kept_land(void);                  /* how many */
void worldgen_kept_area(int i, int *ax, int *az);

/* Make chunk (cx, cz) in its slot (from the surface's or the Netherglow's generator, by
 * w->realm), then put back the player's changes in it. */
void worldgen_chunk(World *w, int cx, int cz);

/* Move the window to centre on block column (x, z): makes up to max of the chunks it
 * still needs, nearest first (first finishing a half-made one). Returns how many it
 * finished. max 1 is a frame's share: half a chunk (the next call makes the other half),
 * or a whole one if it lies within 64 blocks, so a ray never meets a half-made chunk; the
 * chunks it makes are otherwise at least 64 blocks from (x, z), out of reach of the rays.
 * A half-made chunk counts as not loaded. */
int world_stream(World *w, int x, int z, int max);

/* The chunks a cave's rays can reach from (x, z), made at once: for crossing to or from the
 * Deeps (after world_forget_window). */
void world_stream_near(World *w, int x, int z);

/* Is a chunk half made (world_stream with max 1)? */
int world_stream_busy(const World *w);

/* A dry, open grass spot near where the world was started: feet position. */
void world_spawn(const World *w, fix *x, fix *y, fix *z);

/* Height of the ground (top solid or water-floor block) in column x,z; -1 if none. */
int world_ground(const World *w, int x, int z);

/* What makes the land at (x, z), from the seed alone: for tests and tools. */
enum { REGION_TEMPERATE, REGION_DRY, REGION_COLD, REGION_MARSH, REGION_SAVANNA,
       REGION_RAINFOREST, REGION_AUTUMN, REGION_PALE_WOODS, REGION_HIGHLANDS, REGION_CANYON,
       REGION_COAST,
       /* only in the rich land: */
       REGION_MEADOW, REGION_DARK_WOODS, REGION_BLOSSOM, REGION_TOADSTOOL, REGION_SPIRES, REGIONS };
int worldgen_height(uint32_t seed, int x, int z);
/* Which land the world in use has: the first (until 2026-12-22), the wide one (until 2.0) or
 * the rich one: the wide land's shapes with five more biomes, small plants, pumpkins, melons,
 * ore for sparks and gold, and lava deep down. A saved world keeps the one it was made with; a
 * new one gets LAND_NEW. The save keeps the number.
 *
 * The lush one (2026-12-27) has the rich land's shapes and biomes, thick with grass, ferns and
 * flowers, canes along the shores, bigger trees and more kinds of buildings.
 *
 * The deep one (2.5) has the lush one's land with new caves in it, which run on into the Deeps
 * (world.h). The Deeps lie under every world; in an older one you have to dig your way there. */
enum { LAND_FIRST, LAND_WIDE, LAND_RICH, LAND_LUSH, LAND_DEEP, LAND_KINDS, LAND_NEW = LAND_DEEP };
void worldgen_set_land(int kind);
int worldgen_land_kind(void);
/* The same before any village levelled it (village.c asks this to see where one fits). */
int worldgen_land(uint32_t seed, int x, int z, int *region);
/* The far land (far.h): tile (tx, tz) of 8 x 8 cells of 2^log x 2^log blocks, a cell a
 * sample of the column in its middle, from the seed alone: the ground (or the water or ice
 * on it) and the crowns of the trees the world has there. No caves, plants, buildings or
 * changed blocks. Row z of the tile goes to cell + z * stride; returns the highest surface
 * (y + 1). */
int worldgen_far_tile(uint32_t seed, int tx, int tz, int log, uint32_t *cell, int stride);
/* Only its rows j0 to j1 - 1 (the same cells in the same places), and the highest in them. */
int worldgen_far_rows(uint32_t seed, int tx, int tz, int log, uint32_t *cell, int stride, int j0, int j1);
int worldgen_region(uint32_t seed, int x, int z);      /* the biome: REGION_* */
const char *worldgen_region_name(int region);
/* The building in 64 x 64 area (rx, rz), if it has one: its kind, first corner and floor. */
enum { SITE_TOWER = 1, SITE_RUINS, SITE_CABIN, SITE_WELL, SITE_SHRINE, SITE_VAULT,
       SITE_STILT_HUT, SITE_DWELLING, SITE_LIGHTHOUSE, SITE_CLAY_HUT, SITE_PILLARS,
       SITE_WOODSHED, SITE_HENGE, SITE_BOTHY,
       /* only in the lush land: */
       SITE_PYRAMID, SITE_TEMPLE, SITE_SNOW_HUT, SITE_OUTPOST, SITE_WRECK, SITE_BROKEN_GATE, SITE_KINDS };
const char *worldgen_site_name(int kind);
int worldgen_site(uint32_t seed, int rx, int rz, int *kind, int *x, int *y, int *z);
