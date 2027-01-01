#include "trove.h"
#include "bag.h"
#include "game.h"
#include "worldgen.h"
#include <stdio.h>
#include <string.h>

static uint32_t mix(uint32_t h, int x, int y, int z)
{
    h ^= (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15, h *= 0x27d4eb2du;
    return h ^ h >> 14;
}

static void fall(Game *g, const Slot *s, int x, int y, int z)
{
    if (s->count)
        drops_thing(&g->drops, s, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2);
}

/* ---- pots ---- */

uint32_t vase_of_grid(const Slot *grid)
{
    static const uint8_t AT[4] = {7, 3, 1, 5};            /* in front, left, behind, right */
    uint32_t looks = 0;
    for (int k = 0; k < 4; k++)
        if (grid[AT[k]].count && grid[AT[k]].item >= I_SHERD && grid[AT[k]].item < I_SHERD + SHERDS)
            looks |= (uint32_t)(1 + grid[AT[k]].item - I_SHERD) << 4 * k;
    return looks;
}

int vase_wild(int x, int y, int z)
{
    int looks = 0;
    for (int k = 0; k < 4; k++) {
        const uint32_t h = mix(77u + (uint32_t)k, x, y, z);
        looks |= (h % 3 ? 0 : 1 + (int)(h >> 8) % SHERDS) << 4 * k;
    }
    return looks;
}

static Slot wild_thing(uint32_t seed, int x, int y, int z)
{
    static const struct { Item item; uint8_t n; } IN[8] = {{I_COAL, 4}, {I_STICK, 3}, {I_IRON, 2}, {I_ARROW, 6}, {I_BREAD, 2}, {I_AMBER, 1}, {I_TORCH, 3}, {I_CHARGE, 2}};
    const uint32_t h = mix(seed + 78u, x, y, z);
    if (h % 3 == 0)
        return (Slot){0};
    const int k = (int)(h >> 4) % 8;
    return (Slot){.item = IN[k].item, .count = (uint8_t)(1 + (h >> 8) % IN[k].n)};
}

/* the entry of the pot there, made if there is none (with what it came with) */
static Fixture *vase_at(Game *g, int x, int y, int z)
{
    const int realm = g->world.realm;
    int i = fixtures_find(&g->fixtures, realm, x, y, z);
    if (i < 0 && (i = fixtures_add(&g->fixtures, realm, x, y, z)) >= 0)
        g->fixtures.all[i].look = (uint16_t)vase_wild(x, y, z), g->fixtures.all[i].s[0] = wild_thing(g->world.seed, x, y, z);
    if (i < 0)
        game_note(g, "Not enough memory");
    return i < 0 ? 0 : &g->fixtures.all[i];
}

static int vase_use(Game *g, int press)
{
    const Pick *const t = &g->target;
    Slot *const held = &g->inv[g->slot];
    if (!press)
        return 1;
    Fixture *const f = vase_at(g, t->x, t->y, t->z);
    if (!f)
        return 1;
    Slot *const s = &f->s[0];
    if (!held->count) {
        static char note[48];
        if (s->count)
            snprintf(note, sizeof note, "%d %s in it", s->count, item_name(s->item));
        game_note(g, s->count ? note : "It is empty");
    } else if (!s->count) {
        *s = *held, s->count = 1;
        game_use_one(g);
    } else if (s->item == held->item && !s->wear && !held->wear && s->enchant == held->enchant && s->count < item_stack(s->item)) {
        s->count++;
        game_use_one(g);
    } else {
        game_note(g, s->count >= item_stack(s->item) ? "It is full" : "Something else is in it");
        return 1;
    }
    g->changes++;
    hand_do(&g->hand, HAND_PUT);
    return 1;
}

/* ---- loose sand and gravel ---- */

Slot trove_find(uint32_t seed, int where, int x, int y, int z)
{
    /* what, how many at most, how often */
    static const struct { uint16_t item; uint8_t n, often; } IN[FINDS][12] = {
        [FIND_PYRAMID] = {{I_SHERD + 1, 1, 10}, {I_SHERD + 4, 1, 10}, {I_SHERD + 6, 1, 10}, {I_SHERD + 7, 1, 10}, {I_SKULL, 1, 12}, {I_AMBER, 2, 12}, {I_POWDER, 3, 12}, {I_GOLD, 2, 8}, {I_CRYSTAL, 1, 6}, {I_BONES, 3, 10}},
        [FIND_RUINS] = {{I_SHERD, 1, 9}, {I_SHERD + 3, 1, 9}, {I_SHERD + 5, 1, 9}, {I_COAL, 3, 16}, {I_SEEDS, 4, 14}, {I_IRON, 1, 10}, {I_ARROW, 4, 12}, {I_AMBER, 1, 8}, {I_COPPER, 2, 13}},
        [FIND_WRECK] = {{I_SHERD + 2, 1, 22}, {I_SHERD + 3, 1, 6}, {I_COAL, 3, 14}, {I_FEATHER, 2, 12}, {I_GOLD, 2, 12}, {I_AMBER, 2, 12}, {I_SEA_SHARD, 2, 12}, {I_BOTTLE, 1, 10}},
        [FIND_BURIED] = {{I_SHERD, 1, 7}, {I_SHERD + 1, 1, 7}, {I_SHERD + 2, 1, 7}, {I_SHERD + 5, 1, 7}, {I_SHERD + 6, 1, 7}, {I_SHERD + 7, 1, 7}, {I_STRING, 2, 12}, {I_COAL, 2, 12}, {B_WHEAT, 2, 12}, {I_GOLD, 1, 9}, {I_AMBER, 1, 8}, {I_BOOK, 1, 5}}};
    const uint32_t h = mix(seed + 79u, x, y, z);
    int all = 0, k = 0;
    for (int i = 0; i < 12; i++)
        all += IN[where][i].often;
    for (int at = (int)(h % (uint32_t)all); k < 11 && at >= IN[where][k].often; k++)
        at -= IN[where][k].often;
    return (Slot){.item = (Item)IN[where][k].item, .count = (uint8_t)(1 + (h >> 12) % IN[where][k].n)};
}

int trove_brush(Game *g, int press, int dt)
{
    const Pick *const t = &g->target;
    World *const w = &g->world;
    if (game_held(g) != I_BRUSH)
        return 0;
    const Block b = t->hit ? world_get(w, t->x, t->y, t->z) : B_AIR;
    if (!shape_loose(b)) {
        g->brush_ms = 0;
        if (press)
            game_note(g, "Brush sand or gravel that lies loose");
        return 1;
    }
    const int32_t at = (int32_t)WIDX(t->x, t->y, t->z);
    if (at != g->brush_at)
        g->brush_at = at, g->brush_ms = 0;
    const int gravel = b >= S_LOOSE + LOOSE_STEPS, was = g->brush_ms;
    const fix x = FIX(t->x) + FIX_ONE / 2 + t->nx * FIX_FRAC(5, 8), y = FIX(t->y) + FIX_ONE / 2 + t->ny * FIX_FRAC(5, 8), z = FIX(t->z) + FIX_ONE / 2 + t->nz * FIX_FRAC(5, 8);
    g->brush_ms += dt;
    if (press || was / HAND_PUT_MS != g->brush_ms / HAND_PUT_MS) {
        hand_do(&g->hand, HAND_PUT);
        motes_add(&g->motes, M_DUST, x, y, z, FIX_FRAC(3, 10), 50, gravel ? 0x8430 : 0xD655, 3);
    }
    if (g->brush_ms < LOOSE_MS)
        return 1;
    g->brush_ms = 0, g->changes++;
    const int step = (b - S_LOOSE) % LOOSE_STEPS;
    if (step < LOOSE_STEPS - 1) {
        world_edit(w, t->x, t->y, t->z, (Block)(b + 1));
        return 1;
    }
    const int ox = t->x, oy = t->y, oz = t->z;
    world_edit(w, ox, oy, oz, gravel ? B_GRAVEL : B_SAND);
    const Slot s = trove_find(w->seed, worldgen_find(w->seed, w->realm, ox, oz), ox, oy, oz);
    fall(g, &s, ox + t->nx, oy + t->ny, oz + t->nz);
    game_wear_held(g, 1);
    return 1;
}

/* ---- putting up, using and taking away ---- */

int trove_lay(Game *g, int item, int side, int against, int up, const char **note)
{
    const Block b = (Block)item_shape(item);
    const int into = block_soft(world_thing(&g->world, g->target.x, g->target.y, g->target.z));
    const int x = g->target.x + (into ? 0 : g->target.nx), y = g->target.y + (into ? 0 : g->target.ny), z = g->target.z + (into ? 0 : g->target.nz);
    if (shape_skull(b) && (*note = blight_refused(g, x, y, z)) != 0)
        return -1;
    if (shape_skull(b))
        return up < 0 ? -1 : up ? b + side_across(side) : b + 4 + side_across(against);
    return shape_vase(b) ? b + side_across(side) : b;
}

void trove_laid(Game *g, Block b, int x, int y, int z)
{
    if (shape_skull(b))
        blight_called(g, x, y, z);
    if (b == S_BEACON)
        beacon_laid(g, x, y, z);
    if (!shape_vase(b))
        return;
    fixtures_drop(&g->fixtures, fixtures_find(&g->fixtures, g->world.realm, x, y, z));
    const int i = fixtures_add(&g->fixtures, g->world.realm, x, y, z);
    if (i >= 0)
        g->fixtures.all[i].look = (uint16_t)g->home_put.enchant;
}

void trove_lost(Game *g, Block b, int x, int y, int z, int falls)
{
    if (b == S_BEACON)
        beacon_lost(g, x, y, z);
    if (shape_vase(b)) {
        const Fixture *const f = vase_at(g, x, y, z);
        if (f && falls) {
            const Slot pot = {.item = I_VASE, .count = 1, .enchant = f->look};
            const Slot in = f->s[0];
            fall(g, &pot, x, y, z), fall(g, &in, x, y, z);
        }
        fixtures_drop(&g->fixtures, fixtures_find(&g->fixtures, g->world.realm, x, y, z));
    }
}

int trove_use(Game *g, Block b, int press)
{
    if (b == S_BEACON && press)
        beacon_open(g, g->target.x, g->target.y, g->target.z);
    return shape_vase(b) ? vase_use(g, press) : shape_vault(b) || shape_trial(b) ? trials_use(g, b, press) : b == S_BEACON;
}

const char *trove_hint(const Game *g, Block b)
{
    if (shape_vase(b))
        return game_held(g) ? "Enter: put one in" : "Enter: look into it";
    if (b == S_BEACON)
        return "Enter: what it gives";
    if (shape_vault(b) || shape_trial(b))
        return trials_hint(g, b);
    if (shape_loose(b))
        return game_held(g) == I_BRUSH ? "Hold Enter: brush it off" : "Something lies in it. Use a brush";
    return 0;
}
