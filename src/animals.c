#include "animals.h"
#include "worldgen.h"
#include "textures.h"
#include "items.h"
#include "village.h"
#include "gait.h"

#define SPAWN_EVERY_MS 1500
#define WALK_SPEED FIX_FRAC(9, 10)        /* blocks a second */
#define FLEE_SPEED FIX_FRAC(32, 10)
#define FLEE_MS 3000
#define HEART_MS 2500
#define GREET_MS 20000                    /* folk stop for you no more often */
#define TUCK_MS 700                       /* a shellback struck: this long in its shell */

/* what a standing animal does now and then; between them it is quite still, so a picture
 * standing still can stay on the screen (still.h) */
enum { ACT_NONE, ACT_ASIDE, ACT_WATCH, ACT_EARS, ACT_SNIFF, ACT_TAIL };

/* how each kind moves: turning (angle steps a second), getting up a step (blocks a second) */
static const struct { int turn; fix climb; } MOVES[A_KINDS] = {
    {DEG(330), FIX(5)}, {DEG(110), FIX_FRAC(22, 10)},
    {DEG(240), FIX(4)}, {DEG(150), FIX(3)}, {DEG(180), FIX(3)}, {DEG(160), FIX(3)}, {DEG(300), FIX(4)},
    {DEG(300), FIX(5)}, {DEG(320), FIX(6)}, {DEG(220), FIX(6)}, {DEG(120), FIX(3)}, {DEG(500), FIX(3)}, {DEG(150), FIX(3)}, {DEG(200), FIX(3)}, {DEG(260), FIX(3)}, {DEG(230), FIX(3)},
    {DEG(200), FIX(5)}, {DEG(200), FIX(5)}, {DEG(340), FIX(4)}, {DEG(320), FIX(6)}, {DEG(240), FIX(4)},
    {DEG(330), FIX(4)}, {DEG(170), FIX(4)}, {DEG(300), FIX(5)}, {DEG(170), FIX(5)}};

/* how high legs that swing hang from, how tall each stands and its half width, in 1/16 */
static const uint8_t HIP[A_KINDS] = {0, 0, 6, 12, 6, 12, 5, 6, 5, 8, 7, 0, 13, 0, 0, 0, 11, 9, 0, 6, 6, 0, 10, 0, 16},
                     TALL[A_KINDS] = {19, 9, 32, 25, 16, 22, 15, 15, 13, 27, 22, 13, 40, 7, 6, 8, 34, 29, 14, 12, 32, 11, 19, 9, 27},
                     HALF[A_KINDS] = {6, 9, 6, 8, 7, 7, 5, 5, 4, 7, 6, 5, 10, 6, 5, 7, 10, 8, 4, 5, 6, 5, 10, 5, 8};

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

/* those that hop (the same legs: a tumbler's) */
static int hops(int kind) { return kind == A_TUMBLER || kind == A_FROG; }

int animal_food(int kind)
{
    if (kind >= A_BEE)
        return kind == A_BEE ? I_PLANT + PLANT_RED : kind == A_FROG ? I_SLIMEBALL : kind == A_WADER ? I_BLUE_FUNGUS : 0;
    return animal_horse(kind) ? B_WHEAT : kind == A_WOLF ? I_BONES : kind == A_CAT ? I_FISH : kind == A_PARROT ? I_SEEDS : kind == A_SHELLBACK ? B_REEDS : B_BERRY_BUSH;
}

int animal_likes(int kind, int item)
{
    switch (kind) {
    case A_SHELLBACK: return item == B_REEDS;
    case A_BEE: return item == I_PLANT + PLANT_RED || item == I_PLANT + PLANT_YELLOW || item == I_BLUE_FLOWER || item == I_WHITE_FLOWER;
    case A_BEAR: return 0;
    case A_FROG: return item == I_SLIMEBALL;
    case A_WADER: return item == I_BLUE_FUNGUS;
    case A_COW: case A_SHEEP: if (item == B_WHEAT) return 1; break;
    case A_CHICKEN: if (item == I_SEEDS || item == I_MELON_SEEDS || item == I_PUMPKIN_SEEDS) return 1; break;
    case A_PIG: if (item == I_CARROT || item == I_POTATO) return 1; break;
    case A_GOAT: if (item == B_WHEAT) return 1; break;
    case A_WOLF: return item == I_BONES || (item >= I_BEEF && item <= I_COOKED_CHICKEN);
    case A_CAT: return item == I_FISH || item == I_SALMON || item == I_CHICKEN || item == I_MUTTON;
    case A_PARROT: return item == I_SEEDS || item == I_MELON_SEEDS || item == I_PUMPKIN_SEEDS;
    case A_FOX: if (item == I_GLOW_BERRIES) return 1; break;
    case A_SQUID: case A_BAT: case A_GUARD: case A_NEWT: case A_COD: case A_SALMON: case A_TRADER: return 0;
    case A_FOLK: if (item == I_BREAD) return 1; break;
    case A_HORSE: case A_DONKEY: return item == B_WHEAT || item == I_SUGAR || item == I_APPLE || item == I_GOLD_APPLE || item == B_HAY;
    default: break;
    }
    return item == B_BERRY_BUSH || item == I_BERRIES;
}

int animals_of(const Animals *z, int kind)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += z->a[i].alive && z->a[i].kind == kind;
    return n;
}

static int wild_count(const Animals *z)
{
    return animals_count(z) - animals_kept(z) - animals_of(z, A_BEE);
}

/* health when whole */
static int health_of(int kind)
{
    static const uint8_t HP[A_KINDS] = {4, 14, 20, 10, 10, 8, 4, 8, 10, 10, 10, 6, 100, 14, 3, 3, 22, 22, 6, 10, 20, 10, 30, 10, 20};
    return HP[kind];
}

const char *animal_name(int kind)
{
    static const char *const NAME[A_KINDS] = {"Tumbler", "Shellback", "Hearthling",
                                              "Cow", "Pig", "Sheep", "Chicken",
                                              "Wolf", "Cat", "Goat", "Squid", "Bat", "Iron Guard", "Newt", "Cod", "Salmon", "Horse", "Donkey", "Parrot", "Fox", "Trader",
                                              "Bee", "Polar Bear", "Frog", "Wader"};
    return NAME[kind];
}

/* Feet height to stand at in column (x, z), looking from y_hi down to y_lo: solid ground
 * under two open, dry blocks. -1 if none. */
static int stand_at(const World *w, int x, int z, int y_hi, int y_lo)
{
    if (!world_loaded(w, x, z))
        return -1;
    for (int y = y_hi; y >= y_lo && y > 0; y--) {
        const Block b = world_get(w, x, y, z);
        if (block_solid(b) || block_liquid(b))
            continue;
        const Block under = world_get(w, x, y - 1, z);
        if (shape_tall(under))
            return -1;                  /* nobody climbs a fence */
        if (block_solid(under) && !block_solid(world_get(w, x, y + 1, z)))
            return y;
    }
    return -1;
}

/* The same for a wader, which walks on lava as on ground. */
static int wade_at(const World *w, int x, int z, int y_hi, int y_lo)
{
    if (!world_loaded(w, x, z))
        return -1;
    for (int y = y_hi; y >= y_lo && y > 0; y--) {
        const Block b = world_get(w, x, y, z), under = world_get(w, x, y - 1, z);
        if (block_solid(b) || block_liquid(b) || block_solid(world_get(w, x, y + 1, z)))
            continue;
        if (shape_tall(under))
            return -1;
        if (block_solid(under) || under == B_LAVA)
            return y;
    }
    return -1;
}

static int kind_for_ground(const World *w, Block ground)
{
    if (w->realm != REALM_SURFACE)
        return -1;
    switch (ground) {
    case B_GRASS: case B_DRY_GRASS: return A_TUMBLER;
    case B_SAND: case B_MUD: case B_PEAT: return A_SHELLBACK;
    case B_STONE: case B_SCREE: case B_CHALK: return A_GOAT;
    case B_SNOW: case B_PACKED_SNOW: return A_WOLF;
    case B_ICE: case B_PACKED_ICE: return A_BEAR;
    default: return -1;
    }
}

