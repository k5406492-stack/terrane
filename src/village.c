#include "village.h"
#include "worldgen.h"
#include "animals.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIDE (1 << VILLAGE_LOG)
#define SHARE (1 << VILLAGE_CELL)
#define UNEVEN_MOST 17                    /* no village where the ground goes up and down this much */

static uint32_t vhash(uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u ^ c * 0xC2B2AE3Du;
    h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12, h *= 0x297A2D39u, h ^= h >> 15;
    return h;
}

/* ---- areas kept as they are (worldgen.h) ---- */

typedef struct { int16_t x, z; } Area;
static Area *kept;
static int n_kept, cap_kept;
unsigned village_age;

static int is_kept(int ax, int az)
{
    for (int i = 0; i < n_kept; i++)
        if (kept[i].x == ax && kept[i].z == az)
            return 1;
    return 0;
}

int worldgen_keep_land(int ax, int az)
{
    if (is_kept(ax, az))
        return 0;
    if (n_kept == cap_kept) {
        const int cap = cap_kept ? 2 * cap_kept : 32;
        Area *a = realloc(kept, (size_t)cap * sizeof *a);
        if (!a)
            return -1;
        kept = a, cap_kept = cap;
    }
    kept[n_kept].x = (int16_t)ax, kept[n_kept].z = (int16_t)az, n_kept++;
    village_age++;
    return 0;
}

void worldgen_free_land(void)
{
    free(kept);
    kept = 0, n_kept = cap_kept = 0;
    village_age++;
}

int worldgen_kept_land(void) { return n_kept; }
void worldgen_kept_area(int i, int *ax, int *az) { *ax = kept[i].x, *az = kept[i].z; }

/* ---- where, and what of ---- */

typedef struct {
    uint8_t wall, wall_2;                 /* what most houses' walls are of, and the others' */
    uint8_t base, post, roof, floor, path, leaf;
    uint8_t flat;                         /* flat roofs with a parapet, not pitched ones */
} Style;
enum { S_MEADOW, S_AUTUMN, S_COLD, S_PALE, S_DRY, S_SAVANNA, S_RAIN, S_HIGH, STYLES };
static const Style STYLE[STYLES] = {
    [S_MEADOW] = {B_PLASTER, B_PLANKS, B_COBBLE, B_LOG, B_PLANKS, B_PLANKS, B_PATH, B_LEAVES, 0},
    [S_AUTUMN] = {B_PLANKS, B_PLASTER, B_COBBLE, B_LOG, B_DARK_PLANKS, B_PLANKS, B_PATH, B_AMBER_LEAVES, 0},
    [S_COLD] = {B_PLANKS, B_COBBLE, B_COBBLE, B_LOG, B_DARK_PLANKS, B_DARK_PLANKS, B_PATH, B_NEEDLES, 0},
    [S_PALE] = {B_PLASTER, B_CHALK, B_COBBLE, B_PALE_LOG, B_DARK_PLANKS, B_PLANKS, B_PATH, B_PALE_LEAVES, 0},
    [S_DRY] = {B_SANDSTONE, B_CREAM_ROCK, B_SANDSTONE, B_SANDSTONE, B_SANDSTONE, B_CREAM_ROCK, B_SANDSTONE, 0, 1},
    [S_SAVANNA] = {B_SAVANNA_PLANKS, B_PLASTER, B_COBBLE, B_SAVANNA_LOG, B_SAVANNA_PLANKS, B_PLANKS, B_PATH, B_SAVANNA_LEAVES, 0},
    [S_RAIN] = {B_PLANKS, B_PLASTER, B_MOSSY_BRICKS, B_RAIN_LOG, B_PLANKS, B_PLANKS, B_PATH, B_RAIN_LEAVES, 0},
    [S_HIGH] = {B_COBBLE, B_PLANKS, B_COBBLE, B_LOG, B_DARK_PLANKS, B_DARK_PLANKS, B_PATH, B_NEEDLES, 0},
};

/* the villages of 3.0's land: each region builds in its own way */
static int full(void) { return worldgen_land_kind() >= LAND_FULL; }
static int homes(void) { return worldgen_land_kind() >= LAND_HOMES; }     /* each has its place to work, and things on the walls */
static int plot_house(int kind) { return kind <= PLOT_FORGE || kind > PLOT_YARD; }
static int plot_home(int kind) { return kind == PLOT_HOME || kind > PLOT_YARD; }      /* one of those built the region's way */

static int style_of(int region)
{
    switch (region) {
    case REGION_AUTUMN: return S_AUTUMN;
    case REGION_COLD: case REGION_SPIRES: return S_COLD;
    case REGION_PALE_WOODS: case REGION_BLOSSOM: return S_PALE;
    case REGION_DRY: case REGION_CANYON: return S_DRY;
    case REGION_SAVANNA: return S_SAVANNA;
    case REGION_RAINFOREST: return S_RAIN;
    case REGION_HIGHLANDS: return S_HIGH;
    default: return S_MEADOW;
    }
}

/* How much area (ax, az) would have to be cut and filled for a village: how far its ground
 * goes up and down, water counting more; `limit` or over if it is that much or no place for
 * one at all. Its middle height in *y. */
static int unevenness(uint32_t seed, int ax, int az, int limit, int *y, int *region)
{
    static const int8_t at[5] = {2, 0, 4, 1, 3};       /* the middle and the corners first */
    int least = WORLD_H, most = 0, sum = 0, much = 0;
    for (int i = 0; i < 5; i++)
        for (int k = 0; k < 5; k++) {
            int r;
            const int h = worldgen_land(seed, ax * SIDE + 1 + at[i] * 15, az * SIDE + 1 + at[k] * 15, &r);
            least = h < least ? h : least, most = h > most ? h : most, sum += h;
            if (i + k == 0)
                *region = r;
            much = most - least + (least < SEA_LEVEL ? 2 * (SEA_LEVEL - least) : 0);
            if (r == REGION_MARSH || r == REGION_TOADSTOOL || most > SNOW_LINE + 2 || much >= limit)
                return limit;
        }
    *y = clampi((sum + 12) / 25, SEA_LEVEL + 2, SNOW_LINE - 5);
    return much;
}

static void lay_out(Village *v, uint32_t seed, int ax, int az)
{
    v->x0 = ax * SIDE, v->z0 = az * SIDE;
    v->h = vhash(seed + 401, (uint32_t)ax, (uint32_t)az);
    v->style = style_of(v->region);
    v->turn = (int)(v->h & 7);
    static const uint8_t kinds[VILLAGE_PLOTS] = {PLOT_STORE, PLOT_FORGE, PLOT_FIELD, PLOT_FIELD, PLOT_YARD, PLOT_YARD,
                                                 PLOT_LIBRARY, PLOT_TOWER, PLOT_HOME, PLOT_HOME, PLOT_HOME, PLOT_HOME};
    static const uint8_t kinds_full[VILLAGE_PLOTS] = {PLOT_STORE, PLOT_FORGE, PLOT_FIELD, PLOT_FIELD, PLOT_YARD, PLOT_MAPS,
                                                      PLOT_LIBRARY, PLOT_TOWER, PLOT_HOME, PLOT_HOME, PLOT_FLETCHER, PLOT_MASON};
    memcpy(v->kind, full() ? kinds_full : kinds, sizeof kinds);
    for (int i = VILLAGE_PLOTS - 1; i > 0; i--) {      /* shuffled */
        const int k = (int)(vhash(v->h, 17, (uint32_t)i) % (uint32_t)(i + 1));
        const uint8_t t = v->kind[i];
        v->kind[i] = v->kind[k], v->kind[k] = t;
    }
}

const Village *village_in_area(uint32_t seed, int ax, int az)
{
    /* each share's village, once found, is kept: 8 x 8 shares, the far land's reach and more */
    static struct { Village v; uint32_t seed; unsigned age; int cx, cz, has, known; } seen[8][8];
    const int cx = ax >> VILLAGE_CELL, cz = az >> VILLAGE_CELL;
    __typeof__(&seen[0][0]) e = &seen[cx & 7][cz & 7];
    if (!e->known || e->cx != cx || e->cz != cz || e->seed != seed || e->age != village_age) {
        e->known = 1, e->cx = cx, e->cz = cz, e->seed = seed, e->age = village_age, e->has = 0;
        const uint32_t q = vhash(seed + 400, (uint32_t)cx, (uint32_t)cz);
        int best = UNEVEN_MOST;
        for (uint32_t i = 0; i < SHARE * SHARE; i++) {     /* the levellest of its areas, more or less */
            const uint32_t k = (q + i * (2 * (q >> 8 & 7) + 1)) % (SHARE * SHARE);
            const int x = cx * SHARE + (int)(k % SHARE), z = cz * SHARE + (int)(k / SHARE);
            const int extra = (int)(vhash(q, k, 5) % 5);
            int y = 0, region = 0;
            if (best <= extra || is_kept(x, z))
                continue;
            const int much = unevenness(seed, x, z, best - extra, &y, &region) + extra;
            if (much < best) {
                best = much, e->has = 1, e->v.y = y, e->v.region = region;
                lay_out(&e->v, seed, x, z);
            }
        }
    }
    return e->has && e->v.x0 == ax * SIDE && e->v.z0 == az * SIDE ? &e->v : 0;
}

