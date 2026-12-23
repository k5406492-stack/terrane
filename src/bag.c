#include "bag.h"
#include "ui.h"
#include <string.h>

/* the survival screen's parts */
#define BOOK_X 12
#define BOOK_COLS 5
#define MAIN_X 132
#define TOP_Y 4
#define PANEL_H 170
#define CELLS_Y (TOP_Y + 20)
#define GRID_X (MAIN_X + 24)
#define RESULT_X (MAIN_X + 128)
#define RESULT_SIZE 28
#define RESULT_Y (CELLS_Y + 16)
#define BAG_Y (CELLS_Y + 78)
#define INFO_Y 178
#define INFO_H 58
/* a chest's: it and the bag, one over the other */
#define CHEST_X 72
#define CHEST_Y 2
#define CHEST_BAG_Y 88
#define CHEST_W (8 * UI_CELL + 16)
#define CHEST_H 85
/* creative's */
#define ALL_COLS 12
#define ALL_X 40
#define ALL_Y 34

int bag_creative_blocks(uint8_t *out)
{
    int n = 0;
    for (int b = B_AIR + 1; b < B_COUNT; b++)
        if (item_valid(b))
            out[n++] = (uint8_t)b;
    return n;
}

/* the bag's boxes on screen (row 0-1 the backpack, row 2 the hotbar) to a bag slot */
static int cell_slot(int cell) { return cell < 16 ? 8 + cell : cell - 16; }

/* the slot (g->bag_held's numbers) under the cursor, -1 for a recipe or the result */
static int cursor_slot(int cur)
{
    return cur >= BAG_AT_SLOTS && cur < BAG_AT_GRID ? cell_slot(cur - BAG_AT_SLOTS)
         : cur >= BAG_AT_GRID && cur < BAG_AT_RESULT ? BAG_SLOTS + cur - BAG_AT_GRID
         : cur >= BAG_AT_CHEST ? BAG_SLOTS + GRID_CELLS + cur - BAG_AT_CHEST : -1;
}

static Slot *slot_at(Game *g, int s)
{
    return s < BAG_SLOTS ? &g->inv[s] : s < BAG_SLOTS + GRID_CELLS ? &g->grid[s - BAG_SLOTS]
         : &g->chests.all[g->chest].s[s - BAG_SLOTS - GRID_CELLS];
}

/* is there such a box on the screen (chest: that of an open chest)? */
static int is_box(int chest, int cur)
{
    return cur >= BAG_AT_SLOTS && cur < BAG_AT_GRID ? 1
         : chest ? cur >= BAG_AT_CHEST && cur < BAG_AT_END
                 : cur < RECIPE_COUNT || (cur >= BAG_AT_GRID && cur < BAG_AT_CHEST);
}

/* a box's top left and size */
static int box_at(int chest, int cur, int *x, int *y)
{
    if (chest) {
        const int in_bag = cur < BAG_AT_GRID, c = cur - (in_bag ? BAG_AT_SLOTS : BAG_AT_CHEST);
        *x = CHEST_X + 8 + c % 8 * UI_CELL;
        *y = (in_bag ? CHEST_BAG_Y : CHEST_Y) + 20 + c / 8 * UI_CELL + (in_bag && c >= 16 ? 4 : 0);
    } else if (cur < BAG_AT_SLOTS) {
        *x = BOOK_X + 8 + cur % BOOK_COLS * UI_CELL, *y = CELLS_Y + cur / BOOK_COLS * UI_CELL;
    } else if (cur < BAG_AT_GRID) {
        const int c = cur - BAG_AT_SLOTS;
        *x = MAIN_X + 8 + c % 8 * UI_CELL, *y = BAG_Y + c / 8 * UI_CELL + (c >= 16 ? 4 : 0);
    } else if (cur < BAG_AT_RESULT) {
        const int c = cur - BAG_AT_GRID;
        *x = GRID_X + c % 3 * UI_CELL, *y = CELLS_Y + c / 3 * UI_CELL;
    } else {
        *x = RESULT_X, *y = RESULT_Y;
        return RESULT_SIZE;
    }
    return UI_CELL;
}

