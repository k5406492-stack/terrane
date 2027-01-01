/* What is in the ground beside caves (worldgen.c includes this after deeps_gen.h): the slate's
 * ores, pockets of other rock, ravines, what grows and hangs in the caves, crystal hollows, and
 * what people left: mines, rooms with a cage in them, a buried city.
 *
 * Heights are the surface's ("wy", deeps_gen.h), and `base` is the wy of the array's bottom: the
 * same code runs for the surface (base 0) and the Deeps (-DEEP_UP), and gives the layers they
 * share (wy 0 .. DEEP_BOTH - 1) the same blocks. For that nothing here may ask what lies on the
 * other side of wy 0 or wy DEEP_BOTH: what grows does so inside one of the bands of `band_of`. */


static inline int under_kind(int a, int b)
{
    return b > 7600 ? UNDER_DARK : a > 5600 ? UNDER_LUSH : a < -6000 ? UNDER_DRIP : UNDER_PLAIN;
}

/* What kind of cave lies under (x, z) */
int worldgen_under(uint32_t seed, int x, int z)
{
    return under_kind(noise2(seed + 47, x, z, 6), noise2(seed + 48, x, z, 6));
}

static inline uint8_t *ucell(const Gen *g, int base, int x, int wy, int z)
{
    return (unsigned)(x - g->x0) < CHUNK && (unsigned)(z - g->z0) < CHUNK && (unsigned)(wy - base) < WORLD_H
         ? g->w->blocks + WIDX(x, wy - base, z) : 0;
}

/* the ground of caves: what may be changed or grown on (not what people built) */
static inline int is_rock(uint8_t b)
{
    switch (b) {
    case B_STONE: case B_SLATE: case B_TUFF: case B_GRAVEL: case B_DIRT: case B_CLAY: case B_BASALT: case B_CHALK:
    case B_MARBLE: case B_SANDSTONE: case B_DRIPSTONE: case B_MOSS: case B_MURK: case B_RED_ROCK: case B_OCHRE_ROCK: case B_CREAM_ROCK:
        return 1;
    default:
        return b >= B_SLATE_COAL && b <= B_SLATE_AMBER;
    }
}

/* ---- ores in the slate, and pockets ---- */

static const struct { uint8_t block, per_chunk; int8_t lo, hi; uint8_t maxlen; } SLATE_ORES[] = {
    {B_SLATE_COAL, 2, -4, 14, 8}, {B_SLATE_IRON, 6, -46, 14, 8}, {B_SLATE_COPPER, 3, -24, 14, 8}, {B_SLATE_GOLD, 3, -46, -2, 7},
    {B_SLATE_SPARK, 6, -47, -8, 7}, {B_SLATE_AMBER, 2, -40, 10, 3}, {B_CRYSTAL_ORE, 3, -46, -8, 6}, {B_CRYSTAL_ORE, 2, -46, -30, 7},
};

/* into the cells from wy lo up to below hi */
static void slate_ores(Gen *g, int base, int lo, int hi)
{
    const int cx = g->x0 >> CHUNK_LOG, cz = g->z0 >> CHUNK_LOG;
    for (int ncx = cx - 1; ncx <= cx + 1; ncx++)
        for (int ncz = cz - 1; ncz <= cz + 1; ncz++)
            for (unsigned o = 0; o < sizeof SLATE_ORES / sizeof *SLATE_ORES; o++)
                for (int v = 0; v < SLATE_ORES[o].per_chunk; v++) {
                    const uint32_t q = hash3(g->seed + 700 + 3 * o, ncx, v, ncz);
                    const int reach = SLATE_ORES[o].maxlen - 1;
                    int x = ncx * CHUNK + (int)(q % 16), z = ncz * CHUNK + (int)((q >> 4) % 16);
                    int y = SLATE_ORES[o].lo + (int)((q >> 8) % (unsigned)(SLATE_ORES[o].hi - SLATE_ORES[o].lo + 1));
                    if (x < g->x0 - reach || x >= g->x0 + CHUNK + reach || z < g->z0 - reach || z >= g->z0 + CHUNK + reach ||
                        y < lo - reach || y >= hi + reach)
                        continue;
                    const int len = 2 + (int)((q >> 16) % (unsigned)(SLATE_ORES[o].maxlen - 1));
                    for (int st = 0; st < len; st++) {
                        uint8_t *const c = y >= lo && y < hi ? ucell(g, base, x, y, z) : 0;
                        if (c && *c == B_SLATE)
                            *c = SLATE_ORES[o].block;
                        switch (hash3(g->seed + 701 + 3 * o, x, y + st, z) % 6) {
                        case 0: x++; break;
                        case 1: x--; break;
                        case 2: y++; break;
                        case 3: y--; break;
                        case 4: z++; break;
                        default: z--; break;
                        }
                    }
                }
}

/* round pockets of tuff, gravel and earth in the rock */
static const struct { uint8_t block, per_chunk; int8_t lo, hi; } POCKETS[] = {
    {B_TUFF, 2, -46, 4}, {B_GRAVEL, 1, -44, 44}, {B_DIRT, 1, 16, 44},
};

