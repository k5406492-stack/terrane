#include "map.h"
#include "assets.h"
#include "draw.h"
#include "far.h"
#include "gait.h"
#include "game.h"
#include "ui.h"
#include "village.h"
#include "worldgen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MapTile *tile_of(const Explored *e, int x, int z)
{
    const int tx = x >> MAP_TILE_LOG, tz = z >> MAP_TILE_LOG;
    for (int i = 0; i < e->n; i++)
        if (e->t[i].tx == tx && e->t[i].tz == tz)
            return &e->t[i];
    return 0;
}

void explored_free(Explored *e) { free(e->t), memset(e, 0, sizeof *e); }

int explored_at(const Explored *e, int x, int z)
{
    const MapTile *t = tile_of(e, x, z);
    return t && (t->row[(z >> MAP_CELL_LOG) & (MAP_TILE_CELLS - 1)] >> ((x >> MAP_CELL_LOG) & (MAP_TILE_CELLS - 1)) & 1);
}

int explored_see(Explored *e, int x, int z)
{
    MapTile *t = tile_of(e, x, z);
    if (!t) {
        if (e->n >= MAP_TILES_MOST)
            return -1;
        if (e->n == e->cap) {
            const int cap = e->cap ? e->cap * 2 : 8;
            MapTile *p = realloc(e->t, (size_t)cap * sizeof *p);
            if (!p)
                return -1;
            e->t = p, e->cap = cap;
        }
        t = &e->t[e->n++];
        memset(t, 0, sizeof *t);
        t->tx = (int16_t)(x >> MAP_TILE_LOG), t->tz = (int16_t)(z >> MAP_TILE_LOG);
    }
    uint32_t *row = &t->row[(z >> MAP_CELL_LOG) & (MAP_TILE_CELLS - 1)];
    const uint32_t bit = 1u << ((x >> MAP_CELL_LOG) & (MAP_TILE_CELLS - 1));
    const int fresh = !(*row & bit);
    *row |= bit;
    return fresh;
}

void map_walked(Game *g)
{
    Explored *const e = &g->explored;
    const int cx = FLOOR(g->player.x) >> MAP_CELL_LOG, cz = FLOOR(g->player.z) >> MAP_CELL_LOG;
    if (e->any && cx == e->last_cx && cz == e->last_cz)
        return;
    e->last_cx = cx, e->last_cz = cz, e->any = 1;
    const int far = MAP_SIGHT >> MAP_CELL_LOG;
    for (int z = -far; z <= far; z++)
        for (int x = -far; x <= far; x++)
            if (x * x + z * z <= far * far && explored_see(e, (cx + x) * (1 << MAP_CELL_LOG), (cz + z) * (1 << MAP_CELL_LOG)) > 0)
                e->seen++;
}

/* ---- the sheet ---- */

#define MAP_X 14                          /* the land's picture on the screen */
#define MAP_Y 14
#define MAP_W 292
#define MAP_H 196
#define ZOOMS 4                           /* 1, 2, 4, 8 blocks to a dot */
#define TILES_X 38                        /* tiles of 8 x 8 dots: those across it, and those down */
#define TILES_Z 26

#define PAPER RGB(226, 206, 160)
#define PAPER_OLD RGB(214, 186, 132)
#define INK RGB(74, 52, 32)

/* The land as it has been drawn so far, by the tile: each has its own place (its number, round the
 * ends), so moving over the map leaves what is still in it where it is. */
static uint16_t land[TILES_Z * 8][TILES_X * 8];
static int32_t made_x[TILES_Z][TILES_X], made_z[TILES_Z][TILES_X];
static uint8_t made[TILES_Z][TILES_X];                    /* 1 + how it was drawn; 0: not yet */
static uint32_t made_seed;
static int made_kind = -1;

static int around(int v, int n) { v %= n; return v < 0 ? v + n : v; }

