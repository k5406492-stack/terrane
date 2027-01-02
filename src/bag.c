#include "bag.h"
#include "trove.h"
#include "runes.h"
#include "ui.h"
#include "skins.h"
#include "sprites.h"
#include "worldgen.h"
#include <string.h>

/* the panels: the usual sizes, for 320 x 240 */
#define PANEL_W 176
#define PANEL_H 166
/* survival: the recipe book, and the bag beside it */
#define BOOK_X 8
#define BOOK_COLS 6
#define BOOK_ROWS 8                      /* of them in sight */
#define BOOK_W (BOOK_COLS * UI_CELL + 16)
#define MAIN_X 136
#define TOP_Y 12
/* a chest's, a furnace's, the rune table's: alone */
#define ALONE_X ((SCREEN_W - PANEL_W) / 2)
#define ALONE_Y 24
#define TRADE_X 22
#define TRADE_W 276
/* creative's */
#define ALL_COLS 9
#define ALL_ROWS 6
#define ALL_PX 62
#define ALL_PY 34
#define ALL_X (ALL_PX + 8)
#define ALL_Y (ALL_PY + 17)
/* under them: what a recipe takes, and the keys */
#define ABOUT_Y 182
#define KEYS_Y 226

int bag_creative_tab(int tab, Item *out)
{
    int n = 0, level;
    for (int b = B_AIR + 1; b < I_END; b++) {
        if (!item_valid(b) || b == I_LOADED || b == I_ROCKET_BOW)
            continue;
        const int of = item_food(b) || item_potion(b) ? TAB_FOOD : item_life(b) || item_tool(b, &level) || item_worn(b) || b == I_ARROW || (b >= I_BOAT && b <= I_COMPASS) || b == I_TREASURE_MAP || b == I_SEA_MAP || (b >= I_SADDLE && b <= I_CHARM) || b == I_SCUTE ? TAB_TOOLS
                     : item_is_block(b) ? TAB_BLOCKS : TAB_REST;
        if (tab == TAB_ALL || tab == of)
            out[n++] = (Item)b;
    }
    return n;
}

Slot bag_new(int item, int n)
{
    return (Slot){.item = (Item)item, .count = (uint8_t)n, .enchant = item == I_RUNE_BOOK ? ENCHANT(E_MEND, 1) : 0};
}

int bag_creative_blocks(Item *out) { return bag_creative_tab(TAB_ALL, out); }

/* the bag's boxes on screen (row 0-2 the backpack, row 3 the hotbar) to a bag slot */
static int cell_slot(int cell) { return cell < 27 ? 9 + cell : cell - 27; }

/* what the screen is */
enum { AT_BAG, AT_CHEST, AT_OVEN, AT_BENCH, AT_STAND, AT_BIG, AT_HOPPER, AT_NINE, AT_ANVIL, AT_PACK };
static int kind_of(const Game *g)
{
    static const uint8_t BOX[] = {[BOX_CHEST] = AT_CHEST, [BOX_BIG] = AT_BIG, [BOX_HOPPER] = AT_HOPPER, [BOX_DISPENSER] = AT_NINE, [BOX_DROPPER] = AT_NINE, [BOX_PACK] = AT_PACK};
    return g->chest >= 0 ? BOX[g->box] : g->oven >= 0 ? AT_OVEN : g->stand >= 0 ? AT_STAND : g->anvil ? AT_ANVIL : g->bench ? AT_BENCH : AT_BAG;
}
/* how many slots of its own such a chest has, the panel's top, and where in it the bag's rows begin */
static int box_slots(int kind) { return kind == AT_CHEST ? CHEST_SLOTS : kind == AT_BIG ? 2 * CHEST_SLOTS : kind == AT_HOPPER ? 5 : kind == AT_NINE ? 9 : kind == AT_PACK ? PACK_SLOTS : 0; }
static int box_top(int kind) { return kind == AT_BIG ? 2 : ALONE_Y; }
static int box_bag(int kind) { return kind == AT_BIG ? 139 : kind == AT_CHEST ? 85 : kind == AT_HOPPER ? 51 : 83; }

/* the slot (g->bag_held's numbers) under the cursor, -1 for a recipe or the result */
static int cursor_slot(int cur)
{
    return cur >= BAG_AT_SLOTS && cur < BAG_AT_GRID ? cell_slot(cur - BAG_AT_SLOTS)
         : cur >= BAG_AT_GRID && cur < BAG_AT_RESULT ? BAG_SLOTS + cur - BAG_AT_GRID
         : cur >= BAG_AT_CHEST ? BAG_SLOTS + GRID_CELLS + cur - BAG_AT_CHEST : -1;
}

#define SLOT_CHEST (BAG_SLOTS + GRID_CELLS)
#define SLOT_WORN (SLOT_CHEST + CHEST_MOST)
#define SLOT_OVEN (SLOT_WORN + WORN_SLOTS)
#define SLOT_STAND (SLOT_OVEN + OVEN_SLOTS)

static Slot *slot_at(Game *g, int s)
{
    return s < BAG_SLOTS ? &g->inv[s] : s < SLOT_CHEST ? &g->grid[s - BAG_SLOTS]
         : s < SLOT_CHEST + CHEST_SLOTS ? &g->chests.all[g->chest].s[s - SLOT_CHEST]
         : s < SLOT_WORN ? &g->chests.all[g->chest2].s[s - SLOT_CHEST - CHEST_SLOTS]
         : s < SLOT_OVEN ? &g->worn[s - SLOT_WORN]
         : s < SLOT_STAND ? &g->furnaces.all[g->oven].s[s - SLOT_OVEN] : &g->brewers.all[g->stand].s[s - SLOT_STAND];
}

/* may such a thing lie in slot s? */
static int takes(int s, int item)
{
    return s < SLOT_WORN ? 1 : s < SLOT_OVEN ? item_worn(item) == s - SLOT_WORN + 1
         : s >= SLOT_STAND ? brewer_takes(s - SLOT_STAND, item)
         : s == SLOT_OVEN + OVEN_IN ? item_smelted(item) != 0 : s == SLOT_OVEN + OVEN_FUEL ? item_burns(item) != 0 : 0;
}

/* the bag's own 2 x 2 are the first two of the first two rows */
static int in_small(int cell) { return cell % 3 < 2 && cell < 6; }

/* is there such a box on that screen? */
static int is_box(int kind, int cur)
{
    return cur >= BAG_AT_SLOTS && cur < BAG_AT_GRID ? 1
         : box_slots(kind) ? cur >= BAG_AT_CHEST && cur < BAG_AT_CHEST + box_slots(kind)
         : kind == AT_OVEN ? cur >= BAG_AT_OVEN && cur < BAG_AT_STAND
         : kind == AT_STAND ? cur >= BAG_AT_STAND && cur < BAG_AT_END
         : kind == AT_ANVIL ? cur == BAG_AT_GRID || cur == BAG_AT_GRID + 1 || cur == BAG_AT_RESULT
                 : cur < RECIPE_COUNT || cur == BAG_AT_RESULT ||
                   (cur >= BAG_AT_GRID && cur < BAG_AT_RESULT && (kind == AT_BENCH || in_small(cur - BAG_AT_GRID))) ||
                   (kind == AT_BAG && cur >= BAG_AT_WORN && cur < BAG_AT_OVEN);
}

#define BIG_CELL 26                      /* where what is made comes out */

