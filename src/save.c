#include "save.h"
#include "home.h"
#include "worldgen.h"
#include <stdlib.h>
#include <string.h>

/* the number a kind of animal had in the file that is no more (the glowmite, until 2026-12-24): the
 * others keep theirs, so old saves and older builds read them right; one saved is left out */
#define KIND_GONE 2

static const char MAGIC[17] = "STRATA WORLD 15\n";  /* (its 0 byte isn't written) */
static const char MAGIC_14[17] = "STRATA WORLD 14\n";
static const char MAGIC_13[17] = "STRATA WORLD 13\n";
static const char MAGIC_12[17] = "STRATA WORLD 12\n";
static const char MAGIC_11[17] = "STRATA WORLD 11\n";
static const char MAGIC_10[17] = "STRATA WORLD 10\n";
static const char MAGIC_9[16] = "STRATA WORLD 9\n";   /* and its 0 byte */
static const char MAGIC_8[16] = "STRATA WORLD 8\n";
static const char MAGIC_7[16] = "STRATA WORLD 7\n";
static const char MAGIC_6[16] = "STRATA WORLD 6\n";
static const char MAGIC_5[16] = "STRATA WORLD 5\n";
static const char MAGIC_4[16] = "STRATA WORLD 4\n";
static const char MAGIC_3[16] = "STRATA WORLD 3\n";
static const char MAGIC_2[16] = "STRATA WORLD 2\n";
static const char MAGIC_1[16] = "STRATA WORLD 1\n";
#define HEAD_1 64

#define LIMIT_XZ FIX(30000)        /* fix is 16.16: a little inside the 32768 blocks it holds */
#define LIMIT_CHUNK (30000 / CHUNK + 1)
#define MAX_CHANGES (CHUNK * CHUNK * WORLD_H)      /* a chunk's every block */
#define IN_HOLLOW 0x8000u                          /* in a chunk's count: it is the Netherglow's */
#define IN_EMBER 0x4000u                           /* the ember world's (version 7; a count is less) */
_Static_assert(MAX_CHANGES <= 0x4000, "a chunk's count runs into the realm's bits");
/* (a surface chunk changed all through counts 0x4000 itself: no ember chunk has none) */
static unsigned count_of(unsigned n) { n &= 0x7FFFu; return n > IN_EMBER ? n - IN_EMBER : n; }
static int realm_of(unsigned n)
{
    return n & IN_HOLLOW ? REALM_HOLLOW : (n & 0x7FFFu) > IN_EMBER ? REALM_EMBER : REALM_SURFACE;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24);
}
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }
static uint32_t get32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned get16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

/* (from version 7 the check starts with the first line: a 7 turned into a 6 is damage too) */
static uint32_t check_of(const uint8_t *buf, long len)
{
    const uint8_t *p = buf + 24;
    const long n = len - 24;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 16 && (buf[13] >= '7' || (buf[13] == '1' && buf[14] >= '0' && buf[14] <= '5')); i++)
        h = (h ^ buf[i]) * 16777619u;
    for (long i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}


/* Before version 6 the bag had 24 slots, 8 of them the hotbar, and a chest rows of 8. */
#define OLD_BAG 24
#define OLD_HOTBAR 8
#define OLD_CHEST 24
#define OLD_DAY_MS 600000u
#define HEAD_SLOTS 24                      /* of the bag in the head; the others come later */
static int bag_was(int slot) { return slot < OLD_HOTBAR ? slot : slot - OLD_HOTBAR + HOTBAR_SLOTS; }
static int chest_was(int slot) { return slot / 8 * 9 + slot % 8; }

#define CHUNK_HEAD 11                      /* a chunk's place, its count and (version 9) its realm */
#define CHUNK_HEAD_8 10
/* the parts version 5 has more (save.h) */
#define MORE 64
#define OVEN_BYTES (24 + 6 * OVEN_SLOTS)
#define KEPT_BYTES 20
#define DROP_BYTES 22
/* and version 8 */
#define BOAT_BYTES 16
#define TILE_BYTES (4 + 4 * MAP_TILE_CELLS)
#define HUNT_BYTES 16
/* and version 10 */
#define FALL_BYTES 32
#define WAIT_BYTES 12
#define CART_BYTES 24
/* and version 12 */
#define FX_BYTES 8
#define STAND_BYTES (16 + 6 * BREW_SLOTS)
/* and version 13 */
#define SIGN_BYTES (12 + SIGN_LINES * SIGN_LETTERS)
#define RUNE_BYTES 8                       /* a slot's number, and its runes */
/* and version 14: its parts, each a number, a length and so many bytes */
#define PART_HEAD 8
#define REST_BYTES 16                      /* a trial's cage at rest */
#define BEACON_BYTES 16                    /* one of them, and what it gives */
enum { PART_WORLD = 1, PART_HORSES, PART_RAID, PART_PETS, PART_FIXTURES, PART_FOLK, PART_LOST, PART_FX, PART_BLIGHT, PART_BEACONS, PART_TRIALS, PART_END };
#define BLIGHT_BYTES 24L                 /* (only while it is about) */
#define MORE_FX ((long)FX_BYTES * (EFFECTS - EFFECTS_12))      /* the effects the table of version 12 has no room for */
#define LOST_BYTES 12                      /* where you died last */
#define HORSE_BYTES 24                     /* one of those you keep that is a horse, or on a lead: which, and the rest */
#define FIXTURE_BYTES 56                   /* a frame, a painting, a banner, an armour stand or a campfire, and what is in it */
#define PET_BYTES 12                       /* one of those you keep that is a pet or can be: which, and the rest */
#define WORLD_BYTES (WORLD_NAME + 24)
#define WORN_11 4                          /* (no shield before) */
#define FAST FIX(100)                      /* nothing goes faster */

static int filled(const Chest *c)
{
    int n = 0;
    for (int i = 0; i < CHEST_SLOTS; i++)
        n += c->s[i].count > 0;
    return n;
}

/* A slot's one byte for its rune: the kind and the level of a single one of the first six, as it was
 * until version 13, or a potion's variant. 0 with runes on it: they stand in the list at the end. */
static uint8_t rune_byte(const Slot *s)
{
    if (item_potion(s->item))
        return (uint8_t)s->enchant;
    for (int k = E_SWIFT; k <= E_FORCE; k++)
        if (s->enchant && s->enchant == ENCHANT(k, enchant_level(s->enchant, k)))
            return (uint8_t)(k << 2 | enchant_level(s->enchant, k));
    return 0;
}

/* every slot there is, in the order they are saved: n of them at a time to f */
typedef void (*SlotsOf)(Slot *s, int n, void *of);
static void each_slot(const Game *g, Slot *inv, SlotsOf f, void *of)
{
    for (int i = 0; i < g->chests.n; i++)
        f(g->chests.all[i].s, CHEST_SLOTS, of);
    f(inv, BAG_SLOTS, of), f((Slot *)g->worn, WORN_SLOTS, of);
    for (int i = 0; i < g->furnaces.n; i++)
        f(g->furnaces.all[i].s, OVEN_SLOTS, of);
    for (int i = 0; i < DROPS_MAX; i++)
        if (g->drops.d[i].alive)
            f((Slot *)&g->drops.d[i].s, 1, of);
    for (int i = 0; i < g->brewers.n; i++)
        f(g->brewers.all[i].s, BREW_SLOTS, of);
}

/* the slots with runes that need the list: counted, and written when there is a buffer */
typedef struct { uint8_t *to; uint32_t at, n; } RuneList;
static void runes_out(Slot *s, int n, void *of)
{
    RuneList *const l = of;
    for (int i = 0; i < n; i++, l->at++)
        if (s[i].count && s[i].enchant && !rune_byte(&s[i])) {
            if (l->to)
                put32(l->to + RUNE_BYTES * l->n, l->at), put32(l->to + RUNE_BYTES * l->n + 4, s[i].enchant);
            l->n++;
        }
}

/* the bag as it is saved: what lies in the grid (the Tab screen open, or an anvil) is back in it */
static void bag_now(const Game *g, Slot inv[BAG_SLOTS])
{
    Slot grid[GRID_CELLS];
    memcpy(inv, g->inv, sizeof g->inv);
    for (int i = 0; i < BAG_SLOTS && g->temple.thrown.count; i++)       /* (your trident, if it is in the air) */
        if (!inv[i].count) {
            inv[i] = g->temple.thrown;
            break;
        }
    memcpy(grid, g->grid, sizeof grid);
    grid_return(inv, grid);
}

static long fixtures_out(const Game *g, uint8_t *buf, long at);
static long folk_out(const Game *g, uint8_t *buf, long at);
static int folk_kept(const Game *g)
{
    int n = 0;
    for (int i = 0; i < g->folk.n; i++)
        n += g->folk.f[i].vx != FOLK_ASTRAY && folk_worth(&g->folk.f[i]) > 0;
    return n;
}
static int has_pet_bytes(const Animal *a) { return a->kind == A_WOLF || a->kind == A_CAT || a->kind == A_PARROT || a->kind == A_FOX; }
static int pets_kept(const Game *g)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += g->animals.a[i].alive && g->animals.a[i].kept && has_pet_bytes(&g->animals.a[i]);
    return n;
}
static int has_horse_bytes(const Animal *a) { return animal_horse(a->kind) || a->tied || (a->kind == A_WADER && a->saddle); }
static int horses_kept(const Game *g)
{
    int n = 0;
    for (int i = 0; i < ANIMALS_MAX; i++)
        n += g->animals.a[i].alive && g->animals.a[i].kept && has_horse_bytes(&g->animals.a[i]);
    return n;
}

/* is a block among them whose number needs more than the ten bits of a change? (version 15: then each takes a byte more) */
static int wide(const ChunkEdits *e)
{
    for (int k = 0; k < e->n; k++)
        if (e->block[k] >> 10)
            return 1;
    return 0;
}

