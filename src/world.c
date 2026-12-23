#include <stdlib.h>
#include <string.h>
#include "world.h"
#include "assets.h"

const uint8_t BLOCK_TEX[B_COUNT][3] = {
    [B_AIR]       = {0, 0, 0},
    [B_GRASS]     = {TEX_GRASS_TOP, TEX_GRASS_SIDE, TEX_DIRT},
    [B_DIRT]      = {TEX_DIRT, TEX_DIRT, TEX_DIRT},
    [B_STONE]     = {TEX_STONE, TEX_STONE, TEX_STONE},
    [B_SAND]      = {TEX_SAND, TEX_SAND, TEX_SAND},
    [B_LOG]       = {TEX_LOG_TOP, TEX_LOG_SIDE, TEX_LOG_TOP},
    [B_LEAVES]    = {TEX_LEAVES, TEX_LEAVES, TEX_LEAVES},
    [B_PLANKS]    = {TEX_PLANKS, TEX_PLANKS, TEX_PLANKS},
    [B_WATER]     = {TEX_WATER, TEX_WATER, TEX_WATER},
    [B_COAL_ORE]  = {TEX_COAL_ORE, TEX_COAL_ORE, TEX_COAL_ORE},
    [B_AMBER_ORE] = {TEX_AMBER_ORE, TEX_AMBER_ORE, TEX_AMBER_ORE},
    [B_GRAVEL]    = {TEX_GRAVEL, TEX_GRAVEL, TEX_GRAVEL},
    [B_CLAY]      = {TEX_CLAY, TEX_CLAY, TEX_CLAY},
    [B_SANDSTONE] = {TEX_SANDSTONE_TOP, TEX_SANDSTONE, TEX_SANDSTONE_TOP},
    [B_SNOW]      = {TEX_SNOW, TEX_SNOW_SIDE, TEX_DIRT},
    [B_ICE]       = {TEX_ICE, TEX_ICE, TEX_ICE},
    [B_SLATE]     = {TEX_SLATE, TEX_SLATE, TEX_SLATE},
    [B_COBBLE]    = {TEX_COBBLE, TEX_COBBLE, TEX_COBBLE},
    [B_BRICKS]    = {TEX_BRICKS, TEX_BRICKS, TEX_BRICKS},
    [B_MOSSY_BRICKS] = {TEX_MOSSY_BRICKS, TEX_MOSSY_BRICKS, TEX_MOSSY_BRICKS},
    [B_NEEDLES]   = {TEX_NEEDLES, TEX_NEEDLES, TEX_NEEDLES},
    [B_IRON_ORE]  = {TEX_IRON_ORE, TEX_IRON_ORE, TEX_IRON_ORE},
    [B_COPPER_ORE] = {TEX_COPPER_ORE, TEX_COPPER_ORE, TEX_COPPER_ORE},
    [B_CRYSTAL_ORE] = {TEX_CRYSTAL_ORE, TEX_CRYSTAL_ORE, TEX_CRYSTAL_ORE},
    [B_MUD] = {TEX_MUD, TEX_MUD, TEX_MUD},
    [B_PEAT] = {TEX_PEAT, TEX_PEAT, TEX_PEAT},
    [B_DRY_GRASS] = {TEX_DRY_GRASS_TOP, TEX_DRY_GRASS_SIDE, TEX_DIRT},
    [B_RED_SAND] = {TEX_RED_SAND, TEX_RED_SAND, TEX_RED_SAND},
    [B_SCREE] = {TEX_SCREE, TEX_SCREE, TEX_SCREE},
    [B_PACKED_SNOW] = {TEX_PACKED_SNOW, TEX_PACKED_SNOW, TEX_PACKED_SNOW},
    [B_PACKED_ICE] = {TEX_PACKED_ICE, TEX_PACKED_ICE, TEX_PACKED_ICE},
    [B_CHALK] = {TEX_CHALK, TEX_CHALK, TEX_CHALK},
    [B_RED_ROCK] = {TEX_RED_ROCK, TEX_RED_ROCK, TEX_RED_ROCK},
    [B_OCHRE_ROCK] = {TEX_OCHRE_ROCK, TEX_OCHRE_ROCK, TEX_OCHRE_ROCK},
    [B_CREAM_ROCK] = {TEX_CREAM_ROCK, TEX_CREAM_ROCK, TEX_CREAM_ROCK},
    [B_BASALT] = {TEX_BASALT_TOP, TEX_BASALT_SIDE, TEX_BASALT_TOP},
    [B_MARBLE] = {TEX_MARBLE, TEX_MARBLE, TEX_MARBLE},
    [B_FLINT] = {TEX_FLINT, TEX_FLINT, TEX_FLINT},
    [B_PALE_LOG] = {TEX_PALE_LOG_TOP, TEX_PALE_LOG_SIDE, TEX_PALE_LOG_TOP},
    [B_PALE_LEAVES] = {TEX_PALE_LEAVES, TEX_PALE_LEAVES, TEX_PALE_LEAVES},
    [B_SAVANNA_LOG] = {TEX_SAVANNA_LOG_TOP, TEX_SAVANNA_LOG_SIDE, TEX_SAVANNA_LOG_TOP},
    [B_SAVANNA_LEAVES] = {TEX_SAVANNA_LEAVES, TEX_SAVANNA_LEAVES, TEX_SAVANNA_LEAVES},
    [B_RAIN_LOG] = {TEX_RAIN_LOG_TOP, TEX_RAIN_LOG_SIDE, TEX_RAIN_LOG_TOP},
    [B_RAIN_LEAVES] = {TEX_RAIN_LEAVES, TEX_RAIN_LEAVES, TEX_RAIN_LEAVES},
    [B_AMBER_LEAVES] = {TEX_AMBER_LEAVES, TEX_AMBER_LEAVES, TEX_AMBER_LEAVES},
    [B_RUST_LEAVES] = {TEX_RUST_LEAVES, TEX_RUST_LEAVES, TEX_RUST_LEAVES},
    [B_REEDS] = {TEX_REEDS_TOP, TEX_REEDS_SIDE, TEX_REEDS_TOP},
    [B_BERRY_BUSH] = {TEX_BERRY_BUSH, TEX_BERRY_BUSH, TEX_BERRY_BUSH},
    [B_THORN] = {TEX_THORN_TOP, TEX_THORN_SIDE, TEX_THORN_TOP},
    [B_GLASS] = {TEX_GLASS, TEX_GLASS, TEX_GLASS},
    [B_CLAY_TILES] = {TEX_CLAY_TILES, TEX_CLAY_TILES, TEX_CLAY_TILES},
    [B_LANTERN] = {TEX_LANTERN, TEX_LANTERN, TEX_LANTERN},
    [B_CHEST] = {TEX_CHEST_TOP, TEX_CHEST_SIDE, TEX_CHEST_TOP},
    [B_CINDER] = {TEX_CINDER, TEX_CINDER, TEX_CINDER},
    [B_GLOAM] = {TEX_GLOAM, TEX_GLOAM, TEX_GLOAM},
    [B_GLOW_MOSS] = {TEX_GLOW_MOSS, TEX_GLOW_MOSS_SIDE, TEX_CINDER},
    [B_GLOWCAP_STALK] = {TEX_STALK_TOP, TEX_STALK_SIDE, TEX_STALK_TOP},
    [B_GLOWCAP] = {TEX_CAP_TOP, TEX_CAP_TOP, TEX_CAP_UNDER},
    [B_GLOWWATER] = {TEX_GLOWWATER, TEX_GLOWWATER, TEX_GLOWWATER},
    [B_BONE] = {TEX_BONE_TOP, TEX_BONE_SIDE, TEX_BONE_TOP},
    [B_RIFT_STONE] = {TEX_RIFT_STONE, TEX_RIFT_STONE, TEX_RIFT_STONE},
    [B_UMBRITE_ORE] = {TEX_UMBRITE_ORE, TEX_UMBRITE_ORE, TEX_UMBRITE_ORE},
    [B_RUIN_BRICKS] = {TEX_RUIN_BRICKS, TEX_RUIN_BRICKS, TEX_RUIN_BRICKS},
    [B_PATH] = {TEX_PATH_TOP, TEX_DIRT, TEX_DIRT},
    [B_WHEAT] = {TEX_WHEAT, TEX_WHEAT, TEX_WHEAT},
    [B_HAY] = {TEX_HAY_TOP, TEX_HAY_SIDE, TEX_HAY_TOP},
    [B_DARK_PLANKS] = {TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS},
    [B_SAVANNA_PLANKS] = {TEX_SAVANNA_PLANKS, TEX_SAVANNA_PLANKS, TEX_SAVANNA_PLANKS},
    [B_DOOR] = {TEX_PLANKS, TEX_DOOR, TEX_PLANKS},
    [B_DOOR_TOP] = {TEX_PLANKS, TEX_DOOR_TOP, TEX_PLANKS},
    [B_BOOKSHELF] = {TEX_PLANKS, TEX_BOOKSHELF, TEX_PLANKS},
    [B_WORKBENCH] = {TEX_WORKBENCH_TOP, TEX_WORKBENCH_SIDE, TEX_PLANKS},
    [B_FURNACE] = {TEX_COBBLE, TEX_FURNACE, TEX_COBBLE},
    [B_BELL] = {TEX_DARK_PLANKS, TEX_BELL, TEX_DARK_PLANKS},
    [B_PLASTER] = {TEX_PLASTER, TEX_PLASTER, TEX_PLASTER},
    [B_AWNING] = {TEX_AWNING, TEX_AWNING, TEX_AWNING},
};

