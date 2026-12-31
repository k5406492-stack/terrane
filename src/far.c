/* The far land's maps (far.h). */
#include <string.h>

#include "far.h"
#include "worldgen.h"

void far_reset(FarMap *m, uint32_t seed)
{
    m->seed = seed;
    m->on = 1;
    m->made = 0;
    m->max_top = 0;
    for (int l = 0; l < FAR_LEVELS; l++) {
        FarLevel *v = &m->lv[l];
        memset(v->top, 0, sizeof v->top);
        v->cx = v->cz = 0;
        v->ring = FAR_FIRST[l], v->at = 0, v->half = 0;
    }
}

/* the tile at place i round ring r (8r places: the top row left to right, the right side
 * down, the bottom row right to left, the left side up) */
static void ring_tile(const FarLevel *v, int i, int *tx, int *tz)
{
    const int r = v->ring, side = 2 * r;
    int x, z;
    if (i < side)
        x = -r + i, z = -r;
    else if (i < 2 * side)
        x = r, z = -r + (i - side);
    else if (i < 3 * side)
        x = r - (i - 2 * side), z = r;
    else
        x = -r, z = r - (i - 3 * side);
    *tx = v->cx + x, *tz = v->cz + z;
}

static inline int is_leaf(Block b)
{
    return b == B_LEAVES || b == B_NEEDLES || b == B_PALE_LEAVES || b == B_SAVANNA_LEAVES ||
           b == B_RAIN_LEAVES || b == B_AMBER_LEAVES || b == B_RUST_LEAVES || b == B_DARK_LEAVES ||
           b == B_BLOSSOM_LEAVES || b == B_TOAD_CAP;
}

static inline int is_log(Block b)
{
    return b == B_LOG || b == B_PALE_LOG || b == B_SAVANNA_LOG || b == B_RAIN_LOG || b == B_DARK_LOG || b == B_TOAD_STEM;
}

/* One column of the world, as seen from far off. */
/* (the far land knows no block from B_FAR on: what is like it) */
static uint32_t far_cell(const uint8_t *col, int y)
{
    const uint8_t b = col[y];
    return FAR_CELL(b < B_FAR ? b : B_SLATE, y);
}

static uint32_t scan_column(const uint8_t *col, int *top)
{
    int y = WORLD_H - 1;
    while (y >= 3 && (y & 3) == 3 && !*(const uint32_t *)(const void *)(col + y - 3))
        y -= 4;
    while (y > 0 && col[y] == B_AIR)
        y--;
    *top = y + 1;
    if (y <= 0 || !is_leaf(col[y]))
        return far_cell(col, y > 0 ? y : 0);
    const int hi = y;
    const uint8_t leaf = col[y];
    while (y > 0 && is_leaf(col[y]))
        y--;
    const int lo = y + 1, trunk = is_log(col[y]);
    while (y > 0 && (col[y] == B_AIR || is_leaf(col[y]) || is_log(col[y])))
        y--;
    const uint32_t c = far_cell(col, y);
    return FAR_CROWNED(c, hi - y, lo - y > 15 ? 15 : lo - y, leaf, trunk);
}

void far_lie(uint32_t *cell, int stride, int n, int j0, int j1, int reach)
{
    static int8_t y[CHUNK][CHUNK];
    for (int j = j0; j < j1; j++)
        for (int i = 0; i < n; i++)
            y[j][i] = (int8_t)FAR_Y(cell[j * stride + i]);
    for (int j = j0; j < j1; j++)
        for (int i = 0; i < n; i++) {
            uint32_t *const c = &cell[j * stride + i];
            if (FAR_LO(*c) || FAR_BLOCK(*c) == B_WATER)
                continue;
            const int a = i < reach ? 0 : i - reach, b = i + reach >= n ? n - 1 : i + reach;
            const int e = j - reach < j0 ? j0 : j - reach, f = j + reach >= j1 ? j1 - 1 : j + reach;
            /* the light comes from the south-west: rising to the north and the east faces it */
            const int up = (y[j][b] - y[j][a]) * 2 * reach / (b - a) + (y[e][i] - y[f][i]) * 2 * reach / (f - e);
            const uint32_t lie = up > reach ? 0 : up >= -reach ? FAR_LEVEL : up >= -3 * reach ? 2 : 3;
            *c = (*c & ~(3u << 17)) | lie << 17;
        }
}

