#include "trials.h"
#include "brew.h"
#include "chests.h"
#include "game.h"
#include "worldgen.h"
#include <stdlib.h>
#include <string.h>

#define WAKES 14                         /* you come so near, and it sees you */
#define GOES_OUT 40                      /* you go further: it sleeps again */
#define NEXT_MS 1800
#define OPEN_MS 1600
#define CHARGE_SPEED FIX(22)
#define GUST_FAR FIX_FRAC(28, 10)

static const uint8_t KIND[TRIAL_WIND + 1] = {F_ZOMBIE, F_SKELETON, F_SPIDER, F_SLIME, F_CAVE_SPIDER, F_FROST, F_GALE};

static fix size_of(fix v) { return v < 0 ? -v : v; }

static void set(Game *g, int x, int y, int z, Block b)
{
    world_edit(&g->world, x, y, z, b), g->changes++;
}

static int resting(const Trials *t, int x, int y, int z)
{
    for (int i = 0; i < t->n; i++)
        if (t->rest[i].x == x && t->rest[i].y == y && t->rest[i].z == z)
            return i;
    return -1;
}

static int far_from(const Game *g, int x, int y, int z)
{
    const int dx = abs(FLOOR(g->player.x) - x), dy = abs(FLOOR(g->player.y) - y), dz = abs(FLOOR(g->player.z) - z);
    return dx > dz ? (dx > dy ? dx : dy) : dz > dy ? dz : dy;
}

static int still_up(const Game *g, int i) { return i >= 0 && g->foes.f[i].alive && !g->foes.f[i].dying_ms && g->foes.f[i].band == TRIAL_BAND; }

static void run_ends(Game *g, int well)
{
    Trials *const t = &g->trials;
    const int x = t->run.x, y = t->run.y, z = t->run.z;
    for (int k = 0; k < 2; k++)
        if (still_up(g, t->run.who[k]))
            g->foes.f[t->run.who[k]].alive = 0;
    t->run.on = 0;
    if (!world_loaded(&g->world, x, z) || !shape_trial(world_get(&g->world, x, y, z)))
        return;
    if (!well) {
        set(g, x, y, z, S_TRIAL);
        return;
    }
    if (t->n == TRIAL_RESTS)                             /* (the one that has rested longest wakes) */
        memmove(t->rest, t->rest + 1, sizeof t->rest - sizeof *t->rest), t->n--;
    t->rest[t->n++] = (TrialRest){.x = x, .y = (uint8_t)y, .z = z, .ms = TRIAL_RESTS_MS};
    set(g, x, y, z, S_TRIAL + 2);
}

static void throw_out(Game *g, const Slot *s, int x, int y, int z)
{
    drops_thing(&g->drops, s, FIX(x) + FIX_ONE / 2, FIX(y) + FIX(5) / 4, FIX(z) + FIX_ONE / 2);
    motes_add(&g->motes, M_CLOUD, FIX(x) + FIX_ONE / 2, FIX(y) + FIX(5) / 4, FIX(z) + FIX_ONE / 2, FIX_ONE / 4, 100, 0, 3);
}

static void run_on(Game *g, int dt)
{
    Trials *const t = &g->trials;
    if (g->knocked_out || far_from(g, t->run.x, t->run.y, t->run.z) > GOES_OUT || world_get(&g->world, t->run.x, t->run.y, t->run.z) != S_TRIAL + 1) {
        run_ends(g, 0);
        return;
    }
    const int was = t->run.ms;
    t->run.ms -= dt;
    if (was / 200 != t->run.ms / 200)
        chips_puff(&g->chips, FIX(t->run.x) + FIX_ONE / 2, FIX(t->run.y) + FIX_ONE, FIX(t->run.z) + FIX_ONE / 2, FIX_ONE / 2, 255, 150, 60, 1);
    if (t->run.ms > 0)
        return;
    if (t->run.pays) {                                   /* all down: what it gives */
        static const struct { Item item; uint8_t least, most; } GIVES[] = {{I_BREAD, 1, 3}, {I_BAKED_POTATO, 1, 3}, {I_COOKED_CHICKEN, 1, 2}, {I_ARROW, 3, 8},
                                                                             {I_POTION + BREW_REGEN, 1, 1}, {I_POTION + BREW_STRENGTH, 1, 1}, {I_POTION + BREW_SWIFT, 1, 1}, {I_AMBER, 1, 2}};
        const int k = (int)(game_rnd(g) >> 4) % (int)(sizeof GIVES / sizeof *GIVES);
        Slot s = {.item = GIVES[k].item, .count = (uint8_t)(GIVES[k].least + game_rnd(g) % (GIVES[k].most - GIVES[k].least + 1u))};
        if (t->run.pays == 1)                            /* last of all, every other time: a key */
            s = game_rnd(g) >> 7 & 1 ? (Slot){.item = I_KEY, .count = 1} : s;
        throw_out(g, &s, t->run.x, t->run.y, t->run.z);
        t->run.ms = 500;
        if (!--t->run.pays)
            run_ends(g, 1);
        return;
    }
    int up = 0;
    for (int k = 0; k < 2; k++)
        up += still_up(g, t->run.who[k]);
    if (!up && !t->run.left) {
        t->run.pays = 3, t->run.ms = 700;
        drops_xp(&g->drops, 20, FIX(t->run.x) + FIX_ONE / 2, FIX(t->run.y + 1), FIX(t->run.z) + FIX_ONE / 2);
        return;
    }
    t->run.ms = 300;
    for (int k = 0; k < 2 && t->run.left; k++) {
        if (still_up(g, t->run.who[k]))
            continue;
        t->run.who[k] = (int8_t)foes_near(&g->foes, &g->world, t->run.kind, t->run.x, t->run.y, t->run.z, 5, &g->chips);
        if (t->run.who[k] < 0)
            return;
        Foe *const f = &g->foes.f[t->run.who[k]];
        f->band = TRIAL_BAND, f->seen = 1, f->lost_ms = 0;
        t->run.left--, t->run.ms = NEXT_MS;
        return;
    }
}

