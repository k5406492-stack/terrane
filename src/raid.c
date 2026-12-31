#include "raid.h"
#include "bag.h"
#include "daytime.h"
#include "draw.h"
#include "gait.h"
#include "game.h"
#include "worldgen.h"
#include <stdio.h>
#include <string.h>

#define MINUTE 60000
#define FIRST_WAIT 7000                  /* until the first wave, and each after it */
#define NEXT_WAIT 12000
#define END_SHOWN 9000
#define AWAY_MS (75 * 1000)              /* gone for so long: lost */
#define AWAY FIX(84)
#define STUCK_MS 11000                   /* no step on for so long: it comes in anew */
#define DOOR_MS 14000                    /* so long before a door, and it gives */

static const uint8_t KIND[RAID_ARMS] = {F_RAIDER, F_AXER, F_CALLER, F_RAM};
static const uint8_t WAVE[7][RAID_ARMS] = {{3, 1, 0, 0}, {3, 2, 0, 0}, {3, 2, 0, 1}, {4, 3, 1, 0}, {4, 3, 1, 1}, {4, 4, 2, 0}, {4, 4, 2, 2}};

static fix absf_(fix a) { return a < 0 ? -a : a; }
static fix off_by(fix ax, fix az, fix bx, fix bz) { const fix x = absf_(ax - bx), z = absf_(az - bz); return x > z ? x + z / 2 : z + x / 2; }

void raid_reset(Raid *r)
{
    memset(r, 0, sizeof *r);
    r->patrol_ms = 9 * MINUTE;
}

/* the highest thing to stand on in a column */
static int top_at(const World *w, int x, int z)
{
    int y = WORLD_H - 1;
    while (y > 0 && !block_solid(world_get(w, x, y, z)) && !block_liquid(world_get(w, x, y, z)))
        y--;
    return y;
}

static int health_of(int arm)
{
    const Foe f = {.kind = KIND[arm]};
    return foe_health(&f);
}

/* the band's own, still standing */
static int here(const Game *g, int arm)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        n += g->raid.mine[i] && (arm < 0 || g->raid.mine[i] == 1 + arm);
    return n;
}

static int left_of(const Raid *r)
{
    int n = 0;
    for (int k = 0; k < RAID_ARMS; k++)
        n += r->left[k];
    return n;
}

/* ---- empty houses ---- */

static Bare *bare_at(Raid *r, int32_t vx, int32_t vz, int make)
{
    Bare *at = 0;
    for (int i = 0; i < RAID_BARE; i++)
        if (r->bare[i].ms && r->bare[i].vx == vx && r->bare[i].vz == vz)
            return &r->bare[i];
    if (!make)
        return 0;
    for (int i = 0; i < RAID_BARE; i++)              /* the one that ends first makes room */
        if (!at || r->bare[i].ms < at->ms)
            at = &r->bare[i];
    *at = (Bare){vx, vz, 0, (int32_t)DAY_MS};
    return at;
}

static uint32_t houses_of(const Village *v)
{
    uint32_t all = 0;
    int x, z;
    for (int i = 0; i < VILLAGE_PLOTS; i++)
        if (village_indoors(v, i, &x, &z))
            all |= 1u << i;
    return all;
}

/* One house less: *plot, or any (-1). 1: that was the last. */
static int empty_house(Game *g, const Village *v, int plot)
{
    Raid *const r = &g->raid;
    Bare *const b = bare_at(r, r->vx, r->vz, 1);
    const uint32_t all = houses_of(v);
    for (int k = 0; plot < 0 && k < VILLAGE_PLOTS; k++) {
        const int i = (int)((game_rnd(g) + (uint32_t)k) % VILLAGE_PLOTS);
        if ((all & ~b->plots) >> i & 1)
            plot = i;
    }
    if (plot >= 0)
        b->plots |= 1u << plot;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *a = &g->animals.a[i];
        if (a->alive && a->kind == A_FOLK && !a->dying_ms && a->home == plot && a->vx == r->vx && a->vz == r->vz)
            a->dying_ms = ANIMAL_DYING_MS;
    }
    if (plot >= 0)
        folk_gone(g, r->vx, r->vz, plot);
    return !(all & ~b->plots);
}

