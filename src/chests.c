#include "chests.h"
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t item, least, most, chance; } Loot;    /* chance: of 100 */
#define LOOT_MAX 12

static const Loot LOOT[LOOTS][LOOT_MAX] = {
    [LOOT_WILD] = {{I_STICK, 2, 8, 100}, {I_COAL, 1, 5, 55}, {B_PLANKS, 4, 12, 50}, {B_BERRY_BUSH, 1, 4, 40},
                   {B_REEDS, 1, 4, 30}, {B_LANTERN, 1, 2, 35}, {I_AMBER, 1, 3, 25}, {I_IRON, 1, 2, 30},
                   {I_STONE_PICK, 1, 1, 25}, {I_STONE_AXE, 1, 1, 20}, {B_GLASS, 2, 6, 20}},
    [LOOT_HOME] = {{B_BERRY_BUSH, 1, 5, 100}, {B_PLANKS, 4, 16, 60}, {I_STICK, 2, 8, 50}, {B_REEDS, 2, 6, 40},
                   {I_COAL, 1, 6, 50}, {B_LANTERN, 1, 1, 35}, {B_CLAY_TILES, 4, 12, 25}, {B_GLASS, 2, 6, 25},
                   {I_COPPER, 1, 3, 25}, {I_STONE_SPADE, 1, 1, 25}, {I_AMBER, 1, 2, 20},
                   {B_WHEAT, 2, 9, 50}},
    [LOOT_STORE] = {{B_PLANKS, 16, 40, 100}, {B_LOG, 8, 24, 70}, {B_COBBLE, 16, 48, 60}, {B_BRICKS, 8, 24, 45},
                    {B_CLAY_TILES, 8, 24, 45}, {B_GLASS, 6, 16, 50}, {B_LANTERN, 2, 5, 60},
                    {B_BERRY_BUSH, 3, 10, 70}, {B_REEDS, 4, 12, 50}, {I_COAL, 4, 12, 50}, {I_STONE_AXE, 1, 1, 30},
                    {B_HAY, 2, 6, 40}},
    [LOOT_FORGE] = {{I_COAL, 6, 16, 100}, {I_IRON, 3, 8, 100}, {I_COPPER, 2, 8, 70}, {I_STICK, 4, 10, 60},
                    {B_COBBLE, 8, 24, 50}, {I_IRON_PICK, 1, 1, 35}, {I_IRON_AXE, 1, 1, 35},
                    {I_IRON_SPADE, 1, 1, 25}, {I_CRYSTAL, 1, 1, 15}},
    [LOOT_HOLLOW] = {{B_BONE, 2, 6, 100}, {I_CRYSTAL, 1, 3, 60}, {I_AMBER, 2, 6, 50}, {B_GLOWCAP, 2, 5, 50},
                     {I_UMBRITE, 1, 2, 35}, {I_IRON, 2, 5, 50}, {B_LANTERN, 1, 3, 40}, {I_IRON_PICK, 1, 1, 20}},
    [LOOT_EMBER] = {{I_GOLD, 1, 5, 100}, {I_IRON, 1, 5, 70}, {B_OBSIDIAN, 2, 4, 50}, {I_LIGHTER, 1, 1, 35}, {I_CRYSTAL, 1, 3, 40},
                    {I_QUARTZ, 2, 8, 60}, {I_BONES, 1, 4, 50}, {I_UMBRITE, 1, 2, 30}, {I_GOLD_APPLE, 1, 1, 25}, {I_POWDER, 1, 5, 40}},
    [LOOT_TREASURE] = {{I_GOLD, 2, 7, 100}, {I_BONES, 2, 6, 80}, {I_IRON, 1, 5, 80}, {I_AMBER, 1, 4, 50}, {I_CRYSTAL, 1, 3, 35},
                       {I_POWDER, 1, 6, 50}, {I_COAL, 2, 8, 50}, {B_OBSIDIAN, 1, 3, 20}, {I_GOLD_APPLE, 1, 1, 15}, {I_LIGHTER, 1, 1, 15}},
    [LOOT_WRECK] = {{I_GOLD, 2, 7, 100}, {I_BONES, 2, 6, 80}, {I_IRON, 1, 5, 80}, {I_AMBER, 1, 4, 50}, {I_CRYSTAL, 1, 3, 35},
                    {I_POWDER, 1, 6, 50}, {I_COAL, 2, 8, 50}, {B_OBSIDIAN, 1, 3, 20}, {I_GOLD_APPLE, 1, 1, 15}, {I_LIGHTER, 1, 1, 15},
                    {I_TREASURE_MAP, 1, 1, 70}, {I_COMPASS, 1, 1, 30}},
};

static uint32_t roll(uint32_t *h)
{
    *h += 0x9E3779B9u;
    uint32_t v = *h;
    v ^= v >> 16, v *= 0x7FEB352Du, v ^= v >> 15, v *= 0x846CA68Bu, v ^= v >> 16;
    return v;
}

void chest_loot(uint32_t seed, int loot, int x, int y, int z, Slot s[CHEST_SLOTS])
{
    uint32_t h = seed ^ (uint32_t)x * 0x8DA6B343u ^ (uint32_t)z * 0xD8163841u ^ (uint32_t)y * 0xCB1AB31Fu;
    memset(s, 0, CHEST_SLOTS * sizeof *s);
    for (int i = 0; i < LOOT_MAX && LOOT[loot][i].item; i++) {
        const Loot *l = &LOOT[loot][i];
        if (roll(&h) % 100 >= l->chance)
            continue;
        int at = (int)(roll(&h) % CHEST_SLOTS);     /* lying about in it, not in a row */
        while (s[at].count)
            at = (at + 1) % CHEST_SLOTS;
        s[at].item = l->item;
        s[at].count = (uint8_t)(l->least + roll(&h) % (uint32_t)(l->most - l->least + 1));
    }
}

int chests_find(const Chests *c, int realm, int x, int y, int z)
{
    for (int i = 0; i < c->n; i++)
        if (c->all[i].x == x && c->all[i].z == z && c->all[i].y == y && c->all[i].realm == realm)
            return i;
    return -1;
}

int chests_add(Chests *c, int realm, int x, int y, int z)
{
    if (c->n == c->cap) {
        const int cap = c->cap ? 2 * c->cap : 16;
        Chest *all = realloc(c->all, (size_t)cap * sizeof *all);
        if (!all)
            return -1;
        c->all = all, c->cap = cap;
    }
    Chest *e = &c->all[c->n];
    memset(e, 0, sizeof *e);
    e->x = x, e->z = z, e->y = (uint8_t)y, e->realm = (uint8_t)realm;
    return c->n++;
}

void chests_drop(Chests *c, int i)
{
    if (i >= 0 && i < c->n)
        c->all[i] = c->all[c->n - 1], c->n--;
}

void chests_free(Chests *c)
{
    free(c->all);
    c->all = 0, c->n = c->cap = 0;
}

int chest_into_bag(const Slot s[CHEST_SLOTS], int also, Slot *inv)
{
    Slot bag[BAG_SLOTS];
    memcpy(bag, inv, sizeof bag);
    for (int i = 0; i < CHEST_SLOTS; i++)
        if (s[i].count && inv_add(bag, s[i].item, s[i].count))
            return -1;
    if (also && inv_add(bag, also, 1))
        return -1;
    memcpy(inv, bag, sizeof bag);
    return 0;
}
