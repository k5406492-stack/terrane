#include "player.h"

#define WALK_SPEED  FIX_FRAC(43, 10)   /* blocks per second */
#define RUN_SPEED   FIX_FRAC(62, 10)
#define SWIM_SPEED  FIX_FRAC(22, 10)
/* Blocks a second gained in a second. Full walking speed takes 0.1 s: enough to see a start
 * and a stop, too short to feel as sliding on a keypad. */
#define ACC_START   FIX(44)
#define ACC_STOP    FIX(56)
#define ACC_AIR     FIX(24)            /* a jump keeps most of its way */
#define ACC_SWIM    FIX(13)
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
#define JUMP_SPEED  FIX_FRAC(85, 10)   /* reaches about 1.3 blocks */
#define FALL_MAX    FIX(40)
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

static int box_hits(const World *w, fix x, fix y, fix z)
{
    int x0 = FLOOR(x - P_HALF), x1 = FLOOR(x + P_HALF - 1);
    int y0 = FLOOR(y), y1 = FLOOR(y + P_HEIGHT - 1);
    int z0 = FLOOR(z - P_HALF), z1 = FLOOR(z + P_HALF - 1);
    for (int bx = x0; bx <= x1; bx++)
        for (int by = y0; by <= y1; by++)
            for (int bz = z0; bz <= z1; bz++)
                if (solid(w, bx, by, bz))
                    return 1;
    return 0;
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
        if (!box_hits(w, p->x, p->y, p->z))
            continue;
        /* back up to touch the block we ran into */
        if (axis == 1)
            *c = d < 0 ? FIX(FLOOR(*c) + 1) : FIX(FLOOR(*c + P_HEIGHT - 1)) - P_HEIGHT;
        else
            *c = d < 0 ? FIX(FLOOR(*c - P_HALF) + 1) + P_HALF : FIX(FLOOR(*c + P_HALF - 1)) - P_HALF;
        if (box_hits(w, p->x, p->y, p->z))
            *c = old;
        return 1;
    }
    return 0;
}

