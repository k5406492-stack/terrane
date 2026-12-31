/* ---- the cities of the World's End (3.0, in worlds of LAND_HOMES on); part of worldgen.c ----
 *
 * One in each cell of CITY_CELL blocks, never near the great island: a big island, a tower on it,
 * more of them hanging in the air round it with bridges between, and off some a ship lies moored
 * with the wings in its cabin. Everything is told from the middle of the first tower at ground
 * level and turned by quarters. What has no byte in the land goes in by worldgen_late.
 * Lurkers sit on dark stones in the floors (city.c); a stone is changed when its lurker is gone. */
#define CITY_CELL 320
#define FAR_CITY_R 27                      /* its island */
#define CITY_REACH 36                  /* nothing of it lies further out */
#define CITY_GATE_Z (-19)              /* the way back, before its door */

static int end_city(uint32_t es, int cx, int cz, City *o)
{
    if (land_kind < LAND_HOMES)
        return 0;
    const uint32_t h = hash3(es + 23, cx, 0, cz);
    /* (the four round the origin: further out than the small islands begin) */
    const int ax = cx == 0 ? 170 + (int)(h % 90u) : cx == -1 ? 60 + (int)(h % 90u) : 60 + (int)(h % 200u);
    const int az = cz == 0 ? 170 + (int)(h >> 9) % 90 : cz == -1 ? 60 + (int)(h >> 9) % 90 : 60 + (int)(h >> 9) % 200;
    o->x = cx * CITY_CELL + ax, o->z = cz * CITY_CELL + az, o->y = 25 + (int)(h >> 18) % 4;
    o->turn = (int)(h >> 21) & 3, o->high = 2 + ((h >> 23) & 1), o->fifth = (h >> 24) & 1;
    o->ship = cx >= -1 && cx <= 0 && cz >= -1 && cz <= 0 ? (cx + cz + (int)(es & 1)) & 1 : (h >> 25) & 1;
    return abs(o->x) < WORLD_LIMIT - 64 && abs(o->z) < WORLD_LIMIT - 64;
}

int worldgen_city(uint32_t seed, int x, int z, int reach, City *o)
{
    const uint32_t es = seed ^ END_SALT;
    for (int cx = floordiv(x - reach, CITY_CELL); cx <= floordiv(x + reach, CITY_CELL); cx++)
        for (int cz = floordiv(z - reach, CITY_CELL); cz <= floordiv(z + reach, CITY_CELL); cz++)
            if (end_city(es, cx, cz, o) && abs(o->x - x) <= reach && abs(o->z - z) <= reach)
                return 1;
    return 0;
}

int worldgen_city_nearest(uint32_t seed, City *o)
{
    City c;
    int best = 0;
    for (int k = 0; k < 4; k++)
        if (end_city(seed ^ END_SALT, (k & 1) - 1, (k >> 1) - 1, &c) && c.ship && (!best || c.x * c.x + c.z * c.z < best))
            best = c.x * c.x + c.z * c.z, *o = c;
    return best != 0;
}

void city_spot(const City *c, int dx, int dz, int *x, int *z)
{
    *x = c->x + (c->turn == 0 ? dx : c->turn == 1 ? -dz : c->turn == 2 ? -dx : dz);
    *z = c->z + (c->turn == 0 ? dz : c->turn == 1 ? dx : c->turn == 2 ? -dz : -dx);
}

static int city_side(const City *c, int side)
{
    static const uint8_t NEXT[4] = {SIDE_N, SIDE_S, SIDE_E, SIDE_W};      /* a quarter turn: +x goes to +z, +z to -x */
    for (int k = 0; k < c->turn; k++)
        side = NEXT[side];
    return side;
}

/* where a lurker may sit, over its dark stone; what: 1 only in the third floor, 2 the fifth tower, 4 the ship, 8 the small tower instead of it */
static const struct { int8_t x, y, z; uint8_t what; } LURKS[] = {
    {3, 6, 3, 0}, {3, 6, -3, 0}, {-3, 12, -3, 1}, {17, 6, 2, 0}, {17, 12, -2, 0}, {5, 6, 25, 0}, {-5, 6, 15, 0}, {5, 12, 15, 0}, {4, 12, 25, 0},
    {-19, 12, 27, 4}, {-15, 12, 27, 4}, {-19, 12, 20, 4}, {13, 12, -19, 2}, {-15, 12, 22, 8}};

int worldgen_city_lurker(const City *c, int i, int *x, int *y, int *z)
{
    if (i >= (int)(sizeof LURKS / sizeof *LURKS))
        return -1;
    const int what = LURKS[i].what;
    if ((what & 1 && c->high < 3) || (what & 2 && !c->fifth) || (what & 4 && !c->ship) || (what & 8 && c->ship))
        return 0;
    city_spot(c, LURKS[i].x, LURKS[i].z, x, z), *y = c->y + LURKS[i].y;
    return 1;
}

