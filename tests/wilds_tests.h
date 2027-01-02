#include "../src/wilds.h"
/* The tests of 3.2; part of test_engine.c. */

/* You, somewhere in that kind of land: 1, or 0 if there is none near. */
static int go_to_region(Game *g, int region, int nth)
{
    World *const w = &g->world;
    for (int ring = 0; ring < 90; ring++)
        for (int k = 0; k < (ring ? 8 * ring : 1); k++) {
            const int q = ring ? k % (2 * ring) : 0, s = ring ? k / (2 * ring) : 0;
            const int x = 64 * (s == 0 ? -ring + q : s == 1 ? ring : s == 2 ? ring - q : -ring), z = 64 * (s == 0 ? -ring : s == 1 ? -ring + q : s == 2 ? ring : ring - q);
            int in = worldgen_region(w->seed, x, z) == region;
            for (int d = -24; d <= 24 && in; d += 24)
                in = worldgen_region(w->seed, x + d, z) == region && worldgen_region(w->seed, x, z + d) == region;
            if (!in || nth--)
                continue;
            worldgen_at(w, w->seed, x, z);
            player_place(&g->player, w, FIX(x) + FIX_ONE / 2, FIX(world_ground(w, x, z) + 1), FIX(z) + FIX_ONE / 2);
            foes_reset(&g->foes, 7), animals_reset(&g->animals, 7);
            return 1;
        }
    return 0;
}

/* How many cells within r blocks hold a shape from `from`, n kinds; the last one's place. */
static int shapes_about(const Game *g, int from, int n, int r, int *x, int *y, int *z)
{
    int c = 0;
    const int px = FLOOR(g->player.x), pz = FLOOR(g->player.z);
    for (int dx = -r; dx <= r; dx++)
        for (int dz = -r; dz <= r; dz++)
            for (int yy = 1; yy < WORLD_H; yy++) {
                const Block b = world_thing(&g->world, px + dx, yy, pz + dz);
                if (b >= from && b < from + n)
                    c++, *x = px + dx, *y = yy, *z = pz + dz;
            }
    return c;
}

static int foe_of(const Game *g, int kind)
{
    for (int i = 0; i < FOES_MAX; i++)
        if (g->foes.f[i].alive && g->foes.f[i].kind == kind && !g->foes.f[i].dying_ms)
            return i;
    return -1;
}

static void test_hearts_land(void)
{
    static Game g;
    int woods = 0, hearts = 0, walks = 0, x = 0, y = 0, z = 0;
    for (int seed = 0; seed < 4; seed++) {
        CHECK(!game_init(&g, 501u + (uint32_t)seed * 31, MODE_SURVIVAL), "a world");
        for (int nth = 0; nth < 2; nth++) {
            if (!go_to_region(&g, REGION_PALE_WOODS, nth))
                continue;
            g.day_ms = 200000, woods++;
            run_ms(&g, 10000, 1);
            const int n = shapes_about(&g, S_GNARL, 2, 24, &x, &y, &z);
            hearts += n;
            CHECK(n < 24, "not too many: %d", n);
            if (!n)
                continue;
            CHECK(world_thing(&g.world, x, y, z) == S_GNARL && wilds_beats(&g.world, x, y, z) && world_edited(&g.world, x, y, z), "asleep, in a trunk");
            run_ms(&g, 10000, 1);
            const int n2 = shapes_about(&g, S_GNARL, 2, 24, &x, &y, &z);
            CHECK(n2 == n, "and no more of them later (%d, %d; you at %d %d, world %d)", n, n2, FLOOR(g.player.x), FLOOR(g.player.z), seed);
            /* taken out: none comes back */
            for (int k = 0; k < 40 && shapes_about(&g, S_GNARL, 2, 24, &x, &y, &z); k++)
                world_edit(&g.world, x, y, z, B_AIR);
            run_ms(&g, 10000, 1);
            CHECK(!shapes_about(&g, S_GNARL, 2, 24, &x, &y, &z), "once taken, gone");
            walks++;
        }
        /* by night one calls its gnarl */
        if (!go_to_region(&g, REGION_PALE_WOODS, 0))
            continue;
        game_free(&g);
        CHECK(!game_init(&g, 501u + (uint32_t)seed * 31, MODE_SURVIVAL) && go_to_region(&g, REGION_PALE_WOODS, 0), "again");
        g.day_ms = NIGHT_AT, g.difficulty = NORMAL;
        run_ms(&g, 15000, 1);
        for (int k = 0; k < 30 && foe_of(&g, F_GNARL) < 0; k++)
            run_ms(&g, 1000, 1);
        if (shapes_about(&g, S_GNARL + 1, 1, 24, &x, &y, &z))
            CHECK(foe_of(&g, F_GNARL) >= 0, "world %d: a gnarl by night (heart %d %d %d, you %d %d %d)", seed, x, y, z, FLOOR(g.player.x), FLOOR(g.player.y), FLOOR(g.player.z));
        game_free(&g);
    }
    printf("  hearts: %d in %d woods\n", hearts, woods);
    CHECK(woods >= 5 && hearts >= woods && walks >= 4, "%d hearts in %d woods (%d looked at)", hearts, woods, walks);
}

