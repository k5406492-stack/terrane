/* What you can carry (survival): blocks, and things that aren't blocks
 * (sticks, coal, ore pieces, picks). What a broken block gives, how long breaking takes
 * with what's in your hand, the bag of 36 slots and the recipes. Platform-free. */
#pragma once
#include <stdint.h>
#include "world.h"

typedef uint16_t Item;           /* an item's number */

/* Item numbers: 1 .. B_HELD-1 are the blocks themselves, the later blocks (from B_CUBES) are
 * I_CUBES + their place (ITEM_OF, item_cube); the rest start at ITEM_FIRST
 * (at 64 in saves before version 4: save.c). */
#define ITEM_FIRST 96
enum {
    I_STICK = ITEM_FIRST, I_COAL, I_AMBER, I_IRON, I_COPPER, I_CRYSTAL,
    I_WOOD_PICK, I_STONE_PICK, I_IRON_PICK,
    I_UMBRITE, I_UMBRITE_PICK,    /* part F: from the Netherglow */
    I_WOOD_AXE, I_STONE_AXE, I_IRON_AXE, I_UMBRITE_AXE,
    I_WOOD_SPADE, I_STONE_SPADE, I_IRON_SPADE, I_UMBRITE_SPADE,
    I_WOOD_SWORD, I_STONE_SWORD, I_IRON_SWORD, I_UMBRITE_SWORD,
    /* 2.0: what stands in the world as a shape (shapes.h) */
    I_TORCH, I_LADDER, I_BED, I_FENCE,
    I_SLAB, I_COBBLE_SLAB, I_BRICK_SLAB, I_STAIRS, I_COBBLE_STAIRS, I_BRICK_STAIRS,    /* MAT_* */
    I_SAPLING, I_PINE_SAPLING, I_PALE_SAPLING, I_SAVANNA_SAPLING, I_RAIN_SAPLING,      /* SAP_* */
    I_SEEDS,
    I_RAW_IRON, I_RAW_COPPER,                                    /* the ores give these */
    I_BEEF, I_COOKED_BEEF, I_PORK, I_COOKED_PORK, I_MUTTON, I_COOKED_MUTTON, I_CHICKEN, I_COOKED_CHICKEN,
    I_BREAD, I_BERRIES,
    I_LEATHER, I_FEATHER, I_STRING, I_SHEARS, I_BOW, I_ARROW,
    I_WOOD_HOE, I_STONE_HOE, I_IRON_HOE, I_UMBRITE_HOE,
    I_ARMOUR,                                                    /* 4 x leather, copper, iron, umbrite */
    I_HORN = I_ARMOUR + 16, I_CROWN,
    /* 2.0 */
    I_SPARK_DUST, I_LEVER, I_BUTTON, I_PLATE, I_SPARK_TORCH, I_REPEATER, I_PISTON, I_STICKY_PISTON,
    I_GOLD, I_RAW_GOLD, I_QUARTZ, I_BUCKET, I_WATER_BUCKET, I_LAVA_BUCKET, I_MILK_BUCKET, I_LIGHTER, I_POWDER, I_SLIMEBALL,
    I_BONES, I_EMBER_ROD,
    I_PLANT,                                                     /* PLANT_* */
    I_BLOSSOM_SAPLING = I_PLANT + PLANTS, I_DARK_SAPLING,
    I_STEW, I_APPLE, I_GOLD_APPLE, I_PIE, I_MELON_SLICE,
    I_CUBES,
    /* shapes that came later */
    I_MORE = I_CUBES + B_CUBES_2 - B_CUBES,
    I_BLUE_FLOWER = I_MORE, I_WHITE_FLOWER, I_PANE,
    /* 2.4: things again, for exploring */
    I_LATE,
    I_BOAT = I_LATE, I_MAP, I_COMPASS, I_ROD, I_FISH, I_COOKED_FISH, I_TREASURE_MAP,
    /* 2.5: from under the ground */
    I_DRIP, I_GLOW_BERRIES, I_MOSS_CARPET, I_SHARD, I_CLUSTER, I_WEB, I_RAIL, I_BROADLEAF, I_LICHEN, I_ROOTS,
    /* 2.6 */
    I_CART, I_POWER_RAIL,
    /* 2.7: to the World's End, and from there */
    I_PEARL, I_EYE, I_FRAME, I_WINGS, I_EGG,
    /* 2.8: brewing (brew.h) and fighting */
    I_BOTTLE, I_WART, I_EMBER_POWDER, I_TEAR, I_MAGMA_CREAM, I_SPIDER_EYE, I_FERMENTED, I_SUGAR, I_GLINT_MELON, I_GLOW_DUST,
    I_PUFFER, I_FOOT, I_MEMBRANE, I_BREWER, I_SHIELD, I_CROSSBOW, I_LOADED,       /* (the crossbow with an arrow in it) */
    I_POTION, I_SPLASH = I_POTION + 16,                                           /* + BREW_*; to drink, to throw */
    I_LATE_END = I_SPLASH + 16,
    /* 2.5: the later cubes, a way on, so that things to come needn't move them (saves keep numbers) */
    I_CUBES_2 = 320,
    I_CUBES_2_END = I_CUBES_2 + B_COUNT - B_CUBES_2,
    /* 3.0: to build with, to write on, to grow, for machines, out of the sea */
    I_NEW = 384,
    I_SLAB_2 = I_NEW,                                            /* MAT_* from MATS_1 */
    I_STAIRS_2 = I_SLAB_2 + MATS_2,
    I_TRAP = I_STAIRS_2 + MATS_2, I_FGATE,
    I_WALL,                                                      /* WALL_* */
    I_SIGN = I_WALL + WALLS,
    I_ANVIL,                                                     /* and two worn ones */
    I_BOOK = I_ANVIL + 3, I_RUNE_BOOK,
    I_CARROT, I_POTATO, I_BAKED_POTATO, I_MELON_SEEDS, I_PUMPKIN_SEEDS,
    I_HOPPER, I_OBSERVER, I_COMPARATOR, I_DISPENSER, I_DROPPER,
    I_SEAGRASS, I_KELP, I_DRIED_KELP, I_SALMON, I_COOKED_SALMON,
    I_CORAL,                                                     /* CORAL_* */
    I_SADDLE = I_CORAL + CORALS, I_BARDING,                      /* a horse's armour: iron, gold, umbrite */
    I_LEAD = I_BARDING + 3,
    I_CHARM = I_LEAD + 1,                                        /* a life charm: in your hand or at your side it saves you once */
    I_GOLD_HELM, I_EMBER_SCRAP, I_EMBERITE, I_PATTERN,           /* the metal above umbrite */
    I_FORGED,                                                    /* of it: pick, axe, spade, sword, hoe */
    I_CLAD = I_FORGED + 5,                                       /* helmet, coat, leggings, boots */
    I_TRIDENT = I_CLAD + 4, I_SEA_SHARD, I_SEA_CRYSTALS, I_SEA_MAP,                         /* out of the ocean temples */
    I_SCUTE, I_WOLF_COAT,                                        /* pets (pets.h) */
    I_COMPOSTER, I_LECTERN, I_SMITHING, I_MAPPING, I_FLETCHING, I_CUTTER, I_SMOKER,       /* what folk work at (S_HOME and on) */
    I_POT, I_HANG, I_PAINTING,
    I_BANNER,                                                    /* WOOL_*; wear: its pattern | the pattern's colour << 3 */
    I_STAND = I_BANNER + 6, I_CAMPFIRE,
    I_BED_2,                                                     /* white, red, yellow, blue, black */
    I_RUG = I_BED_2 + BED_COLOURS,                               /* WOOL_* */
    I_BLOOM = I_RUG + 6, I_VOID_FRUIT, I_POPPED, I_VOID_ROD, I_SHELL,
    I_BOX,                                                       /* + its colour; enchant: which box's things are in it (chests.h, BOX_Y) */
    I_SENSOR = I_BOX + 6, I_ECHO, I_LAST_COMPASS,
    /* 3.1 */
    I_TROVE,
    I_SKULL = I_TROVE, I_STAR, I_BEACON,
    I_BRUSH, I_VASE,                                             /* (a pot's pictures: its slot's enchant, 4 bits a side) */
    I_SHERD,                                                     /* SHERDS of them */
    I_KEY = I_SHERD + 8, I_GALE_ROD, I_CHARGE, I_CORE, I_MACE,   /* out of the trial chambers */
    I_MANSION_MAP,
    /* 3.2 */
    I_WILDS,
    I_HEART = I_WILDS, I_RESIN,                                  /* a gnarl's */
    I_COMB, I_HONEY, I_HIVE, I_NEST, I_CLUTCH,                   /* bees, shellbacks */
    I_ROCKET, I_SPYGLASS,
    I_EMBER_FUNGUS, I_BLUE_FUNGUS, I_FUNGUS_ROD,                 /* (a wader goes after the rod) */
    I_ROCKET_BOW,                                                /* (the crossbow with a rocket in it) */
    I_NEW_END,
    I_END = I_NEW_END
};
/* What is in a bottle. Whether it lasts longer or is stronger stands where another thing's rune does. */
enum { BREW_WATER, BREW_BITTER, BREW_HEALING, BREW_HARMING, BREW_REGEN, BREW_POISON, BREW_SWIFT, BREW_SLOW, BREW_STRENGTH, BREW_WEAK,
       BREW_FIRE, BREW_NIGHT, BREW_GILLS, BREW_LEAP, BREW_FEATHER, BREW_UNSEEN, BREWS };
