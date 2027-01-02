#include "items.h"
#include "animals.h"
#include "trove.h"
#include <string.h>

_Static_assert(B_HELD <= ITEM_FIRST, "blocks and items would share numbers");

static const char *const NAMES[ICON_COUNT] = {
    "Stick", "Coal", "Amber", "Iron", "Copper", "Crystal",
    "Wood Pick", "Stone Pick", "Iron Pick", "Umbrite", "Umbrite Pick",
    "Wood Axe", "Stone Axe", "Iron Axe", "Umbrite Axe",
    "Wood Spade", "Stone Spade", "Iron Spade", "Umbrite Spade",
    "Wood Sword", "Stone Sword", "Iron Sword", "Umbrite Sword",
    "Torch", "Ladder", "Bed", "Fence",
    "Plank Slab", "Cobble Slab", "Brick Slab", "Plank Stairs", "Cobble Stairs", "Brick Stairs",
    "Sapling", "Pine Sapling", "Pale Sapling", "Savanna Sapling", "Rainforest Sapling", "Seeds",
    "Raw Iron", "Raw Copper", "Raw Beef", "Steak", "Raw Pork", "Cooked Pork", "Raw Mutton", "Cooked Mutton",
    "Raw Chicken", "Cooked Chicken", "Bread", "Berries", "Leather", "Feather", "String", "Shears", "Bow", "Arrow",
    "Wood Hoe", "Stone Hoe", "Iron Hoe", "Umbrite Hoe",
    "Leather Helmet", "Leather Coat", "Leather Leggings", "Leather Boots",
    "Copper Helmet", "Copper Coat", "Copper Leggings", "Copper Boots",
    "Iron Helmet", "Iron Coat", "Iron Leggings", "Iron Boots",
    "Umbrite Helmet", "Umbrite Coat", "Umbrite Leggings", "Umbrite Boots",
    "Deep Horn", "Netherglow Crown",
    "Spark Dust", "Lever", "Button", "Plate", "Spark Torch", "Repeater", "Piston", "Sticky Piston",
    "Gold", "Raw Gold", "Quartz", "Bucket", "Water Bucket", "Lava Bucket", "Milk Bucket", "Flint and Steel", "Blast Powder",
    "Slimeball", "Bones", "Ember Rod",
    "Red Flower", "Yellow Flower", "Grass Tuft", "Brown Toadstool", "Red Toadstool", "Dead Bush",
    "Blossom Sapling", "Dark Sapling",
    "Toadstool Stew", "Apple", "Golden Apple", "Pumpkin Pie", "Melon Slice",
    "Boat", "Map", "Compass", "Fishing Rod", "Raw Fish", "Cooked Fish", "Treasure Map",
    "Pointed Dripstone", "Glow Berries", "Moss Carpet", "Geode Shard", "Crystal Cluster", "Cobweb", "Rail", "Broadleaf",
    "Glow Lichen", "Hanging Roots",
    "Minecart", "Powered Rail",
    "Wraith Pearl", "Seeker's Eye", "Gate Frame", "Wings", "Dragon Egg",
    "Glass Bottle", "Ember Wart", "Ember Powder", "Drifter Tear", "Magma Cream", "Spider Eye", "Fermented Eye", "Sugar", "Glint Melon", "Glow Dust",
    "Pufferfish", "Tumbler's Foot", "Wing Membrane", "Brewing Stand", "Shield", "Crossbow", "Loaded Crossbow",
    "Water Bottle", "Bitter Brew", "Healing Potion", "Harming Potion", "Regeneration", "Poison", "Swiftness", "Slowness",
    "Strength", "Weakness", "Fire Resistance", "Night Sight", "Water Breathing", "Leaping", "Slow Falling", "Invisibility",
    "Splash Water", "Splash Bitter Brew", "Splash Healing", "Splash Harming", "Splash Regeneration", "Splash Poison", "Splash Swiftness", "Splash Slowness",
    "Splash Strength", "Splash Weakness", "Splash Fire Resistance", "Splash Night Sight", "Splash Water Breathing", "Splash Leaping", "Splash Slow Falling", "Splash Invisibility",
    "Dark Slab", "Savanna Slab", "Pale Slab", "Rainforest Slab", "Stone Slab", "Stone Brick Slab", "Mossy Slab",
    "Sandstone Slab", "Polished Slab", "Slate Brick Slab", "Slate Tile Slab", "Ember Brick Slab", "Quartz Slab", "Violet Slab",
    "Dark Stairs", "Savanna Stairs", "Pale Stairs", "Rainforest Stairs", "Stone Stairs", "Stone Brick Stairs", "Mossy Stairs",
    "Sandstone Stairs", "Polished Stairs", "Slate Brick Stairs", "Slate Tile Stairs", "Ember Brick Stairs", "Quartz Stairs", "Violet Stairs",
    "Trapdoor", "Fence Gate", "Cobble Wall", "Mossy Wall", "Brick Wall", "Stone Brick Wall", "Sandstone Wall", "Slate Brick Wall", "Ember Brick Wall",
    "Sign", "Anvil", "Chipped Anvil", "Damaged Anvil", "Book", "Rune Book",
    "Carrot", "Potato", "Baked Potato", "Melon Seeds", "Pumpkin Seeds",
    "Hopper", "Observer", "Comparator", "Dispenser", "Dropper",
    "Seagrass", "Kelp", "Dried Kelp", "Raw Salmon", "Cooked Salmon", "Blue Coral", "Pink Coral", "Purple Coral", "Red Coral", "Yellow Coral",
    "Saddle", "Iron Horse Armour", "Golden Horse Armour", "Umbrite Horse Armour", "Lead", "Life Charm",
    "Golden Helmet", "Emberite Scrap", "Emberite", "Emberite Pattern",
    "Emberite Pick", "Emberite Axe", "Emberite Spade", "Emberite Sword", "Emberite Hoe",
    "Emberite Helmet", "Emberite Coat", "Emberite Leggings", "Emberite Boots",
    "Trident", "Sea Shard", "Sea Crystals", "Temple Map",
    "Scute", "Wolf Armour",
    "Composter", "Lectern", "Smithing Table", "Mapping Table", "Fletching Table", "Stonecutter", "Smoker", "Flower Pot", "Item Frame", "Painting",
    "White Banner", "Red Banner", "Yellow Banner", "Blue Banner", "Green Banner", "Black Banner", "Armour Stand", "Campfire",
    "White Bed", "Red Bed", "Yellow Bed", "Blue Bed", "Black Bed",
    "White Carpet", "Red Carpet", "Yellow Carpet", "Blue Carpet", "Green Carpet", "Black Carpet",
    "Void Bloom", "Void Fruit", "Popped Void Fruit", "Void Rod", "Lurker Shell",
    "Lurker Box", "Red Lurker Box", "Yellow Lurker Box", "Blue Lurker Box", "Green Lurker Box", "Black Lurker Box",
    "Murk Sensor", "Echo Shard", "Last Compass",
    "Dark Skull", "Night Star", "Beacon", "Brush", "Painted Pot",
    "Fox Sherd", "Sun Sherd", "Wave Sherd", "Blade Sherd", "Skull Sherd", "Wheat Sherd", "Eye Sherd", "Peak Sherd",
    "Trial Key", "Gale Rod", "Wind Charge", "Heavy Core", "Mace", "Mansion Map",
    "Gnarl Heart", "Resin", "Honeycomb", "Honey Bottle", "Beehive", "Bee Nest", "Shellback Egg", "Rocket", "Spyglass",
    "Ember Fungus", "Blue Fungus", "Fungus Rod", "Rocket Crossbow",
};
_Static_assert((int)I_LATE_END <= (int)I_CUBES_2, "the things run into the later cubes");
_Static_assert((int)I_CUBES_2_END <= (int)I_NEW, "the later cubes run into the things of 3.0");
_Static_assert((int)I_END < (int)RG_ANY_LOG, "items and groups would share numbers");
_Static_assert(sizeof(Slot) == 8, "a slot has padding (slots are compared as bytes)");

int item_valid(int i)
{
    return (i > B_AIR && i < B_HELD && !block_liquid((Block)i) && i != B_DOOR_TOP && i != B_FURNACE_LIT &&
            i != B_SOIL && i != B_WET_SOIL) || (i >= ITEM_FIRST && i < I_LATE_END) || (i >= I_CUBES_2 && i < I_CUBES_2_END && item_cube(i) != B_VOID) ||
           (i >= I_NEW && i < I_NEW_END);
}

const char *item_name(int i)
{
    if (item_is_block(i))
        return BLOCK_NAMES[item_cube(i)];
    if (ICON_OF(i) >= 0)
        return NAMES[ICON_OF(i)];
    return i >= I_MORE && i < I_LATE ? shape_name((Block)item_shape(i)) : "";
}

int item_tool(int item, int *level)
{
    if (item >= I_WOOD_AXE && item <= I_UMBRITE_SWORD) {
        *level = (item - I_WOOD_AXE) % 4 + 1;
        return item < I_WOOD_SPADE ? TOOL_AXE : item < I_WOOD_SWORD ? TOOL_SPADE : TOOL_SWORD;
    }
    if (item >= I_WOOD_HOE && item <= I_UMBRITE_HOE) {
        *level = item - I_WOOD_HOE + 1;
        return TOOL_HOE;
    }
    if (item >= I_FORGED && item < I_CLAD) {
        static const uint8_t KIND[5] = {TOOL_PICK, TOOL_AXE, TOOL_SPADE, TOOL_SWORD, TOOL_HOE};
        *level = 5;
        return KIND[item - I_FORGED];
    }
    *level = item_pick(item);
    return *level ? TOOL_PICK : TOOL_NONE;
}

int item_blow(int item)
{
    static const uint8_t POINTS[][6] = {{1, 1, 1, 1, 1, 1}, {1, 2, 3, 4, 5, 6}, {1, 7, 9, 9, 9, 10}, {1, 3, 4, 5, 6, 7}, {1, 4, 5, 6, 7, 8},
                                         {1, 1, 1, 1, 1, 1}};
    int level;
    if (item == I_TRIDENT)
        return 9;
    if (item == I_MACE)
        return 6;
    const int tool = item_tool(item, &level);
    return POINTS[tool][level];
}

