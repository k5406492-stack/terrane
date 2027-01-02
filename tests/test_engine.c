/* Engine tests, run on the PC with the address and undefined-behaviour checkers on:
 *   make test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "../src/gait.h"
#include "../src/creatures.h"
#include "../src/draw.h"
#include "../src/game.h"
#include "../src/still.h"
#include "../src/skins.h"
#include "../src/turn.h"
#include "../src/gamelog.h"
#include "../src/ticker.h"
#include "../src/worldgen.h"
#include "../src/village.h"
#include "../src/assets.h"
#include "../src/save.h"
#include "../src/savefile.h"
#include "../src/title.h"
#include "../src/items.h"
#include "../src/bag.h"
#include "../src/pause.h"
#include "../src/worlds.h"
#include "../src/icons.h"
#include "../src/growth.h"
#include "../src/runes.h"
#include "../src/chests.h"
#include "../src/shapes.h"
#include "../src/sprites.h"
#include "../src/textures.h"
#include "../src/home.h"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint16_t fb[SCREEN_W * SCREEN_H];

static void test_fixed(void)
{
    CHECK(fmul(FIX(3), FIX_FRAC(1, 2)) == FIX_FRAC(3, 2), "3 * 0.5");
    CHECK(fdiv(FIX(1), FIX(4)) == FIX_ONE / 4, "1 / 4");
    CHECK(fsin(0) == 0 && fsin(1024) == FIX_ONE && fcos(0) == FIX_ONE, "sin/cos at 0 and 90");
    CHECK(fsin(2048 + 512) < 0 && fcos(2048) == -FIX_ONE, "sin/cos signs");
    CHECK(FLOOR(-FIX_ONE / 2) == -1, "floor of -0.5");
    char buf[12];
    CHECK(!strcmp(fmt_int(buf, -305), "-305") && !strcmp(fmt_int(buf, 0), "0"), "fmt_int");
}

/* A small hand-built world: a stone floor at y=10 and a stone wall at z=20. */
static void flat_world(World *w)
{
    world_clear(w);
    for (int x = 0; x < WORLD_XZ; x++)
        for (int z = 0; z < WORLD_XZ; z++)
            for (int y = 0; y <= 10; y++)
                world_set(w, x, y, z, B_STONE);
    for (int x = 0; x < WORLD_XZ; x++)
        for (int y = 11; y <= 15; y++)
            world_set(w, x, y, 20, B_PLANKS);
}

static void test_world(World *w)
{
    flat_world(w);
    CHECK(w->top == 16, "top tracks the highest block: %d", w->top);
    CHECK(world_get(w, -1, 5, 5) == B_AIR && world_get(w, 5, -1, 5) == B_STONE &&
          world_get(w, 5, 99, 5) == B_AIR, "outside the world");
    world_set(w, 300, 5, 5, B_DIRT);   /* ignored, no crash */
    /* pick straight ahead (+z) from (100.5, 12.5, 15.5): the wall's face at z=20 */
    Pick p = world_pick(w, FIX(100) + FIX_ONE / 2, FIX(12) + FIX_ONE / 2, FIX(15) + FIX_ONE / 2,
                        0, 0, FIX_ONE, FIX(5));
    CHECK(p.hit && p.x == 100 && p.y == 12 && p.z == 20 && p.nz == -1 && p.nx == 0,
          "pick the wall: hit %d at %d %d %d n %d %d %d", p.hit, p.x, p.y, p.z, p.nx, p.ny, p.nz);
    CHECK(p.dist > FIX(4) && p.dist < FIX(5), "distance to wall 4.5: %d", p.dist);
    /* straight down: the floor's top face */
    p = world_pick(w, FIX(50) + FIX_ONE / 2, FIX(13), FIX(50) + FIX_ONE / 2, 0, -FIX_ONE, 0, FIX(5));
    CHECK(p.hit && p.y == 10 && p.ny == 1, "pick the floor: y %d ny %d", p.y, p.ny);
    /* too far away */
    p = world_pick(w, FIX(100), FIX(12), FIX(10), 0, 0, FIX_ONE, FIX(5));
    CHECK(!p.hit, "wall 10 blocks away is out of reach");
}

static uint16_t pixel(int x, int y) { return fb[y * SCREEN_W + x]; }
static void unpack565(uint16_t c, int *r, int *g, int *b)
{
    *r = (c >> 11) << 3, *g = ((c >> 5) & 63) << 2, *b = (c & 31) << 3;
}
/* the yaw that looks from (x0, z0) towards (x1, z1): the nearest of 4096 */
static int heading_to(fix x0, fix z0, fix x1, fix z1)
{
    int best = 0;
    int64_t best_dot = INT64_MIN;
    for (int a = 0; a < ANGLE_STEPS; a += 4) {
        const int64_t d = (int64_t)fsin(a) * (x1 - x0) + (int64_t)fcos(a) * (z1 - z0);
        if (d > best_dot)
            best_dot = d, best = a;
    }
    return best;
}

static void test_render(World *w)
{
    flat_world(w);
    render_init();
    /* the table-based 2^32/|d| stays within 0.05% of the real thing */
    double worst = 0;
    for (uint32_t a = 4; a < (3u << 17); a += 1 + a / 97) {
        double exact = 4294967296.0 / a, got = render_inverse((fix)a);
        if (exact > 0x3FFFFFFF)
            exact = 0x3FFFFFFF;
        double err = (got - exact) / exact;
        err = err < 0 ? -err : err;
        worst = err > worst ? err : worst;
        CHECK(render_inverse(-(fix)a) == render_inverse((fix)a), "inverse ignores sign");
    }
    CHECK(worst < 0.0005, "table inverse within 0.05%% (worst %.4f%%)", worst * 100);
    /* and dividing by way of it is exact (shape_rect, stars, clouds) */
    uint32_t dice = 12345;
    long apart = 0;
    for (int i = 0; i < 400000; i++) {
        dice = dice * 1664525u + 1013904223u;
        const fix deep = 2048 + (fix)((dice >> 8) >> (i % 14)), wide = i & 1 ? 287 : 1;
        dice = dice * 1664525u + 1013904223u;
        const fix v = (int32_t)dice >> (9 + i % 7);
        apart += render_over(v, deep, i & 1) != (int)((int64_t)v * 65536 / ((int64_t)deep * wide));
    }
    CHECK(!apart, "dividing by the table is exact (%ld times not)", apart);
    render_set_light(0, 0);
    /* facing the plank wall from 3 blocks: the middle of the screen is planks, unhighlighted */
    Camera c = {FIX(100) + FIX_ONE / 2, FIX(13) + FIX_ONE / 2, FIX(17), 0, 0, 0};
    render_world(fb, w, &c, 1, -1);
    uint16_t mid = pixel(160, 120);
    int found = 0;
    for (int i = 0; i < 256; i++) {
        uint16_t t = TEX_PIXELS[TEX_PLANKS][i];
        int dr = (int)(t >> 11) - (int)(mid >> 11);
        found |= dr * dr <= 25 && ((t >> 11) || (mid >> 11));
    }
    CHECK(found, "centre pixel looks like planks: %04x", mid);
    /* the top of the screen, looking up, is sky (no texture colour) */
    Camera up = c;
    up.pitch = DEG(80);
    render_world(fb, w, &up, 1, -1);
    CHECK(pixel(160, 5) == pixel(161, 5) && pixel(5, 5) == pixel(6, 5), "sky is smooth");
    /* highlighting the wall block in the middle changes the middle pixel */
    render_world(fb, w, &c, 1, (int32_t)WIDX(100, 13, 20));
    CHECK(pixel(160, 120) != mid, "highlighted block is lighter");
    /* half detail: a ray per 2x2 pixels, so the sky comes in 2x2 groups, but a texture has
     * a texel for each pixel */
    render_world(fb, w, &up, 2, -1);
    int groups = 0, whole = 0;
    for (int y = 0; y < 20; y += 2)
        for (int x = 0; x < SCREEN_W; x += 2)
            groups++, whole += pixel(x, y) == pixel(x + 1, y + 1);
    CHECK(whole == groups, "half detail: the sky in 2x2 groups (%d of %d)", whole, groups);
    render_world(fb, w, &c, 2, -1);
    groups = whole = 0;
    for (int y = 100; y < 140; y += 2)
        for (int x = 140; x < 180; x += 2)
            groups++, whole += pixel(x, y) == pixel(x + 1, y) && pixel(x, y) == pixel(x, y + 1);
    CHECK(whole < groups, "half detail: a texture finer than its rays (%d of %d whole)", whole, groups);
    mid = pixel(160, 120);
    render_world(fb, w, &c, 2, (int32_t)WIDX(100, 13, 20));
    CHECK(pixel(160, 120) != mid, "half detail: highlighted block is lighter");
    /* odd cameras: outside the world, above it, exactly on block edges, straight up/down */
    const fix spots[][3] = {{FIX(-5), FIX(12), FIX(5)},  {FIX(5), FIX(90), FIX(5)},
                            {FIX(0), FIX(11), FIX(0)},   {FIX(255) + 65535, FIX(63), FIX(255)},
                            {FIX(128), FIX(11), FIX(128)}};
    for (unsigned s = 0; s < sizeof spots / sizeof spots[0]; s++)
        for (int pitch = -DEG(88); pitch <= DEG(88); pitch += DEG(44))
            for (int yaw = 0; yaw < ANGLE_STEPS; yaw += 512) {
                Camera o = {spots[s][0], spots[s][1], spots[s][2], yaw, pitch, 0};
                render_world(fb, w, &o, 1 + (yaw / 512) % 2, -1);
            }
    CHECK(1, "odd cameras didn't crash");
    /* underground: a long tunnel in the floor's rock fades into darkness */
    for (int x = 99; x <= 101; x++)
        for (int z = 0; z < 60; z++)
            for (int y = 5; y <= 7; y++)
                world_set(w, x, y, z, B_AIR);
    Camera in = {FIX(100) + FIX_ONE / 2, FIX(6) + FIX_ONE / 2, FIX(2) + FIX_ONE / 2, 0, 0, 0};
    CHECK(world_underground(w, 100, 6, 2) && !world_underground(w, 100, 12, 2), "under rock or not");
    render_world(fb, w, &in, 1, -1);
    uint16_t far = pixel(SCREEN_W / 2, SCREEN_H / 2);
    CHECK((far >> 11) < 6 && ((far >> 5) & 63) < 12 && (far & 31) < 6,
          "the tunnel's far end is dark (%04x)", far);
    world_set(w, 100, 10, 2, B_PLANKS);  /* a wooden roof isn't underground */
    world_set(w, 100, 8, 2, B_AIR);
    for (int y = 8; y <= 10; y++)
        world_set(w, 100, y, 2, y == 10 ? B_PLANKS : B_AIR);
    CHECK(!world_underground(w, 100, 6, 2), "under planks isn't underground");
}

/* Jumping across empty cells must draw the same picture as stepping every block. */
static uint16_t slow[SCREEN_W * SCREEN_H];

/* how far apart two colours are, 0..93 */
static int apart(uint16_t a, uint16_t b)
{
    return abs((a >> 11) - (b >> 11)) + abs(((a >> 6) & 31) - ((b >> 6) & 31)) + abs((a & 31) - (b & 31));
}

/* The moving picture: squares drawn whole from a texture (render_fill) must look as they do
 * ray by ray, and both much as the sharp picture does. */
static void test_moving(World *w, fix sx, fix sy, fix sz)
{
    long far_off = 0, total = 0, sharp_off = 0;
    uint32_t r = 7;
    for (int v = 0; v < 24; v++) {
        r = r * 1103515245u + 12345u;
        Camera c = {sx + (fix)((r >> 8) % (40u << 16)) - FIX(20), sy + FIX(1) + (fix)((r >> 4) % (20u << 16)),
                    sz + (fix)((r >> 12) % (40u << 16)) - FIX(20), (int)(r & ANGLE_MASK),
                    (int)((r >> 20) % (unsigned)DEG(150)) - DEG(75), 0};
        if (v == 0)
            c.x = sx, c.y = sy + P_EYE, c.z = sz;
        render_fill = 0;
        render_world(slow, w, &c, 2, -1);
        render_fill = 1;
        render_world(fb, w, &c, 2, -1);
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            far_off += apart(fb[i], slow[i]) > 12;
        render_world(slow, w, &c, 1, -1);
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            sharp_off += apart(fb[i], slow[i]) > 12;
        total += SCREEN_W * SCREEN_H;
    }
    printf("  moving picture: %ld of %ld pixels far from ray by ray, %ld from the sharp one\n", far_off,
           total, sharp_off);
    CHECK(far_off * 200 < total, "whole squares look as they do ray by ray (%ld)", far_off);
    CHECK(sharp_off * 8 < total, "the moving picture looks like the sharp one (%ld)", sharp_off);
}

static void test_skipping(World *w, fix sx, fix sy, fix sz)
{
    long differ = 0, total = 0;
    uint32_t r = 99;
    for (int v = 0; v < 40; v++) {
        r = r * 1103515245u + 12345u;
        Camera c = {sx + (fix)((r >> 8) % (40u << 16)) - FIX(20), sy + FIX(1) + (fix)((r >> 4) % (20u << 16)),
                    sz + (fix)((r >> 12) % (40u << 16)) - FIX(20), (int)(r & ANGLE_MASK),
                    (int)((r >> 20) % (unsigned)DEG(150)) - DEG(75), 0};
        if (v == 0)
            c.x = sx, c.y = sy + P_EYE, c.z = sz;
        int scale = 1 + v % 2;
        render_fill = 0, render_skip_empty = 0;
        render_world(slow, w, &c, scale, -1);
        render_skip_empty = 1;
        render_world(fb, w, &c, scale, -1);
        render_fill = 1;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            differ += fb[i] != slow[i];
        total += SCREEN_W * SCREEN_H;
    }
    printf("  skipping empty air: %ld of %ld pixels differ\n", differ, total);
    CHECK(differ * 2000 < total, "skipping draws the same picture (%ld pixels differ)", differ);

    /* under water (a short murky view, stepped in the plain loop): the same pictures too,
     * and looking down the sea floor shows, not just murk */
    int wx = 0, wz = 0, found = 0;
    for (int d = 0; d < 120 && !found; d++)
        for (int k = 0; k < 8 * d + 1 && !found; k++) {
            const int x = FLOOR(sx) + (k % 2 ? d : -d), z = FLOOR(sz) + k / 2 - d;
            if (world_get(w, x, SEA_LEVEL - 5, z) == B_WATER && world_get(w, x, SEA_LEVEL - 1, z) == B_WATER &&
                world_get(w, x, SEA_LEVEL - 9, z) != B_WATER)
                wx = x, wz = z, found = 1;
        }
    CHECK(found, "found the sea near the start");
    long wdiffer = 0;
    int floor_seen = 0;
    for (int v = 0; v < 8 && found; v++) {
        Camera c = {FIX(wx) + FIX_ONE / 2, FIX(SEA_LEVEL - 2) + FIX_ONE / 3, FIX(wz) + FIX_ONE / 2,
                    v * ANGLE_STEPS / 8, v % 2 ? -DEG(40) : DEG(20), 0};
        render_fill = 0, render_skip_empty = 0;
        render_world(slow, w, &c, 1 + v % 2, -1);
        render_skip_empty = 1;
        render_world(fb, w, &c, 1 + v % 2, -1);
        render_fill = 1;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            wdiffer += fb[i] != slow[i];
        if (v % 2) {
            int colours = 0;
            for (int i = SCREEN_W * (SCREEN_H - 2); i < SCREEN_W * (SCREEN_H - 1) - 1; i++)
                colours += fb[i] != fb[i + 1];
            floor_seen += colours > 20;
        }
    }
    CHECK(wdiffer == 0 && floor_seen >= 3, "under water: same pictures (%ld differ), the floor "
          "shows looking down (%d of 4)", wdiffer, floor_seen);

    /* the height map follows changes: build high, then take it away again */
    int x = FLOOR(sx), z = FLOOR(sz);
    uint8_t before[TOP_LEVELS];
    for (int i = 0; i < TOP_LEVELS; i++) {
        before[i] = w->tops[i][TOP_IDX(i, x, z)];
        CHECK(i == 0 || before[i] <= before[i - 1], "level %d height %d within level %d's %d",
              i, before[i], i - 1, i ? before[i - 1] : 0);
    }
    CHECK(before[TOP_LEVELS - 1] > FLOOR(sy) - 1, "spawn patch height %d covers the ground",
          before[TOP_LEVELS - 1]);
    world_set(w, x, 60, z, B_DIRT);
    for (int i = 0; i < TOP_LEVELS; i++)
        CHECK(w->tops[i][TOP_IDX(i, x, z)] == 61, "a high block raises level %d", i);
    const int fx = x ^ (1 << FINEST_LOG);             /* the neighbouring finest patch */
    CHECK(w->tops[TOP_LEVELS - 1][TOP_IDX(TOP_LEVELS - 1, fx, z)] < 61,
          "but not the next finest patch");
    world_set(w, x, 60, z, B_AIR);
    for (int i = 0; i < TOP_LEVELS; i++)
        CHECK(w->tops[i][TOP_IDX(i, x, z)] == before[i], "removing it lowers level %d back", i);
    /* every level matches a fresh rebuild after many changes */
    for (int k = 0; k < 200; k++)
        world_set(w, x + (k * 7) % 96 - 48, (k * 13) & 63, z + (k * 11) % 96 - 48, k & 1 ? B_AIR : B_STONE);
    uint8_t *saved[TOP_LEVELS], *cols = malloc(WORLD_XZ * WORLD_XZ);
    memcpy(cols, w->cols, WORLD_XZ * WORLD_XZ);
    int same = 1;
    for (int i = 0; i < TOP_LEVELS; i++) {
        saved[i] = malloc(TOP_SIZE(i));
        memcpy(saved[i], w->tops[i], TOP_SIZE(i));
    }
    world_refresh(w);
    for (int i = 0; i < TOP_LEVELS; i++) {
        same &= memcmp(saved[i], w->tops[i], TOP_SIZE(i)) == 0;
        free(saved[i]);
    }
    CHECK(same, "height maps kept up to date match a rebuild");
    CHECK(!memcmp(cols, w->cols, WORLD_XZ * WORLD_XZ), "so do the heights of the columns");
    int wrong = 0;
    for (int i = 0; i < WORLD_XZ * WORLD_XZ; i++) {
        int h = WORLD_H;
        while (h && !w->blocks[(uint32_t)i << WORLD_H_LOG | (uint32_t)(h - 1)])
            h--;
        wrong += h != cols[col_place((uint32_t)i)];
    }
    CHECK(!wrong, "and each is one over its highest block (%d aren't)", wrong);
    free(cols);
}

/* Underground, rays use their own loop (cave_dir): the same pictures as plain stepping,
 * in caves found round the spawn. */
/* Part E: the time of day, and the tables and sky that follow it. */
static long brightness(void)
{
    long sum = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        sum += (fb[i] >> 11) + ((fb[i] >> 5) & 63) / 2 + (fb[i] & 31);
    return sum;
}

static void test_day(World *w)
{
    /* the day's plan: full light to dusk, none at night, back through dawn */
    const int top = RENDER_LIGHTS - 1;
    CHECK(day_light(0, RENDER_LIGHTS) == top && day_light(DUSK_MS - 1, RENDER_LIGHTS) == top &&
          day_light(NIGHT_MS, RENDER_LIGHTS) == 0 && day_light(DAWN_MS - 1, RENDER_LIGHTS) == 0 &&
          day_light(DAY_MS - 1, RENDER_LIGHTS) == top && day_light(DAY_MS, RENDER_LIGHTS) == top,
          "light: day, night and back");
    int falls = 1, rises = 1, prev_d = top, prev_n = 0;
    for (uint32_t t = DUSK_MS; t < NIGHT_MS; t += 500) {
        const int l = day_light(t, RENDER_LIGHTS);
        falls &= l <= prev_d && l >= 0, prev_d = l;
    }
    for (uint32_t t = DAWN_MS; t < DAY_MS; t += 500) {
        const int l = day_light(t, RENDER_LIGHTS);
        rises &= l >= prev_n && l <= top, prev_n = l;
    }
    CHECK(falls && rises && prev_d == 0 && prev_n == top, "dusk falls to 0, dawn rises to full");
    const uint32_t rise = (DAWN_MS + DAY_MS) / 2, set = (DUSK_MS + NIGHT_MS) / 2;
    const uint32_t noon = (rise + set + DAY_MS) / 2 % DAY_MS;
    CHECK(day_sun(rise) == 0 && day_sun(set) == ANGLE_STEPS / 2 &&
          day_sun(noon) == ANGLE_STEPS / 4, "the sun rises, is highest at %u s and sets (%d %d %d)",
          noon / 1000, day_sun(rise), day_sun(noon), day_sun(set));
    CHECK(!strcmp(day_part(0), "day") && !strcmp(day_part(DUSK_MS), "dusk") &&
          !strcmp(day_part(NIGHT_MS), "night") && !strcmp(day_part(DAWN_MS), "dawn"), "day parts");

    /* the tables: night changes them; full day again, a band a frame, gives the same ones */
    flat_world(w);
    world_set(w, 100, 13, 20, B_GLOWROCK);
    world_set(w, 101, 13, 20, B_STONE);
    Camera c = {FIX(100) + FIX_ONE / 2, FIX(13) + FIX_ONE / 2, FIX(17), 0, 0, 0};
    render_set_day(top, 0, 0);
    render_world(fb, w, &c, 1, -1);
    const uint32_t day_sum = render_table_sum();
    const long day_bright = brightness();
    /* the lantern is in the middle, the stone (a block to the right, 3 away) near x 236 */
    const int lantern_x = 160, stone_x = 236;
    const uint16_t lantern_day = pixel(lantern_x, 120), stone_day = pixel(stone_x, 120);
    render_set_day(0, 0, 0);
    render_day_now();
    CHECK(render_table_sum() != day_sum, "night tables differ");
    render_world(fb, w, &c, 1, -1);
    CHECK(brightness() * 5 < day_bright * 3, "night is much darker (%ld vs %ld)", brightness(), day_bright);
    CHECK(pixel(lantern_x, 120) == lantern_day, "a lantern glows the same by night (%04x %04x)",
          pixel(lantern_x, 120), lantern_day);
    CHECK(pixel(stone_x, 120) != stone_day, "stone beside it is darker");
    render_day_work();
    render_set_day(top, 0, 0);
    int frames = 0;
    while (render_table_sum() != day_sum && frames < 40) {
        render_world(fb, w, &c, 2, -1);
        frames++;
    }
    CHECK(frames == 6 && render_day_work() == 12, "back to full day in 6 frames, four halves each (%d)", frames);
    render_world(fb, w, &c, 1, -1);
    CHECK(brightness() == day_bright, "and the picture is the same as before");

    /* the sky: night is dark; stars and the moon draw only on it, the land is untouched */
    Camera up = c;
    up.pitch = DEG(60);
    up.yaw = DEG(180);
    render_set_day(0, ANGLE_STEPS / 2 + ANGLE_STEPS / 4, 0);   /* midnight: moon high */
    render_day_now();
    render_world(fb, w, &up, 1, -1);
    static uint16_t plain[SCREEN_W * SCREEN_H];
    memcpy(plain, fb, sizeof fb);
    CHECK((pixel(160, 5) >> 11) < 4, "the night sky is dark (%04x)", pixel(160, 5));
    render_set_day(0, ANGLE_STEPS / 2 + ANGLE_STEPS / 4, 1);
    render_world(fb, w, &up, 1, -1);
    int lit = 0, moved = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        if (fb[i] != plain[i]) {
            lit++;
            moved += fb[i] < plain[i] && (fb[i] >> 11) < (plain[i] >> 11);
        }
    CHECK(lit > 60 && moved == 0, "stars and moon in the sky: %d pixels, none darker", lit);

    /* clouds: only where there was sky, the same moving (half detail) as standing still */
    static uint16_t none[SCREEN_W * SCREEN_H], full[SCREEN_W * SCREEN_H];
    const int realm = w->realm;
    w->realm = REALM_SURFACE;
    render_set_day(top, 0, 1);
    render_day_now();
    int over = 0, white = 0, apart = 0;
    render_glow = 0;                       /* (told from the land by a row's colour being all one) */
    for (int k = 0; k < 6; k++) {
        Camera at = c;
        at.pitch = DEG(k * 12), at.yaw = DEG(k * 61);
        render_clouds = 0;
        render_world(none, w, &at, 1, -1);
        render_clouds = 1;
        render_world(full, w, &at, 1, -1);
        render_world(fb, w, &at, 2, -1);
        for (int y = 0; y < SCREEN_H; y++)
            for (int x = 0; x < SCREEN_W; x++) {
                const int i = y * SCREEN_W + x;
                if (full[i] == none[i])
                    continue;
                white++;
                over += none[i] != none[y * SCREEN_W] && none[i] != none[y * SCREEN_W + SCREEN_W - 1];
                apart += abs((fb[i] >> 5 & 63) - (full[i] >> 5 & 63)) > 3;
            }
    }
    render_glow = 1;
    CHECK(white > 20000 && over < white / 50, "clouds only in the sky: %d pixels, %d on something else", white, over);
    CHECK(apart < white / 50, "in the same places in half detail (%d apart)", apart);
    w->realm = realm;
    render_set_day(top, 0, 0);
    render_day_now();
    world_set(w, 100, 13, 20, B_PLANKS);
    world_set(w, 101, 13, 20, B_PLANKS);
}

static void test_clock(Game *g)
{
    const Input none = {0};
    g->day_ms = DAY_MS - 100;
    game_update(g, &none, 250);
    CHECK(g->day_ms == 150, "the clock goes round (%u)", (unsigned)g->day_ms);
    Input skip = {0};
    skip.skip_time = 1;
    g->mode = MODE_CREATIVE;
    game_update(g, &skip, 0);
    int n = 0, most = 0;
    for (; n < 500 && g->skip_ms; n++) {
        const int l = day_light(g->day_ms, RENDER_LIGHTS);
        game_update(g, &none, 30);
        const int d = l - day_light(g->day_ms, RENDER_LIGHTS);
        most = d > most ? d : -d > most ? -d : most;
    }
    CHECK(n == 100 && g->day_ms == 150 + SKIP_TIME_MS + 100 * 30 && most <= 1,
          "creative: the time key moves a minute on, in 3 seconds (%d frames)", n);
    g->day_ms = 150 + SKIP_TIME_MS;
    g->mode = MODE_SURVIVAL;
    game_update(g, &skip, 0);
    CHECK(g->day_ms == 150 + SKIP_TIME_MS, "survival: it does nothing");
    g->mode = MODE_CREATIVE;
    g->clock_off = 1;
    game_update(g, &none, 5000);
    CHECK(g->day_ms == 150 + SKIP_TIME_MS, "benchmarks: the clock stands still");
    g->clock_off = 0;
    g->day_ms = 0;
}

static void calm(Game *g, Input in, int frames);
/* Water that runs (water.h). Beats until nothing waits any more; how many, or -1. */
static int water_rests(Game *g, int most)
{
    const Input none = {0};
    for (int i = 0; i < most; i++) {
        if (!g->water.n)
            return i;
        for (int k = 0; k < 5; k++)
            g->foes.spawn_ms = -100000, g->animals.spawn_ms = -100000, game_update(g, &none, FLOW_STEP_MS / 5);
    }
    return g->water.n ? -1 : most;
}

/* Is every liquid in the box as it should be, by the rules alone? How many aren't. */
static int water_wrong(const World *w, int x0, int y0, int z0, int x1, int y1, int z1)
{
    int wrong = 0;
    for (int x = x0; x <= x1; x++)
        for (int z = z0; z <= z1; z++)
            for (int y = y0; y <= y1; y++) {
                const Block b = world_get(w, x, y, z), under = world_get(w, x, y - 1, z), over = world_get(w, x, y + 1, z);
                const int kind = liquid_kind(b);
                if (!kind)
                    continue;
                wrong += under == B_AIR;                          /* it would have fallen */
                if (b == B_WATER)
                    continue;
                int most = 0;
                for (int s = 0; s < 4; s++) {
                    const Block o = world_get(w, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]);
                    if (liquid_kind(o) == kind && liquid_high(o) > most)
                        most = liquid_high(o);
                }
                wrong += liquid_high(b) != (liquid_kind(over) == kind ? 8 : most - 1);
            }
    return wrong;
}

static void test_water(void)
{
    static Game wg;
    CHECK(game_init(&wg, 4242, MODE_CREATIVE) == 0, "a world for water");
    World *w = &wg.world;
    const int x0 = FLOOR(wg.spawn_x), z0 = FLOOR(wg.spawn_z), y = 44;
    /* a walled floor 31 x 31, high in the air, 3 thick */
#define TRAY() do {                                                                              \
        for (int x = -16; x <= 16; x++)                                                          \
            for (int z = -16; z <= 16; z++)                                                      \
                for (int h = -4; h < 12; h++)                                                    \
                    world_edit(w, x0 + x, y + h, z0 + z,                                         \
                               h < 0 && h > -4 ? B_STONE : h >= 0 && h < 5 && (abs(x) == 16 || abs(z) == 16) ? B_STONE : B_AIR); \
        water_reset(&wg.water);                                                                  \
        player_place(&wg.player, w, FIX(x0) + FIX_ONE / 2, FIX(y + 40), FIX(z0) + FIX_ONE / 2);  \
        wg.player.flying = 1;                                                                    \
    } while (0)
#define AT(X, H, Z) world_get(w, x0 + (X), y + (H), z0 + (Z))
#define PUT(X, H, Z, B) (world_edit(w, x0 + (X), y + (H), z0 + (Z), (Block)(B)), water_opened(&wg.water, w, x0 + (X), y + (H), z0 + (Z)))
    wg.clock_off = 1;
    TRAY();
    PUT(0, 0, 0, B_WATER);
    int rest = water_rests(&wg, 100), wet = 0, off = 0;
    for (int x = -15; x <= 15; x++)
        for (int z = -15; z <= 15; z++) {
            const int d = abs(x) + abs(z), want = d ? d <= 7 ? S_FLOW + 7 - d : B_AIR : B_WATER;
            wet += AT(x, 0, z) != B_AIR, off += AT(x, 0, z) != want;
        }
    CHECK(rest > 0 && wet == 113 && !off, "a source on flat ground: seven blocks every way, a step lower each (%d wet, %d wrong, after %d)", wet, off, rest);
    const unsigned before = wg.changes;
    CHECK(water_rests(&wg, 5) == 0 && wg.changes == before, "at rest nothing is looked at");
    PUT(0, 0, 0, B_AIR);
    rest = water_rests(&wg, 100), wet = 0;
    for (int x = -15; x <= 15; x++)
        for (int z = -15; z <= 15; z++)
            wet += AT(x, 0, z) != B_AIR;
    CHECK(rest > 0 && !wet, "the source gone, it runs dry (%d left, after %d)", wet, rest);

    /* a hole four blocks off: that way, and down it */
    TRAY();
    for (int h = -3; h < 0; h++)
        PUT(4, h, 0, B_AIR);
    world_edit(w, x0 + 4, y - 4, z0, B_STONE);
    PUT(0, 0, 0, B_WATER);
    rest = water_rests(&wg, 100), wet = 0;
    for (int x = -15; x <= 15; x++)
        for (int z = -15; z <= 15; z++)
            wet += AT(x, 0, z) != B_AIR;
    CHECK(rest > 0 && wet == 5 && AT(4, 0, 0) == S_FLOW + 3 && AT(4, -1, 0) == S_FLOW + 7 && AT(4, -3, 0) == S_FLOW + 7,
          "toward the nearest drop, as a stream (%d wet, %d %d)", wet, AT(4, 0, 0), AT(4, -3, 0));

    /* two sources, a gap between; and lava doesn't */
    TRAY();
    PUT(-1, 0, 0, B_WATER), PUT(1, 0, 0, B_WATER);
    water_rests(&wg, 100);
    CHECK(AT(0, 0, 0) == B_WATER, "between two sources a third");
    PUT(0, 0, 0, B_AIR);
    water_rests(&wg, 100);
    CHECK(AT(0, 0, 0) == B_WATER, "and again: a spring");
    TRAY();
    PUT(-1, 0, 0, B_LAVA), PUT(1, 0, 0, B_LAVA);
    rest = water_rests(&wg, 200), wet = 0;
    for (int x = -15; x <= 15; x++)
        wet += AT(x, 0, 1) != B_AIR;
    CHECK(rest > 0 && AT(0, 0, 0) == S_FLOW + 16 + 5 && AT(4, 0, 0) == S_FLOW + 16 + 1 && AT(5, 0, 0) == B_AIR, "lava: no third, three blocks far (%d, %d)", AT(0, 0, 0), AT(4, 0, 0));

    /* what it washes away, and what it doesn't */
    TRAY();
    for (int z = -1; z <= 1; z++)
        for (int x = 0; x <= 9; x++)
            if (z)
                PUT(x, 0, z, B_STONE);
    PUT(-1, 0, 0, B_STONE), PUT(2, 0, 0, S_TORCH), PUT(3, 0, 0, S_RAIL), PUT(4, 0, 0, S_WIRE), PUT(5, 0, 0, S_FENCE);
    wg.mode = MODE_SURVIVAL;
    drops_reset(&wg.drops, 1);
    player_place(&wg.player, w, FIX(x0 - 12), FIX(y), FIX(z0 - 12));
    PUT(0, 0, 0, B_WATER);
    rest = water_rests(&wg, 100);
    int lie = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        lie += wg.drops.d[i].alive;
    CHECK(rest > 0 && AT(4, 0, 0) == S_FLOW + 3 && AT(5, 0, 0) == S_FENCE && AT(6, 0, 0) == B_AIR && lie == 3,
          "torch, rail and wire are washed away and lie there; a fence stands (%d, %d lie)", AT(4, 0, 0), lie);
    int moved = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        moved += wg.drops.d[i].alive && wg.drops.d[i].x > FIX(x0 + 3);
    calm(&wg, (Input){0}, 60);
    int now = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        now += wg.drops.d[i].alive && wg.drops.d[i].x > FIX(x0 + 4);
    CHECK(now == 3, "and what lies in it is carried along (%d, then %d)", moved, now);
    /* you, too; and in a lake not */
    player_place(&wg.player, w, FIX(x0 + 1) + FIX_ONE / 2, FIX(y), FIX(z0) + FIX_ONE / 2);
    calm(&wg, (Input){0}, 30);
    CHECK(wg.player.x > FIX(x0 + 2), "you are carried along (%d hundredths)", (int)((wg.player.x - FIX(x0 + 1)) * 100 >> 16));
    wg.mode = MODE_CREATIVE;
    TRAY();
    for (int x = -3; x <= 3; x++)
        for (int z = -3; z <= 3; z++)
            world_edit(w, x0 + x, y - 1, z0 + z, B_WATER), world_edit(w, x0 + x, y - 2, z0 + z, B_WATER);
    fix vx, vz;
    CHECK(!water_drift(w, FIX(x0) + 9, FIX(y - 1) + 9, FIX(z0) + 9, &vx, &vz), "still water takes nobody along");
    CHECK(water_at(w, FIX(x0), FIX(y) - 9, FIX(z0)) == LIQUID_WATER && !water_at(w, FIX(x0), FIX(y) + 9, FIX(z0)), "under and over its surface");
    PUT(0, -1, 0, B_STONE), PUT(0, -1, 0, B_AIR);
    water_rests(&wg, 60);
    CHECK(AT(0, -1, 0) == B_WATER, "a gap in a lake closes (%d)", AT(0, -1, 0));

    /* water to lava, lava to water */
    TRAY();
    PUT(5, 0, 0, B_LAVA), PUT(0, 0, 0, B_WATER);
    water_rests(&wg, 200);
    int stone = 0, both = 0;
    for (int x = -15; x <= 15; x++)
        for (int z = -15; z <= 15; z++) {
            stone += AT(x, 0, z) == B_COBBLE || AT(x, 0, z) == B_OBSIDIAN;
            for (int s = 0; s < 4; s++)
                both += liquid_kind(AT(x, 0, z)) == LIQUID_WATER && liquid_kind(AT(x + SIDE_STEP[s][0], 0, z + SIDE_STEP[s][1])) == LIQUID_LAVA;
        }
    CHECK(stone && !both, "water and lava make stone, and nowhere lie side by side (%d stone, %d)", stone, both);

    /* digging and building at random in and round it: it always comes to rest, as the rules have it */
    uint32_t r = 12345;
    int stuck = 0, wrong = 0, longest = 0, most = 0;
    for (int go = 0; go < 24; go++) {
        TRAY();
        for (int k = 0; k < 260; k++) {
            r = r * 1664525u + 1013904223u;
            const int x = (int)(r >> 8 & 15) - 8, z = (int)(r >> 14 & 15) - 8, h = (int)(r >> 20 & 7) - 3, what = (int)(r >> 25 & 15);
            PUT(x, h, z, what < 5 ? B_STONE : what < 7 ? B_WATER : B_AIR);
            most = wg.water.n > most ? wg.water.n : most;
            if (k % 3 == 0)
                wg.foes.spawn_ms = wg.animals.spawn_ms = -100000, game_update(&wg, &(Input){0}, 50);
        }
        for (int x = -16; x <= 16; x++)                       /* (what ran over the edge falls for ever) */
            for (int z = -16; z <= 16; z++)
                if (AT(x, -4, z))
                    PUT(x, -4, z, B_AIR);
        for (int x = -15; x <= 15; x++)
            for (int z = -15; z <= 15; z++)
                PUT(x, -3, z, B_STONE);
        rest = water_rests(&wg, 300);
        stuck += rest < 0, longest = rest > longest ? rest : longest;
        wrong += water_wrong(w, x0 - 15, y - 2, z0 - 15, x0 + 15, y + 5, z0 + 15);
    }
    CHECK(!stuck && !wrong && !wg.water.lost, "24 trays dug and built at random: at rest after %d beats at most, %d waiting at most (%d never, %d cells wrong, %d lost)",
          longest, most, stuck, wrong, wg.water.lost);
    /* saved on its way, it runs on */
    TRAY();
    PUT(0, 0, 0, B_WATER);
    calm(&wg, (Input){0}, 12);
    water_reset(&wg.water), water_wake(&wg.water, w);
    CHECK(wg.water.n > 0 && water_rests(&wg, 100) > 0 && AT(7, 0, 0) == S_FLOW && AT(0, 0, -7) == S_FLOW, "stopped and woken, it runs on to its end (%d)", AT(7, 0, 0));

    /* the Netherglow's glowwater runs as glowwater */
    TRAY();
    PUT(0, 0, 0, B_GLOWWATER);
    water_rests(&wg, 100);
    CHECK(AT(1, 0, 0) == S_FLOW + 8 + 6 && AT(7, 0, 0) == S_FLOW + 8, "glowwater runs as glowwater (%d)", AT(1, 0, 0));
#undef TRAY
#undef AT
#undef PUT
    game_free(&wg);
}

/* Part F: the Netherglow, the rift between it and the surface, and saving both. */
static void make_ring(Game *g)
{
    const int x = FLOOR(g->player.x), y = FLOOR(g->player.y), z = FLOOR(g->player.z);
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++) {
            world_edit(&g->world, x + dx, y - 1, z + dz, B_STONE);
            for (int k = 0; k < 3; k++)
                world_edit(&g->world, x + dx, y + k, z + dz,
                           k == 0 && (dx || dz) ? B_RIFT_STONE : B_AIR);
        }
}

static int still_frames(Game *g, int ms)
{
    const Input none = {0};
    int n = 0;
    for (; ms > 0; ms -= 50, n++)
        game_update(g, &none, 50);
    return n;
}

/* The pause menu. */
static void test_pause(void)
{
    static Game pg;
    CHECK(game_init(&pg, 777, MODE_SURVIVAL) == 0, "a world to pause");
    Pause p = {0};
    CHECK(pause_key(&p, TK_OK) == PAUSE_RESUME, "Enter on the first button resumes");
    CHECK(pause_key(&p, TK_BACK) == PAUSE_RESUME, "Esc / Menu resume");
    CHECK(pause_key(&p, TK_UP) == PAUSE_NOTHING && pause_button(0, p.sel) == PAUSE_QUIT,
          "up from the top wraps to the bottom");
    CHECK(pause_key(&p, TK_DOWN) == PAUSE_NOTHING && p.sel == 0, "and down wraps back");
    static const int want[2][9] = {{PAUSE_RESUME, PAUSE_SAVE, PAUSE_TURNED, PAUSE_TURNED, PAUSE_QUIT, PAUSE_NOTHING, PAUSE_NOTHING, PAUSE_NOTHING, PAUSE_NOTHING},
        {PAUSE_DETAIL, PAUSE_SHADING, PAUSE_SWAY, PAUSE_VIEW, PAUSE_POSITION, PAUSE_DIFFICULTY, PAUSE_MOTES, PAUSE_WIND, PAUSE_TURNED}};
    for (int page = 0; page < 2; page++)
        for (int i = 0; i < 9; i++) {
            if (pause_button(page, i) == PAUSE_NOTHING)
                continue;
            p.page = page, p.sel = i;
            CHECK(pause_key(&p, TK_OK) == want[page][i], "page %d, button %d chooses %d", page, i, want[page][i]);
            CHECK(p.page == (want[page][i] == PAUSE_TURNED ? page ? 0 : i - 1 : page), "and only three of them turn the page");
        }
    CHECK(pause_button(p.page, p.sel) == PAUSE_OPTIONS, "DONE goes back to OPTIONS");
    p.page = 1, p.sel = 3;
    CHECK(pause_key(&p, TK_BACK) == PAUSE_TURNED && !p.page, "Esc leaves the options, not the menu");
    p.message = "SAVED";
    pause_key(&p, TK_DOWN);
    CHECK(p.message == 0, "moving on clears the message");

    /* drawn: over a dimmed frame, and the same again when drawn over itself */
    game_draw(&pg, fb, 2);
    const uint16_t before = pixel(10, 120);
    pause_dim(fb);
    CHECK(pixel(10, 120) != before || before == 0, "the frame is dimmed under the menu");
    p.page = 0, p.sel = 1, p.full_detail = 0, p.message = "SAVED";
    pause_draw(fb, &p, &pg);
    static uint16_t once[SCREEN_W * SCREEN_H];
    memcpy(once, fb, sizeof once);
    pause_draw(fb, &p, &pg);
    CHECK(memcmp(once, fb, sizeof once) == 0, "drawing it again over itself changes nothing");
    /* a change of button and message: drawn over the old, it equals a fresh draw */
    p.sel = 3, p.message = 0, pg.show_info = 1, p.full_detail = 1;
    pause_draw(fb, &p, &pg);
    memcpy(once, fb, sizeof once);
    game_draw(&pg, fb, 2);
    pause_dim(fb);
    pg.show_info = 1;
    pause_draw(fb, &p, &pg);
    /* (show_info changes the world under it, so compare the menu's own strip only) */
    int same = 1;
    for (int y = 54; y < 216; y++)
        for (int x = 70; x < 250; x++)
            same &= once[y * SCREEN_W + x] == fb[y * SCREEN_W + x];
    CHECK(same, "redrawn after a change, the buttons and message equal a fresh draw");
    CHECK(draw_text_width("Enter: choose    Esc: back to the game", 1) <= SCREEN_W - 8, "the key line fits on the screen");
    CHECK(draw_text_width("Corner Shading: OFF", 1) <= 142 && draw_text_width("Save World", 1) <= 90, "the longest button fits");
    /* over the two columns: down and up keep to a side, left and right go to the other */
    p.page = 0, p.sel = 0;
    static const int way[8][2] = {{TK_DOWN, PAUSE_SAVE}, {TK_RIGHT, PAUSE_OPTIONS}, {TK_DOWN, PAUSE_DEEDS}, {TK_UP, PAUSE_SAVE},
                                  {TK_UP, PAUSE_RESUME}, {TK_LEFT, PAUSE_QUIT}, {TK_LEFT, PAUSE_DEEDS}, {TK_LEFT, PAUSE_OPTIONS}};
    for (int i = 0; i < 8; i++)
        CHECK(pause_key(&p, way[i][0]) == PAUSE_NOTHING && pause_button(0, p.sel) == way[i][1], "step %d over the menu: button %d", i, p.sel);
    p.page = 1, p.sel = 1;
    for (int i = 0; i < 3; i++)
        pause_key(&p, TK_DOWN);
    p.page = 2, p.sel = 0, p.group = 0;
    for (int i = 0; i < DEED_GROUPS; i++) {
        pg.deeds[0] = 0x55555555u;
        pause_draw(fb, &p, &pg);
        CHECK(pause_key(&p, i & 1 ? TK_DOWN : TK_RIGHT) == PAUSE_NOTHING, "the next group");
        for (int k = 0; k < DEED_ROWS; k++)
            CHECK(draw_text_width(deed_tells(i * DEED_ROWS + k), 1) < 240 && draw_text_width(deed_name(i * DEED_ROWS + k), 1) < 130 && item_valid(deed_item(i * DEED_ROWS + k)),
                  "deed %d: %s", i * DEED_ROWS + k, deed_name(i * DEED_ROWS + k));
    }
    CHECK(!p.group && pause_key(&p, TK_OK) == PAUSE_TURNED && !p.page && pause_button(0, p.sel) == PAUSE_DEEDS, "round, and back to its button");
    p.page = 1, p.sel = 1;
    for (int i = 0; i < 4; i++)
        pause_key(&p, TK_DOWN);
    CHECK(pause_button(1, p.sel) == PAUSE_DONE, "four down from the right column: Done (%d)", p.sel);
    game_free(&pg);
}

/* Part G: friendly animals. */
/* between two angles, the shorter way */
static int size_diff(int a, int b)
{
    const int d = (a - b) & ANGLE_MASK;
    return d > ANGLE_STEPS / 2 ? ANGLE_STEPS - d : d;
}

static void test_animals(void)
{
    static Game ag;
    CHECK(game_init(&ag, 4242, MODE_SURVIVAL) == 0, "a world for animals");
    World *w = &ag.world;
    ag.clock_off = 1;
    Animals *z = &ag.animals;
    /* a clear stone yard round the player, 21 x 21, open above */
    const int px = FLOOR(ag.player.x), pz = FLOOR(ag.player.z), y0 = 40;
    for (int dx = -10; dx <= 10; dx++)
        for (int dz = -10; dz <= 10; dz++) {
            world_edit(w, px + dx, y0 - 1, pz + dz, B_GRASS);
            for (int y = y0; y < y0 + 6; y++)
                world_edit(w, px + dx, y, pz + dz, B_AIR);
        }
    player_place(&ag.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2);
    ag.player.yaw = 0, ag.player.pitch = -DEG(20);
    animals_reset(z, 1);
    const int i = animals_put(z, A_TUMBLER, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz + 3) + FIX_ONE / 2, DEG(180));
    CHECK(i == 0 && animals_count(z) == 1, "a tumbler put down");
    game_draw(&ag, fb, 2);
    CHECK(render_boxes_drawn >= 10, "it is drawn: %d boxes", render_boxes_drawn);
    long brown = 0;
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W; x++) {
            int r, gr, b;
            unpack565(pixel(x, y), &r, &gr, &b);
            brown += r > 150 && gr > 100 && gr < 190 && b < 130;
        }
    CHECK(brown > 300, "a tumbler-coloured patch on the screen (%ld pixels)", brown);
    /* a wall between: hidden */
    for (int dx = -2; dx <= 2; dx++)
        for (int y = y0; y < y0 + 4; y++)
            world_edit(w, px + dx, y, pz + 2, B_STONE);
    game_draw(&ag, fb, 2);
    CHECK(render_boxes_drawn == 0, "behind a wall it isn't drawn (%d boxes)", render_boxes_drawn);
    for (int dx = -2; dx <= 2; dx++)
        for (int y = y0; y < y0 + 4; y++)
            world_edit(w, px + dx, y, pz + 2, B_AIR);
    /* looked at: it is the target, not the grass behind */
    ag.player.pitch = -DEG(12);
    const Input none = {0};
    game_update(&ag, &none, 20);
    CHECK(ag.animal_at == 0 && !ag.target.hit, "the crosshair is on it");
    /* the wrong food: a note, nothing used */
    ag.inv[ag.slot].item = B_STONE, ag.inv[ag.slot].count = 5;
    Input put = {0};
    put.place_held = 1;
    game_update(&ag, &put, 20);
    CHECK(z->a[0].fed_ms == 0 && ag.inv[ag.slot].count == 5 && ag.note_ms > 0,
          "stone isn't its food: \"%s\"", ag.note);
    /* its food: it eats one and follows */
    ag.inv[ag.slot].item = B_BERRY_BUSH, ag.inv[ag.slot].count = 3;
    for (int k = 0; k < 20; k++)
        game_update(&ag, &none, 20);
    game_update(&ag, &put, 20);
    CHECK(z->a[0].fed_ms > 0 && ag.inv[ag.slot].count == 2 && z->fed_total == 1,
          "fed a berry bush: \"%s\"", ag.note);
    /* walk off 6 blocks: it comes after you */
    ag.player.z -= FIX(6);
    for (int k = 0; k < 150; k++)
        game_update(&ag, &none, 20);
    const fix gap = z->a[0].z - ag.player.z;
    CHECK(gap < FIX(4) && gap > -FIX(4), "it followed (%d/16 blocks off)", gap >> 12);
    CHECK(world_get(w, FLOOR(z->a[0].x), FLOOR(z->a[0].y) - 1, FLOOR(z->a[0].z)) != B_AIR &&
          !block_solid(world_get(w, FLOOR(z->a[0].x), FLOOR(z->a[0].y), FLOOR(z->a[0].z))),
          "standing on the ground, not in it");
    /* struck: it runs off, and the block behind isn't touched */
    ag.player.yaw = heading_to(ag.player.x, ag.player.z, z->a[0].x, z->a[0].z);
    ag.player.pitch = -DEG(25);
    game_update(&ag, &none, 20);
    if (ag.animal_at == 0) {
        Input hit = {0};
        hit.break_held = 1;
        const int edits = world_edit_count(w);
        game_update(&ag, &hit, 20);
        CHECK(z->a[0].flee_ms > 0 && z->a[0].fed_ms == 0 && world_edit_count(w) == edits,
              "struck, it runs off");
    } else {
        CHECK(0, "couldn't aim at the animal to strike it");
    }
    /* wandering for a minute: always on the ground, never inside a block or the water */
    animals_reset(z, 7);
    animals_put(z, A_TUMBLER, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2, 0);
    int bad = 0, moved = 0;
    const fix sx0 = z->a[0].x;
    for (int k = 0; k < 3000 && z->a[0].alive; k++) {
        animals_update(z, w, ag.player.x, ag.player.y, ag.player.z, 0, 20);
        const Animal *a = &z->a[0];
        bad += !block_solid(world_get(w, FLOOR(a->x), FLOOR(a->y) - 1, FLOOR(a->z))) ||
               block_solid(world_get(w, FLOOR(a->x), FLOOR(a->y), FLOOR(a->z)));
        moved |= a->x != sx0;
    }
    CHECK(moved && bad == 0, "wanders a minute on the ground (%d bad frames)", bad);
    /* the yard is grass: new ones come in by themselves, out of sight; far ones go */
    animals_reset(z, 99);
    for (int k = 0; k < 3000; k++)
        animals_update(z, w, ag.player.x, ag.player.y, ag.player.z, 0, 20);
    CHECK(animals_count(z) > 0, "%d came in over a minute", animals_count(z));
    ag.player.x += FIX(200);
    animals_update(z, w, ag.player.x, ag.player.y, ag.player.z, 0, 20);
    CHECK(animals_count(z) == 0, "left far behind, they go");
    game_free(&ag);
}

/* How things move:
 * nothing jumps from one place or speed to another, and all of it comes to rest exactly. */
static void test_motion(void)
{
    static Game mg;
    CHECK(game_init(&mg, 4242, MODE_CREATIVE) == 0, "a world to move in");
    World *w = &mg.world;
    Player *p = &mg.player;
    const Input none = {0};
    mg.clock_off = 1;
    /* a lawn 41 x 41 with a terrace a block up at its far end and a drop behind that */
    const int px = FLOOR(p->x), pz = FLOOR(p->z), y0 = 40;
    for (int dx = -20; dx <= 20; dx++)
        for (int dz = -20; dz <= 20; dz++) {
            world_edit(w, px + dx, y0 - 1, pz + dz, B_GRASS);
            for (int y = y0; y < y0 + 8; y++)
                world_edit(w, px + dx, y, pz + dz, y == y0 && dz >= 9 && dz <= 14 ? B_GRASS : B_AIR);
        }
    player_place(p, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz - 15) + FIX_ONE / 2);
    p->yaw = 0, p->pitch = 0;
    for (int f = 0; f < 20; f++)
        player_update(p, w, &none, 40);
    CHECK(player_eye(p) == P_EYE && p->on_ground, "at rest the eyes are at their height");
    /* off and to a stop: quickly, not at once */
    Input fwd = {0};
    fwd.move_z = 1;
    player_update(p, w, &fwd, 20);
    CHECK(p->vz > 0 && p->vz < FIX(2), "a step begins slower than it goes on (%.2f)", p->vz / 65536.0);
    for (int f = 0; f < 5; f++)
        player_update(p, w, &fwd, 20);
    CHECK(p->vz == FIX_FRAC(4317, 1000), "full walking speed in 0.12 s (%.2f)", p->vz / 65536.0);
    fix lo = FIX(9), hi = 0, most = 0, was = player_eye(p);
    for (int f = 0; f < 40; f++) {
        player_update(p, w, &fwd, 40);
        const fix e = player_eye(p), d = e > was ? e - was : was - e;
        lo = e < lo ? e : lo, hi = e > hi ? e : hi, most = d > most ? d : most, was = e;
    }
    CHECK(hi - lo > FIX_FRAC(4, 100) && hi - lo < FIX_FRAC(8, 100) && most < FIX_FRAC(4, 100),
          "walking, the eyes move %.3f blocks up and down, %.3f a frame at most",
          (hi - lo) / 65536.0, most / 65536.0);
    player_bob = 0;
    CHECK(player_eye(p) == P_EYE, "and not with step sway off");
    player_bob = 1;
    const fix z0 = p->z;
    for (int f = 0; f < 10; f++)
        player_update(p, w, &none, 20);
    CHECK(p->vz == 0 && p->z - z0 < FIX_FRAC(1, 4), "it stops within %.2f blocks", (p->z - z0) / 65536.0);
    CHECK(player_eye(p) == P_EYE && !p->step_amp, "and the eyes are still again");
    /* two taps forward run; letting go ends it */
    player_place(p, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz - 15) + FIX_ONE / 2);
    for (int f = 0; f < 5; f++)
        player_update(p, w, &none, 40);
    player_update(p, w, &fwd, 40), player_update(p, w, &fwd, 40);
    player_update(p, w, &none, 40), player_update(p, w, &none, 40);
    for (int f = 0; f < 8; f++)
        player_update(p, w, &fwd, 40);
    CHECK(p->vz == FIX_FRAC(5612, 1000), "two quick taps: running (%.2f)", p->vz / 65536.0);
    for (int f = 0; f < 10; f++)
        player_update(p, w, &none, 40);
    for (int f = 0; f < 8; f++)
        player_update(p, w, &fwd, 40);
    CHECK(p->vz == FIX_FRAC(4317, 1000), "a tap later: walking again (%.2f)", p->vz / 65536.0);
    /* landing: the eyes dip and come back, never past their height by much */
    player_place(p, w, FIX(px) + FIX_ONE / 2, FIX(y0 + 2), FIX(pz - 5) + FIX_ONE / 2);
    lo = FIX(9), hi = 0;
    for (int f = 0; f < 60; f++) {
        player_update(p, w, &none, 40);
        const fix e = player_eye(p);
        lo = e < lo ? e : lo, hi = e > hi ? e : hi;
    }
    CHECK(lo < P_EYE - FIX_FRAC(5, 100) && lo > P_EYE - FIX_FRAC(30, 100) && hi <= P_EYE + FIX_FRAC(1, 100) &&
          player_eye(p) == P_EYE, "landing dips the eyes %.2f, then they are still", (P_EYE - lo) / 65536.0);
    /* just past an edge a jump still counts */
    player_place(p, w, FIX(px) + FIX_ONE / 2, FIX(y0 + 1), FIX(pz + 14) + FIX_ONE / 2);
    for (int f = 0; f < 5; f++)
        player_update(p, w, &none, 20);
    for (int f = 0; f < 60 && p->on_ground; f++)
        player_update(p, w, &fwd, 20);
    Input hop = fwd;
    hop.jump = 1;
    const int off = !p->on_ground;
    player_update(p, w, &hop, 20);
    CHECK(off && p->vy > FIX(7), "a jump a moment after the edge (%.1f up)", p->vy / 65536.0);
    for (int f = 0; f < 60; f++)
        player_update(p, w, &none, 20);
    /* turning by key, at 20 and 50 ms a frame: the same, and it ends exactly */
    int turned[2], after = 0;
    for (int k = 0; k < 2; k++) {
        const int ms = k ? 50 : 20;
        Input turn = {0};
        turn.turn_x = 1;
        p->yaw = 0;
        player_update(p, w, &turn, ms);
        CHECK(p->yaw < DEG(3), "a turn begins gently (%d steps in %d ms)", p->yaw, ms);
        for (int t = ms; t < 1000; t += ms)
            player_update(p, w, &turn, ms);
        for (int f = 0; f < 5; f++)
            player_update(p, w, &none, 40);
        turned[k] = p->yaw;
        player_update(p, w, &none, 40);
        after |= p->yaw != turned[k];
    }
    CHECK(turned[0] > DEG(115) && turned[0] < DEG(140) && size_diff(turned[0], turned[1]) < DEG(6) && !after,
          "a second's turn: %d and %d degrees, then still", turned[0] * 360 / ANGLE_STEPS,
          turned[1] * 360 / ANGLE_STEPS);

    /* the hand: still at rest; a swing, a put and a change begin and end there */
    animals_reset(&mg.animals, 3);
    for (int f = 0; f < 40; f++)
        mg.animals.spawn_ms = 0, game_update(&mg, &none, 40);
    const uint32_t rest = hand_key(&mg.hand);
    int moved = 0;
    for (int f = 0; f < 500; f++)
        mg.animals.spawn_ms = 0, game_update(&mg, &none, 40), moved += hand_key(&mg.hand) != rest;
    CHECK(!moved, "20 s at rest the hand is still (%d frames it moved)", moved);
    for (int act = HAND_SWING; act <= HAND_PUT; act++) {
        hand_do(&mg.hand, act);
        moved = 0;
        for (int f = 0; f < 12; f++)
            game_update(&mg, &none, 40), moved += hand_key(&mg.hand) != rest;
        CHECK(moved >= 4 && moved <= 7 && hand_key(&mg.hand) == rest,
              "%s: %d frames, then at rest", act == HAND_SWING ? "a swing" : "a put", moved);
    }
    Input next = {0};
    next.hotbar_delta = 1;
    game_update(&mg, &next, 40);
    CHECK(mg.hand.item == B_STONE && mg.hand.down > 0, "another slot: the old block goes down");
    for (int f = 0; f < 10; f++)
        game_update(&mg, &none, 40);
    CHECK(mg.hand.item == B_COBBLE && !mg.hand.down && !mg.hand.x && !mg.hand.y, "the new one is up");
    /* every item, in every part of a swing and at the edges of its sway: drawn, on the screen
     * only (the memory checker watches), and something of it shows at rest */
    int unseen = 0;
    static uint16_t guard[SCREEN_W * (SCREEN_H + 2)];
    int spilt = 0;
    for (int item = 0; item < I_END; item++) {
        if (item && !item_valid(item))
            continue;
        for (int i = 0; i < SCREEN_W * (SCREEN_H + 2); i++)
            guard[i] = 0x1234;
        Hand h;
        hand_reset(&h, p, item);
        hand_draw(guard + SCREEN_W, &h);
        int seen = 0;
        for (int i = 0; i < SCREEN_W * (SCREEN_H + 2); i++)
            seen += guard[i] != 0x1234;
        unseen += seen < 600;
        for (int k = 0; k < 40; k++) {
            h.x = (k % 5 - 2) * 400, h.y = (k % 7 - 3) * 500, h.roll = DEG(k * 9 - 180);
            hand_draw(guard + SCREEN_W, &h);
        }
        for (int i = 0; i < SCREEN_W; i++)
            spilt += guard[i] != 0x1234 || guard[SCREEN_W * (SCREEN_H + 1) + i] != 0x1234;
    }
    CHECK(!unseen && !spilt, "every item shows in the hand (%d don't), none past the screen (%d)", unseen, spilt);

    /* breaking: chips, gone in a second */
    p->pitch = -DEG(40);
    Input hit = {0};
    hit.break_held = 1;
    game_update(&mg, &none, 40);
    game_update(&mg, &hit, 40);
    RBox chips[CHIPS_MAX];
    const int flying = chips_boxes(&mg.chips, chips, CHIPS_MAX);
    for (int f = 0; f < 25; f++)
        game_update(&mg, &none, 40);
    CHECK(flying >= 6 && chips_boxes(&mg.chips, chips, CHIPS_MAX) == 0, "%d chips off a block, then none", flying);

    /* the animals: two minutes of wandering over the terrace, now and then struck or fed.
     * From one 40 ms frame to the next none turns, moves or rises further than it may (they
     * used to turn round, and go up a block, between two frames) */
    static RBox a0[ANIMAL_BOXES], a1[ANIMAL_BOXES];
    for (int kind = 0; kind < A_KINDS; kind++) {
        if (animal_drifts(kind) || kind == A_PARROT || kind == A_BEE)
            continue;                   /* (test_new_beasts, test_sea, test_pets, test_bees) */
        const fix most_a_frame = kind == A_WOLF || kind == A_CAT ? FIX_FRAC(24, 100) : animal_horse(kind) ? FIX_FRAC(26, 100) : FIX_FRAC(22, 100);
        w->realm = REALM_SURFACE;
        Animals *z = &mg.animals;
        animals_reset(z, 11 + (uint32_t)kind);
        animals_put(z, kind, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz + 7) + FIX_ONE / 2, 0);
        int turn = 0, bad = 0, still = 0, climbs = 0;
        fix far = 0, up = 0;
        animals_boxes(z, a0, ANIMAL_BOXES);
        for (int f = 0; f < 3000 && z->a[0].alive; f++) {
            const Animal b = z->a[0];
            if (f % 500 == 250)
                animals_scare(z, 0, b.x + FIX_ONE, b.z + FIX_ONE / 3);
            if (f % 500 == 400)
                animals_feed(z, 0, animal_food(kind)), z->a[0].fed_ms = 3000, z->a[0].kept = 0;     /* (a pet leaps to your side) */
            z->spawn_ms = 0;
            animals_update(z, w, FIX(px), FIX(y0), FIX(pz + 5), 0, 40);
            const Animal *a = &z->a[0];
            animals_boxes(z, a1, ANIMAL_BOXES);
            const int t = size_diff(a->yaw, b.yaw);
            const fix mx = a->x > b.x ? a->x - b.x : b.x - a->x, mz = a->z > b.z ? a->z - b.z : b.z - a->z;
            const fix my = a1[0].y > a0[0].y ? a1[0].y - a0[0].y : a0[0].y - a1[0].y;
            turn = t > turn ? t : turn, far = mx > far ? mx : mz > far ? mz : far, up = my > up ? my : up;
            climbs += a->y != b.y;
            still += !memcmp(a0, a1, sizeof a0);
            bad += !block_solid(world_get(w, FLOOR(a->x), FLOOR(a->y) - 1, FLOOR(a->z))) ||
                   block_solid(world_get(w, FLOOR(a->x), FLOOR(a->y), FLOOR(a->z)));
            memcpy(a0, a1, sizeof a0);
        }
        printf("  %s: %d degrees, %.2f blocks along, %.2f up in a frame at most; %d steps up or down; "
               "quite still in %d of 3000 frames\n", animal_name(kind), turn * 360 / ANGLE_STEPS,
               far / 65536.0, up / 65536.0, climbs, still);
        CHECK(z->a[0].alive && !bad, "%s stays on the ground (%d bad frames)", animal_name(kind), bad);
        CHECK(turn <= DEG(42) && far < most_a_frame && up < FIX_FRAC(45, 100) && still > 300,
              "%s moves without a jump, and rests (%d, %.2f, %.2f, %d)", animal_name(kind), turn * 360 / ANGLE_STEPS, far / 65536.0, up / 65536.0, still);
    }
    w->realm = REALM_SURFACE;
    /* how they are built: standing on the ground, as tall as they are picked, skins that are */
    for (int kind = 0; kind < A_KINDS; kind++) {
        Animals *z = &mg.animals;
        animals_reset(z, 5);
        animals_put(z, kind, FIX(px), FIX(y0), FIX(pz), 0);
        const int n = animals_boxes(z, a0, ANIMAL_BOXES);
        fix low = FIX(99), high = -FIX(99);
        int odd = 0, tilted = 0;
        for (int i = 0; i < n; i++) {
            low = a0[i].y - a0[i].hy < low ? a0[i].y - a0[i].hy : low;
            high = a0[i].y + a0[i].hy > high ? a0[i].y + a0[i].hy : high;
            odd += a0[i].skin >= SKINS || a0[i].front >= SKINS, tilted += a0[i].tilt != (a0[i].pic->tilt & ANGLE_MASK);
        }
        fix hit = 0;            /* the highest a level look from in front still meets it */
        fix at;
        for (fix y = 0; y < FIX(3); y += FIX_ONE / 32)
            if (animals_pick(z, FIX(px), FIX(y0) + y, FIX(pz) - FIX(3), 0, 0, FIX_ONE, FIX(5), &at) >= 0)
                hit = y;
        const int legs = !animal_drifts(kind) && kind != A_BEE;      /* (they stand on none) */
        CHECK(n >= (animal_fish(kind) ? 4 : 6) && !odd && (!tilted || !legs) && (!legs || (low - FIX(y0) >= -FIX_FRAC(1, 16) && low - FIX(y0) <= FIX_FRAC(1, 16))) &&
              high - FIX(y0) - hit < FIX_FRAC(4, 16) && hit - (high - FIX(y0)) < FIX_FRAC(4, 16),
              "%s: %d boxes from %.2f to %.2f up, met to %.2f", animal_name(kind), n,
              (low - FIX(y0)) / 65536.0, (high - FIX(y0)) / 65536.0, hit / 65536.0);
    }
    game_free(&mg);
}

static void test_hollow(void)
{
    static Game hg, lg;
    CHECK(game_init(&hg, 31337, MODE_SURVIVAL) == 0, "a world with a way to the Netherglow");
    World *w = &hg.world;
    hg.clock_off = 1;
    still_frames(&hg, 500);                       /* settle on the ground */
    const int sx = FLOOR(hg.player.x), sy = FLOOR(hg.player.y), sz = FLOOR(hg.player.z);
    make_ring(&hg);
    world_edit(w, sx + 4, sy, sz, B_LANTERN);     /* a surface change to keep */
    CHECK(game_in_ring(&hg) && hg.player.on_ground, "standing in a ring of rift stones");
    still_frames(&hg, RIFT_MS - 200);
    CHECK(!hg.travelling && hg.rift_ms > 0 && w->realm == REALM_SURFACE, "the rift is opening");
    still_frames(&hg, 200);             /* (the frame after, you go) */
    CHECK(hg.travelling, "after %d ms it is open", RIFT_MS);
    game_draw(&hg, fb, 2);
    {   /* dark earth all over, its words in the middle */
        int bright = 0, edge = 0;
        for (int k = 0; k < SCREEN_W * SCREEN_H; k++)
            if ((fb[k] >> 5 & 63) > 30)
                bright++, edge += k / SCREEN_W < 90 || k / SCREEN_W > 140;
        CHECK(bright > 100 && !edge, "the loading screen shows (%d bright, %d outside its words)", bright, edge);
    }
    still_frames(&hg, 50);
    CHECK(w->realm == REALM_HOLLOW && !hg.travelling && hg.has_ring && hg.ring_x == sx &&
          hg.ring_z == sz && hg.ring_y == sy, "in the Netherglow, the way back remembered");
    CHECK(game_in_ring(&hg), "arrived standing in a ring");
    still_frames(&hg, 3000);
    CHECK(w->realm == REALM_HOLLOW && hg.rift_ms == 0, "it doesn't send you straight back");

    /* what the Netherglow is made of, over the whole window (made in full first: a trip makes
     * only the nearest chunks, the rest come one a frame) */
    world_stream(w, FLOOR(hg.player.x), FLOOR(hg.player.z), SLOTS * SLOTS);
    long found[S_END] = {0};
    int x0 = FLOOR(hg.player.x) - WORLD_XZ / 2 + 8, z0 = FLOOR(hg.player.z) - WORLD_XZ / 2 + 8;
    int sky = 0, wet_floor = 0;
    for (int x = x0; x < x0 + WORLD_XZ - 16; x++)
        for (int z = z0; z < z0 + WORLD_XZ - 16; z++) {
            for (int y = 0; y < WORLD_H; y++)
                found[world_get(w, x, y, z)]++;
            sky += world_get(w, x, WORLD_H - 1, z) == B_AIR;
            wet_floor += world_get(w, x, 0, z) == B_AIR;
        }
    static const uint8_t own[] = {B_CINDER, B_GLOAM, B_GLOW_MOSS, B_GLOWCAP_STALK, B_GLOWCAP,
                                  B_GLOWWATER, B_BONE, B_RIFT_STONE, B_UMBRITE_ORE, B_RUIN_BRICKS};
    for (unsigned i = 0; i < sizeof own; i++)
        CHECK(found[own[i]] > 0, "the Netherglow has %s (%ld)", BLOCK_NAMES[own[i]], found[own[i]]);
    CHECK(found[B_GRASS] == 0 && found[B_WATER] == 0 && found[B_LOG] == 0 && found[B_SAND] == 0,
          "and nothing of the surface's");
    CHECK(sky == 0 && wet_floor == 0, "rock above and below everywhere (%d open tops)", sky);
    CHECK(world_underground(w, FLOOR(hg.player.x), 30, FLOOR(hg.player.z)), "all underground");
    printf("  Netherglow window: air %ld, glowcaps %ld, bone %ld, umbrite %ld, glowwater %ld\n",
           found[B_AIR], found[B_GLOWCAP], found[B_BONE], found[B_UMBRITE_ORE], found[B_GLOWWATER]);
    /* the same seed makes the same Netherglow, chunk for chunk */
    const uint32_t made = world_checksum(w);
    worldgen_at(w, w->seed, FLOOR(hg.player.x), FLOOR(hg.player.z));
    world_stream(w, FLOOR(hg.player.x), FLOOR(hg.player.z), SLOTS * SLOTS);
    CHECK(world_checksum(w) == made, "made again, the Netherglow is the same");

    /* it is drawn dim and violet, with glowing blocks bright */
    Camera c = game_camera(&hg);
    render_world(fb, w, &c, 2, -1);
    long sum = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        sum += (fb[i] & 31) - (fb[i] >> 11);
    CHECK(sum > 0, "the Netherglow looks more violet than red (%ld)", sum);

    /* umbrite: needs an iron pick, makes the quickest pick */
    CHECK(block_needs(B_UMBRITE_ORE) == 3 && item_drop(B_UMBRITE_ORE, 0, 0, 0) == I_UMBRITE &&
          break_ms(B_STONE, I_UMBRITE_PICK) < break_ms(B_STONE, I_IRON_PICK) &&
          item_pick(I_UMBRITE_PICK) == 4, "umbrite and its pick");
    int rift_recipe = 0, pick_recipe = 0;
    for (int i = 0; i < RECIPE_COUNT; i++)
        rift_recipe |= RECIPES[i].item == B_RIFT_STONE, pick_recipe |= RECIPES[i].item == I_UMBRITE_PICK;
    CHECK(rift_recipe && pick_recipe, "recipes for rift stone and the umbrite pick");

    /* a change in the Netherglow, then saved and loaded there: both realms come back */
    const int hx = FLOOR(hg.player.x) + 3, hz = FLOOR(hg.player.z);
    const int hy = FLOOR(hg.player.y) + 1;
    world_edit(w, hx, hy, hz, B_GLOWCAP);
    const long size = save_size(&hg);
    uint8_t *buf = malloc((size_t)size);
    const long len = save_write(&hg, buf);
    SaveInfo info;
    CHECK(len == size && save_check(buf, len, &info) == 0 && info.realm == REALM_HOLLOW &&
          info.has_ring && info.ring_x == sx && info.ring_y == sy && info.ring_z == sz,
          "a save made in the Netherglow says so");
    CHECK(game_load(&lg, buf, len) == 0 && lg.world.realm == REALM_HOLLOW &&
          world_get(&lg.world, hx, hy, hz) == B_GLOWCAP && lg.has_ring && lg.ring_y == sy,
          "and loads there, with its changes");
    CHECK(world_edit_count(&lg.world) == world_edit_count(w), "every change kept (%d, %d)",
          world_edit_count(&lg.world), world_edit_count(w));
    buf[116] = 2;
    CHECK(save_check(buf, len, &info) == -1, "a bad realm byte is refused");
    free(buf);

    /* back: step out of the ring and in again */
    lg.clock_off = 1;
    lg.player.x += FIX(2);
    still_frames(&lg, 200);
    lg.player.x -= FIX(2);
    still_frames(&lg, RIFT_MS + 200);
    CHECK(lg.world.realm == REALM_SURFACE && FLOOR(lg.player.x) == sx &&
          FLOOR(lg.player.z) == sz && world_get(&lg.world, sx + 4, sy, sz) == B_LANTERN,
          "back on the surface in the ring, its changes still there");
    CHECK(!game_in_ring(&lg) || lg.rift_armed == 0, "and not sent straight back");
    game_free(&lg);
    game_free(&hg);
    render_set_realm(REALM_SURFACE);
}

static void test_caves(World *w, int x0, int z0)
{
    long differ = 0, total = 0;
    int spots = 0;
    static uint16_t early[SCREEN_W * SCREEN_H];
    /* 1c: the cave table is built after the first frame, a little on each quiet frame, and
     * all at once when a frame is underground first */
    render_set_realm(REALM_HOLLOW);
    render_set_realm(REALM_SURFACE);            /* (cave table to be built again) */
    const Camera sky = {FIX(x0 + WORLD_XZ / 2), FIX(WORLD_H - 2), FIX(x0 + WORLD_XZ / 2), 0, -DEG(30), 0};
    render_world(fb, w, &sky, 2, -1);
    const int after_one = render_cave_ready();
    int quiet = 1;
    for (; quiet < 60 && !render_cave_ready(); quiet++)
        render_world(fb, w, &sky, 2, -1);
    CHECK(!after_one && render_cave_ready() && quiet <= 48,
          "cave table built after the first frame, in %d open-air frames", quiet);
    int cave_checked = 0;
    for (int x = x0 + 8; x < x0 + WORLD_XZ - 8 && spots < 12; x += 11)
        for (int z = z0 + 8; z < z0 + WORLD_XZ - 8 && spots < 12; z += 13)
            for (int y = 3; y < 30; y++) {
                if (!block_solid(world_get(w, x, y - 1, z)) || world_get(w, x, y, z) != B_AIR ||
                    world_get(w, x, y + 2, z) != B_AIR || world_get(w, x + 3, y + 1, z) != B_AIR ||
                    !world_underground(w, x, y + 1, z))
                    continue;
                spots++;
                if (!cave_checked) {    /* underground before the cave table was built */
                    Camera c = {FIX(x) + FIX_ONE / 3, FIX(y) + P_EYE, FIX(z) + FIX_ONE * 2 / 3,
                                DEG(30), DEG(-20), 0};
                    render_set_realm(REALM_HOLLOW);
                    render_set_realm(REALM_SURFACE);
                    render_world(fb, w, &sky, 2, -1);       /* a few halves built */
                    render_world(fb, w, &sky, 2, -1);
                    render_world(early, w, &c, 2, -1);      /* the rest at once, here */
                    const int ready_then = render_cave_ready();
                    render_world(fb, w, &c, 2, -1);
                    int same = 1;
                    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
                        same &= fb[i] == early[i];
                    CHECK(ready_then && same, "underground first: the cave table built at once, "
                          "the same picture");
                    cave_checked = 1;
                }
                for (int v = 0; v < 12; v++) {
                    Camera c = {FIX(x) + FIX_ONE / 3, FIX(y) + P_EYE, FIX(z) + FIX_ONE * 2 / 3,
                                (v * 700 + spots * 91) & ANGLE_MASK, DEG(-40) + (v % 4) * DEG(25), 0};
                    render_fill = 0, render_skip_empty = 0;
                    render_world(slow, w, &c, 1 + v % 2, -1);
                    render_skip_empty = 1;
                    render_world(fb, w, &c, 1 + v % 2, -1);
                    render_fill = 1;
                    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
                        differ += fb[i] != slow[i];
                    total += SCREEN_W * SCREEN_H;
                }
                break;
            }
    CHECK(spots >= 8 && !differ, "caves: the cave loop draws the same (%ld of %ld "
          "pixels differ, %d caves)", differ, total, spots);
}

/* What the maps of empty stretches say (world.h: bare, gaps) against the blocks themselves, all over
 * the window: how many columns and patches are wrong. */
static void stretches_wrong(const World *w, int *columns, int *patches, int *wet)
{
    const int n = 1 << FINEST_LOG;
    *columns = *patches = *wet = 0;
    for (int x = 0; x < WORLD_XZ; x++)
        for (int z = 0; z < WORLD_XZ; z++) {
            const uint8_t *const b = &w->blocks[WIDX(x, 0, z)];
            const int v = w->bare[COL_IDX(x, z)], lo = v & 0x7F, len = v >> 8, pond = v & BARE_WET;
            int top = WORLD_H, most = 0, bad = lo + len > WORLD_H;
            while (top && !b[top - 1])
                top--;
            for (int y = lo; y < lo + len && !bad; y++)
                bad |= b[y] && !(pond && b[y] == B_WATER);
            for (int y = 0, run = 0; y < top; y++)
                run = b[y] ? 0 : run + 1, most = run > most ? run : most;
            if (pond)                              /* from the bottom of the water up */
                bad |= !top || b[top - 1] != B_WATER || lo + len != WORLD_H || (lo && (!b[lo - 1] || b[lo - 1] == B_WATER));
            else
                bad |= (top && b[top - 1] == B_WATER) || len != (most ? most : WORLD_H - top);
            *columns += bad, *wet += pond != 0;
        }
    for (int x = 0; x < WORLD_XZ && w->realm != REALM_SURFACE; x += n)
        for (int z = 0; z < WORLD_XZ; z += n) {
            const int v = w->gaps[TOP_IDX(TOP_LEVELS - 1, x, z)], lo = v & 0xFF, hi = v >> 8;
            int most = 0, run = 0, bad = hi > WORLD_H || lo > hi;
            for (int y = 0; y < WORLD_H; y++) {
                int full = 0;
                for (int k = 0; k < n * n; k++)
                    full |= w->blocks[WIDX(x + k / n, y, z + k % n)];
                run = full ? 0 : run + 1, most = run > most ? run : most;
                bad |= full && y >= lo && y < hi;
            }
            *patches += bad || hi - lo != most;
        }
}

static void test_stretches(void)
{
    static Game sg;
    CHECK(game_init(&sg, 4242, MODE_CREATIVE) == 0, "a world for its empty stretches");
    World *const w = &sg.world;
    static const int REALMS[] = {REALM_SURFACE, REALM_HOLLOW, REALM_EMBER, REALM_DEEPS, REALM_SURFACE};
    int seas = 0;
    for (int i = 0; i < (int)(sizeof REALMS / sizeof *REALMS); i++) {
        if (w->realm != REALMS[i])
            world_to_realm(w, REALMS[i]), world_forget_window(w);
        const int x = 40 + 300 * i, z = 70 - 200 * i;
        world_stream(w, x, z, SLOTS * SLOTS);
        int columns, patches, wet, columns2, patches2, wet2;
        stretches_wrong(w, &columns, &patches, &wet);
        uint32_t h = 77u + (uint32_t)i;            /* then dig, build and pour all over */
        for (int k = 0; k < 6000; k++) {
            h = h * 1664525u + 1013904223u;
            static const Block PUT[] = {B_AIR, B_AIR, B_STONE, B_WATER, B_AIR, B_DIRT, S_FENCE, B_AIR};
            world_set(w, x + (int)(h >> 8 & 63) - 32, (int)(h >> 14 & 63), z + (int)(h >> 20 & 63) - 32, PUT[h >> 26 & 7]);
        }
        stretches_wrong(w, &columns2, &patches2, &wet2);
        seas += wet2 > 0;
        CHECK(!columns && !patches && !columns2 && !patches2, "realm %d: the empty stretches are the blocks' own (%d columns and %d "
              "patches wrong; %d and %d after changes)", REALMS[i], columns, patches, columns2, patches2);
    }
    CHECK(seas >= 2, "some of them over water");
    game_free(&sg);
}

/* The window's columns: x0 <= x < x0 + WORLD_XZ, likewise z. */
static void window_of(const World *w, int *x0, int *z0)
{
    *x0 = *z0 = 0;
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++) {
            if (!i && !k) {
                *x0 = w->slot_cx[0][0] * CHUNK, *z0 = w->slot_cz[0][0] * CHUNK;
                continue;
            }
            if (w->slot_cx[i][k] * CHUNK < *x0) *x0 = w->slot_cx[i][k] * CHUNK;
            if (w->slot_cz[i][k] * CHUNK < *z0) *z0 = w->slot_cz[i][k] * CHUNK;
        }
}

/* Is every column within reach of a ray made, around (x, z)? The rays go as far as
 * render_view says, and that must be VIEW_SURE or more. */
static int view_made(const World *w, int x, int z)
{
    const int v = render_view(w, FIX(x) + FIX_ONE / 2, FIX(z) + FIX_ONE / 2, VIEW_BLOCKS);
    if (v < VIEW_SURE)
        return 0;
    const int r = v;
    for (int dx = -r; dx <= r; dx++)
        for (int dz = -r; dz <= r; dz++)
            if (dx * dx + dz * dz <= r * r && !world_loaded(w, x + dx, z + dz))
                return 0;
    return 1;
}

/* 1a: a window made near the player first keeps ahead of anyone walking. Walk (diagonally,
 * the fastest, with slack: 7 blocks a second) at a slow 12 frames a second, a chunk a frame
 * as game_update streams, in eight directions out from a fresh window: rays must never
 * reach an unmade chunk. */
static void test_near_first(World *w)
{
    int bad = 0, frames = 0, whole = 0;
    for (int dir = 0; dir < 8; dir++) {
        const int sx = 3000 + dir * 2000, sz = -4000;
        worldgen_at(w, 99, sx, sz);
        bad += !view_made(w, sx, sz);
        const fix step = FIX_FRAC(7, 12);
        const int ang = dir * 512;
        fix x = FIX(sx), z = FIX(sz);
        for (int f = 0; f < 12 * 40; f++, frames++) {     /* 40 s: 280 blocks */
            x += fmul(step, fsin(ang)), z += fmul(step, fcos(ang));
            world_stream(w, FLOOR(x), FLOOR(z), 1);
            bad += !view_made(w, FLOOR(x), FLOOR(z));
        }
        /* the long view of a sharpened picture: there about a second after stopping */
        for (int f = 0; f < 20; f++)
            world_stream(w, FLOOR(x), FLOOR(z), 1);
        whole += render_view(w, x, z, VIEW_BLOCKS) == VIEW_BLOCKS;
    }
    CHECK(whole == 8, "stopped after a walk, the long view is whole after 20 frames (%d of 8)", whole);
    CHECK(!bad, "walking from a fresh window, rays always find their chunks made (%d of %d "
          "frames short)", bad, frames);
}

/* A frame's share (world_stream max 1) is half a chunk beyond 64
 * blocks; the halves make the same world, and a half-made chunk is never readable. */
static int loaded_chunks(const World *w)
{
    int n = 0;                         /* slots holding a chunk, readable by world_loaded */
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            n += w->slot_cx[i][k] != NO_CHUNK &&
                 world_loaded(w, w->slot_cx[i][k] * CHUNK, w->slot_cz[i][k] * CHUNK);
    return n;
}

static void test_halves(World *w)
{
    const int x = 9000, z = -3000;
    worldgen_at(w, 4242, x, z);
    world_stream(w, x, z, SLOTS * SLOTS);
    const uint32_t whole = world_checksum(w);

    worldgen_at(w, 4242, x, z);
    int calls = 0, halves = 0, counted = 1, most = 0;
    for (;;) {
        const uint32_t made = w->chunks_made;
        world_stream(w, x, z, 1);
        calls++;
        const int busy = world_stream_busy(w);
        halves += busy;
        counted &= loaded_chunks(w) == (int)w->chunks_made;   /* the half one isn't loaded */
        most = w->chunks_made - made > (uint32_t)most ? (int)(w->chunks_made - made) : most;
        if ((w->chunks_made == made && !busy) || calls > 2000)
            break;
    }
    CHECK(world_checksum(w) == whole && halves == SLOTS * SLOTS - 81 && counted && most == 1,
          "half a chunk a frame beyond 64 blocks: %d halves for %d chunks, the same world, "
          "never readable half made", halves, SLOTS * SLOTS - 81);

    /* a half dropped by a new window, or by another world using the tables, is made again */
    World other;
    CHECK(world_alloc(&other) == 0, "a second world");
    worldgen_at(w, 4242, x, z);
    world_stream(w, x, z, 1);
    worldgen_at(&other, 77, -500, 800);
    int busy_other = 0;
    for (int i = 0; i < 9; i++) {
        world_stream(&other, -500, 800, 1);
        busy_other |= world_stream_busy(&other);
    }
    world_stream(w, x, z, SLOTS * SLOTS);
    const int same_after_other = world_checksum(w) == whole;
    worldgen_at(w, 4242, x + 4000, z);
    world_stream(w, x + 4000, z, 1);
    const int was_busy = world_stream_busy(w);
    worldgen_at(w, 4242, x, z);
    world_stream(w, x, z, SLOTS * SLOTS);
    CHECK(same_after_other && busy_other && was_busy && world_checksum(w) == whole,
          "a dropped half is made again whole: the same world");
    world_free(&other);
}

static void test_worldgen(World *w)
{
    worldgen(w, 1234);
    uint32_t a = world_checksum(w);
    worldgen(w, 1234);
    CHECK(world_checksum(w) == a, "same seed, same world");
    worldgen(w, 1235);
    CHECK(world_checksum(w) != a, "different seed, different world");
    /* start-up makes only the nearest chunks: all within 64
     * blocks, wherever in its chunk the player stands ... */
    int near = 1;
    for (int dx = -64; dx <= 64; dx++)
        for (int dz = -64; dz <= 64; dz++)
            if (dx * dx + dz * dz <= 64 * 64)
                near &= world_loaded(w, w->spawn_x + dx, w->spawn_z + dz);
    CHECK(near && w->chunks_made == 81, "a new world makes the 81 chunks within 64 blocks "
          "first (%u made)", (unsigned)w->chunks_made);
    /* ... and the rest one a frame; here all at once, for the checks of the whole window */
    world_stream(w, w->spawn_x, w->spawn_z, SLOTS * SLOTS);

    int x0, z0;
    window_of(w, &x0, &z0);
    int whole = 1;
    for (int x = x0; x < x0 + WORLD_XZ; x += CHUNK)
        for (int z = z0; z < z0 + WORLD_XZ; z += CHUNK)
            whole &= world_loaded(w, x, z);
    CHECK(whole && w->chunks_made == SLOTS * SLOTS, "the whole window is made (%u chunks)",
          (unsigned)w->chunks_made);
    long counts[S_END] = {0};
    int bad_bottom = 0, bad_water = 0, low = WORLD_H, high = 0;
    for (int x = x0; x < x0 + WORLD_XZ; x++)
        for (int z = z0; z < z0 + WORLD_XZ; z++) {
            bad_bottom += world_get(w, x, 0, z) == B_AIR;
            int water_top = -1;
            for (int y = 0; y < WORLD_H; y++) {
                Block b = world_get(w, x, y, z);
                counts[b]++;
                if (b == B_WATER && y > SEA_LEVEL)
                    water_top = y;
            }
            /* water above the sea only in wells, which have a stone rim beside the top */
            bad_water += water_top >= 0 && world_get(w, x - 1, water_top + 1, z) != B_COBBLE && !village_at(1235, x, z);
            int g = world_ground(w, x, z);
            low = g < low ? g : low;
            high = g > high ? g : high;
        }
    long cols = (long)WORLD_XZ * WORLD_XZ;
    CHECK(bad_bottom > cols / 50 && bad_bottom < cols / 5, "the bottom layer is open where caves run on down (%d holes)", bad_bottom);
    CHECK(!bad_water, "no water above sea level but in wells and villages (%d)", bad_water);
    CHECK(counts[B_WATER] > cols / 40 && counts[B_GRASS] > cols / 4,
          "some lakes and plenty of grass: water %ld grass %ld", counts[B_WATER], counts[B_GRASS]);
    CHECK(counts[B_LOG] > 300 && counts[B_LEAVES] + counts[B_NEEDLES] > counts[B_LOG],
          "trees: logs %ld leaves %ld needles %ld", counts[B_LOG], counts[B_LEAVES],
          counts[B_NEEDLES]);
    CHECK(counts[B_COAL_ORE] > 1000 && counts[B_IRON_ORE] > 300 && counts[B_COPPER_ORE] > 300 &&
          counts[B_AMBER_ORE] > 100 && counts[B_CRYSTAL_ORE] > 20 &&
          counts[B_AMBER_ORE] < counts[B_COAL_ORE] && counts[B_CRYSTAL_ORE] < counts[B_AMBER_ORE],
          "ore: coal %ld iron %ld copper %ld amber %ld crystal %ld", counts[B_COAL_ORE],
          counts[B_IRON_ORE], counts[B_COPPER_ORE], counts[B_AMBER_ORE], counts[B_CRYSTAL_ORE]);
    CHECK(counts[B_SLATE] > cols * 4 && counts[B_GRAVEL] > 0 && counts[B_SAND] > 0,
          "deep slate %ld, gravel %ld, sand %ld", counts[B_SLATE], counts[B_GRAVEL], counts[B_SAND]);
    CHECK(low >= -1 /* (down a ravine) */ && high <= WORLD_H - 6 && high - low >= 15, "ground from %d to %d", low, high);
    printf("  world 1235 window at %d,%d: ground %d-%d, water %ld, grass %ld, snow %ld, "
           "sand %ld, logs %ld, bricks %ld, cobble %ld, air %ld\n", x0, z0, low, high,
           counts[B_WATER], counts[B_GRASS], counts[B_SNOW], counts[B_SAND], counts[B_LOG],
           counts[B_BRICKS] + counts[B_MOSSY_BRICKS], counts[B_COBBLE], counts[B_AIR]);
    /* caves: air below the ground, and big open spaces */
    long caves = 0;
    for (int x = x0; x < x0 + WORLD_XZ; x++)
        for (int z = z0; z < z0 + WORLD_XZ; z++) {
            int g = world_ground(w, x, z);
            for (int y = 1; y < g - 3; y++)
                caves += world_get(w, x, y, z) == B_AIR;
        }
    CHECK(caves > cols / 2, "caves carved underground: %ld blocks of air", caves);
    fix sx, sy, sz;
    world_spawn(w, &sx, &sy, &sz);
    CHECK(world_get(w, FLOOR(sx), FLOOR(sy) - 1, FLOOR(sz)) == B_GRASS &&
          world_get(w, FLOOR(sx), FLOOR(sy), FLOOR(sz)) == B_AIR, "spawn stands on grass");
    test_caves(w, x0, z0);
    test_skipping(w, sx, sy, sz);
    test_moving(w, sx, sy, sz);
    worldgen(w, 1235);                  /* (that changed some blocks) */

    /* a chunk made again comes out the same, whatever was made before it */
    const int cx = chunk_of(FLOOR(sx)) + 3, cz = chunk_of(FLOOR(sz)) - 2;
    uint32_t c1 = world_chunk_checksum(w, cx, cz);
    worldgen_chunk(w, cx, cz);
    CHECK(world_chunk_checksum(w, cx, cz) == c1, "a chunk made again is the same");
    worldgen(w, 1235);

    /* walking away and back: the land is the same, and your changes are still there */
    const int bx = cx * CHUNK + 5, bz = cz * CHUNK + 9, by = world_ground(w, bx, bz);
    world_edit(w, bx, by, bz, B_BRICKS);
    world_edit(w, bx, by + 1, bz, B_BRICKS);
    world_edit(w, bx, by + 1, bz, B_ICE);
    CHECK(world_edit_count(w) == 2, "two changed blocks kept (%d)", world_edit_count(w));
    const uint32_t with_edit = world_chunk_checksum(w, cx, cz);
    int made = world_stream(w, FLOOR(sx) + 1000, FLOOR(sz) - 700, SLOTS * SLOTS);
    CHECK(made == SLOTS * SLOTS && !world_loaded(w, bx, bz), "far away: a new window (%d)", made);
    int fx0, fz0;
    window_of(w, &fx0, &fz0);
    long far_solid = 0;
    for (int x = fx0; x < fx0 + WORLD_XZ; x += 7)
        for (int z = fz0; z < fz0 + WORLD_XZ; z += 7)
            far_solid += world_ground(w, x, z) > 0;
    CHECK(far_solid > 1000, "land out there too");
    world_stream(w, FLOOR(sx), FLOOR(sz), SLOTS * SLOTS);
    CHECK(world_loaded(w, bx, bz) && world_chunk_checksum(w, cx, cz) == with_edit &&
          world_get(w, bx, by, bz) == B_BRICKS && world_get(w, bx, by + 1, bz) == B_ICE,
          "back again: the same land with your blocks");
    /* the window follows: one step east makes one column of chunks, at the far edge */
    const unsigned before = w->chunks_made;
    int px = FLOOR(sx), pz = FLOOR(sz);
    int edge = (chunk_of(px) + 1) * CHUNK;  /* first block of the next chunk east */
    made = world_stream(w, edge, pz, SLOTS * SLOTS);
    CHECK(made == SLOTS && w->chunks_made - before == SLOTS, "a step east makes %d chunks", made);
    CHECK(world_loaded(w, edge + 7 * CHUNK, pz) && !world_loaded(w, edge - 9 * CHUNK, pz),
          "the window moved with you");

    /* the biomes: all sixteen within a few thousand blocks, each a fair share */
    int seen[REGIONS] = {0}, hmin = WORLD_H, hmax = 0, total = 0;
    for (int x = -3000; x <= 3000; x += 50)
        for (int z = -3000; z <= 3000; z += 50) {
            seen[worldgen_region(1235, x, z)]++, total++;
            int h = worldgen_height(1235, x, z);
            hmin = h < hmin ? h : hmin, hmax = h > hmax ? h : hmax;
        }
    printf("  biomes in 6000 x 6000:");
    for (int r = 0; r < REGIONS; r++) {
        printf("%s %s %d.%d%%", r ? "," : "", worldgen_region_name(r), seen[r] * 100 / total,
               seen[r] * 1000 / total % 10);
        CHECK(seen[r] * 100 >= total, "%s is at least 1%% of the land (%d of %d)",
              worldgen_region_name(r), seen[r], total);
    }
    printf("; heights %d-%d\n", hmin, hmax);
    CHECK(hmin >= 4 && hmax <= WORLD_H - 6 && hmax >= 52, "heights %d-%d", hmin, hmax);
    /* neighbours make sense: no marsh, savanna, rainforest or canyon next to the cold */
    int odd = 0;
    for (int x = -3000; x <= 3000; x += 10)
        for (int z = -3000; z <= 3000; z += 10)
            if (worldgen_region(1235, x, z) == REGION_COLD)
                for (int d = -3; d <= 3; d += 6) {
                    const int n1 = worldgen_region(1235, x + d, z), n2 = worldgen_region(1235, x, z + d);
                    odd += n1 == REGION_MARSH || n1 == REGION_SAVANNA || n1 == REGION_RAINFOREST ||
                           n1 == REGION_CANYON || n2 == REGION_MARSH || n2 == REGION_SAVANNA ||
                           n2 == REGION_RAINFOREST || n2 == REGION_CANYON;
                }
    CHECK(odd == 0, "nothing warm or wet next to the cold: %d odd neighbours", odd);
    /* borders: stepping across from one biome to the next is never steeper than the
     * steepest step inside a biome (canyon terraces and gorges are inside one) */
    int step_in = 0, step_across = 0, crossings = 0, bx0 = 0, bz0 = 0;
    for (int x = -2000; x < 2000; x += 7)
        for (int z = -2000; z < 2000; z += 3) {
            const int r0 = worldgen_region(1235, x, z), r1 = worldgen_region(1235, x + 1, z);
            const int d = abs(worldgen_height(1235, x + 1, z) - worldgen_height(1235, x, z));
            if (r0 == r1)
                step_in = d > step_in ? d : step_in;
            else {
                crossings++;
                if (d > step_across)
                    step_across = d, bx0 = x, bz0 = z;
            }
        }
    CHECK(crossings > 100 && step_across <= step_in,
          "biome borders join smoothly: steepest step across %d (at %d,%d), inside %d, %d "
          "crossings", step_across, bx0, bz0, step_in, crossings);
    printf("  borders: %d crossed, steepest step across %d, inside a biome %d\n", crossings,
           step_across, step_in);
    /* the wide land's shapes, over 12000 x 12000 blocks: high mountains, level plains, deep
     * sea, cliffs, and rivers (water at the sea's level away from the coast) */
    int tall = 0, level = 0, deep = 0, cliffs = 0, water = 0, areas = 0;
    for (int x = -6000; x < 6000; x += 97)
        for (int z = -6000; z < 6000; z += 97) {
            int lo = WORLD_H, hi = 0;
            for (int k = 0; k < 25; k++) {
                const int h = worldgen_height(1235, x + k % 5 * 8, z + k / 5 * 8);
                lo = h < lo ? h : lo, hi = h > hi ? h : hi;
            }
            areas++, tall += hi >= 52, level += hi - lo <= 2 && lo > SEA_LEVEL, deep += hi <= 14;
            const int h = worldgen_height(1235, x, z);
            cliffs += abs(worldgen_height(1235, x + 2, z) - h) >= 5;
            water += h < SEA_LEVEL && worldgen_region(1235, x, z) != REGION_COAST &&
                     worldgen_region(1235, x, z) != REGION_MARSH;
        }
    printf("  land shapes, of %d areas: %d reach 52 blocks, %d level, %d deep sea; %d cliffs, %d rivers and lakes\n",
           areas, tall, level, deep, cliffs, water);
    CHECK(tall * 100 > areas && level * 100 > 5 * areas && deep * 100 > areas && cliffs > 20 && water * 100 > 2 * areas,
          "the land has every shape: %d high, %d level, %d deep, %d cliffs, %d water of %d", tall, level, deep,
          cliffs, water, areas);
    /* a world from before the wide land keeps the first (its heights as they were on
     * 2026-12-21), and switching back gives the wide one again */
    const int wide = worldgen_height(605544043u, 100, 100);
    worldgen_set_land(LAND_FIRST);
    uint32_t sum = 2166136261u;
    for (int x = -2000; x < 2000; x += 37)
        for (int z = -2000; z < 2000; z += 41)
            sum = (sum ^ (uint32_t)(worldgen_height(605544043u, x, z) << 4 | worldgen_region(605544043u, x, z))) * 16777619u;
    CHECK(sum == 0x677fa184u, "the first land is as it was (%08x)", (unsigned)sum);
    worldgen_set_land(LAND_NEW);
    CHECK(worldgen_height(605544043u, 100, 100) == wide, "and the wide land comes back");
    /* buildings: every kind turns up in its biomes */
    int kinds[SITE_KINDS] = {0};
    for (int rx = -60; rx < 60; rx++)
        for (int rz = -60; rz < 60; rz++) {
            int kind, x, y, z;
            if (worldgen_site(1235, rx, rz, &kind, &x, &y, &z))
                kinds[kind]++;
        }
    printf("  buildings in 7680 x 7680:");
    for (int k = 1; k < SITE_KINDS; k++) {
        printf("%s %s %d", k > 1 ? "," : "", worldgen_site_name(k), kinds[k]);
        CHECK(kinds[k] > 0, "some %s", worldgen_site_name(k));
    }
    printf("\n");

    /* buildings: some of each kind, over a big enough piece of land */
    long bricks = 0, cobble = 0, planks = 0, sandstone_up = 0, found[S_END] = {0};
    for (int step = 0; step < 6; step++) {
        world_stream(w, FLOOR(sx) + step * 600 - 1500, FLOOR(sz) + step * 450 - 1200,
                     SLOTS * SLOTS);
        window_of(w, &fx0, &fz0);
        for (int x = fx0; x < fx0 + WORLD_XZ; x++)
            for (int z = fz0; z < fz0 + WORLD_XZ; z++)
                for (int y = 1; y < WORLD_H; y++) {
                    uint8_t b = w->blocks[WIDX(x, y, z)];
                    found[b]++;
                    if (!b)
                        found[world_shape(w, x, y, z)]++;
                    bricks += b == B_BRICKS || b == B_MOSSY_BRICKS;
                    cobble += b == B_COBBLE;
                    planks += b == B_PLANKS;
                    sandstone_up += b == B_SANDSTONE && y > world_ground(w, x, z) - 1;
                }
    }
    CHECK(bricks > 500 && cobble > 100 && planks > 100,
          "buildings: bricks %ld cobble %ld planks %ld", bricks, cobble, planks);
    printf("  6 windows: bricks %ld cobble %ld planks %ld sandstone above ground %ld\n",
           bricks, cobble, planks, sandstone_up);
    for (int b = 1; b < B_CINDER; b++)  /* (the Netherglow's blocks are its own: test_hollow) */
        CHECK(found[b] > 0, "the world has %s in it", BLOCK_NAMES[b]);
    worldgen(w, 1235);
}

static void run(Game *g, Input in, int frames)
{
    for (int i = 0; i < frames; i++)
        game_update(g, &in, 50);
}

/* Out of a pool (a player couldn't, 2026-12-21: swimming up only lifted the feet to half
 * a block under the surface). A pool 3 deep, its surface level with the land round it
 * (bank 0) or a block under a bank (bank 1): swim to the edge holding forward and jump
 * (swim up). Wading in a pool 1 deep, forward alone steps out onto land level with the
 * surface. On the bank within 5 s. */
static void test_out_of_water(Game *g)
{
    World *w = &g->world;
    Player *p = &g->player;
    for (int bank = 0; bank < 2; bank++)
        for (int jump = 0; jump < 2; jump++) {
            if (!jump && bank)
                continue;                   /* (wading: a block up, as on land) */
            flat_world(w);
            for (int x = 40; x <= 50; x++)
                for (int z = 30; z <= 40; z++)
                    for (int y = jump ? 8 : 10; y <= 10; y++)
                        world_set(w, x, y, z, B_WATER);
            if (bank)
                for (int x = 30; x <= 60; x++)
                    for (int z = 41; z <= 45; z++)
                        world_set(w, x, 11, z, B_STONE);
            player_place(p, w, FIX(45) + FIX_ONE / 2, FIX(10), FIX(35) + FIX_ONE / 2);
            p->yaw = 0;                                  /* toward +z, the bank */
            Input none = {0}, go = {0};
            go.move_z = 1, go.jump = jump;
            for (int f = 0; f < 40; f++)
                game_update(g, &none, 50);
            int f = 0;
            for (; f < 100 && !(p->on_ground && p->z > FIX(41) + P_HALF); f++) {
                go.jump = jump && p->z < FIX(41);        /* let go once over the bank */
                game_update(g, &go, 50);
            }
            CHECK(p->on_ground && p->z > FIX(41) + P_HALF && p->y == FIX(11 + bank),
                  "out of a pool onto a bank %d above the water, %s: %s (%.1f s; y %.2f z %.2f)",
                  bank, jump ? "swimming, with jump" : "wading", f < 100 ? "out" : "stuck", f * 0.05,
                  p->y / 65536.0, p->z / 65536.0);
        }
    /* deep under water, swimming into a wall doesn't shoot you up it */
    flat_world(w);
    for (int x = 40; x <= 50; x++)
        for (int z = 30; z <= 40; z++)
            for (int y = 3; y <= 10; y++)
                world_set(w, x, y, z, B_WATER);
    player_place(p, w, FIX(45) + FIX_ONE / 2, FIX(3), FIX(39) + FIX_ONE / 2);
    p->yaw = 0;
    Input fwd = {0};
    fwd.move_z = 1;
    game_update(g, &fwd, 50);
    const fix y0 = p->y;
    for (int f = 0; f < 10; f++)
        game_update(g, &fwd, 50);
    CHECK(p->y <= y0, "deep down, swimming into a wall: no climbing (%.2f to %.2f)",
          y0 / 65536.0, p->y / 65536.0);
}

static void test_player(Game *g)
{
    World *w = &g->world;
    flat_world(w);
    Player *p = &g->player;
    Input none = {0};
    /* dropped from y=14, lands on the floor top (y=11) and stays */
    player_place(p, w, FIX(50) + FIX_ONE / 2, FIX(14), FIX(15) + FIX_ONE / 2);
    run(g, none, 40);
    CHECK(p->y == FIX(11) && p->on_ground, "lands on the floor: y %f", p->y / 65536.0);
    /* walk into the wall at z=20: stops with the body 0.3 from its face */
    p->yaw = 0;
    Input fwd = {0};
    fwd.move_z = 1;
    run(g, fwd, 60);
    CHECK(p->z == FIX(20) - P_HALF, "stops at the wall: z %f", p->z / 65536.0);
    /* jump: rises about 1.3 blocks and comes back down */
    Input jump = {0};
    jump.jump = 1;
    fix best = 0;
    for (int i = 0; i < 40; i++) {
        game_update(g, &jump, 20);
        jump.jump = 0;
        if (p->y - FIX(11) > best)
            best = p->y - FIX(11);
    }
    CHECK(best > FIX_FRAC(12, 10) && best < FIX_FRAC(14, 10), "jump height %f", best / 65536.0);
    CHECK(p->y == FIX(11), "back on the floor");
    /* look at the wall and break the block in front of the eyes, then build it back */
    p->pitch = 0;
    game_update(g, &none, 20);
    CHECK(g->target.hit && g->target.z == 20 && g->target.y == 12, "target the wall at eye level");
    Input brk = {0};
    brk.break_held = 1;
    game_update(g, &brk, 20);
    CHECK(world_get(w, FLOOR(p->x), 12, 20) == B_AIR, "broke it");
    game_update(g, &brk, 20);
    CHECK(world_get(w, FLOOR(p->x), 13, 20) == B_PLANKS, "holding break waits before the next");
    /* place onto the floor in front of you is refused when it's inside you */
    p->pitch = -DEG(88);
    Input place = {0};
    place.place_held = 1;
    game_update(g, &none, 20);
    game_update(g, &place, 20);
    CHECK(world_get(w, FLOOR(p->x), 11, FLOOR(p->z)) == B_AIR, "can't build inside yourself");
    /* hotbar */
    Input hb = {0};
    hb.hotbar_slot = 4;
    game_update(g, &hb, 20);
    CHECK(g->slot == 3 && g->name_ms > 0, "pick slot 4");
    hb.hotbar_slot = 0, hb.hotbar_delta = -1;
    game_update(g, &hb, 20);
    CHECK(g->slot == 2, "previous slot");
    /* land not made yet is a wall */
    player_place(p, w, FIX(1), FIX(11), FIX(100));
    p->yaw = DEG(270);                 /* toward -x */
    run(g, fwd, 40);
    CHECK(p->x == P_HALF, "unmade land stops you: x %f", p->x / 65536.0);
    /* the slot's block can be changed, never to air or water */
    Input cyc = {0};
    cyc.block_delta = 1;
    int saw_bad = 0, saw_crystal = 0;
    for (int i = 0; i < 2 * B_COUNT; i++) {
        game_update(g, &cyc, 20);
        saw_bad |= g->inv[g->slot].item == B_AIR || g->inv[g->slot].item == B_WATER;
        saw_crystal |= g->inv[g->slot].item == B_CRYSTAL_ORE;
    }
    CHECK(!saw_bad && saw_crystal && g->name_ms > 0, "cycling the slot's block");
    cyc.block_delta = -1;
    const Item now = g->inv[g->slot].item;
    game_update(g, &cyc, 20);
    cyc.block_delta = 1;
    game_update(g, &cyc, 20);
    CHECK(g->inv[g->slot].item == now, "back and forth");
    g->inv[g->slot].item = B_PLANKS;
    /* swim: in deep water, jump rises */
    for (int x = 40; x < 60; x++)
        for (int z = 40; z < 60; z++)
            for (int y = 5; y <= 10; y++)
                world_set(w, x, y, z, B_WATER);
    player_place(p, w, FIX(50), FIX(6), FIX(50));
    Input swim = {0};
    swim.jump = 1;
    fix y0 = p->y;
    run(g, swim, 5);
    CHECK(p->in_water && p->y > y0, "swims up");
    /* drawing a frame with the HUD works */
    g->fps = 12, g->show_info = 1;
    game_draw(g, fb, 1);
    CHECK(1, "drew a frame");
}

static void survival_start(Game *g)
{
    g->difficulty = NORMAL;
    memset(g->inv, 0, sizeof g->inv);
    g->mode = MODE_SURVIVAL;
    g->slot = 0;
    g->health = HEALTH_MAX, g->air_ms = AIR_MS;
    g->drown_ms = g->regen_ms = g->hurt_ms = 0;
    g->knocked_out = 0, g->bag_open = 0, g->bag_cur = 0, g->bag_held = g->chest = g->oven = g->stand = g->chest2 = g->sign = -1, g->food = FOOD_MAX, g->sated = SATED_MAX, g->tired = 0;
    g->break_at = -1, g->break_done = 0, g->note_ms = 0;
}

/* hold break on whatever is in front for ms (20 ms frames) */
static void hold_break(Game *g, int ms)
{
    Input b = {0};
    b.break_held = 1;
    for (int t = 0; t < ms; t += 20)
        game_update(g, &b, 20);
}

static void press(Game *g, Input in)
{
    game_update(g, &in, 20);
}

/* An older save's bag and chests, loaded into b: how many slots aren't where they belong. */
static int moved_wrong(const Game *b, const Game *g)
{
    int bad = b->chests.n != g->chests.n;
    for (int i = 0; i < 24; i++) {
        bad += memcmp(&b->inv[i < 8 ? i : i + 1], &g->inv[i], sizeof(Slot)) != 0;
        for (int c = 0; c < g->chests.n && c < b->chests.n; c++)
            bad += memcmp(&b->chests.all[c].s[i / 8 * 9 + i % 8], &g->chests.all[c].s[i], sizeof(Slot)) != 0;
    }
    return bad + (b->inv[8].count > 0);
}

/* how many of it you have, in the bag or lying about */
static int had_of(const Game *g, int item)
{
    int n = inv_count(g->inv, item);
    for (int i = 0; i < DROPS_MAX; i++)
        n += g->drops.d[i].alive && g->drops.d[i].s.count && g->drops.d[i].s.item == item ? g->drops.d[i].s.count : 0;
    return n;
}

/* The recipe for an item (the first). */
static int recipe_for(int item)
{
    for (int q = 0; q < RECIPE_COUNT; q++)
        if (RECIPES[q].item == item)
            return q;
    return -1;
}

/* The crafting grid's rules: every recipe laid out as the book shows it makes that recipe
 * and no other, wherever it fits and mirrored; nothing is lost or made from nothing. */
static void test_grid(void)
{
    int own = 1, moved = 1, broken = 1, counted = 1;
    for (int q = 0; q < RECIPE_COUNT; q++) {
        const Recipe *r = &RECIPES[q];
        Item want[GRID_CELLS];
        Slot grid[GRID_CELLS] = {{0}}, other[GRID_CELLS] = {{0}};
        recipe_layout(r, want);
        int n = 0;
        for (int i = 0; i < GRID_CELLS; i++)
            if (want[i]) {
                const int item = want[i] == RG_ANY_LOG ? B_LOG : want[i] == RG_ANY_WOOL ? ITEM_OF(B_GREEN_WOOL) : want[i] == RG_ANY_SAND ? B_RED_SAND
                               : want[i] == RG_ANY_PLANKS ? B_DARK_PLANKS : want[i];
                grid[i].item = other[i / 3 * 3 + 2 - i % 3].item = (Item)item;
                grid[i].count = other[i / 3 * 3 + 2 - i % 3].count = 1;
                n++;
            }
        counted &= n == r->need_n[0] + r->need_n[1] + r->need_n[2] + r->need_n[3];
        if (grid_match(grid) != q || grid_match(other) != q)
            printf("  recipe %d (%s) makes %d, mirrored %d\n", q, item_name(r->item), grid_match(grid), grid_match(other));
        own &= grid_match(grid) == q;
        moved &= grid_match(other) == q;
        int some = 0;
        while (!want[some])
            some++;
        grid[some].item = B_MARBLE;                   /* one thing wrong */
        broken &= grid_match(grid) != q;
    }
    CHECK(own && moved && broken && counted, "recipes in the grid: own %d, mirrored %d, one wrong %d, counts %d",
          own, moved, broken, counted);
    Slot column[GRID_CELLS] = {{.item = B_COBBLE, .count = 1}, {0}, {0}, {.item = I_STICK, .count = 1}, {0}, {0}, {.item = I_STICK, .count = 1}};
    CHECK(grid_match(column) == recipe_for(I_STONE_SPADE), "a spade in the left column too");
    column[6].item = B_COBBLE;
    CHECK(grid_match(column) < 0, "cobble, stick, cobble makes nothing");

    /* random play with bag and grid: put, swap, make, give back. Things only go by recipes,
     * and what lies in the grid always goes back */
    static Game bg;
    memset(&bg, 0, sizeof bg);
    bg.bag_open = 1, bg.bag_held = bg.chest = bg.oven = bg.stand = bg.chest2 = bg.sign = -1;
    uint32_t rnd = 12345;
    static const uint8_t things[] = {B_LOG, B_PLANKS, I_STICK, B_COBBLE, I_COAL, B_SAND, B_DIRT, I_IRON, B_GLASS, I_AMBER};
    int stuck = 0, off = 0;
    long made = 0;
    for (int round = 0; round < 80; round++) {
        memset(bg.inv, 0, sizeof bg.inv);
        bg.bench = round & 1;
        for (int i = 0; i < BAG_SLOTS; i++) {        /* full or nearly */
            rnd = rnd * 1664525u + 1013904223u;
            bg.inv[i].item = things[(rnd >> 16) % sizeof things], bg.inv[i].count = (uint8_t)(1 + (rnd >> 24) % 64);
        }
        for (int step = 0; step < 300; step++) {
            rnd = rnd * 1664525u + 1013904223u;
            Input in = {0};
            const unsigned r = rnd >> 20;
            bg.bag_cur = r % 5 == 0 ? BAG_AT_RESULT : r % 5 == 1 ? (int)(r / 5 % (unsigned)RECIPE_COUNT)
                       : r % 5 == 2 ? BAG_AT_SLOTS + (int)(r / 5 % BAG_SLOTS) : BAG_AT_GRID + (int)(r / 5 % GRID_CELLS);
            const unsigned key = rnd >> 14 & 7;
            in.ok = key < 3, in.hotbar_delta = key == 3 || key == 4, in.block_delta = key == 5 ? 1 : key == 6 ? -1 : 0;
            int before = 0, after = 0;
            for (int i = 0; i < BAG_SLOTS; i++) before += bg.inv[i].count;
            for (int i = 0; i < GRID_CELLS; i++) before += bg.grid[i].count;
            for (int i = 0; i < WORN_SLOTS; i++) before += bg.worn[i].count;
            bg.note = 0;
            bag_update(&bg, &in);
            for (int i = 0; i < BAG_SLOTS; i++) after += bg.inv[i].count, off += !bg.inv[i].count != !bg.inv[i].item ||
                                                       (bg.inv[i].count && bg.inv[i].count > item_stack(bg.inv[i].item));
            for (int i = 0; i < WORN_SLOTS; i++) after += bg.worn[i].count, off += bg.worn[i].count && item_worn(bg.worn[i].item) != i + 1;
            for (int i = 0; i < GRID_CELLS; i++) after += bg.grid[i].count, off += !bg.grid[i].count != !bg.grid[i].item;
            const int crafted = bg.note && !strncmp(bg.note, "Made", 4);
            made += crafted;
            off += !crafted && after != before;       /* moving things about keeps them all */
            Slot inv[BAG_SLOTS], grid[GRID_CELLS];
            memcpy(inv, bg.inv, sizeof inv), memcpy(grid, bg.grid, sizeof grid);
            stuck += grid_return(inv, grid) != 0;
        }
        bag_close(&bg);
        bg.bag_open = 1;
    }
    CHECK(!stuck && !off && made > 300, "24000 random keys in the bag: %d times stuck, %d wrong, %ld made", stuck, off, made);
}

/* Survival: breaking takes time and the right pick, what you break goes
 * in the bag, placing uses it up, recipes, falls and drowning, health back, knocked out. */
static void test_survival(Game *g)
{
    World *w = &g->world;
    Player *p = &g->player;
    Input none = {0};

    /* the tables: every item has a name, every breakable block can be broken with an iron
     * pick, every item can be had (dropped or made), recipes only use real items */
    int named = 1, breakable = 1, had[S_END] = {0};
    for (int i = 1; i < I_END; i++)
        if (item_valid(i))
            named &= item_name(i)[0] != 0;
    for (int b = 1; b < B_COUNT; b++) {
        if (BLOCK_HARDNESS[b])
            breakable &= break_ms(b, I_IRON_PICK) > 0;
        had[item_drop(b, 1, 2, 3)] = 1;
        for (int x = 0; x < 400; x++)
            had[item_drop(b, x, 30, 7)] = 1;
    }
    for (int b = S_PLANT; b < S_END; b++)
        had[item_drop(b, 1, 2, 3)] = 1;
    had[I_PLANT + PLANT_TUFT] = had[I_PLANT + PLANT_DEAD] = 1;       /* (with shears) */
    int recipes_ok = 1;
    for (int r = 0; r < RECIPE_COUNT; r++) {
        had[RECIPES[r].item] = 1;
        recipes_ok &= item_valid(RECIPES[r].item) && RECIPES[r].count > 0;
        for (int k = 0; k < NEEDS; k++)
            recipes_ok &= !RECIPES[r].need[k] || item_valid(RECIPES[r].need[k]) ||
                          RECIPES[r].need[k] >= RG_ANY_LOG;
    }
    /* what else there is: out of the furnace, from creatures, from the hoe; the horn and the crown from
     * bags older than 2026-12-24 */
    static const Item ELSE[] = {I_BEEF, I_PORK, I_MUTTON, I_CHICKEN, I_LEATHER, I_FEATHER, I_STRING, I_SEEDS,
                                   I_BERRIES, I_CROWN, I_HORN, I_POWDER, I_SLIMEBALL, I_BONES, I_EMBER_ROD,
                                   I_WATER_BUCKET, I_LAVA_BUCKET, I_MILK_BUCKET, I_FISH, I_TREASURE_MAP,
                                   I_WEB, I_LICHEN, I_ROOTS /* with shears */,
                                   I_PEARL, I_FRAME /* creative */, I_WINGS, I_EGG, I_WART, I_TEAR, I_SPIDER_EYE, I_PUFFER, I_FOOT, I_MEMBRANE, I_LOADED,
                                   I_RUNE_BOOK /* chests, fishing */, I_SEAGRASS, I_SALMON, I_CORAL, I_CORAL + 1, I_CORAL + 2, I_CORAL + 3, I_CORAL + 4 /* test_sea */, I_SADDLE, I_BARDING, I_BARDING + 1, I_BARDING + 2 /* chests */, I_SCUTE /* test_pets */, I_CHARM /* a spellcaster's */, I_PATTERN /* the hold */, I_FORGED, I_FORGED + 1, I_FORGED + 2, I_FORGED + 3, I_FORGED + 4, I_CLAD, I_CLAD + 1, I_CLAD + 2, I_CLAD + 3 /* the anvil: test_keeps */, I_TRIDENT, I_SEA_SHARD, I_SEA_CRYSTALS /* a sentinel's */, I_SEA_MAP /* a cartographer's */, I_SHELL, I_BOX + 1, I_BOX + 2, I_BOX + 3, I_BOX + 4, I_BOX + 5 /* dyed: test_home */, I_SENSOR, I_ECHO /* the buried city */,
                                   I_STAR, I_KEY, I_GALE_ROD, I_CORE, I_MANSION_MAP /* 3.1, trove_tests.h */,
                                   I_RESIN, I_COMB, I_HONEY, I_NEST, I_CLUTCH, I_ROCKET_BOW /* 3.2, wilds_tests.h */};
    for (int k = 0; k < SHERDS; k++)
        had[I_SHERD + k] = 1;
    for (int k = 0; k < 2 * BREWS; k++)            /* (test_brewing: from a stand) */
        had[I_POTION + k] = 1;
    for (int i = 0; i < (int)(sizeof ELSE / sizeof *ELSE); i++)
        had[ELSE[i]] = 1;
    for (int again = 0; again < 2; again++)
        for (int i = 1; i < I_END; i++)
            if (had[i] && item_smelted(i))
                had[item_smelted(i)] = 1;
    int all_had = 1;
    for (int n = 0; n < ICON_COUNT; n++) {
        const int i = ICON_ITEM(n);
        if (!had[i])
            printf("  %s can't be had\n", item_name(i));
        all_had &= had[i];
    }
    CHECK(named && breakable && recipes_ok && all_had, "items: names %d, breakable %d, "
          "recipes %d, every item can be had %d", named, breakable, recipes_ok, all_had);
    /* (the genre's own times: 1.5 s x hardness by hand, 5 s if it leaves nothing) */
    CHECK(break_ms(B_STONE, 0) == 7500 && break_ms(B_STONE, I_WOOD_PICK) == 1125 &&
          break_ms(B_STONE, I_IRON_PICK) == 375 && break_ms(B_AMBER_ORE, I_WOOD_PICK) == 7500 &&
          break_ms(B_CRYSTAL_ORE, I_STONE_PICK) == 3750 && break_ms(B_PLANKS, 0) == 3000 &&
          break_ms(B_PLANKS, I_IRON_PICK) == 3000 && break_ms(B_PLANKS, I_IRON_AXE) == 500 &&
          break_ms(B_DIRT, I_STONE_SPADE) == 187 && break_ms(B_STONE, I_IRON_AXE) == 7500 &&
          !block_gives(B_STONE, 0) && !block_gives(B_AMBER_ORE, I_WOOD_PICK) && block_gives(B_AMBER_ORE, I_STONE_PICK) &&
          block_gives(B_PLANKS, 0) && break_ms(B_DIRT, I_IRON_AXE) == 750 && block_tool(B_STONE) == TOOL_PICK && break_ms(B_WATER, I_IRON_PICK) < 0,
          "break times by hand and pick");

    /* stacks of 64, picks one to a slot, the hotbar filled first */
    Slot bag[BAG_SLOTS];
    memset(bag, 0, sizeof bag);
    CHECK(inv_add(bag, B_COBBLE, 100) == 0 && bag[0].count == 64 && bag[1].count == 36 &&
          inv_count(bag, B_COBBLE) == 100, "100 cobble: 64 + 36");
    CHECK(inv_add(bag, I_WOOD_PICK, 2) == 0 && bag[2].count == 1 && bag[3].count == 1,
          "picks don't stack");
    for (int i = 0; i < BAG_SLOTS; i++)
        inv_add(bag, I_STONE_PICK, 1);
    CHECK(inv_add(bag, B_DIRT, 1) == 1 && inv_room(bag, B_COBBLE) == 28,
          "a full bag takes no more (but tops up cobble: %d)", inv_room(bag, B_COBBLE));
    inv_take(bag, B_COBBLE, 50);
    CHECK(inv_count(bag, B_COBBLE) == 50 && bag[0].count == 50 && bag[1].count == 0 &&
          bag[1].item == 0, "taking empties the later slots first");

    /* by hand: planks in 3 s; stone in 7.5 and it leaves nothing, with a note saying why */
    flat_world(w);
    survival_start(g);
    player_place(p, w, FIX(50) + FIX_ONE / 2, FIX(11), FIX(18) + FIX_ONE / 2);
    p->yaw = 0, p->pitch = 0;
    game_update(g, &none, 20);
    CHECK(g->target.hit && g->target.z == 20 && g->target.y == 12, "facing the wall");
    hold_break(g, 2900);
    CHECK(world_get(w, 50, 12, 20) == B_PLANKS && g->break_done > 2700, "not yet after 2.9 s");
    hold_break(g, 200);
    CHECK(world_get(w, 50, 12, 20) == B_AIR && had_of(g, B_PLANKS) == 1,
          "planks broken in 3 s, and on the ground");
    world_set(w, 50, 12, 20, B_PLANKS);
    game_update(g, &none, 20);
    hold_break(g, 1700);
    game_update(g, &none, 20);          /* let go */
    hold_break(g, 1700);
    CHECK(world_get(w, 50, 12, 20) == B_PLANKS, "letting go starts over");
    hold_break(g, 1320);
    CHECK(world_get(w, 50, 12, 20) == B_AIR, "and 3 s held breaks it");
    game_update(g, &none, 20);
    world_set(w, 50, 12, 20, B_STONE);
    game_update(g, &none, 20);
    hold_break(g, 7400);
    CHECK(world_get(w, 50, 12, 20) == B_STONE && !strcmp(g->note, "Gives nothing without a pick"), "stone by hand: long, and says so");
    hold_break(g, 200);
    CHECK(world_get(w, 50, 12, 20) == B_AIR && !had_of(g, B_COBBLE), "and it leaves nothing");
    world_set(w, 50, 12, 20, B_STONE);
    game_update(g, &none, 20);
    g->inv[0].item = I_WOOD_PICK, g->inv[0].count = 1;
    hold_break(g, 1140);
    CHECK(world_get(w, 50, 12, 20) == B_AIR && had_of(g, B_COBBLE) == 1,
          "a wood pick: stone in 1.1 s, cobble on the ground");
    game_update(g, &none, 20);
    world_set(w, 50, 12, 20, B_CRYSTAL_ORE);
    game_update(g, &none, 20);
    g->inv[0].item = I_STONE_PICK;
    hold_break(g, 3800);
    CHECK(world_get(w, 50, 12, 20) == B_AIR && !had_of(g, I_CRYSTAL) && !strcmp(g->note, "Gives nothing without an iron pick"),
          "crystal needs an iron pick");
    world_set(w, 50, 12, 20, B_CRYSTAL_ORE);
    game_update(g, &none, 20);
    g->inv[0].item = I_IRON_PICK;
    hold_break(g, 780);
    CHECK(world_get(w, 50, 12, 20) == B_AIR && had_of(g, I_CRYSTAL) == 1 && g->inv[0].wear == 3,
          "with one: a crystal, and the pick worn by three blocks (%d)", g->inv[0].wear);
    /* the bottom of the world can't be broken */
    p->pitch = -DEG(88);
    world_set(w, 50, 0, 18, B_SLATE);
    for (int y = 1; y <= 10; y++)
        world_set(w, 50, y, 18, B_AIR);
    player_place(p, w, FIX(50) + FIX_ONE / 2, FIX(1), FIX(18) + FIX_ONE / 2);
    game_update(g, &none, 20);
    hold_break(g, 5000);
    CHECK(world_get(w, 50, 0, 18) == B_SLATE, "the bottom stays");

    /* a full bag: it lies there until there is room */
    flat_world(w);
    survival_start(g);
    for (int i = 0; i < BAG_SLOTS; i++)
        g->inv[i].item = I_IRON_PICK, g->inv[i].count = 1;
    player_place(p, w, FIX(50) + FIX_ONE / 2, FIX(11), FIX(18) + FIX_ONE / 2);
    p->yaw = 0, p->pitch = 0;
    game_update(g, &none, 20);
    drops_reset(&g->drops, 5);
    hold_break(g, 3100);
    CHECK(world_get(w, 50, 12, 20) == B_AIR && had_of(g, B_PLANKS) == 1 && !inv_count(g->inv, B_PLANKS), "it breaks");
    player_place(p, w, FIX(50) + FIX_ONE / 2, FIX(11), FIX(19) + FIX_ONE / 2);
    run(g, none, 60);
    CHECK(had_of(g, B_PLANKS) == 1 && !inv_count(g->inv, B_PLANKS), "a full bag: the planks lie there");
    memset(&g->inv[9], 0, sizeof g->inv[9]);
    for (int i = 0; i < DROPS_MAX; i++)
        if (g->drops.d[i].alive)
            player_place(p, w, g->drops.d[i].x, FIX(11), FIX(19) + FIX_ONE / 2);
    run(g, none, 20);
    CHECK(inv_count(g->inv, B_PLANKS) == 1 && !drops_count(&g->drops), "with room, and you there: in the bag (%d, %d left)", inv_count(g->inv, B_PLANKS), drops_count(&g->drops));

    /* placing uses the slot up; things that aren't blocks can't be placed */
    survival_start(g);
    g->inv[0].item = B_COBBLE, g->inv[0].count = 2;
    g->inv[1].item = I_STICK, g->inv[1].count = 5;
    player_place(p, w, FIX(50) + FIX_ONE / 2, FIX(11), FIX(18) + FIX_ONE / 2);
    p->pitch = -DEG(30);
    Input put = {0};
    put.place_held = 1;
    int placed = 0;
    for (int i = 0; i < 60; i++) {
        p->yaw = (i * 97) & ANGLE_MASK;   /* look about so there's always somewhere to put it */
        const int before = world_edit_count(w);
        press(g, put);
        placed += world_edit_count(w) != before;
    }
    CHECK(placed == 2 && g->inv[0].count == 0 && g->inv[0].item == 0, "two cobble placed, "
          "then the slot is empty (%d placed)", placed);
    g->slot = 1;
    const int edits = world_edit_count(w);
    for (int i = 0; i < 20; i++)
        press(g, put);
    CHECK(world_edit_count(w) == edits && g->inv[1].count == 5, "sticks aren't placed");

    /* falls: 10 blocks takes 7 points; 3 blocks none; into water none */
    flat_world(w);
    survival_start(g);
    g->food = 19;                       /* (quite full, health comes back at once) */
    player_place(p, w, FIX(30), FIX(21), FIX(30));
    run(g, none, 40);
    CHECK(g->health == HEALTH_MAX - 7 && p->on_ground, "a 10-block fall: health %d", g->health);
    survival_start(g);
    player_place(p, w, FIX(30), FIX(14), FIX(30));
    run(g, none, 40);
    CHECK(g->health == HEALTH_MAX, "a 3-block fall doesn't hurt: %d", g->health);
    Input hop = {0};
    hop.jump = 1;
    for (int i = 0; i < 30; i++)
        press(g, hop);
    CHECK(g->health == HEALTH_MAX, "jumping doesn't hurt");
    /* health back: a point every 4 s; full and well fed, two a second */
    survival_start(g);
    g->food = 19;
    player_place(p, w, FIX(30), FIX(21), FIX(30));
    run(g, none, 40);                   /* 2 s: the fall and standing */
    const int low = g->health;
    run(g, none, 40);                   /* to 4 s since the start, 3 since the fall */
    CHECK(g->health == low, "no health back yet: %d", g->health);
    run(g, none, 110);                  /* 5.5 s more */
    CHECK(g->health == low + 2, "then a point every 4 s: %d to %d", low, g->health);
    g->food = FOOD_MAX, g->sated = SATED_MAX, g->health = 5;
    run(g, none, 40);
    CHECK(g->health >= 8 && g->health <= 10, "well fed, two a second: %d", g->health);
    for (int x = 20; x < 40; x++)       /* deep water to fall into */
        for (int z = 20; z < 40; z++)
            for (int y = 5; y <= 10; y++)
                world_set(w, x, y, z, B_WATER);
    survival_start(g);
    player_place(p, w, FIX(30), FIX(40), FIX(30));
    run(g, none, 60);
    CHECK(g->health == HEALTH_MAX, "a long fall into deep water doesn't hurt: %d", g->health);

    /* drowning: 15 s of air, then two points a second, then knocked out; waking at the start */
    survival_start(g);
    g->food = 19;
    g->spawn_x = FIX(80) + FIX_ONE / 2, g->spawn_y = FIX(11), g->spawn_z = FIX(80) + FIX_ONE / 2;
    for (int x = 28; x < 33; x++)       /* a lid on the water */
        for (int z = 28; z < 33; z++)
            world_set(w, x, 11, z, B_STONE);
    player_place(p, w, FIX(30), FIX(5), FIX(30));
    run(g, none, 10);
    CHECK(p->head_in_water && g->air_ms < AIR_MS && g->air_ms > AIR_MS - 600, "under water, "
          "the air goes down: %d", g->air_ms);
    run(g, none, 290);                  /* 15 s under */
    CHECK(g->air_ms == 0 && g->health == HEALTH_MAX, "air gone at 15 s: health %d", g->health);
    run(g, none, 100);                  /* 5 s more */
    CHECK(g->health == HEALTH_MAX - 10, "two points a second: %d", g->health);
    run(g, none, 400);
    CHECK(g->knocked_out && g->health == 0, "knocked out");
    Input go = {0};
    go.break_held = 1, go.move_z = 1;
    run(g, go, 5);
    CHECK(g->knocked_out && FLOOR(p->x) == 30, "knocked out: nothing moves");
    go.ok = 1;
    press(g, go);
    CHECK(!g->knocked_out && g->health == HEALTH_MAX && FLOOR(p->x) == 80 && FLOOR(p->z) == 80 &&
          g->air_ms == AIR_MS, "Enter: awake at the start, health and air full");

    /* the Tab screen: recipes and moving things about */
    flat_world(w);
    survival_start(g);
    player_place(p, w, FIX(50) + FIX_ONE / 2, FIX(11), FIX(18) + FIX_ONE / 2);
    g->inv[9].item = B_PALE_LOG, g->inv[9].count = 2;
    Input tab = {0};
    tab.bag = 1;
    press(g, tab);
    CHECK(g->bag_open && g->bag_cur == 0, "Tab opens it, on the first recipe");
    Input k = {0};
    k.ok = 1;
    press(g, k);
    CHECK(inv_count(g->inv, B_PLANKS) == 4 && inv_count(g->inv, B_PALE_LOG) == 1,
          "a pale log makes 4 planks");
    Input rt = {0}, dn = {0}, up = {0}, lf = {0}, many = {0}, one = {0}, half = {0};
    rt.nav_x = 1, lf.nav_x = -1, dn.nav_y = 1, up.nav_y = -1;
    many.block_delta = 1, half.block_delta = -1, one.hotbar_delta = 1;
    press(g, rt);
    CHECK(g->bag_cur == 1, "right: the next recipe");
    press(g, k);
    CHECK(inv_count(g->inv, I_STICK) == 4 && inv_count(g->inv, B_PLANKS) == 2, "2 planks: 4 sticks");
    /* a wood pick with 2 planks, 4 sticks and a log: the planks it still needs come first */
    g->bag_cur = recipe_for(I_WOOD_PICK);
    press(g, k);
    CHECK(!inv_count(g->inv, I_WOOD_PICK) && g->note && !strcmp(g->note, "Make that at a workbench") &&
          recipe_can(g->inv, &RECIPES[g->bag_cur], 0) == CAN_NOT, "a pick wants a workbench");
    /* the bag's own grid is 2 x 2: what fits it, by its shape or its number of things */
    CHECK(recipe_small(&RECIPES[recipe_for(B_WORKBENCH)]) && recipe_small(&RECIPES[recipe_for(I_TORCH)]) &&
          recipe_small(&RECIPES[recipe_for(I_STICK)]) && !recipe_small(&RECIPES[recipe_for(B_CHEST)]) &&
          !recipe_small(&RECIPES[recipe_for(I_WOOD_SWORD)]), "workbench, torch and sticks fit the bag's grid; chest and sword don't");
    g->bench = 1;
    CHECK(recipe_can(g->inv, &RECIPES[g->bag_cur], 1) == CAN_WITH_PARTS, "a pick can be had by making parts");
    press(g, k);
    CHECK(inv_count(g->inv, I_WOOD_PICK) == 1 && inv_count(g->inv, B_PLANKS) == 3 &&
          inv_count(g->inv, I_STICK) == 2 && !inv_count(g->inv, B_PALE_LOG), "the log becomes planks, then a pick");
    Slot was[BAG_SLOTS];
    memcpy(was, g->inv, sizeof was);
    g->bag_cur = recipe_for(I_IRON_PICK);
    press(g, k);
    CHECK(!memcmp(was, g->inv, sizeof was) && g->note_ms > 0, "no iron: nothing is used up, and it says so");
    /* walk with the Tab screen open: you don't */
    const fix z0 = p->z;
    Input walk = {0};
    walk.move_z = 1;
    run(g, walk, 10);
    CHECK(p->z == z0 && g->bag_open, "the Tab screen holds you still");
    /* move the pick (wherever it went) to hotbar slot 8 */
    int pick_slot = -1;
    for (int i = 0; i < BAG_SLOTS; i++)
        if (g->inv[i].count && g->inv[i].item == I_WOOD_PICK)
            pick_slot = i;
    g->bag_cur = BAG_AT_SLOTS + (pick_slot >= 9 ? pick_slot - 9 : 27 + pick_slot);
    press(g, k);
    CHECK(g->bag_held == pick_slot, "picked up the pick");
    g->bag_cur = BAG_AT_SLOTS + 27 + 7;
    press(g, k);
    CHECK(g->inv[7].item == I_WOOD_PICK && g->bag_held == -1 && inv_count(g->inv, I_WOOD_PICK) == 1,
          "put it in hotbar slot 8");
    /* the cursor: every box can be reached from the first, and it never leaves them */
    for (int bench = 0; bench < 2; bench++) {
    static uint8_t seen[BAG_AT_OVEN];
    memset(seen, 0, sizeof seen);
    seen[0] = 1, g->bench = bench;
    int boxes = 0, reached = 1, astray = 0;
    for (int grew = 1; grew;) {
        grew = 0;
        for (int c = 0; c < BAG_AT_OVEN; c++)
            for (int d = 0; seen[c] && d < 4; d++) {
                g->bag_cur = c;
                press(g, d == 0 ? rt : d == 1 ? lf : d == 2 ? up : dn);
                const int to = g->bag_cur;
                if (to < 0 || to >= BAG_AT_OVEN || (to >= RECIPE_COUNT && to < BAG_AT_SLOTS) ||
                    (to >= BAG_AT_CHEST && to < BAG_AT_WORN))
                    astray++;
                else if (!seen[to])
                    seen[to] = 1, reached++, grew = 1;
            }
    }
    boxes = RECIPE_COUNT + BAG_SLOTS + 1 + (bench ? GRID_CELLS : 4 + WORN_SLOTS);
    CHECK(reached == boxes && !astray, "the cursor reaches %d of %d boxes, %d times astray", reached, boxes, astray);
    }

    /* the grid by hand: planks and sticks laid out as an axe */
    memset(g->inv, 0, sizeof g->inv);
    g->inv[0].item = B_PLANKS, g->inv[0].count = 7;
    g->inv[1].item = I_STICK, g->inv[1].count = 5;
    g->bag_held = -1, g->bag_cur = BAG_AT_SLOTS + 27;
    press(g, k);
    static const int at_a[3] = {0, 1, 3}, at_b[2] = {4, 7};
    for (int i = 0; i < 3; i++)
        g->bag_cur = BAG_AT_GRID + at_a[i], press(g, one);
    CHECK(g->inv[0].count == 4 && g->bag_held == 0 && g->grid[0].count == 1, "plus puts down one, the rest stays in hand");
    press(g, k);
    CHECK(g->grid[3].count == 5 && !g->inv[0].count && g->bag_held == -1, "Enter puts down all of it");
    g->bag_cur = BAG_AT_SLOTS + 28;
    press(g, k);
    g->bag_cur = BAG_AT_GRID + at_b[0], press(g, half);
    g->bag_cur = BAG_AT_GRID + at_b[1], press(g, half);
    CHECK(g->grid[4].count == 3 && g->grid[7].count == 1 && g->inv[1].count == 1, "divide puts down half");
    CHECK(grid_match(g->grid) >= 0 && RECIPES[grid_match(g->grid)].item == I_WOOD_AXE, "it makes a wood axe");
    /* saved as it lies: nothing is lost */
    static uint8_t sbuf[1 << 16];
    SaveInfo si;
    const long sn = save_size(g);
    CHECK(sn < (long)sizeof sbuf && save_check(sbuf, save_write(g, sbuf), &si) == 0 &&
          inv_count(si.inv, B_PLANKS) == 7 && inv_count(si.inv, I_STICK) == 5, "a save counts what lies in the grid");
    g->bag_cur = BAG_AT_RESULT;
    press(g, k);
    CHECK(inv_count(g->inv, I_WOOD_AXE) == 1 && g->grid[3].count == 4 && g->grid[4].count == 2 && !g->grid[0].count,
          "taken from the result: one of each used");
    press(g, k);
    CHECK(inv_count(g->inv, I_WOOD_AXE) == 1, "the pattern is gone: nothing more is made");
    press(g, tab);
    CHECK(!g->bag_open && inv_count(g->inv, B_PLANKS) == 4 && inv_count(g->inv, I_STICK) == 3 &&
          !g->grid[3].count && !g->grid[4].count, "Tab closes it and the grid's things go back in the bag");
    /* times: as many as there are things for; and a stack sent across the bag */
    press(g, tab);
    memset(g->inv, 0, sizeof g->inv);
    g->inv[0].item = B_LOG, g->inv[0].count = 5;
    g->bag_cur = recipe_for(B_PLANKS);
    press(g, many);
    CHECK(inv_count(g->inv, B_PLANKS) == 20 && !inv_count(g->inv, B_LOG), "times: 5 logs, 20 planks");
    g->inv[0].item = B_DIRT, g->inv[0].count = 9, g->inv[12].item = B_DIRT, g->inv[12].count = 60;
    g->bag_cur = BAG_AT_SLOTS + 27;
    press(g, many);
    CHECK(!g->inv[0].count && g->inv[12].count == 64 && inv_count(g->inv, B_DIRT) == 69, "sent across: onto the same thing first");
    test_grid();
    g->bag_cur = 0;
    Input esc = {0};
    esc.back = 1;
    press(g, esc);
    CHECK(!g->bag_open, "Esc closes it");
    /* the drawn screens: the bag over itself is the same as drawn afresh, and it is left
     * alone while nothing in it changes */
    g->raining = 0, g->weather_ms = 1000000, g->weather.level = 0;      /* (falling rain would move) */
    press(g, tab);
    static uint16_t bag_pic[SCREEN_W * SCREEN_H];
    for (int c = 0; c < BAG_AT_CHEST; c += 3) {
        if (c >= RECIPE_COUNT && c < BAG_AT_SLOTS)
            continue;
        g->bag_cur = c, g->bag_held = c % 2 ? 12 : -1;
        press(g, none);
        game_draw(g, fb, 2);
    }
    CHECK(game_bag_still(g), "the bag on the screen is left as it is");
    memcpy(bag_pic, fb, sizeof fb);
    g->bag_drawn = 0;
    CHECK(!game_bag_still(g), "until something else was drawn there");
    game_draw(g, fb, 2);
    int first = -1, unlike = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        if (bag_pic[i] != fb[i])
            unlike++, first = first < 0 ? i : first;
    CHECK(!unlike, "the bag drawn over itself leaves nothing behind: %d pixels, first at %d,%d", unlike, first % SCREEN_W, first / SCREEN_W);
    g->bag_open = 0, g->bag_held = -1, g->knocked_out = 1, g->out_drawn = 0;
    game_draw(g, fb, 2);
    fb[0] = 0x1234;
    game_draw(g, fb, 2);
    CHECK(fb[0] == 0x1234 && g->out_drawn, "the knocked-out screen is drawn once, not every frame");
    g->knocked_out = 0, g->health = 7, g->air_ms = 4000, g->break_at = 5, g->break_need = 100;
    game_draw(g, fb, 2);

    /* creative's Tab screen: every block, Enter puts it in the slot */
    g->mode = MODE_CREATIVE;
    g->slot = 2;
    press(g, tab);
    Item list[I_END];
    const int nb = bag_creative_blocks(list);
    int things = 0;
    for (int i = ITEM_FIRST; i < I_END; i++)
        things += item_valid(i);
    g->bag_cur = nb - 1;
    press(g, k);
    CHECK(!g->bag_open && g->inv[2].item == list[nb - 1] && g->inv[2].count == 1 &&
          things > 70 && nb > things + 60 && list[nb - 1] == I_FUNGUS_ROD,
          "creative: picked %s from %d blocks and things (%d things)", item_name(g->inv[2].item), nb, things);
    /* its tabs: each thing under one of them, and once round is back at all of it */
    press(g, tab);
    int under = 0;
    for (int q = TAB_ALL + 1; q < ALL_TABS; q++) {
        Item part[I_END];
        const int m = bag_creative_tab(q, part);
        CHECK(m > 8, "tab %d holds %d", q, m);
        under += m;
    }
    CHECK(under == nb, "%d of %d things under the tabs", under, nb);
    Input next = {0};
    next.block_delta = 1;
    for (int q = 0; q < ALL_TABS; q++) {
        press(g, next);
        CHECK(g->all_tab == (q + 1) % ALL_TABS && !g->bag_cur, "times: the next tab (%d)", g->all_tab);
        game_draw(g, fb, 2);
    }
    g->bag_open = 0;
    g->bag_open = 1;
    game_draw(g, fb, 2);
    g->bag_open = 0;
    g->mode = MODE_CREATIVE;
}

/* Walking (faster than you can) east and then north-west for 500 blocks from a new world:
 * the land in reach of a ray is always made, and each frame makes at most one chunk. */
static void test_streaming(Game *g)
{
    World *w = &g->world;
    worldgen(w, 1235);
    Input none = {0};
    fix x = FIX(w->spawn_x), z = FIX(w->spawn_z);
    int short_of_land = 0, too_many = 0;
    for (int f = 0; f < 2000; f++) {
        if (f < 1200)
            x += FIX_ONE / 4;
        else
            x -= FIX_ONE / 6, z -= FIX_ONE / 5;
        player_place(&g->player, w, x, FIX(WORLD_H - 2), z);
        const unsigned before = w->chunks_made;
        game_update(g, &none, 50);
        too_many += w->chunks_made - before > 1;
        short_of_land += !view_made(w, FLOOR(x), FLOOR(z));
    }
    CHECK(!short_of_land && !too_many, "streaming keeps up: %d frames short, %d busy frames",
          short_of_land, too_many);
    printf("  walked to %d,%d; %u chunks made\n", FLOOR(x), FLOOR(z), (unsigned)w->chunks_made);
}

static uint32_t fake_us;
static uint32_t fake_clock(void) { return fake_us += 1500; }   /* each read: 1.5 ms later */

/* The game log: per-second lines, a stutter, a long frame, a detail change, the totals. */
static void test_gamelog(const Game *g)
{
    const char *path = "build/test_gamelog.txt";
    GameLog l;
    CHECK(glog_open(&l, path) == 0, "log opens");
    glog_line(&l, 0, "hello %d", 42);
    uint32_t t = 0;
    FrameTimes ft = {2000, 40000, 3000, 50000};               /* 20 fps */
    for (int i = 0; i < 110; i++) {                           /* 5.5 seconds of 20 fps */
        t += 50;
        glog_frame(&l, g, 2, t, &ft, fake_clock);
    }
    FrameTimes slow = {2000, 300000, 3000, 305000};           /* one 305 ms frame */
    t += 305;
    glog_frame(&l, g, 2, t, &slow, fake_clock);
    FrameTimes stall = {1500000, 40000, 3000, 1543000};       /* one 1.5 s frame */
    t += 1543;
    glog_frame(&l, g, 1, t, &stall, fake_clock);
    for (int i = 0; i < 140; i++) {                           /* past the second write */
        t += 50;
        glog_frame(&l, g, 1, t, &ft, fake_clock);
    }
    glog_close(&l, t, "test over");
    CHECK(l.f == 0, "log closed");
    CHECK(l.frames == 252 && l.long_frames == 1 && l.stutters == 1,
          "252 frames, 1 long, 1 stutter (%u, %u, %u)", (unsigned)l.frames,
          (unsigned)l.long_frames, (unsigned)l.stutters);

    FILE *f = fopen(path, "rb");
    static char text[16384];
    size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
    if (f)
        fclose(f);
    text[n] = 0;
    CHECK(strstr(text, "    0.000  hello 42\n") != 0, "free-form line with its time");
    CHECK(strstr(text, "fps 20.0  frame ms avg 50.0 min 50.0 max 50.0") != 0,
          "a second at 20 fps");
    CHECK(strstr(text, "update 2.0 draw 40.0 screen 3.0") != 0, "where the time went");
    CHECK(strstr(text, "STUTTER 305.0 ms, usual 50.0 (update 2.0, draw 300.0") != 0,
          "the 305 ms frame is a stutter");
    CHECK(strstr(text, "LONG FRAME 1543.0 ms (update 1500.0") != 0, "the 1.5 s frame is reported");
    CHECK(strstr(text, "detail: half") != 0 && strstr(text, "detail: full") != 0,
          "detail changes are logged");
    CHECK(strstr(text, "the last log write took 1.5 ms") != 0, "log writes are timed");
    CHECK(strstr(text, "end: test over") != 0, "the end is logged");
    CHECK(strstr(text, "252 frames, average") != 0 &&
          strstr(text, "1 stutters, 1 long frames") != 0, "totals");
    CHECK(strstr(text, "  50-67 ms          250  (99%)") != 0,
          "frame-time table: 250 frames at 50 ms");
    /* switching to full detail part-way through a second: the slower frames that follow
     * are compared only with a second wholly at full detail, so they aren't stutters */
    GameLog m;
    CHECK(glog_open(&m, "build/test_gamelog2.txt") == 0, "second log opens");
    FrameTimes half = {0, 47000, 3000, 50000}, full = {0, 197000, 3000, 200000};
    t = 0;
    for (int i = 0; i < 30; i++)                              /* 1.5 s of half detail */
        glog_frame(&m, g, 2, t += 50, &half, fake_clock);
    for (int i = 0; i < 15; i++)                              /* 3 s of full detail */
        glog_frame(&m, g, 1, t += 200, &full, fake_clock);
    glog_close(&m, t, "test over");
    CHECK(m.stutters == 0, "a detail change makes no stutters (%u)", (unsigned)m.stutters);
    CHECK(strstr(text, "  200-500 ms          1") != 0 && strstr(text, "  500 ms or more      1") != 0,
          "the slow and long frames land in their rows");
    GameLog none;
    CHECK(glog_open(&none, 0) != 0, "no path: no log");
    glog_line(&none, 0, "ignored");
    glog_frame(&none, g, 2, 50, &ft, 0);
    glog_close(&none, 50, "nothing");
    CHECK(1, "a log that isn't open is ignored safely");
}

/* A made-up SP804 counting at `rate` a second, read every `step` counts for one second. */
static void fake_second(TimerProbe *p, uint32_t control, uint32_t load, uint32_t start,
                        uint32_t rate, uint32_t step)
{
    const uint64_t mod = ticker_modulus(control, load);
    uint64_t pos = 0;                          /* counts since the start */
    ticker_probe_begin(p, 0x900D0020, control, load, 0, start);
    while (pos + step <= rate) {
        pos += step;
        uint32_t v = (control & TK_ENABLE) ? (uint32_t)(((uint64_t)start + mod - pos % mod) % mod)
                                           : start;
        ticker_probe_read(p, v);
    }
}

static void test_ticker(void)
{
    CHECK(ticker_modulus(TK_ENABLE | TK_PERIODIC | TK_32BIT, 32767) == 32768, "periodic turn");
    CHECK(ticker_modulus(TK_ENABLE | TK_32BIT, 5) == ((uint64_t)1 << 32), "free 32-bit turn");
    CHECK(ticker_modulus(TK_ENABLE, 5) == 65536, "free 16-bit turn");
    CHECK(ticker_elapsed(100, 40, 1000) == 60, "counting down");
    CHECK(ticker_elapsed(40, 960, 1000) == 80, "going round");
    CHECK(ticker_elapsed(5, 0xFFFFFFF0u, (uint64_t)1 << 32) == 0x15, "going round 32 bits");

    TimerProbe t[4];
    /* 0: the OS's periodic 1-second timer at 32768 a second */
    fake_second(&t[0], TK_ENABLE | TK_PERIODIC | TK_32BIT | TK_INT_ENABLE, 32767, 1234, 32768, 37);
    /* 1: switched off */
    fake_second(&t[1], TK_32BIT, 0xFFFFFFFFu, 77, 32768, 37);
    /* 2: a fast 100-count periodic timer: goes round far too often to follow */
    fake_second(&t[2], TK_ENABLE | TK_PERIODIC | TK_32BIT, 99, 50, 32768, 37);
    /* 3: free-running 32-bit at 1 MHz */
    fake_second(&t[3], TK_ENABLE | TK_32BIT, 0, 0x10, 1000000, 999);
    CHECK(t[0].ticks > 32700 && t[0].ticks <= 32768 && t[0].wraps == 1,
          "periodic timer measured (%llu ticks, %u wraps)", (unsigned long long)t[0].ticks,
          (unsigned)t[0].wraps);
    CHECK(ticker_period_ms(&t[0]) >= 999 && ticker_period_ms(&t[0]) <= 1003,
          "its turn is a second (%u ms)", (unsigned)ticker_period_ms(&t[0]));
    CHECK(t[1].ticks == 0 && ticker_period_ms(&t[1]) == 0, "a switched-off timer doesn't count");
    CHECK(t[3].ticks > 998000 && t[3].wraps == 1, "free-running 1 MHz timer measured");
    CHECK(ticker_pick(t, 4, 250) == 3, "picks the fastest usable one (%d)", ticker_pick(t, 4, 250));
    CHECK(ticker_pick(t, 3, 250) == 0, "without it, the 1-second one (%d)", ticker_pick(t, 3, 250));
    CHECK(ticker_pick(t, 3, 2000) == -1, "none if the turn must be 2 s");
    CHECK(ticker_pick(&t[1], 2, 1) == -1, "never the switched-off or the too-fast one");
}

/* Every block has a name that fits the screen, real textures, a hardness, and its own
 * look: no two blocks share all three faces' textures. */
static void test_blocks(void)
{
    int named = 0;
    for (int b = 1; b < B_COUNT; b++) {
        const char *n = BLOCK_NAMES[b];
        CHECK(n && n[0], "block %d has a name", b);
        if (!n)
            continue;
        named++;
        CHECK(draw_text_width(n, 1) < SCREEN_W - 20, "%s fits on the screen", n);
        for (int f = 0; f < 3; f++)
            CHECK(BLOCK_TEX[b][f] < TEX_COUNT, "%s face %d has a texture", n, f);
        CHECK(b == B_GRASS || BLOCK_TEX[b][1] != 0, "%s isn't drawn as grass", n);
        CHECK((BLOCK_HARDNESS[b] > 0) == (!block_liquid((Block)b) && b != B_BEDROCK && b != B_VOID), "%s has a hardness", n);
        for (int c = 1; c < b; c++)
            CHECK((block_liquid((Block)b) && liquid_kind((Block)b) == liquid_kind((Block)c)) || memcmp(BLOCK_TEX[b], BLOCK_TEX[c], 3) != 0, "%s looks like %s", n,
                  BLOCK_NAMES[c]);
    }
    int used[TEX_COUNT] = {0};
    for (int b = 1; b < B_COUNT; b++)
        for (int f = 0; f < 3; f++)
            used[BLOCK_TEX[b][f]] = 1;
    static const uint8_t PARTS[] = {TEX_WIRE_OFF, TEX_PISTON_SIDE, TEX_PISTON_FACE, TEX_STICKY_FACE, TEX_ANVIL, TEX_HOPPER, TEX_OBSERVER};
    for (int i = 0; i < (int)sizeof PARTS; i++)
        used[PARTS[i]] = 1;                      /* (on the shaped ones) */
    int unused = 0;
    for (int t = 0; t < TEX_COUNT; t++)
        if (!used[t]) {
            unused++;
            printf("  texture %s is on no block\n", TEX_NAMES[t]);
        }
    CHECK(!unused, "every texture is used");
    printf("  blocks: %d, textures: %d\n", named, TEX_COUNT);
}

/* A door: two halves put and taken together, shut until it is opened, walked through then. */
static void test_doors(void)
{
    static Game g;
    CHECK(game_init(&g, 777, MODE_SURVIVAL) == 0, "a world for a door");
    World *w = &g.world;
    const int x = FLOOR(g.player.x), z = FLOOR(g.player.z), y = 40;
    for (int i = -3; i <= 3; i++)
        for (int k = -3; k <= 6; k++)
            for (int h = -1; h < 5; h++)
                world_set(w, x + i, y + h, z + k, h < 0 ? B_STONE : B_AIR);
    player_place(&g.player, w, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
    g.player.yaw = 0, g.player.pitch = -DEG(35), g.slot = 0;
    g.inv[0].item = B_DOOR, g.inv[0].count = 2;
    Input none = {0}, in = {0};
    run(&g, none, 2);
    const int dz = g.target.z;
    in.place_held = in.ok = 1;
    world_set(w, x, y + 1, dz, B_STONE);        /* no room for its top */
    run(&g, none, 1), run(&g, in, 1), run(&g, none, 1);
    CHECK(world_get(w, x, y, dz) == B_AIR && g.inv[0].count == 2, "no door where only half would fit");
    world_set(w, x, y + 1, dz, B_AIR);
    run(&g, none, 1), run(&g, in, 1), run(&g, none, 1);
    const Block low = world_get(w, x, y, dz), high = world_get(w, x, y + 1, dz);
    CHECK(shape_door(low) && high == low + 4 && g.inv[0].count == 1 && ((low - S_DOOR) & 3) == SIDE_N,
          "a door of two halves, along your side (%d, %d)", low, high);
    g.player.pitch = 0;
    run(&g, none, 1);
    CHECK(g.target.hit && g.target.z == dz && g.target.y == y + 1, "aimed at");
    for (int i = -3; i <= 3; i++)               /* a wall each side of it */
        for (int h = 0; h < 3; h++)
            if (i || h == 2)
                world_set(w, x + i, y + h, dz, B_STONE);
    static uint16_t fb[SCREEN_W * SCREEN_H];
    Input go = {0};
    go.move_z = 1;
    run(&g, go, 20);
    CHECK(FLOOR(g.player.z) < dz, "shut, it stops you");
    const unsigned was = g.changes;
    run(&g, in, 8);                             /* (held: once) */
    run(&g, none, 1);
    CHECK(world_get(w, x, y, dz) == door_swung(low) && world_get(w, x, y + 1, dz) == door_swung(high) &&
          g.changes == was + 1 && g.inv[0].count == 1, "Enter opens both halves");
    int inside = 0;
    for (int f = 0; f < 30; f++) {
        game_update(&g, &go, 33);
        if (FLOOR(g.player.z) == dz)
            inside++, game_draw(&g, fb, 2);
    }
    CHECK(inside > 1 && FLOOR(g.player.z) > dz && FLOOR(g.player.y) == y, "walked through: %d frames inside it", inside);
    /* broken by its top: both halves go, one door comes back; and the ground gone, it falls */
    for (int way = 0; way < 2; way++) {
        world_edit(w, x, y - 1, dz, B_STONE), world_edit(w, x, y, dz, low), world_edit(w, x, y + 1, dz, high);
        player_place(&g.player, w, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
        g.player.pitch = way ? -DEG(40) : 0;
        const int had = had_of(&g, B_DOOR);
        if (way) {                              /* the block under it, dug from below */
            player_place(&g.player, w, FIX(x) + FIX_ONE / 2, FIX(y - 4), FIX(dz) + FIX_ONE / 2);
            for (int h = 2; h < 5; h++)
                for (int k = 0; k < 9; k++)
                    world_set(w, x - 1 + k % 3, y - h, dz - 1 + k / 3, B_AIR);
            for (int k = 0; k < 9; k++)
                world_set(w, x - 1 + k % 3, y - 5, dz - 1 + k / 3, B_STONE);
            g.player.pitch = DEG(85);
            g.inv[1].item = I_IRON_PICK, g.inv[1].count = 1, g.slot = 1;
        }
        run(&g, none, 2);
        Input dig = {0};
        dig.break_held = 1;
        for (int f = 0; f < 150 && world_get(w, x, y + 1, dz) != B_AIR; f++)
            game_update(&g, &dig, 33);
        CHECK(world_get(w, x, y, dz) == B_AIR && world_get(w, x, y + 1, dz) == B_AIR && had_of(&g, B_DOOR) == had + 1,
              "way %d: both halves gone for one door (%d)", way, had_of(&g, B_DOOR));
    }
    game_free(&g);
}

/* Saving: a world written and read back is the same world, every damaged copy is refused,
 * the file is swapped in only once it reads back right, and new worlds start anywhere. */
static uint32_t check_again(const uint8_t *b, long len)
{
    uint32_t h = 2166136261u;
    for (long i = 0; i < len; i++)
        if (i < 16 || i >= 24)
            h = (h ^ b[i]) * 16777619u;
    return h;
}

/* Five worlds: each its own file; renamed, copied, deleted, and what is damaged is left alone. */
static void save_sum(uint8_t *buf, long len);
/* how long what version 14 has at a save's end is: a number of parts, each its number, its length and that many bytes */
static uint32_t le32(const uint8_t *q) { return q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24; }
static long parts_14(const uint8_t *buf, long len);
/* where what is in that part of a save starts (0: it isn't there) */
static long part_from(const uint8_t *buf, long len, uint32_t what)
{
    long p = len - parts_14(buf, len);
    int n = (int)le32(buf + p);
    for (p += 4; n--; p += 8 + (long)le32(buf + p + 4))
        if (le32(buf + p) == what)
            return p + 8;
    return 0;
}

static long parts_14(const uint8_t *buf, long len)
{
    for (long from = len - 12; from > 0; from--) {
        long p = from + 4;
        int n = (int)le32(buf + from);
        if (n < 3 || n > 31 || le32(buf + from + 4) != 1 || le32(buf + from + 8) != WORLD_NAME + 24)
            continue;
        while (n-- && p + 8 <= len)
            p += 8 + (long)le32(buf + p + 4);
        if (p == len && n == -1)
            return len - from;
    }
    return len;
}
static void worlds_files(void)
{
    static const char SELF[] = "build/test_tmp/terrane_pc";
    static Game g;
    SavePaths p[WORLDS];
    Title t = {0};
    for (int i = 0; i < WORLDS; i++) {
        CHECK(!savefile_world(&p[i], SELF, i), "its paths");
        remove(p[i].save), remove(p[i].fresh);
    }
    remove(p[0].old), remove(p[0].strata);
    CHECK(!strcmp(p[1].save, "build/test_tmp/terrane_world2.tns") && !strcmp(p[4].fresh, "build/test_tmp/terrane_world5_new.tns") &&
          !strcmp(p[3].old, p[0].old) && !strcmp(p[2].textures, p[0].textures) && !*p[1].strata, "%s, %s", p[1].save, p[4].fresh);
    worlds_look(&t, SELF);
    CHECK(!t.w[0].state && worlds_next(&t) == 1, "none yet");
    /* made from the title */
    strcpy(t.name, "Hill"), strcpy(t.seed, "555"), t.difficulty = HARD, t.drops_all = 1, t.at = 0;
    CHECK(!worlds_start(&g, &t, TITLE_NEW, 0, 0, 9) && g.world.seed == 555 && g.difficulty == HARD && g.drops_all && !strcmp(g.name, "Hill"), "a new one as asked");
    g.days = 11, g.slain = 7, g.deeds[1] = 5;
    static uint8_t buf[400000];
    long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && !savefile_write(&p[0], buf, len), "saved");
    game_free(&g);
    worlds_look(&t, SELF);
    CHECK(t.w[0].state == WORLD_FINE && !strcmp(t.w[0].name, "Hill") && t.w[0].day == 12 && t.w[0].difficulty == HARD && t.w[0].bytes == len && t.w[0].played == 1, "in the list");
    worlds_do(&t, SELF, TITLE_COPY);
    CHECK(t.w[1].state == WORLD_FINE && !strcmp(t.w[1].name, "Copy of Hill") && t.w[1].day == 12, "a copy: '%s' (%s)", t.w[1].name, t.say);
    t.at = 1, strcpy(t.name, "Dale");
    worlds_do(&t, SELF, TITLE_RENAME);
    CHECK(!strcmp(t.w[1].name, "Dale") && !strcmp(t.w[0].name, "Hill"), "renamed: '%s' (%s)", t.w[1].name, t.say);
    uint8_t *got;
    long glen;
    int which;
    CHECK(!savefile_find(&p[1], &got, &glen, &which) && glen == len, "its file");
    CHECK(!worlds_start(&g, &t, TITLE_PLAY, got, glen, 0) && g.slain == 7 && g.deeds[1] == 5 && g.days == 11 && g.world.seed == 555 && g.played == 2, "and plays on");
    game_free(&g), free(got);
    /* one from version 13: no name; it can be given one */
    static uint8_t old[400000];
    long n13 = len - parts_14(buf, len);
    memcpy(old, buf, (size_t)n13), memcpy(old, "STRATA WORLD 13\n", 16), old[51] = 1;
    save_sum(old, n13);
    CHECK(!savefile_write(&p[2], old, n13), "an older one");
    worlds_look(&t, SELF);
    CHECK(t.w[2].state == WORLD_FINE && !strcmp(t.w[2].name, "World 3") && t.w[2].difficulty == PEACEFUL && t.w[2].day == 1, "'%s'", t.w[2].name);
    t.at = 2, strcpy(t.name, "Old one"), worlds_do(&t, SELF, TITLE_RENAME);
    CHECK(!strcmp(t.w[2].name, "Old one") && t.w[2].difficulty == PEACEFUL, "named: '%s' (%s)", t.w[2].name, t.say);
    /* every byte of the last part, changed: refused or something sane, never a crash; cut short: refused */
    for (long i = n13; i < len; i++) {
        memcpy(old, buf, (size_t)len), old[i] ^= 0x91;
        SaveInfo si;
        save_sum(old, len);
        if (!save_check(old, len, &si))
            CHECK(memchr(si.name, 0, sizeof si.name) && si.difficulty <= HARD && si.drops_all <= 1, "byte %ld", i - n13);
        CHECK(save_check(buf, i, &si), "cut at %ld", i);
    }
    /* a damaged one: seen, not used, not taken for a free place; deleting keeps it */
    FILE *f = fopen(p[3].save, "wb");
    fwrite(buf, 1, (size_t)len - 9, f), fclose(f);
    worlds_look(&t, SELF);
    CHECK(t.w[3].state == WORLD_DAMAGED, "damaged");
    t.at = 3, worlds_do(&t, SELF, TITLE_DELETE);
    CHECK(!t.w[3].state && savefile_read(p[0].old, &got) == len - 9, "deleted, and kept (%s)", t.say);
    free(got);
    t.at = 0, worlds_do(&t, SELF, TITLE_DELETE);
    CHECK(!t.w[0].state && t.w[1].state && t.w[2].state && savefile_read(p[0].old, &got) == len, "the first; the others stay");
    free(got);
    /* only its new file is there: that is it, and deleting takes it */
    CHECK(!rename(p[1].save, p[1].fresh), "swapped not at all");
    worlds_look(&t, SELF);
    CHECK(t.w[1].state == WORLD_FINE && !strcmp(t.w[1].name, "Dale"), "found all the same");
    t.at = 1, worlds_do(&t, SELF, TITLE_DELETE);
    CHECK(!t.w[1].state, "and gone");
    for (int i = 0; i < WORLDS; i++)
        remove(p[i].save), remove(p[i].fresh);
    remove(p[0].old);
}

static void test_save(void)
{
    static Game a, b;
    CHECK(game_init(&a, 777, MODE_SURVIVAL) == 0, "a world to save");
    const int sx = FLOOR(a.player.x), sz = FLOOR(a.player.z);
    /* changes near the player, one put back as it was, and some far outside the window */
    for (int i = 0; i < 40; i++)
        world_edit(&a.world, sx + i % 7 - 3, 20 + i / 7, sz + 5, (uint8_t)(1 + i % (B_COUNT - 1)));
    world_edit(&a.world, sx, 1, sz, B_AIR);
    const Block was = world_get(&a.world, sx + 1, 1, sz);
    world_edit(&a.world, sx + 1, 1, sz, B_GLASS);
    world_edit(&a.world, sx + 1, 1, sz, was);
    for (int i = 0; i < 300; i++)
        CHECK(world_remember(&a.world, 5000 + i, i % WORLD_H, -7000 - i * 3, B_LANTERN) == 0,
              "remember far change %d", i);
    a.player.yaw = DEG(123) & ANGLE_MASK, a.player.pitch = -DEG(33);
    a.inv[3].item = B_CHEST, a.inv[3].count = 17, a.slot = 5;
    a.inv[20].item = I_IRON_PICK, a.inv[20].count = 1;
    a.inv[8].item = I_COAL, a.inv[8].count = 64;
    a.health = 13;
    a.spawn_x = FIX(-12), a.spawn_y = FIX(30), a.spawn_z = FIX(44) + 77;
    a.day_ms = 412345;
    const long size = save_size(&a);
    uint8_t *buf = malloc((size_t)size), *again = malloc((size_t)size);
    const long len = save_write(&a, buf);
    CHECK(len == size, "save length %ld, expected %ld", len, size);
    SaveInfo info;
    CHECK(save_check(buf, len, &info) == 0 && info.seed == 777 && info.changes == 344 && /* (two of them low down: the Deeps have them too) */
          info.x == a.player.x && info.y == a.player.y && info.z == a.player.z &&
          info.yaw == a.player.yaw && info.pitch == a.player.pitch && info.slot == 5 &&
          info.inv[3].item == B_CHEST && info.inv[3].count == 17 && info.mode == MODE_SURVIVAL &&
          info.health == 13 && info.version == 15 && info.spawn_z == FIX(44) + 77 &&
          info.day_ms == 412345, "save reads back: seed %u, %ld changes in %ld chunks",
          (unsigned)info.seed, info.changes, info.chunks);
    printf("  save: %ld bytes for %ld changed blocks in %ld chunks\n", len, info.changes,
           info.chunks);

    /* loaded, it is the same world: the window block for block, the player, the hotbar */
    CHECK(game_load(&b, buf, len) == 0, "the save loads");
    CHECK(b.world.seed == 777 && memcmp(a.world.blocks, b.world.blocks, WORLD_VOLUME) == 0,
          "every block in the window is the same");
    CHECK(b.player.x == a.player.x && b.player.y == a.player.y && b.player.z == a.player.z &&
          b.player.yaw == a.player.yaw && b.player.pitch == a.player.pitch && b.slot == 5 &&
          memcmp(a.inv, b.inv, sizeof a.inv) == 0 && b.mode == MODE_SURVIVAL && b.health == 13 &&
          b.spawn_x == a.spawn_x && b.spawn_y == a.spawn_y && b.spawn_z == a.spawn_z &&
          b.day_ms == 412345, "the player, the bag, health, the start and the time are back");
    CHECK(save_size(&b) == len && save_write(&b, again) == len && memcmp(buf, again, (size_t)len) == 0,
          "saving it again gives the same bytes");
    /* the far changes come back when that land is reached */
    world_stream(&b.world, 5100, -7300, SLOTS * SLOTS);
    int far_in = 0, far_ok = 0;
    for (int i = 0; i < 300; i++)
        if (world_loaded(&b.world, 5000 + i, -7000 - i * 3)) {
            far_in++;
            far_ok += world_get(&b.world, 5000 + i, i % WORLD_H, -7000 - i * 3) == B_LANTERN;
        }
    CHECK(far_in > 50 && far_ok == far_in, "changes far away are there when you get there: "
          "%d of %d in the window", far_ok, far_in);
    game_free(&b);

    /* damaged: any one byte changed, cut short anywhere, or longer: refused, nothing loaded */
    int refused = 0, tried = 0;
    for (long i = 0; i < len; i++)
        for (int bit = 0; bit < 8; bit += 3) {
            buf[i] ^= (uint8_t)(1 << bit);
            refused += save_check(buf, len, &info) != 0;
            tried++;
            buf[i] ^= (uint8_t)(1 << bit);
        }
    for (long n = 0; n < len; n++, tried++)
        refused += save_check(buf, n, &info) != 0;
    uint8_t *longer = malloc((size_t)len + 1);
    memcpy(longer, buf, (size_t)len);
    longer[len] = 0;
    refused += save_check(longer, len + 1, &info) != 0, tried++;
    free(longer);
    CHECK(refused == tried, "damaged saves refused: %d of %d", refused, tried);
    buf[100] ^= 1;
    CHECK(game_load(&b, buf, len) == -1, "a damaged save doesn't load");
    buf[100] ^= 1;
    /* a save that checks out but whose numbers are impossible is refused too */
    uint8_t *odd = malloc((size_t)len);
    memcpy(odd, buf, (size_t)len);
    odd[64] = B_WATER, odd[65] = 1;          /* water in the hotbar */
    uint32_t h = check_again(odd, len);
    odd[20] = (uint8_t)h, odd[21] = (uint8_t)(h >> 8), odd[22] = (uint8_t)(h >> 16), odd[23] = (uint8_t)(h >> 24);
    CHECK(save_check(odd, len, &info) != 0, "a hotbar holding water is refused");
    memcpy(odd, buf, (size_t)len);
    odd[64 + 40] = I_IRON_PICK, odd[65 + 40] = 2;     /* two picks in one slot */
    h = check_again(odd, len);
    odd[20] = (uint8_t)h, odd[21] = (uint8_t)(h >> 8), odd[22] = (uint8_t)(h >> 16), odd[23] = (uint8_t)(h >> 24);
    CHECK(save_check(odd, len, &info) != 0, "two picks in a slot are refused");
    /* which land: a save from before the wide one has 0 there and keeps its first land, also
     * when saved again; the number after the last is refused */
    CHECK(buf[122] == LAND_NEW, "a new world's save says it has the newest land (%d)", buf[122]);
    for (int land = LAND_FIRST; land <= LAND_KINDS; land++) {
        memcpy(odd, buf, (size_t)len);
        odd[122] = (uint8_t)land;
        h = check_again(odd, len);
        odd[20] = (uint8_t)h, odd[21] = (uint8_t)(h >> 8), odd[22] = (uint8_t)(h >> 16), odd[23] = (uint8_t)(h >> 24);
        if (land == LAND_KINDS) {
            CHECK(save_check(odd, len, &info) != 0, "a land there isn't is refused");
            continue;
        }
        CHECK(game_load(&b, odd, len) == 0 && worldgen_land_kind() == land && save_write(&b, again) == len &&
              memcmp(odd, again, (size_t)len) == 0, "a world with land %d loads and is saved the same", land);
        game_free(&b);
    }
    CHECK(game_init(&b, 777, MODE_SURVIVAL) == 0 && worldgen_land_kind() == LAND_NEW,
          "a new world after an old one has the wide land");
    game_free(&b);
    free(odd);

    /* a part C save (version 1) still loads, as a creative world with its hotbar */
    {
        uint8_t v1[64 + 13];
        memset(v1, 0, sizeof v1);
        memcpy(v1, "STRATA WORLD 1\n", 16);
        const uint32_t vals[6] = {4242, (uint32_t)FIX(100), (uint32_t)FIX(40), (uint32_t)FIX(-30),
                                  DEG(90), 0};
        for (int i = 0; i < 6; i++)
            for (int k = 0; k < 4; k++)
                v1[24 + 4 * i + k] = (uint8_t)(vals[i] >> (8 * k));
        static const uint8_t hot[8] = {B_GLASS, B_STONE, B_LOG, B_LANTERN, B_SAND, B_DIRT,
                                       B_CHEST, B_MARBLE};
        memcpy(v1 + 48, hot, 8);
        v1[56] = 3;
        v1[60] = 1;                         /* one chunk, one change */
        /* chunk (6, -2), 1 change: block (3, 20, 5) in it made a lantern */
        v1[64] = 6, v1[68] = 0xFE, v1[69] = v1[70] = v1[71] = 0xFF, v1[72] = 1, v1[73] = 0;
        const unsigned where = 3 << 10 | 5 << 6 | 20;
        v1[74] = (uint8_t)where, v1[75] = (uint8_t)(where >> 8), v1[76] = B_LANTERN;
        const uint32_t n = sizeof v1;
        for (int k = 0; k < 4; k++)
            v1[16 + k] = (uint8_t)(n >> (8 * k));
        uint32_t c = 2166136261u;
        for (unsigned i = 24; i < n; i++)
            c = (c ^ v1[i]) * 16777619u;
        for (int k = 0; k < 4; k++)
            v1[20 + k] = (uint8_t)(c >> (8 * k));
        CHECK(save_check(v1, n, &info) == 0 && info.version == 1 && info.mode == MODE_CREATIVE &&
              info.changes == 1, "a version 1 save checks out");
        CHECK(game_load(&b, v1, n) == 0 && b.mode == MODE_CREATIVE && b.slot == 3 &&
              b.inv[3].item == B_LANTERN && b.inv[7].item == B_MARBLE && b.inv[8].count == 0 &&
              b.health == HEALTH_MAX && FLOOR(b.player.x) == 100 && b.world.seed == 4242,
              "and loads as a creative world with its hotbar");
        game_free(&b);
        v1[30] ^= 1;
        CHECK(save_check(v1, n, &info) != 0, "a damaged version 1 save is refused");
    }

    /* the files: written, read back, swapped in; a cut-short save leaves the last one */
    SavePaths p;
    CHECK(savefile_paths(&p, "build/test_tmp/terrane_pc") == 0, "save paths");
    remove(p.save), remove(p.fresh), remove(p.old), remove(p.strata);
    uint8_t *got;
    long glen;
    int which;
    CHECK(savefile_find(&p, &got, &glen, &which) == -1, "no save at first");
    CHECK(savefile_write(&p, buf, len) == 0, "save written");
    CHECK(savefile_find(&p, &got, &glen, &which) == 0 && which == 0 && glen == len &&
          memcmp(got, buf, (size_t)len) == 0, "and found again");
    free(got);
    FILE *f = fopen(p.fresh, "wb");          /* a later save cut short: half written */
    fwrite(again, 1, (size_t)len / 2, f);
    fclose(f);
    CHECK(savefile_find(&p, &got, &glen, &which) == 0 && which == 0 && glen == len,
          "a save cut short doesn't spoil the one before");
    free(got);
    f = fopen(p.save, "wb");                 /* the saved world damaged, a whole new one there */
    fwrite(buf, 1, (size_t)len - 1, f);
    fclose(f);
    f = fopen(p.fresh, "wb");
    fwrite(again, 1, (size_t)len, f);
    fclose(f);
    CHECK(savefile_find(&p, &got, &glen, &which) == 0 && which == 1, "a whole new file is used "
          "when the swap didn't happen");
    free(got);
    remove(p.fresh);
    CHECK(savefile_find(&p, &got, &glen, &which) == -2, "a damaged save is reported, not used");
    CHECK(savefile_keep_old(&p) == 0 && savefile_find(&p, &got, &glen, &which) == -1,
          "New world keeps it as the old one");
    f = fopen(p.old, "rb");
    CHECK(f != 0, "the old one is there");
    if (f)
        fclose(f);
    remove(p.save), remove(p.fresh), remove(p.old);

    /* a world from when the game was called Strata */
    f = fopen(p.strata, "wb");
    fwrite(buf, 1, (size_t)len, f);
    fclose(f);
    CHECK(savefile_find(&p, &got, &glen, &which) == 0 && which == 2 && glen == len &&
          memcmp(got, buf, (size_t)len) == 0, "Strata's world is found when there is no other");
    free(got);
    CHECK(savefile_write(&p, again, len) == 0 && savefile_find(&p, &got, &glen, &which) == 0 &&
          which == 0 && memcmp(got, again, (size_t)len) == 0, "once saved, Terrane's own is used");
    free(got);
    CHECK(savefile_read(p.strata, &got) == len && memcmp(got, buf, (size_t)len) == 0,
          "and Strata's file is left as it was");
    free(got);
    f = fopen(p.save, "wb");
    fwrite(buf, 1, (size_t)len - 1, f);
    fclose(f);
    CHECK(savefile_find(&p, &got, &glen, &which) == -2, "a damaged world isn't passed over for it");
    remove(p.save);
    CHECK(savefile_keep_old(&p) == 0 && savefile_find(&p, &got, &glen, &which) == -1 &&
          savefile_read(p.old, &got) == len, "New world keeps Strata's as the old one");
    free(got);
    remove(p.old);
    free(buf), free(again);
    game_free(&a);

    /* new worlds: any seed starts on dry grass */
    static const uint32_t seeds[] = {1, 0xDEADBEEFu, 4000000000u, 31337};
    for (unsigned i = 0; i < sizeof seeds / sizeof seeds[0]; i++) {
        CHECK(game_init(&a, seeds[i], i & 1) == 0, "world %u", (unsigned)seeds[i]);
        const int x = FLOOR(a.player.x), y = FLOOR(a.player.y), z = FLOOR(a.player.z);
        CHECK(world_get(&a.world, x, y - 1, z) == B_GRASS && y - 1 > SEA_LEVEL,
              "seed %u starts on grass (%d %d %d)", (unsigned)seeds[i], x, y, z);
        game_free(&a);
    }

    /* the title screen: the choices and moving between them */
    Title t = {0};
    CHECK(!title_key(&t, TK_DOWN, 0) && t.sel == 1 && !title_key(&t, TK_DOWN, 0) && t.sel == 1, "no world: New World and Quit Game");
    CHECK(title_key(&t, TK_OK, 0) == TITLE_QUIT, "Quit Game quits");
    title_key(&t, TK_UP, 0);
    CHECK(!title_key(&t, TK_OK, 0) && t.stage == STAGE_NEW && !strcmp(t.name, "World 1") && t.mode == MODE_SURVIVAL && t.difficulty == NORMAL && t.drops_all,
          "New World: how it is to be");
    CHECK(title_key(&t, TK_OK, 0) == TITLE_NEW && t.at == 0, "and Create is picked");
    for (int i = 0; i < 9; i++)
        title_key(&t, TK_UP, 0);
    CHECK(title_typing(&t) && t.sel == 0, "up at the name");
    for (int i = 0; i < 9; i++)
        title_key(&t, 0, '\b');
    title_key(&t, 0, ' ');
    for (const char *k = "Hill of many letters"; *k; k++)
        title_key(&t, 0, *k);
    CHECK(!strcmp(t.name, "Hill of many let"), "typed: '%s'", t.name);
    title_key(&t, TK_OK, 0), title_key(&t, 0, '4'), title_key(&t, 0, '2');
    CHECK(!strcmp(t.seed, "42") && worlds_seed(t.seed, 7) == 42 && worlds_seed("", 7) == 7 && worlds_seed("-1", 7) == 0xFFFFFFFFu &&
          worlds_seed("4294967295", 7) == 0xFFFFFFFFu && worlds_seed("hill", 7) == worlds_seed("hill", 9) && worlds_seed("hill", 7) != worlds_seed("Hill", 7), "and a seed");
    title_key(&t, TK_DOWN, 0), title_key(&t, TK_OK, 0);
    CHECK(t.mode == MODE_CREATIVE && !title_typing(&t) && !title_key(&t, 0, 'x'), "creative");
    title_key(&t, TK_DOWN, 0), title_key(&t, TK_RIGHT, 0), title_key(&t, TK_RIGHT, 0);
    CHECK(t.difficulty == PEACEFUL && !title_key(&t, TK_LEFT, 0) && t.difficulty == HARD, "round to peaceful, and back to hard");
    title_key(&t, TK_DOWN, 0), title_key(&t, TK_OK, 0), title_key(&t, TK_DOWN, 0), title_key(&t, TK_RIGHT, 0);
    CHECK(!t.drops_all && !title_key(&t, TK_OK, 0) && t.stage == STAGE_MAIN, "keeping your things; Cancel goes back");
    /* with worlds */
    memset(&t, 0, sizeof t);
    t.w[0] = (TitleWorld){.state = WORLD_FINE, .name = "One", .day = 3, .played = 4, .bytes = 5000};
    t.w[2] = (TitleWorld){.state = WORLD_FINE, .name = "Three", .day = 1, .played = 9, .bytes = 90000};
    t.w[3] = (TitleWorld){.state = WORLD_DAMAGED, .name = "Four"};
    CHECK(title_key(&t, TK_OK, 0) == TITLE_PLAY && t.at == 2, "Continue: the one played last");
    title_key(&t, TK_DOWN, 0);
    CHECK(!title_key(&t, TK_OK, 0) && t.stage == STAGE_LIST && t.sel == 1, "the list, the same one picked");
    title_draw(fb, &t);
    title_key(&t, TK_DOWN, 0), title_key(&t, TK_OK, 0);
    CHECK(t.stage == STAGE_WORLD && t.at == 3 && !title_key(&t, TK_OK, 0) && t.stage == STAGE_LIST && t.sel == 2, "a damaged one can only be deleted");
    title_key(&t, TK_DOWN, 0), title_key(&t, TK_OK, 0);
    CHECK(t.stage == STAGE_NEW && t.at == 1 && !strcmp(t.name, "World 2"), "a new one gets the first free place");
    CHECK(!title_key(&t, TK_BACK, 0) && t.stage == STAGE_LIST && !title_key(&t, TK_UP, 0), "back to the list");
    title_key(&t, TK_UP, 0), title_key(&t, TK_UP, 0), title_key(&t, TK_OK, 0);
    CHECK(t.stage == STAGE_WORLD && t.at == 0, "the first of them");
    title_key(&t, TK_DOWN, 0), title_key(&t, TK_OK, 0), title_key(&t, 0, '!'), title_key(&t, TK_OK, 0);
    CHECK(t.stage == STAGE_NAME && title_key(&t, TK_OK, 0) == TITLE_RENAME && !strcmp(t.name, "One!"), "renamed");
    title_key(&t, TK_BACK, 0), title_key(&t, TK_DOWN, 0);
    CHECK(title_key(&t, TK_OK, 0) == TITLE_COPY, "copied");
    title_key(&t, TK_DOWN, 0), title_key(&t, TK_OK, 0);
    CHECK(t.stage == STAGE_DELETE && !title_key(&t, TK_OK, 0) && t.stage == STAGE_WORLD, "Delete asks, and Cancel is picked");
    title_key(&t, TK_OK, 0), title_key(&t, TK_UP, 0);
    CHECK(title_key(&t, TK_OK, 0) == TITLE_DELETE, "deleted");
    CHECK(title_at(&t, 100, 120) == 0 && title_at(&t, 100, 145) == 1 && title_at(&t, 5, 5) == -1, "and where they are, for a mouse");
    for (int i = 0; i < TITLE_WORLDS; i++)
        t.w[i].state = WORLD_FINE;
    for (int st = 0; st < STAGES; st++) {      /* each screen draws, with five worlds */
        t.stage = st, t.sel = 0;
        title_draw(fb, &t);
    }
    t.stage = STAGE_WORLD, t.sel = 2;
    CHECK(!title_key(&t, TK_OK, 0) && t.say, "a sixth has no place");
    memset(&t, 0, sizeof t);
    CHECK(title_key(&t, TK_BACK, 0) == TITLE_QUIT, "Esc on the title quits");
    worlds_files();
    /* each picture: many colours, and any number the clock gives picks one of them */
    static uint16_t first[SCREEN_W * SCREEN_H];
    for (int i = 0; i < TITLE_PICTURES; i++) {
        static uint8_t used[S_END];
        int n = 0, same = 0;
        memset(used, 0, sizeof used);
        for (int k = 0; k < SCREEN_W * SCREEN_H; k++)
            n += !used[TITLE_PIXELS[i][k]], used[TITLE_PIXELS[i][k]] = 1;
        memset(&t, 0, sizeof t);
        t.picture = (unsigned)i;
        title_draw(first, &t);
        t.picture = 0xFFFFFFFFu / TITLE_PICTURES * TITLE_PICTURES - TITLE_PICTURES + (unsigned)i;
        title_draw(fb, &t);
        same = !memcmp(first, fb, sizeof first);
        CHECK(n > 200 && same, "title picture %d: %d colours, the same by any number", i, n);
        title_message(fb, "Making a new world...", "This takes a few seconds");
        CHECK(memcmp(first, fb, sizeof first), "and a message over it");
    }
    memset(&t, 0, sizeof t);
    for (int i = 0; i < TITLE_SPLASHES; i++) {        /* each yellow line is drawn, and clear of the first button's words */
        int yellow = 0, low = 0;
        t.splash = (unsigned)i;
        title_draw(fb, &t);
        for (int k = 0; k < SCREEN_W * SCREEN_H; k++)
            if (fb[k] == RGB(255, 255, 0))
                yellow++, low = k / SCREEN_W;
        CHECK(yellow > 150 && low < 108, "yellow line %d: %d pixels, down to row %d", i, yellow, low);
    }
    /* the letters: small ones too, each as wide as its ink */
    CHECK(draw_text_width("i", 1) == 1 && draw_text_width("ii", 1) == 3 && draw_text_width("W", 2) == 10 && !draw_text_width("", 1), "letters are as wide as they look");
    for (int c = '!'; c <= 'z'; c++) {
        const char one[2] = {(char)c, 0};
        int ink = 0;
        memset(fb, 0, sizeof fb), draw_text(fb, one, 0, 0, 1, 1);
        for (int k = 0; k < SCREEN_W * 8; k++)
            ink += fb[k];
        CHECK(ink > 0 || strchr("#$&;@[\\]^`", c), "'%c' has a picture", c);
    }
    /* pictures and cubes: every tool and thing has one; of the blocks the door, plants, the lantern and the bell */
    int flat = 0;
    for (int b = 1; b < B_HELD; b++)
        flat += item_icon(b) != 0;
    CHECK(flat == 6 && item_icon(B_DOOR) && item_icon(B_REEDS) && item_icon(B_LANTERN) && !item_icon(0) && !item_icon(B_CHEST),
          "only a few blocks have a picture (%d)", flat);
    for (int i = I_MORE; i < I_LATE; i++)
        CHECK(item_icon(i) && item_shape(i) && item_name(i)[0] && item_drop(item_shape(i), 1, 2, 3) == i, "shape %d has a picture and a name", i);
    for (int i = I_CUBES; i < I_MORE; i++)
        CHECK(!item_icon(i) && item_cube(i) == i - I_CUBES + B_CUBES && ITEM_OF(item_cube(i)) == i, "cube %d is drawn as one", i);
    for (int n = 0; n < ICON_COUNT; n++) {
        const int i = ICON_ITEM(n);
        CHECK(ICON_OF(i) == n && item_icon(i) == ICON_PIXELS[n] && item_name(i)[0], "thing %d has its own picture", i);
    }
    /* a new world: you look where it is open, not at a wall in front of your nose */
    static const uint32_t SEEDS[] = {605544043, 777, 4242, 1, 2, 3};
    int open = 0;
    for (int i = 0; i < 6; i++) {
        static Game ng;
        CHECK(game_init(&ng, SEEDS[i], MODE_SURVIVAL) == 0, "a new world");
        Camera c = game_camera(&ng);
        c.pitch = DEG(2);
        fix x, y, z;
        camera_forward(&c, &x, &y, &z);
        open += !world_pick(&ng.world, c.x, c.y, c.z, x, y, z, FIX(8)).hit;
        game_free(&ng);
    }
    CHECK(open == 6, "the first view is open (%d of 6)", open);
}

/* Part 3, standing still: a frame whose picture key is the last one's draws the very same
 * picture (so the calculator can leave that one on the screen), and the key changes when
 * the view does. */
/* The far land (far.h): its tops agree with the world's ground, it fills every ring and
 * follows the player, and it paints only sky. */
static void test_far(void)
{
    static Game fg;
    CHECK(game_init(&fg, 20261218u, MODE_CREATIVE) == 0, "a world for the far land");
    const World *w = &fg.world;
    const int x0 = FLOOR(fg.player.x), z0 = FLOOR(fg.player.z);
    /* villages from far off: every cell a block the far land knows, and none higher than its tile says (crops were) */
    {
        int villages = 0, odd = 0, over = 0;
        for (int ax = -12; ax < 12; ax++)
            for (int az = -12; az < 12; az++) {
                if (!village_in_area(w->seed, ax, az))
                    continue;
                villages++;
                const int n = (1 << VILLAGE_LOG) / 16;
                for (int k = 0; k < n * n; k++) {
                    static uint32_t cells[64];
                    const int high = worldgen_far_tile(w->seed, ax * n + k % n, az * n + k / n, 1, cells, 8);
                    for (int i = 0; i < 64; i++)
                        over += FAR_TOP(cells[i]) > high, odd += FAR_HI(cells[i]) > 15 || (FAR_HI(cells[i]) && !FAR_LEAF(cells[i]));
                }
            }
        CHECK(villages > 3 && !odd && !over, "far villages: %d of them, %d odd cells, %d over their tile", villages, odd, over);
    }
    /* the maps from the seed against the blocks of the world: the ground at each sample, and
     * the trees over it */
    int land = 0, land_ok = 0, leaves = 0, leaves_ok = 0, world_leaves = 0, found = 0, near_leaves = 0, near_ok = 0;
    static uint32_t tile[64];
    int halves = 0;
    for (int log = 1; log <= 3; log++)
        for (int tx = (x0 - 60) >> (3 + log); tx <= (x0 + 60) >> (3 + log); tx++)
            for (int tz = (z0 - 60) >> (3 + log); tz <= (z0 + 60) >> (3 + log); tz++) {
                const int high = worldgen_far_tile(w->seed, tx, tz, log, tile, 8);
                static uint32_t half[64];
                const int h0 = worldgen_far_rows(w->seed, tx, tz, log, half, 8, 0, 4);
                const int h1 = worldgen_far_rows(w->seed, tx, tz, log, half, 8, 4, 8);
                halves += memcmp(half, tile, sizeof tile) || (h0 > h1 ? h0 : h1) != high;
                int seen = 0;
                for (int i = 0; i < 64; i++) {
                    const uint32_t c = tile[i];
                    const int x = (tx * 8 + (i & 7)) * (1 << log) + (1 << log) / 2;
                    const int z = (tz * 8 + (i >> 3)) * (1 << log) + (1 << log) / 2;
                    const int top = FAR_Y(c) + FAR_HI(c) + 1;
                    seen = top > seen ? top : seen;
                    if (world_ground(w, x, z) < 0)
                        continue;                /* not made yet (start-up makes the nearest) */
                    int y = WORLD_H - 1;
                    while (y > 0 && (world_get(w, x, y, z) == B_AIR || block_shaped(world_get(w, x, y, z))))
                        y--;
                    const int b = world_get(w, x, y, z);
                    const int leaf = b == B_LEAVES || b == B_NEEDLES || b == B_PALE_LEAVES ||
                                     b == B_SAVANNA_LEAVES || b == B_RAIN_LEAVES ||
                                     b == B_AMBER_LEAVES || b == B_RUST_LEAVES || b == B_BLOSSOM_LEAVES || b == B_DARK_LEAVES;
                    land++;
                    land_ok += world_get(w, x, FAR_Y(c), z) == (int)FAR_BLOCK(c);
                    if (FAR_HI(c))                 /* (a ragged corner may be a block lower, and the
                                                    * coarser maps' trees one more) */
                    {
                        const int ok = abs(y - FAR_Y(c) - FAR_HI(c)) <= 1 + (log > 1) && b == (int)FAR_LEAF(c);
                        leaves++, leaves_ok += ok;
                        near_leaves += log == 1, near_ok += log == 1 && ok;
                    }
                    if (leaf)
                        world_leaves++, found += FAR_HI(c) > 0;
                }
                CHECK(high == seen, "a far tile's highest surface (%d, %d)", high, seen);
            }
    printf("  far land: %d samples, %d the world's ground; %d under crowns, %d as the world; "
           "%d leaves in the world, %d found\n", land, land_ok, leaves, leaves_ok, world_leaves, found);
    CHECK(!halves, "far tiles made a half at a time are the same (%d not)", halves);
    CHECK(land > 1000 && land_ok * 100 >= land * 95, "far ground is the world's (%d of %d)",
          land_ok, land);
    /* (the finest map works out the ground under each tree; the coarser ones take the nearest
     * sample's, so by a shore or a cliff one now and then stands where the world has none) */
    CHECK(near_leaves > 20 && near_ok * 100 >= near_leaves * 97, "the nearest far trees are the world's (%d of %d)",
          near_ok, near_leaves);
    CHECK(leaves > 40 && leaves_ok * 100 >= leaves * 85, "far trees are the world's (%d of %d)",
          leaves_ok, leaves);
    CHECK(found * 100 >= world_leaves * 85, "and few are missed (%d of %d)", found, world_leaves);

    /* how the land lies to the light, from the south-west: level, rising to the east (it faces it), falling */
    {
        static uint32_t c[64];
        int wrong = 0;
        for (int way = -1; way <= 1; way++) {
            for (int i = 0; i < 64; i++)
                c[i] = FAR_CELL(B_STONE, 30 + way * 4 * (i & 7) / 2);
            c[9] = FAR_CROWNED(c[9], 6, 3, B_LEAVES, 1), c[10] = FAR_CELL(B_WATER, 30 + way * 4);
            const uint32_t crown = c[9], sea = c[10];
            far_lie(c, 8, 8, 0, 8, 1);
            for (int i = 0; i < 64; i++)
                if (i != 9 && i != 10)
                    wrong += FAR_LIE(c[i]) != (way == 0 ? FAR_LEVEL : way > 0 ? 0u : 3u) &&
                             (i & 7) != 0 && (i & 7) != 7 && (i >> 3) != 1;
            wrong += c[9] != crown || c[10] != sea;
        }
        CHECK(!wrong, "far slopes face the light or turn from it (%d wrong)", wrong);
    }

    /* filling: every ring of every level, a frame's share at a time */
    FarMap *m = &fg.far;
    world_stream(&fg.world, x0, z0, SLOTS * SLOTS);
    int frames = 0;
    while (far_update(m, w, x0, z0, FAR_BUDGET))
        frames++;
    CHECK(far_filled(m) && m->made == 216u + 952u + 960u + 960u, "the far maps filled: %u tiles in %d frames",
          m->made, frames);
    for (int l = 0; l < FAR_LEVELS; l++)
        CHECK(far_ready(m, l, fg.player.x, fg.player.z) >= FAR_REACH[l], "level %d reaches %d", l,
              far_ready(m, l, fg.player.x, fg.player.z));
    /* level 0 is the world, block for block, buildings and all */
    int same = 0, columns = 0;
    for (int x = x0 - 70; x <= x0 + 70; x++)
        for (int z = z0 - 70; z <= z0 + 70; z++) {
            if (x > x0 - 40 && x < x0 + 40 && z > z0 - 40 && z < z0 + 40)
                continue;                        /* (nearer: not made) */
            const uint32_t c = m->lv[0].cell[far_slot(x, z)];
            int y = WORLD_H - 1;
            while (y > 0 && (world_get(w, x, y, z) == B_AIR || block_shaped(world_get(w, x, y, z))))
                y--;
            columns++;
            same += y == FAR_Y(c) + FAR_HI(c) &&
                    world_get(w, x, y, z) == (int)(FAR_HI(c) ? FAR_LEAF(c) : FAR_BLOCK(c));
        }
    CHECK(columns > 10000 && same == columns, "level 0 is the world's own (%d of %d)", same, columns);
    /* the dark woods' trees and the others have crowns there, not walls of leaves */
    {
        const int x = x0 + 60, z = z0 + 60;
        static const struct { uint8_t log, leaf; } T[] = {{B_DARK_LOG, B_DARK_LEAVES}, {B_LOG, B_BLOSSOM_LEAVES}, {B_TOAD_STEM, B_TOAD_CAP}};
        for (int k = 0; k < 3; k++) {
            for (int y = world_ground(w, x, z) + 1; y < WORLD_H; y++)
                world_set(&fg.world, x, y, z, B_AIR);
            const int g = world_ground(w, x, z);
            for (int y = 1; y <= 7; y++)
                world_set(&fg.world, x, g + y, z, y <= 5 ? T[k].log : T[k].leaf);
            far_reset(m, w->seed);
            far_update(m, w, x0, z0, FAR_ALL);
            const uint32_t c = m->lv[0].cell[far_slot(x, z)];
            CHECK(FAR_LEAF(c) == T[k].leaf && FAR_LO(c) == 6 && FAR_HI(c) == 7 && FAR_TRUNK(c) && FAR_Y(c) == g,
                  "a tree of kind %d has a crown far off", k);
        }
    }
    const unsigned made0 = m->made;
    world_stream(&fg.world, x0 + 41, z0 - 13, SLOTS * SLOTS);
    while (far_update(m, w, x0 + 41, z0 - 13, FAR_BUDGET))
        frames++;
    CHECK(far_filled(m), "after a walk they are full again");
    CHECK(m->made - made0 < 3088u / 2, "a walk makes only the new tiles (%u)", m->made - made0);
    /* what is built is seen from far off: a tower where the player was, looked at from 60
     * blocks away */
    world_stream(&fg.world, x0, z0, SLOTS * SLOTS);
    while (far_update(m, w, x0, z0, FAR_ALL))
        ;
    for (int y = 40; y < 62; y++)
        world_set(&fg.world, x0, y, z0, B_BRICKS);
    world_stream(&fg.world, x0 + 60, z0, SLOTS * SLOTS);
    while (far_update(m, w, x0 + 60, z0, FAR_ALL))
        ;
    CHECK((m->lv[0].cell[far_slot(x0, z0)] & ~(3u << 17)) == FAR_CELL(B_BRICKS, 61), "a tower built there shows");
    world_stream(&fg.world, x0 + 41, z0 - 13, SLOTS * SLOTS);
    while (far_update(m, w, x0 + 41, z0 - 13, FAR_ALL))
        ;

    /* drawing: from up high, the far land paints only what was sky: in each row, the pixels
     * it changes were all one colour (that row's sky) */
    fg.player.y += FIX(30);
    fg.player.pitch = DEG(-10);
    const Camera c = game_camera(&fg);
    static uint16_t sky_only[SCREEN_W * SCREEN_H];
    render_set_far(0);
    render_world(sky_only, w, &c, 2, -1);
    render_set_far(m);
    render_world(fb, w, &c, 2, -1);
    render_set_far(0);
    int painted = 0, stray = 0;
    for (int y = 0; y < SCREEN_H; y++) {
        int first = -1;
        for (int x = 0; x < SCREEN_W; x++) {
            const int i = y * SCREEN_W + x;
            if (fb[i] == sky_only[i])
                continue;
            painted++;
            if (first < 0)
                first = sky_only[i];
            else
                stray += sky_only[i] != first;
        }
    }
    printf("  far land: %d pixels painted from up high\n", painted);
    CHECK(painted > 2000 && !stray, "the far land paints only sky (%d painted, %d not sky)",
          painted, stray);

    /* the most distant land is kept from picture to picture (render.c): much the same picture as
     * walking all the way out each time, the very same one again once all of it is drawn, and
     * after a walk it catches up while you stand */
    {
        static uint16_t walked[SCREEN_W * SCREEN_H], again[SCREEN_W * SCREEN_H];
        Camera kc = c;
        for (int v = 0; v < 6; v++) {
            kc.yaw = (c.yaw + DEG(60 * v)) & (ANGLE_STEPS - 1);
            kc.x += v ? FIX(3) : 0;
            render_set_far(m);
            render_far_keep = 0;
            render_world(walked, w, &kc, 2, -1);
            render_far_keep = 1;
            for (int i = 0; i < 40; i++)
                render_world(again, w, &kc, 2, -1);
            render_world(fb, w, &kc, 2, -1);
            render_set_far(0);
            int off = 0, land_px = 0, differ = 0;
            render_world(sky_only, w, &kc, 2, -1);
            for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
                differ += fb[i] != again[i];
                land_px += walked[i] != sky_only[i];
                /* the same colour, or nearly, a dot away at the most */
                int near = 0;
                for (int j = 0; j < 25 && !near; j++) {
                    const int x = i % SCREEN_W + j % 5 - 2, y = i / SCREEN_W + j / 5 - 2;
                    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H)
                        continue;
                    const int o = walked[y * SCREEN_W + x];
                    near = abs((o >> 11) - (fb[i] >> 11)) + abs((o >> 6 & 31) - (fb[i] >> 6 & 31)) +
                           abs((o & 31) - (fb[i] & 31)) <= 9;
                }
                off += !near;
            }
            CHECK(!differ, "standing still the kept land stays as it is (%d px differ)", differ);
            CHECK(off * 100 <= land_px * 3, "the kept land is where a walk finds it (%d of %d px off)", off, land_px);
        }
    }

    /* sharpening: a picture drawn a ray per pixel in parts, over the buffer of another
     * picture, is render_world's (far land, a box and the target included), level and from
     * up high */
    static uint16_t whole[SCREEN_W * SCREEN_H];
    for (int v = 0; v < 2; v++) {
        fg.player.pitch = DEG(v ? -10 : -3);
        fg.player.y -= v ? 0 : FIX(30);
        Camera sc = game_camera(&fg);
        RBox bx = {.hx = FIX_ONE / 2, .hy = FIX_ONE / 2, .hz = FIX_ONE / 2, .r = 200, .g = 120, .b = 90};
        bx.x = sc.x + 6 * fsin(sc.yaw), bx.y = sc.y - FIX(1), bx.z = sc.z + 6 * fcos(sc.yaw);
        const int32_t tgt = (int32_t)WIDX(FLOOR(sc.x) + 2, FLOOR(sc.y) - 2, FLOOR(sc.z) + 3);
        render_set_far(m);
        render_set_boxes(&bx, 1);
        render_world(whole, w, &sc, 1, tgt);
        render_world(fb, w, &sc, 2, tgt);              /* what the buffer held before */
        for (int part = 0; part < 8; part++) {
            if (part == 7)
                render_set_boxes(&bx, 1);
            render_world_part(fb, w, &sc, 1, tgt, part, 8);
        }
        render_set_far(0);
        long differ = 0;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            differ += fb[i] != whole[i];
        CHECK(differ == 0, "a picture sharpened in 8 parts is the whole one (%s; %ld px differ)",
              v ? "from up high" : "level", differ);
        /* made without its box, which is put on over a copy afterwards (the animals moving
         * over a sharp picture): the same again */
        render_set_far(m);
        render_boxes_later = 1;
        for (int part = 0; part < 8; part++)
            render_world_part(fb, w, &sc, 1, tgt, part, 8);
        render_boxes_later = 0;
        const int left = render_boxes_left;
        render_set_boxes(&bx, 1);
        render_boxes_over(fb, w, &sc);
        render_set_far(0);
        differ = 0;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            differ += fb[i] != whole[i];
        CHECK(left && differ == 0 && render_boxes_drawn == 1, "the box put on afterwards: the "
              "same picture (%s; %ld px differ, %d drawn)", v ? "from up high" : "level", differ,
              render_boxes_drawn);
        if (!v)
            fg.player.y += FIX(30);
    }
    game_free(&fg);
}

/* Standing still a minute (main_game_nspire.c's loop, still.c): how often a sharp picture
 * on the screen is replaced by a blurred one, and how much of the time it is sharp. */
static void still_minute(Game *g, const char *what, int *flips, int *sharp_frames)
{
    Still st;
    still_start(&st, 8);
    Input none = {0};
    int sharp = 0;
    *flips = *sharp_frames = 0;
    for (int f = 0; f < 2000; f++) {
        game_update(g, &none, 30);
        uint32_t key[GAME_KEYS];
        game_picture_keys(g, 2, key);
        const int next = still_next(&st, key, 1, render_light_ready() ? STILL_READY : STILL_WAIT);
        if (next != STILL_DRAW)
            game_light_idle(g);
        switch (next) {
        case STILL_DRAW:
            game_draw(g, fb, 2);              /* (for render_sky_shown, as in the game) */
            *flips += sharp;
            sharp = 0;
            break;
        case STILL_SHARPEN:
            if (st.up) {
                game_draw(g, fb, 2);
                st.no_animals = 1;            /* (not under water) */
                sharp = 1;
            }
            break;
        }
        *sharp_frames += sharp;
    }
    printf("  a minute standing still, %s: the sharp picture replaced by a blurred one %d "
           "times; sharp %d of 2000 frames\n", what, *flips, *sharp_frames);
}

static void test_standing_still(void)
{
    render_waves = render_wind = 0;     /* (what moves by itself: test_waves, test_wind) */
    static Game sg;
    static uint16_t last[SCREEN_W * SCREEN_H];
    CHECK(game_init(&sg, 777, MODE_SURVIVAL) == 0, "a world to stand still in");
    Input none = {0};
    /* the far chunks made first (half a chunk a frame), and all of the far land's maps
     * at once, as when a world is opened */
    far_update(&sg.far, &sg.world, FLOOR(sg.player.x), FLOOR(sg.player.z), FAR_ALL);
    for (int f = 0; f < 1200; f++)
        game_update(&sg, &none, 16);
    far_update(&sg.far, &sg.world, FLOOR(sg.player.x), FLOOR(sg.player.z), FAR_ALL);
    uint32_t key = 0;
    int same = 0, wrong = 0, changed = 0;
    for (int f = 0; f < 240; f++) {
        game_update(&sg, &none, 16);
        const uint32_t k = game_picture_key(&sg, 2);
        game_draw(&sg, fb, 2);
        if (f > 0 && k == key) {
            same++;
            wrong += memcmp(fb, last, sizeof last) != 0;
        } else {
            changed++;
        }
        memcpy(last, fb, sizeof last);
        key = k;
    }
    printf("  standing still: %d of 240 frames the same picture key, %d changed\n", same, changed);
    CHECK(same >= 150 && !wrong, "the same key, the same picture (%d frames, %d not the same)",
          same, wrong);
    const uint32_t k0 = game_picture_key(&sg, 2);
    sg.player.yaw = (sg.player.yaw + 1) & ANGLE_MASK;
    const uint32_t k1 = game_picture_key(&sg, 2);
    sg.slot = (sg.slot + 1) % HOTBAR_SLOTS;
    const uint32_t k2 = game_picture_key(&sg, 2);
    sg.day_ms = NIGHT_MS + 1000;        /* night: another light, once the tables have it */
    for (int i = 0; i < 12; i++)
        game_light_idle(&sg);
    const uint32_t k3 = game_picture_key(&sg, 2);
    CHECK(k0 != k1 && k1 != k2 && k2 != k3 && k0 != game_picture_key(&sg, 1),
          "the key changes with a turn, the hotbar, the time of day and the detail");
    /* the key's parts: each change in its own (main_game_nspire.c keeps a sharp picture up
     * through the slow and HUD ones) */
    uint32_t a[GAME_KEYS], b[GAME_KEYS];
    game_picture_keys(&sg, 2, a);
    sg.slot = (sg.slot + 1) % HOTBAR_SLOTS;
    game_picture_keys(&sg, 2, b);
    CHECK(a[KEY_CAMERA] == b[KEY_CAMERA] && a[KEY_WORLD] == b[KEY_WORLD] &&
          a[KEY_SLOW] == b[KEY_SLOW] && a[KEY_HUD] != b[KEY_HUD], "the hotbar changes only the HUD key");
    sg.player.yaw = (sg.player.yaw + 1) & ANGLE_MASK;
    game_picture_keys(&sg, 2, a);
    CHECK(a[KEY_CAMERA] != b[KEY_CAMERA] && a[KEY_HUD] == b[KEY_HUD], "a turn changes the camera key");
    /* a minute standing still by day, the sun off the screen: neither the camera nor the
     * world in view changes (the sun's angle, which steps every 0.17 s, used to count, and
     * made a sharpened picture flicker), and the picture stays the same */
    sg.day_ms = DAY_MS / 4;
    sg.player.pitch = DEG(-20);
    for (int f = 0; f < 40; f++)        /* (the hand settles after the slots changed) */
        game_update(&sg, &none, 30);
    game_draw(&sg, last, 2);            /* (from night to day: its light all there) */
    render_day_now();
    game_draw(&sg, last, 2);
    int view_changes = 0, slow_changes = 0, differ = 0;
    animals_reset(&sg.animals, 1);
    game_picture_keys(&sg, 2, a);
    for (int f = 0; f < 2000; f++) {
        sg.animals.spawn_ms = -100000;  /* (one that walks into view is another picture, and another key) */
        game_update(&sg, &none, 30);
        game_picture_keys(&sg, 2, b);
        view_changes += a[KEY_CAMERA] != b[KEY_CAMERA] || a[KEY_WORLD] != b[KEY_WORLD];

        if (a[KEY_SLOW] != b[KEY_SLOW]) {   /* (the shadows, a step on: another picture) */
            slow_changes++;
            game_draw(&sg, last, 2);
        }
        if (f % 500 == 499) {
            game_draw(&sg, fb, 2);
            differ += memcmp(fb, last, sizeof last) != 0;
        }
        memcpy(a, b, sizeof a);
    }
    printf("  a minute standing still: %d view changes, %d slow ones\n", view_changes, slow_changes);
    CHECK(view_changes == 0 && slow_changes <= 4 && differ == 0 && !render_sky_shown,
          "a minute standing still, the sun out of view: only the shadows move (%d, %d, %d pictures differ)",
          view_changes, slow_changes, differ);
    /* looking at the sun, its moving changes only the slow key */
    sg.day_ms = 20000;                  /* the sun low in the east */
    for (int pitch = 0; pitch <= 40 && !render_sky_shown; pitch += 20)
        for (int yaw = 0; yaw < 360 && !render_sky_shown; yaw += 20) {
            sg.player.yaw = DEG(yaw) & ANGLE_MASK, sg.player.pitch = DEG(pitch);
            game_draw(&sg, fb, 2);
        }
    game_picture_keys(&sg, 2, a);
    sg.day_ms += 400;
    game_picture_keys(&sg, 2, b);
    CHECK(render_sky_shown && a[KEY_SLOW] != b[KEY_SLOW] && a[KEY_CAMERA] == b[KEY_CAMERA] &&
          a[KEY_WORLD] == b[KEY_WORLD], "with the sun in view, its moving changes the slow key only");
    /* a flicker seen in play (2026-12-21): looking at the sun, standing still */
    int flips, sharp_frames;
    still_minute(&sg, "the sun in view", &flips, &sharp_frames);
    CHECK(flips == 0 && sharp_frames > 1900, "looking at the sun, the picture stays sharp (%d "
          "flips, sharp %d of 2000 frames)", flips, sharp_frames);
    game_free(&sg);
    /* animals about: blurred while one moves in view, but no quick flicker */
    static Game ag2;
    CHECK(game_init(&ag2, 20261218u, MODE_SURVIVAL) == 0, "a world with animals");
    for (int f = 0; f < 3000; f++)
        game_update(&ag2, &none, 30);
    still_minute(&ag2, "animals about", &flips, &sharp_frames);
    CHECK(flips == 0 && sharp_frames > 1900, "with animals about, the picture stays sharp (%d "
          "flips, sharp %d of 2000 frames)", flips, sharp_frames);
    game_free(&ag2);
    render_waves = render_wind = 1;
}

/* The hostile creatures (foes.h): each finds you and hurts you in its own way, can be fought off,
 * leaves something, and comes and goes as it should. */
#define NIGHT_AT (NIGHT_MS + 5000u)
/* a walled yard 25 x 25 of `ground` under an open sky, you in the middle; pool: water 4 deep */
static void foe_yard(Game *g, int ground, int pool)
{
    World *w = &g->world;
    const int px = FLOOR(g->spawn_x), pz = FLOOR(g->spawn_z), y0 = 40;
    for (int dx = -13; dx <= 13; dx++)
        for (int dz = -13; dz <= 13; dz++) {
            const int wall = dx == -13 || dx == 13 || dz == -13 || dz == 13;
            for (int y = y0 - 5; y < WORLD_H; y++)
                world_set(w, px + dx, y, pz + dz, y < y0 + 5 && wall ? B_STONE : y >= y0 ? B_AIR
                          : pool && y > y0 - 5 ? B_WATER : (uint8_t)ground);
        }
    player_place(&g->player, w, FIX(px) + FIX_ONE / 2, FIX(pool ? y0 - 1 : y0), FIX(pz) + FIX_ONE / 2);
    g->player.yaw = g->player.pitch = 0;
    foes_reset(&g->foes, 1), animals_reset(&g->animals, 1);
    g->wilds.seek_ms = -1000000000;                     /* (no nests and hearts in the trees round it) */
    g->health = HEALTH_MAX, g->knocked_out = 0, g->day_ms = NIGHT_AT, g->safe_ms = 0;
}

/* every block of the yard (round where the world was made, whatever the blows did to you) */
static uint32_t yard_sum(const Game *g)
{
    const int px = FLOOR(g->spawn_x), pz = FLOOR(g->spawn_z);
    uint32_t h = 2166136261u;
    for (int dx = -13; dx <= 13; dx++)
        for (int dz = -13; dz <= 13; dz++)
            for (int y = 30; y < 50; y++)
                h = (h ^ world_get(&g->world, px + dx, y, pz + dz)) * 16777619u;
    return h;
}

/* not in a block */
static int foe_stuck(const World *w, const Foe *f)
{
    return block_solid(world_get(w, FLOOR(f->x), FLOOR(f->y + FIX_ONE / 8), FLOOR(f->z)));
}

/* each kind on its own, `from` to `to` (in two groups, side by side) */
static void foes_one_by_one(int from, int to)
{
    static Game g;
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for foes");
    World *w = &g.world;
    Foes *z = &g.foes;
    const Input none = {0};
    Input in = {0};
    for (int kind = from; kind < to; kind++) {
        const int fish = kind == F_SEA_ZOMBIE || kind == F_SENTINEL || kind == F_ELDER, splits = kind == F_SLIME || kind == F_MAGMA;
        foe_yard(&g, B_GRASS, fish);
        const fix x = g.player.x + FIX(3), zz = g.player.z + FIX(6);
        const int i = foes_put(z, kind, x, g.player.y - (fish ? FIX(1) : 0) + (kind == F_GLOOMWING ? FIX(2) : 0), zz, DEG(180));
        z->f[i].cross = kind == F_TUSKER;
        z->f[i].band = 1;                           /* (the day doesn't take it) */
        const uint32_t before = yard_sum(&g);
        const int edits = world_edit_count(w);
        int first = 0, blows = 0, stuck = 0, most = 0, wound = 0;
        static RBox boxes[FOES_BOXES];
        for (int f = 1; f <= 500; f++) {
            const int had = g.health;
            z->spawn_ms = -100000;
            in = none, in.jump = fish;
            game_update(&g, &in, 40);
            if (g.health < had)
                blows++, wound += had - g.health, first = first ? first : f * 40;
            g.health = HEALTH_MAX, g.knocked_out = 0;
            stuck += z->f[i].alive && foe_stuck(w, &z->f[i]);
            const int n = foes_boxes(z, 7, boxes, FOES_BOXES);
            most = n > most ? n : most;
        }
        printf("  %-14s first hurts after %5d ms; %2d blows, %2d points in 20 s; up to %2d boxes\n", foe_name(kind),
               first, blows, wound, most);
        CHECK(first > 300 && first < 14000, "a %s gets to you, and not at once (%d ms)", foe_name(kind), first);
        CHECK(kind == F_PUFFCAP ? blows == 1 && !z->f[i].alive : blows >= 2, "and %s (%d blows)",
              kind == F_PUFFCAP ? "bursts once" : "goes on", blows);
        CHECK(!stuck, "a %s never stands in a block (%d frames)", foe_name(kind), stuck);
        CHECK(most <= FOE_BOXES + SHOTS_MAX + (kind == F_CALLER ? 2 * (JAWS_MAX + FOE_BOXES) : 0), "%d boxes at most", most);
        if (kind == F_PUFFCAP)
            CHECK(yard_sum(&g) != before && world_edit_count(w) > edits + 10 && world_edit_count(w) < edits + 200,
                  "a burst takes blocks with it (%d)", world_edit_count(w) - edits);
        else if (kind == F_DRIFTER)
            CHECK(world_edit_count(w) < edits + 400, "its blasts are small ones (%d)", world_edit_count(w) - edits);
        else
            CHECK(yard_sum(&g) == before && world_edit_count(w) == edits, "a %s breaks nothing", foe_name(kind));

        /* fought with a sword, through the keys: it falls, and leaves something */
        foe_yard(&g, B_GRASS, fish);
        memset(g.inv, 0, sizeof g.inv);
        g.inv[0] = (Slot){.item = I_IRON_SWORD, .count = 1}, g.slot = 0;
        const int k = foes_put(z, kind, g.player.x, g.player.y, g.player.z + FIX_FRAC(22, 10), DEG(180));
        z->f[k].mood = M_ROAM;
        const int had = z->f[k].hp;
        g.player.pitch = -DEG(35);
        z->spawn_ms = -100000;
        in = none, in.break_held = 1;
        game_update(&g, &in, 40);
        const int blow = kind == F_LURKER ? (item_blow(I_IRON_SWORD) + 2) / 5 : item_blow(I_IRON_SWORD);      /* (its shell is shut) */
        CHECK(z->f[k].hp == had - blow, "a %s is struck at once (%d of %d left)", foe_name(kind),
              z->f[k].hp, had);
        const int slain = z->slain;
        int tries = 0;
        while (z->slain == slain && tries < 60 + had / 6) {        /* (aimed at by hand: it flies back) */
            int item, n;
            tries++;
            if (foes_strike(z, k, item_blow(I_IRON_SWORD), g.player.x, g.player.z, &g.chips, &item, &n))
                CHECK(splits ? !n && foes_count(z) == 3 : kind == F_IMP ? !n : kind == F_SENTINEL ? item_valid(item) : n > 0 && item_valid(item),
                      "a %s leaves %d of %d", foe_name(kind), n, item);
        }
        CHECK(z->slain == slain + 1 && tries < 10 + had / (kind == F_LURKER ? 1 : 7), "a %s falls after %d more blows", foe_name(kind), tries);
        for (int f = 0; f < 15; f++)
            z->spawn_ms = -100000, foes_update(z, w, &(Prey){.x = g.player.x + FIX(30), .y = g.player.y, .z = g.player.z,
                                               .eye = P_EYE, .prey = 1, .night = 1}, &g.chips, 40);
        CHECK(!z->f[k].alive || splits, "and is gone");

        /* in a closed house, 3 x 3 inside, nothing gets at you, by day or night, wherever you stand */
        if (fish || kind == F_DRIFTER)                  /* (it blows a hole in it) */
            continue;
        foe_yard(&g, B_GRASS, 0);
        fx_clear(&g.fx);                                /* (a cave spider's poison from before) */
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++)
                for (int y = 40; y < 44; y++)
                    if (y == 43 || dx == -2 || dx == 2 || dz == -2 || dz == 2)
                        world_set(w, FLOOR(g.spawn_x) + dx, y, FLOOR(g.spawn_z) + dz, B_PLANKS);
        for (int f = 0; f < 750; f++) {
            if (f % 250 == 0)
                for (int m = 0; m < 3; m++) {
                    const int o = foes_put(z, kind, g.spawn_x + FIX(m * 4 - 4), g.player.y + (kind == F_GLOOMWING ? FIX(2) : 0),
                                           g.spawn_z + FIX(m & 1 ? 4 : -4), DEG(90 * m));
                    if (o >= 0)
                        z->f[o].cross = 1, z->f[o].seen = 1, z->f[o].lost_ms = 0, z->f[o].mood = M_HUNT;
                }
            player_place(&g.player, w, FIX(FLOOR(g.spawn_x)) + FIX_ONE / 2 + (f / 250 - 1) * FIX_FRAC(19, 16), FIX(40),
                         FIX(FLOOR(g.spawn_z)) + FIX_ONE / 2);
            z->spawn_ms = -100000;
            for (int m = 0; m < FOES_MAX; m++)
                z->f[m].lost_ms = 0, z->f[m].call_ms = 0;       /* it knows you are there (the stonegrim's cry goes through: test_deeps_city) */
            game_update(&g, &none, 40);
        }
        CHECK(g.health == HEALTH_MAX, "a house keeps a %s out (%d left)", foe_name(kind), g.health);
    }

    game_free(&g);
}

static void test_foes_a(void) { foes_one_by_one(0, F_KINDS / 2); }
static void test_foes_b(void) { foes_one_by_one(F_KINDS / 2, F_CINDER); }
static void test_foes_c(void) { foes_one_by_one(F_CINDER, F_DRAGON); }

static void test_foes(void)
{
    static Game g;
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for foes");
    World *w = &g.world;
    Foes *z = &g.foes;
    const Input none = {0};
    Input in = {0};

    /* what it leaves goes in the bag; holding the key strikes again, but not every frame */
    foe_yard(&g, B_GRASS, 0);
    memset(g.inv, 0, sizeof g.inv);
    int struck = 0;
    foes_put(z, F_STONEGRIM, g.player.x, g.player.y, g.player.z + FIX(2), DEG(180));
    in = none, in.break_held = 1;
    for (int f = 0; f < 75; f++) {
        const int hp = z->f[0].hp;
        z->spawn_ms = -100000, z->f[0].mood = M_REST, z->f[0].ms = 1000;
        z->f[0].x = g.player.x, z->f[0].z = g.player.z + FIX(2), z->f[0].y = g.player.y, z->f[0].air = 0;
        game_update(&g, &in, 40);
        struck += z->f[0].hp < hp;
    }
    CHECK(struck >= 6 && struck <= 8, "held for 3 s: %d blows", struck);
    z->f[0].hp = 1;
    for (int f = 0; f < 20; f++)
        z->spawn_ms = -100000, game_update(&g, &in, 40);
    int left = 0, lights = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        left += g.drops.d[i].alive && g.drops.d[i].s.item == I_UMBRITE, lights += g.drops.d[i].alive && g.drops.d[i].xp;
    CHECK(left > 0 && lights > 0, "what it leaves lies on the ground (%d, %d)", left, lights);
    player_place(&g.player, w, g.player.x, g.player.y, g.player.z + FIX(2));
    for (int f = 0; f < 30; f++)
        z->spawn_ms = -100000, game_update(&g, &none, 40);
    CHECK(inv_count(g.inv, I_UMBRITE) > 0 && g.xp > 0, "walked over, it is in the bag (%d), and %d points",
          inv_count(g.inv, I_UMBRITE), g.xp);
    CHECK(item_blow(0) == 1 && item_blow(B_STONE) == 1 && item_blow(I_UMBRITE_SWORD) > item_blow(I_IRON_SWORD) &&
          item_blow(I_IRON_AXE) > item_blow(I_IRON_SWORD) && item_blow(I_IRON_SWORD) > item_blow(I_IRON_PICK) &&
          item_blow(I_IRON_SWORD) * item_blow_ms(I_IRON_AXE) > item_blow(I_IRON_AXE) * item_blow_ms(I_IRON_SWORD),
          "an axe strikes hardest, a sword most in the same time");

    /* a frost skeleton's arrow slows you for a while */
    foe_yard(&g, B_SNOW, 0);
    foes_put(z, F_FROST, g.player.x, g.player.y, g.player.z + FIX(6), DEG(180));
    int chilled = 0;
    for (int f = 0; f < 200 && !chilled; f++)
        z->spawn_ms = -100000, game_update(&g, &none, 40), chilled = g.player.chill_ms;
    CHECK(chilled > 0, "chilled");
    z->f[0].alive = 0;
    for (int f = 0; f < 90; f++)
        z->spawn_ms = -100000, game_update(&g, &none, 40);
    CHECK(g.player.chill_ms == 0, "and warm again");

    /* out of its reach by the time the blow falls: it misses */
    foe_yard(&g, B_GRASS, 0);
    foes_put(z, F_ZOMBIE, g.player.x, g.player.y, g.player.z + FIX_FRAC(13, 10), DEG(180));
    int wound_up = 0, hurt = 0;
    for (int f = 0; f < 60; f++) {
        z->spawn_ms = -100000;
        in = none, in.move_z = -(wound_up > 0);
        game_update(&g, &in, 40);
        wound_up += z->f[0].mood == M_WIND, hurt += g.health < HEALTH_MAX;
        if (wound_up && z->f[0].mood == M_REST)
            break;
    }
    CHECK(wound_up > 5 && !hurt, "a step back in time (%d frames of warning, %d hurt)", wound_up, hurt);

    /* a blow says whose it was and from which side, and closes the bag you are looking into */
    for (int side = 0; side < 4; side++) {
        static const int8_t AT[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};       /* front, right, behind, left */
        foe_yard(&g, B_GRASS, 0);
        foes_put(z, F_ZOMBIE, g.player.x + AT[side][0] * FIX_FRAC(13, 10), g.player.y, g.player.z + AT[side][1] * FIX_FRAC(13, 10),
                 DEG(180) + side * DEG(90));
        in = none, in.bag = 1;
        game_update(&g, &in, 40);
        CHECK(g.bag_open, "the bag is open");
        for (int f = 0; f < 100 && g.health == HEALTH_MAX; f++)
            z->spawn_ms = -100000, game_update(&g, &none, 40);
        CHECK(g.health < HEALTH_MAX && !g.bag_open, "a blow closes the bag");
        CHECK(g.hurt_by == HURT_FOE + F_ZOMBIE && g.hurt_from == FROM_FRONT + side, "by %d, from %d of %d", g.hurt_by, g.hurt_from,
              FROM_FRONT + side);
    }
    /* an archer with its back to a wall and you before it still shoots */
    foe_yard(&g, B_GRASS, 0);
    foes_put(z, F_SKELETON, g.player.x, g.player.y, g.player.z + FIX(12), DEG(180));
    player_place(&g.player, w, g.player.x, g.player.y, g.player.z + FIX(10));
    int shots = 0;
    for (int f = 0; f < 250; f++) {
        const int had = g.health;
        z->spawn_ms = -100000;
        game_update(&g, &none, 40);
        shots += g.health < had, g.health = HEALTH_MAX;
    }
    CHECK(shots >= 2, "cornered, it shoots: %d hits in 10 s", shots);
    /* nothing can be put where one stands; beside it, yes; and beaten it falls over in one piece */
    foe_yard(&g, B_GRASS, 0);
    foes_put(z, F_ZOMBIE, FIX(FLOOR(g.spawn_x)) + FIX_ONE / 2, FIX(40), FIX(FLOOR(g.spawn_z) + 3) + FIX_ONE / 2, 0);
    CHECK(foes_in(z, FLOOR(g.spawn_x), 40, FLOOR(g.spawn_z) + 3) && foes_in(z, FLOOR(g.spawn_x), 41, FLOOR(g.spawn_z) + 3) &&
          !foes_in(z, FLOOR(g.spawn_x), 42, FLOOR(g.spawn_z) + 3) && !foes_in(z, FLOOR(g.spawn_x) + 1, 40, FLOOR(g.spawn_z) + 3) &&
          !foes_in(z, FLOOR(g.spawn_x), 39, FLOOR(g.spawn_z) + 3), "it fills its two blocks and no other");
    {
        static RBox bx[FOES_BOXES];
        const int whole = foes_boxes(z, 7, bx, FOES_BOXES);
        int item, n, lowest = 99;
        z->f[0].hp = 1;
        foes_strike(z, 0, 5, g.player.x, g.player.z, &g.chips, &item, &n);
        for (int f = 0; f < 12; f++) {
            z->spawn_ms = -100000, game_update(&g, &none, 40);
            fix top = 0;
            const int now = foes_boxes(z, 7, bx, FOES_BOXES);
            for (int i = 0; i < now; i++)
                top = bx[i].y - z->f[0].y > top ? bx[i].y - z->f[0].y : top;
            CHECK(now == whole, "in one piece (%d of %d boxes)", now, whole);
            const int tenths = (int)(top * 10 >> 16);
            lowest = tenths < lowest ? tenths : lowest;
        }
        CHECK(lowest < 7, "flat on the ground at the end (%d tenths)", lowest);
        for (int f = 0; f < 5; f++)
            z->spawn_ms = -100000, game_update(&g, &none, 40);
        CHECK(!z->f[0].alive && !foes_boxes(z, 7, bx, FOES_BOXES), "and gone");
    }
    /* a sword's blow stops one that is drawing back, and throws it; a bare hand does neither */
    for (int sword = 0; sword < 2; sword++) {
        foe_yard(&g, B_GRASS, 0);
        foes_put(z, F_ZOMBIE, g.player.x, g.player.y, g.player.z + FIX(1), DEG(180));
        z->f[0].mood = M_WIND, z->f[0].ms = 300;
        int item, n;
        const fix from = z->f[0].z;
        foes_strike(z, 0, sword ? item_blow(I_WOOD_SWORD) : item_blow(0), g.player.x, g.player.z, &g.chips, &item, &n);
        CHECK(sword ? z->f[0].mood == M_REST : z->f[0].mood == M_WIND && z->f[0].ms == 550, "%s", sword ? "stopped" : "put off");
        for (int f = 0; f < 8; f++)
            z->spawn_ms = -100000, game_update(&g, &none, 40);
        const int far = (int)((z->f[0].z - from) * 10 >> 16);
        CHECK(sword ? far >= 10 : far < 8, "thrown %d tenths of a block", far);
    }
    /* nightfall is said once, and not to those who have no monsters */
    for (int off = 0; off < 2; off++) {
        foe_yard(&g, B_GRASS, 0);
        g.difficulty = off ? PEACEFUL : NORMAL, g.day_ms = NIGHT_MS - 60000u, g.note_ms = 0;
        int said = 0, was = 0;
        for (int f = 0; f < 3000; f++) {
            z->spawn_ms = -100000, foes_reset(z, 1), game_update(&g, &none, 40);
            const int now = g.note_ms > 0 && g.note && !strncmp(g.note, "Night", 5);
            said += now && !was, was = now;
        }
        CHECK(said == !off, "nightfall said %d times, monsters %s", said, off ? "off" : "on");
    }
    g.difficulty = NORMAL;

    /* a wraith stands somewhere else, all at once: never in a block, always in the open with you */
    foe_yard(&g, B_GRASS, 0);
    foes_put(z, F_WRAITH, g.player.x, g.player.y, g.player.z + FIX(11), DEG(180));
    int gone = 0;
    for (int f = 0; f < 700; f++) {
        const fix x = z->f[0].x, zz = z->f[0].z;
        z->spawn_ms = -100000, g.health = HEALTH_MAX;
        player_place(&g.player, w, g.spawn_x, FIX(40), g.spawn_z - FIX(11) + FIX(f / 32));
        game_update(&g, &none, 40);
        gone += abs(z->f[0].x - x) > FIX(1) || abs(z->f[0].z - zz) > FIX(1);
        CHECK(!foe_stuck(w, &z->f[0]), "not into a block");
    }
    CHECK(gone >= 2 && gone <= 9, "it was gone %d times in 28 s", gone);

    /* standing about it is quite still, so the picture can be (still.h) */
    foe_yard(&g, B_SAND, 0);
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++)
            for (int y = 40; y < 43; y++)
                if (dx || dz)
                    world_set(w, FLOOR(g.spawn_x) + dx, y, FLOOR(g.spawn_z) + 8 + dz, B_STONE);
    foes_put(z, F_ZOMBIE, FIX(FLOOR(g.spawn_x)) + FIX_ONE / 2, FIX(40), FIX(FLOOR(g.spawn_z) + 8) + FIX_ONE / 2, DEG(180));
    static RBox one[FOES_BOXES], two[FOES_BOXES];
    int calm = 0, n1 = 0;
    for (int f = 0; f < 800; f++) {
        z->spawn_ms = -100000, game_update(&g, &none, 40);
        const int n2 = foes_boxes(z, 7, two, FOES_BOXES);
        calm += n2 == n1 && !memcmp(one, two, sizeof *one * (size_t)n1);
        n1 = n2, memcpy(one, two, sizeof one);
    }
    CHECK(calm > 300, "still in %d of 800 frames", calm);

    /* none in creative, none with PEACEFUL, and those there go */
    for (int off = 0; off < 2; off++) {
        foe_yard(&g, B_GRASS, 0);
        g.mode = off ? MODE_SURVIVAL : MODE_CREATIVE, g.difficulty = off ? PEACEFUL : NORMAL;
        foes_put(z, F_SPIDER, g.player.x + FIX(4), g.player.y, g.player.z, 0);
        int seen = 0;
        for (int f = 0; f < 1500; f++)
            game_update(&g, &none, 40), seen += foes_count(z);
        CHECK(!seen && g.health == HEALTH_MAX, "%s: none (%d)", off ? "monsters off" : "creative", seen);
    }
    /* swimming in deep water, by day too: a sea zombie comes, stays in it, and on the shore leaves you be */
    g.mode = MODE_SURVIVAL, g.difficulty = NORMAL;
    foe_yard(&g, B_GRASS, 1);
    int swam = 0, dry = 0, bitten = 0;
    for (int f = 0; f < 1500; f++) {
        g.knocked_out = 0, g.health = HEALTH_MAX, g.air_ms = AIR_MS, g.day_ms = 20000;
        in = none, in.jump = 1;
        const int had = g.health;
        game_update(&g, &in, 40);
        bitten += g.health < had;
        for (int i = 0; i < FOES_MAX; i++)
            if (z->f[i].alive) {
                swam++, dry += !block_liquid(world_get(w, FLOOR(z->f[i].x), FLOOR(z->f[i].y), FLOOR(z->f[i].z)));
                CHECK(z->f[i].kind == F_SEA_ZOMBIE, "by day only the sea's own");
            }
    }
    CHECK(swam > 200 && !dry && bitten > 1, "in the water for %d frames, out of it %d, %d bites", swam, dry, bitten);
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++)
            world_set(w, FLOOR(g.spawn_x) + dx, 39, FLOOR(g.spawn_z) + dz, B_PLANKS);
    player_place(&g.player, w, g.spawn_x, FIX(40), g.spawn_z);
    g.knocked_out = 0, g.health = HEALTH_MAX;
    for (int f = 0; f < 500; f++)
        game_update(&g, &none, 40);
    CHECK(g.health == HEALTH_MAX, "dry on a raft you are left alone (%d)", g.health);

    static uint8_t buf[200000];
    SaveInfo si;
    g.difficulty = PEACEFUL;
    CHECK(save_size(&g) < (long)sizeof buf && save_check(buf, save_write(&g, buf), &si) == 0 && si.difficulty == PEACEFUL,
          "the save keeps it");
    g.difficulty = NORMAL;
    CHECK(save_check(buf, save_write(&g, buf), &si) == 0 && si.difficulty == NORMAL, "either way");
    game_free(&g);
}

/* On the real land: they come at night, out of sight and few at once, never by a lantern or in a
 * village, and the day sees them off. And in caves and the Netherglow at any time. */
static void test_foes_come(void)
{
    static Game g;
    const Input none = {0};
    int kinds[F_KINDS] = {0}, places = 0, came = 0, near = 0, stuck = 0, late = 0, lamp = 0, streets = 0, over = 0, dawns = 0, caves = 0, lived_in = 0, embers = 0;
    for (int seed = 0; seed < 5; seed++) {
        CHECK(game_init(&g, 9000u + (uint32_t)seed * 77, MODE_SURVIVAL) == 0, "world %d", seed);
        for (int spot = 0; spot < 4; spot++) {
            const int x = (spot - 2) * 420 + 60, zz = spot * 390 - 500;
            worldgen_at(&g.world, g.world.seed, x, zz);
            const int y = world_ground(&g.world, x, zz) + 1;
            if (block_liquid(world_get(&g.world, x, y - 1, zz)))
                continue;
            player_place(&g.player, &g.world, FIX(x) + FIX_ONE / 2, FIX(y), FIX(zz) + FIX_ONE / 2);
            foes_reset(&g.foes, (uint32_t)(seed * 10 + spot)), g.foes.spawn_ms = 0;
            g.day_ms = NIGHT_AT, places++;
            uint8_t was[FOES_MAX] = {0};
            for (int f = 0; f < 1500; f++) {                    /* a minute */
                g.knocked_out = 0, g.health = HEALTH_MAX, g.player.x = FIX(x) + FIX_ONE / 2, g.player.z = FIX(zz) + FIX_ONE / 2;
                game_update(&g, &none, 40);
                over += foes_count(&g.foes) > FOES_MAX;
                for (int i = 0; i < FOES_MAX; i++) {
                    const Foe *o = &g.foes.f[i];
                    if (o->alive && !was[i]) {
                        const int dx = FLOOR(o->x) - x, dz = FLOOR(o->z) - zz;
                        came++, kinds[o->kind]++;
                        near += dx * dx + dz * dz < 12 * 12;
                        const Village *v = village_at(g.world.seed, FLOOR(o->x), FLOOR(o->z));
                        streets += v && village_clear(v, FLOOR(o->x), FLOOR(o->z));
                    }
                    was[i] = o->alive;
                    stuck += o->alive && foe_stuck(&g.world, o);
                }
            }
            const int at_night = foes_count(&g.foes);
            g.day_ms = 20000;                                    /* morning */
            int open[FOES_MAX] = {0};                            /* frames in a row under the open sky */
            for (int f = 0; f < 1000; f++) {
                g.knocked_out = 0, g.health = HEALTH_MAX;
                game_update(&g, &none, 40);
                for (int i = 0; i < FOES_MAX; i++) {
                    const Foe *o = &g.foes.f[i];
                    open[i] = o->alive && !world_underground(&g.world, FLOOR(o->x), FLOOR(o->y) + 1, FLOOR(o->z)) ? open[i] + 1 : 0;
                }
            }
            for (int i = 0; i < FOES_MAX; i++) {
                if (open[i] > 600)
                    printf("  a %s is late: world %d, spot %d, y %d\n", foe_name(g.foes.f[i].kind), seed, spot, FLOOR(g.foes.f[i].y));
                late += open[i] > 600 && g.foes.f[i].kind != F_SEA_ZOMBIE;      /* (they stay in the water) */
            }
            dawns += at_night > 0;
        }
        /* a cave near the last place, by day */
        const int x0 = FLOOR(g.player.x), z0 = FLOOR(g.player.z);
        int cx = 0, cy = 0, cz = 0, found = 0;
        for (int k = 0; k < 90 * 90 * 28 && !found; k++) {
            cx = x0 + k / 28 % 90 - 45, cz = z0 + k / 28 / 90 - 45, cy = 8 + k % 28;
            found = world_get(&g.world, cx, cy, cz) == B_AIR && world_get(&g.world, cx, cy + 1, cz) == B_AIR &&
                    block_solid(world_get(&g.world, cx, cy - 1, cz)) &&
                    world_get(&g.world, cx + 3, cy, cz) == B_AIR && world_get(&g.world, cx, cy, cz + 3) == B_AIR &&
                    world_underground(&g.world, cx, cy + 1, cz);
        }
        if (found) {
            foes_reset(&g.foes, (uint32_t)seed), g.foes.spawn_ms = 0;
            uint8_t was[FOES_MAX] = {0};
            int here = 0;
            for (int f = 0; f < 1500; f++) {
                if (f % 25 == 0)
                    player_place(&g.player, &g.world, FIX(cx) + FIX_ONE / 2, FIX(cy), FIX(cz) + FIX_ONE / 2);
                g.knocked_out = 0, g.health = HEALTH_MAX, g.day_ms = 20000, g.air_ms = AIR_MS;
                game_update(&g, &none, 40);
                for (int i = 0; i < FOES_MAX; i++) {
                    const Foe *o = &g.foes.f[i];
                    here += o->alive && !was[i], kinds[o->kind] += o->alive && !was[i], was[i] = o->alive;
                    stuck += o->alive && foe_stuck(&g.world, o);
                }
            }
            caves++, lived_in += here > 0;
        }
        /* the Netherglow */
        if (seed < 2) {
            g.travelling = 1;
            game_update(&g, &none, 40);
            g.foes.spawn_ms = 0;
            uint8_t was[FOES_MAX] = {0};
            for (int f = 0; f < 2500; f++) {
                g.knocked_out = 0, g.health = HEALTH_MAX, g.rift_ms = 0;
                game_update(&g, &none, 40);
                for (int i = 0; i < FOES_MAX; i++) {
                    kinds[g.foes.f[i].kind] += g.foes.f[i].alive && !was[i], was[i] = g.foes.f[i].alive;
                    stuck += g.foes.f[i].alive && foe_stuck(&g.world, &g.foes.f[i]);
                }
            }
        }
        /* the Ember */
        if (seed >= 3) {
            game_portal(&g);
            g.foes.spawn_ms = 0;
            uint8_t was[FOES_MAX] = {0};
            for (int f = 0; f < 3000; f++) {
                g.knocked_out = 0, g.health = HEALTH_MAX, g.portal_ms = -1;
                game_update(&g, &none, 40);
                for (int i = 0; i < FOES_MAX; i++) {
                    kinds[g.foes.f[i].kind] += g.foes.f[i].alive && !was[i], was[i] = g.foes.f[i].alive;
                    embers += g.foes.f[i].alive && (g.foes.f[i].kind == F_TUSKER || g.foes.f[i].kind == F_DRIFTER || g.foes.f[i].kind == F_MAGMA);
                    stuck += g.foes.f[i].alive && foe_stuck(&g.world, &g.foes.f[i]);
                }
            }
        }
        /* lanterns every ten blocks over the land round you: nobody comes */
        if (seed == 0 && g.world.realm == REALM_SURFACE) {
            const int x = FLOOR(g.player.x), zz = FLOOR(g.player.z);
            for (int dx = -40; dx <= 40; dx += 5)
                for (int dz = -40; dz <= 40; dz += 5)
                    for (int k = 0; k < 64; k += 6)
                        if (world_get(&g.world, x + dx, k, zz + dz) == B_AIR)
                            world_set(&g.world, x + dx, k, zz + dz, B_LANTERN);
            foes_reset(&g.foes, 3), g.foes.spawn_ms = 0, g.day_ms = NIGHT_AT;
            for (int f = 0; f < 1500; f++)
                g.knocked_out = 0, g.health = HEALTH_MAX, game_update(&g, &none, 40), lamp += foes_count(&g.foes);
        }
        game_free(&g);
        render_set_realm(REALM_SURFACE);
    }
    printf("  at night in %d places %d came in a minute each:", places, came);
    for (int k = 0; k < F_KINDS; k++)
        printf(" %s %d", foe_name(k), kinds[k]);
    printf("\n");
    CHECK(came >= places * 2 && dawns >= places * 2 / 3, "they come (%d in %d places)", came, places);
    CHECK(!near && !streets && !over, "not near you (%d), nor in a village (%d), nor too many (%d)", near, streets, over);
    CHECK(!stuck, "none in a block (%d)", stuck);
    printf("  by day: in %d of %d caves\n", lived_in, caves);
    CHECK(caves && lived_in * 3 >= caves * 2, "caves have theirs by day");
    CHECK(!late, "the morning sees them off (%d left)", late);
    CHECK(embers > 200, "the Ember has its own (%d)", embers);
    CHECK(!lamp, "lanterns keep them away (%d)", lamp);
}

/* Where the sun's light falls (light.h): against rays walked towards the sun block by block,
 * after digging and building, and after a walk that brings new land. */
static int shade_wrong(const Light *l, const World *w, int x0, int z0, int sun)
{
    int wrong = 0;
    const int a = (2 * (sun * SUN_STEPS / (ANGLE_STEPS / 2)) + 1) * (ANGLE_STEPS / 2) / (2 * SUN_STEPS);
    const double s = fsin(a) / 65536.0, c = fcos(a) / 65536.0, rise = fabs(c) * 4 <= s ? 4 : s / fabs(c);
    for (int i = 0; i < 4000; i++) {
        const int x = x0 + (int)(i * 2654435761u >> 26) - 32, z = z0 + (int)(i * 40503u >> 5 & 63) - 32;
        const int top = w->cols[COL_AT(x, z)], y = clampi(top + i % 7 - 3, 0, WORLD_H - 1);
        int dark = y < top, close = 0;
        const int edge = chunk_of(x0) * CHUNK + (c < 0 ? -SLOTS / 2 * CHUNK : SLOTS / 2 * CHUNK - 1);
        for (int k = 1; k <= abs(edge - x); k++) {
            const double up = y + 0.5 + k * rise, t = w->cols[COL_AT(x + (c < 0 ? -k : k), z)];
            dark |= up < t, close |= fabs(up - t) < 0.7;     /* (the shade is kept in quarters) */
        }
        wrong += !close && dark != light_shaded(l->shade, WIDX(x, y, z));
    }
    return wrong;
}

static void test_light(void)
{
    static Game lg;
    CHECK(game_init(&lg, 20261218u, MODE_CREATIVE) == 0, "a world in the sun");
    World *w = &lg.world;
    const int x = FLOOR(lg.player.x), z = FLOOR(lg.player.z);
    world_stream(w, x, z, SLOTS * SLOTS);
    for (int k = 0; k < 6; k++) {
        const int sun = DEG(12) + k * DEG(31);
        light_update(&lg.light, w, x, z, sun, 16);
        const int wrong = shade_wrong(&lg.light, w, x, z, sun);
        CHECK(!wrong && !lg.light.strips, "the sun at %d degrees: %d cells wrong", 12 + 31 * k, wrong);
    }
    /* a tower, and it gone again: its line at once */
    static uint8_t was[sizeof lg.light.shade];
    const int g = w->cols[COL_AT(x, z)];
    light_update(&lg.light, w, x, z, DEG(40), 16);
    memcpy(was, lg.light.shade, sizeof was);
    for (int y = g; y < 60; y++)
        world_set(w, x, y, z, B_BRICKS);
    light_update(&lg.light, w, x, z, DEG(40), 0);
    CHECK(light_shaded(lg.light.shade, WIDX(x - 4, w->cols[COL_AT(x - 4, z)], z)) &&
          !shade_wrong(&lg.light, w, x, z, DEG(40)), "a tower throws its shadow at once");
    for (int y = g; y < 60; y++)
        world_set(w, x, y, z, B_AIR);
    light_update(&lg.light, w, x, z, DEG(40), 0);
    CHECK(!memcmp(was, lg.light.shade, sizeof was), "and none when it is gone");
    /* a walk of a few chunks, a strip a frame */
    for (int i = 0; i < 90; i++) {
        world_stream(w, x + i, z - i / 2, 1);
        light_update(&lg.light, w, x + i, z - i / 2, DEG(40), 1);
    }
    for (int i = 0; i < 400; i++)
        world_stream(w, x + 90, z - 45, 1), light_update(&lg.light, w, x + 90, z - 45, DEG(40), 1);
    CHECK(!shade_wrong(&lg.light, w, x + 90, z - 45, DEG(40)), "after a walk too");
    CHECK(light_shade(DEG(90)) == 12 && !light_shade(DEG(3)) && !light_shade(DEG(177)) && !light_shade(DEG(270)),
          "dark by day, none by night");
    /* drawn: shade makes the picture darker, by the same in both ways of drawing */
    lg.clock_off = 1;
    player_place(&lg.player, w, lg.player.x, lg.player.y, lg.player.z);
    game_draw(&lg, fb, 2);
    long lit = 0, dim = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        lit += fb[i] >> 5 & 63;
    lg.light.off = 1;
    game_draw(&lg, fb, 2);
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        dim += fb[i] >> 5 & 63;
    CHECK(lit <= dim, "shade only darkens (%ld, %ld without)", lit, dim);
    game_free(&lg);
}

/* Lamplight (lamps.h) against the same worked out plainly: every cell one less than the
 * brightest round it, over and over until nothing changes. */
static int lamps_wrong(const Lamps *l, const World *w, int x0, int z0)
{
    enum { R = 40, D = 2 * R };
    static uint8_t want[D][D][WORLD_H], open[D][D][WORLD_H];
    memset(want, 0, sizeof want);
    for (int x = 0; x < D; x++)
        for (int z = 0; z < D; z++)
            for (int y = 0; y < WORLD_H; y++) {
                const Block b = world_get(w, x0 + x - R, y, z0 + z - R);
                want[x][z][y] = (uint8_t)lamp_of(b);
                open[x][z][y] = block_shaped(b) || !block_firm(b) || b == B_GLASS || b == B_ICE ||
                                (block_plant(b) && b != B_LOG && b != B_PALE_LOG && b != B_SAVANNA_LOG && b != B_RAIN_LOG && b != B_DARK_LOG);
            }
    for (int v = 15; v > 1; v--)
        for (int x = 1; x < D - 1; x++)
            for (int z = 1; z < D - 1; z++)
                for (int y = 0; y < WORLD_H; y++)
                    if (want[x][z][y] == v) {
                        static const int8_t S[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                        for (int k = 0; k < 6; k++) {
                            const int a = x + S[k][0], b = z + S[k][1], c = y + S[k][2];
                            if (c >= 0 && c < WORLD_H && open[a][b][c] && want[a][b][c] < v - 1)
                                want[a][b][c] = (uint8_t)(v - 1);
                        }
                    }
    int wrong = 0;
    for (int x = 16; x < D - 16; x++)
        for (int z = 16; z < D - 16; z++)
            for (int y = 0; y < WORLD_H; y++)
                wrong += (l->cell[LAMP_AT(WIDX(x0 + x - R, y, z0 + z - R))] & 15) != want[x][z][y];
    return wrong;
}

static void test_lamps(void)
{
    static Game lg;
    CHECK(game_init(&lg, 20261218u, MODE_CREATIVE) == 0, "a world to be lit");
    World *w = &lg.world;
    Lamps *l = &lg.lamps;
    const Village *v = village_near(20261218u, 0, 0, 0);
    const int x = v->x0 + 24, z = v->z0 + 24;
    world_stream(w, x, z, SLOTS * SLOTS);
    int n = 0;
    while (lamps_update(l, w, x, z, 1000) && n < 5000)
        n++;
    printf("  a village lit in %d frames\n", n);
    CHECK(n < 1000 && !lamps_wrong(l, w, x, z), "a village's light: %d cells wrong", lamps_wrong(l, w, x, z));
    /* building and digging, lights put up and taken away, a few a frame */
    static uint8_t was[4096 * WORLD_H];
    uint32_t r = 12345;
    int wrong = 0;
    for (int i = 0; i < 300; i++) {
        static const Block PUT[] = {B_AIR, B_AIR, B_AIR, B_STONE, B_STONE, B_LANTERN, S_TORCH, B_GLASS, B_LAVA, S_FENCE, B_AIR, B_WATER};
        for (int k = 0; k < 1 + i % 4; k++) {
            r = r * 1664525u + 1013904223u;
            const int X = x + (int)(r >> 28) - 8, Z = z + (int)(r >> 24 & 15) - 8;
            world_set(w, X, clampi(w->cols[COL_AT(X, Z)] + (int)(r >> 20 & 7) - 5, 1, WORLD_H - 1), Z, PUT[(r >> 12 & 255) % (sizeof PUT / sizeof *PUT)]);
        }
        lamps_update(l, w, x, z, 1000);
        while (l->head != l->tail)
            lamps_update(l, w, x, z, 1000);
        if (i % 20 == 19)
            wrong += lamps_wrong(l, w, x, z);
    }
    CHECK(!wrong, "blocks and lights put and taken: %d cells wrong", wrong);
    /* more changes than are noted: all anew, and the same */
    for (int i = 0; i < 200; i++)
        world_set(w, x + i % 9, 40 + i / 81, z + i / 9 % 9, B_STONE);
    CHECK(w->lit_n > LIT_CHANGES, "too many to note");
    while (lamps_update(l, w, x, z, 1000))
        ;
    CHECK(!lamps_wrong(l, w, x, z), "a big change");
    /* a walk away and back: the light the same, worked out bit by bit or at one go */
    for (int i = 0; i <= 480; i++) {
        const int at = x + (i < 240 ? i : 480 - i) / 2 * 2;
        world_stream(w, at, z, 2);
        lamps_update(l, w, at, z, 1000);
    }
    while (world_stream_busy(w))
        world_stream(w, x, z, 4);
    while (lamps_update(l, w, x, z, 1000))
        ;
    CHECK(!lamps_wrong(l, w, x, z), "after a walk: %d cells wrong", lamps_wrong(l, w, x, z));
    for (int i = 0; i < 4096; i++)
        for (int y = 0; y < WORLD_H; y++)
            was[i * WORLD_H + y] = l->cell[LAMP_AT(WIDX(x - 32 + i % 64, y, z - 32 + i / 64))];
    lamps_reset(l);
    while (lamps_update(l, w, x, z, 100000))
        ;
    int differ = 0;
    for (int i = 0; i < 4096; i++)
        for (int y = 0; y < WORLD_H; y++)
            differ += was[i * WORLD_H + y] != l->cell[LAMP_AT(WIDX(x - 32 + i % 64, y, z - 32 + i / 64))];
    CHECK(!differ, "the same light from nothing: %d cells differ", differ);
    /* drawn: by night a lantern brightens the picture, by day nothing changes */
    static uint16_t dark[SCREEN_W * SCREEN_H];
    Camera c = {FIX(x), FIX(w->cols[COL_AT(x, z)] + 6), FIX(z), DEG(45), DEG(-16), 0};
    render_set_far(0), render_set_light(0, 0);
    for (int day = 0; day < 2; day++)
        for (int fine = 1; fine < 3; fine++) {
            render_set_day(day ? RENDER_LIGHTS - 1 : 0, DEG(90), 0);
            render_day_now();
            render_set_lamps(0);
            render_world(dark, w, &c, fine, -1);
            render_world(dark, w, &c, fine, -1);
            render_set_lamps(l);
            render_world(fb, w, &c, fine, -1);
            int more = 0, less = 0;
            for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
                const int d = (fb[i] >> 11) - (dark[i] >> 11);
                more += d > 0, less += d < -1;
            }
            CHECK(day ? !more && !less : more > 4000 && less < 200, "%s, %s: %d px brighter, %d darker",
                  day ? "day" : "night", fine == 1 ? "sharp" : "moving", more, less);
        }
    game_free(&lg);
}

/* The tests in groups that don't need each other, so they can run side by side (tools/build.sh):
 * group 0 shares one game, played on from test to test; each of the others makes its own. */
static Game shared;

/* ---- raids ---- */

static int folk_alive(const Game *g)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += g->animals.a[i].alive && g->animals.a[i].kind == A_FOLK && !g->animals.a[i].dying_ms;
    return n;
}

/* a second in the raid: nobody hurts you; whoever sees you within `reach` is struck every second */
static void raid_second(Game *g, int reach, int points)
{
    const Input none = {0};
    int at = -1;
    fix best = FIX(reach);
    for (int k = 0; k < 20; k++)
        g->day_ms = DAY_MS / 4, g->health = HEALTH_MAX, g->food = FOOD_MAX, game_update(g, &none, 50);
    for (int i = 0; i < FOES_MAX && reach; i++) {
        const Foe *f = &g->foes.f[i];
        const fix dx = abs(f->x - g->player.x), dz = abs(f->z - g->player.z), d = dx > dz ? dx : dz;
        if (f->alive && !f->dying_ms && d < best)
            best = d, at = i;
    }
    if (at >= 0)
        game_strike_foe(g, at, points, g->player.x, g->player.z);
}

static void test_raids(void)
{
    static Game g, b;
    static uint8_t buf[400000];
    const Input none = {0};
    CHECK(game_init(&g, 605544043u, MODE_SURVIVAL) == 0, "a world for raids");
    World *w = &g.world;
    const Village *v = 0;
    for (int q = 0; q < 2500 && !v; q++)
        v = village_in_area(w->seed, q % 50 - 25, q / 50 - 25);
    CHECK(v != 0, "and a village in it");
    const Village V = *v;
    int mx, mz;
    village_middle(&V, &mx, &mz);
    worldgen_at(w, w->seed, mx, mz + 4);
    g.player.x = FIX(mx) + FIX_ONE / 2, g.player.z = FIX(mz + 4) + FIX_ONE / 2, g.player.y = FIX(V.y + 1);
    for (int k = 0; k < 25; k++)
        raid_second(&g, 0, 0);
    CHECK(g.in_village && folk_alive(&g) == FOLK_MOST && !g.raid.on && !foes_count(&g.foes), "folk are about and all is quiet (%d, %d)", folk_alive(&g), g.raid.on);
    /* the bell: they go in; and it says so */
    raid_bell(&g);
    raid_second(&g, 0, 0);
    CHECK(g.animals.alarm && !strcmp(g.note, "The bell rings. The folk go in"), "the bell is heard (%s)", g.note);
    g.raid.alarm_ms = 0;
    /* a captain that falls is remembered, one of a raid is not */
    int i = foes_put(&g.foes, F_RAIDER, g.player.x + FIX(3), g.player.y, g.player.z, 0);
    g.foes.f[i].band = g.foes.f[i].captain = 1;
    for (int k = 0; k < 10; k++)
        game_strike_foe(&g, i, 6, g.player.x, g.player.z), game_update(&g, &none, 30);
    CHECK(g.raid.omen_ms > 0 || g.raid.on == RAID_WAIT, "their captain's fall brings it on (%d, %d)", g.raid.omen_ms, g.raid.on);
    raid_second(&g, 0, 0);
    CHECK(g.raid.on == RAID_WAIT && !g.raid.omen_ms && g.raid.waves == 5, "and here it begins (%d, %d waves)", g.raid.on, g.raid.waves);
    const char *says = 0;
    int full = 0;
    CHECK(raid_bar(&g, &says, &full) && !strcmp(says, "Raid: wave 1 of 5") && full < 256, "it is on the bar: %s %d", says, full);
    /* wave after wave: never more than eight, no strangers, and the bar goes down */
    int most = 0, strange = 0, up = 0, seconds = 0, last_wave = 0, last = 256, saved = 0, bad = 0;
    for (; seconds < 1500 && (g.raid.on == RAID_WAIT || g.raid.on == RAID_ON); seconds++) {
        raid_second(&g, 24, 14);
        int n = 0;
        for (int k = 0; k < FOES_MAX; k++) {
            const Foe *f = &g.foes.f[k];
            n += f->alive && !f->dying_ms && g.raid.mine[k];
            strange += f->alive && !f->band;
        }
        most = n > most ? n : most;
        if (g.raid.on != RAID_ON)
            continue;
        raid_bar(&g, &says, &full);
        up += g.raid.wave == last_wave && full > last;
        last_wave = g.raid.wave, last = full;
        if (g.raid.wave == 3 && !saved) {               /* saved in the middle of it: those here come anew */
            saved = 1;
            const long len = save_size(&g);
            CHECK(len < (long)sizeof buf && save_write(&g, buf) == len, "a raid is saved");
            CHECK(!game_load(&b, buf, len) && b.raid.on == RAID_ON && b.raid.wave == 3 && b.raid.waves == 5 &&
                      !memcmp(b.raid.left, g.raid.left, sizeof b.raid.left) && b.raid.whole == g.raid.whole && b.raid.vx == g.raid.vx,
                  "and read (%d, wave %d)", b.raid.on, b.raid.wave);
            uint8_t part[RAID_BYTES];
            raid_write(&g.raid, part);
            CHECK(!raid_read(0, part), "its bytes are good");
            static const uint8_t AT[] = {36, 37, 38, 39, 40, 3, 59};
            for (unsigned k = 0; k < sizeof AT; k++) {
                const uint8_t was = part[AT[k]];
                part[AT[k]] = 200, bad += !raid_read(0, part), part[AT[k]] = was;
            }
            CHECK(!bad, "%d broken ones are taken", bad);
            g.tired = TIRED_POINT + 640;                /* you healed in this very frame */
            game_free(&b);
            CHECK(save_write(&g, buf) == len && !game_load(&b, buf, len) && b.tired == g.tired, "a save in the frame you heal is read again");
            g.tired = 0;
            Raid low = g.raid;                          /* every countdown a frame's length below nothing */
            low.omen_ms = low.hero_ms = low.patrol_ms = low.post_ms = low.wait_ms = low.away_ms = -95;
            raid_write(&low, part);
            CHECK(!raid_read(&low, part) && !low.patrol_ms && !low.omen_ms, "a countdown that has run out is saved as nothing");
            game_free(&b);
        }
    }
    CHECK(g.raid.on == RAID_WON, "it is won after %d s (%d, wave %d)", seconds, g.raid.on, g.raid.wave);
    CHECK(most > 4 && most <= RAID_MOST && !strange, "at most %d at a time, %d of them strangers", most, strange);
    CHECK(up <= 2, "the bar only goes down (%d)", up);
    CHECK(deed_done(&g, DEED_RAID) && g.raid.hero_ms > 0 && raid_price(&g, 10) == 7 && raid_price(&g, 1) == 1 && raid_price(&g, 20) == 14, "they are grateful: 10 for %d", raid_price(&g, 10));
    int things = drops_count(&g.drops);
    if (animals_count(&g.animals) < ANIMALS_MAX)        /* (one of them beside you, wherever the others went) */
        animals_put(&g.animals, A_FOLK, FIX(mx) + FIX_ONE / 2, g.player.y, FIX(mz + 6), 0);
    for (int k = 0; k < 40; k++)
        g.player.x = FIX(mx) + FIX_ONE / 2, g.player.z = FIX(mz + 4) + FIX_ONE / 2, g.raid.gift_ms = k % 4 ? g.raid.gift_ms : 0, raid_second(&g, 0, 0);
    int given = drops_count(&g.drops) - things;
    for (int k = 0; k < BAG_SLOTS; k++)
        given += g.inv[k].count > 0;
    CHECK(given > 0 && !g.raid.on, "and throw you things (%d)", given);
    /* run away from the next one: lost, the folk are gone, and nobody comes for days */
    memset(&g.raid.bare, 0, sizeof g.raid.bare);
    g.raid.omen_ms = 5000, g.raid.hero_ms = 0;
    raid_second(&g, 0, 0);
    CHECK(g.raid.on == RAID_WAIT, "another");
    g.raid.away_ms = 74990;
    g.player.x += FIX(300);
    game_update(&g, &none, 50);
    CHECK(g.raid.on == RAID_LOST && !folk_alive(&g), "you left them to it (%d, %d folk)", g.raid.on, folk_alive(&g));
    worldgen_at(w, w->seed, mx, mz + 4);
    g.player.x = FIX(mx) + FIX_ONE / 2, g.player.z = FIX(mz + 4) + FIX_ONE / 2, g.player.y = FIX(V.y + 1), g.raid.omen_ms = 60000;
    for (int k = 0; k < 40; k++)
        raid_second(&g, 0, 0);
    CHECK(!folk_alive(&g) && !g.raid.on && g.raid.omen_ms, "the village stands empty, and is left alone (%d folk, %d)", folk_alive(&g), g.raid.on);
    g.raid.omen_ms = 0;
    for (int k = 0; k < RAID_BARE; k++)
        g.raid.bare[k].ms = g.raid.bare[k].ms ? 100 : 0;
    for (int k = 0; k < 40; k++)
        raid_second(&g, 0, 0);
    CHECK(folk_alive(&g) == FOLK_MOST, "days later they are back (%d)", folk_alive(&g));
    game_free(&g);

    /* the life charm, in the hand and at your side; without one it is the end */
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for charms");
    foe_yard(&g, B_GRASS, 0);
    for (int k = 0; k < 3; k++) {
        g.health = 5, g.knocked_out = 0;
        memset(g.worn, 0, sizeof g.worn), memset(g.inv, 0, sizeof g.inv);
        Slot *const s = k ? &g.worn[WORN_ARM] : &g.inv[g.slot];
        if (k < 2)
            *s = bag_new(I_CHARM, 1);
        game_hurt(&g, 50, HURT_FALL);
        CHECK(k < 2 ? !g.knocked_out && g.health == 2 && !s->count && fx_on(&g.fx, FX_REGEN) == 2 : g.knocked_out, "charm %d: health %d, down %d", k, g.health, g.knocked_out);
    }
    CHECK(deed_done(&g, DEED_CHARM) && item_worn(I_CHARM) == WORN_ARM + 1 && !item_armour(I_CHARM) && !item_life(I_CHARM), "and what it is");
    g.knocked_out = 0, g.health = HEALTH_MAX;
    /* the spellcaster: jaws that hurt once, and imps that don't last */
    foes_reset(&g.foes, 9);
    memset(g.inv, 0, sizeof g.inv);
    const int c = foes_put(&g.foes, F_CALLER, g.player.x, g.player.y, g.player.z + FIX(6), DEG(180));
    g.foes.f[c].band = 1;                               /* (by itself it would go with the day) */
    int imps = 0, jaws = 0, bitten = 0, drops_was = drops_count(&g.drops);
    for (int k = 0; k < 3000; k++) {
        const int health = g.health = HEALTH_MAX;
        g.day_ms = DAY_MS / 4;
        game_update(&g, &none, 33);
        bitten += g.health < health && g.hurt_by == HURT_FOE + F_CALLER;
        int n = 0, j = 0;
        for (int m = 0; m < FOES_MAX; m++)
            n += g.foes.f[m].alive && g.foes.f[m].kind == F_IMP;
        for (int m = 0; m < JAWS_MAX; m++)
            j += g.foes.jaw[m].ms > 0;
        imps = n > imps ? n : imps, jaws = j > jaws ? j : jaws;
    }
    CHECK(imps == 2 && jaws > 6 && bitten, "it calls %d imps and %d jaws, %d bites", imps, jaws, bitten);
    for (int k = 0; k < FOES_MAX; k++)
        if (g.foes.f[k].kind == F_IMP && g.foes.f[k].alive)
            g.foes.f[k].life_ms = 10;
    game_update(&g, &none, 33);
    for (int k = 0; k < 20; k++)
        g.foes.f[c].alive = 0, game_update(&g, &none, 33);
    CHECK(!foes_count(&g.foes), "the imps go with their time (%d)", foes_count(&g.foes));
    CHECK(drops_count(&g.drops) == drops_was, "and leave nothing (%d, %d)", drops_count(&g.drops), drops_was);
    game_free(&g);
}

static void group_shared(void)
{
    Game *const g = &shared;
    test_blocks();
    test_doors();
    test_world(&g->world);
    test_render(&g->world);
    test_day(&g->world);
    test_worldgen(&g->world);
    g->mode = MODE_CREATIVE;            /* the older tests build and dig at once */
    for (int i = 0; i < HOTBAR_SLOTS; i++)
        g->inv[i].item = B_PLANKS, g->inv[i].count = 1;
    g->break_at = -1, g->bag_held = g->chest = g->oven = g->stand = g->chest2 = g->sign = -1, g->health = HEALTH_MAX, g->air_ms = AIR_MS, g->food = FOOD_MAX;
    test_player(g);
    test_out_of_water(g);
    test_survival(g);
    g->mode = MODE_CREATIVE;
    test_streaming(g);
    test_near_first(&g->world);
    test_halves(&g->world);
    test_clock(g);
    test_gamelog(g);
}

/* The cameras outside you, how you look from there, and the cracks in a block being broken. */
static void test_outside(void)
{
    static Game og;
    CHECK(game_init(&og, 4242, MODE_SURVIVAL) == 0, "a world to be seen in");
    World *w = &og.world;
    Player *p = &og.player;
    const Input none = {0};
    og.clock_off = 1;
    Camera c;
    CHECK(!game_view_camera(&og, &c) && c.x == p->x && c.y == p->y + player_eye(p), "it starts in your eyes");

    /* a wander, turning and looking about, with a run and a jump now and then: the camera is
     * never in a block, never further than its place, and nothing solid is between */
    static RBox boxes[YOU_BOXES];
    int in_block = 0, blocked = 0, outside = 0, most = 0, seen = 0, jumps = 0, was_out = 1;
    for (int view = CAM_BEHIND; view <= CAM_FRONT; view++) {
        Input key = {0};
        key.view = 1;
        game_update(&og, &key, 40);
        CHECK(og.view == view, "the key goes to the next camera");
        for (int f = 0; f < 3000; f++) {
            Input in = {0};
            in.move_z = f % 97 < 80, in.move_x = f % 211 < 60, in.jump = f % 31 < 8, in.sneak = f % 401 < 200;
            in.look_dx = (int)(f * 2654435761u >> 26) - 28, in.look_dy = (int)(f * 40503u >> 7 & 63) - 32 + (f & 1);
            if (f % 750 == 0)               /* somewhere else: on a hill, or down in the rock */
                player_place(p, w, p->x + FIX(9), f % 1500 ? FIX(12) : p->y + FIX(3), p->z + FIX(5));
            if (f % 750 == 0 && f % 1500)
                for (int k = 0; k < 75; k++)
                    world_edit(w, FLOOR(p->x) + k % 5 - 2, 12 + k / 25, FLOOR(p->z) + k / 5 % 5 - 2, B_AIR);
            og.health = HEALTH_MAX, og.air_ms = AIR_MS;
            game_update(&og, &in, 40);
            const int out = game_view_camera(&og, &c);
            outside += out;
            jumps += out != was_out, was_out = out;
            in_block += block_solid(world_get(w, FLOOR(c.x), FLOOR(c.y), FLOOR(c.z)));
            const fix d[3] = {p->x - c.x, p->y + P_EYE - c.y, p->z - c.z};
            const double len = sqrt((double)d[0] * d[0] + (double)d[1] * d[1] + (double)d[2] * d[2]);
            if (out)
                blocked += world_pick(w, c.x, c.y, c.z, (fix)(d[0] / len * 65536), (fix)(d[1] / len * 65536),
                                      (fix)(d[2] / len * 65536), (fix)len).hit;
            const int n = out ? you_boxes(&og.you, p, &og.hand, 0, w, &c, boxes, YOU_BOXES) : 0;
            most = n > most ? n : most;
            if (out && f % 100 == 50) {
                game_draw(&og, fb, 2);
                seen += render_boxes_drawn > 5;
            }
        }
    }
    CHECK(!in_block, "the camera is never in a block (%d)", in_block);
    CHECK(jumps < 6000 / 15, "and does not flicker in and out: %d times in 6000 frames", jumps);
    CHECK(blocked < outside / 200, "nor behind one, seen from you (%d of %d)", blocked, outside);
    CHECK(outside > 3500 && seen > 30, "it is outside in %d of 6000 frames, and you show", outside);
    CHECK(most > 12 && most < YOU_BOXES, "you are %d boxes at most, room for %d", most, YOU_BOXES);
    game_update(&og, &(Input){.view = 1}, 40);
    CHECK(og.view == CAM_EYES && !game_view_camera(&og, &c), "and round to your eyes again");

    /* in a tunnel one block wide */
    const int tx = FLOOR(p->x), tz = FLOOR(p->z);
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -8; dz <= 4; dz++)
            for (int y = 11; y < 16; y++)
                world_edit(w, tx + dx, y, tz + dz, !dx && y > 11 && y < 14 ? B_AIR : B_STONE);
    player_place(p, w, FIX(tx) + FIX_ONE / 2, FIX(12), FIX(tz) + FIX_ONE / 2);
    p->yaw = 0, p->pitch = 0;
    og.view = CAM_EYES;
    game_update(&og, &(Input){.view = 1}, 40);
    for (int f = 0; f < 20; f++)
        game_update(&og, &none, 40);
    CHECK(game_view_camera(&og, &c) && FLOOR(c.x) == tx && p->z - c.z > FIX(3), "in a tunnel it is behind you, in the tunnel");
    /* a hollow beside you, with nothing behind it: only straight behind has room */
    for (int dz = -8; dz < 0; dz++)
        world_edit(w, tx, 13, tz + dz, B_AIR), world_edit(w, tx + 1, 13, tz, B_AIR), world_edit(w, tx + 1, 14, tz, B_AIR),
            world_edit(w, tx, 14, tz, B_AIR);
    for (int f = 0; f < 30; f++)
        game_update(&og, &none, 40);
    CHECK(game_view_camera(&og, &c) && c.x == p->x && p->z - c.z > FIX(3), "with a hollow by the shoulder: straight behind you");
    og.view = CAM_EYES;

    /* standing still on a lawn, everything about you is: the picture can stay */
    const int px = FLOOR(p->x), pz = FLOOR(p->z), y0 = 44;
    for (int dx = -10; dx <= 10; dx++)
        for (int dz = -10; dz <= 10; dz++) {
            world_edit(w, px + dx, y0 - 1, pz + dz, B_STONE);
            for (int y = y0; y < y0 + 8; y++)
                world_edit(w, px + dx, y, pz + dz, B_AIR);
        }
    og.inv[og.slot].item = B_STONE, og.inv[og.slot].count = 5;
    player_place(p, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2);
    p->yaw = 0, p->pitch = -DEG(35);
    for (int view = CAM_BEHIND; view <= CAM_FRONT; view++) {
        uint32_t a[GAME_KEYS], b[GAME_KEYS];
        og.view = view;
        for (int f = 0; f < 60; f++)
            og.animals.spawn_ms = 0, game_update(&og, &none, 40);
        animals_reset(&og.animals, 1);
        game_picture_keys(&og, 1, a);
        for (int f = 0; f < 10; f++)
            og.animals.spawn_ms = 0, game_update(&og, &none, 40);
        game_picture_keys(&og, 1, b);
        CHECK(a[KEY_CAMERA] == b[KEY_CAMERA] && a[KEY_ANIMALS] == b[KEY_ANIMALS] && a[KEY_HUD] == b[KEY_HUD],
              "camera %d: at rest you are quite still", view);
        /* you over the kept sharp picture: the same as drawn with it */
        static uint16_t sharp[SCREEN_W * SCREEN_H], over[SCREEN_W * SCREEN_H];
        CHECK(game_draw_sharp(&og, sharp, 0, 1), "a sharp picture without you");
        game_draw_over(&og, over, sharp, 1);
        game_draw(&og, fb, 1);
        CHECK(!memcmp(over, fb, sizeof over), "camera %d: and you over it: as drawn whole", view);
        CHECK(memcmp(sharp, over, sizeof sharp), "with you on it");
    }
    /* from behind, the mark is where the eyes look: on the block they aim at */
    og.view = CAM_BEHIND;
    for (int f = 0; f < 20; f++)
        game_update(&og, &none, 40);
    fix fx, fy, fz;
    int sx = -1, sy = -1;
    const Camera eye = game_camera(&og);
    camera_forward(&eye, &fx, &fy, &fz);
    CHECK(og.target.hit && game_view_camera(&og, &c) &&
          render_spot(&c, eye.x + fmul(fx, og.aim), eye.y + fmul(fy, og.aim), eye.z + fmul(fz, og.aim), &sx, &sy),
          "what you aim at is on the screen from behind");
    camera_forward(&c, &fx, &fy, &fz);
    const fix across = (sx - SCREEN_W / 2) * 287, up = (SCREEN_H / 2 - sy) * 287;
    const double ux = -fsin(c.yaw) * (double)fsin(c.pitch) / 65536, uy = fcos(c.pitch), uz = -fcos(c.yaw) * (double)fsin(c.pitch) / 65536;
    double d[3] = {fx + across * (double)fcos(c.yaw) / 65536 + up * ux / 65536, fy + up * uy / 65536,
                   fz - across * (double)fsin(c.yaw) / 65536 + up * uz / 65536};
    const double len = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const Pick at = world_pick(w, c.x, c.y, c.z, (fix)(d[0] / len * 65536), (fix)(d[1] / len * 65536),
                               (fix)(d[2] / len * 65536), FIX(12));
    CHECK(at.hit && at.x == og.target.x && at.y == og.target.y && at.z == og.target.z,
          "and the camera's line through the mark meets that block (%d %d %d, %d %d %d)", at.x, at.y, at.z,
          og.target.x, og.target.y, og.target.z);

    /* cracks: more with each stage, all on the block; none through a block before it */
    og.view = CAM_EYES;
    c = game_camera(&og);
    static uint16_t plain[SCREEN_W * SCREEN_H];
    render_world(plain, w, &c, 1, -1);
    int was = 0, grows = 1, off = 0;
    for (int stage = 1; stage <= CRACK_STAGES; stage++) {
        render_set_crack(og.target.x, og.target.y, og.target.z, stage);
        render_world(fb, w, &c, 1, -1);
        int n = 0;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
            if (fb[i] == plain[i])
                continue;
            n++;
            const int x = i % SCREEN_W, y = i / SCREEN_W;
            off += x < 100 || x > 220 || y < 60 || y > 180;
        }
        grows &= n > was;
        was = n;
    }
    CHECK(grows && was > 300 && !off, "cracks spread stage by stage, %d dots at last, %d off the block", was, off);
    render_world(fb, w, &c, 1, -1);
    CHECK(!memcmp(fb, plain, sizeof plain), "and are for one picture only");
    camera_forward(&c, &fx, &fy, &fz);
    const int bx = FLOOR(c.x + fx), by = FLOOR(c.y + fy), bz = FLOOR(c.z + fz);
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 1; dy++)
            world_set(w, bx + dx, by + dy, bz, B_STONE);
    render_world(plain, w, &c, 1, -1);
    render_set_crack(og.target.x, og.target.y, og.target.z, CRACK_STAGES);
    render_world(fb, w, &c, 1, -1);
    CHECK(!memcmp(fb, plain, sizeof plain), "a wall in front hides them");
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 1; dy++)
            world_set(w, bx + dx, by + dy, bz, B_AIR);

    /* they lie round the middle of the face, at every stage and each way they are turned */
    int far_off = 0;
    for (int turn = 0; turn < 4; turn++) {
        const int x = FLOOR(og.player.x) + turn, y = 55, z = FLOOR(og.player.z);
        const Camera to = {FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 2, FIX(z) + FIX_ONE / 2, 0, 0, 0};
        world_set(w, x, y, z + 3, B_STONE);
        render_world(plain, w, &to, 1, -1);
        for (int stage = 1; stage <= CRACK_STAGES; stage++) {
            render_set_crack(x, y, z + 3, stage);
            render_world(fb, w, &to, 1, -1);
            long mx = 0, my = 0, n = 0;
            for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
                const int d = abs((fb[i] >> 5 & 63) - (plain[i] >> 5 & 63));
                mx += d * (2 * (i % SCREEN_W) + 1 - SCREEN_W), my += d * (2 * (i / SCREEN_W) + 1 - SCREEN_H), n += d;
            }
            const int ox = n ? (int)labs(mx * 5 / n) : 999, oy = n ? (int)labs(my * 5 / n) : 999;
            far_off = ox > far_off ? ox : far_off, far_off = oy > far_off ? oy : far_off;
        }
        world_set(w, x, y, z + 3, B_AIR);
    }
    CHECK(far_off <= 40, "the cracks' middle is the face's: %d tenths of a pixel off at most, of a face 92 wide", far_off);

    /* broken in survival: it cracks, then falls apart into pieces that shrink to nothing */
    og.mode = MODE_SURVIVAL;
    og.inv[og.slot].item = I_IRON_PICK, og.inv[og.slot].count = 1;
    Input hit = {0};
    hit.break_held = 1;
    game_update(&og, &none, 40);
    const Pick t = og.target;
    int f = 0, changes = 0;
    uint32_t key[GAME_KEYS], last = 0;
    for (; f < 200 && world_get(w, t.x, t.y, t.z) != B_AIR; f++) {
        chips_reset(&og.chips);
        game_update(&og, &hit, 20);
        chips_reset(&og.chips);
        game_picture_keys(&og, 1, key);
        changes += key[KEY_ANIMALS] != last, last = key[KEY_ANIMALS];
    }
    CHECK(f < 200 && changes >= 4 && changes <= CRACK_STAGES + 2, "broken after %d frames, %d looks", f, changes);
    chips_reset(&og.chips);
    chips_burst(&og.chips, B_STONE, t.x, t.y, t.z);
    RBox bits[CHIPS_MAX];
    int n = chips_boxes(&og.chips, bits, CHIPS_MAX), shrinks = n == 8;
    fix size = bits[0].hx;
    for (int g = 0; g < 8 && n; g++) {
        chips_update(&og.chips, w, 40);
        n = chips_boxes(&og.chips, bits, CHIPS_MAX);
        shrinks &= n == 8 && bits[0].hx < size, size = bits[0].hx;
    }
    for (int g = 0; g < 10; g++)
        chips_update(&og.chips, w, 40);
    CHECK(shrinks && !chips_boxes(&og.chips, bits, CHIPS_MAX), "eight pieces shrink away");
    game_free(&og);
}

/* The sharpened picture's table: built a little on each quiet frame, after the cave table, and
 * the same as building it a band at a time gives. (A group of its own: nothing has sharpened
 * a picture yet.) */
static void test_sharp_table(void)
{
    static Game sg;
    static uint16_t bits[SCREEN_W * SCREEN_H];
    if (game_init(&sg, 4242, MODE_CREATIVE)) {
        CHECK(0, "game_init");
        return;
    }
    const Camera c = game_camera(&sg);
    render_set_day(RENDER_LIGHTS - 1, 0, 0);
    const int fresh = !render_sharp_ready();
    int n = 0;
    for (; n < 99 && !(render_sharp_ready() && render_cave_ready()); n++)
        render_world(fb, &sg.world, &c, 2, -1);
    CHECK(!fresh || (n >= 24 && n <= 61), "sharp table built in %d moving frames, the cave's with it", n);
    render_world(bits, &sg.world, &c, 1, -1);
    render_set_day(0, 0, 0);
    for (int i = 0; i < 12; i++)                   /* a band each, so every one is built again */
        render_world(fb, &sg.world, &c, 1, -1);
    CHECK(memcmp(fb, bits, sizeof bits), "night looks different");
    render_set_day(RENDER_LIGHTS - 1, 0, 0);
    for (int i = 0; i < 12; i++)
        render_world(fb, &sg.world, &c, 1, -1);
    CHECK(!memcmp(fb, bits, sizeof bits), "back in daylight: the table as it was");
    game_free(&sg);
}

/* The largest step any pixel took between two pictures, in the screen's own steps (green has
 * twice as many), and in how many pixels it was over one. */
static int step_far;                       /* step_between: how many pixels are more than two steps off */
static int step_between(const uint16_t *a, const uint16_t *b, int *over)
{
    int most = 0;
    *over = 0, step_far = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        if (a[i] == b[i])
            continue;
        const int r = abs((a[i] >> 11) - (b[i] >> 11)), v = abs((a[i] & 31) - (b[i] & 31));
        const int g = (abs((a[i] >> 5 & 63) - (b[i] >> 5 & 63)) + 1) / 2;
        const int d = r > g ? (r > v ? r : v) : (g > v ? g : v);
        *over += d > 1, step_far += d > 2;
        most = d > most ? d : most;
    }
    return most;
}

/* Dusk and dawn are not to be seen happening: no picture differs from the one before by more than a step or so. */
static void test_turn(void);
static void test_hot(Game *g);

/* water mirrors what stands behind it, and only water does; an animal's shadow lies under it */
static void test_mirror(void)
{
    static World mw;
    static uint16_t off[SCREEN_W * SCREEN_H];
    CHECK(world_alloc(&mw) == 0, "room for a world");
    flat_world(&mw);
    for (int x = 0; x < WORLD_XZ; x++)
        for (int z = 0; z < WORLD_XZ; z++)
            if (z < 20)
                world_set(&mw, x, 10, z, B_WATER);
    render_set_day(RENDER_LIGHTS - 1, 0, 0);
    render_day_now();
    render_clouds = 0;
    const Camera c = {FIX(100) + FIX_ONE / 2, FIX(13), FIX(8), 0, DEG(-8), 0};
    for (int scale = 1; scale <= 2; scale++) {
        int water = 0, brown = 0, land = 0, upper = 0;
        render_mirror = 0;
        render_world(off, &mw, &c, scale, -1);
        render_mirror = 1;
        render_world(fb, &mw, &c, scale, -1);
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
            const int y = i / SCREEN_W, blue = (off[i] & 31) > (off[i] >> 11);
            if (y >= 170 || fb[i] == off[i])
                continue;
            if (y < 100)
                upper++;                    /* (the wall and the sky) */
            else if (!blue)
                land++;
            else
                water++, brown += (fb[i] & 31) + 3 <= (off[i] & 31);         /* (the sky it showed was bluer than planks) */
        }
        CHECK(!upper && land < 200 && water > 6000 && brown > 2500,
              "the wall in the water at detail %d: %d pixels of water changed, %d less blue, %d of land, %d over the shore", scale, water, brown, land, upper);
    }
    /* a box as an animal: over stone, high over it, and over water */
    for (int k = 0; k < 3; k++) {
        const Camera at = {FIX(100) + FIX_ONE / 2, FIX(13), FIX(k == 2 ? 12 : 24), 0, DEG(-20), 0};
        const RBox b = {.x = at.x, .y = FIX(k == 1 ? 17 : 11) + FIX_FRAC(1, 2), .z = at.z + FIX(4), .hx = FIX_FRAC(3, 10), .hy = FIX_FRAC(1, 2),
                        .hz = FIX_FRAC(3, 10), .r = 255, .group = 1};
        render_world(off, &mw, &at, 2, -1);
        render_set_boxes(&b, 1);
        render_world(fb, &mw, &at, 2, -1);
        int dark = 0;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            dark += fb[i] != off[i] && (fb[i] >> 11) < (off[i] >> 11) && (fb[i] >> 5 & 63) > 4;
        CHECK(k == 0 ? dark > 150 && dark < 4000 : dark == 0, "its shadow %s: %d pixels",
              k == 0 ? "on the ground" : k == 1 ? "not from high up" : "not on water", dark);
    }
    render_clouds = 1;
    world_free(&mw);
}

static void test_dusk(void)
{
    test_turn();
    static Game dg;
    static uint16_t last[SCREEN_W * SCREEN_H], sharp[SCREEN_W * SCREEN_H], clean[SCREEN_W * SCREEN_H];
    CHECK(game_init(&dg, 777, MODE_SURVIVAL) == 0, "a world to see the night fall in");
    dg.difficulty = PEACEFUL;                    /* (only the light is to change) */
    const Input none = {0};
    dg.light.off = 1;                   /* (and no shadows wandering) */
    /* down a village's street, south: houses, land far off and sky, neither sun nor moon */
    worldgen_at(&dg.world, 777, -416, -5);
    far_reset(&dg.far, 777);
    player_place(&dg.player, &dg.world, FIX(-415) - FIX_ONE / 2, FIX(33), FIX(-5));
    for (int f = 0; f < 1500; f++)
        game_update(&dg, &none, 16);
    far_update(&dg.far, &dg.world, FLOOR(dg.player.x), FLOOR(dg.player.z), FAR_ALL);
    for (int i = 0; i < ANIMALS_MAX; i++)
        dg.animals.a[i].alive = 0;
    dg.player.yaw = DEG(180), dg.player.pitch = DEG(-4);
    test_hot(&dg);
    const Camera c = game_camera(&dg);
    /* moving: every frame drawn, each a little on (the camera kept, to compare them) */
    for (int dawn = 0; dawn < 2; dawn++) {
        const uint32_t from = dawn ? DAWN_MS : DUSK_MS;
        int most = 0, over = 0, changed = 0;
        render_set_day(day_light(from, RENDER_LIGHTS), 0, 0);
        render_day_now();
        render_world(last, &dg.world, &c, 2, -1);
        for (uint32_t t = 0; t <= 101000; t += 36) {
            render_set_day(day_light(from + t, RENDER_LIGHTS), 0, 0);
            render_world(fb, &dg.world, &c, 2, -1);
            int o;
            const int d = step_between(fb, last, &o);
            most = d > most ? d : most, over = o > over ? o : over, changed += d > 0;
            memcpy(last, fb, sizeof last);
        }
        printf("  %s, moving: %d frames change something; the largest step %d of 31, over one "
               "in at most %d pixels\n", dawn ? "dawn" : "dusk", changed, most, over);
        CHECK(most <= 2 && over < 400 && render_day_settled(), "%s comes without a flash (%d, %d)",
              dawn ? "dawn" : "dusk", most, over);
    }
    /* standing still: the game's loop, with its sharp pictures */
    dg.day_ms = DUSK_MS - 5000;
    Still st;
    still_start(&st, 8);
    int drawn = 0, shown = 0, most = 0, over = 0, up = 0, blurred = 0, far = 0;
    for (int f = 0; f < 3200; f++) {
        game_update(&dg, &none, 36);
        dg.storm.north = 0, dg.foes.spawn_ms = -1000000;       /* (northern lights move by themselves; a blow would move you) */
        for (int i = 0; i < ANIMALS_MAX; i++)
            dg.animals.a[i].alive = 0;
        uint32_t key[GAME_KEYS];
        game_picture_keys(&dg, 2, key);
        const int next = still_next(&st, key, 1, render_light_ready() ? STILL_READY : STILL_WAIT);
        if (next != STILL_DRAW)
            game_light_idle(&dg);
        if (next == STILL_DRAW) {
            game_draw(&dg, fb, 2);
            drawn++;
            blurred += up;
        } else if (next == STILL_SHARPEN) {
            game_draw_sharp(&dg, sharp, st.part - 1, st.parts);
            if (st.part == st.parts) {
                int o;
                const int d = up ? step_between(sharp, clean, &o) : 0;
                if (up)
                    most = d > most ? d : most, over = o > over ? o : over, far = step_far > far ? step_far : far;
                memcpy(clean, sharp, sizeof clean);
                shown++, up = 1, st.no_animals = 1;       /* (a shooting star goes over it) */
            }
        }
    }
    const int level = render_light_shown();
    render_set_day(0, 0, 0);
    render_day_now();
    game_draw_sharp(&dg, sharp, 0, 1);
    int o;
    const int end = step_between(sharp, clean, &o);
    printf("  dusk, standing still: %d sharp pictures shown, %d blurred ones; the largest step "
           "%d of 31, over one in at most %d pixels\n", shown, drawn, most, over);
    /* (the stars and the sun moving are up to 33 pixels, as many as this view has; dark stones the colour of the sky used to let the
     * far land through, up to 138 of them; where the sun's glow thins out it and the sky darken in the same picture,
     * two steps on a thin line. Two steps, not more: far blossom trees and hills too, up to 348 pixels at once, where the grain of the far
     * land loses a step as it gets dark) */
    CHECK(!blurred && shown >= 50 && far <= 40 && over <= 400 && level == 0,
          "standing still, night falls in sharp pictures (%d blurred, %d shown, %d pixels jump, %d by more than two, light %d)",
          blurred, shown, over, far, level);
    CHECK(o <= 40, "and the last one is the night's (%d pixels off, by %d)", o, end);
    game_free(&dg);
}

static void group_places(void) { test_hollow(), test_pause(), test_ticker(); }

/* --- chests ----------------------------------------------------------------------------- */

static int things_in(const Slot *s)
{
    int n = 0;
    for (int i = 0; i < CHEST_SLOTS; i++)
        n += s[i].count;
    return n;
}

/* a save with its check number put right after a change */
static void save_sum(uint8_t *buf, long len)
{
    uint32_t h = 2166136261u;
    for (int k = 0; k < 4; k++)
        buf[16 + k] = (uint8_t)((uint32_t)len >> (8 * k));
    for (int i = 0; i < 16 && (buf[13] >= '7' || (buf[14] >= '0' && buf[14] <= '9')); i++)
        h = (h ^ buf[i]) * 16777619u;
    for (long i = 24; i < len; i++)
        h = (h ^ buf[i]) * 16777619u;
    for (int k = 0; k < 4; k++)
        buf[20 + k] = (uint8_t)(h >> (8 * k));
}

/* A save turned into one of version 13, in place: its new length. */
static long as_13(uint8_t *buf, long len)
{
    len -= parts_14(buf, len);
    buf[51] = !buf[51];
    memcpy(buf, "STRATA WORLD 13\n", 16);
    save_sum(buf, len);
    return len;
}

/* A save turned into one of version 11, in place: its new length. (No potion at work, no stand, no shield, no sign.) */
static long as_11(uint8_t *buf, long len)
{
    len = as_13(buf, len);
    long at = SAVE_HEAD;
    for (uint32_t i = 0; i < (buf[124] | (uint32_t)buf[125] << 8); i++)
        at += 11 + 3L * (buf[at + 8] | buf[at + 9] << 8);
    const int chests = buf[at];
    at += 4;
    for (int i = 0; i < chests; i++)
        at += 12 + 6 * buf[at + 10];
    at += 4 + 4 * buf[at] + 64 + 2 * (BAG_SLOTS - 24) + 4 * BAG_SLOTS + 6 * ARMOUR_SLOTS;
    memmove(buf + at, buf + at + 6, (size_t)(len - at - 6));
    len -= 6 + 8 * EFFECTS_12 + 4 + 4 + 4;       /* (no stand, no sign, no slot with several runes) */
    memcpy(buf, "STRATA WORLD 11\n", 16);
    save_sum(buf, len);
    return len;
}

/* A save turned into one of version 9, in place: its new length. (Nothing falls in it, and no carts.) */
static long as_10(uint8_t *buf, long len)
{
    len = as_11(buf, len);
    memcpy(buf, "STRATA WORLD 10\n", 16);
    save_sum(buf, len);
    return len;
}

static long as_9(uint8_t *buf, long len)
{
    len = as_10(buf, len);
    memcpy(buf, "STRATA WORLD 9\n", 16);
    save_sum(buf, len - 12);
    return len - 12;
}

/* A save turned into one of version 8, in place: its new length. (No block or thing of 2.5 in it.) */
static long as_8(uint8_t *buf, long len)
{
    len = as_9(buf, len);
    long from = SAVE_HEAD, to = SAVE_HEAD;
    for (uint32_t i = 0; i < (buf[124] | (uint32_t)buf[125] << 8); i++) {
        const int n = buf[from + 8] | buf[from + 9] << 8, realm = buf[from + 10];
        memmove(buf + to, buf + from, 10);
        buf[to + 9] = (uint8_t)(n >> 8 | (realm == REALM_HOLLOW ? 0x80 : realm == REALM_EMBER ? 0x40 : 0));
        memmove(buf + to + 10, buf + from + 11, 3 * (size_t)n);
        for (int k = 0; k < n; k++)
            buf[to + 11 + 3 * k] &= 0x3F;
        from += 11 + 3L * n, to += 10 + 3L * n;
    }
    long bag = from + 4;
    for (int i = 0; i < buf[from]; i++)
        bag += 12 + 6 * buf[bag + 10];
    bag += 4 + 4 * buf[bag] + 64 + 2 * (BAG_SLOTS - 24) + 3 * BAG_SLOTS;
    memmove(buf + to, buf + from, (size_t)(bag - from));
    memmove(buf + to + bag - from, buf + bag + BAG_SLOTS, (size_t)(len - bag - BAG_SLOTS));
    len -= from - to + BAG_SLOTS;
    memcpy(buf, "STRATA WORLD 8\n", 16);
    save_sum(buf, len);
    return len;
}

/* Chests: what the land's hold, opening, moving things without losing any, taking them
 * away, and saving. */
static void test_chests(void)
{
    /* what they hold: the same each time, real things, never too many to a slot */
    int bad = 0, empty = 0, differ = 0;
    int sum[LOOTS] = {0};
    for (int l = 0; l < LOOTS; l++)
        for (int i = 0; i < 400; i++) {
            Slot s[CHEST_SLOTS], again[CHEST_SLOTS], other[CHEST_SLOTS];
            chest_loot(777, l, i * 7 - 900, 20 + i % 20, i * 13, s);
            chest_loot(777, l, i * 7 - 900, 20 + i % 20, i * 13, again);
            chest_loot(778, l, i * 7 - 900, 20 + i % 20, i * 13, other);
            bad += memcmp(s, again, sizeof s) != 0;
            differ += memcmp(s, other, sizeof s) != 0;
            for (int k = 0; k < CHEST_SLOTS; k++)
                bad += s[k].count ? !item_valid(s[k].item) || s[k].count > item_stack(s[k].item) : s[k].item != 0;
            empty += !things_in(s);
            sum[l] += things_in(s);
        }
    CHECK(!bad && !empty && differ > 400 * LOOTS * 9 / 10, "loot: %d bad, %d empty, %d differ by seed", bad, empty, differ);
    printf("  a chest holds about: wild %d, home %d, store %d, forge %d, hollow %d things\n", sum[0] / 400,
           sum[1] / 400, sum[2] / 400, sum[3] / 400, sum[4] / 400);
    CHECK(sum[LOOT_STORE] > 2 * sum[LOOT_WILD], "a store has the most");

    static Game a, b;
    CHECK(game_init(&a, 4242, MODE_SURVIVAL) == 0, "a world for chests");
    Game *g = &a;
    World *w = &g->world;
    const int x = FLOOR(g->player.x), y = 50, z = FLOOR(g->player.z);
    for (int dx = -4; dx <= 4; dx++)            /* a floor in the air, by hand: not the player's */
        for (int dz = -4; dz <= 4; dz++) {
            world_set(w, x + dx, y - 1, z + dz, B_STONE);
            for (int k = 0; k < 6; k++)
                world_set(w, x + dx, y + k, z + dz, B_AIR);
        }
    world_set(w, x, y, z + 2, B_CHEST);
    player_place(&g->player, w, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
    g->player.yaw = 0, g->player.pitch = -DEG(35);
    Input none = {0}, ok = {0}, esc = {0}, many = {0}, dig = {0};
    ok.ok = ok.place_held = 1, esc.back = 1, many.block_delta = 1, dig.break_held = 1;
    run(g, none, 40);
    CHECK(g->target.hit && world_get(w, g->target.x, g->target.y, g->target.z) == B_CHEST, "aiming at the chest");
    static uint16_t fb[SCREEN_W * SCREEN_H];

    /* looked at and left: nothing is kept, nothing changes */
    g->inv[0].item = B_STONE, g->inv[0].count = 10;
    Slot loot[CHEST_SLOTS], s[CHEST_SLOTS];
    game_chest_things(g, x, y, z + 2, loot);
    CHECK(things_in(loot) > 0, "the land's chest has things in it");
    unsigned changes = g->changes;
    press(g, ok);
    CHECK(g->bag_open && g->chest >= 0 && g->bag_cur == BAG_AT_CHEST && g->inv[0].count == 10,
          "Enter opens it and puts no block down");
    game_draw(g, fb, 1);
    CHECK(game_bag_still(g), "the chest on screen stays");
    press(g, esc);
    CHECK(!g->bag_open && g->chest == -1 && g->chests.n == 0 && g->changes == changes, "looked at: nothing kept");

    /* every stack taken with times, one put back */
    press(g, ok);
    for (int i = 0; i < CHEST_SLOTS; i++)
        g->bag_cur = BAG_AT_CHEST + i, press(g, many);
    CHECK(things_in(g->chests.all[g->chest].s) == 0 && things_in(g->inv) == 10 + things_in(loot), "all taken");
    g->bag_cur = BAG_AT_SLOTS + 27;
    press(g, many);
    CHECK(!g->inv[0].count && g->chests.all[g->chest].s[0].item == B_STONE && g->chests.all[g->chest].s[0].count == 10,
          "times puts a stack in the chest");
    press(g, esc);
    CHECK(g->chests.n == 1 && g->changes == changes + 1, "now it is kept, and worth saving");
    press(g, ok);
    CHECK(g->chest == 0 && things_in(g->chests.all[0].s) == 10, "open again: as it was left");

    /* any keys at all: nothing is lost or made */
    uint32_t r = 99;
    const int total = things_in(g->inv) + 10;
    long hist[S_END] = {0};
    for (int i = 0; i < BAG_SLOTS; i++)
        hist[g->inv[i].item] += g->inv[i].count;
    for (int i = 0; i < CHEST_SLOTS; i++)
        hist[g->chests.all[0].s[i].item] += g->chests.all[0].s[i].count;
    bad = 0;
    int in_chest_most = 0;
    for (int i = 0; i < 20000; i++) {
        r = r * 1664525u + 1013904223u;
        Input k = {0};
        const unsigned q = r >> 20;
        k.nav_x = (int)(q % 3) - 1, k.nav_y = (int)(q / 3 % 3) - 1;
        k.ok = q / 9 % 3 == 0, k.block_delta = (int)(q / 27 % 5 == 0) - (int)(q / 27 % 5 == 1);
        k.hotbar_delta = q / 135 % 4 == 0;
        press(g, k);
        long now[S_END] = {0};
        for (int j = 0; j < BAG_SLOTS; j++) {
            const Slot *const t[2] = {&g->inv[j], &g->chests.all[0].s[j < CHEST_SLOTS ? j : 0]};
            for (int e = 0; e < (j < CHEST_SLOTS ? 2 : 1); e++)
                now[t[e]->item] += t[e]->count, bad += t[e]->count ? t[e]->count > item_stack(t[e]->item) : t[e]->item != 0;
        }
        now[0] = hist[0] = 0;
        bad += memcmp(now, hist, sizeof now) != 0 || !g->bag_open || g->chest != 0;
        const int in = things_in(g->chests.all[0].s);
        in_chest_most = in > in_chest_most ? in : in_chest_most;
        if (i % 500 == 0)
            game_draw(g, fb, 1);
    }
    CHECK(!bad, "20000 key presses: %d times something was lost, made or closed", bad);
    CHECK(in_chest_most > total / 2, "they moved things: %d of %d in the chest at most", in_chest_most, total);
    press(g, esc);

    /* taken away: only when all of it fits; then it is all in the bag */
    Slot bag[BAG_SLOTS];
    for (int i = 0; i < BAG_SLOTS; i++)
        g->inv[i].item = I_STONE_PICK, g->inv[i].count = 1;
    memset(g->chests.all[0].s, 0, sizeof g->chests.all[0].s);
    g->chests.all[0].s[5].item = B_GLASS, g->chests.all[0].s[5].count = 7;
    memset(&g->inv[3], 0, sizeof g->inv[3]);
    memcpy(bag, g->inv, sizeof bag);
    for (int i = 0; i < 200 && world_get(w, x, y, z + 2) == B_CHEST; i++)
        run(g, dig, 1);
    int glass = 0, box = 0;
    for (int i = 0; i < DROPS_MAX; i++) {
        const Drop *d = &g->drops.d[i];
        glass += d->alive && d->s.item == B_GLASS ? d->s.count : 0, box += d->alive && d->s.item == B_CHEST;
    }
    CHECK(world_get(w, x, y, z + 2) != B_CHEST && g->chests.n == 0 &&
          glass + inv_count(g->inv, B_GLASS) == 7 && box + inv_count(g->inv, B_CHEST) == 1,
          "taken away, it lies on the ground with its things (%d, %d)", glass, box);
    memset(&g->inv[12], 0, 2 * sizeof g->inv[12]);
    memset(&g->inv[3], 0, sizeof g->inv[3]);
    g->player.z += FIX_ONE;
    run(g, none, 60);
    CHECK(inv_count(g->inv, B_GLASS) == 7 && inv_count(g->inv, B_CHEST) == 1 && !drops_count(&g->drops),
          "walked over, all of it is in the bag: %d, %d, %d left", inv_count(g->inv, B_GLASS),
          inv_count(g->inv, B_CHEST), drops_count(&g->drops));
    player_place(&g->player, w, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
    run(g, none, 2);

    /* one of your own is empty, and Shift puts a block against it */
    memset(g->inv, 0, sizeof g->inv);
    world_edit(w, x, y - 1, z + 2, B_STONE);
    g->inv[0].item = B_CHEST, g->inv[0].count = 2;
    g->slot = 0;
    run(g, none, 2);
    press(g, ok);
    run(g, none, 2);
    CHECK(world_get(w, x, y, z + 2) == B_CHEST && g->inv[0].count == 1, "put down");
    game_chest_things(g, x, y, z + 2, s);
    CHECK(!things_in(s), "one of your own starts empty");
    Input shift = ok;
    shift.sneak = 1;
    press(g, shift);
    CHECK(g->inv[0].count == 0 && !g->bag_open, "Shift and Enter put a block against it");
    run(g, none, 2);
    g->inv[0].item = B_LANTERN, g->inv[0].count = 9;
    CHECK(world_get(w, g->target.x, g->target.y, g->target.z) == B_CHEST, "aiming at a chest still");
    const int cx = g->target.x, cy = g->target.y, cz = g->target.z;
    press(g, ok);
    g->bag_cur = BAG_AT_SLOTS + 27;
    press(g, many);
    press(g, esc);
    game_chest_things(g, cx, cy, cz, s);
    CHECK(s[0].item == B_LANTERN && s[0].count == 9 && g->chests.n == 1, "nine lanterns put away");

    /* saved and read back; every cut or changed copy refused */
    CHECK(chests_add(&g->chests, REALM_HOLLOW, -300, 7, 12345) == 1, "one in the Netherglow");
    g->chests.all[1].s[23].item = I_IRON_PICK, g->chests.all[1].s[23].count = 1;
    worldgen_keep_land(-3, 5);
    long len = save_size(g);
    uint8_t *buf = malloc((size_t)len);
    CHECK(save_write(g, buf) == len, "a save's size with chests");
    SaveInfo info;
    CHECK(save_check(buf, len, &info) == 0 && info.version == 15 && info.chests == 2 && info.areas == 1, "it checks out");
    worldgen_free_land();
    CHECK(game_load(&b, buf, len) == 0, "loaded");
    int ax = 0, az = 0;
    if (worldgen_kept_land() == 1)
        worldgen_kept_area(0, &ax, &az);
    CHECK(b.chests.n == 2 && !memcmp(b.chests.all, a.chests.all, 2 * sizeof *a.chests.all) && ax == -3 && az == 5,
          "the same chests and areas");
    uint8_t *odd = malloc((size_t)len);
    bad = 0;
    for (int i = 0; i < 40; i++) {              /* the end of it, byte by byte, with the sum right */
        memcpy(odd, buf, (size_t)len);
        odd[len - 1 - i] ^= 0xFF;
        save_sum(odd, len);
        SaveInfo si;
        if (save_check(odd, len, &si) == 0)     /* (a place or a kind can be another real one) */
            bad += si.chests != 2 || si.areas != 1;
        memcpy(odd, buf, (size_t)len);
        save_sum(odd, len - 1 - i);
        bad += save_check(odd, len - 1 - i, &si) == 0;
    }
    CHECK(!bad, "%d wrong saves were taken", bad);
    len = as_8(buf, len);
    CHECK(save_check(buf, len, &info) == 0 && info.version == 8, "the same as version 8");
    memcpy(odd, buf, (size_t)len);
    long two = SAVE_HEAD;                       /* two picks in a slot of the second chest */
    for (uint32_t i = 0; i < (buf[124] | (uint32_t)buf[125] << 8); i++)
        two += 10 + 3L * ((buf[two + 8] | buf[two + 9] << 8) & 0x7FFF);
    two += 4;
    two += 12 + 6L * buf[two + 10] + 12;
    CHECK(odd[two + 1] == I_IRON_PICK && odd[two + 2] == 1, "the pick's place in the save");
    odd[two + 2] = 2;
    save_sum(odd, len);
    CHECK(save_check(odd, len, &info) != 0, "two picks in a chest's slot are refused");
    game_free(&b);

    /* a version 2 save: the same without chests; where its player worked no village comes */
    long at = SAVE_HEAD;
    const uint32_t chunks = buf[124] | (uint32_t)buf[125] << 8;
    for (uint32_t i = 0; i < chunks; i++)
        at += 10 + 3L * ((buf[at + 8] | buf[at + 9] << 8) & 0x7FFF);
    memcpy(odd, buf, (size_t)at);
    memcpy(odd, "STRATA WORLD 2\n", 16);
    save_sum(odd, at);
    CHECK(save_check(odd, at, &info) == 0 && info.version == 2 && !info.chests, "a version 2 save checks out");
    CHECK(game_load(&b, odd, at) == 0 && b.chests.n == 0 && worldgen_kept_land() >= 1, "and loads, its land kept");
    int found = 0;
    for (int i = 0; i < worldgen_kept_land(); i++) {
        worldgen_kept_area(i, &ax, &az);
        found |= ax == x >> AREA_LOG && az == (z + 2) >> AREA_LOG;
    }
    CHECK(found, "the area built on is kept");
    game_free(&b);

    /* a version 3 save: the things that aren't blocks had numbers from 64 */
    memcpy(odd, buf, (size_t)at + 4);
    memcpy(odd, "STRATA WORLD 3\n", 16);
    int moved = 0;
#define OLD(I) (odd[I] >= ITEM_FIRST ? (void)(odd[I] = (uint8_t)(odd[I] - ITEM_FIRST + 64), moved++) : (void)0)
    for (int i = 0; i < 24; i++)
        OLD(64 + 2 * i);
    long c3 = at + 4, c5 = at + 4;              /* and three bytes a slot, and nothing after the areas */
    for (uint32_t i = 0; i < buf[at]; i++) {
        memcpy(odd + c3, buf + c5, 12);
        for (int k = 0; k < buf[c5 + 10]; k++) {
            memcpy(odd + c3 + 12 + 3 * k, buf + c5 + 12 + 6 * k, 3);
            OLD(c3 + 12 + 3 * k + 1);
        }
        c3 += 12 + 3 * buf[c5 + 10], c5 += 12 + 6 * buf[c5 + 10];
    }
#undef OLD
    memcpy(odd + c3, buf + c5, 8);              /* (the one area) */
    save_sum(odd, c3 + 8);
    CHECK(moved >= 1 && save_check(odd, c3 + 8, &info) == 0 && info.version == 3, "a version 3 save checks out (%d things)", moved);
    CHECK(game_load(&b, odd, c3 + 8) == 0 && !moved_wrong(&b, g) && b.food == FOOD_MAX && !b.xp && !b.has_bed,
          "and loads with every thing what it was, and you well fed (%d)", moved_wrong(&b, g));
    game_free(&b);

    /* a version 5 save (between releases): 24 slots in the bag, and a day half as long */
    const long rest = c5 + 8, l7 = len - 24 - 16 * boats_count(&g->boats) - 132 * g->explored.n;      /* (without version 8's last parts) */
    memcpy(odd, buf, (size_t)rest + 64);
    memcpy(odd, "STRATA WORLD 5\n", 16);
    memcpy(odd + rest + 64, buf + rest + 64 + 24, 72);
    memcpy(odd + rest + 64 + 72, buf + rest + 64 + 24 + 108, (size_t)(l7 - rest - 64 - 24 - 108));
    const uint32_t noon = 123456;
    for (int k = 0; k < 4; k++)
        odd[112 + k] = (uint8_t)(noon >> (8 * k));
    save_sum(odd, l7 - 60);
    CHECK(save_check(odd, l7 - 60, &info) == 0 && info.version == 5 && info.day_ms == 2 * noon, "a version 5 save checks out");
    CHECK(game_load(&b, odd, l7 - 60) == 0 && !moved_wrong(&b, g) && b.food == g->food && b.xp == g->xp && b.slot == g->slot,
          "and loads, its bag and chests in their new rows (%d)", moved_wrong(&b, g));
    odd[49] = 8;
    save_sum(odd, l7 - 60);
    CHECK(save_check(odd, l7 - 60, &info) != 0, "it had no ninth slot to pick");
    game_free(&b);
    free(odd), free(buf);

    /* creative: taken away at once with what is in it */
    g->mode = MODE_CREATIVE;
    run(g, none, 2);
    press(g, dig);
    CHECK(world_get(w, cx, cy, cz) == B_AIR && g->chests.n == 1, "creative: gone, and what was in it");
    game_free(g);
    worldgen_free_land();
}


/* every block of a village's area, summed so that any one changed or moved shows */
static uint32_t area_sum(const World *w, const Village *v)
{
    uint32_t s = 0;
    for (int x = v->x0; x < v->x0 + 64; x++)
        for (int z = v->z0; z < v->z0 + 64; z++)
            for (int y = 0; y < WORLD_H; y++)
                s = s * 31 + world_get(w, x, y, z);
    return s;
}

/* A village's folk for some minutes, you standing in its square: they come, never more than
 * four, keep to the village and out of walls, get about from spot to spot, and rest. */
static void watch_folk(Game *g, const Village *vp, int minutes)
{
    const Village v = *vp;
    int most = 0, others = 0, out = 0, bad = 0, homes = 0, folk_ms = 0, indoors = 0, still = 0, all = 0;
    fix far = 0;
    unsigned been = 0;
    const int ex = v.x0 + 32, ez = v.z0 + 32;
    world_stream(&g->world, ex, ez, SLOTS * SLOTS);
    animals_reset(&g->animals, v.h);
    for (int f = 0; f < minutes * 60 * 25; f++) {
        const Animals b = g->animals;
        animals_update(&g->animals, &g->world, FIX(ex), FIX(v.y + 1), FIX(ez), f / 50 * 300 & ANGLE_MASK, 40);
        int folk = 0, rest = 0;
        for (int i = 0; i < ANIMALS_MAX; i++) {
            const Animal *a = &g->animals.a[i], *o = &b.a[i];
            if (!a->alive || a->kind != A_FOLK) {
                rest += a->alive;
                continue;
            }
            folk++, folk_ms++;
            const int x = FLOOR(a->x), z = FLOOR(a->z), y = FLOOR(a->y);
            out += !village_clear(&v, x, z);
            bad += block_solid(world_get(&g->world, x, y, z)) || !block_solid(world_get(&g->world, x, y - 1, z));
            indoors += village_plot(&v, x, z) >= 0;
            if (!o->alive) {
                homes += village_plot(&v, x, z) >= 0;
                continue;
            }
            const fix mx = abs(a->x - o->x), mz = abs(a->z - o->z);
            far = mx > far ? mx : mz > far ? mz : far;
            still += a->x == o->x && a->z == o->z && a->yaw == o->yaw;
            if (o->walk_ms > 1000 && a->walk_ms < 0 && !a->going)       /* got where it was off to */
                been |= 1u << a->spot;
        }
        most = folk > most ? folk : most, others = folk == FOLK_MOST && rest > others ? rest : others;
    }
    int spots = 0;
    for (int i = 0; i < VILLAGE_SPOTS; i++)
        spots += been >> i & 1;
    printf("  %s: %d folk (and %d animals), %d came from a home; %d of %d spots visited; %d%% on a plot, %d%% standing, "
           "%.2f blocks in a frame at most\n", village_name(&v), most, others, homes, spots, VILLAGE_SPOTS,
           indoors * 100 / folk_ms, still * 100 / folk_ms, far / 65536.0);
    CHECK(most == FOLK_MOST && homes >= FOLK_MOST && !out && !bad && others <= WILD_MOST - FOLK_MOST,
          "folk: %d most, %d out of the village, %d in a wall or the air", most, out, bad);
    CHECK(spots >= (minutes > 1 ? 12 : 3) && indoors * 100 < 8 * folk_ms && still * 100 > 15 * folk_ms && far < FIX_FRAC(1, 10),
          "folk get about: %d spots, %d of %d frames on a plot", spots, indoors, folk_ms);
    for (int i = 0; i < VILLAGE_PLOTS; i++) {           /* one of each work lives there */
        int x, z;
        if (village_indoors(&v, i, &x, &z)) {
            all |= 1 << village_job(&v, i);
            CHECK(!block_solid(world_get(&g->world, x, v.y + 1, z)) && !block_solid(world_get(&g->world, x, v.y + 2, z)),
                  "%s: there is room at home in plot %d (style %d)", village_name(&v), i, v.style);
        }
    }
    CHECK(all == (1 << FOLK_JOBS) - 1, "every work is done in %s: %x", village_name(&v), all);
}

/* Night falls: they walk home and stay in; at dawn they come out again. */
static void watch_night(Game *g, const Village *vp)
{
    const Village v = *vp;
    const int ex = v.x0 + 32, ez = v.z0 + 32;
    int in = 0, folk = 0, bad = 0, out = 0, strayed = 0;
    g->animals.night = 1;
    for (int f = 0; f < 240 * 25; f++) {
        animals_update(&g->animals, &g->world, FIX(ex), FIX(v.y + 1), FIX(ez), f / 50 * 300 & ANGLE_MASK, 40);
        for (int i = 0; i < ANIMALS_MAX; i++) {
            const Animal *a = &g->animals.a[i];
            if (!a->alive || a->kind != A_FOLK)
                continue;
            const int x = FLOOR(a->x), z = FLOOR(a->z), y = FLOOR(a->y);
            const int on_bed = shape_bed(world_get(&g->world, x, y, z)) && (a->y & (FIX_ONE - 1)) >= FIX_ONE / 2;
            bad += (block_solid(world_get(&g->world, x, y, z)) && !on_bed) || !block_solid(world_get(&g->world, x, y - 1, z));
            if (f >= 120 * 25)
                folk++, in += village_plot_no(&v, x, z) == a->home, strayed += village_plot(&v, x, z) < 0;
        }
    }
    g->animals.night = 0;
    for (int f = 0; f < 60 * 25; f++) {
        animals_update(&g->animals, &g->world, FIX(ex), FIX(v.y + 1), FIX(ez), f / 50 * 300 & ANGLE_MASK, 40);
        int n = 0;
        for (int i = 0; i < ANIMALS_MAX; i++)
            n += g->animals.a[i].alive && g->animals.a[i].kind == A_FOLK &&
                 village_plot(&v, FLOOR(g->animals.a[i].x), FLOOR(g->animals.a[i].z)) < 0;
        out = n > out ? n : out;
    }
    printf("  %s by night: at home %d%% of the time, out %d%%; %d out at once by day\n", village_name(&v),
           in * 100 / (folk + !folk), strayed * 100 / (folk + !folk), out);
    CHECK(folk && in * 100 > 90 * folk && !bad, "folk are home at night (%d of %d; %d in a wall)", in, folk, bad);
    CHECK(out >= 3, "and out by day (%d)", out);
}

static void test_villages(void)
{
    static World w, w2;
    static const uint32_t SEEDS[] = {4242, 777, 20261218, 605544043};
    int found = 0, shares = 0, looked = 0, styles = 0;
    CHECK(world_alloc(&w) == 0 && world_alloc(&w2) == 0, "two worlds for villages");
    for (int n = 0; n < 4; n++) {
        const uint32_t seed = SEEDS[n];
        int looked_here = 0;
        for (int cx = -3; cx <= 3; cx++)
            for (int cz = -3; cz <= 3; cz++) {
                int here = 0;
                shares++;
                for (int a = 0; a < 16; a++) {
                    const int ax = cx * 4 + a % 4, az = cz * 4 + a / 4;
                    const Village *p = village_in_area(seed, ax, az);
                    if (!p)
                        continue;
                    here++;
                    const Village v = *p;
                    styles |= 1 << v.style;
                    /* asked again after others took its place in the table: the same */
                    village_in_area(seed + 9, ax, az);
                    village_in_area(seed, ax + 32, az);
                    p = village_in_area(seed, ax, az);
                    CHECK(p && !memcmp(p, &v, sizeof v), "seed %u: village %d,%d is the same again", seed, ax, az);
                    int kind, sx, sy, sz, stores = 0, forges = 0;
                    CHECK(!worldgen_site(seed, ax, az, &kind, &sx, &sy, &sz), "no other building in its area");
                    for (int i = 0; i < VILLAGE_PLOTS; i++)
                        stores += v.kind[i] == PLOT_STORE, forges += v.kind[i] == PLOT_FORGE;
                    CHECK(stores == 1 && forges == 1, "one store, one forge");
                    if (looked_here++ >= 2)
                        continue;
                    looked++;

                    /* its blocks: the same whatever order the chunks are made in */
                    worldgen_at(&w, seed, v.x0 + 32, v.z0 + 32);
                    worldgen_at(&w2, seed, v.x0 + 2000, v.z0);     /* (elsewhere first) */
                    for (int k = 15; k >= 0; k--)
                        worldgen_chunk(&w2, v.x0 / 16 + k % 4, v.z0 / 16 + k / 4);
                    CHECK(area_sum(&w, &v) == area_sum(&w2, &v), "%s: the same blocks in any order", village_name(&v));

                    /* the ground is where worldgen_height says, the plots level */
                    int off = 0, off_far = 0, seen = 0;
                    uint32_t tile[64];
                    for (int tx = v.x0 / 8; tx < v.x0 / 8 + 8; tx++)
                        for (int tz = v.z0 / 8; tz < v.z0 / 8 + 8; tz++) {
                            worldgen_far_tile(seed, tx, tz, 0, tile, 8);
                            for (int c = 0; c < 64; c++) {
                                const int x = tx * 8 + c % 8, z = tz * 8 + c / 8;
                                const int h = worldgen_height(seed, x, z);
                                off += !block_solid(world_get(&w, x, h, z)) && world_get(&w, x, h, z) != B_WATER;
                                if (!village_clear(&v, x, z))
                                    continue;
                                off += x >= v.x0 + VILLAGE_FROM && x <= v.x0 + VILLAGE_TO && z >= v.z0 + VILLAGE_FROM &&
                                       z <= v.z0 + VILLAGE_TO && h != v.y;
                                int top = WORLD_H - 1;
                                while (world_get(&w, x, top, z) == B_AIR)
                                    top--;
                                seen++;
                                off_far += top != FAR_TOP(tile[c]) - 1;
                            }
                        }
                    CHECK(!off, "%s: %d columns off the ground's height", village_name(&v), off);
                    CHECK(off_far * 100 < seen * 14, "%s: %d of %d columns not as high from far off", village_name(&v), off_far, seen);

                    /* its chests, and what is in them; none hangs or is walled in */
                    int chests[LOOTS] = {0}, lamps = 0, shut = 0;
                    for (int x = v.x0; x < v.x0 + 64; x++)
                        for (int z = v.z0; z < v.z0 + 64; z++)
                            for (int y = v.y; y < v.y + 12; y++) {
                                const Block b = world_get(&w, x, y, z);
                                lamps += b == B_LANTERN;
                                if (b != B_CHEST)
                                    continue;
                                chests[worldgen_loot(seed, REALM_SURFACE, x, y, z)]++;
                                shut += world_get(&w, x, y + 1, z) != B_AIR || !block_solid(world_get(&w, x, y - 1, z));
                            }
                    CHECK(chests[LOOT_STORE] == 2 && chests[LOOT_FORGE] == 1 && chests[LOOT_HOME] >= 1 && !chests[LOOT_WILD] && !shut,
                          "%s: chests store %d forge %d home %d wild %d, %d shut in", village_name(&v), chests[LOOT_STORE],
                          chests[LOOT_FORGE], chests[LOOT_HOME], chests[LOOT_WILD], shut);
                    CHECK(lamps >= 15, "%s: %d lanterns", village_name(&v), lamps);

                    /* on foot from the street's end: every door and through it, a step up or down */
                    static uint8_t at[64][64];
                    static int16_t todo[4096];
                    memset(at, 0, sizeof at);
                    int nt = 0, mx, mz, doors = 0, in = 0;
                    village_middle(&v, &mx, &mz);
                    mx += 4 - v.x0, mz -= v.z0;
                    at[mx][mz] = (uint8_t)(v.y + 1), todo[nt++] = (int16_t)(mx * 64 + mz);
                    for (int i = 0; i < nt; i++)
                        for (int d = 0; d < 4; d++) {
                            const int x = todo[i] / 64, z = todo[i] % 64, fy = at[x][z];
                            const int nx = x + (d == 0) - (d == 1), nz = z + (d == 2) - (d == 3);
                            if (nx < 0 || nz < 0 || nx > 63 || nz > 63 || at[nx][nz])
                                continue;
                            for (int y = fy; y >= fy - 1; y--)
                                if (!block_solid(world_get(&w, v.x0 + nx, y, v.z0 + nz)) &&
                                    !block_solid(world_get(&w, v.x0 + nx, y + 1, v.z0 + nz)) &&
                                    block_solid(world_get(&w, v.x0 + nx, y - 1, v.z0 + nz))) {
                                    at[nx][nz] = (uint8_t)y, todo[nt++] = (int16_t)(nx * 64 + nz);
                                    break;
                                }
                        }
                    for (int i = 0; i < VILLAGE_PLOTS; i++) {
                        int dx, dz;
                        if (!village_door(&v, i, &dx, &dz))
                            continue;
                        doors++;
                        int inside = 0;
                        for (int d = 0; d < 4; d++) {           /* two steps on, on its plot */
                            const int x = dx + 2 * ((d == 0) - (d == 1)), z = dz + 2 * ((d == 2) - (d == 3));
                            inside |= at[x - v.x0][z - v.z0] && village_plot(&v, x, z) == v.kind[i];
                        }
                        in += at[dx - v.x0][dz - v.z0] && inside;
                    }
                    CHECK(doors == 9 && in == doors, "%s (style %d): into %d of %d houses on foot", village_name(&v), v.style, in, doors);
                }
                CHECK(here <= 1, "at most one village to a share");
                found += here;
            }
    }
    printf("  a village in %d of %d shares of 256 x 256; %d looked at block by block, styles %x\n", found, shares, looked, styles);
    CHECK(found * 100 > shares * 45 && looked == 8, "villages are neither rare nor everywhere");

    world_free(&w), world_free(&w2);

    /* the nearest is found; land kept as it was has none, and freed has it back */
    const Village *p = village_near(4242, 0, 0, 0);
    CHECK(p != 0, "one near the start");
    if (p) {
        const Village v = *p;
        const int ax = v.x0 >> 6, az = v.z0 >> 6;
        const int h = worldgen_height(4242, v.x0 + 20, v.z0 + 20);
        int r;
        worldgen_keep_land(ax, az);
        CHECK(!village_in_area(4242, ax, az), "none on kept land");
        CHECK(worldgen_height(4242, v.x0 + 20, v.z0 + 20) == worldgen_land(4242, v.x0 + 20, v.z0 + 20, &r), "kept land is as it lay");
        worldgen_free_land();
        CHECK(village_in_area(4242, ax, az) && worldgen_height(4242, v.x0 + 20, v.z0 + 20) == h, "freed land has its village again");

        /* walking in says its name, once; going out and in says it again */
        static Game g;
        CHECK(game_init(&g, 4242, MODE_CREATIVE) == 0, "a world for a visit");
        Input in = {0};
        int mx, mz;
        village_middle(&v, &mx, &mz);
        world_stream(&g.world, mx, mz, SLOTS * SLOTS);
        g.player.x = FIX(mx + 4) + FIX_ONE / 2, g.player.z = FIX(mz) + FIX_ONE / 2, g.player.y = FIX(v.y + 1);
        game_update(&g, &in, 33);
        CHECK(g.in_village && g.note_ms > 2000 && strstr(g.note, village_name(&v)), "its name on the way in");
        for (int i = 0; i < 120; i++)
            game_update(&g, &in, 33);
        CHECK(g.in_village && g.note_ms <= 0, "and only then");

        watch_folk(&g, &v, 4);
        int watched = 0;
        for (int k = 0; k < 256 && watched < 4; k++) {
            const Village *o = village_in_area(4242, k % 16 - 8, k / 16 - 8);
            if (o && o != village_in_area(4242, ax, az)) {
                const Village here = *o;
                watch_folk(&g, &here, 4), watch_night(&g, &here), watched++;
            }
        }
        world_stream(&g.world, mx, mz, SLOTS * SLOTS);
        watch_folk(&g, &v, 1);

        /* berries for a gift, once a minute; words when you hold nothing */
        g.mode = MODE_SURVIVAL, g.health = 10;
        Animal *a = 0;
        for (int i = 0; i < ANIMALS_MAX; i++)
            if (g.animals.a[i].alive && g.animals.a[i].kind == A_FOLK)
                a = &g.animals.a[i];
        if (a) {
            memset(g.inv, 0, sizeof g.inv);
            for (int turn = 0; turn < 3; turn++) {
                a->x = FIX(mx + 3) + FIX_ONE / 2, a->z = FIX(mz + 3) + FIX_ONE / 2, a->y = FIX(v.y + 1), a->rise = 0;
                a->flee_ms = 0;
                player_place(&g.player, &g.world, a->x, a->y, a->z - FIX(2));
                g.player.yaw = 0, g.player.pitch = -DEG(20), g.slot = 0, g.place_wait = 0;
                g.inv[0].item = turn < 2 ? B_BERRY_BUSH : 0, g.inv[0].count = turn < 2 ? 5 : 0;
                Input none = {0};
                game_update(&g, &none, 1);
                in.place_held = 1, in.ok = 1;
                game_update(&g, &in, 33);
                in.place_held = 0, in.ok = 0;
                int things = 0;
                const char *said = turn == 2 ? g.trade_says : g.note;
                const int noted = turn == 2 ? g.bag_open && g.trade && said : g.note_ms > 0;
                bag_close(&g);                  /* (its trades, with nothing it likes in your hand) */
                for (int k = 0; k < 45; k++) {   /* what it gives lands before you: you walk to it */
                    a->flee_ms = 0;
                    for (int d = 0; d < DROPS_MAX && k == 20; d++)
                        if (g.drops.d[d].alive)
                            player_place(&g.player, &g.world, g.drops.d[d].x, g.drops.d[d].y, g.drops.d[d].z);
                    game_update(&g, &none, 40);
                }
                for (int k = 1; k < BAG_SLOTS; k++)
                    things += g.inv[k].count;
                CHECK(g.inv[0].count == (turn == 0 ? 4 : turn == 1 ? 5 : 0) && things > 0 && noted,
                      "folk, turn %d: %d berries left, %d things given, note %s", turn, g.inv[0].count, things, said);
                if (turn == 1)
                    CHECK(!strncmp(g.note, "I am full", 9), "a second gift waits: %s", g.note);
            }
        } else {
            CHECK(0, "someone to give berries to");
        }
        game_free(&g);
    }
}

/* A picture turned for the calculator's screen: every pixel where the screen reads it. */
/* The renderer's small tables moved to other memory and back (the calculator's on-chip
 * memory): the same pictures, moving and sharp, with nothing written past the room asked for,
 * and nothing left behind that is still used. */
static void test_hot(Game *g)
{
    static uint16_t was[2][SCREEN_W * SCREEN_H], is[SCREEN_W * SCREEN_H];
    const unsigned size = render_hot_size();
    uint8_t *const room = malloc(size + 64);
    /* (where pointers are as long as the calculator's; its own build checks it as it is made: render.c) */
    CHECK(room != 0 && (sizeof(void *) > 4 || size + SCREEN_W * SCREEN_H * 2 <= 0x34000u), "tables and picture fit on the chip");
    if (!room)
        return;
    memset(room, 0xA5, size + 64);
    const Camera c = game_camera(g);
    for (int k = 0; k < 2; k++)
        render_world(was[k], &g->world, &c, 2 - k, -1);
    for (int home = 0; home < 2; home++) {
        render_hot(home ? 0 : room);
        if (home)
            memset(room, 0x5A, size);
        for (int k = 0; k < 2; k++) {
            render_world(is, &g->world, &c, 2 - k, -1);
            CHECK(memcmp(is, was[k], sizeof is) == 0, "the same picture with the tables moved");
        }
        int past = 0;
        for (int i = 0; i < 64; i++)
            past += room[size + i] != 0xA5;
        CHECK(past == 0, "the tables stay within their room");
    }
    free(room);
}

static void test_turn(void)
{
    static uint16_t in[SCREEN_W * SCREEN_H] __attribute__((aligned(32)));
    static uint16_t out[SCREEN_W * SCREEN_H + 16] __attribute__((aligned(32)));
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        in[i] = (uint16_t)(i * 40503u >> 3);
    for (int i = 0; i < 16; i++)
        out[SCREEN_W * SCREEN_H + i] = 0xABCD;
    turn_picture(in, out);
    int wrong = 0, past = 0;
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W; x++)
            wrong += out[x * SCREEN_H + SCREEN_H - 1 - y] != in[y * SCREEN_W + x];
    for (int i = 0; i < 16; i++)
        past += out[SCREEN_W * SCREEN_H + i] != 0xABCD;
    CHECK(!wrong && !past, "a turned picture: %d pixels wrong, %d written past its end", wrong, past);
}

/* ---- the survival and living-world parts (2026-12-23) ---- */

/* one thing in the hand */
static void hold(Game *g, int item, int n)
{
    memset(g->inv, 0, sizeof g->inv);
    g->slot = 0, g->inv[0].item = (Item)item, g->inv[0].count = (uint8_t)n;
}

/* keep the monsters out of a test */
static void calm(Game *g, Input in, int frames)
{
    for (int i = 0; i < frames; i++)
        g->foes.spawn_ms = -100000, g->animals.spawn_ms = -100000, game_update(g, &in, 50);
}

static void test_kept_animals(void)
{
    static Game g, b;
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for a farm");
    World *w = &g.world;
    Animals *z = &g.animals;
    const Input none = {0};
    Input use = {0}, hit = {0};
    use.place_held = use.ok = 1, hit.break_held = 1;
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    const fix px = g.player.x, py = g.player.y, pz = g.player.z;

    /* each kind: struck until it dies, what it leaves lies there */
    static const uint8_t KIND[] = {A_COW, A_PIG, A_SHEEP, A_CHICKEN};
    static const uint8_t MEAT[] = {I_BEEF, I_PORK, I_MUTTON, I_CHICKEN};
    for (int k = 0; k < 4; k++) {
        animals_reset(z, 5 + (uint32_t)k), drops_reset(&g.drops, 3);
        hold(&g, I_IRON_SWORD, 1);
        g.xp = 0;
        int blows = 0;
        const int i = animals_put(z, KIND[k], px, py, pz + FIX(2), DEG(180));
        for (; blows < 20 && z->a[i].alive && !z->a[i].dying_ms; blows++) {
            z->a[i].x = px, z->a[i].y = py, z->a[i].z = pz + FIX(2);
            player_place(&g.player, w, px, py, pz);
            g.player.yaw = 0, g.player.pitch = -DEG(25);
            calm(&g, none, 1), calm(&g, hit, 1);
        }
        CHECK(blows >= 1 && blows <= 3 && z->a[i].dying_ms > 0, "a %s falls after %d blows", animal_name(KIND[k]), blows);
        CHECK(had_of(&g, MEAT[k]) >= 1 && g.inv[0].wear == blows, "and leaves %d %s, the sword worn %d", had_of(&g, MEAT[k]),
              item_name(MEAT[k]), g.inv[0].wear);
        calm(&g, none, 12);
        CHECK(!z->a[i].alive, "and is gone");
    }
    /* folk: they run, nobody hurts them */
    animals_reset(z, 9);
    Left left;
    animals_put(z, A_FOLK, px, py, pz + FIX(2), 0);
    for (int k = 0; k < 30; k++)
        CHECK(!animals_strike(z, 0, 9, px, pz, 0, &left), "folk don't fall");
    CHECK(z->a[0].alive && !z->a[0].dying_ms, "still there");

    /* shorn once; again when it has grown back */
    animals_reset(z, 11), drops_reset(&g.drops, 3);
    hold(&g, I_SHEARS, 1);
    animals_put(z, A_SHEEP, px, py, pz + FIX(2), DEG(90));
    player_place(&g.player, w, px, py, pz);
    calm(&g, none, 1), calm(&g, use, 1);
    const int wool = had_of(&g, B_WOOL);
    CHECK(wool >= 1 && wool <= 3 && z->a[0].shorn_ms > 0 && g.inv[0].wear == 1, "shorn: %d wool", wool);
    CHECK(!animals_shear(z, 0), "not twice");
    z->a[0].shorn_ms = 10;
    calm(&g, none, 1);
    CHECK(animals_shear(z, 0) > 0, "grown back");

    /* two fed: they come together and have a young one, all of them yours */
    animals_reset(z, 12), drops_reset(&g.drops, 3), g.xp = 0;
    animals_put(z, A_COW, px - FIX(3), py, pz + FIX(4), 0), animals_put(z, A_COW, px + FIX(3), py, pz + FIX(4), 0);
    CHECK(!animals_kept(z) && animals_feed(z, 0, B_WHEAT) && !animals_feed(z, 1, B_STONE) && animals_feed(z, 1, B_WHEAT) &&
          animals_kept(z) == 2, "fed, they are yours");
    const unsigned was = g.changes;
    int f = 0;
    for (; f < 400 && animals_count(z) < 3; f++)
        calm(&g, none, 1);
    CHECK(animals_count(z) == 3 && z->a[2].baby_ms > 0 && z->a[2].kept && z->a[2].kind == A_COW && g.changes > was,
          "a calf after %d frames", f);
    int bits = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        bits += g.drops.d[i].alive ? g.drops.d[i].xp : 0;
    CHECK(bits + g.xp >= 1, "and some experience (%d)", bits + g.xp);
    CHECK(!animals_feed(z, 0, B_STONE) && animals_feed(z, 0, B_WHEAT) && !z->a[0].love_ms, "not again so soon");
    static RBox bx[ANIMALS_MAX * ANIMAL_BOXES];
    const int nb = animals_boxes(z, bx, ANIMALS_MAX * ANIMAL_BOXES);
    fix tall[4] = {0};
    for (int i = 0; i < nb; i++)
        if (bx[i].group <= 3 && !bx[i].glow && bx[i].y + bx[i].hy - py > tall[bx[i].group])
            tall[bx[i].group] = bx[i].y + bx[i].hy - py;
    CHECK(tall[3] < tall[1] * 3 / 4 && tall[3] > tall[1] / 3, "the calf is small (%d of %d)", tall[3], tall[1]);
    const int young = z->a[2].baby_ms;
    animals_feed(z, 2, B_WHEAT);
    CHECK(z->a[2].baby_ms < young, "fed, it grows sooner");

    /* saved, and there again; the wild ones not */
    animals_put(z, A_PIG, px, py, pz - FIX(5), 0);
    drops_reset(&g.drops, 4), drops_item(&g.drops, I_BREAD, 3, px, py, pz + FIX(9)), drops_xp(&g.drops, 9, px, py, pz + FIX(9));
    const int lying = drops_count(&g.drops);
    const long len = save_size(&g);
    uint8_t *buf = malloc((size_t)len);
    CHECK(save_write(&g, buf) == len && game_load(&b, buf, len) == 0, "saved and loaded");
    CHECK(animals_count(&b.animals) == 3 && animals_kept(&b.animals) == 3 && b.animals.a[2].baby_ms == z->a[2].baby_ms &&
          b.animals.a[0].x == z->a[0].x, "the three are back, the pig isn't");
    CHECK(drops_count(&b.drops) == lying && had_of(&b, I_BREAD) == 3, "and what lay on the ground (%d of %d)",
          drops_count(&b.drops), lying);
    free(buf);
    game_free(&b);
    /* left far behind they wait; no more than eight are yours */
    const fix at = z->a[0].x;
    for (int k = 0; k < 40; k++)
        animals_update(z, w, px + FIX(400), py, pz, 0, 50);
    CHECK(animals_kept(z) == 3 && z->a[0].x == at, "they wait for you (%d)", animals_kept(z));
    animals_leave(z, 3);
    CHECK(animals_count(z) == 3, "and when you wake or come back from the Netherglow");
    while (animals_kept(z) < KEPT_MOST) {
        const int i = animals_put(z, A_CHICKEN, px, py, pz + FIX(5), 0);
        CHECK(i >= 0 && animals_feed(z, i, I_SEEDS), "one more");
    }
    const int more = animals_put(z, A_CHICKEN, px, py, pz + FIX(5), 0);
    CHECK(more >= 0 && animals_feed(z, more, I_SEEDS) && !z->a[more].kept, "a ninth follows, but doesn't stay");

    /* a pen of fence with a door in it: ten minutes, and nobody is out, over or through */
    animals_reset(z, 21);
    const int cx = FLOOR(px), cz = FLOOR(pz) + 6, cy = FLOOR(py);
    for (int i = -3; i <= 3; i++)
        for (int k = -3; k <= 3; k++)
            if (i == -3 || i == 3 || k == -3 || k == 3)
                world_edit(w, cx + i, cy, cz + k, S_FENCE);
    world_edit(w, cx, cy, cz - 3, S_DOOR + SIDE_N), world_edit(w, cx, cy + 1, cz - 3, S_DOOR + SIDE_N + 4);
    world_edit(w, cx + 1, cy, cz + 1, S_SLAB);
    for (int k = 0; k < 5; k++) {
        const int i = animals_put(z, KIND[k % 4], FIX(cx + k % 3 - 1) + FIX_ONE / 2, py, FIX(cz + k / 3 - 1) + FIX_ONE / 2, 0);
        z->a[i].kept = 1;
    }
    int out = 0, on_slab = 0;
    for (int k = 0; k < 12000; k++) {
        z->spawn_ms = -100000;
        animals_update(z, w, px, py, pz, 0, 50);
        for (int i = 0; i < 5; i++) {
            const Animal *a = &z->a[i];
            const int x = FLOOR(a->x) - cx, y = FLOOR(a->z) - cz;
            out += x <= -3 || x >= 3 || y <= -3 || y >= 3 || (a->y != py && a->y != py + FIX_ONE / 2);
            on_slab += x == 1 && y == 1 && a->y == py + FIX_ONE / 2;
        }
    }
    CHECK(!out, "the pen holds them (%d times out)", out);
    CHECK(on_slab > 0, "they stand on a slab, not over it (%d)", on_slab);
    game_free(&g);
}

/* Hunger, eating, armour, the furnace, beds, torches, fields and trees. */
static void test_survival_more(void)
{
    static Game g, b;
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to live in");
    World *w = &g.world;
    const Input none = {0};
    Input use = {0}, go = {0};
    use.place_held = use.ok = 1;
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    const fix px = g.player.x, py = g.player.y, pz = g.player.z;
    const int bx = FLOOR(px), by = FLOOR(py), bz = FLOOR(pz);

    /* standing about costs nothing; running a point every 40 blocks */
    hold(&g, 0, 0);
    CHECK(g.food == FOOD_MAX, "you start fed");
    int spent[2];
    for (int k = 0; k < 2; k++) {
        g.food = FOOD_MAX, g.sated = g.tired = g.tired_rest = 0;
        for (int i = 0; i < 6000; i++) {        /* five minutes */
            if (k && i % 100 == 0) {
                player_place(&g.player, w, px, py, pz - FIX(8));
                go = none, go.move_z = 1, g.player.running = 1;
            }
            calm(&g, k && i % 100 < 50 ? go : none, 1);
            g.health = HEALTH_MAX;
        }
        spent[k] = (FOOD_MAX - g.food) * TIRED_POINT + g.tired;
    }
    CHECK(spent[0] < 100 && spent[1] >= 14000, "five minutes: standing %d, running half of it %d (a point is %d)",
          spent[0], spent[1], TIRED_POINT);
    player_place(&g.player, w, px, py, pz);
    /* hungry: no health back, no running, and at nothing it hurts, but never the last half heart */
    g.food = 10, g.sated = 0, g.health = 8;
    calm(&g, none, 600);
    CHECK(g.health == 8, "hungry, you don't heal: %d", g.health);
    g.food = 20, g.sated = SATED_MAX;
    calm(&g, none, 300);
    CHECK(g.health > 10 && g.sated < SATED_MAX, "fed, you do: %d", g.health);
    g.food = 0, g.sated = 0, g.health = 4;
    calm(&g, none, 1200);
    CHECK(g.health == 1 && !g.knocked_out, "starving leaves half a heart: %d", g.health);
    fix far[2];
    for (int k = 0; k < 2; k++) {
        g.food = k ? 20 : 3;
        player_place(&g.player, w, px, py, pz - FIX(8));
        go = none, go.move_z = 1, g.player.running = 1;
        calm(&g, go, 40);
        far[k] = g.player.z - (pz - FIX(8));
    }
    CHECK(far[1] > far[0] * 5 / 4, "too hungry to run: %d and %d blocks", FLOOR(far[0]), FLOOR(far[1]));

    /* eating: held, not at a tap; none when full */
    player_place(&g.player, w, px, py, pz), g.player.pitch = DEG(60);
    hold(&g, I_COOKED_BEEF, 3);
    g.food = 5, g.sated = 0;
    calm(&g, use, 5), calm(&g, none, 1);
    CHECK(g.food == 5 && g.inv[0].count == 3, "a tap eats nothing");
    calm(&g, use, EAT_MS / 50 + 1);
    CHECK(g.food == 13 && g.inv[0].count == 2 && g.sated > 0, "held, it is eaten: food %d", g.food);
    calm(&g, use, 2 * EAT_MS / 50 + 10), calm(&g, none, 1);
    CHECK(g.food == FOOD_MAX && g.inv[0].count == 1, "until you are full: %d left", g.inv[0].count);

    /* armour: on with Enter, and it takes its part of the blows */
    hold(&g, I_ARMOUR + 13, 1);
    calm(&g, use, 1), calm(&g, none, 1);
    CHECK(g.worn[1].item == I_ARMOUR + 13 && !g.inv[0].count, "a coat put on");
    int lost[2];
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < ARMOUR_SLOTS; i++)
            g.worn[i].item = k ? I_ARMOUR + 8 + i : 0, g.worn[i].count = k, g.worn[i].wear = 0;
        lost[k] = 0, g.hurt_rest = 0;
        for (int i = 0; i < 25; i++) {
            foe_yard(&g, B_GRASS, 0);
            foes_put(&g.foes, F_ZOMBIE, px, py, pz + FIX_FRAC(13, 10), DEG(180));
            for (int f = 0; f < 60 && g.health == HEALTH_MAX && g.foes.f[0].mood != M_REST; f++)
                g.foes.spawn_ms = -100000, game_update(&g, &none, 40);
            lost[k] += HEALTH_MAX - g.health;
        }
    }
    CHECK(lost[0] > 30 && lost[1] < lost[0] / 2 && lost[1] > lost[0] / 6, "25 blows take %d points bare, %d in iron", lost[0], lost[1]);
    CHECK(g.worn[0].wear >= 15 && g.worn[0].wear <= 30, "and the iron wears: %d", g.worn[0].wear);
    memset(g.worn, 0, sizeof g.worn);

    /* a furnace: opened, filled with times, it cooks alone; taken away it leaves its things */
    foe_yard(&g, B_GRASS, 0), g.day_ms = DAY_MS / 4;
    world_edit(w, bx, by, bz + 2, B_FURNACE);
    g.player.pitch = -DEG(35), hold(&g, I_RAW_IRON, 3);
    g.inv[1].item = I_COAL, g.inv[1].count = 2;
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(g.bag_open && g.oven == 0 && g.furnaces.n == 1, "the furnace is open");
    Input many = {0}, esc = {0};
    many.block_delta = 1, esc.back = 1;
    g.bag_cur = BAG_AT_SLOTS + 27, calm(&g, many, 1), g.bag_cur = BAG_AT_SLOTS + 28, calm(&g, many, 1);
    const Furnace *o = &g.furnaces.all[0];
    CHECK(o->s[OVEN_IN].count == 3 && o->s[OVEN_FUEL].count + (o->burn_ms > 0) == 2 && !g.inv[0].count, "ore and coal are in");
    static uint16_t fb[SCREEN_W * SCREEN_H];
    game_draw(&g, fb, 1);
    calm(&g, esc, 1);
    CHECK(!g.bag_open && g.oven == -1, "closed");
    const unsigned stir = g.stir;
    calm(&g, none, 3);
    CHECK(world_get(w, bx, by, bz + 2) == B_FURNACE_LIT && g.stir > stir - (stir > 0), "it burns");
    calm(&g, none, 3 * COOK_MS / 50 + 5);
    o = &g.furnaces.all[0];
    CHECK(o->s[OVEN_OUT].item == I_IRON && o->s[OVEN_OUT].count == 3 && !o->s[OVEN_IN].count, "three iron: %d", o->s[OVEN_OUT].count);
    calm(&g, none, 80000 / 50);
    CHECK(world_get(w, bx, by, bz + 2) == B_FURNACE && g.furnaces.all[0].s[OVEN_FUEL].count == 1, "out again, and no coal wasted");
    /* saved with all of it */
    g.xp = 321, g.food = 14, g.has_bed = 1, g.bed_x = bx, g.bed_y = by, g.bed_z = bz + 5;
    g.worn[0].item = I_ARMOUR, g.worn[0].count = 1, g.worn[0].wear = 7, g.worn[0].enchant = ENCHANT(E_WARDING, 2);
    g.inv[2].item = I_BOW, g.inv[2].count = 1, g.inv[2].wear = 99;
    const long len = save_size(&g);
    uint8_t *buf = malloc((size_t)len);
    CHECK(save_write(&g, buf) == len && game_load(&b, buf, len) == 0, "saved and loaded");
    CHECK(b.furnaces.n == 1 && !memcmp(b.furnaces.all, g.furnaces.all, sizeof *b.furnaces.all), "the furnace and what is in it");
    CHECK(!memcmp(b.worn, g.worn, sizeof b.worn) && !memcmp(b.inv, g.inv, sizeof b.inv) && b.xp == 321 && b.food == 14 &&
          b.has_bed && b.bed_z == bz + 5, "what you wear, its wear and rune, experience, food and bed");
    game_free(&b);
    free(buf);
    g.has_bed = 0, memset(g.worn, 0, sizeof g.worn);
    hold(&g, I_WOOD_PICK, 1), drops_reset(&g.drops, 1);
    Input dig = {0};
    dig.break_held = 1;
    for (int k = 0; k < 200 && world_get(w, bx, by, bz + 2) == B_FURNACE; k++)
        calm(&g, dig, 1);
    CHECK(!g.furnaces.n && had_of(&g, I_IRON) == 3 && had_of(&g, I_COAL) == 1 && had_of(&g, B_FURNACE) == 1, "broken: it all lies there");

    /* a tool wears out in the end, and with LASTING much later */
    for (int k = 0; k < 2; k++) {
        Slot s = {.item = I_WOOD_PICK, .count = 1, .enchant = k ? ENCHANT(E_LASTING, 3) : 0};
        int uses = 0;
        while (s.count && uses < 10000)
            slot_wear(&s, 1, (uint32_t)uses * 2654435761u >> 7), uses++;
        CHECK(k ? uses > 150 && uses < 400 : uses == item_life(I_WOOD_PICK), "a wood pick lasts %d", uses);
    }

    /* a bed: two cells, a place to wake, and the night slept through */
    foe_yard(&g, B_GRASS, 0), g.day_ms = DAY_MS / 4, drops_reset(&g.drops, 1);
    g.player.pitch = -DEG(35), hold(&g, I_BED, 1);
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(shape_bed(world_get(w, bx, by, bz + 2)) && shape_bed(world_get(w, bx, by, bz + 3)) && !g.inv[0].count, "a bed put down");
    calm(&g, use, 1), calm(&g, none, 1);
    CHECK(g.has_bed && !g.sleep_ms, "by day it is only where you will wake");
    g.day_ms = NIGHT_AT + 1000;
    calm(&g, none, 1);
    foes_put(&g.foes, F_ZOMBIE, px + FIX(5), py, pz, 0);
    calm(&g, use, 1), calm(&g, none, 1);
    CHECK(!g.sleep_ms, "not with a monster near: %s", g.note);
    foes_reset(&g.foes, 3);
    calm(&g, use, 1);
    CHECK(g.sleep_ms > 0, "asleep");
    game_draw(&g, fb, 1);
    calm(&g, none, SLEEP_MS / 50 + 2);
    CHECK(!g.sleep_ms && g.day_ms < 2000 && !g.animals.night, "and it is morning (%u)", (unsigned)g.day_ms);
    player_place(&g.player, w, px + FIX(9), py, pz);
    g.health = 1, g.knocked_out = 1;
    game_wake(&g);
    CHECK(!g.knocked_out && g.has_bed && abs(g.player.x - FIX(bx)) < FIX(4) && abs(g.player.z - FIX(bz + 2)) < FIX(4),
          "you wake by the bed (%d, %d)", FLOOR(g.player.x) - bx, FLOOR(g.player.z) - bz);
    world_edit(w, bx, by, bz + 2, B_AIR), world_edit(w, bx, by, bz + 3, B_AIR);
    g.knocked_out = 1;
    game_wake(&g);
    CHECK(!g.has_bed && abs(g.player.x - g.spawn_x) < FIX(2), "the bed gone: at the start");

    /* torches: on the ground, on a wall, gone with the wall; and no monster comes in near one */
    foe_yard(&g, B_GRASS, 0), g.day_ms = DAY_MS / 4, drops_reset(&g.drops, 1);
    hold(&g, I_TORCH, 9);
    g.player.pitch = -DEG(35);
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == S_TORCH && g.inv[0].count == 8, "a torch on the ground");
    CHECK(world_lit_near(w, bx + 11, by, bz, LAMP_NEAR) && !world_lit_near(w, bx + 12, by, bz, LAMP_NEAR), "it keeps monsters off");
    world_edit(w, bx, by, bz + 2, B_AIR);
    world_edit(w, bx, by + 1, bz + 2, B_STONE);
    g.player.pitch = 0;
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by + 1, bz + 1) == S_TORCH + 1 + SIDE_S, "one on the wall (%d)", world_get(w, bx, by + 1, bz + 1));
    world_edit(w, bx, by + 1, bz + 3, B_STONE);
    player_place(&g.player, w, px + FIX(3), py, pz + FIX(2)), g.player.yaw = DEG(270);
    hold(&g, I_IRON_PICK, 1);
    for (int k = 0; k < 40 && world_get(w, bx, by + 1, bz + 2) == B_STONE; k++)
        calm(&g, dig, 1);
    CHECK(world_get(w, bx, by + 1, bz + 1) == B_AIR && had_of(&g, I_TORCH) == 1, "the wall gone, it falls");
    g.player.yaw = 0;

    /* slabs: low, high, and two make a whole block; stairs rise the way you look */
    foe_yard(&g, B_GRASS, 0), drops_reset(&g.drops, 1);
    hold(&g, I_COBBLE_SLAB, 9);
    g.player.pitch = -DEG(35);
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == S_SLAB + MAT_COBBLE, "a low slab");
    calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == B_COBBLE && g.inv[0].count == 7, "two make a block (%d, %d left)",
          world_get(w, bx, by, bz + 2), g.inv[0].count);
    world_edit(w, bx, by, bz + 2, B_AIR);
    hold(&g, I_STAIRS, 9);
    calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == S_STAIRS + SIDE_S, "stairs, high on the far side");

    /* a field: tilled, wet by the water, sown, grown, reaped; jumped on by a block it is dirt */
    foe_yard(&g, B_GRASS, 0), drops_reset(&g.drops, 1);
    world_edit(w, bx + 2, by - 1, bz + 2, B_WATER);
    hold(&g, I_IRON_HOE, 1), g.player.pitch = -DEG(35);
    calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by - 1, bz + 2) == B_WET_SOIL && g.inv[0].wear == 1, "tilled, and wet");
    hold(&g, I_SEEDS, 5);
    calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == S_WHEAT && g.inv[0].count == 4, "sown");
    long s = 0;
    for (; s < 9000 && world_get(w, bx, by, bz + 2) != B_WHEAT; s++)
        growth_update(&g.growth, w, bx, bz, 0, 1000);
    CHECK(s > 120 && s < 6000, "ripe after %ld s", s);
    calm(&g, none, 1);
    for (int k = 0; k < 40 && world_get(w, bx, by, bz + 2) == B_WHEAT; k++)
        calm(&g, dig, 1);
    CHECK(had_of(&g, B_WHEAT) == 1 && had_of(&g, I_SEEDS) >= 5, "reaped: %d wheat, %d seeds", had_of(&g, B_WHEAT), had_of(&g, I_SEEDS));
    hold(&g, B_STONE, 5);
    calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == B_STONE && world_get(w, bx, by - 1, bz + 2) == B_DIRT, "under a block it is dirt again");
    /* seeds on grass: no */
    foe_yard(&g, B_GRASS, 0);
    hold(&g, I_SEEDS, 5), g.player.pitch = -DEG(35);
    calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == B_AIR && g.inv[0].count == 5, "not on grass: %s", g.note);

    /* every sapling becomes its tree; none through a roof */
    for (int k = 0; k < SAPLINGS; k++) {
        foe_yard(&g, B_GRASS, 0);
        hold(&g, k < SAP_BLOSSOM ? I_SAPLING + k : I_BLOSSOM_SAPLING + k - SAP_BLOSSOM, 1), g.player.pitch = -DEG(35);
        calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
        CHECK(world_get(w, bx, by, bz + 2) == S_SAPLING + k, "sapling %d planted", k);
        world_edit(w, bx, by + 3, bz + 2, B_STONE);
        CHECK(!growth_tree(w, bx, by, bz + 2, k, 77), "not through stone");
        world_edit(w, bx, by + 3, bz + 2, B_AIR);
        long t = 0;
        for (; t < 20000 && world_get(w, bx, by, bz + 2) == S_SAPLING + k; t++)
            growth_update(&g.growth, w, bx, bz, 0, 1000);
        int logs = 0, leaves = 0;
        for (int y = by; y < WORLD_H; y++)
            for (int x = -3; x <= 3; x++)
                for (int zz = -3; zz <= 3; zz++) {
                    const Block q = world_get(w, bx + x, y, bz + 2 + zz);
                    logs += q == B_LOG || q == B_PALE_LOG || q == B_SAVANNA_LOG || q == B_RAIN_LOG || q == B_DARK_LOG;
                    leaves += item_drop(q, 0, 0, 0) != q && block_plant(q);
                }
        CHECK(logs >= 3 && leaves >= 8, "a tree after %ld s: %d logs, %d leaves", t, logs, leaves);
    }
    game_free(&g);
}

/* Rain and snow: they come and go, are saved, stay out of houses, and cost nothing when dry. */
static void test_weather(void)
{
    static Game g, b;
    static uint16_t dry[SCREEN_W * SCREEN_H], wet[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for the weather");
    World *w = &g.world;
    /* how often, over 100 hours: some of the time, never for ever */
    Weather z = {0};
    int raining = 0, left = WEATHER_FIRST_MS, turns = 0, longest = 0, run = 0, out = 0, wrong = 0;
    long wet_s = 0;
    uint32_t r = 1;
    for (int s = 0; s < 360000; s++) {
        const int was = raining;
        r = r * 1664525u + 1013904223u;
        weather_update(&z, w, &raining, &left, r >> 3, 0, 0, 1000);
        run = was == raining ? run + 1 : 0, longest = run > longest ? run : longest, turns += was != raining;
        wet_s += raining;
        out += !(left > 0 && left <= WEATHER_MAX_MS && z.level >= 0 && z.level <= 256);
    }
    CHECK(!out, "in bounds");
    CHECK(wet_s > 360000 / 10 && wet_s < 360000 / 4 && turns > 80 && longest <= WEATHER_MAX_MS / 1000,
          "it rains %ld%% of the time, %d turns, the longest %d s", wet_s / 3600, turns, longest);
    /* every land has its own */
    int seen[3] = {0};
    for (int i = 0; i < 4000; i++) {
        const int x = (i % 64 - 32) * 90, zz = (i / 64 - 32) * 90, region = worldgen_region(w->seed, x, zz);
        Weather q = {0};
        int on = 1, l = 60000;
        weather_update(&q, w, &on, &l, 5, x, zz, 1000);
        seen[q.kind]++;
        wrong += (q.kind == FALLS_SNOW) != (region == REGION_COLD || region == REGION_SPIRES || region == REGION_HIGHLANDS);
        wrong += (q.kind == FALLS_NOTHING) != (region == REGION_DRY || region == REGION_CANYON);
    }
    CHECK(!wrong, "snow where it is cold, nothing in the desert (%d wrong)", wrong);
    CHECK(seen[0] && seen[1] && seen[2], "all three are found: %d %d %d", seen[0], seen[1], seen[2]);

    /* drawn under the open sky, all over the picture; the light greyer */
    foe_yard(&g, B_GRASS, 0);
    g.clock_off = 1;
    game_draw_plain(&g, dry, 2);
    CHECK(!weather_draw(&g.weather, wet, w, &(Camera){.x = 0}, 256), "dry: nothing is drawn");
    int count[3];
    for (int kind = FALLS_RAIN; kind <= FALLS_SNOW; kind++) {
        g.weather.level = 256, g.weather.kind = kind;
        Camera c;
        game_view_camera(&g, &c);
        memset(wet, 0, sizeof wet);
        count[kind] = weather_draw(&g.weather, wet, w, &c, 256);
        int left_px = 0, right_px = 0, low = 0;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            if (wet[i])
                left_px += i % SCREEN_W < SCREEN_W / 2, right_px += i % SCREEN_W >= SCREEN_W / 2, low += i >= SCREEN_W * SCREEN_H / 2;
        CHECK(count[kind] > 40 && left_px > 50 && right_px > 50 && low > 20, "%d drops, %d and %d pixels, %d low", count[kind], left_px,
              right_px, low);
        CHECK(weather_shows(&g.weather, w, c.x, c.y, c.z), "they can be seen");
        /* they move */
        static uint16_t next[SCREEN_W * SCREEN_H];
        memset(next, 0, sizeof next);
        g.weather.ms += 100;
        weather_draw(&g.weather, next, w, &c, 256);
        CHECK(memcmp(next, wet, sizeof wet), "they fall");
    }
    /* any place, any way you look: nothing written outside, nothing stuck */
    for (int i = 0; i < 400; i++) {
        Camera c = {.x = g.player.x + FIX(i % 11 - 5) + i * 977, .y = g.player.y + FIX_ONE + i * 1777, .z = g.player.z + FIX(i % 7 - 3) - i * 491,
                    .yaw = (DEG(37) * i) & ANGLE_MASK, .pitch = DEG(i % 179 - 89)};
        g.weather.ms = i * 7919;
        weather_draw(&g.weather, wet, w, &c, 256);
    }
    /* a roof over the yard and walls round it: none inside, none to be seen */
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z);
    for (int dx = -12; dx <= 12; dx++)
        for (int dz = -12; dz <= 12; dz++)
            world_edit(w, px + dx, 45, pz + dz, B_PLANKS);
    Camera c;
    game_view_camera(&g, &c);
    memset(wet, 0, sizeof wet);
    CHECK(weather_draw(&g.weather, wet, w, &c, 256) == 0 && !weather_shows(&g.weather, w, c.x, c.y, c.z), "dry in the house");
    /* standing still outside, the picture is drawn again only while something falls */
    foe_yard(&g, B_GRASS, 0);
    game_draw(&g, wet, 2);
    const uint32_t key = game_picture_key(&g, 2);
    g.weather.ms += 70;
    CHECK(game_picture_key(&g, 2) != key, "falling: a new picture");
    g.weather.level = 0;
    const uint32_t still = game_picture_key(&g, 2);
    g.weather.ms += 70;
    CHECK(game_picture_key(&g, 2) == still, "dry: the same one");
    /* saved while it rains */
    g.raining = 1, g.weather_ms = 77777;
    const long len = save_size(&g);
    uint8_t *buf = malloc((size_t)len);
    CHECK(save_write(&g, buf) == len && game_load(&b, buf, len) == 0 && b.raining == 1 && b.weather_ms == 77777 && b.weather.level == 256,
          "loaded in the rain");
    free(buf);
    /* none in the Netherglow */
    b.clock_off = 0;
    game_travel(&b);
    const Input none = {0};
    game_update(&b, &none, 50);
    CHECK(b.world.realm == REALM_HOLLOW && !b.weather.level, "no weather in the Netherglow");
    render_set_storm(0);
    game_free(&b);
    game_free(&g);
}

/* The bow and the runes. */
static void test_bow_and_runes(void)
{
    static Game g;
    static uint16_t fb[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to shoot in");
    World *w = &g.world;
    Foes *z = &g.foes;
    const Input none = {0};
    Input use = {0};
    use.place_held = use.ok = 1;
    foe_yard(&g, B_GRASS, 0);
    const fix px = g.player.x, py = g.player.y, pz = g.player.z;
    /* no arrows, a tap, half a draw and a whole one */
    hold(&g, I_BOW, 1);
    calm(&g, none, 1), calm(&g, use, 10), calm(&g, none, 1);
    CHECK(!arrows_count(&g.arrows) && !g.inv[0].wear, "no arrows: %s", g.note);
    g.inv[3].item = I_ARROW, g.inv[3].count = 9;
    calm(&g, use, 2), calm(&g, none, 1);
    CHECK(!arrows_count(&g.arrows) && g.inv[3].count == 9, "a tap doesn't shoot");
    int points[2];
    for (int k = 0; k < 2; k++) {
        calm(&g, use, k ? DRAW_MS / 50 + 4 : DRAW_MS / 100);
        CHECK(g.draw_ms && g.player.slowed && g.hand.draw, "drawn: %d ms", g.draw_ms);
        game_draw(&g, fb, 2);
        calm(&g, none, 1);
        CHECK(arrows_count(&g.arrows) == 1 && g.inv[3].count == 8 - k && g.inv[0].wear == k + 1, "one is off");
        points[k] = g.arrows.a[0].points;
        calm(&g, none, 90);
        CHECK(!arrows_count(&g.arrows), "and down");
    }
    CHECK(points[0] < points[1] && points[1] == 9, "a whole draw hits harder: %d and %d", points[0], points[1]);
    CHECK(had_of(&g, I_ARROW) == 9, "what hit the wall can be picked up: %d", had_of(&g, I_ARROW));
    /* at a zombie across the yard: three of them (aimed at by hand) */
    int shots = 0;
    foes_put(z, F_ZOMBIE, px, py, pz + FIX(10), DEG(180));
    while (z->f[0].alive && !z->f[0].dying_ms && shots < 8) {
        z->f[0].x = px, z->f[0].z = pz + FIX(10), z->f[0].y = py, z->f[0].air = 0;
        player_place(&g.player, w, px, py, pz);
        g.player.yaw = 0, g.player.pitch = DEG(1);
        g.health = HEALTH_MAX;
        arrows_shoot(&g.arrows, px, py + P_EYE, pz, 0, DEG(2), 256, 9, 0), shots++;
        calm(&g, none, 14);
    }
    CHECK(shots == 3, "a zombie falls to %d arrows", shots);
    CHECK(g.foe_kind == F_ZOMBIE, "its bar was shown");
    /* and at a cow, but folk only run */
    animals_put(&g.animals, A_COW, px, py, pz + FIX(6), 0);
    animals_put(&g.animals, A_FOLK, px + FIX(2), py, pz + FIX(6), 0);
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 4 && !g.animals.a[k].dying_ms && g.animals.a[k].alive; i++) {
            const Animal *a = &g.animals.a[k];
            arrows_shoot(&g.arrows, a->x, a->y + FIX_FRAC(3, 4), a->z - FIX(2), 0, 0, 256, 9, 0);
            calm(&g, none, 4);
        }
    }
    CHECK((!g.animals.a[0].alive || g.animals.a[0].dying_ms) && g.animals.a[1].alive && !g.animals.a[1].dying_ms, "a cow falls, folk don't");
    /* every way there is: none stays for ever, none is written outside */
    for (int i = 0; i < 300; i++) {
        arrows_shoot(&g.arrows, px, py + P_EYE, pz, (DEG(37) * i) & ANGLE_MASK, DEG(i % 170 - 85), 50 + i % 200, 1, 0);
        calm(&g, none, 1);
    }
    calm(&g, none, 100);
    CHECK(!arrows_count(&g.arrows), "all down again");

    /* ---- the horn and the crown: from an older bag; the one calls nobody, the other is worn, and lasts ---- */
    foe_yard(&g, B_GRASS, 0), drops_reset(&g.drops, 1);
    hold(&g, I_HORN, 1);
    w->realm = REALM_HOLLOW;                /* (the yard will do for it) */
    calm(&g, use, 1), calm(&g, none, 1);
    CHECK(!foes_count(z) && g.inv[0].count == 1, "nobody comes: %s", g.note);
    w->realm = REALM_SURFACE;
    hold(&g, I_CROWN, 1);
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(g.worn[0].item == I_CROWN && item_armour(I_CROWN) == 4 && !item_life(I_CROWN), "you wear it");

    /* ---- runes ---- */
    foe_yard(&g, B_GRASS, 0);
    const int bx = FLOOR(px), by = FLOOR(py), bz = FLOOR(pz);
    world_edit(w, bx, by, bz + 2, B_RUNE_TABLE);
    hold(&g, I_IRON_SWORD, 1);
    g.inv[2].item = I_CRYSTAL, g.inv[2].count = 9;
    g.xp = 0, g.player.pitch = -DEG(35);
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(g.bag_open && g.runes, "the table is open");
    Input ok = {0}, down = {0}, esc = {0};
    ok.ok = 1, down.nav_y = 1, esc.back = 1;
    calm(&g, ok, 1);
    CHECK(!g.inv[0].enchant, "not without experience: %s", g.note);
    g.xp = xp_for(12);
    const Rune r = bag_rune(&g, I_IRON_SWORD, 1);
    CHECK(r.enchant && enchant_valid(I_IRON_SWORD, r.enchant), "it offers %s", enchant_name(r.enchant));
    calm(&g, down, 1), calm(&g, ok, 1);
    int into, of;
    CHECK(g.inv[0].enchant == r.enchant && g.inv[2].count == 9 - r.crystals && xp_level(g.xp, &into, &of) == 12 - r.levels,
          "a rune: %d crystals left, level %d", g.inv[2].count, xp_level(g.xp, &into, &of));
    calm(&g, ok, 1);
    CHECK(g.inv[0].enchant == r.enchant && g.inv[2].count == 9 - r.crystals, "not a second one: %s", g.note);
    calm(&g, esc, 1);
    CHECK(!g.bag_open && !g.runes, "closed");
    /* bookshelves round it, with air between: up to level 30 */
    int top[2] = {0, 0};
    for (int full = 0; full < 2; full++) {
        for (int dx = -2; dx <= 2 && full; dx++)
            for (int dy = 0; dy < 2; dy++)
                if (dx != 2) {
                    world_edit(w, bx + dx, by + dy, bz + 4, B_BOOKSHELF);
                    world_edit(w, bx + (dx < 0 ? -2 : 2), by + dy, bz + 3 - dx * dx % 3, B_BOOKSHELF);
                }
        calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
        for (uint32_t s = 0; s < 50; s++) {
            g.rune_seed = s * 7919u + 3;
            const int from = bag_rune(&g, I_IRON_SWORD, 2).from;
            top[full] = from > top[full] ? from : top[full];
        }
        if (full)
            CHECK(g.shelves >= 10, "%d bookshelves count", g.shelves);
        calm(&g, esc, 1);
    }
    CHECK(top[0] <= 8 && top[1] >= 20 && top[1] <= 30, "the best rune asks for level %d without books, %d with", top[0], top[1]);
    /* a workbench: Enter opens the grid of 3 x 3, Tab the bag's own */
    foe_yard(&g, B_GRASS, 0);
    world_edit(w, bx, by, bz + 2, B_WORKBENCH), g.player.pitch = -DEG(35);
    calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(g.bag_open && g.bench, "the workbench is open");
    calm(&g, esc, 1);
    CHECK(!g.bag_open && !g.bench, "and closed");
    /* on your way down you strike half as hard again */
    int fell[2];
    for (int e = 0; e < 2; e++) {
        foe_yard(&g, B_GRASS, 0);
        hold(&g, I_IRON_SWORD, 1);
        g.player.pitch = -DEG(20), g.strike_ms = 0;
        foes_put(z, F_ZOMBIE, px, py, pz + FIX(2), DEG(180));
        Input hit = {0};
        hit.break_held = 1;
        calm(&g, none, 1);
        if (e)
            g.player.y += FIX_ONE / 2, g.player.vy = -FIX(2), g.player.on_ground = 0;
        calm(&g, hit, 1);
        fell[e] = 20 - z->f[0].hp;
    }
    CHECK(fell[0] == 6 && fell[1] == 9, "an iron sword: %d points, falling %d", fell[0], fell[1]);

    /* every rune that is offered fits, whatever you hold */
    int bad = 0, some = 0;
    for (int item = 1; item < I_END; item++)
        for (int s = 0; s < 40; s++)
            for (int q = 0; q < 3; q++) {
                g.rune_seed = (uint32_t)s * 7919u;
                const Rune e = bag_rune(&g, item, q);
                bad += item_valid(item) && e.enchant && !enchant_valid(item, e.enchant);
                some += e.enchant != 0;
            }
    CHECK(!bad && some > 1000, "%d offers, %d of them wrong", some, bad);
    /* what they do: a quicker pick is the wearer's; KEEN strikes harder, FORCE throws further */
    fix back[2];
    int hurt[2];
    for (int e = 0; e < 2; e++) {
        foe_yard(&g, B_GRASS, 0);
        hold(&g, I_IRON_SWORD, 1);
        g.player.pitch = -DEG(20), g.strike_ms = 0;
        g.inv[0].enchant = e ? ENCHANT(E_FORCE, 3) : 0;
        foes_put(z, F_ZOMBIE, px, py, pz + FIX(2), DEG(180));
        Input hit = {0};
        hit.break_held = 1;
        calm(&g, none, 1), calm(&g, hit, 1), calm(&g, none, 12);
        back[e] = z->f[0].z - pz;
        foe_yard(&g, B_GRASS, 0);
        g.player.pitch = -DEG(20), g.strike_ms = 0;
        g.inv[0].enchant = e ? ENCHANT(E_KEEN, 2) : 0;
        foes_put(z, F_ZOMBIE, px, py, pz + FIX(2), DEG(180));
        calm(&g, none, 1), calm(&g, hit, 1);
        hurt[e] = 20 - z->f[0].hp;
        calm(&g, none, 1);
    }
    /* SWIFT breaks stone sooner; armour with WARDING III takes more off a blow */
    int ms[2], took[2];
    for (int e = 0; e < 2; e++) {
        foe_yard(&g, B_GRASS, 0), g.day_ms = DAY_MS / 4;
        world_edit(w, bx, by, bz + 2, B_STONE);
        hold(&g, I_IRON_PICK, 1);
        g.inv[0].enchant = e ? ENCHANT(E_SWIFT, 3) : 0;
        g.player.pitch = -DEG(35);
        Input dig = {0};
        dig.break_held = 1;
        for (ms[e] = 0; ms[e] < 5000 && world_get(w, bx, by, bz + 2) == B_STONE; ms[e] += 20)
            game_update(&g, &dig, 20);
        for (int i = 0; i < ARMOUR_SLOTS; i++)
            g.worn[i] = (Slot){.item = (Item)(I_ARMOUR + 4 + i), .count = 1, .enchant = e ? ENCHANT(E_WARDING, 3) : 0};
        took[e] = 0;
        for (int i = 0; i < 20; i++) {
            foe_yard(&g, B_GRASS, 0), g.safe_ms = 0;
            foes_put(z, F_KNIGHT, px, py, pz + FIX_FRAC(13, 10), DEG(180));
            for (int f = 0; f < 60 && g.health == HEALTH_MAX && z->f[0].mood != M_REST; f++)
                z->spawn_ms = -100000, game_update(&g, &none, 40);
            took[e] += HEALTH_MAX - g.health;
        }
    }
    CHECK(ms[1] < ms[0] * 3 / 4, "SWIFT III: %d ms, not %d", ms[1], ms[0]);
    CHECK(took[1] < took[0] * 9 / 10, "WARDING III on all: %d points, not %d", took[1], took[0]);
    CHECK(back[1] > back[0] + FIX_ONE / 2 && hurt[1] == hurt[0] + 2, "FORCE: %d against %d sixteenths off; KEEN: %d against %d points",
          back[1] >> 12, back[0] >> 12, hurt[1], hurt[0]);
    game_free(&g);
}

/* Getting about: over slabs and stairs without a jump, up ladders, not over fences; and flying. */
static void test_steps_and_flying(void)
{
    static Game g;
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to walk in");
    World *w = &g.world;
    const Input none = {0};
    Input go = {0}, up = {0};
    go.move_z = 1, up.jump = 1;
    foe_yard(&g, B_GRASS, 0);
    const fix px = g.player.x, py = g.player.y, pz = g.player.z;
    const int bx = FLOOR(px), by = FLOOR(py), bz = FLOOR(pz);
    /* a slab, then stairs up to a whole block and one more, all walked */
    world_edit(w, bx, by, bz + 2, S_SLAB);
    world_edit(w, bx, by, bz + 3, S_STAIRS + SIDE_S);
    world_edit(w, bx, by, bz + 4, B_STONE), world_edit(w, bx, by + 1, bz + 4, S_STAIRS + SIDE_S);
    world_edit(w, bx, by, bz + 5, B_STONE), world_edit(w, bx, by + 1, bz + 5, B_STONE);
    fix high = 0, most = 0, last = py;
    for (int f = 0; f < 60 && g.player.z < FIX(bz + 5) + FIX_ONE / 2; f++) {
        calm(&g, go, 1);
        most = g.player.y - last > most ? g.player.y - last : most, last = g.player.y;
        high = g.player.y > high ? g.player.y : high;
    }
    CHECK(high == py + FIX(2), "walked up to %d/16", (high - py) >> 12);
    CHECK(most <= FIX_FRAC(9, 16), "in small steps (%d/16)", most >> 12);
    /* down again the same way */
    g.player.yaw = DEG(180);
    calm(&g, go, 70);
    CHECK(g.player.y == py && g.player.z < FIX(bz + 2) && g.health == HEALTH_MAX, "and down, unhurt");
    /* a fence: not walked over, and not jumped */
    foe_yard(&g, B_GRASS, 0);
    for (int dx = -12; dx <= 12; dx++)
        world_edit(w, bx + dx, by, bz + 3, S_FENCE);
    go.jump = 1;
    calm(&g, go, 100);
    CHECK(g.player.z < FIX(bz + 3) + FIX_FRAC(3, 16) && g.player.y < py + FIX_FRAC(3, 2), "a fence holds you too");
    go.jump = 0;
    /* a ladder five blocks up; holding on; down slowly */
    foe_yard(&g, B_GRASS, 0);
    for (int k = 0; k < 5; k++)
        world_edit(w, bx, by + k, bz + 3, B_STONE), world_edit(w, bx, by + k, bz + 2, S_LADDER + SIDE_S);
    int f = 0;
    for (; f < 200 && g.player.y < py + FIX(5); f++)
        calm(&g, go, 1);
    CHECK(f > 20 && f < 100, "up a ladder of five in %d ms", f * 50);
    foe_yard(&g, B_GRASS, 0);
    for (int k = 0; k < 7; k++)
        world_edit(w, bx, by + k, bz + 1, B_STONE), world_edit(w, bx, by + k, bz, S_LADDER + SIDE_S);
    player_place(&g.player, w, px, py + FIX(6), pz);
    g.health = HEALTH_MAX;
    calm(&g, none, 10);
    CHECK(g.player.y > py + FIX(3), "slowly down (%d/16 left)", (g.player.y - py) >> 12);
    calm(&g, none, 120);
    CHECK(g.player.y == py && g.health == HEALTH_MAX, "and unhurt");
    /* two quick jumps: nothing in survival, flying in creative; run goes down; on the ground it ends */
    foe_yard(&g, B_GRASS, 0);
    for (int m = 0; m < 2; m++) {
        g.mode = m ? MODE_CREATIVE : MODE_SURVIVAL;
        player_place(&g.player, w, px, py, pz);
        calm(&g, none, 2), calm(&g, up, 2), calm(&g, none, 2), calm(&g, up, 2), calm(&g, none, 1);
        CHECK(g.player.flying == m, "%s: flying %d", m ? "creative" : "survival", g.player.flying);
        calm(&g, up, 30);
        calm(&g, none, 20);
        const fix at = g.player.y;
        calm(&g, none, 40);
        CHECK(m ? g.player.y == at && at > py + FIX(4) : g.player.y < py + FIX(2), "it stays up there (%d/16)", (at - py) >> 12);
    }
    Input sink = {0};
    sink.sneak = 1;
    calm(&g, sink, 100);
    CHECK(g.player.y == py && !g.player.flying, "down again, and standing (%d/16)", (g.player.y - py) >> 12);
    /* sneaking: slowly, and never over an edge; letting go, you walk off it */
    {
        const int ex = FLOOR(g.player.x), ez = FLOOR(g.player.z), ey = 45;
        for (int dx = -4; dx <= 4; dx++)
            for (int dz = -4; dz <= 4; dz++)
                for (int y = ey - 6; y < ey + 4; y++)
                    world_edit(&g.world, ex + dx, y, ez + dz, y == ey - 1 && dx * dx < 4 && dz * dz < 4 ? B_STONE : B_AIR);
        g.player.can_fly = g.player.flying = 0;
        Input creep = {0}, still = {0};
        creep.sneak = 1;
        int fell = 0;
        fix fast = 0, low = P_EYE;
        for (int way = 0; way < 8; way++) {
            player_place(&g.player, &g.world, FIX(ex) + FIX_ONE / 2, FIX(ey), FIX(ez) + FIX_ONE / 2);
            g.player.yaw = DEG(45 * way + 7) & ANGLE_MASK;
            for (int f = 0; f < 10; f++)
                player_update(&g.player, &g.world, &still, 40);
            creep.move_z = 1, creep.move_x = way % 3 - 1;
            for (int f = 0; f < 200; f++) {
                player_update(&g.player, &g.world, &creep, 40);
                const fix v = g.player.vz > g.player.vx ? g.player.vz : g.player.vx;
                fast = v > fast ? v : fast, low = player_eye(&g.player) < low ? player_eye(&g.player) : low;
            }
            fell += g.player.y < FIX(ey) || !g.player.on_ground;
        }
        CHECK(!fell && fast < FIX_FRAC(14, 10) && low < P_EYE - FIX_ONE / 4, "sneaking: %d falls, %.2f blocks a second, eyes %.2f high",
              fell, fast / 65536.0, low / 65536.0);
        creep.sneak = 0;
        for (int f = 0; f < 60; f++)
            player_update(&g.player, &g.world, &creep, 40);
        CHECK(g.player.y < FIX(ey), "walking on, you fall");
    }
    game_free(&g);
}

/* ---- 2.0: wiring, kegs, buckets, portals ---------------------------------------------------- */
static void put_at(Game *g, int dx, int dy, int dz, int b)
{
    const int x = FLOOR(g->spawn_x) + dx, y = 40 + dy, z = FLOOR(g->spawn_z) + dz;
    world_edit(&g->world, x, y, z, (Block)b);
    spark_poke(&g->spark, x, y, z);
}
static int got_at(const Game *g, int dx, int dy, int dz)
{
    return world_get(&g->world, FLOOR(g->spawn_x) + dx, 40 + dy, FLOOR(g->spawn_z) + dz);
}
static void yard_again(Game *g)
{
    foe_yard(g, B_STONE, 0);
    spark_reset(&g->spark), falls_reset(&g->falls), water_reset(&g->water);
    g->day_ms = 0;
}
/* look at the middle of the block at (dx, dy, dz) of the yard */
static void look_at(Game *g, int dx, int dy, int dz)
{
    const fix ox = FIX(FLOOR(g->spawn_x) + dx) + FIX_ONE / 2 - g->player.x, oz = FIX(FLOOR(g->spawn_z) + dz) + FIX_ONE / 2 - g->player.z;
    const fix oy = FIX(40 + dy) + FIX_ONE / 2 - (g->player.y + player_eye(&g->player));
    int best = 0;
    fix most = INT32_MIN;
    for (int a = 0; a < ANGLE_STEPS; a += 4) {
        const fix v = fmul(fsin(a), ox) + fmul(fcos(a), oz);
        if (v > most)
            most = v, best = a;
    }
    g->player.yaw = best;
    const fix flat = fsqrt(fmul(ox, ox) + fmul(oz, oz));
    most = INT32_MIN;
    for (int a = -DEG(88); a <= DEG(88); a += 4) {
        const fix v = fmul(fcos(a), flat) + fmul(fsin(a), oy);
        if (v > most)
            most = v, best = a;
    }
    g->player.pitch = best;
}
static void press_ok(Game *g)
{
    Input in = {0};
    g->place_wait = 0;
    calm(g, in, 1);
    in.place_held = in.ok = 1;
    calm(g, in, 1);
}

static void test_sparks(void)
{
    static Game g;
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for wiring");
    const Input none = {0};
    /* fifteen blocks of wire, not sixteen; and all of it goes out */
    yard_again(&g);
    put_at(&g, -10, 0, 5, S_LEVER + 5);
    for (int i = 0; i < 17; i++)
        put_at(&g, -9 + i, 0, 5, S_WIRE);
    put_at(&g, 8, 0, 5, B_LAMP);
    calm(&g, none, 10);
    CHECK(got_at(&g, 5, 0, 5) == S_WIRE + 1 && got_at(&g, 6, 0, 5) == S_WIRE, "wire: 15 blocks lit, the 16th not (%d %d)",
          got_at(&g, 5, 0, 5), got_at(&g, 6, 0, 5));
    CHECK(got_at(&g, 8, 0, 5) == B_LAMP, "and not the lamp at its end");
    const unsigned still = g.stir;
    calm(&g, none, 40);
    CHECK(g.stir == still && !g.spark.dirty, "wiring at rest is left alone");
    put_at(&g, -10, 0, 5, S_LEVER);
    calm(&g, none, 10);
    int lit = 0;
    for (int i = 0; i < 17; i++)
        lit += got_at(&g, -9 + i, 0, 5) == S_WIRE + 1;
    CHECK(!lit, "the lever back: the wire is out (%d lit)", lit);

    /* a lamp at the wire's end; taking a piece out of it; up and down a step */
    yard_again(&g);
    put_at(&g, -5, 0, 5, S_LEVER + 5);
    put_at(&g, -4, 0, 5, S_WIRE), put_at(&g, -3, 0, 5, B_STONE), put_at(&g, -3, 1, 5, S_WIRE), put_at(&g, -2, 0, 5, S_WIRE);
    put_at(&g, -1, 0, 5, B_LAMP);
    calm(&g, none, 10);
    CHECK(got_at(&g, -3, 1, 5) == S_WIRE + 1 && got_at(&g, -2, 0, 5) == S_WIRE + 1 && got_at(&g, -1, 0, 5) == B_LAMP_LIT,
          "over a step to a lamp (%d %d %d)", got_at(&g, -3, 1, 5), got_at(&g, -2, 0, 5), got_at(&g, -1, 0, 5));
    put_at(&g, -2, 0, 5, B_AIR);
    calm(&g, none, 10);
    CHECK(got_at(&g, -1, 0, 5) == B_LAMP, "a piece of wire gone: the lamp is out");

    /* a torch says the opposite of its block; a repeater one way, and afresh */
    yard_again(&g);
    put_at(&g, 0, 0, 5, B_STONE), put_at(&g, 0, 1, 5, S_SPARK_TORCH), put_at(&g, 0, 2, 5, B_LAMP);
    calm(&g, none, 10);
    CHECK(got_at(&g, 0, 2, 5) == B_LAMP_LIT, "a spark torch lights the lamp over it");
    put_at(&g, -1, 0, 5, S_LEVER + 1 + SIDE_E + 5);        /* on the stone's side */
    calm(&g, none, 10);
    CHECK(got_at(&g, 0, 1, 5) == S_SPARK_TORCH + 5 && got_at(&g, 0, 2, 5) == B_LAMP, "its block has a spark: out (%d %d)",
          got_at(&g, 0, 1, 5), got_at(&g, 0, 2, 5));
    put_at(&g, -8, 0, 8, B_SPARK_BLOCK), put_at(&g, -7, 0, 8, S_REPEATER + SIDE_E), put_at(&g, -6, 0, 8, B_LAMP);
    put_at(&g, -8, 0, 9, S_REPEATER + SIDE_N), put_at(&g, -8, 0, 10, B_LAMP);
    calm(&g, none, 10);
    CHECK(got_at(&g, -6, 0, 8) == B_LAMP_LIT && got_at(&g, -8, 0, 10) == B_LAMP, "a repeater, one way only");
    /* a torch in its own loop blinks and doesn't hang the game */
    yard_again(&g);
    put_at(&g, 0, 0, 5, B_STONE), put_at(&g, 1, 0, 5, S_SPARK_TORCH + 1 + SIDE_W);
    put_at(&g, 2, 0, 5, S_WIRE), put_at(&g, 2, 0, 6, S_WIRE), put_at(&g, 2, 0, 7, S_WIRE);
    put_at(&g, 1, 0, 7, S_WIRE), put_at(&g, 0, 0, 7, S_WIRE), put_at(&g, 0, 0, 6, S_WIRE);
    int turns = 0, was = -1;
    for (int i = 0; i < 60; i++) {
        calm(&g, none, 1);
        turns += was >= 0 && got_at(&g, 1, 0, 5) != was;
        was = got_at(&g, 1, 0, 5);
    }
    CHECK(turns > 8, "a clock: %d turns in 3 seconds", turns);

    /* by hand: a button for a second, a door by its spark and by hand, a plate underfoot */
    yard_again(&g);
    put_at(&g, 0, 1, 3, B_STONE), put_at(&g, 0, 1, 2, S_BUTTON + SIDE_S), put_at(&g, 0, 1, 4, B_LAMP);
    hold(&g, 0, 0);
    look_at(&g, 0, 1, 2);
    press_ok(&g);
    CHECK(got_at(&g, 0, 1, 2) == S_BUTTON + SIDE_S + 4, "a button pressed (%d)", got_at(&g, 0, 1, 2));
    calm(&g, none, 6);
    CHECK(got_at(&g, 0, 1, 4) == B_LAMP_LIT, "through the stone to the lamp");
    calm(&g, none, 30);
    CHECK(got_at(&g, 0, 1, 2) == S_BUTTON + SIDE_S && got_at(&g, 0, 1, 4) == B_LAMP, "a second later it is up, and the lamp out");
    put_at(&g, 5, 0, 5, S_DOOR), put_at(&g, 5, 1, 5, S_DOOR + 4), put_at(&g, 4, 0, 5, S_LEVER);
    calm(&g, none, 6);
    CHECK(got_at(&g, 5, 0, 5) == S_DOOR, "a door without a spark stays shut");
    put_at(&g, 4, 0, 5, S_LEVER + 5);
    calm(&g, none, 6);
    CHECK(got_at(&g, 5, 0, 5) == door_swung(S_DOOR) && got_at(&g, 5, 1, 5) == door_swung(S_DOOR + 4), "with one it opens, both halves");
    put_at(&g, 4, 0, 5, S_LEVER);
    calm(&g, none, 6);
    CHECK(got_at(&g, 5, 0, 5) == S_DOOR, "and shuts again");
    put_at(&g, 0, 0, 0, S_PLATE), put_at(&g, 1, 0, 0, B_LAMP);
    calm(&g, none, 6);
    CHECK(got_at(&g, 0, 0, 0) == S_PLATE + 1 && got_at(&g, 1, 0, 0) == B_LAMP_LIT, "you on a plate");
    player_place(&g.player, &g.world, g.player.x, g.player.y, g.player.z - FIX(4));
    calm(&g, none, 40);
    CHECK(got_at(&g, 0, 0, 0) == S_PLATE && got_at(&g, 1, 0, 0) == B_LAMP, "and off it");

    /* pistons: twelve blocks and no more, never obsidian; a sticky one fetches it back */
    for (int many = 11; many <= 13; many++) {
        yard_again(&g);
        put_at(&g, -11, 0, 5, S_PISTON + SIDE_E);
        for (int i = 0; i < many; i++)
            put_at(&g, -10 + i, 0, 5, i ? B_STONE : B_DIRT);
        put_at(&g, -11, 0, 6, S_LEVER + 5);
        calm(&g, none, 10);
        const int out = got_at(&g, -10, 0, 5) == S_HEAD + SIDE_E;
        CHECK(out == (many <= 12) && got_at(&g, -10 + out, 0, 5) == B_DIRT && got_at(&g, -10 + many, 0, 5) == (out ? B_STONE : B_AIR),
              "a piston and %d blocks", many);
    }
    for (int sticky = 0; sticky < 2; sticky++) {
        yard_again(&g);
        put_at(&g, 0, 0, 5, S_PISTON + DIR_UP + 10 * sticky), put_at(&g, 0, 1, 5, B_DIRT), put_at(&g, 1, 0, 5, S_LEVER + 5);
        calm(&g, none, 10);
        CHECK(got_at(&g, 0, 1, 5) == S_HEAD + DIR_UP && got_at(&g, 0, 2, 5) == B_DIRT, "up (%d %d)", got_at(&g, 0, 1, 5), got_at(&g, 0, 2, 5));
        put_at(&g, 1, 0, 5, S_LEVER);
        calm(&g, none, 10);
        CHECK(got_at(&g, 0, sticky ? 1 : 2, 5) == B_DIRT && got_at(&g, 0, sticky ? 2 : 1, 5) == B_AIR, "%s back", sticky ? "with it" : "without it");
    }
    yard_again(&g);
    put_at(&g, 0, 0, 5, S_PISTON + SIDE_E), put_at(&g, 1, 0, 5, B_OBSIDIAN), put_at(&g, 0, 0, 6, S_LEVER + 5);
    calm(&g, none, 10);
    CHECK(got_at(&g, 0, 0, 5) == S_PISTON + SIDE_E && got_at(&g, 1, 0, 5) == B_OBSIDIAN, "obsidian doesn't move");
    /* you, moved along */
    yard_again(&g);
    put_at(&g, -1, 0, 0, S_PISTON + SIDE_E), put_at(&g, -1, 0, 1, S_LEVER + 5);
    const fix stood = g.player.x;
    calm(&g, none, 10);
    CHECK(got_at(&g, 0, 0, 0) == S_HEAD + SIDE_E && g.player.x > stood + FIX_ONE / 2, "it moves you (%.2f)", (g.player.x - stood) / 65536.0);

    /* a keg: four seconds, then a hole; its neighbour follows, obsidian stays, and it hurts */
    yard_again(&g);
    put_at(&g, 5, 0, 5, B_KEG), put_at(&g, 7, 0, 5, B_KEG), put_at(&g, 5, 0, 7, B_OBSIDIAN), put_at(&g, 5, 0, 4, S_LEVER + 5);
    calm(&g, none, 60);
    CHECK(g.falls.n == 1 && g.falls.f[FALLS_MAX - 1].b == B_KEG && got_at(&g, 7, 0, 5) == B_KEG, "three seconds: still there");
    calm(&g, none, 50);
    CHECK(got_at(&g, 5, 0, 5) == B_AIR && got_at(&g, 7, 0, 5) == B_AIR && got_at(&g, 5, -1, 5) == B_AIR && got_at(&g, 5, 0, 7) == B_OBSIDIAN,
          "both kegs gone, the ground too, not the obsidian");
    CHECK(g.health < HEALTH_MAX && g.health > 0, "at seven blocks it hurts a little (%d left)", g.health);

    /* buckets: water poured runs, and scooped up is gone with all that ran; lava and water */
    yard_again(&g);
    put_at(&g, 0, 0, 3, B_STONE);
    hold(&g, I_WATER_BUCKET, 1);
    look_at(&g, 0, 0, 3);
    press_ok(&g);
    CHECK(got_at(&g, 0, 0, 2) == B_WATER && g.inv[0].item == I_BUCKET, "poured out (%d, holding %s)", got_at(&g, 0, 0, 2), item_name(g.inv[0].item));
    calm(&g, none, 60);
    CHECK(got_at(&g, 2, 0, 2) == S_FLOW + 5, "and it runs (%d)", got_at(&g, 2, 0, 2));
    player_place(&g.player, &g.world, g.spawn_x, FIX(40), g.spawn_z);      /* (it took you along) */
    look_at(&g, 0, 0, 2);
    press_ok(&g);
    calm(&g, none, 100);
    CHECK(g.inv[0].item == I_WATER_BUCKET && got_at(&g, 0, 0, 2) == B_AIR && got_at(&g, 2, 0, 2) == B_AIR, "scooped up again, with what ran (%s, %d, %d)", item_name(g.inv[0].item), got_at(&g, 0, 0, 2), got_at(&g, 2, 0, 2));
    yard_again(&g);
    put_at(&g, 6, 0, 6, B_LAVA), put_at(&g, 7, 0, 6, B_WATER);
    water_poured(&g.water, &g.world, FLOOR(g.spawn_x) + 7, 40, FLOOR(g.spawn_z) + 6);
    CHECK(got_at(&g, 6, 0, 6) == B_OBSIDIAN, "water to lava: obsidian (%d)", got_at(&g, 6, 0, 6));
    put_at(&g, 7, 1, 6, B_LAVA);
    water_poured(&g.water, &g.world, FLOOR(g.spawn_x) + 7, 41, FLOOR(g.spawn_z) + 6);
    CHECK(got_at(&g, 7, 1, 6) == B_COBBLE, "lava to water: cobble (%d)", got_at(&g, 7, 1, 6));
    yard_again(&g);
    put_at(&g, 0, 0, 0, B_LAVA);
    calm(&g, none, 30);
    CHECK(g.health < HEALTH_MAX - 6 && g.burn_ms > 0, "lava burns (%d left)", g.health);
    put_at(&g, 0, 0, 0, B_WATER);
    calm(&g, none, 2);
    CHECK(!g.burn_ms, "water puts it out");

    /* a frame, lit; one with a piece missing isn't */
    for (int whole = 0; whole < 2; whole++) {
        yard_again(&g);
        for (int i = -1; i <= 2; i++)
            for (int k = 0; k < 5; k++)
                if (i < 0 || i > 1 || k == 0 || k == 4)
                    put_at(&g, i, k - 1, 2, !whole && i == 2 && k == 2 ? B_STONE : B_OBSIDIAN);
        hold(&g, I_LIGHTER, 1);
        look_at(&g, 0, -1, 2);
        press_ok(&g);
        CHECK((got_at(&g, 0, 0, 2) == S_PORTAL) == whole && (got_at(&g, 1, 2, 2) == S_PORTAL) == whole, "a portal in a %s frame (%d)",
              whole ? "whole" : "broken", got_at(&g, 0, 0, 2));
    }
    game_free(&g);
}

/* A texture pack: taken whole or not at all, by the names. */
static void test_texture_pack(void)
{
    static uint8_t file[PICS_HEAD + 5 * PIC_BYTES];
    static uint16_t tex[TEX_COUNT][256], spr[SPRITES][256], icon[ICON_PICTURES][256];
    memcpy(tex, TEX_PIXELS, sizeof tex), memcpy(spr, SPRITE_PIXELS, sizeof spr), memcpy(icon, ICON_PIXELS, sizeof icon);
    static const struct { uint8_t kind; const char *name; } P[5] = {{PIC_BLOCK, "STONE"}, {PIC_SPRITE, "TUFT"}, {PIC_ITEM, "BUCKET"},
                                                                   {PIC_ITEM, "DOOR"}, {PIC_BLOCK, "NO SUCH THING"}};
    memcpy(file, "TERRANE PICS 1\n", 16);
    file[16] = 5;
    for (int k = 0; k < 5; k++) {
        uint8_t *p = file + PICS_HEAD + k * PIC_BYTES;
        p[0] = P[k].kind, strcpy((char *)p + 1, P[k].name);
        for (int i = 0; i < 256; i++)
            p[32 + 2 * i] = (uint8_t)(i + k), p[33 + 2 * i] = (uint8_t)(i ^ 0x5A);
    }
    uint32_t h = 2166136261u;
    for (size_t i = PICS_HEAD; i < sizeof file; i++)
        h = (h ^ file[i]) * 16777619u;
    file[20] = (uint8_t)h, file[21] = (uint8_t)(h >> 8), file[22] = (uint8_t)(h >> 16), file[23] = (uint8_t)(h >> 24);
    int bad = 0;
    for (size_t at = 0; at < sizeof file; at += at < PICS_HEAD ? 1 : 97) {      /* a byte wrong anywhere */
        file[at] ^= 4;
        bad += textures_load(file, sizeof file) >= 0;
        file[at] ^= 4;
    }
    for (long len = 0; len < (long)sizeof file; len += 53)
        bad += textures_load(file, len) >= 0;
    CHECK(!bad && !memcmp(tex, TEX_PIXELS, sizeof tex) && !memcmp(spr, SPRITE_PIXELS, sizeof spr) && !memcmp(icon, ICON_PIXELS, sizeof icon),
          "a spoilt texture pack is left alone (%d taken)", bad);
    const int n = textures_load(file, sizeof file);
    CHECK(n == 4, "four of the five have a place (%d)", n);
    CHECK(TEX_PIXELS[TEX_STONE][7] == (7 | (7 ^ 0x5A) << 8) && SPRITE_PIXELS[SPR_TUFT][0] == (1 | 0x5A << 8) &&
          ICON_PIXELS[I_BUCKET - ITEM_FIRST][9] == (11 | (9 ^ 0x5A) << 8) && ICON_PIXELS[ICON_COUNT][0] == (3 | 0x5A << 8), "and are in it");
    CHECK(!memcmp(tex[TEX_DIRT], TEX_PIXELS[TEX_DIRT], 512), "nothing else changed");
    memcpy(TEX_PIXELS, tex, sizeof tex), memcpy(SPRITE_PIXELS, spr, sizeof spr), memcpy(ICON_PIXELS, icon, sizeof icon);
}

static uint32_t pack_sum(const uint8_t *p, long n)
{
    uint32_t h = 2166136261u;
    for (long i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}
static void pack32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }

/* A pack's creatures (textures.h): their boxes, pictures and holes; a file that is wrong anywhere
 * is left alone, and one that only looks right never reaches past its own bytes. */
static void test_pack_creatures(void)
{
    enum { FACES = 3, MODELS = 5, PARTS = 3, DOTS = 3 * (2 * 4 + 4), LEN = PICS_HEAD + 16 + FACES * FACE_BYTES + MODELS * MODEL_BYTES + PARTS * PART_BYTES + DOTS };
    static uint8_t file[LEN], bent[LEN];
    memcpy(file, "TERRANE PICS 2\n", 16);
    uint8_t *p = file + PICS_HEAD;
    pack32(p, FACES), pack32(p + 4, MODELS), pack32(p + 8, PARTS), pack32(p + 12, DOTS), p += 16;
    for (int i = 0; i < FACES; i++, p += FACE_BYTES) {          /* red with green on its right; blue; with a hole */
        p[0] = 2, p[1] = 1 + (i == 2), p[2] = 1, p[3] = 1, p[4] = 4, p[5] = i == 2, p[6] = 0x1F;
        pack32(p + 8, (uint32_t)i * 12);
    }
    static const char *const NAME[MODELS] = {"COW", "ZOMBIE", "WOLF/1", "NOBODY", "COW/99"};
    for (int i = 0; i < MODELS; i++, p += MODEL_BYTES)
        strcpy((char *)p, NAME[i]), p[32] = i == 1 ? 2 : 1, p[33] = 12, p[34] = 22, p[35] = (uint8_t)-3, pack32(p + 36, i == 1 ? 1 : 0);
    for (int i = 0; i < PARTS; i++, p += PART_BYTES) {
        p[2] = 0, p[3] = 1;                                         /* 256 up: a block over the feet */
        p[6] = p[8] = p[10] = 128, p[14] = 0, p[15] = i == 2 ? 2 : 0;
        for (int k = 0; k < 6; k++)
            p[16 + 2 * k] = (uint8_t)(i == 2 ? 2 : k == 5 ? 0 : 1);
        if (i == 2)
            p[16] = p[17] = 0xFF;
    }
    for (int i = 0; i < FACES; i++, p += 12) {
        static const uint16_t C[3][4] = {{0xF800, 0x07E0, 0, 0}, {0x001F, 0x001F, 0, 0}, {0, 0xFFE0, 0, 0}};
        for (int k = 0; k < 4; k++)
            p[2 * k] = (uint8_t)C[i][k], p[2 * k + 1] = (uint8_t)(C[i][k] >> 8);
        p[8] = 0, p[9] = 1, p[10] = i == 2 ? 1 : 0, p[11] = i == 2 ? 0 : 1;
    }
    pack32(file + 20, pack_sum(file + PICS_HEAD, LEN - PICS_HEAD));

    /* the game's own: everybody has a shape, joined up and within the room there is */
    for (int k = 0; k < A_KINDS + F_KINDS; k++)
        for (int look = 0; look < PIC_LOOKS; look++) {
            if (k < A_KINDS && ((animal_horse(k) && look >= (k == A_HORSE ? 21 : 1)) || (k == A_WADER && look >= 2)))
                continue;                   /* (what it wears, put over it) */
            const PicModel *o = k < A_KINDS ? pic_animal(k, look) : pic_foe(k - A_KINDS, look);
            int odd = !o || o->n < 1 || o->n > PIC_BOXES, shown = 0;
            for (int i = 0; !odd && i < o->n; i++)
                for (int s = 0; s < 6; s++) {
                    const int q = o->p[i].face[s];
                    odd |= q != PIC_NONE && (q >= OWN_FACE_COUNT || OWN_FACES[q].n > PIC_COLOURS), shown += q != PIC_NONE;
                }
            CHECK(!odd && shown >= 5, "%s has a shape of its own (look %d)", k < A_KINDS ? animal_name(k) : foe_name(k - A_KINDS), look);
        }
    const PicModel *const cow = pic_animal(A_COW, 0), *const wolf = pic_animal(A_WOLF, 0), *const pig = pic_animal(A_PIG, 0);
    int bad = 0;
    for (long at = 0; at < LEN; at++) {
        file[at] ^= 4;
        bad += textures_load(file, LEN) >= 0;
        file[at] ^= 4;
        bad += textures_load(file, at) >= 0;
    }
    CHECK(!bad && pic_animal(A_COW, 0) == cow, "a spoilt one is left alone (%d taken)", bad);
    CHECK(textures_load(file, LEN) == 3, "three of the five names are somebody's");
    const PicModel *m = pic_animal(A_COW, 0), *f = pic_foe(F_ZOMBIE, 0);
    CHECK(m != cow && m->n == 1 && m->hip == 12 && m->shoulder == 22 && m->neck == -3 && f->n == 2, "their boxes and joints");
    CHECK(pic_animal(A_COW, 7) == m && pic_animal(A_WOLF, 1) != pic_animal(A_WOLF, 0) && pic_animal(A_WOLF, 0) == wolf && pic_animal(A_PIG, 0) == pig,
          "looks, and the game's own for the others");

    /* on the screen: the front with its two colours, the back in blue; through holes to what is behind */
    static Game g;
    static uint16_t fb[SCREEN_W * SCREEN_H];
    CHECK(!game_init(&g, 5, MODE_CREATIVE), "world");
    g.hud_off = 1;
    const fix x = FIX(8) + FIX_ONE / 2, y = FIX(50), z = FIX(8) + FIX_ONE / 2;
    for (int i = -8; i <= 8; i++)
        for (int k = -8; k <= 8; k++)
            for (int h = 0; h < 8; h++)
                world_set(&g.world, 8 + i, 49 + h, 8 + k, h ? B_AIR : B_STONE);
    static RBox bx[FOES_BOXES + ANIMALS_MAX * ANIMAL_BOXES];
    int seen[3][4];
    for (int turn = 0; turn < 3; turn++) {
        animals_reset(&g.animals, 1), foes_reset(&g.foes, 1);
        int n;
        if (turn < 2)
            animals_put(&g.animals, A_COW, x, y, z, turn ? 0 : DEG(180)), n = animals_boxes(&g.animals, bx, ANIMALS_MAX * ANIMAL_BOXES);
        else
            foes_put(&g.foes, F_ZOMBIE, x, y, z, DEG(180)), n = foes_boxes(&g.foes, 1, bx, FOES_BOXES), bx[0].y -= FIX(20);
        CHECK(n == (turn < 2 ? 1 : 2) && bx[n - 1].pic && bx[n - 1].y == y + FIX_ONE && bx[n - 1].hx == FIX_ONE / 2, "boxes from the pack (%d)", n);
        const Camera c = {.x = x, .y = y + FIX_ONE, .z = z - FIX(3), .yaw = 0};
        render_set_boxes(bx, n), render_world(fb, &g.world, &c, 1, -1), render_set_boxes(0, 0);
        memset(seen[turn], 0, sizeof seen[turn]);
        for (int row = 80; row < 160; row++)
            for (int col = 120; col < 200; col++) {
                const uint16_t v = fb[row * SCREEN_W + col];
                const int r = v >> 11, gr = v >> 6 & 31, b = v & 31;
                seen[turn][0] += r > 8 && gr < 4 && b < 4, seen[turn][1] += gr > 8 && r < 4 && b < 4, seen[turn][2] += b > 8 && r < 4 && gr < 4,
                seen[turn][3] += r > 8 && gr > 8 && b < 4;
            }
    }
    CHECK(seen[0][0] > 1500 && seen[0][1] > 1500 && !seen[0][2], "its face, half and half (%d %d %d)", seen[0][0], seen[0][1], seen[0][2]);
    CHECK(!seen[1][0] && !seen[1][1] && seen[1][2] > 3000, "its back (%d %d %d)", seen[1][0], seen[1][1], seen[1][2]);
    CHECK(seen[2][3] > 2500 && seen[2][3] < 6200, "holes, and the far side's inside through them (%d)", seen[2][3]);

    /* any bytes at all, with a right check number: refused, or drawn within bounds */
    uint32_t rnd = 12345;
    int took = 0;
    for (int go = 0; go < 4000; go++) {
        memcpy(bent, file, LEN);
        for (int k = 0; k < 1 + go % 3; k++)
            rnd = rnd * 1664525u + 1013904223u, bent[PICS_HEAD + (rnd >> 8) % (LEN - PICS_HEAD)] = (uint8_t)(rnd >> 24);
        pack32(bent + 20, pack_sum(bent + PICS_HEAD, LEN - PICS_HEAD));
        if (textures_load(bent, LEN) < 0)
            continue;
        took++;
        animals_reset(&g.animals, 1), foes_reset(&g.foes, 1);
        animals_put(&g.animals, A_COW, x, y, z, DEG(go)), foes_put(&g.foes, F_ZOMBIE, x, y, z + FIX(2), DEG(go));
        int n = animals_boxes(&g.animals, bx, ANIMALS_MAX * ANIMAL_BOXES);
        n += foes_boxes(&g.foes, 99, bx + n, FOES_BOXES);
        if (go % 16 == 0) {
            const Camera c = {.x = x, .y = y + FIX_ONE, .z = z - FIX(2), .yaw = 0};
            render_set_boxes(bx, n), render_world(fb, &g.world, &c, 2, -1), render_set_boxes(0, 0);
        }
    }
    CHECK(took > 500, "some of them were taken (%d)", took);
    textures_drop_models();
    CHECK(pic_animal(A_COW, 0) == cow, "and gone again");
    game_free(&g);
}

/* The lush land (2026-12-27): each of its own buildings is there, whole, with its chests in reach
 * and filled; canes stand by water, tall grass has both its halves, snow layers lie on ground. */
static void test_lush_land(void)
{
    static World w;
    CHECK(world_alloc(&w) == 0, "a world for the lush land");
    const uint32_t seed = 20261218;
    worldgen_set_land(LAND_LUSH);
    long canes = 0, tall = 0, layers = 0, wild = 0, dry = 0, halves = 0, loose = 0;
    for (int kind = SITE_PYRAMID; kind < SITE_BURIED; kind++) {
        int seen = 0, at_x = 0, at_z = 0;
        for (int i = 0; i < 160 * 160 && seen < 3; i++) {
            const int rx = i % 160 - 80, rz = i / 160 - 80;
            int k, x, y, z;
            if (!worldgen_site(seed, rx, rz, &k, &x, &y, &z) || k != kind)
                continue;
            seen++;
            at_x = x + 7, at_z = z + 7;
            worldgen_at(&w, seed, at_x, at_z);
            int chests = 0, hung = 0, ladder = 0, bed = 0, loot = 0, empty = 0;
            for (int qx = x - 1; qx < x + 17; qx++)
                for (int qz = z - 1; qz < z + 17; qz++)
                    for (int qy = 1; qy < WORLD_H; qy++) {
                        const Block b = world_get(&w, qx, qy, qz);
                        ladder += shape_ladder(b) && block_solid(world_get(&w, qx, qy, qz + 1));
                        bed += shape_bed(b);
                        if (b != B_CHEST)
                            continue;
                        chests++, hung += !block_solid(world_get(&w, qx, qy - 1, qz)) || block_solid(world_get(&w, qx, qy + 1, qz));
                        const int what = worldgen_loot(seed, REALM_SURFACE, qx, 40, qz);
                        loot += what == LOOT_TREASURE || what == LOOT_WRECK;
                        Slot s[CHEST_SLOTS];
                        chest_loot(seed, what, qx, qy, qz, s);
                        int n = 0;
                        for (int m = 0; m < CHEST_SLOTS; m++)
                            n += s[m].count;
                        empty += !n;
                    }
            const char *const name = worldgen_site_name(kind);
            CHECK(chests >= (kind == SITE_PYRAMID || kind == SITE_TEMPLE ? 2 : 1) && !hung && !empty, "%s: %d chests, %d hang or are shut in, %d empty",
                  name, chests, hung, empty);
            CHECK(loot == (kind == SITE_SNOW_HUT ? 0 : chests), "%s: %d of %d chests with treasure", name, loot, chests);
            CHECK(kind != SITE_OUTPOST || ladder == 10, "the outpost's ladder: %d", ladder);
            CHECK(kind != SITE_SNOW_HUT || bed == 2, "the snow hut's bed: %d", bed);
        }
        CHECK(seen == 3, "%s: %d found", worldgen_site_name(kind), seen);
        for (int dx = -70; dx <= 70; dx++)
            for (int dz = -70; dz <= 70; dz++)
                for (int y = 1; y < WORLD_H; y++) {
                    const int x = at_x + dx, z = at_z + dz;
                    const Block b = world_get(&w, x, y, z);
                    if (!b || !world_loaded(&w, x, z) || !world_loaded(&w, x - 1, z) || !world_loaded(&w, x + 1, z) || !world_loaded(&w, x, z - 1) || !world_loaded(&w, x, z + 1))
                        continue;
                    const Block under = world_get(&w, x, y - 1, z);
                    wild += shape_wild(b) || shape_plant(b);
                    layers += b == S_LAYER, loose += (b == S_LAYER || b == B_REEDS) && !(block_solid(under) || under == b);
                    if (b == S_WILD + WILD_TALL)
                        tall++, halves += world_get(&w, x, y + 1, z) != S_WILD + WILD_TALL_TOP;
                    if (b == S_WILD + WILD_TALL_TOP)
                        halves += under != S_WILD + WILD_TALL;
                    if (b == B_REEDS && under != B_REEDS) {
                        canes++;
                        dry += under != B_WATER && world_get(&w, x - 1, y - 1, z) != B_WATER && world_get(&w, x + 1, y - 1, z) != B_WATER &&
                               world_get(&w, x, y - 1, z - 1) != B_WATER && world_get(&w, x, y - 1, z + 1) != B_WATER &&
                               world_get(&w, x, y, z - 1) != B_WATER && world_get(&w, x, y, z + 1) != B_WATER &&
                               world_get(&w, x - 1, y, z) != B_WATER && world_get(&w, x + 1, y, z) != B_WATER;
                    }
                }
    }
    CHECK(canes > 20 && tall > 50 && layers > 20 && wild > 2000, "canes %ld, tall grass %ld, snow layers %ld, plants %ld", canes, tall, layers, wild);
    CHECK(!halves && !loose, "%ld halves of tall grass alone, %ld canes and layers on nothing", halves, loose);
    CHECK(dry * 20 <= canes, "%ld of %ld canes away from water", dry, canes);
    worldgen_set_land(LAND_NEW);
}

/* Blocks that are kept as shapes: how they join, hang and face, and what holds them up. */
static void test_shaped_blocks(void)
{
    static Game g;
    CHECK(game_init(&g, 4242, MODE_CREATIVE) == 0, "a world for shaped blocks");
    World *const w = &g.world;
    const int x = FLOOR(g.player.x), z = FLOOR(g.player.z), y = 50;
    for (int i = -4; i <= 4; i++)
        for (int k = -4; k <= 4; k++)
            for (int h = -1; h < 6; h++)
                world_set(w, x + i, y + h, z + k, h < 0 ? B_STONE : B_AIR);
    static const Block ALL[] = {B_REEDS, B_BERRY_BUSH, B_WHEAT, B_GLASS, B_LANTERN, B_CHEST, B_BELL, B_RUNE_TABLE, S_PANE, S_LAYER,
                                  S_WILD, S_WILD + 1, S_WILD + 2, S_WILD + 3, S_WILD + 4};
    for (unsigned k = 0; k < sizeof ALL / sizeof *ALL; k++) {
        const Block b = ALL[k];
        world_set(w, x, y, z, b);
        CHECK(world_get(w, x, y, z) == b && w->blocks[WIDX(x, y, z)] == B_AIR, "%d is kept as a shape", b);
        ShapePart part[SHAPE_PARTS];
        const int n = shape_parts(b, world_joins(w, x, y, z, b), part);
        int bad = n < 1 || n > SHAPE_PARTS;
        for (int i = 0; i < n; i++)
            for (int a = 0; a < 3; a++)
                bad += part[i].lo[a] < (a == 1 && shape_crop((Block)b) ? -1 : 0) || part[i].hi[a] > 16 || part[i].lo[a] > part[i].hi[a];
        ShapeBox box;
        shape_bounds(b, 0, &box);
        CHECK(!bad && box.hi[1] > box.lo[1], "%s: %d parts, %d wrong", shape_name(b), n, bad);
        CHECK(block_solid(b) == shape_solid(b) && (shape_solid(b) != 0) == (BLOCK_SHAPED[b] == 2), "%s: solid or not", shape_name(b));
        world_set(w, x, y, z, B_AIR);
        CHECK(world_get(w, x, y, z) == B_AIR, "and is gone again");
    }
    /* panes run on to each other, to glass and to walls, not to plants */
    world_set(w, x, y, z, S_PANE), world_set(w, x + 1, y, z, S_PANE), world_set(w, x - 1, y, z, B_STONE), world_set(w, x, y, z + 1, B_REEDS);
    CHECK((world_joins(w, x, y, z, S_PANE) & 15) == (1 << SIDE_W | 1 << SIDE_E), "a pane joins a pane and a wall: %d", world_joins(w, x, y, z, S_PANE));
    /* rain stays out under a glass roof, not under a leaf of grass */
    CHECK(world_open_sky(w, x + 3, y, z), "open sky");
    world_set(w, x + 3, y + 4, z, B_GLASS);
    CHECK(!world_open_sky(w, x + 3, y, z) && world_open_sky(w, x + 3, y + 5, z), "none under a glass roof, but over it");
    world_set(w, x + 3, y + 4, z, S_WILD);
    CHECK(world_open_sky(w, x + 3, y, z), "a plant is no roof");
    /* a lantern stands on ground, hangs with only a ceiling, a chest looks away from the wall */
    world_set(w, x, y, z, B_LANTERN);
    CHECK(!world_joins(w, x, y, z, B_LANTERN), "a lantern on the ground stands");
    world_set(w, x + 2, y + 2, z + 2, B_LANTERN), world_set(w, x + 2, y + 3, z + 2, B_PLANKS);
    CHECK(world_joins(w, x + 2, y + 2, z + 2, B_LANTERN) == 1, "one under a ceiling hangs");
    world_set(w, x - 3, y, z - 3, B_CHEST), world_set(w, x - 4, y, z - 3, B_STONE);
    CHECK(world_joins(w, x - 3, y, z - 3, B_CHEST) == SIDE_E, "a chest looks away from the wall: %d", world_joins(w, x - 3, y, z - 3, B_CHEST));
    game_free(&g);
}

/* The rich land (2.0): its biomes' own ground, trees and plants, ore and lava; and none of it in
 * the lands from before. */
static void test_rich_land(void)
{
    static World w;
    CHECK(world_alloc(&w) == 0, "a world for the rich land");
    static const struct { int region; Block need[4]; } R[] = {
        {REGION_MEADOW, {S_PLANT + PLANT_RED, S_PLANT + PLANT_YELLOW, S_PLANT + PLANT_TUFT}},
        {REGION_DARK_WOODS, {B_DARK_LOG, B_DARK_LEAVES, B_TOAD_STEM, S_PLANT + PLANT_TOAD_RED}},
        {REGION_BLOSSOM, {B_BLOSSOM_LEAVES, S_PLANT + PLANT_RED}},
        {REGION_TOADSTOOL, {B_MOULD, B_TOAD_CAP, B_TOAD_STEM, S_PLANT + PLANT_TOAD_BROWN}},
        {REGION_SPIRES, {B_PACKED_ICE, B_SNOW}}};
    const uint32_t seed = 20261218;
    for (int land = LAND_WIDE; land <= LAND_LUSH; land++) {
        worldgen_set_land(land);
        for (int k = 0; k < 5; k++) {
            int x = 0, z = 0, found = 0;                 /* a spot well inside it */
            for (int d = 0; d < 2400 && !found; d += 16)
                for (int i = -d; i <= d && !found; i += 16)
                    for (int side = 0; side < 4 && !found; side++) {
                        x = side < 2 ? i : side == 2 ? d : -d, z = side < 2 ? (side ? d : -d) : i;
                        found = worldgen_region(seed, x, z) == R[k].region && worldgen_region(seed, x + 40, z) == R[k].region &&
                                worldgen_region(seed, x, z + 40) == R[k].region && worldgen_height(seed, x, z) > SEA_LEVEL + 2;
                    }
            if (land == LAND_WIDE) {
                CHECK(!found, "%s isn't in the old land", worldgen_region_name(R[k].region));
                continue;
            }
            CHECK(found, "%s is somewhere near", worldgen_region_name(R[k].region));
            worldgen_at(&w, seed, x, z);
            static long seen[S_END];
            memset(seen, 0, sizeof seen);
            int hangs = 0, high_lava = 0, dry = 0;
            for (int dx = -70; dx <= 70; dx++)
                for (int dz = -70; dz <= 70; dz++)
                    for (int y = 0; y < WORLD_H; y++) {
                        const Block b = world_get(&w, x + dx, y, z + dz);
                        if (!world_loaded(&w, x + dx, z + dz))
                            break;
                        seen[b]++;
                        hangs += (shape_plant(b) || (shape_wild(b) && b != S_WILD + WILD_TALL_TOP)) && !growth_holds(b, world_get(&w, x + dx, y - 1, z + dz));
                        high_lava += b == B_LAVA && y > 4;
                        dry += b == B_AIR && y > 0 && y <= 4;
                    }
            for (int n = 0; n < 4 && R[k].need[n]; n++)
                CHECK(seen[R[k].need[n]] > 0, "%s has %s", worldgen_region_name(R[k].region),
                      block_shaped(R[k].need[n]) ? shape_name(R[k].need[n]) : BLOCK_NAMES[R[k].need[n]]);
            CHECK(!hangs, "%d plants of the %s hang in the air", hangs, worldgen_region_name(R[k].region));
            CHECK(seen[B_LAVA] > 0 && !high_lava && !dry, "lava deep down: %ld, %d higher, %d caves without", seen[B_LAVA], high_lava, dry);
            CHECK(seen[B_SPARK_ORE] > 30 && seen[B_GOLD_ORE] > 15 && seen[B_GOLD_ORE] < seen[B_COAL_ORE], "ore: %ld spark, %ld gold",
                  seen[B_SPARK_ORE], seen[B_GOLD_ORE]);
        }
        if (land == LAND_WIDE) {
            worldgen(&w, seed);
            int new_ones = 0;
            for (int dx = -70; dx <= 70; dx++)
                for (int dz = -70; dz <= 70; dz++)
                    for (int y = 0; y < WORLD_H; y++) {
                        const Block b = world_get(&w, w.spawn_x + dx, y, w.spawn_z + dz);
                        new_ones += b == B_LAVA || b == B_SPARK_ORE || b == B_GOLD_ORE || b == B_PUMPKIN || shape_plant(b);
                    }
            CHECK(!new_ones, "the wide land has nothing of it (%d)", new_ones);
        }
    }
    world_free(&w);
}

/* The ember world: its land, and the way there and back. */
/* ---- 3.0: the fortress grown, the hold, emberite ---- */

#define KR 34                                   /* walked over: so far from its middle */
static uint8_t trod[2 * KR + 1][WORLD_H][2 * KR + 1];

static int roomy(const World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z);
    return b == B_AIR || shape_stairs(b) || shape_slab(b) || shape_wart(b);
}

static int stands(const World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z), under = world_get(w, x, y - 1, z);
    return roomy(w, x, y, z) && roomy(w, x, y + 1, z) && (shape_stairs(b) || shape_slab(b) || (block_solid(under) && !shape_wall(under) && under != S_FENCE));
}

/* everywhere one can walk to from (x, y, z): steps of one up, three down */
static long tread(const World *w, int mx, int mz, int x, int y, int z)
{
    static int16_t q[(2 * KR + 1) * (2 * KR + 1) * 24][3];
    long n = 0, at = 0;
    memset(trod, 0, sizeof trod);
    q[n][0] = (int16_t)(x - mx + KR), q[n][1] = (int16_t)y, q[n++][2] = (int16_t)(z - mz + KR);
    trod[x - mx + KR][y][z - mz + KR] = 1;
    for (; at < n; at++)
        for (int d = 0; d < 4; d++) {
            const int a = q[at][0] + (d == 0) - (d == 1), c = q[at][2] + (d == 2) - (d == 3), y0 = q[at][1];
            if (a < 0 || c < 0 || a > 2 * KR || c > 2 * KR)
                continue;
            for (int up = 1; up >= -3; up--) {
                const int y1 = y0 + up, wx = a + mx - KR, wz = c + mz - KR;
                if ((up == 1 && !roomy(w, q[at][0] + mx - KR, y0 + 2, q[at][2] + mz - KR)) || !stands(w, wx, y1, wz))
                    continue;
                int clear = 1;
                for (int k = y1; k <= y0 + 1; k++)
                    clear &= roomy(w, wx, k, wz);
                if (clear && !trod[a][y1][c] && n < (long)(sizeof q / sizeof *q))
                    trod[a][y1][c] = 1, q[n][0] = (int16_t)a, q[n][1] = (int16_t)y1, q[n++][2] = (int16_t)c;
                if (clear)
                    break;
            }
        }
    return n;
}

static void keep_yard(Game *g, int ground, int pool)
{
    worldgen_at(&g->world, g->world.seed, FLOOR(g->spawn_x), FLOOR(g->spawn_z));
    foe_yard(g, ground, pool);
}

static void test_keeps(void)
{
    static Game g;
    const Input none = {0};
    CHECK(game_init(&g, 605544043u, MODE_SURVIVAL) == 0, "a world for the Ember's keeps");
    World *const w = &g.world;
    world_to_realm(w, REALM_EMBER);
    int forts = 0, holds = 0, nothing = 0, hx = 0, hz = 0;
    for (int k = 0; k < 64; k++) {
        int mx, mz, x, z;
        worldgen_fortress(w->seed, k % 8 - 4, k / 8 - 4, &x, &z);
        const int place = worldgen_ember_place(w->seed, x, z, &mx, &mz);
        CHECK(mx == x && mz == z, "one middle");
        nothing += place == EMBER_WILD;
        if (place == EMBER_WILD || (place == EMBER_FORT ? forts : holds) >= 4)
            continue;
        place == EMBER_FORT ? forts++ : holds++;
        worldgen_at(w, w->seed, mx, mz);
        const int y = place == EMBER_FORT ? FORT_FLOOR + 1 : 23, sz = place == EMBER_FORT ? 0 : 12;
        const long steps = tread(w, mx, mz, mx, y, mz + sz);
        int chests = 0, near = 0, vaults = 0, patterns = 0, cages = 0, gold = 0, up = 0;
        for (int dx = -33; dx <= 33; dx++)
            for (int dz = -33; dz <= 33; dz++)
                for (int yy = 1; yy < WORLD_H - 1; yy++) {
                    const Block b = world_get(w, mx + dx, yy, mz + dz);
                    cages += b == B_CAGE, gold += b == B_GOLD_BLOCK;
                    up += yy == y + 4 && trod[dx + KR][yy][dz + KR];
                    if (b != B_CHEST)
                        continue;
                    int by = 0;
                    for (int d = 0; d < 4; d++)
                        for (int e = -1; e <= 1; e++)
                            by |= trod[dx + KR + (d == 0) - (d == 1)][yy + e][dz + KR + (d == 2) - (d == 3)];
                    chests++, near += by;
                    CHECK(by, "%s %d %d: the chest at %d %d %d can't be reached", place == EMBER_FORT ? "fortress" : "hold", mx, mz, dx, yy, dz);
                    const int loot = worldgen_loot(w->seed, REALM_EMBER, mx + dx, yy, mz + dz);
                    Slot in[CHEST_SLOTS];
                    chest_loot(w->seed, loot, mx + dx, yy, mz + dz, in);
                    vaults += loot == LOOT_VAULT;
                    for (int i = 0; i < CHEST_SLOTS; i++)
                        patterns += loot == LOOT_VAULT && in[i].count && in[i].item == I_PATTERN;
                    CHECK(place == EMBER_FORT ? loot == LOOT_EMBER : loot == LOOT_HOLD || loot == LOOT_VAULT, "its things (%d)", loot);
                }
        if (place == EMBER_FORT)
            CHECK(chests == 7 && cages == 1 && steps > 900, "a fortress: %d chests, %d cages, %ld steps", chests, cages, steps);
        else
            CHECK(chests == 7 && vaults == 2 && patterns == 2 && gold > 20 && steps > 900 && up > 60, "a hold: %d chests, %d of the treasury's, %d patterns, %d gold, %ld steps, %d upstairs",
                  chests, vaults, patterns, gold, steps, up);
        if (place == EMBER_HOLD)
            hx = mx, hz = mz;
    }
    CHECK(forts == 4 && holds == 4 && nothing > 3 && nothing < 20, "%d fortresses, %d holds, %d areas with neither", forts, holds, nothing);
    /* emberite: there, never in the open, and only for the best pick */
    long ore = 0, bare = 0, chunks = 0;
    for (int cx = 200; cx < 216; cx++)
        for (int cz = 300; cz < 304; cz++, chunks++) {
            if (!(cx & 1) && !(cz & 1))
                worldgen_at(w, w->seed, cx * 16 + 16, cz * 16 + 16);
            for (int x = cx * 16; x < cx * 16 + 16; x++)
                for (int z = cz * 16; z < cz * 16 + 16; z++)
                    for (int y = 1; y < WORLD_H - 1; y++)
                        if (world_get(w, x, y, z) == B_EMBERITE_ORE) {
                            ore++;
                            for (int d = 0; d < 6; d++)
                                bare += !block_solid(world_get(w, x + (d == 0) - (d == 1), y + (d == 2) - (d == 3), z + (d == 4) - (d == 5)));
                        }
        }
    CHECK(ore > chunks / 2 && ore < chunks * 3 && !bare, "%ld emberite in %ld chunks, %ld sides bare", ore, chunks, bare);
    CHECK(!block_gives(B_EMBERITE_ORE, I_IRON_PICK) && block_gives(B_EMBERITE_ORE, I_UMBRITE_PICK) && block_gives(B_EMBERITE_ORE, I_FORGED) &&
          break_ms(B_STONE, I_FORGED) < break_ms(B_STONE, I_UMBRITE_PICK) && item_life(I_FORGED) == 2031 && item_blow(I_FORGED + 3) == item_blow(I_UMBRITE_SWORD) + 1 &&
          item_smelted(ITEM_OF(B_EMBERITE_ORE)) == I_EMBER_SCRAP, "what it takes and gives");
    /* the anvil: with a pattern, runes and wear and all */
    Slot a = {.item = I_ARMOUR + 13, .count = 1, .wear = 77, .enchant = ENCHANT(E_WARDING, 2)}, e = {.item = I_EMBERITE, .count = 2}, out;
    int levels, uses;
    CHECK(anvil_makes(&a, &e, &out, &levels, &uses) && out.item == I_CLAD + 1 && out.wear == 77 && out.enchant == a.enchant && uses == 1 && !levels, "a coat of emberite (%s)", item_name(out.item));
    for (int i = I_FORGED; i < I_CLAD + 4; i++) {
        int from = 0;
        for (int j = 1; j < I_END; j++)
            from += item_forged(j) == i;
        CHECK(from == 1 && item_life(i) > 400 && item_mender(i) == I_EMBERITE && (i < I_CLAD || item_worn(i) == i - I_CLAD + 1), "%s", item_name(i));
    }
    a.item = I_IRON_SWORD;
    CHECK(!anvil_makes(&a, &e, &out, &levels, &uses), "but not of iron");
    for (int with = 0; with < 2; with++) {
        memset(g.inv, 0, sizeof g.inv), memset(g.grid, 0, sizeof g.grid);
        g.inv[3] = (Slot){.item = I_PATTERN, .count = (uint8_t)with};
        if (!with)
            memset(&g.inv[3], 0, sizeof g.inv[3]);
        g.grid[0] = (Slot){.item = I_UMBRITE_SWORD, .count = 1, .enchant = ENCHANT(E_KEEN, 3)}, g.grid[1] = e;
        g.anvil = 1, g.anvil_y = 5, g.bag_open = 1, g.bag_held = -1, g.bag_cur = BAG_AT_RESULT;
        Input ok = {.ok = 1};
        game_update(&g, &ok, 30);
        CHECK(with ? inv_count(g.inv, I_FORGED + 3) == 1 && !inv_count(g.inv, I_PATTERN) && g.grid[1].count == 1 && deed_done(&g, DEED_EMBERITE)
                   : !inv_count(g.inv, I_FORGED + 3) && g.grid[0].count == 1 && !strcmp(g.note, "It takes an emberite pattern too"), "forged %s a pattern (%s)", with ? "with" : "without", g.note);
        g.bag_open = g.anvil = 0, memset(g.grid, 0, sizeof g.grid);
    }
    /* what lies in lava: gone, but not emberite */
    keep_yard(&g, B_STONE, 0);
    const int lx = FLOOR(g.player.x) + 4, lz = FLOOR(g.player.z) + 4;
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++)
            world_set(w, lx + dx, 40, lz + dz, dx == -2 || dx == 2 || dz == -2 || dz == 2 ? B_STONE : B_LAVA);
    drops_reset(&g.drops, 1);
    drops_update(&g.drops, w, 0, 0, 0, 0, 0, 30);      /* (it learns where we are) */
    Slot one = {.item = I_IRON, .count = 3}, two = {.item = I_FORGED, .count = 1};
    drops_thing(&g.drops, &one, FIX(lx) + FIX_ONE / 2, FIX(41), FIX(lz) + FIX_ONE / 2);
    drops_thing(&g.drops, &two, FIX(lx) + FIX_ONE / 2, FIX(41), FIX(lz) + FIX_ONE / 2);
    for (int k = 0; k < 100; k++)
        drops_update(&g.drops, w, 0, 0, 0, 0, 0, 30);
    int iron = 0, pick = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        if (g.drops.d[i].alive)
            iron += g.drops.d[i].s.item == I_IRON, pick += g.drops.d[i].s.item == I_FORGED && g.drops.d[i].y > FIX(40);
    CHECK(!iron && pick == 1, "in lava: %d iron, %d emberite left", iron, pick);
    /* the hold's people: tuskers and a brute or two; a chest opened angers those who see it, but not one who wears gold */
    worldgen_at(w, w->seed, hx, hz);
    int seen[F_KINDS] = {0}, most_brutes = 0;
    for (int t = 0; t < 40 * 60; t++) {
        if (t % 800 == 0)
            foes_reset(&g.foes, (uint32_t)t + 5), g.foes.spawn_ms = 0;
        g.player.x = FIX(hx) + FIX_ONE / 2, g.player.z = FIX(hz + (t / 800 % 2 ? 9 : -9)) + FIX_ONE / 2, g.player.y = FIX(23), g.health = HEALTH_MAX, g.knocked_out = 0;
        g.player.vx = g.player.vz = 0;
        game_update(&g, &none, 50);
        int brutes = 0;
        for (int i = 0; i < FOES_MAX; i++)
            if (g.foes.f[i].alive)
                seen[g.foes.f[i].kind] += t % 40 == 0, brutes += g.foes.f[i].kind == F_BRUTE;
        most_brutes = brutes > most_brutes ? brutes : most_brutes;
    }
    CHECK(seen[F_TUSKER] > 40 && seen[F_BRUTE] > 5 && seen[F_BOAR] > 0 && most_brutes <= 2, "in the hold: %d tuskers, %d brutes (%d at once), %d beasts", seen[F_TUSKER], seen[F_BRUTE], most_brutes, seen[F_BOAR]);
    for (int gold = 0; gold < 2; gold++) {
        keep_yard(&g, B_EMBER_ROCK, 0);
        const int i = foes_put(&g.foes, F_TUSKER, g.player.x, g.player.y, g.player.z + FIX(4), 0);
        memset(g.worn, 0, sizeof g.worn);
        if (gold)
            g.worn[0] = (Slot){.item = I_GOLD_HELM, .count = 1};
        calm(&g, none, 60);
        CHECK(!g.foes.f[i].cross, "it lets you be");
        const int cx = FLOOR(g.player.x) + 1, cz = FLOOR(g.player.z);
        world_set(w, cx, FLOOR(g.player.y), cz, B_GOLD_BLOCK);
        g.player.yaw = DEG(90), g.player.pitch = -DEG(40);
        hold(&g, I_FORGED, 1);
        Input dig = {.break_held = 1};
        for (int k = 0; k < 200 && world_get(w, cx, FLOOR(g.player.y), cz) == B_GOLD_BLOCK; k++)
            game_update(&g, &dig, 30);
        CHECK(world_get(w, cx, FLOOR(g.player.y), cz) == B_AIR && g.foes.f[i].cross == !gold, "gold dug before a tusker, %s a golden helmet: %d ", gold ? "with" : "without", g.foes.f[i].cross);
    }
    /* emberite armour lets less through and holds you down */
    int left[2], thrown[2];
    for (int k = 0; k < 2; k++) {
        keep_yard(&g, B_STONE, 0);
        for (int i = 0; i < 4; i++)
            g.worn[i] = (Slot){.item = (Item)(k ? I_CLAD + i : I_ARMOUR + 12 + i), .count = 1};
        g.hurt_rest = 0, thrown[k] = 0;
        const int i = foes_put(&g.foes, F_BRUTE, g.player.x, g.player.y, g.player.z + FIX(2), DEG(180));
        int lost = 0, blows = 0;
        for (int t = 0; t < 3000 && blows < 12; t++) {
            const int was = g.health;
            g.foes.f[i].hp = 50;
            game_update(&g, &none, 30);
            if (g.health < was) {
                const fix v = (g.player.vx < 0 ? -g.player.vx : g.player.vx) + (g.player.vz < 0 ? -g.player.vz : g.player.vz);
                lost += was - g.health, blows++, thrown[k] = v > thrown[k] ? v : thrown[k];
            }
            g.health = HEALTH_MAX;
        }
        left[k] = lost * 100 / (blows ? blows : 1);
    }
    CHECK(left[1] < left[0] && left[0] > 0 && thrown[1] < thrown[0] && thrown[1] > thrown[0] / 3, "a brute's blow: %d and %d hundredths through, thrown %d and %d", left[0], left[1], thrown[0], thrown[1]);
    game_free(&g);
}

static void test_ember(void)
{
    static Game g, b;
    static uint8_t buf[1 << 20], again[1 << 20];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world with a portal");
    World *const w = &g.world;
    const Input none = {0};
    foe_yard(&g, B_STONE, 0);
    g.day_ms = 0;
    const int sx = FLOOR(g.spawn_x), sz = FLOOR(g.spawn_z);
    for (int i = -1; i <= 2; i++)
        for (int k = 0; k < 5; k++)
            if (i < 0 || i > 1 || k == 0 || k == 4)
                put_at(&g, i, k - 1, 3, B_OBSIDIAN);
    CHECK(game_open_portal(&g, sx, 40, sz + 3), "a portal opens");
    calm(&g, none, 20);
    CHECK(!g.portal_ms && w->realm == REALM_SURFACE, "beside it nothing happens");
    player_place(&g.player, w, FIX(sx) + FIX_ONE / 2, FIX(40), FIX(sz + 3) + FIX_ONE / 2);
    calm(&g, none, 40);
    CHECK(w->realm == REALM_SURFACE && g.portal_ms > 1500, "two seconds aren't enough (%d)", g.portal_ms);
    calm(&g, none, 45);
    const int ex = FLOOR(g.player.x), ey = FLOOR(g.player.y), ez = FLOOR(g.player.z);
    CHECK(w->realm == REALM_EMBER && abs(ex - (sx >> 3)) <= 26 && abs(ez - ((sz + 3) >> 3)) <= 26, "in the ember world (%d), an eighth of the way: %d %d from %d %d",
          w->realm, ex, ez, sx, sz);
    CHECK(shape_portal(world_get(w, ex, ey, ez)) && block_solid(world_get(w, ex, ey - 1, ez)) && world_get(w, ex, ey, ez - 1) == B_AIR,
          "you stand in a portal there (%d on %d)", world_get(w, ex, ey, ez), world_get(w, ex, ey - 1, ez));
    calm(&g, none, 120);
    CHECK(w->realm == REALM_EMBER && g.health == HEALTH_MAX, "and stay until you step out of it (health %d)", g.health);
    /* saved there, and loaded */
    const long len = save_write(&g, buf);
    CHECK(len <= (long)sizeof buf && game_load(&b, buf, len) == 0 && b.world.realm == REALM_EMBER && save_write(&b, again) == len &&
          !memcmp(buf, again, (size_t)len), "saved and loaded in the ember world");
    CHECK(shape_portal(world_get(&b.world, ex, ey, ez)), "its portal is still there");
    game_free(&b);
    /* out, in, and back where you came from */
    g.player.z -= FIX(1), calm(&g, none, 3);
    const int edits = world_edit_count(w);
    g.player.z += FIX(1), calm(&g, none, 85);
    CHECK(w->realm == REALM_SURFACE && abs(FLOOR(g.player.x) - sx) <= 1 && FLOOR(g.player.z) == sz + 3 && FLOOR(g.player.y) == 40,
          "back through the portal you built (%d %d %d)", FLOOR(g.player.x) - sx, FLOOR(g.player.y), FLOOR(g.player.z) - sz);
    CHECK(world_edit_count(w) == edits, "and no other was made (%d, %d)", world_edit_count(w), edits);
    /* breaking the frame shuts it */
    g.mode = MODE_SURVIVAL;
    player_place(&g.player, w, FIX(sx) + FIX_ONE / 2, FIX(40), FIX(sz) + FIX_ONE / 2);
    put_at(&g, 0, -1, 0, B_STONE);
    hold(&g, I_UMBRITE_PICK, 1);
    world_edit(w, sx - 1, 41, sz + 3, B_OBSIDIAN);
    look_at(&g, -1, 1, 3);
    g.mode = MODE_SURVIVAL, g.foes.spawn_ms = -1000000;
    calm(&g, none, 2);
    CHECK(g.target.hit && g.target.x == sx - 1 && g.target.y == 41, "looking at the frame (%d %d %d)", g.target.x - sx, g.target.y, g.target.z - sz);
    hold_break(&g, 10000);
    CHECK(world_get(w, sx - 1, 41, sz + 3) == B_AIR && world_get(w, sx, 40, sz + 3) == B_AIR && world_get(w, sx + 1, 42, sz + 3) == B_AIR,
          "a piece of its frame broken, a portal is gone (%d %d)", world_get(w, sx - 1, 41, sz + 3), world_get(w, sx, 40, sz + 3));
    /* the land: every kind of ground, lava to its level and no further, the same made twice */
    world_to_realm(w, REALM_EMBER);
    static long seen[S_END];
    int forts = 0, high_lava = 0, holes = 0;
    for (int part = 0; part < 6; part++) {
        const int x = part * 300 - 700, z = part * 170 - 400;
        worldgen_at(w, w->seed, x, z);
        for (int dx = -64; dx < 64; dx++)
            for (int dz = -64; dz < 64; dz++) {
                int up;
                const int f = worldgen_ember_floor(w->seed, x + dx, z + dz, &up);
                if (!world_loaded(w, x + dx, z + dz))
                    continue;
                holes += world_get(w, x + dx, 0, z + dz) != B_EMBER_ROCK && world_get(w, x + dx, 0, z + dz) != B_QUARTZ_ORE &&
                         world_get(w, x + dx, 0, z + dz) != B_GOLD_ORE;
                holes += f < 3 || up - f < 8 || world_get(w, x + dx, WORLD_H - 1, z + dz) == B_AIR;
                for (int y = 0; y < WORLD_H; y++)
                    seen[world_get(w, x + dx, y, z + dz)]++;
            }
        const int cx = chunk_of(x) + 2, cz = chunk_of(z) - 1;
        const uint32_t sum = world_chunk_checksum(w, cx, cz);
        worldgen_chunk(w, cx, cz);
        CHECK(world_chunk_checksum(w, cx, cz) == sum, "a chunk of it made again is the same");
    }
    /* rays that cross its caverns in one go draw what stepping draws, dug and built up too */
    long off = 0;
    uint32_t r = 77;
    for (int v = 0; v < 12; v++) {
        static uint16_t slow[SCREEN_W * SCREEN_H];
        const int cx = 800 + v, cz = 450 - v;
        for (int k = 0; k < 12; k++) {
            r = r * 1664525u + 1013904223u;
            world_edit(w, cx + (int)(r >> 8) % 11 - 5, 8 + (int)(r >> 16) % 40, cz + (int)(r >> 12) % 11 - 5, k % 2 ? B_STONE : B_AIR);
        }
        int y = 12 + v * 3;
        while (y < 60 && world_get(w, cx, y, cz) != B_AIR)
            y++;
        Camera c = {FIX(cx) + FIX_ONE / 3, FIX(y) + FIX_ONE / 2, FIX(cz) + FIX_ONE / 4, DEG(31 * v) & ANGLE_MASK, DEG(v * 9 % 80 - 40), 0};
        render_set_realm(REALM_EMBER);
        render_fill = 0, render_skip_empty = 0;
        render_world(slow, w, &c, 1 + v % 2, -1);
        render_skip_empty = 1;
        render_world(fb, w, &c, 1 + v % 2, -1);
        render_fill = 1;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            off += fb[i] != slow[i];
    }
    CHECK(!off, "crossing its caverns: %ld pixels not as stepping draws them", off);
    CHECK(!holes && !high_lava, "a floor and a ceiling everywhere (%d)", holes);
    static const uint8_t NEED[] = {B_LAVA, B_EMBER_ROCK, B_ASH_SAND, B_EMBER_MOSS, B_EMBER_STALK, B_EMBER_CAP, B_GLOWROCK, B_QUARTZ_ORE, B_GOLD_ORE};
    for (unsigned i = 0; i < sizeof NEED; i++)
        CHECK(seen[NEED[i]] > 100, "%s in the ember world: %ld", BLOCK_NAMES[NEED[i]], seen[NEED[i]]);
    for (int k = 0; k < 40 && forts < 3; k++) {
        int fx, fz;
        if (!worldgen_fortress(w->seed, k % 8 - 4, k / 8 - 2, &fx, &fz))
            continue;
        forts++;
        worldgen_set_land(LAND_DEEP);            /* (3.0's have grown: test_keeps) */
        worldgen_at(w, w->seed, fx, fz);
        int chests = 0, bricks = 0, shut = 0;
        for (int dx = -34; dx <= 34; dx++)
            for (int dz = -34; dz <= 34; dz++)
                for (int y = 1; y < WORLD_H; y++)
                    chests += world_get(w, fx + dx, y, fz + dz) == B_CHEST, bricks += world_get(w, fx + dx, y, fz + dz) == B_EMBER_BRICKS;
        for (int a = -30; a <= 30; a++)          /* you can walk from tower to tower */
            for (int y = 1; y <= 2; y++)
                shut += world_get(w, fx + a, FORT_FLOOR + y, fz) != B_AIR || world_get(w, fx, FORT_FLOOR + y, fz + a) != B_AIR ||
                        !block_solid(world_get(w, fx + a, FORT_FLOOR, fz));
        CHECK(chests == 3 && bricks > 1200 && !shut, "a fortress: %d chests, %d bricks, %d places shut", chests, bricks, shut);
        Slot in[CHEST_SLOTS];
        int things = 0;
        CHECK(worldgen_loot(w->seed, REALM_EMBER, fx + 4, FORT_FLOOR + 1, fz + 4) == LOOT_EMBER, "with the ember world's things");
        chest_loot(w->seed, LOOT_EMBER, fx + 4, FORT_FLOOR + 1, fz + 4, in);
        for (int i = 0; i < CHEST_SLOTS; i++)
            things += in[i].count;
        CHECK(things > 0, "in its chest");
    }
    CHECK(forts == 3, "fortresses are about");
    worldgen_set_land(LAND_NEW);
    game_free(&g);
    /* from many places there and back: never into lava, never into a wall */
    for (int k = 0; k < 8; k++) {
        CHECK(game_init(&g, 9000u + (unsigned)k * 77u, MODE_CREATIVE) == 0, "a world");
        int wrong = 0;
        for (int way = 0; way < 2; way++) {
            game_portal(&g);
            const int x = FLOOR(g.player.x), y = FLOOR(g.player.y), z = FLOOR(g.player.z);
            wrong += !shape_portal(world_get(w, x, y, z)) || !shape_portal(world_get(w, x, y + 1, z)) || !block_solid(world_get(w, x, y - 1, z)) ||
                     block_solid(world_get(w, x, y, z - 1)) || block_solid(world_get(w, x, y, z + 1)) || block_liquid(world_get(w, x, y, z + 1));
        }
        CHECK(!wrong && w->realm == REALM_SURFACE, "seed %d: %d bad ends", k, wrong);
        game_free(&g);
    }
}

/* 2.0's creatures: wolves and cats that are won over, guards, milk, tuskers, squid and bats. */
static void test_new_beasts(void)
{
    static Game g, b;
    static uint8_t buf[1 << 20];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for beasts");
    World *const w = &g.world;
    Animals *const z = &g.animals;
    const Input none = {0};
    foe_yard(&g, B_GRASS, 0);
    animals_reset(z, 1), foes_reset(&g.foes, 1);
    /* a wolf: a few bones, then it is yours, sits and comes along */
    int bones = 0, got = 0, i = animals_put(z, A_WOLF, g.player.x, g.player.y, g.player.z + FIX(2), 0);
    CHECK(animals_feed(z, i, I_BEEF) == 0 && !z->a[i].kept, "meat doesn't win a wild wolf");
    for (; bones < 60 && got != 1; bones++)
        got = animals_feed(z, i, I_BONES);
    CHECK(got == 1 && z->a[i].kept, "a wolf is won over (%d bones)", bones);
    CHECK(animals_tell(z, i) == 1 && z->a[i].sits, "it sits");
    const fix sx = z->a[i].x, sz = z->a[i].z;
    g.player.x += FIX(8);
    calm(&g, none, 100);
    CHECK(z->a[i].x == sx && z->a[i].z == sz, "and stays there");
    const long len = save_write(&g, buf);
    CHECK(len <= (long)sizeof buf && game_load(&b, buf, len) == 0 && animals_kept(&b.animals) == 1 && b.animals.a[0].sits == 1 &&
          b.animals.a[0].kind == A_WOLF, "saved, sitting");
    game_free(&b);
    /* the kinds' numbers in the file are those of before 2026-12-24 (a wolf 8); the one that is no
     * more, 2, is left out, and the rest of the save is as it was */
    long at = -1;
    for (long k = 24; k + 20 <= len; k++) {
        const uint32_t v[2] = {(uint32_t)z->a[i].x, (uint32_t)z->a[i].z};
        int same = 1;
        for (int q = 0; q < 4; q++)
            same &= buf[k + q] == (uint8_t)(v[0] >> 8 * q) && buf[k + 8 + q] == (uint8_t)(v[1] >> 8 * q);
        at = same && buf[k + 15] == 1 ? k : at;
    }
    CHECK(at > 0 && buf[at + 12] == 8, "a wolf is number 8 in the file (%d)", at > 0 ? buf[at + 12] : -1);
    for (int kind = 0; at > 0 && kind <= A_KINDS + 1; kind++) {
        buf[at + 12] = (uint8_t)kind;
        uint32_t h = 2166136261u;
        for (long k = 0; k < len; k++)
            h = k < 16 || k >= 24 ? (h ^ buf[k]) * 16777619u : h;
        pack32(buf + 20, h);
        const int bad = game_load(&b, buf, len);
        CHECK(kind > A_KINDS ? bad : !bad && b.world.seed == g.world.seed && animals_kept(&b.animals) == (kind != 2) &&
              (kind == 2 || b.animals.a[0].kind == kind - (kind > 2)), "an old save with number %d in it", kind);
        if (!bad)
            game_free(&b);
    }
    CHECK(animals_tell(z, i) == 0, "up again");
    calm(&g, none, 120);
    CHECK(abs(FLOOR(z->a[i].x - g.player.x)) <= 4 && abs(FLOOR(z->a[i].z - g.player.z)) <= 4, "it comes to you (%d %d)",
          FLOOR(z->a[i].x - g.player.x), FLOOR(z->a[i].z - g.player.z));
    CHECK(animals_feed(z, i, I_COOKED_BEEF) == 1 && z->a[i].love_ms > 0 && !animals_feed(z, i, I_BONES), "meat is what it eats now");
    /* it fights for you */
    g.difficulty = NORMAL;
    const int slain = g.foes.slain;
    foes_put(&g.foes, F_ZOMBIE, g.player.x, g.player.y, g.player.z + FIX(6), DEG(180));
    for (int f = 0; f < 600 && g.foes.slain == slain; f++)
        g.health = HEALTH_MAX, calm(&g, none, 1);
    CHECK(g.foes.slain == slain + 1, "it sees a zombie off");
    /* left far behind it is at your heels again; one that sits is not */
    z->a[i].x -= FIX(20);
    calm(&g, none, 10);
    CHECK(abs(FLOOR(z->a[i].x - g.player.x)) <= 5, "it catches up (%d off)", FLOOR(z->a[i].x - g.player.x));
    /* a guard: a wraith is no match for it, and nobody hurts it */
    animals_reset(z, 3), foes_reset(&g.foes, 3);
    i = animals_put(z, A_GUARD, g.player.x + FIX(3), g.player.y, g.player.z + FIX(3), 0);
    foes_put(&g.foes, F_WRAITH, g.player.x - FIX(3), g.player.y, g.player.z + FIX(6), DEG(180));
    const int before = g.foes.slain;
    for (int f = 0; f < 1000 && g.foes.slain == before; f++)
        g.health = HEALTH_MAX, calm(&g, none, 1);
    Left left;
    CHECK(g.foes.slain == before + 1 && !animals_strike(z, i, 99, g.player.x, g.player.z, 0, &left) && z->a[i].alive, "a guard keeps the peace");
    /* milk, with the keys */
    animals_reset(z, 3), foes_reset(&g.foes, 3);
    yard_again(&g);
    g.player.pitch = -DEG(12), g.player.yaw = 0;
    animals_put(z, A_COW, g.player.x, g.player.y, g.player.z + FIX(2), DEG(90));
    hold(&g, I_BUCKET, 2);
    press_ok(&g);
    CHECK(had_of(&g, I_MILK_BUCKET) == 1 && had_of(&g, I_BUCKET) == 1, "a cow is milked (%d, %d)", had_of(&g, I_MILK_BUCKET), had_of(&g, I_BUCKET));
    /* a tusker: leaves you alone, gives something for gold; struck, its friends come too */
    animals_reset(z, 3), foes_reset(&g.foes, 3);
    g.health = HEALTH_MAX, g.safe_ms = 0, g.day_ms = NIGHT_AT;
    int t = foes_put(&g.foes, F_TUSKER, g.player.x, g.player.y, g.player.z + FIX(2), DEG(180));
    const int t2 = foes_put(&g.foes, F_TUSKER, g.player.x + FIX(4), g.player.y, g.player.z + FIX(6), DEG(180));
    calm(&g, none, 200);
    CHECK(g.health == HEALTH_MAX && !g.foes.f[t].cross, "a tusker leaves you be");
    g.foes.f[t].x = g.player.x, g.foes.f[t].z = g.player.z + FIX(2), g.foes.f[t].y = g.player.y, g.foes.f[t].rise = 0;
    hold(&g, I_GOLD, 5);
    for (int k = 0; k < DROPS_MAX; k++)
        g.drops.d[k].alive = 0;
    press_ok(&g);
    int things = 0;
    for (int k = 0; k < DROPS_MAX; k++)
        things += g.drops.d[k].alive;
    for (int k = 1; k < BAG_SLOTS; k++)
        things += g.inv[k].count > 0;
    CHECK(g.inv[0].item == I_GOLD && g.inv[0].count == 4 && things == 1, "it takes gold (%d left) and gives something (%d)", g.inv[0].count, things);
    int item, n, given = 0;
    CHECK(!foes_barter(&g.foes, t, &item, &n), "not two at once");
    for (int k = 0; k < 200; k++) {
        g.foes.f[t].call_ms = 0;
        given += foes_barter(&g.foes, t, &item, &n) && item_valid(item) && n > 0 && n <= STACK_MAX;
    }
    CHECK(given == 200, "always something real (%d)", given);
    foes_strike(&g.foes, t, 1, g.player.x, g.player.z, &g.chips, &item, &n);
    CHECK(g.foes.f[t].cross && g.foes.f[t2].cross && !foes_barter(&g.foes, t, &item, &n), "struck, both are cross, and trade no more");
    for (int f = 0; f < 300 && g.health == HEALTH_MAX; f++)
        calm(&g, none, 1);
    CHECK(g.health < HEALTH_MAX, "and come for you");
    /* a drifter's fire takes a few blocks */
    foes_reset(&g.foes, 3);
    /* bats keep to the air and squid to the water, for a minute */
    animals_reset(z, 3);
    foe_yard(&g, B_GRASS, 1);
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z);
    int wx = 0, wy = 0, wz = 0;
    for (int k = 0; k < 27 * 27 * 20 && !wy; k++) {
        const int x = px - 13 + k % 27, zz = pz - 13 + k / 27 % 27, y = 30 + k / 729;
        if (world_get(w, x, y, zz) == B_WATER && world_get(w, x, y + 1, zz) == B_WATER)
            wx = x, wy = y, wz = zz;
    }
    CHECK(wy, "a pool");
    const int bat = animals_put(z, A_BAT, g.player.x, FIX(46), g.player.z, 0);
    const int fish = wy ? animals_put(z, A_SQUID, FIX(wx) + FIX_ONE / 2, FIX(wy), FIX(wz) + FIX_ONE / 2, 0) : 0;
    const fix bx = z->a[bat].x, fx = z->a[fish].x;
    int wrong = 0, moved = 0;
    for (int f = 0; f < 1500; f++) {
        z->spawn_ms = -100000;
        animals_update(z, w, g.player.x, g.player.y, g.player.z, 0, 40);
        const Animal *a = &z->a[bat], *q = &z->a[fish];
        wrong += block_solid(world_get(w, FLOOR(a->x), FLOOR(a->y), FLOOR(a->z)));
        wrong += world_get(w, FLOOR(q->x), FLOOR(q->y), FLOOR(q->z)) != B_WATER;
        moved |= (a->x != bx) | (q->x != fx) << 1;
    }
    CHECK(!wrong && moved == 3, "each in its own place (%d frames not), and moving (%d)", wrong, moved);
    game_free(&g);
    /* on the real land: a village gets its guard and a cat, water its squid, caves their bats */
    int guards = 0, cats = 0, squid = 0, bats = 0, others = 0, bad = 0;
    CHECK(game_init(&g, 777, MODE_CREATIVE) == 0, "the land");
    int vx, vz;
    village_middle(village_near(g.world.seed, 0, 0, 0), &vx, &vz);
    for (int part = 0; part < 6; part++) {
        const int x = part < 2 ? vx + part * 6 : part * 700 - 2500, zz = part < 2 ? vz : part * 430 - 900;
        worldgen_at(w, w->seed, x, zz);
        player_place(&g.player, w, FIX(x), FIX(world_ground(w, x, zz) + 1), FIX(zz));
        animals_reset(z, 5 + (uint32_t)part);
        for (int k = 0, found = 0; part >= 4 && k < 1600 && !found; k++)       /* down in the rock */
            for (int y = 10; y < 30 && !found; y++)
                if (world_get(w, x + k % 40, y, zz + k / 40) == B_AIR && world_underground(w, x + k % 40, y + 1, zz + k / 40))
                    g.player.x = FIX(x + k % 40), g.player.y = FIX(y), g.player.z = FIX(zz + k / 40), found = 1;
        int most[A_KINDS] = {0};
        for (int f = 0; f < 6000; f++) {
            animals_update(z, w, g.player.x, g.player.y, g.player.z, (f / 200 * DEG(77)) & ANGLE_MASK, 50);
            int k[A_KINDS] = {0};
            for (int a = 0; a < ANIMALS_MAX; a++)
                if (z->a[a].alive)
                    k[z->a[a].kind]++, bad += z->a[a].kind != A_SQUID && block_solid(world_get(w, FLOOR(z->a[a].x), FLOOR(z->a[a].y + FIX_ONE / 2), FLOOR(z->a[a].z)));
            for (int a = 0; a < A_KINDS; a++)
                most[a] = k[a] > most[a] ? k[a] : most[a];
        }
        guards += part < 2 ? most[A_GUARD] : 0, cats += part < 2 ? most[A_CAT] : 0, others += most[A_GOAT] + most[A_WOLF];
        squid += most[A_SQUID], bats += most[A_BAT];
        CHECK(most[A_GUARD] <= 1 && most[A_CAT] <= 1, "one guard and one cat a village");
    }
    printf("  guards %d, cats %d, squid %d, bats %d, goats and wolves %d\n", guards, cats, squid, bats, others);
    CHECK(guards >= 1 && cats >= 1, "a village has a guard (%d) and a cat (%d)", guards, cats);
    CHECK(squid + bats > 0 && !bad, "the depths are lived in (%d), nobody in a wall (%d)", squid + bats, bad);
    game_free(&g);
}

/* Trading with the folk, with the keys, and every offer there is (folk.h). */
static void test_trading(void)
{
    static Game g, b;
    static uint8_t buf[400000];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to trade in");
    const Input none = {0};
    Input ok = {0}, down = {0}, esc = {0};
    ok.ok = 1, down.nav_y = 1, esc.back = 1;
    foe_yard(&g, B_GRASS, 0);
    for (int job = 0; job < FOLK_JOBS; job++) {
        animals_reset(&g.animals, 7), folk_init(&g.folk);
        g.player.pitch = -DEG(5), g.player.yaw = 0;
        const int i = animals_put(&g.animals, A_FOLK, g.player.x, g.player.y, g.player.z + FIX(2), DEG(180));
        g.animals.a[i].look = (uint8_t)job;
        hold(&g, 0, 0);
        press_ok(&g);
        Offer o[OFFERS_MAX];
        CHECK(g.bag_open && g.trade == 1 + job && g.trade_says && folk_offers(&g, o) == 2, "a novice's two trades are shown (%d)", job);
        Folk *const f = &g.folk.f[g.trade_who];
        bag_draw(&g, fb);
        f->xp = 250;
        CHECK(folk_offers(&g, o) == TRADES, "a master's ten");
        int buys = 0, sells = 0;
        for (int k = 0; k < TRADES; k++) {
            folk_offers(&g, o);
            const Offer t = o[k];
            const int give = t.give.item, n0 = t.give.count;
            CHECK(item_valid(t.want) && item_valid(give) && t.wants && n0 && t.wants <= item_stack(t.want) && n0 <= item_stack(give) &&
                  (t.want == I_AMBER) != (give == I_AMBER), "a trade for amber: %s for %s", item_name(t.want), item_name(give));
            CHECK(!t.give.enchant || enchant_valid(give, t.give.enchant), "%s with runes it can have", item_name(give));
            CHECK((give == I_RUNE_BOOK) <= (t.give.enchant != 0), "no empty rune book");
            buys += t.want == I_AMBER, sells += give == I_AMBER;
            CHECK(g.bag_cur == k && k >= g.trade_top && k < g.trade_top + 6, "at offer %d, in sight", k);
            bag_draw(&g, fb);
            memset(g.inv, 0, sizeof g.inv);
            calm(&g, ok, 1);
            CHECK(!inv_count(g.inv, give) && !f->sold[k], "nothing for nothing");
            g.inv[3] = (Slot){.item = t.want, .count = (uint8_t)(t.wants + (t.wants < item_stack(t.want)))};
            const int xp = g.xp, its = f->xp, left = g.inv[3].count - t.wants;
            calm(&g, ok, 1);
            CHECK(inv_count(g.inv, give) == n0 && inv_count(g.inv, t.want) == left && g.xp > xp && f->xp > its, "%d %s for %d %s", n0,
                  item_name(give), t.wants, item_name(t.want));
            for (int n = 0; n < BAG_SLOTS && t.give.enchant; n++)
                CHECK(g.inv[n].item != give || !g.inv[n].count || g.inv[n].enchant == t.give.enchant, "with its runes on");
            for (int n = 0; n < BAG_SLOTS; n++)     /* no room: nothing is lost */
                g.inv[n] = (Slot){.item = B_DIRT, .count = STACK_MAX};
            g.inv[0] = (Slot){.item = t.want, .count = (uint8_t)item_stack(t.want)};
            g.inv[1] = g.inv[0];
            const int all = inv_count(g.inv, t.want);
            calm(&g, ok, 1);
            CHECK(inv_count(g.inv, t.want) == all && !inv_count(g.inv, give), "a full bag");
            /* until it is sold out */
            int n = 1;
            for (; n < 20; n++) {
                memset(g.inv, 0, sizeof g.inv);
                g.inv[3] = (Slot){.item = t.want, .count = t.wants};
                calm(&g, ok, 1);
                if (!inv_count(g.inv, give))
                    break;
            }
            CHECK(n == (t.give.enchant && give != I_RUNE_BOOK ? 3 : 12), "sold out after %d", n);
            folk_offers(&g, o);
            CHECK(o[k].sold && o[k].wants == t.wants, "it says so, at the same price");
            calm(&g, down, 1);
        }
        CHECK(buys >= 2 && sells >= 2, "it buys (%d) and sells (%d)", sells, buys);
        /* half a day on: more of all of it, dearer where much was asked for; and that passes */
        folk_offers(&g, o);
        const int was = o[1].wants;
        g.day_ms = g.day_ms >= DAY_MS / 2 ? 1 : DAY_MS / 2, g.days += g.day_ms == 1;
        calm(&g, none, 1);
        folk_offers(&g, o);
        CHECK(!o[0].sold && !o[1].sold && f->dear[1] > 0 && (o[1].wants > was || was == 1), "they have it again, for more (%d, then %d)", was, o[1].wants);
        g.days += 3;
        calm(&g, none, 1);
        folk_offers(&g, o);
        CHECK(!f->dear[1] && o[1].wants == was, "and three days later as at first");
        calm(&g, esc, 1);
        CHECK(!g.bag_open && !g.trade, "closed");
    }
    /* its favourite food is still a present, and gets one back */
    g.animals.a[0].fed_ms = 0, g.animals.a[0].x = g.player.x, g.animals.a[0].z = g.player.z + FIX(2);
    hold(&g, I_BERRIES, 3);
    press_ok(&g);
    CHECK(!g.bag_open && had_of(&g, I_BERRIES) == 2, "berries are a gift (%s)", g.note);
    /* levels: from novice on, two more things each */
    int into, of, last = 0;
    for (int xp = 0; xp < 400; xp++) {
        const int l = folk_level(xp, &into, &of);
        CHECK(l >= last && l <= last + 1 && l < FOLK_LEVELS && into >= 0 && into <= of && of > 0, "level %d at %d", l, xp);
        last = l;
    }
    CHECK(last == FOLK_LEVELS - 1, "a master in the end");
    /* the wandering trader: six things, no two alike, whatever it has */
    animals_reset(&g.animals, 7);
    const int t = animals_put(&g.animals, A_TRADER, g.player.x, g.player.y, g.player.z + FIX(2), DEG(180));
    hold(&g, 0, 0);
    press_ok(&g);
    CHECK(g.bag_open && g.trade == TRADE_WANDERER, "a trader shows what it has");
    int bad = 0;
    for (uint32_t seed = 0; seed < 2000; seed++) {
        Offer o[OFFERS_MAX];
        g.folk.seed = seed * 7919u;
        const int n = folk_offers(&g, o);
        bad += n != TRADER_THINGS;
        for (int k = 0; k < n; k++)
            for (int m = 0; m <= k; m++)
                bad += !item_valid(o[k].give.item) || o[k].give.count > item_stack(o[k].give.item) || o[k].want != I_AMBER || (m < k && o[m].give.item == o[k].give.item);
    }
    CHECK(!bad, "each time six real things (%d not)", bad);
    g.folk.seed = 5, g.inv[2] = (Slot){.item = I_AMBER, .count = 60};
    calm(&g, ok, 1);
    CHECK(inv_count(g.inv, I_AMBER) < 60 && g.folk.sold[0] == 1, "and sells it");
    calm(&g, esc, 1);
    const Left was_left = {{0, 0}, {0, 0}, 0};
    Left left = was_left;
    CHECK(!animals_strike(&g.animals, t, 50, 0, 0, 0, &left) && g.animals.a[t].alive && !g.animals.a[t].dying_ms, "nobody hurts it");
    /* the stonecutter */
    hold(&g, B_STONE, 10);
    g.inv[1] = (Slot){.item = B_COBBLE, .count = 3};
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z), y0 = FLOOR(g.player.y);
    animals_reset(&g.animals, 7);
    world_set(&g.world, px, y0 + 1, pz + 2, S_CUTTER);
    g.player.yaw = 0, g.player.pitch = 0, g.slot = 3;
    press_ok(&g);
    CHECK(g.bag_open && g.trade == TRADE_CUTTER, "a stonecutter's list");
    Offer o[OFFERS_MAX];
    int n = folk_offers(&g, o);
    for (int k = 0; k < n; k++)
        CHECK(o[k].want == B_STONE || o[k].want == B_COBBLE, "of what you have with you");
    calm(&g, ok, 1);
    CHECK(inv_count(g.inv, B_STONE) == 9 && inv_count(g.inv, o[0].give.item) == 2, "one block, two slabs");
    Input many = {0};
    many.block_delta = 1;
    calm(&g, many, 1);
    CHECK(!inv_count(g.inv, B_STONE) && inv_count(g.inv, o[0].give.item) == 20, "and all of them");
    n = folk_offers(&g, o);
    CHECK(n && o[0].want == B_COBBLE && g.bag_cur < n, "then what is left");
    bag_draw(&g, fb);
    hold(&g, 0, 0);
    calm(&g, none, 1);
    n = folk_offers(&g, o);
    CHECK(n > 30, "with nothing, all it can do (%d)", n);
    for (int k = 0; k < n; k++)
        CHECK(item_valid(o[k].want) && item_valid(o[k].give.item) && item_is_block(o[k].want), "%s of %s", item_name(o[k].give.item), item_name(o[k].want));
    calm(&g, esc, 1);
    game_free(&g);

    /* in a village, by their places of work: taken away, given, saved */
    CHECK(game_init(&g, 777, MODE_SURVIVAL) == 0, "a village's world");
    const Village v = *village_near(g.world.seed, 0, 0, 0);
    int mx, mz, works = 0, houses = 0;
    village_middle(&v, &mx, &mz);
    worldgen_at(&g.world, g.world.seed, mx, mz);
    const int vx = v.x0 >> VILLAGE_LOG, vz = v.z0 >> VILLAGE_LOG;
    int plot = -1, sx = 0, sy = 0, sz = 0;
    for (int k = 0; k < VILLAGE_PLOTS; k++) {
        int x, z, own = 0;
        if (!village_indoors(&v, k, &x, &z))
            continue;
        houses++;
        for (int dx = -7; dx <= 7; dx++)
            for (int dz = -7; dz <= 7; dz++)
                for (int y = v.y; y < v.y + 9; y++)
                    if (village_plot_no(&v, x + dx, z + dz) == k && folk_station(world_shape(&g.world, x + dx, y, z + dz)) == village_job(&v, k)) {
                        own++;
                        if (plot < 0 || plot == k)
                            plot = k, sx = x + dx, sy = y, sz = z + dz;
                    }
        CHECK(own == 1, "house %d (kind %d, work %d, style %d) has its place to work (%d)", k, v.kind[k], village_job(&v, k), v.style, own);
        works += own;
    }
    CHECK(houses >= 4 && works == houses && plot >= 0, "every house in it (%d of %d)", works, houses);
    animals_reset(&g.animals, 7);
    g.day_ms = DAY_MS / 4;
    int i = animals_put_folk(&g.animals, &g.world, vx, vz, plot);
    const int job = village_job(&v, plot);
    CHECK(i >= 0 && (g.animals.a[i].look & 7) == job, "who lives there");
    player_place(&g.player, &g.world, g.animals.a[i].x + FIX(20), FIX(v.y + 1), g.animals.a[i].z);
    folk_broken(&g, world_shape(&g.world, sx, sy, sz), sx, sy, sz);
    world_edit(&g.world, sx, sy, sz, B_AIR);
    Animal *const a = &g.animals.a[i];
    const fix ax = a->x, ay = a->y, az = a->z;
#define STAY() (a->x = ax, a->y = ay, a->z = az, a->walk_ms = -9000, a->going = 0)
    for (int k = 0; k < 60; k++)
        calm(&g, none, 1), STAY();
    CHECK(a->look & FOLK_IDLE && !folk_open(&g, i), "without it there is no work");
    const int other = job == JOB_MASON ? JOB_FARMER : JOB_MASON;
    world_edit(&g.world, sx, sy, sz, other == JOB_MASON ? S_CUTTER : S_COMPOSTER);
    for (int k = 0; k < 700 && (a->look & FOLK_IDLE); k++)
        calm(&g, none, 1), STAY();
    CHECK((a->look & 7) == other && !(a->look & FOLK_IDLE) && folk_open(&g, i) && g.trade == 1 + other, "a new place, new work");
    Folk *f = &g.folk.f[g.trade_who];
    const Offer first = {.want = I_AMBER, .row = 1};
    for (int k = 0; k < 12; k++)
        folk_sold(&g, &first);
    CHECK(folk_level(f->xp, 0, 0) == 1 && f->sold[1] == 12, "it learns (%d)", f->xp);
    g.trade = 0;
    folk_broken(&g, world_shape(&g.world, sx, sy, sz), sx, sy, sz);
    world_edit(&g.world, sx, sy, sz, B_AIR);
    CHECK(f->idle && f->job == other && folk_open(&g, i), "who has traded keeps its trade");
    g.trade = 0, g.days += 2;
    folk_open(&g, i);
    CHECK(f->sold[1] == 12, "but nothing new comes in");
    g.trade = 0;
    const long size = save_size(&g), wrote = save_write(&g, buf);
    CHECK(wrote > 0 && wrote <= size && game_load(&b, buf, wrote) == 0, "saved: %ld bytes", wrote);
    CHECK(b.folk.n == 1 && b.folk.f[0].xp == f->xp && b.folk.f[0].job == other && b.folk.f[0].idle && b.folk.f[0].sold[1] == 12 && b.folk.wait_ms == g.folk.wait_ms, "and all of it there again");
    int refused = 0;
    for (long k = wrote - FOLK_BYTES; k < wrote; k++) {        /* (nothing in it can bring the game down) */
        const uint8_t old = buf[k];
        buf[k] = 0xEE;
        const uint32_t sum = check_again(buf, wrote);
        memcpy(buf + 20, &sum, 4);
        Game *const c = &b;
        game_free(c);
        if (game_load(c, buf, wrote) != 0)
            refused++, game_init(c, 1, MODE_CREATIVE);
        else
            game_update(c, &none, 50);
        buf[k] = old;
    }
    CHECK(refused > 20, "%d wrong bytes refused", refused);
    game_free(&b);
    world_edit(&g.world, sx, sy, sz, other == JOB_MASON ? S_CUTTER : S_COMPOSTER);
    for (int k = 0; k < 700 && f->idle; k++)
        calm(&g, none, 1), STAY();
    CHECK(!f->idle && f->sy == sy, "a place of its own trade, and it goes on");
    folk_open(&g, i);
    CHECK(!f->sold[1], "with new things");
    g.trade = 0;
    folk_gone(&g, vx, vz, plot);
    CHECK(!g.folk.n, "gone");
    /* a trader comes by day, and is off by night */
    animals_reset(&g.animals, 7);
    g.folk.wait_ms = 100, g.raining = 0;
    int trader = -1;
    for (int k = 0; k < 4000 && trader < 0; k++) {
        g.day_ms = DAY_MS / 4;
        calm(&g, none, 1);
        for (int m = 0; m < ANIMALS_MAX; m++)
            trader = g.animals.a[m].alive && g.animals.a[m].kind == A_TRADER ? m : trader;
    }
    CHECK(trader >= 0 && g.folk.wait_ms >= (int)DAY_MS && g.folk.stay_ms > 0, "a trader comes by");
    if (trader >= 0) {
        g.day_ms = DAY_MS * 3 / 4;
        g.player.yaw = heading_to(g.animals.a[trader].x, g.animals.a[trader].z, g.player.x, g.player.z);
        calm(&g, none, 30);
        CHECK(!g.animals.a[trader].alive || g.animals.a[trader].kind != A_TRADER, "at night it is off, behind your back");
    }
    game_free(&g);
}

/* 3.0: what stands, hangs and lies in a house (home.h, fixtures.h) */
/* until it is gone, and no deeper */
static void take_down(Game *g, int x, int y, int z)
{
    for (int i = 0; i < 60 && world_shape(&g->world, x, y, z) != B_AIR; i++)
        hold_break(g, 100);
}

static void put_item(Game *g, int item, int n)
{
    hold(g, item, n);
    press_ok(g);
}

static void test_home(void)
{
    static Game g, b;
    static uint8_t buf[400000];
    const Input none = {0};
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to furnish");
    World *const w = &g.world;
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z), y0 = 40, z2 = pz + 2;
#define CLEAR() do { for (int x_ = -3; x_ <= 3; x_++) for (int z_ = 1; z_ < 6; z_++) for (int y_ = 0; y_ < 4; y_++) world_set(w, px + x_, y0 + y_, pz + z_, B_AIR); fixtures_free(&g.fixtures); \
        for (int d_ = 0; d_ < DROPS_MAX; d_++) g.drops.d[d_].alive = 0; } while (0)
    player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2);
    /* each on the ground before you, and taken away again it comes back as it was */
    static const uint16_t STANDS[] = {I_COMPOSTER, I_LECTERN, I_SMITHING, I_MAPPING, I_FLETCHING, I_CUTTER, I_SMOKER, I_POT, I_STAND, I_CAMPFIRE, I_RUG, I_RUG + 5, I_VOID_ROD,
                                      I_BANNER, I_BANNER + 3, I_BED_2, I_BED_2 + 4, I_BOX, I_BOX + 5};
    for (int k = 0; k < (int)(sizeof STANDS / sizeof *STANDS); k++) {
        CLEAR();
        g.player.yaw = 0, g.player.pitch = -DEG(38);
        put_item(&g, STANDS[k], 1);
        const Block is = world_shape(w, px, y0, z2);
        CHECK(is != B_AIR && !g.inv[0].count, "%s is put down (%s)", item_name(STANDS[k]), g.note ? g.note : "");
        CHECK(home_stands(w, is, px, y0, z2), "and stands");
        game_draw(&g, fb, 0);
        hold(&g, I_UMBRITE_PICK, 1);
        g.player.pitch = -DEG(40);
        take_down(&g, px, y0, z2);
        CHECK(world_shape(w, px, y0, z2) == B_AIR && world_shape(w, px, y0 + 1, z2) == B_AIR, "%s broken, all of it", item_name(STANDS[k]));
        CHECK(STANDS[k] == I_CAMPFIRE ? had_of(&g, I_COAL) > 0 || had_of(&g, I_CAMPFIRE) : had_of(&g, STANDS[k]) == 1, "and there it is again: %d %s", had_of(&g, STANDS[k]), item_name(STANDS[k]));
    }
    /* on a wall: frames, paintings and banners; they fall with it */
    CLEAR();
    for (int x = -3; x <= 3; x++)
        for (int y = 0; y < 4; y++)
            world_set(w, px + x, y0 + y, pz + 3, B_PLANKS);
    g.player.pitch = 0;
    put_item(&g, I_HANG, 2);
    CHECK(shape_hang(world_shape(w, px, y0 + 1, z2)), "a frame on the wall (%s)", g.note ? g.note : "");
    g.inv[0] = (Slot){.item = I_UMBRITE_SWORD, .count = 1, .wear = 7, .enchant = ENCHANT(E_KEEN, 2)};
    press_ok(&g);
    int at = fixtures_find(&g.fixtures, w->realm, px, y0 + 1, z2);
    CHECK(at >= 0 && g.fixtures.all[at].s[0].item == I_UMBRITE_SWORD && g.fixtures.all[at].s[0].wear == 7 && !g.inv[0].count, "a sword in it");
    press_ok(&g);
    CHECK(g.fixtures.all[at].look == 1, "turned");
    long wrote = save_write(&g, buf);
    CHECK(wrote > 0 && wrote <= save_size(&g) && game_load(&b, buf, wrote) == 0, "saved");
    at = fixtures_find(&b.fixtures, w->realm, px, y0 + 1, z2);
    CHECK(at >= 0 && b.fixtures.all[at].look == 1 && b.fixtures.all[at].s[0].wear == 7 && b.fixtures.all[at].s[0].enchant == ENCHANT(E_KEEN, 2), "and there again, runes and all");
    game_free(&b);
    world_edit(w, px, y0 + 1, pz + 3, B_AIR);
    game_settle(&g, px, y0 + 1, pz + 3);
    CHECK(world_shape(w, px, y0 + 1, z2) == B_AIR && had_of(&g, I_UMBRITE_SWORD) == 1 && had_of(&g, I_HANG) == 1 && !g.fixtures.n, "its wall gone, it falls, and the sword with it");
    CLEAR();
    for (int x = -3; x <= 3; x++)
        for (int y = 0; y < 4; y++)
            world_set(w, px + x, y0 + y, pz + 3, B_PLANKS);
    put_item(&g, I_PAINTING, 1);
    int cells = 0;
    for (int x = -3; x <= 3; x++)
        for (int y = 0; y < 4; y++)
            cells += shape_paint(world_shape(w, px + x, y0 + y, z2));
    CHECK(cells >= 4 && g.fixtures.n == cells, "a painting as big as the wall allows (%d)", cells);
    game_draw(&g, fb, 0);
    hold(&g, 0, 0);
    take_down(&g, px, y0 + 1, z2);
    cells = 0;
    for (int x = -3; x <= 3; x++)
        for (int y = 0; y < 4; y++)
            cells += shape_paint(world_shape(w, px + x, y0 + y, z2));
    CHECK(!cells && !g.fixtures.n && had_of(&g, I_PAINTING) == 1, "taken down in one (%d left, %d of it)", cells, had_of(&g, I_PAINTING));
    /* a banner's pattern goes with it */
    CLEAR();
    world_set(w, px, y0 + 2, z2 + 1, B_PLANKS), world_set(w, px, y0 + 1, z2 + 1, B_PLANKS);
    g.player.pitch = -DEG(38);
    put_item(&g, I_BANNER + WOOL_WHITE, 1);
    int red = 0;
    for (int i = 1; i < I_END; i++)
        red = item_valid(i) && item_dye(i) == 1 + WOOL_RED ? i : red;
    CHECK(red, "a red dye");
    g.inv[0] = (Slot){.item = (Item)red, .count = 3};
    press_ok(&g);
    CHECK(g.fixtures.n == 1 && g.fixtures.all[0].look >> 3 & 7, "dyed: a pattern on it");
    const int look = g.fixtures.n ? g.fixtures.all[0].look >> 3 : 0;
    hold(&g, 0, 0);
    take_down(&g, px, y0, z2);
    int wear = -1;
    for (int i = 0; i < BAG_SLOTS; i++)
        wear = g.inv[i].count && g.inv[i].item == I_BANNER ? g.inv[i].wear : wear;
    for (int i = 0; i < DROPS_MAX; i++)
        wear = g.drops.d[i].alive && g.drops.d[i].s.item == I_BANNER ? g.drops.d[i].s.wear : wear;
    CHECK(wear == look, "still on it when taken down (%d, %d)", wear, look);
    /* the composter: full at last, then bone meal */
    CLEAR();
    world_set(w, px, y0, z2, S_COMPOSTER);
    int used = 0;
    for (; used < 40 && world_shape(w, px, y0, z2) != S_COMPOSTER + 8; used++)
        put_item(&g, I_PIE, 1);
    CHECK(used == 7, "seven pies fill it (%d)", used);
    put_item(&g, 0, 0);
    CHECK(had_of(&g, I_BONES) == 1 && world_shape(w, px, y0, z2) == S_COMPOSTER, "and it gives what makes plants grow");
    /* a campfire cooks four things, without fuel */
    CLEAR();
    world_set(w, px, y0, z2, S_CAMPFIRE);
    hold(&g, I_BEEF, 5);
    for (int k = 0; k < 5; k++)
        press_ok(&g);
    CHECK(g.inv[0].count == 1, "four on it (%d left)", g.inv[0].count);
    hold(&g, 0, 0);
    calm(&g, none, FIRE_COOKS_MS / 50 + 40);
    CHECK(had_of(&g, I_COOKED_BEEF) == 4, "half a minute later: %d done", had_of(&g, I_COOKED_BEEF));
    /* an armour stand takes what you hold, and gives it back */
    CLEAR();
    world_set(w, px, y0, z2, S_STAND), world_set(w, px, y0 + 1, z2, S_STAND + 2);
    g.inv[0] = (Slot){.item = I_ARMOUR + 9, .count = 1, .wear = 5};
    press_ok(&g);
    CHECK(!g.inv[0].count && g.fixtures.n == 1 && g.fixtures.all[0].s[1].item == I_ARMOUR + 9, "a coat on a stand");
    game_draw(&g, fb, 0);
    /* a lurker's box: broken, its things go with it */
    CLEAR();
    g.player.pitch = -DEG(38);
    put_item(&g, I_BOX + 2, 1);
    press_ok(&g);
    CHECK(g.bag_open && g.chest >= 0, "it opens");
    const int its = g.chest;
    bag_close(&g);
    hold(&g, red, 2);
    press_ok(&g);
    CHECK(world_shape(w, px, y0, z2) == S_BOX + WOOL_RED && !g.bag_open && g.inv[0].count == 1, "dyed red");
    hold(&g, 0, 0);
    press_ok(&g);
    CHECK(g.chest == its, "the same things in it");
    g.chests.all[g.chest].s[4] = (Slot){.item = I_CRYSTAL, .count = 9}, g.chest_moved = 1;
    bag_close(&g);
    hold(&g, 0, 0);
    take_down(&g, px, y0, z2);
    calm(&g, none, 30);
    int box = 0;
    for (int i = 0; i < BAG_SLOTS; i++)
        box = g.inv[i].count && BOX_ITEM(g.inv[i].item) ? (int)g.inv[i].enchant : box;
    for (int i = 0; i < DROPS_MAX; i++)
        box = g.drops.d[i].alive && BOX_ITEM(g.drops.d[i].s.item) ? (int)g.drops.d[i].s.enchant : box;
    CHECK(box && !had_of(&g, I_CRYSTAL), "taken away it is one thing (%d)", box);
    g.slot = 0, g.inv[0] = (Slot){.item = I_BOX + 2, .count = 1, .enchant = (uint32_t)box & 0xFFFFFF};
    wrote = save_write(&g, buf);
    CHECK(wrote > 0 && game_load(&b, buf, wrote) == 0 && b.inv[0].enchant == (uint32_t)box, "saved in your bag");
    b.spawn_x = g.spawn_x, b.spawn_z = g.spawn_z;
    foe_yard(&b, B_GRASS, 0);                          /* (the yard was no edit) */
    b.player.pitch = -DEG(38), b.player.yaw = 0, b.slot = 0;
    press_ok(&b);
    press_ok(&b);
    CHECK(b.bag_open && b.chest >= 0 && b.chests.all[b.chest].s[4].item == I_CRYSTAL && b.chests.all[b.chest].s[4].count == 9, "put down again, all is in it (%s; open %d, chest %d of %d, slot %d, there %d, looks at %d)", b.note ? b.note : "", b.bag_open, b.chest, b.chests.n, b.slot, world_shape(&b.world, px, y0, z2), b.target.hit);
    game_free(&b);
    /* a smoker cooks food in half the time, and nothing else */
    CLEAR();
    int done[2] = {0};
    for (int k = 0; k < 2; k++) {
        world_set(w, px, y0, z2, k ? S_SMOKER : B_FURNACE);
        hold(&g, 0, 0);
        press_ok(&g);
        CHECK(g.bag_open && g.oven >= 0, "it opens");
        Slot *const o = g.furnaces.all[g.oven].s;
        o[OVEN_IN] = (Slot){.item = I_BEEF, .count = 8}, o[OVEN_FUEL] = (Slot){.item = I_COAL, .count = 1};
        calm(&g, none, 45 * 20);
        done[k] = o[OVEN_OUT].count;
        o[OVEN_IN] = (Slot){.item = I_RAW_IRON, .count = 8}, o[OVEN_FUEL] = (Slot){.item = I_COAL, .count = 4}, o[OVEN_OUT].count = 0;
        calm(&g, none, 30 * 20);
        CHECK((o[OVEN_OUT].count == 0) == k, "iron only in a furnace (%d: %d)", k, o[OVEN_OUT].count);
        o[0].count = o[1].count = o[2].count = 0;
        bag_close(&g);
        world_edit(w, px, y0, z2, B_AIR);
        CLEAR();
    }
    CHECK(done[1] >= 2 * done[0] - 1 && done[0] >= 2, "twice as quick (%d, %d)", done[0], done[1]);
    game_free(&g);
}

/* 2.4: the new things, and what version 8 of the save keeps of them. */
static void test_exploring(void)
{
    static Game g, b;
    static uint8_t buf[400000], again[400000];
    CHECK(game_init(&g, 777, MODE_SURVIVAL) == 0, "a world to explore");
    CHECK(item_stack(I_BOAT) == 1 && item_stack(I_MAP) == 1 && item_stack(I_FISH) == STACK_MAX && item_life(I_ROD) == 64 &&
          item_smelted(I_FISH) == I_COOKED_FISH && item_food(I_COOKED_FISH) > item_food(I_FISH) && !item_cube(I_BOAT) && !item_shape(I_ROD),
          "what the new things are");
    /* how they are made */
    static const struct { uint8_t item; const char *lay; uint8_t of[2]; } MADE[] = {
        {I_BOAT, "A AAAA   ", {B_PLANKS, 0}}, {I_ROD, "  A ABA B", {I_STICK, I_STRING}},
        {I_COMPASS, " A ABA A ", {I_IRON, I_SPARK_DUST}}, {I_MAP, "AAAABAAAA", {B_REEDS, I_COMPASS}}};
    for (int k = 0; k < 4; k++) {
        Slot grid[GRID_CELLS];
        memset(grid, 0, sizeof grid);
        for (int i = 0; i < GRID_CELLS; i++)
            if (MADE[k].lay[i] != ' ')
                grid[i].item = MADE[k].of[MADE[k].lay[i] - 'A'], grid[i].count = 1;
        const int q = grid_match(grid);
        CHECK(q >= 0 && RECIPES[q].item == MADE[k].item && !recipe_small(&RECIPES[q]), "a %s is made at a workbench", item_name(MADE[k].item));
    }
    /* boats, pieces of map and the treasure go through a save */
    CHECK(boats_put(&g.boats, REALM_SURFACE, FIX(12) + 5, FIX(30), FIX(-40), DEG(200)) == 0 &&
          boats_put(&g.boats, REALM_HOLLOW, FIX(-9), FIX(9), FIX(3), 0) == 1, "two boats");
    explored_free(&g.explored);
    CHECK(explored_see(&g.explored, -1, -1) == 1 && explored_see(&g.explored, -16, -16) == 0 && explored_see(&g.explored, 0, 0) == 1 &&
          explored_see(&g.explored, 30000, -30000) == 1 && g.explored.n == 3 && explored_at(&g.explored, -5, -9) &&
          !explored_at(&g.explored, -17, -1) && !explored_at(&g.explored, 5000, 5000), "pieces seen");
    g.hunt = (Hunt){.on = 1, .y = 28, .x = -300, .z = 411, .found = 2};
    const long len = save_write(&g, buf);
    SaveInfo info;
    CHECK(len == save_size(&g) && save_check(buf, len, &info) == 0 && info.version == 15 && info.boats == 2 && info.seen == 3, "saved");
    CHECK(game_load(&b, buf, len) == 0 && boats_count(&b.boats) == 2 && b.boats.b[0].x == FIX(12) + 5 && b.boats.b[0].yaw == DEG(200) &&
          b.boats.b[1].realm == REALM_HOLLOW && b.hunt.on && b.hunt.x == -300 && b.hunt.z == 411 && b.hunt.y == 28 && b.hunt.found == 2 &&
          b.explored.n == 3 && !memcmp(b.explored.t, g.explored.t, 3 * sizeof(MapTile)), "and loaded");
    CHECK(save_write(&b, again) == len && !memcmp(buf, again, (size_t)len), "saved again it is the same");
    /* a version 7 save: a version 8 one without the last parts */
    const long old = as_8(buf, len) - (4 + 2 * 16) - (4 + 3 * 132) - 16;
    memcpy(again, buf, (size_t)old);
    again[13] = '7', again[16] = (uint8_t)old, again[17] = (uint8_t)(old >> 8), again[18] = (uint8_t)(old >> 16), again[19] = 0;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 16; i++)
        h = (h ^ again[i]) * 16777619u;
    for (long i = 24; i < old; i++)
        h = (h ^ again[i]) * 16777619u;
    for (int i = 0; i < 4; i++)
        again[20 + i] = (uint8_t)(h >> 8 * i);
    game_free(&b);
    CHECK(game_load(&b, again, old) == 0 && !boats_count(&b.boats) && !b.explored.n && !b.hunt.on, "a version 7 save still loads");
    game_free(&b);
    /* every tile there is room for, and no more */
    int more = 0;
    for (int i = 0; i < MAP_TILES_MOST + 9; i++)
        more += explored_see(&g.explored, (i % 40) * 512, (3 + i / 40) * 512) < 0;
    CHECK(g.explored.n == MAP_TILES_MOST && more == 12, "the map stops growing at %d (%d refused)", g.explored.n, more);
    game_free(&g);
    CHECK(!g.explored.n && !g.explored.t, "and is given back");
}

static int far_off_of(int dx, int dz)
{
    int r = 0;
    while ((r + 1) * (r + 1) <= dx * dx + dz * dz)
        r++;
    return r;
}

/* 2.4, the boat: over deep water, off its edge, along a bank, through a save. */
static void sea(Game *g, int depth)
{
    world_clear(&g->world);
    flat_world(&g->world);
    for (int x = 0; x < WORLD_XZ; x++)
        for (int z = 0; z < WORLD_XZ; z++)
            world_set(&g->world, x, 11, z, B_STONE);
    for (int x = 32; x < 64; x++)
        for (int z = 40; z < 80; z++)
            for (int y = 11; y > 11 - depth; y--)
                world_set(&g->world, x, y, z, B_WATER);
}

static void test_boats(void)
{
    static Game g, b;
    static uint8_t buf[400000];
    const Input none = {0};
    CHECK(game_init(&g, 2718, MODE_SURVIVAL) == 0, "a world for boats");
    for (int depth = 1; depth <= 7; depth += 3) {
        sea(&g, depth);
        boats_reset(&g.boats);
        const int i = boats_put(&g.boats, REALM_SURFACE, FIX(48), FIX(12) + FIX_ONE / 2, FIX(60), 0);
        calm(&g, none, 60);
        CHECK(g.boats.b[i].y > FIX(12) - FIX_ONE / 8 && g.boats.b[i].y < FIX(12), "on water %d deep it floats (%d)", depth, g.boats.b[i].y);
        g.boats.b[i].y = FIX(30);
        calm(&g, none, 80);
        CHECK(g.boats.b[i].y > FIX(12) - FIX_ONE / 8 && g.boats.b[i].y < FIX(12), "dropped on it, it floats (%d)", g.boats.b[i].y);
        g.boats.b[i].y = FIX(12) - FIX(depth) / 2;
        calm(&g, none, 80);
        CHECK(g.boats.b[i].y > FIX(12) - FIX_ONE / 8 && g.boats.b[i].y < FIX(12), "under it, it comes up (%d)", g.boats.b[i].y);
    }
    /* put there by hand from the bank, and got into */
    boats_reset(&g.boats);
    player_place(&g.player, &g.world, FIX(48) + FIX_ONE / 2, FIX(12), FIX(39) - FIX_ONE / 4);
    g.player.yaw = 0, g.player.pitch = -DEG(35);
    hold(&g, I_BOAT, 1);
    press_ok(&g);
    CHECK(boats_count(&g.boats) == 1 && !g.inv[g.slot].count, "Enter puts the boat on the water (%s)", g.note_ms > 0 ? g.note : "");
    calm(&g, none, 1);
    CHECK(g.boats.at == 0, "and it can be aimed at");
    press_ok(&g);
    CHECK(g.boats.riding == 0, "Enter gets in");
    /* rowing: a soft start, twice as fast as running, a long glide */
    Input row = {0};
    row.move_z = 1;
    const int tired = g.tired, food = g.food;
    fix z0 = g.player.z;
    calm(&g, row, 8);
    const fix first = g.player.z - z0;
    calm(&g, row, 50);
    z0 = g.player.z;
    calm(&g, row, 10);
    const fix fast = g.player.z - z0;
    CHECK(first < fast / 2 && fast > FIX_FRAC(6, 10) * 4, "rowing: %d.%02d blocks at first, then %d.%02d in as long", first >> 16,
          (first & 0xFFFF) * 100 >> 16, fast >> 16, (fast & 0xFFFF) * 100 >> 16);
    CHECK(g.tired == tired && g.food == food && !g.player.in_water && !g.player.head_in_water && g.air_ms == AIR_MS, "sitting is no work, and dry");
    z0 = g.player.z;
    calm(&g, none, 10);
    CHECK(g.player.z - z0 > FIX_ONE / 2, "it glides on");
    /* onto the far bank: it stops there, and slides along it */
    calm(&g, row, 250);
    const fix at_bank = g.boats.b[0].z;
    CHECK(at_bank < FIX(80) && at_bank > FIX(77) && g.boats.b[0].y < FIX(12), "the bank stops it (%d)", at_bank >> 16);
    g.boats.b[0].yaw = g.player.yaw = DEG(60);
    const fix x0 = g.player.x;
    calm(&g, row, 40);
    CHECK((g.player.x - x0 > FIX(3) || x0 - g.player.x > FIX(3)), "and it slides along (%d)", (g.player.x - x0) >> 16);
    /* turning: the view with it */
    Input turn = {0};
    turn.turn_x = -1;
    const int off = (g.player.yaw - g.boats.b[0].yaw) & ANGLE_MASK, y0 = g.boats.b[0].yaw;
    calm(&g, turn, 15);
    CHECK(((g.player.yaw - g.boats.b[0].yaw) & ANGLE_MASK) == off && g.boats.b[0].yaw != y0, "it turns, and you with it");
    calm(&g, none, 200);
    static uint16_t fb[SCREEN_W * SCREEN_H];
    uint32_t k0[GAME_KEYS], k1[GAME_KEYS];
    game_picture_keys(&g, 1, k0);
    calm(&g, none, 3);
    game_picture_keys(&g, 1, k1);
    CHECK(g.boats.b[0].row == 0 && !g.boats.b[0].vx && !g.boats.b[0].vz && k0[KEY_CAMERA] == k1[KEY_CAMERA] && k0[KEY_ANIMALS] == k1[KEY_ANIMALS] &&
          k0[KEY_HUD] == k1[KEY_HUD], "left alone it lies still");
    for (int v = 0; v < CAMS; v++)
        game_draw(&g, fb, 1), game_next_view(&g), calm(&g, none, 12);
    /* saved in it, loaded in it (the sea was never dug: what is round the boat is put in the save) */
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++)
            for (int y = 9; y <= 15; y++)
                world_remember(&g.world, FLOOR(g.boats.b[0].x) + dx, y, FLOOR(g.boats.b[0].z) + dz, y < 12 ? B_WATER : B_AIR);
    const long len = save_write(&g, buf);
    CHECK(game_load(&b, buf, len) == 0 && b.boats.riding == 0 && b.player.x == b.boats.b[0].x && b.player.y == g.player.y, "a save puts you back in it");
    game_free(&b);
    /* out of it: onto the land, not into the wall or the water */
    Input down = {0};
    down.sneak = 1;
    calm(&g, down, 1);
    CHECK(g.boats.riding < 0 && !g.player.in_water && g.player.y == FIX(12), "Shift steps out onto the bank (%d)", g.player.y >> 16);
    calm(&g, none, 40);
    CHECK(g.boats.b[0].alive && !g.boats.b[0].vx, "the boat stays");
    /* far from land: into the water */
    g.boats.b[0].x = FIX(48), g.boats.b[0].z = FIX(60), g.boats.riding = 0;
    calm(&g, none, 2);
    calm(&g, down, 2);
    CHECK(g.boats.riding < 0 && g.player.in_water, "or into the water when there is none near");
    /* the water runs out from under it: it falls, no further than the ground, and you unhurt */
    sea(&g, 7);
    g.boats.b[0].x = FIX(48), g.boats.b[0].z = FIX(60), g.boats.b[0].y = FIX(12) - FIX_ONE / 16, g.boats.riding = 0;
    calm(&g, none, 2);
    const int health = g.health;
    for (int x = 32; x < 64; x++)
        for (int z = 40; z < 80; z++)
            for (int y = 5; y <= 11; y++)
                world_set(&g.world, x, y, z, B_AIR);
    calm(&g, none, 60);
    CHECK(g.boats.b[0].y == FIX(5) && g.boats.riding == 0 && g.health == health, "without water it lies on the ground (%d)", g.boats.b[0].y >> 16);
    z0 = g.boats.b[0].z;
    calm(&g, row, 25);
    CHECK(g.boats.b[0].z - z0 < FIX(2), "and hardly moves there");
    for (int x = 32; x < 64; x++)
        for (int z = 40; z < 80; z++)
            world_set(&g.world, x, 4, z, B_ICE);
    z0 = g.boats.b[0].z;
    calm(&g, row, 25);
    CHECK(g.boats.b[0].z - z0 > FIX(2), "but over ice it flies (%d)", (g.boats.b[0].z - z0) >> 16);
    boats_leave(&g);
    /* broken: three blows, not one long one; it can be picked up */
    sea(&g, 3);
    boats_reset(&g.boats), drops_reset(&g.drops, 3);
    player_place(&g.player, &g.world, FIX(48) + FIX_ONE / 2, FIX(12), FIX(39) - FIX_ONE / 4);
    g.player.yaw = 0, g.player.pitch = -DEG(35);
    boats_put(&g.boats, REALM_SURFACE, FIX(48) + FIX_ONE / 2, FIX(12), FIX(41), 0);
    calm(&g, none, 12);
    Input hit = {0};
    hit.break_held = 1;
    calm(&g, hit, 2);
    CHECK(g.boats.b[0].alive && g.boats.b[0].hits == 1, "one blow doesn't break it");
    calm(&g, hit, 25);
    int lies = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        lies += g.drops.d[i].alive && g.drops.d[i].s.item == I_BOAT;
    CHECK(!g.boats.b[0].alive && lies + inv_count(g.inv, I_BOAT) == 1, "three do, and there is the boat again");
    /* no water there: it says so and stays in your hand */
    hold(&g, I_BOAT, 1);
    g.player.yaw = DEG(180);
    calm(&g, none, 12);
    press_ok(&g);
    CHECK(!boats_count(&g.boats) && g.inv[g.slot].count == 1 && g.note_ms > 0 && strstr(g.note, "water"), "on land: \"%s\"", g.note);
    /* one too many: the first put there goes, but never yours */
    for (int i = 0; i < BOATS_MAX; i++)
        boats_put(&g.boats, REALM_SURFACE, FIX(40 + i), FIX(12), FIX(60), 0);
    g.boats.riding = 0;
    const int new = boats_put(&g.boats, REALM_SURFACE, FIX(50), FIX(12), FIX(70), 0);
    CHECK(new == 1 && boats_count(&g.boats) == BOATS_MAX, "the oldest empty one gives way (%d)", new);
    game_free(&g);
}

/* 2.4, the map: marks where you have been, whatever you carry; is drawn in parts, then stays. */
static void test_map(void)
{
    static Game g;
    static uint16_t fb[SCREEN_W * SCREEN_H], again[SCREEN_W * SCREEN_H];
    const Input none = {0};
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for the map");
    calm(&g, none, 1);
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z);
    CHECK(explored_at(&g.explored, px, pz) && explored_at(&g.explored, px - 60, pz) && !explored_at(&g.explored, px + 100, pz), "what is round you is seen, map or no map");
    const unsigned seen = g.explored.seen;
    calm(&g, none, 5);
    CHECK(g.explored.seen == seen, "once");
    hold(&g, I_MAP, 1);
    press_ok(&g);
    CHECK(g.map_open == MAP_LAND && !game_bag_still(&g), "Enter opens the map");
    int frames = 0;
    while (!game_bag_still(&g) && frames < 200)
        game_draw(&g, fb, 1), frames++;
    CHECK(frames > 3 && frames < 60, "it is all drawn after %d frames", frames);
    memcpy(again, fb, sizeof fb);
    g.map_drawn = 0;
    game_draw(&g, fb, 1);
    CHECK(!memcmp(again, fb, sizeof fb), "drawn again it is the same");
    int blue = 0, other = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        blue += (fb[i] & 31) > (fb[i] >> 11) + 4, other += (fb[i] >> 5 & 63) > 2 * (fb[i] & 31) + 8;
    CHECK(blue + other > 2000, "there is land and water on it (%d, %d)", other, blue);
    /* over it: what was drawn stays, only the rest is made; it ends where it began */
    Input right = {0}, left = {0}, out = {0}, back = {0};
    right.nav_x = 1, left.nav_x = -1, out.hotbar_delta = -1, back.back = 1;
    for (int k = 0; k < 9; k++)
        game_update(&g, &right, 40), game_draw(&g, fb, 1);
    for (int k = 0; k < 9; k++)
        game_update(&g, &left, 40), game_draw(&g, fb, 1);
    for (int k = 0; k < 100 && !game_bag_still(&g); k++)
        game_draw(&g, fb, 1);
    CHECK(!memcmp(again, fb, sizeof fb), "there and back again it is the same");
    for (int k = 0; k < 6; k++)
        game_update(&g, &out, 40);
    CHECK(g.map_zoom == 3, "minus shows more of it");
    for (int k = 0; k < 100 && !game_bag_still(&g); k++)
        game_draw(&g, fb, 1);
    CHECK(g.player.x >> 16 == px && g.player.z >> 16 == pz, "you stand still meanwhile");
    game_update(&g, &back, 40);
    CHECK(!g.map_open, "Esc closes it");
    /* far from everything, and at the edge of the world */
    g.map_open = MAP_LAND, g.map_x = -29999, g.map_z = 29999, g.map_drawn = 0;
    game_draw(&g, fb, 1);
    for (int k = 0; k < 300; k++)
        game_update(&g, &right, 40);
    CHECK(g.map_x < WORLD_LIMIT, "it ends where the world does");
    game_draw(&g, fb, 1);
    g.map_open = MAP_SHUT;
    /* the compass: the needle points at the start as seen from where you look */
    hold(&g, I_COMPASS, 1);
    player_place(&g.player, &g.world, g.spawn_x, g.player.y + FIX(8), g.spawn_z - FIX(20));      /* north of it */
    g.player.yaw = 0;
    CHECK(map_hud_key(&g) == 1, "straight ahead (%d)", (int)map_hud_key(&g));
    g.player.yaw = DEG(90);
    const int west = (int)map_hud_key(&g) - 1;
    CHECK(west == 48, "looking east it is on the right hand's other side (%d of 64)", west);
    press_ok(&g);
    CHECK(g.note_ms > 0 && strstr(g.note, "south"), "Enter tells: \"%s\"", g.note);
    hold(&g, B_DIRT, 1);
    CHECK(!map_hud_key(&g), "without one there is none");
    /* not in the Netherglow */
    hold(&g, I_MAP, 1);
    g.world.realm = REALM_HOLLOW;
    map_use(&g, I_MAP);
    CHECK(!g.map_open && strstr(g.note, "surface"), "in the Netherglow it says \"%s\"", g.note);
    g.world.realm = REALM_SURFACE;
    game_free(&g);
}

/* 2.4, fishing: thrown a good way out, a wait, a bite, a catch that comes to you. */
static void test_fishing(void)
{
    static Game g;
    const Input none = {0};
    CHECK(game_init(&g, 31337, MODE_SURVIVAL) == 0, "a world to fish in");
    sea(&g, 4);
    player_place(&g.player, &g.world, FIX(48) + FIX_ONE / 2, FIX(12), FIX(39) - FIX_ONE / 4);
    g.player.yaw = 0, g.player.pitch = -DEG(4);
    hold(&g, I_ROD, 1);
    calm(&g, none, 5);
    press_ok(&g);
    CHECK(g.fishing.state == FISH_FLIES, "Enter throws the float");
    calm(&g, none, 45);
    CHECK(g.fishing.state == FISH_WAITS && g.fishing.y == FIX(12) && g.fishing.z - g.player.z > FIX(5), "it floats %d blocks out",
          (g.fishing.z - g.player.z) >> 16);
    CHECK(g.fishing.ms > 2000 && g.fishing.ms <= 20000, "a wait of %d ms", g.fishing.ms);
    /* too early: nothing */
    press_ok(&g);
    CHECK(g.fishing.state == FISH_IN && !inv_count(g.inv, I_FISH) && !g.inv[g.slot].wear, "too early: only the float");
    int caught = 0, late = 0;
    for (int turn = 0; turn < 12; turn++) {
        drops_reset(&g.drops, (uint32_t)turn);
        memset(g.inv, 0, sizeof g.inv);
        hold(&g, I_ROD, 1);
        calm(&g, none, 6);
        press_ok(&g);
        int f = 0;
        while (g.fishing.state != FISH_BITES && f++ < 700)
            calm(&g, none, 1);
        if (g.fishing.state != FISH_BITES)
            break;
        if (turn == 11) {
            calm(&g, none, 40);
            late = g.fishing.state == FISH_WAITS && g.fishing.ms > 1000;
            press_ok(&g);
            break;
        }
        press_ok(&g);
        calm(&g, none, 60);
        int things = 0;
        for (int i = 0; i < BAG_SLOTS; i++)
            things += g.inv[i].count && i != g.slot;
        caught += things > 0;
        CHECK(g.inv[g.slot].wear == 1, "the rod wears");
    }
    CHECK(caught == 11, "11 bites, %d catches in the bag", caught);
    CHECK(late, "too late: it waits for the next");
    /* on land it lies, and comes back; it comes in when you put the rod away or walk off */
    g.player.yaw = DEG(180);
    calm(&g, none, 6);
    press_ok(&g);
    calm(&g, none, 60);
    CHECK(g.fishing.state == FISH_LIES && g.fishing.y > FIX(12) && g.fishing.y < FIX(12) + FIX_ONE / 4, "on land it lies (%d)", g.fishing.state);
    press_ok(&g);
    CHECK(g.fishing.state == FISH_IN, "and is pulled back");
    press_ok(&g);
    Input other = {0};
    other.hotbar_slot = 4;
    calm(&g, other, 1), calm(&g, none, 1);
    CHECK(g.fishing.state == FISH_IN, "another slot: the line is in");
    other.hotbar_slot = 1;
    calm(&g, other, 6);
    g.player.pitch = DEG(80);
    press_ok(&g);
    calm(&g, none, 120);
    CHECK(g.fishing.state != FISH_FLIES, "straight up it comes down again");
    fish_reset(&g.fishing);
    /* what there is to catch */
    int n[S_END] = {0}, bad = 0;
    for (uint32_t r = 0; r < 100000; r++) {
        int many, wear;
        const int item = fish_catch(r * 2654435761u, &many, &wear);
        n[item]++;
        bad += !item_valid(item) || many < 1 || many > item_stack(item) || (wear && wear >= item_life(item)) || wear < 0;
    }
    CHECK(!bad && n[I_FISH] > 51000 && n[I_FISH] < 53000 && n[I_SALMON] > 19000 && n[I_SALMON] < 21000 && n[I_PUFFER] > 12000 && n[I_PUFFER] < 14000 && n[I_TREASURE_MAP] > 800 && n[I_TREASURE_MAP] < 1200 && n[I_BOW] && n[I_CRYSTAL],
          "of 100000: %d fish, %d treasure maps, %d wrong", n[I_FISH], n[I_TREASURE_MAP], bad);
    game_free(&g);
}

/* 2.4, buried treasure: on every kind of land, a dry shore where nothing stands, and a chest there. */
static void test_hunt(void)
{
    static Game g, b;
    static uint8_t buf[600000];
    const Input none = {0};
    static const int KINDS[] = {LAND_FIRST, LAND_WIDE, LAND_RICH, LAND_LUSH};
    CHECK(game_init(&g, 424242, MODE_SURVIVAL) == 0, "a world for a treasure hunt");
    const int was = worldgen_land_kind();
    const uint32_t seed = g.world.seed;
    int found = 0, asked = 0, wrong = 0;
    for (int k = 0; k < 4; k++) {
        worldgen_set_land(KINDS[k]);
        for (int s = 0; s < 40; s++, asked++) {
            g.world.seed = 1000u + (uint32_t)s * 7919u;
            const int px = (s * 613) % 4000 - 2000, pz = (s * 977) % 4000 - 2000;
            int x, y, z;
            if (!hunt_place(&g, px, pz, (uint32_t)s, &x, &y, &z))
                continue;
            found++;
            int kind, sx, sy, sz, wet = 0;
            const int d = far_off_of(x - px, z - pz);
            for (int dz = -5; dz <= 5; dz++)
                for (int dx = -5; dx <= 5; dx++)
                    wet += worldgen_height(g.world.seed, x + dx, z + dz) < SEA_LEVEL;
            wrong += worldgen_height(g.world.seed, x, z) != y || y < SEA_LEVEL || !wet || d < HUNT_NEAR - 2 || d > 2 * HUNT_FAR + 2 ||
                     village_at(g.world.seed, x, z) || (worldgen_site(g.world.seed, x >> 6, z >> 6, &kind, &sx, &sy, &sz) && x >= sx && x < sx + 12 && z >= sz && z < sz + 12);
        }
    }
    CHECK(found >= asked * 9 / 10 && !wrong, "a shore found from %d of %d places, %d wrong", found, asked, wrong);
    g.world.seed = seed;
    worldgen_set_land(was);
    /* a map in the hand: it chooses, buries and shows; what lies there survives a save and the walk */
    memset(g.inv, 0, sizeof g.inv);
    hold(&g, I_TREASURE_MAP, 1);
    g.inv[7] = (Slot){.item = I_TREASURE_MAP, .count = 1};
    press_ok(&g);
    CHECK(g.map_open == MAP_TREASURE && g.hunt.on && g.map_x == g.hunt.x && g.map_z == g.hunt.z, "Enter: the treasure map opens on its place");
    static uint16_t fb[SCREEN_W * SCREEN_H];
    for (int k = 0; k < 100 && !game_bag_still(&g); k++)
        game_draw(&g, fb, 1);
    CHECK(fb[(14 + 98) * SCREEN_W + 14 + 146] == RGB(196, 34, 24), "with a cross at it");
    g.map_open = MAP_SHUT;
    const Hunt one = g.hunt;
    press_ok(&g);
    CHECK(g.hunt.x == one.x && g.hunt.z == one.z && g.chests.n == 1, "looking again changes nothing");
    g.map_open = MAP_SHUT;
    const long len = save_write(&g, buf);
    CHECK(len < (long)sizeof buf && game_load(&b, buf, len) == 0 && b.hunt.on && b.hunt.x == one.x, "saved and loaded");
    world_stream(&b.world, one.x, one.z, SLOTS * SLOTS);
    const int top = world_ground(&b.world, one.x, one.z);
    CHECK(world_get(&b.world, one.x, one.y, one.z) == B_CHEST && top > one.y && top <= one.y + 12, "it lies %d under the ground", top - one.y);
    /* over it: a word; dug down to and opened: the treasure */
    player_place(&b.player, &b.world, FIX(one.x) + FIX_ONE / 2, FIX(top + 1), FIX(one.z) + FIX_ONE / 2);
    calm(&b, none, 1);
    CHECK(b.note_ms > 0 && strstr(b.note, "right here"), "over it: \"%s\"", b.note_ms > 0 ? b.note : "");
    for (int y = one.y + 1; y < WORLD_H; y++)
        world_edit(&b.world, one.x, y, one.z, B_AIR);
    player_place(&b.player, &b.world, FIX(one.x) + FIX_ONE / 2, FIX(one.y + 1), FIX(one.z) + FIX_ONE / 2);
    b.player.pitch = -DEG(85);
    hold(&b, 0, 0);
    calm(&b, none, 10);
    const int maps = inv_count(b.inv, I_TREASURE_MAP), xp = b.xp;
    press_ok(&b);
    CHECK(b.bag_open && b.chest >= 0 && !b.hunt.on && b.hunt.found == 1 && b.note_ms > 0 && strstr(b.note, "treasure") && b.xp > xp,
          "opened: \"%s\"", b.note_ms > 0 ? b.note : "");
    CHECK(maps - inv_count(b.inv, I_TREASURE_MAP) == (maps > 0), "its map is used up");
    int gold = 0;
    for (int i = 0; i < CHEST_SLOTS; i++) {
        const Slot *s = &b.chests.all[b.chest].s[i];
        gold += s->count && s->item == I_GOLD ? s->count : 0;
        CHECK(!s->count || (item_valid(s->item) && s->count <= item_stack(s->item) && (!s->enchant || enchant_valid(s->item, s->enchant))), "slot %d is right", i);
    }
    CHECK(gold >= 6, "with gold in it (%d)", gold);
    b.bag_open = 0;
    /* another map: another place */
    hold(&b, I_TREASURE_MAP, 1);
    b.player.pitch = DEG(60);
    press_ok(&b);
    CHECK(b.hunt.on && (b.hunt.x != one.x || b.hunt.z != one.z) && b.hunt.found == 1, "the next map leads somewhere else");
    b.map_open = MAP_SHUT;
    /* and with nowhere to bury it nothing opens; in the Netherglow neither */
    b.hunt.on = 0, b.world.realm = REALM_HOLLOW;
    hunt_use(&b, I_TREASURE_MAP);
    CHECK(!b.map_open && !b.hunt.on && strstr(b.note, "surface"), "in the Netherglow: \"%s\"", b.note);
    b.world.realm = REALM_SURFACE;
    game_free(&b);
    game_free(&g);
    /* the wrecks' chests: a map in most of them */
    int maps_in = 0;
    for (int i = 0; i < 400; i++) {
        Slot in[CHEST_SLOTS];
        chest_loot(5, LOOT_WRECK, i * 31, 25, i * 17, in);
        for (int k = 0; k < CHEST_SLOTS; k++)
            maps_in += in[k].count && in[k].item == I_TREASURE_MAP;
    }
    CHECK(maps_in > 240 && maps_in < 320, "%d of 400 wrecks have a treasure map", maps_in);
}

/* ---- the Deeps (2.5): under the surface, sharing its lowest layers ---- */

/* somewhere in a cave with room for you at y0 .. y1 of the realm in use: 1, and it is there */
static int cave_spot(const World *w, int x0, int z0, int y0, int y1, int *px, int *py, int *pz)
{
    for (int k = 0; k < 96 * 96; k++) {
        const int x = x0 + k % 96 - 48, z = z0 + k / 96 - 48;
        for (int y = y0; y <= y1; y++)
            if (world_loaded(w, x, z) && world_get(w, x, y, z) == B_AIR && world_get(w, x, y + 1, z) == B_AIR && world_get(w, x, y + 2, z) == B_AIR &&
                block_solid(world_get(w, x, y - 1, z)) && world_underground(w, x, y + 2, z)) {
                *px = x, *py = y, *pz = z;
                return 1;
            }
    }
    return 0;
}

static void test_deeps(void)
{
    static Block low[WORLD_XZ * WORLD_XZ * DEEP_BOTH];
    static uint8_t buf[600000];
    static Game g, b;
    static uint16_t one[SCREEN_W * SCREEN_H], two[SCREEN_W * SCREEN_H];
    World *const w = &g.world;
    const Input none = {0};
    /* in every kind of land the layers both have are the same, block for block */
    for (int land = LAND_FIRST; land < LAND_KINDS; land++) {
        CHECK(game_init(&g, 4242u + (uint32_t)land, MODE_CREATIVE) == 0, "a world");
        worldgen_set_land(land);
        for (int part = 0; part < 2; part++) {
            const int x = part * 9000 - 300, z = 100 - part * 5000, x0 = (chunk_of(x) - 4) * CHUNK, z0 = (chunk_of(z) - 4) * CHUNK;
            int differ = 0, open = 0, deep_open = 0, lava = 0, water = 0, runs = 0, holes = 0;
            world_to_realm(w, REALM_SURFACE), world_forget_window(w);
            world_stream(w, x, z, SLOTS * SLOTS);
            for (int i = 0; i < 128; i++)
                for (int k = 0; k < 128; k++)
                    for (int y = 0; y < DEEP_BOTH; y++)
                        low[(i * 128 + k) * DEEP_BOTH + y] = world_get(w, x0 + i, y, z0 + k);
            world_to_realm(w, REALM_DEEPS), world_forget_window(w);
            world_stream(w, x, z, SLOTS * SLOTS);
            for (int i = 0; i < 128; i++)
                for (int k = 0; k < 128; k++) {
                    for (int y = 0; y < DEEP_BOTH; y++) {
                        const Block at = world_get(w, x0 + i, y + DEEP_UP, z0 + k);
                        differ += at != low[(i * 128 + k) * DEEP_BOTH + y];
                        open += at == B_AIR;
                    }
                    for (int y = 0; y < DEEP_UP; y++) {
                        const Block at = world_get(w, x0 + i, y, z0 + k);
                        deep_open += !block_solid(at), lava += at == B_LAVA, water += at == B_WATER;
                        /* water stands: rock or water beside it and under it */
                        if (at == B_WATER && i && k && i < 127 && k < 127)
                            runs += !(world_get(w, x0 + i + 1, y, z0 + k) != B_AIR && world_get(w, x0 + i - 1, y, z0 + k) != B_AIR &&
                                      world_get(w, x0 + i, y, z0 + k + 1) != B_AIR && world_get(w, x0 + i, y, z0 + k - 1) != B_AIR &&
                                      world_get(w, x0 + i, y - 1, z0 + k) != B_AIR);
                    }
                    holes += !block_solid(world_get(w, x0 + i, 0, z0 + k));
                }
            printf("  land %d: open %d%% of the shared layers, %d%% of the Deeps (%d lava, %d water)\n", land, open * 100 / (128 * 128 * DEEP_BOTH),
                   deep_open * 100 / (128 * 128 * DEEP_UP), lava, water);
            /* (with seed 4250 a lake lies over a mine's corner in every land since 2.5: one block of it will run when it is stirred) */
            CHECK(runs <= (land == 8) && !holes, "land %d: lakes run nowhere (%d do), and there is a floor (%d holes)", land, runs, holes);
            CHECK(!differ, "land %d: the shared layers are the same (%d blocks differ)", land, differ);
            CHECK(deep_open > 128 * 128 * DEEP_UP / 12 && deep_open < 128 * 128 * DEEP_UP * 2 / 5 && lava > 200, "caves in it");
        }
        world_to_realm(w, REALM_SURFACE);
        game_free(&g);
    }
    /* down and up again: a world with a cave that runs through */
    CHECK(game_init(&g, 777, MODE_CREATIVE) == 0, "a world to go down in");
    int x = 0, y = 0, z = 0;
    CHECK(cave_spot(w, FLOOR(g.player.x), FLOOR(g.player.z), 5, 9, &x, &y, &z), "a cave low down");
    world_stream(w, x, z, SLOTS * SLOTS);
    world_edit(w, x + 1, y, z, B_CHEST), world_edit(w, x + 1, y, z + 1, B_LANTERN), world_edit(w, x, y - 1, z, B_BRICKS);
    CHECK(chests_add(&g.chests, REALM_SURFACE, x + 1, y, z) == 0, "with a chest");
    g.chests.all[0].s[3] = (Slot){.item = I_GOLD, .count = 7};
    drops_item(&g.drops, I_IRON, 3, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2);
    boats_put(&g.boats, REALM_SURFACE, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z + 1), 0);
    player_place(&g.player, w, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
    g.player.yaw = DEG(40);
    for (int k = 0; k < 40; k++)
        g.foes.spawn_ms = g.animals.spawn_ms = -100000, game_update(&g, &none, 33);
    CHECK(w->realm == REALM_SURFACE && FLOOR(g.player.y) == y, "still on the surface's side");
    /* the picture from there and from the same place in the Deeps */
    const uint16_t dark = RGB(22, 20, 28);
    const int looks[6][2] = {{0, 0}, {60, 20}, {130, -30}, {200, 5}, {260, 40}, {320, -15}};
    for (int scale = 1; scale <= 2; scale++) {
        int differ[2] = {0, 0};
        for (int k = 0; k < 6; k++) {
            g.player.yaw = DEG(looks[k][0]), g.player.pitch = DEG(looks[k][1]);
            g.target.hit = 0;           /* (game_update looks for it again) */
            game_draw(&g, one, scale), game_draw(&g, one, scale);
            game_cross(&g, REALM_DEEPS);
            game_draw(&g, two, scale), game_draw(&g, two, scale);
            for (int i = 0; i < SCREEN_W * 200; i++)
                differ[one[i] == dark || two[i] == dark] += one[i] != two[i];
            game_cross(&g, REALM_SURFACE);
        }
        printf("  crossing at scale %d: %d pixels differ, and %d where one of the two sees past its end\n", scale, differ[0], differ[1]);
        CHECK(differ[0] < 64 /* (what hangs down from past the end) */, "you don't see it (%d pixels differ)", differ[0]);
    }
    CHECK(w->realm == REALM_SURFACE && FLOOR(g.player.y) == y && world_get(w, x + 1, y, z) == B_CHEST, "there and back");
    /* walking down: into a shaft */
    for (int k = 1; k < 9; k++)
        for (int q = y - 1; q >= 0; q--)
            world_edit(w, x, q, z, B_AIR);
    int crossed = 0, steps = 0;
    fix speed = 0;
    g.player.flying = 0;
    for (; steps < 200 && !crossed; steps++) {
        const fix vy = g.player.vy;
        g.foes.spawn_ms = g.animals.spawn_ms = -100000, game_update(&g, &none, 33);
        crossed = w->realm == REALM_DEEPS, speed = vy;
    }
    CHECK(crossed && g.player.y > FIX(DEEP_UP - 6) && g.player.y < FIX(DEEP_UP + 6) && speed < 0 && g.player.vy < speed, "fell into the Deeps in %d steps, at %d, without a stop", steps,
          FLOOR(g.player.y));
    CHECK(world_get(w, x + 1, y + DEEP_UP, z) == B_CHEST && world_get(w, x + 1, y + DEEP_UP, z + 1) == B_LANTERN && world_get(w, x, DEEP_UP, z) == B_AIR,
          "what you changed is changed here too");
    CHECK(chests_find(&g.chests, REALM_DEEPS, x + 1, y + DEEP_UP, z) == 0, "it is the same chest");
    int drops_here = 0, boats_here = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        drops_here += g.drops.d[i].alive && g.drops.d[i].realm == REALM_DEEPS;
    for (int i = 0; i < BOATS_MAX; i++)
        boats_here += g.boats.b[i].alive && g.boats.b[i].realm == REALM_DEEPS;
    CHECK(drops_here + (int)inv_count(g.inv, I_IRON) > 0 && boats_here == 1, "what lay about came along (%d, %d)", drops_here, boats_here);
    CHECK(lamps_at(&g.lamps, w, x + 1, y + DEEP_UP + 1, z + 1) > 10, "the lantern shines here (%d)", lamps_at(&g.lamps, w, x + 1, y + DEEP_UP + 1, z + 1));
    /* saved there and loaded: the same */
    world_edit(w, x + 2, 10, z, B_GLASS), world_edit(w, x + 2, DEEP_UP + 3, z, B_GLASS);
    const long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && len < (long)sizeof buf && game_load(&b, buf, len) == 0, "saved in the Deeps");
    CHECK(b.world.realm == REALM_DEEPS && b.player.y == g.player.y && world_get(&b.world, x + 2, 10, z) == B_GLASS && world_get(&b.world, x + 1, y + DEEP_UP, z) == B_CHEST,
          "and loaded there");
    CHECK(save_write(&b, buf) == len, "to the same length");
    game_cross(&b, REALM_SURFACE);
    CHECK(world_get(&b.world, x + 2, 3, z) == B_GLASS && world_get(&b.world, x + 1, y, z) == B_CHEST, "the surface has the changes of the shared layers");
    game_free(&b);
    /* up again, flying */
    g.player.flying = 1;
    Input up = {0};
    up.jump = 1;
    player_place(&g.player, w, FIX(x) + FIX_ONE / 2, FIX(DEEP_UP + 4), FIX(z) + FIX_ONE / 2);
    for (int q = DEEP_UP; q < WORLD_H; q++)
        world_edit(w, x, q, z, B_AIR);
    g.player.flying = 1;
    for (steps = 0; steps < 200 && w->realm == REALM_DEEPS; steps++)
        g.foes.spawn_ms = g.animals.spawn_ms = -100000, game_update(&g, &up, 33);
    CHECK(w->realm == REALM_SURFACE && g.player.y >= FIX(12) && g.player.y < FIX(14), "and up again in %d steps", steps);
    /* an older world: what it changed low down is changed in the Deeps too */
    {
        World *const o = &b.world;
        CHECK(game_init(&b, 99, MODE_CREATIVE) == 0, "another");
        world_remember(o, 5, 7, 9, B_GLASS), world_remember(o, 5, 20, 9, B_GLASS);
        CHECK(world_twin_edits(o) == 0 && o->realm == REALM_SURFACE, "its changes");
        world_to_realm(o, REALM_DEEPS);
        CHECK(world_edited(o, 5, 7 + DEEP_UP, 9) && !world_edited(o, 5, 20, 9) && o->n_edits == 1 && o->edits[0].n == 1, "the low one is in the Deeps");
        world_to_realm(o, REALM_SURFACE);
        game_free(&b);
    }
    game_free(&g);
}

/* 2.5: the caves' blocks, and what wakes there */
static void cave_box(Game *g, int cx, int cz)       /* a dark room of slate, 25 x 8 x 25 */
{
    World *const w = &g->world;
    for (int x = -13; x <= 13; x++)
        for (int z = -13; z <= 13; z++)
            for (int y = 19; y < WORLD_H; y++)
                world_edit(w, cx + x, y, cz + z, y > 28 && y < 33 ? B_SLATE : y > 19 && y < 28 && abs(x) < 13 && abs(z) < 13 ? B_AIR : y < 29 ? B_SLATE : B_AIR);
}

static void test_lairs(void)
{
    static Game g;
    World *const w = &g.world;
    const Input none = {0};
    CHECK(game_init(&g, 777, MODE_SURVIVAL) == 0, "a world");
    const int cx = FLOOR(g.player.x), cz = FLOOR(g.player.z);
    cave_box(&g, cx, cz);
#define STAND(X, Y, Z) player_place(&g.player, w, FIX(X) + FIX_ONE / 2, FIX(Y), FIX(Z) + FIX_ONE / 2)
#define STEP(IN) (g.foes.spawn_ms = g.animals.spawn_ms = -100000, g.food = 18, game_update(&g, (IN), 33))
    /* vines: up them with the jump key, slowly down */
    for (int y = 20; y < 28; y++)
        world_edit(w, cx, y, cz, S_VINE + (y & 1));
    STAND(cx, 20, cz);
    Input up = {0};
    up.jump = 1;
    for (int k = 0; k < 60; k++)
        STEP(&up);
    CHECK(g.player.y > FIX(23), "up a vine (to %d)", FLOOR(g.player.y));
    g.player.landed = 0, g.health = 20;
    for (int k = 0; k < 150; k++)
        STEP(&none);
    CHECK(FLOOR(g.player.y) == 20 && g.health == 20, "and down, unhurt (%d, health %d)", FLOOR(g.player.y), g.health);
    for (int y = 20; y < 28; y++)
        world_edit(w, cx, y, cz, B_AIR);
    /* a cobweb slows, and breaks a fall */
    fix far[2];
    for (int web = 0; web < 2; web++) {
        for (int k = 0; k < 4; k++)
            for (int y = 20; y < 22; y++)
                world_edit(w, cx, y, cz + k, web ? S_WEB : B_AIR);
        STAND(cx, 20, cz), g.player.yaw = 0;
        Input on = {0};
        on.move_z = 1;
        for (int k = 0; k < 15; k++)
            STEP(&on);
        far[web] = g.player.z - FIX(cz) - FIX_ONE / 2;
    }
    CHECK(far[1] > 0 && far[1] < far[0] / 2, "webs hold you (%d of %d)", (int)(far[1] >> 8), (int)(far[0] >> 8));
    g.health = 20, STAND(cx, 26, cz);
    for (int k = 0; k < 200; k++)
        STEP(&none);
    CHECK(g.health == 20 && FLOOR(g.player.y) == 20, "a fall into them does no harm (%d)", g.health);
    for (int k = 0; k < 4; k++)
        for (int y = 20; y < 22; y++)
            world_edit(w, cx, y, cz + k, B_AIR);
    /* a spike hurts more than the ground */
    int lost[2];
    for (int spike = 0; spike < 2; spike++) {
        world_edit(w, cx, 20, cz, spike ? S_DRIP + DRIP_TIP : B_AIR);
        g.health = 20, g.safe_ms = 0, STAND(cx, 25 + spike, cz), g.player.landed = 0;
        for (int k = 0; k < 80 && g.health == 20; k++)
            STEP(&none);
        lost[spike] = 20 - g.health;
    }
    CHECK(lost[1] >= lost[0] + 4, "onto dripstone: %d, onto the ground: %d", lost[1], lost[0]);
    world_edit(w, cx, 20, cz, B_AIR), g.health = 20;
    /* a cage: they come, not with torches round it, and not when it is gone */
    for (int lit = 0; lit < 3; lit++) {
        foes_reset(&g.foes, 5), caves_reset(&g.caves);
        world_edit(w, cx + 5, 20, cz + 5, lit == 2 ? B_AIR : B_CAGE);
        world_edit(w, cx + 5, 21, cz + 5, lit == 1 ? S_TORCH : B_AIR);
        STAND(cx - 8, 20, cz - 8);
        int most = 0, kind = -1;
        for (int k = 0; k < 400; k++) {
            g.health = 20, g.knocked_out = 0, STEP(&none);
            const int n = foes_count(&g.foes);
            most = n > most ? n : most;
            for (int i = 0; i < FOES_MAX && kind < 0; i++)
                kind = g.foes.f[i].alive ? g.foes.f[i].kind : -1;
        }
        CHECK(lit ? !most : most > 0 && most <= FOES_MOST && kind == caves_kind(w, cx + 5, 20, cz + 5), "%s: %d came", lit == 2 ? "no cage" : lit ? "a lit cage" : "a cage", most);
    }
    world_edit(w, cx + 5, 21, cz + 5, B_AIR);
    /* a horn: quiet while you sneak, three cries when you don't, then it comes */
    foes_reset(&g.foes, 5), caves_reset(&g.caves);
    world_edit(w, cx, 20, cz + 4, B_MURK_HORN);
    Input walks = {0};
    for (int k = 0; k < 500; k++) {
        walks.sneak = 1, walks.move_x = k / 20 & 1 ? 1 : -1;
        if (k == 0)
            STAND(cx, 20, cz);
        STEP(&walks);
    }
    CHECK(!g.caves.cries && !foes_count(&g.foes), "sneaking past it: %d cries", g.caves.cries);
    int cries = 0, woke = 0;
    walks.sneak = 0;
    for (int k = 0; k < 1200 && !woke; k++) {
        walks.move_x = k / 20 & 1 ? 1 : -1;
        const int was = g.caves.cries;
        g.health = 20, STEP(&walks);
        cries += g.caves.cries > was;
        for (int i = 0; i < FOES_MAX; i++)
            woke |= g.foes.f[i].alive && g.foes.f[i].kind == F_STONEGRIM && g.foes.f[i].cross && g.foes.f[i].hp == foe_health(&g.foes.f[i]);
    }
    CHECK(cries == HORN_CRIES - 1 && woke, "walking: %d cries, then it comes (%d)", cries, woke);
    /* it goes by what it hears */
    Foe *f = &g.foes.f[0];
    world_edit(w, cx, 20, cz + 4, B_AIR), foes_reset(&g.foes, 5), caves_reset(&g.caves);
    foes_put(&g.foes, F_STONEGRIM, FIX(cx + 10), FIX(20), FIX(cz + 10), 0), foes_wake(&g.foes, 0);
    STAND(cx - 6, 20, cz - 6);
    int heard = 0;
    for (int k = 0; k < 60; k++)
        STEP(&none), heard += k > 20 && f->seen;
    CHECK(!heard, "it doesn't hear you stand");
    walks.sneak = 0;
    for (int k = 0; k < 30; k++)
        walks.move_x = k / 8 & 1 ? 1 : -1, STEP(&walks), heard += f->seen;
    CHECK(heard, "but it hears you walk");
    for (int k = 0; k < 1600 && f->alive; k++)
        STAND(cx - 11, 20, cz - 11), STEP(&none);
    CHECK(!f->alive, "and goes when all is quiet");
#undef STAND
#undef STEP
    game_free(&g);

    /* what new worlds have down there */
    CHECK(game_init(&g, 4242, MODE_CREATIVE) == 0, "a world");
    const int X = FLOOR(g.player.x), Z = FLOOR(g.player.z);
    int kinds[4] = {0}, place[LOOTS] = {0}, px[LOOTS] = {0}, pz[LOOTS] = {0};
    for (int i = -40; i < 40; i++)
        for (int k = -40; k < 40; k++)
            kinds[worldgen_under(w->seed, X + i * 24, Z + k * 24)]++;
    printf("  caves of 6400: plain %d, lush %d, dripstone %d, dark %d\n", kinds[0], kinds[1], kinds[2], kinds[3]);
    CHECK(kinds[0] > 2600 && kinds[1] > 300 && kinds[2] > 300 && kinds[3] > 300, "all kinds of caves, the plain ones most");
    for (int x = X - 600; x < X + 600; x += 5)
        for (int z = Z - 600; z < Z + 600; z += 5)
            for (int wy = -42; wy < 0; wy += 4) {
                const int l = worldgen_under_place(w->seed, x, wy, z);
                if (l != LOOT_WILD && (!place[l] || abs(x - X) + abs(z - Z) < abs(px[l] - X) + abs(pz[l] - Z)))
                    px[l] = x, pz[l] = z;
                place[l]++;
            }
    CHECK(place[LOOT_MINE] && place[LOOT_ROOM] && place[LOOT_CITY], "mines, rooms, a city (%d, %d, %d)", place[LOOT_MINE], place[LOOT_ROOM], place[LOOT_CITY]);
    world_to_realm(w, REALM_DEEPS);
    for (int l = LOOT_MINE; l <= LOOT_CITY; l++) {
        world_forget_window(w), world_stream(w, px[l], pz[l], SLOTS * SLOTS);
        int chests = 0, cages = 0, built = 0, rails = 0, hung = 0, horns = 0;
        for (int x = px[l] - 60; x < px[l] + 60; x++)
            for (int z = pz[l] - 60; z < pz[l] + 60; z++)
                for (int y = 1; y < DEEP_UP; y++) {
                    const Block b = world_get(w, x, y, z);
                    if (b == B_AIR || b == B_SLATE || worldgen_under_place(w->seed, x, y - DEEP_UP, z) != l)
                        continue;
                    chests += b == B_CHEST, cages += b == B_CAGE, rails += shape_rail(b), horns += b == B_MURK_HORN;
                    built += b == B_COBBLE || b == B_MOSSY_BRICKS || b == B_SLATE_BRICKS || b == B_SLATE_TILES || b == B_PLANKS;
                    hung += (b == B_CHEST || shape_rail(b)) && !block_solid(world_get(w, x, y - 1, z));
                }
        printf("  %s: %d chests, %d cages, %d built, %d rails, %d horns\n", l == LOOT_MINE ? "mine" : l == LOOT_ROOM ? "room" : "city", chests, cages, built, rails, horns);
        CHECK(built > 40 && !hung && (l == LOOT_MINE ? rails > 20 : l == LOOT_ROOM ? cages == 1 && chests > 0 : chests > 1 && horns > 1), "it is all there (%d hang)", hung);
        Slot in[CHEST_SLOTS];
        int full = 0, runes = 0;
        for (int k = 0; k < 60; k++) {
            chest_loot(w->seed, l, k * 7, 5, k * 13, in);
            for (int i = 0; i < CHEST_SLOTS; i++)
                full += in[i].count > 0, runes += in[i].count && in[i].enchant;
        }
        CHECK(full > 60 * 2 && runes > (l == LOOT_MINE ? 0 : 5), "with things in its chests (%d, %d with runes)", full, runes);
    }
    /* glow squid and newts in the lakes there */
    world_to_realm(w, REALM_SURFACE);
    game_free(&g);
}

/* ---- 2.6: what falls ---- */

static int loose_count(const Game *g, int x0, int y0, int z0, int x1, int y1, int z1)
{
    int n = 0;
    for (int x = x0; x <= x1; x++)
        for (int z = z0; z <= z1; z++)
            for (int y = y0; y <= y1; y++)
                n += block_loose(world_get(&g->world, x, y, z));
    for (int i = 0; i < FALLS_MAX; i++)
        n += block_loose(g->falls.f[i].b);
    for (int i = 0; i < DROPS_MAX; i++)
        if (g->drops.d[i].alive && block_loose((Block)g->drops.d[i].s.item))
            n += g->drops.d[i].s.count;
    return n;
}

static void test_falling(void)
{
    static Game g;
    const Input none = {0};
    CHECK(game_init(&g, 777, MODE_CREATIVE) == 0, "a world for falling");
    yard_again(&g);
    g.clock_off = 1;
    const int px = FLOOR(g.player.x), py = FLOOR(g.player.y), pz = FLOOR(g.player.z);
#define AT(X, Y, Z) world_get(&g.world, px + (X), py + (Y), pz + (Z))
#define PUT(X, Y, Z, B) (world_edit(&g.world, px + (X), py + (Y), pz + (Z), (B)), game_settle(&g, px + (X), py + (Y), pz + (Z)))
    /* a stack of four on a stone, two blocks up: from the bottom, and all four lie there after */
    PUT(4, 2, 5, B_STONE);
    for (int i = 0; i < 4; i++)
        PUT(4, 3 + i, 5, i & 1 ? B_GRAVEL : B_SAND);
    calm(&g, none, 20);
    CHECK(!g.falls.n && !g.falls.waits && AT(4, 6, 5) == B_GRAVEL, "on a stone they stay");
    PUT(4, 2, 5, B_AIR);
    int most = 0, below = 1;
    for (int i = 0; i < 60; i++) {
        calm(&g, none, 1);
        most = g.falls.n > most ? g.falls.n : most;
        if (AT(4, 3, 5) == B_SAND && AT(4, 4, 5) != B_GRAVEL)
            below = 0;
    }
    CHECK(most >= 2 && below, "they fall one after another, the lowest first (%d at once)", most);
    CHECK(AT(4, 0, 5) == B_SAND && AT(4, 1, 5) == B_GRAVEL && AT(4, 2, 5) == B_SAND && AT(4, 3, 5) == B_GRAVEL && !AT(4, 4, 5) && !g.falls.n,
          "and lie as they lay (%d %d %d %d %d)", AT(4, 0, 5), AT(4, 1, 5), AT(4, 2, 5), AT(4, 3, 5), g.falls.n);
    /* what is fast stays: stone; grass under one goes, a torch breaks it */
    PUT(6, 0, 5, S_PLANT + PLANT_TUFT), PUT(6, 3, 5, B_SAND);
    calm(&g, none, 30);
    CHECK(AT(6, 0, 5) == B_SAND, "it takes the place of grass (%d)", AT(6, 0, 5));
    PUT(8, 0, 5, S_TORCH), PUT(8, 4, 5, B_RED_SAND);
    calm(&g, none, 40);
    int lies = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        lies += g.drops.d[i].alive && g.drops.d[i].s.item == B_RED_SAND;
    CHECK(AT(8, 0, 5) == S_TORCH && lies == 1, "a torch breaks it into a drop (%d, %d)", AT(8, 0, 5), lies);
    PUT(8, 0, 7, S_SLAB), PUT(8, 4, 7, B_SAND);
    calm(&g, none, 40);
    CHECK(AT(8, 0, 7) == S_SLAB && !AT(8, 1, 7) && !g.falls.n, "so does a slab");
    /* made with the land over nothing: it stays until something beside it changes */
    world_set(&g.world, px - 4, py + 3, pz + 5, B_SAND);
    calm(&g, none, 30);
    CHECK(AT(-4, 3, 5) == B_SAND, "sand that hangs from the start hangs on");
    PUT(-5, 3, 5, B_STONE);
    calm(&g, none, 30);
    CHECK(!AT(-4, 3, 5) && AT(-4, 0, 5) == B_SAND, "until it is touched");
    /* on your head: it hurts, and you stand on it */
    g.mode = MODE_SURVIVAL, g.health = HEALTH_MAX, g.safe_ms = 0;
    const fix y0 = g.player.y;
    PUT(0, 5, 0, B_GRAVEL);
    int low = HEALTH_MAX;
    for (int i = 0; i < 40; i++)
        calm(&g, none, 1), low = g.health < low ? g.health : low;
    CHECK(low == HEALTH_MAX - 2 && g.hurt_by == HURT_BLOCK && AT(0, 0, 0) == B_GRAVEL && g.player.y == y0 + FIX_ONE,
          "on your head it hurts and lifts you (%d, %d)", low, (g.player.y - y0) >> 16);
    g.mode = MODE_CREATIVE;
    /* more than there is room for wait their turn: none lost */
    yard_again(&g);
    drops_reset(&g.drops, 5);
    for (int x = 2; x < 12; x++)
        for (int z = 2; z < 12; z++)
            world_edit(&g.world, px + x, py + 5, pz + z, B_STONE), world_edit(&g.world, px + x, py + 6, pz + z, B_SAND);
    for (int x = 2; x < 12; x++)
        for (int z = 2; z < 12; z++)
            PUT(x, 5, z, B_AIR);
    most = 0;
    int least = 100;
    for (int i = 0; i < 200; i++) {
        calm(&g, none, 1);
        most = g.falls.n > most ? g.falls.n : most;
        const int n = loose_count(&g, px, py, pz, px + 14, py + 14, pz + 14);
        least = n < least ? n : least;
    }
    CHECK(most == FALLS_LOOSE && least == 100 && !g.falls.n && !g.falls.waits, "a hundred at once: %d in the air, %d left of them", most, least);
    /* dug and built at random: no block lost, none twice, and it all comes to rest */
    uint32_t r = 99;
#define R(N) (int)((r = r * 1103515245u + 12345u) >> 16) % (N)
    yard_again(&g);
    drops_reset(&g.drops, 6);
    int all = 0, wrong = 0;
    for (int i = 0; i < 3000; i++) {
        const int x = 2 + R(7), y = R(9), z = 2 + R(7);
        const Block was = AT(x, y, z);
        const int what = R(6);
        if (what < 3 && !was) {
            const Block b = what == 0 ? B_STONE : what == 1 ? B_SAND : B_GRAVEL;
            all += block_loose(b);
            PUT(x, y, z, b);
        } else if (what >= 3 && was) {
            all -= block_loose(was);
            PUT(x, y, z, B_AIR);
        }
        calm(&g, none, R(3));
        wrong += loose_count(&g, px, py, pz, px + 12, py + 14, pz + 12) != all;
    }
    calm(&g, none, 150);
    int hang = 0;
    for (int x = 0; x < 12; x++)
        for (int z = 0; z < 12; z++)
            for (int y = 1; y < 14; y++)
                hang += block_loose(AT(x, y, z)) && !AT(x, y - 1, z);
    CHECK(!wrong && !hang && !g.falls.n && !g.falls.waits && loose_count(&g, px, py, pz, px + 12, py + 14, pz + 12) == all,
          "at random: %d times a wrong number, %d hang", wrong, hang);
    /* a lit keg falls, and one that bursts throws the other */
    yard_again(&g);
    PUT(5, 6, 8, B_STONE), PUT(5, 7, 8, B_KEG);
    CHECK(falls_keg(&g.falls, FIX(px + 5) + FIX_ONE / 2, FIX(py + 7), FIX(pz + 8) + FIX_ONE / 2, KEG_MS), "a keg is lit");
    PUT(5, 7, 8, B_AIR), PUT(5, 6, 8, B_AIR);
    calm(&g, none, 40);
    const Fall *keg = 0;
    for (int i = 0; i < FALLS_MAX; i++)
        keg = g.falls.f[i].b == B_KEG ? &g.falls.f[i] : keg;
    CHECK(keg && keg->y == FIX(py), "it falls to the ground (%d)", keg ? (keg->y - FIX(py)) >> 12 : -1);
    if (keg) {
        const fix x0 = keg->x;
        falls_thrown(&g.falls, keg->x - FIX(2), keg->y, keg->z);
        calm(&g, none, 15);
        CHECK(keg->x > x0 + FIX(2), "a blast throws it (%d.%d blocks)", (keg->x - x0) >> 16, ((keg->x - x0) & 0xFFFF) * 10 >> 16);
        const int x = FLOOR(keg->x), z = FLOOR(keg->z);
        calm(&g, none, 150);
        CHECK(!g.falls.n && !world_get(&g.world, x, py - 1, z), "and then it bursts, there");
    }
    /* into the next realm: down at once, as blocks */
    yard_again(&g);
    PUT(4, 9, 4, B_SAND);
    calm(&g, none, 6);
    CHECK(g.falls.n == 1, "one in the air");
    falls_down(&g);
    CHECK(!g.falls.n && AT(4, 0, 4) == B_SAND, "set down at once");
#undef R
#undef PUT
#undef AT
    game_free(&g);
}

/* 2.6: ice, slime, beds, hay, and what a burst throws */
static void test_bounce(void)
{
    static Game g;
    const Input none = {0};
    CHECK(game_init(&g, 777, MODE_SURVIVAL) == 0, "a world to slip and bounce in");
    g.difficulty = PEACEFUL;
    /* ice: slow to start and to stop */
    fix went[2][2];
    for (int icy = 0; icy < 2; icy++) {
        yard_again(&g);
        for (int x = -1; x <= 1; x++)
            for (int z = -12; z <= 12; z++)
                put_at(&g, x, -1, z, icy ? B_PACKED_ICE : B_STONE);
        player_place(&g.player, &g.world, g.spawn_x, FIX(40), g.spawn_z - FIX(9));
        g.player.yaw = 0;
        calm(&g, none, 5);
        const fix z0 = g.player.z;
        Input go = {0};
        go.move_z = 1;
        calm(&g, go, 10);
        const fix z1 = g.player.z;
        calm(&g, go, 20);
        const fix z2 = g.player.z;
        calm(&g, none, 60);
        went[icy][0] = z1 - z0, went[icy][1] = g.player.z - z2;
        CHECK(g.player.vz == 0, "and stands still at last");
    }
    CHECK(went[1][0] < went[0][0] * 3 / 4 && went[1][1] > FIX(1) && went[0][1] < FIX_ONE / 2, "on ice: slow to start (%.2f, on stone %.2f), slides on %.2f (%.2f)",
          went[1][0] / 65536.0, went[0][0] / 65536.0, went[1][1] / 65536.0, went[0][1] / 65536.0);
    /* a fall of 12 blocks onto things */
    static const struct { int b, hurts_least, hurts_most, up_least; const char *name; } ONTO[] = {
        {B_STONE, 9, 9, 0, "stone"}, {B_SLIME, 0, 0, 7, "slime"}, {B_HAY, 0, 1, 0, "hay"}, {S_BED, 2, 4, 2, "a bed"}, {B_WATER, 0, 0, 0, "water"}};
    for (int k = 0; k < 6; k++) {
        const int sneaks = k == 5, i = sneaks ? 1 : k;
        yard_again(&g);
        for (int x = -1; x <= 1; x++)
            for (int z = -1; z <= 1; z++)
                put_at(&g, x, ONTO[i].b == S_BED ? 0 : -1, z, ONTO[i].b == S_BED && z != 0 ? S_BED + 4 : ONTO[i].b);
        const int low = ONTO[i].b == S_BED ? 41 : 40;
        player_place(&g.player, &g.world, g.spawn_x, FIX(low + 12), g.spawn_z);
        g.health = HEALTH_MAX;
        Input in = {0};
        in.sneak = sneaks;
        fix top = 0;
        int down = 0, least = HEALTH_MAX;          /* (it heals meanwhile) */
        for (int f = 0; f < 400; f++) {
            calm(&g, in, 1);
            down |= g.player.y < FIX(low) + FIX_ONE / 2;
            least = g.health < least ? g.health : least;
            if (down && g.player.y > top)
                top = g.player.y;
        }
        const int hurt = HEALTH_MAX - least, up = FLOOR(top - FIX(low));
        if (sneaks)
            CHECK(hurt >= 8 && !up, "sneaking onto slime: no bounce, and it hurts (%d, %d up)", hurt, up);
        else
            CHECK(hurt >= ONTO[i].hurts_least && hurt <= ONTO[i].hurts_most && up >= ONTO[i].up_least && (ONTO[i].up_least || !up) && g.player.on_ground + g.player.in_water,
                  "twelve blocks down onto %s: %d hurt, %d up again, then still", ONTO[i].name, hurt, up);
    }
    /* a burst throws what lies, stands and floats near it, less behind a wall */
    fix flew[2];
    for (int wall = 0; wall < 2; wall++) {
        yard_again(&g);
        drops_reset(&g.drops, 1);
        player_place(&g.player, &g.world, g.spawn_x - FIX(10), FIX(40), g.spawn_z - FIX(10));
        for (int y = 0; y < 3 && wall; y++)
            for (int z = -2; z <= 2; z++)
                put_at(&g, 2, y, z, B_OBSIDIAN);
        const Slot s = {.item = I_IRON, .count = 1};
        const fix x = g.spawn_x + FIX(4);
        drops_thing(&g.drops, &s, x, FIX(40), g.spawn_z);
        calm(&g, none, 30);
        int d = 0;
        while (d < DROPS_MAX - 1 && !g.drops.d[d].alive)
            d++;
        const fix was = g.drops.d[d].x;
        const int cow = animals_put(&g.animals, A_COW, g.spawn_x, FIX(40), g.spawn_z + FIX(5), 0), pig = animals_put(&g.animals, A_PIG, g.spawn_x, FIX(40), g.spawn_z - FIX(6), 0);
        g.animals.a[cow].hp = g.animals.a[pig].hp = 100;
        const int boat = wall ? -1 : boats_put(&g.boats, g.world.realm, g.spawn_x - FIX(4), FIX(40), g.spawn_z, 0);
        const fix bx = boat >= 0 ? g.boats.b[boat].x : 0;
        game_burst(&g, g.spawn_x, FIX(41), g.spawn_z);
        fix high = 0;
        for (int f = 0; f < 60; f++) {
            calm(&g, none, 1);
            high = g.animals.a[cow].y > high ? g.animals.a[cow].y : high;
        }
        flew[wall] = g.drops.d[d].alive ? g.drops.d[d].x - was : 0;
        if (!wall) {
            CHECK(high > FIX(40) + FIX_ONE / 5 && !g.animals.a[cow].air && g.animals.a[cow].z > g.spawn_z + FIX(6), "a cow is thrown, and lands (%.2f up, at %.2f)",
                  (high - FIX(40)) / 65536.0, (g.animals.a[cow].z - g.spawn_z) / 65536.0);
            CHECK(boat >= 0 && g.boats.b[boat].x < bx - FIX_ONE / 2, "a boat too (%.2f)", (g.boats.b[boat].x - bx) / 65536.0);
        }
        animals_reset(&g.animals, 1), boats_reset(&g.boats);
    }
    CHECK(flew[0] > FIX(1) && flew[1] < flew[0] / 2, "what lies there flies %.2f, behind a wall %.2f", flew[0] / 65536.0, flew[1] / 65536.0);
    /* items on slime and ice */
    yard_again(&g);
    for (int x = 1; x <= 9; x++)
        for (int z = -2; z <= 2; z++)
            put_at(&g, x, -1, z, B_ICE);
    drops_reset(&g.drops, 1);
    player_place(&g.player, &g.world, g.spawn_x - FIX(10), FIX(40), g.spawn_z - FIX(10));
    const Slot s = {.item = I_IRON, .count = 1};
    drops_toss(&g.drops, &s, g.spawn_x + FIX(2), FIX(41), g.spawn_z, FIX(2), 0, 0);
    calm(&g, none, 120);
    fix at = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        at = g.drops.d[i].alive ? g.drops.d[i].x - g.spawn_x : at;
    CHECK(at > FIX(5), "an item slides over ice (%.2f)", at / 65536.0);
    game_free(&g);
}

/* 2.6: rails that join, powered rails, and minecarts */
static void lay(Game *g, int dx, int dy, int dz, int item, int along_z)
{
    World *const w = &g->world;
    const int x = FLOOR(g->spawn_x) + dx, y = 40 + dy, z = FLOOR(g->spawn_z) + dz;
    world_edit(w, x, y, z, (Block)(item_shape(item) + along_z));
    rails_join(w, x, y, z);
    spark_poke(&g->spark, x, y, z);
}
static Block seen_at(const Game *g, int dx, int dy, int dz) { return world_get(&g->world, FLOOR(g->spawn_x) + dx, 40 + dy, FLOOR(g->spawn_z) + dz); }
static int cart_at(Game *g, int dx, int dz)
{
    const int i = carts_put(&g->carts, g->world.realm, FIX(FLOOR(g->spawn_x) + dx) + FIX_ONE / 2, FIX(40) + FIX_ONE / 16, FIX(FLOOR(g->spawn_z) + dz) + FIX_ONE / 2, 0);
    calm(g, (Input){0}, 1);
    return i;
}
/* every rail of the yard: its joined ends meet, and nothing it leads to is out of step */
static int rails_ok(const Game *g, int from, int to)
{
    int bad = 0;
    for (int x = from; x <= to; x++)
        for (int z = from; z <= to; z++)
            for (int y = 0; y < 4; y++) {
                const World *const w = &g->world;
                const int wx = FLOOR(g->spawn_x) + x, wy = 40 + y, wz = FLOOR(g->spawn_z) + z;
                if (!shape_rail(world_get(w, wx, wy, wz)))
                    continue;
                for (int k = 0; k < 2; k++) {
                    RailAt n, back;
                    if (rail_next(w, wx, wy, wz, k, &n))
                        bad += !rail_next(w, n.x, n.y, n.z, n.end, &back) || back.x != wx || back.y != wy || back.z != wz || back.end != k;
                }
            }
    return bad;
}

static void test_carts(void)
{
    static Game g, h;
    const Input none = {0};
    CHECK(game_init(&g, 778, MODE_SURVIVAL) == 0, "a world for carts");
    g.difficulty = PEACEFUL;
    yard_again(&g);
    player_place(&g.player, &g.world, g.spawn_x - FIX(10), FIX(40), g.spawn_z - FIX(10));
    /* a ring of 6 x 6: laid one after another it closes, with four corners */
    static const int8_t STEP[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    int x = 0, z = 0;
    for (int side = 0; side < 4; side++)
        for (int k = 0; k < 5; k++)
            lay(&g, x, 0, z, I_RAIL, side & 1), x += STEP[side][0], z += STEP[side][1];
    int bends = 0, joined = 0;
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 6; k++) {
            const Block b = seen_at(&g, i, 0, k);
            RailAt n;
            bends += b >= S_RAIL_BEND && b < S_RAIL_UP;
            for (int e = 0; e < 2 && shape_rail(b); e++)
                joined += rail_next(&g.world, FLOOR(g.spawn_x) + i, 40, FLOOR(g.spawn_z) + k, e, &n);
        }
    CHECK(bends == 4 && joined == 40, "a ring of rails closes (%d corners, %d of 40 ends joined)", bends, joined);
    /* a cart goes round and round it, never off it, with you in it looking where it goes */
    int c = cart_at(&g, 2, 0);
    CHECK(g.carts.c[c].on, "a cart on it");
    g.carts.riding = c, g.carts.c[c].go = FIX(6);
    int off = 0, turned = 0, last = g.player.yaw;
    fix least = FIX(8), far = 0;
    for (int i = 0; i < 200; i++) {
        const fix px = g.carts.c[c].x, pz = g.carts.c[c].z;
        calm(&g, none, 1);
        off += !g.carts.c[c].on;
        turned += abs(((g.player.yaw - last + DEG(180)) & ANGLE_MASK) - DEG(180)), last = g.player.yaw;
        far += fsqrt(fmul(g.carts.c[c].x - px, g.carts.c[c].x - px) + fmul(g.carts.c[c].z - pz, g.carts.c[c].z - pz));
        least = size_of(g.carts.c[c].go) < least ? size_of(g.carts.c[c].go) : least;
    }
    CHECK(!off && far > FIX(20) && turned > DEG(300) && g.player.x == g.carts.c[c].x && g.player.z == g.carts.c[c].z,
          "round it goes, and you with it (off %d, %.1f blocks, turned %d degrees)", off, far / 65536.0, turned * 360 / ANGLE_STEPS);
    Input out = {0};
    out.sneak = 1;
    calm(&g, out, 2);
    CHECK(g.carts.riding < 0 && !g.you.sits && g.player.on_ground, "Shift gets out");
    /* its speed dies away with nobody in it */
    player_place(&g.player, &g.world, g.spawn_x - FIX(10), FIX(40), g.spawn_z - FIX(10));
    g.carts.c[c].go = FIX(6);
    calm(&g, none, 500);
    CHECK(g.carts.c[c].on && !g.carts.c[c].go, "empty, it comes to rest (%.2f)", g.carts.c[c].go / 65536.0);
    /* up and down: a hill two high, laid from the left, then from the right */
    for (int from = 0; from < 2; from++) {
        yard_again(&g), carts_reset(&g.carts);
        put_at(&g, 4, 0, 0, B_STONE), put_at(&g, 5, 0, 0, B_STONE), put_at(&g, 5, 1, 0, B_STONE), put_at(&g, 6, 0, 0, B_STONE);
        static const int8_t HIGH_AT[10] = {0, 0, 0, 0, 1, 2, 1, 0, 0, 0};
        for (int i = 0; i < 10; i++) {
            const int k = from ? 9 - i : i;
            lay(&g, k, HIGH_AT[k], 0, I_RAIL, 1);
        }
        int all = 0;
        for (int k = 0; k < 10; k++)
            for (int e = 0; e < 2; e++) {
                RailAt n;
                all += rail_next(&g.world, FLOOR(g.spawn_x) + k, 40 + HIGH_AT[k], FLOOR(g.spawn_z), e, &n);
            }
        CHECK(seen_at(&g, 3, 0, 0) == S_RAIL_UP + SIDE_E && seen_at(&g, 7, 0, 0) == S_RAIL_UP + SIDE_W && all == 18, "rails climb a hill and come down (%d joined)", all);
        c = cart_at(&g, 0, 0);
        g.carts.c[c].go = FIX(8), g.carts.c[c].animal = -1;
        fix top = 0;
        for (int i = 0; i < 120; i++)
            calm(&g, none, 1), top = g.carts.c[c].y > top ? g.carts.c[c].y : top;
        CHECK(top > FIX(41), "a cart runs up it (%.2f)", (top - FIX(40)) / 65536.0);
    }
    /* let go on a slope: down, by itself */
    yard_again(&g), carts_reset(&g.carts);
    put_at(&g, 1, 0, 0, B_STONE);
    for (int k = 1; k < 9; k++)
        lay(&g, k, k == 1, 0, I_RAIL, 0);
    c = carts_put(&g.carts, g.world.realm, g.spawn_x + FIX(2), FIX(40) + FIX_ONE * 3 / 4, FIX(FLOOR(g.spawn_z)) + FIX_ONE / 2, 0);
    calm(&g, none, 60);
    CHECK(g.carts.c[c].on && g.carts.c[c].x > g.spawn_x + FIX(4), "it rolls downhill (%.2f)", (g.carts.c[c].x - g.spawn_x) / 65536.0);
    /* off the end: a box on the ground, soon still */
    g.carts.c[c].go = FIX(6);
    calm(&g, none, 90);
    CHECK(!g.carts.c[c].on && g.carts.c[c].x > g.spawn_x + FIX(9) - FIX_ONE / 2 && g.carts.c[c].x < g.spawn_x + FIX(12) && !g.carts.c[c].vx && g.carts.c[c].y == FIX(40),
          "off the end of the rails it stands (%.2f, %.2f high)", (g.carts.c[c].x - g.spawn_x) / 65536.0, (g.carts.c[c].y - FIX(40)) / 65536.0);
    /* a wall */
    yard_again(&g), carts_reset(&g.carts);
    for (int k = 0; k < 6; k++)
        lay(&g, k, 0, 0, I_RAIL, 0);
    put_at(&g, 6, 0, 0, B_STONE);
    c = cart_at(&g, 1, 0);
    g.carts.c[c].go = FIX(8);
    calm(&g, none, 60);
    CHECK(g.carts.c[c].on && !g.carts.c[c].go && g.carts.c[c].x <= g.spawn_x + FIX(6), "a wall stops it (%.2f)", (g.carts.c[c].x - g.spawn_x) / 65536.0);
    /* powered rails: 9 on each side of a block of sparks, none further; and off again without it */
    yard_again(&g), carts_reset(&g.carts);
    for (int k = -12; k <= 12; k++)
        lay(&g, k, 0, 0, I_POWER_RAIL, 0);
    put_at(&g, 0, 0, 1, B_SPARK_BLOCK), spark_poke(&g.spark, FLOOR(g.spawn_x), 40, FLOOR(g.spawn_z) + 1);
    calm(&g, none, 30);
    int on = 0, right = 1;
    for (int k = -12; k <= 12; k++)
        on += seen_at(&g, k, 0, 0) >= S_POWER_RAIL + 6, right &= (seen_at(&g, k, 0, 0) >= S_POWER_RAIL + 6) == (abs(k) <= 8);
    CHECK(on == 17 && right, "a spark runs 8 rails on (%d lit)", on);
    c = cart_at(&g, -5, 0);
    g.carts.c[c].go = FIX_ONE / 2;
    fix fastest = 0;
    for (int i = 0; i < 40; i++)
        calm(&g, none, 1), fastest = g.carts.c[c].go > fastest ? g.carts.c[c].go : fastest;
    CHECK(fastest > FIX(7), "which speed a cart up (%.2f)", fastest / 65536.0);
    calm(&g, none, 90);
    CHECK(g.carts.c[c].on && !g.carts.c[c].go && g.carts.c[c].x > g.spawn_x + FIX(8), "and without a spark they stop it (%.2f)", (g.carts.c[c].x - g.spawn_x) / 65536.0);
    put_at(&g, 0, 0, 1, B_AIR), spark_poke(&g.spark, FLOOR(g.spawn_x), 40, FLOOR(g.spawn_z) + 1);
    calm(&g, none, 30);
    on = 0;
    for (int k = -12; k <= 12; k++)
        on += seen_at(&g, k, 0, 0) >= S_POWER_RAIL + 6;
    CHECK(!on, "and the spark gone, all are dark (%d lit)", on);
    /* two of them: the one that is struck goes on */
    yard_again(&g), carts_reset(&g.carts);
    for (int k = 0; k < 14; k++)
        lay(&g, k, 0, 0, I_RAIL, 0);
    c = cart_at(&g, 1, 0);
    const int d = cart_at(&g, 5, 0);
    const fix was = g.carts.c[d].x;
    g.carts.c[c].go = FIX(7);
    calm(&g, none, 45);
    CHECK(g.carts.c[d].x > was + FIX(1) && g.carts.c[c].x < g.carts.c[d].x - FIX_ONE / 2, "one bumps the other on (%.2f)", (g.carts.c[d].x - was) / 65536.0);
    /* you walk against one */
    carts_reset(&g.carts);
    c = cart_at(&g, 5, 0);
    player_place(&g.player, &g.world, g.spawn_x + FIX(3), FIX(40), FIX(FLOOR(g.spawn_z)) + FIX_ONE / 2);
    g.player.yaw = DEG(90);
    Input go = {0};
    go.move_z = 1;
    const fix c0 = g.carts.c[c].x;
    calm(&g, go, 30);
    CHECK(g.carts.c[c].x > c0 + FIX_ONE, "you push one along (%.2f)", (g.carts.c[c].x - c0) / 65536.0);
    /* an animal gets into one that comes along, and out when you let it */
    carts_reset(&g.carts), animals_reset(&g.animals, 1);
    player_place(&g.player, &g.world, g.spawn_x - FIX(8), FIX(40), g.spawn_z - FIX(8));
    c = cart_at(&g, 1, 0);
    const int pig = animals_put(&g.animals, A_PIG, g.spawn_x + FIX(5), FIX(40), FIX(FLOOR(g.spawn_z)) + FIX_ONE / 2, 0);
    g.animals.a[pig].kept = 1;
    g.carts.c[c].go = FIX(7);
    calm(&g, none, 40);
    CHECK(g.carts.c[c].animal == pig && g.animals.a[pig].x == g.carts.c[c].x && g.animals.a[pig].rides, "a pig gets in");
    g.carts.at = c;
    CHECK(carts_use(&g, 0) && !g.animals.a[pig].rides && g.carts.c[c].animal < 0, "and is let out");
    calm(&g, none, 40);
    CHECK(size_of(g.animals.a[pig].z - g.carts.c[c].z) > FIX_ONE / 2 && !g.animals.a[pig].air, "beside it");
    /* put down with Enter, got into, struck to pieces */
    yard_again(&g), carts_reset(&g.carts), animals_reset(&g.animals, 1), drops_reset(&g.drops, 1);
    memset(g.inv, 0, sizeof g.inv);
    g.slot = 0, g.inv[0] = (Slot){.item = I_CART, .count = 1};
    for (int k = -2; k < 6; k++)
        lay(&g, 0, 0, k, I_RAIL, 1);
    player_place(&g.player, &g.world, FIX(FLOOR(g.spawn_x)) + FIX_ONE / 2, FIX(40), FIX(FLOOR(g.spawn_z)) + FIX_ONE / 2);
    g.player.yaw = 0, g.player.pitch = -DEG(35);
    Input use = {0};
    use.ok = use.place_held = 1;
    calm(&g, none, 3), calm(&g, use, 1), calm(&g, none, 3);
    CHECK(carts_count(&g.carts) == 1 && !g.inv[0].count && g.carts.at == 0, "Enter puts it on the rails (%s)", g.note_ms > 0 ? g.note : "");
    g.place_wait = 0;
    calm(&g, use, 1), calm(&g, none, 2);
    CHECK(g.carts.riding == 0, "Enter again: in it");
    go.move_z = 1;
    const fix z0 = g.carts.c[0].z;
    calm(&g, go, 30);
    CHECK(g.carts.c[0].z > z0 + FIX_ONE / 2, "a shove gets it going (%.2f)", (g.carts.c[0].z - z0) / 65536.0);
    calm(&g, out, 2);
    g.carts.at = 0;
    for (int i = 0; i < 6 && g.carts.c[0].alive; i++) {
        Input hit = {0};
        hit.break_held = 1;
        g.carts.at = 0, g.carts.c[0].hit_ms = g.carts.c[0].hit_ms ? 100 : 0;
        carts_struck(&g, &hit);
    }
    CHECK(!carts_count(&g.carts) && drops_count(&g.drops) == 1, "blows break it, and there it lies (%d carts, %d things)", carts_count(&g.carts), drops_count(&g.drops));
    /* laid and dug at random: the ends always meet, nothing hangs, and carts stay in the world */
    uint32_t seed = 5;
    int wrong = 0, lost = 0;
    for (int round = 0; round < 12; round++) {
        yard_again(&g), carts_reset(&g.carts);
        for (int i = 0; i < 160; i++) {
            seed = seed * 1103515245u + 12345u;
            const int rx = (int)(seed >> 8 & 7), rz = (int)(seed >> 12 & 7), what = (int)(seed >> 16 & 15);
            int y = 0;
            while (y < 3 && block_solid(seen_at(&g, rx, y, rz)))
                y++;
            if (what < 9 && y < 3 && !shape_rail(seen_at(&g, rx, y, rz)))
                lay(&g, rx, y, rz, what < 2 ? I_POWER_RAIL : I_RAIL, (int)(seed >> 20 & 1));
            else if (what < 11 && y < 2 && !shape_rail(seen_at(&g, rx, y, rz)))
                put_at(&g, rx, y, rz, B_STONE);
            else if (what == 11 && shape_rail(seen_at(&g, rx, y, rz)))
                put_at(&g, rx, y, rz, B_AIR);
            else if (what == 12 && carts_count(&g.carts) < 6)
                g.carts.c[cart_at(&g, rx, rz)].go = FIX(5);
            for (int k = 0; k < CARTS_MAX; k++)
                if (g.carts.c[k].alive && g.carts.c[k].on)
                    g.carts.c[k].go += (int)(seed >> 22 & 3) == k ? FIX(2) : 0;
            calm(&g, none, 2);
        }
        wrong += rails_ok(&g, 0, 7);
        for (int k = 0; k < CARTS_MAX; k++)
            lost += g.carts.c[k].alive && (g.carts.c[k].y < FIX(40) - FIX_ONE / 16 || g.carts.c[k].y > FIX(46));
    }
    CHECK(!wrong && !lost, "12 random yards: %d ends out of step, %d carts lost", wrong, lost);
    /* a save in the middle of it all: what falls goes on falling, carts run on with who is in them */
    static uint8_t buf[400000], again[400000];
    for (int round = 0; round < 3; round++) {
        yard_again(&g), carts_reset(&g.carts), animals_reset(&g.animals, 1);
        for (int k = 0; k < 12; k++)
            lay(&g, k, 0, 0, I_RAIL, 0);
        player_place(&g.player, &g.world, g.spawn_x - FIX(3), FIX(40), g.spawn_z - FIX(3));
        c = cart_at(&g, 1, 0);
        const int other = cart_at(&g, 5, 0), cow = animals_put(&g.animals, A_COW, g.carts.c[other].x, FIX(40), g.carts.c[other].z, 0);
        g.animals.a[cow].kept = 1, g.carts.c[other].animal = cow, g.animals.a[cow].rides = 1;
        g.carts.c[c].go = FIX(2), g.carts.c[other].go = FIX(2), g.carts.riding = round == 2 ? c : -1;
        for (int y = 5; y < 9; y++)
            put_at(&g, -2, y, 3, B_SAND);
        put_at(&g, -2, -1, 3, B_STONE);            /* (the yard itself isn't saved) */
        falls_poke(&g.falls, &g.world, FLOOR(g.spawn_x) - 2, 45, FLOOR(g.spawn_z) + 3);
        falls_keg(&g.falls, g.spawn_x - FIX(6), FIX(50), g.spawn_z, 9000);
        calm(&g, none, round ? 6 + 3 * round : 2);
        const long len = save_write(&g, buf);
        SaveInfo info;
        CHECK(len == save_size(&g) && save_check(buf, len, &info) == 0 && info.carts == 2 && info.falls == g.falls.n && info.falls >= 1, "saved while %ld fall", info.falls);
        CHECK(game_load(&h, buf, len) == 0 && h.falls.n == g.falls.n && h.falls.waits == g.falls.waits && carts_count(&h.carts) == 2 && (h.carts.riding >= 0) == (round == 2), "and loaded (%d wait of %d)",
              h.falls.waits, g.falls.waits);
        h.difficulty = PEACEFUL;
        const long twice = save_write(&h, again);
        CHECK(twice == len && !memcmp(buf, again, (size_t)len), "saved again it is the same");
        calm(&g, none, 30), calm(&h, none, 30);
        int carried = 0, apart = 0;
        for (int k = 0; k < CARTS_MAX; k++) {
            carried += h.carts.c[k].alive && h.carts.c[k].animal >= 0 && h.animals.a[h.carts.c[k].animal].kind == A_COW;
            apart += h.carts.c[k].alive && size_of(h.carts.c[k].x - g.carts.c[k].x) > FIX_ONE / 2;
        }
        CHECK(carried == 1 && !apart, "the cow sits in hers, and both run on as they would have (%d, %d apart: %.2f %.2f, %.2f %.2f)", carried, apart,
              (g.carts.c[0].x - g.spawn_x) / 65536.0, (h.carts.c[0].x - g.spawn_x) / 65536.0, (g.carts.c[1].x - g.spawn_x) / 65536.0, (h.carts.c[1].x - g.spawn_x) / 65536.0);
        calm(&g, none, 60), calm(&h, none, 60);
        CHECK(world_get(&h.world, FLOOR(g.spawn_x) - 2, 43, FLOOR(g.spawn_z) + 3) == B_SAND && world_get(&g.world, FLOOR(g.spawn_x) - 2, 43, FLOOR(g.spawn_z) + 3) == B_SAND && !h.falls.waits, "and the sand lies in a heap (%d still fall, %d)", h.falls.n, g.falls.n);
        /* damaged anywhere in the new parts: refused */
        int taken = 0;
        for (long i = len - 200; i < len; i++)
            buf[i] ^= 0x40, taken += save_check(buf, len, &info) == 0, buf[i] ^= 0x40;
        for (long i = 1; i < 200; i++)
            save_sum(buf, len - i), taken += save_check(buf, len - i, &info) == 0;
        CHECK(!taken, "a damaged or a short one is refused (%d)", taken);
        game_free(&h);
    }
    /* one of 2.5 still opens */
    yard_again(&g), carts_reset(&g.carts), falls_reset(&g.falls), calm(&g, none, 2);
    const long nine = as_9(buf, save_write(&g, buf));
    SaveInfo info;
    CHECK(save_check(buf, nine, &info) == 0 && info.version == 9 && game_load(&h, buf, nine) == 0 && !carts_count(&h.carts) && !h.falls.n, "a version 9 save still loads");
    game_free(&h), game_free(&g);
}

/* ---- 2.7: the way to the World's End -------------------------------------------------------- */

/* the window round (x, z) of that realm, and you there on (x, y, z) */
static void stand_in(Game *g, int realm, int x, int y, int z)
{
    world_to_realm(&g->world, realm);
    worldgen_at(&g->world, g->world.seed, x, z);
    player_place(&g->player, &g->world, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2);
    g->player.pitch = 0;
}

static void test_gate(void)
{
    static Game g, b;
    static uint8_t buf[1 << 20], again[1 << 20];
    const Input none = {0};
    const Input enter = {.place_held = 1, .ok = 1};
    CHECK(game_init(&g, 77, MODE_SURVIVAL) == 0, "a world with strongholds");
    World *const w = &g.world;
    /* where they are: apart, always the same, and all of one piece */
    int sx[8], sy[8], sz[8], n = 0;
    while (n < 8 && worldgen_stronghold(77, n, &sx[n], &sy[n], &sz[n]))
        n++;
    CHECK(n == 3, "three strongholds (%d)", n);
    for (int k = 0; k < n; k++) {
        const int far = (int)(fsqrt(FIX((sx[k] / 8) * (sx[k] / 8) + (sz[k] / 8) * (sz[k] / 8))) >> 16) * 8;
        CHECK(far >= 340 && far <= 600, "stronghold %d is %d blocks out", k, far);
        const int y = sy[k] + DEEP_UP;
        stand_in(&g, REALM_DEEPS, sx[k], y + 1, sz[k]);
        int frames = 0, eyes = 0, lava = 0, bricks = 0, chests = 0;
        for (int dx = -26; dx <= 26; dx++)
            for (int dz = -26; dz <= 26; dz++)
                for (int up = -3; up < 8; up++) {
                    const Block at = world_get(w, sx[k] + dx, y + up, sz[k] + dz);
                    frames += shape_frame(at), eyes += at == S_FRAME + 1, bricks += at == B_STONE_BRICKS, chests += at == B_CHEST;
                    lava += at == B_LAVA && abs(dx) <= 1 && abs(dz) <= 1;
                }
        CHECK(frames == 12 && eyes < 12 && lava == 9 && bricks > 500 && chests > 0, "stronghold %d: %d frames, %d eyes, %d lava, %d bricks, %d chests", k, frames, eyes, lava,
              bricks, chests);
    }
    /* the ring, filled eye by eye */
    int rx = 0, ry = -1, rz = 0;
    for (int dx = -3; dx <= 3; dx++)
        for (int dz = -3; dz <= 3; dz++)
            for (int up = -2; up < 5; up++)
                if (ry < 0 && shape_frame(world_get(w, sx[2] + dx, sy[2] + DEEP_UP + up, sz[2] + dz)))
                    rx = sx[2], ry = sy[2] + DEEP_UP + up, rz = sz[2];
    int cx = 0, cz = 0;
    CHECK(gate_ring(&g, rx + 2, ry, rz, &cx, &cz) >= 0 && cx == rx && cz == rz, "the frames are a ring round %d %d (%d %d)", rx, rz, cx, cz);
    CHECK(gate_ring(&g, rx, ry, rz, &cx, &cz) == -1, "its middle isn't of it");
    hold(&g, I_EYE, 16);
    int put = 0;
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++) {
            if (world_get(w, rx + dx, ry, rz + dz) != S_FRAME)
                continue;
            CHECK(world_get(w, rx, ry, rz) != S_GATE, "shut while a frame is empty");
            /* look down on it from over it */
            player_place(&g.player, w, FIX(rx + dx) + FIX_ONE / 2, FIX(ry + 1), FIX(rz + dz) + FIX_ONE / 2);
            g.player.pitch = -PITCH_MAX;
            calm(&g, none, 6);
            const int had = g.inv[0].count;
            calm(&g, enter, 1), calm(&g, none, 6);
            put++;
            CHECK(world_get(w, rx + dx, ry, rz + dz) == S_FRAME + 1 && g.inv[0].count == had - 1, "an eye is in frame %d %d", dx, dz);
        }
    int open = 0;
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++)
            open += world_get(w, rx + dx, ry, rz + dz) == S_GATE;
    CHECK(put && open == 9, "the gate is open after %d eyes (%d cells)", put, open);
    /* through it */
    g.player.x = FIX(rx) + FIX_ONE / 2, g.player.z = FIX(rz) + FIX_ONE / 2, g.player.y = FIX(ry + 1);
    calm(&g, none, 20);
    CHECK(w->realm == REALM_END && FLOOR(g.player.x) == END_X && FLOOR(g.player.z) == END_Z && FLOOR(g.player.y) == END_FLOOR && g.player.on_ground && g.health == HEALTH_MAX,
          "at the World's End (%d) at %d %d %d, health %d", w->realm, FLOOR(g.player.x), FLOOR(g.player.y), FLOOR(g.player.z), g.health);
    CHECK(g.player.yaw == DEG(270), "looking at the great island");
    CHECK(!game_in_ring(&g), "no rift there");
    /* saved there and loaded */
    const long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && game_load(&b, buf, len) == 0 && b.world.realm == REALM_END && save_write(&b, again) == len && !memcmp(buf, again, (size_t)len),
          "saved and loaded at the World's End");
    CHECK(world_get(&b.world, END_X, END_FLOOR - 1, END_Z) == B_OBSIDIAN, "the platform is there");
    game_free(&b);
    /* over the edge */
    for (int at = 0; at < 2; at++) {
        g.mode = at ? MODE_SURVIVAL : MODE_CREATIVE, g.player.can_fly = !at;
        stand_in(&g, REALM_END, END_X, END_FLOOR, END_Z);
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++)
                for (int y = 1; y < END_FLOOR; y++)
                    world_set(w, END_X + dx, y, END_Z + dz, B_AIR);
        player_place(&g.player, w, FIX(END_X) + FIX_ONE / 2, FIX(12), FIX(END_Z) + FIX_ONE / 2);
        drops_item(&g.drops, I_STICK, 3, FIX(END_X) + FIX_ONE / 2, FIX(5), FIX(END_Z) + FIX_ONE / 2);
        calm(&g, none, 40);
        CHECK(!drops_count(&g.drops), "what falls into the void is gone (%d)", drops_count(&g.drops));
        CHECK(at ? g.knocked_out && g.hurt_by == HURT_VOID : !g.knocked_out && FLOOR(g.player.x) == END_X, "%s", at ? "the void is the end of you" : "in creative it gives you back");
    }
    game_wake(&g);
    CHECK(w->realm == REALM_SURFACE && g.health == HEALTH_MAX && !g.knocked_out, "you wake at home (%d)", w->realm);
    /* home through a gate there, health and all kept */
    game_gate(&g);
    CHECK(w->realm == REALM_END, "and back");
    g.health = 7;
    world_edit(w, END_X, END_FLOOR, END_Z, S_GATE);
    calm(&g, none, 3);
    CHECK(w->realm == REALM_SURFACE && g.health >= 7 && g.health < 10 && size_of(g.player.x - g.spawn_x) < FIX(2), "home from the World's End, health %d", g.health);
    /* an eye thrown: it goes the right way, and comes down (or breaks) */
    int broke = 0, came = 0;
    for (int k = 0; k < 40; k++) {
        foe_yard(&g, B_STONE, 0), drops_reset(&g.drops, 1);
        hold(&g, I_EYE, 5);
        g.player.pitch = DEG(30);
        calm(&g, none, 3), calm(&g, enter, 1);
        CHECK(g.inv[0].count == 4 && g.gate.eye.ms > 0, "the eye is off");
        const Thrown e = g.gate.eye;
        int64_t best = INT64_MAX;
        int to = 0;
        for (int i = 0; i < n; i++) {
            const int64_t dx = sx[i] - FLOOR(g.player.x), dz = sz[i] - FLOOR(g.player.z);
            if (dx * dx + dz * dz < best)
                best = dx * dx + dz * dz, to = heading(FIX((int)dx), FIX((int)dz));
        }
        CHECK(size_of(turn_to(heading(e.vx, e.vz), to)) < DEG(4), "towards the nearest stronghold");
        calm(&g, none, 60);
        CHECK(!g.gate.eye.ms, "it is down");
        const int back = drops_count(&g.drops) + g.inv[0].count - 4;
        broke += !back, came += back == 1;
    }
    CHECK(broke + came == 40 && broke > 1 && broke < 20, "%d of 40 broke, %d came down", broke, came);
    /* and from very far off it still knows how far */
    for (int k = 0; k < 4; k++) {
        const int fx = k & 1 ? 21000 : -9000, fz = k & 2 ? 24000 : -21000;
        player_place(&g.player, w, FIX(fx), FIX(110), FIX(fz));
        hold(&g, I_EYE, 5);
        g.gate.eye.ms = 0, calm(&g, none, 2), g.note = 0;
        calm(&g, enter, 1);
        double best = 1e18;
        for (int i = 0; i < n; i++) {
            const double dx = sx[i] - FLOOR(g.player.x), dz = sz[i] - FLOOR(g.player.z);
            best = dx * dx + dz * dz < best ? dx * dx + dz * dz : best;
        }
        const char *const at = g.note ? strstr(g.note, "about ") : 0;
        const int said = at ? atoi(at + 6) : -1;
        CHECK(said > 0 && ((double)said - 14) * (said - 14) <= best && ((double)said + 14) * (said + 14) >= best, "from (%d, %d) it says %d blocks", fx, fz, said);
    }
    /* the corner shading on top of the world's highest block, in the last column of the maps (sang.sh sees a look past them) */
    static uint16_t high[SCREEN_W * SCREEN_H];
    g.gate.eye.ms = 0;
    stand_in(&g, REALM_SURFACE, WORLD_XZ - 1, WORLD_H - 4, WORLD_XZ - 1);
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++)
            world_edit(w, WORLD_XZ - 1 + dx, WORLD_H - 1, WORLD_XZ - 1 + dz, B_STONE);
    CHECK(world_get(w, WORLD_XZ - 1, WORLD_H - 1, WORLD_XZ - 1) == B_STONE, "a block at the very top");
    player_place(&g.player, w, FIX(WORLD_XZ - 1) + FIX_ONE / 2, FIX(WORLD_H), FIX(WORLD_XZ - 1) + FIX_ONE / 2);
    for (int k = 0; k < 8; k++) {
        g.player.pitch = DEG(-60), g.player.yaw = DEG(45 * k);
        game_draw(&g, high, 1 + (k & 1));
    }
    stand_in(&g, REALM_EMBER, 0, 30, 0);
    hold(&g, I_EYE, 5);
    calm(&g, enter, 1);
    CHECK(g.inv[0].count == 5 && !g.gate.eye.ms, "no way from the Ember");
    /* a pearl */
    world_to_realm(w, REALM_SURFACE), worldgen_at(w, w->seed, FLOOR(g.spawn_x), FLOOR(g.spawn_z));
    foe_yard(&g, B_STONE, 0);
    hold(&g, I_PEARL, 3);
    g.player.pitch = DEG(10), g.food = 5;
    calm(&g, none, 3), calm(&g, enter, 1);
    CHECK(g.gate.pearl.ms > 0 && g.inv[0].count == 2, "a pearl is off");
    calm(&g, none, 40);
    CHECK(!g.gate.pearl.ms && FLOOR(g.player.z) > FLOOR(g.spawn_z) + 8 && g.player.y >= FIX(40) && !world_in_solid(w, g.player.x, g.player.y, g.player.z) &&
          g.health == HEALTH_MAX - 5, "it took you to %d, health %d", FLOOR(g.player.z) - FLOOR(g.spawn_z), g.health);
    game_free(&g);
}

/* ---- the dragon, the ending and the wings (2.7) ---- */

static void run_for(Game *g, int ms)
{
    static const Input none;
    for (; ms > 0; ms -= 50)
        g->foes.spawn_ms = g->animals.spawn_ms = -100000, game_update(g, &none, 50);
}

static int ground_at(const World *w, int x, int z)
{
    int y = WORLD_H - 1;
    while (y > 0 && !block_solid(world_get(w, x, y, z)))
        y--;
    return y;
}

static int wings_lying(const Game *g)
{
    int n = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        n += g->drops.d[i].alive && g->drops.d[i].s.count && g->drops.d[i].s.item == I_WINGS;
    return n;
}

static void test_dragon(void)
{
    static Game g, b;
    static uint8_t buf[1 << 20], again[1 << 20];
    const Input none = {0}, strike = {.break_held = 1};
    SaveInfo info;
    CHECK(game_init(&g, 77, MODE_CREATIVE) == 0, "a world with a dragon");
    Dragon *const d = &g.dragon;
    CHECK(d->hp == DRAGON_HP && !d->broken && !d->beaten && !d->ended, "it is whole in a new world");
    run_for(&g, 1000);
    CHECK(!dragon_here(&g) && d->hp == DRAGON_HP, "it isn't under the open sky");

    /* its round: it stays about the middle, out of the pillars, and comes down now and then */
    stand_in(&g, REALM_END, 40, 29, 0);
    g.player.flying = 1;
    dragon_arrive(&g);
    int low = 999, high = 0, wide = 0, inside = 0, sat = 0, swoops = 0;
    for (int i = 0; i < 20 * 150; i++) {
        run_for(&g, 50);
        const int x = FLOOR(d->x), y = FLOOR(d->y), z = FLOOR(d->z), r2 = x * x + z * z;
        low = y < low ? y : low, high = y > high ? y : high, wide = r2 > wide ? r2 : wide;
        inside += block_solid(world_get(&g.world, x, y, z)), sat += d->mode == D_PERCH, swoops += d->mode == D_SWOOP;
    }
    printf("   dragon: y %d..%d, out to %d, %d of 3000 steps in a block, sat for %d\n", low, high, (int)fsqrt(FIX(wide)) >> 16, inside, sat);
    CHECK(low >= END_FLOOR + 3 && high < 60, "it stays between the ground and the top (%d..%d)", low, high);
    CHECK(wide < 34 * 34, "it stays about the fountain");
    CHECK(inside == 0, "it never flies through anything (%d)", inside);
    CHECK(sat > 100, "it comes down to the fountain (%d)", sat);
    CHECK(swoops == 0 && g.health == HEALTH_MAX, "it leaves a creative player be");

    /* the crystals heal it, until they are gone */
    dragon_arrive(&g), d->hp = 100;
    run_for(&g, 10000);
    CHECK(d->hp > 110 && d->hp <= 121, "crystals heal it (%d)", d->hp);
    for (int i = 0; i < END_PILLARS; i++) {
        int x, y, z;
        worldgen_end_pillar(g.world.seed, i, &x, &y, &z);
        CHECK(world_get(&g.world, x, y - 1, z) == B_BEDROCK, "a crystal's foot");
        d->mode = D_CIRCLE, d->ms = 9000, d->x = d->z = 0, d->y = FIX(50);
        if (i & 1) {                                /* one by a blow, one by an arrow */
            player_place(&g.player, &g.world, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) - FIX(1) - FIX_ONE / 2);
            g.player.flying = 1, g.player.yaw = 0, g.player.pitch = -DEG(10);
            run_for(&g, 100);
            CHECK(d->at == 3 + i, "you aim at crystal %d (%d)", i, d->at);
            game_update(&g, &strike, 50);
        } else {
            player_place(&g.player, &g.world, FIX(x + 30), FIX(y + 2), FIX(z));
            g.player.flying = 1;
            Arrow *const a = &g.arrows.a[0];
            *a = (Arrow){.x = FIX(x) + FIX_ONE / 2, .y = FIX(y + 1), .z = FIX(z - 8), .vz = FIX(24), .ms = 4000, .points = 6};
            for (int k = 0; k < 14 && !(d->broken >> i & 1); k++)
                game_update(&g, &none, 50);
        }
        CHECK(d->broken >> i & 1, "crystal %d bursts", i);
        run_for(&g, 500);
    }
    CHECK(d->broken == 0xFF, "all of them are gone");
    d->hp = 100, run_for(&g, 5000);
    CHECK(d->hp == 100, "nothing heals it now");

    /* arrows: they bite as it flies, and glance off it as it sits */
    for (int sits = 0; sits < 2; sits++) {
        dragon_arrive(&g), d->mode = sits ? D_PERCH : D_CIRCLE, d->ms = 9000, d->hp = 100;
        if (sits)
            d->x = d->z = FIX_ONE / 2, d->y = FIX(END_FLOOR + 5) + FIX_ONE / 2;
        g.arrows.a[0] = (Arrow){.x = d->x - FIX(1), .y = d->y, .z = d->z + FIX(3), .vz = -FIX(24), .vx = FIX(8), .ms = 4000, .points = 8};
        for (int k = 0; k < 6; k++)
            game_update(&g, &none, 50);
        CHECK(sits ? d->hp == 100 : d->hp == 97, "an arrow in its side (%d: %d)", sits, d->hp);
    }

    /* survival: it swoops and breathes; peaceful: it doesn't */
    for (int peace = 0; peace < 2; peace++) {
        game_free(&g);
        CHECK(game_init(&g, 78, MODE_SURVIVAL) == 0, "a fight");
        g.difficulty = peace ? PEACEFUL : NORMAL;
        int hit_by[2] = {0, 0}, thrown = 0;
        for (int k = 0; k < 2; k++) {
            const int x = k ? 5 : 14, z = k ? 1 : 2;
            stand_in(&g, REALM_END, x, 40, z);
            stand_in(&g, REALM_END, x, ground_at(&g.world, x, z) + 1, z);
            dragon_arrive(&g), d->ms = 100;
            if (k)
                d->mode = D_PERCH, d->ms = 9000, d->x = d->z = FIX_ONE / 2, d->y = FIX(END_FLOOR + 5) + FIX_ONE / 2, d->yaw = DEG(90);
            g.health = HEALTH_MAX, g.hurt_rest = 0, g.knocked_out = 0;
            for (int t = 0; t < 20 * 8 && g.health == HEALTH_MAX; t++)
                run_for(&g, 50);
            hit_by[k] = HEALTH_MAX - g.health, thrown |= g.player.vy > 0 || g.player.vx || g.player.vz;
        }
        printf("   %s: a swoop %d, its breath %d\n", peace ? "peaceful" : "survival", hit_by[0], hit_by[1]);
        if (!peace) {                               /* and you reach its head from the ground */
            fix head_x = FIX(3);
            int reached = 0;
            for (int x = 3; x < 8; x++) {
                stand_in(&g, REALM_END, x, ground_at(&g.world, x, 0) + 1, 0);
                dragon_arrive(&g), d->mode = D_PERCH, d->ms = 9000, d->x = d->z = FIX_ONE / 2, d->y = FIX(END_FLOOR + 5), d->yaw = DEG(90), d->rest_ms = 5000;
                g.player.yaw = DEG(270), g.player.pitch = DEG(20), g.health = HEALTH_MAX, g.knocked_out = 0;
                run_for(&g, 100);
                reached += d->at == 2, head_x = d->at == 2 ? FIX(x) : head_x;
            }
            CHECK(reached >= 2, "its head is within reach (%d places)", reached);
            stand_in(&g, REALM_END, FLOOR(head_x), ground_at(&g.world, FLOOR(head_x), 0) + 1, 0);
            g.player.yaw = DEG(270), g.player.pitch = DEG(20), d->hp = 100, g.inv[0] = (Slot){.item = I_IRON_SWORD, .count = 1}, g.slot = 0, g.strike_ms = 0, g.break_wait = 0;
            run_for(&g, 50), game_update(&g, &strike, 50);
            CHECK(d->hp < 97 && d->hp > 85, "a sword at its head (%d)", d->hp);
        }
        CHECK(peace ? !hit_by[0] && !hit_by[1] : hit_by[0] >= 6 && hit_by[1] >= 3 && thrown, "what it does to you (%d %d)", hit_by[0], hit_by[1]);
    }
    g.difficulty = NORMAL, g.health = HEALTH_MAX;

    /* saved half way, and read back; and what is wrong is refused */
    d->hp = 63, d->broken = 0x25, g.health = HEALTH_MAX, g.knocked_out = 0;
    long len = save_write(&g, buf);
    CHECK(len > 0 && !save_check(buf, len, &info) && info.version == 15 && info.dragon == 63 && info.broken == 0x25 && !info.beaten, "saved half way");
    CHECK(game_load(&b, buf, len) == 0 && b.dragon.hp == 63 && b.dragon.broken == 0x25 && dragon_here(&b) && b.dragon.mode == D_CIRCLE, "and loaded");
    CHECK(save_write(&b, again) == len && !memcmp(buf, again, (size_t)len), "the same again");
    game_free(&b);

    /* its end: it rises, falls to bits, and leaves the way home, an egg and wings */
    d->mode = D_PERCH, d->ms = 9000, d->x = d->z = FIX_ONE / 2, d->y = FIX(END_FLOOR + 5) + FIX_ONE / 2, d->hp = 3, d->broken = 0xFF;
    player_place(&g.player, &g.world, FIX(8), FIX(ground_at(&g.world, 8, 0) + 1), FIX_ONE / 2);
    dragon_blast(&g, d->x, d->y, d->z);
    CHECK(d->mode == D_DYING && d->hp == 0 && !d->beaten, "it is beaten");
    len = save_write(&g, buf);
    CHECK(game_load(&b, buf, len) == 0 && b.dragon.mode == D_DYING, "saved as it falls: it falls again");
    run_for(&b, 8000);
    CHECK(b.dragon.beaten, "and is gone there too");
    game_free(&b);
    g.health = HEALTH_MAX;
    run_for(&g, 8000);
    CHECK(d->beaten && !dragon_here(&g), "it is gone");
    CHECK(world_get(&g.world, 0, END_FLOOR + 4, 0) == S_EGG, "the egg on its post");
    int gate = 0;
    for (int x = -3; x <= 3; x++)
        for (int z = -3; z <= 3; z++)
            gate += world_get(&g.world, x, END_FLOOR, z) == S_GATE;
    CHECK(gate == 20, "the way home (%d)", gate);
    int have = wings_lying(&g);
    for (int i = 0; i < BAG_SLOTS; i++)
        have += g.inv[i].count && g.inv[i].item == I_WINGS;
    CHECK(have == 0 && world_get(&g.world, 0, worldgen_end_floor(g.world.seed, 0, -37), -37) == S_GATE, "no wings here: a way on to where they are (%d)", have);
    CHECK(g.xp > 3000, "and experience");

    /* home, with the ending the first time; Enter closes it, but not at once */
    static uint16_t fb[SCREEN_W * SCREEN_H];
    for (int time = 0; time < 2; time++) {
        g.travelling = 0, g.rift_armed = 1, g.knocked_out = 0, g.health = HEALTH_MAX;
        player_place(&g.player, &g.world, FIX(1) + FIX_ONE / 2, FIX(END_FLOOR), FIX_ONE / 2);
        for (int i = 0; i < 100 && g.world.realm == REALM_END; i++)
            run_for(&g, 50), game_draw(&g, fb, 2);
        CHECK(g.world.realm == REALM_SURFACE, "through the gate, home");
        CHECK((g.ending != 0) == (time == 0) && d->ended, "the ending, once (%d)", time);
        if (!time) {
            const fix y = g.player.y;
            game_draw(&g, fb, 1);
            const Input ok = {.ok = 1};
            game_update(&g, &ok, 50);
            CHECK(g.ending, "not closed at once");
            run_for(&g, 20000), game_draw(&g, fb, 1);
            CHECK(g.ending && g.player.y == y && g.health == HEALTH_MAX, "the world waits");
            game_update(&g, &ok, 50);
            CHECK(!g.ending, "Enter goes on");
            g.ending = 1, run_for(&g, 60000);
            CHECK(!g.ending, "or it ends by itself");
            len = save_write(&g, buf);
            CHECK(game_load(&b, buf, len) == 0 && b.dragon.beaten && b.dragon.ended && !b.ending, "saved");
            game_free(&b);
            stand_in(&g, REALM_END, 8, END_FLOOR + 2, 0), dragon_arrive(&g);
            run_for(&g, 3000);
            CHECK(!dragon_here(&g), "it doesn't come back");
        }
    }
    for (int k = 0; k < 5; k++) {                   /* health and flags that can't be */
        static const uint8_t bad[5][2] = {{201, 0}, {0, 1}, {200, 2}, {200, 4}, {255, 3}};
        len = save_write(&g, buf);
        long at = -1;
        for (long i = SAVE_HEAD; i < len - 3 && at < 0; i++)            /* (its three bytes: 200 lost, none left, 3) */
            if (buf[i] == 200 && buf[i + 1] == 0xFF && buf[i + 2] == 3)
                at = i;
        CHECK(at > 0, "where it is saved");
        buf[at] = bad[k][0], buf[at + 2] = bad[k][1], save_sum(buf, len);
        CHECK(save_check(buf, len, &info) != 0, "refused: %d %d", bad[k][0], bad[k][1]);
    }
    game_free(&g);

    /* a world of 2.6: its dragon waits, whole */
    CHECK(game_init(&g, 79, MODE_SURVIVAL) == 0, "an older world");
    len = as_10(buf, save_write(&g, buf));
    CHECK(!save_check(buf, len, &info) && info.version == 10 && info.dragon == DRAGON_HP, "version 10 is read");
    CHECK(game_load(&b, buf, len) == 0 && b.dragon.hp == DRAGON_HP && !b.dragon.broken && !b.dragon.beaten, "whole");
    game_free(&b);

    /* wings: jump in a fall and they carry you, gently; without them you just fall */
    fix far[2];
    for (int k = 0; k < 2; k++) {
        stand_in(&g, REALM_SURFACE, 0, 62, 0);
        g.worn[1] = k ? (Slot){.item = I_WINGS, .count = 1} : (Slot){0};
        g.player.flying = 0, g.player.yaw = DEG(90), g.player.pitch = -DEG(8), g.health = HEALTH_MAX, g.knocked_out = 0;
        const fix x0 = g.player.x;
        run_for(&g, 400);
        const Input jump = {.jump = 1};
        game_update(&g, &jump, 50);
        CHECK(g.player.gliding == k, "wings open: %d", k);
        int t = 0;
        for (; t < 400 && !g.player.on_ground && !g.player.in_water; t++)
            run_for(&g, 50);
        far[k] = g.player.x - x0;
        run_for(&g, 50);
        CHECK(!g.player.gliding, "they close where you land");
        if (k)
            CHECK(g.health == HEALTH_MAX && g.worn[1].wear > 0, "gently (%d, worn %d)", g.health, g.worn[1].wear);
        printf("   %s: %d blocks on in %d ms\n", k ? "wings" : "none", FLOOR(far[k]), t * 50);
    }
    CHECK(far[1] > FIX(40) && far[0] < FIX(4), "they carry you");
    stand_in(&g, REALM_SURFACE, 0, 62, 0);              /* straight down they don't save you */
    g.player.flying = 0, g.player.pitch = -DEG(89), g.health = HEALTH_MAX, g.knocked_out = 0, g.worn[1] = (Slot){.item = I_WINGS, .count = 1};
    world_edit(&g.world, 0, 5, 0, B_STONE);
    run_for(&g, 400);
    const Input jump = {.jump = 1};
    game_update(&g, &jump, 50);
    for (int t = 0; t < 400 && !g.player.on_ground && !g.player.in_water; t++)
        run_for(&g, 50);
    CHECK(g.player.in_water || g.health < HEALTH_MAX, "a dive still hurts (%d)", g.health);
    game_free(&g);
}

/* ---- 2.8: potions, the brewing stand, a shield and a crossbow -------------------------------- */

static Slot bottle_of(int item, int brew, int variant) { return (Slot){.item = (Item)(item + brew), .count = 1, .enchant = (uint8_t)variant}; }

static void test_brewing(void)
{
    static Game g, b;
    static uint8_t buf[600000];
    static uint16_t fb[SCREEN_W * SCREEN_H];
    const Input none = {0};
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to brew in");
    World *w = &g.world;
    yard_again(&g);
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z);

    /* what comes of what: every thing in every bottle is a valid one, and each brew can be reached from water */
    Slot known[200];
    int n = 1, wrong = 0;
    known[0] = bottle_of(I_POTION, BREW_WATER, 0);
    for (int i = 0; i < n; i++)
        for (int with = 1; with < I_END; with++) {
            Slot to;
            if (!item_valid(with) || !brew_makes(&known[i], with, &to))
                continue;
            wrong += !item_valid(to.item) || !enchant_valid(to.item, to.enchant) || !brew_goes_in(with) || to.count != 1;
            int k = 0;
            while (k < n && memcmp(&known[k], &to, sizeof to))
                k++;
            if (k == n && n < 200)
                known[n++] = to;
        }
    int have[BREWS] = {0}, deepest = 0;
    for (int i = 0; i < n; i++)
        have[item_brew(known[i].item)] |= 1 << (known[i].enchant + 4 * item_splash(known[i].item));
    for (int k = 0; k < BREWS; k++) {
        CHECK((have[k] & 0x11) == 0x11, "%s can be brewed, and thrown", item_name(I_POTION + k));
        for (int v = 1; v < 3; v++)
            wrong += !!(have[k] & 1 << v) != !!brew_can(k, v), deepest += !!(have[k] & 1 << v);
    }
    CHECK(!wrong && deepest > 15, "%d bottles in all, %d wrong", n, wrong);
    Slot no;
    const Slot stone = {.item = B_STONE, .count = 1};
    CHECK(!brew_makes(&stone, I_WART, &no) && !brew_makes(&(Slot){0}, I_WART, &no), "nothing else is brewed");
    CHECK(!brew_makes(&known[0], I_SUGAR, &no), "sugar in water makes nothing: wart goes first");

    /* the stand by hand: put down, opened, filled, and it brews: 20 s each, 20 of them out of one powder */
    world_set(w, px, 40, pz + 2, B_STONE);
    look_at(&g, 0, 0, 2);
    hold(&g, I_BREWER, 1);
    g.player.pitch = -DEG(38), calm(&g, none, 1);
    press_ok(&g);
    int bx = 0, by = -1, bz = 0;
    for (int k = 0; k < 5 * 5 * 4; k++)
        if (shape_brewer(world_get(w, px + k % 5 - 2, 40 + k / 25, pz + k / 5 % 5)))
            bx = k % 5 - 2, by = k / 25, bz = k / 5 % 5;
    CHECK(by >= 0 && !g.inv[0].count, "the stand stands");
    look_at(&g, bx, by, bz);
    press_ok(&g);
    CHECK(g.bag_open && g.stand >= 0 && g.brewers.n == 1, "and opens");
    Brewer *s = &g.brewers.all[0];
    for (int k = 0; k < 3; k++)
        g.inv[k] = bottle_of(I_POTION, BREW_WATER, 0);
    g.inv[3] = (Slot){.item = I_WART, .count = 5}, g.inv[4] = (Slot){.item = I_EMBER_POWDER, .count = 2}, g.inv[5] = (Slot){.item = B_STONE, .count = 3};
    const Input times = {.block_delta = 1};
    for (int k = 0; k < 6; k++) {
        g.bag_cur = BAG_AT_SLOTS + 27 + k;
        press(&g, times);
        game_draw(&g, fb, 2);
    }
    CHECK(s->s[0].count && s->s[1].count && s->s[2].count && s->s[BREW_IN].item == I_WART && s->s[BREW_IN].count == 5 && s->fuel == BREW_FUEL_FOR - 1 && g.inv[5].count == 3,
          "sent across, stone not (%d %d)", s->s[BREW_IN].count, s->fuel);
    CHECK(world_get(w, px + bx, 40 + by, pz + bz) == S_BREWER + 7, "three bottles are to be seen in it");
    calm(&g, none, 200), press(&g, none);
    CHECK(s->ms > 0 && item_brew(s->s[0].item) == BREW_WATER, "half way nothing has changed");
    calm(&g, none, 210);
    CHECK(!s->ms && item_brew(s->s[0].item) == BREW_BITTER && item_brew(s->s[2].item) == BREW_BITTER && s->s[BREW_IN].count == 4, "bitter brew, one wart gone (%d ms)", s->ms);
    CHECK(s->fuel == BREW_FUEL_FOR - 1, "and wart in bitter brew uses no fuel");
    /* everything its cursor can reach */
    int seen[BAG_AT_END] = {0}, reached = 0;
    g.bag_cur = BAG_AT_SLOTS, seen[BAG_AT_SLOTS] = 1;
    for (int grew = 1; grew;) {
        grew = 0;
        for (int c = 0; c < BAG_AT_END; c++)
            for (int d = 0; seen[c] && d < 4; d++) {
                const Input to = {.nav_x = d == 0 ? 1 : d == 1 ? -1 : 0, .nav_y = d == 2 ? 1 : d == 3 ? -1 : 0};
                g.bag_cur = c, press(&g, to);
                if (!seen[g.bag_cur])
                    seen[g.bag_cur] = 1, grew = 1;
            }
    }
    for (int c = 0; c < BAG_AT_END; c++)
        reached += seen[c], wrong += seen[c] && c < BAG_AT_STAND && (c < BAG_AT_SLOTS || c >= BAG_AT_GRID);
    CHECK(reached == BAG_SLOTS + BREW_SLOTS && !wrong, "the cursor reaches %d boxes", reached);
    /* a potion under way, saved and read again: the same bytes */
    s->s[BREW_IN] = (Slot){.item = I_SUGAR, .count = 2};
    calm(&g, none, 100);
    CHECK(s->ms > 0, "sugar goes in");
    bag_close(&g);
    CHECK(g.stand < 0 && !g.bag_open, "closed");
    fx_add(&g.fx, FX_NIGHT, 1, 99000), fx_add(&g.fx, FX_LEAP, 2, 5000);
    g.worn[WORN_ARM] = (Slot){.item = I_SHIELD, .count = 1, .wear = 12};
    g.inv[7] = bottle_of(I_SPLASH, BREW_POISON, BREW_LONG);
    SaveInfo info;
    long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && !save_check(buf, len, &info) && info.version == 15 && info.stands == 1, "saved");
    CHECK(game_load(&b, buf, len) == 0 && b.brewers.n == 1 && b.brewers.all[0].ms == s->ms && b.brewers.all[0].fuel == s->fuel &&
          !memcmp(b.brewers.all[0].s, s->s, sizeof s->s) && b.fx.ms[FX_NIGHT] == g.fx.ms[FX_NIGHT] && b.fx.level[FX_LEAP] == 2 && b.worn[WORN_ARM].wear == 12 &&
          b.inv[7].enchant == BREW_LONG, "and all of it is back");
    static uint8_t again[600000];
    CHECK(save_write(&b, again) == len && !memcmp(buf, again, (size_t)len), "saving it again gives the same bytes");
    game_free(&b);
    /* what can't be is refused, its sum right */
    const long tail = len - parts_14(buf, len) - 8 - (long)(16 + 6 * BREW_SLOTS) - 4 - 8 * EFFECTS_12;
    static const struct { int at; uint8_t v; } BAD[] = {{4, 3}, {3, 0x7F}, {4, 0}, {8 * EFFECTS_12, 2}, {8 * EFFECTS_12 + 4 + 9, 9}, {8 * EFFECTS_12 + 4 + 10, 21},
                                                        {8 * EFFECTS_12 + 4 + 11, 1}, {8 * EFFECTS_12 + 4 + 15, 0x10}, {8 * EFFECTS_12 + 4 + 16, 0}};
    fx_add(&g.fx, FX_SWIFT, 1, 60000);
    len = save_write(&g, buf);
    CHECK(!save_check(buf, len, &info), "right as it is");
    for (int k = 0; k < (int)(sizeof BAD / sizeof *BAD); k++) {
        const uint8_t was = buf[tail + BAD[k].at];
        buf[tail + BAD[k].at] = BAD[k].v, save_sum(buf, len);
        CHECK(save_check(buf, len, &info) != 0, "refused: byte %d", BAD[k].at);
        buf[tail + BAD[k].at] = was, save_sum(buf, len);
        CHECK(!save_check(buf, len, &info), "and right again");
    }
    int taken = 0;
    for (long i = 1; i < 200; i++)
        save_sum(buf, len - i), taken += save_check(buf, len - i, &info) == 0;
    CHECK(!taken, "a short one is refused (%d)", taken);
    /* on its own it goes on; broken, all of it falls out */
    calm(&g, none, 420);
    CHECK(item_brew(g.brewers.all[0].s[1].item) == BREW_SWIFT, "it brewed with nobody at it: %s", item_name(g.brewers.all[0].s[1].item));
    look_at(&g, bx, by, bz);
    hold(&g, I_IRON_PICK, 1);
    drops_reset(&g.drops, 1);
    const Input dig = {.break_held = 1};
    for (int t = 0; t < 100 && shape_brewer(world_get(w, px + bx, 40 + by, pz + bz)); t++)
        calm(&g, dig, 1);
    int out = 0, stand = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        if (g.drops.d[i].alive)
            out += item_potion(g.drops.d[i].s.item), stand += g.drops.d[i].s.item == I_BREWER;
    for (int i = 0; i < BAG_SLOTS; i++)
        out += item_potion(g.inv[i].item) && g.inv[i].count, stand += g.inv[i].item == I_BREWER && g.inv[i].count;
    CHECK(out == 3 && stand == 1 && !g.brewers.n, "broken, three bottles and the stand (%d, %d)", out, stand);

    /* a world of 2.7 opens: nothing on your arm, no stands */
    g.worn[WORN_ARM] = (Slot){0}, fx_clear(&g.fx), memset(g.inv, 0, sizeof g.inv), drops_reset(&g.drops, 1);
    g.worn[3] = (Slot){.item = I_ARMOUR + 3, .count = 1};
    len = as_11(buf, save_write(&g, buf));
    CHECK(!save_check(buf, len, &info) && info.version == 11 && game_load(&b, buf, len) == 0 && b.worn[3].count && !b.worn[WORN_ARM].count && !b.brewers.n, "version 11 still loads");
    game_free(&b);

    /* wart: on ash sand alone, and it grows there in the dark */
    yard_again(&g);
    world_set(w, px, 39, pz + 2, B_ASH_SAND);
    hold(&g, I_WART, 3);
    look_at(&g, 1, -1, 2), press_ok(&g);
    CHECK(g.inv[0].count == 3, "not on stone: %s", g.note);
    look_at(&g, 0, -1, 2), press_ok(&g);
    CHECK(g.inv[0].count == 2 && world_get(w, px, 40, pz + 2) == S_WART, "on ash sand");
    int grew = 0;
    for (int t = 0; t < 40000 && !grew; t++)
        growth_update(&g.growth, w, px, pz, 0, 1000), grew = world_get(w, px, 40, pz + 2) == S_WART + WART_STAGES - 1;
    CHECK(grew, "it grows");
    memset(g.inv, 0, sizeof g.inv), drops_reset(&g.drops, 1);
    look_at(&g, 0, 0, 2);
    calm(&g, dig, 10), calm(&g, none, 40);
    CHECK(had_of(&g, I_WART) >= 2 && had_of(&g, I_WART) <= 4, "ripe it leaves %d", had_of(&g, I_WART));

    /* a bottle in water */
    yard_again(&g);
    world_set(w, px, 39, pz + 2, B_WATER);
    hold(&g, I_BOTTLE, 3);
    look_at(&g, 0, -1, 2), press_ok(&g);
    CHECK(g.inv[0].count == 2 && inv_count(g.inv, I_POTION + BREW_WATER) == 1 && world_get(w, px, 39, pz + 2) == B_WATER, "filled, and the water stays");
    game_free(&g);
}

/* how far you walk in a second and a half, how high you jump, how hurt you are by a fall */
static fix walked(Game *g)
{
    const Input go = {.move_z = 1};
    yard_again(g), g->player.yaw = 0;
    const fix z0 = g->player.z;
    for (int t = 0; t < 30; t++)
        g->foes.spawn_ms = -100000, game_update(g, &go, 50);
    return g->player.z - z0;
}

static fix jumped(Game *g)
{
    const Input up = {.jump = 1}, none = {0};
    yard_again(g);
    fix top = g->player.y;
    const fix from = top;
    for (int t = 0; t < 60; t++)
        game_update(g, t < 3 ? &up : &none, 20), top = g->player.y > top ? g->player.y : top;
    return top - from;
}

static void drink_it(Game *g, int brew, int variant)
{
    const Input none = {0}, use = {.place_held = 1, .ok = 1};
    g->inv[g->slot] = bottle_of(I_POTION, brew, variant);
    calm(g, none, 8), g->player.pitch = DEG(60);
    calm(g, use, EAT_MS / 50 + 1), calm(g, none, 1);
}

static void test_potions(void)
{
    static Game g;
    static uint16_t fb[SCREEN_W * SCREEN_H];
    const Input none = {0}, use = {.place_held = 1, .ok = 1}, hit = {.break_held = 1};
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to drink in");
    World *w = &g.world;
    Foes *z = &g.foes;
    yard_again(&g), hold(&g, 0, 0);
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z);

    /* each one drunk: the bottle is left, its effect is at work for as long as it says, and it shows */
    for (int brew = 0; brew < BREWS; brew++)
        for (int v = 0; v < 3; v++) {
            if (!brew_can(brew, v))
                continue;
            int level;
            int32_t ms;
            const int fx = brew_effect(brew, v, &level, &ms);
            const int now = brew_at_once(brew, v), was = now < 0 ? HEALTH_MAX : 10;
            yard_again(&g), fx_clear(&g.fx), g.health = was, g.regen_ms = 0, g.food = 10;
            drink_it(&g, brew, v);
            CHECK(g.inv[0].item == I_BOTTLE && g.inv[0].count == 1, "%s leaves its bottle", item_name(I_POTION + brew));
            CHECK(fx < 0 || (fx_on(&g.fx, fx) == level && g.fx.ms[fx] > ms - 500 && g.fx.ms[fx] <= ms), "%s: %d for %d ms", item_name(I_POTION + brew), fx < 0 ? 0 : fx_on(&g.fx, fx), fx < 0 ? 0 : g.fx.ms[fx]);
            CHECK(g.health == was + now || (fx == FX_REGEN && g.health == was + 1), "health %d after %s", g.health, item_name(I_POTION + brew));
            char line[64];
            const Slot s = bottle_of(I_POTION, brew, v);
            brew_tell(&s, line, sizeof line);
            CHECK(strlen(line) > 5 && strlen(line) < 47, "told: %s", line);
            game_draw(&g, fb, 2);
        }
    /* on foot: quicker and slower */
    fx_clear(&g.fx);
    const fix plain = walked(&g), high = jumped(&g);
    fix pace[4];
    static const uint8_t WHAT[4][2] = {{FX_SWIFT, 1}, {FX_SWIFT, 2}, {FX_SLOW, 1}, {FX_SLOW, 2}};
    for (int k = 0; k < 4; k++)
        fx_clear(&g.fx), fx_add(&g.fx, WHAT[k][0], WHAT[k][1], 60000), pace[k] = walked(&g) * 100 / plain;
    CHECK(pace[0] > 115 && pace[0] < 124 && pace[1] > 132 && pace[1] < 144 && pace[2] > 80 && pace[2] < 90 && pace[3] > 35 && pace[3] < 46, "%d %d %d %d of 100", pace[0], pace[1], pace[2], pace[3]);
    fx_clear(&g.fx), fx_add(&g.fx, FX_LEAP, 1, 60000);
    const fix one = jumped(&g);
    fx_add(&g.fx, FX_LEAP, 2, 60000);
    const fix two = jumped(&g);
    CHECK(one > high + FIX_ONE / 3 && two > one + FIX_ONE / 3 && two < FIX(3), "leaps: %d, %d, %d hundredths", high * 100 >> 16, one * 100 >> 16, two * 100 >> 16);
    /* a fall of ten blocks: seven points; with leaping six; falling softly none, and it takes longer */
    int took[3], lost[3];
    for (int k = 0; k < 3; k++) {
        yard_again(&g), fx_clear(&g.fx);
        if (k)
            fx_add(&g.fx, k == 1 ? FX_LEAP : FX_FEATHER, 1, 60000);
        player_place(&g.player, w, g.player.x, FIX(50), g.player.z);
        for (took[k] = 0; took[k] < 20000 && !g.player.on_ground; took[k] += 50)
            calm(&g, none, 1);
        lost[k] = HEALTH_MAX - g.health;
    }
    CHECK(lost[0] == 7 && lost[1] == 6 && !lost[2] && took[2] > 2 * took[0], "falls: %d %d %d, %d and %d ms", lost[0], lost[1], lost[2], took[0], took[2]);
    /* fire and lava */
    int burnt[2];
    for (int k = 0; k < 2; k++) {
        yard_again(&g), fx_clear(&g.fx);
        if (k)
            fx_add(&g.fx, FX_FIRE, 1, 60000);
        world_set(w, px, 40, pz, B_LAVA), world_set(w, px, 39, pz, B_LAVA);
        calm(&g, none, 40);
        burnt[k] = HEALTH_MAX - g.health;
    }
    CHECK(burnt[0] > 4 && !burnt[1], "in lava: %d and %d", burnt[0], burnt[1]);
    /* under water */
    for (int k = 0; k < 2; k++) {
        foe_yard(&g, B_STONE, 1), g.day_ms = 0, fx_clear(&g.fx), g.air_ms = AIR_MS;
        if (k)
            fx_add(&g.fx, FX_GILLS, 1, 60000);
        const Input down = {.sneak = 1};
        for (int y = 40; y < 46; y++)
            for (int d = 0; d < 9; d++)
                world_set(w, px - 1 + d % 3, y, pz - 1 + d / 3, B_WATER);
        calm(&g, down, 60);
        CHECK(!g.player.head_in_water || (k ? g.air_ms == AIR_MS : g.air_ms < AIR_MS - 1000), "air: %d", g.air_ms);
        CHECK(g.player.head_in_water, "under water");
    }
    /* poison: down to half a heart, never the last; regeneration up again; milk ends all */
    yard_again(&g), fx_clear(&g.fx), g.food = 10;
    fx_add(&g.fx, FX_POISON, 2, 60000);
    calm(&g, none, 400);
    CHECK(g.health == 1 && !g.knocked_out, "poison leaves you half a heart (%d)", g.health);
    hold(&g, I_MILK_BUCKET, 1), press_ok(&g);
    CHECK(!g.fx.ms[FX_POISON] && g.inv[0].item == I_BUCKET, "milk helps");
    fx_add(&g.fx, FX_REGEN, 1, 45000);
    calm(&g, none, 200);
    CHECK(g.health == 5, "10 s of regeneration: %d", g.health);
    hold(&g, I_SPIDER_EYE, 1), g.food = 10, g.player.pitch = DEG(60);
    calm(&g, none, 1), calm(&g, use, EAT_MS / 50 + 1);
    CHECK(g.food == 12 && fx_on(&g.fx, FX_POISON), "a spider's eye is food, and poison");
    /* blows: a zombie struck with bare hands, plain, strong and weak */
    int left[3];
    for (int k = 0; k < 3; k++) {
        yard_again(&g), fx_clear(&g.fx), hold(&g, I_IRON_SWORD, 1);
        if (k)
            fx_add(&g.fx, k == 1 ? FX_STRENGTH : FX_WEAK, k == 1 ? 2 : 1, 60000);
        foes_put(z, F_STONEGRIM, g.player.x, g.player.y, g.player.z + FIX_FRAC(18, 10), DEG(180));
        g.strike_ms = 0, look_at(&g, 0, 1, 2), calm(&g, none, 1);
        const int was = z->f[0].hp;
        calm(&g, hit, 1);
        left[k] = was - z->f[0].hp;
    }
    CHECK(left[1] == left[0] + 6 && left[2] == left[0] - 4, "blows: %d %d %d", left[0], left[1], left[2]);
    /* unseen: a zombie ten blocks off doesn't see you, in armour it does from nearer */
    int saw[3];
    for (int k = 0; k < 3; k++) {
        foe_yard(&g, B_GRASS, 0), fx_clear(&g.fx), memset(g.worn, 0, sizeof g.worn);
        if (k)
            fx_add(&g.fx, FX_UNSEEN, 1, 60000);
        for (int i = 0; k == 2 && i < ARMOUR_SLOTS; i++)
            g.worn[i] = (Slot){.item = (Item)(I_ARMOUR + 8 + i), .count = 1};
        foes_put(z, F_ZOMBIE, g.player.x, g.player.y, g.player.z + FIX(8), DEG(180));
        saw[k] = 0;
        for (int t = 0; t < 14 && !saw[k]; t++)
            calm(&g, none, 1), saw[k] = z->f[0].seen;
    }
    CHECK(saw[0] && !saw[1] && saw[2], "seen: %d, unseen: %d, in armour: %d", saw[0], saw[1], saw[2]);
    memset(g.worn, 0, sizeof g.worn);
    g.view = CAM_BEHIND, g.view_out = FIX_ONE;
    fx_clear(&g.fx), calm(&g, none, 2);
    Camera cam;
    game_view_camera(&g, &cam);
    static RBox out[YOU_BOXES];
    const int shown = you_boxes(&g.you, &g.player, &g.hand, 0, w, &cam, out, YOU_BOXES);
    fx_add(&g.fx, FX_UNSEEN, 1, 60000), calm(&g, none, 2);
    CHECK(shown > 8 && !you_boxes(&g.you, &g.player, &g.hand, 0, w, &cam, out, YOU_BOXES), "nobody to be seen");
    g.view = CAM_EYES;

    /* thrown: healing burns the dead and helps the living, harming the other way round; poison and slowness work */
    for (int k = 0; k < 2; k++)
        for (int brew = 0; brew < 2; brew++) {
            yard_again(&g), g.day_ms = NIGHT_AT, fx_clear(&g.fx);
            foes_put(z, k ? F_ZOMBIE : F_SPIDER, g.player.x, g.player.y, g.player.z + FIX(3), DEG(180));
            z->f[0].hp = 10;
            brew_splash(&g, brew ? BREW_HARMING : BREW_HEALING, 0, z->f[0].x, z->f[0].y + FIX_ONE, z->f[0].z);
            CHECK(k == brew ? z->f[0].hp > 10 : z->f[0].hp <= 6, "%s on a %s: %d", brew ? "harming" : "healing", foe_name(z->f[0].kind), z->f[0].hp);
        }
    yard_again(&g), g.day_ms = NIGHT_AT, fx_clear(&g.fx), g.health = HEALTH_MAX;
    foes_put(z, F_SPIDER, g.player.x, g.player.y, g.player.z + FIX(8), DEG(180));
    brew_splash(&g, BREW_SLOW, 1, z->f[0].x, z->f[0].y + FIX_ONE, z->f[0].z);
    brew_splash(&g, BREW_WEAK, 0, z->f[0].x, z->f[0].y + FIX_ONE, z->f[0].z);
    brew_splash(&g, BREW_POISON, 0, z->f[0].x, z->f[0].y + FIX_ONE, z->f[0].z);
    CHECK(z->f[0].slow_ms > 100000 && z->f[0].weak_ms && z->f[0].sick_ms && !g.fx.ms[FX_SLOW], "slow, weak and sick, and you far enough off");
    calm(&g, none, 600);
    CHECK(z->f[0].hp == 1 && !z->f[0].dying_ms && g.health == HEALTH_MAX, "poison takes all but one of it (%d), and it can't hurt you (%d)", z->f[0].hp, g.health);
    foes_put(z, F_SKELETON, g.player.x + FIX(4), g.player.y, g.player.z, 0);
    foes_ail(z, 1, FX_POISON, 1, 9000);
    CHECK(!z->f[1].sick_ms && foe_undead(F_SKELETON) && !foe_undead(F_SPIDER) && !foe_undead(F_WITCH), "bones can't be poisoned");
    /* a bottle flies, breaks where it lands, and catches you too when it is near */
    yard_again(&g), fx_clear(&g.fx);
    g.inv[0] = bottle_of(I_SPLASH, BREW_SWIFT, 0);
    g.player.pitch = -DEG(80), calm(&g, none, 1), press_ok(&g);
    int flew = 0;
    for (int k = 0; k < FLASKS; k++)
        flew += g.flasks.f[k].ms > 0;
    game_draw(&g, fb, 2);
    calm(&g, none, 30);
    CHECK(flew == 1 && !g.inv[0].count && fx_on(&g.fx, FX_SWIFT) && g.fx.ms[FX_SWIFT] > 90000, "at your feet: %d ms of it", g.fx.ms[FX_SWIFT]);
    /* an animal is hurt by harming, and what a tumbler leaves now and then is its foot */
    animals_put(&g.animals, A_COW, g.player.x, g.player.y, g.player.z + FIX(4), 0);
    const int cow = g.animals.a[0].hp;
    brew_splash(&g, BREW_HARMING, 0, g.animals.a[0].x, g.animals.a[0].y + FIX_ONE, g.animals.a[0].z);
    CHECK(g.animals.a[0].hp < cow, "a cow is hurt");
    int feet = 0, eyes = 0, tears = 0, cream = 0, skins = 0, bows = 0, bottles = 0;
    static const uint8_t FROM[6] = {F_SPIDER, F_DRIFTER, F_MAGMA, F_GLOOMWING, F_RAIDER, F_WITCH};
    for (int k = 0; k < 360; k++) {
        yard_again(&g), drops_reset(&g.drops, k);
        animals_put(&g.animals, A_TUMBLER, g.player.x, g.player.y, g.player.z + FIX(4), 0);
        game_strike_animal(&g, 0, 99, g.player.x, g.player.z);
        foes_put(z, FROM[k % 6], g.player.x, g.player.y, g.player.z + FIX(6), 0);
        game_strike_foe(&g, 0, 99, g.player.x, g.player.z);
        feet += had_of(&g, I_FOOT), eyes += had_of(&g, I_SPIDER_EYE), tears += had_of(&g, I_TEAR), cream += had_of(&g, I_MAGMA_CREAM), skins += had_of(&g, I_MEMBRANE);
        bows += had_of(&g, I_CROSSBOW), bottles += had_of(&g, I_BOTTLE);
        memset(g.inv, 0, sizeof g.inv);
    }
    CHECK(feet > 10 && feet < 60 && eyes > 5 && tears > 10 && cream > 10 && skins > 10 && bows && bottles > 20, "they leave: %d feet, %d eyes, %d tears, %d cream, %d membranes, %d crossbows, %d bottles",
          feet, eyes, tears, cream, skins, bows, bottles);
    /* a witch: three brews, all of them seen; a cave spider's bite is poison */
    int slowed = 0, sick = 0, burns = 0;
    for (int k = 0; k < 60; k++) {
        yard_again(&g), g.day_ms = NIGHT_AT, fx_clear(&g.fx), g.note = 0;
        foes_put(z, F_WITCH, g.player.x, g.player.y, g.player.z + FIX(6), DEG(180));
        for (int t = 0; t < 120 && g.health == HEALTH_MAX; t++)
            calm(&g, none, 1);
        slowed += fx_on(&g.fx, FX_SLOW), sick += fx_on(&g.fx, FX_POISON), burns += g.health == HEALTH_MAX - 4;
    }
    CHECK(slowed > 5 && sick > 5 && burns > 5, "a witch's brews: %d slow, %d poison, %d burn", slowed, sick, burns);
    yard_again(&g), g.day_ms = NIGHT_AT, fx_clear(&g.fx);
    foes_put(z, F_CAVE_SPIDER, g.player.x, g.player.y, g.player.z + FIX(2), DEG(180));
    for (int t = 0; t < 200 && !g.fx.ms[FX_POISON]; t++)
        calm(&g, none, 1);
    CHECK(fx_on(&g.fx, FX_POISON), "a cave spider's bite");
    /* it ends by itself, and waking up nothing is at work */
    yard_again(&g), fx_clear(&g.fx), fx_add(&g.fx, FX_SWIFT, 1, 400), fx_add(&g.fx, FX_NIGHT, 1, 90000);
    calm(&g, none, 10);
    CHECK(!fx_on(&g.fx, FX_SWIFT) && fx_on(&g.fx, FX_NIGHT), "over");
    fx_add(&g.fx, FX_NIGHT, 1, 1000);
    CHECK(g.fx.ms[FX_NIGHT] > 80000, "a short one doesn't cut a long one short");
    g.health = 0, g.knocked_out = 1, game_wake(&g);
    CHECK(!fx_on(&g.fx, FX_NIGHT), "you wake without");
    game_free(&g);
}

static void test_shield(void)
{
    static Game g;
    static uint16_t fb[SCREEN_W * SCREEN_H], fb2[SCREEN_W * SCREEN_H];
    const Input none = {0}, use = {.place_held = 1, .ok = 1};
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to fight in");
    Foes *z = &g.foes;
    yard_again(&g);
    const fix px = g.player.x, py = g.player.y, pz = g.player.z;
    /* on the arm with Enter; from then on it is seen, and Enter with a sword holds it up */
    hold(&g, I_SHIELD, 1);
    g.player.pitch = DEG(30), calm(&g, none, 1), calm(&g, use, 1), calm(&g, none, 12);
    CHECK(g.worn[WORN_ARM].item == I_SHIELD && !g.inv[0].count, "on your arm: %s", g.note);
    g.inv[0] = (Slot){.item = I_IRON_SWORD, .count = 1};
    calm(&g, none, 12), game_draw(&g, fb, 2);
    calm(&g, use, 3);
    CHECK(!game_guards(&g), "it takes a moment");
    calm(&g, use, 3), game_draw(&g, fb2, 2);
    CHECK(game_guards(&g) && g.player.slowed && memcmp(fb, fb2, sizeof fb), "up, and you go slowly");
    calm(&g, none, 1);
    CHECK(!g.guard_ms, "let go, it is down");
    g.inv[0] = (Slot){.item = B_STONE, .count = 9};
    calm(&g, none, 12), calm(&g, use, 8);
    CHECK(!g.guard_ms, "with a block in hand Enter builds");
    /* blows from before you stop at it, from behind they don't; each wears it */
    int hurt[4], wear[4], back[4];
    for (int k = 0; k < 4; k++) {               /* 0 none, 1 from before, 2 from behind, 3 an arrow */
        foe_yard(&g, B_GRASS, 0), hold(&g, I_IRON_SWORD, 1);
        g.worn[WORN_ARM] = (Slot){.item = I_SHIELD, .count = 1};
        const fix d = k == 3 ? FIX(6) : FIX_FRAC(14, 10);
        foes_put(z, k == 3 ? F_SKELETON : F_ZOMBIE, px, py, pz + (k == 2 ? -d : d), k == 2 ? 0 : DEG(180));
        const fix from = z->f[0].z;
        back[k] = 0;
        for (int t = 0; t < 100 && g.health == HEALTH_MAX && !g.worn[WORN_ARM].wear; t++) {
            g.player.x = px, g.player.z = pz, g.player.yaw = g.player.pitch = 0;
            calm(&g, k ? use : none, 1);
        }
        calm(&g, k ? use : none, 4), back[k] = (z->f[0].z - from) * 10 >> 16;
        hurt[k] = HEALTH_MAX - g.health, wear[k] = g.worn[WORN_ARM].wear;
    }
    CHECK(hurt[0] && !hurt[1] && hurt[2] && !hurt[3] && !wear[0] && wear[1] == 4 && !wear[2] && wear[3] == 4, "hurt %d %d %d %d, worn %d %d %d %d", hurt[0], hurt[1], hurt[2], hurt[3], wear[0], wear[1], wear[2], wear[3]);
    CHECK(back[1] > 3, "a zombie is thrown back: %d tenths", back[1]);
    g.worn[WORN_ARM].wear = (uint16_t)(item_life(I_SHIELD) - 2), g.guard_ms = GUARD_MS, g.health = HEALTH_MAX;
    /* it gives no armour points, and breaks at last */
    foe_yard(&g, B_GRASS, 0);
    foes_put(z, F_ZOMBIE, px, py, pz + FIX_FRAC(14, 10), DEG(180));
    for (int t = 0; t < 100 && g.worn[WORN_ARM].count; t++) {
        g.player.x = px, g.player.z = pz, g.player.yaw = g.player.pitch = 0;
        calm(&g, use, 1);
    }
    CHECK(!g.worn[WORN_ARM].count && !item_armour(I_SHIELD), "worn out: %s", g.note);
    /* seen from behind and in front, up and down: never too many boxes */
    g.worn[WORN_ARM] = (Slot){.item = I_SHIELD, .count = 1};
    z->f[0].alive = 0;
    for (int k = 0; k < 4; k++) {
        g.view = k & 1 ? CAM_BEHIND : CAM_FRONT;
        calm(&g, k & 2 ? use : none, 20);
        game_draw(&g, fb, 2);
        Camera c;
        static RBox out[YOU_BOXES + 8];
        game_view_camera(&g, &c);
        const int n = you_boxes(&g.you, &g.player, &g.hand, 0, &g.world, &c, out, YOU_BOXES + 8);
        CHECK(n > 10 && n <= YOU_BOXES, "%d boxes", n);
    }
    g.view = CAM_EYES;

    /* the crossbow: loaded once, it stays loaded, whatever you do; then it shoots at a press */
    memset(g.worn, 0, sizeof g.worn);
    yard_again(&g), hold(&g, I_CROSSBOW, 1), g.inv[1] = (Slot){.item = B_DIRT, .count = 1};
    calm(&g, none, 1), calm(&g, use, 40), calm(&g, none, 1);
    CHECK(g.inv[0].item == I_CROSSBOW, "no arrows, not loaded: %s", g.note);
    g.inv[3] = (Slot){.item = I_ARROW, .count = 5};
    calm(&g, use, 10);
    CHECK(g.draw_ms && g.hand.draw && g.player.slowed, "being loaded");
    game_draw(&g, fb, 2);
    calm(&g, none, 1);
    CHECK(g.inv[0].item == I_CROSSBOW && !g.draw_ms && g.inv[3].count == 5, "let go too soon");
    calm(&g, use, LOAD_MS / 50 + 2);
    CHECK(g.inv[0].item == I_LOADED && g.inv[3].count == 4 && !arrows_count(&g.arrows), "loaded; the key still held it doesn't shoot");
    calm(&g, none, 5);
    const Input other = {.hotbar_slot = 2}, first = {.hotbar_slot = 1};
    calm(&g, other, 1), calm(&g, none, 5), calm(&g, first, 1), calm(&g, none, 5);
    CHECK(g.inv[0].item == I_LOADED, "it stays so");
    calm(&g, use, 1);
    CHECK(arrows_count(&g.arrows) == 1 && g.arrows.a[0].points == 9 && g.inv[0].item == I_CROSSBOW && g.inv[0].wear == 1, "off");
    calm(&g, none, 90);
    int need[2];
    for (int k = 0; k < 2; k++) {
        g.inv[0] = (Slot){.item = I_CROSSBOW, .count = 1, .enchant = k ? ENCHANT(E_SWIFT, 3) : 0};
        calm(&g, none, 1);
        for (need[k] = 0; need[k] < 5000 && g.inv[0].item != I_LOADED; need[k] += 50)
            calm(&g, use, 1);
        CHECK(g.inv[0].enchant == (k ? ENCHANT(E_SWIFT, 3) : 0), "its rune stays");
    }
    CHECK(need[0] >= LOAD_MS && need[0] <= LOAD_MS + 100 && need[1] >= 500 && need[1] <= 650, "loaded in %d and %d ms", need[0], need[1]);
    CHECK(enchant_fits(I_CROSSBOW, E_SWIFT) && enchant_fits(I_CROSSBOW, E_KEEN) && !enchant_fits(I_SHIELD, E_WARDING), "its runes");
    /* creative: no arrow needed; and the list doesn't offer a loaded one */
    game_free(&g);
    CHECK(game_init(&g, 4242, MODE_CREATIVE) == 0, "a creative world");
    yard_again(&g), hold(&g, I_CROSSBOW, 1);
    calm(&g, none, 1), calm(&g, use, LOAD_MS / 50 + 2), calm(&g, none, 1), calm(&g, use, 1);
    CHECK(arrows_count(&g.arrows) == 1, "it shoots");
    Item list[I_END];
    const int n = bag_creative_blocks(list);
    int loaded = 0, potions = 0;
    for (int i = 0; i < n; i++)
        loaded += list[i] == I_LOADED, potions += item_potion(list[i]);
    CHECK(!loaded && potions == 2 * BREWS && n <= I_END, "%d things, %d of them potions", n, potions);
    game_free(&g);
}

/* ---- 3.0 (the second): building blocks ------------------------------------------------------- */
/* One of the item put against the block at (dx, dy, dz), seen from the middle of the yard. */
static void put_on(Game *g, int item, int dx, int dy, int dz)
{
    hold(g, item, 5);
    look_at(g, dx, dy, dz);
    press_ok(g);
}

static void test_building(void)
{
    static Game g, b;
    static uint8_t buf[600000], again[600000];
    static uint16_t fb[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world to build in");
    World *w = &g.world;
    const Input none = {0};
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z);

    /* every new shape: its parts and bumps inside their cell, a name, an item that gives it back */
    int bad = 0, items = 0;
    for (int s = S_NEW; s < S_END; s++) {
        ShapePart part[SHAPE_PARTS];
        ShapeBox bump[SHAPE_BUMPS], all;
        for (int joins = 0; joins < 64 && s < S_KEPT; joins++) {
            const int n = shape_parts((Block)s, joins, part), m = shape_bumps((Block)s, joins, bump);
            bad += n < 1 || n > SHAPE_PARTS || (shape_solid((Block)s) && (m < 0 || m > SHAPE_BUMPS));
            for (int i = 0; i < n; i++)
                for (int a = 0; a < 3; a++)
                    bad += part[i].lo[a] < (a == 1 && shape_crop((Block)s) ? -1 : 0) || part[i].hi[a] > 16 || part[i].lo[a] > part[i].hi[a];
            for (int i = 0; i < m && shape_solid((Block)s); i++)
                for (int a = 0; a < 3; a++)
                    bad += bump[i].lo[a] < 0 || bump[i].hi[a] > (a == 1 ? 24 : 16) || bump[i].lo[a] >= bump[i].hi[a];
            shape_bounds((Block)s, joins, &all);
        }
        CHECK(!bad, "shape %d (%s) is right", s, shape_name((Block)s));
        bad = !shape_name((Block)s)[0];
    }
    CHECK(!bad, "%d shapes without a name", bad);
    for (int i = I_NEW; i < I_NEW_END; i++) {
        items += item_valid(i);
        bad += item_valid(i) && !item_name(i)[0];
        const int s = item_shape(i);
        if (s && !shape_crop((Block)s) && !shape_sea((Block)s) && !shape_banner((Block)s) && !shape_box((Block)s) && !shape_campfire((Block)s) && s != S_SENSOR && !shape_vase((Block)s) &&
            !shape_gnarl((Block)s) && !(shape_hive((Block)s) && hive_wild((Block)s)) && !shape_clutch((Block)s) && item_drop(s, 0, 0, 0) != i)
            CHECK(0, "%s, broken, gives %s", item_name(i), item_name(item_drop(s, 0, 0, 0)));
    }
    CHECK(!bad && items > 50, "%d new things", items);

    /* slabs of every kind: low, high, and two of them a block */
    for (int m = 0; m < MATS; m++) {
        const int item = m < MATS_1 ? I_SLAB + m : I_SLAB_2 + m - MATS_1;
        yard_again(&g);
        put_on(&g, item, 0, -1, 2);
        CHECK(got_at(&g, 0, 0, 2) == slab_of(m, 0) && g.inv[0].count == 4, "%s on the floor", item_name(item));
        put_on(&g, item, 0, 0, 2);
        CHECK(got_at(&g, 0, 0, 2) == shape_like(slab_of(m, 0)) && !block_shaped((Block)got_at(&g, 0, 0, 2)), "two are %s", item_name(ITEM_OF(shape_like(slab_of(m, 0)))));
        put_at(&g, 0, 2, 3, B_STONE);
        g.player.x = FIX(px) + FIX_ONE / 2, g.player.z = FIX(pz) + FIX_ONE / 2;
        put_at(&g, 0, 0, 2, B_AIR);
        const int stairs = m < MATS_1 ? I_STAIRS + m : I_STAIRS_2 + m - MATS_1;
        put_on(&g, stairs, 0, -1, 2);
        CHECK(got_at(&g, 0, 0, 2) == stairs_of(m, SIDE_S, 0), "%s", item_name(stairs));
        put_at(&g, 0, 0, 2, B_AIR), put_at(&g, 0, 3, 1, B_STONE);
        put_on(&g, stairs, 0, 3, 1);            /* (from below) */
        CHECK(got_at(&g, 0, 2, 1) == stairs_of(m, SIDE_S, 1), "%s, upside down", item_name(stairs));
    }

    /* a trapdoor: on a wall and on the floor, by hand and by a spark */
    yard_again(&g);
    put_at(&g, 0, 1, 3, B_STONE);
    put_on(&g, I_TRAP, 0, 1, 3);
    int at = got_at(&g, 0, 1, 2);
    CHECK(shape_trap((Block)at) && ((at - S_TRAP) & 7) == SIDE_S, "a trapdoor on the wall (%d)", at - S_TRAP);
    put_at(&g, 0, 1, 2, B_AIR), put_at(&g, 0, 1, 3, B_AIR);
    put_on(&g, I_TRAP, 0, -1, 2);
    at = got_at(&g, 0, 0, 2);
    CHECK(at == S_TRAP + SIDE_S, "and one on the floor (%d)", at - S_TRAP);
    calm(&g, none, 1), press_ok(&g);
    CHECK(got_at(&g, 0, 0, 2) == at + 4, "it opens");
    look_at(&g, 0, 0, 3), calm(&g, none, 1), press_ok(&g);
    CHECK(got_at(&g, 0, 0, 2) == at, "and shuts");
    put_at(&g, 1, 0, 2, B_SPARK_BLOCK);
    calm(&g, none, 6);
    CHECK(got_at(&g, 0, 0, 2) == at + 4, "a spark opens it");
    put_at(&g, 1, 0, 2, B_AIR);
    calm(&g, none, 6);
    CHECK(got_at(&g, 0, 0, 2) == at, "without it it shuts");

    /* a gate: shut nobody jumps it, open you walk through; it opens away from you */
    yard_again(&g);
    for (int dx = -3; dx <= 3; dx++)
        put_at(&g, dx, 0, 2, dx ? S_WALL + WALL_COBBLE : B_AIR);
    put_on(&g, I_FGATE, 0, -1, 2);
    CHECK(got_at(&g, 0, 0, 2) == S_FGATE + SIDE_S, "a gate");
    const Input on = {.move_z = 1, .jump = 1};
    g.player.yaw = g.player.pitch = 0;
    calm(&g, on, 60);
    CHECK(g.player.z < FIX(pz + 2) + FIX_ONE / 2, "shut, it keeps you in");
    g.player.x = FIX(px) + FIX_ONE / 2, g.player.z = FIX(pz) + FIX_ONE / 2, calm(&g, none, 20);
    put_at(&g, 0, 0, 2, S_FGATE + SIDE_N);
    look_at(&g, 0, 0, 2), press_ok(&g);
    CHECK(got_at(&g, 0, 0, 2) == S_FGATE + SIDE_S + 4, "open, away from you");
    g.player.yaw = g.player.pitch = 0;
    calm(&g, on, 60);
    CHECK(g.player.z > FIX(pz + 3), "and you are through");
    CHECK((world_joins(w, px + 2, 40, pz + 2, S_WALL) & 15) == (1 << SIDE_W | 1 << SIDE_E), "walls run on");

    /* two chests side by side are one, with six rows; what lay in the first stays there */
    yard_again(&g);
    put_on(&g, B_CHEST, 0, -1, 2);
    CHECK(got_at(&g, 0, 0, 2) == B_CHEST, "a chest");
    memset(g.inv, 0, sizeof g.inv), g.inv[0] = (Slot){.item = B_STONE, .count = 10};
    look_at(&g, 0, 0, 2), press_ok(&g);
    const Input times = {.block_delta = 1};
    g.bag_cur = BAG_AT_SLOTS + 27, press(&g, times);
    CHECK(g.box == BOX_CHEST && g.chests.n == 1 && g.chests.all[0].s[0].count == 10, "ten stones in it");
    bag_close(&g);
    g.player.x = FIX(px + 1) + FIX_ONE / 4;
    put_on(&g, B_CHEST, 1, -1, 2);
    const int l = got_at(&g, 0, 0, 2), r = got_at(&g, 1, 0, 2);
    CHECK(shape_twin((Block)l) && shape_twin((Block)r) && twin_looks((Block)l) == SIDE_N && twin_looks((Block)r) == SIDE_N, "one big chest (%d, %d)", l - S_TWIN, r - S_TWIN);
    look_at(&g, 1, 0, 2);
    hold(&g, B_DIRT, 7);
    press_ok(&g);
    CHECK(g.bag_open && g.box == BOX_BIG && g.chest2 >= 0 && g.chests.all[g.chest].s[0].count == 10, "opened, the first one's things on top");
    game_draw(&g, fb, 2);
    int seen[BAG_AT_END] = {0}, reached = 0;
    g.bag_cur = BAG_AT_SLOTS, seen[BAG_AT_SLOTS] = 1;
    for (int grew = 1; grew;) {
        grew = 0;
        for (int c = 0; c < BAG_AT_END; c++)
            for (int d = 0; seen[c] && d < 4; d++) {
                const Input to = {.nav_x = d == 0 ? 1 : d == 1 ? -1 : 0, .nav_y = d == 2 ? 1 : d == 3 ? -1 : 0};
                g.bag_cur = c, press(&g, to);
                if (!seen[g.bag_cur])
                    seen[g.bag_cur] = 1, grew = 1;
            }
    }
    for (int c = 0; c < BAG_AT_END; c++)
        reached += seen[c];
    CHECK(reached == BAG_SLOTS + CHEST_MOST, "the cursor reaches %d boxes", reached);
    /* fill it: 54 slots, and not one more */
    for (int i = 0; i < 60; i++) {
        g.inv[0] = (Slot){.item = I_IRON_SWORD, .count = 1};
        g.bag_cur = BAG_AT_SLOTS + 27, press(&g, times);
    }
    int swords = 0;
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < CHEST_SLOTS; i++)
            swords += g.chests.all[k].s[i].item == I_IRON_SWORD;
    CHECK(swords == CHEST_MOST - 1 && g.inv[0].count, "%d swords in it", swords);
    g.inv[0] = (Slot){0};
    g.bag_cur = BAG_AT_CHEST + CHEST_MOST - 1, press(&g, times);
    CHECK(g.inv[0].item == I_IRON_SWORD && !g.chests.all[g.chest2].s[CHEST_SLOTS - 1].count, "one out of its last row");
    bag_close(&g);
    CHECK(g.chest < 0 && g.chest2 < 0 && g.chests.n == 2, "closed");
    SaveInfo info;
    long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && !save_check(buf, len, &info) && game_load(&b, buf, len) == 0 && save_write(&b, again) == len && !memcmp(buf, again, (size_t)len), "saved and read again");
    game_free(&b);
    /* one half taken away: its things fall out, the other is a chest again with its own */
    drops_reset(&g.drops, 1);
    hold(&g, I_IRON_AXE, 1);
    look_at(&g, 1, 0, 2);
    const Input dig = {.break_held = 1};
    for (int t = 0; t < 100 && got_at(&g, 1, 0, 2) != B_AIR; t++)
        calm(&g, dig, 1);
    CHECK(got_at(&g, 0, 0, 2) == B_CHEST && g.chests.n == 1 && g.chests.all[0].s[0].item == B_STONE && g.chests.all[0].s[0].count == 10, "half of it is left, as it was");
    /* and sneaking, a chest stays by itself */
    yard_again(&g), g.chests.n = 0;
    put_at(&g, 1, 0, 2, B_CHEST);
    hold(&g, B_CHEST, 1), look_at(&g, 0, -1, 2);
    Input sly = {.sneak = 1};
    calm(&g, sly, 10), look_at(&g, 0, -1, 3);
    sly.place_held = sly.ok = 1, g.place_wait = 0, calm(&g, sly, 1);
    CHECK(got_at(&g, 0, 0, 2) == B_CHEST && got_at(&g, 1, 0, 2) == B_CHEST, "sneaking, two chests");
    calm(&g, none, 10);
    /* only looked at, nothing is kept */
    put_at(&g, 0, 0, 2, S_TWIN + SIDE_E), put_at(&g, 1, 0, 2, S_TWIN + SIDE_W);
    look_at(&g, 0, 0, 2), press_ok(&g);
    CHECK(g.box == BOX_BIG && g.chests.n == 2, "open");
    bag_close(&g);
    CHECK(!g.chests.n, "looked at: nothing kept (%d)", g.chests.n);

    /* signs: put up you write on them; on the ground and on a wall */
    yard_again(&g);
    put_on(&g, I_SIGN, 0, -1, 2);
    CHECK(got_at(&g, 0, 0, 2) == S_SIGN + SIDE_N && g.bag_open && g.sign == 0 && g.signs.n == 1, "a sign, open to write on");
    const char *const words[2] = {"Welcome home, you there", "Mind the Ember!"};
    for (int k = 0; k < 2; k++) {
        for (const char *c = words[k]; *c; c++) {
            const Input letter = {.typed = *c};
            press(&g, letter);
        }
        const Input enter = {.ok = 1};
        press(&g, enter);
    }
    CHECK(!strcmp(g.signs.all[0].line[0], "Welcome home, y") && !strcmp(g.signs.all[0].line[1], words[1]), "\"%s\", \"%s\"", g.signs.all[0].line[0], g.signs.all[0].line[1]);
    const Input rub = {.typed = '\b', .nav_y = 0}, up = {.nav_y = -1}, esc = {.back = 1};
    press(&g, up), press(&g, rub), game_draw(&g, fb, 2), press(&g, esc);
    CHECK(!g.bag_open && g.sign < 0 && !strcmp(g.signs.all[0].line[1], "Mind the Ember"), "one letter back, and done");
    look_at(&g, 0, 0, 2), calm(&g, none, 1), game_draw(&g, fb, 2);
    put_at(&g, 2, 1, 1, B_STONE);
    put_on(&g, I_SIGN, 2, 1, 1), bag_close(&g);
    int on_wall = 0;
    for (int k = 0; k < 4; k++)
        on_wall += got_at(&g, 2 + SIDE_STEP[k][0], 1, 1 + SIDE_STEP[k][1]) == S_SIGN + 4 + k;
    CHECK(on_wall == 1 && g.signs.n == 1, "one on a wall; blank, nothing is kept");
    len = save_write(&g, buf);
    CHECK(len == save_size(&g) && !save_check(buf, len, &info) && info.version == 15 && info.signs == 1, "saved");
    CHECK(game_load(&b, buf, len) == 0 && b.signs.n == 1 && !memcmp(&b.signs.all[0], &g.signs.all[0], sizeof(Sign)), "and read again");
    CHECK(save_write(&b, again) == len && !memcmp(buf, again, (size_t)len), "the same bytes");
    game_free(&b);
    const long sign = len - parts_14(buf, len) - 4 - (12 + SIGN_LINES * SIGN_LETTERS);
    static const struct { int at; uint8_t v; } BAD[] = {{-4, 2}, {8, 200}, {9, 9}, {10, 1}, {12, 7}, {12, 0}, {12 + 2 * SIGN_LETTERS + 3, 'x'}, {12, 200}};
    for (int k = 0; k < (int)(sizeof BAD / sizeof *BAD); k++) {
        const uint8_t was = buf[sign + BAD[k].at];
        buf[sign + BAD[k].at] = BAD[k].v, save_sum(buf, len);
        CHECK(save_check(buf, len, &info) != 0, "refused: byte %d", BAD[k].at);
        buf[sign + BAD[k].at] = was, save_sum(buf, len);
    }
    CHECK(!save_check(buf, len, &info), "right again");
    put_at(&g, 0, -1, 2, B_AIR), game_settle(&g, px, 39, pz + 2);
    CHECK(got_at(&g, 0, 0, 2) == B_AIR && !g.signs.n, "without the ground it falls, and its words are gone");

    /* the others: which way they look */
    yard_again(&g);
    static const struct { int item, dx, dy, dz, block; } PUT[] = {
        {I_ANVIL, 0, -1, 2, S_ANVIL}, {I_HOPPER, 0, -1, 2, S_HOPPER + 4}, {I_OBSERVER, 0, -1, 2, S_OBSERVER + SIDE_S},
        {I_COMPARATOR, 0, -1, 2, S_COMPARE + SIDE_S}, {I_DISPENSER, 0, -1, 2, S_DISPENSER + SIDE_N}, {I_DROPPER, 0, -1, 2, S_DROPPER + SIDE_N}};
    for (int k = 0; k < (int)(sizeof PUT / sizeof *PUT); k++) {
        put_at(&g, 0, 0, PUT[k].dz, B_AIR);
        put_on(&g, PUT[k].item, PUT[k].dx, PUT[k].dy, PUT[k].dz);
        CHECK(got_at(&g, 0, 0, PUT[k].dz) == PUT[k].block, "%s: %d", item_name(PUT[k].item), got_at(&g, 0, 0, PUT[k].dz) - PUT[k].block);
        put_at(&g, 0, 0, PUT[k].dz, B_AIR);
    }
    static const struct { int block, box, slots; } BOX[] = {{S_HOPPER + 4, BOX_HOPPER, 5}, {S_DISPENSER, BOX_DISPENSER, 9}, {S_DROPPER, BOX_DROPPER, 9}};
    for (int k = 0; k < 3; k++) {
        put_at(&g, 0, 0, 2, BOX[k].block);
        look_at(&g, 0, 0, 2), hold(&g, I_IRON_SWORD, 1), press_ok(&g);
        CHECK(g.bag_open && g.box == BOX[k].box, "%s opens", shape_name((Block)BOX[k].block));
        for (int i = 0; i < 12; i++)
            g.inv[0] = (Slot){.item = I_IRON_SWORD, .count = 1}, g.bag_cur = BAG_AT_SLOTS + 27, press(&g, times);
        int n = 0;
        for (int i = 0; i < CHEST_SLOTS; i++)
            n += g.chests.all[g.chest].s[i].count;
        CHECK(n == BOX[k].slots, "it holds %d", n);
        game_draw(&g, fb, 2);
        bag_close(&g);
        g.mode = MODE_CREATIVE, look_at(&g, 0, 0, 2);
        calm(&g, dig, 2), calm(&g, none, 1);
        g.mode = MODE_SURVIVAL;
        CHECK(got_at(&g, 0, 0, 2) == B_AIR && !g.chests.n, "taken away, nothing is kept");
    }
    game_free(&g);
}

/* 3.0: several runes on a thing, the anvil, books, and what SILK, MENDING and SOFT FALL do. */
static void test_runes(void)
{
    static Game g, b;
    static uint8_t buf[600000], again[600000];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for runes");
    const Input none = {0};
    yard_again(&g);
    /* every rune the table and the chests give is right for the thing, and MENDING never comes from the table */
    int bad = 0, more = 0, silk = 0, mend = 0, seen[ENCHANTS] = {0};
    for (int i = 1; i < I_END; i++)
        for (uint32_t k = 0; k < 60 && item_valid(i); k++) {
            uint32_t first;
            const int power = 1 + (int)(k * 7 % 30);
            const uint32_t e = runes_roll(i, power, 0, k * 2654435761u + (uint32_t)i, &first), t = runes_roll(i, power, 1, k * 40503u + (uint32_t)i, 0);
            int any = 0;
            for (int r = 1; r < ENCHANTS; r++)
                any |= enchant_fits(i, r) && (r != E_MEND) && (r != E_SILK || power >= 9);
            bad += !item_potion(i) && (!enchant_valid(i, e) || !enchant_valid(i, t) || !e != !any || (first & ~e) || !first != !e || (e && !*enchant_name(first)));
            more += e != first, silk += enchant_level(e, E_SILK) > 0, mend += enchant_level(e, E_MEND) > 0;
            for (int r = 1; r < ENCHANTS; r++)
                seen[r] += enchant_level(t, r) > 0;
        }
    CHECK(!bad && more > 100 && silk > 3 && !mend, "runes rolled: %d wrong, %d with more than one, %d SILK, %d MENDING", bad, more, silk, mend);
    for (int r = 1; r < ENCHANTS; r++)
        CHECK((r == E_HUSH ? !seen[r] : seen[r] > 3) && *enchant_name(ENCHANT(r, 1)) && *enchant_tells(r), "%s comes up: %d", enchant_name(ENCHANT(r, 1)), seen[r]);
    CHECK(!enchant_valid(I_IRON_PICK, ENCHANT(E_SILK, 2)) && !enchant_valid(I_IRON_PICK, ENCHANT(E_SILK, 1) | ENCHANT(E_PLENTY, 1)) &&
          !enchant_valid(I_IRON_PICK, ENCHANT(E_WARDING, 1)) && !enchant_valid(B_STONE, ENCHANT(E_SWIFT, 1)) && enchant_valid(I_IRON_PICK, ENCHANT(E_SILK, 1) | ENCHANT(E_SWIFT, 3)),
          "what can't be isn't right");

    /* the anvil's sums */
    Slot out;
    int levels, uses;
    Slot pick = {.item = I_IRON_PICK, .count = 1, .wear = 200, .enchant = ENCHANT(E_SWIFT, 2)}, other = pick, iron = {.item = I_IRON, .count = 9};
    CHECK(anvil_makes(&pick, &iron, &out, &levels, &uses) && uses == 4 && levels == 4 && out.wear == 0 && out.enchant == pick.enchant, "iron mends it: %d iron, wear %d", uses, out.wear);
    pick.wear = 70;
    CHECK(anvil_makes(&pick, &iron, &out, &levels, &uses) && uses == 2 && !out.wear, "no more iron than it takes: %d", uses);
    CHECK(anvil_makes(&pick, &other, &out, &levels, &uses) && out.enchant == ENCHANT(E_SWIFT, 3) && !out.wear, "two of a level make the next");
    pick.wear = 230;
    CHECK(anvil_makes(&pick, &other, &out, &levels, &uses) && out.wear == 250 - 20 - 50 - 30, "what is left of both and a little: %d", out.wear);
    Slot book = {.item = I_RUNE_BOOK, .count = 1, .enchant = ENCHANT(E_MEND, 1) | ENCHANT(E_WARDING, 3)};
    CHECK(anvil_makes(&pick, &book, &out, &levels, &uses) && out.enchant == (ENCHANT(E_SWIFT, 2) | ENCHANT(E_MEND, 1)) && out.wear == 230, "a book: what fits goes on");
    book.enchant = ENCHANT(E_WARDING, 3);
    CHECK(!anvil_makes(&pick, &book, &out, &levels, &uses) && !out.count, "nothing that fits: nothing");
    pick.enchant = ENCHANT(E_SILK, 1), book.enchant = ENCHANT(E_PLENTY, 3);
    CHECK(!anvil_makes(&pick, &book, &out, &levels, &uses), "not SILK and PLENTY");
    other = book;
    CHECK(!anvil_makes(&book, &other, &out, &levels, &uses), "two books at the most give nothing more");
    book.enchant = ENCHANT(E_KEEN, 1), other.enchant = ENCHANT(E_KEEN, 1);
    CHECK(anvil_makes(&book, &other, &out, &levels, &uses) && out.item == I_RUNE_BOOK && out.enchant == ENCHANT(E_KEEN, 2), "two books make a better one");
    pick.enchant = 0, pick.wear = 0;
    CHECK(!anvil_makes(&pick, &iron, &out, &levels, &uses) && !anvil_makes(&iron, &pick, &out, &levels, &uses) && !anvil_makes(&iron, &iron, &out, &levels, &uses), "nothing to mend");
    int wrong = 0, made = 0;                                        /* whatever lies there */
    for (int a = 1; a < I_END; a++)
        for (int c = 1; c < I_END; c++) {
            if (!item_valid(a) || !item_valid(c) || (c != a && c % 7 != a % 7))
                continue;
            const Slot sa = {.item = (Item)a, .count = 1, .wear = (uint16_t)(item_life(a) / 2), .enchant = item_potion(a) ? 0 : runes_roll(a, 15, 1, (uint32_t)(a * c), 0)};
            const Slot sc = {.item = (Item)c, .count = 1, .wear = (uint16_t)(item_life(c) / 3), .enchant = item_potion(c) ? 0 : runes_roll(c, 25, 1, (uint32_t)(a + c), 0)};
            if (anvil_makes(&sa, &sc, &out, &levels, &uses))
                made++, wrong += out.item != a || out.count != 1 || !enchant_valid(a, out.enchant) || (out.wear && out.wear >= item_life(a)) || levels < 1 || levels > ANVIL_MOST || uses < 1 || uses > 4 || (sa.enchant & ~out.enchant & 0xAAAAAA && 0);
            else
                wrong += out.count != 0;
        }
    CHECK(!wrong && made > 40, "any two things: %d made, %d wrong", made, wrong);

    /* on its screen */
    put_at(&g, 0, 0, 2, S_ANVIL);
    memset(g.inv, 0, sizeof g.inv);
    g.inv[0] = (Slot){.item = I_IRON_PICK, .count = 1, .wear = 200, .enchant = ENCHANT(E_SWIFT, 2)};
    g.inv[1] = (Slot){.item = I_IRON, .count = 9};
    g.slot = 5, g.xp = xp_for(10);
    look_at(&g, 0, 0, 2), calm(&g, none, 1), press_ok(&g);
    CHECK(g.bag_open && g.anvil, "it opens");
    const Input times = {.block_delta = 1}, ok = {.ok = 1};
    g.bag_cur = BAG_AT_SLOTS + 27, bag_update(&g, &times);
    g.bag_cur = BAG_AT_SLOTS + 28, bag_update(&g, &times);
    CHECK(g.grid[0].item == I_IRON_PICK && g.grid[1].count == 9 && !g.inv[0].count, "both sent onto it");
    const long len = save_size(&g);
    CHECK(save_write(&g, buf) == len && game_load(&b, buf, len) == 0 && inv_count(b.inv, I_IRON_PICK) == 1 && inv_count(b.inv, I_IRON) == 9, "saved like that nothing is lost");
    g.bag_cur = BAG_AT_RESULT, bag_update(&g, &ok);
    int into, of, at = -1;
    for (int i = 0; i < BAG_SLOTS; i++)
        at = g.inv[i].item == I_IRON_PICK ? i : at;
    CHECK(at >= 0 && !g.inv[at].wear && g.inv[at].enchant == ENCHANT(E_SWIFT, 2) && g.grid[1].count == 5 && xp_level(g.xp, &into, &of) == 6, "mended for 4 levels and 4 iron: %s", g.note);
    game_draw(&g, fb, 1);
    bag_update(&g, &ok);
    CHECK(g.grid[1].count == 5 && !g.grid[0].count, "nothing on the left: nothing");
    bag_close(&g);
    CHECK(!g.anvil && !g.bag_open && inv_count(g.inv, I_IRON) == 5, "closed, the rest is back");
    g.xp = 0, g.inv[at].wear = 100;
    look_at(&g, 0, 0, 2), press_ok(&g);
    g.grid[0] = g.inv[at], memset(&g.inv[at], 0, sizeof g.inv[at]), g.grid[1] = (Slot){.item = I_IRON, .count = 4};
    g.bag_cur = BAG_AT_RESULT, bag_update(&g, &ok);
    CHECK(g.grid[0].count && g.grid[1].count == 4, "not without experience: %s", g.note);
    put_at(&g, 0, 0, 2, S_ANVIL);
    for (int k = 0; k < 3; k++) {
        CHECK(got_at(&g, 0, 0, 2) == S_ANVIL + k && g.anvil, "worn %d", k);
        game_anvil_worn(&g);
    }
    CHECK(got_at(&g, 0, 0, 2) == B_AIR && !g.anvil && !g.bag_open && !g.grid[0].count, "then it breaks, and all of it is in the bag");
    /* keys at random lose nothing and make nothing wrong */
    put_at(&g, 0, 0, 2, S_ANVIL), look_at(&g, 0, 0, 2), g.mode = MODE_CREATIVE, calm(&g, none, 1), press_ok(&g);
    CHECK(g.anvil, "in creative too");
    uint32_t h = 7;
    int off = 0;
    for (int i = 0; i < 6000; i++) {
        h = h * 1664525u + 1013904223u;
        const int q = h >> 24;
        const Input any = {.nav_x = q % 3 - 1, .nav_y = q / 3 % 3 - 1, .ok = q % 5 == 0, .block_delta = q % 7 == 0 ? 1 : q % 11 == 0 ? -1 : 0, .hotbar_delta = q % 13 == 0};
        if (i % 50 == 0)
            g.inv[i / 50 % BAG_SLOTS] = (Slot){.item = (Item)(i / 50 % 3 ? I_RUNE_BOOK : I_IRON_SWORD), .count = 1, .enchant = runes_roll(i / 50 % 3 ? I_BOOK : I_IRON_SWORD, 25, 1, h, 0)};
        bag_update(&g, &any);
        for (int k = 0; k < BAG_SLOTS + 2; k++) {
            const Slot *s = k < BAG_SLOTS ? &g.inv[k] : &g.grid[k - BAG_SLOTS];
            off += s->count && (!item_valid(s->item) || s->count > item_stack(s->item) || !enchant_valid(s->item, s->enchant));
        }
        if (i % 97 == 0)
            game_draw(&g, fb, 1);
    }
    CHECK(!off && g.anvil, "6000 random keys on the anvil: %d wrong", off);
    bag_close(&g), g.mode = MODE_SURVIVAL;

    /* a book at the table: one of the stack is written in */
    g.runes = 1, g.bag_open = 1, g.shelves = 15, g.xp = xp_for(40), g.slot = 0, g.bag_cur = 2;
    memset(g.inv, 0, sizeof g.inv);
    g.inv[0] = (Slot){.item = I_BOOK, .count = 3}, g.inv[1] = (Slot){.item = I_CRYSTAL, .count = 9};
    const Rune r = bag_rune(&g, I_BOOK, 2);
    bag_update(&g, &ok);
    CHECK(g.inv[0].item == I_BOOK && g.inv[0].count == 2 && g.inv[2].item == I_RUNE_BOOK && g.inv[2].enchant == r.enchant && g.inv[1].count == 6, "one book of three: %s", enchant_name(g.inv[2].enchant));
    game_draw(&g, fb, 1);
    g.slot = 2;
    bag_update(&g, &ok);
    CHECK(g.inv[2].enchant == r.enchant && g.inv[1].count == 6, "not twice: %s", g.note);
    bag_close(&g);

    /* SILK: the block itself; without it what it always gave */
    yard_again(&g);
    static const struct { int block, plain, silk; } S[] = {{B_STONE, B_COBBLE, B_STONE}, {B_COAL_ORE, I_COAL, B_COAL_ORE}, {B_GRASS, B_DIRT, B_GRASS},
                                                         {B_CRYSTAL_ORE, I_CRYSTAL, B_CRYSTAL_ORE}, {B_GLOWROCK, I_GLOW_DUST, 0}, {B_MELON, I_MELON_SLICE, 0}};
    for (unsigned k = 0; k < sizeof S / sizeof *S; k++)
        for (int e = 0; e < 2; e++) {
            drops_reset(&g.drops, 1), memset(g.inv, 0, sizeof g.inv), g.slot = 0;
            g.inv[0] = (Slot){.item = I_IRON_PICK, .count = 1, .enchant = e ? ENCHANT(E_SILK, 1) | ENCHANT(E_SWIFT, 3) : 0};
            put_at(&g, 0, 0, 2, S[k].block), look_at(&g, 0, 0, 2);
            const Input dig = {.break_held = 1};
            for (int f = 0; f < 200 && got_at(&g, 0, 0, 2); f++)
                calm(&g, dig, 1);
            int got = 0, xp = 0, others = 0;
            const int want = !e ? S[k].plain : S[k].silk ? S[k].silk : ITEM_OF(S[k].block);
            for (int i = 0; i < DROPS_MAX; i++)
                if (g.drops.d[i].alive)
                    got += g.drops.d[i].s.count && g.drops.d[i].s.item == want, xp += g.drops.d[i].xp, others += g.drops.d[i].s.count && g.drops.d[i].s.item != want;
            got += inv_count(g.inv, want) > 0;
            CHECK(got && !others && !(e && xp), "%s %s SILK gives %s (%d, %d others, %d xp)", item_name(ITEM_OF(S[k].block)), e ? "with" : "without", item_name(want), got, others, xp);
        }
    CHECK(!item_whole(B_CAGE) && !item_whole(B_WATER) && !item_whole(B_WHEAT) && !item_whole(B_SOIL) && item_whole(B_LEAVES) == B_LEAVES, "what SILK can't");

    /* MENDING: experience goes into it first */
    drops_reset(&g.drops, 1), memset(g.worn, 0, sizeof g.worn);
    g.inv[0] = (Slot){.item = I_IRON_PICK, .count = 1, .wear = 9, .enchant = ENCHANT(E_MEND, 1)}, g.xp = 0;
    drops_xp(&g.drops, 20, g.player.x, g.player.y, g.player.z);
    calm(&g, none, 60);
    CHECK(!g.inv[0].wear && g.xp == 15, "20 points: wear %d, %d left", g.inv[0].wear, g.xp);
    g.inv[0].enchant = 0, g.inv[0].wear = 9;
    drops_xp(&g.drops, 20, g.player.x, g.player.y, g.player.z);
    calm(&g, none, 60);
    CHECK(g.inv[0].wear == 9 && g.xp == 35, "without it all is yours");

    /* SOFT FALL */
    int lost[2];
    for (int e = 0; e < 2; e++) {
        g.health = HEALTH_MAX, g.food = 10, g.hurt_rest = 0;
        g.worn[3] = (Slot){.item = I_ARMOUR + 3, .count = 1, .enchant = e ? ENCHANT(E_SOFT, 3) : 0};
        g.player.y = FIX(40 + 8) + FIX_ONE / 4, g.player.vy = 0, g.player.on_ground = 0;
        g.player.fall_top = g.player.y;
        for (int f = 0; f < 60; f++)
            calm(&g, none, 1);
        lost[e] = HEALTH_MAX - g.health;
    }
    CHECK(lost[0] >= 5 && lost[1] < lost[0] && lost[1] >= lost[0] / 2, "a fall of 8: %d, with SOFT FALL %d", lost[0], lost[1]);

    /* saved: several runes wherever a thing can lie, and old saves' one */
    g.health = HEALTH_MAX;
    memset(g.inv, 0, sizeof g.inv), memset(g.worn, 0, sizeof g.worn), drops_reset(&g.drops, 1);
    const int c = chests_add(&g.chests, 0, 5, 30, 5), f = furnaces_add(&g.furnaces, 0, 6, 30, 5);
    const uint32_t all = ENCHANT(E_SWIFT, 3) | ENCHANT(E_LASTING, 3) | ENCHANT(E_MEND, 1) | ENCHANT(E_SILK, 1);
    g.inv[0] = (Slot){.item = I_IRON_PICK, .count = 1, .wear = 3, .enchant = all}, g.inv[30] = (Slot){.item = I_BOW, .count = 1, .enchant = ENCHANT(E_KEEN, 3)};
    g.inv[7] = (Slot){.item = I_POTION + BREW_SWIFT, .count = 1, .enchant = BREW_LONG}, g.worn[3] = (Slot){.item = I_ARMOUR + 3, .count = 1, .enchant = ENCHANT(E_SOFT, 2)};
    g.chests.all[c].s[26] = (Slot){.item = I_RUNE_BOOK, .count = 1, .enchant = ENCHANT(E_MEND, 1) | ENCHANT(E_KEEN, 1)};
    g.furnaces.all[f].s[OVEN_FUEL] = (Slot){.item = I_WOOD_PICK, .count = 1, .enchant = ENCHANT(E_SILK, 1)};
    const Slot lies = {.item = I_IRON_SWORD, .count = 1, .enchant = ENCHANT(E_KEEN, 3) | ENCHANT(E_FORCE, 2)};
    drops_toss(&g.drops, &lies, g.player.x + FIX(5), g.player.y, g.player.z, 0, 0, 0);
    const long n = save_size(&g);
    SaveInfo si;
    CHECK(save_write(&g, buf) == n && save_check(buf, n, &si) == 0 && si.runes == 5, "saved: %ld in the list", si.runes);
    game_free(&b);
    CHECK(game_load(&b, buf, n) == 0 && save_write(&b, again) == n && !memcmp(buf, again, (size_t)n), "loaded and saved it is the same");
    CHECK(!memcmp(b.inv, g.inv, sizeof b.inv) && !memcmp(b.worn, g.worn, sizeof b.worn) && b.chests.all[c].s[26].enchant == g.chests.all[c].s[26].enchant &&
          b.furnaces.all[f].s[OVEN_FUEL].enchant == ENCHANT(E_SILK, 1), "every rune is there");
    int there = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        there += b.drops.d[i].alive && b.drops.d[i].s.enchant == lies.enchant;
    CHECK(there == 1, "on the ground too");
    const long list = n - parts_14(buf, n) - 8 * si.runes;
    static const uint8_t BAD[][2] = {{0, 255}, {7, 1}, {6, 64}, {8, 0}};      /* a slot too far, a rune there isn't, out of order */
    for (unsigned k = 0; k < sizeof BAD / sizeof *BAD; k++) {
        memcpy(again, buf, (size_t)n);
        again[list + BAD[k][0] + (k == 0 ? 1 : 0)] = BAD[k][1] , again[list + 9] = k == 3 ? 0 : again[list + 9];
        save_sum(again, n);
        CHECK(save_check(again, n, &si) != 0, "refused: rune list %u", k);
    }
    game_free(&g), game_free(&b);
}

static void test_farming(void)
{
    static Game g;
    CHECK(game_init(&g, 777, MODE_SURVIVAL) == 0, "a world for a farm");
    const Input none = {0}, use = {.place_held = 1, .ok = 1}, dig = {.break_held = 1};
    World *const w = &g.world;
    static const Item SOW[CROPS] = {I_CARROT, I_POTATO, I_MELON_SEEDS, I_PUMPKIN_SEEDS};
    yard_again(&g);
    const int bx = FLOOR(g.player.x), by = FLOOR(g.player.y), bz = FLOOR(g.player.z);
    for (int c = 0; c < CROPS; c++) {
        foe_yard(&g, B_GRASS, 0), drops_reset(&g.drops, 1);
        g.player.yaw = 0, g.player.pitch = -DEG(35);
        g.food = 10;                                          /* hungry: sown all the same, not eaten */
        hold(&g, SOW[c], 5);
        calm(&g, none, 10);
        if (!item_food(SOW[c])) {
            calm(&g, use, 1), calm(&g, none, 1);
            CHECK(world_get(w, bx, by, bz + 2) == B_AIR && g.inv[0].count == 5, "%s not on grass", item_name(SOW[c]));
        }
        world_edit(w, bx, by - 1, bz + 2, B_WET_SOIL), world_edit(w, bx + 2, by - 1, bz + 2, B_WATER);
        calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
        const Block young = (Block)(S_CROP + CROP_STAGES * c), ripe = (Block)(young + CROP_STAGES - 1);
        CHECK(world_get(w, bx, by, bz + 2) == young && g.inv[0].count == 4, "%s sown: %d", item_name(SOW[c]), world_get(w, bx, by, bz + 2));
        int least, stage = 0, back = 0;
        CHECK(item_drop(young, bx, by, bz) == SOW[c] && item_drop_most(young, &least) == 1, "young, it gives back one");
        long s = 0;
        for (; s < 9000 && world_get(w, bx, by, bz + 2) != ripe; s++) {
            growth_update(&g.growth, w, bx, bz, 0, 1000);
            const int now = crop_stage(world_get(w, bx, by, bz + 2));
            back += now < stage, stage = now;
        }
        CHECK(s > 120 && s < 7000 && !back, "%s ripe after %ld s", item_name(SOW[c]), s);
        if (c < CROP_MELON) {
            hold(&g, 0, 0), calm(&g, none, 1);
            for (int k = 0; k < 40 && world_get(w, bx, by, bz + 2) == ripe; k++)
                calm(&g, dig, 1);
            CHECK(had_of(&g, SOW[c]) >= 2 && had_of(&g, SOW[c]) <= 5, "%s reaped: %d", item_name(SOW[c]), had_of(&g, SOW[c]));
            continue;
        }
        const Block of = c == CROP_MELON ? B_MELON : B_PUMPKIN;
        for (int again = 0; again < 2; again++) {
            int at = -1, n = 0;
            for (s = 0; s < 9000 && at < 0; s++) {
                growth_update(&g.growth, w, bx, bz, 0, 1000);
                for (int k = 0; k < 4; k++)
                    if (world_get(w, bx + SIDE_STEP[k][0], by, bz + 2 + SIDE_STEP[k][1]) == of)
                        at = k;
            }
            CHECK(at >= 0 && world_joins(w, bx, by, bz + 2, ripe) == 1 + at, "a %s after %ld s, the stem leans to it", item_name(of), s);
            for (int k = 0; k < 4000; k++)
                growth_update(&g.growth, w, bx, bz, 0, 1000);
            for (int k = 0; k < 4; k++)
                n += world_get(w, bx + SIDE_STEP[k][0], by, bz + 2 + SIDE_STEP[k][1]) == of;
            CHECK(n == 1, "one at a time: %d", n);
            if (at >= 0)
                world_edit(w, bx + SIDE_STEP[at][0], by, bz + 2 + SIDE_STEP[at][1], B_AIR);
        }
        /* the soil gone: the plant too */
        world_edit(w, bx, by - 1, bz + 2, B_STONE), game_settle(&g, bx, by - 1, bz + 2);
        CHECK(world_get(w, bx, by, bz + 2) == B_AIR, "nothing under it: it goes");
    }
    /* bones make it grow */
    foe_yard(&g, B_GRASS, 0);
    world_edit(w, bx, by - 1, bz + 2, B_WET_SOIL), world_edit(w, bx, by, bz + 2, S_CROP);
    hold(&g, I_BONES, 9), g.player.yaw = 0, g.player.pitch = -DEG(35);
    for (int k = 0; k < 5; k++)
        calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == S_CROP + CROP_STAGES - 1 && g.inv[0].count >= 6 && g.inv[0].count < 9, "bones: stage %d, %d left", crop_stage(world_get(w, bx, by, bz + 2)), g.inv[0].count);
    /* reeds by the water go up to three, and stop; away from water they don't */
    foe_yard(&g, B_GRASS, 0);
    world_edit(w, bx + 2, by - 1, bz + 2, B_WATER), world_edit(w, bx + 1, by, bz + 2, B_REEDS), world_edit(w, bx - 3, by, bz + 2, B_REEDS);
    for (int k = 0; k < 9000; k++)
        growth_update(&g.growth, w, bx, bz, 0, 1000);
    CHECK(world_get(w, bx + 1, by + 2, bz + 2) == B_REEDS && world_get(w, bx + 1, by + 3, bz + 2) == B_AIR && world_get(w, bx - 3, by + 1, bz + 2) == B_AIR, "reeds");

    /* a tree felled: its leaves fall, all of them, and leave a sapling or so; standing, none does */
    for (int kind = 0; kind < SAPLINGS; kind++) {
        foe_yard(&g, B_GRASS, 0), drops_reset(&g.drops, 1), leaves_reset(&g.leaves, 5);
        g.player.pitch = 0, hold(&g, 0, 0);
        const int tx = bx + 4, tz = bz + 4;
        int up = 0;
        for (uint32_t r = 1; r < 60 && !up; r++)
            up = growth_tree(w, tx, by, tz, kind, r * 7919u);
        if (!up)
            continue;
        int leaves = 0, left = 0, logs = 0;
#define EACH for (int x = tx - 9; x <= tx + 9; x++) for (int z = tz - 9; z <= tz + 9; z++) for (int y = by; y < WORLD_H; y++)
        EACH {
            const Block b = world_get(w, x, y, z);
            leaves += leaf_kind(b) >= 0, logs += b != B_AIR && leaf_kind(b) < 0;
        }
        EACH if (leaf_kind(world_get(w, x, y, z)) >= 0)
            leaves_poke(&g.leaves, w, x, y - 1, z);
        calm(&g, none, 600);
        EACH left += leaf_kind(world_get(w, x, y, z)) >= 0;
        CHECK(leaves > 8 && left == leaves, "tree %d stands: %d of %d leaves", kind, left, leaves);
        world_edit(w, tx - 3, by, tz, (Block)(S_KEPT + 1));            /* someone's own */
        CHECK(world_get(w, tx - 3, by, tz) == B_NEEDLES, "leaves put there look like leaves");
        EACH {
            const Block b = world_get(w, x, y, z);
            if (b != B_AIR && leaf_kind(b) < 0)
                world_edit(w, x, y, z, B_AIR), game_settle(&g, x, y, z);
        }
        int fell = 0, ms = 0;
        for (; ms < 200000 && !fell; ms += 5000) {
            calm(&g, none, 150);
            left = 0;
            EACH left += leaf_kind(world_get(w, x, y, z)) >= 0;
            fell = left <= 1;
        }
        CHECK(left == 1 && world_get(w, tx - 3, by, tz) == B_NEEDLES, "tree %d of %d logs down: %d of %d leaves left (after %d ms)", kind, logs, left, leaves, ms);
#undef EACH
    }
    /* what you put there stays, saved and all */
    foe_yard(&g, B_GRASS, 0);
    hold(&g, B_LEAVES, 5), g.player.pitch = -DEG(35);
    calm(&g, none, 10), calm(&g, use, 1), calm(&g, none, 1);
    CHECK(world_get(w, bx, by, bz + 2) == B_LEAVES && world_changed_to(w, bx, by, bz + 2) == S_KEPT, "leaves by hand");
    leaves_poke(&g.leaves, w, bx, by + 1, bz + 2), calm(&g, none, 90);
    CHECK(world_get(w, bx, by, bz + 2) == B_LEAVES, "they stay");
    static uint8_t buf[600000];
    static Game b;
    const long n = save_size(&g);
    CHECK(n <= (long)sizeof buf && save_write(&g, buf) == n && game_load(&b, buf, n) == 0, "saved and loaded: %ld", n);
    CHECK(world_changed_to(&b.world, bx, by, bz + 2) == S_KEPT && world_get(&b.world, bx, by, bz + 2) == B_LEAVES, "and there they are");
    game_free(&b), game_free(&g);

    /* a village's field has some of each */
    CHECK(raw_block(raw_of(S_CROP + CROP_STAGES - 1)) == S_CROP + CROP_STAGES - 1 && raw_block(raw_of(S_CROP + 2 * CROP_STAGES - 1)) == S_CROP + 2 * CROP_STAGES - 1 &&
          raw_block(raw_of(S_WART + 1)) == S_WART + 1 && raw_of(S_CROP + CROP_STAGES - 1) != raw_of(S_CROP + 2 * CROP_STAGES - 1), "their bytes in the making");
    CHECK(animal_likes(A_PIG, I_CARROT) && animal_likes(A_CHICKEN, I_PUMPKIN_SEEDS), "what animals like of it");
}

/* ---- hoppers, droppers, dispensers, observers, comparators ---- */
static Slot *in_chest(Game *g, int dx, int dy, int dz)
{
    const int i = game_keep_chest(g, FLOOR(g->spawn_x) + dx, 40 + dy, FLOOR(g->spawn_z) + dz);
    return g->chests.all[i].s;
}
static int chest_has(Game *g, int dx, int dy, int dz, int item)
{
    const Slot *const s = in_chest(g, dx, dy, dz);
    int n = 0;
    for (int i = 0; i < CHEST_SLOTS; i++)
        n += s[i].count && s[i].item == item ? s[i].count : 0;
    return n;
}
static void chests_none(Game *g) { while (g->chests.n) chests_drop(&g->chests, 0); }

static void test_machines(void)
{
    static Game g, b;
    static uint8_t buf[600000];
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for machines");
    const Input none = {0};
    World *const w = &g.world;
    const int X = FLOOR(g.spawn_x), Z = FLOOR(g.spawn_z);

    /* a chest over a hopper over a chest; a line of hoppers; a spark holds them */
    yard_again(&g), chests_none(&g);
    put_at(&g, 0, 2, 5, B_CHEST), put_at(&g, 0, 1, 5, S_HOPPER + 4), put_at(&g, 0, 0, 5, B_CHEST);
    in_chest(&g, 0, 2, 5)[3] = (Slot){.item = I_COAL, .count = 20};
    in_chest(&g, 0, 2, 5)[4] = (Slot){.item = I_IRON_PICK, .count = 1, .wear = 7, .enchant = ENCHANT(E_SILK, 1)};
    calm(&g, none, 60);
    const int after3 = chest_has(&g, 0, 0, 5, I_COAL);
    CHECK(after3 >= 5 && after3 <= 8, "three seconds: %d pieces down", after3);
    calm(&g, none, 180);
    int kept = 0;
    for (int i = 0; i < CHEST_SLOTS; i++) {
        const Slot s = in_chest(&g, 0, 0, 5)[i];
        kept += s.item == I_IRON_PICK && s.wear == 7 && s.enchant == ENCHANT(E_SILK, 1);
    }
    CHECK(chest_has(&g, 0, 0, 5, I_COAL) == 20 && !chest_has(&g, 0, 2, 5, I_COAL) && kept == 1, "all of it, and the pick as it was");
    in_chest(&g, 0, 2, 5)[0] = (Slot){.item = I_COAL, .count = 20};
    put_at(&g, 1, 1, 5, B_SPARK_BLOCK);
    calm(&g, none, 60);
    CHECK(chest_has(&g, 0, 2, 5, I_COAL) == 20, "with a spark it holds still");
    put_at(&g, 1, 1, 5, B_AIR);
    yard_again(&g), chests_none(&g);
    for (int i = 0; i < 6; i++)
        put_at(&g, -5 + i, 0, 5, S_HOPPER + SIDE_E);
    put_at(&g, 1, 0, 5, S_TWIN + SIDE_E), put_at(&g, 2, 0, 5, S_TWIN + SIDE_W);
    for (int i = 0; i < CHEST_SLOTS; i++)                              /* its near half is full */
        in_chest(&g, 1, 0, 5)[i] = (Slot){.item = B_DIRT, .count = 64};
    drops_item(&g.drops, B_STONE, 30, FIX(X - 5) + FIX_ONE / 2, FIX(42), FIX(Z + 5) + FIX_ONE / 2);
    calm(&g, none, 420);
    CHECK(chest_has(&g, 2, 0, 5, B_STONE) == 30, "off the ground, along six hoppers, into the big chest's other half: %d", chest_has(&g, 2, 0, 5, B_STONE));

    /* a furnace fed from above and the side, emptied below */
    yard_again(&g), chests_none(&g);
    put_at(&g, 0, 1, 5, B_FURNACE), put_at(&g, 0, 2, 5, S_HOPPER + 4), put_at(&g, 1, 1, 5, S_HOPPER + SIDE_W), put_at(&g, 0, 0, 5, S_HOPPER + SIDE_W), put_at(&g, -1, 0, 5, B_CHEST);
    in_chest(&g, 0, 2, 5)[0] = (Slot){.item = I_BEEF, .count = 3}, in_chest(&g, 0, 2, 5)[1] = (Slot){.item = B_DIRT, .count = 1};
    in_chest(&g, 1, 1, 5)[0] = (Slot){.item = I_COAL, .count = 2}, in_chest(&g, 1, 1, 5)[1] = (Slot){.item = I_BEEF, .count = 1};
    calm(&g, none, 700);
    CHECK(chest_has(&g, -1, 0, 5, I_COOKED_BEEF) == 3 && chest_has(&g, 0, 2, 5, B_DIRT) == 1 && chest_has(&g, 1, 1, 5, I_BEEF) == 1, "an oven that runs by itself: %d done", chest_has(&g, -1, 0, 5, I_COOKED_BEEF));

    /* a dropper: one thing at each new spark, out before it or into a chest */
    yard_again(&g), chests_none(&g), drops_reset(&g.drops, 3);
    put_at(&g, 0, 0, 6, S_DROPPER + SIDE_S), put_at(&g, 0, 1, 6, B_AIR);
    in_chest(&g, 0, 0, 6)[8] = (Slot){.item = I_ARROW, .count = 5};
    for (int k = 0; k < 2; k++) {
        put_at(&g, 1, 0, 6, B_SPARK_BLOCK), calm(&g, none, 20);
        put_at(&g, 1, 0, 6, B_AIR), calm(&g, none, 10);
    }
    CHECK(chest_has(&g, 0, 0, 6, I_ARROW) == 3 && had_of(&g, I_ARROW) == 2, "two sparks, two things: %d left, %d out", chest_has(&g, 0, 0, 6, I_ARROW), had_of(&g, I_ARROW));
    put_at(&g, 0, 0, 7, B_CHEST);
    put_at(&g, 1, 0, 6, B_SPARK_BLOCK), calm(&g, none, 20);
    CHECK(chest_has(&g, 0, 0, 7, I_ARROW) == 1, "into the chest");
    /* saved with its spark: loaded, it does not go off again */
    put_at(&g, 5, 0, 5, S_DOOR + 2), put_at(&g, 5, 1, 5, S_DOOR + 6), calm(&g, none, 4), put_at(&g, 4, 0, 5, S_LEVER + 5), calm(&g, none, 6);
    const int door_was = got_at(&g, 5, 0, 5);
    const long n = save_size(&g);
    CHECK(n <= (long)sizeof buf && save_write(&g, buf) == n && game_load(&b, buf, n) == 0, "saved and loaded");
    calm(&b, none, 40);
    CHECK(chest_has(&b, 0, 0, 7, I_ARROW) == 1 && chest_has(&b, 0, 0, 6, I_ARROW) == 2, "loaded: the dropper rests");
    CHECK(world_get(&b.world, X + 5, 40, Z + 5) == door_was, "and a door its spark holds open stays so");
    game_free(&b);

    /* what a dispenser does with things */
    static const struct { Item in; int before; int left; const char *what; } D[] = {
        {I_ARROW, B_AIR, 0, "arrow"}, {I_WATER_BUCKET, B_AIR, I_BUCKET, "water"}, {I_LAVA_BUCKET, B_AIR, I_BUCKET, "lava"}, {I_BUCKET, B_WATER, I_WATER_BUCKET, "bucket"},
        {I_LIGHTER, B_KEG, I_LIGHTER, "lighter"}, {B_KEG, B_AIR, 0, "keg"}, {I_BONES, S_WHEAT, 0, "bones"}, {I_SPLASH + 3, B_AIR, 0, "bottle"}, {I_BOAT, B_WATER, 0, "boat"},
        {I_CART, S_RAIL, 0, "cart"}, {B_DIRT, B_AIR, 0, "dirt"}, {I_BONES, B_AIR, I_BONES, "bones for nothing"}, {B_DIRT, B_STONE, B_DIRT, "a wall before it"}};
    for (unsigned k = 0; k < sizeof D / sizeof *D; k++) {
        yard_again(&g), chests_none(&g), drops_reset(&g.drops, 3), arrows_reset(&g.arrows);
        g.health = HEALTH_MAX;
        put_at(&g, 6, 0, 6, S_DISPENSER + SIDE_E);
        if (D[k].before == S_WHEAT)
            put_at(&g, 7, -1, 6, B_WET_SOIL);
        put_at(&g, 7, 0, 6, D[k].before);
        const int boats = g.boats.b[0].alive, carts = g.carts.c[0].alive;
        in_chest(&g, 6, 0, 6)[4] = (Slot){.item = D[k].in, .count = 1};
        calm(&g, none, 3), put_at(&g, 6, 0, 5, B_SPARK_BLOCK);
        int shot = 0, flew = 0;
        for (int i = 0; i < 6; i++) {
            calm(&g, none, 1);
            for (int a = 0; a < ARROWS_MAX; a++)
                shot |= g.arrows.a[a].ms > 0 && g.arrows.a[a].vx > FIX(5);
            for (int a = 0; a < FLASKS; a++)
                flew |= g.flasks.f[a].ms > 0;
        }
        const Slot left = in_chest(&g, 6, 0, 6)[4];
        CHECK((left.count ? left.item : 0) == D[k].left, "%s: %s left", D[k].what, left.count ? item_name(left.item) : "nothing");
        const int at = got_at(&g, 7, 0, 6);
        const int ok = k == 0 ? shot : k == 1 ? at == B_WATER : k == 2 ? at == B_LAVA : k == 3 ? at == B_AIR : k == 4 ? at == B_AIR && g.falls.n == 1 && left.wear == 1 : k == 5 ? g.falls.n == 1
                     : k == 6 ? at > S_WHEAT || at == B_WHEAT : k == 7 ? flew : k == 8 ? !boats || g.boats.b[0].alive : k == 9 ? !carts || g.carts.c[0].alive : k == 10 ? had_of(&g, B_DIRT) == 1 : 1;
        CHECK(ok, "%s does its work (%d there)", D[k].what, at);
    }

    /* an observer: a moment's spark when what it looks at changes, and only then */
    yard_again(&g);
    put_at(&g, 0, 0, 6, S_OBSERVER + SIDE_E), put_at(&g, -1, 0, 6, S_WIRE), put_at(&g, -2, 0, 6, B_LAMP);
    int lit = 0, went = 0, was = 0;
    calm(&g, none, 40);
    CHECK(got_at(&g, -2, 0, 6) == B_LAMP && got_at(&g, 0, 0, 6) == S_OBSERVER + SIDE_E, "nothing changes: nothing");
    world_edit(w, X + 1, 40, Z + 6, B_STONE);                          /* (nobody tells the wiring) */
    for (int i = 0; i < 40; i++) {
        calm(&g, none, 1);
        const int now = got_at(&g, -2, 0, 6) == B_LAMP_LIT;
        lit += now, went += now && !was, was = now;
    }
    CHECK(went == 1 && lit >= 2 && lit <= 8 && !was, "one flash of the lamp: %d, for %d beats", went, lit);
    CHECK(!g.spark.dirty, "and all is still again");

    /* a comparator: how strong a spark is, goes on as strong; how full a chest is */
    yard_again(&g), chests_none(&g);
    put_at(&g, -10, 0, 6, B_SPARK_BLOCK);
    for (int i = 0; i < 6; i++)
        put_at(&g, -9 + i, 0, 6, S_WIRE);
    put_at(&g, -3, 0, 6, S_COMPARE + SIDE_E);
    for (int i = 0; i < 14; i++)
        put_at(&g, -2 + i, 0, 6, S_WIRE);
    calm(&g, none, 20);
    int far = 0;
    for (int i = 0; i < 14; i++)
        far += got_at(&g, -2 + i, 0, 6) == S_WIRE + 1;
    CHECK(far == 10, "five blocks of wire used up ten are left: %d", far);
    put_at(&g, -3, 0, 5, S_WIRE), put_at(&g, -3, 0, 4, S_WIRE), put_at(&g, -3, 0, 3, B_SPARK_BLOCK);       /* 14 at its side */
    calm(&g, none, 20);
    CHECK(got_at(&g, -2, 0, 6) == S_WIRE, "a stronger one at its side stops it");
    put_at(&g, -3, 0, 3, B_AIR), calm(&g, none, 20);
    CHECK(got_at(&g, -2, 0, 6) == S_WIRE + 1, "gone: on again");
    yard_again(&g), chests_none(&g);
    put_at(&g, 0, 0, 6, B_CHEST), put_at(&g, 1, 0, 6, S_COMPARE + SIDE_E);
    for (int i = 0; i < 16; i++)
        put_at(&g, 2 + i, 0, 6, S_WIRE);
    static const int FULL[][2] = {{0, 0}, {1, 1}, {64, 1}, {27 * 32, 8}, {27 * 64, 15}, {27 * 64 - 1, 14}};
    for (unsigned k = 0; k < sizeof FULL / sizeof *FULL; k++) {
        int left = FULL[k][0];
        for (int i = 0; i < CHEST_SLOTS; i++) {
            const int c = left > 64 ? 64 : left;
            in_chest(&g, 0, 0, 6)[i] = c ? (Slot){.item = B_DIRT, .count = (unsigned)c} : (Slot){0}, left -= c;
        }
        calm(&g, none, 20), far = 0;
        for (int i = 0; i < 16; i++)
            far += got_at(&g, 2 + i, 0, 6) == S_WIRE + 1;
        CHECK(far == FULL[k][1], "%d in the chest: %d strong, not %d", FULL[k][0], FULL[k][1], far);
    }
    put_at(&g, 1, 0, 6, S_COMPARE + SIDE_E + 4), put_at(&g, 1, 0, 5, S_WIRE), put_at(&g, 1, 0, 4, S_REPEATER + SIDE_S + 4);       /* takes 15 away */
    put_at(&g, 1, 0, 3, B_SPARK_BLOCK);
    calm(&g, none, 20);
    CHECK(got_at(&g, 2, 0, 6) == S_WIRE, "14 less 15: nothing");
    put_at(&g, 1, 0, 3, B_AIR), calm(&g, none, 20), far = 0;
    for (int i = 0; i < 16; i++)
        far += got_at(&g, 2 + i, 0, 6) == S_WIRE + 1;
    CHECK(far == 14, "and with nothing to take away 14: %d", far);
    hold(&g, 0, 0), player_place(&g.player, w, FIX(X + 1) + FIX_ONE / 2, FIX(40), FIX(Z + 8) + FIX_ONE / 2);
    look_at(&g, 1, 0, 6);
    press_ok(&g);
    CHECK(((got_at(&g, 1, 0, 6) - S_COMPARE) & 4) == 0, "Enter changes what it does (%d)", got_at(&g, 1, 0, 6) - S_COMPARE);

    /* a farm that runs by itself: the observer sees its stem has a melon, the piston breaks it, a hopper takes it to the chest */
    yard_again(&g), chests_none(&g), drops_reset(&g.drops, 9);
    player_place(&g.player, w, FIX(X - 8) + FIX_ONE / 2, FIX(40), FIX(Z - 4) + FIX_ONE / 2);
    for (int dx = 2; dx <= 4; dx++)
        for (int dz = 4; dz <= 7; dz++)
            put_at(&g, dx, 0, dz, B_STONE);
    put_at(&g, 3, -1, 5, S_HOPPER + SIDE_W), put_at(&g, 2, -1, 5, B_CHEST);
    put_at(&g, 3, -1, 6, B_WET_SOIL), put_at(&g, 3, 0, 6, S_CROP + CROP_STAGES * CROP_MELON + CROP_STAGES - 1), put_at(&g, 3, 0, 5, B_AIR);
    put_at(&g, 4, 0, 5, S_PISTON + SIDE_W), put_at(&g, 3, 1, 6, S_OBSERVER + DIR_DOWN), put_at(&g, 3, 1, 5, B_STONE), put_at(&g, 3, 2, 6, S_WIRE), put_at(&g, 3, 2, 5, S_WIRE), put_at(&g, 4, 1, 5, B_STONE), put_at(&g, 4, 2, 5, S_WIRE);
    calm(&g, none, 20);
    for (int k = 0; k < 3; k++) {
        put_at(&g, 3, 0, 5, B_MELON);
        calm(&g, none, 80);
        CHECK(got_at(&g, 3, 0, 5) == B_AIR && got_at(&g, 4, 0, 5) == S_PISTON + SIDE_W, "melon %d broken, the piston back (%d %d)", k, got_at(&g, 3, 0, 5), got_at(&g, 4, 0, 5));
    }
    calm(&g, none, 200);
    CHECK(chest_has(&g, 2, -1, 5, I_MELON_SLICE) >= 6, "slices in the chest: %d", chest_has(&g, 2, -1, 5, I_MELON_SLICE));

    /* whatever is thrown together does not hang or run over anything */
    uint32_t r = 77;
    for (int round = 0; round < 6; round++) {
        yard_again(&g), chests_none(&g), drops_reset(&g.drops, 9);
        for (int i = 0; i < 260; i++) {
            r = r * 1103515245u + 12345u;
            const int pick = (int)(r >> 16) % 12, spin = (int)(r >> 8 & 0xFF);
            const Block put = (Block)(pick < 4 ? S_WIRE : pick == 4 ? S_OBSERVER + spin % 6 : pick == 5 ? S_COMPARE + spin % 8 : pick == 6 ? S_HOPPER + spin % 5 : pick == 7 ? S_DISPENSER + spin % 12
                                    : pick == 8 ? S_PISTON + spin % 5 + 10 * (spin >> 7) : pick == 9 ? S_SPARK_TORCH : pick == 10 ? S_REPEATER + spin % 4 : B_CHEST);
            const int dx = (int)(r >> 20) % 12 - 6, dz = (int)(r >> 12) % 12 + 2, dy = (int)(r >> 27) % 3;
            put_at(&g, dx, dy, dz, put);
            if (pick >= 6 && pick <= 7)
                in_chest(&g, dx, dy, dz)[spin % 5] = (Slot){.item = (Item)(spin & 1 ? I_ARROW : B_DIRT), .count = 9};
        }
        g.health = HEALTH_MAX;
        calm(&g, none, 200);
    }
    CHECK(1, "a heap of machines");
    game_free(&g);
}

/* From high up, looking down: the far land stops at the top of the screen (it went on into the memory before it). */
static void test_high(void)
{
    static Game g;
    static uint16_t room[SCREEN_W * (SCREEN_H + 16)];
    uint16_t *const fb = room + SCREEN_W * 8;
    CHECK(game_init(&g, 777, MODE_CREATIVE) == 0, "a world to fly over");
    const Input none = {0};
    calm(&g, none, 200);
    for (int k = 0; k < 400 && far_ready(&g.far, FAR_LEVELS - 1, g.player.x, g.player.z) < FAR_BLOCKS - 64; k++)
        g.player.flying = g.player.can_fly = 1, calm(&g, none, 30);
    long over = 0, views = 0;
    for (int up = 50; up < 330; up += 23)
        for (int down = 0; down <= 60; down += 4)
            for (int half = 0; half < 2; half++) {
                memset(room, 0x5A, sizeof room);
                g.player.y = FIX(up), g.player.yaw = DEG(up * 7 % 360), g.player.pitch = -DEG(down);
                game_draw(&g, fb, 1 + half), views++;
                for (int i = 0; i < SCREEN_W * 8; i++)
                    over += room[i] != 0x5A5A || room[SCREEN_W * (SCREEN_H + 8) + i] != 0x5A5A;
            }
    CHECK(!over, "%ld dots outside the screen in %ld views from high up", over, views);
    game_free(&g);
}

/* 3.0, the sea: plants that stand in water, reefs, and fish. */
static int thing_at(const Game *g, int dx, int dy, int dz)
{
    return world_thing(&g->world, FLOOR(g->spawn_x) + dx, 40 + dy, FLOOR(g->spawn_z) + dz);
}
static void pool_again(Game *g)
{
    foe_yard(g, B_SAND, 1);
    for (int dx = -12; dx <= 12; dx++)                       /* a floor of sand under four blocks of water */
        for (int dz = -12; dz <= 12; dz++)
            world_edit(&g->world, FLOOR(g->spawn_x) + dx, 35, FLOOR(g->spawn_z) + dz, B_SAND);
    spark_reset(&g->spark), falls_reset(&g->falls), water_reset(&g->water), drops_reset(&g->drops, 3);
    g->day_ms = 0, g->player.y = FIX(37), g->player.vx = g->player.vy = g->player.vz = 0;
    g->air_ms = AIR_MS;
}
static void test_sea(void)
{
    static Game g, b;
    static uint8_t buf[600000];
    CHECK(game_init(&g, 777, MODE_SURVIVAL) == 0, "a world with a pool");
    World *const w = &g.world;
    const Input none = {0};
    /* each of its plants, put on the bottom: water all the same, and it goes with the right tool alone */
    static const struct { Item item; Block first; int gives; } PLANTS[] = {
        {I_SEAGRASS, S_SEAGRASS, 0}, {I_KELP, S_KELP_TOP, 1}, {I_CORAL, S_CORAL, 0}, {I_CORAL + 4, S_CORAL + 4, 0}};
    for (int k = 0; k < 4; k++)
        for (int way = 0; way < 3; way++) {                  /* by hand, with shears, with Silk */
            pool_again(&g);
            hold(&g, PLANTS[k].item, 3);
            look_at(&g, 0, -5, 2);
            const Player still = g.player;
            press_ok(&g);
            CHECK(thing_at(&g, 0, -4, 2) == PLANTS[k].first && got_at(&g, 0, -4, 2) == B_WATER && g.inv[0].count == 2, "%s planted: %d in %d, %d left", item_name(PLANTS[k].item),
                  thing_at(&g, 0, -4, 2), got_at(&g, 0, -4, 2), g.inv[0].count);
            hold(&g, way == 1 ? I_SHEARS : way == 2 ? I_IRON_PICK : 0, way ? 1 : 0);
            if (way == 2)
                g.inv[0].enchant = ENCHANT(E_SILK, 1);
            const Input dig = {.break_held = 1};
            for (int f = 0; f < 200 && thing_at(&g, 0, -4, 2) != B_WATER; f++) {
                g.player = still, look_at(&g, 0, -4, 2);
                game_update(&g, &dig, 33);
            }
            const int want = PLANTS[k].gives || (way == 1 && PLANTS[k].item == I_SEAGRASS) || (way == 2 && PLANTS[k].item >= I_CORAL);
            CHECK(thing_at(&g, 0, -4, 2) == B_WATER && got_at(&g, 0, -4, 2) == B_WATER, "%s broken: water again", item_name(PLANTS[k].item));
            CHECK(had_of(&g, PLANTS[k].item) == want, "%s, way %d: %d to have, not %d", item_name(PLANTS[k].item), way, had_of(&g, PLANTS[k].item), want);
        }
    /* none of them on dry land */
    yard_again(&g), hold(&g, I_KELP, 3), look_at(&g, 0, -1, 2), press_ok(&g);
    CHECK(got_at(&g, 0, 0, 2) == B_AIR && g.inv[0].count == 3, "no kelp on dry land");
    /* a stalk, cut below, comes down whole; the ground gone, all goes */
    pool_again(&g), hold(&g, 0, 0);
    const int bx = FLOOR(g.spawn_x), bz = FLOOR(g.spawn_z);
    for (int k = 0; k < 4; k++)
        put_at(&g, 3, -4 + k, 3, k == 3 ? S_KELP_TOP : S_KELP);
    put_at(&g, 4, -4, 3, S_SEA_TALL), put_at(&g, 4, -3, 3, S_SEA_TALL_TOP);
    put_at(&g, 5, -4, 3, S_CORAL + 2);
    game_settle(&g, bx + 3, 37, bz + 3), game_settle(&g, bx + 4, 36, bz + 3);
    CHECK(thing_at(&g, 3, -1, 3) == S_KELP_TOP && thing_at(&g, 4, -3, 3) == S_SEA_TALL_TOP && thing_at(&g, 5, -4, 3) == S_CORAL + 2, "they stand");
    put_at(&g, 3, -3, 3, B_WATER), game_settle(&g, bx + 3, 37, bz + 3);
    CHECK(thing_at(&g, 3, -4, 3) == S_KELP_TOP && thing_at(&g, 3, -2, 3) == B_WATER && thing_at(&g, 3, -1, 3) == B_WATER && had_of(&g, I_KELP) == 2, "cut: %d %d %d, %d fell",
          thing_at(&g, 3, -4, 3), thing_at(&g, 3, -2, 3), thing_at(&g, 3, -1, 3), had_of(&g, I_KELP));
    for (int dx = 3; dx < 6; dx++)
        put_at(&g, dx, -5, 3, B_AIR), game_settle(&g, bx + dx, 35, bz + 3);
    CHECK(thing_at(&g, 3, -4, 3) == B_WATER && thing_at(&g, 4, -4, 3) == B_WATER && thing_at(&g, 4, -3, 3) == B_WATER && thing_at(&g, 5, -4, 3) == B_WATER, "no ground, no plants");
    /* kelp someone planted goes up to under the surface, and no higher */
    pool_again(&g);
    put_at(&g, 2, -4, 4, S_KELP_TOP);
    for (int k = 0; k < 9000; k++)
        growth_update(&g.growth, w, bx, bz, 0, 1000);
    CHECK(thing_at(&g, 2, -4, 4) == S_KELP && thing_at(&g, 2, -2, 4) == S_KELP_TOP && thing_at(&g, 2, -1, 4) == B_WATER, "kelp grown: %d %d %d", thing_at(&g, 2, -4, 4), thing_at(&g, 2, -2, 4), thing_at(&g, 2, -1, 4));
    /* bones on the bottom bring up seagrass */
    hold(&g, I_BONES, 3), g.player.y = FIX(37), look_at(&g, 0, -5, 2), press_ok(&g);
    int grass = 0;
    for (int dx = -3; dx <= 3; dx++)
        for (int dz = -1; dz <= 5; dz++)
            grass += thing_at(&g, dx, -4, dz) == S_SEAGRASS;
    CHECK(grass >= 4 && g.inv[0].count == 2, "a meadow of %d", grass);
    /* saved and read, they stand where they stood */
    put_at(&g, 6, -4, 3, S_CORAL + 3), put_at(&g, 6, -5, 4, B_CORAL + 1);
    const long n = save_size(&g) < (long)sizeof buf ? save_write(&g, buf) : 0;
    CHECK(n > 0 && game_load(&b, buf, n) == 0, "saved and read");
    CHECK(thing_at(&b, 6, -4, 3) == S_CORAL + 3 && got_at(&b, 6, -4, 3) == B_WATER && got_at(&b, 6, -5, 4) == B_CORAL + 1 && thing_at(&b, 2, -2, 4) == S_KELP_TOP, "the sea as it was");
    game_free(&b);

    /* the sea as it comes: on the bottom, in water, more than one kind of bed; the same each time */
    static World a, c;
    CHECK(!world_alloc(&a) && !world_alloc(&c), "memory for two seas");
    long sum = 0, kinds[5] = {0}, most = 0, bad = 0, unlike = 0, chunks = 0;
    a.seed = c.seed = 777;
    for (int i = 0; i < 40000 && chunks < 260; i++) {
        const int cx = i % 200 - 100, cz = i / 200 - 100;
        if (worldgen_height(777, cx * CHUNK + 8, cz * CHUNK + 8) > SEA_LEVEL - 5)
            continue;
        chunks++;
        worldgen_chunk(&a, cx, cz), worldgen_chunk(&c, cx, cz);
        const ShapeSlot *s = &a.shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)], *t = &c.shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)];
        long here = 0;
        for (int k = 0; k < s->n; k++) {
            if (!shape_sea(s->id[k]))
                continue;
            const int x = cx * CHUNK + (s->at[k] >> 10), z = cz * CHUNK + (s->at[k] >> 6 & 15), y = s->at[k] & 63;
            const Block low = world_thing(&a, x, y - 1, z);
            here++, kinds[s->id[k] == S_SEAGRASS ? 0 : s->id[k] < S_KELP ? 1 : s->id[k] < S_CORAL ? 2 : 3]++;
            bad += world_get(&a, x, y, z) != B_WATER || y >= SEA_LEVEL || low == B_WATER || low == B_AIR || (s->id[k] >= S_KELP && s->id[k] < S_CORAL ? shape_sea(low) && low != S_KELP : s->id[k] == S_SEA_TALL_TOP ? low != S_SEA_TALL : shape_sea(low));
        }
        unlike += s->n != t->n || memcmp(s->id, t->id, (size_t)s->n * sizeof *s->id) || memcmp(s->at, t->at, (size_t)s->n * sizeof *s->at);
        for (int x = 0; x < CHUNK; x++)
            for (int z = 0; z < CHUNK; z++)
                for (int y = 1; y < SEA_LEVEL; y++) {
                    const Block o = world_get(&a, cx * CHUNK + x, y, cz * CHUNK + z);
                    kinds[4] += o >= B_CORAL && o <= B_CORAL_LAST;
                }
        sum += here, most = here > most ? here : most;
    }
    printf("  %ld chunks of sea: seagrass %ld, tall %ld, kelp %ld, coral %ld and %ld blocks; most in one %ld\n", chunks, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], most);
    CHECK(chunks > 100 && !bad && !unlike && kinds[0] && kinds[1] && kinds[2] && kinds[3] && kinds[4], "a sea floor: %ld wrong, %ld chunks unlike", bad, unlike);
    world_free(&a), world_free(&c);

    /* every box of a fish has its sides painted: thick ones both flanks, fins two */
    for (int kind = A_COD; kind <= A_SALMON; kind++) {
        const PicModel *const m = pic_animal(kind, 0);
        int bare = 0;
        for (int k = 0; k < m->n; k++)
            bare += m->p[k].face[0] == PIC_NONE || m->p[k].face[1] == PIC_NONE;
        CHECK(m->n >= 4 && !bare, "%s: %d boxes without a flank", animal_name(kind), bare);
    }
    /* fish: in water and nowhere else, away from you when struck, and what they leave */
    for (int kind = A_COD; kind <= A_SALMON; kind++) {
        pool_again(&g);
        int out = 0, i = -1;
        for (int k = 0; k < 4; k++)
            i = animals_put(&g.animals, kind, FIX(bx - 3 + 2 * k) + FIX_ONE / 2, FIX(37), FIX(bz + 5) + FIX_ONE / 2, DEG(90 * k));
        fix went = 0;
        const fix x0 = g.animals.a[i].x;
        for (int f = 0; f < 3000; f++) {
            g.animals.spawn_ms = -100000, g.player.y = FIX(37), g.air_ms = AIR_MS;
            game_update(&g, &none, 33);
            for (int k = 0; k < ANIMALS_MAX; k++)
                if (g.animals.a[k].alive)
                    out += world_get(w, FLOOR(g.animals.a[k].x), FLOOR(g.animals.a[k].y), FLOOR(g.animals.a[k].z)) != B_WATER;
            const fix d = g.animals.a[i].x > x0 ? g.animals.a[i].x - x0 : x0 - g.animals.a[i].x;
            went = d > went ? d : went;
        }
        int left = 0;
        for (int k = 0; k < ANIMALS_MAX; k++)
            left += g.animals.a[k].alive;
        CHECK(!out && left == 4 && went > FIX(2), "%s: %d times out of the water, %d of 4 there, %.1f blocks swum", animal_name(kind), out, left, went / 65536.0);
        const Item leaves = kind == A_COD ? I_FISH : I_SALMON;
        const int had = had_of(&g, leaves);
        hold(&g, 0, 0);
        for (int f = 0; f < 400 && g.animals.a[i].alive; f++) {     /* struck, over and over */
            Animal *const a1 = &g.animals.a[i];
            if (!a1->dying_ms)
                a1->x = FIX(bx) + FIX_ONE / 2, a1->z = FIX(bz + 2), a1->y = FIX(37), g.player.y = FIX(37);
            g.player.x = FIX(bx) + FIX_ONE / 2, g.player.z = FIX(bz) + FIX_ONE / 2, look_at(&g, 0, -3, 1);
            g.air_ms = AIR_MS, g.animals.spawn_ms = -100000;
            Input hit = {.break_held = f % 20 < 2};
            game_update(&g, &hit, 33);
        }
        CHECK(!g.animals.a[i].alive && had_of(&g, leaves) == had + 1, "%s caught by hand: alive %d, %d to have", animal_name(kind), g.animals.a[i].alive, had_of(&g, leaves));
    }
    game_free(&g);
}

/* 3.0: water, lava and portals move: in their tables while you walk, in their own dots while you stand. */
static int dots_off(const uint16_t *a, const uint16_t *b, int by)
{
    int n = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        const int r = (a[i] >> 11) - (b[i] >> 11), g = ((a[i] >> 5 & 63) - (b[i] >> 5 & 63)) / 2, c = (a[i] & 31) - (b[i] & 31);
        n += (r < 0 ? -r : r) > by || (g < 0 ? -g : g) > by || (c < 0 ? -c : c) > by;
    }
    return n;
}

static void test_waves(void)
{
    static Game g;
    static uint16_t sharp[SCREEN_W * SCREEN_H], one[SCREEN_W * SCREEN_H], two[SCREEN_W * SCREEN_H], base[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 31, MODE_CREATIVE) == 0, "a world");
    World *const w = &g.world;
    const Input none = {0};
    foe_yard(&g, B_STONE, 0);
    const int x = FLOOR(g.player.x), y = FLOOR(g.player.y), z = FLOOR(g.player.z);
    for (int i = -9; i < 0; i++)                    /* a pond with a floor of sand; lava; a portal; a fall */
        for (int k = 2; k < 12; k++)
            world_edit(w, x + i, y - 1, z + k, i < -4 ? B_LAVA : B_WATER), world_edit(w, x + i, y - 2, z + k, B_SAND);
    for (int i = 1; i < 5; i++)
        for (int q = 0; q < 3; q++)
            world_edit(w, x + i, y + q, z + 6, i < 3 ? S_PORTAL : S_FLOW + 7), world_edit(w, x + i, y + q, z + 7, B_STONE);
    world_edit(w, x - 2, y, z + 5, B_STONE);
    g.player.yaw = 0, g.player.pitch = -DEG(20), g.hud_off = 1, g.animals.spawn_ms = -1000000;
    animals_leave(&g.animals, 1), game_update(&g, &none, 40);
    g.clock_off = 0, g.day_ms = 400000, g.weather.level = 0;
    /* walking: another picture each beat; stopped, the tables are back as they were built */
    render_waves = 0;
    game_draw(&g, one, 2), game_draw(&g, one, 2);
    const uint32_t tables = render_table_sum();
    render_waves = 1;
    int moved = 0;
    for (int i = 0; i < 40; i++) {
        g.day_ms = 400000 + 50u * (uint32_t)i, game_draw(&g, two, 2);
        moved += i && memcmp(two, base, sizeof two), memcpy(base, two, sizeof base);
    }
    CHECK(moved >= 25 && dots_off(one, two, 0) > 4000, "it moves: %d of 39 pictures, %d dots", moved, dots_off(one, two, 0));
    g.day_ms = 400000, game_draw(&g, two, 2);
    const uint32_t then = render_table_sum();
    g.day_ms = 412345, game_draw(&g, base, 2), g.day_ms = 400000, game_draw(&g, base, 2);
    CHECK(!memcmp(base, two, sizeof two) && render_table_sum() == then && then != tables, "the same time, the same picture");
    render_waves = 0, game_draw(&g, two, 2);
    CHECK(!memcmp(one, two, sizeof two) && render_table_sum() == tables, "and held it is as it always was");
    /* standing: its dots, no more than those */
    render_waves = 1;
    for (int p = 0; p < 8; p++)
        game_draw_sharp(&g, sharp, p, 8);
    memcpy(base, sharp, sizeof base);
    CHECK(render_live_dots() > 9000, "%d dots of it move", render_live_dots());
    uint32_t keys[GAME_KEYS], was[GAME_KEYS];
    int beats = 0, least = 1 << 30;
    game_picture_keys(&g, 2, was);
    for (int i = 1; i < 40; i++) {
        g.day_ms = 400000 + 50u * (uint32_t)i, game_picture_keys(&g, 2, keys);
        beats += keys[KEY_LIVE] != was[KEY_LIVE], memcpy(was, keys, sizeof was);
        game_draw_over(&g, two, sharp, 1);
        /* the picture drawn anew at this time, a ray a pixel: all but the same */
        if (i % 13 == 0) {
            game_draw(&g, one, 1);
            const int off = dots_off(one, two, 4), stood = dots_off(one, base, 4);
            CHECK(off * 2 < stood, "as drawn anew: %d dots off, %d if nothing moved", off, stood);
        }
        const int d = dots_off(sharp, base, 0);
        least = d < least ? d : least;
        CHECK(d <= render_live_dots(), "only its own dots: %d", d);
    }
    CHECK(beats >= 18 && beats <= 39 && least > 1000, "%d beats in two seconds, at least %d dots", beats, least);
    g.day_ms = 403000, render_set_waves(403000), render_live_beat(sharp), memcpy(one, sharp, sizeof one);
    g.day_ms = 399000, render_set_waves(399000), render_live_beat(sharp), render_set_waves(403000), render_live_beat(sharp);
    CHECK(!memcmp(one, sharp, sizeof one), "it goes by the time alone, whatever came between");
    for (int i = 0; i < 8; i++)            /* dusk and night while standing, and walking on: the tables stay in step */
        g.day_ms = 600000u + 9000u * (uint32_t)i, game_draw(&g, two, 2);
    render_day_now(), render_waves = 0, game_draw(&g, one, 2);
    render_day_now(), game_draw(&g, two, 2);
    CHECK(!memcmp(one, two, sizeof one), "as the light turns too");
    render_waves = 1;
    /* the pictures' step: a beat puts the picture on the screen, and draws nothing */
    Still st;
    uint32_t k[GAME_KEYS] = {1, 2, 3, 4, 5, 6, 7};
    still_start(&st, 2);
    CHECK(still_next(&st, k, 1, STILL_READY) == STILL_DRAW && still_next(&st, k, 1, STILL_READY) == STILL_SHARPEN && still_next(&st, k, 1, STILL_READY) == STILL_SHARPEN && st.up, "sharp");
    CHECK(still_next(&st, k, 1, STILL_READY) == STILL_NAP, "nothing new");
    k[KEY_LIVE]++;
    CHECK(still_next(&st, k, 1, STILL_READY) == STILL_OVER && still_next(&st, k, 1, STILL_READY) == STILL_NAP, "a beat");
    k[KEY_LIVE] = 0;
    CHECK(still_next(&st, k, 1, STILL_READY) == STILL_NAP, "none of it in view");
    game_free(&g);
}


/* 3.0: particles (motes.h) */
static void test_motes(void)
{
    static Game g;
    static uint16_t plain[SCREEN_W * SCREEN_H], with[SCREEN_W * SCREEN_H], sharp[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 77, MODE_CREATIVE) == 0, "a world");
    World *const w = &g.world;
    const Input none = {0};
    foe_yard(&g, B_STONE, 0);
    const int x = FLOOR(g.player.x), y = FLOOR(g.player.y), z = FLOOR(g.player.z);
    g.player.yaw = g.player.pitch = 0, g.hud_off = 1, g.day_ms = 400000;
    animals_leave(&g.animals, 1), motes_reset(&g.motes);
    Motes *const m = &g.motes;
    m->realm = w->realm, m->rcx = NO_CHUNK;
    /* nothing about: nothing comes, and the picture is as it was */
    motes_level = 0;
    game_draw(&g, plain, 1);
    motes_level = 2;
    for (int i = 0; i < 60; i++)
        g.animals.spawn_ms = -100000, game_update(&g, &none, 40), g.day_ms = 400000;
    game_draw(&g, with, 1);
    CHECK(m->n < 4 && dots_off(plain, with, 0) < 60, "a bare yard gives off next to none (%d)", m->n);
    const int before = m->places[m->use];
    /* a torch smokes, a wall hides it */
    world_edit(w, x, y + 1, z + 4, S_TORCH);
    int most = 0;
    for (int i = 0; i < 100; i++)
        g.animals.spawn_ms = -100000, game_update(&g, &none, 40), most = m->n > most ? m->n : most;
    CHECK(m->places[m->use] == before + 1 && most >= 2 && most < 12, "a torch: %d places, %d puffs", m->places[m->use], most);
    Camera c;
    game_view_camera(&g, &c);
    motes_reset(m), m->realm = w->realm;
    motes_add(m, M_HEART, g.player.x, g.player.y + FIX(1), g.player.z + FIX(5), 0, 0, 0, 1);
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        plain[i] = with[i] = 0x1234;
    CHECK(motes_draw(m, with, w, &c, 0, 256, 0) == 1 && dots_off(plain, with, 0) > 20, "a heart, %d dots", dots_off(plain, with, 0));
    CHECK(motes_key(m, &c) != 0, "a still picture shows it");
    for (int q = 0; q < 3; q++)
        world_edit(w, x, y + q, z + 2, B_STONE);
    memcpy(with, plain, sizeof with), m->m[0].seen = 0;
    CHECK(!motes_draw(m, with, w, &c, 0, 256, 0) && !memcmp(plain, with, sizeof with), "none through a block");
    for (int q = 0; q < 3; q++)
        world_edit(w, x, y + q, z + 2, B_AIR);
    c.yaw += DEG(180), m->shown_beat = 0;
    CHECK(!motes_draw(m, with, w, &c, 0, 256, 0) && !motes_key(m, &c), "nor behind you");
    /* each kind everywhere round you, off the edges of the screen too: no more than there is room for, and all gone in time */
    for (int kind = M_NONE + 1; kind < MOTE_KINDS; kind++) {
        motes_add(m, kind, g.player.x, g.player.y + FIX_ONE, g.player.z, FIX(4), 3000, 0, 200);
        CHECK(m->n == (kind == M_STAR ? MOTES_ROOM : MOTES_MAX), "kind %d: %d of them", kind, m->n);
        for (int i = 0; i < 12; i++) {
            game_view_camera(&g, &c), c.yaw = (int)(i * DEG(31)) & ANGLE_MASK, c.pitch = DEG(i * 13 - 78);
            motes_draw(m, with, w, &c, &g.lamps, i * 23, i & 1);
        }
        world_edit(w, x, y + 1, z + 4, B_AIR);
        for (int i = 0; i < 120; i++)
            motes_update(m, &(MotesAt){.w = w, .lamps = &g.lamps, .x = g.player.x, .y = g.player.y, .z = g.player.z, .storm = 256}, 100);
        CHECK(m->n < 4, "kind %d: they pass (%d left)", kind, m->n);
    }
    /* few, off */
    motes_level = 1, motes_add(m, M_DUST, g.player.x, g.player.y, g.player.z, FIX_ONE, 100, 0, 500);
    CHECK(m->n == MOTES_FEW, "few: %d", m->n);
    motes_level = 0, motes_add(m, M_DUST, g.player.x, g.player.y, g.player.z, FIX_ONE, 100, 0, 500);
    game_update(&g, &none, 40);
    CHECK(!m->n, "off: none");
    motes_level = 2;
    /* over a still picture they move, and it stays as it is beneath them */
    for (int p = 0; p < 8; p++)
        game_draw_sharp(&g, sharp, p, 8);
    render_set_waves(-1), memcpy(plain, sharp, sizeof plain);
    motes_add(m, M_SWIRL, g.player.x, g.player.y + FIX(1), g.player.z + FIX(3), FIX_ONE, 60, 0, 12);
    uint32_t a[GAME_KEYS], b[GAME_KEYS];
    for (int i = 0; i < 20; i++)
        g.animals.spawn_ms = -100000, game_update(&g, &none, 40);
    motes_add(m, M_SWIRL, g.player.x, g.player.y + FIX(1), g.player.z + FIX(3), FIX_ONE, 60, 0, 12);
    const unsigned was[2] = {g.changes, g.stir};
    game_picture_keys(&g, 2, a);
    game_draw_over(&g, with, sharp, 1);
    CHECK(!memcmp(plain, sharp, sizeof plain) && dots_off(with, plain, 0) > 30, "over it, not in it");
    for (int i = 0; i < 4; i++)
        g.animals.spawn_ms = -100000, game_update(&g, &none, 40);
    game_picture_keys(&g, 2, b);
    CHECK(a[KEY_ANIMALS] != b[KEY_ANIMALS] && was[0] == g.changes && was[1] == g.stir && a[KEY_CAMERA] == b[KEY_CAMERA], "only what is over it is new");
    /* what you do: running, landing, an anvil */
    motes_reset(m), m->realm = w->realm;
    g.player.landed = FIX(5), g.player.y += FIX(6), g.player.on_ground = 0, g.player.fall_top = g.player.y;
    for (int i = 0; i < 60 && !g.player.landed; i++)
        game_update(&g, &none, 40);
    g.player.flying = 0;
    int dust = 0;
    for (int i = 0; i < 60; i++) {
        game_update(&g, &none, 40);
        for (int k = 0; k < m->n; k++)
            dust += m->m[k].kind == M_DUST;
    }
    CHECK(dust > 3, "a fall raises dust (%d)", dust);
    g.anvil_x = x, g.anvil_y = y, g.anvil_z = z + 2, motes_reset(m);
    game_anvil_sparks(&g);
    CHECK(m->n == 18 && m->m[0].kind == M_SPARK, "sparks off the anvil");
    fx_add(&g.fx, FX_SWIFT, 1, 10000);
    CHECK(brew_shown(&g.fx, 5) == brew_colour(BREW_SWIFT), "an effect's colour");
    game_free(&g);
}


/* 3.0: small plants near you lean with the wind */
static void test_wind(void)
{
    static Game g;
    static uint16_t none[SCREEN_W * SCREEN_H], one[SCREEN_W * SCREEN_H], two[SCREEN_W * SCREEN_H], part[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 91, MODE_CREATIVE) == 0, "a world");
    World *const w = &g.world;
    const Input rest = {0};
    foe_yard(&g, B_GRASS, 0);
    const int x = FLOOR(g.player.x), y = FLOOR(g.player.y), z = FLOOR(g.player.z);
    g.player.yaw = 0, g.player.pitch = -DEG(12), g.hud_off = 1;
    animals_leave(&g.animals, 1), g.animals.spawn_ms = -1000000, game_update(&g, &rest, 40);
    motes_level = 0, render_waves = 0, g.weather.level = 0, g.clock_off = 0;
    g.day_ms = 400000, game_draw(&g, none, 2);
    g.day_ms = 400700, game_draw(&g, one, 2);
    CHECK(!memcmp(none, one, sizeof one), "a bare lawn stands still");
    for (int i = -3; i <= 3; i++)
        for (int k = 2; k < 7; k++)
            world_edit(w, x + i, y, z + k, (i + k) & 1 ? S_PLANT + PLANT_TUFT : S_WILD + WILD_FERN);
    world_edit(w, x, y, z + 3, S_WILD + WILD_TALL), world_edit(w, x, y + 1, z + 3, S_WILD + WILD_TALL_TOP);
    world_edit(w, x + 1, y, z + 9, S_PLANT + PLANT_RED);             /* (too far off to) */
    render_wind = 0, game_draw(&g, none, 2);
    g.day_ms = 400000, game_draw(&g, two, 2);
    CHECK(!memcmp(none, two, sizeof two), "switched off they stand");
    render_wind = 1;
    int least = 1 << 30, most = 0;
    for (int i = 0; i < 20; i++) {
        g.day_ms = 400000 + 170u * (uint32_t)i, game_draw(&g, two, 2);
        const int d = dots_off(two, one, 0);
        least = i && d < least ? d : least, most = i && d > most ? d : most, memcpy(one, two, sizeof one);
    }
    CHECK(least > 300 && most < 20000, "they move, %d to %d dots a time", least, most);
    CHECK(dots_off(none, two, 0) < 24000, "and not far: %d dots", dots_off(none, two, 0));
    g.day_ms = 400000 + 170u * 19, game_draw(&g, one, 2);
    CHECK(!memcmp(one, two, sizeof two), "the same time, the same picture");
    /* standing still they stay as they were last seen, however it is drawn */
    for (int p = 0; p < 8; p++)
        game_draw_sharp(&g, one, p, 8);
    g.day_ms += 900;
    for (int p = 0; p < 3; p++)
        game_draw_sharp(&g, part, p, 3);
    CHECK(!memcmp(one, part, sizeof one), "a still picture keeps them, drawn in any parts");
    /* a mask of the whole screen but nothing over its edges: under your nose, turned every way */
    world_edit(w, x, y, z, S_WILD + WILD_TALL), world_edit(w, x, y + 1, z, S_WILD + WILD_TALL_TOP);
    g.weather.level = 256, g.weather.kind = FALLS_NOTHING, g.weather.known = 1;
    for (int i = 0; i < 24; i++)
        g.player.yaw = (int)(i * DEG(47)) & ANGLE_MASK, g.player.pitch = DEG(i * 7 - 80), g.day_ms += 330, game_draw(&g, two, 1 + (i & 1));
    render_waves = 1, motes_level = 2;
    game_free(&g);
}


/* 3.0: thunderstorms, rainbows, snow that settles (storm.h) */
static void test_storm(void)
{
    static Game g;
    static uint16_t plain[SCREEN_W * SCREEN_H], lit[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 5150, MODE_SURVIVAL) == 0, "a world");
    World *const w = &g.world;
    const Input none = {0};
    foe_yard(&g, B_STONE, 0);
    const int x = FLOOR(g.player.x), y = FLOOR(g.player.y), z = FLOOR(g.player.z);
    g.difficulty = NORMAL, g.day_ms = 400000, g.deeds[0] = g.deeds[1] = ~0u, motes_level = 0;
    /* one rain in four or so is one */
    {
        Weather v = {0};
        int on = 0, left = 0, rains = 0, storms = 0;
        for (uint32_t i = 1; i < 4000; i++)
            left = 0, weather_update(&v, w, &on, &left, i * 2654435761u >> 3, 0, 0, 10), rains += on > 0, storms += on == STORM_RAIN;
        CHECK(rains > 1900 && storms * 5 > rains && storms * 3 < rains, "%d storms in %d rains", storms, rains);
    }
    /* it grows dark, and bolts come every ten to thirty seconds */
    g.raining = STORM_RAIN, g.weather_ms = 8000000, g.weather.level = 256, g.weather.known = 1, g.weather.kind = FALLS_RAIN;
    g.weather.cx = chunk_of(x), g.weather.cz = chunk_of(z);
    int bolts = 0, had = 0, far = 0;
    for (int i = 0; i < 6000; i++) {
        g.day_ms = 400000, g.health = HEALTH_MAX, g.food = FOOD_MAX, g.animals.spawn_ms = g.foes.spawn_ms = -1000000;
        game_update(&g, &none, 40);
        const int now = g.storm.bolt_ms > had;
        bolts += now, had = g.storm.bolt_ms;
        if (now)
            far += g.storm.x < g.player.x - FIX(BOLT_FAR + 1) || g.storm.x > g.player.x + FIX(BOLT_FAR + 1) || g.storm.y > FIX(WORLD_H);
    }
    CHECK(bolts >= 8 && bolts <= 24 && !far, "%d bolts in four minutes", bolts);
    CHECK(g.storm.level == 256 && g.animals.night && !g.night_was, "dark enough for monsters");
    /* where it strikes it hurts, and a puffcap is charged */
    foes_reset(&g.foes, 7), g.storm.bolt_ms = 0, g.storm.wait_ms = 100000;
    g.player.x = FIX(x) + FIX_ONE / 2, g.player.z = FIX(z) + FIX_ONE / 2, g.player.y = FIX(y), g.health = HEALTH_MAX, g.safe_ms = 0;
    foes_put(&g.foes, F_PUFFCAP, FIX(x + 8), FIX(y), FIX(z + 8), 0), foes_put(&g.foes, F_ZOMBIE, FIX(x + 9), FIX(y), FIX(z + 8), 0);
    storm_strike(&g, x + 8, z + 8);
    CHECK(g.health == HEALTH_MAX && g.foes.f[0].charged && g.foes.f[1].hp < 20, "it struck them, not you");
    storm_strike(&g, x + 1, z);
    CHECK(g.health < HEALTH_MAX && g.hurt_by == HURT_BOLT, "and now you");
    foes_reset(&g.foes, 7);
    /* the flash lights all of the view, and passes */
    g.hud_off = 1, g.player.yaw = 0, g.player.pitch = DEG(8), g.storm.bolt_ms = 0;
    game_draw(&g, plain, 2), render_day_now(), game_draw(&g, plain, 2);
    storm_strike(&g, x, z + 9);
    uint32_t a[GAME_KEYS], b[GAME_KEYS];
    game_picture_keys(&g, 2, a), game_draw(&g, lit, 2);
    CHECK(dots_off(plain, lit, 3) > SCREEN_W * SCREEN_H / 2, "a flash: %d dots", dots_off(plain, lit, 3));
    int white = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        white += lit[i] == 0xFFFF && plain[i] != 0xFFFF;
    CHECK(white > 80, "and the bolt in it (%d dots)", white);
    for (int i = 0; i < 24; i++)        /* wherever it is, wherever you look */
        g.storm.bolt_ms = BOLT_MS, g.storm.x = g.player.x + FIX(i * 5 - 60), g.storm.z = g.player.z + FIX(i % 5 * 9 - 20), g.player.yaw = (int)(i * DEG(37)) & ANGLE_MASK,
        g.player.pitch = DEG(i * 7 - 80), game_draw(&g, lit, 2);
    g.storm.bolt_ms = 0, g.player.yaw = 0, g.player.pitch = DEG(8);
    game_picture_keys(&g, 2, b), game_draw(&g, lit, 2);
    CHECK(!memcmp(plain, lit, sizeof lit) && a[KEY_ANIMALS] != b[KEY_ANIMALS], "then all is as it was");
    /* it is saved that this rain has thunder */
    static uint8_t buf[1 << 20];
    static Game back;
    const long len = save_write(&g, buf);
    const int read = game_load(&back, buf, len);
    CHECK(len > 0 && read == 0 && back.raining == STORM_RAIN, "saved: %ld, %d, %d", len, read, back.raining);
    game_free(&back);
    /* the sun after it: a rainbow, for a minute, while the sun is low */
    g.raining = 0, g.weather_ms = 8000000;
    int seen = 0, bow = 0;
    g.player.yaw = DEG(270), g.player.pitch = DEG(24);
    for (int i = 0; i < 2600; i++) {
        g.day_ms = 70000, g.health = HEALTH_MAX, g.food = FOOD_MAX, g.animals.spawn_ms = g.foes.spawn_ms = -1000000, game_update(&g, &none, 40);
        seen += g.storm.bow_ms > 0;
        if (g.storm.bow_ms > 25000 && g.storm.bow_ms <= 25040) {
            render_day_now(), game_draw(&g, plain, 1), render_set_bow(0);
            const int ms = g.storm.bow_ms;
            g.storm.bow_ms = 0, game_draw(&g, lit, 1), g.storm.bow_ms = ms;
            bow = dots_off(plain, lit, 0);
        }
    }
    CHECK(seen > 1300 && seen < 1700 && !g.storm.bow_ms && bow > 400, "a rainbow for %d steps, of %d dots", seen, bow);
    /* snow: up to three layers, on open ground only; one layer stays */
    int cx = 0, cz = 0, found = 0;
    for (int i = 0; i < 6400 && !found; i++) {
        cx = (i % 80 - 40) * 40, cz = (i / 80 - 40) * 40;
        found = worldgen_region(5150, cx, cz) == REGION_COLD && worldgen_region(5150, cx + 16, cz + 16) == REGION_COLD && worldgen_region(5150, cx - 16, cz - 16) == REGION_COLD;
    }
    CHECK(found, "a cold land");
    world_stream(w, cx, cz, SLOTS * SLOTS);
    player_place(&g.player, w, FIX(cx) + FIX_ONE / 2, FIX(world_ground(w, cx, cz) + 1), FIX(cz) + FIX_ONE / 2);
    g.raining = 1, g.weather.level = 256, g.weather.known = 0, g.mode = MODE_CREATIVE;
    int high[4] = {0}, wrong = 0;
    for (int i = 0; i < 9000; i++)
        g.day_ms = 400000, g.animals.spawn_ms = g.foes.spawn_ms = -1000000, storm_update(&g, 100), g.weather.kind = FALLS_SNOW;
    for (int dx = -16; dx <= 16; dx++)
        for (int dz = -16; dz <= 16; dz++) {
            const int top = storm_snow_at(w, cx + dx, cz + dz);
            const Block t = top < WORLD_H ? world_get(w, cx + dx, top, cz + dz) : B_AIR;
            if (shape_snow(t))
                high[snow_high(t)]++, wrong += !block_solid(world_get(w, cx + dx, top - 1, cz + dz));
        }
    CHECK(high[1] + high[2] + high[3] > 150 && high[2] > 15 && g.storm.settled <= SNOW_MOST && !wrong, "snow lies: %d %d %d, %d fell", high[1], high[2], high[3], g.storm.settled);
    g.raining = 0, g.weather.level = 0;
    for (int i = 0; i < 40000; i++)
        storm_update(&g, 100);
    int left = 0;
    for (int dx = -16; dx <= 16; dx++)
        for (int dz = -16; dz <= 16; dz++) {
            const int top = storm_snow_at(w, cx + dx, cz + dz);
            left += top < WORLD_H && shape_snow(world_get(w, cx + dx, top, cz + dz)) && snow_high(world_get(w, cx + dx, top, cz + dz)) > 1;
        }
    CHECK(left < 6, "and thaws (%d left)", left);
    motes_level = 2;
    game_free(&g);
}


/* 3.0: horses (horse.h) */
static int a_horse(Game *g, int kind, fix x, fix y, fix z)
{
    const int i = animals_put(&g->animals, kind, x, y, z, 0);
    Animal *a = &g->animals.a[i];
    a->tame = a->saddle = a->kept = 1, a->temper = 100, a->pace = 100, a->leap = 30, a->whole = 24, a->hp = 24;
    return i;
}

static void test_horses(void)
{
    static Game g, b;
    static uint8_t buf[400000];
    const Input none = {0};
    Input fwd = {0}, off = {0}, jump = {0};
    fwd.move_z = 1, off.sneak = 1, jump.jump = 1;
    const char *say;
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for horses");
    World *w = &g.world;
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z), y0 = 40;
    /* no two alike, all within what a horse is; a foal is between its parents, and both have a say */
    animals_reset(&g.animals, 77);
    int looks[21] = {0}, odd = 0, kinds = 0, pace_low = 255, pace_high = 0;
    for (int k = 0; k < 400; k++) {
        const int i = animals_put(&g.animals, A_HORSE, FIX(px), FIX(y0), FIX(pz + 4), 0);
        animals_horse(&g.animals, i, 0);
        Animal *a = &g.animals.a[i];
        odd += a->look >= 21 || a->whole < 15 || a->whole > 30 || a->pace < 48 || a->pace > 145 || a->leap < 12 || a->leap > 50 || a->hp != a->whole;
        if (a->look < 21)
            looks[a->look]++;
        pace_low = a->pace < pace_low ? a->pace : pace_low, pace_high = a->pace > pace_high ? a->pace : pace_high;
        a->alive = 0;
    }
    for (int k = 0; k < 21; k++)
        kinds += looks[k] > 0;
    CHECK(!odd && kinds == 21 && pace_low < 70 && pace_high > 120, "400 horses: %d odd, %d looks, %d..%d fast", odd, kinds, pace_low, pace_high);
    /* a wild one throws you until it trusts you */
    animals_reset(&g.animals, 5);
    int i = animals_put(&g.animals, A_HORSE, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz + 3), 0), threw = 0, tries = 0;
    animals_horse(&g.animals, i, 0);
    Animal *a = &g.animals.a[i];
    a->temper = 0;
    for (; tries < 80 && !a->tame; tries++) {
        a->x = FIX(px) + FIX_ONE / 2, a->z = FIX(pz) + FIX_ONE / 2, a->y = FIX(y0);
        CHECK(horse_use(&g, i, 0, &say) && g.horse.riding == i, "you get on");
        for (int k = 0; k < 100 && g.horse.riding >= 0 && !a->tame; k++)
            calm(&g, none, 1);
        threw += g.horse.riding < 0;
        g.health = HEALTH_MAX;
    }
    CHECK(a->tame && a->kept && threw >= 1 && tries < 60 && deed_done(&g, DEED_HORSE), "it trusts you after %d tries (%d throws)", tries, threw);
    calm(&g, off, 1);
    CHECK(g.horse.riding < 0 && !a->ridden && !g.you.sits, "Shift gets off");
    /* the saddle; then it goes where you say */
    hold(&g, I_SADDLE, 1);
    CHECK(horse_use(&g, i, I_SADDLE, &say) && a->saddle && !g.inv[0].count, "it is saddled");
    hold(&g, I_BARDING, 1);
    CHECK(horse_use(&g, i, I_BARDING, &say) && a->clad == 1, "and armoured");
    hold(&g, I_BARDING + 2, 1);
    CHECK(horse_use(&g, i, I_BARDING + 2, &say) && a->clad == 3 && inv_count(g.inv, I_BARDING) == 1, "a better one: you have the old one back");
    memset(g.inv, 0, sizeof g.inv);
    a->x = FIX(px) + FIX_ONE / 2, a->z = FIX(pz - 11), a->y = FIX(y0), a->yaw = 0, a->pace = 100;
    horse_use(&g, i, 0, &say);
    g.player.yaw = 0;
    fix z0 = a->z;
    calm(&g, fwd, 20);
    const fix trot = a->z - z0;
    CHECK(trot > FIX(3) && trot < FIX(6) && a->y == FIX(y0), "a second's trot: %d.%02d blocks", trot >> 16, (trot & 0xFFFF) * 100 >> 16);
    calm(&g, none, 30);
    CHECK(!a->speed, "it stands");
    a->z = FIX(pz - 11);
    calm(&g, fwd, 1), calm(&g, none, 1), calm(&g, fwd, 20);
    CHECK(g.horse.gallop, "two taps: a gallop");
    z0 = a->z;
    calm(&g, fwd, 10);
    const fix fast = a->z - z0;
    CHECK(fast > FIX_FRAC(45, 10) && fast < FIX_FRAC(53, 10), "half a second of it: %d.%02d blocks", fast >> 16, (fast & 0xFFFF) * 100 >> 16);
    calm(&g, fwd, 60);
    CHECK(a->z < FIX(pz + 13) && a->y == FIX(y0) && g.horse.riding == i, "a wall stops it");
    CHECK(size_of(g.player.x - a->x) < FIX_ONE / 8 && size_of(g.player.z - a->z) < FIX_ONE / 8 && g.player.y > a->y + FIX_ONE / 2, "you sit on it");
    /* the jump: as high as it can, held long; less, held short */
    a->z = FIX(pz) + FIX_ONE / 2, a->leap = 30;
    calm(&g, none, 30);
    fix high[2] = {0};
    for (int k = 0; k < 2; k++) {
        calm(&g, jump, k ? 3 : 24);
        CHECK(a->y == FIX(y0), "gathering, it stands");
        for (int f = 0; f < 40; f++)
            calm(&g, none, 1), high[k] = a->y - FIX(y0) > high[k] ? a->y - FIX(y0) : high[k];
        CHECK(a->y == FIX(y0) && g.horse.down, "and is down again");
    }
    CHECK(high[0] > FIX_FRAC(26, 10) && high[0] < FIX_FRAC(32, 10) && high[1] > FIX_FRAC(8, 10) && high[1] < high[0] * 2 / 3, "it leaps %d.%02d, or %d.%02d",
          high[0] >> 16, (high[0] & 0xFFFF) * 100 >> 16, high[1] >> 16, (high[1] & 0xFFFF) * 100 >> 16);
    /* a step up; a drop it trots up to, and gallops over */
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = 5; dz <= 11; dz++)
            for (int y = y0 - 5; y <= y0; y++)
                world_set(w, px + dx, y, pz + dz, dz < 8 ? B_STONE : B_AIR);
    a->z = FIX(pz) + FIX_ONE / 2, a->yaw = g.player.yaw = 0;
    calm(&g, none, 20);
    calm(&g, fwd, 60);
    CHECK(a->y == FIX(y0 + 1) && a->z < FIX(pz + 8) + FIX_ONE / 4 && a->z > FIX(pz + 5), "up a step, and it stops before the drop (%d %d)", FLOOR(a->y) - y0, FLOOR(a->z) - pz);
    a->z = FIX(pz - 4), a->y = FIX(y0);
    calm(&g, none, 10), calm(&g, fwd, 1), calm(&g, none, 1), calm(&g, fwd, 40);
    CHECK(a->z > FIX(pz + 9) && g.horse.riding == i, "at a gallop it doesn't (%d %d)", FLOOR(a->y) - y0, FLOOR(a->z) - pz);
    /* saved on it with all it has, loaded on it */
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    horse_reset(&g.horse), g.you.sits = 0;
    i = a_horse(&g, A_HORSE, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2);
    a = &g.animals.a[i], a->look = 9, a->clad = 2, a->leap = 41, a->hp = 17;
    const int d = a_horse(&g, A_DONKEY, FIX(px + 4) + FIX_ONE / 2, FIX(y0), FIX(pz + 3) + FIX_ONE / 2);
    hold(&g, B_CHEST, 1);
    CHECK(horse_use(&g, d, B_CHEST, &say) && g.animals.a[d].pack == 1 && g.chests.n == 1, "a donkey takes chests (%s)", say ? say : "");
    const Slot gold = {.item = I_GOLD, .count = 9};
    g.chests.all[0].s[14] = gold;
    world_set(w, px + 6, y0, pz + 3, S_FENCE);
    hold(&g, I_LEAD, 1);
    CHECK(horse_use(&g, d, I_LEAD, &say) && g.animals.a[d].tied == TIED_YOU && !g.inv[0].count, "a lead");
    CHECK(horse_tie(&g, px + 6, y0, pz + 3) && g.animals.a[d].tied == TIED_POST && !horse_tie(&g, px + 6, y0, pz + 3), "tied to the fence");
    memset(g.inv, 0, sizeof g.inv);
    horse_use(&g, i, 0, &say);
    calm(&g, none, 3);
    for (int dx = -13; dx <= 13; dx++)                 /* (the yard is no edit: say it is) */
        for (int dz = -13; dz <= 13; dz++)
            for (int y = y0 - 1; y <= y0 + 3; y++)
                world_remember(w, px + dx, y, pz + dz, world_get(w, px + dx, y, pz + dz));
    const long len = save_write(&g, buf);
    CHECK(len > 0 && len <= save_size(&g), "a save with horses: %ld of %ld", len, save_size(&g));
    CHECK(game_load(&b, buf, len) == 0, "it loads");
    int bi = b.horse.riding, bd = -1;
    for (int k = 0; k < ANIMALS_MAX; k++)
        bd = b.animals.a[k].alive && b.animals.a[k].kind == A_DONKEY ? k : bd;
    CHECK(bi >= 0 && bd >= 0, "you sit on it again (%d %d)", bi, bd);
    if (bi >= 0 && bd >= 0) {
        const Animal *q = &b.animals.a[bi], *e = &b.animals.a[bd];
        CHECK(q->look == 9 && q->clad == 2 && q->leap == 41 && q->hp == a->hp && q->pace == 100 && q->saddle && q->tame, "the same horse");
        CHECK(e->pack == 1 && e->tied == TIED_POST && e->px == px + 6 && e->py == y0 && e->pz == pz + 3, "and the donkey at its fence");
        const int c = chests_find(&b.chests, REALM_SURFACE, 1, PACK_Y, 0);
        CHECK(c >= 0 && b.chests.all[c].s[14].item == I_GOLD && b.chests.all[c].s[14].count == 9, "with what it carries");
    }
    game_free(&b);
    /* a file with something wrong in that part is refused, not read */
    int let = 0, tried = 0;
    for (long at = part_from(buf, len, 2), k = at + 48; at < k; at++) {
        const uint8_t was = buf[at];
        buf[at] = 0xEE;
        uint32_t h = 2166136261u;
        for (long k = 0; k < len; k++)
            h = k < 16 || k >= 24 ? (h ^ buf[k]) * 16777619u : h;
        pack32(buf + 20, h);
        const int bad = game_load(&b, buf, len);
        tried++, let += !bad;
        if (!bad) {
            calm(&b, fwd, 3);
            game_free(&b);
        }
        buf[at] = was;
    }
    CHECK(tried == 48 && let <= 16, "bytes changed: %d of %d still load", let, tried);
    /* the donkey's chests open, and close; Tab-like walking through them stays inside */
    calm(&g, off, 1);
    g.player.sneaking = 1;
    CHECK(horse_use(&g, d, 0, &say) && g.bag_open && g.box == BOX_PACK, "Shift and Enter opens them");
    static uint16_t fb[SCREEN_W * SCREEN_H];
    game_draw(&g, fb, 1);
    uint32_t at = 1;
    for (int k = 0; k < 400; k++) {
        Input in = {0};
        at = at * 1103515245u + 12345u;
        const int way = at >> 16 & 7;
        in.move_x = way == 0 ? 1 : way == 1 ? -1 : 0, in.move_z = way == 2 ? 1 : way == 3 ? -1 : 0, in.ok = in.place_held = way == 4;
        calm(&g, in, 1);
        if (!g.bag_open)
            break;
    }
    game_draw(&g, fb, 1);
    bag_close(&g);
    CHECK(!g.bag_open, "closed");
    /* it dies: all of it falls */
    int things = 0;
    drops_reset(&g.drops, 1);
    g.chests.all[chests_find(&g.chests, REALM_SURFACE, 1, PACK_Y, 0)].s[14] = gold;
    game_strike_animal(&g, d, 200, g.player.x, g.player.z);
    for (int k = 0; k < DROPS_MAX; k++)
        if (g.drops.d[k].alive) {
            const int what = g.drops.d[k].s.item;
            things |= what == I_GOLD ? 1 : what == I_SADDLE ? 2 : what == I_LEAD ? 4 : what == B_CHEST ? 8 : 0;
        }
    CHECK(things == 15 && chests_find(&g.chests, REALM_SURFACE, 1, PACK_Y, 0) < 0, "what it wore and carried lies there (%d)", things);
    /* armour helps */
    a = &g.animals.a[i];
    int lost[2];
    for (int k = 0; k < 2; k++) {
        a->clad = k ? 3 : 0, a->hp = a->whole = 30, a->hit_ms = 0;
        game_strike_animal(&g, i, 10, g.player.x, g.player.z);
        lost[k] = 30 - a->hp;
        calm(&g, none, 40);
    }
    CHECK(lost[0] == 10 && lost[1] < 8 && lost[1] > 1, "10 points take %d, armoured %d", lost[0], lost[1]);
    /* a lead: it comes with you, and comes off when you are gone too far */
    a->x = g.player.x + FIX(3), a->z = g.player.z, a->y = FIX(y0), a->flee_ms = 0;
    CHECK(animals_lead(&g.animals, i) && animals_led(&g.animals) == 1, "on the lead");
    player_place(&g.player, w, FIX(px - 11), FIX(y0), FIX(pz - 11));
    a->x = FIX(px - 3), a->z = FIX(pz - 11);
    calm(&g, none, 120);
    CHECK(a->tied == TIED_YOU && size_of(a->x - g.player.x) < FIX(6), "it follows (%d)", FLOOR(a->x - g.player.x));
    memset(g.inv, 0, sizeof g.inv);
    a->x = FIX(px + 11), a->z = FIX(pz + 11);
    calm(&g, none, 3);
    CHECK(!a->tied && inv_count(g.inv, I_LEAD) == 1, "too far: the lead is back in your bag");
    /* pictures: from your eyes, from behind and in front, at every turn; the horse is in all */
    a->x = FIX(px) + FIX_ONE / 2, a->z = FIX(pz) + FIX_ONE / 2, a->y = FIX(y0), a->saddle = 1, a->clad = 0;
    horse_use(&g, i, 0, &say);
    static uint16_t one[SCREEN_W * SCREEN_H];
    for (int v = 0; v < CAMS; v++) {
        for (int k = 0; k < 8; k++) {
            a->yaw = g.player.yaw = k * ANGLE_STEPS / 8, g.player.pitch = -DEG(12);
            calm(&g, none, 20);
            game_draw(&g, fb, 1);
            const int was = a->kind;
            a->alive = 0;
            const int riding = g.horse.riding;
            g.horse.riding = -1;
            game_draw(&g, one, 1);
            g.horse.riding = riding, a->alive = 1, a->kind = (uint8_t)was;
            const int dots = dots_off(fb, one, 0);
            CHECK(dots > 1500, "the horse shows: view %d, turn %d: %d dots", v, k, dots);
        }
        game_next_view(&g);
        calm(&g, none, 12);
    }
    /* standing, it is as still a picture as any */
    uint32_t k0[GAME_KEYS], k1[GAME_KEYS];
    calm(&g, none, 60);
    game_picture_keys(&g, 1, k0);
    calm(&g, none, 5);
    game_picture_keys(&g, 1, k1);
    CHECK(k0[KEY_CAMERA] == k1[KEY_CAMERA] && k0[KEY_ANIMALS] == k1[KEY_ANIMALS] && k0[KEY_HUD] == k1[KEY_HUD], "it stands still under you");
    /* through a portal you go alone */
    horse_leave(&g);
    CHECK(!a->ridden && g.horse.riding < 0, "left behind");
    game_free(&g);
    /* a gallop through new land at 20 pictures a second: what the rays need is there (it goes over it all here) */
    CHECK(game_init(&g, 605544043u, MODE_SURVIVAL) == 0, "new land");
    w = &g.world;
    animals_reset(&g.animals, 9);
    i = a_horse(&g, A_HORSE, g.player.x, FIX(62), g.player.z);
    a = &g.animals.a[i], a->pace = 145;
    g.player.yaw = DEG(30);
    horse_use(&g, i, 0, &say);
    int gone = 0, bare = 0;
    fix far = 0;
    const fix gx = a->x, gz = a->z;
    for (int f = 0; f < 900 && g.horse.riding >= 0; f++) {
        a->y = FIX(62), g.horse.vy = 0, g.horse.down = 1, g.health = HEALTH_MAX, a->hp = a->whole;
        calm(&g, fwd, f < 2 ? 1 : f == 2 ? 0 : 1);
        g.horse.gallop = 1;
        for (int k = 0; k <= 40; k += 8)                /* along the way, and to both sides of it */
            for (int s = -1; s <= 1; s++) {
                const fix q = a->yaw + s * DEG(30);
                gone++, bare += !world_loaded(w, FLOOR(a->x + fsin(q & ANGLE_MASK) * k), FLOOR(a->z + fcos(q & ANGLE_MASK) * k));
            }
    }
    far = size_of(a->x - gx) + size_of(a->z - gz);
    CHECK(far > FIX(600), "a long way (%d)", far >> 16);
    CHECK(bare * 100 < gone, "land not made yet: %d of %d looks", bare, gone);
    game_free(&g);
}


/* 3.0: the night sky, and lamplight that fades (storm.h, render.h) */
static void test_night(void)
{
    static Game g;
    static uint16_t plain[SCREEN_W * SCREEN_H], lit[SCREEN_W * SCREEN_H], third[SCREEN_W * SCREEN_H];
    CHECK(game_init(&g, 5150, MODE_CREATIVE) == 0, "a world");
    World *const w = &g.world;
    const Input none = {0};
    foe_yard(&g, B_STONE, 0);
    const int x = FLOOR(g.player.x), y = FLOOR(g.player.y), z = FLOOR(g.player.z);
    g.deeds[0] = g.deeds[1] = ~0u, motes_level = 0, g.hud_off = 1, render_waves = render_wind = 0;
    /* shooting stars: some by night, none by day, each from its start to its end */
    int stars = 0, jump = 0, was = 0, yaw = 0, up = 0;
    for (int t = 780000; t < 1000000; t += 50) {
        g.day_ms = t;
        const int s = storm_star(&g, &yaw, &up);
        jump += s && was && s < was, stars += s && !was, was = s;
    }
    CHECK(stars >= 6 && stars <= 20 && !jump, "%d stars fell in a night", stars);
    for (int t = 100000; t < 500000; t += 50)
        g.day_ms = t, jump += storm_star(&g, &yaw, &up) != 0;
    CHECK(!jump, "none by day");
    /* drawn on the sky alone, wherever you look */
    int drawn = 0;
    g.day_ms = 900000, g.player.flying = 1;
    for (int i = 0; i < 40; i++) {
        g.player.yaw = (int)(i * DEG(29)) & ANGLE_MASK, g.player.pitch = DEG(i * 13 % 170 - 80), g.storm.north = 0;
        g.day_ms = 900000 + i * 40;
        render_day_now(), game_draw(&g, plain, 2);
        memcpy(lit, plain, sizeof lit);
        const Camera c = {g.player.x, g.player.y + FIX(1), g.player.z, g.player.yaw, g.player.pitch, 0};
        for (int d = 1; d <= 256; d += 51)
            drawn += render_shooting_star(lit, &c, (g.player.yaw + DEG(i % 9 * 10 - 40)) & ANGLE_MASK, DEG(i % 7 * 10), d);
        drawn += render_aurora(lit, &c, 256, i * 700);
    }
    CHECK(drawn > 20000, "lights on the sky: %d", drawn);
    /* they come over cold land only, and the picture is made again for them */
    g.storm.north = 0, g.storm.known = 0;
    for (int i = 0; i < 400; i++)
        g.day_ms = 900000, g.animals.spawn_ms = g.foes.spawn_ms = -1000000, game_update(&g, &none, 40);
    CHECK(worldgen_region(5150, x, z) == REGION_COLD || worldgen_region(5150, x, z) == REGION_SPIRES || !g.storm.north, "no northern lights here");
    int nights = 0;
    for (g.days = 0; g.days < 40; g.days++) {
        g.storm.known = g.storm.cold = 1, g.storm.ncx = chunk_of(FLOOR(g.player.x)), g.storm.ncz = chunk_of(FLOOR(g.player.z)), g.storm.north = 0;
        for (int i = 0; i < 100; i++)
            storm_update(&g, 100);
        nights += g.storm.north > 100;
    }
    CHECK(nights > 10 && nights < 30, "in a cold land on %d nights of 40", nights);
    /* the moon: its phase changes the picture, and the picture's key */
    uint32_t a[GAME_KEYS], b[GAME_KEYS];
    g.days = 0, g.storm.north = 0, g.storm.known = 0;
    int moons = 0, keys = 0;
    for (int i = 0; i < 12 && !moons; i++)
        for (int k = 0; k < 5 && !moons; k++) {
            g.day_ms = 900000, g.player.yaw = DEG(i * 30), g.player.pitch = DEG(k * 18), g.days = 0;
            game_draw(&g, plain, 1), game_picture_keys(&g, 1, a);
            g.days = 4, game_draw(&g, lit, 1), game_picture_keys(&g, 1, b);
            moons = dots_off(plain, lit, 2), keys = a[KEY_SLOW] != b[KEY_SLOW];
        }
    CHECK(moons > 60 && moons < 1200 && keys, "a new moon is not a full one (%d dots)", moons);
    /* lamplight: whose it is, and a floor under a lantern that fades instead of stepping */
    CHECK(lamp_whose(B_LAVA) == LAMP_ORANGE && lamp_whose(B_LANTERN) == LAMP_WARM && lamp_whose(S_TORCH) == LAMP_WARM && lamp_whose(B_GLOWCAP) == LAMP_GREEN, "whose light");
    world_set(w, x, y, z + 6, B_LANTERN);
    g.player.x = FIX(x) + FIX_ONE / 2, g.player.z = FIX(z) + FIX_ONE / 2, g.player.y = FIX(y + 7), g.player.yaw = 0, g.player.pitch = -DEG(50);
    for (int i = 0; i < 200; i++)
        g.day_ms = 900000, g.animals.spawn_ms = g.foes.spawn_ms = -1000000, game_update(&g, &none, 30);
    render_day_now();
    render_soft = 0, game_draw(&g, plain, 2), render_soft = 1, game_draw(&g, lit, 2);
    /* (the same light on the whole; block edges are gone) */
    long sum[2] = {0, 0};
    for (int p = 0; p < SCREEN_W * SCREEN_H; p++)
        sum[0] += plain[p] >> 5 & 63, sum[1] += lit[p] >> 5 & 63;
    CHECK(dots_off(plain, lit, 0) > 3000 && labs(sum[0] - sum[1]) < sum[0] / 25, "it fades: %d dots, %ld against %ld", dots_off(plain, lit, 0), sum[0], sum[1]);
    game_draw(&g, third, 2);
    CHECK(!memcmp(lit, third, sizeof lit), "and is drawn the same again");
    motes_level = 2, render_waves = render_wind = 1;
    game_free(&g);
}


/* 3.0: how hard it is, things that fall when you die, mornings, and the advancements. */
static void test_proper_worlds(void)
{
    static Game g;
    const Input none = {0};
    CHECK(game_init(&g, 31, MODE_SURVIVAL) == 0, "a world");
    /* a blow of 6: none in peace, 3, 6 and 9 */
    static const int TAKES[DIFFICULTIES] = {3, 3, 6, 9};
    for (int d = PEACEFUL; d <= HARD; d++) {
        g.difficulty = d, g.health = HEALTH_MAX, g.safe_ms = 0;
        game_hurt(&g, 6, HURT_FOE + F_ZOMBIE);
        CHECK(g.health == HEALTH_MAX - TAKES[d], "%s: a blow of 6 takes %d", DIFFICULTY_NAMES[d], HEALTH_MAX - g.health);
        g.health = HEALTH_MAX, game_hurt(&g, 4, HURT_FALL);
        CHECK(g.health == HEALTH_MAX - 4, "a fall is a fall");
    }
    /* nothing to eat for five minutes: down to half, to one, to the end; in peace you mend */
    static const int LEFT[DIFFICULTIES] = {HEALTH_MAX, HEALTH_MAX / 2, 1, 0};
    foe_yard(&g, B_GRASS, 0);
    for (int d = PEACEFUL; d <= HARD; d++) {
        g.difficulty = d, g.health = HEALTH_MAX - 1, g.food = 0, g.sated = g.tired = g.knocked_out = 0, g.day_ms = 0;
        for (int i = 0; i < 6000 && !g.knocked_out; i++)
            g.day_ms = 1000, g.foes.spawn_ms = -100000, game_update(&g, &none, 50);
        CHECK(g.health == LEFT[d] && g.knocked_out == (d == HARD) && (d || g.food == FOOD_MAX), "%s, starving: %d left, food %d", DIFFICULTY_NAMES[d], g.health, g.food);
    }
    /* dying: kept, or all of it on the ground, and none of it lost */
    for (int drop = 0; drop < 2; drop++) {
        foe_yard(&g, B_GRASS, 0);
        drops_reset(&g.drops, 3);
        g.difficulty = NORMAL, g.knocked_out = 0, g.health = HEALTH_MAX, g.drops_all = drop, g.xp = xp_for(12);
        memset(g.inv, 0, sizeof g.inv), memset(g.worn, 0, sizeof g.worn);
        for (int i = 0; i < BAG_SLOTS; i++)
            g.inv[i] = i % 3 ? (Slot){.item = I_IRON_PICK, .count = 1, .wear = (uint16_t)(1 + i)} : (Slot){.item = B_COBBLE, .count = 64};
        for (int i = 0; i < ARMOUR_SLOTS; i++)
            g.worn[i] = (Slot){.item = (Item)(I_ARMOUR + 8 + i), .count = 1, .enchant = ENCHANT(E_WARDING, 2)};
        g.worn[WORN_ARM] = (Slot){.item = I_SHIELD, .count = 1};
        const fix dx = g.player.x, dy = g.player.y, dz = g.player.z;
        game_hurt(&g, 100, HURT_FALL);
        int things = 0, runes = 0, xp = 0, stones = 0;
        for (int i = 0; i < DROPS_MAX; i++)
            if (g.drops.d[i].alive)
                things += g.drops.d[i].s.count > 0, runes += g.drops.d[i].s.count && g.drops.d[i].s.enchant, xp += g.drops.d[i].xp,
                stones += g.drops.d[i].s.count && g.drops.d[i].s.item == B_COBBLE ? g.drops.d[i].s.count : 0;
        CHECK(g.knocked_out && (drop ? things == 41 && runes == 4 && xp == 84 && stones == 12 * 64 && !g.xp && !g.inv[1].count && !g.worn[0].count
                                     : !things && g.inv[1].count && g.worn[0].count && xp_level(g.xp, &things, &runes) == 12), "%s: %d things, %d with runes, %d, %d stones",
              drop ? "dropped" : "kept", things, runes, xp, stones);
        game_draw(&g, fb, 2);
        const Input ok = {.ok = 1};
        static uint8_t buf[400000];
        SaveInfo si;
        CHECK(save_size(&g) < (long)sizeof buf && !save_check(buf, save_write(&g, buf), &si) && si.drops_all == drop, "and it can be saved like that");
        game_update(&g, &ok, 50);
        CHECK(!g.knocked_out && g.health == HEALTH_MAX, "awake");
        player_place(&g.player, &g.world, dx, dy, dz);
        for (int i = 0; i < 100; i++)
            game_update(&g, &none, 50);
        if (drop)
            CHECK(g.inv[1].count || g.inv[2].count, "back where you fell some of it is yours again");
    }
    /* mornings: by the clock, and by sleeping */
    g.days = 0, g.day_ms = DAY_MS - 100;
    game_update(&g, &none, 60), game_update(&g, &none, 60), game_update(&g, &none, 60);
    CHECK(g.days == 1 && g.day_ms == 80, "a morning (%u, %u)", (unsigned)g.days, (unsigned)g.day_ms);
    g.day_ms = NIGHT_MS + 1000, g.sleep_ms = 40, game_update(&g, &none, 60);
    CHECK(g.days == 2 && g.day_ms < 1000, "and another, slept through");
    /* advancements: seen in the bag, told once, one after the other */
    memset(g.deeds, 0, sizeof g.deeds), memset(g.deed_new, 0, sizeof g.deed_new), g.deed_on = g.deed_ms = 0;
    memset(g.inv, 0, sizeof g.inv), memset(g.worn, 0, sizeof g.worn), drops_reset(&g.drops, 3), animals_leave(&g.animals, 1);
    for (int i = 0; i < 20; i++)
        game_update(&g, &none, 50);
    const int had = deeds_done(&g);
    CHECK(!deed_done(&g, DEED_WOOD) && !deed_done(&g, DEED_IRON), "nothing in the bag (%d done)", had);
    g.inv[4] = (Slot){.item = B_LOG, .count = 1}, g.inv[5] = (Slot){.item = I_IRON, .count = 1};
    int shown[2] = {0, 0}, both = 0;
    for (int i = 0; i < 400; i++) {
        game_update(&g, &none, 50);
        shown[0] += g.deed_on == 1 + DEED_WOOD, shown[1] += g.deed_on == 1 + DEED_IRON, both += !g.deed_on;
        if (i == 30)
            game_draw(&g, fb, 2);
    }
    CHECK(deed_done(&g, DEED_WOOD) && deed_done(&g, DEED_IRON) && shown[0] >= 78 && shown[0] <= 82 && shown[1] >= 78 && shown[1] <= 82 && both, "each for four seconds (%d, %d)", shown[0], shown[1]);
    const int z = foes_put(&g.foes, F_ZOMBIE, g.player.x + FIX(2), g.player.y, g.player.z, 0);
    g.slain = 99, game_strike_foe(&g, z, 100, g.player.x, g.player.z);
    for (int i = 0; i < 12; i++)
        game_update(&g, &none, 50);
    CHECK(deed_done(&g, DEED_FOE) && !deed_done(&g, DEED_HARD) && g.slain == 100 && deed_done(&g, DEED_HUNDRED), "a monster; and it was the hundredth");
    g.mode = MODE_CREATIVE, g.deeds[0] = 0, deed_do(&g, DEED_WOOD);
    CHECK(!g.deeds[0], "none in creative");
    /* Hard: some come in iron, and that takes a third off a blow */
    static RBox box[FOES_BOXES];
    foes_reset(&g.foes, 5);
    const int a = foes_put(&g.foes, F_ZOMBIE, FIX(3), FIX(40), FIX(3), 0), plain = foes_boxes(&g.foes, 0, box, FOES_BOXES);
    g.foes.f[a].clad = 1;
    const int iron = foes_boxes(&g.foes, 0, box, FOES_BOXES), hp = g.foes.f[a].hp;
    game_strike_foe(&g, a, 9, FIX(5), FIX(3));
    CHECK(iron == plain + 2 && hp - g.foes.f[a].hp == 6, "a helmet and a breastplate (%d boxes for %d), 9 is %d", iron, plain, hp - g.foes.f[a].hp);
    game_free(&g);
}


/* 3.0: only the textures in the window have light tables. New ones look right at once, moving and still, by any light;
 * when more kinds come than there is room for, or places are given to others, nothing is mistaken for something else */
static void test_texture_places(void)
{
    World *const w = &shared.world;
    static uint16_t was[2][SCREEN_W * SCREEN_H];
    flat_world(w);
    Camera c = {FIX(100) + FIX_ONE / 2, FIX(13) + FIX_ONE / 2, FIX(17), 0, 0, 0};
    render_set_realm(REALM_SURFACE), render_set_storm(0), render_set_day(RENDER_LIGHTS - 1, 0, 0);
    render_world(fb, w, &c, 1, -1);         /* (a moving one leaves some for later) */
    int waiting, bad = 0, looked = 0;
    const int few = render_places(&waiting);
    CHECK(few > 0 && few < 12 && !waiting, "a world of stone and planks needs few textures (%d)", few);
    uint32_t dice = 77;
    for (int i = 1; i < B_COUNT; i += 3) {
        dice = dice * 1664525u + 1013904223u;
        const Block b = (Block)i;
        if (i % 2)
            render_set_day((int)(dice >> 8) % RENDER_LIGHTS, 0, 0);
        world_set(w, 100, 13, 19, b);
        for (int k = 0; k < 2; k++) {
            render_world(fb, w, &c, 2 - k, -1), render_day_now(), render_world(fb, w, &c, 2 - k, -1);
            memcpy(was[k], fb, sizeof was[k]);
        }
        render_room_free(), render_init();
        for (int k = 0; k < 2; k++) {
            render_world(fb, w, &c, 2 - k, -1), render_day_now(), render_world(fb, w, &c, 2 - k, -1);
            bad += memcmp(was[k], fb, sizeof was[k]) != 0, looked++;
        }
    }
    CHECK(looked > 80 && !bad, "a block just put there looks as it does from fresh tables (%d of %d don't)", bad, looked);
    /* all there are, in one window: more than it has room for */
    for (int i = 1; i < B_COUNT; i++)
        world_set(w, 60 + i % 40, 14 + i / 40, 40, (Block)i);
    render_world(fb, w, &c, 1, -1);
    const int most = render_places(&waiting);
    CHECK(most > 100 && !waiting, "every block there is: %d textures", most);
    /* all gone again (the chunks made anew): back to few */
    flat_world(w);
    render_set_day(RENDER_LIGHTS - 1, 0, 0);
    for (int i = 0; i < 40; i++)
        render_world(fb, w, &c, 2, -1);
    CHECK(render_places(0) == few, "and few again after it");
}
/* ---- the temple under the sea ---- */

/* one second: you are kept at (x, y, z), whole and with air */
static void temple_second(Game *g, fix x, fix y, fix z)
{
    const Input none = {0};
    for (int k = 0; k < 20; k++) {
        g->player.x = x, g->player.y = y, g->player.z = z, g->player.vx = g->player.vy = g->player.vz = 0;
        g->day_ms = DAY_MS / 4, g->health = HEALTH_MAX, g->food = FOOD_MAX, g->air_ms = AIR_MS, game_update(g, &none, 50);
    }
}

static int kinds_alive(const Game *g, int kind, int *at)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        if (g->foes.f[i].alive && !g->foes.f[i].dying_ms && g->foes.f[i].kind == kind)
            n++, *at = i;
    return n;
}

/* The cities of the World's End (city_gen.h, city.c): whole and open to walk through, lurkers on their stones, their
 * bolts, the ship with the wings, the gateway there and back, void plants and their fruit. */
static int far_walk(const World *w, int x, int y, int z)
{
    const Block at = world_get(w, x, y, z), under = world_get(w, x, y - 1, z);
    return !block_solid(at) && !block_solid(world_get(w, x, y + 1, z)) && (block_solid(under) || shape_ladder(at) || shape_ladder(under));
}

static void test_far_city(void)
{
    static Game g;
    static uint8_t been[81][64][81];
    static int16_t q[81 * 64 * 81][3];
    const Input none = {0};
    CHECK(game_init(&g, 605544043u, MODE_SURVIVAL) == 0, "a world with cities");
    World *w = &g.world;
    City c;
    int ships = 0, count = 0, frames = 0;
    worldgen_set_land(LAND_FULL);
    CHECK(!worldgen_city_nearest(w->seed, &c) && !city_opens(&g), "an older world has none, and its dragon leaves the wings");
    worldgen_set_land(LAND_HOMES);
    world_to_realm(w, REALM_END);
    for (int sx = -1; sx < 1; sx++)
        for (int sz = -1; sz < 1; sz++) {
            CHECK(worldgen_city(w->seed, sx * 320 + 160 + (sx ? -60 : 60), sz * 320 + 160 + (sz ? -60 : 60), 160, &c), "a city in each quarter");
            CHECK(c.x * c.x + c.z * c.z > 200 * 200, "far from the dragon");
            count++, ships += c.ship;
            worldgen_at(w, w->seed, c.x, c.z);
            world_stream(w, c.x, c.z, 256);
            /* on foot from the way back: every stone a lurker sits on, every chest, the ship's cabin */
            int n = 0, x, y, z, chests = 0, reached = 0, lurks = 0, dark = 0, open = 0;
            memset(been, 0, sizeof been);
            city_spot(&c, 0, -15, &x, &z);
            q[n][0] = (int16_t)(x - c.x + 40), q[n][1] = (int16_t)c.y, q[n++][2] = (int16_t)(z - c.z + 40);
            CHECK(far_walk(w, x, c.y, z), "you arrive on firm ground");
            been[x - c.x + 40][c.y][z - c.z + 40] = 1;
            for (int at = 0; at < n; at++)
                for (int d = 0; d < 6; d++)
                    for (int up = -1; up <= 1; up++) {
                        if (d > 3 && (up || !(shape_ladder(world_get(w, q[at][0] + c.x - 40, q[at][1] - (d == 5), q[at][2] + c.z - 40)))))
                            continue;
                        const int u = q[at][0] + (d == 0) - (d == 1), v = q[at][2] + (d == 2) - (d == 3), h = q[at][1] + (d < 4 ? up : d == 4 ? 1 : -1);
                        if (u < 0 || u > 80 || v < 0 || v > 80 || h < 1 || h > 62 || been[u][h][v] || !far_walk(w, u + c.x - 40, h, v + c.z - 40))
                            continue;
                        been[u][h][v] = 1, q[n][0] = (int16_t)u, q[n][1] = (int16_t)h, q[n++][2] = (int16_t)v;
                    }
#define NEXT_TO(X, Y, Z) (been[(X) - c.x + 41][Y][(Z) - c.z + 40] || been[(X) - c.x + 39][Y][(Z) - c.z + 40] || been[(X) - c.x + 40][Y][(Z) - c.z + 41] || been[(X) - c.x + 40][Y][(Z) - c.z + 39])
            for (int u = -39; u < 40; u++)
                for (int v = -39; v < 40; v++)
                    for (int h = 1; h < 62; h++) {
                        const Block b = world_get(w, c.x + u, h, c.z + v);
                        if (b == B_CHEST) {
                            chests++, reached += NEXT_TO(c.x + u, h, c.z + v);
                            CHECK(worldgen_loot(w->seed, REALM_END, c.x + u, h, c.z + v) == LOOT_FAR_CITY, "the city's own chest");
                        }
                        if (shape_hang(b)) {
                            frames++;
                            CHECK(fixture_look(&g.fixtures, REALM_END, c.x + u, h, c.z + v, b) == I_WINGS, "the wings");
                        }
                    }
            for (int i = 0, is; (is = worldgen_city_lurker(&c, i, &x, &y, &z)) >= 0; i++)
                if (is && been[x - c.x + 40][y][z - c.z + 40] == 0)
                    printf("   lurker %d at %d %d %d: %d on %d\n", i, x - c.x, y - c.y, z - c.z, world_get(w, x, y, z), world_get(w, x, y - 1, z));
            for (int i = 0, is; (is = worldgen_city_lurker(&c, i, &x, &y, &z)) >= 0; i++)
                if (is)
                    lurks++, dark += world_get(w, x, y - 1, z) == B_OBSIDIAN && world_get(w, x, y, z) == B_AIR, open += been[x - c.x + 40][y][z - c.z + 40];
            printf("   city at %d %d: %d chests, %d lurkers, %d cells to stand in\n", c.x, c.z, chests, lurks, n);
            CHECK(chests >= 3 && reached == chests, "%d of %d chests can be walked to", reached, chests);
            CHECK(lurks >= 9 && dark == lurks && open == lurks, "%d lurkers: %d on their stones, %d where you can come", lurks, dark, open);
        }
    CHECK(count == 4 && ships == 2 && frames == 2, "two of the four have a ship (%d, %d)", ships, frames);

    /* lurkers: four about you at the most, hard while shut, gone for good when beaten */
    int x, y, z;
    CHECK(worldgen_city_nearest(w->seed, &c) && c.ship, "the nearest with a ship");
    city_spot(&c, 0, 0, &x, &z);
    stand_in(&g, REALM_END, x, c.y + 6, z);
    g.difficulty = NORMAL, g.dragon.beaten = 1;
    foes_reset(&g.foes, 5);
    g.city.ms = 1000, city_update(&g, 1);
    int at = -1, near = 0;
    for (int i = 0; i < FOES_MAX; i++)
        if (g.foes.f[i].alive && g.foes.f[i].kind == F_LURKER && FLOOR(g.foes.f[i].y) == c.y + 6)
            near++, at = i;
    CHECK(foes_count(&g.foes) == CITY_LURKERS && near >= 2, "four about you, %d on this floor", near);
    Foe *f = &g.foes.f[at];
    int item, k;
    f->arm = 0;
    foes_strike(&g.foes, at, 10, g.player.x, g.player.z, &g.chips, &item, &k);
    CHECK(f->hp == foe_health(f) - 2 && !f->vx && !f->air, "shut, a blow hardly counts (%d)", f->hp);
    f->arm = DEG(90);
    foes_strike(&g.foes, at, 10, g.player.x, g.player.z, &g.chips, &item, &k);
    CHECK(f->hp == foe_health(f) - 12, "open, it does (%d)", f->hp);
    /* its bolt finds you, and lifts you */
    for (int i = 0; i < FOES_MAX; i++)
        g.foes.f[i].alive = g.foes.f[i].alive && i == at;
    const fix lx = f->x, ly = f->y, lz = f->z;
    int shots = 0, opened = 0, lifted = 0;
    g.health = HEALTH_MAX;
    for (int i = 0; i < 600 && !lifted; i++) {
        g.city.ms = 0, g.foes.spawn_ms = 0;
        game_update(&g, &none, 50);
        opened |= f->arm > DEG(80), shots |= g.foes.s[0].ms > 0, lifted = g.player.lift_ms > 0;
    }
    CHECK(opened && shots && lifted && g.health < HEALTH_MAX, "it opens (%d), its bolt (%d) finds you (%d)", opened, shots, lifted);
    CHECK(f->x == lx && f->y == ly && f->z == lz, "it never moves");
    const fix from = g.player.y;
    f->alive = 0;
    run_for(&g, 1500);
    CHECK(g.player.y > from + FIX_ONE * 3 / 4, "you rise (%d)", (int)(g.player.y - from));
    g.player.lift_ms = 0, g.health = HEALTH_MAX;
    /* a bolt can be struck out of the air */
    stand_in(&g, REALM_END, x, c.y + 6, z);
    const Camera eye = game_camera(&g);
    for (int i = 0; i < SHOTS_MAX; i++)
        g.foes.s[i].ms = 0;
    g.foes.s[2] = (Shot){.x = eye.x + 2 * fsin(eye.yaw), .y = eye.y, .z = eye.z + 2 * fcos(eye.yaw), .ms = 5000, .kind = F_LURKER};
    CHECK(!foes_swat(&g.foes, eye.x, eye.y, eye.z, eye.yaw + DEG(90), 0, &g.chips) && foes_swat(&g.foes, eye.x, eye.y, eye.z, eye.yaw, 0, &g.chips) && !g.foes.s[2].ms, "struck down where you look only");
    /* one beaten stays away */
    foes_reset(&g.foes, 6);
    g.city.ms = 1000, city_update(&g, 1);
    for (int i = 0; i < FOES_MAX; i++)
        if (g.foes.f[i].alive && FLOOR(g.foes.f[i].y) == c.y + 6)
            at = i;
    const int sx = FLOOR(g.foes.f[at].x), sy = FLOOR(g.foes.f[at].y), sz = FLOOR(g.foes.f[at].z);
    city_fell(&g, sx, sy, sz);
    foes_reset(&g.foes, 6);
    int back = 0;
    for (int i = 0; i < 5; i++)
        g.city.ms = 1000, city_update(&g, 1);
    for (int i = 0; i < FOES_MAX; i++)
        back |= g.foes.f[i].alive && FLOOR(g.foes.f[i].x) == sx && FLOOR(g.foes.f[i].y) == sy && FLOOR(g.foes.f[i].z) == sz;
    CHECK(!back && world_get(w, sx, sy - 1, sz) == B_VIOLET && foes_count(&g.foes) == CITY_LURKERS, "beaten, it never comes back; another place has one");

    /* the way there and back */
    foes_reset(&g.foes, 7);
    worldgen_at(w, w->seed, 0, -30);
    CHECK(city_opens(&g), "the gateway opens");
    const int gy = worldgen_end_floor(w->seed, 0, -37);
    CHECK(world_get(w, 0, gy, -37) == S_GATE && far_walk(w, 0, worldgen_end_floor(w->seed, 0, -33), -33), "at the rim");
    player_place(&g.player, w, FIX_ONE / 2, FIX(gy), FIX(-37) + FIX_ONE / 2);
    game_gate(&g);
    CHECK(w->realm == REALM_END && abs(FLOOR(g.player.x) - c.x) < 20 && abs(FLOOR(g.player.z) - c.z) < 20 && far_walk(w, FLOOR(g.player.x), FLOOR(g.player.y), FLOOR(g.player.z)), "out to the city");
    city_spot(&c, 0, -19, &x, &z);
    CHECK(world_get(w, x, c.y, z) == S_GATE, "the way back stands there");
    const int ahead = heading(FIX(c.x) - g.player.x, FIX(c.z) - g.player.z);
    CHECK(abs(turn_to(g.player.yaw, ahead)) < DEG(10), "you look at the city (%d)", turn_to(g.player.yaw, ahead) * 360 / ANGLE_STEPS);
    player_place(&g.player, w, FIX(x) + FIX_ONE / 2, FIX(c.y), FIX(z) + FIX_ONE / 2);
    game_gate(&g);
    CHECK(w->realm == REALM_END && abs(FLOOR(g.player.x)) < 5 && FLOOR(g.player.z) == -33, "and back to the great island");

    /* a bloom you plant grows up; the fruit takes you somewhere else */
    int grown = 0;
    y = END_FLOOR;
    for (int i = -4; i <= 4; i++)
        for (int j = -4; j <= 4; j++)
            for (int h = -1; h < 12; h++)
                world_set(w, 12 + i, y + h, 12 + j, h < 0 ? B_PALE_STONE : B_AIR);
    world_edit(w, 12, y, 12, S_BLOOM);
    CHECK(growth_void(w, 12, y, 12, 0x3517u) == 1, "it grows");
    for (int i = -3; i <= 3; i++)
        for (int j = -3; j <= 3; j++)
            for (int h = 0; h < 12; h++) {
                const Block b = world_get(w, 12 + i, y + h, 12 + j);
                grown += b == S_STALK || b == S_BLOOM;
                CHECK(b == B_AIR || home_stands(w, b, 12 + i, y + h, 12 + j), "each piece holds");
            }
    CHECK(grown > 4 && world_get(w, 12, y, 12) == S_STALK, "a whole plant (%d)", grown);
    int moved = 0;
    for (int i = 0; i < 20; i++) {
        player_place(&g.player, w, FIX(16), FIX(y), FIX(16));
        city_fruit(&g);
        moved += FLOOR(g.player.x) != 16 || FLOOR(g.player.z) != 16;
        CHECK(!body_touches(w, g.player.x, g.player.y, g.player.z, P_HALF, P_HEIGHT, 0) && block_solid(world_get(w, FLOOR(g.player.x), FLOOR(g.player.y) - 1, FLOOR(g.player.z))), "never into a wall or the void");
    }
    CHECK(moved > 14, "somewhere else (%d of 20)", moved);
    game_free(&g);
}

static void test_temple(void)
{
    static Game g, l;
    static uint8_t swum[40][16][40], low[40][16][40];
    static int16_t q[40 * 16 * 40][3];
    CHECK(game_init(&g, 605544043u, MODE_SURVIVAL) == 0, "a world with seas");
    World *w = &g.world;
    int mx = 0, mz = 0, found = 0;
    for (int a = -4; a < 4; a++)
        for (int b = -4; b < 4; b++) {
            int x, z, x2, z2;
            if (!worldgen_temple(g.world.seed, a, b, &x, &z))
                continue;
            int deep = 1;
            for (int i = 0; i < 9; i++)
                deep &= worldgen_height(g.world.seed, x + (i % 3 - 1) * 18, z + (i / 3 - 1) * 18) <= SEA_LEVEL - 12;
            CHECK(deep && x >> 9 == (x - 20) >> 9 && x >> 9 == (x + 19) >> 9 && z >> 9 == (z - 20) >> 9 && z >> 9 == (z + 19) >> 9,
                  "temple at %d %d: in deep sea, whole within its square", x, z);
            CHECK(worldgen_temple_near(g.world.seed, x + 3, z - 3, &x2, &z2) && x2 == x && z2 == z, "and the nearest to itself");
            if (found++ < 4) {
                worldgen_at(w, g.world.seed, x, z);
                int gold = 0, dry = 0, lamps = 0, rooms = 0, n = 0;
                for (int u = 0; u < 40; u++)
                    for (int v = 0; v < 40; v++)
                        for (int y = 0; y < 16; y++) {
                            const Block k = world_get(w, x - 20 + u, TEMPLE_FLOOR + y, z - 20 + v);
                            gold += k == B_GOLD_BLOCK, dry += k == B_AIR && TEMPLE_FLOOR + y <= SEA_LEVEL, lamps += k == B_SEA_LAMP;
                            swum[u][y][v] = k != B_WATER;
                        }
                q[n][0] = 20, q[n][1] = 14, q[n++][2] = 0, swum[20][14][0] = 1;
                for (int at = 0; at < n; at++)
                    for (int d = 0; d < 6; d++) {
                        const int u = q[at][0] + (d == 0) - (d == 1), y = q[at][1] + (d == 2) - (d == 3), v = q[at][2] + (d == 4) - (d == 5);
                        if (u >= 0 && u < 40 && y > 0 && y < 16 && v >= 0 && v < 40 && !swum[u][y][v])
                            swum[u][y][v] = 2, q[n][0] = (int16_t)u, q[n][1] = (int16_t)y, q[n++][2] = (int16_t)v;
                    }
                for (int c = 0; c < 5; c++)
                    for (int r = 0; r < 5; r++)
                        rooms += swum[(int[]){7, 12, 17, 27, 32}[c]][2][15 + 5 * r] == 2;
                CHECK(gold == 8 && !dry && lamps > 30, "temple at %d %d: %d gold, %d dry, %d lamps", x, z, gold, dry, lamps);
                CHECK(rooms == 25 && swum[20][7][24] == 2 && swum[34][2][6] == 2, "temple at %d %d: %d of 25 rooms can be swum to, hall %d, wing %d", x, z,
                      rooms, swum[20][7][24], swum[34][2][6]);
                /* the Deeps have its lowest layers too */
                for (int u = 0; u < 40; u++)
                    for (int v = 0; v < 40; v++)
                        for (int y = 0; y < DEEP_BOTH; y++)
                            low[u][y][v] = (uint8_t)world_thing(w, x - 20 + u, y, z - 20 + v);
                world_to_realm(w, REALM_DEEPS), worldgen_at(w, g.world.seed, x, z);
                int other = 0;
                for (int u = 0; u < 40; u++)
                    for (int v = 0; v < 40; v++)
                        for (int y = 0; y < DEEP_BOTH; y++)
                            other += low[u][y][v] != (uint8_t)world_thing(w, x - 20 + u, y + DEEP_UP, z - 20 + v);
                CHECK(!other, "temple at %d %d: %d blocks other in the Deeps", x, z, other);
                world_to_realm(w, REALM_SURFACE);
                mx = x, mz = z;
            }
        }
    CHECK(found >= 4 && found <= 32, "%d temples in 64 squares", found);
    worldgen_set_land(LAND_DEEP);
    CHECK(!worldgen_temple_at(g.world.seed, mx, mz, 0, &mx, &mz), "none in older worlds");
    worldgen_set_land(LAND_NEW);

    /* those who keep it */
    worldgen_at(w, g.world.seed, mx, mz);
    foes_reset(&g.foes, 5), animals_reset(&g.animals, 1);
    int at = 0, most = 0, most_elder = 0;
    const fix hx = FIX(mx) + FIX_ONE / 2, hy = FIX(TEMPLE_FLOOR + 2), hz = FIX(mz - 14);
    for (int t = 0; t < 40; t++) {
        temple_second(&g, hx, hy, hz);
        const int n = kinds_alive(&g, F_SENTINEL, &at), e = kinds_alive(&g, F_ELDER, &at);
        most = n > most ? n : most, most_elder = e > most_elder ? e : most_elder;
    }
    CHECK(most >= 2 && most <= 3 && most_elder == 1 && kinds_alive(&g, F_ELDER, &at) == 1, "%d sentinels at most, %d elders", most, most_elder);
    CHECK(g.temple.sapped, "and the elder saps you");
    const Foe *const e = &g.foes.f[at];
    CHECK(size_of(e->x - FIX(mx)) < FIX(12) && size_of(e->z - FIX(mz + 5)) < FIX(12), "the elder keeps to its hall: %d %d %d", FLOOR(e->x) - mx, FLOOR(e->y), FLOOR(e->z) - mz);
    /* digging */
    int need[2];
    for (int k = 0; k < 2; k++) {
        Input dig = {0};
        dig.break_held = 1;
        g.temple.sapped = (uint8_t)k, g.temple.ms = 0;
        g.inv[g.slot] = bag_new(I_IRON_PICK, 1), g.break_at = -1, g.break_done = 0;
        g.player.x = hx, g.player.y = hy, g.player.z = hz, g.player.pitch = -DEG(89), g.player.yaw = 0, g.player.vx = g.player.vy = g.player.vz = 0;
        foes_reset(&g.foes, 5);
        game_update(&g, &dig, 10), game_update(&g, &dig, 10);
        need[k] = g.break_need;
    }
    CHECK(need[0] > 0 && need[1] == need[0] * TEMPLE_SAPS, "a block takes %d ms, and %d under its eye", need[0], need[1]);
    /* it falls, and doesn't come again */
    g.player.pitch = 0;
    temple_second(&g, hx, hy, hz);
    CHECK(kinds_alive(&g, F_ELDER, &at) == 1, "it is there again while it lives");
    drops_reset(&g.drops, 1);
    for (int k = 0; k < 20 && kinds_alive(&g, F_ELDER, &at); k++)
        game_strike_foe(&g, at, 20, g.player.x, g.player.z);
    int tridents = 0, shards = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        if (g.drops.d[i].alive)
            tridents += g.drops.d[i].s.item == I_TRIDENT, shards += g.drops.d[i].s.item == I_SEA_SHARD;
    CHECK(tridents == 1 && shards, "it leaves %d tridents and %d lots of shards", tridents, shards);
    for (int t = 0; t < 12; t++)
        temple_second(&g, hx, hy, hz);
    CHECK(!kinds_alive(&g, F_ELDER, &at) && !g.temple.sapped, "and is gone for good");
    worldgen_at(w, g.world.seed, 0, 0), worldgen_at(w, g.world.seed, mx, mz);
    temple_second(&g, hx, hy, hz), temple_second(&g, hx, hy, hz);
    CHECK(!kinds_alive(&g, F_ELDER, &at) && !g.temple.sapped, "even after you were away");

    /* the map to it */
    Input use = {0};
    use.place_held = use.ok = 1;
    CHECK(hunt_use(&g, I_SEA_MAP) && g.map_open == MAP_TEMPLE && g.cross_x == mx && g.cross_z == mz, "its map shows it");
    static uint16_t fb[SCREEN_W * SCREEN_H];
    for (int k = 0; k < 200 && !map_draw(&g, fb); k++)
        ;
    int red = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        red += fb[i] == RGB(196, 34, 24);
    CHECK(red > 10, "with a cross on it: %d dots", red);
    g.map_open = MAP_SHUT;

    /* the trident: thrown at a monster, lying where it fell, coming back, never lost */
    worldgen_at(w, g.world.seed, FLOOR(g.spawn_x), FLOOR(g.spawn_z));
    for (int loyal = 0; loyal <= 3; loyal++) {
        const Input none = {0};
        foe_yard(&g, B_STONE, 0);
        drops_reset(&g.drops, 1), arrows_reset(&g.arrows);
        for (int i = 0; i < BAG_SLOTS; i++)
            g.inv[i] = (Slot){0};
        g.slot = 0, g.inv[0] = bag_new(I_TRIDENT, 1), g.inv[0].enchant = loyal ? ENCHANT(E_LOYAL, loyal) : 0, g.inv[0].wear = 7;
        g.day_ms = DAY_MS / 4, g.foes.spawn_ms = -1000000, g.animals.spawn_ms = -1000000;
        const int foe = foes_put(&g.foes, F_BRUTE, g.player.x, g.player.y, g.player.z + FIX(6), DEG(180)), hp = g.foes.f[foe].hp;
        for (int t = 0; t < 24; t++)
            g.health = HEALTH_MAX, game_update(&g, &use, 50);
        CHECK(g.draw_ms == DRAW_MS && deed_done(&g, DEED_TRIDENT), "drawn back");
        game_update(&g, &none, 50);
        CHECK(!g.inv[0].count && g.temple.thrown.count == 1, "it flies");
        static uint8_t buf[600000];
        const long size = save_size(&g), len = size < (long)sizeof buf ? save_write(&g, buf) : 0;
        if (loyal == 1) {
            CHECK(len == size && game_load(&l, buf, len) == 0 && inv_count(l.inv, I_TRIDENT) == 1 && l.inv[0].wear == g.temple.thrown.wear &&
                  l.inv[0].enchant == ENCHANT(E_LOYAL, 1), "saved in the air it is in the bag");
            game_free(&l);
        }
        int back = 0;
        for (int t = 0; t < 120 && !back; t++) {
            g.health = HEALTH_MAX, game_update(&g, &none, 50);
            back = loyal ? inv_count(g.inv, I_TRIDENT) : g.temple.thrown.count == 0;
        }
        CHECK(g.foes.f[foe].hp <= hp - 8, "it struck: %d of %d", g.foes.f[foe].hp, hp);
        int lies = 0;
        for (int i = 0; i < DROPS_MAX; i++)
            lies += g.drops.d[i].alive && g.drops.d[i].s.item == I_TRIDENT;
        const int has = inv_count(g.inv, I_TRIDENT);
        CHECK(back && has + lies == 1 && (!loyal || (has && g.inv[0].wear == 8 && g.inv[0].enchant == ENCHANT(E_LOYAL, loyal))), "loyal %d: %d in the bag, %d on the ground", loyal, has, lies);
    }
    /* into the sky, and you leave the realm */
    g.inv[0] = bag_new(I_TRIDENT, 1), g.slot = 0;
    trident_throw(&g, 256);
    CHECK(!inv_count(g.inv, I_TRIDENT), "away");
    arrows_reset(&g.arrows), calm(&g, (Input){0}, 2);
    CHECK(inv_count(g.inv, I_TRIDENT) >= 1 && !g.temple.thrown.count, "it is with you again");
    /* a sentinel's spines */
    foe_yard(&g, B_SAND, 1);
    const int fish = foes_put(&g.foes, F_SENTINEL, g.player.x, g.player.y - FIX(1), g.player.z + FIX(2), DEG(180));
    int hurt[2];
    for (int k = 0; k < 2; k++) {
        g.foes.f[fish].mood = k ? M_WIND : M_HUNT, g.foes.f[fish].ms = 5000, g.foe_at = fish, g.strike_ms = 0, g.health = HEALTH_MAX, g.worn[0].count = g.worn[1].count = 0;
        game_strike_at(&g);
        hurt[k] = HEALTH_MAX - g.health;
    }
    CHECK(!hurt[0] && hurt[1] == 2, "its spines: %d while it swims, %d while it stands", hurt[0], hurt[1]);
    game_free(&g);
}

/* Pets (pets.h): parrots, foxes, collars, a wolf's armour, and cats that keep puffcaps off. */
static int fed_until(Game *g, int i, int item)
{
    for (int k = 0; k < 60; k++)
        if (animals_feed(&g->animals, i, item) == 1)
            return k + 1;
    return 0;
}

static void test_pets(void)
{
    static Game g, b;
    static uint8_t buf[400000];
    static RBox box[ANIMAL_BOXES];
    const Input none = {0};
    Input shift = {0};
    shift.sneak = 1;
    const char *say = "";
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for pets");
    World *w = &g.world;
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z), y0 = 40;
    Animal *const a = g.animals.a;
    /* a parrot: won with seeds, it flies after you, and sits where it is told */
    int i = animals_put(&g.animals, A_PARROT, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz + 9), 0);
    a[i].look = 3;
    CHECK(!animals_feed(&g.animals, i, I_BREAD) && fed_until(&g, i, I_SEEDS) && a[i].kept && animal_pet(&a[i]), "seeds win a parrot");
    CHECK(!animals_feed(&g.animals, i, I_SEEDS), "whole, it wants no more");
    fix high = 0;
    int bad = 0;
    for (int k = 0; k < 120; k++) {
        calm(&g, none, 1);
        high = a[i].y - FIX(y0) > high ? a[i].y - FIX(y0) : high;
        bad += block_solid(world_get(w, FLOOR(a[i].x), FLOOR(a[i].y + FIX_ONE / 8), FLOOR(a[i].z)));
    }
    CHECK(high > FIX_ONE / 2 && !bad && size_of(a[i].z - g.player.z) < FIX(5) && !a[i].going && a[i].y == FIX(y0), "it comes flying (%d/16 up), and sits down by you", (int)(high >> 12));
    CHECK(animals_tell(&g.animals, i) == 1, "told to stay");
    const fix sx = a[i].x, sz = a[i].z;
    g.player.z = FIX(pz - 11);
    calm(&g, none, 60);
    CHECK(a[i].x == sx && a[i].z == sz, "it does");
    animals_tell(&g.animals, i);
    calm(&g, none, 80);
    CHECK(size_of(a[i].z - g.player.z) < FIX(5), "and comes again");
    /* on your shoulder and off */
    calm(&g, shift, 2);
    CHECK(pets_use(&g, i, 0, &say) && pets_perched(&g) == i, "up on your shoulder");
    calm(&g, shift, 5);
    CHECK(a[i].perch == 1, "while you still hold Shift");
    calm(&g, none, 5);
    g.player.x += FIX(3);
    calm(&g, none, 2);
    CHECK(a[i].perch == 2 && size_of(a[i].x - g.player.x) < FIX_ONE && a[i].y > g.player.y + FIX_ONE, "it goes where you go");
    CHECK(animals_pick(&g.animals, g.player.x, g.player.y + P_EYE, g.player.z - FIX(2), 0, 0, FIX_ONE, FIX(4), 0) < 0, "and is not in the way");
    const long size = save_size(&g), wrote = save_write(&g, buf);
    CHECK(wrote > 0 && wrote <= size && game_load(&b, buf, wrote) == 0, "saved with it there: %ld bytes", wrote);
    int at = pets_perched(&b);
    CHECK(at >= 0 && b.animals.a[at].look == 3 && b.animals.a[at].kind == A_PARROT, "and there again");
    game_free(&b);
    calm(&g, shift, 3);
    CHECK(pets_perched(&g) < 0, "Shift: down again");
    calm(&g, none, 40);
    CHECK(a[i].y == FIX(y0), "on the ground");
    /* wild ones fly about, and never into a wall */
    animals_reset(&g.animals, 9);
    for (int k = 0; k < 6; k++)
        animals_put(&g.animals, A_PARROT, FIX(px + 2 * k - 5) + FIX_ONE / 2, FIX(y0), FIX(pz + 5), DEG(60) * k);
    int flew = 0;
    for (int f = 0; f < 1200; f++) {
        calm(&g, none, 1);
        for (int k = 0; k < 6; k++)
            if (a[k].alive && a[k].kind == A_PARROT)
                flew |= a[k].going << k, bad += block_solid(world_get(w, FLOOR(a[k].x), FLOOR(a[k].y + FIX_ONE / 8), FLOOR(a[k].z)));
    }
    CHECK(flew == 63 && !bad, "wild parrots fly: %x, %d times in a block", flew, bad);
    /* wolves: forty points once yours, a collar of any colour, armour that takes the blows */
    animals_reset(&g.animals, 5);
    g.player.x = FIX(px) + FIX_ONE / 2, g.player.z = FIX(pz) + FIX_ONE / 2;
    i = animals_put(&g.animals, A_WOLF, FIX(px + 2), FIX(y0), FIX(pz + 2), 0);
    CHECK(a[i].hp == 8 && !pets_use(&g, i, I_COAL, &say) && fed_until(&g, i, I_BONES) && a[i].hp == 40 && a[i].whole == 40, "a wolf of yours is five times as hard");
    static const Item DYES[] = {I_WHITE_FLOWER, I_PLANT + PLANT_RED, I_PLANT + PLANT_YELLOW, I_BLUE_FLOWER, B_THORN, I_COAL};
    const int plain = animals_boxes(&g.animals, box, ANIMAL_BOXES);
    for (int k = 0; k < WOOLS; k++) {
        hold(&g, DYES[k], 2);
        CHECK(pets_use(&g, i, DYES[k], &say) && a[i].collar == 1 + k && inv_count(g.inv, DYES[k]) == 1 && pets_use(&g, i, DYES[k], &say) && inv_count(g.inv, DYES[k]) == 1, "collar %d", k);
    }
    CHECK(animals_boxes(&g.animals, box, ANIMAL_BOXES) == plain + 1, "the collar shows");
    hold(&g, I_WOLF_COAT, 1);
    g.inv[g.slot].wear = 10;
    CHECK(pets_use(&g, i, I_WOLF_COAT, &say) && a[i].plate == WOLF_PLATE - 10 && !inv_count(g.inv, I_WOLF_COAT), "armour on");
    CHECK(animals_boxes(&g.animals, box, ANIMAL_BOXES) == plain + 4, "and it shows");
    game_strike_animal(&g, i, 9, g.player.x, g.player.z);
    CHECK(a[i].hp == 40 && a[i].plate == WOLF_PLATE - 19 && !a[i].flee_ms, "it takes the whole blow, and the wolf stays");
    hold(&g, I_SCUTE, 5);
    for (int k = 0; k < 4; k++)
        pets_use(&g, i, I_SCUTE, &say);
    CHECK(a[i].plate == WOLF_PLATE && inv_count(g.inv, I_SCUTE) == 2, "three scutes mend it");
    game_strike_animal(&g, i, 7, g.player.x, g.player.z);
    hold(&g, I_SHEARS, 1);
    drops_reset(&g.drops, 1);
    CHECK(pets_use(&g, i, I_SHEARS, &say) && !a[i].plate, "shears take it off");
    int lies = 0;
    for (int k = 0; k < DROPS_MAX; k++)
        lies += g.drops.d[k].alive && g.drops.d[k].s.item == I_WOLF_COAT && g.drops.d[k].s.wear == 7;
    CHECK(lies == 1, "as worn as it was");
    game_strike_animal(&g, i, 12, g.player.x, g.player.z);
    CHECK(a[i].hp == 28 && animals_feed(&g.animals, i, I_BEEF) == 1 && a[i].hp > 30 && !a[i].love_ms, "meat mends it before it thinks of young ones: %d", a[i].hp);
    /* it fights, and is bitten back */
    a[i].hp = 40;
    int least = 40, won = 0;
    for (int k = 0; k < 4; k++) {
        const int f = foes_put(&g.foes, F_ZOMBIE, a[i].x + FIX(3), FIX(y0), a[i].z, 0);
        g.foes.f[f].band = 1;
        for (int t = 0; t < 300 && g.foes.f[f].alive; t++)
            g.foes.spawn_ms = -100000, g.health = HEALTH_MAX, calm(&g, none, 1), least = a[i].hp < least ? a[i].hp : least;
        won += !g.foes.f[f].alive;
    }
    CHECK(won == 4 && least < 40 && a[i].alive, "four zombies: %d down, the wolf had %d left at the least", won, least);
    /* a puffcap and a cat */
    fix gap[2];
    for (int cat = 0; cat < 2; cat++) {
        animals_reset(&g.animals, 5), foes_reset(&g.foes, 3);
        g.player.x = FIX(px) + FIX_ONE / 2, g.player.z = FIX(pz) + FIX_ONE / 2, g.player.y = FIX(y0), g.health = HEALTH_MAX, g.knocked_out = 0;
        if (cat) {
            const int c = animals_put(&g.animals, A_CAT, FIX(px + 1), FIX(y0), FIX(pz + 1), 0);
            animals_won(&a[c]), a[c].sits = 1;
        }
        const int f = foes_put(&g.foes, F_PUFFCAP, FIX(px), FIX(y0), FIX(pz + 9), DEG(180));
        g.foes.f[f].band = 1, gap[cat] = FIX(9);
        for (int t = 0; t < 240 && g.foes.f[f].alive; t++) {
            g.foes.spawn_ms = -100000;
            calm(&g, none, 1);
            const fix d = size_of(g.foes.f[f].z - g.player.z) > size_of(g.foes.f[f].x - g.player.x) ? size_of(g.foes.f[f].z - g.player.z) : size_of(g.foes.f[f].x - g.player.x);
            gap[cat] = d < gap[cat] ? d : gap[cat];
        }
        CHECK(!cat || g.foes.f[f].alive, "with the cat it never bursts");
    }
    CHECK(gap[0] < FIX(3) && gap[1] > FIX(4), "a puffcap comes to %d.%d blocks, with a cat about to %d.%d", gap[0] >> 16, (gap[0] & 0xFFFF) * 10 >> 16, gap[1] >> 16, (gap[1] & 0xFFFF) * 10 >> 16);
    /* foxes: away from you, not when you sneak; a young one of two you fed is yours */
    animals_reset(&g.animals, 5), foes_reset(&g.foes, 3);
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    i = animals_put(&g.animals, A_FOX, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz + 5), 0);
    calm(&g, shift, 30);
    CHECK(!a[i].flee_ms, "you sneak: the fox stays");
    calm(&g, none, 40);
    CHECK(size_of(a[i].z - g.player.z) > FIX(6) || size_of(a[i].x - g.player.x) > FIX(6), "you walk: it is gone");
    const int j = animals_put(&g.animals, A_FOX, a[i].x + FIX_ONE, FIX(y0), a[i].z, 0);
    a[j].look = 1;
    CHECK(animals_feed(&g.animals, i, I_BERRIES) == 1 && animals_feed(&g.animals, j, I_BERRIES) == 1 && !animal_pet(&a[i]) && animals_tell(&g.animals, i) < 0, "berries: they are kept, not pets");
    int young = -1;
    for (int k = 0; k < 500 && young < 0; k++) {
        calm(&g, none, 1);
        for (int q = 0; q < ANIMALS_MAX; q++)
            young = a[q].alive && a[q].kind == A_FOX && a[q].baby_ms ? q : young;
    }
    CHECK(young >= 0 && animal_pet(&a[young]) && animals_tell(&g.animals, young) == 1, "their young one is yours");
    a[young].baby_ms = 0, a[young].sits = 0;
    CHECK(animal_fights(&a[young]) && !animal_fights(&a[i]), "grown, it fights for you");
    /* the wild fox and the chicken */
    animals_reset(&g.animals, 7);
    i = animals_put(&g.animals, A_FOX, FIX(px + 9), FIX(y0), FIX(pz + 9), 0);
    const int hen = animals_put(&g.animals, A_CHICKEN, FIX(px + 5), FIX(y0), FIX(pz + 10), 0);
    for (int k = 0; k < 600 && a[hen].alive; k++)
        calm(&g, none, 1);
    CHECK(!a[hen].alive && a[i].alive, "a wild fox takes a wild chicken");
    /* a shellback that grows up leaves a scute */
    animals_reset(&g.animals, 7), drops_reset(&g.drops, 1);
    i = animals_put(&g.animals, A_SHELLBACK, FIX(px + 6), FIX(y0), FIX(pz + 6), 0);
    a[i].kept = 1, a[i].baby_ms = 40;
    calm(&g, none, 3);
    lies = 0;
    for (int k = 0; k < DROPS_MAX; k++)
        lies += g.drops.d[k].alive && g.drops.d[k].s.item == I_SCUTE;
    CHECK(lies == 1 && !a[i].baby_ms, "a scute");
    /* all of it kept in a save; a byte wrong there is refused */
    animals_reset(&g.animals, 7);
    static const uint8_t KIND[] = {A_WOLF, A_COW, A_CAT, A_FOX, A_PARROT, A_HORSE};
    for (int k = 0; k < 6; k++) {
        const int q = animals_put(&g.animals, KIND[k], FIX(px + k), FIX(y0), FIX(pz + 6), 0);
        animals_won(&a[q]), a[q].look = KIND[k] == A_FOX ? 1 : KIND[k] == A_CAT ? 2 : KIND[k] == A_PARROT ? 4 : 0, a[q].collar = k < 3 ? 3 : 0;
        a[q].tame = KIND[k] != A_FOX;
    }
    a[0].plate = 33, a[0].hp = 21;
    const long n = save_write(&g, buf);
    CHECK(n > 0 && game_load(&b, buf, n) == 0, "saved");
    const Animal *const c = b.animals.a;
    CHECK(c[0].plate == 33 && c[0].hp == 21 && c[0].collar == 3 && c[0].whole == 40 && c[2].look == 2 && c[2].collar == 3 && c[3].look == 1 && !c[3].tame && c[4].look == 4 && c[4].tame && !c[1].collar,
          "each as it was");
    game_free(&g), game_free(&b);
}

/* 3.0: what the buried city got: step sensors, the dark that closes in, the hunter's cry, SWIFT SNEAK, the Last Compass. */
static void test_deeps_city(void)
{
    static Game g, b;
    static uint8_t buf[600000];
    const Input none = {0};
    CHECK(game_init(&g, 4242, MODE_SURVIVAL) == 0, "a world for sensors");
    World *w = &g.world;
    g.difficulty = NORMAL;
    yard_again(&g);
    const int X = FLOOR(g.spawn_x), Z = FLOOR(g.spawn_z), Y = 40;
#define AT(X_, Y_, Z_) player_place(&g.player, w, FIX(X_) + FIX_ONE / 2, FIX(Y_), FIX(Z_) + FIX_ONE / 2)
    /* how far you sneak in two seconds, by the leggings */
    fix went[4];
    Input ahead = {0};
    ahead.sneak = 1, ahead.move_z = 1;
    for (int l = 0; l < 4; l++) {
        g.worn[2] = l ? (Slot){.item = I_ARMOUR + 2, .count = 1, .enchant = ENCHANT(E_HUSH, l)} : (Slot){0};
        AT(X, Y, Z - 11), g.player.yaw = 0;
        calm(&g, ahead, 20);
        const fix from = g.player.z;
        calm(&g, ahead, 40);
        went[l] = g.player.z - from;
    }
    CHECK(size_of(went[0] - FIX_FRAC(259, 100)) < FIX_ONE / 8 && size_of(went[3] - FIX_FRAC(648, 100)) < FIX_ONE / 4 && went[1] > went[0] && went[2] > went[1],
          "sneaking for two seconds: %.2f, %.2f, %.2f, %.2f blocks", went[0] / 65536., went[1] / 65536., went[2] / 65536., went[3] / 65536.);
    CHECK(enchant_valid(I_ARMOUR + 2, ENCHANT(E_HUSH, 3)) && !enchant_valid(I_ARMOUR + 3, ENCHANT(E_HUSH, 1)) && !enchant_valid(I_IRON_PICK, ENCHANT(E_HUSH, 1)), "on leggings only");
    memset(g.worn, 0, sizeof g.worn);

    /* a sensor hears you walk, lights the lamp beside it for a second, and calls the horn 8 blocks on from it */
    Input walks = {0};
    for (int part = 0; part < 4; part++) {              /* walking, sneaking, on wool, on a rug */
        yard_again(&g), caves_reset(&g.caves), foes_reset(&g.foes, 5);
        for (int k = -12; k <= 12 && part > 1; k++)
            world_edit(w, X + k, part == 2 ? Y - 1 : Y, Z - 8, part == 2 ? B_RED_WOOL : S_RUG + 2);
        world_edit(w, X, Y, Z - 2, S_SENSOR), world_edit(w, X, Y - 1, Z - 1, B_LAMP), world_edit(w, X, Y, Z - 1, S_WIRE), world_edit(w, X, Y, Z + 6, B_MURK_HORN);
        spark_poke(&g.spark, X, Y, Z - 2);
        AT(X, Y, Z - 8);
        calm(&g, none, 80);
        CHECK(!g.caves.cries && world_get(w, X, Y, Z - 2) == S_SENSOR && !g.dark, "all is quiet while you stand");
        int on = 0, lit = 0, off = 0, wire = 0;
        walks.sneak = part == 1;
        for (int k = 0; k < 200; k++) {
            walks.move_x = k / 8 & 1 ? 1 : -1, g.player.yaw = 0, g.health = 20;
            calm(&g, walks, 1);
            on += world_get(w, X, Y, Z - 2) == S_SENSOR + 1, off += world_get(w, X, Y, Z - 2) == S_SENSOR;
            lit += world_get(w, X, Y - 1, Z - 1) == B_LAMP_LIT, wire += world_get(w, X, Y, Z - 1) == S_WIRE + 1;
        }
        CHECK(part ? !on && !g.caves.cries && !lit : on > 60 && g.caves.cries && lit > 60 && wire > 60, "%s: it hears you %d of 200, the lamp %d, the wire %d, %d cries",
              part == 0 ? "walking" : part == 1 ? "sneaking" : part == 2 ? "on wool" : "on a rug", on, lit, wire, g.caves.cries);
        if (!part) {
            CHECK(g.dark == RENDER_DARKS, "the dark closed in (%d)", g.dark);
            calm(&g, none, 200);
            CHECK(!g.dark && world_get(w, X, Y, Z - 2) == S_SENSOR && world_get(w, X, Y - 1, Z - 1) == B_LAMP, "and it is quiet and light again (%d)", g.dark);
            world_edit(w, X, Y, Z - 2, S_SENSOR + 1), spark_reset(&g.spark);         /* (a world saved just as it heard) */
            calm(&g, none, 80);
            CHECK(world_get(w, X, Y, Z - 2) == S_SENSOR, "one that was on when saved goes off");
        }
    }

    /* the hunter behind glass: it draws breath, and its cry goes through that, your armour and your shield */
    for (int far = 0; far < 2; far++) {
        yard_again(&g), caves_reset(&g.caves), foes_reset(&g.foes, 5);
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++)
                for (int y = 0; y < 5; y++)
                    if (abs(dx) == 2 || abs(dz) == 2 || y == 4)
                        world_edit(w, X + dx, Y + y, Z + 6 + dz, B_GLASS);
        const int k = foes_put(&g.foes, F_STONEGRIM, FIX(X) + FIX_ONE / 2, FIX(Y), FIX(Z + 6) + FIX_ONE / 2, DEG(180));
        foes_wake(&g.foes, k);
        g.day_ms = DAY_MS * 3 / 4;                      /* (the sun would have it) */
        for (int i = 0; i < 4; i++)
            g.worn[i] = (Slot){.item = (Item)(I_CLAD + i), .count = 1};
        g.health = 20, g.knocked_out = 0;
        AT(X, Y, Z - 5);
        int warned = 0, struck = 0, after = 0;
        for (int i = 0; i < 260 && !struck; i++) {
            walks.sneak = 0, walks.move_x = i / 8 & 1 ? 1 : -1, g.player.yaw = 0;
            calm(&g, walks, 1);
            if (g.foes.warns)
                warned = 1;
            else if (warned)
                after++;
            if (warned && far)
                AT(X + (i & 1), Y, Z - 11);         /* (17 blocks off: too far for it) */
            if (far && after > 50)
                break;
            struck = g.health < 20;
            g.food = 18;
        }
        CHECK(warned, "it draws breath");
        CHECK(far ? !struck : struck && after >= 34 && after <= 40 && g.health == 10, "its cry %s: health %d, %d steps after the warning", far ? "doesn't reach you far off" : "reaches you", g.health, after);
        CHECK(g.dark == RENDER_DARKS, "it is dark round it");
    }
    memset(g.worn, 0, sizeof g.worn);

    /* the Last Compass */
    foes_reset(&g.foes, 5), yard_again(&g), hold(&g, I_LAST_COMPASS, 1), g.knocked_out = 0, g.health = 20;
    AT(X, Y, Z - 5);
    memset(&g.died, 0, sizeof g.died);
    CHECK(map_use(&g, I_LAST_COMPASS) && strstr(g.note, "not died"), "before any death: %s", g.note);
    g.health = 1, g.safe_ms = 0;
    world_edit(w, X, Y, Z - 5, B_LAVA);
    for (int i = 0; i < 100 && !g.knocked_out; i++)
        calm(&g, none, 1);
    CHECK(g.knocked_out && g.died.on && g.died.x == X && g.died.z == Z - 5 && g.died.realm == REALM_SURFACE, "where you died is known");
    g.knocked_out = 0, g.health = 20, world_edit(w, X, Y, Z - 5, B_AIR);
    AT(X, Y, Z + 7);
    CHECK(map_use(&g, I_LAST_COMPASS) && strstr(g.note, "12 blocks to the north"), "%s", g.note);
    const long len = save_write(&g, buf);
    CHECK(len > 0 && len <= save_size(&g) && game_load(&b, buf, len) == 0 && !memcmp(&b.died, &g.died, sizeof b.died), "and it is saved");
    game_free(&b);
    g.world.realm = REALM_END;
    CHECK(map_use(&g, I_LAST_COMPASS) && strstr(g.note, "world above"), "from another realm: %s", g.note);
    g.world.realm = REALM_SURFACE;
#undef AT

    /* what its chests hold, and how many sensors a new city has */
    int shards = 0, books = 0;
    for (int k = 0; k < 400; k++) {
        Slot in[CHEST_SLOTS];
        chest_loot(w->seed, LOOT_CITY, k * 7, 5, k * 13, in);
        for (int i = 0; i < CHEST_SLOTS; i++) {
            shards += in[i].count && in[i].item == I_ECHO ? in[i].count : 0, books += in[i].count && in[i].item == I_RUNE_BOOK && enchant_level(in[i].enchant, E_HUSH) > 0;
            CHECK(!in[i].count || !in[i].enchant || enchant_valid(in[i].item, in[i].enchant), "runes that fit");
        }
    }
    CHECK(shards > 250 && books > 50, "400 chests: %d echo shards, %d books of SWIFT SNEAK", shards, books);
    int cx = 0, cz = 0, found = 0;
    for (int x = X - 900; x < X + 900 && !found; x += 9)
        for (int z = Z - 900; z < Z + 900 && !found; z += 9)
            if (worldgen_under_place(w->seed, x, -38, z) == LOOT_CITY)
                found = 1, cx = x, cz = z;
    CHECK(found, "a buried city");
    world_to_realm(w, REALM_DEEPS);
    for (int new = 0; new < 2; new++) {
        worldgen_set_land(new ? LAND_HOMES : LAND_FULL);
        world_forget_window(w), world_stream(w, cx, cz, SLOTS * SLOTS);
        int n = 0, hung = 0;
        for (int x = cx - 60; x < cx + 60; x++)
            for (int z = cz - 60; z < cz + 60; z++)
                for (int y = 1; y < WORLD_H - 1; y++)
                    if (shape_sensor(world_get(w, x, y, z)))
                        n++, hung += !block_solid(world_get(w, x, y - 1, z));
        printf("   a buried city%s: %d sensors\n", new ? "" : " of an older world", n);
        CHECK(new ? n >= 12 && n < 70 && !hung : !n, "%d sensors, %d in the air", n, hung);
    }
    worldgen_set_land(LAND_NEW);
    game_free(&g);
}


/* The chunks' lists of shaped blocks stay in order, whatever is put and taken, and say what stands where */
static void test_shape_lists(void)
{
    static World w;
    static Block want[CHUNK][CHUNK][8];
    CHECK(world_alloc(&w) == 0, "a world for the lists");
    static const Block SOME[6] = {S_TORCH, S_FENCE, S_STAIRS + 1, S_STAIRS, S_LADDER, B_AIR};
    uint32_t r = 77;
    int wrong = 0, order = 0;
    for (int i = 0; i < 6000; i++) {
        r = r * 1103515245u + 12345u;
        const int x = (int)(r >> 8 & 15), z = (int)(r >> 12 & 15), y = (int)(r >> 16 & 7);
        const Block b = SOME[(r >> 20) % (i / 1000 % 2 ? 6 : 5)];
        world_edit(&w, x, 50 + y, z, b), want[x][z][y] = b;
        wrong += world_shape(&w, x, 50 + y, z) != b;
        if (i % 500)
            continue;
        const ShapeSlot *const s = &w.shapes[0][0];
        for (int k = 1; k < s->n; k++)
            order += s->at[k - 1] >= s->at[k];
        for (int q = 0; q < CHUNK * CHUNK * 8; q++)
            wrong += world_shape(&w, q >> 7, 50 + (q & 7), q >> 3 & 15) != want[q >> 7][q >> 3 & 15][q & 7];
    }
    CHECK(!wrong && !order, "%d cells wrong, %d out of order", wrong, order);
    world_free(&w);
}

/* A village drawn as the game draws it, against each side painted at once and all of the land drawn: the pictures of small
 * things must not be mixed up while they wait, and what a roof hides is not missed */
static void test_village_pictures(void)
{
    extern int render_later, render_roofs, render_roof_squares;
    static uint16_t a[SCREEN_W * SCREEN_H], b[SCREEN_W * SCREEN_H], c[SCREEN_W * SCREEN_H];
    Game g;
    CHECK(!game_init(&g, 20261218u, MODE_SURVIVAL), "a game");
    World *const w = &g.world;
    const Village *const v = village_near(w->seed, 0, 0, 0);
    const int x0 = v->x0, z0 = v->z0, wind = render_wind;
    render_wind = 0;
    world_stream(w, x0 + 24, z0 + 24, SLOTS * SLOTS);
    int mixed = 0, off = 0, most = 0, hid = 0, settled = 0;
    uint32_t r = 3;
    for (int f = 0; f < 60; f++) {
        r = r * 1103515245u + 12345u;
        const int x = x0 + 8 + (int)(r >> 16) % 40, z = z0 + 8 + (int)(r >> 8 & 0xFFFF) % 40;
        g.day_ms = f & 1 ? NIGHT_MS + 5000u : 300000u;
        g.player.x = FIX(x) + FIX_ONE / 2, g.player.z = FIX(z) + FIX_ONE / 2, g.player.y = FIX((f % 3 ? world_ground(w, x, z) : v->y) + 1);
        g.player.yaw = (int)(r >> 5) & ANGLE_MASK, g.player.pitch = -DEG(f % 5 * 7);
        /* (the light and the far land take some pictures to follow a jump like that) */
        render_later = 32, render_roofs = 0, game_draw(&g, a, 2);
        int still = 0;
        for (int k = 0; k < 40 && still < 2; k++) {
            game_draw(&g, b, 2);
            still = memcmp(a, b, sizeof a) ? 0 : still + 1;
            memcpy(a, b, sizeof a);
        }
        settled += still == 2;
        if (still < 2)
            continue;
        render_later = 1, game_draw(&g, a, 2);
        render_later = 32, game_draw(&g, b, 2);
        render_roofs = 1, memset(c, 0x55, sizeof c), game_draw(&g, c, 2), hid += render_roof_squares;
        int n = 0;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            mixed += a[i] != b[i], n += b[i] != c[i];
        off += n, most = n > most ? n : most;
    }
    printf("   %d pictures, %d squares left out in each; %d dots differ in all, %d at most\n", settled, hid / 60, off, most);
    CHECK(settled >= 50, "only %d of 60 pictures came to rest", settled);
    CHECK(!mixed, "%d dots by waiting", mixed);
    CHECK(hid > 60 * 20 && most < 60 && off < 60 * 5, "%d squares, %d dots, %d at most", hid, off, most);
    render_wind = wind;
    game_free(&g);
}

/* Quick copies of the textures asked for most (render_quick): the same pictures with them as without, while you
 * walk, the light changes, the water moves and textures come and go. */
static void test_quick_copies(void)
{
    static uint16_t a[SCREEN_W * SCREEN_H], b[SCREEN_W * SCREEN_H], c[SCREEN_W * SCREEN_H];
    uint8_t *const room = malloc(RENDER_QUICK * 1280 + 64);
    Game g;
    CHECK(room && !game_init(&g, 20261218u, MODE_SURVIVAL), "a game");
    World *const w = &g.world;
    const Village *const v = village_near(w->seed, 0, 0, 0);
    memset(room, 0xA5, RENDER_QUICK * 1280 + 64);
    CHECK(render_quick(room), "it is tried out and used");
    const int made0 = render_quick_made();
    int same = 0, wrong = 0, dots = 0;
    for (int f = 0; f < 150; f++) {
        const int leg = f / 50, on = f % 50;            /* by day through the village, by night, then along a shore far from it */
        const int x = v->x0 + 8 + on * 2 / 3 + (leg == 2 ? 300 : 0), z = v->z0 + 20 + (leg == 2 ? 200 : 0);
        world_stream(w, x, z, SLOTS * SLOTS);
        g.day_ms = (leg == 1 ? NIGHT_MS + 5000u : 300000u) + (uint32_t)on * 1500u;
        g.player.x = FIX(x) + FIX_ONE / 2, g.player.z = FIX(z) + FIX_ONE / 2, g.player.y = FIX(world_ground(w, x, z) + 1);
        g.player.yaw = (f * 24) & ANGLE_MASK, g.player.pitch = -DEG(f % 7 * 8);
        for (int k = 0; k < 3; k++) {                   /* (the light may take some pictures to follow) */
            render_quick_off = 1, game_draw(&g, a, 2);
            render_quick_off = 0, game_draw(&g, b, 2);
            render_quick_off = 1, game_draw(&g, c, 2);
            if (memcmp(a, c, sizeof a))
                continue;
            same++, wrong += memcmp(a, b, sizeof a) != 0;
            for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
                dots += a[i] != b[i];
        }
    }
    render_quick_off = 0;
    int past = 0;
    for (int i = 0; i < 64; i++)
        past += room[RENDER_QUICK * 1280 + i] != 0xA5;
    printf("   %d pictures compared, %d copies made\n", same, render_quick_made() - made0);
    CHECK(same > 200 && render_quick_made() - made0 > 100, "%d compared, %d copies", same, render_quick_made() - made0);
    CHECK(!wrong, "%d pictures, %d dots", wrong, dots);
    CHECK(!past, "within their room");
    CHECK(!render_quick(0), "and none again");
    game_draw(&g, a, 2);
    game_free(&g);
    free(room);
}

#include "trove_tests.h"
#include "wilds_tests.h"

static void (*const GROUPS[])(void) = {test_hearts_land, test_gnarl, test_nests_land, test_bees, test_wild_animals, test_rockets, test_spyglass, test_ember_lands, test_ride_wader, test_gnarl_shows, test_trove_ground, test_trove_digging, test_trove_land, test_blight, test_beacons, test_trials_land, test_trials, test_gusts, test_mansion_land, test_mansion, test_pets, test_quick_copies, test_shape_lists, test_village_pictures, group_shared, group_places, test_stretches, test_animals, test_far,
                                       test_standing_still, test_save, test_motion, test_outside,
                                       test_sharp_table, test_chests, test_villages, test_mirror, test_dusk, test_foes, test_foes_come,
                                       test_foes_a, test_foes_b, test_kept_animals, test_survival_more,
                                       test_weather, test_bow_and_runes, test_steps_and_flying, test_sparks, test_texture_pack, test_pack_creatures, test_rich_land, test_lush_land, test_shaped_blocks, test_ember, test_foes_c, test_new_beasts, test_trading, test_home, test_light, test_lamps, test_exploring, test_boats, test_map, test_fishing, test_hunt, test_deeps, test_lairs, test_falling, test_water, test_bounce, test_carts, test_gate, test_dragon, test_brewing, test_potions, test_shield, test_building, test_runes, test_farming, test_machines, test_sea, test_high, test_texture_places, test_proper_worlds, test_waves, test_motes, test_wind, test_storm, test_night, test_horses, test_raids, test_keeps, test_temple, test_far_city, test_deeps_city};
#define NGROUPS ((int)(sizeof GROUPS / sizeof *GROUPS))

/* test_engine: everything; test_engine <n>: group n alone ("groups": how many there are) */
int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "groups")) {
        printf("%d\n", NGROUPS);
        return 0;
    }
    setvbuf(stdout, 0, _IOLBF, 1 << 12);          /* (what it said stays, should it crash) */
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    if (world_alloc(&shared.world)) {
        printf("no memory\n");
        return 1;
    }
    if (only <= 0)
        test_fixed();
    render_init();
    for (int i = 0; i < NGROUPS; i++)
        if (only < 0 || only == i)
            GROUPS[i]();
    world_free(&shared.world);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
