/* What to do with the screen each frame while the view may be standing still: still.h. */
#include "still.h"
#include <string.h>

void still_start(Still *s, int parts)
{
    memset(s, 0, sizeof *s);
    s->parts = parts;
}

void still_forget(Still *s) { s->have = 0; }

int still_next(Still *s, const uint32_t key[GAME_KEYS], int plain, int sharpen)
{
    const int can = sharpen && s->parts > 0;
    const int same_camera = plain && s->have && key[KEY_CAMERA] == s->shown[KEY_CAMERA];
    s->calm -= s->calm > 0;
    if (!same_camera || key[KEY_WORLD] != s->shown[KEY_WORLD]) {
        /* the camera moved, or a block or the light changed: drawn as ever */
        s->calm = same_camera ? STILL_CALM : 0;
        memcpy(s->shown, key, sizeof s->shown);
        s->have = plain, s->part = 0, s->up = 0, s->again = 0;
        return STILL_DRAW;
    }
    const int hud = key[KEY_HUD] != s->shown[KEY_HUD];
    const int animals = key[KEY_ANIMALS] != s->shown[KEY_ANIMALS];
    const int light = key[KEY_LIGHT] != s->shown[KEY_LIGHT];
    const int live = key[KEY_LIVE] != s->shown[KEY_LIVE] && key[KEY_LIVE];
    s->again |= light || key[KEY_SLOW] != s->shown[KEY_SLOW];
    if (s->part == 0)
        s->again = 0;                   /* (none begun: the next has it anyway) */
    else if (s->again && s->part == s->parts)
        s->part = 0, s->again = 0;      /* a fresh sharp picture, behind the one shown */
    memcpy(s->shown, key, sizeof s->shown);
    if (s->up) {
        if (animals && !s->no_animals) {
            /* (under water the animals are in the sharp picture: drawn as ever) */
            s->part = 0, s->up = 0, s->again = 0, s->calm = STILL_CALM;
            return STILL_DRAW;
        }
        if (hud || animals || live)
            return STILL_OVER;
    } else if (hud || (light && !can) || (animals && (!can || (s->part == 0 && s->calm > 0)))) {
        /* a blurred picture on the screen: drawn again (a sharp one under way goes on: its
         * parts are in a buffer of their own) */
        return STILL_DRAW;
    }
    if (s->calm == 0 && can && s->part < s->parts && (s->part > 0 || sharpen == STILL_READY)) {
        if (++s->part == s->parts)
            s->up = 1;
        return STILL_SHARPEN;
    }
    return STILL_NAP;
}