static void rock_pockets(Gen *g, int base, int lo, int hi)
{
    const int cx = g->x0 >> CHUNK_LOG, cz = g->z0 >> CHUNK_LOG;
    for (int ncx = cx - 1; ncx <= cx + 1; ncx++)
        for (int ncz = cz - 1; ncz <= cz + 1; ncz++)
            for (unsigned o = 0; o < sizeof POCKETS / sizeof *POCKETS; o++)
                for (int v = 0; v < POCKETS[o].per_chunk; v++) {
                    const uint32_t q = hash3(g->seed + 730 + o, ncx, v, ncz);
                    const int x = ncx * CHUNK + (int)(q % 16), z = ncz * CHUNK + (int)((q >> 4) % 16), r = 2 + (int)(q >> 8 & 1) + (int)(q >> 9 & 1);
                    const int y = POCKETS[o].lo + (int)((q >> 10) % (unsigned)(POCKETS[o].hi - POCKETS[o].lo + 1));
                    if (x + r < g->x0 || x - r >= g->x0 + CHUNK || z + r < g->z0 || z - r >= g->z0 + CHUNK || y + r < lo || y - r >= hi)
                        continue;
                    for (int dx = -r; dx <= r; dx++)
                        for (int dz = -r; dz <= r; dz++)
                            for (int dy = -r; dy <= r; dy++) {
                                uint8_t *const c = y + dy >= lo && y + dy < hi && dx * dx + dz * dz + dy * dy * 2 <= r * r + (int)(q >> 20 & 1)
                                                   ? ucell(g, base, x + dx, y + dy, z + dz) : 0;
                                if (c && (*c == B_STONE || *c == B_SLATE))
                                    *c = POCKETS[o].block;
                            }
                }
}

/* ---- ravines: long deep cuts, most of them open to the sky ---- */

static void ravines(Gen *g, int base)
{
    static int a[CHUNK][CHUNK], b[CHUNK][CHUNK], n[CHUNK][CHUNK];
    noise2_chunk(g->seed + 50, g->x0, g->z0, 7, b);
    int most = -(1 << 20);
    for (int i = 0; i < CHUNK * CHUNK; i++)
        most = b[i / CHUNK][i % CHUNK] > most ? b[i / CHUNK][i % CHUNK] : most;
    if (most < 4800 || village_at(g->seed, g->x0, g->z0))
        return;
    noise2_chunk(g->seed + 49, g->x0, g->z0, 6, a);
    noise2_chunk(g->seed + 46, g->x0, g->z0, 5, n);
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            const int h = g->h[lx][lz], x = g->x0 + lx, z = g->z0 + lz, v = abs(a[lx][lz]);
            if (b[lx][lz] < 4800 || v > 820 || h <= SEA_LEVEL + 5)
                continue;
            const int deep = (b[lx][lz] - 4800) / 26, down = h - deep > -24 ? h - deep : -24;
            const Lake lake = lake_of(n[lx][lz]);
            if (near_site(g->seed, x, z, 3))
                continue;
            uint8_t *const col = g->w->blocks + WIDX(x, 0, z);
            for (int wy = down; wy <= h; wy++) {
                const int up = wy - down, wide = 300 + (up < 10 ? up * 30 : 300) + (int)(hash3(g->seed + 51, 0, wy >> 1, 0) % 240);
                if (v > wide || (base && wy >= 0) || wy < base || wy - base >= WORLD_H || wy == -DEEP_UP ||
                    (lake.what && wy <= lake.top && wy >= lake.floor - 2))
                    continue;
                col[wy - base] = B_AIR;
            }
        }
}

/* ---- what grows and hangs in the caves ---- */

typedef struct { int lo, hi; } Band;     /* wy, hi not in it */
static int bands_of(int base, int h, Band *out)
{
    int n = 0;
    if (base)
        out[n++] = (Band){-DEEP_UP, 0};
    if (land_kind >= LAND_DEEP && h > DEEP_BOTH + 3)
        out[n++] = (Band){0, DEEP_BOTH};
    if (!base && h - 3 > DEEP_BOTH)
        out[n++] = (Band){DEEP_BOTH, h - 3};
    return n;
}