/* the height of its feet in cell y: lower on a slab or a bed */
static fix feet(const World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y - 1, z);
    return FIX(y) - (b == B_LAVA ? FIX_ONE / 8 : shape_bed(b) ? FIX_FRAC(7, 16) : shape_slab(b) && !slab_up(b) ? FIX_ONE / 2 : 0);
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
            a->sits = 0, a->chase_ms = a->bite_ms = 0, a->cx = a->cz = 0, a->air = a->rides = 0;
            a->kept = 0, a->realm = z->realm, a->hp = health_of(kind);
            a->hit_ms = a->dying_ms = a->baby_ms = a->love_ms = a->shorn_ms = a->wait_ms = 0;
            a->whole = (uint8_t)a->hp, a->pace = 90, a->leap = 25, a->temper = a->tame = a->saddle = a->clad = a->pack = a->ridden = a->tied = 0;
            a->px = a->py = a->pz = 0, a->collar = a->plate = a->perch = 0;
            a->cross_ms = 0, a->eggs = 0;
            return i;
        }
    return -1;
}

int animals_put_trader(Animals *z, const World *w, fix px, fix pz, int player_yaw)
{
    const int ang = player_yaw + DEG(90) + rnd_in(z, 0, DEG(180)), d = rnd_in(z, 14, 30);
    const int x = FLOOR(px + fsin(ang) * d), zz = FLOOR(pz + fcos(ang) * d), top = world_loaded(w, x, zz) ? world_ground(w, x, zz) + 1 : 0;
    const int y = top ? stand_at(w, x, zz, top + 1, top - 1) : -1;
    if (y < 0)
        return -1;
    return animals_put(z, A_TRADER, FIX(x) + FIX_ONE / 2, FIX(y), FIX(zz) + FIX_ONE / 2, (int)(rnd(z) & ANGLE_MASK));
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
        z->a[i].look = (uint8_t)(village_job(v, plot) | village_style(v) << 3);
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
        const int kind = !guards && !z->alarm ? A_GUARD : A_CAT;             /* (one that fell in a raid stays away until it is over) */
        if (((guards || z->alarm) && cats) || wild_count(z) >= WILD_MOST || !village_door(v, (int)(rnd(z) % VILLAGE_PLOTS), &dx, &dz))
            return 1;
        const fix x = FIX(dx) + FIX_ONE / 2, zz = FIX(dz) + FIX_ONE / 2, far = size_of(x - px) > size_of(zz - pz) ? size_of(x - px) : size_of(zz - pz);
        const int y = stand_at(w, dx, dz, v->y + 2, v->y);
        if (y < 0 || far < FIX(8) || far > FIX(44) || size_of(turn_to(player_yaw, heading(x - px, zz - pz))) < DEG(50))
            return 1;
        const int i = animals_put(z, kind, x, FIX(y), zz, (int)(rnd(z) & ANGLE_MASK));
        if (i >= 0 && kind == A_CAT)
            z->a[i].look = (uint8_t)(rnd(z) % PET_LOOKS_CAT);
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
    for (int k = 0; k < 4; k++)
        if (z->bare[k].plots >> plot & 1 && z->bare[k].vx == vx && z->bare[k].vz == vz)
            return 1;                               /* (its people are gone) */
    if (wild_count(z) >= WILD_MOST && spare >= 0 && behind > FIX(1))
        z->a[spare].alive = 0;                      /* room for them: one out of sight goes */
    animals_put_folk(z, w, vx, vz, plot);
    return 1;
}

/* ---- squid and bats: they swim and fly about ---- */

static int its_place(const Animal *a, const World *w, fix x, fix y, fix z)
{
    const int bx = FLOOR(x), bz = FLOOR(z);
    const Block lo = world_get(w, bx, FLOOR(y), bz), hi = world_get(w, bx, FLOOR(y + FIX_FRAC(a->kind == A_BAT ? 12 : a->kind == A_PARROT ? 14 : a->kind == A_BEE ? 11 : animal_fish(a->kind) ? 8 : 16, 16)), bz);
    return world_loaded(w, bx, bz) && y > FIX(1) &&
           (a->kind == A_BAT || a->kind == A_PARROT || a->kind == A_BEE ? !block_solid(lo) && !block_solid(hi) && !block_liquid(lo) : lo == B_WATER && hi == B_WATER);
}

static void drift_about(Animals *z, Animal *a, const World *w, int dt)
{
    const int bat = a->kind == A_BAT, fish = animal_fish(a->kind), flee = a->flee_ms > 0;
    const fix t = FIX_FRAC(dt, 1000);
    a->walk_ms -= dt;
    if (a->walk_ms <= 0) {
        a->walk_ms = bat ? rnd_in(z, 250, 900) : rnd_in(z, 900, 2600);
        a->want = (a->yaw + rnd_in(z, -DEG(110), DEG(110))) & ANGLE_MASK;
        a->hop_v = FIX_FRAC(rnd_in(z, -10, 10), bat ? 8 : 24);          /* up or down, blocks a second */
        for (int i = 0; i < (int)(a - z->a) && fish; i++)                /* a school: the way the first of them goes */
            if (z->a[i].alive && z->a[i].kind == a->kind && size_of(z->a[i].x - a->x) < FIX(7) && size_of(z->a[i].z - a->z) < FIX(7)) {
                a->want = (z->a[i].want + rnd_in(z, -DEG(15), DEG(15))) & ANGLE_MASK, a->walk_ms = 600;
                if (size_of(z->a[i].x - a->x) + size_of(z->a[i].z - a->z) > FIX(3))
                    a->want = heading(z->a[i].x - a->x, z->a[i].z - a->z);
                a->hop_v = (z->a[i].y - a->y) / 2;
                break;
            }
    }
    const int off = turn_to(a->yaw, a->want);
    if (off)
        a->yaw = (a->want - ease_to(off, 0, MOVES[a->kind].turn, dt)) & ANGLE_MASK;
    a->speed = toward(a->speed, FIX_FRAC(bat ? 34 : flee ? 26 : fish ? 14 : 8, 10), 6 * t);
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
    a->gait = FIX_ONE, a->stride = (a->stride + dt * (bat ? 11 : fish ? (flee ? 12 : 5) : 2)) & ANGLE_MASK, a->rise = 0;
}

static void idle(Animals *z, Animal *a, int by_you, int dt);

/* A parrot: on the ground it sits quite still, and now and then it is off to another place; yours comes flying
 * after you. `going`: it is in the air. */