int item_blow_ms(int item)
{
    static const uint16_t MS[][6] = {{500, 0, 0, 0, 0, 0}, {0, 833, 833, 833, 833, 833}, {0, 1250, 1250, 1111, 1000, 1000}, {0, 1000, 1000, 1000, 1000, 1000},
                                     {0, 625, 625, 625, 625, 625}, {0, 1000, 500, 500, 500, 500}};
    int level;
    if (item == I_TRIDENT)
        return 909;
    if (item == I_MACE)
        return 1667;
    const int tool = item_tool(item, &level);
    return MS[tool][level];
}

int item_stack(int i)
{
    return i == I_BUCKET || i == I_HONEY ? 16 : item_life(i) || item_leaves(i) || i == I_BED || i == I_HORN || i == I_CROWN || i == I_STEW ||
           i == I_BOAT || i == I_MAP || i == I_TREASURE_MAP || i == I_RUNE_BOOK || item_potion(i) || (i >= I_SADDLE && i < I_LEAD) || i == I_CHARM || i == I_SEA_MAP ||
           (i >= I_BED_2 && i < I_RUG) || (i >= I_BOX && i < I_SENSOR) || i == I_LAST_COMPASS || i == I_VASE || i == I_MANSION_MAP || i == I_SPYGLASS ? 1 : i == I_PEARL || i == I_HONEY || i == I_SIGN || (i >= I_BANNER && i <= I_STAND) ? 16 : STACK_MAX;
}

int item_leaves(int i) { return i >= I_WATER_BUCKET && i <= I_MILK_BUCKET ? I_BUCKET : (item_potion(i) && !item_splash(i)) || i == I_HONEY ? I_BOTTLE : 0; }

static int home_shape(int i)
{
    if (i >= I_WILDS)
        return i == I_HEART ? S_GNARL : i == I_HIVE ? S_HIVE : i == I_NEST ? S_HIVE + HIVES : i == I_CLUTCH ? S_CLUTCH
             : i == I_EMBER_FUNGUS ? S_SPROUT + SPROUT_EMBER_FUNGUS : i == I_BLUE_FUNGUS ? S_SPROUT + SPROUT_BLUE_FUNGUS : 0;
    if (i >= I_TROVE)
        return i == I_SKULL ? S_SKULL : i == I_BEACON ? S_BEACON : i == I_VASE ? S_VASE : 0;
    return i == I_COMPOSTER ? S_COMPOSTER : i == I_LECTERN ? S_LECTERN : i < I_SMOKER ? S_SMITHING + i - I_SMITHING : i == I_SMOKER ? S_SMOKER : i == I_POT ? S_POT
         : i == I_HANG ? S_HANG : i == I_PAINTING ? S_PAINT : i < I_STAND ? S_BANNER : i == I_STAND ? S_STAND : i == I_CAMPFIRE ? S_CAMPFIRE
         : i < I_RUG ? S_BED_2 + 8 * (i - I_BED_2) : i < I_BLOOM ? S_RUG + i - I_RUG : i == I_BLOOM ? S_BLOOM : i == I_VOID_ROD ? S_ROD
         : i >= I_BOX && i < I_SENSOR ? S_BOX + i - I_BOX : i == I_SENSOR ? S_SENSOR : 0;
}

static int new_shape(int i)
{
    if (i >= I_COMPOSTER)
        return home_shape(i);
    return i < I_STAIRS_2 ? slab_of(i - I_SLAB_2 + MATS_1, 0) : i < I_TRAP ? stairs_of(i - I_STAIRS_2 + MATS_1, 0, 0)
         : i == I_TRAP ? S_TRAP : i == I_FGATE ? S_FGATE : i < I_SIGN ? S_WALL + i - I_WALL : i == I_SIGN ? S_SIGN
         : i < I_BOOK ? S_ANVIL + i - I_ANVIL : i == I_CARROT ? S_CROP + CROP_STAGES * CROP_CARROT : i == I_POTATO ? S_CROP + CROP_STAGES * CROP_POTATO
         : i == I_MELON_SEEDS ? S_CROP + CROP_STAGES * CROP_MELON : i == I_PUMPKIN_SEEDS ? S_CROP + CROP_STAGES * CROP_PUMPKIN
         : i == I_HOPPER ? S_HOPPER : i == I_OBSERVER ? S_OBSERVER : i == I_COMPARATOR ? S_COMPARE : i == I_DISPENSER ? S_DISPENSER
         : i == I_DROPPER ? S_DROPPER : i == I_SEAGRASS ? S_SEAGRASS : i == I_KELP ? S_KELP_TOP : i >= I_CORAL && i < I_SADDLE ? S_CORAL + i - I_CORAL : 0;
}

int item_shape(int i)
{
    if (i >= I_NEW)
        return new_shape(i);
    return i == I_TORCH ? S_TORCH : i == I_LADDER ? S_LADDER : i == I_BED ? S_BED : i == I_FENCE ? S_FENCE
         : i == B_DOOR ? S_DOOR : i == I_SEEDS ? S_WHEAT
         : i >= I_SLAB && i < I_STAIRS ? S_SLAB + i - I_SLAB
         : i >= I_STAIRS && i < I_SAPLING ? S_STAIRS + 4 * (i - I_STAIRS)
         : i >= I_SAPLING && i < I_SEEDS ? S_SAPLING + i - I_SAPLING
         : i == I_BLOSSOM_SAPLING ? S_SAPLING + SAP_BLOSSOM : i == I_DARK_SAPLING ? S_SAPLING + SAP_DARK
         : i >= I_PLANT && i < I_PLANT + PLANTS ? S_PLANT + i - I_PLANT
         : i == I_SPARK_DUST ? S_WIRE : i == I_LEVER ? S_LEVER : i == I_BUTTON ? S_BUTTON : i == I_PLATE ? S_PLATE
         : i == I_SPARK_TORCH ? S_SPARK_TORCH : i == I_REPEATER ? S_REPEATER : i == I_PISTON ? S_PISTON
         : i == I_STICKY_PISTON ? S_PISTON + 10 : i == I_BLUE_FLOWER ? S_WILD + WILD_BLUE
         : i == I_WHITE_FLOWER ? S_WILD + WILD_WHITE : i == I_PANE ? S_PANE
         : i == I_DRIP ? S_DRIP : i == I_GLOW_BERRIES ? S_VINE : i == I_MOSS_CARPET ? S_CARPET : i == I_CLUSTER ? S_CLUSTER
         : i == I_WEB ? S_WEB : i == I_RAIL ? S_RAIL : i == I_POWER_RAIL ? S_POWER_RAIL : i == I_BROADLEAF ? S_BROADLEAF : i == I_LICHEN ? S_LICHEN
         : i == I_ROOTS ? S_ROOTS : i == I_FRAME ? S_FRAME : i == I_EGG ? S_EGG : i == I_WART ? S_WART : i == I_BREWER ? S_BREWER : 0;
}

int item_food(int i)
{
    switch (i) {
    case I_BEEF: case I_PORK: return 3;
    case I_MUTTON: case I_CHICKEN: case I_BERRIES: case I_GLOW_BERRIES: return 2;
    case I_COOKED_BEEF: case I_COOKED_PORK: return 8;
    case I_COOKED_MUTTON: case I_COOKED_CHICKEN: return 6;
    case I_BREAD: return 5;
    case I_STEW: return 6;
    case I_APPLE: case I_GOLD_APPLE: return 4;
    case I_PIE: return 8;
    case I_MELON_SLICE: case I_FISH: case I_SPIDER_EYE: return 2;
    case I_PUFFER: case I_POTATO: case I_DRIED_KELP: return 1;
    case I_CARROT: return 3;
    case I_VOID_FRUIT: return 4;
    case I_SALMON: return 2;
    case I_HONEY: return 6;
    case I_COOKED_SALMON: return 6;
    case I_BAKED_POTATO:
    case I_COOKED_FISH: return 5;
    default: return 0;
    }
}

int item_sates(int i)
{
    switch (i) {
    case I_BEEF: case I_PORK: return 1800;
    case I_MUTTON: case I_CHICKEN: return 1200;
    case I_BERRIES: case I_GLOW_BERRIES: return 400;
    case I_COOKED_BEEF: case I_COOKED_PORK: return 12800;
    case I_COOKED_MUTTON: return 9600;
    case I_COOKED_CHICKEN: return 7200;
    case I_BREAD: return 6000;
    case I_STEW: return 7200;
    case I_APPLE: return 2400;
    case I_GOLD_APPLE: return 9600;
    case I_PIE: return 4800;
    case I_MELON_SLICE: return 1200;
    case I_FISH: case I_PUFFER: return 400;
    case I_POTATO: case I_DRIED_KELP: return 600;
    case I_CARROT: return 3600;
    case I_VOID_FRUIT: return 2400;
    case I_SALMON: return 400;
    case I_HONEY: return 1200;
    case I_COOKED_SALMON: return 9600;
    case I_BAKED_POTATO: return 6000;
    case I_SPIDER_EYE: return 3200;
    case I_COOKED_FISH: return 6000;
    default: return 0;
    }
}

int item_worn(int i) { return i == I_CROWN || i == I_GOLD_HELM ? 1 : i == I_WINGS ? 2 : i >= I_CLAD && i < I_CLAD + 4 ? i - I_CLAD + 1 : i == I_SHIELD || i == I_CHARM ? WORN_ARM + 1 : i >= I_ARMOUR && i < I_ARMOUR + 16 ? (i - I_ARMOUR) % 4 + 1 : 0; }

int item_armour(int i)
{
    static const uint8_t POINTS[16] = {1, 3, 2, 1, 2, 4, 3, 1, 2, 6, 5, 2, 3, 8, 6, 3};
    return i == I_CROWN ? 4 : i == I_GOLD_HELM ? 2 : i >= I_CLAD && i < I_CLAD + 4 ? POINTS[12 + i - I_CLAD] : i == I_WINGS || i == I_SHIELD || i == I_CHARM ? 0 : item_worn(i) ? POINTS[i - I_ARMOUR] : 0;
}

int item_forged(int i)
{
    return i == I_UMBRITE_PICK ? I_FORGED : i == I_UMBRITE_AXE ? I_FORGED + 1 : i == I_UMBRITE_SPADE ? I_FORGED + 2 : i == I_UMBRITE_SWORD ? I_FORGED + 3
         : i == I_UMBRITE_HOE ? I_FORGED + 4 : i >= I_ARMOUR + 12 && i < I_ARMOUR + 16 ? I_CLAD + i - I_ARMOUR - 12 : 0;
}