/* One stretch of open cells in a column, from wy a to e, rock under and over it where floor and roof say so. */
static void grow_run(Gen *g, int base, int x, int z, int a, int e, int floor, int roof, int kind, int full)
{
    uint8_t *const c = g->w->blocks + WIDX(x, 0, z) - base;
    const uint32_t q = hash3(g->seed + 740, x, a, z), r = hash3(g->seed + 741, x, e, z);
    const int n = e - a + 1;
    if (kind == UNDER_LUSH) {
        if (floor && (full || q % 3)) {
            const uint32_t p = (q >> 8) % 100;
            c[a - 1] = hash3(g->seed + 742, x >> 2, a >> 2, z >> 2) % 9 == 0 ? B_CLAY : B_MOSS;
            const Block b = p < 14 ? S_CARPET : p < 34 ? S_PLANT + PLANT_TUFT : p < 40 ? S_WILD + WILD_FERN : p < 43 ? S_BROADLEAF
                          : p < 45 ? S_WILD + WILD_WHITE : p < 46 ? S_PLANT + PLANT_YELLOW : B_AIR;
            if (b && n > 1 && c[a - 1] == B_MOSS)
                c[a] = raw_of(b);
        }
        if (roof && (full || r % 3)) {
            c[e + 1] = B_MOSS;
            const uint32_t p = (r >> 8) % 100;
            int len = 1 + (int)(r >> 16) % 7;
            len = len < n - 2 ? len : n - 2;
            if (p < 17)
                for (int k = 0; k < len; k++)
                    c[e - k] = raw_of(S_VINE + ((r >> (20 + k % 8) & 3) == 0));
            else if (p < 24 && n > 2)
                c[e] = raw_of(S_ROOTS);
        }
    } else if (kind == UNDER_DRIP) {
        const uint32_t thick = hash3(g->seed + 743, x >> 2, 0, z >> 2) % 4;       /* some spots are full of it */
        const uint32_t many = full ? thick == 0 ? 46 : thick == 1 ? 20 : 7 : 5;
        if (floor && q % 5 < 3u + (uint32_t)full)
            c[a - 1] = B_DRIPSTONE;
        if (roof && r % 5 < 3u + (uint32_t)full)
            c[e + 1] = B_DRIPSTONE;
        if (floor && roof && thick == 0 && n < 9 && (hash3(g->seed + 744, x >> 1, 0, z >> 1) & 7) == 0) {
            for (int y = a; y <= e; y++)
                c[y] = B_DRIPSTONE;                 /* grown together: a pillar */
            return;
        }
        const int most = (n - 1) / 2 < 5 ? (n - 1) / 2 : 5;
        if (roof && c[e + 1] == B_DRIPSTONE && (r >> 8) % 100 < many && most > 0) {
            const int len = 1 + (int)(r >> 16) % most;
            for (int k = 0; k < len; k++)
                c[e - k] = raw_of(S_DRIP + (k == len - 1 ? DRIP_DOWN_TIP : DRIP_DOWN_BODY));
        }
        if (floor && c[a - 1] == B_DRIPSTONE && (q >> 8) % 100 < many * 3 / 4 && most > 0) {
            const int len = 1 + (int)(q >> 16) % most;
            for (int k = 0; k < len; k++)
                c[a + k] = raw_of(S_DRIP + (k == len - 1 ? DRIP_TIP : DRIP_BODY));
        }
    } else if (kind == UNDER_DARK && e < DARK_TOP) {
        const uint32_t patch = hash3(g->seed + 745, x >> 2, a >> 3, z >> 2) % 8;
        if (floor && (patch || q % 3 == 0)) {
            c[a - 1] = B_MURK;
            if (q % 700 == 11)
                c[a] = B_MURK_HORN;
        }
        if (roof && r % 5 == 0)
            c[e + 1] = B_MURK;
    } else {
        if (roof && r % 100 < 2 && n > 3)
            c[e] = raw_of(S_DRIP + DRIP_DOWN_TIP), c[e + 1] = c[e + 1] == B_STONE || c[e + 1] == B_SLATE ? B_DRIPSTONE : c[e + 1];
        if (floor && q % 100 < 1 && n > 3)
            c[a] = raw_of(S_DRIP + DRIP_TIP), c[a - 1] = B_DRIPSTONE;
    }
}

static void grow_caves(Gen *g, int base)
{
    static int na[CHUNK][CHUNK], nb[CHUNK][CHUNK];
    noise2_chunk(g->seed + 47, g->x0, g->z0, 6, na), noise2_chunk(g->seed + 48, g->x0, g->z0, 6, nb);
    int lush = 0;
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            const int x = g->x0 + lx, z = g->z0 + lz, a = na[lx][lz], b = nb[lx][lz], kind = under_kind(a, b);
            const int full = kind == UNDER_LUSH ? a > 6400 : kind == UNDER_DRIP ? a < -6800 : b > 8200;
            Band band[3];
            const int n = bands_of(base, g->h[lx][lz], band);
            uint8_t *const c = g->w->blocks + WIDX(x, 0, z) - base;
            lush += kind == UNDER_LUSH;
            for (int i = 0; i < n; i++)
                for (int y = band[i].lo; y < band[i].hi; y++) {
                    if (!(y & 3)) {
                        const uint32_t four = FOUR(c + y);
                        if (!((four - 0x01010101u) & ~four & 0x80808080u)) {      /* (no air in these four) */
                            y += 3;
                            continue;
                        }
                    }
                    if (c[y] != B_AIR)
                        continue;
                    int e = y;
                    while (e + 1 < band[i].hi && c[e + 1] == B_AIR)
                        e++;
                    const int floor = y > band[i].lo && is_rock(c[y - 1]), roof = e + 1 < band[i].hi && is_rock(c[e + 1]);
                    if (roof || (floor && band[i].lo < DEEP_BOTH))         /* (open to the sky: the land's own) */
                        grow_run(g, base, x, z, y, e, floor, roof, kind == UNDER_DARK && b < 8200 && (hash3(g->seed + 746, x, y, z) & 1) ? UNDER_PLAIN : kind, full);
                    y = e + 1;
                }
        }
    /* on the walls: lichen here and there, moss where it is green (each looks at the columns beside
     * it, so not at the chunk's own edges) */
    for (int k = 0; k < (lush ? 700 : 90); k++) {
        const uint32_t q = hash3(g->seed + 747, g->x0, k, g->z0);
        const int lx = 1 + (int)(q % 14), lz = 1 + (int)((q >> 4) % 14), h = g->h[lx][lz], at = (int)(q >> 8) % (base ? 63 : h > 20 ? h - 4 : 1);
        const int wy = at + 1 + base, x = g->x0 + lx, z = g->z0 + lz, side = (int)(q >> 16 & 3);
        if (wy >= 0 && wy < DEEP_BOTH)
            continue;                                               /* (the shared layers have none) */
        uint8_t *const c = ucell(g, base, x, wy, z), *const by = ucell(g, base, x + SIDE_STEP[side][0], wy, z + SIDE_STEP[side][1]);
        if (!c || !by || *c != B_AIR || !is_rock(*by) || wy == 0 || wy == DEEP_BOTH)
            continue;
        const int kind = under_kind(na[lx][lz], nb[lx][lz]);
        if (kind == UNDER_LUSH && k % 8)
            *by = B_MOSS;
        else if (kind != UNDER_DARK && k % 3 == 0)
            *c = raw_of((Block)(S_LICHEN + 1 + side));
    }
}

