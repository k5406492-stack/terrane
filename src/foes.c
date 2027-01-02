#include "foes.h"
#include "brew.h"
#include "worldgen.h"
#include <stdlib.h>
#include "gait.h"
#include "items.h"
#include "textures.h"
#include "village.h"

#define TRY_EVERY_MS 4000                 /* a try at bringing one in */
#define FIRST_WAIT_MS 15000               /* none for so long after you wake or arrive */
#define FAR_OFF FIX(44)                   /* further from you than this they are let go */
#define BAND_OFF FIX(72)                  /* ... or this, one of a band */
#define FORGET_MS 5000                    /* out of sight for so long: it gives up */
#define HIT_MS 260
#define FIRM 4                            /* a blow of so many points (any sword's) stops one in its own, and
                                           * throws it back; a weaker one nudges it and puts it off */
#define DYING_MS 560
#define SHRINK_MS 180                     /* the end of that, for those who topple over first */
/* The woken stonegrim's cry: when it has heard you this long without getting at you, it draws breath, and then
 * it goes through everything as far as this. */
#define CRY_AFTER_MS 6000
#define CRY_WIND_MS 1800
#define CRY_FAR 15
#define CRY_BITES 10
#define BOLT_SPEED FIX(4)                 /* a lurker's */
#define BOLT_MS 9000
#define PULL FIX(20)                      /* gravity for leaps and falls */
#define STONE_PULL FIX(12)

/* how one moves and strikes */
enum { S_BITES, S_LEAPS, S_THROWS, S_BURSTS, S_SHOOTS, S_SWOOPS, S_HOPS, S_SWIMS, S_LURKS };

static const struct {
    const char *name;
    uint8_t style, hp, bite, sees;        /* sees you from so many blocks */
    uint8_t tall, half, hip;    /* in 1/16, before its size */
    uint8_t size;                         /* 1/16: 16 as its boxes say */
    uint8_t weight;                       /* a blow moves it 1/weight as far */
    uint8_t climbs;                       /* blocks at a step */
    uint8_t hold, raise;                  /* its arms, degrees up: after you, drawing back */
    uint8_t undead;                       /* burns up at sunrise (the others crumble) */
    int16_t wind, rest;                   /* ms: drawing back, and until the next */
    fix walk, run;                        /* blocks a second */
    int turn;                             /* angle steps a second */
    Item drop;                            /* what it leaves ... */
    uint8_t least, most;
    Item rare;                            /* ... one time in five this instead */
} KINDS[F_KINDS] = {
#define PACE(w, r) FIX_FRAC(w, 10), FIX_FRAC(r, 10)
    [F_ZOMBIE] = {"Zombie", S_BITES, 20, 3, 16, 32, 5, 12, 16, 1, 1, 84, 150, 1, 600, 1100,
                  PACE(8, 23), DEG(170), B_WHEAT, 1, 2, I_IRON},
    [F_SKELETON] = {"Skeleton", S_THROWS, 20, 3, 17, 32, 5, 12, 16, 1, 1, 40, 88, 1, 900, 1500,
                    PACE(9, 24), DEG(240), I_BONES, 1, 2, I_COAL},
    [F_SPIDER] = {"Spider", S_LEAPS, 16, 2, 18, 15, 9, 0, 16, 1, 2, 0, 0, 0, 420, 1300,
                  PACE(12, 40), DEG(300), I_COPPER, 1, 1, I_AMBER},
    [F_SLIME] = {"Slime", S_HOPS, 16, 4, 14, 15, 8, 0, 16, 1, 1, 0, 0, 0, 0, 1700,
                 PACE(14, 28), DEG(300), I_SLIMEBALL, 1, 2, I_CRYSTAL},
    [F_WITCH] = {"Witch", S_THROWS, 26, 4, 15, 34, 5, 0, 16, 1, 1, 15, 150, 0, 900, 2300,
                 PACE(8, 22), DEG(220), I_BOTTLE, 1, 3, I_GLOW_DUST},
    [F_MUMMY] = {"Mummy", S_BITES, 20, 3, 15, 32, 5, 12, 16, 2, 1, 78, 145, 1, 700, 1300,
                 PACE(7, 19), DEG(150), I_COPPER, 1, 2, I_AMBER},
    [F_FROST] = {"Frost Skeleton", S_THROWS, 20, 3, 17, 32, 5, 12, 16, 1, 1, 40, 88, 1, 900, 1600,
                 PACE(9, 24), DEG(240), I_BONES, 1, 2, B_PACKED_ICE},
    [F_GLOOMWING] = {"Gloomwing", S_SWOOPS, 20, 2, 18, 12, 8, 0, 16, 1, 0, 0, 0, 0, 350, 2600,
                     PACE(14, 42), DEG(330), B_BERRY_BUSH, 1, 2, I_AMBER},
    [F_WRAITH] = {"Wraith", S_BITES, 40, 7, 16, 34, 5, 0, 16, 1, 1, 30, 140, 1, 650, 1200,
                  PACE(9, 26), DEG(240), I_PEARL, 1, 2, I_PEARL},
    [F_PUFFCAP] = {"Puffcap", S_BURSTS, 20, 43, 14, 24, 7, 0, 16, 1, 1, 0, 0, 0, 1500, 0,
                   PACE(7, 26), DEG(200), I_POWDER, 1, 2, B_GLOWCAP},
    [F_CAVE_SPIDER] = {"Cave Spider", S_LEAPS, 12, 2, 15, 15, 9, 0, 10, 1, 2, 0, 0, 0, 380, 1100,
                       PACE(12, 43), DEG(330), I_COAL, 1, 2, I_CRYSTAL},
    [F_SEA_ZOMBIE] = {"Sea Zombie", S_SWIMS, 20, 3, 14, 32, 5, 12, 16, 1, 0, 86, 86, 1, 0, 1700,
                      PACE(8, 26), DEG(240), I_COPPER, 1, 1, I_CRYSTAL},
    [F_KNIGHT] = {"Bone Knight", S_BITES, 20, 8, 16, 32, 5, 12, 17, 2, 1, 20, 150, 1, 600, 1200,
                  PACE(9, 27), DEG(220), I_BONES, 1, 3, I_UMBRITE},
    [F_MAGMA] = {"Magma Slime", S_HOPS, 16, 6, 14, 15, 8, 0, 17, 1, 1, 0, 0, 0, 0, 1800,
                 PACE(14, 26), DEG(300), I_COAL, 1, 3, I_UMBRITE},
    [F_STONEGRIM] = {"Stonegrim", S_BITES, 50, 9, 16, 40, 10, 12, 16, 4, 1, 12, 140, 0, 900, 1500,
                     PACE(6, 18), DEG(120), I_UMBRITE, 1, 2, I_UMBRITE},
    [F_CINDER] = {"Cinder Wisp", S_SHOOTS, 20, 5, 22, 25, 7, 0, 16, 1, 0, 0, 0, 0, 800, 2600,
                  PACE(8, 24), DEG(260), I_EMBER_ROD, 1, 1, I_EMBER_ROD},
    [F_DRIFTER] = {"Drifter", S_SHOOTS, 10, 6, 36, 18, 7, 0, 48, 2, 0, 0, 0, 0, 1000, 2800,
                   PACE(6, 13), DEG(110), I_POWDER, 1, 2, I_QUARTZ},
    [F_TUSKER] = {"Tusker", S_BITES, 20, 5, 16, 32, 5, 12, 16, 1, 1, 22, 145, 0, 600, 1100,
                  PACE(9, 27), DEG(220), I_PORK, 1, 2, I_GOLD},
    [F_RAIDER] = {"Raider", S_THROWS, 24, 4, 17, 32, 5, 12, 16, 1, 1, 52, 88, 0, 1100, 1700,
                  PACE(9, 24), DEG(230), I_ARROW, 1, 3, I_AMBER},
    [F_AXER] = {"Axe Raider", S_BITES, 24, 7, 18, 32, 5, 12, 16, 1, 1, 20, 150, 0, 500, 1000,
                PACE(10, 33), DEG(260), I_AMBER, 0, 1, I_IRON},
    [F_CALLER] = {"Spellcaster", S_THROWS, 24, 6, 18, 32, 5, 12, 16, 1, 1, 30, 150, 0, 1300, 3400,
                  PACE(9, 25), DEG(230), I_CHARM, 1, 1, I_CHARM},
    [F_IMP] = {"Imp", S_SWOOPS, 14, 4, 20, 12, 4, 9, 16, 1, 0, 40, 130, 0, 300, 1500,
               PACE(20, 48), DEG(420), I_CRYSTAL, 0, 0, I_CRYSTAL},
    [F_RAM] = {"Ram", S_BITES, 100, 10, 18, 35, 15, 37, 16, 5, 1, 0, 0, 0, 550, 1300,
               PACE(9, 30), DEG(200), I_SADDLE, 1, 1, I_SADDLE},
    [F_BRUTE] = {"Brute", S_BITES, 50, 9, 18, 32, 5, 12, 16, 2, 1, 22, 150, 0, 500, 1000,
                 PACE(9, 32), DEG(240), I_GOLD, 1, 2, I_GOLD},
    [F_BOAR] = {"Boar Beast", S_BITES, 40, 6, 14, 22, 9, 13, 16, 3, 1, 0, 0, 0, 450, 1200,
                PACE(9, 30), DEG(200), I_PORK, 2, 4, I_LEATHER},
    [F_SENTINEL] = {"Sentinel", S_SWIMS, 30, 5, 15, 13, 7, 0, 16, 1, 0, 0, 0, 0, 2000, 3000,
                    PACE(7, 22), DEG(260), I_SEA_SHARD, 0, 2, I_FISH},
    [F_ELDER] = {"Elder Sentinel", S_SWIMS, 80, 8, 18, 13, 7, 0, 34, 4, 0, 0, 0, 0, 3000, 3000,
                 PACE(4, 10), DEG(160), I_SEA_SHARD, 2, 4, I_SEA_SHARD},
    [F_LURKER] = {"Lurker", S_LURKS, 30, 4, 16, 16, 8, 0, 16, 9, 0, 0, 90, 0, 700, 1500,
                  PACE(0, 0), DEG(0), I_SHELL, 0, 1, I_SHELL},
    [F_DRAGON] = {"Dragon", S_SWOOPS, 200, 10, 70, 24, 24, 0, 16, 9, 0, 0, 0, 0, 0, 0, PACE(110, 170), DEG(100), 0, 0, 0, 0},
    [F_CRYSTAL] = {"Crystal", S_SWOOPS, 1, 0, 0, 32, 13, 0, 16, 9, 0, 0, 0, 0, 0, 0, PACE(0, 0), 0, 0, 0, 0, 0},
    [F_BLIGHT] = {"Blight", S_SWOOPS, 255, 8, 70, 56, 10, 0, 16, 9, 0, 0, 0, 1, 0, 0, PACE(70, 80), DEG(160), 0, 0, 0, 0},
    [F_GALE] = {"Gale", S_THROWS, 30, 1, 20, 28, 5, 0, 16, 1, 1, 0, 0, 0, 500, 1500,
                PACE(12, 26), DEG(360), I_GALE_ROD, 1, 2, I_GALE_ROD},
    [F_GNARL] = {"Gnarl", S_BITES, 10, 4, 24, 42, 6, 16, 16, 9, 1, 12, 130, 0, 450, 1000,
                 PACE(10, 34), DEG(300), I_RESIN, 1, 2, I_RESIN},
#undef PACE
};

const char *foe_name(int kind) { return KINDS[kind].name; }
int foe_undead(int kind) { return KINDS[kind].undead || kind == F_WRAITH; }
/* those that leave you be until you strike one */
static int mild(const Foe *f, const World *w) { return f->kind == F_TUSKER || (f->kind == F_WRAITH && w->realm == REALM_END); }
static int woken(const Foe *f) { return f->kind == F_STONEGRIM && f->cross; }
int foe_bite(const Foe *f) { return f->small ? 1 : KINDS[f->kind].bite; }
int foe_health(const Foe *f) { return f->small ? 4 : KINDS[f->kind].hp * (woken(f) ? 3 : 1); }

static uint32_t rnd(Foes *z)
{
    uint32_t x = z->rng ? z->rng : 0x9E3779B9u;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return z->rng = x;
}

static int rnd_in(Foes *z, int lo, int hi) { return lo + (int)(rnd(z) % (uint32_t)(hi - lo + 1)); }

static fix scale_of(const Foe *f) { return FIX_FRAC(KINDS[f->kind].size * (f->small ? 9 : 16), 256); }
static fix half_of(const Foe *f) { return fmul(FIX_FRAC(KINDS[f->kind].half, 16), scale_of(f)); }
static fix tall_of(const Foe *f) { return fmul(FIX_FRAC(KINDS[f->kind].tall, 16), scale_of(f)); }
/* those that walk with both arms held out before them */
static int gropes(const Foe *f) { return f->kind == F_ZOMBIE || f->kind == F_MUMMY || f->kind == F_SEA_ZOMBIE; }
static int floats(int style) { return style == S_SHOOTS || style == S_SWOOPS; }

void foes_reset(Foes *z, uint32_t seed)
{
    for (int i = 0; i < FOES_MAX; i++)
        z->f[i].alive = 0;
    for (int i = 0; i < SHOTS_MAX; i++)
        z->s[i].ms = 0;
    for (int i = 0; i < JAWS_MAX; i++)
        z->jaw[i].ms = -JAW_MS;
    z->blow = (Blow){0}, z->blast = 0, z->calm = 0;
    z->spawn_ms = -FIRST_WAIT_MS;
    z->rng = seed * 2654435761u + 77;
}

