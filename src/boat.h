/* Boats (2.4): made from planks, put down on water, rowed quicker than you can swim. They stay
 * where you leave them, and are saved. Made of a few plain boxes, like the animals. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "render.h"

struct Game;

#define BOATS_MAX 8               /* in the whole world; the one left longest ago gives way */
#define BOAT_BOXES 16             /* in one */
#define BOATS_BOXES (BOATS_MAX * BOAT_BOXES)

typedef struct {
    fix x, y, z;                  /* the middle of its floor */
    fix vx, vy, vz;
    int yaw;                      /* its bow: (sin yaw, cos yaw), 0 .. ANGLE_MASK */
    int turn;                     /* how fast it turns */
    int row;                      /* where the oars are in a stroke, angle steps */
    int hit_ms, hits;             /* struck lately, and how often */
    uint32_t order;               /* which was put there after which */
    uint8_t alive, realm;
} Boat;

typedef struct {
    Boat b[BOATS_MAX];
    int riding;                   /* the one you sit in, -1 none */
    int at;                       /* the one under the crosshair, nearer than anything else; -1 */
    uint32_t order;               /* the last one's */
} Boats;

void boats_reset(Boats *b);
int boats_count(const Boats *b);
/* One put there: its number, or -1. */
/* One on the water at (x, y, z), nobody using it: 0 if there is none, or no room. */
int boats_lay(struct Game *g, int x, int y, int z, int yaw);
int boats_put(Boats *b, int realm, fix x, fix y, fix z, int yaw);
/* A loaded world: if you were in one, you still are. */
void boats_loaded(struct Game *g);
/* You are no longer in one: through a portal, or waking up somewhere else. */
void boats_leave(struct Game *g);

/* Sitting in a boat or a cart whose floor is at (x, y, z); and out of it, to land beside it if there is some. */
void ride_seat(struct Game *g, fix x, fix y, fix z, int yaw, int row);
void ride_out(struct Game *g, fix x, fix y, fix z);

/* You sit in one: it goes as the keys say and takes you along, and player_update is left out. 0: you don't. */
struct Input;
int boats_ride(struct Game *g, const struct Input *in, int dt);
/* All of them, on the water or falling. */
void boats_update(struct Game *g, int dt);
/* What the crosshair is on (called at the end of find_target, g->aim is set): sets b->at. */
void boats_aim(struct Game *g);
/* Enter pressed: get into the one aimed at, or put down the one you hold. 1: it did something. */
int boats_use(struct Game *g, int item);
/* The break key at the one aimed at. 1: it is for the boat. */
int boats_struck(struct Game *g, const struct Input *in);
/* A burst at (x, y, z) throws those near. */
void boats_blast(struct Game *g, fix x, fix y, fix z);
/* Those that can be seen, as boxes, but for the one you sit in: that and you (outside: seen from there)
 * are boats_yours, as they are drawn into each other. */
int boats_boxes(const struct Game *g, const Camera *eye, RBox *out, int max);
int boats_yours(const struct Game *g, const Camera *eye, int outside, RBox *out, int max);
