/* The dragon at the World's End (2.7). It flies round over the fountain, swoops at you, and now
 * and then comes down on the fountain and breathes at you: there it can be reached, and arrows
 * glance off it. Crystals on the eight pillars give it its health back while one is near; one
 * that is struck bursts. Beaten, it leaves the way home, an egg, and wings.
 * Its health, the crystals and how far you have come are saved; where it is isn't. Platform-free. */
#pragma once
#include <stdint.h>
#include "fixed.h"
#include "foes.h"
#include "player.h"
#include "render.h"
#include "textures.h"

struct Game;

#define DRAGON_HP 200
#define DRAGON_TRAIL 24
#define DRAGON_BOXES 112
enum { D_CIRCLE, D_SWOOP, D_LAND, D_PERCH, D_DYING };

typedef struct {
    int hp;                      /* saved, as are the next three */
    uint8_t broken;              /* the crystals that are gone, a bit each */
    uint8_t beaten, ended;       /* it is gone for good; you have seen the ending */
    uint8_t mode, struck;        /* struck: this swoop has hit you */
    fix x, y, z, vy;             /* the middle of its body */
    int yaw, look;               /* look: its head, from its body's way */
    int ms, beat;                /* left of what it does; its wings */
    int round;                   /* where on its round it is making for */
    int turns;                   /* swoops until it lands */
    int hit_ms, heal_ms, breath_ms, rest_ms, sore;
    int heals;                   /* the crystal that heals it now, -1 */
    int trail_ms, trail_yaw[DRAGON_TRAIL];
    fix trail_y[DRAGON_TRAIL];
    int at;                      /* what of it you aim at: 0 nothing, 1 body, 2 head, 3 + a crystal */
    Blow blow;                   /* what it did to you in the last step */
} Dragon;

void dragon_reset(Dragon *d);
/* You have come to the World's End: it is on its round. */
void dragon_arrive(struct Game *g);
void dragon_update(struct Game *g, int dt_ms);
/* Is it, or a crystal, what you aim at? Then nothing else is. */
void dragon_aim(struct Game *g);
/* Strike it: 1 if you did (or wait to again). */
int dragon_struck(struct Game *g, const Input *in);
/* Your arrows, before they move on by dt_ms: those that meet it are used up. */
void dragon_arrows(struct Game *g, int dt_ms);
/* A keg burst there. */
void dragon_blast(struct Game *g, fix x, fix y, fix z);
int dragon_boxes(const struct Game *g, const Camera *eye, RBox *out, int max);
/* Is it here to be fought? */
int dragon_here(const struct Game *g);

/* ---- bosses put together box by box (blight.c too) ---- */
typedef struct {
    RBox *out;
    int n, max, tint, tr, tg, tb;
} Build;
/* Part q hung at j, turned by yaw and leaning by tilt about it; mirrored: to its other side. */
RBox *boss_hang(Build *o, const PicPart *q, const fix j[3], int yaw, int tilt, int mirrored);

/* ---- the ending (ending.c) ---- */
void ending_update(struct Game *g, const Input *in, int dt_ms);
void ending_draw(const struct Game *g, uint16_t *fb);