/* ---- crystal hollows: a shell of basalt, one of chalk, violet crystal within ---- */

#define GEODE_LOG 6
#define GEODE_R 7
/* (whether it put a cluster anywhere) */
static int geodes(Gen *g, int base)
{
    int clusters = 0;
    for (int i = (g->x0 - GEODE_R) >> GEODE_LOG; i <= (g->x0 + CHUNK - 1 + GEODE_R) >> GEODE_LOG; i++)
        for (int k = (g->z0 - GEODE_R) >> GEODE_LOG; k <= (g->z0 + CHUNK - 1 + GEODE_R) >> GEODE_LOG; k++) {
            const uint32_t q = hash3(g->seed + 750, i, 0, k);
            if (q % 5 > 1)
                continue;
            const int X = i * (1 << GEODE_LOG) + 8 + (int)(q >> 4) % 48, Z = k * (1 << GEODE_LOG) + 8 + (int)(q >> 12) % 48, Y = (q >> 28 & 1 ? 18 : -36) + (int)(q >> 20) % 18;
            const int ox = (int)(q >> 26 & 1) * 2 - 1, oz = (int)(q >> 27 & 1) * 2 - 1;        /* the way its shell is broken */
            if (Y > 0 && land_kind < LAND_DEEP)
                continue;
            if (X + GEODE_R < g->x0 || X - GEODE_R >= g->x0 + CHUNK || Z + GEODE_R < g->z0 || Z - GEODE_R >= g->z0 + CHUNK)
                continue;
            for (int dx = -GEODE_R; dx <= GEODE_R; dx++)
                for (int dz = -GEODE_R; dz <= GEODE_R; dz++) {
                    if (!in_chunk(g, X + dx, Z + dz) || (Y >= DEEP_BOTH && g->h[X + dx - g->x0][Z + dz - g->z0] < Y + GEODE_R + 3))
                        continue;
                    for (int dy = -GEODE_R; dy <= GEODE_R; dy++) {
                        uint8_t *const c = ucell(g, base, X + dx, Y + dy, Z + dz);
                        const int d = 4 * (dx * dx + dz * dz + dy * dy) + (int)(hash3(g->seed + 751, X + dx, Y + dy, Z + dz) % 21);
                        if (!c || d > 190 || Y + dy <= 1 - DEEP_UP)
                            continue;
                        const int along = dx * ox + dz * oz, off = abs(dx * oz - dz * ox) + abs(dy);
                        if (along > 0 && off < 3 && d > 60) {
                            *c = B_AIR;
                            continue;
                        }
                        *c = d > 140 ? B_BASALT : d > 98 ? B_CHALK : d > 60 ? B_GEODE : B_AIR;
                        if (d <= 60 && d > 34 && hash3(g->seed + 752, X + dx, Y + dy, Z + dz) % 3 == 0) {
                            /* out of the side it lies nearest to */
                            const int ax = abs(dx), ay = abs(dy), az = abs(dz);
                            clusters = 1;
                            *c = raw_of(S_CLUSTER + (ay >= ax && ay >= az ? dy > 0 ? 5 : 0 : ax >= az ? 1 + (dx > 0) : 3 + (dz > 0)));
                        }
                    }
                }
        }
    return clusters;
}
/* (a cluster whose side was a gap or another cluster is let fall when the chunk is done) */
static void loose_clusters(Gen *g)
{
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            uint8_t *const col = g->w->blocks + WIDX(g->x0 + lx, 0, g->z0 + lz);
            for (int y = 1; y < WORLD_H - 1; y++) {
                if (!(y & 3) && !(FOUR(col + y) & 0x80808080u)) {      /* (no shape in these four) */
                    y += 3;
                    continue;
                }
                if (col[y] < RAW_SHAPES)
                    continue;
                const Block b = raw_block(col[y]);
                if (!shape_cluster(b))
                    continue;
                const int at = b - S_CLUSTER;
                const Block by = !at ? col[y - 1] : at == 5 ? col[y + 1] : gget(g, g->x0 + lx + SIDE_STEP[at - 1][0], y, g->z0 + lz + SIDE_STEP[at - 1][1]);
                if (by != B_GEODE && by != B_CHALK && in_chunk(g, g->x0 + lx + (at && at < 5 ? SIDE_STEP[at - 1][0] : 0), g->z0 + lz + (at && at < 5 ? SIDE_STEP[at - 1][1] : 0)))
                    col[y] = B_AIR;
            }
        }
}

/* ---- what people left ---- */