int item_life(int i)
{
    static const uint16_t TOOLS[6] = {0, 59, 131, 250, 1561, 2031};
    static const uint8_t WORN[4] = {11, 16, 15, 13}, OF[4] = {5, 11, 15, 33};
    int level;
    if (item_tool(i, &level))
        return TOOLS[level];
    if (i == I_WINGS)
        return 432;
    if (i == I_SHIELD)
        return 336;
    if (i == I_GOLD_HELM)
        return 77;
    if (i == I_TRIDENT)
        return 250;
    if (i == I_MACE)
        return 500;
    if (i == I_BRUSH)
        return 64;
    if (i >= I_CLAD && i < I_CLAD + 4)
        return WORN[i - I_CLAD] * 37;
    if (i == I_CHARM)
        return 0;
    if (item_worn(i) && i != I_CROWN)          /* (the crown lasts for ever) */
        return WORN[(i - I_ARMOUR) % 4] * OF[(i - I_ARMOUR) / 4];
    return i == I_SHEARS ? 238 : i == I_BOW ? 384 : i == I_CROSSBOW || i == I_LOADED || i == I_ROCKET_BOW ? 465 : i == I_FUNGUS_ROD ? 100 : i == I_LIGHTER || i == I_ROD ? 64 : i == I_WOLF_COAT ? WOLF_PLATE : 0;
}

int item_smelted(int i)
{
    switch (i) {
    case I_RAW_IRON: return I_IRON;
    case I_RAW_COPPER: return I_COPPER;
    case I_BEEF: case I_PORK: case I_MUTTON: case I_CHICKEN: case I_FISH: case I_POTATO: case I_KELP: case I_SALMON: return i + 1;
    case B_SAND: case B_RED_SAND: return B_GLASS;
    case B_COBBLE: return B_STONE;
    case ITEM_OF(B_COBBLED_SLATE): return B_SLATE;
    case B_CLAY: return B_CLAY_TILES;
    case B_STONE: return ITEM_OF(B_POLISHED);
    case B_EMBER_ROCK: return B_EMBER_BRICKS;
    case I_RAW_GOLD: return I_GOLD;
    case ITEM_OF(B_EMBERITE_ORE): return I_EMBER_SCRAP;
    case I_VOID_FRUIT: return I_POPPED;
    case ITEM_OF(B_DARK_LOG):
    case B_LOG: case B_PALE_LOG: case B_SAVANNA_LOG: case B_RAIN_LOG: return I_COAL;    /* charcoal */
    default: return 0;
    }
}

int item_burns(int i)
{
    switch (i) {
    case I_COAL: return 80000;
    case ITEM_OF(B_COAL_BLOCK): return 800000;
    case I_LAVA_BUCKET: return 1000000;
    case I_EMBER_ROD: return 120000;
    case ITEM_OF(B_DARK_LOG): case B_PALE_PLANKS: case B_RAIN_PLANKS:
    case B_LOG: case B_PALE_LOG: case B_SAVANNA_LOG: case B_RAIN_LOG: case B_PLANKS: case B_DARK_PLANKS:
    case B_SAVANNA_PLANKS: case B_CHEST: case B_WORKBENCH: case B_BOOKSHELF: case I_STAIRS: case I_FENCE: case I_LADDER: return 15000;
    case I_STAIRS_2: case I_STAIRS_2 + 1: case I_STAIRS_2 + 2: case I_STAIRS_2 + 3: case I_TRAP: case I_FGATE: return 15000;
    case I_SIGN: return 10000;
    case I_COMPOSTER: case I_LECTERN: case I_SMITHING: case I_MAPPING: case I_FLETCHING: return 15000;
    case I_BANNER: case I_BANNER + 1: case I_BANNER + 2: case I_BANNER + 3: case I_BANNER + 4: case I_BANNER + 5: return 15000;
    case I_RUG: case I_RUG + 1: case I_RUG + 2: case I_RUG + 3: case I_RUG + 4: case I_RUG + 5: return 3000;
    case I_SLAB: case I_SLAB_2: case I_SLAB_2 + 1: case I_SLAB_2 + 2: case I_SLAB_2 + 3: return 7500;
    case I_BOAT: return 60000;
    case I_ROD: return 15000;
    case I_STICK: case I_SAPLING: case I_PINE_SAPLING: case I_PALE_SAPLING: case I_SAVANNA_SAPLING:
    case I_RAIN_SAPLING: case I_BLOSSOM_SAPLING: case I_DARK_SAPLING: case I_PLANT + PLANT_DEAD: return 5000;
    default: return 0;
    }
}

int brew_can(int brew, int variant)
{
    const unsigned at_once = 1u << BREW_HEALING | 1u << BREW_HARMING, nothing = 1u << BREW_WATER | 1u << BREW_BITTER;
    const unsigned stronger = at_once | 1u << BREW_REGEN | 1u << BREW_POISON | 1u << BREW_SWIFT | 1u << BREW_SLOW | 1u << BREW_STRENGTH | 1u << BREW_LEAP;
    return variant == BREW_PLAIN || (variant == BREW_LONG ? !((at_once | nothing) >> brew & 1) : variant == BREW_STRONG && (stronger >> brew & 1));
}

int xp_for(int l)
{
    return l <= 16 ? l * (l + 6) : l <= 31 ? (5 * l * l - 81 * l + 720) / 2 : (9 * l * l - 325 * l + 4440) / 2;
}

int xp_level(int xp, int *into, int *of)
{
    int l = 0;
    while (xp_for(l + 1) <= xp)
        l++;
    *into = xp - xp_for(l), *of = xp_for(l + 1) - xp_for(l);
    return l;
}

int slot_wear(Slot *s, int by, uint32_t rnd)
{
    const int life = s->count ? item_life(s->item) : 0;
    if (!life || rnd % (uint32_t)(1 + enchant_level(s->enchant, E_LASTING)))
        return 0;
    if (s->wear + by < life) {
        s->wear = (uint16_t)(s->wear + by);
        return 0;
    }
    memset(s, 0, sizeof *s);
    return 1;
}

/* (a banner's colour: fixtures.h; a composter that is ready, a pot with something in it: home.c lets that fall besides) */
static int drop_home(Block b)
{
    if (b >= S_WILDS)                        /* (the heart's resin: wilds.c) */
        return shape_hive(b) && !hive_wild(b) ? I_HIVE : b == S_SPROUT + SPROUT_BLUE_FUNGUS ? I_BLUE_FUNGUS : b == S_SPROUT + SPROUT_EMBER_FUNGUS ? I_EMBER_FUNGUS : 0;
    if (b >= S_TROVE)                        /* (a pot: trove.c) */
        return shape_skull(b) ? I_SKULL : b == S_BEACON ? I_BEACON : 0;
    return shape_composter(b) ? I_COMPOSTER : shape_lectern(b) ? I_LECTERN : b < S_SMOKER ? I_SMITHING + b - S_SMITHING : shape_smoker(b) ? I_SMOKER : shape_pot(b) ? I_POT
         : shape_hang(b) ? I_HANG : shape_paint(b) ? I_PAINTING : shape_banner(b) ? 0 : shape_stand(b) ? I_STAND : shape_campfire(b) ? I_COAL
         : shape_bed(b) ? I_BED_2 + (b - S_BED_2) / 8 : shape_rug(b) ? I_RUG + b - S_RUG : b == S_STALK ? I_VOID_FRUIT : b == S_BLOOM ? I_BLOOM : shape_rod(b) ? I_VOID_ROD : 0;
}

/* 3.0: building, signs, farms, machines, the sea */
static int drop_new(Block b)
{
    if (b >= S_HOME)
        return drop_home(b);
    return shape_slab(b) ? I_SLAB_2 + slab_mat(b) - MATS_1 : shape_stairs(b) ? stairs_mat(b) < MATS_1 ? I_STAIRS + stairs_mat(b) : I_STAIRS_2 + stairs_mat(b) - MATS_1
         : shape_trap(b) ? I_TRAP : shape_fgate(b) ? I_FGATE : shape_wall(b) ? I_WALL + b - S_WALL : shape_sign(b) ? I_SIGN
         : shape_anvil(b) ? I_ANVIL + (b - S_ANVIL) % 3 : shape_crop(b) ? (const Item[CROPS]){I_CARROT, I_POTATO, I_MELON_SEEDS, I_PUMPKIN_SEEDS}[crop_kind(b)]
         : shape_hopper(b) ? I_HOPPER : shape_observer(b) ? I_OBSERVER : shape_compare(b) ? I_COMPARATOR
         : shape_dispenser(b) ? shape_dropper(b) ? I_DROPPER : I_DISPENSER : shape_twin(b) ? B_CHEST
         : b == S_KELP || b == S_KELP_TOP ? I_KELP : 0;          /* (seagrass: with shears; coral: with Silk) */
}

/* the shaped ones of 2.0, and saplings */
static int drop_small(int block, int x, int y, int z)
{
    const Block b = (Block)block;
    if (shape_wild(b))
        return b == S_WILD + WILD_BLUE ? I_BLUE_FLOWER : b == S_WILD + WILD_WHITE ? I_WHITE_FLOWER
             : ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) >> 7 & 3 ? 0 : I_SEEDS;
    if (b == S_PANE || b == S_LAYER)
        return b == S_PANE ? I_PANE : 0;
    if (b >= S_FRAME)
        return b == S_EGG ? I_EGG : shape_brewer(b) ? I_BREWER : shape_wart(b) ? I_WART : 0;
    if (b >= S_DRIP)
        return shape_drip(b) ? I_DRIP : b == S_VINE + 1 ? I_GLOW_BERRIES : b == S_CARPET ? I_MOSS_CARPET : shape_cluster(b) ? I_SHARD
             : b == S_WEB ? I_STRING : shape_power_rail(b) ? I_POWER_RAIL : shape_rail(b) ? I_RAIL : b == S_BROADLEAF ? I_BROADLEAF : 0;
    if (shape_plant(b)) {
        if (b == S_PLANT + PLANT_TUFT)               /* now and then the seeds in it */
            return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) >> 7 & 3 ? 0 : I_SEEDS;
        return b == S_PLANT + PLANT_DEAD ? I_STICK : I_PLANT + b - S_PLANT;
    }
    return shape_sapling(b) ? (b - S_SAPLING >= SAP_BLOSSOM ? I_BLOSSOM_SAPLING + b - S_SAPLING - SAP_BLOSSOM : I_SAPLING + b - S_SAPLING)
         : shape_wire(b) ? I_SPARK_DUST : shape_lever(b) ? I_LEVER : shape_button(b) ? I_BUTTON : shape_plate(b) ? I_PLATE
         : shape_spark_torch(b) ? I_SPARK_TORCH : shape_repeater(b) ? I_REPEATER
         : shape_piston(b) ? piston_sticky(b) ? I_STICKY_PISTON : I_PISTON : 0;
}

