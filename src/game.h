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
#include "hand.h"
#include "chips.h"
#include "you.h"
#include "chests.h"
#include "foes.h"

#define SKIP_RATE 20u          /* ... this many times as fast: 3 s of it */
#define SKIP_TIME_MS 60000u   /* creative: the time key moves the day on a minute */

#define REACH FIX(5)          /* how far away you can break and place blocks */
#define STRIKE_REACH FIX_FRAC(38, 10)   /* and strike a creature */
#define HEALTH_MAX 20         /* shown as 10 hearts */
#define AIR_MS 10000          /* how long you can stay under water */

enum { MODE_SURVIVAL, MODE_CREATIVE };
enum { FROM_NOWHERE, FROM_FRONT, FROM_RIGHT, FROM_BEHIND, FROM_LEFT };     /* (as you face) */
enum { HURT_FALL, HURT_AIR, HURT_FOE };
/* the camera: your eyes, or outside you behind your shoulder or in front, looking back */
enum { CAM_EYES, CAM_BEHIND, CAM_FRONT, CAMS };

typedef struct {
    World world;
    Player player;
    int mode;                 /* MODE_SURVIVAL or MODE_CREATIVE */
    Slot inv[BAG_SLOTS];      /* 0-7 the hotbar; creative keeps a count of 1 in each */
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
    int calm_ms;              /* ms since last hurt: health comes back after a while */
    int drown_ms, regen_ms;
    int hurt_ms;              /* the red edge after being hurt */
    int hurt_from;            /* where the blow came from: FROM_* */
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
    int chest_new, chest_moved;   /* it was not kept before; something in it has changed */
    Slot grid[GRID_CELLS];    /* what lies in the crafting grid while it is open */
    int bag_drawn;            /* it is in the buffer already, as bag_key says; 0 after */
    uint32_t bag_shown;       /* anything else was drawn there */
    int fps;                  /* set by the platform; shown in the corner */
    int show_info;            /* position and facing in the corner */
    unsigned frame;
    unsigned changes;         /* blocks broken or placed: the platform saves when it grows */
    uint32_t day_ms;          /* the time of day, 0 .. DAY_MS (daytime.h); saved */
    uint32_t skip_ms;         /* what the time key still has to move it on, in fast motion */
    int clock_off;            /* benchmarks: always full day, no sun or stars */
    Water water;              /* water running into gaps broken next to it */
    /* the rift (part F): stand in a ring of 8 rift stones for RIFT_MS to go to the other
     * realm; ring_* is the surface ring to come back to (has_ring 0: none yet) */
    int rift_ms, rift_armed, travelling;
    int has_ring, ring_x, ring_y, ring_z;
    Animals animals;          /* part G: the few friendly animals near you (not saved) */
    FarMap far;               /* the far land past the rays' 48 blocks (far.h; not saved) */
    int animal_at;            /* the one under the crosshair, nearer than any block; -1 */
    Foes foes;                /* the hostile creatures near you (foes.h; not saved) */
    int peaceful;             /* MONSTERS: OFF in the options: none come (saved) */
    int foe_at;               /* the one under the crosshair, nearer than anything else; -1 */
    int strike_ms;            /* until you can strike again */
    int safe_ms;              /* just hurt by one: no other blow counts for a moment */
    int foe_ms, foe_kind, foe_hp, foe_of;   /* the one struck last: shown for this long, with its health */
    int scare_held;           /* break was held last frame (strike once a press) */
    int hit_held;             /* the same whatever is aimed at (one swing at the air) */
    Hand hand;                /* your hand and what it holds, bottom right (hand.h) */
    Chips chips;              /* bits flying off blocks (chips.h) */
    int view;                 /* CAM_* */
    fix view_out;             /* how far out that camera is let: 0 .. 1 of its place */
    fix view_over;            /* and how far over your shoulder: 0, straight behind you .. 1 */
    int view_in_ms;           /* no room out there: in your eyes until there has been for this long */
    int view_straight;        /* it is going straight behind you: no room over the shoulder */
    fix aim;                  /* how far off what you look at is (REACH: nothing near) */
    You you;                  /* how you look from outside (you.h) */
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
/* Show a short message over the hotbar. */
void game_note(Game *g, const char *s);
/* Go through the rift now: to the Hollow from the surface, or back to the ring you came
 * through. The window is made again there (about a second, like a load). */
void game_travel(Game *g);
/* Is the player standing in a ring of rift stones (feet level)? */
int game_in_ring(const Game *g);
/* What lies in the chest at (x, y, z) of the realm you are in, kept or worked out. */
void game_chest_things(const Game *g, int x, int y, int z, Slot s[CHEST_SLOTS]);
/* A slot's count in its corner (the slot's top-left at x, y; 20 x 20). */
void game_draw_count(uint16_t *fb, int n, int x, int y);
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
void game_draw_over(Game *g, uint16_t *fb, const uint16_t *sharp, int no_animals);
/* The Tab screen is on the screen as it would be drawn now: nothing to draw. */
int game_bag_still(const Game *g);
/* Your eyes: where you aim from. */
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
enum { KEY_CAMERA, KEY_WORLD, KEY_ANIMALS, KEY_SLOW, KEY_HUD, KEY_LIGHT, GAME_KEYS };
/* A frame that leaves a still picture up: follow the daylight behind it (render_day_idle). */
void game_light_idle(const Game *g);
void game_picture_keys(const Game *g, int scale, uint32_t key[GAME_KEYS]);