int foes_count(const Foes *z)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        n += z->f[i].alive;
    return n;
}

int foes_put(Foes *z, int kind, fix x, fix y, fix zz, int yaw)
{
    for (int i = 0; i < FOES_MAX; i++)
        if (!z->f[i].alive) {
            Foe *f = &z->f[i];
            *f = (Foe){.x = x, .y = y, .z = zz, .yaw = yaw & ANGLE_MASK, .want = yaw & ANGLE_MASK,
                       .kind = (uint8_t)kind, .alive = 1, .hp = KINDS[kind].hp, .lost_ms = 60000,
                       .walk_ms = -500, .look_ms = 100 + 90 * i, .side = (uint8_t)(i & 1),
                       .beat = i * 700,
                       .mood = M_ROAM};
            f->arm = gropes(f) ? DEG(76) : 0;
            return i;
        }
    return -1;
}

int foes_in(const Foes *z, int x, int y, int zz)
{
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *f = &z->f[i];
        if (!f->alive || f->dying_ms)
            continue;
        const fix r = half_of(f);
        if (f->x + r > FIX(x) && f->x - r < FIX(x + 1) && f->z + r > FIX(zz) && f->z - r < FIX(zz + 1) &&
            f->y + tall_of(f) > FIX(y) && f->y < FIX(y + 1))
            return 1;
    }
    return 0;
}

/* ---- where they can be ---- */

static int is_open(const World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z);
    return !block_solid(b) && !block_door(b);           /* (you walk through doors; they don't) */
}

/* Feet height in column (x, z) from y_hi down to y_lo, `high` blocks tall, on solid ground, or
 * (wet) in water; -1 none. */
static int foot_at(const World *w, int x, int z, int y_hi, int y_lo, int high, int wet)
{
    if (!world_loaded(w, x, z))
        return -1;
    for (int y = y_hi; y >= y_lo && y > 0; y--) {
        if (!is_open(w, x, y, z) || (!wet && block_liquid(world_get(w, x, y, z))))
            continue;
        if (shape_tall(world_get(w, x, y - 1, z)))
            return -1;                               /* nobody climbs a fence */
        if (!block_solid(world_get(w, x, y - 1, z)) && !(wet && block_liquid(world_get(w, x, y, z))))
            continue;
        int room = 1;
        while (room < high && is_open(w, x, y + room, z))
            room++;
        if (room >= high)
            return y;
    }
    return -1;
}

static int high_of(const Foe *f) { return FLOOR(tall_of(f) + FIX_FRAC(13, 16)); }

/* would (nx, nz) bring it closer to one it already touches, or to you? */
static int bumps(const Foes *z, const Foe *f, fix nx, fix nz, const Prey *you)
{
    for (int i = -1; i < FOES_MAX; i++) {
        const Foe *o = i < 0 ? 0 : &z->f[i];
        if (o && (o == f || !o->alive || o->dying_ms || size_of(o->y - f->y) > FIX(2)))
            continue;
        if (!o && size_of(you->y - f->y) > FIX(2))
            continue;
        const fix ox = o ? o->x : you->x, oz = o ? o->z : you->z;
        const fix gx = size_of(nx - ox), gz = size_of(nz - oz);
        const fix room = half_of(f) + (o ? half_of(o) : FIX_FRAC(5, 16)) + FIX_ONE / 16;
        if (gx > room || gz > room)
            continue;
        const fix wx = size_of(f->x - ox), wz = size_of(f->z - oz);
        if ((gx > gz ? gx : gz) < (wx > wz ? wx : wz))
            return 1;
    }
    return 0;
}

/* `move` blocks the way it faces; 1 if something is in the way */
static int go(const Foes *z, Foe *f, const World *w, fix move, const Prey *you)
{
    const fix nx = f->x + fmul(fsin(f->yaw), move), nz = f->z + fmul(fcos(f->yaw), move);
    const int fy = FLOOR(f->y), up = KINDS[f->kind].climbs;
    const int wet = block_liquid(world_get(w, FLOOR(f->x), fy, FLOOR(f->z)));    /* fell in: it wades out */
    const int y = foot_at(w, FLOOR(nx), FLOOR(nz), fy + up, fy - 3, high_of(f), wet);
    if (y < 0 || bumps(z, f, nx, nz, you) || (y > fy && !is_open(w, FLOOR(f->x), fy + high_of(f), FLOOR(f->z))))
        return 1;
    f->x = nx, f->z = nz;
    f->rise = clampi(f->rise + f->y - FIX(y), -FIX(3), FIX(3));
    f->y = FIX(y);
    return 0;
}

/* leaping, or thrown back by a blow: a curve, down to the ground */
static void soar(Foe *f, const World *w, fix t)
{
    const int high = high_of(f);
    f->vy -= fmul(PULL, t);
    f->vy = f->vy < -FIX(18) ? -FIX(18) : f->vy;
    for (int axis = 0; axis < 2; axis++) {
        const fix nx = axis ? f->x : f->x + fmul(f->vx, t), nz = axis ? f->z + fmul(f->vz, t) : f->z;
        const int x = FLOOR(nx), z = FLOOR(nz), y = FLOOR(f->y + FIX_ONE / 8);
        int room = world_loaded(w, x, z);
        for (int k = 0; k < high && room; k++)
            room = is_open(w, x, y + k, z);
        if (room)
            f->x = nx, f->z = nz;
        else if (axis)
            f->vz = 0;
        else
            f->vx = 0;
    }
    const int x = FLOOR(f->x), z = FLOOR(f->z);
    const fix ny = f->y + fmul(f->vy, t);
    if (f->vy > 0) {
        if (is_open(w, x, FLOOR(ny + tall_of(f)), z))
            f->y = ny;
        else
            f->vy = 0;
        return;
    }
    if (ny < FIX(1) || !is_open(w, x, FLOOR(ny), z) || block_liquid(world_get(w, x, FLOOR(ny), z))) {
        f->y = FIX(FLOOR(ny) + (block_liquid(world_get(w, x, FLOOR(ny), z)) ? 0 : 1));
        f->air = 0, f->vx = f->vy = f->vz = 0;
        return;
    }
    f->y = ny;
}

/* floating or swimming: its speed eased to (wx, wy, wz), and on, if the next place is open
 * (swimming: water up to its chest) */
static int drift(Foe *f, const World *w, fix wx, fix wy, fix wz, fix quick, fix t, int fish)
{
    int stopped = 0;
    f->vx = toward(f->vx, wx, fmul(quick, t));
    f->vy = toward(f->vy, wy, fmul(quick, t));
    f->vz = toward(f->vz, wz, fmul(quick, t));
    fix *const at[3] = {&f->x, &f->y, &f->z}, *const v[3] = {&f->vx, &f->vy, &f->vz};
    for (int k = 0; k < 3; k++) {
        const fix was = *at[k];
        *at[k] += fmul(*v[k], t);
        const int x = FLOOR(f->x), z = FLOOR(f->z), y0 = FLOOR(f->y), y1 = FLOOR(f->y + tall_of(f));
        const int ok = world_loaded(w, x, z) && f->y > FIX(1) &&
                       (fish ? block_liquid(world_get(w, x, y0, z)) && is_open(w, x, y1, z) &&
                               block_liquid(world_get(w, x, FLOOR(f->y + tall_of(f) * 5 / 8), z))
                             : is_open(w, x, y0, z) && is_open(w, x, y1, z) && !block_liquid(world_get(w, x, y0, z)));
        if (!ok)
            *at[k] = was, *v[k] = 0, stopped |= 1 << k;
    }
    return stopped;
}

/* is the way from (x, y, z) to your eyes clear of blocks? looked along in half blocks */
static int in_view(const World *w, fix x, fix y, fix z, const Prey *you)
{
    const fix dx = you->x - x, dy = you->y + you->eye - y, dz = you->z - z;
    fix far = size_of(dx) > size_of(dz) ? size_of(dx) : size_of(dz);
    far = far > size_of(dy) ? far : size_of(dy);
    const int n = FLOOR(far * 2) + 1;
    for (int i = 1; i < n; i++)
        if (block_solid(world_get(w, FLOOR(x + dx / n * i), FLOOR(y + dy / n * i), FLOOR(z + dz / n * i))))
            return 0;
    return 1;
}

int foes_sees(const World *w, fix x, fix y, fix z, fix ex, fix ey, fix ez)
{
    const Prey at = {.x = ex, .y = ey, .z = ez};
    return in_view(w, x, y, z, &at);
}

/* ---- blows ---- */

static void hit_you(Foes *z, const Foe *f, int points, fix push, fix up)
{
    const int a = f->yaw;
    points -= f->weak_ms ? 4 : 0;
    if (points <= 0)
        return;
    z->blow.points += points, z->blow.who = (uint8_t)(1 + (f - z->f));
    z->blow.vx = fmul(fsin(a), push), z->blow.vz = fmul(fcos(a), push), z->blow.vy = up;
    z->blow.by = f->kind;
}

/* what each shoots or throws: how fast, how much it falls */
static int burns(int kind) { return kind == F_CINDER || kind == F_DRIFTER; }
static fix shot_speed(int kind) { return kind == F_LURKER ? BOLT_SPEED : FIX(kind == F_DRIFTER ? 10 : kind == F_CINDER || kind == F_WITCH ? 9 : kind == F_GALE ? 12 : 15); }
static fix shot_pull(int kind) { return burns(kind) || kind == F_LURKER || kind == F_GALE ? 0 : STONE_PULL; }
static int shot_bite(int kind) { return KINDS[kind].bite; }

/* one goes from it at your chest */
static void shoot_at(Foes *z, const Foe *f, const Prey *you, int aside)
{
    Shot *s = 0;
    for (int i = 0; i < SHOTS_MAX && !s; i++)
        if (!z->s[i].ms)
            s = &z->s[i];
    if (!s)
        return;
    const fix dx = you->x - f->x, dz = you->z - f->z, fast = shot_speed(f->kind);
    int to = heading(dx, dz);
    fix d = fmul(dx, fsin(to)) + fmul(dz, fcos(to));
    d = d < FIX_ONE ? FIX_ONE : d;
    to = (to + aside) & ANGLE_MASK;
    const fix t = fdiv(d, fast), y = f->y + tall_of(f) * 2 / 3;
    s->x = f->x + fsin(to) / 2, s->y = y, s->z = f->z + fcos(to) / 2;
    s->vx = fmul(fsin(to), fast), s->vz = fmul(fcos(to), fast);
    s->vy = fdiv(you->y + you->eye * 2 / 3 - y, t) + fmul(shot_pull(f->kind), t) / 2;
    s->ms = f->kind == F_LURKER ? BOLT_MS : f->kind == F_DRIFTER ? 4200 : 2600, s->kind = f->kind;
}
static void shoot(Foes *z, const Foe *f, const Prey *you) { shoot_at(z, f, you, 0); }

static void burst_colour(int kind, int *r, int *g, int *b)
{
    static const uint8_t C[F_KINDS][3] = {
        {104, 138, 84}, {212, 208, 194}, {66, 56, 60}, {116, 196, 92}, {120, 214, 96}, {206, 190, 146},
        {188, 226, 244}, {140, 120, 150}, {104, 112, 132}, {226, 190, 110}, {60, 84, 100}, {84, 146, 128},
        {84, 80, 92}, {236, 120, 40}, {92, 86, 102},
        {255, 164, 52}, {240, 214, 206}, {214, 140, 118}, {150, 60, 52},
        [F_AXER] = {96, 112, 122}, {60, 58, 72}, {160, 184, 202}, {96, 96, 94}, {214, 140, 118}, {178, 102, 82}, {92, 142, 128}, {176, 170, 146}, {214, 196, 226},
        [F_BLIGHT] = {58, 54, 62}, [F_GALE] = {178, 206, 226}, [F_GNARL] = {112, 102, 98}};
    *r = C[kind][0], *g = C[kind][1], *b = C[kind][2];
}

static void puff(const Foe *f, Chips *chips, int n)
{
    int r, g, b;
    burst_colour(f->kind, &r, &g, &b);
    chips_puff(chips, f->x, f->y + tall_of(f) / 2, f->z, half_of(f), r, g, b, n);
}

/* the puffcap goes: spores all round, hurting less the further off you are */
static void burst(Foes *z, Foe *f, const World *w, const Prey *you, Chips *chips)
{
    const fix dx = you->x - f->x, dy = you->y - f->y, dz = you->z - f->z;
    const int to = heading(dx, dz);
    fix d = fmul(dx, fsin(to)) + fmul(dz, fcos(to));
    d = d > size_of(dy) ? d : size_of(dy);
    puff(f, chips, 16);
    const fix reach = f->charged ? FIX(12) : FIX(6);
    if (d < reach && in_view(w, f->x, f->y + FIX_ONE, f->z, you)) {
        f->yaw = to;
        const fix near = FIX_ONE - d / (f->charged ? 12 : 6);            /* (the genre's own sum) */
        const int points = FLOOR((fmul(near, near) + near) / 2 * 42) + 1;
        hit_you(z, f, clampi(points, 1, f->charged ? 2 * KINDS[f->kind].bite : KINDS[f->kind].bite), FIX(6), FIX(5));
    }
    z->blast = f->charged ? 3 : 1, z->blast_x = FLOOR(f->x), z->blast_y = FLOOR(f->y + FIX_ONE / 2), z->blast_z = FLOOR(f->z);
    f->alive = 0;
}

