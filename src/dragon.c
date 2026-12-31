#include "dragon.h"
#include "game.h"
#include "city.h"
#include "gait.h"
#include "textures.h"
#include "worldgen.h"
#include <stdlib.h>
#include <string.h>

#define F16(n) FIX_FRAC(n, 16)
#define ROUND_R 17                        /* its round: between the fountain and the pillars */
#define ROUND_Y 45
#define FLY FIX(11)
#define SWOOP FIX(17)
#define SWOOP_MS 7000
#define SWOOP_HITS 10
#define PERCH_MS 13000
#define BREATH_MS 2400
#define BREATH_REST_MS 1700
#define BREATH_REACH FIX(9)
#define HEAL_EVERY_MS 500
#define HEAL_REACH FIX(32)
#define DYING_FOR_MS 6500
#define HIT_FLASH_MS 260
#define NECK 5
#define TAIL 11
#define LINK F16(10)                      /* a piece of neck or tail */

void dragon_reset(Dragon *d)
{
    memset(d, 0, sizeof *d);
    d->hp = DRAGON_HP, d->heals = -1;
}

int dragon_here(const Game *g) { return g->world.realm == REALM_END && !g->dragon.beaten; }

static void crystal_at(const Game *g, int i, fix c[3])
{
    int x, y, z;
    worldgen_end_pillar(g->world.seed, i, &x, &y, &z);
    c[0] = FIX(x) + FIX_ONE / 2, c[1] = FIX(y) + F16(18), c[2] = FIX(z) + FIX_ONE / 2;
}

static void trail_fill(Dragon *d)
{
    for (int k = 0; k < DRAGON_TRAIL; k++)
        d->trail_yaw[k] = d->yaw, d->trail_y[k] = d->y;
}

void dragon_arrive(Game *g)
{
    Dragon *const d = &g->dragon;
    d->x = FIX(-ROUND_R), d->y = FIX(ROUND_Y), d->z = 0, d->vy = 0, d->yaw = 0, d->look = 0;
    d->mode = d->hp > 0 ? D_CIRCLE : D_DYING, d->ms = d->hp > 0 ? 9000 : DYING_FOR_MS;
    d->round = DEG(270), d->turns = 2, d->struck = 0;
    d->hit_ms = d->heal_ms = d->breath_ms = d->rest_ms = d->sore = 0, d->heals = -1, d->at = 0, d->blow = (Blow){0};
    trail_fill(d);
}

/* ---- flying ---- */

static fix flat(fix dx, fix dz)
{
    if (abs(dx) > FIX(120) || abs(dz) > FIX(120))       /* (you are out at a city: the squares wouldn't fit) */
        return flat(dx / 256, dz / 256) * 256;
    return fsqrt(fmul(dx, dx) + fmul(dz, dz));
}

/* On towards (tx, ty, tz), so fast, turning no quicker than it can. */
static void fly_to(Game *g, fix tx, fix ty, fix tz, fix fast, int quick, int dt)
{
    Dragon *const d = &g->dragon;
    const fix t = FIX_FRAC(dt, 1000);
    const int off = turn_to(d->yaw, heading(tx - d->x, tz - d->z)), most = quick * dt / 1000 + 1;
    d->yaw = (d->yaw + (off > most ? most : off < -most ? -most : off)) & ANGLE_MASK;
    d->x += fmul(fmul(fsin(d->yaw), fast), t), d->z += fmul(fmul(fcos(d->yaw), fast), t);
    const fix up = ty - d->y > FIX(5) ? FIX(9) : ty - d->y < -FIX(5) ? -FIX(9) : (ty - d->y) * 9 / 5;
    d->vy = toward(d->vy, up, fmul(FIX(18), t));
    d->y += fmul(d->vy, t);
    /* round the pillars, not through them */
    for (int i = 0; i < END_PILLARS; i++) {
        int x, y, z;
        worldgen_end_pillar(g->world.seed, i, &x, &y, &z);
        const fix dx = d->x - FIX(x), dz = d->z - FIX(z), r = FIX(6);
        if (d->y > FIX(y + 2) || size_of(dx) > r || size_of(dz) > r)
            continue;
        const fix far = flat(dx, dz);
        if (far < r && far > FIX_ONE / 8)
            d->x = FIX(x) + fmul(fdiv(dx, far), r), d->z = FIX(z) + fmul(fdiv(dz, far), r);
    }
}

