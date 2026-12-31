/* Monsters (2026-12-23): the old ones everybody knows, in small boxes, with our own skins. In
 * survival only, and not with MONSTERS: OFF in the options.
 *
 *   on the land, at night (each to its own ground):
 *     zombie          slow, arms out; strikes with both
 *     skeleton        keeps its distance and shoots arrows
 *     spider          quick, climbs two blocks at a step, leaps at you
 *     slime           hops; falls apart into two small ones (marshes, caves)
 *     witch           throws a brew that slows you (marshes, now and then elsewhere)
 *     mummy           deserts: slower than a zombie, and harder to stop
 *     frost skeleton  snow lands: its arrows chill you
 *     gloomwing       a big moth; circles over you and swoops
 *     wraith          hooded, no feet; vanishes and stands somewhere else, often behind you
 *     puffcap         a toadstool; swells beside you and bursts (it hurts, but breaks no blocks)
 *   under the ground, at any time: zombies, skeletons, slimes, and
 *     cave spider     half the size, and quicker
 *   in deep water:
 *     sea zombie      after you only while you swim
 *   in the Netherglow (and very deep down):
 *     bone knight     a dark skeleton with a sword
 *     magma slime     a slime with fire in it
 *     stonegrim       slow, tall, plated with umbrite; one blow sends you flying (the murk's horns wake
 *                     a worse one: blind, it hunts by what it hears, caves.h)
 *   in the Ember (2.0):
 *     cinder wisp     a burning lantern adrift; throws three sparks at a time (the fortresses)
 *     drifter         huge, pale and slow, high over the lava; what it spits bursts
 *     tusker          boar-headed folk with gold axes; they leave you be, unless you strike one, and
 *                     give something for a piece of gold
 *   and on the grasslands:
 *     raider          a masked one with a crossbow, by night
 *
 * They come in out of sight and never near a lantern, nor in a village; at sunrise those
 * under the open sky burn up. Every blow is announced: arms go up, a body crouches or swells.
 * Few are about at once, and like the animals they aren't saved. */
#ifndef TERRANE_FOES_H
#define TERRANE_FOES_H

#include <stdint.h>
#include "fixed.h"
#include "world.h"
#include "render.h"
#include "chips.h"

#define FOES_MAX 6               /* in all, with the small ones of a slime */
#define FOES_MOST 4              /* that many come in by themselves */
#define FOE_BOXES 16             /* boxes in the biggest */
#define SHOTS_MAX 8
#define LAMP_NEAR 13             /* a lantern keeps them from coming in this near it */

enum { F_ZOMBIE, F_SKELETON, F_SPIDER, F_SLIME, F_WITCH, F_MUMMY, F_FROST, F_GLOOMWING, F_WRAITH, F_PUFFCAP,
       F_CAVE_SPIDER, F_SEA_ZOMBIE, F_KNIGHT, F_MAGMA, F_STONEGRIM,
       F_CINDER, F_DRIFTER, F_TUSKER, F_RAIDER,
       F_DRAGON, F_CRYSTAL,      /* never among these: dragon.c's, here for their names and looks */
       F_KINDS };

/* what one is about: wandering, after you, drawing back for a blow (WIND), in it, getting
 * its breath back */
enum { M_ROAM, M_HUNT, M_WIND, M_ACT, M_REST };

typedef struct {
    fix x, y, z;                 /* feet, the middle of the body */
    fix vx, vy, vz;              /* flying, leaping or knocked back: blocks a second */
    int yaw, want, head;         /* as an animal's */
    uint8_t kind, alive, small;  /* small: half of a slime */
    uint8_t mood, air, seen, bitten, side;
    uint8_t cross;               /* a tusker: struck, or a friend of one who was; a stonegrim: woken by the horns */
    int hp;
    int ms;                      /* left of the mood (or until the next shot) */
    int lost_ms, look_ms;        /* since it saw you; until it looks again */
    int walk_ms, dodge_ms;       /* as an animal's */
    int hit_ms, dying_ms;        /* the red flash; it shrinks away */
    int age_ms, blink_ms;        /* a second's count; until a wraith may vanish again */
    fix speed, rise, gait;
    int stride, beat;            /* legs; wings, or how it floats */
    int arm;                     /* raised: angle steps */
    fix puff;                    /* the puffcap: how swollen, 0 .. 1 */
    int call_ms;                 /* the tusker: until it takes gold again */
    int slow_ms, weak_ms, sick_ms, sick_rest;       /* a potion at work on it (2.8): slower, weak blows, poison */
    uint8_t slow, sick;          /* how strong: 1, 2 */
} Foe;

