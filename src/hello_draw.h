/* Terrane hello: what the screen shows. Plain C, no calculator calls, so the PC preview
 * (pc/shot.c) and the calculator (src/main_hello_nspire.c) draw exactly the same picture. */
#pragma once
#include <stdint.h>
#include "draw.h"

/* Draw frame number `frame` into fb (SCREEN_W x SCREEN_H, RGB565, rows top to bottom). */
void hello_draw(uint16_t *fb, unsigned frame);
