/* The map and the compass (2.4). The map shows the surface from above, drawn from the seed as the
 * far land is, but only where you have been: which 16 x 16 pieces those are is kept and saved.
 * It marks where the world started, your bed and the villages you have found; a treasure map
 * (hunt.h) opens the same screen round the place it leads to. The compass points to the start. */
#pragma once
#include <stdint.h>

struct Game;
struct Input;

#define MAP_CELL_LOG 4                    /* a piece you have seen or not: 16 x 16 */
#define MAP_TILE_LOG 9                    /* they are kept by the 32 x 32: 512 x 512 blocks */
#define MAP_TILE_CELLS (1 << (MAP_TILE_LOG - MAP_CELL_LOG))
#define MAP_TILES_MOST 256                /* (33 KB in the save) */
#define MAP_SIGHT 64                      /* so far round you is seen, in blocks */

typedef struct {
    int16_t tx, tz;                       /* x >> MAP_TILE_LOG */
    uint32_t row[MAP_TILE_CELLS];         /* row[cz], bit cx */
} MapTile;

typedef struct {
    MapTile *t;                           /* the caller starts it as all 0 */
    int n, cap;
    int last_cx, last_cz, any;            /* the piece you were in when map_walked last looked */
    unsigned seen;                        /* grows with every piece seen for the first time */
} Explored;

void explored_free(Explored *e);
int explored_at(const Explored *e, int x, int z);       /* has block column (x, z) been seen? */
int explored_see(Explored *e, int x, int z);            /* now it has: 1 it is new, 0 not, -1 no room */

/* Every frame, on the surface: what is round you has been seen (little work: only in a new piece). */
void map_walked(struct Game *g);

enum { MAP_SHUT, MAP_LAND, MAP_TREASURE, MAP_TEMPLE, MAP_MANSION, MAP_BEACON };              /* g->map_open */
/* Enter pressed with that in hand: 1 if it is a map or a compass and was used. */
int map_use(struct Game *g, int item);
/* Open it as MAP_LAND or MAP_TREASURE, its middle at (x, z). */
void map_open(struct Game *g, int which, int x, int z);
/* The keys while the map is open (in->back, in->bag and in->ok shut it). */
void map_keys(struct Game *g, const struct Input *in);
/* The whole screen, and all it shows as a number (the same: the same picture, not drawn again). */
int map_draw(struct Game *g, uint16_t *fb);             /* 1 once all its land is drawn */
uint32_t map_key(const struct Game *g);
/* Over the view: the compass, if you hold one. And what it shows, as a number. */
void map_hud(const struct Game *g, uint16_t *fb);
uint32_t map_hud_key(const struct Game *g);