static uint32_t speck(int x, int z)                        /* paper isn't even: the same speck in the same place */
{
    uint32_t h = (uint32_t)x * 0x8DA6B343u ^ (uint32_t)z * 0xD8163841u;
    h ^= h >> 13, h *= 0x7FEB352Du;
    return h ^ h >> 16;
}

static uint16_t mixed(uint16_t a, uint16_t b, int n)       /* n / 16 of b */
{
    const int r = (a >> 11) * (16 - n) + (b >> 11) * n, g = (a >> 5 & 63) * (16 - n) + (b >> 5 & 63) * n,
              c = (a & 31) * (16 - n) + (b & 31) * n;
    return (uint16_t)(r >> 4 << 11 | g >> 4 << 5 | c >> 4);
}

static uint16_t lit(uint16_t a, int n)                     /* n / 16 of its light */
{
    const int r = (a >> 11) * n >> 4, g = (a >> 5 & 63) * n >> 4, b = (a & 31) * n >> 4;
    return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
}

/* what a block looks like from above, in one colour */
static uint16_t block_colour(int b)
{
    static uint16_t of[B_COUNT];
    static uint8_t done[B_COUNT];
    if (b <= 0 || b >= B_COUNT)
        return PAPER;
    if (!done[b]) {
        const uint16_t *const t = TEX_PIXELS[BLOCK_TEX[b][0]];
        unsigned r = 0, g = 0, c = 0;
        for (int i = 0; i < 256; i++)
            r += t[i] >> 11, g += t[i] >> 5 & 63, c += t[i] & 31;
        of[b] = (uint16_t)(r >> 8 << 11 | g >> 8 << 5 | c >> 8), done[b] = 1;
    }
    return of[b];
}

/* Tile (tx, tz) of zoom `log`: the land as it is from far off (far.h), hills lit from the north;
 * or, for a treasure map, only its shores and heights in ink. */
static void draw_tile(uint32_t seed, int tx, int tz, int log, int ink)
{
    static uint32_t cell[64];
    uint16_t(*const to)[TILES_X * 8] = &land[around(tz, TILES_Z) * 8];
    const int left = around(tx, TILES_X) * 8;
    int deep[2][2] = {{0}};
    worldgen_far_tile(seed, tx, tz, log, cell, 8);
    for (int k = 0; k < 4; k++) {                          /* (how deep water is: a look at each quarter) */
        const uint32_t c = cell[(k >> 1) * 32 + 16 + (k & 1) * 4 + 2];
        if (FAR_BLOCK(c) == B_WATER)
            deep[k >> 1][k & 1] = SEA_LEVEL - worldgen_height(seed, (tx * 8 + (k & 1) * 4 + 2) * (1 << log), (tz * 8 + (k >> 1) * 4 + 2) * (1 << log));
    }
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            const uint32_t c = cell[j * 8 + i], n = cell[(j ? j - 1 : 0) * 8 + i], s = cell[(j ? j : 1) * 8 + i];
            const uint32_t w = cell[j * 8 + (i ? i - 1 : 0)];
            const int crown = FAR_HI(c) > 0, b = crown ? (int)FAR_LEAF(c) : (int)FAR_BLOCK(c);
            const int rise = FAR_TOP(s) - FAR_TOP(n), wet = b == B_WATER;
            const uint32_t h = speck(tx * 8 + i, tz * 8 + j);
            uint16_t o;
            if (ink) {
                const int shore = wet != (FAR_BLOCK(n) == B_WATER) || wet != (FAR_BLOCK(w) == B_WATER);
                o = wet ? ((tz * 8 + j) % 5 == 0 && (tx * 8 + i + (tz * 8 + j) / 5 * 3) % 9 < 5 ? mixed(PAPER_OLD, INK, 5) : mixed(PAPER_OLD, RGB(120, 130, 120), 6))
                        : rise < 0 ? mixed(PAPER_OLD, INK, 4) : crown ? mixed(PAPER_OLD, RGB(120, 110, 50), 5) : PAPER_OLD;
                o = shore ? INK : o;
            } else {
                o = block_colour(b);
                if (wet) {
                    const int d = deep[j >> 2][i >> 2] + (int)(h & 3);
                    o = lit(o, d > 9 ? 11 : d > 5 ? 13 : 16);
                } else {
                    o = lit(o, rise > 0 ? 19 : rise < 0 ? 12 : 16);
                }
                o = mixed(o, PAPER, 3);                    /* (old paper shows through) */
            }
            to[j][left + i] = (h >> 8 & 7) == 0 ? lit(o, 15) : o;
        }
}

