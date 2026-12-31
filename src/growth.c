#include "growth.h"

#define NEAR 3                    /* chunks each way */

static uint32_t rnd(Growth *g)
{
    uint32_t x = g->rng ? g->rng : 0x9E3779B9u;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return g->rng = x;
}

void growth_reset(Growth *g, uint32_t seed)
{
    g->rng = seed * 2654435761u + 9, g->ms = 0;
}

int growth_holds(Block plant, Block ground)
{
    if (shape_wart(plant))
        return ground == B_ASH_SAND;
    if (shape_wheat(plant))
        return ground == B_SOIL || ground == B_WET_SOIL;
    if ((plant == S_PLANT + PLANT_TOAD_BROWN || plant == S_PLANT + PLANT_TOAD_RED) &&
        (ground == B_MOULD || ground == B_STONE || ground == B_EMBER_ROCK || ground == B_EMBER_MOSS || ground == B_ASH_SAND))
        return 1;
    if (plant == S_PLANT + PLANT_DEAD && (ground == B_SAND || ground == B_RED_SAND || ground == B_CLAY_TILES))
        return 1;
    return ground == B_GRASS || ground == B_DRY_GRASS || ground == B_DIRT || ground == B_SNOW || ground == B_PEAT ||
           ground == B_MUD || ground == B_MOSS || ground == B_SOIL || ground == B_WET_SOIL;
}

int growth_wet(const World *w, int x, int y, int z)
{
    for (int dx = -4; dx <= 4; dx++)
        for (int dz = -4; dz <= 4; dz++)
            for (int dy = 0; dy <= 1; dy++)
                if (block_wet(world_get(w, x + dx, y + dy, z + dz)))
                    return 1;
    return 0;
}

static void leaf(World *w, int x, int y, int z, Block b)
{
    if (world_loaded(w, x, z) && (unsigned)y < WORLD_H && world_get(w, x, y, z) == B_AIR)
        world_edit(w, x, y, z, b);
}

int growth_tree(World *w, int x, int y, int z, int kind, uint32_t r)
{
    static const uint8_t TALL[SAPLINGS] = {4, 6, 5, 4, 7, 4, 5},
                         LOG[SAPLINGS] = {B_LOG, B_LOG, B_PALE_LOG, B_SAVANNA_LOG, B_RAIN_LOG, B_LOG, B_DARK_LOG},
                         LEAF[SAPLINGS] = {B_LEAVES, B_NEEDLES, B_PALE_LEAVES, B_SAVANNA_LEAVES, B_RAIN_LEAVES, B_BLOSSOM_LEAVES, B_DARK_LEAVES};
    static const int8_t TIER[] = {0, 1, 1, 2, 1, 2, 1};
    const int ground = y - 1, top = ground + TALL[kind] + (int)(r % (kind == SAP_SAVANNA ? 2 : 3));
    if (top + 2 >= WORLD_H)
        return 0;
    for (int k = y + 1; k <= top + 1; k++)               /* a clear way up */
        if (block_firm(world_get(w, x, k, z)))
            return 0;
    /* the trunk first, so no leaf takes its place */
    world_edit(w, x, ground, z, B_DIRT);
    for (int k = y; k <= (kind == SAP_SAVANNA ? top - 1 : top); k++)
        world_edit(w, x, k, z, LOG[kind]);
    for (int dy = -7; dy <= 1; dy++)
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++) {
                const int ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz, m = ax > az ? ax : az;
                const int odd = ((uint32_t)(dx * 7 + dz * 13 + dy * 5 + 64) * 2654435761u ^ r) >> 13 & 1;
                int in = 0;
                switch (kind) {
                case SAP_BROAD: case SAP_RAIN: case SAP_BLOSSOM: case SAP_DARK: {
                    const int wide = dy <= -1 ? 2 : 1;
                    in = dy >= -2 && m <= wide && !(ax == wide && az == wide && (odd || (wide == 1 && dy == 1)));
                    in |= kind == SAP_RAIN && dy == -4 && m <= 1;
                    break;
                }
                case SAP_PALE:
                    in = dy >= -3 && (dy == 1 ? m == 0 : m <= 1 && !(dx && dz && (dy == -3 || dy == 0) && odd));
                    break;
                case SAP_SAVANNA:
                    in = dy == 0 ? !(ax == 2 && az == 2) : dy == 1 && m == 1 && odd;
                    break;
                default: {                               /* a pine's tiers from the tip down */
                    const int k = 1 - dy, wide = k < (int)sizeof TIER ? TIER[k] : -1;
                    in = top + dy > ground + 2 && m <= wide && !(ax == 2 && az == 2) && !(k == 1 && dx && dz);
                    break;
                }
                }
                if (in)
                    leaf(w, x + dx, top + dy, z + dz, LEAF[kind]);
            }
    return 1;
}

int growth_update(Growth *g, World *w, int px, int pz, int rain, int dt_ms)
{
    int changed = 0;
    g->ms += dt_ms;
    if (g->ms < 1000)
        return 0;
    g->ms = 0;
    for (int cx = chunk_of(px) - NEAR; cx <= chunk_of(px) + NEAR; cx++)
        for (int cz = chunk_of(pz) - NEAR; cz <= chunk_of(pz) + NEAR; cz++) {
            const ShapeSlot *s = &w->shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)];
            if (!s->n || !world_loaded(w, cx * CHUNK, cz * CHUNK))
                continue;
            for (int i = 0; i < s->n; i++) {             /* (the list changes under us: one look each) */
                const Block b = s->id[i];
                if (!shape_wheat(b) && !shape_sapling(b) && !shape_wart(b))
                    continue;
                const int x = cx * CHUNK + (s->at[i] >> 10), z = cz * CHUNK + (s->at[i] >> 6 & 15), y = s->at[i] & 63;
                const uint32_t r = rnd(g);
                if (shape_wart(b)) {                     /* (it needs no light and no water) */
                    if (b < S_WART + WART_STAGES - 1 && r % WART_STAGE_S == 0)
                        world_edit(w, x, y, z, (Block)(b + 1)), changed++;
                    continue;
                }
                if (shape_sapling(b)) {
                    if (r % SAPLING_S == 0)
                        changed += growth_tree(w, x, y, z, b - S_SAPLING, r >> 8);
                    continue;
                }
                const int wet = world_get(w, x, y - 1, z) == B_WET_SOIL;
                if (r % 16 == 1) {                       /* now and then: is its soil still wet? */
                    const int now = growth_wet(w, x, y - 1, z) || (rain && world_open_sky(w, x, y, z));
                    if (now != wet)
                        world_edit(w, x, y - 1, z, now ? B_WET_SOIL : B_SOIL), changed++;
                }
                if ((r >> 8) % (uint32_t)(WHEAT_STAGE_S * (wet ? 1 : 2)) == 0) {
                    world_edit(w, x, y, z, b + 1 < S_SAPLING ? (Block)(b + 1) : B_WHEAT);
                    changed++;
                }
            }
        }
    return changed;
}
