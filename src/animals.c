#include "animals.h"
#include "skins.h"
#include "items.h"
#include "village.h"
#include "gait.h"

#define SPAWN_EVERY_MS 1500
#define WALK_SPEED FIX_FRAC(9, 10)        /* blocks a second */
#define FLEE_SPEED FIX_FRAC(32, 10)
#define FLEE_MS 3000
#define HEART_MS 2500
#define FOLK_ASTRAY INT16_MIN
#define GREET_MS 20000                    /* folk stop for you no more often */
#define TUCK_MS 700                       /* a shellback struck: this long in its shell */

/* what a standing animal does now and then; between them it is quite still, so a picture
 * standing still can stay on the screen (still.h) */
enum { ACT_NONE, ACT_ASIDE, ACT_WATCH, ACT_EARS, ACT_SNIFF, ACT_TAIL };

/* how each kind moves: turning (angle steps a second), getting up a step (blocks a second) */
static const struct { int turn; fix climb; } MOVES[A_KINDS] = {
    {DEG(330), FIX(5)}, {DEG(110), FIX_FRAC(22, 10)}, {DEG(260), FIX(4)},
    {DEG(240), FIX(4)}, {DEG(150), FIX(3)}, {DEG(180), FIX(3)}, {DEG(160), FIX(3)}, {DEG(300), FIX(4)},
    {DEG(300), FIX(5)}, {DEG(320), FIX(6)}, {DEG(220), FIX(6)}, {DEG(120), FIX(3)}, {DEG(500), FIX(3)}, {DEG(150), FIX(3)}};

/* how high legs that swing hang from, how tall each stands and its half width, in 1/16 */
static const uint8_t HIP[A_KINDS] = {0, 0, 0, 6, 12, 6, 12, 5, 6, 5, 8, 7, 0, 13},
                     TALL[A_KINDS] = {19, 9, 9, 32, 25, 16, 22, 15, 15, 13, 27, 18, 13, 40},
                     HALF[A_KINDS] = {6, 9, 6, 6, 8, 7, 7, 5, 5, 4, 7, 6, 5, 10};

static uint32_t rnd(Animals *z)
{
    uint32_t x = z->rng ? z->rng : 0x9E3779B9u;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return z->rng = x;
}

static int rnd_in(Animals *z, int lo, int hi) { return lo + (int)(rnd(z) % (uint32_t)(hi - lo + 1)); }

void animals_leave(Animals *z, uint32_t seed)
{
    for (int i = 0; i < ANIMALS_MAX; i++)
        z->a[i].alive = z->a[i].alive && z->a[i].kept && !z->a[i].dying_ms;
    z->rng = seed * 2654435761u + 1, z->spawn_ms = 0;
}

void animals_reset(Animals *z, uint32_t seed)
{
    z->realm = 0, z->born = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        z->a[i].alive = 0;
    z->spawn_ms = 0;
    z->rng = seed * 2654435761u + 1;
    z->fed_total = 0;
}

int animals_count(const Animals *z)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += z->a[i].alive;
    return n;
}

int animals_kept(const Animals *z)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += z->a[i].alive && z->a[i].kept;
    return n;
}

int animal_food(int kind)
{
    return kind == A_WOLF ? I_BONES : kind == A_CAT ? I_CHICKEN : kind == A_SHELLBACK ? B_REEDS : kind == A_GLOWMITE ? B_GLOWCAP : B_BERRY_BUSH;
}

int animal_likes(int kind, int item)
{
    switch (kind) {
    case A_SHELLBACK: return item == B_REEDS;
    case A_GLOWMITE: return item == B_GLOWCAP;
    case A_COW: case A_SHEEP: if (item == B_WHEAT) return 1; break;
    case A_CHICKEN: if (item == I_SEEDS) return 1; break;
    case A_GOAT: if (item == B_WHEAT) return 1; break;
    case A_WOLF: return item == I_BONES || (item >= I_BEEF && item <= I_COOKED_CHICKEN);
    case A_CAT: return item == I_CHICKEN || item == I_MUTTON;
    case A_SQUID: case A_BAT: case A_GUARD: return 0;
    case A_FOLK: if (item == I_BREAD) return 1; break;
    default: break;
    }
    return item == B_BERRY_BUSH || item == I_BERRIES;
}

static int wild_count(const Animals *z)
{
    return animals_count(z) - animals_kept(z);
}

/* health when whole */
static int health_of(int kind)
{
    static const uint8_t HP[A_KINDS] = {4, 14, 8, 20, 10, 10, 8, 4, 8, 10, 10, 10, 6, 100};
    return HP[kind];
}

const char *animal_name(int kind)
{
    static const char *const NAME[A_KINDS] = {"TUMBLER", "SHELLBACK", "GLOWMITE", "HEARTHLING",
                                              "COW", "PIG", "SHEEP", "CHICKEN",
                                              "WOLF", "CAT", "GOAT", "SQUID", "BAT", "IRON GUARD"};
    return NAME[kind];
}

/* Feet height to stand at in column (x, z), looking from y_hi down to y_lo: solid ground
 * under two open, dry blocks. -1 if none. */
static int stand_at(const World *w, int x, int z, int y_hi, int y_lo)
{
    if (!world_loaded(w, x, z))
        return -1;
    for (int y = y_hi; y >= y_lo && y > 0; y--) {
        const uint8_t b = world_get(w, x, y, z);
        if (block_solid(b) || block_liquid(b))
            continue;
        const uint8_t under = world_get(w, x, y - 1, z);
        if (under == S_FENCE)
            return -1;                  /* nobody climbs a fence */
        if (block_solid(under) && !block_solid(world_get(w, x, y + 1, z)))
            return y;
    }
    return -1;
}

static int kind_for_ground(const World *w, uint8_t ground)
{
    if (w->realm == REALM_EMBER)
        return -1;
    if (w->realm == REALM_HOLLOW)
        return ground == B_GLOW_MOSS || ground == B_CINDER ? A_GLOWMITE : -1;
    switch (ground) {
    case B_GRASS: case B_DRY_GRASS: return A_TUMBLER;
    case B_SAND: case B_MUD: case B_PEAT: return A_SHELLBACK;
    case B_STONE: case B_SCREE: case B_CHALK: return A_GOAT;
    case B_SNOW: case B_PACKED_SNOW: return A_WOLF;
    default: return -1;
    }
}

/* the height of its feet in cell y: lower on a slab or a bed */
static fix feet(const World *w, int x, int y, int z)
{
    const uint8_t b = world_get(w, x, y - 1, z);
    return FIX(y) - (shape_bed(b) ? FIX_FRAC(7, 16) : shape_slab(b) && b < S_SLAB + MATS ? FIX_ONE / 2 : 0);
}

int animals_put(Animals *z, int kind, fix x, fix y, fix z_, int yaw)
{
    for (int i = 0; i < ANIMALS_MAX; i++)
        if (!z->a[i].alive) {
            Animal *a = &z->a[i];
            a->x = x, a->y = y, a->z = z_, a->yaw = yaw & ANGLE_MASK;
            a->kind = (uint8_t)kind, a->alive = 1;
            a->want = a->yaw;
            a->walk_ms = -1000;
            a->fed_ms = a->flee_ms = a->heart_ms = a->dodge_ms = 0;
            a->speed = a->rise = a->gait = a->hop_v = a->hop_h = a->tuck = 0;
            a->stride = a->hop_ms = a->hop_len = a->hop_rest = a->joy = a->head = 0;
            a->act = a->act_ms = a->act_len = a->act_side = 0;
            a->look = a->going = a->spot = a->home = 0, a->nx = a->nz = a->greet_ms = 0;
            a->vx = a->vz = FOLK_ASTRAY;
            a->sits = 0, a->chase_ms = a->bite_ms = 0, a->cx = a->cz = 0;
            a->kept = 0, a->realm = z->realm, a->hp = health_of(kind);
            a->hit_ms = a->dying_ms = a->baby_ms = a->love_ms = a->shorn_ms = a->wait_ms = 0;
            return i;
        }
    return -1;
}

int animals_put_folk(Animals *z, const World *w, int vx, int vz, int plot)
{
    const Village *v = village_in_area(w->seed, vx, vz);
    int x, zz, dx, dz;
    if (!v || !village_indoors(v, plot, &x, &zz) || !village_door(v, plot, &dx, &dz) ||
        stand_at(w, x, zz, v->y + 1, v->y + 1) < 0)
        return -1;
    const int i = animals_put(z, A_FOLK, FIX(x) + FIX_ONE / 2, FIX(v->y + 1), FIX(zz) + FIX_ONE / 2,
                              heading(FIX(dx - x), FIX(dz - zz)));
    if (i >= 0) {
        z->a[i].vx = (int16_t)vx, z->a[i].vz = (int16_t)vz, z->a[i].home = (uint8_t)plot;
        int job = 0, ax, az;                        /* each house its own work */
        if (v->kind[plot] == PLOT_LIBRARY)
            job = JOB_LIBRARIAN;
        else
            for (int k = 0; k < plot; k++)
                job += v->kind[k] != PLOT_LIBRARY && village_indoors(v, k, &ax, &az);
        if (v->kind[plot] != PLOT_LIBRARY && job >= JOB_LIBRARIAN)
            job++;
        z->a[i].look = (uint8_t)(job % FOLK_JOBS | village_style(v) << 3);
    }
    return i;
}

