/* Texture packs (2.0): a file beside the program, terrane_textures.tns, with other pictures for
 * the blocks, the shaped things (sprites) and the items, found by their names. Read once, when
 * the program starts; take the file away and the game's own pictures are back. It is made on the
 * PC by tools/make_textures.py from a pack you have. Platform-free. */
#ifndef TERRANE_TEXTURES_H
#define TERRANE_TEXTURES_H

#include <stdint.h>

/* The file: "TERRANE PICS 1\n" and a 0 byte, how many pictures (4 bytes, low first), a check
 * number over the rest (4), and for each picture PIC_BYTES: its kind, its name (31, filled up
 * with 0), and 16 x 16 dots of 2 bytes (RGB565, low first; 0xF81F is see-through). */
#define PICS_HEAD 24
#define PIC_BYTES (32 + 512)
enum { PIC_BLOCK, PIC_SPRITE, PIC_ITEM };

/* Put the pictures of the file in place of ours; before the first picture is drawn. Returns how
 * many were taken, or -1 if the file isn't whole (then nothing is changed). Names it doesn't
 * know are passed over. */
int textures_load(const uint8_t *buf, long len);

#endif
