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
        v->ring = FAR_FIRST[l], v->at = 0;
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

static inline int is_leaf(uint8_t b)
{
    return b == B_LEAVES || b == B_NEEDLES || b == B_PALE_LEAVES || b == B_SAVANNA_LEAVES ||
           b == B_RAIN_LEAVES || b == B_AMBER_LEAVES || b == B_RUST_LEAVES;
}

static inline int is_log(uint8_t b)
{
    return b == B_LOG || b == B_PALE_LOG || b == B_SAVANNA_LOG || b == B_RAIN_LOG;
}

/* One column of the world, as seen from far off. */
static uint32_t scan_column(const uint8_t *col, int *top)
{
    int y = WORLD_H - 1;
    while (y >= 3 && (y & 3) == 3 && !*(const uint32_t *)(const void *)(col + y - 3))
        y -= 4;
    while (y > 0 && col[y] == B_AIR)
        y--;
    *top = y + 1;
    if (y <= 0 || !is_leaf(col[y]))
        return FAR_CELL(col[y > 0 ? y : 0], y > 0 ? y : 0);
    const int hi = y;
    const uint8_t leaf = col[y];
    while (y > 0 && is_leaf(col[y]))
        y--;
    const int lo = y + 1, trunk = is_log(col[y]);
    while (y > 0 && (col[y] == B_AIR || is_leaf(col[y]) || is_log(col[y])))
        y--;
    const uint32_t c = FAR_CELL(col[y], y);
    return FAR_CROWNED(c, hi - y, lo - y > 15 ? 15 : lo - y, leaf, trunk);
}

/* Level 0's tile (tx, tz): the world's chunk of the same place. */
static int scan_tile(uint32_t *cell, const World *w, int tx, int tz)
{
    int high = 1;
    for (int z = 0; z < CHUNK; z++) {
        uint32_t *o = cell + far_slot(tx * CHUNK, tz * CHUNK + z);
        for (int x = 0; x < CHUNK; x++) {
            int top;
            o[x] = scan_column(w->blocks + WIDX(tx * CHUNK + x, 0, tz * CHUNK + z), &top);
            high = top > high ? top : high;
        }
    }
    return high;
}

int far_update(FarMap *m, const World *w, int x, int z, int budget)
{
    if (!m->on || m->seed != w->seed)
        far_reset(m, w->seed);
    int made = 0;
    /* the widest map first: with it alone there is land all the way out */
    for (int l = FAR_LEVELS - 1; l >= 0; l--) {
        FarLevel *v = &m->lv[l];
        const int tl = FAR_TLOG[l] + l;                     /* blocks across a tile, log 2 */
        if (x >> tl != v->cx || z >> tl != v->cz) {
            v->cx = x >> tl, v->cz = z >> tl;
            v->ring = FAR_FIRST[l], v->at = 0;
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
                    top = worldgen_far_tile(m->seed, tx, tz, l,
                                            v->cell + far_slot(tx * 8, tz * 8), FAR_N);
                }
                v->tx[s] = tx, v->tz[s] = tz, v->top[s] = (uint8_t)top;
                m->max_top = top > m->max_top ? top : m->max_top;
                budget -= FAR_COST[l];
                made++;
            }
            if (++v->at >= 8 * v->ring)
                v->at = 0, v->ring++;
        }
    }
    m->made += (unsigned)made;
    return made;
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
