#include "drops.h"
#include "water.h"
#include <string.h>

#define FALL FIX(18)
#define REACH_OUT FIX_FRAC(18, 10)           /* they come to you from this near */
#define TAKEN FIX_FRAC(6, 10)

static uint32_t rnd(Drops *q)
{
    uint32_t x = q->rng ? q->rng : 0x9E3779B9u;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return q->rng = x;
}

static fix size_of(fix v) { return v < 0 ? -v : v; }

uint32_t drops_roll(Drops *q) { return rnd(q) >> 5; }

void drops_reset(Drops *q, uint32_t seed)
{
    memset(q, 0, sizeof *q);
    q->rng = seed * 2654435761u + 5;
}

int drops_count(const Drops *q)
{
    int n = 0;
    for (int i = 0; i < DROPS_MAX; i++)
        n += q->d[i].alive;
    return n;
}

/* a free one, or the oldest */
static Drop *one(Drops *q, fix x, fix y, fix z)
{
    Drop *d = &q->d[0];
    for (int i = 0; i < DROPS_MAX; i++) {
        if (!q->d[i].alive) {
            d = &q->d[i];
            break;
        }
        if (q->d[i].age_ms > d->age_ms)
            d = &q->d[i];
    }
    memset(d, 0, sizeof *d);
    d->alive = 1, d->realm = q->realm, d->x = x, d->y = y, d->z = z;
    d->vx = (fix)(rnd(q) % 0x20000u) - FIX_ONE, d->vz = (fix)(rnd(q) % 0x20000u) - FIX_ONE;
    d->vy = FIX(3);
    return d;
}

void drops_thing(Drops *q, const Slot *s, fix x, fix y, fix z)
{
    int left = s->count;
    if (!left)
        return;
    for (int i = 0; i < DROPS_MAX && left && !s->wear && !s->enchant; i++) {
        Drop *d = &q->d[i];
        if (!d->alive || d->realm != q->realm || !d->s.count || d->s.item != s->item || d->s.wear || d->s.enchant ||
            size_of(d->x - x) > FIX(1) || size_of(d->y - y) > FIX(1) || size_of(d->z - z) > FIX(1))
            continue;
        const int room = item_stack(s->item) - d->s.count, n = left < room ? left : room;
        d->s.count = (uint8_t)(d->s.count + n), left -= n;
    }
    if (left) {
        Drop *d = one(q, x, y, z);
        d->s = *s, d->s.count = (uint8_t)left;
    }
}

void drops_toss(Drops *q, const Slot *s, fix x, fix y, fix z, fix dx, fix dy, fix dz)
{
    Drop *d = one(q, x, y, z);
    d->s = *s;
    /* in the air for 0.8 s: as fast up as brings it there */
    d->vx = dx * 5 / 4, d->vz = dz * 5 / 4, d->vy = dy * 5 / 4 + FALL * 2 / 5;
}

void drops_item(Drops *q, int item, int n, fix x, fix y, fix z)
{
    while (item && n > 0) {
        Slot s;
        memset(&s, 0, sizeof s);
        s.item = (Item)item, s.count = (uint8_t)(n < item_stack(item) ? n : item_stack(item));
        n -= s.count;
        drops_thing(q, &s, x, y, z);
    }
}

void drops_xp(Drops *q, int points, fix x, fix y, fix z)
{
    for (int k = 0; points > 0; k++) {
        const int n = points > 11 ? (points + 3) / 4 : points > 3 ? (points + 1) / 2 : points;
        one(q, x, y, z)->xp = (uint16_t)n;
        points -= n;
    }
}

void drops_blast(Drops *q, const World *w, fix x, fix y, fix z)
{
    for (int i = 0; i < DROPS_MAX; i++) {
        Drop *const d = &q->d[i];
        fix vx, vy, vz;
        if (d->alive && d->realm == w->realm && blast_throw(w, x, y, z, d->x, d->y + FIX_ONE / 4, d->z, &vx, &vy, &vz))
            d->vx += vx, d->vy += vy, d->vz += vz, d->still = 0;
    }
}

