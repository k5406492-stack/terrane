#include "items.h"
#include <string.h>

_Static_assert(B_COUNT <= ITEM_FIRST, "blocks and items would share numbers");

static const char *const NAMES[ICON_COUNT] = {
    "STICK", "COAL", "AMBER", "IRON", "COPPER", "CRYSTAL",
    "WOOD PICK", "STONE PICK", "IRON PICK", "UMBRITE", "UMBRITE PICK",
    "WOOD AXE", "STONE AXE", "IRON AXE", "UMBRITE AXE",
    "WOOD SPADE", "STONE SPADE", "IRON SPADE", "UMBRITE SPADE",
    "WOOD SWORD", "STONE SWORD", "IRON SWORD", "UMBRITE SWORD",
};

int item_valid(int i)
{
    return (item_is_block(i) && !block_liquid((uint8_t)i) && i != B_DOOR_TOP) || (i >= ITEM_FIRST && i < I_END);
}

const char *item_name(int i)
{
    if (item_is_block(i))
        return BLOCK_NAMES[i];
    if (i >= ITEM_FIRST && i < I_END)
        return NAMES[i - ITEM_FIRST];
    return "";
}

int item_tool(int item, int *level)
{
    if (item >= I_WOOD_AXE && item <= I_UMBRITE_SWORD) {
        *level = (item - I_WOOD_AXE) % 4 + 1;
        return item < I_WOOD_SPADE ? TOOL_AXE : item < I_WOOD_SWORD ? TOOL_SPADE : TOOL_SWORD;
    }
    *level = item_pick(item);
    return *level ? TOOL_PICK : TOOL_NONE;
}

int item_blow(int item)
{
    static const uint8_t POINTS[][5] = {{1, 1, 1, 1, 1}, {1, 2, 3, 4, 5}, {1, 3, 4, 5, 7}, {1, 2, 2, 3, 4}, {1, 4, 5, 7, 9}};
    int level;
    const int tool = item_tool(item, &level);
    return POINTS[tool][level];
}

int item_stack(int i)
{
    int level;
    return item_tool(i, &level) ? 1 : STACK_MAX;
}

int item_drop(int block, int x, int y, int z)
{
    switch (block) {
    case B_AIR: case B_WATER: case B_GLOWWATER: return 0;
    case B_UMBRITE_ORE: return I_UMBRITE;
    case B_GLOW_MOSS: return B_CINDER;
    case B_GRASS: case B_DRY_GRASS: case B_PATH: return B_DIRT;
    case B_DOOR_TOP: return B_DOOR;
    case B_STONE: return B_COBBLE;
    case B_COAL_ORE: return I_COAL;
    case B_AMBER_ORE: return I_AMBER;
    case B_IRON_ORE: return I_IRON;
    case B_COPPER_ORE: return I_COPPER;
    case B_CRYSTAL_ORE: return I_CRYSTAL;
    case B_LEAVES: case B_NEEDLES: case B_PALE_LEAVES: case B_SAVANNA_LEAVES:
    case B_RAIN_LEAVES: case B_AMBER_LEAVES: case B_RUST_LEAVES: {
        /* one leaf block in five gives a stick, the same ones every time */
        uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
        h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
        return h % 5 == 0 ? I_STICK : 0;
    }
    default: return block;
    }
}

int block_needs(int block)
{
    switch (block) {
    case B_STONE: case B_COBBLE: case B_COAL_ORE: case B_SANDSTONE: case B_BRICKS:
    case B_MOSSY_BRICKS: case B_CHALK: case B_RED_ROCK: case B_OCHRE_ROCK:
    case B_CREAM_ROCK: case B_FLINT: case B_CLAY_TILES:
    case B_CINDER: case B_GLOW_MOSS: case B_BONE: case B_RUIN_BRICKS: case B_RIFT_STONE:
    case B_FURNACE: case B_BELL: case B_PLASTER:
        return 1;
    case B_AMBER_ORE: case B_COPPER_ORE: case B_IRON_ORE: case B_BASALT: case B_MARBLE:
    case B_SLATE: case B_GLOAM:
        return 2;
    case B_CRYSTAL_ORE: case B_UMBRITE_ORE:
        return 3;
    default:
        return 0;
    }
}

int item_pick(int item)
{
    return item == I_WOOD_PICK ? 1 : item == I_STONE_PICK ? 2 : item == I_IRON_PICK ? 3
         : item == I_UMBRITE_PICK ? 4 : 0;
}

