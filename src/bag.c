#include "bag.h"
#include "ui.h"
#include "sprites.h"
#include <string.h>

/* the survival screen's parts */
#define BOOK_X 12
#define BOOK_COLS 5
#define BOOK_ROWS 8                      /* of them in sight */
#define MAIN_X 126
#define TOP_Y 4
#define PANEL_H 170
#define CELLS_Y (TOP_Y + 20)
#define GRID_X (MAIN_X + 10)
#define RESULT_X (MAIN_X + 92)
#define WORN_X (MAIN_X + 134)
#define RESULT_SIZE 28
#define RESULT_Y (CELLS_Y + 13)
#define BAG_Y (CELLS_Y + 70)
#define INFO_Y 178
#define INFO_H 58
/* a chest's: it and the bag, one over the other */
#define CHEST_X 71
#define CHEST_Y 2
#define CHEST_BAG_Y 80
#define CHEST_W (9 * UI_CELL + 16)
#define CHEST_H 77
/* creative's */
#define ALL_COLS 9
#define ALL_ROWS 6
#define ALL_X 79
#define ALL_Y 34

int bag_creative_blocks(uint8_t *out)
{
    int n = 0;
    for (int b = B_AIR + 1; b < I_END; b++)
        if (item_valid(b))
            out[n++] = (uint8_t)b;
    return n;
}

/* the bag's boxes on screen (row 0-2 the backpack, row 3 the hotbar) to a bag slot */
static int cell_slot(int cell) { return cell < 27 ? 9 + cell : cell - 27; }

/* what the screen is */
enum { AT_BAG, AT_CHEST, AT_OVEN, AT_BENCH };
static int kind_of(const Game *g) { return g->chest >= 0 ? AT_CHEST : g->oven >= 0 ? AT_OVEN : g->bench ? AT_BENCH : AT_BAG; }

/* the slot (g->bag_held's numbers) under the cursor, -1 for a recipe or the result */
static int cursor_slot(int cur)
{
    return cur >= BAG_AT_SLOTS && cur < BAG_AT_GRID ? cell_slot(cur - BAG_AT_SLOTS)
         : cur >= BAG_AT_GRID && cur < BAG_AT_RESULT ? BAG_SLOTS + cur - BAG_AT_GRID
         : cur >= BAG_AT_CHEST ? BAG_SLOTS + GRID_CELLS + cur - BAG_AT_CHEST : -1;
}

#define SLOT_CHEST (BAG_SLOTS + GRID_CELLS)
#define SLOT_WORN (SLOT_CHEST + CHEST_SLOTS)
#define SLOT_OVEN (SLOT_WORN + WORN_SLOTS)

static Slot *slot_at(Game *g, int s)
{
    return s < BAG_SLOTS ? &g->inv[s] : s < SLOT_CHEST ? &g->grid[s - BAG_SLOTS]
         : s < SLOT_WORN ? &g->chests.all[g->chest].s[s - SLOT_CHEST]
         : s < SLOT_OVEN ? &g->worn[s - SLOT_WORN] : &g->furnaces.all[g->oven].s[s - SLOT_OVEN];
}

/* may such a thing lie in slot s? */
static int takes(int s, int item)
{
    return s < SLOT_WORN ? 1 : s < SLOT_OVEN ? item_worn(item) == s - SLOT_WORN + 1
         : s == SLOT_OVEN + OVEN_IN ? item_smelted(item) != 0 : s == SLOT_OVEN + OVEN_FUEL ? item_burns(item) != 0 : 0;
}

/* the bag's own 2 x 2 are the first two of the first two rows */
static int in_small(int cell) { return cell % 3 < 2 && cell < 6; }

/* is there such a box on that screen? */
static int is_box(int kind, int cur)
{
    return cur >= BAG_AT_SLOTS && cur < BAG_AT_GRID ? 1
         : kind == AT_CHEST ? cur >= BAG_AT_CHEST && cur < BAG_AT_WORN
         : kind == AT_OVEN ? cur >= BAG_AT_OVEN && cur < BAG_AT_END
                 : cur < RECIPE_COUNT || cur == BAG_AT_RESULT ||
                   (cur >= BAG_AT_GRID && cur < BAG_AT_RESULT && (kind == AT_BENCH || in_small(cur - BAG_AT_GRID))) ||
                   (kind == AT_BAG && cur >= BAG_AT_WORN && cur < BAG_AT_OVEN);
}