long save_size(const Game *g)
{
    Slot inv[BAG_SLOTS];
    RuneList list = {0};
    bag_now(g, inv);
    each_slot(g, inv, runes_out, &list);
    long n = SAVE_HEAD;
    for (int i = 0; i < g->world.n_edits; i++)
        if (g->world.edits[i].n)
            n += CHUNK_HEAD + (3L + wide(&g->world.edits[i])) * g->world.edits[i].n;
    for (int r = 0; r < REALMS; r++)
        for (int i = 0; i < g->world.kept[r].n; i++)
            if (g->world.kept[r].e[i].n)
                n += CHUNK_HEAD + (3L + wide(&g->world.kept[r].e[i])) * g->world.kept[r].e[i].n;
    for (int i = 0; i < g->chests.n; i++)
        n += 12 + 6L * filled(&g->chests.all[i]);
    n += 8 + 4L * worldgen_kept_land();
    return n + MORE + 2 * (BAG_SLOTS - HEAD_SLOTS) + 4 * BAG_SLOTS + 6 * WORN_SLOTS + 4 + (long)OVEN_BYTES * g->furnaces.n +
           4 + (long)KEPT_BYTES * animals_kept(&g->animals) + 4 + (long)DROP_BYTES * drops_count(&g->drops) +
           4 + (long)BOAT_BYTES * boats_count(&g->boats) + 4 + (long)TILE_BYTES * g->explored.n + HUNT_BYTES +
           4 + (long)FALL_BYTES * g->falls.n + 4 + (long)WAIT_BYTES * g->falls.waits + 4 + (long)CART_BYTES * carts_count(&g->carts) +
           FX_BYTES * EFFECTS_12 + 4 + (long)STAND_BYTES * g->brewers.n + 4 + (long)SIGN_BYTES * g->signs.n +
           4 + (long)RUNE_BYTES * list.n + 4 + PART_HEAD + WORLD_BYTES + PART_HEAD + (long)HORSE_BYTES * horses_kept(g) +
           PART_HEAD + RAID_BYTES + PART_HEAD + (long)PET_BYTES * pets_kept(g) + PART_HEAD + (long)FIXTURE_BYTES * g->fixtures.n +
           PART_HEAD + FOLK_HEAD + (long)FOLK_BYTES * folk_kept(g) + PART_HEAD + LOST_BYTES +
           PART_HEAD + MORE_FX + (g->blight.hp > 0 ? PART_HEAD + BLIGHT_BYTES : 0) + (g->beacons.n ? PART_HEAD + (long)BEACON_BYTES * g->beacons.n : 0) + (g->trials.n ? PART_HEAD + (long)REST_BYTES * g->trials.n : 0);
}

/* a part's head, and where what is in it starts */
static uint8_t *part_at(uint8_t *buf, long *at, uint32_t what, long len)
{
    uint8_t *const p = buf + *at;
    put32(p, what), put32(p + 4, (uint32_t)len);
    memset(p + PART_HEAD, 0, (size_t)len);
    *at += PART_HEAD + len;
    return p + PART_HEAD;
}


static long horses_out(const Game *g, uint8_t *buf, long at)
{
    int which = 0;
    uint8_t *p = part_at(buf, &at, PART_HORSES, (long)HORSE_BYTES * horses_kept(g));
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *a = &g->animals.a[i];
        if (!a->alive || !a->kept)
            continue;
        const int me = which++;
        if (!has_horse_bytes(a))
            continue;
        p[0] = (uint8_t)me, p[1] = a->look, p[2] = a->whole ? a->whole : 255, p[3] = a->pace ? a->pace : 1, p[4] = a->leap ? a->leap : 1, p[5] = a->temper, p[6] = a->tame, p[7] = a->saddle;
        p[8] = a->clad, p[9] = a->pack, p[10] = a->tied, p[11] = (uint8_t)clampi(a->hp, 1, 255), p[12] = a->ridden, p[13] = (uint8_t)a->py;
        put32(p + 16, (uint32_t)a->px), put32(p + 20, (uint32_t)a->pz);
        p += HORSE_BYTES;
    }
    return at;
}

/* and back: onto those that were read before it. -1: something is wrong with it. */
static int horses_in(Game *g, const uint8_t *q, uint32_t size, long kept)
{
    if (size % HORSE_BYTES || size / HORSE_BYTES > (uint32_t)kept)
        return -1;
    int last = -1, rides = 0;
    for (uint32_t k = 0; k < size / HORSE_BYTES; k++, q += HORSE_BYTES) {
        const int32_t x = (int32_t)get32(q + 16), z = (int32_t)get32(q + 20);
        if (q[0] <= last || q[0] >= kept || q[1] > 63 || !q[2] || !q[3] || !q[4] || q[5] > 100 || q[6] > 1 || q[7] > 1 || q[8] > 3 || q[10] > TIED_POST ||
            !q[11] || q[12] > 1 || (rides += q[12]) > 1 || q[13] >= WORLD_H || q[14] || q[15] || x < -WORLD_LIMIT || x > WORLD_LIMIT || z < -WORLD_LIMIT || z > WORLD_LIMIT)
            return -1;
        last = q[0];
        int which = 0;
        for (int i = 0; i < ANIMALS_MAX && g; i++) {
            Animal *a = &g->animals.a[i];
            if (!a->alive || !a->kept || which++ != q[0])
                continue;
            if (animal_horse(a->kind))
                a->look = a->kind == A_HORSE ? q[1] % 21 : 0, a->whole = q[2], a->pace = q[3], a->leap = q[4], a->temper = q[5], a->tame = q[6], a->saddle = q[7],
                a->clad = a->kind == A_HORSE ? q[8] : 0, a->pack = a->kind == A_DONKEY ? q[9] : 0, a->hp = q[11] < q[2] ? q[11] : q[2], a->ridden = q[12];
            else if (a->kind == A_WADER)
                a->look = q[1] & 1, a->tame = q[6], a->saddle = q[7], a->hp = q[11] < q[2] ? q[11] : q[2], a->ridden = q[12];
            a->tied = q[10], a->px = x, a->py = q[13], a->pz = z;
        }
    }
    return 0;
}

static long pets_out(const Game *g, uint8_t *buf, long at)
{
    int which = 0;
    uint8_t *p = part_at(buf, &at, PART_PETS, (long)PET_BYTES * pets_kept(g));
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *a = &g->animals.a[i];
        if (!a->alive || !a->kept)
            continue;
        const int me = which++;
        if (!has_pet_bytes(a))
            continue;
        p[0] = (uint8_t)me, p[1] = a->look, p[2] = a->collar, p[3] = a->plate, p[4] = (uint8_t)clampi(a->hp, 1, 255), p[5] = a->tame, p[6] = a->perch;
        p += PET_BYTES;
    }
    return at;
}

static int pets_in(Game *g, const uint8_t *q, uint32_t size, long kept)
{
    if (size % PET_BYTES || size / PET_BYTES > (uint32_t)kept)
        return -1;
    int last = -1, perched = 0;
    for (uint32_t k = 0; k < size / PET_BYTES; k++, q += PET_BYTES) {
        if (q[0] <= last || q[0] >= kept || q[1] > 7 || q[2] > WOOLS || q[3] > WOLF_PLATE || !q[4] || q[5] > 1 || q[6] > 2 || (perched += q[6] > 0) > 1 ||
            q[7] || q[8] || q[9] || q[10] || q[11])
            return -1;
        last = q[0];
        int which = 0;
        for (int i = 0; i < ANIMALS_MAX && g; i++) {
            Animal *a = &g->animals.a[i];
            if (!a->alive || !a->kept || which++ != q[0] || !has_pet_bytes(a))
                continue;
            const int looks = a->kind == A_CAT ? PET_LOOKS_CAT : a->kind == A_PARROT ? PET_LOOKS_PARROT : a->kind == A_FOX ? 2 : 1;
            a->look = (uint8_t)(q[1] % looks), a->collar = q[2], a->plate = a->kind == A_WOLF ? q[3] : 0, a->tame = q[5], a->perch = a->kind == A_PARROT ? q[6] : 0;
            a->hp = q[4] < a->whole ? q[4] : a->whole;
        }
    }
    return 0;
}

static void put_name(uint8_t *p, const char *name)
{
    for (int i = 0, end = 0; i < WORLD_NAME; i++)
        end |= !name[i], p[i] = (uint8_t)(end ? 0 : name[i]);
}

static void put_slot(uint8_t *p, const Slot *s)
{
    const int full = s->count > 0;
    p[0] = (uint8_t)(full ? s->item : 0), p[1] = s->count;
    put16(p + 2, full ? s->wear : 0), p[4] = full ? rune_byte(s) : 0, p[5] = (uint8_t)(full ? s->item >> 8 : 0);
}

/* the 6 bytes of a slot: -1 if they aren't right */
/* (a banner's wear is its pattern) */
static int slot_bad(const Slot *s)
{
    const int life = s->item >= I_BANNER && s->item < I_BANNER + 6 ? 64 : item_life(s->item);
    return !item_valid(s->item) || s->count > item_stack(s->item) || (s->wear && s->wear >= life) || !enchant_valid(s->item, s->enchant);
}

static int get_slot(const uint8_t *p, Slot *s)
{
    memset(s, 0, sizeof *s);
    s->item = (Item)(p[0] | p[5] << 8), s->count = p[1], s->wear = (uint16_t)get16(p + 2);
    if (!s->count)
        return s->item || s->wear || p[4] ? -1 : 0;
    if (item_potion(s->item))
        s->enchant = p[4];
    else if (p[4] && (p[4] >> 2 > E_FORCE || p[4] < 4 || !(p[4] & 3)))
        return -1;
    else
        s->enchant = p[4] ? ENCHANT(p[4] >> 2, p[4] & 3) : 0;
    return slot_bad(s) ? -1 : 0;
}

/* the effects from `from` up to `to` */
static long fx_out(const Game *g, uint8_t *buf, long at, int from, int to)
{
    for (int k = from; k < to; k++, at += FX_BYTES)
        put32(buf + at, (uint32_t)(g->knocked_out ? 0 : g->fx.ms[k])), put32(buf + at + 4, (uint32_t)(g->knocked_out || g->fx.ms[k] <= 0 ? 0 : g->fx.level[k]));
    return at;
}

