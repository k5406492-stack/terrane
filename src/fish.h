/* Fishing (2.4): a rod thrown out over water, a float that dips when something bites, and Enter
 * at that moment to pull it in. Mostly fish, now and then something better. Not saved. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "render.h"

struct Game;
struct Input;

#define FISH_BOXES 24                     /* the float and the line */

/* wound in; flying; lying on land; waiting in water; something has it */
enum { FISH_IN, FISH_FLIES, FISH_LIES, FISH_WAITS, FISH_BITES };

typedef struct {
    int state;                            /* FISH_* */
    fix x, y, z, vx, vy, vz;              /* the float */
    int ms;                               /* until the bite, or until it is gone again */
    int age_ms;                           /* since it was thrown */
    int from;                             /* the way something swims up from */
    int slot;                             /* the rod's, */
    uint8_t realm;                        /* and where it was thrown */
} Fishing;

void fish_reset(Fishing *f);
/* Enter pressed: throw it out, or pull it in. 1 if you hold a rod. */
int fish_use(struct Game *g, int item);
/* Every frame: the float flies, floats and dips; it comes in when you put the rod away or go too far. */
void fish_update(struct Game *g, int dt);
/* outside: the eye isn't in your head, so the line goes from the hand of your figure. */
int fish_boxes(const struct Game *g, const Camera *eye, int outside, RBox *out, int max);
/* What a catch is, from a random number: the item, how many, and its wear. For the game and the tests. */
int fish_catch(uint32_t r, int *n, int *wear);
