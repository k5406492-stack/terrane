/* One running game: the world, the player, the bag and what's drawn over the view.
 * The platform code (calculator or PC) feeds it Input and shows the screen buffer.
 *
 * Two ways to play, chosen for a new world:
 *   survival: breaking takes time (picks for rock), what you break goes in the bag,
 *             recipes on the Tab screen, health lost to falls and drowning, slowly back;
 *   creative: any block, any time, broken at once; no health. */
#pragma once
#include "player.h"
#include "render.h"
#include "items.h"
#include "daytime.h"
#include "water.h"
#include "animals.h"
#include "far.h"
#include "light.h"
#include "lamps.h"
#include "hand.h"
#include "chips.h"
#include "motes.h"
#include "storm.h"
#include "you.h"
#include "chests.h"
#include "foes.h"
#include "caves.h"
#include "furnace.h"
#include "drops.h"
#include "growth.h"
#include "weather.h"
#include "arrows.h"
#include "spark.h"
#include "boat.h"
#include "horse.h"
#include "pets.h"
#include "raid.h"
#include "temple.h"
#include "city.h"
#include "cart.h"
#include "map.h"
#include "fish.h"
#include "hunt.h"
#include "dragon.h"
#include "beacons.h"
#include "blight.h"
#include "trials.h"
#include "wilds.h"
#include "mansion.h"
#include "gate.h"
#include "falling.h"
#include "brew.h"
#include "signs.h"
#include "fixtures.h"
#include "folk.h"
#include "deeds.h"

#define SKIP_RATE 20u          /* ... this many times as fast: 3 s of it */
#define SKIP_TIME_MS 60000u   /* creative: the time key moves the day on a minute */

#define REACH FIX(5)          /* how far away you can break and place blocks; in survival: */
#define REACH_SURVIVAL FIX_FRAC(45, 10)
#define STRIKE_REACH FIX(3)   /* and strike a creature */
#define HEALTH_MAX 20         /* shown as 10 hearts */
#define AIR_MS 15000          /* how long you can stay under water */
/* Food: 20 points, shown as ten drumsticks. What you do tires you; TIRED_POINT of that takes
 * a point, but first what you have eaten well (sated) goes. Health comes back only when fed. */
#define FOOD_MAX 20
#define FOOD_HEALS 18
#define FOOD_RUNS 6            /* (no more than this: too hungry to run) */
#define TIRED_POINT 1000
#define SATED_MAX 20000
#define EAT_MS 1610
#define DRAW_MS 1000            /* a bow, all the way */
#define LOAD_MS 1250            /* a crossbow; a quarter of a second less for each level of SWIFT */
#define GUARD_MS 250            /* a shield is up after this */
#define SLEEP_MS 2400
#define KEG_MS 4000             /* a powder keg's fuse */
#define BURN_MS 8000            /* after lava you burn on for this long, or until you are in water */
#define PORTAL_MS 4000
#define WEATHER_FIRST_MS 900000
#define WEATHER_MAX_MS 9000000

enum { MODE_SURVIVAL, MODE_CREATIVE };
/* How hard it is: no monsters; their blows by half; as they are; by one and a half, some of them in iron. */
enum { PEACEFUL, EASY, NORMAL, HARD, DIFFICULTIES };
extern const char *const DIFFICULTY_NAMES[DIFFICULTIES];
#define WORLD_NAME 16           /* letters in a world's name */
/* what keeps things in slots like a chest: a big one is two of them side by side */
enum { BOX_CHEST, BOX_BIG, BOX_HOPPER, BOX_DISPENSER, BOX_DROPPER, BOX_PACK };
enum { FROM_NOWHERE, FROM_FRONT, FROM_RIGHT, FROM_BEHIND, FROM_LEFT };     /* (as you face) */
enum { HURT_FALL, HURT_AIR, HURT_HUNGER, HURT_LAVA, HURT_FIRE, HURT_BLAST, HURT_BLOCK, HURT_VOID, HURT_POISON, HURT_MAGIC, HURT_BLIGHT, HURT_BOLT, HURT_FOE,
       HURT_BEAST = 200 };                    /* + the animal's kind */
/* the camera: your eyes, or outside you behind your shoulder or in front, looking back */
enum { CAM_EYES, CAM_BEHIND, CAM_FRONT, CAMS };

/* What the folk trade (bag.c): so many things each, each so often, and again after a while. */
/* (folk.h) */