static void shots_update(Foes *z, const World *w, const Prey *you, Chips *chips, int dt)
{
    for (int i = 0; i < SHOTS_MAX; i++) {
        Shot *s = &z->s[i];
        if (!s->ms)
            continue;
        s->ms = s->ms > dt ? s->ms - dt : 0;
        if (s->kind == F_LURKER && you->prey) {          /* it comes round after you, not all at once */
            const fix d[3] = {you->x - s->x, you->y + you->eye * 2 / 3 - s->y, you->z - s->z};
            const fix ax = size_of(d[0]), ay = size_of(d[1]), az = size_of(d[2]), far = ax > az ? (ax > ay ? ax : ay) + az / 2 : (az > ay ? az : ay) + ax / 2;
            const fix by = FIX_FRAC(dt * 3, 1000);
            if (far > FIX_ONE / 8) {
                s->vx += fmul((fix)((int64_t)d[0] * BOLT_SPEED / far) - s->vx, by);
                s->vy += fmul((fix)((int64_t)d[1] * BOLT_SPEED / far) - s->vy, by);
                s->vz += fmul((fix)((int64_t)d[2] * BOLT_SPEED / far) - s->vz, by);
            }
        }
        const fix t = FIX_FRAC(dt, 2000);               /* in two steps: they are quick */
        for (int k = 0; k < 2 && s->ms; k++) {
            s->vy -= fmul(shot_pull(s->kind), t);
            s->x += fmul(s->vx, t), s->y += fmul(s->vy, t), s->z += fmul(s->vz, t);
            int r, g, b;
            burst_colour(s->kind, &r, &g, &b);
            const int hits = you->prey && size_of(s->x - you->x) < FIX_FRAC(7, 16) &&
                             size_of(s->z - you->z) < FIX_FRAC(7, 16) && s->y > you->y - FIX_ONE / 8 &&
                             s->y < you->y + you->eye + FIX_ONE / 4;
            if (hits) {
                z->blow.points += shot_bite(s->kind);
                z->blow.vx = s->vx / 3, z->blow.vz = s->vz / 3, z->blow.vy = FIX(2);
                z->blow.by = s->kind, z->blow.who = 0;
                if (s->kind == F_FROST || s->kind == F_WITCH)
                    z->blow.chill_ms = 2500;
                if (s->kind == F_GALE)
                    z->blow.vx = s->vx * 2 / 3, z->blow.vz = s->vz * 2 / 3, z->blow.vy = FIX(9);
                if (s->kind == F_LURKER)
                    z->blow.lift_ms = 10000, z->blow.vy = 0;
            }
            if (hits || !world_loaded(w, FLOOR(s->x), FLOOR(s->z)) ||
                block_solid(world_get(w, FLOOR(s->x), FLOOR(s->y), FLOOR(s->z)))) {
                chips_puff(chips, s->x - fmul(s->vx, t), s->y - fmul(s->vy, t), s->z - fmul(s->vz, t),
                           FIX_ONE / 16, r, g, b, 5);
                if (s->kind == F_GALE)
                    z->gust = hits ? 2 : 1, z->gust_x = s->x - fmul(s->vx, t), z->gust_y = s->y - fmul(s->vy, t), z->gust_z = s->z - fmul(s->vz, t);
                if (s->kind == F_DRIFTER && !z->blast)
                    z->blast = 2, z->blast_x = FLOOR(s->x - fmul(s->vx, t)), z->blast_y = FLOOR(s->y - fmul(s->vy, t)), z->blast_z = FLOOR(s->z - fmul(s->vz, t));
                s->ms = 0;
            }
        }
    }
}

/* ---- what each does ---- */

/* what step works out for the frame: how fast, and which way (f->want) */
typedef struct { fix d; int to, off; fix dy; } Aim;

static int able_to_reach(const Foe *f, const Aim *a, fix more)
{
    return a->d < half_of(f) + FIX_FRAC(15, 16) + more && a->dy < tall_of(f) + FIX_ONE / 4 && a->dy > -FIX(2);
}

/* wandering: a few steps, then a rest */
static fix roam(Foes *z, Foe *f, int dt)
{
    if (f->walk_ms > 0) {
        f->walk_ms -= dt;
        if (f->walk_ms <= 0)
            f->walk_ms = -rnd_in(z, 1200, 4500);
    } else {
        f->walk_ms += dt;
        if (f->walk_ms >= 0) {
            f->walk_ms = rnd_in(z, 1200, 3500);
            f->want = (f->yaw + rnd_in(z, -DEG(110), DEG(110))) & ANGLE_MASK;
        }
    }
    return f->walk_ms > 0 ? KINDS[f->kind].walk : 0;
}

static void leap(Foe *f, int yaw, fix fast, fix up)
{
    f->vx = fmul(fsin(yaw), fast), f->vz = fmul(fcos(yaw), fast), f->vy = up;
    f->air = 1, f->speed = 0;
}

/* the wraith is gone, and there again 3 to 6 blocks from you: behind you if it can */
static void blink(Foes *z, Foe *f, const World *w, const Prey *you, Chips *chips)
{
    f->blink_ms = 3500 + (int)(rnd(z) % 2500u);
    for (int k = 0; k < 8; k++) {
        const int ang = you->yaw + DEG(180) + rnd_in(z, -DEG(25) * (k + 1), DEG(25) * (k + 1)), d = rnd_in(z, 3, 6);
        const fix x = you->x + fsin(ang) * d, zz = you->z + fcos(ang) * d;
        const int y = foot_at(w, FLOOR(x), FLOOR(zz), FLOOR(you->y) + 3, FLOOR(you->y) - 3, high_of(f), 0);
        if (y < 0 || !in_view(w, x, FIX(y) + FIX_FRAC(3, 2), zz, you))
            continue;
        puff(f, chips, 6);
        f->x = x, f->y = FIX(y), f->z = zz, f->rise = 0, f->speed = 0;
        f->yaw = f->want = heading(you->x - x, you->z - zz);
        f->mood = M_HUNT, f->ms = 0;
        puff(f, chips, 6);
        return;
    }
}

/* A spellcaster's two spells: helpers out of the air, or jaws out of the ground in a line at you (all round it, if you
 * are near). */
static void cast(Foes *z, Foe *f, const World *w, const Prey *you, const Aim *a, Chips *chips)
{
    int imps = 0;
    if (!in_view(w, f->x, f->y + tall_of(f) * 3 / 4, f->z, you))
        return;                                 /* you are behind something now */
    for (int i = 0; i < FOES_MAX; i++)
        imps += z->f[i].alive && z->f[i].kind == F_IMP;
    if (!imps && rnd(z) & 1) {
        for (int k = 0; k < 2; k++) {
            const int side = f->yaw + (k ? DEG(80) : -DEG(80));
            const fix x = f->x + fsin(side) * 3 / 2, zz = f->z + fcos(side) * 3 / 2, y = f->y + FIX_FRAC(5, 4);
            const int i = is_open(w, FLOOR(x), FLOOR(y), FLOOR(zz)) ? foes_put(z, F_IMP, x, y, zz, f->yaw) : -1;
            if (i >= 0)
                z->f[i].life_ms = rnd_in(z, 25000, 40000), z->f[i].band = 2, z->f[i].seen = 1, z->f[i].lost_ms = 0, puff(&z->f[i], chips, 6);
        }
        return;
    }
    const int near = a->d < FIX_FRAC(7, 2);
    for (int k = 0; k < JAWS_MAX; k++) {
        const int ang = !near ? a->to : k < 5 ? k * ANGLE_STEPS / 5 : (k - 5) * ANGLE_STEPS / 7;
        const fix out = near ? k < 5 ? FIX_FRAC(3, 2) : FIX_FRAC(5, 2) : FIX_FRAC(5, 4) * (k + 1);
        const fix x = f->x + fmul(fsin(ang), out), zz = f->z + fmul(fcos(ang), out);
        const int y = foot_at(w, FLOOR(x), FLOOR(zz), FLOOR(f->y) + 2, FLOOR(f->y) - 3, 1, 0);
        z->jaw[k].ms = -JAW_MS;
        if (y < 0 && !near) {                       /* a wall: no farther */
            while (++k < JAWS_MAX)
                z->jaw[k].ms = -JAW_MS;
            return;
        }
        if (y >= 0)
            z->jaw[k].x = x, z->jaw[k].y = FIX(y), z->jaw[k].z = zz, z->jaw[k].yaw = (uint16_t)(a->to & ANGLE_MASK), z->jaw[k].ms = (int16_t)(near ? 420 : 400 + 70 * k);
    }
}

static void jaws_update(Foes *z, const Prey *you, Chips *chips, int dt)
{
    for (int k = 0; k < JAWS_MAX; k++) {
        const int was = z->jaw[k].ms;
        if (was <= -JAW_MS)
            continue;
        z->jaw[k].ms = (int16_t)(was - dt);
        if (was <= 0 || was > dt)
            continue;
        chips_puff(chips, z->jaw[k].x, z->jaw[k].y + FIX_ONE / 3, z->jaw[k].z, FIX_ONE / 4, 214, 206, 186, 3);
        if (size_of(you->x - z->jaw[k].x) < FIX_FRAC(7, 10) && size_of(you->z - z->jaw[k].z) < FIX_FRAC(7, 10) && size_of(you->y - z->jaw[k].y) < FIX_ONE) {
            z->blow.points += 6, z->blow.by = F_CALLER, z->blow.who = 0;
            z->blow.vx = fsin(z->jaw[k].yaw), z->blow.vz = fcos(z->jaw[k].yaw), z->blow.vy = FIX(4);
        }
    }
}

/* those on legs (and the hoppers): the mood, and how fast it would like to go */
static void cry(Foes *z, const Foe *f, const Prey *you, const Aim *a, Chips *chips)
{
    const fix y = f->y + tall_of(f) * 3 / 4;
    for (int k = 1; k <= CRY_FAR; k++) {            /* (seen all the way, through the walls too) */
        const fix far = FIX(k) < a->d ? FIX(k) : a->d, part = a->d > FIX_ONE ? fdiv(far, a->d) : FIX_ONE;
        chips_puff(chips, f->x + fmul(you->x - f->x, part), y + fmul(you->y + you->eye - FIX_ONE / 4 - y, part), f->z + fmul(you->z - f->z, part), FIX_ONE / 5, 96, 232, 236, 2);
        if (far == a->d)
            break;
    }
    if (a->d > FIX(CRY_FAR) || size_of(a->dy) > FIX(CRY_FAR))
        return;
    z->blow = (Blow){.points = CRY_BITES + (you->hard ? 5 : 0), .vx = fmul(fsin(a->to), FIX(9)), .vz = fmul(fcos(a->to), FIX(9)), .vy = FIX(5), .by = f->kind, .through = 1};
}

