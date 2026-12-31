#include "chipcode_nspire.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "draw.h"
#include "onchip_nspire.h"
#include "render.h"
#include "screen_nspire.h"

#define PICTURE_BYTES (SCREEN_W * SCREEN_H * 2u)
#define MANY 16                         /* pieces for the code; the picture again under FEW */
#define FEW 10
#define WHILE 30                        /* pictures */

static uint8_t *room;
static int code_there, turn_for, changes;
static char info[96] = "";
const char *chip_lay_info(void) { return info; }

#if defined __arm__ && defined _TINSPIRE
/* (weak: a render.c built without the step has none) */
extern uint8_t chip_code_start[] __attribute__((weak)), chip_code_end[] __attribute__((weak));
extern uint32_t *const chip_code_fixes[] __attribute__((weak));
static uint32_t moved;                  /* how far from where it was loaded it runs now */

static unsigned code_size(void) { return ((unsigned)(chip_code_end - chip_code_start) + 31u) & ~31u; }

/* The code runs from a copy at `to` from now on; 0: from where it was loaded. */
static void code_in(void *to)
{
    if (!code_size())
        return;
    const uint32_t by = to ? (uint32_t)(uintptr_t)to - (uint32_t)(uintptr_t)chip_code_start : 0;
    for (int i = 0; chip_code_fixes[i]; i++)
        *chip_code_fixes[i] += by - moved;
    moved = by;
    if (to)
        memcpy(to, chip_code_start, (size_t)(chip_code_end - chip_code_start));
    /* all of it written, and nothing of what was there before left in the code cache */
    __asm__ volatile("1: mrc p15, 0, APSR_nzcv, c7, c10, 3\n"
                     "   bne 1b\n"
                     "   mcr p15, 0, %0, c7, c10, 4\n"
                     "   mcr p15, 0, %0, c7, c5, 0\n"
                     "   nop\n nop\n" :: "r"(0) : "cc", "memory");
}
#else
static unsigned code_size(void) { return 0; }
static void code_in(void *to) { (void)to; }
#endif

static void lay(int code)
{
    render_hot(0);
    if (code) {
        screen_draw_in(0);
        code_in(room);
        render_hot_in(room + code_size());
    } else {
        code_in(0);
        screen_draw_in((uint16_t *)(void *)room);
        render_hot_in(room + PICTURE_BYTES);
    }
    code_there = code, turn_for = 0;
}

void chip_lay(void *chip)
{
    room = chip;
    if (!room || PICTURE_BYTES + render_hot_size() + CACHE_WAY > ONCHIP_BYTES) {
        room = 0;
        code_in(0), screen_draw_in(0), render_hot(0);
        code_there = 0;
        return;
    }
    const int fits = code_size() && code_size() + render_hot_size() + CACHE_WAY <= ONCHIP_BYTES;
    changes = fits;
    lay(0);
    snprintf(info, sizeof info, "on the chip: %u KB of tables and stack, %s", render_hot_size() / 1024u,
             fits ? "and the drawing code or the picture" : "and the picture");
}

int chip_lay_for(int pieces)
{
    if (!room || !changes || (code_there ? pieces >= FEW : pieces < MANY))
        return turn_for = 0;
    if (++turn_for < WHILE)
        return 0;
    lay(!code_there);
    return 1;
}
