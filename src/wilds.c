#include "wilds.h"
#include <string.h>
#include "draw.h"
#include "game.h"
#include "gait.h"
#include "worldgen.h"

#define LOOK_MS 1000
#define SEEK_MS 60                        /* a cell of the trees' grid each time */
#define CELL 6                            /* (worldgen.c, TREE_CELL) */
#define CELLS 9                           /* cells each way round you that are looked through */
#define HEARTS_ONE_IN 9
#define NESTS_ONE_IN 14                   /* (in a meadow, where trees are few: 2) */
#define RESIN_MS 4000

static uint32_t rnd(Wilds *v)
{
    uint32_t x = v->rng ? v->rng : 0x51F15EEDu;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return v->rng = x;
}

static int floordiv(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

int wilds_picks(uint32_t seed, int cx, int cz, int one_in)
{
    uint32_t h = seed ^ 0x6E617264u ^ (uint32_t)cx * 0x9E3779B1u ^ (uint32_t)cz * 0x85EBCA77u;
    h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12, h *= 0x297A2D39u, h ^= h >> 15;
    return h % (uint32_t)one_in == 0;
}

static int mine(const World *w, int x, int y, int z) { return world_edited(w, x, y, z); }

/* ---- the gnarl and its heart ---- */

int wilds_beats(const World *w, int x, int y, int z)
{
    return shape_gnarl(world_thing(w, x, y, z)) && world_get(w, x, y + 1, z) == B_PALE_LOG && world_get(w, x, y - 1, z) == B_PALE_LOG;
}

/* A heart into the third log of a pale tree in that cell, if it has one four logs tall that nobody touched. */
static void hide_heart(Game *g, int cx, int cz)
{
    World *const w = &g->world;
    for (int x = cx * CELL; x < cx * CELL + CELL; x++)
        for (int z = cz * CELL; z < cz * CELL + CELL; z++) {
            if (!world_loaded(w, x, z))
                continue;
            int y = WORLD_H - 2;
            while (y > 4 && world_get(w, x, y, z) != B_PALE_LOG && !block_firm(world_get(w, x, y, z)))
                y--;
            while (y > 4 && world_get(w, x, y, z) == B_PALE_LEAVES)
                y--;
            if (world_get(w, x, y, z) != B_PALE_LOG)
                continue;
            while (world_get(w, x, y - 1, z) == B_PALE_LOG)
                y--;
            int whole = block_firm(world_get(w, x, y - 1, z)) && !mine(w, x, y - 1, z);      /* (not on a heart, nor over the hole of one) */
            for (int k = 0; k < 4 && whole; k++)
                whole = world_get(w, x, y + k, z) == B_PALE_LOG && !mine(w, x, y + k, z);
            if (whole)
                world_edit(w, x, y + 2, z, S_GNARL);
            if (whole)
                return;
        }
}

/* A nest beside the trunk of a tree in that cell, right under its leaves, the way in turned outward. */
static void hide_nest(Game *g, int cx, int cz)
{
    World *const w = &g->world;
    for (int x = cx * CELL; x < cx * CELL + CELL; x++)
        for (int z = cz * CELL; z < cz * CELL + CELL; z++) {
            if (!world_loaded(w, x - 1, z - 1) || !world_loaded(w, x + 1, z + 1))
                continue;
            int y = WORLD_H - 2;
            while (y > 4 && (world_get(w, x, y, z) == B_AIR || world_get(w, x, y, z) == B_LEAVES || world_get(w, x, y, z) == B_BLOSSOM_LEAVES))
                y--;
            const Block log = world_get(w, x, y, z);
            if (log != B_LOG)
                continue;
            for (; world_get(w, x, y, z) == log && !mine(w, x, y, z) && y > 4; y--)
                for (int k = 0; k < 4; k++) {
                    const int side = (k + cx + cz) & 3, nx = x + SIDE_STEP[side][0], nz = z + SIDE_STEP[side][1];
                    const Block over = world_get(w, nx, y + 1, nz);
                    if ((over != B_LEAVES && over != B_BLOSSOM_LEAVES) || world_get(w, nx, y, nz) != B_AIR || world_thing(w, nx, y, nz) != B_AIR || mine(w, nx, y, nz) ||
                        world_get(w, nx, y - 1, nz) != B_AIR || world_get(w, nx, y - 2, nz) != B_AIR)
                        continue;
                    world_edit(w, nx, y, nz, (Block)(S_HIVE + HIVES + side + 4 * (int)(rnd(&g->wilds) % 3u)));
                    return;
                }
            return;
        }
}

static void seek(Game *g, int dt)
{
    Wilds *const v = &g->wilds;
    World *const w = &g->world;
    if ((v->seek_ms += dt) < SEEK_MS)
        return;
    v->seek_ms = 0, v->seek = (v->seek + 1) % (CELLS * CELLS);
    const int cx = floordiv(FLOOR(g->player.x), CELL) + v->seek % CELLS - CELLS / 2, cz = floordiv(FLOOR(g->player.z), CELL) + v->seek / CELLS - CELLS / 2;
    const int heart = wilds_picks(w->seed, cx, cz, HEARTS_ONE_IN), nest = wilds_picks(w->seed + 1, cx, cz, NESTS_ONE_IN), meadow = wilds_picks(w->seed + 1, cx, cz, 2);
    if (!heart && !meadow)
        return;
    const int r = worldgen_region(w->seed, cx * CELL + CELL / 2, cz * CELL + CELL / 2);
    if (heart && r == REGION_PALE_WOODS)
        hide_heart(g, cx, cz);
    else if ((nest && (r == REGION_TEMPERATE || r == REGION_BLOSSOM)) || (meadow && r == REGION_MEADOW))
        hide_nest(g, cx, cz);
}

static void let_go(Game *g, int k)
{
    Wilds *const v = &g->wilds;
    Foe *const f = &g->foes.f[v->tie[k].foe];
    if (f->alive && f->kind == F_GNARL && !f->dying_ms)
        foes_crumble(&g->foes, v->tie[k].foe, &g->chips);
    v->tie[k].on = 0;
}

static int tied_to(const Wilds *v, int x, int y, int z)
{
    for (int k = 0; k < GNARLS; k++)
        if (v->tie[k].on && v->tie[k].x == x && v->tie[k].y == y && v->tie[k].z == z)
            return 1;
    return 0;
}

/* Hearts near you: by night one calls its gnarl up, by day it sleeps. */
static void hearts(Game *g, int x, int y, int z, Block b, int hunted)
{
    Wilds *const v = &g->wilds;
    World *const w = &g->world;
    const int beats = wilds_beats(w, x, y, z), up = hunted && beats, near = size_of(x - FLOOR(g->player.x)) < HEART_NEAR && size_of(z - FLOOR(g->player.z)) < HEART_NEAR;
    if ((b == S_GNARL + 1) != up)
        world_edit(w, x, y, z, (Block)(S_GNARL + up)), g->stir++;
    if (!up || !near || tied_to(v, x, y, z))
        return;
    for (int k = 0; k < GNARLS; k++)
        if (!v->tie[k].on) {
            const int i = foes_near(&g->foes, w, F_GNARL, x, y - 2, z, 12, 0);
            if (i < 0)
                return;
            if (size_of(g->foes.f[i].x - g->player.x) < FIX(12) && size_of(g->foes.f[i].z - g->player.z) < FIX(12)) {
                g->foes.f[i].alive = 0;                 /* (not at your elbow) */
                return;
            }
            g->foes.f[i].band = 1;
            v->tie[k].x = x, v->tie[k].y = y, v->tie[k].z = z, v->tie[k].foe = (int8_t)i, v->tie[k].on = 1;
            motes_add(&g->motes, M_ASH, g->foes.f[i].x, g->foes.f[i].y + FIX_ONE, g->foes.f[i].z, FIX_ONE, 200, 0, 12);
            return;
        }
}

/* ---- bees: nests and hives ---- */

/* A flower within seven blocks? */
static int flowers_near(const World *w, int x, int y, int z)
{
    for (int cx = (x - 7) >> CHUNK_LOG; cx <= (x + 7) >> CHUNK_LOG; cx++)
        for (int cz = (z - 7) >> CHUNK_LOG; cz <= (z + 7) >> CHUNK_LOG; cz++) {
            const ShapeSlot *const s = &w->shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)];
            for (int i = 0; i < s->n && world_loaded(w, cx * CHUNK, cz * CHUNK); i++)
                if (shape_flower(s->id[i]) && size_of(cx * CHUNK + (s->at[i] >> 10) - x) < 8 && size_of(cz * CHUNK + (s->at[i] >> 6 & 15) - z) < 8 && size_of((s->at[i] & 63) - y) < 8)
                    return 1;
        }
    return 0;
}