static int fx_in(Game *g, const uint8_t *q, int from, int to)
{
    for (int k = from; k < to; k++, q += FX_BYTES) {
        const uint32_t ms = get32(q), level = get32(q + 4);
        if (ms > FX_MOST_MS || level > 2 || !ms != !level)
            return -1;
        if (g)
            g->fx.ms[k] = (int32_t)ms, g->fx.level[k] = (uint8_t)level;
    }
    return 0;
}

long save_write(const Game *g, uint8_t *buf)
{
    const World *w = &g->world;
    const Player *p = &g->player;
    memcpy(buf, MAGIC, 16);
    put32(buf + 24, w->seed);
    put32(buf + 28, (uint32_t)p->x), put32(buf + 32, (uint32_t)p->y);
    put32(buf + 36, (uint32_t)p->z);
    put32(buf + 40, (uint32_t)p->yaw), put32(buf + 44, (uint32_t)p->pitch);
    if (g->knocked_out) {               /* saved while knocked out: wake at the start */
        put32(buf + 28, (uint32_t)g->spawn_x), put32(buf + 32, (uint32_t)g->spawn_y);
        put32(buf + 36, (uint32_t)g->spawn_z);
    }
    buf[48] = (uint8_t)g->mode, buf[49] = (uint8_t)g->slot;
    buf[50] = (uint8_t)(g->knocked_out ? HEALTH_MAX : g->health), buf[51] = (uint8_t)g->difficulty;
    put32(buf + 52, (uint32_t)g->spawn_x), put32(buf + 56, (uint32_t)g->spawn_y);
    put32(buf + 60, (uint32_t)g->spawn_z);
    Slot inv[BAG_SLOTS];
    bag_now(g, inv);
    for (int i = 0; i < HEAD_SLOTS; i++) {
        const int empty = !inv[i].count;
        buf[64 + 2 * i] = (uint8_t)(empty ? 0 : inv[i].item);
        buf[65 + 2 * i] = empty ? 0 : inv[i].count;
    }
    put32(buf + 112, g->day_ms % DAY_MS);
    memset(buf + 116, 0, 8);
    buf[116] = (uint8_t)(g->knocked_out ? REALM_SURFACE : w->realm), buf[122] = (uint8_t)worldgen_land_kind();
    if (g->has_ring) {
        buf[117] = (uint8_t)(g->ring_y + 1);
        put16(buf + 118, (unsigned)(g->ring_x & 0xFFFF)), put16(buf + 120, (unsigned)(g->ring_z & 0xFFFF));
    }
    long at = SAVE_HEAD;
    uint32_t chunks = 0;
    for (int set = -1; set < REALMS; set++) {     /* this realm's changes, then the others' */
        const ChunkEdits *edits = set >= 0 ? w->kept[set].e : w->edits;
        const int n_edits = set >= 0 ? w->kept[set].n : w->n_edits, realm = set >= 0 ? set : w->realm;
        for (int i = 0; i < n_edits; i++) {
            const ChunkEdits *e = &edits[i];
            if (!e->n)
                continue;
            chunks++;
            put32(buf + at, (uint32_t)e->cx), put32(buf + at + 4, (uint32_t)e->cz);
            const int w4 = wide(e);
            put16(buf + at + 8, e->n), buf[at + 10] = (uint8_t)(realm | w4 << 7);
            at += CHUNK_HEAD;
            for (int k = 0; w4 && k < e->n; k++, at += 4)
                put16(buf + at, e->at[k]), put16(buf + at + 2, e->block[k]);
            for (int k = 0; !w4 && k < e->n; k++, at += 3)
                put16(buf + at, e->at[k] | (unsigned)(e->block[k] >> 8) << 14), buf[at + 2] = (uint8_t)e->block[k];
        }
    }
    put32(buf + 124, chunks);
    put32(buf + at, (uint32_t)g->chests.n), at += 4;
    for (int i = 0; i < g->chests.n; i++) {
        const Chest *c = &g->chests.all[i];
        put32(buf + at, (uint32_t)c->x), put32(buf + at + 4, (uint32_t)c->z);
        buf[at + 8] = c->y, buf[at + 9] = c->realm, buf[at + 10] = (uint8_t)filled(c), buf[at + 11] = 0;
        at += 12;
        for (int k = 0; k < CHEST_SLOTS; k++)
            if (c->s[k].count)
                buf[at] = (uint8_t)(k | (c->s[k].item >> 8) << 5), buf[at + 1] = (uint8_t)c->s[k].item, buf[at + 2] = c->s[k].count,
                put16(buf + at + 3, c->s[k].wear), buf[at + 5] = rune_byte(&c->s[k]), at += 6;
    }
    put32(buf + at, (uint32_t)worldgen_kept_land()), at += 4;
    for (int i = 0; i < worldgen_kept_land(); i++, at += 4) {
        int ax, az;
        worldgen_kept_area(i, &ax, &az);
        put16(buf + at, (unsigned)(ax & 0xFFFF)), put16(buf + at + 2, (unsigned)(az & 0xFFFF));
    }
    memset(buf + at, 0, MORE);
    buf[at] = (uint8_t)(g->knocked_out ? FOOD_MAX : g->food);
    put16(buf + at + 2, (unsigned)g->sated), put16(buf + at + 4, (unsigned)g->tired);
    if (g->has_bed) {
        buf[at + 6] = 1, buf[at + 7] = (uint8_t)g->bed_realm;
        put32(buf + at + 8, (uint32_t)g->bed_x), put32(buf + at + 12, (uint32_t)g->bed_y);
        put32(buf + at + 16, (uint32_t)g->bed_z);
    }
    put32(buf + at + 20, (uint32_t)g->xp);
    buf[at + 25] = (uint8_t)(DRAGON_HP - g->dragon.hp), buf[at + 26] = g->dragon.broken, buf[at + 27] = (uint8_t)(g->dragon.beaten ? 1 + 2 * g->dragon.ended : 0);
    buf[at + 24] = (uint8_t)g->raining, put32(buf + at + 28, (uint32_t)g->weather_ms);
    at += MORE;
    for (int i = HEAD_SLOTS; i < BAG_SLOTS; i++, at += 2)
        buf[at] = (uint8_t)(inv[i].count ? inv[i].item : 0), buf[at + 1] = inv[i].count;
    for (int i = 0; i < BAG_SLOTS; i++, at += 3)
        put16(buf + at, inv[i].count ? inv[i].wear : 0), buf[at + 2] = inv[i].count ? rune_byte(&inv[i]) : 0;
    for (int i = 0; i < BAG_SLOTS; i++, at++)
        buf[at] = (uint8_t)(inv[i].count ? inv[i].item >> 8 : 0);
    for (int i = 0; i < WORN_SLOTS; i++, at += 6)
        put_slot(buf + at, &g->worn[i]);
    put32(buf + at, (uint32_t)g->furnaces.n), at += 4;
    for (int i = 0; i < g->furnaces.n; i++) {
        const Furnace *f = &g->furnaces.all[i];
        put32(buf + at, (uint32_t)f->x), put32(buf + at + 4, (uint32_t)f->z);
        buf[at + 8] = f->y, buf[at + 9] = f->realm, buf[at + 10] = buf[at + 11] = 0;
        put32(buf + at + 12, (uint32_t)f->burn_ms), put32(buf + at + 16, (uint32_t)f->burn_of);
        put32(buf + at + 20, (uint32_t)f->cook_ms);
        for (int k = 0; k < OVEN_SLOTS; k++)
            put_slot(buf + at + 24 + 6 * k, &f->s[k]);
        at += OVEN_BYTES;
    }
    put32(buf + at, (uint32_t)animals_kept(&g->animals)), at += 4;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *a = &g->animals.a[i];
        if (!a->alive || !a->kept)
            continue;
        put32(buf + at, (uint32_t)a->x), put32(buf + at + 4, (uint32_t)a->y), put32(buf + at + 8, (uint32_t)a->z);
        buf[at + 12] = (uint8_t)(a->kind + (a->kind >= KIND_GONE)), buf[at + 13] = a->realm, buf[at + 14] = a->shorn_ms > 0, buf[at + 15] = a->sits;
        put32(buf + at + 16, (uint32_t)a->baby_ms);
        at += KEPT_BYTES;
    }
    put32(buf + at, (uint32_t)drops_count(&g->drops)), at += 4;
    for (int i = 0; i < DROPS_MAX; i++) {
        const Drop *d = &g->drops.d[i];
        if (!d->alive)
            continue;
        put32(buf + at, (uint32_t)d->x), put32(buf + at + 4, (uint32_t)d->y), put32(buf + at + 8, (uint32_t)d->z);
        put_slot(buf + at + 12, &d->s), put16(buf + at + 18, d->xp);
        buf[at + 20] = d->realm, buf[at + 21] = 0;
        at += DROP_BYTES;
    }
    put32(buf + at, (uint32_t)boats_count(&g->boats)), at += 4;
    for (int i = 0; i < BOATS_MAX; i++) {
        const Boat *b = &g->boats.b[i];
        if (!b->alive)
            continue;
        put32(buf + at, (uint32_t)b->x), put32(buf + at + 4, (uint32_t)b->y), put32(buf + at + 8, (uint32_t)b->z);
        put16(buf + at + 12, (unsigned)(b->yaw & ANGLE_MASK)), buf[at + 14] = b->realm, buf[at + 15] = 0;
        at += BOAT_BYTES;
    }
    put32(buf + at, (uint32_t)g->explored.n), at += 4;
    for (int i = 0; i < g->explored.n; i++, at += TILE_BYTES) {
        const MapTile *t = &g->explored.t[i];
        put16(buf + at, (unsigned)(t->tx & 0xFFFF)), put16(buf + at + 2, (unsigned)(t->tz & 0xFFFF));
        for (int k = 0; k < MAP_TILE_CELLS; k++)
            put32(buf + at + 4 + 4 * k, t->row[k]);
    }
    memset(buf + at, 0, HUNT_BYTES);
    if (g->hunt.on)
        buf[at] = 1, buf[at + 1] = g->hunt.y, put32(buf + at + 4, (uint32_t)g->hunt.x), put32(buf + at + 8, (uint32_t)g->hunt.z);
    put32(buf + at + 12, (uint32_t)g->hunt.found), at += HUNT_BYTES;
    put32(buf + at, (uint32_t)g->falls.n), at += 4;
    for (int i = 0; i < FALLS_MAX; i++) {
        const Fall *f = &g->falls.f[i];
        if (!f->b)
            continue;
        const fix of[7] = {f->x, f->y, f->z, f->vx, f->vy, f->vz, f->ms};
        for (int k = 0; k < 7; k++)
            put32(buf + at + 4 * k, (uint32_t)of[k]);
        put16(buf + at + 28, f->b), put16(buf + at + 30, 0);
        at += FALL_BYTES;
    }
    put32(buf + at, (uint32_t)g->falls.waits), at += 4;
    for (int i = 0; i < g->falls.waits; i++, at += WAIT_BYTES)
        put32(buf + at, (uint32_t)g->falls.wait[i].x), put32(buf + at + 4, (uint32_t)g->falls.wait[i].z), put32(buf + at + 8, g->falls.wait[i].y);
    put32(buf + at, (uint32_t)carts_count(&g->carts)), at += 4;
    for (int i = 0; i < CARTS_MAX; i++) {
        const Cart *c = &g->carts.c[i];
        if (!c->alive)
            continue;
        fix vx, vz;
        cart_speed(c, &vx, &vz);
        const fix of[5] = {c->x, c->y, c->z, vx, vz};
        for (int k = 0; k < 5; k++)
            put32(buf + at + 4 * k, (uint32_t)of[k]);
        put16(buf + at + 20, (unsigned)(c->yaw & ANGLE_MASK)), buf[at + 22] = c->realm, buf[at + 23] = 0;
        at += CART_BYTES;
    }
    at = fx_out(g, buf, at, 0, EFFECTS_12);
    put32(buf + at, (uint32_t)g->brewers.n), at += 4;
    for (int i = 0; i < g->brewers.n; i++, at += STAND_BYTES) {
        const Brewer *b = &g->brewers.all[i];
        put32(buf + at, (uint32_t)b->x), put32(buf + at + 4, (uint32_t)b->z);
        buf[at + 8] = b->y, buf[at + 9] = b->realm, buf[at + 10] = b->fuel, buf[at + 11] = 0;
        put32(buf + at + 12, (uint32_t)b->ms);
        for (int k = 0; k < BREW_SLOTS; k++)
            put_slot(buf + at + 16 + 6 * k, &b->s[k]);
    }
    put32(buf + at, (uint32_t)g->signs.n), at += 4;
    for (int i = 0; i < g->signs.n; i++, at += SIGN_BYTES) {
        const Sign *e = &g->signs.all[i];
        put32(buf + at, (uint32_t)e->x), put32(buf + at + 4, (uint32_t)e->z);
        buf[at + 8] = e->y, buf[at + 9] = e->realm, buf[at + 10] = buf[at + 11] = 0;
        for (int k = 0; k < SIGN_LINES; k++)
            memcpy(buf + at + 12 + k * SIGN_LETTERS, e->line[k], SIGN_LETTERS);      /* (what is behind a word is all 0) */
    }
    RuneList list = {buf + at + 4, 0, 0};
    each_slot(g, inv, runes_out, &list);
    put32(buf + at, list.n), at += 4 + (long)RUNE_BYTES * list.n;
    put32(buf + at, (uint32_t)(PART_FX + (g->blight.hp > 0) + (g->beacons.n > 0) + (g->trials.n > 0))), at += 4;
    uint8_t *const p14 = part_at(buf, &at, PART_WORLD, WORLD_BYTES);
    put_name(p14, g->name);
    put32(p14 + WORLD_NAME, g->days), put32(p14 + WORLD_NAME + 4, g->played), put32(p14 + WORLD_NAME + 8, g->slain);
    put32(p14 + WORLD_NAME + 12, g->deeds[0]), put32(p14 + WORLD_NAME + 16, g->deeds[1]), p14[WORLD_NAME + 20] = g->drops_all != 0;
    at = horses_out(g, buf, at);
    raid_write(&g->raid, part_at(buf, &at, PART_RAID, RAID_BYTES));
    at = pets_out(g, buf, at);
    at = fixtures_out(g, buf, at);
    at = folk_out(g, buf, at);
    uint8_t *const lost = part_at(buf, &at, PART_LOST, LOST_BYTES);
    lost[0] = (uint8_t)(g->died.on != 0), lost[1] = (uint8_t)g->died.realm, put16(lost + 2, (uint16_t)(int16_t)g->died.y);
    put32(lost + 4, (uint32_t)g->died.x), put32(lost + 8, (uint32_t)g->died.z);
    fx_out(g, part_at(buf, &at, PART_FX, MORE_FX), 0, EFFECTS_12, EFFECTS);
    if (g->blight.hp > 0) {
        const Blight *const b = &g->blight;
        uint8_t *const q = part_at(buf, &at, PART_BLIGHT, BLIGHT_BYTES);
        put16(q, (uint16_t)b->hp), put16(q + 2, (uint16_t)b->grow_ms), put32(q + 4, (uint32_t)b->broke), q[8] = b->realm, q[9] = b->helped, put16(q + 10, 0);
        put32(q + 12, (uint32_t)b->x), put32(q + 16, (uint32_t)b->y), put32(q + 20, (uint32_t)b->z);
    }
    if (g->beacons.n) {
        uint8_t *q = part_at(buf, &at, PART_BEACONS, (long)BEACON_BYTES * g->beacons.n);
        for (int i = 0; i < g->beacons.n; i++, q += BEACON_BYTES) {
            const Beacon *const b = &g->beacons.b[i];
            put32(q, (uint32_t)b->x), put32(q + 4, (uint32_t)b->z), q[8] = b->y, q[9] = b->realm, q[10] = b->steps, q[11] = b->gives, q[12] = b->more, q[13] = b->colour, put16(q + 14, 0);
        }
    }
    if (g->trials.n) {
        uint8_t *q = part_at(buf, &at, PART_TRIALS, (long)REST_BYTES * g->trials.n);
        for (int i = 0; i < g->trials.n; i++, q += REST_BYTES) {
            const TrialRest *const r = &g->trials.rest[i];
            put32(q, (uint32_t)r->x), put32(q + 4, (uint32_t)r->z), put32(q + 8, (uint32_t)r->ms), put32(q + 12, r->y);
        }
    }
    put32(buf + 16, (uint32_t)at);
    put32(buf + 20, check_of(buf, at));
    return at;
}

