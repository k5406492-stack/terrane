/* Showing pictures whole, at the screen's own refresh (screen_nspire.h). The CX II screen
 * is run by an ARM PL111 controller at 0xC0000000: it reads the picture from the address in
 * 0xC0000010 (upper panel base) and takes a new address up at the start of each refresh,
 * setting bit 2 of its raw interrupt status (0xC0000020, "base address updated") when it
 * does; writing bit 2 to 0xC0000028 clears that.
 *
 * It reads 320 lines of 240 pixels, a picture on its side: pixel (x, y) is pixel 239 - y of
 * line x. The screen's own memory at 0xA8000000 turns what is written to it, which is why
 * lcd_blit can copy an upright picture there; memory of ours doesn't, so a picture is turned
 * first (turn.h). (2026-12-21 gave the controller upright pictures, and there was nothing to be seen
 * usable. The layout is written up in the PocketSNES port's FINDINGS.md, github.com/gameblabla/
 * pocketsnes-nspire, seen there on a CX II with the very register values screen_start asks
 * for, LINES_LONG among them. Reading the screen's memory back can't confirm it: the turning
 * goes by how the memory is read, and a cache line's worth comes back in yet another order.)
 * Nothing else is changed: not the timing, not the mode, not the panel, not the interrupts the
 * OS has switched on.
 */
#include "screen_nspire.h"
#include <stdio.h>
#include <string.h>
#include <libndls.h>
#include "draw.h"
#include "turn.h"
#include "clock_nspire.h"

#define PICTURE (SCREEN_W * SCREEN_H)
#define BYTES (PICTURE * 2)

static uint16_t own[PICTURE] __attribute__((aligned(32)));
static uint16_t *mem = own;             /* drawn in, upright */
static int flipping;
static unsigned skipped;
static char info[240] = "screen: not started";

#if defined __arm__ && defined _TINSPIRE
#define LCD(off) (*(volatile uint32_t *)(0xC0000000u + (off)))
#define UPBASE LCD(0x10)
#define IMSC LCD(0x1C)
#define RIS LCD(0x20)
#define ICR LCD(0x28)
#define TAKEN 4u                /* RIS bit: the new base address was taken up */
/* the two timings from top to bottom (0xC0000004) the CX II has been seen with, both of 320
 * lines: what differs is the lines' worth of time between two pictures */
#define LINES_LONG 0x03780D3Fu  /* 4 + 120 + 3 more: a refresh every 23.0 ms */
#define LINES_SHORT 0x0720013Fu /* 1 + 32 + 7 more: every 18.5 ms */
static uint8_t turned_room[3 * BYTES + 32];     /* (Ndless loads a program on an 8-byte boundary) */
static uint16_t *turned[3];     /* on 32-byte ones */
/* shown: on the screen now (-1: the screen's own memory); waiting: given to the screen,
 * perhaps not taken up yet (-1: none); next: where the next picture is turned to */
static int shown = -1, waiting = -1, next = 0;
static uint32_t pa[3], os_base;

/* the physical address of va, through the MMU's first-level table; 0 if it isn't mapped
 * by a 1 MB section (where the table's next level would have to be read by its physical
 * address, which may not be mapped) */
static uint32_t physical(const void *va, uint32_t *desc_out)
{
    uint32_t ttb;
    __asm__ volatile("mrc p15, 0, %0, c2, c0, 0" : "=r"(ttb));
    const uint32_t v = (uint32_t)(uintptr_t)va;
    const uint32_t desc = ((const volatile uint32_t *)(ttb & ~0x3FFFu))[v >> 20];
    if (desc_out)
        *desc_out = desc;
    return (desc & 3) == 2 ? (desc & 0xFFF00000u) | (v & 0xFFFFFu) : 0;
}

/* write every dirty data-cache line to memory (ARM926 test and clean), then drain the
 * write buffer, so the controller reads what was drawn */
static void clean_cache(void)
{
    __asm__ volatile("1: mrc p15, 0, APSR_nzcv, c7, c10, 3\n"
                     "   bne 1b\n"
                     "   mcr p15, 0, %0, c7, c10, 4\n" :: "r"(0) : "cc", "memory");
}

/* give the screen a new address and wait (at most 100 ms, and a bounded number of looks
 * even if the clock stood still) until it takes it up: the time taken in us, or 0 if it
 * never did */
static uint32_t give_and_wait(uint32_t addr)
{
    ICR = TAKEN;
    UPBASE = addr;
    const uint32_t t0 = clock_us();
    for (uint32_t n = 0; !(RIS & TAKEN); n++)
        if (clock_us() - t0 > 100000u || n > 4000000u)
            return 0;
    return clock_us() - t0 + 1;
}

