/* The time of day: a day of 20 minutes.
 *
 *     0 s  morning: full daylight
 *   590 s  dusk begins: the light falls over 100 s, setting off and arriving gently
 *   690 s  night
 *  1100 s  dawn: the light comes back over 100 s, the same way
 *  1200 s  morning again
 *
 * A new world starts in the morning. The sun crosses the sky from east to west between
 * the middle of dawn and the middle of dusk; the moon goes round opposite it. */
#pragma once
#include <stdint.h>

#define DAY_MS 1200000u
#define DUSK_MS 590000u
#define NIGHT_MS 690000u
#define DAWN_MS 1100000u

/* How light it is, 0 (night) .. lights - 1 (full day). */
int day_light(uint32_t ms, int lights);
/* The sun's angle round the sky (fixed.h angle steps): 0 rising in the east, a quarter
 * turn at its highest, half a turn setting in the west. */
int day_sun(uint32_t ms);
/* "day", "dusk", "night" or "dawn" (for logs). */
const char *day_part(uint32_t ms);
