/* Pictures without a window, written as PPM files (tools/preview.py turns them into PNG).
 *
 *   shot hello <frame> <out.ppm>
 *   shot map <seed> <out.ppm> [x z size]      the land from above, size x size blocks
 *                                             (default 768) round x, z (default spawn)
 *   shot sites <seed> <x> <z> <r>             the buildings within r blocks
 *   shot view <seed> <out.ppm> [x y z yaw pitch scale]   eye position in blocks, degrees;
 *                                             with no position: from the spawn point;
 *                                             "cave [yaw]": in the nearest big cave
 *                                             "hollow [yaw pitch [dx dz]]": through the
 *                                             rift from the spawn (dx, dz: moved on)
 *                                             "blocks [first]": a wall of every block from
 *                                             first on (default: the part A blocks), seen
 *                                             from in front
 *   shot title <out.ppm> [save|damaged|mode|confirm|saving]
 *   shot motion <out prefix> walk|run|break|place|switch|jump|turn|tumbler|shellback|scare|feed|splash
 *                                             24 frames of 40 ms, out prefix_00.ppm on (SHOT_ITEM:
 *                                             what is held)
 *   shot play <seed> <out.ppm> hud|bag|creative|chest|chestat|out   survival's screens, with a made-up bag
 * view and play are drawn at the time of day SHOT_TIME (seconds into the day, daytime.h;
 * default 0, the morning).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/village.h"
#include "../src/draw.h"
#include "../src/game.h"

static void shot_time(Game *g)
{
    const char *t = getenv("SHOT_TIME");
    if (t)
        g->day_ms = (uint32_t)(atof(t) * 1000.0) % DAY_MS;
}
#include "../src/hello_draw.h"
#include "../src/worldgen.h"
#include "../src/title.h"
#include "../src/items.h"
#include "../src/assets.h"
#include "../src/pause.h"

static uint16_t fb[SCREEN_W * SCREEN_H];

static int write_ppm(const char *path, const uint16_t *px, int w, int h)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        return 1;
    }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        uint16_t c = px[i];
        unsigned char rgb[3] = {(unsigned char)((c >> 11) << 3 | (c >> 13)),
                                (unsigned char)(((c >> 5) & 63) << 2 | ((c >> 9) & 3)),
                                (unsigned char)((c & 31) << 3 | ((c >> 2) & 7))};
        fwrite(rgb, 3, 1, f);
    }
    fclose(f);
    return 0;
}

/* A stone-edged lawn with something going on in it, a picture every 40 ms. */
static int motion(const char *prefix, const char *what)
{
    static Game g;
    if (game_init(&g, 4242, getenv("SHOT_SURVIVAL") ? MODE_SURVIVAL : MODE_CREATIVE))
        return 1;
    shot_time(&g);
    World *w = &g.world;
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z), y0 = 40;
    const int wet = !strcmp(what, "splash");
    for (int dx = -14; dx <= 14; dx++)
        for (int dz = -14; dz <= 14; dz++) {
            world_edit(w, px + dx, y0 - 1, pz + dz, wet && dz > 1 ? B_WATER : B_GRASS);
            for (int y = y0; y < y0 + 8; y++)
                world_edit(w, px + dx, y, pz + dz, B_AIR);
        }
    for (int k = 0; k < 3 && wet; k++)
        for (int dx = -14; dx <= 14; dx++)
            for (int dz = 2; dz <= 14; dz++)
                world_edit(w, px + dx, y0 - 2 - k, pz + dz, B_WATER);
    for (int y = y0; y < y0 + 3 && !wet; y++)
        for (int dx = -1; dx <= 1; dx++)
            world_edit(w, px + dx + 2, y, pz + 5, B_STONE);
    player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2);
    g.player.yaw = 0, g.player.pitch = -DEG(wet ? 40 : 14);
    animals_reset(&g.animals, 5);
    if (getenv("SHOT_ITEM"))
        g.inv[g.slot].item = (uint8_t)atoi(getenv("SHOT_ITEM")), g.inv[g.slot].count = 9;
    static const char *const kinds[A_KINDS] = {"tumbler", "shellback", "folk",
                                               "cow", "pig", "sheep", "chicken"};
    int beast = -1;
    for (int k = 0; k < A_KINDS; k++)
        if (kinds[k] && !strcmp(what, kinds[k]))
            beast = animals_put(&g.animals, k, FIX(px) - FIX(1), FIX(y0), FIX(pz + 3), DEG(100));
    if (!strcmp(what, "scare") || !strcmp(what, "feed"))
        beast = animals_put(&g.animals, A_TUMBLER, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz + 3), DEG(180));
    g.view = getenv("SHOT_VIEW") ? atoi(getenv("SHOT_VIEW")) : CAM_EYES;
    Input in = {0};
    for (int k = 0; k < 30; k++)
        g.animals.spawn_ms = 0, game_update(&g, &in, 40);
    if (beast >= 0 && strcmp(what, "feed") && strcmp(what, "scare"))
        g.animals.a[beast].walk_ms = 5000, g.animals.a[beast].want = DEG(80);
    if (!strcmp(what, "feed"))
        g.inv[g.slot].item = B_BERRY_BUSH, g.inv[g.slot].count = 3;
    for (int f = 0; f < 24; f++) {
        memset(&in, 0, sizeof in);
        in.move_z = !strcmp(what, "walk") || !strcmp(what, "run") || wet;
        g.player.running = !strcmp(what, "run");
        in.jump = !strcmp(what, "jump") && f < 3;
        in.turn_x = !strcmp(what, "turn") && f < 12;
        in.move_x = !strcmp(what, "side");
        in.break_held = !strcmp(what, "break") || (!strcmp(what, "scare") && f == 1);
        in.place_held = (!strcmp(what, "place") || !strcmp(what, "feed")) && f == 1;
        in.hotbar_delta = !strcmp(what, "switch") && f == 1;
        if (!strcmp(what, "break") || !strcmp(what, "place"))
            g.player.pitch = -DEG(32);
        if (getenv("SHOT_LOOK")) {              /* "yaw pitch", in degrees */
            int yaw = 0, pitch = 0;
            sscanf(getenv("SHOT_LOOK"), "%d %d", &yaw, &pitch);
            g.player.yaw = DEG(yaw) & ANGLE_MASK, g.player.pitch = DEG(pitch);
        }
        g.animals.spawn_ms = 0;
        game_update(&g, &in, 40);
        game_draw(&g, fb, getenv("SHOT_SCALE") ? atoi(getenv("SHOT_SCALE")) : 1);
        char path[300];
        snprintf(path, sizeof path, "%s_%02d.ppm", prefix, f);
        if (write_ppm(path, fb, SCREEN_W, SCREEN_H))
            return 1;
    }
    game_free(&g);
    return 0;
}