/* ---- the raiders ---- */

static int bring(Game *g, int kind, fix x, fix z, int spread)
{
    const World *w = &g->world;
    for (int k = 0; k < 8; k++) {
        const int bx = FLOOR(x) + (int)(game_rnd(g) % (uint32_t)(2 * spread + 1)) - spread, bz = FLOOR(z) + (int)(game_rnd(g) % (uint32_t)(2 * spread + 1)) - spread;
        if (!world_loaded(w, bx, bz) || off_by(FIX(bx), FIX(bz), g->player.x, g->player.z) < FIX(9))
            continue;
        const int top = top_at(w, bx, bz), i = foes_band(&g->foes, w, kind, bx, bz, top + 2 < WORLD_H - 3 ? top + 2 : WORLD_H - 3, top - 6, &g->chips);
        if (i >= 0)
            return i;
    }
    return -1;
}

/* where the wave comes in: before the end of one of its streets, on a side that is there (loaded), and not on top of you */
static void pick_side(Game *g, const Village *v)
{
    Raid *const r = &g->raid;
    int x, z;
    village_middle(v, &x, &z);
    const int first = (int)(game_rnd(g) >> 7 & 3);
    r->gx = FIX(x), r->gz = FIX(z);
    for (int out = 28; out >= 14; out -= 7)
        for (int k = 0; k < 4; k++) {
            const int a = (first + k) * DEG(90);
            const fix gx = FIX(x) + fsin(a) * out, gz = FIX(z) + fcos(a) * out;
            if (world_loaded(&g->world, FLOOR(gx), FLOOR(gz)) && off_by(gx, gz, g->player.x, g->player.z) > FIX(12) && !block_liquid(world_get(&g->world, FLOOR(gx), top_at(&g->world, FLOOR(gx), FLOOR(gz)), FLOOR(gz)))) {
                r->gx = gx, r->gz = gz;
                return;
            }
        }
}

static void come(Game *g)
{
    Raid *const r = &g->raid;
    int out = here(g, -1), room = 0;
    for (int i = 0; i < FOES_MAX; i++)
        room += !g->foes.f[i].alive;
    for (int k = 0; k < RAID_ARMS; k++)
        for (int n = here(g, k); n < r->left[k] && out < RAID_MOST && room > (r->left[RAID_SPELLS] ? 2 : 0); n++) {
            const int i = bring(g, KIND[k], r->gx, r->gz, 2);
            if (i < 0)
                return;
            r->mine[i] = (uint8_t)(1 + k), r->door_ms[i] = r->still_ms[i] = 0;
            g->foes.f[i].captain = k == RAID_BOWS && n == 0 && r->wave == 1;
            out++, room--;
        }
}

