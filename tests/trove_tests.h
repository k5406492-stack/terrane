#include "../src/trove.h"
/* The tests of 3.1; part of test_engine.c. */

/* A save turned into one of version 14, in place: its new length. (Without what came after: the parts from the eighth on.) */
static long as_14(uint8_t *buf, long len)
{
    const long from = len - parts_14(buf, len);
    long p = from + 4, to = p;
    int n = (int)le32(buf + from), kept = 0;
    while (n--) {
        const long size = 8 + (long)le32(buf + p + 4);
        if (le32(buf + p) < 8)
            memmove(buf + to, buf + p, (size_t)size), to += size, kept++;
        p += size;
    }
    buf[from] = (uint8_t)kept;
    memcpy(buf, "STRATA WORLD 14\n", 16);
    save_sum(buf, to);
    return to;
}

static void test_trove_ground(void)
{
    static Game g, b;
    static uint8_t buf[200000], again[200000];
    const Input none = {0};
    SaveInfo info;
    CHECK(S_END > 1024 && !game_init(&g, 31, MODE_SURVIVAL), "more shapes than ten bits hold");
    World *const w = &g.world;
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z), y = 50;

    /* as many kinds of block as there are, kept and read again; a chunk without the late ones takes no more room than before */
    const long bare = save_size(&g);
    world_edit(w, px, y, pz, S_SENSOR);
    CHECK(save_size(&g) == bare + 11 + 3, "a change of old is as long as it was (%ld)", save_size(&g) - bare);
    int at = 0;
    for (int s = S_TROVE; s < S_END; s++, at++)
        world_edit(w, px + at % 8, y + 1 + at / 64, pz + at / 8 % 8, (Block)s);
    const long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && !save_check(buf, len, &info) && info.version == 15, "saved: %ld bytes", len);
    CHECK(!game_load(&b, buf, len) && save_write(&b, again) == len && !memcmp(buf, again, (size_t)len), "read, and written the same");
    int wrong = 0;
    at = 0;
    for (int s = S_TROVE; s < S_END; s++, at++)
        wrong += world_shape(&b.world, px + at % 8, y + 1 + at / 64, pz + at / 8 % 8) != s;
    CHECK(!wrong && world_shape(&b.world, px, y, pz) == S_SENSOR, "%d of %d blocks are others", wrong, at);
    /* a chunk's first change from behind the last shape, or a place out of it: refused */
    for (int k = 0; k < 2; k++) {
        memcpy(again, buf, (size_t)len);
        long c = SAVE_HEAD;
        while (!(again[c + 10] >> 7))
            c += 11 + 3L * (again[c + 8] | again[c + 9] << 8);
        if (k)
            again[c + 11 + 1] |= 0x40;
        else
            again[c + 11 + 2] = (uint8_t)S_END, again[c + 11 + 3] = (uint8_t)(S_END >> 8);
        save_sum(again, len);
        CHECK(save_check(again, len, &info), "what can't be is refused (%d)", k);
    }
    game_free(&b);
    /* in version 14 no such chunk was written: its mark there is a realm that isn't */
    memcpy(again, buf, (size_t)len);
    memcpy(again, "STRATA WORLD 14\n", 16), save_sum(again, len);
    CHECK(save_check(again, len, &info), "a late block in an early save is refused");
    game_free(&g);

    /* one of version 14 opens as it did */
    CHECK(!game_init(&g, 32, MODE_SURVIVAL), "a world");
    world_edit(w, FLOOR(g.player.x), 50, FLOOR(g.player.z), S_SENSOR);
    fx_add(&g.fx, FX_LEAP, 2, 9000);
    memcpy(g.name, "Old One", 8);
    long old = save_write(&g, again);
    old = as_14(again, old);
    CHECK(!save_check(again, old, &info) && info.version == 14 && !game_load(&b, again, old) && b.fx.level[FX_LEAP] == 2 && !strcmp(b.name, "Old One") && !b.fx.ms[FX_HASTE],
          "version 14");
    uint8_t *named;
    const char name[WORLD_NAME + 1] = "New Name";
    const long n = save_named(again, old, name, &named);
    CHECK(n == old && !save_check(named, n, &info) && info.version == 14 && !strcmp(info.name, "New Name"), "and takes another name");
    free(named);
    game_free(&b);

    /* the three effects: kept, and what they do */
    fx_add(&g.fx, FX_HASTE, 2, 60000), fx_add(&g.fx, FX_TOUGH, 1, 70000), fx_add(&g.fx, FX_BLIGHT, 1, 80000);
    const long l2 = save_write(&g, buf);
    CHECK(l2 == save_size(&g) && !game_load(&b, buf, l2) && b.fx.level[FX_HASTE] == 2 && b.fx.ms[FX_TOUGH] == g.fx.ms[FX_TOUGH] && b.fx.ms[FX_BLIGHT] == g.fx.ms[FX_BLIGHT], "the late effects are kept");
    game_free(&b);
    fx_clear(&g.fx);
    int lost[3] = {0};
    for (int k = 0; k < 3; k++) {                     /* ten blows of three */
        fx_clear(&g.fx), g.tough_rest = 0;
        if (k)
            fx_add(&g.fx, FX_TOUGH, k, 60000);
        for (int i = 0; i < 10; i++)
            g.health = HEALTH_MAX, game_hurt(&g, 3, HURT_FALL), lost[k] += HEALTH_MAX - g.health;
    }
    CHECK(lost[0] == 30 && lost[1] == 24 && lost[2] == 18, "toughness: %d, %d, %d of 30", lost[0], lost[1], lost[2]);
    fx_clear(&g.fx), fx_add(&g.fx, FX_BLIGHT, 1, 10000), g.health = HEALTH_MAX, g.food = 10;
    calm(&g, none, 600);
    CHECK(HEALTH_MAX - g.health >= 4 && HEALTH_MAX - g.health <= 6 && !g.fx.ms[FX_BLIGHT], "ten seconds of blight: %d points", HEALTH_MAX - g.health);
    fx_add(&g.fx, FX_BLIGHT, 1, 10000), g.health = 2;
    calm(&g, none, 600);
    CHECK(g.knocked_out && g.hurt_by == HURT_BLIGHT, "it stops at nothing (health %d)", g.health);
    game_free(&g);
    CHECK(break_ms(S_TRIAL, I_FORGED) < 0 && break_ms(S_VAULT, I_FORGED) < 0 && break_ms(S_VASE, 0) == 50 && break_ms(S_BEACON, 0) > 0, "what breaks");
}

/* ---- part 1: digging, pots, buried villages ---- */

static void brush_hold(Game *g, int ms)
{
    Input in = {0};
    g->place_wait = 0;
    calm(g, in, 1);
    in.place_held = in.ok = 1;
    calm(g, in, 1);
    in.ok = 0;
    calm(g, in, ms / 50);
}

static void test_trove_digging(void)
{
    static Game g, b;
    static uint8_t buf[400000];
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world to dig in");
    World *const w = &g.world;
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4;
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z), y0 = 40, z2 = pz + 2;
    player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz) + FIX_ONE / 2);
    g.player.yaw = 0, g.player.pitch = -DEG(38);
