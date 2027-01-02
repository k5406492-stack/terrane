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
 *   with raids and patrols (raid.h), by day too:
 *     axe raider      runs at you with an axe
 *     spellcaster     jaws out of the ground, and imps: small flying helpers with a life of half a minute
 *     ram             a great beast that throws you
 *   in the hold of the Ember:
 *     brute           a tusker nothing calms
 *     boar beast      outside it: charges and tosses
 *   in the temples of the sea:
 *     sentinel        one eye, spines out and in; its beam takes two seconds to gather
 *   in the cities of the World's End:
 *     lurker          a box that never moves; opens and lets go a slow bolt that finds you and lifts you
 *   in the pale woods, by night (wilds.c calls it):
 *     gnarl           tall, of wood; stands still while you look at it, and is quick when you don't. No blow
 *                     hurts it while its heart beats in a tree near by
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

#define FOES_MAX 10              /* in all, with the small ones of a slime, a raid and its imps */
#define FOES_MOST 4              /* that many come in by themselves */
#define FOE_BOXES 16             /* boxes in the biggest */
#define SHOTS_MAX 8
#define JAWS_MAX 12
#define CATS_NEAR 4
#define CAT_FEARED FIX(6)        /* a puffcap or a gloomwing comes no nearer to a cat */
#define LAMP_NEAR 13             /* a lantern keeps them from coming in this near it */

enum { F_ZOMBIE, F_SKELETON, F_SPIDER, F_SLIME, F_WITCH, F_MUMMY, F_FROST, F_GLOOMWING, F_WRAITH, F_PUFFCAP,
       F_CAVE_SPIDER, F_SEA_ZOMBIE, F_KNIGHT, F_MAGMA, F_STONEGRIM,
       F_CINDER, F_DRIFTER, F_TUSKER, F_RAIDER,
       F_AXER, F_CALLER, F_IMP, F_RAM, F_BRUTE, F_BOAR, F_SENTINEL, F_ELDER, F_LURKER,      /* 3.0 */
       F_DRAGON, F_CRYSTAL,      /* never among these: dragon.c's, here for their names and looks */
       F_BLIGHT,                 /* (blight.c; not among these either) */
       F_GALE,                   /* 3.1: only in the trial chambers: leaps, throws wind, and arrows come back from it */
       F_GNARL,                  /* 3.2: a walking tree of the pale woods (wilds.c): it moves only while you don't look at it */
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
    uint8_t clad;                /* in iron: a third less of every blow */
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
    int call_ms;                 /* the tusker: until it takes gold again; a woken stonegrim: how long it hears you out of its reach */
    int slow_ms, weak_ms, sick_ms, sick_rest;       /* a potion at work on it (2.8): slower, weak blows, poison */
    uint8_t slow, sick;          /* how strong: 1, 2 */
    uint8_t charged;             /* a puffcap lightning came down by: it bursts twice as far */
    uint8_t band;                /* a raid's or a patrol's (raid.c): day and distance don't take it */
    uint8_t cries;               /* a woken stonegrim: what it winds up is its cry */
    uint8_t captain;             /* with the banner */
    uint8_t goes;                /* while it sees nobody it makes for (gx, gz) */
    fix gx, gz;
    int life_ms;                 /* an imp's; 0: no end to it */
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
    int hard;                    /* they are quicker, and some come in iron */
    int unseen;                  /* 0; or a potion hides you: 1 + the pieces of armour that don't */
} Prey;

/* What they did to you in the last foes_update. */
typedef struct { int points; fix vx, vy, vz; int chill_ms; uint8_t by, who; int lift_ms; int through; } Blow;     /* (through: walls, shield and armour don't stop it) */       /* who: 1 + the one that struck you itself; 0: a shot */

