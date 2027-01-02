#include "player.h"
#include "water.h"

/* (the genre's own numbers, 2026-12-23) */
#define WALK_SPEED  FIX_FRAC(4317, 1000)   /* blocks per second */
#define RUN_SPEED   FIX_FRAC(5612, 1000)
#define SNEAK_SPEED FIX_FRAC(1295, 1000)
#define FLY_SPEED   FIX_FRAC(109, 10)      /* twice that while running */
#define SNEAK_DOWN  FIX_FRAC(35, 100)      /* the eyes, so much lower */
#define SWIM_SPEED  FIX_FRAC(22, 10)
/* Blocks a second gained in a second. Full walking speed takes 0.1 s: enough to see a start
 * and a stop, too short to feel as sliding on a keypad. */
#define ACC_START   FIX(44)
#define ACC_STOP    FIX(56)
#define ACC_AIR     FIX(24)            /* a jump keeps most of its way */
#define ACC_SWIM    FIX(13)
#define ACC_ICE     FIX(5)             /* hard to get going on, and to stop */
#define TAP_MS      300                /* two taps forward this close: run */
#define EDGE_MS     90                 /* a jump this long after walking off an edge counts */
/* turning by key: a tap turns about a degree, holding reaches 130 degrees a second */
#define TURN_SPEED  DEG(130)
#define TURN_START  DEG(850)
#define TURN_STOP   DEG(1700)
/* the eyes: a spring that comes back without swinging past (13 a second, damped just so) */
#define DIP_K       FIX(169)
#define DIP_C       FIX(26)
#define BOB_HEIGHT  FIX_FRAC(3, 100)
#define GRAVITY     FIX(28)            /* blocks per second per second */
#define JUMP_SPEED  FIX_FRAC(837, 100) /* reaches 1.25 blocks */
#define FALL_MAX    FIX(60)
#define FALL_SOFT   FIX(6)
/* a jump with a potion of leaping: 1.8 and 2.5 blocks */
static const fix LEAPS[3] = {JUMP_SPEED, FIX_FRAC(1010, 100), FIX_FRAC(1183, 100)};
#define GLIDE_MOST  FIX(21)            /* across the land: what it is made fast enough for */
#define MAX_STEP    FIX_FRAC(1, 4)     /* move at most a quarter block before checking */

int player_bob = 1;

static fix toward(fix v, fix want, fix most)
{
    return v < want - most ? v + most : v > want + most ? v - most : want;
}

static int solid(const World *w, int x, int y, int z)
{
    if (!world_loaded(w, x, z) || x < -WORLD_LIMIT || x >= WORLD_LIMIT ||
        z < -WORLD_LIMIT || z >= WORLD_LIMIT)
        return 1;                       /* land not made yet, or the far limit: a wall */
    return block_solid(world_get(w, x, y, z));
}

static void grow(Extent *e, const fix lo[3], const fix hi[3])
{
    for (int k = 0; k < 3; k++) {
        e->lo[k] = lo[k] < e->lo[k] ? lo[k] : e->lo[k];
        e->hi[k] = hi[k] > e->hi[k] ? hi[k] : e->hi[k];
    }
}

/* the parts of shaped block b, in the cell (bx, by, bz), that the body is in */
static int in_shape(const World *w, Block b, const int c[3], const fix lo[3], const fix hi[3], Extent *ext)
{
    ShapeBox box[SHAPE_BUMPS];
    const int n = shape_bumps(b, world_joins(w, c[0], c[1], c[2], b), box);
    int hit = 0;
    for (int i = 0; i < n; i++) {
        fix l[3], h[3];
        int in = 1;
        for (int k = 0; k < 3; k++) {
            l[k] = FIX(c[k]) + box[i].lo[k] * (FIX_ONE / 16), h[k] = FIX(c[k]) + box[i].hi[k] * (FIX_ONE / 16);
            in &= lo[k] < h[k] && hi[k] > l[k];
        }
        if (in && ext)
            grow(ext, l, h);
        hit |= in;
    }
    return hit;
}

