/* The folk's work: what each of them trades and how good at it they are, and the trader who wanders
 * through now and then (3.0).
 *
 * A villager has the work of the place it stands at: a composter makes a farmer, a lectern a librarian,
 * a brewing stand a cleric, a smithing table a smith, a smoker a cook, a mapping table a cartographer, a
 * fletching table a fletcher, a stonecutter a mason. Take that away and one that never traded has no work,
 * until it finds another within a few steps; one that did keeps its trade, but nothing new comes in.
 *
 * Each trade teaches it: from Novice to Master, two more things to trade at each level. What is sold out
 * is back at sunrise and at noon (half days), dearer for a while if much was asked for.
 *
 * Kept (and saved) are those you have dealt with or who changed work: FOLK_KEPT of them.
 * Platform-free. */
#pragma once
#include <stdint.h>
#include "items.h"
#include "shapes.h"

enum { TRADES = 10, FOLK_LEVELS = 5, FOLK_KEPT = 48, TRADER_THINGS = 6, OFFERS_MAX = 64 };
#define JOB_NONE 255                     /* no work */
/* Game.trade beside 1 + the villager's work: the wandering trader, a stonecutter */
enum { TRADE_WANDERER = 20, TRADE_CUTTER };
enum { RUNED_NOT, RUNED_BOOK, RUNED_MEND, RUNED_TOOL };

typedef struct { Item want; uint8_t wants; Item give; uint8_t gives, runed; } Trade;
extern const Trade FOLK_TRADES[8][TRADES];

typedef struct {
    int16_t vx, vz;                      /* its village and house (animals.h) */
    uint8_t plot, job, idle;             /* idle: it has a trade, but no place to work at */
    uint8_t sy;                          /* where it works, if not in its own house (0: there) */
    int32_t sx, sz;
    uint16_t xp;
    uint32_t half;                       /* the half day its things were last brought in */
    uint8_t sold[TRADES], dear[TRADES];  /* how many went, and how much was asked for lately */
} Folk;

typedef struct {
    Folk f[FOLK_KEPT];
    int n;
    int look_ms, turn;
    unsigned trades;                     /* so many made since it was loaded (deeds.c) */
    int wait_ms;                         /* until a trader comes by */
    int stay_ms;                         /* and goes again */
    uint32_t seed;                       /* what the one here has */
    uint8_t sold[TRADER_THINGS];
} FolkBook;

/* one line of a list: this many of want for *give; sold: no more of it */
typedef struct { Item want; uint8_t wants, sold; Slot give; int16_t row; } Offer;

struct Game;
void folk_init(FolkBook *b);
/* its level, 0 .. FOLK_LEVELS - 1, and how far into it */
int folk_level(int xp, int *into, int *of);
const char *folk_title(int level);
const char *folk_work(int job);
/* what work a block gives, -1: none */
int folk_station(Block b);
/* You meet animal i: its list opens (0: it has no work and nothing to trade). */
int folk_open(struct Game *g, int i);
/* The list that is open (Game.trade). */
int folk_offers(const struct Game *g, Offer *out);
void folk_sold(struct Game *g, const Offer *o);
/* A block was taken away; one of them is no more. */
void folk_broken(struct Game *g, Block b, int x, int y, int z);
void folk_gone(struct Game *g, int vx, int vz, int plot);
void folk_update(struct Game *g, int dt_ms);
/* save.c: FOLK_BYTES for each kept that matters, after FOLK_HEAD */
#define FOLK_HEAD 8
#define FOLK_BYTES 44
int folk_worth(const Folk *f);
