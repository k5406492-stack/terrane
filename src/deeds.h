/* Advancements (3.0): things worth having done, in groups of eight. In survival what you hold and
 * where you are is looked at twice a second; one that is new is shown at the top right for a moment.
 * Kept with the world. Platform-free. */
#pragma once
#include <stdint.h>

struct Game;

enum { DEED_GROUPS = 8, DEED_ROWS = 8, DEEDS = DEED_GROUPS * DEED_ROWS };
enum { DEED_WOOD, DEED_BENCH, DEED_STONE, DEED_OVEN, DEED_IRON, DEED_WORN, DEED_UMBRITE, DEED_CLAD,
       DEED_SLEEP, DEED_BREAD, DEED_FISH, DEED_FRIEND, DEED_TRADE, DEED_MILK, DEED_GOLDEN, DEED_PIE,
       DEED_VILLAGE, DEED_MAP, DEED_BOAT, DEED_CART, DEED_TREASURE, DEED_WIDE, DEED_FAR, DEED_GLIDE,
       DEED_FOE, DEED_SHIELD, DEED_BOW, DEED_RUNE, DEED_BREW, DEED_HARD, DEED_GRIM, DEED_HUNDRED,
       DEED_DEEPS, DEED_EMBER, DEED_BARTER, DEED_ROD, DEED_HOLLOW, DEED_EYE, DEED_END, DEED_DRAGON,
       DEED_HORSE, DEED_LEAP, DEED_STORM, DEED_LIGHTS, DEED_RAID, DEED_CHARM, DEED_EMBERITE, DEED_TRIDENT,
       DEED_CALLED, DEED_BLIGHT, DEED_BEACON, DEED_PYRAMID, DEED_MANSION, DEED_VAULT, DEED_MACE, DEED_POT,
       DEED_HEART, DEED_HONEY, DEED_EGGS, DEED_FROG, DEED_ROCKET, DEED_SPY, DEED_BLUE, DEED_WADER };
_Static_assert(DEED_WADER + 1 == DEEDS, "every deed has its place");

#define DEED_SHOWN_MS 4000

const char *deed_group(int group);
const char *deed_name(int deed);
const char *deed_tells(int deed);               /* what to do for it */
int deed_item(int deed);                        /* its picture: an item */
int deed_done(const struct Game *g, int deed);
int deeds_done(const struct Game *g);           /* how many */
/* You have done it (told once). */
void deed_do(struct Game *g, int deed);
void deeds_update(struct Game *g, int dt_ms);
/* A world from before there were any: what you have already is yours, without a word. */
void deeds_catch_up(struct Game *g);
/* The sign at the top right, and what its picture depends on. */
void deeds_hud(const struct Game *g, uint16_t *fb);
uint32_t deeds_hud_key(const struct Game *g);