static inline __attribute__((always_inline)) int touches(const World *w, fix x, fix y, fix z, fix half, fix high, Extent *ext)
{
    const fix lo[3] = {x - half, y, z - half}, hi[3] = {x + half, y + high, z + half};
    const int x0 = FLOOR(lo[0]), x1 = FLOOR(hi[0] - 1), y0 = FLOOR(y), y1 = FLOOR(hi[1] - 1);
    const int z0 = FLOOR(lo[2]), z1 = FLOOR(hi[2] - 1);
    int hit = 0;
    if (ext)
        for (int k = 0; k < 3; k++)
            ext->lo[k] = INT32_MAX, ext->hi[k] = INT32_MIN;
    for (int bx = x0; bx <= x1; bx++)
        for (int bz = z0; bz <= z1; bz++) {
            /* (a fence reaches half way up the cell over it) */
            const Block low = world_loaded(w, bx, bz) ? world_get(w, bx, y0 - 1, bz) : B_AIR;
            if (shape_tall(low))
                hit |= in_shape(w, low, (const int[3]){bx, y0 - 1, bz}, lo, hi, ext);
            for (int by = y0; by <= y1; by++) {
                const Block b = world_get(w, bx, by, bz);
                if (block_shaped(b)) {
                    hit |= in_shape(w, b, (const int[3]){bx, by, bz}, lo, hi, ext);
                } else if (solid(w, bx, by, bz)) {
                    if (ext)
                        grow(ext, (const fix[3]){FIX(bx), FIX(by), FIX(bz)},
                             (const fix[3]){FIX(bx + 1), FIX(by + 1), FIX(bz + 1)});
                    hit = 1;
                }
                if (hit && !ext)
                    return 1;
            }
        }
    return hit;
}

static int box_touches(const World *w, fix x, fix y, fix z, Extent *ext) { return touches(w, x, y, z, P_HALF, P_HEIGHT, ext); }

int body_touches(const World *w, fix x, fix y, fix z, fix half, fix high, Extent *ext) { return touches(w, x, y, z, half, high, ext); }

static int box_hits(const World *w, fix x, fix y, fix z) { return box_touches(w, x, y, z, 0); }

int player_in_shape(const Player *p, const World *w, int bx, int by, int bz, Block b)
{
    const fix lo[3] = {p->x - P_HALF, p->y, p->z - P_HALF}, hi[3] = {p->x + P_HALF, p->y + P_HEIGHT, p->z + P_HALF};
    return in_shape(w, b, (const int[3]){bx, by, bz}, lo, hi, 0);
}

int player_overlaps(const Player *p, int bx, int by, int bz)
{
    return bx >= FLOOR(p->x - P_HALF) && bx <= FLOOR(p->x + P_HALF - 1) &&
           by >= FLOOR(p->y) && by <= FLOOR(p->y + P_HEIGHT - 1) &&
           bz >= FLOOR(p->z - P_HALF) && bz <= FLOOR(p->z + P_HALF - 1);
}

void player_place(Player *p, const World *w, fix x, fix y, fix z)
{
    p->x = x, p->y = y, p->z = z;
    p->vx = p->vy = p->vz = 0;
    p->on_ground = p->in_water = p->head_in_water = 0;
    p->landed = p->splash = 0, p->chill_ms = 0;
    p->running = p->tap_ms = p->fwd_was = p->off_ms = 0;
    p->turn_v[0] = p->turn_v[1] = p->turn_rem[0] = p->turn_rem[1] = 0;
    p->step_phase = 0, p->step_amp = p->dip = p->dip_v = 0;
    p->lift_ms = p->flying = p->up_ms = p->up_was = p->on_ladder = p->slowed = p->sneaking = p->jumped = p->gliding = p->boost_ms = p->scope = p->look_rem[0] = p->look_rem[1] = 0, p->duck = 0;
    while (box_hits(w, p->x, p->y, p->z) && p->y < FIX(WORLD_H))
        p->y += FIX_ONE;
    p->fall_top = p->y;
}