static void test_gnarl(void)
{
    static Game g;
    const Input none = {0};
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world");
    World *const w = &g.world;
    g.difficulty = NORMAL;
    foe_yard(&g, B_GRASS, 0);
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z), y0 = 40, hx = px - 9, hz = pz;
    for (int k = 0; k < 4; k++)
        world_set(w, hx, y0 + k, hz, B_PALE_LOG);
    world_edit(w, hx, y0 + 2, hz, S_GNARL);
    CHECK(wilds_beats(w, hx, y0 + 2, hz) && block_solid(world_get(w, hx, y0, hz)), "a tree with a heart");
    g.day_ms = 200000;
    run_ms(&g, 3000, 1);
    CHECK(world_thing(w, hx, y0 + 2, hz) == S_GNARL && foe_of(&g, F_GNARL) < 0, "by day it sleeps");
    g.day_ms = NIGHT_AT;
    for (int k = 0; k < 40 && foe_of(&g, F_GNARL) < 0; k++)
        run_ms(&g, 500, 1);
    int i = foe_of(&g, F_GNARL);
    CHECK(i >= 0 && world_thing(w, hx, y0 + 2, hz) == S_GNARL + 1, "by night it wakes, and calls");
    if (i < 0) {
        game_free(&g);
        return;
    }
    Foe *const f = &g.foes.f[i];
    /* looked at: not a step; looked away: it comes */
    f->x = FIX(px) + FIX_ONE / 2, f->z = FIX(pz + 9) + FIX_ONE / 2, f->y = FIX(y0), f->lost_ms = 0;
    g.player.yaw = 0;
    const fix z0 = f->z;
    run_ms(&g, 3000, 1);
    CHECK(f->alive && f->z == z0 && f->x == FIX(px) + FIX_ONE / 2, "it stands while you look (%.2f)", (f->z - z0) / 65536.0);
    g.player.yaw = DEG(180);
    run_ms(&g, 2000, 1);
    CHECK(f->z < z0 - FIX(1), "and comes when you don't (%.2f)", (f->z - z0) / 65536.0);
    const int hp = g.health;
    int hurt_by_it = 0;
    for (int k = 0; k < 200 && !hurt_by_it; k++)
        calm(&g, none, 1), g.player.yaw = DEG(180), hurt_by_it = g.health < hp && g.hurt_by == HURT_FOE + F_GNARL;
    CHECK(hurt_by_it, "it strikes from behind");
    /* no blow hurts it while the heart beats; the heart bleeds resin */
    drops_reset(&g.drops, 1);
    const int was = f->hp;
    for (int k = 0; k < 6; k++)
        game_strike_foe(&g, i, 50, g.player.x, g.player.z), run_ms(&g, 400, 1);
    CHECK(f->alive && f->hp == was && dropped(&g, I_RESIN) > 0, "unhurt (%d of %d), resin %d", f->hp, was, dropped(&g, I_RESIN));
    /* the heart broken: it crumbles; resin and experience */
    drops_reset(&g.drops, 1);
    hold(&g, I_IRON, 1);
    wilds_lost(&g, S_GNARL + 1, hx, y0 + 2, hz, 1), world_edit(w, hx, y0 + 2, hz, B_AIR);
    run_ms(&g, 1500, 1);
    CHECK(foe_of(&g, F_GNARL) < 0 && had_of(&g, I_RESIN) + dropped(&g, I_RESIN) > 0 && deed_done(&g, DEED_HEART), "the heart broken, it is gone");
    /* one you made works, between pale logs only; and day ends it */
    world_edit(w, hx, y0 + 2, hz, S_GNARL);
    for (int k = 0; k < 40 && foe_of(&g, F_GNARL) < 0; k++)
        run_ms(&g, 500, 1);
    CHECK(foe_of(&g, F_GNARL) >= 0, "one put back calls another");
    g.day_ms = 200000;
    run_ms(&g, 2500, 1);
    CHECK(foe_of(&g, F_GNARL) < 0 && world_thing(w, hx, y0 + 2, hz) == S_GNARL, "day comes: it crumbles, the heart sleeps");
    g.day_ms = NIGHT_AT;
    world_set(w, hx, y0 + 3, hz, B_STONE);
    run_ms(&g, 6000, 1);
    CHECK(foe_of(&g, F_GNARL) < 0 && world_thing(w, hx, y0 + 2, hz) == S_GNARL, "no pale wood over it: it sleeps on");
    world_set(w, hx, y0 + 3, hz, B_PALE_LOG);
    g.difficulty = PEACEFUL;
    run_ms(&g, 4000, 1);
    CHECK(foe_of(&g, F_GNARL) < 0, "none when it is peaceful");
    game_draw(&g, fb, 1);
    game_free(&g);
}

/* ---- bees ---- */