/* Does a pillar stand between it and (tx, tz)? */
static int in_the_way(const Game *g, fix tx, fix tz)
{
    const Dragon *const d = &g->dragon;
    const int ax = FLOOR(d->x), az = FLOOR(d->z), bx = FLOOR(tx) - ax, bz = FLOOR(tz) - az, l2 = bx * bx + bz * bz;
    for (int i = 0; i < END_PILLARS && l2; i++) {
        int x, y, z;
        worldgen_end_pillar(g->world.seed, i, &x, &y, &z);
        const int t = clampi(((x - ax) * bx + (z - az) * bz) * 256 / l2, 0, 256);
        const int dx = ax + bx * t / 256 - x, dz = az + bz * t / 256 - z;
        if (dx * dx + dz * dz < 7 * 7)
            return 1;
    }
    return 0;
}

/* where neck piece k is (NECK: the head): from its body's middle; its way, and how it leans */
static void neck_at(const Dragon *d, int k, fix p[3], int *yaw, int *tilt)
{
    static const int8_t BOW[NECK + 1] = {24, 48, 58, 52, 34, 14};       /* sitting it bends down to you: head some 3 over the ground */
    const int low = d->mode == D_PERCH;
    p[0] = d->x + 2 * fsin(d->yaw), p[1] = d->y + F16(3), p[2] = d->z + 2 * fcos(d->yaw);
    for (int i = 0; i <= k; i++) {
        *yaw = (d->yaw + d->look * (i + 1) / (NECK + 1)) & ANGLE_MASK;
        *tilt = low ? -DEG(BOW[i]) : (int)(fmul(d->vy, DEG(4))) + (int)(fsin(d->beat + i * DEG(40)) * DEG(7) >> 16);
        const fix on = i < k ? LINK : LINK * 3 / 4;
        p[0] += fmul(fmul(fsin(*yaw), fcos(*tilt)), on), p[1] += fmul(fsin(*tilt), on), p[2] += fmul(fmul(fcos(*yaw), fcos(*tilt)), on);
    }
}

/* ---- hurting it ---- */

static void spray(Game *g, fix x, fix y, fix z, int n) { chips_puff(&g->chips, x, y, z, FIX(1), 190, 70, 230, n); }

static void hit(Game *g, int points)
{
    Dragon *const d = &g->dragon;
    if (d->mode == D_DYING || points <= 0)
        return;
    d->hp -= points, d->sore += points, d->hit_ms = HIT_FLASH_MS;
    g->changes++;
    if (d->hp > 0)
        return;
    d->hp = 0, d->mode = D_DYING, d->ms = DYING_FOR_MS, d->heals = -1, d->breath_ms = 0;
    game_note(g, "The dragon falls silent");
}

static void crystal_burst(Game *g, int i)
{
    Dragon *const d = &g->dragon;
    fix c[3];
    if (d->broken >> i & 1)
        return;
    crystal_at(g, i, c);
    d->broken |= (uint8_t)(1u << i);
    g->changes++;
    chips_puff(&g->chips, c[0], c[1], c[2], FIX(2), 255, 190, 250, 14);
    /* who stands near is hurt and thrown; the pillar stands */
    fix vx, vy, vz;
    const fix ox = g->player.x - c[0], oy = g->player.y + FIX_ONE - c[1], oz = g->player.z - c[2];
    if (blast_throw(&g->world, c[0], c[1] + FIX_ONE / 2, c[2], c[0] + ox, c[1] + oy, c[2] + oz, &vx, &vy, &vz)) {
        const fix near = FIX_ONE - fsqrt(fmul(ox, ox) + fmul(oy, oy) + fmul(oz, oz)) / 8;
        game_hurt(g, 1 + FLOOR(16 * near), HURT_BLAST);
        if (!g->player.flying)
            player_push(&g->player, vx / 2, vy / 2, vz / 2);
    }
    if (d->heals == i)
        d->heals = -1, hit(g, 10);
    int left = 0;
    for (int k = 0; k < END_PILLARS; k++)
        left += !(d->broken >> k & 1);
    if (!d->beaten && d->mode != D_DYING)
        game_note(g, left ? "A crystal is gone" : "The last crystal is gone");
}

