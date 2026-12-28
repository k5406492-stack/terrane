/* The item icons (art/make_icons.py): 16 x 16 RGB565, ICON_KEY where they're see-through. */
#pragma once
#include <stdint.h>
#include "items.h"
#include "sprites.h"

#define ICON_KEY 0xF81F
#define ICON_PICTURES (ICON_COUNT + 1)  /* the things, then the door */
extern uint16_t ICON_PIXELS[ICON_PICTURES][256];

/* The flat picture an item is shown by, in a slot and in the hand; 0: a cube (or nothing). */
static inline const uint16_t *item_icon(int item)
{
    switch (item) {                     /* plants and lanterns: as they stand */
    case B_REEDS: return SPRITE_PIXELS[SPR_REEDS];
    case B_BERRY_BUSH: return SPRITE_PIXELS[SPR_BERRY_BUSH];
    case B_WHEAT: return SPRITE_PIXELS[SPR_WHEAT_RIPE];
    case B_LANTERN: return SPRITE_PIXELS[SPR_LANTERN_ITEM];
    case B_BELL: return SPRITE_PIXELS[SPR_BELL_ITEM];
    case I_BLUE_FLOWER: return SPRITE_PIXELS[SPR_FLOWER_BLUE];
    case I_WHITE_FLOWER: return SPRITE_PIXELS[SPR_FLOWER_WHITE];
    case I_PANE: return SPRITE_PIXELS[SPR_GLASS];
    default: break;
    }
    return item == B_DOOR ? ICON_PIXELS[ICON_COUNT]
         : item >= ITEM_FIRST && item < I_CUBES ? ICON_PIXELS[item - ITEM_FIRST] : 0;
}
