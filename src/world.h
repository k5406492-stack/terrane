/* The block world. It has no edge: what is kept in memory is a window 256 x 256 blocks
 * across and 64 high (one byte a block, 4 MB) that follows the player, made of 16 x 16
 * chunks. Block (x, y, z) is stored at x and z modulo 256, so the window wraps round in
 * memory; each chunk slot remembers which chunk it holds. Chunks are made from the seed
 * as the window moves (worldgen.c), and blocks the player changed are kept apart and put
 * back when their chunk is made again. Coordinates are world coordinates throughout. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "shapes.h"

#define WORLD_XZ_LOG 8
#define WORLD_XZ (1 << WORLD_XZ_LOG)     /* the window: 256 blocks east-west and north-south */
#define WORLD_H_LOG 6
#define WORLD_H (1 << WORLD_H_LOG)       /* 64 blocks high */
#define WORLD_VOLUME ((uint32_t)WORLD_XZ * WORLD_XZ * WORLD_H)
#define SEA_LEVEL 24                     /* water fills low ground up to this y */
#define SNOW_LINE 44         /* snow lies from here up in the cold; 4 higher elsewhere */
#define CHUNK_LOG 4
#define CHUNK (1 << CHUNK_LOG)           /* chunks are 16 x 16 columns */
#define SLOTS (WORLD_XZ >> CHUNK_LOG)    /* 16 x 16 chunk slots in the window */
#define WORLD_LIMIT 30000                /* how far from 0 you can go: fixed point's range */

/* Blocks are stored column by column: y changes fastest; x and z wrap round the window. */
#define WIDX(x, y, z) ((((uint32_t)(x) & (WORLD_XZ - 1)) << (WORLD_XZ_LOG + WORLD_H_LOG)) | \
                       (((uint32_t)(z) & (WORLD_XZ - 1)) << WORLD_H_LOG) | (uint32_t)(y))
#define COL_IDX(x, z) (WIDX(x, 0, z) >> WORLD_H_LOG)
/* Where column c's (COL_IDX) height lies in cols: four columns along z by eight along x share a line of the
 * calculator's cache. In rows, 32 along z did, and a ray going along x found a new line at every step. */
static inline uint32_t col_place(uint32_t c)
{
    const uint32_t d = (c ^ c >> (WORLD_XZ_LOG - 2)) & 0x1C;
    return c ^ d ^ d << (WORLD_XZ_LOG - 2);
}
#define COL_AT(x, z) col_place(COL_IDX(x, z))
#define WSTEP_X (1 << (WORLD_XZ_LOG + WORLD_H_LOG))
#define WSTEP_Z (1 << WORLD_H_LOG)

/* Height maps in square patches of columns: 1 + the highest block's y in each patch, so
 * every block at or above it is air. Lets rays passing over the ground cross a patch in
 * one go (render.c, which picks the size it uses). TOP_LEVELS sizes, halving from
 * 2^PATCH_LOG: 16 x 16, 8 x 8 and 4 x 4. And cols: the same for each column by itself,
 * which a ray asks before it reads a block (32 columns to a cache line, not half of one). */
#ifndef PATCH_LOG
#define PATCH_LOG 4
#endif
#ifndef TOP_LEVELS
#define TOP_LEVELS 3
#endif
#define TOP_LOG(i) (PATCH_LOG - (i))                 /* level i's patches: 2^TOP_LOG wide */
#define FINEST_LOG TOP_LOG(TOP_LEVELS - 1)
#define TOP_SIZE(i) ((WORLD_XZ >> TOP_LOG(i)) * (WORLD_XZ >> TOP_LOG(i)))
#define TOP_IDX(i, x, z) (((((uint32_t)(x) & (WORLD_XZ - 1)) >> TOP_LOG(i)) << \
                           (WORLD_XZ_LOG - TOP_LOG(i))) | \
                          (((uint32_t)(z) & (WORLD_XZ - 1)) >> TOP_LOG(i)))

