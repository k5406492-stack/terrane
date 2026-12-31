#include "boat.h"
#include "assets.h"
#include "gait.h"
#include "game.h"
#include "skins.h"
#include "you.h"
#include <string.h>

#define F(hundredths) FIX_FRAC(hundredths, 100)
#define WIDE F(58)                    /* half the square it needs room for: it turns freely in it */
#define DEEP (FIX_ONE / 16)           /* so much of it is under water */
#define SEAT (-F(42))                 /* your feet from its floor, when you sit (you.h: the hip is at 0.7) */
#define REACH_BOAT REACH_SURVIVAL
#define TURN DEG(110)                 /* a second */
#define STRUCK_MS 320                 /* one blow after another */
#define FORGET_MS 2500                /* and blows are forgotten */
#define BLOWS 3

void boats_reset(Boats *b)
{
    memset(b, 0, sizeof *b);
    b->riding = b->at = -1;
}

int boats_count(const Boats *b)
{
    int n = 0;
    for (int i = 0; i < BOATS_MAX; i++)
        n += b->b[i].alive;
    return n;
}

int boats_put(Boats *b, int realm, fix x, fix y, fix z, int yaw)
{
    int at = -1;
    for (int i = 0; i < BOATS_MAX; i++)            /* a free one, or the one put there longest ago */
        if (i != b->riding && (at < 0 || (b->b[at].alive && (!b->b[i].alive || b->b[i].order < b->b[at].order))))
            at = i;
    Boat *const o = &b->b[at];
    memset(o, 0, sizeof *o);
    o->alive = 1, o->realm = (uint8_t)realm, o->yaw = yaw & ANGLE_MASK;
    o->x = x, o->y = y, o->z = z, o->order = ++b->order;
    return at;
}

/* ---- the water and the ground ---- */

static int wall(const World *w, int x, int y, int z)
{
    return !world_loaded(w, x, z) || x < -WORLD_LIMIT || x >= WORLD_LIMIT || z < -WORLD_LIMIT || z >= WORLD_LIMIT ||
           block_solid(world_get(w, x, y, z));
}

/* Is there room for one at (x, y, z)? A bank level with the water stops it. */
static int room(const World *w, fix x, fix y, fix z)
{
    const int y0 = FLOOR(y + F(1)), y1 = FLOOR(y + F(50));
    for (int bx = FLOOR(x - WIDE); bx <= FLOOR(x + WIDE); bx++)
        for (int bz = FLOOR(z - WIDE); bz <= FLOOR(z + WIDE); bz++)
            if (wall(w, bx, y0, bz) || (y1 != y0 && wall(w, bx, y1, bz)))
                return 0;
    return 1;
}

/* The liquid it lies in or on: which, and where its top is; B_AIR: none. */
static int liquid_under(const World *w, const Boat *b, fix *top)
{
    const int x = FLOOR(b->x), z = FLOOR(b->z);
    int y = FLOOR(b->y + DEEP + F(1));
    if (y > 0 && !block_liquid(world_get(w, x, y, z)))
        y--;
    const Block in = world_get(w, x, y, z);
    if (!block_liquid(in))
        return B_AIR;
    while (y + 1 < WORLD_H && block_liquid(world_get(w, x, y + 1, z)))
        y++;
    *top = FIX(y) + liquid_high(world_get(w, x, y, z)) * (FIX_ONE / 8);
    return in;
}

/* What it lies on when it isn't afloat: the block, or B_AIR. */
static int ground_under(const World *w, const Boat *b)
{
    const int y = FLOOR(b->y - F(3));
    int on = B_AIR;
    for (int bx = FLOOR(b->x - F(45)); bx <= FLOOR(b->x + F(45)); bx++)
        for (int bz = FLOOR(b->z - F(45)); bz <= FLOOR(b->z + F(45)); bz++)
            if (wall(w, bx, y, bz))
                on = on == B_AIR || (bx == FLOOR(b->x) && bz == FLOOR(b->z)) ? world_get(w, bx, y, bz) : on;
    return on;
}

/* ---- you in it ---- */

