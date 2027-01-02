#include "growth.h"
#include <string.h>
#include "worldgen.h"
#define VOID_S 90                 /* a bloom of yours grows after about so long */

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
    if (shape_crop(plant))                               /* (a village's fields are of peat) */
        return ground == B_SOIL || ground == B_WET_SOIL || ground == B_PEAT;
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

int growth_fungus(World *w, int x, int y, int z, int blue, uint32_t r)
{
    const int top = y + 4 + (int)(r % 4);
    if (top + 2 >= WORLD_H)
        return 0;
    for (int k = y + 1; k <= top + 1; k++)
        if (block_firm(world_get(w, x, k, z)))
            return 0;
    for (int k = y; k <= top; k++)
        world_edit(w, x, k, z, blue ? B_GLOWCAP_STALK : B_EMBER_STALK);
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++) {
            const int ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz, far = ax > az ? ax : az;
            const uint32_t k = ((uint32_t)(dx * 7 + dz * 13 + 64) * 2654435761u ^ r * 2246822519u) >> 9;
            if (ax + az == 4)
                continue;
            for (int q = far < 2; q >= (far == 2 ? -(int)(k >> 8 & 1) - (int)(k >> 9 & 1) : 0); q--)
                if (world_get(w, x + dx, top + q, z + dz) == B_AIR)
                    world_edit(w, x + dx, top + q, z + dz, q == 0 && k % 11 == 0 ? B_GLOWROCK : blue ? B_GLOWCAP : B_EMBER_CAP);
        }
    return 1;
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

/* A melon or a pumpkin comes beside its stem, unless it has one. */
static int fruit(World *w, int x, int y, int z, Block stem, uint32_t r)
{
    const Block of = crop_kind(stem) == CROP_MELON ? B_MELON : B_PUMPKIN;
    for (int s = 0; s < 4; s++)
        if (world_get(w, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]) == of)
            return 0;
    const int nx = x + SIDE_STEP[r & 3][0], nz = z + SIDE_STEP[r & 3][1];
    if (!world_loaded(w, nx, nz) || world_get(w, nx, y, nz) != B_AIR || !growth_holds(S_PLANT + PLANT_TUFT, world_get(w, nx, y - 1, nz)))
        return 0;
    const Block under = world_get(w, nx, y - 1, nz);
    if (under == B_SOIL || under == B_WET_SOIL)
        world_edit(w, nx, y - 1, nz, B_DIRT);
    world_edit(w, nx, y, nz, of);
    return 1;
}

/* Reeds someone put there, or cut, go up: by water, three high at the most. */
static int reeds(World *w, int x, int y, int z)
{
    int low = y;
    while (world_get(w, x, low - 1, z) == B_REEDS)
        low--;
    if (y - low >= 2 || y + 1 >= WORLD_H || world_get(w, x, y + 1, z) != B_AIR || (!world_edited(w, x, low, z) && !world_edited(w, x, y + 1, z)))
        return 0;
    for (int s = 0; s < 4; s++)
        if (block_wet(world_get(w, x + SIDE_STEP[s][0], low - 1, z + SIDE_STEP[s][1]))) {
            world_edit(w, x, y + 1, z, B_REEDS);
            return 1;
        }
    return 0;
}

/* Kelp someone put there, or cut, goes up to under the surface. */
static int kelp(World *w, int x, int y, int z)
{
    if (!world_edited(w, x, y, z) || world_thing(w, x, y + 1, z) != B_WATER || world_get(w, x, y + 2, z) != B_WATER)
        return 0;
    world_edit(w, x, y, z, S_KELP), world_edit(w, x, y + 1, z, S_KELP_TOP);
    return 1;
}

int growth_void(World *w, int x, int y, int z, uint32_t r)
{
    int8_t at[VOID_PLANT_MOST][4];
    if (!world_edited(w, x, y, z) || world_get(w, x, y - 1, z) != B_PALE_STONE)
        return 0;
    const int n = worldgen_void_plant(r, at);
    for (int i = 1; i < n; i++)
        if (y + at[i][1] >= WORLD_H - 1 || !world_loaded(w, x + at[i][0], z + at[i][2]) || world_get(w, x + at[i][0], y + at[i][1], z + at[i][2]) != B_AIR)
            return 0;
    for (int i = 0; i < n; i++)
        world_edit(w, x + at[i][0], y + at[i][1], z + at[i][2], at[i][3] ? S_BLOOM : S_STALK);
    return 1;
}

void leaves_reset(Leaves *l, uint32_t seed) { memset(l, 0, sizeof *l), l->rng = seed * 40503u + 77; }

static int is_log(Block b) { return b == B_LOG || b == B_PALE_LOG || b == B_SAVANNA_LOG || b == B_RAIN_LOG || b == B_DARK_LOG; }
static const int8_t ROUND[6][3] = {{0, -1, 0}, {-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}};

