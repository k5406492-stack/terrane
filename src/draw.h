/* 2-D drawing on the 320x240 RGB565 screen buffer: boxes, textures and our pixel font. */
#pragma once
#include <stdint.h>

#define SCREEN_W 320
#define SCREEN_H 240

#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

void draw_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t c);
/* A texture, each texel drawn as a scale x scale square. */
void draw_texture(uint16_t *fb, int tex, int x, int y, int scale);
int draw_text_width(const char *s, int scale);
/* Is there ink at (col, row) of s, in the font's own dots (a letter every 6, 7 rows)? */
int draw_text_ink(const char *s, int col, int row);
void draw_text(uint16_t *fb, const char *s, int x, int y, int scale, uint16_t c);
/* Text with a one-step shadow down and right. */
void draw_text_shadow(uint16_t *fb, const char *s, int x, int y, int scale, uint16_t c,
                      uint16_t shadow);
/* Centred text with a blue-grey shadow, for titles on the sky. */
void draw_label(uint16_t *fb, const char *s, int y, int scale, uint16_t c);
/* An item at 16 x 16: a block's side texture, or its icon (icons.h). */
void draw_item(uint16_t *fb, int item, int x, int y);
/* Darken a box to half brightness (behind menus). */
void draw_dim(uint16_t *fb, int x, int y, int w, int h);
/* A 1-pixel frame round a box. */
void draw_frame(uint16_t *fb, int x, int y, int w, int h, uint16_t c);
/* Writes v as decimal into buf (at least 12 bytes) and returns buf. No printf needed. */
char *fmt_int(char *buf, int v);