/* Where each of them makes for while it sees nobody: folk out of doors near it, else a house where some live. */
static void goals(Game *g, const Village *v, int dt)
{
    Raid *const r = &g->raid;
    const Bare *b = bare_at(r, r->vx, r->vz, 0);
    const uint32_t live = houses_of(v) & ~(b ? b->plots : 0);
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *f = &g->foes.f[i];
        if (!r->mine[i] || !f->alive || f->dying_ms)
            continue;
        const int before = r->door_ms[i];
        if (f->seen || off_by(f->x, f->z, r->sx[i], r->sz[i]) > FIX(2))
            r->still_ms[i] = 0, r->sx[i] = f->x, r->sz[i] = f->z;
        else if ((r->still_ms[i] += dt) > STUCK_MS && off_by(f->x, f->z, g->player.x, g->player.z) > FIX(7)) {
            f->alive = 0, r->mine[i] = 0;
            continue;
        }
        for (int k = 0; k < ANIMALS_MAX; k++) {     /* the guard beside it takes blows too */
            static const uint8_t BLOW[RAID_ARMS] = {2, 5, 3, 9};
            Animal *a = &g->animals.a[k];
            if (!a->alive || a->kind != A_GUARD || a->dying_ms || off_by(a->x, a->z, f->x, f->z) > FIX_FRAC(5, 2) || absf_(a->y - f->y) > FIX(3))
                continue;
            a->hit_ms = 260, a->hp -= BLOW[r->mine[i] - 1];
            if (a->hp <= 0) {
                a->dying_ms = ANIMAL_DYING_MS;
                game_note(g, "The village's guard has fallen");
            }
        }
        fix best = FIX(12), tx = 0, tz = 0;
        Animal *who = 0;
        for (int k = 0; k < ANIMALS_MAX; k++) {
            Animal *a = &g->animals.a[k];
            const fix d = off_by(a->x, a->z, f->x, f->z);
            if (a->alive && a->kind == A_FOLK && !a->dying_ms && d < best && absf_(a->y - f->y) < FIX(3) && top_at(&g->world, FLOOR(a->x), FLOOR(a->z)) < FLOOR(a->y) + 2)
                best = d, who = a, tx = a->x, tz = a->z;
        }
        if (who) {
            r->door_ms[i] = 0;
            if (best < FIX_FRAC(17, 10) && f->mood == M_ROAM && !r->bite_ms) {        /* they strike it down in three blows */
                r->bite_ms = 900;
                who->hit_ms = 260, who->hp -= 7;
                animals_scare(&g->animals, (int)(who - g->animals.a), f->x, f->z);
                if (who->hp <= 0 && empty_house(g, v, who->home))
                    r->on = RAID_LOST;
            }
        } else {
            int plot = -1, x = 0, z = 0, dx, dz;
            fix near = FIX(200);
            for (int k = 0; k < VILLAGE_PLOTS; k++)
                if (live >> k & 1 && village_door(v, k, &dx, &dz)) {
                    const fix d = off_by(FIX(dx), FIX(dz), f->x, f->z) + FIX((k * 7 + i * 5) % 12);    /* (not all to one) */
                    if (d < near)
                        near = d, plot = k, x = dx, z = dz;
                }
            if (plot < 0)
                continue;
            tx = FIX(x) + FIX_ONE / 2, tz = FIX(z) + FIX_ONE / 2;
            if (off_by(tx, tz, f->x, f->z) < FIX(3) && f->mood == M_ROAM) {
                if ((r->door_ms[i] += dt) >= DOOR_MS) {
                    r->door_ms[i] = 0;
                    motes_dust(&g->motes, B_PLANKS, tx, f->y + FIX_ONE, tz, 200, 12);
                    game_note(g, "They have broken into a house");
                    if (empty_house(g, v, plot))
                        r->on = RAID_LOST;
                }
            } else {
                int nx, nz;
                village_walk(v, FLOOR(f->x), FLOOR(f->z), x, z, &nx, &nz);
                tx = FIX(nx) + FIX_ONE / 2, tz = FIX(nz) + FIX_ONE / 2;
            }
        }
        f->goes = 1, f->gx = tx, f->gz = tz;
        if (r->door_ms[i] == before)
            r->door_ms[i] = 0;
        else
            r->still_ms[i] = 0;
    }
}

/* those that fell are off the list; one that is gone some other way comes again */
static void count(Game *g)
{
    Raid *const r = &g->raid;
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *f = &g->foes.f[i];
        if (!r->mine[i])
            continue;
        const int arm = r->mine[i] - 1;
        if (f->alive && f->kind == KIND[arm] && f->band && !f->dying_ms)
            continue;
        if (f->alive && f->kind == KIND[arm] && f->dying_ms) {
            r->left[arm] -= r->left[arm] > 0;
            r->fx = f->x, r->fy = f->y, r->fz = f->z;
        }
        r->mine[i] = 0;
    }
}

/* ---- from one wave to the next ---- */

static void wave(Game *g)
{
    Raid *const r = &g->raid;
    r->wave++, r->on = RAID_ON, r->whole = 0, r->look_ms = 0;
    for (int k = 0; k < RAID_ARMS; k++)
        r->left[k] = WAVE[r->wave - 1][k], r->whole += r->left[k] * health_of(k);
    game_note(g, r->wave == 1 ? "Raiders! Stand by the village" : r->wave == r->waves ? "The last wave" : "They come again");
}

