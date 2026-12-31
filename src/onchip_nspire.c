#include "onchip_nspire.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static char info[120] = "on-chip memory: not asked for";
const char *onchip_info(void) { return info; }

#if defined __arm__ && defined _TINSPIRE
#define IN_TURN (1u << 14)              /* (the RR bit of the ARM926's control register) */
static uint32_t os_turn = IN_TURN + 1;  /* the OS's; IN_TURN + 1: not looked at yet */

static void turn_bit(uint32_t to)
{
    uint32_t v;
    __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(v));
    if (os_turn == IN_TURN + 1)
        os_turn = v & IN_TURN;
    v = (v & ~IN_TURN) | to;
    __asm__ volatile("mcr p15, 0, %0, c1, c0, 0\n"
                     "nop\n nop\n nop" :: "r"(v) : "memory");
}
void cache_in_turn(void) { turn_bit(IN_TURN); }
void cache_as_it_was(void)
{
    if (os_turn != IN_TURN + 1)
        turn_bit(os_turn);
}
#else
void cache_in_turn(void) {}
void cache_as_it_was(void) {}
#endif

#if defined __arm__ && defined _TINSPIRE && !defined NO_ONCHIP
#define BASE 0xA4008000u
static uint32_t kept[ONCHIP_BYTES / 4] __attribute__((aligned(32)));
static int in_use;

void *onchip_start(void)
{
    uint32_t ttb;
    if (in_use)
        return (void *)BASE;
    /* mapped one to one as a 1 MB section, readable and writable, and written through (so
     * nothing is left in the cache to land there later); the MMU's own table below BASE */
    __asm__ volatile("mrc p15, 0, %0, c2, c0, 0" : "=r"(ttb));
    ttb &= ~0x3FFFu;
    const uint32_t desc = ((const volatile uint32_t *)ttb)[BASE >> 20];
    if (desc != 0xA4000C1Au || (ttb >= BASE && ttb < BASE + ONCHIP_BYTES)) {
        snprintf(info, sizeof info, "on-chip memory: left alone (section %08x, table %08x)",
                 (unsigned)desc, (unsigned)ttb);
        return 0;
    }
    memcpy(kept, (const void *)BASE, sizeof kept);
    in_use = 1;
    /* is it really memory, all of it? */
    volatile uint32_t *const m = (volatile uint32_t *)BASE;
    unsigned wrong = 0;
    for (uint32_t i = 0; i < ONCHIP_BYTES / 4; i++)
        m[i] = i * 2654435761u;
    for (uint32_t i = 0; i < ONCHIP_BYTES / 4; i++)
        wrong += m[i] != i * 2654435761u;
    if (wrong) {
        onchip_stop();
        snprintf(info, sizeof info, "on-chip memory: left alone (%u words didn't keep)", wrong);
        return 0;
    }
    snprintf(info, sizeof info, "on-chip memory: %u KB at %08x in use", (unsigned)(ONCHIP_BYTES / 1024), BASE);
    return (void *)BASE;
}

void onchip_stop(void)
{
    if (!in_use)
        return;
    memcpy((void *)BASE, kept, sizeof kept);
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");    /* all written */
    in_use = 0;
}
#else
void *onchip_start(void) { return 0; }
void onchip_stop(void) {}
#endif
