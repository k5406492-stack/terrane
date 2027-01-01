/* Potions (2.8): what they do to you, the stands they are brewed on, and the bottles you throw.
 *
 * A bottle is an item for each thing that can be in it (I_POTION or I_SPLASH + BREW_*, items.h);
 * whether it lasts longer or is stronger stands in its slot's `enchant`. A stand is a block
 * (S_BREWER + a bit for each bottle in it); what stands in it is kept here, as a furnace's things are
 * (furnace.h), and it goes on wherever you are. Platform-free. */
#pragma once
#include <stdint.h>
#include "items.h"
#include "render.h"

struct Game;

/* ---- what they do ---- */
enum { FX_SWIFT, FX_SLOW, FX_STRENGTH, FX_WEAK, FX_REGEN, FX_POISON, FX_FIRE, FX_NIGHT, FX_GILLS, FX_LEAP, FX_FEATHER, FX_UNSEEN,
       FX_HASTE, FX_TOUGH, FX_BLIGHT,                 /* 3.1: a beacon's two, and what the Blight does to you (no potion brings them) */
       EFFECTS };
#define FX_MOST_MS 480000                          /* none lasts longer */
typedef struct {
    int32_t ms[EFFECTS];                           /* how long yet; 0: not at work */
    uint8_t level[EFFECTS];                        /* 1, 2 */
    int regen_rest, poison_rest, blight_rest;                   /* ms since the last point */
} Effects;
/* its level now, 0: none */
static inline int fx_on(const Effects *e, int fx) { return e->ms[fx] > 0 ? e->level[fx] : 0; }
/* One more at work: a stronger one takes the place of what is there, the same makes it last as long. */
void fx_add(Effects *e, int fx, int level, int32_t ms);
void fx_clear(Effects *e);
extern const char *const FX_NAMES[EFFECTS];
/* What a potion brings: its FX_* (-1: none, or it works at once), its level and how long. */
int brew_effect(int brew, int variant, int *level, int32_t *ms);
/* An effect's sign, 9 x 9, its top left at (x, y). */
void brew_sign(uint16_t *fb, int fx, int x, int y);
/* What it does at once, in points: healing over 0, harming under. */
int brew_at_once(int brew, int variant);
/* A line on what it does ("Quicker, 3:00"). */
void brew_tell(const Slot *s, char *out, int size);
/* The colour of what is in it. */
uint16_t brew_colour(int brew);
int brew_shown(const Effects *e, int n);       /* the colour of an effect you are under, by turns; -1: none */

/* ---- the stands ---- */
enum { BREW_BOTTLES = 3, BREW_IN = BREW_BOTTLES, BREW_FUEL, BREW_SLOTS };
#define BREW_MS 20000
#define BREW_FUEL_FOR 20                           /* brews out of one ember powder */
typedef struct {
    int32_t x, z;
    uint8_t y, realm;
    uint8_t fuel;                                  /* brews left in the powder burning under it */
    Slot s[BREW_SLOTS];
    int32_t ms;                                    /* left of this brew; 0: none */
} Brewer;
typedef struct { Brewer *all; int n, cap; } Brewers;

int brewers_find(const Brewers *b, int realm, int x, int y, int z);
int brewers_add(Brewers *b, int realm, int x, int y, int z);      /* -1: no memory */
void brewers_drop(Brewers *b, int i);                             /* the last takes its number */
void brewers_free(Brewers *b);
/* All of them on by dt; the blocks of those in w show their bottles. Returns how many changed. */
int brewers_update(Brewers *b, World *w, int dt_ms);
/* What item `with` makes of a bottle: 1 and *out, or 0: nothing. */
int brew_makes(const Slot *bottle, int with, Slot *out);
/* Does it ever make anything (so that it goes into the place for that)? */
int brew_goes_in(int item);
int brewer_takes(int slot, int item);           /* may it lie in that slot of a stand? */

/* ---- at work ---- */
typedef struct { fix x, y, z, vx, vy, vz; int ms; uint8_t brew, variant; } Flask;       /* ms left; 0: none */
#define FLASKS 3
typedef struct { Flask f[FLASKS]; } Flasks;

/* Before you move: how the effects change that. */
void brew_player(struct Game *g);
/* The effects, the stands and what is in the air, on by dt. */
void brew_update(struct Game *g, int dt_ms);
/* You have drunk that. */
void brew_drink(struct Game *g, int brew, int variant);
/* The bottle s in the air from (x, y, z) at that speed. */
void brew_lob(struct Game *g, const Slot *s, fix x, fix y, fix z, fix vx, fix vy, fix vz);
/* Enter with a bottle to throw. */
void brew_throw(struct Game *g, const Slot *s);
/* One breaks at (x, y, z). */
void brew_splash(struct Game *g, int brew, int variant, fix x, fix y, fix z);
int brew_sprites(const struct Game *g, RSprite *out);             /* up to FLASKS */
/* The effects at the top right, with the time left. */
void brew_hud(const struct Game *g, uint16_t *fb);
uint32_t brew_hud_key(const struct Game *g);
