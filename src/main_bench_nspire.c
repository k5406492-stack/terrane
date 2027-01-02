/* Terrane's renderer benchmark on the calculator: draws fixed views with each renderer,
 * times them with the frame clock (clock_nspire.h), checks they draw the same picture,
 * and exits. Takes about half a minute; esc stops it early.
 *
 * Files: when it is run from a folder under /nm-test, it writes terrane_bench_log.txt.tns
 * (terrane_bench2_log.txt.tns when built with 2 x 2 patches: make bench2) next to itself; from anywhere else it writes nothing. It touches no other file.
 *
 * RENDERERS can hold copies of render.c built with other settings and renamed (the
 * Makefile's rename) to compare with the game's; benchmarks 1-4 compared jumps, flights
 * and shading that way. Each copy has its own light tables,
 * 6.3 MB with 64 textures, so with three copies the benchmark ran out of memory before
 * the world was made; now it has only the game's. A renderer whose name starts with ~
 * draws a different picture on purpose (measuring only) and is left out of the picture
 * check.
 *
 * Then a tour of the biomes: the world window moves to a spot in each (timing the 256
 * chunks it makes there) and the game's renderer draws four views, one each way.
 *
 * Then what the game has gained since: start-up
 * split into the world, the light tables and the first frame; chunks made one at a time;
 * a night view and a light change; full detail; a cave; under water; six animals close; a
 * trip to the Netherglow and two views there. A speed check at the start and the end (a fixed
 * sum, and a walk through the world's memory) says whether the calculator ran at its
 * usual speed: on 2026-12-21 one run went 1.38 times slower for no reason in the program.
 */
#include <libndls.h>
#include <string.h>
#include "clock_nspire.h"
#include "draw.h"
#include "game.h"
#include "gamelog.h"
#include "savefile.h"
#include "textures.h"
#include "sprites.h"
#include "assets.h"
#include "worldgen.h"
#include "village.h"
#include "daytime.h"
#include "animals.h"
#include "shapes.h"
#include "weather.h"
#include "screen_nspire.h"
#include "onchip_nspire.h"
#include "chipcode_nspire.h"
#if defined BENCH_PLAY && BENCH_PLAY == 8
#include "bench_scenes.h"
#elif defined BENCH_PLAY && BENCH_PLAY == 9
#include "bench_wilds.h"
#endif
#include <stdio.h>


typedef void RenderFn(uint16_t *fb, const World *w, const Camera *c, int scale, int32_t target);
#ifdef BENCH_VARIANT
/* a trial renderer (the Makefile's VARIANT): render.c built again and renamed */
void rw_var(uint16_t *fb, const World *w, const Camera *c, int scale, int32_t target);
#endif
static const struct {
    const char *name;
    RenderFn *draw;
} RENDERERS[] = {{"game", render_world},
#ifdef BENCH_VARIANT
                 {BENCH_VARIANT, rw_var},
#endif
};
#define NRENDERERS ((int)(sizeof RENDERERS / sizeof RENDERERS[0]))

/* From the spawn point: views from the game logs (looking down a little, and level), two
 * more quarter turns, and from 18 blocks up looking down (the bench's "high") and level. */
static const struct {
    int yaw, pitch, up;
} VIEWS[] = {
    {45, -9, 0},    {284, -13, 0},  {277, 0, 0},    {45, 0, 0},    {135, -12, 0},
    {225, -12, 0},  {45, -25, 18},  {225, -25, 18}, {277, 0, 18},
};
#define NVIEWS ((int)(sizeof VIEWS / sizeof VIEWS[0]))
/* One spot well inside each biome for the seed below (found on the PC: the same biome
 * 21 blocks all round, on land where the biome has land). */
static const struct {
    int x, z;
} TOUR[REGIONS] = {
    [REGION_TEMPERATE] = {-192, 192},   [REGION_DRY] = {-336, 208},     [REGION_COLD] = {-848, -240},
    [REGION_MARSH] = {112, -272},       [REGION_SAVANNA] = {112, 432},  [REGION_RAINFOREST] = {192, -304},
    [REGION_AUTUMN] = {-656, -64},      [REGION_PALE_WOODS] = {800, 496}, [REGION_HIGHLANDS] = {432, 128},
    [REGION_CANYON] = {-288, 304},      [REGION_COAST] = {0, 0},        [REGION_MEADOW] = {-64, 384},
    [REGION_DARK_WOODS] = {-272, 48},   [REGION_BLOSSOM] = {-768, -16}, [REGION_TOADSTOOL] = {528, 176},
    [REGION_SPIRES] = {-832, -64},
};
#define SEED 20261218u
#if TOP_LEVELS == 4
#define LOG_NAME "terrane_bench2_log.txt.tns"
#else
#define LOG_NAME "terrane_bench_log.txt.tns"
#endif
#define FRAMES 6                        /* timed frames per view and renderer */
#define ROUNDS 2                        /* everything twice, to see how steady it is */

static uint16_t fb_own[SCREEN_W * SCREEN_H];
static uint16_t *fb = fb_own;
/* 1.2 MB: in a piece of its own (3.0), so that the program leaves one large enough for the world */
static Game *game_at;
#define game (*game_at)
static GameLog glog;

static int as_in_game;                  /* pictures are shown as the game does (as_game) */
static void message(const char *line1, const char *line2)
{
    draw_fill(fb, 0, 0, SCREEN_W, SCREEN_H, RGB(110, 160, 235));
    draw_label(fb, "TERRANE", 60, 5, RGB(255, 255, 255));
    draw_label(fb, line1, 120, 2, RGB(255, 250, 220));
    if (line2)
        draw_label(fb, line2, 145, 1, RGB(255, 250, 220));
    if (as_in_game)
        screen_show();
    else
        lcd_blit(fb, SCR_320x240_565);
}

static void wait_release(void)
{
    while (any_key_pressed())
        msleep(10);
}

static void open_log(const char *self)
{
    static char path[256];
    const char *slash = self ? strrchr(self, '/') : 0;
    if (!slash || !strstr(self, "/nm-test/") || (size_t)(slash - self) + 32 > sizeof path)
        return;
    memcpy(path, self, (size_t)(slash - self) + 1);
    strcpy(path + (slash - self) + 1, LOG_NAME);
    glog_open(&glog, path);
}

/* the game renderer's picture, to count the pixels a ~ renderer draws differently */
static uint16_t fb_game[SCREEN_W * SCREEN_H];

static unsigned pixels_differing(void)
{
    unsigned n = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        n += fb[i] != fb_game[i];
    return n;
}

static uint32_t picture_sum(void)
{
    uint32_t s = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        s = s * 31 + fb[i];
    return s;
}

/* ms with a tenth, from us */
#define MS(us) (unsigned)((us) / 1000), (unsigned)((us) % 1000 / 100)

/* On-chip memory: a frame drawn and shown with everything in ordinary memory, with the hot
 * tables on the chip, and with the picture there too, looking four ways, twice over. The
 * pictures must be the same. Then the tables and the picture go there for good (as in the
 * game); onchip_end puts everything back. */
static void onchip_trial(const Camera *c)
{
    cache_in_turn();
    uint8_t *const chip = onchip_start();
    glog_line(&glog, clock_ms(), "%s", onchip_info());
    if (!chip)
        return;
    uint32_t us[3] = {0}, show[3] = {0}, sum[3] = {0};
    screen_start();
    for (int round = 0; round < 2; round++)
        for (int way = 0; way < 3; way++) {
            way ? render_hot_in(chip + sizeof fb_own) : render_hot(0);
            screen_draw_in(way == 2 ? (uint16_t *)(void *)chip : 0);
            uint16_t *const buf = screen_buffer();
            for (int v = 0; v < 4; v++) {
                Camera cam = *c;
                cam.yaw = (cam.yaw + v * (ANGLE_STEPS / 4)) & ANGLE_MASK;
                render_world(buf, &game.world, &cam, 2, -1);
                for (int f = 0; f < 6; f++) {
                    const uint32_t a = clock_us();
                    render_world(buf, &game.world, &cam, 2, -1);
                    const uint32_t b = clock_us();
                    screen_show();
                    show[way] += clock_us() - b, us[way] += b - a;
                }
                for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
                    sum[way] = sum[way] * 31 + buf[i];
            }
        }
    screen_stop();
    glog_line(&glog, clock_ms(), "on-chip memory: a frame drawn %u us and shown %u; hot tables (%u bytes) there "
              "%u and %u; the picture there too %u and %u%s", (unsigned)(us[0] / 48), (unsigned)(show[0] / 48),
              render_hot_size(), (unsigned)(us[1] / 48), (unsigned)(show[1] / 48), (unsigned)(us[2] / 48),
              (unsigned)(show[2] / 48), sum[0] == sum[1] && sum[0] == sum[2] ? "" : " (THE PICTURES DIFFER)");
    screen_draw_in(0);
    fb = (uint16_t *)(void *)chip;
}

static void onchip_end(void)
{
    render_hot(0);
    fb = fb_own;
    onchip_stop();
    cache_as_it_was();
}

/* The chip, the screen and the textures' quick copies as the game has them, for whole scenes; or as before again */
__attribute__((unused)) static void as_game(int on)
{
    uint8_t *const chip = onchip_start();
    if (on) {
        screen_start();
        chip_lay(chip);
        const int quick = render_quick(screen_idle());
        glog_line(&glog, clock_ms(), "as in the game: %s; %s; quick copies %d", screen_info(), chip_lay_info(), quick);
        fb = screen_buffer();
    } else {
        glog_line(&glog, clock_ms(), "as in the game: %d quick copies made%s", render_quick_made(), render_stack_full ? " (THE STACK WAS TOO SMALL)" : "");
        render_quick(0);
        screen_stop();
        chip_lay(0);
        fb = fb_own;
        if (chip)
            render_hot_in(chip + sizeof fb_own), fb = (uint16_t *)(void *)chip;
    }
    as_in_game = on;
}

/* Frames shown by copying (lcd_blit, as the game did) against
 * frames shown from buffers of our own (screen_nspire.c), the same view drawn each way,
 * twice over. The screen's own address must be back afterwards. */
static void screen_trial(const Camera *c)
{
    enum { N = 24 };
    uint32_t copy_us = 0, flip_us = 0, show_us = 0, blit_us = 0;
    int flips = 0;
#if defined __arm__ && defined _TINSPIRE
    const uint32_t base0 = *(volatile uint32_t *)0xC0000010;
#endif
    for (int round = 0; round < 2; round++) {
        uint32_t a = clock_us();
        for (int f = 0; f < N; f++) {
            render_world(fb, &game.world, c, 2, -1);
            const uint32_t s0 = clock_us();
            lcd_blit(fb, SCR_320x240_565);
            blit_us += clock_us() - s0;
        }
        copy_us += clock_us() - a;
        flips = screen_start();
        uint16_t *buf = screen_buffer();
        a = clock_us();
        for (int f = 0; f < N; f++) {
            render_world(buf, &game.world, c, 2, -1);
            const uint32_t s0 = clock_us();
            screen_show();
            show_us += clock_us() - s0;
        }
        flip_us += clock_us() - a;
        screen_stop();
    }
    glog_line(&glog, clock_ms(), "%s", screen_info());
#if defined __arm__ && defined _TINSPIRE
    const int back = *(volatile uint32_t *)0xC0000010 == base0;
#else
    const int back = 1;
#endif
    glog_line(&glog, clock_ms(), "screen: a frame drawn and copied %u.%u ms (copying %u us); drawn, "
              "turned and shown whole %u.%u ms (turning %u us); %u not taken up; the screen's "
              "address %s", MS(copy_us / (2 * N)), (unsigned)(blit_us / (2 * N)), MS(flip_us / (2 * N)),
              (unsigned)(show_us / (2 * N)), screen_skipped(), back ? "put back" : "NOT PUT BACK");
    (void)flips;
}

/* What memory costs, for choosing how things are laid out: a read, a line of 32 bytes
 * further each time or a page further, and writing a picture in halves, words and copied. */
static void memory_check(void)
{
    const uint8_t *b = game.world.blocks;
    uint32_t sum = 0, us[7];
#define TIME(i, body) { const uint32_t a = clock_us(); body us[i] = clock_us() - a; }
    TIME(0, for (uint32_t i = 0, k = 0; k < 65536; k++, i = (i + 32) & (WORLD_VOLUME - 1)) sum += b[i];)
    TIME(1, for (uint32_t i = 0, k = 0; k < 65536; k++, i = (i + 1024 + 32) & (WORLD_VOLUME - 1)) sum += b[i];)
    TIME(2, for (uint32_t i = 0, k = 0; k < 65536; k++, i = (i + 4096 + 32) & (WORLD_VOLUME - 1)) sum += b[i];)
    TIME(3, for (uint32_t i = 0, k = 0; k < 65536; k++, i = (i + 16384 + 64) & (WORLD_VOLUME - 1)) sum += b[i];)
    static uint16_t line[SCREEN_W];
    TIME(4, for (int r = 0; r < SCREEN_H; r++) for (int i = 0; i < SCREEN_W; i++) ((volatile uint16_t *)fb)[r * SCREEN_W + i] = (uint16_t)i;)
    TIME(5, for (int r = 0; r < SCREEN_H; r++) for (int i = 0; i < SCREEN_W / 2; i++) ((volatile uint32_t *)(void *)fb)[r * SCREEN_W / 2 + i] = (uint32_t)i;)
    TIME(6, for (int r = 0; r < SCREEN_H; r++) memcpy(fb + r * SCREEN_W, line, sizeof line);)
#undef TIME
    glog_line(&glog, clock_ms(), "memory: 65536 reads 32 bytes apart %u.%u ms, 1 KB %u.%u, 4 KB %u.%u, 16 KB %u.%u; a "
              "picture written in halves %u.%u, words %u.%u, copied %u.%u ms (%u)", MS(us[0]), MS(us[1]), MS(us[2]),
              MS(us[3]), MS(us[4]), MS(us[5]), MS(us[6]), (unsigned)sum);
}