/* A cell that something built is put in; lakes and their rims stay as they are. */
typedef struct { Gen *g; int base; int lake[CHUNK][CHUNK]; } Build;
static uint8_t *bcell(const Build *b, int x, int wy, int z)
{
    uint8_t *const c = ucell(b->g, b->base, x, wy, z);
    if (!c || wy <= 2 - DEEP_UP || wy >= b->g->h[x - b->g->x0][z - b->g->z0] - 3)
        return 0;
    if (wy < 0) {
        const Lake l = lake_of(b->lake[x - b->g->x0][z - b->g->z0]);
        if (l.what && wy <= l.top && wy >= l.floor - 2)
            return 0;
    }
    return c;
}
static void bset(const Build *b, int x, int wy, int z, Block v)
{
    uint8_t *const c = bcell(b, x, wy, z);
    if (c)
        *c = raw_of(v);
}

/* A mine: passages three wide and three high from one middle, on one level or two, propped up every
 * four blocks. All of it lies above wy DEEP_BOTH or below wy 0. */
#define MINE_LOG 7
#define MINE_HALLS 36
typedef struct { int16_t x, z; int8_t wy, dir; uint8_t len, webs; } Hall;
typedef struct { uint32_t seed; int i, k, known, n, x, z, wy; Hall h[MINE_HALLS]; } Mine;

static void mine_dig(Mine *m, uint32_t *q, int x, int z, int wy, int dir, int far)
{
    if (m->n >= MINE_HALLS || far <= 0)
        return;
#define NEXT (*q = *q * 1664525u + 1013904223u, *q >> 13)
    const int len = 8 + 4 * (int)(NEXT % 4), dx = SIDE_STEP[dir][0], dz = SIDE_STEP[dir][1];
    const int ex = x + dx * len, ez = z + dz * len;
    if (abs(ex - m->x) > 52 || abs(ez - m->z) > 52)
        return;
    m->h[m->n++] = (Hall){(int16_t)(x - m->x), (int16_t)(z - m->z), (int8_t)wy, (int8_t)dir, (uint8_t)len, (uint8_t)(NEXT % 7 == 0)};
    const uint32_t how = NEXT % 8;
    if (how < 6)
        mine_dig(m, q, ex, ez, wy, dir, far - 1);
    if (how & 1)
        mine_dig(m, q, ex, ez, wy, dir < SIDE_N ? SIDE_N : SIDE_W, far - 1);
    if (how & 2 || how == 7)
        mine_dig(m, q, ex, ez, wy, dir < SIDE_N ? SIDE_S : SIDE_E, far - 1);
#undef NEXT
}

static const Mine *mine_at(uint32_t seed, int i, int k)
{
    static Mine last[4];
    Mine *const m = &last[(i & 1) | (k & 1) << 1];
    if (m->known && m->i == i && m->k == k && m->seed == seed)
        return m->n ? m : 0;
    m->seed = seed, m->i = i, m->k = k, m->known = 1, m->n = 0;
    uint32_t q = hash3(seed + 760, i, 0, k);
    if (q % 5 == 0)
        return 0;
    m->x = i * (1 << MINE_LOG) + 56 + (int)(q >> 4) % 16, m->z = k * (1 << MINE_LOG) + 56 + (int)(q >> 8) % 16;
    m->wy = q >> 12 & 1 ? 17 + (int)(q >> 16) % 6 : -38 + (int)(q >> 16) % 24;
    for (int dir = 0; dir < 4; dir++)
        mine_dig(m, &q, m->x + 3 * SIDE_STEP[dir][0], m->z + 3 * SIDE_STEP[dir][1], m->wy, dir, 5);
    return m;
}

static void build_hall(const Build *b, const Mine *m, const Hall *h)
{
    Gen *const g = b->g;
    const int dx = SIDE_STEP[h->dir][0], dz = SIDE_STEP[h->dir][1], sx = abs(dz), sz = abs(dx), wy = h->wy;
    const int x0 = m->x + h->x, z0 = m->z + h->z, x1 = x0 + dx * h->len, z1 = z0 + dz * h->len;
    if ((x0 < x1 ? x1 : x0) + 1 < g->x0 || (x0 < x1 ? x0 : x1) - 1 >= g->x0 + CHUNK || (z0 < z1 ? z1 : z0) + 1 < g->z0 || (z0 < z1 ? z0 : z1) - 1 >= g->z0 + CHUNK)
        return;
    for (int k = 0; k <= h->len; k++)
        for (int s = -1; s <= 1; s++) {
            const int x = x0 + dx * k + sx * s, z = z0 + dz * k + sz * s;
            if (!in_chunk(g, x, z))
                continue;
            const uint32_t q = hash3(g->seed + 761, x, wy, z);
            const int prop = k % 4 == 2;
            const uint8_t *const under = bcell(b, x, wy - 1, z);
            for (int y = wy; y < wy + 3; y++)
                bset(b, x, y, z, B_AIR);
            if (under && (*under == B_AIR || *under == B_WATER || *under == B_LAVA || *under >= RAW_SHAPES))
                bset(b, x, wy - 1, z, B_PLANKS);             /* over a cave: boards */
            if (prop) {
                if (s)
                    bset(b, x, wy, z, S_FENCE), bset(b, x, wy + 1, z, S_FENCE);
                if (s || q % 5)
                    bset(b, x, wy + 2, z, B_PLANKS);
            } else if (!s && q % 100 < 68 && under && *under != B_AIR) {
                bset(b, x, wy, z, S_RAIL + (dz != 0));
            } else if (s && q % 80 == 7) {
                bset(b, x, wy, z, B_CHEST);
            } else if (s && k % 4 == 1 && q % 23 == 3) {
                const uint8_t *const wall = bcell(b, x + sx * s, wy + 1, z + sz * s);
                if (wall && is_rock(*wall))
                    bset(b, x, wy + 1, z, (Block)(S_TORCH + 1 + (dx ? SIDE_N : SIDE_W) + (s > 0)));
            }
            if (!prop && (h->webs ? (q >> 8) % 100 < 45 : (q >> 8) % 100 < 5))
                bset(b, x, wy + (h->webs ? (int)(q >> 16) % 3 : 2), z, S_WEB);
        }
    if (h->webs) {                                            /* the cave spiders' own */
        const int k = h->len / 2 - (h->len / 2 % 4 == 2);
        bset(b, x0 + dx * k, wy, z0 + dz * k, B_CAGE);
    }
}

