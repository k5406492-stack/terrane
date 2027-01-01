#include <stdlib.h>
#include <string.h>
#include "world.h"
#include "fixtures.h"
#include "worldgen.h"
#include "assets.h"

const uint8_t BLOCK_TEX[B_COUNT][3] = {
    [B_AIR]       = {0, 0, 0},
    [B_GRASS]     = {TEX_GRASS_TOP, TEX_GRASS_SIDE, TEX_DIRT},
    [B_DIRT]      = {TEX_DIRT, TEX_DIRT, TEX_DIRT},
    [B_STONE]     = {TEX_STONE, TEX_STONE, TEX_STONE},
    [B_SAND]      = {TEX_SAND, TEX_SAND, TEX_SAND},
    [B_LOG]       = {TEX_LOG_TOP, TEX_LOG_SIDE, TEX_LOG_TOP},
    [B_LEAVES]    = {TEX_LEAVES, TEX_LEAVES, TEX_LEAVES},
    [B_PLANKS]    = {TEX_PLANKS, TEX_PLANKS, TEX_PLANKS},
    [B_WATER]     = {TEX_WATER, TEX_WATER, TEX_WATER},
    [B_COAL_ORE]  = {TEX_COAL_ORE, TEX_COAL_ORE, TEX_COAL_ORE},
    [B_AMBER_ORE] = {TEX_AMBER_ORE, TEX_AMBER_ORE, TEX_AMBER_ORE},
    [B_GRAVEL]    = {TEX_GRAVEL, TEX_GRAVEL, TEX_GRAVEL},
    [B_CLAY]      = {TEX_CLAY, TEX_CLAY, TEX_CLAY},
    [B_SANDSTONE] = {TEX_SANDSTONE_TOP, TEX_SANDSTONE, TEX_SANDSTONE_TOP},
    [B_SNOW]      = {TEX_SNOW, TEX_SNOW_SIDE, TEX_DIRT},
    [B_ICE]       = {TEX_ICE, TEX_ICE, TEX_ICE},
    [B_SLATE]     = {TEX_SLATE, TEX_SLATE, TEX_SLATE},
    [B_COBBLE]    = {TEX_COBBLE, TEX_COBBLE, TEX_COBBLE},
    [B_BRICKS]    = {TEX_BRICKS, TEX_BRICKS, TEX_BRICKS},
    [B_MOSSY_BRICKS] = {TEX_MOSSY_BRICKS, TEX_MOSSY_BRICKS, TEX_MOSSY_BRICKS},
    [B_NEEDLES]   = {TEX_NEEDLES, TEX_NEEDLES, TEX_NEEDLES},
    [B_IRON_ORE]  = {TEX_IRON_ORE, TEX_IRON_ORE, TEX_IRON_ORE},
    [B_COPPER_ORE] = {TEX_COPPER_ORE, TEX_COPPER_ORE, TEX_COPPER_ORE},
    [B_CRYSTAL_ORE] = {TEX_CRYSTAL_ORE, TEX_CRYSTAL_ORE, TEX_CRYSTAL_ORE},
    [B_MUD] = {TEX_MUD, TEX_MUD, TEX_MUD},
    [B_PEAT] = {TEX_PEAT, TEX_PEAT, TEX_PEAT},
    [B_DRY_GRASS] = {TEX_DRY_GRASS_TOP, TEX_DRY_GRASS_SIDE, TEX_DIRT},
    [B_RED_SAND] = {TEX_RED_SAND, TEX_RED_SAND, TEX_RED_SAND},
    [B_SCREE] = {TEX_SCREE, TEX_SCREE, TEX_SCREE},
    [B_PACKED_SNOW] = {TEX_PACKED_SNOW, TEX_PACKED_SNOW, TEX_PACKED_SNOW},
    [B_PACKED_ICE] = {TEX_PACKED_ICE, TEX_PACKED_ICE, TEX_PACKED_ICE},
    [B_CHALK] = {TEX_CHALK, TEX_CHALK, TEX_CHALK},
    [B_RED_ROCK] = {TEX_RED_ROCK, TEX_RED_ROCK, TEX_RED_ROCK},
    [B_OCHRE_ROCK] = {TEX_OCHRE_ROCK, TEX_OCHRE_ROCK, TEX_OCHRE_ROCK},
    [B_CREAM_ROCK] = {TEX_CREAM_ROCK, TEX_CREAM_ROCK, TEX_CREAM_ROCK},
    [B_BASALT] = {TEX_BASALT_TOP, TEX_BASALT_SIDE, TEX_BASALT_TOP},
    [B_MARBLE] = {TEX_MARBLE, TEX_MARBLE, TEX_MARBLE},
    [B_FLINT] = {TEX_FLINT, TEX_FLINT, TEX_FLINT},
    [B_PALE_LOG] = {TEX_PALE_LOG_TOP, TEX_PALE_LOG_SIDE, TEX_PALE_LOG_TOP},
    [B_PALE_LEAVES] = {TEX_PALE_LEAVES, TEX_PALE_LEAVES, TEX_PALE_LEAVES},
    [B_SAVANNA_LOG] = {TEX_SAVANNA_LOG_TOP, TEX_SAVANNA_LOG_SIDE, TEX_SAVANNA_LOG_TOP},
    [B_SAVANNA_LEAVES] = {TEX_SAVANNA_LEAVES, TEX_SAVANNA_LEAVES, TEX_SAVANNA_LEAVES},
    [B_RAIN_LOG] = {TEX_RAIN_LOG_TOP, TEX_RAIN_LOG_SIDE, TEX_RAIN_LOG_TOP},
    [B_RAIN_LEAVES] = {TEX_RAIN_LEAVES, TEX_RAIN_LEAVES, TEX_RAIN_LEAVES},
    [B_AMBER_LEAVES] = {TEX_AMBER_LEAVES, TEX_AMBER_LEAVES, TEX_AMBER_LEAVES},
    [B_RUST_LEAVES] = {TEX_RUST_LEAVES, TEX_RUST_LEAVES, TEX_RUST_LEAVES},
    [B_REEDS] = {TEX_REEDS_TOP, TEX_REEDS_SIDE, TEX_REEDS_TOP},
    [B_BERRY_BUSH] = {TEX_BERRY_BUSH, TEX_BERRY_BUSH, TEX_BERRY_BUSH},
    [B_THORN] = {TEX_THORN_TOP, TEX_THORN_SIDE, TEX_THORN_TOP},
    [B_GLASS] = {TEX_GLASS, TEX_GLASS, TEX_GLASS},
    [B_CLAY_TILES] = {TEX_CLAY_TILES, TEX_CLAY_TILES, TEX_CLAY_TILES},
    [B_LANTERN] = {TEX_LANTERN, TEX_LANTERN, TEX_LANTERN},
    [B_CHEST] = {TEX_CHEST_TOP, TEX_CHEST_SIDE, TEX_CHEST_TOP},
    [B_CINDER] = {TEX_CINDER, TEX_CINDER, TEX_CINDER},
    [B_GLOAM] = {TEX_GLOAM, TEX_GLOAM, TEX_GLOAM},
    [B_GLOW_MOSS] = {TEX_GLOW_MOSS, TEX_GLOW_MOSS_SIDE, TEX_CINDER},
    [B_GLOWCAP_STALK] = {TEX_STALK_TOP, TEX_STALK_SIDE, TEX_STALK_TOP},
    [B_GLOWCAP] = {TEX_CAP_TOP, TEX_CAP_TOP, TEX_CAP_UNDER},
    [B_GLOWWATER] = {TEX_GLOWWATER, TEX_GLOWWATER, TEX_GLOWWATER},
    [B_SLIME] = {TEX_SLIME, TEX_SLIME, TEX_SLIME},
    [B_STONE_BRICKS] = {TEX_STONE_BRICKS, TEX_STONE_BRICKS, TEX_STONE_BRICKS},
    [B_PALE_STONE] = {TEX_PALE_STONE, TEX_PALE_STONE, TEX_PALE_STONE},
    [B_VIOLET] = {TEX_VIOLET, TEX_VIOLET, TEX_VIOLET},
    [B_CORAL + 0] = {TEX_CORAL_0, TEX_CORAL_0, TEX_CORAL_0},
    [B_CORAL + 1] = {TEX_CORAL_1, TEX_CORAL_1, TEX_CORAL_1},
    [B_CORAL + 2] = {TEX_CORAL_2, TEX_CORAL_2, TEX_CORAL_2},
    [B_CORAL + 3] = {TEX_CORAL_3, TEX_CORAL_3, TEX_CORAL_3},
    [B_CORAL + 4] = {TEX_CORAL_4, TEX_CORAL_4, TEX_CORAL_4},
    [B_EMBERITE_ORE] = {TEX_EMBERITE_ORE, TEX_EMBERITE_ORE, TEX_EMBERITE_ORE},
    [B_SEA_STONE] = {TEX_SEA_STONE, TEX_SEA_STONE, TEX_SEA_STONE},
    [B_SEA_BRICKS] = {TEX_SEA_BRICKS, TEX_SEA_BRICKS, TEX_SEA_BRICKS},
    [B_TUFF_BRICKS] = {TEX_TUFF_BRICKS, TEX_TUFF_BRICKS, TEX_TUFF_BRICKS},
    [B_SEA_DARK] = {TEX_SEA_DARK, TEX_SEA_DARK, TEX_SEA_DARK},
    [B_SEA_LAMP] = {TEX_SEA_LAMP, TEX_SEA_LAMP, TEX_SEA_LAMP},
    [B_VOID] = {TEX_VOID, TEX_VOID, TEX_VOID},
    [B_BONE] = {TEX_BONE_TOP, TEX_BONE_SIDE, TEX_BONE_TOP},
    [B_RIFT_STONE] = {TEX_RIFT_STONE, TEX_RIFT_STONE, TEX_RIFT_STONE},
    [B_UMBRITE_ORE] = {TEX_UMBRITE_ORE, TEX_UMBRITE_ORE, TEX_UMBRITE_ORE},
    [B_RUIN_BRICKS] = {TEX_RUIN_BRICKS, TEX_RUIN_BRICKS, TEX_RUIN_BRICKS},
    [B_PATH] = {TEX_PATH_TOP, TEX_DIRT, TEX_DIRT},
    [B_WHEAT] = {TEX_WHEAT, TEX_WHEAT, TEX_WHEAT},
    [B_HAY] = {TEX_HAY_TOP, TEX_HAY_SIDE, TEX_HAY_TOP},
    [B_DARK_PLANKS] = {TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS},
    [B_SAVANNA_PLANKS] = {TEX_SAVANNA_PLANKS, TEX_SAVANNA_PLANKS, TEX_SAVANNA_PLANKS},
    [B_DOOR] = {TEX_PLANKS, TEX_DOOR, TEX_PLANKS},
    [B_DOOR_TOP] = {TEX_PLANKS, TEX_DOOR_TOP, TEX_PLANKS},
    [B_BOOKSHELF] = {TEX_PLANKS, TEX_BOOKSHELF, TEX_PLANKS},
    [B_WORKBENCH] = {TEX_WORKBENCH_TOP, TEX_WORKBENCH_SIDE, TEX_PLANKS},
    [B_FURNACE] = {TEX_COBBLE, TEX_FURNACE, TEX_COBBLE},
    [B_BELL] = {TEX_DARK_PLANKS, TEX_BELL, TEX_DARK_PLANKS},
    [B_PLASTER] = {TEX_PLASTER, TEX_PLASTER, TEX_PLASTER},
    [B_AWNING] = {TEX_AWNING, TEX_AWNING, TEX_AWNING},
    [B_FURNACE_LIT] = {TEX_COBBLE, TEX_FURNACE_LIT, TEX_COBBLE},
    [B_SOIL] = {TEX_SOIL, TEX_DIRT, TEX_DIRT},
    [B_WET_SOIL] = {TEX_WET_SOIL, TEX_DIRT, TEX_DIRT},
    [B_WOOL] = {TEX_WOOL, TEX_WOOL, TEX_WOOL},
    [B_RUNE_TABLE] = {TEX_RUNE_TOP, TEX_RUNE_SIDE, TEX_GLOAM},
    [B_OBSIDIAN] = {TEX_OBSIDIAN, TEX_OBSIDIAN, TEX_OBSIDIAN},
    [B_SPARK_ORE] = {TEX_SPARK_ORE, TEX_SPARK_ORE, TEX_SPARK_ORE},
    [B_SPARK_BLOCK] = {TEX_SPARK_BLOCK, TEX_SPARK_BLOCK, TEX_SPARK_BLOCK},
    [B_LAMP] = {TEX_LAMP, TEX_LAMP, TEX_LAMP},
    [B_KEG] = {TEX_KEG_TOP, TEX_KEG_SIDE, TEX_PLANKS},
    [B_GOLD_ORE] = {TEX_GOLD_ORE, TEX_GOLD_ORE, TEX_GOLD_ORE},
    [B_PALE_PLANKS] = {TEX_PALE_PLANKS, TEX_PALE_PLANKS, TEX_PALE_PLANKS},
    [B_RAIN_PLANKS] = {TEX_RAIN_PLANKS, TEX_RAIN_PLANKS, TEX_RAIN_PLANKS},
    [B_IRON_BLOCK] = {TEX_IRON_BLOCK, TEX_IRON_BLOCK, TEX_IRON_BLOCK},
    [B_GOLD_BLOCK] = {TEX_GOLD_BLOCK, TEX_GOLD_BLOCK, TEX_GOLD_BLOCK},
    [B_EMBER_ROCK] = {TEX_EMBER_ROCK, TEX_EMBER_ROCK, TEX_EMBER_ROCK},
    [B_EMBER_BRICKS] = {TEX_EMBER_BRICKS, TEX_EMBER_BRICKS, TEX_EMBER_BRICKS},
    [B_GLOWROCK] = {TEX_GLOWROCK, TEX_GLOWROCK, TEX_GLOWROCK},
    [B_BLOSSOM_LEAVES] = {TEX_BLOSSOM_LEAVES, TEX_BLOSSOM_LEAVES, TEX_BLOSSOM_LEAVES},
    [B_PUMPKIN] = {TEX_PUMPKIN_TOP, TEX_PUMPKIN_SIDE, TEX_PUMPKIN_TOP},
    [B_LAVA] = {TEX_LAVA, TEX_LAVA, TEX_LAVA},
    [B_LAMP_LIT] = {TEX_LAMP_LIT, TEX_LAMP_LIT, TEX_LAMP_LIT},
    [B_ASH_SAND] = {TEX_ASH_SAND, TEX_ASH_SAND, TEX_ASH_SAND},
    [B_QUARTZ_ORE] = {TEX_QUARTZ_ORE, TEX_QUARTZ_ORE, TEX_QUARTZ_ORE},
    [B_QUARTZ] = {TEX_QUARTZ, TEX_QUARTZ, TEX_QUARTZ},
    [B_TOAD_CAP] = {TEX_TOAD_CAP, TEX_TOAD_CAP, TEX_TOAD_CAP},
    [B_TOAD_STEM] = {TEX_TOAD_STEM, TEX_TOAD_STEM, TEX_TOAD_STEM},
    [B_MOULD] = {TEX_MOULD_TOP, TEX_MOULD_SIDE, TEX_DIRT},
    [B_DARK_LEAVES] = {TEX_DARK_LEAVES, TEX_DARK_LEAVES, TEX_DARK_LEAVES},
    [B_DARK_LOG] = {TEX_DARK_LOG_TOP, TEX_DARK_LOG_SIDE, TEX_DARK_LOG_TOP},
    [B_COAL_BLOCK] = {TEX_COAL_BLOCK, TEX_COAL_BLOCK, TEX_COAL_BLOCK},
    [B_CRYSTAL_BLOCK] = {TEX_CRYSTAL_BLOCK, TEX_CRYSTAL_BLOCK, TEX_CRYSTAL_BLOCK},
    [B_RED_WOOL] = {TEX_RED_WOOL, TEX_RED_WOOL, TEX_RED_WOOL},
    [B_BLUE_WOOL] = {TEX_BLUE_WOOL, TEX_BLUE_WOOL, TEX_BLUE_WOOL},
    [B_YELLOW_WOOL] = {TEX_YELLOW_WOOL, TEX_YELLOW_WOOL, TEX_YELLOW_WOOL},
    [B_GREEN_WOOL] = {TEX_GREEN_WOOL, TEX_GREEN_WOOL, TEX_GREEN_WOOL},
    [B_BLACK_WOOL] = {TEX_BLACK_WOOL, TEX_BLACK_WOOL, TEX_BLACK_WOOL},
    [B_JACK] = {TEX_PUMPKIN_TOP, TEX_JACK, TEX_PUMPKIN_TOP},
    [B_MELON] = {TEX_MELON_TOP, TEX_MELON_SIDE, TEX_MELON_TOP},
    [B_EMBER_MOSS] = {TEX_EMBER_MOSS, TEX_EMBER_MOSS_SIDE, TEX_EMBER_ROCK},
    [B_EMBER_STALK] = {TEX_EMBER_STALK, TEX_EMBER_STALK, TEX_EMBER_STALK},
    [B_EMBER_CAP] = {TEX_EMBER_CAP, TEX_EMBER_CAP, TEX_EMBER_CAP},
    [B_POLISHED] = {TEX_POLISHED, TEX_POLISHED, TEX_POLISHED},
    [B_BEDROCK] = {TEX_BEDROCK, TEX_BEDROCK, TEX_BEDROCK},
    [B_COBBLED_SLATE] = {TEX_COBBLED_SLATE, TEX_COBBLED_SLATE, TEX_COBBLED_SLATE},
    [B_SLATE_BRICKS] = {TEX_SLATE_BRICKS, TEX_SLATE_BRICKS, TEX_SLATE_BRICKS},
    [B_SLATE_TILES] = {TEX_SLATE_TILES, TEX_SLATE_TILES, TEX_SLATE_TILES},
    [B_SLATE_COAL] = {TEX_SLATE_COAL, TEX_SLATE_COAL, TEX_SLATE_COAL},
    [B_SLATE_IRON] = {TEX_SLATE_IRON, TEX_SLATE_IRON, TEX_SLATE_IRON},
    [B_SLATE_COPPER] = {TEX_SLATE_COPPER, TEX_SLATE_COPPER, TEX_SLATE_COPPER},
    [B_SLATE_GOLD] = {TEX_SLATE_GOLD, TEX_SLATE_GOLD, TEX_SLATE_GOLD},
    [B_SLATE_SPARK] = {TEX_SLATE_SPARK, TEX_SLATE_SPARK, TEX_SLATE_SPARK},
    [B_SLATE_AMBER] = {TEX_SLATE_AMBER, TEX_SLATE_AMBER, TEX_SLATE_AMBER},
    [B_DRIPSTONE] = {TEX_DRIPSTONE, TEX_DRIPSTONE, TEX_DRIPSTONE},
    [B_MOSS] = {TEX_MOSS, TEX_MOSS, TEX_MOSS},
    [B_GEODE] = {TEX_GEODE, TEX_GEODE, TEX_GEODE},
    [B_TUFF] = {TEX_TUFF, TEX_TUFF, TEX_TUFF},
    [B_CAGE] = {TEX_CAGE, TEX_CAGE, TEX_CAGE},
    [B_MURK] = {TEX_MURK, TEX_MURK, TEX_MURK},
    [B_MURK_HORN] = {TEX_MURK_HORN_TOP, TEX_MURK_HORN, TEX_MURK},
};