fix player_eye(const Player *p)
{
    if (!player_bob)
        return P_EYE;
    return P_EYE + p->dip + fmul(fmul(p->step_amp, BOB_HEIGHT), fsin(2 * p->step_phase));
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
static int ease_turn(int *v, int *rem, int want, int ms)
{
    const int to = want * TURN_SPEED;
    const int most = (want && (want > 0) == (*v >= 0) ? TURN_START : TURN_STOP) * ms / 1000;
    *v = *v < to - most ? *v + most : *v > to + most ? *v - most : to;
    if (!*v)
        return *rem = 0;
    const int all = *v * ms + *rem;
    *rem = all % 1000;
    return all / 1000;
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

static void step(Player *p, const World *w, const Input *in, int ms)
{
    fix dt = FIX_FRAC(ms, 1000);
    p->yaw = (p->yaw + ease_turn(&p->turn_v[0], &p->turn_rem[0], in->turn_x, ms)) & ANGLE_MASK;
    p->pitch = clampi(p->pitch + ease_turn(&p->turn_v[1], &p->turn_rem[1], in->turn_y, ms),
                      -PITCH_MAX, PITCH_MAX);
    const int was_in_water = p->in_water;
    p->in_water = block_liquid(world_get(w, FLOOR(p->x), FLOOR(p->y + FIX_FRAC(1, 2)), FLOOR(p->z)));

    if (p->in_water && !was_in_water && p->vy < -FIX(4))
        p->splash = -p->vy;

    /* walking: quickly to the wished speed (ACC_*) */
    fix sy = fsin(p->yaw), cy = fcos(p->yaw);
    fix wx = in->move_z * sy + in->move_x * cy;
    fix wz = in->move_z * cy - in->move_x * sy;
    if (in->move_x && in->move_z)
        wx = fmul(wx, FIX_FRAC(7071, 10000)), wz = fmul(wz, FIX_FRAC(7071, 10000));
    const fix speed = (p->in_water ? SWIM_SPEED : p->running ? RUN_SPEED : WALK_SPEED) * (p->chill_ms ? 5 : 8) / 8;
    p->chill_ms = p->chill_ms > ms ? p->chill_ms - ms : 0;
    const fix acc = fmul(p->in_water ? ACC_SWIM : !p->on_ground ? ACC_AIR
                         : in->move_x || in->move_z ? ACC_START : ACC_STOP, dt);
    p->vx = toward(p->vx, fmul(wx, speed), acc);
    p->vz = toward(p->vz, fmul(wz, speed), acc);

    if (p->in_water) {
        p->vy -= fmul(FIX(6), dt);
        if (p->vy < -FIX(3))            /* water slows a fall within about 3 blocks */
            p->vy += fmul(-FIX(3) - p->vy, 12 * dt);
        if (in->jump) {
            /* up; slowly once at the surface, so you float there rather than hop */
            const int under = block_liquid(world_get(w, FLOOR(p->x), FLOOR(p->y + FIX_FRAC(3, 4)),
                                                     FLOOR(p->z)));
            p->vy = toward(p->vy, under ? FIX(3) : FIX_FRAC(12, 10), 40 * dt);
        }
    } else {
        p->vy -= fmul(GRAVITY, dt);
        if (p->vy < -FALL_MAX)
            p->vy = -FALL_MAX;
        if (in->jump && (p->on_ground || p->off_ms < EDGE_MS))
            p->vy = JUMP_SPEED, p->off_ms = EDGE_MS;
    }

    const int stop_x = move_axis(p, w, 0, fmul(p->vx, dt)), stop_z = move_axis(p, w, 2, fmul(p->vz, dt));
    const int blocked = stop_x | stop_z;
    if (stop_x)
        p->vx = 0;
    if (stop_z)
        p->vz = 0;
    /* Out of the water: swimming up only floats the feet to half a block under the surface,
     * so no bank could be reached (2026-12-21). Swimming into an edge with the feet in water
     * and the head out of it (at the surface, or wading) jumps as from the ground, which
     * clears a bank a block above the water. Deeper down nothing happens: swim up first. */
    if (blocked && (wx || wz) && p->vy <= 0 &&
        block_liquid(world_get(w, FLOOR(p->x), FLOOR(p->y + FIX_FRAC(1, 8)), FLOOR(p->z))) &&
        !block_liquid(world_get(w, FLOOR(p->x), FLOOR(p->y + P_HEIGHT), FLOOR(p->z))))
        p->vy = JUMP_SPEED;
    fix dy = fmul(p->vy, dt);
    int stopped = move_axis(p, w, 1, dy);
    const int was_on_ground = p->on_ground;
    p->on_ground = stopped && dy < 0;
    if (p->on_ground && !was_on_ground && p->vy < -FIX(3))
        player_knock(p, -p->vy * 2 / 5);        /* landing: a dip as deep as the fall */
    p->off_ms = p->on_ground ? 0 : p->off_ms < EDGE_MS ? p->off_ms + ms : EDGE_MS;
    if (stopped)
        p->vy = 0;
    /* falls: from the highest point since last on the ground or in water */
    if (p->in_water || p->y > p->fall_top || was_on_ground)
        p->fall_top = p->y;
    if (p->on_ground && !was_on_ground) {
        p->landed += p->fall_top - p->y;
        p->fall_top = p->y;
    }
    eyes(p, dt);
    p->head_in_water = block_liquid(world_get(w, FLOOR(p->x), FLOOR(p->y + P_EYE), FLOOR(p->z)));
}

void player_update(Player *p, const World *w, const Input *in, int dt_ms)
{
    p->yaw = (p->yaw + in->look_dx) & ANGLE_MASK;
    p->pitch = clampi(p->pitch + in->look_dy, -PITCH_MAX, PITCH_MAX);
    p->landed = p->splash = 0;
    /* running: two taps forward, or the run key, until forward is let go */
    p->tap_ms = p->tap_ms > dt_ms ? p->tap_ms - dt_ms : 0;
    const int fwd = in->move_z > 0;
    if (!fwd)
        p->running = 0;
    else if (in->run || (!p->fwd_was && p->tap_ms))
        p->running = 1;
    if (fwd && !p->fwd_was)
        p->tap_ms = TAP_MS;
    p->fwd_was = fwd;
    if (dt_ms > 250)
        dt_ms = 250;                   /* after a long stall, don't jump far ahead */
    while (dt_ms > 0) {
        int ms = dt_ms > 20 ? 20 : dt_ms;
        step(p, w, in, ms);
        dt_ms -= ms;
    }
}
