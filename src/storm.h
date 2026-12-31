/* Thunderstorms (3.0): one rain in four is one. The sky is darker still, monsters come by day, and every 10 to 30
 * seconds a bolt comes down somewhere within sixty blocks: jagged, from the clouds to the ground, with a flash
 * that lights the whole picture for a moment. It hurts what it strikes, and a puffcap near it is charged: its burst
 * reaches twice as far. In the cold lands snow settles on the ground while it falls, up to three layers, and goes
 * when it is dry again. After rain by day a rainbow stands opposite the sun for a minute (render.h, render_set_bow). */
#pragma once
#include <stdint.h>
#include "render.h"

struct Game;
#define STORM_RAIN 2                 /* Game.raining: 1 rain, 2 with thunder */
#define BOLT_MS 380                  /* how long one is seen */
#define BOLT_FAR 60
#define BOW_MS 60000
#define SNOW_EVERY_MS 9000           /* a little snow settles so often */
#define SNOW_MOST 200                /* blocks of it that fell since you came, at most */

typedef struct {
    int level;                       /* how dark: 0 .. 256, slowly */
    int wait_ms;                     /* until the next bolt */
    int bolt_ms;                     /* left of the one now */
    fix x, y, z;                     /* where it struck */
    uint32_t shape;                  /* its jags */
    int bow_ms;                      /* left of the rainbow */
    int was;                         /* it rained */
    int snow_ms, settled;
    int north, ncx, ncz, known;      /* the northern lights: 0 .. 256; the chunk they were asked about */
    int cold;
    uint32_t rng;
} Storm;

void storm_reset(Storm *z);
void storm_update(struct Game *g, int dt_ms);
/* A bolt comes down at block column (x, z), now. */
void storm_strike(struct Game *g, int x, int z);
/* The cell just over the ground of column (x, z), or the one the snow on it lies in. */
int storm_snow_at(const World *w, int x, int z);
/* Changes with what it adds to a still picture; 0: nothing. */
uint32_t storm_key(const Storm *z);
/* The night's own: northern lights over the cold lands on every other clear night, and a shooting star now and then,
 * told from the clock alone. */
#define STAR_EVERY_MS 9000
#define STAR_MS 600
int storm_star(const struct Game *g, int *yaw, int *up);     /* how far one is on its way, 1 .. 256; 0: none now */
void storm_night_draw(const struct Game *g, uint16_t *fb, const Camera *c);
uint32_t storm_night_key(const struct Game *g);
/* The bolt and its flash over the finished view. sky: you could see the sky from here. */
void storm_draw(Storm *z, uint16_t *fb, const World *w, const Camera *c, int sky);