/* The cell before its way in. */
static void before(Block b, int x, int z, int *fx, int *fz)
{
    const int side = (b - S_HIVE) & 3;
    *fx = x + SIDE_STEP[side][0], *fz = z + SIDE_STEP[side][1];
}

/* By day and in dry weather its bees come out, one by one; into a hive of yours some move once flowers grow near it. */
static void nest(Game *g, int x, int y, int z, Block b)
{
    Animals *const a = &g->animals;
    int fx, fz;
    before(b, x, z, &fx, &fz);
    if (hive_honey(b) == HONEY_FULL && size_of(x - FLOOR(g->player.x)) < 16 && size_of(z - FLOOR(g->player.z)) < 16)
        motes_add(&g->motes, M_DRIP, FIX(x) + FIX_ONE / 2 + (fx - x) * FIX_ONE * 5 / 9, FIX(y) + FIX_ONE / 3, FIX(z) + FIX_ONE / 2 + (fz - z) * FIX_ONE * 5 / 9, FIX_ONE / 8, 0, RGB(246, 180, 40), 1);
    if (a->night || a->wet || g->world.realm != REALM_SURFACE || g->wilds.out >= BEES_MOST || size_of(x - FLOOR(g->player.x)) > BEES_NEAR || size_of(z - FLOOR(g->player.z)) > BEES_NEAR ||
        rnd(&g->wilds) % 3u || world_get(&g->world, fx, y, fz) != B_AIR || (!hive_wild(b) && !flowers_near(&g->world, x, y, z)))
        return;
    int own = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        own += a->a[i].alive && a->a[i].kind == A_BEE && a->a[i].px == x && a->a[i].py == y && a->a[i].pz == z;
    if (own >= 2)
        return;
    const int i = animals_put(a, A_BEE, FIX(fx) + FIX_ONE / 2, FIX(y) + FIX_ONE / 8, FIX(fz) + FIX_ONE / 2, heading(FIX(fx - x), FIX(fz - z)));
    if (i >= 0)
        a->a[i].px = x, a->a[i].py = y, a->a[i].pz = z, a->a[i].spot = 1, a->a[i].wait_ms = 1500, g->wilds.out++;
}

