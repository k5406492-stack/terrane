/* A saved world: the seed, the player, the bag, and every block the player changed (the
 * rest of the world is made again from the seed, so that is all there is to keep). A
 * check number over the whole file means a damaged or foreign file is refused, never
 * half-read.
 *
 * Version 4 (written now):
 *   0   "STRATA WORLD 4\n" and a 0 byte
 *   16  length of the whole file          (all numbers 4 bytes, lowest byte first,
 *   20  check: FNV-1a of bytes 24 to the end         unless said otherwise)
 *   24  seed
 *   28  player x, y, z (16.16 blocks), yaw, pitch (4096 steps a turn)
 *   48  mode (1 byte: 0 survival, 1 creative), picked slot, health (0-20), 1 if no hostile
 *       creatures come (0 in every save from before 2026-12-23)
 *   52  spawn x, y, z (16.16)
 *   64  the bag: 24 slots of item, count (1 byte each); slots 0-7 are the hotbar
 *   112 the time of day, ms (0, the morning, in saves before part E)
 *   116 realm (1 byte: 0 the surface, 1 the Hollow; part F), the surface rift ring to go
 *       back to: y + 1 (1 byte, 0: none), x and z (2 bytes each, signed); 2 zero bytes
 *   124 number of chunks
 *   128 per chunk: cx, cz, changes n (2 bytes; the top bit set: the chunk is in the
 *       Hollow), then n times: where (2 bytes, (x & 15) << 10 | (z & 15) << 6 | y) and
 *       the block (1 byte)
 *
 *   (byte 122 of the head: which land the world has, LAND_* in worldgen.h: 0, the first, in
 *       every save from before 2026-12-22)
 *
 *   then the number of chests kept (4 bytes), and per chest: x, z (4 bytes each), y, realm,
 *       filled slots n (1 byte each), a 0 byte, then n times: slot, item, count (1 byte each)
 *   then the number of areas without villages (4 bytes), and per area: x, z (2 bytes each,
 *       signed; an area is 64 x 64 blocks): where you had built before there were villages
 *
 * (Every version starts with STRATA, the game's first name, so that all of them stay readable.)
 * Version 3 (chests and villages) is still read: the same, but the things that aren't blocks
 * had numbers from 64, not from ITEM_FIRST (more kinds of block came).
 * Version 2 (part D) is still read: as version 3, without the chests and the areas ("STRATA
 * WORLD 2\n"). Wherever its player had been at work, no village is put.
 *
 * Version 1 (part C) is still read, as a creative world: "STRATA WORLD 1\n", the same up
 * to 48, then 8 hotbar blocks, the picked slot, 3 zero bytes, the number of chunks at 60
 * and the chunks from 64.
 *
 * Platform-free: the caller reads and writes the file (savefile.h). */
#pragma once
#include <stdint.h>
#include "game.h"

#define SAVE_NAME "terrane_world.tns"
#define SAVE_HEAD 128

/* How many bytes save_write needs for this game. */
long save_size(const Game *g);
/* Write the save into buf (save_size bytes); returns its length. */
long save_write(const Game *g, uint8_t *buf);

/* What a save holds besides the changed blocks. */
typedef struct {
    int version;
    uint32_t seed;
    fix x, y, z;
    int yaw, pitch;
    int mode, slot, health, peaceful;
    fix spawn_x, spawn_y, spawn_z;
    uint32_t day_ms;          /* version 2 byte 112 (0, morning, in older ones) */
    int realm;                /* byte 116 */
    int has_ring, ring_x, ring_y, ring_z;
    Slot inv[BAG_SLOTS];
    long chunks, changes;
    int land;                 /* LAND_*: which land the world has */
    long chests, areas;       /* version 3 */
} SaveInfo;

/* Check a whole save: 0 and fills info if it is right in every part, -1 if not. */
int save_check(const uint8_t *buf, long len, SaveInfo *info);
/* Put a checked save's changed blocks into w (world_remember). -1 if memory ran out. */
int save_put_changes(World *w, const uint8_t *buf, long len);
/* The same for its chests, into c, and its areas without villages (worldgen_keep_land). */
int save_put_chests(Chests *c, const uint8_t *buf, long len);
