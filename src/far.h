/* The far land: past what the rays draw (48 blocks, 80 standing still), the land out to
 * 960 blocks as height maps, drawn into the sky the near view leaves (render.c,
 * far_draw). Four maps,
 * each finer and shorter than the next, so a cell is only ever two or three pixels wide:
 *   level 0: every column, read from the world's own blocks (so trees, buildings and what
 *            the player built are there), to 112 blocks;
 *   level 1: a sample per 2 x 2 columns, from the seed (worldgen_far_tile), to 240;
 *   level 2: a sample per 4 x 4, from the seed, to 480;
 *   level 3: a sample per 8 x 8, from the seed, to 960.
 * Each map is a window of FAR_N x FAR_N cells round the player, made a tile at a time,
 * nearest first, one tile further out than is drawn, so walking never shows a hole; where
 * a level isn't made yet the next one is drawn instead. Integer maths only, as worldgen. */
#pragma once
#include <stdint.h>
#include "world.h"

#define FAR_LEVELS 4
#define FAR_LOG 8
#define FAR_N (1 << FAR_LOG)            /* cells across a window */
#define FAR_BLOCKS 960                  /* how far it is drawn */
#define FAR_KEPT 240                    /* past this the drawing is kept from frame to frame (render.c) */
#define FAR_TILES 32                    /* room for the tiles across a window (or fewer) */
#define FAR_BUDGET 10                   /* work the game does a frame (about 0.5 ms) */
#define FAR_ALL (1 << 30)               /* ... all there is */

/* level l: cells of 2^l blocks; tiles of 2^FAR_TLOG[l] cells; rings of tiles made; how far
 * it is drawn; what a tile costs in budget */
static const int8_t FAR_TLOG[FAR_LEVELS] = {4, 3, 3, 3};
static const int8_t FAR_RINGS[FAR_LEVELS] = {7, 15, 15, 15};
static const int8_t FAR_FIRST[FAR_LEVELS] = {2, 2, 1, 1};      /* nearer: all in the rays' 48 */
static const int16_t FAR_REACH[FAR_LEVELS] = {112, FAR_KEPT, 480, FAR_BLOCKS};
static const int8_t FAR_COST[FAR_LEVELS] = {3, 5, 9, 11};      /* (level 3: half a tile) */

/* A cell: bits 0-6 the ground's top block, 7-12 its y, 13-16 how far above it the lowest
 * block of a tree's crown is (0: no crown), 17-23 the crown's block, 24 whether the trunk
 * stands here, 25-31 the highest surface of it all (its top block's y + 1). The surface is
 * at the top so that the drawing's one test of most cells is quick. */
#define FAR_CELL(block, y) ((uint32_t)(block) | (uint32_t)(y) << 7 | (uint32_t)((y) + 1) << 25)
/* the crown over a cell of the ground: from lo to hi blocks above it */
#define FAR_CROWNED(c, hi, lo, leaf, trunk)                                              \
    (((c) & 0x1FFFu) | (uint32_t)(lo) << 13 | (uint32_t)(leaf) << 17 |                   \
     (uint32_t)(trunk) << 24 | (uint32_t)(FAR_Y(c) + (hi) + 1) << 25)
#define FAR_BLOCK(c) ((c) & 127u)
#define FAR_Y(c) ((int)((c) >> 7 & 63u))
#define FAR_LO(c) ((int)((c) >> 13 & 15u))
#define FAR_LEAF(c) ((c) >> 17 & 127u)
#define FAR_TRUNK(c) ((c) >> 24 & 1u)
#define FAR_TOP(c) ((int)((c) >> 25))
#define FAR_HI(c) (FAR_TOP(c) - 1 - FAR_Y(c))           /* 0: no crown */

typedef struct {
    int cx, cz;                         /* the tile it is centred on */
    int ring, at;                       /* the first ring not all made, and where in it */
    int half, half_top;                 /* half of that tile is made, and its highest surface */
    int32_t tx[FAR_TILES * FAR_TILES], tz[FAR_TILES * FAR_TILES];    /* the tile a slot holds */
    uint8_t top[FAR_TILES * FAR_TILES]; /* its highest surface (0: the slot is empty) */
    uint32_t cell[FAR_N * FAR_N];
} FarLevel;

typedef struct FarMap {
    uint32_t seed;
    int on;                             /* 0: never reset */
    unsigned made;                      /* tiles made, in all */
    int max_top;                        /* the highest surface made yet */
    FarLevel lv[FAR_LEVELS];
} FarMap;

/* Empty the maps, for the world made from seed. */
void far_reset(FarMap *m, uint32_t seed);

/* Centre the maps on block column (x, z) and make tiles they lack, nearest first, until
 * budget is spent. Returns whether it made any (0: nothing left to make now; level 0 waits
 * for the world's chunks). Maps of another seed, or never reset, are emptied first. */
int far_update(FarMap *m, const World *w, int x, int z, int budget);

/* Where a level holds cell (cx, cz). Not row after row: rows 1 KB apart fall on the same few
 * lines of the calculator's 16 KB cache, so a walk north or south lost each cell before the
 * column beside it came by (the far land's reads from memory: 8600 a frame, 1000 so). Eight
 * cells along x share a line, 32 along z follow each other, then 4 along x, then the rest. */
static inline int far_slot(int cx, int cz)
{
    return (cx & 7) | (cz & 31) << 3 | (cx & 0xF8) << 5 | (cz & 0xE0) << 8;
}
/* ... for x in the low byte and z in the third of one word */
#define FAR_AT(at) (((at) & 7) | ((at) >> 13 & 0xF8) | ((at) & 0xF8) << 5 | ((at) >> 8 & 0xE000))
static inline int far_tile(int l, int tx, int tz)       /* ... and level l's tile (tx, tz) */
{
    const int m = (FAR_N >> FAR_TLOG[l]) - 1;
    return (tx & m) | (tz & m) * FAR_TILES;
}

/* How far from (x, z) (in 16.16 blocks) level l is made in every direction, in blocks. */
int far_ready(const FarMap *m, int l, int32_t x, int32_t z);

/* Is every ring of every level made? (for tests and tools) */
int far_filled(const FarMap *m);