/* The CX II's on-chip memory (256 KB at 0xA4000000), only read: how quick it is, and
 * whether anything in it changes while the benchmark runs (part by part, 16 KB each; the
 * first two hold the exception vectors, the OS's sleep code and the MMU's table). */
static void onchip_check(const char *when)
{
#if defined __arm__ && defined _TINSPIRE
    static uint32_t before[16];
    static int have;
    uint32_t ttb, us[2];
    __asm__ volatile("mrc p15, 0, %0, c2, c0, 0" : "=r"(ttb));
    const uint32_t desc = ((const volatile uint32_t *)(ttb & ~0x3FFFu))[0xA40];
    if ((desc & 0xFFF00003u) != 0xA4000002u) {
        glog_line(&glog, clock_ms(), "on-chip memory %s: not mapped one to one (%08x, table %08x)", when,
                  (unsigned)desc, (unsigned)ttb);
        return;
    }
    const uint8_t *const m = (const uint8_t *)0xA4000000u;
    uint32_t sum = 0;
    for (int k = 0; k < 2; k++) {
        const uint32_t a = clock_us();
        for (uint32_t i = 0, n = 0; n < 65536; n++, i = (i + 32) & (k ? 0x1FFFFu : 0x3FFFFu))
            sum += k ? game.world.blocks[i] : m[i];
        us[k] = clock_us() - a;
    }
    unsigned changed = 0, empty = 0;
    for (int part = 0; part < 16; part++) {
        const uint32_t *p = (const uint32_t *)(const void *)(m + part * 16384);
        uint32_t s = 0, any = 0;
        for (int i = 0; i < 4096; i++)
            s = (s << 5 | s >> 27) ^ p[i], any |= p[i];
        changed |= (unsigned)(have && s != before[part]) << part;
        empty |= (unsigned)!any << part;
        before[part] = s;
    }
    glog_line(&glog, clock_ms(), "on-chip memory %s: 65536 reads 32 bytes apart %u.%u ms (ordinary memory %u.%u); "
              "parts %s: %04x; all zero: %04x; section %08x, table at %08x (%u)", when, MS(us[0]), MS(us[1]),
              have ? "changed since the start" : "(first look)", changed, empty, (unsigned)desc,
              (unsigned)ttb, (unsigned)sum);
    have = 1;
#else
    (void)when;
#endif
}

/* The speed check: a fixed sum (the processor alone) and a walk through 4 MB of the world
 * a cache line at a time (the memory). Same work every run, so the same times. */
static void speed_check(const char *when)
{
    uint32_t a = clock_us(), x = 1;
    for (int i = 0; i < 400000; i++)
        x = (x * 1664525u + 1013904223u) ^ (x >> 7);
    const uint32_t cpu = clock_us() - a;
    a = clock_us();
    uint32_t sum = 0;
    const uint8_t *b = game.world.blocks;
    for (int pass = 0; pass < 2; pass++)
        for (long i = 0; i < (long)WORLD_VOLUME; i += 32)
            sum += b[i];
    const uint32_t mem = clock_us() - a;
    glog_line(&glog, clock_ms(), "speed check %s: sum %u.%u ms, memory %u.%u ms  (%08x %u)", when,
              MS(cpu), MS(mem), (unsigned)x, (unsigned)sum);
}

/* Time one view: a frame to warm the caches, then FRAMES timed; boxes (or none) each frame. */
static uint32_t time_view(const Camera *cam, int scale, const RBox *boxes, int nboxes)
{
    if (boxes)
        render_set_boxes(boxes, nboxes);
    render_world(fb, &game.world, cam, scale, -1);
    const uint32_t a = clock_us();
    for (int f = 0; f < FRAMES; f++) {
        if (boxes)
            render_set_boxes(boxes, nboxes);
        render_world(fb, &game.world, cam, scale, -1);
    }
    const uint32_t us = (clock_us() - a) / FRAMES;
    lcd_blit(fb, SCR_320x240_565);
    return us;
}

/* The most memory there is still to be had, in pieces of 64 KB, all given back */
static unsigned memory_left(void)
{
    static void *piece[1024];
    unsigned n = 0;
    while (n < 1024 && (piece[n] = malloc(65536)) != 0)
        n++;
    for (unsigned i = n; i-- > 0;)
        free(piece[i]);
    return n * 64;
}

/* The largest single piece to be had, in KB: the blocks are one piece of 4 MB */
static unsigned memory_piece(void)
{
    unsigned kb = 0;
    for (unsigned step = 16384; step >= 16; step /= 2) {
        void *const p = malloc((size_t)(kb + step) * 1024);
        if (p)
            kb += step;
        free(p);
    }
    return kb;
}

/* All the pieces there are, the largest first, in KB, into the log */
static void memory_pieces(const char *when)
{
    static void *took[24];
    static char line[200];
    int n = 0, at = 0;
    for (unsigned kb; n < 24 && (kb = memory_piece()) >= 16; n++) {
        took[n] = malloc((size_t)kb * 1024);
        at += snprintf(line + at, sizeof line - (size_t)at, " %u", kb);
    }
    while (n-- > 0)
        free(took[n]);
    glog_line(&glog, clock_ms(), "memory: pieces in KB, %s:%s", when, line);
}

static Camera look(fix x, fix y, fix z, int yaw, int pitch)
{
    game.player.x = x, game.player.y = y, game.player.z = z;
    game.player.yaw = DEG(yaw) & ANGLE_MASK, game.player.pitch = DEG(pitch);
    return game_camera(&game);
}

static int esc(void) { return isKeyPressed(KEY_NSPIRE_ESC); }

static void finish(const char *why)
{
    onchip_end();
    glog_close(&glog, clock_ms(), why);
    clock_restore();
    if (game_at)
        game_free(&game);
    free(game_at), game_at = 0;
    render_room_free();
    lcd_init(SCR_TYPE_INVALID);
    wait_release();
}

/* Where the hot tables lie decides what they push out of the data cache, and what pushes them
 * out: the same frames with the tables slid along by up to 4 KB (a way of the cache). */
static void slide_trial(void)
{
    enum { STEPS = 8, STEP = 512 };
    static const struct { int yaw, pitch, up; } LOOK[] = {{45, -9, 0}, {277, 0, 0}, {135, -12, 0}, {225, -12, 0}, {45, -25, 18}, {225, -25, 18}};
    enum { N = (int)(sizeof LOOK / sizeof *LOOK) };
    uint8_t *const chip = (uint8_t *)(void *)fb;
    if (fb == fb_own || sizeof fb_own + render_hot_size() + CACHE_WAY + (STEPS - 1) * STEP > ONCHIP_BYTES)
        return;
    const fix x = game.player.x, y = game.player.y, z = game.player.z;
    uint32_t us[STEPS] = {0};
    char line[160];
    int n = 0;
    for (int round = 0; round < 2; round++)
        for (int k = 0; k < STEPS; k++) {
            render_hot(0);                 /* (they would overlap themselves) */
            render_hot(chip + sizeof fb_own + k * STEP);
            for (int v = 0; v < N; v++) {
                const Camera c = look(x, y + FIX(LOOK[v].up), z, LOOK[v].yaw, LOOK[v].pitch);
                render_world(fb, &game.world, &c, 2, -1);
                const uint32_t a = clock_us();
                render_world(fb, &game.world, &c, 2, -1);
                render_world(fb, &game.world, &c, 2, -1);
                us[k] += clock_us() - a;
            }
        }
    for (int k = 0; k < STEPS; k++)
        n += snprintf(line + n, sizeof line - (size_t)n, " %u", (unsigned)(us[k] / (4 * N)));
    glog_line(&glog, clock_ms(), "hot tables slid along by 0, 512 .. 3584 bytes, us a frame:%s", line);
    glog_line(&glog, clock_ms(), "where things lie: code %08x, game %08x, blocks %08x, stack %08x", (unsigned)(uintptr_t)render_world,
              (unsigned)(uintptr_t)&game, (unsigned)(uintptr_t)game.world.blocks, (unsigned)(uintptr_t)line);
    game.player.x = x, game.player.y = y, game.player.z = z;
    render_hot(0);
    render_hot_in(chip + sizeof fb_own);
}

#ifdef BENCH_CAVES
/* make ... CAVES=1: only the caves, the widest look in each of eight places (3 on the surface's side, 5 in the
 * Deeps) and the two of the full benchmark's cave. About a minute, mostly making the land. */
static void caves_trial(void)
{
    static const struct { int16_t deep, x, y, z, yaw; } AT[] = {{0, -143, 7, 106, 30}, {0, -143, 7, 106, 210}, {0, -152, 12, 101, 225},
        {0, 673, 14, 130, 270}, {0, 1031, 13, 71, 225}, {1, -119, 43, 44, 225}, {1, 223, 13, 83, 0}, {1, 641, 44, 62, 90},
        {1, 1019, 19, 127, 270}, {1, -73, 10, 612, 135}};
    enum { ALL = (int)(sizeof AT / sizeof *AT) };
    World *const w = &game.world;
    uint32_t sum = 0;
    for (int k = 0; k < ALL && !esc(); k++) {
        if (AT[k].deep && w->realm != REALM_DEEPS)
            world_to_realm(w, REALM_DEEPS), world_forget_window(w), render_set_realm(REALM_DEEPS);
        world_stream(w, AT[k].x, AT[k].z, SLOTS * SLOTS);
        lamps_reset(&game.lamps);
        while (lamps_update(&game.lamps, w, AT[k].x, AT[k].z, 100000))
            ;
        const Camera c = look(FIX(AT[k].x) + FIX_ONE / 2, FIX(AT[k].y), FIX(AT[k].z) + FIX_ONE / 2, AT[k].yaw, -4);
        const uint32_t us = time_view(&c, 2, 0, 0);
        sum += us;
        glog_line(&glog, clock_ms(), "caves: %s at %d %d %d facing %d: %u.%u ms (%d shapes drawn)", AT[k].deep ? "the Deeps" : "a cave",
                  AT[k].x, AT[k].y, AT[k].z, AT[k].yaw, MS(us), render_shapes_drawn);
        glog_flush(&glog);
    }
    glog_line(&glog, clock_ms(), "caves: average %u.%u ms", MS(sum / ALL));
}
#endif

#ifdef BENCH_LAYOUT
/* make ... LAYOUT=1: which places in the data cache are quickest.
 * The same views from many spots, for where the player stands moves the world's blocks through the
 * cache too; the places that count are the best on average. One thing is slid at a time and left
 * where it was quickest. */
static uint32_t layout_time(void)
{
    static const struct { int8_t x, z, up; int16_t yaw, pitch; } FROM[] = {{0, 0, 0, 45, -9}, {5, 3, 0, 135, -12}, {-7, 9, 1, 225, -12},
        {11, -6, 0, 277, 0}, {-3, 14, 6, 45, -25}, {8, 21, 2, 315, -8}, {-12, -11, 12, 180, -20}, {2, -19, 0, 90, -5}};
    const fix x = game.player.x, y = game.player.y, z = game.player.z;
    uint32_t us = 0;
    for (int v = 0; v < (int)(sizeof FROM / sizeof *FROM); v++) {
        const Camera c = look(x + FIX(FROM[v].x), y + FIX(FROM[v].up), z + FIX(FROM[v].z), FROM[v].yaw, FROM[v].pitch);
        render_world(fb, &game.world, &c, 2, -1);
        const uint32_t a = clock_us();
        render_world(fb, &game.world, &c, 2, -1);
        us += clock_us() - a;
    }
    game.player.x = x, game.player.y = y, game.player.z = z;
    return us / (uint32_t)(sizeof FROM / sizeof *FROM);
}

static void layout_put(int what, int lay)
{
    World *const w = &game.world;
    if (what == 0) {
        render_lay_chip_stack = lay;
    } else if (what == 1) {
        render_lay_hot = lay;
        render_hot(0);                     /* (they would overlap themselves) */
        render_hot_in((uint8_t *)(void *)fb + sizeof fb_own);
    } else {
        const int i = what - 2;
        uint8_t **const map = i == MAP_BLOCKS ? &w->blocks : i == MAP_COLS ? &w->cols : i == MAP_GAPS ? (uint8_t **)(void *)&w->gaps
                            : i == MAP_BARE ? (uint8_t **)(void *)&w->bare : &w->tops[i - MAP_TOPS];
        uint8_t *const to = cache_place(w->had[i], world_lay_from, world_lay[i] = lay);
        memmove(to, *map, i == MAP_BLOCKS ? WORLD_VOLUME : i == MAP_COLS ? WORLD_XZ * WORLD_XZ
                        : i == MAP_BARE ? WORLD_XZ * WORLD_XZ * 2 : i >= MAP_TOPS ? TOP_SIZE(i - MAP_TOPS) : TOP_SIZE(TOP_LEVELS - 1) * 2);
        *map = to;
    }
}

