#include "water.h"

typedef struct { int x, y, z; } Cell;

void water_reset(Water *wt)
{
    wt->n = 0;
    wt->ms = FLOW_STEP_MS;
}

static void push(Water *wt, int x, int y, int z, int reach)
{
    if (wt->n >= FLOW_MAX || (unsigned)y >= WORLD_H)
        return;
    for (int i = 0; i < wt->n; i++)       /* already waiting: keep the longer reach */
        if (wt->q[i].x == x && wt->q[i].y == y && wt->q[i].z == z) {
            if (reach > wt->q[i].reach)
                wt->q[i].reach = (uint8_t)reach;
            return;
        }
    wt->q[wt->n++] = (FlowCell){x, z, (uint8_t)y, (uint8_t)reach};
}

/* The liquid in a cell (water, or the Hollow's glowwater), else 0. */
static uint8_t liquid_at(const World *w, int x, int y, int z)
{
    if (!world_loaded(w, x, z) || (unsigned)y >= WORLD_H)
        return 0;
    const uint8_t b = world_get(w, x, y, z);
    return block_liquid(b) ? b : 0;
}

static int open_cell(const World *w, int x, int y, int z)
{
    return world_loaded(w, x, z) && (unsigned)y < WORLD_H && world_get(w, x, y, z) == B_AIR;
}

/* The liquid above or beside the cell, which runs in (above first); 0 if none. */
static uint8_t liquid_beside(const World *w, int x, int y, int z)
{
    uint8_t b;
    if ((b = liquid_at(w, x, y + 1, z)) || (b = liquid_at(w, x + 1, y, z)) ||
        (b = liquid_at(w, x - 1, y, z)) || (b = liquid_at(w, x, y, z + 1)) ||
        (b = liquid_at(w, x, y, z - 1)))
        return b;
    return 0;
}

void water_opened(Water *wt, const World *w, int x, int y, int z)
{
    const uint8_t b = open_cell(w, x, y, z) ? liquid_beside(w, x, y, z) : 0;
    if (b)
        push(wt, x, y, z, b == B_LAVA ? FLOW_REACH / 2 : FLOW_REACH);
}

static const int8_t SIX[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, 1, 0}};

/* The liquid that has come to (x, y, z) meets the other kind: how many blocks turned to stone. */
static int meets(World *w, int x, int y, int z)
{
    const uint8_t b = world_get(w, x, y, z);
    int n = 0;
    for (int d = 0; d < 6; d++) {
        const int nx = x + SIX[d][0], ny = y + SIX[d][1], nz = z + SIX[d][2];
        const uint8_t o = liquid_at(w, nx, ny, nz);
        if (b == B_LAVA && o && o != B_LAVA) {
            world_edit(w, x, y, z, B_COBBLE);
            return n + 1;
        }
        if (b != B_LAVA && o == B_LAVA)
            world_edit(w, nx, ny, nz, B_OBSIDIAN), n++;
    }
    return n;
}

static int reach_of(uint8_t liquid) { return liquid == B_LAVA ? FLOW_REACH / 2 : FLOW_REACH; }

/* From a cell that holds a liquid into the open ones it runs to. */
static void runs_on(Water *wt, const World *w, int x, int y, int z, int reach)
{
    if (open_cell(w, x, y - 1, z)) {
        push(wt, x, y - 1, z, reach);       /* falls */
    } else if (reach > 0) {                 /* rests on something: spreads */
        for (int d = 0; d < 4; d++)
            if (open_cell(w, x + SIX[d][0], y, z + SIX[d][2]))
                push(wt, x + SIX[d][0], y, z + SIX[d][2], reach - 1);
    }
}

void water_poured(Water *wt, World *w, int x, int y, int z)
{
    const uint8_t b = liquid_at(w, x, y, z);
    if (b && !(meets(w, x, y, z) && world_get(w, x, y, z) != b))
        runs_on(wt, w, x, y, z, reach_of(b));
}

int water_drained(World *w, int x, int y, int z, uint8_t liquid)
{
    /* (only what has run there: the sea and the lakes were made with the land) */
    static Cell cell[256];
    int n = 0, gone = 0;
    cell[n++] = (Cell){x, y, z};
    for (int i = 0; i < n; i++)
        for (int d = 0; d < 5; d++) {
            const int nx = cell[i].x + SIX[d][0], ny = cell[i].y + SIX[d][1], nz = cell[i].z + SIX[d][2];
            if (n == 256 || liquid_at(w, nx, ny, nz) != liquid || !world_edited(w, nx, ny, nz) ||
                nx - x > FLOW_REACH || x - nx > FLOW_REACH || nz - z > FLOW_REACH || z - nz > FLOW_REACH)
                continue;
            world_edit(w, nx, ny, nz, B_AIR);
            cell[n++] = (Cell){nx, ny, nz}, gone++;
        }
    return gone;
}

int water_update(Water *wt, World *w, int dt_ms)
{
    if (!wt->n) {
        wt->ms = FLOW_STEP_MS;
        return 0;
    }
    wt->ms -= dt_ms;
    if (wt->ms > 0)
        return 0;
    wt->ms += FLOW_STEP_MS;
    if (wt->ms <= 0)
        wt->ms = FLOW_STEP_MS;
    /* this step's cells are the ones waiting now; the ones they add wait for the next */
    FlowCell now[FLOW_MAX];
    const int n = wt->n;
    for (int i = 0; i < n; i++)
        now[i] = wt->q[i];
    wt->n = 0;
    int filled = 0;
    wt->beat++;
    for (int i = 0; i < n; i++) {
        const int x = now[i].x, y = now[i].y, z = now[i].z, reach = now[i].reach;
        const uint8_t liquid = liquid_beside(w, x, y, z);
        if (!open_cell(w, x, y, z) || !liquid)
            continue;                     /* built over, or the water was taken away */
        if (liquid == B_LAVA && wt->beat % 4) {
            push(wt, x, y, z, reach);
            continue;
        }
        world_edit(w, x, y, z, liquid);
        filled++;
        if (meets(w, x, y, z) && world_get(w, x, y, z) != liquid)
            continue;
        runs_on(wt, w, x, y, z, reach);
    }
    return filled;
}
