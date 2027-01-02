"""Make terrane_textures.tns, the texture pack file the game reads at its start, from a pack you
have: a .zip or folder in the layout block games use (assets/*/textures/block, item, entity), or a folder
of 16 x 16 PNGs under this game's own names. Nothing is downloaded, and no pack comes with this
game: whose pictures you use is up to you, and a file made from somebody's pack is for yourself,
not for passing on.

  py tools/make_textures.py PACK.zip            build/terrane_textures.tns from it
  py tools/make_textures.py FOLDER --out F.tns  the same, to another file
  py tools/make_textures.py --export FOLDER     the game's own pictures as PNGs: change some, and
                                                make a pack of the folder
  py tools/make_textures.py --show F.tns PNG    a sheet of what is in such a file

Copy the file beside terrane.tns; delete it there and the game has its own pictures again. Pictures
the pack doesn't have stay the game's own. Creatures get the pack's pictures and the shape those are
made for (tools/pack_creatures.py), so a file with some needs a game newer than 2.0; --no-creatures
leaves them out. Needs Pillow."""
import io, os, re, struct, sys, zipfile
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pack_creatures

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KEY = 0xF81F
MAGIC, MAGIC2 = b"TERRANE PICS 1\n\0", b"TERRANE PICS 2\n\0"
BLOCK, SPRITE, ITEM = 0, 1, 2
FOLDERS = {BLOCK: "blocks", SPRITE: "sprites", ITEM: "items"}
GRASS, LEAF, PINE, BIRCH = (145, 189, 89), (119, 171, 47), (97, 153, 97), (128, 167, 85)
DRY, RAIN, WATER = (191, 183, 85), (89, 201, 60), (63, 118, 228)

