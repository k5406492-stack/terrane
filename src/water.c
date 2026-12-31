#include "water.h"
#include <string.h>

/* sides first (as SIDE_STEP), then below, above */
static const int8_t SIX[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {0, -1, 0}, {0, 1, 0}};

void water_reset(Water *wt)
{
    memset(wt, 0, sizeof *wt);
    wt->ms = FLOW_STEP_MS;
}

/* ---- the cells waiting ---- */

static void push(Water *wt, int x, int y, int z, int wait)
{
    if ((unsigned)y >= WORLD_H)
        return;
    uint32_t h = (((uint32_t)x * 0x9E3779B1u ^ (uint32_t)z * 0x85EBCA6Bu) + (uint32_t)y * 0xC2B2AE35u) >> 21;
    for (; wt->slot[h]; h = (h + 1) & (2 * FLOW_MAX - 1)) {
        const FlowCell *const c = &wt->q[wt->slot[h] - 1];
        if (c->x == x && c->y == y && c->z == z)
            return;                                /* it waits already */
    }
    if (wt->n >= FLOW_MAX) {
        wt->lost++;
        return;
    }
    const int at = (wt->first + wt->n++) & (FLOW_MAX - 1);
    wt->q[at] = (FlowCell){x, z, (uint8_t)y, (uint8_t)wait};
    wt->slot[h] = (uint16_t)(at + 1);
}

/* the beats a liquid waits before each step */
static int waits(const World *w, int kind) { return kind != LIQUID_LAVA ? 0 : w->realm == REALM_EMBER ? 1 : 5; }
/* how much lower it lies with each block */
static int drops_by(const World *w, int kind) { return kind == LIQUID_LAVA && w->realm != REALM_EMBER ? 2 : 1; }

static void push_liquid(Water *wt, const World *w, int x, int y, int z)
{
    if (!world_loaded(w, x, z) || (unsigned)y >= WORLD_H)
        return;
    const int kind = liquid_kind(world_get(w, x, y, z));
    if (kind)
        push(wt, x, y, z, waits(w, kind));
}

void water_opened(Water *wt, const World *w, int x, int y, int z)
{
    push_liquid(wt, w, x, y, z);
    for (int d = 0; d < 6; d++)
        push_liquid(wt, w, x + SIX[d][0], y + SIX[d][1], z + SIX[d][2]);
}

void water_wake(Water *wt, const World *w)
{
    for (int i = 0; i < w->n_edits; i++) {
        const ChunkEdits *const e = &w->edits[i];
        for (int k = 0; k < e->n; k++)
            /* (sources stand: a lake dug into long ago doesn't start to run now) */
            if (shape_flow(e->block[k]) && wt->n < FLOW_MAX)
                push_liquid(wt, w, e->cx * CHUNK + (e->at[k] >> 10), e->at[k] & 63, e->cz * CHUNK + (e->at[k] >> 6 & 15));
    }
}

void water_shift(Water *wt, int up)
{
    const int n = wt->n;
    wt->n = 0;
    memset(wt->slot, 0, sizeof wt->slot);
    for (int i = 0; i < n; i++) {          /* (never more put back than are taken out: in the same place) */
        const FlowCell c = wt->q[(wt->first + i) & (FLOW_MAX - 1)];
        push(wt, c.x, c.y + up, c.z, c.wait);
    }
}

/* ---- how it runs ---- */

/* What gives way to it: nothing at all, and the small things (not ladders, doors and portals). */
static int washes(Block b)
{
    return b == B_BERRY_BUSH || b == B_WHEAT ||
           (shape_only(b) && !shape_solid(b) && !shape_flow(b) && !shape_ladder(b) && !shape_door(b) && !shape_portal(b) && b != S_GATE && !shape_sign(b));
}
static int enters(Block b) { return b == B_AIR || washes(b); }

/* The block at (x, y, z), or bedrock where there is none to run into. */
static Block at_cell(const World *w, int x, int y, int z)
{
    return y < world_lowest(w) || y >= WORLD_H || !world_loaded(w, x, z) ? B_BEDROCK : world_get(w, x, y, z);
}

/* What should be in a cell that isn't a source: 0 nothing, 1 .. 7 so high, 8 falling, 9 a source. */
static int wanted(const World *w, int kind, int x, int y, int z)
{
    int most = 0, sources = 0;
    for (int d = 0; d < 4; d++) {
        const Block b = at_cell(w, x + SIX[d][0], y, z + SIX[d][2]);
        if (liquid_kind(b) != kind)
            continue;
        const int high = liquid_high(b);
        most = high > most ? high : most, sources += b == liquid_source(kind);
    }
    if (sources >= 2 && kind != LIQUID_LAVA) {
        const Block under = at_cell(w, x, y - 1, z);
        if (under == liquid_source(kind) || (!enters(under) && !block_liquid(under)))
            return 9;
    }
    if (liquid_kind(at_cell(w, x, y + 1, z)) == kind)
        return 8;
    most -= drops_by(w, kind);
    return most > 0 ? most : 0;
}

