/* ---- the Ember's great buildings (3.0), part of worldgen.c: the fortress grown, and the hold ----
 *
 * Only in worlds whose land is LAND_FULL. The fortress (fort_column's hall, bridges and towers) gets
 * a ring of bridges with four corner houses, a throne hall in the west, a garden of wart in the east
 * and a cage of cinder wisps in the north. Of the areas without a fortress three in four have a hold:
 * a ruined black keep of four parts round a crossed courtyard. The treasury (north-west) is a pit
 * with lava under a pier of gold; the stable (north-east) has pens; the quarters (south-east) two
 * floors of rooms; and in the south-west a terrace looks over a broken bridge.
 *
 * A column at a time: k_set puts a block, shapes without a byte of their own by worldgen_late. */
#define HOLD_FLOOR 22                   /* its courtyard's top block; you stand on this + 1 */
#define KEEP_R 22
#define KEEP_OUT 32                     /* so far the bridge */
#define EMBER_MIX(seed, x, y, z) hash3((seed) + 31, x, y, z)

typedef struct { uint8_t *c; int x, z; uint32_t seed; } KCol;

static void k_set(const KCol *k, int y, Block b)
{
    const int late = b >= S_NEW && !shape_crop(b);
    k->c[y] = late ? B_AIR : raw_of(b);
    if (late)
        worldgen_late(k->x, y, k->z, b);
}

static void k_run(const KCol *k, int from, int to, Block b)      /* from .. to, both */
{
    for (int y = from; y <= to; y++)
        k->c[y] = (uint8_t)b;
}

/* down to the rock (or the lava's bed) under y */
static void k_foot(const KCol *k, int y, Block b)
{
    for (; y > 1 && (k->c[y] == B_AIR || k->c[y] == B_LAVA); y--)
        k->c[y] = (uint8_t)b;
}

/* ---- the fortress ---- */

/* the middle of a bridge's side, where another one meets it, stays open */
static void fort_ring(const KCol *k, int dx, int dz)
{
    const int ax = absi(dx), az = absi(dz), along = ax > az ? ax : az, across = ax > az ? az : ax, f = FORT_FLOOR;
    if (along < 14 || along > 18 || across <= 2)
        return;
    const int edge = (along == 14 || along == 18) && across > 2;
    k->c[f] = B_EMBER_BRICKS;
    for (int y = 1; y <= 4; y++)
        k->c[f + y] = edge && y <= 1 + (across % 4 == 0) ? B_EMBER_BRICKS : B_AIR;
    if (across >= 7 && across <= 8)
        k_foot(k, f - 1, B_EMBER_BRICKS);
}

/* the four corner houses, 9 x 9 about (+-16, +-16): u, v from the middle */
static void fort_corner(const KCol *k, int dx, int dz)
{
    const int u = absi(dx) - 16, v = absi(dz) - 16, au = absi(u), av = absi(v), f = FORT_FLOOR;
    if (au > 4 || av > 4)
        return;
    const int edge = au == 4 || av == 4, door = (u == -4 && av <= 1) || (v == -4 && au <= 1);
    k->c[f] = B_EMBER_BRICKS;
    for (int y = 1; y <= 5; y++)
        k->c[f + y] = edge && !(door && y <= 3) && !(y == 3 && !door && (au == 2 || av == 2)) ? B_EMBER_BRICKS : B_AIR;
    k->c[f + 6] = B_EMBER_BRICKS;
    if (edge && (au + av) % 2 == 0)
        k->c[f + 7] = B_EMBER_BRICKS;
    if (au >= 3 && av >= 3)
        k_foot(k, f - 1, B_EMBER_BRICKS);
    if (edge)
        return;
    if (au == 3 && av == 3)
        k->c[f + 4] = B_GLOWROCK;
    if (dx > 0 && dz > 0 && u == 3 && v == 0)
        k->c[f + 1] = B_CHEST;
    if (dx < 0 && dz > 0 && u == 0 && v == 3)
        k->c[f + 1] = B_CHEST;
    if (dx < 0 && dz > 0 && v == 1 && u >= -1 && u <= 3)         /* a table with a bench of stairs before it */
        k_set(k, f + 1, u == 3 ? stairs_of(MAT_EMBER, SIDE_S, 0) : slab_of(MAT_EMBER, 0));
    if (dx > 0 && dz < 0 && au <= 2 && av <= 2 && (au | av))        /* a bed of wart round a lamp */
        k->c[f] = B_ASH_SAND, k_set(k, f + 1, (Block)(S_WART + (EMBER_MIX(k->seed, k->x, 1, k->z) >> 5) % WART_STAGES));
    if (dx > 0 && dz < 0 && !(au | av))
        k->c[f] = B_GLOWROCK;
}

