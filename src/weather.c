#include "weather.h"
#include "worldgen.h"
#include "draw.h"

#define DROPS 640
#define SIDE 14                      /* the drops fill a box so wide round you, over and over */
#define HIGH 10

void weather_update(Weather *z, const World *w, int *raining, int *left_ms, uint32_t rnd, int x, int zz, int dt_ms)
{
    *left_ms -= dt_ms;
    if (*left_ms <= 0) {
        *raining = *raining ? 0 : 1 + (rnd >> 12 & 3 ? 0 : 1);      /* (2: with thunder, storm.h) */
        *left_ms = *raining ? 600000 + (int)(rnd % 600000u) : 600000 + (int)(rnd % 8400000u);
    }
    const int on = *raining && w->realm == REALM_SURFACE, by = dt_ms * 256 / WEATHER_TURN_MS + 1;
    z->level = on ? (z->level + by > 256 ? 256 : z->level + by) : (z->level > by ? z->level - by : 0);
    if (w->realm != REALM_SURFACE)
        z->level = 0;
    if (!z->level)
        return;
    z->ms += dt_ms;
    if (!z->known || z->cx != chunk_of(x) || z->cz != chunk_of(zz)) {
        const int region = worldgen_region(w->seed, x, zz);
        z->cx = chunk_of(x), z->cz = chunk_of(zz), z->known = 1;
        z->kind = region == REGION_COLD || region == REGION_SPIRES || region == REGION_HIGHLANDS ? FALLS_SNOW
                : region == REGION_DRY || region == REGION_CANYON ? FALLS_NOTHING : FALLS_RAIN;
    }
}

int weather_shows(const Weather *z, const World *w, fix x, fix y, fix zz)
{
    if (!z->level || z->kind == FALLS_NOTHING)
        return 0;
    for (int dx = -8; dx <= 8; dx += 4)
        for (int dz = -8; dz <= 8; dz += 4)
            if (world_open_sky(w, FLOOR(x) + dx, FLOOR(y) - 1, FLOOR(zz) + dz))
                return 1;
    return 0;
}

/* v moved by whole `size`s to within half of one round `mid` */
static fix nearest(fix v, fix mid, int size)
{
    const fix off = v - mid + FIX(size) / 2;
    const int times = FLOOR(off) >= 0 ? FLOOR(off) / size : -((-FLOOR(off) + size - 1) / size);
    return v - FIX(times * size);
}

/* Nothing in the way from the eye to it? (looked at every half block: they are near) */
int sight_clear(const World *w, const Camera *c, fix dx, fix dy, fix dz)
{
    const fix ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, az = dz < 0 ? -dz : dz;
    const fix most = ax > ay ? (ax > az ? ax : az) : ay > az ? ay : az;
    const int n = FLOOR(2 * most) + 1;
    fix x = c->x, y = c->y, z = c->z;
    dx /= n, dy /= n, dz /= n;
    for (int i = 1; i <= n; i++) {
        x += dx, y += dy, z += dz;
        const int by = FLOOR(y);
        if ((unsigned)by < WORLD_H && w->blocks[WIDX(FLOOR(x), by, FLOOR(z))])
            return 0;
    }
    return 1;
}

static inline void blend(uint16_t *p, uint16_t c) { *p = (uint16_t)(((*p & 0xF7DE) >> 1) + ((c & 0xF7DE) >> 1)); }

int weather_draw(const Weather *z, uint16_t *fb, const World *w, const Camera *c, int light)
{
    if (!z->level || z->kind == FALLS_NOTHING)
        return 0;
    const int snow = z->kind == FALLS_SNOW, k = 70 + light * 186 / 256;
    const uint16_t colour = snow ? RGB(250 * k / 256, 252 * k / 256, 255 * k / 256)
                                 : RGB(176 * k / 256, 196 * k / 256, 240 * k / 256);
    const fix sy = fsin(c->yaw), cy = fcos(c->yaw), sp = fsin(c->pitch), cp = fcos(c->pitch);
    const fix f[3] = {fmul(sy, cp), sp, fmul(cy, cp)}, u[3] = {-fmul(sy, sp), cp, -fmul(cy, sp)};
    const fix fall = (fix)((int64_t)(z->ms % (HIGH * 1000)) * (snow ? FIX(2) : FIX(15)) / 1000);
    int drawn = 0;
    for (int i = 0, n = DROPS * z->level / 256; i < n; i++) {
        uint32_t h = (uint32_t)(i + 1) * 2654435761u;
        h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 13;
        /* where it is, the box of them laid again and again over the world */
        fix x = (fix)(h & 0xFFFFF), zz = (fix)((h * 0x9E3779B1u) >> 12);
        const fix y0 = (fix)((h * 0x85EBCA77u) >> 8) % FIX(HIGH);
        if (snow)
            x += fsin((z->ms / 8 + (int)(h >> 20)) & ANGLE_MASK) / 3;
        x = nearest(x, c->x, SIDE), zz = nearest(zz, c->z, SIDE);
        const fix y = nearest(y0 - fall, c->y + FIX_ONE, HIGH);
        const fix dx = x - c->x, dy = y - c->y, dz = zz - c->z;
        const fix a = fmul(dx, f[0]) + fmul(dy, f[1]) + fmul(dz, f[2]);
        if (a < FIX_ONE)
            continue;
        const fix r = fmul(dx, cy) - fmul(dz, sy);
        if ((r < 0 ? -r : r) > a * 3 / 4)
            continue;                    /* (off the screen: most of them) */
        const fix v = fmul(dx, u[0]) + fmul(dy, u[1]) + fmul(dz, u[2]);
        const int per = FIX(228) / (a >> 8);             /* pixels a block there, in 256ths */
        const int px = SCREEN_W / 2 + (int)(((r >> 4) * (per >> 4)) >> 16), py = SCREEN_H / 2 - (int)(((v >> 4) * (per >> 4)) >> 16);
        const int size = snow ? per / 3584 : per * 3 / 1024;
        if (px < 1 || px >= SCREEN_W - 2 || py + size < 0 || py - size >= SCREEN_H)
            continue;
        if (!world_open_sky(w, FLOOR(x), FLOOR(y), FLOOR(zz)) || !sight_clear(w, c, dx, dy, dz))
            continue;
        drawn++;
        const int wide = snow ? size < 1 ? 1 : size > 4 ? 4 : size : a < FIX(5) ? 2 : 1;
        const int tall = snow ? wide : size;
        for (int q = py < 0 ? 0 : py; q < py + tall && q < SCREEN_H; q++)
            for (int p = px; p < px + wide && p < SCREEN_W; p++) {
                uint16_t *at = &fb[q * SCREEN_W + p];
                if (snow)
                    *at = colour;
                else
                    blend(at, colour);
            }
    }
    return drawn;
}
