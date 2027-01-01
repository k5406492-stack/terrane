/* The raiders' mansion (3.1, in worlds of LAND_TRIALS on); part of worldgen.c, a building like the others (SITE_MANSION).
 *
 * One in each square of 24 x 24 areas that has dark woods level enough for it, alone in its area. 48 wide, 40 deep, its
 * front towards v = 0 (mirrored by the seed), three floors of 6 and a roof. Each floor has a passage from side to side;
 * before and behind it lie five rooms each, some of them two, one behind the other. The middle ones are the great
 * hall, the gallery round it and the captain's rooms, and behind them the stairs. Two of the small ones have no door.
 * Who lives there stands on marks in the floor (mansion.c): a mark that is gone means nobody comes there any more. */
#include "animals.h"                        /* WOOL_* */
#define MANSION_WIDE 48
#define MANSION_DEEP 40
#define MANSION_HIGH 24
#define MANSION_FLOOR 6
#define MANSION_AREAS 24
#define YARD 3                            /* in front of the door the ground is led up to it */
enum { IN_DINING, IN_BOOKS, IN_CHESS, IN_TOADSTOOLS, IN_GARDEN, IN_ALTAR, IN_WEBS, IN_FORGE, IN_BIG,
       IN_BED = IN_BIG, IN_MAPS, IN_BREWING, IN_WOOL, IN_STUDY, IN_STORE, IN_KITCHEN, IN_PRISON, IN_CHESTS, IN_CRYSTAL, IN_CAPTAIN, IN_NONE };

typedef struct { uint8_t near, far; } Bay;       /* what is in it; far: IN_NONE if it is one room */
typedef struct { uint32_t seed; unsigned age; int cx, cz, known, has; Mansion m; Bay bay[3][8]; } Manor;

static void manor_rooms(Manor *e)
{
    const uint32_t q = e->m.q;
    static const uint8_t SMALL[7] = {IN_BED, IN_MAPS, IN_BREWING, IN_WOOL, IN_STUDY, IN_STORE, IN_KITCHEN};
    for (int i = 0; i < 24; i++) {
        const int at = ((int)(q % 24) + i * 7) % 24;
        Bay *const b = &e->bay[at / 8][at % 8];
        b->far = IN_NONE;
        if (i == 0)
            b->near = IN_BED, b->far = IN_CHESTS;
        else if (i == 1)
            b->near = IN_STUDY, b->far = IN_CRYSTAL;
        else if (i == 2)
            b->near = IN_STORE, b->far = IN_PRISON;
        else if (i < 3 + IN_BIG)
            b->near = (uint8_t)(i - 3);
        else if (i % 4 == 3)
            b->near = (uint8_t)((q >> 8) + (uint32_t)i) % IN_BIG;
        else
            b->near = SMALL[((q >> 12) + (uint32_t)i) % 7], b->far = SMALL[((q >> 16) + (uint32_t)i * 2 + 1) % 7];
    }
}

static const Manor *manor_of(uint32_t seed, int cx, int cz)
{
    static Manor kept[16];
    Manor *const e = &kept[(cx & 3) | (cz & 3) << 2];
    if (e->known && e->seed == seed && e->cx == cx && e->cz == cz && e->age == village_age)
        return e;
    e->known = 1, e->seed = seed, e->cx = cx, e->cz = cz, e->age = village_age, e->has = 0;
    for (int k = 0; k < 160 && !e->has; k++) {
        const uint32_t q = hash3(seed + 850, cx, k, cz);
        const int ax = cx * MANSION_AREAS + (int)(q % MANSION_AREAS), az = cz * MANSION_AREAS + (int)((q >> 8) % MANSION_AREAS);
        const int x = ax * (1 << SITE_LOG) + 8, z = az * (1 << SITE_LOG) + 12;
        if (abs(x) > WORLD_LIMIT - 128 || abs(z) > WORLD_LIMIT - 128 || column(seed, x + 24, z + 20).region != REGION_DARK_WOODS)
            continue;
        int least = WORLD_H, most = 0;
        for (int i = 0; i < 12 && most - least <= 6; i++) {
            const int h = column(seed, x + i % 4 * 47 / 3, z + i / 4 * 39 / 2).h;
            least = h < least ? h : least, most = h > most ? h : most;
        }
        if (most - least > 6 || least <= SEA_LEVEL || (least + most + 1) / 2 + MANSION_HIGH >= WORLD_H - 2 || village_in_area(seed, ax, az))
            continue;
        e->has = 1, e->m = (Mansion){.x = x, .z = z, .y = (least + most + 1) / 2, .flip = (int)(q >> 16) & 3, .q = q * 0x9E3779B1u >> 4};
        manor_rooms(e);
    }
    return e;
}