/* How the map lies: the dot at its top left, in dots of its zoom from the world's middle. */
static int left_dot(const Game *g) { return (g->map_x >> g->map_zoom) - MAP_W / 2; }
static int top_dot(const Game *g) { return (g->map_z >> g->map_zoom) - MAP_H / 2; }

/* Is any of a tile to be seen? */
static int tile_shows(const Game *g, int tx, int tz)
{
    if (g->map_open >= MAP_TREASURE)
        return 1;
    const int size = 8 << g->map_zoom, step = size < 1 << MAP_CELL_LOG ? size : 1 << MAP_CELL_LOG;
    /* (a piece's ragged edge reaches some dots out of it) */
    for (int z = -step; z <= size; z += step)
        for (int x = -step; x <= size; x += step)
            if (explored_at(&g->explored, tx * size + x, tz * size + z))
                return 1;
    return 0;
}

/* Make up to n tiles that are missing, from the middle out. Returns how many still are. */
static int make_tiles(const Game *g, int n)
{
    const uint8_t how = (uint8_t)(1 + g->map_zoom + ZOOMS * (g->map_open >= MAP_TREASURE));
    if (made_seed != g->world.seed || made_kind != worldgen_land_kind())
        memset(made, 0, sizeof made), made_seed = g->world.seed, made_kind = worldgen_land_kind();
    const int x0 = left_dot(g) >> 3, z0 = top_dot(g) >> 3, x1 = (left_dot(g) + MAP_W - 1) >> 3, z1 = (top_dot(g) + MAP_H - 1) >> 3;
    const int mx = (x0 + x1) >> 1, mz = (z0 + z1) >> 1;
    int missing = 0;
    for (int r = 0; r <= TILES_X / 2 + 1; r++)
        for (int tz = mz - r; tz <= mz + r; tz++)
            for (int tx = mx - r; tx <= mx + r; tx += tz == mz - r || tz == mz + r ? 1 : 2 * r) {
                if (tx < x0 || tx > x1 || tz < z0 || tz > z1)
                    continue;
                const int a = around(tx, TILES_X), b = around(tz, TILES_Z);
                if ((made[b][a] == how && made_x[b][a] == tx && made_z[b][a] == tz) || !tile_shows(g, tx, tz))
                    continue;
                if (n-- <= 0) {
                    missing++;
                    continue;
                }
                draw_tile(g->world.seed, tx, tz, g->map_zoom, g->map_open >= MAP_TREASURE);
                made[b][a] = how, made_x[b][a] = tx, made_z[b][a] = tz;
            }
    return missing;
}

/* ---- what is marked on it ---- */

static const char *const MARK[] = {
    /* where the world started: a flag */
    "..#...." "..##..." "..####." "..##..." "..#...." "..#...." ".###...",
    /* a bed */
    "......." "#......" "#......" "#o#####" "#######" "#.....#" ".......",
    /* a house */
    "...#..." "..###.." ".#####." "#######" ".#####." ".##.##." ".##.##.",
};
enum { MARK_START, MARK_BED, MARK_HOUSE };

static void dot(uint16_t *fb, int x, int y, uint16_t c)
{
    if (x >= MAP_X && x < MAP_X + MAP_W && y >= MAP_Y && y < MAP_Y + MAP_H)
        fb[y * SCREEN_W + x] = c;
}