const char *const BLOCK_NAMES[B_COUNT] = {
    "AIR", "GRASS", "DIRT", "STONE", "SAND", "LOG", "LEAVES", "PLANKS", "WATER",
    "COAL ORE", "AMBER ORE", "GRAVEL", "CLAY", "SANDSTONE", "SNOW", "ICE", "SLATE", "COBBLE",
    "BRICKS", "MOSSY BRICKS", "NEEDLES", "IRON ORE", "COPPER ORE", "CRYSTAL ORE",
    [B_MUD] = "MUD",
    [B_PEAT] = "PEAT",
    [B_DRY_GRASS] = "DRY GRASS",
    [B_RED_SAND] = "RED SAND",
    [B_SCREE] = "SCREE",
    [B_PACKED_SNOW] = "PACKED SNOW",
    [B_PACKED_ICE] = "PACKED ICE",
    [B_CHALK] = "CHALK",
    [B_RED_ROCK] = "RED ROCK",
    [B_OCHRE_ROCK] = "OCHRE ROCK",
    [B_CREAM_ROCK] = "CREAM ROCK",
    [B_BASALT] = "BASALT",
    [B_MARBLE] = "MARBLE",
    [B_FLINT] = "FLINT",
    [B_PALE_LOG] = "PALE LOG",
    [B_PALE_LEAVES] = "PALE LEAVES",
    [B_SAVANNA_LOG] = "SAVANNA LOG",
    [B_SAVANNA_LEAVES] = "SAVANNA LEAVES",
    [B_RAIN_LOG] = "RAINFOREST LOG",
    [B_RAIN_LEAVES] = "RAINFOREST LEAVES",
    [B_AMBER_LEAVES] = "AMBER LEAVES",
    [B_RUST_LEAVES] = "RUST LEAVES",
    [B_REEDS] = "REEDS",
    [B_BERRY_BUSH] = "BERRY BUSH",
    [B_THORN] = "THORN STALK",
    [B_GLASS] = "GLASS",
    [B_CLAY_TILES] = "CLAY TILES",
    [B_LANTERN] = "LANTERN",
    [B_CHEST] = "CHEST",
    [B_CINDER] = "CINDER STONE",
    [B_GLOAM] = "GLOAM ROCK",
    [B_GLOW_MOSS] = "GLOW MOSS",
    [B_GLOWCAP_STALK] = "GLOWCAP STALK",
    [B_GLOWCAP] = "GLOWCAP",
    [B_GLOWWATER] = "GLOWWATER",
    [B_BONE] = "BONE PILLAR",
    [B_RIFT_STONE] = "RIFT STONE",
    [B_UMBRITE_ORE] = "UMBRITE ORE",
    [B_RUIN_BRICKS] = "RUIN BRICKS",
    [B_PATH] = "DIRT PATH",
    [B_WHEAT] = "WHEAT",
    [B_HAY] = "HAY BALE",
    [B_DARK_PLANKS] = "DARK PLANKS",
    [B_SAVANNA_PLANKS] = "SAVANNA PLANKS",
    [B_DOOR] = "DOOR",
    [B_DOOR_TOP] = "DOOR",
    [B_BOOKSHELF] = "BOOKSHELF",
    [B_WORKBENCH] = "WORKBENCH",
    [B_FURNACE] = "FURNACE",
    [B_BELL] = "BELL",
    [B_PLASTER] = "PLASTER",
    [B_AWNING] = "AWNING",
};

