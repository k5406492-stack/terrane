#include "arrows.h"
#include "gait.h"

#define PULL FIX(12)                 /* as the skeletons' arrows fall */
#define STEPS 4                      /* a frame's flight in so many parts */

void arrows_reset(Arrows *z)
{
    for (int i = 0; i < ARROWS_MAX; i++)
        z->a[i].ms = 0;
}

int arrows_count(const Arrows *z)
{
    int n = 0;
    for (int i = 0; i < ARROWS_MAX; i++)
        n += z->a[i].ms > 0;
    return n;
}

void arrows_shoot(Arrows *z, fix x, fix y, fix zz, int yaw, int pitch, int draw, int points, int force)
{
    Arrow *a = &z->a[0];
    for (int i = 1; i < ARROWS_MAX; i++)            /* a free one, or the oldest */
        if (z->a[i].ms < a->ms)
            a = &z->a[i];
    const fix fast = FIX(10) + FIX(18) * draw / 256, flat = fmul(fcos(pitch), fast);
    *a = (Arrow){.x = x, .y = y, .z = zz, .vx = fmul(fsin(yaw), flat), .vy = fmul(fsin(pitch), fast),
                 .vz = fmul(fcos(yaw), flat), .ms = 4000, .points = (uint8_t)points, .force = (uint8_t)force};
}

int arrows_update(Arrows *z, const World *w, const Foes *foes, const Animals *animals, int dt_ms, ArrowHit *out, int max)
{
    int n = 0;
    dt_ms = dt_ms > 100 ? 100 : dt_ms;
    const fix t = FIX_FRAC(dt_ms, 1000 * STEPS);
    for (int i = 0; i < ARROWS_MAX && n < max; i++) {
        Arrow *a = &z->a[i];
        if (!a->ms)
            continue;
        a->ms = a->ms > dt_ms ? a->ms - dt_ms : 0;
        for (int k = 0; k < STEPS && a->ms; k++) {
            a->vy -= fmul(PULL, t);
            const fix dx = fmul(a->vx, t), dy = fmul(a->vy, t), dz = fmul(a->vz, t);
            fix near = FIX_ONE;                     /* (in parts of this step) */
            const int foe = foes_pick(foes, a->x, a->y, a->z, dx, dy, dz, near, &near);
            const int beast = animals_pick(animals, a->x, a->y, a->z, dx, dy, dz, near, &near);
            const int x = FLOOR(a->x + dx), y = FLOOR(a->y + dy), zz = FLOOR(a->z + dz);
            const int away = !world_loaded(w, x, zz) || y < 0;
            const int block = !away && y < WORLD_H && world_in_solid(w, a->x + dx, a->y + dy, a->z + dz);
            if (foe >= 0 || beast >= 0 || block) {
                out[n++] = (ArrowHit){.foe = beast >= 0 ? -1 : foe, .beast = beast, .block = block && foe < 0 && beast < 0,
                                      .x = a->x, .y = a->y, .z = a->z, .from_x = a->x - a->vx, .from_z = a->z - a->vz,
                                      .points = a->points, .force = a->force};
                a->ms = 0;
            } else if (away) {
                a->ms = 0;
            }
            a->x += dx, a->y += dy, a->z += dz;
        }
    }
    return n;
}

int arrows_boxes(const Arrows *z, RBox *out, int max)
{
    int n = 0;
    for (int i = 0; i < ARROWS_MAX && n < max; i++) {
        const Arrow *a = &z->a[i];
        if (!a->ms)
            continue;
        const int yaw = heading(a->vx, a->vz);
        const fix along = fmul(a->vx, fsin(yaw)) + fmul(a->vz, fcos(yaw));
        out[n++] = (RBox){.x = a->x, .y = a->y, .z = a->z, .hx = FIX_ONE / 32, .hy = FIX_ONE / 32, .hz = FIX_ONE * 5 / 16,
                          .r = 212, .g = 200, .b = 176, .yaw = yaw, .tilt = heading(a->vy, along)};
    }
    return n;
}
