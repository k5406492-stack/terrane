#include "water.h"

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
    if (open_cell(w, x, y, z) && liquid_beside(w, x, y, z))
        push(wt, x, y, z, FLOW_REACH);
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
    for (int i = 0; i < n; i++) {
        const int x = now[i].x, y = now[i].y, z = now[i].z, reach = now[i].reach;
        const uint8_t liquid = liquid_beside(w, x, y, z);
        if (!open_cell(w, x, y, z) || !liquid)
            continue;                     /* built over, or the water was taken away */
        world_edit(w, x, y, z, liquid);
        filled++;
        if (open_cell(w, x, y - 1, z)) {
            push(wt, x, y - 1, z, reach);   /* falls */
        } else if (reach > 0) {             /* rests on something: spreads */
            static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (int d = 0; d < 4; d++)
                if (open_cell(w, x + dir[d][0], y, z + dir[d][1]))
                    push(wt, x + dir[d][0], y, z + dir[d][1], reach - 1);
        }
    }
    return filled;
}