const uint8_t BLOCK_HARDNESS[B_COUNT] = {
    [B_AIR] = 0,
    [B_GRASS] = 7,
    [B_DIRT] = 6,
    [B_STONE] = 30,
    [B_SAND] = 6,
    [B_LOG] = 20,
    [B_LEAVES] = 3,
    [B_PLANKS] = 18,
    [B_WATER] = 0,
    [B_COAL_ORE] = 35,
    [B_AMBER_ORE] = 40,
    [B_GRAVEL] = 7,
    [B_CLAY] = 8,
    [B_SANDSTONE] = 20,
    [B_SNOW] = 3,
    [B_ICE] = 6,
    [B_SLATE] = 45,
    [B_COBBLE] = 30,
    [B_BRICKS] = 35,
    [B_MOSSY_BRICKS] = 35,
    [B_NEEDLES] = 3,
    [B_IRON_ORE] = 45,
    [B_COPPER_ORE] = 40,
    [B_CRYSTAL_ORE] = 55,
    [B_MUD] = 6,
    [B_PEAT] = 7,
    [B_DRY_GRASS] = 7,
    [B_RED_SAND] = 6,
    [B_SCREE] = 8,
    [B_PACKED_SNOW] = 9,
    [B_PACKED_ICE] = 20,
    [B_CHALK] = 15,
    [B_RED_ROCK] = 30,
    [B_OCHRE_ROCK] = 30,
    [B_CREAM_ROCK] = 30,
    [B_BASALT] = 45,
    [B_MARBLE] = 40,
    [B_FLINT] = 25,
    [B_PALE_LOG] = 20,
    [B_PALE_LEAVES] = 3,
    [B_SAVANNA_LOG] = 20,
    [B_SAVANNA_LEAVES] = 3,
    [B_RAIN_LOG] = 22,
    [B_RAIN_LEAVES] = 3,
    [B_AMBER_LEAVES] = 3,
    [B_RUST_LEAVES] = 3,
    [B_REEDS] = 2,
    [B_BERRY_BUSH] = 3,
    [B_THORN] = 5,
    [B_GLASS] = 4,
    [B_CLAY_TILES] = 25,
    [B_LANTERN] = 5,
    [B_CHEST] = 18,
    [B_CINDER] = 16,
    [B_GLOAM] = 28,
    [B_GLOW_MOSS] = 8,
    [B_GLOWCAP_STALK] = 14,
    [B_GLOWCAP] = 4,
    [B_GLOWWATER] = 0,
    [B_BONE] = 24,
    [B_RIFT_STONE] = 30,
    [B_UMBRITE_ORE] = 50,
    [B_RUIN_BRICKS] = 22,
    [B_PATH] = 7,
    [B_WHEAT] = 1,
    [B_HAY] = 6,
    [B_DARK_PLANKS] = 18,
    [B_SAVANNA_PLANKS] = 18,
    [B_DOOR] = 18,
    [B_DOOR_TOP] = 18,
    [B_BOOKSHELF] = 15,
    [B_WORKBENCH] = 20,
    [B_FURNACE] = 30,
    [B_BELL] = 25,
    [B_PLASTER] = 12,
    [B_AWNING] = 5,
};