#define TIDY() do { for (int x_ = -3; x_ <= 3; x_++) for (int z_ = 1; z_ < 6; z_++) for (int y_ = 0; y_ < 4; y_++) world_set(w, px + x_, y0 + y_, pz + z_, B_AIR); fixtures_free(&g.fixtures); \
        for (int d_ = 0; d_ < DROPS_MAX; d_++) g.drops.d[d_].alive = 0; } while (0)
    /* the brush: four goes, then what was in it lies there, and plain sand is left */
    for (int gravel = 0; gravel < 2; gravel++) {
        TIDY();
        world_edit(w, px, y0, z2, (Block)(S_LOOSE + gravel * LOOSE_STEPS));
        hold(&g, I_BRUSH, 1);
        const Slot is = trove_find(w->seed, worldgen_find(w->seed, w->realm, px, z2), px, y0, z2);
        brush_hold(&g, LOOSE_MS * 5 / 2);
        const Block mid = world_shape(w, px, y0, z2);
        CHECK(mid == S_LOOSE + gravel * LOOSE_STEPS + 2 && !g.inv[0].wear && !had_of(&g, is.item), "half brushed (%d)", mid - S_LOOSE);
        game_draw(&g, fb, 0);
        brush_hold(&g, LOOSE_MS * 5 / 2);
        CHECK(world_get(w, px, y0, z2) == (gravel ? B_GRAVEL : B_SAND) && g.inv[0].wear == 1 && had_of(&g, is.item) == is.count, "brushed: %d %s", is.count, item_name(is.item));
        /* dug with a spade it is gone */
        TIDY();
        world_edit(w, px, y0, z2, (Block)(S_LOOSE + gravel * LOOSE_STEPS));
        hold(&g, I_UMBRITE_SPADE, 1);
        g.player.pitch = -DEG(40);
        take_down(&g, px, y0, z2);
        int lie = 0;
        for (int i = 0; i < DROPS_MAX; i++)
            lie += g.drops.d[i].alive;
        CHECK(!world_thing(w, px, y0, z2) && !lie, "dug away: nothing of it is left (%d)", lie);
        g.player.pitch = -DEG(38);
    }
    /* what can be found: each place has its own, every sherd is somewhere */
    int got[I_NEW_END - I_TROVE] = {0}, odd = 0;
    for (int where = 0; where < FINDS; where++)
        for (int i = 0; i < 4000; i++) {
            const Slot s = trove_find(7, where, i, 20 + i % 9, i * 7);
            odd += !item_valid(s.item) || !s.count || s.count > item_stack(s.item);
            if (s.item >= I_TROVE && s.item < I_NEW_END)
                got[s.item - I_TROVE]++;
        }
    CHECK(!odd, "%d finds that can't be", odd);
    for (int k = 0; k < SHERDS; k++)
        CHECK(got[I_SHERD + k - I_TROVE] > 50, "%s: %d", item_name(I_SHERD + k), got[I_SHERD + k - I_TROVE]);
    CHECK(got[I_SKULL - I_TROVE] > 200 && got[I_SKULL - I_TROVE] < 900, "skulls: %d of 4000", got[I_SKULL - I_TROVE]);
    /* a pot of two sherds and two bricks: its pictures stay with it, through your hands, the ground and a save */
    Slot grid[GRID_CELLS] = {[1] = {.item = I_SHERD + 2, .count = 1}, [3] = {.item = B_BRICKS, .count = 1}, [5] = {.item = B_BRICKS, .count = 1}, [7] = {.item = I_SHERD + 7, .count = 1}};
    memset(g.inv, 0, sizeof g.inv);
    const int q = grid_match(grid);
    CHECK(q >= 0 && RECIPES[q].item == I_VASE && !grid_make(g.inv, grid), "a pot is made");
    const uint32_t looks = 8u | 3u << 8;
    CHECK(g.inv[0].item == I_VASE && g.inv[0].enchant == looks && !grid[1].count, "with its pictures (%x)", (unsigned)g.inv[0].enchant);
    TIDY();
    g.slot = 0;
    press_ok(&g);
    CHECK(shape_vase(world_shape(w, px, y0, z2)) && !g.inv[0].count && g.fixtures.n == 1 && g.fixtures.all[0].look == looks, "it stands there");
    game_draw(&g, fb, 0);
    hold(&g, I_COAL, 9);
    for (int i = 0; i < 5; i++)
        press_ok(&g);
    CHECK(g.inv[0].count == 4 && g.fixtures.all[0].s[0].count == 5, "five coals in it");
    hold(&g, I_IRON, 1), press_ok(&g);
    CHECK(g.inv[0].count == 1 && g.note, "no iron beside them");
    const long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && !game_load(&b, buf, len) && b.fixtures.n == 1 && b.fixtures.all[0].look == looks && b.fixtures.all[0].s[0].count == 5, "saved");
    game_free(&b);
    hold(&g, 0, 0), g.player.pitch = -DEG(40);
    take_down(&g, px, y0, z2);
    int pots = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        pots += g.drops.d[i].alive && g.drops.d[i].s.item == I_VASE && g.drops.d[i].s.enchant == looks;
    for (int i = 0; i < BAG_SLOTS; i++)
        pots += g.inv[i].count && g.inv[i].item == I_VASE && g.inv[i].enchant == looks;
    CHECK(pots == 1 && had_of(&g, I_COAL) == 5 && !g.fixtures.n, "broken: the pot (%d) and %d coals", pots, had_of(&g, I_COAL));
    /* skulls on the ground and on a wall, a beacon */
    g.player.pitch = -DEG(38);
    TIDY(); put_item(&g, I_SKULL, 1);
    CHECK(shape_skull(world_shape(w, px, y0, z2)) && world_shape(w, px, y0, z2) < S_SKULL + 4, "a skull on the ground");
    TIDY();
    for (int y = 0; y < 4; y++)
        world_set(w, px, y0 + y, pz + 3, B_PLANKS);
    g.player.pitch = 0, put_item(&g, I_SKULL, 1), g.player.pitch = -DEG(38);
    CHECK(shape_skull(world_shape(w, px, y0 + 1, z2)) && world_shape(w, px, y0 + 1, z2) >= S_SKULL + 4, "and on a wall");
    game_draw(&g, fb, 0);
    TIDY(); put_item(&g, I_BEACON, 1);
    CHECK(world_shape(w, px, y0, z2) == S_BEACON, "a beacon");
#undef TIDY
    game_free(&g);
}

/* The land's own: each kind of place has loose sand or gravel a brush can get at, buried villages are under the ground. */
static void test_trove_land(void)
{
    static World w;
    CHECK(!world_alloc(&w), "a world");
    static const uint8_t KINDS[] = {SITE_PYRAMID, SITE_RUINS, SITE_TOWER, SITE_HENGE, SITE_WRECK, SITE_BURIED};
    const uint32_t seed = 20261218;
    worldgen_set_land(LAND_NEW);
    for (int n = 0; n < 6; n++) {
        int seen = 0, loose = 0, least = 999, low = WORLD_H, high = 0, walls = 0, out = 0, wrong = 0, chests = 0;
        for (int i = 0; i < 160 * 160 && seen < 6; i++) {
            int k, x, y, z;
            if (!worldgen_site(seed, i % 160 - 80, i / 160 - 80, &k, &x, &y, &z) || k != KINDS[n])
                continue;
            seen++;
            worldgen_at(&w, seed, x + 7, z + 7);
            int here = 0;
            for (int qx = x - 1; qx < x + 17; qx++)
                for (int qz = z - 1; qz < z + 17; qz++) {
                    for (int qy = 1; qy < WORLD_H; qy++) {
                        const Block b = world_thing(&w, qx, qy, qz);
                        if (shape_loose(b))
                            here++, low = qy < low ? qy : low, high = qy > high ? qy : high, wrong += qy < DEEP_BOTH;
                        chests += b == B_CHEST && qy >= y - 6;
                        if (KINDS[n] == SITE_BURIED && (b == B_BRICKS || b == B_CLAY_TILES || b == B_RED_ROCK || b == B_CREAM_ROCK || b == B_OCHRE_ROCK))
                            walls++, out += qy > y;
                    }
                }
            CHECK(worldgen_find(seed, REALM_SURFACE, x + 2, z + 2) == (n == 0 ? FIND_PYRAMID : n == 4 ? FIND_WRECK : n == 5 ? FIND_BURIED : FIND_RUINS), "its own finds");
            loose += here, least = here < least ? here : least;
        }
        printf("  %s: %d loose in %d, the least %d\n", worldgen_site_name(KINDS[n]), loose, seen, least);
        CHECK(seen == 6 && least >= 1 && !wrong, "%s: %d seen, at least %d loose, %d too low", worldgen_site_name(KINDS[n]), seen, least, wrong);
        if (KINDS[n] == SITE_BURIED)
            CHECK(walls > 400 && out > 5 && out < walls / 4 && !chests && loose > 40, "buried: %d of walls, %d look out, %d chests", walls, out, chests);
        if (KINDS[n] == SITE_PYRAMID)
            CHECK(loose >= 30, "the pyramid's dig");
    }
    /* the land before this one has none of it, and is as it was */
    worldgen_set_land(LAND_TRIALS - 1);
    int any = 0, buried = 0;
    for (int i = 0; i < 160 * 160; i++) {
        int k, x, y, z;
        buried += worldgen_site(seed, i % 160 - 80, i / 160 - 80, &k, &x, &y, &z) && k == SITE_BURIED;
        if (i % 1601 == 0 && worldgen_site(seed, i % 160 - 80, i / 160 - 80, &k, &x, &y, &z)) {
            worldgen_at(&w, seed, x + 7, z + 7);
            for (int q = 0; q < 24 * 24 * WORLD_H; q++)
                any += shape_loose(world_thing(&w, x - 4 + q % 24, q / 576, z - 4 + q / 24 % 24));
        }
    }
    CHECK(!any && !buried, "older worlds keep their land (%d, %d)", any, buried);
    worldgen_set_land(LAND_NEW);
    world_free(&w);
}

/* ---- part 2: the Blight ---- */

