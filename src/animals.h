/* Friendly animals and folk: small block-built creatures that wander near the
 * player, run off when struck and, given the food they like, follow you for a minute.
 * Only a few live at once, all near you: they come and go as you move and aren't saved.
 *
 * On the grasslands: cows, pigs, sheep, chickens and tumblers (long-eared hoppers); on
 * shores and marshes the shellback, a slow, flat turtle; in the Hollow the glowmite, a violet
 * crawler in rings with glowing plates on its back. They are built of a few plain boxes each,
 * a sixteenth of a block to a texel, in the way block games build theirs; the skins on them (skins.h) are drawn here.
 *
 * And the hearthlings, who live in the villages (village.h): long-robed folk with folded
 * arms and big noses, some in straw hats, each with a lit lantern on their back. They come out
 * of the houses' doors, go about between the plots and the square, and stop to look at you. */
#ifndef TERRANE_ANIMALS_H
#define TERRANE_ANIMALS_H

#include <stdint.h>
#include "fixed.h"
#include "world.h"
#include "render.h"

#define ANIMALS_MAX 6            /* alive at once */
#define ANIMAL_NEAR 40           /* they come no nearer than 14 blocks and go past 48 */
#define ANIMAL_FED_MS 60000      /* fed: follows you this long */
#define ANIMAL_BOXES 18          /* boxes in the biggest animal, with its heart */

enum { A_TUMBLER, A_SHELLBACK, A_GLOWMITE, A_FOLK, A_COW, A_PIG, A_SHEEP, A_CHICKEN, A_KINDS };

typedef struct {
    fix x, y, z;                 /* feet, the middle of the body */
    int yaw, want;               /* facing: (sin yaw, cos yaw) on the ground; turning to */
    uint8_t kind, alive;
    int walk_ms;                 /* > 0 walking for this long, else resting for -walk_ms */
    int fed_ms, flee_ms, heart_ms;
    int dodge_ms;                /* going round something: want stays as it is this long */
    fix speed;                   /* now (the tumbler: of its next hop) */
    fix rise;                    /* drawn this much over y: a step up or down is not at once */
    int stride;                  /* where the legs are in a stride, angle steps */
    fix gait;                    /* how much of one they take: 0 standing, 1 walking */
    int hop_ms, hop_len, hop_rest;   /* the tumbler: into a hop, how long, and the wait after */
    fix hop_v, hop_h;            /* its speed and height */
    int joy;                     /* hops on the spot still to do (fed) */
    int head;                    /* the head turned this far from the body */
    int act, act_ms, act_len, act_side;  /* standing about: a look, a twitch (animals.c) */
    uint8_t look, going;         /* folk: their work (JOB_*) | their village's style << 3; 1: on the way to nx, nz */
    uint8_t spot;                /* the spot they are off to (village_spot; HOME: their house) */
    uint8_t home;                /* the plot they live on */
    int16_t vx, vz;              /* the area of their village (FOLK_ASTRAY: none) */
    int nx, nz;                  /* the next column on the way */
    int greet_ms;                /* until they stop for you again */
    fix tuck;                    /* the shellback: drawn into its shell, 0 .. 1 */
} Animal;

typedef struct {
    Animal a[ANIMALS_MAX];
    int spawn_ms;
    uint32_t rng;
    int fed_total;               /* how many times one was fed (for the log) */
    int night;                   /* set by the game: folk go home, and stay in */
} Animals;

void animals_reset(Animals *z, uint32_t seed);
/* Wander, follow, flee; bring new ones in out of sight and let far ones go. */
void animals_update(Animals *z, const World *w, fix px, fix py, fix pz, int player_yaw,
                    int dt_ms);
/* Put one at (x, y, z) facing yaw (tests and pictures); its index, or -1 if all in use. */
int animals_put(Animals *z, int kind, fix x, fix y, fix z_, int yaw);
int animals_count(const Animals *z);
/* The animal a ray from the eye (direction unit length) meets first within max_dist, and
 * how far; -1 if none. */
int animals_pick(const Animals *z, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz,
                 fix max_dist, fix *dist);
/* Feed animal i with item: 1 if it eats it (then it follows you), 0 if not its food. */
int animals_feed(Animals *z, int i, int item);
/* Folk: put one at home in the village of area (vx, vz) (tests; animals_update does so). */
#define FOLK_MOST 4
enum { JOB_FARMER, JOB_LIBRARIAN, JOB_CLERIC, JOB_SMITH, JOB_COOK, FOLK_JOBS };
int animals_put_folk(Animals *z, const World *w, int vx, int vz, int plot);
/* Struck: it runs away from (px, pz) for a few seconds. */
void animals_scare(Animals *z, int i, fix px, fix pz);
/* The food each kind likes, and its name. */
int animal_food(int kind);
const char *animal_name(int kind);
/* Every animal's boxes, for render_set_boxes; how many (at most max). */
int animals_boxes(const Animals *z, RBox *out, int max);

#endif
