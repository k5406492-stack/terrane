/* What wakes in the caves (2.5): the monster cages of old rooms and mines, and the murk's horns.
 * Both are blocks of the land, looked for a few columns at a time round you; nothing is saved. */
#ifndef TERRANE_CAVES_H
#define TERRANE_CAVES_H

#include <stdint.h>
#include "world.h"
#include "foes.h"
#include "chips.h"

#define CAGES_MAX 4
#define HORNS_MAX 8
#define SENSORS_MAX 16
#define CAVES_R 15               /* looked at so far round you, */
#define CAVES_UP 6               /* and so far up and down */
#define HORN_HEARS 8
#define SENSOR_HEARS 8
#define HORN_CRIES 3             /* at this many it comes */

enum { CAVES_QUIET, CAVES_CRY, CAVES_WOKEN };

typedef struct { int x, y, z, ms; } Lair;
typedef struct {
    Lair cage[CAGES_MAX], horn[HORNS_MAX], found[CAGES_MAX], found_horn[HORNS_MAX];
    struct { int x, y, z; } sensor[SENSORS_MAX], found_sensor[SENSORS_MAX];
    int cages, horns, sensors, new_cages, new_horns, new_sensors;
    int at;                      /* the column looked at next */
    int cx, cy, cz;              /* round here, this time round */
    uint16_t felt;               /* the sensors that heard you this step, a bit each: the game gives them their spark */
    int cry_ms, cries, calm_ms;  /* until one can cry again; how often they did; since when it is quiet */
} Caves;

void caves_reset(Caves *c);
/* noisy: you walk, dig or build, and don't sneak. A horn near you hears that, and one near a step sensor near you.
 * Returns CAVES_*. */
int caves_update(Caves *c, const World *w, Foes *z, const Prey *you, Chips *chips, int noisy, int dt_ms);
/* What comes out of the cage there: F_* */
int caves_kind(const World *w, int x, int y, int z);

#endif