static void begin(Game *g, const Village *v)
{
    Raid *const r = &g->raid;
    static char note[48];
    r->omen_ms = 0, r->vx = v->x0 >> VILLAGE_LOG, r->vz = v->z0 >> VILLAGE_LOG;
    r->on = RAID_WAIT, r->wave = 0, r->waves = (uint8_t)(g->difficulty <= EASY ? 3 : g->difficulty == HARD ? 7 : 5);
    r->wait_ms = FIRST_WAIT, r->away_ms = 0, r->look_ms = 0;
    memset(r->left, 0, sizeof r->left), memset(r->mine, 0, sizeof r->mine), memset(r->door_ms, 0, sizeof r->door_ms);
    pick_side(g, v);
    snprintf(note, sizeof note, "The bell of %s rings: a raid!", village_name(v));
    game_note(g, note), g->note_ms = 4000;
}

/* The bands go: what is left of them is no longer the raid's. */
static void over(Game *g, int won)
{
    Raid *const r = &g->raid;
    r->on = won ? RAID_WON : RAID_LOST, r->wait_ms = END_SHOWN, r->away_ms = 0, r->show_ms = 0;
    for (int i = 0; i < FOES_MAX; i++)
        if (r->mine[i])
            g->foes.f[i].goes = 0, r->mine[i] = 0;
    memset(r->left, 0, sizeof r->left);
    g->changes++;
    if (won) {
        r->hero_ms = 3 * (int32_t)DAY_MS, r->gift_ms = 3000;
        Bare *const b = bare_at(r, r->vx, r->vz, 0);
        if (b)
            b->ms = (int32_t)DAY_MS;
        game_note(g, "The village stands! They won't forget it");
        deed_do(g, DEED_RAID);
    } else {
        Bare *const b = bare_at(r, r->vx, r->vz, 1);
        b->plots = 0xFFFF, b->ms = 3 * (int32_t)DAY_MS;
        for (int i = 0; i < ANIMALS_MAX; i++)
            if (g->animals.a[i].alive && g->animals.a[i].kind == A_FOLK && g->animals.a[i].vx == r->vx && g->animals.a[i].vz == r->vz)
                g->animals.a[i].alive = 0;
        game_note(g, "The village is lost. Its folk have fled");
    }
    g->note_ms = 4000;
}

/* ---- thanks ---- */

static void fireworks(Game *g, const Village *v)
{
    static const uint8_t RGBS[6][3] = {{255, 84, 64}, {255, 204, 72}, {120, 232, 110}, {96, 170, 255}, {214, 120, 255}, {250, 250, 250}};
    const uint8_t *const c = RGBS[game_rnd(g) % 6];
    int x, z;
    village_middle(v, &x, &z);
    const int a = g->player.yaw + (int)(game_rnd(g) % DEG(70)) - DEG(35), far = 9 + (int)(game_rnd(g) % 6);
    const fix fx = g->player.x + fsin(a) * far, fz = g->player.z + fcos(a) * far, fy = g->player.y + FIX(6 + (int)(game_rnd(g) % 4));
    chips_puff(&g->chips, fx, fy, fz, FIX_ONE / 5, c[0], c[1], c[2], 9);
    motes_add(&g->motes, M_SPARK, fx, fy, fz, FIX_ONE / 5, 900, RGB(c[0], c[1], c[2]), 16);
}

static void gift(Game *g)
{
    static const struct { Item item; uint8_t n; } GIFT[] = {{I_BREAD, 3}, {I_AMBER, 2}, {I_ARROW, 8}, {I_PIE, 1}, {I_IRON, 2}, {I_GOLD, 1}, {I_BOOK, 1}, {I_APPLE, 3}, {I_AMBER, 1}, {I_CARROT, 4}};
    for (int k = 0; k < ANIMALS_MAX; k++) {
        const Animal *a = &g->animals.a[k];
        if (!a->alive || a->kind != A_FOLK || a->dying_ms || off_by(a->x, a->z, g->player.x, g->player.z) > FIX(9) || absf_(a->y - g->player.y) > FIX(3))
            continue;
        const int i = (int)(game_rnd(g) % (sizeof GIFT / sizeof *GIFT));
        const Slot s = bag_new(GIFT[i].item, GIFT[i].n);
        drops_toss(&g->drops, &s, a->x, a->y + FIX_FRAC(13, 10), a->z, (g->player.x - a->x) * 3 / 4, 0, (g->player.z - a->z) * 3 / 4);
        motes_add(&g->motes, M_HEART, a->x, a->y + FIX(2), a->z, FIX_ONE / 3, 10, 0, 3);
        return;
    }
}