/* Smoke from a fire under it keeps them calm. */
static int smoked(const World *w, int x, int y, int z)
{
    for (int k = 1; k <= 5; k++) {
        if (world_thing(w, x, y - k, z) == S_CAMPFIRE)
            return 1;
        if (block_firm(world_get(w, x, y - k, z)))
            return 0;
    }
    return 0;
}

static void robbed(Game *g, int x, int y, int z)
{
    if (smoked(&g->world, x, y, z) || g->mode != MODE_SURVIVAL || !g->difficulty)
        return;
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *const a = &g->animals.a[i];
        if (a->alive && a->kind == A_BEE && size_of(FLOOR(a->x) - x) < 12 && size_of(FLOOR(a->z) - z) < 12)
            animals_cross(&g->animals, i, 20000), n++;
    }
    if (n)
        game_note(g, "The bees are cross! A fire under the nest calms them");
}

/* ---- eggs in the sand, frogs at the slimes ---- */

static void clutch(Game *g, int x, int y, int z, Block b)
{
    World *const w = &g->world;
    const Block under = world_get(w, x, y - 1, z);
    if ((under != B_SAND && under != B_RED_SAND) || rnd(&g->wilds) % (g->animals.night ? 120u : 2400u))
        return;
    const int k = b - S_CLUTCH;
    g->changes++;
    if (k < 8) {
        world_edit(w, x, y, z, (Block)(b + 4));
        return;
    }
    world_edit(w, x, y, z, B_AIR);
    for (int n = 0; n <= (k & 3); n++) {
        const int i = animals_put(&g->animals, A_SHELLBACK, FIX(x) + FIX_ONE / 4 + (n & 1) * FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 4 + (n >> 1) * FIX_ONE / 2, (int)(rnd(&g->wilds) & ANGLE_MASK));
        if (i < 0)
            break;
        g->animals.a[i].baby_ms = BABY_MS, g->animals.a[i].kept = animals_kept(&g->animals) < KEPT_MOST;
    }
    motes_add(&g->motes, M_POP, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2, FIX_ONE / 3, 150, 0, 6);
    if (size_of(x - FLOOR(g->player.x)) < 20 && size_of(z - FLOOR(g->player.z)) < 20)
        game_note(g, "The eggs hatch!");
    deed_do(g, DEED_EGGS);
}