enum { BREW_PLAIN, BREW_LONG, BREW_STRONG };
static inline int item_splash(int i) { return i >= I_SPLASH && i < I_SPLASH + BREWS; }
static inline int item_potion(int i) { return i >= I_POTION && i < I_SPLASH + BREWS; }       /* either */
static inline int item_brew(int i) { return (i - I_POTION) % BREWS; }
/* the things with a name and a picture of their own: I_STICK .., then I_LATE .., then I_NEW .. */
#define ICON_COUNT (I_CUBES - ITEM_FIRST + I_LATE_END - I_LATE + I_NEW_END - I_NEW)
#define ICON_LATE (I_CUBES - ITEM_FIRST)
#define ICON_NEW (ICON_LATE + I_LATE_END - I_LATE)
#define ICON_ITEM(n) ((n) < ICON_LATE ? ITEM_FIRST + (n) : (n) < ICON_NEW ? I_LATE + (n) - ICON_LATE : I_NEW + (n) - ICON_NEW)
#define ICON_OF(i) ((i) >= ITEM_FIRST && (i) < I_CUBES ? (i) - ITEM_FIRST : (i) >= I_LATE && (i) < I_LATE_END ? (i) - I_LATE + ICON_LATE \
                    : (i) >= I_NEW && (i) < I_NEW_END ? (i) - I_NEW + ICON_NEW : -1)