/* the nearest box that way (dx, dy: one of them -1 or 1), or where it is if there's none */
static int move_cursor(int chest, int cur, int dx, int dy)
{
    int x0, y0, best = cur, best_far = 1 << 20;
    const int s0 = box_at(chest, cur, &x0, &y0);
    x0 += s0 / 2, y0 += s0 / 2;
    for (int c = 0; c < BAG_AT_END; c++) {
        if (!is_box(chest, c))
            continue;
        int x, y;
        const int s = box_at(chest, c, &x, &y);
        x += s / 2 - x0, y += s / 2 - y0;
        const int along = dx ? x * dx : y * dy, across = dx ? y : x;
        /* along the way first: a box off to the side counts as much further */
        const int far = along + 4 * (across < 0 ? -across : across);
        if (along > UI_CELL / 2 && far < best_far)
            best = c, best_far = far;
    }
    return best;
}

/* Put n of slot a on slot b: 0 if they can't lie together. */
static int put(Slot *a, Slot *b, int n)
{
    if (b->count && b->item != a->item)
        return 0;
    const int room = item_stack(a->item) - b->count;
    n = n < room ? n : room;
    n = n < a->count ? n : a->count;
    if (n <= 0)
        return 0;
    b->item = a->item, b->count = (uint8_t)(b->count + n);
    a->count = (uint8_t)(a->count - n);
    if (!a->count)
        a->item = 0;
    return n;
}

/* times on a stack: from the backpack to the hotbar or back, from the grid to the bag; with
 * a chest open, from the chest to the bag or back */
static void send_across(Game *g, int from)
{
    Slot *a = slot_at(g, from);
    if (g->chest >= 0) {
        Slot *to = from < BAG_SLOTS ? g->chests.all[g->chest].s : g->inv;
        const int left = inv_add(to, a->item, a->count);
        a->count = (uint8_t)left;
        if (left)
            game_note(g, from < BAG_SLOTS ? "THE CHEST IS FULL" : "YOUR BAG IS FULL");
        else
            a->item = 0;
        return;
    }
    const int lo = from < HOTBAR_SLOTS ? HOTBAR_SLOTS : 0;
    const int hi = from >= HOTBAR_SLOTS && from < BAG_SLOTS ? HOTBAR_SLOTS : BAG_SLOTS;
    for (int pass = 0; pass < 2; pass++)          /* onto the same thing first */
        for (int i = lo; i < hi && a->count; i++)
            if (!pass == !!g->inv[i].count)
                put(a, &g->inv[i], STACK_MAX);
}

static void append(char *buf, int *i, const char *s)
{
    while (*s && *i < 46)
        buf[(*i)++] = *s++;
    buf[*i] = 0;
}

static void note_made(Game *g, int n, int item)
{
    static char line[48];
    char num[12];
    int i = 0;
    append(line, &i, "MADE ");
    append(line, &i, fmt_int(num, n));
    append(line, &i, " ");
    append(line, &i, item_name(item));
    game_note(g, line);
}

/* make a recipe from the book: one, or (all) as many as the things at hand allow, up to a
 * stack; only one makes missing parts too, or all your wood could end up as sticks */
static void make_from_book(Game *g, const Recipe *r, int all)
{
    Slot *inv = g->inv;
    grid_return(inv, g->grid);
    int n = 0;
    if (all)
        while (n + r->count <= item_stack(r->item) && recipe_make(inv, r) == 0)
            n += r->count;
    if (!n && recipe_make_all_parts(inv, r) == 0)
        n = r->count;
    if (n)
        note_made(g, n, r->item);
    else
        game_note(g, inv_room(inv, r->item) < r->count ? "YOUR BAG IS FULL" : "NOT ENOUGH TO MAKE THAT");
}

static void make_from_grid(Game *g, int all)
{
    const int q = grid_match(g->grid);
    if (q < 0)
        return;
    int n = 0, rc;
    do {
        rc = grid_make(g->inv, g->grid);
        n += rc == 0 ? RECIPES[q].count : 0;
    } while (all && rc == 0 && grid_match(g->grid) == q && n + RECIPES[q].count <= item_stack(RECIPES[q].item));
    if (n)
        note_made(g, n, RECIPES[q].item);
    else
        game_note(g, "YOUR BAG IS FULL");
}

