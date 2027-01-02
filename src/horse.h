/* Horses and donkeys (3.0). They are animals like the others (animals.h) until you get on one: then it goes as the keys
 * say, and this moves it. A wild one throws you until it trusts you; a tame one without a saddle goes its own way.
 * Keys as in the boat: forward trots and stops at a drop, two taps forward gallop and stop at nothing, the jump key
 * held gathers for a jump, Shift gets off. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "render.h"

struct Game;
struct Input;

typedef struct {
    int riding;                   /* the animal you sit on, -1 none */
    int gather_ms;                /* the jump key held so long, of GATHER_MS */
    int toss_ms, buck_ms;         /* a wild one: until it makes up its mind; how long you have been on it */
    int turn;                     /* how fast the view turns by key */
    fix speed, vy, top;           /* along the way it faces; up; the highest since it last stood */
    int down, gallop, tap_ms, fwd_was, jump_was;
    int burn_ms;
    int dash_ms, use_was;         /* a wader: in a hurry for so long; Enter was down */
} Horse;

#define GATHER_MS 900
#define PACK_SLOTS 15             /* what a donkey's chests hold */

void horse_reset(Horse *h);
/* A loaded world: if you sat on one, you still do. */
void horse_loaded(struct Game *g);
/* At a gallop: 1, and a point ahead of you, where the land is wanted first. */
int horse_ahead(const struct Game *g, fix *x, fix *z);
/* You are no longer on one: through a portal, or waking up somewhere else. */
void horse_leave(struct Game *g);
/* You sit on one: player_update is left out. 0: you don't. */
int horse_ride(struct Game *g, const struct Input *in, int dt);
/* Enter at animal i with item: 1 if it was for a horse, a lead or a post; what to say in *note (or 0). */
int horse_use(struct Game *g, int i, int item, const char **note);
/* Enter at a fence with animals on a lead: they are tied to it. 1 if so. */
int horse_tie(struct Game *g, int x, int y, int z);
/* It died, or is about to: what it wears and carries falls. */
void horse_spill(struct Game *g, int i);
/* The leads, and (outside: you and) the one you ride. */
int horse_boxes(const struct Game *g, const Camera *eye, int outside, RBox *out, int max);
#define HORSE_BOXES 28            /* leads, and the one you ride */
uint32_t horse_hud_key(const struct Game *g);
