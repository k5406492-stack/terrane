/* The folk's work, their trades and the wandering trader: see folk.h. */
#include "game.h"
#include "folk.h"
#include "runes.h"
#include "village.h"
#include "worldgen.h"
#include "daytime.h"
#include "raid.h"
#include <stdlib.h>
#include <string.h>

#define AMBER I_AMBER
#define Q(b) ITEM_OF(b)
/* two for each level, the first of the folk's money mostly for what you bring */
const Trade FOLK_TRADES[8][TRADES] = {
    [JOB_FARMER] = {{B_WHEAT, 20, AMBER, 1, 0}, {AMBER, 1, I_BREAD, 6, 0}, {B_PUMPKIN, 6, AMBER, 1, 0}, {AMBER, 1, I_PIE, 4, 0},
                    {Q(B_MELON), 4, AMBER, 1, 0}, {AMBER, 1, I_APPLE, 4, 0}, {I_CARROT, 22, AMBER, 1, 0}, {AMBER, 1, I_STEW, 1, 0},
                    {I_POTATO, 26, AMBER, 1, 0}, {AMBER, 4, I_GLINT_MELON, 3, 0}},
    [JOB_LIBRARIAN] = {{B_REEDS, 24, AMBER, 1, 0}, {AMBER, 9, I_RUNE_BOOK, 1, RUNED_BOOK}, {I_BOOK, 4, AMBER, 1, 0}, {AMBER, 1, B_LANTERN, 1, 0},
                       {I_LEATHER, 6, AMBER, 1, 0}, {AMBER, 12, I_RUNE_BOOK, 1, RUNED_BOOK}, {AMBER, 6, B_BOOKSHELF, 1, 0}, {AMBER, 1, I_CRYSTAL, 1, 0},
                       {AMBER, 4, I_COMPASS, 1, 0}, {AMBER, 24, I_RUNE_BOOK, 1, RUNED_MEND}},
    [JOB_CLERIC] = {{I_BONES, 16, AMBER, 1, 0}, {AMBER, 1, I_SPARK_DUST, 2, 0}, {I_GOLD, 3, AMBER, 1, 0}, {AMBER, 1, I_CRYSTAL, 1, 0},
                    {I_FOOT, 2, AMBER, 1, 0}, {AMBER, 4, B_GLOWROCK, 1, 0}, {I_BOTTLE, 9, AMBER, 1, 0}, {AMBER, 5, I_PEARL, 1, 0},
                    {I_WART, 22, AMBER, 1, 0}, {AMBER, 24, I_GOLD_APPLE, 1, 0}},
    [JOB_SMITH] = {{I_COAL, 15, AMBER, 1, 0}, {AMBER, 7, I_IRON_SWORD, 1, 0}, {I_IRON, 4, AMBER, 1, 0}, {AMBER, 6, I_IRON_PICK, 1, 0},
                   {AMBER, 5, I_SHIELD, 1, 0}, {AMBER, 9, I_ARMOUR + 9, 1, 0}, {I_UMBRITE, 1, AMBER, 1, 0}, {AMBER, 15, I_UMBRITE_AXE, 1, RUNED_TOOL},
                   {AMBER, 16, I_UMBRITE_PICK, 1, RUNED_TOOL}, {AMBER, 21, I_ARMOUR + 13, 1, RUNED_TOOL}},
    [JOB_COOK] = {{I_CHICKEN, 14, AMBER, 1, 0}, {AMBER, 1, I_STEW, 1, 0}, {I_PORK, 7, AMBER, 1, 0}, {AMBER, 1, I_COOKED_CHICKEN, 8, 0},
                  {I_MUTTON, 7, AMBER, 1, 0}, {AMBER, 1, I_COOKED_PORK, 5, 0}, {I_BEEF, 10, AMBER, 1, 0}, {I_DRIED_KELP, 10, AMBER, 1, 0},
                  {I_BERRIES, 10, AMBER, 1, 0}, {AMBER, 6, I_SADDLE, 1, 0}},
    [JOB_MAPPER] = {{B_REEDS, 24, AMBER, 1, 0}, {AMBER, 3, I_MAP, 1, 0}, {B_GLASS, 11, AMBER, 1, 0}, {AMBER, 13, I_SEA_MAP, 1, 0},
                    {I_COMPASS, 1, AMBER, 1, 0}, {AMBER, 8, I_TREASURE_MAP, 1, 0}, {AMBER, 7, I_HANG, 1, 0}, {AMBER, 3, I_BANNER + WOOL_WHITE, 1, 0},
                    {AMBER, 3, I_BANNER + WOOL_BLUE, 1, 0}, {AMBER, 4, I_COMPASS, 1, 0}},
    [JOB_FLETCHER] = {{I_STICK, 32, AMBER, 1, 0}, {AMBER, 1, I_ARROW, 16, 0}, {B_FLINT, 10, AMBER, 1, 0}, {AMBER, 2, I_BOW, 1, 0},
                      {I_STRING, 14, AMBER, 1, 0}, {AMBER, 3, I_CROSSBOW, 1, 0}, {I_FEATHER, 24, AMBER, 1, 0}, {AMBER, 5, I_BOW, 1, RUNED_TOOL},
                      {B_WOOL, 18, AMBER, 1, 0}, {AMBER, 6, I_CROSSBOW, 1, RUNED_TOOL}},
    [JOB_MASON] = {{B_CLAY, 10, AMBER, 1, 0}, {AMBER, 1, B_BRICKS, 10, 0}, {B_STONE, 20, AMBER, 1, 0}, {AMBER, 1, Q(B_STONE_BRICKS), 4, 0},
                   {AMBER, 1, Q(B_POLISHED), 4, 0}, {AMBER, 1, Q(B_DRIPSTONE), 4, 0}, {I_QUARTZ, 12, AMBER, 1, 0}, {AMBER, 1, B_CLAY_TILES, 8, 0},
                   {AMBER, 1, Q(B_QUARTZ), 1, 0}, {AMBER, 2, I_PAINTING, 1, 0}},
};

