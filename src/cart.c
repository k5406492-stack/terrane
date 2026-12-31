#include "cart.h"
#include "animals.h"
#include "boat.h"
#include "gait.h"
#include "game.h"
#include "skins.h"
#include "water.h"
#include "you.h"
#include <string.h>

#define F(hundredths) FIX_FRAC(hundredths, 100)
#define TOP (FIX_ONE / 16)            /* its floor over the rail's bed */
#define HALF F(48)                    /* the room it needs */
#define HIGH F(62)
#define FASTEST FIX(8)                /* blocks a second */
#define DOWNHILL F(350)               /* a second */
#define SPARKED FIX(16)
#define STRUCK_MS 320
#define FORGET_MS 2500
#define BLOWS 4
#define QUARTER_WAY F(79)             /* round a corner: pi / 4 */

/* ---- rails --------------------------------------------------------------------------------- */

static int rail_height(const RailWay *w, int k) { return w->up == w->end[k]; }

int rail_next(const World *w, int x, int y, int z, int k, RailAt *to)
{
    const RailWay a = rail_way(world_get(w, x, y, z));
    const int s = a.end[k], h = y + rail_height(&a, k), nx = x + SIDE_STEP[s][0], nz = z + SIDE_STEP[s][1];
    for (int down = 0; down < 2; down++) {
        const Block b = world_get(w, nx, h - down, nz);
        if (!shape_rail(b))
            continue;
        const RailWay o = rail_way(b);
        for (int j = 0; j < 2; j++)
            if (o.end[j] == side_across(s) && rail_height(&o, j) == down) {
                *to = (RailAt){nx, h - down, nz, j, b};
                return 1;
            }
    }
    return 0;
}

/* The rail beside (x, y, z) on side s, level with it, a block up or a block down. */
static int rail_beside(const World *w, int x, int y, int z, int s, RailAt *to)
{
    static const int8_t UP[3] = {0, 1, -1};
    for (int k = 0; k < 3; k++) {
        *to = (RailAt){x + SIDE_STEP[s][0], y + UP[k], z + SIDE_STEP[s][1], 0, B_AIR};
        to->b = world_get(w, to->x, to->y, to->z);
        if (shape_rail(to->b))
            return 1;
    }
    return 0;
}

/* Has the rail at `r`, on side s of (x, y, z), an end left for it? */
static int has_an_end(const World *w, const RailAt *r, int s, int x, int y, int z)
{
    const RailWay a = rail_way(r->b);
    int others = 0, across = 0;
    for (int k = 0; k < 2; k++) {
        RailAt o;
        if (!rail_next(w, r->x, r->y, r->z, k, &o))
            continue;
        if (o.x == x && o.y == y && o.z == z)
            return 1;
        others++, across = a.end[k] != s;
    }
    return !others || (others == 1 && (!shape_power_rail(r->b) || !across));
}

static void face_others(World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z);
    const int power = shape_power_rail(b);
    const RailWay now = rail_way(b);
    int take[4] = {0}, up[4] = {0};
    for (int s = 0; s < 4; s++) {
        RailAt r;
        if (rail_beside(w, x, y, z, s, &r) && has_an_end(w, &r, s, x, y, z))
            take[s] = 4, up[s] = r.y > y && block_solid(world_get(w, r.x, y, r.z));
    }
    int joined = 0;
    for (int k = 0; k < 2; k++) {
        RailAt r;
        if (rail_next(w, x, y, z, k, &r))
            take[now.end[k]] = 5, joined++;
    }
    if (joined == 2)
        return;
    int best = 0, a = -1, c = -1;
    for (int p = 0; p < 4; p++)
        for (int q = p + 1; q < 4; q++) {
            const int straight = q == side_across(p);
            if ((!straight && (power || up[p] || up[q])) || !(take[p] || take[q]))
                continue;
            const int score = take[p] + take[q] + straight;
            if (score > best)
                best = score, a = p, c = q;
        }
    if (a < 0)
        return;
    const Block base = (Block)(power ? S_POWER_RAIL + (b - S_POWER_RAIL) / 6 * 6 : S_RAIL);
    Block be;
    if (c != side_across(a))
        be = (Block)(S_RAIL_BEND + (a == SIDE_E) + 2 * (c == SIDE_S));
    else if (up[a] || up[c])
        be = (Block)((power ? base + 2 : S_RAIL_UP) + (up[a] ? a : c));
    else
        be = (Block)(base + (a >= SIDE_N));
    if (be != b)
        world_edit(w, x, y, z, be);
}

