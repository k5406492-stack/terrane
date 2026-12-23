/* The calculator's frame clock (clock_nspire.h). */
#include <libndls.h>
#include "clock_nspire.h"
#include "ticker.h"

static GameLog *glog;                   /* where setup is logged (may log nowhere) */

/* The real-time clock's seconds counter: only read, to measure frames per second. */
static volatile unsigned *const RTC_SECONDS = (unsigned *)0x90090000;

/* The frame clock. The calculator has two pairs of ARM SP804 timers, at 0x900C0000 and
 * 0x900D0000. At the start each is read (never changed) and measured against the
 * real-time clock for one second; one the OS already runs is then used just by reading
 * it, as long as it goes round slowly enough to follow (ticker.h). Failing that, one that
 * is switched off is borrowed: run free with its interrupt off, and put back exactly as
 * it was on the way out. Failing both, frames are timed in whole seconds. */
#define NTIMERS 4
static const uint32_t TIMER_ADDR[NTIMERS] = {0x900D0000, 0x900D0020, 0x900C0000, 0x900C0020};
enum { T_LOAD = 0, T_VALUE = 1, T_CONTROL = 2, T_INTCLR = 3, T_BGLOAD = 6 };
static TimerProbe probes[NTIMERS];
static volatile unsigned *clock_timer;  /* the timer being read, or 0: whole seconds */
static uint64_t clock_mod, clock_acc;
static uint32_t clock_rate, clock_last;
static int borrowed = -1;               /* which timer was borrowed, if any */
static unsigned rtc0;

static volatile unsigned *timer_regs(int i) { return (volatile unsigned *)TIMER_ADDR[i]; }

uint64_t clock_ticks(void)
{
    uint32_t v = clock_timer[T_VALUE];
    clock_acc += ticker_elapsed(clock_last, v, clock_mod);
    clock_last = v;
    return clock_acc;
}

uint32_t clock_us(void)
{
    if (clock_timer)
        return (uint32_t)(clock_ticks() * 1000000u / clock_rate);
    return (*RTC_SECONDS - rtc0) * 1000000u;
}

uint32_t clock_ms(void)
{
    if (clock_timer)
        return (uint32_t)(clock_ticks() * 1000u / clock_rate);
    return (*RTC_SECONDS - rtc0) * 1000u;
}

uint32_t clock_catch_up(uint32_t measured_us, unsigned rtc_gap)
{
    if (!clock_timer || rtc_gap < 2 || measured_us >= (rtc_gap - 1) * 1000000u)
        return measured_us;
    uint32_t real_us = (rtc_gap - 1) * 1000000u;
    clock_acc += (uint64_t)(real_us - measured_us) * clock_rate / 1000000u;
    return real_us;
}

/* Wait for the real-time clock's next second (at most about 2 s). 0 if it never came. */
static int next_rtc_second(void)
{
    unsigned s0 = *RTC_SECONDS;
    for (unsigned spin = 0; spin < 200000000u; spin++)
        if (*RTC_SECONDS != s0)
            return 1;
    return 0;
}

/* Read timers [first, first + n) as fast as possible for one real-time-clock second. */
static int measure(int first, int n)
{
    if (!next_rtc_second())
        return 0;
    for (int i = first; i < first + n; i++) {
        volatile unsigned *t = timer_regs(i);
        ticker_probe_begin(&probes[i], TIMER_ADDR[i], t[T_CONTROL], t[T_LOAD], t[T_BGLOAD],
                           t[T_VALUE]);
    }
    unsigned s0 = *RTC_SECONDS;
    while (*RTC_SECONDS == s0)
        for (int i = first; i < first + n; i++)
            ticker_probe_read(&probes[i], timer_regs(i)[T_VALUE]);
    return 1;
}

static void log_probe(const TimerProbe *p, const char *what)
{
    glog_line(glog, 0, "  0x%08X %s: control 0x%02X (%s, %s, %s-bit%s), load %u: counted %u "
              "in a second, %u turns, %u reads, a turn is %u ms", (unsigned)p->addr, what,
              (unsigned)p->control, p->control & TK_ENABLE ? "on" : "off",
              p->control & TK_PERIODIC ? "periodic" : "free-running",
              p->control & TK_32BIT ? "32" : "16", p->control & TK_INT_ENABLE ? ", interrupt" : "",
              (unsigned)p->load, (unsigned)p->ticks, (unsigned)p->wraps,
              (unsigned)p->reads, (unsigned)ticker_period_ms(p));
}

static void use_timer(int i, uint64_t mod, uint32_t rate)
{
    clock_timer = timer_regs(i);
    clock_mod = mod, clock_rate = rate;
    clock_acc = 0;
    clock_last = clock_timer[T_VALUE];
}

