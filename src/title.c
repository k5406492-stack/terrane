#include "title.h"
#include "assets.h"
#include "ui.h"
#include "version.h"

static int items(const Title *t)
{
    return t->stage == STAGE_MODE ? 2 : t->stage == STAGE_CONFIRM ? 0 : t->have_save ? 2 : 1;
}

int title_key(Title *t, int key)
{
    if (key == TK_UP && t->sel > 0)
        t->sel--;
    else if (key == TK_DOWN && t->sel < items(t) - 1)
        t->sel++;
    else if (key == TK_BACK) {
        if (t->stage == STAGE_MAIN)
            return TITLE_QUIT;
        t->sel = t->stage == STAGE_MODE ? (t->have_save ? 1 : 0) : t->mode_choice == TITLE_CREATIVE;
        t->stage--;
    } else if (key == TK_OK) {
        if (t->stage == STAGE_MAIN) {
            if (t->have_save && t->sel == 0)
                return TITLE_CONTINUE;
            t->stage = STAGE_MODE, t->sel = 0;
        } else if (t->stage == STAGE_MODE) {
            t->mode_choice = t->sel ? TITLE_CREATIVE : TITLE_SURVIVAL;
            if (!t->have_save && !t->damaged)
                return t->mode_choice;
            t->stage = STAGE_CONFIRM;    /* ask first: a saved world is there */
        } else {
            return t->mode_choice;
        }
    }
    return 0;
}

static void backdrop(uint16_t *fb, unsigned picture)
{
    const uint16_t *const c = TITLE_COLOURS[picture % TITLE_PICTURES];
    const uint8_t *const p = TITLE_PIXELS[picture % TITLE_PICTURES];
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        fb[i] = c[p[i]];
}

/* The game's name cut from the ground: grass over earth over rock in every letter, with a
 * dark edge and a side below that gives it depth. */
#define NAME "TERRANE"
#define DOT 6                 /* pixels to a dot of the font */
#define DEEP 5                /* the side's height */
#define NAME_COLS ((int)(sizeof NAME - 1) * 6)
static uint8_t ink[7][NAME_COLS];                 /* its dots, looked up once */

static int in_name(int x, int y)
{
    return x >= 0 && y >= 0 && x < NAME_COLS * DOT && y < 7 * DOT && ink[y / DOT][x / DOT];
}

static uint16_t shade(uint16_t c, int n)          /* n sixteenths of its light, 32 at most */
{
    int r = (c >> 11) * n >> 4, g = (c >> 5 & 63) * n >> 4, b = (c & 31) * n >> 4;
    r = r > 31 ? 31 : r, g = g > 63 ? 63 : g, b = b > 31 ? 31 : b;
    return (uint16_t)(r << 11 | g << 5 | b);
}

static void name(uint16_t *fb, int top)
{
    const int w = draw_text_width(NAME, DOT), left = (SCREEN_W - w) / 2;
    for (int i = 0; i < 7 * NAME_COLS; i++)
        ink[i / NAME_COLS][i % NAME_COLS] = (uint8_t)draw_text_ink(NAME, i % NAME_COLS, i / NAME_COLS);
    for (int y = -2; y < 7 * DOT + DEEP + 2; y++)
        for (int x = -2; x < w + 2; x++) {
            uint16_t *const p = &fb[(top + y) * SCREEN_W + left + x];
            int side = 0;
            if (in_name(x, y)) {
                /* the layers' edges are ragged, a step every two pixels as the textures' are */
                const uint32_t k = (uint32_t)(x >> 1) * 2654435761u;
                const int at = y - (int)(k >> 29 & 3) * 2 + 2;
                const int tex = at < 12 ? TEX_GRASS_TOP : at < 26 ? TEX_DIRT : TEX_STONE;
                const uint16_t c = TEX_PIXELS[tex][(y >> 1 & 15) * 16 + (x >> 1 & 15)];
                const int lit = !in_name(x, y - 1) || !in_name(x - 1, y);
                const int dark = !in_name(x, y + 1) || !in_name(x + 1, y);
                *p = shade(c, lit ? 30 : dark ? 17 : 23);
                continue;
            }
            for (int k = 1; k <= DEEP && !side; k++)
                side = in_name(x, y - k);
            if (side) {
                *p = shade(TEX_PIXELS[TEX_STONE][(y >> 1 & 15) * 16 + (x >> 1 & 15)], 8);
                continue;
            }
            int edge = 0;
            for (int j = -2; j <= DEEP + 2 && !edge; j++)
                for (int i = -2; i <= 2 && !edge; i++)
                    edge = in_name(x - i, y - j);
            if (edge)
                *p = RGB(24, 22, 26);
        }
}

