#include "title.h"
#include "assets.h"
#include "fixed.h"
#include "game.h"
#include "ui.h"
#include "version.h"

/* what can be picked, stage by stage */
enum { IT_CONTINUE, IT_WORLDS, IT_NEW, IT_QUIT, IT_BACK, IT_PLAY, IT_RENAME, IT_COPY, IT_DELETE, IT_SURE,
       IT_NAME, IT_SEED, IT_MODE, IT_HARD, IT_DIE, IT_DONE, IT_CREATE, IT_WORLD };      /* (+ the world's place) */
typedef struct { uint8_t what[8]; int16_t x[8], y[8], w[8], h[8]; int n; } Items;

static void put(Items *l, int what, int x, int y, int w, int h)
{
    l->what[l->n] = (uint8_t)what, l->x[l->n] = (int16_t)x, l->y[l->n] = (int16_t)y, l->w[l->n] = (int16_t)w, l->h[l->n++] = (int16_t)h;
}

static int worlds_of(const Title *t, int state)       /* how many; WORLD_NONE: any but none */
{
    int n = 0;
    for (int i = 0; i < TITLE_WORLDS; i++)
        n += state ? t->w[i].state == state : t->w[i].state != WORLD_NONE;
    return n;
}

static int last_played(const Title *t)
{
    int at = -1;
    for (int i = 0; i < TITLE_WORLDS; i++)
        if (t->w[i].state == WORLD_FINE && (at < 0 || t->w[i].played > t->w[at].played))
            at = i;
    return at;
}

static Items items(const Title *t)
{
    Items l = {.n = 0};
    int y;
    switch (t->stage) {
    case STAGE_MAIN:
        y = 100;
        if (worlds_of(t, WORLD_FINE))
            put(&l, IT_CONTINUE, 60, y, 200, 20), y += 36;
        else if (worlds_of(t, WORLD_DAMAGED))
            y += 34;
        put(&l, worlds_of(t, 0) ? IT_WORLDS : IT_NEW, 60, y, 200, 20);
        put(&l, IT_QUIT, 60, y + 24, 200, 20);
        break;
    case STAGE_LIST:
        y = 38;
        for (int i = 0; i < TITLE_WORLDS; i++)
            if (t->w[i].state != WORLD_NONE)
                put(&l, IT_WORLD + i, 20, y, 280, 26), y += 28;
        y = 182;
        if (worlds_of(t, 0) < TITLE_WORLDS)
            put(&l, IT_NEW, 20, y, 138, 20), put(&l, IT_BACK, 162, y, 138, 20);
        else
            put(&l, IT_BACK, 60, y, 200, 20);
        break;
    case STAGE_WORLD:
        y = 76;
        if (t->w[t->at].state == WORLD_FINE) {
            put(&l, IT_PLAY, 60, y, 200, 20), put(&l, IT_RENAME, 60, y + 24, 200, 20), put(&l, IT_COPY, 60, y + 48, 200, 20);
            y += 72;
        }
        put(&l, IT_DELETE, 60, y, 200, 20), put(&l, IT_BACK, 60, y + 24, 200, 20);
        break;
    case STAGE_NAME:
        put(&l, IT_NAME, 60, 84, 200, 18), put(&l, IT_DONE, 60, 116, 98, 20), put(&l, IT_BACK, 162, 116, 98, 20);
        break;
    case STAGE_NEW:
        put(&l, IT_NAME, 96, 42, 184, 18), put(&l, IT_SEED, 96, 64, 184, 18);
        put(&l, IT_MODE, 40, 90, 240, 20), put(&l, IT_HARD, 40, 112, 240, 20), put(&l, IT_DIE, 40, 134, 240, 20);
        put(&l, IT_CREATE, 40, 180, 118, 20), put(&l, IT_BACK, 162, 180, 118, 20);
        break;
    default:
        put(&l, IT_SURE, 60, 116, 200, 20), put(&l, IT_BACK, 60, 140, 200, 20);
    }
    return l;
}

int title_at(const Title *t, int x, int y)
{
    const Items l = items(t);
    for (int i = 0; i < l.n; i++)
        if (x >= l.x[i] && x < l.x[i] + l.w[i] && y >= l.y[i] && y < l.y[i] + l.h[i])
            return i;
    return -1;
}

