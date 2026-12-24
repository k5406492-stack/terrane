/* Made by art/make_creatures.py: the creatures' shapes and skins. Change them there. */
#ifndef TERRANE_CREATURES_H
#define TERRANE_CREATURES_H
#include "animals.h"
#include "foes.h"
#include "textures.h"

#define OWN_FACE_COUNT 1317
extern const PicFace OWN_FACES[OWN_FACE_COUNT];
extern const PicModel OWN_MODELS[];
/* which model a creature's look is, from 1 (0: as look 0) */
extern const uint8_t OWN_OF_ANIMAL[A_KINDS][PIC_LOOKS], OWN_OF_FOE[F_KINDS][PIC_LOOKS];

#endif