static void mines(const Build *b)
{
    Gen *const g = b->g;
    const Mine *const m = mine_at(g->seed, g->x0 >> MINE_LOG, g->z0 >> MINE_LOG);     /* (none leaves its own square) */
    if (!m || (m->wy > 0 ? b->base != 0 : b->base == 0))
        return;
    if (m->wy > 0 && village_at(g->seed, g->x0, g->z0))
        return;
    for (int dx = -4; dx <= 4; dx++)                          /* where it began: a round dug-out */
        for (int dz = -4; dz <= 4; dz++)
            for (int y = 0; y < 6; y++)
                if (dx * dx + dz * dz + (y > 3 ? (y - 3) * 5 : 0) <= 17)
                    bset(b, m->x + dx, m->wy + y, m->z + dz, B_AIR);
    for (int i = 0; i < m->n; i++)
        build_hall(b, m, &m->h[i]);
}

/* A small old room with a cage in the middle that monsters come out of, and a chest or two. */
#define ROOM_LOG 6
static int room_at(uint32_t seed, int i, int k, int *x, int *wy, int *z)
{
    const uint32_t q = hash3(seed + 770, i, 0, k);
    if (q % 8 < 3)
        return 0;
    *x = i * (1 << ROOM_LOG) + 14 + (int)(q >> 4) % 36, *z = k * (1 << ROOM_LOG) + 14 + (int)(q >> 12) % 36;
    *wy = q >> 20 & 1 ? 17 + (int)(q >> 21) % 8 : -40 + (int)(q >> 21) % 32;
    return 1;
}

static void rooms(const Build *b)
{
    Gen *const g = b->g;
    int X, Y, Z;
    if (!room_at(g->seed, g->x0 >> ROOM_LOG, g->z0 >> ROOM_LOG, &X, &Y, &Z) || (Y > 0 ? b->base != 0 : b->base == 0))
        return;
    if (X + 14 < g->x0 || X - 14 >= g->x0 + CHUNK || Z + 14 < g->z0 || Z - 14 >= g->z0 + CHUNK)
        return;
    const uint32_t q = hash3(g->seed + 771, X, Y, Z);
    const int rx = 3 + (int)(q & 1), rz = 3 + (int)(q >> 1 & 1);
    for (int dx = -rx - 1; dx <= rx + 1; dx++)
        for (int dz = -rz - 1; dz <= rz + 1; dz++)
            for (int y = -1; y <= 4; y++) {
                const int wall = abs(dx) > rx || abs(dz) > rz || y < 0 || y > 3;
                const uint8_t *const c = bcell(b, X + dx, Y + y, Z + dz);
                if (!c || (wall && y >= 0 && *c == B_AIR))
                    continue;                                 /* (its walls are open where a cave runs by) */
                bset(b, X + dx, Y + y, Z + dz, !wall ? B_AIR : hash3(g->seed + 772, X + dx, Y + y, Z + dz) % 5 < (y < 0 ? 3u : 1u) ? B_MOSSY_BRICKS : B_COBBLE);
            }
    for (int way = -1; way <= 1; way += 2)                    /* two rough ways out */
        for (int k = 0; k < 9; k++) {
            const int off = (int)(hash3(g->seed + 773, X + way, k >> 1, Z) % 3) - 1;
            for (int y = 0; y < 2; y++)
                for (int s = 0; s < 2; s++)
                    if (q >> 2 & 1)
                        bset(b, X + way * (rx + 1 + k), Y + y, Z + s + (k > 1 ? off : 0), B_AIR);
                    else
                        bset(b, X + s + (k > 1 ? off : 0), Y + y, Z + way * (rz + 1 + k), B_AIR);
        }
    bset(b, X, Y, Z, B_CAGE);
    bset(b, X - rx, Y, Z + rz - (int)(q >> 3 & 1), B_CHEST);
    if (q >> 5 & 1)
        bset(b, X + rx - (int)(q >> 4 & 1), Y, Z - rz, B_CHEST);
}

/* The buried city, under the dark: streets round a square with a great frame on it that leads
 * nowhere, nine blocks of sixteen. */
