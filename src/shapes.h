/* Blocks that aren't whole cubes: torches, ladders, doors, beds, fences, slabs, stairs, young
 * wheat and saplings. In the world each is a number from B_SHAPED up, one for every way it can
 * stand. They are kept out of the block array the rays walk through (world.h: ShapeSlot), so a
 * land without them is drawn as fast as ever; those near you are drawn over it afterwards
 * (render.c, draw_shapes), exactly behind and before what they should be.
 *
 * What you carry is an item with a number of its own (items.h: I_TORCH ..).
 *
 * Some blocks from the first list (world.h) have a shape too: reeds, bushes, ripe wheat, glass,
 * chests, lanterns, bells and rune tables. They keep their numbers (so saves, items and tables
 * stay as they are), but are kept and drawn as shapes: block_shaped says which. */
#pragma once
#include <stdint.h>
#include "fixed.h"

/* the sides of a cell, and the way a thing faces */
enum { SIDE_W, SIDE_E, SIDE_N, SIDE_S };             /* -x, +x, -z, +z */
extern const int8_t SIDE_STEP[4][2];                 /* {dx, dz} */
static inline int side_across(int s) { return s ^ 1; }

enum { MAT_PLANKS, MAT_COBBLE, MAT_BRICKS, MATS };   /* what slabs and stairs are of */
enum { SAP_BROAD, SAP_PINE, SAP_PALE, SAP_SAVANNA, SAP_RAIN, SAP_BLOSSOM, SAP_DARK, SAPLINGS };
/* small plants (2.0) */
enum { PLANT_RED, PLANT_YELLOW, PLANT_TUFT, PLANT_TOAD_BROWN, PLANT_TOAD_RED, PLANT_DEAD, PLANTS };
#define DIR_UP 4                                     /* a piston's fifth way, after the sides */
#define WHEAT_STAGES 3                               /* then it is a B_WHEAT, ripe */

/* these stand below the others, in the numbers the cubes leave free */
enum {
    S_LOW = 119,
    S_PANE = S_LOW,                        /* a thin window: runs on to what is beside it */
    S_LAYER,                               /* a thin layer of snow */
    S_WILD,                                /* + WILD_*: more small plants */
    S_LOW_END = S_WILD + 5
};
enum { WILD_FERN, WILD_BLUE, WILD_WHITE, WILD_TALL, WILD_TALL_TOP, WILDS };      /* tall grass is two cells high */
enum {
    B_SHAPED = 128,
    S_TORCH = B_SHAPED,                    /* standing; + 1 + side: on the wall at that side */
    S_LADDER = S_TORCH + 5,                /* + the side whose wall it hangs on */
    S_DOOR = S_LADDER + 4,                 /* + the side of the cell it stands along, + 4: its upper half */
    S_BED = S_DOOR + 8,                    /* + the way its head lies, + 4: the head's half */
    S_FENCE = S_BED + 8,
    S_SLAB = S_FENCE + 1,                  /* + material, + MATS: in the upper half */
    S_STAIRS = S_SLAB + 2 * MATS,          /* + 4 * material + the side that is high */
    S_WHEAT = S_STAIRS + 4 * MATS,         /* + stage */
    S_SAPLING = S_WHEAT + WHEAT_STAGES,    /* + kind */
    /* the wiring (spark.h) */
    S_WIRE = S_SAPLING + SAPLINGS,         /* + 1: it carries a spark */
    S_LEVER = S_WIRE + 2,                  /* on the floor, or + 1 + the side whose wall; + 5: on */
    S_BUTTON = S_LEVER + 10,               /* + the side whose wall; + 4: pressed */
    S_PLATE = S_BUTTON + 8,                /* + 1: trodden on */
    S_SPARK_TORCH = S_PLATE + 2,           /* as a lever stands; + 5: out */
    S_REPEATER = S_SPARK_TORCH + 10,       /* + the side it passes the spark on to; + 4: on */
    S_PISTON = S_REPEATER + 8,             /* + the way it pushes (a side or DIR_UP); + 5: out; + 10: sticky */
    S_HEAD = S_PISTON + 20,                /* its head, out in the next cell: + the way */
    S_PLANT = S_HEAD + 5,                  /* + PLANT_* */
    S_PORTAL = S_PLANT + PLANTS,           /* a curtain across x, + 1: across z */
    S_END = S_PORTAL + 2
};
_Static_assert(S_END <= 255 && (int)S_LOW_END <= (int)B_SHAPED && WILDS == 5, "more shapes than numbers");

