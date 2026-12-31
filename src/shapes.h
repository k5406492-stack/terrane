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

/* A block's number: the cubes from 0 (a byte: the array the rays walk through), the shapes from 256. */
typedef uint16_t Block;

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

/* Saves keep a byte and one of its 256s (save.h). These stand below the others, where the cubes
 * once left numbers free. */
enum {
    S_FIRST = 256,
    S_LOW = S_FIRST + 119,
    S_PANE = S_LOW,                        /* a thin window: runs on to what is beside it */
    S_LAYER,                               /* a thin layer of snow */
    S_WILD,                                /* + WILD_*: more small plants */
    S_LOW_END = S_WILD + 5
};
enum { DRIP_TIP, DRIP_BODY, DRIP_DOWN_TIP, DRIP_DOWN_BODY };      /* standing, hanging */
enum { WILD_FERN, WILD_BLUE, WILD_WHITE, WILD_TALL, WILD_TALL_TOP, WILDS };      /* tall grass is two cells high */
enum {
    B_SHAPED = S_FIRST + 128,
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
    /* 2.5: under the ground */
    S_DRIP = S_PORTAL + 2,                 /* pointed dripstone: DRIP_* */
    S_VINE = S_DRIP + 4,                   /* hanging from a ceiling; + 1: with glowing berries */
    S_CARPET = S_VINE + 2,                 /* of moss */
    S_CLUSTER,                             /* crystals, on the floor; + 1 + side: on that wall; + 5: under a ceiling */
    S_LICHEN = S_CLUSTER + 6,              /* the same */
    S_WEB = S_LICHEN + 6,
    S_RAIL,                                /* along x, + 1: along z */
    S_BROADLEAF = S_RAIL + 2,
    S_ROOTS,                               /* under a ceiling */
    S_LAND_END,
    /* 2.6: what comes of the land, but is never made with it */
    S_FLOW = S_LAND_END,                   /* running water, + FLOWS * the liquid (LIQUID_* - 1) + its height - 1 (8: it falls) */
    S_RAIL_BEND = S_FLOW + 3 * 8,          /* + 0 .. 3: from west or east (bit 0) to north or south (bit 1) */
    S_RAIL_UP = S_RAIL_BEND + 4,           /* + the side it climbs to */
    S_POWER_RAIL = S_RAIL_UP + 4,          /* as S_RAIL (2) and S_RAIL_UP (4); + 6: with a spark */
    /* 2.7: the way to the World's End. A frame and one with an eye in it are made with the land: they
     * have bytes of their own below the others' (RAW_FRAME). */
    S_FRAME = S_POWER_RAIL + 12,           /* + 1: with an eye */
    S_GATE = S_FRAME + 2,                  /* the open gate: a sheet of night, flat over its cell */
    S_EGG,
    /* 2.8. Fortresses have a bed of the wart: it has bytes of its own too (RAW_WART). */
    S_WART,                                /* + stage */
    S_BREWER = S_WART + 3,                 /* a brewing stand, + a bit for each bottle standing in it */
    S_END = S_BREWER + 8
};
#define FLOWS 8
#define WART_STAGES 3
enum { LIQUID_NONE, LIQUID_WATER, LIQUID_GLOW, LIQUID_LAVA };
_Static_assert((int)S_LOW_END <= (int)B_SHAPED && WILDS == 5, "more shapes than numbers");

/* While a chunk is made its shapes stand in the block array too, each as a byte over the cubes'
 * (world_apply_edits takes them out). The wiring, never part of the land, has none. */
#define RAW_SHAPES 160
#define RAW_FRAME (RAW_SHAPES - 2)
#define RAW_WART (RAW_FRAME - WART_STAGES)
static inline uint8_t raw_of(Block b)
{
    return (uint8_t)(b >= S_WART ? b - S_WART + RAW_WART : b >= S_FRAME ? b - S_FRAME + RAW_FRAME : b < S_FIRST ? b : b < S_WIRE ? b - S_LOW + RAW_SHAPES : b - S_PLANT + (S_WIRE - S_LOW) + RAW_SHAPES);
}
static inline Block raw_block(uint8_t r)
{
    return (Block)(r < RAW_WART ? r : r < RAW_FRAME ? r - RAW_WART + S_WART : r < RAW_SHAPES ? r - RAW_FRAME + S_FRAME : r - RAW_SHAPES < S_WIRE - S_LOW ? r - RAW_SHAPES + S_LOW : r - RAW_SHAPES - (S_WIRE - S_LOW) + S_PLANT);
}
_Static_assert(S_LAND_END - S_PLANT + (S_WIRE - S_LOW) + RAW_SHAPES <= 256, "more shapes in the land than bytes for them");