/* Water and lava side by side turn to stone: how many blocks did. */
static int meets(World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z);
    const int kind = liquid_kind(b);
    int n = 0;
    for (int d = 0; d < 6; d++) {
        const int nx = x + SIX[d][0], ny = y + SIX[d][1], nz = z + SIX[d][2];
        const Block o = at_cell(w, nx, ny, nz);
        const int other = liquid_kind(o);
        if (kind == LIQUID_LAVA && other && other != LIQUID_LAVA) {
            world_edit(w, x, y, z, B_COBBLE);
            return n + 1;
        }
        if (kind && kind != LIQUID_LAVA && other == LIQUID_LAVA)
            world_edit(w, nx, ny, nz, o == B_LAVA ? B_OBSIDIAN : B_COBBLE), n++;
    }
    return n;
}

/* The sides (a bit each) it runs to from a cell: those the nearest drop lies past, or all that are open. */
static int ways(const World *w, int kind, int x, int y, int z)
{
    enum { R = FLOW_SEEKS + 1, W = 2 * R + 1 };
    uint8_t from[W][W] = {{0}}, step[W][W] = {{0}}, edge[2][W * W][2];
    int n = 0, open = 0;
    const int far = kind == LIQUID_LAVA && w->realm != REALM_EMBER ? FLOW_SEEKS / 2 : FLOW_SEEKS;
    from[R][R] = 15, step[R][R] = 1;
    edge[0][n][0] = R, edge[0][n++][1] = R;
    for (int s = 1; s <= far + 1 && n; s++) {
        int m = 0, found = 0;
        const uint8_t (*const was)[2] = (const uint8_t (*)[2])edge[(s - 1) & 1];
        for (int i = 0; i < n; i++)
            for (int d = 0; d < 4; d++) {
                const int i1 = was[i][0] + SIX[d][0], k1 = was[i][1] + SIX[d][2];
                const uint8_t mask = s == 1 ? (uint8_t)(1 << d) : from[was[i][0]][was[i][1]];
                if (step[i1][k1]) {                /* reached before; or just now, from another side too */
                    if (step[i1][k1] == s + 1)
                        from[i1][k1] |= mask;
                    continue;
                }
                const Block b = at_cell(w, x + i1 - R, y, z + k1 - R);
                if (!enters(b) && (liquid_kind(b) != kind || b == liquid_source(kind)))
                    continue;
                step[i1][k1] = (uint8_t)(s + 1), from[i1][k1] = mask;
                edge[s & 1][m][0] = (uint8_t)i1, edge[s & 1][m++][1] = (uint8_t)k1;
                if (s == 1)
                    open |= mask;
            }
        for (int i = 0; i < m; i++) {
            const int i1 = edge[s & 1][i][0], k1 = edge[s & 1][i][1];
            const Block under = at_cell(w, x + i1 - R, y - 1, z + k1 - R);
            if (enters(under) || liquid_kind(under) == kind)
                found |= from[i1][k1];
        }
        if (found)
            return found;
        n = m;
    }
    return open;
}

/* One cell, looked at: what it should hold, and where it runs on to. How many cells changed. */
static int look(Water *wt, World *w, int x, int y, int z, WaterWash wash, void *of)
{
    Block b = world_get(w, x, y, z);
    const int kind = liquid_kind(b);
    int changed = 0;
    if (!kind)
        return 0;
    if (b != liquid_source(kind)) {
        const int want = wanted(w, kind, x, y, z);
        const Block now = want == 0 ? B_AIR : want == 9 ? liquid_source(kind) : liquid_flow(kind, want);
        if (now != b) {
            world_edit(w, x, y, z, now);
            changed++, b = now;
            water_opened(wt, w, x, y, z);
        }
        if (!b)
            return changed;
    }
    const int stone = meets(w, x, y, z);
    if (stone) {
        water_opened(wt, w, x, y, z);
        if (world_get(w, x, y, z) != b)
            return changed + stone;
        changed += stone;
    }
    int to[5][4], n = 0;
    const Block under = at_cell(w, x, y - 1, z);
    if (enters(under))
        to[n][0] = x, to[n][1] = y - 1, to[n][2] = z, to[n++][3] = 8;
    const int high = liquid_high(b) - drops_by(w, kind);
    if (high > 0 && (b == liquid_source(kind) || (!enters(under) && liquid_kind(under) != kind)) &&
        !(n && b == liquid_source(kind))) {        /* (a source over a hole pours down it first) */
        const int go = ways(w, kind, x, y, z);
        for (int d = 0; d < 4; d++)
            if (go >> d & 1 && enters(at_cell(w, x + SIX[d][0], y, z + SIX[d][2])))
                to[n][0] = x + SIX[d][0], to[n][1] = y, to[n][2] = z + SIX[d][2], to[n++][3] = high;
    }
    for (int i = 0; i < n; i++) {
        const int nx = to[i][0], ny = to[i][1], nz = to[i][2];
        const Block was = world_get(w, nx, ny, nz);
        world_edit(w, nx, ny, nz, liquid_flow(kind, to[i][3]));
        changed++;
        if (was && wash)
            wash(of, was, nx, ny, nz, kind == LIQUID_LAVA);
        changed += meets(w, nx, ny, nz);
        water_opened(wt, w, nx, ny, nz);
    }
    return changed;
}