/* the throne hall: what was the western tower, 22 to 34 out and 13 across */
static void fort_throne(const KCol *k, int out, int dz)
{
    const int av = absi(dz), f = FORT_FLOOR;
    if (out < 20 || out > 32 || av > 6)
        return;
    const int edge = out == 20 || out == 32 || av == 6, door = out == 20 && av <= 1;
    k->c[f] = B_EMBER_BRICKS;
    for (int y = 1; y <= 7; y++)
        k->c[f + y] = edge && !(door && y <= 4) && !(av == 6 && y >= 3 && y <= 5 && out % 3 == 0) ? B_EMBER_BRICKS : B_AIR;
    k->c[f + 8] = B_EMBER_BRICKS;
    if (edge && (out + av) % 2)
        k->c[f + 9] = B_EMBER_BRICKS;
    if ((out == 20 || out == 21 || out >= 31) && av >= 5)
        k_foot(k, f - 1, B_EMBER_BRICKS);
    if (edge)
        return;
    if (av == 4 && out % 4 == 3)                                 /* pillars, a lamp in each head */
        k_run(k, f + 1, f + 7, B_EMBER_BRICKS), k->c[f + 5] = B_GLOWROCK;
    if (out == 28 && av <= 3)
        k_set(k, f + 1, stairs_of(MAT_EMBER, SIDE_W, 0));
    else if (out > 28)
        k->c[f + 1] = B_EMBER_BRICKS;
    if (out == 31 && av <= 1)                                    /* the throne, gold at its arms */
        k_set(k, f + 2, av ? B_GOLD_BLOCK : stairs_of(MAT_QUARTZ, SIDE_W, 0)), k->c[f + 3] = av ? B_AIR : B_QUARTZ, k->c[f + 4] = av ? B_AIR : B_GOLD_BLOCK;
    if (out == 31 && av == 3)
        k->c[f + 2] = B_CHEST;
}

/* the open tower in the north: up a stair to the cage */
static void fort_cage(const KCol *k, int out, int dx)
{
    const int ax = absi(dx), f = FORT_FLOOR;
    if (out < 24 || out > 32 || ax > 4)
        return;
    for (int y = 1; y <= 8; y++)
        k->c[f + y] = B_AIR;
    k->c[f] = B_EMBER_BRICKS;
    if (out <= 25) {
        if (ax <= 1)
            k_set(k, f + 1 + (out == 25), stairs_of(MAT_EMBER, SIDE_N, 0)), out == 25 ? (void)(k->c[f + 1] = B_EMBER_BRICKS) : (void)0;
        else if (ax == 2)
            k_run(k, f + 1, f + 2, B_EMBER_BRICKS);
        return;
    }
    k_run(k, f + 1, f + 2, B_EMBER_BRICKS);
    if ((ax == 4 || out == 32 || (out == 26 && ax > 1)))
        k_set(k, f + 3, (Block)(S_WALL + WALL_EMBER));
    if (out == 29 && !ax)
        k->c[f + 3] = B_CAGE;
    if (ax >= 3 && (out <= 27 || out >= 31))
        k_foot(k, f - 1, B_EMBER_BRICKS);
}