/* A 7 x 7 mark, its middle at (x, y), with a pale edge so it shows on anything. */
static void mark(uint16_t *fb, const char *m, int x, int y, uint16_t c)
{
    for (int turn = 0; turn < 2; turn++)
        for (int i = 0; i < 49; i++)
            if (m[i] != '.')
                for (int k = 0; k < (turn ? 1 : 9); k++)
                    dot(fb, x + i % 7 - 3 + (turn ? 0 : k % 3 - 1), y + i / 7 - 3 + (turn ? 0 : k / 3 - 1),
                        turn ? m[i] == 'o' ? RGB(255, 255, 255) : c : RGB(250, 244, 226));
}

/* An arrow head the way yaw goes (0: down the map), its middle at (x, y). */
static void arrow(uint16_t *fb, int x, int y, int yaw, uint16_t c)
{
    const fix s = fsin(yaw), k = fcos(yaw);
    for (int turn = 0; turn < 2; turn++)                /* its pale edge first */
        for (int j = -8; j <= 8; j++)
            for (int i = -8; i <= 8; i++) {
                /* in sixteenths of a dot: from its middle to its tip, and across */
                const int on = (int)((i * s + j * k) >> 12), side = size_of((int)((i * k - j * s) >> 12)), more = turn ? 0 : 20;
                if (on < 100 + more && on > -72 - more && side * 16 < (100 + 2 * more - on) * 8 && (on > -30 - more || side * 8 > (-30 - more - on) * 10))
                    dot(fb, x + i, y + j, turn ? c : RGB(250, 244, 226));
            }
}

/* where (x, z) is on the screen; 1 if on the sheet, so far in */
static int spot(const Game *g, int x, int z, int in, int *px, int *py)
{
    *px = MAP_X + (x >> g->map_zoom) - left_dot(g), *py = MAP_Y + (z >> g->map_zoom) - top_dot(g);
    return *px >= MAP_X + in && *px < MAP_X + MAP_W - in && *py >= MAP_Y + in && *py < MAP_Y + MAP_H - in;
}

/* A name beside its mark, on the right or else on the left, unless it would cover one of the `n`
 * boxes (x, y, w, h) that are there already. Returns how many there are then. */
static int name_at(uint16_t *fb, const char *s, int x, int y, int16_t (*box)[4], int n)
{
    const int w = draw_text_width(s, 1);
    int at = 0, free = 0;
    for (int side = 0; side < 2 && !free; side++) {
        at = side ? x - 7 - w : x + 7;
        free = at >= MAP_X + 2 && at + w <= MAP_X + MAP_W - 2 && y >= MAP_Y + 6 && y <= MAP_Y + MAP_H - 6;
        for (int i = 0; i < n && free; i++)
            free = at >= box[i][0] + box[i][2] || at + w <= box[i][0] || y - 5 >= box[i][1] + box[i][3] || y + 5 <= box[i][1];
    }
    if (!free)
        return n;
    for (int k = 0; k < 9; k++)
        if (k != 4)
            draw_text(fb, s, at + k % 3 - 1, y - 4 + k / 3 - 1, 1, RGB(244, 232, 202));
    draw_text(fb, s, at, y - 4, 1, INK);
    box[n][0] = (int16_t)at, box[n][1] = (int16_t)(y - 5), box[n][2] = (int16_t)w, box[n][3] = 10;
    return n + 1;
}

/* The villages on the sheet whose middle you have been near: at most one in an area. Looking for
 * them takes long on a wide map, so they are kept until it moves or you have seen more. */