static void button(uint16_t *fb, const char *s, const char *sub, int y, int on)
{
    ui_button(fb, 60, y, 200, sub ? 36 : 26, s, sub, on);
}

static void centred(uint16_t *fb, const char *s, int y, uint16_t c)
{
    ui_text(fb, s, (SCREEN_W - draw_text_width(s, 1)) / 2, y, c);
}

/* the keys, on a darker strip along the bottom */
static void keys(uint16_t *fb, const char *s)
{
    draw_dim(fb, 0, SCREEN_H - 18, SCREEN_W, 18);
    centred(fb, s, SCREEN_H - 13, UI_WHITE);
    ui_text(fb, TERRANE_VERSION, SCREEN_W - 6 - draw_text_width(TERRANE_VERSION, 1), SCREEN_H - 13, UI_GREY);
}

void title_draw(uint16_t *fb, const Title *t)
{
    backdrop(fb, t->picture);
    name(fb, 24);
    if (t->stage == STAGE_CONFIRM) {
        const char *const ask = t->mode_choice == TITLE_CREATIVE ? "START A CREATIVE WORLD?"
                                                                 : "START A SURVIVAL WORLD?";
        ui_panel(fb, 8, 92, 304, 76);
        draw_text_shadow(fb, ask, (SCREEN_W - draw_text_width(ask, 2)) / 2, 101, 2, UI_HINT, UI_DARK);
        centred(fb, "YOUR SAVED WORLD WILL BE KEPT", 125, UI_WHITE);
        centred(fb, "AS TERRANE_WORLD_OLD", 137, UI_WHITE);
        centred(fb, "(REPLACING ANY OLDER ONE)", 149, UI_GREY);
        keys(fb, "ENTER: YES    ESC: BACK");
        return;
    }
    if (t->stage == STAGE_MODE) {
        button(fb, "SURVIVAL", "GATHER, CRAFT, FIGHT MONSTERS", 94, t->sel == 0);
        button(fb, "CREATIVE", "ANY BLOCK, ANY TIME", 138, t->sel == 1);
        keys(fb, "ENTER: CHOOSE    ESC: BACK");
        return;
    }
    int y = 98;
    if (t->have_save) {
        char num[12], sub[48];
        const char *n = fmt_int(num, (int)(t->changes > 999999 ? 999999 : t->changes));
        int k = 0;
        for (const char *p = t->saved_mode ? "CREATIVE, " : "SURVIVAL, "; *p; p++)
            sub[k++] = *p;
        for (const char *p = n; *p; p++)
            sub[k++] = *p;
        for (const char *p = t->changes == 1 ? " BLOCK CHANGED" : " BLOCKS CHANGED"; *p; p++)
            sub[k++] = *p;
        sub[k] = 0;
        button(fb, "CONTINUE", sub, y, t->sel == 0);
        y += 44;
    } else if (t->damaged) {
        ui_panel(fb, 24, 90, 272, 34);
        centred(fb, "YOUR SAVED WORLD COULDN'T BE READ", 97, UI_BAD);
        centred(fb, "A NEW WORLD KEEPS IT AS TERRANE_WORLD_OLD", 109, UI_WHITE);
        y += 36;
    }
    button(fb, "NEW WORLD", 0, y, t->sel == (t->have_save ? 1 : 0));
    keys(fb, "ENTER: CHOOSE    ESC: QUIT");
}

void title_message(uint16_t *fb, unsigned picture, const char *line1, const char *line2)
{
    backdrop(fb, picture);
    name(fb, 24);
    const int w = draw_text_width(line1, 2) + 28;
    ui_panel(fb, (SCREEN_W - w) / 2, 104, w, line2 ? 46 : 32);
    draw_text_shadow(fb, line1, (SCREEN_W - draw_text_width(line1, 2)) / 2, 113, 2, UI_HINT, UI_DARK);
    if (line2)
        ui_text(fb, line2, (SCREEN_W - draw_text_width(line2, 1)) / 2, 134, UI_WHITE);
}

void title_notice(uint16_t *fb, const char *line)
{
    const int w = draw_text_width(line, 2) + 24;
    ui_panel(fb, (SCREEN_W - w) / 2, 104, w, 30);
    draw_text_shadow(fb, line, (SCREEN_W - draw_text_width(line, 2)) / 2, 112, 2, UI_HINT, UI_DARK);
}
