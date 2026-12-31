#include "fish.h"
#include "gait.h"
#include "game.h"
#include "runes.h"
#include <stdio.h>
#include <string.h>

#define F(hundredths) FIX_FRAC(hundredths, 100)
#define THROW FIX(13)                     /* blocks a second, the way you look */
#define THROW_UP FIX(3)
#define PULL_DOWN FIX(16)
#define FLY_MOST_MS 4000
#define LINE_MOST 24                      /* blocks: further off it comes in */
#define COMES_MS 1600                     /* bubbles run up to the float so long before the bite */
#define BITE_MS 1100
#define DIP F(28)
#define LINE_PARTS 9

void fish_reset(Fishing *f) { memset(f, 0, sizeof *f); }

/* How long until something bites: 5 to 20 s; sooner in rain, later in a puddle or under a roof. */
static int wait_ms(Game *g, int x, int y, int z)
{
    int ms = 5000 + (int)(game_rnd(g) % 15001u), water = 0;
    for (int dz = -2; dz <= 2; dz++)
        for (int dx = -2; dx <= 2; dx++)
            water += world_get(&g->world, x + dx, y, z + dz) == B_WATER;
    if (water < 12)
        ms += 6000;
    if (!world_open_sky(&g->world, x, y + 1, z))
        ms += 3000;
    else if (g->raining)
        ms -= ms / 4;
    return ms;
}

/* The rod's end, where the line begins: in your eyes' view the end of the one in your hand, from
 * outside that of the one your figure holds out (you.c: from the shoulder, in quarter dots). */
static void rod_end(const Game *g, int outside, fix at[3])
{
    const Player *const p = &g->player;
    if (outside) {
        const int up = g->you.sits ? DEG(48) : DEG(22);
        const fix s = fsin(g->you.yaw), c = fcos(g->you.yaw), st = fsin(up), ct = fcos(up), side = F(35);
        const fix on = 64 * ct + 38 * st, rise = 64 * st - 38 * ct;                 /* (0.01465 of a block each) */
        const fix far = on / 1024 * 15, high = rise / 1024 * 15;
        at[0] = p->x + fmul(s, far) + fmul(c, side), at[1] = p->y + F(129) + high, at[2] = p->z + fmul(c, far) - fmul(s, side);
        return;
    }
    const Camera e = game_camera(g);
    fix f[3];
    camera_forward(&e, &f[0], &f[1], &f[2]);
    const fix s = fsin(e.yaw), c = fcos(e.yaw), st = fsin(e.pitch), ct = fcos(e.pitch), side = F(50), up = -F(22);
    at[0] = e.x + f[0] + fmul(c, side) - fmul(fmul(s, st), up);
    at[1] = e.y + f[1] + fmul(ct, up);
    at[2] = e.z + f[2] - fmul(s, side) - fmul(fmul(c, st), up);
}

static void throw_out(Game *g)
{
    Fishing *const f = &g->fishing;
    const Camera c = game_camera(g);
    fix d[3];
    camera_forward(&c, &d[0], &d[1], &d[2]);
    *f = (Fishing){.state = FISH_FLIES, .x = c.x + d[0] / 2, .y = c.y + d[1] / 2, .z = c.z + d[2] / 2,
                   .vx = fmul(d[0], THROW), .vy = fmul(d[1], THROW) + THROW_UP, .vz = fmul(d[2], THROW),
                   .slot = g->slot, .realm = (uint8_t)g->world.realm};
    hand_do(&g->hand, HAND_SWING);
}

/* What bit comes out of the water in an arc and lands by you. */
static void pull_in(Game *g)
{
    const Fishing *const f = &g->fishing;
    int n, wear;
    const int item = fish_catch(game_rnd(g), &n, &wear);
    const Slot s = {.item = (Item)item, .count = (uint8_t)n, .wear = (uint16_t)wear,
                    .enchant = item == I_RUNE_BOOK ? runes_roll(I_BOOK, 10 + (int)(game_rnd(g) % 20u), 1, game_rnd(g), 0) : 0};
    const fix dx = g->player.x - f->x, dy = g->player.y + FIX_ONE - f->y, dz = g->player.z - f->z;
    drops_toss(&g->drops, &s, f->x, f->y + F(20), f->z, dx, dy, dz);
    drops_xp(&g->drops, 1 + (int)(game_rnd(g) % 6u), g->player.x, g->player.y + FIX_ONE, g->player.z);
    chips_splash(&g->chips, f->x, f->y, f->z, 8);
    static char note[40];
    snprintf(note, sizeof note, "%s", item_name(item));
    game_note(g, note);
    if (g->mode == MODE_SURVIVAL)
        game_wear_held(g, 1);
}