const char *const BLOCK_NAMES[B_COUNT] = {
    "Air", "Grass", "Dirt", "Stone", "Sand", "Log", "Leaves", "Planks", "Water",
    "Coal Ore", "Amber Ore", "Gravel", "Clay", "Sandstone", "Snow", "Ice", "Slate", "Cobble",
    "Bricks", "Mossy Bricks", "Needles", "Iron Ore", "Copper Ore", "Crystal Ore",
    [B_MUD] = "Mud",
    [B_PEAT] = "Peat",
    [B_DRY_GRASS] = "Dry Grass",
    [B_RED_SAND] = "Red Sand",
    [B_SCREE] = "Scree",
    [B_PACKED_SNOW] = "Packed Snow",
    [B_PACKED_ICE] = "Packed Ice",
    [B_CHALK] = "Chalk",
    [B_RED_ROCK] = "Red Rock",
    [B_OCHRE_ROCK] = "Ochre Rock",
    [B_CREAM_ROCK] = "Cream Rock",
    [B_BASALT] = "Basalt",
    [B_MARBLE] = "Marble",
    [B_FLINT] = "Flint",
    [B_PALE_LOG] = "Pale Log",
    [B_PALE_LEAVES] = "Pale Leaves",
    [B_SAVANNA_LOG] = "Savanna Log",
    [B_SAVANNA_LEAVES] = "Savanna Leaves",
    [B_RAIN_LOG] = "Rainforest Log",
    [B_RAIN_LEAVES] = "Rainforest Leaves",
    [B_AMBER_LEAVES] = "Amber Leaves",
    [B_RUST_LEAVES] = "Rust Leaves",
    [B_REEDS] = "Reeds",
    [B_BERRY_BUSH] = "Berry Bush",
    [B_THORN] = "Thorn Stalk",
    [B_GLASS] = "Glass",
    [B_CLAY_TILES] = "Clay Tiles",
    [B_LANTERN] = "Lantern",
    [B_CHEST] = "Chest",
    [B_CINDER] = "Cinder Stone",
    [B_GLOAM] = "Gloam Rock",
    [B_GLOW_MOSS] = "Glow Moss",
    [B_GLOWCAP_STALK] = "Glowcap Stalk",
    [B_GLOWCAP] = "Glowcap",
    [B_GLOWWATER] = "Glowwater",
    [B_SLIME] = "Slime Block",
    [B_STONE_BRICKS] = "Stone Bricks",
    [B_PALE_STONE] = "Pale Stone",
    [B_VIOLET] = "Violet Bricks",
    [B_CORAL + 0] = "Blue Coral Block",
    [B_CORAL + 1] = "Pink Coral Block",
    [B_CORAL + 2] = "Purple Coral Block",
    [B_CORAL + 3] = "Red Coral Block",
    [B_CORAL + 4] = "Yellow Coral Block",
    [B_EMBERITE_ORE] = "Emberite Ore",
    [B_SEA_STONE] = "Sea Stone",
    [B_SEA_BRICKS] = "Sea Bricks",
    [B_TUFF_BRICKS] = "Tuff Bricks",
    [B_SEA_DARK] = "Dark Sea Stone",
    [B_SEA_LAMP] = "Sea Lamp",
    [B_VOID] = "The Void",
    [B_BONE] = "Bone Pillar",
    [B_RIFT_STONE] = "Rift Stone",
    [B_UMBRITE_ORE] = "Umbrite Ore",
    [B_RUIN_BRICKS] = "Ruin Bricks",
    [B_PATH] = "Dirt Path",
    [B_WHEAT] = "Wheat",
    [B_HAY] = "Hay Bale",
    [B_DARK_PLANKS] = "Dark Planks",
    [B_SAVANNA_PLANKS] = "Savanna Planks",
    [B_DOOR] = "Door",
    [B_DOOR_TOP] = "Door",
    [B_BOOKSHELF] = "Bookshelf",
    [B_WORKBENCH] = "Workbench",
    [B_FURNACE] = "Furnace",
    [B_BELL] = "Bell",
    [B_PLASTER] = "Plaster",
    [B_AWNING] = "Awning",
    [B_FURNACE_LIT] = "Furnace",
    [B_SOIL] = "Tilled Soil",
    [B_WET_SOIL] = "Wet Soil",
    [B_WOOL] = "Wool",
    [B_RUNE_TABLE] = "Rune Table",
    [B_OBSIDIAN] = "Obsidian",
    [B_SPARK_ORE] = "Spark Ore",
    [B_SPARK_BLOCK] = "Spark Block",
    [B_LAMP] = "Spark Lamp",
    [B_KEG] = "Powder Keg",
    [B_GOLD_ORE] = "Gold Ore",
    [B_PALE_PLANKS] = "Pale Planks",
    [B_RAIN_PLANKS] = "Rainforest Planks",
    [B_IRON_BLOCK] = "Iron Block",
    [B_GOLD_BLOCK] = "Gold Block",
    [B_EMBER_ROCK] = "Ember Rock",
    [B_EMBER_BRICKS] = "Ember Bricks",
    [B_GLOWROCK] = "Glowrock",
    [B_BLOSSOM_LEAVES] = "Blossom Leaves",
    [B_PUMPKIN] = "Pumpkin",
    [B_LAVA] = "Lava",
    [B_LAMP_LIT] = "Spark Lamp",
    [B_ASH_SAND] = "Ash Sand",
    [B_QUARTZ_ORE] = "Quartz Ore",
    [B_QUARTZ] = "Quartz Block",
    [B_TOAD_CAP] = "Toadstool Cap",
    [B_TOAD_STEM] = "Toadstool Stem",
    [B_MOULD] = "Mould",
    [B_DARK_LEAVES] = "Dark Leaves",
    [B_DARK_LOG] = "Dark Log",
    [B_COAL_BLOCK] = "Coal Block",
    [B_CRYSTAL_BLOCK] = "Crystal Block",
    [B_RED_WOOL] = "Red Wool",
    [B_BLUE_WOOL] = "Blue Wool",
    [B_YELLOW_WOOL] = "Yellow Wool",
    [B_GREEN_WOOL] = "Green Wool",
    [B_BLACK_WOOL] = "Black Wool",
    [B_JACK] = "Pumpkin Lantern",
    [B_MELON] = "Melon",
    [B_EMBER_MOSS] = "Ember Moss",
    [B_EMBER_STALK] = "Ember Stalk",
    [B_EMBER_CAP] = "Ember Cap",
    [B_POLISHED] = "Polished Stone",
    [B_BEDROCK] = "Bedrock",
    [B_COBBLED_SLATE] = "Cobbled Slate",
    [B_SLATE_BRICKS] = "Slate Bricks",
    [B_SLATE_TILES] = "Slate Tiles",
    [B_SLATE_COAL] = "Slate Coal Ore",
    [B_SLATE_IRON] = "Slate Iron Ore",
    [B_SLATE_COPPER] = "Slate Copper Ore",
    [B_SLATE_GOLD] = "Slate Gold Ore",
    [B_SLATE_SPARK] = "Slate Spark Ore",
    [B_SLATE_AMBER] = "Slate Amber Ore",
    [B_DRIPSTONE] = "Dripstone",
    [B_MOSS] = "Moss",
    [B_GEODE] = "Geode Crystal",
    [B_TUFF] = "Tuff",
    [B_CAGE] = "Monster Cage",
    [B_MURK] = "Murk",
    [B_MURK_HORN] = "Murk Horn",
};

