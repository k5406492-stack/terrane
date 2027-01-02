#include "shapes.h"
#include "assets.h"
#include "items.h"
#include "sprites.h"
#include "world.h"

const int8_t SIDE_STEP[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

_Static_assert(TEX_COUNT <= SPRITE, "more textures than bytes for them");
_Static_assert(B_COUNT <= RAW_CROP, "a cube and a shape in the making would share a number");
/* 1: a shape, 2: one you bump into */
const uint8_t BLOCK_SHAPED[S_END] = {
    [B_REEDS] = 1, [B_BERRY_BUSH] = 1, [B_WHEAT] = 1,
    [B_GLASS] = 2, [B_LANTERN] = 2, [B_CHEST] = 2, [B_BELL] = 2, [B_RUNE_TABLE] = 2,
    [S_PANE] = 2, [S_LAYER ... S_LOW_END - 1] = 1,
    [B_SHAPED ... S_BED - 1] = 1, [S_BED ... S_WHEAT - 1] = 2, [S_WHEAT ... S_PISTON - 1] = 1,
    [S_PISTON ... S_PLANT - 1] = 2, [S_PLANT ... S_DRIP - 1] = 1,
    [S_DRIP ... S_DRIP + 3] = 2, [S_VINE ... S_FRAME - 1] = 1,
    [S_FRAME] = 2, [S_FRAME + 1] = 2, [S_GATE] = 1, [S_EGG] = 2,
    [S_WART ... S_WART + WART_STAGES - 1] = 1, [S_BREWER ... S_BREWER + 7] = 2,
    [S_NEW ... S_SIGN - 1] = 2, [S_SIGN ... S_ANVIL - 1] = 1, [S_ANVIL ... S_CROP - 1] = 2, [S_CROP ... S_HOPPER - 1] = 1, [S_HOPPER ... S_SEA - 1] = 2, [S_SEA ... S_SEA_END - 1] = 1, [S_SNOW ... S_HOME - 1] = 2,
    [S_HOME ... S_HANG - 1] = 2, [S_HANG ... S_STAND - 1] = 1, [S_STAND ... S_RUG - 1] = 2, [S_RUG ... S_STALK - 1] = 1, [S_STALK] = 2, [S_BLOOM] = 2,
    [S_ROD ... S_TROVE - 1] = 2, [S_SKULL ... S_SKULL + 7] = 1, [S_BEACON ... S_SPROUT - 1] = 2, [S_SPROUT ... S_END - 1] = 1
};

static const uint8_t MAT_BLOCK[MATS] = {B_PLANKS, B_COBBLE, B_BRICKS, B_DARK_PLANKS, B_SAVANNA_PLANKS, B_PALE_PLANKS, B_RAIN_PLANKS, B_STONE,
                                        B_STONE_BRICKS, B_MOSSY_BRICKS, B_SANDSTONE, B_POLISHED, B_SLATE_BRICKS, B_SLATE_TILES, B_EMBER_BRICKS,
                                        B_QUARTZ, B_VIOLET};
static const uint8_t WALL_BLOCK[WALLS] = {B_COBBLE, B_MOSSY_BRICKS, B_BRICKS, B_STONE_BRICKS, B_SANDSTONE, B_SLATE_BRICKS, B_EMBER_BRICKS};
const uint8_t LEAF_OF[LEAF_KINDS] = {B_LEAVES, B_NEEDLES, B_PALE_LEAVES, B_SAVANNA_LEAVES, B_RAIN_LEAVES, B_AMBER_LEAVES, B_RUST_LEAVES,
                                     B_BLOSSOM_LEAVES, B_DARK_LEAVES};
int leaf_kind(Block b)
{
    for (int i = 0; i < LEAF_KINDS; i++)
        if (b == LEAF_OF[i])
            return i;
    return -1;
}

/* ---- what one works at and lives with (S_HOME and on) ---- */
static const Block POTTED[POTS] = {0, S_SAPLING, S_SAPLING + 1, S_SAPLING + 2, S_SAPLING + 3, S_SAPLING + 4, S_SAPLING + 5, S_SAPLING + 6, S_PLANT + PLANT_RED,
    S_PLANT + PLANT_YELLOW, S_PLANT + PLANT_TOAD_BROWN, S_PLANT + PLANT_TOAD_RED, S_PLANT + PLANT_DEAD, S_WILD + WILD_FERN, S_WILD + WILD_BLUE, S_WILD + WILD_WHITE, B_THORN};
_Static_assert(SAPLINGS == 7, "a pot for every sapling");
Block pot_plant(int pot) { return (unsigned)pot < POTS ? POTTED[pot] : 0; }
int pot_of(Block plant)
{
    for (int i = 1; i < POTS; i++)
        if (POTTED[i] == plant)
            return i;
    return 0;
}

const struct Painting PAINTING[PAINTINGS] = {{1, 1, 0}, {1, 1, 1}, {2, 1, 2}, {2, 1, 4}, {1, 2, 6}, {2, 2, 8}, {2, 2, 12}};
const uint16_t FIRE_FOOD[FIRE_FOODS] = {I_BEEF, I_PORK, I_MUTTON, I_CHICKEN, I_FISH, I_SALMON, I_POTATO,
                                        I_COOKED_BEEF, I_COOKED_PORK, I_COOKED_MUTTON, I_COOKED_CHICKEN, I_COOKED_FISH, I_COOKED_SALMON, I_BAKED_POTATO};
static const uint8_t WOOL_OF[6] = {B_WOOL, B_RED_WOOL, B_YELLOW_WOOL, B_BLUE_WOOL, B_GREEN_WOOL, B_BLACK_WOOL};       /* WOOL_* */
static const uint8_t BED_WOOL[BED_COLOURS] = {0, 1, 2, 3, 5};

static const char *home_name(Block b)
{
    static const char *const STATION[5] = {"Smithing Table", "Mapping Table", "Fletching Table", "Stonecutter", "Smoker"};
    static const char *const RUG[6] = {"White Carpet", "Red Carpet", "Yellow Carpet", "Blue Carpet", "Green Carpet", "Black Carpet"};
    static const char *const BED[BED_COLOURS] = {"White Bed", "Red Bed", "Yellow Bed", "Blue Bed", "Black Bed"};
    return shape_composter(b) ? "Composter" : shape_lectern(b) ? "Lectern" : b < S_POT ? STATION[b >= S_SMOKER ? 4 : b - S_SMITHING] : shape_pot(b) ? "Flower Pot"
         : shape_hang(b) ? "Item Frame" : shape_paint(b) ? "Painting" : shape_banner(b) ? "Banner" : shape_stand(b) ? "Armour Stand" : shape_campfire(b) ? "Campfire"
         : b < S_RUG ? BED[(b - S_BED_2) / 8] : shape_rug(b) ? RUG[b - S_RUG] : b == S_STALK ? "Void Stalk" : b == S_BLOOM ? "Void Bloom" : shape_rod(b) ? "Void Rod"
         : shape_box(b) ? "Lurker Box" : "Murk Sensor";
}

static Block home_like(Block b)
{
    return shape_composter(b) || shape_lectern(b) || (b >= S_SMITHING && b < S_CUTTER) ? B_PLANKS : b < S_POT ? B_COBBLE : shape_pot(b) ? B_BRICKS : shape_banner(b) ? B_WOOL
         : shape_campfire(b) ? B_LOG : shape_bed(b) ? WOOL_OF[BED_WOOL[(b - S_BED_2) / 8]] : shape_rug(b) ? WOOL_OF[b - S_RUG] : b == S_STALK || b == S_BLOOM || shape_box(b) ? B_VIOLET
         : shape_rod(b) ? B_QUARTZ : shape_sensor(b) ? B_MURK : B_PLANKS;
}

/* ---- 3.1: what is hidden, and what guards it ---- */
static const char *trove_name(Block b)
{
    return shape_skull(b) ? "Dark Skull" : b == S_BEACON ? "Beacon" : shape_loose(b) ? b < S_LOOSE + LOOSE_STEPS ? "Loose Sand" : "Loose Gravel"
         : shape_vase(b) ? "Painted Pot" : shape_trial(b) ? "Trial Cage" : "Vault";
}

static Block trove_like(Block b)
{
    return shape_skull(b) ? B_COAL_BLOCK : b == S_BEACON ? B_GLASS : shape_loose(b) ? b < S_LOOSE + LOOSE_STEPS ? B_SAND : B_GRAVEL : shape_vase(b) ? B_BRICKS : B_TUFF_BRICKS;
}

/* ---- 3.2: creatures' places, and what grows in the Ember ---- */
static const char *wilds_name(Block b)
{
    static const char *const SPROUT[SPROUTS] = {"Blue Roots", "Blue Fungus", "Ember Roots", "Ember Fungus", "Ember Sprouts"};
    return shape_gnarl(b) ? "Gnarl Heart" : shape_hive(b) ? hive_wild(b) ? "Bee Nest" : "Beehive" : shape_clutch(b) ? "Shellback Egg" : SPROUT[b - S_SPROUT];
}

static Block wilds_like(Block b)
{
    return shape_gnarl(b) ? B_PALE_LOG : shape_hive(b) ? hive_wild(b) ? B_HAY : B_PLANKS : shape_clutch(b) ? B_CHALK
         : b == S_SPROUT + SPROUT_EMBER_ROOTS || b == S_SPROUT + SPROUT_EMBER_FUNGUS ? B_EMBER_CAP : B_LEAVES;
}

static const char *new_name(Block b)
{
    if (b >= S_WILDS)
        return wilds_name(b);
    if (b >= S_TROVE)
        return trove_name(b);
    if (b >= S_HOME)
        return home_name(b);
    static const char *const SLABS[MATS_2] = {"Dark Slab", "Savanna Slab", "Pale Slab", "Rainforest Slab", "Stone Slab", "Stone Brick Slab", "Mossy Slab",
                                              "Sandstone Slab", "Polished Slab", "Slate Brick Slab", "Slate Tile Slab", "Ember Brick Slab", "Quartz Slab", "Violet Slab"};
    static const char *const STAIRS[MATS_2] = {"Dark Stairs", "Savanna Stairs", "Pale Stairs", "Rainforest Stairs", "Stone Stairs", "Stone Brick Stairs", "Mossy Stairs",
                                               "Sandstone Stairs", "Polished Stairs", "Slate Brick Stairs", "Slate Tile Stairs", "Ember Brick Stairs", "Quartz Stairs", "Violet Stairs"};
    static const char *const WALL[WALLS] = {"Cobble Wall", "Mossy Wall", "Brick Wall", "Stone Brick Wall", "Sandstone Wall", "Slate Brick Wall", "Ember Brick Wall"};
    static const char *const ANVIL[3] = {"Anvil", "Chipped Anvil", "Damaged Anvil"}, *const CROP[CROPS] = {"Carrots", "Potatoes", "Melon Stem", "Pumpkin Stem"};
    static const char *const CORAL[CORALS] = {"Blue Coral", "Pink Coral", "Purple Coral", "Red Coral", "Yellow Coral"};
    return shape_slab(b) ? SLABS[slab_mat(b) - MATS_1] : shape_stairs(b) ? stairs_mat(b) < MATS_1 ? shape_name(stairs_of(stairs_mat(b), 0, 0)) : STAIRS[stairs_mat(b) - MATS_1]
         : shape_trap(b) ? "Trapdoor" : shape_fgate(b) ? "Fence Gate" : shape_wall(b) ? WALL[b - S_WALL] : shape_sign(b) ? "Sign"
         : shape_anvil(b) ? ANVIL[(b - S_ANVIL) % 3] : shape_crop(b) ? CROP[crop_kind(b)] : shape_hopper(b) ? "Hopper" : shape_observer(b) ? "Observer"
         : shape_compare(b) ? "Comparator" : shape_dispenser(b) ? shape_dropper(b) ? "Dropper" : "Dispenser" : shape_twin(b) ? "Chest"
         : b >= S_CORAL && b < S_SEA_END ? CORAL[b - S_CORAL] : b == S_KELP || b == S_KELP_TOP ? "Kelp" : shape_sea(b) ? "Seagrass"
         : b >= S_SNOW ? "Snow Layer" : b >= S_KEPT ? BLOCK_NAMES[LEAF_OF[b - S_KEPT]] : "";
}

const char *shape_name(Block b)
{
    if (b >= S_NEW)
        return new_name(b);
    static const char *const SLABS[MATS_1] = {"Plank Slab", "Cobble Slab", "Brick Slab"};
    static const char *const STAIRS[MATS_1] = {"Plank Stairs", "Cobble Stairs", "Brick Stairs"};
    static const char *const SAPS[SAPLINGS] = {"Sapling", "Pine Sapling", "Pale Sapling", "Savanna Sapling",
                                               "Rainforest Sapling", "Blossom Sapling", "Dark Sapling"};
    static const char *const PLANT[PLANTS] = {"Red Flower", "Yellow Flower", "Grass Tuft", "Brown Toadstool", "Red Toadstool",
                                              "Dead Bush"};
    static const char *const WILD[WILDS] = {"Fern", "Blue Flower", "White Flower", "Tall Grass", "Tall Grass"};
    if (shape_block(b))
        return BLOCK_NAMES[b];
    if (b == S_PANE || b == S_LAYER)
        return b == S_PANE ? "Glass Pane" : "Snow Layer";
    if (shape_wild(b))
        return WILD[b - S_WILD];
    if (b >= S_FRAME)
        return shape_brewer(b) ? "Brewing Stand" : shape_wart(b) ? "Ember Wart" : b == S_EGG ? "Dragon Egg" : b == S_GATE ? "Gate" : "Gate Frame";
    if (b >= S_DRIP)
        return shape_drip(b) ? "Pointed Dripstone" : shape_vine(b) ? "Cave Vine" : b == S_CARPET ? "Moss Carpet"
             : shape_cluster(b) ? "Crystal Cluster" : shape_lichen(b) ? "Glow Lichen" : b == S_WEB ? "Cobweb"
             : shape_flow(b) ? BLOCK_NAMES[liquid_source(liquid_kind(b))] : shape_power_rail(b) ? "Powered Rail" : shape_rail(b) ? "Rail" : b == S_BROADLEAF ? "Broadleaf" : "Hanging Roots";
    return shape_torch(b) ? "Torch" : shape_ladder(b) ? "Ladder" : shape_door(b) ? "Door" : shape_bed(b) ? "Bed"
         : b == S_FENCE ? "Fence" : shape_slab(b) ? SLABS[slab_mat(b)]
         : shape_stairs(b) ? STAIRS[stairs_mat(b)] : shape_wheat(b) ? "Young Wheat"
         : shape_sapling(b) ? SAPS[b - S_SAPLING] : shape_wire(b) ? "Spark Wire" : shape_lever(b) ? "Lever"
         : shape_button(b) ? "Button" : shape_plate(b) ? "Plate" : shape_spark_torch(b) ? "Spark Torch"
         : shape_repeater(b) ? "Repeater" : shape_piston(b) ? piston_sticky(b) ? "Sticky Piston" : "Piston"
         : shape_head(b) ? "Piston" : shape_plant(b) ? PLANT[b - S_PLANT] : shape_portal(b) ? "Portal" : "";
}

Block shape_like(Block b)
{
    if (b >= S_WILDS)
        return wilds_like(b);
    if (b >= S_TROVE)
        return trove_like(b);
    if (b >= S_HOME)
        return home_like(b);
    if (b >= S_NEW && !shape_slab(b) && !shape_stairs(b))
        return shape_wall(b) ? WALL_BLOCK[b - S_WALL] : shape_anvil(b) || shape_hopper(b) ? B_IRON_BLOCK : shape_crop(b) || shape_sea(b) ? B_LEAVES
             : shape_observer(b) || shape_dispenser(b) || shape_compare(b) ? B_COBBLE : shape_twin(b) ? B_CHEST : b >= S_SNOW ? B_SNOW : b >= S_KEPT ? LEAF_OF[b - S_KEPT] : B_PLANKS;
    return !shape_only(b) ? b : shape_flow(b) ? liquid_source(liquid_kind(b))
         : b == S_PANE ? B_GLASS : b == S_LAYER ? B_SNOW : shape_wild(b) ? B_LEAVES
         : shape_slab(b) ? MAT_BLOCK[slab_mat(b)]
         : shape_stairs(b) ? MAT_BLOCK[stairs_mat(b)]
         : shape_bed(b) || b == S_WEB ? B_WOOL
         : shape_drip(b) ? B_DRIPSTONE : shape_cluster(b) ? B_GEODE : b == S_CARPET ? B_MOSS : shape_rail(b) ? B_IRON_BLOCK
         : b >= S_FRAME ? shape_brewer(b) ? B_COBBLE : shape_wart(b) ? B_EMBER_CAP : b == S_EGG ? B_OBSIDIAN : b == S_GATE ? B_CRYSTAL_BLOCK : B_PALE_STONE
         : b >= S_VINE ? B_LEAVES
         : shape_wire(b) ? B_SPARK_BLOCK : shape_portal(b) ? B_CRYSTAL_BLOCK
         : shape_wheat(b) || shape_sapling(b) || shape_plant(b) ? B_LEAVES : B_PLANKS;
}

RailWay rail_way(Block b)
{
    if (b >= S_RAIL_BEND && b < S_RAIL_UP)
        return (RailWay){{(int8_t)((b - S_RAIL_BEND) & 1 ? SIDE_E : SIDE_W), (int8_t)((b - S_RAIL_BEND) & 2 ? SIDE_S : SIDE_N)}, -1};
    int form = b >= S_POWER_RAIL ? (b - S_POWER_RAIL) % 6 : b >= S_RAIL_UP ? 2 + b - S_RAIL_UP : b - S_RAIL;
    if (form < 2)
        return (RailWay){{(int8_t)(form ? SIDE_N : SIDE_W), (int8_t)(form ? SIDE_S : SIDE_E)}, -1};
    form -= 2;
    return (RailWay){{(int8_t)(form & 2), (int8_t)(form | 1)}, (int8_t)form};
}

static ShapePart box(int x0, int y0, int z0, int x1, int y1, int z1, int top, int side, int bottom)
{
    const ShapePart p = {PART_BOX, {(int8_t)x0, (int8_t)y0, (int8_t)z0}, {(int8_t)x1, (int8_t)y1, (int8_t)z1},
                    {(uint16_t)top, (uint16_t)side, (uint16_t)bottom}, {0, 0, 0}, SIDE_N, 0};
    return p;
}

static ShapePart sheet(int kind, int at, int sprite)
{
    ShapePart p = {(uint8_t)kind, {0, 0, 0}, {16, 16, 16}, {0, (uint16_t)(SPRITE + sprite), 0}, {0, 0, 0}, SIDE_N, 0};
    if (kind == PART_X)
        p.lo[0] = p.hi[0] = (int8_t)at;
    else if (kind == PART_Z)
        p.lo[2] = p.hi[2] = (int8_t)at;
    return p;
}

/* a box against a side of the cell: deep that way, from a to b across, y0 to y1 up */
static ShapePart against(int side, int deep, int a, int b, int y0, int y1, int tex)
{
    const int lo = side & 1 ? 16 - deep : 0;
    return side < SIDE_N ? box(lo, y0, a, lo + deep, y1, b, tex, tex, tex)
                         : box(a, y0, lo, b, y1, lo + deep, tex, tex, tex);
}

static int crossed(int sprite, ShapePart *out)
{
    out[0] = sheet(PART_D1, 0, sprite), out[1] = sheet(PART_D2, 0, sprite);
    return 2;
}

/* The shapes of the blocks that have their own place in the tables. */
static int block_parts(Block b, int joins, ShapePart *out)
{
    int n = 0;
    switch (b) {
    case B_REEDS: return crossed(SPR_REEDS, out);
    case B_BERRY_BUSH: return crossed(SPR_BERRY_BUSH, out);
    case B_WHEAT:
        out[n++] = sheet(PART_X, 4, SPR_WHEAT_RIPE), out[n++] = sheet(PART_X, 12, SPR_WHEAT_RIPE);
        out[n++] = sheet(PART_Z, 4, SPR_WHEAT_RIPE), out[n++] = sheet(PART_Z, 12, SPR_WHEAT_RIPE);
        break;
    case B_GLASS: {
        const int t = SPRITE + SPR_GLASS;
        out[n] = box(0, 0, 0, 16, 16, 16, t, t, t);
        out[n++].hide = (uint8_t)((joins & 3) | (joins >> 4 & 3) << 2 | (joins >> 2 & 3) << 4);
        break;
    }
    case B_LANTERN: {
        const int t = SPRITE + SPR_LANTERN, top = SPRITE + SPR_LANTERN_TOP, up = joins ? 1 : 0;
        out[n++] = box(5, up, 5, 11, 7 + up, 11, top, t, top);
        out[n++] = box(6, 7 + up, 6, 10, 9 + up, 10, top, t, top);
        out[0].shift[1] = out[1].shift[1] = (int8_t)up;
        if (up)                                       /* its chain, else the ring it is carried by */
            out[n++] = box(7, 10, 7, 9, 16, 9, top, t, top);
        else
            out[n++] = box(7, 9, 7, 9, 11, 9, top, t, top);
        break;
    }
    case B_CHEST: {
        out[n++] = box(1, 0, 1, 15, 14, 15, TEX_CHEST_TOP, TEX_CHEST_SIDE, TEX_CHEST_TOP);
        out[n++] = against(joins & 3, 1, 7, 9, 7, 11, TEX_IRON_BLOCK);
        break;
    }
    case B_BELL:                                      /* on a beam between two stone posts */
        out[n++] = box(0, 0, 6, 2, 16, 10, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
        out[n++] = box(14, 0, 6, 16, 16, 10, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
        out[n++] = box(2, 13, 7, 14, 15, 9, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
        out[n++] = box(5, 6, 5, 11, 13, 11, TEX_BELL, TEX_BELL, TEX_BELL);
        out[n++] = box(4, 4, 4, 12, 6, 12, TEX_BELL, TEX_BELL, TEX_BELL);
        break;
    case B_RUNE_TABLE:
        out[n++] = box(0, 0, 0, 16, 12, 16, TEX_RUNE_TOP, TEX_RUNE_SIDE, TEX_GLOAM);
        out[n++] = box(4, 14, 5, 12, 15, 11, TEX_WOOL, TEX_WOOL, TEX_RED_WOOL);    /* the book over it */
        break;
    default: break;
    }
    return n;
}

/* A pane: from the middle to each side it runs on to; alone, both ways across. */
static int pane_parts(int joins, ShapePart *out)
{
    const int t = SPRITE + SPR_GLASS, edge = TEX_IRON_BLOCK;
    int n = 0;
    joins &= 15;
    if (!joins)
        joins = 15;
    if (joins & 3) {
        out[n] = box(joins & 1 ? 0 : 7, 0, 7, joins & 2 ? 16 : 9, 16, 9, edge, t, edge);
        out[n++].hide = (uint8_t)(joins & 3);
    }
    if (joins & 12) {
        out[n] = box(7, 0, joins & 4 ? 0 : 7, 9, 16, joins & 8 ? 16 : 9, edge, t, edge);
        out[n++].hide = (uint8_t)((joins >> 2 & 3) << 4);
    }
    return n;
}

/* A box in a cell turned so that what runs along x runs along z instead, when !x. */
static ShapePart along(int x, int a0, int y0, int d0, int a1, int y1, int d1, int tex)
{
    return x ? box(a0, y0, d0, a1, y1, d1, tex, tex, tex) : box(d0, y0, a0, d1, y1, a1, tex, tex, tex);
}

/* A plate at the way's end of the cell (a side, DIR_UP, DIR_DOWN), from..to sixteenths in from there. */
static ShapePart plate(int way, int from, int to, int tex)
{
    ShapePart p = box(0, 0, 0, 16, 16, 16, tex, tex, tex);
    const int axis = way >= DIR_UP ? 1 : way < SIDE_N ? 0 : 2, high = way >= DIR_UP ? way == DIR_UP : way & 1;
    p.lo[axis] = (int8_t)(high ? 16 - to : from), p.hi[axis] = (int8_t)(high ? 16 - from : to);
    return p;
}
static int way_across(int way) { return way ^ 1; }
_Static_assert((DIR_UP ^ 1) == DIR_DOWN, "up and down are across from each other");

static int stairs_parts(Block b, int joins, ShapePart *out)
{
    const int t = BLOCK_TEX[shape_like(b)][1], top = BLOCK_TEX[shape_like(b)][0], side = stairs_side(b), y = stairs_down(b) ? 0 : 8;
    int n = 0;
    out[n++] = box(0, 8 - y, 0, 16, 16 - y, 16, top, t, top);
    out[n] = against(side, 8, 0, 16, y, y + 8, t);
    if (joins >= 5) {                                 /* an inner corner: the quarter beside it too */
        out[n + 1] = against((joins - 5) & 3, 8, side & 1 ? 0 : 8, side & 1 ? 8 : 16, y, y + 8, t);
        out[n + 1].tex[0] = out[n + 1].tex[2] = (uint16_t)top;
    } else if (joins) {                               /* an outer one: a quarter of it only */
        const int turn = (joins - 1) & 3;
        out[n] = against(side, 8, turn & 1 ? 8 : 0, turn & 1 ? 16 : 8, y, y + 8, t);
    }
    out[n].tex[0] = out[n].tex[2] = (uint16_t)top;
    return n + (joins >= 5 ? 2 : 1);
}

/* a bed: its head lies towards dir. top, side: + 1 the foot's */
static int bed_parts(int dir, int head, int top, int side, ShapePart *out)
{
    out[0] = box(0, 3, 0, 16, 9, 16, SPRITE + top + !head, SPRITE + side + !head, TEX_PLANKS);
    out[0].turn = (uint8_t)dir;
    const int end = head ? dir : side_across(dir);              /* two legs, at its end */
    for (int k = 0; k < 2; k++)
        out[1 + k] = against(end, 3, k ? 13 : 0, k ? 16 : 3, 0, 3, TEX_DARK_PLANKS);
    return 3;
}

/* a picture on the wall at that side of the cell, so far from it, the right way round and turned by quarters */
static ShapePart hung(int side, int off, int tex, int turns)
{
    ShapePart p = sheet(side < SIDE_N ? PART_X : PART_Z, side & 1 ? 16 - off : off, 0);
    p.tex[1] = (uint16_t)tex, p.turn = (uint8_t)((side == SIDE_E || side == SIDE_N ? 4 : 0) | (turns & 3) << 3);
    return p;
}

/* a plain cube of pictures */
static ShapePart cube_of(int top, int side, int bottom) { return box(0, 0, 0, 16, 16, 16, top, side, bottom); }

static int banner_parts(Block b, int joins, ShapePart *out)
{
    const int k = b - S_BANNER, look = k & 3, upper = k >> 2 & 1, wall = k & 8, back = side_across(look), x = look >= SIDE_N;
    const int cloth = BLOCK_TEX[WOOL_OF[(joins & 7) % 6]][1], with = BLOCK_TEX[WOOL_OF[(joins >> 6 & 7) % 6]][1], pattern = joins >> 3 & 7;
    const int d = wall ? back & 1 ? 14 : 1 : look & 1 ? 9 : 6;                       /* where the cloth hangs, one deep */
    const int y0 = wall ? upper ? 0 : 1 : upper ? 0 : 9, y1 = wall && upper ? 14 : upper ? 14 : 16, front = look & 1 ? d + 1 : d - 1;
    int n = 0;
    if (!wall)
        out[n++] = box(7, 0, 7, 9, upper ? 14 : 16, 9, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
    if (upper)
        out[n++] = along(x, 1, 14, wall ? d : 7, 15, 16, wall ? d + 1 : 9, TEX_DARK_PLANKS);
    out[n++] = along(x, 1, y0, d, 15, y1, d + 1, cloth);
    /* its pattern lies on it: what of each half it covers (from, to, up from, up to; the whole is 1 .. 15 by 0 .. 28) */
    static const uint8_t ON[BANNER_PATTERNS][2][4] = {{{0}}, {{6, 10, 0, 28}}, {{1, 15, 11, 17}}, {{6, 10, 0, 28}, {1, 15, 11, 17}}, {{1, 15, 19, 28}}, {{1, 15, 0, 9}},
                                                      {{8, 15, 0, 28}}, {{4, 12, 10, 18}, {6, 10, 8, 20}}};
    const int low = upper ? 14 : 0, base = upper ? y0 : y1 - 14;
    if ((joins >> 3 & 63) == RAIDERS_BANNER) {           /* a grim face: brows, eyes, a long nose */
        static const uint8_t FACE[5][4] = {{4, 12, 19, 20}, {4, 6, 16, 18}, {10, 12, 16, 18}, {7, 9, 9, 18}, {4, 12, 5, 7}};
        for (int i = 0; i < 5; i++) {
            const int from = FACE[i][2] - low < 0 ? 0 : FACE[i][2] - low, to = FACE[i][3] - low > 14 ? 14 : FACE[i][3] - low;
            if (from < to)
                out[n++] = along(x, FACE[i][0], base + from, front, FACE[i][1], base + to, front + 1, BLOCK_TEX[i == 3 ? B_STONE : B_BLACK_WOOL][1]);
        }
        return n;
    }
    for (int i = 0; i < 2 && pattern; i++) {
        const uint8_t *const o = ON[pattern][i];
        int from = o[2] - low, to = o[3] - low;
        from = from < 0 ? 0 : from, to = to > 14 ? 14 : to;
        from += base, to += base, from = from < y0 ? y0 : from;
        if (o[1] && from < to)
            out[n++] = along(x, o[0], from, front, o[1], to, front + 1, with);
    }
    return n;
}

/* An armour stand and what it wears: 4 bits a piece, head to feet. */
static int stand_parts(Block b, int joins, ShapePart *out)
{
    const int x = !((b - S_STAND) & 1), upper = (b - S_STAND) & 2, w = TEX_PLANKS;
#define CLAD(K) (SPRITE + SPR_CLAD_0 + (joins >> 4 * (K) & 15) - 1)
#define WEARS(K) (joins >> 4 * (K) & 15)
    int n = 0;
    if (upper) {
        if (WEARS(1)) {
            out[n++] = along(x, 3, 0, 5, 13, 9, 11, CLAD(1));
            out[n++] = along(x, 0, 1, 6, 3, 9, 10, CLAD(1)), out[n++] = along(x, 13, 1, 6, 16, 9, 10, CLAD(1));
        } else {
            out[n++] = along(x, 5, 0, 7, 7, 7, 9, w), out[n++] = along(x, 9, 0, 7, 11, 7, 9, w);
            out[n++] = along(x, 2, 6, 7, 14, 8, 9, w);
        }
        if (WEARS(0))
            out[n++] = along(x, 4, 9, 4, 12, 16, 12, CLAD(0));
        else
            out[n++] = along(x, 7, 8, 7, 9, 15, 9, w);
        return n;
    }
    out[n++] = box(2, 0, 2, 14, 1, 14, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
    for (int k = 0; k < 2; k++) {
        const int a = k ? 9 : 5;
        if (WEARS(2))
            out[n++] = along(x, k ? 8 : 4, 5, 6, k ? 12 : 8, 16, 10, CLAD(2));
        else
            out[n++] = along(x, a, WEARS(3) ? 6 : 1, 7, a + 2, 16, 9, w);
        if (WEARS(3))
            out[n++] = along(x, k ? 8 : 3, 1, 5, k ? 13 : 8, WEARS(2) ? 5 : 6, 11, CLAD(3));
        else if (WEARS(2))
            out[n++] = along(x, a, 1, 7, a + 2, 5, 9, w);
    }
    return n;
#undef CLAD
#undef WEARS
}

static int fire_parts(int out_, int joins, ShapePart *out)
{
    const int log = TEX_LOG_SIDE, lit = SPRITE + (out_ ? SPR_FIRE_LOG : SPR_FIRE_LOG_LIT);
    int n = 0;
    out[n++] = box(1, 0, 0, 5, 4, 16, log, log, log), out[n++] = box(11, 0, 0, 15, 4, 16, log, log, log);
    out[n++] = box(5, 0, 0, 11, 1, 16, lit, lit, lit);
    out[n++] = box(0, 3, 1, 16, 7, 5, lit, lit, lit), out[n++] = box(0, 3, 11, 16, 7, 15, lit, lit, lit);
    if (!out_) {
        out[n++] = sheet(PART_D1, 0, SPR_FIRE), out[n++] = sheet(PART_D2, 0, SPR_FIRE);
    }
    for (int k = 0; k < 4; k++) {
        const int f = joins >> 6 * k & 63, x = k & 1 ? 10 : 2, z = k & 2 ? 10 : 2;
        if (!f || f > FIRE_FOODS)
            continue;
        const int t = SPRITE_ITEM + FIRE_FOOD[f - 1];
        out[n] = box(x, 7, z, x + 4, 8, z + 4, t, t, t);
        out[n].shift[0] = (int8_t)(6 - x), out[n].shift[1] = 1, out[n].shift[2] = (int8_t)(6 - z);      /* (its middle) */
        n++;
    }
    return n;
}

static int home_parts(Block b, int joins, ShapePart *out)
{
    int n = 0;
    if (shape_composter(b)) {
        const int full = b - S_COMPOSTER, t = SPRITE + SPR_COMPOSTER, rim = SPRITE + SPR_COMPOSTER_TOP;
        for (int side = 0; side < 4; side++) {
            out[n] = against(side, 2, side < SIDE_N ? 0 : 2, side < SIDE_N ? 16 : 14, 0, 16, t);
            out[n++].tex[0] = (uint16_t)rim;
        }
        const int top = full ? full >= 8 ? 15 : 1 + 2 * full : 1, in = full >= 8 ? SPRITE + SPR_COMPOST_READY : full ? SPRITE + SPR_COMPOST : TEX_DARK_PLANKS;
        out[n] = box(2, 0, 2, 14, top, 14, in, in, TEX_DARK_PLANKS);
        out[n++].hide = 0x33;
    } else if (shape_lectern(b)) {                    /* its desk leans back in three steps, a book on it */
        const int side = b - S_LECTERN, x = side >= SIDE_N, t = SPRITE + SPR_LECTERN;
        out[n++] = box(0, 0, 0, 16, 2, 16, TEX_PLANKS, TEX_PLANKS, TEX_PLANKS);
        out[n++] = box(4, 2, 4, 12, 13, 12, TEX_PLANKS, TEX_BOOKSHELF, TEX_PLANKS);
        for (int k = 0; k < 3; k++) {
            const int d = side & 1 ? 11 - 5 * k : 5 * k, e = d + (k == 2 && !(side & 1) ? 6 : k == 2 ? 5 : 5);
            out[n] = along(x, 0, 11 + 2 * k, side & 1 && k == 2 ? 0 : d, 16, 13 + 2 * k, side & 1 && k == 0 ? 16 : e, TEX_PLANKS);
            out[n].tex[0] = (uint16_t)t, out[n++].turn = (uint8_t)side_across(side);
        }
    } else if (b == S_CUTTER) {
        out[n++] = box(0, 0, 0, 16, 9, 16, SPRITE + SPR_CUTTER_TOP, SPRITE + SPR_CUTTER, TEX_COBBLE);
        out[n++] = sheet(PART_Z, 8, SPR_SAW);
        out[n - 1].lo[1] = 9, out[n - 1].shift[1] = 0;
    } else if (b < S_CUTTER) {
        const int s = SPR_SMITHING_TOP + 2 * (b - S_SMITHING);
        out[n++] = cube_of(SPRITE + s, SPRITE + s + 1, b == S_FLETCHING ? TEX_PALE_PLANKS : TEX_DARK_PLANKS);
    } else if (shape_smoker(b)) {
        out[n++] = cube_of(SPRITE + SPR_SMOKER_TOP, SPRITE + SPR_SMOKER + b - S_SMOKER, TEX_COBBLE);
    } else if (shape_pot(b)) {
        const Block plant = POTTED[b - S_POT];
        const int t = SPRITE + SPR_POT;
        out[n++] = box(5, 0, 5, 11, 5, 11, t, t, t);
        out[n++] = box(6, 4, 6, 10, 5, 10, TEX_PEAT, TEX_PEAT, TEX_PEAT);
        out[0].tex[0] = (uint16_t)t;
        if (plant == B_THORN) {
            const uint8_t *const c = BLOCK_TEX[B_THORN];
            out[n++] = box(6, 5, 6, 10, 15, 10, c[0], c[1], c[2]);
        } else if (plant) {                           /* the plant as it stands elsewhere, five up */
            const int s = shape_sapling(plant) ? SPR_SAPLING_BROAD + plant - S_SAPLING : shape_wild(plant) ? SPR_FERN + plant - S_WILD : SPR_FLOWER_RED + plant - S_PLANT;
            for (int k = 0; k < 2; k++) {
                out[n] = sheet(k ? PART_D2 : PART_D1, 0, s);
                out[n].lo[1] = 5, out[n].hi[1] = 21, out[n++].shift[1] = -5;
            }
        }
    } else if (shape_hang(b)) {
        const int side = b - S_HANG, item = joins & 1023, t = SPRITE + SPR_HANG;
        out[n] = against(side, 1, 0, 16, 0, 16, t);
        out[n].tex[0] = out[n].tex[2] = TEX_PALE_PLANKS, n++;
        if (item)
            out[n++] = hung(side, 2, SPRITE_ITEM + item, joins >> 10);
    } else if (shape_paint(b)) {
        const int side = b - S_PAINT;
        out[n] = against(side, 1, 0, 16, 0, 16, SPRITE + SPR_PAINT_0 + (joins & 15));
        out[n].tex[0] = out[n].tex[2] = TEX_DARK_PLANKS, out[n].hide = 0;
        out[n++].turn = side == SIDE_E || side == SIDE_N ? 4 : 0;
    } else if (shape_banner(b)) {
        return banner_parts(b, joins, out);
    } else if (shape_stand(b)) {
        return stand_parts(b, joins, out);
    } else if (shape_campfire(b)) {
        return fire_parts(b - S_CAMPFIRE, joins, out);
    } else if (shape_bed(b)) {
        const int c = (b - S_BED_2) / 8;
        return bed_parts(bed_bits(b) & 3, bed_bits(b) & 4, SPR_BED_0_HEAD + 4 * c, SPR_BED_0_SIDE_HEAD + 4 * c, out);
    } else if (shape_rug(b)) {
        const int t = BLOCK_TEX[WOOL_OF[b - S_RUG]][1];
        out[n++] = box(0, 0, 0, 16, 1, 16, t, t, t);
    } else if (b == S_STALK) {                        /* it runs on to what it hangs together with */
        const int t = SPRITE + SPR_STALK;
        out[n++] = box(4, 4, 4, 12, 12, 12, t, t, t);
        for (int k = 0; k < 6; k++)
            if (joins >> k & 1) {
                ShapePart p = box(4, 4, 4, 12, 12, 12, t, t, t);
                const int axis = k < 4 ? k < 2 ? 0 : 2 : 1, high = k < 4 ? k & 1 : k == 4;
                p.lo[axis] = (int8_t)(high ? 12 : 0), p.hi[axis] = (int8_t)(high ? 16 : 4);
                out[n++] = p;
            }
    } else if (b == S_BLOOM) {
        const int t = SPRITE + SPR_BLOOM;
        out[n++] = box(2, 2, 2, 14, 14, 14, t, t, t);
        out[n++] = box(4, 0, 4, 12, 2, 12, SPRITE + SPR_STALK, SPRITE + SPR_STALK, SPRITE + SPR_STALK);
        out[n++] = box(4, 14, 4, 12, 16, 12, t, t, t);
    } else if (shape_rod(b)) {                        /* on a small plate at its back */
        const int way = b - S_ROD, back = way_across(way), axis = way >= DIR_UP ? 1 : way < SIDE_N ? 0 : 2, t = SPRITE + SPR_VOID_ROD;
        ShapePart p = box(7, 7, 7, 9, 9, 9, t, t, t), q = plate(back, 0, 1, t);
        const int high = way >= DIR_UP ? way == DIR_UP : way & 1;
        p.lo[axis] = (int8_t)(high ? 1 : 0), p.hi[axis] = (int8_t)(high ? 16 : 15);
        for (int k = 0; k < 3; k++)
            if (k != axis)
                q.lo[k] = 6, q.hi[k] = 10;
        out[n++] = p, out[n++] = q;
    } else if (shape_box(b)) {
        const int s = SPRITE + SPR_BOX_0 + 2 * (b - S_BOX);
        out[n++] = cube_of(s, s + 1, s);
    } else {
        const int on = b - S_SENSOR, s = SPRITE + SPR_SENSOR_TOP + on;
        out[n++] = box(0, 0, 0, 16, 8, 16, s, SPRITE + SPR_SENSOR, TEX_MURK);
        out[n++] = sheet(PART_D1, 0, SPR_FEELER + on), out[n++] = sheet(PART_D2, 0, SPR_FEELER + on);
        for (int k = 1; k < 3; k++)
            out[k].lo[1] = 8, out[k].hi[1] = 16, out[k].shift[1] = 0;
    }
    return n;
}

static int trove_parts(Block b, int joins, ShapePart *out)
{
    int n = 0;
    if (shape_skull(b)) {
        const int side = (b - S_SKULL) & 3, wall = (b - S_SKULL) & 4, t = SPRITE + SPR_SKULL, face = SPRITE + SPR_SKULL_FACE;
        const int dx = wall ? -4 * SIDE_STEP[side][0] : 0, dz = wall ? -4 * SIDE_STEP[side][1] : 0, y = wall ? 4 : 0;
        out[n++] = box(4 + dx, y, 4 + dz, 12 + dx, y + 8, 12 + dz, t, t, t);
        const int front = 1 << (2 * (side < SIDE_N ? 0 : 2) + (side & 1));       /* its face has a picture of its own */
        out[0].shift[0] = (int8_t)-dx, out[0].shift[1] = (int8_t)-y, out[0].shift[2] = (int8_t)-dz, out[0].hide = (uint8_t)front;
        out[n++] = out[0];
        out[1].tex[1] = (uint16_t)face, out[1].hide = (uint8_t)(63 & ~front);
    } else if (b == S_BEACON) {
        const int g = SPRITE + SPR_GLASS, c = SPRITE + SPR_BEACON;
        out[n++] = box(2, 0, 2, 14, 3, 14, TEX_OBSIDIAN, TEX_OBSIDIAN, TEX_OBSIDIAN);
        out[n++] = box(3, 3, 3, 13, 14, 13, c, c, c);
        out[n++] = box(0, 0, 0, 16, 16, 16, g, g, g);
    } else if (shape_loose(b)) {
        const int t = SPRITE + SPR_LOOSE_0 + b - S_LOOSE;
        out[n++] = box(0, 0, 0, 16, 16, 16, t, t, t);
    } else if (shape_vase(b)) {
        const int t = SPRITE + SPR_VASE;
        out[n++] = box(1, 0, 1, 15, 13, 15, SPRITE + SPR_VASE_TOP, t, t);
        out[n - 1].hide = 0x33;                       /* (each side has its own picture) */
        for (int k = 0; k < 4; k++) {                 /* in front, to the left, behind, to the right of the side it looks to */
            static const uint8_t ROUND[4][4] = {{SIDE_W, SIDE_S, SIDE_E, SIDE_N}, {SIDE_E, SIDE_N, SIDE_W, SIDE_S}, {SIDE_N, SIDE_W, SIDE_S, SIDE_E}, {SIDE_S, SIDE_E, SIDE_N, SIDE_W}};
            const int side = ROUND[(b - S_VASE) & 3][k], axis = side < SIDE_N ? 0 : 2;
            out[n] = box(1, 0, 1, 15, 13, 15, t, SPRITE + SPR_VASE + (joins >> (4 * k) & 15) % 9, t);
            out[n++].hide = (uint8_t)(63 & ~(1 << (2 * axis + (side & 1))));
        }
        out[n++] = box(5, 13, 5, 11, 14, 11, t, t, t);
        out[n++] = box(4, 14, 4, 12, 16, 12, SPRITE + SPR_VASE_TOP, t, t);
    } else if (shape_trial(b)) {
        const int k = b - S_TRIAL, t = SPRITE + (k == 1 ? SPR_TRIAL_ON : SPR_TRIAL), top = SPRITE + (k == 1 ? SPR_TRIAL_TOP_ON : k ? SPR_TRIAL_TOP_REST : SPR_TRIAL_TOP);
        out[n++] = box(0, 0, 0, 16, 16, 16, top, t, TEX_TUFF_BRICKS);
    } else if (shape_vault(b)) {
        const int k = b - S_VAULT, t = SPRITE + (k == 1 ? SPR_VAULT_OPEN : k ? SPR_VAULT_DONE : SPR_VAULT);
        out[n++] = box(0, 0, 0, 16, 16, 16, SPRITE + SPR_VAULT_TOP, t, TEX_TUFF_BRICKS);
    }
    return n;
}

static int wilds_parts(Block b, ShapePart *out)
{
    int n = 0;
    if (shape_gnarl(b)) {
        const int on = b - S_GNARL;
        out[n++] = cube_of(SPRITE + SPR_HEART_TOP + on, SPRITE + SPR_HEART_SIDE + on, SPRITE + SPR_HEART_TOP + on);
    } else if (shape_hive(b)) {
        const int side = (b - S_HIVE) & 3, wild = hive_wild(b), full = hive_honey(b) == HONEY_FULL;
        const int front = 1 << (2 * (side < SIDE_N ? 0 : 2) + (side & 1));       /* (the way in has a picture of its own) */
        out[n++] = wild ? cube_of(SPRITE + SPR_NEST_TOP, SPRITE + SPR_NEST_SIDE, SPRITE + SPR_NEST_BOTTOM) : cube_of(SPRITE + SPR_HIVE_END, SPRITE + SPR_HIVE_SIDE, SPRITE + SPR_HIVE_END);
        out[n] = out[0];
        out[0].hide = (uint8_t)front;
        out[n].tex[1] = (uint16_t)(SPRITE + (wild ? SPR_NEST_FRONT : SPR_HIVE_FRONT) + full), out[n++].hide = (uint8_t)(63 & ~front);
    } else if (shape_clutch(b)) {
        static const uint8_t EGG[4][4] = {{5, 4, 4, 7}, {1, 8, 4, 5}, {11, 7, 3, 4}, {7, 11, 3, 4}};       /* from x, from z, so wide, so high */
        const int k = b - S_CLUTCH, t = SPRITE + SPR_CLUTCH_0 + k / 4;
        for (int i = 0; i <= (k & 3); i++) {
            const uint8_t *const e = EGG[i];
            out[n++] = box(e[0], 0, e[1], e[0] + e[2], e[3], e[1] + e[2], t, t, t);
        }
    } else {
        const int s = SPR_BLUE_ROOTS + b - S_SPROUT;
        out[n++] = sheet(PART_D1, 0, s), out[n++] = sheet(PART_D2, 0, s);
    }
    return n;
}

static int new_parts(Block b, int joins, ShapePart *out)
{
    int n = 0;
    if (b >= S_WILDS) {
        return wilds_parts(b, out);
    } else if (b >= S_TROVE) {
        return trove_parts(b, joins, out);
    } else if (b >= S_HOME) {
        return home_parts(b, joins, out);
    } else if (b >= S_SNOW) {
        out[n++] = box(0, 0, 0, 16, 2 * snow_high(b), 16, TEX_SNOW, TEX_SNOW, TEX_SNOW);
    } else if (shape_trap(b)) {
        const int t = SPRITE + SPR_TRAPDOOR, k = b - S_TRAP;
        out[n] = k & 4 ? against(k & 3, 3, 0, 16, 0, 16, t) : box(0, k & 8 ? 13 : 0, 0, 16, k & 8 ? 16 : 3, 16, t, TEX_PLANKS, t);
        if (k & 4)
            out[n].tex[0] = out[n].tex[2] = TEX_PLANKS;
        n++;
    } else if (shape_fgate(b)) {
        const int side = (b - S_FGATE) & 3, x = side >= SIDE_N, t = TEX_PLANKS;
        out[n++] = along(x, 0, 5, 7, 2, 16, 9, t), out[n++] = along(x, 14, 5, 7, 16, 16, 9, t);
        if (!((b - S_FGATE) & 4)) {
            out[n++] = along(x, 2, 6, 7, 14, 9, 9, t), out[n++] = along(x, 2, 12, 7, 14, 15, 9, t), out[n++] = along(x, 6, 9, 7, 10, 12, 9, t);
        } else {
            const int d0 = side & 1 ? 9 : 1, end = side & 1 ? 13 : 1;
            for (int k = 0; k < 16; k += 14)
                out[n++] = along(x, k, 6, d0, k + 2, 9, d0 + 6, t), out[n++] = along(x, k, 12, d0, k + 2, 15, d0 + 6, t),
                out[n++] = along(x, k, 9, end, k + 2, 12, end + 2, t);
        }
    } else if (shape_wall(b)) {
        const int t = BLOCK_TEX[shape_like(b)][1], on = joins & 15;
        if (on == 3 || on == 12) {                    /* straight on: no post, unless something stands on it */
            out[n++] = along(on == 3, 0, 0, 5, 16, 14, 11, t);
            if (joins & 16)
                out[n++] = box(4, 0, 4, 12, 16, 12, t, t, t);
        } else {
            out[n++] = box(4, 0, 4, 12, 16, 12, t, t, t);
            for (int side = 0; side < 4; side++)
                if (on >> side & 1)
                    out[n++] = along(side < SIDE_N, side & 1 ? 12 : 0, 0, 5, side & 1 ? 16 : 4, 14, 11, t);
        }
    } else if (shape_sign(b)) {
        const int side = (b - S_SIGN) & 3, t = SPRITE + SPR_SIGN;
        if ((b - S_SIGN) & 4) {
            out[n] = against(side_across(side), 2, 0, 16, 4, 12, t), out[n].shift[1] = -4;
        } else {
            out[n++] = box(7, 0, 7, 9, 8, 9, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
            out[n] = along(side >= SIDE_N, 0, 8, 7, 16, 16, 9, t);
        }
        out[n].tex[0] = out[n].tex[2] = TEX_PLANKS;
        n++;
    } else if (shape_anvil(b)) {
        const int x = b - S_ANVIL < 3, t = TEX_ANVIL;
        out[n++] = box(2, 0, 2, 14, 4, 14, t, t, t);
        out[n++] = along(x, 3, 4, 4, 13, 5, 12, t);
        out[n++] = along(x, 4, 5, 6, 12, 10, 10, t);
        out[n] = along(x, 0, 10, 3, 16, 16, 13, t);
        out[n].tex[0] = (uint16_t)(SPRITE + SPR_ANVIL_TOP + (b - S_ANVIL) % 3), out[n].turn = x ? SIDE_W : SIDE_N;
        n++;
    } else if (shape_crop(b)) {
        const int kind = crop_kind(b), stage = crop_stage(b);
        if (kind < CROP_MELON) {
            const int s = (kind == CROP_CARROT ? SPR_CARROT_0 : SPR_POTATO_0) + stage;
            out[n++] = sheet(PART_X, 4, s), out[n++] = sheet(PART_X, 12, s), out[n++] = sheet(PART_Z, 4, s), out[n++] = sheet(PART_Z, 12, s);
        } else if (joins && stage == CROP_STAGES - 1) {
            out[n++] = sheet(joins - 1 < SIDE_N ? PART_Z : PART_X, 8, (joins - 1) & 1 ? SPR_STEM_EAST : SPR_STEM_WEST);
        } else {
            return crossed(SPR_STEM_0 + stage, out);
        }
    } else if (shape_hopper(b)) {
        const int t = TEX_HOPPER, way = b - S_HOPPER;
        out[n++] = box(0, 10, 0, 16, 11, 16, t, t, t);
        out[n++] = box(0, 11, 0, 2, 16, 16, t, t, t), out[n++] = box(14, 11, 0, 16, 16, 16, t, t, t);
        out[n++] = box(2, 11, 0, 14, 16, 2, t, t, t), out[n++] = box(2, 11, 14, 14, 16, 16, t, t, t);
        out[n++] = box(4, 4, 4, 12, 10, 12, t, t, t);
        out[n++] = way == 4 ? box(6, 0, 6, 10, 4, 10, t, t, t) : against(way, 4, 6, 10, 4, 8, t);
    } else if (shape_observer(b)) {
        const int way = (b - S_OBSERVER) % 6;
        out[n++] = plate(way, 0, 1, SPRITE + SPR_OBSERVER_FACE);
        out[n++] = plate(way, 1, 15, TEX_OBSERVER);
        out[n++] = plate(way_across(way), 0, 1, SPRITE + (b - S_OBSERVER >= 6 ? SPR_OBSERVER_ON : SPR_OBSERVER_BACK));
    } else if (shape_dispenser(b)) {
        const int way = (b - S_DISPENSER) % 6;
        out[n++] = plate(way, 0, 1, SPRITE + (shape_dropper(b) ? SPR_DROPPER : SPR_DISPENSER));
        out[n++] = plate(way, 1, 16, TEX_COBBLE);
    } else if (shape_compare(b)) {
        const int k = b - S_COMPARE, side = k & 3, lit = SPRITE + SPR_SPARK_TORCH, dull = SPRITE + SPR_SPARK_TORCH_OFF;
        const int dx = SIDE_STEP[side][0], dz = SIDE_STEP[side][1];
        out[n++] = box(0, 0, 0, 16, 2, 16, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
        for (int i = 0; i < 3; i++) {                 /* two at its back, and a low one where it gives */
            const int f = i < 2 ? -4 : 5, a = i < 2 ? 3 - 6 * i : 0, x = 7 + f * dx + a * dz, z = 7 + f * dz + a * dx, high = i < 2 ? 7 : 5;
            const int t = (i < 2 ? k & 8 : k & 4) ? lit : dull;
            out[n] = box(x, 2, z, x + 2, high, z + 2, t, t, t);
            out[n].shift[0] = (int8_t)(7 - x), out[n].shift[1] = (int8_t)(10 - high), out[n].shift[2] = (int8_t)(7 - z);
            n++;
        }
    } else if (shape_twin(b)) {
        const int other = (b - S_TWIN) & 3, axis = other < SIDE_N ? 0 : 2;
        out[n] = box(1, 0, 1, 15, 14, 15, TEX_CHEST_TOP, TEX_CHEST_SIDE, TEX_CHEST_TOP);
        if (other & 1)
            out[n].hi[axis] = 16;
        else
            out[n].lo[axis] = 0;
        out[n++].hide = (uint8_t)(1 << (2 * axis + (other & 1)));
        out[n++] = against(twin_looks(b), 1, other & 1 ? 15 : 0, other & 1 ? 16 : 1, 7, 11, TEX_IRON_BLOCK);
    } else if (shape_sea(b)) {
        return crossed(b >= S_CORAL ? SPR_CORAL_0 + b - S_CORAL : SPR_SEAGRASS + b - S_SEA, out);
    }
    return n;
}

int shape_parts(Block b, int joins, ShapePart *out)
{
    int n = 0;
    if (b >= S_NEW && !shape_slab(b) && !shape_stairs(b))
        return new_parts(b, joins, out);
    if (shape_block(b))
        return block_parts(b, joins, out);
    if (b == S_PANE)
        return pane_parts(joins, out);
    if (b == S_LAYER) {
        out[0] = box(0, 0, 0, 16, 2, 16, TEX_SNOW, TEX_SNOW, TEX_SNOW);
        return 1;
    }
    if (shape_wild(b))
        return crossed(SPR_FERN + b - S_WILD, out);
    if (shape_torch(b)) {
        const int t = SPRITE + SPR_TORCH;
        if (b == S_TORCH) {
            out[n++] = box(7, 0, 7, 9, 10, 9, t, t, t);
            out[n++] = sheet(PART_X, 8, SPR_FLAME), out[n++] = sheet(PART_Z, 8, SPR_FLAME);
        } else {                                      /* on a wall: out from it, and higher */
            const int side = b - S_TORCH - 1, dx = SIDE_STEP[side][0], dz = SIDE_STEP[side][1];
            const int x = 7 + 5 * dx, z = 7 + 5 * dz;
            ShapePart p = box(x, 3, z, x + 2, 13, z + 2, t, t, t);
            p.shift[0] = (int8_t)(-5 * dx), p.shift[1] = -3, p.shift[2] = (int8_t)(-5 * dz);
            out[n++] = p;
            for (int k = PART_X; k <= PART_Z; k++) {
                ShapePart f = sheet(k, k == PART_X ? x + 1 : z + 1, SPR_FLAME);
                f.lo[1] = 3, f.hi[1] = 16;
                f.shift[0] = p.shift[0], f.shift[1] = p.shift[1], f.shift[2] = p.shift[2];
                if (k == PART_X)
                    f.lo[2] = (int8_t)(z - 4), f.hi[2] = (int8_t)(z + 6);
                else
                    f.lo[0] = (int8_t)(x - 4), f.hi[0] = (int8_t)(x + 6);
                out[n++] = f;
            }
            out[n++] = against(side, 2, 7, 9, 4, 6, TEX_DARK_PLANKS);        /* what holds it */
        }
    } else if (shape_ladder(b)) {
        const int side = b - S_LADDER;
        out[n++] = sheet(side < SIDE_N ? PART_X : PART_Z, side & 1 ? 15 : 1, SPR_LADDER);
    } else if (shape_door(b)) {
        out[n] = against((b - S_DOOR) & 3, 3, 0, 16, 0, 16, (b - S_DOOR) & 4 ? TEX_DOOR_TOP : TEX_DOOR);
        out[n].tex[0] = out[n].tex[2] = TEX_PLANKS;
        n++;
    } else if (shape_bed(b)) {
        const int dir = (b - S_BED) & 3, head = (b - S_BED) & 4;
        return bed_parts(dir, head, SPR_BED_HEAD, SPR_BED_SIDE_HEAD, out);
    } else if (b == S_FENCE) {
        out[n++] = box(6, 0, 6, 10, 16, 10, TEX_PLANKS, TEX_PLANKS, TEX_PLANKS);
        for (int side = 0; side < 4; side++)
            if (joins >> side & 1)
                for (int y = 6; y <= 12; y += 6) {
                    const int lo = side & 1 ? 10 : 0;
                    out[n++] = side < SIDE_N ? box(lo, y, 7, lo + 6, y + 3, 9, TEX_PLANKS, TEX_PLANKS, TEX_PLANKS)
                                             : box(7, y, lo, 9, y + 3, lo + 6, TEX_PLANKS, TEX_PLANKS, TEX_PLANKS);
                }
    } else if (shape_slab(b)) {
        const uint8_t *const t = BLOCK_TEX[shape_like(b)];
        const int up = slab_up(b) ? 8 : 0;
        out[n++] = box(0, up, 0, 16, up + 8, 16, t[0], t[1], t[2]);
    } else if (shape_stairs(b)) {
        return stairs_parts(b, joins, out);
    } else if (shape_wheat(b)) {
        const int s = SPR_WHEAT_0 + b - S_WHEAT;
        out[n++] = sheet(PART_X, 4, s), out[n++] = sheet(PART_X, 12, s);
        out[n++] = sheet(PART_Z, 4, s), out[n++] = sheet(PART_Z, 12, s);
    } else if (shape_sapling(b)) {
        const int s = SPR_SAPLING_BROAD + b - S_SAPLING;
        out[n++] = sheet(PART_D1, 0, s), out[n++] = sheet(PART_D2, 0, s);
    } else if (shape_plant(b)) {
        const int s = SPR_FLOWER_RED + b - S_PLANT;
        out[n++] = sheet(PART_D1, 0, s), out[n++] = sheet(PART_D2, 0, s);
    } else if (shape_wire(b)) {
        const int t = b > S_WIRE ? TEX_SPARK_BLOCK : TEX_WIRE_OFF;
        if (joins == 3)                               /* straight on */
            out[n++] = box(0, 0, 7, 16, 1, 9, t, t, t);
        else if (joins == 12)
            out[n++] = box(7, 0, 0, 9, 1, 16, t, t, t);
        else {
            out[n++] = box(6, 0, 6, 10, 1, 10, t, t, t);
            for (int side = 0; side < 4; side++)
                if (joins >> side & 1) {
                    const int lo = side & 1 ? 10 : 0;
                    out[n++] = side < SIDE_N ? box(lo, 0, 7, lo + 6, 1, 9, t, t, t) : box(7, 0, lo, 9, 1, lo + 6, t, t, t);
                }
        }
    } else if (shape_lever(b)) {
        const int at = (b - S_LEVER) % 5, on = b - S_LEVER >= 5;
        if (!at) {
            out[n++] = box(5, 0, 4, 11, 3, 12, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
            out[n++] = box(7, 3, on ? 9 : 5, 9, 9, on ? 11 : 7, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
            out[n++] = box(7, 9, on ? 11 : 3, 9, 11, on ? 13 : 5, TEX_SPARK_BLOCK, TEX_SPARK_BLOCK, TEX_SPARK_BLOCK);
        } else {
            out[n++] = against(at - 1, 3, 5, 11, 4, 12, TEX_COBBLE);
            const int y = on ? 4 : 10, dx = SIDE_STEP[at - 1][0], dz = SIDE_STEP[at - 1][1], x = 7 + 2 * dx, z = 7 + 2 * dz;
            out[n++] = box(x, y, z, x + 2, y + 3, z + 2, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
            out[n++] = box(x - 2 * dx, on ? 2 : 13, z - 2 * dz, x - 2 * dx + 2, on ? 4 : 15, z - 2 * dz + 2,
                           TEX_SPARK_BLOCK, TEX_SPARK_BLOCK, TEX_SPARK_BLOCK);
        }
    } else if (shape_button(b)) {
        out[n++] = against((b - S_BUTTON) & 3, (b - S_BUTTON) & 4 ? 1 : 2, 5, 11, 6, 10, TEX_STONE);
    } else if (shape_plate(b)) {
        out[n++] = box(1, 0, 1, 15, b > S_PLATE ? 1 : 2, 15, TEX_STONE, TEX_STONE, TEX_STONE);
    } else if (shape_spark_torch(b)) {
        const int at = (b - S_SPARK_TORCH) % 5, t = SPRITE + (b - S_SPARK_TORCH >= 5 ? SPR_SPARK_TORCH_OFF : SPR_SPARK_TORCH);
        const int dx = at ? SIDE_STEP[at - 1][0] : 0, dz = at ? SIDE_STEP[at - 1][1] : 0, y = at ? 3 : 0;
        out[n] = box(7 + 5 * dx, y, 7 + 5 * dz, 9 + 5 * dx, y + 10, 9 + 5 * dz, t, t, t);
        out[n].shift[0] = (int8_t)(-5 * dx), out[n].shift[1] = (int8_t)-y, out[n].shift[2] = (int8_t)(-5 * dz);
        n++;
    } else if (shape_repeater(b)) {
        const int side = (b - S_REPEATER) & 3, t = SPRITE + (b - S_REPEATER >= 4 ? SPR_SPARK_TORCH : SPR_SPARK_TORCH_OFF);
        const int l = b - S_REPEATER >= 4 ? TEX_SPARK_BLOCK : TEX_WIRE_OFF;
        out[n++] = box(0, 0, 0, 16, 2, 16, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
        out[n++] = side < SIDE_N ? box(5, 2, 7, 11, 3, 9, l, l, l) : box(7, 2, 5, 9, 3, 11, l, l, l);
        for (int k = -4; k <= 4; k += 8) {            /* two little torches; the shift keeps their heads on */
            const int x = 7 + k * SIDE_STEP[side][0], z = 7 + k * SIDE_STEP[side][1];
            out[n] = box(x, 2, z, x + 2, 7, z + 2, t, t, t);
            out[n].shift[0] = (int8_t)(7 - x), out[n].shift[1] = 3, out[n].shift[2] = (int8_t)(7 - z);
            n++;
        }
    } else if (shape_piston(b)) {
        const int way = piston_way(b), out_ = piston_out(b), face = piston_sticky(b) ? TEX_STICKY_FACE : TEX_PISTON_FACE;
        if (way == DIR_UP) {
            out[n++] = box(0, 0, 0, 16, 12, 16, TEX_COBBLE, TEX_PISTON_SIDE, TEX_COBBLE);
            if (!out_)
                out[n++] = box(0, 12, 0, 16, 16, 16, face, TEX_PISTON_SIDE, TEX_COBBLE);
        } else {
            out[n++] = against(side_across(way), 12, 0, 16, 0, 16, TEX_COBBLE);
            if (!out_)
                out[n++] = against(way, 4, 0, 16, 0, 16, face);
        }
    } else if (shape_head(b)) {
        const int way = piston_way(b);
        if (way == DIR_UP) {
            out[n++] = box(0, 12, 0, 16, 16, 16, TEX_PISTON_FACE, TEX_PISTON_SIDE, TEX_PISTON_FACE);
            out[n++] = box(6, 0, 6, 10, 12, 10, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
        } else {
            out[n++] = against(way, 4, 0, 16, 0, 16, TEX_PISTON_FACE);
            out[n++] = against(side_across(way), 12, 6, 10, 6, 10, TEX_DARK_PLANKS);
        }
    } else if (shape_drip(b)) {
        return crossed(SPR_DRIP_TIP + b - S_DRIP, out);
    } else if (shape_vine(b)) {
        return crossed(SPR_VINE + b - S_VINE, out);
    } else if (b == S_ROOTS || b == S_WEB) {
        return crossed(b == S_WEB ? SPR_WEB : SPR_ROOTS, out);
    } else if (b == S_CARPET) {
        out[n++] = box(0, 0, 0, 16, 1, 16, TEX_MOSS, TEX_MOSS, TEX_MOSS);
    } else if (shape_flow(b)) {                       /* (render.c draws them its own way) */
        const int t = BLOCK_TEX[liquid_source(liquid_kind(b))][0];
        out[n++] = box(0, 0, 0, 16, 2 * liquid_high(b), 16, t, t, t);
    } else if (shape_rail(b)) {
        const RailWay a = rail_way(b);
        static const uint8_t BEND[4] = {SIDE_N, SIDE_E, SIDE_W, SIDE_S};     /* (drawn from west to north) */
        const int bend = a.end[1] != side_across(a.end[0]);
        const int t = SPRITE + (shape_power_rail(b) ? b >= S_POWER_RAIL + 6 ? SPR_RAIL_POWER_ON : SPR_RAIL_POWER : bend ? SPR_RAIL_BEND : SPR_RAIL);
        out[n] = box(0, 0, 0, 16, a.up < 0 ? 1 : 16, 16, t, t, t);
        out[n].turn = bend ? BEND[b - S_RAIL_BEND] : a.end[0] == SIDE_N ? SIDE_N : SIDE_E;
        if (a.up >= 0)
            out[n].kind = PART_UP, out[n].turn = (uint8_t)a.up;
        out[n++].hide = 0x3f & ~(1 << 3);             /* its top alone */
    } else if (b == S_BROADLEAF) {
        const int t = SPRITE + SPR_BROADLEAF;
        out[n++] = box(7, 0, 9, 9, 13, 11, TEX_MOSS, TEX_MOSS, TEX_MOSS);
        out[n] = box(0, 13, 0, 16, 14, 16, t, t, t);
        out[n++].hide = 0x33;
    } else if (shape_lichen(b)) {
        const int at = b - S_LICHEN, t = SPRITE + SPR_LICHEN;
        if (at && at < 5) {
            out[n++] = sheet(at - 1 < SIDE_N ? PART_X : PART_Z, (at - 1) & 1 ? 15 : 1, SPR_LICHEN);
        } else {
            out[n] = at ? box(0, 15, 0, 16, 16, 16, t, t, t) : box(0, 0, 0, 16, 1, 16, t, t, t);
            out[n++].hide = 0x3f & ~(1 << (at ? 2 : 3));
        }
    } else if (shape_cluster(b)) {                    /* six crystals out of the rock: where, how thick, how long */
        static const int8_t C[6][4] = {{6, 6, 4, 12}, {2, 8, 3, 8}, {11, 4, 3, 9}, {9, 11, 3, 7}, {4, 2, 3, 6}, {4, 12, 2, 5}};
        const int at = b - S_CLUSTER;
        for (int k = 0; k < 6; k++) {
            const int p = C[k][0], q = C[k][1], s = C[k][2], l = C[k][3];
            out[n++] = !at ? box(p, 0, q, p + s, l, q + s, TEX_GEODE, TEX_GEODE, TEX_GEODE)
                     : at == 5 ? box(p, 16 - l, q, p + s, 16, q + s, TEX_GEODE, TEX_GEODE, TEX_GEODE)
                     : against(at - 1, l, p, p + s, q, q + s, TEX_GEODE);
        }
    } else if (shape_frame(b)) {
        out[n++] = box(0, 0, 0, 16, 13, 16, SPRITE + SPR_FRAME_TOP, SPRITE + SPR_FRAME_SIDE, TEX_PALE_STONE);
        if (b > S_FRAME)
            out[n++] = box(4, 13, 4, 12, 16, 12, SPRITE + SPR_FRAME_EYE, SPRITE + SPR_FRAME_EYE, SPRITE + SPR_FRAME_EYE);
    } else if (b == S_GATE) {
        const int t = SPRITE + SPR_GATE;
        out[n] = box(0, 11, 0, 16, 12, 16, t, t, t);
        out[n++].hide = 0x33;
    } else if (b == S_EGG) {
        static const int8_t E[5][3] = {{3, 0, 2}, {1, 2, 8}, {2, 8, 12}, {4, 12, 15}, {6, 15, 16}};
        const int t = SPRITE + SPR_EGG;
        for (int k = 0; k < 5; k++)
            out[n++] = box(E[k][0], E[k][1], E[k][0], 16 - E[k][0], E[k][2], 16 - E[k][0], t, t, t);
    } else if (shape_wart(b)) {
        const int s = SPR_WART_0 + b - S_WART;
        out[n++] = sheet(PART_X, 4, s), out[n++] = sheet(PART_X, 12, s), out[n++] = sheet(PART_Z, 4, s), out[n++] = sheet(PART_Z, 12, s);
    } else if (shape_brewer(b)) {                  /* a rod on three stones, and an arm out from it for each bottle */
        const int rod = SPRITE + SPR_BREWER;
        out[n++] = box(7, 0, 7, 9, 14, 9, rod, rod, rod);
        out[n++] = box(9, 0, 5, 15, 2, 11, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
        out[n++] = box(1, 0, 1, 7, 2, 7, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
        out[n++] = box(1, 0, 9, 7, 2, 15, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
        for (int k = 0; k < 3; k++) {
            const int s = (b - S_BREWER) >> k & 1 ? SPR_BREWER_FULL : SPR_BREWER;
            out[n] = sheet(k ? PART_X : PART_Z, k ? 4 : 8, s);
            if (!k)
                out[n].lo[0] = 9;
            else if (k == 1)
                out[n].hi[2] = 7;
            else
                out[n].lo[2] = 9;
            n++;
        }
    } else if (shape_portal(b)) {
        out[n++] = sheet(b > S_PORTAL ? PART_X : PART_Z, 8, SPR_PORTAL);
    }
    return n;
}

const uint32_t *block_tex_bits(Block b)
{
    static uint32_t bits[S_END][TEX_WORDS], known[S_END / 32 + 1];
    _Static_assert(TEX_COUNT <= TEX_WORDS * 32, "a bit for each texture");
    b = block_plain(b);
    if (b >= S_END)
        b = B_AIR;
    if (known[b >> 5] >> (b & 31) & 1)
        return bits[b];
    known[b >> 5] |= 1u << (b & 31);
    for (int k = 0; b && b < B_COUNT && k < 3; k++)
        bits[b][BLOCK_TEX[b][k] >> 5] |= 1u << (BLOCK_TEX[b][k] & 31);
    for (int joins = 0; block_shaped(b) && joins < (shape_banner(b) ? 512 : 64); joins++) {
        ShapePart p[SHAPE_PARTS];
        const int n = shape_parts(b, joins, p);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 3; k++)
                if (p[i].tex[k] < TEX_COUNT)
                    bits[b][p[i].tex[k] >> 5] |= 1u << (p[i].tex[k] & 31);
    }
    return bits[b];
}

static ShapeBox sixteenths(int x0, int y0, int z0, int x1, int y1, int z1)
{
    const ShapeBox s = {{(int8_t)x0, (int8_t)y0, (int8_t)z0}, {(int8_t)x1, (int8_t)y1, (int8_t)z1}};
    return s;
}

static ShapeBox side_box(int side, int deep, int y0, int y1)
{
    const ShapePart p = against(side, deep, 0, 16, y0, y1, 0);
    return sixteenths(p.lo[0], p.lo[1], p.lo[2], p.hi[0], p.hi[1], p.hi[2]);
}

int shape_bumps(Block b, int joins, ShapeBox *out)
{
    int n = 0;
    if (b == B_GLASS || b == B_BELL) {
        out[n++] = sixteenths(0, 0, b == B_BELL ? 4 : 0, 16, 16, b == B_BELL ? 12 : 16);
    } else if (b == B_CHEST) {
        out[n++] = sixteenths(1, 0, 1, 15, 14, 15);
    } else if (b == B_LANTERN) {
        out[n++] = sixteenths(5, 0, 5, 11, 9, 11);
    } else if (b == B_RUNE_TABLE) {
        out[n++] = sixteenths(0, 0, 0, 16, 12, 16);
    } else if (b == S_PANE) {
        ShapePart p[SHAPE_PARTS];
        const int m = pane_parts(joins, p);
        for (int i = 0; i < m; i++)
            out[n++] = sixteenths(p[i].lo[0], 0, p[i].lo[2], p[i].hi[0], 16, p[i].hi[2]);
    } else if (shape_door(b)) {
        out[n++] = side_box((b - S_DOOR) & 3, 3, 0, 16);
    } else if (shape_frame(b) || b == S_EGG) {
        const int e = b == S_EGG;
        out[n++] = sixteenths(e, 0, e, 16 - e, e ? 16 : 13, 16 - e);
    } else if (shape_brewer(b)) {
        out[n++] = sixteenths(1, 0, 1, 15, 2, 15), out[n++] = sixteenths(7, 0, 7, 9, 14, 9);
    } else if (shape_bed(b)) {
        out[n++] = sixteenths(0, 0, 0, 16, 9, 16);
    } else if (b == S_FENCE) {
        out[n++] = sixteenths(6, 0, 6, 10, 24, 10);
        for (int side = 0; side < 4; side++)
            if (joins >> side & 1)
                out[n++] = side < SIDE_N ? sixteenths(side & 1 ? 10 : 0, 0, 6, side & 1 ? 16 : 6, 24, 10)
                                         : sixteenths(6, 0, side & 1 ? 10 : 0, 10, 24, side & 1 ? 16 : 6);
    } else if (shape_slab(b)) {
        const int up = slab_up(b) ? 8 : 0;
        out[n++] = sixteenths(0, up, 0, 16, up + 8, 16);
    } else if (shape_wilds(b)) {
        if (!shape_sprout(b))
            out[n++] = shape_clutch(b) ? sixteenths(1, 0, 3, 15, 7, 15) : sixteenths(0, 0, 0, 16, 16, 16);
    } else if (shape_trove(b)) {
        if (!shape_skull(b))
            out[n++] = shape_vase(b) ? sixteenths(1, 0, 1, 15, 16, 15) : sixteenths(0, 0, 0, 16, 16, 16);
    } else if (b >= S_HOME && b < S_STAND) {
        if (shape_pot(b))
            out[n++] = sixteenths(5, 0, 5, 11, 6, 11);
        else if (b < S_POT)
            out[n++] = sixteenths(0, 0, 0, 16, b == S_CUTTER ? 9 : shape_lectern(b) ? 14 : 16, 16);
    } else if (shape_stand(b)) {
        out[n++] = sixteenths(4, 0, 4, 12, 16, 12);
    } else if (shape_campfire(b) || shape_box(b) || shape_sensor(b) || b == S_BLOOM) {
        out[n++] = b == S_BLOOM ? sixteenths(2, 0, 2, 14, 16, 14) : sixteenths(0, 0, 0, 16, shape_box(b) ? 16 : shape_sensor(b) ? 8 : 7, 16);
    } else if (shape_rug(b)) {
        return 0;
    } else if (shape_sign(b)) {                       /* (you walk through it) */
        return 0;
    } else if (shape_fgate(b)) {
        if (!((b - S_FGATE) & 4))
            out[n++] = ((b - S_FGATE) & 3) >= SIDE_N ? sixteenths(0, 0, 6, 16, 24, 10) : sixteenths(6, 0, 0, 10, 24, 16);
    } else if (shape_hopper(b)) {                     /* (whole but for its bowl) */
        for (int side = 0; side < 4; side++)
            out[n++] = side_box(side, 2, 11, 16);
        out[n++] = sixteenths(0, 4, 0, 16, 11, 16);
    } else if (shape_stairs(b) || b >= S_NEW) {
        ShapePart p[SHAPE_PARTS];
        const int m = shape_parts(b, joins, p), whole = shape_observer(b) || shape_dispenser(b);
        for (int i = 0; i < (whole || shape_compare(b) ? 1 : m) && n < SHAPE_BUMPS; i++)
            out[n++] = whole ? sixteenths(0, 0, 0, 16, 16, 16)
                     : sixteenths(p[i].lo[0], p[i].lo[1], p[i].lo[2], p[i].hi[0], shape_wall(b) ? 24 : p[i].hi[1], p[i].hi[2]);
    } else if (shape_drip(b)) {
        const int thin = b == S_DRIP + DRIP_TIP || b == S_DRIP + DRIP_DOWN_TIP;
        out[n++] = sixteenths(thin ? 5 : 3, 0, thin ? 5 : 3, thin ? 11 : 13, 16, thin ? 11 : 13);
    } else if (shape_piston(b) && !piston_out(b)) {
        out[n++] = sixteenths(0, 0, 0, 16, 16, 16);
    } else if (shape_piston(b) || shape_head(b)) {
        ShapePart p[SHAPE_PARTS];
        const int m = shape_parts(b, 0, p);
        for (int i = 0; i < m; i++)
            out[n++] = sixteenths(p[i].lo[0], p[i].lo[1], p[i].lo[2], p[i].hi[0], p[i].hi[1], p[i].hi[2]);
    }
    return n;
}

void shape_bounds(Block b, int joins, ShapeBox *out)
{
    if (b == B_REEDS || b == B_BERRY_BUSH || b == B_WHEAT || shape_wild(b)) {
        const int low = b == S_WILD + WILD_BLUE || b == S_WILD + WILD_WHITE;
        *out = b == B_WHEAT ? sixteenths(1, 0, 1, 15, 15, 15) : sixteenths(2, 0, 2, 14, low ? 11 : b == B_BERRY_BUSH ? 14 : 16, 14);
        return;
    }
    if (shape_ladder(b)) {
        *out = side_box(b - S_LADDER, 2, 0, 16);
        return;
    }
    if (shape_wheat(b) || shape_wart(b)) {
        *out = sixteenths(1, 0, 1, 15, shape_wart(b) ? 5 + 3 * (b - S_WART) : 5 + 4 * (b - S_WHEAT), 15);
        return;
    }
    if (shape_brewer(b)) {
        *out = sixteenths(1, 0, 1, 15, 14, 15);
        return;
    }
    if (shape_crop(b) || shape_sea(b)) {
        *out = shape_crop(b) && crop_kind(b) < CROP_MELON ? sixteenths(1, 0, 1, 15, 4 + 3 * crop_stage(b), 15)
             : sixteenths(3, 0, 3, 13, shape_crop(b) ? 6 + 3 * crop_stage(b) : b >= S_CORAL || b == S_SEAGRASS ? 13 : 16, 13);
        return;
    }
    if (shape_drip(b) || shape_vine(b) || b == S_WEB || b == S_ROOTS) {
        *out = b == S_WEB ? sixteenths(0, 0, 0, 16, 16, 16) : sixteenths(3, b == S_ROOTS ? 6 : 0, 3, 13, 16, 13);
        return;
    }
    if (shape_rail(b) && rail_way(b).up >= 0) {
        *out = sixteenths(0, 0, 0, 16, 16, 16);
        return;
    }
    if (shape_lichen(b) || shape_rail(b) || b == S_CARPET) {
        const int at = shape_lichen(b) ? b - S_LICHEN : 0;
        *out = !at ? sixteenths(0, 0, 0, 16, 2, 16) : at == 5 ? sixteenths(0, 14, 0, 16, 16, 16) : side_box(at - 1, 2, 0, 16);
        return;
    }
    if (shape_sapling(b) || shape_plant(b) || shape_sprout(b)) {
        *out = sixteenths(3, 0, 3, 13, b == S_SPROUT + SPROUT_LOW ? 5 : shape_plant(b) ? 11 : 13, 13);
        return;
    }
    if (shape_hang(b) || shape_paint(b) || shape_rug(b) || shape_pot(b) || shape_campfire(b)) {
        *out = shape_rug(b) ? sixteenths(0, 0, 0, 16, 1, 16) : shape_pot(b) ? sixteenths(4, 0, 4, 12, b == S_POT ? 6 : 14, 12) : shape_campfire(b) ? sixteenths(0, 0, 0, 16, 8, 16)
             : side_box((b - S_HANG) & 3, shape_hang(b) ? 2 : 1, shape_hang(b) ? 2 : 0, shape_hang(b) ? 14 : 16);
        return;
    }
    ShapePart p[SHAPE_PARTS];
    const int n = shape_parts(b, joins, p);
    *out = sixteenths(16, 16, 16, 0, 0, 0);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) {
            out->lo[k] = p[i].lo[k] < out->lo[k] ? p[i].lo[k] : out->lo[k];
            out->hi[k] = p[i].hi[k] > out->hi[k] ? p[i].hi[k] : out->hi[k];
        }
    if (shape_wire(b)) {
        *out = sixteenths(1, 0, 1, 15, 2, 15);
        return;
    }
    if (shape_torch(b) || shape_spark_torch(b))       /* (a thin thing is hard to aim at) */
        for (int k = 0; k < 3; k += 2)
            out->lo[k] = (int8_t)(out->lo[k] - (out->lo[k] > 1)), out->hi[k] = (int8_t)(out->hi[k] + (out->hi[k] < 15));
}