static const Manor *manor_in_area(uint32_t seed, int rx, int rz)
{
    if (land_kind < LAND_TRIALS)
        return 0;
    const Manor *const e = manor_of(seed, floordiv(rx, MANSION_AREAS), floordiv(rz, MANSION_AREAS));
    return e->has && e->m.x >> SITE_LOG == rx && e->m.z >> SITE_LOG == rz ? e : 0;
}

int worldgen_mansion(uint32_t seed, int x, int z, int reach, Mansion *o)
{
    for (int i = 0; i < 4; i++) {
        const int qx = x + (i & 1 ? reach : -reach), qz = z + (i & 2 ? reach : -reach);
        const Manor *const e = manor_in_area(seed, qx >> SITE_LOG, qz >> SITE_LOG);
        if (e && x >= e->m.x - reach && x < e->m.x + MANSION_WIDE + reach && z >= e->m.z - reach && z < e->m.z + MANSION_DEEP + reach) {
            *o = e->m;
            return 1;
        }
    }
    return 0;
}

int worldgen_mansion_near(uint32_t seed, int x, int z, int *tx, int *tz)
{
    const int size = MANSION_AREAS << SITE_LOG, cx = floordiv(x, size), cz = floordiv(z, size);
    int64_t best = -1;
    if (land_kind < LAND_TRIALS)
        return 0;
    for (int r = 0; r <= 3; r++) {
        for (int i = -r; i <= r; i++)
            for (int k = -r; k <= r; k++) {
                const Manor *const e = i == -r || i == r || k == -r || k == r ? manor_of(seed, cx + i, cz + k) : 0;
                if (!e || !e->has)
                    continue;
                const int64_t dx = e->m.x + MANSION_WIDE / 2 - x, dz = e->m.z + MANSION_DEEP / 2 - z, d = dx * dx + dz * dz;
                if (best < 0 || d < best)
                    best = d, *tx = e->m.x + MANSION_WIDE / 2, *tz = e->m.z + MANSION_DEEP / 2;
            }
        if (best >= 0 && best <= (int64_t)(r * size) * (r * size))
            break;
    }
    return best >= 0;
}

void mansion_spot(const Mansion *m, int u, int v, int *x, int *z)
{
    *x = m->x + (m->flip & 1 ? MANSION_WIDE - 1 - u : u), *z = m->z + (m->flip & 2 ? MANSION_DEEP - 1 - v : v);
}

static int manor_side(const Mansion *m, int side)
{
    return m->flip & (side < SIDE_N ? 1 : 2) ? side_across(side) : side;
}

/* the walls between the bays, and the first and the last column of each */
static const int8_t BAY_WALL[6] = {0, 9, 19, 28, 38, 47};
static int bay_of(int u)
{
    int b = 0;
    while (b < 4 && u >= BAY_WALL[b + 1])
        b++;
    return b;
}

/* who is where: {u, floor, v, which} */
static const int8_t KEEPER[][4] = {{4, 0, 21, KEEPS_AXE}, {42, 0, 21, KEEPS_AXE}, {24, 0, 12, KEEPS_AXE}, {32, 0, 21, KEEPS_CALL},
                                   {9, 1, 21, KEEPS_AXE}, {38, 1, 21, KEEPS_AXE}, {24, 1, 21, KEEPS_CALL},
                                   {14, 2, 21, KEEPS_AXE}, {43, 2, 21, KEEPS_AXE}, {22, 2, 21, KEEPS_CALL}, {24, 2, 13, KEEPS_CALL}};
#define KEEPERS ((int)(sizeof KEEPER / sizeof *KEEPER))

/* the prison's place for its guard; the middle of bay (f, i)'s far room */
static void far_middle(int f, int i, int *u, int *y, int *v)
{
    const int b = (i & 3) + ((i & 3) > 1);
    *u = (BAY_WALL[b] + BAY_WALL[b + 1]) / 2, *v = i < 4 ? 7 : 35, *y = f * MANSION_FLOOR;
}

