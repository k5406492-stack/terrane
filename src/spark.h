/* The wiring (2.0): levers, buttons, plates and spark torches give a spark; spark dust carries it
 * 15 blocks, up and down a step; repeaters pass it on afresh, one way; and lamps, doors, pistons
 * and powder kegs do something with it. It works the way the genre's wiring does, ten steps a
 * second: a torch on a block that gets a spark goes out (which makes every kind of switch), and a
 * repeater or a torch answers one step later. Nothing is looked at while nothing changes.
 *
 * An observer gives a spark for a moment when the block it looks at becomes another. A comparator hands
 * on how strong a spark is (15 down to 1 along a wire), or how full the chest behind it is, unless one
 * from its side is stronger; or takes that one away from it. A dispenser or a dropper with a new spark is
 * the game's to see to (machines.h), and so are the hoppers, which are only looked up here.
 *
 * Only what stands in the world says how things are, so nothing has to be saved. (How strong a
 * comparator's spark is, is worked out anew.) Platform-free. */
#ifndef TERRANE_SPARK_H
#define TERRANE_SPARK_H

#include <stdint.h>
#include "world.h"

#define SPARK_STEP_MS 100
#define SPARK_REACH 15           /* blocks a wire carries it */
#define SPARK_PARTS 512          /* wires, switches .. near you that work; more stand still */
#define SPARK_NEAR 4             /* chunks each way */
#define SPARK_PUSHES 12          /* blocks a piston can push */
#define BUTTON_MS 1000
#define SPARK_WATCH 96           /* observers and comparators near you that work */
#define SPARK_HOPPERS 64
#define OBSERVER_MS 200

typedef struct { int32_t x, y, z; } SparkCell;

/* What a step did, for the game to see to. */
#define SPARK_OUT 32
typedef struct {
    SparkCell lit[8];                       /* kegs with a spark: they go off */
    SparkCell moved[SPARK_OUT];             /* cells pistons emptied or filled */
    struct { SparkCell at; Block block; } broke[SPARK_OUT];   /* flowers, wires .. in a piston's way */
    struct { SparkCell from; uint8_t way, n; } push[4];         /* n cells from there moved that way */
    struct { SparkCell at; Block block; } fire[16];          /* dispensers and droppers with a new spark */
    int n_lit, n_moved, n_broke, n_push, n_fire;
} SparkOut;

typedef struct {
    int ms, dirty;
    SparkCell poke[16];                     /* where you changed something */
    int pokes;
    struct { SparkCell at; int ms; } held[16];      /* buttons and plates that are down */
    int n_held;
    struct { SparkCell at; uint8_t on; } door[24];  /* doors: do they have a spark? */
    int n_door, next_door;
    /* what is looked at every step: an observer, with the block it saw last, or a comparator, with how full
     * the thing behind it was (-1: it holds nothing) and how strong a spark it gives */
    struct { SparkCell at; int32_t seen; int16_t ms; uint8_t out; } watch[SPARK_WATCH];
    SparkCell hopper[SPARK_HOPPERS];
    int n_watch, n_hopper, look_ms, fresh;
    int (*full)(void *of, int x, int y, int z);     /* how full what stands there is, 0 .. 15, -1: it holds nothing */
    void *of;
    SparkOut out;
} Spark;

void spark_reset(Spark *s);
/* Something was put, taken or switched at (x, y, z). */
void spark_poke(Spark *s, int x, int y, int z);
/* The step sensor at (x, y, z) hears something: it gives a spark on every side for a second. 1: it was quiet before. */
int spark_feel(Spark *s, World *w, int x, int y, int z);
/* On by dt_ms; feet: the cells somebody stands in. Returns how many blocks changed; s->out says
 * what else. */
int spark_update(Spark *s, World *w, const SparkCell *feet, int n_feet, int px, int pz, int dt_ms);
/* Does the thing at (x, y, z) get a spark? */
int spark_at(const World *w, int x, int y, int z);

#endif