const uint8_t BLOCK_HARDNESS[B_COUNT] = {
    [B_GRASS] = 12,
    [B_DIRT] = 10,
    [B_STONE] = 30,
    [B_SAND] = 10,
    [B_LOG] = 40,
    [B_LEAVES] = 4,
    [B_PLANKS] = 40,
    [B_COAL_ORE] = 60,
    [B_AMBER_ORE] = 60,
    [B_GRAVEL] = 12,
    [B_CLAY] = 12,
    [B_SANDSTONE] = 16,
    [B_SNOW] = 4,
    [B_ICE] = 10,
    [B_SLATE] = 60,
    [B_COBBLE] = 40,
    [B_BRICKS] = 30,
    [B_MOSSY_BRICKS] = 30,
    [B_NEEDLES] = 4,
    [B_IRON_ORE] = 60,
    [B_COPPER_ORE] = 60,
    [B_CRYSTAL_ORE] = 60,
    [B_MUD] = 10,
    [B_PEAT] = 10,
    [B_DRY_GRASS] = 12,
    [B_RED_SAND] = 10,
    [B_SCREE] = 12,
    [B_PACKED_SNOW] = 4,
    [B_PACKED_ICE] = 10,
    [B_CHALK] = 15,
    [B_RED_ROCK] = 25,
    [B_OCHRE_ROCK] = 25,
    [B_CREAM_ROCK] = 25,
    [B_BASALT] = 25,
    [B_MARBLE] = 30,
    [B_FLINT] = 30,
    [B_PALE_LOG] = 40,
    [B_PALE_LEAVES] = 4,
    [B_SAVANNA_LOG] = 40,
    [B_SAVANNA_LEAVES] = 4,
    [B_RAIN_LOG] = 40,
    [B_RAIN_LEAVES] = 4,
    [B_AMBER_LEAVES] = 4,
    [B_RUST_LEAVES] = 4,
    [B_REEDS] = 1,
    [B_BERRY_BUSH] = 1,
    [B_THORN] = 8,
    [B_GLASS] = 6,
    [B_CLAY_TILES] = 25,
    [B_LANTERN] = 6,
    [B_CHEST] = 50,
    [B_CINDER] = 8,
    [B_GLOAM] = 30,
    [B_GLOW_MOSS] = 8,
    [B_GLOWCAP_STALK] = 4,
    [B_GLOWCAP] = 4,
    [B_BONE] = 40,
    [B_RIFT_STONE] = 100,
    [B_UMBRITE_ORE] = 60,
    [B_RUIN_BRICKS] = 40,
    [B_PATH] = 13,
    [B_WHEAT] = 1,
    [B_HAY] = 10,
    [B_DARK_PLANKS] = 40,
    [B_SAVANNA_PLANKS] = 40,
    [B_DOOR] = 60,
    [B_DOOR_TOP] = 60,
    [B_BOOKSHELF] = 30,
    [B_WORKBENCH] = 50,
    [B_FURNACE] = 70,
    [B_BELL] = 100,
    [B_PLASTER] = 30,
    [B_AWNING] = 16,
    [B_FURNACE_LIT] = 70,
    [B_SOIL] = 12,
    [B_WET_SOIL] = 12,
    [B_WOOL] = 16,
    [B_RUNE_TABLE] = 100,
    [B_OBSIDIAN] = 255,
    [B_SPARK_ORE] = 60,
    [B_SPARK_BLOCK] = 100,
    [B_LAMP] = 6,
    [B_KEG] = 1,
    [B_SLIME] = 1,
    [B_STONE_BRICKS] = 30,
    [B_PALE_STONE] = 60,
    [B_VIOLET] = 30,
    [B_CORAL + 0] = 30,
    [B_CORAL + 1] = 30,
    [B_CORAL + 2] = 30,
    [B_CORAL + 3] = 30,
    [B_CORAL + 4] = 30,
    [B_EMBERITE_ORE] = 250,
    [B_SEA_STONE] = 30,
    [B_SEA_BRICKS] = 30,
    [B_TUFF_BRICKS] = 30,
    [B_SEA_DARK] = 30,
    [B_SEA_LAMP] = 6,
    [B_GOLD_ORE] = 60,
    [B_PALE_PLANKS] = 40,
    [B_RAIN_PLANKS] = 40,
    [B_IRON_BLOCK] = 100,
    [B_GOLD_BLOCK] = 60,
    [B_EMBER_ROCK] = 8,
    [B_EMBER_BRICKS] = 40,
    [B_GLOWROCK] = 6,
    [B_BLOSSOM_LEAVES] = 4,
    [B_PUMPKIN] = 20,
    [B_LAMP_LIT] = 6,
    [B_ASH_SAND] = 10,
    [B_QUARTZ_ORE] = 60,
    [B_QUARTZ] = 16,
    [B_TOAD_CAP] = 4,
    [B_TOAD_STEM] = 4,
    [B_MOULD] = 12,
    [B_DARK_LEAVES] = 4,
    [B_DARK_LOG] = 40,
    [B_COAL_BLOCK] = 100,
    [B_CRYSTAL_BLOCK] = 100,
    [B_RED_WOOL] = 16,
    [B_BLUE_WOOL] = 16,
    [B_YELLOW_WOOL] = 16,
    [B_GREEN_WOOL] = 16,
    [B_BLACK_WOOL] = 16,
    [B_JACK] = 20,
    [B_MELON] = 20,
    [B_EMBER_MOSS] = 8,
    [B_EMBER_STALK] = 40,
    [B_EMBER_CAP] = 20,
    [B_POLISHED] = 30,
    [B_COBBLED_SLATE] = 70,
    [B_SLATE_BRICKS] = 70,
    [B_SLATE_TILES] = 70,
    [B_SLATE_COAL] = 90,
    [B_SLATE_IRON] = 90,
    [B_SLATE_COPPER] = 90,
    [B_SLATE_GOLD] = 90,
    [B_SLATE_SPARK] = 90,
    [B_SLATE_AMBER] = 90,
    [B_DRIPSTONE] = 30,
    [B_MOSS] = 2,
    [B_GEODE] = 30,
    [B_TUFF] = 30,
    [B_CAGE] = 100,
    [B_MURK] = 4,
    [B_MURK_HORN] = 60,
};