enum {
    B_AIR, B_GRASS, B_DIRT, B_STONE, B_SAND, B_LOG, B_LEAVES, B_PLANKS, B_WATER,
    B_COAL_ORE, B_AMBER_ORE,
    B_GRAVEL, B_CLAY, B_SANDSTONE, B_SNOW, B_ICE, B_SLATE, B_COBBLE, B_BRICKS,
    B_MOSSY_BRICKS, B_NEEDLES, B_IRON_ORE, B_COPPER_ORE, B_CRYSTAL_ORE,
    /* part A */
    B_MUD, B_PEAT, B_DRY_GRASS, B_RED_SAND, B_SCREE, B_PACKED_SNOW, B_PACKED_ICE, B_CHALK,
    B_RED_ROCK, B_OCHRE_ROCK, B_CREAM_ROCK, B_BASALT, B_MARBLE, B_FLINT, B_PALE_LOG,
    B_PALE_LEAVES, B_SAVANNA_LOG, B_SAVANNA_LEAVES, B_RAIN_LOG, B_RAIN_LEAVES,
    B_AMBER_LEAVES, B_RUST_LEAVES, B_REEDS, B_BERRY_BUSH, B_THORN, B_GLASS, B_CLAY_TILES,
    B_LANTERN, B_CHEST,
    /* part F: the Netherglow */
    B_CINDER, B_GLOAM, B_GLOW_MOSS, B_GLOWCAP_STALK, B_GLOWCAP, B_GLOWWATER, B_BONE,
    B_RIFT_STONE, B_UMBRITE_ORE, B_RUIN_BRICKS,
    /* villages. A door is two blocks, one on the other */
    B_PATH, B_WHEAT, B_HAY, B_DARK_PLANKS, B_SAVANNA_PLANKS, B_DOOR, B_DOOR_TOP, B_BOOKSHELF,
    B_WORKBENCH, B_FURNACE, B_BELL, B_PLASTER, B_AWNING,
    /* 2.0 */
    B_FURNACE_LIT, B_SOIL, B_WET_SOIL, B_WOOL, B_RUNE_TABLE,
    /* 2.0 */
    B_OBSIDIAN, B_SPARK_ORE, B_SPARK_BLOCK, B_LAMP, B_KEG, B_GOLD_ORE, B_PALE_PLANKS, B_RAIN_PLANKS, B_IRON_BLOCK,
    B_GOLD_BLOCK, B_EMBER_ROCK, B_EMBER_BRICKS, B_GLOWROCK, B_BLOSSOM_LEAVES, B_PUMPKIN,
    B_HELD,                    /* up to here a block's number is its item's too (items.h) */
    B_LAVA = B_HELD, B_LAMP_LIT,
    B_CUBES,                   /* from here on its item is I_CUBES + its place */
    B_ASH_SAND = B_CUBES, B_QUARTZ_ORE, B_QUARTZ, B_TOAD_CAP, B_TOAD_STEM, B_MOULD, B_DARK_LEAVES, B_DARK_LOG,
    B_COAL_BLOCK, B_CRYSTAL_BLOCK, B_RED_WOOL, B_BLUE_WOOL, B_YELLOW_WOOL, B_GREEN_WOOL, B_BLACK_WOOL, B_JACK, B_MELON,
    B_EMBER_MOSS, B_EMBER_STALK, B_EMBER_CAP, B_POLISHED,
    /* 2.5: from here on its item is I_CUBES_2 + its place */
    B_CUBES_2,
    B_BEDROCK = B_CUBES_2, B_COBBLED_SLATE, B_SLATE_BRICKS, B_SLATE_TILES,
    B_SLATE_COAL, B_SLATE_IRON, B_SLATE_COPPER, B_SLATE_GOLD, B_SLATE_SPARK, B_SLATE_AMBER,
    B_DRIPSTONE, B_MOSS, B_GEODE, B_TUFF, B_CAGE, B_MURK, B_MURK_HORN,
    /* 2.6 (water that runs and falls: S_FLOW, shapes.h) */
    B_SLIME,
    /* 2.7: the World's End. B_VOID is what the bottom of its window shows: the colour of its sky */
    B_STONE_BRICKS, B_PALE_STONE, B_VIOLET, B_VOID,
    /* 3.0: the reefs */
    B_CORAL,                   /* + CORAL_* (shapes.h) */
    B_CORAL_LAST = B_CORAL + 4,
    /* deep in the Ember; and what the ocean temples are of */
    B_EMBERITE_ORE, B_SEA_STONE, B_SEA_BRICKS, B_SEA_DARK, B_SEA_LAMP,
    /* 3.1: what the trial chambers are of */
    B_TUFF_BRICKS,
    B_COUNT,
    B_FAR = 128                /* the far land is made of none from here on (far.h) */
};