# our name: what it is called in a pack (the first there is), and a colour if it is kept grey
BLOCKS = {
    "GRASS TOP": ("grass_block_top grass_top", GRASS), "GRASS SIDE": ("grass_block_side grass_side", None), "DIRT": ("dirt", None),
    "STONE": ("stone", None), "SAND": ("sand", None), "LOG SIDE": ("oak_log log_oak", None), "LOG TOP": ("oak_log_top log_oak_top", None),
    "LEAVES": ("oak_leaves leaves_oak", LEAF), "PLANKS": ("oak_planks planks_oak", None), "WATER": ("water_still", WATER),
    "COAL ORE": ("coal_ore", None), "GRAVEL": ("gravel", None), "CLAY": ("clay", None), "SANDSTONE": ("sandstone sandstone_normal", None),
    "SANDSTONE TOP": ("sandstone_top", None), "SNOW": ("snow", None), "SNOW SIDE": ("grass_block_snow grass_side_snowed", None), "ICE": ("ice", None),
    "SLATE": ("deepslate", None), "COBBLE": ("cobblestone", None), "BRICKS": ("stone_bricks stonebrick", None), "CLAY TILES": ("bricks brick", None), "MOSSY BRICKS": ("mossy_stone_bricks stonebrick_mossy", None),
    "NEEDLES": ("spruce_leaves leaves_spruce", PINE), "IRON ORE": ("iron_ore", None), "COPPER ORE": ("copper_ore", None), "AMBER ORE": ("emerald_ore", None),
    "CRYSTAL ORE": ("lapis_ore", None), "UMBRITE ORE": ("deepslate_diamond_ore diamond_ore", None), "SCREE": ("andesite stone_andesite", None), "MUD": ("mud", None), "PEAT": ("podzol_top dirt_podzol_top", None), "DRY GRASS TOP": ("grass_block_top grass_top", DRY), "DRY GRASS SIDE": ("grass_block_side grass_side", None),
    "AMBER LEAVES": ("oak_leaves leaves_oak", "ours"), "RUST LEAVES": ("oak_leaves leaves_oak", "ours"),
    "RED SAND": ("red_sand", None), "PACKED SNOW": ("snow", None), "PACKED ICE": ("packed_ice ice_packed", None), "CHALK": ("calcite", None),
    "RED ROCK": ("red_terracotta hardened_clay_stained_red", None), "OCHRE ROCK": ("orange_terracotta hardened_clay_stained_orange", None),
    "CREAM ROCK": ("white_terracotta hardened_clay_stained_white", None), "BASALT SIDE": ("basalt_side", None), "BASALT TOP": ("basalt_top", None),
    "MARBLE": ("polished_diorite stone_diorite_smooth", None), "PALE LOG SIDE": ("birch_log log_birch", None), "PALE LOG TOP": ("birch_log_top log_birch_top", None),
    "PALE LEAVES": ("birch_leaves leaves_birch", BIRCH), "SAVANNA LOG SIDE": ("acacia_log log_acacia", None), "SAVANNA LOG TOP": ("acacia_log_top log_acacia_top", None),
    "SAVANNA LEAVES": ("acacia_leaves leaves_acacia", DRY), "RAIN LOG SIDE": ("jungle_log log_jungle", None), "RAIN LOG TOP": ("jungle_log_top log_jungle_top", None),
    "RAIN LEAVES": ("jungle_leaves leaves_jungle", RAIN), "THORN SIDE": ("cactus_side", None), "THORN TOP": ("cactus_top", None), "GLASS": ("glass", None),
    "GLOW MOSS": ("warped_nylium", None), "GLOW MOSS SIDE": ("warped_nylium_side", None), "STALK SIDE": ("warped_stem", None), "STALK TOP": ("warped_stem_top", None),
    "CAP TOP": ("warped_wart_block", None), "CAP UNDER": ("warped_wart_block", None), "CINDER": ("blackstone", None), "GLOAM": ("smooth_basalt", None), "RIFT STONE": ("crying_obsidian", None), "BONE SIDE": ("bone_block_side", None), "BONE TOP": ("bone_block_top", None),
    "RUIN BRICKS": ("polished_blackstone_bricks cracked_stone_bricks stonebrick_cracked", None), "PATH TOP": ("dirt_path_top grass_path_top", None), "HAY SIDE": ("hay_block_side", None),
    "HAY TOP": ("hay_block_top", None), "DARK PLANKS": ("dark_oak_planks planks_big_oak", None), "SAVANNA PLANKS": ("acacia_planks planks_acacia", None),
    "DOOR": ("oak_door_bottom door_wood_lower", None), "DOOR TOP": ("oak_door_top door_wood_upper", None), "BOOKSHELF": ("bookshelf", None),
    "WORKBENCH TOP": ("crafting_table_top", None), "WORKBENCH SIDE": ("crafting_table_side", None), "FURNACE": ("furnace_front furnace_front_off", None),
    "FURNACE LIT": ("furnace_front_on", None), "SOIL": ("farmland farmland_dry", None), "WET SOIL": ("farmland_moist farmland_wet", None),
    "WOOL": ("white_wool wool_colored_white", None), "RUNE TOP": ("enchanting_table_top", None), "RUNE SIDE": ("enchanting_table_side", None),
    "OBSIDIAN": ("obsidian", None), "SPARK ORE": ("redstone_ore", None), "SPARK BLOCK": ("redstone_block", None), "LAMP": ("redstone_lamp redstone_lamp_off", None),
    "LAMP LIT": ("redstone_lamp_on", None), "KEG SIDE": ("tnt_side", None), "KEG TOP": ("tnt_top", None), "GOLD ORE": ("gold_ore", None),
    "PALE PLANKS": ("birch_planks planks_birch", None), "RAIN PLANKS": ("jungle_planks planks_jungle", None), "IRON BLOCK": ("iron_block", None),
    "GOLD BLOCK": ("gold_block", None), "COAL BLOCK": ("coal_block", None), "CRYSTAL BLOCK": ("lapis_block", None), "EMBER ROCK": ("netherrack", None),
    "EMBER BRICKS": ("nether_bricks nether_brick", None), "GLOWROCK": ("glowstone", None), "LAVA": ("lava_still", None), "ASH SAND": ("soul_sand", None),
    "QUARTZ ORE": ("nether_quartz_ore quartz_ore", None), "QUARTZ": ("quartz_block_side", None), "BLOSSOM LEAVES": ("cherry_leaves", None),
    "DARK LEAVES": ("dark_oak_leaves leaves_big_oak", LEAF), "DARK LOG SIDE": ("dark_oak_log log_big_oak", None), "DARK LOG TOP": ("dark_oak_log_top log_big_oak_top", None),
    "PUMPKIN SIDE": ("pumpkin_side", None), "PUMPKIN TOP": ("pumpkin_top", None), "JACK": ("jack_o_lantern pumpkin_face_on", None),
    "MELON SIDE": ("melon_side", None), "MELON TOP": ("melon_top", None), "TOAD CAP": ("red_mushroom_block mushroom_block_skin_red", None),
    "TOAD STEM": ("mushroom_stem mushroom_block_skin_stem", None), "MOULD TOP": ("mycelium_top", None), "MOULD SIDE": ("mycelium_side", None),
    "RED WOOL": ("red_wool wool_colored_red", None), "BLUE WOOL": ("blue_wool wool_colored_blue", None), "YELLOW WOOL": ("yellow_wool wool_colored_yellow", None),
    "GREEN WOOL": ("green_wool wool_colored_green", None), "BLACK WOOL": ("black_wool wool_colored_black", None), "EMBER MOSS": ("crimson_nylium", None),
    "EMBER MOSS SIDE": ("crimson_nylium_side", None), "EMBER STALK": ("crimson_stem", None), "EMBER CAP": ("nether_wart_block", None),
    "POLISHED": ("polished_andesite stone_andesite_smooth", None), "PISTON SIDE": ("piston_side", None), "PISTON FACE": ("piston_top piston_top_normal", None),
    "STICKY FACE": ("piston_top_sticky", None),
    "BEDROCK": ("bedrock", None), "COBBLED SLATE": ("cobbled_deepslate", None), "SLATE BRICKS": ("deepslate_bricks", None), "SLATE TILES": ("deepslate_tiles", None),
    "SLATE COAL": ("deepslate_coal_ore", None), "SLATE IRON": ("deepslate_iron_ore", None), "SLATE COPPER": ("deepslate_copper_ore", None),
    "SLATE GOLD": ("deepslate_gold_ore", None), "SLATE SPARK": ("deepslate_redstone_ore", None), "SLATE AMBER": ("deepslate_emerald_ore", None),
    "DRIPSTONE": ("dripstone_block", None), "MOSS": ("moss_block", None), "GEODE": ("amethyst_block", None), "TUFF": ("tuff", None),
    "CAGE": ("spawner", None), "MURK": ("sculk", None), "MURK HORN": ("sculk_shrieker_side", None), "MURK HORN TOP": ("sculk_shrieker_top", None), "SLIME": ("slime_block slime", None), "STONE BRICKS": ("stone_bricks stonebrick", None), "PALE STONE": ("end_stone", None), "VIOLET": ("purpur_block", None),
    "ANVIL": ("anvil anvil_base", None), "HOPPER": ("hopper_outside", None), "OBSERVER": ("observer_side", None),
    "CORAL 0": ("tube_coral_block", None), "CORAL 1": ("brain_coral_block", None), "CORAL 2": ("bubble_coral_block", None),
    "CORAL 3": ("fire_coral_block", None), "CORAL 4": ("horn_coral_block", None),
    "EMBERITE ORE": ("ancient_debris_side", None), "SEA STONE": ("prismarine prismarine_rough", None), "SEA BRICKS": ("prismarine_bricks", None),
    "SEA DARK": ("dark_prismarine prismarine_dark", None), "SEA LAMP": ("sea_lantern", None),
    "TUFF BRICKS": ("tuff_bricks", None),
}
SPRITES = {
    "TORCH": ("torch torch_on", None), "LADDER": ("ladder", None), "WHEAT_0": ("wheat_stage1 wheat_stage_1", None), "WHEAT_1": ("wheat_stage4 wheat_stage_4", None),
    "WHEAT_2": ("wheat_stage6 wheat_stage_6", None), "WHEAT_RIPE": ("wheat_stage7 wheat_stage_7", None),
    "REEDS": ("sugar_cane reeds", None), "BERRY_BUSH": ("sweet_berry_bush_stage3", None), "GLASS": ("glass", None), "FERN": ("fern", GRASS),
    "FLOWER_BLUE": ("cornflower", None), "FLOWER_WHITE": ("oxeye_daisy flower_oxeye_daisy", None),
    "TALL": ("tall_grass_bottom double_plant_grass_bottom", GRASS), "TALL_TOP": ("tall_grass_top double_plant_grass_top", GRASS), "SAPLING_BROAD": ("oak_sapling sapling_oak", None), "SAPLING_PINE": ("spruce_sapling sapling_spruce", None),
    "SAPLING_PALE": ("birch_sapling sapling_birch", None), "SAPLING_SAVANNA": ("acacia_sapling sapling_acacia", None), "SAPLING_RAIN": ("jungle_sapling sapling_jungle", None),
    "SAPLING_BLOSSOM": ("cherry_sapling", None), "SAPLING_DARK": ("dark_oak_sapling sapling_roofed_oak", None), "FLOWER_RED": ("poppy flower_rose", None),
    "FLOWER_YELLOW": ("dandelion flower_dandelion", None), "TUFT": ("short_grass grass tallgrass", GRASS), "TOAD_BROWN": ("brown_mushroom mushroom_brown", None),
    "TOAD_RED": ("red_mushroom mushroom_red", None), "DEAD_BUSH": ("dead_bush deadbush", None), "PORTAL": ("nether_portal portal", None),
    "SPARK_TORCH": ("redstone_torch redstone_torch_on", None), "SPARK_TORCH_OFF": ("redstone_torch_off", None),
    "DRIP_TIP": ("pointed_dripstone_up_tip", None), "DRIP": ("pointed_dripstone_up_middle", None), "DRIP_TIP_DOWN": ("pointed_dripstone_down_tip", None),
    "DRIP_DOWN": ("pointed_dripstone_down_middle", None), "VINE": ("cave_vines_plant", None), "VINE_LIT": ("cave_vines_plant_lit", None), "WEB": ("cobweb web", None),
    "RAIL": ("rail rail_normal", None), "BROADLEAF": ("big_dripleaf_top", None), "LICHEN": ("glow_lichen", None), "ROOTS": ("hanging_roots", None), "CLUSTER": ("amethyst_cluster", None),
    "RAIL_BEND": ("rail_corner rail_normal_turned", None), "RAIL_POWER": ("powered_rail rail_golden", None), "RAIL_POWER_ON": ("powered_rail_on rail_golden_powered", None),
    "FRAME_TOP": ("end_portal_frame_top endframe_top", None), "FRAME_SIDE": ("end_portal_frame_side endframe_side", None), "FRAME_EYE": ("end_portal_frame_eye endframe_eye", None),
    "EGG": ("dragon_egg", None),
    "WART_0": ("nether_wart_stage0 nether_wart_stage_0", None), "WART_1": ("nether_wart_stage1 nether_wart_stage_1", None), "WART_2": ("nether_wart_stage2 nether_wart_stage_2", None),
    "BREWER": ("brewing_stand", None), "BREWER_FULL": ("brewing_stand", None),
    "TRAPDOOR": ("oak_trapdoor trapdoor", None), "ANVIL_TOP": ("anvil_top anvil_top_damaged_0", None), "ANVIL_TOP_1": ("chipped_anvil_top anvil_top_damaged_1", None),
    "ANVIL_TOP_2": ("damaged_anvil_top anvil_top_damaged_2", None),
    "OBSERVER_FACE": ("observer_front", None), "OBSERVER_BACK": ("observer_back", None), "OBSERVER_ON": ("observer_back_on observer_back_lit", None),
    "DISPENSER": ("dispenser_front dispenser_front_horizontal", None), "DROPPER": ("dropper_front dropper_front_horizontal", None),
    **{f"{ours}_{k}": (f"{theirs}_stage{k} {theirs}_stage_{k}", None) for ours, theirs in (("CARROT", "carrots"), ("POTATO", "potatoes")) for k in range(4)},
    "SEAGRASS": ("seagrass", None), "SEA_TALL": ("tall_seagrass_bottom", None), "SEA_TALL_TOP": ("tall_seagrass_top", None), "KELP": ("kelp_plant", None), "KELP_TOP": ("kelp", None),
    "COMPOSTER": ("composter_side", None), "COMPOSTER_TOP": ("composter_top", None), "COMPOST": ("composter_compost", None), "COMPOST_READY": ("composter_ready", None),
    "SMITHING_TOP": ("smithing_table_top", None), "SMITHING": ("smithing_table_front", None), "MAPPING_TOP": ("cartography_table_top", None), "MAPPING": ("cartography_table_side3", None),
    "FLETCHING_TOP": ("fletching_table_top", None), "FLETCHING": ("fletching_table_front", None), "SMOKER_TOP": ("smoker_top", None), "SMOKER": ("smoker_front", None), "SMOKER_LIT": ("smoker_front_on", None),
    "CUTTER_TOP": ("stonecutter_top", None), "CUTTER": ("stonecutter_side", None), "SAW": ("stonecutter_saw", None), "HANG": ("item_frame", None),
    "FIRE_LOG": ("campfire_log", None), "FIRE_LOG_LIT": ("campfire_log_lit", None), "FIRE": ("campfire_fire", None), "STALK": ("chorus_plant", None), "BLOOM": ("chorus_flower", None),
    "SENSOR": ("sculk_sensor_side", None), "SENSOR_TOP": ("sculk_sensor_top", None), "SENSOR_TOP_ON": ("sculk_sensor_top", None),
    "FEELER": ("sculk_sensor_tendril_inactive", None), "FEELER_ON": ("sculk_sensor_tendril_active", None),
    "CORAL_0": ("tube_coral", None), "CORAL_1": ("brain_coral", None), "CORAL_2": ("bubble_coral", None), "CORAL_3": ("fire_coral", None), "CORAL_4": ("horn_coral", None),
    **{f"LOOSE_{k + 4 * n}": (f"suspicious_{of}_{k}", None) for n, of in enumerate(("sand", "gravel")) for k in range(4)},
    "TRIAL": ("trial_spawner_side_inactive", None), "TRIAL_ON": ("trial_spawner_side_active", None), "TRIAL_TOP": ("trial_spawner_top_inactive", None),
    "TRIAL_TOP_ON": ("trial_spawner_top_active", None), "TRIAL_TOP_REST": ("trial_spawner_top_ejecting_reward", None),
    "VAULT": ("vault_front_on", None), "VAULT_OPEN": ("vault_front_ejecting", None), "VAULT_DONE": ("vault_front_off", None), "VAULT_TOP": ("vault_top", None),
    "BEACON": ("beacon", None),
    "HEART_SIDE": ("creaking_heart", None), "HEART_SIDE_ON": ("creaking_heart_active creaking_heart_awake", None),
    "HEART_TOP": ("creaking_heart_top", None), "HEART_TOP_ON": ("creaking_heart_top_active creaking_heart_top_awake", None),
    "HIVE_FRONT": ("beehive_front", None), "HIVE_FRONT_FULL": ("beehive_front_honey", None), "HIVE_SIDE": ("beehive_side", None), "HIVE_END": ("beehive_end", None),
    "NEST_FRONT": ("bee_nest_front", None), "NEST_FRONT_FULL": ("bee_nest_front_honey", None), "NEST_SIDE": ("bee_nest_side", None), "NEST_TOP": ("bee_nest_top", None),
    "NEST_BOTTOM": ("bee_nest_bottom", None), "CLUTCH_0": ("turtle_egg", None), "CLUTCH_1": ("turtle_egg_slightly_cracked", None), "CLUTCH_2": ("turtle_egg_very_cracked", None),
    "BLUE_ROOTS": ("warped_roots", None), "BLUE_FUNGUS": ("warped_fungus", None), "EMBER_ROOTS": ("crimson_roots", None), "EMBER_FUNGUS": ("crimson_fungus", None),
    "SPROUTS": ("nether_sprouts", None),
}
# small things whose pictures are among the creatures': (file, the part of it, how wide the file is counted)
PARTS = {
    "SKULL": ("skeleton/wither_skeleton", (0, 8, 8, 16), 64), "SKULL_FACE": ("skeleton/wither_skeleton", (8, 8, 16, 16), 64),
    "VASE": ("decorated_pot/decorated_pot_side", (0, 0, 16, 16), 16), "VASE_TOP": ("decorated_pot/decorated_pot_base", (0, 13, 14, 27), 32),
    **{"VASE_" + ours: (f"decorated_pot/{theirs}_pottery_pattern", (0, 0, 16, 16), 16) for ours, theirs in
       (("FOX", "howl"), ("SUN", "burn"), ("WAVE", "angler"), ("BLADE", "blade"), ("SKULL", "skull"), ("WHEAT", "sheaf"), ("EYE", "explorer"), ("PEAK", "miner"))},
}
PAINTINGS = (("kebab", 1, 1), ("aztec", 1, 1), ("sea", 2, 1), ("sunset", 2, 1), ("graham", 1, 2), ("stage", 2, 2), ("skull_and_roses", 2, 2))
BEDS = {"BED_": "cyan", "BED_0_": "white", "BED_1_": "red", "BED_2_": "yellow", "BED_3_": "blue", "BED_4_": "black"}
CLAD = (("leather", (160, 101, 64)), ("copper iron", (255, 158, 112)), ("iron", None), ("diamond", None), ("gold", None), ("netherite", None))
ITEMS = {
    "STICK": "stick", "COAL": "coal", "AMBER": "emerald", "IRON": "iron_ingot", "COPPER": "copper_ingot", "CRYSTAL": "lapis_lazuli dye_powder_blue", "UMBRITE": "diamond", "EMBERITE": "netherite_ingot", "EMBERITE SCRAP": "netherite_scrap", "EMBERITE PATTERN": "netherite_upgrade_smithing_template",
    "SEEDS": "wheat_seeds seeds_wheat", "RAW IRON": "raw_iron", "RAW COPPER": "raw_copper", "RAW BEEF": "beef beef_raw", "STEAK": "cooked_beef beef_cooked",
    "RAW PORK": "porkchop porkchop_raw", "COOKED PORK": "cooked_porkchop porkchop_cooked", "RAW MUTTON": "mutton mutton_raw", "COOKED MUTTON": "cooked_mutton mutton_cooked",
    "RAW CHICKEN": "chicken chicken_raw", "COOKED CHICKEN": "cooked_chicken chicken_cooked", "BREAD": "bread", "BERRIES": "sweet_berries", "LEATHER": "leather",
    "FEATHER": "feather", "STRING": "string", "SHEARS": "shears", "BOW": "bow bow_standby", "ARROW": "arrow", "DEEP HORN": "goat_horn",
    "SPARK DUST": "redstone redstone_dust", "REPEATER": "repeater", "GOLD": "gold_ingot", "RAW GOLD": "raw_gold", "QUARTZ": "quartz", "BUCKET": "bucket bucket_empty",
    "WATER BUCKET": "water_bucket bucket_water", "LAVA BUCKET": "lava_bucket bucket_lava", "MILK BUCKET": "milk_bucket bucket_milk", "FLINT AND STEEL": "flint_and_steel",
    "BLAST POWDER": "gunpowder", "SLIMEBALL": "slime_ball slimeball", "BONES": "bone", "EMBER ROD": "blaze_rod", "TOADSTOOL STEW": "mushroom_stew", "APPLE": "apple",
    "GOLDEN APPLE": "golden_apple apple_golden", "PUMPKIN PIE": "pumpkin_pie", "MELON SLICE": "melon_slice melon", "GLOW BERRIES": "glow_berries", "GEODE SHARD": "amethyst_shard", "MINECART": "minecart minecart_normal", "BED": "red_bed bed",
    "WRAITH PEARL": "ender_pearl", "SEEKER'S EYE": "ender_eye", "WINGS": "elytra", "DOOR": "oak_door door_wood",
    "GLASS BOTTLE": "glass_bottle potion_bottle_empty", "EMBER WART": "nether_wart", "EMBER POWDER": "blaze_powder", "DRIFTER TEAR": "ghast_tear", "MAGMA CREAM": "magma_cream",
    "SPIDER EYE": "spider_eye", "FERMENTED EYE": "fermented_spider_eye spider_eye_fermented", "SUGAR": "sugar", "GLINT MELON": "glistering_melon_slice melon_speckled",
    "GLOW DUST": "glowstone_dust", "PUFFERFISH": "pufferfish fish_pufferfish_raw", "TUMBLER'S FOOT": "rabbit_foot", "WING MEMBRANE": "phantom_membrane",
    "BREWING STAND": "brewing_stand", "CROSSBOW": "crossbow_standby", "LOADED CROSSBOW": "crossbow_arrow",
    "BOOK": "book book_normal", "RUNE BOOK": "enchanted_book book_enchanted", "SIGN": "oak_sign sign", "CARROT": "carrot", "POTATO": "potato", "BAKED POTATO": "baked_potato potato_baked",
    "MELON SEEDS": "melon_seeds seeds_melon", "PUMPKIN SEEDS": "pumpkin_seeds seeds_pumpkin", "HOPPER": "hopper", "COMPARATOR": "comparator", "KELP": "kelp", "DRIED KELP": "dried_kelp",
    "RAW FISH": "cod fish_cod_raw", "COOKED FISH": "cooked_cod fish_cod_cooked", "RAW SALMON": "salmon fish_salmon_raw", "COOKED SALMON": "cooked_salmon fish_salmon_cooked",
    "SADDLE": "saddle", "IRON HORSE ARMOUR": "iron_horse_armor", "GOLDEN HORSE ARMOUR": "golden_horse_armor gold_horse_armor", "UMBRITE HORSE ARMOUR": "diamond_horse_armor", "LEAD": "lead", "LIFE CHARM": "totem_of_undying",
    "TRIDENT": "trident", "SEA SHARD": "prismarine_shard", "SEA CRYSTALS": "prismarine_crystals", "GOLDEN HELMET": "golden_helmet gold_helmet", "TEMPLE MAP": "filled_map map_filled",
    "SCUTE": "armadillo_scute turtle_scute", "WOLF ARMOUR": "wolf_armor",
    "ITEM FRAME": "item_frame", "PAINTING": "painting", "ARMOUR STAND": "armor_stand", "CAMPFIRE": "campfire", "FLOWER POT": "flower_pot", "VOID FRUIT": "chorus_fruit",
    "POPPED VOID FRUIT": "popped_chorus_fruit", "LURKER SHELL": "shulker_shell", "LAST COMPASS": "recovery_compass_00",
    "NIGHT STAR": "nether_star", "BRUSH": "brush", "TRIAL KEY": "trial_key", "GALE ROD": "breeze_rod", "WIND CHARGE": "wind_charge", "MACE": "mace", "MANSION MAP": "filled_map map_filled",
    "RESIN": "resin_clump", "HONEYCOMB": "honeycomb", "HONEY BOTTLE": "honey_bottle", "SHELLBACK EGG": "turtle_egg", "ROCKET": "firework_rocket fireworks",
    "SPYGLASS": "spyglass", "BOAT": "oak_boat", "MAP": "filled_map map_filled", "TREASURE MAP": "filled_map map_filled", "COMPASS": "compass_00 compass_16 compass", "FISHING ROD": "fishing_rod",
    "ECHO SHARD": "echo_shard", "FUNGUS ROD": "warped_fungus_on_a_stick", "ROCKET CROSSBOW": "crossbow_firework",
    **{ours + " SHERD": theirs + "_pottery_sherd" for ours, theirs in
       (("FOX", "howl"), ("SUN", "burn"), ("WAVE", "angler"), ("BLADE", "blade"), ("SKULL", "skull"), ("WHEAT", "sheaf"), ("EYE", "explorer"), ("PEAK", "miner"))},
}
for ours, theirs in (("WOOD", "wooden wood"), ("STONE", "stone"), ("IRON", "iron"), ("UMBRITE", "diamond"), ("EMBERITE", "netherite")):
    for tool, name in (("PICK", "pickaxe"), ("AXE", "axe"), ("SPADE", "shovel"), ("SWORD", "sword"), ("HOE", "hoe")):
        ITEMS[ours + " " + tool] = " ".join(t + "_" + name for t in theirs.split())
