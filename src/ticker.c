#include "ticker.h"

uint64_t ticker_modulus(uint32_t control, uint32_t load)
{
    if (control & TK_PERIODIC)
        return control & TK_32BIT ? (uint64_t)load + 1 : (uint64_t)(load & 0xFFFFu) + 1;
    return control & TK_32BIT ? (uint64_t)1 << 32 : (uint64_t)1 << 16;
}

uint32_t ticker_elapsed(uint32_t prev, uint32_t cur, uint64_t modulus)
{
    if (cur <= prev)
        return prev - cur;                       /* counting down */
    return (uint32_t)((uint64_t)prev + modulus - cur);   /* went round */
}

void ticker_probe_begin(TimerProbe *p, uint32_t addr, uint32_t control, uint32_t load,
                        uint32_t bgload, uint32_t value)
{
    p->addr = addr, p->control = control, p->load = load, p->bgload = bgload;
    p->modulus = ticker_modulus(control, load);
    p->ticks = 0, p->reads = 1, p->wraps = 0;
    p->first = p->last = value;
}

void ticker_probe_read(TimerProbe *p, uint32_t value)
{
    if (value > p->last)
        p->wraps++;
    p->ticks += ticker_elapsed(p->last, value, p->modulus);
    p->last = value;
    p->reads++;
}

uint32_t ticker_period_ms(const TimerProbe *p)
{
    if (!p->ticks)
        return 0;
    uint64_t ms = p->modulus * 1000u / p->ticks;
    return ms > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)ms;
}

int ticker_pick(const TimerProbe *p, int n, uint32_t min_period_ms)
{
    int best = -1;
    for (int i = 0; i < n; i++) {
        if (!(p[i].control & TK_ENABLE) || p[i].ticks < 1000 ||
            ticker_period_ms(&p[i]) < min_period_ms)
            continue;
        /* a timer that went round more often than we could see isn't trustworthy: at
         * least 4 readings a turn */
        if ((uint64_t)p[i].reads * p[i].modulus < 4 * p[i].ticks)
            continue;
        if (best < 0 || p[i].ticks > p[best].ticks)
            best = i;
    }
    return best;
}
