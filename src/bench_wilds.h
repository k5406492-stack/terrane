/* What 3.2 brought, as scenes for the benchmark (make ... PLAY=9), as bench_scenes.h has 3.1's: each put up, then held
 * so while it is timed. Only main_bench_nspire.c has it. */
#pragma once
#include <string.h>
#include "arrows.h"
#include "foes.h"
#include "game.h"
#include "shapes.h"
#include "worldgen.h"

enum { NEW_RED, NEW_BLUE, NEW_BROKEN, NEW_WADER, NEW_BEES, NEW_BEARS, NEW_GNARL, NEW_ROCKETS, NEW_SPY, NEW_FLIGHT, NEW_SCENES };
static const char *const NEW_NAME[NEW_SCENES] = {"the red forest (not new)", "the blue forest", "the broken rock", "riding a wader over lava", "six bees at a nest, three tumblers",
                                                 "three white bears", "a gnarl at night", "six rockets bursting at night", "through the spyglass", "on your wings with rockets"};
static int new_x, new_y, new_z;

/* A place with its land, or its region of the surface, all round it. */
static int new_find(uint32_t seed, int ember, int kind, int *x, int *z)
{
    for (int r = 0; r < 20000; r++) {
        int all = 1;
        *x = r * 7919 % 2400 - 1200, *z = r * 10469 % 2400 - 1200;
        for (int q = 0; q < 9 && all; q++) {
            const int ax = *x + (q % 3 - 1) * 20, az = *z + (q / 3 - 1) * 20;
            all = ember ? worldgen_ember_land(seed, ax, az) == kind : worldgen_region(seed, ax, az) == kind;
        }
        if (all)
            return 1;
    }
    return 0;
}

/* The first free height at (x, z) near height y: under leaves too. */
static int new_floor(const World *w, int x, int z, int y)
{
    y += 3;
    while (y > 1 && !block_solid(world_get(w, x, y - 1, z)))
        y--;
    return y;
}

