#include "blight.h"
#include "dragon.h"
#include "gait.h"
#include "game.h"
#include "textures.h"
#include "village.h"
#include <stdlib.h>
#include <string.h>

#define F16(n) FIX_FRAC(n, 16)
#define FLIES FIX(7)
#define RUNS FIX(8)
#define OVER_YOU FIX(5)
#define HALF F16(8)                       /* of what it is as it flies through gaps */
#define TALL F16(54)
#define SKULL_BITES 8
#define BITES 10
#define BELL_NEAR 48
#define DYING_FOR_MS 1800
#define HIT_FLASH_MS 260

enum { B_HEAD, B_SIDE, B_SHOULDERS, B_SPINE, B_RIB, B_TAIL, B_SKULL, B_PARTS };

int blight_here(const Game *g) { return g->blight.hp > 0 && g->blight.realm == g->world.realm; }
int blight_low(const Blight *b) { return b->hp <= BLIGHT_HP / 2 && !b->grow_ms; }

/* ---- calling it ---- */

/* Is (x, y, z) one of three skulls over the T? Then its middle one, and the way the row runs. */
static int shape_made(const World *w, int x, int y, int z, int *mx, int *mz, int *along_x)
{
    for (int way = 0; way < 2; way++)
        for (int k = -1; k <= 1; k++) {
            const int dx = way ? 1 : 0, dz = way ? 0 : 1, cx = x + k * dx, cz = z + k * dz;
            int is = world_get(w, cx, y - 2, cz) == B_ASH_SAND;
            for (int i = -1; i <= 1 && is; i++) {
                const int qx = cx + i * dx, qz = cz + i * dz;
                is = world_get(w, qx, y - 1, qz) == B_ASH_SAND && ((qx == x && qz == z) || shape_skull(world_get(w, qx, y, qz)));
            }
            if (is) {
                *mx = cx, *mz = cz, *along_x = dx;
                return 1;
            }
        }
    return 0;
}

const char *blight_refused(Game *g, int x, int y, int z)
{
    int mx, mz, along;
    if (y < 3 || !g->difficulty || !shape_made(&g->world, x, y, z, &mx, &mz, &along))
        return 0;
    if (g->blight.hp > 0)
        return "One is about already";
    const Village *const v = g->world.realm == REALM_SURFACE ? village_near(g->world.seed, x, z, 0) : 0;
    if (v && size_of(v->x0 + 32 - x) < BELL_NEAR && size_of(v->z0 + 32 - z) < BELL_NEAR)
        return "Not so near a village";
    return 0;
}

void blight_called(Game *g, int x, int y, int z)
{
    Blight *const b = &g->blight;
    World *const w = &g->world;
    int mx, mz, along;
    if (y < 3 || !g->difficulty || b->hp > 0 || !shape_made(w, x, y, z, &mx, &mz, &along))
        return;
    for (int i = -1; i <= 1; i++)
        for (int k = 0; k < 2; k++) {
            const int qx = mx + (along ? i : 0), qz = mz + (along ? 0 : i);
            chips_burst(&g->chips, B_ASH_SAND, qx, y - k, qz);
            world_edit(w, qx, y - k, qz, B_AIR);
        }
    world_edit(w, mx, y - 2, mz, B_AIR);
    memset(b, 0, sizeof *b);
    b->hp = BLIGHT_HP / 3, b->grow_ms = BLIGHT_GROWS_MS, b->realm = (uint8_t)w->realm;
    b->x = FIX(mx) + FIX_ONE / 2, b->y = FIX(y - 2), b->z = FIX(mz) + FIX_ONE / 2;
    b->yaw = heading(g->player.x - b->x, g->player.z - b->z);
    g->changes++;
    game_note(g, "It wakes. Get away from it");
    deed_do(g, DEED_CALLED);
}

/* ---- breaking ---- */

static int breaks(const World *w, int x, int y, int z, int blue)
{
    const Block b = world_thing(w, x, y, z);
    if (!b || block_liquid(b) || y <= world_lowest(w))
        return 0;
    if (b == B_OBSIDIAN)
        return blue;
    return shape_only(b) ? break_ms(b, I_FORGED) >= 0 && !shape_frame(b) && !shape_portal(b) && b != S_GATE : BLOCK_HARDNESS[b] > 0;
}