/* the cages near you: one asleep that sees you wakes; one whose rest is over sleeps; and a vault that stood open when the world was left is yours */
static void look(Game *g)
{
    Trials *const t = &g->trials;
    Chambers c;
    const World *const w = &g->world;
    if (w->realm != REALM_DEEPS || w->hand_built || !worldgen_trials(w->seed, FLOOR(g->player.x), FLOOR(g->player.z), TRIALS_NEAR + WAKES, &c))
        return;
    int x, y, z;
    for (int i = 0, is; (is = worldgen_trial_vault(&c, i, &x, &y, &z)) >= 0; i++)
        if (is && !t->open.ms && world_loaded(w, x, z) && world_get(w, x, y, z) == S_VAULT + 1)
            set(g, x, y, z, S_VAULT + 2);
    for (int i = 0, is; (is = worldgen_trial_cage(w->seed, &c, i, &x, &y, &z)) >= 0; i++) {
        if (!is || !world_loaded(w, x, z))
            continue;
        const Block b = world_get(w, x, y, z);
        if ((b == S_TRIAL + 1 && !(t->run.on && t->run.x == x && t->run.z == z)) || (b == S_TRIAL + 2 && resting(t, x, y, z) < 0))
            set(g, x, y, z, S_TRIAL);
        if (t->run.on || b != S_TRIAL || g->mode != MODE_SURVIVAL || !g->difficulty || g->knocked_out || far_from(g, x, y, z) > WAKES ||
            !foes_sees(w, FIX(x) + FIX_ONE / 2, FIX(y) + FIX(5) / 4, FIX(z) + FIX_ONE / 2, g->player.x, g->player.y + FIX(3) / 2, g->player.z))
            continue;
        t->run.on = 1, t->run.x = x, t->run.y = y, t->run.z = z, t->run.kind = KIND[worldgen_trial_kind(w->seed, &c, i)];
        t->run.left = TRIAL_MONSTERS, t->run.pays = 0, t->run.ms = 1200, t->run.who[0] = t->run.who[1] = -1;
        set(g, x, y, z, S_TRIAL + 1);
        game_note(g, "A trial begins");
    }
}

/* ---- wind ---- */