for ours, theirs in (("LEATHER", "leather"), ("COPPER", "copper"), ("IRON", "iron"), ("UMBRITE", "diamond"), ("EMBERITE", "netherite")):
    for part, name in (("HELMET", "helmet"), ("COAT", "chestplate"), ("LEGGINGS", "leggings"), ("BOOTS", "boots")):
        ITEMS[ours + " " + part] = " ".join(t + "_" + name for t in theirs.split())
# potions: the flask's own picture over what is in it, in its colour
POTIONS = {
           "WATER BOTTLE": (62, 104, 214), "BITTER BREW": (132, 84, 104), "HEALING POTION": (240, 44, 48), "HARMING POTION": (92, 18, 34),
           "REGENERATION": (222, 104, 184), "POISON": (92, 158, 52), "SWIFTNESS": (120, 190, 218), "SLOWNESS": (96, 108, 138),
           "STRENGTH": (168, 46, 30), "WEAKNESS": (88, 90, 84), "FIRE RESISTANCE": (240, 158, 50), "NIGHT SIGHT": (40, 42, 168),
           "WATER BREATHING": (38, 132, 158), "LEAPING": (74, 222, 92), "SLOW FALLING": (222, 236, 230), "INVISIBILITY": (150, 154, 170),
}
FLASKS = {**POTIONS, "WATER": POTIONS["WATER BOTTLE"], "HEALING": POTIONS["HEALING POTION"], "HARMING": POTIONS["HARMING POTION"]}
# things shown by a block's picture
FLAT = {"TORCH": "TORCH", "LADDER": "LADDER", "SAPLING": "SAPLING_BROAD", "PINE SAPLING": "SAPLING_PINE", "PALE SAPLING": "SAPLING_PALE",
        "SAVANNA SAPLING": "SAPLING_SAVANNA", "RAINFOREST SAPLING": "SAPLING_RAIN", "BLOSSOM SAPLING": "SAPLING_BLOSSOM", "DARK SAPLING": "SAPLING_DARK",
        "RED FLOWER": "FLOWER_RED", "YELLOW FLOWER": "FLOWER_YELLOW", "GRASS TUFT": "TUFT", "BROWN TOADSTOOL": "TOAD_BROWN", "RED TOADSTOOL": "TOAD_RED",
        "DEAD BUSH": "DEAD_BUSH", "SPARK TORCH": "SPARK_TORCH",
        "POINTED DRIPSTONE": "DRIP_TIP", "CRYSTAL CLUSTER": "CLUSTER", "COBWEB": "WEB", "RAIL": "RAIL", "POWERED RAIL": "RAIL_POWER", "BROADLEAF": "BROADLEAF", "GLOW LICHEN": "LICHEN",
        "HANGING ROOTS": "ROOTS", "EMBER FUNGUS": "EMBER_FUNGUS", "BLUE FUNGUS": "BLUE_FUNGUS",
        "SEAGRASS": "SEAGRASS", "BLUE CORAL": "CORAL_0", "PINK CORAL": "CORAL_1", "PURPLE CORAL": "CORAL_2", "RED CORAL": "CORAL_3", "YELLOW CORAL": "CORAL_4"}


