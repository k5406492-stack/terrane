#include "draw.h"
#include "assets.h"

void draw_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SCREEN_W ? SCREEN_W : x + w, y1 = y + h > SCREEN_H ? SCREEN_H : y + h;
    for (int j = y0; j < y1; j++) {
        uint16_t *row = fb + j * SCREEN_W;
        for (int i = x0; i < x1; i++)
            row[i] = c;
    }
}

void draw_texture(uint16_t *fb, int tex, int x, int y, int scale)
{
    const uint16_t *t = TEX_PIXELS[tex];
    if (scale == 1 && x >= 0 && y >= 0 && x + TEX_SIZE <= SCREEN_W && y + TEX_SIZE <= SCREEN_H) {
        for (int ty = 0; ty < TEX_SIZE; ty++)    /* the hotbar's case: row by row */
            for (int tx = 0; tx < TEX_SIZE; tx++)
                fb[(y + ty) * SCREEN_W + x + tx] = t[ty * TEX_SIZE + tx];
        return;
    }
    for (int ty = 0; ty < TEX_SIZE; ty++)
        for (int tx = 0; tx < TEX_SIZE; tx++)
            draw_fill(fb, x + tx * scale, y + ty * scale, scale, scale, t[ty * TEX_SIZE + tx]);
}

void draw_dim(uint16_t *fb, int x, int y, int w, int h)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < SCREEN_H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < SCREEN_W; i++) {
            uint16_t *p = &fb[j * SCREEN_W + i];
            *p = (uint16_t)((*p >> 1) & 0x7BEF);
        }
}

void draw_frame(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    draw_fill(fb, x, y, w, 1, c), draw_fill(fb, x, y + h - 1, w, 1, c);
    draw_fill(fb, x, y, 1, h, c), draw_fill(fb, x + w - 1, y, 1, h, c);
}

static const uint8_t *glyph(char c)
{
    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');
    for (int i = 0; i < FONT_COUNT; i++)
        if (FONT[i].ch == c)
            return FONT[i].rows;
    for (int i = 0; i < FONT_COUNT; i++)
        if (FONT[i].ch == ' ')
            return FONT[i].rows;
    return FONT[0].rows;
}

int draw_text_width(const char *s, int scale)
{
    int n = 0;
    while (s[n])
        n++;
    return n ? n * 6 * scale - scale : 0;
}

int draw_text_ink(const char *s, int col, int row)
{
    if (col < 0 || row < 0 || row >= 7 || col % 6 == 5)
        return 0;
    for (int i = 0; i <= col / 6; i++)
        if (!s[i])
            return 0;
    return glyph(s[col / 6])[row] >> (4 - col % 6) & 1;
}

void draw_text(uint16_t *fb, const char *s, int x, int y, int scale, uint16_t c)
{
    for (; *s; s++, x += 6 * scale) {
        const uint8_t *rows = glyph(*s);
        for (int r = 0; r < 7; r++)
            for (int col = 0; col < 5; col++)
                if (rows[r] & (0x10 >> col))
                    draw_fill(fb, x + col * scale, y + r * scale, scale, scale, c);
    }
}

void draw_text_shadow(uint16_t *fb, const char *s, int x, int y, int scale, uint16_t c,
                      uint16_t shadow)
{
    draw_text(fb, s, x + scale, y + scale, scale, shadow);
    draw_text(fb, s, x, y, scale, c);
}

void draw_label(uint16_t *fb, const char *s, int y, int scale, uint16_t c)
{
    int x = (SCREEN_W - draw_text_width(s, scale)) / 2;
    draw_text_shadow(fb, s, x, y, scale, c, RGB(40, 60, 100));
}

char *fmt_int(char *buf, int v)
{
    char tmp[12];
    int n = 0, neg = v < 0;
    unsigned u = neg ? 0u - (unsigned)v : (unsigned)v;
    do {
        tmp[n++] = (char)('0' + u % 10);
        u /= 10;
    } while (u);
    int i = 0;
    if (neg)
        buf[i++] = '-';
    while (n)
        buf[i++] = tmp[--n];
    buf[i] = 0;
    return buf;
}
