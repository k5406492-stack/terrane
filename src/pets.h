/* Pets (3.0): what you do with those that are yours besides feeding them and telling them to sit. A wolf or a cat wears
 * a collar in any colour wool can have; a wolf wears armour of scutes, which takes every blow until it is worn out; a
 * parrot sits on your shoulder. Puffcaps and gloomwings keep away from cats, and monsters bite back at a wolf. */
#pragma once
#include "fixed.h"

struct Game;

/* the colour of wool an item dyes: 1 + WOOL_*, 0 none */
int item_dye(int item);
/* Enter at animal i with item: 1 if it was for a pet; what to say in *note. */
int pets_use(struct Game *g, int i, int item, const char **note);
/* Every step, after animals_update and before foes_update. */
void pets_update(struct Game *g, int dt);
/* A monster k that a wolf or fox of yours has bitten, and that lives: it may bite back. */
void pets_bitten(struct Game *g, int i, int k);
/* The parrot on your shoulder, -1 none. */
int pets_perched(const struct Game *g);