/* part 1 body, 2 head, 3 + n crystal n; by an arrow: they glance off it while it sits */
static void struck(Game *g, int part, int points, int arrow)
{
    Dragon *const d = &g->dragon;
    fix p[3] = {d->x, d->y, d->z};
    int yaw, tilt;
    if (part >= 3) {
        crystal_burst(g, part - 3);
        return;
    }
    if (part == 2)
        neck_at(d, NECK, p, &yaw, &tilt);
    if (arrow && (d->mode == D_PERCH || d->mode == D_DYING)) {
        chips_puff(&g->chips, p[0], p[1] + FIX_ONE, p[2], FIX_ONE / 2, 150, 150, 150, 3);
        return;
    }
    spray(g, p[0], p[1], p[2], 4);
    hit(g, part == 2 ? points : points / 4 + 1);
}

/* What of it, or which crystal, the ray meets first: 0 nothing. */
static int pick(const Game *g, const fix o[3], const fix v[3], fix most, fix *dist)
{
    const Dragon *const d = &g->dragon;
    int best = 0, yaw, tilt;
    fix p[3];
    if (g->world.realm != REALM_END)
        return 0;
    if (!d->beaten && d->mode != D_DYING) {
        neck_at(d, NECK, p, &yaw, &tilt);
        for (int part = 2; part; part--) {
            const fix r = part == 2 ? F16(18) : F16(26), high = part == 2 ? F16(13) : F16(15);
            const fix *const m = part == 2 ? p : &d->x;
            const fix mid[3] = {m[0], part == 2 ? p[1] : d->y, part == 2 ? p[2] : d->z};
            const fix lo[3] = {mid[0] - r, mid[1] - high, mid[2] - r}, hi[3] = {mid[0] + r, mid[1] + high, mid[2] + r};
            const fix t = ray_box(o, v, lo, hi, most);
            if (t >= 0)
                best = part, most = t;
        }
    }
    for (int i = 0; i < END_PILLARS; i++) {
        if (d->broken >> i & 1)
            continue;
        crystal_at(g, i, p);
        if (size_of(p[0] - o[0]) > FIX(8) || size_of(p[1] - o[1]) > FIX(8) || size_of(p[2] - o[2]) > FIX(8))
            continue;
        const fix lo[3] = {p[0] - F16(13), p[1] - F16(18), p[2] - F16(13)}, hi[3] = {p[0] + F16(13), p[1] + F16(16), p[2] + F16(13)};
        const fix t = ray_box(o, v, lo, hi, most);
        if (t >= 0)
            best = 3 + i, most = t;
    }
    *dist = most;
    return best;
}

void dragon_aim(Game *g)
{
    g->dragon.at = 0;
    if (g->world.realm != REALM_END)
        return;
    const Camera c = game_camera(g);
    fix v[3], far;
    camera_forward(&c, &v[0], &v[1], &v[2]);
    const fix o[3] = {c.x, c.y, c.z}, reach = FIX_FRAC(38, 10);       /* (it is big: a little further than others) */
    const int part = pick(g, o, v, g->aim < reach ? g->aim : reach, &far);
    if (part)
        g->dragon.at = part, g->aim = far, g->target.hit = 0, g->animal_at = g->foe_at = -1;
}

int dragon_struck(Game *g, const Input *in)
{
    if (!g->dragon.at || !in->break_held)
        return 0;
    if (g->strike_ms)
        return 1;
    struck(g, g->dragon.at, game_strike(g), 0);
    return 1;
}

void dragon_arrows(Game *g, int dt)
{
    if (g->world.realm != REALM_END)
        return;
    const fix t = FIX_FRAC(dt > 100 ? 100 : dt, 1000);
    for (int i = 0; i < ARROWS_MAX; i++) {
        Arrow *const a = &g->arrows.a[i];
        fix far;
        if (!a->ms)
            continue;
        const fix o[3] = {a->x, a->y, a->z}, v[3] = {fmul(a->vx, t), fmul(a->vy, t), fmul(a->vz, t)};
        const int part = pick(g, o, v, FIX_ONE, &far);
        if (part)
            a->ms = 0, struck(g, part, a->points, 1);
    }
}

void dragon_blast(Game *g, fix x, fix y, fix z)
{
    Dragon *const d = &g->dragon;
    if (g->world.realm != REALM_END)
        return;
    for (int i = 0; i < END_PILLARS; i++) {
        fix c[3];
        crystal_at(g, i, c);
        if (size_of(c[0] - x) < FIX(5) && size_of(c[1] - y) < FIX(5) && size_of(c[2] - z) < FIX(5))
            crystal_burst(g, i);
    }
    if (!d->beaten && size_of(d->x - x) < FIX(6) && size_of(d->y - y) < FIX(6) && size_of(d->z - z) < FIX(6))
        hit(g, 12);
}