int block_tool(int block)
{
    if (block_needs(block))
        return TOOL_PICK;
    switch (block) {
    case B_LOG: case B_PALE_LOG: case B_SAVANNA_LOG: case B_RAIN_LOG: case B_PLANKS:
    case B_CHEST: case B_GLOWCAP_STALK: case B_THORN: case B_DARK_PLANKS: case B_SAVANNA_PLANKS:
    case B_DOOR: case B_DOOR_TOP: case B_BOOKSHELF: case B_WORKBENCH:
        return TOOL_AXE;
    case B_GRASS: case B_DRY_GRASS: case B_DIRT: case B_SAND: case B_RED_SAND: case B_GRAVEL:
    case B_CLAY: case B_MUD: case B_PEAT: case B_SCREE: case B_SNOW: case B_PACKED_SNOW:
    case B_PATH:
        return TOOL_SPADE;
    default:
        return TOOL_NONE;
    }
}

int break_ms(int block, int held)
{
    int level;
    const int tool = item_tool(held, &level);
    if (!BLOCK_HARDNESS[block] || item_pick(held) < block_needs(block))
        return -1;
    static const int speed[5] = {10, 20, 30, 50, 80}; /* tenths: hand, wood, stone, iron, umbrite */
    /* only the right tool is quicker; anything else is as slow as a hand */
    return BLOCK_HARDNESS[block] * 100 * 10 / (tool && tool == block_tool(block) ? speed[level] : 10);
}

static int matches(int item, int want)
{
    if (want == RG_ANY_LOG)
        return item == B_LOG || item == B_PALE_LOG || item == B_SAVANNA_LOG || item == B_RAIN_LOG;
    if (want == RG_ANY_SAND)
        return item == B_SAND || item == B_RED_SAND;
    return item == want;
}

int inv_room(const Slot *inv, int item)
{
    int room = 0;
    for (int i = 0; i < BAG_SLOTS; i++)
        if (!inv[i].count)
            room += item_stack(item);
        else if (inv[i].item == item)
            room += item_stack(item) - inv[i].count;
    return room;
}

int inv_add(Slot *inv, int item, int n)
{
    for (int pass = 0; pass < 2 && n > 0; pass++)
        for (int i = 0; i < BAG_SLOTS && n > 0; i++) {
            Slot *s = &inv[i];
            if (pass == 0 ? (s->count && s->item == item) : !s->count) {
                const int put = item_stack(item) - s->count < n ? item_stack(item) - s->count : n;
                s->item = (uint8_t)item;
                s->count = (uint8_t)(s->count + put);
                n -= put;
            }
        }
    return n;
}

int inv_count(const Slot *inv, int want)
{
    int n = 0;
    for (int i = 0; i < BAG_SLOTS; i++)
        if (inv[i].count && matches(inv[i].item, want))
            n += inv[i].count;
    return n;
}

void inv_take(Slot *inv, int want, int n)
{
    for (int k = BAG_SLOTS - 1; k >= 0 && n > 0; k--) {   /* backpack before the hotbar */
        Slot *s = &inv[k];
        if (!s->count || !matches(s->item, want))
            continue;
        const int t = s->count < n ? s->count : n;
        s->count = (uint8_t)(s->count - t);
        n -= t;
        if (!s->count)
            s->item = 0;
    }
}

