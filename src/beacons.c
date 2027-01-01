#include "beacons.h"
#include "brew.h"
#include "draw.h"
#include "game.h"
#include "map.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* what each step has to choose from */
static const int8_t GIVES[3][2] = {{FX_SWIFT, FX_HASTE}, {FX_TOUGH, FX_LEAP}, {FX_STRENGTH, -1}};
/* what a choice costs: one of these, the first you have */
static const int16_t COSTS[] = {I_IRON, I_AMBER, I_GOLD, I_CRYSTAL, I_UMBRITE};
#define GIVE_MS 400
#define LASTS_MS 10000                   /* after you have gone */

int beacons_find(const Beacons *b, int realm, int x, int y, int z)
{
    for (int i = 0; i < b->n; i++)
        if (b->b[i].x == x && b->b[i].z == z && b->b[i].y == y && b->b[i].realm == realm)
            return i;
    return -1;
}

static int step_of(int fx)               /* which step an effect is from, 1 to 3; 0: none has it */
{
    for (int k = 0; k < 3; k++)
        if (fx == GIVES[k][0] || fx == GIVES[k][1])
            return fx < 0 ? 0 : k + 1;
    return 0;
}

int beacon_sound(const Beacon *b)
{
    return b->y < WORLD_H && b->realm < REALMS && b->steps <= BEACON_STEPS && (!b->gives || step_of(b->gives - 1)) && b->more <= MORE_STRONG &&
           b->colour < 6 && abs(b->x) <= WORLD_LIMIT && abs(b->z) <= WORLD_LIMIT;
}

int beacon_steps(const World *w, int x, int y, int z)
{
    int n = 0;
    for (int k = 1; k <= BEACON_STEPS && y - k >= 0; k++, n++)
        for (int a = -k; a <= k; a++)
            for (int b = -k; b <= k; b++) {
                const Block c = world_get(w, x + a, y - k, z + b);
                if (c != B_IRON_BLOCK && c != B_GOLD_BLOCK && c != B_CRYSTAL_BLOCK)
                    return n;
            }
    return n;
}

static int all_there(const World *w, int x, int z)     /* are the chunks under it, and round it, in the window? */
{
    return world_loaded(w, x - BEACON_STEPS, z - BEACON_STEPS) && world_loaded(w, x + BEACON_STEPS, z - BEACON_STEPS) &&
           world_loaded(w, x - BEACON_STEPS, z + BEACON_STEPS) && world_loaded(w, x + BEACON_STEPS, z + BEACON_STEPS);
}

static int open_sky(const World *w, int x, int y, int z)
{
    for (y++; y < WORLD_H; y++) {
        const Block b = world_get(w, x, y, z);
        if (b && b != B_GLASS && b != B_WATER && !block_shaped(b))
            return 0;
    }
    return 1;
}