/* What the animals did of themselves since the last step. */
static void beasts(Game *g, int look)
{
    Animals *const a = &g->animals;
    World *const w = &g->world;
    Player *const p = &g->player;
    a->wet = g->raining, a->hunted = g->mode == MODE_SURVIVAL && g->difficulty && !g->knocked_out;
    if (a->honey) {
        const Block b = world_thing(w, a->hon_x, a->hon_y, a->hon_z);
        if (shape_hive(b) && hive_honey(b) < HONEY_FULL)
            world_edit(w, a->hon_x, a->hon_y, a->hon_z, (Block)(b + 4)), g->stir++;
        a->honey = 0;
    }
    if (a->laid) {
        if (world_get(w, a->laid_x, a->laid_y, a->laid_z) == B_AIR && world_thing(w, a->laid_x, a->laid_y, a->laid_z) == B_AIR)
            world_edit(w, a->laid_x, a->laid_y, a->laid_z, (Block)(S_CLUTCH + (int)(rnd(&g->wilds) % 4u))), g->changes++, game_note(g, "She has laid her eggs. They hatch by night");
        a->laid = 0;
    }
    if (a->bites) {
        const int kind = a->a[a->biter].kind, points = a->bites;
        a->bites = 0;
        game_hurt(g, points, HURT_BEAST + kind);
        if (kind == A_BEE)
            fx_add(&g->fx, FX_POISON, 1, g->difficulty == HARD ? 18000 : 10000);
        else
            player_push(p, fsin(a->a[a->biter].yaw) * 5, FIX(4), fcos(a->a[a->biter].yaw) * 5);
    }
    if (p->landed > FIX_ONE / 2) {                       /* eggs break under your feet */
        const int x = FLOOR(p->x), y = FLOOR(p->y + FIX_ONE / 8), z = FLOOR(p->z);
        const Block b = world_thing(w, x, y, z);
        if (shape_clutch(b))
            world_edit(w, x, y, z, (b - S_CLUTCH) & 3 ? (Block)(b - 1) : B_AIR), g->changes++, motes_add(&g->motes, M_POP, p->x, p->y, p->z, FIX_ONE / 3, 150, 0, 6);
    }
    for (int i = 0; i < ANIMALS_MAX && look; i++) {      /* a frog and a small slime */
        Animal *const f = &a->a[i];
        if (!f->alive || f->kind != A_FROG || f->baby_ms || f->realm != w->realm)
            continue;
        for (int k = 0; k < FOES_MAX; k++) {
            const Foe *const o = &g->foes.f[k];
            if (!o->alive || o->dying_ms || !o->small || (o->kind != F_SLIME && o->kind != F_MAGMA) || size_of(o->x - f->x) > FIX(3) || size_of(o->z - f->z) > FIX(3) || size_of(o->y - f->y) > FIX(2))
                continue;
            f->want = f->yaw = heading(o->x - f->x, o->z - f->z);
            for (int n = 1; n < 6; n++)                  /* its tongue */
                motes_add(&g->motes, M_POP, f->x + (o->x - f->x) / 6 * n, f->y + FIX_ONE / 3, f->z + (o->z - f->z) / 6 * n, 0, 0, RGB(226, 110, 120), 1);
            game_strike_foe(g, k, 99, f->x, f->z);
            deed_do(g, DEED_FROG);
            break;
        }
    }
}