static void layout_trial(void)
{
    static const struct { int what; const char *name; } DO[] = {{0, "stack"}, {1, "hot tables"}, {2 + MAP_TOPS, "tops 16"}, {3 + MAP_TOPS, "tops 8"},
        {4 + MAP_TOPS, "tops 4"}, {2 + MAP_COLS, "columns"}, {2 + MAP_BLOCKS, "blocks"}, {0, "stack again"}, {1, "hot tables again"}};
    int at[2 + WORLD_MAPS] = {render_lay_chip_stack, render_lay_hot};
    memcpy(at + 2, world_lay, sizeof world_lay);
    glog_line(&glog, clock_ms(), "layout: from %08x, code %08x, game %08x; as it is %u us a frame", (unsigned)world_lay_from,
              (unsigned)(uintptr_t)render_world, (unsigned)(uintptr_t)&game, (unsigned)layout_time());
    for (int d = 0; d < (int)(sizeof DO / sizeof *DO) && !esc(); d++) {
        char line[160];
        int n = 0, best = 0;
        uint32_t least = ~0u, us;
        for (int k = 0; k < (DO[d].what ? CACHE_WAY / 128 : 9); k++) {
            layout_put(DO[d].what, k * 128);
            n += snprintf(line + n, sizeof line - (size_t)n, " %u", (unsigned)(us = layout_time()));
            if (us < least)
                least = us, best = k * 128;
        }
        /* (blocks and columns: where you stand moves them as well, so they stay) */
        const int keep = DO[d].what == 2 + MAP_BLOCKS || DO[d].what == 2 + MAP_COLS ? at[DO[d].what] : best;
        layout_put(DO[d].what, at[DO[d].what] = keep);
        glog_line(&glog, clock_ms(), "layout, %s at 0, 128 ..:%s; best %d, kept %d", DO[d].name, line, best, keep);
        glog_flush(&glog);
    }
    glog_line(&glog, clock_ms(), "layout at the end: %u us a frame", (unsigned)layout_time());
}
#endif

/* Real ponds of the game's first world, from the shore and from in the water (until 2.5.1 these were
 * places in world 605544043, by then inside its hills). Drawn first until every table is made. */
static void ponds(void)
{
    static const struct { int16_t x, z, yaw, pitch; int y; } POND[] = {
        {-287, 282, 180, -12, FIX_FRAC(2662, 100)}, {-117, 261, 270, -20, FIX_FRAC(2662, 100)}, {-316, 4, 270, -12, FIX_FRAC(2662, 100)},
        {-331, 4, 90, 0, FIX_FRAC(234, 10)}, {-287, 271, 45, 10, FIX_FRAC(232, 10)}};
    enum { ALL = (int)(sizeof POND / sizeof *POND) };
    if (esc())
        return;
    message("BENCHMARK", "PONDS");
    game_free(&game);
    if (game_init(&game, SEED, MODE_CREATIVE))
        return;
    game.clock_off = 1;
    uint32_t sum = 0;
    for (int v = 0; v < ALL && !esc(); v++) {
        world_stream(&game.world, POND[v].x, POND[v].z, SLOTS * SLOTS);
        far_update(&game.far, &game.world, POND[v].x, POND[v].z, FAR_ALL);
        render_set_far(&game.far);
        const Camera c = look(FIX(POND[v].x) + FIX_ONE / 2, POND[v].y - P_EYE, FIX(POND[v].z) + FIX_ONE / 2, POND[v].yaw, POND[v].pitch);
        for (int f = 0; f < (v ? 1 : 60); f++)
            render_world(fb, &game.world, &c, 2, -1);
        const uint32_t us = time_view(&c, 2, 0, 0);
        sum += us;
        glog_line(&glog, clock_ms(), "pond %d at %d %d facing %d up %d, %s: game %u.%u ms", v + 1, POND[v].x, POND[v].z, POND[v].yaw,
                  POND[v].pitch, v < 3 ? "from the shore" : "in the water", MS(us));
    }
    glog_line(&glog, clock_ms(), "ponds: game average %u.%u ms", MS(sum / ALL));
    glog_flush(&glog);
}

/* Under the sea (3.0): the thickest reef, kelp and meadow within 1300 blocks, with their plants and without. */
static void seas(void)
{
    static const struct { int16_t x, z, y, yaw, pitch; const char *what; } SEA[] = {
        {728, 959, 21, 0, -8, "a reef"}, {-952, 1023, 18, 0, -8, "kelp"}, {248, -497, 13, 0, -8, "a meadow"}};
    enum { ALL = (int)(sizeof SEA / sizeof *SEA) };
    message("BENCHMARK", "THE SEA");
    for (int v = 0; v < ALL && !esc(); v++) {
        World *const w = &game.world;
        world_stream(w, SEA[v].x, SEA[v].z, SLOTS * SLOTS);
        far_update(&game.far, w, SEA[v].x, SEA[v].z, FAR_ALL);
        render_set_far(&game.far);
        const Camera c = look(FIX(SEA[v].x) + FIX_ONE / 2, FIX(SEA[v].y), FIX(SEA[v].z) + FIX_ONE / 2, SEA[v].yaw, SEA[v].pitch);
        const uint32_t with = time_view(&c, 2, 0, 0);
        for (int i = 0; i < SLOTS; i++)
            for (int k = 0; k < SLOTS; k++)
                w->shapes[i][k].n = 0;
        const uint32_t without = time_view(&c, 2, 0, 0);
        glog_line(&glog, clock_ms(), "pond-like, under the sea, %s: game %u.%u ms, without its plants %u.%u", SEA[v].what, MS(with), MS(without));
    }
    glog_flush(&glog);
}

/* What moves (2.6): a yard with nothing in it, then a stream of 40 cells, the same as whole blocks, and 24 loose
 * blocks in the air. */
static uint32_t moving_view(const Camera *c, const RFall *falls, int n)
{
    static RBox boxes[CARTS_BOXES];
    uint32_t a = 0;
    for (int f = 0; f <= 2 * FRAMES; f++) {
        if (f == 1)
            a = clock_us();
        render_set_falls(falls, n);
        render_set_boxes(boxes, carts_boxes(&game, c, boxes, CARTS_BOXES));
        render_world(fb, &game.world, c, 2, -1);
    }
    a = (clock_us() - a) / (2 * FRAMES);
    lcd_blit(fb, SCR_320x240_565);
    return a;
}

static void moving(void)
{
    if (esc())
        return;
    message("BENCHMARK", "WHAT MOVES");
    game_free(&game);
    if (game_init(&game, SEED, MODE_CREATIVE))
        return;
    game.clock_off = 1;
    World *const w = &game.world;
    const int x0 = FLOOR(game.player.x), y0 = FLOOR(game.player.y), z0 = FLOOR(game.player.z);
    far_update(&game.far, w, x0, z0, FAR_ALL);
    for (int x = -9; x <= 9; x++)
        for (int z = -2; z <= 16; z++)
            for (int y = -2; y < 9; y++)
                world_edit(w, x0 + x, y0 + y, z0 + z, y < -1 ? B_DIRT : y < 0 ? B_GRASS : B_AIR);
    render_set_far(&game.far);
    const Camera c = look(FIX(x0) + FIX_ONE / 2, FIX(y0), FIX(z0) + FIX_ONE / 2, 0, -14);
    for (int f = 0; f < 40; f++)
        render_world(fb, w, &c, 2, -1);
    const uint32_t rest = moving_view(&c, 0, 0);
    uint32_t stream[2];
    int drawn = 0;
    for (int whole = 1; whole >= 0; whole--) {
        for (int z = 0; z < 8; z++)
            for (int x = -2; x <= 2; x++)
                world_edit(w, x0 + x, y0, z0 + 3 + z, whole ? B_WATER : S_FLOW + clampi(6 - z + (x < 0 ? x : -x), 0, 6));
        stream[whole] = moving_view(&c, 0, 0), drawn = render_shapes_drawn;
    }
    glog_line(&glog, clock_ms(), "what moves: a yard %u.%u ms, a stream of 40 cells in it %u.%u ms (%d drawn), as whole blocks %u.%u ms",
              MS(rest), MS(stream[0]), drawn, MS(stream[1]));
    for (int z = 0; z < 8; z++)
        for (int x = -2; x <= 2; x++)
            world_edit(w, x0 + x, y0, z0 + 3 + z, B_AIR);
    static RFall falls[24];
    static const uint8_t OF[4] = {B_SAND, B_GRAVEL, B_RED_SAND, B_ASH_SAND};
    for (int i = 0; i < 24; i++)
        falls[i] = (RFall){FIX(x0 - 3 + i % 6), FIX(y0 + i / 6) + FIX_ONE / 3 * (i % 3), FIX(z0 + 4 + i * 5 % 9), OF[i % 4], 0};
    const uint32_t some = moving_view(&c, falls, 6), many = moving_view(&c, falls, 24);
    glog_line(&glog, clock_ms(), "what moves: 6 loose blocks in the air %u.%u ms, 24 %u.%u ms (%d drawn)", MS(some), MS(many), render_shapes_drawn);
    /* three carts on a ring of rails, one of them on a slope; then all of it at once */
    for (int k = 0; k < 24; k++) {
        const int x = k < 7 ? k - 3 : k < 12 ? 3 : k < 19 ? 15 - k : -3, z = k < 7 ? 3 : k < 12 ? k - 3 : k < 19 ? 9 : 27 - k;
        world_edit(w, x0 + x, y0, z0 + z, S_RAIL), rails_join(w, x0 + x, y0, z0 + z);
    }
    const uint32_t rails = moving_view(&c, 0, 0);
    for (int i = 0; i < 3; i++)
        carts_put(&game.carts, w->realm, FIX(x0 + (i == 2 ? 3 : 2 * i - 2)) + FIX_ONE / 2, FIX(y0) + FIX_ONE / 16, FIX(z0 + (i == 2 ? 6 : 3)) + FIX_ONE / 2, DEG(90) * (i != 2));
    carts_update(&game, 25);
    const uint32_t carts = moving_view(&c, 0, 0);
    uint32_t goes = clock_us();
    for (int k = 0; k < 200; k++) {
        for (int i = 0; i < 3 && !(k % 40); i++)
            game.carts.c[i].go = FIX(6);
        carts_update(&game, 25);
    }
    goes = (clock_us() - goes) / 200;
    for (int z = 0; z < 8; z++)
        for (int x = -2; x <= 2; x++)
            if (world_get(w, x0 + x, y0, z0 + 3 + z) == B_AIR)
                world_edit(w, x0 + x, y0, z0 + 3 + z, S_FLOW + clampi(6 - z + (x < 0 ? x : -x), 0, 6));
    const uint32_t both = moving_view(&c, falls, 24);
    glog_line(&glog, clock_ms(), "what moves: 24 rails %u.%u ms, with three carts %u.%u ms (they go on in %u us), with a stream and 24 blocks %u.%u ms",
              MS(rails), MS(carts), (unsigned)goes, MS(both));
    carts_reset(&game.carts);
    glog_flush(&glog);
}

/* The World's End (2.7): whole frames of the game, its dragon away, in flight and sitting, breathing. */
#ifdef BENCH_PLAY
#ifdef WATCHES                          /* (stopwatches put in a copy of the game) */
uint32_t watch_us[WATCHES];
extern const char *const WATCH_NAME[WATCHES];
#endif
/* make ... PLAY=1: the whole game as it is played, every frame gone through as the main loop does: the update, the
 * picture and showing it, 40 ms of the game each. `sum` is of all the pictures: two builds that draw the same say the same. */
