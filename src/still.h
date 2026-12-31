/* What to do with the screen each frame while the view may be standing still (the game's
 * loop, main_game_nspire.c).
 *
 * A picture whose keys (game_picture_keys) haven't changed is left on the screen, and the
 * frames that would nap sharpen it instead: the view drawn again a ray per pixel, a part a
 * frame, into a buffer of its own, and shown when all parts are done. Once a sharp picture
 * is up, changes that don't need the view drawn again keep it sharp (drawn blurred each
 * time, they made the picture flicker between the two):
 *   - the HUD, and animals moving: the sharp picture (kept without the HUD and, but under
 *     water, without the animals) is copied back and they are drawn over it;
 *   - water, lava and portals (KEY_LIVE): their dots are put anew in the sharp picture itself (render_live_beat);
 *   - the sun, moon and stars moving (a step every 0.17 s, when they show), chunks and far
 *     land being made, and the daylight changing (KEY_LIGHT; every step of dusk and dawn
 *     used to show a blurred picture): a fresh sharp picture is made behind the one shown.
 * A block changing with the camera still draws the view as usual, and sharpening then
 * waits until the view has been calm for a while (STILL_CALM frames). */
#pragma once
#include <stdint.h>
#include "game.h"

#define STILL_CALM 25                   /* frames of calm before sharpening again */

typedef struct {
    uint32_t shown[GAME_KEYS];          /* the keys of the picture on the screen */
    int have;                           /* ... if it is a plain view */
    int parts;                          /* parts a sharp picture is made in (0: never) */
    int part;                           /* parts drawn of the sharp one being made */
    int up;                             /* the picture on the screen is a sharp one */
    int no_animals;                     /* ... kept without the animals (the caller sets) */
    int calm;                           /* frames still to wait before sharpening */
    int again;                          /* something slow changed while one was being made */
} Still;

enum {
    STILL_DRAW,     /* draw the view as usual (game_draw) and show it */
    STILL_OVER,     /* show the sharp picture again, animals and HUD drawn over it */
    STILL_SHARPEN,  /* draw part s->part - 1 of the sharp picture (game_draw_sharp); when
                     * s->up it is done: set s->no_animals and show it as for STILL_OVER */
    STILL_NAP,      /* leave the screen as it is */
};

void still_start(Still *s, int parts);
/* Forget the picture on the screen (something else was drawn over it). */
void still_forget(Still *s);
/* The frame's action, for the picture's keys now. plain: the view with only the HUD
 * (no Tab screen, not knocked out or travelling); sharpen: STILL_READY sharpening can be
 * done (half detail), STILL_WAIT it will be, but its tables aren't built for the light yet
 * (render_light_ready), 0 never. The state is moved on as if the action is carried out. */
enum { STILL_WAIT = -1, STILL_READY = 1 };
int still_next(Still *s, const uint32_t key[GAME_KEYS], int plain, int sharpen);