/* The blocks in a box are gone, but for a few: nothing of them is left. How many. */
static int tear(Game *g, int x0, int y0, int z0, int x1, int y1, int z1, int round, int blue)
{
    Blight *const b = &g->blight;
    const int mx = x0 + x1, my = y0 + y1, mz = z0 + z1;          /* (twice the middle) */
    int n = 0;
    for (int y = y1; y >= y0 && b->broke < BLIGHT_BREAKS; y--)
        for (int x = x0; x <= x1; x++)
            for (int z = z0; z <= z1; z++) {
                const int dx = 2 * x - mx, dy = 2 * y - my, dz = 2 * z - mz;
                if (y < 1 || y >= WORLD_H || n >= 40 || !world_loaded(&g->world, x, z) || !breaks(&g->world, x, y, z, blue))
                    continue;
                const Block is = world_thing(&g->world, x, y, z);
                const int hard = shape_only(is) ? 10 : BLOCK_HARDNESS[is];
                if (round && (dx * dx + dy * dy + dz * dz) * 10 + (blue ? 0 : hard * 4) > round)       /* (further into what is soft) */
                    continue;
                if (n < 4)
                    chips_burst(&g->chips, world_thing(&g->world, x, y, z), x, y, z);
                game_tear(g, x, y, z);
                n++, b->broke++;
            }
    if (n)
        game_settle(g, mx / 2, y0, mz / 2), game_settle(g, mx / 2, y1, mz / 2), g->changes++;
    return n;
}

/* ---- hurting it ---- */

static void gone(Game *g)
{
    Blight *const b = &g->blight;
    if (g->mode == MODE_SURVIVAL) {
        drops_item(&g->drops, I_STAR, 1, b->x, b->y + FIX_ONE, b->z);
        drops_xp(&g->drops, 50, b->x, b->y + FIX(2), b->z);
    }
    chips_puff(&g->chips, b->x, b->y + FIX(2), b->z, FIX(2), 70, 66, 84, 20);
    memset(b, 0, sizeof *b);
    g->changes++;
    deed_do(g, DEED_BLIGHT);
    game_note(g, "The Blight is gone. A star is left");
}

static void hit(Game *g, int points, int arrow)
{
    Blight *const b = &g->blight;
    if (points <= 0 || b->dying_ms)
        return;
    if (b->grow_ms || (arrow && blight_low(b))) {
        chips_puff(&g->chips, b->x, b->y + FIX(2), b->z, FIX_ONE, 150, 150, 170, 3);
        return;
    }
    const int was = blight_low(b);
    b->hp -= points, b->hit_ms = HIT_FLASH_MS, g->changes++;
    if (!b->tear_ms)
        b->tear_ms = 1000;                                   /* (a second later the blocks round it go) */
    chips_puff(&g->chips, b->x, b->y + FIX(2), b->z, FIX_ONE, 60, 56, 70, 4);
    if (b->hp <= 0)
        b->hp = 1, b->dying_ms = DYING_FOR_MS;
    else if (!was && blight_low(b))
        game_note(g, "It comes down. Arrows glance off it now");
}

static int pick(const Game *g, const fix o[3], const fix v[3], fix most, fix *dist)
{
    const Blight *const b = &g->blight;
    int got = 0;
    if (!blight_here(g) || b->dying_ms)
        return 0;
    for (int k = 0; k < 2; k++) {                            /* its heads in a row, and what hangs under them */
        const fix r = k ? F16(8) : F16(19);
        const fix lo[3] = {b->x - r, b->y + (k ? 0 : F16(34)), b->z - r}, hi[3] = {b->x + r, b->y + (k ? F16(34) : F16(56)), b->z + r};
        const fix t = ray_box(o, v, lo, hi, most);
        if (t >= 0)
            got = 1, most = t;
    }
    *dist = most;
    return got;
}

void blight_aim(Game *g)
{
    g->blight.at = 0;
    if (!blight_here(g))
        return;
    const Camera c = game_camera(g);
    fix v[3], far;
    camera_forward(&c, &v[0], &v[1], &v[2]);
    const fix o[3] = {c.x, c.y, c.z}, reach = FIX_FRAC(36, 10);
    if (pick(g, o, v, g->aim < reach ? g->aim : reach, &far))
        g->blight.at = 1, g->aim = far, g->target.hit = 0, g->animal_at = g->foe_at = -1;
}

int blight_struck(Game *g, const Input *in)
{
    if (!g->blight.at || !in->break_held)
        return 0;
    if (!g->strike_ms)
        hit(g, game_strike(g), 0);
    return 1;
}