__attribute__((unused)) static void playing(int alive)             /* with what moves by itself in 3.0 (water, plants, particles), or without: as 2.9 was */
{
    render_waves = render_wind = render_soft = alive, motes_level = 2 * alive;
    glog_line(&glog, clock_ms(), "playing: %s", alive ? "with all that moves" : "water, plants and air still");
    enum { WALK, FOREST, VILLAGE, CAVE, EMBER, RAIN, HIGH, SCENES, SHOTS = 90 };
    static const char *const NAME[SCENES] = {"walking into new land", "a rainforest, looking about", "a village at night, monsters", "a cave",
                                             "the Ember", "rain, dusk", "flying fast, high up"};
    uint32_t all = 0;
    for (int k = 0; k < SCENES && !esc(); k++) {
        message("BENCHMARK", NAME[k]);
        game_free(&game);
        uint32_t t = clock_us();
        if (game_init(&game, SEED, k == HIGH ? MODE_CREATIVE : MODE_SURVIVAL))
            return;
        render_arrived(&game.world);                  /* (as the game does behind its loading screen) */
        game.deeds[0] = game.deeds[1] = ~0u;          /* (no sign of an advancement over the picture) */
        World *const w = &game.world;
        int x = FLOOR(game.player.x), z = FLOOR(game.player.z), y = -1;
        if (k == FOREST)
            x = 192, z = -304;
        else if (k == VILLAGE) {
            const Village *const v = village_near(SEED, 0, 0, 0);
            x = v->x0 + 24, z = v->z0 + 24, game.day_ms = NIGHT_MS + 5000u;
        } else if (k == CAVE)
            x = -152, y = 12, z = 101;
        else if (k == EMBER)
            game_portal(&game), x = FLOOR(game.player.x), z = FLOOR(game.player.z), y = FLOOR(game.player.y);
        else if (k == RAIN)
            game.raining = 1, game.weather_ms = 1000000, game.weather.level = 256, game.day_ms = NIGHT_MS - 60000u;
        if (k != EMBER)
            world_stream(w, x, z, SLOTS * SLOTS);
        if (w->realm == REALM_SURFACE)
            while (far_update(&game.far, w, x, z, 500))
                clock_us();
        if (y < 0)
            y = world_ground(w, x, z) + 1;
        game.player.x = FIX(x) + FIX_ONE / 2, game.player.y = FIX(y), game.player.z = FIX(z) + FIX_ONE / 2, game.player.yaw = DEG(45);
        game.player.pitch = -DEG(8);
        t = clock_us() - t;
        uint32_t up = 0, draw = 0, show = 0, worst = 0, sum = 2166136261u;
        for (int f = -12; f < SHOTS; f++) {
            Input in = {0};
            game.health = HEALTH_MAX, game.food = FOOD_MAX, game.knocked_out = 0;
            if (k == WALK || k == HIGH || k == RAIN) {             /* 5.6 blocks a second, 11 flying */
                game.player.x += FIX(k == HIGH ? 31 : 16) / 100, game.player.z += FIX(k == HIGH ? 31 : 16) / 100;
                const int g = world_ground(w, FLOOR(game.player.x), FLOOR(game.player.z)) + 1;
                game.player.y = k == HIGH ? FIX(58) : FIX(g), game.player.flying = k == HIGH;
            } else {
                in.look_dx = 34;
            }
#ifdef WATCHES
            if (!f)
                memset(watch_us, 0, sizeof watch_us);
#endif
            const uint32_t a = clock_us();
            game_update(&game, &in, 40);
            uint32_t key[GAME_KEYS];
            game_picture_keys(&game, 2, key);
            const uint32_t b = clock_us();
            if (chip_lay_for(render_pieces))
                fb = screen_buffer();
            game_draw(&game, fb, 2);
            const uint32_t c = clock_us();
            screen_show();
            const uint32_t d = clock_us();
            if (f < 0)
                continue;
            up += b - a, draw += c - b, show += d - c, worst = d - a > worst ? d - a : worst;
            for (int i = 0; i < SCREEN_W * SCREEN_H / 2; i += 7)
                sum = (sum ^ ((const uint32_t *)(const void *)fb)[i]) * 16777619u;
        }
        all += (up + draw + show) / SHOTS;
        glog_line(&glog, clock_ms(), "playing: %s: %u.%u ms a frame (worst %u.%u): update %u.%u, picture %u.%u, showing %u.%u; made in %u ms, sum %08x",
                  NAME[k], MS((up + draw + show) / SHOTS), MS(worst), MS(up / SHOTS), MS(draw / SHOTS), MS(show / SHOTS), (unsigned)(t / 1000), (unsigned)sum);
#ifdef WATCHES
        for (int i = 0; i < WATCHES; i++)
            if (watch_us[i] / SHOTS > 40)
                glog_line(&glog, clock_ms(), "  %6u us %s", (unsigned)(watch_us[i] / SHOTS), WATCH_NAME[i]);
#endif
        glog_flush(&glog);
    }
    glog_line(&glog, clock_ms(), "playing: average %u.%u ms a frame", MS(all / SCENES));
}

/* make ... PLAY=2: what 3.0 brought, each by itself, gone through in the same way */
__attribute__((unused)) static void playing_new(void)
{
    enum { PLAIN, COWS, BARE, HORSES, GALLOP, THUNDER, NORTH, BOW, HAMLET, RAIDERS, HOLD, QUARTERS, GATE, HALL, OLDER, FAR_ISLE, FAR_TOWER, FAR_SHIP, BURIED, BURIED_DARK, STREET, DOORWAY, SQUARE, INSIDE, SCENES, SHOTS = 90 };
    const int first = BENCH_PLAY == 7 ? STREET : BENCH_PLAY == 6 ? FAR_ISLE : BENCH_PLAY == 5 ? HAMLET : BENCH_PLAY == 4 ? OLDER : BENCH_PLAY == 3 ? HAMLET : 0, last = BENCH_PLAY == 7 ? SCENES : BENCH_PLAY == 5 ? HOLD : BENCH_PLAY == 6 ? STREET : BENCH_PLAY == 4 ? FAR_ISLE : BENCH_PLAY == 3 ? OLDER : HAMLET;       /* (a minute each) */
    static const char *const NAME[SCENES] = {"a meadow, looking about", "the same with three cows", "the same with three horses", "the same, saddled and in armour", "a gallop into new land", "a thunderstorm by night",
                                             "northern lights", "a rainbow", "a village by day", "the same, eight raiders in view", "the hold's court, six in it", "the hold's quarters",
                                             "the sea temple's gate", "the elder's hall", "the village as it was before 3.0",
                                             "an End city from its gateway", "among its towers", "on the ship's deck", "the buried city", "the same, dark, the hunter near",
                                             "down a village's street", "before a door there", "on its square", "inside a house"};
    for (int at = first - (BENCH_PLAY == 7); at < last && !esc(); at++) {      /* (7: the villages, the usual spot in one first) */
        const int k = at < first ? HAMLET : at;
        message("BENCHMARK", NAME[k]);
        game_free(&game);
        if (game_init(&game, SEED, MODE_SURVIVAL))
            return;
        render_arrived(&game.world);
        game.deeds[0] = game.deeds[1] = ~0u;
        World *const w = &game.world;
        int x = FLOOR(game.player.x), z = FLOOR(game.player.z);
        for (int i = 0, found = 0; i < 6400 && !found && k == NORTH; i++) {
            const int cx = (i % 80 - 40) * 40, cz = (i / 80 - 40) * 40;
            if (worldgen_region(SEED, cx, cz) == REGION_COLD && worldgen_region(SEED, cx + 16, cz + 16) == REGION_COLD)
                x = cx, z = cz, found = 1;
        }
        game.day_ms = k == THUNDER || k == NORTH ? NIGHT_MS + 60000u : k == BOW ? 70000u : 300000u;
        int y = -1;
        if (k == OLDER)
            worldgen_set_land(LAND_DEEP), worldgen_at(w, SEED, x, z);
        if (k == HAMLET || k == RAIDERS || k == OLDER) {
            const Village *const v = village_near(SEED, 0, 0, 0);
            x = v->x0 + 24, z = v->z0 + 24;
        } else if (k == HOLD || k == QUARTERS) {
            int mx = 0, mz = 0;
            for (int i = 0, found = 0; i < 400 && !found; i++) {
                int fx, fz;
                worldgen_fortress(SEED, i % 20 - 10, i / 20 - 10, &fx, &fz);
                found = worldgen_ember_place(SEED, fx, fz, &mx, &mz) == EMBER_HOLD;
            }
            world_to_realm(w, REALM_EMBER), render_set_realm(REALM_EMBER);
            x = mx + (k == HOLD ? 0 : 14), z = mz + (k == HOLD ? -12 : 14), y = 23;
            worldgen_at(w, SEED, x, z);
        } else if (k == GATE || k == HALL) {
            int mx = 0, mz = 0;
            worldgen_temple_near(SEED, 0, 0, &mx, &mz);
            x = mx, z = k == GATE ? mz - 21 : mz, y = TEMPLE_FLOOR + (k == GATE ? 3 : 7);
            fx_add(&game.fx, FX_GILLS, 1, 10000000);
        }
        if (k >= FAR_ISLE && k <= FAR_SHIP) {
            City c;
            worldgen_city_nearest(SEED, &c);
            world_to_realm(w, REALM_END), render_set_realm(REALM_END), game.dragon.beaten = 1, game.dragon.hp = 0;
            city_spot(&c, k == FAR_SHIP ? -17 : 0, k == FAR_ISLE ? -17 : k == FAR_TOWER ? 14 : 20, &x, &z), y = c.y + (k == FAR_SHIP ? 12 : k == FAR_TOWER ? 6 : 0);
            worldgen_at(w, SEED, x, z);
        } else if (k >= STREET) {
            const Village *const v = village_near(SEED, 0, 0, 0);
            int lx, lz;
            if (k == STREET || k == SQUARE)
                village_spot(v, VILLAGE_PLOTS + (k == SQUARE ? 0 : 5), &x, &z, &lx, &lz);
            else
                for (int i = 0; i < VILLAGE_PLOTS && !(k == INSIDE ? village_indoors(v, i, &x, &z) : village_door(v, i, &x, &z)); i++)
                    ;
            y = v->y + 1;
        } else if (k >= BURIED) {
            for (int i = 0, found = 0; i < 10000 && !found; i++) {
                const int cx = (i % 100 - 50) * 20, cz = (i / 100 - 50) * 20;
                if (worldgen_under_place(SEED, cx, -38, cz) == LOOT_CITY)
                    x = cx, z = cz, found = 1;
            }
            world_to_realm(w, REALM_DEEPS), render_set_realm(REALM_DEEPS), y = DEEP_UP - 37;
            worldgen_at(w, SEED, x, z);
        }
        world_stream(w, x, z, SLOTS * SLOTS);
        while (w->realm == REALM_SURFACE && far_update(&game.far, w, x, z, 500))
            clock_us();
        player_place(&game.player, w, FIX(x) + FIX_ONE / 2, FIX(y < 0 ? world_ground(w, x, z) + 1 : y), FIX(z) + FIX_ONE / 2);
        game.player.yaw = k > BOW ? 0 : DEG(k == BOW ? 270 : 45), game.player.pitch = k == NORTH || k == BOW ? DEG(6) : -DEG(8);
        animals_reset(&game.animals, 7);
        if (k == THUNDER)
            game.raining = 2, game.weather_ms = 1000000, game.weather.level = 256, game.storm.level = 256;
        for (int i = 0; i < 3 && k > PLAIN && k <= HORSES; i++) {
            const int hx = x + 4 + i, hz = z + 6 - i, at = animals_put(&game.animals, k == COWS ? A_COW : A_HORSE, FIX(hx), FIX(world_ground(w, hx, hz) + 1), FIX(hz), DEG(100 * i));
            Animal *const a = &game.animals.a[at];
            a->look = k == COWS ? 0 : (uint8_t)(3 * i + 7 * (i % 3)), a->saddle = k == HORSES, a->clad = k == HORSES ? (uint8_t)i : 0, a->hp = 20;
        }
        if (k == GALLOP) {
            const int at = animals_put(&game.animals, A_HORSE, game.player.x, game.player.y, game.player.z, DEG(45));
            const char *say;
            Animal *const a = &game.animals.a[at];
            a->tame = a->saddle = a->kept = 1, a->pace = 120, a->leap = 40, a->hp = a->whole = 25;
            horse_use(&game, at, 0, &say);
        }
        static const uint8_t THEM[][8] = {{F_RAIDER, F_RAIDER, F_RAIDER, F_AXER, F_AXER, F_CALLER, F_WITCH, F_RAM}, {F_TUSKER, F_TUSKER, F_TUSKER, F_BRUTE, F_BOAR, F_BOAR}};
        for (int i = 0; i < (k == RAIDERS ? 8 : k == HOLD ? 6 : 0); i++) {
            const int fx = x - 5 + 3 * (i % 4), fz = z + 7 + 4 * (i / 4), at = foes_put(&game.foes, THEM[k == HOLD][i], FIX(fx), y < 0 ? FIX(world_ground(w, fx, fz) + 1) : FIX(y), FIX(fz), DEG(180));
            game.foes.f[at].band = 1;
        }
        if (k == BURIED_DARK)
            foes_wake(&game.foes, foes_put(&game.foes, F_STONEGRIM, FIX(x + 5), FIX(y), FIX(z + 7), DEG(200))), game.dark = RENDER_DARKS, game.dark_ms = 1000000;
        uint32_t up = 0, draw = 0, show = 0, worst = 0, slow = 0;
        const fix x0 = game.player.x, z0 = game.player.z;
        for (int f = -12; f < SHOTS; f++) {
            Input in = {0};
            game.health = HEALTH_MAX, game.food = FOOD_MAX, game.knocked_out = 0, game.animals.spawn_ms = game.foes.spawn_ms = -100000;
            if (k == GALLOP) {
                Animal *const a = &game.animals.a[game.horse.riding >= 0 ? game.horse.riding : 0];
                in.move_z = 1, game.horse.gallop = 1, a->hp = 25;
                const int g = world_ground(w, FLOOR(a->x + fsin(a->yaw)), FLOOR(a->z + fcos(a->yaw))) + 1;     /* (over whatever is in the way) */
                if (FIX(g) > a->y)
                    a->y = FIX(g), game.horse.vy = 0;
                game.horse.speed = game.horse.speed < FIX(12) && f > -8 ? FIX(12) : game.horse.speed;
            } else {
                in.move_z = k == STREET && f > 40;
                in.look_dx = k == NORTH || k == BOW ? f & 8 ? 12 : -12 : k <= HORSES ? f & 32 ? 6 : -6 : 34;
            }
            if (k == GATE || k == HALL || k == FAR_SHIP || k == FAR_TOWER)
                game.player.y = FIX(y), game.player.vy = 0;
            if (k == NORTH)
                game.storm.north = 256;
            if (k == BOW)
                game.storm.bow_ms = 30000;
            if (k == THUNDER && f % 20 == 5)
                storm_strike(&game, FLOOR(game.player.x) + 14, FLOOR(game.player.z) + 9);
#ifdef WATCHES
            if (!f)
                memset(watch_us, 0, sizeof watch_us);
#endif
            const uint32_t a = clock_us();
            game_update(&game, &in, 40);
            uint32_t key[GAME_KEYS];
            game_picture_keys(&game, 2, key);
            const uint32_t b = clock_us();
            if (chip_lay_for(render_pieces))
                fb = screen_buffer();
            game_draw(&game, fb, 2);
            const uint32_t c = clock_us();
            screen_show();
            const uint32_t d = clock_us();
            if (f < 0)
                continue;
            up += b - a, draw += c - b, show += d - c, worst = d - a > worst ? d - a : worst, slow += d - a > 50000u;
        }
        glog_line(&glog, clock_ms(), "new: %s: %u.%u ms a frame (worst %u.%u, %u over 50): update %u.%u, picture %u.%u; %d blocks on", NAME[k], MS((up + draw + show) / SHOTS),
                  MS(worst), (unsigned)slow, MS(up / SHOTS), MS(draw / SHOTS), FLOOR(game.player.x - x0 + game.player.z - z0));
#ifdef WATCHES
        for (int i = 0; i < WATCHES; i++)
            if (watch_us[i] / SHOTS > 40)
                glog_line(&glog, clock_ms(), "  %6u us %s", (unsigned)(watch_us[i] / SHOTS), WATCH_NAME[i]);
#endif
        glog_flush(&glog);
    }
}
#if BENCH_PLAY >= 8
/* make ... PLAY=8: what 3.1 brought (bench_scenes.h); PLAY=9: 3.2 (bench_wilds.h) */
#define BENCH_TAG (BENCH_PLAY == 9 ? "3.2: " : "3.1: ")
static void playing_trove(void)
{
    enum { SHOTS = 90 };
    for (int k = 0; k < NEW_SCENES && !esc(); k++) {
        message("BENCHMARK", NEW_NAME[k]);
        game_free(&game);
        if (game_init(&game, SEED, MODE_SURVIVAL))
            return;
        render_arrived(&game.world);
        game.deeds[0] = game.deeds[1] = ~0u;
        if (!new_scene(&game, k, SEED)) {
            glog_line(&glog, clock_ms(), "%s%s: none found", BENCH_TAG, NEW_NAME[k]);
            continue;
        }
        uint32_t up = 0, draw = 0, show = 0, worst = 0, slow = 0;
        for (int f = -12; f < SHOTS; f++) {
            Input in = {0};
            new_hold(&game, k, f, &in);
            const uint32_t a = clock_us();
            game_update(&game, &in, 40);
            uint32_t key[GAME_KEYS];
            game_picture_keys(&game, 2, key);
            const uint32_t b = clock_us();
            if (chip_lay_for(render_pieces))
                fb = screen_buffer();
            game_draw(&game, fb, 2);
            const uint32_t c = clock_us();
            screen_show();
            const uint32_t d = clock_us();
            if (f >= 0)
                up += b - a, draw += c - b, show += d - c, worst = d - a > worst ? d - a : worst, slow += d - a > 50000u;
        }
        glog_line(&glog, clock_ms(), "%s%s: %u.%u ms a frame (worst %u.%u, %u over 50): update %u.%u, picture %u.%u", BENCH_TAG, NEW_NAME[k], MS((up + draw + show) / SHOTS),
                  MS(worst), (unsigned)slow, MS(up / SHOTS), MS(draw / SHOTS));
        glog_flush(&glog);
    }
}
#endif
#endif

