/* The item icons (art/make_icons.py): 16 x 16 RGB565, ICON_KEY where they're see-through. */
#pragma once
#include <stdint.h>
#include "items.h"

#define ICON_KEY 0xF81F
#define ICON_PICTURES (ICON_COUNT + 1)  /* the things, then the door */
extern const uint16_t ICON_PIXELS[ICON_PICTURES][256];

/* The flat picture an item is shown by, in a slot and in the hand; 0: a cube (or nothing). */
static inline const uint16_t *item_icon(int item)
{
    return item == B_DOOR ? ICON_PIXELS[ICON_COUNT]
         : item >= ITEM_FIRST && item < I_END ? ICON_PIXELS[item - ITEM_FIRST] : 0;
}