uintptr_t world_lay_from;
int world_lay[WORLD_MAPS] = {[MAP_BLOCKS] = 768, [MAP_COLS] = 32, [MAP_GAPS] = 32, [MAP_BARE] = 1408, [MAP_TOPS] = 768, 1024, 32};

void *cache_place(void *room, uintptr_t from, int lay)
{
    const uintptr_t to = (from + (uintptr_t)lay) & (CACHE_WAY - 32);     /* (whole cache lines) */
    return (uint8_t *)room + ((to - (uintptr_t)room) & (CACHE_WAY - 1));
}

static uint8_t *map_alloc(World *w, int i, uint32_t size)
{
    w->had[i] = calloc(size + CACHE_WAY - 1, 1);
    return w->had[i] ? cache_place(w->had[i], world_lay_from, world_lay[i]) : 0;
}

int world_alloc(World *w)
{
    memset(w->shapes, 0, sizeof w->shapes);
    w->shapes_made = 0;
    int ok = (w->blocks = map_alloc(w, MAP_BLOCKS, WORLD_VOLUME)) != 0;
    for (int i = 0; i < TOP_LEVELS; i++)
        ok &= (w->tops[i] = map_alloc(w, MAP_TOPS + i, TOP_SIZE(i))) != 0;
    ok &= (w->gaps = (uint16_t *)(void *)map_alloc(w, MAP_GAPS, TOP_SIZE(TOP_LEVELS - 1) * 2)) != 0;
    ok &= (w->cols = map_alloc(w, MAP_COLS, WORLD_XZ * WORLD_XZ)) != 0;
    ok &= (w->bare = (uint16_t *)(void *)map_alloc(w, MAP_BARE, WORLD_XZ * WORLD_XZ * 2)) != 0;
    w->top = 0;
    w->seed = 0;
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            w->slot_cx[i][k] = i, w->slot_cz[i][k] = k;
    w->edits = 0;
    w->n_edits = w->cap_edits = 0;
    w->chunks_made = 0;
    w->spawn_x = w->spawn_z = 0;
    w->hand_built = 0;
    w->half = 0;
    w->realm = REALM_SURFACE;
    memset(w->kept, 0, sizeof w->kept);
    if (ok)
        return 0;
    world_free(w);
    return -1;
}

/* ---- the shaped blocks, a list for each chunk in the window ---- */

static ShapeSlot *shapes_of(World *w, int x, int z)
{
    return &w->shapes[chunk_of(x) & (SLOTS - 1)][chunk_of(z) & (SLOTS - 1)];
}

static uint16_t in_chunk(int x, int y, int z)
{
    return (uint16_t)((x & (CHUNK - 1)) << 10 | (z & (CHUNK - 1)) << 6 | y);
}

static uint32_t lists_made;                  /* (one count for all lists of all worlds) */

/* A village's chunk has some 240 of them, and the same cells are asked for in every picture (who walks there, the stairs'
 * neighbours): the last answers are kept, "none" too. */
/* where `at` is in a chunk's list, or would go: they lie in order */
static int shape_no(const ShapeSlot *s, uint16_t at)
{
    int from = 0, n = s->n;
    while (n > 0) {
        const int half = n >> 1;
        if (s->at[from + half] < at)
            from += half + 1, n -= half + 1;
        else
            n = half;
    }
    return from;
}

Block world_shape(const World *w, int x, int y, int z)
{
    enum { KEPT = 256 };
    static struct { uint32_t made; uint16_t at; Block id; } kept[KEPT];
    const ShapeSlot *s = &w->shapes[chunk_of(x) & (SLOTS - 1)][chunk_of(z) & (SLOTS - 1)];
    const uint16_t at = in_chunk(x, y, z);
    if (!(s->cols[at >> 11] >> (at >> 6 & 31) & 1))
        return B_AIR;
    const uint32_t k = (at ^ at >> 5 ^ s->made * 37u) & (KEPT - 1);
    if (kept[k].made != s->made || kept[k].at != at) {
        const int i = shape_no(s, at);
        kept[k].made = s->made, kept[k].at = at, kept[k].id = i < s->n && s->at[i] == at ? s->id[i] : B_AIR;
    }
    return kept[k].id;
}

int world_shape_over(const World *w, int x, int y, int z)
{
    const ShapeSlot *s = &w->shapes[chunk_of(x) & (SLOTS - 1)][chunk_of(z) & (SLOTS - 1)];
    const int col = in_chunk(x, 0, z) >> 6;
    if (s->cols[col >> 5] >> (col & 31) & 1)
        for (int i = shape_no(s, (uint16_t)(col << 6 | (y < 0 ? 0 : y > 63 ? 63 : y))); i < s->n && s->at[i] >> 6 == col; i++)
            if ((s->at[i] & 63) >= y && shape_solid(s->id[i]))
                return 1;
    return 0;
}

/* b stands in the slot now: its textures are needed */
static int tex_note(World *w, uint32_t in[TEX_WORDS], Block b)
{
    const uint32_t *const has = block_tex_bits(b);
    uint32_t more = 0;
    for (int i = 0; i < TEX_WORDS; i++)
        more |= has[i] & ~in[i], in[i] |= has[i];
    if (more)
        w->tex_made++;
    return more != 0;
}
static uint32_t *tex_slot(World *w, int x, int z) { return w->tex_in[chunk_of(x) & (SLOTS - 1)][chunk_of(z) & (SLOTS - 1)]; }

/* what is known of what stands beside what, in this chunk and those round it: no longer (roof_look, render.c) */
static void stir(World *w, int x, int z)
{
    for (int i = -1; i <= 1; i++)
        for (int k = -1; k <= 1; k++)
            w->stirred[(chunk_of(x) + i) & (SLOTS - 1)][(chunk_of(z) + k) & (SLOTS - 1)]++;
}

/* b (a shaped block or B_AIR) at (x, y, z), in the list only */
static void put_shape(World *w, int x, int y, int z, Block b)
{
    ShapeSlot *s = shapes_of(w, x, z);
    const uint16_t at = in_chunk(x, y, z);
    const uint32_t bit = 1u << (at >> 6 & 31);
    if (!b && !(s->cols[at >> 11] & bit))
        return;
    const int i = shape_no(s, at), there = i < s->n && s->at[i] == at;
    if (b) {
        if (there && s->id[i] == b)
            return;
        if (!there) {
            if (s->n == s->cap) {
                const int cap = s->cap ? 2 * s->cap : 16;
                uint16_t *a = realloc(s->at, (size_t)cap * sizeof *a);
                if (!a)
                    return;                  /* (it is remembered all the same: world_edit) */
                s->at = a;
                Block *k = realloc(s->id, (size_t)cap * sizeof *k);
                if (!k)
                    return;
                s->id = k, s->cap = (uint16_t)cap;
            }
            memmove(s->at + i + 1, s->at + i, (size_t)(s->n - i) * sizeof *s->at);
            memmove(s->id + i + 1, s->id + i, (size_t)(s->n - i) * sizeof *s->id);
            s->at[i] = at, s->n++;
            s->cols[at >> 11] |= bit;
        }
        s->id[i] = b;
        tex_note(w, tex_slot(w, x, z), b);
    } else {
        if (!there)
            return;
        s->n--;
        memmove(s->at + i, s->at + i + 1, (size_t)(s->n - i) * sizeof *s->at);
        memmove(s->id + i, s->id + i + 1, (size_t)(s->n - i) * sizeof *s->id);
        if (!((i < s->n && s->at[i] >> 6 == at >> 6) || (i && s->at[i - 1] >> 6 == at >> 6)))
            s->cols[at >> 11] &= ~bit;
    }
    s->made = ++lists_made;
    w->shapes_made++;
}