typedef struct Game {
    World world;
    Player player;
    int mode;                 /* MODE_SURVIVAL or MODE_CREATIVE */
    int bench;                /* the bag is open at a workbench: a grid of 3 x 3 */
    int shelves;              /* bookshelves round the rune table that is open */
    Slot inv[BAG_SLOTS];      /* 0-8 the hotbar; creative keeps a count of 1 in each */
    int slot;                 /* 0..7 */
    Pick target;              /* the block under the crosshair */
    int break_wait, place_wait;   /* ms until holding the key acts again */
    int break_done, break_need;   /* survival: ms spent on the block and ms it takes */
    int32_t break_at;         /* the block being broken (WIDX), -1 none */
    int name_ms;              /* how long the picked item's name still shows */
    const char *note;         /* a short message over the hotbar ("NEEDS A PICK") */
    int note_ms;
    int in_village;           /* 1: among the houses of one (its name was shown) */
    int health, air_ms;       /* survival */
    int drown_ms, regen_ms;
    int hurt_ms;              /* the red edge after being hurt */
    int hurt_from;            /* where the blow came from: FROM_* */
    int brush_ms, brush_at;   /* the brush, and the loose block it is at (WIDX) */
    int tough_rest;           /* fifths of a point toughness left over */
    int hurt_by;              /* what it was: HURT_*, or HURT_FOE + its kind */
    int chill_by;             /* whose cold (or brew) slows you: a kind of foe */
    int night_was;            /* it was night a frame ago (NIGHT FALLS is said once) */
    int hud_off;              /* only the view: behind the pause menu */
    int knocked_out;          /* health ran out: the screen says so; Enter wakes at spawn */
    int out_drawn;            /* that screen is in the buffer already: it isn't redrawn */
    fix spawn_x, spawn_y, spawn_z;
    int bag_open;             /* the Tab screen */
    int bag_cur, bag_held;    /* its cursor, and the slot picked up to move (-1 none) */
    Chests chests;            /* what lies in the chests you have used */
    int chest;                /* the one that is open (with bag_open), -1 none */
    Furnaces furnaces;        /* and in the furnaces (furnace.h) */
    int oven;                 /* the one that is open, -1 none */
    int runes;                /* the rune table is: 1 */
    int anvil;                /* an anvil is: 1, and where it stands */
    int anvil_x, anvil_y, anvil_z;
    uint32_t rune_seed;       /* what it offers */
    int trade;                /* you are at one of the folk: 1 + its work (JOB_*), or TRADE_* */
    int trade_who, trade_top; /* which of those kept (folk.f), and the first line in sight */
    FolkBook folk;            /* (saved) */
    struct { int on, realm, x, y, z; } died;      /* where you did last, for the Last Compass (saved) */
    int through;                                  /* the blow at hand goes through armour */
    int dark_ms, dark, dark_step;                 /* the dark a horn calls: left of it, how much there is, until the next bit */
    const char *trade_says;
    int all_tab;              /* creative's list: which part of it (bag.h, TAB_*) */
    int book_row;             /* the first row of recipes (or of creative's things) shown */
    Slot worn[WORN_SLOTS];    /* armour, head to feet */
    int food, sated, tired;   /* see FOOD_MAX */
    int tired_rest;           /* thousandths */
    int eat_ms, draw_ms;      /* into a bite; a bow drawn so long */
    int use_held;             /* Enter was held last frame */
    int hurt_rest;            /* hundredths of a point the armour left over */
    int xp;                   /* experience, points in all */
    int has_bed, bed_realm, bed_x, bed_y, bed_z;     /* where you slept last: you wake there */
    int sleep_ms;             /* asleep: left of the night */
    Drops drops;              /* things on the ground (drops.h) */
    Growth growth;
    Leaves leaves;
    int hopper_ms, hopper_turn;             /* machines.h */
    int raining, weather_ms;  /* and how long yet */
    Weather weather;
    Arrows arrows;
    Spark spark;              /* the wiring (spark.h) */
    int burn_ms, burn_rest;   /* on fire: how long yet */
    int heal_ms;              /* a golden apple at work */
    int portal_ms;            /* so long in a portal; -1: step out of it first */
    uint32_t rng;
    int chest_new, chest_moved;   /* it was not kept before; something in it has changed */
    Slot grid[GRID_CELLS];    /* what lies in the crafting grid while it is open */
    int bag_drawn;            /* it is in the buffer already, as bag_key says; 0 after */
    uint32_t bag_shown;       /* anything else was drawn there */
    int fps;                  /* set by the platform; shown in the corner */
    int show_info;            /* position and facing in the corner */
    unsigned frame;
    unsigned changes;         /* blocks broken or placed: the platform saves when it grows */
    unsigned stir;            /* blocks that changed by themselves: to be seen, not to save for */
    uint32_t day_ms;          /* the time of day, 0 .. DAY_MS (daytime.h); saved */
    uint32_t skip_ms;         /* what the time key still has to move it on, in fast motion */
    int clock_off;            /* benchmarks: always full day, no sun or stars */
    Water water;              /* water running into gaps broken next to it */
    /* the rift (part F): stand in a ring of 8 rift stones for RIFT_MS to go to the other
     * realm; ring_* is the surface ring to come back to (has_ring 0: none yet) */
    int rift_ms, rift_armed;
    int travelling;           /* 1: through a rift, 2: through a portal, 3: through the gate to the World's End, or home */
    int has_ring, ring_x, ring_y, ring_z;
    Animals animals;          /* part G: the few friendly animals near you (not saved) */
    FarMap far;               /* the far land past the rays' 48 blocks (far.h; not saved) */
    Lamps lamps;                        /* (first: tests give a game 0 or its own) */
    Light light;              /* where the sun's light falls (light.h; not saved) */
    int animal_at;            /* the one under the crosshair, nearer than any block; -1 */
    Foes foes;                /* the hostile creatures near you (foes.h; not saved) */
    Caves caves;              /* cages and horns near you (caves.h; not saved) */
    unsigned heard;           /* changes, when they last listened */
    int difficulty;           /* PEACEFUL .. HARD (saved) */
    int foe_at;               /* the one under the crosshair, nearer than anything else; -1 */
    int strike_ms;            /* until you can strike again */
    int safe_ms;              /* just hurt by one: no other blow counts for a moment */
    int foe_ms, foe_kind, foe_hp, foe_of;   /* the one struck last: shown for this long, with its health */
    int scare_held;           /* break was held last frame (strike once a press) */
    int hit_held;             /* the same whatever is aimed at (one swing at the air) */
    Hand hand;                /* your hand and what it holds, bottom right (hand.h) */
    Storm storm;              /* thunder, bolts, a rainbow, settling snow (storm.h) */
    Motes motes;              /* smoke, petals, dust and the like (motes.h) */
    Chips chips;              /* bits flying off blocks (chips.h) */
    int view;                 /* CAM_* */
    fix view_out;             /* how far out that camera is let: 0 .. 1 of its place */
    fix view_over;            /* and how far over your shoulder: 0, straight behind you .. 1 */
    int view_in_ms;           /* no room out there: in your eyes until there has been for this long */
    int view_straight;        /* it is going straight behind you: no room over the shoulder */
    fix aim;                  /* how far off what you look at is (REACH: nothing near) */
    You you;                  /* how you look from outside (you.h) */
    /* 2.4 */
    Boats boats;              /* (boat.h; saved) */
    uint8_t far_waited;       /* the far land's work was left out last time (a chunk was made at a gallop) */
    Horse horse;              /* (horse.h; saved with the animals) */
    CityLife city;            /* the lurkers of the World's End */
    Temple temple;            /* the sea temple's keepers, and your trident in the air */
    Raid raid;                /* bands, raids and what comes of them (raid.h; saved) */
    Carts carts;              /* (cart.h; saved) */
    Explored explored;        /* where you have been, for the map (map.h; saved) */
    int map_open;             /* MAP_*: its screen is up, and you stand still */
    int map_drawn;            /* it is in the buffer already, as map_key says */
    uint32_t map_shown;
    int cross_x, cross_z;          /* the temple on a temple map */
    int map_x, map_z, map_zoom;    /* the middle of it, and how far out: the map's own */
    Fishing fishing;          /* (fish.h) */
    Hunt hunt;                /* buried treasure (hunt.h; saved) */
    /* 2.6 */
    Falls falls;              /* sand and lit kegs in the air (falling.h; saved) */
    /* 2.7 */
    Gate gate;                /* eyes and pearls in the air (gate.h) */
    Beacons beacons;          /* the lights that reach the sky (saved) */
    MansionLife manor;        /* who of the mansion is about */
    Trials trials;            /* the trial chambers (their cages' rests saved) */
    Wilds wilds;              /* 3.2: gnarls and their hearts, bees, eggs (wilds.h) */
    Blight blight;            /* (blight.h; saved while it is about) */
    Dragon dragon;            /* (dragon.h; how it fares is saved) */
    int ending;               /* its words are up: for so long, ms (ending.c) */
    int wings_ms;             /* gliding: until they wear */
    /* 2.8 */
    Effects fx;               /* the potions at work on you (brew.h; saved) */
    Brewers brewers;          /* and the stands they are made on (saved) */
    int stand;                /* the one that is open, -1 none */
    Flasks flasks;            /* bottles in the air */
    int guard_ms;             /* the shield: how long it is held up (0: down) */
    int load_ms;              /* the crossbow: loaded for so long */
    int spying;               /* the spyglass is at your eye (counts down, so it stays there from frame to frame) */
    /* 3.0 */
    int box;                  /* what `chest` is: BOX_* */
    int chest2;               /* a big chest's other half (its lower three rows), -1 none */
    Fixtures fixtures;       /* what hangs in frames, stands on stands .. (fixtures.h; saved) */
    Slot home_put;           /* what is being put down (home.c) */
    int fire_rest;           /* until the campfire you stand on burns you again */
    Signs signs;              /* what is written on them (signs.h; saved) */
    int sign, sign_line;      /* the one you write on (with bag_open), -1 none; and where on it */
    /* the world itself (saved from version 14) */
    char name[WORLD_NAME + 1];    /* "": it has none yet */
    int drops_all;            /* when you die your things fall where you stood; 0: you keep them */
    uint32_t days;            /* mornings since it began */
    uint32_t played;          /* the last one played has the highest number */
    uint32_t slain;           /* monsters, by you */
    uint32_t deeds[2], deed_new[2];     /* advancements (deeds.h): done; not shown yet */
    int deed_on, deed_ms, deed_wait;    /* 1 + the one on the screen; for how long; until the next look */
} Game;

