#include "brew.h"
#include "game.h"
#include "gait.h"
#include "icons.h"
#include "save.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define THROW_SPEED 10                    /* blocks a second, and a little up */
#define THROW_PULL FIX(20)
#define THROW_MS 5000
#define SPLASH_NEAR FIX(4)
#define BLINKS_MS 10000                   /* an effect's picture blinks for so long before it ends */

/* ---- what they do ---- */

const char *const FX_NAMES[EFFECTS] = {"Swiftness", "Slowness", "Strength", "Weakness", "Regeneration", "Poison", "Fire Resistance", "Night Sight",
                                       "Water Breathing", "Leaping", "Slow Falling", "Invisibility", "Quick Hands", "Toughness", "Blight"};

static const struct { int8_t fx; int32_t ms[3]; uint8_t r, g, b; const char *does; } OF[BREWS] = {
    [BREW_WATER] = {-1, {0}, 62, 104, 214, "Brew it with ember wart"},
    [BREW_BITTER] = {-1, {0}, 132, 84, 104, "Does nothing yet: brew it on"},
    [BREW_HEALING] = {-1, {0}, 240, 44, 48, "Heals"},
    [BREW_HARMING] = {-1, {0}, 92, 18, 34, "Hurts"},
    [BREW_REGEN] = {FX_REGEN, {45000, 90000, 22000}, 222, 104, 184, "Heals bit by bit"},
    [BREW_POISON] = {FX_POISON, {45000, 90000, 22000}, 92, 158, 52, "Hurts bit by bit"},
    [BREW_SWIFT] = {FX_SWIFT, {180000, 480000, 90000}, 120, 190, 218, "You walk quicker"},
    [BREW_SLOW] = {FX_SLOW, {90000, 240000, 20000}, 96, 108, 138, "Slows down"},
    [BREW_STRENGTH] = {FX_STRENGTH, {180000, 480000, 90000}, 168, 46, 30, "You strike harder"},
    [BREW_WEAK] = {FX_WEAK, {90000, 240000, 0}, 88, 90, 84, "Weak blows"},
    [BREW_FIRE] = {FX_FIRE, {180000, 480000, 0}, 240, 158, 50, "Fire and lava can't hurt"},
    [BREW_NIGHT] = {FX_NIGHT, {180000, 480000, 0}, 40, 42, 168, "You see in the dark"},
    [BREW_GILLS] = {FX_GILLS, {180000, 480000, 0}, 38, 132, 158, "You breathe under water"},
    [BREW_LEAP] = {FX_LEAP, {180000, 480000, 90000}, 74, 222, 92, "You jump higher"},
    [BREW_FEATHER] = {FX_FEATHER, {90000, 240000, 0}, 222, 236, 230, "You fall softly"},
    [BREW_UNSEEN] = {FX_UNSEEN, {180000, 480000, 0}, 150, 154, 170, "Few see you"},
};

void fx_add(Effects *e, int fx, int level, int32_t ms)
{
    if (fx < 0 || ms <= 0 || level < fx_on(e, fx))
        return;
    if (level > fx_on(e, fx) || ms > e->ms[fx])
        e->ms[fx] = ms < FX_MOST_MS ? ms : FX_MOST_MS;
    e->level[fx] = (uint8_t)level;
}

void fx_clear(Effects *e) { memset(e, 0, sizeof *e); }

int brew_effect(int brew, int variant, int *level, int32_t *ms)
{
    *level = variant == BREW_STRONG ? 2 : 1, *ms = OF[brew].ms[variant];
    return *ms ? OF[brew].fx : -1;
}

int brew_at_once(int brew, int variant)
{
    const int strong = variant == BREW_STRONG;
    return brew == BREW_HEALING ? 4 << strong : brew == BREW_HARMING ? -(6 << strong) : 0;
}

uint16_t brew_colour(int brew) { return RGB(OF[brew].r, OF[brew].g, OF[brew].b); }

static void clock_text(char *out, int size, int32_t ms)
{
    const int s = (int)((ms + 999) / 1000);
    snprintf(out, (size_t)size, "%d:%02d", s / 60, s % 60);
}