/* You sit where it is: all that walking and swimming would have set is still. */
void ride_seat(Game *g, fix x, fix y, fix z, int yaw, int row)
{
    Player *const p = &g->player;
    p->x = x, p->y = y + SEAT, p->z = z;
    p->vx = p->vy = p->vz = 0;
    p->on_ground = 1, p->in_water = p->in_lava = p->head_in_water = p->on_ladder = 0;
    p->landed = p->splash = 0, p->fall_top = p->y;
    p->running = p->flying = p->sneaking = p->jumped = p->off_ms = 0;
    p->step_amp = p->duck = p->dip = p->dip_v = 0;
    g->you.sits = 1, g->you.seat_yaw = yaw, g->you.row = row;
}

static void seat(Game *g, const Boat *b) { ride_seat(g, b->x, b->y, b->z, b->yaw, b->row); }

/* You are in it no longer (you stay where you are). */
void boats_leave(Game *g)
{
    if (g->boats.riding >= 0)
        g->boats.riding = -1, g->you.sits = 0;
}

/* Out of it: on land beside it if there is some, the side you look to first; else into the water. */
void ride_out(Game *g, fix fx, fix fy, fix fz)
{
    const World *const w = &g->world;
    const int level = FLOOR(fy + F(30));
    for (int wet = 0; wet < 2; wet++)
        for (int k = 0; k < 24; k++) {
            /* round it, near and then further, to the left and right of where you look in turn */
            const int turn = (k % 8 + 1) / 2 * DEG(45) * (k & 1 ? 1 : -1), a = g->player.yaw + turn;
            const fix out = F(105) + (k / 8) * F(45);
            const fix x = fx + fmul(fsin(a), out), z = fz + fmul(fcos(a), out);
            const int bx = FLOOR(x), bz = FLOOR(z);
            for (int up = 1; up >= -1; up--) {
                const int y = level + up;
                const Block in = world_get(w, bx, y, bz), under = world_get(w, bx, y - 1, bz);
                if (wall(w, bx, y, bz) || wall(w, bx, y + 1, bz) || (wet ? !block_liquid(in) || liquid_kind(in) == LIQUID_LAVA : block_liquid(in) || !block_solid(under)))
                    continue;
                player_place(&g->player, w, FIX(bx) + FIX_ONE / 2, FIX(y), FIX(bz) + FIX_ONE / 2);
                return;
            }
        }
    player_place(&g->player, w, fx, fy + F(60), fz);          /* no room anywhere: you stand up in it */
}

void boats_loaded(Game *g)
{
    for (int i = 0; i < BOATS_MAX; i++) {
        const Boat *const b = &g->boats.b[i];
        const fix up = b->y + SEAT - g->player.y;
        if (b->alive && b->realm == g->world.realm && b->x == g->player.x && b->z == g->player.z && up > -FIX(2) && up < FIX(2)) {
            g->boats.riding = i;
            seat(g, b);
            return;
        }
    }
}

/* A step along x and z: 1 if it could go there. */
static int slide(const World *w, Boat *b, fix dx, fix dz)
{
    const int free = room(w, b->x + dx, b->y, b->z + dz) || !room(w, b->x, b->y, b->z);     /* (shut in: let it out) */
    if (free)
        b->x += dx, b->z += dz;
    return free;
}

/* So much of v is gone after ms, losing `part` of itself (in hundredths) a second. */
static fix slower(fix v, int part, int ms)
{
    const int left = 1000 - part * ms / 100;
    return left <= 0 ? 0 : (fix)((int64_t)v * left / 1000);
}

