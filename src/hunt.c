#include "hunt.h"
#include "fixed.h"
#include "game.h"
#include "village.h"
#include "worldgen.h"
#include <string.h>

#define TRIES 1500                        /* places looked at for each of the two distances */
#define SHORE 4                           /* blocks from the ground there to the water */

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16, x *= 0x7FEB352Du;
    x ^= x >> 15, x *= 0x846CA68Bu;
    return x ^ x >> 16;
}

/* Dry, low, and the sea a few steps away. */
static int on_shore(uint32_t seed, int x, int z, int *h)
{
    *h = worldgen_height(seed, x, z);
    if (*h < SEA_LEVEL || *h > SEA_LEVEL + 3)
        return 0;
    static const int8_t WAY[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
    for (int k = 0; k < 8; k++)
        if (worldgen_height(seed, x + WAY[k][0] * SHORE, z + WAY[k][1] * SHORE) < SEA_LEVEL)
            return 1;
    return 0;
}

/* Does something stand there: a village, one of the land's buildings, or what you have built? */
static int taken(const World *w, int x, int z, int h)
{
    int kind, sx, sy, sz;
    if (village_at(w->seed, x, z))
        return 1;
    for (int k = 0; k < 9; k++)                             /* (a building starts in its own area of 64 x 64) */
        if (worldgen_site(w->seed, (x >> 6) + k % 3 - 1, (z >> 6) + k / 3 - 1, &kind, &sx, &sy, &sz) &&
            x > sx - 4 && x < sx + 48 && z > sz - 4 && z < sz + 48)
            return 1;
    for (int dz = -1; dz <= 1; dz++)
        for (int dx = -1; dx <= 1; dx++)
            for (int y = h - 5; y <= h + 1; y++)
                if (world_edited(w, x + dx, y, z + dz))
                    return 1;
    return 0;
}

int hunt_place(const Game *g, int x, int z, uint32_t seed, int *px, int *py, int *pz)
{
    for (int k = 0; k < 2 * TRIES; k++) {
        const uint32_t a = mix(seed + (uint32_t)k * 0x9E3779B9u), b = mix(a ^ 0xA511E9B3u);
        const int near = k < TRIES ? HUNT_NEAR : HUNT_FAR, far = k < TRIES ? HUNT_FAR : 2 * HUNT_FAR;
        const int way = (int)(a & ANGLE_MASK), off = near + (int)(b % (uint32_t)(far - near));
        const int tx = x + (int)((int64_t)fsin(way) * off >> 16), tz = z + (int)((int64_t)fcos(way) * off >> 16);
        const int most = WORLD_LIMIT - 64;
        int h;
        if (tx < -most || tx > most || tz < -most || tz > most || !on_shore(g->world.seed, tx, tz, &h) || taken(&g->world, tx, tz, h))
            continue;
        *px = tx, *py = h, *pz = tz;
        return 1;
    }
    return 0;
}

static int put(World *w, int x, int y, int z, int b)
{
    if (!world_loaded(w, x, z))
        return world_remember(w, x, y, z, (Block)b);
    world_edit(w, x, y, z, (Block)b);
    return 0;
}

static void lay(Slot s[CHEST_SLOTS], uint32_t *h, int item, int n, uint32_t rune)
{
    int at = (int)((*h = mix(*h + 7)) % CHEST_SLOTS);
    while (s[at].count)
        at = (at + 1) % CHEST_SLOTS;
    s[at] = (Slot){.item = (Item)item, .count = (uint8_t)n, .enchant = rune};
}

/* Better than any chest you come by. */
static void fill(uint32_t h, Slot s[CHEST_SLOTS])
{
    static const struct { Item item; uint8_t least, more; } ALL[] = {{I_GOLD, 6, 9}, {I_AMBER, 4, 6}, {I_CRYSTAL, 2, 4},
                                                                {I_UMBRITE, 1, 3}, {I_IRON, 5, 8}, {I_GOLD_APPLE, 1, 2}};
    static const struct { Item item; uint32_t rune; } BEST[] = {{I_IRON_SWORD, ENCHANT(E_KEEN, 3)}, {I_IRON_PICK, ENCHANT(E_SWIFT, 3)},
                                                          {I_BOW, ENCHANT(E_FORCE, 2)}, {I_IRON_PICK, ENCHANT(E_PLENTY, 2)}};
    memset(s, 0, CHEST_SLOTS * sizeof *s);
    for (int i = 0; i < (int)(sizeof ALL / sizeof *ALL); i++) {
        h = mix(h + 1);
        lay(s, &h, ALL[i].item, ALL[i].least + (int)(h % (ALL[i].more + 1u)), 0);
    }
    h = mix(h + 1);
    if (h % 3)                                              /* two times in three */
        lay(s, &h, BEST[h >> 8 & 3].item, 1, BEST[h >> 8 & 3].rune);
}

/* Choose the place, and bury it. */
static int bury(Game *g)
{
    World *const w = &g->world;
    const uint32_t seed = mix(w->seed + (uint32_t)g->hunt.found * 0x6C8E9CF5u);
    int x, h, z;
    if (!hunt_place(g, FLOOR(g->player.x), FLOOR(g->player.z), seed, &x, &h, &z))
        return 0;
    const int y = h - 2 - (int)(mix(seed ^ (uint32_t)x) % 3);
    const int there = chests_find(&g->chests, REALM_SURFACE, x, y, z);
    const int i = there >= 0 ? there : chests_add(&g->chests, REALM_SURFACE, x, y, z);
    if (i < 0)
        return 0;
    int bad = 0;
    for (int dz = -1; dz <= 1; dz++)                        /* sand round it, so no cave or water opens on it */
        for (int dx = -1; dx <= 1; dx++)
            for (int dy = -1; dy <= 1; dy++)
                if (dx || dy || dz)
                    bad |= put(w, x + dx, y + dy, z + dz, dy < 0 ? B_STONE : B_SAND);
    bad |= put(w, x, y, z, B_CHEST);
    if (bad) {
        chests_drop(&g->chests, i);
        return 0;
    }
    fill(mix(seed ^ (uint32_t)z), g->chests.all[i].s);
    g->hunt = (Hunt){.on = 1, .y = (uint8_t)y, .x = x, .z = z, .found = g->hunt.found};
    g->changes++;
    return 1;
}

int hunt_use(Game *g, int item)
{
    if (item == I_SEA_MAP) {
        int x, z;
        if (g->world.realm != REALM_SURFACE)
            game_note(g, "It shows a sea on the surface");
        else if (!worldgen_temple_near(g->world.seed, FLOOR(g->player.x), FLOOR(g->player.z), &x, &z))
            game_note(g, "There is no temple near enough here");
        else
            g->map_zoom = 2, g->cross_x = x, g->cross_z = z, map_open(g, MAP_TEMPLE, x, z);
        return 1;
    }
    if (item == I_MANSION_MAP) {
        int x, z;
        if (g->world.realm != REALM_SURFACE)
            game_note(g, "It shows woods on the surface");
        else if (!worldgen_mansion_near(g->world.seed, FLOOR(g->player.x), FLOOR(g->player.z), &x, &z))
            game_note(g, "There is no mansion near enough here");
        else
            g->map_zoom = 2, g->cross_x = x, g->cross_z = z, map_open(g, MAP_MANSION, x, z);
        return 1;
    }
    if (item != I_TREASURE_MAP)
        return 0;
    if (g->world.realm != REALM_SURFACE) {
        game_note(g, "It shows a shore on the surface");
        return 1;
    }
    if (!g->hunt.on && !bury(g)) {
        game_note(g, "There is no shore near enough here");
        return 1;
    }
    g->map_zoom = 1;
    map_open(g, MAP_TREASURE, g->hunt.x, g->hunt.z);
    return 1;
}

void hunt_opened(Game *g, int x, int y, int z)
{
    Hunt *const h = &g->hunt;
    if (!h->on || g->world.realm != REALM_SURFACE || x != h->x || y != h->y || z != h->z)
        return;
    *h = (Hunt){.found = h->found + 1};
    if (g->mode == MODE_SURVIVAL)
        inv_take(g->inv, I_TREASURE_MAP, 1);
    g->xp = g->xp + 60 < XP_MAX ? g->xp + 60 : XP_MAX;
    game_note(g, "You found the treasure!");
    g->note_ms = 4000;
    g->changes++;
}

void hunt_update(Game *g)
{
    Hunt *const h = &g->hunt;
    if (!h->on || g->world.realm != REALM_SURFACE)
        return;
    const int dx = FLOOR(g->player.x) - h->x, dz = FLOOR(g->player.z) - h->z;
    if (dx < -1 || dx > 1 || dz < -1 || dz > 1) {
        h->near = h->near && dx > -9 && dx < 9 && dz > -9 && dz < 9;
        return;
    }
    if (!h->near && g->note_ms <= 0)
        game_note(g, "It must be buried right here"), h->near = 1;
}
