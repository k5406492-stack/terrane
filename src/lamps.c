/* Lamplight: see lamps.h. */
#include "lamps.h"
#include <stdlib.h>
#include <string.h>

#define STEP_Z ((uint32_t)WORLD_H)
#define STEP_X ((uint32_t)WORLD_H << WORLD_XZ_LOG)
#define Z_MASK ((uint32_t)(WORLD_XZ - 1) << WORLD_H_LOG)
#define ALL (WORLD_VOLUME - 1)

static uint8_t shines[S_END], stops[S_END];

int lamp_of(Block b)
{
    if (block_liquid(b))
        return liquid_kind(b) == LIQUID_LAVA ? 15 : liquid_kind(b) == LIQUID_GLOW ? 10 : 0;
    if (b >= S_HOME)
        return b == S_GNARL + 1 ? 7 : b == S_BEACON ? 15 : shape_trial(b) ? b == S_TRIAL + 1 ? 8 : 4 : shape_vault(b) ? b == S_VAULT + 2 ? 0 : 6 : b == S_CAMPFIRE ? 15 : b == S_SMOKER + 1 ? 13 : shape_rod(b) ? 14 : b == S_SENSOR + 1 ? 3 : 0;
    if (shape_only(b))
        return shape_torch(b) ? 14 : shape_spark_torch(b) && b < S_SPARK_TORCH + 5 ? 7 : shape_portal(b) ? 11 : b == S_GATE ? 15 : shape_frame(b) ? 1 : b == S_VINE + 1 ? 14 : shape_lichen(b) ? 7 : shape_cluster(b) ? 5 : 0;
    switch (b) {
    case B_LANTERN: case B_GLOWROCK: case B_LAMP_LIT: case B_JACK: case B_LAVA: case B_SEA_LAMP: return 15;
    case B_FURNACE_LIT: return 13;
    case B_GLOWCAP: return 12;
    case B_GLOWWATER: case B_RIFT_STONE: return 10;
    case B_GLOW_MOSS: case B_RUNE_TABLE: return 7;
    default: return 0;
    }
}

int lamp_whose(Block b)
{
    if (block_liquid(b))
        return liquid_kind(b) == LIQUID_LAVA ? LAMP_ORANGE : LAMP_GREEN;
    if (shape_only(b))
        return b == S_GNARL + 1 ? LAMP_ORANGE : b == S_BEACON ? LAMP_GREEN : shape_portal(b) || b == S_GATE || shape_cluster(b) ? LAMP_VIOLET : shape_lichen(b) ? LAMP_GREEN : LAMP_WARM;
    switch (b) {
    case B_LAVA: return LAMP_ORANGE;
    case B_RUNE_TABLE: return LAMP_VIOLET;
    case B_GLOWCAP: case B_GLOWWATER: case B_RIFT_STONE: case B_GLOW_MOSS: return LAMP_GREEN;
    default: return LAMP_WARM;
    }
}

#define LEVEL(cell) ((cell) & 15)

void lamps_reset(Lamps *l)
{
    uint8_t *const cell = l->cell ? l->cell : malloc(LAMP_CELLS);
    const unsigned changed = l->changed;
    memset(l, 0, sizeof *l);
    l->cell = cell, l->changed = changed + 1;
    for (int i = 0; i < LAMP_SLOTS; i++)
        for (int k = 0; k < LAMP_SLOTS; k++)
            l->cx[i][k] = l->cz[i][k] = NO_CHUNK;
    for (int b = 0; b < S_END; b++) {
        shines[b] = (uint8_t)lamp_of((Block)b);
        shines[b] |= (uint8_t)(shines[b] ? lamp_whose((Block)b) << 4 : 0);
        /* light goes through what isn't a whole block, water, glass and leaves */
        stops[b] = block_firm((Block)b) && (!block_shaped((Block)b) || shape_loose((Block)b)) && !(b == B_GLASS || b == B_ICE ||
                   (block_plant((Block)b) && b != B_LOG && b != B_PALE_LOG && b != B_SAVANNA_LOG &&
                    b != B_RAIN_LOG && b != B_DARK_LOG));
    }
}

void lamps_free(Lamps *l)
{
    free(l->cell);
    l->cell = 0;
}

/* A cell's own light: its block's, or its shaped block's */
static int own_light(const World *w, uint32_t i)
{
    const uint8_t b = w->blocks[i];
    if (b)
        return shines[b];
    const int x = (int)(i >> (WORLD_XZ_LOG + WORLD_H_LOG)), z = (int)(i >> WORLD_H_LOG) & (WORLD_XZ - 1);
    return w->shapes[x >> CHUNK_LOG][z >> CHUNK_LOG].n ? shines[world_shape(w, x, (int)(i & (WORLD_H - 1)), z)] : 0;
}