const Village *village_near(uint32_t seed, int x, int z, const Village *not)
{
    const Village *best = 0;
    int32_t best_d = 0;
    const int cx = x >> (VILLAGE_LOG + VILLAGE_CELL), cz = z >> (VILLAGE_LOG + VILLAGE_CELL);
    for (int i = -1; i <= 1; i++)
        for (int k = -1; k <= 1; k++)
            for (int a = 0; a < SHARE * SHARE; a++) {
                const Village *v = village_in_area(seed, (cx + i) * SHARE + a % SHARE, (cz + k) * SHARE + a / SHARE);
                if (!v || v == not)
                    continue;
                const int32_t dx = v->x0 + SIDE / 2 - x, dz = v->z0 + SIDE / 2 - z, d = dx * dx + dz * dz;
                if (!best || d < best_d)
                    best = v, best_d = d;
            }
    return best;
}

int village_ground(const Village *v, int x, int z, int h)
{
    const int u = x - v->x0, w = z - v->z0;
    int d = 0;                            /* how far outside the level part */
    d = VILLAGE_FROM - u > d ? VILLAGE_FROM - u : d, d = u - VILLAGE_TO > d ? u - VILLAGE_TO : d;
    d = VILLAGE_FROM - w > d ? VILLAGE_FROM - w : d, d = w - VILLAGE_TO > d ? w - VILLAGE_TO : d;
    return d >= VILLAGE_FROM ? h : (h * d + v->y * (VILLAGE_FROM - d) + VILLAGE_FROM / 2) / VILLAGE_FROM;
}

/* ---- the plan: in (u, w), 0 .. 63 each way, turned and mirrored by v->turn ---- */

static void plan_to_world(const Village *v, int u, int w, int *x, int *z)
{
    const int a = v->turn & 2 ? SIDE - 1 - u : u, b = v->turn & 4 ? SIDE - 1 - w : w;
    *x = v->x0 + (v->turn & 1 ? b : a), *z = v->z0 + (v->turn & 1 ? a : b);
}

static void world_to_plan(const Village *v, int x, int z, int *u, int *w)
{
    const int a = v->turn & 1 ? z - v->z0 : x - v->x0, b = v->turn & 1 ? x - v->x0 : z - v->z0;
    *u = v->turn & 2 ? SIDE - 1 - a : a, *w = v->turn & 4 ? SIDE - 1 - b : b;
}

#define MID 32
#define PLOT 7                            /* a plot: 7 wide along the street, 7 deep */
/* each plot's front corner, and which way is in from the street (0: -w, 1: +w, 2: -u, 3: +u) */
static const uint8_t PLOTS[VILLAGE_PLOTS][3] = {
    {9, 29, 0}, {19, 29, 0}, {39, 29, 0}, {49, 29, 0}, {9, 35, 1}, {19, 35, 1}, {39, 35, 1}, {49, 35, 1},
    {29, 10, 2}, {29, 48, 2}, {35, 10, 3}, {35, 48, 3},
};

/* du along the street, dv in from the front, of plot i to the plan */
static void plot_to_plan(int i, int du, int dv, int *u, int *w)
{
    const int way = PLOTS[i][2];
    *u = PLOTS[i][0] + (way < 2 ? du : way == 2 ? -dv : dv);
    *w = PLOTS[i][1] + (way >= 2 ? du : way == 0 ? -dv : dv);
}

/* the plot (u, w) is on, and where in it; -1 none */
static int plan_plot(int u, int w, int *du, int *dv)
{
    for (int i = 0; i < VILLAGE_PLOTS; i++) {
        const int a = u - PLOTS[i][0], b = w - PLOTS[i][1], way = PLOTS[i][2];
        *du = way < 2 ? a : b, *dv = way == 0 ? -b : way == 1 ? b : way == 2 ? -a : a;
        if ((unsigned)*du < PLOT && (unsigned)*dv < PLOT)
            return i;
    }
    return -1;
}

/* a plot's house: how wide and deep, how far in from the plot's corner, and its roof */
enum { ROOF_ALONG, ROOF_FRONT, ROOF_HIP, ROOF_FLAT, ROOF_TOWER };  /* gables at the sides, at the front, none */
typedef struct { int wide, deep, in, roof; } House;
#define TOWER_H 9

static House house_of(const Village *v, int i)
{
    const uint32_t q = vhash(v->h, 31, (uint32_t)i);
    House p = {PLOT, PLOT, 0, ROOF_ALONG};
    if (full() && plot_home(v->kind[i])) {
        p.deep = q / 3 % 2 ? 5 : 7;
        p.roof = q / 6 % 2 ? ROOF_FRONT : ROOF_ALONG;
    } else if (v->kind[i] == PLOT_HOME) {
        p.wide = q % 3 == 0 ? 5 : 7, p.deep = q / 3 % 2 ? 5 : 7;
        const int k = (int)(q / 6 % 4);
        p.roof = k == 0 ? ROOF_HIP : k == 1 ? ROOF_FRONT : ROOF_ALONG;
    } else if (v->kind[i] == PLOT_LIBRARY) {
        p.roof = ROOF_FRONT;
    }
    if (STYLE[v->style].flat)
        p.roof = ROOF_FLAT;
    if (v->kind[i] == PLOT_TOWER)
        p.wide = p.deep = 5, p.roof = ROOF_TOWER;
    p.in = (PLOT - p.wide) / 2;
    return p;
}

/* How high the roof is over (du, dv) of the plot (its eaves reach one block out all round):
 * 0 no roof there. */
static int roof_at(int kind, const House *p, int du, int dv)
{
    const int u = du - p->in, a = u < p->wide - 1 - u ? u : p->wide - 1 - u;
    const int b = dv < p->deep - 1 - dv ? dv : p->deep - 1 - dv;
    const int out = p->roof < ROOF_FLAT ? -1 : 0;
    if (a < out || b < out)
        return 0;
    if (kind == PLOT_STORE && dv < 0)
        return 0;                         /* (its awning is there) */
    switch (p->roof) {
    case ROOF_ALONG: return 4 + b;
    case ROOF_FRONT: return 4 + a;
    case ROOF_HIP: return 4 + (a < b ? a : b);
    case ROOF_FLAT: return 4;
    default: return TOWER_H;
    }
}

/* is (u, w) a street or the square? Their edges are worn: a block of grass here, one of path
 * there */
static int plan_path(const Village *v, int u, int w)
{
    const int a = abs(u - MID), b = abs(w - MID);
    if (a <= 5 && b <= 5)
        return a + b <= 8;                /* the square, its corners cut */
    for (int i = 0; i < VILLAGE_PLOTS; i++) {      /* a step from each door to the street */
        int pu, pw;
        plot_to_plan(i, PLOT / 2, -1, &pu, &pw);
        if (pu == u && pw == w)
            return 1;
    }
    if (a > 2 && b > 2)
        return 0;
    const int across = a < b ? a : b, along = a < b ? b : a;
    if (along > 25 || across == 0)
        return along <= 25;
    const uint32_t q = vhash(v->h, 53, (uint32_t)(u * SIDE + w));
    return across == 1 ? q % 7 != 0 : q % 6 == 0;
}

/* ---- the houses of 3.0: which form each has (the region's, and by the village's hash) ---- */
enum { FORM_OLD, FORM_STEEP, FORM_IGLOO, FORM_COURT, FORM_TWO, FORM_PORCH, FORM_STILTS };

