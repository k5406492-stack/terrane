/* random_play SEED SECONDS: random play with what moves (falling blocks, water, blasts, rails, carts), drawn as it goes,
 * saved and loaded. Build it with -fsanitize=address,undefined -ftrivial-auto-var-init=pattern. */
#include "game.h"
#include "save.h"
#include "draw.h"
#include "bag.h"
#include "assets.h"
#include "worldgen.h"
#include "village.h"
#include "chests.h"
#include "render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint16_t fb[SCREEN_W * SCREEN_H];
static Game g, h;
static uint32_t r = 1;
/* Which of a save's last parts byte d is in (what * 100000 + how far in), 0: none of them. */
static long part_of(const uint8_t *b, long len, long d)
{
    for (long s = len > 90000 ? len - 90000 : 0; s < len - 8; s++) {
        long p = s, in = 0;
        while (p + 8 <= len) {
            const long what = b[p] | b[p + 1] << 8 | b[p + 2] << 16 | (long)b[p + 3] << 24, size = b[p + 4] | b[p + 5] << 8 | b[p + 6] << 16 | (long)b[p + 7] << 24;
            if (what < 1 || what > 20 || size < 0 || size > len - p - 8)
                break;
            in = d >= p && d < p + 8 + size ? what * 100000 + d - p - 8 : in, p += 8 + size;
        }
        if (p >= len - 8 && p != s && in)
            return in;
    }
    return 0;
}
static int rnd(int n) { r = r * 1103515245u + 12345u; return (int)((r >> 8) % (uint32_t)n); }
int main(int argc, char **argv)
{
    r = (uint32_t)atoi(argv[1]) * 7919u + 1; const double secs = atof(argv[2]);
    render_init();
    static unsigned char quick[RENDER_QUICK * 1280 + 64];      /* (the calculator has it; render.h) */
    render_quick(quick);
    if (game_init(&g, 777u + (uint32_t)atoi(argv[1]) * 13u, rnd(3) ? MODE_SURVIVAL : MODE_CREATIVE)) return 1;
    static const Item THINGS[] = {B_SAND, B_GRAVEL, I_WATER_BUCKET, I_BUCKET, I_LAVA_BUCKET, I_RAIL, I_POWER_RAIL, I_CART, B_SLIME, B_ICE, B_KEG, I_LIGHTER, B_STONE, I_BOAT, B_SPARK_BLOCK, B_HAY, I_LEVER, I_TORCH, I_PISTON, B_COBBLE, I_BED, I_PEARL, I_EYE, I_WINGS, I_EGG, I_FRAME, I_BOW, I_CROSSBOW, I_SHIELD, I_BREWER, I_BOTTLE, I_WART, B_ASH_SAND, I_MILK_BUCKET, I_IRON_SWORD, I_SPIDER_EYE,
        I_POTION + BREW_SWIFT, I_POTION + BREW_LEAP, I_POTION + BREW_NIGHT, I_POTION + BREW_UNSEEN, I_POTION + BREW_FEATHER, I_POTION + BREW_POISON, I_SPLASH + BREW_HARMING, I_SPLASH + BREW_HEALING, I_SPLASH + BREW_SLOW,
        /* 3.0 */
        I_TRAP, I_FGATE, I_WALL, I_WALL + 1, I_SIGN, I_ANVIL, B_CHEST, I_SLAB_2, I_STAIRS_2 + 3, I_CARROT, I_POTATO, I_MELON_SEEDS, I_PUMPKIN_SEEDS, I_BONES, I_HOPPER, I_OBSERVER, I_COMPARATOR,
        I_DISPENSER, I_DROPPER, I_SPARK_DUST, I_REPEATER, I_SEAGRASS, I_KELP, I_CORAL, I_CORAL + 3, B_CORAL + 2, B_LOG, B_LEAVES, I_SHEARS};
    const int kinds = (int)(sizeof THINGS / sizeof *THINGS);
    long news = 0, towns = 0, cities = 0, deeps = 0, wild = 0, waders = 0, beams = 0, called = 0, houses = 0, trials = 0;
    long swims = 0, fish = 0, ends = 0, endings = 0, stands = 0, drunk = 0;
    long trips = 0, frames = 0, drawn = 0, loads = 0, rides = 0, most_falls = 0, most_carts = 0;
    const clock_t from = clock();
    Input in = {0};
    while ((double)(clock() - from) / CLOCKS_PER_SEC < secs) {
        if (frames % 40 == 0) {
            memset(&in, 0, sizeof in);
            in.move_z = rnd(4) ? 1 : -1, in.move_x = rnd(5) - 2, in.move_x = in.move_x > 1 ? 0 : in.move_x < -1 ? 0 : in.move_x;
            in.jump = !rnd(3), in.sneak = !rnd(6), in.turn_x = rnd(3) - 1, in.turn_y = rnd(3) - 1;
            in.place_held = rnd(3) > 0, in.break_held = !in.place_held && rnd(2);
            in.hotbar_slot = 1 + rnd(9), in.view = !rnd(12);
            Item it = THINGS[rnd(kinds)];
            if (!rnd(3)) { it = (Item)(I_SCUTE + rnd(I_NEW_END - I_SCUTE)); news++; }     /* furniture, pets, the city */
            g.inv[rnd(9)] = (Slot){.item = it, .count = (uint8_t)item_stack(it)};
            if (g.player.pitch > DEG(20) || g.player.pitch < -DEG(70)) g.player.pitch = -DEG(35);
            if (!rnd(12)) game_burst(&g, g.player.x + FIX(rnd(9) - 4), g.player.y, g.player.z + FIX(rnd(9) - 4));
            if (!rnd(6)) {          /* a line of rails, sand over it, and a cart */
                const int x = FLOOR(g.player.x) + rnd(5) - 2, z = FLOOR(g.player.z) + rnd(5) - 2, dir = rnd(4);
                int y = FLOOR(g.player.y) + 2;
                for (int k = 0; k < 10; k++) {
                    const int bx = x + SIDE_STEP[dir][0] * k, bz = z + SIDE_STEP[dir][1] * k;
                    while (y > 2 && !block_solid(world_get(&g.world, bx, y - 1, bz))) y--;
                    while (y < WORLD_H - 3 && block_solid(world_get(&g.world, bx, y, bz))) y++;
                    if (block_shaped(world_get(&g.world, bx, y - 1, bz))) continue;
                    world_edit(&g.world, bx, y, bz, item_shape(rnd(3) ? I_RAIL : I_POWER_RAIL)), rails_join(&g.world, bx, y, bz), game_settle(&g, bx, y, bz);
                    if (k == 3) { const int c = carts_put(&g.carts, g.world.realm, FIX(bx) + 32768, FIX(y) + 4096, FIX(bz) + 32768, 0); if (!rnd(2) && g.boats.riding < 0 && g.carts.riding < 0) g.carts.riding = c; g.carts.c[c].vx = FIX(SIDE_STEP[dir][0] * 6), g.carts.c[c].vz = FIX(SIDE_STEP[dir][1] * 6); }
                    if (k == 6) for (int up = 5; up < 9 && y + up < WORLD_H; up++) world_edit(&g.world, bx, y + up, bz, B_SAND), game_settle(&g, bx, y + up, bz);
                }
            }
            if (!rnd(8)) {          /* a brewing stand, at work */
                const int x = FLOOR(g.player.x) + rnd(7) - 3, y = FLOOR(g.player.y) + rnd(3) - 1, z = FLOOR(g.player.z) + rnd(7) - 3;
                if (y > 1 && y < WORLD_H - 1 && world_get(&g.world, x, y, z) == B_AIR && block_solid(world_get(&g.world, x, y - 1, z)) && !block_shaped(world_get(&g.world, x, y - 1, z)) &&
                    (world_edit(&g.world, x, y, z, S_BREWER), 1)) {
                    static const Item WITH[] = {I_WART, I_SUGAR, I_GLINT_MELON, I_SPIDER_EYE, I_POWDER, I_SPARK_DUST, I_GLOW_DUST, I_FERMENTED};
                    const int at = brewers_add(&g.brewers, g.world.realm, x, y, z);
                    for (int k = 0; at >= 0 && k < BREW_IN; k++)
                        if (rnd(3)) g.brewers.all[at].s[k] = (Slot){.item = (Item)(I_POTION + rnd(2 * BREWS)), .count = 1};
                    if (at >= 0) g.brewers.all[at].s[BREW_IN] = (Slot){.item = WITH[rnd(8)], .count = (uint8_t)(1 + rnd(9))}, g.brewers.all[at].s[BREW_FUEL] = (Slot){.item = I_EMBER_POWDER, .count = 1};
                }
            }
            if (!rnd(6))            /* machines and what they feed on, in a heap */
                for (int k = 0; k < 40; k++) {
                    static const Block ANY[] = {S_WIRE, S_WIRE, S_OBSERVER, S_COMPARE, S_HOPPER, S_DISPENSER, S_PISTON, S_REPEATER, S_SPARK_TORCH, B_CHEST, B_MELON, B_SOIL, S_CROP};
                    static const uint8_t WAYS[] = {1, 1, 6, 8, 5, 12, 5, 4, 1, 1, 1, 1, 14};
                    const int x = FLOOR(g.player.x) + rnd(13) - 6, y = FLOOR(g.player.y) + rnd(3), z = FLOOR(g.player.z) + rnd(13) - 6, n = rnd(13);
                    if (y < 2 || y > WORLD_H - 3 || !world_loaded(&g.world, x, z) || world_get(&g.world, x, y, z) != B_AIR || !block_solid(world_get(&g.world, x, y - 1, z)))
                        continue;
                    const Block b = (Block)(ANY[n] + rnd(WAYS[n]));
                    world_edit(&g.world, x, y, z, b), spark_poke(&g.spark, x, y, z);
                    if (n == 4 || n == 5 || n == 9) {
                        const int c = game_keep_chest(&g, x, y, z);
                        if (c >= 0) g.chests.all[c].s[rnd(5)] = (Slot){.item = THINGS[rnd(kinds)], .count = 1};
                    }
                    game_settle(&g, x, y, z);
                }
            if (!rnd(14) && g.world.realm == REALM_SURFACE)     /* out to sea, and under it */
                for (int k = 0; k < 400; k++) {
                    const int x = FLOOR(g.player.x) + rnd(1200) - 600, z = FLOOR(g.player.z) + rnd(1200) - 600;
                    if (worldgen_height(g.world.seed, x, z) < SEA_LEVEL - 4) { player_place(&g.player, &g.world, FIX(x), FIX(SEA_LEVEL - 3), FIX(z)); swims++; break; }
                }
            if (!rnd(16) && g.world.realm == REALM_SURFACE) {      /* a village, its folk and their things; a trader; pets */
                const Village *const v = village_near(g.world.seed, FLOOR(g.player.x), FLOOR(g.player.z), 0);
                if (v && rnd(2)) player_place(&g.player, &g.world, FIX(v->x0 + 20), FIX(WORLD_H - 8), FIX(v->z0 + 20)), towns++;
                g.folk.wait_ms = rnd(3) ? g.folk.wait_ms : 1;
                const int kind = rnd(4), p = animals_put(&g.animals, kind == 0 ? A_WOLF : kind == 1 ? A_CAT : kind == 2 ? A_PARROT : A_FOX, g.player.x, g.player.y + FIX_ONE, g.player.z, 0);
                if (p >= 0 && animals_kept(&g.animals) < KEPT_MOST) g.animals.a[p].kept = 1, g.animals.a[p].tame = 1, g.animals.a[p].realm = g.world.realm;
            }
            if (!rnd(14) && g.world.realm == REALM_END) {          /* an End city, or on the gateway */
                City c;
                if (worldgen_city_nearest(g.world.seed, &c) && !rnd(3)) player_place(&g.player, &g.world, FIX(1), FIX(50), FIX(-37)), g.dragon.beaten = 1, g.dragon.hp = 0, city_opens(&g);
                else if (worldgen_city(g.world.seed, 160 - 320 * rnd(2), 160 - 320 * rnd(2), 160, &c)) player_place(&g.player, &g.world, FIX(c.x + rnd(30) - 15), FIX(WORLD_H - 6 - rnd(20)), FIX(c.z + rnd(30) - 15)), cities++;
            }
            if (!rnd(20) && (g.world.realm == REALM_SURFACE || g.world.realm == REALM_DEEPS) && g.boats.riding < 0 && g.carts.riding < 0)      /* the buried city, and what sleeps there */
                for (int k = 0; k < 20000; k++) {
                    const int x = FLOOR(g.player.x) + rnd(2400) - 1200, z = FLOOR(g.player.z) + rnd(2400) - 1200;
                    if (worldgen_under_place(g.world.seed, x, -38, z) != LOOT_CITY) continue;
                    if (g.world.realm == REALM_SURFACE) world_to_realm(&g.world, REALM_DEEPS), foes_reset(&g.foes, 1), caves_reset(&g.caves);
                    player_place(&g.player, &g.world, FIX(x), FIX(DEEP_UP - 37), FIX(z)), deeps++;
                    break;
                }
            if (!rnd(5)) {          /* 3.2: its animals, a wader ridden; nests, hearts and eggs; what grows in the Ember; a gnarl; rockets */
                static const uint8_t NEW[] = {A_BEE, A_BEE, A_BEAR, A_FROG, A_WADER, A_SHELLBACK, A_TUMBLER};
                const int kind = NEW[rnd(7)], a = animals_put(&g.animals, kind, g.player.x + FIX(rnd(5) - 2), g.player.y + FIX_ONE, g.player.z + FIX(rnd(5) - 2), DEG(rnd(360)));
                if (a >= 0) g.animals.a[a].realm = (uint8_t)g.world.realm, wild++;
                if (a >= 0 && kind == A_WADER && rnd(4)) {
                    const char *say;
                    g.inv[g.slot] = (Slot){.item = I_SADDLE, .count = 1}, horse_use(&g, a, I_SADDLE, &say);
                    g.inv[g.slot] = (Slot){.item = I_FUNGUS_ROD, .count = 1}, g.player.sneaking = 0, horse_use(&g, a, I_FUNGUS_ROD, &say), waders += g.horse.riding == a;
                }
                for (int k = 0; k < 24; k++) {
                    const int x = FLOOR(g.player.x) + rnd(11) - 5, y = FLOOR(g.player.y) + rnd(3), z = FLOOR(g.player.z) + rnd(11) - 5, n = rnd(6);
                    if (y < 3 || y > WORLD_H - 4 || !world_loaded(&g.world, x, z) || world_thing(&g.world, x, y, z) != B_AIR || !block_solid(world_get(&g.world, x, y - 1, z))) continue;
                    if (n == 4) world_edit(&g.world, x, y - 1, z, rnd(2) ? B_GLOW_MOSS : B_EMBER_MOSS);
                    if (n == 5) { world_edit(&g.world, x, y, z, B_PALE_LOG), world_edit(&g.world, x, y + 2, z, B_PALE_LOG), world_edit(&g.world, x, y + 1, z, S_GNARL + rnd(2)); continue; }
                    world_edit(&g.world, x, y, z, (Block)(n < 2 ? S_HIVE + rnd(2 * HIVES) : n == 2 ? S_CLUTCH + rnd(12) : S_SPROUT + rnd(5))), game_settle(&g, x, y, z);
                }
                if (!rnd(3)) foes_put(&g.foes, F_GNARL, g.player.x + FIX(rnd(17) - 8), g.player.y + FIX(1), g.player.z + FIX(rnd(17) - 8), 0);
                arrows_rocket(&g.arrows, g.player.x, g.player.y + FIX(2), g.player.z, 0, FIX(8), 0, 1 + rnd(2), 300 + rnd(900));
            }
            if (!rnd(10)) {         /* 3.1: the Blight, grown or growing, low or high; beacons; loose ground */
                const int x = FLOOR(g.player.x) + rnd(9) - 4, y = FLOOR(g.player.y) + rnd(4), z = FLOOR(g.player.z) + rnd(9) - 4;
                if (rnd(2) && y > 3 && y < WORLD_H - 3 && world_loaded(&g.world, x - 2, z - 2) && world_loaded(&g.world, x + 2, z + 2)) {
                    for (int k = 0; k < 9; k++) world_edit(&g.world, x + k % 3 - 1, y - 1, z + k / 3 - 1, rnd(9) ? B_IRON_BLOCK : B_GLASS);
                    world_edit(&g.world, x, y, z, S_BEACON), beacon_laid(&g, x, y, z), beams++;
                    if (g.beacons.n && rnd(2)) g.beacons.b[g.beacons.n - 1].gives = (uint8_t)(1 + FX_SWIFT);
                    world_edit(&g.world, x + 1, y, z, (Block)(S_LOOSE + rnd(8)));
                } else if (g.difficulty && !g.blight.hp) {
                    g.blight = (Blight){.hp = 100, .grow_ms = 1 + rnd(3000), .realm = (uint8_t)g.world.realm, .x = FIX(x), .y = FIX(y), .z = FIX(z)}, called++;
                }
            }
            if (g.blight.hp > 0 && !rnd(4)) {          /* (it comes along; now and then it is nearly beaten) */
                g.blight.x = g.player.x + FIX(rnd(13) - 6), g.blight.y = g.player.y + FIX(rnd(5)), g.blight.z = g.player.z + FIX(rnd(13) - 6), g.blight.realm = (uint8_t)g.world.realm;
                if (!g.blight.grow_ms) g.blight.hp = rnd(3) ? 1 + rnd(BLIGHT_HP) : 1;
                if (!rnd(3)) blight_arrows(&g, 16), g.arrows.a[1] = (Arrow){.x = g.blight.x, .y = g.blight.y + FIX(2), .z = g.blight.z - FIX(2), .vz = FIX(20), .ms = 3000, .points = 9};
            }
            if (!rnd(18) && g.boats.riding < 0 && g.carts.riding < 0) {      /* the mansion, the trial chambers */
                int x, z; Mansion m; Chambers t;
                if (g.world.realm == REALM_SURFACE && rnd(2)) {
                    if (worldgen_mansion_near(g.world.seed, FLOOR(g.player.x), FLOOR(g.player.z), &x, &z) && worldgen_mansion(g.world.seed, x, z, 0, &m))
                        mansion_spot(&m, 1 + rnd(46), 1 + rnd(38), &x, &z), player_place(&g.player, &g.world, FIX(x) + 32768, FIX(m.y + 1 + 6 * rnd(3)), FIX(z) + 32768), houses++;
                } else if (g.world.realm == REALM_SURFACE || g.world.realm == REALM_DEEPS)
                    for (int k = 0; k < 4096; k++)
                        if (worldgen_trials(g.world.seed, (k % 64 - 32) * 32, (k / 64 - 32) * 32, 16, &t)) {
                            if (g.world.realm == REALM_SURFACE) world_to_realm(&g.world, REALM_DEEPS), foes_reset(&g.foes, 1), caves_reset(&g.caves);
                            player_place(&g.player, &g.world, FIX(t.x + rnd(40) - 20), FIX(t.y + 1), FIX(t.z + rnd(40) - 20)), trials++;
                            break;
                        }
            }
            if (!rnd(6)) { const int f = foes_put(&g.foes, rnd(F_DRAGON), g.player.x + FIX(rnd(17) - 8), g.player.y + FIX(1), g.player.z + FIX(rnd(17) - 8), 0); if (f >= 0 && g.foes.f[f].kind == F_STONEGRIM) foes_wake(&g.foes, f); }
            for (int k = 0; k < ANIMALS_MAX; k++) fish += g.animals.a[k].alive && animal_fish(g.animals.a[k].kind);
            if (!rnd(60)) { game_travel(&g); trips++; }
            if (!rnd(40)) { game_gate(&g); trips++; ends += g.world.realm == REALM_END; }
            if (!rnd(9)) g.worn[1] = (Slot){.item = I_WINGS, .count = 1};
            if (g.world.realm == REALM_END) {        /* the dragon: it is hurt, sits, loses crystals, comes again */
                if (!rnd(6)) dragon_blast(&g, g.dragon.x, g.dragon.y, g.dragon.z);
                if (!rnd(12) && g.dragon.hp > 0) g.dragon.hp = 1 + rnd(20);
                if (!rnd(8)) { int px, py, pz; worldgen_end_pillar(g.world.seed, rnd(8), &px, &py, &pz); dragon_blast(&g, FIX(px), FIX(py), FIX(pz)); }
                if (!rnd(8)) g.arrows.a[0] = (Arrow){.x = g.dragon.x, .y = g.dragon.y - FIX(4), .z = g.dragon.z, .vy = FIX(20), .ms = 3000, .points = 6};
                if (g.dragon.beaten && !rnd(5)) dragon_reset(&g.dragon), dragon_arrive(&g);
            }
            endings += g.ending > 0;
            if (!rnd(25)) player_place(&g.player, &g.world, g.player.x, g.player.y + FIX(10), g.player.z);
        } else in.hotbar_slot = 0, in.view = 0;
        in.ok = in.place_held && frames % 10 == 0;
        g.health = HEALTH_MAX, g.food = FOOD_MAX, g.burn_ms = 0;
        game_update(&g, &in, 16 + rnd(5) * 20);
        rides += g.carts.riding >= 0;
        most_falls = g.falls.n > most_falls ? g.falls.n : most_falls; const int n = carts_count(&g.carts); most_carts = n > most_carts ? n : most_carts;
        if (frames % 7 == 0) game_draw(&g, fb, 1), drawn++;
        if (frames % 300 == 299) {
            const long len = save_size(&g); uint8_t *b = malloc((size_t)len); SaveInfo s;
            if (save_write(&g, b) != len || save_check(b, len, &s)) { printf("BAD SAVE frame %ld\n", frames); fflush(stdout); return 1; }
            const int gw = g.falls.waits;
            if (game_load(&h, b, len)) { printf("DID NOT LOAD %ld\n", frames); fflush(stdout); return 1; }
            uint8_t *c = malloc((size_t)save_size(&h)); if (save_write(&h, c) != len || memcmp(b, c, (size_t)len)) { printf("AGAIN f %ld len %ld %ld falls %ld carts %ld:", frames, len, save_size(&h), (long)s.falls, (long)s.carts); int k = 0; for (long d = 24; d < len && k < 8; d++) if (b[d] != c[d]) printf(" %ld=%02x/%02x(%ld)", d < 200 ? d : d - len, b[d], c[d], d < 200 ? 0 : part_of(b, len, d)), k++; printf("\n"); }
            if (h.falls.waits != gw) { const int i = gw - 1; const int x = g.falls.wait[i].x, y = g.falls.wait[i].y, z = g.falls.wait[i].z; printf("WAITS AGAIN f %ld realm %d %d: %d %d; player %d %d %d; %d %d %d; in g %d over %d (loaded %d), in h %d over %d (loaded %d)\n", frames, g.world.realm, h.world.realm, gw, h.falls.waits, FLOOR(g.player.x), FLOOR(g.player.y), FLOOR(g.player.z), x, y, z,
                world_get(&g.world, x, y, z), world_get(&g.world, x, y - 1, z), world_loaded(&g.world, x, z), world_get(&h.world, x, y, z), world_get(&h.world, x, y - 1, z), world_loaded(&h.world, x, z)); }
            int off = (memcmp(h.worn, g.worn, sizeof g.worn) != 0) + 2 * (memcmp(h.inv, g.inv, sizeof g.inv) != 0) + 4 * (h.brewers.n != g.brewers.n);
            for (int i = 0; i < EFFECTS && !g.knocked_out; i++)     /* (a fall ends them) */
                off |= h.fx.ms[i] != g.fx.ms[i] || fx_on(&h.fx, i) != fx_on(&g.fx, i) ? 8 : 0;
            for (int i = 0; !off && i < g.brewers.n; i++)
                off = 16 * (memcmp(h.brewers.all[i].s, g.brewers.all[i].s, sizeof g.brewers.all[i].s) || h.brewers.all[i].ms != g.brewers.all[i].ms || h.brewers.all[i].fuel != g.brewers.all[i].fuel);
            stands = g.brewers.n > stands ? g.brewers.n : stands, drunk += g.fx.ms[FX_SWIFT] > 0;
            if (off) { printf("BREWS runtime error: not the same %ld: %d\n", frames, off); return 1; }
            free(c), free(b), game_free(&h); loads++;
        }
        frames++;
    }
    printf("seed %s: %ld trips, %ld frames, %ld drawn, %ld loads, %ld riding, most %ld falling, %ld carts\n", argv[1], trips, frames, drawn, loads, rides, most_falls, most_carts);
    printf("   up to %ld stands, %ld saves with a potion at work\n", stands, drunk);
    printf("   %ld swims, %ld fish seen\n", swims, fish);
    printf("   3.2: %ld animals, %ld waders ridden\n", wild, waders);
    printf("   3.1: %ld beacons, %ld blights, %ld times in mansions, %ld in chambers\n", beams, called, houses, trials);
    printf("   %ld new things, %ld villages, %ld End cities, %ld buried cities; %d fixtures, %d folk\n", news, towns, cities, deeps, g.fixtures.n, g.folk.n);
    printf("   %ld times at the World's End, %ld endings\n", ends, endings);
    return 0;
}