static void test_nests_land(void)
{
    static Game g;
    static const int LAND[3] = {REGION_MEADOW, REGION_TEMPERATE, REGION_BLOSSOM};
    int places = 0, nests = 0, x = 0, y = 0, z = 0, bees = 0;
    for (int seed = 0; seed < 3; seed++) {
        CHECK(!game_init(&g, 77u + (uint32_t)seed * 13, MODE_SURVIVAL), "a world");
        for (int k = 0; k < 6; k++) {
            if (!go_to_region(&g, LAND[k % 3], k / 3))
                continue;
            g.day_ms = 200000, g.raining = 0, g.weather_ms = 9999999, places++;
            run_ms(&g, 10000, 1);
            const int n = shapes_about(&g, S_HIVE, 2 * HIVES, 24, &x, &y, &z);
            CHECK(n < 12, "%d nests in %s", n, worldgen_region_name(LAND[k % 3]));
            nests += n;
            if (!n)
                continue;
            const Block b = world_thing(&g.world, x, y, z);
            int sides = 0;
            for (int s = 0; s < 4; s++)
                sides += world_get(&g.world, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]) == B_LOG;
            CHECK(hive_wild(b) && hive_honey(b) < HONEY_FULL && sides, "a wild nest at a trunk");
            run_ms(&g, 12000, 1);
            bees += animals_of(&g.animals, A_BEE) > 0;
        }
        game_free(&g);
    }
    printf("  nests: %d at %d places, bees at %d\n", nests, places, bees);
    CHECK(places > 8 && nests >= places / 3 && bees >= 2, "%d nests at %d places, bees %d", nests, places, bees);
}

static void test_bees(void)
{
    static Game g;
    const Input none = {0};
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world");
    World *const w = &g.world;
    Animals *const a = &g.animals;
    foe_yard(&g, B_GRASS, 0);
    g.difficulty = NORMAL, g.day_ms = 200000, g.raining = 0, g.weather_ms = 9999999;
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z), y0 = 40, hx = px + 6, hz = pz + 6;
    player_place(&g.player, w, FIX(px - 6) + FIX_ONE / 2, FIX(y0), FIX(pz - 6) + FIX_ONE / 2);
    world_set(w, hx + 1, y0, hz, B_LOG), world_set(w, hx + 1, y0 + 1, hz, B_LOG), world_set(w, hx + 1, y0 + 2, hz, B_LOG);
    world_edit(w, hx, y0 + 2, hz, S_HIVE + SIDE_W);
    run_ms(&g, 15000, 1);
    CHECK(!animals_of(a, A_BEE), "no flowers, no bees in a hive of yours");
    for (int k = 0; k < 5; k++)
        world_set(w, px + 2 + k, y0, pz + 3, k & 1 ? S_PLANT + PLANT_RED : S_WILD + WILD_BLUE);
    int most = 0, full = 0, dusty = 0, landed = 0;
    for (int s = 0; s < 900 && !full; s++) {
        run_ms(&g, 1000, 1), g.day_ms = 200000, g.raining = 0;
        const int n = animals_of(a, A_BEE);
        most = n > most ? n : most;
        for (int i = 0; i < ANIMALS_MAX; i++) {
            dusty |= a->a[i].alive && a->a[i].kind == A_BEE && a->a[i].look == 1;
            landed += a->a[i].alive && a->a[i].kind == A_BEE && block_solid(world_get(w, FLOOR(a->a[i].x), FLOOR(a->a[i].y), FLOOR(a->a[i].z)));
        }
        full = hive_honey(world_thing(w, hx, y0 + 2, hz)) == HONEY_FULL ? s + 1 : 0;
    }
    printf("  hive: full after %d s, %d bees at most\n", full, most);
    CHECK(most == 2 && full > 200 && dusty && !landed, "two bees fill it (%d bees, %d s, pollen %d, in a wall %d)", most, full, dusty, landed);
    /* rain and night: they go in */
    g.raining = 1;
    for (int k = 0; k < 40; k++)
        run_ms(&g, 1000, 1), g.raining = 1, g.day_ms = 200000;
    CHECK(!animals_of(a, A_BEE), "in the rain they stay in (%d out)", animals_of(a, A_BEE));
    g.raining = 0;
    for (int k = 0; k < 30 && !animals_of(a, A_BEE); k++)
        run_ms(&g, 1000, 1), g.raining = 0, g.day_ms = 200000;
    CHECK(animals_of(a, A_BEE), "and come out after it");
    /* shears: three combs, and the bees are cross; one sting, and it dies of it */
    player_place(&g.player, w, FIX(hx - 2) + FIX_ONE / 2, FIX(y0), FIX(hz) + FIX_ONE / 2);
    hold(&g, I_SHEARS, 1);
    g.target = (Pick){.hit = 1, .x = hx, .y = y0 + 2, .z = hz};
    CHECK(wilds_use(&g, world_thing(w, hx, y0 + 2, hz), 1) && had_of(&g, I_COMB) == 3 && !hive_honey(world_thing(w, hx, y0 + 2, hz)) && deed_done(&g, DEED_HONEY), "combs");
    const int before = animals_of(a, A_BEE);
    int stung = 0;
    g.health = HEALTH_MAX, fx_clear(&g.fx);
    for (int k = 0; k < 400 && !stung; k++)
        calm(&g, none, 1), stung = g.hurt_by == HURT_BEAST + A_BEE && g.health < HEALTH_MAX;
    CHECK(stung && fx_on(&g.fx, FX_POISON), "stung, and poisoned");
    run_ms(&g, 600, 1);
    CHECK(animals_of(a, A_BEE) < before, "that one is dead");
    /* honey cures it */
    hold(&g, I_HONEY, 2), g.food = 4, g.health = HEALTH_MAX;
    Input in = none;
    in.place_held = 1, in.ok = 1, g.player.pitch = DEG(60);
    for (int k = 0; k < 60 && inv_count(g.inv, I_HONEY) == 2; k++)
        calm(&g, in, 1), g.food = g.food < 4 ? 4 : g.food;
    CHECK(inv_count(g.inv, I_HONEY) == 1 && inv_count(g.inv, I_BOTTLE) == 1 && !fx_on(&g.fx, FX_POISON), "a bottle of honey: fed, cured, the bottle left");
    /* a fire under it keeps them calm */
    world_edit(w, hx, y0 + 2, hz, S_HIVE + SIDE_W + 4 * HONEY_FULL), world_edit(w, hx, y0, hz, S_CAMPFIRE);
    animals_reset(a, 3);
    const int i = animals_put(a, A_BEE, FIX(hx - 1), FIX(y0 + 2), FIX(hz), 0);
    hold(&g, I_BOTTLE, 3);
    g.target = (Pick){.hit = 1, .x = hx, .y = y0 + 2, .z = hz};
    CHECK(wilds_use(&g, world_thing(w, hx, y0 + 2, hz), 1) && had_of(&g, I_HONEY) == 1 && inv_count(g.inv, I_BOTTLE) == 2 && !a->a[i].cross_ms, "over a fire: honey, and peace");
    /* fed: it comes along */
    a->a[i].x = g.player.x + FIX(6), a->a[i].z = g.player.z - FIX(3), a->a[i].y = FIX(y0 + 2);
    CHECK(animals_feed(a, i, I_PLANT + PLANT_RED) == 1, "it likes flowers");
    run_ms(&g, 4000, 1);
    CHECK(a->a[i].alive && abs(a->a[i].x - g.player.x) < FIX(3) && abs(a->a[i].z - g.player.z) < FIX(3) && !a->a[i].kept, "and follows");
    game_draw(&g, fb, 1);
    game_free(&g);
}

