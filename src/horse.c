#include "horse.h"
#include "bag.h"
#include "gait.h"
#include "game.h"
#include "you.h"
#include <stdio.h>
#include <string.h>

#define F(hundredths) FIX_FRAC(hundredths, 100)
#define HALF F(55)                    /* half as wide as it needs room for */
#define FALLS FIX(26)
#define TURN DEG(130)                 /* the view, by key, a second */
#define FOLLOW DEG(230)               /* and the horse after it */
#define TAP_MS 300
#define DROP 3                        /* it trots down so many blocks, and no more */
#define SAFE FIX(6)                   /* it falls so far without harm */

/* your feet over its, when you sit (you.h: the hip is at 0.7) and how high both are together */
static fix back_of(const Animal *a) { return a->kind == A_WADER ? F(100) : a->kind == A_HORSE ? F(80) : F(48); }
static fix high_of(const Animal *a) { return back_of(a) + F(165); }

void horse_reset(Horse *h)
{
    memset(h, 0, sizeof *h);
    h->riding = -1;
}

static void seat(Game *g, const Animal *a)
{
    ride_seat(g, a->x, a->y + a->rise + back_of(a) + F(42), a->z, a->yaw, 0);
    g->you.sits = 2;
}

void horse_leave(Game *g)
{
    if (g->horse.riding < 0)
        return;
    g->animals.a[g->horse.riding].ridden = 0;
    horse_reset(&g->horse);
    g->you.sits = 0;
}

static void get_on(Game *g, int i)
{
    Animal *const a = &g->animals.a[i];
    horse_reset(&g->horse);
    g->horse.riding = i, g->horse.toss_ms = 900 + (int)(game_rnd(g) % 1800u), g->horse.top = a->y, g->horse.down = 1;
    a->ridden = 1, a->tied = 0, a->fed_ms = a->flee_ms = a->act = 0, a->rise = 0, a->speed = 0, a->air = 0, a->head = 0;
    g->player.yaw = a->yaw;
    seat(g, a);
}

void horse_loaded(Game *g)
{
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *const a = &g->animals.a[i];
        if (a->alive && a->ridden) {
            const int yaw = g->player.yaw;
            get_on(g, i);
            g->player.yaw = yaw;
            return;
        }
    }
}

static void get_off(Game *g)
{
    const Animal *const a = &g->animals.a[g->horse.riding];
    const fix x = a->x, y = a->y, z = a->z;
    horse_leave(g);
    ride_out(g, x, y, z);
}

int horse_ahead(const Game *g, fix *x, fix *z)
{
    if (g->horse.riding < 0 || g->horse.speed < FIX(6))
        return 0;
    const Animal *const a = &g->animals.a[g->horse.riding];
    *x = a->x + fsin(a->yaw) * 28, *z = a->z + fcos(a->yaw) * 28;
    return 1;
}

/* ---- how it goes ---- */

static int64_t root(int64_t v)
{
    int64_t r = 0;
    for (int64_t b = 1LL << 40; b; b >>= 2) {
        if (v >= r + b)
            v -= r + b, r = (r >> 1) + b;
        else
            r >>= 1;
    }
    return r;
}

/* so fast upwards gets it so high */
static fix leap_speed(fix high) { return (fix)root((int64_t)2 * FALLS * high); }

/* Is there ground within DROP blocks under (x, z), or a step up to it? (Water is no ground to a horse that trots.) */
static int ground_ahead(const World *w, fix x, fix y, fix z, int wades)
{
    const int bx = FLOOR(x), bz = FLOOR(z), at = FLOOR(y + F(10));
    for (int k = 1; k >= -DROP; k--) {
        const Block b = world_get(w, bx, at + k, bz);
        if (block_liquid(b))
            return wades && b == B_LAVA;
        if (block_solid(b))
            return 1;
    }
    return 0;
}