int raid_price(const Game *g, int want)
{
    const int less = want - (want * 3 + 9) / 10;
    return g->raid.hero_ms > 0 ? less > 1 ? less : 1 : want;
}

/* ---- out in the land ---- */

/* a band of four at (x, z), one of them its captain */
static int band(Game *g, fix x, fix z, int spread)
{
    int n = 0;
    for (int k = 0; k < 4; k++) {
        const int i = bring(g, k == 3 ? F_AXER : F_RAIDER, x, z, spread);
        if (i >= 0)
            g->foes.f[i].captain = !n++;
    }
    return n;
}

static void roads(Game *g, int dt)
{
    Raid *const r = &g->raid;
    const World *w = &g->world;
    const fix px = g->player.x, pz = g->player.z;
    int bands = 0;
    for (int i = 0; i < FOES_MAX; i++)
        bands += g->foes.f[i].alive && g->foes.f[i].band == 1;
    r->post_ms -= r->post_ms > 0 ? dt : 0;
    r->patrol_ms -= r->patrol_ms > 0 ? dt : 0;
    if ((r->look_ms -= dt) > 0 || bands || g->in_village)
        return;
    r->look_ms = 4000;
    /* the outpost near you has its people */
    for (int k = 0; k < 9 && r->post_ms <= 0; k++) {
        int kind, x, y, z;
        if (!worldgen_site(w->seed, (FLOOR(px) >> 6) + k % 3 - 1, (FLOOR(pz) >> 6) + k / 3 - 1, &kind, &x, &y, &z) || kind != SITE_OUTPOST)
            continue;
        const fix d = off_by(FIX(x + 4), FIX(z + 4), px, pz);
        if (d > FIX(42) || d < FIX(16) || !band(g, FIX(x + 4), FIX(z + 4), 8))
            continue;
        r->post_ms = 12 * MINUTE;
        for (int i = 0; i < FOES_MAX; i++)
            if (g->foes.f[i].alive && g->foes.f[i].band == 1)             /* they keep about it */
                g->foes.f[i].goes = 0;
        return;
    }
    if (r->patrol_ms > 0 || g->days < 3 || world_underground(w, FLOOR(px), FLOOR(g->player.y) + 1, FLOOR(pz)))
        return;
    const int a = (int)(game_rnd(g) & ANGLE_MASK);
    const fix x = px + fsin(a) * 34, z = pz + fcos(a) * 34;
    if (village_at(w->seed, FLOOR(x), FLOOR(z)))
        return;
    r->patrol_ms = MINUTE;                                   /* (water there: again in a while) */
    if (band(g, x, z, 3) < 2)
        return;
    r->patrol_ms = (9 + (int)(game_rnd(g) % 5)) * MINUTE;
    const int to = a + DEG(180) + (int)(game_rnd(g) % DEG(50)) - DEG(25);       /* past you, and on */
    for (int i = 0; i < FOES_MAX; i++)
        if (g->foes.f[i].alive && g->foes.f[i].band == 1)
            g->foes.f[i].goes = 1, g->foes.f[i].gx = x + fsin(to) * 90, g->foes.f[i].gz = z + fcos(to) * 90;
}

/* A captain that falls: whose village pays for it? (The first of a raid itself counts for nothing.) */
static void captains(Game *g)
{
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *f = &g->foes.f[i];
        if (!f->alive || !f->captain || !f->dying_ms)
            continue;
        f->captain = 0;
        if (g->raid.mine[i] || f->hp > 0)
            continue;
        g->raid.omen_ms = (int32_t)DAY_MS;
        game_note(g, "Their captain fell. The next village will pay"), g->note_ms = 4500;
        motes_add(&g->motes, M_SWIRL, g->player.x, g->player.y + FIX_ONE, g->player.z, FIX_FRAC(7, 10), 30, FX_WEAK, 12);
    }
}