/* (in the order of the recipe book, five to a row) */
const Recipe RECIPES[] = {
    {B_PLANKS, 4, {RG_ANY_LOG}, {1}, 0},
    {I_STICK, 4, {B_PLANKS}, {2}, 0},
    {B_CHEST, 1, {B_PLANKS}, {8}, "AAAA AAAA"},
    {B_GLASS, 2, {RG_ANY_SAND, I_COAL}, {2, 1}, 0},
    {B_LANTERN, 2, {B_GLASS, I_AMBER}, {1, 1}, 0},
    /* the tools, by level */
#define PICK "AAA B  B "
#define AXE "AA AB  B "
#define SPADE " A  B  B "
    {I_WOOD_PICK, 1, {B_PLANKS, I_STICK}, {3, 2}, PICK},
    {I_STONE_PICK, 1, {B_COBBLE, I_STICK}, {3, 2}, PICK},
    {I_IRON_PICK, 1, {I_IRON, I_STICK}, {3, 2}, PICK},
    {I_UMBRITE_PICK, 1, {I_UMBRITE, I_COPPER, I_STICK}, {3, 1, 1}, "AAA B  C "},
    {B_RIFT_STONE, 2, {I_CRYSTAL, B_SLATE}, {1, 2}, 0},      /* the way to the Hollow */
    {I_WOOD_AXE, 1, {B_PLANKS, I_STICK}, {3, 2}, AXE},
    {I_STONE_AXE, 1, {B_COBBLE, I_STICK}, {3, 2}, AXE},
    {I_IRON_AXE, 1, {I_IRON, I_STICK}, {3, 2}, AXE},
    {I_UMBRITE_AXE, 1, {I_UMBRITE, I_COPPER, I_STICK}, {3, 1, 1}, "AA AB  C "},
    {B_LANTERN, 2, {B_GLASS, B_GLOWCAP}, {1, 1}, 0},
    {I_WOOD_SPADE, 1, {B_PLANKS, I_STICK}, {1, 2}, SPADE},
    {I_STONE_SPADE, 1, {B_COBBLE, I_STICK}, {1, 2}, SPADE},
    {I_IRON_SPADE, 1, {I_IRON, I_STICK}, {1, 2}, SPADE},
    {I_UMBRITE_SPADE, 1, {I_UMBRITE, I_COPPER, I_STICK}, {1, 1, 1}, " A  B  C "},
#define SWORD " A  A  B "
    {I_WOOD_SWORD, 1, {B_PLANKS, I_STICK}, {2, 1}, SWORD},
    {I_STONE_SWORD, 1, {B_COBBLE, I_STICK}, {2, 1}, SWORD},
    {I_IRON_SWORD, 1, {I_IRON, I_STICK}, {2, 1}, SWORD},
    {I_UMBRITE_SWORD, 1, {I_UMBRITE, I_COPPER, I_STICK}, {2, 1, 1}, "AA  B  C "},
    {B_RUIN_BRICKS, 4, {B_CINDER}, {4}, 0},
    /* to build with */
    {B_STONE, 4, {B_COBBLE, I_COAL}, {4, 1}, 0},
    {B_BRICKS, 4, {B_COBBLE}, {4}, 0},
    {B_MOSSY_BRICKS, 2, {B_BRICKS, B_REEDS}, {2, 1}, 0},
    {B_SANDSTONE, 2, {RG_ANY_SAND}, {4}, 0},
    {B_CLAY_TILES, 4, {B_CLAY, I_COAL}, {4, 1}, 0},
    {B_GRASS, 2, {B_DIRT, B_REEDS}, {2, 1}, 0},
    {B_PACKED_SNOW, 1, {B_SNOW}, {4}, 0},
    {B_PACKED_ICE, 1, {B_ICE}, {4}, 0},
    {B_DOOR, 3, {B_PLANKS}, {6}, "AA AA AA "},
    {B_HAY, 1, {B_WHEAT}, {9}, 0},
};
const int RECIPE_COUNT = (int)(sizeof RECIPES / sizeof RECIPES[0]);
_Static_assert(sizeof RECIPES / sizeof RECIPES[0] <= RECIPES_MAX, "too many for the book");

const char *group_name(int want)
{
    return want == RG_ANY_LOG ? "LOG" : want == RG_ANY_SAND ? "SAND" : item_name(want);
}

int recipe_ok(const Slot *inv, const Recipe *r)
{
    for (int k = 0; k < 3; k++)
        if (r->need[k] && inv_count(inv, r->need[k]) < r->need_n[k])
            return 0;
    Slot after[BAG_SLOTS];                 /* is there room once the ingredients are gone? */
    memcpy(after, inv, sizeof after);
    for (int k = 0; k < 3; k++)
        if (r->need[k])
            inv_take(after, r->need[k], r->need_n[k]);
    return inv_add(after, r->item, r->count) == 0;
}

int recipe_make(Slot *inv, const Recipe *r)
{
    if (!recipe_ok(inv, r))
        return -1;
    for (int k = 0; k < 3; k++)
        if (r->need[k])
            inv_take(inv, r->need[k], r->need_n[k]);
    inv_add(inv, r->item, r->count);
    return 0;
}

#define BAG_BYTES (BAG_SLOTS * sizeof(Slot))

/* r made in inv, what's missing first; inv is spoilt if it can't (the caller has a copy).
 * *steps: how many more things may be made, so that it ends. */
static int make_with_parts(Slot *inv, const Recipe *r, int depth, int *steps)
{
    for (;;) {
        int k = 0;
        while (k < 3 && (!r->need[k] || inv_count(inv, r->need[k]) >= r->need_n[k]))
            k++;
        if (k == 3)
            return recipe_make(inv, r);
        int q = 0;
        for (; q < RECIPE_COUNT; q++) {
            if (!depth || !matches(RECIPES[q].item, r->need[k]))
                continue;
            if (--*steps < 0)
                return -1;
            Slot after[BAG_SLOTS];
            memcpy(after, inv, BAG_BYTES);
            if (make_with_parts(after, &RECIPES[q], depth - 1, steps) == 0) {
                memcpy(inv, after, BAG_BYTES);
                break;                   /* made some: look again (it may have used others) */
            }
        }
        if (q == RECIPE_COUNT)
            return -1;
    }
}

int recipe_make_all_parts(Slot *inv, const Recipe *r)
{
    Slot after[BAG_SLOTS];
    int steps = 40;
    memcpy(after, inv, BAG_BYTES);
    if (make_with_parts(after, r, 3, &steps))
        return -1;
    memcpy(inv, after, BAG_BYTES);
    return 0;
}