static int picked(const Title *t)
{
    const Items l = items(t);
    return t->sel >= 0 && t->sel < l.n ? l.what[t->sel] : IT_BACK;
}

int title_typing(const Title *t) { return picked(t) == IT_NAME || picked(t) == IT_SEED; }

/* to a stage, with that picked (or the first of it) */
static void go(Title *t, int stage, int what)
{
    t->stage = stage, t->sel = 0;
    const Items l = items(t);
    for (int i = 0; i < l.n; i++)
        if (l.what[i] == what)
            t->sel = i;
}

static void copy(char *to, const char *from)
{
    int i = 0;
    for (; from[i] && i < TITLE_LETTERS; i++)
        to[i] = from[i];
    for (; i <= TITLE_LETTERS; i++)
        to[i] = 0;
}

static void new_world(Title *t)
{
    static const char *const NAMES[TITLE_WORLDS] = {"World 1", "World 2", "World 3", "World 4", "World 5"};
    t->at = 0;
    while (t->at < TITLE_WORLDS - 1 && t->w[t->at].state != WORLD_NONE)
        t->at++;
    copy(t->name, NAMES[t->at]), copy(t->seed, "");
    t->mode = MODE_SURVIVAL, t->difficulty = NORMAL, t->drops_all = 1;
    go(t, STAGE_NEW, IT_CREATE);
}

void title_looked(Title *t)
{
    if (t->stage == STAGE_NAME || t->stage == STAGE_DELETE || t->stage == STAGE_WORLD || t->stage == STAGE_LIST) {
        if (t->w[t->at].state == WORLD_NONE)
            t->at = last_played(t) < 0 ? 0 : last_played(t);
        if (worlds_of(t, 0))
            go(t, STAGE_LIST, IT_WORLD + t->at);
        else
            go(t, STAGE_MAIN, IT_NEW);
    }
}

static int back(Title *t)
{
    switch (t->stage) {
    case STAGE_MAIN: return TITLE_QUIT;
    case STAGE_LIST: go(t, STAGE_MAIN, IT_WORLDS); break;
    case STAGE_WORLD: go(t, STAGE_LIST, IT_WORLD + t->at); break;
    case STAGE_NAME: go(t, STAGE_WORLD, IT_RENAME); break;
    case STAGE_DELETE: go(t, STAGE_WORLD, IT_DELETE); break;
    default: go(t, worlds_of(t, 0) ? STAGE_LIST : STAGE_MAIN, IT_NEW);
    }
    return 0;
}