/* ---- what it does ---- */

/* It is gone: the way home opens on the fountain, with the egg on its post and the wings beside it. */
static void gone(Game *g)
{
    Dragon *const d = &g->dragon;
    World *const w = &g->world;
    d->beaten = 1;
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++)
            if (dx * dx + dz * dz <= 5 && (dx || dz))
                world_edit(w, dx, END_FLOOR, dz, S_GATE);
    world_edit(w, 0, END_FLOOR + 4, 0, S_EGG);
    if (g->mode == MODE_SURVIVAL) {
        if (!city_opens(g))                              /* (else they hang in a ship, far out) */
            drops_item(&g->drops, I_WINGS, 1, FIX(4) + FIX_ONE / 2, FIX(END_FLOOR + 1), FIX_ONE / 2);
        g->xp = g->xp + 4000 > XP_MAX ? XP_MAX : g->xp + 4000;
        drops_xp(&g->drops, 100, FIX(4), FIX(END_FLOOR + 2), FIX(1));
    }
    chips_puff(&g->chips, d->x, d->y, d->z, FIX(3), 255, 230, 255, 20);
    g->changes++;
    game_note(g, worldgen_land_kind() >= LAND_HOMES ? "It is over. The way home is open, and one further out" : "It is over. The way home is open");
    g->note_ms = 6000;
}

/* It throws you, from (x, z), with so many points. */
static void blow(Game *g, int points, fix x, fix z, fix fast, fix up)
{
    const int a = heading(g->player.x - x, g->player.z - z);
    g->dragon.blow = (Blow){.points = points, .vx = fmul(fsin(a), fast), .vy = up, .vz = fmul(fcos(a), fast), .by = F_DRAGON};
}

static void perched(Game *g, int prey, int dt)
{
    Dragon *const d = &g->dragon;
    const Player *const p = &g->player;
    const fix t = FIX_FRAC(dt, 1000);
    d->x = toward(d->x, FIX_ONE / 2, fmul(FIX(5), t)), d->z = toward(d->z, FIX_ONE / 2, fmul(FIX(5), t));
    d->y = toward(d->y, FIX(END_FLOOR + 5) - F16(2), fmul(FIX(4), t)), d->vy = 0;
    const int to = heading(p->x - d->x, p->z - d->z), off = turn_to(d->yaw, to);
    if (size_of(off) > DEG(30)) {                       /* it turns after you, slowly: get behind it */
        const int most = DEG(34) * dt / 1000 + 1;
        d->yaw = (d->yaw + (off > 0 ? most : -most)) & ANGLE_MASK;
    }
    const int look = clampi(turn_to(d->yaw, to), -DEG(48), DEG(48));
    if (!d->breath_ms)
        d->look = ease_to(d->look, look, DEG(90), dt);
    if (d->breath_ms > 0) {
        fix m[3];
        int yaw, tilt;
        d->breath_ms = d->breath_ms > dt ? d->breath_ms - dt : 0;
        neck_at(d, NECK, m, &yaw, &tilt);
        const fix dx = p->x - m[0], dz = p->z - m[2], far = flat(dx, dz);
        if (!d->breath_ms)
            d->rest_ms = BREATH_REST_MS;
        if (prey && far < BREATH_REACH && size_of(p->y + FIX_ONE - m[1]) < FIX(3) && (far < FIX(2) || size_of(turn_to(yaw, heading(dx, dz))) < DEG(24)))
            blow(g, 5, m[0], m[2], FIX(4), FIX(2));
    } else if ((d->rest_ms -= dt) <= 0) {
        d->breath_ms = BREATH_MS;
    }
    if ((d->ms -= dt) <= 0 || d->sore >= 45)
        d->mode = D_CIRCLE, d->ms = 7000, d->sore = 0, d->breath_ms = 0, d->turns = 2 + (int)(game_rnd(g) % 2);
}