static void survival_update(Game *g, const Input *in)
{
    if (in->nav_x)
        g->bag_cur = move_cursor(g->chest >= 0, g->bag_cur, in->nav_x, 0);
    if (in->nav_y)
        g->bag_cur = move_cursor(g->chest >= 0, g->bag_cur, 0, in->nav_y);
    const int c = g->bag_cur, s = cursor_slot(c), times = in->block_delta > 0;
    const int one = in->hotbar_delta > 0, half = in->block_delta < 0;
    if (s < 0) {
        if (in->ok || times) {
            g->bag_held = -1;
            if (c < RECIPE_COUNT)
                make_from_book(g, &RECIPES[c], times);
            else
                make_from_grid(g, times);
        }
        return;
    }
    if (g->bag_held < 0) {
        if (in->ok && slot_at(g, s)->count)
            g->bag_held = s;
        else if (times && slot_at(g, s)->count)
            send_across(g, s);
        return;
    }
    Slot *a = slot_at(g, g->bag_held), *b = slot_at(g, s);
    if (g->bag_held == s) {
        if (in->ok)
            g->bag_held = -1;
        return;
    }
    if (one || half) {
        put(a, b, one ? 1 : (a->count + 1) / 2);
    } else if (in->ok) {
        if (!put(a, b, STACK_MAX)) {              /* different things: they change places */
            const Slot t = *a;
            *a = *b, *b = t;
        }
        g->bag_held = -1;
    }
    if (g->bag_held >= 0 && !a->count)
        g->bag_held = -1;
}

static void creative_update(Game *g, const Input *in)
{
    uint8_t list[B_COUNT];
    const int n = bag_creative_blocks(list);
    int c = g->bag_cur + in->nav_x + in->nav_y * ALL_COLS;
    if (c < 0 || c >= n)
        c = in->nav_y > 0 ? n - 1 : in->nav_y < 0 ? 0 : g->bag_cur;
    g->bag_cur = c < n ? c : n - 1;
    g->slot = (g->slot + in->hotbar_delta + HOTBAR_SLOTS) % HOTBAR_SLOTS;
    if (in->ok) {
        g->inv[g->slot].item = list[g->bag_cur], g->inv[g->slot].count = 1;
        bag_close(g);
        g->name_ms = 1500;
    }
}

void bag_update(Game *g, const Input *in)
{
    if (g->chest >= 0) {
        Slot was[CHEST_SLOTS];
        memcpy(was, g->chests.all[g->chest].s, sizeof was);
        survival_update(g, in);
        g->chest_moved |= memcmp(was, g->chests.all[g->chest].s, sizeof was) != 0;
    } else if (g->mode == MODE_CREATIVE)
        creative_update(g, in);
    else
        survival_update(g, in);
}

void bag_close(Game *g)
{
    grid_return(g->inv, g->grid);
    if (g->chest >= 0) {
        if (g->chest_moved)
            g->changes++;               /* worth saving */
        else if (g->chest_new)
            chests_drop(&g->chests, g->chest);      /* only looked at: as it was made */
        g->chest = -1, g->bag_cur = 0;
    }
    g->bag_open = 0, g->bag_held = -1, g->bag_drawn = 0;
}

uint32_t bag_key(const Game *g)
{
    uint32_t h = 2166136261u;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    MIX(g->mode), MIX(g->bag_cur), MIX(g->bag_held), MIX(g->slot);
    MIX(g->note_ms > 0 && g->note ? (uint32_t)(uintptr_t)g->note : 0);
    for (int i = 0; i < BAG_SLOTS; i++)
        MIX(g->inv[i].item), MIX(g->inv[i].count);
    for (int i = 0; i < GRID_CELLS; i++)
        MIX(g->grid[i].item), MIX(g->grid[i].count);
    MIX(g->chest);
    if (g->chest >= 0)
        for (int i = 0; i < CHEST_SLOTS; i++)
            MIX(g->chests.all[g->chest].s[i].item), MIX(g->chests.all[g->chest].s[i].count);
#undef MIX
    return h;
}

static void slot_things(uint16_t *fb, const Slot *s, int x, int y)
{
    if (!s->count)
        return;
    draw_item(fb, s->item, x + 2, y + 2);
    if (s->count > 1)
        game_draw_count(fb, s->count, x, y);
}

/* what to show for an ingredient: any log is the kind you have, or the plain one */
static int shown_as(const Slot *inv, int want)
{
    if (want < RG_ANY_LOG)
        return want;
    for (int i = 0; i < BAG_SLOTS; i++)
        if (inv[i].count) {
            const Slot one[BAG_SLOTS] = {inv[i]};
            if (inv_count(one, want))
                return inv[i].item;
        }
    return want == RG_ANY_LOG ? B_LOG : B_SAND;
}

