/* The title screen: Continue (the world played last), Worlds and Quit Game; the list of up to five worlds,
 * what can be done with one (play, rename, copy, delete), and a new one's name, seed, mode, how hard it is and
 * whether you keep your things when you die. Platform-free: the caller fills in the worlds (worlds.h), turns
 * its keys into TK_* and letters and calls title_key until it gives an answer. */
#pragma once
#include <stdint.h>
#include "draw.h"

enum { TITLE_PLAY = 1, TITLE_NEW, TITLE_QUIT, TITLE_RENAME, TITLE_COPY, TITLE_DELETE };    /* (from RENAME on: worlds_do) */
enum { TK_UP = 1, TK_DOWN, TK_OK, TK_BACK, TK_LEFT, TK_RIGHT };
enum { STAGE_MAIN, STAGE_LIST, STAGE_WORLD, STAGE_NAME, STAGE_NEW, STAGE_DELETE, STAGES };
enum { WORLD_NONE, WORLD_FINE, WORLD_DAMAGED };
#define TITLE_WORLDS 5
#define TITLE_LETTERS 16          /* in a name, and in a seed */

typedef struct {
    uint8_t state, mode, difficulty;        /* WORLD_*; game.h's MODE_*, PEACEFUL .. HARD */
    uint8_t old;                            /* from before it could hold a name */
    char name[TITLE_LETTERS + 1];
    uint32_t day, played;                   /* its first day is 1; the last one played has the highest */
    long bytes;
} TitleWorld;

typedef struct {
    TitleWorld w[TITLE_WORLDS];
    int stage;                /* STAGE_* */
    int sel;                  /* 0 the top item */
    int at;                   /* the world picked; for TITLE_NEW: the free place it gets */
    char name[TITLE_LETTERS + 1], seed[TITLE_LETTERS + 1];      /* being typed */
    int mode, difficulty, drops_all;        /* the new world's */
    const char *say;          /* how the last thing went, until the next key */
    unsigned picture;         /* which picture is behind it (any number) */
    unsigned splash;          /* which yellow line lies across the name (any number) */
} Title;

/* The pictures: places in the game drawn by the game (title_art.c, tools/title_art.sh). */
#define TITLE_PICTURES 3
#define TITLE_SPLASHES 24
extern const uint16_t TITLE_COLOURS[TITLE_PICTURES][256];
extern const uint8_t TITLE_PIXELS[TITLE_PICTURES][SCREEN_W * SCREEN_H];

/* One key (0: none) or one letter ('\b' takes one back; 0: none): returns 0 to keep going, or a TITLE_*. */
int title_key(Title *t, int key, int letter);
/* A field to type in is picked: the keys are letters now, but for up, down, Enter and Esc. */
int title_typing(const Title *t);
/* The worlds were looked at again: what is picked is still there. */
void title_looked(Title *t);
/* The item at a place on the screen, -1 none (for a mouse). */
int title_at(const Title *t, int x, int y);
void title_draw(uint16_t *fb, const Title *t);
/* A line or two (line2 may be 0) on dark earth, while a world is made. */
void title_message(uint16_t *fb, const char *line1, const char *line2);
/* A one-line notice over the middle of whatever is on screen ("SAVING..."). */
void title_notice(uint16_t *fb, const char *line);