int worldgen_void_plant(uint32_t r, int8_t at[VOID_PLANT_MOST][4])
{
    int n = 0;
#define PUT(X, Y, Z, B) (at[n][0] = (int8_t)(X), at[n][1] = (int8_t)(Y), at[n][2] = (int8_t)(Z), at[n++][3] = (B))
    const int h = 2 + (int)(r % 3u);
    for (int y = 0; y < h; y++)
        PUT(0, y, 0, 0);
    int arms = (int)(r >> 4) & 15;
    arms = arms ? arms : 5;
    for (int s = 0; s < 4; s++) {
        if (!(arms >> s & 1))
            continue;
        const int x = SIDE_STEP[s][0], z = SIDE_STEP[s][1], up = 1 + (int)(r >> (8 + 2 * s) & 1);
        PUT(x, h - 1, z, 0);
        for (int y = 0; y < up; y++)
            PUT(x, h + y, z, 0);
        if (r >> (16 + s) & 1) {                          /* one more step out, and up again */
            PUT(2 * x, h + up - 1, 2 * z, 0), PUT(2 * x, h + up, 2 * z, 1);
            PUT(x, h + up, z, 1);
        } else {
            PUT(x, h + up, z, 1);
        }
    }
#undef PUT
    return n;
}

static int needs_late(Block b) { return b == S_GATE || shape_brewer(b) || b >= S_NEW; }

static void city_set(Gen *g, const City *c, int dx, int y, int dz, Block b)
{
    int x, z;
    city_spot(c, dx, dz, &x, &z);
    if (!in_chunk(g, x, z) || (unsigned)(c->y + y) >= WORLD_H)
        return;
    const int late_one = needs_late(b);
    gset(g, x, c->y + y, z, late_one ? B_AIR : b);
    if (late_one)
        worldgen_late(x, c->y + y, z, b);
}

/* a floor of 6 blocks a time from y0 up, `half` to each side, its ladder in the west by the south corner; hanging: nothing under it */
static void city_tower(Gen *g, const City *c, int mx, int mz, int half, int y0, int floors, int hanging)
{
    const int top = y0 + 6 * floors;
    for (int dx = -half - 1; dx <= half + 1; dx++)
        for (int dz = -half - 1; dz <= half + 1; dz++) {
            const int a = abs(dx), b = abs(dz), m = a > b ? a : b, x = mx + dx, z = mz + dz, wall = m == half, corner = a == half && b == half;
            if (m > half) {                             /* the brim, with teeth */
                if (a != b)
                    city_set(g, c, x, top - 1, z, B_VIOLET);
                if (a != b && !((dx + dz) & 1))
                    city_set(g, c, x, top, z, B_VIOLET);
                continue;
            }
            for (int k = 1; hanging && k <= half; k++)       /* (it narrows to nothing below) */
                if (m <= half - k)
                    city_set(g, c, x, y0 - 1 - k, z, k == half ? B_PALE_STONE : B_VIOLET);
            const int ladder = dx == 1 - half && dz == half - 1;
            for (int f = 0; f < floors; f++) {
                const int y = y0 + 6 * f;
                city_set(g, c, x, y - 1, z, wall ? B_PALE_STONE : ladder && f ? B_AIR : B_VIOLET);
                for (int k = 0; k < 5; k++)
                    city_set(g, c, x, y + k, z, !wall ? B_AIR : !corner && (a == 0 || b == 0) && k >= 1 && k <= 3 ? B_GLASS : B_VIOLET);
            }
            city_set(g, c, x, top - 1, z, ladder ? B_AIR : B_VIOLET);
        }
    for (int y = y0; y < top; y++)
        city_set(g, c, mx + 1 - half, y, mz + half - 1, (Block)(S_LADDER + city_side(c, SIDE_W)));
    for (int k = 0; k < 4; k++) {                       /* light: on its roof's corners, and one to a floor */
        city_set(g, c, mx + (k & 1 ? half : -half), top, mz + (k & 2 ? half : -half), (Block)(S_ROD + DIR_UP));
        if (k < floors)
            city_set(g, c, mx + 2 - half, y0 + 6 * k + 4, mz + 1 - half, (Block)(S_ROD + DIR_DOWN));
    }
}

/* a doorway three wide and three high in the wall at (x, z), along x or z */
static void city_door(Gen *g, const City *c, int x, int y, int z, int along_x)
{
    for (int k = -1; k <= 1; k++)
        for (int h = 0; h < 3; h++)
            city_set(g, c, along_x ? x + k : x, y + h, along_x ? z : z + k, B_AIR);
}