static void villages(const Game *g, uint16_t *fb)
{
    static struct { char name[24]; int x, z; } on[64];
    static int n, was_x, was_z, was_zoom = -1, was_kind;
    static unsigned was_seen;
    static uint32_t was_seed;
    if (was_x != g->map_x || was_z != g->map_z || was_zoom != g->map_zoom || was_seen != g->explored.seen || was_seed != g->world.seed ||
        was_kind != worldgen_land_kind()) {
        const int dots = 1 << g->map_zoom, area = 1 << VILLAGE_LOG;
        const int x0 = (left_dot(g) * dots) >> VILLAGE_LOG, z0 = (top_dot(g) * dots) >> VILLAGE_LOG;
        n = 0, was_x = g->map_x, was_z = g->map_z, was_zoom = g->map_zoom, was_seen = g->explored.seen, was_seed = g->world.seed;
        was_kind = worldgen_land_kind();
        for (int az = z0; az <= z0 + MAP_H * dots / area + 1; az++)
            for (int ax = x0; ax <= x0 + MAP_W * dots / area + 1; ax++) {
                int seen = 0, x, z;                         /* (nowhere in it: no need to look) */
                for (int k = 0; k < area * area >> 2 * MAP_CELL_LOG && !seen; k++)
                    seen = explored_at(&g->explored, ax * area + (k % (area >> MAP_CELL_LOG) << MAP_CELL_LOG),
                                       az * area + (k / (area >> MAP_CELL_LOG) << MAP_CELL_LOG));
                const Village *const v = seen ? village_in_area(g->world.seed, ax, az) : 0;
                if (!v)
                    continue;
                village_middle(v, &x, &z);
                if (n < (int)(sizeof on / sizeof *on) && explored_at(&g->explored, x, z))
                    snprintf(on[n].name, sizeof on[n].name, "%s", village_name(v)), on[n].x = x, on[n++].z = z;
            }
    }
    int16_t box[2 * 64][4];
    int boxes = 0, px, py;
    for (int i = 0; i < n; i++)                             /* all the houses first: no name covers one */
        if (spot(g, on[i].x, on[i].z, 4, &px, &py)) {
            mark(fb, MARK[MARK_HOUSE], px, py, RGB(150, 74, 40));
            box[boxes][0] = (int16_t)(px - 4), box[boxes][1] = (int16_t)(py - 4), box[boxes][2] = box[boxes][3] = 9, boxes++;
        }
    for (int i = 0; i < n; i++)
        if (spot(g, on[i].x, on[i].z, 4, &px, &py))
            boxes = name_at(fb, on[i].name, px, py, box, boxes);
}

static const char *way_name(int dx, int dz)                /* north is up the map: -z */
{
    static const char *const WAY[8] = {"south", "south-east", "east", "north-east", "north", "north-west", "west", "south-west"};
    return WAY[(heading(dx * 256, dz * 256) + DEG(22)) / DEG(45) & 7];
}

static int far_off(int dx, int dz)                         /* in blocks (up to 60000) */
{
    const uint64_t v = (uint64_t)((int64_t)dx * dx + (int64_t)dz * dz);
    uint32_t r = 0;
    for (uint32_t b = 1u << 16; b; b >>= 1)
        if ((uint64_t)(r | b) * (r | b) <= v)
            r |= b;
    return (int)r;
}

static void marks(const Game *g, uint16_t *fb)
{
    const int you_x = FLOOR(g->player.x), you_z = FLOOR(g->player.z), treasure = g->map_open >= MAP_TREASURE;
    int px, py;
    if (treasure) {
        if (spot(g, g->map_open != MAP_TREASURE ? g->cross_x : g->hunt.x, g->map_open != MAP_TREASURE ? g->cross_z : g->hunt.z, 2, &px, &py))
            for (int turn = 0; turn < 2; turn++)
                for (int k = -6; k <= 6; k++)
                    for (int e = turn ? 0 : -1; e <= (turn ? 1 : 2); e++)
                        dot(fb, px + k + e, py + k, turn ? RGB(196, 34, 24) : PAPER), dot(fb, px - k + e, py + k, turn ? RGB(196, 34, 24) : PAPER);
    } else {
        villages(g, fb);
        if (spot(g, FLOOR(g->spawn_x), FLOOR(g->spawn_z), 4, &px, &py))
            mark(fb, MARK[MARK_START], px, py, RGB(28, 104, 48));
        if (g->has_bed && g->bed_realm == REALM_SURFACE && spot(g, g->bed_x, g->bed_z, 4, &px, &py))
            mark(fb, MARK[MARK_BED], px, py, RGB(190, 40, 36));
    }
    if (g->world.realm != REALM_SURFACE && g->world.realm != REALM_DEEPS)
        return;
    if (spot(g, you_x, you_z, 6, &px, &py)) {
        arrow(fb, px, py, g->player.yaw, RGB(30, 60, 170));
        return;
    }
    /* off the sheet: at its edge, the way you are */
    const int cx = MAP_X + MAP_W / 2, cy = MAP_Y + MAP_H / 2, wx = MAP_W / 2 - 9, wy = MAP_H / 2 - 9;
    const int dx = px - cx, dy = py - cy;
    if (abs(dx) * wy > abs(dy) * wx)
        px = cx + (dx > 0 ? wx : -wx), py = cy + dy * wx / abs(dx);
    else
        py = cy + (dy > 0 ? wy : -wy), px = cx + dx * wy / (dy ? abs(dy) : 1);
    arrow(fb, px, py, heading(dx * 256, dy * 256), RGB(30, 60, 170));
}