static void forget_shapes(World *w, int free_them)
{
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++) {
            ShapeSlot *s = &w->shapes[i][k];
            if (free_them) {
                free(s->at), free(s->id);
                s->at = 0, s->id = 0, s->cap = 0;
            }
            s->n = 0, s->made = ++lists_made;
            memset(s->cols, 0, sizeof s->cols);
        }
    w->shapes_made++;
}

static int whole(Block b) { return (block_solid(b) && !block_shaped(b)) || shape_observer(b) || shape_dispenser(b); }

/* Do the stairs b at (x, y, z) go round a corner there? (world_joins) */
static int corner(const World *w, int x, int y, int z, Block b)
{
    const int side = stairs_side(b), down = stairs_down(b);
    for (int in = 0; in < 2; in++) {                /* what is behind it bends it outwards, what is before it inwards */
        const int to = in ? side_across(side) : side;
        const Block n = world_get(w, x + SIDE_STEP[to][0], y, z + SIDE_STEP[to][1]);
        if (!shape_stairs(n) || stairs_down(n) != down || (stairs_side(n) < SIDE_N) == (side < SIDE_N))
            continue;
        const int turn = stairs_side(n), by = in ? turn : side_across(turn);
        const Block m = world_get(w, x + SIDE_STEP[by][0], y, z + SIDE_STEP[by][1]);
        if (!shape_stairs(m) || stairs_down(m) != down || stairs_side(m) != side)
            return 1 + 4 * in + turn;
    }
    return 0;
}

int world_buried(const World *w, int x, int y, int z, Block b, int joins)
{
    const int stairs = shape_stairs(b), high = stairs ? stairs_down(b) : slab_up(b), side = stairs ? stairs_side(b) : -1;     /* high: its slab is the upper half */
    int m = 0;
    for (int s = 0; s < 6; s++) {
        const int nx = s < 4 ? x + SIDE_STEP[s][0] : x, ny = s < 4 ? y : y + 2 * s - 9, nz = s < 4 ? z + SIDE_STEP[s][1] : z;
        const Block n = world_get(w, nx, ny, nz);
        const int bit = 1 << (s < 2 ? s : s < 4 ? s + 2 : s - 2);
        if (n == B_AIR)
            continue;
        if (whole(n) && leaf_kind(n) < 0)
            m |= bit | bit << 8;
        else if (s < 4 && shape_slab(n) && slab_up(n) == high)
            m |= bit;
        else if (s < 4 && shape_stairs(n) && stairs_down(n) == high) {
            m |= bit;
            const int same = stairs_side(n) == side && s != side && s != side_across(side), back = stairs && s == side && stairs_side(n) == side_across(side);
            if (!joins && (same || back) && (corner(w, nx, ny, nz, n) + 3) / 4 != 1)      /* (not a corner of a quarter alone) */
                m |= bit << 8;
        }
    }
    return m;
}

/* Does a gate lie along the side s, as what is beside it needs to join on? */
static int gate_along(Block n, int s) { return shape_fgate(n) && (((n - S_FGATE) & 3) >= SIDE_N) == (s < SIDE_N); }

int world_joins(const World *w, int x, int y, int z, Block b)
{
    int joins = 0;
    if (b == B_GLASS || b == S_PANE) {           /* where it goes on, or its edge is not seen */
        for (int s = 0; s < 6; s++) {
            const Block n = s < 4 ? world_get(w, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]) : world_get(w, x, y + 2 * s - 9, z);
            joins |= (n == b || whole(n) || (b == S_PANE && n == B_GLASS)) << s;
        }
        return joins;
    }
    if (b == B_LANTERN) {                        /* it hangs if it can and need not stand */
        const Block up = world_get(w, x, y + 1, z);
        return !block_solid(world_get(w, x, y - 1, z)) && block_solid(up) && up != B_LANTERN;
    }
    if (b == B_CHEST) {                          /* it looks away from the wall behind it */
        static const uint8_t TRY[4] = {SIDE_N, SIDE_S, SIDE_W, SIDE_E};
        int best = SIDE_N, most = -1;
        for (int k = 0; k < 4; k++) {
            const int8_t *d = SIDE_STEP[TRY[k]];
            const int n = 2 * !block_solid(world_get(w, x + d[0], y, z + d[1])) + block_solid(world_get(w, x - d[0], y, z - d[1]));
            if (n > most)
                most = n, best = TRY[k];
        }
        return best;
    }
    if (b == S_FENCE)
        for (int s = 0; s < 4; s++) {
            const Block n = world_get(w, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]);
            if (n == S_FENCE || n == B_GLASS || whole(n) || gate_along(n, s))
                joins |= 1 << s;
        }
    if (shape_wall(b)) {
        for (int s = 0; s < 4; s++) {
            const Block n = world_get(w, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]);
            if (shape_wall(n) || n == B_GLASS || n == S_PANE || whole(n) || gate_along(n, s))
                joins |= 1 << s;
        }
        return joins | (block_firm(world_get(w, x, y + 1, z)) ? 16 : 0);
    }
    if (shape_stairs(b))
        return corner(w, x, y, z, b);
    if (shape_fixture(b))
        return fixture_look(w->fixtures, w->realm, x, y, z, b);
    if (b == S_STALK) {                          /* it goes on into more of itself, its blooms and what it grows on */
        for (int s = 0; s < 6; s++) {
            const Block n = s < 4 ? world_get(w, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]) : world_get(w, x, y + (s == 4 ? 1 : -1), z);
            joins |= (n == S_STALK || n == S_BLOOM || (s == 5 && n == B_PALE_STONE)) << s;
        }
        return joins;
    }
    if (shape_crop(b) && crop_kind(b) >= CROP_MELON && crop_stage(b) == CROP_STAGES - 1) {      /* a stem leans to its fruit */
        for (int s = 0; s < 4; s++)
            if (world_get(w, x + SIDE_STEP[s][0], y, z + SIDE_STEP[s][1]) == (crop_kind(b) == CROP_MELON ? B_MELON : B_PUMPKIN))
                return 1 + s;
        return 0;
    }
    if (shape_wire(b))
        for (int s = 0; s < 4; s++) {
            const int nx = x + SIDE_STEP[s][0], nz = z + SIDE_STEP[s][1];
            const Block n = world_get(w, nx, y, nz);
            if (shape_wire(n) || shape_spark(n) || shape_compare(n) || shape_observer(n) || shape_dispenser(n) || shape_hopper(n) || shape_sensor(n) || n == B_SPARK_BLOCK || n == B_LAMP || n == B_LAMP_LIT || n == B_KEG ||
                shape_door(n) || shape_piston(n) ||
                (block_firm(n) && !block_shaped(n) ? !block_firm(world_get(w, x, y + 1, z)) && shape_wire(world_get(w, nx, y + 1, nz))
                                                   : shape_wire(world_get(w, nx, y - 1, nz))))
                joins |= 1 << s;
        }
    return joins;
}

fix world_floor(const World *w, fix x, fix y, fix z)
{
    const int bx = FLOOR(x), bz = FLOOR(z);
    fix top = INT32_MIN;
    for (int by = FLOOR(y) - 1; by <= FLOOR(y); by++) {
        const Block b = world_get(w, bx, by, bz);
        if (!block_shaped(b)) {
            if (by == FLOOR(y) && block_solid(b))
                top = FIX(by + 1);
            continue;
        }
        if (by < FLOOR(y) && !shape_tall(b))
            continue;
        ShapeBox box[SHAPE_BUMPS];
        const int n = shape_bumps(b, world_joins(w, bx, by, bz, b), box);
        for (int i = 0; i < n; i++) {
            fix lo[3], hi[3];
            const fix at[3] = {x - FIX(bx), y - FIX(by), z - FIX(bz)};
            int in = 1;
            for (int k = 0; k < 3; k++) {
                lo[k] = box[i].lo[k] * (FIX_ONE / 16), hi[k] = box[i].hi[k] * (FIX_ONE / 16);
                in &= at[k] >= lo[k] && at[k] < hi[k];
            }
            if (in && FIX(by) + hi[1] > top)
                top = FIX(by) + hi[1];
        }
    }
    return top;
}

int world_in_solid(const World *w, fix x, fix y, fix z) { return world_floor(w, x, y, z) != INT32_MIN; }

int world_lit_near(const World *w, int x, int y, int z, int r)
{
    for (int cx = chunk_of(x - r); cx <= chunk_of(x + r); cx++)
        for (int cz = chunk_of(z - r); cz <= chunk_of(z + r); cz++) {
            const ShapeSlot *s = &w->shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)];
            if (!world_loaded(w, cx * CHUNK, cz * CHUNK))
                continue;
            for (int i = 0; i < s->n; i++) {
                const int dx = cx * CHUNK + (s->at[i] >> 10) - x, dz = cz * CHUNK + (s->at[i] >> 6 & 15) - z;
                const int dy = (s->at[i] & 63) - y;
                if ((shape_torch(s->id[i]) || block_shines(s->id[i])) && (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz) + (dy < 0 ? -dy : dy) <= r)
                    return 1;
            }
        }
    for (int dx = -r; dx <= r; dx++)
        for (int dz = -r; dz <= r; dz++) {
            const int up = r - (dx < 0 ? -dx : dx) - (dz < 0 ? -dz : dz);
            if (up < 0 || !world_loaded(w, x + dx, z + dz))
                continue;
            const uint8_t *col = &w->blocks[WIDX(x + dx, 0, z + dz)];
            const int hi = y + up < WORLD_H ? y + up : WORLD_H - 1;
            for (int k = y > up ? y - up : 0; k <= hi; k++)
                if (block_shines(col[k]))
                    return 1;
        }
    return 0;
}