int item_drop(int block, int x, int y, int z)
{
    switch (block) {
    case B_AIR: case B_WATER: case B_GLOWWATER: case B_LAVA: return 0;
    case B_SPARK_ORE: return I_SPARK_DUST;
    case B_GOLD_ORE: return I_RAW_GOLD;
    case B_QUARTZ_ORE: return I_QUARTZ;
    case B_LAMP_LIT: return B_LAMP;
    case B_MELON: return I_MELON_SLICE;
    case B_GLOWROCK: return I_GLOW_DUST;
    case B_MOULD: return B_DIRT;
    case B_EMBER_MOSS: return B_EMBER_ROCK;
    case B_TOAD_CAP: return I_PLANT + ((x ^ z ^ y) & 1 ? PLANT_TOAD_RED : PLANT_TOAD_BROWN);
    case B_UMBRITE_ORE: return I_UMBRITE;
    case B_GLOW_MOSS: return B_CINDER;
    case B_GRASS: case B_DRY_GRASS: case B_PATH: case B_SOIL: case B_WET_SOIL: return B_DIRT;
    case B_DOOR_TOP: return B_DOOR;
    case B_FURNACE_LIT: return B_FURNACE;
    case B_STONE: return B_COBBLE;
    case B_SLATE: return ITEM_OF(B_COBBLED_SLATE);
    case B_SLATE_COAL: return I_COAL;
    case B_SLATE_IRON: return I_RAW_IRON;
    case B_SLATE_COPPER: return I_RAW_COPPER;
    case B_SLATE_GOLD: return I_RAW_GOLD;
    case B_SLATE_SPARK: return I_SPARK_DUST;
    case B_SLATE_AMBER: return I_AMBER;
    case B_CAGE: case B_MURK: case B_VOID: return 0;
    case B_COAL_ORE: return I_COAL;
    case B_AMBER_ORE: return I_AMBER;
    case B_IRON_ORE: return I_RAW_IRON;
    case B_COPPER_ORE: return I_RAW_COPPER;
    case B_CRYSTAL_ORE: return I_CRYSTAL;
    case B_LEAVES: case B_NEEDLES: case B_PALE_LEAVES: case B_SAVANNA_LEAVES:
    case B_RAIN_LEAVES: case B_AMBER_LEAVES: case B_RUST_LEAVES: case B_BLOSSOM_LEAVES: case B_DARK_LEAVES: {
        /* one leaf block in twenty gives a sapling and one in fifty a stick, the same ones every time */
        uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
        h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
        if ((block == B_LEAVES || block == B_DARK_LEAVES) && h % 100 == 7)
            return I_APPLE;
        return h % 50 == 0 ? I_STICK : h % 20 != 1 ? 0 : block == B_BLOSSOM_LEAVES ? I_BLOSSOM_SAPLING
             : block == B_DARK_LEAVES ? I_DARK_SAPLING : block == B_NEEDLES ? I_PINE_SAPLING
             : block == B_PALE_LEAVES ? I_PALE_SAPLING : block == B_SAVANNA_LEAVES ? I_SAVANNA_SAPLING
             : block == B_RAIN_LEAVES ? I_RAIN_SAPLING : I_SAPLING;
    }
    case B_GRAVEL: {                       /* a flint in it, one time in ten */
        uint32_t h = (uint32_t)x * 83492791u ^ (uint32_t)y * 73856093u ^ (uint32_t)z * 19349663u;
        h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
        return h % 10 == 0 ? B_FLINT : B_GRAVEL;
    }
    default:
        if (block >= S_NEW)
            return drop_new((Block)block);
        return !shape_only((Block)block) ? ITEM_OF(block)
             : block == S_FENCE ? I_FENCE : shape_torch((Block)block) ? I_TORCH : shape_ladder((Block)block) ? I_LADDER
             : shape_door((Block)block) ? B_DOOR : shape_bed((Block)block) ? I_BED
             : shape_slab((Block)block) ? I_SLAB + slab_mat((Block)block)
             : shape_stairs((Block)block) ? I_STAIRS + stairs_mat((Block)block)
             : shape_wheat((Block)block) ? I_SEEDS : drop_small(block, x, y, z);
    }
}

int item_drop_most(int block, int *least)
{
    if (shape_cluster((Block)block))
        return *least = 4;
    if (shape_crop((Block)block))
        return crop_kind((Block)block) < CROP_MELON && crop_stage((Block)block) == CROP_STAGES - 1 ? (*least = 2, 5) : (*least = 1);
    if (block == B_GLOWROCK || block == S_WART + WART_STAGES - 1)
        return *least = 2, 4;
    const int spark = block == B_SPARK_ORE || block == B_SLATE_SPARK, copper = block == B_COPPER_ORE || block == B_SLATE_COPPER;
    *least = spark ? 4 : block == B_MELON ? 3 : copper ? 2 : 1;
    return spark || copper ? 5 : block == B_MELON ? 7 : 1;
}

int block_needs(int block)
{
    if (IN_RANGE(block, S_WIRE, S_NEW - S_WIRE) || shape_compare((Block)block))
        return 0;
    if (shape_anvil((Block)block) || shape_hopper((Block)block) || block == S_CUTTER || shape_smoker((Block)block))
        return 1;
    if (block >= S_HOME)
        return 0;
    if (shape_only((Block)block))
        block = shape_like((Block)block);
    switch (block) {
    case B_TUFF_BRICKS: case B_STONE: case B_COBBLE: case B_COAL_ORE: case B_SANDSTONE: case B_BRICKS:
    case B_MOSSY_BRICKS: case B_CHALK: case B_RED_ROCK: case B_OCHRE_ROCK:
    case B_CREAM_ROCK: case B_FLINT: case B_CLAY_TILES:
    case B_CINDER: case B_GLOW_MOSS: case B_BONE: case B_RUIN_BRICKS: case B_RIFT_STONE:
    case B_FURNACE: case B_FURNACE_LIT: case B_BELL: case B_PLASTER:
    case B_BASALT: case B_MARBLE: case B_SLATE: case B_GLOAM: case B_RUNE_TABLE:
    case B_SPARK_BLOCK: case B_EMBER_ROCK: case B_EMBER_BRICKS: case B_QUARTZ_ORE: case B_QUARTZ: case B_COAL_BLOCK:
    case B_EMBER_MOSS: case B_POLISHED: case B_STONE_BRICKS: case B_PALE_STONE: case B_VIOLET:
    case B_SEA_STONE: case B_SEA_BRICKS: case B_SEA_DARK:
    case B_CORAL: case B_CORAL + 1: case B_CORAL + 2: case B_CORAL + 3: case B_CORAL_LAST:
    case B_COBBLED_SLATE: case B_SLATE_BRICKS: case B_SLATE_TILES: case B_SLATE_COAL: case B_DRIPSTONE: case B_GEODE: case B_TUFF: case B_CAGE:
        return 1;
    case B_SLATE_AMBER: case B_SLATE_COPPER: case B_SLATE_IRON:
    case B_AMBER_ORE: case B_COPPER_ORE: case B_IRON_ORE: case B_IRON_BLOCK:
        return 2;
    case B_CRYSTAL_ORE: case B_UMBRITE_ORE: case B_SPARK_ORE: case B_GOLD_ORE: case B_GOLD_BLOCK: case B_CRYSTAL_BLOCK:
    case B_SLATE_SPARK: case B_SLATE_GOLD:
        return 3;
    case B_OBSIDIAN: case B_EMBERITE_ORE:
        return 4;
    default:
        return 0;
    }
}

int item_pick(int item)
{
    return item == I_WOOD_PICK ? 1 : item == I_STONE_PICK ? 2 : item == I_IRON_PICK ? 3
         : item == I_UMBRITE_PICK ? 4 : item == I_FORGED ? 5 : 0;
}

int block_tool(int block)
{
    const int of = block;
    if (block == S_CUTTER || shape_smoker((Block)block))
        return TOOL_PICK;
    if (shape_only((Block)block))
        block = shape_like((Block)block);
    if (block_needs(block) || shape_box((Block)of))
        return TOOL_PICK;
    if (shape_sensor((Block)of))
        return TOOL_HOE;
    if (of >= S_WILDS)
        return shape_gnarl((Block)of) || shape_hive((Block)of) ? TOOL_AXE : TOOL_NONE;
    switch (block) {
    case B_LOG: case B_PALE_LOG: case B_SAVANNA_LOG: case B_RAIN_LOG: case B_PLANKS:
    case B_CHEST: case B_GLOWCAP_STALK: case B_THORN: case B_DARK_PLANKS: case B_SAVANNA_PLANKS:
    case B_DOOR: case B_DOOR_TOP: case B_BOOKSHELF: case B_WORKBENCH: case B_DARK_LOG: case B_PALE_PLANKS: case B_RAIN_PLANKS:
    case B_PUMPKIN: case B_JACK: case B_MELON: case B_TOAD_CAP: case B_TOAD_STEM: case B_EMBER_STALK:
        return TOOL_AXE;
    case B_GRASS: case B_DRY_GRASS: case B_DIRT: case B_SAND: case B_RED_SAND: case B_GRAVEL:
    case B_CLAY: case B_MUD: case B_PEAT: case B_SCREE: case B_SNOW: case B_PACKED_SNOW:
    case B_PATH: case B_SOIL: case B_WET_SOIL: case B_ASH_SAND: case B_MOULD:
        return TOOL_SPADE;
    case B_MOSS: case B_MURK: case B_MURK_HORN:
        return TOOL_HOE;
    default:
        return TOOL_NONE;
    }
}