void rails_join(World *w, int x, int y, int z)
{
    face_others(w, x, y, z);
    const RailWay a = rail_way(world_get(w, x, y, z));
    for (int k = 0; k < 2; k++) {
        RailAt r;
        if (rail_beside(w, x, y, z, a.end[k], &r))
            face_others(w, r.x, r.y, r.z);
    }
}

/* ---- where a cart is on one ---------------------------------------------------------------- */

static fix length_of(const RailWay *a) { return a->end[1] == side_across(a->end[0]) ? FIX_ONE : QUARTER_WAY; }

/* The way it runs at t, one block long. */
static void course(const RailWay *a, fix t, fix *dx, fix *dz)
{
    const int8_t *const e0 = SIDE_STEP[a->end[0]], *const e1 = SIDE_STEP[a->end[1]];
    if (a->end[1] == side_across(a->end[0])) {
        *dx = FIX(e1[0]), *dz = FIX(e1[1]);
        return;
    }
    const int by = (int)((int64_t)t * DEG(90) >> 16);
    const fix s = fsin(by), c = fcos(by);
    *dx = e1[0] * s - e0[0] * c, *dz = e1[1] * s - e0[1] * c;
}

/* Its place, yaw and tilt from the rail and t. at_once: not eased. */
static void set_on(Cart *c, const RailWay *a, int ms, int at_once)
{
    const int8_t *const e0 = SIDE_STEP[a->end[0]], *const e1 = SIDE_STEP[a->end[1]];
    const fix mx = FIX(c->rx) + FIX_ONE / 2, mz = FIX(c->rz) + FIX_ONE / 2;
    const int bend = a->end[1] != side_across(a->end[0]);
    if (bend) {
        const int by = (int)((int64_t)c->t * DEG(90) >> 16);
        const fix s = fsin(by) / 2, k = fcos(by) / 2, half = FIX_ONE / 2;
        c->x = mx + (e0[0] + e1[0]) * half - e1[0] * k - e0[0] * s;
        c->z = mz + (e0[1] + e1[1]) * half - e1[1] * k - e0[1] * s;
    } else {
        c->x = mx + e1[0] * (c->t - FIX_ONE / 2), c->z = mz + e1[1] * (c->t - FIX_ONE / 2);
    }
    c->y = FIX(c->ry) + TOP + (a->up < 0 ? 0 : a->up == a->end[1] ? c->t : FIX_ONE - c->t);
    fix dx, dz;
    course(a, c->t, &dx, &dz);
    int yaw = heading(dx, dz), climbs = a->up < 0 ? 0 : a->up == a->end[1] ? 1 : -1;
    const int off = (yaw - c->yaw) & ANGLE_MASK;
    if (off > DEG(90) && off < DEG(270))
        yaw = (yaw + DEG(180)) & ANGLE_MASK, climbs = -climbs;      /* (it has no front: the nearer way round) */
    c->yaw = yaw;
    const int want = climbs * DEG(45), most = at_once ? DEG(90) : DEG(300) * ms / 1000 + 1;
    c->tilt += clampi(want - c->tilt, -most, most);
}

/* The same rail, with or without a spark. */
static Block kind_of(Block b) { return (Block)(b >= S_POWER_RAIL + 6 && b < S_POWER_RAIL + 12 ? b - 6 : b); }

/* Onto the rail in cell (x, y, z), from where it is and as fast as it goes along it. */
static void get_on(Cart *c, Block b, int x, int y, int z)
{
    const RailWay a = rail_way(b);
    const fix fx = c->x - FIX(x), fz = c->z - FIX(z);
    fix dx, dz;
    if (a.end[1] == side_across(a.end[0])) {
        c->t = a.end[0] == SIDE_W ? fx : fz;
    } else {
        const fix near0 = a.end[0] == SIDE_W ? fx : FIX_ONE - fx, near1 = a.end[1] == SIDE_N ? fz : FIX_ONE - fz;
        c->t = FIX_ONE / 2 + (near0 - near1) / 2;
    }
    c->t = clampi(c->t, 0, FIX_ONE);
    course(&a, c->t, &dx, &dz);
    c->go = clampi(fmul(c->vx, dx) + fmul(c->vz, dz), -FASTEST, FASTEST);
    c->on = 1, c->way = kind_of(b), c->rx = x, c->ry = (int16_t)y, c->rz = z;
    c->vx = c->vy = c->vz = 0;
}

static void get_off(Cart *c)
{
    const RailWay a = rail_way(c->way);
    fix dx, dz;
    course(&a, c->t, &dx, &dz);
    c->vx = fmul(dx, c->go), c->vz = fmul(dz, c->go);
    c->vy = a.up < 0 ? 0 : a.up == a.end[1] ? c->go * 3 / 4 : -c->go * 3 / 4;
    c->on = 0, c->go = 0;
}