def ours():
    """(kind, name) -> 256 numbers: the game's own pictures, out of its source."""
    def numbers(path, array):
        text = open(os.path.join(HERE, "src", path), encoding="utf-8").read()
        body = text[text.index(array) + len(array):]
        body = body[body.index("= {") + 3:]
        return [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{4})\b", body[:body.index("};")])]

    def names(path, array):
        text = open(os.path.join(HERE, "src", path), encoding="utf-8").read()
        body = text[text.index(array):]
        return [n.upper() for n in re.findall(r'"([^"]*)"', body[:body.index("};")])]     # (in a file: capitals)
    out = {}
    for kind, path, pix, namep, narr in ((BLOCK, "assets.h", "uint16_t TEX_PIXELS[TEX_COUNT][TEX_SIZE * TEX_SIZE] ", "assets.h", "*const TEX_NAMES[TEX_COUNT] = {"),
                                         (SPRITE, "sprites.c", "uint16_t SPRITE_PIXELS[SPRITES][256] ", "sprites.c", "*const SPRITE_NAMES[SPRITES] = {"),
                                         (ITEM, "icons.c", "uint16_t ICON_PIXELS[ICON_PICTURES][256] ", "items.c", "*const NAMES[ICON_COUNT] = {")):
        n, v = names(namep, narr), numbers(path, pix)
        if kind == ITEM:
            n.append("DOOR")
        assert len(v) == 256 * len(n), (path, len(v), len(n))
        for i, name in enumerate(n):
            out[kind, name] = v[256 * i:256 * i + 256]
    return out


