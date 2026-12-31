/* Rain and snow (2026-12-23): it rains for a few minutes, then is dry for longer; in the cold
 * lands and the highlands it snows, over deserts and canyons nothing falls. The light goes down
 * a little and sun and stars are hidden. Only the drops near you are drawn, over the finished
 * picture (a sharp one standing still too), each looked at along its own line, so that none
 * falls through a roof or before a wall. No snow stays on the ground, and it makes no sound. */
#ifndef TERRANE_WEATHER_H
#define TERRANE_WEATHER_H

#include <stdint.h>
#include "render.h"
#include "world.h"

enum { FALLS_NOTHING, FALLS_RAIN, FALLS_SNOW };
#define WEATHER_TURN_MS 20000        /* from dry to full rain, and back */

typedef struct {
    int level;                       /* how hard: 0 .. 256 */
    int kind;                        /* FALLS_*, where you are */
    int ms;                          /* a clock for the falling drops */
    int cx, cz, known;               /* the chunk that kind is of */
} Weather;

/* One step: *raining and *left_ms (until it changes) are the game's, and saved. */
void weather_update(Weather *z, const World *w, int *raining, int *left_ms, uint32_t rnd, int x, int zz, int dt_ms);
/* Could any be seen from (x, y, z)? 0 in a cave or a closed room. */
int weather_shows(const Weather *z, const World *w, fix x, fix y, fix zz);
/* The drops, over the picture; light: the day's, 0 .. 256. How many were drawn. */
int weather_draw(const Weather *z, uint16_t *fb, const World *w, const Camera *c, int light);

/* Nothing in the way from the eye to what is (dx, dy, dz) from it? */
int sight_clear(const World *w, const Camera *c, fix dx, fix dy, fix dz);

#endif
