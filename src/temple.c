#include "temple.h"
#include "game.h"
#include "gait.h"
#include "worldgen.h"

#define KEEPERS 3                 /* sentinels about you, beside the elder */
#define HALL_Y (TEMPLE_FLOOR + 6)
#define HALL_Z 5                  /* the elder's place, and the mark under the floor, from the middle */

/* does its elder still live? (a dark stone under the floor says so; it is changed when the elder falls) */
static int elder_lives(const Game *g, int mx, int mz)
{
    return world_get(&g->world, mx, TEMPLE_FLOOR - 1, mz + HALL_Z) == B_SEA_DARK;
}

static int wet(const World *w, int x, int y, int z) { return world_get(w, x, y, z) == B_WATER; }

/* one sentinel, somewhere in the temple where you don't see it come */
static void keeper(Game *g, int mx, int mz)
{
    const Player *p = &g->player;
    for (int k = 0; k < 24; k++) {
        const uint32_t q = game_rnd(g), r = game_rnd(g);
        const int x = mx - 19 + (int)(q >> 4) % 38, z = mz - 19 + (int)(q >> 14) % 38, y = TEMPLE_FLOOR + 1 + (int)(r >> 4) % 12;
        const int dx = x - FLOOR(p->x), dz = z - FLOOR(p->z), d = dx * dx + dz * dz;
        if (d < 49 || d > 26 * 26 || !wet(&g->world, x, y, z) || !wet(&g->world, x, y + 1, z) || !wet(&g->world, x - 1, y, z) || !wet(&g->world, x + 1, y, z) ||
            !wet(&g->world, x, y, z - 1) || !wet(&g->world, x, y, z + 1))
            continue;
        const fix fx = FIX(x) + FIX_ONE / 2, fz = FIX(z) + FIX_ONE / 2;
        const int off = turn_to(p->yaw, heading(fx - p->x, fz - p->z));
        if (off < DEG(60) && off > -DEG(60) && foes_sees(&g->world, fx, FIX(y) + FIX_ONE / 2, fz, p->x, p->y + player_eye(p), p->z))
            continue;
        foes_put(&g->foes, F_SENTINEL, fx, FIX(y) + FIX_ONE / 8, fz, (int)(r & ANGLE_MASK));
        return;
    }
}

void temple_update(Game *g, int dt)
{
    Temple *const t = &g->temple;
    if ((t->ms += dt) < 1000)
        return;
    t->ms = 0;
    int mx, mz;
    const int x = FLOOR(g->player.x), z = FLOOR(g->player.z);
    if (g->mode != MODE_SURVIVAL || !g->difficulty || g->clock_off || g->world.realm != REALM_SURFACE || g->world.hand_built || g->foes.calm ||
        !worldgen_temple_at(g->world.seed, x, z, 12, &mx, &mz) || !world_loaded(&g->world, mx, mz + HALL_Z) || g->player.y > FIX(SEA_LEVEL + 3)) {
        t->tries = 0, t->sapped = 0;
        return;
    }
    int keepers = 0, elder = 0;
    for (int i = 0; i < FOES_MAX; i++)
        if (g->foes.f[i].alive && !g->foes.f[i].dying_ms)
            keepers += g->foes.f[i].kind == F_SENTINEL, elder += g->foes.f[i].kind == F_ELDER;
    const int lives = elder_lives(g, mx, mz), was = t->sapped;
    if (lives && !elder && wet(&g->world, mx, HALL_Y, mz + HALL_Z))
        foes_put(&g->foes, F_ELDER, FIX(mx), FIX(HALL_Y) + FIX_ONE / 2, FIX(mz + HALL_Z), DEG(180));
    if (keepers < KEEPERS && (t->tries < 5 || t->tries % 8 == 0))
        keeper(g, mx, mz);
    t->tries++;
    t->sapped = lives && worldgen_temple_at(g->world.seed, x, z, 0, &mx, &mz) && g->player.y < FIX(TEMPLE_FLOOR + 14);
    if (t->sapped && !was)
        game_note(g, "The elder's eye is on you. Your arms grow heavy");
}