int world_alloc(World *w)
{
    int ok = (w->blocks = calloc(WORLD_VOLUME, 1)) != 0;
    for (int i = 0; i < TOP_LEVELS; i++)
        ok &= (w->tops[i] = calloc(TOP_SIZE(i), 1)) != 0;
    ok &= (w->cols = calloc(WORLD_XZ * WORLD_XZ, 1)) != 0;
    w->top = 0;
    w->seed = 0;
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            w->slot_cx[i][k] = i, w->slot_cz[i][k] = k;
    w->edits = 0;
    w->n_edits = w->cap_edits = 0;
    w->chunks_made = 0;
    w->spawn_x = w->spawn_z = 0;
    w->hand_built = 0;
    w->half = 0;
    w->realm = REALM_SURFACE;
    w->other = 0;
    w->n_other = w->cap_other = 0;
    if (ok)
        return 0;
    world_free(w);
    return -1;
}

static void forget_edits(World *w)
{
    for (int i = 0; i < w->n_edits; i++) {
        free(w->edits[i].at);
        free(w->edits[i].block);
    }
    w->n_edits = 0;
}

void world_swap_realm(World *w)
{
    ChunkEdits *e = w->edits;
    const int n = w->n_edits, cap = w->cap_edits;
    w->edits = w->other, w->n_edits = w->n_other, w->cap_edits = w->cap_other;
    w->other = e, w->n_other = n, w->cap_other = cap;
    w->realm = !w->realm;
    w->half = 0;                       /* a half-made chunk is of the other realm: drop it */
}