static int form_of(const Village *v, int i)
{
    const uint32_t q = vhash(v->h, 31, (uint32_t)i);
    if (!plot_home(v->kind[i]))
        return FORM_OLD;
    switch (v->style) {
    case S_COLD: return v->region == REGION_COLD && q % 3 == 0 ? FORM_IGLOO : FORM_STEEP;
    case S_HIGH: return FORM_STEEP;
    case S_DRY: return q % 2 ? FORM_COURT : FORM_TWO;
    case S_SAVANNA: return FORM_PORCH;
    case S_RAIN: return FORM_STILTS;
    default: return FORM_OLD;
    }
}
static int form_in(int form)              /* how far in from the front folk stand at home */
{
    return form == FORM_COURT || form == FORM_PORCH ? 4 : form == FORM_STILTS ? 3 : 2;
}

int village_clear(const Village *v, int x, int z)
{
    const int u = x - v->x0, w = z - v->z0;
    return u >= 5 && u <= SIDE - 6 && w >= 5 && w <= SIDE - 6;
}

int village_plot_no(const Village *v, int x, int z)
{
    int u, w, du, dv;
    world_to_plan(v, x, z, &u, &w);
    return plan_plot(u, w, &du, &dv);
}

int village_plot(const Village *v, int x, int z)
{
    const int i = village_plot_no(v, x, z);
    return i < 0 ? -1 : v->kind[i];
}

int village_door(const Village *v, int i, int *x, int *z)
{
    if (!plot_house(v->kind[i]))
        return 0;
    int u, w;
    plot_to_plan(i, PLOT / 2, -1, &u, &w);
    plan_to_world(v, u, w, x, z);
    return 1;
}

int village_indoors(const Village *v, int i, int *x, int *z)
{
    if (full() ? !plot_house(v->kind[i]) || v->kind[i] == PLOT_TOWER : v->kind[i] > PLOT_LIBRARY)
        return 0;
    int u, w;
    plot_to_plan(i, PLOT / 2, full() ? form_in(form_of(v, i)) : 2, &u, &w);
    plan_to_world(v, u, w, x, z);
    return 1;
}

int village_job(const Village *v, int i)
{
    int homes = 0;
    if (!full()) {                        /* each house its own work */
        if (v->kind[i] == PLOT_LIBRARY)
            return JOB_LIBRARIAN;
        for (int k = 0; k < i; k++)
            homes += v->kind[k] == PLOT_HOME;
        return homes ? 1 + homes : JOB_FARMER;
    }
    for (int k = 0; k < i; k++)
        homes += v->kind[k] == PLOT_HOME;
    switch (v->kind[i]) {
    case PLOT_LIBRARY: return JOB_LIBRARIAN;
    case PLOT_STORE: return JOB_COOK;
    case PLOT_FORGE: return JOB_SMITH;
    case PLOT_MAPS: return JOB_MAPPER;
    case PLOT_FLETCHER: return JOB_FLETCHER;
    case PLOT_MASON: return JOB_MASON;
    default: return homes ? JOB_CLERIC : JOB_FARMER;
    }
}

/* a ring round the well, each in sight of the next */
static const int8_t RING[8][2] = {{4, 0}, {3, 3}, {0, 4}, {-3, 3}, {-4, 0}, {-3, -3}, {0, -4}, {3, -3}};

void village_spot(const Village *v, int i, int *x, int *z, int *look_x, int *look_z)
{
    int u, w, lu = MID, lw = MID;
    if (i < VILLAGE_PLOTS) {                    /* before a plot, looking at it */
        plot_to_plan(i, PLOT / 2, -1, &u, &w);
        plot_to_plan(i, PLOT / 2, PLOT / 2, &lu, &lw);
    } else {
        u = MID + RING[i - VILLAGE_PLOTS][0], w = MID + RING[i - VILLAGE_PLOTS][1];
    }
    plan_to_world(v, u, w, x, z), plan_to_world(v, lu, lw, look_x, look_z);
}

/* can folk walk over (u, w)? Not over plots */
static int open_at(int u, int w)
{
    const int a = abs(u - MID), b = abs(w - MID);
    int du, dv;
    if ((a <= 2 && b <= 2) || (a == 5 && b == 5))
        return 0;                               /* the well, the lamps and the bell */
    const int i = plan_plot(u, w, &du, &dv);
    return i < 0;
}

static int open_line(int u, int w, int gu, int gw)
{
    const int a = abs(gu - u), b = abs(gw - w), n = 2 * (a > b ? a : b);
    for (int i = 1; i < n; i++)                 /* from middle to middle of columns */
        if (!open_at((512 * u + 256 + 512 * (gu - u) / n * i) >> 9, (512 * w + 256 + 512 * (gw - w) / n * i) >> 9))
            return 0;
    return 1;
}

void village_walk(const Village *v, int x, int z, int gx, int gz, int *nx, int *nz)
{
    int u, w, gu, gw, best = 1 << 20;
    world_to_plan(v, x, z, &u, &w), world_to_plan(v, gx, gz, &gu, &gw);
    *nx = gx, *nz = gz;
    int du, dv;
    const int i = plan_plot(u, w, &du, &dv);
    if (i >= 0) {                               /* on a plot: to its middle line, then out in front */
        plot_to_plan(i, PLOT / 2, du == PLOT / 2 ? -1 : dv, &u, &w);
        plan_to_world(v, u, w, nx, nz);
        return;
    }
    if (open_line(u, w, gu, gw))
        return;
    for (int k = 0; k < 8; k++) {               /* else by the ring's best column in sight */
        const int ru = MID + RING[k][0], rw = MID + RING[k][1];
        const int a = abs(ru - u) + abs(rw - w), b = abs(gu - ru) + abs(gw - rw);
        const int far = a + b + (open_line(ru, rw, gu, gw) ? 0 : 8);
        if (a > 1 && far < best && open_line(u, w, ru, rw))
            best = far, plan_to_world(v, ru, rw, nx, nz);
    }
}

int village_style(const Village *v) { return v->style; }
void village_middle(const Village *v, int *x, int *z) { plan_to_world(v, MID, MID, x, z); }

const char *village_name(const Village *v)
{
    static const char *const first[16] = {"Amber", "Bracken", "Cinder", "Dusk", "Elder", "Fennel", "Gorse", "Hazel",
                                          "Ivy", "Juniper", "Lantern", "Marrow", "Nettle", "Otter", "Pebble", "Quill"};
    static const char *const last[8] = {"wick", "stead", "fold", "mere", "combe", "dell", "reach", "hollow"};
    static char name[24];
    snprintf(name, sizeof name, "%s%s", first[v->h >> 8 & 15], last[v->h >> 12 & 7]);
    return name;
}

/* ---- building ---- */

typedef struct {
    const Village *v;
    const Style *s;
    uint8_t *blocks;
    int x0, z0, i, in;                    /* the chunk; the plot, and the house's place in it */
    int lush;                             /* in the lush land: thin panes, beds, fences for lamp posts */
    Block glass, lamp;                    /* what its windows and lamp posts are of */
    Block (*model)[PLOT + 2][16];         /* not the land: one plot by itself, from one block before and beside it (village_far) */
} Site;

static void put_block(const Site *t, int x, int y, int z, Block b)
{
    const int late = (b >= S_NEW && !shape_crop(b)) || shape_brewer(b);          /* has no byte in the land */
    t->blocks[WIDX(x, y, z)] = late ? B_AIR : raw_of(b);
    if (late)
        worldgen_late(x, y, z, b);
}

static void set_world(const Site *t, int x, int y, int z, Block b)
{
    if ((unsigned)(x - t->x0) < CHUNK && (unsigned)(z - t->z0) < CHUNK && (unsigned)y < WORLD_H)
        put_block(t, x, y, z, b);
}

static void set_plan(const Site *t, int u, int dy, int w, Block b)
{
    int x, z;
    plan_to_world(t->v, u, w, &x, &z);
    set_world(t, x, t->v->y + dy, z, b);
}

static void put(const Site *t, int du, int dy, int dv, Block b)
{
    int u, w;
    if (t->model) {
        if ((unsigned)(du + t->in + 1) < PLOT + 2 && (unsigned)(dv + 1) < PLOT + 2 && (unsigned)dy < 16)
            t->model[du + t->in + 1][dv + 1][dy] = b;
        return;
    }
    plot_to_plan(t->i, du + t->in, dv, &u, &w);
    set_plan(t, u, dy, w, b);
}

/* the side of the world that is `way` on the plot: 0 to the front, 1 to the back, 2 to the left, 3 to the right */
enum { TO_FRONT, TO_BACK, TO_LEFT, TO_RIGHT };
static int side_of(const Site *t, int way)
{
    int a, b, x, z, ox, oz;
    plot_to_plan(t->i, 3, 3, &a, &b), plan_to_world(t->v, a, b, &x, &z);
    plot_to_plan(t->i, 3 + (way == TO_RIGHT) - (way == TO_LEFT), 3 + (way == TO_BACK) - (way == TO_FRONT), &a, &b), plan_to_world(t->v, a, b, &ox, &oz);
    return ox < x ? SIDE_W : ox > x ? SIDE_E : oz < z ? SIDE_N : SIDE_S;
}