int drops_update(Drops *q, const World *w, fix px, fix py, fix pz, Slot *inv, int *xp, int dt_ms)
{
    int taken = 0;
    q->realm = (uint8_t)w->realm;
    for (int i = 0; i < DROPS_MAX; i++) {
        Drop *d = &q->d[i];
        if (!d->alive)
            continue;
        if (d->realm != w->realm || !world_loaded(w, FLOOR(d->x), FLOOR(d->z)))
            continue;                            /* (it waits for you) */
        d->age_ms += dt_ms;
        if (d->age_ms > DROP_LIFE_MS || d->y < 0) {
            d->alive = 0;
            continue;
        }
        if (d->s.count && !item_emberite(d->s.item) && world_get(w, FLOOR(d->x), FLOOR(d->y + FIX_ONE / 8), FLOOR(d->z)) == B_LAVA) {
            d->alive = 0;                        /* lava takes all but emberite */
            continue;
        }
        const fix dx = px - d->x, dy = py + FIX_ONE / 2 - d->y, dz = pz - d->z;
        if (inv && d->age_ms > DROP_WAIT_MS && size_of(dx) < REACH_OUT && size_of(dz) < REACH_OUT &&
            size_of(dy) < REACH_OUT && (!d->s.count || inv_room(inv, d->s.item) > 0)) {
            if (size_of(dx) < TAKEN && size_of(dz) < TAKEN && size_of(dy) < FIX(1)) {
                if (d->s.count) {
                    const int was = d->s.count;
                    inv_put(inv, &d->s);
                    taken += was - d->s.count;
                    d->alive = d->s.count > 0;
                } else {
                    *xp += d->xp, d->alive = 0;
                }
                continue;
            }
            d->vx = dx * 5, d->vz = dz * 5, d->vy = dy * 5, d->still = 0;
        }
        for (int left = dt_ms > 200 ? 200 : dt_ms; left > 0 && !d->still; left -= 25) {
            const fix t = FIX_FRAC(left < 25 ? left : 25, 1000);
            const int wet = water_at(w, d->x, d->y + FIX_ONE / 8, d->z);
            fix ax, az;
            if (water_drift(w, d->x, d->y + FIX_ONE / 16, d->z, &ax, &az))
                d->vx += fmul(ax - d->vx, 4 * t), d->vz += fmul(az - d->vz, 4 * t);
            d->vy = wet ? (d->vy + fmul(FIX(6), t) > FIX_ONE / 2 ? FIX_ONE / 2 : d->vy + fmul(FIX(6), t))
                        : d->vy - fmul(FALL, t);
            d->vy = d->vy < -FIX(20) ? -FIX(20) : d->vy;
            const fix nx = d->x + fmul(d->vx, t), nz = d->z + fmul(d->vz, t), ny = d->y + fmul(d->vy, t);
            if (!world_in_solid(w, nx, d->y + FIX_ONE / 64, d->z) && world_loaded(w, FLOOR(nx), FLOOR(d->z)))
                d->x = nx;
            else
                d->vx = -d->vx / 2;
            if (!world_in_solid(w, d->x, d->y + FIX_ONE / 64, nz) && world_loaded(w, FLOOR(d->x), FLOOR(nz)))
                d->z = nz;
            else
                d->vz = -d->vz / 2;
            if (!world_in_solid(w, d->x, ny, d->z)) {
                d->y = ny;
            } else if (d->vy > 0) {
                d->vy = 0;
            } else {
                d->y = world_floor(w, d->x, ny, d->z);               /* on the ground: it lies still */
                const Block on = world_get(w, FLOOR(d->x), FLOOR(d->y - FIX_ONE / 16), FLOOR(d->z));
                d->vy = on == B_SLIME && d->vy < -FIX(2) ? -d->vy * 3 / 4 : 0;
                const int keeps = on == B_ICE || on == B_PACKED_ICE ? 31 : 16;       /* (of 32: ice lets it slide) */
                d->vx = d->vx * keeps / 32, d->vz = d->vz * keeps / 32;
                d->still = !d->vy && size_of(d->vx) < FIX_ONE / 16 && size_of(d->vz) < FIX_ONE / 16;
            }
        }
        /* the ground under it gone, or water come: on again (looked at now and then) */
        if (d->still && (d->age_ms >> 8) != ((d->age_ms - dt_ms) >> 8) &&
            (!world_in_solid(w, d->x, d->y - FIX_ONE / 16, d->z) || water_at(w, d->x, d->y + FIX_ONE / 16, d->z) || world_in_solid(w, d->x, d->y + FIX_ONE / 32, d->z))) {
            d->still = 0;
            if (world_in_solid(w, d->x, d->y + FIX_ONE / 32, d->z))
                d->y = FIX(FLOOR(d->y) + 1), d->vy = 0;               /* a block put over it: up on top */
        }
    }
    return taken;
}
