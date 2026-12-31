#include "caves.h"
#include "worldgen.h"
#include "chests.h"
#include <stdlib.h>
#include <string.h>


#define SIDE (2 * CAVES_R + 1)
#define COLUMNS_A_STEP 32
#define FIRST_OUT_MS 1500        /* a cage found: the first comes this soon */
#define CRY_EVERY_MS 7000
#define CALM_MS 120000           /* quiet so long: one cry is forgotten */

void caves_reset(Caves *c) { memset(c, 0, sizeof *c); }

int caves_kind(const World *w, int x, int y, int z)
{
    static const uint8_t KIND[] = {F_ZOMBIE, F_ZOMBIE, F_SKELETON, F_SPIDER};
    const int wy = w->realm == REALM_DEEPS ? y - DEEP_UP : y;
    if (w->realm == REALM_EMBER)
        return F_CINDER;
    if (worldgen_under_place(w->seed, x, wy, z) == LOOT_MINE)
        return F_CAVE_SPIDER;
    return KIND[((uint32_t)x * 73856093u ^ (uint32_t)wy * 19349663u ^ (uint32_t)z * 83492791u) >> 7 & 3];
}

static int kept_ms(const Lair *old, int n, int x, int y, int z, int first)
{
    for (int i = 0; i < n; i++)
        if (old[i].x == x && old[i].y == y && old[i].z == z)
            return old[i].ms;
    return first;
}

static void look_round(Caves *c, const World *w, const Prey *you)
{
    if (!c->at)
        c->cx = FLOOR(you->x), c->cy = FLOOR(you->y), c->cz = FLOOR(you->z), c->new_cages = c->new_horns = c->new_sensors = 0;
    for (int k = 0; k < COLUMNS_A_STEP && c->at < SIDE * SIDE; k++, c->at++) {
        const int x = c->cx - CAVES_R + c->at % SIDE, z = c->cz - CAVES_R + c->at / SIDE;
        if (!world_loaded(w, x, z))
            continue;
        for (int y = c->cy - CAVES_UP < 1 ? 1 : c->cy - CAVES_UP; y <= c->cy + CAVES_UP && y < WORLD_H; y++) {
            const Block b = world_get(w, x, y, z);
            if (b == B_CAGE && c->new_cages < CAGES_MAX)
                c->found[c->new_cages++] = (Lair){x, y, z, kept_ms(c->cage, c->cages, x, y, z, FIRST_OUT_MS)};
            else if (b == B_MURK_HORN && c->new_horns < HORNS_MAX)
                c->found_horn[c->new_horns++] = (Lair){x, y, z, 0};
            else if (shape_sensor(b) && c->new_sensors < SENSORS_MAX)
                c->found_sensor[c->new_sensors].x = x, c->found_sensor[c->new_sensors].y = y, c->found_sensor[c->new_sensors++].z = z;
        }
    }
    if (c->at < SIDE * SIDE)
        return;
    for (int i = 0; i < c->new_cages; i++)                  /* (their clocks went on meanwhile) */
        c->found[i].ms = kept_ms(c->cage, c->cages, c->found[i].x, c->found[i].y, c->found[i].z, c->found[i].ms);
    memcpy(c->cage, c->found, sizeof c->cage), memcpy(c->horn, c->found_horn, sizeof c->horn), memcpy(c->sensor, c->found_sensor, sizeof c->sensor);
    c->sensors = c->new_sensors;
    c->cages = c->new_cages, c->horns = c->new_horns, c->at = 0;
}

static fix gap(fix a, int b) { const fix d = a - FIX(b) - FIX_ONE / 2; return d < 0 ? -d : d; }

/* does the horn hear you: by itself, or through a sensor that does? */
static int hears(const Caves *c, const Lair *l, const Prey *you)
{
    if (gap(you->x, l->x) <= FIX(HORN_HEARS) && gap(you->y, l->y) <= FIX(HORN_HEARS) && gap(you->z, l->z) <= FIX(HORN_HEARS))
        return 1;
    for (int i = 0; i < c->sensors; i++)
        if (c->felt >> i & 1 && abs(c->sensor[i].x - l->x) <= HORN_HEARS && abs(c->sensor[i].y - l->y) <= HORN_HEARS && abs(c->sensor[i].z - l->z) <= HORN_HEARS)
            return 1;
    return 0;
}

int caves_update(Caves *c, const World *w, Foes *z, const Prey *you, Chips *chips, int noisy, int dt)
{
    c->felt = 0;
    if (!you->prey || (w->realm != REALM_SURFACE && w->realm != REALM_DEEPS && w->realm != REALM_EMBER))
        return CAVES_QUIET;
    look_round(c, w, you);
    c->cry_ms = c->cry_ms > dt ? c->cry_ms - dt : 0;
    c->calm_ms += dt;
    if (c->calm_ms > CALM_MS)
        c->calm_ms = 0, c->cries -= c->cries > 0;
    for (int i = 0; i < c->cages; i++) {
        Lair *const l = &c->cage[i];
        if (world_get(w, l->x, l->y, l->z) != B_CAGE)
            continue;
        const int was = l->ms;
        l->ms -= dt;
        if (was / 400 != l->ms / 400)                       /* it smoulders */
            chips_puff(chips, FIX(l->x) + FIX_ONE / 2, FIX(l->y) + FIX_ONE, FIX(l->z) + FIX_ONE / 2, FIX_ONE / 2, 255, 150, 50, 1);
        if (l->ms > 0)
            continue;
        l->ms = 5000 + (int)((uint32_t)(l->x * 31 + c->calm_ms) % 5000u);
        if (world_lit_near(w, l->x, l->y, l->z, 4))         /* torches round it: nothing comes */
            continue;
        const int kind = caves_kind(w, l->x, l->y, l->z);
        if (foes_near(z, w, kind, l->x, l->y, l->z, 3, chips) >= 0 && (l->x + c->calm_ms / 1000) & 1)
            foes_near(z, w, kind, l->x, l->y, l->z, 3, chips);
    }
    for (int i = 0; i < c->sensors && noisy; i++)
        if (gap(you->x, c->sensor[i].x) <= FIX(SENSOR_HEARS) && gap(you->y, c->sensor[i].y) <= FIX(SENSOR_HEARS) && gap(you->z, c->sensor[i].z) <= FIX(SENSOR_HEARS) &&
            shape_sensor(world_get(w, c->sensor[i].x, c->sensor[i].y, c->sensor[i].z)))
            c->felt |= (uint16_t)(1u << i);
    if (!noisy || c->cry_ms)
        return CAVES_QUIET;
    for (int i = 0; i < c->horns; i++) {
        const Lair *const l = &c->horn[i];
        if (!hears(c, l, you) || world_get(w, l->x, l->y, l->z) != B_MURK_HORN)
            continue;
        c->cry_ms = CRY_EVERY_MS, c->calm_ms = 0;
        chips_puff(chips, FIX(l->x) + FIX_ONE / 2, FIX(l->y) + FIX(5) / 4, FIX(l->z) + FIX_ONE / 2, FIX_ONE / 2, 80, 220, 220, 10);
        if (++c->cries < HORN_CRIES)
            return CAVES_CRY;
        const int k = foes_near(z, w, F_STONEGRIM, FLOOR(you->x), FLOOR(you->y), FLOOR(you->z), 9, chips);
        if (k < 0) {                                        /* (no room for it: the next one) */
            c->cries = HORN_CRIES - 1;
            return CAVES_CRY;
        }
        foes_wake(z, k);
        c->cries = 0;
        return CAVES_WOKEN;
    }
    return CAVES_QUIET;
}