/* what stairs and slabs match a roof of b */
static int mat_of(Block b)
{
    switch (b) {
    case B_DARK_PLANKS: return MAT_DARK;
    case B_SAVANNA_PLANKS: return MAT_SAVANNA;
    case B_RAIN_PLANKS: return MAT_RAIN;
    case B_PALE_PLANKS: return MAT_PALE;
    case B_SANDSTONE: return MAT_SANDSTONE;
    case B_COBBLE: return MAT_COBBLE;
    default: return MAT_PLANKS;
    }
}
static const uint8_t MAT_CUBES[MATS] = {[MAT_PLANKS] = B_PLANKS, [MAT_COBBLE] = B_COBBLE, [MAT_BRICKS] = B_BRICKS, [MAT_DARK] = B_DARK_PLANKS,
    [MAT_SAVANNA] = B_SAVANNA_PLANKS, [MAT_PALE] = B_PALE_PLANKS, [MAT_RAIN] = B_RAIN_PLANKS, [MAT_SANDSTONE] = B_SANDSTONE};
static void stair(const Site *t, int du, int dy, int dv, uint8_t of, int up) { put(t, du, dy, dv, stairs_of(mat_of(of), side_of(t, up), 0)); }
static void slab(const Site *t, int du, int dy, int dv, uint8_t of) { put(t, du, dy, dv, slab_of(mat_of(of), 0)); }

/* under the steps of a roof a layer of whole blocks: the way it looks from inside, and nothing else has to be drawn through it */
static void line(const Site *t, const House *p, int u, int y, int d, int up)
{
    u += (up == TO_RIGHT) - (up == TO_LEFT), d += (up == TO_BACK) - (up == TO_FRONT);
    if (u > 0 && u < p->wide - 1 && d > 0 && d < p->deep - 1 && roof_at(t->v->kind[t->i], p, u + p->in, d) > y)
        put(t, u, y, d, t->s->roof);
}

/* The shell all buildings share: a floor, log posts at the corners, walls on a stone base
 * (front 0: none in front), and the roof, its gables filled. */
static void shell(const Site *t, const House *p, int front, uint8_t wall, uint8_t roof)
{
    const Style *s = t->s;
    const int wide = p->wide, deep = p->deep, kind = t->v->kind[t->i];
    for (int u = 0; u < wide; u++)
        for (int d = 0; d < deep; d++) {
            const int side = u == 0 || u == wide - 1, end = d == 0 || d == deep - 1;
            put(t, u, 0, d, side || end ? s->base : s->floor);
            const int top = roof_at(kind, p, u + p->in, d);
            for (int y = 1; y <= 9; y++) {
                const int up = y < top && (side || end) && (d || front || y > 3);
                put(t, u, y, d, !up ? B_AIR : y <= 3 && side && end ? s->post : y == 1 ? s->base : wall);
            }
        }
    for (int u = -1; u <= wide; u++)
        for (int d = -1; d <= deep; d++) {
            const int y = roof_at(kind, p, u + p->in, d);
            const int along = p->roof == ROOF_ALONG, at = along ? d : u, last = (along ? deep : wide) - 1;
            if (y && full() && p->roof < ROOF_HIP) {            /* steps up to a ridge of slabs */
                if (2 * at == last)
                    slab(t, u, y, d, roof);
                else
                    line(t, p, u, y, d, along ? (2 * at < last ? TO_BACK : TO_FRONT) : 2 * at < last ? TO_RIGHT : TO_LEFT),
                    stair(t, u, y, d, roof, along ? 2 * at < last ? TO_BACK : TO_FRONT : 2 * at < last ? TO_RIGHT : TO_LEFT);
            } else if (y)
                put(t, u, y, d, roof);
            if (y && p->roof == ROOF_FLAT && (u == 0 || u == wide - 1 || d == 0 || d == deep - 1) && (u + d) % 2 == 0)
                put(t, u, 5, d, s->post);
        }
}

static void door(const Site *t, int u)
{
    /* along the outer side of the wall: the way from its cell to the one before the house */
    int a, b, x, z, ox, oz;
    plot_to_plan(t->i, u + t->in, 0, &a, &b), plan_to_world(t->v, a, b, &x, &z);
    plot_to_plan(t->i, u + t->in, -1, &a, &b), plan_to_world(t->v, a, b, &ox, &oz);
    const int side = ox < x ? SIDE_W : ox > x ? SIDE_E : oz < z ? SIDE_N : SIDE_S;
    put(t, u, 1, 0, (Block)(S_DOOR + side)), put(t, u, 2, 0, (Block)(S_DOOR + 4 + side));
}

/* the lantern hung under the middle of the roof */
static void hang_lantern(const Site *t, const House *p)
{
    put(t, p->wide / 2, roof_at(t->v->kind[t->i], p, p->in + p->wide / 2, p->deep / 2) - (full() && p->roof < ROOF_HIP ? 2 : 1), p->deep / 2, B_LANTERN);
}

static int side_of(const Site *t, int way);
/* where the one who lives here works; `way` it is read from */
static Block station(const Site *t, int way)
{
    static const uint16_t AT[FOLK_JOBS] = {[JOB_FARMER] = S_COMPOSTER, [JOB_LIBRARIAN] = S_LECTERN, [JOB_CLERIC] = S_BREWER, [JOB_SMITH] = S_SMITHING,
                                           [JOB_COOK] = S_SMOKER, [JOB_MAPPER] = S_MAPPING, [JOB_FLETCHER] = S_FLETCHING, [JOB_MASON] = S_CUTTER};
    const int job = village_job(t->v, t->i);
    return (Block)(AT[job] + (job == JOB_LIBRARIAN ? side_of(t, way) : 0));
}

static void build_home(const Site *t, const House *p)
{
    const int wide = p->wide, deep = p->deep, mid = wide / 2, back = deep - 1;
    const uint32_t q = vhash(t->v->h, 77, (uint32_t)t->i);
    shell(t, p, 1, q >> 8 & 3 ? t->s->wall : t->s->wall_2, t->s->roof);
    door(t, mid);
    if (wide == 7)
        put(t, 1, 2, 0, t->glass), put(t, 5, 2, 0, t->glass);
    put(t, 0, 2, deep / 2, t->glass), put(t, wide - 1, 2, deep / 2, t->glass);
    put(t, mid, 2, back, t->glass);
    if (p->roof == ROOF_FRONT && wide == 7)
        put(t, mid, 4, 0, t->glass);
    hang_lantern(t, p);
    if (t->lush) {                                              /* a bed along the side wall */
        int a, b, x, z, hx, hz;
        plot_to_plan(t->i, 1 + t->in, 1, &a, &b), plan_to_world(t->v, a, b, &x, &z);
        plot_to_plan(t->i, 1 + t->in, 2, &a, &b), plan_to_world(t->v, a, b, &hx, &hz);
        const int way = hx < x ? SIDE_W : hx > x ? SIDE_E : hz < z ? SIDE_N : SIDE_S;
        put(t, 1, 1, 1, (Block)(S_BED + way)), put(t, 1, 1, 2, (Block)(S_BED + 4 + way));
    }
    if (q % 4)                                                  /* three in four have a chest */
        put(t, 1, 1, back - 1, B_CHEST);
    put(t, wide - 2, 1, back - 1, q >> 4 & 1 ? B_WORKBENCH : B_FURNACE);
    if (homes()) {
        put(t, wide - 2, 1, wide == 7 && deep == 7 ? back - 2 : back - 1, station(t, TO_LEFT));
        put(t, wide - 2, 2, 1, (Block)(S_PAINT + side_of(t, TO_RIGHT)));
        put(t, mid, 1, 2, (Block)(S_RUG + q % 6));
        return;
    }
    if (wide == 7 && deep == 7)
        put(t, wide - 2, 1, back - 2, q >> 4 & 1 ? B_FURNACE : B_WORKBENCH);
}

/* ---- 3.0: each region's own houses ---- */

static void bed(const Site *t, int u, int y, int d, int way)
{
    put(t, u, y, d, (Block)(S_BED + side_of(t, way)));
    put(t, u + (way == TO_RIGHT) - (way == TO_LEFT), y, d + (way == TO_BACK) - (way == TO_FRONT), (Block)(S_BED + 4 + side_of(t, way)));
}

