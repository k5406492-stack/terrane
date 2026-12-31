/* Raids (3.0). Bands of raiders go about the land, four at a time, and some keep an outpost; one of each
 * band is its captain, with a banner. Strike a captain down and you bring trouble along: the next village
 * you enter is attacked, in three waves (easy), five or seven (hard). Its folk run home and stay in, the
 * guard fights, and a bar on top shows how much of the wave is left. Raiders who find a house go in after
 * a while, and nobody lives there then; when the last of the folk are gone, or you run away, the raid is lost
 * and the village stands empty for three days. Won, they trade with you for less, and throw you gifts.
 * Our own rules for an old idea. Saved with the world. Platform-free. */
#pragma once
#include <stdint.h>
#include "foes.h"
#include "village.h"

struct Game;

enum { RAID_NONE, RAID_WAIT, RAID_ON, RAID_WON, RAID_LOST };     /* WAIT: until the next wave comes */
enum { RAID_BOWS, RAID_AXES, RAID_SPELLS, RAID_RAMS, RAID_ARMS };
#define RAID_MOST 8                      /* raiders at a time */
#define RAID_BARE 4                      /* villages with empty houses that are remembered */
#define RAID_BYTES (44 + 16 * RAID_BARE)

typedef struct {
    int32_t vx, vz;                      /* the area of a village */
    uint32_t plots;                      /* a bit for each plot nobody lives on */
    int32_t ms;                          /* until they come back; 0: this place is free */
} Bare;

typedef struct {
    int32_t omen_ms;                     /* a captain fell by your hand: so long the next village pays for it */
    int32_t hero_ms;                     /* ... they are grateful */
    int32_t patrol_ms, post_ms;          /* until a band comes by; until the outpost has its people again */
    int32_t wait_ms, away_ms;            /* until the wave comes (or the end's bar goes); how long you have been gone */
    int32_t whole;                       /* the wave's health when it came */
    int32_t vx, vz;                      /* the village's area */
    uint8_t on, wave, waves;
    uint8_t left[RAID_ARMS];             /* of the wave, those here too */
    Bare bare[RAID_BARE];
    /* not saved: */
    uint8_t mine[FOES_MAX];              /* 1 + RAID_*: that foe is of the wave */
    int goal_ms, door_ms[FOES_MAX], still_ms[FOES_MAX], bite_ms, gift_ms, show_ms, look_ms, alarm_ms;
    fix gx, gz;                          /* where the wave comes in */
    fix sx[FOES_MAX], sz[FOES_MAX];      /* where each was last seen to get on */
    fix fx, fy, fz;                      /* where the last of it fell */
} Raid;

void raid_reset(Raid *r);
void raid_update(struct Game *g, int dt_ms);
/* Is one on (or just over)? Then its name for the bar, and how full that is, 0 .. 256. */
int raid_bar(const struct Game *g, const char **says, int *full);
/* What of a price you pay, with a village thankful to you: want for want things. */
int raid_price(const struct Game *g, int want);
/* The village's bell is rung: everybody indoors, and it tells where the raiders are. */
void raid_bell(struct Game *g);
/* What is wrong with the 44 + .. bytes of a save? 0 nothing. */
void raid_write(const Raid *r, uint8_t *to);
int raid_read(Raid *r, const uint8_t *from);
