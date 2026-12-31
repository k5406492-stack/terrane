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

/* A file with creatures in it too begins "TERRANE PICS 2\n", and after the pictures come (all of
 * it low byte first): how many faces, creatures, boxes and bytes of dots (4 each); the faces
 * (FACE_BYTES: w, h, log2 of the width and height kept, colours, see-through?, their mean (2),
 * where in the dots they are (4): first the colours, 2 bytes each, then a byte a dot); the
 * creatures (MODEL_BYTES: name (32), boxes, hip, shoulder, neck, first box (4)); the boxes
 * (PART_BYTES, as PicPart) and the dots. A creature's name is the game's own for it, with
 * "/1" and on for another look (animals.c, foes.c); see-through faces have colour 0 for it. */
#define FACE_BYTES 12
#define MODEL_BYTES 40
#define PART_BYTES 28
#define PIC_COLOURS 32
#define PIC_BOXES 15             /* boxes in one creature at most */
#define PIC_LOOKS 80             /* how many looks a creature may have */
typedef struct {
    uint8_t w, h, su, sv, n, holes;
    uint16_t mean;
    const uint16_t *pal;
    const uint8_t *px;
} PicFace;
typedef struct PicPart {
    int16_t x, y, z, hx, hy, hz; /* middle and half sizes, in 1/256 block */
    int16_t tilt;                /* how it leans when at rest */
    uint8_t part;                /* what it moves with: animals.c's, foes.c's P_* */
    uint8_t flags;               /* 1 glows, 2 has holes: seen into */
    uint16_t face[6];            /* -x +x -y +y -z +z; PIC_NONE: nothing there */
} PicPart;
#define PIC_NONE 0xFFFF
typedef struct { const PicPart *p; uint8_t n, hip, shoulder; int8_t neck; } PicModel;
extern const PicFace *pic_faces;          /* the game's own, then the pack's */
/* A creature's shape and skin: the pack's if it has it, else the game's own (creatures.h). A look
 * there is none of is look 0. */
const PicModel *pic_animal(int kind, int look), *pic_foe(int kind, int look);
const PicModel *pic_animal_only(int kind, int look);     /* that look, or 0 (not look 0 in its place) */
/* (the game's own, if the pack's has fewer boxes than that) */
const PicModel *pic_foe_of(int kind, int look, int boxes);
/* Forget the pack's (for tests). */
void textures_drop_models(void);

/* Put the pictures of the file in place of ours; before the first picture is drawn. Returns how
 * many were taken, or -1 if the file isn't whole (then nothing is changed). Names it doesn't
 * know are passed over. */
int textures_load(const uint8_t *buf, long len);

#endif