/* A step along x and z: up a block if that lets it through. 1: something stops it. */
static int slide(const World *w, Animal *a, int down, fix dx, fix dz)
{
    Extent e;
    const fix nx = a->x + dx, nz = a->z + dz, high = high_of(a);
    if (!world_loaded(w, FLOOR(nx), FLOOR(nz)) || nx < -FIX(WORLD_LIMIT) || nx >= FIX(WORLD_LIMIT) || nz < -FIX(WORLD_LIMIT) || nz >= FIX(WORLD_LIMIT))
        return 1;
    if (!body_touches(w, nx, a->y, nz, HALF, high, &e)) {
        a->x = nx, a->z = nz;
        return 0;
    }
    const fix up = e.hi[1] - a->y;
    if (down && up > 0 && up <= FIX_ONE + F(2) && !body_touches(w, nx, e.hi[1], nz, HALF, high, 0)) {
        a->x = nx, a->z = nz, a->y = e.hi[1], a->rise -= up;
        return 0;
    }
    if (body_touches(w, a->x, a->y, a->z, HALF, high, 0)) {          /* (shut in: let it out) */
        a->x = nx, a->z = nz;
        return 0;
    }
    return 1;
}

/* ms on: along the way it faces, up or down. */
static void go_on(Game *g, Animal *a, int ms)
{
    Horse *const h = &g->horse;
    const World *const w = &g->world;
    const int wades = a->kind == A_WADER;
    const fix t = FIX_FRAC(ms, 1000), s = fsin(a->yaw), c = fcos(a->yaw), step = fmul(h->speed, t);
    const Block in = world_get(w, FLOOR(a->x), FLOOR(a->y + FIX_ONE), FLOOR(a->z)), low = world_get(w, FLOOR(a->x), FLOOR(a->y + F(20)), FLOOR(a->z));
    if (step) {
        if (h->down && !h->gallop && h->speed > 0 && !block_liquid(low) && !ground_ahead(w, a->x + s * 3 / 4, a->y, a->z + c * 3 / 4, wades))
            h->speed = 0;                               /* a drop: not at this pace */
        else if (slide(w, a, h->down, fmul(step, s), 0) + slide(w, a, h->down, 0, fmul(step, c)) == 2)
            h->speed = 0;
    }
    Extent e;
    if (block_wet(low)) {                               /* it swims, its back out of it */
        h->vy = toward(h->vy, block_wet(in) ? F(250) : 0, FIX(20) / 1000 * ms), h->top = a->y;
        h->speed = clampi(h->speed, -F(120), F(260));
    } else if (wades && low == B_LAVA) {                /* (under it: up again) */
        h->vy = F(300), h->top = a->y;
    } else {
        h->vy = h->vy - fmul(FALLS, t) < -FIX(40) ? -FIX(40) : h->vy - fmul(FALLS, t);
    }
    h->down = 0;
    for (fix left = fmul(h->vy, t); left;) {
        const fix by = clampi(left, -FIX_ONE / 4, FIX_ONE / 4);
        left -= by;
        const int to = FLOOR(a->y + by);
        if (wades && by < 0 && to < FLOOR(a->y) && world_get(w, FLOOR(a->x), to, FLOOR(a->z)) == B_LAVA) {
            a->y = FIX(to + 1), h->down = 1, h->vy = 0, h->top = a->y;      /* it stands on it, and so lands softly */
            break;
        }
        if (!body_touches(w, a->x, a->y + by, a->z, HALF, high_of(a), &e)) {
            a->y += by;
            continue;
        }
        if (by < 0 && e.hi[1] <= a->y + F(2))
            a->y = e.hi[1], h->down = 1;
        h->vy = 0;
        break;
    }
    h->top = a->y > h->top ? a->y : h->top;
    if (h->down) {
        const fix fell = h->top - a->y;
        h->top = a->y;
        if (fell > SAFE) {
            const int points = FLOOR(fell / 2) - 2;
            game_hurt(g, points, HURT_FALL);
            game_strike_animal(g, h->riding, points, a->x, a->z);
        }
    }
    if (wades && h->down && world_get(w, FLOOR(a->x), FLOOR(a->y - F(5)), FLOOR(a->z)) == B_LAVA) {
        if (a->saddle)
            deed_do(g, DEED_WADER);
        h->burn_ms = 500;
        return;
    }
    if (!wades && block_liquid(low) && !block_wet(low) && (h->burn_ms -= ms) <= 0) {
        h->burn_ms = 500;
        game_hurt(g, 4, HURT_LAVA);
        game_strike_animal(g, h->riding, 4, a->x, a->z);
    }
}