/* what the wandering trader has: five of the first, one of the others */
typedef struct { uint8_t wants; Item give; uint8_t gives, most; } Ware;
static const Ware WARES[] = {
    {1, I_BLUE_FLOWER, 1, 12}, {1, I_WHITE_FLOWER, 1, 12}, {1, I_PLANT, 1, 12}, {1, I_PUMPKIN_SEEDS, 1, 12}, {1, I_MELON_SEEDS, 1, 12},
    {3, I_KELP, 1, 12}, {2, I_GLOW_DUST, 2, 5}, {4, B_GLOWROCK, 1, 5}, {4, I_SLIMEBALL, 1, 5}, {3, I_CORAL, 1, 8}, {3, I_CORAL + 2, 1, 8},
    {5, I_SAPLING, 1, 8}, {5, I_SAVANNA_SAPLING, 1, 8}, {5, I_RAIN_SAPLING, 1, 8}, {5, I_BLOSSOM_SAPLING, 1, 8}, {5, I_DARK_SAPLING, 1, 8},
    {1, I_DRIP, 2, 5}, {1, I_LICHEN, 1, 5}, {2, I_MOSS_CARPET, 2, 5}, {1, B_SAND, 8, 8}, {1, B_RED_SAND, 4, 6}, {1, I_GLOW_BERRIES, 1, 12}, {2, I_BROADLEAF, 1, 5}};
static const Ware RARE[] = {{3, B_PACKED_ICE, 1, 6}, {5, I_POWDER, 4, 2}, {5, I_PUFFER, 1, 4}, {6, I_SADDLE, 1, 1}, {4, I_WATER_BUCKET, 1, 4}, {8, I_PEARL, 2, 2}};
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

