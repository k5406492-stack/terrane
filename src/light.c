/* Light on the land: see light.h. */
#include "light.h"
#include <string.h>
#include "fixed.h"

void light_reset(Light *l)
{
    memset(l, 0, sizeof *l);
    for (int i = 0; i < SLOTS; i++)
        for (int k = 0; k < SLOTS; k++)
            l->cx[i][k] = l->cz[i][k] = NO_CHUNK;
    l->step = -1;
}

int light_shade(int sun)
{
    const int up = sun < ANGLE_STEPS / 4 ? sun : ANGLE_STEPS / 2 - sun;  /* over the horizon */
    const int s = (up - DEG(8)) * 12 / DEG(16);
    return sun < 0 || s < 0 ? 0 : s > 12 ? 12 : s;
}

/* How far the sun's rays come down over a block, in 256ths of one, and which way along x it
 * stands. Never steeper than 4: straight overhead there would be no shadows at all. */
static int sun_slope(int step, int *to)
{
    const int a = (2 * step + 1) * (ANGLE_STEPS / 2) / (2 * SUN_STEPS);
    const fix s = fsin(a), c = fcos(a), run = c < 0 ? -c : c;
    *to = c < 0 ? -1 : 1;
    return run * 4 <= s ? 4 * 256 : (int)((int64_t)s * 256 / run);
}

/* n lines from z0 on (window columns, within one chunk's 16), across the whole window */
static void make_lines(Light *l, const World *w, int z0, int n)
{
    int to, h[CHUNK] = {0};
    const int down = sun_slope(l->step, &to), sz = z0 >> CHUNK_LOG & (SLOTS - 1);
    for (int i = 0; i < SLOTS; i++) {
        /* from the chunk nearest the sun to the furthest */
        const int cx = l->pcx + (to > 0 ? SLOTS / 2 - 1 - i : i - SLOTS / 2), sx = cx & (SLOTS - 1);
        const int there = w->slot_cx[sx][sz] == cx && w->slot_cz[sx][sz] != NO_CHUNK;
        for (int k = 0; k < CHUNK; k++) {
            const int x = sx * CHUNK + (to > 0 ? CHUNK - 1 - k : k);
            const uint8_t *const cols = &w->cols[COL_IDX(x, z0)];
            uint8_t *const out = &l->shade[COL_IDX(x, z0)];
            for (int z = 0; z < n; z++) {
                const int top = there ? cols[z] << 8 : 0, under = h[z] - down;
                const int v = h[z] = top > under ? top : under;
                out[z] = (uint8_t)(v < 0 ? 0 : v >= 255 << 6 ? 255 : v >> 6);
            }
        }
    }
}

void light_update(Light *l, World *w, int x, int z, int sun, int strips)
{
    const int was = l->strips || l->step < 0;
    const int step = sun < 0 ? SUN_STEPS / 4 : sun >= ANGLE_STEPS / 2 ? l->step < 0 ? 0 : l->step
                                                                     : sun * SUN_STEPS / (ANGLE_STEPS / 2);
    int done = 0;
    if (l->step < 0)
        strips = CHUNK;                     /* the first time all of it */
    if (step != l->step)
        l->step = step, l->strips = 0xFFFF;
    l->pcx = chunk_of(x), l->pcz = chunk_of(z);
    if (l->chunks_made != w->chunks_made) {
        l->chunks_made = w->chunks_made;
        for (int i = 0; i < SLOTS; i++)
            for (int k = 0; k < SLOTS; k++)
                if (l->cx[i][k] != w->slot_cx[i][k] || l->cz[i][k] != w->slot_cz[i][k]) {
                    l->cx[i][k] = w->slot_cx[i][k], l->cz[i][k] = w->slot_cz[i][k];
                    l->strips |= (uint16_t)(1u << k);
                }
    }
    /* what was built or dug: its lines, now */
    if (w->cols_changed) {
        for (int i = 0; i < WORLD_XZ / 32; i++)
            for (uint32_t b = w->line_changed[i]; b; b &= b - 1) {
                const int line = i * 32 + __builtin_ctz(b);
                if (!(l->strips >> (line >> CHUNK_LOG) & 1))
                    make_lines(l, w, line, 1);
            }
        memset(w->line_changed, 0, sizeof w->line_changed);
        w->cols_changed = 0;
    }
    while (l->strips && done < strips) {
        const int k = __builtin_ctz(l->strips);
        make_lines(l, w, k * CHUNK, CHUNK);
        l->strips &= (uint16_t)(l->strips - 1);
        done++;
    }
    if (was && !l->strips)
        l->changed++;
}
