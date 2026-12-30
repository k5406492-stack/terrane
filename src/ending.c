/* The ending (2.7): the dragon is beaten and you have come home. Words over the stars, going up
 * slowly; Enter goes on. Platform-free. */
#include "dragon.h"
#include "game.h"
#include "draw.h"
#include "ui.h"
#include "assets.h"
#include <stdio.h>
#include <string.h>

#define LINE 14
#define WAIT_MS 900                     /* the keys that brought you here don't count */
#define UP_MS 58                        /* a dot */

/* (\1: a title, \2: lit, \3: a number of yours) */
static const char *const WORDS[] = {
    "\1TERRANE", "",
    "The last wingbeat is long gone.", "The islands hang still in the dark,", "and behind you the gate has closed", "without a sound.", "",
    "Here the grass moves.", "Somewhere a cow complains", "about nothing in particular.", "",
    "You came into this land", "with empty hands.", "You broke a tree. You built a door.", "You sat out the first night behind it", "and listened.", "",
    "Then you went down,", "and further down,", "and out through the bottom", "of everything there is.", "",
    "\2And you came back.", "", "",
    "\3", "\3", "\3", "", "",
    "Nothing here is finished.", "The chests are still in a mess.", "There is a hill you never climbed", "and a sea you never crossed,", "and now you have wings.", "",
    "\2Go on, then.", "", "",
};
enum { LINES = sizeof WORDS / sizeof *WORDS, TALL = LINES * LINE };

void ending_update(Game *g, const Input *in, int dt_ms)
{
    g->ending += dt_ms > 0 ? dt_ms : 0;
    if (g->ending > WAIT_MS && (in->ok || in->back || in->bag || g->ending / UP_MS > TALL + SCREEN_H / 2 + 40))
        g->ending = 0, g->note_ms = 0;
}

void ending_draw(const Game *g, uint16_t *fb)
{
    char own[48];
    int stat = 0;
    draw_fill(fb, 0, 0, SCREEN_W, SCREEN_H, RGB(6, 5, 14));
    uint32_t h = 77;
    for (int i = 0; i < 90; i++) {                       /* stars, slower than the words */
        h = h * 1664525u + 1013904223u;
        const int x = (int)(h >> 8) % SCREEN_W, y = (int)((h >> 17) + SCREEN_H * 40u - (unsigned)(g->ending / (UP_MS * (3 + i % 4)))) % SCREEN_H, l = 60 + (int)(h >> 3) % 150;
        draw_fill(fb, x, y, 1 + (i % 9 == 0), 1 + (i % 9 == 0), RGB(l, l * 7 / 8, l + 30));
    }
    const int top = SCREEN_H / 2 + 30 - g->ending / UP_MS;
    for (int i = 0; i < LINES; i++) {
        const char *s = WORDS[i];
        const int y = top + i * LINE;
        if (*s == '\3') {
            if (stat == 0)
                snprintf(own, sizeof own, "%d blocks moved", world_edit_count(&g->world));
            else if (stat == 1)
                snprintf(own, sizeof own, "%d chests looked into", g->chests.n);
            else
                snprintf(own, sizeof own, "1 dragon");
            stat++, s = own;
        }
        if (y < -24 || y > SCREEN_H - 22)
            continue;
        if (*s == '\1')
            draw_text_shadow(fb, s + 1, (SCREEN_W - draw_text_width(s + 1, 2)) / 2, y - 6, 2, UI_WHITE, DRAW_SHADE(UI_WHITE));
        else if (*s)
            ui_centred(fb, *s == '\2' ? s + 1 : s, SCREEN_W / 2, y, *s == '\2' ? RGB(236, 150, 250) : WORDS[i][0] == '\3' ? RGB(140, 220, 170) : RGB(206, 204, 222));
    }
    draw_fill(fb, 0, SCREEN_H - 18, SCREEN_W, 18, RGB(6, 5, 14));
    ui_centred(fb, "Enter: go on", SCREEN_W / 2, SCREEN_H - 13, UI_GREY);
}
