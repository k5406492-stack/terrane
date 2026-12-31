/* What hangs, stands and cooks in the world with something of its own (3.0): item frames, paintings, banners, armour
 * stands and campfires. The block is a shape like any other (S_HANG and on); what is in it is kept here by its place, as
 * a chest's things are. One the land came with has no entry until you change it. Platform-free. */
#pragma once
#include <stdint.h>
#include "items.h"

#define FIXTURE_SLOTS 4
#define FIXTURES_MOST 1024
#define FIRE_COOKS_MS 30000
#define FIXTURE_ROWS 64

typedef struct {
    int32_t x, z;
    uint8_t y, realm;
    uint16_t look;               /* a frame: its quarter turns; a painting: its piece; a banner: colour | pattern << 3 | its colour << 6 */
    Slot s[FIXTURE_SLOTS];       /* a frame: the thing in it (0); an armour stand: head to feet; a campfire: what cooks */
    uint16_t ms[FIXTURE_SLOTS];  /* a campfire: so long already */
    int16_t next;
    uint8_t fire;                /* perhaps a campfire with something over it */
} Fixture;

typedef struct Fixtures {
    Fixture *all;
    int n, cap;
    int16_t row[FIXTURE_ROWS];   /* 1 + the first of those whose place comes to that number */
} Fixtures;

int fixtures_find(const Fixtures *f, int realm, int x, int y, int z);     /* its number, -1 none */
int fixtures_add(Fixtures *f, int realm, int x, int y, int z);            /* a blank one: -1 no memory, or too many */
void fixtures_drop(Fixtures *f, int i);                                   /* the last takes its number */
void fixtures_free(Fixtures *f);
/* What world_joins says of fixture b there (shapes.h tells how it is packed). A stand's or a banner's upper half: its lower one's. */
int fixture_look(const Fixtures *f, int realm, int x, int y, int z, Block b);
/* 1 + what armour of that sort looks like on a stand (SPR_CLAD_0 and on), 0: no armour. */
int item_clad(int item);
