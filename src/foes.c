#include "foes.h"
#include "gait.h"
#include "items.h"
#include "skins.h"
#include "village.h"

#define TRY_EVERY_MS 4000                 /* a try at bringing one in */
#define FIRST_WAIT_MS 15000               /* none for so long after you wake or arrive */
#define FAR_OFF FIX(44)                   /* further from you than this they are let go */
#define FORGET_MS 5000                    /* out of sight for so long: it gives up */
#define HIT_MS 260
#define FIRM 4                            /* a blow of so many points (any sword's) stops one in its own, and
                                           * throws it back; a weaker one nudges it and puts it off */
#define DYING_MS 560
#define SHRINK_MS 180                     /* the end of that, for those who topple over first */
#define PULL FIX(20)                      /* gravity for leaps and falls */
#define STONE_PULL FIX(12)

/* how one moves and strikes */
enum { S_BITES, S_LEAPS, S_THROWS, S_BURSTS, S_SHOOTS, S_SWOOPS, S_HOPS, S_SWIMS };

static const struct {
    const char *name;
    uint8_t style, hp, bite, sees;        /* sees you from so many blocks */
    uint8_t tall, half, hip, shoulder;    /* in 1/16, before its size */
    uint8_t size;                         /* 1/16: 16 as its boxes say */
    uint8_t weight;                       /* a blow moves it 1/weight as far */
    uint8_t climbs;                       /* blocks at a step */
    uint8_t hold, raise;                  /* its arms, degrees up: after you, drawing back */
    uint8_t undead;                       /* burns up at sunrise (the others crumble) */
    int16_t wind, rest;                   /* ms: drawing back, and until the next */
    fix walk, run;                        /* blocks a second */
    int turn;                             /* angle steps a second */
    uint8_t drop, least, most, rare;      /* what it leaves; one time in five `rare` instead */
} KINDS[F_KINDS] = {
#define PACE(w, r) FIX_FRAC(w, 10), FIX_FRAC(r, 10)
    [F_ZOMBIE] = {"ZOMBIE", S_BITES, 20, 3, 16, 32, 5, 12, 22, 16, 1, 1, 84, 150, 1, 600, 1100,
                  PACE(8, 23), DEG(170), B_WHEAT, 1, 2, I_IRON},
    [F_SKELETON] = {"SKELETON", S_THROWS, 16, 3, 17, 32, 5, 12, 22, 16, 1, 1, 40, 88, 1, 900, 1500,
                    PACE(9, 24), DEG(240), B_BONE, 1, 2, I_COAL},
    [F_SPIDER] = {"SPIDER", S_LEAPS, 14, 2, 18, 15, 9, 0, 0, 16, 1, 2, 0, 0, 0, 420, 1300,
                  PACE(12, 40), DEG(300), I_COPPER, 1, 1, I_AMBER},
    [F_SLIME] = {"SLIME", S_HOPS, 14, 3, 14, 15, 8, 0, 0, 16, 1, 1, 0, 0, 0, 0, 1700,
                 PACE(14, 28), DEG(300), B_CLAY, 1, 2, I_CRYSTAL},
    [F_WITCH] = {"WITCH", S_THROWS, 18, 3, 15, 34, 5, 0, 20, 16, 1, 1, 15, 150, 0, 900, 2300,
                 PACE(8, 22), DEG(220), B_GLASS, 1, 3, B_LANTERN},
    [F_MUMMY] = {"MUMMY", S_BITES, 28, 4, 15, 32, 5, 12, 22, 16, 2, 1, 78, 145, 1, 700, 1300,
                 PACE(7, 19), DEG(150), I_COPPER, 1, 2, I_AMBER},
    [F_FROST] = {"FROST SKELETON", S_THROWS, 16, 2, 17, 32, 5, 12, 22, 16, 1, 1, 40, 88, 1, 900, 1600,
                 PACE(9, 24), DEG(240), B_BONE, 1, 2, B_PACKED_ICE},
    [F_GLOOMWING] = {"GLOOMWING", S_SWOOPS, 8, 2, 18, 12, 8, 0, 0, 16, 1, 0, 0, 0, 0, 350, 2600,
                     PACE(14, 42), DEG(330), B_BERRY_BUSH, 1, 2, I_AMBER},
    [F_WRAITH] = {"WRAITH", S_BITES, 16, 4, 16, 34, 5, 0, 20, 16, 1, 1, 30, 140, 1, 650, 1200,
                  PACE(9, 26), DEG(240), I_AMBER, 1, 1, I_CRYSTAL},
    [F_PUFFCAP] = {"PUFFCAP", S_BURSTS, 12, 10, 14, 24, 7, 0, 0, 16, 1, 1, 0, 0, 0, 1500, 0,
                   PACE(7, 26), DEG(200), B_GLOWCAP, 1, 1, I_COAL},
    [F_CAVE_SPIDER] = {"CAVE SPIDER", S_LEAPS, 8, 2, 15, 15, 9, 0, 0, 10, 1, 2, 0, 0, 0, 380, 1100,
                       PACE(12, 43), DEG(330), I_COAL, 1, 2, I_CRYSTAL},
    [F_SEA_ZOMBIE] = {"SEA ZOMBIE", S_SWIMS, 16, 3, 14, 32, 5, 12, 22, 16, 1, 0, 86, 86, 1, 0, 1700,
                      PACE(8, 26), DEG(240), I_COPPER, 1, 1, I_CRYSTAL},
    [F_KNIGHT] = {"BONE KNIGHT", S_BITES, 24, 5, 16, 32, 5, 12, 22, 17, 2, 1, 20, 150, 1, 600, 1200,
                  PACE(9, 27), DEG(220), B_BONE, 1, 3, I_UMBRITE},
    [F_MAGMA] = {"MAGMA SLIME", S_HOPS, 18, 4, 14, 15, 8, 0, 0, 17, 1, 1, 0, 0, 0, 0, 1800,
                 PACE(14, 26), DEG(300), I_COAL, 1, 3, I_UMBRITE},
    [F_GLARELING] = {"GLARELING", S_SHOOTS, 12, 3, 20, 26, 7, 0, 0, 16, 1, 0, 0, 0, 0, 900, 2000,
                     PACE(7, 22), DEG(260), I_AMBER, 1, 2, I_CRYSTAL},
    [F_STONEGRIM] = {"STONEGRIM", S_BITES, 40, 7, 16, 40, 10, 12, 30, 16, 4, 1, 12, 140, 0, 900, 1500,
                     PACE(6, 18), DEG(120), I_UMBRITE, 1, 2, I_UMBRITE},
#undef PACE
};