/* Move along one axis (0 x, 1 y, 2 z); returns 1 if a block stopped us. */
static int move_axis(Player *p, const World *w, int axis, fix delta)
{
    fix *c = axis == 0 ? &p->x : axis == 1 ? &p->y : &p->z;
    while (delta) {
        fix d = delta > MAX_STEP ? MAX_STEP : delta < -MAX_STEP ? -MAX_STEP : delta;
        delta -= d;
        fix old = *c;
        *c += d;
        Extent e;
        if (!box_touches(w, p->x, p->y, p->z, &e))
            continue;
        /* back up to touch what we ran into */
        if (axis == 1)
            *c = d < 0 ? e.hi[1] : e.lo[1] - P_HEIGHT;
        else
            *c = d < 0 ? e.hi[axis] + P_HALF : e.lo[axis] - P_HALF;
        if (box_hits(w, p->x, p->y, p->z))
            *c = old;
        return 1;
    }
    return 0;
}

fix player_eye(const Player *p)
{
    if (!player_bob)
        return P_EYE - p->duck;
    return P_EYE - p->duck + p->dip + fmul(fmul(p->step_amp, BOB_HEIGHT), fsin(2 * p->step_phase));
}

void player_knock(Player *p, fix v)
{
    p->dip_v = p->dip_v - v < -FIX(9) ? -FIX(9) : p->dip_v - v;
}

void player_push(Player *p, fix vx, fix vy, fix vz)
{
    p->vx += vx, p->vz += vz;
    if (p->vy < vy)
        p->vy = vy;
    p->off_ms = EDGE_MS;                /* (no jump out of it) */
}

/* a turning key: the speed eased toward want (-1, 0, 1), and the angle turned in ms */
static int ease_turn(int *v, int *rem, int want, int scope, int ms)
{
    const int to = want * (scope > 1 ? TURN_SPEED / scope : TURN_SPEED);
    const int most = (want && (want > 0) == (*v >= 0) ? TURN_START : TURN_STOP) * ms / 1000;
    *v = *v < to - most ? *v + most : *v > to + most ? *v - most : to;
    if (!*v)
        return *rem = 0;
    const int all = *v * ms + *rem;
    *rem = all % 1000;
    return all / 1000;
}

/* Along x and z, up a step of half a block when standing. Returns 1, 2: stopped along x, z. */
#define STEP_UP FIX_FRAC(9, 16)
/* Sneaking: as much of a step along one axis as leaves something to stand on. */
static fix to_edge(const Player *p, const World *w, fix dx, fix dz)
{
    fix d = dx ? dx : dz;
    while (d && !box_hits(w, p->x + (dx ? d : 0), p->y - STEP_UP, p->z + (dx ? 0 : d)))
        d = d > FIX_ONE / 20 ? d - FIX_ONE / 20 : d < -FIX_ONE / 20 ? d + FIX_ONE / 20 : 0;
    return d;
}

static int walk(Player *p, const World *w, fix dx, fix dz)
{
    if (p->sneaking && p->on_ground) {
        dx = dx ? to_edge(p, w, dx, 0) : 0, dz = dz ? to_edge(p, w, 0, dz) : 0;
        if (dx && dz && !box_hits(w, p->x + dx, p->y - STEP_UP, p->z + dz))
            dz = 0;                     /* (a corner) */
    }
    const fix x = p->x, y = p->y, z = p->z;
    const int stop = move_axis(p, w, 0, dx) | move_axis(p, w, 2, dz) << 1;
    if (!stop || !p->on_ground)
        return stop;
    /* the same from half a block up, and down again: is it further on, on something higher? */
    const fix fx = p->x, fz = p->z;
    p->x = x, p->z = z, p->y = y + STEP_UP;
    if (!box_hits(w, p->x, p->y, p->z)) {
        const int over = move_axis(p, w, 0, dx) | move_axis(p, w, 2, dz) << 1;
        const fix ax = (p->x - x < 0 ? x - p->x : p->x - x) + (p->z - z < 0 ? z - p->z : p->z - z);
        const fix bx = (fx - x < 0 ? x - fx : fx - x) + (fz - z < 0 ? z - fz : fz - z);
        if (ax > bx + 16) {
            move_axis(p, w, 1, -STEP_UP);
            if (p->y > y + FIX_ONE / 64) {
                p->dip -= p->y - y;             /* the eyes come up after it */
                p->fall_top = p->y;
                return over;
            }
        }
    }
    p->x = fx, p->y = y, p->z = fz;
    return stop;
}