static uint16_t shade(uint16_t c, int pct)
{
    int r = (c >> 11) * pct / 100, g = ((c >> 5) & 63) * pct / 100, b = (c & 31) * pct / 100;
    return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
}

/* Top-down map: each column's top block, its texture's average colour, lit by height
 * and by the slope toward the north-west. size x size blocks centred on cx, cz, made a
 * window (256 x 256) at a time. */
static int map(uint32_t seed, const char *out, int argc, char **argv)
{
    static Game g;
    if (game_init(&g, seed, MODE_CREATIVE))
        return 1;
    World *w = &g.world;
    int sx = FLOOR(g.player.x), sz = FLOOR(g.player.z);
    int cx = argc >= 2 ? atoi(argv[0]) : sx, cz = argc >= 2 ? atoi(argv[1]) : sz;
    int size = argc >= 3 ? atoi(argv[2]) : 768;
    size = (size + WORLD_XZ - 1) / WORLD_XZ * WORLD_XZ;
    const int x0 = (cx - size / 2) & ~(CHUNK - 1), z0 = (cz - size / 2) & ~(CHUNK - 1);
    uint16_t *px = malloc((size_t)size * size * sizeof *px);
    for (int tz = 0; tz < size; tz += WORLD_XZ)
        for (int tx = 0; tx < size; tx += WORLD_XZ) {
            world_stream(w, x0 + tx + WORLD_XZ / 2, z0 + tz + WORLD_XZ / 2, SLOTS * SLOTS);
            for (int z = z0 + tz; z < z0 + tz + WORLD_XZ; z++)
                for (int x = x0 + tx; x < x0 + tx + WORLD_XZ; x++) {
                    int y = WORLD_H - 1;
                    while (y > 0 && world_get(w, x, y, z) == B_AIR)
                        y--;
                    Block b = world_get(w, x, y, z);
                    const uint16_t *t = TEX_PIXELS[BLOCK_TEX[b][0]];
                    int r = 0, gg = 0, bb = 0;
                    for (int i = 0; i < 256; i++)
                        r += t[i] >> 11, gg += (t[i] >> 5) & 63, bb += t[i] & 31;
                    uint16_t c = (uint16_t)((r / 256) << 11 | (gg / 256) << 5 | (bb / 256));
                    int ny = WORLD_H - 1;
                    if (world_loaded(w, x - 1, z - 1))
                        while (ny > 0 && world_get(w, x - 1, ny, z - 1) == B_AIR)
                            ny--;
                    else
                        ny = y;
                    int pct = 70 + y * 50 / WORLD_H + (b == B_WATER ? 0 : (y - ny) * 12);
                    px[(z - z0) * size + x - x0] = shade(c, pct < 30 ? 30 : pct > 140 ? 140 : pct);
                }
        }
    /* the spawn point as a small red cross */
    for (int d = -3; d <= 3; d++) {
        if ((unsigned)(sx + d - x0) < (unsigned)size && (unsigned)(sz - z0) < (unsigned)size)
            px[(sz - z0) * size + sx + d - x0] = RGB(230, 30, 30);
        if ((unsigned)(sx - x0) < (unsigned)size && (unsigned)(sz + d - z0) < (unsigned)size)
            px[(sz + d - z0) * size + sx - x0] = RGB(230, 30, 30);
    }
    printf("%s: %d x %d blocks from %d,%d (spawn %d,%d)\n", out, size, size, x0, z0, sx, sz);
    game_free(&g);
    int rc = write_ppm(out, px, size, size);
    free(px);
    return rc;
}

