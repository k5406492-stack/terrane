#include "daytime.h"
#include "fixed.h"

/* How far a change that takes `all` ms has come after ms, in 65536ths: an even pace but for
 * its first and last sixth, where it speeds up from and slows down to nothing. */
static uint32_t eased(uint32_t ms, uint32_t all)
{
    const uint32_t x = (uint32_t)((uint64_t)ms * 65536u / all), end = x < 32768u ? x : 65536u - x;
    const uint32_t a = 65536u / 6;
    const uint32_t y = end < a ? (uint32_t)((uint64_t)end * end * 3 / 65536u) : end - a / 2;
    const uint32_t e = (uint32_t)((uint64_t)y * 6 / 5);
    return x < 32768u ? e : 65536u - e;
}

int day_light(uint32_t ms, int lights)
{
    ms %= DAY_MS;
    const int top = lights - 1;
    if (ms < DUSK_MS)
        return top;
    if (ms < NIGHT_MS)              /* dusk: top down to 0 */
        return clampi(top - (int)(eased(ms - DUSK_MS, NIGHT_MS - DUSK_MS) * (unsigned)lights >> 16), 0, top);
    if (ms < DAWN_MS)
        return 0;
    return clampi((int)(eased(ms - DAWN_MS, DAY_MS - DAWN_MS) * (unsigned)lights >> 16), 0, top);  /* dawn */
}

int day_sun(uint32_t ms)
{
    /* sunrise at the middle of dawn, sunset at the middle of dusk */
    const uint32_t rise = (DAWN_MS + DAY_MS) / 2, set = (DUSK_MS + NIGHT_MS) / 2;
    const uint32_t up = set + DAY_MS - rise;              /* ms the sun is up */
    const uint32_t t = (ms % DAY_MS + DAY_MS - rise) % DAY_MS;   /* since sunrise */
    if (t < up)
        return (int)((uint64_t)t * (ANGLE_STEPS / 2) / up);
    return ANGLE_STEPS / 2 + (int)((uint64_t)(t - up) * (ANGLE_STEPS / 2) / (DAY_MS - up));
}

const char *day_part(uint32_t ms)
{
    ms %= DAY_MS;
    return ms < DUSK_MS ? "day" : ms < NIGHT_MS ? "dusk" : ms < DAWN_MS ? "night" : "dawn";
}
