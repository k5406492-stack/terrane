#include "machines.h"
#include <string.h>
#include "boat.h"
#include "brew.h"
#include "cart.h"
#include "growth.h"

static const int8_t WAY[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, -1, 0}};

static uint32_t roll(Game *g) { return drops_roll(&g->drops); }

/* ---- what holds things ---- */
enum { NOTHING, CHEST, OVEN, STAND };
static int kind_at(const World *w, int x, int y, int z, int *slots)
{
    const Block b = world_get(w, x, y, z);
    *slots = shape_hopper(b) ? HOPPER_SLOTS : shape_dispenser(b) ? DISPENSER_SLOTS : CHEST_SLOTS;
    return b == B_CHEST || shape_twin(b) || shape_hopper(b) || shape_dispenser(b) ? CHEST
         : b == B_FURNACE || b == B_FURNACE_LIT ? OVEN : shape_brewer(b) ? STAND : NOTHING;
}

static int parts_full(const Slot *s, int n, int *any)       /* in 1/64 of a slot */
{
    int sum = 0;
    for (int i = 0; i < n; i++)
        if (s[i].count)
            sum += 64 * s[i].count / item_stack(s[i].item), *any = 1;
    return sum;
}

int machines_full(void *game, int x, int y, int z)
{
    const Game *const g = game;
    const World *const w = &g->world;
    int slots, any = 0, sum = 0;
    const int kind = kind_at(w, x, y, z, &slots);
    if (kind == NOTHING)
        return -1;
    if (kind == OVEN) {
        const int i = furnaces_find(&g->furnaces, w->realm, x, y, z);
        slots = OVEN_SLOTS, sum = i < 0 ? 0 : parts_full(g->furnaces.all[i].s, slots, &any);
    } else if (kind == STAND) {
        const int i = brewers_find(&g->brewers, w->realm, x, y, z);
        slots = BREW_SLOTS, sum = i < 0 ? 0 : parts_full(g->brewers.all[i].s, slots, &any);
    } else {
        Slot s[CHEST_SLOTS];
        const Block b = world_get(w, x, y, z);
        game_chest_things(g, x, y, z, s);
        sum = parts_full(s, slots, &any);
        if (shape_twin(b)) {                                 /* both halves are one */
            const int8_t *const d = SIDE_STEP[(b - S_TWIN) & 3];
            game_chest_things(g, x + d[0], y, z + d[1], s);
            sum += parts_full(s, slots, &any), slots *= 2;
        }
    }
    return any ? 1 + sum * 14 / (64 * slots) : 0;
}

/* One of s into one of the n slots: 1 if there was room. */
static int lay(Slot *to, int n, const Slot *s)
{
    int empty = -1;
    for (int i = 0; i < n; i++) {
        if (!to[i].count)
            empty = empty < 0 ? i : empty;
        else if (to[i].item == s->item && to[i].enchant == s->enchant && to[i].wear == s->wear && to[i].count < item_stack(s->item)) {
            to[i].count++;
            return 1;
        }
    }
    if (empty < 0)
        return 0;
    to[empty] = *s, to[empty].count = 1;
    return 1;
}

static void take_one(Slot *s)
{
    if (!--s->count)
        memset(s, 0, sizeof *s);
}

/* Changed while its screen is open: drawn again. */
static void touched(Game *g, int chest)
{
    g->stir++;
    if (!g->bag_open)
        return;
    if (chest >= 0 && (chest == g->chest || chest == g->chest2)) {
        g->chest_moved = 1, g->bag_drawn = 0;
        if (g->bag_held >= BAG_SLOTS)                       /* what was picked up may have gone */
            g->bag_held = -1;
    } else if (chest < 0 && (g->oven >= 0 || g->stand >= 0)) {
        g->bag_drawn = 0;
        if (g->bag_held >= BAG_SLOTS)
            g->bag_held = -1;
    }
}