void brew_tell(const Slot *s, char *out, int size)
{
    const int brew = item_brew(s->item), at_once = brew_at_once(brew, s->enchant);
    int level;
    int32_t ms;
    char at[12];
    brew_effect(brew, s->enchant, &level, &ms);
    clock_text(at, sizeof at, ms);
    if (at_once)
        snprintf(out, (size_t)size, "%s: %d hearts", OF[brew].does, abs(at_once) / 2);
    else if (ms)
        snprintf(out, (size_t)size, "%s%s, %s", OF[brew].does, level > 1 ? " (II)" : "", at);
    else
        snprintf(out, (size_t)size, "%s", OF[brew].does);
}

/* ---- the stands ---- */

int brewers_find(const Brewers *b, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    for (int i = 0; i < b->n; i++)
        if (b->all[i].x == x && b->all[i].z == z && b->all[i].y == y && b->all[i].realm == realm)
            return i;
    return -1;
}

int brewers_add(Brewers *b, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    if (b->n == b->cap) {
        const int cap = b->cap ? 2 * b->cap : 4;
        Brewer *all = realloc(b->all, (size_t)cap * sizeof *all);
        if (!all)
            return -1;
        b->all = all, b->cap = cap;
    }
    Brewer *o = &b->all[b->n];
    memset(o, 0, sizeof *o);
    o->x = x, o->z = z, o->y = (uint8_t)y, o->realm = (uint8_t)realm;
    return b->n++;
}

void brewers_drop(Brewers *b, int i)
{
    if (i >= 0 && i < b->n)
        b->all[i] = b->all[--b->n];
}

void brewers_free(Brewers *b)
{
    free(b->all);
    b->all = 0, b->n = b->cap = 0;
}

/* what goes into the bitter brew, and what comes of it */
static const struct { Item with; uint8_t makes; } BASE[] = {
    {I_GLINT_MELON, BREW_HEALING}, {I_TEAR, BREW_REGEN}, {I_SPIDER_EYE, BREW_POISON}, {I_SUGAR, BREW_SWIFT}, {I_EMBER_POWDER, BREW_STRENGTH},
    {I_MAGMA_CREAM, BREW_FIRE}, {I_GLOW_BERRIES, BREW_NIGHT}, {B_GLOWCAP, BREW_NIGHT}, {I_PUFFER, BREW_GILLS}, {I_FOOT, BREW_LEAP},
    {I_MEMBRANE, BREW_FEATHER}};
#define BASES ((int)(sizeof BASE / sizeof *BASE))
/* and what a fermented eye spoils */
static const uint8_t SPOILT[][2] = {{BREW_WATER, BREW_WEAK}, {BREW_HEALING, BREW_HARMING}, {BREW_POISON, BREW_HARMING}, {BREW_SWIFT, BREW_SLOW},
                                    {BREW_LEAP, BREW_SLOW}, {BREW_NIGHT, BREW_UNSEEN}};

int brew_makes(const Slot *bottle, int with, Slot *out)
{
    if (!bottle->count || !item_potion(bottle->item))
        return 0;
    int brew = item_brew(bottle->item), variant = bottle->enchant, splash = item_splash(bottle->item), found = 0;
    if (with == I_POWDER) {
        found = !splash, splash = 1;
    } else if (with == I_SPARK_DUST || with == I_GLOW_DUST) {
        const int to = with == I_SPARK_DUST ? BREW_LONG : BREW_STRONG;
        found = !variant && brew_can(brew, to), variant = to;
    } else if (with == I_FERMENTED) {
        for (unsigned k = 0; k < sizeof SPOILT / sizeof *SPOILT && !found; k++)
            if (SPOILT[k][0] == brew)
                brew = SPOILT[k][1], found = 1;
        variant = brew_can(brew, variant) ? variant : BREW_PLAIN;
    } else if (brew == BREW_WATER) {
        found = with == I_WART, brew = BREW_BITTER;
    } else if (brew == BREW_BITTER) {
        for (int k = 0; k < BASES && !found; k++)
            if (BASE[k].with == with)
                brew = BASE[k].makes, found = 1;
    }
    if (found)
        *out = (Slot){.item = (Item)((splash ? I_SPLASH : I_POTION) + brew), .count = 1, .enchant = (uint32_t)variant};
    return found;
}

int brew_goes_in(int item)
{
    if (item == I_WART || item == I_POWDER || item == I_SPARK_DUST || item == I_GLOW_DUST || item == I_FERMENTED)
        return 1;
    for (int k = 0; k < BASES; k++)
        if (BASE[k].with == item)
            return 1;
    return 0;
}

