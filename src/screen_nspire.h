/* Putting pictures on the calculator's screen.
 *
 * lcd_blit copies a picture into the memory the screen is being read from, so part of the
 * old picture and part of the new show for a refresh: a slanted break that flickers when
 * you turn. Here each picture is turned (the screen reads it on its side) into one of three
 * buffers of our own, and the screen changes over between two refreshes: always a whole
 * picture. One buffer is being shown, one may be waiting for the next refresh, and one is
 * free for the next picture, so nothing waits. Where that can't be done safely it falls
 * back to lcd_blit; screen_info says which.
 *
 * The screen's own address is put back by screen_stop, which must come before
 * lcd_init(SCR_TYPE_INVALID) on every way out. */
#ifndef TERRANE_SCREEN_NSPIRE_H
#define TERRANE_SCREEN_NSPIRE_H

#include <stdint.h>

/* after lcd_init, with something drawn: 1 if pictures will change between refreshes */
int screen_start(void);
/* where pictures are drawn, always the same place: what was drawn stays until drawn over */
uint16_t *screen_buffer(void);
/* Draw in the SCREEN_W * SCREEN_H pixels at `to` (on a 32-byte boundary) from now on, or in
 * its own again (0); the picture moves along, and screen_buffer() says the new place. */
void screen_draw_in(uint16_t *to);
/* show what is drawn there now */
void screen_show(void);
/* the screen's own memory (0x25800 bytes), if nothing shows it now, or 0; screen_stop writes it all again */
void *screen_idle(void);
/* put the screen's own memory back, with the last picture in it */
void screen_stop(void);
/* a line for the log: how pictures are shown */
const char *screen_info(void);
/* pictures replaced before the screen took them up (only when frames beat its refresh) */
unsigned screen_skipped(void);

#endif
