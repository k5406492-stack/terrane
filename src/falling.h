/* Loose blocks (2.6): sand, red sand, ash sand and gravel fall when what is under them goes, a stack
 * of them from the bottom up; and lit powder kegs, which fall too, and are thrown by a blast. While it
 * falls a block is not in the world: it is one of these, drawn with the block's own sides (render.h,
 * RFall), and saved. It lies down as a block again, or breaks into a drop on what it cannot take the
 * place of. The land is made with sand over some caves: that stays until a block next to it changes.
 * Nothing is looked at while nothing falls. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "render.h"
#include "world.h"

struct Game;

#define FALLS_LOOSE 24            /* so many of sand and gravel at once; the others wait their turn */
#define FALLS_KEGS 8              /* and so many lit kegs */
#define FALLS_MAX (FALLS_LOOSE + FALLS_KEGS)
#define FALLS_WAIT 256
#define FALL_FIRST_MS 100         /* from when it loses its hold to when it goes */

typedef struct {
    fix x, y, z;                  /* the middle of its underside */
    fix vx, vy, vz;
    int ms;                       /* a keg: until it bursts */
    Block b;                      /* B_AIR: none */
} Fall;

typedef struct {
    Fall f[FALLS_MAX];
    int n;                        /* how many there are */
    struct { int32_t x, z; int16_t ms; uint8_t y; } wait[FALLS_WAIT];      /* about to go */
    int waits;
} Falls;

/* Does it fall when nothing is under it? */
static inline int block_loose(Block b) { return b == B_SAND || b == B_GRAVEL || b == B_RED_SAND || b == B_ASH_SAND; }

void falls_reset(Falls *f);
/* The block at (x, y, z) changed: it and those round it may have lost their hold. */
void falls_poke(Falls *f, const World *w, int x, int y, int z);
/* A lit keg there (the middle of its underside): 0 if there are too many. */
int falls_keg(Falls *f, fix x, fix y, fix z, int ms);
/* Blown away from (x, y, z), by how near they are. */
void falls_thrown(Falls *f, fix x, fix y, fix z);
void falls_update(struct Game *g, int dt);
/* All of them down at once, before the window is made again somewhere else. */
void falls_down(struct Game *g);
/* You go from the surface to the Deeps or back, all of it up blocks higher (before the window is made again). */
void falls_cross(struct Game *g, int up);
int falls_shown(const Falls *f, RFall *out);