/* eight bytes a slot: what, wear, how many, and its runes (or what else its number says: item_tagged) */
/* the folk you have dealt with, and when a trader comes by */
static long folk_out(const Game *g, uint8_t *buf, long at)
{
    uint8_t *p = part_at(buf, &at, PART_FOLK, FOLK_HEAD + (long)FOLK_BYTES * folk_kept(g));
    put32(p, (uint32_t)g->folk.wait_ms);
    p += FOLK_HEAD;
    for (int i = 0; i < g->folk.n; i++) {
        const Folk *f = &g->folk.f[i];
        if (f->vx == FOLK_ASTRAY || !folk_worth(f))
            continue;
        put16(p, (uint16_t)f->vx), put16(p + 2, (uint16_t)f->vz), p[4] = f->plot, p[5] = f->job, p[6] = f->idle, p[7] = f->sy;
        put32(p + 8, (uint32_t)f->sx), put32(p + 12, (uint32_t)f->sz), put32(p + 16, f->half), put16(p + 20, f->xp);
        memcpy(p + 22, f->sold, TRADES), memcpy(p + 32, f->dear, TRADES);
        p += FOLK_BYTES;
    }
    return at;
}

static int folk_in(Game *g, const uint8_t *q, uint32_t size)
{
    if (size < FOLK_HEAD || (size - FOLK_HEAD) % FOLK_BYTES || (size - FOLK_HEAD) / FOLK_BYTES > FOLK_KEPT || get32(q) > 4 * DAY_MS)
        return -1;
    const int n = (int)((size - FOLK_HEAD) / FOLK_BYTES);
    if (g)
        g->folk.wait_ms = (int)get32(q), g->folk.n = n;
    q += FOLK_HEAD;
    for (int i = 0; i < n; i++, q += FOLK_BYTES) {
        Folk f = {.vx = (int16_t)get16(q), .vz = (int16_t)get16(q + 2), .plot = q[4], .job = q[5], .idle = q[6], .sy = q[7],
                  .sx = (int32_t)get32(q + 8), .sz = (int32_t)get32(q + 12), .half = get32(q + 16), .xp = (uint16_t)get16(q + 20)};
        memcpy(f.sold, q + 22, TRADES), memcpy(f.dear, q + 32, TRADES);
        int bad = f.plot >= VILLAGE_PLOTS || (f.job >= FOLK_JOBS && f.job != JOB_NONE) || f.idle > 1 || f.sy >= WORLD_H || f.xp > 9999 || q[42] || q[43];
        for (int k = 0; k < TRADES; k++)
            bad |= f.sold[k] > 64 || f.dear[k] > 64;
        if (bad)
            return -1;
        if (g)
            g->folk.f[i] = f;
    }
    return 0;
}

static long fixtures_out(const Game *g, uint8_t *buf, long at)
{
    uint8_t *p = part_at(buf, &at, PART_FIXTURES, (long)FIXTURE_BYTES * g->fixtures.n);
    for (int i = 0; i < g->fixtures.n; i++, p += FIXTURE_BYTES) {
        const Fixture *e = &g->fixtures.all[i];
        put32(p, (uint32_t)e->x), put32(p + 4, (uint32_t)e->z), p[8] = e->y, p[9] = e->realm, put16(p + 10, e->look);
        for (int k = 0; k < FIXTURE_SLOTS; k++) {
            put16(p + 12 + 2 * k, e->ms[k]);
            put16(p + 20 + 8 * k, e->s[k].item), put16(p + 22 + 8 * k, e->s[k].wear), put32(p + 24 + 8 * k, e->s[k].count | (uint32_t)e->s[k].enchant << 8);
        }
    }
    return at;
}