/* ---- the other animals ---- */

static void test_wild_animals(void)
{
    static Game g;
    const Input none = {0};
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world");
    World *const w = &g.world;
    Animals *const a = &g.animals;
    foe_yard(&g, B_GRASS, 0);
    g.difficulty = NORMAL, g.day_ms = 200000;
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z), y0 = 40;
    /* the bear: at peace; not once struck, nor by its cub */
    int i = animals_put(a, A_BEAR, g.player.x, FIX(y0), g.player.z + FIX(7), DEG(180));
    run_ms(&g, 6000, 0);
    CHECK(g.health == HEALTH_MAX && a->a[i].alive, "it lets you be");
    game_strike_animal(&g, i, 3, g.player.x, g.player.z);
    int bitten = 0;
    for (int k = 0; k < 300 && !bitten; k++)
        calm(&g, none, 1), bitten = g.hurt_by == HURT_BEAST + A_BEAR && g.health <= HEALTH_MAX - 5;
    CHECK(bitten, "struck, it strikes back (health %d)", g.health);
    animals_reset(a, 3), g.health = HEALTH_MAX, g.hurt_by = 0, player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2);
    animals_put(a, A_BEAR, g.player.x, FIX(y0), g.player.z + FIX(6), DEG(180));
    a->a[animals_put(a, A_BEAR, g.player.x + FIX(2), FIX(y0), g.player.z + FIX(3), DEG(180))].baby_ms = BABY_MS;
    bitten = 0;
    for (int k = 0; k < 300 && !bitten; k++)
        calm(&g, none, 1), bitten = g.hurt_by == HURT_BEAST + A_BEAR;
    CHECK(bitten, "near its cub it is after you");
    /* a frog hops, and eats a small slime */
    animals_reset(a, 3);
    i = animals_put(a, A_FROG, g.player.x + FIX(5), FIX(y0), g.player.z + FIX(5), 0);
    int hop = 0;
    for (int k = 0; k < 400; k++)
        run_ms(&g, 50, 1), hop += a->a[i].hop_ms > 0;
    CHECK(hop > 20 && a->a[i].alive, "it hops (%d)", hop);
    foes_reset(&g.foes, 1), drops_reset(&g.drops, 1);
    const int s = foes_put(&g.foes, F_SLIME, a->a[i].x + FIX_ONE, FIX(y0), a->a[i].z + FIX_ONE, 0);
    g.foes.f[s].small = 1, g.foes.f[s].hp = 4;
    run_ms(&g, 2500, 1);
    CHECK(!g.foes.f[s].alive && deed_done(&g, DEED_FROG), "and the small slime is gone");
    /* shellbacks: eggs, on sand; they hatch by night */
    animals_reset(a, 3), foes_reset(&g.foes, 1), g.difficulty = PEACEFUL;
    for (int dx = -6; dx <= -2; dx++)
        for (int dz = -6; dz <= 6; dz++)
            world_set(w, px + dx, y0 - 1, pz + dz, B_SAND);
    for (int k = 0; k < 2; k++)
        animals_feed(a, animals_put(a, A_SHELLBACK, g.player.x + FIX(2 + 2 * k), FIX(y0), g.player.z + FIX(3), 0), B_REEDS);
    int x = 0, y = 0, z = 0, eggs = 0, carried = 0;
    for (int k = 0; k < 400 && !eggs; k++) {
        run_ms(&g, 1000, 1), eggs = shapes_about(&g, S_CLUTCH, 12, 12, &x, &y, &z), g.day_ms = 200000;
        for (int q = 0; q < ANIMALS_MAX; q++)
            carried |= a->a[q].alive && a->a[q].eggs;
    }
    CHECK(carried && eggs == 1 && world_get(w, x, y - 1, z) == B_SAND && animals_of(a, A_SHELLBACK) == 2, "eggs in the sand (%d, carried %d)", eggs, carried);
    animals_reset(a, 3);
    world_edit(w, x, y, z, S_CLUTCH + 2);
    int cracks = 0, last = S_CLUTCH + 2;
    for (int k = 0; k < 4000 && world_thing(w, x, y, z) != B_AIR; k++) {
        run_ms(&g, 1000, 1), g.day_ms = NIGHT_AT;
        cracks += world_thing(w, x, y, z) != (Block)last, last = world_thing(w, x, y, z);
    }
    int young = 0;
    for (int q = 0; q < ANIMALS_MAX; q++)
        young += a->a[q].alive && a->a[q].kind == A_SHELLBACK && a->a[q].baby_ms && a->a[q].kept;
    CHECK(cracks == 3 && young == 3 && deed_done(&g, DEED_EGGS), "three cracks (%d), three young (%d)", cracks, young);
    /* another egg to those there; and one under your feet */
    hold(&g, I_CLUTCH, 5);
    world_edit(w, px + 3, y0, pz, S_CLUTCH), g.target = (Pick){.hit = 1, .x = px + 3, .y = y0, .z = pz};
    CHECK(wilds_use(&g, S_CLUTCH, 1) && world_thing(w, px + 3, y0, pz) == S_CLUTCH + 1 && inv_count(g.inv, I_CLUTCH) == 4, "two eggs");
    CHECK(!wilds_use(&g, S_CLUTCH + 3, 1), "four are enough");
    player_place(&g.player, w, FIX(px + 3) + FIX_ONE / 2, FIX(y0 + 2), FIX(pz) + FIX_ONE / 2);
    run_ms(&g, 1500, 1);
    CHECK(world_thing(w, px + 3, y0, pz) == S_CLUTCH, "jumped on: one is broken");
    game_draw(&g, fb, 1);
    game_free(&g);
}