void blight_arrows(Game *g, int dt)
{
    if (!blight_here(g))
        return;
    const fix t = FIX_FRAC(dt > 100 ? 100 : dt, 1000);
    for (int i = 0; i < ARROWS_MAX; i++) {
        Arrow *const a = &g->arrows.a[i];
        fix far;
        if (!a->ms)
            continue;
        const fix o[3] = {a->x, a->y, a->z}, v[3] = {fmul(a->vx, t), fmul(a->vy, t), fmul(a->vz, t)};
        if (pick(g, o, v, FIX_ONE, &far))
            a->ms = 0, hit(g, a->points, 1);
    }
}

/* ---- what it does ---- */

static fix far_of(fix dx, fix dy, fix dz)
{
    dx = size_of(dx), dy = size_of(dy), dz = size_of(dz);
    return dx > FIX(150) || dz > FIX(150) ? FIX(150) : fsqrt(fmul(dx / 4, dx / 4) + fmul(dy / 4, dy / 4) + fmul(dz / 4, dz / 4)) * 4;
}

static void head_at(const Blight *b, int k, fix p[3])
{
    const fix s = fsin(b->yaw), c = fcos(b->yaw), x = k == 0 ? 0 : k == 1 ? -F16(18) : F16(18);
    p[0] = b->x + fmul(x, c), p[1] = b->y + (k ? F16(42) : F16(48)), p[2] = b->z - fmul(x, s);
}

static void shoot(Game *g, int k, fix tx, fix ty, fix tz, int blue)
{
    Blight *const b = &g->blight;
    for (int i = 0; i < BLIGHT_SKULLS; i++) {
        __typeof__(&b->skull[0]) s = &b->skull[i];
        if (s->ms > 0)
            continue;
        fix p[3];
        head_at(b, k, p);
        const fix d[3] = {tx - p[0], ty - p[1], tz - p[2]};
        const fix far = far_of(d[0], d[1], d[2]), fast = FIX(blue ? 6 : 14);
        if (far < FIX_ONE / 4)
            return;
        *s = (__typeof__(*s)){.x = p[0], .y = p[1], .z = p[2], .ms = blue ? 9000 : 5000, .blue = (uint8_t)blue};
        s->vx = (fix)((int64_t)d[0] * fast / far), s->vy = (fix)((int64_t)d[1] * fast / far), s->vz = (fix)((int64_t)d[2] * fast / far);
        s->x += s->vx / 24, s->y += s->vy / 24, s->z += s->vz / 24;
        return;
    }
}

/* What its blow does besides (game.c calls it once the blow has landed). */
void blight_bit(Game *g)
{
    if (g->difficulty > 1 && !g->knocked_out)                /* (not on easy) */
        fx_add(&g->fx, FX_BLIGHT, 1, g->difficulty == HARD ? 40000 : 10000);
}

static void skulls(Game *g, int prey, int dt)
{
    Blight *const b = &g->blight;
    const Player *const p = &g->player;
    for (int i = 0; i < BLIGHT_SKULLS; i++) {
        __typeof__(&b->skull[0]) s = &b->skull[i];
        if (s->ms <= 0)
            continue;
        s->ms = (int16_t)(s->ms - dt);
        const fix t = FIX_FRAC(dt, 2000);
        for (int k = 0; k < 2 && s->ms > 0; k++) {
            s->x += fmul(s->vx, t), s->y += fmul(s->vy, t), s->z += fmul(s->vz, t);
            const int x = FLOOR(s->x), y = FLOOR(s->y), z = FLOOR(s->z);
            int ends = y < 0 || y >= WORLD_H + 16 || !world_loaded(&g->world, x, z);
            if (ends) {
                s->ms = 0;
                break;
            }
            if (prey && size_of(s->x - p->x) < F16(10) && size_of(s->z - p->z) < F16(10) && s->y > p->y - F16(4) && s->y < p->y + FIX(2) + F16(2)) {
                b->blow = (Blow){.points = SKULL_BITES, .vx = s->vx / 3, .vy = FIX(3), .vz = s->vz / 3, .by = F_BLIGHT};
                ends = 1;
            }
            for (int a = 0; a < ANIMALS_MAX && !ends; a++) {
                const Animal *const m = &g->animals.a[a];
                if (!m->alive || m->realm != g->world.realm || size_of(s->x - m->x) > F16(11) || size_of(s->z - m->z) > F16(11) || s->y < m->y - F16(3) || s->y > m->y + FIX(2))
                    continue;
                game_strike_animal(g, a, SKULL_BITES, s->x - s->vx, s->z - s->vz), ends = 1;
                if (!g->animals.a[a].alive)
                    b->hp = b->hp + 5 < BLIGHT_HP ? b->hp + 5 : BLIGHT_HP;
            }
            if (!ends && !block_solid(world_get(&g->world, x, y, z)))
                continue;
            s->ms = 0;
            chips_puff(&g->chips, s->x, s->y, s->z, FIX_ONE, 90, 86, 100, 5);
            motes_add(&g->motes, M_CLOUD, s->x, s->y, s->z, FIX_ONE / 2, 200, 0, 6);
            if (b->blast_ms <= 0 && tear(g, x - 2, y - 2, z - 2, x + 2, y + 2, z + 2, s->blue ? 180 : 215, s->blue))
                b->blast_ms = 400;
            /* who stands near is hurt as well */
            const fix dx = p->x - s->x, dy = p->y + FIX_ONE - s->y, dz = p->z - s->z;
            if (prey && !b->blow.points && size_of(dx) < FIX(2) && size_of(dy) < FIX(2) && size_of(dz) < FIX(2))
                b->blow = (Blow){.points = 4, .vx = dx * 2, .vy = FIX(4), .vz = dz * 2, .by = F_BLIGHT};
        }
    }
}

