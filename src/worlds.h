/* The list of worlds behind the title screen (3.0): looking at the files, and renaming, copying and
 * deleting them. Each file is written as a save is: whole, read back, then swapped. Platform-free. */
#pragma once
#include "savefile.h"
#include "title.h"

/* Look at all of them next to program path self (0: there is no folder), into t. */
void worlds_look(Title *t, const char *self);
/* What title_key asked for on the world t->at (TITLE_RENAME, _COPY, _DELETE): done, looked at again, and
 * t->say tells how it went. */
void worlds_do(Title *t, const char *self, int what);
/* The number a world played now gets: higher than any. */
uint32_t worlds_next(const Title *t);
/* The seed typed: a number as it is, words as one of their own, nothing: any (the caller's). */
uint32_t worlds_seed(const char *typed, uint32_t any);

struct Game;
/* The world chosen, made ready in g: for TITLE_PLAY from what was read (savefile_find), for TITLE_NEW as the
 * title says. As game_load and game_init answer: 0, -1, -2. */
int worlds_start(struct Game *g, const Title *t, int choice, const uint8_t *buf, long len, uint32_t any);