static fix on_foot(Foes *z, Foe *f, const World *w, const Prey *you, const Aim *a, int after, Chips *chips, int dt)
{
    if (f->kind == F_WRAITH && after) {
        f->blink_ms = f->blink_ms > dt ? f->blink_ms - dt : 0;
        if (!f->blink_ms && ((f->mood == M_HUNT && a->d > FIX(4)) || f->mood == M_REST))      /* (or after a blow) */
            blink(z, f, w, you, chips);
    }
    const int style = KINDS[f->kind].style, bite = f->small ? 1 : KINDS[f->kind].bite + (woken(f) ? 5 : 0);
    const fix run = KINDS[f->kind].run;
    f->ms = f->ms > dt ? f->ms - dt : 0;
    if (f->mood == M_ACT) {                         /* in a leap: teeth first */
        if (!f->bitten && able_to_reach(f, a, 0) && in_view(w, f->x, f->y + tall_of(f) / 2, f->z, you))
            f->bitten = 1, hit_you(z, f, bite, FIX(5), FIX_FRAC(35, 10));
        if (!f->air)
            f->mood = M_REST, f->ms = KINDS[f->kind].rest;
        return 0;
    }
    if (woken(f) && f->mood == M_HUNT) {
        f->call_ms = after && a->d < FIX(CRY_FAR) && size_of(a->dy) < FIX(CRY_FAR) ? f->call_ms + dt : 0;
        if (f->call_ms > CRY_AFTER_MS && f->seen) {
            f->call_ms = 0, f->cries = 1, z->warns = 1;
            f->mood = M_WIND, f->ms = CRY_WIND_MS;
            return 0;
        }
    }
    if (f->mood == M_WIND && f->cries) {            /* it stands and draws breath: away with you, or it is over */
        f->want = a->to;
        if (f->ms / 150 != (f->ms + dt) / 150)
            chips_puff(chips, f->x, f->y + tall_of(f) * 3 / 5, f->z, half_of(f) + FIX_ONE / 6, 96, 232, 236, 3);
        if (!f->ms)
            f->cries = 0, f->mood = M_REST, f->ms = KINDS[f->kind].rest, cry(z, f, you, a, chips);
        return 0;
    }
    if (f->mood == M_WIND) {
        f->call_ms = woken(f) ? 0 : f->call_ms;     /* (it got at you) */
        if (style == S_BURSTS) {
            f->puff = FIX_ONE - FIX(f->ms) / KINDS[f->kind].wind;
            if (a->d > FIX(7) || !after)
                f->mood = M_HUNT;
            else if (!f->ms)
                burst(z, f, w, you, chips);
            return 0;
        }
        f->want = style == S_LEAPS ? f->want : a->to;
        if (f->ms)
            return 0;
        f->mood = M_REST, f->ms = KINDS[f->kind].rest;
        if (f->kind == F_CALLER) {
            cast(z, f, w, you, a, chips);
        } else if (style == S_THROWS) {
            shoot(z, f, you);
        } else if (style == S_LEAPS) {
            const fix fast = fdiv(a->d, FIX_FRAC(45, 100));
            f->mood = M_ACT, f->bitten = 0;
            leap(f, a->to, fast < FIX(3) ? FIX(3) : fast > FIX(8) ? FIX(8) : fast, FIX_FRAC(45, 10));
        } else if (f->seen && able_to_reach(f, a, FIX_FRAC(5, 16)) && a->off < DEG(65) &&
                   in_view(w, f->x, f->y + tall_of(f) * 3 / 4, f->z, you)) {      /* (nothing strikes through a wall) */
            if (KINDS[f->kind].weight > 2)
                hit_you(z, f, bite, FIX(11), FIX_FRAC(65, 10));        /* the stonegrim's */
            else
                hit_you(z, f, bite, FIX(5), FIX_FRAC(35, 10));
        }
        return 0;
    }
    if (!after) {
        f->mood = M_ROAM;
        if (f->goes) {                              /* a band is on its way somewhere */
            const fix gx = f->gx - f->x, gz = f->gz - f->z;
            if (size_of(gx) < FIX_ONE && size_of(gz) < FIX_ONE)
                return 0;
            if (!f->dodge_ms)
                f->want = heading(gx, gz);
            return KINDS[f->kind].walk * 3 / 2;
        }
        return roam(z, f, dt);
    }
    if (f->mood == M_ROAM)
        f->mood = M_HUNT, f->ms = style == S_THROWS ? 700 : 0;
    if (f->mood == M_REST) {
        if (!f->ms)
            f->mood = M_HUNT;
        if (style != S_LEAPS && style != S_THROWS) {
            if (!f->dodge_ms)
                f->want = a->to;
            return 0;
        }
        if (style == S_LEAPS) {                     /* round you, waiting for the next */
            if (!f->dodge_ms)
                f->want = (a->to + (f->side ? DEG(75) : -DEG(75))) & ANGLE_MASK;
            return KINDS[f->kind].walk * 2;
        }
    }
    if (f->kind == F_GALE) {                        /* it is never long in one place */
        f->blink_ms = f->blink_ms > dt ? f->blink_ms - dt : 0;
        if (!f->blink_ms && !f->air) {
            const int to = (a->to + (a->d < FIX(5) ? DEG(180) : 0) + rnd_in(z, -DEG(100), DEG(100))) & ANGLE_MASK;
            leap(f, to, FIX(rnd_in(z, 4, 8)), FIX(rnd_in(z, 7, 10)));
            f->blink_ms = rnd_in(z, 1100, 2600);
            chips_puff(chips, f->x, f->y + FIX_ONE / 8, f->z, FIX_ONE / 2, 214, 230, 240, 6);
            return 0;
        }
    }
    if (style == S_THROWS) {
        const int back = a->d < FIX(4) && f->ms;        /* (ready again, it turns and shoots, however near) */
        if (!f->dodge_ms)
            f->want = back ? (a->to + DEG(180)) & ANGLE_MASK : a->to;
        if (back)
            return run;
        if (f->seen && !f->ms && a->off < DEG(12) && a->d < FIX(13))
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        return a->d > FIX(10) || !f->seen ? run : 0;
    }
    if (!f->dodge_ms)
        f->want = a->to;
    if (style == S_BURSTS) {
        if (a->d < FIX(3) && size_of(a->dy) < FIX(3) && f->seen)
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        return run;
    }
    if (style == S_LEAPS) {
        if (a->d < FIX_FRAC(38, 10) && a->off < DEG(20) && size_of(a->dy) < FIX_FRAC(3, 2) && f->seen && !f->air)
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        return f->mood == M_WIND ? 0 : run;
    }
    if (style != S_HOPS && f->seen && able_to_reach(f, a, 0) && a->off < DEG(45) &&
        (!woken(f) || in_view(w, f->x, f->y + tall_of(f) * 3 / 4, f->z, you))) {      /* (not through a wall) */
        f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        return 0;
    }
    return able_to_reach(f, a, -FIX_FRAC(4, 16)) ? 0 : run;
}

/* on its legs, the way it faces; stuck, it tries another way round */
static void walk(Foes *z, Foe *f, const World *w, const Prey *you, fix fast, int dt)
{
    const fix t = FIX_FRAC(dt, 1000);
    const int before = f->yaw, off = turn_to(f->yaw, f->want);
    if (off)
        f->yaw = (f->want - ease_to(off, 0, KINDS[f->kind].turn * (f->mood == M_ROAM ? 1 : 2), dt)) & ANGLE_MASK;
    const int left = size_of(turn_to(f->yaw, f->want)), turned = size_of(turn_to(before, f->yaw));
    fast = left > DEG(70) ? 0 : left > DEG(30) ? fast / 2 : fast;
    f->speed = toward(f->speed, fast, 9 * t);
    fix moved = f->rise < -FIX_ONE / 3 ? 0 : fmul(f->speed, t);         /* up a step first */
    if (moved && go(z, f, w, moved, you)) {
        moved = 0, f->speed = 0;
        if (left < DEG(45)) {
            f->side ^= rnd(z) % 3u == 0;
            const int by = rnd_in(z, DEG(55), DEG(120));
            f->want = (f->yaw + (f->side ? by : -by)) & ANGLE_MASK;
            f->dodge_ms = rnd_in(z, 350, 900);
        }
    }
    const int by = (int)(moved >> (KINDS[f->kind].hip > 6 ? 4 : 3)) + turned * 2, most = ANGLE_STEPS * 4 * dt / 1000;
    f->gait = toward(f->gait, by ? FIX_ONE : 0, 6 * t);
    f->stride = f->gait ? (f->stride + (by > most ? most : by)) & ANGLE_MASK : 0;
}

/* the slime: a hop, a rest, a hop; it hurts where it lands on you */
static void hop(Foes *z, Foe *f, const World *w, const Aim *a, fix fast, int after, int dt)
{
    const int off = turn_to(f->yaw, f->want);
    if (off)
        f->yaw = (f->want - ease_to(off, 0, KINDS[f->kind].turn, dt)) & ANGLE_MASK;
    f->walk_ms = after && f->walk_ms > 0 ? 0 : f->walk_ms;
    f->beat = f->beat > dt ? f->beat - dt : 0;                          /* (its rest on the ground) */
    if (after && !f->ms && f->seen && able_to_reach(f, a, -FIX_FRAC(2, 16)) && f->air) {
        hit_you(z, f, f->small ? 1 : KINDS[f->kind].bite, FIX(5), FIX_FRAC(35, 10));
        f->ms = KINDS[f->kind].rest;
    }
    if (f->air || f->beat || size_of(turn_to(f->yaw, f->want)) > DEG(30))
        return;
    if (!fast) {
        if (!after || !able_to_reach(f, a, FIX_ONE / 4) || f->ms)
            return;
        fast = FIX_ONE;                                                 /* on the spot, onto you */
    }
    const int x = FLOOR(f->x + fsin(f->yaw)), zz = FLOOR(f->z + fcos(f->yaw)), y = FLOOR(f->y);
    const int step = !is_open(w, x, y, zz) || (after && a->dy > FIX_ONE / 2);
    if (block_liquid(world_get(w, x, y - 1, zz)) || foot_at(w, x, zz, y + 1, y - 4, high_of(f), 0) < 0) {
        f->want = (f->yaw + rnd_in(z, DEG(60), DEG(140)) * (rnd(z) & 1 ? 1 : -1)) & ANGLE_MASK;
        f->dodge_ms = 700, f->beat = 120;                               /* a wall, water or a drop */
        return;
    }
    leap(f, f->yaw, fast, step ? FIX_FRAC(70, 10) : FIX_FRAC(42, 10));
    f->beat = after ? 200 : 500;
}

/* the ground under it, up to 8 blocks down */
static fix ground_under(const World *w, const Foe *f)
{
    int y = FLOOR(f->y);
    for (int k = 0; k < 8 && y > 1 && !block_firm(world_get(w, FLOOR(f->x), y - 1, FLOOR(f->z))) &&
                    !block_liquid(world_get(w, FLOOR(f->x), y - 1, FLOOR(f->z))); k++)
        y--;
    return FIX(y);
}

/* the eye and the moth */
static void in_the_air(Foes *z, Foe *f, const World *w, const Prey *you, const Aim *a, int after, int dt)
{
    const fix t = FIX_FRAC(dt, 1000), run = KINDS[f->kind].run;
    const int swoops = KINDS[f->kind].style == S_SWOOPS, big = f->kind == F_DRIFTER;
    fix fast = 0, high;
    int way = f->yaw;
    f->ms = f->ms > dt ? f->ms - dt : 0;
    f->beat = (f->beat + dt * (swoops ? f->mood == M_ACT ? 5 : 10 : 2)) & ANGLE_MASK;
    if (!after) {
        f->mood = M_ROAM, fast = roam(z, f, dt), way = f->yaw;
        high = ground_under(w, f) + (swoops ? FIX(3) : big ? FIX(7) : FIX_FRAC(12, 10));
    } else if (swoops) {
        if (f->mood == M_ROAM || (f->mood == M_REST && !f->ms))
            f->ms = f->mood == M_ROAM ? 1200 : 0, f->mood = M_HUNT;
        if (f->mood == M_ACT) {
            if (!f->bitten && a->d < FIX_FRAC(11, 10) && a->dy > -FIX(2) && a->dy < FIX_ONE / 2)
                f->bitten = 1, hit_you(z, f, KINDS[f->kind].bite, FIX(4), FIX(3)), f->ms = 0;
            if (!f->ms || a->d < FIX_ONE / 2)
                f->mood = M_REST, f->ms = KINDS[f->kind].rest;
            drift(f, w, f->vx, f->vy, f->vz, FIX(30), t, 0);
            return;
        }
        if (f->mood == M_WIND && !f->ms) {              /* down on you, straight */
            const fix quick = FIX(8), s = fdiv(a->d + FIX_ONE / 2, quick);
            f->mood = M_ACT, f->bitten = 0, f->ms = 1100;
            f->yaw = f->want = a->to;
            f->vx = fmul(fsin(a->to), quick), f->vz = fmul(fcos(a->to), quick);
            f->vy = fdiv(a->dy + you->eye / 2, s < FIX_ONE / 8 ? FIX_ONE / 8 : s);
            return;
        }
        if (f->mood == M_HUNT && !f->ms && f->seen && a->d < FIX(9))
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        /* round you, a few blocks off and over your head */
        way = f->mood == M_WIND ? a->to : a->d > FIX(6) ? a->to
            : (a->to + (f->side ? 1 : -1) * (a->d < FIX(3) ? DEG(130) : DEG(85))) & ANGLE_MASK;
        fast = f->mood == M_WIND ? 0 : run;
        f->want = way;
        high = you->y + you->eye + FIX_FRAC(18, 10);
    } else {
        if (f->mood == M_ROAM)
            f->mood = M_HUNT, f->ms = 900;
        f->want = a->to;
        high = you->y + (big ? FIX(6) : f->kind == F_CINDER ? FIX(2) : FIX_FRAC(9, 10));
        if (f->mood == M_WIND) {
            if (!f->ms) {
                shoot(z, f, you);
                if (f->kind == F_CINDER)
                    shoot_at(z, f, you, DEG(9)), shoot_at(z, f, you, -DEG(9));
                f->mood = M_HUNT, f->ms = KINDS[f->kind].rest;
                f->side ^= rnd(z) & 1;
            }
        } else {
            if (!f->ms && f->seen && a->off < DEG(20) && a->d < FIX(big ? 32 : 15))
                f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
            if (a->d < FIX(big ? 12 : 5))
                way = (a->to + DEG(180)) & ANGLE_MASK, fast = run;
            else if (a->d > FIX(big ? 22 : 9) || !f->seen)
                way = a->to, fast = run;
            else
                way = (a->to + (f->side ? DEG(90) : -DEG(90))) & ANGLE_MASK, fast = KINDS[f->kind].walk;
        }
    }
    const int off = turn_to(f->yaw, f->want);
    if (off)
        f->yaw = (f->want - ease_to(off, 0, KINDS[f->kind].turn, dt)) & ANGLE_MASK;
    fix up = high - f->y;                               /* toward its height, and not down into the ground */
    up = clampi(up * 2, -FIX(3), FIX(3));
    const int stop = drift(f, w, fmul(fsin(way), fast), up, fmul(fcos(way), fast), FIX(swoops ? 14 : 7), t, 0);
    if (stop & 5) {                                     /* a wall: up over it, or the other way round */
        f->vy = FIX(2), f->side ^= 1;
        f->want = f->mood == M_ROAM ? (f->yaw + DEG(120)) & ANGLE_MASK : f->want;
    }
}

static int beams(int kind) { return kind == F_SENTINEL || kind == F_ELDER; }