/* A wild one makes up its mind: it is yours, or you are off. */
static void decide(Game *g, Animal *a)
{
    static char note[48];
    if ((int)(game_rnd(g) % 100u) < a->temper) {
        a->tame = 1, a->kept = 1, a->temper = 100, a->heart_ms = 2500, a->rise = 0;
        g->changes++;
        deed_do(g, DEED_HORSE);
        snprintf(note, sizeof note, "The %s trusts you", animal_name(a->kind));
    } else {
        a->temper = (uint8_t)(a->temper + 5 < 100 ? a->temper + 5 : 100), a->rise = 0;
        get_off(g);
        player_push(&g->player, -3 * fsin(a->yaw), FIX(4), -3 * fcos(a->yaw));
        snprintf(note, sizeof note, "The %s threw you off. Try again", animal_name(a->kind));
    }
    game_note(g, note);
}

int horse_ride(Game *g, const Input *in, int dt)
{
    Horse *const h = &g->horse;
    if (h->riding < 0)
        return 0;
    Animal *const a = &g->animals.a[h->riding];
    Player *const p = &g->player;
    if (!a->ridden) {
        horse_reset(h);
        return 0;
    }
    if (!a->alive || a->dying_ms || a->realm != g->world.realm) {
        const fix x = a->x, y = a->y, z = a->z;
        horse_leave(g);
        if (a->realm == g->world.realm)
            ride_out(g, x, y, z);
        return 1;
    }
    const int wades = a->kind == A_WADER, rod = game_held(g) == I_FUNGUS_ROD;
    if (in->sneak && h->down) {
        int dry = !wades;
        for (int k = 0; k < 75 && !dry; k++) {          /* (not off it into the lava) */
            const int x = FLOOR(a->x) + k % 5 - 2, y = FLOOR(a->y + F(30)) + k / 25 - 1, z = FLOOR(a->z) + k / 5 % 5 - 2;
            dry = block_solid(world_get(&g->world, x, y - 1, z)) && !block_solid(world_get(&g->world, x, y, z)) && !block_liquid(world_get(&g->world, x, y, z)) &&
                  !block_solid(world_get(&g->world, x, y + 1, z));
        }
        if (dry) {
            get_off(g);
            return 1;
        }
        game_note(g, "Not here: there is only lava");
    }
    dt = dt > 250 ? 250 : dt;
    const int led = a->tame && a->saddle && (!wades || rod), was_at = FLOOR(a->x) ^ FLOOR(a->z) * 65536;
    h->turn = toward(h->turn, clampi(in->turn_x + in->move_x, -1, 1) * TURN, TURN * 5 * dt / 1000 + 1);
    p->yaw = (p->yaw + h->turn * dt / 1000 + in->look_dx) & ANGLE_MASK;
    p->pitch = clampi(p->pitch + in->look_dy + in->turn_y * DEG(90) * dt / 1000, -PITCH_MAX, PITCH_MAX);
    h->tap_ms = h->tap_ms > dt ? h->tap_ms - dt : 0;
    if (in->move_z <= 0)
        h->gallop = 0;
    else if (!h->fwd_was && h->tap_ms)
        h->gallop = 1;
    if (in->move_z > 0 && !h->fwd_was)
        h->tap_ms = TAP_MS;
    h->fwd_was = in->move_z > 0;
    h->dash_ms = h->dash_ms > dt ? h->dash_ms - dt : 0;
    if (wades) {
        h->gallop = 0;
        if (rod && in->place_held && !h->use_was && !h->dash_ms) {     /* the fungus held out further: off it goes */
            h->dash_ms = 4000;
            if (g->mode == MODE_SURVIVAL && slot_wear(&g->inv[g->slot], 1, game_rnd(g) >> 4))
                game_note(g, "Your fungus rod is worn through");
        }
        h->use_was = in->place_held;
    }
    int want = a->yaw, turned;
    fix fast = 0;
    if (led) {
        const fix most = wades ? F(260) : F(10) * a->pace, trot = most * 6 / 10 < F(520) ? most * 6 / 10 : F(520);
        fast = in->move_z > 0 ? h->gallop ? most : trot : in->move_z < 0 ? -F(120) : 0;
        if (wades && fast > 0)
            fast = (world_get(&g->world, FLOOR(a->x), FLOOR(a->y - F(5)), FLOOR(a->z)) == B_LAVA ? F(480) : F(260)) * (h->dash_ms ? 7 : 4) / 4;
        if (fast || h->speed || size_of(turn_to(a->yaw, p->yaw)) > DEG(70))
            want = p->yaw;
        /* the jump: the longer you gather, the higher */
        if (wades)
            ;
        else if (in->jump && h->down)
            h->gather_ms = h->gather_ms + dt < GATHER_MS ? h->gather_ms + dt : GATHER_MS;
        else if (h->gather_ms) {
            if (h->down && !in->jump)
                h->vy = leap_speed(F(10) * a->leap * (GATHER_MS / 3 + h->gather_ms * 2 / 3) / GATHER_MS), h->down = 0, a->y += FIX_ONE / 64, deed_do(g, DEED_LEAP);
            h->gather_ms = 0;
        }
    } else {                                            /* where it likes */
        a->walk_ms -= dt;
        if (a->walk_ms <= 0)
            a->walk_ms = 500 + (int)(game_rnd(g) % 900u), a->want = (int)(game_rnd(g) & ANGLE_MASK);
        want = a->want, fast = wades ? F(60) : a->tame ? FIX_ONE : F(450);
    }
    const int before = a->yaw, off = turn_to(a->yaw, want);
    a->yaw = (want - ease_to(off, 0, FOLLOW, dt)) & ANGLE_MASK;
    turned = size_of(turn_to(before, a->yaw));
    if (h->down || block_liquid(world_get(&g->world, FLOOR(a->x), FLOOR(a->y + F(20)), FLOOR(a->z))))
        h->speed = toward(h->speed, fast, (size_of(fast) < size_of(h->speed) ? 16 : 10) * FIX_FRAC(dt, 1000));
    const fix y0 = a->y;
    a->rise = toward(a->rise, 0, FIX_FRAC(dt * 6, 1000));
    for (int left = dt; left > 0 && h->riding >= 0 && !a->dying_ms; left -= 25)
        go_on(g, a, left < 25 ? left : 25);
    if (h->riding < 0 || a->dying_ms || g->knocked_out)
        return 1;
    a->rise = clampi(a->rise, -FIX(2), FIX(2));
    if (h->down && y0 > a->y && y0 - a->y <= FIX_ONE + F(2) && h->speed && !a->rise)
        a->rise = 0;
    a->speed = h->speed;
    const int stride = (int)(fmul(size_of(h->speed), FIX_FRAC(dt, 1000)) >> 5) + turned, most = ANGLE_STEPS * 3 * dt / 1000;
    a->gait = toward(a->gait, h->speed || turned ? FIX_ONE : 0, FIX_FRAC(dt * 6, 1000));
    a->stride = a->gait ? (a->stride + (stride > most ? most : stride)) & ANGLE_MASK : 0;
    if (h->gallop && h->down && h->speed > F(500) && was_at != (FLOOR(a->x) ^ FLOOR(a->z) * 65536)) {
        const int under = world_get(&g->world, FLOOR(a->x), FLOOR(a->y - FIX_ONE / 16), FLOOR(a->z));
        if (under && motes_level)
            motes_dust(&g->motes, under, a->x - fsin(a->yaw), a->y, a->z - fcos(a->yaw), 120, 3);
    }
    if (!a->tame) {
        h->buck_ms += dt;
        a->rise = size_of(fsin(h->buck_ms * ANGLE_STEPS / 700)) / 3;
        if ((h->toss_ms -= dt) <= 0) {
            decide(g, a);
            if (h->riding < 0)
                return 1;
        }
    }
    seat(g, a);
    return 1;
}