/* A village near you: its folk come out of the houses, not too near, up to FOLK_MOST of
 * them. 1 if there is a village (then few animals besides). */
static int folk_spawn(Animals *z, const World *w, fix px, fix pz, int player_yaw)
{
    if (w->realm != REALM_SURFACE || w->hand_built)
        return 0;
    const int ax = FLOOR(px) >> VILLAGE_LOG, az = FLOOR(pz) >> VILLAGE_LOG;
    const Village *v = 0;
    int vx = 0, vz = 0, folk = 0, spare = -1, guards = 0, cats = 0;
    fix behind = 0;
    for (int k = 0; k < 9 && !v; k++) {
        vx = ax + (k + 1) % 3 - 1, vz = az + (k / 3 + 1) % 3 - 1;      /* the area you are in first */
        v = village_in_area(w->seed, vx, vz);
    }
    if (!v)
        return 0;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *a = &z->a[i];
        folk += a->alive && a->kind == A_FOLK, guards += a->alive && a->kind == A_GUARD, cats += a->alive && a->kind == A_CAT && !a->kept;
        const fix back = -fmul((a->x - px) / 16, fsin(player_yaw)) - fmul((a->z - pz) / 16, fcos(player_yaw));
        if (a->alive && a->kind != A_FOLK && a->kind != A_GUARD && a->kind != A_CAT && !a->kept && back > behind)
            behind = back, spare = i;
    }
    if (folk >= FOLK_MOST || (folk && !guards)) {
        /* the village's guard, and a cat: before a door, not in front of your eyes */
        int dx, dz;
        const int kind = !guards ? A_GUARD : A_CAT;
        if ((guards && cats) || wild_count(z) >= WILD_MOST || !village_door(v, (int)(rnd(z) % VILLAGE_PLOTS), &dx, &dz))
            return 1;
        const fix x = FIX(dx) + FIX_ONE / 2, zz = FIX(dz) + FIX_ONE / 2, far = size_of(x - px) > size_of(zz - pz) ? size_of(x - px) : size_of(zz - pz);
        const int y = stand_at(w, dx, dz, v->y + 2, v->y);
        if (y < 0 || far < FIX(8) || far > FIX(44) || size_of(turn_to(player_yaw, heading(x - px, zz - pz))) < DEG(50))
            return 1;
        const int i = animals_put(z, kind, x, FIX(y), zz, (int)(rnd(z) & ANGLE_MASK));
        if (i >= 0)
            z->a[i].vx = (int16_t)vx, z->a[i].vz = (int16_t)vz;
        return 1;
    }
    const int plot = (int)(rnd(z) % VILLAGE_PLOTS);
    int x, zz;
    if (!village_indoors(v, plot, &x, &zz))
        return 1;
    const int dx = size_of(x - FLOOR(px)), dz = size_of(zz - FLOOR(pz)), d = dx > dz ? dx : dz;
    if (d < 8 || d > 44)
        return 1;
    if (wild_count(z) >= WILD_MOST && spare >= 0 && behind > FIX(1))
        z->a[spare].alive = 0;                      /* room for them: one out of sight goes */
    animals_put_folk(z, w, vx, vz, plot);
    return 1;
}

/* ---- squid and bats: they swim and fly about ---- */

static int its_place(const Animal *a, const World *w, fix x, fix y, fix z)
{
    const int bx = FLOOR(x), bz = FLOOR(z);
    const uint8_t lo = world_get(w, bx, FLOOR(y), bz), hi = world_get(w, bx, FLOOR(y + FIX_FRAC(a->kind == A_BAT ? 12 : 16, 16)), bz);
    return world_loaded(w, bx, bz) && y > FIX(1) &&
           (a->kind == A_BAT ? !block_solid(lo) && !block_solid(hi) && !block_liquid(lo) : lo == B_WATER && hi == B_WATER);
}

static void drift_about(Animals *z, Animal *a, const World *w, int dt)
{
    const int bat = a->kind == A_BAT, flee = a->flee_ms > 0;
    const fix t = FIX_FRAC(dt, 1000);
    a->walk_ms -= dt;
    if (a->walk_ms <= 0) {
        a->walk_ms = bat ? rnd_in(z, 250, 900) : rnd_in(z, 900, 2600);
        a->want = (a->yaw + rnd_in(z, -DEG(110), DEG(110))) & ANGLE_MASK;
        a->hop_v = FIX_FRAC(rnd_in(z, -10, 10), bat ? 8 : 24);          /* up or down, blocks a second */
    }
    const int off = turn_to(a->yaw, a->want);
    if (off)
        a->yaw = (a->want - ease_to(off, 0, MOVES[a->kind].turn, dt)) & ANGLE_MASK;
    a->speed = toward(a->speed, FIX_FRAC(bat ? 34 : flee ? 26 : 8, 10), 6 * t);
    const fix nx = a->x + fmul(fsin(a->yaw), fmul(a->speed, t)), nz = a->z + fmul(fcos(a->yaw), fmul(a->speed, t));
    if (its_place(a, w, nx, a->y, nz))
        a->x = nx, a->z = nz;
    else
        a->want = (a->yaw + rnd_in(z, DEG(90), DEG(200))) & ANGLE_MASK, a->walk_ms = 700, a->speed = 0;
    const fix ny = a->y + fmul(a->hop_v, t);
    if (its_place(a, w, a->x, ny, a->z))
        a->y = ny;
    else
        a->hop_v = -a->hop_v / 2;
    a->gait = FIX_ONE, a->stride = (a->stride + dt * (bat ? 11 : 2)) & ANGLE_MASK, a->rise = 0;
}

/* A squid in deep water near you, or a bat in the dark of a cave. */
static void try_depths(Animals *z, const World *w, fix px, fix py, fix pz)
{
    const int cave = world_underground(w, FLOOR(px), FLOOR(py) + 1, FLOOR(pz)), kind = cave ? A_BAT : A_SQUID;
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += z->a[i].alive && z->a[i].kind == kind;
    if (n >= 2 || w->realm != REALM_SURFACE || w->hand_built)
        return;
    const int ang = rnd_in(z, 0, ANGLE_STEPS - 1), d = rnd_in(z, cave ? 7 : 12, cave ? 16 : 30);
    const Animal like = {.kind = (uint8_t)kind};
    const fix x = FIX(FLOOR(px + fsin(ang) * d)) + FIX_ONE / 2, zz = FIX(FLOOR(pz + fcos(ang) * d)) + FIX_ONE / 2;
    for (int y = FLOOR(py) + 3; y > FLOOR(py) - 9 && y > 2; y--)
        if (its_place(&like, w, x, FIX(y), zz) && its_place(&like, w, x, FIX(y + 1), zz) &&
            world_underground(w, FLOOR(x), y + 1, FLOOR(zz)) == cave) {
            animals_put(z, kind, x, FIX(y), zz, ang);
            return;
        }
}

/* One try at bringing an animal in: somewhere behind or beside you, 14-36 blocks off. */
static void try_spawn(Animals *z, const World *w, fix px, fix py, fix pz, int player_yaw)
{
    const int ang = player_yaw + DEG(90) + rnd_in(z, 0, DEG(180));
    const int d = rnd_in(z, 14, 36);
    const int x = FLOOR(px + fsin(ang) * d), zz = FLOOR(pz + fcos(ang) * d);
    const int y = stand_at(w, x, zz, FLOOR(py) + 10, FLOOR(py) - 12);
    if (y < 0)
        return;
    int kind = kind_for_ground(w, world_get(w, x, y - 1, zz));
    if (kind < 0 || (kind == A_GOAT && y < SEA_LEVEL + 8) || (kind == A_WOLF && rnd(z) % 3u) ||
        (w->realm == REALM_SURFACE && world_underground(w, x, y + 1, zz)))
        return;
    if (kind == A_TUMBLER) {            /* the grasslands' animals, as they come */
        static const uint8_t HERD[] = {A_COW, A_PIG, A_SHEEP, A_CHICKEN, A_COW, A_SHEEP, A_TUMBLER, A_COW, A_PIG, A_SHEEP, A_CHICKEN, A_WOLF};
        kind = HERD[rnd(z) % sizeof HERD];
    }
    /* shellbacks keep near water: some within 6 blocks */
    if (kind == A_SHELLBACK) {
        int wet = 0;
        for (int dx = -6; dx <= 6 && !wet; dx += 3)
            for (int dz = -6; dz <= 6 && !wet; dz += 3)
                wet = world_get(w, x + dx, y - 1, zz + dz) == B_WATER ||
                      world_get(w, x + dx, y - 2, zz + dz) == B_WATER;
        if (!wet)
            return;
    }
    animals_put(z, kind, FIX(x) + FIX_ONE / 2, FIX(y), FIX(zz) + FIX_ONE / 2,
                (int)(rnd(z) & ANGLE_MASK));
}