static int rail_under(const World *w, const Cart *c, Block *b, int *y)
{
    for (int down = 0; down < 2; down++) {
        *y = FLOOR(c->y + F(10)) - down;
        *b = world_get(w, FLOOR(c->x), *y, FLOOR(c->z));
        if (shape_rail(*b) && (!down || rail_way(*b).up >= 0))
            return 1;
    }
    return 0;
}

/* Pushed so fast along x and z. */
static void push(Cart *c, fix vx, fix vz)
{
    if (!c->on) {
        c->vx += vx, c->vz += vz;
        return;
    }
    const RailWay a = rail_way(c->way);
    fix dx, dz;
    course(&a, c->t, &dx, &dz);
    c->go = clampi(c->go + fmul(vx, dx) + fmul(vz, dz), -FASTEST, FASTEST);
}

void cart_speed(const Cart *c, fix *vx, fix *vz)
{
    *vx = c->vx, *vz = c->vz;
    if (c->on) {
        const RailWay a = rail_way(c->way);
        course(&a, c->t, vx, vz);
        *vx = fmul(*vx, c->go), *vz = fmul(*vz, c->go);
    }
}

/* ---- going on ------------------------------------------------------------------------------ */

static int wall_at(const World *w, int x, int y, int z)
{
    return !world_loaded(w, x, z) || x < -WORLD_LIMIT || x >= WORLD_LIMIT || z < -WORLD_LIMIT || z >= WORLD_LIMIT || block_solid(world_get(w, x, y, z));
}

static fix slower(fix v, int part, int ms)
{
    const int left = 1000 - part * ms / 100;
    return left <= 0 ? 0 : (fix)((int64_t)v * left / 1000);
}

static void along(const World *w, Cart *c, int carries, int ms)
{
    const fix t = FIX_FRAC(ms, 1000);
    Block b = world_get(w, c->rx, c->ry, c->rz);
    if (!shape_rail(b)) {
        get_off(c);
        return;
    }
    if (kind_of(b) != c->way) {                    /* turned under it */
        cart_speed(c, &c->vx, &c->vz);
        get_on(c, b, c->rx, c->ry, c->rz);
    }
    RailWay a = rail_way(b);
    const int power = !shape_power_rail(b) ? 0 : b >= S_POWER_RAIL + 6 ? 1 : -1;
    if (a.up >= 0)
        c->go += (a.up == a.end[0] ? 1 : -1) * fmul(DOWNHILL, t);
    if (power > 0) {
        int way = c->go > F(5) ? 1 : c->go < -F(5) ? -1 : 0;
        for (int k = 0; k < 2 && !way && a.up < 0; k++)        /* at rest against a wall: away from it */
            if (block_solid(world_get(w, c->rx + SIDE_STEP[a.end[k]][0], c->ry, c->rz + SIDE_STEP[a.end[k]][1])))
                way = k ? -1 : 1;
        c->go += way * fmul(SPARKED, t);
    } else if (power < 0) {
        c->go = slower(c->go, 900, ms);
        if (size_of(c->go) < F(60))
            c->go = 0;
    }
    c->go = clampi(slower(c->go, carries ? 6 : 40, ms), -FASTEST, FASTEST);
    if (a.up < 0 && size_of(c->go) < F(4))
        c->go = 0;
    if (!c->go) {
        set_on(c, &a, ms, 0);
        return;
    }
    const fix was = c->t;
    c->t += fdiv(fmul(c->go, t), length_of(&a));
    const int k = c->go > 0;
    RailAt n;
    const fix past = k ? c->t - FIX_ONE : -c->t;
    if (past > 0 || (k ? c->t > FIX_ONE / 2 : c->t < FIX_ONE / 2)) {
        const int s = a.end[k], h = c->ry + rail_height(&a, k), nx = c->rx + SIDE_STEP[s][0], nz = c->rz + SIDE_STEP[s][1];
        const int joined = rail_next(w, c->rx, c->ry, c->rz, k, &n);
        if (!world_loaded(w, nx, nz) || (!joined && wall_at(w, nx, h, nz))) {
            /* against a wall, or where the land isn't there yet: no further than the middle */
            c->t = (k ? was > FIX_ONE / 2 : was < FIX_ONE / 2) ? was : FIX_ONE / 2, c->go = 0;
        } else if (past > 0 && joined) {
            const fix by = fmul(past, length_of(&a)), speed = size_of(c->go);
            a = rail_way(n.b);
            const fix in = fdiv(by, length_of(&a));
            c->rx = n.x, c->ry = (int16_t)n.y, c->rz = n.z, c->way = kind_of(n.b);
            c->t = n.end ? FIX_ONE - in : in, c->go = n.end ? -speed : speed;
        } else if (past > 0) {
            set_on(c, &a, ms, 0);
            get_off(c);
            return;
        }
    }
    set_on(c, &a, ms, 0);
}