/* One boat, ms on: carried by water, falling, sliding on. row: -1, 0, 1. */
static void go_on(Game *g, Boat *b, int row, int ms)
{
    const World *const w = &g->world;
    const fix t = FIX_FRAC(ms, 1000);
    int drag = 900, push = 0;
    fix top;
    const int in = liquid_under(w, b, &top);
    if (liquid_kind((Block)in) == LIQUID_LAVA) {
        b->alive = 0;
        chips_puff(&g->chips, b->x, b->y + F(30), b->z, FIX_ONE / 2, 250, 150, 40, 8);
        if (g->boats.riding == (int)(b - g->boats.b))
            boats_leave(g);
        return;
    }
    const fix afloat = in ? top - DEEP : 0;
    if (in && b->y <= afloat + F(2)) {              /* on the water, or coming up to it */
        b->vy = 0;
        b->y = toward(b->y, afloat, 3 * t);
        drag = 110, push = 880;                     /* (8 blocks a second, in the end) */
        fix ax, az;
        if (water_drift(w, b->x, b->y + DEEP / 2, b->z, &ax, &az))
            b->vx += fmul(ax, 3 * t), b->vz += fmul(az, 3 * t);
    } else {
        const int on = ground_under(w, b);
        if (on != B_AIR && b->vy <= 0) {
            b->y = FIX(FLOOR(b->y - F(3)) + 1), b->vy = 0;
            const int icy = on == B_ICE || on == B_PACKED_ICE;
            drag = icy ? 40 : 700, push = icy ? 480 : 700;
        } else {
            b->vy = b->vy - 20 * t < -FIX(30) ? -FIX(30) : b->vy - 20 * t;
            fix down = fmul(b->vy, t);
            while (down < 0) {                      /* (never past a block or the water in one go) */
                const fix d = down < -FIX_ONE / 2 ? -FIX_ONE / 2 : down;
                b->y += d, down -= d;
                if (ground_under(w, b) != B_AIR || liquid_under(w, b, &top))
                    break;
            }
            if (b->y < 0)
                b->alive = 0;
            drag = 30;
        }
    }
    const fix s = fsin(b->yaw), c = fcos(b->yaw);
    /* what it does along its keel lasts, what it does sideways the water stops */
    fix on = fmul(b->vx, s) + fmul(b->vz, c), side = fmul(b->vx, c) - fmul(b->vz, s);
    on = slower(on, drag, ms) + row * (fix)((int64_t)push * t / 100) * (row < 0 ? 1 : 2) / 2;
    side = slower(side, drag > 300 ? drag : 300, ms);
    if (!row && size_of(on) < FIX_ONE / 24)
        on = 0;
    if (size_of(side) < FIX_ONE / 24)
        side = 0;
    b->vx = fmul(on, s) + fmul(side, c), b->vz = fmul(on, c) - fmul(side, s);
    if (!b->vx && !b->vz)
        return;
    fix dx = fmul(b->vx, t), dz = fmul(b->vz, t);
    if (!slide(w, b, dx, 0))
        b->vx = 0;
    if (!slide(w, b, 0, dz))
        b->vz = 0;
}

int boats_ride(Game *g, const Input *in, int dt)
{
    if (g->boats.riding < 0)
        return 0;
    Boat *const b = &g->boats.b[g->boats.riding];
    Player *const p = &g->player;
    if (!b->alive || b->realm != g->world.realm) {
        boats_leave(g);
        return 0;
    }
    if (in->sneak) {
        boats_leave(g);
        ride_out(g, b->x, b->y, b->z);
        return 1;
    }
    dt = dt > 250 ? 250 : dt;
    const int want = clampi(in->turn_x + in->move_x, -1, 1) * TURN;
    b->turn = toward(b->turn, want, TURN * 4 * dt / 1000 + 1);
    const int by = b->turn * dt / 1000;
    b->yaw = (b->yaw + by) & ANGLE_MASK;
    p->yaw = (p->yaw + by + in->look_dx) & ANGLE_MASK;
    p->pitch = clampi(p->pitch + in->look_dy + in->turn_y * DEG(90) * dt / 1000, -PITCH_MAX, PITCH_MAX);
    for (int left = dt; left > 0 && b->alive; left -= 25)
        go_on(g, b, in->move_z, left < 25 ? left : 25);
    if (g->boats.riding < 0)
        return 1;
    /* the oars: a stroke in 0.9 s, and to rest between two */
    if (in->move_z || want)
        b->row = (b->row + (in->move_z < 0 ? -1 : 1) * ANGLE_STEPS * dt / 900) & ANGLE_MASK;
    else if (b->row)
        b->row = b->row + ANGLE_STEPS * dt / 900 >= ANGLE_STEPS ? 0 : b->row + ANGLE_STEPS * dt / 900;
    seat(g, b);
    return 1;
}