/* the sentinels: they keep off, and look at you until it hurts; out of their sight in time, and nothing comes of it */
static void beam(Foes *z, Foe *f, const World *w, const Prey *you, const Aim *a, int after, int dt)
{
    const fix t = FIX_FRAC(dt, 1000), eye = f->y + tall_of(f) * 5 / 8;
    const int see = after && a->d < FIX(16) && in_view(w, f->x, eye, f->z, you);
    fix fast = 0, up = 0;
    int way = f->yaw;
    f->beat = (f->beat + dt * (f->mood == M_WIND ? 1 : 2)) & ANGLE_MASK;
    if (f->mood == M_WIND) {
        f->want = a->to;
        if (!see)
            f->mood = M_HUNT, f->ms = 900;
        else if (!f->ms) {
            hit_you(z, f, KINDS[f->kind].bite, FIX(1), 0);
            f->mood = M_REST, f->ms = KINDS[f->kind].rest;
        }
    } else if (after) {
        if (f->mood == M_ROAM || (f->mood == M_REST && !f->ms))
            f->mood = M_HUNT;
        const int off = f->mood == M_REST || a->d < FIX(4);
        f->want = off ? (a->to + (f->side ? DEG(140) : -DEG(140))) & ANGLE_MASK : a->to;
        way = f->yaw, fast = off || a->d > FIX(9) || !see ? KINDS[f->kind].run : 0;
        up = clampi(a->dy, -FIX_ONE, FIX_ONE);
        if (f->mood == M_HUNT && !f->ms && see && a->off < DEG(35))
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
    } else {
        f->mood = M_ROAM, fast = KINDS[f->kind].walk;
        if (!f->dodge_ms && (int)(rnd(z) % 3000u) < dt)
            f->want = (f->yaw + rnd_in(z, -DEG(100), DEG(100))) & ANGLE_MASK, f->side ^= 1;
    }
    const int off = turn_to(f->yaw, f->want);
    if (off)
        f->yaw = (f->want - ease_to(off, 0, KINDS[f->kind].turn, dt)) & ANGLE_MASK;
    if (drift(f, w, fmul(fsin(way), fast), up, fmul(fcos(way), fast), FIX(8), t, 1) & 5) {
        f->side ^= 1;
        if (f->mood != M_WIND)
            f->want = (f->yaw + (f->side ? DEG(110) : -DEG(110))) & ANGLE_MASK;
        f->dodge_ms = 600;
    }
}

static void in_the_water(Foes *z, Foe *f, const World *w, const Prey *you, const Aim *a, int after, int dt)
{
    const fix t = FIX_FRAC(dt, 1000);
    fix fast, up = 0;
    f->ms = f->ms > dt ? f->ms - dt : 0;
    if (beams(f->kind)) {
        beam(z, f, w, you, a, after, dt);
        return;
    }
    f->beat = (f->beat + dt * (after ? 7 : 3)) & ANGLE_MASK;
    f->gait = FIX_ONE * 3 / 4, f->stride = f->beat;     /* (it treads water) */
    after = after && you->in_water;
    f->mood = after ? M_HUNT : M_ROAM;
    if (after) {
        if (!f->dodge_ms)
            f->want = f->ms > KINDS[f->kind].rest / 2 ? (a->to + DEG(150)) & ANGLE_MASK : a->to;  /* off after a bite */
        fast = KINDS[f->kind].run;
        up = clampi((a->dy + FIX_ONE / 4) * 2, -FIX(2), FIX(2));
        if (!f->ms && a->d < FIX_FRAC(11, 10) && size_of(a->dy) < FIX_FRAC(17, 10) && a->off < DEG(60)) {
            hit_you(z, f, KINDS[f->kind].bite, FIX(2), 0);
            f->ms = KINDS[f->kind].rest;
        }
    } else {
        fast = KINDS[f->kind].walk;
        if (!f->dodge_ms && (int)(rnd(z) % 3000u) < dt)
            f->want = (f->yaw + rnd_in(z, -DEG(90), DEG(90))) & ANGLE_MASK;
    }
    const int off = turn_to(f->yaw, f->want);
    if (off)
        f->yaw = (f->want - ease_to(off, 0, KINDS[f->kind].turn, dt)) & ANGLE_MASK;
    if (drift(f, w, fmul(fsin(f->yaw), fast), up, fmul(fcos(f->yaw), fast), FIX(8), t, 1) & 5) {
        f->want = (f->yaw + (f->side ? DEG(110) : -DEG(110))) & ANGLE_MASK;
        f->dodge_ms = 600;
    }
}

void foes_crumble(Foes *z, int i, Chips *chips)
{
    Foe *f = &z->f[i];
    if (!f->alive || f->dying_ms)
        return;
    f->dying_ms = DYING_MS, f->ms = 0;
    puff(f, chips, 12);
}

int foes_watched(const Foe *f, const World *w, const Prey *you)
{
    const fix dx = f->x - you->x, dz = f->z - you->z;
    if (size_of(turn_to(you->yaw, heading(dx, dz))) > DEG(40))
        return 0;
    return in_view(w, f->x, f->y + tall_of(f) * 7 / 8, f->z, you) || in_view(w, f->x, f->y + tall_of(f) / 3, f->z, you);
}

void foes_shove(Foes *z, int i, int level)
{
    Foe *f = &z->f[i];
    if (f->alive && KINDS[f->kind].weight < 8)
        f->vx += f->vx / 2 * level, f->vz += f->vz / 2 * level;
}

int foes_return(Foes *z, int i, fix x, fix y, fix zz)
{
    const Foe *const f = &z->f[i];
    int at = -1;
    for (int k = 0; k < SHOTS_MAX; k++)
        if (!z->s[k].ms)
            at = k;
    if (at < 0)
        return 0;
    const int to = heading(x - f->x, zz - f->z);
    const fix d = fmul(x - f->x, fsin(to)) + fmul(zz - f->z, fcos(to)), fast = FIX(15), t = fdiv(d < FIX_ONE ? FIX_ONE : d, fast), y0 = f->y + tall_of(f) * 2 / 3;
    z->s[at] = (Shot){.x = f->x + fsin(to) * 3 / 4, .y = y0, .z = f->z + fcos(to) * 3 / 4, .vx = fmul(fsin(to), fast), .vz = fmul(fcos(to), fast),
                      .vy = fdiv(y - y0, t) + fmul(STONE_PULL, t) / 2, .ms = 2600, .kind = F_SKELETON};
    return 1;
}

void foes_throw(Foes *z, int i, fix vx, fix vy, fix vz)
{
    Foe *f = &z->f[i];
    if (!f->alive || f->dying_ms || KINDS[f->kind].weight >= 8)
        return;
    f->vx = vx, f->vy = vy, f->vz = vz;
    f->air = KINDS[f->kind].style != S_SWIMS && !floats(KINDS[f->kind].style);
}

void foes_stopped(Foes *z, int i, fix px, fix pz)
{
    Foe *f = &z->f[i];
    if (!f->alive || f->dying_ms || KINDS[f->kind].weight > 3)
        return;
    const int from = heading(f->x - px, f->z - pz);
    if (KINDS[f->kind].style == S_SWIMS || floats(KINDS[f->kind].style))
        f->vx = fmul(fsin(from), FIX(5)), f->vz = fmul(fcos(from), FIX(5));
    else
        leap(f, from, FIX(5) / KINDS[f->kind].weight, FIX_FRAC(25, 10));
}

void foes_ail(Foes *z, int i, int fx, int level, int32_t ms)
{
    Foe *f = &z->f[i];
    if (!f->alive || f->dying_ms || ms <= 0)
        return;
    if (fx == FX_SLOW)
        f->slow_ms = ms > f->slow_ms ? ms : f->slow_ms, f->slow = (uint8_t)level;
    else if (fx == FX_WEAK)
        f->weak_ms = ms > f->weak_ms ? ms : f->weak_ms;
    else if (fx == FX_POISON && !foe_undead(f->kind))
        f->sick_ms = ms > f->sick_ms ? ms : f->sick_ms, f->sick = (uint8_t)level;
}

/* a potion of slowness on it */
static fix paced(const Foe *f, fix fast) { return !f->slow_ms ? fast : f->slow > 1 ? fast * 2 / 5 : fast * 17 / 20; }

static void ails(Foe *f, Chips *chips, int dt)
{
    f->slow_ms = f->slow_ms > dt ? f->slow_ms - dt : 0;
    f->weak_ms = f->weak_ms > dt ? f->weak_ms - dt : 0;
    if (f->sick_ms) {                                   /* poison: down to its last point */
        const int each = f->sick > 1 ? 600 : 1250;
        f->sick_ms = f->sick_ms > dt ? f->sick_ms - dt : 0;
        if ((f->sick_rest += dt) >= each) {
            f->sick_rest -= each;
            if (f->hp > 1)
                f->hp--, f->hit_ms = HIT_MS, chips_puff(chips, f->x, f->y + tall_of(f) / 2, f->z, half_of(f), 92, 158, 52, 2);
        }
    }
}

/* A cat near a puffcap or a gloomwing: 1, and the way from it. */
static int shy(const Foes *z, const Foe *f, int *away)
{
    if (f->kind != F_PUFFCAP && f->kind != F_GLOOMWING)
        return 0;
    for (int i = 0; i < z->cats; i++) {
        const fix dx = f->x - z->cat[i].x, dz = f->z - z->cat[i].z;
        if (size_of(dx) < CAT_FEARED && size_of(dz) < CAT_FEARED && size_of(f->y - z->cat[i].y) < FIX(5)) {
            *away = heading(dx, dz);
            return 1;
        }
    }
    return 0;
}

/* The lurker: shut, it is as hard as its shell; when it has seen you it opens, lets a bolt go, and shuts again. */
static int shut(const Foe *f) { return f->kind == F_LURKER && f->arm < DEG(18); }

static void lurk(Foes *z, Foe *f, const Prey *you, int after, int dt)
{
    f->ms = f->ms > dt ? f->ms - dt : 0;
    if (f->ms)
        return;
    switch (f->mood) {
    case M_WIND:                                        /* open: now */
        if (after)
            shoot(z, f, you);
        f->mood = M_ACT, f->ms = 900;
        break;
    case M_ACT:
        f->mood = M_REST, f->ms = KINDS[f->kind].rest + (int)(rnd(z) % 2000u);
        break;
    default:
        if (after)
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        else
            f->mood = M_ROAM, f->ms = 400;
    }
}

int foes_swat(Foes *z, fix x, fix y, fix zz, int yaw, int pitch, Chips *chips)
{
    for (int i = 0; i < SHOTS_MAX; i++) {
        Shot *const s = &z->s[i];
        if (!s->ms || s->kind != F_LURKER)
            continue;
        const fix dx = s->x - x, dy = s->y - y, dz = s->z - zz;
        if (size_of(dx) > FIX(4) || size_of(dy) > FIX(4) || size_of(dz) > FIX(4))
            continue;
        const fix on = fmul(fmul(dx, fsin(yaw)) + fmul(dz, fcos(yaw)), fcos(pitch)) + fmul(dy, fsin(pitch));
        const fix d2 = fmul(dx, dx) + fmul(dy, dy) + fmul(dz, dz);
        if (on < 0 || d2 > FIX(14) || d2 - fmul(on, on) > FIX_FRAC(6, 10))
            continue;
        s->ms = 0;
        chips_puff(chips, s->x, s->y, s->z, FIX_ONE / 8, 232, 226, 240, 6);
        return 1;
    }
    return 0;
}

static void step(Foes *z, Foe *f, const World *w, const Prey *you, Chips *chips, int dt)
{
    const int style = KINDS[f->kind].style;
    const fix t = FIX_FRAC(dt, 1000), dx = you->x - f->x, dz = you->z - f->z;
    Aim a = {.to = heading(dx, dz), .dy = you->y - f->y};
    a.d = fmul(dx, fsin(a.to)) + fmul(dz, fcos(a.to));
    a.off = size_of(turn_to(f->yaw, a.to));
    if (f->kind == F_GNARL && foes_watched(f, w, you)) {        /* not a twig of it stirs */
        f->speed = 0, f->seen = 1, f->lost_ms = 0, f->look_ms = 0;
        return;
    }

    /* does it see you? looked at three times a second */
    f->look_ms -= dt;
    if (f->look_ms <= 0) {
        f->look_ms = 280 + (int)(rnd(z) % 90u);
        fix sees = FIX(KINDS[f->kind].sees);
        if (you->unseen)                                /* (your armour is seen still) */
            sees = sees * 7 / 40 * (you->unseen - 1), sees = sees > FIX(2) ? sees : FIX(2);
        f->seen = a.d < sees && size_of(a.dy) < FIX(9) &&
                  (style != S_SWIMS || you->in_water || beams(f->kind)) &&
                  in_view(w, f->x, f->y + tall_of(f) * 3 / 4, f->z, you);
        if (woken(f))
            f->seen = (a.d < FIX(24) && !you->quiet) || (a.d < FIX(2) && size_of(a.dy) < FIX(3));
    }
    f->lost_ms = f->seen ? 0 : f->lost_ms < 60000 ? f->lost_ms + dt : 60000;
    int away = 0;
    const int fears = shy(z, f, &away), after = !fears && f->lost_ms < FORGET_MS && (!mild(f, w) || f->cross);
    if (fears && f->mood != M_ROAM)
        f->mood = M_ROAM, f->ms = 0;
    f->call_ms = f->kind == F_TUSKER && f->call_ms > 0 ? f->call_ms - dt : f->call_ms;
    f->dodge_ms = f->dodge_ms > dt ? f->dodge_ms - dt : 0;

    if (style == S_LURKS) {
        lurk(z, f, you, after, dt);
    } else if (style == S_SWIMS) {
        in_the_water(z, f, w, you, &a, after, dt);
    } else if (floats(style)) {
        in_the_air(z, f, w, you, &a, after, dt);
        if (fears)
            f->want = away;
    } else {
        fix goes = on_foot(z, f, w, you, &a, after, chips, dt);
        if (fears && !f->dodge_ms)
            f->want = away;
        const fix pace = paced(f, fears ? KINDS[f->kind].run : goes), fast = you->hard ? pace * 9 / 8 : pace;
        if (!f->alive)
            return;                                     /* (burst) */
        if (f->air)
            soar(f, w, t);
        if (style == S_HOPS)
            hop(z, f, w, &a, fast, after, dt);
        else if (!f->air)
            walk(z, f, w, you, fast, dt);
        /* the ground dug out from under it */
        if (!f->air && !block_solid(world_get(w, FLOOR(f->x), FLOOR(f->y) - 1, FLOOR(f->z))) &&
            !block_liquid(world_get(w, FLOOR(f->x), FLOOR(f->y), FLOOR(f->z))))
            f->air = 1, f->vx = f->vy = f->vz = 0;
    }
    f->rise = toward(f->rise, 0, 5 * t);
    if (style != S_BURSTS || f->mood != M_WIND)
        f->puff = toward(f->puff, 0, 2 * t);
    /* arms */
    const int wind = f->mood == M_WIND, hunt = f->mood == M_HUNT || f->mood == M_REST;
    const int arm = style == S_LURKS && f->mood == M_ACT ? DEG(90) : DEG(1) * (wind ? KINDS[f->kind].raise : hunt ? KINDS[f->kind].hold : gropes(f) ? 76 : 0);
    const int most = (arm < f->arm ? DEG(1500) : DEG(420)) * dt / 1000 + 1;
    f->arm = size_of(arm - f->arm) <= most ? arm : arm > f->arm ? f->arm + most : f->arm - most;
    int look = after ? turn_to(f->yaw, a.to) : 0;
    look = size_of(look) > DEG(110) ? 0 : clampi(look, -DEG(55), DEG(55));
    if (after && size_of(look - f->head) < DEG(4))
        look = f->head;
    f->head = ease_to(f->head, look, DEG(300), dt);
}

