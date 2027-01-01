#include "ui.h"
#include "assets.h"
#include "icons.h"
#include "world.h"

#define FACE RGB(198, 198, 198)
#define LIGHT RGB(255, 255, 255)
#define SHADE RGB(88, 88, 88)
#define BLACK RGB(0, 0, 0)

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
    /* the outline, its corners cut */
    draw_fill(fb, x + 2, y, w - 4, 1, BLACK), draw_fill(fb, x + 2, y + h - 1, w - 4, 1, BLACK);
    draw_fill(fb, x, y + 2, 1, h - 4, BLACK), draw_fill(fb, x + w - 1, y + 2, 1, h - 4, BLACK);
    draw_fill(fb, x + 1, y + 1, w - 2, 1, BLACK), draw_fill(fb, x + 1, y + h - 2, w - 2, 1, BLACK);
    draw_fill(fb, x + 1, y + 1, 1, h - 2, BLACK), draw_fill(fb, x + w - 2, y + 1, 1, h - 2, BLACK);
    draw_fill(fb, x + 2, y + 1, w - 4, h - 2, FACE), draw_fill(fb, x + 1, y + 2, w - 2, h - 4, FACE);
    /* light from the top left */
    draw_fill(fb, x + 2, y + 1, w - 5, 2, LIGHT), draw_fill(fb, x + 1, y + 2, 2, h - 5, LIGHT);
    draw_fill(fb, x + 3, y + h - 3, w - 5, 2, SHADE), draw_fill(fb, x + w - 3, y + 3, 2, h - 5, SHADE);
    draw_fill(fb, x + 3, y + 3, 1, 1, LIGHT), draw_fill(fb, x + w - 4, y + h - 4, 1, 1, SHADE);
}

void ui_slot(uint16_t *fb, int x, int y, int size, uint16_t inside)
{
    draw_fill(fb, x, y, size, size, inside);
    draw_fill(fb, x, y, size - 1, 1, RGB(55, 55, 55)), draw_fill(fb, x, y, 1, size - 1, RGB(55, 55, 55));
    draw_fill(fb, x + 1, y + size - 1, size - 1, 1, LIGHT), draw_fill(fb, x + size - 1, y + 1, 1, size - 1, LIGHT);
}

void ui_well(uint16_t *fb, int x, int y, int w, int h, uint16_t inside)
{
    draw_fill(fb, x, y, w, h, inside);
    bevel(fb, x, y, w, h, 1, RGB(55, 55, 55), LIGHT);
}

void ui_cursor(uint16_t *fb, int x, int y, int size, uint16_t c)
{
    draw_frame(fb, x - 1, y - 1, size + 2, size + 2, BLACK);
    draw_frame(fb, x, y, size, size, c);
}

void ui_text(uint16_t *fb, const char *s, int x, int y, uint16_t c)
{
    draw_text_shadow(fb, s, x, y, 1, c, DRAW_SHADE(c));
}

void ui_centred(uint16_t *fb, const char *s, int x, int y, uint16_t c)
{
    ui_text(fb, s, x - draw_text_width(s, 1) / 2, y, c);
}

void ui_ink(uint16_t *fb, const char *s, int x, int y) { draw_text(fb, s, x, y, 1, UI_INK); }

void ui_tip(uint16_t *fb, int x, int y, int w, int h)
{
    const uint16_t back = RGB(20, 6, 22), top = RGB(70, 20, 150), low = RGB(42, 10, 92);
    draw_fill(fb, x + 1, y, w - 2, h, back), draw_fill(fb, x, y + 1, w, h - 2, back);
    draw_fill(fb, x + 1, y + 1, w - 2, 1, top), draw_fill(fb, x + 1, y + h - 2, w - 2, 1, low);
    draw_fill(fb, x + 1, y + 1, 1, h / 2, top), draw_fill(fb, x + w - 2, y + 1, 1, h / 2, top);
    draw_fill(fb, x + 1, y + h / 2, 1, h - h / 2 - 1, low), draw_fill(fb, x + w - 2, y + h / 2, 1, h - h / 2 - 1, low);
}