static int stars_of(const Game *g)
{
    int n = 0;
    for (int i = 0; i < g->motes.n; i++)
        n += g->motes.m[i].kind == M_STAR;
    return n;
}

/* A press of Enter, then so long with it held or not. */
static void press_for(Game *g, int ms, int held)
{
    Input in = {.place_held = 1, .ok = 1};
    game_update(g, &in, 30);
    in.ok = 0, in.place_held = held;
    for (int t = 0; t < ms; t += 30)
        game_update(g, &in, 30);
}

static void test_rockets(void)
{
    static Game g;
    CHECK(!game_init(&g, 77, MODE_SURVIVAL), "a world");
    g.difficulty = PEACEFUL, g.day_ms = 200000;
    run_ms(&g, 500, 1);
    /* set off from the ground: it goes up and bursts */
    memset(g.inv, 0, sizeof g.inv), g.slot = 0;
    g.inv[0] = (Slot){.item = I_ROCKET, .count = 5};
    g.player.pitch = -DEG(60);
    run_ms(&g, 100, 1);
    CHECK(g.target.hit, "the ground is in reach");
    const fix from = g.player.y;
    press_for(&g, 600, 0);
    int at = -1;
    for (int i = 0; i < ARROWS_MAX; i++)
        at = g.arrows.a[i].ms && g.arrows.a[i].rocket == 1 ? i : at;
    CHECK(at >= 0 && g.inv[0].count == 4 && g.arrows.a[at].y > from + FIX(4), "one flies (%d)", g.inv[0].count);
    int most = 0;
    for (int t = 0; t < 2500; t += 50)
        run_ms(&g, 50, 1), most = stars_of(&g) > most ? stars_of(&g) : most;
    CHECK(most >= 50 && !arrows_count(&g.arrows) && g.health == HEALTH_MAX, "and bursts: %d stars", most);
    /* on wings */
    fix high[2], fast[2];
    for (int k = 0; k < 2; k++) {
        g.worn[1] = (Slot){.item = I_WINGS, .count = 1};
        g.player.y = FIX(WORLD_H + 6), g.player.fall_top = g.player.y, g.player.on_ground = 0, g.player.vx = g.player.vz = 0, g.player.vy = -FIX(2);
        g.player.gliding = g.player.winged = 1, g.player.pitch = DEG(20), g.slot = k;
        g.inv[0] = (Slot){.item = I_ROCKET, .count = 2};
        press_for(&g, 1400, 0);
        high[k] = g.player.y, fast[k] = fsqrt(fmul(g.player.vx, g.player.vx) + fmul(g.player.vz, g.player.vz));
        CHECK(g.player.gliding, "still on them");
    }
    CHECK(high[0] > high[1] + FIX(6) && fast[0] > FIX(15) && fast[0] <= FIX(21) && deed_done(&g, DEED_ROCKET), "a rocket takes you up: %.1f and %.1f, at %.1f",
          high[0] / 65536.0, high[1] / 65536.0, fast[0] / 65536.0);
    /* in the crossbow: those beside it, or when there are no arrows */
    game_free(&g);
    CHECK(!game_init(&g, 77, MODE_SURVIVAL), "a world");
    g.day_ms = 800000, g.difficulty = NORMAL;
    for (int k = 0; k < 3; k++) {
        memset(g.inv, 0, sizeof g.inv), g.slot = 0;
        g.inv[0] = (Slot){.item = I_CROSSBOW, .count = 1};
        g.inv[k == 0 ? 1 : 3] = (Slot){.item = I_ROCKET, .count = 4};
        if (k < 2)
            g.inv[5] = (Slot){.item = I_ARROW, .count = 4};
        g.player.pitch = DEG(30), g.use_held = 0;
        run_ms(&g, 100, 1);
        press_for(&g, 1600, 1);
        CHECK(g.inv[0].item == (k == 1 ? I_LOADED : I_ROCKET_BOW) && inv_count(g.inv, I_ROCKET) == (k == 1 ? 4 : 3), "loaded with what it should be (%d: %s)", k, item_name(g.inv[0].item));
    }
    const Slot loaded = g.inv[0];
    foe_yard(&g, B_STONE, 0);
    g.inv[0] = loaded, g.slot = 0, g.player.pitch = 0, g.player.yaw = 0;
    calm(&g, (Input){0}, 2);
    const int z = foes_put(&g.foes, F_ZOMBIE, g.player.x + fsin(g.player.yaw) * 7, g.player.y, g.player.z + fcos(g.player.yaw) * 7, 0);
    const int hp = g.foes.f[z].hp;
    press_for(&g, 1300, 0);
    CHECK(g.inv[0].item == I_CROSSBOW && (!g.foes.f[z].alive || g.foes.f[z].dying_ms || g.foes.f[z].hp <= hp - 7), "it hits hard (%d of %d left)", g.foes.f[z].hp, hp);
    game_free(&g);
}