/* a box's top left and size; row: the first row of recipes in sight */
static int box_at(int kind, int row, int cur, int *x, int *y)
{
    const int alone = box_slots(kind) || kind == AT_OVEN || kind == AT_STAND || kind == AT_ANVIL, px = alone ? ALONE_X : MAIN_X, py = alone ? box_top(kind) : TOP_Y;
    if (cur >= BAG_AT_STAND) {
        static const uint8_t AT[BREW_SLOTS][2] = {{55, 46}, {78, 53}, {101, 46}, {78, 14}, {16, 14}};
        *x = px + AT[cur - BAG_AT_STAND][0], *y = py + AT[cur - BAG_AT_STAND][1];
    } else if (cur >= BAG_AT_OVEN) {
        static const uint8_t AT[OVEN_SLOTS][3] = {{55, 16, UI_CELL}, {55, 52, UI_CELL}, {111, 30, BIG_CELL}};
        const uint8_t *const at = AT[cur - BAG_AT_OVEN];
        *x = px + at[0], *y = py + at[1];
        return at[2];
    } else if (cur == BAG_AT_WORN + WORN_ARM) {         /* the shield: at your side */
        *x = px + 77, *y = py + 61;
    } else if (cur >= BAG_AT_WORN) {
        *x = px + 7, *y = py + 7 + (cur - BAG_AT_WORN) * UI_CELL;
    } else if (cur >= BAG_AT_CHEST) {
        const int c = cur - BAG_AT_CHEST, across = kind == AT_NINE ? 3 : kind == AT_PACK ? 5 : 9;
        *x = px + (kind == AT_NINE ? 61 : kind == AT_PACK ? 43 : kind == AT_HOPPER ? 43 : 7) + c % across * UI_CELL;
        *y = py + (kind == AT_NINE || kind == AT_PACK ? 16 : kind == AT_HOPPER ? 19 : 17) + c / across * UI_CELL;
    } else if (cur < BAG_AT_SLOTS) {
        *x = BOOK_X + 7 + cur % BOOK_COLS * UI_CELL, *y = TOP_Y + 17 + (cur / BOOK_COLS - row) * UI_CELL;
    } else if (cur < BAG_AT_GRID) {
        const int c = cur - BAG_AT_SLOTS;
        *x = px + 7 + c % 9 * UI_CELL, *y = py + box_bag(kind) + c / 9 * UI_CELL + (c >= 27 ? 4 : 0);
    } else if (kind == AT_ANVIL) {
        *x = px + (cur == BAG_AT_RESULT ? 129 : cur == BAG_AT_GRID ? 26 : 75), *y = py + (cur == BAG_AT_RESULT ? 38 : 42);
        return cur == BAG_AT_RESULT ? BIG_CELL : UI_CELL;
    } else if (cur < BAG_AT_RESULT) {
        const int c = cur - BAG_AT_GRID;
        *x = px + (kind == AT_BENCH ? 29 : 97) + c % 3 * UI_CELL, *y = py + (kind == AT_BENCH ? 16 : 17) + c / 3 * UI_CELL;
    } else if (kind == AT_BENCH) {
        *x = px + 119, *y = py + 30;
        return BIG_CELL;
    } else {
        *x = px + 153, *y = py + 27;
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
        const int all = box_slots(kind_of(g));
        if (from >= BAG_SLOTS)
            slots_put(g->inv, BAG_SLOTS, a);
        else
            slots_put(g->chests.all[g->chest].s, all < CHEST_SLOTS ? all : CHEST_SLOTS, a);
        if (from < BAG_SLOTS && g->chest2 >= 0 && a->count)
            slots_put(g->chests.all[g->chest2].s, CHEST_SLOTS, a);
        if (a->count)
            game_note(g, from >= BAG_SLOTS ? "Your bag is full" : g->box > BOX_BIG ? "It is full" : "The chest is full");
        return;
    }
    if (from >= SLOT_WORN) {                      /* taken off, or out of the furnace */
        inv_put(g->inv, a);
        if (a->count)
            game_note(g, "Your bag is full");
        return;
    }
    if (g->stand >= 0) {
        int to = -1;
        for (int k = 0; k < BREW_BOTTLES && item_potion(a->item) && to < 0; k++)
            to = slot_at(g, SLOT_STAND + k)->count ? -1 : k;
        if (a->item == I_EMBER_POWDER && slot_at(g, SLOT_STAND + BREW_FUEL)->count < STACK_MAX)
            to = BREW_FUEL;
        else if (brew_goes_in(a->item))
            to = BREW_IN;
        if (to < 0)
            game_note(g, item_potion(a->item) ? "It holds three bottles" : "Nothing is brewed from that");
        else if (!put(a, slot_at(g, SLOT_STAND + to), STACK_MAX))
            game_note(g, "That slot is taken");
        return;
    }
    if (g->anvil) {
        if (from >= BAG_SLOTS)
            inv_put(g->inv, a);
        else if (g->grid[0].count && g->grid[1].count && g->grid[1].item != a->item)
            game_note(g, "Both places are taken");
        else
            put(a, &g->grid[g->grid[0].count ? 1 : 0], STACK_MAX);
        return;
    }
    if (g->oven >= 0) {
        const int to = takes(SLOT_OVEN + OVEN_IN, a->item) ? OVEN_IN : takes(SLOT_OVEN + OVEN_FUEL, a->item) ? OVEN_FUEL : -1;
        if (to < 0)
            game_note(g, "It neither burns nor bakes");
        else if (!put(a, slot_at(g, SLOT_OVEN + to), STACK_MAX))
            game_note(g, "That slot is taken");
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
    append(line, &i, "Made ");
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
        game_note(g, "Make that at a workbench");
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
        game_note(g, inv_room(inv, r->item) < r->count ? "Your bag is full" : "Not enough to make that");
}

static void make_from_grid(Game *g, int all)
{
    const int q = grid_match(g->grid);
    if (q < 0)
        return;
    int n = 0, rc;
    do {
        uint32_t pot = vase_of_grid(g->grid);
        pot = pot & 15 && pot & 240 && pot & 3840 && pot & 61440;
        rc = grid_make(g->inv, g->grid);
        if (!rc && pot)
            deed_do(g, DEED_POT);
        n += rc == 0 ? RECIPES[q].count : 0;
    } while (all && rc == 0 && grid_match(g->grid) == q && n + RECIPES[q].count <= item_stack(RECIPES[q].item));
    if (n)
        note_made(g, n, RECIPES[q].item);
    else
        game_note(g, "Your bag is full");
}

/* so many levels less, as far into the next as before */
static void levels_pay(Game *g, int levels)
{
    int into, of;
    const int level = xp_level(g->xp, &into, &of), to = level > levels ? level - levels : 0;
    g->xp = xp_for(to) + into * (xp_for(to + 1) - xp_for(to)) / of;
}

/* What lies on the anvil becomes one; one time in eight that wears the anvil, and in the end it breaks. */
static void make_on_anvil(Game *g)
{
    Slot out;
    int levels, uses, into, of;
    if (!anvil_makes(&g->grid[0], &g->grid[1], &out, &levels, &uses)) {
        game_note(g, g->grid[0].count && g->grid[1].count ? "Those two don't go together" : "Two things go on an anvil");
        return;
    }
    const int free = g->mode == MODE_CREATIVE, forged = item_emberite(out.item) && !item_emberite(g->grid[0].item);
    if (forged && !free && !inv_count(g->inv, I_PATTERN)) {
        game_note(g, "It takes an emberite pattern too");
        return;
    }
    if (!free && xp_level(g->xp, &into, &of) < levels) {
        game_note(g, "You need more experience");
        return;
    }
    Slot b = g->grid[1];
    b.count = (uint8_t)(b.count - uses);
    if (!b.count)
        memset(&b, 0, sizeof b);
    inv_put(g->inv, &out);
    if (out.count) {
        game_note(g, "Your bag is full");
        return;
    }
    memset(&g->grid[0], 0, sizeof g->grid[0]), g->grid[1] = b;
    if (!free)
        levels_pay(g, levels);
    if (forged && !free)
        inv_take(g->inv, I_PATTERN, 1);
    if (forged)
        deed_do(g, DEED_EMBERITE);
    g->changes++;
    game_note(g, "It rings, and it is done");
    if (!free && game_rnd(g) % 8 == 0)
        game_anvil_worn(g);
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
            else if (g->anvil)
                make_on_anvil(g);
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
        game_note(g, s >= SLOT_OVEN ? "It doesn't go there" : "That is not worn there");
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
    Item list[I_END];
    if (in->block_delta)
        g->all_tab = (g->all_tab + (in->block_delta > 0 ? 1 : ALL_TABS - 1)) % ALL_TABS, g->bag_cur = g->book_row = 0;
    const int n = bag_creative_tab(g->all_tab, list);
    int c = g->bag_cur + in->nav_x + in->nav_y * ALL_COLS;
    if (c < 0 || c >= n)
        c = in->nav_y > 0 ? n - 1 : in->nav_y < 0 ? 0 : g->bag_cur;
    g->bag_cur = c < n ? c : n - 1;
    const int row = g->bag_cur / ALL_COLS;
    g->book_row = row < g->book_row ? row : row >= g->book_row + ALL_ROWS ? row - ALL_ROWS + 1 : g->book_row;
    g->slot = (g->slot + in->hotbar_delta + HOTBAR_SLOTS) % HOTBAR_SLOTS;
    if (in->ok) {
        g->inv[g->slot] = bag_new(list[g->bag_cur], 1);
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
    Rune r = {0, 0, from, k + 1, k + 1};
    uint32_t h = (g->rune_seed ^ (uint32_t)(item == I_RUNE_BOOK ? 0 : item) * 40503u) + (uint32_t)k * 2654435761u;
    h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12;
    r.enchant = item == I_RUNE_BOOK ? 0 : runes_roll(item, from, 0, h, &r.first);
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
    if (s->count && s->enchant && !item_tagged(s->item))
        game_note(g, "It has runes already. An anvil adds more");
    else if (!r.enchant)
        game_note(g, "Hold a tool, a weapon, armour or a book");
    else if (!free && level < r.from)
        game_note(g, "You need more experience");
    else if (!free && inv_count(g->inv, I_CRYSTAL) < r.crystals)
        game_note(g, "You need more crystals");
    else {
        if (s->item == I_BOOK) {                    /* one of them becomes a book of runes */
            Slot book = {.item = I_RUNE_BOOK, .count = 1, .enchant = r.enchant};
            if (s->count == 1) {
                *s = book;
            } else {
                inv_put(g->inv, &book);
                if (book.count) {
                    game_note(g, "Your bag is full");
                    return;
                }
                s->count--;
            }
        } else {
            s->enchant = r.enchant;
        }
        if (!free)
            inv_take(g->inv, I_CRYSTAL, r.crystals), levels_pay(g, r.levels);
        g->rune_seed = g->rune_seed * 1664525u + 1013904223u;
        g->changes++;
        game_note(g, "The rune glows");
    }
}

#define TRADE_ROWS 6
/* one of the folk, or a stonecutter: what it would give for what; bag_cur is which */
static void trade_update(Game *g, const Input *in)
{
    Offer list[OFFERS_MAX];
    int n = folk_offers(g, list);
    if (!n)
        return;
    g->bag_cur = clampi(g->bag_cur + in->nav_y + TRADE_ROWS * in->nav_x, 0, n - 1);
    g->trade_top = clampi(g->trade_top, g->bag_cur - TRADE_ROWS + 1, g->bag_cur);
    const int many = in->block_delta > 0, cut = g->trade == TRADE_CUTTER;       /* times: as often as it goes */
    if (!in->ok && !many)
        return;
    const int free = g->mode == MODE_CREATIVE, row = list[g->bag_cur].row;
    int done = 0;
    for (; done < (many ? 64 : 1); done++) {
        n = folk_offers(g, list);
        int k = 0;
        while (k < n && list[k].row != row)
            k++;
        if (k == n)                                      /* (the last of it is cut) */
            break;
        const Offer *const o = &list[k];
        const char *const no = o->sold ? "Sold out. Come back later" : !free && inv_count(g->inv, o->want) < o->wants ? "You have too few for that"
                             : !free && inv_room(g->inv, o->give.item) < (int)o->give.count ? "Your bag is full" : 0;
        if (no) {
            if (!done)
                game_note(g, no);
            break;
        }
        if (!free) {
            Slot give = o->give;
            inv_take(g->inv, o->want, o->wants);
            inv_put(g->inv, &give);
            if (!cut)
                g->xp = g->xp + 4 < XP_MAX ? g->xp + 4 : XP_MAX;
        }
        if (!free || !cut)
            folk_sold(g, o);
    }
    if (done)
        g->changes++, game_note(g, cut ? "Cut" : "A fair trade!");
    n = folk_offers(g, list);
    g->bag_cur = clampi(g->bag_cur, 0, n ? n - 1 : 0), g->trade_top = clampi(g->trade_top, g->bag_cur - TRADE_ROWS + 1, g->bag_cur);
}

/* Writing on a sign: Enter goes to the next line, and from the last one it is done. */
static void sign_update(Game *g, const Input *in)
{
    if (in->typed)
        sign_type(&g->signs.all[g->sign], g->sign_line, in->typed);
    g->sign_line = clampi(g->sign_line + in->nav_y, 0, SIGN_LINES - 1);
    if (in->ok && ++g->sign_line == SIGN_LINES)
        bag_close(g);
}

void sign_board(uint16_t *fb, const Sign *s, int at, int x, int y)
{
    const int w = SIGN_LETTERS * 7 + 14, h = SIGN_LINES * 11 + 12, x0 = x - w / 2;
    draw_fill(fb, x0 - 1, y - 1, w + 2, h + 2, RGB(58, 42, 22));
    for (int row = 0; row < h; row++) {               /* boards, their seams and a little grain */
        const int in = row % 14;
        const uint16_t c = in == 13 ? RGB(110, 82, 46) : in == 0 ? RGB(188, 152, 98) : in % 5 == 3 ? RGB(158, 126, 76) : RGB(170, 136, 84);
        draw_fill(fb, x0, y + row, w, 1, c);
    }
    draw_fill(fb, x0, y, 1, h, RGB(188, 152, 98)), draw_fill(fb, x0 + w - 1, y, 1, h, RGB(126, 96, 56));
    for (int k = 0; k < SIGN_LINES; k++) {
        const int tw = draw_text_width(s->line[k], 1), tx = x - tw / 2, ty = y + 8 + 11 * k;
        draw_text(fb, s->line[k], tx, ty, 1, RGB(24, 16, 8));
        if (k == at)
            draw_fill(fb, tx + tw + 1, ty - 1, 1, 9, RGB(24, 16, 8)), draw_text(fb, ">", x0 + 3, ty, 1, RGB(24, 16, 8));
    }
}

static void sign_draw(Game *g, uint16_t *fb)
{
    ui_centred(fb, "What the sign says", SCREEN_W / 2, 66, UI_WHITE);
    sign_board(fb, &g->signs.all[g->sign], g->sign_line, SCREEN_W / 2, 84);
    ui_centred(fb, "Type with the letter keys    del: one back", SCREEN_W / 2, 152, UI_GREY);
    ui_centred(fb, "Enter: next line    Esc: done", SCREEN_W / 2, 164, UI_GREY);
}

void bag_update(Game *g, const Input *in)
{
    if (g->sign >= 0) {
        sign_update(g, in);
    } else if (g->trade) {
        trade_update(g, in);
    } else if (g->runes) {
        runes_update(g, in);
    } else if (g->oven >= 0 || g->stand >= 0 || g->anvil) {
        survival_update(g, in);
    } else if (g->chest >= 0) {
        Slot was[2][CHEST_SLOTS];
        const int of[2] = {g->chest, g->chest2};
        for (int k = 0; k < 2 && of[k] >= 0; k++)
            memcpy(was[k], g->chests.all[of[k]].s, sizeof was[k]);
        survival_update(g, in);
        for (int k = 0; k < 2 && of[k] >= 0; k++)
            g->chest_moved |= memcmp(was[k], g->chests.all[of[k]].s, sizeof was[k]) != 0;
    } else if (g->mode == MODE_CREATIVE && !g->bench)
        creative_update(g, in);
    else
        survival_update(g, in);
}

void bag_close(Game *g)
{
    if (g->anvil > 1)
        game_anvil_sparks(g);
    grid_return(g->inv, g->grid);
    if (g->chest >= 0) {
        if (g->chest_moved)
            g->changes++;               /* worth saving */
        else                            /* only looked at: as it was made (the later one first: the last takes its number) */
            for (int k = 0, second = g->chest2 > g->chest; k < 2; k++, second = !second)
                if (g->chest_new >> second & 1)
                    chests_drop(&g->chests, second ? g->chest2 : g->chest);
        g->chest = g->chest2 = -1, g->bag_cur = 0;
    }
    if (g->sign >= 0) {
        if (sign_blank(&g->signs.all[g->sign]))
            signs_drop(&g->signs, g->sign);
        g->sign = -1, g->changes++, g->bag_cur = 0;
    }
    if (g->oven >= 0 || g->stand >= 0 || g->runes || g->trade)
        g->changes++, g->oven = g->stand = -1, g->runes = g->trade = 0, g->bag_cur = 0;
    if (g->bench && g->mode == MODE_CREATIVE)
        g->bag_cur = 0;
    g->bench = 0;
    if (g->anvil)
        g->anvil = 0, g->changes++, g->bag_cur = 0;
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
        MIX(g->inv[i].item), MIX(g->inv[i].count), MIX(g->inv[i].wear), MIX(g->inv[i].enchant);
    for (int i = 0; i < WORN_SLOTS; i++)
        MIX(g->worn[i].item), MIX(g->worn[i].wear), MIX(g->worn[i].enchant);
    MIX(g->book_row), MIX(g->all_tab), MIX(g->oven), MIX(g->runes), MIX(g->bench), MIX(g->trade), MIX(g->anvil);
    MIX(g->trade_top), MIX(g->folk.trades);
    if (g->trade > 0 && g->trade <= FOLK_JOBS)
        MIX(g->folk.f[g->trade_who].half);
    if (g->runes || g->anvil)
        MIX(g->xp);
    if (g->oven >= 0) {
        const Furnace *f = &g->furnaces.all[g->oven];
        for (int i = 0; i < OVEN_SLOTS; i++)
            MIX(f->s[i].item), MIX(f->s[i].count);
        MIX(f->burn_of ? f->burn_ms * 14 / f->burn_of : 0), MIX(f->cook_ms * 24 / COOK_MS);
    }
    MIX(g->stand);
    if (g->stand >= 0) {
        const Brewer *b = &g->brewers.all[g->stand];
        for (int i = 0; i < BREW_SLOTS; i++)
            MIX(b->s[i].item), MIX(b->s[i].count), MIX(b->s[i].enchant);
        MIX(b->fuel), MIX((b->ms + 199) / 200);         /* (its bubbles rise) */
    }
    for (int i = 0; i < GRID_CELLS; i++)
        MIX(g->grid[i].item), MIX(g->grid[i].count), MIX(g->grid[i].wear), MIX(g->grid[i].enchant);
    MIX(g->chest), MIX(g->chest2), MIX(g->sign), MIX(g->sign_line);
    for (int k = 0; k < 2; k++)
        for (int i = 0, c = k ? g->chest2 : g->chest; i < CHEST_SLOTS && c >= 0; i++)
            MIX(g->chests.all[c].s[i].item), MIX(g->chests.all[c].s[i].count), MIX(g->chests.all[c].s[i].wear), MIX(g->chests.all[c].s[i].enchant);
    for (int k = 0; k < SIGN_LINES && g->sign >= 0; k++)
        for (const char *c = g->signs.all[g->sign].line[k]; *c || (MIX(255), 0); c++)
            MIX(*c);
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

#define PICKED RGB(206, 210, 236)        /* a slot under the cursor */

/* ... in a box of any size */
static void box_things(uint16_t *fb, const Slot *s, int x, int y, int size, int picked)
{
    ui_slot(fb, x, y, size, picked ? PICKED : UI_SLOT);
    slot_things(fb, s, x + (size - UI_CELL) / 2, y + (size - UI_CELL) / 2);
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
    static const char *const use[6] = {"", "Quicker at rock and ore", "Quicker at wood", "Quicker at earth and sand",
                                       "Against monsters", "Turns earth into soil for seeds"};
    const int tool = item_tool(a->item, &level), points = item_food(a->item) ? item_food(a->item) : item_armour(a->item);
    line[0] = 0;
    if (item_potion(a->item))
        brew_tell(a, line, sizeof line);
    else if (tool)
        append(line, &i, use[tool]);
    else if (points)
        append(line, &i, "+"), append(line, &i, fmt_int(num, points)), append(line, &i, item_food(a->item) ? " Food" : " Armour");
    else if (item_smelted(a->item))
        append(line, &i, "A furnace makes it "), append(line, &i, item_name(item_smelted(a->item)));
    else if (item_burns(a->item))
        append(line, &i, "Burns in a furnace");
    else if (a->item == I_HORN)
        append(line, &i, "It calls nobody any more");
    else if (a->item == I_BOW)
        append(line, &i, "Hold Enter, let go to shoot");
    else if (a->item == I_CROSSBOW)
        append(line, &i, "Hold Enter to load it");
    else if (a->item == I_LOADED || a->item == I_ROCKET_BOW)
        append(line, &i, "Enter: shoot");
    else if (a->item == I_SHIELD)
        append(line, &i, "On your arm: hold Enter to block");
    else if (a->item == I_CHARM)
        append(line, &i, "In hand or at your side: it saves you once");
    else if (a->item == I_TRIDENT)
        append(line, &i, "Hold Enter, let go to throw");
    else if (a->item == I_EMBERITE)
        append(line, &i, "An anvil puts it on umbrite things");
    else if (a->item == I_PATTERN)
        append(line, &i, "In your bag as an anvil forges emberite");
    else if (a->item == I_BOTTLE)
        append(line, &i, "Enter at water fills it");
    else if (a->item == I_BREWER)
        append(line, &i, "Potions are brewed on it");
    else if (brew_goes_in(a->item))
        append(line, &i, "Goes into potions");
    else if (a->item == I_SHEARS)
        append(line, &i, "For sheep, leaves and grass");
    else if (a->item == I_BOOK)
        append(line, &i, "A rune table writes runes in it");
    else if (a->item == I_RUNE_BOOK)
        append(line, &i, "An anvil puts them on a thing");
    else if (a->item >= I_ANVIL && a->item < I_ANVIL + 3)
        append(line, &i, "Mends and joins things");
    return line;
}

/* The box that tells about a thing, beside the slot (x, y, size) it lies in; empty: `if_empty`
 * (0: no box at all). */
static void tell(uint16_t *fb, const Slot *a, int x, int y, int size, const char *if_empty)
{
    char lasts[40], num[12];
    const char *line[3 + ENCHANTS];
    uint16_t colour[3 + ENCHANTS];
    int n = 0;
    if (a->count) {
        const int rune = a->enchant && !item_tagged(a->item);
        line[n] = item_name(a->item), colour[n++] = rune ? RGB(85, 255, 255) : UI_WHITE;
        for (int k = 1; k < ENCHANTS && rune; k++)
            if (enchant_level(a->enchant, k))
                line[n] = enchant_name(ENCHANT(k, enchant_level(a->enchant, k))), colour[n++] = UI_GREY;
        const char *const what = what_for(a);
        if (*what)
            line[n] = what, colour[n++] = UI_BLUE;
        if (item_life(a->item)) {
            int i = 0;
            lasts[0] = 0;
            append(lasts, &i, "Durability: "), append(lasts, &i, fmt_int(num, item_life(a->item) - a->wear));
            append(lasts, &i, " / "), append(lasts, &i, fmt_int(num, item_life(a->item)));
            line[n] = lasts, colour[n++] = UI_WHITE;
        }
    } else if (if_empty) {
        line[n] = if_empty, colour[n++] = UI_GREY;
    }
    if (!n)
        return;
    int w = 0;
    for (int k = 0; k < n; k++)
        w = draw_text_width(line[k], 1) > w ? draw_text_width(line[k], 1) : w;
    w += 10;
    const int h = 10 * n + (n > 1 ? 10 : 8);
    int tx = x + size + 5, ty = y - 6;
    if (tx + w > SCREEN_W - 2)
        tx = x - 5 - w;
    if (tx < 2)                                  /* no room on either side: over it */
        tx = clampi(x + size / 2 - w / 2, 2, SCREEN_W - 2 - w), ty = y - 5 - h;
    ty = clampi(ty, 2, KEYS_Y - 4 - h);
    ui_tip(fb, tx, ty, w, h);
    for (int k = 0; k < n; k++)
        ui_text(fb, line[k], tx + 5, ty + 5 + 10 * k + (k ? 2 : 0), colour[k]);
}

/* the line at the foot: what just happened, or what the keys do */
static void foot(const Game *g, uint16_t *fb, const char *keys)
{
    const int news = g->note_ms > 0 && g->note;
    ui_centred(fb, news ? g->note : keys, SCREEN_W / 2, KEYS_Y, news ? RGB(255, 236, 190) : UI_GREY);
}

#define KEYS_HELD "Enter: put all    +: one    %: half"

/* what a recipe makes and takes, under the panels */
static void about(const Game *g, uint16_t *fb, const Slot *all, const Recipe *r, int can)
{
    char line[48], num[12];
    int i = 0;
    const int x0 = BOOK_X + 7, y0 = ABOUT_Y + 6;
    ui_tip(fb, BOOK_X, ABOUT_Y, SCREEN_W - 2 * BOOK_X, 38);
    line[0] = 0;
    if (r->count > 1)
        append(line, &i, fmt_int(num, r->count)), append(line, &i, " ");
    append(line, &i, item_name(r->item));
    ui_text(fb, line, x0, y0, UI_WHITE);
    static const char *const state[3] = {"Not enough yet", "Makes the parts first", "Ready"};
    static const uint16_t colour[3] = {UI_BAD, UI_HALF, UI_GOOD};
    const int bench = !g->bench && !recipe_small(r);
    const char *const how = bench ? "Needs a workbench" : state[can];
    ui_text(fb, how, SCREEN_W - x0 - draw_text_width(how, 1), y0, colour[bench ? CAN_NOT : can]);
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
        ui_text(fb, line, x + 19, y0 + 16, have >= r->need_n[k] ? UI_GREY : UI_BAD);
        x += 19 + draw_text_width(line, 1) + 10;
    }
}

/* an arrow 22 long round row y, its first `on` columns alight */
static void arrow(uint16_t *fb, int x, int y, int on)
{
    for (int k = 0; k < 22; k++) {
        const int half = k < 14 ? 2 : 22 - k;
        draw_fill(fb, x + k, y - half, 1, 2 * half, k < on ? UI_WHITE : UI_SLOT);
    }
}

/* You from the front, two pixels a dot, with what you wear and hold, in a dark window 51 x 72. */
static void figure(const Game *g, uint16_t *fb, int x, int y)
{
    static const uint8_t SHIRT[3] = {38, 132, 138}, SLEEVE[3] = {32, 116, 124}, BELT[3] = {116, 80, 48}, TROUSERS[3] = {74, 70, 118},
                         BOOT[3] = {86, 62, 46}, TONE[3] = {206, 152, 116};
    static const uint8_t METAL[6][3] = {{152, 92, 52}, {214, 122, 78}, {216, 216, 222}, {74, 208, 192}, {84, 72, 76}, {246, 198, 62}};
    ui_well(fb, x, y, 51, 72, 0);
    const uint8_t *on[ARMOUR_SLOTS];
    for (int k = 0; k < ARMOUR_SLOTS; k++)
        on[k] = g->worn[k].count ? METAL[g->worn[k].item >= I_CLAD && g->worn[k].item < I_CLAD + 4 ? 4 : g->worn[k].item == I_GOLD_HELM ? 5 : (g->worn[k].item - I_ARMOUR) / 4 & 3] : 0;
    for (int r = 0; r < 32; r++)
        for (int c = 0; c < 16; c++) {
            const int middle = c >= 4 && c < 12, limb = !middle || r >= 20;
            if (!middle && (r < 8 || r >= 20))
                continue;
            const uint8_t *of = TONE;
            int light = 16 - SKIN[SK_CLOTH].px[(r & 15) * 16 + c];           /* its weave */
            if (r < 8) {                                                     /* the head */
                const int v = SKIN[SK_YOU_FACE].px[r * 16 + c - 4];
                of = v >= 3 ? SKIN[SK_YOU_FACE].own[v - 3] : TONE, light = 16 - (v < 3 ? 2 * v : 0);
                if (on[0] && (r < 3 || (r < 6 && (c == 4 || c == 11))))
                    of = on[0], light = r == 0 ? 18 : r == 2 ? 12 : 15;
            } else if (r < 20 && middle) {                                   /* the body */
                const int v = SKIN[SK_YOU_FRONT].px[(r - 8) * 16 + c - 4];
                of = r >= 18 ? BELT : v >= 3 ? SKIN[SK_YOU_FRONT].own[v - 3] : SHIRT;
                if (on[1] && r < 18)
                    of = on[1], light = r == 8 ? 18 : c == 7 || c == 8 ? 13 : r == 13 ? 12 : 15;
                else if (on[2] && r >= 18)
                    of = on[2], light = 14;
            } else if (r < 20) {                                             /* the arms */
                of = r < 11 ? SLEEVE : TONE;
                if (on[1] && r < 13)
                    of = on[1], light = r == 8 ? 18 : r == 12 ? 11 : 14;
            } else {                                                         /* the legs */
                of = r >= 29 ? BOOT : TROUSERS;
                if (on[3] && r >= 27)
                    of = on[3], light = r == 27 ? 17 : 14;
                else if (on[2] && r < 27)
                    of = on[2], light = r == 23 ? 12 : 15;
            }
            if (limb && (c == 3 || c == 7 || c == 15))                       /* one limb from the next */
                light -= 3;
            const int red = of[0] * light >> 4, green = of[1] * light >> 4, blue = of[2] * light >> 4;
            draw_fill(fb, x + 10 + 2 * c, y + 4 + 2 * r, 2, 2, RGB(red > 255 ? 255 : red, green > 255 ? 255 : green, blue > 255 ? 255 : blue));
        }
    if (g->inv[g->slot].count)
        draw_item(fb, g->inv[g->slot].item, x + 3, y + 36);
    if (g->worn[WORN_ARM].count)
        draw_item(fb, g->worn[WORN_ARM].item, x + 33, y + 34);
}

/* the bag's own slots, and which of them the hotbar has picked */
static void bag_rows(const Game *g, uint16_t *fb, int px, int py, int picked)
{
    for (int c = 0; c < BAG_SLOTS; c++) {
        const int x = px + 7 + c % 9 * UI_CELL, y = py + 83 + c / 9 * UI_CELL + (c >= 27 ? 4 : 0);
        box_things(fb, &g->inv[cell_slot(c)], x, y, UI_CELL, 0);
        if (picked && cell_slot(c) == g->slot)
            ui_cursor(fb, x, y, UI_CELL, UI_WHITE);
    }
}

/* every box of the screen with what lies in it, the cursor, and the stack in hand */
static void boxes(Game *g, uint16_t *fb, const char *if_empty)
{
    int x, y;
    const int kind = kind_of(g);
    for (int c = BAG_AT_SLOTS; c < BAG_AT_END; c++) {
        if (!is_box(kind, c) || c == BAG_AT_RESULT)
            continue;
        const int size = box_at(kind, 0, c, &x, &y);
        const Slot *const s = slot_at(g, cursor_slot(c));
        if (!s->count && c >= BAG_AT_WORN && c < BAG_AT_OVEN) {           /* what goes there, faint */
            const uint16_t under = c == g->bag_cur ? PICKED : UI_SLOT;
            ui_slot(fb, x, y, size, under);
            draw_item(fb, c == BAG_AT_WORN + WORN_ARM ? I_SHIELD : I_ARMOUR + 8 + c - BAG_AT_WORN, x + 1, y + 1);
            for (int k = 0; k < 256; k++) {
                uint16_t *const p = &fb[(y + 1 + k / 16) * SCREEN_W + x + 1 + k % 16];
                *p = *p == under ? *p : RGB(110, 110, 110);
            }
        } else {
            box_things(fb, s, x, y, size, c == g->bag_cur);
        }
        if (g->bag_held >= 0 && cursor_slot(c) == g->bag_held)            /* where the stack picked up came from */
            ui_cursor(fb, x, y, size, UI_HALF);
    }
    const int size = box_at(kind, g->book_row, g->bag_cur, &x, &y), s = cursor_slot(g->bag_cur);
    ui_cursor(fb, x, y, size, UI_WHITE);
    if (g->bag_held >= 0) {
        if (s != g->bag_held)
            slot_things(fb, slot_at(g, g->bag_held), x + 8, y - 8);
    } else if (s >= 0) {
        tell(fb, slot_at(g, s), x, y, size, if_empty);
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

    ui_panel(fb, BOOK_X, TOP_Y, BOOK_W, PANEL_H);
    ui_ink(fb, "Recipes", BOOK_X + 8, TOP_Y + 6);
    int can[RECIPES_MAX], ready = 0;
    for (int q = 0; q < RECIPE_COUNT; q++) {
        can[q] = recipe_can(all, &RECIPES[q], g->bench);
        ready += can[q] != CAN_NOT;
        if (q / BOOK_COLS < g->book_row || q / BOOK_COLS >= g->book_row + BOOK_ROWS)
            continue;
        static const uint16_t inside[3] = {RGB(160, 108, 108), RGB(184, 168, 104), RGB(174, 174, 174)};      /* red: not yet */
        box_at(kind_of(g), g->book_row, q, &x, &y);
        ui_slot(fb, x, y, UI_CELL, q == g->bag_cur ? PICKED : inside[can[q]]);
        draw_item(fb, RECIPES[q].item, x + 1, y + 1);
    }
    /* how far down the book this is */
    const int rows = (RECIPE_COUNT + BOOK_COLS - 1) / BOOK_COLS, bar = BOOK_ROWS * UI_CELL;
    draw_fill(fb, BOOK_X + 8 + BOOK_COLS * UI_CELL, TOP_Y + 17, 4, bar, UI_SLOT);
    draw_fill(fb, BOOK_X + 8 + BOOK_COLS * UI_CELL, TOP_Y + 17 + bar * g->book_row / rows, 4, bar * BOOK_ROWS / rows, UI_INK);
    char num[24];                       /* how many can be made */
    fmt_int(num, ready);
    int end = 0;
    while (num[end])
        end++;
    append(num, &end, " ready");
    ui_ink(fb, num, BOOK_X + 7 + BOOK_COLS * UI_CELL - draw_text_width(num, 1), TOP_Y + 6);

    ui_panel(fb, MAIN_X, TOP_Y, PANEL_W, PANEL_H);
    ui_ink(fb, "Crafting", MAIN_X + (g->bench ? 28 : 97), TOP_Y + 6);
    if (g->bench)
        ui_ink(fb, "Inventory", MAIN_X + 8, TOP_Y + 73);
    else
        figure(g, fb, MAIN_X + 25, TOP_Y + 7);
    arrow(fb, MAIN_X + (g->bench ? 90 : 134) - (g->bench ? 0 : 1), TOP_Y + (g->bench ? 43 : 36), 0);
    boxes(g, fb, 0);

    /* with nothing in the grid, the recipe picked shows how it lies there */
    const int match = grid_match(g->grid);
    const Recipe *const picked = g->bag_cur < RECIPE_COUNT ? &RECIPES[g->bag_cur] : 0;
    const int pattern = picked && !in_grid;
    Item want[GRID_CELLS] = {0};
    if (pattern)
        recipe_layout(picked, want);
    if (pattern && !g->bench) {           /* in the bag: moved into its 2 x 2, or too big for it */
        if (!recipe_small(picked))
            memset(want, 0, sizeof want);
        while (picked && recipe_small(picked) && !want[0] && !want[1] && !want[2])
            memmove(want, want + 3, 6 * sizeof *want), memset(want + 6, 0, 3 * sizeof *want);
        while (picked && recipe_small(picked) && !want[0] && !want[3] && !want[6])
            for (int k = 0; k < GRID_CELLS; k++)
                want[k] = k % 3 < 2 ? want[k + 1] : 0;
    }
    for (int k = 0; k < GRID_CELLS; k++)
        if (want[k] && is_box(kind_of(g), BAG_AT_GRID + k)) {
            box_at(kind_of(g), g->book_row, BAG_AT_GRID + k, &x, &y);
            ui_slot(fb, x, y, UI_CELL, can[g->bag_cur] == CAN_NOT ? RGB(150, 92, 92) : UI_SLOT);
            draw_item(fb, shown_as(all, want[k]), x + 1, y + 1);
        }
    /* what comes out */
    const int size = box_at(kind_of(g), 0, BAG_AT_RESULT, &x, &y);
    ui_slot(fb, x, y, size, match < 0 && pattern && can[g->bag_cur] == CAN_NOT ? RGB(150, 92, 92) : UI_SLOT);
    const Recipe *const out = match >= 0 ? &RECIPES[match] : pattern ? picked : 0;
    if (out) {
        const Slot made = {.item = out->item, .count = out->count};
        slot_things(fb, &made, x + (size - UI_CELL) / 2, y + (size - UI_CELL) / 2);
    }
    if (g->bag_cur == BAG_AT_RESULT)
        ui_cursor(fb, x, y, size, UI_WHITE);
    if (g->bag_held < 0 && (picked || (g->bag_cur == BAG_AT_RESULT && match >= 0)))
        about(g, fb, all, picked ? picked : &RECIPES[match], picked ? can[g->bag_cur] : CAN_NOW);
    foot(g, fb, cursor_slot(g->bag_cur) < 0 ? "Enter: make    *: make many    Tab: close"
                : g->bag_held >= 0 ? KEYS_HELD : "Enter: pick up    *: send across    Tab: close");
}

static void chest_draw(Game *g, uint16_t *fb)
{
    const int oven = g->oven >= 0, kind = kind_of(g), top = box_top(kind);
    ui_panel(fb, ALONE_X, top, PANEL_W, box_bag(kind) + 83);
    if (oven) {
        const Furnace *f = &g->furnaces.all[g->oven];
        ui_ink(fb, "Furnace", (SCREEN_W - draw_text_width("Furnace", 1)) / 2, ALONE_Y + 6);
        arrow(fb, ALONE_X + 80, ALONE_Y + 43, f->cook_ms * 22 / COOK_MS);
        /* the fire, burning down */
        const int high = f->burn_of ? f->burn_ms * 14 / f->burn_of : 0;
        for (int py = 0; py < 14; py++)
            for (int px = 0; px < 14; px++) {
                const uint16_t c = SPRITE_PIXELS[SPR_FLAME][(1 + py * 9 / 14) * 16 + 3 + px * 9 / 14];
                if (c != SPRITE_KEY)
                    fb[(ALONE_Y + 36 + py) * SCREEN_W + ALONE_X + 57 + px] = f->burn_ms > 0 && 14 - py <= high + 1 ? c : UI_SLOT;
            }
    } else {
        static const char *const NAME[] = {"Chest", "Large Chest", "Hopper", "Dispenser", "Dropper", "Donkey"};
        ui_ink(fb, NAME[g->box], kind == AT_NINE ? (SCREEN_W - draw_text_width(NAME[g->box], 1)) / 2 : ALONE_X + 8, top + 6);
    }
    ui_ink(fb, "Inventory", ALONE_X + 8, top + box_bag(kind) - 10);
    const int s = cursor_slot(g->bag_cur);
    const Slot *const on = slot_at(g, s);
    boxes(g, fb, s == SLOT_OVEN + OVEN_FUEL ? "Fuel" : s == SLOT_OVEN + OVEN_IN ? "What is to be baked" : 0);
    const int in = oven && on->count && s < BAG_SLOTS;
    foot(g, fb, g->bag_held >= 0 ? KEYS_HELD : !on->count ? "Enter: pick up    Esc: close"
                : in && takes(SLOT_OVEN + OVEN_IN, on->item) ? "Enter: pick up    *: put it in to bake    Esc: close"
                : in && takes(SLOT_OVEN + OVEN_FUEL, on->item) ? "Enter: pick up    *: put it in to burn    Esc: close"
                : in ? "Enter: pick up    Esc: close" : s < BAG_SLOTS ? g->box > BOX_BIG ? "Enter: pick up    *: put it in    Esc: close" : "Enter: pick up    *: into the chest    Esc: close" : "Enter: pick up    *: into your bag    Esc: close");
}

/* The brewing stand: what goes in at the top, the pipes down to three bottles, the powder at the left. */
static void stand_draw(Game *g, uint16_t *fb)
{
    const Brewer *const b = &g->brewers.all[g->stand];
    const int px = ALONE_X, py = ALONE_Y, s = cursor_slot(g->bag_cur), done = b->ms ? BREW_MS - b->ms : 0;
    char line[64], secs[12];
    ui_panel(fb, px, py, PANEL_W, PANEL_H);
    ui_ink(fb, "Brewing Stand", px + 8 + (PANEL_W - 16 - draw_text_width("Brewing Stand", 1)) / 2, py + 4);
    /* the pipes */
    const uint16_t pipe = RGB(120, 120, 120), lit = RGB(224, 166, 60);
    const uint16_t c = b->ms ? lit : pipe;
    draw_fill(fb, px + 86, py + 33, 2, 20, c);
    draw_fill(fb, px + 63, py + 39, 48, 2, c), draw_fill(fb, px + 63, py + 39, 2, 7, c), draw_fill(fb, px + 109, py + 39, 2, 7, c);
    /* the powder that burns: 20 brews of it */
    ui_well(fb, px + 15, py + 35, 20, 6, UI_SLOT);
    if (b->fuel)
        draw_fill(fb, px + 16, py + 36, (18 * b->fuel + BREW_FUEL_FOR - 1) / BREW_FUEL_FOR, 4, lit);
    /* how far it is: an arrow filling downwards, and bubbles */
    for (int k = 0; k < 26; k++) {
        const int half = k < 19 ? 2 : 26 - k;
        draw_fill(fb, px + 130 - half, py + 14 + k, 2 * half, 1, k < done * 26 / BREW_MS ? UI_WHITE : UI_SLOT);
    }
    for (int k = 0; k < 5 && b->ms; k++) {
        const int up = (done / 200 + k * 5) % 24;
        draw_frame(fb, px + 60 + (k * 7 + up / 6) % 12, py + 35 - up, 3, 3, UI_WHITE);
    }
    ui_ink(fb, "Inventory", px + 8, py + 73);
    boxes(g, fb, s == SLOT_STAND + BREW_FUEL ? "Ember powder burns here" : s == SLOT_STAND + BREW_IN ? "What goes into the bottles"
                 : s >= SLOT_STAND ? "A bottle of water" : 0);
    /* in words: what comes of it, or what it wants */
    Slot to = {0};
    int bottles = 0, makes = 0;
    for (int k = BREW_BOTTLES - 1; k >= 0; k--)
        bottles += b->s[k].count > 0, makes |= b->s[BREW_IN].count && brew_makes(&b->s[k], b->s[BREW_IN].item, &to);
    ui_tip(fb, px - 24, py + PANEL_H + 4, PANEL_W + 48, 28);
    if (makes) {
        ui_text(fb, item_name(to.item), px - 18, py + PANEL_H + 9, UI_WHITE);
        brew_tell(&to, line, sizeof line);
        ui_text(fb, line, px - 18, py + PANEL_H + 20, UI_BLUE);
        int i = 0;
        const char *at = b->ms ? fmt_int(secs, (b->ms + 999) / 1000) : "No powder";
        line[0] = 0, append(line, &i, at), append(line, &i, b->ms ? " s" : "");
        ui_text(fb, line, px + PANEL_W + 18 - draw_text_width(line, 1), py + PANEL_H + 9, b->ms ? UI_GOOD : UI_BAD);
    } else {
        ui_text(fb, !bottles ? "Put in up to three bottles of water." : b->s[BREW_IN].count ? "That makes nothing of these bottles." : "Something has to go in at the top.", px - 18, py + PANEL_H + 9, UI_GREY);
        ui_text(fb, "Ember wart goes in first.", px - 18, py + PANEL_H + 20, UI_GREY);
    }
    foot(g, fb, g->bag_held >= 0 ? KEYS_HELD : slot_at(g, s)->count && s < BAG_SLOTS ? "Enter: pick up    *: into the stand    Esc: close"
                : slot_at(g, s)->count ? "Enter: pick up    *: into your bag    Esc: close" : "Enter: pick up    Esc: close");
}

/* The anvil: a thing, what is added to it, and what they make. */
static void anvil_draw(Game *g, uint16_t *fb)
{
    const int px = ALONE_X, py = ALONE_Y, s = cursor_slot(g->bag_cur), free = g->mode == MODE_CREATIVE;
    char line[64], num[12];
    int levels, uses, into, of, x, y, i = 0;
    Slot out;
    const int both = g->grid[0].count && g->grid[1].count, makes = anvil_makes(&g->grid[0], &g->grid[1], &out, &levels, &uses);
    const int forged = makes && item_emberite(out.item) && !item_emberite(g->grid[0].item);
    const int can = makes && (free || (forged ? inv_count(g->inv, I_PATTERN) > 0 : xp_level(g->xp, &into, &of) >= levels));
    ui_panel(fb, px, py, PANEL_W, PANEL_H);
    ui_ink(fb, "Anvil", px + 8, py + 6);
    append(line, &i, "Level "), append(line, &i, fmt_int(num, xp_level(g->xp, &into, &of)));
    ui_ink(fb, line, px + PANEL_W - 8 - draw_text_width(line, 1), py + 6);
    draw_fill(fb, px + 55, py + 50, 10, 2, UI_INK), draw_fill(fb, px + 59, py + 46, 2, 10, UI_INK);
    arrow(fb, px + 100, py + 51, can ? 22 : 0);
    if (both && !makes)
        for (int k = 0; k < 14; k++)
            draw_fill(fb, px + 103 + k, py + 44 + k, 2, 1, UI_BAD), draw_fill(fb, px + 117 - k, py + 44 + k, 2, 1, UI_BAD);
    ui_ink(fb, "Inventory", px + 8, py + 73);
    const int size = box_at(AT_ANVIL, 0, BAG_AT_RESULT, &x, &y), at_result = g->bag_cur == BAG_AT_RESULT;
    box_things(fb, &out, x, y, size, at_result);
    ui_tip(fb, px - 24, py + PANEL_H + 4, PANEL_W + 48, 28);
    if (makes) {
        ui_text(fb, item_name(out.item), px - 18, py + PANEL_H + 9, out.enchant ? RGB(85, 255, 255) : UI_WHITE);
        i = 0, line[0] = 0;
        if (forged)
            append(line, &i, can ? "Takes a pattern from your bag" : "It takes an emberite pattern too");
        else
            append(line, &i, "Takes "), append(line, &i, fmt_int(num, levels)), append(line, &i, levels > 1 ? " levels" : " level");
        ui_text(fb, line, px - 18, py + PANEL_H + 20, can ? UI_GOOD : UI_BAD);
    } else {
        ui_text(fb, both ? "Those two don't go together." : "Left: a tool or armour.", px - 18, py + PANEL_H + 9, UI_GREY);
        ui_text(fb, both ? "Or there is nothing to gain." : "Right: its material or a rune book.", px - 18, py + PANEL_H + 20, UI_GREY);
    }
    boxes(g, fb, s == BAG_SLOTS ? "What is to be mended" : s == BAG_SLOTS + 1 ? "Another, what it is made of, or a book" : 0);
    if (makes && at_result && g->bag_held < 0)
        tell(fb, &out, x, y, size, 0);
    foot(g, fb, at_result ? "Enter: make it    Esc: close" : g->bag_held >= 0 ? KEYS_HELD : slot_at(g, s)->count
                ? s < BAG_SLOTS ? "Enter: pick up    *: onto the anvil    Esc: close" : "Enter: pick up    *: into your bag    Esc: close" : "Enter: pick up    Esc: close");
}

static void creative_draw(Game *g, uint16_t *fb)
{
    static const char *const TITLE[ALL_TABS] = {"Everything", "Blocks", "Tools and Armour", "Food and Potions", "Materials"};
    static const Item SIGN[ALL_TABS] = {B_CHEST, B_BRICKS, I_IRON_PICK, I_APPLE, I_IRON};
    Item list[I_END];
    const int n = bag_creative_tab(g->all_tab, list), all_rows = (n + ALL_COLS - 1) / ALL_COLS;
    const int wide = 195, high = ALL_ROWS * UI_CELL + 47, bar_y = ALL_Y + ALL_ROWS * UI_CELL + 4;
    const int cur = g->bag_cur < n ? g->bag_cur : 0;
    /* the tabs, the open one joined to the panel */
    for (int pass = 0; pass < 2; pass++) {
        for (int k = 0; k < ALL_TABS; k++) {
            const int x = ALL_PX + k * 30, open = k == g->all_tab;
            if (open != pass)
                continue;
            ui_panel(fb, x, ALL_PY - 26 + (open ? 0 : 2), 28, 34);
            if (!open)
                draw_fill(fb, x + 3, ALL_PY - 21, 22, 28, RGB(150, 150, 150));
        }
        if (!pass)
            ui_panel(fb, ALL_PX, ALL_PY, wide, high);
    }
    const int ox = ALL_PX + g->all_tab * 30;               /* (its foot runs into the panel) */
    draw_fill(fb, ox + 3, ALL_PY - 2, 22, 12, RGB(198, 198, 198));
    draw_fill(fb, ox + (g->all_tab ? 0 : 3), ALL_PY + 3, 28 - (g->all_tab ? 0 : 3), 6, RGB(198, 198, 198));
    if (g->all_tab)
        draw_fill(fb, ox, ALL_PY + 1, 1, 2, UI_WHITE);
    else                                                   /* (the first: its left side is the panel's) */
        draw_fill(fb, ox, ALL_PY - 4, 1, 16, 0), draw_fill(fb, ox + 1, ALL_PY - 4, 2, 16, UI_WHITE);
    for (int k = 0; k < ALL_TABS; k++)
        draw_item(fb, SIGN[k], ALL_PX + 6 + k * 30, ALL_PY - 20 + (k == g->all_tab ? 0 : 2));
    ui_ink(fb, TITLE[g->all_tab], ALL_PX + 8, ALL_PY + 6);
    /* how far down the list this is */
    const int track = high - 24, room = all_rows > ALL_ROWS ? all_rows - ALL_ROWS : 1;
    ui_well(fb, ALL_PX + 174, ALL_Y, 14, track, UI_SLOT);
    const int ky = ALL_Y + 1 + (track - 17) * g->book_row / room;
    draw_fill(fb, ALL_PX + 175, ky, 12, 15, RGB(198, 198, 198));
    draw_fill(fb, ALL_PX + 175, ky, 12, 1, UI_WHITE), draw_fill(fb, ALL_PX + 175, ky, 1, 15, UI_WHITE);
    draw_fill(fb, ALL_PX + 175, ky + 14, 12, 1, UI_INK), draw_fill(fb, ALL_PX + 186, ky, 1, 15, UI_INK);
    for (int k = 0; k < ALL_ROWS * ALL_COLS; k++) {
        const int q = k + g->book_row * ALL_COLS;
        const int x = ALL_X - 1 + k % ALL_COLS * UI_CELL, y = ALL_Y + k / ALL_COLS * UI_CELL;
        ui_slot(fb, x, y, UI_CELL, q == cur ? PICKED : UI_SLOT);
        if (q < n)
            draw_item(fb, list[q], x + 1, y + 1);
    }
    for (int k = 0; k < HOTBAR_SLOTS; k++)
        box_things(fb, &g->inv[k], ALL_X - 1 + k * UI_CELL, bar_y, UI_CELL, 0);
    ui_cursor(fb, ALL_X - 1 + g->slot * UI_CELL, bar_y, UI_CELL, UI_HALF);
    const int x = ALL_X - 1 + cur % ALL_COLS * UI_CELL, y = ALL_Y + (cur / ALL_COLS - g->book_row) * UI_CELL;
    ui_cursor(fb, x, y, UI_CELL, UI_WHITE);
    const Slot on = bag_new(list[cur], 1);
    tell(fb, &on, x, y, UI_CELL, 0);
    ui_centred(fb, "*: next tab    + -: which hotbar slot", SCREEN_W / 2, KEYS_Y - 12, UI_GREY);
    foot(g, fb, "Enter: put it in the hotbar    Tab: close");
}

static void runes_draw(Game *g, uint16_t *fb)
{
    const Slot *s = &g->inv[g->slot];
    char line[64], num[12];
    int into, of;
    const int level = xp_level(g->xp, &into, &of), have = inv_count(g->inv, I_CRYSTAL), free = g->mode == MODE_CREATIVE;
    const int px = ALONE_X, py = ALONE_Y;
    ui_panel(fb, px, py, PANEL_W, PANEL_H);
    ui_ink(fb, "Rune Table", px + 8, py + 6);
    int i = 0;
    line[0] = 0;
    append(line, &i, "Level "), append(line, &i, fmt_int(num, level));
    ui_ink(fb, line, px + 8, py + 26);
    box_things(fb, s, px + 10, py + 46, UI_CELL, 0);
    const Slot stones = {.item = I_CRYSTAL, .count = (uint8_t)(have > 99 ? 99 : have)};
    box_things(fb, &stones, px + 32, py + 46, UI_CELL, 0);
    ui_ink(fb, "Inventory", px + 8, py + 73);
    /* the three runes: strips of old paper, dark while they can't be had */
    for (int k = 0; k < 3; k++) {
        const Rune r = bag_rune(g, s->count ? s->item : 0, k);
        const int can = r.enchant && (item_potion(s->item) || !s->enchant) && (free || (level >= r.from && have >= r.crystals)), on = g->bag_cur == k;
        const int x = px + 60, y = py + 14 + 19 * k;
        ui_well(fb, x, y, 109, 19, can ? on ? RGB(214, 196, 240) : RGB(206, 184, 146) : RGB(112, 100, 84));
        if (on)
            draw_frame(fb, x, y, 109, 19, UI_WHITE);
        if (r.enchant) {
            draw_text(fb, enchant_name(r.first), x + 6, y + 6, 1, can ? RGB(70, 46, 30) : RGB(66, 58, 48));
            fmt_int(num, r.from);
            ui_text(fb, num, x + 104 - draw_text_width(num, 1), y + 8, can ? RGB(128, 255, 32) : RGB(64, 127, 16));
        }
    }
    bag_rows(g, fb, px, py, 1);
    const Rune r = bag_rune(g, s->count ? s->item : 0, g->bag_cur);
    ui_tip(fb, px - 24, py + PANEL_H + 4, PANEL_W + 48, 28);
    if (r.enchant) {
        i = 0, line[0] = 0;
        append(line, &i, enchant_name(r.first)), append(line, &i, r.enchant != r.first ? " and more on your " : " on your "), append(line, &i, item_name(s->item));
        ui_text(fb, line, px - 18, py + PANEL_H + 9, UI_WHITE);
        i = 0, line[0] = 0;
        append(line, &i, "Needs level "), append(line, &i, fmt_int(num, r.from));
        ui_text(fb, line, px - 18, py + PANEL_H + 20, free || level >= r.from ? UI_GOOD : UI_BAD);
        const int w = draw_text_width(line, 1);
        i = 0, line[0] = 0;
        append(line, &i, "Takes "), append(line, &i, fmt_int(num, r.levels)), append(line, &i, r.levels > 1 ? " levels, " : " level, ");
        append(line, &i, fmt_int(num, r.crystals)), append(line, &i, r.crystals > 1 ? " crystals" : " crystal");
        ui_text(fb, line, px - 18 + w + 12, py + PANEL_H + 20, free || have >= r.crystals ? UI_GREY : UI_BAD);
    } else {
        ui_text(fb, "No rune fits what you hold.", px - 18, py + PANEL_H + 9, UI_GREY);
        ui_text(fb, "Hold a tool, a weapon, armour or a book.", px - 18, py + PANEL_H + 20, UI_GREY);
    }
    foot(g, fb, "Enter: put on    + -: another slot    Esc: close");
}

/* a small arrow, 10 x 7 (crossed out: no more of it) */
static void small_arrow(uint16_t *fb, int x, int y, int crossed)
{
    for (int k = 0; k < 10; k++) {
        const int half = k < 6 ? 0 : 9 - k;
        draw_fill(fb, x + k, y - half, 1, 2 * half + 1, UI_WHITE);
    }
    for (int k = -4; k <= 4 && crossed; k++)
        draw_fill(fb, x + 5 + k, y + k, 2, 1, RGB(220, 30, 30)), draw_fill(fb, x + 5 + k, y - k, 2, 1, RGB(220, 30, 30));
}

static void trade_draw(Game *g, uint16_t *fb)
{
    char line[56], num[12];
    const int px = TRADE_X, py = ALONE_Y, right = px + 100, cut = g->trade == TRADE_CUTTER;
    Offer list[OFFERS_MAX];
    const int n = folk_offers(g, list);
    const Folk *const f = g->trade <= FOLK_JOBS ? &g->folk.f[g->trade_who] : 0;
    ui_panel(fb, px, py, TRADE_W, PANEL_H);
    const char *const head = cut ? "Cuts" : "Trades";
    ui_ink(fb, head, px + 5 + (92 - draw_text_width(head, 1)) / 2, py + 6);
    int i = 0, into = 0, of = 0;
    line[0] = 0;
    if (f)
        append(line, &i, folk_title(folk_level(f->xp, &into, &of))), append(line, &i, " ");
    append(line, &i, cut ? "Stonecutter" : f ? folk_work(f->job) : "Wandering Trader");
    ui_ink(fb, line, right + (PANEL_W - draw_text_width(line, 1)) / 2, py + 6);
    if (f) {                                             /* how far to the next level */
        ui_well(fb, right + 38, py + 17, 100, 5, UI_SLOT);
        draw_fill(fb, right + 39, py + 18, 98 * into / of, 3, UI_GOOD);
    }
    for (int k = g->trade_top; k < n && k < g->trade_top + TRADE_ROWS; k++) {
        const Offer *const o = &list[k];
        const Slot want = {.item = o->want, .count = o->wants};
        const int y = py + 17 + 20 * (k - g->trade_top);
        ui_button(fb, px + 5, y, 88, 20, "", g->bag_cur == k);
        slot_things(fb, &want, px + 10, y + 1), slot_things(fb, &o->give, px + 65, y + 1);
        small_arrow(fb, px + 43, y + 9, o->sold);
    }
    if (n > TRADE_ROWS) {                                /* there are more of them */
        draw_fill(fb, px + 95, py + 17, 4, 20 * TRADE_ROWS, UI_SLOT);
        draw_fill(fb, px + 95, py + 17 + 20 * TRADE_ROWS * g->trade_top / n, 4, 20 * TRADE_ROWS * TRADE_ROWS / n, UI_INK);
    }
    bag_rows(g, fb, right, py, 0);
    ui_ink(fb, "Inventory", right + 8, py + 73);
    ui_tip(fb, px, py + PANEL_H + 4, TRADE_W, 28);
    if (g->bag_cur < n) {
        const Offer *const o = &list[g->bag_cur];
        const int have = inv_count(g->inv, o->want);
        const Slot want = {.item = o->want, .count = o->wants};
        box_things(fb, &want, right + 40, py + 36, UI_CELL, 0);
        arrow(fb, right + 76, py + 45, 0);
        box_things(fb, &o->give, right + 114, py + 32, BIG_CELL, 0);
        /* the one picked in words */
        i = 0, line[0] = 0;
        append(line, &i, fmt_int(num, o->give.count)), append(line, &i, " "), append(line, &i, item_name(o->give.item));
        if (o->give.enchant)
            append(line, &i, ": "), append(line, &i, enchant_name(o->give.enchant));
        ui_text(fb, line, px + 6, py + PANEL_H + 9, UI_WHITE);
        i = 0, line[0] = 0;
        append(line, &i, "for "), append(line, &i, fmt_int(num, o->wants)), append(line, &i, " "), append(line, &i, item_name(o->want));
        append(line, &i, " (you have "), append(line, &i, fmt_int(num, have)), append(line, &i, ")");
        ui_text(fb, line, px + 6, py + PANEL_H + 20, have >= o->wants || g->mode == MODE_CREATIVE ? UI_GREY : UI_BAD);
        if (o->sold)
            ui_text(fb, "Sold out", px + TRADE_W - 6 - draw_text_width("Sold out", 1), py + PANEL_H + 9, UI_BAD);
    }
    if (g->trade_says)
        ui_centred(fb, g->trade_says, SCREEN_W / 2, 10, UI_WHITE);
    foot(g, fb, cut ? "Up and down: choose    Enter: cut    times: all    Esc: close" : "Up and down: choose    Enter: trade    Esc: close");
}

void bag_draw(Game *g, uint16_t *fb)
{
    if (g->sign >= 0)
        sign_draw(g, fb);
    else if (g->trade)
        trade_draw(g, fb);
    else if (g->runes)
        runes_draw(g, fb);
    else if (g->anvil)
        anvil_draw(g, fb);
    else if (g->stand >= 0)
        stand_draw(g, fb);
    else if (g->chest >= 0 || g->oven >= 0)
        chest_draw(g, fb);
    else if (g->mode == MODE_CREATIVE && !g->bench)
        creative_draw(g, fb);
    else
        survival_draw(g, fb);
}