int worldgen_mansion_keeper(uint32_t seed, const Mansion *m, int i, int *x, int *y, int *z, int *what)
{
    if (i < KEEPERS) {
        mansion_spot(m, KEEPER[i][0], KEEPER[i][2], x, z), *y = m->y + KEEPER[i][1] * MANSION_FLOOR, *what = KEEPER[i][3];
        return 1;
    }
    const Manor *const e = manor_in_area(seed, m->x >> SITE_LOG, m->z >> SITE_LOG);
    for (int f = 0; i == KEEPERS && e && f < 3; f++)
        for (int k = 0; k < 8; k++)
            if (e->bay[f][k].far == IN_PRISON) {
                int u, v;
                far_middle(f, k, &u, y, &v);
                mansion_spot(m, u, v, x, z), *y += m->y, *what = KEEPS_GUARD;
                return 1;
            }
    return 0;
}

static int is_mark(int u, int f, int v)
{
    for (int i = 0; i < KEEPERS; i++)
        if (KEEPER[i][0] == u && KEEPER[i][1] == f && KEEPER[i][2] == v)
            return 1;
    return 0;
}

/* What stands in a room of kind `in` at p across (0 .. w - 1), q from its door (0 .. d - 1), y over the floor (0: the floor
 * itself); ahead: the side away from the door, low: the side p = 0 is at; r: a number of the room's own. */