void raid_bell(Game *g)
{
    Raid *const r = &g->raid;
    static const char *const WAY[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    static char note[48];
    fix best = FIX(200);
    int at = -1;
    r->alarm_ms = 25000;
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *f = &g->foes.f[i];
        const fix d = off_by(f->x, f->z, g->player.x, g->player.z);
        if (f->alive && f->band && !f->dying_ms && d < best)
            best = d, at = i;
    }
    if (at < 0) {
        game_note(g, "The bell rings. The folk go in");
        return;
    }
    snprintf(note, sizeof note, "Raiders to the %s, %d blocks", WAY[((heading(g->foes.f[at].x - g->player.x, g->foes.f[at].z - g->player.z) + DEG(22)) & ANGLE_MASK) / DEG(45) & 7], FLOOR(best));
    game_note(g, note), g->note_ms = 3000;
}

int raid_bar(const Game *g, const char **says, int *full)
{
    static char name[32];
    const Raid *r = &g->raid;
    if (!r->on || g->world.realm != REALM_SURFACE)
        return 0;
    *says = name;
    if (r->on == RAID_WON || r->on == RAID_LOST) {
        snprintf(name, sizeof name, r->on == RAID_WON ? "Raid: victory" : "Raid: defeat"), *full = r->on == RAID_WON ? 256 : 0;
        return 1;
    }
    snprintf(name, sizeof name, "Raid: wave %d of %d", r->wave + (r->on == RAID_WAIT), r->waves);
    if (r->on == RAID_WAIT) {
        const int of = r->wave ? NEXT_WAIT : FIRST_WAIT;
        *full = 256 * (of - (r->wait_ms > 0 ? r->wait_ms : 0)) / of;
        return 1;
    }
    int hp = 0;
    for (int k = 0; k < RAID_ARMS; k++)
        hp += (r->left[k] > here(g, k) ? r->left[k] - here(g, k) : 0) * health_of(k);
    for (int i = 0; i < FOES_MAX; i++)
        hp += r->mine[i] && g->foes.f[i].hp > 0 ? g->foes.f[i].hp : 0;
    *full = r->whole ? 256 * hp / r->whole : 0;
    *full = *full > 256 ? 256 : *full;
    return 1;
}

void raid_update(Game *g, int dt)
{
    Raid *const r = &g->raid;
    const int up = g->world.realm == REALM_SURFACE && !g->world.hand_built;
    r->bite_ms = r->bite_ms > dt ? r->bite_ms - dt : 0;
    r->alarm_ms = r->alarm_ms > dt ? r->alarm_ms - dt : 0;
    r->omen_ms = r->omen_ms > dt ? r->omen_ms - dt : 0;
    r->hero_ms = r->hero_ms > dt ? r->hero_ms - dt : 0;
    for (int i = 0; i < RAID_BARE; i++) {
        Bare *b = &r->bare[i];
        b->ms = b->ms > dt ? b->ms - dt : 0;
        g->animals.bare[i].vx = b->vx, g->animals.bare[i].vz = b->vz, g->animals.bare[i].plots = b->ms ? b->plots : 0;
    }
    captains(g);
    const int fights = g->mode == MODE_SURVIVAL && g->difficulty && !g->clock_off;
    g->foes.calm = r->on == RAID_WAIT || r->on == RAID_ON;
    g->animals.alarm = g->foes.calm || r->alarm_ms;
    if (!fights) {
        if (r->on)
            r->on = RAID_NONE, memset(r->mine, 0, sizeof r->mine);
        return;
    }
    if (!up) {
        if (g->foes.calm && (r->away_ms += dt) > AWAY_MS)
            count(g), over(g, 0);
        return;
    }
    if (!r->on) {
        roads(g, dt);
        const Village *v = r->omen_ms && g->in_village ? village_at(g->world.seed, FLOOR(g->player.x), FLOOR(g->player.z)) : 0;
        if (v) {
            const Bare *b = bare_at(r, v->x0 >> VILLAGE_LOG, v->z0 >> VILLAGE_LOG, 0);
            if (houses_of(v) & ~(b ? b->plots : 0))
                begin(g, v);
        } else if (r->hero_ms && g->in_village && (r->gift_ms -= dt) <= 0) {
            r->gift_ms = 50000, gift(g);
        }
        return;
    }
    const Village *const v = village_in_area(g->world.seed, r->vx, r->vz);
    if (!v) {
        r->on = RAID_NONE;
        return;
    }
    if (r->on == RAID_WON || r->on == RAID_LOST) {
        if (r->on == RAID_WON && (r->show_ms -= dt) <= 0)
            r->show_ms = 700, fireworks(g, v);
        if (r->on == RAID_WON && (r->gift_ms -= dt) <= 0)
            r->gift_ms = 2500, gift(g);
        if ((r->wait_ms -= dt) <= 0)
            r->on = RAID_NONE, r->wait_ms = 0;
        return;
    }
    int mx, mz;
    village_middle(v, &mx, &mz);
    r->away_ms = off_by(FIX(mx), FIX(mz), g->player.x, g->player.z) > AWAY || g->knocked_out ? r->away_ms + dt : 0;
    if (r->away_ms > AWAY_MS) {
        over(g, 0);
        return;
    }
    if (r->on == RAID_WAIT) {
        if ((r->wait_ms -= dt) <= 0)
            wave(g);
        return;
    }
    count(g);
    if (!left_of(r)) {
        if (r->wave >= r->waves)
            over(g, 1);
        else
            r->on = RAID_WAIT, r->wait_ms = NEXT_WAIT, pick_side(g, v), g->changes++;
        return;
    }
    r->look_ms += dt;
    if ((r->goal_ms += dt) >= 500) {
        come(g);
        goals(g, v, r->goal_ms);
        r->goal_ms = 0;
        if (r->look_ms > 20000)
            r->look_ms = 0, pick_side(g, v);       /* (those yet to come, by another street) */
        if (r->on == RAID_LOST)
            over(g, 0);
    }
}