int block_gives(int block, int held) { return item_pick(held) >= block_needs(block); }

int break_ms_rune(int block, int held, int swift)
{
    const int gives = block_gives(block, held), right = block_tool(block);
    int hard = block == B_OBSIDIAN ? 1000 : BLOCK_HARDNESS[shape_only((Block)block) ? 0 : block];
    if (block >= S_WILDS) {
        const Block b = (Block)block;
        hard = shape_gnarl(b) ? 120 : shape_hive(b) ? hive_wild(b) ? 6 : 12 : shape_clutch(b) ? 10 : 1;
    } else if (block >= S_TROVE) {           /* (nobody breaks a trial's cage or a vault) */
        const Block b = (Block)block;
        hard = shape_skull(b) ? 20 : b == S_BEACON ? 60 : shape_loose(b) ? 5 : shape_vase(b) ? 1 : 0;
    } else if (block >= S_HOME) {
        const Block b = (Block)block;
        hard = b < S_SMITHING ? shape_composter(b) ? 20 : 50 : b < S_POT ? b >= S_CUTTER ? 70 : 50 : shape_pot(b) || shape_hang(b) || shape_paint(b) || shape_stand(b) || shape_rod(b) ? 1
             : shape_banner(b) ? 20 : shape_campfire(b) || shape_box(b) ? 40 : shape_bed(b) ? 4 : shape_rug(b) ? 2 : shape_sensor(b) ? 30 : 8;
    } else if (block >= S_NEW) {
        const Block b = (Block)block;
        hard = shape_slab(b) || shape_stairs(b) || shape_wall(b) || shape_twin(b) ? BLOCK_HARDNESS[shape_like(b)] : shape_trap(b) || shape_hopper(b) || shape_observer(b) ? 60
             : shape_fgate(b) ? 40 : shape_sign(b) ? 20 : shape_anvil(b) ? 100 : shape_dispenser(b) ? 70 : 1;
    } else if (shape_only((Block)block)) {
        const Block b = (Block)block;
        hard = shape_portal(b) || shape_frame(b) || b == S_GATE ? 0 : b == S_EGG ? 30 : shape_brewer(b) ? 10 : shape_wart(b) || shape_torch(b) || shape_wheat(b) || shape_sapling(b) || shape_plant(b) || shape_wild(b) || b == S_LAYER || shape_wire(b) ||
               shape_spark_torch(b) || shape_repeater(b) ? 1 : shape_lever(b) || shape_button(b) || shape_plate(b) ? 10
             : shape_piston(b) || shape_head(b) ? 30 : shape_bed(b) ? 4 : shape_ladder(b) ? 8
             : shape_drip(b) || shape_cluster(b) ? 30 : b == S_WEB ? 80 : shape_rail(b) ? 14 : b == S_CARPET ? 2 : b >= S_VINE ? 1
             : shape_door(b) ? 60 : b == S_PANE ? BLOCK_HARDNESS[B_GLASS] : 40;
    }
    if (!hard)
        return -1;
    if (hard == 1)
        return 50;
    int level;
    const int tool = item_tool(held, &level);
    /* only the right tool is quicker; anything else is as slow as a hand */
    const int speed = tool && tool == right ? 2 * level - (level == 5) + (swift ? swift * swift + 1 : 0) : 1;
    return hard * (gives ? 75 : 250) / speed;
}

int break_ms(int block, int held) { return break_ms_rune(block, held, 0); }

int item_matches(int item, int want)
{
    if (want == RG_ANY_LOG)
        return item == B_LOG || item == B_PALE_LOG || item == B_SAVANNA_LOG || item == B_RAIN_LOG ||
               item == ITEM_OF(B_DARK_LOG);
    if (want == RG_ANY_SAND)
        return item == B_SAND || item == B_RED_SAND;
    if (want == RG_ANY_PLANKS)
        return item == B_PLANKS || item == B_DARK_PLANKS || item == B_SAVANNA_PLANKS ||
               item == B_PALE_PLANKS || item == B_RAIN_PLANKS;
    if (want == RG_ANY_WOOL)
        return item == B_WOOL || (item >= ITEM_OF(B_RED_WOOL) && item <= ITEM_OF(B_BLACK_WOOL));
    if (want == RG_ANY_POTTERY)
        return item == B_BRICKS || (item >= I_SHERD && item < I_SHERD + SHERDS);
    return item == want;
}

int inv_room(const Slot *inv, int item)
{
    int room = 0;
    for (int i = 0; i < BAG_SLOTS; i++)
        if (!inv[i].count)
            room += item_stack(item);
        else if (inv[i].item == item && !inv[i].wear && !inv[i].enchant)
            room += item_stack(item) - inv[i].count;
    return room;
}

static int slots_add(Slot *inv, int slots, int item, int n)
{
    for (int pass = 0; pass < 2 && n > 0; pass++)
        for (int i = 0; i < slots && n > 0; i++) {
            Slot *s = &inv[i];
            if (pass == 0 ? (s->count && s->item == item && !s->wear && !s->enchant) : !s->count) {
                const int put = item_stack(item) - s->count < n ? item_stack(item) - s->count : n;
                if (!s->count)
                    memset(s, 0, sizeof *s);
                s->item = (Item)item;
                s->count = (uint8_t)(s->count + put);
                n -= put;
            }
        }
    return n;
}

int inv_add(Slot *inv, int item, int n) { return slots_add(inv, BAG_SLOTS, item, n); }

void slots_put(Slot *inv, int slots, Slot *s)
{
    if (!s->wear && !s->enchant) {
        s->count = (uint8_t)slots_add(inv, slots, s->item, s->count);
    } else {                                 /* (a stack of one, then) */
        for (int i = 0; i < slots && s->count; i++)
            if (!inv[i].count)
                inv[i] = *s, s->count = 0;
    }
    if (!s->count)
        memset(s, 0, sizeof *s);
}

void inv_put(Slot *inv, Slot *s) { slots_put(inv, BAG_SLOTS, s); }

int inv_count(const Slot *inv, int want)
{
    int n = 0;
    for (int i = 0; i < BAG_SLOTS; i++)
        if (inv[i].count && item_matches(inv[i].item, want))
            n += inv[i].count;
    return n;
}

void inv_take(Slot *inv, int want, int n)
{
    for (int k = BAG_SLOTS - 1; k >= 0 && n > 0; k--) {   /* backpack before the hotbar */
        Slot *s = &inv[k];
        if (!s->count || !item_matches(s->item, want))
            continue;
        const int t = s->count < n ? s->count : n;
        s->count = (uint8_t)(s->count - t);
        n -= t;
        if (!s->count)
            memset(s, 0, sizeof *s);
    }
}