static void forget_edits(World *w)
{
    for (int i = 0; i < w->n_edits; i++) {
        free(w->edits[i].at);
        free(w->edits[i].block);
    }
    w->n_edits = 0;
}

void world_forget_window(World *w)
{
    w->half = 0, w->top = 0;
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            w->slot_cx[i][k] = w->slot_cz[i][k] = NO_CHUNK;
}

void world_to_realm(World *w, int realm)
{
    if (realm == w->realm)
        return;
    w->kept[w->realm].e = w->edits, w->kept[w->realm].n = w->n_edits, w->kept[w->realm].cap = w->cap_edits;
    w->edits = w->kept[realm].e, w->n_edits = w->kept[realm].n, w->cap_edits = w->kept[realm].cap;
    w->kept[realm].e = 0, w->kept[realm].n = w->kept[realm].cap = 0;
    w->realm = realm;
    w->half = 0;                       /* a half-made chunk is of the other realm: drop it */
}

void world_clear(World *w)
{
    memset(w->blocks, 0, WORLD_VOLUME);
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            w->slot_cx[i][k] = i, w->slot_cz[i][k] = k;
    forget_shapes(w, 0);
    for (int r = REALMS - 1; r >= 0; r--)      /* (the surface last: it is left in use) */
        world_to_realm(w, r), forget_edits(w);
    w->hand_built = 1;
    world_refresh(w);
}

void world_free(World *w)
{
    forget_shapes(w, 1);
    for (int r = REALMS - 1; r >= 0; r--) {
        world_to_realm(w, r);
        forget_edits(w);
        free(w->edits);
        w->edits = 0;
        w->cap_edits = 0;
    }
    for (int i = 0; i < WORLD_MAPS; i++)
        free(w->had[i]), w->had[i] = 0;
    for (int i = 0; i < TOP_LEVELS; i++)
        w->tops[i] = 0;
    w->blocks = w->cols = 0;
    w->gaps = w->bare = 0;
}

/* 1 + the highest block's y in column (x, z); 0 if all air. Columns start on 32-byte boundaries (map_alloc, WIDX), so they are read 4 blocks at a
 * time from the top; the highest non-air byte of a word is its highest block (little
 * endian). */
typedef uint32_t __attribute__((may_alias)) word4;
static uint8_t column_height(const World *w, int x, int z)
{
    const word4 *col = (const word4 *)(const void *)(w->blocks + WIDX(x, 0, z));
    for (int q = WORLD_H / 4; --q >= 0;)
        if (col[q])
            return (uint8_t)(4 * q + ((31 - __builtin_clz(col[q])) >> 3) + 1);
    return 0;
}

/* Column (x, z)'s tallest empty stretch under its top (world.h: bare; what is over that if there
 * is none), a word of four blocks at a time. */
static uint16_t column_bare(const World *w, int x, int z)
{
    const word4 *const col = (const word4 *)(const void *)(w->blocks + WIDX(x, 0, z));
    const uint8_t *const at = (const uint8_t *)col;
    const int high = w->cols[COL_AT(x, z)];
    int lo = high, n = 0, from = 0;
    if (high && at[high - 1] == B_WATER) {         /* (the sea or a pond: down to its bottom) */
        while (lo && (at[lo - 1] == B_WATER || !at[lo - 1]))
            lo--;
        return (uint16_t)(lo | BARE_WET | (WORLD_H - lo) << 8);
    }
    for (int y = 0; y < high;) {
        if (!(y & 3)) {
            const word4 four = col[y >> 2];
            if (!four) {
                y += 4;
                continue;
            }
            if (!((four - 0x01010101u) & ~four & 0x80808080u)) {     /* no air in it (up to `high` there is a block) */
                if (y - from > n)
                    lo = from, n = y - from;
                from = y += 4;
                continue;
            }
        }
        if (at[y]) {
            if (y - from > n)
                lo = from, n = y - from;
            from = y + 1;
        }
        y++;
    }
    return (uint16_t)(n ? lo | n << 8 : high | (WORLD_H - high) << 8);
}

/* The finest patch holding column (x, z): the highest of its columns. */
static uint8_t finest_height(const World *w, int x, int z)
{
    const int n = 1 << FINEST_LOG;
    uint8_t top = 0;
    x &= -n, z &= -n;
    for (int i = x; i < x + n; i++)
        for (int k = z; k < z + n; k++)
            if (w->cols[COL_AT(i, k)] > top)
                top = w->cols[COL_AT(i, k)];
    return top;
}

/* The empty stretch of the finest patch holding column (x, z) (world.h: gaps). */
static void find_gap(World *w, int x, int z)
{
    const int n = 1 << FINEST_LOG, at = TOP_IDX(TOP_LEVELS - 1, x, z);
    word4 all[WORLD_H / 4] = {0};
    x &= -n, z &= -n;
    for (int i = x; i < x + n; i++)
        for (int k = z; k < z + n; k++) {
            const word4 *const col = (const word4 *)(const void *)(w->blocks + WIDX(i, 0, k));
            for (int q = 0; q < WORLD_H / 4; q += 4)
                all[q] |= col[q], all[q + 1] |= col[q + 1], all[q + 2] |= col[q + 2], all[q + 3] |= col[q + 3];
        }
    const uint8_t *const full = (const uint8_t *)all;
    int lo = 0, hi = 0;
    for (int y = 0, from = 0; y <= WORLD_H; y++)
        if (y == WORLD_H || full[y]) {
            if (y - from > hi - lo)
                lo = from, hi = y;
            from = y + 1;
        }
    w->gaps[at] = (uint16_t)(lo | hi << 8);
}

/* A level-i patch's height (i below the finest): the highest of its four quarters. */
static uint8_t level_height(const World *w, int i, int x, int z)
{
    const int h = 1 << TOP_LOG(i + 1);
    x &= -2 * h, z &= -2 * h;
    const uint8_t *q = w->tops[i + 1];
    uint8_t top = 0;
    for (int a = x; a < x + 2 * h; a += h)
        for (int b = z; b < z + 2 * h; b += h)
            if (q[TOP_IDX(i + 1, a, b)] > top)
                top = q[TOP_IDX(i + 1, a, b)];
    return top;
}

void world_refresh_chunk(World *w, int cx, int cz)
{
    const int x0 = cx * CHUNK, z0 = cz * CHUNK, f = TOP_LEVELS - 1;
    for (int x = x0; x < x0 + CHUNK; x++)
        for (int z = z0; z < z0 + CHUNK; z++)
            w->cols[COL_AT(x, z)] = column_height(w, x, z), w->bare[COL_IDX(x, z)] = column_bare(w, x, z);
    for (int x = x0; x < x0 + CHUNK; x += 1 << FINEST_LOG)
        for (int z = z0; z < z0 + CHUNK; z += 1 << FINEST_LOG)
            w->tops[f][TOP_IDX(f, x, z)] = finest_height(w, x, z);
    for (int x = x0; x < x0 + CHUNK && !realm_open(w->realm); x += 1 << FINEST_LOG)
        for (int z = z0; z < z0 + CHUNK; z += 1 << FINEST_LOG)
            find_gap(w, x, z);
    for (int i = f - 1; i >= 0; i--)
        for (int x = x0; x < x0 + CHUNK; x += 1 << TOP_LOG(i))
            for (int z = z0; z < z0 + CHUNK; z += 1 << TOP_LOG(i))
                w->tops[i][TOP_IDX(i, x, z)] = level_height(w, i, x, z);
    for (int x = x0; x < x0 + CHUNK; x += 1 << TOP_LOG(0))
        for (int z = z0; z < z0 + CHUNK; z += 1 << TOP_LOG(0))
            if (w->tops[0][TOP_IDX(0, x, z)] > w->top)
                w->top = w->tops[0][TOP_IDX(0, x, z)];
}

void world_refresh(World *w)
{
    const int f = TOP_LEVELS - 1;
    for (int sx = 0; sx < SLOTS; sx++)
        for (int sz = 0; sz < SLOTS; sz++) {
            uint32_t *const has = w->tex_in[sx][sz];
            uint8_t here[256] = {0};
            for (int x = sx * CHUNK; x < (sx + 1) * CHUNK; x++)
                for (int i = 0; i < CHUNK * WORLD_H; i++)
                    here[w->blocks[WIDX(x, 0, sz * CHUNK) + (uint32_t)i]] = 1;
            memset(has, 0, sizeof w->tex_in[0][0]);
            for (int i = 1; i < B_COUNT; i++)
                if (here[i])
                    tex_note(w, has, (Block)i);
            for (int i = 0; i < w->shapes[sx][sz].n; i++)
                tex_note(w, has, w->shapes[sx][sz].id[i]);
        }
    w->tex_made++, w->tex_put++;
    for (int x = 0; x < WORLD_XZ; x++)
        for (int z = 0; z < WORLD_XZ; z++)
            w->cols[COL_AT(x, z)] = column_height(w, x, z), w->bare[COL_IDX(x, z)] = column_bare(w, x, z);
    for (int x = 0; x < WORLD_XZ; x += 1 << FINEST_LOG)
        for (int z = 0; z < WORLD_XZ; z += 1 << FINEST_LOG)
            w->tops[f][TOP_IDX(f, x, z)] = finest_height(w, x, z);
    for (int x = 0; x < WORLD_XZ && !realm_open(w->realm); x += 1 << FINEST_LOG)
        for (int z = 0; z < WORLD_XZ; z += 1 << FINEST_LOG)
            find_gap(w, x, z);
    for (int i = f - 1; i >= 0; i--)
        for (int x = 0; x < WORLD_XZ; x += 1 << TOP_LOG(i))
            for (int z = 0; z < WORLD_XZ; z += 1 << TOP_LOG(i))
                w->tops[i][TOP_IDX(i, x, z)] = level_height(w, i, x, z);
    w->top = 0;
    for (int k = 0; k < TOP_SIZE(0); k++)
        if (w->tops[0][k] > w->top)
            w->top = w->tops[0][k];
}