/* The far land's map of a large area: 4 x 4 blocks a pixel, size x size pixels round (cx, cz),
 * each its top block's colour, lit by height and slope. shot land <seed> out cx cz size kind */
static int land_map(uint32_t seed, const char *out, int argc, char **argv)
{
    const int cx = argc > 0 ? atoi(argv[0]) : 0, cz = argc > 1 ? atoi(argv[1]) : 0;
    const int n = (argc > 2 ? atoi(argv[2]) : 1024) & ~7;
    worldgen_set_land(argc > 3 ? atoi(argv[3]) : LAND_NEW);
    uint32_t *cell = malloc((size_t)n * n * sizeof *cell);
    uint16_t *px = malloc((size_t)n * n * sizeof *px), avg[B_COUNT];
    for (int b = 1; b < B_COUNT; b++) {
        const uint16_t *t = TEX_PIXELS[BLOCK_TEX[b][0]];
        int r = 0, g = 0, l = 0;
        for (int i = 0; i < 256; i++)
            r += t[i] >> 11, g += (t[i] >> 5) & 63, l += t[i] & 31;
        avg[b] = (uint16_t)((r / 256) << 11 | (g / 256) << 5 | (l / 256));
    }
    for (int j = 0; j < n; j += 8)
        for (int i = 0; i < n; i += 8)
            worldgen_far_tile(seed, (cx >> 5) + (i - n / 2) / 8, (cz >> 5) + (j - n / 2) / 8, 2,
                              cell + j * n + i, n);
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            const uint32_t c = cell[j * n + i], o = i && j ? cell[(j - 1) * n + i - 1] : c;
            const int b = FAR_HI(c) ? (int)FAR_LEAF(c) : (int)FAR_BLOCK(c);
            const int pct = 60 + FAR_Y(c) + (b == B_WATER ? 0 : (FAR_Y(c) - FAR_Y(o)) * 7);
            px[j * n + i] = shade(avg[b], pct < 25 ? 25 : pct > 140 ? 140 : pct);
        }
    free(cell);
    const int rc = write_ppm(out, px, n, n);
    free(px);
    return rc;
}