int title_key(Title *t, int key, int letter)
{
    const Items l = items(t);
    const int what = picked(t);
    if (!key && !letter)
        return 0;
    t->say = 0;
    if (letter && title_typing(t)) {
        char *const s = what == IT_NAME ? t->name : t->seed;
        int n = 0;
        while (s[n])
            n++;
        if (letter == '\b' && n)
            s[n - 1] = 0;
        else if (letter >= ' ' && letter <= '~' && n < TITLE_LETTERS && (n || letter != ' '))
            s[n] = (char)letter, s[n + 1] = 0;
        return 0;
    }
    if (key == TK_UP || key == TK_DOWN) {
        /* the next row; two side by side are one */
        int i = t->sel;
        const int way = key == TK_UP ? -1 : 1;
        do
            i += way;
        while (i > 0 && i < l.n && l.y[i] == l.y[t->sel]);
        if (i >= 0 && i < l.n && l.y[i] != l.y[t->sel])
            t->sel = i > 0 && l.y[i - 1] == l.y[i] ? i - 1 : i;
        return 0;
    }
    const int side = key == TK_LEFT ? t->sel - 1 : key == TK_RIGHT ? t->sel + 1 : -1;
    if (side >= 0 && side < l.n && l.y[side] == l.y[t->sel])
        t->sel = side;
    if (key == TK_LEFT || key == TK_RIGHT || key == TK_OK) {
        const int on = key == TK_LEFT ? -1 : 1;
        if (what == IT_MODE)
            t->mode = !t->mode;
        else if (what == IT_HARD)
            t->difficulty = (t->difficulty + on + DIFFICULTIES) % DIFFICULTIES;
        else if (what == IT_DIE)
            t->drops_all = !t->drops_all;
    }
    if (key == TK_BACK)
        return back(t);
    if (key != TK_OK)
        return 0;
    switch (what) {
    case IT_CONTINUE: t->at = last_played(t); return TITLE_PLAY;
    case IT_WORLDS: go(t, STAGE_LIST, IT_WORLD + (last_played(t) < 0 ? 0 : last_played(t))); break;
    case IT_NEW: new_world(t); break;
    case IT_QUIT: return TITLE_QUIT;
    case IT_BACK: return back(t);
    case IT_PLAY: return TITLE_PLAY;
    case IT_RENAME: copy(t->name, t->w[t->at].name), go(t, STAGE_NAME, IT_NAME); break;
    case IT_COPY:
        if (worlds_of(t, 0) < TITLE_WORLDS)
            return TITLE_COPY;
        t->say = "There are five worlds already.";
        break;
    case IT_DELETE: go(t, STAGE_DELETE, IT_BACK); break;
    case IT_SURE: return TITLE_DELETE;
    case IT_NAME: t->sel++; break;
    case IT_SEED: t->sel++; break;
    case IT_DONE:
        if (t->name[0])
            return TITLE_RENAME;
        t->say = "It needs a name.";
        break;
    case IT_CREATE:
        if (t->name[0])
            return TITLE_NEW;
        t->say = "It needs a name.";
        break;
    default:
        if (what >= IT_WORLD)
            t->at = what - IT_WORLD, go(t, STAGE_WORLD, t->w[what - IT_WORLD].state == WORLD_FINE ? IT_PLAY : IT_BACK);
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

static void add(char *to, int *k, const char *s)
{
    while (*s)
        to[(*k)++] = *s++;
    to[*k] = 0;
}

/* "Survival, Normal, day 12", and in the list its size too */
static void about(char *to, const TitleWorld *w, int size)
{
    char num[12];
    int k = 0;
    add(to, &k, w->mode == MODE_CREATIVE ? "Creative" : "Survival");
    if (w->mode != MODE_CREATIVE)
        add(to, &k, ", "), add(to, &k, DIFFICULTY_NAMES[w->difficulty]);
    add(to, &k, ", day "), add(to, &k, fmt_int(num, (int)(w->day > 999999 ? 999999 : w->day)));
    if (size)
        add(to, &k, ", "), add(to, &k, fmt_int(num, (int)((w->bytes + 1023) / 1024))), add(to, &k, " KB");
}

static void field(uint16_t *fb, const char *s, int x, int y, int w, int h, int on)
{
    char line[TITLE_LETTERS + 2];
    int k = 0;
    draw_fill(fb, x, y, w, h, on ? UI_WHITE : RGB(160, 160, 160)), draw_fill(fb, x + 1, y + 1, w - 2, h - 2, 0);
    add(line, &k, s);
    if (on)
        add(line, &k, "_");
    ui_text(fb, line, x + 5, y + (h - 8) / 2, UI_WHITE);
}

void title_draw(uint16_t *fb, const Title *t)
{
    const Items l = items(t);
    const TitleWorld *const w = &t->w[t->at];
    char line[64];
    const char *const HEADS[STAGES] = {"", "Select World", w->name, "Rename World", "Create New World", "Delete this world?"};
    if (t->stage == STAGE_MAIN) {
        const int last = last_played(t);
        const int damaged = last < 0 && worlds_of(t, WORLD_DAMAGED);
        backdrop(fb, t->picture);
        name(fb, 24);
        if (!damaged)
            splash(fb, t->splash);
        if (last >= 0) {
            int k = 0;
            add(line, &k, t->w[last].name), add(line, &k, ", day "), add(line, &k, fmt_int(line + 40, (int)(t->w[last].day > 999999 ? 999999 : t->w[last].day)));
            const int wide = draw_text_width(line, 1) + 8;
            draw_dim(fb, (SCREEN_W - wide) / 2, 121, wide, 11);
            centred(fb, line, 123, UI_WHITE);
        } else if (damaged) {
            ui_tip(fb, 28, 96, 264, 30);
            centred(fb, "Your saved world couldn't be read", 102, UI_BAD);
            centred(fb, "It is left as it is. You can start another.", 113, UI_WHITE);
        }
        ui_text(fb, "Terrane " TERRANE_VERSION, 2, SCREEN_H - 10, UI_WHITE);
        ui_text(fb, "Enter: choose", SCREEN_W - 2 - draw_text_width("Enter: choose", 1), SCREEN_H - 10, UI_WHITE);
    } else {
        page(fb, HEADS[t->stage], title_typing(t) ? "Type, then Enter    Esc: back" : t->stage == STAGE_NEW ? "Enter: change    Esc: back" : "Enter: choose    Esc: back");
    }
    if (t->stage == STAGE_WORLD) {
        if (w->state == WORLD_DAMAGED)
            centred(fb, "This one couldn't be read.", 52, UI_BAD);
        else
            about(line, w, 1), centred(fb, line, 52, UI_GREY);
    } else if (t->stage == STAGE_DELETE) {
        centred(fb, w->name, 56, UI_WHITE);
        centred(fb, "One copy is kept as terrane_world_old,", 76, UI_GREY);
        centred(fb, "in place of the one deleted before.", 88, UI_GREY);
    } else if (t->stage == STAGE_NAME) {
        centred(fb, "Its new name:", 66, UI_GREY);
    } else if (t->stage == STAGE_NEW) {
        ui_text(fb, "Name", 40, 47, UI_GREY), ui_text(fb, "Seed", 40, 69, UI_GREY);
        if (!t->say)
            centred(fb, picked(t) == IT_SEED ? "Letters or a number. Empty: any world."
                        : picked(t) == IT_MODE ? t->mode == MODE_CREATIVE ? "Every block, no end of them, no danger." : "Gather, craft, eat. Monsters come at night."
                        : picked(t) == IT_HARD ? "It can be changed later, in the options."
                        : picked(t) == IT_DIE ? t->drops_all ? "They lie there for five minutes." : "You wake up with everything in your bag." : "", 162, UI_GREY);
    }
    if (t->say)
        centred(fb, t->say, t->stage == STAGE_NEW ? 162 : t->stage == STAGE_LIST ? 26 : 194, UI_HINT);
    for (int i = 0; i < l.n; i++) {
        const int on = i == t->sel, x = l.x[i], y = l.y[i];
        const char *s = "";
        switch (l.what[i]) {
        case IT_CONTINUE: s = "Continue"; break;
        case IT_WORLDS: s = "Worlds"; break;
        case IT_NEW: s = t->stage == STAGE_LIST ? "Create New World" : "New World"; break;
        case IT_QUIT: s = "Quit Game"; break;
        case IT_BACK: s = t->stage == STAGE_LIST || t->stage == STAGE_WORLD ? "Back" : "Cancel"; break;
        case IT_PLAY: s = "Play"; break;
        case IT_RENAME: s = "Rename"; break;
        case IT_COPY: s = "Copy"; break;
        case IT_DELETE: s = "Delete"; break;
        case IT_SURE: s = "Delete World"; break;
        case IT_DONE: s = "Done"; break;
        case IT_CREATE: s = "Create World"; break;
        case IT_MODE: s = t->mode == MODE_CREATIVE ? "Game Mode: Creative" : "Game Mode: Survival"; break;
        case IT_DIE: s = t->drops_all ? "When You Die: Drop Things" : "When You Die: Keep Things"; break;
        case IT_HARD: {
            int k = 0;
            add(line, &k, "Difficulty: "), add(line, &k, DIFFICULTY_NAMES[t->difficulty]);
            s = line;
            break;
        }
        case IT_NAME: case IT_SEED:
            field(fb, l.what[i] == IT_NAME ? t->name : t->seed, x, y, l.w[i], l.h[i], on);
            continue;
        default: {
            const TitleWorld *const v = &t->w[l.what[i] - IT_WORLD];
            draw_fill(fb, x, y, l.w[i], l.h[i], on ? UI_WHITE : RGB(40, 40, 40)), draw_fill(fb, x + 1, y + 1, l.w[i] - 2, l.h[i] - 2, RGB(18, 18, 18));
            ui_text(fb, v->name, x + 6, y + 4, on ? UI_HINT : UI_WHITE);
            if (v->state == WORLD_DAMAGED)
                ui_text(fb, "couldn't be read", x + 6, y + 15, UI_BAD);
            else
                about(line, v, 1), ui_text(fb, line, x + 6, y + 15, UI_GREY);
            continue;
        }
        }
        ui_button(fb, x, y, l.w[i], l.h[i], s, on);
    }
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