/* A stonecutter: one block of this into so many of that. */
static const struct { Item from, to; uint8_t n; } CUTS[] = {
#define SHAPES(FROM, MAT) {FROM, I_SLAB_2 + (MAT) - MATS_1, 2}, {FROM, I_STAIRS_2 + (MAT) - MATS_1, 1}
    SHAPES(B_STONE, MAT_STONE), {B_STONE, Q(B_STONE_BRICKS), 1}, SHAPES(B_STONE, MAT_STONE_BRICKS), {B_STONE, I_WALL + WALL_STONE_BRICKS, 1},
    {B_COBBLE, I_COBBLE_SLAB, 2}, {B_COBBLE, I_COBBLE_STAIRS, 1}, {B_COBBLE, I_WALL + WALL_COBBLE, 1},
    {B_BRICKS, I_BRICK_SLAB, 2}, {B_BRICKS, I_BRICK_STAIRS, 1}, {B_BRICKS, I_WALL + WALL_BRICKS, 1},
    SHAPES(Q(B_STONE_BRICKS), MAT_STONE_BRICKS), {Q(B_STONE_BRICKS), I_WALL + WALL_STONE_BRICKS, 1},
    SHAPES(B_MOSSY_BRICKS, MAT_MOSSY), {B_MOSSY_BRICKS, I_WALL + WALL_MOSSY, 1},
    SHAPES(B_SANDSTONE, MAT_SANDSTONE), {B_SANDSTONE, I_WALL + WALL_SANDSTONE, 1},
    SHAPES(Q(B_POLISHED), MAT_POLISHED),
    {Q(B_COBBLED_SLATE), Q(B_SLATE_BRICKS), 1}, {Q(B_COBBLED_SLATE), Q(B_SLATE_TILES), 1}, SHAPES(Q(B_COBBLED_SLATE), MAT_SLATE_BRICKS),
    SHAPES(Q(B_COBBLED_SLATE), MAT_SLATE_TILES), {Q(B_COBBLED_SLATE), I_WALL + WALL_SLATE, 1},
    {Q(B_SLATE_BRICKS), Q(B_SLATE_TILES), 1}, SHAPES(Q(B_SLATE_BRICKS), MAT_SLATE_BRICKS), {Q(B_SLATE_BRICKS), I_WALL + WALL_SLATE, 1},
    SHAPES(Q(B_SLATE_TILES), MAT_SLATE_TILES),
    SHAPES(B_EMBER_BRICKS, MAT_EMBER), {B_EMBER_BRICKS, I_WALL + WALL_EMBER, 1},
    SHAPES(Q(B_QUARTZ), MAT_QUARTZ), SHAPES(Q(B_VIOLET), MAT_VIOLET)};
_Static_assert(sizeof CUTS / sizeof *CUTS <= OFFERS_MAX, "a list has room for them all");

#define LOOK_MS 2000
#define REACH_OUT 8                      /* how far one without work looks for some */
#define DEAR_MOST 20                     /* five hundredths each: twice the price at most */
#define STAY_MS (DAY_MS / 2)
#define OWN_HOUSE_WORKS() (worldgen_land_kind() >= LAND_HOMES)      /* each has a place to work at home */

static const int16_t LEVEL_AT[FOLK_LEVELS + 1] = {0, 10, 70, 150, 250, 250};

int folk_level(int xp, int *into, int *of)
{
    int l = 0;
    while (l < FOLK_LEVELS - 1 && xp >= LEVEL_AT[l + 1])
        l++;
    if (into)
        *into = l == FOLK_LEVELS - 1 ? 1 : xp - LEVEL_AT[l];
    if (of)
        *of = l == FOLK_LEVELS - 1 ? 1 : LEVEL_AT[l + 1] - LEVEL_AT[l];
    return l;
}

const char *folk_title(int level)
{
    static const char *const TITLE[FOLK_LEVELS] = {"Novice", "Apprentice", "Journeyman", "Expert", "Master"};
    return TITLE[level < 0 ? 0 : level >= FOLK_LEVELS ? FOLK_LEVELS - 1 : level];
}

const char *folk_work(int job)
{
    static const char *const WORK[FOLK_JOBS] = {"Farmer", "Librarian", "Cleric", "Smith", "Cook", "Cartographer", "Fletcher", "Mason"};
    return (unsigned)job < FOLK_JOBS ? WORK[job] : "No work";
}

