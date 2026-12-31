/* The temple under the sea (3.0; its rooms are in temple_gen.h): the sentinels that keep it, the elder over
 * them, and the trident that is won there. Platform-free. */
#pragma once
#include <stdint.h>
#include "items.h"

struct Game;

typedef struct {
    int ms;                      /* to the next look round, once a second */
    int tries;                   /* looks since you came near: they are there at once, and come back slowly */
    uint8_t sapped;              /* you are inside and the elder lives: digging is hard work */
    Slot thrown;                 /* your trident, while it flies (saved as if it were in the bag) */
} Temple;

#define TEMPLE_SAPS 5            /* so many times as long for each block */

void temple_update(struct Game *g, int dt);
/* The elder fell at (x, z). */
void temple_fell(struct Game *g, int x, int z);
/* It has ended its flight: in your hand, in the bag, or at your feet. Nothing if there is none. */
void trident_home(struct Game *g);
/* Enter held draws it back, let go it flies. */
int trident_throw(struct Game *g, int draw);
/* Where it struck. */
void trident_lands(struct Game *g, int at, int32_t x, int32_t y, int32_t z);
/* On its way back. */
void trident_flies(struct Game *g);
