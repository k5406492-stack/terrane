#include "home.h"
#include "game.h"
#include "bag.h"
#include "trove.h"
#include "wilds.h"
#include <string.h>

static const uint8_t RIGHT_OF[4] = {[SIDE_W] = SIDE_S, [SIDE_E] = SIDE_N, [SIDE_N] = SIDE_W, [SIDE_S] = SIDE_E};     /* of who looks that way (yaw 0 is south, and turns to the east) */

static Block get(const World *w, int x, int y, int z) { return world_get(w, x, y, z); }
static Block beside(const World *w, int x, int y, int z, int side) { return world_get(w, x + SIDE_STEP[side][0], y, z + SIDE_STEP[side][1]); }

int item_composts(int i)
{
    if (i == I_SEEDS || i == I_SEAGRASS || i == I_BERRIES || i == I_GLOW_BERRIES || i == I_KELP || i == I_DRIED_KELP || i == B_LEAVES || i == B_NEEDLES || i == B_PALE_LEAVES ||
        i == B_SAVANNA_LEAVES || i == B_RAIN_LEAVES || (i >= I_SAPLING && i < I_SAPLING + 5) || i == I_BLOSSOM_SAPLING || i == I_DARK_SAPLING || i == I_ROOTS)
        return 30;
    if (i == B_THORN || i == I_MELON_SLICE || i == B_REEDS)
        return 50;
    if (i == I_APPLE || i == I_CARROT || i == I_POTATO || i == B_WHEAT || (i >= I_PLANT && i < I_PLANT + PLANTS) || i == I_WHITE_FLOWER || i == I_BLUE_FLOWER || i == ITEM_OF(B_MELON) || i == B_PUMPKIN ||
        i == I_WART || i == I_LICHEN)
        return 65;
    return i == I_BREAD || i == I_BAKED_POTATO || i == ITEM_OF(B_HAY) ? 85 : i == I_PIE ? 100 : 0;
}

/* what a pot's plant is as an item */
static int plant_item(Block plant)
{
    if (!plant || !block_shaped(plant))
        return plant;
    for (int i = ITEM_FIRST; i < I_NEW_END; i++)
        if (item_valid(i) && item_shape(i) == plant)
            return i;
    return 0;
}

static int firm(const World *w, int x, int y, int z) { return block_solid(get(w, x, y, z)); }

int home_stands(const World *w, Block b, int x, int y, int z)
{
    if (shape_wilds(b))
        return wilds_stands(w, b, x, y, z);
    if (shape_trove(b))
        return 1;
    const Block under = get(w, x, y - 1, z);
    if (shape_hang(b) || shape_paint(b)) {
        const Block on = beside(w, x, y, z, (b - S_HANG) & 3);
        return block_solid(on) && (!block_shaped(on) || shape_slab(on) || shape_stairs(on));
    }
    if (shape_banner(b)) {
        const int k = b - S_BANNER, upper = k & 4;
        if (get(w, x, upper ? y - 1 : y + 1, z) != b + (upper ? -4 : 4))
            return 0;
        return k & 8 ? !upper || block_solid(beside(w, x, y, z, side_across(k & 3))) : upper || block_solid(under);
    }
    if (shape_stand(b)) {
        const int upper = (b - S_STAND) & 2;
        return get(w, x, upper ? y - 1 : y + 1, z) == b + (upper ? -2 : 2) && (upper || block_solid(under));
    }
    if (shape_rug(b))
        return under != B_AIR;
    if (b == S_STALK || b == S_BLOOM) {
        if (under == S_STALK || under == B_PALE_STONE)
            return 1;
        int by = 0;
        for (int s = 0; s < 4; s++) {
            const Block n = beside(w, x, y, z, s);
            if (n == S_STALK && (b == S_BLOOM || get(w, x + SIDE_STEP[s][0], y - 1, z + SIDE_STEP[s][1]) == S_STALK || get(w, x + SIDE_STEP[s][0], y - 1, z + SIDE_STEP[s][1]) == B_PALE_STONE))
                by++;
        }
        return b == S_BLOOM ? by == 1 && !under : by > 0;
    }
    return 1;
}

/* could it (or a piece of it) go there? */
static int is_free(const Game *g, int x, int y, int z)
{
    const Block b = get(&g->world, x, y, z);
    return y < WORLD_H && y >= world_lowest(&g->world) && world_loaded(&g->world, x, z) && (!b || block_soft(b));
}