def picture(v):
    im = Image.new("RGBA", (16, 16))
    im.putdata([(0, 0, 0, 0) if p == KEY else ((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31, 255) for p in v])
    return im


class Pack:
    def __init__(self, path):
        self.files = {}
        if os.path.isdir(path):
            for root, _, files in os.walk(path):
                for f in files:
                    if f.lower().endswith(".png"):
                        full = os.path.join(root, f)
                        self.files[os.path.relpath(full, path).replace("\\", "/").lower()] = lambda full=full: open(full, "rb").read()
        else:
            z = zipfile.ZipFile(path)
            for i in z.infolist():
                if i.filename.lower().endswith(".png") and i.file_size < 32 << 20:
                    self.files[i.filename.lower()] = lambda i=i: z.read(i)
        self.by_name = {}
        for f in sorted(self.files):
            m = re.search(r"(?:^|/)textures/(blocks?|items?)/([^/]+)\.png$", f)
            if m:
                self.by_name.setdefault((m[1][0], m[2]), f)

    def open(self, f):
        """16 x 16: the first frame of a moving one, made smaller by averaging or bigger by repeating."""
        im = Image.open(io.BytesIO(self.files[f]()))
        if im.width > 4096 or im.height > 65536:
            raise ValueError("too big")
        im = im.convert("RGBA")
        side = min(im.width, im.height)
        im = im.crop((0, 0, side, side))
        if side != 16:
            hard = im.getchannel("A").resize((16, 16), Image.BOX)
            flat = im.convert("RGBa").resize((16, 16), Image.BOX if side > 16 else Image.NEAREST).convert("RGBA")
            flat.putalpha(hard)
            im = flat
        return im

    def creature(self, name):
        """textures/entity/<name>.png, whole."""
        for f in self.files:
            if f.endswith("/textures/entity/" + name + ".png") or f == "textures/entity/" + name + ".png":
                im = Image.open(io.BytesIO(self.files[f]()))
                if im.width > 4096 or im.height > 4096:
                    raise ValueError("too big")
                return im.convert("RGBA")
        return None

    def picture(self, name):
        """textures/<name>.png, whole."""
        for f in self.files:
            if f.endswith("/textures/" + name + ".png") or f == "textures/" + name + ".png":
                im = Image.open(io.BytesIO(self.files[f]()))
                if im.width > 4096 or im.height > 4096:
                    raise ValueError("too big")
                return im.convert("RGBA")
        return None

    def own(self, kind, name):
        return self.files.get(FOLDERS[kind] + "/" + name.lower() + ".png") and self.open(FOLDERS[kind] + "/" + name.lower() + ".png")

    def find(self, where, names):
        for n in names.split():
            f = self.by_name.get((where, n))
            if f:
                return self.open(f)
        return None


def dots(im):
    b = im.tobytes()
    return [tuple(b[i:i + 4]) for i in range(0, len(b), 4)]


def grey(im):
    """Most of it is (jungle leaves have fruit between them)."""
    px = [p for p in dots(im) if p[3] > 127]
    return bool(px) and sum(max(p[:3]) - min(p[:3]) < 12 for p in px) * 2 > len(px)


def tinted(im, c):
    if not c or not grey(im):                   # (some packs colour theirs already)
        return im
    r, g, b, a = im.split()
    return Image.merge("RGBA", [ch.point(lambda v, k=k: v * k // 255) for ch, k in zip((r, g, b), c)] + [a])


def numbers(im, solid):
    px = dots(im)
    if solid:                                   # a block's: what is see-through is dark inside
        seen = [p for p in px if p[3] > 127] or [(0, 0, 0, 255)]
        dark = tuple(sum(p[k] for p in seen) * 45 // 100 // len(seen) for k in range(3))
        px = [tuple((p[k] * p[3] + dark[k] * (255 - p[3])) // 255 for k in range(3)) + (255,) for p in px]
    out = []
    for r, g, b, a in px:
        v = (r * 31 + 127) // 255 << 11 | (g * 63 + 127) // 255 << 5 | (b * 31 + 127) // 255
        out.append(KEY if a < 128 else v if v != KEY else KEY - 1)
    return out


def like(im, was):
    """A grey picture in the colours of the game's own one."""
    def mean(q):
        px = [p for p in dots(q) if p[3] > 127]
        return [sum(p[k] for p in px) / max(1, len(px)) for k in range(3)]
    return tinted(im, tuple(min(255, int(255 * a / max(1, b))) for a, b in zip(mean(was), mean(im))))


def fitted(whole, wide, at, size=(16, 16)):
    """That part of a big picture (its corners as if it was so wide), so many dots big."""
    k = whole.width / wide
    return whole.crop(tuple(int(v * k) for v in at)).resize(size, Image.NEAREST)


def filled(im):
    """What is see-through in it: the mean of the rest."""
    px = [p for p in dots(im) if p[3] > 127] or [(0, 0, 0, 255)]
    under = Image.new("RGBA", im.size, tuple(sum(p[k] for p in px) // len(px) for k in range(3)) + (255,))
    return Image.alpha_composite(under, im)


def built(pack, kind, name):
    """The pictures put together from those of other things: chests, beds, lanterns, paintings, boxes, signs..."""
    new = lambda: Image.new("RGBA", (16, 16))
    if kind == BLOCK and name in ("CHEST SIDE", "CHEST TOP"):
        whole = pack.creature("chest/normal")
        if not whole or whole.width != whole.height:
            return None
        im = new()
        if name == "CHEST TOP":
            im.paste(fitted(whole, 64, (28, 0, 42, 14), (14, 14)), (1, 1))
        else:                                       # (upside down in there: the lid, and the box under it)
            im.paste(fitted(whole, 64, (14, 33, 28, 43), (14, 10)).transpose(Image.FLIP_TOP_BOTTOM), (1, 6))
            im.paste(fitted(whole, 64, (14, 14, 28, 19), (14, 5)).transpose(Image.FLIP_TOP_BOTTOM), (1, 2))
            im.paste(im.crop((0, 2, 16, 4)), (0, 0))
        im.paste(im.crop((1, 0, 2, 16)), (0, 0)), im.paste(im.crop((14, 0, 15, 16)), (15, 0))
        im.paste(im.crop((0, 1, 16, 2)), (0, 0)), name == "CHEST TOP" and im.paste(im.crop((0, 14, 16, 15)), (0, 15))
        return filled(im)
    if kind == SPRITE and name.startswith("BED_"):
        of = max((b for b in BEDS if name.startswith(b)), key=len)
        whole, foot = pack.creature("bed/" + BEDS[of]), 0 if name.endswith("HEAD") else 22
        if not whole:
            return None
        if "SIDE" not in name:
            return filled(fitted(whole, 64, (6, 6 + foot, 22, 22 + foot)))
        side, im = fitted(whole, 64, (0, 6 + foot, 6, 22 + foot), (6, 16)).transpose(Image.ROTATE_90), new()
        im.paste(side, (0, 7)), im.paste(side.crop((0, 0, 16, 1)).resize((16, 7)), (0, 0)), im.paste(side.crop((0, 5, 16, 6)).resize((16, 3)), (0, 13))
        return filled(im)
    if kind == SPRITE and name.startswith("LANTERN"):
        if name == "LANTERN_ITEM":
            return pack.find("i", "lantern")
        whole, im = pack.find("b", "lantern"), new()
        if not whole:
            return None
        if name == "LANTERN_TOP":
            im = Image.new("RGBA", (16, 16), whole.getpixel((1, 10)))
            im.paste(whole.crop((0, 9, 6, 15)), (5, 5))
            return filled(im)
        im.paste(whole.crop((0, 2, 6, 9)), (5, 9)), im.paste(whole.crop((1, 0, 5, 2)), (6, 7))
        for y in range(0, 7):
            if y % 4 < 3:
                im.paste(whole.crop((1, 11, 3, 12)), (7, y))
        return im
    if kind == SPRITE and name == "BELL_ITEM":
        return pack.find("i", "bell")
    if kind == SPRITE and name.startswith("PAINT_"):
        k = int(name[6:])
        for of, w, h in PAINTINGS:
            if k < w * h:
                whole = pack.picture("painting/" + of)
                return whole and filled(whole.resize((16 * w, 16 * h), Image.BOX if whole.width > 16 * w else Image.NEAREST).crop((k % w * 16, k // w * 16, k % w * 16 + 16, k // w * 16 + 16)))
            k -= w * h
    if kind == SPRITE and name.startswith("CLAD_") and int(name[5:]) < len(CLAD):
        of, tint = CLAD[int(name[5:])]
        for n in of.split():
            whole = pack.creature("equipment/humanoid/" + n) or pack.picture("models/armor/" + n + "_layer_1")
            if whole:
                return tinted(filled(fitted(whole, 64, (20, 20, 28, 32))), None if n == "copper" else tint)
    if kind == SPRITE and name.startswith("BOX_"):
        whole = pack.creature("shulker/shulker" + ("", "_red", "_yellow", "_blue", "_green", "_black")[int(name[4])])
        if not whole:
            return None
        if not name.endswith("SIDE"):
            return filled(fitted(whole, 64, (16, 0, 32, 16)))
        im = new()
        im.paste(fitted(whole, 64, (16, 44, 32, 52), (16, 8)), (0, 8))
        return filled(Image.alpha_composite(im, (lambda lid: (lid.paste(fitted(whole, 64, (16, 16, 32, 28), (16, 12)), (0, 0)), lid)[1])(new())))
    if kind == SPRITE and name == "SIGN":
        whole = pack.creature("signs/oak") or pack.creature("sign")
        if whole:
            im = new()
            im.paste(fitted(whole, 64, (2, 2, 26, 14), (16, 9)), (0, 0)), im.paste(fitted(whole, 64, (2, 2, 26, 14), (16, 7)), (0, 9))
            return filled(im)
    if kind == SPRITE and name.startswith("STEM_"):
        bent = name in ("STEM_WEST", "STEM_EAST")
        whole = pack.find("b", "attached_melon_stem melon_stem_connected" if bent else "melon_stem melon_stem_disconnected")
        if not whole:
            return None
        whole = tinted(whole, (224, 199, 28) if bent else (32 * 2 * int(name[5:]), 255 - 16 * int(name[5:]), 8 * int(name[5:])))
        if bent:
            return whole.transpose(Image.FLIP_LEFT_RIGHT) if name == "STEM_EAST" else whole
        im, high = new(), 4 + 4 * int(name[5:])
        im.paste(whole.crop((0, 0, 16, high)), (0, 16 - high))
        return im
    if kind == SPRITE and name == "VOID_ROD":
        whole, im = pack.find("b", "end_rod"), new()
        if whole:
            for x in range(0, 16, 2):
                im.paste(whole.crop((0, 0, 2, 15)), (x, 0))
            im.paste(im.crop((0, 14, 16, 15)), (0, 15))
            return filled(im)
    if kind == SPRITE and name in ("LECTERN", "POT"):
        im = pack.find("b", "lectern_top" if name == "LECTERN" else "flower_pot")
        return im and filled(im)
    if kind == ITEM and name == "LEVER":
        return pack.find("b", "lever")
    if kind == ITEM and name == "SHIELD":
        whole = pack.creature("shield_base_nopattern") or pack.creature("shield_base")
        if whole:
            im = new()
            im.paste(fitted(whole, 64, (1, 1, 13, 23), (9, 16)), (3, 0))
            return im
    if kind == ITEM and name.split()[0] in ("LEATHER", "COPPER") and len(name.split()) == 2 and name.split()[1] in ("HELMET", "COAT", "LEGGINGS", "BOOTS"):
        part = {"HELMET": "helmet", "COAT": "chestplate", "LEGGINGS": "leggings", "BOOTS": "boots"}[name.split()[1]]
        if name.startswith("LEATHER"):              # (kept grey, its seams in another picture)
            im, over = pack.find("i", "leather_" + part), pack.find("i", f"leather_{part}_overlay")
            im = im and tinted(im, (160, 101, 64))
            return Image.alpha_composite(im, over) if im and over else im
        im = pack.find("i", "copper_" + part)
        return im or (lambda q: q and tinted(q, (255, 158, 112)))(pack.find("i", "iron_" + part))
    return None


def baked(pictures):
    """Slabs, stairs, walls, tables and all that is shown as it stands in the world, seen from a corner:
    the pack's pictures on the shapes of art/make_icons.py. Name -> picture."""
    sys.path.insert(0, os.path.join(HERE, "art"))
    try:
        import make_art, make_icons, make_sprites
    except ImportError:                             # (only this file was copied)
        return {}
    for kind, name, v in pictures:
        rows = [[None if p[3] < 128 else p[:3] for p in dots(picture(v))[16 * y:16 * y + 16]] for y in range(16)]
        if kind == SPRITE and name in make_sprites.SPRITES:
            make_sprites.SPRITES[name] = rows
        elif kind == BLOCK:
            for k in make_art.TEX:
                if k.replace("_", " ").upper() == name:
                    make_art.TEX[k] = rows
    names, out = [n for k, n in ours() if k == ITEM], {}
    for name, (_, art, of) in zip(names, make_icons.ICONS + make_icons.BLOCKS):
        if isinstance(art, str) and art.startswith(("shape", "sprite")):
            im = Image.new("RGBA", (16, 16))
            im.putdata([(0, 0, 0, 0) if c is None else tuple(c[:3]) + (255,) for c in make_icons.pixels(art, of)])
            out[name] = im
    return out


def make(pack):
    """[(kind, name, numbers)] of what the pack has."""
    game, out, sprites = ours(), [], {}
    for (kind, name) in game:
        im = pack.own(kind, name) or built(pack, kind, name)
        if im is None and kind == BLOCK and name in BLOCKS:
            im = pack.find("b", BLOCKS[name][0])
            im = im and (like(im, picture(game[kind, name])) if BLOCKS[name][1] == "ours" else tinted(im, BLOCKS[name][1]))
            if im and name in ("GRASS SIDE", "DRY GRASS SIDE"):
                over = pack.find("b", "grass_block_side_overlay grass_side_overlay")
                if over:
                    im = Image.alpha_composite(im, tinted(over, GRASS if name == "GRASS SIDE" else DRY))
            if im and name == "WATER":
                im.putalpha(255)
        elif im is None and kind == SPRITE and name in SPRITES:
            im = pack.find("b", SPRITES[name][0])
            im = im and tinted(im, SPRITES[name][1])
            if im and name.startswith("FEELER"):       # (theirs: one of the four; ours: two side by side, in the upper half)
                one, im = im.crop((5, 8, 11, 16)), Image.new("RGBA", (16, 16))
                im.paste(one, (1, 0)), im.paste(one, (9, 0))
            if im and name == "PORTAL":
                im.putalpha(255)
            if im and name.startswith("CLUTCH"):         # (theirs: each egg unfolded; ours: shell everywhere, so one egg's side again and again)
                shell, im = im.crop((1, 4, 5, 11)), Image.new("RGBA", (16, 16))
                for k in range(12):
                    im.paste(shell, (k % 4 * 4, k // 4 * 7 - 5))
            if im and name.startswith("BREWER"):         # (its picture has a bottle on one side only: that side twice, or the other)
                half = im.crop((0, 0, 8, 16)) if name == "BREWER_FULL" else im.crop((8, 0, 16, 16)).transpose(Image.FLIP_LEFT_RIGHT)
                im = Image.new("RGBA", (16, 16))
                im.paste(half, (0, 0)), im.paste(half.transpose(Image.FLIP_LEFT_RIGHT), (8, 0))
        elif im is None and kind == SPRITE and name in PARTS:
            whole = pack.creature(PARTS[name][0])
            if whole:
                k = whole.width / PARTS[name][2]
                im = whole.crop(tuple(int(v * k) for v in PARTS[name][1])).resize((16, 16), Image.NEAREST)
        elif im is None and kind == ITEM and name.replace("SPLASH ", "") in FLASKS:
            flask = pack.find("i", "splash_potion potion_bottle_splash" if name.startswith("SPLASH ") else "potion potion_bottle_drinkable")
            inside = pack.find("i", "potion_overlay")
            if flask and inside:
                r, g, b, al = inside.split()
                c = FLASKS[name.replace("SPLASH ", "")]
                im = Image.alpha_composite(Image.merge("RGBA", [ch.point(lambda v, k=k: v * k // 255) for ch, k in zip((r, g, b), c)] + [al]), flask)
        elif im is None and kind == ITEM:
            im = pack.find("i", ITEMS[name]) if name in ITEMS else sprites.get(FLAT.get(name))
        if im:
            if kind == SPRITE:
                sprites[name] = im
            out.append((kind, name, numbers(im, kind == BLOCK)))
    have = {n for k, n, _ in out if k == ITEM}
    for name, im in (baked([p for p in out if p[0] != ITEM]) if any(p[0] == BLOCK for p in out) else {}).items():
        if name not in have:
            out.append((ITEM, name, numbers(im, False)))
    return out


def as_file(pics, creatures=None):
    body = b"".join(struct.pack("<B31s256H", kind, name.encode("ascii"), *v) for kind, name, v in pics)
    if creatures:
        body += pack_creatures.as_part(creatures)
    h = 2166136261
    for c in body:
        h = (h ^ c) * 16777619 & 0xFFFFFFFF
    return (MAGIC2 if creatures else MAGIC) + struct.pack("<II", len(pics), h) + body


def read(data):
    n, _ = struct.unpack("<II", data[16:24])
    for i in range(n):
        p = struct.unpack_from("<B31s256H", data, 24 + i * 544)
        yield p[0], p[1].rstrip(b"\0").decode(), p[2:]


def main():
    a = sys.argv[1:]
    if a[:1] == ["--export"] and len(a) == 2:
        for (kind, name), v in ours().items():
            os.makedirs(os.path.join(a[1], FOLDERS[kind]), exist_ok=True)
            picture(v).save(os.path.join(a[1], FOLDERS[kind], name + ".png"))
        print(f"the game's own pictures are in {a[1]}")
    elif a[:1] == ["--show"] and len(a) == 3:
        pics = list(read(open(a[1], "rb").read()))
        sheet = Image.new("RGB", (20 * 36, (len(pics) + 19) // 20 * 36), (90, 90, 90))
        for i, (_, _, v) in enumerate(pics):
            im = picture(v).resize((32, 32), Image.NEAREST)
            sheet.paste(im, (i % 20 * 36 + 2, i // 20 * 36 + 2), im)
        sheet.save(a[2])
    elif a and not a[0].startswith("-"):
        to = a[a.index("--out") + 1] if "--out" in a else os.path.join(HERE, "build", "terrane_textures.tns")
        pack = Pack(a[0])
        pics, creatures = make(pack), {} if "--no-creatures" in a else pack_creatures.Shapes(pack.creature).out
        if not pics and not creatures:
            sys.exit("no picture in there that the game knows")
        with open(to, "wb") as f:
            f.write(as_file(pics, creatures))
        count = [sum(p[0] == k for p in pics) for k in range(3)]
        print(f"{to}: {count[0]} blocks', {count[1]} plants' and small things', {count[2]} items' pictures "
              f"of {len(ours())}, {len({n.split('/')[0] for n in creatures})} creatures; the rest stay the game's own")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