extern const uint8_t BLOCK_SHAPED[S_END];
static inline int block_shaped(Block b) { return BLOCK_SHAPED[b]; }
/* of those, the ones that are blocks of their own (with a place in BLOCK_TEX and the like) */
static inline int shape_block(Block b) { return b < S_LOW && BLOCK_SHAPED[b]; }
static inline int shape_only(Block b) { return b >= S_LOW; }
#define IN_RANGE(b, first, n) ((unsigned)((b) - (first)) < (unsigned)(n))
static inline int shape_torch(Block b) { return IN_RANGE(b, S_TORCH, 5); }
static inline int shape_ladder(Block b) { return IN_RANGE(b, S_LADDER, 4); }
static inline int shape_door(Block b) { return IN_RANGE(b, S_DOOR, 8); }
static inline int shape_bed(Block b) { return IN_RANGE(b, S_BED, 8); }
static inline int shape_slab(Block b) { return IN_RANGE(b, S_SLAB, 2 * MATS); }
static inline int shape_stairs(Block b) { return IN_RANGE(b, S_STAIRS, 4 * MATS); }
static inline int shape_wheat(Block b) { return IN_RANGE(b, S_WHEAT, WHEAT_STAGES); }
static inline int shape_sapling(Block b) { return IN_RANGE(b, S_SAPLING, SAPLINGS); }
static inline int shape_wire(Block b) { return IN_RANGE(b, S_WIRE, 2); }
static inline int shape_lever(Block b) { return IN_RANGE(b, S_LEVER, 10); }
static inline int shape_button(Block b) { return IN_RANGE(b, S_BUTTON, 8); }
static inline int shape_plate(Block b) { return IN_RANGE(b, S_PLATE, 2); }
static inline int shape_spark_torch(Block b) { return IN_RANGE(b, S_SPARK_TORCH, 10); }
static inline int shape_repeater(Block b) { return IN_RANGE(b, S_REPEATER, 8); }
static inline int shape_piston(Block b) { return IN_RANGE(b, S_PISTON, 20); }
static inline int shape_head(Block b) { return IN_RANGE(b, S_HEAD, 5); }
static inline int shape_plant(Block b) { return IN_RANGE(b, S_PLANT, PLANTS); }
static inline int shape_wild(Block b) { return IN_RANGE(b, S_WILD, WILDS); }
static inline int shape_portal(Block b) { return IN_RANGE(b, S_PORTAL, 2); }
static inline int shape_drip(Block b) { return IN_RANGE(b, S_DRIP, 4); }
static inline int shape_vine(Block b) { return IN_RANGE(b, S_VINE, 2); }
static inline int shape_cluster(Block b) { return IN_RANGE(b, S_CLUSTER, 6); }
static inline int shape_lichen(Block b) { return IN_RANGE(b, S_LICHEN, 6); }
static inline int shape_flow(Block b) { return IN_RANGE(b, S_FLOW, 3 * FLOWS); }
static inline int shape_power_rail(Block b) { return IN_RANGE(b, S_POWER_RAIL, 12); }
static inline int shape_rail(Block b) { return IN_RANGE(b, S_RAIL, 2) || IN_RANGE(b, S_RAIL_BEND, S_FRAME - S_RAIL_BEND); }
static inline int shape_frame(Block b) { return IN_RANGE(b, S_FRAME, 2); }
static inline int shape_wart(Block b) { return IN_RANGE(b, S_WART, WART_STAGES); }
static inline int shape_brewer(Block b) { return IN_RANGE(b, S_BREWER, 8); }
/* one that hangs on a side, a floor or a ceiling: 0 the floor, 1 + side, 5 the ceiling (-1: another) */
static inline int shape_stuck(Block b) { return shape_cluster(b) ? b - S_CLUSTER : shape_lichen(b) ? b - S_LICHEN : -1; }
/* wiring but for the wire and pistons */
static inline int shape_spark(Block b) { return IN_RANGE(b, S_LEVER, S_PISTON - S_LEVER); }
/* a piston's or head's way, whether it is out, whether it is sticky */
static inline int piston_way(Block b) { return b >= S_HEAD ? b - S_HEAD : (b - S_PISTON) % 5; }
static inline int piston_out(Block b) { return (b - S_PISTON) / 5 & 1; }
static inline int piston_sticky(Block b) { return b - S_PISTON >= 10; }
/* Things that need something under them, and go when it goes (or, a ladder or torch on a wall,
 * when the wall goes). */
static inline int shape_solid(Block b)       /* you bump into it (creatures: the whole cell) */
{
    return BLOCK_SHAPED[b] == 2;
}

/* A door swung open (or shut): along the next side of its cell. */
static inline Block door_swung(Block b)
{
    return (Block)(S_DOOR + ((b - S_DOOR) & 4) + (((b - S_DOOR) & 3) ^ 2));
}

/* The two sides a rail leads to, and which of them lies a block higher (-1 none). */
typedef struct { int8_t end[2], up; } RailWay;
RailWay rail_way(Block b);

const char *shape_name(Block b);

/* The block (a cube) whose look, sound and hardness it has for breaking and for chips. */
Block shape_like(Block b);

/* A part of a shape in sixteenths of its cell. Boxes show the sides that face you; a flat one
 * (PART_X, PART_Z: upright, across x or z at lo[0] or lo[2]; PART_D1, PART_D2: upright from
 * corner to corner; PART_UP: sloping, up to side `turn`) shows from both sides. A texel lies where it would on a whole block, moved
 * by shift. */
enum { PART_BOX, PART_X, PART_Z, PART_D1, PART_D2, PART_UP };
typedef struct {
    uint8_t kind;
    int8_t lo[3], hi[3];
    uint8_t tex[3];              /* top, sides, bottom: a TEX_*, or SPRITE + a SPR_* (sprites.h) */
    int8_t shift[3];
    uint8_t turn;                /* its top's picture turned: the side its upper edge lies at */
    uint8_t hide;                /* sides never drawn: 1 << 2 * axis, << 1 for the higher one */
} ShapePart;
#define SPRITE 180
#define SHAPE_PARTS 9

/* How b at some place looks. joins: for a fence, bit 1 << side for each it runs on to; the same
 * for a pane and, with 16 below and 32 above, for glass; for a chest the side it looks to; for a
 * lantern whether it hangs (world_joins). */
int shape_parts(Block b, int joins, ShapePart *out);

/* The boxes you bump into, in sixteenths (a fence's are 24 high). For aiming at it, whole:
 * one box round all of it. */
typedef struct { int8_t lo[3], hi[3]; } ShapeBox;
int shape_bumps(Block b, int joins, ShapeBox *out);       /* at most 5 */
void shape_bounds(Block b, int joins, ShapeBox *out);