int home_lay(Game *g, int item, int x, int y, int z, int side, int against, int up, const char **note)
{
    if (shape_wilds((Block)item_shape(item)))
        return wilds_lay(g, item, side, against, up, note);
    if (shape_trove((Block)item_shape(item)))
        return trove_lay(g, item, side, against, up, note);
    World *const w = &g->world;
    int b = item_shape(item);
    if (shape_lectern((Block)b)) {
        b += side_across(side);
    } else if (shape_hang((Block)b) || shape_paint((Block)b)) {
        if (up || !home_stands(w, (Block)(b + against), x, y, z)) {
            *note = shape_hang((Block)b) ? "A frame hangs on a wall" : "A painting hangs on a wall";
            return -1;
        }
        b += against;
    } else if (shape_banner((Block)b)) {
        if (up < 0)
            return -1;
        if (up) {
            b += side_across(side);
            if (!firm(w, x, y - 1, z) || !is_free(g, x, y + 1, z)) {
                *note = "No room for a banner";
                return -1;
            }
            world_edit(w, x, y + 1, z, (Block)(b + 4));
            return b;
        }
        b += 8 + side_across(against);
        if (!block_solid(beside(w, x, y, z, against)) || !is_free(g, x, y - 1, z)) {
            *note = "It needs room to hang down";
            return -1;
        }
        world_edit(w, x, y - 1, z, (Block)b);              /* (its lower half: the one that keeps its looks) */
        return b + 4;
    } else if (shape_stand((Block)b)) {
        b += side < SIDE_N;
        if (up < 0 || !firm(w, x, y - 1, z) || !is_free(g, x, y + 1, z)) {
            *note = "It stands on the ground, two blocks high";
            return -1;
        }
        world_edit(w, x, y + 1, z, (Block)(b + 2));
    } else if (shape_rod((Block)b)) {
        b += up > 0 ? DIR_UP : up < 0 ? DIR_DOWN : side_across(against);
    } else if (b == S_BLOOM && !home_stands(w, S_BLOOM, x, y, z)) {
        *note = "It grows on pale stone, or on its own stalk";
        return -1;
    }
    return b;
}

/* the lowest number no box has yet */
static int box_number(const Game *g)
{
    for (int k = 1; k <= BOX_MOST; k++)
        if (chests_find(&g->chests, REALM_SURFACE, k, BOX_Y, 0) < 0)
            return k;
    return 0;
}

/* where piece k of painting p lies from its lower left one */
static void piece_at(int p, int k, int side, int *dx, int *dy, int *dz)
{
    const int i = k % PAINTING[p].w, j = PAINTING[p].h - 1 - k / PAINTING[p].w, to = RIGHT_OF[side];
    *dx = i * SIDE_STEP[to][0], *dy = j, *dz = i * SIDE_STEP[to][1];
}

static void hang_painting(Game *g, Block b, int x, int y, int z)
{
    World *const w = &g->world;
    const int side = b - S_PAINT;
    int can[PAINTINGS], n = 0, most = 0, dx, dy, dz;
    for (int p = 0; p < PAINTINGS; p++) {
        const int size = PAINTING[p].w * PAINTING[p].h;
        int fits = 1;
        for (int k = 0; k < size && fits; k++) {
            piece_at(p, k, side, &dx, &dy, &dz);
            fits = (!dx && !dy && !dz) || (y + dy < WORLD_H && world_loaded(w, x + dx, z + dz) && !get(w, x + dx, y + dy, z + dz) && home_stands(w, b, x + dx, y + dy, z + dz));
        }
        if (!fits || size < most)
            continue;
        n = size > most ? 0 : n, most = size;
        can[n++] = p;
    }
    const int p = can[game_rnd(g) % (uint32_t)n];
    for (int k = 0; k < most; k++) {
        piece_at(p, k, side, &dx, &dy, &dz);
        if (dx || dy || dz)
            world_edit(w, x + dx, y + dy, z + dz, b);
        const int i = fixtures_add(&g->fixtures, w->realm, x + dx, y + dy, z + dz);
        if (i >= 0)
            g->fixtures.all[i].look = (uint16_t)(PAINTING[p].first + k);
    }
}

