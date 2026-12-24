/* The look the menus, the bag and the HUD share: panels, slots and buttons cut like stone,
 * lit from the top left. All our own drawing; nothing here changes the game. */
#pragma once
#include <stdint.h>
#include "draw.h"

#define UI_WHITE RGB(255, 255, 255)
#define UI_DARK RGB(30, 30, 40)          /* text shadows and outlines */
#define UI_HINT RGB(255, 236, 160)       /* titles, and what is picked */
#define UI_GREY RGB(212, 218, 232)       /* key hints */
#define UI_BAD RGB(255, 150, 130)        /* not enough */
#define UI_SLOT RGB(78, 82, 98)          /* the bottom of a slot */

#define UI_CELL 18                       /* a slot, its edges included */

/* A raised slab with an outline. */
void ui_panel(uint16_t *fb, int x, int y, int w, int h);
/* A slot sunk into a panel, `inside` its colour; 18 x 18 or bigger. */
void ui_slot(uint16_t *fb, int x, int y, int size, uint16_t inside);
/* A frame round a slot: the cursor, or what is picked up. */
void ui_cursor(uint16_t *fb, int x, int y, int size, uint16_t c);
/* A button with one or two centred lines (sub 0: one); on: the one picked. */
void ui_button(uint16_t *fb, int x, int y, int w, int h, const char *s, const char *sub, int on);
/* Text with the menus' shadow. */
void ui_text(uint16_t *fb, const char *s, int x, int y, uint16_t c);
/* n points of 20 as ten hearts (or, air: ten bubbles), 81 x 8. */
enum { HEARTS, BUBBLES, HEARTS_HURT, HEARTS_CHILLED, HEARTS_BREWED };
void ui_hearts(uint16_t *fb, int x, int y, int n, int look);
/* n points of 20 as ten drumsticks (from the right) or ten breastplates (from the left). */
enum { ROW_FOOD, ROW_ARMOUR };
void ui_row(uint16_t *fb, int x, int y, int n, int what);
/* The hotbar's frame over the view, 164 x 20 (slots 18 apart), the picked one marked by
 * ui_hotbar_pick, drawn after the slots' things. */
void ui_hotbar(uint16_t *fb, int x, int y, int n);
void ui_hotbar_pick(uint16_t *fb, int x, int y, int slot);