/* a bridge from (x, z) on, n long towards (sx, sz), its floor's top at y */
static void city_bridge(Gen *g, const City *c, int x, int y, int z, int sx, int sz, int n)
{
    for (int i = 0; i < n; i++)
        for (int k = -2; k <= 2; k++) {
            const int px = x + sx * i + (sz ? k : 0), pz = z + sz * i + (sx ? k : 0), rail = k == -2 || k == 2;
            city_set(g, c, px, y - 1, pz, rail ? B_VIOLET : B_PALE_STONE);
            if (rail)
                city_set(g, c, px, y, pz, B_VIOLET);
            else if (i < 2 || i >= n - 2)
                city_set(g, c, px, y - 2, pz, B_VIOLET);
            if (rail && i % 4 == 2)
                city_set(g, c, px, y + 1, pz, (Block)(S_ROD + DIR_UP));
        }
}

/* the ship, its deck's top at y, its middle line at x, from z on: 26 long, bow first */
static void city_ship(Gen *g, const City *c, int x, int y, int z)
{
    static const uint8_t WIDE[26] = {0, 1, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2};
    for (int i = 0; i < 26; i++)
        for (int dx = -3; dx <= 3; dx++) {
            const int a = abs(dx), w = WIDE[i], cabin = i >= 17, pz = z + i;
            if (a > w)
                continue;
            for (int k = 1; k <= 4; k++)
                if (a <= w - (k > 1) - (k > 3) && (k < 4 || (i > 3 && i < 23)))
                    city_set(g, c, x + dx, y - k, pz, k == 1 && a < w ? B_PALE_STONE : B_VIOLET);
            if (!cabin) {
                if (a == w)
                    city_set(g, c, x + dx, y, pz, B_VIOLET);
                continue;
            }
            const int wall = a == w || i == 17 || i == 25;
            for (int k = 0; k < 4; k++)
                city_set(g, c, x + dx, y + k, pz, !wall || (i == 17 && a <= 1 && k < 3) ? B_AIR : (i == 21 || i == 22) && k == 2 ? B_GLASS : B_VIOLET);
            city_set(g, c, x + dx, y + 4, pz, B_VIOLET);
            if (a == w && !(i & 1))
                city_set(g, c, x + dx, y + 5, pz, B_VIOLET);
        }
    for (int k = 0; k < 14; k++) {                      /* the mast, its yard and its lights */
        city_set(g, c, x, y + k, z + 11, B_VIOLET);
        if (k < 7)
            city_set(g, c, x + k - 3, y + 9, z + 11, B_PALE_STONE);
    }
    city_set(g, c, x, y + 14, z + 11, (Block)(S_ROD + DIR_UP));
    city_set(g, c, x - 3, y + 8, z + 11, (Block)(S_ROD + DIR_DOWN)), city_set(g, c, x + 3, y + 8, z + 11, (Block)(S_ROD + DIR_DOWN));
    for (int dx = -1; dx <= 1; dx++)                    /* the dark head at its bow */
        for (int k = 0; k < 3; k++)
            city_set(g, c, x + dx, y + k, z - 1, B_OBSIDIAN), city_set(g, c, x + dx, y + k, z, B_OBSIDIAN);
    for (int k = 2; k < 5; k++)
        city_set(g, c, x, y, z - k, B_OBSIDIAN);
    city_set(g, c, x - 1, y + 3, z, (Block)(S_ROD + DIR_UP)), city_set(g, c, x + 1, y + 3, z, (Block)(S_ROD + DIR_UP));
    /* in the cabin: two chests, the wings between them on the wall, a stand on its stone, a light */
    city_set(g, c, x - 1, y, z + 24, B_CHEST), city_set(g, c, x + 1, y, z + 24, B_CHEST);
    city_set(g, c, x, y + 1, z + 24, (Block)(S_HANG + city_side(c, SIDE_S)));
    city_set(g, c, x + 2, y, z + 22, B_OBSIDIAN), city_set(g, c, x + 2, y + 1, z + 22, S_BREWER);
    city_set(g, c, x, y + 3, z + 20, (Block)(S_ROD + DIR_DOWN));
}