/* would (nx, nz) bring it closer to another animal it is already touching, or to you? */
static int crowded(const Animals *z, const Animal *a, fix nx, fix nz, fix px, fix pz)
{
    for (int i = -1; i < ANIMALS_MAX; i++) {
        const Animal *o = i < 0 ? 0 : &z->a[i];
        if (o && (o == a || !o->alive || o->realm != a->realm || o->dying_ms))
            continue;
        const fix ox = o ? o->x : px, oz = o ? o->z : pz;
        const fix gx = size_of(nx - ox), gz = size_of(nz - oz);
        const fix room = FIX_FRAC(HALF[a->kind] + (o ? HALF[o->kind] : 5) + 1, 16);
        if (gx > room || gz > room)
            continue;
        const fix wx = size_of(a->x - ox), wz = size_of(a->z - oz);
        if ((gx > gz ? gx : gz) < (wx > wz ? wx : wz))
            return 1;
    }
    return 0;
}

/* `move` blocks the way it faces; 1 if something is in the way */
static int go(Animals *z, Animal *a, const World *w, fix move, fix px, fix pz)
{
    const fix nx = a->x + fmul(fsin(a->yaw), move), nz = a->z + fmul(fcos(a->yaw), move);
    const int fy = FLOOR(a->y + FIX_ONE / 2);
    const int y = stand_at(w, FLOOR(nx), FLOOR(nz), fy + 1, fy - 2);
    if (y < 0 || crowded(z, a, nx, nz, px, pz) ||
        (a->kind != A_FOLK && block_door(world_get(w, FLOOR(nx), y, FLOOR(nz)))))
        return 1;                       /* a wall, a drop, water, a door or someone */
    const fix to = feet(w, FLOOR(nx), y, FLOOR(nz));
    a->x = nx, a->z = nz;
    a->rise = clampi(a->rise + a->y - to, -FIX(2), FIX(2));
    a->y = to;
    return 0;
}

/* standing about: now and then a look round, a flick of the ears, a sniff */
static void idle(Animals *z, Animal *a, int by_you, int dt)
{
    if (a->act) {
        a->act_ms += dt;
        if (a->act_ms >= a->act_len)
            a->act = ACT_NONE;
        return;
    }
    if ((int)(rnd(z) % 2200u) >= dt)
        return;
    static const short LEN[] = {0, 1300, 2600, 420, 1000, 560};
    const int r = rnd_in(z, 0, 9);
    a->act = by_you && r < 5 ? ACT_WATCH : r < 3 ? ACT_ASIDE : r < 6 ? ACT_EARS : r < 8 ? ACT_SNIFF : ACT_TAIL;
    a->act_ms = 0, a->act_len = LEN[a->act];
    a->act_side = rnd(z) & 1 ? 1 : -1;
}

/* a way for one of the folk to its house: to its door by the streets, then in */
static void way_home(const Village *v, Animal *a)
{
    const int x = FLOOR(a->x), z = FLOOR(a->z);
    int dx, dz, hx, hz;
    if (!village_door(v, a->home, &dx, &dz) || !village_indoors(v, a->home, &hx, &hz))
        return;
    if (village_plot_no(v, x, z) == a->home || (x == dx && z == dz))
        a->nx = hx, a->nz = hz;
    else
        village_walk(v, x, z, dx, dz, &a->nx, &a->nz);
}

#define HOME VILLAGE_SPOTS

/* Folk going about their village: from spot to spot by its streets, and a while at each; at
 * night they go home and stay in.
 * 1 walking, 0 standing, -1 astray (no village: they wander as animals do). */
static int go_about(Animals *z, Animal *a, const World *w, fix px, fix pz, int near, int dt)
{
    const Village *v = a->vx == FOLK_ASTRAY ? 0 : village_in_area(w->seed, a->vx, a->vz);
    int x, zz, lx, lz;
    if (!v)
        return -1;
    a->greet_ms -= a->greet_ms > 0 ? dt : 0;
    const int in = z->night && a->kind == A_FOLK;           /* (the guard stays out) */
    if (in && a->walk_ms > 0 && a->spot != HOME)      /* night fell on the way somewhere */
        a->spot = HOME, a->going = 0, a->walk_ms = 60000;
    if (near && a->greet_ms <= 0 && a->walk_ms > 0) {       /* it is you: a look, then on */
        a->greet_ms = GREET_MS, a->walk_ms = -3000;
        a->act = ACT_WATCH, a->act_ms = 0, a->act_len = 2600;
    }
    if (a->walk_ms <= 0) {
        a->walk_ms += dt;
        if (a->walk_ms < 0) {
            if (near && a->greet_ms > GREET_MS - 3000) {
                const int to = heading(px - a->x, pz - a->z);
                if (size_of(turn_to(a->yaw, to)) > DEG(40))
                    a->want = to;
            }
            return 0;
        }
        a->walk_ms = 30000, a->going = 0;                   /* (never longer for one errand) */
        a->spot = (uint8_t)(in ? HOME : rnd(z) % VILLAGE_SPOTS);
    }
    a->walk_ms -= dt;
    if (a->dodge_ms) {                                      /* round something, then look again */
        a->going = 0;
        return 1;
    }
    if (a->spot != HOME)
        village_spot(v, a->spot, &x, &zz, &lx, &lz);
    else if (!village_indoors(v, a->home, &x, &zz) || !village_door(v, a->home, &lx, &lz))
        return -1;
    if (a->going && size_of(a->x - FIX(a->nx) - FIX_ONE / 2) < FIX_ONE / 3 &&
        size_of(a->z - FIX(a->nz) - FIX_ONE / 2) < FIX_ONE / 3) {
        a->going = 0;
        if (a->nx == x && a->nz == zz) {                    /* there: a while looking at it */
            a->walk_ms = -rnd_in(z, 4000, 11000);
            a->want = heading(FIX(lx - x), FIX(lz - zz));
            return 0;
        }
    }
    if (!a->going && a->spot == HOME)
        way_home(v, a), a->going = 1;
    else if (!a->going)
        village_walk(v, FLOOR(a->x), FLOOR(a->z), x, zz, &a->nx, &a->nz), a->going = 1;
    a->want = heading(FIX(a->nx) + FIX_ONE / 2 - a->x, FIX(a->nz) + FIX_ONE / 2 - a->z);
    return 1;
}

/* one of its kind that wants young too, near by */
static Animal *mate_of(Animals *z, const Animal *a)
{
    for (int i = 0; i < ANIMALS_MAX && a->love_ms > 0; i++) {
        Animal *o = &z->a[i];
        if (o != a && o->alive && o->kind == a->kind && o->love_ms > 0 && o->realm == a->realm && !o->dying_ms &&
            size_of(o->x - a->x) < FIX(8) && size_of(o->z - a->z) < FIX(8) && size_of(o->y - a->y) < FIX(3))
            return o;
    }
    return 0;
}