/* the box under the recipes and the bag: what the cursor is on, and what the keys do */
static void info(const Game *g, uint16_t *fb, const Slot *all, const Recipe *r, int can)
{
    char line[48], num[12];
    int i = 0;
    ui_panel(fb, BOOK_X, INFO_Y, SCREEN_W - 2 * BOOK_X, INFO_H);
    const int x0 = BOOK_X + 8, y0 = INFO_Y + 7, s = cursor_slot(g->bag_cur);
    line[0] = 0;
    if (r) {
        if (r->count > 1)
            append(line, &i, fmt_int(num, r->count)), append(line, &i, " ");
        append(line, &i, item_name(r->item));
        ui_text(fb, line, x0, y0, UI_HINT);
        static const char *const state[3] = {"NOT ENOUGH YET", "MAKES THE PARTS FIRST", "READY"};
        static const uint16_t colour[3] = {UI_BAD, UI_HINT, RGB(170, 240, 170)};
        ui_text(fb, state[can], SCREEN_W - x0 - draw_text_width(state[can], 1), y0, colour[can]);
        for (int k = 0, x = x0; k < 3; k++) {     /* each ingredient: have / need */
            if (!r->need[k])
                continue;
            const int have = inv_count(all, r->need[k]);
            draw_item(fb, shown_as(all, r->need[k]), x, y0 + 11);
            i = 0;
            append(line, &i, fmt_int(num, have));
            append(line, &i, "/");
            append(line, &i, fmt_int(num, r->need_n[k]));
            append(line, &i, " ");
            append(line, &i, group_name(r->need[k]));
            ui_text(fb, line, x + 19, y0 + 16, have >= r->need_n[k] ? UI_WHITE : UI_BAD);
            x += 19 + draw_text_width(line, 1) + 10;
        }
    } else if (s >= 0) {
        const Slot *a = s < BAG_SLOTS ? &g->inv[s] : &g->grid[s - BAG_SLOTS];
        int level = 0;
        const int tool = a->count ? item_tool(a->item, &level) : TOOL_NONE;
        static const char *const use[4] = {"", "QUICKER AT ROCK AND ORE", "QUICKER AT WOOD",
                                           "QUICKER AT EARTH AND SAND"};
        ui_text(fb, a->count ? item_name(a->item) : s >= BAG_SLOTS ? "CRAFTING GRID" : "EMPTY", x0, y0, UI_HINT);
        ui_text(fb, tool ? use[tool] : s >= BAG_SLOTS ? "LAY THINGS OUT TO MAKE SOMETHING" : "", x0, y0 + 16, UI_WHITE);
    } else {
        ui_text(fb, "WHAT THE GRID MAKES", x0, y0, UI_HINT);
        ui_text(fb, "NOTHING IS LAID OUT YET", x0, y0 + 16, UI_WHITE);
    }
    if (g->note_ms > 0 && g->note)
        ui_text(fb, g->note, x0, y0 + 36, UI_WHITE);
    else
        ui_text(fb, s < 0 ? "ENTER: MAKE   *: MAKE MANY   TAB: CLOSE"
                    : g->bag_held >= 0 ? "ENTER: PUT ALL   +: ONE   %: HALF"
                                       : "ENTER: PICK UP   *: SEND ACROSS   TAB: CLOSE", x0, y0 + 36, UI_GREY);
}