static void city_build(Gen *g, const City *c)
{
    for (int x = g->x0; x < g->x0 + CHUNK; x++)
        for (int z = g->z0; z < g->z0 + CHUNK; z++) {
            int lo, hi;
            const int d16 = end_sqrt(((x - c->x) * (x - c->x) + (z - c->z) * (z - c->z)) * 256), r16 = FAR_CITY_R * 16 - 16 + noise2(g->seed + 1, x, z, 3) * 24 / 16384;
            if (d16 < (FAR_CITY_R + 1) * 16 && end_rock(d16, r16, c->y, 17, noise2(g->seed + 2, x, z, 2) / 64, &lo, &hi))
                memset(g->w->blocks + WIDX(x, lo, z), B_PALE_STONE, (size_t)(hi - lo));
        }
    city_tower(g, c, 0, 0, 4, 0, c->high, 0);
    city_door(g, c, 0, 0, -4, 1);
    city_tower(g, c, 15, 0, 3, 6, 2, 1);
    city_bridge(g, c, 5, 6, 0, 1, 0, 7), city_door(g, c, 4, 6, 0, 0), city_door(g, c, 12, 6, 0, 0);
    city_tower(g, c, 0, 20, 6, 6, 2, 1);
    city_bridge(g, c, 0, 6, 5, 0, 1, 9), city_door(g, c, 0, 6, 4, 1), city_door(g, c, 0, 6, 14, 1);
    city_door(g, c, -6, 12, 20, 0);
    if (c->ship) {
        city_bridge(g, c, -7, 12, 20, -1, 0, 7);
        city_ship(g, c, -17, 12, 8);
        for (int k = -1; k <= 1; k++)                   /* aboard */
            city_set(g, c, -14, 12, 20 + k, B_AIR);
    } else {
        city_tower(g, c, -17, 20, 3, 12, 1, 1);
        city_bridge(g, c, -7, 12, 20, -1, 0, 7), city_door(g, c, -14, 12, 20, 0);
        city_set(g, c, -19, 12, 20, B_CHEST);
    }
    if (c->fifth) {
        city_tower(g, c, 15, -17, 3, 12, 1, 1);
        city_bridge(g, c, 15, 12, -4, 0, -1, 10), city_door(g, c, 15, 12, -3, 1), city_door(g, c, 15, 12, -14, 1);
        city_set(g, c, 17, 12, -19, B_CHEST);
    }
    /* the treasury: up in the thick one; flags on its walls */
    city_set(g, c, 0, 12, 25, B_CHEST), city_set(g, c, 2, 12, 25, B_CHEST), city_set(g, c, -4, 12, 15, B_LANTERN), city_set(g, c, 1, 12, 25, B_LANTERN);
    city_set(g, c, -3, 0, -3, B_LANTERN);
    for (int k = 0; k < 4; k++) {
        const int x = k & 1 ? 3 : -3, y = 14;
        const int z = k & 2 ? 13 : 27, look = city_side(c, k & 2 ? SIDE_N : SIDE_S);
        city_set(g, c, x, y, z, (Block)(S_BANNER + 8 + look)), city_set(g, c, x, y + 1, z, (Block)(S_BANNER + 12 + look));
    }
    /* the dark stones the lurkers sit on */
    for (int i = 0; i < (int)(sizeof LURKS / sizeof *LURKS); i++) {
        int x, y, z;
        if (worldgen_city_lurker(c, i, &x, &y, &z) == 1)
            gset(g, x, y - 1, z, B_OBSIDIAN);
    }
    /* the way back */
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++) {
            const int far = abs(dx) + abs(dz);
            city_set(g, c, dx, -1, CITY_GATE_Z + dz, B_BEDROCK);
            for (int y = 0; y < 3; y++)
                city_set(g, c, dx, y, CITY_GATE_Z + dz, far == 2 ? B_BEDROCK : B_AIR);
            city_set(g, c, dx, 3, CITY_GATE_Z + dz, far < 2 ? B_BEDROCK : B_AIR);
        }
    city_set(g, c, 0, 0, CITY_GATE_Z, S_GATE);
}

static void void_plant_at(Gen *g, int x, int y, int z, uint32_t r)
{
    int8_t at[VOID_PLANT_MOST][4];
    const int n = worldgen_void_plant(r, at);
    for (int i = 0; i < n; i++)
        if (in_chunk(g, x + at[i][0], z + at[i][2]) && gget(g, x + at[i][0], y + at[i][1], z + at[i][2]) == B_AIR)
            worldgen_late(x + at[i][0], y + at[i][1], z + at[i][2], at[i][3] ? S_BLOOM : S_STALK);
}

static void city_plants(Gen *g, const City *c)
{
    static const int8_t AT[][2] = {{-12, -10}, {-18, -3}, {-10, 7}, {8, -16}, {-6, -13}, {21, 9}, {9, 8}};
    for (int k = 0; k < (int)(sizeof AT / sizeof *AT); k++) {
        int x, z;
        city_spot(c, AT[k][0], AT[k][1], &x, &z);
        void_plant_at(g, x, c->y, z, hash3(g->seed + 29, x, k, z));
    }
}
