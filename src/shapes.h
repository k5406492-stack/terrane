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

/* what slabs and stairs are of; the first three are in the land */
enum { MAT_PLANKS, MAT_COBBLE, MAT_BRICKS, MATS_1,
       MAT_DARK = MATS_1, MAT_SAVANNA, MAT_PALE, MAT_RAIN, MAT_STONE, MAT_STONE_BRICKS, MAT_MOSSY, MAT_SANDSTONE, MAT_POLISHED,
       MAT_SLATE_BRICKS, MAT_SLATE_TILES, MAT_EMBER, MAT_QUARTZ, MAT_VIOLET, MATS };
#define MATS_2 (MATS - MATS_1)
/* and walls */
enum { WALL_COBBLE, WALL_MOSSY, WALL_BRICKS, WALL_STONE_BRICKS, WALL_SANDSTONE, WALL_SLATE, WALL_EMBER, WALLS };
enum { CROP_CARROT, CROP_POTATO, CROP_MELON, CROP_PUMPKIN, CROPS };
#define CROP_STAGES 4                                /* the last: ripe */
#define DIR_DOWN 5                                   /* (after DIR_UP) */
#define LEAF_KINDS 9
enum { CORAL_BLUE, CORAL_PINK, CORAL_PURPLE, CORAL_RED, CORAL_YELLOW, CORALS };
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
    S_SLAB = S_FENCE + 1,                  /* + material, + MATS_1: in the upper half */
    S_STAIRS = S_SLAB + 2 * MATS_1,        /* + 4 * material + the side that is high */
    S_WHEAT = S_STAIRS + 4 * MATS_1,         /* + stage */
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
    /* 3.0 (2026-12-30): none has a byte in the land (what of it the land has goes by gen_late, worldgen.c) */
    S_NEW = S_BREWER + 8,
    S_SLAB_2 = S_NEW,                      /* + material - MATS_1, + MATS_2: in the upper half */
    S_STAIRS_2 = S_SLAB_2 + 2 * MATS_2,    /* + 4 * (material - MATS_1) + the side that is high */
    S_STAIRS_DOWN = S_STAIRS_2 + 4 * MATS_2,      /* the same upside down, of all materials */
    S_TRAP = S_STAIRS_DOWN + 4 * MATS,     /* a trapdoor: + the side it hangs on, + 4: open, + 8: in the upper half */
    S_FGATE = S_TRAP + 16,                 /* a gate in a fence: + the way it opens, + 4: open */
    S_WALL = S_FGATE + 8,                  /* + WALL_* */
    S_SIGN = S_WALL + WALLS,               /* + the side its writing looks to; + 4: on the wall behind it */
    S_ANVIL = S_SIGN + 8,                  /* + how worn (3), + 3: along z */
    S_CROP = S_ANVIL + 6,                  /* + CROP_STAGES * CROP_* + stage */
    S_HOPPER = S_CROP + CROPS * CROP_STAGES,      /* + the way it pours: a side, 4: down */
    S_OBSERVER = S_HOPPER + 5,             /* + the way it looks (a side, DIR_UP, DIR_DOWN); + 6: it saw something */
    S_COMPARE = S_OBSERVER + 12,           /* + the side it gives to; + 4: takes the sides away; + 8: on */
    S_DISPENSER = S_COMPARE + 16,          /* + the way it looks (6); + 12: it has a spark */
    S_DROPPER = S_DISPENSER + 6,           /* the same */
    S_TWIN = S_DISPENSER + 24,               /* half a big chest: + the side its other half is at, + 4: it looks the other way */
    /* plants of the sea: the block array has the water they stand in, so that world_get finds water (world_thing: them) */
    S_SEA = S_TWIN + 8,
    S_SEAGRASS = S_SEA, S_SEA_TALL, S_SEA_TALL_TOP, S_KELP, S_KELP_TOP, S_CORAL,      /* + CORAL_* */
    S_SEA_END = S_CORAL + CORALS,
    /* leaves you put there yourself, which never fall: a number for the changes only (block_plain) */
    S_KEPT = S_SEA_END,
    S_SNOW = S_KEPT + LEAF_KINDS,          /* snow two layers high, and three (one: S_LAYER) */
    /* 3.0's five parts: to work at and to live with, and from two far places */
    S_HOME = S_SNOW + 2,
    S_COMPOSTER = S_HOME,                  /* + how full (0 .. 7), 8: ready */
    S_LECTERN = S_COMPOSTER + 9,           /* + the side its reader stands at */
    S_SMITHING = S_LECTERN + 4, S_MAPPING, S_FLETCHING, S_CUTTER,
    S_SMOKER,                              /* + 1: lit */
    S_POT = S_SMOKER + 2,                  /* a flower pot, + POT_*: what grows in it */
    S_HANG = S_POT + 17,                   /* an item frame, + the side whose wall */
    S_PAINT = S_HANG + 4,                  /* a cell of a painting: the same (which one: fixtures.h) */
    S_BANNER = S_PAINT + 4,                /* + the side it looks to; + 4: its upper half; + 8: on the wall behind it */
    S_STAND = S_BANNER + 16,               /* an armour stand, + 1: across z; + 2: its upper half */
    S_CAMPFIRE = S_STAND + 4,              /* + 1: out */
    S_BED_2 = S_CAMPFIRE + 2,              /* as S_BED, + 8 * the colour (BED_COLOURS: white, red, yellow, blue, black) */
    S_RUG = S_BED_2 + 8 * 5,               /* + WOOL_* */
    S_STALK = S_RUG + 6,                   /* the World's End: what grows there, and its flower */
    S_BLOOM,
    S_ROD,                                 /* a rod of light, + the way it points (a side, up, down) */
    S_BOX = S_ROD + 6,                     /* a lurker's box, + its colour (BOX_COLOURS: 0 violet) */
    S_SENSOR = S_BOX + 6,                  /* it hears steps; + 1: it just did */
    /* 3.1. From here on a number may need more than ten bits (save.h, version 15) */
    S_TROVE = S_SENSOR + 2,
    S_SKULL = S_TROVE,                     /* a dark skull: + the side it looks to; + 4: on the wall behind it */
    S_BEACON = S_SKULL + 8,
    S_LOOSE,                               /* sand with something in it, + how far it is brushed; + LOOSE_STEPS: gravel */
    S_VASE = S_LOOSE + 2 * 4,              /* a pot with pictures (fixtures.h), + the side its first one looks to */
    S_TRIAL = S_VASE + 4,                  /* a trial's cage: + 0 asleep, 1 at work, 2 at rest */
    S_VAULT = S_TRIAL + 3,                 /* + 0 shut, 1 open to you, 2 yours already */
    /* 3.2 */
    S_WILDS = S_VAULT + 3,
    S_GNARL = S_WILDS,                     /* a gnarl's heart in its tree: + 1 awake */
    S_HIVE = S_GNARL + 2,                  /* + the side its bees come out of + 4 * how full of honey (0 .. HONEY_FULL) + HIVES: a wild nest */
    S_CLUTCH = S_HIVE + 2 * 4 * 6,         /* shellbacks' eggs: + how many - 1 (4) + 4 * how cracked (3) */
    S_SPROUT = S_CLUTCH + 12,              /* what grows in the Ember: SPROUT_* */
    S_END = S_SPROUT + 5
};
#define HONEY_FULL 5
#define HIVES (4 * (HONEY_FULL + 1))
enum { SPROUT_BLUE_ROOTS, SPROUT_BLUE_FUNGUS, SPROUT_EMBER_ROOTS, SPROUT_EMBER_FUNGUS, SPROUT_LOW, SPROUTS };
#define LOOSE_STEPS 4
#define POTS 17
#define BED_COLOURS 5
#define FLOWS 8
#define WART_STAGES 3
enum { LIQUID_NONE, LIQUID_WATER, LIQUID_GLOW, LIQUID_LAVA };
_Static_assert((int)S_END <= 2048, "more shapes than anything keeps");
_Static_assert((int)S_LOW_END <= (int)B_SHAPED && WILDS == 5, "more shapes than numbers");