/* (in the order of the recipe book, five to a row) */
const Recipe RECIPES[] = {
    {B_PLANKS, 4, {RG_ANY_LOG}, {1}, 0},
    {I_STICK, 4, {RG_ANY_PLANKS}, {2}, 0},
    {B_CHEST, 1, {RG_ANY_PLANKS}, {8}, "AAAA AAAA"},
    {I_TORCH, 4, {I_COAL, I_STICK}, {1, 1}, "A  B     "},
    {B_FURNACE, 1, {B_COBBLE}, {8}, "AAAA AAAA"},
    /* the tools, by level */
#define PICK "AAA B  B "
#define AXE "AA AB  B "
#define SPADE " A  B  B "
    {I_WOOD_PICK, 1, {RG_ANY_PLANKS, I_STICK}, {3, 2}, PICK},
    {I_STONE_PICK, 1, {B_COBBLE, I_STICK}, {3, 2}, PICK},
    {I_IRON_PICK, 1, {I_IRON, I_STICK}, {3, 2}, PICK},
    {I_UMBRITE_PICK, 1, {I_UMBRITE, I_STICK}, {3, 2}, PICK},
    {B_RIFT_STONE, 2, {I_CRYSTAL, B_SLATE}, {1, 2}, 0},      /* the way to the Netherglow */
    {I_WOOD_AXE, 1, {RG_ANY_PLANKS, I_STICK}, {3, 2}, AXE},
    {I_STONE_AXE, 1, {B_COBBLE, I_STICK}, {3, 2}, AXE},
    {I_IRON_AXE, 1, {I_IRON, I_STICK}, {3, 2}, AXE},
    {I_UMBRITE_AXE, 1, {I_UMBRITE, I_STICK}, {3, 2}, AXE},
    {B_LANTERN, 2, {B_GLASS, B_GLOWCAP}, {1, 1}, 0},
    {I_PANE, 16, {B_GLASS}, {6}, "AAAAAA   "},
    {ITEM_OF(B_BLUE_WOOL), 1, {B_WOOL, I_BLUE_FLOWER}, {1, 1}, 0},
    {I_WOOD_SPADE, 1, {RG_ANY_PLANKS, I_STICK}, {1, 2}, SPADE},
    {I_STONE_SPADE, 1, {B_COBBLE, I_STICK}, {1, 2}, SPADE},
    {I_IRON_SPADE, 1, {I_IRON, I_STICK}, {1, 2}, SPADE},
    {I_UMBRITE_SPADE, 1, {I_UMBRITE, I_STICK}, {1, 2}, SPADE},
    {B_LANTERN, 2, {B_GLASS, I_AMBER}, {1, 1}, 0},
#define HOE "AA  B  B "
    {I_WOOD_HOE, 1, {RG_ANY_PLANKS, I_STICK}, {2, 2}, HOE},
    {I_STONE_HOE, 1, {B_COBBLE, I_STICK}, {2, 2}, HOE},
    {I_IRON_HOE, 1, {I_IRON, I_STICK}, {2, 2}, HOE},
    {I_UMBRITE_HOE, 1, {I_UMBRITE, I_STICK}, {2, 2}, HOE},
    {I_SHEARS, 1, {I_IRON}, {2}, " A A     "},
#define SWORD " A  A  B "
    {I_WOOD_SWORD, 1, {RG_ANY_PLANKS, I_STICK}, {2, 1}, SWORD},
    {I_STONE_SWORD, 1, {B_COBBLE, I_STICK}, {2, 1}, SWORD},
    {I_IRON_SWORD, 1, {I_IRON, I_STICK}, {2, 1}, SWORD},
    {I_UMBRITE_SWORD, 1, {I_UMBRITE, I_STICK}, {2, 1}, SWORD},
    {I_BOW, 1, {I_STICK, I_STRING}, {3, 3}, " ABA B AB"},
    {I_CROSSBOW, 1, {I_STICK, I_IRON, I_STRING, I_LEVER}, {3, 1, 2, 1}, "ABACDC A "},
    {I_SHIELD, 1, {RG_ANY_PLANKS, I_IRON}, {6, 1}, "ABAAAA A "},
    /* to brew with */
    {I_BREWER, 1, {I_EMBER_ROD, B_COBBLE}, {1, 3}, " A BBB   "},
    {I_BOTTLE, 3, {B_GLASS}, {3}, "A A A    "},
    {I_EMBER_POWDER, 2, {I_EMBER_ROD}, {1}, 0},
    {I_SUGAR, 1, {B_REEDS}, {1}, 0},
    {I_FERMENTED, 1, {I_SPIDER_EYE, I_PLANT + PLANT_TOAD_BROWN, I_SUGAR}, {1, 1, 1}, 0},
    {I_GLINT_MELON, 1, {I_GOLD, I_MELON_SLICE}, {1, 1}, 0},
    {I_MAGMA_CREAM, 1, {I_EMBER_POWDER, I_SLIMEBALL}, {1, 1}, 0},
    {B_GLOWROCK, 1, {I_GLOW_DUST}, {4}, 0},
    /* to find your way, and on the water */
    {I_BOAT, 1, {RG_ANY_PLANKS}, {5}, "A AAAA   "},
    {I_ROD, 1, {I_STICK, I_STRING}, {3, 2}, "  A ABA B"},
    {I_COMPASS, 1, {I_IRON, I_SPARK_DUST}, {4, 1}, " A ABA A "},
    {I_MAP, 1, {B_REEDS, I_COMPASS}, {8, 1}, "AAAABAAAA"},
    /* to eat, to wear, to live with */
    {I_BREAD, 1, {B_WHEAT}, {3}, "AAA      "},
    {I_BED_2, 1, {B_WOOL, RG_ANY_PLANKS}, {3, 3}, "AAABBB   "},
    {I_BED_2 + 1, 1, {ITEM_OF(B_RED_WOOL), RG_ANY_PLANKS}, {3, 3}, "AAABBB   "},
    {I_BED_2 + 2, 1, {ITEM_OF(B_YELLOW_WOOL), RG_ANY_PLANKS}, {3, 3}, "AAABBB   "},
    {I_BED_2 + 3, 1, {ITEM_OF(B_BLUE_WOOL), RG_ANY_PLANKS}, {3, 3}, "AAABBB   "},
    {I_BED_2 + 4, 1, {ITEM_OF(B_BLACK_WOOL), RG_ANY_PLANKS}, {3, 3}, "AAABBB   "},
    {I_BED, 1, {RG_ANY_WOOL, RG_ANY_PLANKS}, {3, 3}, "AAABBB   "},         /* (blue-green: any other wool, or of all sorts) */
    {I_LADDER, 3, {I_STICK}, {7}, "A AAAAA A"},
    {I_ARROW, 4, {B_FLINT, I_STICK, I_FEATHER}, {1, 1, 1}, " A  B  C "},
    {B_WOOL, 1, {I_STRING}, {4}, 0},
#define WEAR(OF, M) {I_ARMOUR + 4 * (OF), 1, {M}, {5}, "AAAA A   "}, {I_ARMOUR + 4 * (OF) + 1, 1, {M}, {8}, "A AAAAAAA"}, \
                    {I_ARMOUR + 4 * (OF) + 2, 1, {M}, {7}, "AAAA AA A"}, {I_ARMOUR + 4 * (OF) + 3, 1, {M}, {4}, "A AA A   "}
    WEAR(0, I_LEATHER),
    {B_WORKBENCH, 1, {RG_ANY_PLANKS}, {4}, 0},
    WEAR(1, I_COPPER),
    {B_BOOKSHELF, 1, {RG_ANY_PLANKS, I_LEATHER, B_REEDS}, {6, 1, 2}, "AAACBCAAA"},
    WEAR(2, I_IRON),
    {B_RUNE_TABLE, 1, {I_CRYSTAL, B_SLATE, I_AMBER}, {2, 4, 1}, " C ABABBB"},
    WEAR(3, I_UMBRITE),
    {I_GOLD_HELM, 1, {I_GOLD}, {5}, "AAAA A   "},
    {I_EMBERITE, 1, {I_EMBER_SCRAP, I_GOLD}, {4, 4}, 0},
    {I_PATTERN, 2, {I_PATTERN, I_CRYSTAL, B_EMBER_ROCK}, {1, 7, 1}, "BABBCBBBB"},
    {ITEM_OF(B_SEA_STONE), 1, {I_SEA_SHARD}, {4}, 0},
    {ITEM_OF(B_SEA_BRICKS), 1, {I_SEA_SHARD}, {9}, 0},
    {ITEM_OF(B_SEA_DARK), 1, {I_SEA_SHARD, I_COAL}, {8, 1}, "AAAABAAAA"},
    {ITEM_OF(B_SEA_LAMP), 1, {I_SEA_SHARD, I_SEA_CRYSTALS}, {4, 5}, "ABABBBABA"},
    /* to build with */
    {B_RUIN_BRICKS, 4, {B_CINDER}, {4}, 0},
    {I_FENCE, 3, {RG_ANY_PLANKS, I_STICK}, {4, 2}, "ABAABA   "},
#define SLAB "AAA      "
#define STEPS "A  AA AAA"
    {I_SLAB, 6, {B_PLANKS}, {3}, SLAB},
    {I_COBBLE_SLAB, 6, {B_COBBLE}, {3}, SLAB},
    {I_BRICK_SLAB, 6, {B_BRICKS}, {3}, SLAB},
    {I_STAIRS, 4, {B_PLANKS}, {6}, STEPS},
    {I_COBBLE_STAIRS, 4, {B_COBBLE}, {6}, STEPS},
    {I_BRICK_STAIRS, 4, {B_BRICKS}, {6}, STEPS},
    {I_SLAB_2 + 0, 6, {B_DARK_PLANKS}, {3}, SLAB}, {I_STAIRS_2 + 0, 4, {B_DARK_PLANKS}, {6}, STEPS},
    {I_SLAB_2 + 1, 6, {B_SAVANNA_PLANKS}, {3}, SLAB}, {I_STAIRS_2 + 1, 4, {B_SAVANNA_PLANKS}, {6}, STEPS},
    {I_SLAB_2 + 2, 6, {B_PALE_PLANKS}, {3}, SLAB}, {I_STAIRS_2 + 2, 4, {B_PALE_PLANKS}, {6}, STEPS},
    {I_SLAB_2 + 3, 6, {B_RAIN_PLANKS}, {3}, SLAB}, {I_STAIRS_2 + 3, 4, {B_RAIN_PLANKS}, {6}, STEPS},
    {I_SLAB_2 + 4, 6, {B_STONE}, {3}, SLAB}, {I_STAIRS_2 + 4, 4, {B_STONE}, {6}, STEPS},
    {I_SLAB_2 + 5, 6, {ITEM_OF(B_STONE_BRICKS)}, {3}, SLAB}, {I_STAIRS_2 + 5, 4, {ITEM_OF(B_STONE_BRICKS)}, {6}, STEPS},
    {I_SLAB_2 + 6, 6, {B_MOSSY_BRICKS}, {3}, SLAB}, {I_STAIRS_2 + 6, 4, {B_MOSSY_BRICKS}, {6}, STEPS},
    {I_SLAB_2 + 7, 6, {B_SANDSTONE}, {3}, SLAB}, {I_STAIRS_2 + 7, 4, {B_SANDSTONE}, {6}, STEPS},
    {I_SLAB_2 + 8, 6, {ITEM_OF(B_POLISHED)}, {3}, SLAB}, {I_STAIRS_2 + 8, 4, {ITEM_OF(B_POLISHED)}, {6}, STEPS},
    {I_SLAB_2 + 9, 6, {ITEM_OF(B_SLATE_BRICKS)}, {3}, SLAB}, {I_STAIRS_2 + 9, 4, {ITEM_OF(B_SLATE_BRICKS)}, {6}, STEPS},
    {I_SLAB_2 + 10, 6, {ITEM_OF(B_SLATE_TILES)}, {3}, SLAB}, {I_STAIRS_2 + 10, 4, {ITEM_OF(B_SLATE_TILES)}, {6}, STEPS},
    {I_SLAB_2 + 11, 6, {B_EMBER_BRICKS}, {3}, SLAB}, {I_STAIRS_2 + 11, 4, {B_EMBER_BRICKS}, {6}, STEPS},
    {I_SLAB_2 + 12, 6, {ITEM_OF(B_QUARTZ)}, {3}, SLAB}, {I_STAIRS_2 + 12, 4, {ITEM_OF(B_QUARTZ)}, {6}, STEPS},
    {I_SLAB_2 + 13, 6, {ITEM_OF(B_VIOLET)}, {3}, SLAB}, {I_STAIRS_2 + 13, 4, {ITEM_OF(B_VIOLET)}, {6}, STEPS},
    {I_WALL + 0, 6, {B_COBBLE}, {6}, "AAAAAA   "},
    {I_WALL + 1, 6, {B_MOSSY_BRICKS}, {6}, "AAAAAA   "},
    {I_WALL + 2, 6, {B_BRICKS}, {6}, "AAAAAA   "},
    {I_WALL + 3, 6, {ITEM_OF(B_STONE_BRICKS)}, {6}, "AAAAAA   "},
    {I_WALL + 4, 6, {B_SANDSTONE}, {6}, "AAAAAA   "},
    {I_WALL + 5, 6, {ITEM_OF(B_SLATE_BRICKS)}, {6}, "AAAAAA   "},
    {I_WALL + 6, 6, {B_EMBER_BRICKS}, {6}, "AAAAAA   "},
    {I_TRAP, 2, {RG_ANY_PLANKS}, {6}, "AAAAAA   "},
    {I_FGATE, 1, {I_STICK, RG_ANY_PLANKS}, {4, 2}, "ABAABA   "},
    {I_SIGN, 3, {RG_ANY_PLANKS, I_STICK}, {6, 1}, "AAAAAA B "},
    {I_BOOK, 1, {B_REEDS, I_LEATHER}, {3, 1}, 0},
    {I_LEAD, 2, {I_STRING, I_SLIMEBALL}, {4, 1}, "AA AB   A"},
    {I_ANVIL, 1, {B_IRON_BLOCK, I_IRON}, {3, 4}, "AAA B BBB"},
    {I_WOLF_COAT, 1, {I_SCUTE}, {6}, "A  AAAA A"},
    {B_BRICKS, 4, {B_COBBLE}, {4}, 0},
    {ITEM_OF(B_SLATE_BRICKS), 4, {ITEM_OF(B_COBBLED_SLATE)}, {4}, 0},
    {ITEM_OF(B_SLATE_TILES), 4, {ITEM_OF(B_SLATE_BRICKS)}, {4}, 0},
    {ITEM_OF(B_DRIPSTONE), 1, {I_DRIP}, {4}, 0},
    {ITEM_OF(B_GEODE), 1, {I_SHARD}, {4}, 0},
    {I_CLUSTER, 1, {I_SHARD}, {3}, " A A A   "},
    {I_MOSS_CARPET, 3, {ITEM_OF(B_MOSS)}, {2}, "AA       "},
    {B_MOSSY_BRICKS, 2, {B_BRICKS, B_REEDS}, {2, 1}, 0},
    {B_SANDSTONE, 2, {RG_ANY_SAND}, {4}, 0},
    {B_GRASS, 2, {B_DIRT, B_REEDS}, {2, 1}, 0},
    {B_PACKED_SNOW, 1, {B_SNOW}, {4}, 0},
    {B_PACKED_ICE, 1, {B_ICE}, {4}, 0},
    {B_DOOR, 3, {RG_ANY_PLANKS}, {6}, "AA AA AA "},
    {B_HAY, 1, {B_WHEAT}, {9}, 0},
    /* 2.0: the wiring */
    {I_SPARK_TORCH, 1, {I_SPARK_DUST, I_STICK}, {1, 1}, "A  B     "},
    {I_LEVER, 1, {I_STICK, B_COBBLE}, {1, 1}, "A  B     "},
    {I_BUTTON, 1, {B_STONE}, {1}, 0},
    {I_PLATE, 1, {B_STONE}, {2}, "AA       "},
    {I_REPEATER, 1, {I_SPARK_TORCH, I_SPARK_DUST, B_STONE}, {2, 1, 3}, "ABACCC   "},
    {I_PISTON, 1, {RG_ANY_PLANKS, B_COBBLE, I_IRON, I_SPARK_DUST}, {3, 4, 1, 1}, "AAABCBBDB"},
    {I_STICKY_PISTON, 1, {I_SLIMEBALL, I_PISTON}, {1, 1}, "A  B     "},
    {B_LAMP, 1, {I_SPARK_DUST, B_GLOWROCK}, {4, 1}, " A ABA A "},
    {B_KEG, 1, {I_POWDER, RG_ANY_SAND}, {5, 4}, "ABABABABA"},
    {I_HOPPER, 1, {I_IRON, B_CHEST}, {5, 1}, "A AABA A "},
    {I_OBSERVER, 1, {B_COBBLE, I_SPARK_DUST, I_QUARTZ}, {6, 2, 1}, "AAABBCAAA"},
    {I_COMPARATOR, 1, {I_SPARK_TORCH, I_QUARTZ, B_STONE}, {3, 1, 3}, " A ABACCC"},
    {I_DISPENSER, 1, {B_COBBLE, I_BOW, I_SPARK_DUST}, {7, 1, 1}, "AAAABAACA"},
    {I_DROPPER, 1, {B_COBBLE, I_SPARK_DUST}, {7, 1}, "AAAA AABA"},
    {I_LIGHTER, 1, {I_IRON, B_FLINT}, {1, 1}, 0},
    {I_BUCKET, 1, {I_IRON}, {3}, "A A A    "},
    {I_RAIL, 16, {I_IRON, I_STICK}, {6, 1}, "A AABAA A"},
    {I_POWER_RAIL, 6, {I_GOLD, I_STICK, I_SPARK_DUST}, {6, 1, 1}, "A AABAACA"},
    {I_CART, 1, {I_IRON}, {5}, "A AAAA   "},
    {I_EYE, 2, {I_PEARL, I_EMBER_ROD}, {1, 1}, 0},      /* the way to the World's End */
    {ITEM_OF(B_SLIME), 1, {I_SLIMEBALL}, {9}, 0},
    {ITEM_OF(B_STONE_BRICKS), 4, {B_STONE}, {4}, 0},
    {I_SLIMEBALL, 9, {ITEM_OF(B_SLIME)}, {1}, 0},
    /* to eat */
    {I_MELON_SEEDS, 1, {I_MELON_SLICE}, {1}, 0},
    {I_PUMPKIN_SEEDS, 4, {B_PUMPKIN}, {1}, 0},
    {I_STEW, 1, {I_PLANT + PLANT_TOAD_BROWN, I_PLANT + PLANT_TOAD_RED, RG_ANY_PLANKS}, {1, 1, 1}, 0},
    {I_PIE, 1, {B_PUMPKIN, B_WHEAT, I_BERRIES}, {1, 1, 1}, 0},
    {I_GOLD_APPLE, 1, {I_GOLD, I_APPLE}, {8, 1}, "AAAABAAAA"},
    {ITEM_OF(B_JACK), 1, {B_PUMPKIN, I_TORCH}, {1, 1}, "A  B     "},
    /* nine in one, and back */
#define NINE(B, I) {B, 1, {I}, {9}, "AAAAAAAAA"}, {I, 9, {B}, {1}, 0}
    NINE(B_IRON_BLOCK, I_IRON),
    NINE(B_GOLD_BLOCK, I_GOLD),
    NINE(B_SPARK_BLOCK, I_SPARK_DUST),
    NINE(ITEM_OF(B_COAL_BLOCK), I_COAL),
    NINE(ITEM_OF(B_CRYSTAL_BLOCK), I_CRYSTAL),
    {ITEM_OF(B_QUARTZ), 1, {I_QUARTZ}, {4}, 0},
    {ITEM_OF(B_MELON), 1, {I_MELON_SLICE}, {9}, "AAAAAAAAA"},
    {B_BONE, 1, {I_BONES}, {9}, "AAAAAAAAA"},
    /* the other woods' boards, and dyed wool */
    {B_PALE_PLANKS, 4, {B_PALE_LOG}, {1}, 0},
    {B_SAVANNA_PLANKS, 4, {B_SAVANNA_LOG}, {1}, 0},
    {B_RAIN_PLANKS, 4, {B_RAIN_LOG}, {1}, 0},
    {B_DARK_PLANKS, 4, {ITEM_OF(B_DARK_LOG)}, {1}, 0},
    {ITEM_OF(B_RED_WOOL), 1, {B_WOOL, I_PLANT + PLANT_RED}, {1, 1}, 0},
    {ITEM_OF(B_YELLOW_WOOL), 1, {B_WOOL, I_PLANT + PLANT_YELLOW}, {1, 1}, 0},
    {ITEM_OF(B_BLUE_WOOL), 1, {B_WOOL, I_RAW_COPPER}, {1, 1}, 0},
    {ITEM_OF(B_GREEN_WOOL), 1, {B_WOOL, B_THORN}, {1, 1}, 0},
    {ITEM_OF(B_BLACK_WOOL), 1, {B_WOOL, I_COAL}, {1, 1}, 0},
    /* what folk work at, and what makes a house a home */
    {I_COMPOSTER, 1, {I_SLAB}, {7}, "A AA AAAA"},
    {I_LECTERN, 1, {I_SLAB, B_BOOKSHELF}, {4, 1}, "AAA B  A "},
    {I_SMITHING, 1, {I_IRON, RG_ANY_PLANKS}, {2, 4}, "AA BB BB "},
    {I_MAPPING, 1, {B_REEDS, RG_ANY_PLANKS}, {2, 4}, "AA BB BB "},
    {I_FLETCHING, 1, {B_FLINT, RG_ANY_PLANKS}, {2, 4}, "AA BB BB "},
    {I_CUTTER, 1, {I_IRON, B_STONE}, {1, 3}, " A BBB   "},
    {I_SMOKER, 1, {RG_ANY_LOG, B_FURNACE}, {4, 1}, " A ABA A "},
    {I_CAMPFIRE, 1, {I_STICK, I_COAL, RG_ANY_LOG}, {3, 1, 3}, " A ABACCC"},
    {I_POT, 3, {B_BRICKS}, {3}, "A A A    "},
    {I_HANG, 1, {I_STICK, I_LEATHER}, {8, 1}, "AAAABAAAA"},
    {I_PAINTING, 1, {I_STICK, RG_ANY_WOOL}, {8, 1}, "AAAABAAAA"},
    {I_STAND, 1, {I_STICK, I_SLAB_2 + MAT_STONE - MATS_1}, {6, 1}, "AAA A ABA"},
#define OF_WOOL(K, W) {I_BANNER + (K), 1, {W, I_STICK}, {6, 1}, "AAAAAA B "}, {I_RUG + (K), 3, {W}, {2}, "AA       "}
    OF_WOOL(0, B_WOOL), OF_WOOL(1, ITEM_OF(B_RED_WOOL)), OF_WOOL(2, ITEM_OF(B_YELLOW_WOOL)), OF_WOOL(3, ITEM_OF(B_BLUE_WOOL)), OF_WOOL(4, ITEM_OF(B_GREEN_WOOL)),
    OF_WOOL(5, ITEM_OF(B_BLACK_WOOL)),
    {I_VOID_ROD, 4, {I_EMBER_ROD, I_POPPED}, {1, 1}, "A  B     "},
    {ITEM_OF(B_VIOLET), 4, {I_POPPED}, {4}, "AA AA    "},
    {I_BOX, 1, {I_SHELL, B_CHEST}, {2, 1}, "A  B  A  "},
    {I_LAST_COMPASS, 1, {I_ECHO, I_COMPASS}, {8, 1}, "AAAABAAAA"},
    /* 3.1 */
    {I_BRUSH, 1, {I_FEATHER, I_COPPER, I_STICK}, {1, 1, 1}, "A  B  C  "},
    {I_VASE, 1, {B_BRICKS}, {4}, " A A A A "},
    {I_BEACON, 1, {B_GLASS, I_STAR, B_OBSIDIAN}, {5, 1, 3}, "AAAABACCC"},
    {I_CHARGE, 4, {I_GALE_ROD}, {1}, 0},
    {I_MACE, 1, {I_CORE, I_GALE_ROD}, {1, 1}, "A  B     "},
    {ITEM_OF(B_TUFF_BRICKS), 4, {ITEM_OF(B_TUFF)}, {4}, "AA AA    "},
    /* 3.2 */
    {I_HEART, 1, {B_PALE_LOG, I_RESIN}, {2, 1}, "A  B  A  "},
    {I_HIVE, 1, {RG_ANY_PLANKS, I_COMB}, {6, 3}, "AAABBBAAA"},
    {I_SUGAR, 3, {I_HONEY}, {1}, 0},
    {I_ROCKET, 3, {B_REEDS, I_POWDER}, {1, 1}, 0},
    {I_SPYGLASS, 1, {I_SHARD, I_COPPER}, {1, 2}, "A  B  B  "},
    {I_FUNGUS_ROD, 1, {I_ROD, I_BLUE_FUNGUS}, {1, 1}, "A   B    "},
};
const int RECIPE_COUNT = (int)(sizeof RECIPES / sizeof RECIPES[0]);
_Static_assert(sizeof RECIPES / sizeof RECIPES[0] <= RECIPES_MAX, "too many for the book");

