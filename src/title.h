/* The title screen: Continue (when there is a saved world), New World and Quit Game; for a new
 * world Survival or Creative, then the question before it replaces a saved one. Platform-free:
 * the caller turns its keys into TK_* and calls title_key until it gives an answer. */
#pragma once
#include <stdint.h>
#include "draw.h"

enum { TITLE_CONTINUE = 1, TITLE_SURVIVAL, TITLE_CREATIVE, TITLE_QUIT };
enum { TK_UP = 1, TK_DOWN, TK_OK, TK_BACK, TK_LEFT, TK_RIGHT };
enum { STAGE_MAIN, STAGE_MODE, STAGE_CONFIRM };

typedef struct {
    int have_save;            /* a saved world was read and is right */
    int damaged;              /* a save is there but couldn't be read: it isn't used */
    long changes;             /* blocks changed in the saved world */
    int saved_mode;           /* its mode (game.h MODE_*), shown under Continue */
    int stage;                /* STAGE_* */
    int sel;                  /* 0 the top item */
    int mode_choice;          /* TITLE_SURVIVAL or TITLE_CREATIVE, while confirming */
    unsigned picture;         /* which picture is behind it (any number) */
    unsigned splash;          /* which yellow line lies across the name (any number) */
} Title;

/* The pictures: places in the game drawn by the game (title_art.c, tools/title_art.sh). */
#define TITLE_PICTURES 3
#define TITLE_SPLASHES 24
extern const uint16_t TITLE_COLOURS[TITLE_PICTURES][256];
extern const uint8_t TITLE_PIXELS[TITLE_PICTURES][SCREEN_W * SCREEN_H];

/* One key: returns 0 to keep going, or TITLE_CONTINUE / _SURVIVAL / _CREATIVE / _QUIT. */
int title_key(Title *t, int key);
void title_draw(uint16_t *fb, const Title *t);
/* A line or two (line2 may be 0) on dark earth, while a world is made. */
void title_message(uint16_t *fb, const char *line1, const char *line2);
/* A one-line notice over the middle of whatever is on screen ("SAVING..."). */
void title_notice(uint16_t *fb, const char *line);