/* Is there room for it with its middle there? */
static int room(const World *w, fix x, fix y, fix z)
{
    for (int cy = FLOOR(y); cy <= FLOOR(y + TALL); cy++)
        for (int cx = FLOOR(x - HALF); cx <= FLOOR(x + HALF); cx++)
            for (int cz = FLOOR(z - HALF); cz <= FLOOR(z + HALF); cz++)
                if (block_solid(world_get(w, cx, cy, cz)))
                    return 0;
    return 1;
}

static void move(Game *g, fix wx, fix wy, fix wz, int dt)
{
    Blight *const b = &g->blight;
    const World *const w = &g->world;
    const fix t = FIX_FRAC(dt, 1000), by = fmul(FIX(16), t);
    b->vx = toward(b->vx, wx, by), b->vy = toward(b->vy, wy, by), b->vz = toward(b->vz, wz, by);
    const fix x = b->x + fmul(b->vx, t), y = b->y + fmul(b->vy, t), z = b->z + fmul(b->vz, t);
    const int in = !room(w, b->x, b->y, b->z);               /* (something was put where it is: it gets out of it) */
    int held = 0;
    if (y >= FIX(world_lowest(w) + 1) && y < FIX(WORLD_H + 12) && (in || room(w, b->x, y, b->z)))
        b->y = y;
    else
        b->vy = 0, held = size_of(wy) > FIX_ONE;
    if (in || room(w, x, b->y, b->z))
        b->x = x;
    else
        b->vx = 0, held = 1;
    if (in || room(w, b->x, b->y, z))
        b->z = z;
    else
        b->vz = 0, held = 1;
    b->stuck_ms = held || in ? b->stuck_ms + dt : 0;
}

