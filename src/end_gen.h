/* ---- the World's End (2.7): pale islands in an empty sky; part of worldgen.c ----
 *
 * One great island round (0, 0) with eight dark pillars in a ring, on each a crystal (dragon.c),
 * and the fountain in the middle that becomes the way home; far off, small islands, one in a
 * cell of 48 x 48, some with a violet tower and a chest. Under it all, at the bottom of the
 * window, lies the void: what falls into it is gone. No day, no weather, no rock over it. */
#define END_SALT 0x0E4D27u
#define END_R 44                       /* the great island, give or take 6 */
#define END_CELL 48
#define END_GAP 92                     /* the small ones begin this far out */
#define END_TOWER 11                   /* a tower's three floors: 5, 5 and an open top */

static int end_sqrt(int v)             /* rounded down */
{
    int r = 0;
    for (int b = 1 << 12; b; b >>= 1)
        if ((r + b) * (r + b) <= v)
            r += b;
    return r;
}

typedef struct { int x, z, r, top, tower; } Isle;

/* the small island of cell (cx, cz), if it has one */
static int end_isle(uint32_t es, int cx, int cz, Isle *o)
{
    const uint32_t h = hash3(es + 7, cx, 0, cz);
    if (h % 8u < 3u)
        return 0;
    o->r = 8 + (int)(h >> 4) % 13;
    const int room = END_CELL - 2 * o->r - 3;
    o->x = cx * END_CELL + o->r + 2 + (int)(h >> 9) % room, o->z = cz * END_CELL + o->r + 2 + (int)(h >> 17) % room;
    o->top = 22 + (int)(h >> 24) % 13;
    o->tower = o->r >= 13 && (h >> 28) % 2u;
    return abs(o->x) < WORLD_LIMIT && abs(o->z) < WORLD_LIMIT && (abs(o->x) > END_GAP || abs(o->z) > END_GAP);
}

/* an island's column d blocks (in sixteenths) from its middle, r its reach there: its rock is lo to hi - 1 */
static int end_rock(int d16, int r16, int top, int thick, int n, int *lo, int *hi)
{
    if (d16 >= r16)
        return 0;
    const int t = 256 - (int)((int64_t)d16 * d16 * 256 / ((int64_t)r16 * r16));       /* 256 in the middle, 0 at the rim */
    *hi = top - (t < 20);
    *lo = *hi - 1 - (thick * t + n * t / 40) / 256;
    *lo = *lo < 3 ? 3 : *lo;
    return *lo < *hi;
}

static void end_column(uint8_t *col, uint32_t es, int x, int z)
{
    int lo, hi;
    memset(col, B_AIR, WORLD_H);
    col[0] = B_VOID;
    const int d2 = x * x + z * z;
    const int n4 = noise2(es + 2, x, z, 2);
    if (d2 < (END_R + 8) * (END_R + 8)) {
        const int r16 = END_R * 16 + noise2(es + 1, x, z, 4) * 96 / 16384, d16 = end_sqrt(d2 * 256);
        /* (level where you fight: only its outer half rises and falls) */
        const int up = d2 < 24 * 24 ? 0 : noise2(es + 3, x, z, 4) * 3 / 16384;
        if (end_rock(d16, r16, END_FLOOR + up, 19, n4 / 64, &lo, &hi))
            memset(col + lo, B_PALE_STONE, (size_t)(hi - lo));
    }
}

/* the towers' columns, (dx, dz) from their middles: violet walls, a lantern to a floor, a chest at the top */
static void end_tower(Gen *g, const Isle *o)
{
    for (int dx = -4; dx <= 4; dx++)
        for (int dz = -4; dz <= 4; dz++) {
            const int a = abs(dx), b = abs(dz), x = o->x + dx, z = o->z + dz, wall = a == 3 || b == 3;
            if (!in_chunk(g, x, z))
                continue;
            if (a == 4 || b == 4) {                    /* only the brim round its top */
                if (a != b)
                    gset(g, x, o->top + END_TOWER - 1, z, B_VIOLET);
                if (a != b && !((dx + dz) & 1))
                    gset(g, x, o->top + END_TOWER, z, B_VIOLET);
                continue;
            }
            gset(g, x, o->top - 1, z, B_VIOLET), gset(g, x, o->top - 2, z, B_PALE_STONE);
            for (int y = 0; y < END_TOWER - 1; y++) {
                const int door = dz == -3 && !dx && y < 2, window = (dx == 0 || dz == 0) && y % 5 == 2 && y > 2;
                gset(g, x, o->top + y, z, wall && !door ? (window ? B_GLASS : (a == 3 && b == 3) ? B_OBSIDIAN : B_VIOLET)
                                        : !wall && y == 4 && !(dx == 2 && !dz) ? B_VIOLET : B_AIR);
            }
            if (!(dx == 2 && !dz) && !wall)
                gset(g, x, o->top + END_TOWER - 1, z, B_VIOLET);
            if (wall)
                gset(g, x, o->top + END_TOWER - 1, z, B_VIOLET);
        }
    for (int y = 0; y < END_TOWER; y++)
        gset(g, o->x + 2, o->top + y, o->z, S_LADDER + SIDE_E);
    gset(g, o->x - 2, o->top, o->z + 2, B_LANTERN), gset(g, o->x - 2, o->top + 5, o->z + 2, B_LANTERN);
    gset(g, o->x - 2, o->top + 5, o->z, B_CHEST);
    gset(g, o->x - 3, o->top + END_TOWER, o->z - 3, B_LANTERN), gset(g, o->x + 3, o->top + END_TOWER, o->z + 3, B_LANTERN);
}