/* Off the rails: a heavy box that falls, and hardly slides. */
static void loose(Game *g, Cart *c, int ms)
{
    const World *const w = &g->world;
    const fix t = FIX_FRAC(ms, 1000);
    const int in = liquid_kind(world_get(w, FLOOR(c->x), FLOOR(c->y + F(30)), FLOOR(c->z)));
    if (in == LIQUID_LAVA) {
        c->alive = 0;
        chips_puff(&g->chips, c->x, c->y + F(30), c->z, FIX_ONE / 2, 250, 150, 40, 8);
        return;
    }
    c->tilt += clampi(-c->tilt, -DEG(300) * ms / 1000 - 1, DEG(300) * ms / 1000 + 1);
    fix ax, az;
    if (in && water_drift(w, c->x, c->y + F(30), c->z, &ax, &az))
        c->vx += fmul(ax, 2 * t), c->vz += fmul(az, 2 * t);
    c->vy = clampi(c->vy - (in ? 6 : 20) * t, in ? -FIX(2) : -FIX(30), FIX(12));
    fix down = fmul(c->vy, t);
    int ground = 0;
    while (down) {
        const fix d = clampi(down, -FIX_ONE / 4, FIX_ONE / 4);
        if (body_touches(w, c->x, c->y + d, c->z, HALF, HIGH, 0)) {
            ground = d < 0, c->vy = 0;
            if (d < 0 && c->y > FIX(FLOOR(c->y)) && !body_touches(w, c->x, FIX(FLOOR(c->y)), c->z, HALF, HIGH, 0))
                c->y = FIX(FLOOR(c->y));
            break;
        }
        c->y += d, down -= d;
        Block b;
        int y;
        if (c->vy <= 0 && rail_under(w, c, &b, &y)) {
            get_on(c, b, FLOOR(c->x), y, FLOOR(c->z));
            return;
        }
    }
    if (c->y < 0) {
        c->alive = 0;
        return;
    }
    const int stuck = body_touches(w, c->x, c->y, c->z, HALF, HIGH, 0);        /* (shut in: let it out) */
    for (int axis = 0; axis < 2; axis++) {
        fix *const v = axis ? &c->vz : &c->vx;
        *v = slower(*v, ground ? 700 : in ? 300 : 30, ms);
        if (ground && size_of(*v) < FIX_ONE / 24)
            *v = 0;
        const fix nx = axis ? c->x : c->x + fmul(*v, t), nz = axis ? c->z + fmul(*v, t) : c->z;
        if (!*v)
            continue;
        if (!world_loaded(w, FLOOR(nx), FLOOR(nz)) || (!stuck && body_touches(w, nx, c->y, nz, HALF, HIGH, 0)))
            *v = 0;
        else
            c->x = nx, c->z = nz;
    }
    Block b;
    int y;
    if (c->vy <= 0 && rail_under(w, c, &b, &y))
        get_on(c, b, FLOOR(c->x), y, FLOOR(c->z));
}

/* ---- all of them --------------------------------------------------------------------------- */

void carts_reset(Carts *c)
{
    memset(c, 0, sizeof *c);
    c->riding = c->at = -1;
}

int carts_count(const Carts *c)
{
    int n = 0;
    for (int i = 0; i < CARTS_MAX; i++)
        n += c->c[i].alive;
    return n;
}

int carts_put(Carts *c, int realm, fix x, fix y, fix z, int yaw)
{
    int at = -1;
    for (int i = 0; i < CARTS_MAX; i++)
        if (i != c->riding && (at < 0 || (c->c[at].alive && (!c->c[i].alive || c->c[i].order < c->c[at].order))))
            at = i;
    Cart *const o = &c->c[at];
    memset(o, 0, sizeof *o);
    o->alive = 1, o->realm = (uint8_t)realm, o->yaw = yaw & ANGLE_MASK, o->animal = -1;
    o->x = x, o->y = y, o->z = z, o->order = ++c->order;
    return at;
}

void carts_leave(Game *g)
{
    if (g->carts.riding >= 0)
        g->carts.riding = -1, g->you.sits = 0;
}

static void seat(Game *g, const Cart *c) { ride_seat(g, c->x, c->y + F(10), c->z, c->yaw, 0); }