static Block room_thing(int in, uint32_t r, int p, int q, int w, int d, int y, int ahead, int low)
{
    const int mid = w / 2, high_p = side_across(low), a = p < mid ? mid - 1 - p : p - mid, clear = a == 0 && q < 2;      /* (a: from the middle two) */
    const uint32_t h = (r ^ (uint32_t)(p * 7919 + q * 104729)) * 0x9E3779B1u >> 7;
    const Block floor = B_DARK_PLANKS;
    if (y == 5)
        return a == 0 && p == mid && (q == 3 || q == 11) && in != IN_WEBS ? B_LANTERN : B_AIR;
    switch (in) {
    case IN_DINING:
        if (y == 1 && a == 0 && q >= 4 && q <= 11)
            return slab_of(MAT_DARK, 1);
        if (y == 1 && a == 1 && q >= 4 && q <= 11 && q & 1)
            return stairs_of(MAT_DARK, p < mid ? low : high_p, 0);
        if (y == 2 && a == 0 && q % 3 == 2 && q >= 4 && q <= 11)
            return p == mid ? S_TORCH : B_AIR;
        return y == 1 && q == d - 1 && a > 1 ? p & 1 ? B_PUMPKIN : B_HAY : y ? B_AIR : floor;
    case IN_BOOKS:
        if (y >= 1 && y <= 3 && q % 3 == 2 && a >= 1 && q < d - 1)
            return B_BOOKSHELF;
        if (y == 1 && q == d - 1)
            return p == mid ? (Block)(S_LECTERN + side_across(ahead)) : a == 2 ? B_CHEST : B_AIR;
        return y == 1 && a == 0 && q > 1 && q < d - 1 ? S_RUG + WOOL_BLUE : y ? B_AIR : floor;
    case IN_CHESS:
        if (!y)
            return q && q < d - 1 ? (p + q) & 1 ? B_BLACK_WOOL : B_WOOL : floor;
        if ((q == 3 || q == d - 4) && p % 2 == 0 && y <= 1)
            return q == 3 ? B_QUARTZ : B_COAL_BLOCK;
        if ((q == 2 || q == d - 3) && p % 2 == 0 && a && y <= 2 + (a == 1))
            return q == 2 ? B_QUARTZ : B_COAL_BLOCK;
        return B_AIR;
    case IN_TOADSTOOLS: {
        if (!y)
            return q ? B_MOULD : floor;
        const int dx = p - 2, dz = q - 9, x = dx < 0 ? -dx : dx, z = dz < 0 ? -dz : dz;
        if (x <= 1 && z <= 1 && y == 4)
            return B_TOAD_CAP;
        if (!x && !z)
            return B_TOAD_STEM;
        return y == 1 && !clear && q > 1 && h % 3 == 0 ? (Block)(S_PLANT + (h >> 4 & 1 ? PLANT_TOAD_RED : PLANT_TOAD_BROWN)) : B_AIR;
    }
    case IN_GARDEN:
        if (!y)
            return q < 2 || a == 0 ? floor : a == 1 ? B_GRASS : q % 7 == 5 ? B_MOSS : B_WET_SOIL;
        if (y == 1 && q >= 2 && a >= 2 && q % 7 != 5)
            return q < 8 ? h % 3 ? B_MELON : B_AIR : h % 3 ? B_PUMPKIN : B_AIR;
        return B_AIR;
    case IN_ALTAR:
        if (q >= d - 4) {
            if (y == 1)
                return B_SLATE_TILES;
            if (q == d - 1 && y <= 4)
                return a >= 2 ? B_SLATE_BRICKS : y == 2 && p == mid ? B_CHEST : B_AIR;
            return y == 2 && q == d - 3 && a == 2 ? B_JACK : B_AIR;
        }
        if (y && a == 2 && q % 4 == 1)
            return y <= 4 ? B_SLATE_BRICKS : B_AIR;
        return q == d - 5 && y == 1 && a <= 1 ? slab_of(MAT_SLATE_TILES, 0) : y == 1 && a == 0 && q > 1 && q < d - 5 ? S_RUG + WOOL_RED : y ? B_AIR : floor;
    case IN_WEBS:
        if (y == 1 && q == d - 3 && p == mid)
            return B_CHEST;
        return y && q > 1 && !(a == 0 && y < 3) && h * (uint32_t)(y * 5 + 3) % 97 < 24 ? S_WEB : y ? B_AIR : h % 3 ? B_COBBLE : floor;
    case IN_FORGE:
        if (!y)
            return B_COBBLE;
        if (y == 1 && q >= d - 4 && q < d - 1 && a <= 2)          /* (a basin: nothing may drip through the floor) */
            return q == d - 3 && a <= 1 ? B_LAVA : B_BRICKS;
        if (y <= 2 && p == 0 && q >= 3 && q <= 6)
            return B_FURNACE;
        if (y == 1 && p == w - 1)
            return q == 3 ? S_ANVIL + 3 : q == 5 ? S_SMITHING : q == 7 ? B_CHEST : B_AIR;
        return B_AIR;
    case IN_BED:
        if (y == 1 && a == 2 && q == d - 2)
            return (Block)(S_BED_2 + 8 * (r & 1 ? 1 : 3) + ahead);
        if (y == 1 && a == 2 && q == d - 1)
            return (Block)(S_BED_2 + 8 * (r & 1 ? 1 : 3) + ahead + 4);
        if (y == 1 && q == d - 1 && a == 0)
            return p == mid ? B_CHEST : B_BOOKSHELF;
        return y == 1 && a <= 1 && q >= 2 && q <= 4 ? (Block)(S_RUG + (r & 1 ? WOOL_RED : WOOL_BLUE)) : y ? B_AIR : floor;
    case IN_MAPS:
        if (y == 1 && a <= 1 && q == 3)
            return S_MAPPING;
        if (y >= 1 && y <= 2 && q == d - 1 && a >= 2)
            return B_BOOKSHELF;
        return y == 1 && a >= 2 && q == 1 ? S_RUG + WOOL_WHITE : y == 1 && q == d - 1 && p == mid ? B_CHEST : y ? B_AIR : floor;
    case IN_BREWING:
        if (y == 1 && q == d - 1)
            return p % 2 == 0 ? slab_of(MAT_DARK, 1) : B_BOOKSHELF;
        if (y == 2 && q == d - 1)
            return p % 4 == 0 ? S_BREWER : p % 4 == 2 ? (Block)(S_POT + 1 + h % 6) : B_AIR;
        return y == 1 && p == w - 1 && q == 3 ? B_CHEST : y ? B_AIR : floor;
    case IN_WOOL: {
        static const uint8_t WOOLS_[6] = {B_WOOL, B_RED_WOOL, B_BLUE_WOOL, B_YELLOW_WOOL, B_GREEN_WOOL, B_BLACK_WOOL};
        return !y ? floor : a >= 2 && q && y <= (int)(h % 4) ? WOOLS_[(p / 2 + q / 2 + (int)(r & 7)) % 6] : B_AIR;
    }
    case IN_STUDY:
        if (y == 1 && q == 3 && a <= 1)
            return slab_of(MAT_DARK, 1);
        if (y == 1 && q == 4 && p == mid)
            return stairs_of(MAT_DARK, ahead, 0);
        if (y == 2 && q == 3 && p == mid - 2)
            return S_TORCH;
        return y && y <= 3 && q == d - 1 && a ? B_BOOKSHELF : y == 1 && q == d - 1 && p == mid ? B_CHEST : y ? B_AIR : floor;
    case IN_STORE:
        if (y == 1 && q == d - 1 && p == w - 1)
            return B_CHEST;
        return !y ? floor : a >= 2 && q && y <= (int)(h % 3) ? h >> 5 & 1 ? B_HAY : h >> 6 & 1 ? B_PLANKS : B_LOG : B_AIR;
    case IN_KITCHEN:
        if (!y)
            return B_COBBLE;
        if (y == 1 && q == d - 1)
            return p & 1 ? S_SMOKER : p == 2 ? B_FURNACE : slab_of(MAT_STONE, 1);
        return y == 1 && p == 0 && q >= 2 ? q == 4 ? B_CHEST : slab_of(MAT_DARK, 1) : B_AIR;
    case IN_PRISON:                                       /* bars, and who sits behind them */
        if (!y)
            return B_COBBLE;
        return y <= 4 && q == 1 ? S_FENCE : y == 1 && q == d - 1 && p == 0 ? B_HAY : B_AIR;
    case IN_CHESTS:
        return y == 1 && ((p == 0 || p == w - 1) && (q == 1 || q == d - 2)) ? B_CHEST : y == 1 && q == 3 && p == mid ? B_GOLD_BLOCK : y ? B_AIR : floor;
    case IN_CRYSTAL: {
        const int dx = p - mid, dz = q - 3, x = dx < 0 ? -dx : dx, z = dz < 0 ? -dz : dz, m = x > z ? x : z;
        if (m > 2 || y > 3)
            return y ? B_AIR : B_SLATE_TILES;
        return m == 2 || !y || y == 3 ? B_GLASS : m ? B_LAVA : B_CRYSTAL_BLOCK;
    }
    case IN_CAPTAIN:
        if (y == 1 && q == 7 && a <= 1)
            return slab_of(MAT_DARK, 1);
        if (y == 1 && q == 8 && p == mid)
            return stairs_of(MAT_DARK, ahead, 0);
        if (y == 2 && q == 7 && p == mid + 1)
            return S_TORCH;
        if (y && y <= 3 && (p == 0 || p == w - 1) && q >= 3 && q <= 9)
            return B_BOOKSHELF;
        if (y == 1 && p == 0 && (q == d - 2 || q == d - 1))
            return (Block)(S_BED_2 + 8 * 4 + ahead + (q == d - 1 ? 4 : 0));
        if (y == 1 && q == d - 1 && (p == w - 1 || p == w - 2))
            return p == w - 1 ? B_CHEST : B_GOLD_BLOCK;
        return y == 1 && a == 0 && q > 1 && q < 7 && q != 7 ? S_RUG + WOOL_BLACK : y ? B_AIR : floor;
    default:
        return y ? B_AIR : floor;
    }
}

