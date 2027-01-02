/* Particles (3.0): smoke, embers, ash, spores, petals, leaves, bubbles, dust, hearts, swirls and splashes. Dots
 * and little squares put on the finished picture, each looked at along its own line from the eye, so
 * that none shows through a wall. They are only for the eye: nothing in the game asks about them, they
 * have dice of their own, and they are not saved.
 *
 * Where they come from is looked for a little a frame: shaped blocks (torches, portals) a chunk at a time,
 * whole ones (lava, leaves, furnaces) by looking at a few cells picked at random near you. */
#pragma once
#include <stdint.h>
#include "render.h"
#include "world.h"
#include "lamps.h"

#define MOTES_MAX 96
#define MOTES_ROOM 184                 /* ... and a firework or two besides */
#define MOTES_FEW 32
#define MOTE_PLACES 40                 /* torches and the like known near you */
#define MOTES_FAR 20                   /* blocks: none is drawn farther off */
#define STARS_FAR 72                   /* ... but a firework's stars */
#define MOTES_BEAT 83                  /* ms: how often they move over a still picture */

enum { M_NONE, M_SMOKE, M_EMBER, M_ASH, M_SPORE, M_PETAL, M_LEAF, M_BUBBLE, M_DUST, M_SPARK, M_HEART, M_CRIT, M_SWIRL, M_SPLASH,
       M_POP, M_DRIP, M_RUNE, M_PORTAL, M_CLOUD, M_STAR, MOTE_KINDS };

typedef struct {
    fix x, y, z;
    int16_t vx, vy, vz;                /* in 256ths of a block a second */
    uint16_t colour, ms;               /* left to live */
    uint8_t kind, seen;                /* seen: MOTE_LOOKED, MOTE_CLEAR and how light it is there (0 .. 15) */
} Mote;

typedef struct {
    Mote m[MOTES_ROOM];
    int n, most;                       /* alive: the first n */
    uint32_t rng, frame;
    int ms, realm, region, rcx, rcz;   /* the biome of the chunk you are in */
    struct { int32_t x, z; int16_t y; Block b; } place[2][MOTE_PLACES];
    int places[2], use, slot;          /* the list in use, and the one being made: slot of its nine chunks next */
    int shown_beat, shown;             /* motes_key */
} Motes;

typedef struct {                       /* what they need to know each step */
    const World *w;
    const Lamps *lamps;                /* 0: none */
    fix x, y, z;                       /* your feet */
    int yaw;                           /* where you look: most come there */
    int under;                         /* your eyes are under water */
    int raining;                       /* rain (not snow) falls on you, 0 .. 256 */
    int storm;                         /* leaves fly: the wind, 0 .. 256 */
} MotesAt;

extern int motes_level;                /* 2 all, 1 few, 0 none (Options) */

void motes_reset(Motes *z);
void motes_update(Motes *z, const MotesAt *at, int dt_ms);
/* n of a kind round (x, y, z), anywhere within `out`, going off up to `fast` 256ths of a block a second; colour 0: the kind's own. */
void motes_add(Motes *z, int kind, fix x, fix y, fix zz, fix out, int fast, int colour, int n);
/* A firework bursts at (x, y, z): a ball of n stars of two colours, going off at `fast` 256ths of a block a second. They take
 * the place of others where there is no room. */
void motes_burst(Motes *z, fix x, fix y, fix zz, int fast, int colour, int other, int n);
/* n of a block's colours off its top at (x, y, z) */
void motes_dust(Motes *z, int block, fix x, fix y, fix zz, int fast, int n);
/* It changes when a still picture should be shown anew for them; 0: none can be on it. */
uint32_t motes_key(Motes *z, const Camera *c);
/* Over the finished picture; light 0 .. 256, the day's. Returns how many. */
int motes_draw(Motes *z, uint16_t *fb, const World *w, const Camera *c, const Lamps *lamps, int light, int under);
