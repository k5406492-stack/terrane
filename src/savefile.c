#include "savefile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "save.h"
#include "textures.h"

#define READ_MAX (8L << 20)

int savefile_paths(SavePaths *p, const char *self) { return savefile_world(p, self, 0); }

int savefile_world(SavePaths *p, const char *self, int n)
{
    const char *slash = self ? strrchr(self, '/') : 0;
    if (!slash)
        slash = self ? strrchr(self, '\\') : 0;
    const size_t dir = slash ? (size_t)(slash - self) + 1 : 0;
    if (!slash || dir + 32 > sizeof p->save)
        return -1;
    static const char *const names[5] = {"terrane_world.tns", "terrane_world_new.tns",
                                         "terrane_world_old.tns", "strata_world.tns", "terrane_textures.tns"};
    char *const out[5] = {p->save, p->fresh, p->old, p->strata, p->textures};
    for (int i = 0; i < 5; i++) {
        memcpy(out[i], self, dir);
        strcpy(out[i] + dir, names[i]);
    }
    if (n > 0) {                        /* terrane_world2.tns, terrane_world2_new.tns; no other name's */
        const size_t at = dir + sizeof "terrane_world" - 1;
        for (int i = 0; i < 2; i++) {
            memmove(out[i] + at + 1, out[i] + at, strlen(out[i] + at) + 1);
            out[i][at] = (char)('1' + n);
        }
        p->strata[0] = 0;
    }
    return 0;
}

int savefile_textures(const SavePaths *p)
{
    uint8_t *buf;
    const long len = savefile_read(p->textures, &buf);
    const int n = len == -1 ? 0 : len < 0 ? -1 : textures_load(buf, len);
    free(buf);
    return n;
}

long savefile_read(const char *path, uint8_t **buf)
{
    *buf = 0;
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    long len = 0, cap = 0;
    uint8_t *b = 0;
    for (;;) {
        if (len == cap) {
            long ncap = cap ? cap * 2 : 64L << 10;
            uint8_t *nb = ncap <= READ_MAX ? realloc(b, (size_t)ncap) : 0;
            if (!nb) {
                free(b);
                fclose(f);
                return -2;
            }
            b = nb, cap = ncap;
        }
        size_t got = fread(b + len, 1, (size_t)(cap - len), f);
        len += (long)got;
        if (got == 0)
            break;
    }
    const int bad = ferror(f);
    fclose(f);
    if (bad) {
        free(b);
        return -2;
    }
    *buf = b;
    return len;
}

int savefile_write(const SavePaths *p, const uint8_t *buf, long len)
{
    remove(p->fresh);
    FILE *f = fopen(p->fresh, "wb");
    if (!f)
        return -1;
    int ok = (long)fwrite(buf, 1, (size_t)len, f) == len;
    ok = fclose(f) == 0 && ok;
    if (!ok)
        return -1;
    uint8_t *back;
    long n = savefile_read(p->fresh, &back);
    const int same = n == len && memcmp(back, buf, (size_t)len) == 0;
    free(back);
    if (!same)
        return -2;
    remove(p->save);
    return rename(p->fresh, p->save) == 0 ? 0 : -3;
}

int savefile_keep_old(const SavePaths *p)
{
    const char *from = p->save;
    FILE *f = fopen(from, "rb");
    if (!f)
        f = fopen(from = p->strata, "rb");
    if (!f)
        return 1;
    fclose(f);
    remove(p->old);
    return rename(from, p->old) == 0 ? 0 : -1;
}

int savefile_delete(const SavePaths *p)
{
    int kept = savefile_keep_old(p);
    if (kept == 1) {                    /* only one that never got to its place */
        FILE *const f = fopen(p->fresh, "rb");
        if (!f)
            return 1;
        fclose(f);
        remove(p->old);
        return rename(p->fresh, p->old) == 0 ? 0 : -1;
    }
    if (kept == 0)
        remove(p->fresh);
    return kept;
}

int savefile_find(const SavePaths *p, uint8_t **buf, long *len, int *which)
{
    const char *const paths[3] = {p->save, p->fresh, p->strata};
    int seen = 0;
    for (int i = 0; i < (seen ? 2 : 3); i++) {
        uint8_t *b;
        long n = savefile_read(paths[i], &b);
        if (n == -1)
            continue;
        seen = 1;
        SaveInfo info;
        if (n >= 0 && save_check(b, n, &info) == 0) {
            *buf = b, *len = n, *which = i;
            return 0;
        }
        free(b);
    }
    *buf = 0, *len = 0;
    return seen ? -2 : -1;
}
