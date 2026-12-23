/* A picture turned on its side for the CX II's screen (screen_nspire.c), which reads its
 * memory as 320 lines of 240 pixels: pixel (x, y) is at 239 - y of line x. */
#ifndef TERRANE_TURN_H
#define TERRANE_TURN_H

#include <stdint.h>

/* in: 320 x 240, rows; out: 240 x 320 as above. Both start on a cache line (32 bytes). */
void turn_picture(const uint16_t *in, uint16_t *out);

#endif
