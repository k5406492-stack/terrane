#include "signs.h"
#include "world.h"
#include <stdlib.h>
#include <string.h>

int signs_find(const Signs *s, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    for (int i = 0; i < s->n; i++)
        if (s->all[i].x == x && s->all[i].z == z && s->all[i].y == y && s->all[i].realm == realm)
            return i;
    return -1;
}

int signs_add(Signs *s, int realm, int x, int y, int z)
{
    realm = one_realm(realm, &y);
    if (s->n == s->cap) {
        const int cap = s->cap ? 2 * s->cap : 8;
        Sign *all = realloc(s->all, (size_t)cap * sizeof *all);
        if (!all)
            return -1;
        s->all = all, s->cap = cap;
    }
    Sign *e = &s->all[s->n];
    memset(e, 0, sizeof *e);
    e->x = x, e->z = z, e->y = (uint8_t)y, e->realm = (uint8_t)realm;
    return s->n++;
}

void signs_drop(Signs *s, int i)
{
    if (i >= 0 && i < s->n)
        s->all[i] = s->all[s->n - 1], s->n--;
}

void signs_free(Signs *s)
{
    free(s->all);
    s->all = 0, s->n = s->cap = 0;
}

int sign_blank(const Sign *s)
{
    for (int k = 0; k < SIGN_LINES; k++)
        for (const char *c = s->line[k]; *c; c++)
            if (*c != ' ')
                return 0;
    return 1;
}

int sign_type(Sign *s, int line, int letter)
{
    char *const at = s->line[line];
    const int n = (int)strlen(at);
    if (letter == '\b') {
        if (!n)
            return 0;
        at[n - 1] = 0;
        return 1;
    }
    if (!sign_letter(letter) || n == SIGN_LETTERS)
        return 0;
    at[n] = (char)letter;             /* (what is behind it is all 0) */
    return 1;
}