int folk_station(Block b)
{
    return shape_composter(b) ? JOB_FARMER : shape_lectern(b) ? JOB_LIBRARIAN : shape_brewer(b) ? JOB_CLERIC : b == S_SMITHING ? JOB_SMITH
         : shape_smoker(b) ? JOB_COOK : b == S_MAPPING ? JOB_MAPPER : b == S_FLETCHING ? JOB_FLETCHER : b == S_CUTTER ? JOB_MASON : -1;
}

void folk_init(FolkBook *b)
{
    memset(b, 0, sizeof *b);
    b->wait_ms = (int)DAY_MS * 3 / 4;
}

static uint32_t mix(uint32_t h) { h ^= h >> 15, h *= 0x85EBCA6Bu, h ^= h >> 13, h *= 0xC2B2AE35u; return h ^ h >> 16; }
static uint32_t seed_of(const Game *g, const Folk *f, int row)
{
    return mix(mix(mix(g->world.seed + 0x51F0u * (uint32_t)row) ^ (uint32_t)f->vx * 73856093u ^ (uint32_t)f->vz * 19349663u) + f->plot * 977u + f->job);
}
static uint32_t half_now(const Game *g) { return g->days * 2 + (g->day_ms >= DAY_MS / 2); }

int folk_worth(const Folk *f)
{
    int n = f->xp + f->idle + f->sy + (f->job == JOB_NONE);
    for (int k = 0; k < TRADES; k++)
        n += f->sold[k] + f->dear[k];
    return n;
}

static Folk *find(Game *g, int vx, int vz, int plot)
{
    for (int i = 0; i < g->folk.n; i++)
        if (g->folk.f[i].vx == vx && g->folk.f[i].vz == vz && g->folk.f[i].plot == plot)
            return &g->folk.f[i];
    return 0;
}

/* a new one, in the place of the one that matters least if there is no room */
static Folk *add(Game *g, int vx, int vz, int plot, int job)
{
    FolkBook *const b = &g->folk;
    Folk *f = b->f;
    if (b->n < FOLK_KEPT)
        f = &b->f[b->n++];
    else
        for (int i = 1; i < FOLK_KEPT; i++)
            if (folk_worth(&b->f[i]) < folk_worth(f))
                f = &b->f[i];
    *f = (Folk){.vx = (int16_t)vx, .vz = (int16_t)vz, .plot = (uint8_t)plot, .job = (uint8_t)job, .half = half_now(g)};
    return f;
}

static Folk *of_animal(Game *g, int i, int make)
{
    const Animal *a = &g->animals.a[i];
    const int plot = a->vx == FOLK_ASTRAY ? i : a->home;
    Folk *f = find(g, a->vx, a->vz, plot);
    return f || !make ? f : add(g, a->vx, a->vz, plot, a->look & FOLK_IDLE ? JOB_NONE : a->look & 7);
}

void folk_gone(Game *g, int vx, int vz, int plot)
{
    Folk *const f = find(g, vx, vz, plot);
    if (f && !g->trade)
        *f = g->folk.f[--g->folk.n];
    else if (f)                                  /* (its list may be open: not another's in its place) */
        *f = (Folk){.vx = f->vx, .vz = f->vz, .plot = f->plot, .job = f->job, .half = f->half};
}

/* ---- what they have ---- */

static int most_of(const Trade *t) { return t->runed && t->give != I_RUNE_BOOK ? 3 : 12; }

static void bring_in(Game *g, Folk *f)
{
    const uint32_t now = half_now(g);
    if (f->idle || f->job >= FOLK_JOBS)
        return;
    for (int n = 0; f->half != now && n < 6; n++) {
        f->half = now - f->half > 6 || now < f->half ? now - 5 : f->half + 1;
        for (int k = 0; k < TRADES; k++) {
            const int d = f->dear[k] + 2 * f->sold[k] - most_of(&FOLK_TRADES[f->job][k]);
            f->dear[k] = (uint8_t)(d < 0 ? 0 : d > DEAR_MOST ? DEAR_MOST : d), f->sold[k] = 0;
        }
    }
    f->half = now;
}