void home_laid(Game *g, Block b, int item, int x, int y, int z)
{
    if (shape_trove(b))
        trove_laid(g, b, x, y, z);
    if (!shape_home(b) || shape_trove(b) || shape_wilds(b))
        return;
    const uint32_t box = g->home_put.enchant;
    const int wear = g->home_put.wear;
    if (shape_box(b)) {
        const int i = box ? chests_find(&g->chests, REALM_SURFACE, (int)box, BOX_Y, 0) : -1;
        int realm = g->world.realm, at = y;
        realm = one_realm(realm, &at);
        if (i >= 0)
            g->chests.all[i].x = x, g->chests.all[i].y = (uint8_t)at, g->chests.all[i].z = z, g->chests.all[i].realm = (uint8_t)realm;
        return;
    }
    if (!shape_fixture(b))
        return;
    if (shape_banner(b) && (b - S_BANNER) & 4)       /* (on a wall it is put up by its upper half) */
        y--;
    fixtures_drop(&g->fixtures, fixtures_find(&g->fixtures, g->world.realm, x, y, z));
    if (shape_paint(b)) {
        hang_painting(g, b, x, y, z);
        return;
    }
    const int i = fixtures_add(&g->fixtures, g->world.realm, x, y, z);
    if (i >= 0 && shape_banner(b))
        g->fixtures.all[i].look = (uint16_t)((item - I_BANNER) | (wear & 63) << 3);
}

static void fall_slot(Game *g, const Slot *s, int x, int y, int z)
{
    if (s->count)
        drops_thing(&g->drops, s, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2);
}
static void fall_item(Game *g, int item, int n, int x, int y, int z)
{
    if (item)
        drops_item(&g->drops, item, n, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2);
}

void home_lost(Game *g, Block b, int x, int y, int z, int fall)
{
    if (shape_wilds(b)) {
        wilds_lost(g, b, x, y, z, fall);
        return;
    }
    if (shape_trove(b)) {
        trove_lost(g, b, x, y, z, fall);
        return;
    }
    World *const w = &g->world;
    if (shape_box(b)) {
        int i = chests_find(&g->chests, w->realm, x, y, z), full = 0;
        if (i >= 0 && (g->chest == i || g->chest2 == i)) {
            bag_close(g);
            i = chests_find(&g->chests, w->realm, x, y, z);
        }
        for (int k = 0; i >= 0 && k < CHEST_SLOTS; k++)
            full |= g->chests.all[i].s[k].count;
        const int number = full ? box_number(g) : 0;
        if (number)
            g->chests.all[i].x = number, g->chests.all[i].y = BOX_Y, g->chests.all[i].z = 0, g->chests.all[i].realm = REALM_SURFACE;
        else
            chests_drop(&g->chests, i);
        if (fall || number)              /* (a full one falls in creative mode too: what is in it isn't lost) */
            fall_slot(g, &(Slot){.item = (Item)(I_BOX + b - S_BOX), .count = 1, .enchant = (uint32_t)number & 0xFFFFFF}, x, y, z);
        return;
    }
    if (b == S_COMPOSTER + 8 && fall)
        fall_item(g, I_BONES, 1, x, y, z);
    if (shape_pot(b) && fall)
        fall_item(g, plant_item(pot_plant(b - S_POT)), 1, x, y, z);
    if (!shape_fixture(b))
        return;
    if ((shape_banner(b) && (b - S_BANNER) & 4) || (shape_stand(b) && (b - S_STAND) & 2))
        y--;
    const int look = fixture_look(&g->fixtures, w->realm, x, y, z, shape_banner(b) ? S_BANNER : shape_stand(b) ? S_STAND : b), i = fixtures_find(&g->fixtures, w->realm, x, y, z);
    if (shape_banner(b) && fall)
        fall_slot(g, &(Slot){.item = (Item)(I_BANNER + (look & 7) % 6), .count = 1, .wear = (uint16_t)(look >> 3 & 63)}, x, y, z);
    if (shape_paint(b) && i >= 0) {          /* all of it comes down */
        int p = PAINTINGS - 1, dx, dy, dz, bx, by, bz;
        while (p > 0 && PAINTING[p].first > look)
            p--;
        const int side = b - S_PAINT, me = look - PAINTING[p].first;
        piece_at(p, me, side, &bx, &by, &bz);
        fixtures_drop(&g->fixtures, i);
        for (int k = 0; k < PAINTING[p].w * PAINTING[p].h; k++) {
            piece_at(p, k, side, &dx, &dy, &dz);
            const int px = x + dx - bx, py = y + dy - by, pz = z + dz - bz, o = fixtures_find(&g->fixtures, w->realm, px, py, pz);
            if (k == me || o < 0 || g->fixtures.all[o].look != PAINTING[p].first + k || get(w, px, py, pz) != b)
                continue;
            fixtures_drop(&g->fixtures, o);
            world_edit(w, px, py, pz, B_AIR);
        }
        return;
    }
    if (i < 0 && shape_hang(b) && look && fall)
        fall_item(g, look & 1023, 1, x, y, z);
    for (int k = 0; k < FIXTURE_SLOTS && i >= 0 && fall; k++)
        fall_slot(g, &g->fixtures.all[i].s[k], x, y, z);
    fixtures_drop(&g->fixtures, i);
}

