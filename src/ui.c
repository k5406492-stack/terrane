#include "ui.h"
#include "assets.h"
#include "icons.h"
#include "world.h"

#define FACE RGB(126, 131, 148)
#define LIGHT RGB(182, 188, 206)
#define SHADE RGB(76, 80, 96)

/* a colour at n / 16 of its brightness (n up to 16) */
static uint16_t darker(uint16_t c, unsigned n)
{
    const unsigned r = (c >> 11) * n >> 4, g = (c >> 5 & 63) * n >> 4, b = (c & 31) * n >> 4;
    return (uint16_t)(r << 11 | g << 5 | b);
}

/* halfway between two colours */
static uint16_t half(uint16_t a, uint16_t b) { return (uint16_t)((a & b) + (((a ^ b) & 0xF7DEu) >> 1)); }

/* A block as a small cube: its top, and its left and right sides darker. Which face and
 * texel each of the 16 x 16 pixels shows is worked out once. */
static void draw_cube(uint16_t *fb, int block, int x, int y)
{
    static uint8_t face[256], texel[256];        /* face: 0 nothing, 1 top, 2 left, 3 right */
    static int made;
    if (!made) {
        for (int py = 0; py < 16; py++)
            for (int px = 0; px < 16; px++) {
                const int i = py * 16 + px;
                const int u = (2 * px + 4 * py - 13) >> 1, v = (4 * py - 2 * px + 17) >> 1;
                const int side = px < 8 ? 2 * py - 7 - px : 2 * py + px - 23;
                if (u >= 0 && u < 16 && v >= 0 && v < 16)
                    face[i] = 1, texel[i] = (uint8_t)(v * 16 + u);
                else if (side >= 0 && side < 16)
                    face[i] = px < 8 ? 2 : 3, texel[i] = (uint8_t)(side * 16 + (px & 7) * 2);
            }
        made = 1;
    }
    static const uint8_t light[4] = {0, 16, 13, 10};
    for (int i = 0; i < 256; i++) {
        if (!face[i])
            continue;
        const uint16_t *t = TEX_PIXELS[BLOCK_TEX[block][face[i] == 1 ? 0 : 1]];
        /* four texels to a pixel: their average */
        const uint16_t a = half(t[texel[i] & 0xEE], t[(texel[i] & 0xEE) + 1]);
        const uint16_t mid = half(a, half(t[(texel[i] & 0xEE) + 16], t[(texel[i] & 0xEE) + 17]));
        fb[(y + (i >> 4)) * SCREEN_W + x + (i & 15)] = darker(mid, light[face[i]]);
    }
}

/* (declared in draw.h; kept here so the hello program's draw.c needs no items) */
void draw_item(uint16_t *fb, int item, int x, int y)
{
    if (x < 0 || y < 0 || x + 16 > SCREEN_W || y + 16 > SCREEN_H)
        return;
    const uint16_t *t = item_icon(item);
    if (!t) {
        if (item_is_block(item))
            draw_cube(fb, item_cube(item), x, y);
        return;
    }
    for (int ty = 0; ty < 16; ty++) {
        uint16_t *row = fb + (y + ty) * SCREEN_W + x;
        for (int tx = 0; tx < 16; tx++, t++)
            if (*t != ICON_KEY)
                row[tx] = *t;
    }
}

/* light along the top and left, dark along the bottom and right, n pixels deep */
static void bevel(uint16_t *fb, int x, int y, int w, int h, int n, uint16_t light, uint16_t dark)
{
    for (int i = 0; i < n; i++, x++, y++, w -= 2, h -= 2) {
        draw_fill(fb, x, y, w, 1, light), draw_fill(fb, x, y, 1, h, light);
        draw_fill(fb, x, y + h - 1, w, 1, dark), draw_fill(fb, x + w - 1, y, 1, h, dark);
    }
}

void ui_panel(uint16_t *fb, int x, int y, int w, int h)
{
    draw_frame(fb, x, y, w, h, UI_DARK);
    draw_fill(fb, x + 1, y + 1, w - 2, h - 2, FACE);
    bevel(fb, x + 1, y + 1, w - 2, h - 2, 2, LIGHT, SHADE);
}

void ui_slot(uint16_t *fb, int x, int y, int size, uint16_t inside)
{
    draw_fill(fb, x, y, size, size, inside);
    bevel(fb, x, y, size, size, 1, RGB(44, 47, 60), LIGHT);
}

void ui_cursor(uint16_t *fb, int x, int y, int size, uint16_t c)
{
    draw_frame(fb, x - 1, y - 1, size + 2, size + 2, UI_DARK);
    draw_frame(fb, x, y, size, size, c);
    draw_frame(fb, x + 1, y + 1, size - 2, size - 2, c);
}

void ui_text(uint16_t *fb, const char *s, int x, int y, uint16_t c)
{
    draw_text_shadow(fb, s, x, y, 1, c, UI_DARK);
}

