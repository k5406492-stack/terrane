/* Speed benchmark, built for the calculator's CPU type (ARM926) and run under QEMU, which
 * counts the instructions. Each run does one more stage than the last, so the differences
 * give the cost of each stage:
 *
 *   bench start              nothing (program start-up)
 *   bench gen                + make the world
 *   bench init               + build the shaded texture tables
 *   bench frames <scale> N [high]   + N frames (update + draw) from 4 fixed views
 *   bench frames <scale> N at YAW PITCH [UP]   + N frames from the spawn point (UP blocks
 *                            higher) facing YAW, looking up PITCH (degrees, as logged)
 *   bench frames <scale> N place X Y Z YAW PITCH   + N frames with the eye at X Y Z
 *                            (as the game log gives it); subtract "init <scale> N place ..."
 *                            from it, which also moves the world window there
 *   bench frames <scale> N tour X Y Z YAW PITCH   the same, but frame i faces YAW + 90 i
 *                            (four frames: the calculator benchmark's biome tour views)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/draw.h"
#include "../src/game.h"
#include "../src/village.h"
#include "../src/worldgen.h"

static uint16_t fb[SCREEN_W * SCREEN_H];
static Game g;

int main(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "start"))
        return 0;
    /* BENCH_SEED: another world than the game's first one (views from a later log) */
    const char *seed_env = getenv("BENCH_SEED");
    if (game_init(&g, seed_env ? (uint32_t)strtoul(seed_env, 0, 10) : 20261218u, MODE_CREATIVE))
        return 1;
    g.clock_off = 1;                    /* full day, no sun or stars: same as before part E */
    if (!strcmp(argv[1], "gen")) {
        printf("checksum %08x\n", world_checksum(&g.world));
        return 0;
    }
    int scale = argc > 2 ? atoi(argv[2]) : 1, n = argc > 3 ? atoi(argv[3]) : 4;
    /* "place": the window is moved there first, so frames don't include making land
     * (count "init <scale> <n> place ..." as that view's start-up) */
    const int place = argc > 9 && (!strcmp(argv[4], "place") || !strcmp(argv[4], "tour"));
    const int tour = place && !strcmp(argv[4], "tour");
    if (getenv("BENCH_HOLLOW"))         /* through the rift first (part F) */
        getenv("BENCH_EMBER") ? game_portal(&g) : game_travel(&g);
    if (place)
        world_stream(&g.world, (int)atof(argv[5]), (int)atof(argv[7]), SLOTS * SLOTS);
    /* BENCH_VILLAGE: seen from the middle of the nearest village, its lamps lit (BENCH_NO_LAMPS: not) */
    if (getenv("BENCH_VILLAGE")) {
        const Village *const v = village_near(g.world.seed, 0, 0, 0);
        const int x = v->x0 + 24, z = v->z0 + 24;
        world_stream(&g.world, x, z, SLOTS * SLOTS);
        g.player.x = FIX(x), g.player.z = FIX(z), g.player.y = FIX(world_ground(&g.world, x, z) + 1);
        if (!getenv("BENCH_NO_LAMPS"))
            while (lamps_update(&g.lamps, &g.world, x, z, LAMP_BUDGET))
                ;
        else
            g.light.off = 1;
    }
    /* BENCH_TIME: seconds into the day, with the clock, sun and stars on (part E) */
    const char *time_env = getenv("BENCH_TIME");
    if (time_env) {
        g.clock_off = 0;
        g.day_ms = (uint32_t)(atof(time_env) * 1000.0) % DAY_MS;
        render_set_day(day_light(g.day_ms, RENDER_LIGHTS), day_sun(g.day_ms), 1);
    }
    render_init();
    /* the far land, all made (as after the game's first few seconds); counted in init too.
     * BENCH_NO_FAR: none drawn */
    if (getenv("BENCH_NO_SHADE"))
        g.light.off = 1;
    if (getenv("BENCH_NO_CLEAR"))
        render_clear = 0;
    if (getenv("BENCH_NO_AO"))
        render_ao = 0;
    if (getenv("BENCH_NO_SHEEN"))
        render_sheen = 0;
    if (!getenv("BENCH_NO_FAR"))
        far_update(&g.far, &g.world, place ? (int)atof(argv[5]) : FLOOR(g.player.x),
                   place ? (int)atof(argv[7]) : FLOOR(g.player.z), 1 << 30);
    if (!strcmp(argv[1], "relight")) {  /* all 12 open-air bands again, for the other light */
        render_set_day(day_light(g.day_ms, RENDER_LIGHTS) ? 0 : RENDER_LIGHTS - 1, 0, 0);
        render_day_now();
        return 0;
    }
    if (!strcmp(argv[1], "tables")) {
        printf("tables %08x\n", (unsigned)render_table_sum());
        return 0;
    }
    if (!strcmp(argv[1], "init"))       /* world + texture tables: subtract from frames */
        return 0;
    if (getenv("BENCH_RAIN"))             /* (its light all built: it comes over 12 s in the game) */
        render_set_storm(256), render_set_day(RENDER_LIGHTS - 1, 0, 0), render_day_now();
    uint32_t sum = 0;
    Player start = g.player;
    for (int i = 0; i < n; i++) {
        g.player = start;                 /* four views: each quarter turn, looking a bit down */
        g.player.yaw = (DEG(45) + (i % 4) * DEG(90)) & ANGLE_MASK;
        g.player.pitch = -DEG(12);
        if (place) {
            g.player.x = (fix)(atof(argv[5]) * FIX_ONE);
            g.player.y = (fix)(atof(argv[6]) * FIX_ONE) - P_EYE;
            g.player.z = (fix)(atof(argv[7]) * FIX_ONE);
            g.player.yaw = DEG(atoi(argv[8]) + (tour ? 90 * (i % 4) : 0)) & ANGLE_MASK;
            g.player.pitch = DEG(atoi(argv[9]));
        } else if (argc > 6 && !strcmp(argv[4], "at")) {
            g.player.yaw = DEG(atoi(argv[5])) & ANGLE_MASK;
            g.player.pitch = DEG(atoi(argv[6]));
            if (argc > 7)                 /* and this many blocks up */
                g.player.y += FIX(atoi(argv[7]));
        } else if (argc > 4) {            /* "high": from 18 blocks up, looking further down */
            g.player.y += FIX(18);
            g.player.pitch = -DEG(25);
        }
        Input in = {0};
        if (getenv("BENCH_VIEW"))
            g.view = atoi(getenv("BENCH_VIEW")), g.view_out = g.view_over = FIX_ONE, g.view_in_ms = 0;
        game_update(&g, &in, 50);
        if (getenv("BENCH_ANIMALS")) {    /* part G: 6 animals 3-10 blocks ahead, all in view */
            animals_reset(&g.animals, 1);
            const fix fx = fsin(g.player.yaw), fz = fcos(g.player.yaw);
            for (int k = 0; k < 6; k++) {
                const int across = (k % 3) - 1, ahead = 3 + k * 7 / 5;
                const fix x = g.player.x + fz * across * 2 + fx * ahead;
                const fix z = g.player.z - fx * across * 2 + fz * ahead;
                int y = FLOOR(g.player.y) + 1;
                while (y < WORLD_H - 2 && block_solid(world_get(&g.world, FLOOR(x), y, FLOOR(z))))
                    y++;
                while (y > 1 && !block_solid(world_get(&g.world, FLOOR(x), y - 1, FLOOR(z))))
                    y--;
                static const uint8_t KIND[] = {A_COW, A_PIG, A_SHEEP, A_CHICKEN, A_TUMBLER, A_SHELLBACK};
                animals_put(&g.animals, KIND[k % 6],
                            x, FIX(y), z, g.player.yaw + DEG(60 * k));
            }
        }
        if (getenv("BENCH_FOES")) {       /* four monsters 3-9 blocks ahead */
            static const uint8_t KIND[] = {F_ZOMBIE, F_SKELETON, F_SPIDER, F_WITCH};
            foes_reset(&g.foes, 1);
            for (int k = 0; k < 4; k++) {
                const fix fx = fsin(g.player.yaw), fz = fcos(g.player.yaw), across = FIX(k % 3 - 1) * 2, ahead = FIX(3 + k * 2);
                foes_put(&g.foes, KIND[k], g.player.x + fmul(fz, across) + fmul(fx, ahead), g.player.y,
                         g.player.z - fmul(fx, across) + fmul(fz, ahead), g.player.yaw + DEG(180));
            }
        }
        if (getenv("BENCH_SHAPES") && i == 0) {   /* a farm ahead: 6 x 8 of wheat, fence round it, torches, stairs, a bed, things lying about */
            const int fx = FLOOR(g.player.x + fsin(g.player.yaw) * 6), fz = FLOOR(g.player.z + fcos(g.player.yaw) * 6);
            const int y = FLOOR(g.player.y);
            for (int x = -4; x <= 4; x++)
                for (int z = -5; z <= 5; z++) {
                    world_edit(&g.world, fx + x, y - 1, fz + z, B_GRASS);
                    for (int h = 0; h < 6; h++)
                        world_edit(&g.world, fx + x, y + h, fz + z, B_AIR);
                    const int edge = x == -4 || x == 4 || z == -5 || z == 5;
                    world_edit(&g.world, fx + x, y, fz + z, edge ? S_FENCE : (uint8_t)(S_WHEAT + (x + z + 9) % 3));
                }
            for (int k = 0; k < 4; k++)
                world_edit(&g.world, fx - 4 + 8 * (k & 1), y + 1, fz - 5 + 10 * (k >> 1), S_TORCH);
            for (int k = 0; k < 3; k++)
                world_edit(&g.world, fx + k, y, fz + 4, S_STAIRS + SIDE_S);
            for (int k = 0; k < 12; k++)
                drops_item(&g.drops, B_COBBLE + k, 1, FIX(fx - 3 + k % 6), FIX(y + 1), FIX(fz - 3 + k / 3));
        }
        if (getenv("BENCH_RAIN"))         /* pouring: 1 rain, 2 snow */
            g.weather.level = 256, g.weather.kind = atoi(getenv("BENCH_RAIN")), g.weather.ms = 5000 + 66 * i;
        game_draw(&g, fb, scale);
        if ((getenv("BENCH_ANIMALS") || getenv("BENCH_FOES")) && i == 0)
            fprintf(stderr, "boxes drawn %d\n", render_boxes_drawn);
        if (getenv("BENCH_SHAPES") && i == 0)
            fprintf(stderr, "shapes drawn %d\n", render_shapes_drawn);
        for (int k = 0; k < SCREEN_W * SCREEN_H; k += 97)
            sum += fb[k];
    }
    printf("frames %d scale %d sum %08x\n", n, scale, sum);
#ifdef RENDER_STATS
    extern long stat_rays, stat_steps, stat_jumps, stat_tries;
    printf("per ray: %.1f steps, %.2f jump tries, %.2f jumps (%ld rays)\n",
           (double)stat_steps / stat_rays, (double)stat_tries / stat_rays,
           (double)stat_jumps / stat_rays, stat_rays);
#endif
    return 0;
}
