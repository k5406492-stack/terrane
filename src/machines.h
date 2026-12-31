/* What the wiring works that holds things: hoppers, dispensers, droppers, and how full a thing is for a
 * comparator. What lies in a hopper, dispenser or dropper is kept as a chest's things are (chests.h).
 *
 * A hopper takes what lies over it (out of a chest, a furnace, a brewing stand, or off the ground) and
 * hands it on where it pours, a thing every HOPPER_MS; a spark holds it still. A dropper lets a thing go
 * at each new spark, a dispenser uses it: it shoots arrows, pours buckets, lights and lays kegs,
 * feeds plants, throws potions, puts boats and minecarts down. Platform-free. */
#pragma once
#include "game.h"

#define HOPPER_MS 400
#define HOPPER_SLOTS 5
#define DISPENSER_SLOTS 9

void machines_update(Game *g, int dt_ms);
/* 0 empty .. 15 full; -1: nothing that holds things is there. (For the comparators: spark.h) */
int machines_full(void *game, int x, int y, int z);
