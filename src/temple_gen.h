/* ---- the temple under the sea (3.0), part of worldgen.c ----
 *
 * At most one in each square of 512 x 512, where the sea is deep, in worlds whose land is LAND_FULL.
 * 40 x 40 on a floor at TEMPLE_FLOOR, 14 high, all of it flooded, its front to the south (-z), and both
 * sides alike: a gate hall of pillars between two winged halls; behind them a house of small rooms, whose
 * doors make a maze (every room can be reached); in its middle eight blocks of gold in a dark case; and
 * over it one great hall, where the elder lives. Built on the land before the Deeps take over its lowest
 * layers, so both have the same. */
#define TEMPLE_LOG 9
#define TEMPLE_R 20
#define TEMPLE_DEEP 11                  /* the bed no higher than this, all round */

static int temple_site(uint32_t seed, int ax, int az, int *x, int *z)
{
    const int room = (1 << TEMPLE_LOG) - 2 * (TEMPLE_R + 4);
    for (int k = 0; k < 40; k++) {
        const uint32_t q = hash3(seed + 940, ax, k, az);
        const int mx = ax * (1 << TEMPLE_LOG) + TEMPLE_R + 4 + (int)(q % (unsigned)room), mz = az * (1 << TEMPLE_LOG) + TEMPLE_R + 4 + (int)((q >> 12) % (unsigned)room);
        int deep = 1;
        for (int i = 0; i < 9 && deep; i++) {       /* (the middle first: most places fail there) */
            const int j = (i + 4) % 9;
            deep = worldgen_height(seed, mx + (j % 3 - 1) * 18, mz + (j / 3 - 1) * 18) <= TEMPLE_DEEP;
        }
        if (deep) {
            *x = mx, *z = mz;
            return 1;
        }
    }
    return 0;
}

int worldgen_temple(uint32_t seed, int ax, int az, int *x, int *z)
{
    static struct { uint32_t seed; int ax, az, x, z; uint8_t known, has; } kept[8];
    if (land_kind < LAND_FULL)
        return 0;
    const int i = (ax & 3) | (az & 1) << 2;
    if (!kept[i].known || kept[i].seed != seed || kept[i].ax != ax || kept[i].az != az) {
        kept[i].seed = seed, kept[i].ax = ax, kept[i].az = az, kept[i].known = 1;
        kept[i].has = (uint8_t)temple_site(seed, ax, az, &kept[i].x, &kept[i].z);
    }
    *x = kept[i].x, *z = kept[i].z;
    return kept[i].has;
}

int worldgen_temple_at(uint32_t seed, int x, int z, int out, int *mx, int *mz)
{
    return worldgen_temple(seed, x >> TEMPLE_LOG, z >> TEMPLE_LOG, mx, mz) && x >= *mx - TEMPLE_R - out && x < *mx + TEMPLE_R + out &&
           z >= *mz - TEMPLE_R - out && z < *mz + TEMPLE_R + out;
}

int worldgen_temple_near(uint32_t seed, int x, int z, int *tx, int *tz)
{
    const int ax = x >> TEMPLE_LOG, az = z >> TEMPLE_LOG;
    int64_t best = -1;
    for (int r = 0; r <= 4; r++) {
        for (int i = -r; i <= r; i++)
            for (int k = -r; k <= r; k++) {
                int mx, mz;
                if ((i != -r && i != r && k != -r && k != r) || !worldgen_temple(seed, ax + i, az + k, &mx, &mz))
                    continue;
                const int64_t dx = mx - x, dz = mz - z, d = dx * dx + dz * dz;
                if (best < 0 || d < best)
                    best = d, *tx = mx, *tz = mz;
            }
        if (best >= 0 && best <= (int64_t)(r << TEMPLE_LOG) * (r << TEMPLE_LOG))    /* (none further out is nearer) */
            break;
    }
    return best >= 0;
}

/* the maze: from room (c, r), c rooms from the middle and r from the front, is there a door towards the front
 * (0), or towards the middle (1)? One of the two at least, for every room but the first. */
static int temple_door(uint32_t seed, int c, int r, int way)
{
    const uint32_t q = hash3(seed + 941, c, r, 0);
    const int must = !c ? 0 : !r ? 1 : (int)(q & 1);
    return way == must || (q >> 4) % 3 == 0;
}