void boats_update(Game *g, int dt)
{
    dt = dt > 250 ? 250 : dt;
    for (int i = 0; i < BOATS_MAX; i++) {
        Boat *const b = &g->boats.b[i];
        if (!b->alive || b->realm != g->world.realm || !world_loaded(&g->world, FLOOR(b->x), FLOOR(b->z)))
            continue;
        b->hit_ms = b->hit_ms > dt ? b->hit_ms - dt : 0;
        if (!b->hit_ms)
            b->hits = 0;
        if (i != g->boats.riding)
            for (int left = dt; left > 0 && b->alive; left -= 25)
                go_on(g, b, 0, left < 25 ? left : 25);
    }
}

/* ---- acting on one ---- */

void boats_aim(Game *g)
{
    g->boats.at = -1;
    const Camera c = game_camera(g);
    fix d[3];
    camera_forward(&c, &d[0], &d[1], &d[2]);
    const fix o[3] = {c.x, c.y, c.z};
    for (int i = 0; i < BOATS_MAX; i++) {
        const Boat *const b = &g->boats.b[i];
        if (!b->alive || b->realm != g->world.realm || i == g->boats.riding || size_of(b->x - c.x) > FIX(7) ||
            size_of(b->z - c.z) > FIX(7) || size_of(b->y - c.y) > FIX(7))
            continue;
        const fix lo[3] = {b->x - F(70), b->y, b->z - F(70)}, hi[3] = {b->x + F(70), b->y + F(55), b->z + F(70)};
        const fix t = ray_box(o, d, lo, hi, g->aim < REACH_BOAT ? g->aim : REACH_BOAT);
        if (t >= 0)
            g->boats.at = i, g->aim = t;
    }
    if (g->boats.at >= 0)
        g->target.hit = 0, g->animal_at = g->foe_at = -1;       /* it is what you act on */
}

int boats_use(Game *g, int item)
{
    Boats *const z = &g->boats;
    if (z->at >= 0) {
        z->riding = z->at, z->at = -1;
        seat(g, &z->b[z->riding]);
        g->player.yaw = z->b[z->riding].yaw;
        hand_do(&g->hand, HAND_PUT);
        return 1;
    }
    if (item != I_BOAT)
        return 0;
    int x, y, zz;
    if (!game_liquid_seen(g, &x, &y, &zz) || liquid_kind(world_get(&g->world, x, y, zz)) == LIQUID_LAVA) {
        game_note(g, "A boat needs water");
        return 1;
    }
    if (boats_lay(g, x, y, zz, g->player.yaw))
        game_use_one(g), hand_do(&g->hand, HAND_PUT);
    else
        game_note(g, "No room for a boat there");
    return 1;
}

int boats_lay(Game *g, int x, int y, int zz, int yaw)
{
    const int kind = liquid_kind(world_get(&g->world, x, y, zz));
    if (kind != LIQUID_WATER && kind != LIQUID_GLOW)
        return 0;
    while (y + 1 < WORLD_H && block_liquid(world_get(&g->world, x, y + 1, zz)))
        y++;
    /* by a bank there may be room only a little off: the middle of the cell, then towards you and away */
    const fix up = FIX(y + 1) - DEEP;
    for (int k = 0; k < 9; k++) {
        const fix px = FIX(x) + FIX_ONE / 2 + (k % 3 == 0 ? 0 : k % 3 == 1 ? F(30) : -F(30));
        const fix pz = FIX(zz) + FIX_ONE / 2 + (k / 3 == 0 ? 0 : k / 3 == 1 ? F(30) : -F(30));
        if (!room(&g->world, px, up, pz))
            continue;
        boats_put(&g->boats, g->world.realm, px, up, pz, yaw);
        g->changes++;
        return 1;
    }
    return 0;
}