static void survival_draw(Game *g, uint16_t *fb)
{
    int x, y;
    /* what can be made, the things lying in the grid counted too */
    Slot all[BAG_SLOTS], lying[GRID_CELLS];
    for (int i = 0; i < BAG_SLOTS; i++)
        all[i] = g->inv[i];
    int in_grid = 0;
    for (int i = 0; i < GRID_CELLS; i++)
        lying[i] = g->grid[i], in_grid += g->grid[i].count > 0;
    grid_return(all, lying);

    ui_panel(fb, BOOK_X, TOP_Y, 8 * 2 + BOOK_COLS * UI_CELL, PANEL_H);
    ui_text(fb, "RECIPES", BOOK_X + 8, TOP_Y + 8, UI_HINT);
    int can[RECIPES_MAX], ready = 0;
    for (int q = 0; q < RECIPE_COUNT; q++) {
        can[q] = recipe_can(all, &RECIPES[q]);
        ready += can[q] != CAN_NOT;
        static const uint16_t inside[3] = {UI_SLOT, RGB(126, 110, 62), RGB(66, 122, 84)};
        box_at(0, q, &x, &y);
        ui_slot(fb, x, y, UI_CELL, inside[can[q]]);
        draw_item(fb, RECIPES[q].item, x + 2, y + 2);
        if (can[q] == CAN_NOT)
            draw_dim(fb, x + 1, y + 1, UI_CELL - 2, UI_CELL - 2);
    }
    char num[12];                       /* how many can be made */
    fmt_int(num, ready);
    ui_text(fb, num, BOOK_X + 8 + BOOK_COLS * UI_CELL - draw_text_width(num, 1), TOP_Y + 8, ready ? UI_WHITE : UI_GREY);

    ui_panel(fb, MAIN_X, TOP_Y, SCREEN_W - 12 - MAIN_X, PANEL_H);
    ui_text(fb, "CRAFTING", MAIN_X + 8, TOP_Y + 8, UI_HINT);
    /* with nothing in the grid, the recipe picked shows how it lies there */
    const int match = grid_match(g->grid);
    const Recipe *const picked = g->bag_cur < RECIPE_COUNT ? &RECIPES[g->bag_cur] : 0;
    const int pattern = picked && !in_grid;
    uint8_t want[GRID_CELLS] = {0};
    if (pattern)
        recipe_layout(picked, want);
    for (int k = 0; k < GRID_CELLS; k++) {
        box_at(0, BAG_AT_GRID + k, &x, &y);
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        slot_things(fb, &g->grid[k], x, y);
        if (want[k]) {
            draw_item(fb, shown_as(all, want[k]), x + 2, y + 2);
            if (can[g->bag_cur] == CAN_NOT)
                draw_dim(fb, x + 1, y + 1, UI_CELL - 2, UI_CELL - 2);
        }
    }
    /* an arrow to what it makes */
    const int ay = RESULT_Y + RESULT_SIZE / 2, ax = GRID_X + 3 * UI_CELL + 10;
    draw_fill(fb, ax, ay - 2, 16, 4, UI_DARK);
    for (int k = 0; k < 8; k++)
        draw_fill(fb, ax + 14 + k, ay - 8 + k, 1, 16 - 2 * k, UI_DARK);
    ui_slot(fb, RESULT_X, RESULT_Y, RESULT_SIZE, match >= 0 ? RGB(66, 122, 84) : UI_SLOT);
    if (match >= 0 || pattern) {
        const Recipe *const r = match >= 0 ? &RECIPES[match] : picked;
        const Slot made = {r->item, r->count};
        slot_things(fb, &made, RESULT_X + 4, RESULT_Y + 4);
        if (match < 0 && can[g->bag_cur] == CAN_NOT)
            draw_dim(fb, RESULT_X + 1, RESULT_Y + 1, RESULT_SIZE - 2, RESULT_SIZE - 2);
    }

    for (int c = 0; c < BAG_SLOTS; c++) {
        box_at(0, BAG_AT_SLOTS + c, &x, &y);
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        slot_things(fb, &g->inv[cell_slot(c)], x, y);
    }
    ui_text(fb, "BAG", MAIN_X + 8, BAG_Y - 11, UI_HINT);

    const Recipe *const about = picked ? picked : g->bag_cur == BAG_AT_RESULT && match >= 0 ? &RECIPES[match] : 0;
    info(g, fb, all, about, picked ? can[g->bag_cur] : CAN_NOW);

    if (g->bag_held >= 0)                 /* where the stack picked up came from */
        for (int c = BAG_AT_SLOTS; c < BAG_AT_RESULT; c++)
            if (cursor_slot(c) == g->bag_held)
                box_at(0, c, &x, &y), ui_cursor(fb, x, y, UI_CELL, UI_HINT);
    const int size = box_at(0, g->bag_cur, &x, &y);
    ui_cursor(fb, x, y, size, UI_WHITE);
    if (g->bag_held >= 0 && cursor_slot(g->bag_cur) != g->bag_held)   /* ... and in hand */
        draw_item(fb, slot_at(g, g->bag_held)->item, x + 9, y - 7);
}