int brewer_takes(int slot, int item)
{
    return slot == BREW_IN ? brew_goes_in(item) : slot == BREW_FUEL ? item == I_EMBER_POWDER : item_potion(item);
}

/* does what lies in it make something of one of its bottles? */
static int brews(const Brewer *o)
{
    Slot to;
    for (int k = 0; k < BREW_BOTTLES && o->s[BREW_IN].count; k++)
        if (brew_makes(&o->s[k], o->s[BREW_IN].item, &to))
            return 1;
    return 0;
}

static void take_one(Slot *s)
{
    if (--s->count == 0)
        memset(s, 0, sizeof *s);
}

static void brew_on(Brewer *o, int dt)
{
    while (dt > 0) {
        if (!brews(o)) {
            o->ms = 0;
            return;
        }
        if (!o->ms) {
            if (!o->fuel) {
                if (!o->s[BREW_FUEL].count || o->s[BREW_FUEL].item != I_EMBER_POWDER)
                    return;
                take_one(&o->s[BREW_FUEL]), o->fuel = BREW_FUEL_FOR;
            }
            o->fuel--, o->ms = BREW_MS;
        }
        const int step = dt < o->ms ? dt : o->ms;
        o->ms -= step, dt -= step;
        if (!o->ms) {
            for (int k = 0; k < BREW_BOTTLES; k++) {
                Slot to;
                if (brew_makes(&o->s[k], o->s[BREW_IN].item, &to))
                    o->s[k] = to;
            }
            take_one(&o->s[BREW_IN]);
        }
    }
}

int brewers_update(Brewers *b, World *w, int dt)
{
    int changed = 0;
    for (int i = 0; i < b->n; i++) {
        Brewer *o = &b->all[i];
        if (o->ms || o->s[BREW_IN].count)
            brew_on(o, dt);
        int y = o->y, there = y;
        if (o->realm != w->realm && deep_twin(o->realm, o->y, &there) == w->realm)
            y = there;                  /* (it stands in the layers both have) */
        else if (o->realm != w->realm)
            continue;
        if (!world_loaded(w, o->x, o->z))
            continue;
        const Block is = world_get(w, o->x, y, o->z);
        const Block be = (Block)(S_BREWER + (o->s[0].count > 0) + 2 * (o->s[1].count > 0) + 4 * (o->s[2].count > 0));
        if (is != be && shape_brewer(is))
            world_edit(w, o->x, y, o->z, be), changed++;
    }
    return changed;
}

/* ---- at work ---- */

void brew_player(Game *g)
{
    static const int16_t PACE[3] = {0, 51, 102}, SLOW[3] = {0, -38, -154};       /* of 256 */
    Player *const p = &g->player;
    const Effects *const e = &g->fx;
    p->pace = PACE[fx_on(e, FX_SWIFT)] + SLOW[fx_on(e, FX_SLOW)];
    p->leap = fx_on(e, FX_LEAP), p->feather = fx_on(e, FX_FEATHER) > 0;
}

/* a point each time so much has gone by */
static int each(int *rest, int dt, int ms)
{
    const int n = (*rest += dt) / ms;
    *rest %= ms;
    return n;
}

static void effects(Game *g, int dt)
{
    Effects *const e = &g->fx;
    const int regen = fx_on(e, FX_REGEN), poison = fx_on(e, FX_POISON), blight = fx_on(e, FX_BLIGHT);
    for (int k = 0; k < EFFECTS; k++)
        if (e->ms[k] > 0 && (e->ms[k] -= dt) <= 0)
            e->ms[k] = 0, e->level[k] = 0;
    if (regen) {
        const int n = each(&e->regen_rest, dt, regen > 1 ? 1250 : 2500);
        g->health = g->mode != MODE_SURVIVAL || g->knocked_out ? g->health : g->health + n < HEALTH_MAX ? g->health + n : HEALTH_MAX;
    } else {
        e->regen_rest = 0;
    }
    if (poison) {                       /* never the last half heart */
        for (int n = each(&e->poison_rest, dt, poison > 1 ? 600 : 1250); n > 0 && g->health > 1; n--)
            game_hurt(g, 1, HURT_POISON);
    } else {
        e->poison_rest = 0;
    }
    if (blight) {                       /* as poison, but it stops at nothing */
        for (int n = each(&e->blight_rest, dt, 2000 >> (blight - 1)); n > 0 && g->mode == MODE_SURVIVAL && !g->knocked_out; n--)
            game_hurt(g, 1, HURT_BLIGHT);
    } else {
        e->blight_rest = 0;
    }
}