/* ---- what you do to one ---- */

static int bag_takes(Game *g, int item) { return g->mode == MODE_CREATIVE || !inv_add(g->inv, item, 1); }

static const Item CLAD[4] = {0, I_BARDING, I_BARDING + 1, I_BARDING + 2};

int horse_tie(Game *g, int x, int y, int z)
{
    if (world_get(&g->world, x, y, z) != S_FENCE || !animals_tie(&g->animals, x, y, z))
        return 0;
    g->changes++;
    hand_do(&g->hand, HAND_PUT);
    game_note(g, "Tied to the fence");
    return 1;
}

int horse_use(Game *g, int i, int item, const char **note)
{
    Animal *const a = &g->animals.a[i];
    *note = 0;
    if (item == I_LEAD && !a->tied) {
        if (!animals_lead(&g->animals, i))
            return 0;
        game_use_one(g), g->changes++;
        *note = "It is on the lead. Enter at a fence ties it";
        return 1;
    }
    if (a->tied && !animal_likes(a->kind, item) && !(g->player.sneaking && a->pack)) {
        animals_unlead(&g->animals, i), g->changes++;
        if (g->mode == MODE_SURVIVAL && inv_add(g->inv, I_LEAD, 1))
            drops_item(&g->drops, I_LEAD, 1, a->x, a->y + FIX_ONE, a->z);
        *note = "You take the lead off";
        return 1;
    }
    const int sneak = g->player.sneaking;
    if (a->kind == A_WADER && !a->baby_ms && (item == I_SADDLE || (a->saddle && !animal_likes(a->kind, item)))) {
        if (item == I_SADDLE && !a->saddle) {
            if (!a->kept && animals_kept(&g->animals) >= KEPT_MOST) {
                *note = "You keep enough animals";
                return 1;
            }
            game_use_one(g), g->changes++;
            a->saddle = a->tame = a->kept = 1;
            *note = "Saddled. A fungus on a rod shows it the way";
        } else if (sneak) {
            if (bag_takes(g, I_SADDLE)) {
                a->saddle = 0, g->changes++;
                *note = "You take it off";
            } else {
                *note = "Your bag is full";
            }
        } else if (g->boats.riding < 0 && g->carts.riding < 0) {
            get_on(g, i);
            *note = item == I_FUNGUS_ROD ? "It goes where you look. Enter: faster" : "Hold a fungus on a rod, and it goes where you look";
        }
        return 1;
    }
    if (!animal_horse(a->kind))
        return 0;
    if (item == I_SADDLE || (item >= I_BARDING && item <= I_BARDING + 2)) {
        const int k = item == I_SADDLE ? 0 : item - I_BARDING + 1;
        if (!a->tame || a->baby_ms) {
            *note = a->baby_ms ? "It is too young" : "It doesn't trust you yet. Ride it first";
        } else if (k && a->kind != A_HORSE) {
            *note = "Donkeys wear no armour";
        } else if (k ? a->clad == k : a->saddle) {
            *note = "It wears one";
        } else {
            const int was = k ? CLAD[a->clad] : 0;
            game_use_one(g);
            if (was && !bag_takes(g, was))
                drops_item(&g->drops, was, 1, a->x, a->y + FIX_ONE, a->z);
            if (k)
                a->clad = (uint8_t)k;
            else
                a->saddle = 1;
            g->changes++;
            *note = k ? "Its armour is on" : "Saddled. Enter gets on";
        }
        return 1;
    }
    if (item == B_CHEST && a->kind == A_DONKEY && a->tame && !a->baby_ms && !a->pack) {
        int k = 1;
        while (k < 256 && chests_find(&g->chests, REALM_SURFACE, k, PACK_Y, 0) >= 0)
            k++;
        if (k > 255 || chests_add(&g->chests, REALM_SURFACE, k, PACK_Y, 0) < 0) {
            *note = "Not enough memory";
            return 1;
        }
        a->pack = (uint8_t)k, game_use_one(g), g->changes++;
        *note = "It carries chests. Shift and Enter opens them";
        return 1;
    }
    if (animal_likes(a->kind, item) && !sneak && animals_feed(&g->animals, i, item)) {
        static char fed[64];
        game_use_one(g), g->changes++;
        snprintf(fed, sizeof fed, a->love_ms ? "The %s looks for another" : a->baby_ms ? "The young %s grows" : a->tame ? "The %s eats" : "The %s eats. It trusts you more",
                 animal_name(a->kind));
        *note = fed;
        return 1;
    }
    if (a->baby_ms) {
        *note = "It is too young to ride";
        return 1;
    }
    if (sneak) {                                        /* its chests, or what it wears */
        const int c = a->pack ? chests_find(&g->chests, REALM_SURFACE, a->pack, PACK_Y, 0) : -1;
        if (c >= 0) {
            g->box = BOX_PACK, g->chest = c, g->chest2 = -1, g->chest_moved = g->chest_new = 0;
            g->bag_open = 1, g->bag_cur = BAG_AT_CHEST, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
        } else if (a->clad || a->saddle) {
            const int off = a->clad ? CLAD[a->clad] : I_SADDLE;
            if (!bag_takes(g, off)) {
                *note = "Your bag is full";
                return 1;
            }
            if (a->clad)
                a->clad = 0;
            else
                a->saddle = 0;
            g->changes++;
            *note = "You take it off";
        }
        return 1;
    }
    if (!a->tame && !a->kept && animals_kept(&g->animals) >= KEPT_MOST) {
        *note = "You keep enough animals";
        return 1;
    }
    if (g->boats.riding >= 0 || g->carts.riding >= 0)
        return 1;
    get_on(g, i);
    if (a->tame)
        *note = a->saddle ? "Two taps forward: gallop. Hold jump: leap" : "Without a saddle it goes where it likes";
    return 1;
}