/* The six cells round i; 0 for those out of the lit chunks (or the world) */
static int around(const Lamps *l, uint32_t i, uint32_t out[6])
{
    int n = 0;
    const int y = (int)(i & (WORLD_H - 1)), z = (int)(i >> WORLD_H_LOG) & (CHUNK - 1);
    const int x = (int)(i >> (WORLD_XZ_LOG + WORLD_H_LOG)) & (CHUNK - 1);
    const int sx = (int)(i >> (WORLD_XZ_LOG + WORLD_H_LOG + CHUNK_LOG)) & (LAMP_SLOTS - 1), sz = (int)(i >> (WORLD_H_LOG + CHUNK_LOG)) & (LAMP_SLOTS - 1);
    if (y)
        out[n++] = i - 1;
    if (y < WORLD_H - 1)
        out[n++] = i + 1;
#define THERE(dx, dz) (l->cx[(sx + (dx)) & (LAMP_SLOTS - 1)][(sz + (dz)) & (LAMP_SLOTS - 1)] == l->cx[sx][sz] + (dx) &&  \
                       l->cz[(sx + (dx)) & (LAMP_SLOTS - 1)][(sz + (dz)) & (LAMP_SLOTS - 1)] == l->cz[sx][sz] + (dz))
    if (z || THERE(0, -1))
        out[n++] = (i & ~Z_MASK) | ((i - STEP_Z) & Z_MASK);
    if (z < CHUNK - 1 || THERE(0, 1))
        out[n++] = (i & ~Z_MASK) | ((i + STEP_Z) & Z_MASK);
    if (x || THERE(-1, 0))
        out[n++] = (i - STEP_X) & ALL;
    if (x < CHUNK - 1 || THERE(1, 0))
        out[n++] = (i + STEP_X) & ALL;
#undef THERE
    return n;
}

static int spread(Lamps *l, const World *w, int cells);

static void push(Lamps *l, const World *w, uint32_t i)
{
    if (l->tail - l->head >= LAMP_QUEUE - 8)
        spread(l, w, LAMP_QUEUE / 2);
    l->queue[l->tail++ % LAMP_QUEUE] = i;
}

/* Is world index i's chunk the one its slot s holds? (The slot may have been given to another
 * 128 blocks on since: then they differ in the window's top bits) */
static inline int here(const Lamps *l, uint32_t i, uint32_t s)
{
    const int cx = l->cx[s >> 3][s & (LAMP_SLOTS - 1)], cz = l->cz[s >> 3][s & (LAMP_SLOTS - 1)];
    return cx != NO_CHUNK && ((uint32_t)cx & (SLOTS - 1)) == i >> (WORLD_XZ_LOG + WORLD_H_LOG + CHUNK_LOG) &&
           ((uint32_t)cz & (SLOTS - 1)) == (i >> (WORLD_H_LOG + CHUNK_LOG) & (SLOTS - 1));
}

/* Let the light of at most n waiting cells go on to those round them; returns what's left. */
static int spread(Lamps *l, const World *w, int n)
{
    while (l->head != l->tail && n-- > 0) {
        const uint32_t i = l->queue[l->head++ % LAMP_QUEUE];
        const uint32_t s = LAMP_SLOT(LAMP_AT(i));
        const int from = l->cell[LAMP_AT(i)], v = LEVEL(from) - 1;
        uint32_t near[6];
        if (v < 1 || !here(l, i, s))   /* (a chunk that has gone since) */
            continue;
        const uint8_t now = (uint8_t)(v | (from & 0x30));
        const uint32_t x = i >> (WORLD_XZ_LOG + WORLD_H_LOG) & (CHUNK - 1), z = i >> WORLD_H_LOG & (CHUNK - 1), y = i & (WORLD_H - 1);
        if (x - 1 < CHUNK - 2 && z - 1 < CHUNK - 2 && y - 1 < WORLD_H - 2) {
            /* (well inside its chunk, as most are: the six lie the same way in both maps, in the order `around` has them) */
            static const int32_t BY[6][2] = {{STEP_X, CHUNK * LAMP_SLOTS * WORLD_H}, {-(int32_t)STEP_X, -CHUNK * LAMP_SLOTS * WORLD_H},
                                             {STEP_Z, WORLD_H}, {-(int32_t)STEP_Z, -WORLD_H}, {1, 1}, {-1, -1}};
            uint8_t *const c = &l->cell[LAMP_AT(i)];
            const uint8_t *const b = &w->blocks[i];
            for (int k = 0; k < 6; k++) {
                if (LEVEL(c[BY[k][1]]) >= v || stops[b[BY[k][0]]])
                    continue;
                c[BY[k][1]] = now;
                if (v > 1 && l->tail - l->head < LAMP_QUEUE)
                    l->queue[l->tail++ % LAMP_QUEUE] = i + (uint32_t)BY[k][0];
            }
            l->any[s] = 1;
            continue;
        }
        for (int k = around(l, i, near) - 1; k >= 0; k--) {
            const uint32_t j = near[k], at = LAMP_AT(j);
            if (LEVEL(l->cell[at]) >= v || stops[w->blocks[j]])
                continue;
            l->cell[at] = now;
            l->any[LAMP_SLOT(at)] = 1;
            /* (a full queue: six at most for the one taken out; what is left waits its turn) */
            if (v > 1 && l->tail - l->head < LAMP_QUEUE)
                l->queue[l->tail++ % LAMP_QUEUE] = j;
        }
    }
    return l->head != l->tail;
}