/* Texture for each block's top, sides and bottom (TEX_* from assets.h). */
extern const uint8_t BLOCK_TEX[B_COUNT][3];
extern const char *const BLOCK_NAMES[B_COUNT];
/* How hard a block is, in twentieths (0: it can't be broken; 1: gone at once). In survival it
 * takes 1.5 s for each whole one by hand, 5 s if it would leave nothing (break_ms). */
extern const uint8_t BLOCK_HARDNESS[B_COUNT];

/* The shaped blocks (shapes.h) of the chunk in one slot: where (as in ChunkEdits) and which.
 * In order of `at`, so that one is found in a few looks. cols: a bit for each column with any. In w->blocks their cells hold air. made: another number after each change, and no
 * two lists' alike (what world_shape remembers goes by it). */
typedef struct {
    uint32_t cols[8], made;
    uint16_t n, cap;
    uint16_t *at;
    Block *id;
} ShapeSlot;

/* The blocks the player changed in one chunk, kept while the chunk is out of the window. */
typedef struct {
    int32_t cx, cz;
    uint16_t n, cap;
    uint16_t *at;      /* (x & 15) << 10 | (z & 15) << 6 | y */
    Block *block;
} ChunkEdits;

#define LIT_CHANGES 128
/* The maps' places in the processor's data cache (8 KB, four ways of 2 KB): how far each starts
 * past a 2 KB line, counted from world_lay_from (the renderer's own tables, render_place), so
 * that every build has them the same way round. */
