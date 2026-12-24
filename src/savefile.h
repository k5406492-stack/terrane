/* The save file on disk (calculator or PC, plain C files). Three names in the game's
 * folder (savefile_paths):
 *   terrane_world.tns       the saved world
 *   terrane_world_new.tns   a save being written: it replaces the saved world only after it
 *                          has been read back and found the same, so a save cut short (a
 *                          flat battery, a crash) never spoils the one before it
 *   terrane_world_old.tns   the world you had before choosing New world, kept in case
 * The game was called Strata until 2026-12-21: with none of its own there, it goes on from
 * strata_world.tns. That file is only read, and moved if you then choose New world.
 * Beside them may be a texture pack, terrane_textures.tns (textures.h): only read. */
#pragma once
#include <stdint.h>

typedef struct {
    char save[256], fresh[256], old[256], strata[256], textures[256];
} SavePaths;

/* The paths next to program path self (argv[0]); 0, or -1 if self has no folder. */
int savefile_paths(SavePaths *p, const char *self);

/* Read the texture pack there, if any, and put it to use: how many pictures; 0 none there, -1 it
 * isn't whole (then the game's own stay). */
int savefile_textures(const SavePaths *p);

/* Read a whole file into a new buffer (free it): its length, -1 if there is no such
 * file, -2 if it couldn't be read (or is over 8 MB). */
long savefile_read(const char *path, uint8_t **buf);

/* Write len bytes as the saved world: 0, or -1 the new file couldn't be written, -2 it
 * read back different, -3 it couldn't replace the old save (it is kept as the new file). */
int savefile_write(const SavePaths *p, const uint8_t *buf, long len);

/* Keep the saved world (or else Strata's) as the old one (replacing any old one): 0 done,
 * 1 no save to keep, -1 it couldn't be moved. */
int savefile_keep_old(const SavePaths *p);

/* The save to continue from: the saved world, or else a new file that was written whole
 * but couldn't replace it, or else, with neither there, Strata's. 0 found (*buf, *len; *which
 * 0 the saved world, 1 the new file, 2 Strata's),
 * -1 no save, -2 a save is there but damaged or unreadable (it is not used). */
int savefile_find(const SavePaths *p, uint8_t **buf, long *len, int *which);