/* Its animal sits in it. */
static void carry(Game *g, const Cart *c)
{
    Animal *const a = &g->animals.a[c->animal];
    a->x = c->x, a->y = c->y + F(12), a->z = c->z, a->rides = 1;
    a->speed = a->rise = 0, a->air = 0;
}

static int can_ride(const Animal *a, int realm)
{
    return a->alive && !a->dying_ms && a->realm == realm && !a->rides && !a->air && !animal_drifts(a->kind) && a->kind != A_GUARD;
}

void carts_loaded(Game *g)
{
    for (int i = 0; i < CARTS_MAX; i++) {
        Cart *const c = &g->carts.c[i];
        if (!c->alive || c->realm != g->world.realm)
            continue;
        Block b;
        int y;
        if (rail_under(&g->world, c, &b, &y)) {
            get_on(c, b, FLOOR(c->x), y, FLOOR(c->z));
            const RailWay a = rail_way(b);
            const fix at[3] = {c->x, c->y, c->z};
            set_on(c, &a, 0, 1);
            c->x = at[0], c->y = at[1], c->z = at[2];          /* (to the dot, for who sits in it) */
        }
        const fix up = c->y - g->player.y;
        if (g->boats.riding < 0 && g->carts.riding < 0 && c->x == g->player.x && c->z == g->player.z && up > -FIX(1) && up < FIX(1)) {
            g->carts.riding = i;
            seat(g, c);
            continue;
        }
        for (int k = 0; k < ANIMALS_MAX && c->animal < 0; k++) {
            const Animal *const a = &g->animals.a[k];
            if (can_ride(a, c->realm) && a->x == c->x && a->z == c->z && size_of(a->y - c->y) < FIX_ONE / 2)
                c->animal = k, carry(g, c);
        }
    }
}

int carts_ride(Game *g, const Input *in, int dt)
{
    if (g->carts.riding < 0)
        return 0;
    Cart *const c = &g->carts.c[g->carts.riding];
    Player *const p = &g->player;
    if (!c->alive || c->realm != g->world.realm) {
        carts_leave(g);
        return 0;
    }
    if (in->sneak) {
        carts_leave(g);
        ride_out(g, c->x, c->y, c->z);
        return 1;
    }
    dt = dt > 250 ? 250 : dt;
    p->yaw = (p->yaw + clampi(in->turn_x + in->move_x, -1, 1) * DEG(110) * dt / 1000 + in->look_dx) & ANGLE_MASK;
    p->pitch = clampi(p->pitch + in->look_dy + in->turn_y * DEG(90) * dt / 1000, -PITCH_MAX, PITCH_MAX);
    if (in->move_z) {                              /* a shove to get going, the way you look */
        fix vx, vz;
        cart_speed(c, &vx, &vz);
        if (size_of(vx) + size_of(vz) < FIX(2)) {
            const fix by = in->move_z * FIX(4) / 1000 * dt;
            push(c, fmul(fsin(p->yaw), by), fmul(fcos(p->yaw), by));
        }
    }
    return 1;
}

/* You or an animal against one: pushed off, or the animal gets in. */
static void met(Game *g, int i, int dt)
{
    Cart *const c = &g->carts.c[i];
    const Player *const p = &g->player;
    const fix t = FIX_FRAC(dt, 1000), dx = c->x - p->x, dz = c->z - p->z;
    if (g->carts.riding < 0 && g->boats.riding < 0 && !p->flying && size_of(dx) < F(80) && size_of(dz) < F(80) && p->y < c->y + HIGH && p->y + FIX(1) > c->y &&
        size_of(dx) + size_of(dz) > F(5)) {
        const fix d = fsqrt(fmul(dx, dx) + fmul(dz, dz)), by = 12 * t;
        fix vx, vz;
        cart_speed(c, &vx, &vz);
        if (d && fmul(vx, dx) + fmul(vz, dz) < fmul(d, FIX(3)))
            push(c, fmul(fdiv(dx, d), by), fmul(fdiv(dz, d), by));
    }
    if (c->animal >= 0 || i == g->carts.riding)
        return;
    fix vx, vz;
    cart_speed(c, &vx, &vz);
    if (size_of(vx) + size_of(vz) < FIX_ONE)
        return;
    for (int k = 0; k < ANIMALS_MAX; k++) {
        const Animal *const a = &g->animals.a[k];
        if (can_ride(a, c->realm) && size_of(a->x - c->x) < F(75) && size_of(a->z - c->z) < F(75) && size_of(a->y - c->y) < F(80)) {
            c->animal = k, carry(g, c);
            return;
        }
    }
}