/* One of s into what stands at (x, y, z), coming that way: 1 if it went in. */
static int put_in(Game *g, int x, int y, int z, int way, const Slot *s)
{
    int slots;
    World *const w = &g->world;
    const int kind = world_loaded(w, x, z) ? kind_at(w, x, y, z, &slots) : NOTHING;
    if (kind == OVEN) {
        const int slot = way == DIR_DOWN ? OVEN_IN : OVEN_FUEL;
        if (!(slot == OVEN_IN ? item_smelted(s->item) : item_burns(s->item)))
            return 0;
        int i = furnaces_find(&g->furnaces, w->realm, x, y, z);
        i = i < 0 ? furnaces_add(&g->furnaces, w->realm, x, y, z) : i;
        if (i < 0 || !lay(&g->furnaces.all[i].s[slot], 1, s))
            return 0;
        touched(g, -1);
        return 1;
    }
    if (kind == STAND) {
        int i = brewers_find(&g->brewers, w->realm, x, y, z), in = 0;
        i = i < 0 ? brewers_add(&g->brewers, w->realm, x, y, z) : i;
        if (i < 0)
            return 0;
        Slot *const to = g->brewers.all[i].s;
        for (int k = 0; k < BREW_SLOTS && !in; k++)
            if ((way == DIR_DOWN) == (k == BREW_IN) && brewer_takes(k, s->item) && !(k < BREW_BOTTLES && to[k].count))
                in = lay(&to[k], 1, s);
        if (in)
            touched(g, -1);
        return in;
    }
    if (kind == NOTHING)
        return 0;
    const Block b = world_get(w, x, y, z);
    int i = game_keep_chest(g, x, y, z), in = i >= 0 && lay(g->chests.all[i].s, slots, s);
    if (!in && shape_twin(b)) {
        const int8_t *const d = SIDE_STEP[(b - S_TWIN) & 3];
        i = game_keep_chest(g, x + d[0], y, z + d[1]);
        in = i >= 0 && lay(g->chests.all[i].s, slots, s);
    }
    if (in)
        touched(g, i);
    return in;
}

/* ---- hoppers ---- */
/* One out of from's n slots into the hopper's things. */
static int draw_out(Slot *hopper, Slot *from, int n)
{
    for (int i = 0; i < n; i++)
        if (from[i].count && lay(hopper, HOPPER_SLOTS, &from[i])) {
            take_one(&from[i]);
            return 1;
        }
    return 0;
}

/* What lies over the hopper kept as number `mine`, into it: 1 if something came. */
static int draw_in(Game *g, int mine, int x, int y, int z)
{
    int slots, got = 0;
    World *const w = &g->world;
    const int kind = y + 1 < WORLD_H ? kind_at(w, x, y + 1, z, &slots) : NOTHING;
    if (kind == OVEN) {
        const int i = furnaces_find(&g->furnaces, w->realm, x, y + 1, z);
        Slot *const s = i < 0 ? 0 : g->furnaces.all[i].s;
        got = s && (draw_out(g->chests.all[mine].s, &s[OVEN_OUT], 1) ||
                    (s[OVEN_FUEL].item == I_BUCKET && draw_out(g->chests.all[mine].s, &s[OVEN_FUEL], 1)));
        if (got)
            touched(g, -1);
    } else if (kind == STAND) {                              /* what is brewed (not water, and not in the middle of it) */
        const int i = brewers_find(&g->brewers, w->realm, x, y + 1, z);
        Brewer *const o = i < 0 ? 0 : &g->brewers.all[i];
        for (int k = 0; k < BREW_BOTTLES && o && !o->ms && !got; k++)
            got = o->s[k].item != I_POTION + BREW_WATER && draw_out(g->chests.all[mine].s, &o->s[k], 1);
        if (got)
            touched(g, -1);
    } else if (kind == CHEST) {
        const Block b = world_get(w, x, y + 1, z);
        const int8_t *const d = SIDE_STEP[shape_twin(b) ? (b - S_TWIN) & 3 : 0];
        for (int half = 0; half <= shape_twin(b) && !got; half++) {
            const int i = game_keep_chest(g, x + half * d[0], y + 1, z + half * d[1]);
            got = i >= 0 && draw_out(g->chests.all[mine].s, g->chests.all[i].s, slots);
            if (got)
                touched(g, i);
        }
    } else {                                                 /* off the ground: all of a heap that there is room for */
        for (int i = 0; i < DROPS_MAX; i++) {
            Drop *const o = &g->drops.d[i];
            if (!o->alive || !o->s.count || o->realm != w->realm || FLOOR(o->x) != x || FLOOR(o->z) != z ||
                o->y < FIX(y) + FIX_ONE / 2 || o->y >= FIX(y + 2))
                continue;
            while (o->s.count && lay(g->chests.all[mine].s, HOPPER_SLOTS, &o->s))
                o->s.count--, got = 1;
            o->alive = o->s.count > 0;
        }
    }
    if (got)
        touched(g, mine);
    return got;
}