static int view(uint32_t seed, const char *out, int argc, char **argv)
{
    static Game g;
    if (game_init(&g, seed, MODE_CREATIVE))
        return 1;
    shot_time(&g);
    int scale = 1;
    if (getenv("SHOT_HOLLOW"))          /* through the rift first: x y z are the Netherglow's */
        game_travel(&g);
    if (argc >= 6) {
        g.player.x = (fix)(atof(argv[0]) * FIX_ONE);
        g.player.y = (fix)(atof(argv[1]) * FIX_ONE) - P_EYE;
        g.player.z = (fix)(atof(argv[2]) * FIX_ONE);
        g.player.yaw = DEG(atoi(argv[3])) & ANGLE_MASK;
        g.player.pitch = DEG(atoi(argv[4]));
        scale = atoi(argv[5]);
        world_stream(&g.world, FLOOR(g.player.x), FLOOR(g.player.z), SLOTS * SLOTS);
    }
    if (argc >= 1 && !strcmp(argv[0], "hollow")) {
        /* through the rift from the spawn, then looking yaw, pitch (and moved x, z on) */
        game_travel(&g);
        g.player.yaw = DEG(argc >= 2 ? atoi(argv[1]) : 30) & ANGLE_MASK;
        g.player.pitch = DEG(argc >= 3 ? atoi(argv[2]) : -5);
        if (argc >= 5) {
            const int x = FLOOR(g.player.x) + atoi(argv[3]), z = FLOOR(g.player.z) + atoi(argv[4]);
            player_place(&g.player, &g.world, FIX(x) + FIX_ONE / 2,
                         FIX(worldgen_hollow_floor(g.world.seed, x, z) + 1), FIX(z) + FIX_ONE / 2);
        }
        argc = 0;
    }
    if (argc >= 1 && !strcmp(argv[0], "cave")) {
        /* the nearest roomy cave to the spawn: 4 blocks of air with rock well above */
        const World *w = &g.world;
        const int x0 = FLOOR(g.player.x), z0 = FLOOR(g.player.z);
        for (int r = 0; r < 120; r++)
            for (int x = x0 - r; x <= x0 + r; x++)
                for (int z = z0 - r; z <= z0 + r; z++) {
                    if (x != x0 - r && x != x0 + r && z != z0 - r && z != z0 + r)
                        continue;
                    const int gr = world_ground(w, x, z);
                    for (int y = 3; y < gr - 8; y++)
                        if (block_solid(world_get(w, x, y - 1, z)) &&
                            world_get(w, x, y, z) == B_AIR && world_get(w, x, y + 3, z) == B_AIR &&
                            world_get(w, x + 3, y + 1, z) == B_AIR &&
                            world_get(w, x, y + 1, z + 3) == B_AIR) {
                            g.player.x = FIX(x) + FIX_ONE / 2, g.player.y = FIX(y);
                            g.player.z = FIX(z) + FIX_ONE / 2;
                            g.player.yaw = DEG(argc >= 2 ? atoi(argv[1]) : 30);
                            g.player.pitch = -DEG(5);
                            goto found;
                        }
                }
    found:;
    }
    if (argc >= 1 && !strcmp(argv[0], "blocks")) {
        /* a wall of blocks, two high (so tops and sides both show), on a floor of stone,
         * in clear air above the spawn */
        World *w = &g.world;
        const int first = argc >= 2 ? atoi(argv[1]) : B_MUD, n = B_COUNT - first, rows = 4;
        const int per_row = (n + rows - 1) / rows, x0 = FLOOR(g.player.x) - per_row, z0 = FLOOR(g.player.z);
        const int y0 = WORLD_H - 14;
        for (int x = x0 - 3; x < x0 + 2 * per_row + 3; x++)
            for (int z = z0 - 14; z < z0 + 14; z++) {
                world_set(w, x, y0 - 1, z, B_STONE);
                for (int y = y0; y < WORLD_H; y++)
                    world_set(w, x, y, z, B_AIR);
            }
        for (int i = 0; i < n; i++) {
            const int row = i / per_row, x = x0 + (i % per_row) * 2, z = z0 + row * 3;
            world_set(w, x, y0, z, (uint8_t)(first + i));
            world_set(w, x, y0 + 1, z, (uint8_t)(first + i));
        }
        world_stream(w, x0, z0, 0);
        g.player.x = FIX(x0 + per_row) - FIX_ONE / 2;
        g.player.z = FIX(z0 - 9);
        g.player.y = FIX(y0 + 7) - P_EYE;
        g.player.yaw = 0;
        g.player.pitch = -DEG(30);
    }
    Input none = {0};
    game_update(&g, &none, 0);         /* finds the block under the crosshair */
    if (getenv("SHOT_FOLK")) {         /* a village after so many seconds: its folk about */
        animals_reset(&g.animals, 7);
        for (int f = 0; f < 25 * atoi(getenv("SHOT_FOLK")); f++)
            animals_update(&g.animals, &g.world, g.player.x, g.player.y, g.player.z, g.player.yaw, 40);
        for (int i = 0; i < ANIMALS_MAX; i++)
            if (g.animals.a[i].alive)
                printf("  %s at %.1f %.1f %.1f walk %d\n", animal_name(g.animals.a[i].kind), g.animals.a[i].x / 65536.0,
                       g.animals.a[i].y / 65536.0, g.animals.a[i].z / 65536.0, g.animals.a[i].walk_ms);
        if (getenv("SHOT_FED"))        /* and one right in front, given something */
            for (int i = 0; i < 3; i++) {
                g.animals.a[i].x = g.player.x + fsin(g.player.yaw) * 3 + fcos(g.player.yaw) * (i - 1) * 5 / 4;
                g.animals.a[i].z = g.player.z + fcos(g.player.yaw) * 3 - fsin(g.player.yaw) * (i - 1) * 5 / 4;
                g.animals.a[i].y = FIX(FLOOR(g.player.y + FIX_ONE / 2)), g.animals.a[i].heart_ms = i == 1 ? 1500 : 0;
                g.animals.a[i].rise = 0, g.animals.a[i].kind = A_FOLK, g.animals.a[i].alive = 1;
                g.animals.a[i].look = (uint8_t)((atoi(getenv("SHOT_FED")) + i) % FOLK_JOBS | (atoi(getenv("SHOT_FED")) / 8) << 3), g.animals.a[i].yaw = g.player.yaw + DEG(150 + i * 70), g.animals.a[i].head = 0;
            }
    }
    if (getenv("SHOT_ANIMALS")) {      /* part G: one of each kind of this realm, in front */
        animals_reset(&g.animals, 1);
        const fix fx = fsin(g.player.yaw), fz = fcos(g.player.yaw);
        static const int at[6][2] = {{-2, 4}, {1, 3}, {3, 6}, {-3, 7}, {0, 6}, {-1, 2}};   /* across, ahead */
        static const uint8_t KIND[6] = {A_COW, A_PIG, A_SHEEP, A_TUMBLER, A_SHELLBACK, A_CHICKEN};
        for (int k = 0; k < 6; k++) {
            const fix x = g.player.x + fz * at[k][0] + fx * at[k][1];
            const fix z = g.player.z - fx * at[k][0] + fz * at[k][1];
            int y = FLOOR(g.player.y) + 1;
            while (y < WORLD_H - 2 && block_solid(world_get(&g.world, FLOOR(x), y, FLOOR(z))))
                y++;
            while (y > 1 && !block_solid(world_get(&g.world, FLOOR(x), y - 1, FLOOR(z))))
                y--;
            const int kind = KIND[k];
            animals_put(&g.animals, kind, x, FIX(y), z, g.player.yaw + DEG(150 + 50 * k));
        }
        if (getenv("SHOT_FED"))
            g.animals.a[0].heart_ms = 1500;
    }
    if (getenv("SHOT_FOES")) {         /* hostile creatures in front: "kind across ahead yaw mood, ..." */
        const char *s = getenv("SHOT_FOES");
        const fix fx = fsin(g.player.yaw), fz = fcos(g.player.yaw);
        int kind, across, ahead, yaw, mood, used;
        while (sscanf(s, "%d %d %d %d %d%n", &kind, &across, &ahead, &yaw, &mood, &used) == 5) {
            const fix x = g.player.x + fz * across / 10 + fx * ahead / 10, z = g.player.z - fx * across / 10 + fz * ahead / 10;
            int y = FLOOR(g.player.y) + 1;
            while (y < WORLD_H - 2 && block_solid(world_get(&g.world, FLOOR(x), y, FLOOR(z))))
                y++;
            while (y > 1 && !block_solid(world_get(&g.world, FLOOR(x), y - 1, FLOOR(z))))
                y--;
            const int i = foes_put(&g.foes, kind, x, FIX(y), z, g.player.yaw + DEG(180 + yaw));
            if (i >= 0) {
                Foe *f = &g.foes.f[i];
                f->clad = getenv("SHOT_CLAD") != 0;
                f->mood = (uint8_t)mood;
                if (kind == F_GLOOMWING)
                    f->y += FIX_ONE;
                if (mood == M_WIND)
                    f->ms = 300, f->arm = DEG(120), f->puff = kind == F_PUFFCAP ? FIX_ONE * 2 / 3 : 0;
                f->gait = mood == M_HUNT ? FIX_ONE : 0, f->stride = DEG(70);
            }
            s += used;
            s += *s == ',';
        }
    }
    /* the far land, all made (as after the game's first few seconds); SHOT_NO_FAR: none */
    if (!getenv("SHOT_NO_FAR") && g.world.realm == REALM_SURFACE)
        far_update(&g.far, &g.world, FLOOR(g.player.x), FLOOR(g.player.z), 1 << 30);
    if (getenv("SHOT_RAIN"))           /* pouring: 1 rain, 2 snow */
        g.weather.level = 256, g.weather.kind = atoi(getenv("SHOT_RAIN")), g.weather.ms = 5000;
    if (getenv("SHOT_BARE")) {         /* only the world and its animals, in full detail (art/title) */
        Camera c;
        g.target.hit = 0;
        game_draw_sharp(&g, fb, 0, 1);
        game_view_camera(&g, &c);
        static RBox boxes[ANIMALS_MAX * ANIMAL_BOXES + FOES_BOXES];
        int nb = animals_boxes(&g.animals, boxes, ANIMALS_MAX * ANIMAL_BOXES);
        nb += foes_boxes(&g.foes, ANIMALS_MAX + 1, boxes + nb, FOES_BOXES);
        render_set_boxes(boxes, nb);
        render_boxes_over(fb, &g.world, &c);
        return write_ppm(out, fb, SCREEN_W, SCREEN_H);
    }
    if (getenv("SHOT_DEED"))
        g.deeds[0] = 0xF0370F1Fu, g.deed_on = atoi(getenv("SHOT_DEED"));
    if (getenv("SHOT_PAUSE"))
        game_draw_plain(&g, fb, scale);
    else
        game_draw(&g, fb, scale);
    if (getenv("SHOT_PAUSE")) {        /* the pause menu over the view, a button picked */
        Pause p = {0};
        p.sel = atoi(getenv("SHOT_PAUSE")) % 10, p.page = atoi(getenv("SHOT_PAUSE")) / 10;   /* 13: options, 3 */
        p.group = p.page == 2 ? p.sel : 0, p.sel = p.page == 2 ? 0 : p.sel, strcpy(g.name, "World 1");      /* 24: advancements, group 4 */
        p.full_detail = scale == 1;
        p.message = pause_button(p.page, p.sel) == PAUSE_SAVE ? "Saved" : 0;
        pause_dim(fb);
        pause_draw(fb, &p, &g);
    }
    printf("%s: eye %.1f %.1f %.1f\n", out, g.player.x / 65536.0,
           (g.player.y + P_EYE) / 65536.0, g.player.z / 65536.0);
    game_free(&g);
    return write_ppm(out, fb, SCREEN_W, SCREEN_H);
}

