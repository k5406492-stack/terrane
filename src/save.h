/* A saved world: the seed, the player, the bag, and every block the player changed (the
 * rest of the world is made again from the seed, so that is all there is to keep). A
 * check number over the whole file means a damaged or foreign file is refused, never
 * half-read.
 *
 * Version 15 (written now, 3.1) is version 14 with more kinds of block: in a chunk's head its realm has 128 added where a
 * change needs more than ten bits for its block; then each change takes 4 bytes: where (2) and the block (2). More parts:
 *   8   the effects that came after the twelve of version 12 (quick hands, toughness, blight): as those
 * Version 14 (3.0) has more behind everything told below: the signs (version 13), the slots whose runes need
 * more than a byte (13), and then parts, so that more can come: their number (4), and per part: what it is (4), its
 * length (4) and so many bytes. One that is missing is as new; one nobody knows is refused. The parts:
 *   1   the world: its name (16 letters, the rest 0), mornings since it began (4), a number that is highest in the
 *       world played last (4), monsters defeated (4), advancements (8, a bit each: deeds.h), 1 if your things fall when
 *       you die, 3 zero bytes
 * and byte 51 is how hard it is (0 peaceful, 1 easy, 2 normal, 3 hard; before, 1: no hostile creatures).
 *
 * Version 12 (2.8; version 11 is that without its last two parts, what is on your arm and 2.8's things; version 10 is that without the dragon and 2.7's blocks and things; version 9 is that without its last three parts and 2.6's blocks; version 8 has a chunk's realm in its count, below, no third byte of
 * an item's number and all shaped blocks among the first 256; version 7 is that without its last three parts, version 6 also without the
 * ember world and the later items):
 *   0   "STRATA WORLD 12\n" (up to version 9 a digit less, and a 0 byte)
 *   16  length of the whole file          (all numbers 4 bytes, lowest byte first,
 *   20  check: FNV-1a of bytes 0 to 15 (from version 7) and 24 to the end         unless said otherwise)
 *   24  seed
 *   28  player x, y, z (16.16 blocks), yaw, pitch (4096 steps a turn)
 *   48  mode (1 byte: 0 survival, 1 creative), picked slot, health (0-20), 1 if no hostile
 *       creatures come (0 in every save from before 2026-12-23)
 *   52  spawn x, y, z (16.16)
 *   64  the bag: slots 0 to 23 of 36, item, count (1 byte each); slots 0-8 are the hotbar
 *   112 the time of day, ms (0, the morning, in saves before part E)
 *   116 realm (1 byte: 0 the surface, 1 the Netherglow, 2 the ember world, 3 the Deeps, 4 the World's End), the surface rift ring to go
 *       back to: y + 1 (1 byte, 0: none), x and z (2 bytes each, signed); 2 zero bytes
 *   124 number of chunks
 *   128 per chunk: cx, cz, changes n (2 bytes), realm (1 byte; before version 9 none, and in n the top bit set: in the
 *       Netherglow; more than 0x4000: that much more, and it is in the ember world), then n times: where (2 bytes, (x & 15) << 10 | (z & 15) << 6 | y) and
 *       the lower byte of the block (its upper two bits are the top two of where, from version 9)
 *
 *   (byte 122 of the head: which land the world has, LAND_* in worldgen.h: 0, the first, in
 *       every save from before 2026-12-22)
 *
 *   then the number of chests kept (4 bytes), and per chest: x, z (4 bytes each), y, realm,
 *       filled slots n (1 byte each), a 0 byte, then n times: slot, item, count (1 byte each)
 *   then the number of areas without villages (4 bytes), and per area: x, z (2 bytes each,
 *       signed; an area is 64 x 64 blocks): where you had built before there were villages
 *
 *   Versions 5 to 12 have more after that (a slot is 6 bytes: item, count, wear (2), enchantment, the item's upper byte; an
 *   empty one all 0), in this order:
 *       64 bytes: food, of 20; a 0 byte; how well fed (2); tiredness (2); 1 if there is a bed
 *           to wake in, its realm; its x, y, z (4 each); experience (4); weather: 1 if it
 *           rains; (from version 11, else 0) the points the dragon has lost, the crystals that are gone (a bit
 *           each), 1 if it is beaten, 3 if you have seen the ending too; and how long yet, ms (4); 32 zero bytes
 *       the bag's slots 24 to 35: item, count (1 byte each; from version 6)
 *       the wear (2) and enchantment (1) of each of the slots of the bag
 *       (from version 9) the upper byte of the item in each slot of the bag
 *       the 4 slots of what you wear, head to feet, and (from version 12) your shield's
 *       the number of furnaces kept (4), and per furnace: x, z (4 each), y, realm, 0, 0, what
 *           is left of its fuel, of so much, and how far it is, ms (4 each), its 3 slots
 *       the number of animals of yours (4), and per animal: x, y, z (4 each), kind, realm, 1 if
 *           it is shorn, 0, how long it is still a baby, ms (4)
 *       the number of things on the ground (4), and per thing: x, y, z (4 each), its slot,
 *           experience (2), realm, 0
 *       (from version 8) the number of boats (4), and per boat: x, y, z (4 each), which way (2), realm, 0
 *       the number of pieces of map seen (4), and per piece of 512 x 512 blocks: x, z (2 each, signed), then
 *           32 rows of 32 bits (4 each), a bit per 16 x 16 blocks
 *       16 bytes: 1 if a treasure lies buried, its y, 0, 0, its x, z (4 each), how many were found (4)
 *       (from version 10) the number of blocks that fall (4), and per block: x, y, z, its speed along them, until a keg
 *           bursts, ms (4 each), the block (2), 0, 0; the number of those about to (4), each x, z, y (4 each);
 *           the number of carts (4), and per cart: x, y, z, speed along x and z (4 each), which way (2), realm, 0
 *       (from version 12) the 12 effects of potions (FX_* in brew.h): how long yet, ms, how strong (4 each); the number
 *           of brewing stands (4), and per stand: x, z (4 each), y, realm, brews left in its powder, 0, what is left of
 *           this brew, ms (4), its 5 slots
 *   and in its chests a filled slot has 6 bytes: slot (its top 3 bits: the item's upper byte), item, count, wear (2), enchantment.
 * Version 5 (between releases) is still read: its bag had 24 slots, the first 8 of them the hotbar, its chests
 * three rows of 8, and its day 600000 ms (they are moved to where they lie now, the day doubled).
 * Version 4 (before 2.0) is still read: without all that. Doors in it filled their whole cell;
 * they are stood along their wall as the land is made (world_apply_edits).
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
#define EFFECTS_12 12              /* as many effects are in the table of version 12; later ones have a part of their own */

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
    int mode, slot, health, difficulty;
    fix spawn_x, spawn_y, spawn_z;
    uint32_t day_ms;          /* version 2 byte 112 (0, morning, in older ones) */
    int realm;                /* byte 116 */
    int has_ring, ring_x, ring_y, ring_z;
    Slot inv[BAG_SLOTS];
    long chunks, changes;
    int land;                 /* LAND_*: which land the world has */
    long chests, areas;       /* version 3 */
    /* version 5 (as new in older ones) */
    int food, sated, tired;
    int has_bed, bed_realm, bed_x, bed_y, bed_z;
    int xp, raining, weather_ms;
    Slot worn[WORN_SLOTS];
    long furnaces, kept, drops;
    long boats, seen;         /* version 8 */
    long falls, carts;        /* version 10 */
    long stands;              /* version 12 */
    long signs, runes;        /* version 13 */
    /* version 14 (older ones: no name, keeping your things, the first day) */
    char name[WORLD_NAME + 1];
    int drops_all;
    uint32_t days, played, slain, deeds[2];
    int dragon, broken, beaten;     /* version 11: its health, the crystals gone, 1 beaten + 2 the ending seen */
} SaveInfo;

/* The same save with another name in it: a new buffer (free it) and its length; 0 if it is too old to hold
 * one (before version 13), -1 no memory. */
long save_named(const uint8_t *buf, long len, const char *name, uint8_t **out);
/* Check a whole save: 0 and fills info if it is right in every part, -1 if not. */
int save_check(const uint8_t *buf, long len, SaveInfo *info);
/* Put a checked save's changed blocks into w (world_remember). -1 if memory ran out. */
int save_put_changes(World *w, const uint8_t *buf, long len);
/* The same for its chests, into c, and its areas without villages (worldgen_keep_land). */
int save_put_chests(Chests *c, const uint8_t *buf, long len);
/* And its furnaces, your animals and what lies on the ground (version 5), into g. */
int save_put_rest(Game *g, const uint8_t *buf, long len);
/* And its boats, what is seen of the map and the treasure (version 8), what falls and the carts (10), the potions and stands (12). */
int save_put_late(Game *g, const uint8_t *buf, long len);