static void fights(Game *g, int prey, int dt)
{
    Blight *const b = &g->blight;
    const Player *const p = &g->player;
    const fix dx = p->x - b->x, dz = p->z - b->z;
    const fix flat = far_of(dx, 0, dz);
    const int low = blight_low(b), to = heading(dx, dz);
    fix wx = 0, wy = 0, wz = 0;
    if (prey) {
        const fix up = p->y + (low ? F16(2) : OVER_YOU) - b->y, stop = low ? F16(14) : FIX(3);
        wy = clampi(up * 2, -FIX(6), FIX(6));
        if (flat > stop)
            wx = fmul(fsin(to), low ? RUNS : FLIES), wz = fmul(fcos(to), low ? RUNS : FLIES);
        b->yaw = (b->yaw + clampi(turn_to(b->yaw, to), -DEG(160) * dt / 1000 - 1, DEG(160) * dt / 1000 + 1)) & ANGLE_MASK;
    } else {
        wy = fsin(b->beat / 2) / 4;
    }
    move(g, wx, wy, wz, dt);
    b->bite_ms -= dt;
    if (prey && low && b->bite_ms <= 0 && flat < F16(24) && p->y + FIX(2) > b->y && p->y < b->y + TALL) {
        b->bite_ms = 1300;
        b->blow = (Blow){.points = BITES, .vx = fmul(fsin(to), FIX(9)), .vy = FIX(5), .vz = fmul(fcos(to), FIX(9)), .by = F_BLIGHT};
    }
    if (low && g->difficulty == HARD && !b->helped && prey) {
        b->helped = 1;
        for (int k = 0; k < 3; k++) {
            const int i = foes_near(&g->foes, &g->world, F_KNIGHT, FLOOR(b->x), FLOOR(p->y), FLOOR(b->z), 6, &g->chips);
            if (i >= 0)
                g->foes.f[i].band = 3;                       /* (the day doesn't burn them) */
        }
    }
    /* the heads: the middle one at you; the others at you, or an animal near it */
    for (int k = 0; k < 3; k++) {
        fix h[3], t[3] = {p->x, p->y + FIX_ONE, p->z};
        int aims = prey;
        head_at(b, k, h);
        if (k && (!prey || game_rnd(g) % 3u == 0) && b->shoot_ms[k] <= dt)
            for (int a = 0; a < ANIMALS_MAX; a++) {
                const Animal *const m = &g->animals.a[(a + (int)(game_rnd(g) % ANIMALS_MAX)) % ANIMALS_MAX];
                if (m->alive && m->realm == g->world.realm && far_of(m->x - b->x, m->y - b->y, m->z - b->z) < FIX(18) && foes_sees(&g->world, h[0], h[1], h[2], m->x, m->y + FIX_ONE / 2, m->z)) {
                    t[0] = m->x, t[1] = m->y + FIX_ONE / 2, t[2] = m->z, aims = 2;
                    break;
                }
            }
        const int want = aims ? clampi(turn_to(b->yaw, heading(t[0] - h[0], t[2] - h[2])), -DEG(70), DEG(70)) : (int)(fsin(b->beat / 3 + k * DEG(120)) * DEG(25) >> 16);
        b->look[k] = ease_to(b->look[k], want, DEG(200), dt);
        if ((b->shoot_ms[k] -= dt) > 0 || !aims || (low && !k))
            continue;
        b->shoot_ms[k] = (k ? 2600 : 2000) * (g->difficulty == HARD ? 3 : 4) / 4 + (int)(game_rnd(g) % 900u);
        const int sees = aims == 2 || foes_sees(&g->world, h[0], h[1], h[2], t[0], t[1], t[2]), blue = !sees || (!k && game_rnd(g) % 8u == 0);
        if (aims == 2 || (flat < FIX(48) && (sees || (!k && game_rnd(g) % 2u))))
            shoot(g, k, t[0], t[1], t[2], blue);
    }
}

void blight_update(Game *g, int dt)
{
    Blight *const b = &g->blight;
    const Player *const p = &g->player;
    b->blow = (Blow){0};
    if (!blight_here(g))
        return;
    dt = dt > 100 ? 100 : dt;
    b->beat = (b->beat + dt * DEG(110) / 1000) & 0xFFFFF;
    b->hit_ms = b->hit_ms > dt ? b->hit_ms - dt : 0;
    b->blast_ms = b->blast_ms > dt ? b->blast_ms - dt : 0;
    const int prey = g->mode == MODE_SURVIVAL && g->difficulty && !g->clock_off && !g->knocked_out;
    if (b->dying_ms) {
        if ((b->dying_ms -= dt) <= 0) {
            gone(g);
            return;
        }
        if (b->dying_ms / 120 != (b->dying_ms + dt) / 120)
            chips_puff(&g->chips, b->x, b->y + (fix)(game_rnd(g) % (3u << 16)), b->z, FIX_ONE, 90, 84, 110, 4);
        skulls(g, prey, dt);
        return;
    }
    skulls(g, prey, dt);
    if (size_of(p->x - b->x) > FIX(BLIGHT_WAITS) || size_of(p->z - b->z) > FIX(BLIGHT_WAITS) || !world_loaded(&g->world, FLOOR(b->x), FLOOR(b->z)))
        return;
    if (b->grow_ms) {
        const int was = b->grow_ms;
        b->grow_ms = was > dt ? was - dt : 0;
        b->hp = BLIGHT_HP - (BLIGHT_HP - BLIGHT_HP / 3) * b->grow_ms / BLIGHT_GROWS_MS;
        if (was / 250 != b->grow_ms / 250)
            motes_add(&g->motes, M_SMOKE, b->x, b->y + FIX_ONE, b->z, FIX_ONE, 150, 0, 4);
        if (!b->grow_ms) {
            game_burst(g, b->x, b->y + FIX_ONE, b->z);
            for (int k = 0; k < 3; k++)
                b->shoot_ms[k] = 1200 + 500 * k;
            game_note(g, "The Blight");
        }
        return;
    }
    fights(g, prey, dt);
    /* struck, or held up too long: the blocks round its body */
    if (b->tear_ms && (b->tear_ms -= dt) <= 0)
        b->tear_ms = 0, tear(g, FLOOR(b->x) - 1, FLOOR(b->y), FLOOR(b->z) - 1, FLOOR(b->x) + 1, FLOOR(b->y) + 3, FLOOR(b->z) + 1, 0, 0);
    if (b->stuck_ms > 3000 && prey)
        b->stuck_ms = 0, tear(g, FLOOR(b->x) - 1, FLOOR(b->y) - (p->y < b->y), FLOOR(b->z) - 1, FLOOR(b->x) + 1, FLOOR(b->y) + 3, FLOOR(b->z) + 1, 0, 0);
    if ((b->heal_ms += dt) >= 1000)
        b->heal_ms -= 1000, b->hp += b->hp < BLIGHT_HP;
}