static void hopper(Game *g, int x, int y, int z, int way)
{
    if (spark_at(&g->world, x, y, z))
        return;
    int mine = chests_find(&g->chests, g->world.realm, x, y, z);
    if (mine < 0)
        mine = game_keep_chest(g, x, y, z);
    if (mine < 0)
        return;
    const int8_t *const d = WAY[way];
    for (int i = 0; i < HOPPER_SLOTS; i++) {
        const Slot s = g->chests.all[mine].s[i];
        if (s.count && put_in(g, x + d[0], y + d[1], z + d[2], way, &s)) {
            take_one(&g->chests.all[mine].s[i]);
            touched(g, mine);
            break;
        }
    }
    draw_in(g, mine, x, y, z);
}

/* ---- dispensers and droppers ---- */
static int yaw_of(int way) { return way == SIDE_W ? DEG(270) : way == SIDE_E ? DEG(90) : way == SIDE_N ? DEG(180) : 0; }

/* Slot s, one of the dispenser's: used on the cell (x, y, z) before it. 1: seen to (it is used up, or changed);
 * 0: it just drops out. 2: nothing it could do, it stays in. */
static int used(Game *g, Slot *s, int x, int y, int z, int way, fix mx, fix my, fix mz)
{
    World *const w = &g->world;
    const int8_t *const d = WAY[way];
    const Block b = world_get(w, x, y, z);
    const int open = !block_firm(b) || block_soft(b);
    const int item = s->item;
    if (item == I_ARROW) {
        arrows_shoot(&g->arrows, mx, my, mz, yaw_of(way), way == DIR_UP ? DEG(85) : way == DIR_DOWN ? -DEG(85) : DEG(4), 160, 5, 0);
        take_one(s);
        return 1;
    }
    if (item_splash(item)) {
        brew_lob(g, s, mx, my, mz, FIX(8) * d[0], FIX(8) * d[1] + FIX(2), FIX(8) * d[2]);
        take_one(s);
        return 1;
    }
    if (item == I_WATER_BUCKET || item == I_LAVA_BUCKET) {
        if (!open)
            return 2;
        s->item = I_BUCKET;
        game_pour(g, item == I_LAVA_BUCKET ? B_LAVA : B_WATER, x, y, z);
        return 1;
    }
    if (item == I_BUCKET) {
        if (b != B_WATER && b != B_LAVA)
            return 0;
        world_edit(w, x, y, z, B_AIR), water_opened(&g->water, w, x, y, z), g->changes++;
        Slot full = {.item = b == B_LAVA ? I_LAVA_BUCKET : I_WATER_BUCKET, .count = 1};
        if (s->count == 1) {
            *s = full;
        } else {
            take_one(s);
            drops_thing(&g->drops, &full, mx, my, mz);
        }
        return 1;
    }
    if (item == I_LIGHTER) {
        game_light(g, x, y, z, x + d[0], y + d[1], z + d[2]);
        slot_wear(s, 1, roll(g));
        return 1;
    }
    if (item == B_KEG && open && falls_keg(&g->falls, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2, KEG_MS)) {
        take_one(s);
        return 1;
    }
    if (item == I_BONES) {
        if (!game_feed(g, x, y, z, 0))
            return 2;
        take_one(s);
        return 1;
    }
    if ((item == I_BOAT && boats_lay(g, x, y, z, yaw_of(way))) || (item == I_CART && carts_lay(g, x, y, z, yaw_of(way)))) {
        take_one(s);
        return 1;
    }
    if (item == I_SHEARS) {
        for (int i = 0; i < ANIMALS_MAX; i++) {
            const Animal *const a = &g->animals.a[i];
            if (!a->alive || a->realm != w->realm || FLOOR(a->x) != x || FLOOR(a->z) != z || a->y < FIX(y - 1) || a->y > FIX(y + 1))
                continue;
            const int wool = animals_shear(&g->animals, i);
            if (!wool)
                continue;
            drops_item(&g->drops, wool, 1 + (int)(roll(g) % 3), a->x, a->y + FIX_ONE / 2, a->z);
            slot_wear(s, 1, roll(g));
            return 1;
        }
        return 2;
    }
    return 0;
}