void horse_spill(Game *g, int i)
{
    Animal *const a = &g->animals.a[i];
    const fix x = a->x, y = a->y + FIX_ONE / 2, z = a->z;
    const int drop = g->mode == MODE_SURVIVAL;
    if (a->tied && drop)
        drops_item(&g->drops, I_LEAD, 1, x, y, z);
    if (a->saddle && drop)
        drops_item(&g->drops, I_SADDLE, 1, x, y, z);
    if (a->clad && drop)
        drops_item(&g->drops, CLAD[a->clad], 1, x, y, z);
    const int c = a->pack ? chests_find(&g->chests, REALM_SURFACE, a->pack, PACK_Y, 0) : -1;
    if (c >= 0) {
        for (int k = 0; k < PACK_SLOTS && drop; k++)
            drops_thing(&g->drops, &g->chests.all[c].s[k], x, y, z);
        if (drop)
            drops_item(&g->drops, B_CHEST, 1, x, y, z);
        chests_drop(&g->chests, c);
    }
    a->tied = a->saddle = a->clad = a->pack = 0;
}

/* ---- pictures ---- */

/* A rope from (ax, ay, az) to (bx, by, bz). */
static void rope(RBox *b, fix ax, fix ay, fix az, fix bx, fix by, fix bz)
{
    const fix dx = bx - ax, dy = by - ay, dz = bz - az;
    const fix flat = (fix)root((int64_t)dx * dx + (int64_t)dz * dz), all = (fix)root((int64_t)flat * flat + (int64_t)dy * dy);
    memset(b, 0, sizeof *b);
    b->x = ax + dx / 2, b->y = ay + dy / 2, b->z = az + dz / 2;
    b->hx = b->hy = F(2), b->hz = all / 2;
    b->yaw = heading(dx, dz) & ANGLE_MASK, b->tilt = heading(dy, flat) & ANGLE_MASK;
    b->r = 116, b->g = 82, b->b = 52;
}