static void test_spyglass(void)
{
    static Game g;
    static uint16_t a[SCREEN_W * SCREEN_H], b[SCREEN_W * SCREEN_H], c[SCREEN_W * SCREEN_H];
    CHECK(!game_init(&g, 31, MODE_SURVIVAL), "a world");
    g.difficulty = PEACEFUL, g.day_ms = 200000, g.hud_off = 1;
    memset(g.inv, 0, sizeof g.inv), g.slot = 0;
    g.inv[0] = (Slot){.item = I_SPYGLASS, .count = 1};
    g.player.pitch = DEG(5);
    run_ms(&g, 1500, 1);
    Camera eye;
    game_view_camera(&g, &eye);
    CHECK(eye.zoom <= 1, "nothing is nearer without it");
    render_world(a, &g.world, &eye, 1, -1);
    press_for(&g, 300, 1);
    Camera near;
    game_view_camera(&g, &near);
    CHECK(near.zoom == SPY_ZOOM && g.player.scope == SPY_ZOOM && deed_done(&g, DEED_SPY), "through it all is %d times as near", near.zoom);
    /* what is in the middle of the picture is where it was, as much larger */
    near = eye, near.zoom = SPY_ZOOM;
    render_world(b, &g.world, &near, 1, -1);
    int alike = 0, of = 0;
    for (int y = -14; y < 14; y++)
        for (int x = -20; x < 20; x++) {
            const uint16_t p = a[(SCREEN_H / 2 + y) * SCREEN_W + SCREEN_W / 2 + x], q = b[(SCREEN_H / 2 + y * SPY_ZOOM + SPY_ZOOM / 2) * SCREEN_W + SCREEN_W / 2 + x * SPY_ZOOM + SPY_ZOOM / 2];
            const int d = abs((p >> 11) - (q >> 11)) + abs((p >> 6 & 31) - (q >> 6 & 31)) + abs((p & 31) - (q & 31));
            alike += d < 18, of++;
        }
    CHECK(alike * 10 > of * 8, "and where it was (%d of %d)", alike, of);
    /* you turn as much more slowly */
    Input in = {.place_held = 1, .turn_x = 1};
    int yaw = g.player.yaw;
    for (int k = 0; k < 30; k++)
        game_update(&g, &in, 30);
    const int slow = (g.player.yaw - yaw) & ANGLE_MASK;
    in.place_held = 0;
    run_ms(&g, 300, 1), yaw = g.player.yaw;
    for (int k = 0; k < 30; k++)
        game_update(&g, &in, 30);
    const int fast = (g.player.yaw - yaw) & ANGLE_MASK;
    CHECK(slow > 0 && slow * 4 < fast, "turning is slower through it (%d and %d)", slow, fast);
    game_view_camera(&g, &near);
    CHECK(near.zoom <= 1 && g.player.scope == 1, "and it is put away");
    render_world(a, &g.world, &eye, 1, -1);
    eye.zoom = SPY_ZOOM, render_world(b, &g.world, &eye, 1, -1), eye.zoom = 0;
    render_world(c, &g.world, &eye, 1, -1);
    CHECK(!memcmp(a, c, sizeof a) && memcmp(a, b, sizeof a), "all as it was");
    game_free(&g);
}