static Trade trade_at(int job, int k)
{
    /* (there are temples only in worlds begun since 3.0) */
    static const Trade SIGNS = {I_AMBER, 1, I_SIGN, 3, 0};
    static const Trade WOODS = {I_AMBER, 14, I_MANSION_MAP, 1, 0};
    const Trade t = FOLK_TRADES[job][k];
    if (t.give == I_BANNER + WOOL_WHITE && worldgen_land_kind() >= LAND_TRIALS)
        return WOODS;
    return t.give == I_SEA_MAP && worldgen_land_kind() < LAND_FULL ? SIGNS : t;
}

static Offer offer_of(const Game *g, const Folk *f, int k)
{
    const Trade t = trade_at(f->job, k);
    const uint32_t s = seed_of(g, f, k);
    Offer o = {.want = t.want, .give = {.item = t.give, .count = t.gives}, .sold = f->sold[k] >= most_of(&t), .row = (int16_t)k};
    int price = t.wants;
    if (t.runed == RUNED_MEND) {
        o.give.enchant = ENCHANT(E_MEND, 1);
    } else if (t.runed == RUNED_BOOK) {              /* any of the table's, its own */
        int kind = 1 + (int)(s % (E_LOYAL - 1));
        kind += kind >= E_MEND;
        const int level = 1 + (int)((s >> 8) % (uint32_t)enchant_most(kind));
        o.give.enchant = ENCHANT(kind, level);
        price = 2 + 3 * level + (int)((s >> 16) % (uint32_t)(5 + 10 * level));
    } else if (t.runed == RUNED_TOOL) {
        uint32_t first;
        const int power = 5 + (int)((s >> 16) % 15);
        o.give.enchant = runes_roll(t.give, power, 0, s, &first);
        price += power / 2;
    }
    price = raid_price(g, price + price * f->dear[k] / 20);
    o.wants = (uint8_t)(price > item_stack(t.want) ? item_stack(t.want) : price);
    return o;
}

static const Ware *ware(const FolkBook *b, int k)
{
    if (k == TRADER_THINGS - 1)
        return &RARE[mix(b->seed) % COUNT(RARE)];
    /* no two alike: from a place, by a step the number of them doesn't divide */
    _Static_assert(COUNT(WARES) == 23, "a prime, so that every step goes round them all");
    return &WARES[(mix(b->seed + 1) + (uint32_t)k * (1 + mix(b->seed + 2) % (COUNT(WARES) - 1))) % COUNT(WARES)];
}

int folk_offers(const Game *g, Offer *out)
{
    int n = 0;
    if (g->trade == TRADE_WANDERER) {
        for (int k = 0; k < TRADER_THINGS; k++) {
            const Ware *w = ware(&g->folk, k);
            out[n++] = (Offer){.want = I_AMBER, .wants = w->wants, .give = {.item = w->give, .count = w->gives}, .sold = g->folk.sold[k] >= w->most, .row = (int16_t)k};
        }
    } else if (g->trade == TRADE_CUTTER) {
        int any = 0;                             /* what you have with you; or else all it can do */
        for (int k = 0; k < COUNT(CUTS) && g->mode == MODE_SURVIVAL; k++)
            any |= inv_count(g->inv, CUTS[k].from) > 0;
        for (int k = 0; k < COUNT(CUTS); k++)
            if (!any || inv_count(g->inv, CUTS[k].from))
                out[n++] = (Offer){.want = CUTS[k].from, .wants = 1, .give = {.item = CUTS[k].to, .count = CUTS[k].n}, .row = (int16_t)k};
    } else if (g->trade > 0 && g->trade <= FOLK_JOBS && g->trade_who < g->folk.n) {
        const Folk *f = &g->folk.f[g->trade_who];
        const int rows = f->job < FOLK_JOBS ? 2 * (1 + folk_level(f->xp, 0, 0)) : 0;
        for (; n < rows; n++)
            out[n] = offer_of(g, f, n);
    }
    return n;
}

