/* The light of torches, lanterns, lava and the like: how bright each open cell near you is
 * lit, 0 to 15, one less for each block it goes. A few chunks round the player are kept;
 * render.c blends lit faces towards their colours by lamplight, at night and in caves. */
#ifndef TERRANE_LAMPS_H
#define TERRANE_LAMPS_H

#include "world.h"

#define LAMP_ROUND 3                    /* chunks lit each way round the player's */
#define LAMP_SLOTS 8                    /* the room for them, as the world's window */
#define LAMP_BUDGET 1000                /* cells of light a frame */
#define LAMP_QUEUE 8192

typedef struct Lamps {
    uint8_t *cell;                      /* LAMP_CELLS at LAMP_AT; 0: no memory for it */
    uint8_t any[LAMP_SLOTS * LAMP_SLOTS];        /* a slot with any light in it: LAMP_SLOT */
    int32_t cx[LAMP_SLOTS][LAMP_SLOTS], cz[LAMP_SLOTS][LAMP_SLOTS];  /* the chunks lit, NO_CHUNK none */
    uint32_t queue[LAMP_QUEUE];         /* cells whose light has still to go on */
    uint32_t head, tail;
    uint32_t chunks_made;
    int pcx, pcz, ready;                /* all lit round chunk (pcx, pcz) */
    int waiting;                        /* something changed since `changed` counted */
    unsigned changed;                   /* counts up when a change of light is all there */
} Lamps;

#define LAMP_CELLS (LAMP_SLOTS * CHUNK * LAMP_SLOTS * CHUNK * WORLD_H)
/* where the light of world index i is (x and z without their top bit), and that's slot */
#define LAMP_AT(i) (((i) & 0x1FFFu) | ((i) >> 1 & 0xFE000u))
#define LAMP_SLOT(at) ((at) >> 17 << 3 | ((at) >> 10 & 7))
_Static_assert(WORLD_H_LOG == 6 && WORLD_XZ_LOG == 8 && CHUNK_LOG == 4, "LAMP_AT");

/* No light anywhere; it takes the memory the first time (l->cell 0 or its own). */
void lamps_reset(Lamps *l);
void lamps_free(Lamps *l);
/* Bring it up to date round block column (x, z): what world_set changed at once, then at
 * most `cells` cells of new light, and one new chunk. Returns 0 when nothing is left. */
int lamps_update(Lamps *l, World *w, int x, int z, int cells);
/* The light in cell (x, y, z), 0 where none is kept. */
int lamps_at(const Lamps *l, const World *w, int x, int y, int z);
/* How bright a block shines, 0 to 15, and whose light it is. A cell keeps both: level | whose << 4. */
enum { LAMP_WARM, LAMP_ORANGE, LAMP_VIOLET, LAMP_GREEN };
int lamp_whose(Block b);
int lamp_of(Block b);

#endif