void world_clear(World *w)
{
    memset(w->blocks, 0, WORLD_VOLUME);
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            w->slot_cx[i][k] = i, w->slot_cz[i][k] = k;
    forget_edits(w);
    world_swap_realm(w);
    forget_edits(w);
    world_swap_realm(w);
    w->realm = REALM_SURFACE;          /* (swapped twice: the same sets as before) */
    w->hand_built = 1;
    world_refresh(w);
}

void world_free(World *w)
{
    for (int r = 0; r < 2; r++) {
        forget_edits(w);
        free(w->edits);
        w->edits = 0;
        w->cap_edits = 0;
        world_swap_realm(w);
    }
    free(w->blocks);
    w->blocks = 0;
    for (int i = 0; i < TOP_LEVELS; i++) {
        free(w->tops[i]);
        w->tops[i] = 0;
    }
    free(w->cols);
    w->cols = 0;
}

/* 1 + the highest block's y in column (x, z); 0 if all air. Columns start on 64-byte boundaries (calloc'd, WIDX), so they are read 4 blocks at a
 * time from the top; the highest non-air byte of a word is its highest block (little
 * endian). */
typedef uint32_t __attribute__((may_alias)) word4;
static uint8_t column_height(const World *w, int x, int z)
{
    const word4 *col = (const word4 *)(const void *)(w->blocks + WIDX(x, 0, z));
    for (int q = WORLD_H / 4; --q >= 0;)
        if (col[q])
            return (uint8_t)(4 * q + ((31 - __builtin_clz(col[q])) >> 3) + 1);
    return 0;
}

