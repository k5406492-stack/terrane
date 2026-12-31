/* Your own hand at the bottom right of the view: a bare, square arm in a short sleeve, holding what
 * is in the picked hotbar slot. It swings when you break or strike, reaches out when you
 * place or feed, changes what it holds below the edge of the screen, and sways a little with
 * your steps, turns and jumps. At rest it doesn't move at all, so a picture standing still
 * can stay on the screen (still.h). It is drawn with the HUD, at any detail the same. */
#pragma once
#include <stdint.h>
#include "player.h"

enum { HAND_REST, HAND_SWING, HAND_PUT };
#define HAND_SWING_MS 300
#define HAND_PUT_MS 220

typedef struct {
    int item;                /* what it holds now (0: nothing) */
    int down;                /* how far it is lowered to change that: 0 .. 256 */
    int act, act_ms;         /* what it is doing, and for how long */
    int yaw, pitch;          /* where you looked last time */
    int lag_x, lag_y;        /* swung behind by a turn, 1/16 pixels */
    int air;                 /* by a jump or a fall, 1/16 pixels */
    /* as drawn: */
    int x, y;                /* off its place, 1/16 pixels */
    int swing;               /* into a swing or a put: 0 .. ARM_KEYS * 256 (arm_pose.h) */
    int roll;                /* what it holds is turned, angle steps (+ clockwise) */
    int light[3];            /* 256: full */
    int draw;                /* a bow, drawn so far: 0 .. 256 (the game sets it) */
    int shield;              /* one on your other arm: 1 + how far it is raised, 0 .. 256 (so too) */
    int unseen;              /* a potion hides your arm */
} Hand;

void hand_reset(Hand *h, const Player *p, int item);
/* Begin to swing or put (nothing if it is still doing that). */
void hand_do(Hand *h, int act);
/* item: what the slot holds; light: the light where you stand, 256 full, for r g b. */
void hand_update(Hand *h, const Player *p, int item, const int light[3], int dt_ms);
/* The same when it would be drawn the same. */
uint32_t hand_key(const Hand *h);
void hand_draw(uint16_t *fb, const Hand *h);
