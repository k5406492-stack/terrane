/* What 3.1 brought, as scenes for the benchmark (make ... PLAY=8) and for its twin on the PC: each put up, then
 * held so while it is timed. Only main_bench_nspire.c has it. */
#pragma once
#include <string.h>
#include "beacons.h"
#include "blight.h"
#include "deeds.h"
#include "foes.h"
#include "game.h"
#include "gait.h"
#include "mansion.h"
#include "shapes.h"
#include "trials.h"
#include "village.h"
#include "worldgen.h"

enum { NEW_PLAIN, NEW_BOSS, NEW_BREAKS, NEW_BEAMS, NEW_MANSION, NEW_RAIDERS, NEW_TRIAL, NEW_DIG, NEW_SCENES };
static const char *const NEW_NAME[NEW_SCENES] = {"a meadow, looking about", "the Blight, 12 blocks off", "the Blight breaking a hill", "four beacons' beams",
                                                 "the mansion's hall", "the same, six raiders before you", "a trial, its cage at work", "a buried village"};
static int new_x, new_y, new_z;

/* The scene is there, its world made: 0 if there is none such. */
static int new_scene(Game *g, int k, uint32_t seed)
{
    World *const w = &g->world;
    int x = -64, z = 384, y = -1, turn = 45;                 /* (a meadow of that world) */
    g->day_ms = 300000u;
    if (k == NEW_MANSION || k == NEW_RAIDERS) {
        Mansion m;
        int tx, tz;
        if (!worldgen_mansion_near(seed, 0, 0, &tx, &tz) || !worldgen_mansion(seed, tx, tz, 0, &m))
            return 0;
        mansion_spot(&m, 24, 8, &x, &z), y = m.y + 1;
        int ax, az;
        mansion_spot(&m, 24, 20, &ax, &az);
        turn = heading(FIX(ax - x), FIX(az - z)) / DEG(1);
    } else if (k == NEW_TRIAL) {
        Chambers t;
        int found = 0, cx = 0, cy = 0, cz = 0;
        for (int i = 0; i < 4096 && !found; i++)
            found = worldgen_trials(seed, (i % 64 - 32) * 32, (i / 64 - 32) * 32, 16, &t);
        if (!found)
            return 0;
        for (int i = 0, is; (is = worldgen_trial_cage(seed, &t, i, &cx, &cy, &cz)) >= 0 && !is; i++)
            ;
        world_to_realm(w, REALM_DEEPS), render_set_realm(REALM_DEEPS);
        x = cx, y = cy, z = cz - 4, turn = 0;
    } else if (k == NEW_DIG) {
        int found = 0, kind, sy;
        for (int i = 0; i < 6400 && !found; i++)
            found = worldgen_site(seed, i % 80 - 40, i / 80 - 40, &kind, &x, &sy, &z) && kind == SITE_BURIED;
        if (!found)
            return 0;
        x += 7, z -= 3, turn = 0;
    }
    worldgen_at(w, seed, x, z);
    world_stream(w, x, z, SLOTS * SLOTS);
    while (w->realm == REALM_SURFACE && far_update(&g->far, w, x, z, 500))
        ;
    y = y < 0 ? world_ground(w, x, z) + 1 : y;
    if (k == NEW_TRIAL)                                  /* (a free place to stand, seen from the cage) */
        while (y < WORLD_H - 3 && (block_solid(world_get(w, x, y, z)) || block_solid(world_get(w, x, y + 1, z))))
            y++;
    player_place(&g->player, w, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
    g->player.yaw = DEG(turn), g->player.pitch = -DEG(k == NEW_DIG ? 32 : 8);
    new_x = x, new_y = y, new_z = z;
    if (k == NEW_BEAMS)
        for (int i = 0; i < 4; i++) {
            static const int8_t AT[4][2] = {{6, 14}, {14, 7}, {14, 22}, {24, 16}};
            const int bx = x + AT[i][0], bz = z + AT[i][1], by = world_ground(w, bx, bz) + 2;
            for (int a = 0; a < 9; a++)
                world_edit(w, bx + a % 3 - 1, by - 1, bz + a / 3 - 1, B_IRON_BLOCK);
            for (int q = by; q < WORLD_H; q++)
                world_edit(w, bx, q, bz, B_AIR);
            world_edit(w, bx, by, bz, S_BEACON), beacon_laid(g, bx, by, bz), g->beacons.b[g->beacons.n - 1].colour = (uint8_t)i;
        }
    if (k == NEW_BOSS || k == NEW_BREAKS) {
        Blight *const b = &g->blight;
        memset(b, 0, sizeof *b);
        b->hp = BLIGHT_HP, b->realm = (uint8_t)w->realm;
        b->x = g->player.x + FIX(8), b->z = g->player.z + FIX(8), b->y = g->player.y + FIX(4);
    }
    return 1;
}

/* Before frame f of it (40 ms each). */
static void new_hold(Game *g, int k, int f, Input *in)
{
    Blight *const b = &g->blight;
    g->health = HEALTH_MAX, g->food = FOOD_MAX, g->knocked_out = 0, g->animals.spawn_ms = g->foes.spawn_ms = -100000;
    in->look_dx = f & 32 ? 6 : -6;
    g->player.x = FIX(new_x) + FIX_ONE / 2, g->player.z = FIX(new_z) + FIX_ONE / 2;
    if (k == NEW_BOSS)
        b->hp = BLIGHT_HP, b->helped = 1, b->x = g->player.x + FIX(8), b->z = g->player.z + FIX(8), b->y = FIX(new_y + 1);
    if (k == NEW_MANSION)
        g->manor.ms = 1000000, foes_reset(&g->foes, 1);
    if (k == NEW_DIG)
        g->player.y = FIX(new_y + 5), g->player.vy = 0;
    for (int i = 0; i < FOES_MAX && k == NEW_RAIDERS; i++)                       /* (at arm's length, all in the picture) */
        g->foes.f[i].z = FIX(new_z) + 4 * fcos(g->player.yaw) + (i % 3 - 1) * 2 * fsin(g->player.yaw), g->foes.f[i].x = FIX(new_x) + 4 * fsin(g->player.yaw) - (i % 3 - 1) * 2 * fcos(g->player.yaw);
    if (k == NEW_BREAKS) {                               /* (along the ground, two deep, and through it every eighth frame) */
        const int n = (f + 16) / 8, bx = new_x + 4 + n % 5 * 3, bz = new_z + 4 + n / 5 * 3;
        b->hp = BLIGHT_HP / 3, b->helped = 1, b->x = FIX(bx), b->z = FIX(bz), b->y = FIX(world_ground(&g->world, bx, bz) - ((f & 7) == 7 ? 2 : 0));
        b->broke = 0, b->tear_ms = (f & 7) == 7 ? 1 : 0;
    }
}