int leaves_held(const World *w, int x, int y, int z)
{
    enum { R = LEAF_REACH, D = 2 * R + 1, MOST = 400 };
    uint8_t been[(D * D * D + 7) / 8];
    int8_t q[MOST][4];
    int n = 1;
    memset(been, 0, sizeof been);
#define BEEN(a, b, c) (((a) + R) * D * D + ((b) + R) * D + (c) + R)
    been[BEEN(0, 0, 0) >> 3] |= (uint8_t)(1 << (BEEN(0, 0, 0) & 7));
    memset(q[0], 0, sizeof q[0]);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 6; k++) {
            const int dx = q[i][0] + ROUND[k][0], dy = q[i][1] + ROUND[k][1], dz = q[i][2] + ROUND[k][2], far = q[i][3] + 1;
            const int bit = BEEN(dx, dy, dz);
            if (been[bit >> 3] >> (bit & 7) & 1)
                continue;
            been[bit >> 3] |= (uint8_t)(1 << (bit & 7));
            if (!world_loaded(w, x + dx, z + dz))
                return 1;                                /* (who knows) */
            const Block b = world_get(w, x + dx, y + dy, z + dz);
            if (is_log(b))
                return 1;
            if (leaf_kind(b) >= 0 && far < R) {
                if (n == MOST)
                    return 1;
                q[n][0] = (int8_t)dx, q[n][1] = (int8_t)dy, q[n][2] = (int8_t)dz, q[n][3] = (int8_t)far, n++;
            }
        }
#undef BEEN
    return 0;
}

void leaves_poke(Leaves *l, const World *w, int x, int y, int z)
{
    for (int k = 0; k < 6 && l->n < LEAF_WAITS; k++) {
        const int nx = x + ROUND[k][0], ny = y + ROUND[k][1], nz = z + ROUND[k][2];
        if ((unsigned)ny >= WORLD_H || leaf_kind(world_get(w, nx, ny, nz)) < 0)
            continue;
        int in = 0;
        for (int i = 0; i < l->n && !in; i++)
            in = l->at[i].x == nx && l->at[i].z == nz && l->at[i].y == ny;
        if (!in)
            l->at[l->n].x = nx, l->at[l->n].z = nz, l->at[l->n].y = (uint8_t)ny, l->at[l->n].realm = (uint8_t)w->realm, l->n++;
    }
}

int leaves_update(Leaves *l, const World *w, int dt_ms, int *x, int *y, int *z, Block *was)
{
    if (!l->n)
        return 0;
    if ((l->ms += dt_ms) < LEAF_MS)
        return 0;
    l->ms = 0;
    uint32_t r = l->rng;
    r ^= r << 13, r ^= r >> 17, r ^= r << 5, l->rng = r;
    const int i = (int)(r % (uint32_t)l->n), realm = l->at[i].realm;
    *x = l->at[i].x, *y = l->at[i].y, *z = l->at[i].z;
    l->at[i] = l->at[--l->n];
    if (realm != w->realm || !world_loaded(w, *x, *z))
        return 0;
    *was = world_get(w, *x, *y, *z);
    return leaf_kind(*was) >= 0 && world_changed_to(w, *x, *y, *z) < S_KEPT && !leaves_held(w, *x, *y, *z);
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
                if (!shape_wheat(b) && !shape_sapling(b) && !shape_wart(b) && !shape_crop(b) && b != B_REEDS && b != S_KELP_TOP && b != S_BLOOM)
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
                if (b == S_BLOOM) {
                    changed += r % VOID_S == 0 && growth_void(w, x, y, z, r >> 8);
                    continue;
                }
                if (b == S_KELP_TOP) {
                    changed += r % KELP_S == 0 && kelp(w, x, y, z);
                    continue;
                }
                if (b == B_REEDS) {
                    changed += r % REEDS_S == 0 && reeds(w, x, y, z);
                    continue;
                }
                const int wet = world_get(w, x, y - 1, z) == B_WET_SOIL;
                if (r % 16 == 1) {                       /* now and then: is its soil still wet? */
                    const int now = growth_wet(w, x, y - 1, z) || (rain && world_open_sky(w, x, y, z));
                    if (now != wet && world_get(w, x, y - 1, z) != B_PEAT)
                        world_edit(w, x, y - 1, z, now ? B_WET_SOIL : B_SOIL), changed++;
                }
                if (shape_crop(b) && crop_stage(b) == CROP_STAGES - 1) {
                    changed += crop_kind(b) >= CROP_MELON && (r >> 8) % FRUIT_S == 0 && fruit(w, x, y, z, b, r >> 20);
                    continue;
                }
                if ((r >> 8) % (uint32_t)(WHEAT_STAGE_S * (wet ? 1 : 2)) == 0) {
                    world_edit(w, x, y, z, shape_crop(b) || b + 1 < S_SAPLING ? (Block)(b + 1) : B_WHEAT);
                    changed++;
                }
            }
        }
    return changed;
}