static int fixtures_in(Game *g, const uint8_t *q, uint32_t size)
{
    if (size % FIXTURE_BYTES || size / FIXTURE_BYTES > FIXTURES_MOST)
        return -1;
    for (uint32_t k = 0; k < size / FIXTURE_BYTES; k++, q += FIXTURE_BYTES) {
        const int32_t x = (int32_t)get32(q), z = (int32_t)get32(q + 4);
        Slot s[FIXTURE_SLOTS];
        if (x < -WORLD_LIMIT || x > WORLD_LIMIT || z < -WORLD_LIMIT || z > WORLD_LIMIT || q[8] >= WORLD_H || q[9] >= REALMS || get32(q + 52))
            return -1;
        for (int i = 0; i < FIXTURE_SLOTS; i++) {
            const uint32_t n = get32(q + 24 + 8 * i);
            s[i] = (Slot){.item = (Item)get16(q + 20 + 8 * i), .wear = (uint16_t)get16(q + 22 + 8 * i), .count = n & 255, .enchant = n >> 8};
            if (get16(q + 12 + 2 * i) > FIRE_COOKS_MS || (s[i].count ? (i && s[i].count > 1) || slot_bad(&s[i]) : s[i].item || s[i].wear || s[i].enchant))
                return -1;
        }
        if (!g)
            continue;
        const int to = fixtures_add(&g->fixtures, q[9], x, q[8], z);
        if (to < 0)
            return -1;
        Fixture *const e = &g->fixtures.all[to];
        memcpy(e->s, s, sizeof e->s);
        e->look = (uint16_t)get16(q + 10), e->fire = 1;          /* (whether it is one: home_update sees) */
        for (int i = 0; i < FIXTURE_SLOTS; i++)
            e->ms[i] = (uint16_t)get16(q + 12 + 2 * i);
    }
    return 0;
}

static int position_ok(fix x, fix y, fix z)
{
    return x >= -LIMIT_XZ && x <= LIMIT_XZ && z >= -LIMIT_XZ && z <= LIMIT_XZ &&
           y >= FIX(-WORLD_H) && y <= FIX(2 * WORLD_H);
}

/* where the chunks start (SAVE_HEAD, HEAD_1 for a version 1 save, 0 if it is neither), and
 * the version */
static long head_of(const uint8_t *buf, long len, int *version)
{
    *version = 15;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC, 16))
        return SAVE_HEAD;
    *version = 14;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_14, 16))
        return SAVE_HEAD;
    *version = 13;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_13, 16))
        return SAVE_HEAD;
    *version = 12;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_12, 16))
        return SAVE_HEAD;
    *version = 11;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_11, 16))
        return SAVE_HEAD;
    *version = 10;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_10, 16))
        return SAVE_HEAD;
    *version = 9;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_9, 16))
        return SAVE_HEAD;
    *version = 8;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_8, 16))
        return SAVE_HEAD;
    *version = 7;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_7, 16))
        return SAVE_HEAD;
    *version = 6;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_6, 16))
        return SAVE_HEAD;
    *version = 5;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_5, 16))
        return SAVE_HEAD;
    *version = 4;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_4, 16))
        return SAVE_HEAD;
    *version = 3;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_3, 16))
        return SAVE_HEAD;
    *version = 2;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC_2, 16))
        return SAVE_HEAD;
    *version = 1;
    if (len >= HEAD_1 && !memcmp(buf, MAGIC_1, 16))
        return HEAD_1;
    return 0;
}

/* An item's number in a save of this version: before version 4 the things that aren't blocks
 * started at 64. */
static int item_of(int version, int item)
{
    return version < 4 && item >= 64 ? item + ITEM_FIRST - 64 : item;
}

/* The chests and areas from at on: 0, and *at after them, or -1 if they aren't right. Given
 * c, they are put there and in the worldgen's list (they are right then). */
static int chests_and_areas(const uint8_t *buf, long len, long *at, SaveInfo *s, Chests *c)
{
    long p = *at;
    if (p + 4 > len)
        return -1;
    s->chests = (long)get32(buf + p), p += 4;
    if (s->chests < 0 || s->chests > (len - p) / 12)
        return -1;
    for (long i = 0; i < s->chests; i++) {
        if (p + 12 > len)
            return -1;
        const int32_t x = (int32_t)get32(buf + p), z = (int32_t)get32(buf + p + 4);
        const int y = buf[p + 8], realm = buf[p + 9], n = buf[p + 10], zero = buf[p + 11];
        p += 12;
        if (x < -32768 || x > 32767 || z < -32768 || z > 32767 || (y >= WORLD_H && ((y != PACK_Y && y != BOX_Y) || realm || s->version < 14)) || realm >= REALMS ||
            n > (s->version < 6 ? OLD_CHEST : CHEST_SLOTS) || zero || p + (s->version < 5 ? 3L : 6L) * n > len)
            return -1;
        const int to = c ? chests_add(c, realm, x, y, z) : 0;
        if (to < 0)
            return -1;
        for (int k = 0, last = -1; k < n; k++, p += s->version < 5 ? 3 : 6) {
            const int slot = s->version < 9 ? buf[p] : buf[p] & 31, count = buf[p + 2];
            uint8_t six[6] = {(uint8_t)item_of(s->version, buf[p + 1]), (uint8_t)count, 0, 0, 0, 0};
            Slot is;
            if (s->version >= 5)
                six[2] = buf[p + 3], six[3] = buf[p + 4], six[4] = buf[p + 5], six[5] = (uint8_t)(s->version < 9 ? 0 : buf[p] >> 5);
            if (slot <= last || slot >= (s->version < 6 ? OLD_CHEST : CHEST_SLOTS) || !count || get_slot(six, &is))
                return -1;
            last = slot;
            if (c)
                c->all[to].s[s->version < 6 ? chest_was(slot) : slot] = is;
        }
    }
    if (p + 4 > len)
        return -1;
    s->areas = (long)get32(buf + p), p += 4;
    if (s->areas < 0 || s->areas > (len - p) / 4)
        return -1;
    for (long i = 0; i < s->areas; i++, p += 4)
        if (c && worldgen_keep_land((int16_t)get16(buf + p), (int16_t)get16(buf + p + 2)))
            return -1;
    *at = p;
    return 0;
}

static int place_ok(int32_t x, int32_t z, int y, int realm)
{
    return x >= -32768 && x <= 32767 && z >= -32768 && z <= 32767 && y >= 0 && y < WORLD_H && realm < REALMS;
}

/* What version 5 has more, from at on, into s; given g, its lists go there. */
static int the_rest(const uint8_t *buf, long len, long *at, SaveInfo *s, Game *g)
{
    long p = *at;
    const int old = s->version < 6, slots = old ? OLD_BAG : BAG_SLOTS, worn = s->version < 12 ? WORN_11 : WORN_SLOTS;
    if (p + MORE + (old ? 0 : 2 * (BAG_SLOTS - HEAD_SLOTS)) + (s->version < 9 ? 3 : 4) * slots + 6 * worn + 4 > len)
        return -1;
    s->food = buf[p], s->sated = (int)get16(buf + p + 2), s->tired = (int)get16(buf + p + 4);
    s->has_bed = buf[p + 6], s->bed_realm = buf[p + 7];
    s->bed_x = (int32_t)get32(buf + p + 8), s->bed_y = (int32_t)get32(buf + p + 12);
    s->bed_z = (int32_t)get32(buf + p + 16);
    const uint32_t xp = get32(buf + p + 20), left = get32(buf + p + 28);
    /* (tired: over a whole point for the frame in which you heal or strike; versions before 3.0 refused what was saved then) */
    s->raining = buf[p + 24];
    if (s->food > FOOD_MAX || buf[p + 1] || s->sated > SATED_MAX || s->tired >= 10 * TIRED_POINT || s->has_bed > 1 ||
        !place_ok(s->bed_x, s->bed_z, s->bed_y, s->bed_realm) || xp > XP_MAX || s->raining > (s->version < 14 ? 1 : 2) || left > WEATHER_MAX_MS)
        return -1;
    s->xp = (int)xp, s->weather_ms = (int)left;
    const int first = s->version < 11 ? 25 : 28;          /* (the dragon's three bytes: all 0 while it is whole) */
    for (int i = first; i < MORE; i++)
        if ((i < 28 || i >= 32) && buf[p + i])
            return -1;
    s->dragon = DRAGON_HP - buf[p + 25], s->broken = buf[p + 26], s->beaten = buf[p + 27];
    if (s->dragon < 0 || s->beaten > 3 || s->beaten == 2 || (s->beaten && s->dragon))
        return -1;
    p += MORE;
    for (int i = HEAD_SLOTS; i < BAG_SLOTS && !old; i++, p += 2)
        s->inv[i].item = buf[p], s->inv[i].count = buf[p + 1];
    for (int i = 0; i < slots; i++, p += 3) {
        Slot *const to = &s->inv[old ? bag_was(i) : i];
        const uint8_t six[6] = {(uint8_t)to->item, to->count, buf[p], buf[p + 1], buf[p + 2],
                                (uint8_t)(s->version < 9 ? 0 : buf[p + 3 * (slots - i) + i])};
        if (get_slot(six, to))
            return -1;
    }
    p += s->version < 9 ? 0 : slots;
    for (int i = 0; i < worn; i++, p += 6)
        if (get_slot(buf + p, &s->worn[i]) || (s->worn[i].count && item_worn(s->worn[i].item) != i + 1))
            return -1;
    s->furnaces = (long)get32(buf + p), p += 4;
    if (s->furnaces < 0 || s->furnaces > (len - p) / OVEN_BYTES)
        return -1;
    for (long i = 0; i < s->furnaces; i++, p += OVEN_BYTES) {
        const int32_t x = (int32_t)get32(buf + p), z = (int32_t)get32(buf + p + 4);
        const int32_t burn = (int32_t)get32(buf + p + 12), of = (int32_t)get32(buf + p + 16), cook = (int32_t)get32(buf + p + 20);
        Slot in[OVEN_SLOTS];
        if (!place_ok(x, z, buf[p + 8], buf[p + 9]) || buf[p + 10] || buf[p + 11] || burn < 0 || of < burn || of > 1000000 ||
            cook < 0 || cook >= COOK_MS)
            return -1;
        for (int k = 0; k < OVEN_SLOTS; k++)
            if (get_slot(buf + p + 24 + 6 * k, &in[k]))
                return -1;
        if (g) {
            const int to = furnaces_add(&g->furnaces, buf[p + 9], x, buf[p + 8], z);
            if (to < 0)
                return -1;
            Furnace *f = &g->furnaces.all[to];
            memcpy(f->s, in, sizeof in);
            f->burn_ms = burn, f->burn_of = of, f->cook_ms = cook;
        }
    }
    if (p + 4 > len)
        return -1;
    s->kept = (long)get32(buf + p), p += 4;
    if (s->kept < 0 || s->kept > KEPT_MOST || s->kept > (len - p) / KEPT_BYTES)
        return -1;
    for (long i = 0; i < s->kept; i++, p += KEPT_BYTES) {
        const fix x = (fix)get32(buf + p), y = (fix)get32(buf + p + 4), z = (fix)get32(buf + p + 8);
        const int32_t baby = (int32_t)get32(buf + p + 16);
        if (!position_ok(x, y, z) || buf[p + 12] > A_KINDS || buf[p + 13] >= REALMS || buf[p + 14] > 1 || buf[p + 15] > 1 ||
            baby < 0 || baby > BABY_MS)
            return -1;
        if (g && buf[p + 12] != KIND_GONE) {
            const int k = animals_put(&g->animals, buf[p + 12] - (buf[p + 12] > KIND_GONE), x, y, z, 0);
            if (k >= 0) {
                Animal *a = &g->animals.a[k];
                if (a->kind == A_WOLF || a->kind == A_CAT || a->kind == A_PARROT)
                    animals_won(a);
                a->kept = 1, a->realm = buf[p + 13], a->baby_ms = baby, a->shorn_ms = buf[p + 14] ? SHORN_MS : 0, a->sits = buf[p + 15];
            }
        }
    }
    if (p + 4 > len)
        return -1;
    s->drops = (long)get32(buf + p), p += 4;
    if (s->drops < 0 || s->drops > DROPS_MAX || s->drops > (len - p) / DROP_BYTES)
        return -1;
    for (long i = 0; i < s->drops; i++, p += DROP_BYTES) {
        const fix x = (fix)get32(buf + p), y = (fix)get32(buf + p + 4), z = (fix)get32(buf + p + 8);
        const unsigned worth = get16(buf + p + 18);
        Slot is;
        if (!position_ok(x, y, z) || get_slot(buf + p + 12, &is) || !is.count == !worth ||
            buf[p + 20] >= REALMS || buf[p + 21])
            return -1;
        if (g) {
            Drop *d = &g->drops.d[i];
            d->alive = 1, d->x = x, d->y = y, d->z = z, d->s = is, d->xp = (uint16_t)worth, d->realm = buf[p + 20];
        }
    }
    *at = p;
    return 0;
}