enum { MAP_BLOCKS, MAP_COLS, MAP_GAPS, MAP_BARE, MAP_TOPS, WORLD_MAPS = MAP_TOPS + TOP_LEVELS };
#define CACHE_WAY 2048
#define BARE_WET 0x80
extern uintptr_t world_lay_from;
extern int world_lay[WORLD_MAPS];
/* the place in room (CACHE_WAY - 1 bytes to spare) that is `lay` past world_lay_from's */
void *cache_place(void *room, uintptr_t from, int lay);
/* (the ember world: 2.0; the Deeps: 2.5; the World's End: 2.7) */
enum { REALM_SURFACE, REALM_HOLLOW, REALM_EMBER, REALM_DEEPS, REALM_END, REALMS };
/* does it lie under an open sky? The others are caverns all through. */
/* a chest, or half of a big one */
static inline int is_chest(Block b) { return b == B_CHEST || shape_twin(b); }
static inline int realm_open(int realm) { return realm == REALM_SURFACE || realm == REALM_END; }
typedef struct {
    uint8_t *blocks;   /* WORLD_VOLUME bytes */
    uint8_t *tops[TOP_LEVELS]; /* height maps, TOP_SIZE(i) bytes, kept up to date by world_set */
    /* The caverns of the other realms, a patch of the finest size each (TOP_IDX(TOP_LEVELS - 1, ..)):
     * the tallest stretch with nothing in it across the whole patch, its lowest y and, from bit
     * 8 on, the first over it. Rays cross it in one go there, as they do over tops on the surface. */
    uint16_t *gaps;
    /* Each column's tallest stretch with nothing in it under its top, at COL_IDX: its lowest y, BARE_WET, and
     * from bit 8 on how high it is. Under the open sky the water on top counts as nothing, and
     * BARE_WET says there is some. Rays underground and under water look here first: 16 columns
     * lie in a cache line, and of the blocks half of one. */
    uint16_t *bare;
    uint8_t *cols;     /* each column's height, at COL_AT */
    /* the lines along x (window z, a bit each) where world_set changed one, for light.h */
    uint32_t line_changed[WORLD_XZ / 32];
    int cols_changed;
    /* the cells it changed, for lamps.h; lit_n over LIT_CHANGES: more than were noted */
    uint32_t lit_at[LIT_CHANGES];
    int lit_n;
    uint32_t seed;
    int top;           /* no block at or above this y: rays above it heading up see sky */
    /* which chunk each slot holds: slot (cx & 15, cz & 15); NO_CHUNK while it holds none */
    int32_t slot_cx[SLOTS][SLOTS], slot_cz[SLOTS][SLOTS];
    ChunkEdits *edits;
    int n_edits, cap_edits;
    uint32_t chunks_made;  /* counts up as chunks are made, for the log */
    int spawn_x, spawn_z;  /* where worldgen started the world */
    int hand_built;        /* a test world: world_stream leaves it as it is */
    int half;              /* a chunk is half made (worldgen.c, world_stream): finish it next */
    int realm;             /* which world the window holds: REALM_* */
    struct { ChunkEdits *e; int n, cap; } kept[REALMS];  /* the other realms' changes while this one is in use */
    ShapeSlot shapes[SLOTS][SLOTS];
    /* the textures each slot's blocks may show (block_tex_bits), all that were there since it was made: the renderer keeps
     * light tables for those in the window only. tex_made counts up when a slot's change, tex_put when world_set did that */
    uint32_t tex_in[SLOTS][SLOTS][TEX_WORDS], tex_made, tex_put;
    const struct Fixtures *fixtures;     /* how frames, banners .. look (fixtures.h): the game sets it; 0: as the land came with them */
    uint32_t shapes_made;  /* counts up whenever one is put, changed or taken away */
    uint16_t stirred[SLOTS][SLOTS];  /* and for each slot: whenever anything at all is set in it or beside it, or it is made anew */
    void *had[WORLD_MAPS]; /* the memory the maps above lie in, as malloc gave it */
} World;
/* The Deeps lie right under the surface, column for column: their y is the surface's + DEEP_UP,
 * so their top DEEP_BOTH layers are the surface's lowest, and always the same blocks (what you
 * change in one is changed in the other). You cross from one to the other inside those, and see
 * nothing of it (game.c, cross). */
#define DEEP_UP 48
#define DEEP_BOTH (WORLD_H - DEEP_UP)
/* The other of the two for a block at y, and its y there; -1 where there is none. */
static inline int deep_twin(int realm, int y, int *there)
{
    if (realm == REALM_SURFACE && y < DEEP_BOTH) {
        *there = y + DEEP_UP;
        return REALM_DEEPS;
    }
    if (realm == REALM_DEEPS && y >= DEEP_UP) {
        *there = y - DEEP_UP;
        return REALM_SURFACE;
    }
    return -1;
}
/* What is kept by its place (chests, furnaces) goes by the surface's, where it has both. */
static inline int one_realm(int realm, int *y)
{
    if (realm != REALM_DEEPS || *y < DEEP_UP)
        return realm;
    *y -= DEEP_UP;
    return REALM_SURFACE;
}
#define NO_CHUNK INT32_MIN

/* 0 on success, -1 if the memory could not be had. The world starts as all air, holding
 * chunks 0..15 x 0..15 (blocks 0..255), as hand-built test worlds expect. */
int world_alloc(World *w);
void world_free(World *w);
/* Back to that: all air, chunks 0..15 x 0..15, no changes kept, not streamed (tests). */
void world_clear(World *w);

static inline int chunk_of(int x) { return x >> CHUNK_LOG; }   /* rounds down */

/* Is column (x, z) in the window, its chunk made? */
static inline int world_loaded(const World *w, int x, int z)
{
    const int cx = chunk_of(x), cz = chunk_of(z);
    return w->slot_cx[cx & (SLOTS - 1)][cz & (SLOTS - 1)] == cx &&
           w->slot_cz[cx & (SLOTS - 1)][cz & (SLOTS - 1)] == cz;
}