/* ---- the screen ---- */

/* the surface and the Deeps under it are one: the same places, one over the other */
static int one_land(int realm) { return realm == REALM_DEEPS ? REALM_SURFACE : realm; }
static int died_here(const Game *g) { return g->died.on && one_land(g->died.realm) == one_land(g->world.realm); }
static int died_height(const Game *g) { return g->died.y - (g->died.realm == REALM_DEEPS ? DEEP_UP : 0); }

int map_use(Game *g, int item)
{
    static char line[64];
    if (item == I_COMPASS) {
        const int dx = FLOOR(g->spawn_x) - FLOOR(g->player.x), dz = FLOOR(g->spawn_z) - FLOOR(g->player.z), far = far_off(dx, dz);
        if (g->world.realm != REALM_SURFACE && g->world.realm != REALM_DEEPS)
            snprintf(line, sizeof line, "It finds no north here");
        else if (far < 4)
            snprintf(line, sizeof line, "This is where you started");
        else
            snprintf(line, sizeof line, "You started %d blocks to the %s", far, way_name(dx, dz));
        game_note(g, line);
        return 1;
    }
    if (item == I_LAST_COMPASS) {
        const int dx = g->died.x - FLOOR(g->player.x), dz = g->died.z - FLOOR(g->player.z), far = far_off(dx, dz);
        static const char *const WHERE[REALMS] = {[REALM_HOLLOW] = "in the Netherglow", [REALM_EMBER] = "in the Ember", [REALM_END] = "at the World's End"};
        if (!g->died.on)
            snprintf(line, sizeof line, "It trembles. You have not died yet");
        else if (!died_here(g))
            snprintf(line, sizeof line, "You died %s", WHERE[g->died.realm] ? WHERE[g->died.realm] : "in the world above");
        else if (far < 4)
            snprintf(line, sizeof line, "You died here, at height %d", died_height(g));
        else
            snprintf(line, sizeof line, "You died %d blocks to the %s, height %d", far, way_name(dx, dz), died_height(g));
        game_note(g, line);
        return 1;
    }
    if (item != I_MAP)
        return 0;
    if (g->world.realm != REALM_SURFACE && g->world.realm != REALM_DEEPS) {
        game_note(g, "The map shows only the surface");
        return 1;
    }
    g->map_zoom = g->map_zoom < 0 || g->map_zoom >= ZOOMS ? 0 : g->map_zoom;       /* (as you left it) */
    map_open(g, MAP_LAND, FLOOR(g->player.x), FLOOR(g->player.z));
    return 1;
}

void map_open(Game *g, int which, int x, int z)
{
    g->map_open = which, g->map_x = x, g->map_z = z, g->map_drawn = 0, g->note_ms = 0;
    hand_do(&g->hand, HAND_PUT);
}