/* What version 8 has after that, from at on; given g, it goes there. */
static int the_late(const uint8_t *buf, long len, long *at, SaveInfo *s, Game *g)
{
    long p = *at;
    if (p + 4 > len)
        return -1;
    s->boats = (long)get32(buf + p), p += 4;
    if (s->boats < 0 || s->boats > BOATS_MAX || s->boats > (len - p) / BOAT_BYTES)
        return -1;
    for (long i = 0; i < s->boats; i++, p += BOAT_BYTES) {
        const fix x = (fix)get32(buf + p), y = (fix)get32(buf + p + 4), z = (fix)get32(buf + p + 8);
        if (!position_ok(x, y, z) || get16(buf + p + 12) > ANGLE_MASK || buf[p + 14] >= REALMS || buf[p + 15])
            return -1;
        if (g && boats_put(&g->boats, buf[p + 14], x, y, z, (int)get16(buf + p + 12)) < 0)
            return -1;
    }
    if (p + 4 > len)
        return -1;
    s->seen = (long)get32(buf + p), p += 4;
    if (s->seen < 0 || s->seen > MAP_TILES_MOST || s->seen > (len - p) / TILE_BYTES)
        return -1;
    for (long i = 0; i < s->seen; i++, p += TILE_BYTES) {
        const int tx = (int16_t)get16(buf + p), tz = (int16_t)get16(buf + p + 2);
        if (tx < -(32768 >> MAP_TILE_LOG) || tx >= 32768 >> MAP_TILE_LOG || tz < -(32768 >> MAP_TILE_LOG) || tz >= 32768 >> MAP_TILE_LOG)
            return -1;
        for (long k = 0; k < i; k++)            /* each only once */
            if (!memcmp(buf + p, buf + p - (k + 1) * TILE_BYTES, 4))
                return -1;
        if (g) {
            if (explored_see(&g->explored, tx * (1 << MAP_TILE_LOG), tz * (1 << MAP_TILE_LOG)) < 0)
                return -1;
            for (int k = 0; k < MAP_TILE_CELLS; k++)
                g->explored.t[g->explored.n - 1].row[k] = get32(buf + p + 4 + 4 * k);
        }
    }
    if (p + HUNT_BYTES > len)
        return -1;
    const int32_t x = (int32_t)get32(buf + p + 4), z = (int32_t)get32(buf + p + 8), found = (int32_t)get32(buf + p + 12);
    if (buf[p] > 1 || buf[p + 2] || buf[p + 3] || found < 0 || !place_ok(x, z, buf[p + 1], 0) || (!buf[p] && (buf[p + 1] || x || z)))
        return -1;
    if (g)
        g->hunt = (Hunt){.on = buf[p], .y = buf[p + 1], .x = x, .z = z, .found = found};
    *at = p + HUNT_BYTES;
    return 0;
}

static int speed_ok(fix v) { return v >= -FAST && v <= FAST; }

/* What version 10 has after that: what falls, and the carts. */
static int the_moving(const uint8_t *buf, long len, long *at, SaveInfo *s, Game *g)
{
    long p = *at;
    if (p + 4 > len)
        return -1;
    s->falls = (long)get32(buf + p), p += 4;
    if (s->falls < 0 || s->falls > FALLS_MAX || s->falls > (len - p) / FALL_BYTES)
        return -1;
    int kegs = 0;
    for (long i = 0; i < s->falls; i++, p += FALL_BYTES) {
        fix v[7];
        for (int k = 0; k < 7; k++)
            v[k] = (fix)get32(buf + p + 4 * k);
        const Block b = (Block)get16(buf + p + 28);
        kegs += b == B_KEG;
        if (!position_ok(v[0], v[1], v[2]) || !speed_ok(v[3]) || !speed_ok(v[4]) || !speed_ok(v[5]) || (b != B_KEG && !block_loose(b)) || get16(buf + p + 30) ||
            v[6] < -60000 || v[6] > 60000)
            return -1;
        if (g)
            g->falls.f[g->falls.n++] = (Fall){v[0], v[1], v[2], v[3], v[4], v[5], v[6], b};
    }
    if (kegs > FALLS_KEGS || s->falls - kegs > FALLS_LOOSE || p + 4 > len)
        return -1;
    const long waits = (long)get32(buf + p);
    p += 4;
    if (waits < 0 || waits > FALLS_WAIT || waits > (len - p) / WAIT_BYTES)
        return -1;
    for (long i = 0; i < waits; i++, p += WAIT_BYTES) {
        const int32_t x = (int32_t)get32(buf + p), z = (int32_t)get32(buf + p + 4);
        const uint32_t y = get32(buf + p + 8);
        if (x < -30000 || x > 30000 || z < -30000 || z > 30000 || y >= WORLD_H)
            return -1;
        if (g)
            falls_poke(&g->falls, &g->world, x, (int)y, z);
    }
    if (p + 4 > len)
        return -1;
    s->carts = (long)get32(buf + p), p += 4;
    if (s->carts < 0 || s->carts > CARTS_MAX || s->carts > (len - p) / CART_BYTES)
        return -1;
    for (long i = 0; i < s->carts; i++, p += CART_BYTES) {
        fix v[5];
        for (int k = 0; k < 5; k++)
            v[k] = (fix)get32(buf + p + 4 * k);
        if (!position_ok(v[0], v[1], v[2]) || !speed_ok(v[3]) || !speed_ok(v[4]) || get16(buf + p + 20) > ANGLE_MASK || buf[p + 22] >= REALMS || buf[p + 23])
            return -1;
        if (g) {
            Cart *const c = &g->carts.c[carts_put(&g->carts, buf[p + 22], v[0], v[1], v[2], (int)get16(buf + p + 20))];
            c->vx = v[3], c->vz = v[4];
        }
    }
    *at = p;
    return 0;
}

/* What version 12 has after that: the potions at work on you, and the brewing stands. */
static int the_brews(const uint8_t *buf, long len, long *at, SaveInfo *s, Game *g)
{
    long p = *at;
    if (p + FX_BYTES * EFFECTS_12 + 4 > len || fx_in(g, buf + p, 0, EFFECTS_12))
        return -1;
    p += FX_BYTES * EFFECTS_12;
    s->stands = (long)get32(buf + p), p += 4;
    if (s->stands < 0 || s->stands > (len - p) / STAND_BYTES)
        return -1;
    for (long i = 0; i < s->stands; i++, p += STAND_BYTES) {
        const int32_t x = (int32_t)get32(buf + p), z = (int32_t)get32(buf + p + 4), ms = (int32_t)get32(buf + p + 12);
        Slot in[BREW_SLOTS];
        if (!place_ok(x, z, buf[p + 8], buf[p + 9]) || buf[p + 10] > BREW_FUEL_FOR || buf[p + 11] || ms < 0 || ms > BREW_MS)
            return -1;
        for (int k = 0; k < BREW_SLOTS; k++)
            if (get_slot(buf + p + 16 + 6 * k, &in[k]) || (in[k].count && !brewer_takes(k, in[k].item)))
                return -1;
        if (g) {
            const int to = brewers_add(&g->brewers, buf[p + 9], x, buf[p + 8], z);
            if (to < 0)
                return -1;
            Brewer *b = &g->brewers.all[to];
            memcpy(b->s, in, sizeof in);
            b->fuel = buf[p + 10], b->ms = ms;
        }
    }
    *at = p;
    return 0;
}

