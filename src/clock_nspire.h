/* The calculator's frame clock. The calculator has two pairs of ARM SP804 timers, at
 * 0x900C0000 and 0x900D0000. clock_setup reads each (never changing it) and measures it
 * against the real-time clock for a second; one the OS already runs is then used just by
 * reading it, as long as it goes round slowly enough to follow (ticker.h). Failing that,
 * a switched-off one is borrowed and put back by clock_restore. Failing both, times are
 * whole real-time-clock seconds. Everything it finds is written to the log. */
#ifndef TERRANE_CLOCK_NSPIRE_H
#define TERRANE_CLOCK_NSPIRE_H

#include <stdint.h>
#include "gamelog.h"

void clock_start(void);                  /* first thing: note the real-time clock */
void clock_setup(GameLog *log);          /* takes about 2 s */
void clock_restore(void);                /* last thing: put a borrowed timer back */
uint32_t clock_us(void);                 /* since the start; wraps after 71 minutes */
uint32_t clock_ms(void);                 /* since the start */
unsigned clock_rtc(void);                /* the real-time clock's seconds */
int clock_has_timer(void);               /* 0: whole seconds only */
uint64_t clock_ticks(void);              /* timer counts since setup */
uint32_t clock_rate_hz(void);            /* timer counts a second */
/* Wait us microseconds, the processor halted between the OS's 10 ms ticks (part 3,
 * standing still), as Ndless's idle() does: only the tick's interrupt let through while
 * halted, then acknowledged at the timer, which runs on unchanged. It halts only while the
 * tick timer (0x900D0000) runs with its interrupt on, so a tick always wakes it; otherwise,
 * and for the last 11 ms, it just reads the clock. (Ndless's msleep reloads that very
 * timer as a one-shot and waits for its flag: the benchmark that used it never finished,
 * 2026-12-21.) */
void clock_nap(uint32_t us);
/* how often clock_nap halted the processor, and for how long in all (us) */
void clock_nap_counts(unsigned *halts, uint32_t *us);
/* A stretch timed as measured_us took rtc_gap real-time-clock seconds (counted from second
 * boundaries, so at least rtc_gap - 1 s really passed). If the timer went all the way
 * round it lost whole turns: put the time back. Returns the corrected time. */
uint32_t clock_catch_up(uint32_t measured_us, unsigned rtc_gap);

#endif
