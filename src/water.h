/* Water that runs (2.6; before, from 2025-12, whole blocks of it filled gaps). The sea and the
 * lakes are sources and stand still until something changes next to them. From a source, water
 *   - falls into the open below it, as far as it goes (the eighth height);
 *   - on ground runs sideways, an eighth lower with each block and so 7 blocks far (S_FLOW),
 *     toward the nearest drop within FLOW_SEEKS blocks if there is one, else every way;
 *   - washes away torches, plants, rails and wires, and turns lava to obsidian or cobble;
 *   - runs dry, bit by bit, when its source is gone;
 *   - becomes a source itself between two of them, on ground (not lava).
 * Lava runs at a sixth of the pace and 3 blocks far; in the Ember at half of it, and 7 far.
 * A cell is only looked at again after something changed at it or next to it: at rest this
 * costs nothing. What was still on its way when a world was saved runs on after it is loaded
 * (water_wake). */
#pragma once
#include <stdint.h>
#include "world.h"

#define FLOW_MAX 1024         /* cells waiting to be looked at */
#define FLOW_LOOKS 32         /* so many a frame at most */
#define FLOW_STEP_MS 250
#define FLOW_SEEKS 4
#define FLOW_FAR 7
#define FLOW_SPEED FIX_FRAC(15, 10)     /* what is in it goes along this fast, blocks a second */

typedef struct {
    int32_t x, z;
    uint8_t y, wait;          /* wait: beats still to pass (lava) */
} FlowCell;

typedef struct {
    FlowCell q[FLOW_MAX];     /* a ring */
    int first, n, left;       /* left: of these, still to look at in this beat */
    int ms;                   /* until the next beat */
    int lost;                 /* cells there was no room for */
    uint16_t slot[2 * FLOW_MAX];    /* where in q a cell waits, + 1 */
} Water;

/* Something is washed away: b, which stood at (x, y, z); by lava if burnt. */
typedef void (*WaterWash)(void *of, Block b, int x, int y, int z, int burnt);

void water_reset(Water *wt);
/* Something changed at (x, y, z): what runs there or next to it is to be looked at. */
void water_opened(Water *wt, const World *w, int x, int y, int z);
/* A liquid was poured out at (x, y, z): it meets what is there, and runs on. */
void water_poured(Water *wt, World *w, int x, int y, int z);
/* A world was loaded: all that was running in it runs on. */
void water_wake(Water *wt, const World *w);
/* The window went up by so much (between the surface and the Deeps). */
void water_shift(Water *wt, int up);
/* Move the water on; returns how many cells changed (each is a world_edit). */
int water_update(Water *wt, World *w, int dt_ms, WaterWash wash, void *of);
/* The liquid at a point, under its surface there (LIQUID_*, else 0). */
int water_at(const World *w, fix x, fix y, fix z);
/* Which way what is in the liquid at a point is taken: blocks a second along x and z; 0: nowhere. */
int water_drift(const World *w, fix x, fix y, fix z, fix *vx, fix *vz);