const char *group_name(int want)
{
    return want == RG_ANY_LOG ? "Log" : want == RG_ANY_SAND ? "Sand" : want == RG_ANY_PLANKS ? "Planks" : want == RG_ANY_WOOL ? "Wool" : item_name(want);
}

static int needs_all(const Recipe *r) { return r->need_n[0] + r->need_n[1] + r->need_n[2] + r->need_n[3]; }

int recipe_ok(const Slot *inv, const Recipe *r)
{
    for (int k = 0; k < NEEDS; k++)
        if (r->need[k] && inv_count(inv, r->need[k]) < r->need_n[k])
            return 0;
    Slot after[BAG_SLOTS];                 /* is there room once the ingredients are gone? */
    memcpy(after, inv, sizeof after);
    for (int k = 0; k < NEEDS; k++)
        if (r->need[k])
            inv_take(after, r->need[k], r->need_n[k]);
    return inv_add(after, r->item, r->count) == 0;
}

int recipe_make(Slot *inv, const Recipe *r)
{
    if (!recipe_ok(inv, r))
        return -1;
    for (int k = 0; k < NEEDS; k++)
        if (r->need[k])
            inv_take(inv, r->need[k], r->need_n[k]);
    inv_add(inv, r->item, r->count);
    return 0;
}

