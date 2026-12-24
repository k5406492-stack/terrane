#include "chips.h"
#include "shapes.h"
#include "assets.h"

static uint32_t rnd(Chips *z)
{
    uint32_t x = z->rng;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return z->rng = x;
}

/* somewhere in lo .. hi, in 1/64 */
static fix rnd_in(Chips *z, int lo, int hi)
{
    return (lo + (int)(rnd(z) % (uint32_t)(hi - lo + 1))) * (FIX_ONE / 64);
}

void chips_reset(Chips *z)
{
    for (int i = 0; i < CHIPS_MAX; i++)
        z->c[i].ms = 0;
    z->rng = 0x51CA7B13u;
}

/* a free one, or the one with the least life left */
static Chip *next(Chips *z)
{
    Chip *best = &z->c[0];
    for (int i = 1; i < CHIPS_MAX; i++)
        if (z->c[i].ms < best->ms)
            best = &z->c[i];
    return best;
}

/* the whole block a shaped one looks like */
static int cube(int block) { return block_shaped((uint8_t)block) ? shape_like((uint8_t)block) : block; }

void chips_block(Chips *z, int block, int x, int y, int zz, int nx, int ny, int nz, int n)
{
    const int all = !nx && !ny && !nz;
    for (int i = 0; i < n; i++) {
        Chip *c = next(z);
        /* on the face, just off it; or anywhere in the block */
        c->x = FIX(x) + (nx ? (nx > 0 ? FIX_ONE + 5000 : -5000) : rnd_in(z, 10, 54));
        c->y = FIX(y) + (ny ? (ny > 0 ? FIX_ONE + 5000 : -5000) : rnd_in(z, 10, 54));
        c->z = FIX(zz) + (nz ? (nz > 0 ? FIX_ONE + 5000 : -5000) : rnd_in(z, 10, 54));
        c->vx = nx * FIX_ONE + rnd_in(z, -80, 80);
        c->vy = ny * FIX_ONE + rnd_in(z, all ? 40 : 60, 190);
        c->vz = nz * FIX_ONE + rnd_in(z, -80, 80);
        c->ms = 300 + (int)(rnd(z) % 250u), c->shrink = 0;
        c->size = (uint8_t)(all ? 3 + rnd(z) % 3u : 2 + rnd(z) % 2u);
        const uint16_t t = TEX_PIXELS[BLOCK_TEX[cube(block)][1]][rnd(z) & 255];
        c->r = (uint8_t)((t >> 11) << 3), c->g = (uint8_t)(((t >> 5) & 63) << 2), c->b = (uint8_t)((t & 31) << 3);
    }
}

void chips_burst(Chips *z, int block, int x, int y, int zz)
{
    /* corners across from each other go off equally fast, so the whole spreads evenly round
     * the block's middle; and all fall alike */
    fix out[4][2];
    for (int i = 0; i < 4; i++)
        out[i][0] = rnd_in(z, 40, 100), out[i][1] = rnd_in(z, 40, 100);
    const int ms = 400 + (int)(rnd(z) % 120u);
    for (int i = 0; i < 8; i++) {
        Chip *c = next(z);
        const fix *const v = out[i & 4 ? 7 - i : i];
        const int sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1, sz = i & 4 ? 1 : -1;
        c->x = FIX(x) + FIX_ONE / 2 + sx * FIX_ONE / 4;
        c->y = FIX(y) + FIX_ONE / 2 + sy * FIX_ONE / 4;
        c->z = FIX(zz) + FIX_ONE / 2 + sz * FIX_ONE / 4;
        c->vx = sx * v[0], c->vz = sz * v[1];
        c->vy = FIX_FRAC(sy > 0 ? 175 : 80, 64);
        c->ms = c->shrink = ms, c->size = 12;
        /* the middling colour of that corner of the side (the top's, for the upper ones) */
        const uint16_t *t = TEX_PIXELS[BLOCK_TEX[cube(block)][sy > 0 ? 0 : 1]];
        int r = 0, g = 0, b = 0;
        for (int k = 0; k < 64; k++) {
            const uint16_t p = t[((sz > 0) * 8 + k / 8) * 16 + (sx > 0) * 8 + k % 8];
            r += (p >> 11) << 3, g += ((p >> 5) & 63) << 2, b += (p & 31) << 3;
        }
        c->r = (uint8_t)(r / 64), c->g = (uint8_t)(g / 64), c->b = (uint8_t)(b / 64);
    }
}