#define RIFT_MS 2000

/* Allocate and generate the world. Returns 0, or -1 if there wasn't memory for it. */
int game_init(Game *g, uint32_t seed, int mode);
/* Start the saved world in buf (save.h): 0, -1 if the save is not right (nothing is
 * changed then), -2 if there wasn't memory. */
int game_load(Game *g, const uint8_t *buf, long len);
void game_free(Game *g);
void game_update(Game *g, const Input *in, int dt_ms);
/* The item in the picked hotbar slot (0: empty). */
int game_held(const Game *g);
/* Wake up again at the spawn point after being knocked out, keeping the bag. The world
 * is made again round it if it's out of the window (about a second, like a load). */
void game_wake(Game *g);
/* One of what you hold is used up (survival); it wears by so much; a random number. */
void game_use_one(Game *g);
void game_wear_held(Game *g, int by);
void game_anvil_worn(Game *g);        /* the open anvil, by one job */
void game_anvil_sparks(Game *g);          /* over the anvil just used */
uint32_t game_rnd(Game *g);
void game_strike_at(Game *g);              /* you strike the monster aimed at (foe_at) */
/* You are hurt so many points (survival); by: HURT_*. */
void game_hurt(Game *g, int points, int by);
/* A creature, an animal struck so hard from (px, pz), and not by your hand. */
void game_strike_foe(Game *g, int i, int points, fix px, fix pz);
void game_strike_animal(Game *g, int i, int points, fix px, fix pz);
/* Is your shield up? */
static inline int game_guards(const Game *g) { return g->guard_ms >= GUARD_MS; }
/* You strike with what you hold (its wear, your arm): for so many points. */
int game_strike(Game *g);
/* Block (x, y, z) changed: what hung on it falls off, what lay on it may fall. */
void game_settle(Game *g, int x, int y, int z);
/* The chest (hopper, dispenser) at (x, y, z), kept from now on with what lies in it: its number, -1: no memory. */
int game_keep_chest(Game *g, int x, int y, int z);
/* Water or lava out of a bucket into that cell (in the Ember water boils away). */
void game_pour(Game *g, Block liquid, int x, int y, int z);
/* Fire struck at the block (bx, by, bz), in the cell (x, y, z) before it: a keg burns, a portal opens. */
void game_light(Game *g, int x, int y, int z, int bx, int by, int bz);
/* Ground bones for what grows at (x, y, z) (top: its upper side is meant): 1 if they did something. */
int game_feed(Game *g, int x, int y, int z, int top);
/* A block comes down there: who stands in it is hurt, and lifted onto it. 0: there is no room to. */
int game_make_room(Game *g, int x, int y, int z);
/* A keg bursts at (x, y, z). */
void game_burst(Game *g, fix x, fix y, fix z);
/* That block is gone, and what was in it lies there; of itself nothing is left. (game_settle after a few of them.) */
/* A lever, a button, a door or a trapdoor at (x, y, z): as if you had used it. 1: there was one. */
int game_work(Game *g, int x, int y, int z);
void game_tear(Game *g, int x, int y, int z);
/* What a blast (ox, oy, oz) away gives a thing: how fast it flies off, blocks a second; 0: too far. */
int blast_push(fix ox, fix oy, fix oz, fix *vx, fix *vy, fix *vz);
/* Grass and the like: a block put there takes its place. */
int block_soft(Block b);
/* The first liquid you look at, before any block: 1 and its place. */
int game_liquid_seen(const Game *g, int *x, int *y, int *z);
/* Show a short message over the hotbar. */
void game_note(Game *g, const char *s);
/* Go through the rift now: to the Netherglow from the surface, or back to the ring you came
 * through. The window is made again there (about a second, like a load). */