/* the entry of what is at the target (its lower half's), made if there is none */
static Fixture *entry(Game *g, Block b)
{
    const Pick *t = &g->target;
    const int y = t->y - ((shape_banner(b) && (b - S_BANNER) & 4) || (shape_stand(b) && (b - S_STAND) & 2));
    int i = fixtures_find(&g->fixtures, g->world.realm, t->x, y, t->z);
    if (i < 0) {
        const int look = fixture_look(&g->fixtures, g->world.realm, t->x, t->y, t->z, b);
        i = fixtures_add(&g->fixtures, g->world.realm, t->x, y, t->z);
        if (i >= 0 && shape_hang(b) && look)
            g->fixtures.all[i].s[0] = (Slot){.item = (Item)(look & 1023), .count = 1};
        else if (i >= 0)
            g->fixtures.all[i].look = (uint16_t)look;
    }
    if (i < 0)
        game_note(g, "Not enough memory");
    return i < 0 ? 0 : &g->fixtures.all[i];
}

/* one of what you hold goes there */
static void hand_over(Game *g, Slot *to)
{
    *to = g->inv[g->slot], to->count = 1;
    game_use_one(g);
}

/* a thing back into your hand, or your bag, or before your feet */
static void hand_back(Game *g, Slot *s)
{
    Slot *const held = &g->inv[g->slot];
    if (!held->count)
        *held = *s;
    else
        inv_put(g->inv, s);
    if (s->count && s != held && held->item != s->item)
        fall_slot(g, s, FLOOR(g->player.x), FLOOR(g->player.y), FLOOR(g->player.z));
    memset(s, 0, sizeof *s);
}

static void done(Game *g)
{
    g->changes++;
    hand_do(&g->hand, HAND_PUT);
}

static int use_stand(Game *g, Block b, int item)
{
    Slot *const held = &g->inv[g->slot];
    const int part = item_clad(item) ? item_worn(item) - 1 : -1;
    Fixture *const f = entry(g, b);
    if (!f)
        return 1;
    if (part >= 0) {                         /* on with it; what was there is yours */
        const Slot was = f->s[part];
        f->s[part] = *held, f->s[part].count = 1;
        if (g->mode == MODE_SURVIVAL)
            *held = was;
        done(g);
        return 1;
    }
    static const uint8_t TAKES[2][4] = {{2, 3, 1, 0}, {0, 1, 2, 3}};
    for (int k = 0; k < 4; k++) {
        Slot *const s = &f->s[TAKES[(b - S_STAND) >> 1 & 1][k]];
        if (!s->count)
            continue;
        if (g->mode == MODE_SURVIVAL || !held->count)
            hand_back(g, s);
        memset(s, 0, sizeof *s);
        done(g);
        return 1;
    }
    return !item;
}

