#include "pause.h"
#include "ui.h"

#define PAGES_N 3
static const uint8_t PAGES[PAGES_N][9] = {
    {PAUSE_RESUME, PAUSE_SAVE, PAUSE_OPTIONS, PAUSE_DEEDS, PAUSE_QUIT},
    {PAUSE_DETAIL, PAUSE_SHADING, PAUSE_SWAY, PAUSE_VIEW, PAUSE_POSITION, PAUSE_DIFFICULTY, PAUSE_MOTES, PAUSE_WIND, PAUSE_DONE},
    {PAUSE_DONE}};
static const int8_t ON_PAGE[PAGES_N] = {5, 9, 1};

/* where each stands: x, y, how wide (they are 20 high) */
static const int16_t PLACE[PAGES_N][9][3] = {
    {{60, 72, 200}, {60, 96, 98}, {162, 96, 98}, {60, 120, 200}, {60, 144, 200}},
    {{5, 60, 150}, {165, 60, 150}, {5, 84, 150}, {165, 84, 150}, {5, 108, 150}, {165, 108, 150}, {5, 132, 150}, {165, 132, 150}, {60, 160, 200}},
    {{60, 201, 200}}};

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
    if (p->page == 2 && moves)
        p->group = (p->group + (key == TK_UP || key == TK_LEFT ? DEED_GROUPS - 1 : 1)) % DEED_GROUPS;
    else if (key == TK_UP || key == TK_DOWN)
        p->sel = beside(p->page, p->sel, key == TK_UP ? -1 : 1);
    else if (key == TK_LEFT || key == TK_RIGHT)
        p->sel = (p->sel + (key == TK_LEFT ? n - 1 : 1)) % n;
    else if (p->page && (key == TK_BACK || (key == TK_OK && pick == PAUSE_DONE))) {
        p->sel = p->page == 1 ? 2 : 3, p->page = 0, p->message = 0;      /* back on Options, or Advancements */
        return PAUSE_TURNED;
    } else if (key == TK_BACK) {
        return PAUSE_RESUME;
    } else if (key == TK_OK && pick == PAUSE_OPTIONS) {
        p->page = 1, p->sel = 0, p->message = 0;
        return PAUSE_TURNED;
    } else if (key == TK_OK && pick == PAUSE_DEEDS) {
        p->page = 2, p->sel = 0, p->message = 0;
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

/* a group of the advancements: what they are, and what is still to do for them */
static void deeds_page(uint16_t *fb, const Pause *p, const Game *g)
{
    char line[64], num[12];
    int k = 0, here = 0;
    const int first = p->group * DEED_ROWS;
    for (int i = 0; i < DEED_ROWS; i++)
        here += deed_done(g, first + i);
    draw_fill(fb, 20, 8, 280, 190, UI_GREY), draw_fill(fb, 21, 9, 278, 188, RGB(24, 24, 28)), draw_fill(fb, 21, 26, 278, 1, UI_GREY);
    line[0] = 0;
    add(line, &k, "<  "), add(line, &k, deed_group(p->group)), add(line, &k, "  >");
    ui_text(fb, line, 28, 14, UI_HINT);
    k = 0;
    add(line, &k, fmt_int(num, here)), add(line, &k, " of "), add(line, &k, fmt_int(num, DEED_ROWS));
    add(line, &k, "   all: "), add(line, &k, fmt_int(num, deeds_done(g))), add(line, &k, " of "), add(line, &k, fmt_int(num, DEEDS));
    ui_text(fb, line, 292 - draw_text_width(line, 1), 14, UI_GREY);
    for (int i = 0; i < DEED_ROWS; i++) {
        const int d = first + i, y = 29 + i * 21, done = deed_done(g, d);
        draw_item(fb, deed_item(d), 27, y + 2);
        if (!done)
            draw_dim(fb, 27, y + 2, 16, 16), draw_dim(fb, 27, y + 2, 16, 16);
        ui_text(fb, deed_name(d), 50, y + 1, done ? UI_GOOD : UI_WHITE);
        ui_text(fb, deed_tells(d), 50, y + 11, UI_GREY);
    }
    ui_button(fb, 60, 201, 200, 20, "Done", 1);
    ui_centred(fb, "Arrows: the next group    Esc: back", SCREEN_W / 2, 226, UI_WHITE);
}

void pause_draw(uint16_t *fb, const Pause *p, const Game *g)
{
    if (p->page == 2) {
        deeds_page(fb, p, g);
        return;
    }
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
    if (p->page) {                      /* the world's name and seed: to make another like it */
        k = 0;
        add(line, &k, g->name), add(line, &k, *g->name ? "   Seed: " : "Seed: ");
        for (uint32_t v = g->world.seed, ten = 1000000000u, on = 0; ten; ten /= 10)
            if ((on |= v / ten % 10 || ten == 1))
                line[k++] = (char)('0' + v / ten % 10);
        line[k] = 0;
        ui_centred(fb, line, SCREEN_W / 2, 186, UI_GREY);
    }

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
        case PAUSE_DIFFICULTY:
            k = 0, add(line, &k, "Difficulty: "), add(line, &k, DIFFICULTY_NAMES[g->difficulty]);
            s = line;
            break;
        case PAUSE_DEEDS: s = "Advancements"; break;
        case PAUSE_WIND: s = render_wind ? "Swaying Plants: ON" : "Swaying Plants: OFF"; break;
        case PAUSE_MOTES: s = motes_level > 1 ? "Particles: All" : motes_level ? "Particles: Few" : "Particles: Off"; break;
        case PAUSE_DONE: s = "Done"; break;
        }
        const int16_t *const at = PLACE[p->page][i];
        ui_button(fb, at[0], at[1], at[2], 20, s, p->sel == i);
    }
    ui_centred(fb, p->page ? "Enter: change    Esc: back" : "Enter: choose    Esc: back to the game", SCREEN_W / 2, 224, UI_WHITE);
}
