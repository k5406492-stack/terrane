/* Working out how fast a hardware timer counts, from reading it (platform-free, so it can
 * be tested on the PC).
 *
 * The calculator's timers are ARM SP804s: each counts down from its load value. In
 * periodic mode it starts again from the load value after 0; free-running, it wraps to the
 * top of its 16 or 32 bits. Reading one never changes it, so a timer the OS is already
 * running can be used as a clock just by reading it often enough: less than one wrap apart.
 */
#pragma once
#include <stdint.h>

/* SP804 control register bits */
#define TK_ENABLE 0x80u
#define TK_PERIODIC 0x40u
#define TK_INT_ENABLE 0x20u
#define TK_32BIT 0x02u
#define TK_ONESHOT 0x01u

typedef struct {
    uint32_t addr;                      /* where it is, for the log */
    uint32_t control, load, bgload;     /* as found */
    uint64_t modulus;                   /* counts in one full turn */
    /* measured over one real-time-clock second */
    uint64_t ticks;
    uint32_t reads, wraps, first, last;
} TimerProbe;

/* How many counts one full turn of the timer is, from its control and load registers. */
uint64_t ticker_modulus(uint32_t control, uint32_t load);
/* Counts between two readings (prev, then cur) less than one turn apart. */
uint32_t ticker_elapsed(uint32_t prev, uint32_t cur, uint64_t modulus);

void ticker_probe_begin(TimerProbe *p, uint32_t addr, uint32_t control, uint32_t load,
                        uint32_t bgload, uint32_t value);
/* One more reading, taken during the measuring second. */
void ticker_probe_read(TimerProbe *p, uint32_t value);
/* Milliseconds in one full turn at the measured speed (0 if it didn't count). */
uint32_t ticker_period_ms(const TimerProbe *p);
/* Which of n measured timers to read as a clock: switched on, counting at least 1000 a
 * second, a full turn of at least min_period_ms, and of those the fastest counter.
 * -1 if none will do. */
int ticker_pick(const TimerProbe *p, int n, uint32_t min_period_ms);