/* Two against each other: each has the other's speed, a little lost. */
static void bump(Cart *a, Cart *b)
{
    const fix dx = b->x - a->x, dz = b->z - a->z;
    if (size_of(dx) >= FIX(1) || size_of(dz) >= FIX(1) || size_of(b->y - a->y) >= HIGH)
        return;
    const fix d = fsqrt(fmul(dx, dx) + fmul(dz, dz));
    if (d >= F(98))
        return;
    const fix nx = d > F(2) ? fdiv(dx, d) : FIX_ONE, nz = d > F(2) ? fdiv(dz, d) : 0;
    fix ax, az, bx, bz;
    cart_speed(a, &ax, &az), cart_speed(b, &bx, &bz);
    const fix va = fmul(ax, nx) + fmul(az, nz), vb = fmul(bx, nx) + fmul(bz, nz);
    const fix by = va > vb ? (va - vb) * 15 / 16 : d < F(90) && va - vb > -F(30) ? F(6) : 0;       /* (and out of each other) */
    push(a, -fmul(nx, by), -fmul(nz, by));
    push(b, fmul(nx, by), fmul(nz, by));
}

void carts_update(Game *g, int dt)
{
    Carts *const z = &g->carts;
    dt = dt > 250 ? 250 : dt;
    int here[CARTS_MAX], n = 0;
    for (int i = 0; i < CARTS_MAX; i++) {
        Cart *const c = &z->c[i];
        if (!c->alive || c->realm != g->world.realm)
            continue;
        if (c->animal >= 0 && (!g->animals.a[c->animal].alive || g->animals.a[c->animal].dying_ms || !g->animals.a[c->animal].rides))
            c->animal = -1;
        c->hit_ms = c->hit_ms > dt ? c->hit_ms - dt : 0;
        c->hits = c->hit_ms ? c->hits : 0;
        if (world_loaded(&g->world, FLOOR(c->x), FLOOR(c->z)))
            here[n++] = i;
    }
    if (!n)
        return;
    const int yaw = z->riding >= 0 ? z->c[z->riding].yaw : 0;
    for (int k = 0; k < n; k++)
        met(g, here[k], dt);
    for (int left = dt; left > 0; left -= 25) {
        const int ms = left < 25 ? left : 25;
        for (int k = 0; k < n; k++)
            for (int j = k + 1; j < n; j++)
                bump(&z->c[here[k]], &z->c[here[j]]);
        for (int k = 0; k < n; k++) {
            Cart *const c = &z->c[here[k]];
            if (!c->alive)
                continue;
            if (c->on)
                along(&g->world, c, here[k] == z->riding || c->animal >= 0, ms);
            else
                loose(g, c, ms);
        }
    }
    for (int k = 0; k < n; k++) {
        Cart *const c = &z->c[here[k]];
        if (c->animal >= 0) {
            carry(g, c);
            if (!c->alive)
                g->animals.a[c->animal].rides = 0;
        }
        if (here[k] != z->riding)
            continue;
        if (!c->alive) {
            carts_leave(g);
            continue;
        }
        g->player.yaw = (g->player.yaw + c->yaw - yaw) & ANGLE_MASK;            /* you look round the corner with it */
        seat(g, c);
    }
}

void carts_blast(Game *g, fix x, fix y, fix z)
{
    for (int i = 0; i < CARTS_MAX; i++) {
        Cart *const c = &g->carts.c[i];
        fix vx, vy, vz;
        if (!c->alive || c->realm != g->world.realm || !blast_throw(&g->world, x, y, z, c->x, c->y + F(30), c->z, &vx, &vy, &vz))
            continue;
        if (c->on && vy > FIX(4))                  /* off the rails with it */
            get_off(c), c->y += F(15);
        push(c, vx, vz);
        if (!c->on)
            c->vy += vy;
    }
}

/* ---- acting on one ------------------------------------------------------------------------- */

void carts_aim(Game *g)
{
    g->carts.at = -1;
    const Camera c = game_camera(g);
    fix d[3];
    camera_forward(&c, &d[0], &d[1], &d[2]);
    const fix o[3] = {c.x, c.y, c.z};
    for (int i = 0; i < CARTS_MAX; i++) {
        const Cart *const b = &g->carts.c[i];
        if (!b->alive || b->realm != g->world.realm || i == g->carts.riding || size_of(b->x - c.x) > FIX(7) || size_of(b->z - c.z) > FIX(7) || size_of(b->y - c.y) > FIX(7))
            continue;
        const fix lo[3] = {b->x - F(52), b->y, b->z - F(52)}, hi[3] = {b->x + F(52), b->y + HIGH, b->z + F(52)};
        const fix t = ray_box(o, d, lo, hi, g->aim < REACH_SURVIVAL ? g->aim : REACH_SURVIVAL);
        if (t >= 0)
            g->carts.at = i, g->aim = t;
    }
    if (g->carts.at >= 0)
        g->target.hit = 0, g->animal_at = g->foe_at = g->boats.at = -1;
}

