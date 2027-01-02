/* The player: walking, running, jumping, swimming and bumping into blocks, and how the eyes
 * move with it (a small bob in step, a dip on landing). */
#pragma once
#include "world.h"

#define P_HALF   FIX_FRAC(3, 10)     /* half the body width: 0.6 blocks wide */
#define P_HEIGHT FIX_FRAC(18, 10)    /* 1.8 blocks tall */
#define P_EYE    FIX_FRAC(162, 100)  /* eyes 1.62 blocks above the feet */
#define PITCH_MAX DEG(88)

/* What the player asked for this frame; each platform fills it from its own keys. */
typedef struct Input {
    int move_x, move_z;      /* -1, 0, 1: strafe left/right, back/forward */
    int jump;                /* held */
    int sneak;               /* held: slowly, and over no edge (flying: down; on a ladder: hold on) */
    int look_dx, look_dy;    /* turn right / look up, in angle steps (4096 a turn) */
    int turn_x, turn_y;      /* -1, 0, 1: a turning key held (eased in and out) */
    int break_held, place_held;
    int hotbar_delta;        /* -1, 0, +1 */
    int hotbar_slot;         /* 0: no change, 1-9: pick that slot */
    int block_delta;         /* -1, 0, +1: change the block in the picked slot (creative) */
    /* pressed this frame (not held): */
    int bag;                 /* open or close the Tab screen */
    int nav_x, nav_y;        /* -1, 0, 1: move its cursor (nav_y -1 is up) */
    int ok, back;            /* Enter, Esc there (and on the knocked-out screen) */
    int skip_time;           /* creative: move the time of day on (SKIP_TIME_MS) */
    int view;                /* the next camera: your eyes, behind you, in front of you */
    int typed;               /* a letter for a sign ('\b': one back), only while g->sign >= 0 */
} Input;

typedef struct {
    fix x, y, z;             /* feet, centre of the body */
    fix vx, vy, vz;          /* blocks per second */
    int yaw, pitch;
    int on_ground, in_water;
    int in_lava;             /* (in_water too, then) */
    int head_in_water;       /* the eyes are under water */
    fix fall_top;            /* the highest y since last standing or swimming */
    fix landed;              /* blocks fallen, set on the step that lands (0 otherwise) */
    fix splash;              /* how fast you went into water, set on that step (0 otherwise) */
    int running, tap_ms, fwd_was;    /* tap_ms: a second tap forward within this runs */
    int off_ms;              /* since last standing: a jump still counts just past an edge */
    int turn_v[2], turn_rem[2];      /* turning by key: angle steps a second, and 1/1000s */
    int step_phase;          /* where in a stride (ANGLE_STEPS: left foot and right) */
    fix step_amp;            /* how much of a stride: 0 standing, 1 walking */
    int chill_ms;            /* chilled (a rimewisp): slower for this long */
    fix dip, dip_v;          /* the eyes' spring: blocks from rest (landing, being hurt) */
    int can_fly, flying;     /* creative: two quick jumps start and stop it */
    int up_ms, up_was;       /* a second jump within this flies */
    int on_ladder;
    int sneaking, jumped;    /* jumped: jumps since the last update */
    fix duck;                /* how much lower the eyes are for it */
    int hungry;              /* too hungry to run */
    int slowed;              /* (drawing a bow, eating) */
    int hush;                /* the SWIFT SNEAK on your leggings: 0 .. 3 */
    int winged, gliding;     /* wings on your back (2.7); they carry you */
    int pace, leap, feather; /* potions (2.8): on foot so many 256ths quicker (under 0: slower); a higher jump (1, 2);
                              * falling softly. The game sets them (brew.h) */
    int lift_ms;             /* a lurker's bolt (3.0): you rise, whether you want to or not */
    int jump_was;
    int boost_ms;            /* a rocket pushes your wings on (3.2): left of it */
    int look_rem[2];         /* ... and by pad or mouse: what that left over */
    int scope;               /* a spyglass at your eye: turning is so many times slower */
} Player;

/* 0: the eyes keep level (no bob, no dip); for the pause menu's STEP SWAY button */
extern int player_bob;

/* The things a body in the shape of a box, half wide to each side and so high, would be in at (x, y, z). ext
 * (or 0): the lowest low edge and the highest high edge of them along x, y and z, for touching them exactly. */
typedef struct { fix lo[3], hi[3]; } Extent;
int body_touches(const World *w, fix x, fix y, fix z, fix half, fix high, Extent *ext);
void player_place(Player *p, const World *w, fix x, fix y, fix z);
/* How high the eyes are above the feet now (P_EYE, bob and dip). */
fix player_eye(const Player *p);
/* Knock the eyes down a little (hurt): v in blocks a second. */
void player_knock(Player *p, fix v);
/* Pushed: at least so fast that way (blocks a second), and up. */
void player_push(Player *p, fix vx, fix vy, fix vz);
void player_update(Player *p, const World *w, const Input *in, int dt_ms);
/* Would the body overlap block (bx,by,bz)? Used so you can't build a block inside yourself. */
int player_overlaps(const Player *p, int bx, int by, int bz);
/* The same for the parts of shaped block b there that you bump into (shapes.h). */
int player_in_shape(const Player *p, const World *w, int bx, int by, int bz, Block b);