void dragon_update(Game *g, int dt)
{
    Dragon *const d = &g->dragon;
    const Player *const p = &g->player;
    d->blow = (Blow){0};
    if (!dragon_here(g))
        return;
    dt = dt > 100 ? 100 : dt;
    const int prey = g->mode == MODE_SURVIVAL && g->difficulty && !g->clock_off && size_of(p->x) < FIX(70) && size_of(p->z) < FIX(70);
    d->hit_ms = d->hit_ms > dt ? d->hit_ms - dt : 0;
    d->beat = (d->beat + dt * (d->mode == D_PERCH ? DEG(40) : d->mode == D_SWOOP ? DEG(130) : DEG(230)) / 1000) & ANGLE_MASK;
    switch (d->mode) {
    case D_CIRCLE:
        d->round = (d->round + DEG(37) * dt / 1000) & ANGLE_MASK;
        fly_to(g, ROUND_R * fsin(d->round + DEG(20)), FIX(ROUND_Y) + 4 * fsin(d->round * 2), ROUND_R * fcos(d->round + DEG(20)), FLY, DEG(100), dt);
        if ((d->ms -= dt) > 0)
            break;
        if (d->turns <= 0) {
            d->mode = D_LAND;
        } else if (prey && !in_the_way(g, p->x, p->z)) {
            d->mode = D_SWOOP, d->ms = SWOOP_MS, d->struck = 0, d->turns--;
        } else {
            d->ms = 400;
            d->turns -= !prey && game_rnd(g) % 12 == 0;
        }
        break;
    case D_SWOOP: {
        fly_to(g, p->x, p->y + FIX_FRAC(3, 2), p->z, SWOOP, DEG(120), dt);
        fix m[3];
        int yaw, tilt;
        neck_at(d, NECK, m, &yaw, &tilt);
        for (int k = 0; k < 2; k++)
            if (prey && size_of(p->x - (k ? d->x : m[0])) < FIX_FRAC(24, 10) && size_of(p->z - (k ? d->z : m[2])) < FIX_FRAC(24, 10) &&
                size_of(p->y + FIX_ONE - (k ? d->y : m[1])) < FIX_FRAC(24, 10))
                blow(g, SWOOP_HITS, d->x - 3 * fsin(d->yaw), d->z - 3 * fcos(d->yaw), FIX(13), FIX(7)), d->struck = 1;
        if (d->struck || (d->ms -= dt) <= 0 || !prey)
            d->mode = D_CIRCLE, d->ms = 6000 + (int)(game_rnd(g) % 4000), d->round = heading(d->x, d->z);
        break;
    }
    case D_LAND: {
        const fix far = flat(d->x, d->z);
        fly_to(g, 0, FIX(END_FLOOR + 7) + (far > FIX(8) ? far / 2 : 0), 0, far < FIX(8) ? FIX(5) : FLY, DEG(150), dt);
        if (far < FIX(3))
            d->mode = D_PERCH, d->ms = PERCH_MS, d->rest_ms = 1600, d->sore = 0, d->breath_ms = 0;
        break;
    }
    case D_PERCH:
        perched(g, prey, dt);
        break;
    default:
        d->y += FIX_FRAC(dt, 1400), d->look = 0;
        d->ms -= dt;
        if (d->ms / 160 != (d->ms + dt) / 160)
            chips_puff(&g->chips, d->x + (fix)(game_rnd(g) % (4u << 16)) - FIX(2), d->y, d->z + (fix)(game_rnd(g) % (4u << 16)) - FIX(2), FIX(1), 250, 220, 255, 4);
        if (d->ms <= 0)
            gone(g);
        break;
    }
    if (d->mode != D_PERCH)
        d->look = ease_to(d->look, d->mode == D_SWOOP ? clampi(turn_to(d->yaw, heading(p->x - d->x, p->z - d->z)), -DEG(40), DEG(40)) : 0, DEG(120), dt);
    /* the tail follows where it has been */
    for (d->trail_ms += dt; d->trail_ms >= 60; d->trail_ms -= 60) {
        memmove(d->trail_yaw + 1, d->trail_yaw, sizeof d->trail_yaw - sizeof *d->trail_yaw);
        memmove(d->trail_y + 1, d->trail_y, sizeof d->trail_y - sizeof *d->trail_y);
        d->trail_yaw[0] = d->yaw, d->trail_y[0] = d->y;
    }
    /* the nearest crystal heals it */
    d->heals = -1;
    fix best = HEAL_REACH;
    for (int i = 0; i < END_PILLARS && d->mode != D_DYING && !d->beaten; i++) {
        fix c[3];
        if (d->broken >> i & 1)
            continue;
        crystal_at(g, i, c);
        const fix dx = size_of(c[0] - d->x), dy = size_of(c[1] - d->y), dz = size_of(c[2] - d->z), far = dx > dz ? dx + dz / 2 + dy / 4 : dz + dx / 2 + dy / 4;
        if (far < best)
            best = far, d->heals = i;
    }
    d->heal_ms = d->heals < 0 ? 0 : d->heal_ms + dt;
    if (d->heal_ms >= HEAL_EVERY_MS)
        d->heal_ms -= HEAL_EVERY_MS, d->hp += d->hp < DRAGON_HP;
}

