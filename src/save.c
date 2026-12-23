#include "save.h"
#include "worldgen.h"
#include <string.h>

static const char MAGIC[16] = "STRATA WORLD 4\n";   /* and its 0 byte */
static const char MAGIC_3[16] = "STRATA WORLD 3\n";
static const char MAGIC_2[16] = "STRATA WORLD 2\n";
static const char MAGIC_1[16] = "STRATA WORLD 1\n";
#define HEAD_1 64

#define LIMIT_XZ FIX(30000)        /* fix is 16.16: a little inside the 32768 blocks it holds */
#define LIMIT_CHUNK (30000 / CHUNK + 1)
#define MAX_CHANGES (CHUNK * CHUNK * WORLD_H)      /* a chunk's every block */
#define IN_HOLLOW 0x8000u                          /* in a chunk's count: it is the Hollow's */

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

static uint32_t fnv1a(const uint8_t *p, long n)
{
    uint32_t h = 2166136261u;
    for (long i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}


static int filled(const Chest *c)
{
    int n = 0;
    for (int i = 0; i < CHEST_SLOTS; i++)
        n += c->s[i].count > 0;
    return n;
}

long save_size(const Game *g)
{
    long n = SAVE_HEAD;
    for (int i = 0; i < g->world.n_edits; i++)
        if (g->world.edits[i].n)
            n += 10 + 3L * g->world.edits[i].n;
    for (int i = 0; i < g->world.n_other; i++)
        if (g->world.other[i].n)
            n += 10 + 3L * g->world.other[i].n;
    for (int i = 0; i < g->chests.n; i++)
        n += 12 + 3L * filled(&g->chests.all[i]);
    return n + 8 + 4L * worldgen_kept_land();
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
    buf[50] = (uint8_t)(g->knocked_out ? HEALTH_MAX : g->health), buf[51] = g->peaceful != 0;
    put32(buf + 52, (uint32_t)g->spawn_x), put32(buf + 56, (uint32_t)g->spawn_y);
    put32(buf + 60, (uint32_t)g->spawn_z);
    Slot inv[BAG_SLOTS], grid[GRID_CELLS];
    memcpy(inv, g->inv, sizeof inv);
    memcpy(grid, g->grid, sizeof grid);
    grid_return(inv, grid);             /* (saved with the Tab screen open) */
    for (int i = 0; i < BAG_SLOTS; i++) {
        const int empty = !inv[i].count;
        buf[64 + 2 * i] = empty ? 0 : inv[i].item;
        buf[65 + 2 * i] = empty ? 0 : inv[i].count;
    }
    put32(buf + 112, g->day_ms % DAY_MS);
    memset(buf + 116, 0, 8);
    buf[116] = (uint8_t)w->realm, buf[122] = (uint8_t)worldgen_land_kind();
    if (g->has_ring) {
        buf[117] = (uint8_t)(g->ring_y + 1);
        put16(buf + 118, (unsigned)(g->ring_x & 0xFFFF)), put16(buf + 120, (unsigned)(g->ring_z & 0xFFFF));
    }
    long at = SAVE_HEAD;
    uint32_t chunks = 0;
    for (int set = 0; set < 2; set++) {     /* this realm's changes, then the other's */
        const ChunkEdits *edits = set ? w->other : w->edits;
        const int n_edits = set ? w->n_other : w->n_edits;
        const unsigned hollow = (w->realm == REALM_HOLLOW) != set ? IN_HOLLOW : 0;
        for (int i = 0; i < n_edits; i++) {
            const ChunkEdits *e = &edits[i];
            if (!e->n)
                continue;
            chunks++;
            put32(buf + at, (uint32_t)e->cx), put32(buf + at + 4, (uint32_t)e->cz);
            put16(buf + at + 8, e->n | hollow);
            at += 10;
            for (int k = 0; k < e->n; k++, at += 3)
                put16(buf + at, e->at[k]), buf[at + 2] = e->block[k];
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
                buf[at] = (uint8_t)k, buf[at + 1] = c->s[k].item, buf[at + 2] = c->s[k].count, at += 3;
    }
    put32(buf + at, (uint32_t)worldgen_kept_land()), at += 4;
    for (int i = 0; i < worldgen_kept_land(); i++, at += 4) {
        int ax, az;
        worldgen_kept_area(i, &ax, &az);
        put16(buf + at, (unsigned)(ax & 0xFFFF)), put16(buf + at + 2, (unsigned)(az & 0xFFFF));
    }
    put32(buf + 16, (uint32_t)at);
    put32(buf + 20, fnv1a(buf + 24, at - 24));
    return at;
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
    *version = 4;
    if (len >= SAVE_HEAD && !memcmp(buf, MAGIC, 16))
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
        if (x < -32768 || x > 32767 || z < -32768 || z > 32767 || y >= WORLD_H || realm > REALM_HOLLOW ||
            n > CHEST_SLOTS || zero || p + 3L * n > len)
            return -1;
        const int to = c ? chests_add(c, realm, x, y, z) : 0;
        if (to < 0)
            return -1;
        for (int k = 0, last = -1; k < n; k++, p += 3) {
            const int slot = buf[p], item = item_of(s->version, buf[p + 1]), count = buf[p + 2];
            if (slot <= last || slot >= CHEST_SLOTS || !item_valid(item) || !count || count > item_stack(item))
                return -1;
            last = slot;
            if (c)
                c->all[to].s[slot].item = (uint8_t)item, c->all[to].s[slot].count = (uint8_t)count;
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

int save_check(const uint8_t *buf, long len, SaveInfo *info)
{
    int version;
    const long head = head_of(buf, len, &version);
    if (!head || get32(buf + 16) != (uint32_t)len || get32(buf + 20) != fnv1a(buf + 24, len - 24))
        return -1;
    SaveInfo s;
    memset(&s, 0, sizeof s);
    s.version = version;
    s.seed = get32(buf + 24);
    s.x = (fix)get32(buf + 28), s.y = (fix)get32(buf + 32), s.z = (fix)get32(buf + 36);
    s.yaw = (int)get32(buf + 40), s.pitch = (int)get32(buf + 44);
    if (!position_ok(s.x, s.y, s.z) || s.yaw < 0 || s.yaw > ANGLE_MASK ||
        s.pitch < -PITCH_MAX || s.pitch > PITCH_MAX)
        return -1;
    if (s.version == 1) {               /* part C: a hotbar of blocks, played as creative */
        for (int i = 0; i < HOTBAR_SLOTS; i++) {
            s.inv[i].item = buf[48 + i], s.inv[i].count = 1;
            if (!item_is_block(s.inv[i].item) || !item_valid(s.inv[i].item))
                return -1;
        }
        s.slot = buf[56];
        if (s.slot >= HOTBAR_SLOTS || buf[57] || buf[58] || buf[59])
            return -1;
        s.mode = MODE_CREATIVE, s.health = HEALTH_MAX;
        s.spawn_x = s.x, s.spawn_y = s.y, s.spawn_z = s.z;
        s.chunks = (long)get32(buf + 60);
    } else {
        s.mode = buf[48], s.slot = buf[49], s.health = buf[50];
        if (s.mode > MODE_CREATIVE || s.slot >= HOTBAR_SLOTS || s.health < 1 ||
            s.health > HEALTH_MAX || buf[51] > 1)
            return -1;
        s.peaceful = buf[51];
        s.spawn_x = (fix)get32(buf + 52), s.spawn_y = (fix)get32(buf + 56);
        s.spawn_z = (fix)get32(buf + 60);
        if (!position_ok(s.spawn_x, s.spawn_y, s.spawn_z))
            return -1;
        for (int i = 0; i < BAG_SLOTS; i++) {
            s.inv[i].item = (uint8_t)item_of(s.version, buf[64 + 2 * i]), s.inv[i].count = buf[65 + 2 * i];
            if (s.inv[i].count ? !item_valid(s.inv[i].item) || s.inv[i].count > item_stack(s.inv[i].item)
                               : s.inv[i].item != 0)
                return -1;
        }
        s.day_ms = get32(buf + 112);
        if (s.day_ms >= DAY_MS)
            return -1;
        s.realm = buf[116];
        s.land = buf[122];
        s.has_ring = buf[117] != 0;
        s.ring_y = buf[117] - 1;
        s.ring_x = (int16_t)get16(buf + 118), s.ring_z = (int16_t)get16(buf + 120);
        if (s.realm > REALM_HOLLOW || s.ring_y >= WORLD_H || s.land >= LAND_KINDS || buf[123] ||
            (!s.has_ring && (s.ring_x || s.ring_z)) || (s.realm == REALM_HOLLOW && !s.has_ring))
            return -1;
        s.chunks = (long)get32(buf + 124);
    }
    s.changes = 0;
    long at = head;
    for (long c = 0; c < s.chunks; c++) {
        if (at + 10 > len)
            return -1;
        const int32_t cx = (int32_t)get32(buf + at), cz = (int32_t)get32(buf + at + 4);
        const unsigned n = get16(buf + at + 8) & ~IN_HOLLOW;
        if ((get16(buf + at + 8) & IN_HOLLOW) && s.version < 2)
            return -1;
        at += 10;
        if (cx < -LIMIT_CHUNK || cx > LIMIT_CHUNK || cz < -LIMIT_CHUNK || cz > LIMIT_CHUNK ||
            n == 0 || n > MAX_CHANGES || at + 3L * (long)n > len)
            return -1;
        for (unsigned k = 0; k < n; k++, at += 3)
            if ((get16(buf + at) & 63) >= WORLD_H || buf[at + 2] >= B_COUNT)
                return -1;
        s.changes += n;
    }
    if (s.version >= 3 && chests_and_areas(buf, len, &at, &s, 0))
        return -1;
    if (at != len)
        return -1;
    *info = s;
    return 0;
}

int save_put_chests(Chests *c, const uint8_t *buf, long len)
{
    SaveInfo s;
    if (save_check(buf, len, &s))
        return -1;
    if (s.version < 3)
        return 0;
    long at = SAVE_HEAD;
    for (long i = 0; i < s.chunks; i++)
        at += 10 + 3L * (long)(get16(buf + at + 8) & ~IN_HOLLOW);
    return chests_and_areas(buf, len, &at, &s, c);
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
        const unsigned n = get16(buf + at + 8) & ~IN_HOLLOW;
        const int realm = get16(buf + at + 8) & IN_HOLLOW ? REALM_HOLLOW : REALM_SURFACE;
        at += 10;
        const int other = realm != w->realm;
        if (other)
            world_swap_realm(w);        /* (the other realm's changes are kept too) */
        int bad = 0;
        for (unsigned k = 0; k < n && !bad; k++, at += 3) {
            const unsigned where = get16(buf + at);
            bad = world_remember(w, cx * CHUNK + (int)(where >> 10 & 15),
                                 (int)(where & 63), cz * CHUNK + (int)(where >> 6 & 15),
                                 buf[at + 2]) != 0;
        }
        if (other)
            world_swap_realm(w);
        if (bad)
            return -1;
    }
    return 0;
}