/* a box's top left and size; row: the first row of recipes in sight */
static int box_at(int kind, int row, int cur, int *x, int *y)
{
    if (cur >= BAG_AT_OVEN) {
        static const uint8_t AT[OVEN_SLOTS][2] = {{48, 18}, {48, 55}, {112, 37}};
        *x = CHEST_X + AT[cur - BAG_AT_OVEN][0], *y = CHEST_Y + AT[cur - BAG_AT_OVEN][1];
    } else if (cur >= BAG_AT_WORN) {
        const int c = cur - BAG_AT_WORN;
        *x = WORN_X + c % 2 * UI_CELL, *y = CELLS_Y + 10 + c / 2 * UI_CELL;
    } else if (kind == AT_CHEST || kind == AT_OVEN) {
        const int in_bag = cur < BAG_AT_GRID, c = cur - (in_bag ? BAG_AT_SLOTS : BAG_AT_CHEST);
        *x = CHEST_X + 8 + c % 9 * UI_CELL;
        *y = (in_bag ? CHEST_BAG_Y : CHEST_Y) + 18 + c / 9 * UI_CELL + (in_bag && c >= 27 ? 4 : 0);
    } else if (cur < BAG_AT_SLOTS) {
        *x = BOOK_X + 8 + cur % BOOK_COLS * UI_CELL, *y = CELLS_Y + (cur / BOOK_COLS - row) * UI_CELL;
    } else if (cur < BAG_AT_GRID) {
        const int c = cur - BAG_AT_SLOTS;
        *x = MAIN_X + 8 + c % 9 * UI_CELL, *y = BAG_Y + c / 9 * UI_CELL + (c >= 27 ? 4 : 0);
    } else if (cur < BAG_AT_RESULT) {
        const int c = cur - BAG_AT_GRID;
        const int off = kind == AT_BAG ? UI_CELL / 2 : 0;        /* (2 x 2: in the middle) */
        *x = GRID_X + off + c % 3 * UI_CELL, *y = CELLS_Y + off + c / 3 * UI_CELL;
    } else {
        *x = RESULT_X, *y = RESULT_Y;
        return RESULT_SIZE;
    }
    return UI_CELL;
}