/* ---- how it looks: the boxes of tools/pack_creatures.py (dragon), hung together here ---- */

enum { M_BODY, M_SPINE, M_HEAD, M_SNOUT, M_JAW, M_HORN, M_NECK, M_BRISTLE };
enum { W_BONE, W_SKIN, W_TIP, W_WEB, W_SIDE, L_FRONT = 2 * W_SIDE, L_SHIN, L_PAW, L_HIND, L_CALF, L_FOOT };

typedef struct {
    RBox *out;
    int n, max, tint, tr, tg, tb;
} Build;

/* Part q hung at j, turned by yaw and leaning by tilt about it; mirrored: to its other side. */
static RBox *hang(Build *o, const PicPart *q, const fix j[3], int yaw, int tilt, int mirrored)
{
    static RBox none;
    if (o->n >= o->max)
        return &none;
    const fix s = fsin(yaw), c = fcos(yaw), ts = fsin(tilt), tc = fcos(tilt);
    const fix lx = (mirrored ? -q->x : q->x) * 256, y = q->y * 256, z = q->z * 256;
    const fix ly = fmul(y, tc) + fmul(z, ts), lz = fmul(z, tc) - fmul(y, ts);
    RBox *const b = &o->out[o->n++];
    *b = (RBox){.x = j[0] + fmul(lx, c) + fmul(lz, s), .y = j[1] + ly, .z = j[2] - fmul(lx, s) + fmul(lz, c), .hx = q->hx * 256, .hy = q->hy * 256,
                .hz = q->hz * 256, .yaw = yaw & ANGLE_MASK, .tilt = (tilt + q->tilt) & ANGLE_MASK, .r = 255, .g = 255, .b = 255, .glow = q->flags & 1, .pic = q,
                .tint = (uint8_t)o->tint, .tr = (uint8_t)o->tr, .tg = (uint8_t)o->tg, .tb = (uint8_t)o->tb};
    return b;
}

/* A point (x across, y up, z on, sixteenths) of the body, in the world. */
static void on_body(const Dragon *d, int x, int y, int z, fix p[3])
{
    const fix s = fsin(d->yaw), c = fcos(d->yaw);
    p[0] = d->x + fmul(F16(x), c) + fmul(F16(z), s), p[1] = d->y + F16(y), p[2] = d->z - fmul(F16(x), s) + fmul(F16(z), c);
}

/* A wing's two parts from joint j, that side out and so far up; j becomes its end. */
static void wing(Build *o, const PicPart *bone, fix j[3], int yaw, int side, int up)
{
    for (int k = 0; k < 2; k++) {
        const PicPart *const q = &bone[k];
        const fix out_by = fmul(size_of(q->x) * 256, fcos(up)), rise = fmul(size_of(q->x) * 256, fsin(up)), back = q->z * 256;
        const fix s = fsin(yaw), c = fcos(yaw), lx = side * out_by;
        if (o->n >= o->max)
            return;
        RBox *const b = &o->out[o->n++];
        *b = (RBox){.x = j[0] + fmul(lx, c) + fmul(back, s), .y = j[1] + rise + q->y * 256, .z = j[2] - fmul(lx, s) + fmul(back, c), .hx = q->hz * 256, .hy = q->hy * 256, .hz = q->hx * 256,
                    .yaw = (yaw + DEG(90)) & ANGLE_MASK, .tilt = side * up & ANGLE_MASK, .r = 255, .g = 255, .b = 255, .pic = q,
                    .tint = (uint8_t)o->tint, .tr = (uint8_t)o->tr, .tg = (uint8_t)o->tg, .tb = (uint8_t)o->tb};
    }
    const fix all = 2 * fmul(size_of(bone->x) * 256, fcos(up)) * side;
    j[0] += fmul(all, fcos(yaw)), j[1] += 2 * fmul(size_of(bone->x) * 256, fsin(up)), j[2] -= fmul(all, fsin(yaw));
}