/* the garden in the east: beds of wart on both sides of a way */
static void fort_garden(const KCol *k, int out, int dz)
{
    const int av = absi(dz), f = FORT_FLOOR;
    if (out < 22 || out > 32 || av > 5)
        return;
    const int edge = out == 22 || out == 32 || av == 5, door = out == 22 && av <= 1;
    k->c[f] = B_EMBER_BRICKS;
    for (int y = 1; y <= 5; y++)
        k->c[f + y] = edge && !(door && y <= 3) && !(y == 3 && out % 3 == 0) ? B_EMBER_BRICKS : B_AIR;
    k->c[f + 6] = B_EMBER_BRICKS;
    if (edge && (out + av) % 2)
        k->c[f + 7] = B_EMBER_BRICKS;
    if ((out <= 23 || out >= 31) && av >= 4)
        k_foot(k, f - 1, B_EMBER_BRICKS);
    if (edge)
        return;
    if (av >= 2 && out >= 24)
        k->c[f] = out % 4 == 3 && av == 3 ? B_GLOWROCK : B_ASH_SAND,
        k->c[f] == B_ASH_SAND ? k_set(k, f + 1, (Block)(S_WART + (EMBER_MIX(k->seed, k->x, 1, k->z) >> 5) % WART_STAGES)) : (void)0;
    if (out == 31 && !av)
        k->c[f + 1] = B_CHEST;
}

static void fort_grown(const KCol *k, int dx, int dz)
{
    fort_ring(k, dx, dz), fort_corner(k, dx, dz);
    if (dx < 0)
        fort_throne(k, -dx, dz);
    else
        fort_garden(k, dx, dz);
    if (dz < 0)
        fort_cage(k, -dz, dx);
}

/* ---- the hold ---- */

static uint8_t black(const KCol *k, int y)               /* its walls' stone: laid black blocks, worn ones between */
{
    const uint32_t q = EMBER_MIX(k->seed, k->x, y, k->z) >> 6 & 15;
    return q < 8 ? B_SLATE_BRICKS : q < 12 ? B_SLATE_TILES : q < 15 ? B_BASALT : B_COBBLED_SLATE;
}

/* a wall from the ground up to `high`, gnawed at from `sound` up */
static void k_wall(const KCol *k, int high, int sound)
{
    for (int y = HOLD_FLOOR + 1; y <= HOLD_FLOOR + high; y++) {
        const int over = y - HOLD_FLOOR - sound;
        k->c[y] = over > 0 && (int)(EMBER_MIX(k->seed, k->x >> 1, 7, k->z >> 1) >> 7 & 7) < over ? B_AIR : black(k, y);
    }
}

static void hold_treasury(const KCol *k, int u, int v)          /* u, v: 0..17 from its north-west corner */
{
    const int h = HOLD_FLOOR, d = u < v ? u : v, e = 17 - (u > v ? u : v), in = d < e ? d : e;
    const int pu = absi(2 * u - 17), pv = absi(2 * v - 17), door = (u == 17 && (v == 8 || v == 9)) || (v == 17 && (u == 8 || u == 9));
    if (!in) {
        k_wall(k, 9, 6);
        if (door)
            k_run(k, h + 1, h + 3, B_AIR);
        else if ((u + v) % 6 == 0)
            k->c[h + 5] = B_GOLD_BLOCK;
        return;
    }
    if (in <= 2) {                                              /* the way round, and pillars on it */
        if (in == 2 && (u + 2 * v) % 5 == 0 && !(pu < 5 || pv < 5))
            k_run(k, h + 1, h + 5, B_BASALT), k->c[h + 6] = B_GLOWROCK;
        return;
    }
    if (pu <= 3 && pv <= 3) {                                   /* the pier: gold on it, chests on that */
        k_run(k, 3, h - 4, B_BASALT), k_run(k, h - 2, h, B_AIR);
        k->c[h - 3] = pu == 3 && pv == 3 ? B_GOLD_BLOCK : B_SLATE_TILES;
        if (pu == 3 && pv == 3)
            k->c[h - 2] = B_GOLD_BLOCK;
        if (pv == 1 && pu == 1)
            k->c[h - 2] = u == v ? B_CHEST : B_AIR;
        return;
    }
    if (u > 8 && (v == 8 || v == 9) && u < 15 && pu > 3) {      /* a narrow stair down to it from the way round */
        const int y = h - (u == 14 ? 0 : u == 13 ? 1 : u == 12 ? 2 : 3);
        k_run(k, 6, h, B_AIR), k_run(k, 6, 8, B_LAVA);
        k->c[y - 1 > 6 ? y - 1 : 6] = B_BASALT;
        k_set(k, y, stairs_of(MAT_SLATE_BRICKS, SIDE_E, 0));
        if (u == 11)
            k_set(k, y, B_SLATE_TILES);
        return;
    }
    k_run(k, 4, h, B_AIR);
    k_run(k, 4, 9, B_LAVA);
}