/* The lowest layer that can be broken: under the surface lie the Deeps, under all else nothing. */
static inline int world_lowest(const World *w) { return w->realm == REALM_SURFACE && !w->hand_built ? 0 : 1; }

/* The shaped block at (x, y, z), which is loaded, or B_AIR. */
Block world_shape(const World *w, int x, int y, int z);
/* For a fence at (x, y, z): the sides it runs on to (bit 1 << side); else 0. */
int world_joins(const World *w, int x, int y, int z, Block b);
/* Of a slab or stairs at (x, y, z): the sides nothing can be seen of, as bits of ShapePart's hide: of its slab, and
 * << 8 of what stands on that. joins: as world_joins gave it. */
int world_buried(const World *w, int x, int y, int z, Block b, int joins);

/* Outside the window: air; below the world: stone. */
static inline Block world_get(const World *w, int x, int y, int z)
{
    if (y >= WORLD_H || !world_loaded(w, x, z))
        return B_AIR;
    if (y < 0)
        return B_STONE;
    const uint8_t b = w->blocks[WIDX(x, y, z)];
    if (!b && w->shapes[chunk_of(x) & (SLOTS - 1)][chunk_of(z) & (SLOTS - 1)].n)
        return world_shape(w, x, y, z);
    return b;
}

/* The same, but in the water a plant of the sea stands in: that plant. */
static inline Block world_thing(const World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z), s = b == B_WATER && w->shapes[chunk_of(x) & (SLOTS - 1)][chunk_of(z) & (SLOTS - 1)].n ? world_shape(w, x, y, z) : B_AIR;
    return s ? s : b;
}

/* Is there no whole block over (x, y, z), which is loaded? */
int world_shape_over(const World *w, int x, int y, int z);      /* a shaped block you bump into (a glass roof) from y up? */
static inline int world_open_sky(const World *w, int x, int y, int z)
{
    return w->cols[COL_AT(x, z)] <= y && !world_shape_over(w, x, y, z);
}
/* Is the point in something you would bump into (of a shaped block: in its boxes)? */
int world_in_solid(const World *w, fix x, fix y, fix z);
/* The top of what the point is in: where a thing falling into it comes to lie. */
fix world_floor(const World *w, fix x, fix y, fix z);

/* Something that shines (block_shines) or a torch within r blocks? No monster comes in there. */
int world_lit_near(const World *w, int x, int y, int z, int r);
/* Does nothing outside the window. world_set is for building (tests, generation);
 * world_edit is the player's change, also kept for when the chunk is made again. */
void world_set(World *w, int x, int y, int z, Block b);
void world_edit(World *w, int x, int y, int z, Block b);

/* Remember a change to block (x, y, z) without making it now (a saved world being read
 * back: worldgen_chunk puts it in when it makes the chunk). Returns -1 if memory ran out
 * or y is outside the world. */
int world_remember(World *w, int x, int y, int z, Block b);

/* Has the player changed block (x, y, z) in this realm (even back to what it was)? */
int world_edited(const World *w, int x, int y, int z);
/* ... and to what (a block, or S_KEPT and on: leaves put there by hand); -1: it wasn't. */
int world_changed_to(const World *w, int x, int y, int z);

/* Put the player's changes in chunk (cx, cz) back (its slot already holds it). */
void world_apply_edits(World *w, int cx, int cz);
/* Is there ground (rock, earth, sand or snow, not trees, buildings, water or ice) over
 * block (x, y, z)? Then it is underground, and the renderer draws a shorter view that
 * fades into darkness. */
int world_underground(const World *w, int x, int y, int z);
/* The same, but not in a cave's mouth or under a ledge, where daylight comes in from the side: the
 * open sky within MOUTH blocks, two ways at least. How it is drawn there goes by this. */
#define MOUTH 8
int world_in_dark(const World *w, int x, int y, int z);

/* Take up another realm's changes and set w->realm. The window still holds the old
 * realm's blocks: make it again (worldgen_at) before it is used. */
void world_to_realm(World *w, int realm);
/* Nothing in the window is of use any more: every chunk is to be made again. */
void world_forget_window(World *w);
/* Remember the surface's lowest changes in the Deeps too (a world from before there were any). */
int world_twin_edits(World *w);

