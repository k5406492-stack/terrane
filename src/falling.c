#include "falling.h"
#include "game.h"
#include "player.h"
#include <stdlib.h>
#include <string.h>

#define HALF FIX_FRAC(49, 100)
#define HIGH FIX_FRAC(98, 100)
#define PULL FIX(16)                  /* blocks a second, a second */
#define MOST FIX(30)
#define MOST_WET FIX(6)
#define NOWHERE 255
#define FAR_OFF 96                    /* so far from you it is down at once: the window ends a little further */

void falls_reset(Falls *f) { memset(f, 0, sizeof *f); }

/* What gives way to a falling block: it goes through it. */
static int gives(Block b) { return b == B_AIR || block_liquid(b) || block_soft(b); }

static int hangs(const World *w, int x, int y, int z)
{
    return y > 0 && y < WORLD_H && world_loaded(w, x, z) && block_loose(world_get(w, x, y, z)) && gives(world_get(w, x, y - 1, z));
}

void falls_poke(Falls *f, const World *w, int x, int y, int z)
{
    static const int8_t AT[7][3] = {{0, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {0, -1, 0}};
    for (int k = 0; k < 7; k++) {
        const int bx = x + AT[k][0], by = y + AT[k][1], bz = z + AT[k][2];
        if (!hangs(w, bx, by, bz))
            continue;
        int i = 0;
        while (i < f->waits && (f->wait[i].x != bx || f->wait[i].z != bz || f->wait[i].y != by))
            i++;
        if (i < f->waits || i == FALLS_WAIT)      /* (more than that: it hangs until it is touched again) */
            continue;
        f->wait[i].x = bx, f->wait[i].y = (uint8_t)by, f->wait[i].z = bz, f->wait[i].ms = FALL_FIRST_MS;
        f->waits++;
    }
}

/* A free place for one, or 0. */
static Fall *place_for(Falls *f, Block b)
{
    int of_it = 0;
    Fall *o = 0;
    for (int i = 0; i < FALLS_MAX; i++)
        if (!f->f[i].b)
            o = &f->f[i];
        else
            of_it += (f->f[i].b == B_KEG) == (b == B_KEG);
    if (!o || of_it >= (b == B_KEG ? FALLS_KEGS : FALLS_LOOSE))
        return 0;
    memset(o, 0, sizeof *o);
    o->b = b, f->n++;
    return o;
}

int falls_keg(Falls *f, fix x, fix y, fix z, int ms)
{
    Fall *const o = place_for(f, B_KEG);
    if (o)
        o->x = x, o->y = y, o->z = z, o->ms = ms, o->vy = FIX(4);        /* (a little hop) */
    return o != 0;
}

void falls_thrown(Falls *f, fix x, fix y, fix z)
{
    for (int i = 0; i < FALLS_MAX && f->n; i++) {
        Fall *const o = &f->f[i];
        fix vx, vy, vz;
        if (o->b && blast_push(o->x - x, o->y + FIX_ONE / 2 - y, o->z - z, &vx, &vy, &vz))
            o->vx += vx, o->vy += vy, o->vz += vz;
    }
}

/* It comes to rest: a block again where it lies, or a drop. */
static void lie_down(Game *g, Fall *o)
{
    World *const w = &g->world;
    const int x = FLOOR(o->x), y = FLOOR(o->y + FIX_ONE / 64), z = FLOOR(o->z);
    const Block b = o->b;
    o->b = B_AIR, g->falls.n--;
    if (y < 0)
        return;
    g->changes++;
    if (y >= WORLD_H || !world_loaded(w, x, z) || !gives(world_get(w, x, y, z)) || !game_make_room(g, x, y, z)) {
        drops_item(&g->drops, b, 1, FIX(x) + FIX_ONE / 2, o->y + FIX_ONE / 8, FIX(z) + FIX_ONE / 2);
        chips_burst(&g->chips, b, x, y, z);
        return;
    }
    world_edit(w, x, y, z, b);
    game_settle(g, x, y, z);
}

/* One, ms on; 1: it lies on something. */
static int go_on(const World *w, Fall *o, int ms)
{
    const fix t = FIX_FRAC(ms, 1000);
    const int wet = block_liquid(world_get(w, FLOOR(o->x), FLOOR(o->y + FIX_ONE / 2), FLOOR(o->z)));
    o->vy -= fmul(PULL, t);
    o->vy = o->vy < -(wet ? MOST_WET : MOST) ? -(wet ? MOST_WET : MOST) : o->vy;
    if (o->vx || o->vz) {
        const fix x = o->x + fmul(o->vx, t), z = o->z + fmul(o->vz, t);
        if (body_touches(w, x, o->y, o->z, HALF, HIGH, 0))
            o->vx = 0;
        else
            o->x = x;
        if (body_touches(w, o->x, o->y, z, HALF, HIGH, 0))
            o->vz = 0;
        else
            o->z = z;
    }
    for (fix d = fmul(o->vy, t); d;) {
        const fix by = d < -FIX_ONE / 2 ? -FIX_ONE / 2 : d > FIX_ONE / 2 ? FIX_ONE / 2 : d;
        Extent e;
        d -= by;
        if (!body_touches(w, o->x, o->y + by, o->z, HALF, HIGH, &e)) {
            o->y += by;
            continue;
        }
        if (by < 0 && e.hi[1] <= o->y + FIX_ONE / 2)
            o->y = e.hi[1];
        o->vy = 0;
        return by < 0;
    }
    return 0;
}

void falls_update(Game *g, int dt)
{
    Falls *const f = &g->falls;
    World *const w = &g->world;
    if (!f->n && !f->waits)
        return;
    dt = dt > 250 ? 250 : dt;
    /* those whose time has come let go, if they still hang and there is a place */
    const int waits = f->waits;
    int kept = 0;
    for (int i = 0; i < waits; i++) {
        const int x = f->wait[i].x, y = f->wait[i].y, z = f->wait[i].z, ms = f->wait[i].ms - dt;
        if (!hangs(w, x, y, z)) {
            f->wait[i].y = NOWHERE;            /* (or it could not be put on the list again) */
            continue;
        }
        const Block b = world_get(w, x, y, z);
        Fall *const o = ms > 0 ? 0 : place_for(f, b);
        if (!o) {
            f->wait[kept] = f->wait[i], f->wait[kept++].ms = (int16_t)(ms > 0 ? ms : 0);
            continue;
        }
        o->x = FIX(x) + FIX_ONE / 2, o->y = FIX(y), o->z = FIX(z) + FIX_ONE / 2;
        world_edit(w, x, y, z, B_AIR);
        f->wait[i].y = NOWHERE;
        g->changes++;
        /* (what this wakes is put at the end of the list, behind those still to be looked at) */
        game_settle(g, x, y, z);
    }
    for (int i = waits; i < f->waits; i++)
        f->wait[kept++] = f->wait[i];
    f->waits = kept;
    for (int i = 0; i < FALLS_MAX; i++) {
        Fall *const o = &f->f[i];
        if (!o->b)
            continue;
        const int keg = o->b == B_KEG, was = o->ms;
        if (keg && (o->ms -= dt) <= 0) {
            o->b = B_AIR, f->n--;
            game_burst(g, o->x, o->y + FIX_ONE / 2, o->z);
            continue;
        }
        if (keg && was / 250 != o->ms / 250)
            chips_puff(&g->chips, o->x, o->y + FIX_ONE * 5 / 4, o->z, FIX_ONE / 4, 235, 235, 235, 2);
        const int far_off = abs(FLOOR(o->x) - FLOOR(g->player.x)) > FAR_OFF || abs(FLOOR(o->z) - FLOOR(g->player.z)) > FAR_OFF;
        for (int left = dt, steps = 0; o->b && (left > 0 || far_off) && steps < 4000; left -= 25, steps++) {
            const int ms = far_off || left > 25 ? 25 : left, lies = go_on(w, o, ms);
            if (o->y < 0) {
                o->b = B_AIR, f->n--;
            } else if (!keg && lies) {
                lie_down(g, o);
            } else if (keg) {
                /* (it rubs along the ground, and stops) */
                const fix keep = lies ? FIX_ONE - 10 * FIX_FRAC(ms, 1000) : FIX_ONE - FIX_FRAC(ms, 2500);
                o->vx = fmul(o->vx, keep), o->vz = fmul(o->vz, keep);
                if (lies && o->vx < FIX_ONE / 32 && o->vx > -FIX_ONE / 32 && o->vz < FIX_ONE / 32 && o->vz > -FIX_ONE / 32)
                    o->vx = o->vz = 0;
                if (left <= 25)
                    break;
            }
        }
    }
}

void falls_down(Game *g)
{
    Falls *const f = &g->falls;
    for (int round = 0; round < 80 && (f->n || f->waits); round++) {
        for (int i = 0; i < f->waits; i++)
            f->wait[i].ms = 0;
        for (int i = 0; i < FALLS_MAX; i++) {
            Fall *const o = &f->f[i];
            for (int steps = 0; o->b && steps < 400; steps++)
                if (go_on(&g->world, o, 25) || o->y < 0)
                    lie_down(g, o);              /* (a keg lies there as it was before it was lit) */
        }
        falls_update(g, 0);
    }
    falls_reset(f);
}

void falls_cross(Game *g, int up)
{
    Falls *const f = &g->falls;
    int n = 0;
    for (int i = 0; i < FALLS_MAX; i++) {
        Fall *const o = &f->f[i];
        for (int steps = 0; o->b && steps < 400 && (o->y + FIX(up) < 0 || o->y + FIX(up) >= FIX(WORLD_H)); steps++)
            if (go_on(&g->world, o, 25) || o->y < 0)
                lie_down(g, o);                  /* it stays behind */
    }
    for (int i = 0; i < f->waits; i++) {
        const int y = f->wait[i].y + up;
        if (y >= 0 && y < WORLD_H)
            f->wait[n] = f->wait[i], f->wait[n++].y = (uint8_t)y;
    }
    f->waits = n;
    for (int i = 0; i < FALLS_MAX; i++)
        if (f->f[i].b)
            f->f[i].y += FIX(up);
}

int falls_shown(const Falls *f, RFall *out)
{
    int n = 0;
    for (int i = 0; i < FALLS_MAX && f->n; i++) {
        const Fall *const o = &f->f[i];
        if (o->b)
            out[n++] = (RFall){o->x - FIX_ONE / 2, o->y, o->z - FIX_ONE / 2, o->b, o->b == B_KEG && (o->ms / 250 & 1)};
    }
    return n;
}