/* The item a block is held as, and the block an item is put down as (0: it is no cube). */
#define ITEM_OF(b) ((b) < B_CUBES ? (int)(b) : (b) < B_CUBES_2 ? I_CUBES + (int)(b) - B_CUBES : I_CUBES_2 + (int)(b) - B_CUBES_2)
static inline int item_cube(int i)
{
    return i < B_HELD ? i : i >= I_CUBES && i < I_MORE ? i - I_CUBES + B_CUBES : i >= I_CUBES_2 && i < I_CUBES_2_END ? i - I_CUBES_2 + B_CUBES_2 : 0;
}

#define STACK_MAX 64
#define HOTBAR_SLOTS 9
#define BAG_SLOTS 36          /* 0-8 the hotbar, 9-35 the backpack */
#define GRID_CELLS 9          /* the crafting grid, 3 x 3 */

/* wear: how much of its life a tool or armour has used; enchant: the runes on it (ENCHANT), two bits
 * each. Every way a slot moves must take them along: whole slots, or inv_put. */
typedef struct {
    Item item;
    uint16_t wear;
    uint32_t count : 8, enchant : 24;
} Slot;

/* What an umbrite thing becomes with emberite and a pattern (0: nothing); is it of emberite? */
int item_forged(int i);
#define SHERDS 8
/* its Slot.enchant is no rune: a potion's strength, the number of a lurker's box, the pictures of a pot */
static inline int item_tagged(int i) { return item_potion(i) || (i >= I_BOX && i < I_SENSOR) || i == I_VASE; }
static inline int item_emberite(int i) { return i == I_EMBER_SCRAP || i == I_EMBERITE || (i >= I_FORGED && i < I_CLAD + 4) || i == ITEM_OF(B_EMBERITE_ORE); }
static inline int item_is_block(int i) { return i > B_AIR && item_cube(i) != 0; }
/* Is this a real item: a block you can hold (not air, water or a door's top half) or one of I_STICK..? */
int item_valid(int i);
const char *item_name(int i);
/* How many fit in a slot: 1 for tools, STACK_MAX for the rest. */
int item_stack(int i);