static void test_ember_lands(void)
{
    static Game g;
    World *const w = &g.world;
    CHECK(!game_init(&g, 31, MODE_SURVIVAL), "a world");
    const uint32_t seed = w->seed;
    /* all five lands, each a good part of it; in an older world the three there were, where they were */
    int n[EMBER_LANDS] = {0}, old[EMBER_LANDS] = {0}, of = 0, moved = 0;
    for (int x = -600; x < 600; x += 12)
        for (int z = -600; z < 600; z += 12) {
            const int k = worldgen_ember_land(seed, x, z);
            worldgen_set_land(LAND_TRIALS);
            const int was = worldgen_ember_land(seed, x, z);
            worldgen_set_land(LAND_NEW);
            n[k]++, old[was]++, of++, moved += k < EK_BLUE && k != was;
        }
    for (int k = 0; k < EMBER_LANDS; k++)
        CHECK(n[k] * 100 > of * 10 && n[k] * 100 < of * 35, "land %d: %d of %d", k, n[k], of);
    CHECK(!old[EK_BLUE] && !old[EK_BROKEN] && !moved, "older worlds keep theirs (%d moved)", moved);
    /* what stands in them */
    g.difficulty = PEACEFUL;
    world_to_realm(w, REALM_EMBER);
    int done[EMBER_LANDS] = {0}, moss = 0, stems = 0, caps = 0, small = 0, pools = 0, black = 0, open = 0, in_air = 0;
    for (int r = 0; r < 3000 && (done[EK_BLUE] < 3 || done[EK_BROKEN] < 3); r++) {
        const int x = r * 7919 % 1600 - 800, z = r * 10469 % 1600 - 800, k = worldgen_ember_land(seed, x, z);
        int in = k >= EK_BLUE && done[k] < 3;
        for (int q = 0; q < 9 && in; q++)
            in = worldgen_ember_land(seed, x + (q % 3 - 1) * 14, z + (q / 3 - 1) * 14) == k;
        if (!in)
            continue;
        done[k]++;
        world_stream(w, x, z, SLOTS * SLOTS);
        for (int dx = -12; dx <= 12; dx++)
            for (int dz = -12; dz <= 12; dz++) {
                int ceil;
                const int f = worldgen_ember_floor(seed, x + dx, z + dz, &ceil);
                const Block on = world_get(w, x + dx, f - 1, z + dz), at = world_thing(w, x + dx, f, z + dz);
                if (k == EK_BLUE) {
                    moss += on == B_GLOW_MOSS, stems += at == B_GLOWCAP_STALK, small += shape_sprout(at);
                    for (int y = f; y < ceil; y++) {
                        caps += world_get(w, x + dx, y, z + dz) == B_GLOWCAP;
                        in_air += shape_sprout(world_thing(w, x + dx, y, z + dz)) && !block_solid(world_get(w, x + dx, y - 1, z + dz));
                    }
                } else {
                    black += on == B_BASALT || on == B_CINDER, pools += at == B_LAVA || on == B_LAVA;
                    open += world_get(w, x + dx, ceil - 1, z + dz) == B_AIR;
                }
            }
    }
    CHECK(done[EK_BLUE] == 3 && done[EK_BROKEN] == 3, "both are there (%d, %d)", done[EK_BLUE], done[EK_BROKEN]);
    CHECK(moss > 600 && stems > 20 && caps > 200 && small > 100 && !in_air, "the blue forest: moss %d, stems %d, caps %d, small things %d (%d in the air)", moss, stems, caps, small, in_air);
    CHECK(black > 400 && pools > 200 && open > 1000, "the broken rock: black %d, lava %d, open above %d", black, pools, open);
    /* a small fungus and bones */
    static Game h;
    CHECK(!game_init(&h, 5, MODE_SURVIVAL), "a world");
    for (int blue = 0; blue < 2; blue++) {
        foe_yard(&h, blue ? B_GLOW_MOSS : B_EMBER_MOSS, 0);
        memset(h.inv, 0, sizeof h.inv), h.slot = 0, h.inv[0] = (Slot){.item = I_BONES, .count = 60};
        put_at(&h, 0, 0, 3, S_SPROUT + (blue ? SPROUT_BLUE_FUNGUS : SPROUT_EMBER_FUNGUS));
        look_at(&h, 0, 0, 3);
        calm(&h, (Input){0}, 2);
        for (int k = 0; k < 20 && !block_solid(got_at(&h, 0, 0, 3)); k++)
            calm(&h, (Input){.place_held = 1, .ok = 1}, 1), calm(&h, (Input){0}, 1);
        CHECK(got_at(&h, 0, 0, 3) == (blue ? B_GLOWCAP_STALK : B_EMBER_STALK) && got_at(&h, 0, 3, 3) == got_at(&h, 0, 0, 3), "it grows big (%d)", got_at(&h, 0, 0, 3));
        look_at(&h, 0, -1, 2);
        calm(&h, (Input){0}, 2), calm(&h, (Input){.place_held = 1, .ok = 1}, 1);
        int up = 0;
        for (int q = 0; q < 49; q++)
            up += shape_sprout((Block)world_thing(&h.world, FLOOR(h.spawn_x) + q % 7 - 3, 40, FLOOR(h.spawn_z) + q / 7 - 1));
        CHECK(up >= 3, "and the moss puts up small ones (%d)", up);
    }
    game_free(&g), game_free(&h);
}