static void step(Animals *z, Animal *a, const World *w, fix px, fix pz, int dt)
{
    const fix t = FIX_FRAC(dt, 1000);
    const fix dx = size_of(a->x - px), dz = size_of(a->z - pz);
    const int near = dx <= FIX(3) && dz <= FIX(3), flee = a->flee_ms > 0;
    const int hidden = a->kind == A_SHELLBACK && a->flee_ms > FLEE_MS - TUCK_MS;
    const Animal *const mate = mate_of(z, a);
    fix fast = 0;                       /* the speed it would like */
    int turn = MOVES[a->kind].turn;
    a->dodge_ms = a->dodge_ms > dt ? a->dodge_ms - dt : 0;
    const int pet = a->kept && (a->kind == A_WOLF || a->kind == A_CAT);
    const int chase = a->chase_ms > 0 && !a->sits;
    const int about = (a->kind == A_FOLK || a->kind == A_GUARD) && !flee && !chase ? go_about(z, a, w, px, pz, near, dt) : -1;
    if (about >= 0) {
        fast = about ? WALK_SPEED * 5 / 4 : 0;
    } else if (chase) {
        a->going = 0, a->act = 0;
        if (!a->dodge_ms)
            a->want = heading(a->cx - a->x, a->cz - a->z);
        fast = size_of(a->cx - a->x) < FIX(1) && size_of(a->cz - a->z) < FIX(1) ? 0 : a->kind == A_GUARD ? FIX_FRAC(28, 10) : FIX(4), turn *= 2;
    } else if (pet && a->sits) {
        fast = 0;
    } else if (flee) {
        a->going = 0;
        if (!a->dodge_ms)
            a->want = heading(a->x - px, a->z - pz);
        fast = hidden ? 0 : FLEE_SPEED, turn = hidden ? 0 : turn * 3;
    } else if (mate) {
        if (!a->dodge_ms)
            a->want = heading(mate->x - a->x, mate->z - a->z);
        fast = WALK_SPEED * 3 / 2;
    } else if ((a->fed_ms > 0 || pet) && !near && a->kind != A_FOLK) {
        if (!a->dodge_ms)
            a->want = heading(px - a->x, pz - a->z);
        fast = dx > FIX(5) || dz > FIX(5) ? FLEE_SPEED : WALK_SPEED * 2;   /* catches up */
    } else {
        if (a->walk_ms > 0) {
            a->walk_ms -= dt;
            if (a->walk_ms <= 0)
                a->walk_ms = -rnd_in(z, 1000, 4000);
        } else {
            a->walk_ms += dt;
            if (a->walk_ms >= 0) {
                a->walk_ms = rnd_in(z, 1000, 3500);
                a->want = (a->yaw + rnd_in(z, -DEG(100), DEG(100))) & ANGLE_MASK;
            }
        }
        if (a->walk_ms > 0)
            fast = a->kind == A_SHELLBACK ? WALK_SPEED / 2 : WALK_SPEED;
        if (a->fed_ms > 0 && a->kind != A_FOLK) {   /* near you: stands and looks at you */
            const int to = heading(px - a->x, pz - a->z);
            fast = 0;
            if (size_of(turn_to(a->yaw, to)) > DEG(40))
                a->want = to;
        }
    }
    if (a->joy)
        fast = 0;

    /* turning: not all at once, and slower on when not yet facing the way it goes */
    const int before = a->yaw, off = turn_to(a->yaw, a->want);
    if (off && turn)
        a->yaw = (a->want - ease_to(off, 0, turn, dt)) & ANGLE_MASK;
    const int left = size_of(turn_to(a->yaw, a->want)), turned = size_of(turn_to(before, a->yaw));
    if (left > DEG(60))
        fast = 0;
    else if (left > DEG(25))
        fast /= 2;
    a->speed = toward(a->speed, fast, flee ? 16 * t : 5 * t);

    int stuck = 0;
    fix moved = 0;
    if (a->kind == A_TUMBLER) {
        /* it hops: on its way only in the air, then a moment on the ground */
        if (!a->hop_ms && (a->speed || a->joy || left > DEG(20))) {
            const int joy = !fast && a->joy;
            a->hop_len = flee ? 230 : joy ? 260 : 300;
            a->hop_rest = flee ? 20 : joy ? 90 : 110;
            a->hop_h = joy ? FIX_FRAC(6, 16) : !fast ? FIX_FRAC(3, 32)
                     : flee ? FIX_FRAC(7, 16) : FIX_FRAC(5, 16);
            a->hop_v = fast ? a->speed / a->hop_len * (a->hop_len + a->hop_rest) : 0;
            a->joy -= joy;
            a->hop_ms = 1;
        } else if (a->hop_ms) {
            const int in_air = a->hop_len - a->hop_ms;
            if (in_air > 0) {
                moved = a->hop_v / 1000 * (in_air < dt ? in_air : dt);
                if (moved && go(z, a, w, moved, px, pz))
                    stuck = 1, a->hop_v = 0;
            }
            a->hop_ms += dt;
            if (a->hop_ms >= a->hop_len + a->hop_rest)
                a->hop_ms = 0;
        }
    } else {
        moved = a->rise < -FIX_ONE / 3 ? 0 : fmul(a->speed, t);      /* up a step first */
        if (moved && go(z, a, w, moved, px, pz))
            stuck = 1, moved = 0;
        /* legs: a stride is half a block, or a block for long ones, at most 4 a second (more
         * would only flicker) */
        const int by = (int)(moved >> (HIP[a->kind] > 6 ? 4 : 3)) + turned * 2, most = ANGLE_STEPS * 4 * dt / 1000;
        a->gait = toward(a->gait, by ? FIX_ONE : 0, 6 * t);
        a->stride = a->gait ? (a->stride + (by > most ? most : by)) & ANGLE_MASK : 0;
    }
    if (stuck) {
        a->speed = 0;
        if (left < DEG(45)) {           /* facing it: another way (else it is still turning) */
            const int by = rnd_in(z, DEG(70), DEG(170));
            a->want = (a->yaw + (rnd(z) & 1 ? by : -by)) & ANGLE_MASK;
            a->dodge_ms = 900;
            if (a->walk_ms > 0)
                a->walk_ms = 1500;
        }
    }
    /* the drawn height after a step: up at its climbing pace, and down */
    a->rise = toward(a->rise, 0, a->rise < 0 ? fmul(MOVES[a->kind].climb, t) : 5 * t);
    a->tuck = toward(a->tuck, hidden ? FIX_ONE : flee ? FIX_ONE / 2 : 0, hidden ? 9 * t : 2 * t);

    if (fast || flee)
        a->act = ACT_NONE;
    else
        idle(z, a, dx < FIX(6) && dz < FIX(6), dt);
    int look = a->act == ACT_ASIDE ? a->act_side * DEG(48) : 0;
    if (a->act == ACT_WATCH || (a->fed_ms > 0 && near && a->kind != A_FOLK)) {
        look = turn_to(a->yaw, heading(px - a->x, pz - a->z));
        look = size_of(look) > DEG(110) ? 0 : clampi(look, -DEG(60), DEG(60));
        if (size_of(look - a->head) < DEG(4))
            look = a->head;             /* you moved a little: near enough */
    }
    a->head = ease_to(a->head, look, DEG(280), dt);
}

void animals_update(Animals *z, const World *w, fix px, fix py, fix pz, int player_yaw,
                    int dt_ms)
{
    z->realm = (uint8_t)w->realm, z->born = 0;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *a = &z->a[i];
        if (!a->alive)
            continue;
        if (a->hit_ms > 0)
            a->hit_ms = a->hit_ms > dt_ms ? a->hit_ms - dt_ms : 0;
        if (a->dying_ms) {
            a->dying_ms -= dt_ms;
            a->alive = a->dying_ms > 0;
            continue;
        }
        const fix dx = a->x - px, dz = a->z - pz;
        const int far = dx > FIX(48) || dx < -FIX(48) || dz > FIX(48) || dz < -FIX(48) ||
                        !world_loaded(w, FLOOR(a->x), FLOOR(a->z));
        if (a->kept) {
            if (far || a->realm != w->realm)
                continue;               /* it waits where it is */
            if ((a->kind == A_WOLF || a->kind == A_CAT) && !a->sits && !a->baby_ms && (size_of(dx) > FIX(14) || size_of(dz) > FIX(14))) {
                /* left behind: there it is, at your heels */
                const int ang = player_yaw + DEG(180) + rnd_in(z, -DEG(70), DEG(70));
                const fix hx = px + fsin(ang) * 3, hz = pz + fcos(ang) * 3;
                const int y = stand_at(w, FLOOR(hx), FLOOR(hz), FLOOR(py) + 2, FLOOR(py) - 3);
                if (y >= 0)
                    a->x = hx, a->z = hz, a->y = feet(w, FLOOR(hx), y, FLOOR(hz)), a->rise = 0, a->speed = 0;
            }
        } else if (far || (w->realm == REALM_HOLLOW) != (a->kind == A_GLOWMITE)) {
            a->alive = 0;               /* left behind (or the other realm's) */
            continue;
        } else {
            a->realm = (uint8_t)w->realm;
        }
        a->baby_ms -= a->baby_ms > dt_ms ? dt_ms : a->baby_ms;
        a->love_ms -= a->love_ms > dt_ms ? dt_ms : a->love_ms;
        a->shorn_ms -= a->shorn_ms > dt_ms ? dt_ms : a->shorn_ms;
        a->wait_ms -= a->wait_ms > dt_ms ? dt_ms : a->wait_ms;
        if (a->fed_ms > 0)
            a->fed_ms -= dt_ms;
        if (a->flee_ms > 0)
            a->flee_ms -= dt_ms;
        if (a->heart_ms > 0)
            a->heart_ms -= dt_ms;
        a->chase_ms -= a->chase_ms > dt_ms ? dt_ms : a->chase_ms;
        a->bite_ms -= a->bite_ms > dt_ms ? dt_ms : a->bite_ms;
        if (a->kind == A_SQUID || a->kind == A_BAT) {
            drift_about(z, a, w, dt_ms);
            continue;
        }
        step(z, a, w, px, pz, dt_ms);
        Animal *const o = mate_of(z, a);
        if (o && size_of(o->x - a->x) < FIX_FRAC(14, 10) && size_of(o->z - a->z) < FIX_FRAC(14, 10)) {
            const int k = animals_kept(z) < KEPT_MOST ? animals_put(z, a->kind, a->x, a->y, a->z, a->yaw) : -1;
            a->love_ms = o->love_ms = 0, a->wait_ms = o->wait_ms = BREED_WAIT_MS;
            if (k >= 0) {
                z->a[k].kept = 1, z->a[k].baby_ms = BABY_MS;
                z->born++, z->bx = a->x, z->by = a->y, z->bz = a->z;
            }
        }
    }
    z->spawn_ms += dt_ms;
    if (z->spawn_ms >= SPAWN_EVERY_MS) {
        z->spawn_ms = 0;
        const int village = folk_spawn(z, w, px, pz, player_yaw);
        if (wild_count(z) < (w->realm == REALM_HOLLOW ? 4 : village ? WILD_MOST - FOLK_MOST : WILD_MOST))
            rnd(z) % 4u ? try_spawn(z, w, px, py, pz, player_yaw) : try_depths(z, w, px, py, pz);
    }
}