static void temple_column(uint8_t *col, uint32_t seed, int u, int v, int x, int z)
{
    const int m = u < TEMPLE_R ? TEMPLE_R - 1 - u : u - TEMPLE_R, f = TEMPLE_FLOOR;       /* m: 0 .. 19 from the middle line */
    const uint32_t q = hash3(seed + 942, x, 0, z);
#define SEA_STONE_OR (q % 5 ? B_SEA_STONE : B_SEA_BRICKS)
#define FILL(a, b, what) do { for (int y_ = (a); y_ <= (b); y_++) col[f + y_] = (uint8_t)(what); } while (0)
    for (int y = f - 1; y > 1 && col[y] == B_WATER; y--)
        col[y] = B_SEA_STONE;
    for (int y = f + 1; y <= SEA_LEVEL; y++)
        col[y] = B_WATER;
    const int rim = m == 19 || v == 0 || v == 39;
    col[f] = (uint8_t)(rim ? B_SEA_BRICKS : SEA_STONE_OR);
    if (m == 0 && v == 25)
        col[f - 1] = B_SEA_DARK;                                    /* (while the elder lives: temple.c) */
    if (m <= 14 && v >= 12 && v <= 37) {                            /* the house of rooms */
        const int c = m <= 4 ? 0 : m <= 9 ? 1 : 2, r = (v - 13) / 5 > 4 ? 4 : v == 12 ? 0 : (v - 13) / 5;
        const int wall_m = m == 4 || m == 9 || m == 14, wall_v = v == 12 || v == 17 || v == 22 || v == 27 || v == 32 || v == 37;
        const int outer = m == 14 || v == 12 || v == 37;
        int open = 0;
        if (v == 12)
            open = m <= 1 ? 4 : m == 11 || m == 12 ? 3 : 0;         /* the gate; and from the winged halls */
        else if (v == 37)
            open = 0;
        else if (wall_v && !wall_m)                                 /* (r is the room before it) */
            open = c == 0 && v == 27 ? 4 : temple_door(seed, c, r + 1, 0) ? (c ? (m - 5 * c) % 5 == 1 || (m - 5 * c) % 5 == 2 : m <= 1) * 3 : 0;
        else if (wall_m && !wall_v && !outer)
            open = temple_door(seed, c + 1, r, 1) ? ((v - 13) % 5 == 1 || (v - 13) % 5 == 2) * 3 : 0;
        if (wall_m || wall_v) {
            FILL(1, 4, outer || (q & 7) ? B_SEA_BRICKS : B_SEA_STONE);
            if (wall_m && wall_v)
                FILL(1, 4, B_SEA_DARK);
            FILL(1, open, B_WATER);
            if (outer && !open && !(wall_m && wall_v) && (m + v) % 5 == 0 && v > 12)
                col[f + 3] = B_WATER;                               /* a slit to look through */
        }
        FILL(5, 5, outer ? B_SEA_DARK : SEA_STONE_OR);
        if (!wall_m && !wall_v && (c ? (m - 5 * c) == 2 : m == 0) && (v - 13) % 5 == 2)
            col[f + 5] = B_SEA_LAMP;
        if ((c == 1 && (r == 1 || r == 3)) && (m == 7 || m == 8) && ((v - 13) % 5 == 0 || (v - 13) % 5 == 1))
            col[f + 5] = B_WATER;                                   /* up to the hall */
        if (m <= 1 && v >= 26 && v <= 29) {                         /* the gold in its case */
            FILL(1, 4, B_SEA_DARK);
            if (m == 0 && (v == 27 || v == 28))
                FILL(2, 3, B_GOLD_BLOCK);
        }
        if (outer && (m + v) % 2 == 0)
            col[f + 6] = B_SEA_DARK;                                /* battlements */
        if (m <= 9 && v >= 17 && v <= 33) {                         /* the hall over it, and its roof in steps */
            const int out = m == 9 || v == 17 || v == 33, pillar = m == 5 && (v == 21 || v == 25 || v == 29);
            FILL(6, 9, out ? B_SEA_BRICKS : pillar ? B_SEA_DARK : B_WATER);
            if (out && !((m == 9 && (v == 17 || v == 33))) && (m == 9 ? v % 4 == 1 : m % 4 == 2))
                FILL(7, 8, B_WATER);
            if (v == 17 && m <= 1)
                FILL(6, 8, B_WATER);                                /* its own gate, over the front */
            if (pillar)
                col[f + 8] = B_SEA_LAMP;
            col[f + 10] = (uint8_t)(out ? B_SEA_DARK : B_SEA_BRICKS);
            if (m <= 6 && v >= 20 && v <= 30)
                col[f + 11] = (uint8_t)(m == 6 || v == 20 || v == 30 ? B_SEA_DARK : B_SEA_BRICKS);
            if (m <= 3 && v >= 23 && v <= 27)
                col[f + 12] = (uint8_t)(m == 3 && (v == 23 || v == 27) ? B_SEA_LAMP : B_SEA_BRICKS);
            if (m == 0 && v == 25)
                col[f + 10] = B_SEA_LAMP, col[f + 13] = B_SEA_LAMP;
        }
    } else if (m >= 10 && m <= 18 && v >= 1 && v <= 11) {            /* the winged halls */
        const int a = absi(m - 14), side = a == 4, end = v == 1, high = 8 - a;
        if (side || end) {
            FILL(1, high - 1, (side && (v == 1 || v == 11)) || (end && side) ? B_SEA_DARK : B_SEA_BRICKS);
            if (end && a <= 1)
                FILL(1, 4, B_WATER);
            if (side && (v == 4 || v == 5 || v == 8 || v == 9))
                FILL(2, 3, B_WATER);
        }
        col[f + high] = (uint8_t)(a == 0 || side ? B_SEA_DARK : B_SEA_BRICKS);
        if (a == 0 && (v == 4 || v == 8))
            col[f + high] = B_SEA_LAMP;
        if (a == 2 && (v == 4 || v == 8)) {
            FILL(1, high - 1, B_SEA_DARK);
            col[f + 3] = B_SEA_LAMP;
        }
    } else if (m <= 7 && v >= 1 && v <= 11) {                       /* the gate hall */
        const int pillar = (m == 7 || m == 3) && (v == 1 || v == 4 || v == 7 || v == 10);
        if (pillar)
            FILL(1, 4, v == 1 ? B_SEA_DARK : B_SEA_BRICKS);
        col[f + 5] = (uint8_t)(m == 7 || v == 1 ? B_SEA_DARK : B_SEA_BRICKS);
        if (m <= 5)
            col[f + 6] = (uint8_t)(m == 5 || v == 1 ? B_SEA_DARK : B_SEA_BRICKS);
        if (m <= 2)
            col[f + 7] = (uint8_t)(m == 2 || v == 1 ? B_SEA_DARK : B_SEA_BRICKS);
        if (m == 0 && (v == 1 || v == 6))
            col[f + (v == 1 ? 6 : 5)] = B_SEA_LAMP;
    } else if (rim && (m + v) % 6 == 0) {
        col[f + 1] = B_SEA_BRICKS;
        if ((m == 19 && v % 13 == 0) || (v == 0 && m == 9))
            col[f + 2] = B_SEA_LAMP;
    }
#undef FILL
#undef SEA_STONE_OR
}

static void temple_build(Gen *g)
{
    int mx, mz;
    if (!worldgen_temple(g->seed, g->x0 >> TEMPLE_LOG, g->z0 >> TEMPLE_LOG, &mx, &mz) || g->x0 >= mx + TEMPLE_R || g->x0 + CHUNK <= mx - TEMPLE_R ||
        g->z0 >= mz + TEMPLE_R || g->z0 + CHUNK <= mz - TEMPLE_R)
        return;
    for (int x = g->x0; x < g->x0 + CHUNK; x++)
        for (int z = g->z0; z < g->z0 + CHUNK; z++) {
            const int u = x - mx + TEMPLE_R, v = z - mz + TEMPLE_R;
            if (u >= 0 && v >= 0 && u < 2 * TEMPLE_R && v < 2 * TEMPLE_R)
                temple_column(g->w->blocks + WIDX(x, 0, z), g->seed, u, v, x, z);
        }
}
