/* Villages: at most one in each 256 x 256 blocks, taking one whole area of 64 x 64 where the
 * land is dry and gentle enough. Everything about one follows from the seed and where it is:
 * its level ground, the two dirt streets that cross at a square with a well, and twelve plots
 * along them: homes, a library, a tower, a store, a forge, wheat fields and yards, built of
 * what the region has.
 * worldgen.c asks for the shape of the land and the blocks; far.c's land shows the roofs.
 * Our own design, houses and names. Platform-free. */
#pragma once
#include <stdint.h>
#include "world.h"

#define VILLAGE_LOG 6                     /* an area: 64 x 64 */
#define VILLAGE_CELL 2                    /* a village's share: 4 x 4 areas */
#define VILLAGE_PLOTS 12
#define VILLAGE_FROM 8                    /* level from here .. */
#define VILLAGE_TO 55                     /* .. to here; the land's own at the edges */

enum { PLOT_HOME, PLOT_LIBRARY, PLOT_TOWER, PLOT_STORE, PLOT_FORGE, PLOT_FIELD, PLOT_YARD,
       PLOT_MAPS, PLOT_FLETCHER, PLOT_MASON, PLOT_KINDS };          /* (from 3.0 on: a cartographer's, a fletcher's and a mason's) */

typedef struct {
    int x0, z0;                           /* the area's first column */
    int y;                                /* the ground: feet stand at y + 1 */
    int region, style, turn;
    uint32_t h;                           /* for the choices left */
    uint8_t kind[VILLAGE_PLOTS];
} Village;

/* The village that takes area (ax, az), or 0. */
const Village *village_in_area(uint32_t seed, int ax, int az);
/* The village (x, z) is in, or 0. */
static inline const Village *village_at(uint32_t seed, int x, int z)
{
    return village_in_area(seed, x >> VILLAGE_LOG, z >> VILLAGE_LOG);
}
/* The nearest one to (x, z) among those of the shares round it but `not` (may be 0), or 0. */
const Village *village_near(uint32_t seed, int x, int z, const Village *not);

/* The ground's height at (x, z) in v's area, where the land by itself has it at h. */
int village_ground(const Village *v, int x, int z, int h);
/* Is (x, z) (in v's area) where its streets and plots are: no trees there. */
int village_clear(const Village *v, int x, int z);
/* Put what of v is in the chunk at (x0, z0) into blocks; h: the chunk's ground heights. */
void village_build(const Village *v, uint8_t *blocks, int x0, int z0, uint8_t h[CHUNK][CHUNK]);
/* From far off, at (x, z): the ground's block changed if there is a path or a floor (else
 * left), and how high something stands on it, its block in *top (0: nothing stands there). */
int village_far(const Village *v, int x, int z, int *ground, int *top);
/* What kind of plot (x, z) is on, -1 none. */
int village_plot(const Village *v, int x, int z);
/* ... and which of them it is: 0 .. VILLAGE_PLOTS - 1, or -1. */
int village_plot_no(const Village *v, int x, int z);
/* The column outside plot i's door, if it is one with a door (all but fields and yards). */
int village_door(const Village *v, int i, int *x, int *z);
/* Where folk go: spot i's column, and the column to look at from there. */
#define VILLAGE_SPOTS (VILLAGE_PLOTS + 8)
void village_spot(const Village *v, int i, int *x, int *z, int *look_x, int *look_z);
/* On the way on foot from (x, z) to (gx, gz): the next column to make straight for. */
void village_walk(const Village *v, int x, int z, int gx, int gz, int *nx, int *nz);
/* A column inside plot i if folk live there, straight in from its door, and what work the one who lives there does (JOB_*). */
int village_indoors(const Village *v, int i, int *x, int *z);
int village_job(const Village *v, int i);
/* The middle of the square: the well. */
void village_middle(const Village *v, int *x, int *z);
/* What it is built like, 0 .. 7: folk dress to match. */
int village_style(const Village *v);
/* Its name, in capitals. */
const char *village_name(const Village *v);

/* Something about where villages may be has changed (worldgen_keep_land): look again. */
extern unsigned village_age;