void boats_blast(Game *g, fix x, fix y, fix z)
{
    for (int i = 0; i < BOATS_MAX; i++) {
        Boat *const b = &g->boats.b[i];
        fix vx, vy, vz;
        if (b->alive && b->realm == g->world.realm && blast_throw(&g->world, x, y, z, b->x, b->y + F(30), b->z, &vx, &vy, &vz))
            b->vx += vx, b->vz += vz, b->vy += vy, b->y += F(5);
    }
}

int boats_struck(Game *g, const Input *in)
{
    if (g->boats.at < 0 || !in->break_held)
        return 0;
    Boat *const b = &g->boats.b[g->boats.at];
    if (b->hit_ms > FORGET_MS - STRUCK_MS)
        return 1;
    hand_do(&g->hand, HAND_SWING);
    b->hits++, b->hit_ms = FORGET_MS;
    chips_puff(&g->chips, b->x, b->y + F(35), b->z, FIX_ONE / 2, 158, 122, 70, 3);
    if (b->hits < BLOWS && g->mode == MODE_SURVIVAL)
        return 1;
    if (g->mode == MODE_SURVIVAL)
        drops_item(&g->drops, I_BOAT, 1, b->x, b->y + F(40), b->z);
    b->alive = 0, g->boats.at = -1;
    g->changes++;
    return 1;
}

/* ---- how it looks ---- */

typedef struct {
    RBox *out;
    int n;
    const Boat *b;
    fix s, c, rock;
} Parts;

/* A part: its middle and half sizes in hundredths of a block along the boat's own axes. */
static RBox *part(Parts *o, int x, int y, int z, int hx, int hy, int hz, int shade)
{
    RBox *const b = &o->out[o->n];
    const fix lx = F(x), lz = F(z);
    *b = (RBox){.x = o->b->x + fmul(lx, o->c) + fmul(lz, o->s), .y = o->b->y + F(y) + (z > 20 ? o->rock : z < -20 ? -o->rock : 0),
                .z = o->b->z - fmul(lx, o->s) + fmul(lz, o->c), .hx = F(hx), .hy = F(hy), .hz = F(hz), .yaw = o->b->yaw,
                .r = 164, .g = 128, .b = 76, .skin = SK_PLANK, .same = 1, .tint = (uint8_t)shade, .tr = 60, .tg = 40, .tb = 20};
    o->n++;
    return b;
}

/* An oar on side -1 or 1: the part of it inside the wall, or the shaft and blade outside. */
static void oar(Parts *o, int side, int outside)
{
    /* it goes back and down in the water, forward over it; at rest it lies level */
    const int sweep = (int)((int64_t)fsin(o->b->row) * DEG(28) >> 16);
    const int dip = o->b->row ? (int)((int64_t)fcos(o->b->row) * DEG(12) >> 16) - DEG(4) : -DEG(8);
    const int yaw = o->b->yaw + side * (DEG(90) - sweep), tilt = dip;
    const fix sn = fsin(yaw), cs = fcos(yaw), ct = fcos(tilt), st = fsin(tilt);
    /* the middle of each piece, so far out along the oar from the wall's top */
    static const int8_t AT[3] = {-16, 34, 72}, HALF[3] = {16, 34, 13};
    for (int k = outside; k < (outside ? 3 : 1); k++) {
        RBox *const b = part(o, side * 49, 50, 6, k == 2 ? 8 : 3, k == 2 ? 2 : 3, HALF[k], k == 2 ? 0 : 60);
        const fix out = F(AT[k]);
        b->x += fmul(sn, fmul(ct, out)), b->z += fmul(cs, fmul(ct, out)), b->y += fmul(st, out);
        b->yaw = yaw & ANGLE_MASK, b->tilt = tilt & ANGLE_MASK, b->skin = SK_FUR;
    }
}

static void side_wall(Parts *o, int side, int split)
{
    if (!split) {
        part(o, side * 48, 27, 0, 6, 21, 86, 0);
        return;
    }
    part(o, side * 48, 27, 58, 6, 21, 28, 0);            /* (one with a corner behind the eye isn't drawn) */
    part(o, side * 48, 27, -58, 6, 21, 28, 0);
}

