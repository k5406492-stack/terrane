#include <stdlib.h>
#include <string.h>
#include "worldgen.h"
#include "chests.h"
#include "far.h"
#include "village.h"

/* ---- noise: everything below is a function of position and seed ---- */

static uint32_t hash3(uint32_t seed, int x, int y, int z)
{
    uint32_t h = seed * 0x9E3779B1u ^ (uint32_t)x * 0x8DA6B343u ^ (uint32_t)y * 0xD8163841u ^
                 (uint32_t)z * 0xCB1AB31Fu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

static int lattice(uint32_t seed, int x, int y, int z)
{
    return (int)(hash3(seed, x, y, z) & 0x7FFF) - 16384;
}

static int smooth(int f) /* f in 0..32768 -> smoothstep, same range */
{
    uint32_t f2 = ((uint32_t)f * (uint32_t)f) >> 15;
    return (int)((f2 * (uint32_t)(3 * 32768 - 2 * f)) >> 15);
}

static inline int lerp(int a, int b, int f) { return a + (((b - a) * f) >> 15); }

/* Smoothed value noise in 2-D: lattice every 2^cell_log blocks, result in -16384..16383. */
static int noise2(uint32_t seed, int x, int z, int cell_log)
{
    int cx = x >> cell_log, cz = z >> cell_log, mask = (1 << cell_log) - 1;
    int sx = smooth((x & mask) << (15 - cell_log)), sz = smooth((z & mask) << (15 - cell_log));
    int ab = lerp(lattice(seed, cx, 0, cz), lattice(seed, cx + 1, 0, cz), sx);
    int cd = lerp(lattice(seed, cx, 0, cz + 1), lattice(seed, cx + 1, 0, cz + 1), sx);
    return lerp(ab, cd, sz);
}

/* The same in 3-D: lattice every 2^cl blocks across and 2^yl up. L[x][y][z]: the cell's
 * corners. */
static int noise3_mix(const int L[2][2][2], int x, int y, int z, int cl, int yl)
{
    int fx = smooth((x & ((1 << cl) - 1)) << (15 - cl));
    int fy = smooth((y & ((1 << yl) - 1)) << (15 - yl));
    int fz = smooth((z & ((1 << cl) - 1)) << (15 - cl));
    int v[2];
    for (int k = 0; k < 2; k++) {
        int a = lerp(L[0][k][0], L[1][k][0], fx);
        int b = lerp(L[0][k][1], L[1][k][1], fx);
        v[k] = lerp(a, b, fz);
    }
    return lerp(v[0], v[1], fy);
}

static int noise3(uint32_t seed, int x, int y, int z, int cl, int yl)
{
    int cx = x >> cl, cy = y >> yl, cz = z >> cl, L[2][2][2];
    for (int a = 0; a < 2; a++)
        for (int b = 0; b < 2; b++)
            for (int c = 0; c < 2; c++)
                L[a][b][c] = lattice(seed, cx + a, cy + b, cz + c);
    return noise3_mix(L, x, y, z, cl, yl);
}

/* noise2 at every column of the chunk whose first column is x0, z0 (both multiples of
 * CHUNK): the same values, with each lattice point hashed once and each blend along x made
 * once for its column of the chunk and row of the lattice (noise2's ab and cd). Cells 4
 * or more wide: the chunk spans at most 5 lattice rows. */
typedef uint32_t __attribute__((may_alias)) Four;
#define FOUR(p) (*(const Four *)(const void *)(p))        /* four blocks of a column at once (from a multiple of 4) */

static inline __attribute__((always_inline)) void noise2_lay(uint32_t seed, int x0, int z0, int cl, int *o, int apart)
{
    const int cx0 = x0 >> cl, cz0 = z0 >> cl, n = cl >= CHUNK_LOG ? 2 : (CHUNK >> cl) + 1;
    const int mask = (1 << cl) - 1;
    int lat[5][5], ab[5][CHUNK], sz[CHUNK];
    const int run = cl >= CHUNK_LOG ? CHUNK : 1 << cl;          /* columns to a lattice row (x0, z0: multiples of CHUNK) */
    for (int a = 0; a < n; a++)
        for (int c = 0; c < n; c++)
            lat[a][c] = lattice(seed, cx0 + a, 0, cz0 + c);
    for (int l = 0; l < CHUNK; l++) {
        const int a = ((x0 + l) >> cl) - cx0, sx = smooth(((x0 + l) & mask) << (15 - cl));
        for (int c = 0; c < n; c++)
            ab[c][l] = lerp(lat[a][c], lat[a + 1][c], sx);
        sz[l] = smooth(((z0 + l) & mask) << (15 - cl));
    }
    for (int lx = 0; lx < CHUNK; lx++)
        for (int c = 0, lz = 0; lz < CHUNK; c++) {
            const int a = ab[c][lx], d = ab[c + 1][lx] - a;
            for (const int to = lz + run; lz < to; lz++, o += apart)
                *o = a + ((d * sz[lz]) >> 15);
        }
}
static void noise2_chunk(uint32_t seed, int x0, int z0, int cl, int out[CHUNK][CHUNK]) { noise2_lay(seed, x0, z0, cl, &out[0][0], 1); }
/* ... the land's fields: every column's values lie side by side, as land_mix reads them (a field to a table, each
 * 1 KB from the next, all fell on the same places of the data cache) */
#define FIELDS 24
static void noise2_field(uint32_t seed, int x0, int z0, int cl, int *out) { noise2_lay(seed, x0, z0, cl, out, FIELDS); }

static int floordiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/* ---- the land: biomes and heights ----
 *
 * Every column's land comes from a few noise fields (GRID: which seed offset, which cell
 * size). land_mix turns one column's values into its height and biome, and it is the
 * only place that does: column() samples the fields at one column, worldgen_chunk at a
 * whole chunk at once (noise2_chunk), and both then call land_mix, so they always agree.
 *
 * Warmth and wetness pick the biome. Biomes that change the shape of the land (marsh,
 * canyons, highlands, the sea) blend their shape in over a band of warmth or wetness
 * rather than switching it at the border, so no border is a cliff. */
enum { G_W8, G_W5, G_M7, G_N6, G_N5, G_N4, G_N3, G_SL3, G_FL4, G_RF4,
       G_WT8, G_WT5, G_SE9, G_SE6, G_IS4, G_CU5, OLD_GRIDS };
typedef struct {
    uint8_t add, cl;
} Grid;
static const Grid OLD_GRID[OLD_GRIDS] = {{20, 8}, {21, 5}, {1, 7}, {0, 6}, {2, 5}, {3, 4}, {4, 3}, {33, 3}, {30, 4},
                 {45, 4}, {22, 8}, {23, 5}, {25, 9}, {26, 6}, {27, 4}, {24, 5}};

static inline int warmth_mix(int n8, int n5) { return n8 + n5 / 4; }

/* 0 at or below a, 256 at or above b, in a straight line between */
static inline int ramp(int v, int a, int b)
{
    return v <= a ? 0 : v >= b ? 256 : (v - a) * 256 / (b - a);
}

static inline int blend(int a, int b, int w) { return a + (((b - a) * w) >> 8); }

typedef struct {
    int h, region;               /* ground height; biome (REGION_*) */
    int rock;                    /* 0, or THIN: steep ground, its soil a block deep; BARE: none */
} Col;
enum { THIN = 1, BARE };

/* The biome warmth and wetness make where the land has no shape of its own. */
static int biome_of(int t, int wet)
{
    if (t < -5500)
        return REGION_COLD;
    if (t > 6500)
        return wet > 2600 ? REGION_RAINFOREST : wet > -400 ? REGION_SAVANNA : REGION_DRY;
    if (t > 3000)
        return wet > 3600 ? REGION_RAINFOREST : wet < -2400 ? REGION_SAVANNA : REGION_TEMPERATE;
    if (t < -1800)
        return wet > -800 ? REGION_PALE_WOODS : REGION_TEMPERATE;
    return wet < -2200 ? REGION_AUTUMN : REGION_TEMPERATE;
}

/* ---- the first land (LAND_FIRST): worlds from before 2026-12-22 keep it ---- */

/* The ground's height before any biome changes it. The warmth scales the hills smoothly:
 * flatter towards the dry regions, steeper towards the cold ones. */
static int height_mix(int t, int m, int n6, int n5, int n4, int n3)
{
    int amp = 7 + (((m + 16384) * 20) >> 15);                 /* 7..27 blocks */
    if (t > 2000)
        amp = amp * (12000 - clampi(t - 2000, 0, 6000)) / 12000;    /* down to half */
    else if (t < -2000)
        amp = amp * (12000 + clampi(-t - 2000, 0, 6000)) / 12000;   /* up to 1.5 times */
    int n = (n6 * 10 + n5 * 5 + n4 * 2 + n3) / 12;
    return clampi(30 + ((n * amp) >> 14), 4, WORLD_H - 12);
}

static Col old_mix(const int v[OLD_GRIDS])
{
    const int t = warmth_mix(v[G_W8], v[G_W5]), wet = v[G_WT8] + v[G_WT5] / 4;
    const int sea = v[G_SE9] + v[G_SE6] / 4;
    int h = height_mix(t, v[G_M7], v[G_N6], v[G_N5], v[G_N4], v[G_N3]);
    const int h0 = h;
    /* marsh: very wet ground, not in the cold, sinks to just round the water */
    const int wm = (ramp(wet, 7400, 9800) * ramp(t, -4800, -2800)) >> 8;
    h = blend(h, SEA_LEVEL - 1 + (v[G_FL4] > 0) + ((h0 - 30) >> 3), wm);   /* pools and mud banks */
    /* canyons: very dry and not cold: high flat mesas in layers, cut by deep winding
     * gorges where the cut field is near zero */
    const int wc = (ramp(-wet, 5800, 8000) * ramp(t, 500, 3000)) >> 8;
    if (wc) {
        const int cut = v[G_CU5] < 0 ? -v[G_CU5] : v[G_CU5];
        int hc = 37 + (v[G_N5] >> 12);
        hc -= ((hc - (SEA_LEVEL + 2)) * ramp(2800 - cut, 0, 1800)) >> 8;
        hc = hc / 3 * 3;                                        /* terraces */
        h = blend(h, hc, wc);
    }
    /* highlands: dry and cool: higher and steeper */
    const int whl = (ramp(-wet, 3200, 6200) * ramp(-t, 800, 3000)) >> 8;
    h = blend(h, h0 + ((h0 - 22) * 3) / 5 + 6, whl);
    /* the sea: wide water with islands rising out of it */
    const int ws = ramp(sea, 6400, 9200);
    h = blend(h, SEA_LEVEL - 9 + clampi((v[G_IS4] - 2600) / 450, 0, 15), ws);
    Col c;
    c.h = clampi(h, 4, WORLD_H - 12);
    c.rock = 0;
    c.region = ws >= 128 ? REGION_COAST : wm >= 128 ? REGION_MARSH : wc >= 128 ? REGION_CANYON
               : whl >= 128 ? REGION_HIGHLANDS : biome_of(t, wet);
    return c;
}

/* ---- the wide land (LAND_WIDE): every new world ----
 *
 * Biomes twice as far across as the first land's, continents and seas on the scale of a
 * thousand blocks, and shapes that come and go independently of the biome: plains, rolling
 * hills with lakes, tablelands with cliffs, mountain ranges hundreds of blocks long, rivers
 * that wind through all of it, dunes, stone needles, sea stacks and chains of islands.
 * Fields SL3, FL4 and RF4 are where the first land has them: others read them too. */
enum { L_T9, L_T6, L_WT9, L_WT6, L_SEA10, L_SEA8, L_SEA5, L_SL3, L_FL4, L_RF4, L_RANGE9,
       L_RANGE6, L_HIGH9, L_RIVER9, L_RIVER6, L_TABLE7, L_ROLL8, L_N6, L_N5, L_N4, L_N3,
       L_CUT6, WIDE_GRIDS, L_KIND8 = WIDE_GRIDS, RICH_GRIDS };
static const Grid WIDE_GRID[RICH_GRIDS] = {
    {60, 9}, {61, 6}, {62, 9}, {63, 6}, {64, 10}, {65, 8}, {66, 5}, {33, 3}, {30, 4}, {45, 4},
    {67, 9}, {68, 6}, {69, 9}, {70, 9}, {71, 6}, {72, 7}, {73, 8}, {74, 6}, {75, 5}, {76, 4},
    {77, 3}, {78, 6}, {79, 8}};
_Static_assert((int)L_SL3 == G_SL3 && (int)L_FL4 == G_FL4 && (int)L_RF4 == G_RF4, "shared fields");

static inline int absi(int a) { return a < 0 ? -a : a; }
static inline int both(int a, int b) { return (a * b) >> 8; }      /* two weights of 0..256 */
#define B16(n) ((n) * 16)                                /* heights here: sixteenths of a block */

static Col wide_mix(const int v[WIDE_GRIDS])
{
    const int t = v[L_T9] + v[L_T6] / 4, wet = v[L_WT9] + v[L_WT6] / 4;
    const int n3 = v[L_N3], n4 = v[L_N4], n5 = v[L_N5];
    /* how far inland: the shore is where this passes -4200 */
    const int in = (v[L_SEA10] * 2 + v[L_SEA8]) / 3 + v[L_SEA5] / 10;
    const int roll = ramp(v[L_ROLL8], -4500, 9500);      /* 0 plains .. 256 hills and hollows */

    /* plains and hills */
    const int lumps = (v[L_N6] * 10 + n5 * 5 + n4 * 2 + n3) / 12;
    int h = B16(28) + ramp(in, -4200, 6000) / 4 + ((lumps * (18 + (roll * 14 >> 4))) >> 14);

    /* tablelands: two flat steps up with ragged cliffs between */
    const int edge = v[L_TABLE7] + n4 / 7 + n3 / 14;
    const int up1 = ramp(edge, 4800, 5400), up2 = ramp(edge, 9600, 10100);
    if (up1)
        h = blend(h, B16(37) + (n5 >> 9), up1) + ((B16(7) * up2) >> 8);

    /* mountain ranges: along the winding lines where a wide field passes zero */
    const int line = absi(v[L_RANGE9] + v[L_RANGE6] / 4 + n5 / 10);
    int wr = both(ramp(v[L_HIGH9], -1500, 5000), ramp(4600 - line, 0, 4600));
    if (wr) {
        const int spurs = ((9000 - absi(n5)) * B16(11) >> 14) + (n4 * B16(5) >> 14) + (n3 * B16(2) >> 14);
        h += (both(wr, 128 + wr / 2) * (B16(23) + spurs)) >> 8;
    }

    /* marsh: very wet ground, not in the cold, sinks to just round the water */
    const int wm = both(both(ramp(wet, 7000, 9000), ramp(t, -4800, -2800)), 256 - (wr > 100 ? 256 : wr * 5 / 2));
    if (wm)
        h = blend(h, B16(SEA_LEVEL - 1 + (v[L_FL4] > 0)) + ((lumps * B16(2)) >> 14), wm);
    /* canyons: very dry and not cold: mesas in terraces of two heights, cut by gorges */
    const int wc = both(ramp(-wet, 5600, 7600), ramp(t, 500, 3000));
    if (wc) {
        const int mesa = 36 + (n5 >> 12) + (up2 ? 14 : up1 ? 8 : 0);
        int hc = mesa - (((mesa - (SEA_LEVEL + 3)) * ramp(2200 - absi(v[L_CUT6] + n4 / 8), 0, 1300)) >> 8);
        h = blend(h, B16(hc / 3 * 3), wc);
    }
    /* highlands: dry and cool: higher and steeper */
    const int whl = both(ramp(-wet, 3200, 6000), ramp(-t, 800, 3000));
    if (whl)
        h += (((h - B16(26)) * 2 / 5 + B16(4)) * whl) >> 8;
    /* dunes: long sharp waves of sand */
    const int wd = both(ramp(t, 5800, 7400), both(ramp(-wet, -800, 800), 256 - wc));
    if (wd)
        h += (both(wd, 80 + roll * 5 / 8) * ramp(7000 - absi(n5 + n4 / 3), 0, 7000)) >> 9;  /* to 8 */
    /* stone needles, thick in parts of the rainforest */
    int rock = wr > 60 || (edge > 4300 && edge < 6000) || (edge > 9100 && edge < 10700) ? THIN : 0;
    const int wn = both(ramp(t, 3000, 4000), ramp(wet, 3000, 4000));
    if (wn == 256 && wm < 40 && v[L_TABLE7] < -2500 && n3 > 7600)
        h += (ramp(n3, 7600, 9400) * (B16(12) + (n5 >> 6))) >> 8, rock = n3 > 8500 ? BARE : THIN;

    /* rivers: down to the sea's level, in a wide valley or, through mountains, a gorge */
    const int far = absi(v[L_RIVER9] + v[L_RIVER6] / 5 + n4 / 40);
    if (far < 3000) {
        const int bank = B16(SEA_LEVEL + 2), bed = B16(SEA_LEVEL - 4);
        if (h > bank)
            h = bank + (((h - bank) * ramp(far, 650, 3000 - wr * 5)) >> 8);
        if (far < 650) {
            const int b = bed + ((B16(6) * ramp(far, 220, 650)) >> 8);
            h = h < b ? h : b;
            rock = 0;
        }
    }

    /* the sea: beaches where the land is flat, cliffs where it rolls; deeper farther out,
     * with stacks near the shore and islands along the ranges' lines */
    const int ws = ramp(-in, 4200, 7000 - roll * 9);
    if (ws) {
        int stack = 0, floor = B16(SEA_LEVEL - 4) - ((B16(12) * ramp(-in, 5000, 10000)) >> 8) + (n5 >> 8);
        if (line < 4000 && n5 + v[L_N6] > 1000)              /* islands */
            floor += (both(ramp(4000 - line, 0, 2600), ramp(n5 + v[L_N6], 1000, 7000)) * (B16(26) + (n4 >> 6))) >> 8;
        else if (in > -7600 && v[L_TABLE7] > 0 && n3 > 9000)
            floor += (ramp(n3, 9000, 10500) * B16(14)) >> 8, stack = 1;
        h = blend(h, floor, ws);
        if (ws >= 128)
            rock = stack ? BARE : THIN;
    }

    Col c;
    c.h = clampi((h + 8) >> 4, 4, WORLD_H - 6);
    c.region = ws >= 128 ? REGION_COAST : wm >= 128 ? REGION_MARSH : wc >= 128 ? REGION_CANYON
               : whl >= 128 ? REGION_HIGHLANDS : biome_of(t, wet);
    c.rock = c.h <= SEA_LEVEL + 1 || (wc >= 128 && ws < 128) ? 0
             : wr > 90 && ws < 128 && c.h > 38 + (v[L_FL4] >> 12) ? BARE : rock;
    return c;
}

/* The rich land: the wide one, some of its biomes' ground given to a rarer one. */
static Col rich_mix(const int v[RICH_GRIDS])
{
    Col c = wide_mix(v);
    const int k = v[L_KIND8] + v[L_N6] / 8;
    if (c.region == REGION_TEMPERATE)
        c.region = k > 4200 ? REGION_MEADOW : k < -4600 ? REGION_DARK_WOODS : REGION_TEMPERATE;
    else if (c.region == REGION_PALE_WOODS && k > 1500)
        c.region = REGION_BLOSSOM;
    else if (c.region == REGION_AUTUMN && k < -3500)
        c.region = REGION_TOADSTOOL;
    else if (c.region == REGION_COLD && k > 4200)
        c.region = REGION_SPIRES;
    return c;
}

/* The first eleven biomes' ground one of the rarer ones has. */
static inline int ground_of(int region)
{
    return region <= REGION_COAST ? region : region == REGION_SPIRES ? REGION_COLD : region == REGION_BLOSSOM ? REGION_PALE_WOODS : REGION_TEMPERATE;
}

/* ---- the land of the world in use ---- */

#define GRIDS_MOST RICH_GRIDS
_Static_assert((int)GRIDS_MOST <= FIELDS && OLD_GRIDS <= FIELDS, "room for every field");
static int land_kind = LAND_NEW;

void worldgen_set_land(int kind)
{
    if (kind != land_kind)
        land_kind = kind, village_age++;            /* what is remembered of the land is wrong */
}
int worldgen_land_kind(void) { return land_kind; }

static inline int grids(void) { return land_kind == LAND_FIRST ? OLD_GRIDS : land_kind == LAND_WIDE ? (int)WIDE_GRIDS : (int)RICH_GRIDS; }
static inline const Grid *grid(void) { return land_kind == LAND_FIRST ? OLD_GRID : WIDE_GRID; }
static inline Col land_mix(const int *v) { return land_kind == LAND_FIRST ? old_mix(v) : land_kind == LAND_WIDE ? wide_mix(v) : rich_mix(v); }

/* The land as it lies by itself, and with a village's ground levelled. */
static Col land(uint32_t seed, int x, int z)
{
    int v[GRIDS_MOST];
    const Grid *const g = grid();
    for (int i = 0, n = grids(); i < n; i++)
        v[i] = noise2(seed + g[i].add, x, z, g[i].cl);
    return land_mix(v);
}

static Col column(uint32_t seed, int x, int z)
{
    Col c = land(seed, x, z);
    const Village *v = village_at(seed, x, z);
    if (v)
        c.h = village_ground(v, x, z, c.h);
    return c;
}

int worldgen_land(uint32_t seed, int x, int z, int *region)
{
    const Col c = land(seed, x, z);
    *region = c.region;
    return c.h;
}

int worldgen_region(uint32_t seed, int x, int z) { return column(seed, x, z).region; }
int worldgen_height(uint32_t seed, int x, int z) { return column(seed, x, z).h; }

const char *worldgen_region_name(int r)
{
    static const char *const names[REGIONS] = {
        "temperate", "dry", "cold", "marsh", "savanna", "rainforest", "autumn woods",
        "pale woods", "highlands", "canyons", "coast",
        "flower meadow", "dark woods", "blossom grove", "toadstool fields", "ice spires"};
    return (unsigned)r < REGIONS ? names[r] : "?";
}


/* snow lies from 44 up in the cold and the highlands, from 48 up elsewhere; in the wide land,
 * which is higher, 4 higher again and never in the hot biomes */
static inline int snow_line(int region)
{
    if (land_kind != LAND_FIRST)
        return region == REGION_COLD || region == REGION_SPIRES || region == REGION_HIGHLANDS ? SNOW_LINE + 4
               : region == REGION_DRY || region == REGION_CANYON || region == REGION_SAVANNA ||
                 region == REGION_RAINFOREST ? WORLD_H : SNOW_LINE + 8;
    return region == REGION_COLD || region == REGION_HIGHLANDS ? SNOW_LINE : SNOW_LINE + 4;
}

/* bare rock: what lies on top of it */
static inline int rock_top(int r, int floor_n)
{
    return r == REGION_DRY || r == REGION_SAVANNA ? B_SANDSTONE
           : r == REGION_RAINFOREST ? (floor_n > 0 ? B_GRASS : B_STONE)
           : r == REGION_PALE_WOODS && floor_n > 3000 ? B_CHALK : floor_n > 5000 ? B_SCREE : B_STONE;
}

/* The ground's top block where the land is at or above the sea: fill_column's choice of
 * top, and only that (tests/test_engine.c checks the two agree). */
static uint8_t land_top(Col c, int floor_n)
{
    const int h = c.h, r = ground_of(c.region);
    if (h <= SEA_LEVEL + 1)
        return r == REGION_COLD || r == REGION_HIGHLANDS ? B_GRAVEL
               : r == REGION_MARSH ? B_MUD : r == REGION_CANYON ? B_RED_SAND
               : r == REGION_COAST && floor_n > 4500 ? B_FLINT : B_SAND;
    if (h >= snow_line(r))
        return B_SNOW;
    if (c.rock == BARE)
        return rock_top(r, floor_n);
    if (c.region == REGION_TOADSTOOL)
        return B_MOULD;
    switch (r) {
    case REGION_DRY: return B_SAND;
    case REGION_COLD: return B_SNOW;
    case REGION_MARSH: return floor_n > 4000 ? B_MUD : B_GRASS;
    case REGION_SAVANNA: return floor_n > 6500 ? B_RED_SAND : B_DRY_GRASS;
    case REGION_AUTUMN: return floor_n > 7000 ? B_DRY_GRASS : B_GRASS;
    case REGION_HIGHLANDS: return h >= 40 || (h >= 33 && floor_n > 0) ? B_SCREE : B_GRASS;
    case REGION_CANYON: return B_RED_SAND;
    default: return B_GRASS;
    }
}

/* One column's blocks, before caves, ore, plants, trees and buildings. */
/* slate_n, floor_n: noise2(seed + 33, x, z, 3) and noise2(seed + 30, x, z, 4) */
static void fill_column(uint8_t *col, Col c, int slate_n, int floor_n)
{
    const int h = c.h, slate = 5 + ((slate_n + 16384) >> 13);   /* 5..8 */
    const int r = ground_of(c.region);
    uint8_t top = B_GRASS, mid = B_DIRT, deep = B_STONE;
    int mid_depth = 3, deep_depth = 0;
    if (h < SEA_LEVEL) {                                      /* lake, marsh or sea floor */
        const int n = floor_n;
        if (r == REGION_MARSH)
            top = n > 0 ? B_MUD : B_PEAT, mid = B_PEAT;
        else if (r == REGION_RAINFOREST)
            top = B_CLAY, mid = B_DIRT;
        else
            top = n > 5000 ? B_GRAVEL : n < -6000 ? B_CLAY : B_SAND, mid = B_SAND;
        mid_depth = 2;
    } else if (h <= SEA_LEVEL + 1) {                          /* shore */
        top = mid = r == REGION_COLD || r == REGION_HIGHLANDS ? B_GRAVEL
                    : r == REGION_MARSH ? B_MUD : r == REGION_CANYON ? B_RED_SAND
                    : r == REGION_COAST && floor_n > 4500 ? B_FLINT : B_SAND;
    } else if (h >= snow_line(r)) {                           /* high tops */
        top = B_SNOW, mid = r == REGION_HIGHLANDS || r == REGION_COLD ? B_PACKED_SNOW : B_DIRT;
        mid_depth = 1;
    } else if (c.rock == BARE) {
        top = (uint8_t)rock_top(r, floor_n), mid = top == B_GRASS ? B_STONE : top;
        mid_depth = 2, deep = r == REGION_DRY || r == REGION_SAVANNA ? B_SANDSTONE : B_STONE, deep_depth = 3;
    } else switch (r) {
    case REGION_DRY:
        top = mid = B_SAND, mid_depth = 2, deep = B_SANDSTONE, deep_depth = 4;
        break;
    case REGION_COLD:
        top = B_SNOW;
        if (h >= 40)
            mid = B_PACKED_SNOW, mid_depth = 2, deep = B_PACKED_ICE, deep_depth = 2;
        break;
    case REGION_MARSH:
        top = floor_n > 4000 ? B_MUD : B_GRASS, mid = B_PEAT, mid_depth = 2;
        break;
    case REGION_SAVANNA:
        top = floor_n > 6500 ? B_RED_SAND : B_DRY_GRASS;
        break;
    case REGION_RAINFOREST:
        mid_depth = 4;
        break;
    case REGION_AUTUMN:
        top = floor_n > 7000 ? B_DRY_GRASS : B_GRASS;
        break;
    case REGION_PALE_WOODS:
        mid_depth = 2, deep = B_CHALK, deep_depth = 5;
        break;
    case REGION_HIGHLANDS:
        if (h >= 40 || (h >= 33 && floor_n > 0))
            top = mid = B_SCREE, mid_depth = 1;
        break;
    case REGION_CANYON:
        top = B_RED_SAND, mid = B_RED_SAND, mid_depth = 1;
        break;
    default:
        if (c.region == REGION_TOADSTOOL)
            top = B_MOULD;
        break;
    }
    if (c.rock == THIN && r != REGION_DRY && h > SEA_LEVEL + 1)
        mid_depth = 0;                        /* a slope shows its rock, not its soil */
    /* bottom to top, later layers over earlier ones where they meet */
    memset(col, B_STONE, (size_t)h);
    if (r == REGION_HIGHLANDS)
        memset(col, B_BASALT, (size_t)(h < 18 ? h : 18));    /* old dark rock below */
    memset(col, B_SLATE, (size_t)(slate < h ? slate : h));
    if (r == REGION_CANYON && h > SEA_LEVEL + 1) {
        /* the canyon walls' layers: red, ochre, red, cream, two blocks each, wavering */
        static const uint8_t band[4] = {B_RED_ROCK, B_OCHRE_ROCK, B_RED_ROCK, B_CREAM_ROCK};
        for (int y = 18; y < h; y++)
            col[y] = band[((y + ((slate_n + 16384) >> 14)) >> 1) & 3];
    }
    const int d0 = clampi(h - mid_depth - deep_depth, 0, h), m0 = clampi(h - mid_depth, 0, h);
    memset(col + d0, deep, (size_t)(m0 - d0));
    memset(col + m0, mid, (size_t)(h - m0));
    col[h] = top;
    if (h < SEA_LEVEL) {
        memset(col + h + 1, B_WATER, (size_t)(SEA_LEVEL - h));
        if (r == REGION_COLD)
            col[SEA_LEVEL] = B_ICE;
    }
    const int a = h < SEA_LEVEL ? SEA_LEVEL + 1 : h + 1;
    memset(col + a, B_AIR, (size_t)(WORLD_H - a));
}

/* ---- caves: where two wavy 3-D fields are both near zero runs a tunnel; where a third is
 * high, deep down, a wide cavern. The fields are sampled every 4 blocks and blended in
 * between, the same way for a chunk at a time and for one block. ---- */

#define CAVE_T 1700
#define CAVERN_T 10000
#define CAVERN_TOP 26
#define LAVA_LEVEL 4             /* caves are full of lava up to here (the rich land's) */

static const int8_t CAVE_CL[3] = {4, 4, 5}, CAVE_YL[3] = {3, 3, 4};

static void cave_samples(uint32_t seed, int x, int y, int z, int f[3])
{
    for (int i = 0; i < 3; i++)
        f[i] = noise3(seed + 40 + (uint32_t)i, x, y, z, CAVE_CL[i], CAVE_YL[i]);
}

static int cave_open(const int v[3], int y)
{
    if (v[0] > -CAVE_T && v[0] < CAVE_T && v[1] > -CAVE_T && v[1] < CAVE_T)
        return 1;
    return y >= 3 && y < CAVERN_TOP && v[2] > CAVERN_T;
}

/* How much rock a column keeps over its caves: none where a cave may open to the sky,
 * which is only here and there. */
static int cave_roof(uint32_t seed, int x, int z)
{
    return noise2(seed + 45, x, z, 4) > 7000 ? 0 : 3;
}

/* May a cave open at height y in a column whose ground is at h? Never under water. */
static int cave_allowed(int y, int h, int roof)
{
    return y >= 1 && y <= h - roof && !(h <= SEA_LEVEL + 1 && y > h - 4);
}

/* blend 4 samples a, b (x), c, d (z) by weights wx, wz out of 4: result x16 */
static inline int blend4(int a, int b, int c, int d, int wx, int wz)
{
    return (a * (4 - wx) + b * wx) * (4 - wz) + (c * (4 - wx) + d * wx) * wz;
}

/* Is (x, y, z) cave? One block's worth of the chunk carver, for trees and tests. */
static int cave_at(uint32_t seed, int x, int y, int z, int h)
{
    if (!cave_allowed(y, h, cave_roof(seed, x, z)))
        return 0;
    const int gx = x & ~3, gy = y & ~3, gz = z & ~3;
    int s[2][2][2][3];
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++)
            for (int k = 0; k < 2; k++)
                cave_samples(seed, gx + 4 * i, gy + 4 * j, gz + 4 * k, s[i][j][k]);
    int v[3];
    for (int f = 0; f < 3; f++) {
        int lo = blend4(s[0][0][0][f], s[1][0][0][f], s[0][0][1][f], s[1][0][1][f], x & 3, z & 3);
        int hi = blend4(s[0][1][0][f], s[1][1][0][f], s[0][1][1][f], s[1][1][1][f], x & 3, z & 3);
        v[f] = (lo * (4 - (y & 3)) + hi * (y & 3)) / 64;
    }
    return cave_open(v, y);
}