int screen_start(void)
{
    uint32_t desc = 0, refresh = 0;
    const char *why = 0;
#ifdef NO_SCREEN_FLIP
    why = "asked for (NO_SCREEN_FLIP)";
#endif
    if (!why && lcd_type() != SCR_320x240_565)
        why = "not a 320 x 240 screen";
    /* 240 clocks a line, 320 lines, 16 bits a pixel (5:6:5), and all else as on the CX II the
     * layout was seen on, but for the pause between two pictures, which is sometimes the
     * shorter one (seen 2026-12-23 and, after a reset, 2026-12-27; what sets it isn't known) */
    const uint32_t lines = LCD(0x04);
    if (!why && (LCD(0x00) != 0x1425094Cu || (lines != LINES_LONG && lines != LINES_SHORT) ||
                 LCD(0x08) != 0x00EF3802u || LCD(0x18) != 0x0000392Du))
        why = "the screen isn't set up as expected";
    for (int i = 0; i < 3 && !why; i++) {
        turned[i] = (uint16_t *)(void *)((((uintptr_t)turned_room + 31) & ~(uintptr_t)31) + (size_t)i * BYTES);
        pa[i] = physical(turned[i], i ? 0 : &desc);
        const uint32_t end = physical((const uint8_t *)turned[i] + BYTES - 1, 0);
        if (!pa[i] || end != pa[i] + BYTES - 1)
            why = "our memory isn't mapped in one piece";
    }
    os_base = UPBASE;
    if (!why && (os_base & 0xFF000000u) != 0xA8000000u)
        why = "the screen's memory isn't where it should be";
    const uint32_t imsc = IMSC;
    if (!why && imsc & TAKEN)
        why = "the OS listens for the screen taking up addresses";
    /* does the controller say when it takes an address up? (its own address again) */
    if (!why && (!give_and_wait(os_base) || !(refresh = give_and_wait(os_base))))
        why = "the screen doesn't say when it takes an address up";
    if (why) {
        snprintf(info, sizeof info, "screen: copied with lcd_blit (%s; interrupts on %08x)",
                 why, (unsigned)imsc);
        return flipping = 0;
    }
    memset(turned[0], 0, BYTES);        /* (black until the first picture) */
    clean_cache();
    ICR = TAKEN;
    UPBASE = pa[0];
    shown = -1, waiting = 0, next = 1, flipping = 1;
    snprintf(info, sizeof info, "screen: whole pictures from 3 turned buffers at %08x "
             "(cached %u, buffered %u); a refresh every %u us", (unsigned)pa[0], (unsigned)((desc >> 3) & 1),
             (unsigned)((desc >> 2) & 1), (unsigned)refresh);
    return 1;
}

void screen_show(void)
{
    if (!flipping) {
        lcd_blit(mem, SCR_320x240_565);
        return;
    }
    turn_picture(mem, turned[next]);
    clean_cache();
    /* Was the last one taken up? Then it is what's shown now; if not, it never will be.
     * (A refresh starting between the read and the clear would be missed: then the next
     * picture is drawn in the one being shown, for that one refresh. A few cycles in
     * 20 ms.) */
    const int taken = (RIS & TAKEN) != 0;
    ICR = TAKEN;
    UPBASE = pa[next];
    if (taken)
        shown = waiting;
    else
        skipped++;
    waiting = next;
    for (int i = 0; i < 3; i++)
        if (i != waiting && i != shown) {   /* neither on the screen nor about to be */
            next = i;
            break;
        }
}

void *screen_idle(void)
{
    uint32_t desc;
    return flipping && os_base == 0xA8000000u && physical((const void *)0xA8000000u, &desc) == 0xA8000000u &&
           (desc & 0xC1Fu) == 0xC1Au ? (void *)0xA8000000u : 0;        /* (cached, written through) */
}

void screen_stop(void)
{
    if (!flipping)
        return;
    lcd_blit(mem, SCR_320x240_565);     /* the last picture, in the screen's own memory */
    clean_cache();
    give_and_wait(os_base);
    flipping = 0, shown = -1, waiting = -1, next = 0;
}
#else   /* the PC stand-in: always the copy */
int screen_start(void)
{
    snprintf(info, sizeof info, "screen: copied with lcd_blit (PC)");
    return flipping = 0;
}

void screen_show(void) { lcd_blit(mem, SCR_320x240_565); }
void screen_stop(void) {}
void *screen_idle(void) { return 0; }
#endif

uint16_t *screen_buffer(void) { return mem; }

void screen_draw_in(uint16_t *to)
{
    to = to ? to : own;
    if (to != mem)
        memcpy(to, mem, BYTES);
    mem = to;
}
const char *screen_info(void) { return info; }
unsigned screen_skipped(void) { return skipped; }
