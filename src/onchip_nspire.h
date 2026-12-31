/* The calculator's on-chip memory: 256 KB at 0xA4000000, five times faster to read than the
 * rest where the cache misses. The OS keeps the processor's vectors, its sleep code and the
 * MMU's table in the first 32 KB, which are never touched. What follows is left over from
 * starting up; the last 16 KB are left alone too, in case something keeps a stack there. */
#ifndef ONCHIP_NSPIRE_H
#define ONCHIP_NSPIRE_H

/* The caches throw their lines out in turn from now on, instead of at random as the OS has it: 1 to 2 ms a picture
 * less. cache_as_it_was: before every way out. */
void cache_in_turn(void);
void cache_as_it_was(void);

#define ONCHIP_BYTES 0x34000u           /* 208 KB */

/* The memory (ONCHIP_BYTES, on a 32-byte boundary), its contents kept aside; 0 if it isn't
 * where and as it should be. Every way out of the program must call onchip_stop. */
void *onchip_start(void);
/* Puts back what was there. */
void onchip_stop(void);
const char *onchip_info(void);          /* a line for the log */

#endif