static void worlds_end(void)
{
    static const Input none;
    static const struct { const char *name; int x, y, z, yaw, pitch, at; } SEE[] = {
        {"over the island", -36, 34, 0, 90, -12, 0}, {"the fountain from the ground", 12, 0, 9, 233, 4, 0}, {"the dragon in flight", -8, 0, 4, 0, 28, 1},
        {"the dragon close, breathing", 7, 0, 1, 262, 6, 2}};
    if (esc())
        return;
    message("BENCHMARK", "THE WORLD'S END");
    game_free(&game);
    if (game_init(&game, SEED, MODE_CREATIVE))
        return;
    game.clock_off = 1;
    World *const w = &game.world;
    const uint32_t t = clock_us();
    world_to_realm(w, REALM_DEEPS), game_gate(&game);
    const uint32_t made = clock_us() - t;
    Dragon *const d = &game.dragon;
    for (int k = 0; k < (int)(sizeof SEE / sizeof *SEE) && !esc(); k++) {
        int y = SEE[k].y;
        for (y = y ? y : WORLD_H - 1; !SEE[k].y && y > 1 && !block_solid(world_get(w, SEE[k].x, y - 1, SEE[k].z)); y--)
            ;
        player_place(&game.player, w, FIX(SEE[k].x) + FIX_ONE / 2, FIX(y), FIX(SEE[k].z) + FIX_ONE / 2);
        game.player.yaw = DEG(SEE[k].yaw), game.player.pitch = DEG(SEE[k].pitch), game.player.flying = 1;
        uint32_t a = 0, thinks = 0;
        for (int f = 0; f <= 2 * FRAMES; f++) {
            if (f == 1)
                a = clock_us(), thinks = 0;
            /* it is held where it is seen */
            d->hp = DRAGON_HP / 2, d->beaten = 0, d->broken = 0, d->ms = 9000;
            if (SEE[k].at == 0)
                d->mode = D_CIRCLE, d->x = FIX(-90), d->z = FIX(90), d->y = FIX(45);
            else if (SEE[k].at == 1)
                d->mode = D_CIRCLE, d->x = FIX(-9), d->z = FIX(12), d->y = FIX(y + 6), d->yaw = DEG(80);
            else
                d->mode = D_PERCH, d->x = d->z = FIX_ONE / 2, d->y = FIX(END_FLOOR + 5), d->yaw = DEG(90), d->breath_ms = 1500;
            const uint32_t b = clock_us();
            game_update(&game, &none, 33);
            thinks += clock_us() - b;
            if (chip_lay_for(render_pieces))
                fb = screen_buffer();
            game_draw(&game, fb, 2);
        }
        a = (clock_us() - a) / (2 * FRAMES);
        lcd_blit(fb, SCR_320x240_565);
        glog_line(&glog, clock_ms(), "what moves: the World's End, %s: %u.%u ms a frame, %u.%u of it thinking", SEE[k].name, MS(a), MS(thinks / (2 * FRAMES)));
        glog_flush(&glog);
    }
    glog_line(&glog, clock_ms(), "what moves: the World's End made in %u ms", (unsigned)(made / 1000));
}

static void hollow_trip(const Player *start)
{
    /* the Netherglow: the trip (the window made again there, the cave table relit), two views */
    message("BENCHMARK", "THE HOLLOW");
    {
        game.player = *start;
        const uint32_t a = clock_us();
        game_travel(&game);
        const uint32_t trip = clock_us() - a;
        const Player at = game.player;
        Camera c = game_camera(&game);
        uint32_t first = clock_us();       /* builds the cave table if it isn't (1c) */
        render_world(fb, &game.world, &c, 2, -1);
        first = clock_us() - first;
        c = look(at.x, at.y, at.z, 30, -5);
        const uint32_t v1 = time_view(&c, 2, 0, 0);
        c = look(at.x, at.y, at.z, 200, -8);
        const uint32_t v2 = time_view(&c, 2, 0, 0);
        glog_line(&glog, clock_ms(), "the Netherglow: trip %u ms, first frame there %u ms; at %d %d %d "
                  "facing 30 %u.%u ms, facing 200 %u.%u ms", (unsigned)(trip / 1000),
                  (unsigned)(first / 1000), FLOOR(at.x), FLOOR(at.y), FLOOR(at.z), MS(v1), MS(v2));
    }
}

static void arrivals(void)
{
    game_free(&game);
    if (game_init(&game, 605544043u, MODE_CREATIVE))
        return;
    game.clock_off = 1;
    /* ---- the Netherglow and the Ember, where you arrive ---- */
    for (int which = 0; which < 2 && !esc(); which++) {
        message("BENCHMARK", which ? "THE EMBER" : "THE NETHERGLOW");
        if (game.world.realm != REALM_SURFACE)
            game_travel(&game);
        const uint32_t a = clock_us();
        which ? game_portal(&game) : game_travel(&game);
        const uint32_t made = clock_us() - a;
        uint32_t ms[4], sum = 0;
        for (int v = 0; v < 4; v++) {
            game.player.yaw = DEG(45 + 90 * v) & ANGLE_MASK, game.player.pitch = DEG(-10);
            const Camera c = game_camera(&game);
            sum += ms[v] = time_view(&c, 2, 0, 0);
        }
        glog_line(&glog, clock_ms(), "%s: made in %u ms; drawing %u.%u %u.%u %u.%u %u.%u ms, average %u.%u",
                  which ? "the Ember" : "the Netherglow", (unsigned)(made / 1000), MS(ms[0]), MS(ms[1]), MS(ms[2]), MS(ms[3]), MS(sum / 4));
        glog_flush(&glog);
    }
}

