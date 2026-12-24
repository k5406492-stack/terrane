/* Water running into gaps (2026-12-20). The sea and lakes stand still until a block next to
 * them is broken; then water runs into the gap, a block every FLOW_STEP_MS:
 *   - an open cell fills if water is above it or beside it;
 *   - water falls into open space below it, as far as it goes;
 *   - water resting on something spreads sideways into open cells, at most FLOW_REACH
 *     blocks from where it started (so a broken lake shore makes a short stream, not a
 *     flood across the land).
 * The Hollow's glowwater runs the same way, as glowwater (2026-12-21), and lava, at a quarter of
 * the pace and half as far. Where water comes to lava the lava turns to obsidian, where lava comes
 * to water it turns to cobble (2.0).
 * Water that has run is an ordinary water block: it is saved, and can run again later.
 * Cells still waiting when the world is saved are not kept. */
#pragma once
#include <stdint.h>
#include "world.h"

#define FLOW_MAX 192          /* cells waiting to fill; more are dropped */
#define FLOW_STEP_MS 250
#define FLOW_REACH 4

typedef struct {
    int32_t x, z;
    uint8_t y, reach;
} FlowCell;

typedef struct {
    FlowCell q[FLOW_MAX];
    int n;
    int ms;                   /* until the next step */
    unsigned beat;            /* lava runs in every fourth */
} Water;

void water_reset(Water *wt);
/* A block at (x, y, z) was just broken: water nearby may run in. */
void water_opened(Water *wt, const World *w, int x, int y, int z);
/* A liquid was poured out at (x, y, z): it runs on from there. */
void water_poured(Water *wt, World *w, int x, int y, int z);
/* What had run from a liquid scooped up there goes with it: how many cells. */
int water_drained(World *w, int x, int y, int z, uint8_t liquid);
/* Move the water on; returns how many cells filled (each is a world_edit). */
int water_update(Water *wt, World *w, int dt_ms);