void map_keys(Game *g, const Input *in)
{
    if (g->map_open == MAP_BEACON) {
        beacon_keys(g, in);
        return;
    }
    if (in->back || in->bag || in->ok) {
        g->map_open = MAP_SHUT;
        return;
    }
    const int step = 24 << g->map_zoom, edge = WORLD_LIMIT - 1;
    g->map_x = clampi(g->map_x + in->nav_x * step, -edge, edge), g->map_z = clampi(g->map_z + in->nav_y * step, -edge, edge);
    g->map_zoom = clampi(g->map_zoom - in->hotbar_delta, 0, ZOOMS - 1);             /* (+ is nearer) */
}

/* The sheet itself: paper on a table, its edges torn. */
static void sheet(uint16_t *fb, uint16_t paper)
{
    ui_dirt(fb, 0, SCREEN_H, 7);
    for (int y = 4; y < 220; y++) {
        const int l = 4 + (int)(speck(y / 3, 1) % 3), r = SCREEN_W - 4 - (int)(speck(y / 3, 2) % 3);
        for (int x = l; x < r; x++) {
            const int up = 4 + (int)(speck(x / 3, 3) % 3), down = 219 - (int)(speck(x / 3, 4) % 3);
            if (y < up || y > down)
                continue;
            const int rim = x < l + 2 || x > r - 3 || y < up + 2 || y > down - 2;
            const uint32_t h = speck(x, y) & 15;
            fb[y * SCREEN_W + x] = rim ? mixed(paper, INK, 6) : h == 0 ? lit(paper, 15) : h == 1 ? mixed(paper, RGB(255, 255, 255), 3) : paper;
        }
    }
}

int map_draw(Game *g, uint16_t *fb)
{
    static const uint8_t AT_ONCE[ZOOMS] = {16, 16, 12, 10};    /* tiles made in a frame: far-off ones take longer */
    const int treasure = g->map_open >= MAP_TREASURE, missing = make_tiles(g, AT_ONCE[g->map_zoom]);
    const int x0 = left_dot(g), z0 = top_dot(g), dots = 1 << g->map_zoom;
    sheet(fb, treasure ? PAPER_OLD : PAPER);
    for (int y = 0; y < MAP_H; y++) {
        uint16_t *const to = &fb[(MAP_Y + y) * SCREEN_W + MAP_X];
        const int dz = z0 + y, b = around(dz >> 3, TILES_Z);
        const uint16_t *const from = land[b * 8 + (dz & 7)];
        int cell_x = INT32_MIN, cell_z = 0, seen = 0;
        for (int x = 0; x < MAP_W; x++) {
            const int dx = x0 + x, a = around(dx >> 3, TILES_X);
            if (!made[b][a] || made_x[b][a] != dx >> 3 || made_z[b][a] != dz >> 3 ||
                made[b][a] != 1 + g->map_zoom + ZOOMS * treasure)
                continue;
            if (!treasure) {                    /* only where you have been, its edge ragged */
                const uint32_t h = speck(dx, dz);
                const int cx = ((dx + (int)(h % 5) - 2) * dots) >> MAP_CELL_LOG, cz = ((dz + (int)(h / 5 % 5) - 2) * dots) >> MAP_CELL_LOG;
                if (cx != cell_x || cz != cell_z)
                    cell_x = cx, cell_z = cz, seen = explored_at(&g->explored, cx * (1 << MAP_CELL_LOG), cz * (1 << MAP_CELL_LOG));
                if (!seen)
                    continue;
            }
            to[x] = from[a * 8 + (dx & 7)];
        }
    }
    marks(g, fb);
    /* below it: the scale, and the keys */
    char line[64];
    draw_fill(fb, 8, 230, 40, 1, UI_WHITE), draw_fill(fb, 8, 227, 1, 4, UI_WHITE), draw_fill(fb, 47, 227, 1, 4, UI_WHITE);
    snprintf(line, sizeof line, "%d blocks", 40 * dots);
    ui_text(fb, line, 52, 226, UI_WHITE);
    if (treasure) {
        const int temple = g->map_open != MAP_TREASURE;
        const int dx = (temple ? g->cross_x : g->hunt.x) - FLOOR(g->player.x), dz = (temple ? g->cross_z : g->hunt.z) - FLOOR(g->player.z);
        snprintf(line, sizeof line, "It lies %d blocks to the %s", far_off(dx, dz), way_name(dx, dz));
        ui_text(fb, line, SCREEN_W - 8 - draw_text_width(line, 1), 226, UI_HINT);
    } else {
        const char *const keys = "Arrows: move   + -: zoom   Esc: back";
        ui_text(fb, keys, SCREEN_W - 8 - draw_text_width(keys, 1), 226, UI_GREY);
    }
    return !missing;
}