static void flutter(Animals *z, Animal *a, const World *w, fix px, fix py, fix pz, int dt)
{
    const fix t = FIX_FRAC(dt, 1000), dx = size_of(a->x - px), dz = size_of(a->z - pz), d = dx > dz ? dx : dz;
    const int pet = animal_pet(a), flee = a->flee_ms > 0, x = FLOOR(a->x), zz = FLOOR(a->z);
    int up = 0, floor = FLOOR(a->y), after = 0;
    if (flee || (a->sits && a->going)) {
        up = flee, a->want = flee && !a->dodge_ms ? heading(a->x - px, a->z - pz) : a->want;
    } else if (pet && !a->sits && (d > FIX(a->going ? 2 : 4) || size_of(py - a->y) > FIX(3))) {
        up = after = 1, a->want = a->dodge_ms ? a->want : heading(px - a->x, pz - a->z);
    } else if (!a->sits) {
        if ((a->walk_ms += a->walk_ms > 0 ? -dt : dt) == 0 || size_of(a->walk_ms) < dt)
            a->walk_ms = a->going ? -rnd_in(z, 5000, 14000) : rnd_in(z, 1200, 3200), a->want = (a->yaw + rnd_in(z, -DEG(120), DEG(120))) & ANGLE_MASK;
        up = a->walk_ms > 0 && !pet;
    }
    a->dodge_ms = a->dodge_ms > dt ? a->dodge_ms - dt : 0;
    while (floor > 1 && floor > FLOOR(a->y) - 12 && !block_solid(world_get(w, x, floor - 1, zz)) && !block_liquid(world_get(w, x, floor - 1, zz)))
        floor--;
    const int wet = block_liquid(world_get(w, x, floor - 1, zz)), left = size_of(turn_to(a->yaw, a->want));
    if (up || wet || a->y > FIX(floor) + FIX_ONE / 8)
        a->going = 1;
    if (up || !a->sits)
        a->yaw = (a->want - ease_to(turn_to(a->yaw, a->want), 0, MOVES[A_PARROT].turn, dt)) & ANGLE_MASK;
    a->rise = 0, a->head = ease_to(a->head, a->act == ACT_ASIDE ? a->act_side * DEG(50) : 0, DEG(280), dt);
    if (!a->going) {
        a->gait = a->speed = 0, a->stride = 0;
        idle(z, a, d < FIX(6), dt);
        return;
    }
    a->act = 0, a->gait = FIX_ONE, a->stride = (a->stride + dt * 10) & ANGLE_MASK;
    a->speed = toward(a->speed, !up && !wet ? FIX_ONE / 2 : left > DEG(80) ? FIX_ONE : after && d > FIX(7) ? FIX(7) : FIX_FRAC(38, 10), 9 * t);
    const fix nx = a->x + fmul(fsin(a->yaw), fmul(a->speed, t)), nz = a->z + fmul(fcos(a->yaw), fmul(a->speed, t));
    fix vy = up || wet ? clampi((after ? py + FIX_ONE : FIX(floor) + FIX(wet ? 2 : 4)) - a->y, -FIX(3), FIX(3)) : -FIX_FRAC(24, 10);
    if (its_place(a, w, nx, a->y, nz))
        a->x = nx, a->z = nz;
    else if (up)
        vy = FIX(3), a->want = a->dodge_ms ? a->want : (a->yaw + (rnd(z) & 1 ? DEG(75) : -DEG(75))) & ANGLE_MASK, a->dodge_ms = a->dodge_ms ? a->dodge_ms : 700;
    const fix ny = a->y + fmul(vy, t);
    if (its_place(a, w, a->x, ny, a->z))
        a->y = ny;
    else if (vy < 0 && !block_liquid(world_get(w, FLOOR(a->x), FLOOR(ny), FLOOR(a->z))))
        a->y = feet(w, FLOOR(a->x), FLOOR(ny) + 1, FLOOR(a->z)), a->going = up && !after, a->gait = a->going ? FIX_ONE : 0, a->speed = 0;
}

/* A bee: from its nest to a flower near by, a while at it, and home with the pollen; at night and in the rain it
 * goes in. Cross, it is after you, and dies of its own sting. */
static void buzz(Animals *z, Animal *a, const World *w, fix px, fix py, fix pz, int dt)
{
    const fix t = FIX_FRAC(dt, 1000);
    const int in = z->night || z->wet, cross = a->cross_ms > 0 && z->hunted;
    const fix dx = size_of(a->x - px), dz = size_of(a->z - pz), d = dx > dz ? dx : dz;
    fix gx = a->x, gy = a->y, gz = a->z, fast = FIX_FRAC(22, 10);
    int aim = 1;
    if (!cross && a->look == 2)
        a->look = 0;
    a->dodge_ms = a->dodge_ms > dt ? a->dodge_ms - dt : 0;
    if (cross) {
        a->look = 2, a->going = 0, gx = px, gy = py + FIX_ONE, gz = pz, fast = FIX_FRAC(50, 10);
        if (d < FIX_FRAC(9, 10) && size_of(a->y - gy) < FIX_FRAC(13, 10) && !a->bite_ms && !z->bites)
            a->bite_ms = 2000, z->bites = 2, z->biter = (int)(a - z->a), a->dying_ms = ANIMAL_DYING_MS;
    } else if (a->fed_ms > 0) {
        gx = px, gy = py + FIX_FRAC(14, 10), gz = pz, fast = d > FIX(4) ? FIX(4) : fast, aim = d > FIX(2);
    } else if (a->spot && (in || a->look == 1)) {
        gx = FIX(a->px) + FIX_ONE / 2, gy = FIX(a->py) + FIX_ONE / 5, gz = FIX(a->pz) + FIX_ONE / 2, fast = FIX(3);
        if (size_of(gx - a->x) < FIX_FRAC(13, 10) && size_of(gz - a->z) < FIX_FRAC(13, 10) && size_of(gy - a->y) < FIX_ONE && !(a->look == 1 && z->honey)) {
            if (a->look == 1)
                z->honey = 1, z->hon_x = a->px, z->hon_y = a->py, z->hon_z = a->pz;
            a->look = 0, a->wait_ms = rnd_in(z, 50000, 100000), a->alive = !in;
            return;
        }
    } else if (in) {
        a->alive = 0;                                   /* (its nest is gone) */
        return;
    } else if (a->going) {
        gx = FIX(a->nx) + FIX_ONE / 2, gy = FIX(a->home) + FIX_ONE * 5 / 8, gz = FIX(a->nz) + FIX_ONE / 2;
        if (size_of(gx - a->x) < FIX_ONE / 2 && size_of(gz - a->z) < FIX_ONE / 2 && size_of(gy - a->y) < FIX_ONE) {
            a->walk_ms += dt, aim = 0;
            if (a->walk_ms > 7000)
                a->look = 1, a->going = 0, a->walk_ms = 0;
        } else if ((a->greet_ms += dt) > 15000) {       /* (it can't get there) */
            a->going = 0;
        }
        if (!shape_flower(world_get(w, a->nx, a->home, a->nz)))
            a->going = 0;
    } else {                                            /* about the nest, with an eye for flowers */
        for (int k = 0; k < 2 && !a->wait_ms; k++) {
            const int x = FLOOR(a->x) + rnd_in(z, -7, 7), zz = FLOOR(a->z) + rnd_in(z, -7, 7), y = FLOOR(a->y) + rnd_in(z, -6, 1);
            if (y > 0 && world_loaded(w, x, zz) && shape_flower(world_get(w, x, y, zz))) {
                a->going = 1, a->nx = x, a->home = (uint8_t)y, a->nz = zz, a->walk_ms = a->greet_ms = 0;
                break;
            }
        }
        if ((a->walk_ms -= dt) <= 0) {
            a->walk_ms = rnd_in(z, 600, 2200), a->want = (a->yaw + rnd_in(z, -DEG(110), DEG(110))) & ANGLE_MASK;
            a->hop_v = FIX_FRAC(rnd_in(z, -10, 10), 16);
            if (a->spot && (size_of(a->x - FIX(a->px)) > FIX(9) || size_of(a->z - FIX(a->pz)) > FIX(9)))
                a->want = heading(FIX(a->px) - a->x, FIX(a->pz) - a->z);
            if (a->spot && size_of(a->y - FIX(a->py)) > FIX(4))
                a->hop_v = a->y < FIX(a->py) ? FIX_ONE : -FIX_ONE;
        }
        gy = a->y + a->hop_v, aim = 0, gx = a->x + fsin(a->want), gz = a->z + fcos(a->want), fast = FIX_FRAC(14, 10);
        aim = !a->dodge_ms;
    }
    if (aim && !a->dodge_ms)
        a->want = heading(gx - a->x, gz - a->z);
    a->yaw = (a->want - ease_to(turn_to(a->yaw, a->want), 0, MOVES[A_BEE].turn, dt)) & ANGLE_MASK;
    a->speed = toward(a->speed, aim ? size_of(turn_to(a->yaw, a->want)) > DEG(70) ? FIX_ONE / 2 : fast : 0, 8 * t);
    const fix nx = a->x + fmul(fsin(a->yaw), fmul(a->speed, t)), nz = a->z + fmul(fcos(a->yaw), fmul(a->speed, t));
    fix vy = clampi((gy - a->y) * 2, -FIX(2), FIX(2));
    if (its_place(a, w, nx, a->y, nz)) {
        a->x = nx, a->z = nz;
    } else {                                            /* over it, or round it */
        vy = FIX_FRAC(22, 10);
        if (!a->dodge_ms)
            a->want = (a->yaw + (rnd(z) & 1 ? DEG(70) : -DEG(70))) & ANGLE_MASK, a->dodge_ms = 500;
    }
    const fix ny = a->y + fmul(vy, t);
    if (its_place(a, w, a->x, ny, a->z))
        a->y = ny;
    a->gait = FIX_ONE, a->stride = (a->stride + dt * 23) & ANGLE_MASK, a->act = 0, a->head = 0;
    a->rise = fsin(a->stride / 4) / 14;
}