void folk_sold(Game *g, const Offer *o)
{
    if (g->trade == TRADE_CUTTER)
        return;
    g->folk.trades++;
    if (g->trade == TRADE_WANDERER) {
        g->folk.sold[o->row]++;
        return;
    }
    static const uint8_t BUYS[FOLK_LEVELS] = {2, 10, 20, 30, 30}, SELLS[FOLK_LEVELS] = {1, 5, 10, 15, 30};
    Folk *const f = &g->folk.f[g->trade_who];
    const int level = folk_level(f->xp, 0, 0), points = o->want == I_AMBER ? SELLS[o->row / 2] : BUYS[o->row / 2];
    f->sold[o->row]++;
    f->xp = (uint16_t)(f->xp + points > 9999 ? 9999 : f->xp + points);
    if (folk_level(f->xp, 0, 0) != level)
        for (int i = 0; i < ANIMALS_MAX; i++)            /* it has learnt something */
            if (g->animals.a[i].alive && g->animals.a[i].kind == A_FOLK && of_animal(g, i, 0) == f)
                motes_add(&g->motes, M_HEART, g->animals.a[i].x, g->animals.a[i].y + FIX(2), g->animals.a[i].z, FIX_ONE / 2, 10, 0, 5);
}

int folk_open(Game *g, int i)
{
    if (g->animals.a[i].kind == A_TRADER) {
        g->trade = TRADE_WANDERER;
        return 1;
    }
    Folk *const f = of_animal(g, i, 1);
    if (f->job >= FOLK_JOBS)
        return 0;
    bring_in(g, f);
    g->trade = 1 + f->job, g->trade_who = (int)(f - g->folk.f);
    return 1;
}

/* ---- where they work ---- */

/* does the one who lives in that house work there, as it always did? */
static int at_home(Game *g, const Village *v, int vx, int vz, int plot)
{
    const Folk *f = find(g, vx, vz, plot);
    int x, z;
    return OWN_HOUSE_WORKS() && village_indoors(v, plot, &x, &z) && (!f || (f->job == village_job(v, plot) && !f->sy && !f->idle));
}

/* is that place somebody's already? */
static int taken(Game *g, int job, int x, int y, int z)
{
    for (int i = 0; i < g->folk.n; i++)
        if (g->folk.f[i].sy == y && g->folk.f[i].sx == x && g->folk.f[i].sz == z && y)
            return 1;
    const Village *v = village_at(g->world.seed, x, z);
    const int plot = v ? village_plot_no(v, x, z) : -1;
    return plot >= 0 && at_home(g, v, v->x0 >> VILLAGE_LOG, v->z0 >> VILLAGE_LOG, plot) && village_job(v, plot) == job;
}

void folk_broken(Game *g, Block b, int x, int y, int z)
{
    const int job = folk_station(b);
    if (job < 0 || g->world.realm != REALM_SURFACE)
        return;
    Folk *f = 0;
    for (int i = 0; i < g->folk.n && !f; i++)
        if (g->folk.f[i].sy == y && g->folk.f[i].sx == x && g->folk.f[i].sz == z && y)
            f = &g->folk.f[i];
    if (!f && !g->world.hand_built) {
        const Village *v = village_at(g->world.seed, x, z);
        const int plot = v ? village_plot_no(v, x, z) : -1;
        if (plot < 0 || village_job(v, plot) != job || !at_home(g, v, v->x0 >> VILLAGE_LOG, v->z0 >> VILLAGE_LOG, plot))
            return;
        f = find(g, v->x0 >> VILLAGE_LOG, v->z0 >> VILLAGE_LOG, plot);
        f = f ? f : add(g, v->x0 >> VILLAGE_LOG, v->z0 >> VILLAGE_LOG, plot, job);
    }
    if (!f)
        return;
    f->sy = 0;
    if (f->xp)
        f->idle = 1;
    else
        f->job = JOB_NONE;
}