int wilds_tied(Game *g, int i, int struck)
{
    Wilds *const v = &g->wilds;
    const Foe *const f = &g->foes.f[i];
    if (f->kind != F_GNARL)
        return 0;
    for (int k = 0; k < GNARLS; k++) {
        if (!v->tie[k].on || v->tie[k].foe != i || !wilds_beats(&g->world, v->tie[k].x, v->tie[k].y, v->tie[k].z))
            continue;
        if (struck) {                       /* a trail of dust runs to the heart, and sometimes resin out of it */
            const fix hx = FIX(v->tie[k].x) + FIX_ONE / 2, hy = FIX(v->tie[k].y) + FIX_ONE / 2, hz = FIX(v->tie[k].z) + FIX_ONE / 2;
            for (int n = 1; n <= 12; n++)
                motes_add(&g->motes, M_SWIRL, f->x + (hx - f->x) / 12 * n, f->y + FIX(2) + (hy - f->y - FIX(2)) / 12 * n, f->z + (hz - f->z) / 12 * n, FIX_ONE / 6, 60,
                          RGB(240, 130, 40), 2);
            if (!v->resin_ms && g->mode == MODE_SURVIVAL) {
                v->resin_ms = RESIN_MS;
                drops_item(&g->drops, I_RESIN, 1 + (int)(rnd(v) % 2u), hx + (f->x > hx ? FIX_ONE : -FIX_ONE) * 3 / 4, hy, hz);
            }
        }
        return 1;
    }
    return 0;
}

/* ---- all of it ---- */

void wilds_update(Game *g, int dt)
{
    Wilds *const v = &g->wilds;
    World *const w = &g->world;
    v->resin_ms = v->resin_ms > dt ? v->resin_ms - dt : 0;
    const int hunted = w->realm == REALM_SURFACE && g->animals.night && g->mode == MODE_SURVIVAL && g->difficulty && !g->clock_off;
    for (int k = 0; k < GNARLS; k++) {
        if (!v->tie[k].on)
            continue;
        const Foe *const f = &g->foes.f[v->tie[k].foe];
        if (!f->alive || f->kind != F_GNARL || f->dying_ms) {
            v->tie[k].on = 0;
            continue;
        }
        if (!hunted || !wilds_beats(w, v->tie[k].x, v->tie[k].y, v->tie[k].z) || size_of(FLOOR(f->x) - v->tie[k].x) > HEART_LEASH || size_of(FLOOR(f->z) - v->tie[k].z) > HEART_LEASH)
            let_go(g, k);
    }
    const int look = (v->ms += dt) >= LOOK_MS;
    v->ms = look ? 0 : v->ms;
    beasts(g, look);
    if (w->realm == REALM_SURFACE && !w->hand_built)
        seek(g, dt);
    if (!look)
        return;
    v->out = (uint8_t)animals_of(&g->animals, A_BEE);
    const int px = floordiv(FLOOR(g->player.x), CHUNK), pz = floordiv(FLOOR(g->player.z), CHUNK);
    for (int cx = px - 2; cx <= px + 2; cx++)
        for (int cz = pz - 2; cz <= pz + 2; cz++) {
            const ShapeSlot *const s = &w->shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)];
            if (!s->n || !world_loaded(w, cx * CHUNK, cz * CHUNK))
                continue;
            for (int i = 0; i < s->n; i++) {             /* (the list changes under us: one look each) */
                const Block b = s->id[i];
                if (b < S_WILDS)
                    continue;
                const int x = cx * CHUNK + (s->at[i] >> 10), z = cz * CHUNK + (s->at[i] >> 6 & 15), y = s->at[i] & 63;
                if (shape_gnarl(b))
                    hearts(g, x, y, z, b, hunted);
                else if (shape_hive(b))
                    nest(g, x, y, z, b);
                else if (shape_clutch(b))
                    clutch(g, x, y, z, b);
            }
        }
}

/* ---- putting up, using and taking away ---- */

int wilds_stands(const World *w, Block b, int x, int y, int z)
{
    const Block under = world_get(w, x, y - 1, z);
    if (shape_clutch(b))
        return block_firm(under);
    if (shape_sprout(b))
        return under == B_EMBER_ROCK || under == B_EMBER_MOSS || under == B_GLOW_MOSS || under == B_ASH_SAND || under == B_GRASS || under == B_DIRT || under == B_MOSS ||
               under == B_PEAT || under == B_MUD;
    return 1;
}