/* ---- coming and going ---- */

/* ground of the land itself, not of a house or a street */
static int wild(Block b)
{
    switch (b) {
    case B_GRASS: case B_DRY_GRASS: case B_DIRT: case B_STONE: case B_SAND: case B_RED_SAND: case B_GRAVEL:
    case B_CLAY: case B_SANDSTONE: case B_SNOW: case B_PACKED_SNOW: case B_ICE: case B_PACKED_ICE: case B_SLATE:
    case B_MUD: case B_PEAT: case B_SCREE: case B_CHALK: case B_RED_ROCK: case B_OCHRE_ROCK: case B_CREAM_ROCK:
    case B_BASALT: case B_MARBLE: case B_FLINT: case B_COAL_ORE: case B_AMBER_ORE: case B_IRON_ORE:
    case B_COPPER_ORE: case B_CRYSTAL_ORE: case B_CINDER: case B_GLOAM: case B_GLOW_MOSS: case B_BONE:
    case B_UMBRITE_ORE: case B_RUIN_BRICKS: case B_EMBER_ROCK: case B_ASH_SAND: case B_EMBER_MOSS: case B_EMBER_BRICKS:
    case B_SPARK_ORE: case B_GOLD_ORE: case B_QUARTZ_ORE: case B_TUFF: case B_DRIPSTONE: case B_MOSS: case B_MURK:
    case B_SLATE_COAL: case B_SLATE_IRON: case B_SLATE_COPPER: case B_SLATE_GOLD: case B_SLATE_SPARK: case B_SLATE_AMBER: case B_PALE_STONE:
        return 1;
    default:
        return 0;
    }
}

static int in_a_village(const World *w, int x, int z)
{
    if (w->realm != REALM_SURFACE || w->hand_built)
        return 0;
    static const int8_t round[5][2] = {{0, 0}, {6, 0}, {-6, 0}, {0, 6}, {0, -6}};
    for (int k = 0; k < 5; k++) {
        const Village *v = village_at(w->seed, x + round[k][0], z + round[k][1]);
        if (v && village_clear(v, x + round[k][0], z + round[k][1]))
            return 1;
    }
    return 0;
}

#define LIST(...) do { static const uint8_t l[] = {__VA_ARGS__}; return l[r % sizeof l]; } while (0)
/* who lives on such ground */
static int kind_for(const World *w, Block ground, int under, int y, uint32_t r)
{
    if (w->realm == REALM_END)
        LIST(F_WRAITH);
    if (w->realm == REALM_HOLLOW)
        LIST(F_KNIGHT, F_MAGMA, F_KNIGHT, F_MAGMA, F_STONEGRIM, F_WRAITH);
    if (w->realm == REALM_EMBER) {
        if (ground == B_EMBER_BRICKS)
            LIST(F_CINDER, F_CINDER, F_KNIGHT, F_MAGMA, F_CINDER);
        if (ground == B_EMBER_MOSS)
            LIST(F_TUSKER, F_TUSKER, F_DRIFTER, F_MAGMA, F_BOAR, F_TUSKER, F_BOAR);
        if (ground == B_GLOW_MOSS)
            LIST(F_WRAITH);
        if (ground == B_BASALT || ground == B_CINDER)
            LIST(F_MAGMA, F_MAGMA, F_MAGMA, F_DRIFTER);
        LIST(F_TUSKER, F_MAGMA, F_DRIFTER, F_TUSKER, F_MAGMA, F_DRIFTER, F_SKELETON);
    }
    if (under && (y < 16 || w->realm == REALM_DEEPS))
        LIST(F_ZOMBIE, F_SKELETON, F_CAVE_SPIDER, F_MAGMA, F_SLIME, F_KNIGHT, F_CAVE_SPIDER, F_SPIDER);
    if (under)
        LIST(F_ZOMBIE, F_SKELETON, F_CAVE_SPIDER, F_SLIME, F_ZOMBIE, F_SKELETON, F_PUFFCAP);
    switch (ground) {
    case B_SAND: case B_RED_SAND:
        LIST(F_MUMMY, F_MUMMY, F_SKELETON, F_SPIDER, F_GLOOMWING);
    case B_SNOW: case B_PACKED_SNOW: case B_ICE: case B_PACKED_ICE:
        LIST(F_FROST, F_FROST, F_ZOMBIE, F_SPIDER, F_WRAITH);
    case B_MUD: case B_PEAT:
        LIST(F_SLIME, F_WITCH, F_SLIME, F_ZOMBIE, F_PUFFCAP);
    case B_GRASS: case B_DIRT: case B_DRY_GRASS:
        LIST(F_ZOMBIE, F_SKELETON, F_SPIDER, F_ZOMBIE, F_PUFFCAP, F_ZOMBIE, F_SKELETON, F_SPIDER, F_GLOOMWING, F_WRAITH,
             F_WITCH, F_RAIDER, F_RAIDER);
    default:
        LIST(F_ZOMBIE, F_SKELETON, F_SPIDER, F_SKELETON, F_GLOOMWING);
    }
}
#undef LIST

static int how_many(const Foes *z, int kind)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        n += z->f[i].alive && !z->f[i].dying_ms && z->f[i].kind == kind;
    return n;
}

/* The Ember's hold (keep_gen.h): tuskers all over it, a brute or two, and beasts in the stable. */
static int kind_in_hold(const Foes *z, int dx, int dz, uint32_t r)
{
    if (dx > 4 && dz < -4 && how_many(z, F_BOAR) < 2)
        return F_BOAR;
    return r % 4 == 0 && how_many(z, F_BRUTE) < 2 ? F_BRUTE : F_TUSKER;
}

void foes_anger(Foes *z, const World *w, const Prey *you)
{
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *const f = &z->f[i];
        if (f->alive && !f->dying_ms && f->kind == F_TUSKER && size_of(f->x - you->x) < FIX(16) && size_of(f->z - you->z) < FIX(16) && size_of(f->y - you->y) < FIX(9) &&
            in_view(w, f->x, f->y + tall_of(f) * 3 / 4, f->z, you))
            f->cross = 1, f->seen = 1, f->lost_ms = 0;
    }
}

/* deep water within 8 to 18 blocks: a sea zombie in it */
static void try_water(Foes *z, const World *w, const Prey *you)
{
    int fish = 0;
    for (int i = 0; i < FOES_MAX; i++)
        fish += z->f[i].alive && (z->f[i].kind == F_SEA_ZOMBIE || beams(z->f[i].kind));       /* (they keep out of a temple) */
    if (fish >= 2)
        return;
    const int ang = (int)(rnd(z) & ANGLE_MASK), d = rnd_in(z, 8, 18);
    const int x = FLOOR(you->x + fsin(ang) * d), zz = FLOOR(you->z + fcos(ang) * d);
    for (int y = FLOOR(you->y) + 1; y > FLOOR(you->y) - 6 && y > 2; y--)
        if (block_liquid(world_get(w, x, y, zz)) && block_liquid(world_get(w, x, y - 1, zz)) &&
            block_liquid(world_get(w, x, y - 2, zz))) {
            foes_put(z, F_SEA_ZOMBIE, FIX(x) + FIX_ONE / 2, FIX(y - 2) + FIX_ONE / 4, FIX(zz) + FIX_ONE / 2, ang);
            return;
        }
}

static void try_spawn(Foes *z, const World *w, const Prey *you)
{
    const int px = FLOOR(you->x), py = FLOOR(you->y), pz = FLOOR(you->z), hollow = w->realm == REALM_HOLLOW || w->realm == REALM_EMBER || w->realm == REALM_END;
    if (you->in_water && !hollow)
        try_water(z, w, you);
    const int below = !hollow && world_underground(w, px, py + 1, pz);
    if ((!below && !hollow && !you->night) || z->calm)
        return;
    int hx = 0, hz = 0;
    const int hold = w->realm == REALM_EMBER && !w->hand_built && worldgen_ember_place(w->seed, px, pz, &hx, &hz) == EMBER_HOLD;
    const int most = hold ? FOES_MOST + 2 : FOES_MOST - 1;                     /* (and one more zombie) */
    /* a few places a try (in caves most of them are rock): on the land behind or beside you */
    for (int k = 0; k < (below ? 10 : 3) && foes_count(z) < most; k++) {
        const int ang = below || hollow ? (int)(rnd(z) & ANGLE_MASK) : you->yaw + DEG(80) + rnd_in(z, 0, DEG(200));
        const int d = below || hold ? rnd_in(z, 8, 20) : rnd_in(z, 15, 28);
        const int x = FLOOR(you->x + fsin(ang) * d), zz = FLOOR(you->z + fcos(ang) * d);
        const int up = below ? rnd_in(z, -6, 6) : hold ? rnd_in(z, 0, 1) * 5 + 2 : 9;     /* (in the hold: this floor or the next) */
        const int y = foot_at(w, x, zz, py + up, below ? py + up - 5 : py - 12, 2, 0);
        const int in_hold = hold && abs(x - hx) <= 22 && abs(zz - hz) <= 22;
        if (y < 0 || (!in_hold && !wild(world_get(w, x, y - 1, zz))))
            continue;
        const int under = !hollow && world_underground(w, x, y + 1, zz);
        if (under != below)
            continue;
        if (w->realm == REALM_DEEPS && !w->hand_built && y - DEEP_UP < DARK_TOP && worldgen_under(w->seed, x, zz) == UNDER_DARK)
            continue;                                   /* (nobody lives in the dark but what the horns call) */
        const Block on = world_get(w, x, y - 1, zz);
        const int slimes = z->full_moon && !under && (on == B_MUD || on == B_PEAT) && rnd(z) >> 9 & 3;     /* (a full moon calls them) */
        const int kind = in_hold ? kind_in_hold(z, x - hx, zz - hz, rnd(z) >> 8) : slimes ? F_SLIME : kind_for(w, on, under, y, rnd(z) >> 8);
        const fix fx = FIX(x) + FIX_ONE / 2, fz = FIX(zz) + FIX_ONE / 2;
        if (kind == F_DRIFTER) {                        /* up where there is room for it */
            int room = 1;
            for (int c = 0; c < 45 && room; c++)
                room = is_open(w, x + c % 3 - 1, y + 5 + c / 9, zz + c / 3 % 3 - 1);
            if (room && foes_count(z) < most)
                foes_put(z, kind, fx, FIX(y + 6), fz, (int)(rnd(z) & ANGLE_MASK));
            continue;
        }
        if (KINDS[kind].tall * KINDS[kind].size > 34 * 16 && foot_at(w, x, zz, y, y, 3, 0) < 0)
            continue;
        if ((below || hollow || d < 20) && in_view(w, fx, FIX(y) + FIX_FRAC(3, 2), fz, you) &&
            size_of(turn_to(you->yaw, heading(fx - you->x, fz - you->z))) < DEG(75))
            continue;                                   /* it would come out of nothing before your eyes */
        if ((!in_hold && world_lit_near(w, x, y, zz, LAMP_NEAR)) || in_a_village(w, x, zz))
            continue;
        const int at = foes_put(z, kind, fx, FIX(y), fz, (int)(rnd(z) & ANGLE_MASK));
        if (you->hard && at >= 0 && (kind == F_ZOMBIE || kind == F_SKELETON || kind == F_FROST || kind == F_MUMMY) && rnd(z) % 3 == 0)
            z->f[at].clad = 1;
        if ((kind == F_ZOMBIE || kind == F_CAVE_SPIDER || (kind == F_TUSKER && !in_hold)) && foes_count(z) < FOES_MOST && rnd(z) & 1) {   /* two of them */
            const int y2 = foot_at(w, x + 2, zz + 1, y + 1, y - 2, 2, 0);
            if (y2 > 0)
                foes_put(z, kind, fx + FIX(2), FIX(y2), fz + FIX_ONE, (int)(rnd(z) & ANGLE_MASK));
        }
        return;
    }
}

