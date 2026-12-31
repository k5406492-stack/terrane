/* What is written on the signs (3.0): four lines each, kept by where the sign stands. One without
 * a word on it isn't kept. Platform-free. */
#pragma once
#include <stdint.h>

#define SIGN_LINES 4
#define SIGN_LETTERS 15

typedef struct {
    int32_t x, z;
    uint8_t y, realm;
    char line[SIGN_LINES][SIGN_LETTERS + 1];
} Sign;

typedef struct {
    Sign *all;
    int n, cap;
} Signs;

/* Which one stands there: its number, -1 if none is kept. */
int signs_find(const Signs *s, int realm, int x, int y, int z);
/* Keep one there (blank): its number, -1 if memory ran out. */
int signs_add(Signs *s, int realm, int x, int y, int z);
void signs_drop(Signs *s, int i);         /* the last one takes its number */
void signs_free(Signs *s);
int sign_blank(const Sign *s);
/* A letter typed at the end of a line: 1 if it went on. '\b' takes the last one off. */
int sign_type(Sign *s, int line, int letter);
/* Can it stand on a sign (and be drawn)? */
static inline int sign_letter(int c) { return c >= ' ' && c <= '~'; }