/* The scene is there, its world made: 0 if there is none such. */
static int new_scene(Game *g, int k, uint32_t seed)
{
    World *const w = &g->world;
    int x = -64, z = 384, y = -1, turn = 45;                 /* (a meadow of that world) */
    g->day_ms = k == NEW_GNARL || k == NEW_ROCKETS ? DAY_MS * 3 / 4 : 300000u;
    if (k <= NEW_WADER) {
        int up;
        if (k == NEW_WADER) {
            int ok = 0;
            for (int r = 0; r < 20000 && !ok; r++) {
                x = r * 7919 % 2400 - 1200, z = r * 10469 % 2400 - 1200, ok = 1;
                for (int q = 0; q < 12 && ok; q++)
                    ok = worldgen_ember_floor(seed, x, z + 4 * q, &up) < 10;
            }
            if (!ok)
                return 0;
            turn = 0;
        } else if (!new_find(seed, 1, k == NEW_RED ? EK_FOREST : k == NEW_BLUE ? EK_BLUE : EK_BROKEN, &x, &z))
            return 0;
        world_to_realm(w, REALM_EMBER), render_set_realm(REALM_EMBER);
        y = worldgen_ember_floor(seed, x, z, &up), y = y < 11 ? 11 : y;
    } else if ((k == NEW_BEARS || k == NEW_GNARL) && !new_find(seed, 0, k == NEW_BEARS ? REGION_COLD : REGION_PALE_WOODS, &x, &z))
        return 0;
    worldgen_at(w, seed, x, z);
    world_stream(w, x, z, SLOTS * SLOTS);
    while (w->realm == REALM_SURFACE && far_update(&g->far, w, x, z, 500))
        ;
    y = y < 0 ? world_ground(w, x, z) + 1 : y;
    while (y < WORLD_H - 3 && (block_solid(world_get(w, x, y, z)) || block_solid(world_get(w, x, y + 1, z))))
        y++;
    player_place(&g->player, w, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
    g->player.yaw = DEG(turn), g->player.pitch = k == NEW_ROCKETS ? DEG(25) : -DEG(8);
    if (k == NEW_GNARL)                                  /* (the way that is open for eight blocks) */
        for (int q = 0, best = 99; q < 16; q++) {
            int off = 0;
            for (int d = 1; d < 9; d++) {
                const int ax = FLOOR(g->player.x + d * fsin(DEG(22 * q))), az = FLOOR(g->player.z + d * fcos(DEG(22 * q)));
                for (int h = 0; h < 3; h++)
                    off += block_solid(world_get(w, ax, y + h, az)) != 0;
                off += !block_solid(world_get(w, ax, y - 1, az));
            }
            if (off < best)
                best = off, g->player.yaw = DEG(22 * q);
        }
    if (k == NEW_BROKEN || k == NEW_SPY)
        y += k == NEW_SPY ? 14 : 5;
    new_x = x, new_y = y, new_z = z;
    animals_reset(&g->animals, 7), foes_reset(&g->foes, 7);
    const fix s = fsin(g->player.yaw), c = fcos(g->player.yaw);
    memset(g->inv, 0, sizeof g->inv), g->slot = 0;
    for (int i = 0; i < (k == NEW_BEES ? 9 : k == NEW_BEARS ? 3 : 0); i++) {
        const int out = 4 + i % 3 * 2, side = i / 3 * 2 - 2 + (k == NEW_BEARS ? i * 3 - 1 : 0);
        const fix ax = g->player.x + out * s + side * c, az = g->player.z + out * c - side * s;
        animals_put(&g->animals, k == NEW_BEARS ? A_BEAR : i < 6 ? A_BEE : A_TUMBLER, ax, FIX(world_ground(w, FLOOR(ax), FLOOR(az)) + 1) + (i < 6 && k == NEW_BEES ? FIX_ONE : 0), az, DEG(70 * i));
    }
    if (k == NEW_BEES) {
        const int bx = x + 5, bz = z + 6, by = world_ground(w, bx, bz) + 1;
        world_edit(w, bx, by, bz, B_LOG), world_edit(w, bx, by + 1, bz, B_LOG), world_edit(w, bx, by + 1, bz - 1, S_HIVE + HIVES + SIDE_N);
    }
    if (k == NEW_GNARL) {
        const int hx = FLOOR(g->player.x - 5 * s), hz = FLOOR(g->player.z - 5 * c), hy = new_floor(w, hx, hz, y);      /* (its heart, behind you) */
        for (int q = 0; q < 3; q++)
            world_edit(w, hx, hy + q, hz, q == 1 ? S_GNARL + 1 : B_PALE_LOG);
        const int at = foes_put(&g->foes, F_GNARL, g->player.x + 5 * s, FIX(new_floor(w, FLOOR(g->player.x + 5 * s), FLOOR(g->player.z + 5 * c), y)), g->player.z + 5 * c, (g->player.yaw + DEG(180)) & ANGLE_MASK);
        g->wilds.tie[0].x = hx, g->wilds.tie[0].y = hy + 1, g->wilds.tie[0].z = hz, g->wilds.tie[0].foe = (int8_t)at, g->wilds.tie[0].on = 1;
        g->animals.night = 1;
    }
    if (k == NEW_WADER) {
        const int at = animals_put(&g->animals, A_WADER, g->player.x, FIX(11), g->player.z, 0);
        const char *say;
        Animal *const a = &g->animals.a[at];
        a->realm = REALM_EMBER, a->saddle = a->tame = a->kept = 1;
        g->inv[0] = (Slot){.item = I_FUNGUS_ROD, .count = 1};
        horse_use(g, at, I_FUNGUS_ROD, &say);
    }
    if (k == NEW_SPY)
        g->inv[0] = (Slot){.item = I_SPYGLASS, .count = 1};
    if (k == NEW_FLIGHT)
        g->inv[0] = (Slot){.item = I_ROCKET, .count = 64}, g->worn[1] = (Slot){.item = I_WINGS, .count = 1}, g->player.y = FIX(WORLD_H - 8);
    return 1;
}

/* Before frame f of it (40 ms each). */
static void new_hold(Game *g, int k, int f, Input *in)
{
    Player *const p = &g->player;
    g->health = HEALTH_MAX, g->food = FOOD_MAX, g->knocked_out = 0, g->animals.spawn_ms = g->foes.spawn_ms = -100000;
    in->look_dx = k == NEW_GNARL ? 0 : f & 32 ? 6 : -6;
    if (k == NEW_WADER) {
        in->move_z = 1, in->look_dx = 0;
        return;
    }
    if (k == NEW_FLIGHT) {                               /* (off, wings out, a rocket every second) */
        in->jump = f == -8, in->move_z = 1, in->look_dx = 2;
        in->ok = in->place_held = f > -4 && (f & 31) < 2;
        p->pitch = p->y < FIX(WORLD_H - 14) ? DEG(12) : 0;
        return;
    }
    p->x = FIX(new_x) + FIX_ONE / 2, p->z = FIX(new_z) + FIX_ONE / 2;
    if (k == NEW_BROKEN || k == NEW_SPY)
        p->y = FIX(new_y), p->vy = 0;
    if (k <= NEW_BROKEN)
        in->look_dx = 34;
    if (k == NEW_SPY)
        in->place_held = 1, in->ok = f == -12;
    if (k == NEW_ROCKETS && (f + 20) % 20 == 10)
        for (int i = 0; i < 6; i++) {
            const fix s = fsin(p->yaw + DEG(14 * i - 35)), c = fcos(p->yaw + DEG(14 * i - 35));
            arrows_rocket(&g->arrows, p->x + 14 * s, p->y + FIX(2), p->z + 14 * c, 0, FIX(8), 0, 1, 500 + 60 * i);
        }
}
