/* Rails and minecarts (2.6). Rails join by themselves as they are laid: straight on, round a corner,
 * up a block. A powered rail with a spark speeds a cart up, one without stops it. A cart keeps to
 * the rails, rolls downhill, carries you or an animal, and is a loose box where the rails end.
 * Carts stay where they are left and are saved. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "render.h"
#include "world.h"

struct Game;
struct Input;

/* ---- rails ---- */

/* The rail joined to end k of the one at (x, y, z): 1, its cell and the end of it that meets; or 0. */
typedef struct { int x, y, z, end; Block b; } RailAt;
int rail_next(const World *w, int x, int y, int z, int k, RailAt *to);
/* A rail was laid at (x, y, z): it and those round it turn to each other. */
void rails_join(World *w, int x, int y, int z);

/* ---- carts ---- */

#define CARTS_MAX 12              /* in the whole world; the one left longest ago gives way */
#define CART_BOXES 8              /* in one */
#define CARTS_BOXES (CARTS_MAX * CART_BOXES)

typedef struct {
    fix x, y, z;                  /* the middle of its floor */
    fix vx, vy, vz;               /* off the rails */
    int32_t rx, rz;               /* on them: the rail's cell, */
    int16_t ry;
    uint8_t on;                   /*   whether it is, */
    Block way;                    /*   the rail it was, */
    fix t, go;                    /*   how far from its first end (0 .. 1), and blocks a second to the other */
    int yaw, tilt;
    int hit_ms, hits;             /* struck lately, and how often */
    int animal;                   /* who rides in it (its number), -1 nobody */
    uint32_t order;
    uint8_t alive, realm;
} Cart;

typedef struct {
    Cart c[CARTS_MAX];
    int riding;                   /* the one you sit in, -1 none */
    int at;                       /* the one under the crosshair, -1 */
    uint32_t order;
} Carts;

void carts_reset(Carts *c);
int carts_count(const Carts *c);
/* One put there: its number, or -1. */
/* One onto the rail at (x, y, z), nobody using it: 0 if there is none. */
int carts_lay(struct Game *g, int x, int y, int z, int yaw);
int carts_put(Carts *c, int realm, fix x, fix y, fix z, int yaw);
/* How fast it goes. */
void cart_speed(const Cart *c, fix *vx, fix *vz);
/* A loaded world: who was in one still is. */
void carts_loaded(struct Game *g);
void carts_leave(struct Game *g);
/* You sit in one: 1, and player_update is left out. */
int carts_ride(struct Game *g, const struct Input *in, int dt);
void carts_update(struct Game *g, int dt);
void carts_aim(struct Game *g);
int carts_use(struct Game *g, int item);
int carts_struck(struct Game *g, const struct Input *in);
void carts_blast(struct Game *g, fix x, fix y, fix z);
int carts_boxes(const struct Game *g, const Camera *eye, RBox *out, int max);
int carts_yours(const struct Game *g, const Camera *eye, int outside, RBox *out, int max);