void trials_gust(Game *g, fix x, fix y, fix z, int own)
{
    Player *const p = &g->player;
    motes_add(&g->motes, M_CLOUD, x, y, z, FIX_ONE, 260, 0, 12);
    chips_puff(&g->chips, x, y, z, FIX_ONE, 226, 238, 246, 8);
    const fix dx = p->x - x, dy = p->y + FIX_ONE / 2 - y, dz = p->z - z;
    if (size_of(dx) < GUST_FAR && size_of(dy) < GUST_FAR && size_of(dz) < GUST_FAR && !p->flying && g->boats.riding < 0 && g->carts.riding < 0 && g->horse.riding < 0) {
        const fix far = size_of(dx) > size_of(dz) ? size_of(dx) : size_of(dz), near = FIX_ONE - far / 4;
        player_push(p, dx * 3, fmul(FIX(own ? 18 : 10), near), dz * 3);
        g->trials.soft = 1, g->trials.soft_y = p->y;
    }
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *const f = &g->foes.f[i];
        const fix fx = f->x - x, fy = f->y + FIX_ONE / 2 - y, fz = f->z - z;
        if (f->alive && f->kind != F_GALE && size_of(fx) < GUST_FAR && size_of(fy) < GUST_FAR && size_of(fz) < GUST_FAR)
            foes_throw(&g->foes, i, fx * 3, FIX(own ? 11 : 6), fz * 3);
    }
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *const a = &g->animals.a[i];
        const fix ax = a->x - x, ay = a->y + FIX_ONE / 2 - y, az = a->z - z;
        if (a->alive && a->realm == g->world.realm && size_of(ax) < GUST_FAR && size_of(ay) < GUST_FAR && size_of(az) < GUST_FAR)
            animals_throw(&g->animals, i, ax * 3, FIX(own ? 9 : 6), az * 3);
    }
    int doors = 0;
    for (int cx = -2; cx <= 2; cx++)
        for (int cz = -2; cz <= 2; cz++)
            for (int cy = -2; cy <= 2; cy++) {
                const Block b = world_get(&g->world, FLOOR(x) + cx, FLOOR(y) + cy, FLOOR(z) + cz);
                if (!(shape_door(b) && (b - S_DOOR) & 4) && doors < 8)           /* (a door by its lower half) */
                    doors += game_work(g, FLOOR(x) + cx, FLOOR(y) + cy, FLOOR(z) + cz);
            }
}

void trials_throw(Game *g)
{
    const Camera c = game_camera(g);
    fix v[3];
    int at = 0;
    for (int i = 0; i < CHARGES; i++)
        if (g->trials.charge[i].ms < g->trials.charge[at].ms)
            at = i;
    camera_forward(&c, &v[0], &v[1], &v[2]);
    __typeof__(&g->trials.charge[0]) q = &g->trials.charge[at];
    q->x = c.x + v[0] / 4, q->y = c.y - FIX_ONE / 8 + v[1] / 4, q->z = c.z + v[2] / 4, q->ms = 4000;
    q->vx = fmul(v[0], CHARGE_SPEED), q->vy = fmul(v[1], CHARGE_SPEED), q->vz = fmul(v[2], CHARGE_SPEED);
    game_use_one(g);
    hand_do(&g->hand, HAND_PUT);
}

static void charges(Game *g, int dt)
{
    for (int i = 0; i < CHARGES; i++) {
        __typeof__(&g->trials.charge[0]) q = &g->trials.charge[i];
        if (q->ms <= 0)
            continue;
        q->ms -= dt;
        const int steps = 1 + dt / 16;
        for (int k = 0; k < steps && q->ms > 0; k++) {
            const fix t = FIX_FRAC(dt, 1000) / steps, x = q->x + fmul(q->vx, t), y = q->y + fmul(q->vy, t), z = q->z + fmul(q->vz, t);
            int ends = y < 0 || y > FIX(WORLD_H + 20) || !world_loaded(&g->world, FLOOR(x), FLOOR(z));
            if (ends) {
                q->ms = 0;
                break;
            }
            const Block b = world_get(&g->world, FLOOR(x), FLOOR(y), FLOOR(z));
            ends = block_solid(b);
            for (int f = 0; f < FOES_MAX && !ends; f++) {
                const Foe *const o = &g->foes.f[f];
                if (o->alive && !o->dying_ms && size_of(o->x - x) < FIX_ONE / 2 && size_of(o->z - z) < FIX_ONE / 2 && y > o->y && y < o->y + FIX(2))
                    ends = 1, game_strike_foe(g, f, 1, g->player.x, g->player.z);
            }
            if (ends) {                                  /* (where it was before: not in the wall) */
                q->ms = 0;
                trials_gust(g, q->x, q->y, q->z, 1);
                break;
            }
            q->x = x, q->y = y, q->z = z;
        }
    }
}

fix trials_soft(Game *g)
{
    Trials *const t = &g->trials;
    const Player *const p = &g->player;
    fix landed = p->landed;
    if (!t->soft)
        return landed;
    if (landed > 0) {
        const fix over = p->y + landed - t->soft_y;      /* (so far it was up, from where the wind took you) */
        landed = over > 0 ? landed - over : landed;
    }
    if (p->on_ground && p->vy <= 0 && p->off_ms <= 0)
        t->soft = 0;
    return landed;
}

/* ---- the mace ---- */

static int fallen(const Game *g)                         /* whole blocks */
{
    const Player *const p = &g->player;
    return p->on_ground || p->in_water || p->on_ladder || p->flying || p->gliding || p->vy >= 0 ? 0 : FLOOR(p->fall_top - p->y);
}

int trials_mace(const Game *g)
{
    const int n = fallen(g);
    if (n < 2)
        return 0;
    return 3 * (n < 3 ? n : 3) + 2 * (n < 3 ? 0 : n < 8 ? n - 3 : 5) + (n < 8 ? 0 : n - 8);
}

