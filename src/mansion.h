/* Who lives in the raiders' mansion (3.1; the house itself: mansion_gen.h). Each stands for a mark in the floor and comes
 * as you come near, six at a time at most; when one falls its mark goes, so a house once cleared stays empty. And in
 * the prison sits a village's guard, until you let it out. Platform-free. */
#pragma once
#include <stdint.h>
#include "foes.h"

struct Game;
#define MANSION_MOST 6
#define MANSION_BAND 5                   /* (Foe.band: day and distance don't take it) */
typedef struct {
    int ms;
    int8_t of[FOES_MAX];                 /* foe i's mark + 1 */
} MansionLife;

void mansion_update(struct Game *g, int dt);
/* Foe i has fallen. */
void mansion_fell(struct Game *g, int i);