/* The finest patch holding column (x, z): the highest of its columns. */
static uint8_t finest_height(const World *w, int x, int z)
{
    const int n = 1 << FINEST_LOG;
    uint8_t top = 0;
    x &= -n, z &= -n;
    for (int i = x; i < x + n; i++)
        for (int k = z; k < z + n; k++)
            if (w->cols[COL_IDX(i, k)] > top)
                top = w->cols[COL_IDX(i, k)];
    return top;
}

/* A level-i patch's height (i below the finest): the highest of its four quarters. */
static uint8_t level_height(const World *w, int i, int x, int z)
{
    const int h = 1 << TOP_LOG(i + 1);
    x &= -2 * h, z &= -2 * h;
    const uint8_t *q = w->tops[i + 1];
    uint8_t top = 0;
    for (int a = x; a < x + 2 * h; a += h)
        for (int b = z; b < z + 2 * h; b += h)
            if (q[TOP_IDX(i + 1, a, b)] > top)
                top = q[TOP_IDX(i + 1, a, b)];
    return top;
}

void world_refresh_chunk(World *w, int cx, int cz)
{
    const int x0 = cx * CHUNK, z0 = cz * CHUNK, f = TOP_LEVELS - 1;
    for (int x = x0; x < x0 + CHUNK; x++)
        for (int z = z0; z < z0 + CHUNK; z++)
            w->cols[COL_IDX(x, z)] = column_height(w, x, z);
    for (int x = x0; x < x0 + CHUNK; x += 1 << FINEST_LOG)
        for (int z = z0; z < z0 + CHUNK; z += 1 << FINEST_LOG)
            w->tops[f][TOP_IDX(f, x, z)] = finest_height(w, x, z);
    for (int i = f - 1; i >= 0; i--)
        for (int x = x0; x < x0 + CHUNK; x += 1 << TOP_LOG(i))
            for (int z = z0; z < z0 + CHUNK; z += 1 << TOP_LOG(i))
                w->tops[i][TOP_IDX(i, x, z)] = level_height(w, i, x, z);
    for (int x = x0; x < x0 + CHUNK; x += 1 << TOP_LOG(0))
        for (int z = z0; z < z0 + CHUNK; z += 1 << TOP_LOG(0))
            if (w->tops[0][TOP_IDX(0, x, z)] > w->top)
                w->top = w->tops[0][TOP_IDX(0, x, z)];
}

void world_refresh(World *w)
{
    const int f = TOP_LEVELS - 1;
    for (int x = 0; x < WORLD_XZ; x++)
        for (int z = 0; z < WORLD_XZ; z++)
            w->cols[COL_IDX(x, z)] = column_height(w, x, z);
    for (int x = 0; x < WORLD_XZ; x += 1 << FINEST_LOG)
        for (int z = 0; z < WORLD_XZ; z += 1 << FINEST_LOG)
            w->tops[f][TOP_IDX(f, x, z)] = finest_height(w, x, z);
    for (int i = f - 1; i >= 0; i--)
        for (int x = 0; x < WORLD_XZ; x += 1 << TOP_LOG(i))
            for (int z = 0; z < WORLD_XZ; z += 1 << TOP_LOG(i))
                w->tops[i][TOP_IDX(i, x, z)] = level_height(w, i, x, z);
    w->top = 0;
    for (int k = 0; k < TOP_SIZE(0); k++)
        if (w->tops[0][k] > w->top)
            w->top = w->tops[0][k];
}

static ChunkEdits *edits_of(World *w, int cx, int cz, int make)
{
    for (int i = 0; i < w->n_edits; i++)
        if (w->edits[i].cx == cx && w->edits[i].cz == cz)
            return &w->edits[i];
    if (!make)
        return 0;
    if (w->n_edits == w->cap_edits) {
        int cap = w->cap_edits ? 2 * w->cap_edits : 16;
        ChunkEdits *e = realloc(w->edits, (size_t)cap * sizeof *e);
        if (!e)
            return 0;
        w->edits = e, w->cap_edits = cap;
    }
    ChunkEdits *e = &w->edits[w->n_edits++];
    e->cx = cx, e->cz = cz, e->n = e->cap = 0, e->at = 0, e->block = 0;
    return e;
}