/* What version 13 has after that: what is written on the signs. */
static int the_signs(const uint8_t *buf, long len, long *at, SaveInfo *s, Game *g)
{
    long p = *at;
    if (p + 4 > len)
        return -1;
    s->signs = (long)get32(buf + p), p += 4;
    if (s->signs < 0 || s->signs > (len - p) / SIGN_BYTES)
        return -1;
    for (long i = 0; i < s->signs; i++, p += SIGN_BYTES) {
        const int32_t x = (int32_t)get32(buf + p), z = (int32_t)get32(buf + p + 4);
        if (!place_ok(x, z, buf[p + 8], buf[p + 9]) || buf[p + 10] || buf[p + 11])
            return -1;
        for (int k = 0; k < SIGN_LINES; k++)
            for (int c = 0, end = 0; c < SIGN_LETTERS; c++) {
                const int letter = buf[p + 12 + k * SIGN_LETTERS + c];
                end |= !letter;
                if (end ? letter : !sign_letter(letter))
                    return -1;
            }
        if (g) {
            const int to = signs_add(&g->signs, buf[p + 9], x, buf[p + 8], z);
            if (to < 0)
                return -1;
            for (int k = 0; k < SIGN_LINES; k++)
                memcpy(g->signs.all[to].line[k], buf + p + 12 + k * SIGN_LETTERS, SIGN_LETTERS);
        }
    }
    *at = p;
    return 0;
}

/* ... and the runes of the slots their one byte is too small for. */
static void rune_in(Slot *s, int n, void *of)
{
    RuneList *const l = of;            /* (at: this slot's number; n: how many of the list are left) */
    for (int i = 0; i < n; i++, l->at++)
        if (l->n && get32(l->to) == l->at) {
            const uint32_t e = get32(l->to + 4);
            if (s[i].count && !s[i].enchant && !item_potion(s[i].item) && enchant_valid(s[i].item, e))
                s[i].enchant = e;
            l->to += RUNE_BYTES, l->n--;
        }
}
static int the_runes(const uint8_t *buf, long len, long *at, SaveInfo *s, Game *g)
{
    long p = *at;
    if (p + 4 > len)
        return -1;
    s->runes = (long)get32(buf + p), p += 4;
    if (s->runes < 0 || s->runes > (len - p) / RUNE_BYTES)
        return -1;
    const long slots = s->chests * CHEST_SLOTS + BAG_SLOTS + WORN_SLOTS + s->furnaces * OVEN_SLOTS + s->drops + s->stands * BREW_SLOTS;
    for (long i = 0, last = -1; i < s->runes; i++) {
        const long slot = (long)get32(buf + p + RUNE_BYTES * i);
        const uint32_t e = get32(buf + p + RUNE_BYTES * i + 4);
        if (slot <= last || slot >= slots || !e || e >> 2 * (ENCHANTS - 1))
            return -1;
        last = slot;
    }
    if (g) {
        RuneList l = {(uint8_t *)buf + p, 0, (uint32_t)s->runes};
        each_slot(g, g->inv, rune_in, &l);
    }
    *at = p + RUNE_BYTES * s->runes;
    return 0;
}

/* What version 14 has after that: parts, each once. */
static int the_parts(const uint8_t *buf, long len, long *at, SaveInfo *s, Game *g)
{
    long p = *at;
    if (p + 4 > len)
        return -1;
    const uint32_t n = get32(buf + p);
    uint32_t seen = 0;
    p += 4;
    for (uint32_t i = 0; i < n; i++) {
        if (p + PART_HEAD > len)
            return -1;
        const uint32_t what = get32(buf + p), size = get32(buf + p + 4);
        const uint8_t *const q = buf + p + PART_HEAD;
        p += PART_HEAD;
        if (size > (uint32_t)(len - p) || what > 31 || seen >> what & 1)
            return -1;
        seen |= 1u << what;
        if (what == PART_HORSES) {
            if (horses_in(g, q, size, s->kept))
                return -1;
            p += (long)size;
            continue;
        }
        if (what == PART_PETS) {
            if (pets_in(g, q, size, s->kept))
                return -1;
            p += (long)size;
            continue;
        }
        if (what == PART_FIXTURES) {
            if (fixtures_in(g, q, size))
                return -1;
            p += (long)size;
            continue;
        }
        if (what == PART_FOLK) {
            if (folk_in(g, q, size))
                return -1;
            p += (long)size;
            continue;
        }
        if (what == PART_LOST) {
            const int x = size == LOST_BYTES ? (int32_t)get32(q + 4) : 0, z = size == LOST_BYTES ? (int32_t)get32(q + 8) : 0;
            if (size != LOST_BYTES || q[0] > 1 || q[1] >= REALMS || abs(x) > 30000 || abs(z) > 30000)
                return -1;
            if (g)
                g->died.on = q[0], g->died.realm = q[1], g->died.y = (int16_t)get16(q + 2), g->died.x = x, g->died.z = z;
            p += (long)size;
            continue;
        }
        if (what == PART_BLIGHT) {
            Blight b = {0};
            if (size != BLIGHT_BYTES)
                return -1;
            b.hp = get16(q), b.grow_ms = get16(q + 2), b.broke = (int)get32(q + 4), b.realm = q[8], b.helped = q[9];
            b.x = (fix)get32(q + 12), b.y = (fix)get32(q + 16), b.z = (fix)get32(q + 20);
            if (b.hp < 1 || b.hp > BLIGHT_HP || b.grow_ms > BLIGHT_GROWS_MS || (uint32_t)b.broke > BLIGHT_BREAKS + 64 || b.realm >= REALMS || b.helped > 1 || get16(q + 10) ||
                !position_ok(b.x, b.y, b.z))
                return -1;
            if (g)
                g->blight = b;
            p += (long)size;
            continue;
        }
        if (what == PART_TRIALS) {
            if (size % REST_BYTES || size / REST_BYTES > TRIAL_RESTS || !size)
                return -1;
            for (uint32_t i = 0; i < size / REST_BYTES; i++) {
                const uint8_t *const o = q + i * REST_BYTES;
                const TrialRest r = {.x = (int32_t)get32(o), .z = (int32_t)get32(o + 4), .ms = (int32_t)get32(o + 8), .y = o[12]};
                if (get32(o + 12) >= WORLD_H || r.ms <= 0 || r.ms > TRIAL_RESTS_MS || abs(r.x) > WORLD_LIMIT || abs(r.z) > WORLD_LIMIT)
                    return -1;
                if (g)
                    g->trials.rest[g->trials.n++] = r;
            }
            p += (long)size;
            continue;
        }
        if (what == PART_BEACONS) {
            if (size % BEACON_BYTES || size / BEACON_BYTES > BEACONS_MOST || !size)
                return -1;
            for (uint32_t i = 0; i < size / BEACON_BYTES; i++) {
                const uint8_t *const o = q + i * BEACON_BYTES;
                const Beacon b = {.x = (int32_t)get32(o), .z = (int32_t)get32(o + 4), .y = o[8], .realm = o[9], .steps = o[10], .gives = o[11], .more = o[12], .colour = o[13]};
                if (!beacon_sound(&b) || get16(o + 14))
                    return -1;
                if (g)
                    g->beacons.b[g->beacons.n++] = b;
            }
            p += (long)size;
            continue;
        }
        if (what == PART_FX) {
            if (size != (uint32_t)MORE_FX || fx_in(g, q, EFFECTS_12, EFFECTS))
                return -1;
            p += (long)size;
            continue;
        }
        if (what == PART_RAID) {
            if (size != RAID_BYTES || raid_read(g ? &g->raid : 0, q))
                return -1;
            p += (long)size;
            continue;
        }
        if (what != PART_WORLD || size != WORLD_BYTES)
            return -1;
        for (int k = 0, end = 0; k < WORLD_NAME; k++) {
            end |= !q[k];
            if (end ? q[k] : !sign_letter(q[k]))
                return -1;
            s->name[k] = (char)q[k];
        }
        s->days = get32(q + WORLD_NAME), s->played = get32(q + WORLD_NAME + 4), s->slain = get32(q + WORLD_NAME + 8);
        s->deeds[0] = get32(q + WORLD_NAME + 12), s->deeds[1] = get32(q + WORLD_NAME + 16), s->drops_all = q[WORLD_NAME + 20];
        if (s->drops_all > 1 || q[WORLD_NAME + 21] || q[WORLD_NAME + 22] || q[WORLD_NAME + 23])
            return -1;
        p += (long)size;
    }
    *at = p;
    return 0;
}

/* A chunk's head from version 9 on: does each of its changes take four bytes? */
static int is_wide(const uint8_t *head, int version) { return version >= 15 && head[10] >> 7; }

/* A change's block: up to version 8 a byte, the shapes among it; since then the place's two upper
 * bits say which 256, or (w4) it stands behind the place. */
static Block change_block(const uint8_t *p, int version, int w4)
{
    if (w4)
        return (Block)get16(p + 2);
    const unsigned low = p[2];
    return (Block)(version >= 9 ? low | (get16(p) >> 14) << 8 : low < S_LOW - S_FIRST ? low : low + S_FIRST);
}
static int block_there(Block b)
{
    return b < B_COUNT || (b >= S_LOW && b < S_LOW_END) || (b >= B_SHAPED && b < S_END);
}