static void bow(Parts *o, int end, int towards)
{
    for (int k = 0; k < 2; k++)
        if (k != towards)
            part(o, 0, 41, end * 108, 22, 25, 8, 30);
        else
            part(o, 0, 31, end * 92, 42, 23, 8, 0);
}

/* The parts of boat i in the order to draw them: what is behind you in it (or behind its middle),
 * and then the rest (*split of them come first). */
static int boat_parts(const Game *g, int i, const Camera *eye, int inside, RBox *out, int *split)
{
    static int skins;
    if (!skins)
        you_skins(), skins = 1;
    const Boat *const b = &g->boats.b[i];
    Parts o = {.out = out, .b = b, .s = fsin(b->yaw), .c = fcos(b->yaw)};
    if (b->hit_ms > FORGET_MS - STRUCK_MS)              /* struck: it rocks */
        o.rock = fmul(fsin((FORGET_MS - b->hit_ms) * ANGLE_STEPS / STRUCK_MS), F(6));
    const fix dx = eye->x - b->x, dz = eye->z - b->z;
    const fix ex = fmul(dx, o.c) - fmul(dz, o.s), ez = fmul(dx, o.s) + fmul(dz, o.c);
    /* a wall whose inside you see is behind all that is in the boat, one whose outside, in front */
    const int near_side = ex > F(48) ? 1 : ex < -F(48) ? -1 : 0, near_end = ez > F(92) ? 1 : ez < -F(92) ? -1 : 0;
    if (inside)
        part(&o, 0, 6, 45, 42, 6, 40, 90), part(&o, 0, 6, -45, 42, 6, 40, 90);
    else
        part(&o, 0, 6, 0, 42, 6, 86, 90);
    for (int end = -1; end <= 1; end += 2)
        if (end != near_end)
            bow(&o, end, 1);
    for (int side = -1; side <= 1; side += 2)
        if (side != near_side)
            oar(&o, side, 1), side_wall(&o, side, inside), oar(&o, side, 0);
    if (!inside)
        part(&o, 0, 24, -8, 42, 4, 13, 30);
    *split = o.n;
    if (near_side)
        oar(&o, near_side, 0), side_wall(&o, near_side, 0);
    if (near_end)
        bow(&o, near_end, 0);
    if (near_side)
        oar(&o, near_side, 1);
    return o.n;
}

static int shows(const Game *g, int i, const Camera *eye)
{
    const Boat *const b = &g->boats.b[i];
    return b->alive && b->realm == g->world.realm && render_ball_seen(eye, b->x, b->y, b->z, FIX(2));
}

int boats_boxes(const Game *g, const Camera *eye, RBox *out, int max)
{
    int n = 0, split;
    for (int i = 0; i < BOATS_MAX && n + BOAT_BOXES <= max; i++) {
        if (i == g->boats.riding || !shows(g, i, eye))
            continue;
        const int first = n;
        n += boat_parts(g, i, eye, 0, out + n, &split);
        out[first].same = 0;
    }
    return n;
}

int boats_yours(const Game *g, const Camera *eye, int outside, RBox *out, int max)
{
    const int i = g->boats.riding;
    int n = 0, split;
    if (i < 0) {
        return outside ? you_boxes(&g->you, &g->player, &g->hand, g->hurt_ms > 0, &g->world, eye, out, max) : 0;
    }
    RBox parts[BOAT_BOXES];
    const int all = boat_parts(g, i, eye, !outside, parts, &split);
    for (int k = 0; k < split; k++)
        out[n++] = parts[k];
    if (outside) {
        const int you = you_boxes(&g->you, &g->player, &g->hand, g->hurt_ms > 0, &g->world, eye, out + n, max - BOAT_BOXES);
        if (you)
            out[n].same = 1;
        n += you;
    }
    for (int k = split; k < all; k++)
        out[n++] = parts[k];
    out[0].same = 0;
    return n;
}