/* a leg: three parts, each from the end of the one before */
static void leg(Build *o, const PicPart *q, const Dragon *d, int x, int y, int z, const int bend[3])
{
    fix j[3];
    on_body(d, x, y, z, j);
    for (int k = 0; k < 3; k++) {
        hang(o, &q[k], j, d->yaw, bend[k], 0);
        const fix down = 2 * size_of(q[k].y) * 256, on = fmul(down, fsin(bend[k]));
        j[1] -= fmul(down, fcos(bend[k])), j[0] += fmul(on, fsin(d->yaw)), j[2] += fmul(on, fcos(d->yaw));
    }
}

static void body(Build *o, const Dragon *d)
{
    const PicPart *const m = pic_foe_of(F_DRAGON, 0, M_BRISTLE + 1)->p, *const w = pic_foe_of(F_DRAGON, 1, L_FOOT + 1)->p;
    const int sits = d->mode == D_PERCH;
    fix j[3], at[3] = {d->x, d->y, d->z};
    int yaw, tilt;
    hang(o, &m[M_BODY], at, d->yaw, 0, 0);
    for (int k = -1; k <= 1; k++)
        on_body(d, 0, 0, k * 19, j), hang(o, &m[M_SPINE], j, d->yaw, 0, 0);
    /* legs: tucked back as it flies, under it as it sits */
    const int fore[2][3] = {{-DEG(58), -DEG(84), -DEG(70)}, {-DEG(26), DEG(16), 0}}, hind[2][3] = {{-DEG(62), -DEG(88), -DEG(60)}, {DEG(20), -DEG(22), 0}};
    for (int side = -1; side <= 1; side += 2)
        leg(o, &w[L_FRONT], d, side * 12, -6, 20, fore[sits]), leg(o, &w[L_HIND], d, side * 15, -2, -18, hind[sits]);
    /* tail: along where it has been */
    on_body(d, 0, 3, -32, at);
    for (int k = 0; k < TAIL; k++) {
        const int way = (d->trail_yaw[2 + k * 3 / 2 < DRAGON_TRAIL ? 2 + k * 3 / 2 : DRAGON_TRAIL - 1] + (int)(fsin(d->beat - k * DEG(35)) * DEG(sits ? 9 : 4) >> 16)) & ANGLE_MASK;
        const fix was = d->trail_y[2 + k < DRAGON_TRAIL ? 2 + k : DRAGON_TRAIL - 1], sag = sits ? -F16(k < 7 ? 3 : 1) : clampi(was - d->y, -F16(5), F16(5)) / 2;
        const fix s = fsin(way), c = fcos(way);
        const fix mid[3] = {at[0] - fmul(s, LINK / 2), at[1] + sag / 2, at[2] - fmul(c, LINK / 2)};
        hang(o, &m[M_NECK], mid, way, 0, 0);
        if (!(k & 1))
            hang(o, &m[M_BRISTLE], mid, way, 0, 0);
        at[0] -= fmul(s, LINK), at[1] += sag, at[2] -= fmul(c, LINK);
    }
    /* wings: the outer half follows the inner one */
    const int up = sits ? DEG(24) + (int)(fsin(d->beat) * DEG(5) >> 16) : (int)(fsin(d->beat) * DEG(d->mode == D_SWOOP ? 14 : 36) >> 16) + DEG(8);
    const int tip = sits ? -DEG(34) : (int)(fsin(d->beat - DEG(70)) * DEG(d->mode == D_SWOOP ? 16 : 44) >> 16) - DEG(4);
    for (int side = -1; side <= 1; side += 2) {
        const PicPart *const q = w[W_BONE].x * side > 0 ? w : w + W_SIDE;
        on_body(d, side * 11, 10, 20, j);
        wing(o, &q[W_BONE], j, d->yaw, side, up), wing(o, &q[W_TIP], j, d->yaw, side, tip);
    }
    for (int k = 0; k < NECK; k++) {
        neck_at(d, k, at, &yaw, &tilt);
        hang(o, &m[M_NECK], at, yaw, tilt, 0), hang(o, &m[M_BRISTLE], at, yaw, tilt, 0);
    }
    neck_at(d, NECK, at, &yaw, &tilt);
    tilt = tilt * 2 / 3;
    const int gape = d->breath_ms > 0 || d->mode == D_DYING ? DEG(24) : d->mode == D_SWOOP ? DEG(16) : DEG(5) + (int)(fsin(d->beat) * DEG(3) >> 16);
    hang(o, &m[M_HEAD], at, yaw, tilt, 0);
    hang(o, &m[M_JAW], at, yaw, tilt - gape, 0);
    hang(o, &m[M_SNOUT], at, yaw, tilt, 0);
    hang(o, &m[M_HORN], at, yaw, tilt, 0), hang(o, &m[M_HORN], at, yaw, tilt, 1);
}