/* The shape but for its last skull, number `last` of the row; then that one is put down. */
static void call_it(Game *g, int x, int y, int z, int along, int last)
{
    World *const w = &g->world;
    world_edit(w, x, y, z, B_ASH_SAND);
    for (int i = -1; i <= 1; i++) {
        const int qx = x + (along ? i : 0), qz = z + (along ? 0 : i);
        world_edit(w, qx, y + 1, qz, B_ASH_SAND);
        if (i != last)
            world_edit(w, qx, y + 2, qz, S_SKULL);
    }
    const int lx = x + (along ? last : 0), lz = z + (along ? 0 : last);
    world_edit(w, lx, y + 2, lz, S_SKULL);
    blight_called(g, lx, y + 2, lz);
}

static void run_ms(Game *g, int ms, int keep)
{
    const Input none = {0};
    for (; ms > 0; ms -= 50) {
        if (keep)
            g->health = HEALTH_MAX, g->knocked_out = 0;
        g->food = FOOD_MAX;
        calm(g, none, 1);
    }
}

static void test_blight(void)
{
    static Game g, b;
    static uint8_t buf[700000];
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world for the Blight");
    World *const w = &g.world;
    foe_yard(&g, B_GRASS, 0);
    g.day_ms = DAY_MS / 4, g.difficulty = NORMAL;
    const int px = FLOOR(g.spawn_x), pz = FLOOR(g.spawn_z), y0 = 40;
    player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz - 6) + FIX_ONE / 2);
    for (int k = 0; k < 6; k++) {
        memset(&g.blight, 0, sizeof g.blight);
        call_it(&g, px, y0, pz + 2, k / 3, k % 3 - 1);
        CHECK(g.blight.hp == BLIGHT_HP / 3 && g.blight.grow_ms == BLIGHT_GROWS_MS && !world_thing(w, px, y0, pz + 2) && !world_thing(w, px, y0 + 2, pz + 2), "called (way %d)", k);
    }
    CHECK(deed_done(&g, DEED_CALLED), "that's a deed");
    for (int i = -1; i <= 1; i++) {                          /* (all but a skull) */
        world_edit(w, px - 4, y0 + 1, pz + 2 + i, B_ASH_SAND);
        if (i)
            world_edit(w, px - 4, y0 + 2, pz + 2 + i, S_SKULL + 2);
    }
    world_edit(w, px - 4, y0, pz + 2, B_ASH_SAND);
    CHECK(blight_refused(&g, px - 4, y0 + 2, pz + 2) != 0, "one at a time");
    memset(&g.blight, 0, sizeof g.blight);
    const char *const why = blight_refused(&g, px - 4, y0 + 2, pz + 2);
    CHECK(!why || strstr(why, "village"), "else it may (%s)", why ? why : "");
    g.difficulty = PEACEFUL, world_edit(w, px - 4, y0 + 2, pz + 2, S_SKULL), blight_called(&g, px - 4, y0 + 2, pz + 2);
    CHECK(!g.blight.hp, "not in a peaceful world");
    g.difficulty = NORMAL;
    for (int i = -1; i <= 1; i++)
        world_edit(w, px - 4, y0 + 1, pz + 2 + i, B_AIR), world_edit(w, px - 4, y0 + 2, pz + 2 + i, B_AIR);
    world_edit(w, px - 4, y0, pz + 2, B_AIR);
    /* it grows, and can't be hurt */
    call_it(&g, px, y0, pz + 4, 1, 0);
    g.player.yaw = 0, g.player.pitch = 0;
    run_ms(&g, 5000, 1);
    CHECK(g.blight.hp > 150 && g.blight.hp < 250 && blight_here(&g), "growing: %d", g.blight.hp);
    game_draw(&g, fb, 0);
    const long l1 = save_write(&g, buf);
    CHECK(l1 == save_size(&g) && !game_load(&b, buf, l1) && b.blight.hp == g.blight.hp && b.blight.grow_ms == g.blight.grow_ms && b.blight.x == g.blight.x, "kept as it grows");
    game_free(&b);
    player_place(&g.player, w, g.blight.x, FIX(y0), g.blight.z - FIX(3));
    hold(&g, I_FORGED + 3, 1);
    g.player.yaw = 0, g.player.pitch = DEG(20);
    const Input none = {0};
    Input hits = {0};
    hits.break_held = 1;
    calm(&g, none, 1);
    const int was = g.blight.hp;
    CHECK(g.blight.at, "you aim at it");
    calm(&g, hits, 2);
    CHECK(g.blight.hp >= was, "a blow does nothing yet");
    /* it bursts */
    player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz - 11) + FIX_ONE / 2);
    world_edit(w, px + 2, y0, pz + 4, B_DIRT), world_edit(w, px - 2, y0, pz + 4, B_OBSIDIAN);
    run_ms(&g, 7000, 1);
    CHECK(!g.blight.grow_ms && g.blight.hp >= BLIGHT_HP - 1 && world_get(w, px + 2, y0, pz + 4) != B_DIRT && world_get(w, px - 2, y0, pz + 4) == B_OBSIDIAN, "whole, and it bursts (%d; %d %d)", g.blight.hp, world_get(w, px + 2, y0, pz + 4), world_get(w, px - 2, y0, pz + 4));
    for (int i = 0; i < DROPS_MAX; i++)
        g.drops.d[i].alive = 0;                              /* (that one leaves some) */
    /* it flies over you and shoots */
    int hurt_n = 0, ill = 0, high = 0, n = 0, drew = 0, skulls_ = 0, least = HEALTH_MAX;
    for (int k = 0; k < 800; k++) {
        g.health = HEALTH_MAX, g.knocked_out = 0;
        calm(&g, none, 1);
        hurt_n += g.health < HEALTH_MAX, least = g.health < least ? g.health : least, ill += fx_on(&g.fx, FX_BLIGHT) > 0;
        if (k > 200)
            high += FLOOR(g.blight.y - g.player.y), n++;
        int fly = 0;
        for (int i = 0; i < BLIGHT_SKULLS; i++)
            fly += g.blight.skull[i].ms > 0;
        skulls_ = fly > skulls_ ? fly : skulls_;
        if (fly > 1 && drew < 8)
            g.player.pitch = DEG(30), game_draw(&g, fb, 0), drew++;
    }
    CHECK(hurt_n >= 3 && ill > 100 && skulls_ >= 2 && least >= 4, "it shoots: %d blows, the worst %d points, blight on you %d steps, %d skulls at once", hurt_n, HEALTH_MAX - least, ill, skulls_);
    CHECK(high / n >= 3 && high / n <= 7, "some five blocks over you (%d)", high / n);
    CHECK(g.blight.broke > 3, "its skulls break the ground (%d)", g.blight.broke);
    int lie = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        lie += g.drops.d[i].alive && (g.drops.d[i].s.item == B_DIRT || g.drops.d[i].s.item == B_GRASS);
    const int broke = g.blight.broke;
    /* arrows hurt it, until it is half gone */
    for (int i = 0; i < ARROWS_MAX; i++)
        g.arrows.a[i].ms = 0;
    g.blight.hp = 200;
    g.arrows.a[0] = (Arrow){.x = g.blight.x, .y = g.blight.y + FIX(3), .z = g.blight.z - FIX(2), .vz = FIX(30), .ms = 2000, .points = 9};
    run_ms(&g, 150, 1);
    CHECK(g.blight.hp <= 192, "an arrow: %d of 200", g.blight.hp);
    run_ms(&g, 1100, 1);
    /* down it comes, and runs at you */
    g.blight.hp = BLIGHT_HP / 2 - 20, g.difficulty = HARD;
    foe_yard(&g, B_STONE, 0), g.day_ms = DAY_MS / 4;
    g.blight.x = FIX(px) + FIX_ONE / 2, g.blight.z = FIX(pz + 5), g.blight.y = FIX(y0 + 5);
    int touch = 0;
    for (int k = 0; k < 300; k++) {
        g.health = HEALTH_MAX, g.knocked_out = 0;
        calm(&g, none, 1);
        touch += g.blight.bite_ms == 1300;
    }
    CHECK(g.blight.y - g.player.y < FIX(3) && touch >= 2, "it comes down at you: %d blocks up, %d blows", FLOOR(g.blight.y - g.player.y), touch);
    int knights = 0;
    for (int i = 0; i < FOES_MAX; i++)
        knights += g.foes.f[i].alive && g.foes.f[i].kind == F_KNIGHT;
    CHECK(g.blight.helped && knights >= 1, "and %d knights with it", knights);
    foes_reset(&g.foes, 1);
    const int hp = g.blight.hp;
    g.arrows.a[0] = (Arrow){.x = g.blight.x, .y = g.blight.y + FIX(3), .z = g.blight.z - FIX(2), .vz = FIX(30), .ms = 2000, .points = 50};
    run_ms(&g, 150, 1);
    CHECK(g.blight.hp >= hp, "arrows glance off");
    /* out of the way it waits, and mends nothing */
    const long l2 = save_write(&g, buf);
    CHECK(l2 == save_size(&g) && !game_load(&b, buf, l2) && b.blight.hp == g.blight.hp && b.blight.helped && blight_low(&b.blight), "kept as it fights");
    game_free(&b);
    const fix fx = g.player.x;
    const int there = g.blight.hp;
    g.player.x += FIX(BLIGHT_WAITS + 20), blight_update(&g, 2000), blight_update(&g, 2000);
    CHECK(g.blight.hp == there, "you are far off: it waits");
    g.player.x = fx;
    /* struck, the blocks round it go */
    const int bx = FLOOR(g.blight.x), by = FLOOR(g.blight.y), bz = FLOOR(g.blight.z);
    world_edit(w, bx + 1, by + 1, bz, B_COBBLE), world_edit(w, bx - 1, by + 1, bz, B_OBSIDIAN);
    g.mode = MODE_CREATIVE;                                  /* (it leaves you be, and hangs there) */
    g.arrows.a[0].ms = 0;
    player_place(&g.player, w, g.blight.x, g.blight.y, g.blight.z - FIX(3)), g.player.can_fly = g.player.flying = 1, g.player.yaw = 0, g.player.pitch = DEG(15);
    calm(&g, none, 1);
    CHECK(g.blight.at, "in reach");
    g.mode = MODE_SURVIVAL, g.clock_off = 1, hold(&g, I_FORGED + 3, 1), g.blight.vx = g.blight.vz = 0;
    g.strike_ms = 0;
    calm(&g, hits, 1);
    CHECK(g.blight.hp < there || g.blight.tear_ms, "a sword hurts it");
    calm(&g, none, 30);
    CHECK(!world_get(w, bx + 1, by + 1, bz) && world_get(w, bx - 1, by + 1, bz) == B_OBSIDIAN && g.blight.broke > broke, "and the blocks round it break, but obsidian");
    CHECK(!lie, "nothing is left of what it breaks (%d)", lie);
    /* the end of it */
    g.blight.hp = 1;
    for (int k = 0; k < 40 && !g.blight.dying_ms && g.blight.hp; k++) {
        g.strike_ms = 0;
        g.player.x = g.blight.x, g.player.y = g.blight.y, g.player.z = g.blight.z - FIX(3);
        calm(&g, hits, 1);
    }
    CHECK(g.blight.dying_ms > 0, "the last blow");
    run_ms(&g, 2500, 1);
    CHECK(!g.blight.hp && had_of(&g, I_STAR) == 1 && deed_done(&g, DEED_BLIGHT), "gone, and a star is left (%d)", had_of(&g, I_STAR));
    CHECK(save_write(&g, buf) == save_size(&g), "and a world without it");
    /* not by a village */
    const Village *const v = village_near(g.world.seed, 0, 0, 0);
    if (v) {
        const int vx = v->x0 + 32, vz = v->z0 + 32;
        world_stream(w, vx, vz, SLOTS * SLOTS);
        for (int i = -1; i <= 1; i++) {
            world_edit(w, vx + i, 50, vz, B_ASH_SAND);
            if (i)
                world_edit(w, vx + i, 51, vz, S_SKULL);
        }
        world_edit(w, vx, 49, vz, B_ASH_SAND);
        CHECK(blight_refused(&g, vx, 51, vz) != 0, "not by a village's bell");
    }
    game_free(&g);
}

