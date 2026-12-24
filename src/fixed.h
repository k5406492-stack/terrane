/* 16.16 fixed-point numbers and angles. The calculator's CPU has no floating point unit,
 * so the engine uses integers only, which also makes the PC and calculator builds agree. */
#pragma once
#include <stdint.h>
#include "assets.h"

typedef int32_t fix;

#define FIX_SHIFT 16
#define FIX_ONE (1 << FIX_SHIFT)
#define FIX(i) ((fix)((i) * FIX_ONE))             /* whole number to fix */
#define FIX_FRAC(num, den) ((fix)((int64_t)(num) * FIX_ONE / (den)))
#define FLOOR(f) ((int)((f) >> FIX_SHIFT))

static inline fix fmul(fix a, fix b) { return (fix)(((int64_t)a * b) >> FIX_SHIFT); }
static inline fix fdiv(fix a, fix b) { return (fix)((int64_t)a * FIX_ONE / b); }

static inline fix fsqrt(fix a)            /* (rounded down; a below 0 counts as 0) */
{
    uint64_t v = a > 0 ? (uint64_t)a << FIX_SHIFT : 0, r = 0;
    for (uint64_t b = (uint64_t)1 << 46; b; b >>= 2)
        if (v >= r + b)
            v -= r + b, r = (r >> 1) + b;
        else
            r >>= 1;
    return (fix)r;
}

/* Angles: 4096 steps per full turn. */
#define ANGLE_STEPS 4096
#define ANGLE_MASK (ANGLE_STEPS - 1)
#define DEG(d) ((int)((d) * ANGLE_STEPS / 360))

static inline fix fsin(int a) { return SIN_TABLE[a & ANGLE_MASK]; }
static inline fix fcos(int a) { return SIN_TABLE[(a + ANGLE_STEPS / 4) & ANGLE_MASK]; }

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