static int use_fire(Game *g, Block b, int item)
{
    const Pick *t = &g->target;
    const fix x = FIX(t->x) + FIX_ONE / 2, y = FIX(t->y) + FIX_ONE / 2, z = FIX(t->z) + FIX_ONE / 2;
    int level;
    if (b == S_CAMPFIRE + 1) {
        if (item != I_LIGHTER)
            return 0;
        world_edit(&g->world, t->x, t->y, t->z, S_CAMPFIRE);
        game_wear_held(g, 1);
        done(g);
        return 1;
    }
    if (item == I_WATER_BUCKET || item_tool(item, &level) == TOOL_SPADE) {
        world_edit(&g->world, t->x, t->y, t->z, S_CAMPFIRE + 1);
        motes_add(&g->motes, M_SMOKE, x, y, z, FIX_ONE / 3, 60, 0, 8);
        done(g);
        return 1;
    }
    int raw = 0;
    for (int k = 0; k < FIRE_FOODS; k++)
        raw |= FIRE_FOOD[k] == item && item_smelted(item);
    if (!raw)
        return 0;
    Fixture *const f = entry(g, b);
    for (int k = 0; f && k < FIXTURE_SLOTS; k++)
        if (!f->s[k].count) {
            hand_over(g, &f->s[k]);
            f->ms[k] = 0, f->fire = 1;
            done(g);
            return 1;
        }
    if (f)
        game_note(g, "No room over the fire");
    return 1;
}

int home_use(Game *g, Block b, int press)
{
    if (shape_wilds(b))
        return wilds_use(g, b, press);
    if (shape_trove(b))
        return trove_use(g, b, press);
    static const char *const TIPS[] = {
        "\"A cat by the door keeps puffcaps out\"", "\"Wool hears nothing and tells nothing\"", "\"Folk learn a trade from the table they work at\"",
        "\"Feed the composter, feed the field\"", "\"Sand falls. Gravel falls. So may you\"", "\"A bell calls them in, a raid sends them running\"",
        "\"The violet towers stand beyond the ring\"", "\"In the dark below, walk softly\""};
    const Pick *t = &g->target;
    const int item = game_held(g);
    if (shape_composter(b)) {
        const int full = b - S_COMPOSTER, chance = item_composts(item);
        if (full == 8) {
            if (press) {
                fall_item(g, I_BONES, 1, t->x, t->y + 1, t->z);
                world_edit(&g->world, t->x, t->y, t->z, S_COMPOSTER);
                done(g);
            }
            return 1;
        }
        if (!chance)
            return 0;
        if (press) {
            if (!full || (int)(game_rnd(g) >> 8) % 100 < chance) {
                world_edit(&g->world, t->x, t->y, t->z, (Block)(b + 1 + (full == 6)));
                motes_add(&g->motes, M_DUST, FIX(t->x) + FIX_ONE / 2, FIX(t->y + 1), FIX(t->z) + FIX_ONE / 2, FIX_ONE / 3, 60, 0x4D05, 5);
            }
            game_use_one(g);
            done(g);
        }
        return 1;
    }
    if (shape_lectern(b)) {
        if (press)
            game_note(g, TIPS[(uint32_t)(t->x * 7 + t->z * 13 + (int)g->days) % (sizeof TIPS / sizeof *TIPS)]), hand_do(&g->hand, HAND_PUT);
        return 1;
    }
    if (shape_pot(b)) {
        const int is = b - S_POT, new = item == B_THORN ? pot_of(B_THORN) : pot_of((Block)item_shape(item));
        if (!is && !new)
            return 0;
        if (press && is) {
            Slot s = {.item = (Item)plant_item(pot_plant(is)), .count = 1};
            if (g->mode == MODE_SURVIVAL)
                inv_put(g->inv, &s), fall_slot(g, &s, t->x, t->y, t->z);
            world_edit(&g->world, t->x, t->y, t->z, S_POT);
            done(g);
        } else if (press) {
            world_edit(&g->world, t->x, t->y, t->z, (Block)(S_POT + new));
            game_use_one(g);
            done(g);
        }
        return 1;
    }
    if (shape_hang(b)) {
        const int there = fixture_look(&g->fixtures, g->world.realm, t->x, t->y, t->z, b);
        if (press && (there || item)) {
            Fixture *const f = entry(g, b);
            if (f && f->s[0].count)
                f->look = (uint16_t)((f->look + 1) & 3), done(g);
            else if (f)
                hand_over(g, &f->s[0]), f->look = 0, done(g);
        }
        return 1;
    }
    if (shape_banner(b)) {
        const int dye = item_dye(item);
        if (!dye || (fixture_look(&g->fixtures, g->world.realm, t->x, t->y, t->z, b) >> 3 & 63) == RAIDERS_BANNER)
            return 0;
        Fixture *const f = press ? entry(g, b) : 0;
        if (f) {
            const int pattern = f->look >> 3 & 7, was = f->look >> 6 & 7, new = !pattern ? 1 : was != dye - 1 ? pattern : pattern % (BANNER_PATTERNS - 1) + 1;
            f->look = (uint16_t)((f->look & 7) | new << 3 | (dye - 1) << 6);
            game_use_one(g);
            done(g);
        }
        return 1;
    }
    if (shape_box(b)) {                                  /* dyed as it stands; what is in it stays */
        const int dye = item_dye(item);
        if (!dye || dye - 1 == b - S_BOX)
            return 0;
        if (press)
            world_edit(&g->world, t->x, t->y, t->z, (Block)(S_BOX + dye - 1)), game_use_one(g), done(g);
        return 1;
    }
    if (shape_stand(b))
        return press ? use_stand(g, b, item) : item_clad(item) > 0 || !item;
    if (shape_campfire(b))
        return press && use_fire(g, b, item);
    return 0;
}