/* Remember a change; if memory runs out it is only lost when the chunk is made again. */
int world_remember(World *w, int x, int y, int z, uint8_t b)
{
    if ((unsigned)y >= WORLD_H)
        return -1;
    ChunkEdits *e = edits_of(w, chunk_of(x), chunk_of(z), 1);
    if (!e)
        return -1;
    const uint16_t at = (uint16_t)((x & (CHUNK - 1)) << 10 | (z & (CHUNK - 1)) << 6 | y);
    for (int i = 0; i < e->n; i++)
        if (e->at[i] == at) {
            e->block[i] = b;
            return 0;
        }
    if (e->n == e->cap) {
        int cap = e->cap ? 2 * e->cap : 16;
        if (cap > 0xFFFF)
            return -1;
        uint16_t *a = realloc(e->at, (size_t)cap * sizeof *a);
        if (!a)
            return -1;
        e->at = a;
        uint8_t *k = realloc(e->block, (size_t)cap);
        if (!k)
            return -1;
        e->block = k, e->cap = (uint16_t)cap;
    }
    e->at[e->n] = at, e->block[e->n] = b, e->n++;
    return 0;
}

int world_edited(const World *w, int x, int y, int z)
{
    const int cx = chunk_of(x), cz = chunk_of(z);
    const uint16_t at = (uint16_t)((x & (CHUNK - 1)) << 10 | (z & (CHUNK - 1)) << 6 | y);
    for (int i = 0; i < w->n_edits; i++)
        if (w->edits[i].cx == cx && w->edits[i].cz == cz)
            for (int k = 0; k < w->edits[i].n; k++)
                if (w->edits[i].at[k] == at)
                    return 1;
    return 0;
}

void world_apply_edits(World *w, int cx, int cz)
{
    const ChunkEdits *e = edits_of(w, cx, cz, 0);
    if (!e)
        return;
    for (int i = 0; i < e->n; i++) {
        int x = cx * CHUNK + (e->at[i] >> 10), z = cz * CHUNK + ((e->at[i] >> 6) & 15);
        w->blocks[WIDX(x, e->at[i] & 63, z)] = e->block[i];
    }
}

int world_underground(const World *w, int x, int y, int z)
{
    if (w->realm == REALM_HOLLOW)
        return 1;                       /* under its rock sky everywhere */
    if (!world_loaded(w, x, z))
        return 0;
    const uint8_t *col = w->blocks + WIDX(x, 0, z);
    for (int k = y + 1 < 0 ? 0 : y + 1; k < w->top && k < WORLD_H; k++)
        switch (col[k]) {
        case B_GRASS: case B_DIRT: case B_STONE: case B_SAND: case B_GRAVEL: case B_CLAY:
        case B_SANDSTONE: case B_SNOW: case B_SLATE: case B_COAL_ORE: case B_AMBER_ORE:
        case B_IRON_ORE: case B_COPPER_ORE: case B_CRYSTAL_ORE:
        case B_MUD: case B_PEAT: case B_DRY_GRASS: case B_RED_SAND: case B_SCREE:
        case B_PACKED_SNOW: case B_PACKED_ICE: case B_CHALK: case B_RED_ROCK: case B_OCHRE_ROCK:
        case B_CREAM_ROCK: case B_BASALT: case B_MARBLE: case B_FLINT:
            return 1;
        default:
            break;
        }
    return 0;
}

int world_edit_count(const World *w)
{
    int n = 0;
    for (int i = 0; i < w->n_edits; i++)
        n += w->edits[i].n;
    for (int i = 0; i < w->n_other; i++)
        n += w->other[i].n;
    return n;
}

