/* What 3.2 brought to the wild: the gnarls of the pale woods and their
 * hearts, nests and hives of bees, shellbacks' eggs, what grows in the Ember's new lands. home.c hands these blocks on
 * to here. Platform-free.
 *
 * Hearts and nests are not the land's own: wilds_update() puts them, like a change of the player's, into some of the
 * trees near them (which, the seed says), so that old worlds have them too. Where anything was changed by hand none
 * comes, and one that was taken does not come back. */
#pragma once
#include "world.h"
#include "items.h"
#include "render.h"

struct Game;

#define GNARLS 2                         /* that many are about at once */
#define HEART_NEAR 30                    /* blocks: a heart wakes with you this near ... */
#define BEES_NEAR 26                     /* bees come out of nests this near */
#define HEART_LEASH 32                   /* ... and its gnarl goes no farther from it */

typedef struct {
    int ms, seek_ms, seek;               /* until the next look round; which cell is looked through for a tree */
    uint32_t rng;
    struct { int x, y, z; int8_t foe; uint8_t on; } tie[GNARLS];       /* a waking heart and whose it is */
    uint8_t out;                         /* bees about, by the last look */
    int resin_ms;                        /* until a blow gets resin out of a heart again */
} Wilds;

void wilds_update(struct Game *g, int dt_ms);

/* (as home_stands, home_lay, home_lost, home_use and home_hint) */
int wilds_stands(const World *w, Block b, int x, int y, int z);
int wilds_lay(struct Game *g, int item, int side, int against, int up, const char **note);
void wilds_lost(struct Game *g, Block b, int x, int y, int z, int fall);
int wilds_use(struct Game *g, Block b, int press);
const char *wilds_hint(const struct Game *g, Block b);

/* Is monster i a gnarl whose heart still beats? Then no blow hurts it; with `struck` the heart feels it. */
int wilds_tied(struct Game *g, int i, int struck);
/* Is there a tree at (x, z) that the seed gives a heart or a nest? Its cell among the block's. (for tests) */
int wilds_picks(uint32_t seed, int cell_x, int cell_z, int one_in);
/* A heart at (x, y, z) beats: pale wood over and under it. */
int wilds_beats(const World *w, int x, int y, int z);