/* Level 0's tile (tx, tz): the world's chunk of the same place. */
static int scan_tile(uint32_t *cell, const World *w, int tx, int tz)
{
    int high = 1;
    static uint32_t t[CHUNK * CHUNK];
    for (int z = 0; z < CHUNK; z++)
        for (int x = 0; x < CHUNK; x++) {
            int top;
            t[z * CHUNK + x] = scan_column(w->blocks + WIDX(tx * CHUNK + x, 0, tz * CHUNK + z), &top);
            high = top > high ? top : high;
        }
    far_lie(t, CHUNK, CHUNK, 0, CHUNK, 3);
    for (int i = 0; i < CHUNK * CHUNK; i++)            /* (gentler: the land before it shows none) */
        if (!FAR_LO(t[i]) && FAR_LIE(t[i]) == 3)
            t[i] -= 1u << 17;
    for (int z = 0; z < CHUNK; z++)
        for (int x = 0; x < CHUNK; x++)
            cell[far_slot(tx * CHUNK + x, tz * CHUNK + z)] = t[z * CHUNK + x];
    return high;
}

int far_update(FarMap *m, const World *w, int x, int z, int budget)
{
    if (!m->on || m->seed != w->seed)
        far_reset(m, w->seed);
    int made = 0, did = 0;
    /* the 4 x 4 map first: with it alone there is land a good way out; the widest last, as it
     * takes the longest and shows the least */
    static const int8_t ORDER[FAR_LEVELS] = {2, 1, 0, 3};
    for (int o = 0; o < FAR_LEVELS; o++) {
        const int l = ORDER[o];
        FarLevel *v = &m->lv[l];
        const int tl = FAR_TLOG[l] + l;                     /* blocks across a tile, log 2 */
        if (x >> tl != v->cx || z >> tl != v->cz) {
            v->cx = x >> tl, v->cz = z >> tl;
            v->ring = FAR_FIRST[l], v->at = 0, v->half = 0;
            /* the tiles all round the player may be built in: read afresh when they are
             * far off again */
            if (l == 0)
                for (int a = -1; a <= 1; a++)
                    for (int b = -1; b <= 1; b++)
                        v->top[far_tile(0, v->cx + a, v->cz + b)] = 0;
        }
        while (v->ring <= FAR_RINGS[l]) {
            int tx, tz;
            ring_tile(v, v->at, &tx, &tz);
            const int s = far_tile(l, tx, tz);
            if (!v->top[s] || v->tx[s] != tx || v->tz[s] != tz) {
                if (budget <= 0)
                    break;
                int top;
                if (l == 0) {
                    if (!world_loaded(w, tx * CHUNK, tz * CHUNK))
                        break;                              /* later, when its chunk is made */
                    top = scan_tile(v->cell, w, tx, tz);
                } else {
                    /* (level 3's take the longest: a half at a time) */
                    static uint32_t t[8 * 8];
                    const int whole = l < 3, j0 = v->half ? 4 : 0, j1 = whole || v->half ? 8 : 4;
                    top = worldgen_far_rows(m->seed, tx, tz, l, t, 8, j0, j1);
                    if (whole)
                        far_lie(t, 8, 8, 0, 8, l == 1 ? 2 : 1);
                    else
                        far_lie(t, 8, 8, j0, j1, 1);
                    for (int i = j0 * 8; i < j1 * 8; i++)
                        v->cell[far_slot(tx * 8 + (i & 7), tz * 8 + (i >> 3))] = t[i];
                    budget -= FAR_COST[l], did = 1;
                    if (!whole && !v->half) {
                        v->half = 1, v->half_top = top;
                        v->top[s] = 0;                      /* (the slot's old tile is gone) */
                        continue;
                    }
                    if (v->half)
                        top = v->half_top > top ? v->half_top : top, v->half = 0;
                }
                v->tx[s] = tx, v->tz[s] = tz, v->top[s] = (uint8_t)top;
                m->max_top = top > m->max_top ? top : m->max_top;
                budget -= l ? 0 : FAR_COST[0];
                made++, did = 1;
            }
            if (++v->at >= 8 * v->ring)
                v->at = 0, v->ring++;
        }
    }
    m->made += (unsigned)made;
    return did;
}

int far_ready(const FarMap *m, int l, int32_t x, int32_t z)
{
    const FarLevel *v = &m->lv[l];
    const int r = v->ring - 1, tl = FAR_TLOG[l] + l;
    const int bx = x >> 16, bz = z >> 16;
    const int a = bx - (v->cx - r) * (1 << tl), b = (v->cx + r + 1) * (1 << tl) - 1 - bx;
    const int c = bz - (v->cz - r) * (1 << tl), d = (v->cz + r + 1) * (1 << tl) - 1 - bz;
    const int e = a < b ? a : b, f = c < d ? c : d;
    return e < f ? e : f;
}

int far_filled(const FarMap *m)
{
    for (int l = 0; l < FAR_LEVELS; l++)
        if (m->lv[l].ring <= FAR_RINGS[l])
            return 0;
    return m->on;
}