/* One without work, or without a place for it: is there one near? */
static void look_round(Game *g, int i)
{
    const Animal *a = &g->animals.a[i];
    Folk *f = of_animal(g, i, 0);
    const int any = f ? f->job == JOB_NONE || (!folk_worth(f) && !OWN_HOUSE_WORKS()) : !OWN_HOUSE_WORKS() || a->look & FOLK_IDLE;
    if (!any && !(f && f->idle))
        return;
    const int ax = FLOOR(a->x), ay = FLOOR(a->y), az = FLOOR(a->z);
    int best = 99, bx = 0, by = 0, bz = 0, job = -1;
    for (int z = az - REACH_OUT; z <= az + REACH_OUT; z++)
        for (int x = ax - REACH_OUT; x <= ax + REACH_OUT; x++) {
            const int off = abs(x - ax) > abs(z - az) ? abs(x - ax) : abs(z - az);
            for (int y = ay - 1; y <= ay + 2 && off < best; y++) {
                const Block b = world_shape(&g->world, x, y, z);
                const int of = b ? folk_station(b) : -1;
                if (of < 0 || (!any && of != f->job) || taken(g, of, x, y, z))
                    continue;
                best = off, bx = x, by = y, bz = z, job = of;
            }
        }
    if (job < 0)
        return;
    f = f ? f : of_animal(g, i, 1);
    if (f->job != job)
        memset(f->sold, 0, sizeof f->sold), memset(f->dear, 0, sizeof f->dear), f->half = half_now(g);
    f->job = (uint8_t)job, f->idle = 0, f->sx = bx, f->sy = (uint8_t)by, f->sz = bz;
    motes_add(&g->motes, M_SPARK, a->x, a->y + FIX(2), a->z, FIX_ONE / 2, 12, 0, 5);
    g->changes++;
}

/* ---- the wandering trader ---- */

static void trader(Game *g, int dt)
{
    FolkBook *const b = &g->folk;
    if (g->world.realm != REALM_SURFACE || g->world.hand_built || g->clock_off)
        return;
    int at = -1;
    for (int i = 0; i < ANIMALS_MAX && at < 0; i++)
        at = g->animals.a[i].alive && g->animals.a[i].kind == A_TRADER ? i : -1;
    if (at < 0) {
        if ((b->wait_ms -= dt) > 0)
            return;
        b->wait_ms = 5000;                               /* (no place for it, or night: soon again) */
        if (g->animals.night || g->animals.alarm || (at = animals_put_trader(&g->animals, &g->world, g->player.x, g->player.z, g->player.yaw)) < 0)
            return;
        b->seed = game_rnd(g), b->stay_ms = STAY_MS, b->wait_ms = (int)DAY_MS + (int)(game_rnd(g) % DAY_MS);
        memset(b->sold, 0, sizeof b->sold);
        game_note(g, "A wandering trader is near");
        return;
    }
    Animal *const a = &g->animals.a[at];
    b->stay_ms -= b->stay_ms > 0 ? dt : 0;
    if (b->stay_ms > 0 && !g->animals.night)
        return;
    const fix dx = (a->x - g->player.x) / 16, dz = (a->z - g->player.z) / 16;
    const int far = abs(dx) > FIX(1) || abs(dz) > FIX(1);              /* 16 blocks */
    if (g->trade != TRADE_WANDERER && (far || fmul(dx, fsin(g->player.yaw)) + fmul(dz, fcos(g->player.yaw)) < -FIX_ONE / 4))
        a->alive = 0;                                    /* off again, when you aren't looking */
}

void folk_update(Game *g, int dt_ms)
{
    FolkBook *const b = &g->folk;
    trader(g, dt_ms);
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *a = &g->animals.a[i];
        if (!a->alive || a->kind != A_FOLK || !b->n)
            continue;
        const Folk *f = of_animal(g, i, 0);
        if (f)                                           /* its clothes go with its work */
            a->look = (uint8_t)((a->look & 7 << 3) | (f->job < FOLK_JOBS ? f->job : FOLK_IDLE));
    }
    if (g->trade > 0 && g->trade <= FOLK_JOBS && g->trade_who < b->n) {
        Folk *const f = &b->f[g->trade_who];
        bring_in(g, f);
    }
    if ((b->look_ms += dt_ms) < LOOK_MS || g->world.realm != REALM_SURFACE || g->trade)
        return;
    b->look_ms = 0;
    for (int n = 0; n < ANIMALS_MAX; n++) {              /* one of them at a time */
        const int i = b->turn = (b->turn + 1) % ANIMALS_MAX;
        if (g->animals.a[i].alive && g->animals.a[i].kind == A_FOLK && !g->animals.a[i].dying_ms) {
            look_round(g, i);
            break;
        }
    }
}