static int colour_there(const Game *g, const Beacon *b)     /* of a banner on one of its four sides */
{
    static const int8_t SIDE[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (int k = 0; k < 4; k++) {
        const int x = b->x + SIDE[k][0], z = b->z + SIDE[k][1];
        const Block at = world_get(&g->world, x, b->y, z);
        if (shape_banner(at) && !((at - S_BANNER) & 4))
            return (fixture_look(&g->fixtures, b->realm, x, b->y, z, at) & 7) % 6;
    }
    return 0;
}

/* Count again what the i-th stands on: 1 if its light changed. */
static int look_at(Game *g, int i)
{
    Beacon *const b = &g->beacons.b[i];
    const Beacon was = *b;
    b->steps = (uint8_t)(open_sky(&g->world, b->x, b->y, b->z) ? beacon_steps(&g->world, b->x, b->y, b->z) : 0);
    b->colour = (uint8_t)colour_there(g, b);
    return was.steps != b->steps || was.colour != b->colour;
}

void beacon_laid(Game *g, int x, int y, int z)
{
    Beacons *const all = &g->beacons;
    int i = beacons_find(all, g->world.realm, x, y, z);
    if (i < 0 && all->n >= BEACONS_MOST) {
        game_note(g, "The sky holds no more beacons");
        return;
    }
    if (i < 0)
        i = all->n++;
    all->b[i] = (Beacon){.x = x, .z = z, .y = (uint8_t)y, .realm = g->world.realm};
    all->look_ms = 0;
}

void beacon_lost(Game *g, int x, int y, int z)
{
    Beacons *const all = &g->beacons;
    const int i = beacons_find(all, g->world.realm, x, y, z);
    if (i < 0)
        return;
    all->b[i] = all->b[--all->n];
    if (g->map_open == MAP_BEACON)
        g->map_open = MAP_SHUT;
}

void beacons_update(Game *g, int dt)
{
    Beacons *const all = &g->beacons;
    if (!all->n)
        return;
    if ((all->look_ms -= dt) <= 0) {
        all->look_ms = BEACON_LOOKS_MS;
        for (int i = all->n - 1; i >= 0; i--) {
            const Beacon *const b = &all->b[i];
            if (b->realm != g->world.realm || !all_there(&g->world, b->x, b->z))
                continue;
            if (world_get(&g->world, b->x, b->y, b->z) != S_BEACON) {      /* (something took it that doesn't say so) */
                beacon_lost(g, b->x, b->y, b->z);
                continue;
            }
            const int dark = !b->steps;
            if (look_at(g, i) && dark && b->steps && labs((long)b->x - FLOOR(g->player.x)) <= 50 && labs((long)b->z - FLOOR(g->player.z)) <= 50)
                deed_do(g, DEED_BEACON), game_note(g, "The beacon is lit");
            if (b->steps == BEACON_STEPS && labs((long)b->x - FLOOR(g->player.x)) <= 50 && labs((long)b->z - FLOOR(g->player.z)) <= 50)
                deed_do(g, DEED_PYRAMID);
        }
    }
    if ((all->give_ms -= dt) > 0)
        return;
    all->give_ms = GIVE_MS;
    for (int i = 0; i < all->n; i++) {
        const Beacon *const b = &all->b[i];
        const int reach = beacon_reach(b->steps);
        if (b->realm != g->world.realm || !b->gives || b->steps < step_of(b->gives - 1) || g->knocked_out ||
            labs((long)b->x - FLOOR(g->player.x)) > reach || labs((long)b->z - FLOOR(g->player.z)) > reach || FLOOR(g->player.y) < b->y - reach)
            continue;
        const int all4 = b->steps == BEACON_STEPS;
        fx_add(&g->fx, b->gives - 1, all4 && b->more == MORE_STRONG ? 2 : 1, LASTS_MS);
        if (all4 && b->more == MORE_REGEN)
            fx_add(&g->fx, FX_REGEN, 1, LASTS_MS);
    }
}

int beacons_shown(const Game *g, fix x, fix z, RBeam *out, int most)
{
    static const uint8_t LIGHT[6][3] = {{214, 244, 255}, {255, 92, 80}, {255, 226, 96}, {104, 140, 255}, {112, 236, 104}, {92, 84, 112}};
    int n = 0;
    int32_t far[16];
    if (most > 16)
        most = 16;
    for (int i = 0; i < g->beacons.n; i++) {
        const Beacon *const b = &g->beacons.b[i];
        const int32_t dx = b->x - FLOOR(x), dz = b->z - FLOOR(z);
        if (!b->steps || b->realm != g->world.realm || abs(dx) > BEACON_SIGHT || abs(dz) > BEACON_SIGHT || dx * dx + dz * dz > BEACON_SIGHT * BEACON_SIGHT)
            continue;
        int at = n < most ? n++ : n;
        const int32_t d = dx * dx + dz * dz;
        if (at == most && far[at - 1] <= d)
            continue;
        if (at == most)
            at--;
        for (; at > 0 && far[at - 1] > d; at--)
            far[at] = far[at - 1], out[at] = out[at - 1];
        far[at] = d;
        out[at] = (RBeam){FIX(b->x) + FIX_ONE / 2, FIX(b->y + 1), FIX(b->z) + FIX_ONE / 2, LIGHT[b->colour][0], LIGHT[b->colour][1], LIGHT[b->colour][2], 0};
    }
    return n;
}

/* ---- the screen ---- */

static int cost_of(const Game *g)                       /* what you would pay with, 0: you have none of it */
{
    if (g->mode == MODE_CREATIVE)
        return I_IRON;
    for (unsigned k = 0; k < sizeof COSTS / sizeof COSTS[0]; k++)
        if (inv_count(g->inv, COSTS[k]) > 0)
            return COSTS[k];
    return 0;
}

void beacon_open(Game *g, int x, int y, int z)
{
    Beacons *const all = &g->beacons;
    int i = beacons_find(all, g->world.realm, x, y, z);
    if (i < 0) {                                        /* (there were too many when it was put there) */
        beacon_laid(g, x, y, z);
        if ((i = beacons_find(all, g->world.realm, x, y, z)) < 0)
            return;
    }
    look_at(g, i);
    if (!all->b[i].steps) {
        game_note(g, !open_sky(&g->world, x, y, z) ? "It needs open sky over it" : "It needs 3 x 3 blocks of iron, gold or crystal under it");
        return;
    }
    all->at = i, all->row = all->side = 0, all->gives = all->b[i].gives, all->more = all->b[i].more;
    g->map_open = MAP_BEACON, g->map_drawn = g->bag_drawn = 0, g->note_ms = 0;
}

/* rows: the three steps, the fourth, and what it costs */
static int can_pick(const Beacons *b, int row, int side)
{
    return row < 3 ? GIVES[row][side] >= 0 && b->b[b->at].steps > row : row == 3 ? b->b[b->at].steps == BEACON_STEPS && b->gives : 1;
}

void beacon_keys(Game *g, const Input *in)
{
    Beacons *const all = &g->beacons;
    if (in->back || in->bag || all->at >= all->n) {
        g->map_open = MAP_SHUT;
        return;
    }
    all->row = clampi(all->row + in->nav_y, 0, 4);
    all->side = clampi(all->side + in->nav_x, 0, 1);
    if (all->row == 2 || all->row == 4)
        all->side = 0;
    if (!in->ok)
        return;
    if (all->row < 4) {
        if (!can_pick(all, all->row, all->side))
            game_note(g, all->row == 3 && !all->gives ? "Choose one of the others first" : "Its pyramid needs more steps for that");
        else if (all->row < 3)
            all->gives = 1 + GIVES[all->row][all->side];
        else
            all->more = all->more == all->side + 1 ? MORE_NONE : all->side + 1;
        return;
    }
    Beacon *const b = &all->b[all->at];
    const int cost = cost_of(g), more = b->steps == BEACON_STEPS ? all->more : MORE_NONE;
    if (!all->gives) {
        game_note(g, "Choose what it gives first");
    } else if (b->gives == all->gives && b->more == more) {
        g->map_open = MAP_SHUT;                          /* (nothing new: nothing to pay) */
    } else if (!cost) {
        game_note(g, "It costs an iron, gold, crystal, amber or umbrite");
    } else {
        if (g->mode != MODE_CREATIVE)
            inv_take(g->inv, cost, 1);
        b->gives = (uint8_t)all->gives, b->more = (uint8_t)more;
        g->map_open = MAP_SHUT, all->give_ms = 0;
        game_note(g, "The beacon hums");
    }
}

uint32_t beacon_key(const Game *g)
{
    const Beacons *const b = &g->beacons;
    uint32_t h = 2166136261u;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    MIX(b->at), MIX(b->row), MIX(b->side), MIX(b->gives), MIX(b->more), MIX(cost_of(g));
    MIX(b->at < b->n ? b->b[b->at].steps : 9), MIX(g->note_ms > 0 && g->note ? (uint32_t)(uintptr_t)g->note : 0);
#undef MIX
    return h;
}

/* one thing to choose: its sign and name on a button */
static void choice(uint16_t *fb, int x, int y, int w, int fx, const char *s, int can, int on, int cur)
{
    ui_well(fb, x, y, w, 19, on ? RGB(96, 128, 196) : can ? UI_SLOT : RGB(168, 168, 168));
    if (fx >= 0 && can)
        brew_sign(fb, fx, x + 5, y + 5);
    if (can)
        ui_text(fb, s, x + 18, y + 6, UI_WHITE);
    else
        draw_text(fb, s, x + 18, y + 6, 1, RGB(128, 128, 128));
    if (cur) {
        for (int i = 0; i < w; i++)
            fb[(y - 1) * SCREEN_W + x + i] = fb[(y + 19) * SCREEN_W + x + i] = UI_WHITE;
        for (int i = -1; i < 20; i++)
            fb[(y + i) * SCREEN_W + x - 1] = fb[(y + i) * SCREEN_W + x + w] = UI_WHITE;
    }
}

void beacon_draw(const Game *g, uint16_t *fb)
{
    const Beacons *const b = &g->beacons;
    if (b->at >= b->n)
        return;
    const int steps = b->b[b->at].steps, x = 24, w = SCREEN_W - 48, y = 24;
    char s[64];
    ui_panel(fb, x, y, w, 174);
    ui_ink(fb, "Beacon", x + 8, y + 7);
    snprintf(s, sizeof s, "%d of 4 steps, reaches %d blocks", steps, beacon_reach(steps));
    ui_ink(fb, s, x + w - 8 - draw_text_width(s, 1), y + 7);
    static const char *const SHORT[3][2] = {{"Swiftness", "Quick Hands"}, {"Toughness", "High Leaps"}, {"Strength", 0}};
    for (int k = 0; k < 4; k++) {
        const int at = y + 22 + k * 25;
        snprintf(s, sizeof s, "Step %d", k + 1);
        ui_ink(fb, s, x + 8, at + 6);
        for (int q = 0; q < 2; q++) {
            if (k == 2 && q)
                continue;
            const int cur = b->row == k && b->side == q, can = can_pick(b, k, q);
            if (k < 3)
                choice(fb, x + 54 + q * 104, at, 100, GIVES[k][q], SHORT[k][q], can, can && b->gives == 1 + GIVES[k][q], cur);
            else
                choice(fb, x + 54 + q * 104, at, 100, q ? b->gives - 1 : FX_REGEN, q ? "Stronger" : "Mending", can, can && b->more == q + 1, cur);
        }
    }
    const Beacon *const own = &b->b[b->at];
    const int cost = cost_of(g), same = own->gives == b->gives && own->more == (steps == BEACON_STEPS ? b->more : 0);
    ui_ink(fb, !b->gives ? "Choose what it gives." : same ? "This is what it gives now." : cost ? "It costs one of these:" : "Costs 1 iron, gold, crystal,", x + 8, y + 128);
    if (b->gives && !same && cost)
        draw_item(fb, cost, x + 146, y + 123);
    else if (b->gives && !same)
        ui_ink(fb, "amber or umbrite.", x + 8, y + 138);
    ui_button(fb, x + w / 2 - 50, y + 149, 100, 18, b->gives && !same ? "Light it" : "Done", b->row == 4);
    if (g->note_ms > 0 && g->note)
        ui_centred(fb, g->note, SCREEN_W / 2, y + 180, UI_HINT);
    ui_centred(fb, "Arrows choose   Enter picks   Esc leaves", SCREEN_W / 2, SCREEN_H - 14, UI_GREY);
}