void game_travel(Game *g);
/* An obsidian frame round the open cell (x, y, z)? A portal opens in it: 1. */
int game_open_portal(Game *g, int x, int y, int z);
/* Through a portal: the ember world, or back. An eighth of the way there is the whole way here;
 * out of the nearest portal you know on the other side, or one that opens there for you. */
void game_portal(Game *g);
/* Through the gate: to the World's End, or home from there, to your bed or where the world began. */
void game_gate(Game *g);
/* Is the player standing in a ring of rift stones (feet level)? */
int game_in_ring(const Game *g);
/* From the surface into the Deeps under it (REALM_DEEPS) or back, on the spot: game_update does it
 * where the two run into one another. */
void game_cross(Game *g, int realm);
/* What lies in the chest at (x, y, z) of the realm you are in, kept or worked out. */
void game_chest_things(const Game *g, int x, int y, int z, Slot s[CHEST_SLOTS]);
/* A slot's count in its corner (the slot's top-left at x, y; 20 x 20). */
void game_draw_count(uint16_t *fb, int n, int x, int y);
/* And how worn it is, along its bottom, with a glint if a rune is on it. */
void game_draw_wear(uint16_t *fb, const Slot *s, int x, int y);
/* Draw the view and the HUD. scale: 1 full detail, 2 half (faster). */
void game_draw(Game *g, uint16_t *fb, int scale);
/* The same without the HUD and the hand: what a menu lies over. */
void game_draw_plain(Game *g, uint16_t *fb, int scale);
/* The plain view (no Tab screen, not knocked out or travelling) a ray per pixel, in parts
 * 0 .. parts - 1 over as many frames, without the HUD and (when it can: the return of the
 * last part says so) without the animals: game_draw's picture sharpened, for while the
 * picture stands still. */