/* what one works at: beside each other, and what is built into the front wall to show it */
static void work(const Site *t, int u, int y, int d, int u2, int d2, int mark_u, int mark_y, int mark_d)
{
    static const uint8_t AT[3][3] = {{B_WORKBENCH, B_BOOKSHELF, B_BOOKSHELF}, {B_WORKBENCH, B_HAY, B_HAY}, {B_FURNACE, B_POLISHED, B_POLISHED}};
    const int kind = t->v->kind[t->i];
    if (kind == PLOT_HOME) {
        const int fire = (int)(vhash(t->v->h, 77, (uint32_t)t->i) >> 4 & 1);
        put(t, u, y, d, fire ? B_FURNACE : B_WORKBENCH), put(t, u2, y, d2, homes() ? station(t, TO_LEFT) : fire ? B_WORKBENCH : B_FURNACE);
        return;
    }
    const uint8_t *const a = AT[kind - PLOT_MAPS];
    put(t, u, y, d, homes() ? station(t, TO_LEFT) : a[0]), put(t, u2, y, d2, a[1]), put(t, mark_u, mark_y, mark_d, a[2]);
}

static void box(const Site *t, int u0, int u1, int y0, int y1, int d0, int d1, Block b)
{
    for (int u = u0; u <= u1; u++)
        for (int d = d0; d <= d1; d++)
            for (int y = y0; y <= y1; y++)
                put(t, u, y, d, b);
}

/* four walls u0 .. u1, d0 .. d1 with posts at the corners, air in them */
static void room(const Site *t, int u0, int u1, int y0, int y1, int d0, int d1, Block wall, Block post)
{
    box(t, u0, u1, y0, y1, d0, d1, wall);
    box(t, u0 + 1, u1 - 1, y0, y1, d0 + 1, d1 - 1, B_AIR);
    for (int k = 0; k < 4; k++)
        box(t, k & 1 ? u1 : u0, k & 1 ? u1 : u0, y0, y1, k & 2 ? d1 : d0, k & 2 ? d1 : d0, post);
}

static void door_at(const Site *t, int u, int y, int d)
{
    const int side = side_of(t, TO_FRONT);
    put(t, u, y, d, (Block)(S_DOOR + side)), put(t, u, y + 1, d, (Block)(S_DOOR + 4 + side));
}

/* the cold: a roof down to the ground, its two ends of logs */
static void build_steep(const Site *t)
{
    const Style *const s = t->s;
    for (int u = 0; u < 7; u++) {
        const int a = u < 3 ? u : 6 - u, top = a < 3 ? 2 + 2 * a : 7, from = 1 + 2 * a;
        for (int d = 0; d < 7; d++) {
            const int end = d == 0 || d == 6;
            put(t, u, 0, d, a == 0 || end ? s->base : s->floor);
            for (int y = 1; y < from; y++)
                put(t, u, y, d, end ? s->post : B_AIR);
            if (a < 3)
                put(t, u, from, d, s->roof), stair(t, u, top, d, s->roof, u < 3 ? TO_RIGHT : TO_LEFT);
            else
                slab(t, u, top, d, s->roof);
        }
    }
    door_at(t, 3, 1, 0);
    put(t, 2, 2, 0, t->glass), put(t, 4, 2, 0, t->glass), put(t, 3, 4, 0, t->glass);
    put(t, 2, 2, 6, t->glass), put(t, 4, 2, 6, t->glass), put(t, 3, 4, 6, t->glass);
    put(t, 3, 5, 3, B_LANTERN), put(t, 3, 6, 3, s->post);
    box(t, 3, 3, 6, 6, 1, 5, s->post);                          /* the ridge's beam */
    bed(t, 1, 1, 2, TO_BACK), put(t, 1, 1, 5, B_CHEST);
    work(t, 5, 1, 5, 5, 4, 2, 1, 0);
}

/* a dome of snow */
static void build_igloo(const Site *t)
{
    for (int u = 0; u < 7; u++)
        for (int d = 0; d < 7; d++) {
            const int far = (u - 3) * (u - 3) + (d - 3) * (d - 3);
            if (far <= 12)
                put(t, u, 0, d, B_PACKED_SNOW);
            for (int y = 1; y <= 5; y++) {
                const int r = far + (y - 1) * (y - 1);
                put(t, u, y, d, r > 6 && r <= 12 ? B_PACKED_SNOW : B_AIR);
            }
        }
    door_at(t, 3, 1, 0);
    put(t, 0, 2, 3, B_ICE), put(t, 6, 2, 3, B_ICE), put(t, 3, 2, 6, B_ICE);
    put(t, 3, 3, 3, B_LANTERN);
    bed(t, 1, 1, 3, TO_BACK), put(t, 3, 1, 5, B_CHEST);
    work(t, 5, 1, 3, 5, 4, 1, 2, 1);
}

/* dry land: a flat roof with a parapet over y */
static void flat(const Site *t, int u0, int u1, int y, int d0, int d1)
{
    for (int u = u0; u <= u1; u++)
        for (int d = d0; d <= d1; d++) {
            put(t, u, y, d, t->s->roof);
            if ((u == u0 || u == u1 || d == d0 || d == d1) && (u + d) % 2 == 0)
                slab(t, u, y + 1, d, t->s->roof);
        }
}

/* ... a room behind a walled court */
static void build_court(const Site *t)
{
    const Style *const s = t->s;
    box(t, 0, 6, 0, 0, 0, 6, s->floor), box(t, 0, 6, 1, 9, 0, 6, B_AIR);
    box(t, 0, 6, 1, 2, 0, 0, s->wall), box(t, 0, 0, 1, 2, 1, 2, s->wall), box(t, 6, 6, 1, 2, 1, 2, s->wall);
    box(t, 3, 3, 1, 2, 0, 0, B_AIR), box(t, 2, 4, 3, 3, 0, 0, s->wall);          /* the gate */
    room(t, 0, 6, 1, 3, 3, 6, s->wall_2, s->post);
    flat(t, 0, 6, 4, 3, 6);
    box(t, 2, 4, 3, 3, 2, 2, B_AWNING);
    door_at(t, 3, 1, 3);
    put(t, 1, 2, 3, t->glass), put(t, 5, 2, 3, t->glass), put(t, 0, 2, 5, t->glass), put(t, 6, 2, 5, t->glass);
    put(t, 5, 0, 1, B_WATER), put(t, 1, 1, 1, B_HAY), put(t, 1, 3, 0, B_LANTERN), put(t, 5, 3, 0, B_LANTERN);
    put(t, 3, 3, 4, B_LANTERN);
    bed(t, 1, 1, 4, TO_BACK), put(t, 3, 1, 5, B_CHEST);
    work(t, 5, 1, 5, 5, 4, 2, 2, 3);
}

/* ... two storeys, the upper one smaller; a ladder to the lower one's roof */
static void build_two(const Site *t)
{
    const Style *const s = t->s;
    box(t, 0, 6, 0, 0, 0, 6, s->floor), box(t, 0, 6, 1, 10, 0, 6, B_AIR);
    room(t, 0, 6, 1, 3, 0, 6, s->wall, s->post);
    flat(t, 0, 6, 4, 0, 6);
    box(t, 2, 6, 5, 5, 3, 6, B_AIR), room(t, 2, 6, 5, 7, 3, 6, s->wall_2, s->post);
    flat(t, 2, 6, 8, 3, 6);
    box(t, 2, 4, 3, 3, -1, -1, B_AWNING);
    door_at(t, 3, 1, 0), door_at(t, 3, 5, 3);
    put(t, 1, 2, 0, t->glass), put(t, 5, 2, 0, t->glass), put(t, 0, 2, 4, t->glass), put(t, 6, 2, 3, t->glass);
    put(t, 5, 6, 3, t->glass), put(t, 6, 6, 5, t->glass), put(t, 4, 6, 6, t->glass);
    for (int y = 1; y <= 4; y++)
        put(t, 1, y, 2, (Block)(S_LADDER + side_of(t, TO_LEFT)));
    put(t, 3, 3, 3, B_LANTERN), put(t, 4, 7, 5, B_LANTERN);
    bed(t, 1, 1, 4, TO_BACK), put(t, 3, 1, 5, B_CHEST), put(t, 5, 5, 5, B_BOOKSHELF);
    work(t, 5, 1, 5, 5, 4, 2, 2, 0);
}