const char *foe_name(int kind) { return KINDS[kind].name; }
int foe_health(const Foe *f) { return f->small ? 5 : KINDS[f->kind].hp; }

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
static int floats(int style) { return style == S_SHOOTS || style == S_SWOOPS; }

void foes_reset(Foes *z, uint32_t seed)
{
    for (int i = 0; i < FOES_MAX; i++)
        z->f[i].alive = 0;
    for (int i = 0; i < SHOTS_MAX; i++)
        z->s[i].ms = 0;
    z->blow = (Blow){0};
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
    const uint8_t b = world_get(w, x, y, z);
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

/* ---- blows ---- */

static void hit_you(Foes *z, const Foe *f, int points, fix push, fix up)
{
    const int a = f->yaw;
    z->blow.points += points;
    z->blow.vx = fmul(fsin(a), push), z->blow.vz = fmul(fcos(a), push), z->blow.vy = up;
    z->blow.by = f->kind;
}

/* what each shoots or throws: how fast, how much it falls */
static fix shot_speed(int kind) { return FIX(kind == F_GLARELING ? 8 : kind == F_WITCH ? 9 : 15); }
static fix shot_pull(int kind) { return kind == F_GLARELING ? 0 : STONE_PULL; }

/* one goes from it at your chest */
static void shoot(Foes *z, const Foe *f, const Prey *you)
{
    Shot *s = 0;
    for (int i = 0; i < SHOTS_MAX && !s; i++)
        if (!z->s[i].ms)
            s = &z->s[i];
    if (!s)
        return;
    const fix dx = you->x - f->x, dz = you->z - f->z, fast = shot_speed(f->kind);
    const int to = heading(dx, dz);
    fix d = fmul(dx, fsin(to)) + fmul(dz, fcos(to));
    d = d < FIX_ONE ? FIX_ONE : d;
    const fix t = fdiv(d, fast), y = f->y + tall_of(f) * 2 / 3;
    s->x = f->x + fsin(to) / 2, s->y = y, s->z = f->z + fcos(to) / 2;
    s->vx = fmul(fsin(to), fast), s->vz = fmul(fcos(to), fast);
    s->vy = fdiv(you->y + you->eye * 2 / 3 - y, t) + fmul(shot_pull(f->kind), t) / 2;
    s->ms = 2600, s->kind = f->kind;
}

static void burst_colour(int kind, int *r, int *g, int *b)
{
    static const uint8_t C[F_KINDS][3] = {
        {104, 138, 84}, {212, 208, 194}, {66, 56, 60}, {116, 196, 92}, {120, 214, 96}, {206, 190, 146},
        {188, 226, 244}, {140, 120, 150}, {104, 112, 132}, {226, 190, 110}, {60, 84, 100}, {84, 146, 128},
        {84, 80, 92}, {236, 120, 40}, {180, 110, 250}, {92, 86, 102}};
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
    const fix reach = FIX_FRAC(42, 10);
    if (d < reach && in_view(w, f->x, f->y + FIX_ONE, f->z, you)) {
        f->yaw = to;
        const int points = FLOOR(fdiv(reach - d, FIX(3)) * KINDS[f->kind].bite);
        hit_you(z, f, clampi(points, 1, KINDS[f->kind].bite), FIX(6), FIX(5));
    }
    f->alive = 0;
}

static void shots_update(Foes *z, const World *w, const Prey *you, Chips *chips, int dt)
{
    for (int i = 0; i < SHOTS_MAX; i++) {
        Shot *s = &z->s[i];
        if (!s->ms)
            continue;
        s->ms = s->ms > dt ? s->ms - dt : 0;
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
                z->blow.points += KINDS[s->kind].bite;
                z->blow.vx = s->vx / 3, z->blow.vz = s->vz / 3, z->blow.vy = FIX(2);
                z->blow.by = s->kind;
                if (s->kind == F_FROST || s->kind == F_WITCH)
                    z->blow.chill_ms = 2500;
            }
            if (hits || !world_loaded(w, FLOOR(s->x), FLOOR(s->z)) ||
                block_solid(world_get(w, FLOOR(s->x), FLOOR(s->y), FLOOR(s->z)))) {
                chips_puff(chips, s->x - fmul(s->vx, t), s->y - fmul(s->vy, t), s->z - fmul(s->vz, t),
                           FIX_ONE / 16, r, g, b, 5);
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

/* those on legs (and the hoppers): the mood, and how fast it would like to go */
static fix on_foot(Foes *z, Foe *f, const World *w, const Prey *you, const Aim *a, int after, Chips *chips, int dt)
{
    if (f->kind == F_WRAITH && after) {
        f->blink_ms = f->blink_ms > dt ? f->blink_ms - dt : 0;
        if (!f->blink_ms && ((f->mood == M_HUNT && a->d > FIX(4)) || f->mood == M_REST))      /* (or after a blow) */
            blink(z, f, w, you, chips);
    }
    const int style = KINDS[f->kind].style, bite = f->small ? 1 : KINDS[f->kind].bite;
    const fix run = KINDS[f->kind].run;
    f->ms = f->ms > dt ? f->ms - dt : 0;
    if (f->mood == M_ACT) {                         /* in a leap: teeth first */
        if (!f->bitten && able_to_reach(f, a, 0) && in_view(w, f->x, f->y + tall_of(f) / 2, f->z, you))
            f->bitten = 1, hit_you(z, f, bite, FIX(5), FIX_FRAC(35, 10));
        if (!f->air)
            f->mood = M_REST, f->ms = KINDS[f->kind].rest;
        return 0;
    }
    if (f->mood == M_WIND) {
        if (style == S_BURSTS) {
            f->puff = FIX_ONE - FIX(f->ms) / KINDS[f->kind].wind;
            if (a->d > FIX_FRAC(44, 10) || !after)
                f->mood = M_HUNT;
            else if (!f->ms)
                burst(z, f, w, you, chips);
            return 0;
        }
        f->want = style == S_LEAPS ? f->want : a->to;
        if (f->ms)
            return 0;
        f->mood = M_REST, f->ms = KINDS[f->kind].rest;
        if (style == S_THROWS) {
            shoot(z, f, you);
        } else if (style == S_LEAPS) {
            const fix fast = fdiv(a->d, FIX_FRAC(45, 100));
            f->mood = M_ACT, f->bitten = 0;
            leap(f, a->to, fast < FIX(3) ? FIX(3) : fast > FIX(8) ? FIX(8) : fast, FIX_FRAC(45, 10));
        } else if (f->seen && able_to_reach(f, a, FIX_FRAC(5, 16)) && a->off < DEG(65)) {
            if (KINDS[f->kind].weight > 2)
                hit_you(z, f, bite, FIX(11), FIX_FRAC(65, 10));        /* the stonegrim's */
            else
                hit_you(z, f, bite, FIX(5), FIX_FRAC(35, 10));
        }
        return 0;
    }
    if (!after) {
        f->mood = M_ROAM;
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
        if (a->d < FIX_FRAC(23, 10) && size_of(a->dy) < FIX(2) && f->seen)
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        return run;
    }
    if (style == S_LEAPS) {
        if (a->d < FIX_FRAC(38, 10) && a->off < DEG(20) && size_of(a->dy) < FIX_FRAC(3, 2) && f->seen && !f->air)
            f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
        return f->mood == M_WIND ? 0 : run;
    }
    if (style != S_HOPS && f->seen && able_to_reach(f, a, 0) && a->off < DEG(45)) {      /* (not through a wall) */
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
    const int swoops = KINDS[f->kind].style == S_SWOOPS;
    fix fast = 0, high;
    int way = f->yaw;
    f->ms = f->ms > dt ? f->ms - dt : 0;
    f->beat = (f->beat + dt * (swoops ? f->mood == M_ACT ? 5 : 10 : 2)) & ANGLE_MASK;
    if (!after) {
        f->mood = M_ROAM, fast = roam(z, f, dt), way = f->yaw;
        high = ground_under(w, f) + (swoops ? FIX(3) : FIX_FRAC(12, 10));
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
        high = you->y + FIX_FRAC(9, 10);
        if (f->mood == M_WIND) {
            if (!f->ms) {
                shoot(z, f, you);
                f->mood = M_HUNT, f->ms = KINDS[f->kind].rest;
                f->side ^= rnd(z) & 1;
            }
        } else {
            if (!f->ms && f->seen && a->off < DEG(20) && a->d < FIX(15))
                f->mood = M_WIND, f->ms = KINDS[f->kind].wind;
            if (a->d < FIX(5))
                way = (a->to + DEG(180)) & ANGLE_MASK, fast = run;
            else if (a->d > FIX(9) || !f->seen)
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

static void in_the_water(Foes *z, Foe *f, const World *w, const Prey *you, const Aim *a, int after, int dt)
{
    const fix t = FIX_FRAC(dt, 1000);
    fix fast, up = 0;
    f->ms = f->ms > dt ? f->ms - dt : 0;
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

static void step(Foes *z, Foe *f, const World *w, const Prey *you, Chips *chips, int dt)
{
    const int style = KINDS[f->kind].style;
    const fix t = FIX_FRAC(dt, 1000), dx = you->x - f->x, dz = you->z - f->z;
    Aim a = {.to = heading(dx, dz), .dy = you->y - f->y};
    a.d = fmul(dx, fsin(a.to)) + fmul(dz, fcos(a.to));
    a.off = size_of(turn_to(f->yaw, a.to));

    /* does it see you? looked at three times a second */
    f->look_ms -= dt;
    if (f->look_ms <= 0) {
        f->look_ms = 280 + (int)(rnd(z) % 90u);
        f->seen = a.d < FIX(KINDS[f->kind].sees) && size_of(a.dy) < FIX(9) &&
                  (style != S_SWIMS || you->in_water) &&
                  in_view(w, f->x, f->y + tall_of(f) * 3 / 4, f->z, you);
    }
    f->lost_ms = f->seen ? 0 : f->lost_ms < 60000 ? f->lost_ms + dt : 60000;
    const int after = f->lost_ms < FORGET_MS;
    f->dodge_ms = f->dodge_ms > dt ? f->dodge_ms - dt : 0;

    if (style == S_SWIMS) {
        in_the_water(z, f, w, you, &a, after, dt);
    } else if (floats(style)) {
        in_the_air(z, f, w, you, &a, after, dt);
    } else {
        const fix fast = on_foot(z, f, w, you, &a, after, chips, dt);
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
    const int arm = DEG(1) * (wind ? KINDS[f->kind].raise : hunt ? KINDS[f->kind].hold : 0);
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
static int wild(uint8_t b)
{
    switch (b) {
    case B_GRASS: case B_DRY_GRASS: case B_DIRT: case B_STONE: case B_SAND: case B_RED_SAND: case B_GRAVEL:
    case B_CLAY: case B_SANDSTONE: case B_SNOW: case B_PACKED_SNOW: case B_ICE: case B_PACKED_ICE: case B_SLATE:
    case B_MUD: case B_PEAT: case B_SCREE: case B_CHALK: case B_RED_ROCK: case B_OCHRE_ROCK: case B_CREAM_ROCK:
    case B_BASALT: case B_MARBLE: case B_FLINT: case B_COAL_ORE: case B_AMBER_ORE: case B_IRON_ORE:
    case B_COPPER_ORE: case B_CRYSTAL_ORE: case B_CINDER: case B_GLOAM: case B_GLOW_MOSS: case B_BONE:
    case B_UMBRITE_ORE: case B_RUIN_BRICKS:
        return 1;
    default:
        return 0;
    }
}

static int lamp_near(const World *w, int x, int y, int z)
{
    for (int dx = -LAMP_NEAR; dx <= LAMP_NEAR; dx++)
        for (int dz = -LAMP_NEAR; dz <= LAMP_NEAR; dz++) {
            if (!world_loaded(w, x + dx, z + dz))
                continue;
            const uint8_t *col = &w->blocks[WIDX(x + dx, 0, z + dz)];
            const int hi = y + 5 < WORLD_H ? y + 5 : WORLD_H - 1;
            for (int k = y > 4 ? y - 4 : 0; k <= hi; k++)
                if (col[k] == B_LANTERN)
                    return 1;
        }
    return 0;
}

static int in_a_village(const World *w, int x, int z)
{
    if (w->realm == REALM_HOLLOW || w->hand_built)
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
static int kind_for(const World *w, uint8_t ground, int under, int y, uint32_t r)
{
    if (w->realm == REALM_HOLLOW)
        LIST(F_KNIGHT, F_GLARELING, F_MAGMA, F_KNIGHT, F_GLARELING, F_MAGMA, F_STONEGRIM, F_WRAITH);
    if (under && y < 16)
        LIST(F_ZOMBIE, F_SKELETON, F_CAVE_SPIDER, F_MAGMA, F_SLIME, F_KNIGHT, F_CAVE_SPIDER, F_STONEGRIM);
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
             F_WITCH);
    default:
        LIST(F_ZOMBIE, F_SKELETON, F_SPIDER, F_SKELETON, F_GLOOMWING);
    }
}
#undef LIST

/* deep water within 8 to 18 blocks: a sea zombie in it */
static void try_water(Foes *z, const World *w, const Prey *you)
{
    int fish = 0;
    for (int i = 0; i < FOES_MAX; i++)
        fish += z->f[i].alive && z->f[i].kind == F_SEA_ZOMBIE;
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
    const int px = FLOOR(you->x), py = FLOOR(you->y), pz = FLOOR(you->z), hollow = w->realm == REALM_HOLLOW;
    if (you->in_water && !hollow)
        try_water(z, w, you);
    const int below = !hollow && world_underground(w, px, py + 1, pz);
    if (!below && !hollow && !you->night)
        return;
    const int most = FOES_MOST - 1;                     /* (and one more zombie) */
    /* a few places a try (in caves most of them are rock): on the land behind or beside you */
    for (int k = 0; k < (below ? 10 : 3) && foes_count(z) < most; k++) {
        const int ang = below || hollow ? (int)(rnd(z) & ANGLE_MASK) : you->yaw + DEG(80) + rnd_in(z, 0, DEG(200));
        const int d = below ? rnd_in(z, 8, 20) : rnd_in(z, 15, 28);
        const int x = FLOOR(you->x + fsin(ang) * d), zz = FLOOR(you->z + fcos(ang) * d);
        const int up = below ? rnd_in(z, -6, 6) : 9;
        const int y = foot_at(w, x, zz, py + up, below ? py + up - 5 : py - 12, 2, 0);
        if (y < 0 || !wild(world_get(w, x, y - 1, zz)))
            continue;
        const int under = !hollow && world_underground(w, x, y + 1, zz);
        if (under != below)
            continue;
        const int kind = kind_for(w, world_get(w, x, y - 1, zz), under, y, rnd(z) >> 8);
        const fix fx = FIX(x) + FIX_ONE / 2, fz = FIX(zz) + FIX_ONE / 2;
        if (KINDS[kind].tall * KINDS[kind].size > 34 * 16 && foot_at(w, x, zz, y, y, 3, 0) < 0)
            continue;
        if ((below || hollow || d < 20) && in_view(w, fx, FIX(y) + FIX_FRAC(3, 2), fz, you) &&
            size_of(turn_to(you->yaw, heading(fx - you->x, fz - you->z))) < DEG(75))
            continue;                                   /* it would come out of nothing before your eyes */
        if (lamp_near(w, x, y, zz) || in_a_village(w, x, zz))
            continue;
        foes_put(z, kind, fx, FIX(y), fz, (int)(rnd(z) & ANGLE_MASK));
        if ((kind == F_ZOMBIE || kind == F_CAVE_SPIDER) && foes_count(z) < FOES_MOST && rnd(z) & 1) {   /* two of them */
            const int y2 = foot_at(w, x + 2, zz + 1, y + 1, y - 2, 2, 0);
            if (y2 > 0)
                foes_put(z, kind, fx + FIX(2), FIX(y2), fz + FIX_ONE, (int)(rnd(z) & ANGLE_MASK));
        }
        return;
    }
}

void foes_update(Foes *z, const World *w, const Prey *you, Chips *chips, int dt)
{
    z->blow = (Blow){0};
    if (!you->prey) {
        for (int i = 0; i < FOES_MAX; i++)
            z->f[i].alive = 0;
        for (int i = 0; i < SHOTS_MAX; i++)
            z->s[i].ms = 0;
        return;
    }
    dt = dt > 100 ? 100 : dt;
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *f = &z->f[i];
        if (!f->alive)
            continue;
        const fix dx = size_of(f->x - you->x), dz = size_of(f->z - you->z);
        if (dx > FAR_OFF || dz > FAR_OFF || !world_loaded(w, FLOOR(f->x), FLOOR(f->z))) {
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
        f->age_ms += dt;
        if (f->age_ms > 1000) {                         /* once a second: day under the open sky, or long lost */
            f->age_ms = 0;
            const int x = FLOOR(f->x), y = FLOOR(f->y), zz = FLOOR(f->z);
            const int sun = w->realm == REALM_SURFACE && !you->night && KINDS[f->kind].style != S_SWIMS &&
                            !world_underground(w, x, y + 1, zz);
            if ((sun && rnd(z) % 4u == 0) || (f->lost_ms > 40000 && (dx > FIX(26) || dz > FIX(26)))) {
                f->dying_ms = DYING_MS;
                puff(f, chips, 4);
                if (sun && KINDS[f->kind].undead)       /* it goes up in flames */
                    chips_puff(chips, f->x, f->y + tall_of(f) / 2, f->z, half_of(f), 255, 160, 48, 10);
                continue;
            }
        }
        step(z, f, w, you, chips, dt);
    }
    shots_update(z, w, you, chips, dt);
    z->spawn_ms += dt;
    if (z->spawn_ms >= TRY_EVERY_MS) {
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
    f->hp -= points, f->hit_ms = HIT_MS;
    f->seen = 1, f->lost_ms = 0, f->look_ms = 300;
    puff(f, chips, 3);
    f->blink_ms = f->blink_ms < 500 ? f->blink_ms : 500;            /* (a wraith struck is soon gone) */
    const int firm = points >= FIRM;
    if (f->mood == M_WIND && firm && weight < 4 && style != S_BURSTS)
        f->mood = M_REST, f->ms = 450;                  /* a blow in time stops its own */
    else if (f->mood == M_WIND && !firm && weight < 4 && style != S_BURSTS)
        f->ms = f->ms + 250 < KINDS[f->kind].wind ? f->ms + 250 : KINDS[f->kind].wind;      /* only put off */
    else if (f->mood == M_WIND && style == S_BURSTS)
        f->ms = f->ms + 350 < KINDS[f->kind].wind ? f->ms + 350 : KINDS[f->kind].wind;
    if (style == S_SWIMS || floats(style)) {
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
    *n = *item == KINDS[f->kind].drop ? rnd_in(z, KINDS[f->kind].least, KINDS[f->kind].most) : 1;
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

/* ---- shapes: boxes in sixteenths of a block, x across, y up, z forward (as animals.c) ---- */

typedef struct {
    int8_t x, y, z;              /* centre, in 1/16 (y from the feet) */
    uint8_t hx, hy, hz;          /* half sizes, in 1/32: its size in 1/16 */
    uint8_t r, g, b, glow;
    uint8_t part, skin, front;
} Part;

enum { P_BODY, P_HEAD, P_LEG_L, P_LEG_R, P_ARM_L, P_ARM_R, P_SIDE_L, P_SIDE_R, P_WING, P_TAIL, P_SPLAY, P_LOAD };
/* P_SPLAY: a spider's leg, from its root out and down; P_LOAD: only while it draws back */

#define EYE(x, y, z, r, g, b) {x, y, z, 1, 1, 1, r, g, b, 1, P_HEAD, 0, 0}
/* two arms and two legs `w` wide, in one colour each */
#define ARMS(x, w, r, g, b, skin) {-(x), 18, 0, w, 12, w, r, g, b, 0, P_ARM_L, skin, 0}, \
                                  {x, 18, 0, w, 12, w, r, g, b, 0, P_ARM_R, skin, 0}
#define LEGS(w, r, g, b, skin) {-2, 6, 0, w, 12, w, r, g, b, 0, P_LEG_L, skin, 0}, \
                               {2, 6, 0, w, 12, w, r, g, b, 0, P_LEG_R, skin, 0}
static const Part ZOMBIE[] = {
    {0, 18, 0, 8, 12, 4, 132, 78, 56, 0, P_BODY, SK_CLOTH, SK_RAGS},
    {0, 28, 0, 8, 8, 8, 104, 138, 84, 0, P_HEAD, SK_FUR, SK_ZOMBIE_FACE},
    {1, 32, -1, 6, 1, 6, 58, 62, 46, 0, P_HEAD, SK_FUR, 0},         /* what hair it has left */
    ARMS(6, 4, 104, 138, 84, SK_RAG_ARM), LEGS(4, 74, 78, 98, SK_RAG_LEG),
};
#define BONES(r, g, b) {0, 20, 0, 8, 7, 4, r, g, b, 0, P_BODY, SK_RIBS, 0}, {0, 15, 0, 2, 5, 2, r, g, b, 0, P_BODY, SK_BONE, 0}, \
    {0, 12, 0, 6, 2, 3, r, g, b, 0, P_BODY, SK_BONE, 0}, {0, 28, 0, 8, 8, 8, r, g, b, 0, P_HEAD, SK_BONE, SK_SKULL}, \
    ARMS(5, 2, r, g, b, SK_BONE), LEGS(2, r, g, b, SK_BONE)
/* a bow, held level at the hanging hand: upright once the arm is raised; and the arrow */
#define BOW {-5, 12, 0, 1, 2, 9, 124, 84, 44, 0, P_ARM_L, 0, 0}, {-5, 14, 6, 1, 2, 5, 106, 70, 36, 0, P_ARM_L, 0, 0}, \
    {-5, 14, -6, 1, 2, 5, 106, 70, 36, 0, P_ARM_L, 0, 0}, {-4, 13, 0, 1, 12, 1, 214, 206, 188, 0, P_LOAD, 0, 0}
static const Part SKELETON[] = {BONES(214, 210, 196), BOW};
static const Part FROST[] = {
    BONES(196, 218, 232), BOW,
    {0, 32, 0, 9, 2, 9, 92, 126, 158, 0, P_HEAD, SK_CLOTH, 0},      /* a hood and a cloak */
    {0, 17, -3, 9, 13, 1, 92, 126, 158, 0, P_BODY, SK_CLOTH, 0},
};
static const Part KNIGHT[] = {
    BONES(88, 84, 98),
    {0, 32, 0, 9, 3, 9, 134, 126, 118, 0, P_HEAD, SK_PLATES, 0},    /* a helmet */
    EYE(-2, 28, 4, 208, 132, 255), EYE(2, 28, 4, 208, 132, 255),
    {5, 12, 8, 1, 2, 14, 206, 208, 220, 0, P_ARM_R, 0, 0},          /* a sword */
    {5, 12, 1, 2, 5, 1, 150, 104, 52, 0, P_ARM_R, 0, 0},
};
/* eight legs, and as many eyes */
#define LEG(x, z, r, g, b) {-(x), 8, z, 2, 2, 13, r, g, b, 0, P_SPLAY, SK_FUR, 0}, {x, 8, z, 2, 2, 13, r, g, b, 0, P_SPLAY, SK_FUR, 0}
#define SPIDERS(r, g, b, lr, lg, lb, er, eg, eb) \
    {0, 8, -8, 11, 9, 12, r, g, b, 0, P_BODY, SK_SPIDER, 0}, {0, 7, 0, 7, 5, 6, lr, lg, lb, 0, P_BODY, SK_FUR, 0}, \
    {0, 7, 6, 8, 7, 6, r, g, b, 0, P_HEAD, SK_FUR, SK_SPIDER_FACE}, {-2, 3, 9, 1, 3, 1, 226, 218, 200, 0, P_HEAD, 0, 0}, \
    {2, 3, 9, 1, 3, 1, 226, 218, 200, 0, P_HEAD, 0, 0}, EYE(-1, 8, 9, er, eg, eb), EYE(1, 8, 9, er, eg, eb), \
    LEG(3, 3, lr, lg, lb), LEG(3, 1, lr, lg, lb), LEG(3, -1, lr, lg, lb), LEG(3, -3, lr, lg, lb)
static const Part SPIDER[] = {SPIDERS(74, 60, 58, 54, 44, 44, 255, 56, 40)};
static const Part CAVE_SPIDER[] = {SPIDERS(48, 82, 98, 34, 58, 72, 120, 255, 130)};
static const Part SLIME[] = {
    {0, 7, 0, 14, 12, 14, 112, 192, 88, 0, P_BODY, SK_SLIME, SK_SLIME_FACE},
    {0, 14, 0, 10, 2, 10, 142, 216, 112, 0, P_BODY, SK_FUR, 0},
    {0, 1, 0, 16, 2, 16, 88, 160, 70, 0, P_BODY, SK_FUR, 0},
};
static const Part MAGMA[] = {
    {0, 7, 0, 14, 12, 14, 66, 42, 40, 0, P_BODY, SK_MAGMA, SK_MAGMA_FACE},
    {0, 14, 0, 10, 2, 10, 255, 146, 44, 1, P_BODY, SK_FUR, 0},
    {0, 1, 0, 16, 2, 16, 48, 32, 34, 0, P_BODY, SK_MAGMA, 0},
    {-3, 8, 7, 3, 2, 1, 255, 206, 90, 1, P_BODY, 0, 0}, {3, 8, 7, 3, 2, 1, 255, 206, 90, 1, P_BODY, 0, 0},
};
static const Part WITCH[] = {
    {0, 9, 0, 9, 18, 7, 74, 54, 92, 0, P_BODY, SK_CLOTH, 0},
    {0, 18, 0, 11, 4, 8, 118, 64, 58, 0, P_BODY, SK_CLOTH, 0},      /* a shawl */
    {0, 24, 0, 8, 8, 8, 172, 182, 134, 0, P_HEAD, SK_FUR, SK_WITCH_FACE},
    {0, 23, -2, 10, 9, 6, 156, 152, 148, 0, P_HEAD, SK_FUR, 0},     /* grey hair */
    {0, 22, 5, 2, 3, 3, 152, 162, 114, 0, P_HEAD, 0, 0},
    {0, 28, 0, 15, 1, 15, 52, 44, 64, 0, P_HEAD, SK_CLOTH, 0},      /* the hat */
    {0, 29, 0, 9, 2, 9, 186, 120, 48, 0, P_HEAD, 0, 0},
    {0, 32, 0, 8, 4, 8, 52, 44, 64, 0, P_HEAD, SK_CLOTH, 0},
    {0, 35, -1, 5, 4, 5, 52, 44, 64, 0, P_HEAD, SK_CLOTH, 0},
    {0, 38, -3, 3, 3, 4, 44, 38, 56, 0, P_HEAD, 0, 0},
    {-6, 15, 0, 4, 10, 4, 74, 54, 92, 0, P_ARM_L, SK_CLOTH, 0},
    {6, 15, 0, 4, 10, 4, 74, 54, 92, 0, P_ARM_R, SK_CLOTH, 0},
    {6, 8, 0, 3, 4, 3, 128, 240, 100, 1, P_LOAD, 0, 0},             /* the brew */
};
#define LINEN 210, 194, 150
static const Part MUMMY[] = {
    {0, 18, 0, 8, 12, 4, LINEN, 0, P_BODY, SK_WRAPS, 0},
    {0, 28, 0, 8, 8, 8, LINEN, 0, P_HEAD, SK_WRAPS, SK_MUMMY_FACE},
    ARMS(6, 4, 210, 194, 150, SK_WRAPS), LEGS(4, 210, 194, 150, SK_WRAPS),
    {-7, 10, -2, 1, 8, 2, 184, 166, 122, 0, P_ARM_L, 0, 0},         /* ends come loose */
    {3, 24, -5, 2, 7, 1, 184, 166, 122, 0, P_HEAD, 0, 0},
    EYE(-2, 28, 4, 255, 96, 60), EYE(2, 28, 4, 255, 96, 60),
};
#undef LINEN
static const Part SEA_ZOMBIE[] = {
    {0, 18, 0, 8, 12, 4, 62, 92, 92, 0, P_BODY, SK_CLOTH, 0},
    {0, 28, 0, 8, 8, 8, 88, 152, 134, 0, P_HEAD, SK_FUR, SK_ZOMBIE_FACE},
    {-3, 27, -3, 4, 11, 3, 50, 94, 52, 0, P_HEAD, SK_FUR, 0},       /* weed in its hair, and on it */
    {3, 32, 0, 5, 1, 7, 58, 106, 58, 0, P_HEAD, SK_FUR, 0},
    {3, 19, 2, 2, 12, 1, 58, 106, 58, 0, P_BODY, SK_FUR, 0},
    ARMS(6, 4, 88, 152, 134, SK_FUR), LEGS(4, 78, 134, 120, SK_FUR),
    EYE(-2, 28, 4, 130, 255, 236), EYE(2, 28, 4, 130, 255, 236),
};
#define SHROUD 88, 96, 120
static const Part WRAITH[] = {
    {0, 14, 0, 9, 9, 6, SHROUD, 0, P_BODY, SK_CLOTH, 0},
    {0, 20, 0, 12, 4, 7, SHROUD, 0, P_BODY, SK_CLOTH, 0},
    {0, 26, 0, 10, 10, 10, SHROUD, 0, P_HEAD, SK_CLOTH, SK_WRAITH_FACE},
    {0, 7, -1, 7, 6, 5, 76, 84, 106, 0, P_TAIL, SK_CLOTH, 0},       /* thinner and thinner: no feet */
    {0, 3, -2, 4, 4, 3, 64, 70, 92, 0, P_TAIL, SK_CLOTH, 0},
    {-7, 16, 0, 4, 9, 5, SHROUD, 0, P_ARM_L, SK_CLOTH, 0},
    {7, 16, 0, 4, 9, 5, SHROUD, 0, P_ARM_R, SK_CLOTH, 0},
    {-7, 10, 0, 3, 4, 2, 206, 214, 220, 0, P_ARM_L, 0, 0},          /* bare bones for hands */
    {7, 10, 0, 3, 4, 2, 206, 214, 220, 0, P_ARM_R, 0, 0},
    EYE(-2, 26, 5, 190, 240, 255), EYE(2, 26, 5, 190, 240, 255),
};
#undef SHROUD
static const Part PUFFCAP[] = {
    {0, 7, 0, 9, 12, 9, 224, 214, 186, 0, P_BODY, SK_FUR, SK_CAP_FACE},
    {0, 14, 0, 14, 2, 14, 240, 200, 156, 0, P_BODY, SK_FUR, 0},     /* gills */
    {0, 17, 0, 18, 5, 18, 112, 66, 142, 0, P_BODY, SK_CAP, 0},
    {0, 21, 0, 12, 4, 12, 126, 76, 158, 0, P_BODY, SK_CAP, 0},
    {-3, 1, 1, 5, 2, 6, 196, 182, 150, 0, P_SIDE_L, SK_FUR, 0},
    {3, 1, 1, 5, 2, 6, 196, 182, 150, 0, P_SIDE_R, SK_FUR, 0},
};
static const Part GLOOMWING[] = {
    {0, 6, -1, 5, 5, 13, 96, 82, 108, 0, P_BODY, SK_FUR, 0},
    {0, 7, 7, 6, 6, 4, 128, 112, 140, 0, P_HEAD, SK_FUR, SK_MOTH_FACE},
    {-2, 12, 8, 1, 4, 1, 190, 176, 196, 0, P_HEAD, 0, 0},           /* feelers */
    {2, 12, 8, 1, 4, 1, 190, 176, 196, 0, P_HEAD, 0, 0},
    {-10, 7, 2, 15, 1, 11, 150, 128, 156, 0, P_WING, SK_WING, 0},
    {10, 7, 2, 15, 1, 11, 150, 128, 156, 0, P_WING, SK_WING, 0},
    {-7, 6, -7, 10, 1, 8, 124, 104, 134, 0, P_WING, SK_FUR, 0},
    {7, 6, -7, 10, 1, 8, 124, 104, 134, 0, P_WING, SK_FUR, 0},
};
static const Part GLARELING[] = {
    {0, 15, 0, 13, 12, 12, 218, 208, 226, 0, P_BODY, SK_FUR, SK_EYE},
    {0, 22, -1, 15, 3, 15, 74, 54, 112, 0, P_BODY, SK_CLOTH, 0},    /* a hood of rags */
    {0, 15, -7, 14, 13, 3, 74, 54, 112, 0, P_BODY, SK_CLOTH, 0},
    {-7, 25, 0, 2, 5, 2, 58, 42, 90, 0, P_BODY, 0, 0},
    {7, 25, 0, 2, 5, 2, 58, 42, 90, 0, P_BODY, 0, 0},
    {-4, 5, -4, 3, 9, 2, 74, 54, 112, 0, P_TAIL, SK_CLOTH, 0},
    {0, 3, -5, 4, 12, 2, 84, 62, 126, 0, P_TAIL, SK_CLOTH, 0},
    {4, 5, -4, 3, 9, 2, 74, 54, 112, 0, P_TAIL, SK_CLOTH, 0},
    {0, 15, 7, 5, 5, 2, 206, 130, 255, 1, P_LOAD, 0, 0},            /* the bolt, gathering */
};
#define GRIM 96, 90, 106, 0
static const Part STONEGRIM[] = {
    {0, 24, 0, 18, 14, 11, GRIM, P_BODY, SK_ROCK, 0},
    {0, 14, 0, 12, 7, 9, 82, 76, 90, 0, P_BODY, SK_ROCK, 0},
    {0, 34, 4, 10, 8, 9, 108, 102, 118, 0, P_HEAD, SK_ROCK, SK_GRIM_FACE},
    {0, 25, 6, 5, 6, 1, 96, 240, 220, 1, P_BODY, 0, 0},             /* umbrite burning in it */
    {-11, 32, 0, 9, 4, 11, 54, 176, 164, 0, P_BODY, SK_PLATES, 0},
    {11, 32, 0, 9, 4, 11, 54, 176, 164, 0, P_BODY, SK_PLATES, 0},
    EYE(-2, 35, 9, 150, 255, 238), EYE(2, 35, 9, 150, 255, 238),
    {-12, 21, 0, 6, 16, 7, GRIM, P_ARM_L, SK_ROCK, 0},
    {12, 21, 0, 6, 16, 7, GRIM, P_ARM_R, SK_ROCK, 0},
    {-12, 10, 1, 8, 7, 9, 82, 76, 90, 0, P_ARM_L, SK_ROCK, 0},
    {12, 10, 1, 8, 7, 9, 82, 76, 90, 0, P_ARM_R, SK_ROCK, 0},
    {-5, 6, 0, 7, 12, 8, 82, 76, 90, 0, P_LEG_L, SK_ROCK, 0},
    {5, 6, 0, 7, 12, 8, 82, 76, 90, 0, P_LEG_R, SK_ROCK, 0},
};
#undef GRIM
#undef EYE

#define BUILD(a) [F_##a] = {a, (int)(sizeof(a) / sizeof((a)[0]))}
static const struct { const Part *p; int n; } BUILT[F_KINDS] = {
    BUILD(ZOMBIE), BUILD(SKELETON), BUILD(SPIDER), BUILD(SLIME),
    BUILD(WITCH), BUILD(MUMMY), BUILD(FROST), BUILD(GLOOMWING),
    BUILD(WRAITH), BUILD(PUFFCAP), BUILD(CAVE_SPIDER), BUILD(SEA_ZOMBIE),
    BUILD(KNIGHT), BUILD(MAGMA), BUILD(GLARELING), BUILD(STONEGRIM)};
#undef BUILD
_Static_assert(sizeof FROST / sizeof *FROST <= FOE_BOXES && sizeof SPIDER / sizeof *SPIDER <= FOE_BOXES &&
               sizeof KNIGHT / sizeof *KNIGHT <= FOE_BOXES && sizeof STONEGRIM / sizeof *STONEGRIM <= FOE_BOXES,
               "more boxes than there is room for");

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
    static const int8_t NECK[F_KINDS] = {[F_SPIDER] = 3, [F_CAVE_SPIDER] = 3, [F_GLOOMWING] = 5};
    const fix neck = FIX(NECK[f->kind]), hip = FIX(KINDS[f->kind].hip), shoulder = FIX(KINDS[f->kind].shoulder);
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
    int tint = 0, tr = 255, tg = 40, tb = 30;
    if (f->hit_ms || f->dying_ms)
        tint = 130;
    else if (f->puff && f->mood == M_WIND && (f->ms / 130 & 1))
        tint = 110, tg = 236, tb = 190;                      /* about to burst: it flickers pale */
    for (int k = 0; k < BUILT[f->kind].n && n < max; k++) {
        const Part *q = &BUILT[f->kind].p[k];
        if (q->part == P_LOAD && f->mood != M_WIND)
            continue;
        fix lx = FIX(q->x), ly = FIX(q->y), lz = FIX(q->z), ps = s, pc = c;
        fix hx = FIX(q->hx) / 32, hy = FIX(q->hy) / 32, hz = FIX(q->hz) / 32;
        int yaw = f->yaw, tilt = 0;
        fix grow = size;
        switch (q->part) {
        case P_LEG_L: case P_LEG_R:
            tilt = q->part == P_LEG_L ? legs : -legs;
            tip(&ly, &lz, hip, lz, tilt);
            break;
        case P_ARM_L: case P_ARM_R: case P_LOAD:
            if (q->part == P_LOAD && !shoulder) {            /* the eye's bolt grows */
                grow = fmul(size, FIX_ONE - FIX(f->ms) / KINDS[f->kind].wind * 3 / 4);
                break;
            }
            tilt = f->arm + (q->part == P_ARM_L ? -legs : legs) * 3 / 4;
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
            const int by = q->z * DEG(17) + (int)(swing * (odd ? DEG(20) : -DEG(20)) >> 16);
            const int a = side * (DEG(90) - by), down = f->air ? DEG(8) : DEG(38);
            const fix out_by = fmul(FIX(q->hz) / 2, fcos(down));
            lx += fmul(out_by, fsin(a)), lz += fmul(out_by, fcos(a)), ly -= fmul(FIX(q->hz) / 2, fsin(down));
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
        case P_TAIL:
            lx += fmul(wave, FIX(size_of(q->z)) / 8);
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
        lx = fmul(lx, grow) / 16, lz = fmul(lz, grow) / 16;
        b->x = f->x + fmul(lx, pc) + fmul(lz, ps);
        b->z = f->z - fmul(lx, ps) + fmul(lz, pc);
        if (q->part == P_HEAD)
            b->x += fmul(fmul(neck, grow) / 16, s), b->z += fmul(fmul(neck, grow) / 16, c);
        b->y = f->y + f->rise + fmul(ly, q->part == P_LOAD ? size : grow) / 16;
        b->hx = fmul(hx, grow), b->hy = fmul(hy, grow), b->hz = fmul(hz, grow);
        b->yaw = yaw & ANGLE_MASK, b->tilt = tilt & ANGLE_MASK;
        b->r = q->r, b->g = q->g, b->b = q->b, b->glow = q->glow;
        b->skin = q->skin, b->front = q->front;
        b->tint = (uint8_t)tint, b->tr = (uint8_t)tr, b->tg = (uint8_t)tg, b->tb = (uint8_t)tb;
        b->group = (uint8_t)group, b->same = 0;
    }
    return n;
}

int foes_boxes(const Foes *z, int group, RBox *out, int max)
{
    int n = 0;
    for (int i = 0; i < FOES_MAX; i++)
        if (z->f[i].alive)
            n += one_foe(&z->f[i], group + i, out + n, max - n);
    for (int i = 0; i < SHOTS_MAX && n < max; i++) {
        const Shot *s = &z->s[i];
        if (!s->ms)
            continue;
        RBox *b = &out[n++];
        int r, g, bl;
        burst_colour(s->kind, &r, &g, &bl);
        const int arrow = s->kind == F_SKELETON || s->kind == F_FROST;
        *b = (RBox){.x = s->x, .y = s->y, .z = s->z, .r = (uint8_t)r, .g = (uint8_t)g, .b = (uint8_t)bl, .glow = !arrow};
        const int brew = s->kind == F_WITCH;
        b->hx = b->hy = arrow ? FIX_ONE / 32 : FIX_ONE / 10, b->hz = arrow ? FIX_ONE * 5 / 16 : brew ? FIX_ONE / 8 : FIX_ONE / 4;
        /* an arrow lies along its flight; a bottle tumbles */
        const int a = heading(s->vx, s->vz);
        const fix along = fmul(s->vx, fsin(a)) + fmul(s->vz, fcos(a));
        b->yaw = a, b->tilt = brew ? s->ms * 5 & ANGLE_MASK : heading(s->vy, along);
    }
    return n;
}