/* the nearest box that way (dx, dy: one of them -1 or 1), or where it is if there's none */
static int move_cursor(int kind, int row, int cur, int dx, int dy)
{
    int x0, y0, best = cur, best_far = 1 << 20;
    const int s0 = box_at(kind, row, cur, &x0, &y0);
    x0 += s0 / 2, y0 += s0 / 2;
    for (int c = 0; c < BAG_AT_END; c++) {
        if (!is_box(kind, c))
            continue;
        /* a recipe out of sight: only up or down the book */
        if (c < RECIPE_COUNT && (c / BOOK_COLS < row || c / BOOK_COLS >= row + BOOK_ROWS) && (dx || cur >= RECIPE_COUNT))
            continue;
        int x, y;
        const int s = box_at(kind, row, c, &x, &y);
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
    if (!b->count)
        b->wear = a->wear, b->enchant = a->enchant;
    b->item = a->item, b->count = (uint8_t)(b->count + n);
    a->count = (uint8_t)(a->count - n);
    if (!a->count)
        memset(a, 0, sizeof *a);
    return n;
}

/* times on a stack: from the backpack to the hotbar or back, from the grid to the bag; with
 * a chest open, from the chest to the bag or back */
static void send_across(Game *g, int from)
{
    Slot *a = slot_at(g, from);
    if (g->chest >= 0) {
        slots_put(from < BAG_SLOTS ? g->chests.all[g->chest].s : g->inv, from < BAG_SLOTS ? CHEST_SLOTS : BAG_SLOTS, a);
        if (a->count)
            game_note(g, from < BAG_SLOTS ? "THE CHEST IS FULL" : "YOUR BAG IS FULL");
        return;
    }
    if (from >= SLOT_WORN) {                      /* taken off, or out of the furnace */
        inv_put(g->inv, a);
        if (a->count)
            game_note(g, "YOUR BAG IS FULL");
        return;
    }
    if (g->oven >= 0) {
        const int to = takes(SLOT_OVEN + OVEN_IN, a->item) ? OVEN_IN : takes(SLOT_OVEN + OVEN_FUEL, a->item) ? OVEN_FUEL : -1;
        if (to < 0)
            game_note(g, "IT NEITHER BURNS NOR BAKES");
        else if (!put(a, slot_at(g, SLOT_OVEN + to), STACK_MAX))
            game_note(g, "THAT SLOT IS TAKEN");
        return;
    }
    if (from < BAG_SLOTS && item_worn(a->item)) { /* armour goes on */
        Slot *on = &g->worn[item_worn(a->item) - 1];
        const Slot was = *on;
        *on = *a, *a = was;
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
    if (!g->bench && !recipe_small(r)) {
        game_note(g, "MAKE THAT AT A WORKBENCH");
        return;
    }
    grid_return(inv, g->grid);
    int n = 0;
    if (all)
        while (n + r->count <= item_stack(r->item) && recipe_make(inv, r) == 0)
            n += r->count;
    if (!n && recipe_make_all_parts(inv, r, g->bench) == 0)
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
        g->bag_cur = move_cursor(kind_of(g), g->book_row, g->bag_cur, in->nav_x, 0);
    if (in->nav_y)
        g->bag_cur = move_cursor(kind_of(g), g->book_row, g->bag_cur, 0, in->nav_y);
    if (g->bag_cur < RECIPE_COUNT) {              /* the book follows */
        const int row = g->bag_cur / BOOK_COLS;
        g->book_row = row < g->book_row ? row : row >= g->book_row + BOOK_ROWS ? row - BOOK_ROWS + 1 : g->book_row;
    }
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
    if ((one || half || in->ok) && !takes(s, a->item)) {
        game_note(g, s >= SLOT_OVEN ? "IT DOESN'T GO THERE" : "THAT IS NOT WORN THERE");
    } else if (one || half) {
        put(a, b, one ? 1 : (a->count + 1) / 2);
    } else if (in->ok) {
        if (!put(a, b, STACK_MAX) && b->count && takes(g->bag_held, b->item)) {              /* different things: they change places */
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
    uint8_t list[256];
    const int n = bag_creative_blocks(list);
    int c = g->bag_cur + in->nav_x + in->nav_y * ALL_COLS;
    if (c < 0 || c >= n)
        c = in->nav_y > 0 ? n - 1 : in->nav_y < 0 ? 0 : g->bag_cur;
    g->bag_cur = c < n ? c : n - 1;
    const int row = g->bag_cur / ALL_COLS;
    g->book_row = row < g->book_row ? row : row >= g->book_row + ALL_ROWS ? row - ALL_ROWS + 1 : g->book_row;
    g->slot = (g->slot + in->hotbar_delta + HOTBAR_SLOTS) % HOTBAR_SLOTS;
    if (in->ok) {
        memset(&g->inv[g->slot], 0, sizeof g->inv[g->slot]);
        g->inv[g->slot].item = list[g->bag_cur], g->inv[g->slot].count = 1;
        bag_close(g);
        g->name_ms = 1500;
    }
}

Rune bag_rune(const Game *g, int item, int k)
{
    /* as good as the bookshelves round the table let it be: level 30 with 15 of them */
    const uint32_t q = (g->rune_seed ^ g->rune_seed >> 15) * 0x2C1B3C6Du;
    const int shelves = g->shelves < 15 ? g->shelves : 15;
    const int base = 1 + (int)(q >> 8 & 7) + shelves / 2 + (int)((q >> 16) % (uint32_t)(shelves + 1));
    const int from = k == 0 ? (base < 3 ? 1 : base / 3) : k == 1 ? base * 2 / 3 + 1 : base > 2 * shelves ? base : 2 * shelves;
    Rune r = {0, from, k + 1, k + 1};
    int fits[ENCHANTS], n = 0;
    for (int e = 1; e < ENCHANTS; e++)
        if (enchant_fits(item, e))
            fits[n++] = e;
    uint32_t h = (g->rune_seed ^ (uint32_t)item * 40503u) + (uint32_t)k * 2654435761u;
    h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12;
    if (n)
        r.enchant = ENCHANT(fits[h % (uint32_t)n], from < 9 ? 1 : from < 20 ? 2 : 3);
    return r;
}

/* the rune table: three runes for what you hold; bag_cur is which */
static void runes_update(Game *g, const Input *in)
{
    g->bag_cur = clampi(g->bag_cur + in->nav_y, 0, 2);
    g->slot = (g->slot + in->hotbar_delta + HOTBAR_SLOTS) % HOTBAR_SLOTS;
    if (!in->ok)
        return;
    Slot *s = &g->inv[g->slot];
    const Rune r = bag_rune(g, s->count ? s->item : 0, g->bag_cur);
    int into, of;
    const int level = xp_level(g->xp, &into, &of), free = g->mode == MODE_CREATIVE;
    if (!r.enchant)
        game_note(g, "HOLD A TOOL, A WEAPON OR ARMOUR");
    else if (s->enchant)
        game_note(g, "IT HAS A RUNE ALREADY");
    else if (!free && level < r.from)
        game_note(g, "YOU NEED MORE EXPERIENCE");
    else if (!free && inv_count(g->inv, I_CRYSTAL) < r.crystals)
        game_note(g, "YOU NEED MORE CRYSTALS");
    else {
        if (!free) {
            inv_take(g->inv, I_CRYSTAL, r.crystals);
            g->xp = xp_for(level - r.levels) + into * (xp_for(level - r.levels + 1) - xp_for(level - r.levels)) / of;
        }
        s->enchant = r.enchant;
        g->rune_seed = g->rune_seed * 1664525u + 1013904223u;
        g->changes++;
        game_note(g, "THE RUNE GLOWS");
    }
}

const Trade BAG_TRADES[FOLK_JOBS][TRADES] = {
    [JOB_FARMER] = {{B_WHEAT, 20, I_AMBER, 1}, {B_PUMPKIN, 6, I_AMBER, 1}, {I_MELON_SLICE, 24, I_AMBER, 1},
                    {I_AMBER, 1, I_BREAD, 6}, {I_AMBER, 1, I_APPLE, 4}, {I_AMBER, 1, I_PIE, 4}},
    [JOB_LIBRARIAN] = {{B_REEDS, 24, I_AMBER, 1}, {I_LEATHER, 6, I_AMBER, 1}, {I_AMBER, 6, B_BOOKSHELF, 1},
                       {I_AMBER, 1, B_LANTERN, 1}, {I_AMBER, 1, B_GLASS, 4}, {I_AMBER, 1, I_CRYSTAL, 1}},
    [JOB_CLERIC] = {{I_BONES, 16, I_AMBER, 1}, {I_GOLD, 3, I_AMBER, 1}, {I_AMBER, 1, I_SPARK_DUST, 2},
                    {I_AMBER, 4, B_GLOWROCK, 1}, {I_AMBER, 5, I_SLIMEBALL, 4}, {I_AMBER, 24, I_GOLD_APPLE, 1}},
    [JOB_SMITH] = {{I_COAL, 15, I_AMBER, 1}, {I_IRON, 4, I_AMBER, 1}, {I_AMBER, 6, I_IRON_PICK, 1},
                   {I_AMBER, 7, I_IRON_SWORD, 1}, {I_AMBER, 9, I_ARMOUR + 9, 1}, {I_AMBER, 1, I_ARROW, 16}},
    [JOB_COOK] = {{I_CHICKEN, 14, I_AMBER, 1}, {I_PORK, 7, I_AMBER, 1}, {I_BEEF, 10, I_AMBER, 1},
                  {I_AMBER, 1, I_COOKED_PORK, 5}, {I_AMBER, 1, I_COOKED_CHICKEN, 8}, {I_AMBER, 1, I_STEW, 1}},
};

/* one of the folk: what it would give for what; bag_cur is which */
static void trade_update(Game *g, const Input *in)
{
    g->bag_cur = clampi(g->bag_cur + in->nav_y, 0, TRADES - 1);
    if (!in->ok)
        return;
    const Trade *t = &BAG_TRADES[g->trade - 1][g->bag_cur];
    uint8_t *often = &g->traded[g->trade - 1][g->bag_cur];
    const int free = g->mode == MODE_CREATIVE;
    if (*often >= TRADE_MOST)
        game_note(g, "SOLD OUT. COME BACK IN A WHILE");
    else if (!free && inv_count(g->inv, t->want) < t->wants)
        game_note(g, "YOU HAVE TOO FEW FOR THAT");
    else if (!free && inv_room(g->inv, t->give) < t->gives)
        game_note(g, "YOUR BAG IS FULL");
    else {
        if (!free) {
            inv_take(g->inv, t->want, t->wants);
            inv_add(g->inv, t->give, t->gives);
            g->xp = g->xp + 4 < XP_MAX ? g->xp + 4 : XP_MAX;
            ++*often;
        }
        g->changes++;
        game_note(g, "A FAIR TRADE!");
    }
}

void bag_update(Game *g, const Input *in)
{
    if (g->trade) {
        trade_update(g, in);
    } else if (g->runes) {
        runes_update(g, in);
    } else if (g->oven >= 0) {
        survival_update(g, in);
    } else if (g->chest >= 0) {
        Slot was[CHEST_SLOTS];
        memcpy(was, g->chests.all[g->chest].s, sizeof was);
        survival_update(g, in);
        g->chest_moved |= memcmp(was, g->chests.all[g->chest].s, sizeof was) != 0;
    } else if (g->mode == MODE_CREATIVE && !g->bench)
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
    if (g->oven >= 0 || g->runes || g->trade)
        g->changes++, g->oven = -1, g->runes = g->trade = 0, g->bag_cur = 0;
    if (g->bench && g->mode == MODE_CREATIVE)
        g->bag_cur = 0;
    g->bench = 0;
    g->book_row = 0;
    g->bag_cur = g->mode == MODE_CREATIVE || g->bag_cur < BOOK_COLS * BOOK_ROWS || g->bag_cur >= BAG_AT_SLOTS ? g->bag_cur : 0;
    if (g->mode == MODE_CREATIVE)
        g->book_row = clampi(g->bag_cur / ALL_COLS - ALL_ROWS + 1, 0, 255);
    g->bag_open = 0, g->bag_held = -1, g->bag_drawn = 0;
}

uint32_t bag_key(const Game *g)
{
    uint32_t h = 2166136261u;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    MIX(g->mode), MIX(g->bag_cur), MIX(g->bag_held), MIX(g->slot);
    MIX(g->note_ms > 0 && g->note ? (uint32_t)(uintptr_t)g->note : 0);
    for (int i = 0; i < BAG_SLOTS; i++)
        MIX(g->inv[i].item), MIX(g->inv[i].count), MIX(g->inv[i].wear | g->inv[i].enchant << 16);
    for (int i = 0; i < WORN_SLOTS; i++)
        MIX(g->worn[i].item), MIX(g->worn[i].wear | g->worn[i].enchant << 16);
    MIX(g->book_row), MIX(g->oven), MIX(g->runes), MIX(g->bench), MIX(g->trade);
    for (int i = 0; i < TRADES && g->trade; i++)
        MIX(g->traded[g->trade - 1][i]);
    if (g->runes)
        MIX(g->xp);
    if (g->oven >= 0) {
        const Furnace *f = &g->furnaces.all[g->oven];
        for (int i = 0; i < OVEN_SLOTS; i++)
            MIX(f->s[i].item), MIX(f->s[i].count);
        MIX(f->burn_of ? f->burn_ms * 14 / f->burn_of : 0), MIX(f->cook_ms * 24 / COOK_MS);
    }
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
    draw_item(fb, s->item, x + 1, y + 1);
    if (s->count > 1)
        game_draw_count(fb, s->count, x, y);
    game_draw_wear(fb, s, x, y);
}

/* what to show for an ingredient: any log is the kind you have, or the plain one */
static int shown_as(const Slot *inv, int want)
{
    if (want < RG_ANY_LOG)
        return want;
    for (int i = 0; i < BAG_SLOTS; i++)
        if (inv[i].count) {
            Slot one[BAG_SLOTS];
            memset(one, 0, sizeof one);
            one[0] = inv[i];
            if (inv_count(one, want))
                return inv[i].item;
        }
    return want == RG_ANY_LOG ? B_LOG : want == RG_ANY_PLANKS ? B_PLANKS : B_SAND;
}

/* a line about a thing: what it does */
static const char *what_for(const Slot *a)
{
    static char line[48];
    char num[12];
    int level = 0, i = 0;
    static const char *const use[6] = {"", "QUICKER AT ROCK AND ORE", "QUICKER AT WOOD", "QUICKER AT EARTH AND SAND",
                                       "AGAINST MONSTERS", "TURNS EARTH INTO SOIL FOR SEEDS"};
    const int tool = item_tool(a->item, &level), points = item_food(a->item) ? item_food(a->item) : item_armour(a->item);
    line[0] = 0;
    if (tool)
        append(line, &i, use[tool]);
    else if (points)
        append(line, &i, item_food(a->item) ? "FOOD: " : "ARMOUR: "), append(line, &i, fmt_int(num, points)), append(line, &i, " OF 20");
    else if (item_smelted(a->item))
        append(line, &i, "A FURNACE MAKES IT "), append(line, &i, item_name(item_smelted(a->item)));
    else if (item_burns(a->item))
        append(line, &i, "BURNS IN A FURNACE");
    else if (a->item == I_HORN)
        append(line, &i, "BLOW IT IN THE HOLLOW, IF YOU DARE");
    else if (a->item == I_BOW)
        append(line, &i, "HOLD ENTER, LET GO TO SHOOT");
    else if (a->item == I_SHEARS)
        append(line, &i, "FOR SHEEP");
    if (item_life(a->item)) {
        append(line, &i, "   ");
        append(line, &i, fmt_int(num, item_life(a->item) - a->wear)), append(line, &i, " LEFT");
    }
    return line;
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
        const char *const how = !g->bench && !recipe_small(r) ? "NEEDS A WORKBENCH" : state[can];
        ui_text(fb, how, SCREEN_W - x0 - draw_text_width(how, 1), y0, colour[can]);
        int wide = 0;                             /* (three long names: only their numbers) */
        for (int k = 0; k < NEEDS; k++)
            wide += r->need[k] ? 29 + draw_text_width("00/0 ", 1) + draw_text_width(group_name(r->need[k]), 1) : 0;
        for (int k = 0, x = x0; k < NEEDS; k++) {     /* each ingredient: have / need */
            if (!r->need[k])
                continue;
            const int have = inv_count(all, r->need[k]);
            draw_item(fb, shown_as(all, r->need[k]), x, y0 + 11);
            i = 0;
            append(line, &i, fmt_int(num, have));
            append(line, &i, "/");
            append(line, &i, fmt_int(num, r->need_n[k]));
            if (wide < SCREEN_W - 2 * x0 + 10)
                append(line, &i, " "), append(line, &i, group_name(r->need[k]));
            ui_text(fb, line, x + 19, y0 + 16, have >= r->need_n[k] ? UI_WHITE : UI_BAD);
            x += 19 + draw_text_width(line, 1) + 10;
        }
    } else if (s >= 0) {
        const Slot *a = s < BAG_SLOTS ? &g->inv[s] : s < SLOT_CHEST ? &g->grid[s - BAG_SLOTS] : &g->worn[s - SLOT_WORN];
        static const char *const place[WORN_SLOTS] = {"HELMET", "COAT", "LEGGINGS", "BOOTS"};
        append(line, &i, a->count ? item_name(a->item) : s >= SLOT_WORN ? place[s - SLOT_WORN] : s >= BAG_SLOTS ? "CRAFTING GRID" : "EMPTY");
        if (a->count && a->enchant)
            append(line, &i, ", "), append(line, &i, enchant_name(a->enchant));
        ui_text(fb, line, x0, y0, UI_HINT);
        ui_text(fb, a->count ? what_for(a) : s >= SLOT_WORN ? "ARMOUR GOES HERE" : s >= BAG_SLOTS ? "LAY THINGS OUT TO MAKE SOMETHING" : "",
                x0, y0 + 16, UI_WHITE);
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

/* an arrow, 20 long, its first `on` pixels alight */
static void arrow(uint16_t *fb, int x, int y, int on)
{
    for (int k = 0; k < 20; k++) {
        const int half = k < 12 ? 2 : 20 - k;
        draw_fill(fb, x + k, y - half, 1, 2 * half, k < on ? UI_HINT : UI_DARK);
    }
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
        can[q] = recipe_can(all, &RECIPES[q], g->bench);
        ready += can[q] != CAN_NOT;
        if (q / BOOK_COLS < g->book_row || q / BOOK_COLS >= g->book_row + BOOK_ROWS)
            continue;
        static const uint16_t inside[3] = {UI_SLOT, RGB(126, 110, 62), RGB(66, 122, 84)};
        box_at(kind_of(g), g->book_row, q, &x, &y);
        ui_slot(fb, x, y, UI_CELL, inside[can[q]]);
        draw_item(fb, RECIPES[q].item, x + 1, y + 1);
        if (can[q] == CAN_NOT)
            draw_dim(fb, x + 1, y + 1, UI_CELL - 2, UI_CELL - 2);
    }
    /* how far down the book this is */
    const int rows = (RECIPE_COUNT + BOOK_COLS - 1) / BOOK_COLS, bar = BOOK_ROWS * UI_CELL;
    draw_fill(fb, BOOK_X + 9 + BOOK_COLS * UI_CELL, CELLS_Y, 4, bar, UI_SLOT);
    draw_fill(fb, BOOK_X + 9 + BOOK_COLS * UI_CELL, CELLS_Y + bar * g->book_row / rows, 4, bar * BOOK_ROWS / rows, UI_HINT);
    char num[12];                       /* how many can be made */
    fmt_int(num, ready);
    ui_text(fb, num, BOOK_X + 8 + BOOK_COLS * UI_CELL - draw_text_width(num, 1), TOP_Y + 8, ready ? UI_WHITE : UI_GREY);

    ui_panel(fb, MAIN_X, TOP_Y, SCREEN_W - 12 - MAIN_X, PANEL_H);
    ui_text(fb, g->bench ? "WORKBENCH" : "CRAFTING", MAIN_X + 8, TOP_Y + 8, UI_HINT);
    /* with nothing in the grid, the recipe picked shows how it lies there */
    const int match = grid_match(g->grid);
    const Recipe *const picked = g->bag_cur < RECIPE_COUNT ? &RECIPES[g->bag_cur] : 0;
    const int pattern = picked && !in_grid;
    uint8_t want[GRID_CELLS] = {0};
    if (pattern)
        recipe_layout(picked, want);
    if (pattern && !g->bench) {           /* in the bag: moved into its 2 x 2, or too big for it */
        if (!recipe_small(picked))
            memset(want, 0, sizeof want);
        while (picked && recipe_small(picked) && !want[0] && !want[1] && !want[2])
            memmove(want, want + 3, 6), memset(want + 6, 0, 3);
        while (picked && recipe_small(picked) && !want[0] && !want[3] && !want[6])
            for (int k = 0; k < GRID_CELLS; k++)
                want[k] = k % 3 < 2 ? want[k + 1] : 0;
    }
    for (int k = 0; k < GRID_CELLS; k++) {
        if (!is_box(kind_of(g), BAG_AT_GRID + k))
            continue;
        box_at(kind_of(g), g->book_row, BAG_AT_GRID + k, &x, &y);
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        slot_things(fb, &g->grid[k], x, y);
        if (want[k]) {
            draw_item(fb, shown_as(all, want[k]), x + 1, y + 1);
            if (can[g->bag_cur] == CAN_NOT)
                draw_dim(fb, x + 1, y + 1, UI_CELL - 2, UI_CELL - 2);
        }
    }
    /* an arrow to what it makes */
    arrow(fb, GRID_X + 3 * UI_CELL + 4, RESULT_Y + RESULT_SIZE / 2, 0);
    for (int k = 0; k < WORN_SLOTS && !g->bench; k++) {        /* what you wear; empty: what goes there */
        box_at(kind_of(g), 0, BAG_AT_WORN + k, &x, &y);
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        if (g->worn[k].count)
            slot_things(fb, &g->worn[k], x, y);
        else
            draw_item(fb, I_ARMOUR + 8 + k, x + 1, y + 1), draw_dim(fb, x + 1, y + 1, UI_CELL - 2, UI_CELL - 2),
            draw_dim(fb, x + 1, y + 1, UI_CELL - 2, UI_CELL - 2);
    }
    if (!g->bench)
        ui_text(fb, "WORN", WORN_X, CELLS_Y - 2, UI_HINT);
    ui_slot(fb, RESULT_X, RESULT_Y, RESULT_SIZE, match >= 0 ? RGB(66, 122, 84) : UI_SLOT);
    if (match >= 0 || pattern) {
        const Recipe *const r = match >= 0 ? &RECIPES[match] : picked;
        const Slot made = {.item = r->item, .count = r->count};
        slot_things(fb, &made, RESULT_X + 5, RESULT_Y + 5);
        if (match < 0 && can[g->bag_cur] == CAN_NOT)
            draw_dim(fb, RESULT_X + 1, RESULT_Y + 1, RESULT_SIZE - 2, RESULT_SIZE - 2);
    }

    for (int c = 0; c < BAG_SLOTS; c++) {
        box_at(kind_of(g), g->book_row, BAG_AT_SLOTS + c, &x, &y);
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        slot_things(fb, &g->inv[cell_slot(c)], x, y);
    }
    ui_text(fb, "BAG", MAIN_X + 8, BAG_Y - 11, UI_HINT);

    const Recipe *const about = picked ? picked : g->bag_cur == BAG_AT_RESULT && match >= 0 ? &RECIPES[match] : 0;
    info(g, fb, all, about, picked ? can[g->bag_cur] : CAN_NOW);

    if (g->bag_held >= 0)                 /* where the stack picked up came from */
        for (int c = BAG_AT_SLOTS; c < BAG_AT_OVEN; c++)
            if (cursor_slot(c) == g->bag_held && is_box(kind_of(g), c))
                box_at(kind_of(g), g->book_row, c, &x, &y), ui_cursor(fb, x, y, UI_CELL, UI_HINT);
    const int size = box_at(kind_of(g), g->book_row, g->bag_cur, &x, &y);
    ui_cursor(fb, x, y, size, UI_WHITE);
    if (g->bag_held >= 0 && cursor_slot(g->bag_cur) != g->bag_held)   /* ... and in hand */
        draw_item(fb, slot_at(g, g->bag_held)->item, x + 9, y - 7);
}

static void chest_draw(Game *g, uint16_t *fb)
{
    int x, y;
    ui_panel(fb, CHEST_X, CHEST_Y, CHEST_W, CHEST_H);
    ui_text(fb, g->oven >= 0 ? "FURNACE" : "CHEST", CHEST_X + 8, CHEST_Y + 7, UI_HINT);
    if (g->oven >= 0) {
        const Furnace *f = &g->furnaces.all[g->oven];
        arrow(fb, CHEST_X + 80, CHEST_Y + 46, f->cook_ms * 20 / COOK_MS);
        /* the fire, burning down */
        const int high = f->burn_of ? f->burn_ms * 14 / f->burn_of : 0;
        for (int py = 0; py < 14; py++)
            for (int px = 0; px < 14; px++) {
                const uint16_t c = SPRITE_PIXELS[SPR_FLAME][(1 + py * 9 / 14) * 16 + 3 + px * 9 / 14];
                if (c != SPRITE_KEY)
                    fb[(CHEST_Y + 39 + py) * SCREEN_W + CHEST_X + 50 + px] = f->burn_ms > 0 && 14 - py <= high + 1 ? c : UI_DARK;
            }
    }
    ui_panel(fb, CHEST_X, CHEST_BAG_Y, CHEST_W, 98);
    ui_text(fb, "YOUR BAG", CHEST_X + 8, CHEST_BAG_Y + 7, UI_HINT);
    for (int c = BAG_AT_SLOTS; c < BAG_AT_END; c++) {
        if (!is_box(kind_of(g), c))
            continue;
        box_at(kind_of(g), 0, c, &x, &y);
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
    append(line, &i, on->count ? item_name(on->item) : s == SLOT_OVEN + OVEN_FUEL ? "WHAT BURNS GOES HERE"
                     : s == SLOT_OVEN + OVEN_IN ? "WHAT IS TO BE BAKED GOES HERE" : "EMPTY");
    if (on->count && on->enchant)
        append(line, &i, ", "), append(line, &i, enchant_name(on->enchant));
    ui_text(fb, line, BOOK_X + 8, INFO_Y + 9, UI_HINT);
    if (g->note_ms > 0 && g->note)
        ui_text(fb, g->note, BOOK_X + 8, INFO_Y + 24, UI_WHITE);
    else if (g->bag_held < 0 && on->count)
        ui_text(fb, s < BAG_SLOTS ? g->oven < 0 ? "*: PUT THE STACK IN THE CHEST" : takes(SLOT_OVEN, on->item) ? "*: PUT IT IN TO BE MADE INTO SOMETHING"
                    : takes(SLOT_OVEN + OVEN_FUEL, on->item) ? "*: PUT IT IN TO BURN" : what_for(on) : "*: TAKE THE STACK", BOOK_X + 8, INFO_Y + 24, UI_WHITE);
    ui_text(fb, g->bag_held >= 0 ? "ENTER: PUT ALL   +: ONE   %: HALF" : "ENTER: PICK UP   ESC: CLOSE",
            BOOK_X + 8, INFO_Y + 40, UI_GREY);
    box_at(kind_of(g), 0, g->bag_cur, &x, &y);
    ui_cursor(fb, x, y, UI_CELL, UI_WHITE);
    if (g->bag_held >= 0 && s != g->bag_held)     /* in hand */
        draw_item(fb, slot_at(g, g->bag_held)->item, x + 9, y - 7);
}

static void creative_draw(Game *g, uint16_t *fb)
{
    uint8_t list[256];
    const int n = bag_creative_blocks(list), rows = ALL_ROWS, all_rows = (n + ALL_COLS - 1) / ALL_COLS;
    const int bar_x = (SCREEN_W - HOTBAR_SLOTS * UI_CELL) / 2, bar_y = ALL_Y + rows * UI_CELL + 18;
    ui_panel(fb, ALL_X - 8, ALL_Y - 20, ALL_COLS * UI_CELL + 16, rows * UI_CELL + 68);
    ui_text(fb, "BLOCKS AND THINGS", ALL_X, ALL_Y - 12, UI_HINT);
    draw_fill(fb, ALL_X + ALL_COLS * UI_CELL + 1, ALL_Y, 4, rows * UI_CELL, UI_SLOT);
    draw_fill(fb, ALL_X + ALL_COLS * UI_CELL + 1, ALL_Y + rows * UI_CELL * g->book_row / all_rows, 4,
              rows * UI_CELL * rows / all_rows, UI_HINT);
    for (int k = 0; k < rows * ALL_COLS; k++) {
        const int q = k + g->book_row * ALL_COLS;
        const int x = ALL_X + k % ALL_COLS * UI_CELL, y = ALL_Y + k / ALL_COLS * UI_CELL;
        ui_slot(fb, x, y, UI_CELL, UI_SLOT);
        if (q < n)
            draw_item(fb, list[q], x + 1, y + 1);
    }
    ui_text(fb, "HOTBAR", bar_x, bar_y - 11, UI_HINT);
    for (int k = 0; k < HOTBAR_SLOTS; k++) {
        ui_slot(fb, bar_x + k * UI_CELL, bar_y, UI_CELL, UI_SLOT);
        slot_things(fb, &g->inv[k], bar_x + k * UI_CELL, bar_y);
    }
    ui_cursor(fb, bar_x + g->slot * UI_CELL, bar_y, UI_CELL, UI_HINT);
    ui_cursor(fb, ALL_X + g->bag_cur % ALL_COLS * UI_CELL, ALL_Y + (g->bag_cur / ALL_COLS - g->book_row) * UI_CELL, UI_CELL, UI_WHITE);
    ui_panel(fb, BOOK_X, INFO_Y + 22, SCREEN_W - 2 * BOOK_X, INFO_H - 22);
    ui_text(fb, item_name(list[g->bag_cur]), BOOK_X + 8, INFO_Y + 28, UI_HINT);
    ui_text(fb, "ENTER: PUT IN HOTBAR  + -: SLOT  TAB: CLOSE", BOOK_X + 8, INFO_Y + 41, UI_GREY);
}

static void runes_draw(Game *g, uint16_t *fb)
{
    const Slot *s = &g->inv[g->slot];
    char line[48], num[12];
    int into, of;
    const int level = xp_level(g->xp, &into, &of), have = inv_count(g->inv, I_CRYSTAL), free = g->mode == MODE_CREATIVE;
    ui_panel(fb, 40, 14, 240, 190);
    ui_text(fb, "RUNE TABLE", 50, 23, UI_HINT);
    ui_slot(fb, 50, 38, UI_CELL, UI_SLOT);
    slot_things(fb, s, 50, 38);
    int i = 0;
    line[0] = 0;
    append(line, &i, s->count ? item_name(s->item) : "NOTHING IN YOUR HAND");
    if (s->count && s->enchant)
        append(line, &i, ", "), append(line, &i, enchant_name(s->enchant));
    ui_text(fb, line, 76, 39, UI_WHITE);
    i = 0;
    append(line, &i, "LEVEL "), append(line, &i, fmt_int(num, level));
    append(line, &i, "   CRYSTALS "), append(line, &i, fmt_int(num, have));
    ui_text(fb, line, 76, 50, UI_GREY);
    for (int k = 0; k < 3; k++) {
        const Rune r = bag_rune(g, s->count ? s->item : 0, k);
        const int can = r.enchant && !s->enchant && (free || (level >= r.from && have >= r.crystals));
        i = 0;
        line[0] = 0;
        if (r.enchant) {
            append(line, &i, "LEVEL "), append(line, &i, fmt_int(num, r.from));
            append(line, &i, ": -"), append(line, &i, fmt_int(num, r.levels));
            append(line, &i, k ? " LEVELS, -" : " LEVEL, -"), append(line, &i, fmt_int(num, r.crystals));
            append(line, &i, k ? " CRYSTALS" : " CRYSTAL");
        }
        ui_button(fb, 50, 66 + 36 * k, 220, 33, r.enchant ? enchant_name(r.enchant) : "---", line, g->bag_cur == k);
        if (!can)
            draw_dim(fb, 53, 69 + 36 * k, 214, 27);
    }
    if (g->note_ms > 0 && g->note)
        ui_text(fb, g->note, 50, 178, UI_WHITE);
    ui_text(fb, "ENTER: PUT ON  + -: SLOT  ESC: CLOSE", 50, 190, UI_GREY);
}

static void trade_draw(Game *g, uint16_t *fb)
{
    static const char *const JOBS[FOLK_JOBS] = {"FARMER", "LIBRARIAN", "CLERIC", "SMITH", "COOK"};
    char line[48], num[12];
    int i = 0;
    ui_panel(fb, 30, 8, 260, 210);
    ui_text(fb, JOBS[g->trade - 1], 40, 16, UI_HINT);
    line[0] = 0;
    append(line, &i, "YOUR AMBER "), append(line, &i, fmt_int(num, inv_count(g->inv, I_AMBER)));
    ui_text(fb, line, 280 - draw_text_width(line, 1), 16, UI_WHITE);
    if (g->trade_says)
        ui_text(fb, g->trade_says, 40, 28, UI_GREY);
    for (int k = 0; k < TRADES; k++) {
        const Trade *t = &BAG_TRADES[g->trade - 1][k];
        const Slot want = {.item = t->want, .count = t->wants}, give = {.item = t->give, .count = t->gives};
        const int y = 41 + 24 * k, sold = g->traded[g->trade - 1][k] >= TRADE_MOST, on = g->bag_cur == k;
        ui_button(fb, 38, y, 244, 23, "", 0, on);
        ui_slot(fb, 44, y + 2, UI_CELL, UI_SLOT), slot_things(fb, &want, 44, y + 2);
        for (int a = 0; a < 5; a++)             /* an arrow */
            for (int b = -a; b <= a; b++)
                fb[(y + 11 + b) * SCREEN_W + 78 - a] = UI_WHITE;
        for (int a = 0; a < 9; a++)
            fb[(y + 11) * SCREEN_W + 66 + a] = fb[(y + 10) * SCREEN_W + 66 + a] = fb[(y + 12) * SCREEN_W + 66 + a] = UI_WHITE;
        ui_slot(fb, 84, y + 2, UI_CELL, UI_SLOT), slot_things(fb, &give, 84, y + 2);
        i = 0, line[0] = 0;
        append(line, &i, fmt_int(num, t->gives)), append(line, &i, " "), append(line, &i, item_name(t->give));
        ui_text(fb, sold ? "SOLD OUT" : line, 108, y + 3, sold ? UI_BAD : on ? UI_HINT : UI_WHITE);
        i = 0, line[0] = 0;
        const int have = inv_count(g->inv, t->want);
        append(line, &i, "FOR "), append(line, &i, fmt_int(num, t->wants)), append(line, &i, " "), append(line, &i, item_name(t->want));
        append(line, &i, " (HAVE "), append(line, &i, fmt_int(num, have)), append(line, &i, ")");
        ui_text(fb, line, 108, y + 13, have >= t->wants || g->mode == MODE_CREATIVE ? UI_GREY : UI_BAD);
    }
    ui_text(fb, g->note_ms > 0 && g->note ? g->note : "8 2: CHOOSE  ENTER: TRADE  ESC: CLOSE", 40, 200, g->note_ms > 0 && g->note ? UI_WHITE : UI_GREY);
}

void bag_draw(Game *g, uint16_t *fb)
{
    if (g->trade)
        trade_draw(g, fb);
    else if (g->runes)
        runes_draw(g, fb);
    else if (g->chest >= 0 || g->oven >= 0)
        chest_draw(g, fb);
    else if (g->mode == MODE_CREATIVE && !g->bench)
        creative_draw(g, fb);
    else
        survival_draw(g, fb);
}