/* ---- beacons ---- */

static void pyramid(World *w, int x, int y, int z, int steps, Block b)
{
    for (int k = 1; k <= steps; k++)
        for (int a = -k; a <= k; a++)
            for (int c = -k; c <= k; c++)
                world_edit(w, x + a, y - k, z + c, b);
}

static void keys_to(Game *g, int nx, int ny, int ok)
{
    const Input in = {.nav_x = nx, .nav_y = ny, .ok = ok};
    map_keys(g, &in);
}

static void test_beacons(void)
{
    static Game g;
    game_init(&g, 4242, MODE_SURVIVAL);
    World *w = &g.world;
    foe_yard(&g, B_STONE, 0);
    const int y0 = FLOOR(g.player.y), px = FLOOR(g.player.x), pz = FLOOR(g.player.z), x = px + 6, z = pz + 6, y = y0 + 4;
    /* counting its steps */
    CHECK(!beacon_steps(w, x, y, z), "nothing under it: no step");
    for (int n = 1; n <= 4; n++) {
        pyramid(w, x, y, z, n, n & 1 ? B_IRON_BLOCK : B_GOLD_BLOCK);
        CHECK(beacon_steps(w, x, y, z) == n, "%d steps are %d", n, beacon_steps(w, x, y, z));
    }
    world_edit(w, x + 3, y - 3, z - 3, B_STONE);
    CHECK(beacon_steps(w, x, y, z) == 2, "a corner of the third missing: two");
    world_edit(w, x + 3, y - 3, z - 3, B_CRYSTAL_BLOCK);
    /* put there, it lights */
    world_edit(w, x, y, z, S_BEACON);
    beacon_laid(&g, x, y, z);
    CHECK(g.beacons.n == 1, "it is kept");
    beacons_update(&g, 50);
    CHECK(g.beacons.b[0].steps == 4 && deed_done(&g, DEED_BEACON) && deed_done(&g, DEED_PYRAMID), "four steps, and two deeds");
    RBeam beam[4];
    CHECK(beacons_shown(&g, g.player.x, g.player.z, beam, 4) == 1 && beam[0].y == FIX(y + 1), "its light is seen");
    CHECK(!beacons_shown(&g, g.player.x + FIX(170), g.player.z, beam, 4), "but not from 170 blocks");
    fx_clear(&g.fx);
    beacons_update(&g, 500);
    CHECK(!fx_on(&g.fx, FX_SWIFT), "nothing chosen: nothing given");
    /* the screen: quick hands and the stronger one, for an iron */
    memset(g.inv, 0, sizeof g.inv);
    beacon_open(&g, x, y, z);
    CHECK(g.map_open == MAP_BEACON, "its screen opens");
    keys_to(&g, 1, 0, 0), keys_to(&g, 0, 0, 1);
    CHECK(g.beacons.gives == 1 + FX_HASTE, "quick hands");
    keys_to(&g, 0, 1, 0), keys_to(&g, 0, 1, 0), keys_to(&g, 0, 1, 0), keys_to(&g, 1, 0, 0), keys_to(&g, 0, 0, 1);
    CHECK(g.beacons.more == MORE_STRONG, "stronger");
    keys_to(&g, 0, 1, 0), keys_to(&g, 0, 0, 1);
    CHECK(g.map_open == MAP_BEACON && !g.beacons.b[0].gives, "with nothing to pay it stays as it was");
    g.inv[3] = (Slot){.item = I_IRON, .count = 2};
    keys_to(&g, 0, 0, 1);
    CHECK(!g.map_open && g.beacons.b[0].gives == 1 + FX_HASTE && g.beacons.b[0].more == MORE_STRONG && g.inv[3].count == 1, "an iron, and it is done");
    beacons_update(&g, 500);
    CHECK(fx_on(&g.fx, FX_HASTE) == 2, "quick hands, level %d", fx_on(&g.fx, FX_HASTE));
    beacon_open(&g, x, y, z), g.beacons.row = 4, keys_to(&g, 0, 0, 1);
    CHECK(!g.map_open && g.inv[3].count == 1, "the same again costs nothing");
    uint16_t *const fb = calloc(SCREEN_W * SCREEN_H, 2);
    beacon_open(&g, x, y, z);
    const uint32_t k0 = map_key(&g);
    game_draw(&g, fb, 2), keys_to(&g, 0, 1, 0);
    CHECK(map_key(&g) != k0, "the picture of its screen changes with the cursor");
    game_draw(&g, fb, 2), g.map_open = MAP_SHUT;
    /* its reach, and after */
    const fix was = g.player.x;
    g.player.x = FIX(x + 51);
    fx_clear(&g.fx), beacons_update(&g, 500);
    CHECK(!fx_on(&g.fx, FX_HASTE), "not 51 blocks off");
    g.player.x = FIX(x + 50);
    beacons_update(&g, 500);
    CHECK(fx_on(&g.fx, FX_HASTE) && g.fx.ms[FX_HASTE] <= 10000, "at 50, for ten seconds");
    g.player.x = was;
    /* a step lost: what belongs to it goes */
    world_edit(w, x + 4, y - 4, z + 4, B_AIR);
    beacons_update(&g, BEACON_LOOKS_MS), fx_clear(&g.fx), beacons_update(&g, 500);
    CHECK(g.beacons.b[0].steps == 3 && fx_on(&g.fx, FX_HASTE) == 1, "three steps: no longer the stronger");
    world_edit(w, x + 4, y - 4, z + 4, B_IRON_BLOCK);
    /* a roof, glass, a banner */
    world_edit(w, x, y + 9, z, B_STONE), beacons_update(&g, BEACON_LOOKS_MS);
    CHECK(!g.beacons.b[0].steps && !beacons_shown(&g, g.player.x, g.player.z, beam, 4), "a roof puts it out");
    world_edit(w, x, y + 9, z, B_GLASS), beacons_update(&g, BEACON_LOOKS_MS);
    CHECK(g.beacons.b[0].steps == 4 && g.beacons.b[0].gives == 1 + FX_HASTE, "glass doesn't, and it still knows");
    world_edit(w, x + 1, y, z, S_BANNER), world_edit(w, x + 1, y + 1, z, S_BANNER + 4);
    const int flag = fixtures_add(&g.fixtures, w->realm, x + 1, y, z);
    g.fixtures.all[flag].look = 3;
    beacons_update(&g, BEACON_LOOKS_MS);
    CHECK(g.beacons.b[0].colour == 3, "a blue banner: a blue light (%d)", g.beacons.b[0].colour);
    /* saved */
    uint8_t *buf = malloc((size_t)save_size(&g));
    const long len = save_write(&g, buf);
    Game *h = calloc(1, sizeof *h);
    CHECK(len > 0 && !game_load(h, buf, len) && h->beacons.n == 1 && !memcmp(&h->beacons.b[0], &g.beacons.b[0], sizeof(Beacon)), "saved as it is");
    game_free(h), free(h), free(buf);
    /* seen in the picture: it changes the sky over it */
    g.day_ms = DAY_MS / 4;
    uint16_t *const without = malloc(SCREEN_W * SCREEN_H * 2);
    Camera cam = {.x = FIX(x) + FIX_ONE / 2, .y = FIX(y + 3), .z = FIX(z - 14), .yaw = 0, .pitch = DEG(12)};
    render_set_day(RENDER_LIGHTS - 1, 0, 0), render_set_beams(beam, 0), render_set_far(0);
    render_world(without, w, &cam, 1, -1);
    beacons_shown(&g, cam.x, cam.z, beam, 4), render_set_beams(beam, 1);
    render_world(fb, w, &cam, 1, -1);
    int changed = 0, aside = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        if (fb[i] != without[i])
            changed++, aside += abs(i % SCREEN_W - SCREEN_W / 2) > 12;
    CHECK(changed > 600 && !aside, "a beam in the middle: %d dots, %d elsewhere", changed, aside);
    /* a wall before it hides it */
    for (int a = -12; a <= 12; a++)
        for (int q = 0; q < WORLD_H - 1 - y0; q++)
            world_edit(w, x + a, y0 + q, z - 8, B_STONE);
    render_set_beams(beam, 0), render_world(without, w, &cam, 1, -1);
    render_set_beams(beam, 1), render_world(fb, w, &cam, 1, -1);
    changed = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        changed += fb[i] != without[i] && i / SCREEN_W > 60;
    CHECK(!changed, "hidden by a wall (%d)", changed);
    render_set_beams(0, 0);
    /* broken */
    world_edit(w, x, y, z, B_AIR), home_lost(&g, S_BEACON, x, y, z, 1);
    CHECK(!g.beacons.n, "gone with its block");
    for (int i = 0; i < BEACONS_MOST + 3; i++)
        beacon_laid(&g, x + i, y, z);
    CHECK(g.beacons.n == BEACONS_MOST, "no more than %d", BEACONS_MOST);
    free(fb), free(without);
    game_free(&g);
}

