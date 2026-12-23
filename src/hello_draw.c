#include "hello_draw.h"
#include "assets.h"
#include "draw.h"

void hello_draw(uint16_t *fb, unsigned frame)
{
    /* sky: the same blue gradient as the art samples */
    for (int y = 0; y < SCREEN_H; y++) {
        int r = 110 + (190 - 110) * y / SCREEN_H, g = 160 + (215 - 160) * y / SCREEN_H,
            b = 235 + (245 - 235) * y / SCREEN_H;
        draw_fill(fb, 0, y, SCREEN_W, 1, RGB(r, g, b));
    }

    draw_label(fb, "TERRANE", 14, 5, RGB(255, 255, 255));
    draw_label(fb, "PHASE 1 - HELLO", 58, 2, RGB(255, 250, 220));

    /* every texture at double size, two rows of six; one highlighted at a time */
    int pick = (frame / 20) % TEX_COUNT;
    int x0 = (SCREEN_W - (6 * 32 + 5 * 6)) / 2;
    for (int i = 0; i < TEX_COUNT; i++) {
        int x = x0 + (i % 6) * 38, y = 84 + (i / 6) * 38;
        if (i == pick)
            draw_fill(fb, x - 2, y - 2, 36, 36, RGB(255, 255, 255));
        draw_texture(fb, i, x, y, 2);
    }
    draw_label(fb, TEX_NAMES[pick], 164, 2, RGB(255, 255, 255));
    draw_label(fb, "PRESS ESC TO QUIT", 186, 2, RGB(255, 250, 220));

    /* ground: grass blocks scrolling slowly, so you can see it redraw */
    int shift = (int)(frame % 32);
    for (int x = -32; x < SCREEN_W; x += 32)
        draw_texture(fb, TEX_GRASS_SIDE, x + shift, SCREEN_H - 32, 2);
}
