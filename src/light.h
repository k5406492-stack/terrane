/* Light on the land: where the sun's light doesn't reach (render.c darkens those faces).
 *
 * shade[column] is how high the shade reaches there, in quarter blocks: whatever stands
 * towards the sun, less what the sun's rays have come down on the way, or the column's own
 * top (under a crown or a roof). A face is in the shade when the open cell before it is
 * below that. The sun goes from east to west over the x axis, so each line of columns along
 * x is one walk away from the sun: cheap enough to make anew a strip a frame. */
#ifndef TERRANE_LIGHT_H
#define TERRANE_LIGHT_H

#include "world.h"

#define SUN_STEPS 32                    /* the shadows' steps from sunrise to sunset */

typedef struct Light {
    uint8_t shade[WORLD_XZ * WORLD_XZ]; /* at SHADE_AT(COL_IDX) */
    int32_t cx[SLOTS][SLOTS], cz[SLOTS][SLOTS];  /* the chunks it was made with */
    uint32_t chunks_made;
    int pcx, pcz;                       /* the window's middle */
    int step;                           /* the sun's step it is made for; -1 none yet */
    uint16_t strips;                    /* strips of 16 lines still to be made (a bit each) */
    int off;                            /* no shadows (tests) */
    unsigned changed;                   /* counts up when a round of changes is done */
} Light;

void light_reset(Light *l);
/* Bring the shade up to date with the world round block column (x, z) and the sun at angle
 * sun (daytime.h's): what the player changed at once, the rest at most `strips` strips of 16
 * lines (about 0.2 ms each). */
void light_update(Light *l, World *w, int x, int z, int sun, int strips);
/* How dark shade is with the sun there, 0 (none: low, or down) to 12 32nds. */
int light_shade(int sun);

/* Where column c's (COL_IDX) shade is: eight columns along z by four along x share a line of the
 * calculator's cache (32 along z did: a step along x was always another line). */
static inline uint32_t shade_at(uint32_t c)
{
    const uint32_t d = (c ^ c >> (WORLD_XZ_LOG - 3)) & 0x18;
    return c ^ d ^ d << (WORLD_XZ_LOG - 3);
}

/* Is the open cell at world index i (WIDX) in the shade? */
static inline int light_shaded(const uint8_t *shade, uint32_t i)
{
    return (int)((i & (WORLD_H - 1)) * 4 + 2) < shade[shade_at(i >> WORLD_H_LOG)];
}

#endif
