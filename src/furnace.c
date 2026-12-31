#include "furnace.h"
#include <stdlib.h>
#include <string.h>

int furnaces_find(const Furnaces *f, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    for (int i = 0; i < f->n; i++)
        if (f->all[i].x == x && f->all[i].z == z && f->all[i].y == y && f->all[i].realm == realm)
            return i;
    return -1;
}

int furnaces_add(Furnaces *f, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    if (f->n == f->cap) {
        const int cap = f->cap ? 2 * f->cap : 8;
        Furnace *all = realloc(f->all, (size_t)cap * sizeof *all);
        if (!all)
            return -1;
        f->all = all, f->cap = cap;
    }
    Furnace *o = &f->all[f->n];
    memset(o, 0, sizeof *o);
    o->x = x, o->z = z, o->y = (uint8_t)y, o->realm = (uint8_t)realm;
    return f->n++;
}

void furnaces_drop(Furnaces *f, int i)
{
    if (i >= 0 && i < f->n)
        f->all[i] = f->all[--f->n];
}

void furnaces_free(Furnaces *f)
{
    free(f->all);
    f->all = 0, f->n = f->cap = 0;
}

/* can what is in it become something, with room for that? */
static int ready(const Furnace *o, int smoker)
{
    const int in = o->s[OVEN_IN].count ? o->s[OVEN_IN].item : 0, out = in && (!smoker || item_food(in)) ? item_smelted(in) : 0;
    const Slot *t = &o->s[OVEN_OUT];
    return out && (!t->count || (t->item == out && t->count < item_stack(out)));
}

static void take_one(Slot *s)
{
    if (--s->count == 0)
        memset(s, 0, sizeof *s);
}

/* cooks: how long one thing takes in it. A smoker takes food only, and half as long. */
static void burn(Furnace *o, int dt, int smoker)
{
    const int takes = smoker ? COOK_MS / 2 : COOK_MS;
    while (dt > 0) {
        if (o->burn_ms <= 0) {
            const int ms = o->s[OVEN_FUEL].count ? item_burns(o->s[OVEN_FUEL].item) : 0;
            if (!ms || !ready(o, smoker)) {
                o->burn_ms = 0, o->cook_ms = 0;
                return;
            }
            const int leaves = item_leaves(o->s[OVEN_FUEL].item);
            take_one(&o->s[OVEN_FUEL]);
            if (leaves)                 /* the bucket */
                o->s[OVEN_FUEL].item = (Item)leaves, o->s[OVEN_FUEL].count = 1;
            o->burn_ms = o->burn_of = smoker ? ms / 2 : ms;
        }
        const int cooks = ready(o, smoker);
        int step = dt < o->burn_ms ? dt : o->burn_ms;
        if (cooks)
            step = step < takes - o->cook_ms ? step : takes > o->cook_ms ? takes - o->cook_ms : 0;
        o->burn_ms -= step, dt -= step;
        o->cook_ms = cooks ? o->cook_ms + step : 0;
        if (o->cook_ms >= takes) {
            const int out = item_smelted(o->s[OVEN_IN].item);
            take_one(&o->s[OVEN_IN]);
            o->s[OVEN_OUT].item = (Item)out, o->s[OVEN_OUT].count++;
            o->cook_ms = 0;
        }
    }
}

int furnaces_update(Furnaces *f, World *w, int dt_ms)
{
    int changed = 0;
    for (int i = 0; i < f->n; i++) {
        Furnace *o = &f->all[i];
        if (o->burn_ms > 0 || o->s[OVEN_FUEL].count)
            burn(o, dt_ms, o->smoker);
        int y = o->y, there = y;
        if (o->realm != w->realm && deep_twin(o->realm, o->y, &there) == w->realm)
            y = there;                  /* (it stands in the layers both have) */
        else if (o->realm != w->realm)
            continue;
        if (!world_loaded(w, o->x, o->z))
            continue;
        const Block is = world_get(w, o->x, y, o->z), smoker = shape_smoker(is), be = (Block)(smoker ? S_SMOKER + (o->burn_ms > 0) : o->burn_ms > 0 ? B_FURNACE_LIT : B_FURNACE);
        o->smoker = smoker;
        if (is != be && (smoker || is == B_FURNACE || is == B_FURNACE_LIT))
            world_edit(w, o->x, y, o->z, be), changed++;
    }
    return changed;
}