typedef struct {
    Foe f[FOES_MAX];
    Shot s[SHOTS_MAX];
    struct { fix x, y, z; int16_t ms; uint16_t yaw; } jaw[JAWS_MAX];      /* a spellcaster's: they shut at 0, and are gone at -JAW_MS */
    Blow blow;
    int warns;                               /* this step the stonegrim began to draw breath */
    fix ax, ay, az;                          /* what a sentinel's beam goes to: your breast */
    int calm;                                /* nobody comes in by himself: a raid is on */
    int blast, blast_x, blast_y, blast_z;    /* one burst there this step: it breaks blocks (2: only a few; 3: a charged one's) */
    int gust; fix gust_x, gust_y, gust_z;    /* a gale's ball of wind burst there this step */
    int full_moon;                           /* tonight: the marshes are full of slimes */
    struct { fix x, y, z; } cat[CATS_NEAR];  /* set by the game (pets.c): cats about, `cats` of them */
    int cats;
    int spawn_ms;
    uint32_t rng;
    int slain;                   /* for the log */
} Foes;

void foes_reset(Foes *z, uint32_t seed);
void foes_update(Foes *z, const World *w, const Prey *you, Chips *chips, int dt_ms);
/* Put one down (tests, pictures, the small slimes); its index, -1 if there is no room. */
/* Is the way from (x, y, z) to the eye at (ex, ey, ez) clear of blocks? */
int foes_sees(const World *w, fix x, fix y, fix z, fix ex, fix ey, fix ez);
int foes_put(Foes *z, int kind, fix x, fix y, fix zz, int yaw);
int foes_count(const Foes *z);
/* One of a kind on the ground within r of (x, y, z), 2 or more off (out of a cage, called by a horn); -1: no place. */
/* A tusker's gold taken or its chest opened before its eyes: those who see it are after you. */
void foes_anger(Foes *z, const World *w, const Prey *you);
int foes_near(Foes *z, const World *w, int kind, int x, int y, int zz, int r, Chips *chips);
/* That stonegrim is a woken one: blind, it goes by what it hears, through any wall; three times as hard. */
void foes_wake(Foes *z, int i);
/* It falls to dust (a gnarl whose heart is gone, or at daybreak). */
void foes_crumble(Foes *z, int i, Chips *chips);
/* Do you look at it, with nothing between? (A gnarl stands still then.) */
int foes_watched(const Foe *f, const World *w, const Prey *you);
/* A rune of force: thrown back so much more, after foes_strike. */
/* An arrow comes back from it, at (x, y, z): 1 if there was room for it. */
int foes_return(Foes *z, int i, fix x, fix y, fix zz);
/* A burst throws one so fast. */
void foes_throw(Foes *z, int i, fix vx, fix vy, fix vz);
void foes_shove(Foes *z, int i, int level);
/* Your hand goes out from the eye at (x, y, z) that way: a lurker's bolt in reach is struck out of the air (1). */
int foes_swat(Foes *z, fix x, fix y, fix zz, int yaw, int pitch, Chips *chips);
/* A shield stopped its blow, you at (px, pz): it staggers back. */
void foes_stopped(Foes *z, int i, fix px, fix pz);
/* A potion (brew.h, FX_*) has caught it: slowness, weakness and poison do something to it. */
void foes_ail(Foes *z, int i, int fx, int level, int32_t ms);
/* One of a band, on open ground at column (x, z), between y_lo and y_hi: its index, or -1. */
int foes_band(Foes *z, const World *w, int kind, int x, int zz, int y_hi, int y_lo, Chips *chips);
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
int foe_bite(const Foe *f);      /* how hard it strikes */
int foe_health(const Foe *f);    /* what it has when whole */
/* Their boxes and those of what they throw; the first one's group is `group`. */
int foes_boxes(const Foes *z, int group, RBox *out, int max);
#define JAW_MS 700
#define FOES_BOXES (FOES_MAX * FOE_BOXES + SHOTS_MAX + 2 * JAWS_MAX + FOES_MAX)

#endif
