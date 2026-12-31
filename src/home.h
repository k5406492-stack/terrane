/* What 3.0 brought to live and work with (S_HOME and on, shapes.h): how you put it up, use it and take it away. */
#pragma once
#include "world.h"

struct Game;
#define BOX_Y 254                        /* a lurker's box that isn't standing anywhere keeps its things at (its number, BOX_Y, 0) of the surface */
#define BOX_MOST 32767
#define BOX_ITEM(i) ((i) >= I_BOX && (i) < I_SENSOR)

/* Has b at (x, y, z) what it needs round it? (Halves look for their other half themselves.) */
int home_stands(const World *w, Block b, int x, int y, int z);
/* What item is put down as at (x, y, z), against the block aimed at (side: the way you look, against: the side of the cell
 * the block is on, up: 1 on a floor, -1 under a ceiling, 0 on a wall): -1 not at all, and why in *note; else it may have put
 * more round it already. */
int home_lay(struct Game *g, int item, int x, int y, int z, int side, int against, int up, const char **note);
/* It stands there now: its entry, and what the item brings along. */
void home_laid(struct Game *g, Block b, int item, int x, int y, int z);
/* It is about to go: what is in it falls out; and what is left of it is dropped by the world. fall: things lie about after. */
void home_lost(struct Game *g, Block b, int x, int y, int z, int fall);
/* Enter at it: 1 if that was for it. */
int home_use(struct Game *g, Block b, int press);
const char *home_hint(const struct Game *g, Block b);
/* Campfires cook, burn who stands on them, and smoke. */
void home_update(struct Game *g, int dt);
/* How likely an item makes the composter fuller, in percent; 0: not at all. */
int item_composts(int item);