void brew_drink(Game *g, int brew, int variant)
{
    int level;
    int32_t ms;
    const int fx = brew_effect(brew, variant, &level, &ms), now = brew_at_once(brew, variant);
    if (fx >= 0)
        fx_add(&g->fx, fx, level, ms);
    if (now > 0 && g->mode == MODE_SURVIVAL)
        g->health = g->health + now < HEALTH_MAX ? g->health + now : HEALTH_MAX;
    else if (now < 0)
        game_hurt(g, -now, HURT_MAGIC);
    if (brew == BREW_WATER)
        g->burn_ms = 0;
}

void brew_lob(Game *g, const Slot *s, fix x, fix y, fix z, fix vx, fix vy, fix vz)
{
    Flask *f = &g->flasks.f[0];
    for (int k = 1; k < FLASKS; k++)              /* a free one, or the oldest */
        if (g->flasks.f[k].ms < f->ms)
            f = &g->flasks.f[k];
    *f = (Flask){.x = x, .y = y, .z = z, .vx = vx, .vy = vy, .vz = vz, .ms = THROW_MS, .brew = (uint8_t)item_brew(s->item), .variant = (uint8_t)s->enchant};
}

void brew_throw(Game *g, const Slot *s)
{
    const Camera c = game_camera(g);
    fix fx, fy, fz;
    camera_forward(&c, &fx, &fy, &fz);
    brew_lob(g, s, c.x, c.y - FIX_ONE / 8, c.z, fx * THROW_SPEED, fy * THROW_SPEED + FIX(3), fz * THROW_SPEED);
    game_use_one(g);
    hand_do(&g->hand, HAND_PUT);
}

/* an effect's colour: its potion's, or its own */
static const uint8_t *tint(int fx)
{
    static const uint8_t OWN[EFFECTS - EFFECTS_12][3] = {{214, 190, 74}, {140, 72, 62}, {62, 54, 60}};
    if (fx >= EFFECTS_12)
        return OWN[fx - EFFECTS_12];
    int b = 0;
    while (b < BREWS - 1 && OF[b].fx != fx)
        b++;
    return &OF[b].r;
}

/* The colour of an effect you are under, the n-th by turns; -1: none. */
int brew_shown(const Effects *e, int n)
{
    int on = 0, k = 0;
    for (int i = 0; i < EFFECTS; i++)
        on += e->ms[i] > 0;
    if (!on)
        return -1;
    for (n %= on; k < EFFECTS && (e->ms[k] <= 0 || n-- > 0);)
        k++;
    const uint8_t *const c = tint(k);
    return RGB(c[0], c[1], c[2]);
}

/* How much of it reaches a body whose middle is (dx, dy, dz) off: 256 all, 0 none. */
static int reaches(fix dx, fix dy, fix dz)
{
    if (dx > SPLASH_NEAR || dx < -SPLASH_NEAR || dy > SPLASH_NEAR || dy < -SPLASH_NEAR || dz > SPLASH_NEAR || dz < -SPLASH_NEAR)
        return 0;
    const fix d = fsqrt(fmul(dx, dx) + fmul(dy, dy) + fmul(dz, dz));
    return d < FIX_ONE ? 256 : d < SPLASH_NEAR ? (SPLASH_NEAR - d) / (SPLASH_NEAR / 256) : 0;
}

