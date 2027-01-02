/* The arrows you shoot (2026-12-23; the monsters' own fly in foes.c): a curve until they meet a
 * creature or a block. What they do there is for the game to say. Platform-free. */
#ifndef TERRANE_ARROWS_H
#define TERRANE_ARROWS_H

#include <stdint.h>
#include "animals.h"
#include "foes.h"
#include "render.h"
#include "world.h"

#define ARROWS_MAX 5
#define ARROW_MS 4000                /* in the air at most */
#define ARROW_BOXES 5                /* of a trident; an arrow is one */

typedef struct {
    fix x, y, z, vx, vy, vz;
    int ms;                      /* left to fly; 0: none */
    uint8_t points, force;       /* what it does; how hard it throws them back */
    uint8_t rocket;              /* a firework (3.2): 1 set off, going up; 2 shot from a crossbow */
    uint8_t trident;             /* your trident (temple.c): 1 on its way, 2 on its way back, through everything */
} Arrow;

typedef struct { Arrow a[ARROWS_MAX]; } Arrows;

/* Where one ended: in monster foe, in animal beast, or (both -1) in a block or nowhere. */
typedef struct { int foe, beast, block, at; fix x, y, z, from_x, from_z; uint8_t points, force, trident, rocket; } ArrowHit;     /* at: which arrow it was */

void arrows_reset(Arrows *z);
/* One from (x, y, z) the way yaw and pitch say; draw: how far the bow was drawn, 0 .. 256. */
void arrows_shoot(Arrows *z, fix x, fix y, fix zz, int yaw, int pitch, int draw, int points, int force);
/* A rocket set off at (x, y, z), to burst after ms: that is a hit too, wherever it is then. */
void arrows_rocket(Arrows *z, fix x, fix y, fix zz, fix vx, fix vy, fix vz, int how, int ms);
int arrows_count(const Arrows *z);
/* On by dt_ms; up to max hits into *out, returns how many. */
int arrows_update(Arrows *z, const World *w, const Foes *foes, const Animals *animals, int dt_ms, ArrowHit *out, int max);
int arrows_boxes(const Arrows *z, RBox *out, int max);

#endif