int save_check(const uint8_t *buf, long len, SaveInfo *info)
{
    int version;
    const long head = head_of(buf, len, &version);
    if (!head || get32(buf + 16) != (uint32_t)len || get32(buf + 20) != check_of(buf, len))
        return -1;
    SaveInfo s;
    memset(&s, 0, sizeof s);
    s.version = version;
    s.dragon = DRAGON_HP;
    s.difficulty = NORMAL;
    s.food = FOOD_MAX, s.sated = SATED_MAX / 4, s.weather_ms = WEATHER_FIRST_MS;
    s.seed = get32(buf + 24);
    s.x = (fix)get32(buf + 28), s.y = (fix)get32(buf + 32), s.z = (fix)get32(buf + 36);
    s.yaw = (int)get32(buf + 40), s.pitch = (int)get32(buf + 44);
    if (!position_ok(s.x, s.y, s.z) || s.yaw < 0 || s.yaw > ANGLE_MASK ||
        s.pitch < -PITCH_MAX || s.pitch > PITCH_MAX)
        return -1;
    if (s.version == 1) {               /* part C: a hotbar of blocks, played as creative */
        for (int i = 0; i < OLD_HOTBAR; i++) {
            s.inv[i].item = buf[48 + i], s.inv[i].count = 1;
            if (!item_is_block(s.inv[i].item) || !item_valid(s.inv[i].item))
                return -1;
        }
        s.slot = buf[56];
        if (s.slot >= OLD_HOTBAR || buf[57] || buf[58] || buf[59])
            return -1;
        s.mode = MODE_CREATIVE, s.health = HEALTH_MAX;
        s.spawn_x = s.x, s.spawn_y = s.y, s.spawn_z = s.z;
        s.chunks = (long)get32(buf + 60);
    } else {
        s.mode = buf[48], s.slot = buf[49], s.health = buf[50];
        if (s.mode > MODE_CREATIVE || s.slot >= (version < 6 ? OLD_HOTBAR : HOTBAR_SLOTS) || s.health < 1 ||
            s.health > HEALTH_MAX || buf[51] > (version < 14 ? 1 : HARD))
            return -1;
        s.difficulty = version >= 14 ? buf[51] : buf[51] ? PEACEFUL : NORMAL;
        s.spawn_x = (fix)get32(buf + 52), s.spawn_y = (fix)get32(buf + 56);
        s.spawn_z = (fix)get32(buf + 60);
        if (!position_ok(s.spawn_x, s.spawn_y, s.spawn_z))
            return -1;
        for (int i = 0; i < HEAD_SLOTS; i++) {      /* (as many as the whole bag had once) */
            Slot *const to = &s.inv[version < 6 ? bag_was(i) : i];
            to->item = (uint8_t)item_of(s.version, buf[64 + 2 * i]), to->count = buf[65 + 2 * i];
            if (version >= 9 ? 0 :                 /* (its other half comes later: the_rest looks at both) */
                to->count ? !item_valid(to->item) || to->count > item_stack(to->item) : to->item != 0)
                return -1;
        }
        s.day_ms = get32(buf + 112);
        if (s.day_ms >= (version < 6 ? OLD_DAY_MS : DAY_MS))
            return -1;
        s.day_ms *= version < 6 ? DAY_MS / OLD_DAY_MS : 1;
        s.realm = buf[116];
        s.land = buf[122];
        s.has_ring = buf[117] != 0;
        s.ring_y = buf[117] - 1;
        s.ring_x = (int16_t)get16(buf + 118), s.ring_z = (int16_t)get16(buf + 120);
        if (s.realm >= REALMS || s.ring_y >= WORLD_H || s.land >= LAND_KINDS || buf[123] ||
            (!s.has_ring && (s.ring_x || s.ring_z)) || (s.realm == REALM_HOLLOW && !s.has_ring))
            return -1;
        s.chunks = (long)get32(buf + 124);
    }
    s.changes = 0;
    long at = head;
    for (long c = 0; c < s.chunks; c++) {
        const int first = s.version < 9 ? CHUNK_HEAD_8 : CHUNK_HEAD;
        if (at + first > len)
            return -1;
        const int32_t cx = (int32_t)get32(buf + at), cz = (int32_t)get32(buf + at + 4);
        const unsigned n = s.version < 9 ? count_of(get16(buf + at + 8)) : get16(buf + at + 8);
        if (s.version < 9 ? realm_of(get16(buf + at + 8)) && s.version < 2 : (version >= 15 ? buf[at + 10] & 127 : buf[at + 10]) >= REALMS)
            return -1;
        const int w4 = is_wide(buf + at, version);
        at += first;
        if (cx < -LIMIT_CHUNK || cx > LIMIT_CHUNK || cz < -LIMIT_CHUNK || cz > LIMIT_CHUNK ||
            n == 0 || n > MAX_CHANGES || at + (3L + w4) * (long)n > len)
            return -1;
        for (unsigned k = 0; k < n; k++, at += 3 + w4)
            if (!block_there(change_block(buf + at, s.version, w4)) || (w4 && get16(buf + at) >> 14))
                return -1;
        s.changes += n;
    }
    if (s.version >= 3 && chests_and_areas(buf, len, &at, &s, 0))
        return -1;
    if (s.version >= 5 && the_rest(buf, len, &at, &s, 0))
        return -1;
    if (s.version >= 8 && the_late(buf, len, &at, &s, 0))
        return -1;
    if ((s.version >= 10 && the_moving(buf, len, &at, &s, 0)) || (s.version >= 12 && the_brews(buf, len, &at, &s, 0)) ||
        (s.version >= 13 && (the_signs(buf, len, &at, &s, 0) || the_runes(buf, len, &at, &s, 0))) || (s.version >= 14 && the_parts(buf, len, &at, &s, 0)))
        return -1;
    if (at != len)
        return -1;
    *info = s;
    return 0;
}

/* where the chunks' changes end */
static long past_chunks(const uint8_t *buf, const SaveInfo *s)
{
    long at = SAVE_HEAD;
    for (long i = 0; i < s->chunks; i++)
        at += s->version < 9 ? CHUNK_HEAD_8 + 3L * (long)count_of(get16(buf + at + 8)) : CHUNK_HEAD + (3L + is_wide(buf + at, s->version)) * (long)get16(buf + at + 8);
    return at;
}

long save_named(const uint8_t *buf, long len, const char *name, uint8_t **out)
{
    SaveInfo s;
    *out = 0;
    if (save_check(buf, len, &s) || s.version < 13)
        return 0;
    const long more = s.version < 14 ? 4 + PART_HEAD + WORLD_BYTES : 0;
    uint8_t *const b = malloc((size_t)(len + more));
    if (!b)
        return -1;
    memcpy(b, buf, (size_t)len);
    long at = len;
    if (more) {
        memcpy(b, MAGIC_14, 16), b[51] = (uint8_t)s.difficulty;
        put32(b + at, 1), at += 4;
        put_name(part_at(b, &at, PART_WORLD, WORLD_BYTES), name);
    } else {                            /* the world's is the first of the parts */
        long p = past_chunks(b, &s);
        if (chests_and_areas(b, len, &p, &s, 0) || the_rest(b, len, &p, &s, 0) || the_late(b, len, &p, &s, 0) || the_moving(b, len, &p, &s, 0) ||
            the_brews(b, len, &p, &s, 0) || the_signs(b, len, &p, &s, 0) || the_runes(b, len, &p, &s, 0) || get32(b + p + 4) != PART_WORLD) {
            free(b);
            return 0;
        }
        put_name(b + p + 4 + PART_HEAD, name);
    }
    put32(b + 16, (uint32_t)at), put32(b + 20, check_of(b, at));
    *out = b;
    return at;
}

int save_put_chests(Chests *c, const uint8_t *buf, long len)
{
    SaveInfo s;
    if (save_check(buf, len, &s))
        return -1;
    if (s.version < 3)
        return 0;
    long at = past_chunks(buf, &s);
    return chests_and_areas(buf, len, &at, &s, c);
}

int save_put_rest(Game *g, const uint8_t *buf, long len)
{
    SaveInfo s;
    if (save_check(buf, len, &s))
        return -1;
    if (s.version < 5)
        return 0;
    long at = past_chunks(buf, &s);
    return chests_and_areas(buf, len, &at, &s, 0) || the_rest(buf, len, &at, &s, g) ? -1 : 0;
}

int save_put_late(Game *g, const uint8_t *buf, long len)
{
    SaveInfo s;
    if (save_check(buf, len, &s))
        return -1;
    if (s.version < 8)
        return 0;
    long at = past_chunks(buf, &s);
    return chests_and_areas(buf, len, &at, &s, 0) || the_rest(buf, len, &at, &s, 0) || the_late(buf, len, &at, &s, g) ||
           (s.version >= 10 && the_moving(buf, len, &at, &s, g)) ||
           (s.version >= 12 && the_brews(buf, len, &at, &s, g)) ||
           (s.version >= 13 && (the_signs(buf, len, &at, &s, g) || the_runes(buf, len, &at, &s, g))) || (s.version >= 14 && the_parts(buf, len, &at, &s, g)) ? -1 : 0;
}

int save_put_changes(World *w, const uint8_t *buf, long len)
{
    SaveInfo s;
    if (save_check(buf, len, &s))
        return -1;
    int version;
    long at = head_of(buf, len, &version);
    for (long c = 0; c < s.chunks; c++) {
        const int32_t cx = (int32_t)get32(buf + at), cz = (int32_t)get32(buf + at + 4);
        const unsigned n = version < 9 ? count_of(get16(buf + at + 8)) : get16(buf + at + 8);
        const int realm = version < 9 ? realm_of(get16(buf + at + 8)) : buf[at + 10] & 127, here = w->realm, w4 = is_wide(buf + at, version);
        at += version < 9 ? CHUNK_HEAD_8 : CHUNK_HEAD;
        world_to_realm(w, realm);       /* (the other realms' changes are kept too) */
        int bad = 0;
        for (unsigned k = 0; k < n && !bad; k++, at += 3 + w4) {
            const unsigned where = get16(buf + at);
            Block b = change_block(buf + at, s.version, w4);
            if (version < 13 && leaf_kind(b) >= 0)                   /* (from before leaves fell: they stay as they are) */
                b = (Block)(S_KEPT + leaf_kind(b));
            bad = world_remember(w, cx * CHUNK + (int)(where >> 10 & 15),
                                 (int)(where & 63), cz * CHUNK + (int)(where >> 6 & 15),
                                 b) != 0;
        }
        world_to_realm(w, here);
        if (bad)
            return -1;
    }
    return 0;
}