extern const uint8_t BLOCK_SHAPED[256];
static inline int block_shaped(uint8_t b) { return BLOCK_SHAPED[b]; }
/* of those, the ones that are blocks of their own (with a place in BLOCK_TEX and the like) */
static inline int shape_block(uint8_t b) { return b < S_LOW && BLOCK_SHAPED[b]; }
static inline int shape_only(uint8_t b) { return b >= S_LOW; }
#define IN_RANGE(b, first, n) ((unsigned)((b) - (first)) < (unsigned)(n))
static inline int shape_torch(uint8_t b) { return IN_RANGE(b, S_TORCH, 5); }
static inline int shape_ladder(uint8_t b) { return IN_RANGE(b, S_LADDER, 4); }
static inline int shape_door(uint8_t b) { return IN_RANGE(b, S_DOOR, 8); }
static inline int shape_bed(uint8_t b) { return IN_RANGE(b, S_BED, 8); }
static inline int shape_slab(uint8_t b) { return IN_RANGE(b, S_SLAB, 2 * MATS); }
static inline int shape_stairs(uint8_t b) { return IN_RANGE(b, S_STAIRS, 4 * MATS); }
static inline int shape_wheat(uint8_t b) { return IN_RANGE(b, S_WHEAT, WHEAT_STAGES); }
static inline int shape_sapling(uint8_t b) { return IN_RANGE(b, S_SAPLING, SAPLINGS); }
static inline int shape_wire(uint8_t b) { return IN_RANGE(b, S_WIRE, 2); }
static inline int shape_lever(uint8_t b) { return IN_RANGE(b, S_LEVER, 10); }
static inline int shape_button(uint8_t b) { return IN_RANGE(b, S_BUTTON, 8); }
static inline int shape_plate(uint8_t b) { return IN_RANGE(b, S_PLATE, 2); }
static inline int shape_spark_torch(uint8_t b) { return IN_RANGE(b, S_SPARK_TORCH, 10); }
static inline int shape_repeater(uint8_t b) { return IN_RANGE(b, S_REPEATER, 8); }
static inline int shape_piston(uint8_t b) { return IN_RANGE(b, S_PISTON, 20); }
static inline int shape_head(uint8_t b) { return IN_RANGE(b, S_HEAD, 5); }
static inline int shape_plant(uint8_t b) { return IN_RANGE(b, S_PLANT, PLANTS); }
static inline int shape_wild(uint8_t b) { return IN_RANGE(b, S_WILD, WILDS); }
static inline int shape_portal(uint8_t b) { return IN_RANGE(b, S_PORTAL, 2); }
/* wiring but for the wire and pistons */
static inline int shape_spark(uint8_t b) { return IN_RANGE(b, S_LEVER, S_PISTON - S_LEVER); }
/* a piston's or head's way, whether it is out, whether it is sticky */
static inline int piston_way(uint8_t b) { return b >= S_HEAD ? b - S_HEAD : (b - S_PISTON) % 5; }
static inline int piston_out(uint8_t b) { return (b - S_PISTON) / 5 & 1; }
static inline int piston_sticky(uint8_t b) { return b - S_PISTON >= 10; }
/* Things that need something under them, and go when it goes (or, a ladder or torch on a wall,
 * when the wall goes). */
static inline int shape_solid(uint8_t b)       /* you bump into it (creatures: the whole cell) */
{
    return BLOCK_SHAPED[b] == 2;
}

/* A door swung open (or shut): along the next side of its cell. */
static inline uint8_t door_swung(uint8_t b)
{
    return (uint8_t)(S_DOOR + ((b - S_DOOR) & 4) + (((b - S_DOOR) & 3) ^ 2));
}

const char *shape_name(uint8_t b);

/* The block (a cube) whose look, sound and hardness it has for breaking and for chips. */
uint8_t shape_like(uint8_t b);

/* A part of a shape in sixteenths of its cell. Boxes show the sides that face you; a flat one
 * (PART_X, PART_Z: upright, across x or z at lo[0] or lo[2]; PART_D1, PART_D2: upright from
 * corner to corner) shows from both sides. A texel lies where it would on a whole block, moved
 * by shift. */
enum { PART_BOX, PART_X, PART_Z, PART_D1, PART_D2 };
typedef struct {
    uint8_t kind;
    int8_t lo[3], hi[3];
    uint8_t tex[3];              /* top, sides, bottom: a TEX_*, or SPRITE + a SPR_* (sprites.h) */
    int8_t shift[3];
    uint8_t turn;                /* its top's picture turned: the side its upper edge lies at */
    uint8_t hide;                /* sides never drawn: 1 << 2 * axis, << 1 for the higher one */
} ShapePart;
#define SPRITE 200
#define SHAPE_PARTS 9

/* How b at some place looks. joins: for a fence, bit 1 << side for each it runs on to; the same
 * for a pane and, with 16 below and 32 above, for glass; for a chest the side it looks to; for a
 * lantern whether it hangs (world_joins). */
int shape_parts(uint8_t b, int joins, ShapePart *out);

/* The boxes you bump into, in sixteenths (a fence's are 24 high). For aiming at it, whole:
 * one box round all of it. */
typedef struct { int8_t lo[3], hi[3]; } ShapeBox;
int shape_bumps(uint8_t b, int joins, ShapeBox *out);       /* at most 5 */
void shape_bounds(uint8_t b, int joins, ShapeBox *out);