static void hold_stable(const KCol *k, int u, int v)
{
    const int h = HOLD_FLOOR, d = u < v ? u : v, e = 17 - (u > v ? u : v), in = d < e ? d : e;
    if (!in) {
        k_wall(k, 5, 3);
        if ((u == 0 && v >= 7 && v <= 10) || (v == 17 && u >= 7 && u <= 10))
            k_run(k, h + 1, h + 4, B_AIR);
        return;
    }
    if (v >= 2 && v <= 6 && u % 5 != 1)
        k->c[h] = B_ASH_SAND;
    if (v == 7 && u >= 1 && u % 5 != 3 && u % 5 != 4)           /* the pens' fronts, and the walls between them */
        k_set(k, h + 1, S_FENCE);
    if (v < 7 && u % 5 == 1 && u > 1)
        k_set(k, h + 1, (Block)(S_WALL + WALL_SLATE)), v % 3 == 1 ? (void)(k_run(k, h + 1, h + 3, B_BASALT)) : (void)0;
    if (v >= 11 && v <= 14 && u >= 11 && u <= 15)               /* a bed of wart by the wall */
        k->c[h] = B_ASH_SAND, k_set(k, h + 1, (Block)(S_WART + (EMBER_MIX(k->seed, k->x, 1, k->z) >> 5) % WART_STAGES));
    if (u == 16 && v == 9)
        k->c[h + 1] = B_CHEST;
    if ((u == 3 || u == 14) && v == 9)
        k_run(k, h + 1, h + 3, B_BASALT), k->c[h + 4] = u == 3 ? B_GOLD_BLOCK : B_GLOWROCK;
}

static void hold_quarters(const KCol *k, int u, int v)
{
    const int h = HOLD_FLOOR, d = u < v ? u : v, e = 17 - (u > v ? u : v), in = d < e ? d : e;
    if (!in) {
        k_wall(k, 11, 7);
        if ((u == 0 && (v == 4 || v == 5)) || (v == 0 && (u == 4 || u == 5)))
            k_run(k, h + 1, h + 3, B_AIR);
        else if ((u + v) % 4 == 2)                               /* slits */
            k->c[h + 3] = k->c[h + 7] = B_AIR;
        return;
    }
    const uint32_t gone = EMBER_MIX(k->seed, k->x >> 1, 3, k->z >> 1) >> 9 & 15;
    const int wall = u == 9 || v == 9, way = (wall && (u == 4 || u == 5 || v == 4 || v == 5 || u == 13 || v == 13));
    const int flight = v == 16 && u >= 2 && u <= 6;             /* the stair, along the south wall */
    if (wall && !way)
        k_run(k, h + 1, h + 3, B_SLATE_BRICKS), k_run(k, h + 5, h + 8, B_SLATE_TILES);
    k->c[h + 4] = flight || (gone == 3 && v < 14) ? B_AIR : B_BASALT;        /* the upper floor, holed */
    k->c[h + 9] = gone < 5 ? B_AIR : black(k, h + 9);            /* and what is left of the roof */
    if (flight && u >= 3)
        k_run(k, h + 1, h + u - 3, B_BASALT), k_set(k, h + u - 2, stairs_of(MAT_SLATE_BRICKS, SIDE_E, 0));
    if ((u == 15 && v == 2) || (u == 2 && v == 13))
        k->c[h + 1] = B_CHEST;
    if (u == 15 && v == 15)
        k->c[h + 4] = B_BASALT, k->c[h + 5] = B_CHEST;
    if ((u == 7 && v == 7) || (u == 11 && v == 11))
        k->c[h + 3] = B_GLOWROCK;
    if (u == 12 && v == 3)
        k->c[h + 1] = B_GOLD_BLOCK;
}

