/* The pause menu (Menu on the calculator, P on the PC): the game stops (the clock, health,
 * water, animals) and the frame stays, dimmed, under two pages of buttons:
 *   Back to Game, Save World, Options, Advancements (deeds.h, a page of its own), Save and Quit; and the options, two to a row:
 *   Detail: Half / Full, Corner Shading: ON / OFF, View Bobbing: ON / OFF (the view and the hand
 *   moving with your steps, player_bob), Camera: Eyes / Behind / In Front (game.h, CAM_*),
 *   Position: OFF / ON, Difficulty: Peaceful .. Hard, Particles: All / Few / Off (motes_level),
 *   Swaying Plants: ON / OFF (render_wind), Done; under them the world's name and seed.
 * Platform-free like title.h: the caller turns its keys into TK_* (title.h), calls
 * pause_key, and does what it answers (saving, the detail, quitting are the platform's). */
#pragma once
#include <stdint.h>
#include "game.h"
#include "title.h"

enum { PAUSE_RESUME, PAUSE_SAVE, PAUSE_DETAIL, PAUSE_SHADING, PAUSE_SWAY, PAUSE_VIEW, PAUSE_POSITION,
       PAUSE_QUIT, PAUSE_OPTIONS, PAUSE_DONE, PAUSE_DIFFICULTY, PAUSE_DEEDS, PAUSE_MOTES, PAUSE_WIND };
#define PAUSE_NOTHING (-1)
#define PAUSE_TURNED (-2)     /* the other page now: draw the world again under it */

typedef struct {
    int page;                 /* 0; 1: the options; 2: the advancements */
    int group;                /* which of theirs: DEED_GROUPS */
    int sel;                  /* the button picked on it, row by row */
    int full_detail;          /* shown on the DETAIL button */
    int shading;              /* ... SHADING (corner shading, render_ao: about 3 ms a frame) */
    const char *message;      /* on the Save button ("Saved"); 0: none */
} Pause;

/* What button i of a page is (PAUSE_*), or PAUSE_NOTHING past its last. */
int pause_button(int page, int i);
/* A key: the button chosen (PAUSE_*; Esc and Menu give PAUSE_RESUME, from the options the
 * first page), PAUSE_TURNED, or PAUSE_NOTHING. */
int pause_key(Pause *p, int key);
/* Dim the frame on screen, for under the menu (once: the menu redraws over it). */
void pause_dim(uint16_t *fb);
/* The menu, over the dimmed frame. Every part that changes is drawn opaque, so it can be
 * drawn again over itself after a key without drawing the world again. */
void pause_draw(uint16_t *fb, const Pause *p, const Game *g);