int fish_use(Game *g, int item)
{
    Fishing *const f = &g->fishing;
    if (item != I_ROD)
        return 0;
    if (f->state == FISH_IN) {
        throw_out(g);
        return 1;
    }
    if (f->state == FISH_BITES)
        pull_in(g);
    hand_do(&g->hand, HAND_PUT);
    fish_reset(f);
    return 1;
}

/* Through the air: into water it floats, on anything else it lies. */
static void fly(Game *g, int dt)
{
    Fishing *const f = &g->fishing;
    const World *const w = &g->world;
    for (int left = dt; left > 0; left -= 20) {
        const fix t = FIX_FRAC(left < 20 ? left : 20, 1000);
        f->vy -= fmul(PULL_DOWN, t);
        const fix nx = f->x + fmul(f->vx, t), ny = f->y + fmul(f->vy, t), nz = f->z + fmul(f->vz, t);
        const int x = FLOOR(nx), y = FLOOR(ny), z = FLOOR(nz);
        if (!world_loaded(w, x, z) || y < 0 || f->age_ms > FLY_MOST_MS) {
            fish_reset(f);
            return;
        }
        const int in = y < WORLD_H ? world_get(w, x, y, z) : B_AIR;
        if (liquid_kind((Block)in) == LIQUID_LAVA) {
            chips_puff(&g->chips, nx, ny, nz, F(20), 250, 150, 40, 4);
            fish_reset(f);
            return;
        }
        if (block_liquid((Block)in)) {
            int top = y;
            while (top + 1 < WORLD_H && block_liquid(world_get(w, x, top + 1, z)))
                top++;
            f->x = nx, f->y = FIX(top + 1), f->z = nz;
            f->state = in == B_WATER ? FISH_WAITS : FISH_LIES;      /* (nothing lives in the Netherglow's glow) */
            f->ms = wait_ms(g, x, top, z), f->from = (int)(game_rnd(g) & ANGLE_MASK);
            chips_splash(&g->chips, f->x, f->y, f->z, 4);
            return;
        }
        if (y < WORLD_H && world_in_solid(w, nx, ny, nz)) {
            if (f->vy < 0 && !world_in_solid(w, nx, f->y, nz)) {    /* down on top of something */
                f->x = nx, f->z = nz, f->y = world_floor(w, nx, ny, nz) + F(6), f->state = FISH_LIES;
                return;
            }
            f->vx = f->vz = 0;                                      /* a wall: down along it */
            if (world_in_solid(w, f->x, ny, f->z)) {
                if (f->vy < 0) {
                    f->state = FISH_LIES;
                    return;
                }
                f->vy = 0;
            } else {
                f->y = ny;
            }
            continue;
        }
        f->x = nx, f->y = ny, f->z = nz;
    }
}

void fish_update(Game *g, int dt)
{
    Fishing *const f = &g->fishing;
    if (f->state == FISH_IN)
        return;
    dt = dt > 250 ? 250 : dt;
    const fix dx = f->x - g->player.x, dz = f->z - g->player.z;
    if (g->bag_open || g->map_open || g->knocked_out || g->travelling || game_held(g) != I_ROD || g->slot != f->slot ||
        f->realm != g->world.realm || size_of(dx) > FIX(LINE_MOST) || size_of(dz) > FIX(LINE_MOST)) {
        fish_reset(f);
        return;
    }
    f->age_ms += dt;
    if (f->state == FISH_FLIES) {
        fly(g, dt);
        return;
    }
    if (f->state == FISH_LIES)
        return;
    if (world_get(&g->world, FLOOR(f->x), FLOOR(f->y) - 1, FLOOR(f->z)) != B_WATER) {
        fish_reset(f);                              /* (the water has gone, or something was built there) */
        return;
    }
    const int was = f->ms;
    f->ms = f->ms > dt ? f->ms - dt : 0;
    if (f->state == FISH_WAITS) {
        /* bubbles in a line up to the float, nearer and nearer */
        if (f->ms < COMES_MS && f->ms / 90 != was / 90) {
            const fix off = fmul(FIX(4), FIX_FRAC(f->ms, COMES_MS));
            chips_puff(&g->chips, f->x + fmul(fsin(f->from), off), f->y + F(4), f->z + fmul(fcos(f->from), off), F(12), 214, 232, 246, 1);
        }
        if (!f->ms) {
            f->state = FISH_BITES, f->ms = BITE_MS;
            chips_splash(&g->chips, f->x, f->y, f->z, 6);
        }
    } else if (!f->ms) {
        f->state = FISH_WAITS;                      /* too late: it swims off, and another may come */
        f->ms = wait_ms(g, FLOOR(f->x), FLOOR(f->y) - 1, FLOOR(f->z)), f->from = (int)(game_rnd(g) & ANGLE_MASK);
        game_note(g, "It got away");
    }
}