static void hold_terrace(const KCol *k, int u, int v)
{
    const int h = HOLD_FLOOR, d = u < v ? u : v, e = 17 - (u > v ? u : v), in = d < e ? d : e;
    if (v == 8 || v == 9) {                                     /* its stair, from the courtyard */
        if (u == 17 || u == 16 || u == 15) {
            const int y = h + 18 - u;
            k_run(k, h + 1, y - 1, B_BASALT), k_set(k, y, stairs_of(MAT_SLATE_BRICKS, SIDE_W, 0));
            return;
        }
    }
    if (u >= 15)
        return;
    k_run(k, h + 1, h + 3, black(k, h + 1));
    if (!in)
        k_set(k, h + 4, (u + v) % 4 ? (Block)(S_WALL + WALL_SLATE) : (Block)B_SLATE_BRICKS);
    if ((u == 3 || u == 11) && (v == 4 || v == 13))
        k_run(k, h + 4, h + 7, B_BASALT), k->c[h + 8] = B_GOLD_BLOCK;
    if (u >= 4 && u <= 10 && v >= 5 && v <= 12 && (EMBER_MIX(k->seed, k->x >> 1, 4, k->z >> 1) >> 6 & 7) > 1)
        k_set(k, h + 8, slab_of(MAT_SLATE_TILES, 0));
    if (u == 7 && v == 8)
        k->c[h + 4] = B_CHEST;
}

static void hold_column(const KCol *k, int dx, int dz)
{
    const int ax = absi(dx), az = absi(dz), h = HOLD_FLOOR;
    if (dz > KEEP_R && ax <= 2) {                               /* the bridge to the south, broken */
        const uint32_t gone = EMBER_MIX(k->seed, k->x, 5, k->z) >> 5 & 15;
        const int far = dz - KEEP_R;
        if ((int)gone < far - 3)
            return;
        k->c[h] = black(k, h), k->c[h - 1] = B_BASALT;
        for (int y = 1; y <= 4; y++)
            k->c[h + y] = B_AIR;
        if (ax == 2)
            k_set(k, h + 1, (Block)(S_WALL + WALL_SLATE));
        return;
    }
    if (ax > KEEP_R || az > KEEP_R)
        return;
    k_foot(k, h - 1, B_BASALT);
    k->c[h] = (EMBER_MIX(k->seed, k->x, h, k->z) >> 6 & 3) ? B_SLATE_TILES : B_BASALT;
    for (int y = h + 1; y <= h + 12; y++)
        k->c[y] = B_AIR;
    if (ax <= 4 || az <= 4) {                                   /* the courtyard: gates at its ends, a pillar of gold where it crosses */
        const int end = ax > az ? ax : az, side = ax > az ? az : ax;
        if (end == KEEP_R && side >= 2)
            k_wall(k, 7, 5);
        else if (end == KEEP_R)
            k_run(k, h + 5, h + 6, black(k, h + 5));
        if (!ax && !az)
            k_run(k, h + 1, h + 3, B_GOLD_BLOCK), k->c[h + 4] = B_GLOWROCK;
        else if (end <= 1)
            k_set(k, h + 1, ax && az ? (Block)(S_WALL + WALL_SLATE) : slab_of(MAT_SLATE_TILES, 0));
        else if ((end == 10 || end == 17) && side == 3)
            k_run(k, h + 1, h + 3 + (end == 10), B_BASALT), end == 10 ? (void)(k->c[h + 5] = B_GLOWROCK) : (void)0;
        return;
    }
    const int u = dx < 0 ? dx + KEEP_R : dx - 5, v = dz < 0 ? dz + KEEP_R : dz - 5;
    if (dx < 0)
        dz < 0 ? hold_treasury(k, u, v) : hold_terrace(k, u, v);
    else
        dz < 0 ? hold_stable(k, u, v) : hold_quarters(k, u, v);
}

