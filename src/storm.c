#include "storm.h"
#include "game.h"
#include "worldgen.h"
#include "draw.h"
#include "daytime.h"
#include <string.h>

static uint32_t rnd(Storm *z)
{
    uint32_t x = z->rng;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return z->rng = x;
}

void storm_reset(Storm *z)
{
    memset(z, 0, sizeof *z);
    z->rng = 0x7A31C9D5u, z->wait_ms = 8000;
}

static fix off(fix a, fix b) { return a > b ? a - b : b - a; }

void storm_strike(Game *g, int x, int zz)
{
    Storm *const z = &g->storm;
    const World *const w = &g->world;
    const int y = world_ground(w, x, zz) + 1;
    z->x = FIX(x) + FIX_ONE / 2, z->y = FIX(y), z->z = FIX(zz) + FIX_ONE / 2;
    z->bolt_ms = BOLT_MS, z->shape = rnd(z) | 1u;
    motes_add(&g->motes, M_SPARK, z->x, z->y + FIX_ONE / 4, z->z, FIX_ONE / 3, 900, RGB(214, 226, 255), 16);
    motes_add(&g->motes, M_SMOKE, z->x, z->y + FIX_ONE / 4, z->z, FIX_ONE / 2, 60, 0, 6);
    const Player *const p = &g->player;
    if (off(p->x, z->x) < FIX(14) && off(p->z, z->z) < FIX(14))
        deed_do(g, DEED_STORM);
    if (off(p->x, z->x) < FIX(3) && off(p->z, z->z) < FIX(3) && off(p->y, z->y) < FIX(4))
        game_hurt(g, 5, HURT_BOLT);
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *const f = &g->foes.f[i];
        if (!f->alive || f->dying_ms || off(f->x, z->x) >= FIX(4) || off(f->z, z->z) >= FIX(4) || off(f->y, z->y) >= FIX(4))
            continue;
        if (f->kind == F_PUFFCAP)
            f->charged = 1;
        else
            game_strike_foe(g, i, 5, z->x, z->z);
    }
}

/* the cell on the ground of column (x, z), or that of the snow lying on it */
int storm_snow_at(const World *w, int x, int z)
{
    const int y = world_ground(w, x, z);
    return y > 0 && y < WORLD_H && shape_snow(world_get(w, x, y, z)) ? y : y + 1;
}

/* Snow settles: a few blocks at a time near you, so that a picture standing still is seldom made anew; and thaws. */
static void settle_snow(Game *g, int falls)
{
    Storm *const z = &g->storm;
    World *const w = &g->world;
    int n = 0;
    for (int k = 0; k < 60 && n < 10; k++) {
        const int x = FLOOR(g->player.x) + (int)(rnd(z) >> 8) % 33 - 16, zz = FLOOR(g->player.z) + (int)(rnd(z) >> 8) % 33 - 16;
        const int y = storm_snow_at(w, x, zz);
        if (y < 2 || y >= WORLD_H - 1)
            continue;
        const Block top = world_get(w, x, y, zz), under = world_get(w, x, y - 1, zz);
        const int high = shape_snow(top) ? snow_high(top) : 0;
        if (falls) {
            if (z->settled >= SNOW_MOST || high == SNOW_LAYERS || !world_open_sky(w, x, y, zz) || (top && !high))
                continue;
            if (!high && (!block_solid(under) || shape_only(under) || under == B_ICE || under == B_PACKED_ICE || under == B_LAVA))
                continue;
            if (off(g->player.x, FIX(x) + FIX_ONE / 2) < FIX(2) && off(g->player.z, FIX(zz) + FIX_ONE / 2) < FIX(2))
                continue;                       /* (not round your feet) */
            const int region = worldgen_region(w->seed, x, zz);
            if (region != REGION_COLD && region != REGION_SPIRES && region != REGION_HIGHLANDS)
                continue;
            world_edit(w, x, y, zz, snow_of(high + 1)), z->settled++, n++;
        } else if (high > 1) {                  /* (the one layer that was always there stays) */
            world_edit(w, x, y, zz, snow_of(high - 1)), z->settled -= z->settled > 0, n++;
        }
    }
    if (n)
        g->changes++;
}

/* dark enough for them, no clouds, no roof of rock over all: 0 .. 256 */
static int clear_night(const Game *g)
{
    if (g->world.realm != REALM_SURFACE || g->clock_off || g->weather.level > 64)
        return 0;
    return clampi((92 - day_light(g->day_ms, 257)) * 6, 0, 256) * (64 - g->weather.level) / 64;
}