/* How many blocks the player has changed, in all realms. */
int world_edit_count(const World *w);

/* After writing w->blocks directly (tests): rebuild all the height maps and top. */
void world_refresh(World *w);
/* After writing one chunk's blocks directly: rebuild its height map patches. */
void world_refresh_chunk(World *w, int cx, int cz);

/* Water, the Netherglow's glowwater and lava: you swim in them and walk through them. */
static inline int block_liquid(Block b)
{
    return b == B_WATER || b == B_GLOWWATER || b == B_LAVA || shape_flow(b);
}
/* Which (LIQUID_*), and how high it stands in its cell, in eighths; its source, and what of it falls or runs. */
static inline int liquid_kind(Block b)
{
    return b == B_WATER ? LIQUID_WATER : b == B_GLOWWATER ? LIQUID_GLOW : b == B_LAVA ? LIQUID_LAVA
         : shape_flow(b) ? 1 + (b - S_FLOW) / FLOWS : LIQUID_NONE;
}
static inline int liquid_high(Block b) { return shape_flow(b) ? 1 + (b - S_FLOW) % FLOWS : 8; }
static inline Block liquid_source(int kind) { return kind == LIQUID_WATER ? B_WATER : kind == LIQUID_GLOW ? B_GLOWWATER : B_LAVA; }
static inline Block liquid_flow(int kind, int high) { return (Block)(S_FLOW + (kind - 1) * FLOWS + (high > 8 ? 8 : high) - 1); }
static inline int block_wet(Block b) { return liquid_kind(b) == LIQUID_WATER; }
/* Blocks that give light: no monster comes in near one (nor near a torch). */
static inline int block_shines(Block b) { return b == B_LANTERN || b == B_GLOWROCK || b == B_LAMP_LIT || b == B_JACK || b == B_SEA_LAMP; }
/* Blocks you can aim at: all but air, water and glowwater. */
static inline int block_firm(Block b) { return b != B_AIR && !block_liquid(b); }
static inline int block_door(Block b) { return b == B_DOOR || b == B_DOOR_TOP || shape_door(b); }
/* Blocks you bump into: you walk through standing wheat, torches, ladders and saplings. Of the
 * shaped ones you bump into only their boxes (shapes.h); for creatures they fill the cell. */
static inline int block_solid(Block b)
{
    return block_shaped(b) ? shape_solid(b) : block_firm(b) && !block_door(b);
}
/* Trees and plants: logs, leaves, needles, reeds, bushes, thorn stalks. */
static inline int block_plant(Block b)
{
    switch (b) {
    case B_LOG: case B_LEAVES: case B_NEEDLES: case B_PALE_LOG: case B_PALE_LEAVES:
    case B_SAVANNA_LOG: case B_SAVANNA_LEAVES: case B_RAIN_LOG: case B_RAIN_LEAVES:
    case B_AMBER_LEAVES: case B_RUST_LEAVES: case B_REEDS: case B_BERRY_BUSH: case B_THORN:
    case B_BLOSSOM_LEAVES: case B_DARK_LEAVES: case B_DARK_LOG: case B_TOAD_CAP: case B_TOAD_STEM:
        return 1;
    default:
        return 0;
    }
}

typedef struct {
    int hit;           /* 0: nothing within reach */
    int x, y, z;       /* the block hit */
    int nx, ny, nz;    /* the face hit, as an outward step: the place spot is x+nx, ... */
    fix dist;
} Pick;

/* The first solid block along a ray from (ox,oy,oz) in direction d (unit length),
 * within max_dist. Water is looked through, and shaped blocks. */
Pick world_pick(const World *w, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist);

/* The same for what you point at: shaped blocks too, by the box round them. */
Pick world_aim(const World *w, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist);

/* A fingerprint of every block, for checking that two worlds are the same. */
uint32_t world_checksum(const World *w);
/* The same for one chunk (it must be in the window). */
uint32_t world_chunk_checksum(const World *w, int cx, int cz);