void world_edit(World *w, int x, int y, int z, uint8_t b)
{
    if (!world_loaded(w, x, z) || (unsigned)y >= WORLD_H)
        return;
    world_remember(w, x, y, z, b);
    world_set(w, x, y, z, b);
}

void world_set(World *w, int x, int y, int z, uint8_t b)
{
    if (!world_loaded(w, x, z) || (unsigned)y >= WORLD_H)
        return;
    w->blocks[WIDX(x, y, z)] = b;
    uint8_t *const col = &w->cols[COL_IDX(x, z)];
    if (b != B_AIR) {
        if (y + 1 > *col)
            *col = (uint8_t)(y + 1);
        for (int i = 0; i < TOP_LEVELS; i++) {
            uint8_t *t = &w->tops[i][TOP_IDX(i, x, z)];
            if (y + 1 > *t)
                *t = (uint8_t)(y + 1);
        }
        if (y + 1 > w->top)
            w->top = y + 1;
        return;
    }
    /* removing a block can only lower patches whose height it set, finest first */
    if (y + 1 != *col)
        return;
    *col = column_height(w, x, z);
    const int f = TOP_LEVELS - 1;
    uint8_t *t = &w->tops[f][TOP_IDX(f, x, z)];
    if (y + 1 != *t)
        return;
    *t = finest_height(w, x, z);
    for (int i = f - 1; i >= 0; i--) {
        t = &w->tops[i][TOP_IDX(i, x, z)];
        if (y + 1 != *t)
            return;
        *t = level_height(w, i, x, z);
    }
}

Pick world_pick(const World *w, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist)
{
    Pick pk = {0};
    fix o[3] = {ox, oy, oz}, d[3] = {dx, dy, dz};
    int p[3], step[3];
    int64_t tmax[3], tdelta[3];
    for (int i = 0; i < 3; i++) {
        p[i] = FLOOR(o[i]);
        step[i] = d[i] >= 0 ? 1 : -1;
        uint32_t a = (uint32_t)(d[i] < 0 ? -d[i] : d[i]);
        tdelta[i] = a ? (int64_t)(((uint64_t)1 << 32) / a) : ((int64_t)1 << 40);
        int64_t frac = o[i] & (FIX_ONE - 1);
        int64_t to_edge = d[i] > 0 ? FIX_ONE - frac : frac;
        tmax[i] = (to_edge * tdelta[i]) >> FIX_SHIFT;
    }
    for (int n = 0; n < 256; n++) {
        int i = tmax[0] <= tmax[1] ? (tmax[0] <= tmax[2] ? 0 : 2) : (tmax[1] <= tmax[2] ? 1 : 2);
        if (tmax[i] > max_dist)
            break;
        fix t = (fix)tmax[i];
        p[i] += step[i];
        tmax[i] += tdelta[i];
        if (block_firm(world_get(w, p[0], p[1], p[2]))) {
            pk.hit = 1;
            pk.x = p[0], pk.y = p[1], pk.z = p[2];
            int nrm[3] = {0, 0, 0};
            nrm[i] = -step[i];
            pk.nx = nrm[0], pk.ny = nrm[1], pk.nz = nrm[2];
            pk.dist = t;
            break;
        }
    }
    return pk;
}

uint32_t world_chunk_checksum(const World *w, int cx, int cz)
{
    uint32_t h = 2166136261u;
    for (int x = cx * CHUNK; x < cx * CHUNK + CHUNK; x++)
        for (int z = cz * CHUNK; z < cz * CHUNK + CHUNK; z++)
            for (int y = 0; y < WORLD_H; y++)
                h = (h ^ w->blocks[WIDX(x, y, z)]) * 16777619u;
    return h;
}

uint32_t world_checksum(const World *w)
{
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < WORLD_VOLUME; i++)
        h = (h ^ w->blocks[i]) * 16777619u;
    return h;
}