/* What breaking `block` gives (0: nothing). (x, y, z) picks the odd stick from leaves. */
int item_drop(int block, int x, int y, int z);
/* And how many of it, at least and at most. */
int item_drop_most(int block, int *least);
/* The pick a block needs: 0 none (hand is fine), 1 wood, 2 stone, 3 iron, 4 umbrite (5 emberite: none
 * needs it, it is just the quickest). */
int block_needs(int block);
/* What kind of tool an item is, and its level in *level (1 wood .. 4 umbrite, 5 emberite; 0: none). */
enum { TOOL_NONE, TOOL_PICK, TOOL_AXE, TOOL_SPADE, TOOL_SWORD, TOOL_HOE };
int item_tool(int item, int *level);
/* How hard a blow with it is, in points of a creature's health (foes.h): 1 with bare hands. */
int item_blow(int item);
/* The tool that breaks `block` quicker (TOOL_NONE: none does). */
int block_tool(int block);
/* The pick level of what's held (0 for anything else). */
int item_pick(int item);
/* The shaped block an item is put down as (its first number: which way it stands comes on top),
 * 0: none. */
int item_shape(int item);
/* What is left in your hand or the grid when it is used up: the bucket of a full one (0: nothing). */
int item_leaves(int item);
/* What eating it gives, in points of 20 (0: it is no food). */
int item_food(int item);
/* How much a tool or armour lasts (blocks, blows, hits taken; 0: it doesn't wear). */
int item_life(int item);
/* Armour: 0 or the place it goes, 1 head .. 4 feet; its points (each takes off 4% of a blow). The
 * fifth place is the arm a shield goes on. */
enum { ARMOUR_SLOTS = 4, WORN_ARM = ARMOUR_SLOTS, WORN_SLOTS };
int item_worn(int item);
int item_armour(int item);
/* The furnace: what becomes of it (0: nothing), and how long it burns (ms, 0: it doesn't). */
int item_smelted(int item);
int item_burns(int item);

/* The runes a thing can have (runes.c): each kind at a level of 1 .. enchant_most. SILK and MENDING have
 * only one, and MENDING doesn't come from the table: from chests, the water, a librarian. Nor does SWIFT SNEAK
 * (E_HUSH): only from the buried city's chests. */
enum { E_NONE, E_SWIFT, E_LASTING, E_PLENTY, E_KEEN, E_WARDING, E_FORCE, E_SILK, E_MEND, E_SOFT, E_LOYAL, E_HUSH, ENCHANTS };
#define ENCHANT(kind, level) ((uint32_t)(level) << 2 * ((kind) - 1))
static inline int enchant_level(uint32_t e, int kind) { return (int)(e >> 2 * (kind - 1) & 3); }
int enchant_most(int kind);
int enchant_fits(int item, int kind);
int enchant_valid(int item, uint32_t e);              /* (a potion's BREW_LONG or BREW_STRONG too) */
int brew_can(int brew, int variant);                  /* is there such a potion? */
const char *enchant_name(uint32_t e);                 /* "Swift II": the first of them */
const char *enchant_tells(int kind);                  /* "digs quicker" */
/* One use of it: its wear goes up (sparing it, now and then, when LASTING: rnd). 1: it broke,
 * and the slot is empty. */