static void chest_draw(Game *g, uint16_t *fb)
{
    int x, y;
    ui_panel(fb, CHEST_X, CHEST_Y, CHEST_W, CHEST_H);
    ui_text(fb, "CHEST", CHEST_X + 8, CHEST_Y + 8, UI_HINT);
    ui_panel(fb, CHEST_X, CHEST_BAG_Y, CHEST_W, CHEST_H + 4);
    ui_text(fb, "YOUR BAG", CHEST_X + 8, CHEST_BAG_Y + 8, UI_HINT);
    for (int c = BAG_AT_SLOTS; c < BAG_AT_END; c++) {
        if (!is_box(1, c))
            continue;
        box_at(1, c, &x, &y);
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        slot_things(fb, slot_at(g, cursor_slot(c)), x, y);
        if (g->bag_held >= 0 && cursor_slot(c) == g->bag_held)
            ui_cursor(fb, x, y, UI_CELL, UI_HINT);
    }
    ui_panel(fb, BOOK_X, INFO_Y + 2, SCREEN_W - 2 * BOOK_X, INFO_H - 2);
    const int s = cursor_slot(g->bag_cur);
    const Slot *on = slot_at(g, s);
    char line[48], num[12];
    int i = 0;
    line[0] = 0;
    if (on->count > 1)
        append(line, &i, fmt_int(num, on->count)), append(line, &i, " ");
    append(line, &i, on->count ? item_name(on->item) : "EMPTY");
    ui_text(fb, line, BOOK_X + 8, INFO_Y + 9, UI_HINT);
    if (g->note_ms > 0 && g->note)
        ui_text(fb, g->note, BOOK_X + 8, INFO_Y + 24, UI_WHITE);
    else if (g->bag_held < 0 && on->count)
        ui_text(fb, s < BAG_SLOTS ? "*: PUT THE STACK IN THE CHEST" : "*: TAKE THE STACK", BOOK_X + 8, INFO_Y + 24, UI_WHITE);
    ui_text(fb, g->bag_held >= 0 ? "ENTER: PUT ALL   +: ONE   %: HALF" : "ENTER: PICK UP   ESC: CLOSE",
            BOOK_X + 8, INFO_Y + 40, UI_GREY);
    box_at(1, g->bag_cur, &x, &y);
    ui_cursor(fb, x, y, UI_CELL, UI_WHITE);
    if (g->bag_held >= 0 && s != g->bag_held)     /* in hand */
        draw_item(fb, slot_at(g, g->bag_held)->item, x + 9, y - 7);
}

static void creative_draw(Game *g, uint16_t *fb)
{
    uint8_t list[B_COUNT];
    const int n = bag_creative_blocks(list), rows = (n + ALL_COLS - 1) / ALL_COLS;
    const int bar_x = (SCREEN_W - HOTBAR_SLOTS * UI_CELL) / 2, bar_y = ALL_Y + rows * UI_CELL + 18;
    ui_panel(fb, ALL_X - 8, ALL_Y - 20, ALL_COLS * UI_CELL + 16, rows * UI_CELL + 68);
    ui_text(fb, "BLOCKS", ALL_X, ALL_Y - 12, UI_HINT);
    for (int k = 0; k < rows * ALL_COLS; k++) {
        const int x = ALL_X + k % ALL_COLS * UI_CELL, y = ALL_Y + k / ALL_COLS * UI_CELL;
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        if (k < n)
            draw_item(fb, list[k], x + 2, y + 2);
    }
    ui_text(fb, "HOTBAR", bar_x, bar_y - 11, UI_HINT);
    for (int k = 0; k < HOTBAR_SLOTS; k++) {
        ui_slot(fb, bar_x + k * UI_CELL, bar_y, UI_CELL, UI_SLOT);
        slot_things(fb, &g->inv[k], bar_x + k * UI_CELL, bar_y);
    }
    ui_cursor(fb, bar_x + g->slot * UI_CELL, bar_y, UI_CELL, UI_HINT);
    ui_cursor(fb, ALL_X + g->bag_cur % ALL_COLS * UI_CELL, ALL_Y + g->bag_cur / ALL_COLS * UI_CELL, UI_CELL, UI_WHITE);
    ui_panel(fb, BOOK_X, INFO_Y + 22, SCREEN_W - 2 * BOOK_X, INFO_H - 22);
    ui_text(fb, item_name(list[g->bag_cur]), BOOK_X + 8, INFO_Y + 28, UI_HINT);
    ui_text(fb, "ENTER: PUT IN HOTBAR  + -: SLOT  TAB: CLOSE", BOOK_X + 8, INFO_Y + 41, UI_GREY);
}

void bag_draw(Game *g, uint16_t *fb)
{
    if (g->chest >= 0)
        chest_draw(g, fb);
    else if (g->mode == MODE_CREATIVE)
        creative_draw(g, fb);
    else
        survival_draw(g, fb);
}