int animals_feed(Animals *z, int i, int item)
{
    Animal *a = &z->a[i];
    if (!a->alive || a->dying_ms || !animal_likes(a->kind, item))
        return 0;
    if ((a->kind == A_WOLF || a->kind == A_CAT) && !a->kept) {      /* to be won over: one time in three */
        if ((a->kind == A_WOLF && item != I_BONES) || animals_kept(z) >= KEPT_MOST)
            return 0;
        if (rnd(z) % 3u) {
            a->act = ACT_SNIFF, a->act_ms = 0, a->act_len = 1000;
            return 2;
        }
        a->kept = 1, a->heart_ms = HEART_MS, a->flee_ms = 0;
        z->fed_total++;
        return 1;
    }
    if (a->kind == A_WOLF && item == I_BONES)
        return 0;
    if (a->kind != A_FOLK) {
        if (animals_kept(z) < KEPT_MOST)
            a->kept = 1;                /* yours from now on */
        if (a->baby_ms)
            a->baby_ms = a->baby_ms > BABY_MS / 6 ? a->baby_ms - BABY_MS / 6 : 0;     /* grows sooner */
        else if (!a->wait_ms)
            a->love_ms = LOVE_MS;
    }
    a->fed_ms = ANIMAL_FED_MS, a->heart_ms = HEART_MS, a->flee_ms = 0;
    if (a->kind == A_TUMBLER)
        a->joy = 2;
    else
        a->act = ACT_SNIFF, a->act_ms = 0, a->act_len = 1000;
    z->fed_total++;
    return 1;
}

int animals_tell(Animals *z, int i)
{
    Animal *a = &z->a[i];
    if (!a->alive || !a->kept || (a->kind != A_WOLF && a->kind != A_CAT))
        return -1;
    a->chase_ms = 0;
    return a->sits = !a->sits;
}

int animal_fights(const Animal *a)
{
    return a->alive && !a->dying_ms && !a->baby_ms && ((a->kind == A_WOLF && a->kept && !a->sits) || a->kind == A_GUARD);
}

void animals_scare(Animals *z, int i, fix px, fix pz)
{
    Animal *a = &z->a[i];
    a->flee_ms = FLEE_MS, a->fed_ms = 0, a->joy = 0, a->dodge_ms = 0;
    a->want = heading(a->x - px, a->z - pz);
    if (a->kind == A_TUMBLER) {         /* a start: straight up, turning in the air */
        a->hop_ms = 1, a->hop_len = 300, a->hop_rest = 0;
        a->hop_v = 0, a->hop_h = FIX_FRAC(8, 16);
    }
}

int animals_shear(Animals *z, int i)
{
    Animal *a = &z->a[i];
    if (!a->alive || a->kind != A_SHEEP || a->baby_ms || a->shorn_ms || a->dying_ms)
        return 0;
    a->shorn_ms = SHORN_MS;
    return rnd_in(z, 1, 3);
}

int animals_strike(Animals *z, int i, int points, fix px, fix pz, int plenty, Left *left)
{
    Animal *a = &z->a[i];
    if (!a->alive || a->dying_ms)
        return 0;
    if (a->kind != A_GUARD)
        animals_scare(z, i, px, pz);
    a->love_ms = 0, a->sits = 0;
    if (a->kind == A_FOLK || a->kind == A_GUARD)
        return 0;
    a->hit_ms = 260;
    a->hp -= points;
    if (a->hp > 0)
        return 0;
    a->dying_ms = ANIMAL_DYING_MS;
    *left = (Left){{0, 0}, {0, 0}, 0};
    if (a->baby_ms)
        return 1;
    static const struct { uint8_t item[2], least[2], most[2]; } LEAVES[A_KINDS] = {
        [A_TUMBLER] = {{I_LEATHER, 0}, {0, 0}, {1, 0}}, [A_SHELLBACK] = {{B_REEDS, 0}, {0, 0}, {2, 0}},
        [A_GLOWMITE] = {{B_GLOWCAP, 0}, {0, 0}, {1, 0}}, [A_COW] = {{I_BEEF, I_LEATHER}, {1, 0}, {3, 2}},
        [A_PIG] = {{I_PORK, 0}, {1, 0}, {3, 0}}, [A_SHEEP] = {{I_MUTTON, B_WOOL}, {1, 1}, {2, 1}},
        [A_CHICKEN] = {{I_CHICKEN, I_FEATHER}, {1, 0}, {1, 2}},
        [A_CAT] = {{I_STRING, 0}, {0, 0}, {2, 0}}, [A_GOAT] = {{I_MUTTON, I_LEATHER}, {1, 0}, {2, 1}},
        [A_SQUID] = {{I_SLIMEBALL, 0}, {1, 0}, {2, 0}}};
    for (int k = 0; k < 2; k++)
        if (LEAVES[a->kind].item[k] && !(k && a->kind == A_SHEEP && a->shorn_ms)) {
            left->item[k] = LEAVES[a->kind].item[k];
            left->n[k] = (uint8_t)rnd_in(z, LEAVES[a->kind].least[k], LEAVES[a->kind].most[k] + plenty);
        }
    left->xp = rnd_in(z, 1, 3);
    return 1;
}

/* ---- shapes: boxes in sixteenths of a block, x across, y up, z forward ---- */

typedef struct {
    int8_t x, y, z;              /* centre, in 1/16 (y from the feet) */
    uint8_t hx, hy, hz;          /* half sizes, in 1/32: its size in 1/16 */
    uint8_t r, g, b, glow;
    uint8_t part;                /* 0 body, 1 left legs, 2 right legs, then: */
    uint8_t skin, front;         /* skins.h: all round, and on its face */
} Part;

enum { P_BODY, P_LEFT, P_RIGHT, P_HEART, P_HEAD, P_EARS, P_TAIL,    /* ears turn with the head */
       P_ARM_L, P_ARM_R, P_WING, P_COLLAR };                         /* a guard's arms; a bat's wings; on one that is yours */

/* half sizes in 1/32 so that half-sixteenths fit; each kind's body first */
#define FUR 158, 124, 90, 0
static const Part TUMBLER[] = {
    {0, 6, -1, 6, 6, 10, FUR, P_BODY, SK_FUR, 0},
    {0, 11, 5, 5, 5, 6, FUR, P_HEAD, SK_FUR, SK_HARE_FACE},
    {-2, 16, 4, 2, 6, 1, FUR, P_EARS, SK_FUR, SK_EAR},
    {2, 16, 4, 2, 6, 1, FUR, P_EARS, SK_FUR, SK_EAR},
    {0, 8, -7, 3, 3, 3, 236, 230, 220, 0, P_TAIL, SK_FUR, 0},
    {-3, 5, -4, 2, 5, 5, FUR, P_RIGHT, SK_FUR, 0},                 /* haunches, feet */
    {3, 5, -4, 2, 5, 5, FUR, P_LEFT, SK_FUR, 0},
    {-3, 1, -3, 2, 2, 7, FUR, P_RIGHT, SK_FUR, 0},
    {3, 1, -3, 2, 2, 7, FUR, P_LEFT, SK_FUR, 0},
    {-2, 3, 3, 2, 6, 2, FUR, P_LEFT, SK_FUR, 0},
    {2, 3, 3, 2, 6, 2, FUR, P_RIGHT, SK_FUR, 0},
};
#undef FUR
#define GREEN 74, 146, 62, 0
static const Part SHELLBACK[] = {
    {0, 5, 0, 14, 6, 16, 58, 124, 50, 0, P_BODY, SK_SHELL, 0},
    {0, 2, 0, 12, 2, 14, 206, 198, 144, 0, P_BODY, SK_FUR, 0},      /* its belly */
    {0, 4, 10, 6, 5, 6, GREEN, P_HEAD, SK_FUR, SK_TURTLE_FACE},
    {0, 2, -9, 2, 1, 3, GREEN, P_TAIL, 0, 0},
    {-9, 2, 5, 8, 1, 4, GREEN, P_LEFT, SK_FUR, 0},                  /* flippers */
    {9, 2, 5, 8, 1, 4, GREEN, P_RIGHT, SK_FUR, 0},
    {-5, 2, -9, 3, 1, 6, GREEN, P_RIGHT, SK_FUR, 0},
    {5, 2, -9, 3, 1, 6, GREEN, P_LEFT, SK_FUR, 0},
};
#undef GREEN
#define VIOLET 86, 66, 132, 0
static const Part GLOWMITE[] = {
    {0, 3, 1, 8, 6, 5, VIOLET, P_BODY, SK_FUR, 0},                  /* rings, thick to thin */
    {0, 3, 5, 6, 5, 3, VIOLET, P_BODY, SK_FUR, 0},
    {0, 2, 7, 5, 4, 2, 64, 48, 102, 0, P_HEAD, SK_FUR, 0},
    {0, 2, -3, 5, 4, 3, VIOLET, P_BODY, SK_FUR, 0},
    {0, 2, -6, 3, 3, 3, VIOLET, P_BODY, SK_FUR, 0},
    {0, 1, -8, 2, 2, 2, 64, 48, 102, 0, P_TAIL, 0, 0},
    {0, 8, 1, 7, 5, 1, 96, 226, 206, 1, P_BODY, SK_FUR, 0},        /* the glowing plates */
    {0, 7, 5, 5, 4, 1, 82, 200, 188, 1, P_BODY, SK_FUR, 0},
    {0, 6, -3, 5, 4, 1, 82, 200, 188, 1, P_BODY, SK_FUR, 0},
    {-1, 3, 8, 1, 1, 1, 170, 255, 236, 1, P_HEAD, 0, 0},            /* eyes */
    {1, 3, 8, 1, 1, 1, 170, 255, 236, 1, P_HEAD, 0, 0},
};
#undef VIOLET
/* a hearthling: a tall head with one long brow, a long nose, a robe nearly to the ground with
 * the arms folded in its sleeves. Colours 0, 0, 0 its robe's and 1, 0, 0 the darker of its
 * sleeves (ROBE: by village); what each wears over it goes by its work (JOBS) */