int recipe_can(const Slot *inv, const Recipe *r)
{
    if (recipe_ok(inv, r))
        return CAN_NOW;
    Slot after[BAG_SLOTS];
    memcpy(after, inv, BAG_BYTES);
    return recipe_make_all_parts(after, r) == 0 ? CAN_WITH_PARTS : CAN_NOT;
}

void recipe_layout(const Recipe *r, uint8_t want[GRID_CELLS])
{
    memset(want, 0, GRID_CELLS);
    if (r->shape) {
        for (int i = 0; i < GRID_CELLS; i++)
            if (r->shape[i] != ' ')
                want[i] = r->need[r->shape[i] - 'A'];
        return;
    }
    /* any way round: in the middle, a square or row by row */
    static const uint8_t few[5][4] = {{0}, {4}, {1, 4}, {3, 4, 5}, {0, 1, 3, 4}};
    const int total = r->need_n[0] + r->need_n[1] + r->need_n[2];
    for (int k = 0, at = 0; k < 3; k++)
        for (int n = 0; n < r->need_n[k]; n++, at++)
            want[total < 5 ? few[total][at] : at] = r->need[k];
}

/* is `want` (nine cells) laid out in the grid, moved by dx, dy and perhaps mirrored? */
static int laid_out(const Slot *grid, const uint8_t *want, int dx, int dy, int mirror)
{
    for (int i = 0; i < GRID_CELLS; i++) {
        if (!want[i])
            continue;
        const int x = (mirror ? 2 - i % 3 : i % 3) + dx, y = i / 3 + dy;
        if (x < 0 || x > 2 || y < 0 || y > 2)
            return 0;
        const Slot *s = &grid[y * 3 + x];
        if (!s->count || !matches(s->item, want[i]))
            return 0;
    }
    return 1;
}

int grid_match(const Slot *grid)
{
    int filled = 0;
    for (int i = 0; i < GRID_CELLS; i++)
        filled += grid[i].count > 0;
    if (!filled)
        return -1;
    for (int q = 0; q < RECIPE_COUNT; q++) {
        const Recipe *r = &RECIPES[q];
        if (filled != r->need_n[0] + r->need_n[1] + r->need_n[2])
            continue;
        if (!r->shape) {                 /* the right things, anywhere */
            int left[3] = {r->need_n[0], r->need_n[1], r->need_n[2]}, ok = 1;
            for (int i = 0; i < GRID_CELLS; i++) {
                int k = 0;
                while (k < 3 && !(left[k] && matches(grid[i].item, r->need[k])))
                    k++;
                if (grid[i].count && k == 3)
                    ok = 0;
                else if (grid[i].count)
                    left[k]--;
            }
            if (ok)
                return q;
            continue;
        }
        uint8_t want[GRID_CELLS];
        recipe_layout(r, want);
        for (int m = 0; m < 2; m++)
            for (int d = 0; d < 25; d++)
                if (laid_out(grid, want, d % 5 - 2, d / 5 - 2, m))
                    return q;
    }
    return -1;
}

int grid_return(Slot *inv, Slot *grid)
{
    int left = 0;
    for (int pass = 0; pass < 2; pass++) {
        left = 0;
        for (int i = 0; i < GRID_CELLS; i++) {
            if (grid[i].count)
                grid[i].count = (uint8_t)inv_add(inv, grid[i].item, grid[i].count);
            if (!grid[i].count)
                grid[i].item = 0;
            left += grid[i].count;
        }
        if (!left)
            break;
        /* no slot free: stacks of the same thing lying apart are put together */
        for (int i = BAG_SLOTS - 1; i > 0; i--) {
            const Slot s = inv[i];
            if (!s.count || s.count == item_stack(s.item))
                continue;
            inv[i].item = inv[i].count = 0;
            inv_add(inv, s.item, s.count);
        }
    }
    return left;
}

int grid_make(Slot *inv, Slot *grid)
{
    const int q = grid_match(grid);
    if (q < 0)
        return -1;
    Slot bag[BAG_SLOTS], left[GRID_CELLS];
    memcpy(bag, inv, BAG_BYTES);
    memcpy(left, grid, sizeof left);
    for (int i = 0; i < GRID_CELLS; i++)
        if (left[i].count && !--left[i].count)
            left[i].item = 0;
    if (inv_add(bag, RECIPES[q].item, RECIPES[q].count))
        return -2;
    /* the rest of the grid must still fit in the bag with it */
    Slot bag2[BAG_SLOTS], left2[GRID_CELLS];
    memcpy(bag2, bag, BAG_BYTES);
    memcpy(left2, left, sizeof left2);
    if (grid_return(bag2, left2))
        return -2;
    memcpy(inv, bag, BAG_BYTES);
    memcpy(grid, left, sizeof left);
    return 0;
}
