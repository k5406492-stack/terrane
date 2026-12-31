/* Runes beyond the table (3.0): what the anvil makes of two things, what books hold, what a
 * pick with SILK leaves. Which runes there are and what they fit is in items.h. Platform-free. */
#pragma once
#include "items.h"

#define ANVIL_MOST 39                         /* levels one job may cost */
/* Two things on the anvil: what comes out (0: nothing does) in *out, the levels it takes, and how many
 * of b go into it. a tool and another like it, or what it is made of, or a book with runes. */
int anvil_makes(const Slot *a, const Slot *b, Slot *out, int *levels, int *uses);
/* What mends such a thing (an item, or a group RG_...; 0: nothing). */
int item_mender(int item);
/* The runes of one and the other together, as far as they fit `item`; *cost: levels for what b adds. */
uint32_t runes_join(int item, uint32_t a, uint32_t b, int *cost);
/* Runes for a thing as the table or a chest gives them: `power` is the level asked for (1 .. 30);
 * treasure: MENDING may be among them. *first: the one the table shows. */
uint32_t runes_roll(int item, int power, int treasure, uint32_t rnd, uint32_t *first);
/* The block as it is, as an item, that SILK leaves (0: it makes no difference). */
int item_whole(int block);
