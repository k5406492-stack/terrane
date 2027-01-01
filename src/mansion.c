#include "mansion.h"
#include "game.h"
#include "worldgen.h"
#include <stdlib.h>
#include <string.h>

#define COMES 26                         /* you are so near its mark */
#define GOES 50

static int own(const Game *g, int i) { return g->foes.f[i].alive && g->foes.f[i].band == MANSION_BAND; }

void mansion_update(Game *g, int dt)
{
    MansionLife *const l = &g->manor;
    if ((l->ms -= dt) > 0)
        return;
    l->ms = 700;
    World *const w = &g->world;
    Mansion m;
    const int px = FLOOR(g->player.x), py = FLOOR(g->player.y), pz = FLOOR(g->player.z);
    int here = 0;
    for (int i = 0; i < FOES_MAX; i++) {
        if (!own(g, i))
            continue;
        if (abs(FLOOR(g->foes.f[i].x) - px) > GOES || abs(FLOOR(g->foes.f[i].z) - pz) > GOES)
            g->foes.f[i].alive = 0;                      /* (its mark stays: it will be there again) */
        else
            here++;
    }
    if (w->realm != REALM_SURFACE || w->hand_built || g->clock_off || !worldgen_mansion(w->seed, px, pz, COMES, &m))
        return;
    if (px >= m.x && px < m.x + 48 && pz >= m.z && pz < m.z + 40 && py > m.y)
        deed_do(g, DEED_MANSION);
    int x, y, z, what;
    for (int k = 0; worldgen_mansion_keeper(w->seed, &m, k, &x, &y, &z, &what); k++) {
        const int off = abs(x - px) > abs(z - pz) ? abs(x - px) : abs(z - pz);
        if (off > COMES || off < 2 || abs(y + 1 - py) > 8 || !world_loaded(w, x, z) || world_get(w, x, y, z) != B_SLATE_TILES || block_solid(world_get(w, x, y + 1, z)))
            continue;
        const fix fx = FIX(x) + FIX_ONE / 2, fy = FIX(y + 1), fz = FIX(z) + FIX_ONE / 2;
        if (what == KEEPS_GUARD) {
            const int i = animals_put(&g->animals, A_GUARD, fx, fy, fz, 0);
            if (i >= 0)
                world_edit(w, x, y, z, B_COBBLE), g->changes++;
            continue;
        }
        int there = 0;
        for (int i = 0; i < FOES_MAX; i++)
            there |= own(g, i) && l->of[i] == k + 1;
        if (there || here >= MANSION_MOST || g->mode != MODE_SURVIVAL || !g->difficulty)
            continue;
        const int i = foes_put(&g->foes, what == KEEPS_CALL ? F_CALLER : F_AXER, fx, fy, fz, (k * 1000) & ANGLE_MASK);
        if (i < 0)
            return;
        g->foes.f[i].band = MANSION_BAND, l->of[i] = (int8_t)(k + 1), here++;
    }
}

void mansion_fell(Game *g, int i)
{
    Mansion m;
    int x, y, z, what;
    const Foe *const f = &g->foes.f[i];
    if (f->band != MANSION_BAND || g->world.realm != REALM_SURFACE || !g->manor.of[i] || !worldgen_mansion(g->world.seed, FLOOR(f->x), FLOOR(f->z), 32, &m) ||
        !worldgen_mansion_keeper(g->world.seed, &m, g->manor.of[i] - 1, &x, &y, &z, &what))
        return;
    g->manor.of[i] = 0;
    if (world_get(&g->world, x, y, z) == B_SLATE_TILES)
        world_edit(&g->world, x, y, z, B_DARK_PLANKS), g->changes++;
}