/* the savanna: a storey set forward on posts over the porch */
static void build_porch(const Site *t)
{
    const Style *const s = t->s;
    box(t, 0, 6, 0, 0, 0, 6, s->floor), box(t, 0, 6, 1, 10, 0, 6, B_AIR);
    room(t, 0, 6, 1, 3, 2, 6, s->wall_2, s->post);
    box(t, 0, 6, 4, 4, 2, 6, s->roof), box(t, 1, 5, 4, 4, 0, 1, s->roof);
    room(t, 1, 5, 5, 7, 0, 4, s->wall, s->post);
    for (int u = 0; u < 7; u++)
        for (int d = -1; d < 6; d++)
            slab(t, u, 8, d, B_SAVANNA_PLANKS);
    box(t, 1, 1, 1, 3, 0, 0, s->post), box(t, 5, 5, 1, 3, 0, 0, s->post);
    put(t, 1, 1, 1, S_FENCE), put(t, 5, 1, 1, S_FENCE);
    door_at(t, 3, 1, 2);
    put(t, 1, 2, 2, t->glass), put(t, 5, 2, 2, t->glass), put(t, 0, 2, 4, t->glass), put(t, 6, 2, 4, t->glass), put(t, 3, 2, 6, t->glass);
    put(t, 2, 6, 0, t->glass), put(t, 4, 6, 0, t->glass), put(t, 1, 6, 2, t->glass), put(t, 5, 6, 2, t->glass), put(t, 3, 6, 4, t->glass);
    for (int y = 1; y <= 4; y++)
        put(t, 4, y, 3, (Block)(S_LADDER + side_of(t, TO_FRONT)));
    put(t, 3, 3, 1, B_LANTERN), put(t, 3, 3, 4, B_LANTERN), put(t, 3, 7, 2, B_LANTERN);
    bed(t, 1, 1, 4, TO_BACK), put(t, 3, 1, 5, B_CHEST), put(t, 2, 5, 3, B_HAY);
    work(t, 5, 1, 5, 5, 4, 2, 2, 2);
}

/* the rainforest: on stilts, up a ladder; under it is a dry place in the rain */
static void build_stilts(const Site *t)
{
    const Style *const s = t->s;
    box(t, 0, 6, 0, 0, 0, 6, s->path), box(t, 0, 6, 1, 12, 0, 6, B_AIR);
    for (int d = 0; d <= 6; d += 2)
        box(t, 0, 0, 1, 3, d, d, s->post), box(t, 6, 6, 1, 3, d, d, s->post);
    box(t, 0, 0, 1, 3, 1, 1, s->post);
    box(t, 0, 6, 4, 4, 0, 6, B_RAIN_PLANKS);
    room(t, 0, 6, 5, 7, 2, 6, B_RAIN_PLANKS, s->post);
    for (int u = -1; u <= 7; u++)
        for (int d = 1; d <= 7; d++) {
            const int b = d < 4 ? d - 2 : 6 - d;
            if ((u == 0 || u == 6) && b >= 0)
                box(t, u, u, 8, 7 + b, d, d, B_RAIN_PLANKS);    /* the gables */
            if (b == 2)
                slab(t, u, 10, d, B_RAIN_PLANKS);
            else
                stair(t, u, 8 + b, d, B_RAIN_PLANKS, d < 4 ? TO_BACK : TO_FRONT);
        }
    for (int u = 0; u < 7; u++)
        put(t, u, 5, 0, S_FENCE);
    put(t, 0, 5, 1, S_FENCE), put(t, 6, 5, 1, S_FENCE);
    for (int y = 1; y <= 4; y++)
        put(t, 1, y, 1, (Block)(S_LADDER + side_of(t, TO_LEFT)));
    door_at(t, 3, 5, 2);
    put(t, 1, 6, 2, t->glass), put(t, 5, 6, 2, t->glass), put(t, 0, 6, 4, t->glass), put(t, 6, 6, 4, t->glass), put(t, 3, 6, 6, t->glass);
    put(t, 3, 3, 4, B_LANTERN), put(t, 3, 7, 4, B_LANTERN), put(t, 5, 1, 5, B_HAY), put(t, 4, 1, 5, B_HAY), put(t, 5, 2, 5, B_HAY);
    bed(t, 1, 5, 3, TO_BACK), put(t, 3, 5, 5, B_CHEST);
    work(t, 5, 5, 5, 5, 4, 4, 6, 2);
}

/* the meadows' shell, for the three with work of their own */
static void build_shop(const Site *t, const House *p)
{
    const int kind = t->v->kind[t->i], back = p->deep - 1;
    shell(t, p, 1, kind == PLOT_MASON ? B_STONE_BRICKS : kind == PLOT_MAPS ? t->s->wall_2 : t->s->wall, t->s->roof);
    door(t, 3);
    put(t, 5, 2, 0, t->glass), put(t, 0, 2, p->deep / 2, t->glass), put(t, 6, 2, p->deep / 2, t->glass), put(t, 3, 2, back, t->glass);
    bed(t, 1, 1, 1, TO_BACK), put(t, 1, 1, back - 1, B_CHEST);
    work(t, 5, 1, back - 1, 5, back - 2, 1, 2, 0);
    hang_lantern(t, p);
}

static void build_library(const Site *t, const House *p)
{
    shell(t, p, 1, t->s->wall_2, t->s->roof);
    door(t, 3);
    put(t, 1, 2, 0, t->glass), put(t, 5, 2, 0, t->glass), put(t, 3, 4, 0, t->glass);
    for (int d = 2; d <= 4; d++)
        put(t, 0, 2, d, t->glass), put(t, 6, 2, d, t->glass);
    for (int u = 1; u <= 5; u++)                                /* books along the back */
        for (int y = 1; y <= 3; y++)
            if (u != 3 || y == 3)
                put(t, u, y, 5, B_BOOKSHELF);
    put(t, 3, 1, 5, B_CHEST), put(t, 3, 2, 6, t->glass);
    put(t, 1, 1, 3, homes() ? station(t, TO_RIGHT) : B_WORKBENCH);
    if (homes())
        put(t, 5, 2, 1, (Block)(S_PAINT + side_of(t, TO_RIGHT))), put(t, 3, 1, 3, S_RUG + WOOL_RED), put(t, 3, 1, 2, S_RUG + WOOL_RED);
    hang_lantern(t, p);
}

/* a stone tower with a parapet, narrow windows and a lantern on top */
static void build_tower(const Site *t, const House *p)
{
    const uint8_t stone = t->s->base;
    for (int u = 0; u < 5; u++)
        for (int d = 0; d < 5; d++) {
            const int edge = u == 0 || u == 4 || d == 0 || d == 4;
            put(t, u, 0, d, stone);
            for (int y = 1; y < TOWER_H; y++)
                put(t, u, y, d, edge ? stone : B_AIR);
            put(t, u, TOWER_H, d, stone);
            put(t, u, TOWER_H + 1, d, edge && (u + d) % 2 == 0 ? stone : B_AIR);
        }
    door(t, 2);
    for (int y = 2; y <= 6; y += y == 2 ? 3 : 1)
        put(t, 0, y, 2, t->glass), put(t, 4, y, 2, t->glass), put(t, 2, y, 4, t->glass);
    put(t, 2, 5, 0, t->glass), put(t, 2, 6, 0, t->glass);
    put(t, 2, 1, 3, t->s->roof), put(t, 1, 1, 3, B_BOOKSHELF), put(t, 3, 1, 3, B_BOOKSHELF);
    put(t, 2, TOWER_H + 1, 2, B_LANTERN);
    hang_lantern(t, p);
}

static void build_store(const Site *t, const House *p)
{
    shell(t, p, 0, t->s->wall_2, t->s->roof);
    for (int u = 1; u < PLOT - 1; u++)                          /* the counter, a way in */
        if (u != PLOT / 2)
            put(t, u, 1, 0, B_PLANKS);
    for (int u = 0; u < PLOT; u++)                              /* a striped awning */
        put(t, u, 3, -1, B_AWNING);
    put(t, 0, 2, 3, t->glass), put(t, 6, 2, 3, t->glass);
    put(t, 1, 1, 5, B_CHEST), put(t, 5, 1, 5, B_CHEST);
    put(t, 2, 1, 5, B_HAY), put(t, 2, 2, 5, B_HAY), put(t, 4, 1, 5, B_HAY);
    put(t, 1, 1, 4, B_BERRY_BUSH), put(t, 5, 1, 3, homes() ? station(t, TO_LEFT) : B_WORKBENCH);
    if (homes())                                                /* flowers on the counter */
        put(t, 1, 2, 0, S_POT + 1), put(t, 5, 2, 0, S_POT + 2);
    hang_lantern(t, p);
}

