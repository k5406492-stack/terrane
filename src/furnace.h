/* Furnaces: what lies in each one you have used, and its fire. A furnace is a block like any
 * other (B_FURNACE, or B_FURNACE_LIT while it burns); what is in it is kept here, as a chest's
 * things are (chests.h). They burn on wherever you are. Platform-free. */
#pragma once
#include <stdint.h>
#include "items.h"

enum { OVEN_IN, OVEN_FUEL, OVEN_OUT, OVEN_SLOTS };
#define COOK_MS 10000

typedef struct {
    int32_t x, z;
    uint8_t y, realm;
    Slot s[OVEN_SLOTS];
    int32_t burn_ms, burn_of;    /* what is left of the piece of fuel in it, of so long */
    int32_t cook_ms;             /* so far on what is being made */
    uint8_t smoker;              /* as its block was when last seen */
} Furnace;

typedef struct {
    Furnace *all;
    int n, cap;
} Furnaces;

int furnaces_find(const Furnaces *f, int realm, int x, int y, int z);
int furnaces_add(Furnaces *f, int realm, int x, int y, int z);     /* -1: no memory */
void furnaces_drop(Furnaces *f, int i);                            /* the last takes its number */
void furnaces_free(Furnaces *f);
/* All of them on by dt; the blocks of those in w light up and go out. Returns how many blocks
 * changed. */
int furnaces_update(Furnaces *f, World *w, int dt_ms);