#define CITY_LOG 8
#define CITY_R 28
#define CITY_Y (-38)                    /* its floor's top is under this */
static int city_at(uint32_t seed, int i, int k, int *x, int *z)
{
    static struct { uint32_t seed; int i, k, known, has, x, z; } last;
    if (!last.known || last.i != i || last.k != k || last.seed != seed) {
        last.known = 1, last.i = i, last.k = k, last.seed = seed, last.has = 0;
        for (int t = 0, best = 8400; t < 24; t++) {          /* the darkest of a few places */
            const uint32_t q = hash3(seed + 780, i, t, k);
            const int px = i * (1 << CITY_LOG) + 32 + (int)(q % 192), pz = k * (1 << CITY_LOG) + 32 + (int)((q >> 8) % 192), v = noise2(seed + 48, px, pz, 6);
            if (v > best)
                best = v, last.has = 1, last.x = px, last.z = pz;
        }
    }
    *x = last.x, *z = last.z;
    return last.has;
}

static void city(const Build *b)
{
    Gen *const g = b->g;
    int X, Z;
    if (!b->base || !city_at(g->seed, g->x0 >> CITY_LOG, g->z0 >> CITY_LOG, &X, &Z) ||
        X + CITY_R + 1 < g->x0 || X - CITY_R - 1 >= g->x0 + CHUNK || Z + CITY_R + 1 < g->z0 || Z - CITY_R - 1 >= g->z0 + CHUNK)
        return;
    for (int k = 0; k < CHUNK * CHUNK && worldgen_land_kind() >= LAND_HOMES; k++) {      /* (below: once the floor is there) */
        const int x = g->x0 + k / CHUNK, z = g->z0 + k % CHUNK;
        if (abs(x - X) <= CITY_R && abs(z - Z) <= CITY_R && hash3(g->seed + 786, x, 0, z) % 60 == 0)
            worldgen_late(x, CITY_Y + DEEP_UP, z, S_SENSOR);
    }
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            const int x = g->x0 + lx, z = g->z0 + lz, dx = x - X, dz = z - Z, ax = abs(dx), az = abs(dz);
            if (ax > CITY_R + 1 || az > CITY_R + 1)
                continue;
            uint8_t *const c = g->w->blocks + WIDX(x, 0, z) + DEEP_UP;
            const int out = ax > CITY_R || az > CITY_R, edge = ax > az ? ax : az;
            const int high = 9 + (CITY_R - edge > 9 ? 6 : (CITY_R - edge) * 2 / 3) + (int)(hash3(g->seed + 781, x >> 1, 0, z >> 1) % 2);
            for (int y = CITY_Y - 1; y < CITY_Y + high + 1; y++) {
                if (out || y < CITY_Y || y == CITY_Y + high) {
                    if (c[y] == B_WATER || c[y] == B_LAVA || y < CITY_Y)
                        c[y] = B_SLATE;
                } else {
                    c[y] = B_AIR;
                }
            }
            if (out)
                continue;
            /* the floor: tiles in the streets, murk grown over it in patches */
            const uint32_t q = hash3(g->seed + 782, x, 0, z), p = hash3(g->seed + 783, x >> 2, 0, z >> 2) % 5;
            const int street = (ax % 18 < 3) || (az % 18 < 3);
            c[CITY_Y - 1] = p == 0 || q % 6 == 0 ? B_MURK : street ? q % 7 == 1 ? B_COBBLED_SLATE : B_SLATE_TILES : q % 5 == 1 ? B_SLATE : B_SLATE_BRICKS;
            const uint8_t brick = q % 9 == 1 ? B_COBBLED_SLATE : B_SLATE_BRICKS;
            if (ax < 9 && az < 9) {                          /* the square and the frame */
                if (az <= 1 && ax >= 5 && ax <= 7)
                    for (int y = 0; y < 9; y++)
                        c[CITY_Y + y] = brick;
                if (az <= 1 && ax < 8)
                    c[CITY_Y + 9] = c[CITY_Y + 10] = ax % 3 == 1 ? B_SLATE_TILES : brick;
                if (az <= 1 && ax < 5)
                    c[CITY_Y] = B_SLATE_TILES;
                if ((ax == 8 && az == 8) || (ax == 4 && az == 5))
                    c[CITY_Y] = c[CITY_Y + 1] = raw_of(S_FENCE), c[CITY_Y + 2] = B_LANTERN;
                if (dx == 0 && dz == 4)
                    c[CITY_Y] = B_MURK_HORN;
                continue;
            }
            /* the blocks round it: where in its own (0 .. 14), and which building */
            const int bx = (dx + 9 + 18 * 2) / 18, bz = (dz + 9 + 18 * 2) / 18, ux = (dx + 9 + 36) % 18 - 2, uz = (dz + 9 + 36) % 18 - 2;
            if (ux < 0 || uz < 0 || ux > 13 || uz > 13)
                continue;
            const uint32_t kind = hash3(g->seed + 784, X + bx, 0, Z + bz) % 4;
            const int wall = ux == 1 || uz == 1 || ux == 12 || uz == 12, corner = (ux == 1 || ux == 12) && (uz == 1 || uz == 12), in = ux > 0 && uz > 0 && ux < 13 && uz < 13;
            const int door = ux == 6 || ux == 7 || uz == 6 || uz == 7;
            if (!in)
                continue;
            if (kind == 0) {                                 /* a hall: pillars and half a roof */
                const int pillar = ux % 5 == 2 && uz % 5 == 2;
                if (pillar || corner)
                    for (int y = 0; y < 6; y++)
                        c[CITY_Y + y] = y == 0 || y == 5 ? B_SLATE_TILES : brick;
                if (hash3(g->seed + 785, x >> 1, 0, z >> 1) % 3)
                    c[CITY_Y + 6] = brick;
                if (ux == 6 && uz == 6)
                    c[CITY_Y] = B_CHEST;
            } else if (kind == 1) {                          /* a house: walls, windows, two chests */
                if (wall && !(door && !corner))
                    for (int y = 0; y < 5 - (int)(q % 11 == 0) * 2; y++)
                        c[CITY_Y + y] = y == 2 && (ux + uz) % 4 == 0 && !corner ? B_AIR : brick;
                if (wall && door)
                    c[CITY_Y + 3] = c[CITY_Y + 4] = brick;
                if (in && !wall && q % 5)
                    c[CITY_Y + 5] = B_SLATE_TILES;
                if ((ux == 3 && uz == 3) || (ux == 10 && uz == 10))
                    c[CITY_Y] = B_CHEST;
                if (ux == 3 && uz == 10)
                    c[CITY_Y] = B_WOOL;
            } else if (kind == 2) {                          /* a tower of steps */
                const int d = ux < uz ? (ux < 13 - uz ? ux : 13 - uz) : (uz < 13 - ux ? uz : 13 - ux), top = d - 1;
                for (int y = 0; y < top; y++)
                    c[CITY_Y + y] = y == top - 1 ? B_SLATE_TILES : brick;
                if (ux == 6 && uz == 6)
                    c[CITY_Y + 5] = B_CHEST;
                if (ux == 7 && uz == 7)
                    c[CITY_Y + 5] = B_MURK_HORN;
            } else {                                         /* a yard with a low wall and lamps */
                if (wall && !door)
                    c[CITY_Y] = brick, c[CITY_Y + 1] = q % 4 ? brick : B_AIR;
                if (corner)
                    c[CITY_Y + 2] = brick, c[CITY_Y + 3] = B_LANTERN;
                if (ux == 6 && uz == 7)
                    c[CITY_Y] = B_MURK_HORN;
                if (!wall && q % 9 == 0)
                    c[CITY_Y - 1] = B_MURK;
            }
        }
}

