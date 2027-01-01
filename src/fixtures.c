#include "fixtures.h"
#include "animals.h"
#include "trove.h"
#include "world.h"
#include <stdlib.h>
#include <string.h>

static int row_of(int x, int y, int z) { return (int)(((uint32_t)x * 7 + (uint32_t)z * 13 + (uint32_t)y * 29) % FIXTURE_ROWS); }

int fixtures_find(const Fixtures *f, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    for (int i = f->row[row_of(x, y, z)] - 1; i >= 0; i = f->all[i].next - 1) {
        const Fixture *const e = &f->all[i];
        if (e->x == x && e->z == z && e->y == y && e->realm == realm)
            return i;
    }
    return -1;
}

static void hang(Fixtures *f, int i)
{
    int16_t *const row = &f->row[row_of(f->all[i].x, f->all[i].y, f->all[i].z)];
    f->all[i].next = *row, *row = (int16_t)(i + 1);
}

int fixtures_add(Fixtures *f, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    if (f->n >= FIXTURES_MOST)
        return -1;
    if (f->n == f->cap) {
        const int cap = f->cap ? 2 * f->cap : 8;
        Fixture *all = realloc(f->all, (size_t)cap * sizeof *all);
        if (!all)
            return -1;
        f->all = all, f->cap = cap;
    }
    Fixture *const e = &f->all[f->n];
    memset(e, 0, sizeof *e);
    e->x = x, e->z = z, e->y = (uint8_t)y, e->realm = (uint8_t)realm;
    hang(f, f->n);
    return f->n++;
}

void fixtures_drop(Fixtures *f, int i)
{
    if (i < 0 || i >= f->n)
        return;
    f->all[i] = f->all[--f->n];
    memset(f->row, 0, sizeof f->row);
    for (int k = 0; k < f->n; k++)
        hang(f, k);
}

void fixtures_free(Fixtures *f)
{
    free(f->all);
    memset(f, 0, sizeof *f);
}

int item_clad(int item)
{
    return item == I_WINGS ? 7 : item == I_GOLD_HELM || item == I_CROWN ? 5 : item >= I_CLAD && item < I_CLAD + 4 ? 6
         : item >= I_ARMOUR && item < I_ARMOUR + 16 ? 1 + (item - I_ARMOUR) / 4 : 0;
}

int fixture_look(const Fixtures *f, int realm, int x, int y, int z, Block b)
{
    if ((shape_banner(b) && (b - S_BANNER) & 4) || (shape_stand(b) && (b - S_STAND) & 2))
        y--;
    const int i = f ? fixtures_find(f, realm, x, y, z) : -1;
    if (i < 0)                               /* as the land came with it */
        return shape_vase(b) ? vase_wild(x, y, z) : shape_banner(b) && realm == REALM_SURFACE ? WOOL_WHITE | RAIDERS_BANNER << 3 : shape_hang(b) ? realm == REALM_END ? I_WINGS : 0 : shape_paint(b) ? (x ^ z) & 1 : 0;
    const Fixture *const e = &f->all[i];
    int look = 0;
    if (shape_hang(b))
        return e->s[0].count ? e->s[0].item | (e->look & 3) << 10 : 0;
    if (shape_vase(b))
        return e->look;
    if (shape_paint(b) || shape_banner(b))
        return e->look & 511;
    if (shape_stand(b)) {
        for (int k = 0; k < 4; k++)
            look |= (e->s[k].count ? item_clad(e->s[k].item) : 0) << 4 * k;
        return look;
    }
    for (int k = 0; k < 4; k++)
        for (int food = 0; food < FIRE_FOODS && e->s[k].count; food++)
            if (FIRE_FOOD[food] == e->s[k].item)
                look |= (food + 1) << 6 * k;
    return look;
}
