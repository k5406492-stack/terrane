/* random_play SEED SECONDS: random play with what moves (falling blocks, water, blasts, rails, carts), drawn as it goes,
 * saved and loaded. Build it with -fsanitize=address,undefined -ftrivial-auto-var-init=pattern. */
#include "game.h"
#include "save.h"
#include "draw.h"
#include "bag.h"
#include "assets.h"
#include "worldgen.h"
#include "render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint16_t fb[SCREEN_W * SCREEN_H];
static Game g, h;
static uint32_t r = 1;
static int rnd(int n) { r = r * 1103515245u + 12345u; return (int)((r >> 8) % (uint32_t)n); }
int main(int argc, char **argv)
{
    r = (uint32_t)atoi(argv[1]) * 7919u + 1; const double secs = atof(argv[2]);
    render_init();
    if (game_init(&g, 777u + (uint32_t)atoi(argv[1]) * 13u, rnd(3) ? MODE_SURVIVAL : MODE_CREATIVE)) return 1;
    static const Item THINGS[] = {B_SAND, B_GRAVEL, I_WATER_BUCKET, I_BUCKET, I_LAVA_BUCKET, I_RAIL, I_POWER_RAIL, I_CART, B_SLIME, B_ICE, B_KEG, I_LIGHTER, B_STONE, I_BOAT, B_SPARK_BLOCK, B_HAY, I_LEVER, I_TORCH, I_PISTON, B_COBBLE, I_BED, I_PEARL, I_EYE, I_WINGS, I_EGG, I_FRAME, I_BOW};
    const int kinds = (int)(sizeof THINGS / sizeof *THINGS);
    long ends = 0, endings = 0;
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
            const Item it = THINGS[rnd(kinds)];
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
            uint8_t *c = malloc((size_t)save_size(&h)); if (save_write(&h, c) != len || memcmp(b, c, (size_t)len)) { printf("AGAIN f %ld len %ld %ld falls %ld carts %ld:", frames, len, save_size(&h), (long)s.falls, (long)s.carts); int k = 0; for (long d = 24; d < len && k < 8; d++) if (b[d] != c[d]) printf(" %ld=%02x/%02x", d < 200 ? d : d - len, b[d], c[d]), k++; printf("\n"); }
            if (h.falls.waits != gw) { const int i = gw - 1; const int x = g.falls.wait[i].x, y = g.falls.wait[i].y, z = g.falls.wait[i].z; printf("WAITS AGAIN f %ld realm %d %d: %d %d; player %d %d %d; %d %d %d; in g %d over %d (loaded %d), in h %d over %d (loaded %d)\n", frames, g.world.realm, h.world.realm, gw, h.falls.waits, FLOOR(g.player.x), FLOOR(g.player.y), FLOOR(g.player.z), x, y, z,
                world_get(&g.world, x, y, z), world_get(&g.world, x, y - 1, z), world_loaded(&g.world, x, z), world_get(&h.world, x, y, z), world_get(&h.world, x, y - 1, z), world_loaded(&h.world, x, z)); }
            free(c), free(b), game_free(&h); loads++;
        }
        frames++;
    }
    printf("seed %s: %ld trips, %ld frames, %ld drawn, %ld loads, %ld riding, most %ld falling, %ld carts\n", argv[1], trips, frames, drawn, loads, rides, most_falls, most_carts);
    printf("   %ld times at the World's End, %ld endings\n", ends, endings);
    return 0;
}