void temple_fell(Game *g, int x, int z)
{
    int mx, mz;
    if (g->world.realm != REALM_SURFACE || g->world.hand_built || !worldgen_temple_at(g->world.seed, x, z, 8, &mx, &mz) || !elder_lives(g, mx, mz))
        return;
    world_edit(&g->world, mx, TEMPLE_FLOOR - 1, mz + HALL_Z, B_SEA_STONE);
    g->temple.sapped = 0, g->changes++;
    game_note(g, "The elder has fallen. Your arms are light again");
}

/* ---- the trident ---- */

static Arrow *flying(Game *g)
{
    for (int i = 0; i < ARROWS_MAX; i++)
        if (g->arrows.a[i].ms && g->arrows.a[i].trident)
            return &g->arrows.a[i];
    return 0;
}

int trident_throw(Game *g, int draw)
{
    Slot *const s = &g->inv[g->slot];
    if (flying(g))
        trident_home(g);                                /* (one at a time) */
    const Camera c = game_camera(g);
    const int free = g->mode == MODE_CREATIVE;
    if (!free && slot_wear(s, 1, game_rnd(g) >> 4)) {
        game_note(g, "Your trident broke");
        return 0;
    }
    arrows_shoot(&g->arrows, c.x + fcos(c.yaw) / 8, c.y - FIX_ONE / 10, c.z - fsin(c.yaw) / 8, c.yaw, c.pitch, draw * 3 / 4, 8 + 2 * enchant_level(s->enchant, E_KEEN), 1);
    for (int i = 0; i < ARROWS_MAX; i++)
        if (g->arrows.a[i].ms == ARROW_MS)
            g->arrows.a[i].trident = 1;
    if (!free)
        g->temple.thrown = *s, *s = (Slot){0};
    g->changes++;
    return 1;
}

void trident_home(Game *g)
{
    Slot *const t = &g->temple.thrown;
    Arrow *const a = flying(g);
    if (a)
        a->ms = 0, a->trident = 0;
    if (!t->count)
        return;
    int at = g->inv[g->slot].count ? -1 : g->slot;
    for (int i = 0; i < BAG_SLOTS && at < 0; i++)
        at = g->inv[i].count ? -1 : i;
    if (at >= 0)
        g->inv[at] = *t;
    else
        drops_thing(&g->drops, t, g->player.x, g->player.y + FIX_ONE / 2, g->player.z);
    *t = (Slot){0};
    g->changes++;
}

void trident_lands(Game *g, int at, fix x, fix y, fix z)
{
    Slot *const t = &g->temple.thrown;
    if (!t->count)
        return;
    if (enchant_level(t->enchant, E_LOYAL)) {
        g->arrows.a[at] = (Arrow){.x = x, .y = y, .z = z, .ms = 10000, .trident = 2};
        return;
    }
    if (y < FIX(1) || !world_loaded(&g->world, FLOOR(x), FLOOR(z))) {           /* (never lost: out of the world it comes back) */
        trident_home(g);
        return;
    }
    drops_thing(&g->drops, t, x, y, z);
    *t = (Slot){0};
    g->changes++;
}

void trident_flies(Game *g)
{
    Arrow *const a = flying(g);
    if (!a || a->trident != 2)
        return;
    const Player *p = &g->player;
    const fix dx = p->x - a->x, dy = p->y + FIX_ONE - a->y, dz = p->z - a->z;
    const fix ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, az = dz < 0 ? -dz : dz, far = ax > az ? (ax > ay ? ax : ay) : az > ay ? az : ay;
    if (far < FIX_ONE + FIX_ONE / 4 || a->ms <= 100) {
        trident_home(g);
        return;
    }
    const fix fast = FIX(8 + 5 * enchant_level(g->temple.thrown.enchant, E_LOYAL));
    a->vx = (fix)((int64_t)dx * fast / far), a->vy = (fix)((int64_t)dy * fast / far), a->vz = (fix)((int64_t)dz * fast / far);
}