/* A new spark at a dispenser or a dropper: a thing goes, any of those in it. */
static void fire(Game *g, int x, int y, int z, Block b)
{
    const int way = (b - S_DISPENSER) % 6, i = chests_find(&g->chests, g->world.realm, x, y, z);
    const int8_t *const d = WAY[way];
    int n = 0, at = -1;
    if (i < 0)
        return;
    for (int k = 0; k < DISPENSER_SLOTS; k++)
        if (g->chests.all[i].s[k].count && roll(g) % (uint32_t)++n == 0)
            at = k;
    const int fx = x + d[0], fy = y + d[1], fz = z + d[2];
    if (at < 0 || (unsigned)fy >= WORLD_H || !world_loaded(&g->world, fx, fz))
        return;
    const fix out = FIX_ONE * 7 / 10, mx = FIX(x) + FIX_ONE / 2 + d[0] * out, mz = FIX(z) + FIX_ONE / 2 + d[2] * out;
    const fix my = FIX(y) + FIX_ONE / 2 + d[1] * out - (d[1] ? 0 : FIX_ONE / 8);
    Slot *const s = &g->chests.all[i].s[at];
    int does = 0;
    if (shape_dropper(b)) {
        const Slot one = *s;                                 /* (into what stands before it, if that holds things) */
        int slots;
        if (kind_at(&g->world, fx, fy, fz, &slots) != NOTHING) {
            if (!put_in(g, fx, fy, fz, way, &one))
                return;
            take_one(&g->chests.all[i].s[at]);
            touched(g, i);
            return;
        }
    } else {
        does = used(g, s, fx, fy, fz, way, mx, my, mz);
    }
    if (does == 2)
        return;
    if (!does) {
        Slot one = *s;
        one.count = 1;
        if (world_in_solid(&g->world, mx, my, mz) && block_solid(world_get(&g->world, fx, fy, fz)))
            return;                                          /* (a wall before it) */
        const fix aside = (fix)(roll(g) % (FIX_ONE / 2)) - FIX_ONE / 4;
        drops_toss(&g->drops, &one, mx, my, mz, FIX(2) * d[0] + (d[0] ? 0 : aside), d[1] * FIX_ONE / 2, FIX(2) * d[2] + (d[2] ? 0 : aside));
        take_one(s);
    }
    chips_puff(&g->chips, mx, my, mz, FIX_ONE / 6, 170, 170, 175, 3);
    touched(g, i);
}

void machines_update(Game *g, int dt_ms)
{
    const SparkOut *const out = &g->spark.out;
    for (int i = 0; i < out->n_fire; i++)
        fire(g, out->fire[i].at.x, out->fire[i].at.y, out->fire[i].at.z, out->fire[i].block);
    if (!g->spark.n_hopper || (g->hopper_ms += dt_ms) < HOPPER_MS)
        return;
    g->hopper_ms = g->hopper_ms - HOPPER_MS < HOPPER_MS ? g->hopper_ms - HOPPER_MS : 0;
    /* (every other time from the other end, so that a line of them runs as fast either way) */
    for (int k = 0; k < g->spark.n_hopper; k++) {
        const SparkCell c = g->spark.hopper[g->hopper_turn ? g->spark.n_hopper - 1 - k : k];
        const Block b = world_get(&g->world, c.x, c.y, c.z);
        if (shape_hopper(b))
            hopper(g, c.x, c.y, c.z, b - S_HOPPER == 4 ? DIR_DOWN : b - S_HOPPER);
    }
    g->hopper_turn ^= 1;
}