/* ---- part 4: the trial chambers ---- */

static int walkable(const World *w, int x, int y, int z)
{
    const Block a = world_get(w, x, y, z), b = world_get(w, x, y + 1, z);
    return !block_solid(a) && !block_solid(b) && world_loaded(w, x, z);
}

/* how many of the cages and vaults one comes to on foot from the far end of its way in, up a block and down three, or by a ladder */
static int trial_reach(const World *w, const Chambers *t, int *of)
{
    enum { R = 52, H = 24 };
    static uint8_t been[2 * R][2 * R][H];
    static int32_t queue[4 * R * R * H];
    memset(been, 0, sizeof been);
    int n = 0, x, y, z, got = 0;
    const int ex = t->x + (t->turn == 1 ? -25 : t->turn == 3 ? 25 : 0), ez = t->z + (t->turn == 0 ? 25 : t->turn == 2 ? -25 : 0), y0 = t->y - 6;
#define AT(X, Y, Z) been[(X) - t->x + R][(Z) - t->z + R][(Y) - y0]
#define ON(X, Y, Z) do { AT(X, Y, Z) = 1; queue[n++] = ((X) - t->x + R) << 16 | ((Z) - t->z + R) << 8 | ((Y) - y0); } while (0)
    ON(ex, t->y, ez);
    for (int i = 0; i < n; i++) {
        x = (queue[i] >> 16) + t->x - R, z = (queue[i] >> 8 & 255) + t->z - R, y = (queue[i] & 255) + y0;
        for (int k = 0; k < 4; k++) {
            static const int8_t TO[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            const int qx = x + TO[k][0], qz = z + TO[k][1];
            if (abs(qx - t->x) >= R - 1 || abs(qz - t->z) >= R - 1)
                continue;
            for (int up = 1; up >= -3; up--) {
                if (y + up <= y0 || y + up >= y0 + H - 2 || !walkable(w, qx, y + up, qz))
                    continue;
                const Block under = world_get(w, qx, y + up - 1, qz);
                if (!block_solid(under) && !shape_ladder(world_get(w, qx, y + up, qz)) && !block_liquid(under))
                    continue;
                if (!AT(qx, y + up, qz))
                    ON(qx, y + up, qz);
                break;
            }
        }
        if (shape_ladder(world_get(w, x, y, z)) && y + 1 < y0 + H - 2 && !block_solid(world_get(w, x, y + 1, z)) && !AT(x, y + 1, z))
            ON(x, y + 1, z);
    }
    *of = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0, is; (is = pass ? worldgen_trial_vault(t, i, &x, &y, &z) : worldgen_trial_cage(w->seed, t, i, &x, &y, &z)) >= 0; i++) {
            if (!is)
                continue;
            ++*of;
            int near = 0;
            for (int dx = -2; dx <= 2; dx++)
                for (int dz = -2; dz <= 2; dz++)
                    for (int dy = -2; dy <= 1; dy++)
                        near |= AT(x + dx, y + dy, z + dz);
            got += near;
        }
#undef AT
#undef ON
    return got;
}

static void test_trials_land(void)
{
    static World w;
    CHECK(!world_alloc(&w), "a world");
    worldgen_set_land(LAND_NEW);
    world_to_realm(&w, REALM_DEEPS);
    int found = 0, tried = 0, kinds = 0;
    for (int s = 0; s < 200; s++) {
        const uint32_t seed = 7919u * (uint32_t)s + 11;
        Chambers t, u;
        tried++;
        if (!worldgen_trials(seed, 256, 256, 256, &t))
            continue;
        found++;
        int rooms = 0, X, Y, Z;
        for (int i = 0; i < TRIAL_ROOMS; i++)
            rooms += t.rooms >> i & 1;
        CHECK(rooms >= 4 && rooms <= 6 && (t.rooms & 7) == 7, "%u: %d rooms", seed, rooms);
        CHECK(t.y >= 8 && t.y + 12 < DEEP_UP, "%u: at %d", seed, t.y);
        for (int n = 0; worldgen_stronghold(seed, n, &X, &Y, &Z); n++)
            CHECK(abs(X - t.x) > 60 || abs(Z - t.z) > 60, "%u: clear of a stronghold", seed);
        for (int dx = -48; dx <= 48; dx += 8)
            for (int dz = -48; dz <= 48; dz += 8)
                CHECK(worldgen_under_place(seed, t.x + dx, t.y - DEEP_UP + 2, t.z + dz) != LOOT_CITY, "%u: clear of the city", seed);
        CHECK(worldgen_under_place(seed, t.x, t.y - DEEP_UP + 1, t.z) == LOOT_TRIALS, "its chests");
        CHECK(worldgen_trials(seed, t.x + 10, t.z - 10, 12, &u) && u.x == t.x && u.y == t.y, "found again from beside it");
        for (int i = 0; i < TRIAL_ROOMS; i++)
            kinds |= 1 << worldgen_trial_kind(seed, &t, i);
        if (s >= 40)
            continue;
        worldgen_at(&w, seed, t.x, t.z);
        int of, x, y, z;
        const int got = trial_reach(&w, &t, &of);
        CHECK(got == of && of >= 7, "%u: %d of %d reached on foot (turn %d, rooms %x)", seed, got, of, t.turn, t.rooms);
        for (int i = 0, is; (is = worldgen_trial_cage(seed, &t, i, &x, &y, &z)) >= 0; i++)
            CHECK(!is || world_get(&w, x, y, z) == S_TRIAL, "%u: cage %d stands there", seed, i);
        for (int i = 0, is; (is = worldgen_trial_vault(&t, i, &x, &y, &z)) >= 0; i++)
            CHECK(!is || world_get(&w, x, y, z) == S_VAULT, "%u: vault %d stands there", seed, i);
        int ladders = 0, hung = 0;
        for (int dx = -9; dx <= 9; dx++)
            for (int dz = -9; dz <= 9; dz++) {
                const Block b = world_get(&w, t.x + dx, t.y + 1, t.z + dz);
                if (!shape_ladder(b))
                    continue;
                static const int8_t TO[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                ladders++, hung += block_solid(world_get(&w, t.x + dx + TO[b - S_LADDER][0], t.y + 1, t.z + dz + TO[b - S_LADDER][1]));
            }
        CHECK(ladders == 2 && hung == 2, "%u: %d ladders, %d on a wall", seed, ladders, hung);
    }
    printf("  trial chambers near %d of %d starts\n", found, tried);
    CHECK(found > tried * 9 / 10 && kinds == 127, "%d of %d; kinds %x", found, tried, kinds);
    Chambers t;
    worldgen_set_land(LAND_TRIALS - 1);
    CHECK(!worldgen_trials(11, 256, 256, 256, &t), "older worlds have none");
    worldgen_set_land(LAND_NEW);
    world_free(&w);
}

static int trial_up(const Game *g)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        n += g->foes.f[i].alive && !g->foes.f[i].dying_ms && g->foes.f[i].band == TRIAL_BAND;
    return n;
}