int recipe_small(const Recipe *r)
{
    if (!r->shape)
        return needs_all(r) <= 4;
    int lo_x = 2, hi_x = 0, lo_y = 2, hi_y = 0;
    for (int i = 0; i < GRID_CELLS; i++)
        if (r->shape[i] != ' ') {
            const int x = i % 3, y = i / 3;
            lo_x = x < lo_x ? x : lo_x, hi_x = x > hi_x ? x : hi_x;
            lo_y = y < lo_y ? y : lo_y, hi_y = y > hi_y ? y : hi_y;
        }
    return hi_x - lo_x < 2 && hi_y - lo_y < 2;
}

#define BAG_BYTES (BAG_SLOTS * sizeof(Slot))

/* r made in inv, what's missing first; inv is spoilt if it can't (the caller has a copy).
 * *steps: how many more things may be made, so that it ends. */
static int make_with_parts(Slot *inv, const Recipe *r, int depth, int *steps, int bench)
{
    if (!bench && !recipe_small(r))
        return -1;
    for (;;) {
        int k = 0;
        while (k < NEEDS && (!r->need[k] || inv_count(inv, r->need[k]) >= r->need_n[k]))
            k++;
        if (k == NEEDS)
            return recipe_make(inv, r);
        int q = 0;
        for (; q < RECIPE_COUNT; q++) {
            if (!depth || !item_matches(RECIPES[q].item, r->need[k]))
                continue;
            if (--*steps < 0)
                return -1;
            Slot after[BAG_SLOTS];
            memcpy(after, inv, BAG_BYTES);
            if (make_with_parts(after, &RECIPES[q], depth - 1, steps, bench) == 0) {
                memcpy(inv, after, BAG_BYTES);
                break;                   /* made some: look again (it may have used others) */
            }
        }
        if (q == RECIPE_COUNT)
            return -1;
    }
}

int recipe_make_all_parts(Slot *inv, const Recipe *r, int bench)
{
    Slot after[BAG_SLOTS];
    int steps = 40;
    memcpy(after, inv, BAG_BYTES);
    if (make_with_parts(after, r, 3, &steps, bench))
        return -1;
    memcpy(inv, after, BAG_BYTES);
    return 0;
}

int recipe_can(const Slot *inv, const Recipe *r, int bench)
{
    if (!bench && !recipe_small(r))
        return CAN_NOT;
    if (recipe_ok(inv, r))
        return CAN_NOW;
    Slot after[BAG_SLOTS];
    memcpy(after, inv, BAG_BYTES);
    return recipe_make_all_parts(after, r, bench) == 0 ? CAN_WITH_PARTS : CAN_NOT;
}

void recipe_layout(const Recipe *r, Item want[GRID_CELLS])
{
    memset(want, 0, GRID_CELLS * sizeof *want);
    if (r->shape) {
        for (int i = 0; i < GRID_CELLS; i++)
            if (r->shape[i] != ' ')
                want[i] = r->need[r->shape[i] - 'A'];
        return;
    }
    /* any way round: in the middle, a square or row by row */
    static const uint8_t few[5][4] = {{0}, {4}, {1, 4}, {3, 4, 5}, {0, 1, 3, 4}};
    const int total = needs_all(r);
    for (int k = 0, at = 0; k < NEEDS; k++)
        for (int n = 0; n < r->need_n[k]; n++, at++)
            want[total < 5 ? few[total][at] : at] = r->need[k];
}

/* is `want` (nine cells) laid out in the grid, moved by dx, dy and perhaps mirrored? */
static int laid_out(const Slot *grid, const Item *want, int dx, int dy, int mirror)
{
    for (int i = 0; i < GRID_CELLS; i++) {
        if (!want[i])
            continue;
        const int x = (mirror ? 2 - i % 3 : i % 3) + dx, y = i / 3 + dy;
        if (x < 0 || x > 2 || y < 0 || y > 2)
            return 0;
        const Slot *s = &grid[y * 3 + x];
        if (!s->count || !item_matches(s->item, want[i]))
            return 0;
    }
    return 1;
}

int grid_match(const Slot *grid)
{
    int filled = 0;
    for (int i = 0; i < GRID_CELLS; i++)
        filled += grid[i].count > 0;
    if (!filled)
        return -1;
    int any = -1;
    for (int q = 0; q < RECIPE_COUNT; q++) {
        const Recipe *r = &RECIPES[q];
        if (filled != needs_all(r))
            continue;
        if (!r->shape) {                 /* the right things, anywhere */
            int left[NEEDS] = {r->need_n[0], r->need_n[1], r->need_n[2], r->need_n[3]}, ok = 1;
            for (int i = 0; i < GRID_CELLS; i++) {
                int k = 0;
                while (k < NEEDS && !(left[k] && item_matches(grid[i].item, r->need[k])))
                    k++;
                if (grid[i].count && k == NEEDS)
                    ok = 0;
                else if (grid[i].count)
                    left[k]--;
            }
            if (ok && r->need[0] != RG_ANY_LOG)
                return q;
            any = ok ? q : any;              /* (a wood with boards of its own makes those) */
            continue;
        }
        Item want[GRID_CELLS];
        recipe_layout(r, want);
        for (int i = 0; i < GRID_CELLS && r->item == I_VASE; i++)
            want[i] = want[i] ? RG_ANY_POTTERY : 0;
        for (int m = 0; m < 2; m++)
            for (int d = 0; d < 25; d++)
                if (laid_out(grid, want, d % 5 - 2, d / 5 - 2, m))
                    return q;
    }
    return any;
}

int grid_return(Slot *inv, Slot *grid)
{
    int left = 0;
    for (int pass = 0; pass < 2; pass++) {
        left = 0;
        for (int i = 0; i < GRID_CELLS; i++) {
            if (grid[i].count)
                inv_put(inv, &grid[i]);
            left += grid[i].count;
        }
        if (!left)
            break;
        /* no slot free: stacks of the same thing lying apart are put together */
        for (int i = BAG_SLOTS - 1; i > 0; i--) {
            const Slot s = inv[i];
            if (!s.count || s.count == item_stack(s.item))
                continue;
            memset(&inv[i], 0, sizeof inv[i]);
            inv_add(inv, s.item, s.count);
        }
    }
    return left;
}

int grid_make(Slot *inv, Slot *grid)
{
    const int q = grid_match(grid);
    if (q < 0)
        return -1;
    Slot bag[BAG_SLOTS], left[GRID_CELLS];
    memcpy(bag, inv, BAG_BYTES);
    memcpy(left, grid, sizeof left);
    for (int i = 0; i < GRID_CELLS; i++)
        if (left[i].count && !--left[i].count)
            memset(&left[i], 0, sizeof left[i]);
    if (RECIPES[q].item == I_VASE) {
        Slot pot = {.item = I_VASE, .count = 1, .enchant = vase_of_grid(grid)};
        inv_put(bag, &pot);      /* (bag.c: four sherds are a deed) */
        if (pot.count)
            return -2;
    } else if (inv_add(bag, RECIPES[q].item, RECIPES[q].count)) {
        return -2;
    }
    /* the rest of the grid must still fit in the bag with it */
    Slot bag2[BAG_SLOTS], left2[GRID_CELLS];
    memcpy(bag2, bag, BAG_BYTES);
    memcpy(left2, left, sizeof left2);
    if (grid_return(bag2, left2))
        return -2;
    memcpy(inv, bag, BAG_BYTES);
    memcpy(grid, left, sizeof left);
    return 0;
}
