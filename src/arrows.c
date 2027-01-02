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

static Arrow *room_for_one(Arrows *z)
{
    Arrow *a = &z->a[z->a[0].ms && z->a[0].trident];
    for (int i = 1; i < ARROWS_MAX; i++)            /* a free one, or the oldest (never the trident) */
        if (z->a[i].ms < a->ms && !(z->a[i].ms && z->a[i].trident))
            a = &z->a[i];
    return a;
}

void arrows_rocket(Arrows *z, fix x, fix y, fix zz, fix vx, fix vy, fix vz, int how, int ms)
{
    *room_for_one(z) = (Arrow){.x = x, .y = y, .z = zz, .vx = vx, .vy = vy, .vz = vz, .ms = ms, .rocket = (uint8_t)how};
}

void arrows_shoot(Arrows *z, fix x, fix y, fix zz, int yaw, int pitch, int draw, int points, int force)
{
    Arrow *const a = room_for_one(z);
    const fix fast = FIX(10) + FIX(18) * draw / 256, flat = fmul(fcos(pitch), fast);
    *a = (Arrow){.x = x, .y = y, .z = zz, .vx = fmul(fsin(yaw), flat), .vy = fmul(fsin(pitch), fast),
                 .vz = fmul(fcos(yaw), flat), .ms = ARROW_MS, .points = (uint8_t)points, .force = (uint8_t)force};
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
        if (a->trident == 2) {
            for (int k = 0; k < STEPS; k++)
                a->x += fmul(a->vx, t), a->y += fmul(a->vy, t), a->z += fmul(a->vz, t);
            continue;
        }
        if (!a->ms && a->trident)                   /* (it has flown its time) */
            out[n++] = (ArrowHit){.foe = -1, .beast = -1, .at = i, .trident = 1, .x = a->x, .y = a->y, .z = a->z};
        if (!a->ms && a->rocket) {
            out[n++] = (ArrowHit){.foe = -1, .beast = -1, .at = i, .rocket = a->rocket, .x = a->x, .y = a->y, .z = a->z};
            continue;
        }
        for (int k = 0; k < STEPS && a->ms; k++) {
            a->vy += a->rocket == 1 ? fmul(FIX(9), t) : a->rocket ? 0 : -fmul(PULL, t);
            const fix dx = fmul(a->vx, t), dy = fmul(a->vy, t), dz = fmul(a->vz, t);
            fix near = FIX_ONE;                     /* (in parts of this step) */
            const int foe = a->rocket == 1 ? -1 : foes_pick(foes, a->x, a->y, a->z, dx, dy, dz, near, &near);
            const int beast = a->rocket == 1 ? -1 : animals_pick(animals, a->x, a->y, a->z, dx, dy, dz, near, &near);
            const int x = FLOOR(a->x + dx), y = FLOOR(a->y + dy), zz = FLOOR(a->z + dz);
            const int away = !world_loaded(w, x, zz) || y < 0;
            const int block = !away && y < WORLD_H && world_in_solid(w, a->x + dx, a->y + dy, a->z + dz);
            if (foe >= 0 || beast >= 0 || block) {
                out[n++] = (ArrowHit){.foe = beast >= 0 ? -1 : foe, .beast = beast, .block = block && foe < 0 && beast < 0,
                                      .x = a->x, .y = a->y, .z = a->z, .from_x = a->x - a->vx, .from_z = a->z - a->vz,
                                      .points = a->points, .force = a->force, .at = i, .trident = a->trident, .rocket = a->rocket};
                a->ms = 0;
            } else if (away) {
                if (a->trident)
                    out[n++] = (ArrowHit){.foe = -1, .beast = -1, .at = i, .trident = 1, .x = a->x, .y = a->y, .z = a->z};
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
        if (a->trident && n + ARROW_BOXES <= max) {     /* the shaft, the bar, three points */
            const fix sx = fcos(yaw) / 7, sz = -fsin(yaw) / 7, fx = fmul(a->vx, FIX_ONE), fz = fmul(a->vz, FIX_ONE), fy = a->vy;
            const fix ax = fx < 0 ? -fx : fx, ay = fy < 0 ? -fy : fy, az = fz < 0 ? -fz : fz, far = 1 + (ax > az ? (ax > ay ? ax : ay) : az > ay ? az : ay);
            const fix wx = (fix)(((int64_t)fx << 16) / far), wy = (fix)(((int64_t)fy << 16) / far), wz = (fix)(((int64_t)fz << 16) / far);
            const int tilt = heading(a->vy, fmul(a->vx, fsin(yaw)) + fmul(a->vz, fcos(yaw)));
            out[n++] = (RBox){.x = a->x, .y = a->y, .z = a->z, .hx = FIX_ONE / 28, .hy = FIX_ONE / 28, .hz = FIX_ONE * 11 / 16, .r = 52, .g = 128, .b = 124, .yaw = yaw, .tilt = tilt};
            out[n++] = (RBox){.x = a->x + wx * 9 / 16, .y = a->y + wy * 9 / 16, .z = a->z + wz * 9 / 16, .hx = FIX_ONE / 5, .hy = FIX_ONE / 28, .hz = FIX_ONE / 28,
                              .r = 92, .g = 178, .b = 166, .yaw = yaw, .tilt = tilt};
            for (int k = -1; k <= 1; k++)
                out[n++] = (RBox){.x = a->x + wx * 12 / 16 + k * sx, .y = a->y + wy * 12 / 16, .z = a->z + wz * 12 / 16 + k * sz, .hx = FIX_ONE / 32, .hy = FIX_ONE / 32,
                                  .hz = FIX_ONE * (k ? 3 : 4) / 16, .r = 158, .g = 222, .b = 206, .yaw = yaw, .tilt = tilt};
            continue;
        }
        const fix along = fmul(a->vx, fsin(yaw)) + fmul(a->vz, fcos(yaw));
        if (a->rocket) {
            out[n++] = (RBox){.x = a->x, .y = a->y, .z = a->z, .hx = FIX_ONE / 14, .hy = FIX_ONE / 14, .hz = FIX_ONE / 4,
                              .r = 206, .g = 52, .b = 44, .yaw = yaw, .tilt = heading(a->vy, along)};
            continue;
        }
        out[n++] = (RBox){.x = a->x, .y = a->y, .z = a->z, .hx = FIX_ONE / 32, .hy = FIX_ONE / 32, .hz = FIX_ONE * 5 / 16,
                          .r = 212, .g = 200, .b = 176, .yaw = yaw, .tilt = heading(a->vy, along)};
    }
    return n;
}
