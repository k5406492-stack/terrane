/* Things lying on the ground: what a broken block or a fallen creature leaves jumps out and
 * lies there, bobbing, until you walk up to it (or DROP_LIFE_MS are over). Small green lights
 * among them are experience. Platform-free. */
#pragma once
#include <stdint.h>
#include "items.h"

#define DROPS_MAX 96              /* (a full bag is 41 of them) */
#define DROP_LIFE_MS 300000
#define DROP_WAIT_MS 500          /* it can't be picked up before this */

typedef struct {
    fix x, y, z, vx, vy, vz;
    Slot s;                       /* count 0: experience */
    uint8_t alive, still, realm;
    uint16_t xp;
    int32_t age_ms;
} Drop;

typedef struct {
    Drop d[DROPS_MAX];
    uint32_t rng;
    uint8_t realm;                /* where new ones lie (drops_update sets it) */
} Drops;

void drops_reset(Drops *q, uint32_t seed);
uint32_t drops_roll(Drops *q);            /* a number out of its dice */
/* A burst at (x, y, z) throws what lies near. */
void drops_blast(Drops *q, const World *w, fix x, fix y, fix z);
/* How a burst at (x, y, z) throws what is at (ax, ay, az): less behind a wall; 0: not at all (game.c). */
int blast_throw(const World *w, fix x, fix y, fix z, fix ax, fix ay, fix az, fix *vx, fix *vy, fix *vz);
/* Lay a stack down at (x, y, z): it jumps a little. Joins one of the same lying near. */
void drops_thing(Drops *q, const Slot *s, fix x, fix y, fix z);
/* The same, thrown so that it comes down (dx, dy, dz) further on. */
void drops_toss(Drops *q, const Slot *s, fix x, fix y, fix z, fix dx, fix dy, fix dz);
void drops_item(Drops *q, int item, int n, fix x, fix y, fix z);
void drops_xp(Drops *q, int points, fix x, fix y, fix z);
int drops_count(const Drops *q);
/* Falling, floating, and coming to you when you (feet at px, py, pz) are near and inv has
 * room (inv 0: nobody takes them). Returns how many things were picked up; *xp grows. */
int drops_update(Drops *q, const World *w, fix px, fix py, fix pz, Slot *inv, int *xp, int dt_ms);
