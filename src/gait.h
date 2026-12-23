/* Going about on legs: the small sums animals.c and foes.c share. */
#ifndef TERRANE_GAIT_H
#define TERRANE_GAIT_H

#include "fixed.h"

static inline int size_of(int v) { return v < 0 ? -v : v; }

/* The heading of (dx, dz) as a yaw: an atan2 good to about a fifth of a degree. */
static inline int heading(fix dx, fix dz)
{
    const fix ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz;
    if (!ax && !az)
        return 0;
    const fix r = ax < az ? fdiv(ax, az) : fdiv(az, ax);               /* 0..1 */
    /* atan r in steps (512 = 45 degrees): r(pi/4) + r(1-r)(0.2447 + 0.0663r), as steps */
    const fix c = FIX_FRAC(2447, 10000) + fmul(FIX_FRAC(663, 10000), r);
    int a = (int)((fmul(r, FIX(512)) + fmul(fmul(fmul(r, FIX_ONE - r), c), FIX(652))) >> 16);
    if (ax > az)
        a = 1024 - a;                   /* nearer the x axis */
    if (dz < 0)
        a = 2048 - a;
    if (dx < 0)
        a = -a;
    return a & ANGLE_MASK;
}

static inline fix toward(fix v, fix want, fix most)
{
    return v < want - most ? v + most : v > want + most ? v - most : want;
}

/* from angle a to angle b the shorter way: -2048 .. 2047 */
static inline int turn_to(int a, int b)
{
    const int d = (b - a) & ANGLE_MASK;
    return d >= ANGLE_STEPS / 2 ? d - ANGLE_STEPS : d;
}

/* v nearer to want: most of the way in a quarter of a second, `most` a second at the most */
static inline int ease_to(int v, int want, int most, int dt)
{
    const int d = want - v, k = size_of(d);
    int by = k * 9 * dt / 1000 + 1;
    by = by > most * dt / 1000 + 1 ? most * dt / 1000 + 1 : by;
    return by >= k ? want : d > 0 ? v + by : v - by;
}

/* Where the ray o + t d meets the box lo .. hi, if nearer than `most`; else -1. */
static inline fix ray_box(const fix o[3], const fix d[3], const fix lo[3], const fix hi[3], fix most)
{
    fix t0 = 0, t1 = most;
    for (int k = 0; k < 3; k++) {
        if (d[k] > -16 && d[k] < 16) {
            if (o[k] < lo[k] || o[k] > hi[k])
                return -1;
            continue;
        }
        fix ta = fdiv(lo[k] - o[k], d[k]), tb = fdiv(hi[k] - o[k], d[k]);
        if (ta > tb) {
            const fix t = ta;
            ta = tb, tb = t;
        }
        t0 = ta > t0 ? ta : t0, t1 = tb < t1 ? tb : t1;
        if (t0 > t1)
            return -1;
    }
    return t0 < most ? t0 : -1;
}

#endif