void brew_splash(Game *g, int brew, int variant, fix x, fix y, fix z)
{
    const Player *const p = &g->player;
    int level;
    int32_t ms;
    const int fx = brew_effect(brew, variant, &level, &ms), now = brew_at_once(brew, variant);
    chips_puff(&g->chips, x, y + FIX_ONE / 4, z, FIX_ONE, OF[brew].r, OF[brew].g, OF[brew].b, 14);
    chips_puff(&g->chips, x, y, z, FIX_ONE / 4, 200, 220, 230, 4);
    motes_add(&g->motes, M_SWIRL, x, y + FIX_ONE / 2, z, FIX(1), 160, brew_colour(brew), 18);
    int much = reaches(p->x - x, p->y + P_HEIGHT / 2 - y, p->z - z);
    if (much && !g->knocked_out) {
        if (fx >= 0)
            fx_add(&g->fx, fx, level, ms / 256 * much);
        if (now > 0 && g->mode == MODE_SURVIVAL)
            g->health = g->health + now * much / 256 < HEALTH_MAX ? g->health + now * much / 256 : HEALTH_MAX;
        else if (now < 0)
            game_hurt(g, -now * much / 256, HURT_MAGIC);
        if (brew == BREW_WATER)
            g->burn_ms = 0;
    }
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *const f = &g->foes.f[i];
        if (!f->alive || f->dying_ms || !(much = reaches(f->x - x, f->y + FIX_ONE - y, f->z - z)))
            continue;
        const int undead = foe_undead(f->kind), heal = (undead ? -now : now) * much / 256;
        if (heal > 0)
            f->hp = f->hp + heal < foe_health(f) ? f->hp + heal : foe_health(f);
        else if (heal < 0 || (brew == BREW_WATER && (f->kind == F_CINDER || f->kind == F_WRAITH)))
            game_strike_foe(g, i, heal ? -heal : 1, x, z);
        else if (fx >= 0)
            foes_ail(&g->foes, i, fx, level, ms / 256 * much);
    }
    for (int i = 0; i < ANIMALS_MAX && now < 0; i++) {
        const Animal *const a = &g->animals.a[i];
        if (a->alive && !a->dying_ms && a->realm == g->world.realm && (much = reaches(a->x - x, a->y + FIX_ONE / 2 - y, a->z - z)) > 40)
            game_strike_animal(g, i, -now * much / 256, x, z);
    }
}

static void in_the_air(Game *g, int dt)
{
    const World *const w = &g->world;
    for (int k = 0; k < FLASKS; k++) {
        Flask *const q = &g->flasks.f[k];
        if (!q->ms)
            continue;
        q->ms = q->ms > dt ? q->ms - dt : 0;
        for (int left = dt < 100 ? dt : 100; left > 0 && q->ms > 0; left -= 20) {
            const fix s = FIX_FRAC(left < 20 ? left : 20, 1000);
            q->vy -= fmul(THROW_PULL, s);
            const fix dx = fmul(q->vx, s), dy = fmul(q->vy, s), dz = fmul(q->vz, s);
            fix near = FIX_ONE;
            if (!world_loaded(w, FLOOR(q->x + dx), FLOOR(q->z + dz)) || q->y + dy < 0) {
                q->ms = 0;
            } else if (world_in_solid(w, q->x + dx, q->y + dy, q->z + dz) || foes_pick(&g->foes, q->x, q->y, q->z, dx, dy, dz, near, &near) >= 0 ||
                       animals_pick(&g->animals, q->x, q->y, q->z, dx, dy, dz, near, &near) >= 0) {
                q->ms = 0;
                brew_splash(g, q->brew, q->variant, q->x, q->y, q->z);
            } else {
                q->x += dx, q->y += dy, q->z += dz;
            }
        }
    }
}

void brew_update(Game *g, int dt)
{
    if (g->brewers.n)
        g->stir += (unsigned)brewers_update(&g->brewers, &g->world, dt);
    effects(g, dt);
    in_the_air(g, dt);
}

int brew_sprites(const Game *g, RSprite *out)
{
    int n = 0;
    for (int k = 0; k < FLASKS; k++) {
        const Flask *const f = &g->flasks.f[k];
        if (f->ms > 0)
            out[n++] = (RSprite){.x = f->x, .y = f->y, .z = f->z, .size = FIX_FRAC(36, 100), .px = item_icon(I_SPLASH + f->brew)};
    }
    return n;
}

/* ---- their pictures on the screen ---- */

