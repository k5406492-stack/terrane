/* The Blight (3.1): the second boss, and one you call yourself: four ash sand in a T, three dark skulls on top.
 * It grows for a while and can't be hurt, bursts, flies over you and shoots skulls with its three heads; under
 * half its health it comes down and runs at you, and arrows glance off it. Struck, it breaks the blocks round it.
 * Beaten, it leaves a night star. One at a time; kept with the world. Platform-free. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "foes.h"
#include "render.h"

struct Game;
struct Input;

#define BLIGHT_HP 300
#define BLIGHT_GROWS_MS 11000
#define BLIGHT_SKULLS 8
#define BLIGHT_BOXES (9 + BLIGHT_SKULLS)
#define BLIGHT_WAITS 128                 /* so far from you it stays where it is */
#define BLIGHT_BREAKS 20000              /* so many blocks in a fight; then its skulls only hurt */

typedef struct {
    int hp;                              /* 0: none is about. Saved, as are the next ones */
    int grow_ms, broke;
    uint8_t realm, helped;               /* helped: the bone knights have come */
    fix x, y, z;                         /* its feet, if it had any */
    fix vx, vy, vz;
    int yaw, look[3];                    /* the heads' ways, from its body's */
    int beat, shoot_ms[3];
    int heal_ms, hit_ms, tear_ms, blast_ms, dying_ms, bite_ms, stuck_ms;
    struct { fix x, y, z, vx, vy, vz; int16_t ms; uint8_t blue; } skull[BLIGHT_SKULLS];
    int at;                              /* you aim at it */
    Blow blow;
} Blight;

/* A dark skull has just been put down there: if that makes the shape, it is called. */
void blight_called(struct Game *g, int x, int y, int z);
/* Would a skull there call it, and may it not? Then why (0: all is well). */
const char *blight_refused(struct Game *g, int x, int y, int z);
int blight_here(const struct Game *g);   /* to be fought, or growing */
int blight_low(const Blight *b);         /* down at you: arrows glance off */
void blight_update(struct Game *g, int dt_ms);
void blight_aim(struct Game *g);
int blight_struck(struct Game *g, const struct Input *in);
void blight_arrows(struct Game *g, int dt_ms);
int blight_boxes(const struct Game *g, const Camera *eye, RBox *out, int max);
/* Its blow has landed: the blight is on you. */
void blight_bit(struct Game *g);
