/* What lies loose in the land (3.1, trove.h): the sand in the pyramids' chambers, the gravel in ruins, towers, henges and
 * wrecks, and villages so old that they lie under the ground. Part of worldgen.c. */

/* (the layers the Deeps have too start below all of these) */
static void put_loose(Gen *g, int x, int y, int z, int gravel)
{
    if (!in_chunk(g, x, z) || y < DEEP_BOTH || g->w->realm != REALM_SURFACE)
        return;
    gset(g, x, y, z, B_AIR);
    worldgen_late(x, y, z, (Block)(S_LOOSE + (gravel ? LOOSE_STEPS : 0)));
}

/* Three houses of fired clay, filled up with earth and gravel; here and there a wall looks out of the ground. */
static void build_buried(Gen *g, const Site *s)
{
    static const int8_t ROOM[3][4] = {{0, 0, 6, 5}, {8, 2, 14, 9}, {2, 8, 8, 14}};
    static const uint8_t OF[6] = {B_CLAY_TILES, B_BRICKS, B_RED_ROCK, B_CREAM_ROCK, B_MOSSY_BRICKS, B_OCHRE_ROCK};
    const int low = s->y - 6;
    for (int dx = 0; dx < 15; dx++)
        for (int dz = 0; dz < 15; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            if (!in_chunk(g, x, z))
                continue;
            const int ground = g->h[x - g->x0][z - g->z0];
            int wall = 0, room = 0, door = 0;
            for (int k = 0; k < 3; k++) {
                const int8_t *const r = ROOM[k];
                if (dx < r[0] || dx > r[2] || dz < r[1] || dz > r[3])
                    continue;
                room = k + 1, wall = dx == r[0] || dx == r[2] || dz == r[1] || dz == r[3];
                door = (dx == (r[0] + r[2]) / 2 && dz == r[3]) || (dz == (r[1] + r[3]) / 2 && dx == r[2]);
            }
            for (int y = low; y <= s->y + 1; y++) {
                const uint32_t q = hash3(g->seed + 320, x, y, z);
                if (!room) {                                  /* a way between them */
                    if (y == low && ground > y + 2 && q % 3)
                        gset(g, x, y, z, B_GRAVEL);
                    continue;
                }
                if (wall && y > low) {
                    const int out = y > ground;
                    if (y > ground + 2 || (out && q % 4) || (y == ground && q % 3 == 0) || q % 6 == 0 || (door && y < low + 3))
                        continue;
                    gset(g, x, y, z, OF[(room * 2 + (q >> 8) % 5 / 3 + (y == low + 2)) % 6]);
                    continue;
                }
                if (y > low + 4 || y >= ground)
                    continue;
                if (y > low && y < low + 3 && q % 11 == 0)
                    put_loose(g, x, y, z, 1);
                else
                    gset(g, x, y, z, y == low ? (q % 4 ? B_PLANKS : B_GRAVEL) : q % 5 < 3 ? B_GRAVEL : B_DIRT);
            }
        }
}

/* Loose sand or gravel in what has just been built. */
static void site_finds(Gen *g, const Site *s)
{
    const uint32_t q = hash3(g->seed + 321, s->x, 0, s->z);
    const int y0 = s->y, x0 = s->x, z0 = s->z;
    if (s->kind == SITE_PYRAMID) {                            /* under the chamber's floor of sand */
        for (int dx = 5; dx <= 9; dx++)
            for (int dz = 5; dz <= 9; dz++) {
                const uint32_t h = hash3(g->seed + 322, x0 + dx, 0, z0 + dz);
                if (h % 3 == 0)
                    put_loose(g, x0 + dx, y0 - 9, z0 + dz, 0);
                else if (h % 3 == 1)
                    gset(g, x0 + dx, y0 - 9, z0 + dz, B_SAND);
            }
    } else if (s->kind == SITE_RUINS) {
        for (int k = 0; k < 5; k++) {
            const int dx = 1 + (int)((q >> (3 * k)) % (uint32_t)(s->wx - 2)), dz = 1 + (int)((q >> (3 * k + 9)) % (uint32_t)(s->wz - 2));
            put_loose(g, x0 + dx, y0, z0 + dz, s->region != REGION_DRY);
        }
    } else if (s->kind == SITE_TOWER) {
        put_loose(g, x0 + 1, y0, z0 + 3, 1);
        if (q & 1)
            put_loose(g, x0 + 3, y0, z0 + 3, 1);
    } else if (s->kind == SITE_HENGE) {
        for (int k = 0; k < 4; k++)
            if (k < 2 || q >> k & 1)
                put_loose(g, x0 + 4 + (k == 0) - (k == 1), y0, z0 + 4 + (k == 2) - (k == 3), 1);
    } else if (s->kind == SITE_WRECK) {                       /* what has settled in the hold */
        for (int k = 0; k < 4; k++)
            put_loose(g, x0 + 1 + (int)(q >> 2 * k) % 3, y0 + 1, z0 + 3 + 2 * k, (q >> 20 & 1) != 0);
    }
}

int worldgen_find(uint32_t seed, int realm, int x, int z)
{
    Site s;
    if (realm != REALM_SURFACE || !site_in(seed, x >> SITE_LOG, z >> SITE_LOG, &s))
        return FIND_RUINS;
    return s.kind == SITE_PYRAMID ? FIND_PYRAMID : s.kind == SITE_WRECK ? FIND_WRECK : s.kind == SITE_BURIED ? FIND_BURIED : FIND_RUINS;
}
