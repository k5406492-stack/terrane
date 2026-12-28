#include "title.h"
#include "assets.h"
#include "fixed.h"
#include "ui.h"
#include "version.h"

static int items(const Title *t)
{
    return t->stage != STAGE_MAIN || !t->have_save ? 2 : 3;
}

int title_key(Title *t, int key)
{
    if (key == TK_UP && t->sel > 0)
        t->sel--;
    else if (key == TK_DOWN && t->sel < items(t) - 1)
        t->sel++;
    else if (key == TK_BACK || (key == TK_OK && t->stage == STAGE_CONFIRM && t->sel)) {
        if (t->stage == STAGE_MAIN)
            return TITLE_QUIT;
        t->sel = t->stage == STAGE_MODE ? (t->have_save ? 1 : 0) : t->mode_choice == TITLE_CREATIVE;
        t->stage--;
    } else if (key == TK_OK) {
        if (t->stage == STAGE_MAIN) {
            if (t->sel == items(t) - 1)
                return TITLE_QUIT;
            if (t->have_save && t->sel == 0)
                return TITLE_CONTINUE;
            t->stage = STAGE_MODE, t->sel = 0;
        } else if (t->stage == STAGE_MODE) {
            t->mode_choice = t->sel ? TITLE_CREATIVE : TITLE_SURVIVAL;
            if (!t->have_save && !t->damaged)
                return t->mode_choice;
            t->stage = STAGE_CONFIRM, t->sel = 0;    /* ask first: a saved world is there */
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

/* The game's name built of stone, grass grown over its top, each letter a thick slab with a
 * dark edge and a side below that gives it depth. */
#define LETTERS 7
#define WIDE 7
#define TALL 8
#define DOT 5                 /* pixels to a dot */
#define DEEP 7                /* the side's height */
#define NAME_COLS (LETTERS * (WIDE + 1) - 1)
static const char *const NAME[TALL] = {
    "####### ####### ######  ######   #####  ##   ## #######",
    "####### ####### ####### ####### ####### ###  ## #######",
    "  ###   ###     ### ### ### ### ### ### #### ## ###    ",
    "  ###   ######  ### ### ### ### ### ### ####### ###### ",
    "  ###   ######  ######  ######  ####### ## #### ###### ",
    "  ###   ###     ### ##  ### ##  ####### ##  ### ###    ",
    "  ###   ####### ### ### ### ### ### ### ##   ## #######",
    "  ###   ####### ### ### ### ### ### ### ##   ## #######"};

static int in_name(int x, int y)
{
    return x >= 0 && y >= 0 && x < NAME_COLS * DOT && y < TALL * DOT && NAME[y / DOT][x / DOT] == '#';
}

static uint16_t shade(uint16_t c, int n)          /* n sixteenths of its light, 32 at most */
{
    int r = (c >> 11) * n >> 4, g = (c >> 5 & 63) * n >> 4, b = (c & 31) * n >> 4;
    r = r > 31 ? 31 : r, g = g > 63 ? 63 : g, b = b > 31 ? 31 : b;
    return (uint16_t)(r << 11 | g << 5 | b);
}

static void name(uint16_t *fb, int top)
{
    const int w = NAME_COLS * DOT, left = (SCREEN_W - w) / 2;
    for (int y = -2; y < TALL * DOT + DEEP + 2; y++)
        for (int x = -2; x < w + 2; x++) {
            uint16_t *const p = &fb[(top + y) * SCREEN_W + left + x];
            const int at = (y >> 1 & 15) * 16 + (x >> 1 & 15);
            int side = 0;
            if (in_name(x, y)) {
                /* grass hangs over the top, its edge ragged, a step every two pixels as the textures' are */
                const uint32_t k = (uint32_t)(x >> 1) * 2654435761u;
                const int grass = y < 4 + (int)(k >> 29 & 3) * 2;
                const int lit = !in_name(x, y - 1) || !in_name(x - 1, y);
                const int dark = !in_name(x, y + 1) || !in_name(x + 1, y);
                *p = shade(TEX_PIXELS[grass ? TEX_GRASS_TOP : TEX_COBBLE][at], (lit ? 28 : dark ? 15 : 21) - (y * 4 / (TALL * DOT)));
                continue;
            }
            for (int k = 1; k <= DEEP && !side; k++)
                side = in_name(x, y - k) ? k : 0;
            if (side) {
                *p = shade(TEX_PIXELS[TEX_COBBLE][at], 9 - side / 2);
                continue;
            }
            int edge = 0;
            for (int j = -2; j <= DEEP + 2 && !edge; j++)
                for (int i = -2; i <= 2 && !edge; i++)
                    edge = in_name(x - i, y - j);
            if (edge)
                *p = RGB(16, 16, 18);
        }
}

/* a yellow line across the end of the name, tilted, as wide as fits */
static void splash(uint16_t *fb, unsigned which)
{
    static const char *const SAY[TITLE_SPLASHES] = {
        "Runs on batteries!", "Show your working!", "Made of blocks!", "240 pixels tall!", "Fits in a pencil case!", "Also does sums!",
        "No sound at all!", "Mind the rifts!", "Feed the wolves!", "Dig sideways!", "Bring torches!", "Now with igloos!",
        "Sheep included!", "Square sun!", "Hand drawn!", "Try the stew!", "All in C!", "Bigger inside!",
        "Watch your step!", "It's only a hill!", "Fully charged!", "Knock first!", "Rain or shine!", "One more block!"};
    static uint8_t ink[10][SCREEN_W];
    static uint16_t line[SCREEN_W * 10];
    const char *const s = SAY[which % TITLE_SPLASHES];
    const int w = draw_text_width(s, 1);
    draw_fill(line, 0, 0, SCREEN_W, 10, 0);
    draw_text(line, s, 0, 0, 1, 1);
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < SCREEN_W; x++)
            ink[y][x] = line[y * SCREEN_W + x] != 0;
    const int size = w > 74 ? 122 * 256 / w : 420;                  /* 256: as it is */
    const fix sn = fsin(DEG(18)), cs = fcos(DEG(18));
    const int cx = 254, cy = 71, half = 72;
    for (int pass = 0; pass < 2; pass++)                          /* its shadow first */
        for (int y = -half; y < half; y++)
            for (int x = -half; x < half; x++) {
                const int px = cx + x + 1 - pass, py = cy + y + 1 - pass;
                const int u = (int)(((int64_t)x * cs - (int64_t)y * sn) / size >> 8), v = (int)(((int64_t)x * sn + (int64_t)y * cs) / size >> 8);
                const int tx = u + w / 2, ty = v + 4;
                if (px >= 0 && px < SCREEN_W && py >= 0 && tx >= 0 && tx < w && ty >= 0 && ty < 8 && ink[ty][tx])
                    fb[py * SCREEN_W + px] = pass ? RGB(255, 255, 0) : RGB(63, 63, 0);
            }
}

static void button(uint16_t *fb, const char *s, int y, int on) { ui_button(fb, 60, y, 200, 20, s, on); }
static void centred(uint16_t *fb, const char *s, int y, uint16_t c) { ui_centred(fb, s, SCREEN_W / 2, y, c); }

/* a page of a menu: dark earth, a lighter band with its heading, the keys at the foot */
static void page(uint16_t *fb, const char *heading, const char *keys)
{
    ui_dirt(fb, 0, 32, 5), ui_dirt(fb, 32, 208, 3), ui_dirt(fb, 208, SCREEN_H, 5);
    draw_fill(fb, 0, 32, SCREEN_W, 1, 0), draw_fill(fb, 0, 207, SCREEN_W, 1, 0);
    draw_dim(fb, 0, 33, SCREEN_W, 3), draw_dim(fb, 0, 204, SCREEN_W, 3);
    centred(fb, heading, 12, UI_WHITE);
    centred(fb, keys, 220, UI_GREY);
}

void title_draw(uint16_t *fb, const Title *t)
{
    if (t->stage == STAGE_CONFIRM) {
        page(fb, t->mode_choice == TITLE_CREATIVE ? "Create a Creative World?" : "Create a Survival World?", "Enter: choose    Esc: back");
        centred(fb, "Your saved world will be kept as", 66, UI_WHITE);
        centred(fb, "terrane_world_old, in place of any older one.", 78, UI_WHITE);
        button(fb, "Create New World", 112, t->sel == 0);
        button(fb, "Cancel", 136, t->sel == 1);
        return;
    }
    if (t->stage == STAGE_MODE) {
        page(fb, "Create New World", "Enter: choose    Esc: back");
        button(fb, "Game Mode: Survival", 62, t->sel == 0);
        centred(fb, "Gather, craft and eat. Monsters come at night.", 87, UI_GREY);
        button(fb, "Game Mode: Creative", 122, t->sel == 1);
        centred(fb, "Every block, no end of them, and no danger.", 147, UI_GREY);
        return;
    }
    backdrop(fb, t->picture);
    name(fb, 24);
    if (!t->damaged)
        splash(fb, t->splash);
    int y = 100;
    if (t->have_save) {
        char num[12], sub[48];
        const char *n = fmt_int(num, (int)(t->changes > 999999 ? 999999 : t->changes));
        int k = 0;
        for (const char *p = t->saved_mode ? "Creative, " : "Survival, "; *p; p++)
            sub[k++] = *p;
        for (const char *p = n; *p; p++)
            sub[k++] = *p;
        for (const char *p = t->changes == 1 ? " block changed" : " blocks changed"; *p; p++)
            sub[k++] = *p;
        sub[k] = 0;
        button(fb, "Continue", y, t->sel == 0);
        const int w = draw_text_width(sub, 1) + 8;
        draw_dim(fb, (SCREEN_W - w) / 2, y + 21, w, 11);
        centred(fb, sub, y + 23, UI_WHITE);
        y += 36;
    } else if (t->damaged) {
        ui_tip(fb, 28, 96, 264, 30);
        centred(fb, "Your saved world couldn't be read", 102, UI_BAD);
        centred(fb, "A new world keeps it as terrane_world_old", 113, UI_WHITE);
        y += 34;
    }
    button(fb, "New World", y, t->sel == (t->have_save ? 1 : 0));
    button(fb, "Quit Game", y + 24, t->sel == items(t) - 1);
    ui_text(fb, "Terrane " TERRANE_VERSION, 2, SCREEN_H - 10, UI_WHITE);
    ui_text(fb, "Enter: choose", SCREEN_W - 2 - draw_text_width("Enter: choose", 1), SCREEN_H - 10, UI_WHITE);
}

void title_message(uint16_t *fb, const char *line1, const char *line2)
{
    ui_dirt(fb, 0, SCREEN_H, 4);
    centred(fb, line1, line2 ? 100 : 114, UI_WHITE);
    if (line2)
        centred(fb, line2, 122, UI_GREY);
}

void title_notice(uint16_t *fb, const char *line)
{
    const int w = draw_text_width(line, 1) + 24;
    ui_tip(fb, (SCREEN_W - w) / 2, 108, w, 24);
    centred(fb, line, 116, UI_WHITE);
}