int main(int argc, char **argv)
{
    if (argc >= 4 && !strcmp(argv[1], "hello")) {
        hello_draw(fb, (unsigned)atoi(argv[2]));
        return write_ppm(argv[3], fb, SCREEN_W, SCREEN_H);
    }
    if (argc >= 4 && !strcmp(argv[1], "map"))
        return map((uint32_t)strtoul(argv[2], 0, 10), argv[3], argc - 4, argv + 4);
    if (argc >= 4 && !strcmp(argv[1], "land"))
        return land_map((uint32_t)strtoul(argv[2], 0, 10), argv[3], argc - 4, argv + 4);
    if (argc >= 4 && !strcmp(argv[1], "motion"))
        return motion(argv[2], argv[3]);
    if (argc >= 6 && !strcmp(argv[1], "sites")) {    /* shot sites <seed> x z radius */
        uint32_t seed = (uint32_t)strtoul(argv[2], 0, 10);
        int cx = atoi(argv[3]), cz = atoi(argv[4]), r = atoi(argv[5]);
        for (int rx = (cx - r) >> 6; rx <= (cx + r) >> 6; rx++)
            for (int rz = (cz - r) >> 6; rz <= (cz + r) >> 6; rz++) {
                int kind, x, y, z;
                const Village *v = village_in_area(seed, rx, rz);
                if (v) {
                    village_middle(v, &x, &z);
                    printf("village    at %d %d %d  (%s) %s\n", x, v->y, z, worldgen_region_name(v->region), village_name(v));
                    for (int i = 0, dx, dz; r < 40 && i < VILLAGE_PLOTS; i++)
                        if (village_door(v, i, &dx, &dz))
                            printf("  %s door %d %d (%d)\n", (const char *[]){"home", "library", "tower", "store", "forge", "field", "yard"}[v->kind[i]], dx, dz, v->y);
                }
                if (worldgen_site(seed, rx, rz, &kind, &x, &y, &z))
                    printf("%-10s at %d %d %d  (%s)\n", worldgen_site_name(kind), x, y, z,
                           worldgen_region_name(worldgen_region(seed, x, z)));
            }
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "title")) {   /* shot title out [save|damaged|confirm|saving] */
        Title t = {0};
        const char *m = argc >= 4 ? argv[3] : "";
        if (*m && strcmp(m, "none") && strcmp(m, "new")) {
            t.w[0] = (TitleWorld){WORLD_FINE, MODE_SURVIVAL, NORMAL, 0, "World 1", 34, 3, 48210};
            t.w[1] = (TitleWorld){WORLD_FINE, MODE_CREATIVE, NORMAL, 0, "Castle", 3, 1, 151022};
            t.w[2] = (TitleWorld){WORLD_FINE, MODE_SURVIVAL, HARD, 0, "The far shore", 7, 2, 20011};
        }
        if (!strcmp(m, "damaged"))
            t.w[1].state = t.w[2].state = WORLD_NONE, t.w[0].state = WORLD_DAMAGED;
        t.picture = getenv("SHOT_PICTURE") ? (unsigned)atoi(getenv("SHOT_PICTURE")) : 0;
        if (!strcmp(m, "loading")) {
            title_message(fb, "Making a new world...", "This takes a few seconds");
            return write_ppm(argv[2], fb, SCREEN_W, SCREEN_H);
        }
        /* the keys that lead there: u d l r, o Enter, letters after a = */
        for (const char *k = getenv("SHOT_KEYS"); k && *k; k++) {
            const int letter = *k == '=' && k[1] ? *++k : 0;
            title_key(&t, letter ? 0 : *k == 'u' ? TK_UP : *k == 'd' ? TK_DOWN : *k == 'l' ? TK_LEFT : *k == 'r' ? TK_RIGHT : *k == 'o' ? TK_OK : *k == 'b' ? TK_BACK : 0, letter);
        }
        title_draw(fb, &t);
        if (!strcmp(m, "saving"))
            title_notice(fb, "Saving...");
        return write_ppm(argv[2], fb, SCREEN_W, SCREEN_H);
    }
    if (argc >= 5 && !strcmp(argv[1], "play")) {
        static Game g;
        const char *what = argv[4];
        if (game_init(&g, (uint32_t)strtoul(argv[2], 0, 10),
                      strcmp(what, "creative") ? MODE_SURVIVAL : MODE_CREATIVE))
            return 1;
        shot_time(&g);
        static const Slot bag[BAG_SLOTS] = {
            {.item = I_STONE_PICK, .count = 1}, {.item = B_COBBLE, .count = 37}, {.item = B_PLANKS, .count = 12}, {.item = I_STICK, .count = 6}, {.item = B_LANTERN, .count = 4},
            {.item = B_DIRT, .count = 64}, {.item = 0}, {.item = B_GLASS, .count = 2},
            {.item = B_LOG, .count = 9}, {.item = I_COAL, .count = 14}, {.item = I_AMBER, .count = 3}, {.item = B_SAND, .count = 22}, {.item = 0}, {.item = I_IRON, .count = 2},
            {.item = B_DIRT, .count = 18}, {.item = I_WOOD_PICK, .count = 1}, {.item = I_COPPER, .count = 5}, {.item = 0}, {.item = I_CRYSTAL, .count = 1}};
        if (g.mode == MODE_SURVIVAL)
            for (int i = 0; i < BAG_SLOTS; i++)
                g.inv[i] = bag[i];
        g.health = 13, g.air_ms = 6200;
        Input none = {0};
        game_update(&g, &none, 20);
        g.fps = 24;
        if (!strcmp(what, "hud")) {
            g.break_at = 0, g.break_need = 1500, g.break_done = 900;
            game_note(&g, "Needs a stone pick");
        } else if (!strcmp(what, "bag") || !strcmp(what, "creative")) {
            g.bag_open = 1, g.bag_cur = 7, g.bag_held = -1;
            if (g.mode == MODE_CREATIVE)
                g.bag_cur = 20;
            if (getenv("SHOT_CUR"))      /* the cursor elsewhere (bag.h), a slot picked up */
                g.bag_cur = atoi(getenv("SHOT_CUR"));
            if (getenv("SHOT_HELD"))
                g.bag_held = atoi(getenv("SHOT_HELD"));
            if (getenv("SHOT_GRID")) {   /* a stone axe laid out */
                static const uint8_t lay[GRID_CELLS] = {B_COBBLE, B_COBBLE, 0, B_COBBLE, I_STICK, 0, 0, I_STICK, 0};
                for (int i = 0; i < GRID_CELLS; i++)
                    g.grid[i].item = lay[i], g.grid[i].count = lay[i] ? 3 : 0;
            }
        } else if (!strncmp(what, "chest", 5)) {   /* chest: one open; chestat: aimed at */
            g.player.pitch = -DEG(42), g.air_ms = AIR_MS;
            game_update(&g, &none, 20);
            const Pick t = g.target;
            const int x = t.x + t.nx, y = t.y + t.ny, z = t.z + t.nz;
            world_set(&g.world, x, y, z, B_CHEST);
            none.ok = !strcmp(what, "chest");
            game_update(&g, &none, 20);
            if (getenv("SHOT_CUR"))
                g.bag_cur = atoi(getenv("SHOT_CUR"));
            if (getenv("SHOT_HELD"))
                g.bag_held = atoi(getenv("SHOT_HELD"));
        } else if (!strcmp(what, "out")) {
            g.knocked_out = 1, g.hurt_by = HURT_FOE + F_ZOMBIE;
        } else if (!strcmp(what, "hurt")) {
            g.hurt_ms = 200, g.hurt_from = FROM_LEFT, g.air_ms = AIR_MS;
            g.foe_ms = 500, g.foe_kind = F_ZOMBIE, g.foe_hp = 9, g.foe_of = 20;
        } else if (!strcmp(what, "chilled")) {
            g.player.chill_ms = 500, g.chill_by = F_FROST, g.air_ms = AIR_MS;
        }
        game_draw(&g, fb, 1);
        return write_ppm(argv[3], fb, SCREEN_W, SCREEN_H);
    }
    if (argc >= 4 && !strcmp(argv[1], "view"))
        return view((uint32_t)strtoul(argv[2], 0, 10), argv[3], argc - 4, argv + 4);
    fprintf(stderr, "usage: shot hello|map|view ... (see pc/shot.c)\n");
    return 2;
}