static void build_forge(const Site *t, const House *p)
{
    shell(t, p, 0, B_COBBLE, t->s->roof);
    for (int u = 1; u < PLOT - 1; u++)
        for (int d = 1; d < PLOT - 1; d++)
            put(t, u, 0, d, B_COBBLE);
    for (int y = 1; y <= 9; y++)                                /* the chimney */
        put(t, 3, y, 6, B_COBBLE);
    put(t, 2, 1, 5, B_FURNACE), put(t, 3, 1, 5, B_FURNACE), put(t, 4, 1, 5, B_FURNACE);    /* the hearth */
    put(t, 2, 2, 5, B_COBBLE), put(t, 3, 2, 5, B_LANTERN), put(t, 4, 2, 5, B_COBBLE);
    put(t, 2, 3, 5, B_COBBLE), put(t, 3, 3, 5, B_COBBLE), put(t, 4, 3, 5, B_COBBLE);
    put(t, 2, 1, 2, B_BASALT);                                  /* the block it is beaten on */
    put(t, 5, 0, 2, B_WATER);                                   /* a trough */
    put(t, 1, 1, 5, B_CHEST);
    put(t, 5, 1, 5, homes() ? station(t, TO_LEFT) : B_WORKBENCH);
}

/* what grows in row dv of field i: wheat and potatoes, and in the second one carrots and berries */
static Block crop(const Village *v, int i, int dv)
{
    int first = 0;
    while (v->kind[first] != PLOT_FIELD)
        first++;
    return i != first ? dv > 3 ? B_BERRY_BUSH : S_CROP + CROP_STAGES * CROP_POTATO - 1 : dv > 3 ? S_CROP + CROP_STAGES * CROP_MELON - 1 : B_WHEAT;
}

static void build_field(const Site *t)
{
    for (int u = 0; u < PLOT; u++)
        for (int d = 0; d < PLOT; d++) {
            const int edge = u == 0 || u == PLOT - 1 || d == 0 || d == PLOT - 1;
            put(t, u, 0, d, edge ? t->s->post : d == 3 ? B_WATER : B_PEAT);
            put(t, u, 1, d, edge || d == 3 ? B_AIR : crop(t->v, t->i, d));
            put(t, u, 2, d, B_AIR);
        }
    put(t, 0, 1, 6, t->s->post), put(t, 0, 2, 6, B_LANTERN);
}

static void build_yard(const Site *t)
{
    const uint32_t q = vhash(t->v->h, 99, (uint32_t)t->i);
    if (q % 2 && t->s->leaf) {                                  /* a tree with seats under it */
        for (int y = 3; y <= 5; y++)
            for (int u = 1; u <= 5; u++)
                for (int d = 1; d <= 5; d++) {
                    const int a = abs(u - 3), b = abs(d - 3);
                    if (y == 5 ? a + b <= 1 : a + b <= 3)
                        put(t, u, y, d, t->s->leaf);
                }
        for (int y = 1; y <= 4; y++)
            put(t, 3, y, 3, t->s->post);
        put(t, 1, 1, 2, B_PLANKS), put(t, 1, 1, 3, B_PLANKS);
        return;
    }
    for (int u = 1; u <= 4; u++)                                /* stacked hay and a lamp */
        for (int d = 3; d <= 5; d++) {
            if (u < 4 || d > 3)
                put(t, u, 1, d, B_HAY);
            if (u < 4 && d > 3 && (u > 1 || d == 5))
                put(t, u, 2, d, B_HAY);
        }
    put(t, 2, 3, 5, B_HAY);
    put(t, 5, 1, 1, t->lamp), put(t, 5, 2, 1, B_LANTERN);
}

/* the well in the middle of the square: a stone rim round the water, a roof on four posts
 * with a lantern under it */
#define WELL_H 4
static void mid(const Site *t, int a, int y, int b, Block of)
{
    if (t->model && y >= 0 && y < 16)
        t->model[a + 2][b + 2][y] = of;
    else if (!t->model)
        set_plan(t, MID + a, y, MID + b, of);
}

/* 3.0: where folk meet, as the region has it. y - 1 .. 1: a rim round water */
static void pool(const Site *t, int up)
{
    for (int a = -2; a <= 2; a++)
        for (int b = -2; b <= 2; b++) {
            const int rim = abs(a) == 2 || abs(b) == 2;
            mid(t, a, -1, b, t->s->base);
            for (int y = 0; y <= up; y++)
                mid(t, a, y, b, rim ? t->s->base : B_WATER);
        }
}
static void build_middle(const Site *t)
{
    const Style *const s = t->s;
    switch (t->v->style) {
    case S_DRY:                                                 /* a basin with a pillar the water runs from */
        pool(t, 1);
        for (int y = -1; y <= 3; y++)
            mid(t, 0, y, 0, y == 2 ? s->floor : s->base);
        mid(t, 0, 4, 0, B_LANTERN);
        return;
    case S_COLD: case S_HIGH:                                   /* a steep roof over a hearth */
        for (int a = -2; a <= 2; a++)
            for (int b = -2; b <= 2; b++) {
                mid(t, a, 0, b, s->base);
                mid(t, a, 6 - abs(b), b, s->roof);
                for (int y = 1; y < 6 - abs(b); y++)
                    mid(t, a, y, b, abs(a) == 2 && abs(b) == 2 && y < 4 ? s->post : B_AIR);
            }
        for (int k = 0; k < 5; k++)
            mid(t, k == 1 ? 1 : k == 2 ? -1 : 0, 1, k == 3 ? 1 : k == 4 ? -1 : 0, B_COBBLE);
        mid(t, 0, 2, 0, homes() ? S_CAMPFIRE : B_LANTERN), mid(t, 0, 5, 0, B_LANTERN);
        return;
    case S_SAVANNA:                                             /* a broad tree to sit under */
        for (int a = -2; a <= 2; a++)
            for (int b = -2; b <= 2; b++) {
                mid(t, a, 0, b, s->path);
                if (abs(a) + abs(b) < 4)
                    mid(t, a, 5, b, s->leaf);
                if (abs(a) + abs(b) < 2)
                    mid(t, a, 6, b, s->leaf);
            }
        for (int y = 1; y <= 5; y++)
            mid(t, 0, y, 0, s->post);
        for (int k = 0; k < 4; k++)
            mid(t, k & 1 ? 1 : -1, 1, k & 2 ? 1 : -1, s->floor);
        mid(t, 1, 4, 0, B_LANTERN), mid(t, -1, 4, 0, B_LANTERN);
        return;
    case S_RAIN:                                                /* a pool under a trellis of leaves */
        pool(t, 1);
        for (int k = 0; k < 4; k++)
            for (int y = 2; y <= 4; y++)
                mid(t, k & 1 ? 2 : -2, y, k & 2 ? 2 : -2, s->post);
        for (int a = -2; a <= 2; a++)
            for (int b = -2; b <= 2; b++)
                if (abs(a) == 2 || abs(b) == 2 || !(a | b))
                    mid(t, a, 5, b, s->leaf);
        mid(t, 0, 4, 0, B_LANTERN);
        return;
    default:
        pool(t, 1);
        for (int k = 0; k < 4; k++)
            for (int y = 2; y < WELL_H; y++)
                mid(t, k & 1 ? 2 : -2, y, k & 2 ? 2 : -2, s->post);
        for (int a = -2; a <= 2; a++)
            for (int b = -2; b <= 2; b++)
                mid(t, a, WELL_H, b, slab_of(mat_of(s->base), 0));
        for (int a = -1; a <= 1; a++)
            for (int b = -1; b <= 1; b++)
                mid(t, a, WELL_H, b, s->base);
        mid(t, 0, WELL_H - 1, 0, B_LANTERN);
    }
}

static void build_well(const Site *t)
{
    for (int a = -2; a <= 2; a++)
        for (int b = -2; b <= 2; b++) {
            const int rim = abs(a) == 2 || abs(b) == 2, corner = abs(a) == 2 && abs(b) == 2;
            set_plan(t, MID + a, -1, MID + b, t->s->base);
            set_plan(t, MID + a, 0, MID + b, rim ? t->s->base : B_WATER);
            set_plan(t, MID + a, 1, MID + b, rim ? t->s->base : B_WATER);
            for (int y = 2; y < WELL_H; y++)
                set_plan(t, MID + a, y, MID + b, corner ? t->s->post : B_AIR);
            set_plan(t, MID + a, WELL_H, MID + b, t->s->base);
        }
    set_plan(t, MID, WELL_H - 1, MID, B_LANTERN);
}