int slot_wear(Slot *s, int by, uint32_t rnd);

/* ms to break `block` with `held` in hand; -1 if it can't be broken with that. */
int break_ms(int block, int held);
/* the same with a SWIFT rune of that level */
int break_ms_rune(int block, int held, int swift);
/* Does breaking it with that in hand leave anything? (Stone and ore want a pick good enough.) */
int block_gives(int block, int held);
/* ms from one blow with it to the next */
int item_blow_ms(int item);
/* how well a food feeds, beside its points (TIRED_POINT: one point) */
int item_sates(int item);

/* Experience: the level so many points make, and how far into it (*into of *of). */
int xp_level(int xp, int *into, int *of);
int xp_for(int level);
#define XP_MAX 1000000

/* The bag. inv_add puts n of item in (filling stacks of it first, then empty slots, hotbar
 * first) and returns how many didn't fit. */
int inv_add(Slot *inv, int item, int n);
/* The whole slot *s into the bag, its wear with it; what doesn't fit stays in it. */
void inv_put(Slot *inv, Slot *s);
void slots_put(Slot *to, int slots, Slot *s);         /* the same for a chest's */
int inv_room(const Slot *inv, int item);              /* how many more of item fit */
int item_matches(int item, int want);                 /* is it that, or one of that group? */
int inv_count(const Slot *inv, int want);             /* want may be a group (RG_...) */
void inv_take(Slot *inv, int want, int n);            /* takes from the backpack first */

/* Recipes. An ingredient may be a group: any log, any sand. */
enum { RG_ANY_LOG = 1000, RG_ANY_SAND, RG_ANY_PLANKS, RG_ANY_WOOL, RG_ANY_POTTERY /* in the grid only: a pot of bricks and sherds */ };
#define NEEDS 4
typedef struct {
    Item item;                    /* what you get */
    uint8_t count;
    Item need[NEEDS];
    uint8_t need_n[NEEDS];   /* up to four ingredients (need 0: none) */
    const char *shape;            /* how they lie in the grid: nine of A .. D (need[0..3])
                                   * and space, row by row; 0: any way round */
} Recipe;
extern const Recipe RECIPES[];
extern const int RECIPE_COUNT;
#define RECIPES_MAX 240       /* what the recipe book has room for */
const char *group_name(int want);                     /* "LOG", "SAND" or the item's name */
int recipe_ok(const Slot *inv, const Recipe *r);      /* the ingredients are there, and room */
int recipe_make(Slot *inv, const Recipe *r);          /* 0 made, -1 not */
/* The same, making what's missing first when it can be made (sticks for a pick, planks for
 * the sticks): 0 made, -1 not (nothing is changed then). */
int recipe_make_all_parts(Slot *inv, const Recipe *r, int bench);
/* Does it fit the 2 x 2 of the bag? The rest is made at a workbench (bench: you are at one). */
int recipe_small(const Recipe *r);
enum { CAN_NOT, CAN_WITH_PARTS, CAN_NOW };
int recipe_can(const Slot *inv, const Recipe *r, int bench);

/* The crafting grid. */
void recipe_layout(const Recipe *r, Item want[GRID_CELLS]);   /* what goes where (0: nothing) */
int grid_match(const Slot *grid);                     /* the recipe laid out there, or -1 */
/* Make the one laid out there, into the bag: 0 made, -1 nothing is laid out, -2 no room. */
int grid_make(Slot *inv, Slot *grid);
/* Everything in the grid back into the bag. There is always room (what's in the grid came
 * out of the bag, and grid_make keeps it so). Returns how many didn't fit: 0. */
int grid_return(Slot *inv, Slot *grid);