int foes_near(Foes *z, const World *w, int kind, int x, int y, int zz, int r, Chips *chips)
{
    const int most = FOES_MOST + (kind == F_GNARL) * 2;          /* (its heart calls it whoever else is about) */
    for (int k = 0; k < 24 && foes_count(z) < most; k++) {
        const int dx = rnd_in(z, -r, r), dz = rnd_in(z, -r, r);
        if (abs(dx) < 2 && abs(dz) < 2)
            continue;
        const int tall = (KINDS[kind].tall * KINDS[kind].size + 255) >> 8, at = foot_at(w, x + dx, zz + dz, y + 2, y - 3, tall < 1 ? 1 : tall, 0);
        if (at < 0)
            continue;
        const int i = foes_put(z, kind, FIX(x + dx) + FIX_ONE / 2, FIX(at), FIX(zz + dz) + FIX_ONE / 2, (int)(rnd(z) & ANGLE_MASK));
        if (i >= 0 && chips)
            puff(&z->f[i], chips, 8);
        return i;
    }
    return -1;
}

int foes_band(Foes *z, const World *w, int kind, int x, int zz, int y_hi, int y_lo, Chips *chips)
{
    const int tall = (KINDS[kind].tall * KINDS[kind].size + 255) >> 8, y = foot_at(w, x, zz, y_hi, y_lo, tall, 0);
    if (y < 0 || block_liquid(world_get(w, x, y - 1, zz)) || world_underground(w, x, y + 1, zz))
        return -1;
    const int i = foes_put(z, kind, FIX(x) + FIX_ONE / 2, FIX(y), FIX(zz) + FIX_ONE / 2, (int)(rnd(z) & ANGLE_MASK));
    if (i >= 0)
        z->f[i].band = 1, puff(&z->f[i], chips, 4);
    return i;
}

void foes_wake(Foes *z, int i)
{
    z->f[i].cross = 1, z->f[i].hp = foe_health(&z->f[i]);
    z->f[i].seen = 1, z->f[i].lost_ms = 0;
}

void foes_update(Foes *z, const World *w, const Prey *you, Chips *chips, int dt)
{
    z->blow = (Blow){0}, z->blast = 0, z->gust = 0, z->warns = 0;
    if (!you->prey) {
        for (int i = 0; i < FOES_MAX; i++)
            z->f[i].alive = 0;
        for (int i = 0; i < SHOTS_MAX; i++)
            z->s[i].ms = 0;
        for (int i = 0; i < JAWS_MAX; i++)
            z->jaw[i].ms = -JAW_MS;
        return;
    }
    dt = dt > 100 ? 100 : dt;
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *f = &z->f[i];
        if (!f->alive)
            continue;
        const fix dx = size_of(f->x - you->x), dz = size_of(f->z - you->z);
        const fix far = f->band ? BAND_OFF : FAR_OFF;
        if (dx > far || dz > far || (w->realm == REALM_END && f->y < FIX(2)) || !world_loaded(w, FLOOR(f->x), FLOOR(f->z))) {
            f->alive = 0;
            continue;
        }
        f->hit_ms = f->hit_ms > dt ? f->hit_ms - dt : 0;
        if (f->dying_ms) {
            f->dying_ms -= dt;
            if (f->dying_ms <= 0)
                f->alive = 0;
            else if (f->air)
                soar(f, w, FIX_FRAC(dt, 1000));
            continue;
        }
        ails(f, chips, dt);
        if (f->life_ms && (f->life_ms -= dt) <= 0) {
            f->life_ms = 0, f->dying_ms = DYING_MS, puff(f, chips, 4);
            continue;
        }
        f->age_ms += dt;
        if (f->age_ms > 1000 && f->band)
            f->age_ms = 0;
        if (f->age_ms > 1000) {                         /* once a second: day under the open sky, or long lost */
            f->age_ms = 0;
            const int x = FLOOR(f->x), y = FLOOR(f->y), zz = FLOOR(f->z);
            const int sun = w->realm == REALM_SURFACE && !you->night && KINDS[f->kind].style != S_SWIMS &&
                            !world_underground(w, x, y + 1, zz);
            if ((sun && rnd(z) % 4u == 0) || (f->lost_ms > 40000 && (woken(f) || dx > FIX(26) || dz > FIX(26)))) {
                f->dying_ms = DYING_MS;
                puff(f, chips, 4);
                if (sun && KINDS[f->kind].undead)       /* it goes up in flames */
                    chips_puff(chips, f->x, f->y + tall_of(f) / 2, f->z, half_of(f), 255, 160, 48, 10);
                continue;
            }
        }
        step(z, f, w, you, chips, dt);
    }
    z->ax = you->x, z->ay = you->y + you->eye * 2 / 3, z->az = you->z;
    shots_update(z, w, you, chips, dt), jaws_update(z, you, chips, dt);
    z->spawn_ms += dt;
    int hx, hz;                                         /* (the hold is full of them: they are there as you come) */
    if (z->spawn_ms >= (w->realm == REALM_EMBER && z->spawn_ms >= TRY_EVERY_MS / 4 && !w->hand_built &&
                        worldgen_ember_place(w->seed, FLOOR(you->x), FLOOR(you->z), &hx, &hz) == EMBER_HOLD ? TRY_EVERY_MS / 4 : TRY_EVERY_MS)) {
        z->spawn_ms = 0;
        try_spawn(z, w, you);
    }
}

int foes_strike(Foes *z, int i, int points, fix px, fix pz, Chips *chips, int *item, int *n)
{
    Foe *f = &z->f[i];
    *item = *n = 0;
    if (!f->alive || f->dying_ms)
        return 0;
    const int from = heading(f->x - px, f->z - pz), weight = KINDS[f->kind].weight, style = KINDS[f->kind].style;
    f->hp -= shut(f) ? (points + 2) / 5 : f->clad ? points - points / 3 : points, f->hit_ms = HIT_MS;
    f->seen = 1, f->lost_ms = 0, f->look_ms = 300;
    puff(f, chips, 3);
    f->cross |= f->kind == F_WRAITH;
    for (int k = 0; k < FOES_MAX && f->kind == F_TUSKER; k++)       /* they stand by each other */
        if (z->f[k].alive && z->f[k].kind == F_TUSKER && size_of(z->f[k].x - f->x) < FIX(14) && size_of(z->f[k].z - f->z) < FIX(14))
            z->f[k].cross = 1, z->f[k].seen = 1, z->f[k].lost_ms = 0;
    f->blink_ms = f->blink_ms < 500 ? f->blink_ms : 500;            /* (a wraith struck is soon gone) */
    const int firm = points >= FIRM;
    if (f->mood == M_WIND && firm && weight < 4 && style != S_BURSTS)
        f->mood = M_REST, f->ms = 450;                  /* a blow in time stops its own */
    else if (f->mood == M_WIND && !firm && weight < 4 && style != S_BURSTS)
        f->ms = f->ms + 250 < KINDS[f->kind].wind ? f->ms + 250 : KINDS[f->kind].wind;      /* only put off */
    else if (f->mood == M_WIND && style == S_BURSTS)
        f->ms = f->ms + 350 < KINDS[f->kind].wind ? f->ms + 350 : KINDS[f->kind].wind;
    if (style == S_LURKS) {
        f->vx = f->vy = f->vz = 0;
    } else if (style == S_SWIMS || floats(style)) {
        f->vx = fmul(fsin(from), FIX(6)), f->vz = fmul(fcos(from), FIX(6));
        if (f->mood == M_ACT)
            f->mood = M_REST, f->ms = KINDS[f->kind].rest;
    } else {
        leap(f, from, (firm ? FIX(6) : FIX(3)) / weight, weight < 4 && firm ? FIX_FRAC(40, 10) : FIX_FRAC(15, 10));
    }
    if (f->hp > 0)
        return 0;
    z->slain++;
    f->dying_ms = DYING_MS;
    puff(f, chips, 8);
    if (style == S_HOPS && !f->small) {                 /* it falls in two */
        for (int k = 0; k < 2; k++) {
            const int side = from + (k ? DEG(90) : -DEG(90));
            const int c = foes_put(z, f->kind, f->x, f->y, f->z, from + DEG(180));
            if (c < 0)
                break;
            Foe *s = &z->f[c];
            s->small = 1, s->hp = foe_health(s), s->seen = 1, s->lost_ms = 0, s->mood = M_HUNT, s->ms = 600;
            leap(s, side, FIX(3), FIX(4));
        }
        return 1;
    }
    if (style == S_HOPS && rnd(z) & 1)
        return 1;                                       /* (two of them: half as often each) */
    *item = rnd(z) % 5u == 0 ? KINDS[f->kind].rare : KINDS[f->kind].drop;
    if (f->kind == F_ZOMBIE && *item == I_IRON)          /* or what it had with it out of some field */
        *item = (Item)(rnd(z) % 3u == 0 ? I_CARROT : rnd(z) % 2u ? I_POTATO : I_IRON);
    *n = *item == KINDS[f->kind].drop ? rnd_in(z, KINDS[f->kind].least, KINDS[f->kind].most) : 1;
    return 1;
}

int foes_barter(Foes *z, int i, int *item, int *n)
{
    static const struct { Item item; uint8_t least, most; } GIVES[] = {
        {I_QUARTZ, 4, 9}, {0, 1, 1}, {I_STRING, 3, 8}, {I_POWDER, 2, 4}, {I_ARROW, 6, 16}, {I_IRON, 2, 5},
        {I_LEATHER, 2, 6}, {I_EMBER_ROD, 1, 1}, {I_COAL, 6, 12}, {I_PEARL, 1, 2}, {I_CRYSTAL, 1, 2}, {I_SPARK_DUST, 5, 12}};
    Foe *f = &z->f[i];
    if (!f->alive || f->dying_ms || f->kind != F_TUSKER || f->cross || f->call_ms > 0)
        return 0;
    const int k = rnd_in(z, 0, (int)(sizeof GIVES / sizeof *GIVES) - 1);
    *item = k == 1 ? ITEM_OF(B_OBSIDIAN) : GIVES[k].item, *n = rnd_in(z, GIVES[k].least, GIVES[k].most);
    f->call_ms = 2500, f->walk_ms = -2500;
    return 1;
}

int foes_pick(const Foes *z, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist, fix *dist)
{
    int best = -1;
    fix best_t = max_dist;
    const fix o[3] = {ox, oy, oz}, d[3] = {dx, dy, dz};
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *f = &z->f[i];
        if (!f->alive || f->dying_ms)
            continue;
        const fix r = half_of(f) + FIX_FRAC(3, 16), y = f->y + f->rise;      /* a little room: they don't stand still */
        const fix lo[3] = {f->x - r, y - FIX_ONE / 16, f->z - r}, hi[3] = {f->x + r, y + tall_of(f) + FIX_ONE / 8, f->z + r};
        const fix t = ray_box(o, d, lo, hi, best_t);
        if (t >= 0)
            best = i, best_t = t;
    }
    if (best >= 0 && dist)
        *dist = best_t;
    return best;
}

/* ---- shapes: art/make_creatures.py's, or a texture pack's (textures.h) ---- */

enum { P_BODY, P_HEAD, P_LEG_L, P_LEG_R, P_ARM_L, P_ARM_R, P_SIDE_L, P_SIDE_R, P_WING, P_TAIL, P_SPLAY, P_LOAD, P_SPIN, P_SPIKE, P_LID };
/* P_SPLAY: a spider's leg, from its root out and down; P_LOAD: only while it draws back; P_SPIN: goes round it;
 * P_SPIKE: out and in from its middle; P_LID: up and round as it opens */

/* (y, z) turned by `tilt` round (py, pz); forward ends go up */
static void tip(fix *y, fix *z, fix py, fix pz, int tilt)
{
    const fix s = fsin(tilt), c = fcos(tilt), ry = *y - py, rz = *z - pz;
    *y = py + fmul(ry, c) + fmul(rz, s), *z = pz + fmul(rz, c) - fmul(ry, s);
}

