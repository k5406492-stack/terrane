/* The way to the World's End (2.7). A Seeker's Eye thrown up flies towards the nearest stronghold
 * (hold_gen.h) and says how far it is; one time in five it breaks. Twelve of them in the frames
 * round the gate there open it. A Wraith Pearl, thrown, takes you to where it comes down.
 * Platform-free. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "render.h"
#include "shapes.h"

struct Game;

typedef struct { fix x, y, z, vx, vy, vz; int ms; uint8_t breaks; } Thrown;       /* ms left; 0: none */
typedef struct { Thrown eye, pearl; } Gate;                                       /* (not saved) */

/* Enter pressed with that in hand: 1 if it was an eye or a pearl. */
int gate_use(struct Game *g, int item);
void gate_update(struct Game *g, int dt_ms);
/* What of it is in the air, for the picture: up to GATE_SPRITES. */
#define GATE_SPRITES 2
int gate_sprites(const struct Game *g, RSprite *out);
/* Frame (x, y, z) belongs to a whole ring: how many of its twelve still want an eye, its middle in
 * *cx, *cz; -1: to none. */
int gate_ring(const struct Game *g, int x, int y, int z, int *cx, int *cz);