/* the stride and the eyes' spring, after a step of ms */
static void eyes(Player *p, fix dt)
{
    const fix ax = p->vx < 0 ? -p->vx : p->vx, az = p->vz < 0 ? -p->vz : p->vz;
    const fix speed = ax > az ? ax + az * 3 / 8 : az + ax * 3 / 8;     /* within 7% */
    /* a stride (two steps) is 2.6 blocks walking, 3.3 running */
    p->step_phase = (p->step_phase +
                     (fmul(speed, dt) * 10 >> 8) * (ANGLE_STEPS / (p->running ? 33 : 26)) / 256) & ANGLE_MASK;
    fix amp = p->on_ground && !p->in_water ? fdiv(speed, WALK_SPEED) : 0;
    amp = amp > FIX_FRAC(13, 10) ? FIX_FRAC(13, 10) : amp;
    p->step_amp = toward(p->step_amp, amp, 7 * dt);
    if (!p->step_amp)
        p->step_phase = 0;
    if (p->dip || p->dip_v) {
        p->dip_v -= fmul(fmul(DIP_K, p->dip) + fmul(DIP_C, p->dip_v), dt);
        p->dip += fmul(p->dip_v, dt);
        if (p->dip > -FIX_ONE / 256 && p->dip < FIX_ONE / 256 && p->dip_v > -FIX_ONE / 16 &&
            p->dip_v < FIX_ONE / 16)
            p->dip = p->dip_v = 0;      /* at rest exactly: the picture can stand still */
    }
}

