#include "city.h"
#include "game.h"
#include "worldgen.h"
#include <stdlib.h>

#define RIM_X 0                   /* the gateway on the great island */
#define RIM_Z (-37)
#define NEAR_YOU 26

static int sits(const Foes *z, int x, int y, int zz)
{
    for (int i = 0; i < FOES_MAX; i++)
        if (z->f[i].alive && z->f[i].kind == F_LURKER && FLOOR(z->f[i].x) == x && FLOOR(z->f[i].y) == y && FLOOR(z->f[i].z) == zz)
            return 1;
    return 0;
}

void city_update(Game *g, int dt)
{
    CityLife *const l = &g->city;
    if ((l->ms += dt) < 1000)
        return;
    l->ms = 0;
    City c;
    const int px = FLOOR(g->player.x), py = FLOOR(g->player.y), pz = FLOOR(g->player.z);
    if (g->mode != MODE_SURVIVAL || !g->difficulty || g->clock_off || g->world.realm != REALM_END || g->world.hand_built ||
        !worldgen_city(g->world.seed, px, pz, CITY_NEAR + NEAR_YOU, &c))
        return;
    int here = 0;
    for (int i = 0; i < FOES_MAX; i++)
        here += g->foes.f[i].alive && g->foes.f[i].kind == F_LURKER;
    while (here < CITY_LURKERS) {                       /* the nearest that has none, of those near you */
        int best = NEAR_YOU, bx = 0, by = 0, bz = 0, x, y, z;
        for (int i = 0, is; (is = worldgen_city_lurker(&c, i, &x, &y, &z)) >= 0; i++) {
            const int dx = abs(x - px), dy = abs(y - py), dz = abs(z - pz), d = (dx > dz ? dx : dz) + dy / 2;
            if (is && d < best && d > 1 && world_loaded(&g->world, x, z) && world_get(&g->world, x, y - 1, z) == B_OBSIDIAN &&
                world_get(&g->world, x, y, z) == B_AIR && !sits(&g->foes, x, y, z))
                best = d, bx = x, by = y, bz = z;
        }
        if (best == NEAR_YOU || foes_put(&g->foes, F_LURKER, FIX(bx) + FIX_ONE / 2, FIX(by), FIX(bz) + FIX_ONE / 2, 0) < 0)
            return;
        here++;
    }
}

void city_fell(Game *g, int x, int y, int z)
{
    if (g->world.realm == REALM_END && world_get(&g->world, x, y - 1, z) == B_OBSIDIAN)
        world_edit(&g->world, x, y - 1, z, B_VIOLET), g->changes++;
}

int city_opens(Game *g)
{
    World *const w = &g->world;
    if (worldgen_land_kind() < LAND_HOMES)
        return 0;
    const int y0 = worldgen_end_floor(w->seed, RIM_X, RIM_Z);
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++) {
            const int far = abs(dx) + abs(dz);
            world_edit(w, RIM_X + dx, y0 - 1, RIM_Z + dz, B_BEDROCK);
            for (int y = 0; y < 3; y++)
                world_edit(w, RIM_X + dx, y0 + y, RIM_Z + dz, far == 2 ? B_BEDROCK : B_AIR);
            world_edit(w, RIM_X + dx, y0 + 3, RIM_Z + dz, far < 2 ? B_BEDROCK : B_AIR);
        }
    world_edit(w, RIM_X, y0, RIM_Z, S_GATE);
    return 1;
}

int city_way(const Game *g, fix *x, fix *y, fix *z, int *yaw)
{
    const int px = FLOOR(g->player.x), pz = FLOOR(g->player.z);
    City c;
    int cx, cz;
    if (abs(px - RIM_X) < 3 && abs(pz - RIM_Z) < 3 && worldgen_city_nearest(g->world.seed, &c)) {
        city_spot(&c, 0, -15, &cx, &cz);
        *x = FIX(cx) + FIX_ONE / 2, *y = FIX(c.y), *z = FIX(cz) + FIX_ONE / 2, *yaw = (-c.turn * DEG(90)) & ANGLE_MASK;      /* (looking at its door) */
        return 1;
    }
    if (!worldgen_city(g->world.seed, px, pz, CITY_NEAR, &c))
        return 0;
    *x = FIX(RIM_X) + FIX_ONE / 2, *z = FIX(RIM_Z + 4) + FIX_ONE / 2, *yaw = 0;
    *y = FIX(worldgen_end_floor(g->world.seed, RIM_X, RIM_Z + 4));
    return 2;
}

void city_fruit(Game *g)
{
    World *const w = &g->world;
    Player *const p = &g->player;
    const int px = FLOOR(p->x), py = FLOOR(p->y), pz = FLOOR(p->z);
    for (int k = 0; k < 24; k++) {
        const uint32_t r = game_rnd(g);
        const int x = px + (int)(r >> 3) % 17 - 8, z = pz + (int)(r >> 9) % 17 - 8;
        int y = py + (int)(r >> 15) % 9 - 4;
        if (!world_loaded(w, x, z) || (x == px && z == pz))
            continue;
        for (int down = 0; down < 6 && y > 1 && !block_solid(world_get(w, x, y - 1, z)); down++)
            y--;
        if (y < 2 || y + 2 >= WORLD_H || !block_solid(world_get(w, x, y - 1, z)) || world_get(w, x, y, z) != B_AIR || world_get(w, x, y + 1, z) != B_AIR)
            continue;
        const fix tx = FIX(x) + FIX_ONE / 2, tz = FIX(z) + FIX_ONE / 2;
        if (body_touches(w, tx, FIX(y), tz, P_HALF, P_HEIGHT, 0))
            continue;
        const int yaw = p->yaw, pitch = p->pitch;
        motes_add(&g->motes, M_CLOUD, p->x, p->y + FIX_ONE, p->z, FIX_ONE / 2, 60, 0, 8);
        player_place(p, w, tx, FIX(y), tz);
        p->yaw = yaw, p->pitch = pitch;
        motes_add(&g->motes, M_CLOUD, tx, FIX(y + 1), tz, FIX_ONE / 2, 60, 0, 8);
        g->changes++;
        return;
    }
}
