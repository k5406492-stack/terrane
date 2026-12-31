/* The cities of the World's End (3.0; their land is in city_gen.h): the lurkers in them, and the gateways
 * between the great island and the nearest one with a ship. Platform-free. */
#pragma once
#include "fixed.h"

struct Game;

#define CITY_LURKERS 4           /* about you at once */

typedef struct { int ms; } CityLife;      /* to the next look round, once a second (not saved) */

void city_update(struct Game *g, int dt_ms);
/* The lurker at (x, y, z) is no more: its stone is an ordinary one from now on. */
void city_fell(struct Game *g, int x, int y, int z);
/* The dragon is beaten: the gateway at the rim opens. 0: this world has no cities. */
int city_opens(struct Game *g);
/* You stand in a gate at the World's End: 0 the way home, 1 out to the city, 2 back to the great island; where to. */
int city_way(const struct Game *g, fix *x, fix *y, fix *z, int *yaw);
/* A bite of void fruit: somewhere else within 8 blocks. */
void city_fruit(struct Game *g);