const char *home_hint(const Game *g, Block b)
{
    if (shape_wilds(b))
        return wilds_hint(g, b);
    if (shape_trove(b))
        return trove_hint(g, b);
    const int item = game_held(g);
    if (shape_composter(b))
        return b == S_COMPOSTER + 8 ? "Enter: take the bone meal" : item_composts(item) ? "Enter: put it in" : 0;
    if (shape_lectern(b))
        return "Enter: read";
    if (b == S_CUTTER)
        return "Enter: cut stone";
    if (shape_smoker(b))
        return "Enter: use the smoker";
    if (b == S_SMITHING || b == S_MAPPING)
        return "Enter: make things";
    if (shape_box(b))
        return "Enter: open the box";
    if (shape_pot(b))
        return b > S_POT ? "Enter: take it out" : pot_of(item == B_THORN ? B_THORN : (Block)item_shape(item)) ? "Enter: plant it" : 0;
    if (shape_hang(b))
        return fixture_look(&g->fixtures, g->world.realm, g->target.x, g->target.y, g->target.z, b) ? "Enter: turn it" : item ? "Enter: put it in" : 0;
    if (shape_banner(b))
        return item_dye(item) ? "Enter: paint a pattern" : 0;
    if (shape_stand(b))
        return item_clad(item) ? "Enter: put it on the stand" : fixture_look(&g->fixtures, g->world.realm, g->target.x, g->target.y, g->target.z, b) ? "Enter: take it off" : 0;
    if (b == S_CAMPFIRE)
        return item_food(item) && item_smelted(item) ? "Enter: cook it" : 0;
    return b == S_CAMPFIRE + 1 && item == I_LIGHTER ? "Enter: light it" : 0;
}

void home_update(Game *g, int dt)
{
    World *const w = &g->world;
    for (int i = 0; i < g->fixtures.n; i++) {
        Fixture *const f = &g->fixtures.all[i];
        if (!f->fire)
            continue;
        int y = f->y, there = y;
        if (f->realm != w->realm && deep_twin(f->realm, f->y, &there) == w->realm)
            y = there;
        else if (f->realm != w->realm)
            continue;
        if (!world_loaded(w, f->x, f->z))
            continue;
        const Block b = get(w, f->x, y, f->z);
        f->fire = shape_campfire(b) && (f->s[0].count || f->s[1].count || f->s[2].count || f->s[3].count);
        for (int k = 0; k < FIXTURE_SLOTS && b == S_CAMPFIRE; k++) {
            if (!f->s[k].count)
                continue;
            const int ms = f->ms[k] + dt;
            f->ms[k] = (uint16_t)(ms > FIRE_COOKS_MS ? FIRE_COOKS_MS : ms);
            if (ms < FIRE_COOKS_MS)
                continue;
            const int out = item_smelted(f->s[k].item);
            fall_item(g, out ? out : f->s[k].item, 1, f->x, y + 1, f->z);
            memset(&f->s[k], 0, sizeof f->s[k]), f->ms[k] = 0;
            g->changes++;
        }
    }
    g->fire_rest = g->fire_rest > dt ? g->fire_rest - dt : 0;
    const Player *const p = &g->player;
    if (!g->fire_rest && p->on_ground && get(w, FLOOR(p->x), FLOOR(p->y - FIX_ONE / 32), FLOOR(p->z)) == S_CAMPFIRE && !fx_on(&g->fx, FX_FIRE)) {
        game_hurt(g, 1, HURT_FIRE);
        g->fire_rest = 500;
    }
}
