#include "pets.h"
#include "game.h"
#include "horse.h"

int item_dye(int item)
{
    switch (item) {
    case I_WHITE_FLOWER: return 1 + WOOL_WHITE;
    case I_PLANT + PLANT_RED: return 1 + WOOL_RED;
    case I_PLANT + PLANT_YELLOW: return 1 + WOOL_YELLOW;
    case I_BLUE_FLOWER: case I_RAW_COPPER: return 1 + WOOL_BLUE;
    case B_THORN: return 1 + WOOL_GREEN;
    case I_COAL: return 1 + WOOL_BLACK;
    default: return 0;
    }
}

int pets_perched(const Game *g)
{
    for (int i = 0; i < ANIMALS_MAX; i++)
        if (g->animals.a[i].alive && g->animals.a[i].perch)
            return i;
    return -1;
}

int pets_use(Game *g, int i, int item, const char **note)
{
    Animal *const a = &g->animals.a[i];
    if (!animal_pet(a) || a->dying_ms)
        return 0;
    const int dye = a->kind == A_WOLF || a->kind == A_CAT ? item_dye(item) : 0, live = item_life(I_WOLF_COAT);
    if (dye) {
        if (a->collar == dye) {
            *note = "Its collar has that colour";
            return 1;
        }
        a->collar = (uint8_t)dye, game_use_one(g), g->changes++;
        *note = "A new colour for its collar";
        return 1;
    }
    if (a->kind == A_WOLF && item == I_WOLF_COAT) {
        if (a->plate || a->baby_ms) {
            *note = a->plate ? "It wears one" : "It is too young";
            return 1;
        }
        const int worn = g->inv[g->slot].wear;
        a->plate = (uint8_t)(live - (worn < live ? worn : live - 1)), game_use_one(g), g->changes++;
        *note = "It takes the blows for your wolf now";
        return 1;
    }
    if (a->kind == A_WOLF && item == I_SCUTE && a->plate) {
        if (a->plate >= live) {
            *note = "Its armour is whole";
            return 1;
        }
        a->plate = (uint8_t)(a->plate + 8 < live ? a->plate + 8 : live), game_use_one(g), g->changes++;
        *note = "Its armour is mended";
        return 1;
    }
    if (a->kind == A_WOLF && item == I_SHEARS && a->plate) {
        const Slot s = {.item = I_WOLF_COAT, .count = 1, .wear = (uint16_t)(live - a->plate)};
        a->plate = 0, g->changes++;
        if (g->mode == MODE_SURVIVAL)
            drops_thing(&g->drops, &s, a->x, a->y + FIX_ONE / 2, a->z);
        *note = "You take its armour off";
        return 1;
    }
    if (a->kind == A_PARROT && g->player.sneaking && pets_perched(g) < 0) {
        a->perch = 1, a->sits = 0, a->going = 0, g->changes++;
        *note = "It sits on your shoulder. Shift: down again";
        return 1;
    }
    return 0;
}

static void perched(Game *g, Animal *a)
{
    const Player *const p = &g->player;
    const int yaw = g->you.yaw;
    if (!p->sneaking)
        a->perch = 2;
    else if (a->perch == 2)
        a->perch = 0;
    if (p->in_water || p->gliding || g->hurt_ms > 0 || g->knocked_out)
        a->perch = 0;
    a->realm = (uint8_t)g->world.realm, a->yaw = a->want = yaw, a->head = 0, a->flee_ms = 0;
    a->x = p->x + fmul(fcos(yaw), FIX_FRAC(38, 100)), a->z = p->z - fmul(fsin(yaw), FIX_FRAC(38, 100));
    a->y = p->y + (p->sneaking ? FIX_FRAC(118, 100) : FIX_FRAC(138, 100)), a->rise = a->speed = a->gait = 0;
    if (!a->perch)
        a->x = p->x, a->z = p->z, a->y = p->y + FIX_ONE / 2, a->going = 1, a->dodge_ms = 0;
}

void pets_update(Game *g, int dt)
{
    (void)dt;
    Animals *const z = &g->animals;
    z->hush = g->player.sneaking;
    if (z->shed && g->mode == MODE_SURVIVAL)
        drops_item(&g->drops, I_SCUTE, z->shed, z->sx, z->sy + FIX_ONE / 4, z->sz);
    z->shed = 0;
    g->foes.cats = 0;
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *const a = &z->a[i];
        if (!a->alive || a->dying_ms)
            continue;
        if (a->perch)
            perched(g, a);
        if (a->kind == A_CAT && a->realm == g->world.realm && g->foes.cats < CATS_NEAR)
            g->foes.cat[g->foes.cats].x = a->x, g->foes.cat[g->foes.cats].y = a->y, g->foes.cat[g->foes.cats++].z = a->z;
    }
}

void pets_bitten(Game *g, int i, int k)
{
    Animal *const a = &g->animals.a[i];
    const Foe *const f = &g->foes.f[k];
    if (a->kind == A_GUARD || (g->animals.rng = g->animals.rng * 1664525u + 1013904223u) >> 16 & 1)
        return;
    const int armed = a->plate, kind = a->kind;
    game_strike_animal(g, i, foe_bite(f), f->x, f->z);
    if (a->dying_ms)
        game_note(g, kind == A_WOLF ? "Your wolf has fallen" : "Your fox has fallen");
    else if (armed && !a->plate)
        game_note(g, "Your wolf's armour broke");
}