void animals_cross(Animals *z, int i, int ms)
{
    Animal *const a = &z->a[i];
    if (a->alive && !a->dying_ms && !a->baby_ms && (a->kind == A_BEE || a->kind == A_BEAR))
        a->cross_ms = ms, a->flee_ms = a->fed_ms = 0;
}

/* The white bear: it lets you be, but not near its cub, and not once you struck it. */
static void guards_cub(Animals *z, Animal *a, fix px, fix py, fix pz)
{
    const fix dx = size_of(a->x - px), dz = size_of(a->z - pz), d = dx > dz ? dx : dz;
    if (a->baby_ms || !z->hunted) {
        a->cross_ms = 0;
        return;
    }
    for (int i = 0; i < ANIMALS_MAX && d < FIX(7) && !z->hush; i++) {
        const Animal *const o = &z->a[i];
        if (o->alive && o->kind == A_BEAR && o->baby_ms && size_of(o->x - a->x) < FIX(9) && size_of(o->z - a->z) < FIX(9) && size_of(o->x - px) < FIX(5) && size_of(o->z - pz) < FIX(5))
            a->cross_ms = a->cross_ms > 5000 ? a->cross_ms : 5000;
    }
    if (a->cross_ms <= 0)
        return;
    a->chase_ms = 300, a->cx = px, a->cz = pz;
    if (d < FIX_FRAC(17, 10) && size_of(a->y - py) < FIX_FRAC(3, 2) && !a->bite_ms && !z->bites)
        a->bite_ms = 1100, z->bites = 6, z->biter = (int)(a - z->a);
}

/* A shellback with eggs, on sand: there they are. Else its way is to some sand. */
static void lays(Animals *z, Animal *a, const World *w, int dt)
{
    const int x = FLOOR(a->x), y = FLOOR(a->y + FIX_ONE / 4), zz = FLOOR(a->z), on = world_get(w, x, y - 1, zz);
    if (on == B_SAND || on == B_RED_SAND) {
        if (!z->laid && world_get(w, x, y, zz) == B_AIR && (int)(rnd(z) % 3000u) < dt)
            z->laid = 1, z->laid_x = x, z->laid_y = y, z->laid_z = zz, a->eggs = 0;
        return;
    }
    if (a->dodge_ms || (int)(rnd(z) % 1000u) >= dt)
        return;
    for (int k = 0; k < 12; k++) {
        const int sx = x + rnd_in(z, -12, 12), sz = zz + rnd_in(z, -12, 12), sy = stand_at(w, sx, sz, y + 3, y - 3);
        const Block s = sy > 0 ? world_get(w, sx, sy - 1, sz) : B_AIR;
        if (s == B_SAND || s == B_RED_SAND) {
            a->want = heading(FIX(sx - x), FIX(sz - zz)), a->walk_ms = 4000;
            return;
        }
    }
}

/* The wild fox: away from you, unless you sneak or have just fed it; and after the wild chickens. */
static void prowl(Animals *z, Animal *a, fix px, fix pz)
{
    const fix dx = size_of(a->x - px), dz = size_of(a->z - pz);
    if (!a->tame && a->fed_ms <= 0 && !z->hush && dx < FIX(7) && dz < FIX(7) && !a->tied)
        a->flee_ms = a->flee_ms > 700 ? a->flee_ms : 700;
    if (a->tame || a->flee_ms > 0 || a->baby_ms || a->tied)
        return;
    int at = -1;
    fix best = FIX(9);
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *o = &z->a[i];
        const fix ox = size_of(o->x - a->x), oz = size_of(o->z - a->z), d = ox > oz ? ox : oz;
        if (o->alive && o->kind == A_CHICKEN && !o->kept && !o->dying_ms && o->realm == a->realm && d < best && size_of(o->y - a->y) < FIX(3))
            best = d, at = i;
    }
    if (at < 0)
        return;
    a->chase_ms = 400, a->cx = z->a[at].x, a->cz = z->a[at].z;
    if (best < FIX_FRAC(12, 10) && !a->bite_ms) {
        a->bite_ms = 1000, z->a[at].hit_ms = 260, z->a[at].hp -= 2;
        if (z->a[at].hp <= 0)
            z->a[at].dying_ms = ANIMAL_DYING_MS, a->fed_ms = 0;
        else
            animals_scare(z, at, a->x, a->z);
    }
}

/* Fish round you while you swim: a few cod, or salmon where it is cold and in rivers' upper parts. */
static void school(Animals *z, const World *w, fix px, fix py, fix pz)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += z->a[i].alive && animal_fish(z->a[i].kind);
    if (n >= 3 || w->hand_built)
        return;
    const int ang = rnd_in(z, 0, ANGLE_STEPS - 1), d = rnd_in(z, 8, 18), r = worldgen_region(w->seed, FLOOR(px), FLOOR(pz));
    const int kind = r == REGION_COLD || r == REGION_HIGHLANDS || r == REGION_PALE_WOODS || rnd(z) % 5u == 0 ? A_SALMON : A_COD;
    const Animal like = {.kind = (uint8_t)kind};
    const fix x = px + fsin(ang) * d, zz = pz + fcos(ang) * d;
    for (int y = SEA_LEVEL - 1; y > SEA_LEVEL - 14 && y > 2; y--) {
        if (size_of(FIX(y) - py) > FIX(8) || !its_place(&like, w, x, FIX(y), zz) || (rnd(z) % 3u && its_place(&like, w, x, FIX(y - 1), zz)))
            continue;
        for (int k = 0; k < 4 && n < 4; k++) {
            const fix fx = x + FIX_FRAC(rnd_in(z, -12, 12), 10) * (k > 0), fz = zz + FIX_FRAC(rnd_in(z, -12, 12), 10) * (k > 0), fy = FIX(y) + FIX_FRAC(rnd_in(z, 0, 4), 10);
            if (its_place(&like, w, fx, fy, fz) && animals_put(z, kind, fx, fy, fz, ang) >= 0)
                n++;
        }
        return;
    }
}

/* A squid in deep water near you, or a bat in the dark of a cave; in the lakes of the Deeps the
 * squid glow, and where it is green there are newts. */
static void try_depths(Animals *z, const World *w, fix px, fix py, fix pz)
{
    const int cave = world_underground(w, FLOOR(px), FLOOR(py) + 1, FLOOR(pz)), wet = cave && w->realm == REALM_DEEPS && rnd(z) % 3u;
    const int kind = !cave ? A_SQUID : !wet ? A_BAT : worldgen_under(w->seed, FLOOR(px), FLOOR(pz)) == UNDER_LUSH ? A_NEWT : A_SQUID;
    int n = 0;
    if (!cave && w->realm == REALM_SURFACE && world_get(w, FLOOR(px), FLOOR(py + FIX_ONE / 2), FLOOR(pz)) == B_WATER && rnd(z) % 4u) {
        school(z, w, px, py, pz);                            /* (you are in the water: fish) */
        return;
    }
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += z->a[i].alive && z->a[i].kind == kind;
    if (n >= 2 || (w->realm != REALM_SURFACE && w->realm != REALM_DEEPS) || w->hand_built)
        return;
    const int ang = rnd_in(z, 0, ANGLE_STEPS - 1), d = rnd_in(z, cave ? 7 : 12, cave ? 16 : 30);
    const Animal like = {.kind = (uint8_t)kind};
    const fix x = FIX(FLOOR(px + fsin(ang) * d)) + FIX_ONE / 2, zz = FIX(FLOOR(pz + fcos(ang) * d)) + FIX_ONE / 2;
    for (int y = FLOOR(py) + 3; y > FLOOR(py) - 9 && y > 2; y--)
        if (its_place(&like, w, x, FIX(y), zz) && its_place(&like, w, x, FIX(y + 1), zz) &&
            world_underground(w, FLOOR(x), y + 1, FLOOR(zz)) == cave) {
            const int i = animals_put(z, kind, x, FIX(y), zz, ang);
            if (i >= 0)
                z->a[i].look = (uint8_t)(kind == A_SQUID && cave);
            return;
        }
}