void ui_dirt(uint16_t *fb, int y0, int y1, int light)
{
    const uint16_t *const t = TEX_PIXELS[TEX_DIRT];
    uint16_t dim[256];
    for (int i = 0; i < 256; i++)
        dim[i] = darker(t[i], (unsigned)light);
    for (int y = y0; y < y1; y++)
        for (int x = 0; x < SCREEN_W; x++)
            fb[y * SCREEN_W + x] = dim[(y >> 1 & 15) << 4 | (x >> 1 & 15)];
}

void ui_button(uint16_t *fb, int x, int y, int w, int h, const char *s, int on)
{
    const uint16_t base = on ? RGB(120, 130, 186) : RGB(111, 111, 111);
    draw_frame(fb, x, y, w, h, on ? UI_WHITE : BLACK);
    /* short level grains in the stone: the same ones every time */
    for (int j = y + 1; j < y + h - 1; j++)
        for (int i = x + 1; i < x + w - 1; i++) {
            const uint32_t k = (((uint32_t)(i - x + (j - y) * 5) >> 2) * 73856093u ^ (uint32_t)(j - y) * 19349663u) * 0x5bd1e995u;
            fb[j * SCREEN_W + i] = k >> 30 ? base : darker(base, k >> 29 & 1 ? 15 : 14);
        }
    const uint16_t light = on ? RGB(190, 200, 244) : RGB(170, 170, 170), dark = on ? RGB(70, 78, 126) : RGB(86, 86, 86);
    draw_fill(fb, x + 1, y + 1, w - 2, 1, light), draw_fill(fb, x + 1, y + 1, 1, h - 3, light);
    draw_fill(fb, x + 1, y + h - 3, w - 2, 2, dark), draw_fill(fb, x + w - 2, y + 2, 1, h - 3, dark);
    ui_centred(fb, s, x + w / 2, y + (h - 8) / 2, on ? UI_HINT : RGB(224, 224, 224));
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
    static const uint16_t FULL[] = {RGB(232, 24, 24), RGB(60, 120, 230), RGB(250, 70, 60), RGB(150, 206, 236), RGB(120, 178, 72), RGB(206, 96, 44), RGB(58, 48, 56)};
    static const uint16_t SHINE[] = {RGB(255, 178, 168), RGB(220, 240, 255), RGB(255, 226, 220), RGB(240, 252, 255), RGB(214, 244, 160), RGB(250, 184, 120), RGB(128, 112, 122)};
    static const uint16_t EDGE[] = {RGB(0, 0, 0), RGB(24, 40, 110), RGB(255, 255, 255), RGB(34, 54, 84), RGB(24, 40, 18), RGB(40, 18, 8), RGB(0, 0, 0)};
    const uint16_t full = FULL[look], light = SHINE[look], edge = EDGE[look], empty = RGB(56, 44, 44);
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
    const uint16_t edge = RGB(0, 0, 0), empty = RGB(56, 44, 44);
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
    const int w = n * UI_BAR_CELL + 2, h = UI_BAR_CELL + 2;
    draw_dim(fb, x + 1, y + 1, w - 2, h - 2);    /* the view shows through, darker */
    draw_frame(fb, x, y, w, h, BLACK);
    for (int i = 0; i < n; i++)                  /* a grey rim round each place */
        bevel(fb, x + 1 + i * UI_BAR_CELL, y + 1, UI_BAR_CELL, UI_BAR_CELL, 1, RGB(140, 140, 140), RGB(96, 96, 96));
}

void ui_hotbar_pick(uint16_t *fb, int x, int y, int slot)
{
    const int at = x - 1 + slot * UI_BAR_CELL, size = UI_BAR_CELL + 4;
    draw_frame(fb, at, y - 1, size, size, BLACK);
    draw_frame(fb, at + 1, y, size - 2, size - 2, UI_WHITE), draw_frame(fb, at + 2, y + 1, size - 4, size - 4, RGB(200, 200, 200));
    draw_frame(fb, at + 3, y + 2, size - 6, size - 6, BLACK);
}