#define FACE 196, 146, 118, 0
static const Part FOLK[] = {
    {0, 13, 0, 8, 20, 6, 0, 0, 0, 0, P_BODY, SK_CLOTH, 0},
    {-6, 19, 1, 4, 7, 4, 1, 0, 0, 0, P_BODY, SK_CLOTH, 0},          /* arms, folded */
    {6, 19, 1, 4, 7, 4, 1, 0, 0, 0, P_BODY, SK_CLOTH, 0},
    {0, 16, 4, 16, 4, 4, 1, 0, 0, 0, P_BODY, SK_CLOTH, 0},
    {0, 27, 0, 8, 10, 8, FACE, P_HEAD, SK_FUR, SK_FOLK_FACE},
    {0, 24, 5, 2, 4, 2, 178, 122, 98, 0, P_HEAD, 0, 0},             /* the nose */
    {-2, 2, 0, 4, 4, 5, 66, 50, 40, 0, P_LEFT, SK_FUR, 0},          /* boots */
    {2, 2, 0, 4, 4, 5, 66, 50, 40, 0, P_RIGHT, SK_FUR, 0},
};
#undef FACE
static const Part FARMER[] = {                                      /* a straw hat */
    {0, 32, 0, 14, 1, 14, 216, 180, 86, 0, P_HEAD, SK_FUR, 0},
    {0, 34, 0, 9, 3, 9, 206, 168, 76, 0, P_HEAD, SK_FUR, 0},
};
static const Part LIBRARIAN[] = {                                   /* a red cap, its gold band; a white front */
    {0, 32, 0, 9, 6, 9, 150, 42, 34, 0, P_HEAD, SK_FUR, 0},
    {0, 30, 0, 10, 2, 10, 220, 176, 72, 0, P_HEAD, 0, 0},
    {0, 9, 3, 4, 11, 1, 222, 216, 200, 0, P_BODY, SK_CLOTH, 0},
};
static const Part CLERIC[] = {                                      /* violet, a gold stripe down it */
    {0, 9, 3, 6, 11, 1, 122, 56, 132, 0, P_BODY, SK_CLOTH, 0},
    {0, 9, 4, 2, 11, 1, 222, 176, 70, 0, P_BODY, 0, 0},
};
static const Part SMITH[] = {                                       /* a black apron, a patch on one eye */
    {0, 10, 3, 8, 14, 1, 54, 50, 52, 0, P_BODY, SK_CLOTH, 0},
    {-2, 27, 4, 3, 4, 1, 34, 30, 32, 0, P_HEAD, 0, 0},
    {0, 30, 0, 9, 2, 9, 34, 30, 32, 0, P_HEAD, 0, 0},
};
static const Part COOK[] = {                                        /* a white apron, a red headband */
    {0, 10, 3, 8, 14, 1, 226, 222, 214, 0, P_BODY, SK_CLOTH, 0},
    {0, 30, 0, 9, 2, 9, 178, 44, 38, 0, P_HEAD, SK_CLOTH, 0},
};
/* by Village.style */
static const uint8_t ROBE[8][2][3] = {
    {{106, 76, 56}, {86, 61, 45}}, {{126, 82, 48}, {102, 66, 39}}, {{70, 100, 122}, {56, 80, 99}},
    {{122, 116, 130}, {98, 93, 106}}, {{204, 164, 110}, {168, 132, 86}}, {{172, 74, 46}, {138, 58, 36}},
    {{92, 116, 56}, {74, 93, 45}}, {{94, 76, 70}, {75, 60, 56}}};
