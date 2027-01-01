/* Beacons (3.1): a light on a pyramid of iron, gold or crystal that reaches the sky, and gives who is near it something
 * you choose. Each is a block (S_BEACON); what was chosen is kept here by its place. Platform-free. */
#pragma once
#include <stdint.h>
#include "player.h"
#include "render.h"
#include "world.h"

struct Game;
#define BEACONS_MOST 32
#define BEACON_STEPS 4
#define BEACON_SIGHT 160                 /* its light is seen from so far */
#define BEACON_LOOKS_MS 4000             /* how often what it stands on is counted again */
enum { MORE_NONE, MORE_REGEN, MORE_STRONG };

typedef struct {
    int32_t x, z;
    uint8_t y, realm;
    uint8_t steps;                       /* of its pyramid, as last counted; 0: it has no light (or no open sky) */
    uint8_t gives;                       /* 1 + FX_*, 0: nothing chosen */
    uint8_t more;                        /* MORE_*: with all four steps */
    uint8_t colour;                      /* of the banner beside it (WOOL_*) */
} Beacon;
typedef struct {
    Beacon b[BEACONS_MOST];
    int n;
    int look_ms, give_ms;
    int at, row, side, gives, more;      /* the screen: which one, the cursor, and what is picked there */
} Beacons;

int beacons_find(const Beacons *b, int realm, int x, int y, int z);          /* its number, -1 none */
void beacon_laid(struct Game *g, int x, int y, int z);
void beacon_lost(struct Game *g, int x, int y, int z);
/* Enter at it: its screen. */
void beacon_open(struct Game *g, int x, int y, int z);
void beacon_keys(struct Game *g, const Input *in);
void beacon_draw(const struct Game *g, uint16_t *fb);
uint32_t beacon_key(const struct Game *g);
/* How many steps of a pyramid are under (x, y, z), 0 to 4. */
int beacon_steps(const World *w, int x, int y, int z);
/* How far it reaches, in blocks. */
static inline int beacon_reach(int steps) { return 10 + 10 * steps; }
void beacons_update(struct Game *g, int dt);
/* Their lights near enough to be seen from there, the nearest first. */
int beacons_shown(const struct Game *g, fix x, fix z, RBeam *out, int most);
/* One from a save: 0 if it isn't possible. */
int beacon_sound(const Beacon *b);