static void source(Lamps *l, const World *w, uint32_t i, int v)
{
    const uint32_t at = LAMP_AT(i);
    if (LEVEL(l->cell[at]) >= LEVEL(v))
        return;
    l->cell[at] = (uint8_t)v;
    l->any[LAMP_SLOT(at)] = 1;
    push(l, w, i);
}

/* A chunk newly in the window: what shines in it, and the light its neighbours have for it */
static void light_chunk(Lamps *l, const World *w, int cx, int cz)
{
    const int sx = cx & (SLOTS - 1), sz = cz & (SLOTS - 1);
    const int lx = cx & (LAMP_SLOTS - 1), lz = cz & (LAMP_SLOTS - 1);
    l->any[lx << 3 | lz] = 0;
    for (int x = 0; x < CHUNK; x++)
        memset(&l->cell[LAMP_AT(WIDX(sx * CHUNK + x, 0, sz * CHUNK))], 0, CHUNK * WORLD_H);
    l->cx[lx][lz] = cx, l->cz[lx][lz] = cz;
    for (int x = 0; x < CHUNK; x++)
        for (int z = 0; z < CHUNK; z++) {
            const uint32_t c = WIDX(sx * CHUNK + x, 0, sz * CHUNK + z);
            const uint8_t *const b = &w->blocks[c];
            const int top = w->cols[col_place(c >> WORLD_H_LOG)];
            for (int y = 0; y < top; y++)
                if (shines[b[y]])
                    source(l, w, c + (uint32_t)y, shines[b[y]]);
        }
    const ShapeSlot *const s = &w->shapes[sx][sz];
    for (int i = 0; i < s->n; i++)
        if (shines[s->id[i]])
            source(l, w, WIDX(sx * CHUNK + (s->at[i] >> 10), s->at[i] & (WORLD_H - 1), sz * CHUNK + (s->at[i] >> 6 & (CHUNK - 1))),
                   shines[s->id[i]]);
    static const int8_t SIDE[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    for (int k = 0; k < 4; k++) {
        const int dx = SIDE[k][0], dz = SIDE[k][1], nx = (lx + dx) & (LAMP_SLOTS - 1), nz = (lz + dz) & (LAMP_SLOTS - 1);
        const int wx = (sx + dx) & (SLOTS - 1), wz = (sz + dz) & (SLOTS - 1);
        if (l->cx[nx][nz] != cx + dx || l->cz[nx][nz] != cz + dz || !l->any[nx << 3 | nz])
            continue;
        for (int a = 0; a < CHUNK; a++)
            for (int y = 0; y < WORLD_H; y++) {
                const uint32_t i = WIDX(wx * CHUNK + (dx ? dx > 0 ? 0 : CHUNK - 1 : a), y,
                                        wz * CHUNK + (dz ? dz > 0 ? 0 : CHUNK - 1 : a));
                if (LEVEL(l->cell[LAMP_AT(i)]) > 1)
                    push(l, w, i);
            }
    }
}

/* Block i is another one now: take away the light that went through it or came from it, as
 * far as it went, then let what shines on from the edge of that, and its own, back in. */
static void block_changed(Lamps *l, const World *w, uint32_t i)
{
    static struct { uint32_t i; uint8_t v; } gone[LAMP_QUEUE];
    uint32_t near[6];
    int head = 0, tail = 0;
    const int was = LEVEL(l->cell[LAMP_AT(i)]);
    l->cell[LAMP_AT(i)] = 0;
    if (was)
        gone[tail].i = i, gone[tail++].v = (uint8_t)was;
    while (head < tail) {
        const int v = gone[head].v;
        const uint32_t from = gone[head++].i;
        for (int k = around(l, from, near) - 1; k >= 0; k--) {
            const uint32_t j = near[k];
            const int u = LEVEL(l->cell[LAMP_AT(j)]);
            if (!u)
                continue;
            if (u < v && tail < LAMP_QUEUE) {
                l->cell[LAMP_AT(j)] = 0;
                gone[tail].i = j, gone[tail++].v = (uint8_t)u;
            } else {
                push(l, w, j);
            }
        }
    }
    for (int k = 0; k < tail; k++) {
        const int own = own_light(w, gone[k].i);
        if (own)
            source(l, w, gone[k].i, own);
    }
    if (!was) {
        const int own = own_light(w, i);
        if (own)
            source(l, w, i, own);
        if (!stops[w->blocks[i]])
            for (int k = around(l, i, near) - 1; k >= 0; k--)
                if (LEVEL(l->cell[LAMP_AT(near[k])]) > 1)
                    push(l, w, near[k]);
    }
}

int lamps_update(Lamps *l, World *w, int x, int z, int cells)
{
    const int pcx = chunk_of(x), pcz = chunk_of(z);
    if (!l->cell) {
        w->lit_n = 0;
        return 0;
    }
    if (l->ready && l->pcx == pcx && l->pcz == pcz && l->chunks_made == w->chunks_made && !w->lit_n && l->head == l->tail)
        return 0;
    if (l->pcx != pcx || l->pcz != pcz || l->chunks_made != w->chunks_made || w->lit_n > LIT_CHANGES) {
        /* what is too far off now, or not the world's any more, goes; after more changes than
         * could be noted, all of it */
        const int all = w->lit_n > LIT_CHANGES;
        l->pcx = pcx, l->pcz = pcz, l->chunks_made = w->chunks_made, l->ready = 0;
        for (int i = 0; i < LAMP_SLOTS; i++)
            for (int k = 0; k < LAMP_SLOTS; k++) {
                const int cx = l->cx[i][k], cz = l->cz[i][k];
                if (cx != NO_CHUNK && (all || abs(cx - pcx) > LAMP_SLOTS / 2 || abs(cz - pcz) > LAMP_SLOTS / 2 ||
                                       w->slot_cx[cx & (SLOTS - 1)][cz & (SLOTS - 1)] != cx ||
                                       w->slot_cz[cx & (SLOTS - 1)][cz & (SLOTS - 1)] != cz))
                    l->cx[i][k] = l->cz[i][k] = NO_CHUNK, l->any[i << 3 | k] = 0;
            }
    }
    if (w->lit_n && w->lit_n <= LIT_CHANGES) {
        for (int k = 0; k < w->lit_n; k++) {
            const uint32_t i = w->lit_at[k];
            if (here(l, i, LAMP_SLOT(LAMP_AT(i))))
                block_changed(l, w, i), l->waiting = 1;
        }
        spread(l, w, LAMP_QUEUE);           /* (you see it at once) */
    }
    w->lit_n = 0;
    if (l->head != l->tail) {
        spread(l, w, cells);
    } else if (!l->ready) {
        /* the nearest chunk without its light yet */
        int best = 99, bx = 0, bz = 0;
        for (int dx = -LAMP_ROUND; dx <= LAMP_ROUND; dx++)
            for (int dz = -LAMP_ROUND; dz <= LAMP_ROUND; dz++) {
                const int cx = pcx + dx, cz = pcz + dz, i = cx & (SLOTS - 1), k = cz & (SLOTS - 1);
                const int far = dx * dx + dz * dz;
                if (far < best && w->slot_cx[i][k] == cx && w->slot_cz[i][k] == cz &&
                    (l->cx[cx & (LAMP_SLOTS - 1)][cz & (LAMP_SLOTS - 1)] != cx || l->cz[cx & (LAMP_SLOTS - 1)][cz & (LAMP_SLOTS - 1)] != cz))
                    best = far, bx = cx, bz = cz;
            }
        if (best == 99) {
            l->ready = 1;
        } else {
            light_chunk(l, w, bx, bz);
            l->waiting |= l->head != l->tail;
            spread(l, w, cells);
        }
    }
    if (l->waiting && l->head == l->tail)
        l->waiting = 0, l->changed++;
    return !l->ready || l->head != l->tail;
}

int lamps_at(const Lamps *l, const World *w, int x, int y, int z)
{
    if (!l->cell || (unsigned)y >= WORLD_H || !world_loaded(w, x, z))
        return 0;
    const uint32_t i = WIDX(x, y, z);
    return here(l, i, LAMP_SLOT(LAMP_AT(i))) ? LEVEL(l->cell[LAMP_AT(i)]) : 0;
}