/* (not every room has its chest) */
static Block room_or(int in, uint32_t r, int p, int q, int w, int d, int y, int ahead, int low)
{
    const Block b = room_thing(in, r, p, q, w, d, y, ahead, low);
    return b == B_CHEST && in != IN_CHESTS && in != IN_CAPTAIN && r >> 9 & 1 ? B_AIR : b;
}

/* the house's block over (u, v), y over the ground floor */
static Block manor_block(const Manor *e, int u, int v, int y)
{
    const Mansion *const m = &e->m;
    const int f = y / MANSION_FLOOR, k = y % MANSION_FLOOR, b = bay_of(u), edge = u == 0 || u == MANSION_WIDE - 1 || v == YARD || v == MANSION_DEEP - 1;
    const int ahead_front = manor_side(m, SIDE_N), ahead_back = manor_side(m, SIDE_S), low = manor_side(m, SIDE_W);
    const int wall_u = u == BAY_WALL[b] || u == MANSION_WIDE - 1, mid_u = (BAY_WALL[b] + BAY_WALL[b + 1] + 1) / 2;
    if (y > 3 * MANSION_FLOOR) {                         /* the roof: up by half a block a step */
        const int iu = u < MANSION_WIDE - 1 - u ? u : MANSION_WIDE - 1 - u, iv = v - YARD < MANSION_DEEP - 1 - v ? v - YARD : MANSION_DEEP - 1 - v;
        const int in = iu < iv ? iu : iv, halves = in + 1 > 9 ? 9 : in + 1, up = y - 3 * MANSION_FLOOR - 1;
        return up < halves / 2 ? B_DARK_PLANKS : up == halves / 2 && halves & 1 ? slab_of(MAT_DARK, 0) : B_AIR;
    }
    if (edge) {
        const int post = (v == YARD || v == MANSION_DEEP - 1) ? wall_u : v == YARD || v == 11 || v == 19 || v == 23 || v == 31;
        if (v == YARD && y >= 1 && y <= 4 && u >= 22 && u <= 25)          /* the door */
            return y == 4 ? B_DARK_LOG : u == 22 || u == 25 ? B_DARK_LOG : B_AIR;
        if (post || k == 0)
            return B_DARK_LOG;
        if (y == 1)
            return B_COBBLE;
        const int window = v == YARD || v == MANSION_DEEP - 1 ? (u == mid_u || u == mid_u - 1 || u == mid_u + 2 || u == mid_u - 3) && !(b == 2 && f == 0 && v == YARD) : v == 21 || v == 7 || v == 8 || v == 15 || v == 27 || v == 35;
        return window && k >= 2 && k <= 3 ? S_PANE : B_DARK_PLANKS;
    }
    if (y == 3 * MANSION_FLOOR)
        return B_DARK_PLANKS;
    const int front = v < 19, back = v > 23;
    if (v >= 20 && v <= 22) {                            /* the passage */
        if (!k)
            return is_mark(u, f, v) ? B_SLATE_TILES : !f && v == 21 ? B_RED_WOOL : B_DARK_PLANKS;
        if (f && k == 1 && v == 21 && !is_mark(u, f, v))
            return (Block)(S_RUG + (f == 1 ? WOOL_BLUE : WOOL_RED));
        if (k == 3 && v != 21 && wall_u)
            return (Block)(S_TORCH + 1 + (v == 20 ? manor_side(m, SIDE_N) : manor_side(m, SIDE_S)));
        return k == 5 && wall_u ? B_DARK_LOG : B_AIR;
    }
    if (b == 2 && back) {                                /* the stairs: from the ground floor at its low side, on from the next at the other */
        const int q = v - 24;
        if (v > 23 && u > 19 && u < 28) {
            const int one = f == 0 && u <= 22, two = f == 1 && u >= 25, i = q - 3;
            if (k && (one || two) && i >= 0 && i < MANSION_FLOOR && k == i + 1)
                return i < MANSION_FLOOR - 1 ? stairs_of(MAT_DARK, ahead_back, 0) : B_AIR;
            if (!k && ((f == 1 && u <= 22) || (f == 2 && u >= 25)) && q >= 3 && q <= 8)
                return q == 8 ? stairs_of(MAT_DARK, ahead_back, 0) : B_AIR;
            if (k == 1 && ((f == 1 && u == 23) || (f == 2 && u == 24)) && q >= 3 && q <= 8)
                return S_FENCE;
            if (k == 1 && ((f == 1 && u <= 22) || (f == 2 && u >= 25)) && q == 2)
                return S_FENCE;
            if (k == 5 && (u == 20 || u == 27) && (q == 0 || q == 12))
                return B_LANTERN;
            if (f == 0 && k == 1 && q == 12 && (u == 24 || u == 26))
                return u == 24 ? B_CHEST : B_JACK;
            return k ? B_AIR : B_DARK_PLANKS;
        }
    }
    if (b == 2 && front && f < 2 && u > 19 && u < 28) {  /* the great hall, and the gallery round it */
        const int hole = u >= 22 && u <= 25 && v >= 7 && v <= 15;
        if (f == 1 && !k)
            return hole ? B_AIR : B_DARK_PLANKS;
        if (f == 0 && !k)
            return is_mark(u, 0, v) ? B_SLATE_TILES : u == 23 || u == 24 ? B_RED_WOOL : B_DARK_PLANKS;
        if (f == 1 && k == 1 && !hole && u >= 21 && u <= 26 && v >= 6 && v <= 16)
            return S_FENCE;
        if (f == 0 && (u == 21 || u == 26) && (v == 6 || v == 16))
            return k == 3 ? B_LANTERN : B_DARK_LOG;
        if (f == 1 && k == 5 && (u == 23 || u == 24) && (v == 9 || v == 13))
            return B_LANTERN;
        if (f == 0 && (v == 9 || v == 13) && (u == 20 || u == 27) && (k == 3 || k == 4))        /* their banner, on both walls */
            return (Block)(S_BANNER + 8 + (k == 4 ? 4 : 0) + manor_side(m, u == 20 ? SIDE_E : SIDE_W));
        return B_AIR;
    }
    if (v == 19 || v == 23) {                            /* the passage's walls */
        if (!k || (wall_u && k < 5))
            return B_DARK_LOG;
        if (b == 2)
            return back || v == 23 ? u >= 21 && u <= 26 && k <= 4 ? B_AIR : B_DARK_PLANKS : f == 0 ? u >= 22 && u <= 25 && k <= 4 ? B_AIR : B_DARK_PLANKS
                                   : (u == 23 || u == 24) && k <= 3 ? B_AIR : B_DARK_PLANKS;
        return (u == mid_u || u == mid_u - 1) && k <= 3 ? B_AIR : k == 1 ? B_COBBLE : B_DARK_PLANKS;
    }
    if (wall_u)
        return k ? B_DARK_PLANKS : B_DARK_LOG;
    const int q = front ? 18 - v : v - 24, w = BAY_WALL[b + 1] - BAY_WALL[b] - 1, p = u - BAY_WALL[b] - 1, ahead = front ? ahead_front : ahead_back;
    const Bay whole = {IN_CAPTAIN, IN_NONE}, *const bay = b == 2 ? &whole : &e->bay[f][(front ? 0 : 4) + b - (b > 2)];
    const uint32_t r = m->q * (uint32_t)(f * 10 + b * 2 + front + 1);
    if (b == 2 && k <= 1 && is_mark(u, f, v))
        return k ? B_AIR : B_SLATE_TILES;
    if (bay->far == IN_NONE)
        return room_or(bay->near, r, p, q, w, 15, k, ahead, low);
    if (q == 7) {                                        /* the wall between the two; those without a door have none */
        const int shut = bay->far == IN_CHESTS || bay->far == IN_CRYSTAL;
        return k && k <= 2 && !shut && p == w / 2 - (int)(r >> 3 & 1) ? B_AIR : B_DARK_PLANKS;
    }
    if (q > 7 && bay->far == IN_PRISON && !k && v == (front ? 7 : 35) && u == (BAY_WALL[b] + BAY_WALL[b + 1]) / 2)
        return B_SLATE_TILES;
    return q < 7 ? room_or(bay->near, r, p, q, w, 7, k, ahead, low) : room_or(bay->far, r ^ 0x55AA55, p, q - 8, w, 7, k, ahead, low);
}

