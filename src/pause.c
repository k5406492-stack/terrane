#include "pause.h"
#include "ui.h"

static const uint8_t PAGES[2][7] = {
    {PAUSE_RESUME, PAUSE_SAVE, PAUSE_OPTIONS, PAUSE_QUIT},
    {PAUSE_DETAIL, PAUSE_SHADING, PAUSE_SWAY, PAUSE_VIEW, PAUSE_POSITION, PAUSE_MONSTERS, PAUSE_DONE}};
static const int8_t ON_PAGE[2] = {4, 7};

int pause_button(int page, int i) { return i >= 0 && i < ON_PAGE[page] ? PAGES[page][i] : PAUSE_NOTHING; }

int pause_key(Pause *p, int key)
{
    const int n = ON_PAGE[p->page], pick = pause_button(p->page, p->sel);
    if (key == TK_UP)
        p->sel = (p->sel + n - 1) % n;
    else if (key == TK_DOWN)
        p->sel = (p->sel + 1) % n;
    else if (p->page && (key == TK_BACK || (key == TK_OK && pick == PAUSE_DONE))) {
        p->page = 0, p->sel = 2, p->message = 0;      /* back on OPTIONS */
        return PAUSE_TURNED;
    } else if (key == TK_BACK) {
        return PAUSE_RESUME;
    } else if (key == TK_OK && pick == PAUSE_OPTIONS) {
        p->page = 1, p->sel = 0, p->message = 0;
        return PAUSE_TURNED;
    } else if (key == TK_OK) {
        return pick;
    }
    if (key == TK_UP || key == TK_DOWN)
        p->message = 0;               /* moved on: the last message is old */
    return PAUSE_NOTHING;
}

void pause_dim(uint16_t *fb)
{
    draw_dim(fb, 0, 0, SCREEN_W, SCREEN_H);
    draw_dim(fb, 0, 0, SCREEN_W, SCREEN_H);
}

static void add(char *buf, int *k, const char *s)
{
    while (*s)
        buf[(*k)++] = *s++;
    buf[*k] = 0;
}

void pause_draw(uint16_t *fb, const Pause *p, const Game *g)
{
    draw_label(fb, p->page ? "OPTIONS" : "PAUSED", 14, 3, RGB(255, 255, 255));
    /* where you are in the game: the mode, the time of day, the realm */
    char line[64], num[12];
    int k = 0;
    line[0] = 0;
    add(line, &k, g->mode == MODE_CREATIVE ? "CREATIVE" : "SURVIVAL");
    if (!g->clock_off) {
        const unsigned s = g->day_ms / 1000u;
        add(line, &k, "   ");
        const char *part = day_part(g->day_ms);
        for (; *part; part++)
            line[k++] = (char)(*part >= 'a' && *part <= 'z' ? *part - 32 : *part);
        line[k] = 0;
        add(line, &k, " ");
        add(line, &k, fmt_int(num, (int)(s / 60)));
        add(line, &k, s % 60 < 10 ? ":0" : ":");
        add(line, &k, fmt_int(num, (int)(s % 60)));
    }
    if (g->world.realm == REALM_HOLLOW)
        add(line, &k, "   IN THE HOLLOW");
    if (g->world.realm == REALM_EMBER)
        add(line, &k, "   IN THE EMBER");
    draw_label(fb, line, 42, 1, RGB(200, 210, 230));

    const int tall = p->page ? 21 : 28, step = p->page ? 23 : 34;
    for (int i = 0; i < ON_PAGE[p->page]; i++) {
        const char *s = "";
        switch (PAGES[p->page][i]) {
        case PAUSE_RESUME: s = "RESUME"; break;
        case PAUSE_SAVE: s = p->message ? p->message : "SAVE NOW"; break;
        case PAUSE_OPTIONS: s = "OPTIONS"; break;
        case PAUSE_QUIT: s = "SAVE AND QUIT"; break;
        case PAUSE_DETAIL: s = p->full_detail ? "DETAIL: FULL" : "DETAIL: HALF"; break;
        case PAUSE_SHADING: s = p->shading ? "SHADING: ON" : "SHADING: OFF"; break;
        case PAUSE_SWAY: s = player_bob ? "STEP SWAY: ON" : "STEP SWAY: OFF"; break;
        case PAUSE_VIEW:
            s = g->view == CAM_BEHIND ? "VIEW: BEHIND" : g->view == CAM_FRONT ? "VIEW: FRONT" : "VIEW: EYES";
            break;
        case PAUSE_POSITION: s = g->show_info ? "POSITION: ON" : "POSITION: OFF"; break;
        case PAUSE_MONSTERS:
            s = g->mode == MODE_CREATIVE ? "MONSTERS: NONE" : g->peaceful ? "MONSTERS: OFF" : "MONSTERS: ON";
            break;
        case PAUSE_DONE: s = "DONE"; break;
        }
        ui_button(fb, 60, 58 + i * step, 200, tall, s, 0, p->sel == i);
    }
    draw_label(fb, p->page ? "ENTER: CHANGE    ESC: BACK" : "ENTER: CHOOSE    ESC: BACK TO THE GAME", 226, 1,
               RGB(220, 230, 245));
}
