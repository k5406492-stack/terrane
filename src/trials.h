/* What happens in the trial chambers (3.1; their rooms: trials_gen.h): a cage wakes when you come to it, sends six
 * monsters two at a time, pays for it and rests for half an hour; a vault opens once for a key. And what comes from
 * there: wind charges, and the mace, which strikes the harder the further you fall. Platform-free. */
#pragma once
#include <stdint.h>
#include "player.h"
#include "render.h"
#include "world.h"

struct Game;
#define TRIAL_RESTS 24
#define TRIAL_RESTS_MS 1800000
#define TRIAL_MONSTERS 6
#define TRIAL_BAND 4                     /* (Foe.band: day and distance don't take it) */
#define CHARGES 4

typedef struct { int32_t x, z, ms; uint8_t y; } TrialRest;
typedef struct {
    TrialRest rest[TRIAL_RESTS];
    int n;
    struct { int on, x, y, z, kind, left, pays, ms; int8_t who[2]; } run;        /* the one at work */
    struct { int x, y, z, ms; } open;                                            /* a vault just opened */
    struct { fix x, y, z, vx, vy, vz; int ms; } charge[CHARGES];
    int look_ms, soft;                   /* soft: wind carries you: */
    fix soft_y;                          /* a fall counts only from here down */
} Trials;

void trials_update(struct Game *g, int dt);
int trials_use(struct Game *g, Block b, int press);
const char *trials_hint(const struct Game *g, Block b);
/* Enter with a wind charge in your hand. */
void trials_throw(struct Game *g);
/* A burst of wind: own: yours, which lifts you higher. */
void trials_gust(struct Game *g, fix x, fix y, fix z, int own);
/* How far you have just fallen for what that does to you, 0: you haven't landed. */
fix trials_soft(struct Game *g);
/* What your fall adds to a mace's blow; and it has struck: the fall is over. */
int trials_mace(const struct Game *g);
void trials_landed(struct Game *g);
int trials_boxes(const struct Game *g, RBox *out, int max);
/* The things of the dispenser there (chests.h): its number, -1: none. One the chambers came with is filled first. */
int trials_trap(struct Game *g, int x, int y, int z);