void chips_splash(Chips *z, fix x, fix y, fix zz, int n)
{
    for (int i = 0; i < n; i++) {
        Chip *c = next(z);
        const int a = (int)(rnd(z) & ANGLE_MASK);
        c->x = x + fsin(a) * 3 / 4, c->y = y, c->z = zz + fcos(a) * 3 / 4;
        c->vx = fsin(a) + rnd_in(z, -20, 20), c->vz = fcos(a) + rnd_in(z, -20, 20);
        c->vy = rnd_in(z, 180, 300);
        c->ms = 350 + (int)(rnd(z) % 200u), c->shrink = 0;
        c->size = (uint8_t)(2 + rnd(z) % 2u);
        c->r = 176, c->g = 214, c->b = 246;
    }
}

void chips_puff(Chips *z, fix x, fix y, fix zz, fix out, int r, int g, int b, int n)
{
    for (int i = 0; i < n; i++) {
        Chip *c = next(z);
        const int a = (int)(rnd(z) & ANGLE_MASK), dark = (int)(rnd(z) % 48u);
        c->x = x + fmul(fsin(a), out), c->y = y + rnd_in(z, -16, 16) * (out >> 16 ? 1 : 0), c->z = zz + fmul(fcos(a), out);
        c->vx = fsin(a) * 3 / 2 + rnd_in(z, -20, 20), c->vz = fcos(a) * 3 / 2 + rnd_in(z, -20, 20);
        c->vy = rnd_in(z, 90, 240);
        c->ms = 300 + (int)(rnd(z) % 260u), c->shrink = 0;
        c->size = (uint8_t)(2 + rnd(z) % 3u);
        c->r = (uint8_t)(r > dark ? r - dark : 0), c->g = (uint8_t)(g > dark ? g - dark : 0);
        c->b = (uint8_t)(b > dark ? b - dark : 0);
    }
}

void chips_update(Chips *z, const World *w, int dt_ms)
{
    const fix dt = FIX_FRAC(dt_ms > 100 ? 100 : dt_ms, 1000);
    for (int i = 0; i < CHIPS_MAX; i++) {
        Chip *c = &z->c[i];
        if (c->ms <= 0)
            continue;
        c->ms = c->ms > dt_ms ? c->ms - dt_ms : 0;
        c->vy -= fmul(FIX(16), dt);
        const fix nx = c->x + fmul(c->vx, dt), nz = c->z + fmul(c->vz, dt);
        if (block_solid(world_get(w, FLOOR(nx), FLOOR(c->y), FLOOR(nz))))
            c->vx = c->vz = 0;                /* against a wall: down it */
        else
            c->x = nx, c->z = nz;
        const fix ny = c->y + fmul(c->vy, dt);
        if (block_solid(world_get(w, FLOOR(c->x), FLOOR(ny), FLOOR(c->z)))) {
            if (c->vy < 0)
                c->y = FIX(FLOOR(ny) + 1) + FIX_ONE / 32;
            c->vx /= 2, c->vz /= 2, c->vy = 0;
        } else {
            c->y = ny;
        }
    }
}

int chips_boxes(const Chips *z, RBox *out, int max)
{
    int n = 0;
    for (int i = 0; i < CHIPS_MAX && n < max; i++) {
        const Chip *c = &z->c[i];
        if (c->ms <= 0)
            continue;
        RBox *b = &out[n++];
        b->x = c->x, b->y = c->y, b->z = c->z;
        b->hx = b->hy = b->hz = c->size * (FIX_ONE / 64);
        b->yaw = (i * 700) & ANGLE_MASK, b->tilt = 0, b->same = 0;
        if (c->shrink) {                  /* square to the block at first, then tumbling */
            const int gone = c->shrink - c->ms;
            b->hx = b->hy = b->hz = b->hx * c->ms / c->shrink;
            b->yaw = (gone * (i & 1 ? 5 : -5)) & ANGLE_MASK, b->tilt = (gone * (i & 4 ? 6 : -6)) & ANGLE_MASK;
        }
        b->r = c->r, b->g = c->g, b->b = c->b, b->glow = 0, b->group = 0, b->skin = b->front = 0, b->tint = 0, b->pic = 0;
    }
    return n;
}