static uint32_t of_night(uint32_t n) { n *= 2654435761u; return (n ^ n >> 15) * 0x85EBCA77u >> 12; }

int storm_star(const Game *g, int *yaw, int *up)
{
    const uint32_t no = (uint32_t)(g->day_ms / STAR_EVERY_MS), r = of_night(no + g->days * 977u + g->world.seed);
    const int at = g->day_ms % STAR_EVERY_MS - (int)(r % (STAR_EVERY_MS - STAR_MS));
    if ((r >> 13 & 1) || at < 0 || at >= STAR_MS || clear_night(g) < 128)
        return 0;
    *yaw = (int)(r >> 3 & ANGLE_MASK), *up = DEG(24) + DEG(26) * (int)(r >> 14 & 15) / 16;
    return 1 + at * 255 / STAR_MS;
}

void storm_night_draw(const Game *g, uint16_t *fb, const Camera *c)
{
    int yaw, up;
    const int star = storm_star(g, &yaw, &up);
    if (star)
        render_shooting_star(fb, c, yaw, up, star);
    if (g->storm.north > 8)
        render_aurora(fb, c, g->storm.north, g->day_ms);
}

uint32_t storm_night_key(const Game *g)
{
    int yaw, up;
    const uint32_t star = (uint32_t)storm_star(g, &yaw, &up);
    return star | (g->storm.north > 8 ? (uint32_t)(g->day_ms / 100) << 9 : 0);
}

void storm_update(Game *g, int dt)
{
    Storm *const z = &g->storm;
    const Weather *const v = &g->weather;
    const int out = g->world.realm == REALM_SURFACE && !g->clock_off;
    const int thunder = out && g->raining == STORM_RAIN && v->kind == FALLS_RAIN, by = dt * 256 / 12000 + 1;
    z->level = thunder && v->level > 128 ? (z->level + by > 256 ? 256 : z->level + by) : z->level > by ? z->level - by : 0;
    z->bolt_ms = z->bolt_ms > dt ? z->bolt_ms - dt : 0;
    /* the northern lights come and go slowly */
    if (!z->known || z->ncx != chunk_of(FLOOR(g->player.x)) || z->ncz != chunk_of(FLOOR(g->player.z))) {
        z->known = 1, z->ncx = chunk_of(FLOOR(g->player.x)), z->ncz = chunk_of(FLOOR(g->player.z));
        const int region = worldgen_region(g->world.seed, FLOOR(g->player.x), FLOOR(g->player.z));
        z->cold = region == REGION_COLD || region == REGION_SPIRES;
    }
    const int north = z->cold && of_night(g->days + g->world.seed) & 1 ? clear_night(g) : 0, bit = dt / 16 + 1;
    z->north = z->north < north ? (z->north + bit < north ? z->north + bit : north) : z->north - bit > north ? z->north - bit : north;
    if (z->north > 150)
        deed_do(g, DEED_LIGHTS);
    if (!out) {
        z->north = 0;
        z->bolt_ms = z->bow_ms = z->was = z->level = 0;
        return;
    }
    if (z->level > 160) {
        z->wait_ms -= dt;
        if (z->wait_ms <= 0) {
            z->wait_ms = 10000 + (int)(rnd(z) >> 4) % 20000;
            const int x = FLOOR(g->player.x) + (int)(rnd(z) >> 8) % (2 * BOLT_FAR + 1) - BOLT_FAR, zz = FLOOR(g->player.z) + (int)(rnd(z) >> 8) % (2 * BOLT_FAR + 1) - BOLT_FAR;
            storm_strike(g, x, zz);
        }
    }
    /* the sun comes out again: a rainbow */
    if (v->level > 200)
        z->was = v->kind == FALLS_RAIN;
    else if (z->was && !g->raining && v->level < 120)
        z->was = 0, z->bow_ms = BOW_MS;
    z->bow_ms = z->bow_ms > dt && !g->raining ? z->bow_ms - dt : 0;
    z->snow_ms += dt;
    if (z->snow_ms >= SNOW_EVERY_MS) {
        z->snow_ms = 0;
        if (v->kind == FALLS_SNOW)
            settle_snow(g, v->level > 128);
    }
}

static int flash_now(const Storm *z)             /* two quick ones: how bright, 0 .. 3 */
{
    const int gone = BOLT_MS - z->bolt_ms;
    return !z->bolt_ms ? 0 : gone < 90 ? 3 : gone < 150 ? 1 : gone < 230 ? 2 : gone < 300 ? 1 : 0;
}