int fish_boxes(const Game *g, const Camera *eye, int outside, RBox *out, int max)
{
    const Fishing *const f = &g->fishing;
    if (f->state == FISH_IN || max < LINE_PARTS + 3)
        return 0;
    int n = 0;
    /* a bite pulls it under and lets it up again, twice in the time there is */
    const fix y = f->y - (f->state == FISH_BITES ? F(6) + fmul(DIP - F(6), size_of(fsin((BITE_MS - f->ms) * (ANGLE_STEPS / 2) / (BITE_MS / 2)))) : 0);
    fix from[3];
    rod_end(g, outside, from);
    /* the line, slack while it lies in the water: straight pieces of a hanging curve */
    const fix dx = f->x - from[0], dy = y + F(22) - from[1], dz = f->z - from[2];
    const fix sag = f->state == FISH_WAITS || f->state == FISH_LIES ? F(45) : F(10);
    fix a[3] = {from[0], from[1], from[2]};
    for (int k = 1; k <= LINE_PARTS; k++) {
        const fix t = FIX_FRAC(k, LINE_PARTS);
        const fix b[3] = {from[0] + fmul(dx, t), from[1] + fmul(dy, t) - fmul(sag, 4 * fmul(t, FIX_ONE - t)), from[2] + fmul(dz, t)};
        const fix ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
        const int yaw = heading(ux, uz);
        const fix along = fmul(ux, fsin(yaw)) + fmul(uz, fcos(yaw));
        const fix long_ = fsqrt(fmul(along, along) + fmul(uy, uy));
        /* thicker further off: always about a dot wide */
        const fix away = size_of(b[0] - eye->x) + size_of(b[2] - eye->z), thick = away / 480;
        out[n++] = (RBox){.x = (a[0] + b[0]) / 2, .y = (a[1] + b[1]) / 2, .z = (a[2] + b[2]) / 2, .hx = thick, .hy = thick,
                          .hz = long_ / 2 + thick, .yaw = yaw, .tilt = heading(uy, along), .r = 226, .g = 226, .b = 220};
        for (int i = 0; i < 3; i++)
            a[i] = b[i];
    }
    out[n++] = (RBox){.x = f->x, .y = y + F(1), .z = f->z, .hx = F(11), .hy = F(7), .hz = F(11), .r = 240, .g = 240, .b = 236};
    out[n++] = (RBox){.x = f->x, .y = y + F(14), .z = f->z, .hx = F(11), .hy = F(6), .hz = F(11), .r = 214, .g = 44, .b = 36, .same = 1};
    out[n++] = (RBox){.x = f->x, .y = y + F(24), .z = f->z, .hx = F(2), .hy = F(4), .hz = F(2), .r = 60, .g = 44, .b = 34, .same = 1};
    return n;
}

/* Of a hundred: 52 cod, 20 salmon and 13 pufferfish, 10 things nobody wants, 4 good ones, and a treasure map. */
int fish_catch(uint32_t r, int *n, int *wear)
{
    static const Item JUNK[] = {I_STICK, I_STRING, I_LEATHER, I_BONES, I_ROD, I_LEATHER, I_STICK, I_STRING, I_BONES, I_ROD};
    static const Item GOOD[] = {I_BOW, I_CRYSTAL, I_GOLD, I_AMBER};
    const unsigned roll = r % 100u, more = r / 100u;
    *n = 1, *wear = 0;
    if (roll < 85)
        return roll < 52 ? I_FISH : roll < 72 ? I_SALMON : I_PUFFER;
    if (roll == 99)
        return I_TREASURE_MAP;
    const int item = roll < 95 ? JUNK[roll - 85] : roll == 95 && more % 2 ? I_RUNE_BOOK : roll == 96 && more % 4 == 0 ? I_SADDLE : GOOD[roll - 95];
    if (item == I_ROD)
        *wear = item_life(I_ROD) - 2 - (int)(more % 20u);             /* nearly worn out */
    else if (item == I_BOW)
        *wear = (int)(more % (unsigned)(item_life(I_BOW) / 4));
    else if (item == I_GOLD || item == I_AMBER)
        *n = 1 + (int)(more % 3u);
    return item;
}