/* What great building of the Ember stands at (x, z): EMBER_*; its middle in *mx, *mz. */
int worldgen_ember_place(uint32_t seed, int x, int z, int *mx, int *mz)
{
    const int fort = worldgen_fortress(seed, x >> FORT_LOG, z >> FORT_LOG, mx, mz);
    const int dx = absi(x - *mx), dz = absi(z - *mz);
    if (fort)
        return dx <= FORT_OUT && dz <= FORT_OUT ? EMBER_FORT : EMBER_WILD;
    if (land_kind < LAND_FULL || hash3((seed ^ EMBER_SALT) + 23, x >> FORT_LOG, 0, z >> FORT_LOG) % 4 == 0)
        return EMBER_WILD;
    return dx <= KEEP_R && dz <= KEEP_R ? EMBER_HOLD : EMBER_WILD;
}

static void ember_keeps(Gen *g)
{
    int mx, mz;
    const int ax = g->x0 >> FORT_LOG, az = g->z0 >> FORT_LOG;
    const int fort = worldgen_fortress(g->w->seed, ax, az, &mx, &mz), out = fort ? FORT_OUT : KEEP_OUT;
    if (land_kind < LAND_FULL || g->x0 > mx + out || g->x0 + CHUNK <= mx - out || g->z0 > mz + out || g->z0 + CHUNK <= mz - out ||
        (!fort && worldgen_ember_place(g->w->seed, mx, mz, &mx, &mz) != EMBER_HOLD))
        return;
    for (int x = g->x0; x < g->x0 + CHUNK; x++)
        for (int z = g->z0; z < g->z0 + CHUNK; z++) {
            const KCol k = {g->w->blocks + WIDX(x, 0, z), x, z, g->seed};
            if (fort)
                fort_grown(&k, x - mx, z - mz);
            else
                hold_column(&k, x - mx, z - mz);
        }
}

/* Emberite: one or two small lumps a chunk, deep and never in the open. */
static void ember_deep_ore(Gen *g)
{
    if (land_kind < LAND_FULL)
        return;
    for (int v = 0; v < 2; v++) {
        const uint32_t q = hash3(g->seed + 120, g->cx, v, g->cz);
        if (v && q >> 20 & 1)
            continue;
        const int x = g->x0 + 1 + (int)(q % 13), z = g->z0 + 1 + (int)((q >> 4) % 13), y = 3 + (int)((q >> 9) % (v ? 40u : 11u));
        for (int i = 0; i < (v ? 1 : 1 + (int)((q >> 16) % 3)); i++) {
            const int bx = x + (i == 1), by = y + (i == 2), bz = z;
            const uint8_t *const c = g->w->blocks;
#define ROCKY(X, Y, Z) (c[WIDX(X, Y, Z)] == B_EMBER_ROCK || c[WIDX(X, Y, Z)] == B_EMBERITE_ORE)
            if (ROCKY(bx, by, bz) && ROCKY(bx - 1, by, bz) && ROCKY(bx + 1, by, bz) && ROCKY(bx, by - 1, bz) && ROCKY(bx, by + 1, bz) &&
                ROCKY(bx, by, bz - 1) && ROCKY(bx, by, bz + 1))
                gset(g, bx, by, bz, B_EMBERITE_ORE);
#undef ROCKY
        }
    }
}