/* What you stand on: under your middle, or else under a corner of you. */
static Block under_feet(const Player *p, const World *w)
{
    static const int8_t AT[5][2] = {{0, 0}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
    for (int k = 0; k < 5; k++) {
        const Block b = world_get(w, FLOOR(p->x + AT[k][0] * (P_HALF - 64)), FLOOR(p->y - FIX_ONE / 16), FLOOR(p->z + AT[k][1] * (P_HALF - 64)));
        if (block_solid(b))
            return b;
    }
    return B_AIR;
}

/* On the wings, for ms: they fall slowly, faster the steeper you look down, and what speed that
 * gives carries you, or up again when you look up. (The genre's own rule, 50 ms at a time there.) */
static void glide(Player *p, int ms)
{
    const fix k = FIX_FRAC(ms, 50), sn = fsin(p->pitch), cs = fcos(p->pitch), c2 = fmul(cs, cs), hx = fsin(p->yaw), hz = fcos(p->yaw);
    fix flat = fsqrt(fmul(p->vx, p->vx) + fmul(p->vz, p->vz));
    if (p->boost_ms > 0) {                              /* a rocket: soon as fast as they bear, the way you look */
        const fix s = fmul(k, FIX_FRAC(3, 10));
        p->boost_ms -= ms;
        p->vx += fmul(s, fmul(fmul(hx, cs), GLIDE_MOST) - p->vx), p->vz += fmul(s, fmul(fmul(hz, cs), GLIDE_MOST) - p->vz);
        p->vy += fmul(s, fmul(sn, GLIDE_MOST) - p->vy);
        return;
    }
    p->vy += fmul(k, fmul(FIX_FRAC(16, 10), c2 * 3 / 4 - FIX_ONE));
    if (p->vy < 0) {                                    /* the air under them: falling turns into going on */
        const fix lift = fmul(k, fmul(-p->vy / 10, c2));
        p->vy += lift, p->vx += fmul(hx, lift), p->vz += fmul(hz, lift);
    }
    if (sn > 0) {                                       /* looking up: speed turns into height */
        const fix up = fmul(k, fmul(flat, sn) / 25);
        p->vx -= fmul(hx, up), p->vz -= fmul(hz, up), p->vy += up * 16 / 5;
    }
    p->vx += fmul(k, fmul(hx, flat) - p->vx) / 10, p->vz += fmul(k, fmul(hz, flat) - p->vz) / 10;
    p->vx -= fmul(k, p->vx) / 100, p->vz -= fmul(k, p->vz) / 100, p->vy -= fmul(k, p->vy) / 50;
    flat = fsqrt(fmul(p->vx, p->vx) + fmul(p->vz, p->vz));
    if (flat > GLIDE_MOST)
        p->vx = fmul(p->vx, fdiv(GLIDE_MOST, flat)), p->vz = fmul(p->vz, fdiv(GLIDE_MOST, flat));
}

static void step(Player *p, const World *w, const Input *in, int ms)
{
    fix dt = FIX_FRAC(ms, 1000);
    p->yaw = (p->yaw + ease_turn(&p->turn_v[0], &p->turn_rem[0], in->turn_x, p->scope, ms)) & ANGLE_MASK;
    p->pitch = clampi(p->pitch + ease_turn(&p->turn_v[1], &p->turn_rem[1], in->turn_y, p->scope, ms),
                      -PITCH_MAX, PITCH_MAX);
    const int was_in_water = p->in_water;
    const int knee = water_at(w, p->x, p->y + FIX_FRAC(1, 2), p->z), foot = water_at(w, p->x, p->y + FIX_FRAC(1, 16), p->z);
    p->in_water = knee != LIQUID_NONE;
    p->in_lava = knee == LIQUID_LAVA || foot == LIQUID_LAVA;
    if (p->in_water && !was_in_water && p->vy < -FIX(4))
        p->splash = -p->vy;

    /* walking: quickly to the wished speed (ACC_*) */
    fix sy = fsin(p->yaw), cy = fcos(p->yaw);
    fix wx = in->move_z * sy + in->move_x * cy;
    fix wz = in->move_z * cy - in->move_x * sy;
    if (in->move_x && in->move_z)
        wx = fmul(wx, FIX_FRAC(7071, 10000)), wz = fmul(wz, FIX_FRAC(7071, 10000));
    const Block at_feet = world_get(w, FLOOR(p->x), FLOOR(p->y), FLOOR(p->z));
    const Block at_knee = world_get(w, FLOOR(p->x), FLOOR(p->y + FIX_ONE / 2), FLOOR(p->z));
    p->on_ladder = !p->flying && (shape_ladder(at_feet) || shape_ladder(at_knee) || shape_vine(at_feet) || shape_vine(at_knee));
    const int web = !p->flying && (at_feet == S_WEB || at_knee == S_WEB || world_get(w, FLOOR(p->x), FLOOR(p->y + P_EYE), FLOOR(p->z)) == S_WEB);
    const fix brewed = p->flying || p->in_water ? 256 : 256 + p->pace;
    const fix speed = (p->flying ? p->running ? 2 * FLY_SPEED : FLY_SPEED : p->in_water ? SWIM_SPEED : p->slowed ? WALK_SPEED / 4
                       : p->sneaking ? SNEAK_SPEED + WALK_SPEED * p->hush * 3 / 20 : p->running ? RUN_SPEED : WALK_SPEED) * (web ? 2 : p->chill_ms || p->in_lava ? 5 : 8) / 8 * brewed / 256;
    p->chill_ms = p->chill_ms > ms ? p->chill_ms - ms : 0;
    p->lift_ms = p->lift_ms > ms ? p->lift_ms - ms : 0;
    const Block on = p->on_ground ? under_feet(p, w) : B_AIR;
    const fix acc = fmul(p->flying ? ACC_START : p->in_water ? ACC_SWIM : !p->on_ground ? ACC_AIR : on == B_ICE || on == B_PACKED_ICE ? ACC_ICE
                         : in->move_x || in->move_z ? ACC_START : ACC_STOP, dt);
    fix along_x = 0, along_z = 0;           /* running water takes you along */
    if (foot && !p->flying)
        water_drift(w, p->x, p->y + FIX_FRAC(1, 16), p->z, &along_x, &along_z);
    /* wings open with the jump key in a fall, and close on the ground */
    if (in->jump && !p->jump_was && p->winged && !p->on_ground && p->off_ms >= EDGE_MS && p->vy < 0 && !p->flying && !p->in_water && !p->on_ladder && !web)
        p->gliding = 1;
    p->jump_was = in->jump;
    if (!p->winged || p->on_ground || p->flying || p->in_water || p->in_lava || p->on_ladder || web)
        p->gliding = 0;
    if (!p->gliding)
        p->boost_ms = 0;
    if (!p->gliding)
        p->vx = toward(p->vx, fmul(wx, speed) + along_x, acc), p->vz = toward(p->vz, fmul(wz, speed) + along_z, acc);

    if (p->gliding) {
        glide(p, ms);
    } else if (p->flying) {
        p->vy = toward(p->vy, in->jump ? FIX_FRAC(75, 10) : in->sneak ? -FIX_FRAC(75, 10) : 0, 60 * dt);
    } else if (p->in_water) {
        p->vy -= fmul(FIX(6), dt);
        if (p->vy < -FIX(3))            /* water slows a fall within about 3 blocks */
            p->vy += fmul(-FIX(3) - p->vy, 12 * dt);
        if (in->jump) {
            /* up; slowly once at the surface, so you float there rather than hop */
            const int under = water_at(w, p->x, p->y + FIX_FRAC(3, 4), p->z);
            p->vy = toward(p->vy, under ? FIX(3) : FIX_FRAC(12, 10), 40 * dt);
        }
    } else if (p->lift_ms) {
        p->vy = toward(p->vy, FIX_FRAC(9, 10), 14 * dt), p->fall_top = p->y;
    } else {
        const int soft = p->feather && p->vy <= 0;
        p->vy -= fmul(soft ? GRAVITY / 8 : GRAVITY, dt);
        if (p->vy < (soft ? -FALL_SOFT : -FALL_MAX))
            p->vy = soft ? -FALL_SOFT : -FALL_MAX;
        if (in->jump && (p->on_ground || p->off_ms < EDGE_MS))
            p->vy = LEAPS[p->leap], p->off_ms = EDGE_MS, p->jumped++;
        if (p->on_ladder)               /* down it slowly (sneaking: hold on) */
            p->vy = p->vy < -FIX(3) || in->sneak ? (in->sneak ? 0 : -FIX(3)) : p->vy;
        if (web)                        /* a cobweb: you hang in it, and sink */
            p->vy = in->jump ? FIX_FRAC(6, 10) : -FIX_FRAC(6, 10);
    }

    const int blocked = walk(p, w, fmul(p->vx, dt), fmul(p->vz, dt)), stop_x = blocked & 1, stop_z = blocked & 2;
    if (p->on_ladder && ((blocked && (wx || wz)) || in->jump))
        p->vy = FIX_FRAC(235, 100);       /* up it: into the wall, or the jump key */
    if (stop_x)
        p->vx = 0;
    if (stop_z)
        p->vz = 0;
    /* Out of the water: swimming up only floats the feet to half a block under the surface,
     * so no bank could be reached (2026-12-21). Swimming into an edge with the feet in water
     * and the head out of it (at the surface, or wading) jumps as from the ground, which
     * clears a bank a block above the water. Deeper down nothing happens: swim up first. */
    if (blocked && (wx || wz) && p->vy <= 0 &&
        (p->in_water || (foot && liquid_high(world_get(w, FLOOR(p->x), FLOOR(p->y + FIX_FRAC(1, 8)), FLOOR(p->z))) == 8)) &&
        water_at(w, p->x, p->y + FIX_FRAC(1, 8), p->z) && !water_at(w, p->x, p->y + P_HEIGHT, p->z))
        p->vy = JUMP_SPEED;
    fix dy = fmul(p->vy, dt);
    int stopped = move_axis(p, w, 1, dy);
    const int was_on_ground = p->on_ground;
    p->on_ground = stopped && dy < 0;
    if (p->on_ground && !was_on_ground && p->vy < -FIX(3))
        player_knock(p, -p->vy * 2 / 5);        /* landing: a dip as deep as the fall */
    p->off_ms = p->on_ground ? 0 : p->off_ms < EDGE_MS ? p->off_ms + ms : EDGE_MS;
    const fix fell_at = p->vy;
    const Block onto = p->on_ground && !was_on_ground ? under_feet(p, w) : B_AIR;
    if (stopped)
        p->vy = 0;
    /* falls: from the highest point since last on the ground or in water */
    if (p->flying && p->on_ground)
        p->flying = 0;                  /* landed */
    if (p->in_water || p->flying || p->on_ladder || web || (p->gliding && p->vy > -FIX(10)) || p->y > p->fall_top || was_on_ground)
        p->fall_top = p->y;
    if (p->on_ground && !was_on_ground) {
        const fix fell = water_at(w, p->x, p->y + FIX_ONE / 16, p->z) ? 0 : p->fall_top - p->y;
        p->landed += onto == B_SLIME && !p->sneaking ? 0 : onto == B_HAY ? fell / 5 : shape_bed(onto) ? fell / 2 : fell;
        if (fell > FIX_ONE && (world_get(w, FLOOR(p->x), FLOOR(p->y - FIX_ONE / 16), FLOOR(p->z)) == S_DRIP + DRIP_TIP || at_feet == S_DRIP + DRIP_TIP))
            p->landed += fell + FIX(2);     /* onto a spike: twice as far, and two more */
        p->landed = p->feather ? 0 : p->landed > FIX(p->leap) ? p->landed - FIX(p->leap) : 0;
        p->fall_top = p->y;
        if (!p->sneaking && fell_at < -FIX(3) && (onto == B_SLIME || shape_bed(onto)))        /* up again */
            p->vy = -fell_at * (onto == B_SLIME ? 13 : 9) / 16, p->on_ground = 0, p->off_ms = EDGE_MS, p->dip_v = 0;
    }
    p->duck = toward(p->duck, p->sneaking ? SNEAK_DOWN : 0, 3 * dt);
    eyes(p, dt);
    p->head_in_water = water_at(w, p->x, p->y + P_EYE, p->z) != LIQUID_NONE;
}

void player_update(Player *p, const World *w, const Input *in, int dt_ms)
{
    const int slow = p->scope > 1 ? p->scope : 1, lx = in->look_dx + p->look_rem[0], ly = in->look_dy + p->look_rem[1];
    p->look_rem[0] = lx % slow, p->look_rem[1] = ly % slow;
    p->yaw = (p->yaw + lx / slow) & ANGLE_MASK;
    p->pitch = clampi(p->pitch + ly / slow, -PITCH_MAX, PITCH_MAX);
    p->landed = p->splash = 0, p->jumped = 0;
    p->sneaking = in->sneak && !p->flying && !p->in_water;
    /* running: two taps forward, until forward is let go */
    p->tap_ms = p->tap_ms > dt_ms ? p->tap_ms - dt_ms : 0;
    const int fwd = in->move_z > 0;
    if (!fwd || p->sneaking || p->hungry)
        p->running = 0;
    else if (!p->fwd_was && p->tap_ms)
        p->running = 1;
    if (fwd && !p->fwd_was)
        p->tap_ms = TAP_MS;
    p->fwd_was = fwd;
    /* flying, where you may: two quick jumps start it, and stop it */
    p->up_ms = p->up_ms > dt_ms ? p->up_ms - dt_ms : 0;
    if (!p->can_fly)
        p->flying = 0;
    else if (in->jump && !p->up_was) {
        if (p->up_ms)
            p->flying = !p->flying, p->up_ms = 0, p->vy = 0;
        else
            p->up_ms = TAP_MS;
    }
    p->up_was = in->jump;
    if (dt_ms > 250)
        dt_ms = 250;                   /* after a long stall, don't jump far ahead */
    while (dt_ms > 0) {
        int ms = dt_ms > 20 ? 20 : dt_ms;
        step(p, w, in, ms);
        dt_ms -= ms;
    }
}