static int dropped(const Game *g, int item)
{
    int n = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        n += g->drops.d[i].alive && g->drops.d[i].s.item == item ? g->drops.d[i].s.count : 0;
    return n;
}

static void test_trials(void)
{
    static Game g, b;
    static uint8_t buf[700000];
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world");
    World *const w = &g.world;
    Chambers t;
    CHECK(worldgen_trials(w->seed, 256, 256, 256, &t), "chambers");
    int x, y, z, slain_all = 0, keys = 0;
    CHECK(worldgen_trial_cage(w->seed, &t, 0, &x, &y, &z) == 1, "the first room's cage");
    stand_in(&g, REALM_DEEPS, x + 2, y, z + 2);
    foes_reset(&g.foes, 5), g.difficulty = NORMAL;
    run_ms(&g, 1000, 1);
    CHECK(g.trials.run.on && world_get(w, x, y, z) == S_TRIAL + 1, "it wakes");
    int most = 0;
    for (int k = 0; k < 400 && world_get(w, x, y, z) == S_TRIAL + 1; k++) {
        run_ms(&g, 200, 1);
        const int up = trial_up(&g);
        most = up > most ? up : most;
        for (int i = 0; i < FOES_MAX && k % 16 == 15; i++)
            if (g.foes.f[i].alive && g.foes.f[i].band == TRIAL_BAND && !g.foes.f[i].dying_ms) {
                game_strike_foe(&g, i, 250, g.player.x, g.player.z), slain_all++;
                break;
            }
    }
    CHECK(most == 2, "two at a time: %d", most);
    CHECK(slain_all == TRIAL_MONSTERS, "six in all: %d", slain_all);
    CHECK(world_get(w, x, y, z) == S_TRIAL + 2 && g.trials.n == 1 && !g.trials.run.on, "then it rests");
    const long len = save_write(&g, buf);
    CHECK(len == save_size(&g) && !game_load(&b, buf, len) && b.trials.n == 1 && b.trials.rest[0].x == x && b.trials.rest[0].y == y && b.trials.rest[0].z == z &&
              b.trials.rest[0].ms == g.trials.rest[0].ms, "its rest is kept");
    game_free(&b);
    run_ms(&g, 3000, 1);
    CHECK(world_get(w, x, y, z) == S_TRIAL + 2, "and goes on");
    g.trials.rest[0].ms = 100;
    run_ms(&g, 1000, 1);
    CHECK(!g.trials.n && g.trials.run.on, "half an hour later it is there again");
    run_ms(&g, 4000, 1);
    CHECK(trial_up(&g) > 0, "with monsters");
    g.player.x += FIX(45);
    world_stream(w, FLOOR(g.player.x), FLOOR(g.player.z), 64);
    trials_update(&g, 16);
    CHECK(!g.trials.run.on && !trial_up(&g) && world_get(w, x, y, z) == S_TRIAL, "you go: it sleeps");
    /* what it pays, over many */
    stand_in(&g, REALM_DEEPS, x + 2, y, z + 2);
    for (int n = 0; n < 40; n++) {
        foes_reset(&g.foes, (uint32_t)n + 9), drops_reset(&g.drops, (uint32_t)n + 1);
        world_edit(w, x, y, z, S_TRIAL + 1);
        g.trials.n = 0, g.trials.run.on = 1, g.trials.run.x = x, g.trials.run.y = y, g.trials.run.z = z, g.trials.run.left = 0, g.trials.run.pays = 0, g.trials.run.ms = 0;
        g.trials.run.who[0] = g.trials.run.who[1] = -1;
        for (int k = 0; k < 80; k++)
            trials_update(&g, 50);
        CHECK(g.trials.n == 1, "paid");
        keys += dropped(&g, I_KEY);
    }
    CHECK(keys > 10 && keys < 30, "a key every other time: %d of 40", keys);
    /* peaceful: none */
    g.difficulty = PEACEFUL, g.trials.n = 0, world_edit(w, x, y, z, S_TRIAL);
    run_ms(&g, 2000, 1);
    CHECK(!g.trials.run.on, "none in a peaceful world");
    /* a vault */
    CHECK(worldgen_trial_vault(&t, 0, &x, &y, &z) == 1, "a vault");
    stand_in(&g, REALM_DEEPS, x + 1, y, z - 1);
    drops_reset(&g.drops, 3);
    g.target = (Pick){.hit = 1, .x = x, .y = y, .z = z};
    hold(&g, I_STICK, 1);
    CHECK(trials_use(&g, S_VAULT, 1) && world_get(w, x, y, z) == S_VAULT && strstr(trials_hint(&g, S_VAULT), "key"), "it wants a key");
    hold(&g, I_KEY, 2);
    CHECK(trials_use(&g, S_VAULT, 1) && world_get(w, x, y, z) == S_VAULT + 1 && g.inv[0].count == 1 && deed_done(&g, DEED_VAULT), "it opens, for one key");
    int things = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        things += g.drops.d[i].alive;
    CHECK(things >= 1, "%d things", things);
    g.target = (Pick){.hit = 1, .x = x, .y = y, .z = z};
    trials_use(&g, S_VAULT + 1, 1);
    CHECK(g.inv[0].count == 1, "not twice");
    for (int k = 0; k < 40; k++)
        trials_update(&g, 50);
    CHECK(world_get(w, x, y, z) == S_VAULT + 2, "done with");
    trials_use(&g, S_VAULT + 2, 1);
    CHECK(g.inv[0].count == 1 && world_get(w, x, y, z) == S_VAULT + 2, "for ever");
    world_edit(w, x, y, z, S_VAULT + 1), g.trials.look_ms = 0;
    trials_update(&g, 16);
    CHECK(world_get(w, x, y, z) == S_VAULT + 2, "nor after the world was left as it opened");
    /* the mace now and then, and always something */
    int cores = 0, none = 0;
    for (int n = 0; n < 400; n++) {
        Slot s[CHEST_SLOTS];
        int q = 0;
        chest_loot(77, LOOT_KEYED, n * 7, 20, n, s);
        for (int i = 0; i < CHEST_SLOTS; i++)
            q += s[i].count > 0, cores += s[i].item == I_CORE;
        none += !q;
    }
    printf("  of 400 vaults %d held a heavy core, %d nothing\n", cores, none);
    CHECK(cores > 12 && cores < 80, "a core in %d of 400", cores);
    /* the traps in its passages */
    int traps = 0, full = 0;
    for (int dx = -14; dx <= 14; dx++)
        for (int dz = -14; dz <= 14; dz++)
            if (shape_dispenser(world_get(w, t.x + dx, t.y, t.z + dz))) {
                traps++;
                const int i = trials_trap(&g, t.x + dx, t.y, t.z + dz);
                full += i >= 0 && g.chests.all[i].s[0].item == I_ARROW;
            }
    CHECK(traps == 3 && full == 3, "%d traps, %d loaded", traps, full);
    game_free(&g);
}

