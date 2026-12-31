#include "gate.h"
#include "game.h"
#include "gait.h"
#include "icons.h"
#include "worldgen.h"
#include <stdio.h>
#include <stdlib.h>

#define EYE_MS 2600
#define PEARL_MS 5000
#define PEARL_SPEED 26                    /* blocks a second */
#define PEARL_PULL FIX(16)
#define PEARL_HURTS 5

int gate_ring(const Game *g, int x, int y, int z, int *cx, int *cz)
{
    for (int mx = x - 2; mx <= x + 2; mx++)
        for (int mz = z - 2; mz <= z + 2; mz++) {
            int here = 0, frames = 0, empty = 0;
            for (int dx = -2; dx <= 2; dx++)
                for (int dz = -2; dz <= 2; dz++) {
                    if ((abs(dx) == 2) == (abs(dz) == 2))
                        continue;                       /* (the corners and what is inside) */
                    const Block b = world_get(&g->world, mx + dx, y, mz + dz);
                    frames += shape_frame(b), empty += b == S_FRAME;
                    here |= mx + dx == x && mz + dz == z;
                }
            if (here && frames == 12) {
                *cx = mx, *cz = mz;
                return empty;
            }
        }
    return -1;
}

static void put_eye(Game *g, int x, int y, int z)
{
    static char note[48];
    World *const w = &g->world;
    int cx, cz;
    world_edit(w, x, y, z, S_FRAME + 1);
    chips_puff(&g->chips, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE, FIX(z) + FIX_ONE / 2, FIX_ONE / 3, 120, 220, 150, 6);
    game_use_one(g);
    g->changes++;
    const int left = gate_ring(g, x, y, z, &cx, &cz);
    if (left > 0) {
        snprintf(note, sizeof note, left > 1 ? "%d frames are still empty" : "One frame is still empty", left);
        game_note(g, note);
    } else if (!left) {
        for (int dx = -1; dx <= 1; dx++)
            for (int dz = -1; dz <= 1; dz++)
                world_edit(w, cx + dx, y, cz + dz, S_GATE);
        chips_puff(&g->chips, FIX(cx) + FIX_ONE / 2, FIX(y) + FIX_ONE, FIX(cz) + FIX_ONE / 2, FIX(2), 70, 160, 170, 12);
        game_note(g, "The gate opens");
        g->note_ms = 4000;
    }
}

/* The stronghold nearest (x, z): 1, and how far it is that way. */
static int nearest(const World *w, int x, int z, int *dx, int *dz, int *wy)
{
    int64_t best = -1;
    int sx, sy, sz;
    for (int n = 0; worldgen_stronghold(w->seed, n, &sx, &sy, &sz); n++) {
        const int64_t d = (int64_t)(sx - x) * (sx - x) + (int64_t)(sz - z) * (sz - z);
        if (best < 0 || d < best)
            best = d, *dx = sx - x, *dz = sz - z, *wy = sy;
    }
    return best >= 0;
}