static ChunkEdits *edits_of(World *w, int cx, int cz, int make)
{
    for (int i = 0; i < w->n_edits; i++)
        if (w->edits[i].cx == cx && w->edits[i].cz == cz)
            return &w->edits[i];
    if (!make)
        return 0;
    if (w->n_edits == w->cap_edits) {
        int cap = w->cap_edits ? 2 * w->cap_edits : 16;
        ChunkEdits *e = realloc(w->edits, (size_t)cap * sizeof *e);
        if (!e)
            return 0;
        w->edits = e, w->cap_edits = cap;
    }
    ChunkEdits *e = &w->edits[w->n_edits++];
    e->cx = cx, e->cz = cz, e->n = e->cap = 0, e->at = 0, e->block = 0;
    return e;
}

/* Remember a change; if memory runs out it is only lost when the chunk is made again. */
int world_remember(World *w, int x, int y, int z, Block b)
{
    if ((unsigned)y >= WORLD_H)
        return -1;
    ChunkEdits *e = edits_of(w, chunk_of(x), chunk_of(z), 1);
    if (!e)
        return -1;
    const uint16_t at = (uint16_t)((x & (CHUNK - 1)) << 10 | (z & (CHUNK - 1)) << 6 | y);
    for (int i = 0; i < e->n; i++)
        if (e->at[i] == at) {
            e->block[i] = b;
            return 0;
        }
    if (e->n == e->cap) {
        int cap = e->cap ? 2 * e->cap : 16;
        if (cap > 0xFFFF)
            return -1;
        uint16_t *a = realloc(e->at, (size_t)cap * sizeof *a);
        if (!a)
            return -1;
        e->at = a;
        Block *k = realloc(e->block, (size_t)cap * sizeof *k);
        if (!k)
            return -1;
        e->block = k, e->cap = (uint16_t)cap;
    }
    e->at[e->n] = at, e->block[e->n] = b, e->n++;
    return 0;
}

/* The same in another realm than the one in use. */
static int remember_there(World *w, int realm, int x, int y, int z, Block b)
{
    ChunkEdits *const e = w->edits;
    const int n = w->n_edits, cap = w->cap_edits;
    w->edits = w->kept[realm].e, w->n_edits = w->kept[realm].n, w->cap_edits = w->kept[realm].cap;
    const int bad = world_remember(w, x, y, z, b);
    w->kept[realm].e = w->edits, w->kept[realm].n = w->n_edits, w->kept[realm].cap = w->cap_edits;
    w->edits = e, w->n_edits = n, w->cap_edits = cap;
    return bad;
}

int world_twin_edits(World *w)
{
    const int realm = w->realm;
    int bad = 0;
    world_to_realm(w, REALM_SURFACE);
    for (int i = 0; i < w->n_edits; i++)
        for (int k = 0; k < w->edits[i].n; k++) {
            const ChunkEdits *const e = &w->edits[i];
            const int y = e->at[k] & 63;
            if (y < DEEP_BOTH)
                bad |= remember_there(w, REALM_DEEPS, e->cx * CHUNK + (e->at[k] >> 10), y + DEEP_UP, e->cz * CHUNK + (e->at[k] >> 6 & 15), e->block[k]);
        }
    world_to_realm(w, realm);
    return bad;
}

int world_edited(const World *w, int x, int y, int z) { return world_changed_to(w, x, y, z) >= 0; }

int world_changed_to(const World *w, int x, int y, int z)
{
    const int cx = chunk_of(x), cz = chunk_of(z);
    const uint16_t at = (uint16_t)((x & (CHUNK - 1)) << 10 | (z & (CHUNK - 1)) << 6 | y);
    for (int i = 0; i < w->n_edits; i++)
        if (w->edits[i].cx == cx && w->edits[i].cz == cz)
            for (int k = 0; k < w->edits[i].n; k++)
                if (w->edits[i].at[k] == at)
                    return w->edits[i].block[k];
    return -1;
}

void world_apply_edits(World *w, int cx, int cz)
{
    static uint8_t RAW_SHAPED[256], known;           /* the bytes that are no cubes */
    for (int i = 0; !known && i < 256; i++)
        RAW_SHAPED[i] = (uint8_t)(i >= RAW_CROP || block_shaped((Block)i));
    known = 1;
    /* the slot's last chunk's shaped blocks out; those just made, out of the blocks into the list */
    const int x0 = cx * CHUNK, z0 = cz * CHUNK;
    ShapeSlot *s = shapes_of(w, x0, z0);
    stir(w, x0, z0);
    if (s->n)
        s->n = 0, s->made = ++lists_made, memset(s->cols, 0, sizeof s->cols), w->shapes_made++;
    uint32_t *const has = tex_slot(w, x0, z0);
    uint8_t here[256] = {0};
    memset(has, 0, sizeof w->tex_in[0][0]), w->tex_made++;
    word4 cubes = 0;
    for (int x = x0; x < x0 + CHUNK; x++) {
        uint8_t *const row = w->blocks + WIDX(x, 0, z0);      /* a chunk's columns lie one after another */
        for (int q = 0; q < CHUNK * WORLD_H; q += 4) {
            const word4 four = *(const word4 *)(const void *)(row + q);
            if (!four || four == cubes)                       /* air, or four just looked at */
                continue;
            here[four & 255] = here[four >> 8 & 255] = here[four >> 16 & 255] = here[four >> 24] = 1;
            if (!(RAW_SHAPED[four & 255] | RAW_SHAPED[four >> 8 & 255] | RAW_SHAPED[four >> 16 & 255] | RAW_SHAPED[four >> 24])) {
                cubes = four;
                continue;
            }
            for (int k = q; k < q + 4; k++)
                if (RAW_SHAPED[row[k]]) {
                    const Block id = raw_block(row[k]);
                    row[k] = B_AIR;
                    put_shape(w, x, k % WORLD_H, z0 + k / WORLD_H, id);
                }
        }
    }
    for (int i = 1; i < 256; i++)
        if (here[i] && !RAW_SHAPED[i])
            tex_note(w, has, (Block)i);
    if (w->realm == REALM_SURFACE && !w->hand_built)
        worldgen_sea(w, cx, cz, put_shape);
    worldgen_put_late(w, cx, cz, put_shape);
    const ChunkEdits *e = edits_of(w, cx, cz, 0);
    if (!e)
        return;
    int doors = 0;
    for (int i = 0; i < e->n; i++) {
        const int x = x0 + (e->at[i] >> 10), z = z0 + ((e->at[i] >> 6) & 15), y = e->at[i] & 63;
        const Block b = block_plain(e->block[i]);
        w->blocks[WIDX(x, y, z)] = (uint8_t)(!block_shaped(b) ? b : shape_sea(b) ? B_WATER : B_AIR);
        tex_note(w, has, b);
        put_shape(w, x, y, z, block_shaped(b) ? b : B_AIR);
        doors += b == B_DOOR || b == B_DOOR_TOP;
    }
    /* what of the sea's plants lost its hold through that */
    for (int i = 0; i < s->n; i++)
        if (shape_sea(s->id[i])) {
            const int x = x0 + (s->at[i] >> 10), z = z0 + (s->at[i] >> 6 & 15), y = s->at[i] & 63;
            const uint8_t under = w->blocks[WIDX(x, y - 1, z)];
            const Block low = under == B_WATER ? world_shape(w, x, y - 1, z) : B_AIR;
            if (w->blocks[WIDX(x, y, z)] == B_WATER && (under == B_WATER ? s->id[i] == S_SEA_TALL_TOP ? low == S_SEA_TALL : s->id[i] >= S_KELP && s->id[i] < S_CORAL && (low == S_KELP || low == S_KELP_TOP) : under != B_AIR))
                continue;
            put_shape(w, x, y, z, B_AIR), i = -1;
        }
    /* doors from before 2.0 filled their cell: each along the side its walls run */
    for (int i = 0; doors && i < e->n; i++) {
        const Block b = e->block[i];
        if (b != B_DOOR && b != B_DOOR_TOP)
            continue;
        const int lx = e->at[i] >> 10, lz = e->at[i] >> 6 & 15, y = e->at[i] & 63;
        int walls[2] = {0, 0};
        for (int k = 0; k < 4; k++) {
            const int nx = lx + SIDE_STEP[k][0], nz = lz + SIDE_STEP[k][1];
            if ((unsigned)nx < CHUNK && (unsigned)nz < CHUNK) {
                const uint8_t n = w->blocks[WIDX(x0 + nx, y, z0 + nz)];
                walls[k >> 1] += block_solid(n) || block_door(n);
            }
        }
        const int side = walls[1] > walls[0] ? SIDE_W : SIDE_N;
        w->blocks[WIDX(x0 + lx, y, z0 + lz)] = B_AIR;
        put_shape(w, x0 + lx, y, z0 + lz, (Block)(S_DOOR + side + (b == B_DOOR_TOP ? 4 : 0)));
    }
}