static void test_gusts(void)
{
    static Game g;
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world");
    World *const w = &g.world;
    foe_yard(&g, B_STONE, 0);
    const int px = FLOOR(g.player.x), pz = FLOOR(g.player.z), y0 = FLOOR(g.player.y);
    for (int dx = -12; dx <= 12; dx++)
        for (int dz = -12; dz <= 12; dz++)
            world_set(w, px + dx, y0 - 1, pz + dz, B_STONE);
    g.day_ms = DAY_MS / 4, g.difficulty = NORMAL, g.safe_ms = 600000;
    /* thrown at your feet it lifts you, and that fall does nothing */
    run_ms(&g, 200, 1);
    hold(&g, I_CHARGE, 4);
    g.player.pitch = -DEG(85), g.player.yaw = 0;
    fix top = g.player.y;
    trials_throw(&g);
    CHECK(g.inv[0].count == 3, "one used");
    g.health = HEALTH_MAX;
    for (int k = 0; k < 80; k++) {
        run_ms(&g, 50, 0);
        top = g.player.y > top ? g.player.y : top;
    }
    printf("  a wind charge lifts you %d.%d blocks\n", FLOOR(top - FIX(y0)), FLOOR((top - FIX(y0)) % FIX_ONE * 10));
    CHECK(top - FIX(y0) > FIX(4) && top - FIX(y0) < FIX(11) && g.player.on_ground, "up and down again");
    CHECK(g.health == HEALTH_MAX, "unhurt (%d)", g.health);
    g.player.y = FIX(y0 + 12), g.player.on_ground = 0, g.player.fall_top = g.player.y, g.player.vy = 0;
    run_ms(&g, 3000, 0);
    CHECK(g.health < HEALTH_MAX, "a fall of its own still hurts (%d)", g.health);
    g.health = HEALTH_MAX;
    /* a lever and a monster */
    world_edit(w, px + 4, y0 - 1, pz, B_STONE), world_edit(w, px + 4, y0, pz, S_LEVER);
    const Block was = world_get(w, px + 4, y0, pz);
    const int f = foes_put(&g.foes, F_ZOMBIE, FIX(px + 5) + FIX_ONE / 2, FIX(y0), FIX(pz + 1), 0);
    trials_gust(&g, FIX(px + 4) + FIX_ONE / 2, FIX(y0) + FIX_ONE / 2, FIX(pz) + FIX_ONE / 2, 1);
    CHECK(world_get(w, px + 4, y0, pz) != was, "it throws a lever");
    CHECK(g.foes.f[f].vy > FIX(4), "and a monster");
    foes_reset(&g.foes, 3);
    /* the mace: the further the fall, the harder; and then you don't land hard */
    hold(&g, I_MACE, 1);
    g.player.on_ground = 0, g.player.vy = -FIX(5);
    int last = -1;
    for (int n = 0; n < 20; n++) {
        g.player.fall_top = g.player.y + FIX(n);
        const int more = trials_mace(&g);
        CHECK(more >= last, "no less from higher");
        last = more;
    }
    CHECK(last == 9 + 10 + 11, "from 19 blocks: %d more", last);
    g.player.fall_top = g.player.y + FIX(12);
    trials_landed(&g);
    CHECK(g.player.fall_top == g.player.y && g.player.vy > 0 && deed_done(&g, DEED_MACE) && !trials_mace(&g), "the fall is over");
    g.player.on_ground = 1;
    CHECK(!trials_mace(&g), "standing: nothing more");
    hold(&g, I_IRON, 1);
    /* the gale: never still, sends arrows back, throws wind */
    player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz - 8) + FIX_ONE / 2);
    g.player.yaw = 0, g.player.pitch = 0;
    const int q = foes_put(&g.foes, F_GALE, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz + 2) + FIX_ONE / 2, DEG(180));
    CHECK(q >= 0, "a gale");
    const int hp = g.foes.f[q].hp;
    g.foes.f[q].band = TRIAL_BAND, g.foes.f[q].blink_ms = 2000;
    arrows_shoot(&g.arrows, g.player.x, g.player.y + P_EYE, g.player.z + FIX_ONE, 0, DEG(2), 256, 9, 0);
    int back = 0, balls = 0, leaps = 0, lifted = 0;
    for (int k = 0; k < 20; k++) {
        run_ms(&g, 50, 1);
        for (int i = 0; i < SHOTS_MAX; i++)
            back |= g.foes.s[i].ms && g.foes.s[i].kind == F_SKELETON;
    }
    CHECK(back && g.foes.f[q].hp == hp, "the arrow comes back (%d of %d)", g.foes.f[q].hp, hp);
    for (int k = 0; k < 500; k++) {
        run_ms(&g, 50, 1);
        for (int i = 0; i < SHOTS_MAX; i++)
            balls += g.foes.s[i].ms && g.foes.s[i].kind == F_GALE;
        leaps += g.foes.f[q].air, lifted |= g.player.y > FIX(y0) + FIX_ONE;
        if (k % 100 == 99)
            player_place(&g.player, w, FIX(px) + FIX_ONE / 2, FIX(y0), FIX(pz - 8) + FIX_ONE / 2);
    }
    CHECK(balls > 10 && leaps > 30 && lifted, "balls %d, in the air %d, you thrown %d", balls, leaps, lifted);
    CHECK(g.foes.f[q].alive, "it is still there");
    game_draw(&g, fb, 1);
    drops_reset(&g.drops, 1);
    game_strike_foe(&g, q, 250, g.player.x, g.player.z);
    run_ms(&g, 2000, 1);
    CHECK(dropped(&g, I_GALE_ROD) > 0, "and leaves a rod");
    game_free(&g);
}

/* ---- part 5: the mansion ---- */