void water_poured(Water *wt, World *w, int x, int y, int z)
{
    meets(w, x, y, z);
    water_opened(wt, w, x, y, z);
}

int water_update(Water *wt, World *w, int dt_ms, WaterWash wash, void *of)
{
    if (!wt->n) {
        wt->ms = FLOW_STEP_MS;
        return 0;
    }
    wt->ms -= dt_ms;
    if (!wt->left) {
        if (wt->ms > 0)
            return 0;
        wt->ms = wt->ms + FLOW_STEP_MS > 0 ? wt->ms + FLOW_STEP_MS : FLOW_STEP_MS;
        wt->left = wt->n;                          /* the ones they add wait for the next beat */
        memset(wt->slot, 0, sizeof wt->slot);
    }
    int changed = 0;
    for (int k = 0; k < FLOW_LOOKS && wt->left; k++) {
        const FlowCell c = wt->q[wt->first];
        wt->first = (wt->first + 1) & (FLOW_MAX - 1), wt->n--, wt->left--;
        int there = world_loaded(w, c.x, c.z);
        for (int d = 0; d < 4 && there; d++)
            there = world_loaded(w, c.x + SIX[d][0], c.z + SIX[d][2]);
        if (c.wait || !there) {                    /* (past the window's edge it waits for you) */
            if (there || wt->n < FLOW_MAX / 2)
                push(wt, c.x, c.y, c.z, c.wait ? c.wait - 1 : 0);
            continue;
        }
        changed += look(wt, w, c.x, c.y, c.z, wash, of);
    }
    return changed;
}

/* ---- what is in it ---- */

int water_at(const World *w, fix x, fix y, fix z)
{
    const int by = FLOOR(y);
    if ((unsigned)by >= WORLD_H)
        return LIQUID_NONE;
    const Block b = world_get(w, FLOOR(x), by, FLOOR(z));
    const int kind = liquid_kind(b);
    if (!kind || !shape_flow(b) || y - FIX(by) < liquid_high(b) * (FIX_ONE / 8) ||
        liquid_kind(world_get(w, FLOOR(x), by + 1, FLOOR(z))) == kind)
        return kind;
    return LIQUID_NONE;
}

int water_drift(const World *w, fix x, fix y, fix z, fix *vx, fix *vz)
{
    const int cx = FLOOR(x), cy = FLOOR(y), cz = FLOOR(z);
    *vx = *vz = 0;
    if (!water_at(w, x, y, z))
        return 0;
    const Block b = world_get(w, cx, cy, cz);
    const int kind = liquid_kind(b), high = liquid_high(b);
    int dx = 0, dz = 0;
    for (int d = 0; d < 4; d++) {
        const Block o = at_cell(w, cx + SIX[d][0], cy, cz + SIX[d][2]);
        int down = 0;
        if (liquid_kind(o) == kind)
            down = high - liquid_high(o);
        else if (enters(o)) {                      /* over an edge */
            const Block under = at_cell(w, cx + SIX[d][0], cy - 1, cz + SIX[d][2]);
            if (liquid_kind(under) == kind)
                down = high + 8 - liquid_high(under);
        }
        dx += SIX[d][0] * down, dz += SIX[d][2] * down;
    }
    if (!dx && !dz)
        return 0;
    const int ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz;
    const int len = ax > az ? 8 * ax + 3 * az : 8 * az + 3 * ax;     /* (within 7%) */
    const fix pace = kind == LIQUID_LAVA ? FLOW_SPEED / 3 : FLOW_SPEED;
    *vx = pace * 8 / len * dx, *vz = pace * 8 / len * dz;
    return 1;
}