/* While a chunk is made its shapes stand in the block array too, each as a byte over the cubes'
 * (world_apply_edits takes them out). The wiring, never part of the land, has none. */
#define RAW_SHAPES 160
#define RAW_FRAME (RAW_SHAPES - 2)
#define RAW_WART (RAW_FRAME - WART_STAGES)
#define RAW_CROP (RAW_WART - 2)                /* a village field's ripe carrots and potatoes */
static inline int crop_kind(Block b) { return (b - S_CROP) / CROP_STAGES; }
static inline uint8_t raw_of(Block b)
{
    return (uint8_t)(b >= S_CROP ? RAW_CROP + crop_kind(b) : b >= S_WART ? b - S_WART + RAW_WART : b >= S_FRAME ? b - S_FRAME + RAW_FRAME : b < S_FIRST ? b : b < S_WIRE ? b - S_LOW + RAW_SHAPES : b - S_PLANT + (S_WIRE - S_LOW) + RAW_SHAPES);
}
static inline Block raw_block(uint8_t r)
{
    return (Block)(r < RAW_CROP ? r : r < RAW_WART ? S_CROP + CROP_STAGES * (r - RAW_CROP) + CROP_STAGES - 1 : r < RAW_FRAME ? r - RAW_WART + S_WART : r < RAW_SHAPES ? r - RAW_FRAME + S_FRAME : r - RAW_SHAPES < S_WIRE - S_LOW ? r - RAW_SHAPES + S_LOW : r - RAW_SHAPES - (S_WIRE - S_LOW) + S_PLANT);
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
static inline int shape_bed(Block b) { return IN_RANGE(b, S_BED, 8) || IN_RANGE(b, S_BED_2, 8 * BED_COLOURS); }
static inline int bed_bits(Block b) { return (b >= S_BED_2 ? b - S_BED_2 : b - S_BED) & 7; }      /* the way its head lies, + 4: that half */
static inline int shape_slab(Block b) { return IN_RANGE(b, S_SLAB, 2 * MATS_1) || IN_RANGE(b, S_SLAB_2, 2 * MATS_2); }
static inline int slab_mat(Block b) { return b < S_NEW ? (b - S_SLAB) % MATS_1 : MATS_1 + (b - S_SLAB_2) % MATS_2; }
static inline int slab_up(Block b) { return b < S_NEW ? b - S_SLAB >= MATS_1 : b - S_SLAB_2 >= MATS_2; }
static inline Block slab_of(int mat, int up) { return (Block)(mat < MATS_1 ? S_SLAB + mat + (up ? MATS_1 : 0) : S_SLAB_2 + mat - MATS_1 + (up ? MATS_2 : 0)); }
static inline int shape_stairs(Block b) { return IN_RANGE(b, S_STAIRS, 4 * MATS_1) || IN_RANGE(b, S_STAIRS_2, S_TRAP - S_STAIRS_2); }
static inline int stairs_down(Block b) { return b >= S_STAIRS_DOWN; }
static inline int stairs_mat(Block b) { return b < S_NEW ? (b - S_STAIRS) / 4 : stairs_down(b) ? (b - S_STAIRS_DOWN) / 4 : MATS_1 + (b - S_STAIRS_2) / 4; }
static inline int stairs_side(Block b) { return (b < S_NEW ? b - S_STAIRS : stairs_down(b) ? b - S_STAIRS_DOWN : b - S_STAIRS_2) & 3; }
static inline Block stairs_of(int mat, int side, int down)
{
    return (Block)(side + 4 * mat + (down ? S_STAIRS_DOWN : mat < MATS_1 ? S_STAIRS : S_STAIRS_2 - 4 * MATS_1));
}
static inline int shape_trap(Block b) { return IN_RANGE(b, S_TRAP, 16); }
static inline int shape_fgate(Block b) { return IN_RANGE(b, S_FGATE, 8); }
static inline int shape_wall(Block b) { return IN_RANGE(b, S_WALL, WALLS); }
static inline int shape_sign(Block b) { return IN_RANGE(b, S_SIGN, 8); }
static inline int shape_anvil(Block b) { return IN_RANGE(b, S_ANVIL, 6); }
static inline int shape_crop(Block b) { return IN_RANGE(b, S_CROP, CROPS * CROP_STAGES); }
static inline int crop_stage(Block b) { return (b - S_CROP) % CROP_STAGES; }
static inline int shape_hopper(Block b) { return IN_RANGE(b, S_HOPPER, 5); }
static inline int shape_observer(Block b) { return IN_RANGE(b, S_OBSERVER, 12); }
static inline int shape_compare(Block b) { return IN_RANGE(b, S_COMPARE, 16); }
static inline int shape_dispenser(Block b) { return IN_RANGE(b, S_DISPENSER, 24); }       /* or a dropper */
static inline int shape_dropper(Block b) { return shape_dispenser(b) && (b - S_DISPENSER) % 12 >= 6; }
static inline int shape_twin(Block b) { return IN_RANGE(b, S_TWIN, 8); }
static inline int twin_looks(Block b) { return ((b - S_TWIN) & 2 ? SIDE_W : SIDE_N) + (b - S_TWIN) / 4; }      /* the side it opens to */
/* what reaches half way up the cell over it, so that nobody jumps it: fences, walls, shut gates */
static inline int shape_tall(Block b) { return b == S_FENCE || (IN_RANGE(b, S_FGATE, S_SIGN - S_FGATE) && !(shape_fgate(b) && (b - S_FGATE) & 4)); }
#define SNOW_LAYERS 3
static inline int shape_snow(Block b) { return b == S_LAYER || IN_RANGE(b, S_SNOW, SNOW_LAYERS - 1); }
static inline int snow_high(Block b) { return b == S_LAYER ? 1 : b - S_SNOW + 2; }       /* layers */
static inline Block snow_of(int layers) { return (Block)(layers < 2 ? S_LAYER : S_SNOW + layers - 2); }
static inline int shape_home(Block b) { return IN_RANGE(b, S_HOME, S_END - S_HOME); }      /* (the later ones too: home.c hands them on) */
static inline int shape_composter(Block b) { return IN_RANGE(b, S_COMPOSTER, 9); }
static inline int shape_lectern(Block b) { return IN_RANGE(b, S_LECTERN, 4); }
static inline int shape_smoker(Block b) { return IN_RANGE(b, S_SMOKER, 2); }
static inline int shape_pot(Block b) { return IN_RANGE(b, S_POT, POTS); }
static inline int shape_hang(Block b) { return IN_RANGE(b, S_HANG, 4); }
static inline int shape_paint(Block b) { return IN_RANGE(b, S_PAINT, 4); }
static inline int shape_banner(Block b) { return IN_RANGE(b, S_BANNER, 16); }
static inline int shape_stand(Block b) { return IN_RANGE(b, S_STAND, 4); }
static inline int shape_campfire(Block b) { return IN_RANGE(b, S_CAMPFIRE, 2); }
static inline int shape_rug(Block b) { return IN_RANGE(b, S_RUG, 6); }
static inline int shape_rod(Block b) { return IN_RANGE(b, S_ROD, 6); }
static inline int shape_box(Block b) { return IN_RANGE(b, S_BOX, 6); }
static inline int shape_sensor(Block b) { return IN_RANGE(b, S_SENSOR, 2); }
/* 3.1 */
static inline int shape_trove(Block b) { return IN_RANGE(b, S_TROVE, S_WILDS - S_TROVE); }
static inline int shape_skull(Block b) { return IN_RANGE(b, S_SKULL, 8); }
static inline int shape_loose(Block b) { return IN_RANGE(b, S_LOOSE, 2 * LOOSE_STEPS); }
static inline int shape_vase(Block b) { return IN_RANGE(b, S_VASE, 4); }
static inline int shape_trial(Block b) { return IN_RANGE(b, S_TRIAL, 3); }
static inline int shape_vault(Block b) { return IN_RANGE(b, S_VAULT, 3); }
/* what bees go to */
static inline int shape_flower(Block b) { return b == S_PLANT + PLANT_RED || b == S_PLANT + PLANT_YELLOW || b == S_WILD + WILD_BLUE || b == S_WILD + WILD_WHITE; }
/* 3.2 */
static inline int shape_wilds(Block b) { return IN_RANGE(b, S_WILDS, S_END - S_WILDS); }
static inline int shape_gnarl(Block b) { return IN_RANGE(b, S_GNARL, 2); }
static inline int shape_hive(Block b) { return IN_RANGE(b, S_HIVE, 2 * HIVES); }
static inline int hive_honey(Block b) { return (b - S_HIVE) % HIVES / 4; }
static inline int hive_wild(Block b) { return b >= S_HIVE + HIVES; }
static inline int shape_clutch(Block b) { return IN_RANGE(b, S_CLUTCH, 12); }
static inline int shape_sprout(Block b) { return IN_RANGE(b, S_SPROUT, SPROUTS); }
/* how it looks is kept beside the world (fixtures.h): world_joins asks there */
static inline int shape_fixture(Block b) { return IN_RANGE(b, S_HANG, S_BED_2 - S_HANG) || shape_vase(b); }
/* what grows in a pot of that number (0: nothing), and the number for it (0: that doesn't) */
Block pot_plant(int pot);
int pot_of(Block plant);
/* paintings: how many, how big one is, and its first piece's number; a piece is one of those from left to right, top to bottom */
#define PAINTINGS 7
#define PAINT_PIECES 16
extern const struct Painting { uint8_t w, h, first; } PAINTING[PAINTINGS];
/* The looks of fixtures, packed into what world_joins gives: a frame: the thing in it | its quarter turns << 10; a painting: its
 * piece; a banner: colour | pattern << 3 | the pattern's colour << 6; an armour stand: 4 bits a piece, head first (0 none, 1 + what
 * it is of); a campfire: 6 bits a thing over it (0 none, 1 + FIRE_FOODS' number). */
#define BANNER_PATTERNS 8
#define RAIDERS_BANNER (1 | 6 << 3)           /* (an item's wear) no dye makes this one: only the mansion has it */
#define FIRE_FOODS 14
extern const uint16_t FIRE_FOOD[FIRE_FOODS];
static inline int shape_sea(Block b) { return IN_RANGE(b, S_SEA, S_SEA_END - S_SEA); }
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

/* the leaves of the trees, for S_KEPT; which of them b is, or -1 */
extern const uint8_t LEAF_OF[LEAF_KINDS];
int leaf_kind(Block b);
/* The block as it stands in the world (S_KEPT: the leaves they are). */
static inline Block block_plain(Block b) { return IN_RANGE(b, S_KEPT, LEAF_KINDS) ? LEAF_OF[b - S_KEPT] : b; }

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
    uint16_t tex[3];             /* top, sides, bottom: a TEX_*, or SPRITE + a SPR_* (sprites.h) */
    int8_t shift[3];
    uint8_t turn;                /* its top's picture turned: the side its upper edge lies at; its sides': 4 mirrored, + 8 a quarter turn (.. 24) */
    uint8_t hide;                /* sides never drawn: 1 << 2 * axis, << 1 for the higher one */
} ShapePart;
#define SPRITE 256
#define SPRITE_ITEM (SPRITE + 1024)        /* + an item: its picture */
#define SHAPE_PARTS 11

/* How b at some place looks. joins: for a fence, bit 1 << side for each it runs on to; the same
 * for a pane and, with 16 below and 32 above, for glass; for a chest the side it looks to; for stairs round a corner: 1 + side, only
 * that quarter is high, 5 + side: that one too; for a stem 1 + the side its fruit lies at; for a
 * lantern whether it hangs (world_joins). */
int shape_parts(Block b, int joins, ShapePart *out);

/* The textures (TEX_*, a bit each) a block or shaped block may show, however it is joined. */
#define TEX_WORDS 8
const uint32_t *block_tex_bits(Block b);

/* The boxes you bump into, in sixteenths (a fence's are 24 high). For aiming at it, whole:
 * one box round all of it. */
typedef struct { int8_t lo[3], hi[3]; } ShapeBox;
#define SHAPE_BUMPS 5
int shape_bumps(Block b, int joins, ShapeBox *out);       /* at most SHAPE_BUMPS */
void shape_bounds(Block b, int joins, ShapeBox *out);