int worldgen_end_pillar(uint32_t seed, int i, int *x, int *y, int *z)
{
    static const int8_t AT[END_PILLARS][2] = {{27, 0}, {19, 19}, {0, 27}, {-19, 19}, {-27, 0}, {-19, -19}, {0, -27}, {19, -19}};
    const uint32_t h = hash3((seed ^ END_SALT) + 11, 0, 0, 0);
    const int k = ((h & 1 ? 3 : 5) * i + (int)(h >> 4)) & (END_PILLARS - 1);      /* (each height once) */
    *x = AT[i][0], *z = AT[i][1], *y = 42 + k * 2;
    return k < 3 ? 2 : 3;
}

int worldgen_end_floor(uint32_t seed, int x, int z)
{
    static uint8_t col[WORLD_H];
    end_column(col, seed ^ END_SALT, x, z);
    int y = WORLD_H - 1;
    while (y > 0 && !col[y])
        y--;
    return y ? y + 1 : -1;
}

#include "city_gen.h"

static void end_make(Gen *g)
{
    const uint32_t es = g->seed;
    for (int x = g->x0; x < g->x0 + CHUNK; x++)
        for (int z = g->z0; z < g->z0 + CHUNK; z++)
            end_column(g->w->blocks + WIDX(x, 0, z), es, x, z);
    for (int cx = floordiv(g->x0, END_CELL); cx <= floordiv(g->x0 + CHUNK - 1, END_CELL); cx++)
        for (int cz = floordiv(g->z0, END_CELL); cz <= floordiv(g->z0 + CHUNK - 1, END_CELL); cz++) {
            Isle o;
            City c;
            if (!end_isle(es, cx, cz, &o) || worldgen_city(g->w->seed, o.x, o.z, CITY_REACH + o.r + 6, &c) || o.x + o.r + 4 < g->x0 || o.x - o.r - 4 >= g->x0 + CHUNK ||
                o.z + o.r + 4 < g->z0 || o.z - o.r - 4 >= g->z0 + CHUNK)
                continue;
            for (int x = g->x0; x < g->x0 + CHUNK; x++)
                for (int z = g->z0; z < g->z0 + CHUNK; z++) {
                    int lo, hi;
                    const int d16 = end_sqrt(((x - o.x) * (x - o.x) + (z - o.z) * (z - o.z)) * 256);
                    if (d16 < o.r * 16 && end_rock(d16, o.r * 16 - 16 + noise2(es + 1, x, z, 3) * 16 / 16384, o.top, o.r * 3 / 4, noise2(es + 2, x, z, 2) / 64, &lo, &hi))
                        memset(g->w->blocks + WIDX(x, lo, z), B_PALE_STONE, (size_t)(hi - lo));
                }
            if (o.tower)
                end_tower(g, &o);
            const uint32_t h = hash3(es + 31, cx, 0, cz);
            for (int k = 0; k < (int)(h & 3) && land_kind >= LAND_HOMES && o.r >= 11; k++) {
                const int a = 6 + (int)(h >> (4 + k)) % 2, away = k == 1 ? -a : a, across = (int)(h >> (8 + 3 * k)) % 7 - 3;
                void_plant_at(g, o.x + (k & 1 ? across : away), o.top, o.z + (k & 1 ? away : across), h >> (6 + k));
            }
        }
    City c;
    if (worldgen_city(g->w->seed, g->x0 + CHUNK / 2, g->z0 + CHUNK / 2, CITY_REACH + CHUNK / 2, &c))
        city_build(g, &c), city_plants(g, &c);
    if (abs(g->x0 + CHUNK / 2) > END_R + 12 || abs(g->z0 + CHUNK / 2) > END_R + 12)
        return;
    for (int i = 0; i < END_PILLARS; i++) {
        int px, py, pz;
        const int r = worldgen_end_pillar(g->w->seed, i, &px, &py, &pz);
        for (int dx = -r; dx <= r; dx++)
            for (int dz = -r; dz <= r; dz++)
                for (int y = END_FLOOR - 6; dx * dx + dz * dz <= r * r + 1 && y < py; y++)
                    gset(g, px + dx, y, pz + dz, B_OBSIDIAN);
        gset(g, px, py - 1, pz, B_BEDROCK);
    }
    /* the fountain: a bowl of bedrock, dry until the dragon is beaten, and the post in it */
    for (int dx = -3; dx <= 3; dx++)
        for (int dz = -3; dz <= 3; dz++) {
            const int d2 = dx * dx + dz * dz;
            if (d2 <= 10)
                gset(g, dx, END_FLOOR - 1, dz, B_BEDROCK);
            if (d2 <= 10 && d2 > 5)
                gset(g, dx, END_FLOOR, dz, B_BEDROCK);
        }
    for (int y = 0; y < 4; y++)
        gset(g, 0, END_FLOOR + y, 0, B_BEDROCK);
    for (int s = 0; s < 4; s++)
        gset(g, s == SIDE_W ? 1 : s == SIDE_E ? -1 : 0, END_FLOOR + 2, s == SIDE_N ? 1 : s == SIDE_S ? -1 : 0, (Block)(S_TORCH + 1 + s));
    /* where you arrive */
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++) {
            gset(g, END_X + dx, END_FLOOR - 1, END_Z + dz, B_OBSIDIAN);
            for (int y = END_FLOOR; y < END_FLOOR + 5; y++)
                gset(g, END_X + dx, y, END_Z + dz, B_AIR);
        }
}