typedef struct {
    fix x, y, z, vx, vy, vz;
    int ms;                      /* left to fly; 0: none */
    uint8_t kind;                /* whose it is */
} Shot;

/* Whom they are after: you. */
typedef struct {
    fix x, y, z, eye;            /* feet; the eyes this much higher */
    int yaw, in_water;
    int prey;                    /* 0: nobody to hunt (creative, peaceful): they all go */
    int night;
    int quiet;                   /* you sneak or stand still: what a horn woke doesn't hear you */
    int unseen;                  /* 0; or a potion hides you: 1 + the pieces of armour that don't */
} Prey;

/* What they did to you in the last foes_update. */
typedef struct { int points; fix vx, vy, vz; int chill_ms; uint8_t by, who; } Blow;       /* who: 1 + the one that struck you itself; 0: a shot */

typedef struct {
    Foe f[FOES_MAX];
    Shot s[SHOTS_MAX];
    Blow blow;
    int blast, blast_x, blast_y, blast_z;    /* one burst there this step: it breaks blocks (2: only a few) */
    int spawn_ms;
    uint32_t rng;
    int slain;                   /* for the log */
} Foes;

void foes_reset(Foes *z, uint32_t seed);
void foes_update(Foes *z, const World *w, const Prey *you, Chips *chips, int dt_ms);
/* Put one down (tests, pictures, the small slimes); its index, -1 if there is no room. */
int foes_put(Foes *z, int kind, fix x, fix y, fix zz, int yaw);
int foes_count(const Foes *z);
/* One of a kind on the ground within r of (x, y, z), 2 or more off (out of a cage, called by a horn); -1: no place. */
int foes_near(Foes *z, const World *w, int kind, int x, int y, int zz, int r, Chips *chips);
/* That stonegrim is a woken one: blind, it goes by what it hears, through any wall; three times as hard. */
void foes_wake(Foes *z, int i);
/* A rune of force: thrown back so much more, after foes_strike. */
/* A burst throws one so fast. */
void foes_throw(Foes *z, int i, fix vx, fix vy, fix vz);
void foes_shove(Foes *z, int i, int level);
/* A shield stopped its blow, you at (px, pz): it staggers back. */
void foes_stopped(Foes *z, int i, fix px, fix pz);
/* A potion (brew.h, FX_*) has caught it: slowness, weakness and poison do something to it. */
void foes_ail(Foes *z, int i, int fx, int level, int32_t ms);
/* Dead already: poison does nothing to it, healing hurts it and harming heals it. */
int foe_undead(int kind);
/* Does one stand (or fly) in block (x, y, z)? Nothing can be placed there. */
int foes_in(const Foes *z, int x, int y, int zz);
/* The one a ray from the eye meets first within max_dist (as animals_pick), -1 none. */
int foes_pick(const Foes *z, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist, fix *dist);
/* Strike it from (px, pz). 1 if that was the end of it; then *item and *n are what it leaves
 * (n 0: nothing). */
int foes_strike(Foes *z, int i, int points, fix px, fix pz, Chips *chips, int *item, int *n);
/* Gold for a tusker: 1 if it takes it, then *item and *n are what it gives (it wants a moment
 * between two: 0). */
int foes_barter(Foes *z, int i, int *item, int *n);
const char *foe_name(int kind);
int foe_health(const Foe *f);    /* what it has when whole */
/* Their boxes and those of what they throw; the first one's group is `group`. */
int foes_boxes(const Foes *z, int group, RBox *out, int max);
#define FOES_BOXES (FOES_MAX * FOE_BOXES + SHOTS_MAX)

#endif
