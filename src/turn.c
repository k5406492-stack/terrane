#include "turn.h"
#include "draw.h"

#if SCREEN_W != 320 || SCREEN_H != 240
#error "turn_picture is written for 320 x 240"
#endif

/* Eight rows at a time: eight pixels up a column are half a cache line of the turned
 * picture. They go out in one store of four words; the turned picture isn't read, so it
 * never takes room in the cache (a store that misses goes straight to memory). */
static inline __attribute__((always_inline)) void
put4(uint32_t *o, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
#if defined __arm__ && !defined __thumb__
    register uint32_t r4 __asm__("r4") = a, r5 __asm__("r5") = b, r6 __asm__("r6") = c,
                      r8 __asm__("r8") = d;
    __asm__ volatile("stmia %0, {r4, r5, r6, r8}" :: "r"(o), "r"(r4), "r"(r5), "r"(r6), "r"(r8)
                     : "memory");
#else
    o[0] = a, o[1] = b, o[2] = c, o[3] = d;
#endif
}

void turn_picture(const uint16_t *in, uint16_t *out)
{
    enum { W = SCREEN_W / 2 };              /* words in a row */
    for (int y = 0; y < SCREEN_H; y += 8) {
        const uint32_t *p = (const uint32_t *)(const void *)(in + y * SCREEN_W);
        uint32_t *o = (uint32_t *)(void *)(out + (SCREEN_H - 8 - y));
        for (int x = 0; x < W; x++, p++, o += SCREEN_H) {    /* two columns */
            const uint32_t l = 0xFFFFu;
            uint32_t a = p[7 * W], b = p[6 * W], c = p[5 * W], d = p[4 * W];
            const uint32_t a1 = (a >> 16) | (b & ~l), c1 = (c >> 16) | (d & ~l);
            a = (a & l) | (b << 16), c = (c & l) | (d << 16);
            uint32_t e = p[3 * W], f = p[2 * W], g = p[W], h = p[0];
            const uint32_t e1 = (e >> 16) | (f & ~l), g1 = (g >> 16) | (h & ~l);
            e = (e & l) | (f << 16), g = (g & l) | (h << 16);
            put4(o, a, c, e, g);
            put4(o + SCREEN_H / 2, a1, c1, e1, g1);
        }
    }
}