int dragon_boxes(const Game *g, const Camera *eye, RBox *out, int max)
{
    const Dragon *const d = &g->dragon;
    Build o = {.out = out, .max = max, .tr = 255, .tg = 40, .tb = 30};
    fix c[3];
    if (g->world.realm != REALM_END)
        return 0;
    for (int i = 0; i < END_PILLARS; i++) {                 /* the crystals, spinning */
        if (d->broken >> i & 1)
            continue;
        crystal_at(g, i, c);
        if (!render_ball_seen(eye, c[0], c[1], c[2], FIX(1)))
            continue;
        const PicPart *const q = pic_foe_of(F_CRYSTAL, 0, 2)->p;
        c[1] += fsin(d->beat + i * DEG(45)) / 8;
        const int spin = d->beat + i * 700;
        hang(&o, &q[1], c, -spin, DEG(35), 0), hang(&o, &q[0], c, spin, DEG(45), 0);
    }
    if (d->beaten)
        return o.n;
    if (render_ball_seen(eye, d->x, d->y, d->z, FIX(12))) {
        if (d->mode == D_DYING)                             /* it grows light, and flickers */
            o.tint = clampi((DYING_FOR_MS - d->ms) * 230 / DYING_FOR_MS, 0, 230) * (d->ms / 90 & 1 ? 2 : 3) / 3, o.tr = 255, o.tg = 235, o.tb = 255;
        else if (d->hit_ms)
            o.tint = 120;
        body(&o, d);
        o.tint = 0;
    }
    if (d->heals >= 0) {                                    /* the beam from the crystal that heals it */
        crystal_at(g, d->heals, c);
        const fix v[3] = {d->x - c[0], d->y - c[1], d->z - c[2]}, along = flat(v[0], v[2]), far = flat(along, v[1]);
        enum { BITS = 9 };
        for (int k = 0; k < BITS && o.n < max && far > FIX(2); k++) {
            const int light = (k + d->beat / 300) & 1;
            const fix at = (FIX_ONE * k + FIX_ONE / 2) / BITS;
            out[o.n++] = (RBox){.x = c[0] + fmul(v[0], at), .y = c[1] + fmul(v[1], at), .z = c[2] + fmul(v[2], at), .hx = F16(1), .hy = F16(1), .hz = far / (2 * BITS),
                                .yaw = heading(v[0], v[2]), .tilt = heading(v[1], along), .r = light ? 255 : 226, .g = light ? 214 : 130, .b = 250, .glow = 1};
        }
    }
    if (d->breath_ms > 0) {                                 /* its breath: puffs, wider as they go */
        int yaw, tilt;
        neck_at(d, NECK, c, &yaw, &tilt);
        const int since = BREATH_MS - d->breath_ms;
        for (int k = 0; k < 16 && o.n < max; k++) {
            const int at = (k * 100 + since) % 1600;        /* hundredths of the way: 16 = 9 blocks */
            if (at > since * 3)
                continue;
            const fix far = FIX(1) + FIX_FRAC(at, 200), wide = far / 6, r = F16(2) + far / 22;
            const int q = (k * 7 + since / 1600 * 5) % 11 - 5, u = (k * 5) % 7 - 3;
            out[o.n++] = (RBox){.x = c[0] + fmul(fsin(yaw), far) + fmul(fcos(yaw), wide) * q / 5, .y = c[1] - far / 8 + wide * u / 8, .z = c[2] + fmul(fcos(yaw), far) - fmul(fsin(yaw), wide) * q / 5,
                                .hx = r, .hy = r, .hz = r, .yaw = (at * 3 + k * 400) & ANGLE_MASK, .r = (uint8_t)(176 + k % 3 * 26), .g = (uint8_t)(50 + k % 4 * 22), .b = 224, .glow = 1};
        }
    }
    return o.n;
}