/* the lowest rock can't be dug, nor one or two blocks over it here and there */
static void bedrock(Gen *g)
{
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            uint8_t *const col = g->w->blocks + WIDX(g->x0 + lx, 0, g->z0 + lz);
            const uint32_t q = hash3(g->seed + 790, g->x0 + lx, 0, g->z0 + lz) & 7;
            col[0] = B_BEDROCK;
            if (q < 5)
                col[1] = B_BEDROCK;
            if (q < 2)
                col[2] = B_BEDROCK;
        }
}

/* All of it, once the caves are open. */
#include "hold_gen.h"
#include "trials_gen.h"

static void under_make(Gen *g, int base)
{
    static Build b;
    b.g = g, b.base = base;
    grow_caves(g, base);
    if (geodes(g, base))
        loose_clusters(g);
    noise2_chunk(g->seed + 46, g->x0, g->z0, 5, b.lake);
    city(&b);
    mines(&b);
    rooms(&b);
    if (base)
        stronghold(g), trials_build(&b), bedrock(g);
}

/* The surface's lowest layers, made in this slot, move up to where the Deeps have them; then
 * everything under them. */
static void deeps_make(Gen *g)
{
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            uint8_t *const col = g->w->blocks + WIDX(g->x0 + lx, 0, g->z0 + lz);
            memmove(col + DEEP_UP, col, DEEP_BOTH);
            memset(col, B_SLATE, DEEP_UP);
        }
    rock_pockets(g, -DEEP_UP, -DEEP_UP, 0);
    slate_ores(g, -DEEP_UP, -DEEP_UP, 0);
    deep_samples(g, -DEEP_UP);
    deep_carve(g, -DEEP_UP);
    ravines(g, -DEEP_UP);
    under_make(g, -DEEP_UP);
}

/* What sort of place (x, wy, z) under the ground is, for a chest there and what comes out of a cage: LOOT_* */
int worldgen_under_place(uint32_t seed, int x, int wy, int z)
{
    int X, Y, Z;
    if (wy >= HOLD_Y - 1 && wy <= HOLD_Y + HOLD_HIGH && hold_at(seed, x, z) >= 0)
        return LOOT_STRONGHOLD;
    Chambers t;
    if (wy < 0 && worldgen_trials(seed, x, z, TRIALS_NEAR, &t) && abs(wy + DEEP_UP - t.y - 3) < 9)
        return LOOT_TRIALS;
    if (wy < 0 && city_at(seed, x >> CITY_LOG, z >> CITY_LOG, &X, &Z) && abs(x - X) <= CITY_R && abs(z - Z) <= CITY_R && wy < CITY_Y + 16)
        return LOOT_CITY;
    if (room_at(seed, x >> ROOM_LOG, z >> ROOM_LOG, &X, &Y, &Z) && abs(x - X) < 6 && abs(z - Z) < 6 && abs(wy - Y) < 5)
        return LOOT_ROOM;
    const Mine *const m = mine_at(seed, x >> MINE_LOG, z >> MINE_LOG);
    return m && abs(wy - m->wy) < 4 ? LOOT_MINE : LOOT_WILD;
}