int wilds_lay(Game *g, int item, int side, int against, int up, const char **note)
{
    Block b = (Block)item_shape(item);
    (void)against, (void)up;
    const int into = block_soft(world_thing(&g->world, g->target.x, g->target.y, g->target.z));
    const int x = g->target.x + (into ? 0 : g->target.nx), y = g->target.y + (into ? 0 : g->target.ny), z = g->target.z + (into ? 0 : g->target.nz);
    if (shape_hive(b))
        b = (Block)(b + side_across(side));
    if (!wilds_stands(&g->world, b, x, y, z)) {
        *note = shape_clutch(b) ? "Eggs want firm ground" : "It doesn't grow there";
        return -1;
    }
    return b;
}

void wilds_lost(Game *g, Block b, int x, int y, int z, int fall)
{
    Wilds *const v = &g->wilds;
    const fix fx = FIX(x) + FIX_ONE / 2, fy = FIX(y) + FIX_ONE / 2, fz = FIX(z) + FIX_ONE / 2;
    if (shape_hive(b) && fall && !enchant_level(g->inv[g->slot].count ? g->inv[g->slot].enchant : 0, E_SILK))
        robbed(g, x, y, z);
    if (!shape_gnarl(b))
        return;
    for (int k = 0; k < GNARLS; k++)
        if (v->tie[k].on && v->tie[k].x == x && v->tie[k].y == y && v->tie[k].z == z) {
            let_go(g, k);
            game_note(g, "The heart breaks, and the gnarl with it");
            deed_do(g, DEED_HEART);
        }
    motes_add(&g->motes, M_SWIRL, fx, fy, fz, FIX_ONE / 2, 300, RGB(240, 130, 40), 14);
    if (fall && !enchant_level(g->inv[g->slot].count ? g->inv[g->slot].enchant : 0, E_SILK))      /* (cut out whole: runes.c, item_whole) */
        drops_item(&g->drops, I_RESIN, 1 + (int)(rnd(v) % 3u), fx, fy, fz), drops_xp(&g->drops, 20 + (int)(rnd(v) % 5u), fx, fy, fz);
}

int wilds_use(Game *g, Block b, int press)
{
    const Pick *const t = &g->target;
    const int item = game_held(g), full = shape_hive(b) && hive_honey(b) == HONEY_FULL;
    if (shape_clutch(b) && item == I_CLUTCH && ((b - S_CLUTCH) & 3) < 3) {
        if (press)
            world_edit(&g->world, t->x, t->y, t->z, (Block)(b + 1)), g->changes++, game_use_one(g), hand_do(&g->hand, HAND_PUT);
        return 1;
    }
    if (!shape_hive(b) || (item != I_SHEARS && item != I_BOTTLE))
        return 0;
    if (!press)
        return 1;
    if (!full) {
        game_note(g, hive_honey(b) ? "The bees are still filling it" : "There is no honey in it yet");
        return 1;
    }
    world_edit(&g->world, t->x, t->y, t->z, (Block)(b - 4 * HONEY_FULL)), g->changes++;
    hand_do(&g->hand, HAND_PUT);
    const int got = item == I_SHEARS ? I_COMB : I_HONEY, n = item == I_SHEARS ? 3 : 1;
    if (item == I_SHEARS)
        game_wear_held(g, 1);
    else
        game_use_one(g);
    const int over = g->mode == MODE_SURVIVAL ? inv_add(g->inv, got, n) : 0;
    if (over)
        drops_item(&g->drops, got, over, g->player.x, g->player.y + FIX_ONE, g->player.z);
    deed_do(g, DEED_HONEY);
    robbed(g, t->x, t->y, t->z);
    return 1;
}

const char *wilds_hint(const Game *g, Block b)
{
    (void)g;
    if (b == S_GNARL + 1)
        return "It beats. Break it";
    if (shape_hive(b) && hive_honey(b) == HONEY_FULL)
        return "Full of honey: shears or a bottle";
    return 0;
}
