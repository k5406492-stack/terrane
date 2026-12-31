#include "worlds.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "save.h"

_Static_assert(WORLDS == TITLE_WORLDS, "a place in the list for every file");

/* its name, or "World 3" for one from before they had any */
static void name_of(char *to, const char *name, int n)
{
    if (*name)
        memcpy(to, name, WORLD_NAME + 1);
    else
        strcpy(to, "World 1"), to[6] = (char)('1' + n);
}

void worlds_look(Title *t, const char *self)
{
    memset(t->w, 0, sizeof t->w);
    for (int n = 0; n < WORLDS; n++) {
        SavePaths p;
        uint8_t *buf;
        long len;
        int which;
        TitleWorld *const w = &t->w[n];
        if (savefile_world(&p, self, n))
            return;
        const int found = savefile_find(&p, &buf, &len, &which);
        SaveInfo s;
        if (found == 0 && save_check(buf, len, &s) == 0) {
            w->state = WORLD_FINE, w->mode = (uint8_t)s.mode, w->difficulty = (uint8_t)s.difficulty;
            w->day = s.days + 1, w->played = s.played, w->bytes = len, w->old = s.version < 13;
            name_of(w->name, s.name, n);
        } else if (found == -2) {
            w->state = WORLD_DAMAGED;
            name_of(w->name, "", n);
        }
        free(buf);
    }
}

uint32_t worlds_next(const Title *t)
{
    uint32_t most = 0;
    for (int n = 0; n < WORLDS; n++)
        most = t->w[n].state == WORLD_FINE && t->w[n].played > most ? t->w[n].played : most;
    return most + 1;
}

/* the world `from` with that name into the files of world `to`: 0, or why not */
static const char *put_named(const char *self, int from, int to, const char *name)
{
    SavePaths a, b;
    uint8_t *buf, *out = 0;
    long len;
    int which;
    if (savefile_world(&a, self, from) || savefile_world(&b, self, to) || savefile_find(&a, &buf, &len, &which))
        return "It couldn't be read.";
    long n = save_named(buf, len, name, &out);
    if (!n && from == to) {
        free(buf);
        return "Play it once first: it is from an old version.";
    }
    const int bad = n < 0 ? -4 : savefile_write(&b, n ? out : buf, n ? n : len);
    if (bad && from != to)
        remove(b.fresh);                /* (half a copy is none) */
    free(out), free(buf);
    return !bad ? 0 : bad == -4 ? "Not enough memory." : "It couldn't be written.";
}

void worlds_do(Title *t, const char *self, int what)
{
    const char *bad = 0;
    if (what == TITLE_RENAME) {
        bad = put_named(self, t->at, t->at, t->name);
        t->say = bad ? bad : "Renamed.";
    } else if (what == TITLE_COPY) {
        char name[WORLD_NAME + 1];
        int to = 0;
        while (to < WORLDS && t->w[to].state != WORLD_NONE)
            to++;
        memset(name, 0, sizeof name);
        strcpy(name, "Copy of "), strncat(name, t->w[t->at].name, WORLD_NAME - 8);
        bad = to < WORLDS ? put_named(self, t->at, to, name) : "There are five already.";
        t->say = bad ? bad : "Copied.";
    } else if (what == TITLE_DELETE) {
        SavePaths p;
        bad = savefile_world(&p, self, t->at) || savefile_delete(&p) < 0 ? "It couldn't be moved. Nothing has changed." : 0;
        t->say = bad ? bad : "Deleted. One copy is kept as terrane_world_old.";
    }
    worlds_look(t, self);
    title_looked(t);
}

uint32_t worlds_seed(const char *typed, uint32_t any)
{
    while (*typed == ' ')
        typed++;
    if (!*typed)
        return any;
    const char *p = typed + (*typed == '-');
    uint64_t v = 0;
    uint32_t h = 2166136261u;
    int digits = *p != 0;
    for (; *p && *p != ' '; p++) {
        digits &= *p >= '0' && *p <= '9' && v < 1u << 30;
        v = v * 10 + (uint64_t)(*p - '0');
    }
    if (digits && v <= 0xFFFFFFFFu)
        return *typed == '-' ? 0u - (uint32_t)v : (uint32_t)v;
    for (p = typed; *p; p++)
        h = (h ^ (uint8_t)*p) * 16777619u;
    return h;
}

int worlds_start(Game *g, const Title *t, int choice, const uint8_t *buf, long len, uint32_t any)
{
    const int bad = choice == TITLE_PLAY ? game_load(g, buf, len) : game_init(g, worlds_seed(t->seed, any), t->mode);
    if (bad)
        return bad;
    if (choice != TITLE_PLAY)
        g->difficulty = t->difficulty, g->drops_all = t->drops_all;
    memcpy(g->name, choice == TITLE_PLAY ? t->w[t->at].name : t->name, sizeof g->name);
    g->played = worlds_next(t);
    return 0;
}