/* 9 x 9: # its colour, + lighter, - darker */
static const char *const GLYPH[EFFECTS] = {
    [FX_SWIFT] = "...##...." "...##...." "-..##...." "...##...." "--.##++.." "...#####." "-.-######" ".--------" ".........",
    [FX_SLOW] = "..##..##." "..##..##." "..##..##." "..##..##." "..###.###" "..###.###" "---------" ".-..-..-." "--.--.--.",
    [FX_STRENGTH] = ".......++" "......++#" ".....++#." "-...++#.." ".-.++#..." "..-+#...." "..#-....." ".#..-...." "#........",
    [FX_WEAK] = "........." "-......+." ".-....+#." "..-..+#.." "........." "..+#....." ".+#..-..." ".#....-.." "#......-.",
    [FX_REGEN] = ".##...##." "#++#.###-" "#+##+###-" "####+###-" "##+++++#-" ".###+##-." "..##+#-.." "...##-..." "....-....",
    [FX_POISON] = "..#####.." ".#+++++#." "#++-+-++#" "#++-+-++#" "#+++++++#" ".#++-++#." "..#+++#.." "..#+#+#.." "..-----..",
    [FX_FIRE] = "....#...." "...##...." "..###..#." ".###+#.##" ".##++###-" "###+++##-" "##+++++#-" ".##+++#-." "..####-..",
    [FX_NIGHT] = "........." "..#####.." ".#+++++#." "#++---++#" "#+--+--+#" "#++---++#" ".#+++++#." "..#####.." ".........",
    [FX_GILLS] = "....#...." "...##...." "..###...." ".#####..#" "#+-####+#" "########." ".#####..#" "..###...." "...#.....",
    [FX_LEAP] = "....+...." "...+++..." "..+++++.." ".+++++++." "...###..." "...###..." "........." "...---..." "...---...",
    [FX_FEATHER] = "......+++" "....++++#" "...++-+#." "..++-++#." ".++-+##.." ".+-++#..." ".-+##...." ".-#......" "-........",
    [FX_UNSEEN] = "...#.#..." "..#...#.." "........." ".#.+.+.#." "........." ".#.....#." "........." ".#..#..#." "..#...#..",
    [FX_HASTE] = ".#####..." "#++++++#." "....-#++#" "....-#.+#" "...-#..+#" "..-#...+." ".-#......" "-#......." "#........",
    [FX_TOUGH] = "##..+..##" "#+#####+#" "#++++++-#" "#++#+#+-#" "#++++++-#" ".#++++-#." ".#+++--#." "..#+--#.." "...###...",
    [FX_BLIGHT] = ".#######." "#+++++++#" "#+-++-++#" "#+-++-++#" "#+++++++#" ".#+-+-+#." "..#####.." "..#-#-#.." "...#.#...",
};

/* (it goes and comes in its last seconds) */
static int shown(const Effects *e, int k) { return e->ms[k] > 0 && (e->ms[k] > BLINKS_MS || e->ms[k] / 400 % 3); }

static int top_of(const Game *g) { return (int)map_hud_key(g) > 0 ? 42 : 3; }         /* under the compass */

void brew_sign(uint16_t *fb, int k, int x, int y)
{
    const uint8_t *const of = tint(k);
    const int r = of[0] + 24, gr = of[1] + 24, b = of[2] + 24;
    const uint16_t c[3] = {RGB(r > 255 ? 255 : r, gr > 255 ? 255 : gr, b > 255 ? 255 : b), RGB((r + 255) / 2, (gr + 255) / 2, (b + 255) / 2), RGB(r / 2, gr / 2, b / 2)};
    for (int i = 0; i < 81; i++)
        if (GLYPH[k][i] != '.')
            fb[(y + i / 9) * SCREEN_W + x + i % 9] = c[GLYPH[k][i] == '+' ? 1 : GLYPH[k][i] == '-' ? 2 : 0];
}

void brew_hud(const Game *g, uint16_t *fb)
{
    int y = top_of(g);
    for (int k = 0; k < EFFECTS; k++) {
        if (g->fx.ms[k] <= 0)
            continue;
        if (shown(&g->fx, k)) {
            char at[12];
            clock_text(at, sizeof at, g->fx.ms[k]);
            const int wide = draw_text_width(at, 1), x = SCREEN_W - 16;
            draw_dim(fb, x - wide - 5, y - 1, wide + 5 + 14, 13), draw_dim(fb, x - wide - 5, y - 1, wide + 5 + 14, 13);
            brew_sign(fb, k, x + 2, y + 1);
            ui_text(fb, at, x - wide - 2, y + 2, UI_WHITE);
            if (g->fx.level[k] > 1)       /* a stronger one: two strokes */
                draw_fill(fb, x + 9, y + 8, 1, 3, UI_WHITE), draw_fill(fb, x + 11, y + 8, 1, 3, UI_WHITE);
        }
        y += 14;
    }
}

uint32_t brew_hud_key(const Game *g)
{
    uint32_t h = 2166136261u;
    for (int k = 0; k < EFFECTS; k++)
        if (g->fx.ms[k] > 0)
            h = (h ^ (uint32_t)((g->fx.ms[k] + 999) / 1000 * 128 + k * 8 + g->fx.level[k] * 2 + shown(&g->fx, k))) * 16777619u;
    return h;
}