/* What one gets from its parents, or by chance: three throws make a middling one likelier than a very good one. */
static int thrown_dice(Animals *z, int lo, int hi)
{
    return lo + (rnd_in(z, 0, hi - lo) + rnd_in(z, 0, hi - lo) + rnd_in(z, 0, hi - lo)) / 3;
}

void animals_horse(Animals *z, int i, const Animal *like)
{
    Animal *const a = &z->a[i];
    const int coat = like ? like->look % 7 : (int)(rnd(z) % 7u);
    a->look = (uint8_t)(a->kind == A_HORSE ? coat + 7 * (rnd(z) % 3u) : 0);
    a->whole = (uint8_t)thrown_dice(z, 15, 30), a->hp = a->whole;
    a->pace = (uint8_t)(a->kind == A_HORSE ? thrown_dice(z, 48, 145) : 75), a->leap = (uint8_t)(a->kind == A_HORSE ? thrown_dice(z, 12, 50) : 15);
}

/* A herd of two to four (a donkey or two), one coat among them, now and then a foal. */
static void herd(Animals *z, const World *w, int kind, int x, int y, int zz)
{
    int most = kind == A_HORSE ? rnd_in(z, 2, 4) : rnd_in(z, 1, 2), first = -1;
    most = most < WILD_MOST - wild_count(z) ? most : WILD_MOST - wild_count(z);
    for (int k = 0; k < most; k++) {
        const int hx = x + (k & 1 ? 3 : 0), hz = zz + (k & 2 ? 3 : 0), hy = stand_at(w, hx, hz, y + 3, y - 3);
        const int i = hy < 0 ? -1 : animals_put(z, kind, FIX(hx) + FIX_ONE / 2, FIX(hy), FIX(hz) + FIX_ONE / 2, (int)(rnd(z) & ANGLE_MASK));
        if (i < 0)
            continue;
        animals_horse(z, i, first >= 0 ? &z->a[first] : 0);
        first = first < 0 ? i : first;
        if (k && rnd(z) % 5u == 0)
            z->a[i].baby_ms = BABY_MS;
    }
}

/* A foal: of the one or the other in its looks (now and then of neither), and in the rest between the two and chance. */
static void foal(Animals *z, Animal *f, const Animal *a, const Animal *b)
{
    animals_horse(z, (int)(f - z->a), 0);
    const uint32_t r = rnd(z);
    if (f->kind == A_HORSE) {
        const int coat = r % 9u < 4 ? a->look % 7 : r % 9u < 8 ? b->look % 7 : f->look % 7;
        const int mark = (r >> 8) % 5u < 2 ? a->look / 7 : (r >> 8) % 5u < 4 ? b->look / 7 : f->look / 7;
        f->look = (uint8_t)(coat + 7 * mark);
        f->pace = (uint8_t)((a->pace + b->pace + f->pace) / 3), f->leap = (uint8_t)((a->leap + b->leap + f->leap) / 3);
    }
    f->whole = (uint8_t)((a->whole + b->whole + f->whole) / 3), f->hp = f->whole;
    f->tame = 1, f->temper = 100;
}

/* A wader on the lava of the Ember, up to three of them. */
static void try_wader(Animals *z, const World *w, fix px, fix py, fix pz)
{
    if (animals_of(z, A_WADER) >= 3 || w->hand_built)
        return;
    const int ang = rnd_in(z, 0, ANGLE_STEPS - 1), d = rnd_in(z, 14, 36), x = FLOOR(px + fsin(ang) * d), zz = FLOOR(pz + fcos(ang) * d);
    const int y = wade_at(w, x, zz, FLOOR(py) + 8, FLOOR(py) - 26);
    if (y > 0 && world_get(w, x, y - 1, zz) == B_LAVA)
        animals_put(z, A_WADER, FIX(x) + FIX_ONE / 2, feet(w, x, y, zz), FIX(zz) + FIX_ONE / 2, ang);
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
        const uint32_t r = rnd(z);
        kind = HERD[r % sizeof HERD];
        /* and horses: one time in seven, on the savanna in three; donkeys rarer, and alone or two */
        const int region = worldgen_region(w->seed, x, zz), dry = region == REGION_SAVANNA;
        if (region == REGION_RAINFOREST && (r >> 8) % 3u == 0)
            kind = (r >> 12) % 3u ? A_PARROT : A_FROG;
        else if ((region == REGION_COLD || region == REGION_HIGHLANDS || region == REGION_AUTUMN || region == REGION_PALE_WOODS) && (r >> 8) % 5u == 0)
            kind = A_FOX;
        else if (region == REGION_MARSH && (r >> 8) % 3u == 0)
            kind = A_FROG;
        if ((dry || region == REGION_TEMPERATE || region == REGION_MEADOW) && (r >> 8) % (dry ? 3u : 7u) == 0) {
            herd(z, w, (r >> 12) % 6u ? A_HORSE : A_DONKEY, x, y, zz);
            return;
        }
    }
    const Block on = world_get(w, x, y - 1, zz);
    if ((on == B_MUD || on == B_PEAT) && rnd(z) % 3u)
        kind = A_FROG;
    /* shellbacks keep near water: some within 6 blocks */
    if (kind == A_SHELLBACK) {
        int wet = 0;
        for (int dx = -6; dx <= 6 && !wet; dx += 3)
            for (int dz = -6; dz <= 6 && !wet; dz += 3)
                wet = world_get(w, x + dx, y - 1, zz + dz) == B_WATER ||
                      world_get(w, x + dx, y - 2, zz + dz) == B_WATER;
        if (!wet && on != B_SAND)
            return;
        kind = wet ? kind : A_TUMBLER;
    }
    const int snow = kind == A_WOLF && (on == B_SNOW || on == B_PACKED_SNOW);
    const uint32_t cold = rnd(z) % 10u;
    kind = !snow ? kind : cold < 3 ? A_FOX : cold < 5 ? A_BEAR : cold < 7 ? A_TUMBLER : kind;
    const int i = animals_put(z, kind, FIX(x) + FIX_ONE / 2, FIX(y), FIX(zz) + FIX_ONE / 2, (int)(rnd(z) & ANGLE_MASK));
    if (i >= 0)
        z->a[i].look = (uint8_t)(kind == A_PARROT ? rnd(z) % PET_LOOKS_PARROT : kind == A_FOX ? (uint32_t)snow : kind == A_TUMBLER ? snow ? 1 : on == B_SAND || on == B_RED_SAND || on == B_DRY_GRASS ? 2 : 0
                                 : kind == A_FROG && on == B_GRASS && worldgen_region(w->seed, x, zz) == REGION_RAINFOREST);
    if (i >= 0 && kind == A_BEAR && cold & 1) {        /* with a cub */
        const int c = wild_count(z) < WILD_MOST ? animals_put(z, kind, FIX(x) + FIX_ONE / 2, FIX(y), FIX(zz) + FIX_ONE / 2, z->a[i].yaw) : -1;
        if (c >= 0)
            z->a[c].baby_ms = BABY_MS;
    }
}