int world_underground(const World *w, int x, int y, int z)
{
    if (w->realm != REALM_SURFACE)      /* under their rock sky everywhere, or never */
        return !realm_open(w->realm);
    if (!world_loaded(w, x, z))
        return 0;
    const uint8_t *col = w->blocks + WIDX(x, 0, z);
    for (int k = y + 1 < 0 ? 0 : y + 1; k < w->top && k < WORLD_H; k++)
        switch (col[k]) {
        case B_GRASS: case B_DIRT: case B_STONE: case B_SAND: case B_GRAVEL: case B_CLAY:
        case B_SANDSTONE: case B_SNOW: case B_SLATE: case B_COAL_ORE: case B_AMBER_ORE:
        case B_IRON_ORE: case B_COPPER_ORE: case B_CRYSTAL_ORE:
        case B_MUD: case B_PEAT: case B_DRY_GRASS: case B_RED_SAND: case B_SCREE:
        case B_PACKED_SNOW: case B_PACKED_ICE: case B_CHALK: case B_RED_ROCK: case B_OCHRE_ROCK:
        case B_CREAM_ROCK: case B_BASALT: case B_MARBLE: case B_FLINT: case B_SPARK_ORE: case B_GOLD_ORE: case B_MOULD:
        case B_DRIPSTONE: case B_MOSS: case B_TUFF: case B_GEODE:
            return 1;
        default:
            break;
        }
    return 0;
}

int world_in_dark(const World *w, int x, int y, int z)
{
    if (!world_underground(w, x, y, z))
        return 0;
    if (w->realm != REALM_SURFACE)
        return 1;
    /* rock overhead: is there a way out to the open sky close by, level or one step up? */
    static const int8_t WAY[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
    int out = 0;
    for (int k = 0; k < 8; k++)
        for (int d = 1, up = 0; d <= MOUTH; d++) {
            const int qx = x + WAY[k][0] * d, qz = z + WAY[k][1] * d;
            if (!world_loaded(w, qx, qz))
                break;
            if (world_get(w, qx, y + up, qz) != B_AIR && (up > 2 || world_get(w, qx, y + ++up, qz) != B_AIR))
                break;
            if (y + up >= w->cols[COL_AT(qx, qz)]) {
                out++;
                break;
            }
        }
    return out < 2;
}

int world_edit_count(const World *w)
{
    int n = 0;
    for (int i = 0; i < w->n_edits; i++)
        n += w->edits[i].n;
    for (int r = 0; r < REALMS; r++)
        for (int i = 0; i < w->kept[r].n; i++)
            n += w->kept[r].e[i].n;
    return n;
}

void world_edit(World *w, int x, int y, int z, Block b)
{
    if (!world_loaded(w, x, z) || (unsigned)y >= WORLD_H)
        return;
    world_remember(w, x, y, z, b);
    int there;
    const int twin = w->hand_built ? -1 : deep_twin(w->realm, y, &there);
    if (twin >= 0)
        remember_there(w, twin, x, there, z, b);
    world_set(w, x, y, z, block_plain(b));
}

void world_set(World *w, int x, int y, int z, Block b)
{
    if (!world_loaded(w, x, z) || (unsigned)y >= WORLD_H)
        return;
    stir(w, x, z);
    if (w->lit_n < LIT_CHANGES)
        w->lit_at[w->lit_n++] = WIDX(x, y, z);
    else
        w->lit_n = LIT_CHANGES + 1;
    w->tex_put += (uint32_t)tex_note(w, tex_slot(w, x, z), b);
    put_shape(w, x, y, z, block_shaped(b) ? b : B_AIR);
    if (block_shaped(b))
        b = shape_sea(b) ? B_WATER : B_AIR;
    w->blocks[WIDX(x, y, z)] = (uint8_t)b;
    if (!realm_open(w->realm))
        find_gap(w, x, z);
    uint8_t *const col = &w->cols[COL_AT(x, z)];
    if (b != B_AIR ? y + 1 > *col : y + 1 == *col)
        w->line_changed[(z & (WORLD_XZ - 1)) >> 5] |= 1u << (z & 31), w->cols_changed = 1;
    if (b != B_AIR) {
        if (y + 1 > *col)
            *col = (uint8_t)(y + 1);
        w->bare[COL_IDX(x, z)] = column_bare(w, x, z);
        for (int i = 0; i < TOP_LEVELS; i++) {
            uint8_t *t = &w->tops[i][TOP_IDX(i, x, z)];
            if (y + 1 > *t)
                *t = (uint8_t)(y + 1);
        }
        if (y + 1 > w->top)
            w->top = y + 1;
        return;
    }
    /* removing a block can only lower patches whose height it set, finest first */
    const int was_top = y + 1 == *col;
    if (was_top)
        *col = column_height(w, x, z);
    w->bare[COL_IDX(x, z)] = column_bare(w, x, z);
    if (!was_top)
        return;
    const int f = TOP_LEVELS - 1;
    uint8_t *t = &w->tops[f][TOP_IDX(f, x, z)];
    if (y + 1 != *t)
        return;
    *t = finest_height(w, x, z);
    for (int i = f - 1; i >= 0; i--) {
        t = &w->tops[i][TOP_IDX(i, x, z)];
        if (y + 1 != *t)
            return;
        *t = level_height(w, i, x, z);
    }
}

/* Where the ray from o along d meets the box (its corners in 16.16, from the ray's start), and
 * by which side: *axis, or -1 from inside it. 0: it doesn't within max. */
static int ray_box(const fix d[3], const fix lo[3], const fix hi[3], fix max, fix *t, int *axis)
{
    int64_t in = 0, out = max;
    *axis = -1;
    for (int i = 0; i < 3; i++) {
        if (d[i] > -8 && d[i] < 8) {
            if (lo[i] > 0 || hi[i] < 0)
                return 0;
            continue;
        }
        const int64_t a = ((int64_t)lo[i] * FIX_ONE) / d[i], b = ((int64_t)hi[i] * FIX_ONE) / d[i];
        const int64_t n = a < b ? a : b, f = a < b ? b : a;
        if (n > in)
            in = n, *axis = i;
        out = f < out ? f : out;
        if (in > out)
            return 0;
    }
    *t = (fix)in;
    return 1;
}

static Pick pick(const World *w, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist, int shaped);

Pick world_pick(const World *w, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist)
{
    return pick(w, ox, oy, oz, dx, dy, dz, max_dist, 0);
}

Pick world_aim(const World *w, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist)
{
    return pick(w, ox, oy, oz, dx, dy, dz, max_dist, 1);
}

/* the shaped block b in the cell p, if the ray meets the box round it */
static int pick_shape(const World *w, Block b, const int p[3], const fix o[3], const fix d[3], fix max, Pick *pk)
{
    ShapeBox s;
    shape_bounds(b, world_joins(w, p[0], p[1], p[2], b), &s);
    fix lo[3], hi[3], t;
    int axis;
    for (int i = 0; i < 3; i++)
        lo[i] = FIX(p[i]) + s.lo[i] * (FIX_ONE / 16) - o[i], hi[i] = FIX(p[i]) + s.hi[i] * (FIX_ONE / 16) - o[i];
    if (!ray_box(d, lo, hi, max, &t, &axis))
        return 0;
    int n[3] = {0, 0, 0};
    if (axis >= 0)
        n[axis] = d[axis] > 0 ? -1 : 1;
    else
        n[1] = 1;
    pk->hit = 1, pk->x = p[0], pk->y = p[1], pk->z = p[2];
    pk->nx = n[0], pk->ny = n[1], pk->nz = n[2], pk->dist = t;
    return 1;
}

static Pick pick(const World *w, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz, fix max_dist, int shaped)
{
    Pick pk = {0};
    fix o[3] = {ox, oy, oz}, d[3] = {dx, dy, dz};
    int p[3], step[3];
    int64_t tmax[3], tdelta[3];
    for (int i = 0; i < 3; i++) {
        p[i] = FLOOR(o[i]);
        step[i] = d[i] >= 0 ? 1 : -1;
        uint32_t a = (uint32_t)(d[i] < 0 ? -d[i] : d[i]);
        tdelta[i] = a ? (int64_t)(((uint64_t)1 << 32) / a) : ((int64_t)1 << 40);
        int64_t frac = o[i] & (FIX_ONE - 1);
        int64_t to_edge = d[i] > 0 ? FIX_ONE - frac : frac;
        tmax[i] = (to_edge * tdelta[i]) >> FIX_SHIFT;
    }
    if (shaped) {                       /* the one you stand in, too */
        const Block b = world_thing(w, p[0], p[1], p[2]);
        if (block_shaped(b) && !block_liquid(b) && pick_shape(w, b, p, o, d, max_dist, &pk))
            return pk;
    }
    for (int n = 0; n < 256; n++) {
        int i = tmax[0] <= tmax[1] ? (tmax[0] <= tmax[2] ? 0 : 2) : (tmax[1] <= tmax[2] ? 1 : 2);
        if (tmax[i] > max_dist)
            break;
        fix t = (fix)tmax[i];
        p[i] += step[i];
        tmax[i] += tdelta[i];
        const Block b = shaped ? world_thing(w, p[0], p[1], p[2]) : world_get(w, p[0], p[1], p[2]);
        if (block_shaped(b)) {
            if (shaped && !block_liquid(b) && pick_shape(w, b, p, o, d, max_dist, &pk))
                break;
            continue;
        }
        if (block_firm(b)) {
            pk.hit = 1;
            pk.x = p[0], pk.y = p[1], pk.z = p[2];
            int nrm[3] = {0, 0, 0};
            nrm[i] = -step[i];
            pk.nx = nrm[0], pk.ny = nrm[1], pk.nz = nrm[2];
            pk.dist = t;
            break;
        }
    }
    return pk;
}

uint32_t world_chunk_checksum(const World *w, int cx, int cz)
{
    uint32_t h = 2166136261u;
    for (int x = cx * CHUNK; x < cx * CHUNK + CHUNK; x++)
        for (int z = cz * CHUNK; z < cz * CHUNK + CHUNK; z++)
            for (int y = 0; y < WORLD_H; y++)
                h = (h ^ w->blocks[WIDX(x, y, z)]) * 16777619u;
    const ShapeSlot *s = &w->shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)];
    for (int i = 0; i < s->n; i++)
        h += ((uint32_t)s->at[i] << 8 | s->id[i]) * 2654435761u;
    return h;
}

uint32_t world_checksum(const World *w)
{
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < WORLD_VOLUME; i++)
        h = (h ^ w->blocks[i]) * 16777619u;
    return h;
}