uint32_t storm_key(const Storm *z) { return z->bolt_ms ? 1u + (uint32_t)flash_now(z) + (z->shape << 3) : 0; }

/* a point of it on the screen; 0: behind you */
static int seen_at(const Camera *c, const fix f[3], const fix u[3], fix sy, fix cy, fix x, fix y, fix z, int *px, int *py, int *per)
{
    const fix dx = (x - c->x) / 4, dy = (y - c->y) / 4, dz = (z - c->z) / 4;          /* (up to a hundred blocks: room to multiply) */
    const fix a = fmul(dx, f[0]) + fmul(dy, f[1]) + fmul(dz, f[2]);
    if (a < FIX_ONE / 4)
        return 0;
    const fix r = fmul(dx, cy) - fmul(dz, sy), v = fmul(dx, u[0]) + fmul(dy, u[1]) + fmul(dz, u[2]);
    if (r > 3 * a || r < -3 * a || v > 3 * a || v < -3 * a)
        return 0;
    *px = SCREEN_W / 2 + (int)((int64_t)r * 228 / a), *py = SCREEN_H / 2 - (int)((int64_t)v * 228 / a);
    *per = (int)(FIX(57) / (a >> 4));                      /* sixteenths of a pixel a block */
    return 1;
}

/* the picture that much nearer white: two dots at once */
static void brighten(uint16_t *fb, int how)
{
    typedef uint32_t __attribute__((may_alias)) Two;
    Two *p = (Two *)(void *)fb;
    if (how >= 3)
        for (int i = 0; i < SCREEN_W * SCREEN_H / 2; i++)
            p[i] += (~p[i] >> 1) & 0x7BEF7BEFu;
    else if (how == 2)
        for (int i = 0; i < SCREEN_W * SCREEN_H / 2; i++)
            p[i] += (~p[i] >> 2) & 0x39E739E7u;
    else
        for (int i = 0; i < SCREEN_W * SCREEN_H / 2; i++)
            p[i] += (~p[i] >> 3) & 0x18E318E3u;
}

#define PIECES 20
#define BOLT_TOP FIX(104)                        /* the clouds' */
void storm_draw(Storm *z, uint16_t *fb, const World *w, const Camera *c, int sky)
{
    const int flash = flash_now(z);
    if (!flash || !sky)
        return;
    brighten(fb, flash);
    if (flash == 1)
        return;
    const fix sy = fsin(c->yaw), cy = fcos(c->yaw), sp = fsin(c->pitch), cp = fcos(c->pitch);
    const fix f[3] = {fmul(sy, cp), sp, fmul(cy, cp)}, u[3] = {-fmul(sy, sp), cp, -fmul(cy, sp)};
    /* from the ground up, a jag to each side, all of it drawn from its number */
    fix x = z->x, y = z->y, zz = z->z;
    uint32_t h = z->shape;
    const fix up = (BOLT_TOP - z->y) / PIECES;
    int px, py, per, had = seen_at(c, f, u, sy, cy, x, y, zz, &px, &py, &per);
    for (int i = 0; i < PIECES; i++) {
        h ^= h << 13, h ^= h >> 17, h ^= h << 5;
        x += FIX_FRAC((int)(h & 63) - 32, 12), zz += FIX_FRAC((int)(h >> 6 & 63) - 32, 12), y += up;
        int qx, qy, per2;
        const int now = seen_at(c, f, u, sy, cy, x, y, zz, &qx, &qy, &per2);
        if (now && had && sight_clear(w, c, x - c->x, y - up / 2 - c->y, zz - c->z)) {
            const int dx = qx - px, dy = qy - py, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, n = (ax > ay ? ax : ay) + 1;
            const int wide = clampi(per2 / 48, 1, 5);
            const fix sx = FIX(dx) / n, st = FIX(dy) / n;
            fix ox = FIX(px), oy = FIX(py);
            for (int k = 0; k < n && k < 600; k++, ox += sx, oy += st) {
                const int yy = FLOOR(oy);
                if ((unsigned)yy >= SCREEN_H)
                    continue;
                for (int q = -wide; q <= wide; q++) {
                    const int xx = FLOOR(ox) + q;
                    if ((unsigned)xx < SCREEN_W)
                        fb[yy * SCREEN_W + xx] = q > -wide && q < wide ? 0xFFFF : RGB(188, 196, 255);
                }
            }
        }
        px = qx, py = qy, had = now;
    }
}