/* plot t->i, one with a door */
static void build_house(const Site *t, const House *p)
{
    if (full() && plot_home(t->v->kind[t->i]))
        switch (form_of(t->v, t->i)) {
        case FORM_STEEP: build_steep(t); return;
        case FORM_IGLOO: build_igloo(t); return;
        case FORM_COURT: build_court(t); return;
        case FORM_TWO: build_two(t); return;
        case FORM_PORCH: build_porch(t); return;
        case FORM_STILTS: build_stilts(t); return;
        }
    switch (t->v->kind[t->i]) {
    case PLOT_HOME: build_home(t, p); break;
    case PLOT_LIBRARY: build_library(t, p); break;
    case PLOT_TOWER: build_tower(t, p); break;
    case PLOT_STORE: build_store(t, p); break;
    case PLOT_FORGE: build_forge(t, p); break;
    default: build_shop(t, p); break;
    }
}

void village_build(const Village *v, uint8_t *blocks, int x0, int z0, uint8_t h[CHUNK][CHUNK])
{
    const Style *s = &STYLE[v->style];
    const int lush = worldgen_land_kind() >= LAND_LUSH;
    const Site at = {v, s, blocks, x0, z0, 0, 0, lush, lush ? S_PANE : B_GLASS, lush && !s->flat ? S_FENCE : s->post, 0};
    Site t = at;
    /* the streets and the square, on the ground wherever it is */
    for (int lx = 0; lx < CHUNK; lx++)
        for (int lz = 0; lz < CHUNK; lz++) {
            int u, w;
            world_to_plan(v, x0 + lx, z0 + lz, &u, &w);
            if (plan_path(v, u, w)) {
                uint8_t *const col = blocks + WIDX(x0 + lx, 0, z0 + lz);
                col[h[lx][lz]] = s->path;
                for (int y = h[lx][lz] + 1; y < h[lx][lz] + 4; y++)
                    col[y] = B_AIR;
            }
        }
    for (int i = 0; i < VILLAGE_PLOTS; i++) {
        int a[2], b[2];                             /* is any of it (its eaves too) in the chunk? */
        for (int k = 0; k < 2; k++) {
            int u, w;
            plot_to_plan(i, k ? PLOT : -1, k ? PLOT : -1, &u, &w);
            plan_to_world(v, u, w, &a[k], &b[k]);
        }
        if ((a[0] > a[1] ? a[0] : a[1]) < x0 || (a[0] < a[1] ? a[0] : a[1]) >= x0 + CHUNK ||
            (b[0] > b[1] ? b[0] : b[1]) < z0 || (b[0] < b[1] ? b[0] : b[1]) >= z0 + CHUNK)
            continue;
        const House p = house_of(v, i);
        t.i = i, t.in = plot_house(v->kind[i]) ? p.in : 0;
        switch (v->kind[i]) {
        default: build_house(&t, &p); break;
        case PLOT_FIELD: build_field(&t); break;
        case PLOT_YARD: build_yard(&t); break;
        }
    }
    if (full())
        build_middle(&t);
    else
        build_well(&t);
    /* a bell and three lamps at the square's corners, lamps at the streets' ends */
    static const int8_t round[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (int k = 0; k < 4; k++) {
        const int du = round[k][0], dw = round[k][1];
        const int cu = MID + (k & 1 ? 5 : -5), cw = MID + (k & 2 ? 5 : -5);
        set_plan(&t, cu, 1, cw, k ? t.lamp : s->base), set_plan(&t, cu, 2, cw, k ? t.lamp : B_BELL);
        if (k)
            set_plan(&t, cu, 3, cw, B_LANTERN);
        const int eu = MID + du * 23 + dw * 2, ew = MID + dw * 23 + du * 2;
        set_plan(&t, eu, 1, ew, t.lamp), set_plan(&t, eu, 2, ew, B_LANTERN);
    }
}

/* the plot whose eaves or awning (u, w) is under, one block round it; -1 none */
static int near_plot(int u, int w, int *du, int *dv)
{
    for (int i = 0; i < VILLAGE_PLOTS; i++) {
        const int a = u - PLOTS[i][0], b = w - PLOTS[i][1], way = PLOTS[i][2];
        *du = way < 2 ? a : b, *dv = way == 0 ? -b : way == 1 ? b : way == 2 ? -a : a;
        if (*du >= -1 && *du <= PLOT && *dv >= -1 && *dv <= PLOT)
            return i;
    }
    return -1;
}

/* What stands highest in each column of a village of 3.0, from a model of it made once: its plots
 * with the blocks round them, then the middle. */
static const uint8_t *seen_from_far(const Village *v)
{
    static uint8_t top[VILLAGE_PLOTS + 1][PLOT + 2][PLOT + 2][2];          /* how high, and of what */
    static int x0, z0;
    static uint32_t h;
    if (x0 == v->x0 && z0 == v->z0 && h == v->h && top[VILLAGE_PLOTS][2][2][0])
        return &top[0][0][0][0];
    static Block model[PLOT + 2][PLOT + 2][16];
    x0 = v->x0, z0 = v->z0, h = v->h;
    Site t = {v, &STYLE[v->style], 0, 0, 0, 0, 0, 1, S_PANE, S_FENCE, model};
    for (int i = 0; i <= VILLAGE_PLOTS; i++) {
        memset(model, 0, sizeof model);
        if (i == VILLAGE_PLOTS) {
            build_middle(&t);
        } else if (plot_house(v->kind[i])) {
            const House p = house_of(v, i);
            t.i = i, t.in = p.in;
            build_house(&t, &p);
        }
        for (int a = 0; a < PLOT + 2; a++)
            for (int b = 0; b < PLOT + 2; b++) {
                int y = 15;
                Block of = B_AIR;
                for (; y > 0; y--) {
                    of = model[a][b][y];
                    of = shape_stairs(of) ? MAT_CUBES[stairs_mat(of)] : shape_slab(of) ? MAT_CUBES[slab_mat(of)] : of;
                    if (of != B_AIR && !block_shaped(of))
                        break;
                }
                top[i][a][b][0] = (uint8_t)y, top[i][a][b][1] = (uint8_t)of;
            }
    }
    return &top[0][0][0][0];
}

int village_far(const Village *v, int x, int z, int *ground, int *top)
{
    const Style *s = &STYLE[v->style];
    int u, w, du, dv;
    world_to_plan(v, x, z, &u, &w);
    *top = 0;
    if (plan_path(v, u, w))
        *ground = s->path;
    if (full() && abs(u - MID) <= 2 && abs(w - MID) <= 2) {
        const uint8_t *const m = seen_from_far(v) + 2 * ((VILLAGE_PLOTS * (PLOT + 2) + u - MID + 2) * (PLOT + 2) + w - MID + 2);
        *top = m[0] ? m[1] : 0;
        return m[0];
    }
    if (abs(u - MID) <= 2 && abs(w - MID) <= 2) {
        *top = s->base;
        return WELL_H;
    }
    const int i = near_plot(u, w, &du, &dv);
    if (i < 0)
        return 0;
    const int kind = v->kind[i], on = (unsigned)du < PLOT && (unsigned)dv < PLOT;
    if (kind == PLOT_FIELD && on) {
        const int edge = du == 0 || du == PLOT - 1 || dv == 0 || dv == PLOT - 1;
        *ground = edge ? s->post : dv == 3 ? B_WATER : B_PEAT;
        const Block of = edge || dv == 3 ? B_AIR : crop(v, i, dv);
        *top = of < B_FAR ? of : B_BERRY_BUSH;          /* (the shaped ones: something green. Their own numbers made the cell wrong, and too high) */
        return *top != 0;
    }
    if (full() && plot_house(kind)) {
        const uint8_t *const m = seen_from_far(v) + 2 * ((i * (PLOT + 2) + du + 1) * (PLOT + 2) + dv + 1);
        *top = m[0] ? m[1] : 0;
        return m[0];
    }
    if (kind >= PLOT_FIELD)
        return 0;
    const House p = house_of(v, i);
    if (kind == PLOT_STORE && dv == -1 && (unsigned)du < PLOT) {
        *top = B_AWNING;
        return 3;
    }
    const int y = roof_at(kind, &p, du, dv);
    *top = y ? kind == PLOT_TOWER ? s->base : s->roof : 0;
    return y;
}
