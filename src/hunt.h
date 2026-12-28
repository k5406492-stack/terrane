/* Buried treasure (2.4). A treasure map, from the chest of a wreck or now and then on a fishing
 * line, leads to one chest under a shore. The place is chosen, and the chest put there, when you
 * first look at the map, so it works in every world however old. One hunt at a time. */
#pragma once
#include <stdint.h>

struct Game;

typedef struct {
    uint8_t on;                           /* 1: a chest lies buried at x, y, z of the surface */
    uint8_t y;
    int32_t x, z;
    int32_t found;                        /* how many so far */
    int near;                             /* (not saved) you have been told that it is under here */
} Hunt;

#define HUNT_NEAR 120                     /* so far off at least, in blocks, .. */
#define HUNT_FAR 400                      /* .. and at most (twice that if there is no shore nearer) */

/* Enter pressed with that in hand: 1 if it is a treasure map (then the map screen opens on it). */
int hunt_use(struct Game *g, int item);
/* A chest at (x, y, z) has been opened or broken: is it the one? */
void hunt_opened(struct Game *g, int x, int y, int z);
/* Every frame: a word when you stand over it. */
void hunt_update(struct Game *g);
/* A good place to bury one, from where (x, z) is; *y: the ground's height. 0: none found. */
int hunt_place(const struct Game *g, int x, int z, uint32_t seed, int *px, int *py, int *pz);