/* ---- how it looks ---- */

int blight_boxes(const Game *g, const Camera *eye, RBox *out, int max)
{
    const Blight *const b = &g->blight;
    if (!blight_here(g))
        return 0;
    Build o = {.out = out, .max = max, .tr = 255, .tg = 60, .tb = 50};
    const PicPart *const q = pic_foe_of(F_BLIGHT, 0, B_PARTS)->p;
    const int low = blight_low(b);
    if (b->dying_ms)
        o.tint = clampi((DYING_FOR_MS - b->dying_ms) * 220 / DYING_FOR_MS, 0, 220), o.tr = o.tg = 200, o.tb = 255;
    else if (b->grow_ms)
        o.tint = b->grow_ms / (80 + b->grow_ms / 16) & 1 ? 150 : 60, o.tr = 110, o.tg = 150, o.tb = 255;
    else if (b->hit_ms)
        o.tint = 120;
    else if (low)                                            /* a light goes over it */
        o.tint = 50 + (int)(fsin(b->beat * 2) * 30 >> 16), o.tr = 120, o.tg = 170, o.tb = 255;
    if (render_ball_seen(eye, b->x, b->y + FIX(2), b->z, FIX(3))) {
        const fix s = fsin(b->yaw), c = fcos(b->yaw);
        fix j[3] = {b->x, b->y + F16(37), b->z};
        boss_hang(&o, &q[B_SHOULDERS], j, b->yaw, 0, 0);
        j[1] = b->y + F16(34);
        const int bend = -DEG(12) - (int)(fsin(b->beat) * DEG(8) >> 16), tail = -DEG(44) - (int)(fsin(b->beat - DEG(50)) * DEG(16) >> 16);
        boss_hang(&o, &q[B_SPINE], j, b->yaw, bend, 0);
        for (int k = 0; k < 3; k++) {
            const fix on = F16(5 + 5 * k), back = fmul(on, fsin(bend));
            const fix r[3] = {j[0] + fmul(back, s), j[1] - fmul(on, fcos(bend)), j[2] + fmul(back, c)};
            boss_hang(&o, &q[B_RIB], r, b->yaw, bend, 0);
        }
        const fix on = F16(20), back = fmul(on, fsin(bend));
        j[0] += fmul(back, s), j[1] -= fmul(on, fcos(bend)), j[2] += fmul(back, c);
        boss_hang(&o, &q[B_TAIL], j, b->yaw, tail, 0);
        const int nod = b->dying_ms ? -DEG(30) : b->grow_ms ? DEG(10) : low ? -DEG(5) : -DEG(22);      /* (it looks down on you) */
        for (int k = 0; k < 3; k++) {
            fix h[3];
            head_at(b, k, h);
            boss_hang(&o, &q[k ? B_SIDE : B_HEAD], h, (b->yaw + b->look[k]) & ANGLE_MASK, nod, 0);
        }
    }
    for (int i = 0; i < BLIGHT_SKULLS; i++) {
        __typeof__(&b->skull[0]) k = &b->skull[i];
        if (k->ms <= 0 || !render_ball_seen(eye, k->x, k->y, k->z, FIX_ONE))
            continue;
        const fix at[3] = {k->x, k->y, k->z};
        o.tint = k->blue ? 130 : 0, o.tr = 60, o.tg = 120, o.tb = 255;
        boss_hang(&o, &q[B_SKULL], at, heading(k->vx, k->vz), 0, 0);
    }
    return o.n;
}