static int one_foe(const Foe *f, int group, RBox *out, int max)
{
    int n = 0;
    fix size = scale_of(f);
    /* look 1: about to do its worst */
    const PicModel *pm = pic_foe(f->kind, f->mood == M_WIND);
    const int style = KINDS[f->kind].style;
    /* beaten, those with legs topple over backwards and are gone; the others shrink away */
    const int topples = style == S_BITES || style == S_THROWS;
    int fall = 0;
    if (f->dying_ms && topples) {
        const int t = clampi(DYING_MS - f->dying_ms, 0, DYING_MS - SHRINK_MS);
        fall = DEG(88) * t / (DYING_MS - SHRINK_MS) * t / (DYING_MS - SHRINK_MS);      /* faster and faster */
        size = f->dying_ms < SHRINK_MS ? size / SHRINK_MS * f->dying_ms : size;
    } else if (f->dying_ms) {
        size = size / DYING_MS * f->dying_ms;
    }
    size += fmul(size, f->puff) * 2 / 5;
    const fix s = fsin(f->yaw), c = fcos(f->yaw);
    const int turned = fall ? 0 : f->head;
    const fix hs = fsin(f->yaw + turned), hc = fcos(f->yaw + turned);
    const fix neck = FIX(pm->neck), hip = FIX(pm->hip), shoulder = FIX(pm->shoulder);
    const fix swing = fmul(f->gait, fsin(f->stride));
    const int legs = (int)(swing * DEG(32) >> 16);
    fix up = 0, wave = 0;               /* it bobs as it floats; tails and rags wave */
    if (style == S_SHOOTS)
        up = fsin(f->beat) * 3 / 2, wave = fsin(f->beat + DEG(90));
    else if (style == S_SWIMS)
        wave = fsin(f->beat) * 2;
    else
        wave = swing;
    const int flap = style == S_SWOOPS ? f->mood == M_ACT ? DEG(24) : (int)(fsin(f->beat) * DEG(42) >> 16) : 0;
    if (style == S_SWOOPS)
        up = -fsin(f->beat) * 3 / 2;
    if (f->mood == M_WIND && style == S_LEAPS)
        up = -FIX(2);                   /* crouched */
    /* a slime is stretched by its hop, and flat for a moment after it */
    const fix wide = style != S_HOPS ? FIX_ONE : f->air ? FIX_FRAC(15, 16) : f->beat > 60 ? FIX_FRAC(17, 16) : FIX_ONE;
    const fix high = style != S_HOPS ? FIX_ONE : f->air ? FIX_FRAC(18, 16) : f->beat > 60 ? FIX_FRAC(13, 16) : FIX_ONE;
    int tint = 0, tr = 255, tg = 40, tb = 30, worn = 0;
    if (f->hit_ms || f->dying_ms)
        tint = 130;
    else if (f->puff && f->mood == M_WIND && (f->ms / 130 & 1))
        tint = 110, tg = 236, tb = 190;                      /* about to burst: it flickers pale */
    else if (f->charged && f->age_ms / 125 & 1)
        tint = 90, tr = 90, tg = 170, tb = 255;
    for (int k = 0; k < pm->n && n < max; k++) {
        const PicPart *q = &pm->p[k];
        if (q->part == P_LOAD && f->mood != M_WIND)
            continue;
        fix lx = q->x * (FIX_ONE / 16), ly = q->y * (FIX_ONE / 16), lz = q->z * (FIX_ONE / 16), ps = s, pc = c;
        fix hx = q->hx * (FIX_ONE / 256), hy = q->hy * (FIX_ONE / 256), hz = q->hz * (FIX_ONE / 256);
        int yaw = f->yaw, tilt = 0;
        switch (q->part) {
        case P_LEG_L: case P_LEG_R:
            tilt = q->part == P_LEG_L ? legs : -legs;
            tip(&ly, &lz, hip, lz, tilt);
            break;
        case P_ARM_L: case P_ARM_R: case P_LOAD:
            tilt = f->arm + (q->part == P_ARM_L ? -legs : legs) * (gropes(f) ? 1 : 6) / 8;
            if (q->part == P_ARM_L && f->kind == F_WITCH)
                tilt = -legs;                                /* only the other one throws */
            tip(&ly, &lz, shoulder, 0, tilt);
            break;
        case P_SIDE_L: case P_SIDE_R: {
            const fix w = q->part == P_SIDE_L ? swing : -swing;
            lz += w * 3 / 2;
            const fix lift = fmul(f->gait, fcos(f->stride));
            const fix l = q->part == P_SIDE_L ? lift : -lift;
            ly += l > 0 ? l * 3 / 4 : 0;
            break;
        }
        case P_SPLAY: {                                      /* out, down, and forward or back by its place */
            const int side = q->x < 0 ? -1 : 1, odd = (k & 1) ^ (k >> 1 & 1);
            const int by = q->z * DEG(17) / 16 + (int)(swing * (odd ? DEG(20) : -DEG(20)) >> 16);
            const int a = side * (DEG(90) - by), down = f->air ? DEG(8) : DEG(38);
            const fix out_by = fmul(q->hz * (FIX_ONE / 16), fcos(down));
            lx += fmul(out_by, fsin(a)), lz += fmul(out_by, fcos(a)), ly -= fmul(q->hz * (FIX_ONE / 16), fsin(down));
            yaw += a, tilt = -down;
            break;
        }
        case P_WING: {
            const int side = q->x < 0 ? -1 : 1;
            const fix root = side * FIX(2), out_by = (lx - root) * side;
            lx = root + side * fmul(out_by, fcos(flap)), ly += fmul(out_by, fsin(flap));
            yaw += DEG(90), tilt = side * flap;
            const fix t = hx;
            hx = hz, hz = t;
            break;
        }
        case P_SPIN: {
            const fix ss = fsin(f->beat), sc = fcos(f->beat), was = lx;
            lx = fmul(lx, sc) + fmul(lz, ss), lz = fmul(lz, sc) - fmul(was, ss);
            break;
        }
        case P_SPIKE:
            lx = fmul(lx, FIX_FRAC(7, 8) + fsin(f->beat) / 6), lz = fmul(lz, FIX_FRAC(7, 8) + fsin(f->beat) / 6);
            ly = FIX(8) + fmul(ly - FIX(8), FIX_FRAC(7, 8) + fsin(f->beat) / 6);
            break;
        case P_LID:
            ly += fmul(FIX(8), FIX_FRAC(f->arm, DEG(90)));
            yaw += f->arm * 2;
            break;
        case P_TAIL:
            lx += fmul(wave, size_of(q->z) * (FIX_ONE / 128));
            break;
        default:
            break;
        }
        ly += up;
        if (style == S_HOPS)
            ly = fmul(ly, high), lx = fmul(lx, wide), lz = fmul(lz, wide), hy = fmul(hy, high), hx = fmul(hx, wide), hz = fmul(hz, wide);
        if (q->part == P_HEAD) {         /* turned about the neck */
            yaw += turned, ps = hs, pc = hc;
            lz -= neck;
        }
        if (fall)                        /* over its heels */
            tip(&ly, &lz, 0, -FIX(3), fall), tilt += fall;
        RBox *b = &out[n++];
        lx = fmul(lx, size) / 16, lz = fmul(lz, size) / 16;
        b->x = f->x + fmul(lx, pc) + fmul(lz, ps);
        b->z = f->z - fmul(lx, ps) + fmul(lz, pc);
        if (q->part == P_HEAD)
            b->x += fmul(fmul(neck, size) / 16, s), b->z += fmul(fmul(neck, size) / 16, c);
        b->y = f->y + f->rise + fmul(ly, size) / 16;
        b->hx = fmul(hx, size), b->hy = fmul(hy, size), b->hz = fmul(hz, size);
        b->yaw = yaw & ANGLE_MASK, b->tilt = (tilt + q->tilt) & ANGLE_MASK;
        b->r = b->g = b->b = 255, b->glow = q->flags & 1;
        b->skin = b->front = 0, b->pic = q;
        b->tint = (uint8_t)tint, b->tr = (uint8_t)tr, b->tg = (uint8_t)tg, b->tb = (uint8_t)tb;
        b->group = (uint8_t)group, b->same = 0;
        const int part = q->part == P_HEAD ? 1 : q->part == P_BODY ? 2 : 0;
        if (f->clad && part & ~worn && n < max) {            /* its helmet, its breastplate */
            RBox *const iron = &out[n++];
            *iron = *b, iron->pic = 0, worn |= part;
            iron->hx += FIX_ONE / 28, iron->hz += FIX_ONE / 28;
            if (part == 1)
                iron->hy = b->hy / 2 + FIX_ONE / 50, iron->y += b->hy - iron->hy + FIX_ONE / 28;
            iron->r = iron->g = (uint8_t)(part == 1 ? 196 : 176), iron->b = (uint8_t)(part == 1 ? 202 : 184), iron->glow = 0;
        }
    }
    if (f->captain && !f->dying_ms && n + 3 <= max) {       /* a banner on its back */
        static const struct { int8_t y, hx, hy, hz; uint8_t r, g, b; } FLAG[3] = {{34, 6, 36, 6, 104, 74, 44}, {42, 72, 84, 5, 222, 220, 212}, {44, 36, 34, 8, 70, 74, 82}};
        for (int k = 0; k < 3; k++) {
            RBox *b = &out[n++];
            *b = (RBox){.x = f->x - fsin(f->yaw) * 5 / 16, .y = f->y + f->rise + FLAG[k].y * (FIX_ONE / 16), .z = f->z - fcos(f->yaw) * 5 / 16, .hx = FLAG[k].hx * (FIX_ONE / 256) * 3 / 2,
                        .hy = FLAG[k].hy * (FIX_ONE / 256) * (k ? 3 : 8) / 2, .hz = FLAG[k].hz * (FIX_ONE / 256), .yaw = f->yaw, .r = FLAG[k].r, .g = FLAG[k].g, .b = FLAG[k].b,
                        .tint = (uint8_t)tint, .tr = 255, .tg = 40, .tb = 30, .group = (uint8_t)group};
        }
    }
    return n;
}

int foes_boxes(const Foes *z, int group, RBox *out, int max)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        if (z->f[i].alive)
            n += one_foe(&z->f[i], group + i, out + n, max - n);
    for (int i = 0; i < FOES_MAX && n < max; i++) {         /* a beam: thin and dark, then broad and bright */
        const Foe *f = &z->f[i];
        if (!f->alive || f->dying_ms || !beams(f->kind) || f->mood != M_WIND)
            continue;
        const int of = KINDS[f->kind].wind, k = (of - f->ms) * 256 / of;
        const fix ex = f->x + fmul(fsin(f->yaw), half_of(f)), ey = f->y + tall_of(f) * 5 / 8, ez = f->z + fmul(fcos(f->yaw), half_of(f));
        fix dx = z->ax - ex, dy = z->ay - ey, dz = z->az - ez, flat = fsqrt(fmul(dx, dx) + fmul(dz, dz)), len = fsqrt(fmul(flat, flat) + fmul(dy, dy));
        if (len > FIX_ONE * 3 / 2) {                        /* (it ends before your eyes: a box that reached behind them would not be drawn) */
            const int part = (int)(((int64_t)(len - FIX_ONE) << 8) / len);
            dx = dx / 256 * part, dy = dy / 256 * part, dz = dz / 256 * part, flat = flat / 256 * part, len -= FIX_ONE;
        }
        out[n++] = (RBox){.x = ex + dx / 2, .y = ey + dy / 2, .z = ez + dz / 2, .hx = FIX_ONE / 32 + k * 12, .hy = FIX_ONE / 32 + k * 12, .hz = len / 2,
                          .yaw = heading(dx, dz) & ANGLE_MASK, .tilt = heading(dy, flat), .r = (uint8_t)(110 + k / 2), .g = (uint8_t)(60 + k * 180 / 256), .b = (uint8_t)(150 - k / 4), .glow = 1};
    }
    for (int i = 0; i < JAWS_MAX && n + 2 <= max; i++) {     /* two rows of teeth: up out of the ground, shut, and down again */
        const int ms = z->jaw[i].ms;
        if (ms <= -JAW_MS || ms > 320)
            continue;
        const int up = ms > 0 ? 320 - ms : ms < -450 ? (ms + JAW_MS) * 320 / 250 : 320;
        const int open = ms > 90 ? DEG(38) : ms > 0 ? DEG(38) * ms / 90 : 0;
        for (int k = 0; k < 2; k++) {
            const int a = z->jaw[i].yaw + (k ? DEG(180) : 0);
            const fix lean = fmul(fsin(open), FIX_FRAC(3, 8)) + FIX_ONE / 12;
            out[n++] = (RBox){.x = z->jaw[i].x + fmul(fsin(a), lean), .y = z->jaw[i].y + FIX_FRAC(up, 320) * 11 / 16 - FIX_FRAC(3, 8), .z = z->jaw[i].z + fmul(fcos(a), lean),
                              .hx = FIX_FRAC(5, 16), .hy = FIX_FRAC(3, 8), .hz = FIX_ONE / 14, .yaw = a & ANGLE_MASK, .tilt = open, .r = 206, .g = 196, .b = 172};
        }
    }
    for (int i = 0; i < SHOTS_MAX && n < max; i++) {
        const Shot *s = &z->s[i];
        if (!s->ms)
            continue;
        RBox *b = &out[n++];
        int r, g, bl;
        burst_colour(s->kind, &r, &g, &bl);
        if (s->kind == F_GALE) {
            *b = (RBox){.x = s->x, .y = s->y, .z = s->z, .hx = FIX_ONE / 6, .hy = FIX_ONE / 6, .hz = FIX_ONE / 6, .yaw = s->ms * 4 & ANGLE_MASK, .r = 214, .g = 230, .b = 242, .glow = 1};
            continue;
        }
        const int arrow = s->kind == F_SKELETON || s->kind == F_FROST || s->kind == F_RAIDER, ball = s->kind == F_DRIFTER;
        *b = (RBox){.x = s->x, .y = s->y, .z = s->z, .r = (uint8_t)r, .g = (uint8_t)g, .b = (uint8_t)bl, .glow = !arrow};
        const int brew = s->kind == F_WITCH;
        b->hx = b->hy = arrow ? FIX_ONE / 32 : FIX_ONE / 10, b->hz = arrow ? FIX_ONE * 5 / 16 : brew ? FIX_ONE / 8 : FIX_ONE / 4;
        if (ball)
            b->hx = b->hy = b->hz = FIX_ONE * 5 / 16, b->r = 255, b->g = 140, b->b = 56;
        /* an arrow lies along its flight; a bottle tumbles */
        const int a = heading(s->vx, s->vz);
        const fix along = fmul(s->vx, fsin(a)) + fmul(s->vz, fcos(a));
        b->yaw = a, b->tilt = brew ? s->ms * 5 & ANGLE_MASK : heading(s->vy, along);
    }
    return n;
}