int game_draw_sharp(Game *g, uint16_t *fb, int part, int parts);
/* A sharpened picture shown: sharp copied to fb, the animals drawn over it if it was made
 * without them (no_animals), and the HUD. */
void game_draw_over(Game *g, uint16_t *fb, uint16_t *sharp, int no_animals);
/* The Tab screen is on the screen as it would be drawn now: nothing to draw. */
int game_bag_still(const Game *g);
/* Your eyes: where you aim from. */
#define SPY_ZOOM 6             /* how many times as near a spyglass brings things */
Camera game_camera(const Game *g);
/* Where the picture is seen from: the eyes, or outside you (never in a block, nor with one
 * between: up against a wall it is the eyes again). Returns whether it is outside. */
int game_view_camera(const Game *g, Camera *c);
void game_next_view(Game *g);
/* A key for all that game_draw's picture is made from: when
 * it is the same as for the last picture drawn, so is the picture, and the platform can
 * show that one again. (The Tab, knocked-out and travelling screens aren't covered.) */
uint32_t game_picture_key(const Game *g, int scale);
/* The same key in parts, by what a change calls for while the player stands still (still.c):
 * the camera (and detail, and the block aimed at); the world in view (block changes, the
 * light); the animals in view; slow things (the sun, moon and stars moving when they show,
 * chunks and far land being made: a sharp picture can be drawn afresh behind the one
 * shown); and the HUD. */
enum { KEY_CAMERA, KEY_WORLD, KEY_ANIMALS, KEY_SLOW, KEY_HUD, KEY_LIGHT, KEY_LIVE, GAME_KEYS };
/* A frame that leaves a still picture up: follow the daylight behind it (render_day_idle). */
void game_light_idle(const Game *g);
void game_picture_keys(const Game *g, int scale, uint32_t key[GAME_KEYS]);