/* ---- making one chunk ---- */

typedef struct {
    World *w;
    uint32_t seed;
    int cx, cz, x0, z0;          /* the chunk; its first column */
    uint8_t h[CHUNK][CHUNK];     /* ground height of each of its columns */
    uint8_t region[CHUNK][CHUNK];
    uint8_t roof[CHUNK][CHUNK];  /* cave_roof of each column */
    int low;                     /* only what lies below this is wanted (WORLD_H: all of it) */
} Gen;

static inline int in_chunk(const Gen *g, int x, int z)
{
    return (unsigned)(x - g->x0) < CHUNK && (unsigned)(z - g->z0) < CHUNK;
}

static inline Block gget(const Gen *g, int x, int y, int z)
{
    return in_chunk(g, x, z) && (unsigned)y < WORLD_H ? raw_block(g->w->blocks[WIDX(x, y, z)]) : B_AIR;
}

/* Writes only inside the chunk: things reaching across its border are made by each chunk
 * they reach into, each writing its own part. */
static inline void gset(Gen *g, int x, int y, int z, Block b)
{
    if (in_chunk(g, x, z) && (unsigned)y < WORLD_H)
        g->w->blocks[WIDX(x, y, z)] = raw_of(b);
}

static inline void gset_air(Gen *g, int x, int y, int z, Block b)
{
    if (gget(g, x, y, z) == B_AIR)
        gset(g, x, y, z, b);
}

/* One column's value of field f at sample height j (x16), made at most once: a cell's top is
 * the next cell's bottom. at[f]: the height keep[f] holds. */
static inline void cave_pair(const int s[5][17][5][3], int i, int j, int k, int f, int wx,
                             int wz, int at[3], int keep[3], int *lo, int *hi)
{
    *lo = at[f] == j ? keep[f]
                     : blend4(s[i][j][k][f], s[i + 1][j][k][f], s[i][j][k + 1][f],
                              s[i + 1][j][k + 1][f], wx, wz);
    *hi = blend4(s[i][j + 1][k][f], s[i + 1][j + 1][k][f], s[i][j + 1][k + 1][f],
                 s[i + 1][j + 1][k + 1][f], wx, wz);
    keep[f] = *hi, at[f] = j + 1;
}

/* samples every 4 blocks over the chunk: 5 x 17 x 5 of each field (cave_samples_chunk),
 * kept for its columns' carving (cave_columns), which may come a frame later */
static int cave_s[5][17][5][3];
/* and for each, which side of the thresholds it is on: 1 f0 < T, 2 f0 > -T, 4 f1 < T,
 * 8 f1 > -T, 16 f2 > CAVERN_T */
static uint8_t cave_side[5][17][5];
static int cave_jmax;

static void cave_samples_chunk(Gen *g)
{
    int hmax = 0;
    for (int i = 0; i < CHUNK; i++)
        for (int k = 0; k < CHUNK; k++)
            if (g->h[i][k] > hmax)
                hmax = g->h[i][k];
    hmax = hmax < g->low ? hmax : g->low - 1;
    const int jmax = hmax / 4 + 1;     /* cells 0..jmax-1 cover every y up to hmax */
    /* the same values cave_samples gives, with each lattice point hashed once: the chunk's
     * samples (x0..x0+16) fall in at most 2 lattice cells across, so 3 points. noise3_mix's
     * blends along x and z depend only on a sample's column and the lattice row, so they
     * are made once for each (p) and the samples up a column only blend between rows. */
    for (int f = 0; f < 3; f++) {
        const int cl = CAVE_CL[f], yl = CAVE_YL[f], cm = (1 << cl) - 1, ym = (1 << yl) - 1;
        const int cx0 = g->x0 >> cl, cz0 = g->z0 >> cl, ny = ((4 * jmax) >> yl) + 2;
        int lat[3][10][3], fy[17];
        for (int a = 0; a < 3; a++)
            for (int b = 0; b < ny; b++)
                for (int c = 0; c < 3; c++)
                    lat[a][b][c] = lattice(g->seed + 40 + (uint32_t)f, cx0 + a, b, cz0 + c);
        for (int j = 0; j <= jmax; j++)
            fy[j] = smooth(((4 * j) & ym) << (15 - yl));
        for (int i = 0; i < 5; i++)
            for (int k = 0; k < 5; k++) {
                const int x = g->x0 + 4 * i, z = g->z0 + 4 * k;
                const int a = (x >> cl) - cx0, c = (z >> cl) - cz0;
                const int fx = smooth((x & cm) << (15 - cl)), fz = smooth((z & cm) << (15 - cl));
                int p[10];
                for (int b = 0; b < ny; b++)
                    p[b] = lerp(lerp(lat[a][b][c], lat[a + 1][b][c], fx),
                                lerp(lat[a][b][c + 1], lat[a + 1][b][c + 1], fx), fz);
                for (int j = 0; j <= jmax; j++) {
                    const int b = (4 * j) >> yl;
                    cave_s[i][j][k][f] = lerp(p[b], p[b + 1], fy[j]);
                }
            }
    }
    for (int i = 0; i < 5; i++)
        for (int j = 0; j <= jmax; j++)
            for (int k = 0; k < 5; k++) {
                const int *v = cave_s[i][j][k];
                cave_side[i][j][k] = (uint8_t)((v[0] < CAVE_T) | (v[0] > -CAVE_T) << 1 |
                                          (v[1] < CAVE_T) << 2 | (v[1] > -CAVE_T) << 3 |
                                          (v[2] > CAVERN_T) << 4);
            }
    cave_jmax = jmax;
}

/* Carve the columns 4 i .. 4 i1 - 1 across (x), from the samples. */
static void cave_columns(Gen *g, int i0, int i1)
{
    const int jmax = cave_jmax;
    const int lava = land_kind >= LAND_RICH ? LAVA_LEVEL : 0;
    /* a 4 x 4 x 4 cell can hold a tunnel only if both fields' corners reach the band
     * round zero (some corner below T and some above -T), a cavern only if the third's go
     * over CAVERN_T (blending never goes beyond the corners): most cells are skipped whole */
    for (int i = i0; i < i1; i++)
        for (int k = 0; k < 4; k++) {
            int lim = -1;                   /* the highest y a cave may reach in this 4 x 4 */
            for (int wx = 0; wx < 4; wx++)
                for (int wz = 0; wz < 4; wz++) {
                    const int l = g->h[4 * i + wx][4 * k + wz] - g->roof[4 * i + wx][4 * k + wz];
                    lim = l > lim ? l : lim;
                }
            uint8_t open[17];               /* each cell: 1 a tunnel may run, 2 a cavern */
            int jn = 0;                     /* cells 0..jn-1 are looked at */
            for (int j = 0; j < jmax && 4 * j <= lim; j++, jn = j) {
                const int any = cave_side[i][j][k] | cave_side[i + 1][j][k] | cave_side[i][j][k + 1] |
                                cave_side[i + 1][j][k + 1] | cave_side[i][j + 1][k] | cave_side[i + 1][j + 1][k] |
                                cave_side[i][j + 1][k + 1] | cave_side[i + 1][j + 1][k + 1];
                const int tunnel = (any & 15) == 15;
                const int cavern = 4 * j < CAVERN_TOP && (any & 16);
                open[j] = (uint8_t)(tunnel | cavern << 1);
            }
            for (int wx = 0; wx < 4; wx++)
                for (int wz = 0; wz < 4; wz++) {
                    const int lx = 4 * i + wx, lz = 4 * k + wz, h = g->h[lx][lz];
                    /* cave_allowed: y from 1 to ytop */
                    int ytop = h - g->roof[lx][lz];
                    if (h <= SEA_LEVEL + 1 && h - 4 < ytop)
                        ytop = h - 4;
                    uint8_t *col = g->w->blocks + WIDX(g->x0 + lx, 0, g->z0 + lz);
                    /* the column's ends of each cell, x16: the same early test per column */
                    int at[3] = {-1, -1, -1}, keep[3] = {0, 0, 0};
                    for (int j = 0; j < jn && 4 * j <= ytop; j++) {
                        const int kind = open[j];
                        if (!kind)
                            continue;
                        const int t16 = CAVE_T * 16;
                        int lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0}, col_tunnel = 0, col_cavern = 0;
                        if (kind & 1) {
                            cave_pair(cave_s, i, j, k, 0, wx, wz, at, keep, &lo[0], &hi[0]);
                            if ((lo[0] < t16 || hi[0] < t16) && (lo[0] > -t16 || hi[0] > -t16)) {
                                cave_pair(cave_s, i, j, k, 1, wx, wz, at, keep, &lo[1], &hi[1]);
                                col_tunnel = (lo[1] < t16 || hi[1] < t16) &&
                                             (lo[1] > -t16 || hi[1] > -t16);
                            }
                        }
                        if (kind & 2) {
                            cave_pair(cave_s, i, j, k, 2, wx, wz, at, keep, &lo[2], &hi[2]);
                            col_cavern = lo[2] > CAVERN_T * 16 || hi[2] > CAVERN_T * 16;
                        }
                        if (!col_tunnel && !col_cavern)
                            continue;
                        /* cave_open on (lo (4 - wy) + hi wy) / 64 without the division: with
                         * C's rounding towards zero, v < T is X < 64 T, v > -T is X > -64 T
                         * and v > T is X >= 64 (T + 1) */
                        const int y0 = j ? 4 * j : 1, y1 = 4 * j + 3 < ytop ? 4 * j + 3 : ytop;
                        for (int y = y0; y <= y1; y++) {
                            const int wy = y - 4 * j;
                            int open_here = 0;
                            if (col_tunnel) {
                                const int v0 = lo[0] * 4 + (hi[0] - lo[0]) * wy;
                                const int v1 = lo[1] * 4 + (hi[1] - lo[1]) * wy;
                                open_here = v0 > -64 * CAVE_T && v0 < 64 * CAVE_T &&
                                            v1 > -64 * CAVE_T && v1 < 64 * CAVE_T;
                            }
                            if (!open_here && col_cavern && y >= 3 && y < CAVERN_TOP)
                                open_here = lo[2] * 4 + (hi[2] - lo[2]) * wy >= 64 * (CAVERN_T + 1);
                            if (open_here)
                                col[y] = y <= lava ? B_LAVA : B_AIR;
                        }
                    }
                }
        }
}

/* Ore: short veins wandering through rock, started from the chunks around (a vein reaches
 * at most 8 blocks, so the neighbours are enough). A vein's path depends only on where it
 * starts, so one starting too far off to reach this chunk is skipped whole. */
static const struct {
    Block block, in;
    int per_chunk, ymin, ymax, maxlen;
} ORES[] = {
    {B_COAL_ORE, B_STONE, 10, 4, 50, 8},  {B_IRON_ORE, B_STONE, 6, 4, 36, 6},
    {B_COPPER_ORE, B_STONE, 6, 12, 44, 6}, {B_AMBER_ORE, B_STONE, 3, 2, 20, 5},
    {B_CRYSTAL_ORE, B_SLATE, 1, 1, 7, 3},  {B_MARBLE, B_STONE, 2, 8, 40, 8},
    {B_FLINT, B_CHALK, 6, 20, 50, 4},
    {B_SPARK_ORE, B_STONE, 6, 5, 17, 6},   {B_GOLD_ORE, B_STONE, 3, 5, 26, 6},     /* (the rich land) */
};
#define OLD_ORES 7

