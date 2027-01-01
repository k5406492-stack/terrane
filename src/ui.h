/* The look the menus, the bag and the HUD share: light grey panels and sunk slots, stone buttons,
 * lit from the top left, laid out for 320 x 240. All our own drawing; nothing here changes the game. */
#pragma once
#include <stdint.h>
#include "draw.h"

#define UI_WHITE RGB(255, 255, 255)
#define UI_INK RGB(64, 64, 64)           /* text on a panel */
#define UI_HINT RGB(255, 255, 160)       /* what is picked */
#define UI_GREY RGB(170, 170, 170)       /* less important, key hints */
#define UI_GOOD RGB(85, 255, 85)
#define UI_HALF RGB(255, 255, 85)        /* not quite */
#define UI_BAD RGB(255, 85, 85)          /* not enough */
#define UI_BLUE RGB(120, 150, 255)       /* what a thing does */
#define UI_SLOT RGB(139, 139, 139)       /* the bottom of a slot */

#define UI_CELL 18                       /* a slot, its edges included */
#define UI_BAR_CELL 20                   /* ... of the hotbar over the view */

/* A raised slab with an outline. */
void ui_panel(uint16_t *fb, int x, int y, int w, int h);
/* A slot sunk into a panel, `inside` its colour; 18 x 18 or bigger. */
void ui_slot(uint16_t *fb, int x, int y, int size, uint16_t inside);
/* The same of any shape. */
void ui_well(uint16_t *fb, int x, int y, int w, int h, uint16_t inside);
/* A frame round a slot: the cursor, or what is picked up. */
void ui_cursor(uint16_t *fb, int x, int y, int size, uint16_t c);
/* A stone button with a centred line; on: the one picked. */
void ui_button(uint16_t *fb, int x, int y, int w, int h, const char *s, int on);
/* Text with its shadow; centred on x; and dark on a panel, without one. */
void ui_text(uint16_t *fb, const char *s, int x, int y, uint16_t c);
void ui_centred(uint16_t *fb, const char *s, int x, int y, uint16_t c);
void ui_ink(uint16_t *fb, const char *s, int x, int y);
/* The dark box with a violet rim that tells about a thing. */
void ui_tip(uint16_t *fb, int x, int y, int w, int h);
/* Rows y0 .. y1 - 1 covered with earth, at light / 16 of its brightness: behind menus. */
void ui_dirt(uint16_t *fb, int y0, int y1, int light);
/* n points of 20 as ten hearts (or, air: ten bubbles), 81 x 8. */
enum { HEARTS, BUBBLES, HEARTS_HURT, HEARTS_CHILLED, HEARTS_BREWED, HEARTS_MOUNT, HEARTS_WITHERED };
void ui_hearts(uint16_t *fb, int x, int y, int n, int look);
/* n points of 20 as ten drumsticks (from the right) or ten breastplates (from the left). */
enum { ROW_FOOD, ROW_ARMOUR };
void ui_row(uint16_t *fb, int x, int y, int n, int what);
/* The hotbar's frame over the view, 182 x 22 (places 20 apart), the picked one marked by
 * ui_hotbar_pick, drawn after the slots' things. */
void ui_hotbar(uint16_t *fb, int x, int y, int n);
void ui_hotbar_pick(uint16_t *fb, int x, int y, int slot);