static void test_ride_wader(void)
{
    static Game g, b;
    static uint8_t buf[400000], again[400000];
    CHECK(!game_init(&g, 31, MODE_SURVIVAL), "a world");
    World *const w = &g.world;
    world_to_realm(w, REALM_EMBER);
    world_stream(w, 0, 0, SLOTS * SLOTS);
    /* a lake of lava with a shore */
    for (int x = -24; x <= 24; x++)
        for (int z = -24; z <= 24; z++)
            for (int y = 5; y < 30; y++)
                world_edit(w, x, y, z, y < 10 ? B_EMBER_ROCK : y > 10 ? B_AIR : x * x < 400 && z > -8 && z < 20 ? B_LAVA : B_EMBER_ROCK);
    g.difficulty = PEACEFUL;
    foes_reset(&g.foes, 1), animals_reset(&g.animals, 1);
    player_place(&g.player, w, FIX_ONE / 2, FIX(11), -FIX(10));
    const int at = animals_put(&g.animals, A_WADER, FIX_ONE / 2, FIX(11), -FIX(8), 0);
    CHECK(at >= 0, "a wader");
    Animal *const a = &g.animals.a[at];
    a->realm = REALM_EMBER;
    memset(g.inv, 0, sizeof g.inv);
    g.inv[0] = (Slot){.item = I_SADDLE, .count = 1}, g.inv[1] = (Slot){.item = I_FUNGUS_ROD, .count = 1}, g.slot = 0;
    const char *say;
    CHECK(!horse_use(&g, at, 0, &say) && horse_use(&g, at, I_SADDLE, &say) && a->saddle && !g.inv[0].count && a->kept, "saddled");
    g.slot = 1;
    CHECK(horse_use(&g, at, I_FUNGUS_ROD, &say) && g.horse.riding == at, "you sit on it");
    g.player.yaw = 0;
    Input on = {.move_z = 1};
    calm(&g, on, 50);                                   /* 2.5 s */
    const fix gone = a->z;
    CHECK(gone > -FIX(1) && a->y == FIX(11) && g.health == HEALTH_MAX && a->hp == 20, "over the lava: at %.1f, %.2f up, health %d and %d", gone / 65536.0, a->y / 65536.0, g.health, a->hp);
    CHECK(deed_done(&g, DEED_WADER), "that is something");
    calm(&g, (Input){.sneak = 1}, 4);
    CHECK(g.horse.riding == at && g.health == HEALTH_MAX, "it doesn't let you down into the lava");
    /* a hurry */
    const fix from = a->z;
    on.place_held = 1, calm(&g, on, 1), on.place_held = 0, calm(&g, on, 30);
    CHECK(a->z - from > FIX(9) && g.inv[1].wear >= 1, "faster for a while: %.1f", (a->z - from) / 65536.0);
    /* saved and loaded on the way */
    const long len = save_write(&g, buf);
    CHECK(len > 0 && len < (long)sizeof buf && !game_load(&b, buf, len) && b.horse.riding >= 0 && b.animals.a[b.horse.riding].saddle && b.animals.a[b.horse.riding].kind == A_WADER, "saved on its back");
    CHECK(save_write(&b, again) == len && !memcmp(buf, again, (size_t)len), "twice the same");
    /* to the far shore, and off */
    for (int k = 0; k < 120 && a->z < FIX(21); k++)
        calm(&g, on, 1);
    calm(&g, (Input){0}, 10);
    CHECK(a->z > FIX(20), "ashore (%.1f)", a->z / 65536.0);
    calm(&g, (Input){.sneak = 1}, 3);
    CHECK(g.horse.riding < 0 && g.health == HEALTH_MAX && !a->ridden, "and off");
    /* without the rod it goes where it likes */
    g.slot = 2;
    calm(&g, (Input){0}, 2);
    a->x = FIX_ONE / 2, a->z = 0, a->y = FIX(11);
    CHECK(horse_use(&g, at, 0, &say) && g.horse.riding == at, "on again");
    g.player.yaw = 0, calm(&g, on, 50);
    CHECK(a->z < FIX(4) && g.health == HEALTH_MAX, "no rod, no way (%.1f)", a->z / 65536.0);
    game_free(&g), game_free(&b);
}

/* A leaf before a gnarl's head hides its head, not all of it. */
static void test_gnarl_shows(void)
{
    static Game g;
    static uint16_t with[SCREEN_W * SCREEN_H], without[SCREEN_W * SCREEN_H];
    CHECK(!game_init(&g, 31, MODE_SURVIVAL), "a world");
    foe_yard(&g, B_GRASS, 0);
    World *const w = &g.world;
    const int x = FLOOR(g.spawn_x), z = FLOOR(g.spawn_z);
    player_place(&g.player, w, FIX(x) + FIX_ONE / 2, FIX(40), FIX(z) + FIX_ONE / 2);
    g.player.yaw = 0, g.player.pitch = 0, g.hud_off = 1;
    const int i = foes_put(&g.foes, F_GNARL, FIX(x) + FIX_ONE / 2, FIX(40), FIX(z + 5) + FIX_ONE / 2, DEG(180));
    CHECK(i >= 0, "a gnarl");
    int shows[3];
    for (int k = 0; k < 3; k++) {                       /* nothing before it; leaves before its head; a wall */
        for (int dx = -2; dx <= 2; dx++)
            for (int y = 40; y < 45; y++)
                world_set(w, x + dx, y, z + 3, k == 2 || (k == 1 && y >= 42) ? B_LEAVES : B_AIR);
        g.foes.f[i].alive = 1, game_draw(&g, with, 2);
        g.foes.f[i].alive = 0, game_draw(&g, without, 2);
        shows[k] = 0;
        for (int q = 0; q < SCREEN_W * SCREEN_H; q++)
            shows[k] += with[q] != without[q];
    }
    CHECK(shows[0] > 1000 && shows[1] > shows[0] / 5 && shows[1] < shows[0] && !shows[2], "it shows %d, under leaves %d, behind a wall %d", shows[0], shows[1], shows[2]);
    game_free(&g);
}