int main(int argc, char **argv)
{
    clock_start();
    open_log(argc > 0 ? argv[0] : 0);
    glog_line(&glog, 0, "Terrane benchmark %s, built %s %s", TERRANE_BUILD, __DATE__, __TIME__);
    glog_line(&glog, 0, "calculator: hwtype %d%s", hwtype(), is_cx2 ? " (CX II)" : "");
    if (!lcd_init(SCR_320x240_565)) {
        glog_close(&glog, 0, "the screen wouldn't start");
        return 1;
    }
    message("BENCHMARK", "TIMING THE CLOCK");
    clock_setup(&glog);
    if (!clock_has_timer()) {
        glog_line(&glog, 0, "no frame clock: nothing to measure with");
        finish("no frame clock");
        return 1;
    }
    message("BENCHMARK", "MAKING THE WORLD");
    world_lay_from = render_place();
    uint32_t t_world = clock_us();
    {
        const unsigned piece = memory_piece(), all = memory_left();
        glog_line(&glog, clock_ms(), "memory: %u KB to be had before the world, the largest piece %u KB (%u after looking)",
                  all, piece, memory_piece());
    }
    memory_pieces("before the world");
    void *const held = malloc(WORLD_VOLUME + CACHE_WAY);    /* (the world's place, as in the game) */
    game_at = calloc(1, sizeof *game_at);
    const int no_room = render_room() || !game_at;
    memory_pieces(no_room ? "NO ROOM for the renderer" : held ? "the world's place held" : "NO PLACE for the world");
    free(held);
    if (no_room || game_init(&game, SEED, MODE_CREATIVE)) {
        finish("not enough memory");
        return 1;
    }
#ifdef BENCH_MEM                         /* only: is there room for the world? */
    static volatile int only = 1;        /* (volatile: the program must stay as big as the whole benchmark) */
    if (only) {
        glog_line(&glog, clock_ms(), "memory: %u KB left with the world made, the largest piece %u KB", memory_left(), memory_piece());
        finish("done");
        return 0;
    }
#endif
    t_world = clock_us() - t_world;
    speed_check("at the start");
    onchip_check("at the start");
    memory_check();
    glog_line(&glog, clock_ms(), "memory: %u KB left with the world made", memory_left());
    {   /* start-up, as Continue or New world: the world, the tables, the first frame */
        uint32_t t_tables = clock_us();
        render_init();
        t_tables = clock_us() - t_tables;
        const Camera c0 = game_camera(&game);
        uint32_t t_first = clock_us();
        render_world(fb, &game.world, &c0, 2, -1);
        t_first = clock_us() - t_first;
        glog_line(&glog, clock_ms(), "start-up: world %u ms (%u chunks), light tables %u ms, "
                  "first frame %u.%u ms", (unsigned)(t_world / 1000), (unsigned)game.world.chunks_made,
                  (unsigned)(t_tables / 1000), MS(t_first));
    }
    {   /* the far land (far.h), all of it at once here (the game makes it over its first
         * few seconds); every view from here on draws it */
        const uint32_t a = clock_us();
        /* (a piece at a time: the clock must be read before its timer goes round, 2 s) */
        while (far_update(&game.far, &game.world, FLOOR(game.player.x), FLOOR(game.player.z), 500))
            clock_us();
        glog_line(&glog, clock_ms(), "far land: %u cells made in %u ms", game.far.made,
                  (unsigned)((clock_us() - a) / 1000));
        render_set_far(&game.far);
        /* and the shadows, mid morning */
        const uint32_t b = clock_us();
        light_update(&game.light, &game.world, FLOOR(game.player.x), FLOOR(game.player.z), DEG(45), 16);
        glog_line(&glog, clock_ms(), "shadows: 16 strips made in %u us", (unsigned)(clock_us() - b));
        render_set_light(&game.light, 12);
    }
    glog_line(&glog, clock_ms(), "view %d blocks, half detail, rays fly over %d x %d patches, "
              "%d frames per view and renderer, %d rounds", VIEW_MOVE, 1 << FINEST_LOG,
              1 << FINEST_LOG, FRAMES, ROUNDS);

    uint32_t t0 = clock_us();
    for (int i = 0; i < 10; i++)
        lcd_blit(fb, SCR_320x240_565);
    glog_line(&glog, clock_ms(), "copying to the screen: %u us", (unsigned)((clock_us() - t0) / 10));
    {
        const Camera c1 = game_camera(&game);
        screen_trial(&c1);
        onchip_trial(&c1);
#ifdef BENCH_LAYOUT
        as_game(1);
        layout_trial();
        as_game(0);
        finish("done");
        return 0;
#endif
#ifdef BENCH_CAVES
        caves_trial();
        finish("done");
        return 0;
#endif
#ifndef BENCH_QUICK
        slide_trial();
#endif
    }

    const Player start = game.player;
#ifdef BENCH_MOVING                        /* make ... MOVING=1: only what moves */
    worlds_end();
    moving();
    finish("done");
    return 0;
#endif
#ifdef BENCH_PLAY
#if BENCH_PLAY >= 2
    as_game(1);
#if BENCH_PLAY >= 8
    playing_trove();
#else
    playing_new();
#endif
    as_game(0);
#else
    as_game(1);
    playing(0);
    playing(1);
    as_game(0);
#endif
    finish("done");
    return 0;
#endif
#ifdef BENCH_PONDS                         /* make ... PONDS=1: only the ponds and the Netherglow, in about 25 s */
    hollow_trip(&start);
    ponds();
    seas();
    arrivals();
    finish("done");
    return 0;
#endif
    uint64_t total_us[NRENDERERS] = {0};
    uint32_t worst_us[NRENDERERS] = {0};
    int mismatches = 0;
    for (int round = 0; round < ROUNDS; round++)
        for (int v = 0; v < NVIEWS; v++) {
            game.player = start;
            game.player.yaw = DEG(VIEWS[v].yaw) & ANGLE_MASK;
            game.player.pitch = DEG(VIEWS[v].pitch);
            game.player.y += FIX(VIEWS[v].up);
            const Camera cam = game_camera(&game);
            uint32_t ms[NRENDERERS], sum0 = 0;
            unsigned differ[NRENDERERS] = {0};
            int same = 1;
            for (int r = 0; r < NRENDERERS; r++) {
                if (isKeyPressed(KEY_NSPIRE_ESC)) {
                    finish("esc pressed");
                    return 0;
                }
                RENDERERS[r].draw(fb, &game.world, &cam, 2, -1);  /* warm the caches */
                uint32_t a = clock_us();
                for (int f = 0; f < FRAMES; f++)
                    RENDERERS[r].draw(fb, &game.world, &cam, 2, -1);
                uint32_t us = (clock_us() - a) / FRAMES;
                total_us[r] += us;
                if (us > worst_us[r])
                    worst_us[r] = us;
                ms[r] = us;
                uint32_t s = picture_sum();
                if (r == 0)
                    sum0 = s, memcpy(fb_game, fb, sizeof fb_game);
                else if (RENDERERS[r].name[0] == '~')
                    differ[r] = pixels_differing();
                else if (s != sum0)
                    same = 0;
                lcd_blit(fb, SCR_320x240_565);
            }
            mismatches += !same;
            char line[160];
            int n = 0;
            for (int r = 0; r < NRENDERERS; r++)
                n += sprintf(line + n, differ[r] ? "%s%s %u.%u ms (%u px differ)" : "%s%s %u.%u ms",
                             r ? ", " : "", RENDERERS[r].name, (unsigned)(ms[r] / 1000),
                             (unsigned)(ms[r] % 1000 / 100), differ[r]);
            glog_line(&glog, clock_ms(), "round %d, %s facing %d, %s %d: %s%s", round + 1,
                      VIEWS[v].up ? "18 up," : "spawn,", VIEWS[v].yaw,
                      VIEWS[v].pitch < 0 ? "down" : VIEWS[v].pitch ? "up" : "level",
                      VIEWS[v].pitch < 0 ? -VIEWS[v].pitch : VIEWS[v].pitch, line,
                      same ? "" : "  PICTURES DIFFER");
            glog_flush(&glog);
        }
    for (int r = 0; r < NRENDERERS; r++) {
        uint32_t avg = (uint32_t)(total_us[r] / (NVIEWS * ROUNDS));
        glog_line(&glog, clock_ms(), "%s: average %u.%u ms drawing, worst view %u.%u ms",
                  RENDERERS[r].name, (unsigned)(avg / 1000), (unsigned)(avg % 1000 / 100),
                  (unsigned)(worst_us[r] / 1000), (unsigned)(worst_us[r] % 1000 / 100));
    }
    glog_line(&glog, clock_ms(), "pictures: %s", mismatches ? "SOME DIFFER" : "all the same");

#ifdef BENCH_QUICK                     /* (only the views round the spawn: about 20 s) */
    finish("done");
    return 0;
#endif

    /* the biome tour */
    uint32_t tour_worst = 0, tour_total = 0, var_total = 0, var_worst = 0;
    unsigned var_differ = 0;
    (void)var_total, (void)var_worst, (void)var_differ;
    for (int b = 0; b < REGIONS; b++) {
        message("BENCHMARK", worldgen_region_name(b));
        const int x = TOUR[b].x, z = TOUR[b].z;
        const uint32_t made0 = game.world.chunks_made, a = clock_us();
        world_stream(&game.world, x, z, SLOTS * SLOTS);
        const uint32_t gen_us = clock_us() - a, made = game.world.chunks_made - made0;
        far_update(&game.far, &game.world, x, z, FAR_ALL);     /* (not timed) */
        light_update(&game.light, &game.world, x, z, DEG(45), 16);
        int g = world_ground(&game.world, x, z);
        if (g < SEA_LEVEL)
            g = SEA_LEVEL;
        game.player = start;
        game.player.x = FIX(x) + FIX_ONE / 2, game.player.z = FIX(z) + FIX_ONE / 2;
        game.player.y = FIX(g + 1);
        uint32_t ms[4], worst = 0, sum = 0, vms[4], vsum = 0, vworst = 0;
        unsigned vdiffer = 0;
        int vsame = 1;
        (void)vms, (void)vsum, (void)vworst, (void)vdiffer, (void)vsame;
        for (int v = 0; v < 4; v++) {
            if (isKeyPressed(KEY_NSPIRE_ESC)) {
                finish("esc pressed");
                return 0;
            }
            game.player.yaw = DEG(45 + 90 * v) & ANGLE_MASK;
            game.player.pitch = DEG(-10);
            const Camera cam = game_camera(&game);
            render_world(fb, &game.world, &cam, 2, -1);
            uint32_t t = clock_us();
            for (int f = 0; f < FRAMES; f++)
                render_world(fb, &game.world, &cam, 2, -1);
            ms[v] = (clock_us() - t) / FRAMES;
            sum += ms[v];
            worst = ms[v] > worst ? ms[v] : worst;
#ifdef BENCH_VARIANT
            const uint32_t sum_game = picture_sum();
            memcpy(fb_game, fb, sizeof fb_game);
            rw_var(fb, &game.world, &cam, 2, -1);        /* the trial renderer, same view */
            t = clock_us();
            for (int f = 0; f < FRAMES; f++)
                rw_var(fb, &game.world, &cam, 2, -1);
            vms[v] = (clock_us() - t) / FRAMES;
            vsum += vms[v];
            vworst = vms[v] > vworst ? vms[v] : vworst;
            if (BENCH_VARIANT[0] == '~')
                vdiffer += pixels_differing();
            else
                vsame &= picture_sum() == sum_game;
#endif
            lcd_blit(fb, SCR_320x240_565);
        }
        tour_total += sum / 4;
        tour_worst = worst > tour_worst ? worst : tour_worst;
        const int here = worldgen_region(SEED, x, z);
        glog_line(&glog, clock_ms(), "%s at %d %d (ground %d)%s: %u chunks in %u ms; "
                  "drawing %u.%u %u.%u %u.%u %u.%u ms, average %u.%u",
                  worldgen_region_name(b), x, z, g, here == b ? "" : "  NOT THIS BIOME",
                  (unsigned)made, (unsigned)(gen_us / 1000),
                  (unsigned)(ms[0] / 1000), (unsigned)(ms[0] % 1000 / 100),
                  (unsigned)(ms[1] / 1000), (unsigned)(ms[1] % 1000 / 100),
                  (unsigned)(ms[2] / 1000), (unsigned)(ms[2] % 1000 / 100),
                  (unsigned)(ms[3] / 1000), (unsigned)(ms[3] % 1000 / 100),
                  (unsigned)(sum / 4 / 1000), (unsigned)(sum / 4 % 1000 / 100));
#ifdef BENCH_VARIANT
        var_total += vsum / 4;
        var_worst = vworst > var_worst ? vworst : var_worst;
        var_differ += vdiffer;
        glog_line(&glog, clock_ms(), "  %s: %u.%u %u.%u %u.%u %u.%u ms, average %u.%u%s",
                  BENCH_VARIANT, MS(vms[0]), MS(vms[1]), MS(vms[2]), MS(vms[3]), MS(vsum / 4),
                  vsame ? "" : "  PICTURES DIFFER");
        if (BENCH_VARIANT[0] == '~')
            glog_line(&glog, clock_ms(), "    %u px differ in the 4 views", vdiffer);
#endif
        glog_flush(&glog);
    }
    glog_line(&glog, clock_ms(), "biomes: average %u.%u ms drawing, worst view %u.%u ms",
              (unsigned)(tour_total / REGIONS / 1000),
              (unsigned)(tour_total / REGIONS % 1000 / 100), (unsigned)(tour_worst / 1000),
              (unsigned)(tour_worst % 1000 / 100));
#ifdef BENCH_VARIANT
    glog_line(&glog, clock_ms(), "biomes, %s: average %u.%u ms drawing, worst view %u.%u ms",
              BENCH_VARIANT, MS(var_total / REGIONS), MS(var_worst));
    if (BENCH_VARIANT[0] == '~')
        glog_line(&glog, clock_ms(), "biomes, %s: %u px differ in %d views (of %d px each)",
                  BENCH_VARIANT, var_differ, 4 * REGIONS, SCREEN_W * SCREEN_H);
#endif
    glog_flush(&glog);

    /* ---- since part C ---- */
    World *w = &game.world;
    const int sx = FLOOR(start.x), sz = FLOOR(start.z);

    /* chunks a frame's share at a time, as when walking: back from the coast to the spawn.
     * Since 1e a frame makes half a chunk, or a whole one within 64 blocks of the player
     * (here the first 81, as the window is moved a long way at once) */
    /* the far land back at the spawn, a frame's share at a time, as the game makes it */
    message("BENCHMARK", "FAR LAND");
    {
        unsigned frames = 0;
        uint32_t worst = 0;
        uint64_t all = 0;
        for (;;) {
            const uint32_t a = clock_us();
            const int made = far_update(&game.far, &game.world, sx, sz, FAR_BUDGET);
            const uint32_t us = clock_us() - a;
            if (!made)
                break;
            frames++, all += us, worst = us > worst ? us : worst;
        }
        glog_line(&glog, clock_ms(), "far land a frame's share (budget %d) at a time, back at "
                  "the spawn: %u frames, average %u.%u ms, worst %u.%u ms", FAR_BUDGET, frames,
                  MS(frames ? (uint32_t)(all / frames) : 0), MS(worst));
    }
    message("BENCHMARK", "WALKING");
    {   /* the land past FAR_KEPT kept from picture to picture (render.c), and walked out to in
         * each: walking 0.15 blocks a frame and looking about, north and south too */
        world_stream(&game.world, sx, sz, SLOTS * SLOTS);
        while (far_update(&game.far, &game.world, sx, sz, 500))
            clock_us();
        light_update(&game.light, &game.world, sx, sz, DEG(45), 16);
        static const struct { int yaw, pitch, up, turn; } WALK[] = {
            {0, -8, 0, 0}, {180, -8, 0, 0}, {45, -8, 0, 1}, {0, -15, 18, 0}, {135, -15, 18, 1}, {225, -15, 18, 4}};
        uint32_t all[2] = {0};
        for (unsigned n = 0; n < sizeof WALK / sizeof WALK[0] && !esc(); n++) {
            uint32_t avg[2], most[2] = {0};
            for (int keep = 0; keep < 2; keep++) {
                render_far_keep = keep;
                uint32_t sum = 0;
                for (int fr = -2; fr < 40; fr++) {
                    Camera c = look(start.x, start.y + FIX(WALK[n].up), start.z,
                                    WALK[n].yaw + (WALK[n].turn * fr & 63), WALK[n].pitch);
                    c.x += fmul(fsin(c.yaw), fr * FIX_ONE * 3 / 20), c.z += fmul(fcos(c.yaw), fr * FIX_ONE * 3 / 20);
                    const uint32_t a = clock_us();
                    render_world(fb, &game.world, &c, 2, -1);
                    const uint32_t us = clock_us() - a;
                    if (fr >= 0)
                        sum += us, most[keep] = us > most[keep] ? us : most[keep];
                }
                avg[keep] = sum / 40, all[keep] += avg[keep];
            }
            glog_line(&glog, clock_ms(), "walking, facing %d, %d, %d up, turning %d: walked out %u.%u ms (worst %u.%u), "
                      "kept %u.%u (worst %u.%u)", WALK[n].yaw, WALK[n].pitch, WALK[n].up, WALK[n].turn, MS(avg[0]),
                      MS(most[0]), MS(avg[1]), MS(most[1]));
        }
        render_far_keep = 1;
        glog_line(&glog, clock_ms(), "walking: average walked out %u.%u ms, kept %u.%u ms", MS(all[0] / 6), MS(all[1] / 6));
    }
    {   /* the spawn views with the shadows and without, in this same build */
        uint32_t t[2] = {0};
        for (int v = 0; v < NVIEWS && !esc(); v++) {
            const Camera c = look(start.x, start.y + FIX(VIEWS[v].up), start.z, VIEWS[v].yaw, VIEWS[v].pitch);
            for (int on = 0; on < 2; on++) {
                render_set_light(&game.light, on ? 12 : 0);
                render_world(fb, &game.world, &c, 2, -1);
                const uint32_t a = clock_us();
                for (int f = 0; f < 4; f++)
                    render_world(fb, &game.world, &c, 2, -1);
                t[on] += (clock_us() - a) / 4;
            }
        }
        glog_line(&glog, clock_ms(), "shadows at the spawn: without %u.%u, with %u.%u ms", MS(t[0] / NVIEWS), MS(t[1] / NVIEWS));
    }
    message("BENCHMARK", "LAMPLIGHT");
    {   /* a village by night: its light made, then drawn with it and without */
        const Village *const v = village_near(game.world.seed, 0, 0, 0);
        const int x = v ? v->x0 + 24 : sx, z = v ? v->z0 + 24 : sz;
        world_stream(&game.world, x, z, SLOTS * SLOTS);
        render_set_far(0);
        uint32_t frames = 0, worst = 0, t[2] = {0};
        uint64_t all = 0;
        lamps_reset(&game.lamps);
        for (int more = 1; more && frames < 3000 && !esc(); frames++) {
            const uint32_t a = clock_us();
            more = lamps_update(&game.lamps, &game.world, x, z, LAMP_BUDGET);
            const uint32_t us = clock_us() - a;
            all += us, worst = us > worst ? us : worst;
        }
        glog_line(&glog, clock_ms(), "lamplight round a village: %u frames, %u us in all, worst %u.%u ms; memory %s",
                  (unsigned)frames, (unsigned)all, MS(worst), game.lamps.cell ? "had" : "NOT had");
        uint32_t put = 0;
        for (int k = 0; k < 8; k++) {
            world_set(&game.world, x + 3, world_ground(&game.world, x + 3, z) + (k & 1 ? 0 : 1), z, k & 1 ? B_AIR : B_LANTERN);
            const uint32_t a = clock_us();
            lamps_update(&game.lamps, &game.world, x, z, LAMP_BUDGET);
            const uint32_t us = clock_us() - a;
            put = us > put ? us : put;
        }
        render_set_day(0, DEG(270), 1);
        render_day_now();
        render_set_light(0, 0);
        for (int y = 0; y < 4 && !esc(); y++) {
            const Camera c = look(FIX(x), FIX(world_ground(&game.world, x, z) + 1) + P_EYE, FIX(z), 45 + 90 * y, -8);
            for (int on = 0; on < 2; on++) {
                render_set_lamps(on ? &game.lamps : 0);
                render_world(fb, &game.world, &c, 2, -1);
                const uint32_t a = clock_us();
                for (int f = 0; f < 4; f++)
                    render_world(fb, &game.world, &c, 2, -1);
                t[on] += (clock_us() - a) / 4;
            }
        }
        glog_line(&glog, clock_ms(), "a lantern put up or taken down: at most %u.%u ms; the village by night: without lamplight %u.%u, "
                  "with %u.%u ms", MS(put), MS(t[0] / 4), MS(t[1] / 4));
        render_set_lamps(0);
        render_set_day(RENDER_LIGHTS - 1, DEG(90), 0);
        render_day_now();
        render_set_far(&game.far);
        world_stream(&game.world, x + 400, z, SLOTS * SLOTS);
    }
    message("BENCHMARK", "CHUNKS ONE AT A TIME");
    {
        uint32_t whole = 0, halves = 0, worst_whole = 0, worst_half = 0;
        uint64_t t_whole = 0, t_half = 0;
        for (;;) {
            const uint32_t made0 = w->chunks_made;
            const int busy0 = world_stream_busy(w);
            const uint32_t a = clock_us();
            world_stream(w, sx, sz, 1);
            const uint32_t us = clock_us() - a;
            const int busy = world_stream_busy(w);
            if (w->chunks_made == made0 && !busy)
                break;
            if (busy0 || busy)
                halves++, t_half += us, worst_half = us > worst_half ? us : worst_half;
            else
                whole++, t_whole += us, worst_whole = us > worst_whole ? us : worst_whole;
            if (esc()) {
                finish("esc pressed");
                return 0;
            }
        }
        glog_line(&glog, clock_ms(), "chunks one at a time: %u whole (near), average %u.%u ms, "
                  "worst %u.%u ms; %u halves (%u chunks), average %u.%u ms, worst %u.%u ms",
                  (unsigned)whole, MS(whole ? (uint32_t)(t_whole / whole) : 0), MS(worst_whole),
                  (unsigned)halves, (unsigned)(halves / 2),
                  MS(halves ? (uint32_t)(t_half / halves) : 0), MS(worst_half));
    }

    /* night: a light change (all 12 bands at once), then views with the stars out */
    /* the far land's share of drawing, in this same build: the spawn views drawn without
     * it, with only its look for the sky, and whole */
    message("BENCHMARK", "FAR LAND'S SHARE");
    {
        uint32_t t[4] = {0};
        /* the maps whole: the finest one reads the chunks made since */
        far_update(&game.far, &game.world, FLOOR(start.x), FLOOR(start.z), FAR_ALL);
        for (int v = 0; v < NVIEWS && !esc(); v++) {
            const Camera c = look(start.x, start.y + FIX(VIEWS[v].up), start.z, VIEWS[v].yaw,
                                  VIEWS[v].pitch);
            uint32_t us[4];
            for (int part = 0; part < 4; part++) {
                render_set_far(part == 0 ? 0 : &game.far);
                render_far_part = part == 3 ? 0 : part;
                us[part] = time_view(&c, 2, 0, 0);
                t[part] += us[part];
            }
            glog_line(&glog, clock_ms(), "  far land's share, %s facing %d, %d: without %u.%u, "
                      "sky look only %u.%u, walked %u.%u, whole %u.%u ms",
                      VIEWS[v].up ? "18 up," : "spawn,", VIEWS[v].yaw, VIEWS[v].pitch, MS(us[0]),
                      MS(us[1]), MS(us[2]), MS(us[3]));
        }
        render_far_part = 0;
        render_set_far(&game.far);
        glog_line(&glog, clock_ms(), "far land's share at the spawn: without %u.%u, sky look "
                  "only %u.%u, walked %u.%u, whole %u.%u ms", MS(t[0] / NVIEWS),
                  MS(t[1] / NVIEWS), MS(t[2] / NVIEWS), MS(t[3] / NVIEWS));
        glog_flush(&glog);
    }
    /* sharpening a still picture (main_game_nspire.c): a ray per pixel in 8 parts, a part
     * a frame; each part should cost no more than an ordinary frame */
    message("BENCHMARK", "SHARPENING");
    {
        uint32_t worst = 0, sum = 0, whole_sum = 0;
        for (int v = 0; v < NVIEWS && !esc(); v++) {
            const Camera c = look(start.x, start.y + FIX(VIEWS[v].up), start.z, VIEWS[v].yaw,
                                  VIEWS[v].pitch);
            render_world(fb, &game.world, &c, 2, -1);
            uint32_t part_us[8], all = 0, vw = 0;
            for (int p = 0; p < 8; p++) {
                const uint32_t a = clock_us();
                render_world_part(fb, &game.world, &c, 1, -1, p, 8);
                part_us[p] = clock_us() - a;
                all += part_us[p];
                vw = part_us[p] > vw ? part_us[p] : vw;
            }
            lcd_blit(fb, SCR_320x240_565);
            sum += all, whole_sum += all;
            worst = vw > worst ? vw : worst;
            glog_line(&glog, clock_ms(), "  sharpening, %s facing %d, %d: 8 parts %u.%u ms in all, "
                      "the slowest %u.%u ms (%u.%u %u.%u %u.%u %u.%u %u.%u %u.%u %u.%u %u.%u)",
                      VIEWS[v].up ? "18 up," : "spawn,", VIEWS[v].yaw, VIEWS[v].pitch, MS(all), MS(vw),
                      MS(part_us[0]), MS(part_us[1]), MS(part_us[2]), MS(part_us[3]), MS(part_us[4]),
                      MS(part_us[5]), MS(part_us[6]), MS(part_us[7]));
        }
        (void)whole_sum;
        /* a sharp picture shown again with the animals and the HUD over it (each frame an
         * animal moves in view while the player stands still) */
        {
            static uint16_t sharp[SCREEN_W * SCREEN_H];
            memcpy(sharp, fb, sizeof sharp);
            const uint32_t a = clock_us();
            for (int f = 0; f < 20; f++)
                game_draw_over(&game, fb, sharp, 1);
            glog_line(&glog, clock_ms(), "  a sharp picture shown again, animals and HUD over it: "
                      "%u.%u ms", MS((clock_us() - a) / 20));
        }
        glog_line(&glog, clock_ms(), "sharpening at the spawn: 8 parts %u.%u ms in all on average, "
                  "a part %u.%u ms on average, the slowest part %u.%u ms", MS(sum / NVIEWS),
                  MS(sum / NVIEWS / 8), MS(worst));
        glog_flush(&glog);
    }
    message("BENCHMARK", "NIGHT");
    {
        const uint32_t midnight = (NIGHT_MS + DAWN_MS) / 2;
        uint32_t a = clock_us();
        render_set_day(day_light(midnight, RENDER_LIGHTS), day_sun(midnight), 1);
        render_day_now();
        const uint32_t relight = clock_us() - a;
        Camera c = look(start.x, start.y, start.z, 45, -9);
        const uint32_t n1 = time_view(&c, 2, 0, 0);
        c = look(start.x, start.y, start.z, 277, 10);
        const uint32_t n2 = time_view(&c, 2, 0, 0);
        a = clock_us();
        render_set_day(RENDER_LIGHTS - 1, 0, 0);
        render_day_now();
        const uint32_t back = clock_us() - a;
        glog_line(&glog, clock_ms(), "night: light change %u ms (back to day %u ms); spawn facing 45 "
                  "down 9: %u.%u ms; facing 277 up 10, stars: %u.%u ms", (unsigned)(relight / 1000),
                  (unsigned)(back / 1000), MS(n1), MS(n2));
    }

    /* full detail: a ray a pixel */
    message("BENCHMARK", "FULL DETAIL");
    {
        static const int fv[3][2] = {{45, -9}, {277, 0}, {225, -12}};
        uint32_t us[3];
        for (int v = 0; v < 3; v++) {
            const Camera c = look(start.x, start.y, start.z, fv[v][0], fv[v][1]);
            us[v] = time_view(&c, 1, 0, 0);
        }
        glog_line(&glog, clock_ms(), "full detail at the spawn: facing 45 down 9 %u.%u ms, facing 277 "
                  "level %u.%u ms, facing 225 down 12 %u.%u ms", MS(us[0]), MS(us[1]), MS(us[2]));
    }
    if (esc()) {
        finish("esc pressed");
        return 0;
    }

    /* a cave: the nearest roomy one to the spawn (4 blocks of air, rock well above) */
    message("BENCHMARK", "A CAVE");
    {
        int cx = 0, cy = -1, cz = 0;
        for (int r = 0; r < 100 && cy < 0; r++)
            for (int x = sx - r; x <= sx + r && cy < 0; x++)
                for (int z = sz - r; z <= sz + r && cy < 0; z++) {
                    if (x != sx - r && x != sx + r && z != sz - r && z != sz + r)
                        continue;
                    const int gr = world_ground(w, x, z);
                    for (int y = 3; y < gr - 8; y++)
                        if (block_solid(world_get(w, x, y - 1, z)) && world_get(w, x, y, z) == B_AIR &&
                            world_get(w, x, y + 3, z) == B_AIR && world_get(w, x + 3, y + 1, z) == B_AIR &&
                            world_get(w, x, y + 1, z + 3) == B_AIR) {
                            cx = x, cy = y, cz = z;
                            break;
                        }
                }
        if (cy < 0) {
            glog_line(&glog, clock_ms(), "cave: none found near the spawn");
        } else {
            Camera c = look(FIX(cx) + FIX_ONE / 2, FIX(cy), FIX(cz) + FIX_ONE / 2, 30, -5);
            const uint32_t a = time_view(&c, 2, 0, 0);
            c = look(FIX(cx) + FIX_ONE / 2, FIX(cy), FIX(cz) + FIX_ONE / 2, 210, -5);
            const uint32_t b = time_view(&c, 2, 0, 0);
            glog_line(&glog, clock_ms(), "cave at %d %d %d: facing 30 %u.%u ms, facing 210 %u.%u ms",
                      cx, cy, cz, MS(a), MS(b));
        }
    }

    /* under water: the nearest sea at least 4 deep, the eye 2 under the top */
    message("BENCHMARK", "UNDER WATER");
    {
        int wx = 0, wz = 0, found = 0;
        for (int r = 0; r < 100 && !found; r++)
            for (int x = sx - r; x <= sx + r && !found; x++)
                for (int z = sz - r; z <= sz + r && !found; z++)
                    if ((x == sx - r || x == sx + r || z == sz - r || z == sz + r) &&
                        world_get(w, x, SEA_LEVEL - 1, z) == B_WATER &&
                        world_get(w, x, SEA_LEVEL - 4, z) == B_WATER)
                        wx = x, wz = z, found = 1;
        if (!found) {
            glog_line(&glog, clock_ms(), "under water: no sea found near the spawn");
        } else {
            const fix ey = FIX(SEA_LEVEL - 2) - P_EYE;
            Camera c = look(FIX(wx) + FIX_ONE / 2, ey, FIX(wz) + FIX_ONE / 2, 45, -10);
            const uint32_t a = time_view(&c, 2, 0, 0);
            c = look(FIX(wx) + FIX_ONE / 2, ey, FIX(wz) + FIX_ONE / 2, 225, 0);
            const uint32_t b = time_view(&c, 2, 0, 0);
            glog_line(&glog, clock_ms(), "under water at %d %d: facing 45 down 10 %u.%u ms, facing 225 "
                      "level %u.%u ms", wx, wz, MS(a), MS(b));
        }
    }

    /* six animals 3-10 blocks ahead, against the same view without them */
    message("BENCHMARK", "STANDING STILL");
    /* part 3: the game's loop for 3 s with no keys, as main_game_nspire.c runs it: a frame
     * whose picture would be the one on the screen naps instead (clock_nap: the first try,
     * with msleep, never finished). Once with the animals about, once with none (nothing
     * moves but the sun). */
    for (int calm = 0; calm < 2; calm++) {
        Input none = {0};               /* where the biome tour ended: its world all made */
        game.player.yaw = DEG(45), game.player.pitch = -DEG(9);
        const int was_off = game.clock_off;
        const uint32_t day_was = game.day_ms;
        game.clock_off = 0;
        int settle = 0;                 /* first let the window round the player fill in, */
        for (int quiet = 0; settle < 3000 && quiet < 30; settle++) {   /* and the player land */
            const uint32_t made = game.world.chunks_made;
            const fix y = game.player.y;
            game_update(&game, &none, 30);
            quiet = game.world.chunks_made == made && game.player.y == y ? quiet + 1 : 0;
        }
        uint32_t shown = 0, busy = 0, t = clock_us(), step = 0;
        int have = 0, draw_ms = 30, frames = 0, drawn = 0, dt = 30;
        const uint32_t t0 = t;
        unsigned halts0;
        uint32_t napped0;
        clock_nap_counts(&halts0, &napped0);
        while (clock_us() - t0 < 3000000u && !esc()) {
            if (calm)
                for (int i = 0; i < ANIMALS_MAX; i++)
                    game.animals.a[i].alive = 0;
            game_update(&game, &none, dt);
            const uint32_t a = clock_us(), key = game_picture_key(&game, 2);
            if (have && key == shown) {
                clock_nap((uint32_t)draw_ms * 1000u);
            } else {
                if (chip_lay_for(render_pieces))
                fb = screen_buffer();
            game_draw(&game, fb, 2);
                lcd_blit(fb, SCR_320x240_565);
                shown = key, have = 1, drawn++;
                draw_ms = clampi((int)((clock_us() - a) / 1000u), 1, 100);
                busy += clock_us() - a;
            }
            frames++;
            const uint32_t now = clock_us();
            step += now - t, t = now;
            dt = clampi((int)(step / 1000u), 1, 250), step -= (uint32_t)dt * 1000u;
        }
        const uint32_t all = clock_us() - t0;
        unsigned halts;
        uint32_t napped;
        clock_nap_counts(&halts, &napped);
        glog_line(&glog, clock_ms(), "standing still (part 3), %s (after %d updates for the "
                  "world): %d frames in %u ms, %d drawn, %d left as they were; drawing busy %u%% "
                  "of the time, halted %u%% (%u halts)", calm ? "no animals" : "animals about",
                  settle, frames, (unsigned)(all / 1000u), drawn, frames - drawn,
                  (unsigned)(busy / (all / 100u)), (unsigned)((napped - napped0) / (all / 100u)),
                  halts - halts0);
        game.clock_off = was_off, game.day_ms = day_was;     /* as the later views expect */
        if (esc())
            break;
    }
    glog_flush(&glog);

    message("BENCHMARK", "ANIMALS");
    {
        const Camera c = look(start.x, start.y, start.z, 45, -9);
        const uint32_t none = time_view(&c, 2, 0, 0);
        animals_reset(&game.animals, 1);
        /* the whole picture, from the eyes and from behind you, and the cracks of a block */
        {
            const Player kept = game.player;
            uint32_t us[4];
            int drawn = 0;
            game.player = start, game.view = CAM_EYES;
            game.player.pitch = -DEG(30);
            for (int k = 0; k < 4; k++) {
                game.view = k == 1 ? CAM_BEHIND : CAM_EYES, game.view_out = game.view_over = FIX_ONE;
                game_update(&game, &(Input){0}, 1);
                const uint32_t a = clock_us();
                for (int f = 0; f < 10; f++) {
                    if (k == 3) {
                        const Camera e = game_camera(&game);
                        render_set_crack(game.target.x, game.target.y, game.target.z, CRACK_STAGES);
                        render_boxes_over(fb, w, &e);
                    } else if (k == 2) {
                        const Camera e = game_camera(&game);
                        render_boxes_over(fb, w, &e);
                    } else {
                        if (chip_lay_for(render_pieces))
                fb = screen_buffer();
            game_draw(&game, fb, 2);
                    }
                }
                us[k] = (clock_us() - a) / 10;
                drawn = k == 1 ? render_boxes_drawn : drawn;
            }
            glog_line(&glog, clock_ms(), "seen from outside: the picture from the eyes %u.%u ms, from behind "
                      "%u.%u ms (%d boxes); a block's cracks %u.%u ms", MS(us[0]), MS(us[1]),
                      drawn, MS(us[3] - us[2]));
            game.view = CAM_EYES, game.view_out = 0;
            game.player = kept;
        }
        const fix fx = fsin(game.player.yaw), fz = fcos(game.player.yaw);
        /* and again in the shapes and pictures of a texture pack, if one is there (what comes after
         * has the game's own again) */
        uint16_t *own = malloc(sizeof TEX_PIXELS + sizeof SPRITE_PIXELS);
        const PicModel *const cow = pic_animal(A_COW, 0);
        for (int pack = 0; pack < 2 && own; pack++) {
        SavePaths where;
        if (!pack)
            memcpy(own, TEX_PIXELS, sizeof TEX_PIXELS), memcpy((uint8_t *)own + sizeof TEX_PIXELS, SPRITE_PIXELS, sizeof SPRITE_PIXELS);
        if (pack && (savefile_paths(&where, argc > 0 ? argv[0] : 0) || savefile_textures(&where) <= 0 || pic_animal(A_COW, 0) == cow))
            break;
        if (pack)
            glog_line(&glog, clock_ms(), "with the texture pack:");
        for (int k = 0; k < 6; k++) {
            const int across = (k % 3) - 1, ahead = 3 + k * 7 / 5;
            const fix x = start.x + fz * across * 2 + fx * ahead;
            const fix z = start.z - fx * across * 2 + fz * ahead;
            int y = FLOOR(start.y) + 1;
            while (y < WORLD_H - 2 && block_solid(world_get(w, FLOOR(x), y, FLOOR(z))))
                y++;
            while (y > 1 && !block_solid(world_get(w, FLOOR(x), y - 1, FLOOR(z))))
                y--;
            static const uint8_t KIND[] = {A_COW, A_PIG, A_SHEEP, A_CHICKEN, A_TUMBLER, A_SHELLBACK};
            animals_put(&game.animals, KIND[k % 6], x, FIX(y), z, game.player.yaw + DEG(60 * k));
        }
        static RBox boxes[ANIMALS_MAX * ANIMAL_BOXES];
        const int nb = animals_boxes(&game.animals, boxes, ANIMALS_MAX * ANIMAL_BOXES);
        const uint32_t with = time_view(&c, 2, boxes, nb);
        glog_line(&glog, clock_ms(), "animals: spawn facing 45 down 9, none %u.%u ms, 6 close %u.%u ms "
                  "(%d boxes drawn)", MS(none), MS(with), render_boxes_drawn);
        animals_reset(&game.animals, 1);
        /* four monsters at the same places */
        static const uint8_t FOE[] = {F_ZOMBIE, F_SKELETON, F_SPIDER, F_WITCH};
        static RBox monsters[FOES_BOXES];
        foes_reset(&game.foes, 1);
        for (int k = 0; k < 4; k++) {
            const fix x = start.x + fz * (k % 3 - 1) * 2 + fx * (3 + k * 2), z = start.z - fx * (k % 3 - 1) * 2 + fz * (3 + k * 2);
            int y = FLOOR(start.y) + 1;
            while (y < WORLD_H - 2 && block_solid(world_get(w, FLOOR(x), y, FLOOR(z))))
                y++;
            while (y > 1 && !block_solid(world_get(w, FLOOR(x), y - 1, FLOOR(z))))
                y--;
            foes_put(&game.foes, FOE[k], x, FIX(y), z, game.player.yaw + DEG(180));
        }
        const uint32_t t0 = clock_us();
        for (int k = 0; k < 20; k++)
            foes_boxes(&game.foes, 7, monsters, FOES_BOXES);
        const uint32_t made = (clock_us() - t0) / 20;
        const int nm = foes_boxes(&game.foes, 7, monsters, FOES_BOXES);
        const uint32_t four = time_view(&c, 2, monsters, nm);
        const int drawn = render_boxes_drawn;
        /* and what they cost to think: after you, over the land */
        const Prey you = {.x = start.x, .y = start.y, .z = start.z, .eye = P_EYE, .yaw = start.yaw, .prey = 1, .night = 1};
        const uint32_t t1 = clock_us();
        for (int k = 0; k < 60; k++)
            foes_update(&game.foes, w, &you, &game.chips, 33);
        const uint32_t thought = (clock_us() - t1) / 60;
        glog_line(&glog, clock_ms(), "monsters: the same view, 4 close %u.%u ms (%d boxes drawn); their boxes %u us, "
                  "their moves %u us a frame", MS(four), drawn, (unsigned)made, (unsigned)thought);
        foes_reset(&game.foes, 1), chips_reset(&game.chips);
        }
        textures_drop_models();
        if (own)
            memcpy(TEX_PIXELS, own, sizeof TEX_PIXELS), memcpy(SPRITE_PIXELS, (uint8_t *)own + sizeof TEX_PIXELS, sizeof SPRITE_PIXELS);
        free(own);

        /* rain and snow over that view, then a farm in it: 7 x 5 of wheat in a fence with
         * four torches, three stairs before it */
        uint32_t falls[2];
        int drops[2] = {0, 0};
        for (int k = 0; k < 2; k++) {
            Weather z = {.level = 256, .kind = k ? FALLS_SNOW : FALLS_RAIN, .ms = 5000};
            const uint32_t a = clock_us();
            for (int f = 0; f < 10; f++)
                z.ms += 33, drops[k] = weather_draw(&z, fb, w, &c, 256);
            falls[k] = (clock_us() - a) / 10;
        }
        const int cx = FLOOR(start.x + fx * 6), cz = FLOOR(start.z + fz * 6), by = FLOOR(start.y);
        for (int x = -4; x <= 4; x++)
            for (int z = -3; z <= 3; z++) {
                world_edit(w, cx + x, by - 1, cz + z, B_GRASS);
                for (int h = 0; h < 5; h++)
                    world_edit(w, cx + x, by + h, cz + z, B_AIR);
                const int edge = x == -4 || x == 4 || z == -3 || z == 3;
                world_edit(w, cx + x, by, cz + z, edge ? S_FENCE : (Block)(S_WHEAT + (x + z + 9) % WHEAT_STAGES));
            }
        for (int k = 0; k < 4; k++)
            world_edit(w, cx - 4 + 8 * (k & 1), by + 1, cz - 3 + 6 * (k >> 1), S_TORCH);
        const uint32_t farm = time_view(&c, 2, 0, 0);
        glog_line(&glog, clock_ms(), "the same view: rain %u.%u ms more (%d drops), snow %u.%u ms (%d); a farm of 35 wheat, "
                  "28 fences and 4 torches in it %u.%u ms (%d shapes drawn)", MS(falls[0]), drops[0], MS(falls[1]), drops[1],
                  MS(farm), render_shapes_drawn);
    }
    glog_flush(&glog);
    if (esc()) {
        finish("esc pressed");
        return 0;
    }

    hollow_trip(&start);
    ponds();
    seas();
    arrivals();
    worlds_end();
    moving();
    speed_check("at the end");
    onchip_end();
    onchip_check("at the end");
    finish("done");
    return 0;
}