void trials_landed(Game *g)
{
    Player *const p = &g->player;
    const int n = fallen(g);
    if (n < 2)
        return;
    if (n >= 10)
        deed_do(g, DEED_MACE);
    p->vy = FIX(2), p->fall_top = p->y, g->trials.soft = 0;
    motes_add(&g->motes, M_CLOUD, p->x, p->y, p->z, FIX_ONE, 300, 0, 10);
    for (int i = 0; i < FOES_MAX; i++) {                 /* who stands round is thrown back */
        const Foe *const f = &g->foes.f[i];
        if (f->alive && i != g->foe_at && size_of(f->x - p->x) < FIX(3) && size_of(f->z - p->z) < FIX(3) && size_of(f->y - p->y) < FIX(3))
            foes_throw(&g->foes, i, (f->x - p->x) * 3, FIX(5), (f->z - p->z) * 3);
    }
}

/* ---- the rest ---- */

void trials_update(Game *g, int dt)
{
    Trials *const t = &g->trials;
    for (int i = t->n - 1; i >= 0; i--)
        if ((t->rest[i].ms -= dt) <= 0)
            memmove(&t->rest[i], &t->rest[i + 1], (size_t)(--t->n - i) * sizeof *t->rest);
    if (t->open.ms > 0 && (t->open.ms -= dt) <= 0 && world_get(&g->world, t->open.x, t->open.y, t->open.z) == S_VAULT + 1)
        set(g, t->open.x, t->open.y, t->open.z, S_VAULT + 2);
    charges(g, dt);
    if (g->foes.gust)                                    /* (of the step before) */
        trials_gust(g, g->foes.gust_x, g->foes.gust_y, g->foes.gust_z, 0), g->foes.gust = 0;
    if ((t->look_ms -= dt) <= 0)
        t->look_ms = 500, look(g);
    if (t->run.on)
        run_on(g, dt);
}

int trials_use(Game *g, Block b, int press)
{
    if (!press || !shape_vault(b))
        return 1;
    const int x = g->target.x, y = g->target.y, z = g->target.z;
    if (b != S_VAULT) {
        game_note(g, "You have had what is in it");
        return 1;
    }
    if (game_held(g) != I_KEY) {
        game_note(g, "It opens for a trial key");
        return 1;
    }
    game_use_one(g);
    hand_do(&g->hand, HAND_PUT);
    set(g, x, y, z, S_VAULT + 1);
    g->trials.open.x = x, g->trials.open.y = y, g->trials.open.z = z, g->trials.open.ms = OPEN_MS;
    Slot s[CHEST_SLOTS];
    chest_loot(g->world.seed, LOOT_KEYED, x, y, z, s);
    int n = 0;
    for (int i = 0; i < CHEST_SLOTS; i++)
        if (s[i].count)
            throw_out(g, &s[i], x, y, z), n++;
    if (!n)
        throw_out(g, &(Slot){.item = I_AMBER, .count = 3}, x, y, z);
    deed_do(g, DEED_VAULT);
    return 1;
}

const char *trials_hint(const Game *g, Block b)
{
    return b == S_VAULT ? game_held(g) == I_KEY ? "Enter: open it" : "A vault: it wants a trial key" : b == S_VAULT + 2 ? "You have opened this one"
         : b == S_TRIAL + 2 ? "It rests" : b == S_TRIAL + 1 ? "Strike down all it sends" : 0;
}

int trials_trap(Game *g, int x, int y, int z)
{
    int i = chests_find(&g->chests, g->world.realm, x, y, z);
    if (i >= 0 || g->world.realm != REALM_DEEPS || world_edited(&g->world, x, y, z) || worldgen_under_place(g->world.seed, x, y - DEEP_UP, z) != LOOT_TRIALS ||
        (i = chests_add(&g->chests, g->world.realm, x, y, z)) < 0)
        return i;
    g->chests.all[i].s[0] = (Slot){.item = I_ARROW, .count = 12};
    g->chests.all[i].s[1] = (Slot){.item = I_SPLASH + BREW_SLOW, .count = 1};
    return i;
}

int trials_boxes(const Game *g, RBox *out, int max)
{
    int n = 0;
    for (int i = 0; i < CHARGES && n < max; i++) {
        const __typeof__(g->trials.charge[0]) *const q = &g->trials.charge[i];
        if (q->ms > 0)
            out[n++] = (RBox){.x = q->x, .y = q->y, .z = q->z, .hx = FIX_ONE / 7, .hy = FIX_ONE / 7, .hz = FIX_ONE / 7, .yaw = q->ms * 4 & ANGLE_MASK, .r = 214, .g = 230, .b = 242, .glow = 1};
    }
    return n;
}