static void build_mansion(Gen *g, const Site *s)
{
    const Manor *const e = manor_in_area(g->seed, s->x >> SITE_LOG, s->z >> SITE_LOG);
    if (!e)
        return;
    const int x0 = s->x > g->x0 ? s->x : g->x0, x1 = s->x + s->wx < g->x0 + CHUNK ? s->x + s->wx : g->x0 + CHUNK;
    const int z0 = s->z > g->z0 ? s->z : g->z0, z1 = s->z + s->wz < g->z0 + CHUNK ? s->z + s->wz : g->z0 + CHUNK;
    for (int x = x0; x < x1; x++)
        for (int z = z0; z < z1; z++) {
            const int u = e->m.flip & 1 ? MANSION_WIDE - 1 - (x - s->x) : x - s->x, v = e->m.flip & 2 ? MANSION_DEEP - 1 - (z - s->z) : z - s->z;
            uint8_t *const c = g->w->blocks + WIDX(x, 0, z);
            const int h = g->h[x - g->x0][z - g->z0];
            if (v < YARD) {                              /* no step higher than one from the ground to the door */
                const int off = YARD - v, want = h > s->y + off ? s->y + off : h < s->y - off ? s->y - off : h, path = u >= 21 && u <= 26;
                for (int y = h + 1; y <= want; y++)
                    c[y] = B_DIRT;
                for (int y = want + 1; y < s->y + MANSION_HIGH; y++)
                    c[y] = B_AIR;
                c[want] = path ? B_COBBLE : B_GRASS;
                continue;
            }
            for (int y = h + 1; y < s->y; y++)
                c[y] = B_COBBLE;
            for (int y = 0; y < MANSION_HIGH; y++) {
                const Block b = manor_block(e, u, v, y);
                const int late_one = b != raw_block(raw_of(b));
                c[s->y + y] = late_one ? B_AIR : raw_of(b);
                if (late_one)
                    worldgen_late(x, s->y + y, z, b);
            }
        }
}