static void test_mansion_land(void)
{
    static World w;
    enum { R = 64 };
    static uint8_t been[R][R][32];
    static int32_t queue[R * R * 32];
    CHECK(!world_alloc(&w), "a world");
    worldgen_set_land(LAND_NEW);
    int found = 0, built = 0, tried = 0, all_kinds = 0;
    for (int s = 0; s < 48; s++) {
        const uint32_t seed = 6007u * (uint32_t)s + 5;
        int tx, tz, x, y, z, what;
        Mansion m;
        tried++;
        if (!worldgen_mansion_near(seed, 0, 0, &tx, &tz))
            continue;
        found++;
        CHECK(worldgen_mansion(seed, tx, tz, 0, &m) && worldgen_mansion(seed, tx - 40, tz, 20, &m) && !worldgen_mansion(seed, tx + 60, tz, 20, &m), "%u: found from beside it", seed);
        int kind, sx, sy, sz;
        CHECK(worldgen_site(seed, tx >> 6, tz >> 6, &kind, &sx, &sy, &sz) && kind == SITE_MANSION && sx == m.x && sz == m.z && !village_at(seed, tx, tz), "%u: a building of its area", seed);
        CHECK(worldgen_loot(seed, REALM_SURFACE, tx, m.y + 1, tz) == LOOT_MANSION, "%u: its chests", seed);
        if (built >= 14)
            continue;
        built++;
        worldgen_at(&w, seed, tx, tz);
        /* on foot from before its door: to every mark, and how many cells of each floor; up a block (and a half), down three */
        memset(been, 0, sizeof been);
        int n = 0, got = 0, marks = 0, floor[4] = {0}, chests = 0, near_chest = 0, glass = 0, bad = 0;
        mansion_spot(&m, 23, 1, &x, &z);
        y = world_ground(&w, x, z) + 1;
        const int x0 = m.x - 8, z0 = m.z - 12, y0 = m.y - 5;
#define ON(X, Y, Z) do { been[(X) - x0][(Z) - z0][(Y) - y0] = 1, queue[n++] = ((X) - x0) << 16 | ((Z) - z0) << 8 | ((Y) - y0); } while (0)
        CHECK(abs(y - m.y) <= 3, "%u: the yard %d, the floor %d", seed, y, m.y);
        ON(x, y, z);
        for (int i = 0; i < n; i++) {
            x = (queue[i] >> 16) + x0, z = (queue[i] >> 8 & 255) + z0, y = (queue[i] & 255) + y0;
            if (y > m.y && x > m.x && x < m.x + 47 && z > m.z && z < m.z + 39)
                floor[(y - m.y - 1) / 6]++;
            for (int k = 0; k < 4; k++) {
                static const int8_t TO[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                const int qx = x + TO[k][0], qz = z + TO[k][1];
                if (qx < m.x || qx >= m.x + 48 || qz < m.z || qz >= m.z + 40)
                    continue;
                for (int up = 1; up >= -3; up--) {
                    if (y + up < y0 + 1 || y + up > y0 + 28)
                        continue;
                    /* (a stair is a cell one walks through, half a block up) */
                    const Block at = world_get(&w, qx, y + up, qz), head = world_get(&w, qx, y + up + 1, qz), under = world_get(&w, qx, y + up - 1, qz);
                    if ((block_solid(at) && !shape_stairs(at)) || block_solid(head) || (shape_stairs(at) && block_solid(world_get(&w, qx, y + up + 2, qz))) || (!block_solid(under) && !shape_stairs(at)) || shape_tall(under))
                        continue;
                    if (!been[qx - x0][qz - z0][y + up - y0])
                        ON(qx, y + up, qz);
                    break;
                }
            }
        }
#undef ON
        for (int k = 0; worldgen_mansion_keeper(seed, &m, k, &x, &y, &z, &what); k++) {
            marks++;
            CHECK(world_get(&w, x, y, z) == B_SLATE_TILES && !block_solid(world_get(&w, x, y + 1, z)) && !block_solid(world_get(&w, x, y + 2, z)), "%u: mark %d", seed, k);
            got += been[x - x0][z - z0][y + 1 - y0];
            all_kinds |= 1 << what;
        }
        for (int qx = m.x; qx < m.x + 48; qx++)
            for (int qz = m.z; qz < m.z + 40; qz++)
                for (int qy = m.y; qy < m.y + 24; qy++) {
                    const Block b = world_get(&w, qx, qy, qz);
                    glass += b == S_PANE;
                    bad += (b == B_WATER || b == B_LAVA) && !block_solid(world_get(&w, qx, qy - 1, qz)) && !block_liquid(world_get(&w, qx, qy - 1, qz));
                    if (b != B_CHEST)
                        continue;
                    chests++;
                    for (int k = 0; k < 27; k++) {
                        const int cx = qx + k % 3 - 1, cz = qz + k / 3 % 3 - 1, cy = qy + k / 9 - 1;
                        if ((cx == qx || cz == qz) && cx >= m.x && cx < m.x + 48 && cz >= m.z && cz < m.z + 40 && been[cx - x0][cz - z0][cy - y0]) {
                            near_chest++;
                            break;
                        }
                    }
                }
        CHECK(got == marks - 1 && marks == 12, "%u: %d of %d marks reached (all but the guard's)", seed, got, marks);
        CHECK(floor[0] > 500 && floor[1] > 500 && floor[2] > 500, "%u: cells %d %d %d", seed, floor[0], floor[1], floor[2]);
        CHECK(chests >= 10 && chests - near_chest >= 4 && chests - near_chest <= 6 /* (now and then one behind bales) */, "%u: %d chests, %d to be had", seed, chests, near_chest);
        CHECK(glass > 100 && !bad, "%u: %d windows, %d dripping", seed, glass, bad);
        if (s == 0)
            printf("  a mansion: %d chests, %d + %d + %d cells to walk\n", chests, floor[0], floor[1], floor[2]);
    }
    printf("  mansions near %d of %d starts\n", found, tried);
    CHECK(found > tried * 2 / 3 && all_kinds == 7, "%d of %d", found, tried);
    worldgen_set_land(LAND_TRIALS - 1);
    int tx, tz;
    Mansion m;
    CHECK(!worldgen_mansion_near(5, 0, 0, &tx, &tz) && !worldgen_mansion(5, 0, 0, 32, &m), "older worlds have none");
    worldgen_set_land(LAND_NEW);
    world_free(&w);
}

static int about(const Game *g, int kind)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        n += g->foes.f[i].alive && !g->foes.f[i].dying_ms && g->foes.f[i].band == MANSION_BAND && (kind < 0 || g->foes.f[i].kind == kind);
    return n;
}

static void test_mansion(void)
{
    static Game g;
    CHECK(!game_init(&g, 4242, MODE_SURVIVAL), "a world");
    World *const w = &g.world;
    int tx, tz, x, y, z, what, slain = 0, most = 0, guard = -1;
    Mansion m;
    hold(&g, I_MANSION_MAP, 1);
    CHECK(hunt_use(&g, I_MANSION_MAP) && g.map_open == MAP_MANSION, "the map shows it");
    tx = g.cross_x, tz = g.cross_z;
    CHECK(worldgen_mansion(w->seed, tx, tz, 0, &m), "where it says");
    game_draw(&g, fb, 1);
    g.map_open = MAP_SHUT;
    g.difficulty = NORMAL, g.day_ms = DAY_MS / 4;
    for (int i = 0; worldgen_mansion_keeper(w->seed, &m, i, &x, &y, &z, &what); i++)
        if (what == KEEPS_GUARD)
            guard = i;
    for (int turn = 0; turn < 90; turn++) {              /* from mark to mark, striking down who comes */
        worldgen_mansion_keeper(w->seed, &m, turn * 5 % 11, &x, &y, &z, &what);
        stand_in(&g, REALM_SURFACE, x + 3, y + 1, z);
        g.manor.ms = 0;
        mansion_update(&g, 16);
        const int n = about(&g, -1);
        most = n > most ? n : most;
        for (int i = 0; i < FOES_MAX; i++)
            if (g.foes.f[i].alive && g.foes.f[i].band == MANSION_BAND && !g.foes.f[i].dying_ms) {
                g.foes.f[i].x += FIX(2);                 /* (it has walked) */
                game_strike_foe(&g, i, 250, g.player.x, g.player.z), slain++;
                break;
            }
        for (int i = 0; i < FOES_MAX; i++)
            if (g.foes.f[i].dying_ms)
                g.foes.f[i].alive = 0;
    }
    CHECK(most > 2 && most <= MANSION_MOST, "%d at once", most);
    CHECK(slain == 11 && !about(&g, -1), "eleven live there, and no more come: %d", slain);
    CHECK(deed_done(&g, DEED_MANSION), "a deed");
    worldgen_mansion_keeper(w->seed, &m, guard, &x, &y, &z, &what);
    int guards = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        guards += g.animals.a[i].alive && g.animals.a[i].kind == A_GUARD;
    stand_in(&g, REALM_SURFACE, x + 3, y + 1, z);
    for (int k = 0; k < 3; k++)
        g.manor.ms = 0, mansion_update(&g, 16);
    int after = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        after += g.animals.a[i].alive && g.animals.a[i].kind == A_GUARD;
    CHECK(after == 1 && guards <= 1 && world_get(w, x, y, z) == B_COBBLE, "one guard in the prison, once: %d", after);
    /* one of them out of sight comes back to its mark */
    for (int k = 0; k < 11; k++) {
        worldgen_mansion_keeper(w->seed, &m, k, &x, &y, &z, &what);
        world_edit(w, x, y, z, B_SLATE_TILES);
    }
    stand_in(&g, REALM_SURFACE, tx, m.y + 1, tz + 1);
    g.manor.ms = 0, mansion_update(&g, 16);
    CHECK(about(&g, -1) > 0, "they are there");
    stand_in(&g, REALM_SURFACE, tx + 80, m.y + 1, tz);
    g.manor.ms = 0, mansion_update(&g, 16);
    CHECK(!about(&g, -1), "you go: so do they");
    stand_in(&g, REALM_SURFACE, tx, m.y + 1, tz + 1);
    g.manor.ms = 0, mansion_update(&g, 16);
    CHECK(about(&g, -1) > 0 && about(&g, F_CALLER) > 0, "and are there again");
    /* its banner: taken down it keeps its face, and no dye changes it */
    mansion_spot(&m, 20, 9, &x, &z);
    const Block b = world_get(w, x, m.y + 3, z);
    CHECK(shape_banner(b) && fixture_look(&g.fixtures, REALM_SURFACE, x, m.y + 3, z, b) >> 3 == RAIDERS_BANNER, "on the wall of the hall");
    int dye = 0;
    for (int i = 1; i < 1000 && !dye; i++)
        dye = item_valid(i) && item_dye(i) == 1 + WOOL_RED ? i : 0;
    hold(&g, dye, 1);
    g.target = (Pick){.hit = 1, .x = x, .y = m.y + 3, .z = z};
    home_use(&g, b, 1);
    CHECK(fixture_look(&g.fixtures, REALM_SURFACE, x, m.y + 3, z, b) >> 3 == RAIDERS_BANNER, "not to be dyed");
    drops_reset(&g.drops, 1);
    home_lost(&g, b, x, m.y + 3, z, 1);
    int face = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        face += g.drops.d[i].alive && g.drops.d[i].s.item == I_BANNER + WOOL_WHITE && g.drops.d[i].s.wear == RAIDERS_BANNER;
    CHECK(face == 1, "it comes along as it is");
    /* a mapper sells the map */
    int sold = 0;
    for (int k = 0; k < TRADES; k++)
        sold += FOLK_TRADES[JOB_MAPPER][k].give == I_BANNER + WOOL_WHITE;
    CHECK(sold == 1, "in the white banner's place");
    game_free(&g);
}