/* would (nx, nz) bring it closer to another animal it is already touching, or to you? */
static int crowded(const Animals *z, const Animal *a, fix nx, fix nz, fix px, fix pz)
{
    for (int i = -1; i < ANIMALS_MAX; i++) {
        const Animal *o = i < 0 ? 0 : &z->a[i];
        if (o && (o == a || !o->alive || o->realm != a->realm || o->dying_ms || o->ridden || o->perch))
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
    const int y = a->kind == A_WADER ? wade_at(w, FLOOR(nx), FLOOR(nz), fy + 1, fy - 2) : stand_at(w, FLOOR(nx), FLOOR(nz), fy + 1, fy - 2);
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
    const int in = (z->night || z->alarm) && a->kind == A_FOLK;           /* (the guard stays out) */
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

/* how far one on a lead is from who or what holds it */
static fix led_far(const Animal *a, fix px, fix pz)
{
    const fix dx = size_of(a->x - (a->tied == TIED_YOU ? px : FIX(a->px) + FIX_ONE / 2)), dz = size_of(a->z - (a->tied == TIED_YOU ? pz : FIX(a->pz) + FIX_ONE / 2));
    return dx > dz ? dx : dz;
}

static void step(Animals *z, Animal *a, const World *w, fix px, fix pz, int dt)
{
    const fix t = FIX_FRAC(dt, 1000);
    const fix dx = size_of(a->x - px), dz = size_of(a->z - pz);
    const int near = dx <= FIX(3) && dz <= FIX(3);
    const int hidden = a->kind == A_SHELLBACK && a->flee_ms > FLEE_MS - TUCK_MS;
    const Animal *const mate = mate_of(z, a);
    fix fast = 0;                       /* the speed it would like */
    int turn = MOVES[a->kind].turn;
    a->dodge_ms = a->dodge_ms > dt ? a->dodge_ms - dt : 0;
    const int pet = animal_pet(a);
    if (a->kind == A_FOX)
        prowl(z, a, px, pz);
    else if (a->eggs)
        lays(z, a, w, dt);
    const int chase = a->chase_ms > 0 && !a->sits, flee = a->flee_ms > 0;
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
        fast = hidden ? 0 : animal_horse(a->kind) ? FIX(6) : FLEE_SPEED, turn = hidden ? 0 : turn * 3;
    } else if (mate) {
        if (!a->dodge_ms)
            a->want = heading(mate->x - a->x, mate->z - a->z);
        fast = WALK_SPEED * 3 / 2;
    } else if (a->tied && led_far(a, px, pz) > FIX(a->tied == TIED_YOU ? 3 : 5)) {
        if (!a->dodge_ms)                              /* on a lead, and it is taut */
            a->want = a->tied == TIED_YOU ? heading(px - a->x, pz - a->z) : heading(FIX(a->px) + FIX_ONE / 2 - a->x, FIX(a->pz) + FIX_ONE / 2 - a->z);
        fast = led_far(a, px, pz) > FIX(5) ? FIX_FRAC(56, 10) : WALK_SPEED * 2;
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
    if (hops(a->kind)) {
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

void animals_throw(Animals *z, int i, fix vx, fix vy, fix vz)
{
    Animal *const a = &z->a[i];
    if (!a->alive || a->dying_ms || animal_drifts(a->kind) || a->kind == A_GUARD)
        return;
    a->rides = 0;
    a->tx = vx, a->ty = vy, a->tz = vz, a->air = 1, a->speed = 0, a->hop_ms = 0, a->hop_v = a->hop_h = 0;
}

/* Through the air, down to the ground or into the water. */
static void thrown(Animal *a, const World *w, int dt)
{
    const fix t = FIX_FRAC(dt, 1000);
    a->ty = a->ty - 20 * t < -FIX(18) ? -FIX(18) : a->ty - 20 * t;
    const int y = FLOOR(a->y + FIX_ONE / 8);
    const fix nx = a->x + fmul(a->tx, t), nz = a->z + fmul(a->tz, t);
    if (world_loaded(w, FLOOR(nx), FLOOR(a->z)) && !block_solid(world_get(w, FLOOR(nx), y, FLOOR(a->z))))
        a->x = nx;
    else
        a->tx = 0;
    if (world_loaded(w, FLOOR(a->x), FLOOR(nz)) && !block_solid(world_get(w, FLOOR(a->x), y, FLOOR(nz))))
        a->z = nz;
    else
        a->tz = 0;
    const int x = FLOOR(a->x), z = FLOOR(a->z);
    const fix ny = a->y + fmul(a->ty, t);
    const Block in = world_get(w, x, FLOOR(a->ty > 0 ? ny + FIX_ONE : ny), z);
    if (a->ty > 0) {
        if (block_solid(in))
            a->ty = 0;
        else
            a->y = ny;
    } else if (ny < FIX(1) || block_solid(in) || block_liquid(in)) {
        a->y = block_solid(in) ? feet(w, x, FLOOR(ny) + 1, z) : FIX(FLOOR(ny)), a->air = 0;
    } else {
        a->y = ny;
    }
}

void animals_update(Animals *z, const World *w, fix px, fix py, fix pz, int player_yaw,
                    int dt_ms)
{
    z->realm = (uint8_t)w->realm, z->born = z->loose = z->shed = z->honey = z->laid = z->bites = 0;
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
        /* a lead only reaches so far, and to a post only as long as that stands */
        if (a->tied && (a->tied == TIED_YOU ? a->realm != w->realm || led_far(a, px, pz) > FIX(11)
                                            : !far && a->realm == w->realm && (led_far(a, px, pz) > FIX(11) || world_get(w, a->px, a->py, a->pz) != S_FENCE)))
            a->tied = 0, z->loose++;
        if (a->kept) {
            if (far || a->realm != w->realm)
                continue;               /* it waits where it is */
            if (animal_pet(a) && !a->sits && !a->perch && !a->baby_ms && (size_of(dx) > FIX(14) || size_of(dz) > FIX(14))) {
                /* left behind: there it is, at your heels */
                const int ang = player_yaw + DEG(180) + rnd_in(z, -DEG(70), DEG(70));
                const fix hx = px + fsin(ang) * 3, hz = pz + fcos(ang) * 3;
                const int y = stand_at(w, FLOOR(hx), FLOOR(hz), FLOOR(py) + 2, FLOOR(py) - 3);
                if (y >= 0)
                    a->x = hx, a->z = hz, a->y = feet(w, FLOOR(hx), y, FLOOR(hz)), a->rise = 0, a->speed = 0;
            }
        } else if (far || w->realm == REALM_HOLLOW) {
            a->alive = 0;               /* left behind (or up there) */
            continue;
        } else {
            a->realm = (uint8_t)w->realm;
        }
        const int young = a->baby_ms;
        a->baby_ms -= a->baby_ms > dt_ms ? dt_ms : a->baby_ms;
        if (young && !a->baby_ms && a->kind == A_SHELLBACK)
            z->shed++, z->sx = a->x, z->sy = a->y, z->sz = a->z;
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
        if (animal_drifts(a->kind)) {
            drift_about(z, a, w, dt_ms);
            continue;
        }
        if (a->rides || a->ridden || a->perch)
            continue;
        if (a->air) {
            thrown(a, w, dt_ms);
            continue;
        }
        if (a->kind == A_PARROT) {
            flutter(z, a, w, px, py, pz, dt_ms);
            continue;
        }
        a->cross_ms = a->cross_ms > dt_ms ? a->cross_ms - dt_ms : 0;
        if (a->kind == A_BEE) {
            buzz(z, a, w, px, py, pz, dt_ms);
            continue;
        }
        if (a->kind == A_BEAR)
            guards_cub(z, a, px, py, pz);
        if (a->kind == A_WADER)         /* off the lava it is cold */
            a->look = world_get(w, FLOOR(a->x), FLOOR(a->y - FIX_ONE / 16), FLOOR(a->z)) != B_LAVA;
        step(z, a, w, px, pz, dt_ms);
        Animal *const o = mate_of(z, a);
        if (o && size_of(o->x - a->x) < FIX_FRAC(14, 10) && size_of(o->z - a->z) < FIX_FRAC(14, 10)) {
            if (a->kind == A_SHELLBACK) {               /* (no young: eggs, and she looks for sand) */
                a->love_ms = o->love_ms = 0, a->wait_ms = o->wait_ms = BREED_WAIT_MS, a->eggs = 1;
                continue;
            }
            const int k = animals_kept(z) < KEPT_MOST ? animals_put(z, a->kind, a->x, a->y, a->z, a->yaw) : -1;
            a->love_ms = o->love_ms = 0, a->wait_ms = o->wait_ms = BREED_WAIT_MS;
            if (k >= 0) {
                z->a[k].kept = 1, z->a[k].baby_ms = BABY_MS;
                if (animal_horse(a->kind))
                    foal(z, &z->a[k], a, o);
                else
                    z->a[k].look = rnd(z) & 1 ? a->look : o->look;
                if (a->kind == A_WOLF || a->kind == A_CAT || a->kind == A_FOX)
                    animals_won(&z->a[k]), z->a[k].collar = a->collar;
                z->born++, z->bx = a->x, z->by = a->y, z->bz = a->z;
            }
        }
    }
    z->spawn_ms += dt_ms;
    if (z->spawn_ms >= SPAWN_EVERY_MS) {
        z->spawn_ms = 0;
        const int village = folk_spawn(z, w, px, pz, player_yaw);
        if (wild_count(z) < (w->realm == REALM_HOLLOW ? 4 : village ? WILD_MOST - FOLK_MOST : WILD_MOST))
            w->realm == REALM_EMBER ? try_wader(z, w, px, py, pz) : rnd(z) % 4u ? try_spawn(z, w, px, py, pz, player_yaw) : try_depths(z, w, px, py, pz);
    }
}

void animals_won(Animal *a)
{
    a->kept = a->tame = 1;
    if (a->kind == A_WOLF)
        a->whole = 40, a->hp = 40;
}

int animals_feed(Animals *z, int i, int item)
{
    Animal *a = &z->a[i];
    if (!a->alive || a->dying_ms || !animal_likes(a->kind, item))
        return 0;
    if ((a->kind == A_WOLF || a->kind == A_CAT || a->kind == A_PARROT) && !a->kept) {      /* to be won over: one time in three */
        if ((a->kind == A_WOLF && item != I_BONES) || animals_kept(z) >= KEPT_MOST)
            return 0;
        if (rnd(z) % 3u) {
            a->act = ACT_SNIFF, a->act_ms = 0, a->act_len = 1000;
            return 2;
        }
        animals_won(a);
        a->heart_ms = HEART_MS, a->flee_ms = 0;
        z->fed_total++;
        return 1;
    }
    if (a->kind == A_WOLF && item == I_BONES)
        return 0;
    if (animal_pet(a) && (a->hp < a->whole || a->kind == A_PARROT)) {      /* hurt: it mends first (a parrot has no young) */
        if (a->hp >= a->whole)
            return 0;
        a->hp += 2 * item_food(item) > 2 ? 2 * item_food(item) : 2, a->hp = a->hp < a->whole ? a->hp : a->whole;
        a->heart_ms = HEART_MS, a->act = ACT_SNIFF, a->act_ms = 0, a->act_len = 1000;
        z->fed_total++;
        return 1;
    }
    if (animal_horse(a->kind)) {        /* it mends, trusts you more, and grows; golden apples do more */
        const int gold = item == I_GOLD_APPLE, better = gold ? 10 : item == B_HAY ? 20 : item == I_APPLE ? 3 : item == B_WHEAT ? 2 : 1;
        const int love = gold && a->tame && !a->baby_ms && !a->wait_ms && !a->love_ms;
        if (a->hp >= a->whole && a->tame && !a->baby_ms && !love)
            return 0;
        a->hp = a->hp + better < a->whole ? a->hp + better : a->whole;
        a->temper = a->tame ? 100 : (uint8_t)(a->temper + (gold ? 10 : 3) < 100 ? a->temper + (gold ? 10 : 3) : 100);
        a->baby_ms -= a->baby_ms > BABY_MS / 12 * better / 2 ? BABY_MS / 12 * better / 2 : a->baby_ms;
        a->love_ms = love ? LOVE_MS : a->love_ms;
        a->fed_ms = 8000, a->heart_ms = HEART_MS, a->flee_ms = 0, a->act = ACT_SNIFF, a->act_ms = 0, a->act_len = 1000;
        z->fed_total++;
        return 1;
    }
    if (a->kind != A_FOLK && a->kind != A_BEE) {
        if (animals_kept(z) < KEPT_MOST)
            a->kept = 1;                /* yours from now on */
        if (a->baby_ms)
            a->baby_ms = a->baby_ms > BABY_MS / 6 ? a->baby_ms - BABY_MS / 6 : 0;     /* grows sooner */
        else if (!a->wait_ms)
            a->love_ms = LOVE_MS;
    }
    a->fed_ms = ANIMAL_FED_MS, a->heart_ms = HEART_MS, a->flee_ms = 0;
    if (hops(a->kind))
        a->joy = 2;
    else
        a->act = ACT_SNIFF, a->act_ms = 0, a->act_len = 1000;
    z->fed_total++;
    return 1;
}

int animals_led(const Animals *z)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += z->a[i].alive && z->a[i].tied == TIED_YOU;
    return n;
}

int animals_lead(Animals *z, int i)
{
    Animal *a = &z->a[i];
    if (!a->alive || a->dying_ms || a->tied || animal_drifts(a->kind) || animal_folk(a->kind) || a->kind == A_GUARD || a->kind == A_PARROT || a->kind == A_BEE || a->kind == A_BEAR || (!a->kept && animals_kept(z) >= KEPT_MOST))
        return 0;
    a->kept = 1, a->tied = TIED_YOU, a->flee_ms = 0, a->sits = 0;
    return 1;
}

int animals_unlead(Animals *z, int i)
{
    const int was = z->a[i].tied != 0;
    z->a[i].tied = 0;
    return was;
}

int animals_tie(Animals *z, int x, int y, int z_)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *a = &z->a[i];
        if (a->alive && a->tied == TIED_YOU)
            a->tied = TIED_POST, a->px = x, a->py = y, a->pz = z_, n++;
    }
    return n;
}