/* ---- saved ---- */

static void put(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
static uint32_t get(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

void raid_write(const Raid *r, uint8_t *to)
{
    const int32_t v[9] = {r->omen_ms, r->hero_ms, r->patrol_ms, r->post_ms, r->wait_ms, r->away_ms, r->whole, r->vx, r->vz};
    for (int i = 0; i < 9; i++)          /* (what counts down ends a frame's length below nothing) */
        put(to + 4 * i, (uint32_t)(i < 7 && v[i] < 0 ? 0 : v[i]));
    to[36] = r->on, to[37] = r->wave, to[38] = r->waves, to[39] = 0;
    memcpy(to + 40, r->left, RAID_ARMS);
    for (int i = 0; i < RAID_BARE; i++) {
        uint8_t *const p = to + 44 + 16 * i;
        put(p, (uint32_t)r->bare[i].vx), put(p + 4, (uint32_t)r->bare[i].vz), put(p + 8, r->bare[i].plots), put(p + 12, (uint32_t)r->bare[i].ms);
    }
}

int raid_read(Raid *r, const uint8_t *from)
{
    int32_t v[9];
    Raid n = {0};
    for (int i = 0; i < 9; i++)
        v[i] = (int32_t)get(from + 4 * i);
    for (int i = 0; i < 7; i++)
        if (v[i] < -1000 || v[i] > 4 * (int32_t)DAY_MS)
            return -1;
    if (from[36] > RAID_LOST || from[38] > 7 || from[37] > from[38] || from[39] || (from[36] && !from[38]) || (from[36] == RAID_WAIT && from[37] == from[38]))
        return -1;
    n.omen_ms = v[0], n.hero_ms = v[1], n.patrol_ms = v[2], n.post_ms = v[3], n.wait_ms = v[4], n.away_ms = v[5], n.whole = v[6], n.vx = v[7], n.vz = v[8];
    n.on = from[36], n.wave = from[37], n.waves = from[38];
    for (int k = 0; k < RAID_ARMS; k++)
        if ((n.left[k] = from[40 + k]) > 8)
            return -1;
    for (int i = 0; i < RAID_BARE; i++) {
        const uint8_t *const p = from + 44 + 16 * i;
        n.bare[i] = (Bare){(int32_t)get(p), (int32_t)get(p + 4), get(p + 8), (int32_t)get(p + 12)};
        if (n.bare[i].ms < 0 || n.bare[i].ms > 4 * (int32_t)DAY_MS || n.bare[i].plots > 0xFFFF)
            return -1;
    }
    if (r)
        *r = n;
    return 0;
}
