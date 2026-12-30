#include "pause.h"
#include "ui.h"

static const uint8_t PAGES[2][7] = {
    {PAUSE_RESUME, PAUSE_SAVE, PAUSE_OPTIONS, PAUSE_QUIT},
    {PAUSE_DETAIL, PAUSE_SHADING, PAUSE_SWAY, PAUSE_VIEW, PAUSE_POSITION, PAUSE_MONSTERS, PAUSE_DONE}};
static const int8_t ON_PAGE[2] = {4, 7};

/* where each stands: x, y, how wide (they are 20 high) */
static const int16_t PLACE[2][7][3] = {
    {{60, 72, 200}, {60, 96, 98}, {162, 96, 98}, {60, 120, 200}},
    {{5, 60, 150}, {165, 60, 150}, {5, 84, 150}, {165, 84, 150}, {5, 108, 150}, {165, 108, 150}, {60, 144, 200}}};

int pause_button(int page, int i) { return i >= 0 && i < ON_PAGE[page] ? PAGES[page][i] : PAUSE_NOTHING; }

/* the button up or down from one: in the next row (round from the last to the first), on its side */
static int beside(int page, int sel, int way)
{
    const int n = ON_PAGE[page];
    int i = sel;
    do
        i = (i + way + n) % n;
    while (PLACE[page][i][1] == PLACE[page][sel][1] && i != sel);
    const int side = PLACE[page][sel][0] >= SCREEN_W / 2;
    for (int k = 0; k < n; k++)
        if (PLACE[page][k][1] == PLACE[page][i][1] && (PLACE[page][k][0] >= SCREEN_W / 2) == side)
            return k;
    return i;
}

int pause_key(Pause *p, int key)
{
    const int n = ON_PAGE[p->page], pick = pause_button(p->page, p->sel);
    const int moves = key == TK_UP || key == TK_DOWN || key == TK_LEFT || key == TK_RIGHT;
    if (key == TK_UP || key == TK_DOWN)
        p->sel = beside(p->page, p->sel, key == TK_UP ? -1 : 1);
    else if (key == TK_LEFT || key == TK_RIGHT)
        p->sel = (p->sel + (key == TK_LEFT ? n - 1 : 1)) % n;
    else if (p->page && (key == TK_BACK || (key == TK_OK && pick == PAUSE_DONE))) {
        p->page = 0, p->sel = 2, p->message = 0;      /* back on Options */
        return PAUSE_TURNED;
    } else if (key == TK_BACK) {
        return PAUSE_RESUME;
    } else if (key == TK_OK && pick == PAUSE_OPTIONS) {
        p->page = 1, p->sel = 0, p->message = 0;
        return PAUSE_TURNED;
    } else if (key == TK_OK) {
        return pick;
    }
    if (moves)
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
    ui_centred(fb, p->page ? "Options" : "Game Menu", SCREEN_W / 2, 40, UI_WHITE);
    /* where you are in the game: the mode, the time of day, the realm */
    char line[64], num[12];
    int k = 0;
    line[0] = 0;
    add(line, &k, g->mode == MODE_CREATIVE ? "Creative" : "Survival");
    if (!g->clock_off) {
        const unsigned s = g->day_ms / 1000u;
        add(line, &k, "   ");
        const int at = k;
        add(line, &k, day_part(g->day_ms));
        if (line[at] >= 'a' && line[at] <= 'z')
            line[at] = (char)(line[at] - 32);
        add(line, &k, " ");
        add(line, &k, fmt_int(num, (int)(s / 60)));
        add(line, &k, s % 60 < 10 ? ":0" : ":");
        add(line, &k, fmt_int(num, (int)(s % 60)));
    }
    if (g->world.realm == REALM_HOLLOW)
        add(line, &k, "   In the Netherglow");
    if (g->world.realm == REALM_DEEPS)
        add(line, &k, "   In the Deeps");
    if (g->world.realm == REALM_EMBER)
        add(line, &k, "   In the Ember");
    if (g->world.realm == REALM_END)
        add(line, &k, "   At the World's End");
    ui_centred(fb, line, SCREEN_W / 2, 206, UI_GREY);

    for (int i = 0; i < ON_PAGE[p->page]; i++) {
        const char *s = "";
        switch (PAGES[p->page][i]) {
        case PAUSE_RESUME: s = "Back to Game"; break;
        case PAUSE_SAVE: s = p->message ? p->message : "Save World"; break;
        case PAUSE_OPTIONS: s = "Options..."; break;
        case PAUSE_QUIT: s = "Save and Quit"; break;
        case PAUSE_DETAIL: s = p->full_detail ? "Detail: Full" : "Detail: Half"; break;
        case PAUSE_SHADING: s = p->shading ? "Corner Shading: ON" : "Corner Shading: OFF"; break;
        case PAUSE_SWAY: s = player_bob ? "View Bobbing: ON" : "View Bobbing: OFF"; break;
        case PAUSE_VIEW:
            s = g->view == CAM_BEHIND ? "Camera: Behind" : g->view == CAM_FRONT ? "Camera: In Front" : "Camera: Eyes";
            break;
        case PAUSE_POSITION: s = g->show_info ? "Position: ON" : "Position: OFF"; break;
        case PAUSE_MONSTERS:
            s = g->mode == MODE_CREATIVE ? "Monsters: None" : g->peaceful ? "Monsters: OFF" : "Monsters: ON";
            break;
        case PAUSE_DONE: s = "Done"; break;
        }
        const int16_t *const at = PLACE[p->page][i];
        ui_button(fb, at[0], at[1], at[2], 20, s, p->sel == i);
    }
    ui_centred(fb, p->page ? "Enter: change    Esc: back" : "Enter: choose    Esc: back to the game", SCREEN_W / 2, 224, UI_WHITE);
}