void clock_setup(GameLog *log)
{
    glog = log;
    if (is_classic) {
        glog_line(glog, 0, "frame clock: whole seconds (not a CX)");
        return;
    }
    /* read every timer's registers, writing the log out first in case reading one hangs */
    for (int i = 0; i < NTIMERS; i++) {
        glog_line(glog, 0, "reading the timer at 0x%08X", (unsigned)TIMER_ADDR[i]);
        glog_flush(glog);
        volatile unsigned *t = timer_regs(i);
        glog_line(glog, 0, "  load %08X value %08X control %08X bgload %08X",
                  t[T_LOAD], t[T_VALUE], t[T_CONTROL], t[T_BGLOAD]);
    }
    glog_line(glog, 0, "measuring them against the real-time clock for a second");
    glog_flush(glog);
    if (!measure(0, NTIMERS)) {
        glog_line(glog, 0, "frame clock: whole seconds (the real-time clock didn't tick)");
        return;
    }
    for (int i = 0; i < NTIMERS; i++)
        log_probe(&probes[i], "as found");
    int pick = ticker_pick(probes, NTIMERS, 250);
    if (pick >= 0) {
        use_timer(pick, probes[pick].modulus, (uint32_t)probes[pick].ticks);
        glog_line(glog, 0, "frame clock: reading the timer at 0x%08X (not changing it), "
                  "%u counts a second", (unsigned)TIMER_ADDR[pick], (unsigned)clock_rate);
        return;
    }
    for (int i = 0; i < NTIMERS; i++) {
        volatile unsigned *t = timer_regs(i);
        if (t[T_CONTROL] & TK_ENABLE)
            continue;
        borrowed = i;
        glog_line(glog, 0, "borrowing the switched-off timer at 0x%08X", (unsigned)TIMER_ADDR[i]);
        glog_flush(glog);
        t[T_LOAD] = 0xFFFFFFFFu;
        t[T_CONTROL] = TK_ENABLE | TK_32BIT;   /* free-running, no interrupt, 32-bit */
        if (measure(i, 1) && probes[i].ticks >= 1000) {
            log_probe(&probes[i], "borrowed");
            use_timer(i, (uint64_t)1 << 32, (uint32_t)probes[i].ticks);
            glog_line(glog, 0, "frame clock: the borrowed timer, %u counts a second",
                      (unsigned)clock_rate);
            return;
        }
        glog_line(glog, 0, "  it didn't count; putting it back");
        break;
    }
    glog_line(glog, 0, "frame clock: whole seconds (no timer would do)");
}

void clock_restore(void)
{
    if (borrowed < 0)
        return;
    volatile unsigned *t = timer_regs(borrowed);
    const TimerProbe *p = &probes[borrowed];
    t[T_CONTROL] = 0;
    t[T_INTCLR] = 1;
    t[T_LOAD] = p->load;
    t[T_BGLOAD] = p->bgload;
    t[T_CONTROL] = p->control;
    clock_timer = 0;
    borrowed = -1;
}

static unsigned nap_halts;
static uint32_t nap_us;

void clock_nap(uint32_t us)
{
    const uint32_t t0 = clock_us();
    volatile unsigned *const tick = timer_regs(0);
    /* the interrupt controller: [0] reads the enabled ones and enables, [1] disables */
    volatile unsigned *const irq = (volatile unsigned *)0xDC000010;
    for (;;) {
        const uint32_t t = clock_us(), gone = t - t0;
        if (gone >= us)
            break;
        /* halt only with more than a tick to go, and only if a tick will come. While a
         * program runs the OS doesn't take its interrupts, so the last tick's stays
         * pending and would end each halt at once (442433 halts in 6 s, 2026-12-21): as
         * Ndless's idle() does, let only the tick through while halted and acknowledge
         * it at the timer afterwards (the timer runs on as it was). */
        const unsigned on = irq[0];
        if (clock_timer && us - gone > 11000u && (tick[T_CONTROL] & 0xA0u) == 0xA0u &&
            (on & (1u << 19))) {
            irq[1] = ~(1u << 19);
            __asm__ volatile("mcr p15, 0, %0, c7, c0, 4" :: "r"(0) : "memory");
            tick[T_INTCLR] = 1;
            irq[0] = on;
            nap_halts++;
            nap_us += clock_us() - t;
        }
    }
}

void clock_nap_counts(unsigned *halts, uint32_t *us) { *halts = nap_halts, *us = nap_us; }

void clock_start(void) { rtc0 = *RTC_SECONDS; }
unsigned clock_rtc(void) { return *RTC_SECONDS; }
int clock_has_timer(void) { return clock_timer != 0; }
uint32_t clock_rate_hz(void) { return clock_rate; }
