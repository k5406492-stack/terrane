/* Chips flying off a block you hit or break, and drops when you fall into water: a few small
 * boxes that live for half a second (drawn like the animals' boxes, render.h). */
#pragma once
#include <stdint.h>
#include "render.h"
#include "world.h"

#define CHIPS_MAX 20

typedef struct {
    fix x, y, z, vx, vy, vz;
    int ms;                       /* left to live; 0: none */
    int shrink;                   /* it shrinks away over this many ms; 0: it doesn't */
    uint8_t r, g, b, size;        /* half size in 1/64 */
} Chip;

typedef struct { Chip c[CHIPS_MAX]; uint32_t rng; } Chips;

void chips_reset(Chips *z);
/* n off the face (nx, ny, nz) of block (x, y, z), a `block`; 0 0 0: from all through it. */
void chips_block(Chips *z, int block, int x, int y, int zz, int nx, int ny, int nz, int n);
/* The block is gone: it falls apart into its eight corners, which fly off and shrink away. */
void chips_burst(Chips *z, int block, int x, int y, int zz);
/* n drops thrown up round (x, y, z). */
void chips_splash(Chips *z, fix x, fix y, fix zz, int n);
/* n bits of one colour out of a ball `out` big round (x, y, z). */
void chips_puff(Chips *z, fix x, fix y, fix zz, fix out, int r, int g, int b, int n);
void chips_update(Chips *z, const World *w, int dt_ms);
int chips_boxes(const Chips *z, RBox *out, int max);