int carts_lay(Game *g, int x, int y, int z, int yaw)
{
    const Block b = world_get(&g->world, x, y, z);
    if (!shape_rail(b))
        return 0;
    Cart *const c = &g->carts.c[carts_put(&g->carts, g->world.realm, FIX(x) + FIX_ONE / 2, FIX(y) + TOP, FIX(z) + FIX_ONE / 2, yaw)];
    get_on(c, b, x, y, z);
    const RailWay a = rail_way(b);
    set_on(c, &a, 0, 1);
    g->changes++;
    return 1;
}

int carts_use(Game *g, int item)
{
    Carts *const z = &g->carts;
    if (z->at >= 0) {
        Cart *const c = &z->c[z->at];
        hand_do(&g->hand, HAND_PUT);
        if (c->animal >= 0) {                      /* out with it first */
            Animal *const a = &g->animals.a[c->animal];
            a->rides = 0, c->animal = -1;
            animals_throw(&g->animals, (int)(a - g->animals.a), fmul(fcos(c->yaw), FIX(4)), FIX(4), -fmul(fsin(c->yaw), FIX(4)));
            return 1;
        }
        z->riding = z->at, z->at = -1;
        seat(g, c);
        return 1;
    }
    if (item != I_CART)
        return 0;
    const Pick *const t = &g->target;
    if (!t->hit || !carts_lay(g, t->x, t->y, t->z, g->player.yaw)) {
        game_note(g, "A minecart needs rails");
        return 1;
    }
    game_use_one(g);
    hand_do(&g->hand, HAND_PUT);
    g->changes++;
    return 1;
}

int carts_struck(Game *g, const Input *in)
{
    if (g->carts.at < 0 || !in->break_held)
        return 0;
    Cart *const c = &g->carts.c[g->carts.at];
    if (c->hit_ms > FORGET_MS - STRUCK_MS)
        return 1;
    hand_do(&g->hand, HAND_SWING);
    c->hits++, c->hit_ms = FORGET_MS;
    chips_puff(&g->chips, c->x, c->y + F(35), c->z, FIX_ONE / 2, 150, 150, 156, 3);
    if (c->hits < BLOWS && g->mode == MODE_SURVIVAL)
        return 1;
    if (g->mode == MODE_SURVIVAL)
        drops_item(&g->drops, I_CART, 1, c->x, c->y + F(40), c->z);
    if (c->animal >= 0)
        g->animals.a[c->animal].rides = 0;
    c->alive = 0, g->carts.at = -1;
    g->changes++;
    return 1;
}

/* ---- how it looks -------------------------------------------------------------------------- */

typedef struct {
    RBox *out;
    int n;
    const Cart *c;
    fix s, k, st, kt, rock;
} Parts;

/* A part: its middle and half sizes in hundredths along the cart's own axes. */
static void part(Parts *o, int x, int y, int z, int hx, int hy, int hz, int shade, int hide)
{
    const fix lx = F(x), ly = F(y), lz = F(z), ahead = fmul(lz, o->kt) - fmul(ly, o->st);
    o->out[o->n++] = (RBox){.x = o->c->x + fmul(lx, o->k) + fmul(ahead, o->s), .y = o->c->y + fmul(lz, o->st) + fmul(ly, o->kt) + (x > 20 ? o->rock : x < -20 ? -o->rock : 0),
                            .z = o->c->z - fmul(lx, o->s) + fmul(ahead, o->k), .hx = F(hx), .hy = F(hy), .hz = F(hz), .yaw = o->c->yaw, .tilt = o->c->tilt & ANGLE_MASK,
                            .r = 150, .g = 152, .b = 160, .skin = SK_FUR, .same = 1, .hide = (unsigned)hide & 0x3Fu, .tint = (uint8_t)shade, .tr = 40, .tg = 40, .tb = 46};
}

enum { FLOOR_HID = 0x33, ALL_HID = 0x3F };        /* (RBox.hide: the floor's edges are inside the walls) */

/* Can an eye outside a level cart (at x, z along its axes, up over its middle) see its floor? What the opening between the rims
 * lets through falls on the floor as the opening made larger away from the eye: does that reach the floor? */