uint32_t map_key(const Game *g)
{
    if (g->map_open == MAP_BEACON)
        return beacon_key(g);
    uint32_t h = 2166136261u;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    MIX(g->map_open), MIX(g->map_x), MIX(g->map_z), MIX(g->map_zoom), MIX(g->explored.seen);
    MIX(FLOOR(g->player.x)), MIX(FLOOR(g->player.z)), MIX(g->player.yaw >> 6);
#undef MIX
    return h;
}

/* ---- the compass ---- */

/* the way its needle points: 0 .. 63, 0 straight ahead, clockwise; -1: there is none to be seen */
static int needle(const Game *g)
{
    const int held = game_held(g);
    if (held == I_LAST_COMPASS) {
        if (!died_here(g))
            return (int)(g->day_ms / 250) & 63;
        const int to = heading((FIX(g->died.x) - g->player.x) / 4, (FIX(g->died.z) - g->player.z) / 4);
        return ((to - g->player.yaw + ANGLE_STEPS / 128) & ANGLE_MASK) / (ANGLE_STEPS / 64);
    }
    int has = held == I_COMPASS;
    if (held == I_MAP || held == I_TREASURE_MAP)
        for (int i = 0; i < HOTBAR_SLOTS; i++)
            has |= g->inv[i].count && g->inv[i].item == I_COMPASS;
    if (!has)
        return -1;
    if (g->world.realm != REALM_SURFACE && g->world.realm != REALM_DEEPS)
        return (int)(g->day_ms / 250) & 63;                 /* it doesn't know: round and round */
    const int to = heading((g->spawn_x - g->player.x) / 4, (g->spawn_z - g->player.z) / 4);
    return ((to - g->player.yaw + ANGLE_STEPS / 128) & ANGLE_MASK) / (ANGLE_STEPS / 64);
}

void map_hud(const Game *g, uint16_t *fb)
{
    const int at = needle(g);
    if (at < 0)
        return;
    const int cx = SCREEN_W - 21, cy = 20;
    const fix s = fsin(at * (ANGLE_STEPS / 64)), c = fcos(at * (ANGLE_STEPS / 64));
    for (int y = -17; y <= 17; y++)
        for (int x = -17; x <= 17; x++) {
            const int d = x * x + y * y;
            if (d > 17 * 17 + 8)
                continue;
            uint16_t o = d > 15 * 15 + 8 ? RGB(40, 42, 48) : d > 13 * 13 + 6 ? (x + y < 0 ? RGB(238, 240, 246) : RGB(140, 144, 156))
                                                                          : (x + y < -4 ? RGB(196, 200, 214) : RGB(214, 218, 228));
            if (d <= 13 * 13 + 6 && d > 11 * 11 && (!x || !y))
                o = RGB(90, 94, 106);
            /* the needle: along it, and across */
            const int along = (int)((x * s - y * c) >> 12), across = size_of((int)((x * c + y * s) >> 12));
            if (d <= 13 * 13 && size_of(along) < 11 * 16 && across * 11 < (11 * 16 - size_of(along)) * 3)
                o = along > 0 ? across * 22 < (11 * 16 - along) * 3 && x + y < 0 ? RGB(255, 96, 80) : RGB(208, 36, 30) : RGB(70, 74, 88);
            if (d <= 2)
                o = RGB(250, 250, 250);
            fb[(cy + y) * SCREEN_W + cx + x] = o;
        }
}

uint32_t map_hud_key(const Game *g) { return (uint32_t)(1 + needle(g)); }