static void throw_eye(Game *g)
{
    static const char *const WAY[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    static char note[64];
    const World *const w = &g->world;
    const Camera c = game_camera(g);
    int dx, dz, wy;
    if (g->gate.eye.ms > 0)
        return;
    if ((w->realm != REALM_SURFACE && w->realm != REALM_DEEPS) || w->hand_built || !nearest(w, FLOOR(c.x), FLOOR(c.z), &dx, &dz, &wy)) {
        game_note(g, "It hangs still. There is no way from here");
        return;
    }
    const int a = heading(dx * (FIX_ONE / 4), dz * (FIX_ONE / 4));       /* (from one end of the world to the other fits) */
    const int64_t square = (int64_t)dx * dx + (int64_t)dz * dz;
    int far = 0;
    for (int bit = 1 << 16; bit; bit >>= 1)
        if ((int64_t)(far + bit) * (far + bit) <= square)
            far += bit;
    Thrown *const e = &g->gate.eye;
    const int over = far < 16;
    *e = (Thrown){.x = c.x + fsin(c.yaw) / 2, .y = c.y, .z = c.z + fcos(c.yaw) / 2, .ms = EYE_MS, .breaks = game_rnd(g) % 5 == 0};
    e->vx = over ? 0 : fsin(a) * 6, e->vz = over ? 0 : fcos(a) * 6, e->vy = over ? -FIX_ONE / 2 : FIX(2);
    if (over)
        snprintf(note, sizeof note, "It sinks. A stronghold lies below, at height %d", wy);
    else
        snprintf(note, sizeof note, "It flies %s. The stronghold is about %d blocks off", WAY[(a + ANGLE_STEPS / 16) * 8 / ANGLE_STEPS & 7],
                 far < 50 ? far / 10 * 10 : (far + 12) / 25 * 25);
    game_note(g, note);
    g->note_ms = 4500;
    game_use_one(g);
}

static void throw_pearl(Game *g)
{
    const Camera c = game_camera(g);
    fix fx, fy, fz;
    if (g->gate.pearl.ms > 0)
        return;
    camera_forward(&c, &fx, &fy, &fz);
    g->gate.pearl = (Thrown){.x = c.x, .y = c.y - FIX_ONE / 8, .z = c.z, .vx = fx * PEARL_SPEED, .vy = fy * PEARL_SPEED + FIX(1), .vz = fz * PEARL_SPEED, .ms = PEARL_MS};
    game_use_one(g);
}

int gate_use(Game *g, int item)
{
    if (item == I_EYE) {
        const Pick *const t = &g->target;
        if (t->hit && world_get(&g->world, t->x, t->y, t->z) == S_FRAME)
            put_eye(g, t->x, t->y, t->z);
        else
            throw_eye(g);
    } else if (item == I_PEARL) {
        throw_pearl(g);
    } else {
        return 0;
    }
    hand_do(&g->hand, HAND_PUT);
    return 1;
}

/* Is there room to stand with your feet at (x, y, z)? */
static int room(const World *w, fix x, fix y, fix z) { return y > 0 && !body_touches(w, x, y, z, P_HALF, P_HEIGHT, 0); }

/* It has come down: you are there. (x, y, z): where it last was in the open. */
static void pearl_down(Game *g, fix x, fix y, fix z)
{
    Player *const p = &g->player;
    const fix mx = FIX(FLOOR(x)) + FIX_ONE / 2, mz = FIX(FLOOR(z)) + FIX_ONE / 2, fy = FIX(FLOOR(y));
    const fix at[5][3] = {{x, y, z}, {mx, fy, mz}, {mx, fy + FIX_ONE, mz}, {mx, fy - FIX_ONE, mz}, {mx, fy + 2 * FIX_ONE, mz}};
    chips_puff(&g->chips, p->x, p->y + FIX_ONE, p->z, FIX_ONE / 2, 60, 170, 140, 8);
    for (int k = 0; k < 5; k++)
        if (room(&g->world, at[k][0], at[k][1], at[k][2])) {
            const int yaw = p->yaw, pitch = p->pitch;
            boats_leave(g), carts_leave(g);
            player_place(p, &g->world, at[k][0], at[k][1], at[k][2]);
            p->yaw = yaw, p->pitch = pitch;
            game_hurt(g, PEARL_HURTS, HURT_FALL);
            g->changes++;
            return;
        }
}

void gate_update(Game *g, int dt)
{
    const World *const w = &g->world;
    Thrown *const e = &g->gate.eye, *const q = &g->gate.pearl;
    const fix t = FIX_FRAC(dt < 100 ? dt : 100, 1000);
    if (e->ms > 0) {
        e->ms -= dt;
        const fix nx = e->x + fmul(e->vx, t), ny = e->y + fmul(e->vy, t), nz = e->z + fmul(e->vz, t);
        if (!block_solid(world_get(w, FLOOR(nx), FLOOR(ny), FLOOR(nz))))
            e->x = nx, e->y = ny, e->z = nz;
        e->vy = toward(e->vy, 0, fmul(FIX_ONE, t));
        if (e->ms <= 0) {
            e->ms = 0;
            if (e->breaks) {
                chips_puff(&g->chips, e->x, e->y, e->z, FIX_ONE / 3, 120, 220, 150, 9);
                game_note(g, "The eye breaks");
            } else if (g->mode == MODE_SURVIVAL) {
                drops_item(&g->drops, I_EYE, 1, e->x, e->y, e->z);
            }
        }
    }
    if (q->ms > 0) {
        q->ms -= dt;
        if (q->ms <= 0 || q->y < 0)
            q->ms = 0;
        for (int left = dt < 100 ? dt : 100; left > 0 && q->ms > 0; left -= 10) {        /* (a third of a block at a time) */
            const fix s = FIX_FRAC(left < 10 ? left : 10, 1000);
            q->vy -= fmul(PEARL_PULL, s);
            const fix nx = q->x + fmul(q->vx, s), ny = q->y + fmul(q->vy, s), nz = q->z + fmul(q->vz, s);
            if (!world_loaded(w, FLOOR(nx), FLOOR(nz))) {
                q->ms = 0;
            } else if (world_in_solid(w, nx, ny, nz) && ny >= 0) {
                q->ms = 0;
                pearl_down(g, q->x, q->y, q->z);
            } else {
                q->x = nx, q->y = ny, q->z = nz;
            }
        }
    }
}

int gate_sprites(const Game *g, RSprite *out)
{
    int n = 0;
    const Thrown *const t[2] = {&g->gate.eye, &g->gate.pearl};
    for (int k = 0; k < 2; k++)
        if (t[k]->ms > 0)
            out[n++] = (RSprite){.x = t[k]->x, .y = t[k]->y, .z = t[k]->z, .size = FIX_FRAC(k ? 30 : 42, 100), .px = item_icon(k ? I_PEARL : I_EYE), .glow = !k};
    return n;
}