int animals_tell(Animals *z, int i)
{
    Animal *a = &z->a[i];
    if (!a->alive || !animal_pet(a))
        return -1;
    a->chase_ms = 0;
    return a->sits = !a->sits;
}

int animal_fights(const Animal *a)
{
    return a->alive && !a->dying_ms && !a->baby_ms && (((a->kind == A_WOLF || a->kind == A_FOX) && animal_pet(a) && !a->sits) || a->kind == A_GUARD);
}

void animals_scare(Animals *z, int i, fix px, fix pz)
{
    Animal *a = &z->a[i];
    a->flee_ms = FLEE_MS, a->fed_ms = 0, a->joy = 0, a->dodge_ms = 0;
    a->want = heading(a->x - px, a->z - pz);
    if (hops(a->kind)) {                /* a start: straight up, turning in the air */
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
    if (!animal_fights(a) && ((a->kind != A_BEE && a->kind != A_BEAR) || a->baby_ms || !z->hunted))              /* (yours that fight stand their ground) */
        animals_scare(z, i, px, pz);
    a->love_ms = 0, a->sits = 0;
    if (animal_folk(a->kind) || a->kind == A_GUARD)
        return 0;
    a->hit_ms = 260;
    for (int k = 0; k < ANIMALS_MAX && z->hunted && (a->kind == A_BEE || a->kind == A_BEAR); k++)      /* all of them that see it */
        if (z->a[k].kind == a->kind && size_of(z->a[k].x - a->x) < FIX(10) && size_of(z->a[k].z - a->z) < FIX(10) && z->a[k].look != 1)
            animals_cross(z, k, 25000);
    if (a->plate) {                     /* its armour takes it, all of it, while there is any */
        a->plate -= points < a->plate ? points : a->plate;
        return 0;
    }
    a->hp -= a->clad ? (points * (100 - 4 * (a->clad == 1 ? 5 : a->clad == 2 ? 7 : 11)) + 99) / 100 : points;
    if (a->hp > 0)
        return 0;
    a->dying_ms = ANIMAL_DYING_MS;
    *left = (Left){{0, 0}, {0, 0}, 0};
    if (a->baby_ms)
        return 1;
    static const struct { Item item[2]; uint8_t least[2], most[2]; } LEAVES[A_KINDS] = {
        [A_TUMBLER] = {{I_LEATHER, 0}, {0, 0}, {1, 0}}, [A_SHELLBACK] = {{B_REEDS, 0}, {0, 0}, {2, 0}},
        [A_COW] = {{I_BEEF, I_LEATHER}, {1, 0}, {3, 2}},
        [A_PIG] = {{I_PORK, 0}, {1, 0}, {3, 0}}, [A_SHEEP] = {{I_MUTTON, B_WOOL}, {1, 1}, {2, 1}},
        [A_CHICKEN] = {{I_CHICKEN, I_FEATHER}, {1, 0}, {1, 2}},
        [A_CAT] = {{I_STRING, 0}, {0, 0}, {2, 0}}, [A_GOAT] = {{I_MUTTON, I_LEATHER}, {1, 0}, {2, 1}},
        [A_SQUID] = {{I_SLIMEBALL, 0}, {1, 0}, {2, 0}},
        [A_COD] = {{I_FISH, 0}, {1, 0}, {1, 0}}, [A_SALMON] = {{I_SALMON, 0}, {1, 0}, {1, 0}},
        [A_HORSE] = {{I_LEATHER, 0}, {0, 0}, {2, 0}}, [A_DONKEY] = {{I_LEATHER, 0}, {0, 0}, {2, 0}},
        [A_BEAR] = {{I_FISH, I_SALMON}, {0, 0}, {2, 1}}, [A_WADER] = {{I_STRING, 0}, {2, 0}, {5, 0}},
        [A_PARROT] = {{I_FEATHER, 0}, {1, 0}, {2, 0}}};    /* (a newt leaves nothing) */
    for (int k = 0; k < 2; k++)
        if (LEAVES[a->kind].item[k] && !(k && a->kind == A_SHEEP && a->shorn_ms)) {
            left->item[k] = LEAVES[a->kind].item[k];
            left->n[k] = (uint8_t)rnd_in(z, LEAVES[a->kind].least[k], LEAVES[a->kind].most[k] + plenty);
        }
    left->xp = rnd_in(z, 1, 3);
    return 1;
}

/* ---- shapes: art/make_creatures.py's, or a texture pack's (textures.h) ---- */

/* what a box moves with */
enum { P_BODY, P_LEFT, P_RIGHT, P_HEART, P_HEAD, P_EARS, P_TAIL,    /* ears turn with the head */
       P_ARM_L, P_ARM_R, P_WING };                                  /* a guard's arms; a bat's wings */

int animal_head_part(const PicPart *p) { return p->part == P_HEAD || p->part == P_EARS; }

static const PicPart HEART[] = {
    {-16, 0, 0, 16, 16, 8, 0, P_HEART, 1, {0}}, {16, 0, 0, 16, 16, 8, 0, P_HEART, 1, {0}}, {0, -16, 0, 16, 16, 8, 0, P_HEART, 1, {0}}};
#define HEARTS 3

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
        /* folk by work and village, yours, shorn */
        const PicModel *pm = pic_animal(a->kind, a->kind == A_FOLK ? folk_look(a->look) : a->kind == A_SHEEP ? a->shorn_ms > 0 : a->kind == A_SQUID || a->kind >= A_BEE || a->kind == A_TUMBLER || a->kind == A_HORSE || a->kind == A_PARROT || a->kind == A_FOX ? a->look
                                       : a->kind == A_DONKEY ? 0 : a->kind == A_CAT ? a->look * 2 + a->kept : a->kept);
        /* and over it what it wears */
        const PicModel *wears[2] = {0, 0};
        if (a->saddle)
            wears[0] = pic_animal_only(a->kind, a->kind == A_HORSE ? 21 : 2);
        if (a->clad || a->pack)
            wears[1] = pic_animal_only(a->kind, a->kind == A_HORSE ? 21 + a->clad : 1);
        if (a->collar)                  /* a dyed collar over its own, and a wolf's armour */
            wears[0] = pic_animal_only(a->kind, (a->kind == A_CAT ? 8 : 2) + a->collar - 1);
        if (a->plate)
            wears[1] = pic_animal_only(A_WOLF, 8);
        /* (armour without holes stands in for the trunk, neck and head under it) */
        const int in = a->kind == A_HORSE && wears[1] && wears[1]->n <= 3 && !((wears[1]->p[0].flags | wears[1]->p[wears[1]->n - 1].flags) & 2) ? wears[1]->n : 0;
        const int n0 = pm->n, n1 = n0 + (wears[0] ? wears[0]->n : 0), n2 = n1 + (wears[1] && !in ? wears[1]->n : 0);
        const fix s = fsin(a->yaw), c = fcos(a->yaw);
        const fix hs = fsin(a->yaw + a->head), hc = fcos(a->yaw + a->head);
        /* all of these in 1/16 */
        const fix neck = FIX(pm->neck), hip = FIX(pm->hip);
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
        const fix wag = animal_fish(a->kind) ? fsin(a->stride * 3) : a->act == ACT_TAIL ? fsin(at * 2) : 0;
        for (int k = 0; k < n2 + (a->heart_ms > 0 ? HEARTS : 0) && n < max; k++) {
            const PicPart *q = k < in ? &wears[1]->p[k] : k < n0 ? &pm->p[k] : k < n1 ? &wears[0]->p[k - n0] : k < n2 ? &wears[1]->p[k - n1] : &HEART[k - n2];
            fix lx = q->x * (FIX_ONE / 16), ly = q->y * (FIX_ONE / 16) + lift, lz = q->z * (FIX_ONE / 16);
            fix ps = s, pc = c;
            int yaw = a->yaw, tilt = 0;
            if (a->sits && a->kind != A_PARROT && q->part != P_HEAD && q->part != P_EARS && q->part != P_HEART && q->z < 0) {
                /* sitting: down on its haunches, the back legs along the ground */
                const int leg = q->part == P_LEFT || q->part == P_RIGHT;
                ly = leg ? FIX_ONE : ly - FIX(3) - FIX_ONE / 2, lz += leg ? FIX(2) : 0;
                tilt = leg ? DEG(90) : q->part == P_BODY ? DEG(22) : 0;
            }
            switch (q->part) {
            case P_ARM_L: case P_ARM_R: {     /* from the shoulder: both up as it strikes */
                const fix hang = FIX(31) - ly;
                tilt = a->bite_ms > 600 ? (int)(fsin((a->bite_ms - 600) * (ANGLE_STEPS / 2) / 400) * DEG(120) >> 16) : (q->part == P_ARM_L ? -legs : legs) / 2;
                ly = FIX(31) - fmul(hang, fcos(tilt & ANGLE_MASK)), lz += fmul(hang, fsin(tilt & ANGLE_MASK));
                break;
            }
            case P_WING: {
                if (a->kind == A_PARROT) {      /* folded at its sides; in the air they open, out and back */
                    const int side = q->x < 0 ? -1 : 1, open = a->going ? DEG(62) + (int)(fsin(a->stride * 3) * DEG(44) >> 16) : 0;
                    if (open)
                        lx += side * fmul(FIX(2), fsin(open & ANGLE_MASK)), lz += FIX(2) - fmul(FIX(2), fcos(open & ANGLE_MASK)), yaw += side * open, tilt = -q->tilt;
                    break;
                }
                if (a->kind == A_BEE) {         /* a blur */
                    tilt = (int)(fsin(a->stride * 2) * DEG(26) >> 16), ly += FIX_ONE / 2;
                    break;
                }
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
                        const fix hang = hip - ly;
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
            b->hx = q->hx * (FIX_ONE / 256), b->hy = q->hy * (FIX_ONE / 256), b->hz = q->hz * (FIX_ONE / 256);
            b->yaw = yaw & ANGLE_MASK;
            const int heart = q->part == P_HEART;
            b->pic = heart ? 0 : q;
            b->r = 250, b->g = 120, b->b = 160, b->glow = q->flags & 1;        /* (a heart; the others have their pictures) */
            b->skin = b->front = 0;
            b->group = (uint8_t)(i + 1), b->tilt = (tilt + q->tilt) & ANGLE_MASK, b->same = 0, b->tint = 0;
            if (size != FIX_ONE && !heart) {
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
        if (!a->alive || a->dying_ms || a->realm != z->realm || a->ridden || a->perch)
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