void ui_button(uint16_t *fb, int x, int y, int w, int h, const char *s, const char *sub, int on)
{
    const uint16_t base = on ? RGB(84, 112, 168) : RGB(98, 103, 120);
    draw_frame(fb, x, y, w, h, on ? UI_WHITE : UI_DARK);
    /* specks in the stone: the same ones every time */
    for (int j = y + 1; j < y + h - 1; j++)
        for (int i = x + 1; i < x + w - 1; i++) {
            const uint32_t k = ((uint32_t)(i >> 1) * 73856093u ^ (uint32_t)(j >> 1) * 19349663u) * 0x5bd1e995u;
            fb[j * SCREEN_W + i] = k >> 29 ? base : darker(base, 14);
        }
    bevel(fb, x + 1, y + 1, w - 2, h - 2, 2, on ? RGB(150, 182, 236) : RGB(160, 166, 186),
          on ? RGB(44, 62, 104) : RGB(58, 61, 74));
    const uint16_t c = on ? UI_HINT : RGB(236, 238, 246);
    const int two = sub ? 11 : 0, ty = y + (h - 14 - two + 1) / 2;
    draw_text_shadow(fb, s, x + (w - draw_text_width(s, 2)) / 2, ty, 2, c, UI_DARK);
    if (sub)
        ui_text(fb, sub, x + (w - draw_text_width(sub, 1)) / 2, ty + 17, on ? UI_WHITE : UI_GREY);
}

void ui_hearts(uint16_t *fb, int x, int y, int n, int look)
{
    const int air = look == BUBBLES;
    /* k outline, r filled when the points reach it (left half first), l its light */
    static const char *const art[2] = {
        ".kkk.kkk."
        "krrrkrrrk"
        "krlrrrrrk"
        "krrrrrrrk"
        ".krrrrrk."
        "..krrrk.."
        "...krk..."
        "....k....",
        "..kkkkk.."
        ".krrrrrk."
        "krllrrrrk"
        "krlrrrrrk"
        "krrrrrrrk"
        "krrrrrrrk"
        ".krrrrrk."
        "..kkkkk.."};
    static const uint16_t FULL[] = {RGB(214, 58, 58), RGB(92, 164, 232), RGB(240, 84, 76), RGB(150, 206, 236), RGB(120, 178, 72)};
    static const uint16_t SHINE[] = {RGB(255, 178, 168), RGB(220, 240, 255), RGB(255, 226, 220), RGB(240, 252, 255), RGB(214, 244, 160)};
    static const uint16_t EDGE[] = {RGB(28, 14, 20), RGB(30, 52, 92), RGB(255, 255, 255), RGB(34, 54, 84), RGB(24, 40, 18)};
    const uint16_t full = FULL[look], light = SHINE[look], edge = EDGE[look], empty = RGB(64, 52, 62);
    for (int i = 0; i < 10; i++, x += 8) {
        const int left = n - 2 * i;
        if (air && left < 1)
            continue;                    /* a burst bubble: nothing there */
        const char *a = art[air];
        for (int py = 0; py < 8; py++)
            for (int px = 0; px < 9; px++, a++) {
                if (*a == '.')
                    continue;
                const int in = left >= 2 || (left == 1 && px < 5);
                fb[(y + py) * SCREEN_W + x + px] = *a == 'k' ? edge : !in ? empty : *a == 'l' ? light : full;
            }
    }
}

void ui_row(uint16_t *fb, int x, int y, int n, int what)
{
    /* k outline, r itself, l its light, b the bone */
    static const char *const art[2] = {
        "...kkkk.."
        "..krrrrk."
        ".krlrrrrk"
        ".krrrrrrk"
        ".krrrrrk."
        ".kbkkkk.."
        "kbbk....."
        "kkk......",
        ".kk...kk."
        "krrkkkrrk"
        "krlrrrrrk"
        ".krlrrrk."
        ".krrrrrk."
        ".krrrrrk."
        ".krrrrrk."
        "..kkkkk.."};
    static const uint16_t COL[2][3] = {{RGB(176, 104, 52), RGB(232, 168, 104), RGB(236, 226, 204)},
                                       {RGB(190, 194, 206), RGB(250, 252, 255), 0}};
    const uint16_t edge = RGB(26, 18, 16), empty = RGB(64, 52, 52);
    for (int i = 0; i < 10; i++) {
        const int left = n - 2 * i, at = what == ROW_FOOD ? x + 72 - 8 * i : x + 8 * i;
        const char *a = art[what];
        for (int py = 0; py < 8; py++)
            for (int px = 0; px < 9; px++, a++) {
                if (*a == '.')
                    continue;
                const int in = left >= 2 || (left == 1 && (what == ROW_FOOD ? px > 3 : px < 5));
                fb[(y + py) * SCREEN_W + at + px] = *a == 'k' ? edge : !in ? empty : COL[what][*a == 'l' ? 1 : *a == 'b' ? 2 : 0];
            }
    }
}

void ui_hotbar(uint16_t *fb, int x, int y, int n)
{
    const int w = n * UI_CELL + 2, h = UI_CELL + 2;
    draw_dim(fb, x, y, w, h);                    /* the view shows through, darker */
    draw_frame(fb, x, y, w, h, UI_DARK);
    bevel(fb, x + 1, y + 1, w - 2, h - 2, 1, LIGHT, SHADE);
    for (int i = 1; i < n; i++)
        draw_fill(fb, x + i * UI_CELL, y + 2, 1, h - 4, SHADE),
        draw_fill(fb, x + i * UI_CELL + 1, y + 2, 1, h - 4, LIGHT);
}

void ui_hotbar_pick(uint16_t *fb, int x, int y, int slot)
{
    ui_cursor(fb, x + slot * UI_CELL, y, UI_CELL + 2, UI_WHITE);
}