int horse_boxes(const Game *g, const Camera *eye, int outside, RBox *out, int max)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX && n < max; i++) {
        const Animal *const a = &g->animals.a[i];
        if (!a->alive || a->dying_ms || !a->tied || a->realm != g->world.realm)
            continue;
        const fix neck = a->baby_ms ? F(50) : animal_horse(a->kind) ? F(140) : F(75);
        const fix x = a->x + fsin(a->yaw) / 3, z = a->z + fcos(a->yaw) / 3;
        if (a->tied == TIED_POST)
            rope(&out[n++], x, a->y + neck, z, FIX(a->px) + FIX_ONE / 2, FIX(a->py) + F(75), FIX(a->pz) + FIX_ONE / 2);
        else if (outside)
            rope(&out[n++], x, a->y + neck, z, g->player.x + fcos(g->you.yaw) / 3, g->player.y + F(80), g->player.z - fsin(g->you.yaw) / 3);
        else                                            /* from your hand, under the picture's edge */
            rope(&out[n++], x, a->y + neck, z, eye->x + fcos(eye->yaw) / 3 + fsin(eye->yaw) / 3, eye->y - F(55), eye->z - fsin(eye->yaw) / 3 + fcos(eye->yaw) / 3);
    }
    const int i = g->horse.riding;
    if (i < 0)
        return n;
    static RBox part[ANIMAL_BOXES];                     /* (big for the stack) */
    const int all = animals_boxes_but(&g->animals, ~(1u << i), part, ANIMAL_BOXES);
    if (!outside) {
        for (int k = 0; k < all && n < max; k++)
            out[n++] = part[k];
        return n;
    }
    /* You on it: your leg on the far side, then it and you, and its neck and head before or after both, as it is nearer or further. */
    const Animal *const a = &g->animals.a[i];
    static RBox you[YOU_BOXES];
    int first = 0;
    const int m = you_boxes(&g->you, &g->player, &g->hand, g->hurt_ms > 0, &g->world, eye, you, YOU_BOXES), at = n;
    first = m < 2 ? m : 2;
    const int before = fmul(eye->x - a->x, fsin(a->yaw)) + fmul(eye->z - a->z, fcos(a->yaw)) > 0;
    for (int k = 0; k < first && n < max; k++)
        out[n++] = you[k];
    if (!m) {                                           /* (unseen: only the horse) */
        for (int k = 0; k < all && n < max; k++)
            out[n++] = part[k];
        return n;
    }
    for (int turn = 0; turn < 3; turn++) {
        const int what = before ? turn : (turn + 2) % 3 == 2 ? 2 : turn - 1;        /* 0 its body, 1 you, 2 its head */
        for (int k = 0; k < (what == 1 ? m : all) && n < max; k++) {
            if (what == 1) {
                if (k >= first)
                    out[n++] = you[k];
                continue;
            }
            const int head = part[k].pic && animal_head_part(part[k].pic);
            if (head == (what == 2))
                out[n] = part[k], out[n++].group = (uint8_t)(250 + (what == 2));
        }
    }
    for (int k = at; k < n; k++)
        out[k].same = k > at;
    return n;
}

uint32_t horse_hud_key(const Game *g)
{
    if (g->horse.riding < 0)
        return 0;
    const Animal *const a = &g->animals.a[g->horse.riding];
    return 1u + (uint32_t)(g->horse.gather_ms * 91 / GATHER_MS) + ((uint32_t)a->hp << 8) + ((uint32_t)a->whole << 16);
}