static int floor_seen(fix x, fix z, fix up)
{
    const fix rim = up - F(61), floor = up - F(13), half[2] = {F(36), F(50)}, at[2] = {x, z};
    if (rim <= 0)
        return 0;
    for (int q = 0; q < 2; q++) {
        const fix off = at[q] < 0 ? -at[q] : at[q];             /* (the eye on the + side: the near rim is at half) */
        if ((int64_t)(off - half[q]) * floor > (int64_t)(off + half[q]) * rim)
            return 0;                                           /* the near rim's edge falls past the far wall */
    }
    return 1;
}

/* The parts in the order to draw them: *split of them behind who is in it. */
static int cart_parts(const Cart *c, const Camera *eye, int inside, RBox *out, int *split)
{
    static int skins;
    if (!skins)
        you_skins(), skins = 1;
    Parts o = {.out = out, .c = c, .s = fsin(c->yaw), .k = fcos(c->yaw), .st = fsin(c->tilt & ANGLE_MASK), .kt = fcos(c->tilt & ANGLE_MASK)};
    if (c->hit_ms > FORGET_MS - STRUCK_MS)
        o.rock = fmul(fsin((FORGET_MS - c->hit_ms) * ANGLE_STEPS / STRUCK_MS), F(6));
    const fix dx = eye->x - c->x, dz = eye->z - c->z;
    const fix ex = fmul(dx, o.k) - fmul(dz, o.s), ez = fmul(dx, o.s) + fmul(dz, o.k);
    const int side = ex > F(46) ? 1 : ex < -F(46) ? -1 : 0, end = ez > F(60) ? 1 : ez < -F(60) ? -1 : 0;
    if (inside)
        part(&o, 0, 8, 30, 40, 5, 26, 120, FLOOR_HID & ~0x10);
    else
        part(&o, 0, 8, 0, 40, 5, 56, 120, (side || end) && !c->tilt && !o.rock && !floor_seen(ex, ez, eye->y - c->y) ? ALL_HID : FLOOR_HID);
    for (int e = -1; e <= 1; e += 2)
        if (e != end)
            part(&o, 0, 32, e * 56, 46, 29, 6, 30, 0);
    for (int s = -1; s <= 1; s += 2)
        if (s != side && inside)
            part(&o, s * 42, 32, 28, 6, 29, 24, 0, 0);         /* (one with a corner behind the eye isn't drawn) */
        else if (s != side)
            part(&o, s * 42, 32, 0, 6, 29, 50, 0, 0);
    *split = o.n;
    if (side)
        part(&o, side * 42, 32, 0, 6, 29, 50, 0, 0);
    if (end)
        part(&o, 0, 32, end * 56, 46, 29, 6, 30, 0);
    return o.n;
}

int carts_boxes(const Game *g, const Camera *eye, RBox *out, int max)
{
    int n = 0, split;
    for (int i = 0; i < CARTS_MAX && n + CART_BOXES <= max; i++) {
        const Cart *const c = &g->carts.c[i];
        if (i == g->carts.riding || !c->alive || c->realm != g->world.realm || !render_ball_seen(eye, c->x, c->y, c->z, FIX(1)))
            continue;
        const int first = n;
        n += cart_parts(c, eye, 0, out + n, &split);
        out[first].same = 0;
        if (c->animal >= 0 && c->animal < ANIMALS_MAX) {       /* the animal between its far sides and its near ones */
            RBox near[CART_BOXES];
            const int k = n - first - split;
            memcpy(near, out + first + split, (size_t)k * sizeof *near);
            n = first + split;
            const int its = animals_boxes_but(&g->animals, ~(1u << c->animal), out + n, max - n - k);
            for (int j = 0; j < its; j++)
                out[n + j].same = 1;
            memcpy(out + n + its, near, (size_t)k * sizeof *near), n += its + k;
        }
    }
    return n;
}

int carts_yours(const Game *g, const Camera *eye, int outside, RBox *out, int max)
{
    int n = 0, split;
    if (g->carts.riding < 0)
        return 0;
    RBox parts[CART_BOXES];
    const int all = cart_parts(&g->carts.c[g->carts.riding], eye, !outside, parts, &split);
    for (int k = 0; k < split; k++)
        out[n++] = parts[k];
    if (outside) {
        const int you = you_boxes(&g->you, &g->player, &g->hand, g->hurt_ms > 0, &g->world, eye, out + n, max - CART_BOXES);
        if (you)
            out[n].same = 1;
        n += you;
    }
    for (int k = split; k < all; k++)
        out[n++] = parts[k];
    out[0].same = 0;
    return n;
}