static void place_ores(Gen *g)
{
    const unsigned ores = land_kind >= LAND_RICH ? sizeof ORES / sizeof ORES[0] : OLD_ORES;
    const int cx = g->x0 >> CHUNK_LOG, cz = g->z0 >> CHUNK_LOG;
    for (int ncx = cx - 1; ncx <= cx + 1; ncx++)
        for (int ncz = cz - 1; ncz <= cz + 1; ncz++)
            for (unsigned o = 0; o < ores; o++)
                for (int v = 0; v < ORES[o].per_chunk; v++) {
                    uint32_t q = hash3(g->seed + 100 + 7 * o, ncx, v, ncz);
                    int x = ncx * CHUNK + (int)(q % 16), z = ncz * CHUNK + (int)((q >> 4) % 16);
                    const int reach = ORES[o].maxlen - 1;      /* steps it can take */
                    if (x < g->x0 - reach || x >= g->x0 + CHUNK + reach || z < g->z0 - reach ||
                        z >= g->z0 + CHUNK + reach)
                        continue;
                    int y = ORES[o].ymin + (int)((q >> 8) % (unsigned)(ORES[o].ymax - ORES[o].ymin + 1));
                    int len = 2 + (int)((q >> 16) % (unsigned)(ORES[o].maxlen - 1));
                    if (y - reach >= g->low)
                        continue;
                    for (int st = 0; st < len; st++) {
                        if (gget(g, x, y, z) == ORES[o].in)
                            gset(g, x, y, z, ORES[o].block);
                        switch (hash3(g->seed + 101 + 7 * o, x, y + st, z) % 6) {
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

/* ---- small plants: reeds in shallow water, berry bushes, thorn stalks ---- */

/* The rich land's: grass, flowers, toadstools, pumpkins and melons. q: 0 .. 9999. */
static Block small_plant(int region, uint8_t on, uint32_t q)
{
    const Block red = S_PLANT + PLANT_RED, yellow = S_PLANT + PLANT_YELLOW, tuft = S_PLANT + PLANT_TUFT;
    if (region == REGION_TOADSTOOL && on == B_MOULD)
        return q < 90 ? S_PLANT + PLANT_TOAD_RED : q < 180 ? S_PLANT + PLANT_TOAD_BROWN : B_AIR;
    if (region == REGION_DRY || region == REGION_CANYON)
        return q < 25 && (on == B_SAND || on == B_RED_SAND) ? S_PLANT + PLANT_DEAD : B_AIR;
    if (region == REGION_SAVANNA)
        return q < 260 && on == B_DRY_GRASS ? tuft : B_AIR;
    if (on != B_GRASS)
        return B_AIR;
    switch (region) {
    case REGION_MEADOW: return q < 230 ? red : q < 460 ? yellow : q < 700 ? tuft : B_AIR;
    case REGION_DARK_WOODS: return q < 40 ? S_PLANT + PLANT_TOAD_RED : q < 80 ? S_PLANT + PLANT_TOAD_BROWN : B_AIR;
    case REGION_BLOSSOM: return q < 60 ? red : q < 200 ? tuft : B_AIR;
    case REGION_RAINFOREST: return q < 12 ? B_MELON : q < 160 ? tuft : B_AIR;
    case REGION_TEMPERATE: case REGION_AUTUMN: case REGION_COAST:
        return q < 25 ? red : q < 55 ? yellow : q < 200 ? tuft : q < 206 ? B_PUMPKIN : B_AIR;
    default: return B_AIR;
    }
}

/* The lush land's. bed (0 .. 15) is the same over 8 x 8 columns: how thick the grass is there
 * and which flower grows. */
static Block lush_plant(int region, uint8_t on, uint32_t q, uint32_t bed)
{
    const Block tuft = S_PLANT + PLANT_TUFT, fern = S_WILD + WILD_FERN, tall = S_WILD + WILD_TALL;
    static const Block FLOWER[4] = {S_PLANT + PLANT_YELLOW, S_PLANT + PLANT_RED, S_WILD + WILD_WHITE, S_WILD + WILD_BLUE};
    const Block flower = FLOWER[bed >> 2];
    const uint32_t thick = bed & 3;                /* 0 bare .. 3 */
    if (region == REGION_TOADSTOOL)
        return small_plant(region, on, q / 2);
    if (region == REGION_DRY || region == REGION_CANYON)
        return q < 70 && (on == B_SAND || on == B_RED_SAND) ? S_PLANT + PLANT_DEAD : B_AIR;
    if (region == REGION_COLD || region == REGION_SPIRES)
        return region == REGION_COLD && on == B_SNOW && q < 90 * thick ? fern : B_AIR;
    if (region == REGION_SAVANNA)
        return on != B_DRY_GRASS ? B_AIR : q < 500 * thick ? tuft : q < 560 * thick ? tall : B_AIR;
    if (on != B_GRASS && on != B_DRY_GRASS)
        return B_AIR;
    switch (region) {
    case REGION_MEADOW: return q < 160 + 260 * thick ? flower : q < 500 + 460 * thick ? tuft : q < 540 + 480 * thick ? tall : B_AIR;
    case REGION_DARK_WOODS:
        return q < 60 ? S_PLANT + PLANT_TOAD_RED : q < 120 ? S_PLANT + PLANT_TOAD_BROWN : q < 120 + 160 * thick ? tuft : B_AIR;
    case REGION_BLOSSOM: return q < 90 * thick ? flower : q < 500 * thick ? tuft : B_AIR;
    case REGION_RAINFOREST:
        return q < 14 ? B_MELON : q < 300 * thick ? tuft : q < 480 * thick ? fern : q < 540 * thick ? tall : B_AIR;
    case REGION_MARSH: return q < 40 ? S_WILD + WILD_BLUE : q < 80 ? S_PLANT + PLANT_TOAD_BROWN : q < 80 + 220 * thick ? tuft : B_AIR;
    case REGION_HIGHLANDS: return q < 180 * thick ? tuft : B_AIR;
    default:
        return q < 6 ? B_PUMPKIN : q < 20 + 40 * thick ? flower : q < 100 + 380 * thick ? tuft : q < 100 + 420 * thick ? tall : B_AIR;
    }
}

/* What the lush land has more of: canes along the water, thorn stalks up to three high, snow
 * drifted against a step in the ground. */
static void lush_small(Gen *g, int lx, int lz, uint8_t *col)
{
    const int x = g->x0 + lx, z = g->z0 + lz, h = g->h[lx][lz], r = g->region[lx][lz];
    const uint32_t q = hash3(g->seed + 61, x, 0, z);
    const int in = lx > 0 && lz > 0 && lx < CHUNK - 1 && lz < CHUNK - 1;    /* its neighbours are at hand */
    const int cold = ground_of(r) == REGION_COLD;
    if (h == SEA_LEVEL) {
        if (in && !cold && col[h + 1] == B_AIR && q % 100 < 55 && hash3(g->seed + 63, x >> 2, 0, z >> 2) % 5 < 2 &&
            (g->h[lx - 1][lz] < h || g->h[lx + 1][lz] < h || g->h[lx][lz - 1] < h || g->h[lx][lz + 1] < h))
            for (int y = h + 1; y <= h + 2 + (int)(q >> 8) % 2; y++)
                col[y] = B_REEDS;
        return;
    }
    if (h <= SEA_LEVEL + 1 || col[h + 1] != B_AIR)
        return;
    if ((r == REGION_DRY || r == REGION_CANYON) && q % 1000 < 5 && h + 4 < WORLD_H && col[h] != B_SNOW) {
        for (int y = h + 1; y <= h + 1 + (int)(q >> 12) % 3; y++)
            col[y] = B_THORN;
        return;
    }
    const Block b = lush_plant(r, col[h], (q >> 4) % 10000, hash3(g->seed + 62, x >> 3, 0, z >> 3) & 15);
    if (b)
        col[h + 1] = raw_of(b);
    if (b == S_WILD + WILD_TALL)
        col[h + 2] = raw_of(S_WILD + WILD_TALL_TOP);
    if (!b && in && cold && col[h] == B_SNOW && q % 5 < 2 &&
        (g->h[lx - 1][lz] == h + 1 || g->h[lx + 1][lz] == h + 1 || g->h[lx][lz - 1] == h + 1 || g->h[lx][lz + 1] == h + 1))
        col[h + 1] = raw_of(S_LAYER);
}

static void plant_small(Gen *g)
{
    const int lush = land_kind >= LAND_LUSH;
    const int rich = land_kind >= LAND_RICH;
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            const int x = g->x0 + lx, z = g->z0 + lz, h = g->h[lx][lz], r = g->region[lx][lz];
            const uint32_t q = hash3(g->seed + 60, x, 0, z) % 1000;
            uint8_t *col = g->w->blocks + WIDX(x, 0, z);
            if (h + 3 >= WORLD_H || !block_solid(col[h]))
                continue;                          /* a cave opened the ground here */
            if (r == REGION_MARSH && h >= SEA_LEVEL - 2 && h < SEA_LEVEL && q < 90) {
                const int top = SEA_LEVEL + 1 + (q < 20);
                for (int y = h + 1; y <= top; y++)  /* standing in the shallows */
                    col[y] = B_REEDS;
            } else if (lush && !(q < 7 && col[h] == B_GRASS && (r == REGION_TEMPERATE || r == REGION_COLD || r == REGION_AUTUMN || r == REGION_PALE_WOODS))) {
                lush_small(g, lx, lz, col);
            } else if (h > SEA_LEVEL + 1 && col[h + 1] == B_AIR) {
                if ((r == REGION_TEMPERATE || r == REGION_AUTUMN || r == REGION_RAINFOREST ||
                     r == REGION_PALE_WOODS) && col[h] == B_GRASS && q < 7)
                    col[h + 1] = B_BERRY_BUSH;
                else if ((r == REGION_DRY || r == REGION_CANYON || r == REGION_SAVANNA) &&
                         q < 3 && col[h] != B_SNOW)
                    col[h + 1] = B_THORN;
                else if (rich)
                    col[h + 1] = raw_of(small_plant(r, col[h], hash3(g->seed + 61, x, 0, z) % 10000));
            }
        }
}

/* ---- trees: at most one in each 6 x 6 cell of columns ---- */

#define SITE_LOG 6

typedef struct {
    int kind, x, z, y;           /* first corner and floor height */
    int wx, wz, high;            /* size; how high it reaches above the floor */
    int region;
} Site;

static int site_of(uint32_t seed, int rx, int rz, Site *s);

/* Area (rx, rz)'s building above ground, if it has one. Asked about one area after another (or a
 * few in turn), so the last ones' are kept. */
static int site_in(uint32_t seed, int rx, int rz, Site *s)
{
    static struct { uint32_t seed; unsigned age; int known, rx, rz, has; Site s; } last[4];
    __typeof__(&last[0]) e = &last[(rx & 1) | (rz & 1) << 1];
    if (!e->known || e->rx != rx || e->rz != rz || e->seed != seed || e->age != village_age)
        e->has = site_of(seed, rx, rz, &e->s) && e->s.kind != SITE_VAULT, e->known = 1, e->rx = rx, e->rz = rz,
        e->seed = seed, e->age = village_age;
    *s = e->s;
    return e->has;
}

/* Whether (x, z) is on or next to the plot of a building above ground (trees keep off it).
 */
static int near_site(uint32_t seed, int x, int z, int margin)
{
    Site s;
    return site_in(seed, x >> SITE_LOG, z >> SITE_LOG, &s) && x >= s.x - margin && x < s.x + s.wx + margin && z >= s.z - margin &&
           z < s.z + s.wz + margin;
}

#define TREE_CELL 6
#define TREE_REACH 3             /* leaves (and fallen logs) reach this far from the trunk (2 before the lush land) */
enum { T_BROAD = 1, T_PINE, T_STUMP, T_SAVANNA, T_RAIN, T_PALE, T_AUTUMN, T_FALLEN,
       T_BLOSSOM, T_DARK, T_TOAD, T_SPIRE,
       /* the lush land's own */
       T_BIRCH, T_OAK, T_SPRUCE, T_ACACIA, T_GROVE, T_JUNGLE };

/* The lush land's trees: the older kinds' places taken by fuller ones. */
static int lush_tree(int kind, uint32_t h)
{
    switch (kind) {
    case T_BROAD: return (h >> 26) % 5 == 0 ? T_BIRCH : (h >> 26) % 5 == 1 ? T_OAK : T_BROAD;
    case T_PALE: return T_BIRCH;
    case T_PINE: return T_SPRUCE;
    case T_SAVANNA: return T_ACACIA;
    case T_DARK: return T_GROVE;
    case T_RAIN: return (h >> 26) % 3 ? T_JUNGLE : T_RAIN;
    default: return kind;
    }
}

typedef struct {
    int x, z, g, kind, size;
} Tree;

static int tree_on(uint32_t seed, uint32_t h, int x, int z, Col c, Tree *t);

/* The number a tree cell's tree comes from, and where in the cell it would stand; 0: none
 * there even in a forest. */
static int tree_spot(uint32_t seed, int ccx, int ccz, uint32_t *q, int *x, int *z)
{
    const uint32_t h = *q = hash3(seed + 10, ccx, 0, ccz);
    *x = ccx * TREE_CELL + 1 + (int)(h % (TREE_CELL - 2));
    *z = ccz * TREE_CELL + 1 + (int)((h >> 8) % (TREE_CELL - 2));
    return (h >> 16) % 100 < 75;
}

static int tree_in_cell(uint32_t seed, int ccx, int ccz, Tree *t)
{
    uint32_t h;
    int x, z;
    return tree_spot(seed, ccx, ccz, &h, &x, &z) && tree_on(seed, h, x, z, column(seed, x, z), t);
}

/* ... the tree there, on the column c. */
static int tree_on(uint32_t seed, uint32_t h, int x, int z, Col c, Tree *t)
{
    const int roll = (int)((h >> 16) % 100);
    const int wet_ok = c.region == REGION_MARSH && c.h >= SEA_LEVEL - 1;  /* drowned trees */
    if ((c.h <= SEA_LEVEL + 1 && !wet_ok) || c.rock == BARE || c.h + 13 >= WORLD_H || c.h >= snow_line(c.region))
        return 0;
    const int forest = noise2(seed + 13, x, z, 6) > 2000;
    int chance, kind;
    switch (c.region) {
    case REGION_DRY:
        chance = 3, kind = T_STUMP;
        break;
    case REGION_COLD:
        chance = forest ? 75 : 8, kind = T_PINE;
        break;
    case REGION_MARSH:
        chance = 6, kind = T_BROAD;
        break;
    case REGION_SAVANNA:
        chance = 11, kind = T_SAVANNA;
        break;
    case REGION_RAINFOREST:
        chance = 74, kind = T_RAIN;
        break;
    case REGION_AUTUMN:
        chance = forest ? 62 : 14, kind = (h >> 28) == 0 ? T_FALLEN : T_AUTUMN;
        break;
    case REGION_PALE_WOODS:
        chance = forest ? 55 : 30, kind = T_PALE;
        break;
    case REGION_HIGHLANDS:
        chance = 3, kind = T_PINE;
        break;
    case REGION_CANYON:
        return 0;
    case REGION_COAST:
        chance = 7, kind = T_BROAD;
        break;
    case REGION_MEADOW:
        chance = 2, kind = T_BROAD;
        break;
    case REGION_DARK_WOODS:
        chance = 75, kind = (h >> 26) % 12 == 0 ? T_TOAD : T_DARK;
        break;
    case REGION_BLOSSOM:
        chance = forest ? 40 : 18, kind = T_BLOSSOM;
        break;
    case REGION_TOADSTOOL:
        chance = 16, kind = T_TOAD;
        break;
    case REGION_SPIRES:
        chance = 22, kind = T_SPIRE;
        break;
    default:
        chance = forest ? 75 : 8, kind = T_BROAD;
        break;
    }
    if (roll >= chance)
        return 0;
    const int lush = land_kind >= LAND_LUSH;
    if (lush)
        kind = lush_tree(kind, h);
    if (near_site(seed, x, z, lush ? 4 : 3))
        return 0;
    const Village *const v = village_at(seed, x, z);
    if (v && village_clear(v, x, z))
        return 0;
    if (!cave_roof(seed, x, z) && (cave_at(seed, x, c.h, z, c.h) || cave_at(seed, x, c.h - 1, z, c.h)))
        return 0;                                  /* a cave opened under it */
    t->x = x, t->z = z, t->g = c.h, t->kind = kind, t->size = (int)((h >> 24) % 3);
    return 1;
}

/* a rounded crown of leaves: layers from dy0 to dy1 round (x, top, z), radius 2 below
 * the top layer and 1 in it */
static void crown(Gen *g, int x, int top, int z, int dy0, uint8_t leaf)
{
    for (int dy = dy0; dy <= 1; dy++) {
        int r = dy <= -1 ? 2 : 1;
        for (int dx = -r; dx <= r; dx++)
            for (int dz = -r; dz <= r; dz++) {
                int corner = (dx == -r || dx == r) && (dz == -r || dz == r);
                if (corner && (r == 1 && dy == 1))
                    continue;                          /* rounded cap */
                if (corner && (hash3(g->seed + 12, x + dx, top + dy, z + dz) & 1))
                    continue;                          /* ragged corners */
                gset_air(g, x + dx, top + dy, z + dz, leaf);
            }
    }
}

/* Is there a leaf d (squared) from the trunk in a layer reaching r2? The outermost are ragged. */
static inline int leaf_at(uint32_t seed, int d, int r2, int x, int y, int z)
{
    return d <= r2 && !(d > 1 && d >= r2 - 1 && (hash3(seed + 18, x, y, z) & 3) == 0);
}

/* Round layers of leaves about (x, z), from the top down: r2[k] how far they reach there,
 * squared; the outermost ragged. */
static void leaves(Gen *g, int x, int top, int z, const int8_t *r2, int n, uint8_t leaf)
{
    for (int k = 0; k < n; k++)
        for (int dx = -3; dx <= 3; dx++)
            for (int dz = -3; dz <= 3; dz++)
                if (leaf_at(g->seed, dx * dx + dz * dz, r2[k], x + dx, top - k, z + dz))
                    gset_air(g, x + dx, top - k, z + dz, leaf);
}
/* the lush trees' layers from the top down (far_crown uses them too) */
static const int8_t OAK_R2[] = {2, 5, 10, 10, 5}, JUNGLE_R2[] = {2, 8, 10, 5}, SPRUCE_R2[] = {0, 1, 2, 1, 4, 2, 5, 2, 10, 4, 10};
#define N_OF(a) ((int)(sizeof(a) / sizeof(a)[0]))
static inline int oak_top(int size) { return 7 + size; }
static inline int jungle_top(int size) { return 9 + 2 * size; }
static inline int spruce_top(int size) { return 8 + 2 * size; }
/* the way an acacia leans */
static inline void lean(int x, int z, int *dx, int *dz)
{
    const int k = (x * 7 + z * 3) & 3;
    *dx = k == 0 ? 1 : k == 1 ? -1 : 0, *dz = k == 2 ? 1 : k == 3 ? -1 : 0;
}

static void trunk(Gen *g, int x, int z, int from, int to, uint8_t log)
{
    for (int y = from; y <= to; y++)
        gset(g, x, y, z, log);
}

static void build_tree(Gen *g, const Tree *t)
{
    const int x = t->x, z = t->z, ground = t->g;
    switch (t->kind) {
    case T_STUMP:
        trunk(g, x, z, ground + 1, ground + 1 + (t->size & 1), B_LOG);
        return;
    case T_FALLEN:                                     /* a log lying along x */
        for (int dx = 0; dx <= 2; dx++)
            gset_air(g, x + dx, ground + 1, z, B_LOG);
        return;
    case T_SAVANNA: {                                  /* a wide flat top on a bare trunk */
        const int top = ground + 4 + (t->size & 1);
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++) {
                if ((dx == -2 || dx == 2) && (dz == -2 || dz == 2))
                    continue;
                gset_air(g, x + dx, top, z + dz, B_SAVANNA_LEAVES);
                if (dx >= -1 && dx <= 1 && dz >= -1 && dz <= 1 && (dx || dz) &&
                    (hash3(g->seed + 14, x + dx, top, z + dz) & 1))
                    gset_air(g, x + dx, top + 1, z + dz, B_SAVANNA_LEAVES);
            }
        trunk(g, x, z, ground + 1, top - 1, B_SAVANNA_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_RAIN: {                                     /* tall, with a second, lower crown */
        const int top = ground + 7 + t->size;
        crown(g, x, top, z, -2, B_RAIN_LEAVES);
        for (int dx = -1; dx <= 1; dx++)
            for (int dz = -1; dz <= 1; dz++)
                gset_air(g, x + dx, top - 4, z + dz, B_RAIN_LEAVES);
        trunk(g, x, z, ground + 1, top, B_RAIN_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_PALE: {                                     /* a slim column of leaves */
        const int top = ground + 5 + t->size;
        for (int dy = -3; dy <= 1; dy++) {
            const int r = dy == 1 ? 0 : 1;
            for (int dx = -r; dx <= r; dx++)
                for (int dz = -r; dz <= r; dz++) {
                    if (r && dx && dz && (dy == -3 || dy == 0) &&
                        (hash3(g->seed + 16, x + dx, top + dy, z + dz) & 1))
                        continue;                      /* ragged corners top and bottom */
                    gset_air(g, x + dx, top + dy, z + dz, B_PALE_LEAVES);
                }
        }
        trunk(g, x, z, ground + 1, top, B_PALE_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_BLOSSOM:
    case T_DARK: {                                     /* wide and flat, three layers deep */
        const int blossom = t->kind == T_BLOSSOM, top = ground + 5 + (t->size & 1);
        const uint8_t leaf = blossom ? B_BLOSSOM_LEAVES : B_DARK_LEAVES;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -2; dx <= 2; dx++)
                for (int dz = -2; dz <= 2; dz++) {
                    const int edge = absi(dx) == 2 || absi(dz) == 2, corner = absi(dx) == 2 && absi(dz) == 2;
                    if ((dy == 1 && (blossom ? edge : corner)) ||
                        (corner && (hash3(g->seed + 17, x + dx, top + dy, z + dz) & 1)))
                        continue;
                    gset_air(g, x + dx, top + dy, z + dz, leaf);
                }
        trunk(g, x, z, ground + 1, top, blossom ? B_LOG : B_DARK_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_TOAD: {                                     /* a toadstool as big as a tree */
        const int top = ground + 5 + t->size;
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++) {
                const int edge = absi(dx) == 2 || absi(dz) == 2, corner = absi(dx) == 2 && absi(dz) == 2;
                gset_air(g, x + dx, top - edge, z + dz, corner ? B_AIR : B_TOAD_CAP);
                if (edge && !corner)
                    gset_air(g, x + dx, top - 2, z + dz, B_TOAD_CAP);
            }
        trunk(g, x, z, ground + 1, top - 1, B_TOAD_STEM);
        return;
    }
    case T_SPIRE: {                                    /* a needle of ice, thicker below */
        const int top = ground + 6 + 3 * t->size;
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++) {
                const int away = absi(dx) + absi(dz), high = top - away * (3 + t->size);
                for (int y = ground; y <= high; y++)
                    gset(g, x + dx, y, z + dz, B_PACKED_ICE);
            }
        return;
    }
    case T_BIRCH: {                                    /* slim and white, the crown well up */
        const int top = ground + 5 + t->size;
        crown(g, x, top, z, -2, B_PALE_LEAVES);
        trunk(g, x, z, ground + 1, top, B_PALE_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_OAK: {                                      /* an old broad tree */
        const int top = ground + oak_top(t->size);
        leaves(g, x, top, z, OAK_R2, N_OF(OAK_R2), B_LEAVES);
        trunk(g, x, z, ground + 1, top - 1, B_LOG);
        if (ground >= SEA_LEVEL)
            gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_JUNGLE: {                                   /* very tall, tufts of leaves on the way up */
        const int top = ground + jungle_top(t->size);
        leaves(g, x, top, z, JUNGLE_R2, N_OF(JUNGLE_R2), B_RAIN_LEAVES);
        for (int y = ground + 3; y < top - 4; y += 3) {
            const uint32_t q = hash3(g->seed + 19, x, y, z);
            gset_air(g, x + (q & 1 ? 1 : -1), y, z, B_RAIN_LEAVES), gset_air(g, x, y, z + (q & 2 ? 1 : -1), B_RAIN_LEAVES);
        }
        trunk(g, x, z, ground + 1, top - 1, B_RAIN_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_SPRUCE: {                                   /* a tall cone, wide and narrow by turns */
        const int top = ground + spruce_top(t->size), n = N_OF(SPRUCE_R2), most = top - ground - 2;
        leaves(g, x, top, z, SPRUCE_R2, n < most ? n : most, B_NEEDLES);
        trunk(g, x, z, ground + 1, top - 1, B_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_ACACIA: {                                   /* a leaning trunk under a flat top */
        const int top = ground + 5 + (t->size & 1);
        int dx, dz;
        lean(x, z, &dx, &dz);
        for (int a = -2; a <= 2; a++)
            for (int b = -2; b <= 2; b++) {
                if (absi(a) + absi(b) < 4)
                    gset_air(g, x + dx + a, top, z + dz + b, B_SAVANNA_LEAVES);
                if (absi(a) + absi(b) < 2)
                    gset_air(g, x + dx + a, top + 1, z + dz + b, B_SAVANNA_LEAVES);
            }
        trunk(g, x, z, ground + 1, ground + 3, B_SAVANNA_LOG);
        trunk(g, x + dx, z + dz, ground + 4, top, B_SAVANNA_LOG);
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_GROVE: {                                    /* a trunk two blocks thick, a wide roof of leaves */
        const int top = ground + 6 + (t->size & 1);
        for (int dx = -2; dx <= 3; dx++)
            for (int dz = -2; dz <= 3; dz++) {
                const int a = dx < 1 ? -dx : dx - 1, b = dz < 1 ? -dz : dz - 1;    /* 0 .. 2 out from the trunk */
                if (a + b < 4)
                    gset_air(g, x + dx, top - 1, z + dz, B_DARK_LEAVES), gset_air(g, x + dx, top, z + dz, B_DARK_LEAVES);
                if (a < 2 && b < 2 && a + b < 2)
                    gset_air(g, x + dx, top + 1, z + dz, B_DARK_LEAVES);
            }
        for (int k = 0; k < 4; k++) {
            const int tx = x + (k & 1), tz = z + (k >> 1);
            trunk(g, tx, tz, ground + 1 - (k > 0), top, B_DARK_LOG);
        }
        gset(g, x, ground, z, B_DIRT);
        return;
    }
    case T_BROAD:
    case T_AUTUMN: {
        const uint8_t leaf = t->kind == T_BROAD ? B_LEAVES
                             : hash3(g->seed + 15, x, 0, z) & 1 ? B_AMBER_LEAVES : B_RUST_LEAVES;
        const int top = ground + 4 + t->size;
        crown(g, x, top, z, -2, leaf);
        trunk(g, x, z, ground + 1, top, B_LOG);
        if (ground >= SEA_LEVEL)
            gset(g, x, ground, z, B_DIRT);
        return;
    }
    default:
        break;
    }
    gset(g, x, ground, z, B_DIRT);
    /* pine: a narrow cone of needles in tiers */
    const int top = ground + 6 + t->size;
    static const int8_t tier[] = {0, 1, 1, 2, 1, 2, 1};   /* radius from the tip down */
    for (unsigned k = 0; k < sizeof tier; k++) {
        const int y = top + 1 - (int)k, r = tier[k];
        if (y <= ground + 2)
            break;
        for (int dx = -r; dx <= r; dx++)
            for (int dz = -r; dz <= r; dz++)
                if (!(r == 2 && (dx == -2 || dx == 2) && (dz == -2 || dz == 2)) &&
                    !(r == 1 && k == 1 && dx && dz))
                    gset_air(g, x + dx, y, z + dz, B_NEEDLES);
    }
    trunk(g, x, z, ground + 1, top, B_LOG);
}

static void plant_trees(Gen *g)
{
    const int c0 = floordiv(g->x0 - TREE_REACH, TREE_CELL);
    const int c1 = floordiv(g->x0 + CHUNK - 1 + TREE_REACH, TREE_CELL);
    const int d0 = floordiv(g->z0 - TREE_REACH, TREE_CELL);
    const int d1 = floordiv(g->z0 + CHUNK - 1 + TREE_REACH, TREE_CELL);
    for (int a = c0; a <= c1; a++)                     /* always the same order */
        for (int b = d0; b <= d1; b++) {
            Tree t;
            if (tree_in_cell(g->seed, a, b, &t))
                build_tree(g, &t);
        }
}

/* ---- the land seen from far off (far.h) ---- */

#define FAR_S 8                  /* samples across a tile */

/* noise2 at the FAR_S x FAR_S samples of a tile: the first at x0, z0, then every step. Each
 * lattice row's blends along x are made once (as noise2_chunk). */
static void noise2_far(uint32_t seed, int x0, int z0, int step, int cl, int *o, int j0, int j1)
{
    const int mask = (1 << cl) - 1, cz0 = (z0 + j0 * step) >> cl;
    const int n = ((z0 + (j1 - 1) * step) >> cl) - cz0 + 2;        /* 9 at the most: 56 / 8 + 2 */
    int row[FAR_S + 2][FAR_S], part[FAR_S];
    uint8_t cell[FAR_S];                                          /* the lattice's column each lies past */
    for (int i = 0; i < FAR_S; i++) {
        const int x = x0 + i * step;
        part[i] = smooth((x & mask) << (15 - cl)), cell[i] = (uint8_t)((x >> cl) - (x0 >> cl));
    }
    const int wide = cell[FAR_S - 1] + 2;                         /* (a step is no wider than a cell) */
    for (int c = 0; c < n; c++) {
        int lat[FAR_S + 2], *const r = row[c];
        for (int a = 0; a < wide; a++)
            lat[a] = lattice(seed, (x0 >> cl) + a, 0, cz0 + c);
        if (wide == 2) {                                          /* all in one cell */
            const int a = lat[0], d = lat[1] - a;
            #pragma GCC unroll 8
            for (int i = 0; i < FAR_S; i++)
                r[i] = a + ((d * part[i]) >> 15);
        } else {
            #pragma GCC unroll 8
            for (int i = 0; i < FAR_S; i++) {
                const int *const l = lat + cell[i];
                r[i] = lerp(l[0], l[1], part[i]);
            }
        }
    }
    for (int j = j0; j < j1; j++) {
        const int z = z0 + j * step, c = (z >> cl) - cz0, f = smooth((z & mask) << (15 - cl));
        const int *const a = row[c], *const b = row[c + 1];
        #pragma GCC unroll 8
        for (int i = 0; i < FAR_S; i++)
            o[i * FIELDS] = lerp(a[i], b[i], f);
        o += FAR_S * FIELDS;
    }
}

/* Tree t's crown at dx, dz from its trunk, as build_tree makes it (but for the ragged
 * corners, left off): its highest and lowest block over the ground; 0 if none there. */
static int far_crown(uint32_t seed, const Tree *t, int dx, int dz, int *hi, int *lo, uint8_t *leaf)
{
    const int ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz, r = ax > az ? ax : az;
    const int corner = ax == az && r > 0;
    switch (t->kind) {
    case T_SAVANNA:
        *hi = *lo = 4 + (t->size & 1), *leaf = B_SAVANNA_LEAVES;
        return r <= 2 && !(corner && r == 2);
    case T_PALE:
        *hi = 5 + t->size + (r == 0), *lo = 2 + t->size, *leaf = B_PALE_LEAVES;
        return r <= 1;
    case T_PINE:
        *hi = 6 + t->size + (r == 0 ? 1 : r == 1 ? 0 : -2), *leaf = B_NEEDLES;
        *lo = t->size + (r == 2 ? 2 : 1);
        *lo = *lo < 3 ? 3 : *lo;
        return r <= 2 && !(corner && r == 2);
    case T_BROAD:
    case T_AUTUMN:
    case T_RAIN: {
        const int top = t->kind == T_RAIN ? 7 + t->size : 4 + t->size;
        *hi = top + (r == 2 ? -1 : corner ? 0 : 1), *lo = top - 2;
        *leaf = t->kind == T_BROAD ? B_LEAVES : t->kind == T_RAIN ? B_RAIN_LEAVES
                : hash3(seed + 15, t->x, 0, t->z) & 1 ? B_AMBER_LEAVES : B_RUST_LEAVES;
        return r <= 2 && !(corner && r == 2);
    }
    case T_BLOSSOM:
    case T_DARK:
        *hi = 5 + (t->size & 1) + (r < 2 || (t->kind == T_DARK && !corner)), *lo = 4 + (t->size & 1);
        *leaf = t->kind == T_DARK ? B_DARK_LEAVES : B_BLOSSOM_LEAVES;
        return r <= 2 && !(corner && r == 2);
    case T_TOAD:
        *hi = 5 + t->size - (r == 2), *lo = r == 2 ? 3 + t->size : *hi, *leaf = B_TOAD_CAP;
        return r <= 2 && !(corner && r == 2);
    case T_SPIRE:
        *hi = 6 + 3 * t->size - (ax + az) * (3 + t->size), *lo = 1, *leaf = B_PACKED_ICE;
        return *hi > 0;
    case T_BIRCH:
        *hi = 5 + t->size + (r == 2 ? -1 : corner ? 0 : 1), *lo = 3 + t->size, *leaf = B_PALE_LEAVES;
        return r <= 2 && !(corner && r == 2);
    case T_OAK:
    case T_JUNGLE:
    case T_SPRUCE: {
        const int8_t *const r2 = t->kind == T_OAK ? OAK_R2 : t->kind == T_JUNGLE ? JUNGLE_R2 : SPRUCE_R2;
        const int top = t->kind == T_OAK ? oak_top(t->size) : t->kind == T_JUNGLE ? jungle_top(t->size) : spruce_top(t->size);
        int n = t->kind == T_OAK ? N_OF(OAK_R2) : t->kind == T_JUNGLE ? N_OF(JUNGLE_R2) : N_OF(SPRUCE_R2), k = 0;
        if (t->kind == T_SPRUCE && n > top - 2)
            n = top - 2;
        while (k < n && !leaf_at(seed, dx * dx + dz * dz, r2[k], t->x + dx, t->g + top - k, t->z + dz))
            k++;
        *hi = top - k, *lo = top - n + 1, *leaf = t->kind == T_OAK ? B_LEAVES : t->kind == T_JUNGLE ? B_RAIN_LEAVES : B_NEEDLES;
        return k < n;
    }
    case T_ACACIA: {
        int lx, lz;
        lean(t->x, t->z, &lx, &lz);
        const int d = absi(dx - lx) + absi(dz - lz);
        *lo = 5 + (t->size & 1), *hi = *lo + (d < 2), *leaf = B_SAVANNA_LEAVES;
        return absi(dx - lx) <= 2 && absi(dz - lz) <= 2 && d < 4;
    }
    case T_GROVE: {
        const int a = dx < 1 ? -dx : dx - 1, b = dz < 1 ? -dz : dz - 1;
        *lo = 5 + (t->size & 1), *hi = *lo + 1 + (a + b < 2), *leaf = B_DARK_LEAVES;
        return a <= 2 && b <= 2 && a + b < 4;
    }
    default:
        return 0;
    }
}

/* The lush land's buildings from far off: how high column (dx, dz) of s stands over its floor
 * and with what on top; 0 nothing. */
static int far_site(const Site *s, int dx, int dz, uint8_t *top)
{
    const int ex = dx < s->wx - 1 - dx ? dx : s->wx - 1 - dx, ez = dz < s->wz - 1 - dz ? dz : s->wz - 1 - dz;
    const int d = ex < ez ? ex : ez;                   /* in from the edge */
    switch (s->kind) {
    case SITE_PYRAMID: *top = B_SANDSTONE; return dz < 3 && ex < 3 ? 8 : 1 + d;
    case SITE_TEMPLE: *top = B_MOSSY_BRICKS; return d >= 2 ? 9 : 5;
    case SITE_SNOW_HUT: *top = B_PACKED_SNOW; return ex + ez < 2 ? 0 : d == 0 ? 2 : 4;
    case SITE_OUTPOST: *top = B_DARK_PLANKS; return 14 + (d < 3 ? d : 3);
    case SITE_TOWER: *top = B_BRICKS; return 12;
    case SITE_CABIN: *top = B_PLANKS; return 5 + d;
    case SITE_MANSION: *top = B_DARK_PLANKS; return 19 + (d > 8 ? 4 : d / 2);
    case SITE_LIGHTHOUSE: *top = B_CLAY_TILES; return ex + ez ? 14 : 0;
    default: return 0;
    }
}

int worldgen_far_tile(uint32_t seed, int tx, int tz, int log, uint32_t *cell, int stride)
{
    return worldgen_far_rows(seed, tx, tz, log, cell, stride, 0, FAR_S);
}

int worldgen_far_rows(uint32_t seed, int tx, int tz, int log, uint32_t *cell, int stride, int j0, int j1)
{
    const int step = 1 << log, x0 = tx * FAR_S * step, z0 = tz * FAR_S * step, mid = step / 2;
    const int n = grids();
    const Grid *const gr = grid();
    int f[FAR_S][FAR_S][FIELDS], high = 1;
    Col col[FAR_S][FAR_S];
    for (int i = 0; i < n; i++)
        noise2_far(seed + gr[i].add, x0 + mid, z0 + mid, step, gr[i].cl, &f[j0][0][i], j0, j1);
    const Village *const vil = village_at(seed, x0, z0);       /* (a tile is in one area) */
    for (int j = j0; j < j1; j++)
        for (int i = 0; i < FAR_S; i++) {
            const int *const v = f[j][i];
            Col c = land_mix(v);
            if (vil)
                c.h = village_ground(vil, x0 + mid + i * step, z0 + mid + j * step, c.h);
            col[j][i] = c;
            const int sea = c.h < SEA_LEVEL, y = sea ? SEA_LEVEL : c.h;
            int b = !sea ? land_top(c, v[G_FL4])
                         : ground_of(c.region) == REGION_COLD ? B_ICE : B_WATER;
            int up = 0, on = 0;
            if (vil)                            /* its paths, and its houses as solid roofs */
                up = village_far(vil, x0 + mid + i * step, z0 + mid + j * step, &b, &on);
            const uint32_t o = FAR_CELL(b, y);
            cell[j * stride + i] = up ? FAR_CROWNED(o, up, 1, on < B_FAR ? on : B_SLATE, 0) : o;
            high = y + up + 1 > high ? y + up + 1 : high;
        }
    if (land_kind >= LAND_LUSH && !vil) {
        /* (a tile is in one area, or, the coarsest, has the whole of one) */
        Site s;
        if (site_in(seed, x0 >> SITE_LOG, z0 >> SITE_LOG, &s))
            for (int j = j0; j < j1; j++)
                for (int i = 0; i < FAR_S; i++) {
                    const int dx = x0 + mid + i * step - s.x, dz = z0 + mid + j * step - s.z;
                    uint8_t top;
                    if ((unsigned)dx >= (unsigned)s.wx || (unsigned)dz >= (unsigned)s.wz)
                        continue;
                    uint32_t *o = &cell[j * stride + i];
                    const int up = s.y + far_site(&s, dx, dz, &top) - FAR_Y(*o);
                    if (up <= s.y - FAR_Y(*o) || up <= FAR_HI(*o))
                        continue;
                    *o = FAR_CROWNED(*o, up, 1, top, 0);
                    high = FAR_Y(*o) + up + 1 > high ? FAR_Y(*o) + up + 1 : high;
                }
    }
    /* the trees, each where the world has it: its crown over the samples under it */
    const int size = FAR_S * step;
    const int a0 = floordiv(x0 - TREE_REACH, TREE_CELL), a1 = floordiv(x0 + size - 1 + TREE_REACH, TREE_CELL);
    const int b0 = floordiv(z0 + j0 * step - TREE_REACH, TREE_CELL), b1 = floordiv(z0 + j1 * step - 1 + TREE_REACH, TREE_CELL);
    for (int a = a0; a <= a1; a++)
        for (int b = b0; b <= b1; b++) {
            Tree t;
            if (step >= 4) {
                /* far off: the ground of the nearest sample, two blocks away at the most, will
                 * do, and a tree between samples doesn't show (working out the land under every
                 * tree took ten times as long as all the rest) */
                uint32_t h;
                int x, z;
                if (!tree_spot(seed, a, b, &h, &x, &z))
                    continue;
                const int i = clampi((x - x0) >> log, 0, FAR_S - 1), j = clampi((z - z0) >> log, j0, j1 - 1);
                if (abs(x0 + mid + i * step - x) > 2 || abs(z0 + mid + j * step - z) > 2 ||
                    !tree_on(seed, h, x, z, col[j][i], &t))
                    continue;
            } else if (!tree_in_cell(seed, a, b, &t)) {
                continue;
            }
            /* the samples within TREE_REACH of it */
            const int from_i = (t.x - TREE_REACH - x0 - mid + step - 1) >> log, to_i = (t.x + TREE_REACH - x0 - mid) >> log;
            const int from_j = (t.z - TREE_REACH - z0 - mid + step - 1) >> log, to_j = (t.z + TREE_REACH - z0 - mid) >> log;
            for (int j = from_j > j0 ? from_j : j0; j < j1 && j <= to_j; j++) {
                const int dz = z0 + mid + j * step - t.z;
                for (int i = from_i > 0 ? from_i : 0; i < FAR_S && i <= to_i; i++) {
                    const int dx = x0 + mid + i * step - t.x;
                    int hi, lo;
                    uint8_t leaf;
                    if (!far_crown(seed, &t, dx, dz, &hi, &lo, &leaf))
                        continue;
                    uint32_t *o = &cell[j * stride + i];
                    const int y = FAR_Y(*o), up = t.g + hi - y;
                    if (up <= FAR_HI(*o))
                        continue;                      /* under a higher tree's, or the hill */
                    const int low = t.g + lo - y;
                    /* the trunk stands somewhere in this cell (one block wide, so a sample
                     * seldom hits it: without this far trees float) */
                    const int trunk = t.x >> log == (x0 >> log) + i && t.z >> log == (z0 >> log) + j;
                    *o = FAR_CROWNED(*o, up, low < 1 ? 1 : low, leaf, trunk);
                    high = y + up + 1 > high ? y + up + 1 : high;
                }
            }
        }
    return high;
}

/* ---- buildings: at most one in each 64 x 64 area, wholly inside it ---- */


/* The lush land's choice: some of the older kinds give way to its own. */
static int lush_site(int kind, int region, uint32_t q)
{
    const int k = (int)(q % 20);
    if (k == 19)
        return SITE_BROKEN_GATE;
    if (land_kind >= LAND_TRIALS && k >= 14 && k < 18 && (region == REGION_COLD || region == REGION_RAINFOREST || region == REGION_AUTUMN))
        return SITE_BURIED;
    switch (region) {
    case REGION_DRY: return k < 10 ? SITE_PYRAMID : kind;
    case REGION_RAINFOREST: return k < 12 ? SITE_TEMPLE : kind;
    case REGION_COLD: case REGION_SPIRES: return k < 10 ? SITE_SNOW_HUT : kind;
    case REGION_CANYON: case REGION_COAST: case REGION_HIGHLANDS: return kind;
    default: return k < 4 ? SITE_OUTPOST : kind;
    }
}

#include "mansion_gen.h"

static int site_of(uint32_t seed, int rx, int rz, Site *s)
{
    const Manor *const manor = manor_in_area(seed, rx, rz);
    if (manor) {
        *s = (Site){.kind = SITE_MANSION, .x = manor->m.x, .z = manor->m.z, .y = manor->m.y, .wx = MANSION_WIDE, .wz = MANSION_DEEP, .high = MANSION_HIGH,
                    .region = REGION_DARK_WOODS};
        return 1;
    }
    const int lush = land_kind >= LAND_LUSH;
    uint32_t q = hash3(seed + 300, rx, 0, rz);
    if (q % 100 >= 50 || village_in_area(seed, rx, rz))
        return 0;
    s->x = rx * (1 << SITE_LOG) + 8 + (int)((q >> 8) % 40);
    s->z = rz * (1 << SITE_LOG) + 8 + (int)((q >> 16) % 40);
    Col c = column(seed, s->x + 4, s->z + 4);
    s->region = c.region;
    const int pick = (int)((q >> 24) % 10);
    if (pick < 2) {
        s->kind = SITE_VAULT, s->wx = 9, s->wz = 7, s->high = 5;
        s->y = 4 + (int)((q >> 28) % 6);
        return c.h > s->y + 10;
    }
    if (c.region == REGION_MARSH && c.h >= SEA_LEVEL - 3 && c.h < SNOW_LINE - 2) {
        s->kind = SITE_STILT_HUT;                  /* floor on stilts over the wet */
        s->y = (c.h > SEA_LEVEL ? c.h : SEA_LEVEL) + 3;
    } else if (lush && c.region == REGION_COAST && c.h <= SEA_LEVEL + 1 && c.h >= SEA_LEVEL - 6) {
        s->kind = SITE_WRECK;                      /* run aground in the shallows */
        s->y = c.h > SEA_LEVEL - 4 ? c.h : SEA_LEVEL - 4;
    } else {
        if (c.h <= SEA_LEVEL + 1 || c.h >= SNOW_LINE - 2)
            return 0;
        s->y = c.h;
        switch (c.region) {
        case REGION_DRY: s->kind = pick < 6 ? SITE_RUINS : SITE_SHRINE; break;
        case REGION_COLD: s->kind = pick < 6 ? SITE_CABIN : SITE_TOWER; break;
        case REGION_SAVANNA: s->kind = pick < 7 ? SITE_CLAY_HUT : SITE_WELL; break;
        case REGION_RAINFOREST: s->kind = SITE_PILLARS; break;
        case REGION_AUTUMN: s->kind = pick < 6 ? SITE_WOODSHED : SITE_CABIN; break;
        case REGION_PALE_WOODS: s->kind = pick < 7 ? SITE_HENGE : SITE_CABIN; break;
        case REGION_HIGHLANDS: s->kind = pick < 7 ? SITE_BOTHY : SITE_TOWER; break;
        case REGION_CANYON: s->kind = pick < 7 ? SITE_DWELLING : SITE_SHRINE; break;
        case REGION_COAST: s->kind = SITE_LIGHTHOUSE; break;
        default:
            s->kind = pick < 4 ? SITE_TOWER : pick < 6 ? SITE_RUINS : pick < 8 ? SITE_CABIN
                                                                               : SITE_WELL;
            break;
        }
        if (lush)
            s->kind = lush_site(s->kind, c.region, hash3(seed + 301, rx, 0, rz));
    }
    static const int8_t size[SITE_KINDS][3] = {
        {0, 0, 0},  {5, 5, 12}, {11, 9, 5}, {7, 7, 8}, {3, 3, 4}, {9, 9, 10}, {9, 7, 5},
        {5, 5, 5},  {9, 7, 8},  {5, 5, 15}, {5, 5, 6}, {9, 9, 6}, {5, 4, 4},  {9, 9, 4},
        {5, 5, 7},  {15, 15, 12}, {11, 13, 11}, {7, 7, 5}, {9, 9, 18}, {5, 15, 9}, {7, 7, 7}, {15, 15, 2}, {MANSION_WIDE, MANSION_DEEP, MANSION_HIGH}};
    if (s->kind == SITE_PYRAMID || s->kind == SITE_TEMPLE) {
        /* a wide one: on level enough ground, or the smaller kind */
        int least = WORLD_H, most = 0;
        for (int k = 0; k < 5; k++) {
            const int h = column(seed, s->x + (k == 4 ? 7 : k & 1 ? 14 : 0), s->z + (k == 4 ? 7 : k & 2 ? 14 : 0)).h;
            least = h < least ? h : least, most = h > most ? h : most;
        }
        if (most - least > 6 || least <= SEA_LEVEL)
            s->kind = s->kind == SITE_PYRAMID ? SITE_RUINS : SITE_PILLARS;
        else
            s->y = (least + most + 1) / 2;
    }
    s->wx = size[s->kind][0], s->wz = size[s->kind][1], s->high = size[s->kind][2];
    return s->y + s->high < WORLD_H - 1;
}

const char *worldgen_site_name(int kind)
{
    static const char *const names[SITE_KINDS] = {
        "", "tower", "ruins", "cabin", "well", "shrine", "vault", "stilt hut", "dwelling",
        "lighthouse", "clay hut", "pillars", "woodshed", "henge", "bothy",
        "pyramid", "jungle temple", "snow hut", "outpost", "wreck", "broken gate", "buried village", "mansion"};
    return (unsigned)kind < SITE_KINDS ? names[kind] : "?";
}

int worldgen_site(uint32_t seed, int rx, int rz, int *kind, int *x, int *y, int *z)
{
    Site s;
    if (!site_of(seed, rx, rz, &s))
        return 0;
    *kind = s.kind, *x = s.x, *y = s.y, *z = s.z;
    return 1;
}

static uint8_t brick(const Gen *g, int x, int y, int z)
{
    return hash3(g->seed + 302, x, y, z) % 4 ? B_BRICKS : B_MOSSY_BRICKS;
}

/* Level the ground for a building: a floor at s->y, foundations below it down to the
 * ground, and nothing above it (trees and hills are cut away). */
static void site_ground_of(Gen *g, const Site *s, uint8_t floor, uint8_t under)
{
    for (int x = s->x; x < s->x + s->wx; x++)
        for (int z = s->z; z < s->z + s->wz; z++) {
            if (!in_chunk(g, x, z))
                continue;
            for (int y = g->h[x - g->x0][z - g->z0] + 1; y < s->y; y++)
                gset(g, x, y, z, under);
            gset(g, x, s->y, z, floor);
            for (int y = s->y + 1; y <= s->y + s->high; y++)
                gset(g, x, y, z, B_AIR);
        }
}

static void site_ground(Gen *g, const Site *s, uint8_t floor) { site_ground_of(g, s, floor, B_COBBLE); }

static void build_tower(Gen *g, const Site *s)
{
    site_ground(g, s, B_COBBLE);
    static const int8_t ring[8][2] = {{1, 1}, {2, 1}, {3, 1}, {3, 2}, {3, 3}, {2, 3}, {1, 3}, {1, 2}};
    const int y0 = s->y;
    for (int dx = 0; dx < 5; dx++)
        for (int dz = 0; dz < 5; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int edge = dx == 0 || dx == 4 || dz == 0 || dz == 4;
            if (edge) {
                for (int y = y0 + 1; y <= y0 + 10; y++)
                    gset(g, x, y, z, brick(g, x, y, z));
                if ((dx + dz) % 2 == 0)
                    gset(g, x, y0 + 12, z, brick(g, x, y0 + 12, z));   /* battlements */
            }
            gset(g, x, y0 + 11, z, B_PLANKS);                         /* lookout floor */
        }
    for (int y = y0 + 1; y <= y0 + 2; y++)
        gset(g, s->x + 2, y, s->z, B_AIR);                            /* door */
    gset(g, s->x + 2, y0 + 6, s->z + 4, B_AIR);                       /* windows */
    gset(g, s->x, y0 + 6, s->z + 2, B_AIR);
    gset(g, s->x + 4, y0 + 6, s->z + 2, B_AIR);
    for (int y = y0 + 1; y <= y0 + 10; y++)
        gset(g, s->x + 2, y, s->z + 2, B_LOG);                        /* middle post */
    /* steps winding up round the post, one block a step, from beside the door */
    for (int k = 0; k < 10; k++) {
        const int8_t *c = ring[(1 + k) % 8];
        gset(g, s->x + c[0], y0 + 1 + k, s->z + c[1], B_PLANKS);
    }
    for (int k = 8; k < 10; k++) {                                    /* the way out on top */
        const int8_t *c = ring[(1 + k) % 8];
        gset(g, s->x + c[0], y0 + 11, s->z + c[1], B_AIR);
    }
}

static void build_ruins(Gen *g, const Site *s)
{
    const int dry = s->region == REGION_DRY;
    site_ground(g, s, dry ? B_SANDSTONE : B_COBBLE);
    for (int dx = 0; dx < s->wx; dx++)
        for (int dz = 0; dz < s->wz; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int edge = dx == 0 || dx == s->wx - 1 || dz == 0 || dz == s->wz - 1;
            const int pillar = (dx == 3 || dx == s->wx - 4) && dz == s->wz / 2;
            if (!edge && !pillar)
                continue;
            int hw = (int)(hash3(g->seed + 303, x, 0, z) % 5);   /* worn down: 0 to 4 */
            if (pillar)
                hw = 2 + hw % 3;
            for (int y = s->y + 1; y <= s->y + hw; y++)
                gset(g, x, y, z, dry ? B_SANDSTONE : brick(g, x, y, z));
        }
}

static void build_cabin(Gen *g, const Site *s)
{
    site_ground(g, s, B_PLANKS);
    const int y0 = s->y;
    for (int dx = 0; dx < 7; dx++)
        for (int dz = 0; dz < 7; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int ex = dx == 0 || dx == 6, ez = dz == 0 || dz == 6;
            if (ex || ez)
                for (int y = y0 + 1; y <= y0 + 4; y++)
                    gset(g, x, y, z, ex && ez ? B_LOG : B_PLANKS);
            for (int k = 0; k < 4; k++)                          /* stepped roof */
                if (dx >= k && dx <= 6 - k && dz >= k && dz <= 6 - k)
                    gset(g, x, y0 + 5 + k, z, k == 0 && (ex || ez) ? B_LOG : B_PLANKS);
        }
    for (int y = y0 + 1; y <= y0 + 2; y++)
        gset(g, s->x + 3, y, s->z, B_AIR);                       /* door */
    gset(g, s->x, y0 + 2, s->z + 3, B_AIR);                      /* windows */
    gset(g, s->x + 6, y0 + 2, s->z + 3, B_AIR);
    gset(g, s->x + 3, y0 + 2, s->z + 6, B_AIR);
    gset(g, s->x + 1, y0 + 1, s->z + 5, B_CHEST);
}

static void build_well(Gen *g, const Site *s)
{
    site_ground(g, s, B_COBBLE);
    const int y0 = s->y;
    for (int dx = 0; dx < 3; dx++)
        for (int dz = 0; dz < 3; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            if (dx == 1 && dz == 1) {
                for (int y = y0 - 3; y <= y0; y++)
                    gset(g, x, y, z, B_WATER);
            } else {
                gset(g, x, y0 + 1, z, B_COBBLE);
            }
            gset(g, x, y0 + 4, z, B_PLANKS);                     /* little roof */
        }
    for (int y = y0 + 2; y <= y0 + 3; y++) {
        gset(g, s->x, y, s->z + 1, B_LOG);
        gset(g, s->x + 2, y, s->z + 1, B_LOG);
    }
}

static void build_shrine(Gen *g, const Site *s)
{
    site_ground(g, s, B_SANDSTONE);
    const int y0 = s->y;
    for (int dx = 0; dx < 9; dx++)
        for (int dz = 0; dz < 9; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int d = dx < dz ? (dx < 8 - dz ? dx : 8 - dz) : (dz < 8 - dx ? dz : 8 - dx);
            for (int k = 1; k <= 2; k++)                          /* two steps up */
                if (d >= k)
                    gset(g, x, y0 + k, z, B_SANDSTONE);
            if ((dx == 0 || dx == 8) && (dz == 0 || dz == 8))
                for (int y = y0 + 1; y <= y0 + 4; y++)            /* corner posts */
                    gset(g, x, y, z, B_SANDSTONE);
        }
    for (int y = y0 + 3; y <= y0 + 9; y++)                       /* the needle */
        gset(g, s->x + 4, y, s->z + 4, B_SANDSTONE);
    gset(g, s->x + 4, y0 + 10, s->z + 4, B_AMBER_ORE);
}

static void build_vault(Gen *g, const Site *s)
{
    const int y0 = s->y;
    for (int dx = 0; dx < s->wx; dx++)
        for (int dz = 0; dz < s->wz; dz++)
            for (int y = y0; y <= y0 + s->high; y++) {
                const int x = s->x + dx, z = s->z + dz;
                const int wall = dx == 0 || dx == s->wx - 1 || dz == 0 || dz == s->wz - 1 ||
                                 y == y0 || y == y0 + s->high;
                uint8_t b = B_AIR;
                if (wall) {
                    uint32_t r = hash3(g->seed + 304, x, y, z);
                    b = r % 11 == 0 ? (y0 < 8 ? B_CRYSTAL_ORE : B_AMBER_ORE)
                        : y == y0 ? B_COBBLE : brick(g, x, y, z);
                }
                gset(g, x, y, z, b);
            }
    gset(g, s->x + s->wx / 2, y0 + 1, s->z + s->wz - 2, B_CHEST);
}

/* A marsh hut on log stilts: no foundations, so the water and reeds run under it. */
static void build_stilt_hut(Gen *g, const Site *s)
{
    const int y0 = s->y;
    for (int dx = 0; dx < 5; dx++)
        for (int dz = 0; dz < 5; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int ex = dx == 0 || dx == 4, ez = dz == 0 || dz == 4;
            if (!in_chunk(g, x, z))
                continue;
            for (int y = y0 + 1; y <= y0 + s->high; y++)
                gset(g, x, y, z, B_AIR);
            if (ex && ez)                          /* stilts down into the mud */
                for (int y = g->h[x - g->x0][z - g->z0] + 1; y < y0; y++)
                    gset(g, x, y, z, B_LOG);
            gset(g, x, y0, z, B_PLANKS);
            if (ex || ez)
                for (int y = y0 + 1; y <= y0 + 2; y++)
                    gset(g, x, y, z, ex && ez ? B_LOG : B_PLANKS);
            gset(g, x, y0 + 3, z, B_HAY);          /* a thatch */
            if (!ex && !ez)
                gset(g, x, y0 + 4, z, B_HAY);
        }
    for (int y = y0 + 1; y <= y0 + 2; y++)
        gset(g, s->x + 2, y, s->z, B_AIR);         /* door */
    gset(g, s->x + 4, y0 + 2, s->z + 2, B_AIR);    /* window */
    gset(g, s->x + 3, y0 + 1, s->z + 3, B_CHEST);
    for (int dx = 1; dx <= 3; dx++)                /* a little landing by the door */
        gset(g, s->x + dx, y0, s->z - 1, B_PLANKS);
}

/* Rooms in the canyon: a block of cream rock with a smaller room set back on its roof. */
static void build_dwelling(Gen *g, const Site *s)
{
    site_ground(g, s, B_RED_ROCK);
    const int y0 = s->y;
    for (int dx = 0; dx < 9; dx++)
        for (int dz = 0; dz < 7; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int edge = dx == 0 || dx == 8 || dz == 0 || dz == 6;
            if (edge)
                for (int y = y0 + 1; y <= y0 + 3; y++)
                    gset(g, x, y, z, B_CREAM_ROCK);
            gset(g, x, y0 + 4, z, B_OCHRE_ROCK);          /* the lower roof */
            if (dx >= 4 && dz >= 2) {                      /* the upper room */
                const int up = dx == 4 || dx == 8 || dz == 2 || dz == 6;
                if (up)
                    for (int y = y0 + 5; y <= y0 + 6; y++)
                        gset(g, x, y, z, B_CREAM_ROCK);
                gset(g, x, y0 + 7, z, B_RED_ROCK);
            }
            if (dx == 3 && dz == 3)                        /* a hole up to the roof */
                gset(g, x, y0 + 4, z, B_AIR);
        }
    for (int y = y0 + 1; y <= y0 + 2; y++) {
        gset(g, s->x + 2, y, s->z, B_AIR);                 /* doors */
        gset(g, s->x + 6, y, s->z, B_AIR);
    }
    gset(g, s->x + 4, y0 + 5, s->z + 4, B_AIR);           /* the upper room's door */
    gset(g, s->x + 4, y0 + 6, s->z + 4, B_AIR);
    gset(g, s->x, y0 + 2, s->z + 3, B_AIR);               /* windows */
    gset(g, s->x + 8, y0 + 6, s->z + 4, B_AIR);
    gset(g, s->x + 3, y0 + 1, s->z + 3, B_PLANKS);         /* a step up to the hole */
    gset(g, s->x + 1, y0 + 1, s->z + 5, B_CHEST);
    gset(g, s->x + 7, y0 + 5, s->z + 5, B_LANTERN);
}

/* A lighthouse: banded walls, a lantern room of glass, a tiled cap. */
static void build_lighthouse(Gen *g, const Site *s)
{
    site_ground(g, s, B_COBBLE);
    const int y0 = s->y;
    for (int dx = 0; dx < 5; dx++)
        for (int dz = 0; dz < 5; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int corner = (dx == 0 || dx == 4) && (dz == 0 || dz == 4);
            const int edge = dx == 0 || dx == 4 || dz == 0 || dz == 4;
            if (corner)
                continue;
            if (edge)
                for (int y = y0 + 1; y <= y0 + 10; y++)
                    gset(g, x, y, z, (y - y0 - 1) / 2 % 2 ? B_RED_ROCK : B_CHALK);
            gset(g, x, y0 + 11, z, B_CHALK);                         /* lantern room floor */
            if (edge)
                gset(g, x, y0 + 12, z, B_GLASS), gset(g, x, y0 + 13, z, B_GLASS);
            gset(g, x, y0 + 14, z, B_CLAY_TILES);
            if (dx >= 1 && dx <= 3 && dz >= 1 && dz <= 3)
                gset(g, x, y0 + 15, z, B_CLAY_TILES);
        }
    gset(g, s->x + 2, y0 + 12, s->z + 2, B_LANTERN);
    gset(g, s->x + 2, y0 + 13, s->z + 2, B_LANTERN);
    for (int y = y0 + 1; y <= y0 + 2; y++)
        gset(g, s->x + 2, y, s->z, B_AIR);                           /* door */
    gset(g, s->x + 4, y0 + 6, s->z + 2, B_GLASS);                    /* windows */
    gset(g, s->x, y0 + 8, s->z + 2, B_GLASS);
}

/* A round-ish savanna hut of clay under a stepped roof of dry grass. */
static void build_clay_hut(Gen *g, const Site *s)
{
    site_ground(g, s, B_DIRT);
    const int y0 = s->y;
    for (int dx = 0; dx < 5; dx++)
        for (int dz = 0; dz < 5; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int corner = (dx == 0 || dx == 4) && (dz == 0 || dz == 4);
            const int edge = dx == 0 || dx == 4 || dz == 0 || dz == 4;
            if (edge && !corner)
                for (int y = y0 + 1; y <= y0 + 3; y++)
                    gset(g, x, y, z, B_CLAY);
            if (corner)
                gset(g, x, y0 + 3, z, B_DRY_GRASS);
            if (!corner)
                gset(g, x, y0 + 4, z, B_DRY_GRASS);
            if (dx >= 1 && dx <= 3 && dz >= 1 && dz <= 3)
                gset(g, x, y0 + 5, z, B_DRY_GRASS);
        }
    gset(g, s->x + 2, y0 + 6, s->z + 2, B_DRY_GRASS);
    for (int y = y0 + 1; y <= y0 + 2; y++)
        gset(g, s->x + 2, y, s->z, B_AIR);                           /* door */
    gset(g, s->x + 3, y0 + 1, s->z + 3, B_CHEST);
}

/* A ring of marble pillars in the rainforest, some broken, leaves grown over the tops. */
static void build_pillars(Gen *g, const Site *s)
{
    site_ground(g, s, B_GRASS);
    const int y0 = s->y;
    for (int dx = 0; dx < 9; dx++)
        for (int dz = 0; dz < 9; dz++) {
            const int x = s->x + dx, z = s->z + dz, ox = dx - 4, oz = dz - 4;
            const int d2 = ox * ox + oz * oz;
            if (d2 <= 9)
                gset(g, x, y0, z, B_MARBLE);                         /* the floor */
            const int pillar = (d2 == 16 && (ox == 0 || oz == 0)) || (d2 == 8);
            if (pillar) {
                const int hgt = 2 + (int)(hash3(g->seed + 305, x, 0, z) % 4);   /* 2..5 */
                for (int y = y0 + 1; y <= y0 + hgt; y++)
                    gset(g, x, y, z, B_MARBLE);
                if (hgt >= 4)
                    gset(g, x, y0 + hgt + 1, z, B_RAIN_LEAVES);
            }
        }
    gset(g, s->x + 4, y0 + 1, s->z + 4, B_MARBLE);                   /* plinth */
    gset(g, s->x + 4, y0 + 2, s->z + 4, B_LANTERN);
}

/* An autumn woodshed: an open roof on four posts over stacked logs. */
static void build_woodshed(Gen *g, const Site *s)
{
    site_ground(g, s, B_DIRT);
    const int y0 = s->y;
    for (int dx = 0; dx < 5; dx++)
        for (int dz = 0; dz < 4; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            if ((dx == 0 || dx == 4) && (dz == 0 || dz == 3))
                for (int y = y0 + 1; y <= y0 + 3; y++)
                    gset(g, x, y, z, B_LOG);
            gset(g, x, y0 + 4, z, B_PLANKS);
            if (dz == 3 && dx >= 1 && dx <= 3)                       /* the log stack */
                for (int y = y0 + 1; y <= y0 + 1 + (dx & 1); y++)
                    gset(g, x, y, z, B_LOG);
        }
    gset(g, s->x + 1, y0 + 1, s->z + 1, B_CHEST);
}

/* A ring of chalk stones in the pale woods with a flint stone in the middle. */
static void build_henge(Gen *g, const Site *s)
{
    site_ground(g, s, B_GRASS);
    const int y0 = s->y;
    static const int8_t at[8][2] = {{4, 0}, {7, 1}, {8, 4}, {7, 7}, {4, 8}, {1, 7}, {0, 4}, {1, 1}};
    for (int k = 0; k < 8; k++) {
        const int x = s->x + at[k][0], z = s->z + at[k][1];
        const int hgt = 2 + (int)(hash3(g->seed + 306, x, 0, z) % 2);
        for (int y = y0 + 1; y <= y0 + hgt; y++)
            gset(g, x, y, z, B_CHALK);
    }
    gset(g, s->x + 4, y0 + 1, s->z + 4, B_FLINT);
}

/* A highland bothy: a small cobble hut under a stepped tile roof. */
static void build_bothy(Gen *g, const Site *s)
{
    site_ground(g, s, B_COBBLE);
    const int y0 = s->y;
    for (int dx = 0; dx < 5; dx++)
        for (int dz = 0; dz < 5; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int edge = dx == 0 || dx == 4 || dz == 0 || dz == 4;
            if (edge)
                for (int y = y0 + 1; y <= y0 + 3; y++)
                    gset(g, x, y, z, B_COBBLE);
            gset(g, x, y0 + 4, z, B_CLAY_TILES);
            if (dx >= 1 && dx <= 3)
                gset(g, x, y0 + 5, z, B_CLAY_TILES);
            if (dx == 2)
                gset(g, x, y0 + 6, z, B_CLAY_TILES);
        }
    for (int y = y0 + 1; y <= y0 + 2; y++)
        gset(g, s->x + 2, y, s->z, B_AIR);                           /* door */
    gset(g, s->x + 4, y0 + 2, s->z + 2, B_GLASS);                    /* window */
    gset(g, s->x + 1, y0 + 1, s->z + 3, B_LANTERN);
    gset(g, s->x + 3, y0 + 1, s->z + 3, B_CHEST);
}

/* ---- the lush land's buildings ---- */

/* A stepped pyramid in the desert: a hall inside with two short towers by the way in, and
 * under the pattern in the middle of its floor a shaft to a chamber with the treasure. */
static void build_pyramid(Gen *g, const Site *s)
{
    site_ground_of(g, s, B_SANDSTONE, B_SANDSTONE);
    const int y0 = s->y, x0 = s->x, z0 = s->z;
    for (int dx = 0; dx < 15; dx++)
        for (int dz = 0; dz < 15; dz++) {
            const int ex = dx < 7 ? dx : 14 - dx, ez = dz < 7 ? dz : 14 - dz, d = ex < ez ? ex : ez;
            for (int y = d; y <= d + 1; y++)                 /* the steps, a hall under them */
                gset(g, x0 + dx, y0 + y, z0 + dz, y == 0 && d ? B_SANDSTONE : y == 4 ? B_OCHRE_ROCK : B_SANDSTONE);
            const int a = absi(dx - 7), b = absi(dz - 7);
            if (a + b <= 3)                                  /* the pattern */
                gset(g, x0 + dx, y0, z0 + dz, a + b == 0 ? B_BLUE_WOOL : a + b == 2 || (a && b) ? B_SANDSTONE : B_OCHRE_ROCK);
            if (dx <= 2 || dx >= 12)                         /* the towers */
                if (dz <= 2)
                    for (int y = 1; y <= 8; y++) {
                        const int mid = dx == 1 || dx == 13, rim = dz != 1 || !mid;
                        gset(g, x0 + dx, y0 + y, z0 + dz, y == 8 && !rim ? B_AIR
                             : dz == 0 && mid && y >= 3 && y <= 6 ? B_OCHRE_ROCK
                             : dz == 0 && (y == 4 || y == 5) ? (y == 4 ? B_OCHRE_ROCK : B_CREAM_ROCK) : B_SANDSTONE);
                    }
        }
    for (int dz = 0; dz < 4; dz++)                           /* the way in */
        for (int dx = 6; dx <= 8; dx++)
            for (int y = 1; y <= (dx == 7 ? 3 : 2); y++)
                gset(g, x0 + dx, y0 + y, z0 + dz, B_AIR);
    for (int k = 0; k < 4; k++) {                            /* four pillars in the hall */
        const int px = x0 + (k & 1 ? 10 : 4), pz = z0 + (k & 2 ? 10 : 4);
        for (int y = 1; y <= 4; y++)
            gset(g, px, y0 + y, pz, y == 2 ? B_OCHRE_ROCK : B_SANDSTONE);
    }
    const int low = y0 - 9;                                  /* the chamber: 5 x 5 inside, 3 high */
    for (int dx = 4; dx <= 10; dx++)
        for (int dz = 4; dz <= 10; dz++)
            for (int y = low; y <= low + 4; y++) {
                const int wall = dx == 4 || dx == 10 || dz == 4 || dz == 10 || y == low || y == low + 4;
                gset(g, x0 + dx, y, z0 + dz, !wall ? B_AIR : y == low + 2 ? B_OCHRE_ROCK : B_SANDSTONE);
            }
    for (int dx = 6; dx <= 8; dx++)
        for (int dz = 6; dz <= 8; dz++)
            for (int y = low + 4; y < y0; y++)
                gset(g, x0 + dx, y, z0 + dz, dx == 7 && dz == 7 ? B_AIR : B_SANDSTONE);
    static const int8_t at[4][2] = {{7, 5}, {7, 9}, {5, 7}, {9, 7}};
    const uint32_t q = hash3(g->seed + 307, x0, 0, z0);
    for (int k = 0; k < 4; k++)
        if (k < 2 || q >> k & 1)
            gset(g, x0 + at[k][0], low + 1, z0 + at[k][1], B_CHEST);
}

/* A temple of mossy stone in the rainforest: a pillared hall and a smaller room on its roof. */
static uint8_t mossy(const Gen *g, int x, int y, int z)
{
    const uint32_t q = hash3(g->seed + 308, x, y, z) % 8;
    return q < 4 ? B_MOSSY_BRICKS : q < 7 ? B_COBBLE : B_BRICKS;
}

static void build_temple(Gen *g, const Site *s)
{
    site_ground(g, s, B_MOSSY_BRICKS);
    const int y0 = s->y, x0 = s->x, z0 = s->z;
    for (int dx = 0; dx < 11; dx++)
        for (int dz = 0; dz < 13; dz++) {
            const int x = x0 + dx, z = z0 + dz;
            const int ex = dx < 5 ? dx : 10 - dx, ez = dz < 6 ? dz : 12 - dz, d = ex < ez ? ex : ez;
            for (int y = 1; y <= 10; y++) {
                const int low = y <= 4 ? d == 0 : y == 5, up = y >= 6 && y <= 8 ? d == 2 : y == 9 && d >= 2;
                const int teeth = (y == 6 && d == 0 && (dx + dz) % 2 == 0) || (y == 10 && d == 2 && (dx + dz) % 2 == 0);
                if (low || up || teeth)
                    gset(g, x, y0 + y, z, mossy(g, x, y0 + y, z));
            }
            if (d == 0 && (hash3(g->seed + 309, x, 0, z) & 3) == 0)    /* leaves hang over the edge */
                gset(g, x, y0 + 6, z, B_RAIN_LEAVES);
            if ((dx == 3 || dx == 7) && (dz == 4 || dz == 8))
                for (int y = 1; y <= 4; y++)
                    gset(g, x, y0 + y, z, mossy(g, x, y0 + y, z));
        }
    for (int y = 1; y <= 3; y++)
        for (int dx = 4; dx <= 6; dx++)                      /* the way in, and out onto the roof */
            if (y < 3 || dx == 5) {
                gset(g, x0 + dx, y0 + y, z0, B_AIR);
                if (y < 3 && dx == 5)
                    gset(g, x0 + dx, y0 + 5 + y, z0 + 2, B_AIR);
            }
    for (int k = 0; k < 5; k++) {                            /* steps up along the back wall */
        for (int y = 1; y < k; y++)
            gset(g, x0 + 2 + k, y0 + y, z0 + 9, B_COBBLE);
        gset(g, x0 + 2 + k, y0 + k + (k == 0), z0 + 9, k ? S_STAIRS + 4 * MAT_COBBLE + SIDE_E : B_AIR);
        if (k)
            gset(g, x0 + 2 + k, y0 + 5, z0 + 9, B_AIR);
    }
    gset(g, x0 + 7, y0 + 4, z0 + 9, B_COBBLE), gset(g, x0 + 7, y0 + 5, z0 + 9, S_STAIRS + 4 * MAT_COBBLE + SIDE_E);
    gset(g, x0 + 5, y0 + 1, z0 + 11, B_CHEST), gset(g, x0 + 3, y0 + 6, z0 + 3, B_CHEST);
    /* the upper room's windows */
    gset(g, x0 + 2, y0 + 7, z0 + 6, B_AIR), gset(g, x0 + 8, y0 + 7, z0 + 6, B_AIR);
}

/* A dome of packed snow with somebody's bed in it. */
static void build_snow_hut(Gen *g, const Site *s)
{
    site_ground_of(g, s, B_PACKED_SNOW, B_PACKED_SNOW);
    const int y0 = s->y;
    for (int dx = 0; dx < 7; dx++)
        for (int dz = 0; dz < 7; dz++) {
            const int x = s->x + dx, z = s->z + dz, a = absi(dx - 3), b = absi(dz - 3);
            const int out = a + b >= 6, ring = !out && (a == 3 || b == 3 || a + b == 4), inner = !out && !ring;
            for (int y = 1; y <= 2; y++)
                if (ring)
                    gset(g, x, y0 + y, z, B_PACKED_SNOW);
            if (!out && !(a == 3 || b == 3) && (a == 2 || b == 2))
                gset(g, x, y0 + 3, z, B_PACKED_SNOW);
            if (a <= 1 && b <= 1)
                gset(g, x, y0 + 4, z, B_PACKED_SNOW);
            if (inner)
                gset(g, x, y0, z, (dx + dz) & 1 ? B_WOOL : B_YELLOW_WOOL);
        }
    gset(g, s->x + 3, y0 + 1, s->z, B_AIR), gset(g, s->x + 3, y0 + 2, s->z, B_AIR);
    gset(g, s->x, y0 + 2, s->z + 3, B_ICE), gset(g, s->x + 6, y0 + 2, s->z + 3, B_ICE);
    gset(g, s->x + 1, y0 + 1, s->z + 3, S_BED + SIDE_S), gset(g, s->x + 1, y0 + 1, s->z + 4, S_BED + SIDE_S + 4);
    gset(g, s->x + 5, y0 + 1, s->z + 3, B_WORKBENCH), gset(g, s->x + 5, y0 + 1, s->z + 4, B_FURNACE);
    gset(g, s->x + 3, y0 + 1, s->z + 5, B_CHEST);
    gset(g, s->x + 2, y0 + 1, s->z + 5, S_TORCH);
}

/* A watchtower of dark wood: open below, a ladder up to a wide platform under a roof. */
static void build_outpost(Gen *g, const Site *s)
{
    site_ground(g, s, B_COBBLE);
    const int y0 = s->y;
    for (int dx = 0; dx < 9; dx++)
        for (int dz = 0; dz < 9; dz++) {
            const int x = s->x + dx, z = s->z + dz;
            const int ex = dx < 4 ? dx : 8 - dx, ez = dz < 4 ? dz : 8 - dz, d = ex < ez ? ex : ez;
            const int post = ex == 1 && ez == 1, wall = d == 1 && !post;
            if (d == 0)
                gset(g, x, y0, z, hash3(g->seed + 310, x, 0, z) & 1 ? B_COBBLE : B_GRASS);
            for (int y = 1; y <= 9; y++)
                if (post)
                    gset(g, x, y0 + y, z, B_DARK_LOG);
                else if (wall && (y == 1 || y == 5 || y == 9 || (y > 5 && (dx + dz) % 3)))
                    gset(g, x, y0 + y, z, y == 1 ? B_COBBLE : B_DARK_PLANKS);
            gset(g, x, y0 + 10, z, d == 0 ? B_DARK_LOG : B_DARK_PLANKS);
            if (d == 0)
                gset(g, x, y0 + 11, z, ex || ez ? S_FENCE : B_DARK_LOG);
            if (ex + ez == 0)
                gset(g, x, y0 + 12, z, B_DARK_LOG), gset(g, x, y0 + 13, z, B_DARK_LOG);
            gset(g, x, y0 + 14 + (d < 3 ? d : 3), z, B_DARK_PLANKS);
        }
    for (int y = 1; y <= 3; y++)
        gset(g, s->x + 4, y0 + y, s->z + 1, B_AIR);          /* the way in */
    for (int y = 1; y <= 10; y++) {                          /* the ladder, up the back wall */
        gset(g, s->x + 4, y0 + y, s->z + 7, B_DARK_PLANKS);
        gset(g, s->x + 4, y0 + y, s->z + 6, S_LADDER + SIDE_S);
    }
    gset(g, s->x + 2, y0 + 11, s->z + 4, B_CHEST);
    gset(g, s->x + 6, y0 + 11, s->z + 4, B_HAY);
    gset(g, s->x + 4, y0 + 13, s->z + 4, B_LANTERN), gset(g, s->x + 4, y0 + 14, s->z + 4, B_DARK_PLANKS);
    gset(g, s->x + 4, y0 + 15, s->z + 4, B_DARK_PLANKS), gset(g, s->x + 4, y0 + 16, s->z + 4, B_DARK_PLANKS);
}

/* A ship that ran aground: her planks rotted through here and there, the mast snapped. */
static void build_wreck(Gen *g, const Site *s)
{
    const int y0 = s->y;
    static const int8_t half[15] = {0, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1};    /* how wide, bow to stern */
    for (int dz = 0; dz < 15; dz++)
        for (int dx = 0; dx < 5; dx++) {
            const int x = s->x + dx, z = s->z + dz, a = absi(dx - 2), side = a == half[dz] || dz == 0 || dz == 14;
            if (a > half[dz])
                continue;
            for (int y = 0; y <= 7; y++) {
                const int stern = dz >= 11;
                const int hull = y == 0 ? a < 2 : y <= 4 ? side : 0, deck = y == 4;
                const int cabin = stern && y > 4 && (side || dz == 11 || y == 7);
                if (!hull && !deck && !cabin)
                    continue;
                if ((hash3(g->seed + 311, x, y, z) % 100) < (deck ? 28 : 10) && !(stern && y >= 4))
                    continue;
                gset(g, x, y0 + y, z, y == 0 || (side && y == 4) ? B_LOG : cabin ? B_DARK_PLANKS : B_PLANKS);
            }
        }
    for (int y = 1; y <= 8; y++)
        gset(g, s->x + 2, y0 + y, s->z + 6, B_LOG);          /* the mast */
    for (int k = 1; k <= 3; k++)
        gset(g, s->x + 2, y0 + 5, s->z + 6 - k, k == 3 ? B_LOG : B_AIR);
    for (int dz = 12; dz <= 13; dz++)                        /* the cabin */
        for (int dx = 1; dx <= 3; dx++)
            for (int y = 5; y <= 6; y++)
                gset(g, s->x + dx, y0 + y, s->z + dz, B_AIR);
    gset(g, s->x + 2, y0 + 5, s->z + 11, B_AIR), gset(g, s->x + 2, y0 + 6, s->z + 11, B_AIR);
    gset(g, s->x + 2, y0 + 5, s->z + 13, B_CHEST);
    gset(g, s->x, y0 + 6, s->z + 12, S_PANE), gset(g, s->x + 4, y0 + 6, s->z + 12, S_PANE);
}

/* A gate to the ember world, long cold: part of its frame is gone, the ground round it burnt. */
static void build_broken_gate(Gen *g, const Site *s)
{
    const int y0 = s->y;
    for (int dx = 0; dx < 7; dx++)
        for (int dz = 0; dz < 7; dz++) {
            const int x = s->x + dx, z = s->z + dz, a = absi(dx - 3), b = absi(dz - 3);
            if (!in_chunk(g, x, z))
                continue;
            const uint32_t q = hash3(g->seed + 312, x, 0, z);
            for (int y = g->h[x - g->x0][z - g->z0] + 1; y < y0; y++)
                gset(g, x, y, z, B_COBBLE);
            for (int y = y0 + 1; y <= y0 + s->high; y++)
                gset(g, x, y, z, B_AIR);
            gset(g, x, y0, z, a + b > 4 && q & 1 ? B_GRASS : q % 5 == 0 ? B_BRICKS : q % 5 == 1 ? B_MOSSY_BRICKS : B_EMBER_ROCK);
            if (a + b == 4 && q % 3 == 0)
                gset(g, x, y0 + 1, z, q & 8 ? B_EMBER_ROCK : B_BRICKS);
        }
    const uint32_t gone = hash3(g->seed + 313, s->x, 0, s->z);
    for (int dx = 1; dx <= 4; dx++)
        for (int y = 1; y <= 5; y++) {
            if (dx > 1 && dx < 4 && y > 1 && y < 5)
                continue;
            const int bit = dx * 5 + y;
            if (y > 1 && (gone >> (bit % 28) & 3) == 0)
                continue;
            gset(g, s->x + dx, y0 + y, s->z + 3, B_OBSIDIAN);
        }
    gset(g, s->x + 5, y0 + 1, s->z + 3, B_GOLD_BLOCK);
    gset(g, s->x + 5, y0 + 1, s->z + 1, B_CHEST);
}

#include "dig_gen.h"

static void build_site(Gen *g)
{
    Site s;
    if (!site_of(g->seed, g->x0 >> SITE_LOG, g->z0 >> SITE_LOG, &s))
        return;
    if (s.x >= g->x0 + CHUNK || s.x + s.wx <= g->x0 || s.z >= g->z0 + CHUNK ||
        s.z + s.wz <= g->z0)
        return;                                    /* not in this chunk */
    switch (s.kind) {
    case SITE_TOWER: build_tower(g, &s); break;
    case SITE_RUINS: build_ruins(g, &s); break;
    case SITE_CABIN: build_cabin(g, &s); break;
    case SITE_WELL: build_well(g, &s); break;
    case SITE_SHRINE: build_shrine(g, &s); break;
    case SITE_STILT_HUT: build_stilt_hut(g, &s); break;
    case SITE_DWELLING: build_dwelling(g, &s); break;
    case SITE_LIGHTHOUSE: build_lighthouse(g, &s); break;
    case SITE_CLAY_HUT: build_clay_hut(g, &s); break;
    case SITE_PILLARS: build_pillars(g, &s); break;
    case SITE_WOODSHED: build_woodshed(g, &s); break;
    case SITE_HENGE: build_henge(g, &s); break;
    case SITE_BOTHY: build_bothy(g, &s); break;
    case SITE_PYRAMID: build_pyramid(g, &s); break;
    case SITE_TEMPLE: build_temple(g, &s); break;
    case SITE_SNOW_HUT: build_snow_hut(g, &s); break;
    case SITE_OUTPOST: build_outpost(g, &s); break;
    case SITE_WRECK: build_wreck(g, &s); break;
    case SITE_BROKEN_GATE: build_broken_gate(g, &s); break;
    case SITE_BURIED: build_buried(g, &s); break;
    case SITE_MANSION: build_mansion(g, &s); break;
    default: build_vault(g, &s); break;
    }
    if (land_kind >= LAND_TRIALS && s.kind != SITE_MANSION)
        site_finds(g, &s);
}

/* ---- the Netherglow: a dim cavern world under its own rock sky ----
 *
 * Every column: cinder stone up to a floor (3-16 up), open cavern, and gloam rock from a
 * ceiling (40-54 up) to the top of the window. Glowwater stands in hollows of the floor up
 * to HOLLOW_LAKE; luminous moss covers patches of it. Across 64-block reaches it changes
 * between glowcap forests, halls of bone pillars and open moss plains; ruins of shrines
 * stand here and there, their rings broken (the rift stones in them can be taken). */
#define HOLLOW_SALT 0x0D0110u
#define HOLLOW_LAKE 7

typedef struct { int floor, ceil, kind; } HCol;
enum { HK_PLAIN, HK_FOREST, HK_HALLS };

/* A column's floor, ceiling and kind from its noise: n1 (hs + 1, cells of 16), n2 (hs + 2,
 * 4), n3 (hs + 3, 16), n8 (hs + 8, 8), n4 (hs + 4, 64). The only place that does it, for a
 * column at a time and for a chunk at a time (hollow_first). */
static HCol hollow_mix(int n1, int n2, int n3, int n8, int n4)
{
    HCol c;
    c.floor = 9 + n1 * 6 / 16384 + n2 * 2 / 16384;
    c.floor = c.floor < 3 ? 3 : c.floor > 16 ? 16 : c.floor;
    c.ceil = 47 + n3 * 7 / 16384 + n8 * 2 / 16384;
    c.ceil = c.ceil < 40 ? 40 : c.ceil > 54 ? 54 : c.ceil;
    c.kind = n4 > 3000 ? HK_FOREST : n4 < -3000 ? HK_HALLS : HK_PLAIN;
    return c;
}

static HCol hollow_col(uint32_t hs, int x, int z)
{
    return hollow_mix(noise2(hs + 1, x, z, 4), noise2(hs + 2, x, z, 2), noise2(hs + 3, x, z, 4),
                      noise2(hs + 8, x, z, 3), noise2(hs + 4, x, z, 6));
}

/* noise2(seed, x, z, 3) over a box of (x, z) known ahead: the same values, with each
 * lattice point hashed once into a table. The rock's slanting streaks sample it at
 * (x + 5 y, z - 3 y) and (x - 4 y, z + 2 y), so a chunk's columns need a box about 110 x 60. */
#define SLANT_N 18
typedef struct {
    int cx0, cz0, lat[SLANT_N][SLANT_N], s8[8];   /* s8: smooth for cells of 8 */
} Slant;

static void slant_make(Slant *t, uint32_t seed, int xmin, int xmax, int zmin, int zmax)
{
    for (int i = 0; i < 8; i++)
        t->s8[i] = smooth(i << 12);
    t->cx0 = xmin >> 3, t->cz0 = zmin >> 3;
    const int nx = (xmax >> 3) - t->cx0 + 2, nz = (zmax >> 3) - t->cz0 + 2;
    for (int a = 0; a < nx && a < SLANT_N; a++)
        for (int c = 0; c < nz && c < SLANT_N; c++)
            t->lat[a][c] = lattice(seed, t->cx0 + a, 0, t->cz0 + c);
}

static inline int slant_at(const Slant *t, int x, int z)
{
    const int a = (x >> 3) - t->cx0, c = (z >> 3) - t->cz0, sx = t->s8[x & 7];
    const int ab = lerp(t->lat[a][c], t->lat[a + 1][c], sx);
    const int cd = lerp(t->lat[a][c + 1], t->lat[a + 1][c + 1], sx);
    return lerp(ab, cd, t->s8[z & 7]);
}

/* umb: bit y >> 1 set where hash3(hs + 7, x >> 1, y >> 1, z >> 1) % 360 == 0 (umbrite) */
static void hollow_column(Gen *g, int x, int z, HCol c, int moss_n, uint32_t umb,
                          const Slant *low, const Slant *high)
{
    uint8_t *col = g->w->blocks + WIDX(x, 0, z);
    const int moss = moss_n > (c.kind == HK_FOREST ? 1000 : 4500), f = c.floor;
    /* bottom to top: rock streaked with gloam, cinder just under the floor, its top block
     * (moss in patches above the lake), glowwater up to the lake, open cavern, and the rock
     * sky, cinder streaks in gloam (floor 3..16, ceiling 40..54) */
    int y = 0;
    for (; y < f - 4; y++)
        col[y] = slant_at(low, x + y * 5, z - y * 3) > 4000 ? B_GLOAM : B_CINDER;
    for (; y < f - 1; y++)
        col[y] = B_CINDER;
    col[f - 1] = moss && f > HOLLOW_LAKE ? B_GLOW_MOSS : B_CINDER;
    for (y = f; y < HOLLOW_LAKE; y++)
        col[y] = B_GLOWWATER;
    memset(col + y, B_AIR, (size_t)(c.ceil - y));
    for (y = c.ceil; y < WORLD_H; y++)
        col[y] = slant_at(high, x - y * 4, z + y * 2) > 5000 ? B_CINDER : B_GLOAM;
    /* umbrite: small clusters in the rock, a few to a chunk */
    for (; umb; umb &= umb - 1)
        for (y = 2 * __builtin_ctz(umb); y <= 2 * __builtin_ctz(umb) + 1; y++)
            if (col[y] == B_CINDER || col[y] == B_GLOAM)
                col[y] = B_UMBRITE_ORE;
}

/* Glowcaps: one in each 7 x 7 cell of a forest, a pale stalk under a wide violet cap. */
static void hollow_glowcaps(Gen *g)
{
    const int cell = 7, reach = 3;
    const int c0x = floordiv(g->x0 - reach, cell), c1x = floordiv(g->x0 + CHUNK + reach, cell);
    const int c0z = floordiv(g->z0 - reach, cell), c1z = floordiv(g->z0 + CHUNK + reach, cell);
    for (int ccx = c0x; ccx <= c1x; ccx++)
        for (int ccz = c0z; ccz <= c1z; ccz++) {
            const uint32_t h = hash3(g->seed + 20, ccx, 0, ccz);
            const int x = ccx * cell + 1 + (int)(h % 5), z = ccz * cell + 1 + (int)(h / 5 % 5);
            const HCol c = hollow_col(g->seed, x, z);
            if (c.kind != HK_FOREST || c.floor <= HOLLOW_LAKE || h % 7u == 0)
                continue;
            const int r = 2 + (int)(h >> 20) % 2, top = c.floor + 5 + (int)(h >> 12) % 6;
            if (top + 2 >= c.ceil)
                continue;
            for (int y = c.floor; y < top; y++)
                gset(g, x, y, z, B_GLOWCAP_STALK);
            for (int dx = -r; dx <= r; dx++)
                for (int dz = -r; dz <= r; dz++) {
                    const int d2 = dx * dx + dz * dz;
                    if (d2 <= r * r + 1)
                        gset(g, x + dx, top, z + dz, B_GLOWCAP);
                    if (d2 <= (r - 1) * (r - 1) + 1)
                        gset(g, x + dx, top + 1, z + dz, B_GLOWCAP);
                }
        }
}

/* Halls: thick bone pillars from floor to ceiling on a loose grid. */
static void hollow_pillars(Gen *g)
{
    const int cell = 9;
    const int c0x = floordiv(g->x0 - 2, cell), c1x = floordiv(g->x0 + CHUNK + 1, cell);
    const int c0z = floordiv(g->z0 - 2, cell), c1z = floordiv(g->z0 + CHUNK + 1, cell);
    for (int ccx = c0x; ccx <= c1x; ccx++)
        for (int ccz = c0z; ccz <= c1z; ccz++) {
            const uint32_t h = hash3(g->seed + 21, ccx, 0, ccz);
            const int x = ccx * cell + 2 + (int)(h % 4), z = ccz * cell + 2 + (int)(h / 4 % 4);
            const HCol c = hollow_col(g->seed, x, z);
            if (c.kind != HK_HALLS || h % 5u == 0)
                continue;
            for (int dx = 0; dx < 2; dx++)
                for (int dz = 0; dz < 2; dz++)
                    for (int y = c.floor - 1; y < c.ceil; y++)
                        gset(g, x + dx, y, z + dz, B_BONE);
            /* a wider foot and head */
            for (int dx = -1; dx <= 2; dx++)
                for (int dz = -1; dz <= 2; dz++)
                    if ((dx == -1 || dx == 2) != (dz == -1 || dz == 2)) {
                        gset(g, x + dx, c.floor, z + dz, B_BONE);
                        gset(g, x + dx, c.ceil - 1, z + dz, B_BONE);
                    }
        }
}

/* Ruins of a shrine: a floor of old bricks with broken walls round it and, in the middle,
 * what is left of a ring of rift stones. At most one in each 64 x 64 area. */
static void hollow_ruins(Gen *g)
{
    const int ax = g->x0 >> SITE_LOG, az = g->z0 >> SITE_LOG;
    const uint32_t h = hash3(g->seed + 22, ax, 0, az);
    if (h % 3u)
        return;
    const int x0 = ax * (1 << SITE_LOG) + 8 + (int)(h >> 4 & 0xFFFF) % 40;
    const int z0 = az * (1 << SITE_LOG) + 8 + (int)(h >> 10 & 0xFFFF) % 40;
    if (x0 >= g->x0 + CHUNK || x0 + 9 <= g->x0 || z0 >= g->z0 + CHUNK || z0 + 9 <= g->z0)
        return;
    const HCol mid = hollow_col(g->seed, x0 + 4, z0 + 4);
    const int y = mid.floor > HOLLOW_LAKE ? mid.floor : HOLLOW_LAKE + 1;
    for (int dx = 0; dx < 9; dx++)
        for (int dz = 0; dz < 9; dz++) {
            const int x = x0 + dx, z = z0 + dz;
            const uint32_t k = hash3(g->seed + 23, x, 0, z);
            for (int yy = y - 4; yy < y; yy++)
                gset(g, x, yy, z, yy == y - 1 ? (k % 4u ? B_RUIN_BRICKS : B_GLOW_MOSS) : B_CINDER);
            for (int yy = y; yy < y + 6; yy++)
                gset(g, x, yy, z, B_AIR);
            const int edge = dx == 0 || dx == 8 || dz == 0 || dz == 8;
            if (edge) {
                const int high = (int)(k >> 8) % 4;           /* broken: 0-3 courses */
                for (int yy = y; yy < y + high; yy++)
                    gset(g, x, yy, z, B_RUIN_BRICKS);
            }
            /* the ring round the middle: about half its stones still there */
            const int ring = dx >= 3 && dx <= 5 && dz >= 3 && dz <= 5 && !(dx == 4 && dz == 4);
            if (ring && k % 2u)
                gset(g, x, y, z, B_RIFT_STONE);
        }
    gset(g, x0 + 1, y, z0 + 1, B_CHEST);
}

/* The Netherglow's noise, columns and streak tables for the chunk, kept between its halves */
static int hn[6][CHUNK][CHUNK];
static HCol hcol[CHUNK][CHUNK];
static Slant hlow, hhigh;

static void hollow_columns(Gen *g, int px0, int px1);

static void hollow_first(Gen *g)
{
    const uint32_t hs = g->seed;
    int (*const n)[CHUNK][CHUNK] = hn;
    static const uint8_t add[6] = {1, 2, 3, 8, 4, 6}, cl[6] = {4, 2, 4, 3, 6, 3};
    for (int i = 0; i < 6; i++)
        noise2_chunk(hs + add[i], g->x0, g->z0, cl[i], n[i]);
    HCol (*const col)[CHUNK] = hcol;
    int fmax = 0, cmin = WORLD_H;
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            const HCol c = hollow_mix(n[0][lx][lz], n[1][lx][lz], n[2][lx][lz], n[3][lx][lz],
                                      n[4][lx][lz]);
            col[lx][lz] = c, g->h[lx][lz] = (uint8_t)c.floor;
            fmax = c.floor > fmax ? c.floor : fmax, cmin = c.ceil < cmin ? c.ceil : cmin;
        }
    /* the streaks' boxes: below the floor (y < fmax - 4) and above the ceiling */
    const int yl = fmax - 5 > 0 ? fmax - 5 : 0, x0 = g->x0, z0 = g->z0, e = CHUNK - 1;
    slant_make(&hlow, hs + 5, x0, x0 + e + 5 * yl, z0 - 3 * yl, z0 + e);
    slant_make(&hhigh, hs + 9, x0 - 4 * (WORLD_H - 1), x0 + e - 4 * cmin, z0 + 2 * cmin,
               z0 + e + 2 * (WORLD_H - 1));
    hollow_columns(g, 0, CHUNK / 4);
}

/* columns 2 px .. 2 px1 - 1 across */
static void hollow_columns(Gen *g, int px0, int px1)
{
    const uint32_t hs = g->seed;
    const int x0 = g->x0, z0 = g->z0;
    /* umbrite in 2 x 2 x 2 blocks: a bit for each pair of heights, where there is rock */
    for (int px = px0; px < px1; px++)
        for (int pz = 0; pz < CHUNK / 2; pz++) {
            int f = 0, c = WORLD_H;
            for (int d = 0; d < 4; d++) {
                const HCol *k = &hcol[2 * px + (d & 1)][2 * pz + (d >> 1)];
                f = k->floor > f ? k->floor : f, c = k->ceil < c ? k->ceil : c;
            }
            uint32_t umb = 0;
            for (int py = 0; py < WORLD_H / 2; py++)
                if ((2 * py < f || 2 * py + 1 >= c) &&
                    hash3(hs + 7, (x0 >> 1) + px, py, (z0 >> 1) + pz) % 360u == 0)
                    umb |= 1u << py;
            for (int d = 0; d < 4; d++) {
                const int lx = 2 * px + (d & 1), lz = 2 * pz + (d >> 1);
                hollow_column(g, x0 + lx, z0 + lz, hcol[lx][lz], hn[5][lx][lz], umb, &hlow,
                              &hhigh);
            }
        }
}

static void hollow_second(Gen *g)
{
    hollow_columns(g, CHUNK / 4, CHUNK / 2);
    hollow_pillars(g);
    hollow_glowcaps(g);
    hollow_ruins(g);
}

int worldgen_hollow_floor(uint32_t seed, int x, int z)
{
    return hollow_col(seed ^ HOLLOW_SALT, x, z).floor;
}

/* ---- the ember world (2.0): red rock over seas of lava, under a rock sky, reached by a portal ----
 *
 * Its ground rises and falls between the lava and a third of the way to the ceiling. In turns of
 * 64 blocks it is bare rock, ash sands, or a forest of ember stalks on moss. Glowrock hangs
 * from the ceiling, quartz and gold lie in the rock, lava falls out of it here and there, and
 * every other 128 x 128 area has a fortress: a hall and four towers joined by bridges.
 *
 * In worlds of LAND_WILDS a quarter of it each is a forest of blue fungi, and black rock broken up low over the lava, all steps,
 * pools and pillars. */
#define EMBER_SALT 0xE3BE12u
typedef struct { int floor, ceil, kind; } ECol;

static ECol ember_mix(int n1, int n2, int n3, int n4)
{
    ECol c;
    c.floor = clampi(15 + n1 * 15 / 16384 + n2 * 4 / 16384, 4, 32);
    c.ceil = clampi(51 + n3 * 8 / 16384 - n2 * 2 / 16384, 41, 58);
    c.kind = n4 > 2600 ? EK_FOREST : n4 < -3400 ? EK_SANDS : EK_ROCK;
    return c;
}
static const uint8_t EMBER_ADD[5] = {1, 2, 3, 4, 40}, EMBER_CL[5] = {5, 3, 4, 6, 6};

/* ... and the two lands of LAND_WILDS, where the fifth noise is high or low. The broken rock goes over into what is round it. */
#define WILD_FROM 6400
static ECol ember_wild(ECol c, uint32_t es, int x, int z, int n2, int n5)
{
    if (n5 > WILD_FROM) {
        c.kind = EK_BLUE;
    } else if (n5 < -WILD_FROM) {
        static const int8_t STEP[16] = {-9, -9, -9, -9, -9, -9, 0, 0, 0, 0, 0, 1, 1, 2, 3, 5};
        const int step = STEP[hash3(es + 41, (x + (z >> 2 & 1)) >> 1, 0, (z + (x >> 2 & 1)) >> 1) >> 8 & 15];
        const int f = step < 0 ? EMBER_LAVA - 1 : EMBER_LAVA + 1 + (n2 > 0) + step, t = clampi((-WILD_FROM - n5) / 6, 0, 256);
        c.kind = EK_BROKEN, c.floor += (f - c.floor) * t / 256;
    }
    return c;
}

static ECol ember_col(uint32_t es, int x, int z)
{
    int n[4];
    for (int i = 0; i < 4; i++)
        n[i] = noise2(es + EMBER_ADD[i], x, z, EMBER_CL[i]);
    const ECol c = ember_mix(n[0], n[1], n[2], n[3]);
    return land_kind < LAND_WILDS ? c : ember_wild(c, es, x, z, n[1], noise2(es + EMBER_ADD[4], x, z, EMBER_CL[4]));
}

int worldgen_ember_land(uint32_t seed, int x, int z) { return ember_col(seed ^ EMBER_SALT, x, z).kind; }

int worldgen_ember_floor(uint32_t seed, int x, int z, int *ceil)
{
    const ECol c = ember_col(seed ^ EMBER_SALT, x, z);
    *ceil = c.ceil;
    return c.floor;
}

static void ember_first(Gen *g)
{
    static int n[5][CHUNK][CHUNK];
    const int wild = land_kind >= LAND_WILDS;
    for (int i = 0; i < 4 + wild; i++)
        noise2_chunk(g->seed + EMBER_ADD[i], g->x0, g->z0, EMBER_CL[i], n[i]);
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            ECol c = ember_mix(n[0][lx][lz], n[1][lx][lz], n[2][lx][lz], n[3][lx][lz]);
            if (wild)
                c = ember_wild(c, g->seed, g->x0 + lx, g->z0 + lz, n[1][lx][lz], n[4][lx][lz]);
            uint8_t *col = g->w->blocks + WIDX(g->x0 + lx, 0, g->z0 + lz);
            const int f = c.floor;
            memset(col, B_EMBER_ROCK, WORLD_H);
            if (c.kind == EK_BROKEN) {
                const int b = hash3(g->seed + 42, (g->x0 + lx) >> 1, 0, (g->z0 + lz) >> 1) % 3 ? B_BASALT : B_CINDER;
                memset(col + (f > 7 ? f - 6 : 1), b, (size_t)(f > 7 ? 6 : f - 1)), memset(col + c.ceil, B_CINDER, 2);
            }
            if (f > EMBER_LAVA) {
                if (c.kind == EK_SANDS)
                    memset(col + f - 3, B_ASH_SAND, 3);
                else if (c.kind == EK_FOREST)
                    col[f - 1] = B_EMBER_MOSS;
                else if (c.kind == EK_BLUE)
                    col[f - 1] = B_GLOW_MOSS;
                memset(col + f, B_AIR, (size_t)(c.ceil - f));
            } else {
                memset(col + f, B_LAVA, (size_t)(EMBER_LAVA + 1 - f));
                memset(col + EMBER_LAVA + 1, B_AIR, (size_t)(c.ceil - EMBER_LAVA - 1));
            }
            g->h[lx][lz] = (uint8_t)f;
        }
}

/* Veins, as place_ores makes them. */
static void ember_ores(Gen *g)
{
    static const struct { Block block, per_chunk, maxlen; } O[2] = {{B_QUARTZ_ORE, 9, 7}, {B_GOLD_ORE, 4, 5}};
    const int cx = g->x0 >> CHUNK_LOG, cz = g->z0 >> CHUNK_LOG;
    for (int ncx = cx - 1; ncx <= cx + 1; ncx++)
        for (int ncz = cz - 1; ncz <= cz + 1; ncz++)
            for (unsigned o = 0; o < 2; o++)
                for (int v = 0; v < O[o].per_chunk; v++) {
                    const uint32_t q = hash3(g->seed + 100 + 7 * o, ncx, v, ncz);
                    int x = ncx * CHUNK + (int)(q % 16), z = ncz * CHUNK + (int)((q >> 4) % 16), y = 2 + (int)((q >> 8) % 60);
                    const int len = 3 + (int)((q >> 16) % (unsigned)(O[o].maxlen - 2));
                    for (int st = 0; st < len; st++) {
                        if (gget(g, x, y, z) == B_EMBER_ROCK)
                            gset(g, x, y, z, O[o].block);
                        const unsigned way = hash3(g->seed + 101 + 7 * o, x, y + st, z) % 6;
                        *(way < 2 ? &x : way < 4 ? &y : &z) += way & 1 ? 1 : -1;
                    }
                }
}

/* Glowrock under the ceiling, and falls of lava out of it. */
static void ember_hanging(Gen *g)
{
    const int cell = 11, reach = 2;
    for (int a = floordiv(g->x0 - reach, cell); a <= floordiv(g->x0 + CHUNK + reach, cell); a++)
        for (int b = floordiv(g->z0 - reach, cell); b <= floordiv(g->z0 + CHUNK + reach, cell); b++) {
            const uint32_t h = hash3(g->seed + 20, a, 0, b);
            const int x = a * cell + 2 + (int)(h % 7), z = b * cell + 2 + (int)(h / 7 % 7);
            const ECol c = ember_col(g->seed, x, z);
            if (h >> 24 < 14 && c.floor < EMBER_LAVA - 1) {
                for (int y = EMBER_LAVA + 1; y < c.ceil; y++)
                    gset(g, x, y, z, B_LAVA);
            } else if (h >> 24 > 120) {
                for (int dx = -2; dx <= 2; dx++)
                    for (int dz = -2; dz <= 2; dz++)
                        for (int dy = 0; dy < 4; dy++)
                            if (absi(dx) + absi(dz) + dy < 4 && (dy == 0 || hash3(g->seed + 21, x + dx, dy, z + dz) % 5))
                                gset(g, x + dx, c.ceil - 1 - dy + (dy == 0 && absi(dx) + absi(dz) > 1), z + dz, B_GLOWROCK);
            }
        }
}

/* The forest: a stalk with a drooping cap in most cells of 6 x 6. */
static void ember_stalks(Gen *g)
{
    for (int a = floordiv(g->x0 - 2, TREE_CELL); a <= floordiv(g->x0 + CHUNK + 1, TREE_CELL); a++)
        for (int b = floordiv(g->z0 - 2, TREE_CELL); b <= floordiv(g->z0 + CHUNK + 1, TREE_CELL); b++) {
            const uint32_t h = hash3(g->seed + 10, a, 0, b);
            const int x = a * TREE_CELL + 1 + (int)(h % 4), z = b * TREE_CELL + 1 + (int)(h / 4 % 4);
            const ECol c = ember_col(g->seed, x, z);
            const int top = c.floor + 4 + (int)(h >> 12) % 5;
            const int blue = c.kind == EK_BLUE, cap = blue ? B_GLOWCAP : B_EMBER_CAP;
            if ((c.kind != EK_FOREST && !blue) || c.floor <= EMBER_LAVA || h >> 24 < 90 || top + 3 >= c.ceil)
                continue;
            for (int dx = -2; dx <= 2; dx++)
                for (int dz = -2; dz <= 2; dz++) {
                    const int far = absi(dx) > absi(dz) ? absi(dx) : absi(dz), corner = absi(dx) == 2 && absi(dz) == 2;
                    const uint32_t k = hash3(g->seed + 12, x + dx, top, z + dz);
                    if (corner)
                        continue;
                    if (far < 2)
                        gset_air(g, x + dx, top + 1, z + dz, cap);
                    gset_air(g, x + dx, top, z + dz, k % 11 == 0 ? B_GLOWROCK : cap);
                    if (far == 2)
                        for (int d = 1; d <= (int)(k >> 8) % 3; d++)
                            gset_air(g, x + dx, top - d, z + dz, cap);
                }
            for (int y = c.floor; y <= top; y++)
                gset(g, x, y, z, blue ? B_GLOWCAP_STALK : B_EMBER_STALK);
        }
}

/* The broken rock's pillars, whole or broken off. */
static void ember_pillars(Gen *g)
{
    const int cell = 8;
    for (int a = floordiv(g->x0 - 1, cell); a <= floordiv(g->x0 + CHUNK, cell); a++)
        for (int b = floordiv(g->z0 - 1, cell); b <= floordiv(g->z0 + CHUNK, cell); b++) {
            const uint32_t h = hash3(g->seed + 43, a, 0, b);
            const int x = a * cell + 1 + (int)(h % 6), z = b * cell + 1 + (int)(h / 6 % 6);
            if (h >> 24 > 110)
                continue;
            const ECol c = ember_col(g->seed, x, z);
            if (c.kind != EK_BROKEN)
                continue;
            const int whole = h >> 24 < 45, up = c.floor + 4 + (int)(h >> 12) % 9, down = c.ceil - 3 - (int)(h >> 16) % 9;
            for (int k = 0; k < 5; k++) {
                const int dx = k == 1 ? -1 : k == 2, dz = k == 3 ? -1 : k == 4, less = k ? 1 + (int)(h >> (8 + 2 * k)) % 4 : 0;
                for (int y = 5; y < c.ceil + 1; y++)
                    if (whole || y < up - less || y >= down + less)
                        gset(g, x + dx, y, z + dz, B_BASALT);
            }
        }
}

/* What grows small in the forests. */
static void ember_sprouts(Gen *g)
{
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            const int f = g->h[lx][lz], x = g->x0 + lx, z = g->z0 + lz;
            const uint8_t *const col = g->w->blocks + WIDX(x, 0, z);
            if (f <= EMBER_LAVA || col[f] != B_AIR || (col[f - 1] != B_GLOW_MOSS && col[f - 1] != B_EMBER_MOSS))
                continue;
            const int blue = col[f - 1] == B_GLOW_MOSS, r = (int)(hash3(g->seed + 44, x, 0, z) >> 8) % 100;
            if (r < 2)
                worldgen_late(x, f, z, S_SPROUT + (blue ? SPROUT_BLUE_FUNGUS : SPROUT_EMBER_FUNGUS));
            else if (r < 17)
                worldgen_late(x, f, z, S_SPROUT + (blue ? SPROUT_BLUE_ROOTS : SPROUT_EMBER_ROOTS));
            else if (blue && r < 30)
                worldgen_late(x, f, z, S_SPROUT + SPROUT_LOW);
        }
}

#define FORT_LOG 7
#define FORT_OUT 32                 /* that far out its towers reach */
int worldgen_fortress(uint32_t seed, int ax, int az, int *x, int *z)
{
    const uint32_t h = hash3((seed ^ EMBER_SALT) + 22, ax, 0, az);
    *x = ax * (1 << FORT_LOG) + 36 + (int)(h >> 4 & 0xFFFF) % 56, *z = az * (1 << FORT_LOG) + 36 + (int)(h >> 12 & 0xFFFF) % 56;
    return h % 2 == 0;
}

/* The column (dx, dz) from its middle. */
static void fort_column(uint8_t *col, int dx, int dz)
{
    const int ax = absi(dx), az = absi(dz), f = FORT_FLOOR;
    const int along = ax > az ? ax : az, across = ax > az ? az : ax;
    const int hall = along <= 6, tower = along >= 26 && along <= FORT_OUT && across <= 3, bridge = along <= 28 && across <= 2;
    if (!hall && !tower && !bridge)
        return;
    const int edge = hall ? along == 6 : tower ? along == 26 || along == FORT_OUT || across == 3 : across == 2;
    const int high = hall ? 5 : 4;
    col[f] = B_EMBER_BRICKS;
    if (hall || tower) {
        const int door = across <= 1 && (hall || along == 26);
        for (int y = 1; y <= high; y++)
            col[f + y] = edge && !(door && y <= 3) && !(y == 3 && across % 3 == 0 && !door && along != 26) ? B_EMBER_BRICKS : B_AIR;
        col[f + high + 1] = B_EMBER_BRICKS;
        if (edge && across % 2)
            col[f + high + 2] = B_EMBER_BRICKS;
    } else {
        for (int y = 1; y <= high; y++)
            col[f + y] = edge && y <= 1 + (along % 4 == 0) ? B_EMBER_BRICKS : B_AIR;
    }
    if ((hall && ax == 4 && dz == dx) || (tower && dx < 0 && along == 31 && across == 0))
        col[f + 1] = B_CHEST;
    if (tower && dx >= 28 && dx <= 30 && across >= 1 && across <= 2)     /* two beds of wart in the eastern one (2.8) */
        col[f + 1] = B_ASH_SAND, col[f + 2] = raw_of((Block)(S_WART + (dx * 5 + dz * 7 + 21) % WART_STAGES));
    /* what it stands on */
    if (hall ? ax >= 5 && az >= 5 : tower ? (along <= 27 || along >= 31) && across >= 2 : along % 10 >= 6 && along % 10 <= 7)
        for (int y = f - 1; y > 1 && (col[y] == B_AIR || col[y] == B_LAVA); y--)
            col[y] = B_EMBER_BRICKS;
}

static void ember_fortress(Gen *g)
{
    int fx, fz;
    if (!worldgen_fortress(g->w->seed, g->x0 >> FORT_LOG, g->z0 >> FORT_LOG, &fx, &fz) || g->x0 > fx + FORT_OUT ||
        g->x0 + CHUNK <= fx - FORT_OUT || g->z0 > fz + FORT_OUT || g->z0 + CHUNK <= fz - FORT_OUT)
        return;
    for (int x = g->x0; x < g->x0 + CHUNK; x++)
        for (int z = g->z0; z < g->z0 + CHUNK; z++)
            fort_column(g->w->blocks + WIDX(x, 0, z), x - fx, z - fz);
}

#include "keep_gen.h"

static void ember_second(Gen *g)
{
    ember_ores(g);
    ember_deep_ore(g);
    ember_hanging(g);
    ember_stalks(g);
    if (land_kind >= LAND_WILDS)
        ember_pillars(g);
    ember_fortress(g);
    ember_keeps(g);
    if (land_kind >= LAND_WILDS)
        ember_sprouts(g);
}

/* ---- making chunks, in two halves ----
 *
 * The first half: the chunk's slot is emptied (not readable while made), then the land,
 * its ore and the cave fields' samples (the surface), or the first half of its columns
 * (the Netherglow). The second: the rest, in the same order as one go would do it,
 * so the chunk comes out the same. cg and the samples and tables above hold what the second
 * half needs between the two. */
static Gen cg;               /* the chunk being made */

#include "deeps_gen.h"
#include "under_gen.h"
#include "end_gen.h"

static void chunk_first(World *w, int cx, int cz)
{
    w->slot_cx[cx & (SLOTS - 1)][cz & (SLOTS - 1)] = NO_CHUNK;   /* not readable while made */
    w->slot_cz[cx & (SLOTS - 1)][cz & (SLOTS - 1)] = NO_CHUNK;
    cg.w = w, cg.seed = w->seed, cg.cx = cx, cg.cz = cz, cg.x0 = cx * CHUNK, cg.z0 = cz * CHUNK;
    cg.low = w->realm == REALM_DEEPS ? DEEP_BOTH : WORLD_H;
    if (w->realm == REALM_HOLLOW) {
        cg.seed = w->seed ^ HOLLOW_SALT;
        hollow_first(&cg);
        return;
    }
    if (w->realm == REALM_EMBER) {
        cg.seed = w->seed ^ EMBER_SALT;
        ember_first(&cg);
        return;
    }
    if (w->realm == REALM_END) {
        cg.seed = w->seed ^ END_SALT;
        end_make(&cg);
        return;
    }
    /* the land's noise for the whole chunk at once (the same as column() gives) */
    static int n[CHUNK][CHUNK][FIELDS] __attribute__((aligned(32)));
    const int n_grids = grids();
    const Grid *const gr = grid();
    for (int i = 0; i < n_grids; i++)
        noise2_field(cg.seed + gr[i].add, cg.x0, cg.z0, gr[i].cl, &n[0][0][i]);
    const Village *const vil = village_at(cg.seed, cg.x0, cg.z0);
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            const int x = cg.x0 + lx, z = cg.z0 + lz;
            const int *const v = n[lx][lz];
            Col c = land_mix(v);
            if (vil)
                c.h = village_ground(vil, x, z, c.h);
            cg.h[lx][lz] = (uint8_t)c.h, cg.region[lx][lz] = (uint8_t)c.region;
            cg.roof[lx][lz] = v[G_RF4] > 7000 && !vil ? 0 : 3;     /* as cave_roof */
            fill_column(w->blocks + WIDX(x, 0, z), c, v[G_SL3], v[G_FL4]);
        }
    place_ores(&cg);
    if (land_kind >= LAND_DEEP)
        rock_pockets(&cg, 0, 0, WORLD_H), slate_ores(&cg, 0, 0, DEEP_BOTH), deep_samples(&cg, 0);
    else
        cave_samples_chunk(&cg);
}

#include "temple_gen.h"

/* What stands on the land and in it. For the Deeps only what can reach down into the layers they
 * share: trees and plants on high ground can't. */
static void land_second(Gen *g)
{
    if (land_kind >= LAND_DEEP)
        deep_carve(g, 0), ravines(g, 0);
    else
        cave_columns(g, 0, 4);
    int least = WORLD_H;
    for (int i = 0; i < CHUNK * CHUNK; i++)
        least = g->h[i / CHUNK][i % CHUNK] < least ? g->h[i / CHUNK][i % CHUNK] : least;
    if (least - 4 < g->low)
        plant_small(g), plant_trees(g);
    const Village *const vil = village_at(g->seed, g->x0, g->z0);
    if (vil)
        village_build(vil, g->w->blocks, g->x0, g->z0, g->h);
    else
        build_site(g);
    temple_build(g);
}

static void no_plant(World *w, int x, int y, int z, Block b) { (void)w, (void)x, (void)y, (void)z, (void)b; }

static void chunk_second(World *w)
{
    if (w->realm == REALM_HOLLOW) {
        hollow_second(&cg);
    } else if (w->realm == REALM_EMBER) {
        ember_second(&cg);
    } else if (w->realm != REALM_END) {
        land_second(&cg);
        if (w->realm == REALM_DEEPS) {
            worldgen_sea(w, cg.cx, cg.cz, no_plant);          /* (the coral on a deep bed stands in the layers both share) */
            deeps_make(&cg);
        } else if (land_kind >= LAND_DEEP)
            under_make(&cg, 0);
    }
    const int cx = cg.cx, cz = cg.cz;
    w->slot_cx[cx & (SLOTS - 1)][cz & (SLOTS - 1)] = cx;
    w->slot_cz[cx & (SLOTS - 1)][cz & (SLOTS - 1)] = cz;
    world_apply_edits(w, cx, cz);
    world_refresh_chunk(w, cx, cz);
    w->chunks_made++;
}

/* One bed in each SEA_CELL square, whole within it: a reef in warm water, a forest of kelp in cool, or a meadow. */
#define SEA_CELL 20
void worldgen_sea(World *w, int cx, int cz, void (*put)(World *w, int x, int y, int z, Block b))
{
    enum { BARE_SAND, REEF, KELP, MEADOW };
    int known = 0, ax = 0, az = 0, kind = 0, mx = 0, mz = 0, size = 0;
    for (int x = cx * CHUNK; x < (cx + 1) * CHUNK; x++)
        for (int z = cz * CHUNK; z < (cz + 1) * CHUNK; z++) {
            uint8_t *const col = w->blocks + WIDX(x, 0, z);
            if (col[SEA_LEVEL] != B_WATER || col[SEA_LEVEL - 1] != B_WATER)
                continue;
            int h = SEA_LEVEL - 2;
            while (h > 1 && col[h] == B_WATER)
                h--;
            const uint8_t on = col[h];
            const int deep = SEA_LEVEL - h;
            if (on != B_SAND && on != B_GRAVEL && on != B_CLAY && on != B_DIRT && on != B_MUD && on != B_STONE && on != B_RED_SAND)
                continue;
            const int qx = (x - (x % SEA_CELL + SEA_CELL) % SEA_CELL) / SEA_CELL, qz = (z - (z % SEA_CELL + SEA_CELL) % SEA_CELL) / SEA_CELL;
            if (!known || qx != ax || qz != az) {
                const uint32_t q = hash3(w->seed + 900, qx, 0, qz);
                known = 1, ax = qx, az = qz;
                size = 5 + (int)(q >> 8) % 4, mx = qx * SEA_CELL + 9 + (int)(q >> 12) % 3, mz = qz * SEA_CELL + 9 + (int)(q >> 16) % 3;
                kind = BARE_SAND;
                if (q % 100 < 72) {
                    const int r = worldgen_region(w->seed, mx, mz);
                    const int warm = r == REGION_DRY || r == REGION_CANYON || r == REGION_SAVANNA || r == REGION_RAINFOREST || r == REGION_COAST;
                    kind = (q >> 20) % 3 == 0 ? MEADOW : warm ? REEF : KELP;
                }
            }
            const uint32_t q = hash3(w->seed + 901, x, 0, z);
            const int dx = x - mx, dz = z - mz, in = dx * dx + dz * dz < size * size - (int)(q >> 24) % (3 * size);
            const int is = in ? kind : BARE_SAND, roll = (int)(q % 100);
            int y = h + 1;
            if (is == REEF && deep >= 3) {
                const int colour = (int)(hash3(w->seed + 902, x >> 1, 0, z >> 1) % CORALS);
                if (roll < 34)
                    for (const int top = h + 1 + (int)(q >> 8) % (deep > 5 ? 4 : deep > 3 ? 2 : 1); y <= top; y++)
                        col[y] = (uint8_t)(B_CORAL + colour);
                if (roll < 48 && (roll & 3))
                    put(w, x, y, z, (Block)(S_CORAL + (roll & 4 ? colour : (int)(q >> 12) % CORALS)));
                else if (roll >= 90)
                    put(w, x, y, z, S_SEAGRASS);
            } else if (is == KELP && deep >= 4 && roll < 9) {
                const int top = h + 2 + (int)(q >> 8) % (deep - 2);
                for (; y < top; y++)
                    put(w, x, y, z, S_KELP);
                put(w, x, y, z, S_KELP_TOP);
            } else if (roll < (is == MEADOW ? 30 : is == KELP ? 20 : 3)) {
                if (deep >= 4 && roll % 4 == 0)
                    put(w, x, y, z, S_SEA_TALL), put(w, x, y + 1, z, S_SEA_TALL_TOP);
                else
                    put(w, x, y, z, S_SEAGRASS);
            }
        }
}

#define LATE_MOST 700                    /* of one chunk */
static struct { int16_t n; uint8_t xz[LATE_MOST], y[LATE_MOST]; Block b[LATE_MOST]; int cx, cz; } late;

void worldgen_late(int x, int y, int z, Block b)
{
    const int cx = x >> CHUNK_LOG, cz = z >> CHUNK_LOG;
    if (late.cx != cx || late.cz != cz)
        late.cx = cx, late.cz = cz, late.n = 0;
    if (late.n < LATE_MOST)
        late.xz[late.n] = (uint8_t)((x & (CHUNK - 1)) << 4 | (z & (CHUNK - 1))), late.y[late.n] = (uint8_t)y, late.b[late.n++] = b;
}

void worldgen_put_late(World *w, int cx, int cz, void (*put)(World *w, int x, int y, int z, Block b))
{
    for (int i = 0; i < late.n && late.cx == cx && late.cz == cz; i++) {
        const int x = cx * CHUNK + (late.xz[i] >> 4), z = cz * CHUNK + (late.xz[i] & 15);
        if (w->blocks[WIDX(x, late.y[i], z)] == B_AIR)          /* (else something was built over it) */
            put(w, x, late.y[i], z, late.b[i]);
    }
    late.n = 0;
}

void worldgen_chunk(World *w, int cx, int cz)
{
    w->half = 0;
    chunk_first(w, cx, cz);
    chunk_second(w);
}

int world_stream_busy(const World *w) { return w->half; }

/* Chunks this near the player's (chunk distance squared) are made whole at once: they hold
 * every block within 64 of the player (worldgen's START_CHUNKS), so the rays' VIEW_SURE
 * (render.c, render_view). */
#define NEAR_D2 25

int world_stream(World *w, int x, int z, int max)
{
    const int pcx = chunk_of(x), pcz = chunk_of(z);
    int made = 0;
    if (w->hand_built)
        return 0;
    if (w->half) {
        w->half = 0;
        if (cg.w == w) {                    /* (the tables are this world's: finish it) */
            chunk_second(w);
            made++;
        }
        if (max == 1)
            return made;
    }
    while (made < max) {
        int best = -1, bx = 0, bz = 0;
        for (int dx = -SLOTS / 2; dx < SLOTS / 2; dx++)
            for (int dz = -SLOTS / 2; dz < SLOTS / 2; dz++) {
                const int cx = pcx + dx, cz = pcz + dz;
                if (w->slot_cx[cx & (SLOTS - 1)][cz & (SLOTS - 1)] == cx &&
                    w->slot_cz[cx & (SLOTS - 1)][cz & (SLOTS - 1)] == cz)
                    continue;
                const int d = dx * dx + dz * dz;
                if (best < 0 || d < best)
                    best = d, bx = cx, bz = cz;
            }
        if (best < 0)
            break;
        if (max == 1 && best > NEAR_D2) {  /* a frame's share: half now, half next frame */
            chunk_first(w, bx, bz);
            w->half = 1;
            break;
        }
        worldgen_chunk(w, bx, bz);
        made++;
    }
    return made;
}

int world_stream_on(World *w, int x, int z, int ahead_x, int ahead_z)
{
    if (w->hand_built)
        return 0;
    if (w->half)
        return world_stream(w, x, z, 1);
    const int pcx = chunk_of(x), pcz = chunk_of(z), acx = chunk_of(ahead_x), acz = chunk_of(ahead_z);
    int best = -1, bx = 0, bz = 0;
    for (int cx = pcx - SLOTS / 2; cx < pcx + SLOTS / 2; cx++)
        for (int cz = pcz - SLOTS / 2; cz < pcz + SLOTS / 2; cz++) {
            if (w->slot_cx[cx & (SLOTS - 1)][cz & (SLOTS - 1)] == cx && w->slot_cz[cx & (SLOTS - 1)][cz & (SLOTS - 1)] == cz)
                continue;
            const int d = (cx - acx) * (cx - acx) + (cz - acz) * (cz - acz), near = (cx - pcx) * (cx - pcx) + (cz - pcz) * (cz - pcz) <= 5;
            if (best < 0 || (near ? 0 : d + 1) < best)     /* (what is round you, before all else) */
                best = near ? 0 : d + 1, bx = cx, bz = cz;
        }
    if (best < 0)
        return 0;
    worldgen_chunk(w, bx, bz);
    return 1;
}

void world_stream_near(World *w, int x, int z)
{
    const int cx = chunk_of(x), cz = chunk_of(z);
    for (int r = 0; r <= 2; r++)
        for (int dx = -r; dx <= r; dx++)
            for (int dz = -r; dz <= r; dz++)
                if ((dx == -r || dx == r || dz == -r || dz == r) && !world_loaded(w, (cx + dx) * CHUNK, (cz + dz) * CHUNK))
                    worldgen_chunk(w, cx + dx, cz + dz);
}

/* The first column, on a widening square of steps of 8 out from 0, 0, that is temperate
 * dry land a little above the sea: the world starts there. */
static void start_column(uint32_t seed, int *sx, int *sz)
{
    for (int r = 0; r < 400; r++)
        for (int i = -r; i <= r; i++)
            for (int k = -r; k <= r; k++) {
                if (i != -r && i != r && k != -r && k != r)
                    continue;
                Col c = column(seed, i * 8, k * 8);
                if (c.region == REGION_TEMPERATE && c.h > SEA_LEVEL + 2 && c.h < 40) {
                    *sx = i * 8, *sz = k * 8;
                    return;
                }
            }
    *sx = *sz = 0;
}

static void start(World *w, uint32_t seed)
{
    w->seed = seed;
    w->top = 0;
    w->hand_built = 0;
    w->half = 0;
    w->chunks_made = 0;
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            w->slot_cx[i][k] = w->slot_cz[i][k] = NO_CHUNK;
    start_column(seed, &w->spawn_x, &w->spawn_z);
}

/* A new or reloaded window makes only the chunks nearest the player before the first frame:
 * the 81 of the 256 whose chunk lies within 5 of the player's (by chunk distance squared,
 * <= 25), which holds every block within 64 of the player wherever in its chunk the player
 * stands. Rays reach 48. The rest
 * come one a frame from game_update, nearest first, so the made area grows outward far
 * quicker than anyone walks (a ring of chunks a second or two; walking 16 blocks takes 3.7 s).
 * Start-up on the calculator: 256 chunks took 1.33 s. */
#define START_CHUNKS 81

void worldgen(World *w, uint32_t seed)
{
    for (int r = REALMS - 1; r >= 0; r--) {      /* (the surface last: the one in use) */
        world_to_realm(w, r);
        for (int i = 0; i < w->n_edits; i++)
            w->edits[i].n = 0;           /* a new world: no changes from the old one */
    }
    start(w, seed);
    world_stream(w, w->spawn_x, w->spawn_z, START_CHUNKS);
}

void worldgen_at(World *w, uint32_t seed, int x, int z)
{
    start(w, seed);
    world_stream(w, x, z, START_CHUNKS);
}

int world_ground(const World *w, int x, int z)
{
    for (int y = WORLD_H - 1; y >= 0; y--) {
        Block b = world_get(w, x, y, z);
        if (b != B_AIR && !block_plant(b))
            return y;
    }
    return -1;
}

void world_spawn(const World *w, fix *px, fix *py, fix *pz)
{
    /* walk outward from the start in growing squares until a dry, clear grass block */
    for (int r = 0; r < 64; r++)
        for (int dx = -r; dx <= r; dx++)
            for (int dz = -r; dz <= r; dz++) {
                if (dx != -r && dx != r && dz != -r && dz != r)
                    continue;
                int x = w->spawn_x + dx, z = w->spawn_z + dz;
                int g = world_ground(w, x, z);
                if (g > SEA_LEVEL && world_get(w, x, g, z) == B_GRASS &&
                    world_get(w, x, g + 1, z) == B_AIR && world_get(w, x, g + 2, z) == B_AIR) {
                    *px = FIX(x) + FIX_ONE / 2;
                    *py = FIX(g + 1);
                    *pz = FIX(z) + FIX_ONE / 2;
                    return;
                }
            }
    *px = FIX(w->spawn_x) + FIX_ONE / 2;
    *py = FIX(WORLD_H - 2);
    *pz = FIX(w->spawn_z) + FIX_ONE / 2;
}

int worldgen_loot(uint32_t seed, int realm, int x, int y, int z)
{
    if (realm == REALM_HOLLOW)
        return LOOT_HOLLOW;
    if (realm == REALM_EMBER) {
        int mx, mz;
        if (worldgen_ember_place(seed, x, z, &mx, &mz) != EMBER_HOLD)
            return LOOT_EMBER;
        return x < mx && z < mz ? LOOT_VAULT : LOOT_HOLD;      /* (the treasury's own) */
    }
    City c;
    if (realm == REALM_END)
        return worldgen_city(seed, x, z, CITY_NEAR, &c) ? LOOT_FAR_CITY : LOOT_END;
    if (realm == REALM_DEEPS)
        return worldgen_under_place(seed, x, y - DEEP_UP, z);
    const Village *v = village_at(seed, x, z);
    if (!v && land_kind >= LAND_DEEP && y >= DEEP_BOTH && worldgen_under_place(seed, x, y, z) != LOOT_WILD)
        return worldgen_under_place(seed, x, y, z);
    const int plot = v ? village_plot(v, x, z) : -1;
    Site s;
    if (land_kind >= LAND_LUSH && !v && site_in(seed, x >> SITE_LOG, z >> SITE_LOG, &s) && s.kind >= SITE_PYRAMID && s.kind != SITE_SNOW_HUT && s.kind != SITE_BURIED)
        return s.kind == SITE_WRECK ? LOOT_WRECK : s.kind == SITE_MANSION ? LOOT_MANSION : LOOT_TREASURE;
    return plot == PLOT_STORE ? LOOT_STORE : plot == PLOT_FORGE ? LOOT_FORGE : plot >= 0 ? LOOT_HOME : LOOT_WILD;
}