#define COAT 70, 53, 41, 0
static const Part COW[] = {
    {0, 17, 0, 12, 10, 18, COAT, P_BODY, SK_HIDE, 0},
    {0, 12, -5, 4, 2, 6, 224, 164, 158, 0, P_BODY, 0, 0},           /* the udder */
    {0, 20, 11, 8, 8, 6, COAT, P_HEAD, SK_HIDE, SK_COW_FACE},
    {-4, 24, 11, 2, 3, 1, 202, 198, 186, 0, P_HEAD, 0, 0},          /* horns */
    {4, 24, 11, 2, 3, 1, 202, 198, 186, 0, P_HEAD, 0, 0},
    {-4, 6, 6, 4, 12, 4, COAT, P_LEFT, SK_COW_LEG, 0},
    {4, 6, 6, 4, 12, 4, COAT, P_RIGHT, SK_COW_LEG, 0},
    {-4, 6, -7, 4, 12, 4, COAT, P_RIGHT, SK_COW_LEG, 0},
    {4, 6, -7, 4, 12, 4, COAT, P_LEFT, SK_COW_LEG, 0},
};
#undef COAT
#define PINK 250, 184, 180, 0
static const Part PIG[] = {
    {0, 10, 0, 10, 8, 16, PINK, P_BODY, SK_FUR, 0},
    {0, 12, 10, 8, 8, 8, PINK, P_HEAD, SK_FUR, SK_PIG_FACE},
    {0, 10, 15, 4, 3, 2, 238, 158, 158, 0, P_HEAD, 0, SK_SNOUT},
    {-3, 3, 5, 4, 6, 4, PINK, P_LEFT, SK_PIG_LEG, 0},
    {3, 3, 5, 4, 6, 4, PINK, P_RIGHT, SK_PIG_LEG, 0},
    {-3, 3, -6, 4, 6, 4, PINK, P_RIGHT, SK_PIG_LEG, 0},
    {3, 3, -6, 4, 6, 4, PINK, P_LEFT, SK_PIG_LEG, 0},
};
#undef PINK
#define WOOL 240, 240, 236, 0
#define BARE 216, 178, 152, 0
static const Part SHEEP[] = {
    {0, 15, -1, 12, 10, 18, WOOL, P_BODY, SK_WOOL, 0},
    {0, 20, 8, 7, 7, 4, WOOL, P_HEAD, SK_WOOL, 0},                  /* wool over its head */
    {0, 19, 12, 6, 6, 4, BARE, P_HEAD, SK_FUR, SK_SHEEP_FACE},
    {-3, 8, 5, 5, 4, 5, WOOL, P_LEFT, SK_WOOL, 0},
    {3, 8, 5, 5, 4, 5, WOOL, P_RIGHT, SK_WOOL, 0},
    {-3, 8, -7, 5, 4, 5, WOOL, P_RIGHT, SK_WOOL, 0},
    {3, 8, -7, 5, 4, 5, WOOL, P_LEFT, SK_WOOL, 0},
    {-3, 3, 5, 4, 6, 4, BARE, P_LEFT, SK_SHEEP_LEG, 0},
    {3, 3, 5, 4, 6, 4, BARE, P_RIGHT, SK_SHEEP_LEG, 0},
    {-3, 3, -7, 4, 6, 4, BARE, P_RIGHT, SK_SHEEP_LEG, 0},
    {3, 3, -7, 4, 6, 4, BARE, P_LEFT, SK_SHEEP_LEG, 0},
};
#undef BARE
#undef WOOL
#define WHITE 242, 242, 240, 0
#define YELLOW 214, 162, 58, 0
static const Part CHICKEN[] = {
    {0, 8, 0, 6, 6, 8, WHITE, P_BODY, SK_FUR, 0},
    {0, 12, 4, 4, 6, 3, WHITE, P_HEAD, SK_FUR, SK_HEN_FACE},
    {0, 12, 6, 4, 2, 2, 226, 172, 60, 0, P_HEAD, 0, 0},             /* beak, wattle */
    {0, 10, 6, 2, 2, 1, 204, 40, 36, 0, P_HEAD, 0, 0},
    {-3, 8, 0, 2, 4, 6, WHITE, P_BODY, SK_FUR, 0},                  /* wings */
    {3, 8, 0, 2, 4, 6, WHITE, P_BODY, SK_FUR, 0},
    {-2, 3, 1, 1, 5, 1, YELLOW, P_LEFT, 0, 0},
    {2, 3, 1, 1, 5, 1, YELLOW, P_RIGHT, 0, 0},
    {-2, 1, 2, 3, 1, 3, YELLOW, P_LEFT, 0, 0},
    {2, 1, 2, 3, 1, 3, YELLOW, P_RIGHT, 0, 0},
};
#undef YELLOW
#undef WHITE
#define GREY 172, 168, 166, 0
static const Part WOLF[] = {
    {0, 9, 3, 8, 8, 6, 156, 152, 152, 0, P_BODY, SK_FUR, 0},        /* a thick mane */
    {0, 9, -3, 6, 6, 9, GREY, P_BODY, SK_FUR, 0},
    {0, 11, 8, 6, 6, 4, GREY, P_HEAD, SK_FUR, SK_WOLF_FACE},
    {0, 10, 11, 3, 3, 4, 206, 196, 182, 0, P_HEAD, SK_FUR, 0},
    {0, 11, 13, 1, 1, 1, 40, 34, 34, 0, P_HEAD, 0, 0},
    {-2, 15, 7, 2, 2, 1, 132, 128, 128, 0, P_EARS, 0, 0}, {2, 15, 7, 2, 2, 1, 132, 128, 128, 0, P_EARS, 0, 0},
    {0, 10, -10, 2, 2, 7, GREY, P_TAIL, SK_FUR, 0},
    {-2, 3, 3, 2, 6, 2, GREY, P_LEFT, SK_FUR, 0}, {2, 3, 3, 2, 6, 2, GREY, P_RIGHT, SK_FUR, 0},
    {-2, 3, -6, 2, 6, 2, GREY, P_RIGHT, SK_FUR, 0}, {2, 3, -6, 2, 6, 2, GREY, P_LEFT, SK_FUR, 0},
    {0, 10, 6, 7, 7, 1, 206, 52, 46, 0, P_COLLAR, 0, 0},
};
#undef GREY
#define GINGER 212, 142, 68, 0
static const Part CAT[] = {
    {0, 7, -1, 4, 5, 11, GINGER, P_BODY, SK_TABBY, 0},
    {0, 10, 6, 5, 4, 4, GINGER, P_HEAD, SK_TABBY, SK_CAT_FACE},
    {0, 9, 8, 3, 2, 1, 240, 226, 204, 0, P_HEAD, 0, 0},
    {-2, 12, 6, 1, 2, 1, 176, 108, 50, 0, P_EARS, 0, 0}, {2, 12, 6, 1, 2, 1, 176, 108, 50, 0, P_EARS, 0, 0},
    {0, 10, -7, 1, 6, 1, GINGER, P_TAIL, SK_TABBY, 0}, {0, 13, -8, 1, 1, 3, 240, 226, 204, 0, P_TAIL, 0, 0},
    {-1, 2, 3, 2, 5, 2, GINGER, P_LEFT, SK_TABBY, 0}, {1, 2, 3, 2, 5, 2, GINGER, P_RIGHT, SK_TABBY, 0},
    {-1, 2, -5, 2, 5, 2, GINGER, P_RIGHT, SK_TABBY, 0}, {1, 2, -5, 2, 5, 2, GINGER, P_LEFT, SK_TABBY, 0},
    {0, 8, 4, 5, 5, 1, 62, 128, 190, 0, P_COLLAR, 0, 0},
};
#undef GINGER
#define CREAM 226, 218, 200, 0
#define KEEL 150, 142, 128, 0
static const Part GOAT[] = {
    {0, 13, 0, 9, 10, 14, CREAM, P_BODY, SK_WOOL, 0},
    {0, 20, 9, 5, 7, 8, CREAM, P_HEAD, SK_FUR, SK_GOAT_FACE},
    {0, 15, 11, 2, 4, 1, 176, 166, 148, 0, P_HEAD, SK_FUR, 0},      /* its beard */
    {-2, 25, 7, 1, 5, 2, KEEL, P_HEAD, SK_BONE, 0}, {2, 25, 7, 1, 5, 2, KEEL, P_HEAD, SK_BONE, 0},
    {-2, 27, 5, 1, 2, 3, KEEL, P_HEAD, SK_BONE, 0}, {2, 27, 5, 1, 2, 3, KEEL, P_HEAD, SK_BONE, 0},
    {-3, 4, 5, 3, 8, 3, CREAM, P_LEFT, SK_SHEEP_LEG, 0}, {3, 4, 5, 3, 8, 3, CREAM, P_RIGHT, SK_SHEEP_LEG, 0},
    {-3, 4, -5, 3, 8, 3, CREAM, P_RIGHT, SK_SHEEP_LEG, 0}, {3, 4, -5, 3, 8, 3, CREAM, P_LEFT, SK_SHEEP_LEG, 0},
};
#undef KEEL
#undef CREAM
#define INK 60, 88, 116, 0
static const Part SQUID[] = {
    {0, 12, 0, 9, 11, 9, INK, P_BODY, SK_FUR, SK_SQUID_FACE},
    {0, 18, 0, 6, 2, 6, 74, 104, 134, 0, P_BODY, SK_FUR, 0},
    {-3, 3, 3, 2, 8, 2, 78, 108, 136, 0, P_LEFT, SK_FUR, 0}, {3, 3, 3, 2, 8, 2, 78, 108, 136, 0, P_RIGHT, SK_FUR, 0},
    {-3, 3, -3, 2, 8, 2, 78, 108, 136, 0, P_RIGHT, SK_FUR, 0}, {3, 3, -3, 2, 8, 2, 78, 108, 136, 0, P_LEFT, SK_FUR, 0},
    {0, 2, 4, 2, 9, 2, INK, P_RIGHT, SK_FUR, 0}, {0, 2, -4, 2, 9, 2, INK, P_LEFT, SK_FUR, 0},
};
#undef INK
#define DUSK 84, 70, 66, 0
static const Part BAT[] = {
    {0, 5, 0, 3, 5, 3, DUSK, P_BODY, SK_FUR, 0},
    {0, 9, 1, 4, 4, 4, 98, 82, 76, 0, P_HEAD, SK_FUR, SK_BAT_FACE},
    {-2, 12, 1, 2, 3, 1, 122, 92, 86, 0, P_EARS, 0, 0}, {2, 12, 1, 2, 3, 1, 122, 92, 86, 0, P_EARS, 0, 0},
    {-5, 6, 0, 9, 6, 1, 62, 50, 50, 0, P_WING, SK_FUR, 0}, {5, 6, 0, 9, 6, 1, 62, 50, 50, 0, P_WING, SK_FUR, 0},
};
#undef DUSK
/* the village's guard: plates of iron riveted over a stove, its fire showing in the chest */
#define IRON 196, 192, 186, 0
#define RUST 158, 138, 122, 0
static const Part GUARD[] = {
    {0, 26, 0, 16, 12, 10, IRON, P_BODY, SK_PLATES, 0},
    {0, 17, 0, 9, 7, 7, RUST, P_BODY, SK_ROCK, 0},
    {0, 26, 5, 6, 6, 1, 92, 78, 74, 0, P_BODY, 0, 0}, {0, 26, 6, 4, 4, 1, 255, 176, 72, 1, P_BODY, 0, 0},
    {0, 36, 1, 8, 8, 8, IRON, P_HEAD, SK_ROCK, SK_GUARD_FACE},
    {0, 40, 1, 10, 1, 10, RUST, P_HEAD, 0, 0},                      /* the brim of its hat */
    {-11, 21, 0, 5, 23, 6, IRON, P_ARM_L, SK_ROCK, 0}, {11, 21, 0, 5, 23, 6, IRON, P_ARM_R, SK_ROCK, 0},
    {-11, 10, 0, 6, 4, 7, RUST, P_ARM_L, 0, 0}, {11, 10, 0, 6, 4, 7, RUST, P_ARM_R, 0, 0},
    {-4, 7, 0, 6, 14, 7, RUST, P_LEFT, SK_ROCK, 0}, {4, 7, 0, 6, 14, 7, RUST, P_RIGHT, SK_ROCK, 0},
};
#undef RUST
#undef IRON
static const Part HEART[] = {
    {-1, 0, 0, 2, 2, 1, 250, 120, 160, 1, P_HEART, 0, 0},
    {1, 0, 0, 2, 2, 1, 250, 120, 160, 1, P_HEART, 0, 0},
    {0, -1, 0, 2, 2, 1, 250, 120, 160, 1, P_HEART, 0, 0},
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
static const struct { const Part *p; int n; } BUILT[A_KINDS] = {
    {TUMBLER, COUNT(TUMBLER)}, {SHELLBACK, COUNT(SHELLBACK)}, {GLOWMITE, COUNT(GLOWMITE)}, {FOLK, COUNT(FOLK)},
    {COW, COUNT(COW)}, {PIG, COUNT(PIG)}, {SHEEP, COUNT(SHEEP)}, {CHICKEN, COUNT(CHICKEN)},
    {WOLF, COUNT(WOLF)}, {CAT, COUNT(CAT)}, {GOAT, COUNT(GOAT)}, {SQUID, COUNT(SQUID)}, {BAT, COUNT(BAT)}, {GUARD, COUNT(GUARD)}};

static const struct { const Part *p; int n; } JOBS[FOLK_JOBS] = {
    {FARMER, COUNT(FARMER)}, {LIBRARIAN, COUNT(LIBRARIAN)}, {CLERIC, COUNT(CLERIC)}, {SMITH, COUNT(SMITH)},
    {COOK, COUNT(COOK)}};

/* how high the tumbler is in its hop, in blocks */
static fix hop_lift(const Animal *a)
{
    if (!a->hop_ms || a->hop_ms >= a->hop_len)
        return 0;
    const fix u = FIX(a->hop_ms) / a->hop_len;
    return fmul(a->hop_h, 4 * fmul(u, FIX_ONE - u));
}

int animals_boxes(const Animals *z, RBox *out, int max) { return animals_boxes_but(z, 0, out, max); }

int animals_boxes_but(const Animals *z, unsigned skip, RBox *out, int max)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *a = &z->a[i];
        if (!a->alive || a->realm != z->realm || (skip >> i & 1))
            continue;
        /* the young: half as big, with a big head; the dying shrink away */
        const fix whole = a->dying_ms ? FIX(a->dying_ms) / ANIMAL_DYING_MS : FIX_ONE;
        const fix size = a->baby_ms ? whole / 2 : whole, head = a->baby_ms ? whole * 3 / 4 : whole;
        const Part *p = BUILT[a->kind].p;
        const int nb = BUILT[a->kind].n, job = (a->look & 7) % FOLK_JOBS;
        const int np = nb + (a->kind == A_FOLK ? JOBS[job].n : 0);
        const fix s = fsin(a->yaw), c = fcos(a->yaw);
        const fix hs = fsin(a->yaw + a->head), hc = fcos(a->yaw + a->head);
        /* all of these in 1/16 */
        static const int8_t NECK[A_KINDS] = {2, 7, 6, 0, 8, 6, 7, 3, 6, 4, 6, 0, 0, 0};
        const fix neck = FIX(NECK[a->kind]), hip = FIX(HIP[a->kind]);
        const fix swing = fmul(a->gait, fsin(a->stride)) * 3 / 2;
        const fix pick_l = fmul(a->gait, fcos(a->stride)), pick_r = -pick_l;   /* feet lifted */
        /* long legs swing from the hip, up to 32 degrees each way */
        const int legs = hip ? (int)(fmul(a->gait, fsin(a->stride)) * DEG(32) >> 16) : 0;
        const fix lift = hop_lift(a) * 16;
        fix reach = 0, squash = 0;      /* a hop: feet apart in the air, down on landing */
        if (a->hop_ms && a->hop_ms < a->hop_len)
            reach = fsin(a->hop_ms * (ANGLE_STEPS / 2) / a->hop_len) * 2;
        else if (a->hop_ms && a->hop_ms < a->hop_len + 80)
            squash = FIX_ONE * 3 / 4;
        const fix ears = -reach * 3 / 4;
        /* acts: a sine that begins and ends at nothing */
        const int at = a->act_len ? a->act_ms * ANGLE_STEPS / a->act_len : 0;
        const fix flick = a->act == ACT_EARS ? size_of(fsin(at)) * 5 / 4 : 0;
        const fix sniff = a->act == ACT_SNIFF ? size_of(fsin(at * 3 / 2)) * (hip > FIX(6) ? 3 : 1) * 5 / 4 : 0;
        const fix wag = a->act == ACT_TAIL ? fsin(at * 2) : 0;
        for (int k = 0; k < np + (a->heart_ms > 0 ? COUNT(HEART) : 0) && n < max; k++) {
            const Part *q = k < nb ? &p[k] : k < np ? &JOBS[job].p[k - nb] : &HEART[k - np];
            fix lx = FIX(q->x), ly = FIX(q->y) + lift, lz = FIX(q->z);
            fix ps = s, pc = c;
            int yaw = a->yaw, tilt = 0;
            if (q->part == P_COLLAR && !a->kept)
                continue;
            if (a->sits && q->part != P_HEAD && q->part != P_EARS && q->part != P_HEART && q->z < 0) {
                /* sitting: down on its haunches, the back legs along the ground */
                const int leg = q->part == P_LEFT || q->part == P_RIGHT;
                ly = leg ? FIX_ONE : ly - FIX(3) - FIX_ONE / 2, lz += leg ? FIX(2) : 0;
                tilt = leg ? DEG(90) : q->part == P_BODY ? DEG(22) : 0;
            }
            switch (q->part) {
            case P_ARM_L: case P_ARM_R: {     /* from the shoulder: both up as it strikes */
                const fix hang = FIX(31 - q->y);
                tilt = a->bite_ms > 600 ? (int)(fsin((a->bite_ms - 600) * (ANGLE_STEPS / 2) / 400) * DEG(120) >> 16) : (q->part == P_ARM_L ? -legs : legs) / 2;
                ly = FIX(31) - fmul(hang, fcos(tilt & ANGLE_MASK)), lz += fmul(hang, fsin(tilt & ANGLE_MASK));
                break;
            }
            case P_WING: {
                const int side = q->x < 0 ? -1 : 1, beat = DEG(6) + (int)(fsin(a->stride * 2) * DEG(36) >> 16);
                lx = side * (FIX(1) + fcos(beat & ANGLE_MASK) * 9 / 2), lz = -fsin(beat & ANGLE_MASK) * 9 / 2;
                yaw += side * beat;
                break;
            }
            case P_LEFT: case P_RIGHT: {
                if (a->sits)
                    break;
                if (hip) {
                    tilt = q->part == P_LEFT ? legs : -legs;
                    if (tilt) {
                        const fix hang = hip - FIX(q->y);
                        ly = hip - fmul(hang, fcos(tilt & ANGLE_MASK)), lz += fmul(hang, fsin(tilt & ANGLE_MASK));
                    }
                    break;
                }
                const fix pick = q->part == P_LEFT ? pick_l : pick_r;
                lz += q->part == P_LEFT ? swing : -swing;
                ly += pick > 0 ? pick * 3 / 4 : 0;
                lz += q->z > 0 ? reach : -reach;
                if (a->tuck)
                    lx -= fmul(lx, a->tuck) / 4, lz -= fmul(lz, a->tuck) / 4, ly += a->tuck / 2;
                break;
            }
            case P_EARS:
                lz += ears - flick, ly -= squash + flick / 2;
                break;
            case P_HEAD:
                ly -= squash;
                break;
            case P_TAIL:
                lx += wag, ly -= squash;
                break;
            case P_HEART:                     /* floats over the head */
                ly += FIX(TALL[a->kind] + 4) + FIX(HEART_MS - a->heart_ms) / 250 - lift;
                break;
            default:
                ly -= squash;
                if (a->kind == A_GLOWMITE)        /* it winds along */
                    lx += fmul(a->gait, fsin(a->stride / 2 + q->z * 160)) * 3 / 4;
            }
            if (q->part == P_EARS || q->part == P_HEAD) {      /* turned about the neck */
                ly -= sniff, lz += sniff / 2 - a->tuck * 4;
                yaw += a->head, ps = hs, pc = hc;
                lz -= neck;
            }
            RBox *b = &out[n++];
            lx /= 16, lz /= 16;
            b->x = a->x + fmul(lx, pc) + fmul(lz, ps);
            b->z = a->z - fmul(lx, ps) + fmul(lz, pc);
            if (q->part == P_EARS || q->part == P_HEAD)
                b->x += fmul(neck / 16, s), b->z += fmul(neck / 16, c);
            b->y = a->y + a->rise + ly / 16;
            b->hx = FIX(q->hx) / 32, b->hy = FIX(q->hy) / 32, b->hz = FIX(q->hz) / 32;
            b->yaw = yaw & ANGLE_MASK;
            b->r = q->r, b->g = q->g, b->b = q->b, b->glow = q->glow;
            b->skin = q->skin, b->front = q->front;
            if (a->kind == A_FOLK && q->r < 2) {
                const uint8_t *c3 = ROBE[a->look >> 3 & 7][q->r];
                b->r = c3[0], b->g = c3[1], b->b = c3[2];
            }
            b->group = (uint8_t)(i + 1), b->tilt = tilt & ANGLE_MASK, b->same = 0, b->tint = 0;
            if (a->shorn_ms && b->skin == SK_WOOL) {           /* shorn: thinner, and bare */
                b->skin = SK_FUR, b->r = 226, b->g = 196, b->b = 176;
                b->hx -= FIX_ONE / 16, b->hy -= FIX_ONE / 16, b->hz -= FIX_ONE / 16;
            }
            if (size != FIX_ONE && q->part != P_HEART) {
                const fix k = q->part == P_HEAD || q->part == P_EARS ? head : size;
                const fix y0 = a->y + a->rise;
                b->x = a->x + fmul(b->x - a->x, size), b->z = a->z + fmul(b->z - a->z, size);
                b->y = y0 + fmul(b->y - y0, size) + (k - size) / 6;
                b->hx = fmul(b->hx, k), b->hy = fmul(b->hy, k), b->hz = fmul(b->hz, k);
            }
            if (a->hit_ms || a->dying_ms)
                b->tint = 120, b->tr = 255, b->tg = 40, b->tb = 30;
        }
    }
    return n;
}

int animals_pick(const Animals *z, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz,
                 fix max_dist, fix *dist)
{
    int best = -1;
    fix best_t = max_dist;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *a = &z->a[i];
        if (!a->alive || a->dying_ms || a->realm != z->realm)
            continue;
        /* a box round it, the same each way (it is small): the ray's slab test */
        const fix r = FIX_FRAC(HALF[a->kind], 16);
        /* from the ground to its ears as drawn, so a hopping one is no harder to aim at */
        const fix y = a->y + a->rise;
        const fix lo[3] = {a->x - r, y, a->z - r};
        const fix hi[3] = {a->x + r, y + hop_lift(a) + FIX_FRAC(TALL[a->kind], 16), a->z + r};
        const fix o[3] = {ox, oy, oz}, d[3] = {dx, dy, dz};
        const fix t = ray_box(o, d, lo, hi, best_t);
        if (t >= 0)
            best = i, best_t = t;
    }
    if (best >= 0 && dist)
        *dist = best_t;
    return best;
}
