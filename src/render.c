#include <string.h>

#include "render.h"
#include "skins.h"
#include "textures.h"
#include "sprites.h"
#include "assets.h"
#include "draw.h"
#include "far.h"
#include "light.h"
#include "lamps.h"
#include <stdlib.h>

/* Distance bands: each band has its own level of texture detail and amount of fog.
 * Detail depends on the real distance (16x16 to 18 blocks, 8x8 to 36, then flat colour);
 * fog depends on the share of the view distance, so it always fades out at the edge. */
#define NBANDS 12

/* Face shading, out of 256. (The highlighted block was once faces 4-7, a second copy of
 * every table; it is now lightened as it is hit) */
enum { F_TOP, F_BOTTOM, F_X, F_Z, NFACES_PLAIN };
#define NFACES NFACES_PLAIN
static const uint16_t FACE_SHADE[NFACES_PLAIN] = {256, 140, 208, 172};

#define FOG_R 178
#define FOG_G 208
#define FOG_B 240

/* Underground (rock over the camera) the view is shorter and fades into darkness: caves
 * have no sky for rays to skip through, so each ray steps through every block it passes. */
#ifndef CAVE_BLOCKS
#define CAVE_BLOCKS 40             /* underground (16 until 2.5: its caverns are wider than that now) */
#define WATER_BLOCKS 16            /* under water */
#endif
#ifndef CAVE_LOOP
#define CAVE_LOOP 1      /* underground, rays use cave_dir */
#endif
#define CAVE_R 22
#define CAVE_G 20
#define CAVE_B 28

/* Day and night: light on the land (out of 256 per channel), the fog and the top of the
 * sky, at night, dusk or dawn, and full day; the levels in between are blended. Night is
 * a dim blue so the land still shows; glowing blocks keep their full colour. */
static const uint8_t KEY_LIGHT[3][3] = {{114, 126, 176}, {238, 182, 154}, {255, 255, 255}};
static const uint8_t KEY_FOG[3][3] = {{30, 42, 78}, {248, 164, 104}, {FOG_R, FOG_G, FOG_B}};
static const uint8_t KEY_MID[3][3] = {{18, 25, 58}, {206, 118, 132}, {128, 172, 236}};     /* half way up the sky */
static const uint8_t KEY_TOP[3][3] = {{7, 11, 36}, {66, 74, 152}, {74, 126, 222}};
static const uint8_t KEY_SUN[3][3] = {{255, 140, 70}, {255, 176, 84}, {255, 244, 206}};
/* the light round the sun: how strong (32nds), low in the sky and close about it (sky_glow) */
static const uint8_t KEY_WIDE[3] = {0, 25, 0}, KEY_CLOSE[3] = {8, 20, 13};

/* The sun's light is warm and the sky's, which is all that reaches a side turned away from it,
 * cool: out of 256 per channel, on top of FACE_SHADE. */
static const uint16_t FACE_TINT[NFACES_PLAIN][3] = {{258, 256, 253}, {244, 253, 274}, {259, 256, 251}, {247, 254, 270}};

typedef struct {
    int light[3];       /* out of 256; full day is 256, exactly */
    int window[3];      /* the same for panes of glass: lamps are lit behind them at night */
    int fog[3], mid[3], top[3], sun[3];
    int wide, close;    /* KEY_WIDE, KEY_CLOSE */
} DayColours;
static const int LAMPLIGHT[3] = {256, 204, 118};

/* A light's number is the day's light, and RENDER_LIGHTS more for each step of bad weather
 * (render_set_storm): everything is greyer and darker, the sky and the distance most. */
#define STORMS 8
#define LIGHT_OF(level) ((level) % RENDER_LIGHTS)
#define STORM_OF(level) ((level) / RENDER_LIGHTS)
static int storm;
#define VOID_R 24
#define VOID_G 16
#define VOID_B 33

/* The World's End (2.7) has no day: one light of its own, past the worst weather's. Its sky is the
 * fog's colour from the horizon down, the void's (B_VOID) too: they have to be the same number. */
#define END_LEVEL (RENDER_LIGHTS * (STORMS + 1))
static int in_end;
static const int END_LIGHT[3] = {206, 200, 214}, END_FOG[3] = {VOID_R, VOID_G, VOID_B};

static void day_colours(int level, DayColours *d)
{
    if (level >= END_LEVEL) {
        for (int c = 0; c < 3; c++)
            d->light[c] = d->window[c] = END_LIGHT[c], d->fog[c] = END_FOG[c], d->mid[c] = d->top[c] = END_FOG[c], d->sun[c] = 0;
        d->wide = d->close = 0;
        return;
    }
    const int bad = STORM_OF(level);
    const int u = LIGHT_OF(level) * 256 / (RENDER_LIGHTS - 1);     /* 0 night, 128 dusk, 256 day */
    const int k = u < 128 ? 0 : 1, f = u < 128 ? u : u - 128;
    for (int c = 0; c < 3; c++) {
#define BLEND(T) ((T)[k][c] + ((T)[k + 1][c] - (T)[k][c]) * f / 128)
        d->light[c] = BLEND(KEY_LIGHT);
        d->fog[c] = BLEND(KEY_FOG);
        d->mid[c] = BLEND(KEY_MID);
        d->top[c] = BLEND(KEY_TOP);
        d->sun[c] = BLEND(KEY_SUN);
#undef BLEND
    }
    d->wide = (KEY_WIDE[k] * 8 + (KEY_WIDE[k + 1] - KEY_WIDE[k]) * f / 16) * (STORMS - bad) / STORMS;     /* (in 256ths) */
    d->close = (KEY_CLOSE[k] * 8 + (KEY_CLOSE[k + 1] - KEY_CLOSE[k]) * f / 16) * (STORMS - bad) / STORMS;
    if (bad) {
        static const int GREY[3] = {244, 252, 268};
        const int fog = (d->fog[0] + 2 * d->fog[1] + d->fog[2]) / 4, lit = (d->light[0] + 2 * d->light[1] + d->light[2]) / 4;
        for (int c = 0; c < 3; c++) {
            const int g = fog * GREY[c] / 256 * 3 / 4;
            d->fog[c] += (g - d->fog[c]) * bad / STORMS;
            d->mid[c] += (g * 15 / 16 - d->mid[c]) * bad / STORMS;
            d->top[c] += (g * 7 / 8 - d->top[c]) * bad / STORMS;
            d->light[c] += (lit * GREY[c] / 256 * 25 / 32 - d->light[c]) * bad / STORMS;
        }
    }
    for (int c = 0; c < 3; c++) {
        if (d->light[c] == 255)
            d->light[c] = 256;
        d->window[c] = d->light[c] + (LAMPLIGHT[c] - d->light[c]) * (u < 160 ? 160 - u : 0) / 176;
    }
}

static const int HOLLOW_LIGHT[3] = {150, 138, 196}, EMBER_LIGHT[3] = {244, 190, 170};

void render_light_at(int light, int realm, int underground, int rgb[3])
{
    DayColours d;
    day_colours(underground ? RENDER_LIGHTS - 1 : light + storm * RENDER_LIGHTS, &d);
    for (int c = 0; c < 3; c++)
        rgb[c] = realm == REALM_HOLLOW ? HOLLOW_LIGHT[c] : realm == REALM_EMBER ? EMBER_LIGHT[c] : realm == REALM_END ? END_LIGHT[c] : d.light[c];
}

static const int LAMP_LIGHT[3] = {256, 224, 172};
/* the share of lamplight at a light level, in 32nds: f / (2.2 - 1.2f), f = level / 15 */
static int lamp_share(int level, int gloom) { return level * 5 * gloom / (165 - 6 * level); }
/* how dark it is: all of the lamplight shows underground, less of it the brighter the day */
static int gloom_of(const int rgb[3], int cave)
{
    return cave ? 32 : clampi((228 - (rgb[0] + 2 * rgb[1] + rgb[2]) / 4) * 32 / 90, 0, 32);
}

void render_lamp_light(int level, int underground, int rgb[3])
{
    const int share = lamp_share(level, gloom_of(rgb, underground)) * (underground ? 10 : 32) / 32;
    for (int c = 0; c < 3; c++)
        rgb[c] += (LAMP_LIGHT[c] - rgb[c]) * share / 32;
}

/* Textures that glow: lit the same by day and night, and in the dim Netherglow. */
static int tex_glows(int t)
{
    return t == TEX_LANTERN || t == TEX_GLOW_MOSS || t == TEX_CAP_TOP || t == TEX_CAP_UNDER ||
           t == TEX_GLOWWATER || t == TEX_RIFT_STONE || t == TEX_FURNACE_LIT || t == TEX_RUNE_TOP ||
           t == TEX_LAVA || t == TEX_LAMP_LIT || t == TEX_GLOWROCK || t == TEX_JACK || t == TEX_VOID;
}

/* The Netherglow (part F): its rock sky lets no day in; the land is lit a dim violet and the
 * dark it fades into is violet too. */
static const int CAVE_FOG[REALMS][3] = {{CAVE_R, CAVE_G, CAVE_B}, {24, 16, 40}, {98, 34, 20}};
#define CAVE_SKY RGB(CAVE_FOG[cave_realm][0], CAVE_FOG[cave_realm][1], CAVE_FOG[cave_realm][2])
static int cave_realm = REALM_SURFACE;      /* what lit_cave is built for */
static int night_sight;                     /* ... and whether you see in the dark (a potion) */
/* how far you see there, and how wide a band of the table is: the ember world's glow carries further */
#define EMBER_BAND 4
static int cave_view(void) { return cave_realm == REALM_EMBER ? 44 : CAVE_BLOCKS; }
static int cave_band(void) { return cave_realm == REALM_EMBER ? EMBER_BAND : (CAVE_BLOCKS + NBANDS - 1) / NBANDS; }


/* What the rays read and write all the time lies side by side, at a set distance from the light
 * tables, whatever else grows: when two lots of it came to share
 * their places in the data cache, every view was 3 ms slower (2026-12-30). */
#if defined __arm__ && !defined NO_LAYOUT
#define HOT_WORD __attribute__((section(".data.hot")))
#else
#define HOT_WORD
#endif
static HOT_WORD uint32_t hot_words[8] __attribute__((used, aligned(CACHE_WAY)));     /* (their section begins on a way, then) */

/* lit[band][face][texture][texel]: every texel already shaded, fogged and in RGB565, out
 * in the open and underground; the frame's pair is lit_now and band_now. */
typedef uint16_t Lit[NBANDS][NFACES][TEX_COUNT][TEX_SIZE * TEX_SIZE];
static Lit lit_open __attribute__((aligned(CACHE_WAY))), lit_cave, lit_sharp;  /* (lit_sharp: the open air at full detail) */
static int16_t sharp_level[2 * NBANDS];     /* the light each half band of lit_sharp was built for */
static uint8_t band_end[VIEW_BLOCKS + 1], band_open[VIEW_BLOCKS + 1], band_sharp[VIEW_BLOCKS + 1], band_cave[VIEW_BLOCKS + 1], band_ember[VIEW_BLOCKS + 1];
/* under water: the open air's bands (and its fog) squeezed into the short view */
static uint8_t band_water[VIEW_BLOCKS + 1];
static HOT_WORD const uint16_t (*lit_now)[NFACES][TEX_COUNT][TEX_SIZE * TEX_SIZE] = lit_open;
static HOT_WORD const uint8_t *band_now = band_open;
static int ready;
static int day_level = RENDER_LIGHTS - 1, day_sun_at, day_things;
static int16_t band_level[2 * NBANDS];   /* the light each half band of lit_open was built for */
static uint32_t built[3][NBANDS][NFACES / 2]; /* how often each table's band was built (0 open, 1 cave, 2 sharp), the flat faces and the sides */
static int day_rebuilt;             /* half bands rebuilt since render_day_work last asked */
static int idle_level = -1, light_shown = RENDER_LIGHTS - 1;    /* render_day_idle */
/* recip[i]: 2^16 / (1 + i / 256) less 1, and in the low half 16 times the fall to the next */
/*
 * The hot tables: small, and looked at so often, from so many places, that the processor's
 * 8 KB data cache loses them again and again within a frame. All of them lie together, so
 * the calculator can keep them in its on-chip memory, where a miss costs a fifth
 * (render_hot, onchip_nspire.h); until then, and on a PC, they lie in memory like any other. */
#define AO_MEMO 128
#define FAR_BANDS 16
/* The colours by lamplight, for two stretches of distance; a lit face is blended towards
 * them by lamp_gain 32nds, for the light in the cell before it, and lamp_far for how far off */
#define LAMP_BANDS 2
static HOT_WORD uint16_t (*lit_lamp)[NFACES][TEX_COUNT][TEX_SIZE * TEX_SIZE];      /* [LAMP_BANDS]: render_room */
static const int LAMP_EDGE[LAMP_BANDS + 1] = {0, 14, 44};
static int lamp_level = -1;                /* built? */
static uint8_t lamp_gain[16], lamp_far[VIEW_BLOCKS + 1], lamp_band[VIEW_BLOCKS + 1];
static HOT_WORD int lamps_on;                       /* seen in this picture */
static HOT_WORD const struct Lamps *lamp_map;
void render_set_lamps(const struct Lamps *l) { lamp_map = l && l->cell ? l : 0; }
static uint8_t self_lit[256];              /* the blocks that glow */
typedef struct {
    uint32_t recip[256];
    uint32_t ao_memo[AO_MEMO];
    uint16_t ao_bits[256][8];           /* [mask][row]: 2 bits a column, 8 x 8 */
    uint8_t ao_blocks[256];             /* the blocks that shade (solid ones) */
    uint8_t row_sheen[SCREEN_H];
    uint16_t row_refl[SCREEN_H];
    uint16_t row_sky[SCREEN_H];         /* the sky colour of each screen row this frame */
    uint16_t far_lit[FAR_BANDS][B_FAR][4];
    uint16_t far_cols[8][SCREEN_H];
    int16_t far_pl[SCREEN_W];
    fix slope[SCREEN_H + 1], ilens[SCREEN_W];
    uint8_t far_mask[SCREEN_W / 8 * SCREEN_H];
} Hot;
static Hot hot_own;
static HOT_WORD Hot *hot = &hot_own;
#define recip (hot->recip)
#ifdef OLD_RECIP
static uint16_t recip_old[2048];
#endif
static uint8_t no_skip[TOP_SIZE(TOP_LEVELS - 1)]; /* all WORLD_H: height maps that never jump */
static uint8_t no_cols[WORLD_XZ * WORLD_XZ];      /* ... and columns that never say "open" */

/* tan(35 degrees) / 160 in 16.16: the ray spread per pixel for a 70-degree-wide view */
#define PIX_K 287
#define T_INF 0x3FFFFFFFu

static void unpack(uint16_t c, int *r, int *g, int *b)
{
    *r = (c >> 11) << 3 | (c >> 13);
    *g = ((c >> 5) & 63) << 2 | ((c >> 9) & 3);
    *b = (c & 31) << 3 | ((c >> 2) & 7);
}

/* Texture detail by distance, by how many texels a ray covers. Levels: 0 the 16 x 16
 * texels, 1 and 2 their 2 x 2 and 4 x 4 averages, 3 one flat colour. A
 * band's table is a blend of two neighbouring levels, so detail fades smoothly rather than in steps that show and move along as the player walks.
 *
 * History (2026-12-21): full detail to 18 blocks and 2 x 2 to 36 sparkled while walking
 * (water, grass, leaves: textures finer than the rays); switching at 7 and 14 took most of
 * the sparkle but looked fuzzy, and the switches could be seen moving with the player.
 * Splitting each half-detail ray into a texel per pixel cost 8 ms a frame when first tried;
 * drawing whole squares and splitting only near by brought it down. One flat colour from 36 blocks on, as it was, smeared hillsides into olive.
 *
 * A ray at half detail spans 0.07 x 2 texels a block away across; a top face (ground,
 * water) is seen slantwise, from about eye height, so a ray spans d / 1.6 times as much
 * along the view: the ground goes softer sooner than walls. A table may be a level coarser
 * than a ray spans (BLUR_*_BIAS, in 256ths of a level): sharper, with a little sparkle.
 * Full detail (a ray per pixel: the full-detail setting and the sharpened still pictures)
 * spans half as much and has a set of open-air tables of its own, lit_sharp. */
#ifndef BLUR_WALL_BIAS
#define BLUR_WALL_BIAS 256
#endif
#ifndef BLUR_FLAT_BIAS
#define BLUR_FLAT_BIAS 192
#endif
#define LOD_FLAT 3
#ifndef LOD_FAR
#ifndef NO_SPLIT
#define LOD_FAR 48                      /* from here one flat colour */
#else
#define LOD_FAR 36
#endif
#endif
#ifndef LOD_FAR1
#define LOD_FAR1 64                     /* ... at full detail */
#endif

/* While moving, rays go out one per 2 x 2 pixels, but each of the four pixels looks up a
 * texel of its own on the face the ray hit (split_ray). SPLIT_SPAN: how much a pixel is
 * taken to span when choosing the detail, in 16ths of a pixel (32 without the split). */
#ifndef NO_SPLIT
#define SPLIT
#ifndef SPLIT_SPAN
#define SPLIT_SPAN 26
#endif
/* ... out to 15 blocks on the ground and 22 on sides. From there to SPLIT_SIDE a side's upper
 * and lower two pixels have a texel each, spanning more, so that a distant texture is there
 * without glittering as one walks (three walks of 24 frames against the sharp picture: 1-10%
 * fewer pixels off and 1-8% fewer that come and go than with one texel for all four; four
 * texels: 1-14% and 1-13%, at three times the cost; with SPLIT_SPAN that far out a third
 * more come and go). The ground, seen slantwise, gains nothing from it. */
#define SPLIT_NEAR(top) ((top) ? 15 : 22)
#ifndef SPLIT_SPAN2
#define SPLIT_SPAN2 46
#endif
#ifndef SPLIT_SIDE
#define SPLIT_SIDE 48
#endif
#ifndef SPLIT_FLAT
#define SPLIT_FLAT 15
#endif
#endif

/* log2(x / 256) in 256ths, x > 0 (to a 256th or so) */
static int log2_256(uint32_t x)
{
    const int n = 31 - __builtin_clz(x);
    const uint32_t m = n >= 8 ? x >> (n - 8) : x << (8 - n);     /* 256..511 */
    return (n - 8) * 256 + (int)(m - 256);
}

/* The blend of levels for a band whose middle is mid16 / 16 blocks away, for a top or
 * bottom face (flat) or a side, at `scale`: *lo, *hi and the share of hi out of 256. */
static void blur_at(int mid16, int flat, int span, int *lo, int *hi, int *share)
{
    /* texels a ray spans across, in 256ths: 0.0701 a block per pixel (span: 16ths of one) */
    uint32_t f = (uint32_t)(mid16 * 18 * span / 256) + 1;
    if (flat) {                         /* times sqrt(d / 1.62) */
        uint32_t q = (uint32_t)mid16 * 65536u / (16 * 162 / 100), r = 1;
        while (r * r < q)
            r++;                        /* sqrt(d / 1.62) in 256ths */
        f = f * r / 256;
    }
    int l = log2_256(f) - (flat ? BLUR_FLAT_BIAS : BLUR_WALL_BIAS);
    const int flat_from = span == 16 ? LOD_FAR1 : LOD_FAR;
    const int ramp = (mid16 - (flat_from - 8) * 16) * 8;     /* to one colour by there */
    if (l < ramp)
        l = ramp;
    if (mid16 >= flat_from * 16 || l >= 1024)
        *lo = *hi = LOD_FLAT, *share = 0;
    else if (l <= 0)
        *lo = *hi = 0, *share = 0;
    else if (l < 512)
        *lo = l >> 8, *hi = *lo + 1, *share = l & 255;
    else                                /* 4 x 4 to one colour: two levels' worth */
        *lo = 2, *hi = LOD_FLAT, *share = (l - 512) / 2;
}

/* how much a ray's lookup spans while moving, mid16 / 16 blocks off, in 16ths of a pixel */
static int ray_span(int mid16, int face)
{
#ifdef SPLIT
    const int top = face == F_TOP || face == F_BOTTOM;
    if (mid16 < (top ? SPLIT_FLAT : SPLIT_SIDE) * 16)
        return mid16 < SPLIT_NEAR(top) * 16 ? SPLIT_SPAN : SPLIT_SPAN2;
#endif
    (void)mid16, (void)face;
    return 32;
}

#ifndef NO_FAR
/* Fog in the open with the far land (far.h): none to 16 blocks, then rising, easing off,
 * to 236 out of 256 at FOG_END, and that to the far land's edge, so that what stands there
 * still shows a little against the sky (with the near view alone it rose to 216 at
 * 48 blocks: the far land behind would hardly have shown). d16 in 16ths of a block. */
#define FOG_END 700
static int open_fog(int d16)
{
    if (in_end) {                           /* there is nothing behind: the islands fade into the sky */
        const int e = (d16 - 36 * 16) * 256 / (40 * 16);
        return e <= 0 ? 0 : e >= 256 ? 256 : e * e / 256;
    }
    int x = (d16 - 16 * 16) * 1000 / ((FOG_END - 16) * 16);   /* 0..1000 */
    if (x <= 0)
        return 0;
    if (x > 1000)
        x = 1000;
    /* smoothstep: the land keeps its colour into the middle distance and fades at the
     * far land's edge (was 236 x (3 - x) / 2, which hid half of it 130 blocks out) */
    return 236 * (x * x / 1000 * (3000 - 2 * x) / 1000) / 1000;
}
#endif

/* Fog out of 256: none in the first 40% of the view, then rising to 216 at the edge;
 * underground from a fifth of the way out to 240. (In the open, open_fog with the far
 * land.) */
/* The open air's bands: narrow near by, where texture detail changes fastest (blur_at),
 * wide far off. open_edge[b]: band b's nearest whole block. */
static const uint8_t open_edge[NBANDS + 1] = {0, 4, 6, 8, 10, 12, 15, 18, 22, 27, 32, 36,
                                              VIEW_MOVE + 1};
/* ... and at full detail (set 2), which sees textures further off */
static const uint8_t sharp_edge[NBANDS + 1] = {0, 6, 10, 14, 18, 23, 29, 36, 44, 53, 64, 72,
                                               VIEW_BLOCKS + 1};
/* ... and at the World's End, moving or not: more of them where the islands fade */
static const uint8_t end_edge[NBANDS + 1] = {0, 7, 13, 20, 28, 37, 43, 49, 55, 61, 67, 73, VIEW_BLOCKS + 1};
/* A band's middle, in 16ths of a block. `cave`: which set of tables: 0 the open air, 1
 * underground, 2 the open air at full detail (here and in band_fog) */
static int band_mid16(int band, int cave)
{
    if (cave != 1 && in_end)
        return (end_edge[band] + end_edge[band + 1]) * 8;
    if (cave == 2)
        return (sharp_edge[band] + sharp_edge[band + 1]) * 8;
    const int bb = cave_band();
    return cave ? band * bb * 16 + bb * 8 : (open_edge[band] + open_edge[band + 1]) * 8;
}

static int band_fog(int band, int cave)
{
#ifndef NO_FAR
    if (cave != 1)
        return open_fog(band_mid16(band, cave));
#endif
    const int view = cave == 1 ? cave_view() : VIEW_MOVE;
    cave = cave == 1;
    const int start = cave ? 200 : 400, most = cave ? 240 : 216;
    int mid = band_mid16(band, cave) / 16;
    int x = (mid * 1000 / view - start) * 1000 / (1000 - start);  /* 0..1000 after start */
    if (x <= 0)
        return 0;
    if (x > 1000)
        x = 1000;
    return most * x / 1000 * x / 1000 * (cave && night_sight ? 2 : 8) / 8;     /* eases in */
}

/* Detail by the real distance, so the same underground (where bands are narrower). */

static void make_stars(void);
static void make_clouds(void);
static void make_ao(void);

/* Texels per level of detail, as 0..255 channels: full, 2x2 averages, 4x4 averages, one
 * average (LOD_FLAT). */
static uint8_t (*src)[4][TEX_SIZE * TEX_SIZE][3];     /* [TEX_COUNT]: render_room */
/* What src and lit_lamp took here over whole ways of the data cache (CACHE_WAY): without it all that
 * lies before them slides against the light tables, and ponds were 2% slower (2026-12-29). */
static uint8_t slid[(sizeof *src * TEX_COUNT + sizeof *lit_lamp * LAMP_BANDS) % CACHE_WAY + 1] __attribute__((used, aligned(4)));

/* 0: level *lo alone (moved on to hi when share rounds to all of it), else the eighths of hi */
static int blend_of(int *lo, int hi, int share)
{
    const int e = (share + 16) >> 5;               /* to the nearest eighth */
    if (hi == *lo || e == 0)
        return 0;
    if (e == 8) {
        *lo = hi;
        return 0;
    }
    return e;
}

/* e eighths of a texture's level lo + 1 with the rest of level lo, four channels at a time:
 * worked out as a table is built (kept, all of them took 2.4 MB of the calculator's memory) */
static void blend_levels(uint32_t out[], const uint32_t a[], const uint32_t b[], int e)
{
    const uint32_t m = 0x00FF00FFu, x = (uint32_t)(8 - e), y = (uint32_t)e;
    for (int i = 0; i < TEX_SIZE * TEX_SIZE * 3 / 4; i++) {
        const uint32_t p = a[i], q = b[i];
        out[i] = (((p & m) * x + (q & m) * y) >> 3 & m) | (((p >> 8 & m) * x + (q >> 8 & m) * y) << 5 & ~m);
    }
}

typedef uint32_t __attribute__((may_alias)) Pair;        /* two texels at once */

/* One distance band of a table, for the light `level` (the cave table is always the same).
 * Shading, light, highlight and fog only change per band and face, so they are worked out
 * once there for every channel value 0..255, already in its RGB565 place; a texel is then
 * three lookups. (Doing the sums per texel, with the divisions the calculator has no
 * instruction for, made the first frame take a second.) */
static void build_faces(int set, int band, int level, int f0, int f1)
{
    const int cave = set == 1;
    static const int shift[3] = {11, 5, 0}, drop[3] = {3, 2, 3};
    static uint32_t parts2[3][3][256];            /* lit by the day, glowing, and windows; two faces', one over the other */
    DayColours d;
    day_colours(cave ? RENDER_LIGHTS - 1 : level, &d);
    if (set == 3)
        for (int k = 0; k < 3; k++)
            d.light[k] = d.window[k] = LAMP_LIGHT[k];
    if (cave && cave_realm != REALM_SURFACE)
        for (int k = 0; k < 3; k++)
            d.light[k] = (cave_realm == REALM_HOLLOW ? HOLLOW_LIGHT : EMBER_LIGHT)[k], d.window[k] = d.light[k] = night_sight ? (d.light[k] + 256) / 2 : d.light[k];
    const int amount = set == 3 ? 0 : band_fog(band, set);
    const int mid16 = set == 3 ? (LAMP_EDGE[band] + LAMP_EDGE[band + 1]) * 8 : band_mid16(band, set);
    const int *const fog = cave ? CAVE_FOG[cave_realm] : d.fog;
    /* the top and bottom, or both sides, together: their detail is the same */
    for (int f = f0; f < f1; f += 2) {
        for (int j = 0; j < 2; j++)
            for (int glow = 0; glow < 3; glow++)
                for (int k = 0; k < 3; k++) {
                    const int lit = glow == 1 ? 256 : (glow ? d.window : d.light)[k];
                    for (int v = 0; v < 256; v++) {
                        int c = (int)(((uint32_t)(v * FACE_SHADE[f + j]) / 256u * (uint32_t)lit / 256u * FACE_TINT[f + j][k] + 128u) / 256u);
                        c = c > 255 ? 255 : c;
                        c += (fog[k] - c) * amount / 256;
                        const uint32_t p = (uint16_t)((c >> drop[k]) << shift[k]);
                        parts2[glow][k][v] = j ? parts2[glow][k][v] | p << 16 : p;
                    }
                }
        int lo, hi, share;
        blur_at(mid16, f == F_TOP, set == 2 ? 16 : ray_span(mid16, f), &lo, &hi, &share);
        const int blend = blend_of(&lo, hi, share);
        for (int t = 0; t < TEX_COUNT; t++) {
            uint32_t mixed[TEX_SIZE * TEX_SIZE * 3 / 4];
            const uint8_t (*a)[3] = src[t][lo];
            if (blend) {
                blend_levels(mixed, (const uint32_t *)(const void *)src[t][lo], (const uint32_t *)(const void *)src[t][hi], blend);
                a = (const uint8_t (*)[3])(const void *)mixed;
            }
            /* two texels for two faces at once, each face's as one word */
            uint16_t (*const out)[TEX_COUNT][TEX_SIZE * TEX_SIZE] = (set == 0 ? lit_open : set == 1 ? lit_cave : set == 2 ? lit_sharp : lit_lamp)[band] + f;
            Pair *o0 = (Pair *)(void *)out[0][t], *o1 = (Pair *)(void *)out[1][t];
            const uint32_t (*const pt)[256] = parts2[t == TEX_GLASS ? 2 : tex_glows(t)];
            const uint32_t *const p0 = pt[0], *const p1 = pt[1], *const p2 = pt[2];
            for (int i = 0; i < 256; i += 2) {
                const uint32_t p = p0[a[i][0]] | p1[a[i][1]] | p2[a[i][2]];
                const uint32_t q = p0[a[i + 1][0]] | p1[a[i + 1][1]] | p2[a[i + 1][2]];
                *o0++ = (p & 0xFFFFu) | q << 16, *o1++ = p >> 16 | (q & 0xFFFF0000u);
            }
        }
    }
    for (int h = f0 / 2; set < 3 && h < f1 / 2; h++)
        built[set][band][h]++;
    if (set == 0 || set == 2)
        for (int h = f0 / (NFACES / 2); h < f1 / (NFACES / 2); h++)
            (set == 0 ? band_level : sharp_level)[2 * band + h] = (int16_t)level;
}

/* Bring up to n halves of a table (0 the open air's, 2 the sharpened picture's) to `level`,
 * going round them from where the last call stopped: with the nearest always first, the far
 * ones never had their turn while the light kept changing. Returns how many it built. */
static int turn_halves(int set, int level, int n)
{
    static int next[3];
    const int16_t *const at = set == 0 ? band_level : sharp_level;
    int built = 0;
    for (int i = 0; i < 2 * NBANDS && built < n; i++) {
        const int h = next[set];
        next[set] = (h + 1) % (2 * NBANDS);
        if (at[h] == level)
            continue;
        const int f0 = h % 2 ? NFACES / 2 : 0;
        build_faces(set, h / 2, level, f0, f0 + NFACES / 2);
        built++;
    }
    return built;
}

static int all_at(const int16_t *at, int level)
{
    for (int h = 0; h < 2 * NBANDS; h++)
        if (at[h] != level)
            return 0;
    return 1;
}

static void build_band(int cave, int band, int level) { build_faces(cave, band, level, 0, NFACES); }

/* The cave table is built after the first frame, half a band a frame when the day's light
 * isn't being rebuilt, as it is only used underground and in the Netherglow; all at once the
 * first time a frame needs it. cave_next counts the halves done,
 * 0..2 * NBANDS. */
static int cave_next;

static void cave_half(void)
{
    const int band = cave_next / 2, f0 = cave_next % 2 ? NFACES / 2 : 0;
    build_faces(1, band, RENDER_LIGHTS - 1, f0, f0 + NFACES / 2);
    cave_next++;
}

/* the lamplight's colours: the face lamp_level is at, of all bands; or all that are left */
static void lamp_build(int all)
{
    while (lamp_level < LAMP_BANDS * NFACES) {
        build_faces(3, lamp_level / NFACES, 0, lamp_level % NFACES, lamp_level % NFACES + 2);
        lamp_level += 2;
        if (!all)
            return;
    }
}

static void cave_all(void)
{
    while (cave_next < 2 * NBANDS)
        cave_half();
}

int render_cave_ready(void) { return cave_next == 2 * NBANDS; }
void render_arrived(void)
{
    if (!in_end)
        cave_all();
}

/* After that the sharpened picture's table, the same way: built all at once it held up the
 * first picture drawn standing still (100 ms on the calculator, the others 12). Nothing to
 * do once each band has been built; when the light changes, sharpening brings them to it. */
static void sharp_half(void)
{
    for (int h = 0; h < 2 * NBANDS; h++)
        if (sharp_level[h] < 0) {
            const int f0 = h % 2 ? NFACES / 2 : 0;
            build_faces(2, h / 2, day_level, f0, f0 + NFACES / 2);
            return;
        }
}

int render_sharp_ready(void)
{
    for (int h = 0; h < 2 * NBANDS; h++)
        if (sharp_level[h] < 0)
            return 0;
    return 1;
}

void render_set_storm(int amount) { storm = clampi(amount, 0, 256) * STORMS / 256; }

void render_set_day(int light, int sun, int sky_things)
{
    day_level = clampi(light, 0, RENDER_LIGHTS - 1) + storm * RENDER_LIGHTS;
    day_sun_at = sun & ANGLE_MASK;
    day_things = sky_things;
    if (in_end)
        day_level = END_LEVEL, day_sun_at = 0, day_things = 1;
}

void render_set_realm(int realm)
{
    in_end = realm == REALM_END;
    if (realm == REALM_DEEPS || realm == REALM_END)
        realm = REALM_SURFACE;          /* (its caves look like the surface's; the World's End has none) */
    if (realm == cave_realm)
        return;
    cave_realm = realm;
    cave_next = 0;                      /* built again for it, as it is needed */
}

void render_set_sight(int on)
{
    if (!on == !night_sight)
        return;
    night_sight = on != 0, cave_next = 0;
}

void render_day_now(void)
{
    if (!ready)
        return;                         /* render_init builds them for day_level */
    turn_halves(0, day_level, 2 * NBANDS);
    for (int h = 0; h < 2 * NBANDS; h++)
        if (sharp_level[h] >= 0 && sharp_level[h] != day_level)
            build_faces(2, h / 2, day_level, h % 2 * (NFACES / 2), (h % 2 + 1) * (NFACES / 2));
}

void render_day_idle(int n)
{
    if (!ready)
        return;
    if (idle_level < 0 || render_light_ready())
        idle_level = day_level;
    const int built = turn_halves(0, idle_level, n);
    day_rebuilt += built;
    if (built < n)
        turn_halves(2, idle_level, n - built);
    if (render_light_ready())
        light_shown = idle_level;
}

int render_light_shown(void) { return light_shown; }

int render_light_ready(void)
{
    return idle_level >= 0 && all_at(band_level, idle_level) && all_at(sharp_level, idle_level);
}

int render_day_settled(void)
{
    return ready && all_at(band_level, day_level);
}

int render_day_work(void)
{
    int n = day_rebuilt / 2;
    day_rebuilt %= 2;
    return n;
}

int render_room(void)
{
    if (!src)
        src = calloc(TEX_COUNT, sizeof *src);
    if (!lit_lamp)
        lit_lamp = calloc(LAMP_BANDS, sizeof *lit_lamp);
    return src && lit_lamp ? 0 : -1;
}

void render_room_free(void)
{
    free(src), free(lit_lamp);
    src = 0, lit_lamp = 0, ready = 0, lamp_level = -1;
}

void render_init(void)
{
    if (ready || render_room())
        return;
    for (int t = 0; t < TEX_COUNT; t++) {
        int full[256][3], sum[3] = {0, 0, 0};
        for (int i = 0; i < 256; i++) {
            unpack(TEX_PIXELS[t][i], &full[i][0], &full[i][1], &full[i][2]);
            for (int k = 0; k < 3; k++)
                sum[k] += full[i][k];
        }
        for (int k = 0; k < 3; k++) {
            for (int i = 0; i < 256; i++)
                src[t][0][i][k] = (uint8_t)full[i][k], src[t][LOD_FLAT][i][k] = (uint8_t)(sum[k] / 256);
            for (int at = 0; at < 256; at += (at & 15) == 12 ? 52 : 4) {     /* 2x2 and 4x4 averages, 4 x 4 at a time */
                int all = 0;
                for (int q = 0; q < 4; q++) {
                    const int i = at + (q >> 1) * 32 + (q & 1) * 2;
                    const int a = full[i][k] + full[i + 1][k] + full[i + 16][k] + full[i + 17][k];
                    src[t][1][i][k] = src[t][1][i + 1][k] = src[t][1][i + 16][k] = src[t][1][i + 17][k] = (uint8_t)(a >> 2);
                    all += a;
                }
                for (int q = 0; q < 16; q++)
                    src[t][2][at + (q >> 2) * 16 + (q & 3)][k] = (uint8_t)(all >> 4);
            }
        }
    }
    make_ao();
    for (int b = 0; b < B_COUNT; b++)
        self_lit[b] = (uint8_t)(tex_glows(BLOCK_TEX[b][0]) | tex_glows(BLOCK_TEX[b][1]));
    for (int band = 0; band < NBANDS; band++)
        build_band(0, band, day_level);
    cave_next = 0;                      /* (the cave table: after the first frame) */
    const int cb = (CAVE_BLOCKS + NBANDS - 1) / NBANDS;
    for (int d = 0; d <= VIEW_BLOCKS; d++) {
        int b = 0;
        while (b + 1 < NBANDS && d >= open_edge[b + 1])
            b++;
        band_open[d] = (uint8_t)b;
        b = 0;
        while (b + 1 < NBANDS && d >= sharp_edge[b + 1])
            b++;
        band_sharp[d] = (uint8_t)b;
        b = 0;
        while (b + 1 < NBANDS && d >= end_edge[b + 1])
            b++;
        band_end[d] = (uint8_t)b;
        band_cave[d] = (uint8_t)(d / cb < NBANDS ? d / cb : NBANDS - 1);
        band_ember[d] = (uint8_t)(d / EMBER_BAND < NBANDS ? d / EMBER_BAND : NBANDS - 1);
        band_water[d] = (uint8_t)(d * NBANDS / WATER_BLOCKS < NBANDS ? d * NBANDS / WATER_BLOCKS
                                                                     : NBANDS - 1);
    }
    memset(sharp_level, -1, sizeof sharp_level);     /* built when first needed */
    lamp_level = 0;                                  /* (and the lamplight's: two faces a frame) */
    make_stars();
    make_clouds();
    for (uint32_t i = 0; i < 256; i++) {
        const uint32_t v = ((1u << 25) / (256 + i) + 1) / 2, next = ((1u << 25) / (257 + i) + 1) / 2;
        recip[i] = (v - 1) << 16 | (v - next) * 16;
    }
#ifdef OLD_RECIP
    for (int i = 0; i < 2048; i++)
        recip_old[i] = (uint16_t)((1u << 28) / (4096u + 2u * (unsigned)i + 1u));
#endif
    memset(no_skip, WORLD_H, sizeof no_skip);
    memset(no_cols, WORLD_H, sizeof no_cols);
    ready = 1;
}

uint32_t render_table_sum(void)
{
    cave_all();
    uint32_t h = 2166136261u;
    const uint16_t *t[2] = {&lit_open[0][0][0][0], &lit_cave[0][0][0][0]};
    for (int k = 0; k < 2; k++)
        for (size_t i = 0; i < sizeof lit_cave / sizeof(uint16_t); i++)
            h = (h ^ t[k][i]) * 16777619u;
    for (int i = 0; i <= VIEW_BLOCKS; i++)
        h = (h ^ band_open[i] ^ (uint32_t)band_cave[i] << 8) * 16777619u;
    for (int i = 0; i < 256; i++)
        h = (h ^ recip[i]) * 16777619u;
    return h;
}

void camera_forward(const Camera *c, fix *fx, fix *fy, fix *fz)
{
    fix cp = fcos(c->pitch);
    *fx = fmul(fsin(c->yaw), cp);
    *fy = fsin(c->pitch);
    *fz = fmul(fcos(c->yaw), cp);
}

int render_ball_seen(const Camera *c, fix x, fix y, fix z, fix radius)
{
    const fix sy = fsin(c->yaw), cy = fcos(c->yaw), sp = fsin(c->pitch), cp = fcos(c->pitch);
    const fix dx = x - c->x, dy = y - c->y, dz = z - c->z;
    const fix a = fmul(dx, fmul(sy, cp)) + fmul(dy, sp) + fmul(dz, fmul(cy, cp));  /* ahead */
    if (a < -radius)
        return 0;
    const fix h = fmul(dx, cy) - fmul(dz, sy);                                     /* right */
    const fix v = -fmul(dx, fmul(sy, sp)) + fmul(dy, cp) - fmul(dz, fmul(cy, sp)); /* up */
    /* the screen's sides are at h = a * tw and v = a * th; a ball crosses one only if its
     * centre is within radius * sqrt(1 + t^2) of it, less than radius * (1 + t) */
    const fix tw = SCREEN_W / 2 * PIX_K, th = SCREEN_H / 2 * PIX_K;
    if ((h < 0 ? -h : h) - fmul(tw, a) > fmul(radius, FIX_ONE + tw))
        return 0;
    if ((v < 0 ? -v : v) - fmul(th, a) > fmul(radius, FIX_ONE + th))
        return 0;
    return 1;
}

/* Everything a ray needs that is the same for the whole frame. */
typedef struct {
    const uint8_t *blocks;
    const uint16_t *gaps;                    /* the other realms' caverns (world.h) */
    const uint16_t *bare;                    /* its empty stretch (world.h) */
    const uint8_t *tops[TOP_LEVELS], *cols; /* height maps for jumps (world.h), or no_skip */
    int x, y, z;              /* camera's block */
    fix ox, oy, oz;           /* camera position */
    fix fx, fy, fz;           /* camera position within its block (0..1) */
    uint32_t base;            /* WIDX(x, 0, z) */
    fix dy;                   /* this row: how its rays climb, and inverse(dy) */
    uint32_t tdy;
    int top;
    int32_t target;
    int skip_water;           /* the camera is under water: look through it */
    uint32_t tmax;            /* how far rays go, 16.16 */
    int cave;                 /* which of RAYS: 16 underground (cave_dir), 24 in the other realms' caverns, 0 */
    int dark;                 /* underground: under the lowest layer it goes on, in the dark */
    uint16_t up_sky;          /* seen by rays that leave over the top of the world */
    uint32_t ao_t;            /* how far corner shading goes (ambient occlusion, below) */
    uint32_t far_t;           /* from here a texture is one flat colour */
    int sheen;                /* this row: how much water mirrors the sky (32nds) */
    int mirror;               /* ... done by mirror_draw, in the end */
    uint32_t like;            /* which bits of two colours must agree to be alike (FAR_LIKE) */
    uint16_t refl;            /* ... and the sky it mirrors */
    const uint8_t *lamp, *lamp_any;  /* lamplight in each cell and slot (lamps.h), or 0 */
    const uint8_t *shade;     /* how high the shade reaches in each column (light.h), or 0 */
    int split;                /* split_ray draws what it hits near by: no colour wanted of that */
} Ray;

/* 2^32 / |d| without dividing (the ARM926 has no divide instruction): count the leading
 * zeros, look the next 8 bits up in recip[], go on towards its next entry by the 12 bits
 * after them, shift. (1 KB read all over in every frame, of a 16 KB cache: 2048 entries
 * without going on were 4 KB, and less exact.) */
static inline uint32_t inverse(fix d)
{
    uint32_t a = (uint32_t)(d < 0 ? -d : d);
    if (a < 4)
        return T_INF;
    int n = __builtin_clz(a);                         /* 0..29 */
#ifndef OLD_RECIP
    const uint32_t at = a << n << 1, e = recip[at >> 24];
    const uint32_t r = (e >> 16) + 1 - ((e & 0xFFFF) * (at >> 12 & 0xFFF) >> 16);
#else
    const uint32_t r = recip_old[(a << n >> 20) & 2047];
#endif
    return n >= 15 ? r << (n - 15) : r >> (15 - n);
}

uint32_t render_inverse(fix d) { return inverse(d); }

static inline uint32_t mul16(uint32_t a, uint32_t b)
{
    return (uint32_t)(((uint64_t)a * b) >> 16);
}

/* Ray distance from the camera (at o) to the grid plane at `plane`, given inverse(d). */
static inline uint32_t dist_to(fix o, int plane, uint32_t inv_d)
{
    fix gap = FIX(plane) - o;
    uint64_t t = ((uint64_t)(uint32_t)(gap < 0 ? -gap : gap) * inv_d) >> 16;
    return t > T_INF ? T_INF : (uint32_t)t;
}

#ifndef SKIP_DEFAULT
#define SKIP_DEFAULT 1
#endif
HOT_WORD int render_skip_empty = SKIP_DEFAULT;
HOT_WORD int render_fill = 1;
#ifdef RENDER_STATS
long stat_rays, stat_steps, stat_jumps, stat_tries;
#define STAT(x) (x)
#else
#define STAT(x) ((void)0)
#endif
#ifdef FLY_TRACE
#include <stdio.h>
long fly_ray = -1, fly_count;
uint16_t *fly_fb;
long fly_map[SCREEN_W * SCREEN_H];
uint32_t fly_hitc[SCREEN_W * SCREEN_H + 1], fly_hitt[SCREEN_W * SCREEN_H + 1];  /* by ray */
#define FT(...) (fly_count == fly_ray ? (void)printf(__VA_ARGS__) : (void)0)
#else
#define FT(...) ((void)0)
#endif

/* The block under the crosshair: each channel 80/256 of the way to white, rounded, in its own
 * 5 or 6 bits. The tables did it in 8 bits, before dropping to 5 or 6; this matches them as
 * nearly as the dropped bits allow (a step apart in about 1 pixel in 3 of the block). The
 * tables did it before the fog and this after, but within reach of the crosshair there is
 * next to no fog, even underground (measured: no difference). */
static __attribute__((noinline)) uint16_t lighten(uint16_t c)
{
    int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
    r += ((31 - r) * 80 + 128) >> 8, g += ((63 - g) * 80 + 128) >> 8;
    b += ((31 - b) * 80 + 128) >> 8;
    return (uint16_t)(r << 11 | g << 5 | b);
}

/* Corner shading (ambient occlusion): a face is darkened towards its edges where the
 * cell in front of it (the open one the ray came through) has blocks beside it, as light
 * reaches less into corners: the foot of a wall, inside corners, under overhangs, between
 * leaves. Without it, blocks of one kind ran together into flat sheets. The eight cells
 * round that open cell, in the face's plane, make a mask; ao_bits[mask] says, at 8 x 8
 * across the face, how dark (0-3: 0, 1/8, 1/4, 3/8 darker). Rays one after another mostly hit the
 * same face, so the mask is kept for the last one (ao_key). Only within ao_t: further
 * out faces are a few pixels and in fog. */
HOT_WORD int render_ao = 1;
#ifndef AO_BLOCKS
#define AO_BLOCKS 20
#endif
#ifndef AO_BLOCKS1
#define AO_BLOCKS1 36                   /* ... at full detail */
#endif
#define ao_bits (hot->ao_bits)
#define ao_blocks (hot->ao_blocks)
static HOT_WORD uint32_t ao_key = 0xFFFFFFFFu;
#ifdef AO_STATS
long ao_calls, ao_miss;
#endif
static HOT_WORD int ao_mask;

static void make_ao(void)
{
    for (int b = 0; b < 256; b++)
        ao_blocks[b] = (uint8_t)(b < B_COUNT && block_firm((Block)b));
    for (int m = 0; m < 256; m++)
        for (int i = 0; i < 64; i++) {
            /* where in the face, 0..1 across (u) and down (v); bits of m: u-, u+, v-, v+,
             * then the corners u-v-, u+v-, u-v+, u+v+ */
            const int fu = (i & 7) * 2 + 1, fv = (i >> 3) * 2 + 1;     /* in 16ths */
            const int nu = 8 - fu > 0 ? 8 - fu : 0, pu = fu - 8 > 0 ? fu - 8 : 0;
            const int nv = 8 - fv > 0 ? 8 - fv : 0, pv = fv - 8 > 0 ? fv - 8 : 0;
            /* each solid edge cell: dark at that edge, fading out by the face's middle
             * (in 8ths); a corner cell only where neither edge beside it is solid */
            int d = (m & 1) * nu + (m >> 1 & 1) * pu + (m >> 2 & 1) * nv + (m >> 3 & 1) * pv;
            d *= 8;                                                  /* (in 64ths) */
            if ((m & 0x10) && !(m & 1) && !(m & 4)) d += nu * nv;
            if ((m & 0x20) && !(m & 2) && !(m & 4)) d += pu * nv;
            if ((m & 0x40) && !(m & 1) && !(m & 8)) d += nu * pv;
            if ((m & 0x80) && !(m & 2) && !(m & 8)) d += pu * pv;
            /* 64ths: an edge texel gets 56 (level 2), an inside corner's 112 (3) */
            const int l = d >= 88 ? 3 : d >= 40 ? 2 : d >= 16 ? 1 : 0;
            ao_bits[m][i >> 3] |= (uint16_t)(l << ((i & 7) * 2));
        }
}

#define AO_ZM ((uint32_t)(WORLD_XZ - 1) << WORLD_H_LOG)
static inline uint32_t ao_x(uint32_t i, int d) { return (i + (uint32_t)(d * WSTEP_X)) & (WORLD_VOLUME - 1); }
static inline uint32_t ao_z(uint32_t i, int d)
{
    return (i & ~AO_ZM) | ((i + (uint32_t)(d * WSTEP_Z)) & AO_ZM);   /* (z wraps by itself) */
}

/* The mask for the open cell n in front of a face (F_*), as ao_mask, kept as ao_key. A
 * picture comes back to the same cells row after row, and each mask reads eight blocks in up
 * to eight places in memory, so the picture's last ones are remembered (key << 8 | mask). */
#define ao_memo (hot->ao_memo)
_Static_assert(2 * WORLD_XZ_LOG + WORLD_H_LOG + 2 + 8 <= 32, "an AO key and its mask fit a word");

/* Does the block in cell i shade? Over its column's blocks there is none: no need to read it
 * (most cells beside an open top are, and the columns' heights lie close together). */
static inline __attribute__((always_inline)) uint32_t
ao_at(const uint8_t *blocks, const uint8_t *cols, uint32_t i)
{
    return (i & (WORLD_H - 1)) >= cols[i >> WORLD_H_LOG] ? 0u : ao_blocks[blocks[i]];
}

/* The functions that draw the moving picture lie side by side in memory: together they just
 * about fill the calculator's 16 KB instruction cache, and spread out they pushed each other
 * out of it. */
#ifdef NO_LAYOUT
#define DRAW_CODE __attribute__((noinline))
#else
#define DRAW_CODE __attribute__((noinline, section(".text.draw")))
#endif
#ifdef RAYS_IN
#define RAY_CODE DRAW_CODE
#else
#define RAY_CODE __attribute__((noinline, section(".text.rays")))
#endif
static DRAW_CODE void ao_refresh(const Ray *r, uint32_t n, int face, uint32_t key)
{
    const uint8_t *const blocks = r->blocks, *const cols = r->cols;
    ao_key = key;
    const uint32_t mz = n >> WORLD_H_LOG & 7, mx = n >> (WORLD_H_LOG + WORLD_XZ_LOG) & 7;
    uint32_t *const memo = &ao_memo[(mz | mx << 3 | (key & 1) << 6) ^ (n & 15) * 5];   /* 0..127 */
    if (*memo >> 8 == key) {
        ao_mask = *memo & 255;
        return;
    }
    const int closed = r->cave;            /* (under a roof the heights say nothing) */
    /* the face's u and v steps: u along z (x faces) or x; v down (sides) or along z */
#define U(i, d) (face == F_X ? ao_z(i, d) : ao_x(i, d))
#define V(i, d) (face == F_X || face == F_Z ? (i) - (uint32_t)(d) : ao_z(i, d))
    const uint32_t um = U(n, -1), up = U(n, 1);
#define A(i) (closed && (i & (WORLD_H - 1)) - (r->bare[i >> WORLD_H_LOG] & 0xFFu) < (uint32_t)r->bare[i >> WORLD_H_LOG] >> 8 ? 0u : ao_at(blocks, cols, i))
    ao_mask = (int)(A(um) | A(up) << 1 | A(V(n, -1)) << 2 | A(V(n, 1)) << 3 | A(V(um, -1)) << 4 |
                    A(V(up, -1)) << 5 | A(V(um, 1)) << 6 | A(V(up, 1)) << 7);
#undef A
#undef U
#undef V
    *memo = key << 8 | (uint32_t)ao_mask;
#ifdef AO_STATS
    ao_miss++;
#endif
}

/* Water mirrors the sky, more the flatter it is seen (a sheen on far water; near water,
 * looked down into, stays blue). By rows, as all of a row's rays climb alike: row_sheen
 * in 32nds (quarters drew lines across the sea) and row_refl the sky mirrored, for the far land's water too. */
HOT_WORD int render_sheen = 1;
#define row_sheen (hot->row_sheen)
#define row_refl (hot->row_refl)

/* the average of two colours, each channel rounded down */
#define AVG565(a, b) ((uint16_t)(((a) & (b)) + ((((a) ^ (b)) & 0xF7DEu) >> 1)))

/* k 32nds of a and the rest of b, two pixels at once: each channel has room above it for the
 * five bits more */
static inline uint32_t blend2(uint32_t a, uint32_t b, uint32_t k)
{
    return ((((a & 0x07E0F81Fu) * k + (b & 0x07E0F81Fu) * (32 - k)) >> 5) & 0x07E0F81Fu) |
           (((a >> 5 & 0x07C0F83Fu) * k + (b >> 5 & 0x07C0F83Fu) * (32 - k)) & 0xF81F07E0u);
}

static inline uint16_t sheen_mix(uint16_t c, uint16_t s, int l)
{
    return (uint16_t)blend2(s, c, (uint32_t)l);
}

/* The sheen for rays climbing dy (looking down: dy < 0): MIRROR_MOST (1 - |dy|)^4, in 32nds, less MIRROR_LESS
 * so that it has faded out by 25 degrees down: from there on the water needs no second look */
#ifndef MIRROR_MOST
#define MIRROR_MOST 28
#define MIRROR_LESS 3
#endif
static int sheen_of(fix dy)
{
    if (dy >= 0)
        return 0;
    const int a = (int)(-dy >> 8);                       /* |dy| in 256ths */
    if (a >= 256)
        return 0;
    const int f = (256 - a) * (256 - a) >> 8;
    const int l = (((f * f >> 8) * MIRROR_MOST + 128) >> 8) - MIRROR_LESS;
    return l > 0 ? l : 0;
}

/* The mirror: what stands behind the water is seen in it, upside down. Once all the land and the sky
 * of a picture are there, every ray that hit water (noted in wet, a bit a ray) takes in the colour
 * as far above the shore as it is under it: each column of the picture is folded at the edge where
 * its water begins, so a tree or a cliff stands on its own image. (Seen exactly, it would be folded at
 * the horizon and show a little less of what is near; this needs no rays, and what stands at the
 * water's edge meets its image there.) What would lie over the picture's top is the sky's colour. */
HOT_WORD int render_mirror = 1;
static uint32_t wet[SCREEN_H * SCREEN_W / 32];
static HOT_WORD uint32_t *wet_row;          /* the row being drawn: its bits (0: none are noted) */
static HOT_WORD uint32_t *wet_out;          /* ... and its pixels */
#define WET_NOTE(i) (wet_row[(i) >> 5] |= 1u << ((i) & 31))
#define IS_NOTED(row, i) ((row)[(i) >> 5] >> ((i) & 31) & 1)
#define IS_WET(h) (((h) & 0x3FFu) == ((unsigned)F_TOP << 8 | B_WATER) || (h) == FAR_WET)

static inline uint16_t ao_dark(uint16_t c, int l)
{
    const uint16_t e = (uint16_t)((c >> 3) & 0x18E3), q = (uint16_t)((c >> 2) & 0x39E7);
    return (uint16_t)(l == 1 ? c - e : l == 2 ? c - q : c - q - e);
}

/* Out of the sun's light (light.h): sun_dark 32nds darker, and a little bluer. Two pixels at
 * once: each channel has room above it for five bits more. */
static HOT_WORD uint32_t sun_keep = 32, sun_blue;
#define SUN_FULL 20                         /* (most of the day: a quarter and an eighth taken off) */
static inline uint32_t shade2(uint32_t p)
{
    if (sun_keep == SUN_FULL)
        return p - ((p >> 2) & 0x39E739E7u) - ((p >> 3) & 0x18E318E3u) + sun_blue;
    /* (rounded, or dark leaves lose half a step of each channel and turn black) */
    return (((((p & 0x07E0F81Fu) * sun_keep + 0x02008010u) >> 5) & 0x07E0F81Fu) |
            (((p >> 5 & 0x07C0F83Fu) * sun_keep + 0x04008010u) & 0xF81F07E0u)) + sun_blue;
}
#define IN_SHADE(r, n, b) (__builtin_expect((r)->shade != 0, 1) && light_shaded((r)->shade, n) && !self_lit[b])
static HOT_WORD const struct Light *sun_map;
void render_set_light(const struct Light *l, int dark)
{
    sun_map = l && dark > 0 ? l : 0;
    sun_keep = 32u - (uint32_t)clampi(dark, 0, 16);
    sun_blue = dark >= 8 ? 0x10001u : 0;
}

/* Textures in another light, mixed once and kept: out of the sun's light, by lamplight, and
 * water with its bed showing (clear shallows). A face looks up which one it needs, and its
 * pixels are then drawn from it like from any other. What makes one is its key: the texture
 * and the face (or, for MIX_BED, the bed's texture and how much of it shows, in 16ths), the
 * band of distance and the table, and what is done to it. */
#define MIX_BAND 12                        /* (where the band is in a key; the table's at 16) */
#define MIX_SHADE (1u << 18)
#define MIX_LAMP 19                        /* (how much of its colour by lamplight: 32nds, even) */
#define MIX_BED (1u << 25)
#define MIX_FAR (1u << 26)                 /* (lit_lamp's further band) */
#define MIX_KEPT 768
#define MIX_HASH 2048
static struct {
    /* (always in the same place in the data cache, however the program before it grows: 128 bytes short of
     * a way, where 2.8 happened to have them) */
    uint8_t lead[CACHE_WAY - 128];
    struct {                               /* (side by side: one line of the cache for a look) */
        uint32_t key;                      /* 0: free */
        uint32_t from;                     /* how often its table had been built, and sun_keep */
        uint32_t no, spare;
    } at[MIX_HASH];
    uint16_t pix[MIX_KEPT][TEX_SIZE * TEX_SIZE];
} mix_room __attribute__((aligned(CACHE_WAY)));
#define mix_at (mix_room.at)
#define mix_pix (mix_room.pix)
static HOT_WORD int mix_n = MIX_KEPT;
static HOT_WORD uint32_t mix_last;                  /* the last one asked for (without its table) */
static HOT_WORD const uint16_t *mix_was;

/* the bed's colour through the water, two pixels: the water takes out half the red */
#define BED2(p) ((p) - ((p) >> 1 & 0x78007800u))

static __attribute__((noinline)) void mix_make(uint32_t key, uint32_t *out)
{
    const int band = (int)(key >> MIX_BAND & 15), tex = (int)(key & 0xFF);
    const int face = key & MIX_BED ? F_TOP : (int)(key >> 8 & 3);
    const int own = key & MIX_BED ? BLOCK_TEX[B_WATER][0] : tex;
    memcpy(out, lit_now[band][face][own], sizeof mix_pix[0]);
    if (key & MIX_BED) {
        const uint32_t *const bed = (const uint32_t *)(const void *)lit_now[band][F_TOP][tex];
        for (int i = 0; i < TEX_SIZE * TEX_SIZE / 2; i++)
            out[i] = blend2(BED2(bed[i]), out[i], (key >> 8 & 15) * 2);
    }
    if (key & MIX_SHADE)
        for (int i = 0; i < TEX_SIZE * TEX_SIZE / 2; i++)
            out[i] = shade2(out[i]);
    if (key >> MIX_LAMP & 63) {
        const uint32_t *const glow = (const uint32_t *)(const void *)lit_lamp[key & MIX_FAR ? 1 : 0][face][own];
        for (int i = 0; i < TEX_SIZE * TEX_SIZE / 2; i++)
            out[i] = blend2(glow[i], out[i], key >> MIX_LAMP & 63);
    }
}

static DRAW_CODE const uint16_t *mix_find(uint32_t key)
{
    const uint32_t set = lit_now == lit_open ? 0 : lit_now == lit_sharp ? 2 : 1, full = key | set << 16;
    const int band = (int)(key >> MIX_BAND & 15), tex = (int)(key & 0xFF);
    const int face = key & MIX_BED ? F_TOP : (int)(key >> 8 & 3);
    const uint32_t from = built[set][band][face / 2] << 6 | (key & MIX_SHADE ? sun_keep : 0);
    uint32_t h = (full * 2654435761u) >> 21;
    mix_last = key;
    while (mix_at[h].key && mix_at[h].key != full)
        h = (h + 1) & (MIX_HASH - 1);
    if (!mix_at[h].key) {
        if (mix_n == MIX_KEPT)             /* (never seen: a picture needs far fewer) */
            return mix_was = lit_now[band][face][key & MIX_BED ? BLOCK_TEX[B_WATER][0] : tex];
        mix_at[h].key = full, mix_at[h].no = (uint32_t)mix_n++, mix_at[h].from = ~from;
    }
    mix_was = mix_pix[mix_at[h].no];
    if (mix_at[h].from == from)
        return mix_was;
    mix_at[h].from = from;
    mix_make(key, (uint32_t *)(void *)mix_pix[mix_at[h].no]);
    return mix_was;
}

static HOT_WORD uint32_t near_far;
static HOT_WORD uint32_t bed_for, bed_was;          /* the last block of water asked about, and the answer */

static void mix_start(void)                /* a new picture: room for its own */
{
    mix_last = 0, bed_for = near_far = 0xFFFFFFFFu;
    if (mix_n > MIX_KEPT * 5 / 8)
        mix_n = 0, memset(mix_at, 0, sizeof mix_at);
}

/* the texture tex of a face in this band, with done done to it */
static inline const uint16_t *mix_tex(uint32_t done, int face, int tex, int band)
{
    if (!done)
        return lit_now[band][face][tex];
    const uint32_t key = done | (uint32_t)band << MIX_BAND | (done & MIX_BED ? 0 : (uint32_t)(face << 8 | tex));
    return key == mix_last ? mix_was : mix_find(key);
}

/* (for where it isn't asked often) */
static DRAW_CODE const uint16_t *mix_tex_of(uint32_t done, int face, int tex, int band)
{
    return mix_tex(done, face, tex, band);
}

/* Clear shallows: the bed shows through water less than CLEAR_DEEP blocks deep, less the
 * deeper it is and the further off (none past CLEAR_FAR: there the sky's sheen takes over).
 * What that does to the water's top block idx, far blocks off. */
#define CLEAR_DEEP 7
#define CLEAR_NEAR 14
#define CLEAR_FAR 34
HOT_WORD int render_clear = 1;
static DRAW_CODE uint32_t bed_done(const uint8_t *blocks, uint32_t idx, int far)
{
    static const uint8_t SHOWS[CLEAR_DEEP] = {0, 19, 15, 12, 9, 6, 3};
    int deep = 1;
    while (deep < CLEAR_DEEP && (idx & (WORLD_H - 1)) && blocks[idx - 1] == B_WATER)
        idx--, deep++;
    if (deep >= CLEAR_DEEP || !(idx & (WORLD_H - 1)))
        return 0;
    const int under = blocks[idx - 1], bed = BLOCK_TEX[under ? under : B_GRAVEL][0];
    const int k = ((far <= CLEAR_NEAR ? SHOWS[deep] : SHOWS[deep] * (CLEAR_FAR - far) / (CLEAR_FAR - CLEAR_NEAR)) + 1) / 2;
    return k ? MIX_BED | (uint32_t)k << 8 | (uint32_t)bed : 0;
}

/* ... and what the lamplight in the open cell n before a face does to it */
static DRAW_CODE uint32_t lamp_done(const Ray *r, uint32_t n, int far)
{
    const uint32_t i = LAMP_AT(n);
    if (!r->lamp_any[LAMP_SLOT(i)] || !r->lamp[i])
        return 0;
    const uint32_t k = ((uint32_t)(lamp_gain[r->lamp[i]] * lamp_far[far] >> 5) + 1) & ~1u;
    return k ? k << MIX_LAMP | (lamp_band[far] ? MIX_FAR : 0) : 0;
}

/* what the light does to a face of block b at idx, far blocks off, n the open cell before it */
static inline __attribute__((always_inline)) uint32_t
light_done(const Ray *r, uint32_t n, uint32_t idx, int face, Block b, uint32_t far)
{
    uint32_t done = IN_SHADE(r, n, b) ? MIX_SHADE : 0;
    if (__builtin_expect(r->lamp != 0, 0))
        done |= lamp_done(r, n, (int)far);
    if (face == F_TOP && __builtin_expect(b == B_WATER, 0) && far < CLEAR_FAR && render_clear) {
        if (bed_for != (idx << 6 | far))   /* (neighbours look at the same block) */
            bed_for = idx << 6 | far, bed_was = bed_done(r->blocks, idx, (int)far);
        done |= bed_was;
    }
    return done;
}

#ifdef SPLIT
/* Where a ray hit, for the pixels round it: how far off (0: nothing to split), where on the
 * face (across and down, whole blocks too), its texture and its corner shading. */
typedef struct {
    uint32_t t;
    fix u, v;
    const uint16_t *tex;
    int l;
} At;
static HOT_WORD At at;                              /* the last ray cast */
#define NOTE_AT(A, T, U, V, TEX) ((A).t = (T), (A).u = (U), (A).v = (V), (A).tex = (TEX), (A).l = 0)
#define NOTE_AO(A, L) ((A).l = (L))
#else
#define NOTE_AT(A, T, U, V, TEX) ((void)0)
#define NOTE_AO(A, L) ((void)0)
#endif

/* The colour of the face a ray hit. Kept out of the stepping loop so that loop's values
 * all fit in the ARM's registers. */
/* Built into each ray loop: 2.4% quicker on the calculator than calling it.
 * SHADE_CALL keeps it a function, for comparing. */
#ifndef SHADE_CALL
#define SHADE_ATTR inline __attribute__((always_inline))
#else
#define SHADE_ATTR DRAW_CODE
#endif
static SHADE_ATTR uint16_t shade_hit(const Ray *r, fix dx, fix dy, fix dz,
                                     uint32_t t, int face, Block b, uint32_t idx)
{
    fix hu, hv;
    int tex;
    if (face == F_X) {
        hu = r->oz + fmul(dz, (fix)t), hv = ~(r->oy + fmul(dy, (fix)t));
        tex = BLOCK_TEX[b][1];
    } else if (face == F_Z) {
        hu = r->ox + fmul(dx, (fix)t), hv = ~(r->oy + fmul(dy, (fix)t));
        tex = BLOCK_TEX[b][1];
    } else {
        hu = r->ox + fmul(dx, (fix)t), hv = r->oz + fmul(dz, (fix)t);
        tex = BLOCK_TEX[b][face == F_TOP ? 0 : 2];
    }
    const int u = (hu >> 12) & 15, v = (hv >> 12) & 15;
    /* the open cell in front of the face */
    const uint32_t n = face == F_X ? ao_x(idx, dx > 0 ? -1 : 1)
                     : face == F_Z ? ao_z(idx, dz > 0 ? -1 : 1)
                     : face == F_TOP ? idx + 1 : idx - 1;
    const uint16_t *const lit = mix_tex(light_done(r, n, idx, face, b, t >> 16), face, tex, band_now[t >> 16]);
    int l = 0;
    NOTE_AT(at, t, hu, hv, lit);
    if (t < r->ao_t) {
        /* its mask as kept, or worked out again */
        const uint32_t key = n << 2 | (uint32_t)face;
#ifdef AO_STATS
        ao_calls++;
#endif
        if (key != ao_key)
            ao_refresh(r, n, face, key);
        if (ao_mask) {
            l = (ao_bits[ao_mask][v >> 1] >> ((u >> 1) * 2)) & 3;
            NOTE_AO(at, l);
        }
    }
    if (r->split && t <= (uint32_t)(face & 2 ? SPLIT_SIDE : SPLIT_FLAT) << 16)
        return 0;                          /* (SPLIT_TO: split_ray draws it) */
    uint16_t c = lit[v * 16 + u];
    if (l)
        c = ao_dark(c, l);
    if (__builtin_expect(r->sheen, 0) && face == F_TOP && b == B_WATER && !r->mirror)
        c = sheen_mix(c, r->refl, r->sheen);
    if (__builtin_expect((int32_t)idx == r->target, 0))
        return lighten(c);
    return c;
}

/* Is cell base+y over all of its column's blocks? Asked before the block is read: most cells
 * a ray steps through are, and the heights of 32 columns fit in one cache line where the
 * blocks of one take two. cave_dir leaves it out: rock is over the camera there. */
#ifndef NO_COLS
#define COL_OPEN(base, y) ((unsigned)(y) >= cols[(base) >> WORLD_H_LOG])
#else
#define COL_OPEN(base, y) ((void)cols, 0)
#endif
/* Is there a block in cell base+y that this ray stops at? (sets b) */
/* in its column's empty stretch (world.h: bare)? wet: 0x7F for a camera in the water, else 0xFF */
#define BARE(base, y, wet) (bare = r->bare[(base) >> WORLD_H_LOG], (uint32_t)(y) - (bare & (wet)) < bare >> 8)
#define SOLID(base, y) (gaps ? !BARE(base, y, 0xFFu) && STOPS(base, y) : !COL_OPEN(base, y) && STOPS(base, y))
#define STOPS(base, y) ((!above || (unsigned)(y) < WORLD_H) && \
                        (b = blocks[(base) + (y)]) != 0 && !(skip_water && b == B_WATER))

/* The patch of size 2^LOG (world.h) holding the column at block index base. */
#define PATCH_OF(base, LOG) ((((base) >> (WORLD_XZ_LOG + WORLD_H_LOG + (LOG))) << \
                              (WORLD_XZ_LOG - (LOG))) | \
                             (((base) >> (WORLD_H_LOG + (LOG))) & ((WORLD_XZ >> (LOG)) - 1)))

/* Above everything in the 2^LOG patch the ray is in (height map MAP)? If it is still
 * above it where it leaves the patch, nothing in between can be hit, so jump straight
 * there and try again; otherwise go to FAIL. Each jump moves on by a whole patch and
 * nothing ever moves back, so this always ends.
 * The jump crosses the grid lines in between by counting them off with the running
 * distances tmx, tmy, tmz, exactly as single steps would (x and z before y at a tie),
 * so it lands where the steps would have, with no multiplying out of the position. */
#define JUMP(LOG, MAP, FAIL)                                                                \
    {                                                                                       \
        const int ptop = (MAP)[PATCH_OF(base, LOG)];                                        \
        if (y < ptop)                                                                       \
            goto FAIL;                                                                      \
        STAT(stat_tries++);                                                                 \
        const int m = (1 << (LOG)) - 1;                                                     \
        const int x0 = (int)(base >> (WORLD_XZ_LOG + WORLD_H_LOG));                         \
        const int z0 = (int)((base >> WORLD_H_LOG) & (WORLD_XZ - 1));                       \
        /* where it leaves the patch: tmx/tmz are the next column edges, and the patch edge \
         * is nx/nz columns further. A step over a 64th of the world is past any view       \
         * distance, so it is capped there to keep the sums in 32 bits. */                  \
        const int nx = sx > 0 ? m - (x0 & m) : x0 & m;                                      \
        const int nz = sz > 0 ? m - (z0 & m) : z0 & m;                                      \
        const uint32_t cap = T_INF >> 6;                                                    \
        const uint32_t ex = tmx + (uint32_t)nx * (tdx < cap ? tdx : cap);                   \
        const uint32_t ez = tmz + (uint32_t)nz * (tdz < cap ? tdz : cap);                   \
        uint32_t te = ex <= ez ? ex : ez;                                                   \
        if (te < t)                                                                         \
            te = t;                                    /* never back up */                  \
        const int far = te > tmax;                                                          \
        if (far)                                                                            \
            te = tmax;                                                                      \
        if (sy < 0 && tmy < te) {                                                           \
            /* going down: it dips into the patch if it crosses the plane y = ptop, the     \
             * (y - ptop + 1)th y line from here, before leaving */                         \
            const uint32_t k = (uint32_t)(y - ptop);                                        \
            if (k == 0 || (tdy < cap && tmy + k * tdy < te))                                \
                goto FAIL;                                                                  \
        }                                                                                   \
        if (far)                                                                            \
            return sky;                                                                     \
        STAT(stat_jumps++);                                                                 \
        t = te;                                                                             \
        if (ex <= ez) {                                                                     \
            const int x = (x0 + sx * (nx + 1)) & (WORLD_XZ - 1);    /* wraps round */      \
            tmx = ex + tdx;                                                                 \
            base = (uint32_t)x << (WORLD_XZ_LOG + WORLD_H_LOG) | (base & ~(~0u << (WORLD_XZ_LOG + WORLD_H_LOG)));\
            for (; tmz < te; tmz += tdz)               /* at most nz: stays in the patch */ \
                base += sz > 0 ? (uint32_t)WSTEP_Z : (uint32_t)-WSTEP_Z;                    \
            face = F_X;                                                                     \
        } else {                                                                            \
            const int z = (z0 + sz * (nz + 1)) & (WORLD_XZ - 1);    /* wraps round */      \
            tmz = ez + tdz;                                                                 \
            base = (base & ~((uint32_t)(WORLD_XZ - 1) << WORLD_H_LOG)) | (uint32_t)z << WORLD_H_LOG;\
            for (; tmx < te; tmx += tdx)               /* at most nx */                     \
                base += sx > 0 ? (uint32_t)WSTEP_X : (uint32_t)-WSTEP_X;                    \
            face = F_Z;                                                                     \
        }                                                                                   \
        for (; tmy < te; tmy += tdy) {                 /* going down: at most y - ptop */   \
            y += sy;                                                                        \
            if (sy > 0 && y >= top)                                                         \
                return r->up_sky;                                                           \
        }                                                                                   \
        if (SOLID(base, y))                                                                 \
            goto hit;                                                                       \
        goto try_jump;                                                                      \
    }

/* Flying over the ground: from the cell state (t, tmx, tmy, tmz, base, y), walk the grid
 * of 2^LOG patches (height map MAP) the way the step loop walks cells, while the ray stays
 * above each patch's top all the way across it. tpx/tpz are the distances at which it
 * leaves the current patch in x and z. When a patch can't be crossed (the ray is below its
 * top, or dips under it before leaving), rebuild the cell state where the ray entered that
 * patch and step from there. The patch edge crossed tells one coordinate; the other is
 * found by counting back from the patch's far edge (at most 2^LOG - 1 lines). y is kept
 * cell-exact all the way by counting y lines off. Ties go as in the step loop. */
/* GAPS (when gaps, in the place of MAP): a cavern's floor and its roof, from where on nothing is
 * known to be empty either (world.h) */
#define FLY(LOG, MAP, GAPS, FAIL)                                                               \
    {                                                                                       \
        const int m = (1 << (LOG)) - 1;                                                     \
        const uint32_t cap = T_INF >> 6;                                                    \
        const uint32_t cx = tdx < cap ? tdx : cap, cz = tdz < cap ? tdz : cap;              \
        int px = (int)(base >> (WORLD_XZ_LOG + WORLD_H_LOG));                               \
        int pz = (int)((base >> WORLD_H_LOG) & (WORLD_XZ - 1));                             \
        uint32_t tpx = tmx + (uint32_t)(sx > 0 ? m - (px & m) : px & m) * cx;               \
        uint32_t tpz = tmz + (uint32_t)(sz > 0 ? m - (pz & m) : pz & m) * cz;               \
        px >>= (LOG);                                                                       \
        pz >>= (LOG);                                                                       \
        int via = -1;                                  /* edge it entered by: none yet */   \
        const uint32_t tmx0 = tmx, tmz0 = tmz, base0 = base;                                \
        uint32_t tt = t;                               /* where it entered this patch */    \
        for (;;) {                                                                          \
            const uint32_t pat = ((uint32_t)px << (WORLD_XZ_LOG - (LOG))) | (uint32_t)pz;  \
            const int both = gaps ? (GAPS)[pat] : (MAP)[pat], ptop = gaps ? both & 0xFF : both;\
            FT("patch %d,%d top %d  y %d tmy %u  tpx %u tpz %u  tt %u\n", px, pz, ptop, y, tmy,\
               tpx, tpz, tt);                                                               \
            const int roof = both >> 8;                                                    \
            if (y < ptop || (gaps && y >= roof))                                            \
                break;                                                                      \
            STAT(stat_tries++);                                                             \
            uint32_t te = tpx <= tpz ? tpx : tpz;                                           \
            const int far = te > tmax;                                                      \
            if (far)                                                                        \
                te = tmax;                                                                  \
            if (sy < 0 && tmy < te) {                                                      \
                const uint32_t k = (uint32_t)(y - ptop);                                    \
                if (k == 0 || (tdy < cap && tmy + k * tdy < te))                           \
                    break;                             /* dips into this patch */           \
            }                                                                               \
            if (gaps && sy > 0 && tmy < te) {                                               \
                const uint32_t k = (uint32_t)(roof - 1 - y);                                \
                if (k == 0 || (tdy < cap && tmy + k * tdy < te))                           \
                    break;                             /* rises into its roof */            \
            }                                                                               \
            if (far)                                                                        \
                return sky;                                                                 \
            STAT(stat_jumps++);                                                             \
            if (tpx <= tpz) {                                                               \
                px += sx;                                                                   \
                px &= (WORLD_XZ >> (LOG)) - 1;            /* wraps round the window */      \
                tpx += cx << (LOG);                                                         \
                via = 0;                                                                    \
            } else {                                                                        \
                pz += sz;                                                                   \
                pz &= (WORLD_XZ >> (LOG)) - 1;            /* wraps round the window */      \
                tpz += cz << (LOG);                                                         \
                via = 1;                                                                    \
            }                                                                               \
            tt = te;                                                                        \
            for (; tmy < te; tmy += tdy) {                                                 \
                y += sy;                                                                    \
                if (sy > 0 && y >= top)                                                     \
                    return r->up_sky;                                                       \
            }                                                                               \
        }                                                                                   \
        if (via < 0)                                                                        \
            goto FAIL;                                 /* still in the first patch */       \
        t = tt;                                                                             \
        int x, z;                                                                           \
        if (via == 0) {                                                                     \
            x = sx > 0 ? px << (LOG) : (px << (LOG)) + m;                                   \
            tmx = tpx - (uint32_t)m * cx;                                                   \
            if (tdz >= cap) {                          /* one z line at most in view */     \
                z = (int)((base0 >> WORLD_H_LOG) & (WORLD_XZ - 1));                         \
                tmz = tmz0;                                                                 \
                if (tmz0 < tt)                         /* z lines at tt come after x */     \
                    z += sz, tmz += tdz;                                                    \
            } else {                                                                        \
                uint32_t v = tpz;                                                           \
                int j = 0;                                                                  \
                while (j < m && v >= tt + cz)                                               \
                    v -= cz, j++;                                                           \
                tmz = v;                                                                    \
                z = sz > 0 ? (pz << (LOG)) + m - j : (pz << (LOG)) + j;                     \
            }                                                                               \
            face = F_X;                                                                     \
        } else {                                                                            \
            z = sz > 0 ? pz << (LOG) : (pz << (LOG)) + m;                                   \
            tmz = tpz - (uint32_t)m * cz;                                                   \
            if (tdx >= cap) {                          /* one x line at most in view */     \
                x = (int)(base0 >> (WORLD_XZ_LOG + WORLD_H_LOG));                           \
                tmx = tmx0;                                                                 \
                if (tmx0 <= tt)                        /* x lines at tt came first */       \
                    x += sx, tmx += tdx;                                                    \
            } else {                                                                        \
                uint32_t v = tpx;                                                           \
                int j = 0;                                                                  \
                while (j < m && v > tt + cx)                                                \
                    v -= cx, j++;                                                           \
                tmx = v;                                                                    \
                x = sx > 0 ? (px << (LOG)) + m - j : (px << (LOG)) + j;                     \
            }                                                                               \
            face = F_Z;                                                                     \
        }                                                                                   \
        base = WIDX(x, 0, z);                                                               \
        if (SOLID(base, y))                                                                 \
            goto hit;                                                                       \
        goto FAIL;                                                                          \
    }

#define FLY_UP(LOG, MAP, CLOG, CMAP, FAIL)                                                  \
    {                                                                                       \
        const int m = (1 << (LOG)) - 1;                                                     \
        const uint32_t cap = T_INF >> 6;                                                    \
        const uint32_t cx = tdx < cap ? tdx : cap, cz = tdz < cap ? tdz : cap;              \
        int px = (int)(base >> (WORLD_XZ_LOG + WORLD_H_LOG));                               \
        int pz = (int)((base >> WORLD_H_LOG) & (WORLD_XZ - 1));                             \
        uint32_t tpx = tmx + (uint32_t)(sx > 0 ? m - (px & m) : px & m) * cx;               \
        uint32_t tpz = tmz + (uint32_t)(sz > 0 ? m - (pz & m) : pz & m) * cz;               \
        px >>= (LOG);                                                                       \
        pz >>= (LOG);                                                                       \
        int via = -1;                                  /* edge it entered by: none yet */   \
        const uint32_t tmx0 = tmx, tmz0 = tmz, base0 = base;                                \
        uint32_t tt = t;                               /* where it entered this patch */    \
        const int R = (CLOG) - (LOG), sub = (1 << R) - 1;                                   \
        uint32_t tqx, tqz;                                                                  \
        int qx, qz;                                                                         \
    fly_fine:                                                                               \
        for (;;) {                                                                          \
            const int ptop = (MAP)[((uint32_t)px << (WORLD_XZ_LOG - (LOG))) | (uint32_t)pz];\
            FT("patch %d,%d top %d  y %d tmy %u  tpx %u tpz %u  tt %u\n", px, pz, ptop, y, tmy,\
               tpx, tpz, tt);                                                               \
            if (y < ptop)                                                                   \
                break;                                                                      \
            STAT(stat_tries++);                                                             \
            uint32_t te = tpx <= tpz ? tpx : tpz;                                           \
            const int far = te > tmax;                                                      \
            if (far)                                                                        \
                te = tmax;                                                                  \
            if (sy < 0 && tmy < te) {                                                       \
                const uint32_t k = (uint32_t)(y - ptop);                                    \
                if (k == 0 || (tdy < cap && tmy + k * tdy < te))                            \
                    break;                             /* dips into this patch */           \
            }                                                                               \
            if (far)                                                                        \
                return sky;                                                                 \
            STAT(stat_jumps++);                                                             \
            if (tpx <= tpz) {                                                               \
                px += sx;                                                                   \
                px &= (WORLD_XZ >> (LOG)) - 1;            /* wraps round the window */      \
                tpx += cx << (LOG);                                                         \
                via = 0;                                                                    \
            } else {                                                                        \
                pz += sz;                                                                   \
                pz &= (WORLD_XZ >> (LOG)) - 1;            /* wraps round the window */      \
                tpz += cz << (LOG);                                                         \
                via = 1;                                                                    \
            }                                                                               \
            tt = te;                                                                        \
            for (; tmy < te; tmy += tdy) {                                                  \
                y += sy;                                                                    \
                if (sy > 0 && y >= top)                                                     \
                    return r->up_sky;                                                       \
            }                                                                               \
            /* entered a big patch the ray is above: fly over big patches */                \
            if ((via == 0 ? (px & sub) == (sx > 0 ? 0 : sub) : (pz & sub) == (sz > 0 ? 0 : sub)) &&\
                y >= (CMAP)[((uint32_t)(px >> R) << (WORLD_XZ_LOG - (CLOG))) | (uint32_t)(pz >> R)])\
                goto fly_up;                                                                \
        }                                                                                   \
        if (0) {                                                                            \
        fly_up:                                                                             \
            if (tdx >= cap || tdz >= cap)              /* nearly along an axis: rare, stay */\
                goto fly_fine;                                                              \
            qx = px >> R, qz = pz >> R;                                                     \
            if (via == 0) {                                                                 \
                tqx = tpx + (uint32_t)sub * (cx << (LOG));                                  \
                tqz = tpz + (uint32_t)(sz > 0 ? sub - (pz & sub) : pz & sub) * (cz << (LOG));\
            } else {                                                                        \
                tqz = tpz + (uint32_t)sub * (cz << (LOG));                                  \
                tqx = tpx + (uint32_t)(sx > 0 ? sub - (px & sub) : px & sub) * (cx << (LOG));\
            }                                                                               \
            for (;;) {                                                                      \
                const int ptop = (CMAP)[((uint32_t)qx << (WORLD_XZ_LOG - (CLOG))) | (uint32_t)qz];\
                if (y < ptop)                                                               \
                    break;                                                                  \
                STAT(stat_tries++);                                                         \
                uint32_t te = tqx <= tqz ? tqx : tqz;                                       \
                const int far = te > tmax;                                                  \
                if (far)                                                                    \
                    te = tmax;                                                              \
                if (sy < 0 && tmy < te) {                                                   \
                    const uint32_t k = (uint32_t)(y - ptop);                                \
                    if (k == 0 || (tdy < cap && tmy + k * tdy < te))                        \
                        break;                                                              \
                }                                                                           \
                if (far)                                                                    \
                    return sky;                                                             \
                STAT(stat_jumps++);                                                         \
                if (tqx <= tqz) {                                                           \
                    qx += sx;                                                               \
                    qx &= (WORLD_XZ >> (CLOG)) - 1;            /* wraps round the window */ \
                    tqx += cx << (CLOG);                                                    \
                    via = 0;                                                                \
                } else {                                                                    \
                    qz += sz;                                                               \
                    qz &= (WORLD_XZ >> (CLOG)) - 1;            /* wraps round the window */ \
                    tqz += cz << (CLOG);                                                    \
                    via = 1;                                                                \
                }                                                                           \
                tt = te;                                                                    \
                for (; tmy < te; tmy += tdy) {                                              \
                    y += sy;                                                                \
                    if (sy > 0 && y >= top)                                                 \
                        return r->up_sky;                                                   \
                }                                                                           \
            }                                                                               \
            /* back to small patches where it entered big patch (qx, qz): the edge crossed  \
             * gives one, counting back from the big patch's far edge (at most sub) the other */\
            if (via == 0) {                                                                 \
                px = sx > 0 ? qx << R : (qx << R) + sub;                                    \
                tpx = tqx - (uint32_t)sub * (cx << (LOG));                                  \
                uint32_t v = tqz;                                                           \
                int j = 0;                                                                  \
                while (j < sub && v >= tt + (cz << (LOG)))                                  \
                    v -= cz << (LOG), j++;                                                  \
                tpz = v;                                                                    \
                pz = sz > 0 ? (qz << R) + sub - j : (qz << R) + j;                          \
            } else {                                                                        \
                pz = sz > 0 ? qz << R : (qz << R) + sub;                                    \
                tpz = tqz - (uint32_t)sub * (cz << (LOG));                                  \
                uint32_t v = tqx;                                                           \
                int j = 0;                                                                  \
                while (j < sub && v > tt + (cx << (LOG)))                                   \
                    v -= cx << (LOG), j++;                                                  \
                tpx = v;                                                                    \
                px = sx > 0 ? (qx << R) + sub - j : (qx << R) + j;                          \
            }                                                                               \
            goto fly_fine;                                                                  \
        }                                                                                   \
        if (via < 0)                                                                        \
            goto FAIL;                                 /* still in the first patch */       \
        t = tt;                                                                             \
        int x, z;                                                                           \
        if (via == 0) {                                                                     \
            x = sx > 0 ? px << (LOG) : (px << (LOG)) + m;                                   \
            tmx = tpx - (uint32_t)m * cx;                                                   \
            if (tdz >= cap) {                          /* one z line at most in view */     \
                z = (int)((base0 >> WORLD_H_LOG) & (WORLD_XZ - 1));                         \
                tmz = tmz0;                                                                 \
                if (tmz0 < tt)                         /* z lines at tt come after x */     \
                    z += sz, tmz += tdz;                                                    \
            } else {                                                                        \
                uint32_t v = tpz;                                                           \
                int j = 0;                                                                  \
                while (j < m && v >= tt + cz)                                               \
                    v -= cz, j++;                                                           \
                tmz = v;                                                                    \
                z = sz > 0 ? (pz << (LOG)) + m - j : (pz << (LOG)) + j;                     \
            }                                                                               \
            face = F_X;                                                                     \
        } else {                                                                            \
            z = sz > 0 ? pz << (LOG) : (pz << (LOG)) + m;                                   \
            tmz = tpz - (uint32_t)m * cz;                                                   \
            if (tdx >= cap) {                          /* one x line at most in view */     \
                x = (int)(base0 >> (WORLD_XZ_LOG + WORLD_H_LOG));                           \
                tmx = tmx0;                                                                 \
                if (tmx0 <= tt)                        /* x lines at tt came first */       \
                    x += sx, tmx += tdx;                                                    \
            } else {                                                                        \
                uint32_t v = tpx;                                                           \
                int j = 0;                                                                  \
                while (j < m && v > tt + cx)                                                \
                    v -= cx, j++;                                                           \
                tmx = v;                                                                    \
                x = sx > 0 ? (px << (LOG)) + m - j : (px << (LOG)) + j;                     \
            }                                                                               \
            face = F_Z;                                                                     \
        }                                                                                   \
        base = WIDX(x, 0, z);                                                               \
        if (SOLID(base, y))                                                                 \
            goto hit;                                                                       \
        goto FAIL;                                                                          \
    }

/* Which way rays cross open ground: FLIGHT 1 flies over the patches of height map
 * FLY_LEVEL (world.h: 0 is 16 x 16, 1 is 8 x 8, 2 is 4 x 4); FLIGHT 0 is the older one
 * patch at a time jumps, 16 x 16 then 8 x 8. Rays try again on entering each patch of
 * ENTRY_LOG's size. */
#ifndef FLIGHT
#define FLIGHT 1
#endif
#ifndef FLY_LEVEL
#define FLY_LEVEL 2
#endif
/* FLY_UP_LEVEL: while flying, climb to that level's bigger patches on entering one the ray
 * is above, and drop back to FLY_LEVEL's where it can't cross one; -1 for no climbing.
 * Off: on the calculator it is quicker only from high up, and slower on the ground. */
#ifndef FLY_UP_LEVEL
#define FLY_UP_LEVEL -1
#endif
#if FLIGHT
#define ENTRY_LOG TOP_LOG(FLY_LEVEL)
#else
#define ENTRY_LOG TOP_LOG(1)
#endif

/* Rays filled in rather than cast: on in the
 * game; NO_FILL casts every ray (the flight checks compare flying with stepping ray by ray).
 * See fill_row. */
#ifndef NO_FILL
#define FILL_RAYS
/* What the last ray hit: the block face, packed as cell << 10 | face << 8 | block (the cell
 * is 22 bits), or one of these. */
static HOT_WORD uint32_t hit;
#define NO_HIT 0xFFFFFFFFu         /* nothing to fill from */
#define FAR_HIT 0xFFFFFFFEu        /* beyond far_t, where a texture is one flat colour */
#define SKY_HIT 0xFFFFFFFDu        /* the sky (not in the cave loop: NO_HIT there) */
#define FAR_WET 0xFFFFFFFCu        /* FAR_HIT, but water */
#define NOTE_HIT(cell, f, blk, t) \
    (hit = (t) > r->far_t ? ((blk) == B_WATER ? FAR_WET : FAR_HIT) : (uint32_t)(cell) << 10 | (uint32_t)(f) << 8 | (blk))
/* bits of a hit that say which plane its face lies in (and which face), by face */
static const uint32_t PLANE_OF[4] = {
    0x300u | (uint32_t)(WORLD_H - 1) << 10, 0x300u | (uint32_t)(WORLD_H - 1) << 10,
    0x300u | (uint32_t)(WORLD_XZ - 1) << (10 + WORLD_XZ_LOG + WORLD_H_LOG),
    0x300u | (uint32_t)(WORLD_XZ - 1) << (10 + WORLD_H_LOG)};
/* Hits of the same side of blocks, in one plane (near_look goes on from there) */
#define SAME_PLANE(a, b) ((a) < FAR_WET && (b) < FAR_WET && !(((a) ^ (b)) & PLANE_OF[(a) >> 8 & 3]))
#define FAR(h) ((h) >= FAR_WET && (h) != NO_HIT)
/* May the ray between two far ones be filled? Only when both hit land or both the sky, in
 * much the same colour: averaging any two smeared trees and hill edges from LOD_FAR on. In
 * the evening all colours are closer to each other, so much the same is half as far apart
 * (r->like: for a moment at dusk distant grass and earth ran into one). */
#define FAR_LIKE(ha, hb, ca, cb) (FAR(ha) && (ha) == (hb) && !(((ca) ^ (cb)) & r->like))
/* A row's hits and colours, kept for the rows filled from it */
typedef struct {
    uint32_t hit[SCREEN_W];
    uint16_t c[SCREEN_W];
} RowHits;
#else
#define NOTE_HIT(cell, f, blk, t) ((void)0)
#endif
#ifndef NO_FAR
/* Which render pixels the rays left as sky: the far land is drawn into those. A bit each,
 * eight pixels of a row to a byte, and a strip of eight columns after another, each from the
 * top row down: far_draw works strip by strip and finds all it needs in a few cache lines.
 * (Reading the picture back would be a cache miss a pixel, as nothing written is taken in.)
 * far_mark: this row's first byte, the next strip's far_rows on; far_mark_x: a span's first
 * column. */
#define far_mask (hot->far_mask)
static HOT_WORD uint8_t *far_mark;
static HOT_WORD int far_rows, far_mark_x;
#endif

/* A ray between others that all went `begin` far (16.16) and met nothing can start there: what
 * it would step through before is what they went past on both sides of it (only the corner of a
 * block could slip between, as between the posts of a square). 0: from the eye. */
static HOT_WORD uint32_t begin;
static HOT_WORD struct { uint32_t tmx, tmy, tmz, base; int y; } from;
/* The state the stepping would have there, counted in whole lines as it counts them; 0 if there is
 * something in that very cell after all: from the eye then. */
static DRAW_CODE int begin_there(const Ray *r, fix dx, fix dy, fix dz, uint32_t tdx, uint32_t tdy, uint32_t tdz)
{
    const fix t = (fix)begin;
    const int x = (r->ox + fmul(dx, t)) >> 16, y = (r->oy + fmul(dy, t)) >> 16, z = (r->oz + fmul(dz, t)) >> 16;
    if ((unsigned)y >= (unsigned)r->top)
        return 0;
    const uint32_t base = WIDX(x, 0, z);
    uint32_t bare;
    if (r->cave ? !BARE(base, y, r->skip_water ? 0x7Fu : 0xFFu) : (unsigned)y < r->cols[base >> WORLD_H_LOG]) {
        const uint8_t b = r->blocks[base + (uint32_t)y];
        if (b && !(r->skip_water && b == B_WATER))
            return 0;
    }
    const int jx = dx > 0 ? x - r->x : r->x - x, jy = dy > 0 ? y - r->y : r->y - y, jz = dz > 0 ? z - r->z : r->z - z;
    from.tmx = mul16(dx > 0 ? (uint32_t)(FIX_ONE - r->fx) : (uint32_t)r->fx, tdx) + (uint32_t)jx * tdx;
    from.tmy = mul16(dy > 0 ? (uint32_t)(FIX_ONE - r->fy) : (uint32_t)r->fy, tdy) + (uint32_t)jy * tdy;
    from.tmz = mul16(dz > 0 ? (uint32_t)(FIX_ONE - r->fz) : (uint32_t)r->fz, tdz) + (uint32_t)jz * tdz;
    from.base = base, from.y = y;
    return 1;
}
#define BEGIN_THERE                                                                         \
    if (begin && begin_there(r, dx, dy, dz, tdx, tdy, tdz)) {                               \
        tmx = from.tmx, tmy = from.tmy, tmz = from.tmz, base = from.base, y = from.y, t = begin;\
    } else {                                                                                \
        tmx = mul16(sx > 0 ? (uint32_t)(FIX_ONE - r->fx) : (uint32_t)r->fx, tdx);           \
        tmy = mul16(sy > 0 ? (uint32_t)(FIX_ONE - r->fy) : (uint32_t)r->fy, tdy);           \
        tmz = mul16(sz > 0 ? (uint32_t)(FIX_ONE - r->fz) : (uint32_t)r->fz, tdz);           \
    }

/* Colour seen along direction (dx,dy,dz), whose signs are sx, sy, sz: constants once
 * inlined, so each of the 8 directions gets its own lean copy of the loop. tdy is
 * inverse(dy), shared by the whole row. The column is tracked only by its block index
 * `base` (x and z live in its bits), so the loop needs few registers. */
static inline __attribute__((always_inline)) uint16_t
cast_dir(const Ray *r, fix dx, fix dy, fix dz, uint32_t tdy, uint16_t sky,
         const int sx, const int sy, const int sz, const int above, const int gaps)
{
    const uint32_t tdx = inverse(dx), tdz = inverse(dz);
    uint32_t tmx, tmy, tmz;
    const uint32_t tmax = r->tmax;
    const uint8_t *const blocks = r->blocks, *const cols = r->cols;
    const int top = r->top, skip_water = r->skip_water;
    uint32_t base = r->base, t = 0;
    int y = r->y, face = F_X;
    uint8_t b = 0;
    uint32_t bare = 0;
    (void)bare;
    STAT(stat_rays++);
#ifdef FLY_TRACE
    fly_count++;
    FT("ray d %d %d %d  start base %u y %d  tmx %u tmy %u tmz %u tdx %u tdy %u tdz %u\n", dx, dy, dz,
       base, y, tmx, tmy, tmz, tdx, tdy, tdz);
#endif

    if (sy > 0 && y >= top)
        return r->up_sky;
    BEGIN_THERE
    if (begin)
        goto next;
    goto try_jump;

    /* The x and z steps check the distance limit; y steps don't need to, as they end at
     * the top of the world or the floor, and a hit is checked against it anyway. */
next:
    STAT(stat_steps++);
    FT("  cell %u,%u y %d  t %u tmx %u tmy %u tmz %u\n", base >> 14, (base >> 6) & 255, y, t, tmx, tmy, tmz);
    if (tmx <= tmy && tmx <= tmz) {
        t = tmx;
        if (t > tmax)
            return sky;
        base += sx > 0 ? (uint32_t)WSTEP_X : (uint32_t)-WSTEP_X;
        base &= WORLD_VOLUME - 1;                      /* x wraps round the window */
        tmx += tdx;
        if (SOLID(base, y)) {
            face = F_X;
            goto hit;
        }
        if (((base >> (WORLD_XZ_LOG + WORLD_H_LOG)) & ((1u << ENTRY_LOG) - 1)) ==
            (sx > 0 ? 0u : (1u << ENTRY_LOG) - 1))
            goto try_jump;                             /* entered a new patch */
        goto next;
    }
    /* at a tie the order is x, then z, then y: the flights cross patch edges before y lines
     * at the same moment, and with this order they draw exactly what stepping does */
    if (tmy < tmz) {
        t = tmy;
        y += sy;
        tmy += tdy;
        if (sy > 0) {
            if (y >= top)
                return r->up_sky;
            if (SOLID(base, y)) {
                face = F_BOTTOM;
                goto hit;
            }
        } else {
            if (y < 0) {
                if (r->dark)
                    return sky;                        /* (out of the bottom: it goes on in the dark) */
                b = B_STONE;
                face = F_TOP;
                goto hit;
            }
            if (SOLID(base, y)) {
                face = F_TOP;
                goto hit;
            }
        }
        goto next;
    }
    t = tmz;
    if (t > tmax)
        return sky;
    base += sz > 0 ? (uint32_t)WSTEP_Z : (uint32_t)-WSTEP_Z;
    if (((base >> WORLD_H_LOG) & (WORLD_XZ - 1)) == (sz > 0 ? 0u : WORLD_XZ - 1u))
        base -= sz > 0 ? (uint32_t)WSTEP_X : (uint32_t)-WSTEP_X;  /* z wraps: undo x's carry */
    tmz += tdz;
    if (SOLID(base, y)) {
        face = F_Z;
        goto hit;
    }
    if (((base >> WORLD_H_LOG) & ((1u << ENTRY_LOG) - 1)) == (sz > 0 ? 0u : (1u << ENTRY_LOG) - 1))
        goto try_jump;
    goto next;

    /* entered a new patch of the finest size: try the biggest jump first */
try_jump:
#if FLIGHT && FLY_UP_LEVEL >= 0
    FLY_UP(TOP_LOG(FLY_LEVEL), r->tops[FLY_LEVEL], TOP_LOG(FLY_UP_LEVEL), r->tops[FLY_UP_LEVEL], next)
#elif FLIGHT
    FLY(TOP_LOG(FLY_LEVEL), r->tops[FLY_LEVEL], r->gaps, next)
#else
    JUMP(TOP_LOG(0), r->tops[0], try_1)
try_1:
    JUMP(TOP_LOG(1), r->tops[1], next)
#endif

hit:
    FT("  HIT cell %u,%u y %d block %d face %d t %u\n", base >> 14, (base >> 6) & 255, y, b, face, t);
#ifdef FLY_TRACE
    fly_hitc[fly_count] = base + (uint32_t)y, fly_hitt[fly_count] = t;
#endif
    if (t > tmax)
        return sky;
#ifdef FILL_RAYS
    if (y >= 0)
        NOTE_HIT(base + (uint32_t)y, face, b, t);
    else
        hit = NO_HIT;
#endif
    return shade_hit(r, dx, dy, dz, t, face, b, base + (uint32_t)(y < 0 ? 0 : y));
}

/* The same colour as cast_dir gives, for a camera underground: rock is over the camera,
 * so few rays rise over the land and flights over patches would nearly always fail; plain
 * stepping without trying them is quickest there. */
static inline __attribute__((always_inline)) uint16_t
cave_dir(const Ray *r, fix dx, fix dy, fix dz, uint32_t tdy, uint16_t sky,
         const int sx, const int sy, const int sz)
{
    const uint32_t tdx = inverse(dx), tdz = inverse(dz);
    uint32_t tmx, tmy, tmz;
    const uint32_t tmax = r->tmax;
    const uint8_t *const blocks = r->blocks;
    const int top = r->top, skip_water = r->skip_water, above = 0;
    uint32_t base = r->base, t = 0;
    int y = r->y, face = F_X;
    uint8_t b = 0;
    uint32_t bare;
    const uint32_t wet = skip_water ? 0x7Fu : 0xFFu;
    STAT(stat_rays++);

    if (sy > 0 && y >= top)
        return r->up_sky;
    BEGIN_THERE
    for (;;) {
        STAT(stat_steps++);
        if (tmx <= tmy && tmx <= tmz) {         /* ties: x, then z, then y, as cast_dir */
            t = tmx;
            if (t > tmax)
                return sky;
            base += sx > 0 ? (uint32_t)WSTEP_X : (uint32_t)-WSTEP_X;
            base &= WORLD_VOLUME - 1;
            tmx += tdx;
            if (!BARE(base, y, wet) && STOPS(base, y)) {
                face = F_X;
                break;
            }
        } else if (tmy < tmz) {
            t = tmy;
            y += sy;
            tmy += tdy;
            if (sy > 0) {
                if (y >= top)
                    return r->up_sky;
                if (!BARE(base, y, wet) && STOPS(base, y)) {
                    face = F_BOTTOM;
                    break;
                }
            } else {
                if (y < 0)
                    return sky;                 /* (as r->dark: there is only rock and cave here) */
                if (!BARE(base, y, wet) && STOPS(base, y)) {
                    face = F_TOP;
                    break;
                }
            }
        } else {
            t = tmz;
            if (t > tmax)
                return sky;
            base += sz > 0 ? (uint32_t)WSTEP_Z : (uint32_t)-WSTEP_Z;
            if (((base >> WORLD_H_LOG) & (WORLD_XZ - 1)) == (sz > 0 ? 0u : WORLD_XZ - 1u))
                base -= sz > 0 ? (uint32_t)WSTEP_X : (uint32_t)-WSTEP_X;
            tmz += tdz;
            if (!BARE(base, y, wet) && STOPS(base, y)) {
                face = F_Z;
                break;
            }
        }
    }
    if (t > tmax)
        return sky;
#ifdef FILL_RAYS
    if (y >= 0)
        NOTE_HIT(base + (uint32_t)y, face, b, t);
    else
        hit = NO_HIT;
#endif
    return shade_hit(r, dx, dy, dz, t, face, b, base + (uint32_t)(y < 0 ? 0 : y));
}

#ifdef FILL_RAYS
/* The row's last top or bottom face filled: all of a row's rays climb alike, so the plane
 * is as far for each of them. Its hit without x and z, distance and texture. */
static HOT_WORD uint32_t flat_key, flat_t;

/* The colour of the ray (dx, r->dy, dz) between two rays that hit the same face in the same
 * plane (ha, hb: SAME_PLANE), as 0x10000 | colour with its own hit in `hit`; or 0 if
 * it must be cast. What lies between them is in that plane too: where
 * this ray meets the plane, the cell there must be one of the two, or else be looked at:
 * a block, with nothing in front of it. That leaves only something standing between
 * the camera and the plane that both rays passed by; see WIDE_T for how thin that can be.
 * The distance is counted the way the stepping does it (the first grid line's, then whole
 * steps), so it is the very value a cast would reach, and the colour the same. Beyond lim: 0. */
#ifndef SPLIT
typedef int At;
#endif
static HOT_WORD uint32_t near_hit;        /* the block near_look last found, how far off, and its texture */
static HOT_WORD const uint16_t *near_tex;
/* (colour 0: only where it hits: hit and *o, and for a side *turn = inverse(dx or dz)) */
static inline __attribute__((always_inline)) uint32_t
near_look(const Ray *r, fix dx, fix dz, uint32_t ha, uint32_t hb, uint32_t lim, const int colour,
          At *o, uint32_t *turn)
{
    (void)o, (void)turn;
    const uint32_t ca = ha >> 10, cb = hb >> 10;
    const int face = (ha >> 8) & 3;
    uint32_t b = (uint8_t)ha;
    uint32_t t, cell = ca, n;
    int u, v;
    const uint16_t *tex;
    if (face == F_TOP || face == F_BOTTOM) {
        const uint32_t key = ha & PLANE_OF[F_TOP];
        if (key != flat_key) {
            const int c = (int)(ca & (WORLD_H - 1)), j = r->dy > 0 ? c - r->y : r->y - c;
            const uint32_t frac = r->dy > 0 ? (uint32_t)(FIX_ONE - r->fy) : (uint32_t)r->fy;
            flat_key = key;
            flat_t = j < 1 || r->tdy >= (T_INF >> 6) ? T_INF
                                                     : mul16(frac, r->tdy) + (uint32_t)(j - 1) * r->tdy;
        }
        t = flat_t;
        if (t > lim)
            return 0;
        const fix hx = r->ox + fmul(dx, (fix)t), hz = r->oz + fmul(dz, (fix)t);
        u = (hx >> 12) & 15;
        v = (hz >> 12) & 15;
        NOTE_AT(*o, t, hx, hz, 0);
        if (ca != cb)
            cell = WIDX(hx >> 16, ca & (WORLD_H - 1), hz >> 16);
        n = face == F_TOP ? cell + 1 : cell - 1;
    } else {
        uint32_t td, frac;
        int j;
        if (face == F_X) {
            td = inverse(dx);
            frac = dx > 0 ? (uint32_t)(FIX_ONE - r->fx) : (uint32_t)r->fx;
            const int c = (int)(ca >> (WORLD_XZ_LOG + WORLD_H_LOG));
            j = (dx > 0 ? c - r->x : r->x - c) & (WORLD_XZ - 1);
        } else {
            td = inverse(dz);
            frac = dz > 0 ? (uint32_t)(FIX_ONE - r->fz) : (uint32_t)r->fz;
            const int c = (int)((ca >> WORLD_H_LOG) & (WORLD_XZ - 1));
            j = (dz > 0 ? c - r->z : r->z - c) & (WORLD_XZ - 1);
        }
        if (j < 1 || j > VIEW_BLOCKS + 1 || td >= (T_INF >> 6))
            return 0;
        t = mul16(frac, td) + (uint32_t)(j - 1) * td;
        if (t > lim)
            return 0;
        const fix hy = r->oy + fmul(r->dy, (fix)t);
        const fix hs = face == F_X ? r->oz + fmul(dz, (fix)t) : r->ox + fmul(dx, (fix)t);
        u = (hs >> 12) & 15;
        v = 15 - ((hy >> 12) & 15);
        if (ca != cb) {
            if ((uint32_t)hy >= (uint32_t)FIX(WORLD_H))
                return 0;
            cell = face == F_X ? WIDX(ca >> (WORLD_XZ_LOG + WORLD_H_LOG), hy >> 16, hs >> 16)
                               : WIDX(hs >> 16, hy >> 16, ca >> WORLD_H_LOG);
        }
        n = face == F_X ? ao_x(cell, dx > 0 ? -1 : 1) : ao_z(cell, dz > 0 ? -1 : 1);
        NOTE_AT(*o, t, hs, ~hy, 0);
        *turn = td;
    }
    if (cell != ca) {
        if (cell == cb) {
            b = (uint8_t)hb;
        } else {
            b = r->blocks[cell];
            if (!b || (b == B_WATER && r->skip_water) || r->blocks[n] != B_AIR)
                return 0;
        }
    }
    hit = cell << 10 | (ha & 0x300u) | b;
    if (hit != near_hit || t >> 16 != near_far) {         /* (the last ray's block, mostly) */
        near_hit = hit, near_far = t >> 16;
        near_tex = mix_tex(light_done(r, n, cell, face, (Block)b, t >> 16), face,
                           BLOCK_TEX[b][face == F_TOP ? 0 : face == F_BOTTOM ? 2 : 1], band_now[t >> 16]);
    }
    tex = near_tex;
#ifdef SPLIT
    o->tex = tex;
#endif
    uint16_t c = colour ? tex[v * 16 + u] : 0;
    if (t < r->ao_t) {
        const uint32_t key = n << 2 | (uint32_t)face;
        if (key != ao_key)
            ao_refresh(r, n, face, key);
        if (ao_mask) {
            const int l = (ao_bits[ao_mask][v >> 1] >> ((u >> 1) * 2)) & 3;
            NOTE_AO(*o, l);
            if (l && colour)
                c = ao_dark(c, l);
        }
    }
    if (!colour)
        return 1;
    if (__builtin_expect(r->sheen, 0) && face == F_TOP && b == B_WATER && !r->mirror)
        c = sheen_mix(c, r->refl, r->sheen);
    if (__builtin_expect((int32_t)cell == r->target, 0))
        c = lighten(c);
    return 0x10000u | c;
}

static __attribute__((noinline)) uint32_t near_fill(const Ray *r, fix dx, fix dz, uint32_t ha,
                                                    uint32_t hb, uint32_t lim)
{
    At o;
    uint32_t turn;
    return near_look(r, dx, dz, ha, hb, lim, 1, &o, &turn);
}
#endif

#ifdef FILL_RAYS
#ifdef SPLIT
/* A picture's steps for split_ray, in 256ths: a quarter of a ray's step to the right (sx,
 * sz) and down (ex, ey, ez): how far a pixel's middle is from its ray's. */
static HOT_WORD fix sp_sx, sp_sz, sp_ex, sp_ey, sp_ez;
static HOT_WORD uint32_t sp_t;              /* the row's last flat face, and what goes for all of it */
/* the row's last side: its steps, good for every ray about as far off on the same plane */
static HOT_WORD uint32_t sp_side, sp_st, sp_near;
static HOT_WORD fix sp_su, sp_sv, sp_du, sp_dv;
static HOT_WORD fix sp_ru, sp_rv, sp_cu, sp_cv, sp_q;

#ifndef SPLIT_LIKE
#define SPLIT_LIKE 4               /* sides within 1/16 as far off share their steps */
#endif

/* a hit's four pixels get texels of their own out to here (0x200: a side, F_X or F_Z) */
#define SPLIT_TO(h) ((uint32_t)((h) & 0x200u ? SPLIT_SIDE : SPLIT_FLAT) << 16)

static inline uint32_t dark2(uint32_t p, int l)       /* ao_dark for two pixels at once */
{
    const uint32_t e = (p >> 3) & 0x18E318E3u, q = (p >> 2) & 0x39E739E7u;
    return l == 1 ? p - e : l == 2 ? p - q : p - q - e;
}
#define AVG2(a, b) (((a) & (b)) + ((((a) ^ (b)) & 0xF7DEF7DEu) >> 1))

/* The four pixels of the ray (dx, r->dy, dz) that hit at *o (and hit), two and two: each
 * its own texel, on the plane of the face; a pixel that falls past the block's edge gets
 * the ray's own. turn: inverse(dx or dz), for a side, or 0. */
static inline __attribute__((always_inline)) void
split_at(const Ray *r, fix dx, fix dz, const At *o, uint32_t turn, uint32_t *out)
{
    const uint32_t t = o->t;
    const int face = (hit >> 8) & 3;
    fix ru, rv, du, dv;                    /* a pixel to the right, and down, by half each */
    uint32_t p, q;                         /* the upper two pixels, and the lower two */
    if (t > SPLIT_TO(hit)) {
        p = q = o->tex[((o->v >> 8) & 0xF0) | ((o->u >> 12) & 15)] * 0x10001u;
        goto shade;
    }
    if (face & 2 && t > (uint32_t)SPLIT_NEAR(0) << 16) {
        /* far off only the upper and the lower two differ: along the face's height, and as if
         * it were square on (sideways, a pixel's step would have to be divided for) */
        const uint16_t *const tex = o->tex + ((o->u >> 12) & 15);
        const fix v = o->v & 0xFFFF;
        dv = fmul((fix)t, sp_ey) >> 8;
        const fix va = v + dv, vb = v - dv;
        p = tex[((va >> 16 ? v : va) >> 8) & 0xF0] * 0x10001u;
        q = tex[((vb >> 16 ? v : vb) >> 8) & 0xF0] * 0x10001u;
        goto shade;
    }
    if (face == F_TOP || face == F_BOTTOM) {
        if (t != sp_t) {
            sp_t = t;
            const fix tq = fmul((fix)t, fmul(sp_ey, (fix)r->tdy));
            sp_ru = fmul(sp_sx, (fix)t) >> 8, sp_rv = fmul(sp_sz, (fix)t) >> 8;
            sp_cu = fmul(sp_ex, (fix)t) >> 8, sp_cv = fmul(sp_ez, (fix)t) >> 8;
            sp_q = r->dy < 0 ? -tq : tq;
        }
        ru = sp_ru, rv = sp_rv;
        du = sp_cu - (fmul(dx, sp_q) >> 8), dv = sp_cv - (fmul(dz, sp_q) >> 8);
    } else if ((hit & PLANE_OF[face]) == sp_side && t - sp_st < sp_near) {
        ru = sp_su, rv = sp_sv, du = sp_du, dv = sp_dv;
    } else {
        /* a pixel over, the plane is nearer or further by as much as the ray turns to it */
        const fix dn = face == F_X ? dx : dz, ds = face == F_X ? dz : dx;
        if (!turn)
            turn = inverse(dn);
        fix a = fmul((fix)t, (fix)turn);
        if (dn < 0)
            a = -a;
        const fix ar = fmul(a, face == F_X ? sp_sx : sp_sz), ad = fmul(a, face == F_X ? sp_ex : sp_ez);
        ru = (fmul((fix)t, face == F_X ? sp_sz : sp_sx) - fmul(ds, ar)) >> 8;
        rv = fmul(r->dy, ar) >> 8;
        du = (fmul((fix)t, face == F_X ? sp_ez : sp_ex) - fmul(ds, ad)) >> 8;
        dv = (fmul(r->dy, ad) - fmul((fix)t, sp_ey)) >> 8;
        sp_su = ru, sp_sv = rv, sp_du = du, sp_dv = dv;
        sp_side = hit & PLANE_OF[face], sp_st = t - (t >> SPLIT_LIKE), sp_near = t >> (SPLIT_LIKE - 1);
    }
    {
        const uint16_t *const tex = o->tex;
        const fix u = o->u & 0xFFFF, v = o->v & 0xFFFF;
        const fix u0 = u - du, v0 = v - dv, u1 = u + du, v1 = v + dv;
        const fix ua = u0 - ru, va = v0 - rv, ub = u0 + ru, vb = v0 + rv;
        const fix uc = u1 - ru, vc = v1 - rv, ud = u1 + ru, vd = v1 + rv;
#define TEXEL(u, v) tex[((v) >> 8 & 0xF0) | (u) >> 12]
        if (!((ua | va | ub | vb | uc | vc | ud | vd) >> 16)) {
            p = TEXEL(ua, va) | (uint32_t)TEXEL(ub, vb) << 16;
            q = TEXEL(uc, vc) | (uint32_t)TEXEL(ud, vd) << 16;
        } else {
            const uint32_t m = TEXEL(u, v);
#define EDGE(u, v) (((u) | (v)) >> 16 ? m : TEXEL(u, v))
            p = EDGE(ua, va) | EDGE(ub, vb) << 16;
            q = EDGE(uc, vc) | EDGE(ud, vd) << 16;
#undef EDGE
        }
#undef TEXEL
    }
shade:
    if (o->l)
        p = dark2(p, o->l), q = dark2(q, o->l);
    if (__builtin_expect(r->sheen, 0) && IS_WET(hit)) {
        if (r->mirror) {
            WET_NOTE((uint32_t)(out - wet_out));
        } else {
            const uint32_t s = r->refl | (uint32_t)r->refl << 16;
            p = blend2(s, p, (uint32_t)r->sheen), q = blend2(s, q, (uint32_t)r->sheen);
        }
    }
    if (__builtin_expect((int32_t)(hit >> 10) == r->target, 0))
        p = lighten((uint16_t)p) | (uint32_t)lighten((uint16_t)(p >> 16)) << 16,
        q = lighten((uint16_t)q) | (uint32_t)lighten((uint16_t)(q >> 16)) << 16;
    out[0] = p, out[SCREEN_W / 2] = q;
}

/* ... of the ray that hit at `at`. 1, so that near_draw can end in it */
static HOT_WORD uint32_t at_turn;           /* inverse(dx or dz) of the ray that hit at `at`, where known, or 0 */
static DRAW_CODE int split_ray(const Ray *r, fix dx, fix dz, uint32_t *out)
{
    split_at(r, dx, dz, &at, at_turn, out);
    return 1;
}

/* ... of a ray filled in between two (as near_fill does it): 0 if it must be cast */
static DRAW_CODE int near_draw(const Ray *r, fix dx, fix dz, uint32_t ha,
                                               uint32_t hb, uint32_t lim, uint32_t *out)
{
    at_turn = 0;
    if (!near_look(r, dx, dz, ha, hb, lim, 0, &at, &at_turn))
        return 0;
    return split_ray(r, dx, dz, out);         /* (a copy of it here was too much code) */
}
#endif

typedef uint16_t RayFn(const Ray *r, fix dx, fix dy, fix dz, uint32_t tdy, uint16_t sky);
/* One ray, a function per sign set: the pair loop's state stays out of the step loop's
 * registers. */
#define RAY_FN(NAME, SX, SY, SZ, AB)                                                        \
    static RAY_CODE uint16_t NAME(const Ray *r, fix dx, fix dy, fix dz,                     \
                                                   uint32_t tdy, uint16_t sky)              \
    {                                                                                       \
        hit = AB == 2 ? NO_HIT : SKY_HIT;          /* caves, water: no shortcuts */         \
        return AB == 2 && CAVE_LOOP ? cave_dir(r, dx, dy, dz, tdy, sky, SX, SY, SZ)         \
                                    : cast_dir(r, dx, dy, dz, tdy, sky, SX, SY, SZ, AB & 1, AB == 4);\
    }
/* (up and down of one direction next to each other: a view needs both) */
RAY_FN(ray0, 1, 1, 1, 0) RAY_FN(ray2, 1, -1, 1, 0) RAY_FN(ray1, 1, 1, -1, 0)
RAY_FN(ray3, 1, -1, -1, 0) RAY_FN(ray4, -1, 1, 1, 0) RAY_FN(ray6, -1, -1, 1, 0)
RAY_FN(ray5, -1, 1, -1, 0) RAY_FN(ray7, -1, -1, -1, 0)
RAY_FN(ray10, 1, -1, 1, 1) RAY_FN(ray11, 1, -1, -1, 1) RAY_FN(ray14, -1, -1, 1, 1)
RAY_FN(ray15, -1, -1, -1, 1)
RAY_FN(ray16, 1, 1, 1, 2) RAY_FN(ray17, 1, 1, -1, 2) RAY_FN(ray18, 1, -1, 1, 2)
RAY_FN(ray19, 1, -1, -1, 2) RAY_FN(ray20, -1, 1, 1, 2) RAY_FN(ray21, -1, 1, -1, 2)
RAY_FN(ray22, -1, -1, 1, 2) RAY_FN(ray23, -1, -1, -1, 2)
RAY_FN(ray24, 1, 1, 1, 4) RAY_FN(ray25, 1, 1, -1, 4) RAY_FN(ray26, 1, -1, 1, 4)
RAY_FN(ray27, 1, -1, -1, 4) RAY_FN(ray28, -1, 1, 1, 4) RAY_FN(ray29, -1, 1, -1, 4)
RAY_FN(ray30, -1, -1, 1, 4) RAY_FN(ray31, -1, -1, -1, 4)
#define NR 0
static RayFn *const RAYS[32] = {ray0, ray1, ray2, ray3, ray4, ray5, ray6, ray7, NR, NR, ray10, ray11,
                                NR, NR, ray14, ray15, ray16, ray17, ray18, ray19, ray20, ray21,
                                ray22, ray23, ray24, ray25, ray26, ray27, ray28, ray29, ray30, ray31};
#undef NR

/* How far off a face may be filled between rays 4 apart (2 apart: as far as rays go). A
 * block standing before it is nearer still, so at least 4 rays wide and high at half
 * detail to 28 blocks (a ray there spans 1/114 of the distance; half that at full
 * detail), and 3 to 36: only its corners could slip between. Tried 16, 24 and 36: all the
 * same number of pixels off (3.1% over 140 views, as with gaps of 2 everywhere). */
#ifndef WIDE_T2
#define WIDE_T2 36
#endif
#ifndef WIDE_T1
#define WIDE_T1 48
#endif

/* One row of rw pixels (a multiple of 4), of a picture whose rows come in this order: 0,
 * then 4 2 1 3, 8 6 5 7 ... Rows 0, 4, 8 (a and b null) cast every fourth ray; rows 2, 6
 * fill what they can between the rows on both sides (a and b), 2 away; in both, what the
 * wide gaps leave is cast, and then every other pixel filled from its neighbours. They
 * keep their hits and colours in `me`. The odd rows (me null) fill from the rows next to
 * them. Two rays to the sky make sky, two beyond far_t or one of each their average: only
 * between next neighbours. */
static __attribute__((noinline)) void fill_row(const Ray *r, uint16_t *out, const int rw,
                                               const int scale, const fix dx, const fix dz,
                                               const fix stx, const fix stz, const uint16_t sky,
                                               RowHits *me, const RowHits *a, const RowHits *b)
{
    static uint16_t odd_c[SCREEN_W] __attribute__((aligned(4)));
    RayFn *const *const fn = RAYS + ((r->dy < 0 ? 2 : 0) + (r->y >= WORLD_H ? 8 : r->cave));
    uint16_t *const c = me ? me->c : odd_c;
    uint32_t f;
    flat_key = 0xFFFFFFFFu;
/* Land in just the colour of the sky behind it is moved a step of green off it: the far land is
 * drawn wherever a row has the sky's colour (below), and showed through dark stones at dusk. */
#define LAND(f) ((uint16_t)((uint16_t)(f) == sky ? (f) ^ 0x20 : (f)))
#define WET_IF(i) if (__builtin_expect(r->sheen, 0) && r->mirror && IS_WET(hit)) WET_NOTE(i);
#define CAST(i)                                                                             \
    {                                                                                       \
        const fix x = dx + (i) * stx, z = dz + (i) * stz;                                   \
        c[i] = fn[(x < 0) << 2 | (z < 0)](r, x, r->dy, z, r->tdy, sky);                     \
        if (c[i] == sky && hit != SKY_HIT && hit != NO_HIT)                                 \
            c[i] ^= 0x20;                                                                   \
        WET_IF(i)                                                                           \
    }
#define NEAR(i, ha, hb, lim)                                                                \
    (SAME_PLANE(ha, hb) && (f = near_fill(r, dx + (i) * stx, dz + (i) * stz, ha, hb, lim)) != 0)
    if (me) {
        const uint32_t wide = (uint32_t)(scale == 2 ? WIDE_T2 : WIDE_T1) << 16;
        const uint32_t lim = wide < r->tmax ? wide : r->tmax;
        uint32_t *const h = me->hit;
        if (!a) {
            CAST(0)
            h[0] = hit;
            for (int i = 2; i < rw; i += 4) {
                if (i + 2 < rw) {
                    CAST(i + 2)
                    h[i + 2] = hit;
                    if (NEAR(i, h[i - 2], h[i + 2], lim)) {
                        c[i] = LAND(f), h[i] = hit; WET_IF(i)
                        continue;
                    }
                }
                CAST(i)
                h[i] = hit;
            }
        } else {
            for (int i = 0; i < rw; i += 2) {
                if (NEAR(i, a->hit[i], b->hit[i], lim)) {
                    c[i] = LAND(f); WET_IF(i)
                } else
                    CAST(i)
                h[i] = hit;
            }
        }
        for (int i = 1; i < rw; i += 2) {
            const uint32_t lh = h[i - 1], rh = i + 1 < rw ? h[i + 1] : NO_HIT;
            if (NEAR(i, lh, rh, r->tmax)) {
                c[i] = LAND(f), h[i] = hit; WET_IF(i)
            } else if (FAR_LIKE(lh, rh, c[i - 1], c[i + 1])) {
                f = AVG565(c[i - 1], c[i + 1]);
                c[i] = lh == SKY_HIT ? (uint16_t)f : LAND(f), h[i] = lh == rh ? lh : FAR_HIT;
                if (r->mirror && r->sheen && IS_NOTED(wet_row, i - 1)) WET_NOTE(i);
            } else if (a && NEAR(i, a->hit[i], b->hit[i], lim)) {
                c[i] = LAND(f), h[i] = hit; WET_IF(i)
            } else {
                CAST(i)
                h[i] = hit;
            }
        }
    } else {
        for (int i = 0; i < rw; i++) {
            const uint32_t ha = a->hit[i], hb = b->hit[i];
            if (NEAR(i, ha, hb, r->tmax)) {
                c[i] = LAND(f); WET_IF(i)
            } else if (ha == SKY_HIT && hb == SKY_HIT) {
                c[i] = sky;
            } else if (FAR_LIKE(ha, hb, a->c[i], b->c[i])) {
                f = AVG565(a->c[i], b->c[i]);
                c[i] = LAND(f);
                if (r->mirror && r->sheen && IS_NOTED(wet_row + rw / 32, i)) WET_NOTE(i);
            } else
                CAST(i)
        }
    }
#undef LAND
#undef WET_IF
#undef CAST
#undef NEAR
#ifndef NO_FAR
    uint8_t *mk = far_mark;                    /* (first, while all of c is at hand) */
    for (int i = 0; i < rw; i += 8, mk += far_rows) {
        unsigned m = 0;
        for (int j = 0; j < 8; j++)
            m |= (unsigned)(c[i + j] == sky) << j;
        *mk = (uint8_t)m;
    }
#endif
    /* onto the screen, whole rows of words at a time: single pixels take longer to write */
    if (scale == 1) {
        memcpy(out, c, (size_t)rw * sizeof *c);
    } else {
        static uint32_t line[SCREEN_W / 2];
        for (int i = 0; i < rw; i++) {
            const uint32_t p = c[i];
            line[i] = p | p << 16;
        }
        memcpy(out, line, (size_t)rw * sizeof *line);
        memcpy(out + SCREEN_W, line, (size_t)rw * sizeof *line);
    }
}
#endif

#ifdef SPLIT
/* The view while moving: a ray per 2 x 2 pixels, a texel per pixel. Every fourth ray of
 * every fourth row (a post) is cast first. Where the four posts round a square of 4 x 4 rays
 * (8 x 8 pixels) hit one flat face (of one block, or of blocks of the same kind side by
 * side), the square is drawn straight from the texture and none of its other rays are
 * looked at (what could slip between: WIDE_T2). The other rays are filled in or cast one
 * by one, as fill_row does it, and split_ray or near_draw makes their pixels; past SPLIT_TO
 * a ray's four pixels are one colour. */
typedef struct {
    uint32_t hit;
    At at;                         /* t 0: the sky, or nothing to go by */
    uint16_t c;
} Post;
#define POSTS (SCREEN_W / 8 + 1)

typedef struct {                   /* a row of rays */
    fix dx, dy, dz;                /* the first's direction */
    uint32_t tdy;
    uint16_t sky, up_sky, refl;
    uint8_t sheen;
} RowRays;

typedef struct {
    Ray *r;
    uint16_t *fb;
    fix stx, stz;                  /* from one ray to the next */
    const RowRays *rows;           /* rows 0..rh: one more than on the screen */
    const RowRays *half;           /* the pixels' rows: 2 to a row of rays (dx, dy, dz, tdy) */
    int above;                     /* the camera is above the world */
} Squares;

static void row_of(const Squares *q, int row)
{
    const RowRays *const w = &q->rows[row];
    Ray *const r = q->r;
    r->dy = w->dy, r->tdy = w->tdy, r->sheen = w->sheen, r->refl = w->refl, r->up_sky = w->up_sky;
    flat_key = 0xFFFFFFFFu, sp_t = 0, sp_side = 0xFFFFFFFFu;
}

/* How far off a ray hit, in quarters of a block (or how far it went), and where one between two such begins */
static HOT_WORD uint32_t far_end;             /* this picture's rays' end */
#define FAR_OF(t) ((t) ? (t) >> 14 : far_end)
#ifndef BEGIN_LEAST
#define BEGIN_LEAST 14
#endif
#ifndef LAND_LEAST
#define LAND_LEAST 14
#endif
static HOT_WORD uint32_t begin_least;         /* nearer than this it isn't worth it */
#define BEGIN_AT(m) ((m) < begin_least ? 0u : ((uint32_t)(m) << 14) - ((uint32_t)(m) << 10) - (1u << 14))
static inline uint32_t least(uint32_t a, uint32_t b) { return a < b ? a : b; }

/* cast ray i of a row: its colour, with hit and at (at.t 0: the sky); m: nothing is nearer (FAR_OF) */
static inline uint16_t cast_one(const Squares *q, const RowRays *w, int i, uint32_t m)
{
    const fix x = w->dx + i * q->stx, z = w->dz + i * q->stz;
    begin = BEGIN_AT(m);
    at.t = 0;
    if (q->above && w->dy >= 0) {
        hit = SKY_HIT;
        return w->sky;
    }
    return RAYS[((x < 0) << 2 | (z < 0)) + (w->dy < 0 ? 2 : 0) + (q->above ? 8 : q->r->cave)](
        q->r, x, w->dy, z, w->tdy, w->sky);
}

/* The posts themselves: every other one of every other row (up == 0) from the eye, the others
 * between those; begun no farther off than POST_FAR quarters of a block, up to where a block is
 * too wide to stand between two of those unseen. */
#ifndef POST_FAR
#define POST_FAR 56
#endif
static DRAW_CODE void cast_posts_all(const Squares *q, int row, Post *p, const Post *up, const Post *down)
{
    const RowRays *const w = &q->rows[row];
    row_of(q, row);
    for (int odd = 0; odd < (up ? 1 : 2); odd++)
        for (int i = odd; i < POSTS; i += up ? 1 : 2) {
            const uint32_t m = up ? least(FAR_OF(up[i].at.t), FAR_OF(down[i].at.t))
                                  : odd ? least(FAR_OF(p[i - 1].at.t), FAR_OF(p[i + 1].at.t)) : 0;
            p[i].c = cast_one(q, w, i * 4, least(m, POST_FAR));
            p[i].hit = hit, p[i].at = at;
        }
}

/* Eight pixels along a face: w: u in the top half, v in the bottom one (16ths bits of a
 * block), dw a pixel's step */
static inline __attribute__((always_inline)) uint32_t two_texels(const uint16_t *tex, uint32_t w, uint32_t dw)
{
    const uint32_t a = *(const uint16_t *)((const char *)tex + (((w >> 7) & 0x1E0) + (w >> 28) * 2));
    w += dw;
    const uint32_t b = *(const uint16_t *)((const char *)tex + (((w >> 7) & 0x1E0) + (w >> 28) * 2));
    return a | b << 16;
}

static inline fix into(fix a, fix lo, fix size)       /* a, or the nearest inside */
{
    return (uint32_t)(a - lo) < (uint32_t)size ? a : a < lo ? lo : lo + size - 1;
}

/* l 32nds of the sky s over eight pixels of water */
static __attribute__((noinline)) void sheen_four(uint32_t *out, uint32_t s, uint32_t l)
{
    const uint32_t rest = 32 - l, sa = (s & 0x07E0F81Fu) * l, sb = (s >> 5 & 0x07C0F83Fu) * l;
    for (int k = 0; k < 4; k++) {
        const uint32_t p = out[k];
        out[k] = ((((p & 0x07E0F81Fu) * rest + sa) >> 5) & 0x07E0F81Fu) | (((p >> 5 & 0x07C0F83Fu) * rest + sb) & 0xF81F07E0u);
    }
}

/* each block's own texture, for a square whose blocks aren't all in the same light */
static __attribute__((noinline)) void mix_each(const uint16_t *out[2][9], const uint32_t *done, int n, int face, int tex, int hi, int lo)
{
    for (int k = 0; k < n; k++) {
        out[0][k] = mix_tex(done[k], face, tex, hi);
        out[1][k] = hi == lo ? out[0][k] : mix_tex(done[k], face, tex, lo);
    }
}

/* four by four rays of water */
static __attribute__((noinline)) void wet_square(int row, int i)
{
    uint32_t *w = wet + row * (SCREEN_W / 64) + (i >> 5);
    const uint32_t m = 15u << (i & 31);
    w[0] |= m, w[SCREEN_W / 64] |= m, w[2 * (SCREEN_W / 64)] |= m, w[3 * (SCREEN_W / 64)] |= m;
}

/* Draw the square between four posts (a b above, c d below), its first ray i of row: 1, or
 * 0 if it isn't one flat face */
static DRAW_CODE int square(const Squares *q, const Post *a, const Post *c,
                                            int row, int i)
{
    const Post *const b = a + 1, *const d = c + 1;
    const Ray *const r = q->r;
    const uint32_t h = a->hit;
    const int face = (h >> 8) & 3;
    const uint8_t blk = (uint8_t)h;
    const uint32_t cell = h >> 10;
    /* the blocks it lies on: from (u0, v0), as many as nu, nv */
    fix u0 = a->at.u >> 16, u1 = u0, v0 = a->at.v >> 16, v1 = v0;
    int mask = 0;                    /* all the blocks' corner shading, or'ed */
    uint8_t masks[9];
    const int shade = a->at.t < r->ao_t;
    if (b->hit == h && c->hit == h && d->hit == h) {
        if ((int32_t)cell == r->target)
            return 0;
    } else {
#define WIDER(p)                                                                            \
    {                                                                                       \
        const fix u = (p)->at.u >> 16, v = (p)->at.v >> 16;                                       \
        u0 = u < u0 ? u : u0, u1 = u > u1 ? u : u1, v0 = v < v0 ? v : v0, v1 = v > v1 ? v : v1; \
    }
        WIDER(b) WIDER(c) WIDER(d)
#undef WIDER
        if ((u1 - u0 + 1) * (v1 - v0 + 1) > 9)
            return 0;
    }
    /* each block: of this kind, open in front, and its corner shading */
    const int cu = a->at.u >> 16, cv = a->at.v >> 16;
    const int one = u0 == u1 && v0 == v1;
    const int side = (face == F_X ? q->rows[row].dx + i * q->stx : q->rows[row].dz + i * q->stz) > 0 ? -1 : 1;
    int nm = 0;
    const int water = face == F_TOP && blk == B_WATER;
    uint32_t done[9];                /* what the light does to each of them */
    int mixed = 0;                   /* not the same to all */
    for (fix v = v0; v <= v1; v++)
        for (fix u = u0; u <= u1; u++, nm++) {
            uint32_t at, n;
            if (face == F_X) {
                at = ao_z(cell, u - cu) - (uint32_t)(v - cv);
                n = ao_x(at, side);
            } else if (face == F_Z) {
                at = ao_x(cell, u - cu) - (uint32_t)(v - cv);
                n = ao_z(at, side);
            } else {
                at = ao_x(ao_z(cell, v - cv), u - cu);
                n = face == F_TOP ? at + 1 : at - 1;
            }
            if (!one && (r->blocks[at] != blk || r->blocks[n] != B_AIR || (int32_t)at == r->target))
                return 0;
            done[nm] = light_done(r, n, at, face, blk, a->at.t >> 16);
            mixed |= done[nm] != done[0];
            if (shade) {
                const uint32_t key = n << 2 | (uint32_t)face;
                if (key != ao_key)
                    ao_refresh(r, n, face, key);
                mask |= ao_mask, masks[nm] = (uint8_t)ao_mask;
            }
        }
    if (!shade)
        memset(masks, 0, sizeof masks);
    const fix lu = u0 * 65536, lv = v0 * 65536, nu = (u1 - u0 + 1) << 16, nv = (v1 - v0 + 1) << 16;
    uint32_t *out = (uint32_t *)(void *)(q->fb + row * 2 * SCREEN_W + i * 2);
    const int across = u1 - u0 + 1;
    const uint16_t *tex = a->at.tex, *lower = tex;     /* (the lower four rows' texture) */
    const int flat = face == F_TOP || face == F_BOTTOM;
    const int kind = BLOCK_TEX[blk][face == F_TOP ? 0 : flat ? 2 : 1];
    const uint16_t *each[2][9];                        /* ... each block's own, if mixed */
    const int fy = (int)(cell & (WORLD_H - 1));
    const uint32_t high = (uint32_t)(face == F_TOP ? r->oy - FIX(fy + 1) : FIX(fy) - r->oy);
    /* a side's left and right edges, from the posts */
    fix au = 0, av = 0, bu = 0, bv = 0, du = 0, dv = 0, eu = 0, ev = 0;
    /* the ground: a row's start and step, worked out for every fourth row; a straight line
     * between */
    fix gu = 0, gv = 0, gsu = 0, gsv = 0, gdu = 0, gdv = 0, gdsu = 0, gdsv = 0;
    if (!flat) {
        du = c->at.u - a->at.u, dv = c->at.v - a->at.v, eu = d->at.u - b->at.u, ev = d->at.v - b->at.v;
        au = a->at.u - du / 16, av = a->at.v - dv / 16, bu = b->at.u - eu / 16, bv = b->at.v - ev / 16;
        du >>= 3, dv >>= 3, eu >>= 3, ev >>= 3;
        if (mixed)
            mix_each(each, done, nm, face, kind, band_now[a->at.t >> 16], band_now[a->at.t >> 16]);
    }
#define GROUND(y, U, V, SU, SV)                                                             \
    const RowRays *const w##y = &q->half[row * 2 + (y)];                                    \
    const uint32_t t##y = mul16(high, w##y->tdy);                                           \
    if (t##y > r->tmax)                                                                     \
        return 0;                                                                           \
    U = r->ox + fmul(w##y->dx + i * q->stx, (fix)t##y);                                     \
    V = r->oz + fmul(w##y->dz + i * q->stz, (fix)t##y);                                     \
    SU = fmul(q->stx, (fix)t##y) >> 1, SV = fmul(q->stz, (fix)t##y) >> 1;
    fix mu = 0, mv = 0, msu = 0, msv = 0, end_u = 0, end_v = 0, lsu = 0, lsv = 0;
    if (flat) {
        GROUND(0, gu, gv, gsu, gsv)
        GROUND(4, mu, mv, msu, msv)
        GROUND(7, end_u, end_v, lsu, lsv)
        gdu = (mu - gu) >> 2, gdv = (mv - gv) >> 2, gdsu = (msu - gsu) >> 2, gdsv = (msv - gsv) >> 2;
        const int hi = band_now[t0 >> 16], lo = band_now[t4 >> 16];
        if (mixed) {
            mix_each(each, done, nm, face, kind, hi, lo);
        } else {
            tex = mix_tex_of(done[0], face, kind, hi);
            lower = hi == lo ? tex : mix_tex_of(done[0], face, kind, lo);
        }
    }
#undef GROUND
    for (int y = 0; y < 8; y++, out += SCREEN_W / 2) {
        fix u, v, su, sv;
        if (flat) {
            if (y == 4) {
                gu = mu, gv = mv, gsu = msu, gsv = msv;
                gdu = (end_u - mu) * 85 >> 8, gdv = (end_v - mv) * 85 >> 8;            /* thirds */
                gdsu = (lsu - msu) * 85 >> 8, gdsv = (lsv - msv) * 85 >> 8;
                tex = lower;
            }
            u = gu, v = gv, su = gsu, sv = gsv;
            gu += gdu, gv += gdv, gsu += gdsu, gsv += gdsv;
        } else {
            su = (bu - au) >> 3, sv = (bv - av) >> 3;
            u = au - (su >> 1), v = av - (sv >> 1);
            au += du, av += dv, bu += eu, bv += ev;
        }
        u = into(u, lu, nu), v = into(v, lv, nv);
        uint32_t w = (uint32_t)u << 16 | (v & 0xFFFF);
        const uint32_t dw = ((uint32_t)su << 16) + (uint32_t)sv;
        int m = masks[0];
        if (mask | mixed && !one) {
            /* which block: the same for most rows from end to end */
            fix pu = u - lu, pv = v - lv;
            const int at = (into(pu, 0, nu) >> 16) + (into(pv, 0, nv) >> 16) * across;
            if (at != (into(pu + su * 6, 0, nu) >> 16) + (into(pv + sv * 6, 0, nv) >> 16) * across) {
                for (int k = 0; k < 4; k++, w += dw * 2, pu += su * 2, pv += sv * 2) {
                    const int in = (into(pu, 0, nu) >> 16) + (into(pv, 0, nv) >> 16) * across;
                    uint32_t p = two_texels(mixed ? each[y >> 2][in] : tex, w, dw);
                    const int l = ao_bits[masks[in]][(w >> 13) & 7] >> ((w >> 29) * 2) & 3;
                    if (l)
                        p = dark2(p, l);
                    out[k] = p;
                }
                goto drawn;
            }
            m = masks[at];
            if (mixed)
                tex = each[y >> 2][at];
        }
        if (mask && m) {
            const uint16_t *const bits = ao_bits[m];
            for (int k = 0; k < 4; k++, w += dw * 2) {
                uint32_t p = two_texels(tex, w, dw);
                const int l = bits[(w >> 13) & 7] >> ((w >> 29) * 2) & 3;
                if (l)
                    p = dark2(p, l);
                out[k] = p;
            }
        } else {
            out[0] = two_texels(tex, w, dw), w += dw * 2;
            out[1] = two_texels(tex, w, dw), w += dw * 2;
            out[2] = two_texels(tex, w, dw), w += dw * 2;
            out[3] = two_texels(tex, w, dw);
        }
drawn:;
        const int l = q->rows[row + (y >> 1)].sheen;
        if (water && l && !r->mirror) {
            sheen_four(out, q->rows[row + (y >> 1)].refl * 0x10001u, (uint32_t)l);
        }
    }
    if (water && r->mirror)
        wet_square(row, i);
    return 1;
}

/* a ray's pixels: a texel each, or all the sky (noted for the far land) */
static DRAW_CODE void ray_pixels(const Squares *q, const RowRays *w, int row, int i, uint32_t *out, uint16_t c)
{
    if (at.t && at.t <= SPLIT_TO(hit)) {
        at_turn = 0;
        split_ray(q->r, w->dx + i * q->stx, w->dz + i * q->stz, out);
        return;
    }
    out[0] = out[SCREEN_W / 2] = c * 0x10001u;
    if (__builtin_expect(q->r->sheen, 0) && at.t && IS_WET(hit) && q->r->mirror)
        WET_NOTE(i);
#ifndef NO_FAR
    if (!at.t && c == w->sky)
        far_mask[(i >> 3) * far_rows + row] |= (uint8_t)(1u << (i & 7));
#endif
}

/* a ray to the sky */
static inline void sky_ray(const RowRays *w, int row, int i, uint32_t *out)
{
    out[0] = out[SCREEN_W / 2] = w->sky * 0x10001u;
#ifndef NO_FAR
    far_mask[(i >> 3) * far_rows + row] |= (uint8_t)(1u << (i & 7));
#endif
}

/* cast ray i and draw it: hit */
static DRAW_CODE void cast_draw(const Squares *q, const RowRays *w, int row, int i, uint32_t *out, uint32_t m)
{
    const uint16_t c = cast_one(q, w, i, m);
    ray_pixels(q, w, row, i, out, c);
}

/* rays i..i+3 (i a multiple of 4), all sky */
static inline void sky_pixels(const RowRays *w, int row, int i, uint32_t *out)
{
    const uint32_t c = w->sky * 0x10001u;
    out[0] = c, out[1] = c, out[2] = c, out[3] = c;
    out += SCREEN_W / 2;
    out[0] = c, out[1] = c, out[2] = c, out[3] = c;
#ifndef NO_FAR
    far_mask[(i >> 3) * far_rows + row] |= (uint8_t)(15u << (i & 4));
#endif
}

/* A row's hits, kept for the rows between; sky4: its rays in fours, all of them sky */
typedef struct {
    uint32_t hit[SCREEN_W / 2 + 4];
    uint8_t sky4[POSTS];
} RowNote;

#define SQ_ROW(row)                                                                         \
    const RowRays *const w = &q->rows[row];                                                 \
    uint32_t *const out = (uint32_t *)(void *)(q->fb + (row) * 2 * SCREEN_W);               \
    const int r_ = (row);                                                                   \
    wet_row = wet + (row) * (SCREEN_W / 64), wet_out = out;                                 \
    row_of(q, row);
#define SQ_NEAR(i, ha, hb, lim)                                                             \
    (render_fill && SAME_PLANE(ha, hb) &&                                                    \
     near_draw(q->r, w->dx + (i) * q->stx, w->dz + (i) * q->stz, ha, hb, lim, out + (i)))
#define SQ_CAST(i, m) cast_draw(q, w, r_, i, out + (i), m);
#define SQ_SKY(i) (hit = SKY_HIT, at.t = 0, sky_ray(w, r_, i, out + (i)))
#define BOTH_SKY(ha, hb) ((ha) == SKY_HIT && (hb) == SKY_HIT && render_fill)

/* The moving picture's own hot tables (Hot): they follow the others */
typedef struct {
    Post posts[3][POSTS];
    uint32_t before[POSTS];             /* the hits of the row of posts above */
    uint8_t done[2][POSTS];
    uint8_t far[2][4][SCREEN_W / 2 + 4] __attribute__((aligned(4)));   /* FAR_OF every ray of a row of squares, and of the one above */
    RowNote notes[2], mid;
    RowRays rays[SCREEN_H / 2 + 1], half[SCREEN_H + 8];
} HotRows;
static HotRows hot_rows_own;
static HOT_WORD HotRows *hot_rows = &hot_rows_own;

/* A row with posts: the rest of its rays; those of squares (done) are drawn */
static DRAW_CODE void post_row(const Squares *q, int row, const Post *p, const uint8_t *done, RowNote *note, uint8_t *far)
{
    SQ_ROW(row)
    const uint32_t lim = (uint32_t)WIDE_T2 << 16 < q->r->tmax ? (uint32_t)WIDE_T2 << 16 : q->r->tmax;
    const uint32_t tmax = q->r->tmax;
    uint32_t *h = note->hit;
    for (int i = 0; i < SCREEN_W / 2; i += 4, p++, done++, h += 4, far += 4) {
        const uint32_t h0 = p->hit, h4 = p[1].hit;
        note->sky4[i >> 2] = 0;
        if (*done) {
            h[0] = h[1] = h[2] = h[3] = h0;
            continue;
        }
        const uint32_t f0 = FAR_OF(p->at.t), f4 = FAR_OF(p[1].at.t);
        if (BOTH_SKY(h0, h4)) {
            const uint16_t c = cast_one(q, w, i + 2, 0);
            if (hit == SKY_HIT) {
                h[0] = h[1] = h[2] = h[3] = SKY_HIT;
                far[0] = far[1] = far[2] = far[3] = (uint8_t)far_end;
                note->sky4[i >> 2] = 1;
                sky_pixels(w, r_, i, out + i);
                continue;
            }
            ray_pixels(q, w, r_, i + 2, out + i + 2, c);
        } else if (!SQ_NEAR(i + 2, h0, h4, lim)) {
            SQ_CAST(i + 2, least(f0, f4))
        }
        const uint32_t h2 = hit, f2 = FAR_OF(at.t);
        h[2] = h2, far[2] = (uint8_t)f2;
        hit = h0, at = p->at;
        ray_pixels(q, w, r_, i, out + i, p->c);
        h[0] = h0, far[0] = (uint8_t)f0;
        if (BOTH_SKY(h0, h2))
            SQ_SKY(i + 1);
        else if (!SQ_NEAR(i + 1, h0, h2, tmax))
            SQ_CAST(i + 1, least(f0, f2))
        h[1] = hit, far[1] = (uint8_t)FAR_OF(at.t);
        if (BOTH_SKY(h2, h4))
            SQ_SKY(i + 3);
        else if (!SQ_NEAR(i + 3, h2, h4, tmax))
            SQ_CAST(i + 3, least(f2, f4))
        h[3] = hit, far[3] = (uint8_t)FAR_OF(at.t);
    }
}

/* The rows between two with posts (notes a and b): row + 2, then row + 1 and row + 3 */
static DRAW_CODE void rows_between(const Squares *q, int row, const uint8_t *done, const RowNote *a,
                         const RowNote *b, const uint32_t *above, uint8_t (*fars)[SCREEN_W / 2 + 4],
                         const uint8_t *below)
{
    RowNote *const mid = &hot_rows->mid;
    const uint32_t lim = (uint32_t)WIDE_T2 << 16 < q->r->tmax ? (uint32_t)WIDE_T2 << 16 : q->r->tmax;
    const uint32_t tmax = q->r->tmax;
    {
        SQ_ROW(row + 2)
        uint32_t *const h = mid->hit;
        uint8_t *const far = fars[2];
        for (int i = 0; i < SCREEN_W / 2; i += 2) {
            if (done[i >> 2]) {
                h[i] = h[i + 1] = h[i + 2] = h[i + 3] = above[i >> 2];
                i += 2;
                continue;
            }
            if (!SQ_NEAR(i, a->hit[i], b->hit[i], lim))
                SQ_CAST(i, least(fars[0][i], below[i]))
            h[i] = hit, far[i] = (uint8_t)FAR_OF(at.t);
        }
        h[SCREEN_W / 2] = NO_HIT, far[SCREEN_W / 2] = 0;
        for (int i = 1; i < SCREEN_W / 2; i += 2) {
            if (done[i >> 2]) {
                mid->sky4[i >> 2] = 0;
                i += 2;
                continue;
            }
            if (BOTH_SKY(h[i - 1], h[i + 1]))
                SQ_SKY(i);
            else if (!SQ_NEAR(i, h[i - 1], h[i + 1], tmax) && !SQ_NEAR(i, a->hit[i], b->hit[i], lim))
                SQ_CAST(i, least(far[i - 1], far[i + 1]))
            h[i] = hit, far[i] = (uint8_t)FAR_OF(at.t);
            if ((i & 3) == 3)
                mid->sky4[i >> 2] = h[i - 3] == SKY_HIT && h[i - 2] == SKY_HIT && h[i - 1] == SKY_HIT &&
                                   hit == SKY_HIT && render_fill;
        }
    }
    for (int n = 1; n < 4; n += 2) {
        SQ_ROW(row + n)
        const RowNote *const u = n == 1 ? a : mid, *const v = n == 1 ? mid : b;
        const uint8_t *const fu = fars[n - 1], *const fv = n == 1 ? fars[2] : below;
        uint8_t *const far = fars[n];
        for (int i = 0; i < SCREEN_W / 2; i += 4) {
            if (done[i >> 2])
                continue;
            if (u->sky4[i >> 2] && v->sky4[i >> 2]) {
                sky_pixels(w, r_, i, out + i);
                far[i] = far[i + 1] = far[i + 2] = far[i + 3] = (uint8_t)far_end;
                continue;
            }
            for (int j = i; j < i + 4; j++) {
                const uint32_t ha = u->hit[j], hb = v->hit[j];
                if (BOTH_SKY(ha, hb))
                    SQ_SKY(j);
                else if (!SQ_NEAR(j, ha, hb, tmax))
                    SQ_CAST(j, least(fu[j], fv[j]))
                far[j] = (uint8_t)FAR_OF(at.t);
            }
        }
    }
}

/* How far each ray of the last moving picture went, in quarters of a block: what stands among the
 * blocks looks here whether it is seen. far_from: the eyes it was made for; far_known: is it one? */
static uint8_t ray_far[SCREEN_H / 2][SCREEN_W / 2] __attribute__((aligned(4)));
static Camera far_from;
static HOT_WORD int far_known;

/* The same for the rays of a square: a row of the ground is as far all along, a side between its posts */
static DRAW_CODE void square_far(const Squares *q, const Post *a, const Post *c, int row, int i, uint8_t (*far)[SCREEN_W / 2 + 4])
{
    const Ray *const r = q->r;
    const uint32_t h = a->hit;
    const int face = (h >> 8) & 3;
    if (face == F_TOP || face == F_BOTTOM) {
        const int fy = (int)(h >> 10 & (WORLD_H - 1));
        const uint32_t high = (uint32_t)(face == F_TOP ? r->oy - FIX(fy + 1) : FIX(fy) - r->oy);
        for (int y = 0; y < 4; y++)
            *(uint32_t *)(void *)(far[y] + i) = (mul16(high, q->rows[row + y].tdy) >> 14) * 0x01010101u;
        return;
    }
    /* (in 64ths of a quarter; two rays a store) */
    int l = (int)(a->at.t >> 8), g = (int)(a[1].at.t >> 8);
    const int dl = ((int)(c->at.t >> 8) - l) >> 2, dg = ((int)(c[1].at.t >> 8) - g) >> 2;
    for (int y = 0; y < 4; y++, l += dl, g += dg) {
        const int s = (g - l) >> 2;
        *(uint32_t *)(void *)(far[y] + i) = (uint32_t)(l >> 6) | (uint32_t)((l + s) >> 6) << 8 |
                                            (uint32_t)((l + 2 * s) >> 6) << 16 | (uint32_t)((l + 3 * s) >> 6) << 24;
    }
}


/* What stands before the land hides some of it altogether (boxes_cover, below): those squares of eight by eight dots are left
 * out. 1 a square, only if land_hidden. Those beside or below one that shows are done all the same (a square looks at the
 * first rays of the ones right of it and under it), so what shows is the same to the dot. */
static uint8_t land_hid[SCREEN_H / 8][SCREEN_W / 8], post_need[SCREEN_H / 8 + 1][POSTS];
static int land_hidden;
int render_squares_hidden;

/* land_hid from the squares that are covered: which are left out, and which posts are needed */
static __attribute__((noinline)) void land_leave(void)
{
    enum { H = SCREEN_H / 8, W = SCREEN_W / 8 };
    int n = 0;
    for (int g = H - 1; g >= 0; g--)
        for (int i = W - 1; i >= 0; i--)
            if (land_hid[g][i])
                n += land_hid[g][i] = (!i || land_hid[g][i - 1]) && (!g || (land_hid[g - 1][i] && (!i || land_hid[g - 1][i - 1])));
    render_squares_hidden = land_hidden = n;
    if (!n)
        return;
    memset(post_need, 0, sizeof post_need);
    for (int g = 0; g < H; g++)
        for (int i = 0; i < W; i++)
            if (!land_hid[g][i])
                post_need[g][i] = post_need[g][i + 1] = post_need[g + 1][i] = post_need[g + 1][i + 1] = 1;
    /* (cast_posts starts some between others: those too) */
    for (int g = 1; g < H; g += 2)
        for (int i = 0; i < POSTS; i++)
            post_need[g - 1][i] |= post_need[g][i], post_need[g + 1][i] |= post_need[g][i];
    for (int g = 0; g <= H; g += 2)
        for (int i = 1; i < POSTS - 1; i += 2)
            post_need[g][i - 1] |= post_need[g][i], post_need[g][i + 1] |= post_need[g][i];
}

/* cast_posts, only those needed */
static __attribute__((noinline)) void cast_posts_some(const Squares *q, int row, Post *p, const Post *up, const Post *down)
{
    const RowRays *const w = &q->rows[row];
    const uint8_t *const need = post_need[row / 4];
    row_of(q, row);
    for (int odd = 0; odd < (up ? 1 : 2); odd++)
        for (int i = odd; i < POSTS; i += up ? 1 : 2) {
            if (!need[i])
                continue;
            const uint32_t m = up ? least(FAR_OF(up[i].at.t), FAR_OF(down[i].at.t))
                                  : odd ? least(FAR_OF(p[i - 1].at.t), FAR_OF(p[i + 1].at.t)) : 0;
            p[i].c = cast_one(q, w, i * 4, least(m, POST_FAR));
            p[i].hit = hit, p[i].at = at;
        }
}

static void draw_squares(const Squares *q)
{
    void (*const cast_posts)(const Squares *, int, Post *, const Post *, const Post *) = land_hidden ? cast_posts_some : cast_posts_all;
    Post (*const posts)[POSTS] = hot_rows->posts;
    uint32_t *const before = hot_rows->before;
    uint8_t (*const done)[POSTS] = hot_rows->done;
    RowNote *const notes = hot_rows->notes;
    const int rh = SCREEN_H / 2;
    far_end = q->r->tmax >> 14;
    begin_least = !render_fill ? 256 : q->r->cave ? BEGIN_LEAST : LAND_LEAST;
    cast_posts(q, 0, posts[0], 0, 0);
    for (int g = 0; g <= rh / 4; g++) {
        Post *const p = posts[g % 3], *const n = posts[(g + 1) % 3], *const nn = posts[(g + 2) % 3];
        uint8_t *const dn = done[g & 1];
        uint8_t (*const far)[SCREEN_W / 2 + 4] = hot_rows->far[g & 1], (*const up)[SCREEN_W / 2 + 4] = hot_rows->far[~g & 1];
        if (g < rh / 4) {
            if (!(g & 1)) {                     /* two rows on, then the one between */
                cast_posts(q, g * 4 + 8, nn, 0, 0);
                cast_posts(q, g * 4 + 4, n, p, nn);
            }
            row_of(q, g * 4);
            const uint8_t *const hid = land_hidden ? land_hid[g] : 0;
            for (int i = 0; i < POSTS - 1; i++) {
                const uint32_t h = p[i].hit, wide = (uint32_t)WIDE_T2 << 16;
                if (hid && hid[i]) {
                    dn[i] = 1;
                    continue;
                }
                dn[i] = render_fill && p[i].at.t - 1u < wide && p[i + 1].at.t - 1u < wide &&
                        n[i].at.t - 1u < wide && n[i + 1].at.t - 1u < wide && h != NO_HIT &&
                        !(((h ^ p[i + 1].hit) | (h ^ n[i].hit) | (h ^ n[i + 1].hit)) &
                          (0x3FFu | PLANE_OF[(h >> 8) & 3])) &&
                        square(q, &p[i], &n[i], g * 4, i * 4);
                if (dn[i])
                    square_far(q, &p[i], &n[i], g * 4, i * 4, far);
            }
            post_row(q, g * 4, p, dn, &notes[g & 1], far[0]);
        } else {
            /* the row below the screen isn't drawn: where two posts agree, so do the rays
             * between, and elsewhere nothing is known */
            RowNote *const b = &notes[g & 1];
            for (int i = 0; i < SCREEN_W / 2; i++) {
                const Post *const l = &p[i >> 2];
                b->hit[i] = !(i & 3) || l->hit == l[1].hit ? l->hit : NO_HIT;
                far[0][i] = (uint8_t)least(FAR_OF(l->at.t), FAR_OF(l[1].at.t));
            }
            for (int i = 0; i < POSTS - 1; i++)
                b->sky4[i] = p[i].hit == SKY_HIT && p[i + 1].hit == SKY_HIT;
        }
        if (g > 0)
            rows_between(q, g * 4 - 4, done[~g & 1], &notes[~g & 1], &notes[g & 1], before, up, far[0]);
        for (int k = 0; k < 4 && g > 0; k++)
            memcpy(ray_far[g * 4 - 4 + k], up[k], SCREEN_W / 2);
        for (int i = 0; i < POSTS; i++)
            before[i] = p[i].hit;
    }
    begin = 0;
}
#undef SQ_ROW
#undef SQ_NEAR
#undef SQ_CAST
#undef SQ_SKY
#undef BOTH_SKY
#endif

/* Draw n pixels of a row whose rays all have the direction signs sx, sy, sz: one copy of
 * the ray loop per sign set, so things shared by the row stay out of the per-ray work. */
static inline __attribute__((always_inline)) void
cast_span(const Ray *r, uint16_t *out, int n, const int scale, fix dx, fix dy, fix dz, fix stx,
          fix stz, uint32_t tdy, uint16_t sky, const int sx, const int sy, const int sz,
          const int above)
{
#ifndef NO_FAR
    int mark = far_mark_x;
#endif
    for (; n > 0; n--, dx += stx, dz += stz) {
#ifdef FILL_RAYS
        hit = above == 2 ? NO_HIT : SKY_HIT;       /* (until it hits something) */
#endif
        uint16_t c = above == 2 && CAVE_LOOP ? cave_dir(r, dx, dy, dz, tdy, sky, sx, sy, sz)
                                : cast_dir(r, dx, dy, dz, tdy, sky, sx, sy, sz, above & 1, above == 4);
#ifndef NO_FAR
#ifdef FILL_RAYS
        if (c == sky && hit != SKY_HIT && hit != NO_HIT)
            c ^= 0x20;                  /* land, not sky (LAND in fill_row) */
#endif
        if (c == sky)
            far_mark[(mark >> 3) * far_rows] |= (uint8_t)(1u << (mark & 7));
        mark++;
#endif
#ifdef FLY_TRACE
        fly_map[out - fly_fb] = fly_count;
#endif
        if (scale == 1) {
            *out++ = c;
        } else {
            out[0] = out[1] = out[SCREEN_W] = out[SCREEN_W + 1] = c;
            out += 2;
        }
    }
}

static __attribute__((noinline)) void
cast_spans(const Ray *r, uint16_t *out, int n, const int scale, fix dx, fix dy, fix dz,
           fix stx, fix stz, uint32_t tdy, uint16_t sky, int kind)
{
#define SPAN(a, b, c, d) cast_span(r, out, n, scale, dx, dy, dz, stx, stz, tdy, sky, a, b, c, d)
    switch (kind) {
    case 0: SPAN(1, 1, 1, 0); break;
    case 1: SPAN(1, 1, -1, 0); break;
    case 2: SPAN(1, -1, 1, 0); break;
    case 3: SPAN(1, -1, -1, 0); break;
    case 4: SPAN(-1, 1, 1, 0); break;
    case 5: SPAN(-1, 1, -1, 0); break;
    case 6: SPAN(-1, -1, 1, 0); break;
    case 7: SPAN(-1, -1, -1, 0); break;
    /* camera above the world (only downward rays get here) */
    case 10: SPAN(1, -1, 1, 1); break;
    case 11: SPAN(1, -1, -1, 1); break;
    case 14: SPAN(-1, -1, 1, 1); break;
    case 15: SPAN(-1, -1, -1, 1); break;
    /* underground (above == 2: the cave loop) */
    case 16: SPAN(1, 1, 1, 2); break;
    case 17: SPAN(1, 1, -1, 2); break;
    case 18: SPAN(1, -1, 1, 2); break;
    case 19: SPAN(1, -1, -1, 2); break;
    case 20: SPAN(-1, 1, 1, 2); break;
    case 21: SPAN(-1, 1, -1, 2); break;
    case 22: SPAN(-1, -1, 1, 2); break;
    case 23: SPAN(-1, -1, -1, 2); break;
    /* the other realms' caverns (4: over their gaps) */
    case 24: SPAN(1, 1, 1, 4); break;
    case 25: SPAN(1, 1, -1, 4); break;
    case 26: SPAN(1, -1, 1, 4); break;
    case 27: SPAN(1, -1, -1, 4); break;
    case 28: SPAN(-1, 1, 1, 4); break;
    case 29: SPAN(-1, 1, -1, 4); break;
    case 30: SPAN(-1, -1, 1, 4); break;
    default: SPAN(-1, -1, -1, 4); break;
    }
#undef SPAN
}

/* One row of rw rays, starting with direction (dx, dy, dz) and moving (stx, 0, stz) a ray,
 * cut into runs whose direction signs don't change. */
static void cast_row(const Ray *r, uint16_t *out, int rw, int scale, fix dx, fix dy, fix dz,
                     fix stx, fix stz, uint32_t tdy, uint16_t sky)
{
    if (r->y >= WORLD_H && dy >= 0) {          /* above the world looking up: all sky */
        for (int i = 0; i < rw * scale; i++)
            out[i] = sky;
        if (scale == 2)
            for (int i = 0; i < rw * scale; i++)
                out[SCREEN_W + i] = sky;
#ifndef NO_FAR
        for (int i = 0; i < rw / 8; i++)
            far_mark[i * far_rows] = 0xFF;
#endif
        return;
    }
    const int ky = (dy < 0) << 1 | (r->y >= WORLD_H ? 8 : r->cave);
    for (int col = 0; col < rw;) {
        const int xneg = dx < 0, zneg = dz < 0;
        int n = 1;
        fix ex = dx + stx, ez = dz + stz;
        while (col + n < rw && (ex < 0) == xneg && (ez < 0) == zneg)
            n++, ex += stx, ez += stz;
        const int kind = xneg << 2 | ky | zneg;
#ifndef NO_FAR
        far_mark_x = col;
#endif
        if (scale == 1)
            cast_spans(r, out, n, 1, dx, dy, dz, stx, stz, tdy, sky, kind);
        else
            cast_spans(r, out, n, 2, dx, dy, dz, stx, stz, tdy, sky, kind);
        col += n, out += n * scale, dx = ex, dz = ez;
    }
}

/* The mirror (see render_mirror), at the end of a picture whose rays were rw by rh: k 32nds of what
 * is above the shore over each ray's pixels, taken from one pixel a ray. */
static __attribute__((noinline)) void mirror_draw(uint16_t *fb, int rw, int rh, int scale)
{
    static int16_t fold[SCREEN_W];          /* a column's rows and their images: their sum */
    static const int8_t WAVE[16] = {0, 1, 0, -1, -1, 0, 1, 1, 0, -1, 0, 1, 1, 0, -1, -1};
    const int words = rw / 32;
    for (int row = 0; row < rh; row++) {
        const uint32_t *const now = wet + row * words;
        const int k = row_sheen[row];
        if (!k)
            continue;
        const uint32_t sky = row_refl[row] * 0x10001u, rest = 32u - (uint32_t)k;
        const int wave = WAVE[row & 15];
        for (int w = 0; w < words; w++) {
            uint32_t m = now[w];
            if (!m)
                continue;
            for (uint32_t first = row ? m & ~now[w - words] : m; first; first &= first - 1)
                fold[w * 32 + __builtin_ctz(first)] = (int16_t)(2 * row - 1);
            for (int i = w * 32; m; i++, m >>= 1) {
                if (!(m & 1))
                    continue;
                const int from = fold[i] - row, col = clampi(i + wave, 0, rw - 1);
                const uint32_t c = from < 0 ? sky : fb[from * scale * SCREEN_W + col * scale] * 0x10001u;
                const uint32_t a = (c & 0x07E0F81Fu) * (uint32_t)k, b = (c >> 5 & 0x07C0F83Fu) * (uint32_t)k;
#define TWO(p) ((((((p) & 0x07E0F81Fu) * rest + a) >> 5) & 0x07E0F81Fu) | ((((p) >> 5 & 0x07C0F83Fu) * rest + b) & 0xF81F07E0u))
                if (scale == 2) {
                    uint32_t *const out = (uint32_t *)(void *)(fb + row * 2 * SCREEN_W) + i;
                    out[0] = TWO(out[0]), out[SCREEN_W / 2] = TWO(out[SCREEN_W / 2]);
                } else {
                    uint16_t *const out = fb + row * SCREEN_W + i;
                    *out = (uint16_t)TWO(*out);
                }
#undef TWO
            }
        }
    }
}

/* Sky colour for a ray climbing dy (16.16, roughly the sine of its elevation). */
static void sky_rgb(fix dy, const DayColours *d, int c[3])
{
    int a = clampi((int)((dy + FIX_FRAC(5, 100)) >> 8), 0, 256);   /* 0 at horizon .. 256 */
    a = a * 256 / 230 > 256 ? 256 : a * 256 / 230;
    a = a * (512 - a) >> 8;                    /* most of the change low down */
    const int lo = (256 - a) * (256 - a) >> 8, hi = a * a >> 8, mid = 256 - lo - hi;
    for (int q = 0; q < 3; q++)
        c[q] = (d->fog[q] * lo + d->mid[q] * mid + d->top[q] * hi) >> 8;
}

static uint16_t sky_colour(fix dy, const DayColours *d)
{
    int c[3];
    sky_rgb(dy, d, c);
    return RGB(c[0], c[1], c[2]);
}

/* --- the sun, the moon and the stars -------------------------------------------------- */

/* They turn about an axis pointing north (+z) and SKY_TILT up, so the sun rises in the
 * east (+x), passes 90 - SKY_TILT degrees up in the south and sets in the west. */
#define SKY_TILT DEG(25)
#define NSTARS 320
static fix star_dir[NSTARS][3];
static uint8_t star_mag[NSTARS];     /* 0 faint .. 2 bright */
#define row_sky (hot->row_sky)

static uint32_t isqrt64(uint64_t v)
{
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v)
        bit >>= 2;
    for (; bit; bit >>= 2)
        if (v >= r + bit)
            v -= r + bit, r = (r >> 1) + bit;
        else
            r >>= 1;
    return (uint32_t)r;
}

static void make_stars(void)
{
    uint32_t r = 0x5eed5u;
    for (int i = 0; i < NSTARS;) {
        fix v[3];
        for (int k = 0; k < 3; k++) {
            r = r * 1664525u + 1013904223u;
            v[k] = (fix)(r >> 15) - FIX_ONE;                  /* -1 .. 1 */
        }
        uint64_t len2 = (uint64_t)((int64_t)v[0] * v[0] + (int64_t)v[1] * v[1] +
                                   (int64_t)v[2] * v[2]);
        if (len2 > ((uint64_t)1 << 32) || len2 < ((uint64_t)1 << 28))   /* 1 and 1/4 */
            continue;                                        /* outside the ball, or too near 0 */
        fix len = (fix)isqrt64(len2);
        for (int k = 0; k < 3; k++)
            star_dir[i][k] = fdiv(v[k], len);
        r = r * 1664525u + 1013904223u;
        star_mag[i++] = (uint8_t)((r >> 24) < 170 ? 0 : (r >> 24) < 235 ? 1 : 2);
    }
}

/* v turned by the sky's angle a about its axis A = (0, sin T, cos T):
 * v cos a + (A x v) sin a + A (A . v)(1 - cos a). */
static void sky_turn(const fix v[3], int a, fix out[3])
{
    const fix ay = fsin(SKY_TILT), az = fcos(SKY_TILT), c = fcos(a), s = fsin(a);
    const fix cx = fmul(ay, v[2]) - fmul(az, v[1]), cy = fmul(az, v[0]), cz = -fmul(ay, v[0]);
    const fix dot = fmul(ay, v[1]) + fmul(az, v[2]), k = fmul(dot, FIX_ONE - c);
    out[0] = fmul(v[0], c) + fmul(cx, s);
    out[1] = fmul(v[1], c) + fmul(cy, s) + fmul(ay, k);
    out[2] = fmul(v[2], c) + fmul(cz, s) + fmul(az, k);
}

typedef struct {
    fix f[3], r[3], u[3];   /* the camera's forward, right and up */
} View;

/* Where direction d lands on the screen (full-detail pixels); 0 if behind or far off it. */
static int to_screen(const View *v, const fix d[3], int *px, int *py)
{
    const fix a = fmul(d[0], v->f[0]) + fmul(d[1], v->f[1]) + fmul(d[2], v->f[2]);
    if (a < FIX_FRAC(2, 10))
        return 0;
    const fix h = fdiv(fmul(d[0], v->r[0]) + fmul(d[2], v->r[2]), a);
    const fix w = fdiv(fmul(d[0], v->u[0]) + fmul(d[1], v->u[1]) + fmul(d[2], v->u[2]), a);
    *px = SCREEN_W / 2 + h / PIX_K;
    *py = SCREEN_H / 2 - w / PIX_K;
    return *px > -40 && *px < SCREEN_W + 40 && *py > -40 && *py < SCREEN_H + 40;
}

static inline uint16_t mix565(uint16_t a, int r, int g, int b, int amount)
{
    int ar, ag, ab;
    unpack(a, &ar, &ag, &ab);
    return RGB(ar + (r - ar) * amount / 256, ag + (g - ag) * amount / 256,
               ab + (b - ab) * amount / 256);
}

/* The sun and the moon, square as everything here: colour the sky pixels (those still the
 * row's sky colour) up to rad from (cx, cy), and a glow fading out to glow. The sun is paler
 * inside its edge; the moon has darker patches, two pixels to each. */
static void sky_square(uint16_t *fb, int cx, int cy, int rad, int glow, const int col[3],
                       int glow_amount, int moon)
{
    static const uint8_t PATCH[8] = {0x00, 0x0C, 0x4C, 0x40, 0x02, 0x36, 0x30, 0x00};
    const int out = glow;
    for (int y = cy - out; y <= cy + out; y++) {
        if (y < 0 || y >= SCREEN_H)
            continue;
        for (int x = cx - out; x <= cx + out; x++) {
            if (x < 0 || x >= SCREEN_W || fb[y * SCREEN_W + x] != row_sky[y])
                continue;
            const int ax = x < cx ? cx - x : x - cx, ay = y < cy ? cy - y : y - cy;
            const int d = ax > ay ? ax : ay;
            int amount = 256, pale = 0;
            if (d > rad && glow > rad)
                amount = glow_amount * (glow - d) * (glow - d) / ((glow - rad) * (glow - rad));
            else if (!moon)
                pale = d < rad - 1 ? 40 : 0;
            else if (PATCH[(y - cy + rad) * 8 / (2 * rad + 1)] >> ((x - cx + rad) * 8 / (2 * rad + 1)) & 1)
                amount = 196;
            fb[y * SCREEN_W + x] = mix565(row_sky[y], col[0] + (255 - col[0]) * pale / 64,
                                          col[1] + (255 - col[1]) * pale / 64,
                                          col[2] + (255 - col[2]) * pale / 64, amount);
        }
    }
}

int render_sky_shown;

/* The light round the sun: the sky's colour runs into the sun's, far to its sides and low over the land
 * as it rises or sets (d->wide), and close about it all day (d->close). Four by two dots at a time,
 * where they are still the sky's; how near the sun one is comes from the angle between the two
 * ways to look, whose cosine goes evenly along a row. */
int render_glow = 1;
static __attribute__((noinline)) void sky_glow(uint16_t *fb, const View *v, const DayColours *dc, const fix sun[3])
{
    const fix along = fmul(sun[0], v->f[0]) + fmul(sun[1], v->f[1]) + fmul(sun[2], v->f[2]);
    const fix right = fmul(sun[0], v->r[0]) + fmul(sun[2], v->r[2]);
    const fix up = fmul(sun[0], v->u[0]) + fmul(sun[1], v->u[1]) + fmul(sun[2], v->u[2]);
    if (!dc->wide && along < FIX_FRAC(45, 100))
        return;                          /* (by day it is only 20 degrees wide) */
    static int16_t x2[SCREEN_W / 8];     /* how far a way to look is off the middle, squared: the same in all rows */
    if (!x2[0])
        for (int i = 0; i < SCREEN_W / 8; i++) {
            const fix hx = (8 * i + 4 - SCREEN_W / 2) * PIX_K;
            x2[i] = (int16_t)(fmul(hx, hx) >> 6);
        }
    for (int y = 0; y < SCREEN_H; y += 2) {
        const fix vy = (SCREEN_H / 2 - 1 - y) * PIX_K;
        const fix by = v->f[1] + fmul(v->u[1], vy);
        if (by < -FIX_FRAC(4, 100))
            break;
        /* how low in the sky: all of the wide light at the horizon, none a third up */
        const int wide = dc->wide * clampi(256 - (int)(by * 3 >> 8), 0, 256) >> 8, close = dc->close;
        const uint32_t sky[2] = {row_sky[y] * 0x10001u, row_sky[y + 1] * 0x10001u};
        int s[3];                        /* (the sky's true colour: 565's would jump as the light changes) */
        sky_rgb(by, dc, s);
        /* two of the four by two dots at a time are as near the sun */
        fix c = along + fmul(up, vy) + fmul(right, (4 - SCREEN_W / 2) * PIX_K);
        const fix step = fmul(right, 8 * PIX_K);
        const int y2 = fmul(vy, vy) >> 6;            /* (in 1024ths, as what follows: a plain multiplication does) */
        uint32_t *out = (uint32_t *)(void *)(fb + y * SCREEN_W);
        uint32_t is[2] = {0, 0}, to[2] = {0, 0};     /* the colours last mixed, by turns, and for how much of the sun's */
        uint32_t k = 0;
        for (int x = 0; x < SCREEN_W / 4; x++, out += 2) {
            if (!(x & 1)) {
                const int at = c >> 6;
                c += step;
                if (at <= (wide ? 0 : 717)) {
                    /* (the way to look is never shorter than 1, so the cosine is c at the most: 45 degrees off the
                     * sun and more. Eight on is less than ten degrees nearer.) */
                    if (!wide)
                        x += 6, c += 3 * step, out += 12;
                    x++, out += 2;
                    continue;
                }
                /* one over the length of this way to look: 1 / sqrt(1 + x^2 + y^2) to half a percent */
                const int l2 = x2[x >> 1] + y2;                              /* 0 .. 0.77 */
                int q = at * (1024 - (l2 * 502 >> 10) + (l2 * l2 * 225 >> 20)) >> 12;     /* the cosine, in 256ths */
                q = q > 256 ? 256 : q;
                k = 0;
                if (wide || q >= 240) {
                    const int q2 = q * q >> 8, q4 = q2 * q2 >> 8, q8 = q4 * q4 >> 8, q16 = q8 * q8 >> 8;
                    k = (uint32_t)(wide * q2 + close * (q16 * q16 >> 8)) >> 9;       /* in 128ths */
                }
                if (!k) {
                    x++, out += 2;
                    continue;
                }
            }
            if (out[0] != sky[0] && out[1] != sky[0] && out[SCREEN_W / 2] != sky[1] && out[SCREEN_W / 2 + 1] != sky[1])
                continue;
            const int odd = (x ^ y >> 1) & 1;        /* (between two of the screen's colours: both, by turns) */
            if (k != is[odd]) {
                const int more = odd ? 4 : 0;
                int m[3];
                for (int i = 0; i < 3; i++)
                    m[i] = s[i] + (dc->sun[i] - s[i]) * (int)k / 128 + (i == 1 ? more / 2 : more);
                is[odd] = k, to[odd] = RGB(clampi(m[0], 0, 255), clampi(m[1], 0, 255), clampi(m[2], 0, 255)) * 0x10001u;
            }
            for (int e = 0; e < 2; e++) {
                uint32_t *const p = out + e * (SCREEN_W / 2);
                for (int i = 0; i < 2; i++) {
                    if (p[i] == sky[e])
                        p[i] = to[odd];
                    else if ((p[i] & 0xFFFF) == (sky[e] & 0xFFFF))
                        p[i] = (p[i] & 0xFFFF0000u) | (to[odd] & 0xFFFF);
                    else if (p[i] >> 16 == sky[e] >> 16)
                        p[i] = (p[i] & 0xFFFF) | (to[odd] & 0xFFFF0000u);
                }
            }
        }
    }
}

/* (a disc of radius r round (px, py) reaches the screen) */
static int disc_on_screen(int px, int py, int r)
{
    return px + r >= 0 && px - r < SCREEN_W && py + r >= 0 && py - r < SCREEN_H;
}

static void draw_sky_things(uint16_t *fb, const View *v, const DayColours *dc)
{
    static const fix east[3] = {FIX_ONE, 0, 0};
    fix d[3];
    int px, py;
    /* stars: out at night, fading through dusk and dawn */
    const int star_amount = in_end ? 256 : clampi((RENDER_LIGHTS * 14 / 32 - LIGHT_OF(day_level)) * 256 / (RENDER_LIGHTS * 10 / 32), 0, 256);
    if (star_amount > 0)
        for (int i = 0; i < NSTARS; i++) {
            sky_turn(star_dir[i], day_sun_at, d);
            if (d[1] < FIX_FRAC(3, 100) || !to_screen(v, d, &px, &py) || px < 0 ||
                px >= SCREEN_W || py < 0 || py >= SCREEN_H)
                continue;
            uint16_t *p = &fb[py * SCREEN_W + px];
            if (*p != row_sky[py])
                continue;
            const int a = star_amount * (star_mag[i] == 0 ? 140 : star_mag[i] == 1 ? 200 : 256) / 256;
            if (in_end) {                   /* (dim violet specks) */
                *p = mix565(*p, 150, 118, 206, a * 3 / 5);
                continue;
            }
            render_sky_shown = 1;
            *p = mix565(*p, 235, 238, 255, a);
            if (star_mag[i] == 2 && px + 1 < SCREEN_W && p[1] == row_sky[py])
                p[1] = mix565(p[1], 235, 238, 255, a / 2);
        }
    if (in_end)
        return;
    sky_turn(east, day_sun_at, d);
    if (d[1] > -FIX_FRAC(1, 10) && to_screen(v, d, &px, &py)) {
        render_sky_shown |= disc_on_screen(px, py, 26);
        sky_square(fb, px, py, 10, 10, dc->sun, 90, 0);
    }
    if (render_glow && (dc->wide | dc->close) && d[1] > -FIX_FRAC(3, 10))
        sky_glow(fb, v, dc, d);
    for (int k = 0; k < 3; k++)
        d[k] = -d[k];                                 /* the moon, opposite the sun */
    if (d[1] > -FIX_FRAC(1, 10) && to_screen(v, d, &px, &py)) {
        static const int moon[3] = {222, 226, 236};
        render_sky_shown |= disc_on_screen(px, py, 16);
        sky_square(fb, px, py, 8, 16, moon, 34, 1);
    }
}

/* ---- clouds ---- */

/* A flat sheet of square clouds CLOUD_Y up, CLOUD_CELL blocks to a square of the map, which
 * starts again after 64. They stand still, as the picture must while you do; walking under
 * them is what moves them. A row of the screen looks at one line of the sheet, and goes along
 * it from square to square, never pixel by pixel. */
#define CLOUD_Y 104
#define CLOUD_CELL 12
#define CLOUD_FAR (300 / CLOUD_CELL)    /* squares away, where the last of them fades */
int render_clouds = 1;
static uint32_t cloud[64][2];

static void make_clouds(void)
{
    /* smoothed noise, a value every 8 squares and one every 3: the highest are cloud */
    #define CLOUD_AT(X, Z, S) (((((uint32_t)(X) & 63) * 0x9E3779B1u ^ ((uint32_t)(Z) & 63) * 0x85EBCA77u ^ (S)) * 0xC2B2AE3Du) >> 24)
    for (int z = 0; z < 64; z++)
        for (int x = 0; x < 64; x++) {
            int sum = 0;
            for (int o = 0; o < 2; o++) {
                const int s = o ? 2 : 8, x0 = x / s, z0 = z / s, fx = x % s, fz = z % s, m = 64 / s;
                const int a = (int)CLOUD_AT(x0, z0, 77u + o) * (s - fx) + (int)CLOUD_AT((x0 + 1) % m, z0, 77u + o) * fx;
                const int b = (int)CLOUD_AT(x0, (z0 + 1) % m, 77u + o) * (s - fx) + (int)CLOUD_AT((x0 + 1) % m, (z0 + 1) % m, 77u + o) * fx;
                sum += (a * (s - fz) + b * fz) / (s * s) * (o ? 2 : 3);
            }
            if (sum > 5 * 158)
                cloud[z][x >> 5] |= 1u << (x & 31);
        }
    #undef CLOUD_AT
}

typedef uint32_t __attribute__((may_alias)) Two;    /* two pixels at once */

/* pixels x0 .. x1 - 1 of a row: those that are sky turn to c */
static inline void cloud_run(uint16_t *row, int x0, int x1, uint32_t sky, uint32_t c)
{
    uint16_t *p = row + x0, *const end = row + x1;
    if (((uintptr_t)p & 2) && p < end) {
        if (*p == sky)
            *p = (uint16_t)c;
        p++;
    }
    const uint32_t sky2 = sky | sky << 16, c2 = c | c << 16;
    for (; p + 1 < end; p += 2) {
        const uint32_t two = *(const Two *)p;
        if (two == sky2) {
            *(Two *)p = c2;
            continue;
        }
        if (p[0] == sky)
            p[0] = (uint16_t)c;
        if (p[1] == sky)
            p[1] = (uint16_t)c;
    }
    if (p < end && *p == sky)
        *p = (uint16_t)c;
}

/* Along one axis of the sheet, from at, d a pixel (16.16 squares): the pixel where the next
 * square starts and how many pixels a square is, both 16.16 */
static inline void cloud_edges(uint32_t at, int32_t d, uint32_t *next, uint32_t *step)
{
    const uint32_t size = d < 0 ? 0u - (uint32_t)d : (uint32_t)d;
    const uint32_t left = d < 0 ? at & 0xFFFF : 0x10000 - (at & 0xFFFF);
    const uint32_t s = size > 4 ? 0xFFFFFFFFu / size : 0x3FFFFFFF;
    *step = s < 0x3FFFFFFF ? s : 0x3FFFFFFF;
    *next = (uint32_t)((uint64_t)left * *step >> 16);
}

/* They are CLOUD_THICK blocks thick: their undersides first, a little greyer, then the same sheet that
 * much higher up, which shows past those edges that are turned to you: their sides, in the light. */
#define CLOUD_THICK 5
static void cloud_sheet(uint16_t *fb, const Camera *cam, const View *v, const DayColours *dc, int side);
static void draw_clouds(uint16_t *fb, const Camera *cam, const View *v, const DayColours *dc)
{
    cloud_sheet(fb, cam, v, dc, 0);
    cloud_sheet(fb, cam, v, dc, 1);
}

static __attribute__((noinline)) void cloud_sheet(uint16_t *fb, const Camera *cam, const View *v, const DayColours *dc, int side)
{
    const fix up = FIX(CLOUD_Y + (side ? CLOUD_THICK : 0)) - cam->y;
    if (up < FIX(8))
        return;
    /* squares and 16.16 parts of one: where the eye is, and how far up the sheet is */
    const uint32_t eu = (uint32_t)(cam->x / CLOUD_CELL), ev = (uint32_t)(cam->z / CLOUD_CELL);
    const fix rise = up / CLOUD_CELL;
    const int day = LIGHT_OF(day_level) * 256 / (RENDER_LIGHTS - 1), thick = 90 + day * 120 / 256;
    static const int UNDER[3] = {222, 230, 244};
    int col[3];
    for (int q = 0; q < 3; q++)
        col[q] = dc->light[q] * (side ? 255 : UNDER[q]) >> 8;
    const fix across = -(SCREEN_W / 2) * PIX_K + PIX_K / 2;
    for (int y = 0; y < SCREEN_H; y++) {
        const fix vy = (SCREEN_H / 2 - y) * PIX_K - PIX_K / 2;
        const fix by = v->f[1] + fmul(v->u[1], vy);
        if (by < FIX_FRAC(1, 16))
            break;                       /* (lower rows look lower still) */
        const fix t = fdiv(rise, by);    /* squares along the ray, for one of its length */
        const fix bx = v->f[0] + fmul(v->u[0], vy), bz = v->f[2] + fmul(v->u[2], vy);
        /* how far off the middle of the row is, for its fading (the sides fade with it) */
        const fix ax = bx < 0 ? -bx : bx, az = bz < 0 ? -bz : bz;
        const fix off = fmul(t, ax > az ? ax + az * 3 / 8 : az + ax * 3 / 8);
        if (off >= FIX(CLOUD_FAR) || (side && off >= FIX(CLOUD_FAR * 5 / 8)))
            continue;                    /* (a side that far off is less than a dot high) */
        int amount = thick;
        if (off > FIX(CLOUD_FAR / 3))
            amount = (int)((uint32_t)((uint64_t)(uint32_t)amount * (uint32_t)(FIX(CLOUD_FAR) - off) >> 16) / (uint32_t)(CLOUD_FAR - CLOUD_FAR / 3));
        /* the last trace of one would be a dark line on the glow of a low sun: there they fade sooner */
        amount -= (dc->wide * clampi(256 - (int)(by * 3 >> 8), 0, 256) >> 10) * (thick - amount) / thick;
        if (amount <= 0)
            continue;
        int s[3];                        /* (from the sky's true colour: it changes with the
                                          * light in even steps, 565's would jump) */
        sky_rgb(by, dc, s);
        for (int q = 0; q < 3; q++)
            s[q] += (col[q] - s[q]) * amount / 256;
        const uint16_t sky = row_sky[y], c = RGB(s[0], s[1], s[2]);
        if (c == sky)
            continue;
        uint32_t u = eu + (uint32_t)fmul(t, bx + fmul(v->r[0], across));
        uint32_t w = ev + (uint32_t)fmul(t, bz + fmul(v->r[2], across));
        const int32_t du = (int32_t)((int64_t)t * v->r[0] * PIX_K >> 32), dw = (int32_t)((int64_t)t * v->r[2] * PIX_K >> 32);
        uint32_t next_u, next_w, step_u, step_w;
        cloud_edges(u, du, &next_u, &step_u), cloud_edges(w, dw, &next_w, &step_w);
        uint32_t cu = u >> 16, cw = w >> 16;
        const uint32_t on_u = du < 0 ? ~0u : 1u, on_w = dw < 0 ? ~0u : 1u;
        uint16_t *const row = fb + y * SCREEN_W;
        for (int x = 0; x < SCREEN_W;) {
            const int over = cloud[cw & 63][cu >> 5 & 1] >> (cu & 31) & 1;
            uint32_t at;
            if (next_u < next_w)
                at = next_u, next_u += step_u, cu += on_u;
            else
                at = next_w, next_w += step_w, cw += on_w;
            const int to = at >= (uint32_t)FIX(SCREEN_W) ? SCREEN_W : (int)((at + 0xFFFF) >> 16);
            if (over)
                cloud_run(row, x, to, sky, c);
            x = to;
        }
    }
}

/* ---- boxes over the land (animals, part G) ---- */

static const RBox *box_list;
static int box_n;
int render_boxes_drawn;

void render_set_boxes(const RBox *boxes, int n) { box_list = boxes, box_n = n; }

static const RSprite *sprite_list;
static int sprite_n;
void render_set_sprites(const RSprite *list, int n) { sprite_list = list, sprite_n = n; }

static const RFall *fall_list;
static int fall_n;
void render_set_falls(const RFall *list, int n) { fall_list = list, fall_n = n; }

static struct { int x, y, z, stage; } crack;

void render_set_crack(int x, int y, int z, int stage)
{
    crack.x = x, crack.y = y, crack.z = z, crack.stage = stage;
}

typedef struct {
    View v;
    fix ex, ey, ez;
    int light[3], fog[3], view, cave;
    int far_known;               /* ray_far is for these eyes */
} BoxScene;

/* Fill the convex quad (x[i], y[i]) (full-detail pixels, in order round it) with c. */
static void fill_quad(uint16_t *fb, const int *x, const int *y, uint16_t c)
{
    int y0 = y[0], y1 = y[0];
    for (int i = 1; i < 4; i++)
        y0 = y[i] < y0 ? y[i] : y0, y1 = y[i] > y1 ? y[i] : y1;
    if (y1 < 0 || y0 >= SCREEN_H)
        return;
    y0 = y0 < 0 ? 0 : y0, y1 = y1 >= SCREEN_H ? SCREEN_H - 1 : y1;
    int lo[SCREEN_H], hi[SCREEN_H];
    for (int r = y0; r <= y1; r++)
        lo[r] = SCREEN_W, hi[r] = -1;
    for (int i = 0; i < 4; i++) {
        int ax = x[i], ay = y[i], bx = x[(i + 1) & 3], by = y[(i + 1) & 3];
        if (ay > by) {
            int t = ax; ax = bx, bx = t;
            t = ay; ay = by, by = t;
        }
        const int r0 = ay < y0 ? y0 : ay, r1 = by > y1 ? y1 : by;
        if (by == ay) {                 /* level: both ends on its row */
            const int xa = ax < bx ? ax : bx, xb = ax < bx ? bx : ax;
            if (r0 <= r1)
                lo[r0] = xa < lo[r0] ? xa : lo[r0], hi[r0] = xb > hi[r0] ? xb : hi[r0];
            continue;
        }
        /* x in 16.16, stepped by adding (the same values as ax + slope * (r - ay) >> 16:
         * ax's part has no fraction); it stays between ax and bx, so 32 bits hold it */
        const int32_t slope = (int32_t)(((bx - ax) * 65536) / (by - ay));
        int32_t xf = (int32_t)(((int64_t)ax * 65536) + (int64_t)slope * (r0 - ay));
        for (int r = r0; r <= r1; r++, xf += slope) {
            const int xx = xf >> 16;
            lo[r] = xx < lo[r] ? xx : lo[r], hi[r] = xx > hi[r] ? xx : hi[r];
        }
    }
    typedef uint32_t pair __attribute__((may_alias));   /* two pixels a store */
    const uint32_t cc = c | (uint32_t)c << 16;
    for (int r = y0; r <= y1; r++) {
        int a = lo[r] < 0 ? 0 : lo[r], b = hi[r] >= SCREEN_W ? SCREEN_W - 1 : hi[r];
        uint16_t *p = fb + r * SCREEN_W + a, *const e = fb + r * SCREEN_W + b + 1;
        if (p >= e)
            continue;
        if ((uintptr_t)p & 2)
            *p++ = c;
        pair *q = (pair *)p;
        for (; (uint16_t *)(q + 2) <= e; q += 2)
            q[0] = cc, q[1] = cc;
        p = (uint16_t *)q;
        for (; p < e; p++)
            *p = c;
    }
}

/* The same with a skin's map on it: (u[i], v[i]) in its texels (16.16) at the corners, straight
 * across between them (these are small and never far from flat on the screen). */
static inline __attribute__((always_inline)) void fill_map(uint16_t *fb, const int *x, const int *y, const int *u, const int *v,
                                                           const uint8_t *px, const uint16_t *col, int su, int sv, int holes)
{
    const uint32_t um = (1u << su) - 1, vm = ((1u << sv) - 1) << su;
    int y0 = y[0], y1 = y[0];
    for (int i = 1; i < 4; i++)
        y0 = y[i] < y0 ? y[i] : y0, y1 = y[i] > y1 ? y[i] : y1;
    if (y1 < 0 || y0 >= SCREEN_H)
        return;
    y0 = y0 < 0 ? 0 : y0, y1 = y1 >= SCREEN_H ? SCREEN_H - 1 : y1;
    struct { int x, u, v; } lo[SCREEN_H], hi[SCREEN_H];
    for (int r = y0; r <= y1; r++)
        lo[r].x = SCREEN_W * 9, hi[r].x = -SCREEN_W * 9;
    for (int i = 0; i < 4; i++) {
        int a = i, b = (i + 1) & 3;
        if (y[a] > y[b])
            a = b, b = i;
        const int r0 = y[a] < y0 ? y0 : y[a], r1 = y[b] > y1 ? y1 : y[b], tall = y[b] - y[a];
        /* (a corner is within eight screens of the middle: 32 bits hold all of these) */
        const int32_t dx = tall ? (x[b] - x[a]) * 65536 / tall : 0;
        const int32_t du = tall ? (u[b] - u[a]) / tall : 0, dv = tall ? (v[b] - v[a]) / tall : 0;
        for (int end = 0; end < (tall ? 1 : 2); end++) {        /* a level side: both its ends */
            const int c = end ? b : a;
            int32_t xf = (int32_t)(((int64_t)x[c] * 65536) + (int64_t)dx * (r0 - y[a]));
            int32_t uf = u[c] + (int32_t)((int64_t)du * (r0 - y[a])), vf = v[c] + (int32_t)((int64_t)dv * (r0 - y[a]));
            for (int r = r0; r <= r1; r++, xf += dx, uf += du, vf += dv) {
                const int xx = xf >> 16;
                if (xx < lo[r].x)
                    lo[r].x = xx, lo[r].u = uf, lo[r].v = vf;
                if (xx > hi[r].x)
                    hi[r].x = xx, hi[r].u = uf, hi[r].v = vf;
            }
        }
    }
    for (int r = y0; r <= y1; r++) {
        const int wide = hi[r].x - lo[r].x;
        if (wide < 0 || hi[r].x < 0 || lo[r].x >= SCREEN_W)
            continue;
        const int32_t part = wide ? (int32_t)inverse(FIX(wide)) : 0;      /* (two divisions a row were a quarter of all this) */
        const int32_t du = (int32_t)((int64_t)(hi[r].u - lo[r].u) * part >> 16), dv = (int32_t)((int64_t)(hi[r].v - lo[r].v) * part >> 16);
        int from = lo[r].x;
        int32_t uf = lo[r].u, vf = lo[r].v;
        if (from < 0)
            uf += (int32_t)((int64_t)du * -from), vf += (int32_t)((int64_t)dv * -from), from = 0;
        const int to = hi[r].x >= SCREEN_W ? SCREEN_W - 1 : hi[r].x;
        uint16_t *p = fb + r * SCREEN_W + from, *const e = fb + r * SCREEN_W + to;
        if (su == 4 && sv == 4 && !holes) {                 /* (a skin: both in one word, v on top, its texel's 4 bits first) */
            uint32_t at = (uint32_t)vf << 12 | ((uint32_t)uf >> 4 & 0xFFFF);
            const uint32_t on = ((uint32_t)dv << 12) + (uint32_t)(du >> 4);
#define SKIN col[px[(at >> 28 << 4) | (at >> 12 & 15)]]
            typedef uint32_t __attribute__((may_alias)) Two;
            if (p <= e && (uintptr_t)p & 2)
                *p++ = SKIN, at += on;
            for (; p < e; p += 2) {
                uint32_t both = SKIN;
                at += on;
                both |= (uint32_t)SKIN << 16, at += on;
                *(Two *)(void *)p = both;
            }
            if (p == e)
                *p = SKIN;
#undef SKIN
            continue;
        }
        for (; p <= e; p++, uf += du, vf += dv) {
            const int i = px[((uint32_t)(vf >> (16 - su)) & vm) | ((uint32_t)(uf >> 16) & um)];
            if (!holes || i)
                *p = col[i];
        }
    }
}
static __attribute__((noinline)) void fill_skin(uint16_t *fb, const int *x, const int *y, const int *u, const int *v,
                                                const uint8_t *px, const uint16_t col[8])
{
    fill_map(fb, x, y, u, v, px, col, 4, 4, 0);
}
/* a texture pack's: of any size, and it may have holes */
static __attribute__((noinline)) void fill_pic(uint16_t *fb, const int *x, const int *y, const int *u, const int *v,
                                               const PicFace *f, const uint16_t *col)
{
    if (f->holes)
        fill_map(fb, x, y, u, v, f->px, col, f->su, f->sv, 1);
    else
        fill_map(fb, x, y, u, v, f->px, col, f->su, f->sv, 0);
}

/* ---- the boxes' sides ----
 *
 * draw_box notes them down, far to near, with the shaped blocks in their turn between; quads_paint paints them. Between
 * the two, before the land is drawn, boxes_cover looks what they hide: sides behind nearer ones, and land. */
typedef struct {
    int16_t x[4], y[4];          /* its corners, in order round it */
    int u[4], v[4];              /* (u, v) there, in its texels (16.16), straight across between */
    const RBox *b;
    const PicFace *pf;           /* a picture (its colours are made when it shows), or */
    const uint8_t *skin;         /* a skin in the colours pal, or (neither) pal[0] alone */
    int16_t light[3], shade, f;
    int16_t shape;               /* no side: shapes[shape] in its turn (else -1) */
    uint8_t hid;                 /* nothing of it shows (boxes_cover) */
    uint8_t shadow;              /* no side: a round shadow on the ground (group_shadow), this dark */
    uint16_t pal[8];
    fix dist;
} Quad;
#define QUADS 256
static Quad quads[QUADS];
static int quad_n;
static void pic_colours(const BoxScene *s, const Quad *q, uint16_t pal[PIC_COLOURS]);

/* x / d for d of at least 1/10 (16.16), by one 32-bit reciprocal rather than a 64-bit
 * division (those were a third of a frame's work for six animals: part 3) */
static uint32_t box_recip(fix d) { return 0xFFFFFFFFu / (uint32_t)d; }
static fix over(fix x, uint32_t r) { return (fix)(((int64_t)x * r) >> 16); }

/* A corner, as eye-relative right/up/forward over forward (16.16), then pixels. */
static int corner_px(const BoxScene *s, fix x, fix y, fix z, int *px, int *py)
{
    const fix d[3] = {x - s->ex, y - s->ey, z - s->ez};
    const View *v = &s->v;
    const fix a = fmul(d[0], v->f[0]) + fmul(d[1], v->f[1]) + fmul(d[2], v->f[2]);
    if (a < FIX_FRAC(1, 10))
        return 0;
    const uint32_t ra = box_recip(a);
    const fix h = over(fmul(d[0], v->r[0]) + fmul(d[2], v->r[2]), ra);
    const fix w = over(fmul(d[0], v->u[0]) + fmul(d[1], v->u[1]) + fmul(d[2], v->u[2]), ra);
    if (h > FIX(8) || h < -FIX(8) || w > FIX(8) || w < -FIX(8))
        return 0;                                   /* far off the side of the screen */
    *px = SCREEN_W / 2 + h / PIX_K;
    *py = SCREEN_H / 2 - w / PIX_K;
    return 1;
}

/* Is a block on the line from the eye to the box's middle (stopping just short of it)? */
static int box_hidden(const World *w, const BoxScene *s, const RBox *b)
{
    const fix dx = b->x - s->ex, dy = b->y - s->ey, dz = b->z - s->ez;
    const uint64_t d2 = (uint64_t)((int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz);
    const fix dist = (fix)isqrt64(d2);
    const fix reach = dist - (b->hx > b->hz ? b->hx : b->hz);
    if (reach <= 0 || dist >= FIX(s->view))
        return 0;
    const uint32_t r = box_recip(dist);
    return world_pick(w, s->ex, s->ey, s->ez, over(dx, r), over(dy, r), over(dz, r), reach).hit;
}

/* c on a side of a box, shaded, in the light and with the fog there (f / 256) over it */
static uint16_t box_colour(const BoxScene *s, const int c[3], int shade, int f, int glow)
{
    int o[3];
    for (int q = 0; q < 3; q++) {
        o[q] = c[q] * shade / 256;
        if (!glow)
            o[q] = o[q] * s->light[q] / 256;
        o[q] += (s->fog[q] - o[q]) * f / 256;
    }
    return RGB(o[0], o[1], o[2]);
}

/* The colours of a side with a picture on it (textures.h): its own few, lit; far off they close in on their mean, as a
 * skin's do. */
#define PIC_FAR 12
#define PARTS(c) {((c) >> 11) * 263 >> 5, ((c) >> 5 & 63) * 259 >> 6, ((c) & 31) * 263 >> 5}
static int pic_near(fix dist) { return 256 - (int)((dist - FIX(PIC_FAR)) >> 8) / (PIC_FAR * 3 / 4); }

static void pic_mean(const RBox *b, const PicFace *pf, int mean[3])
{
    const int all[3] = PARTS(pf->mean), to[3] = {b->tr, b->tg, b->tb};
    for (int q = 0; q < 3; q++)
        mean[q] = all[q] + ((to[q] - all[q]) * b->tint >> 8);
}

static __attribute__((noinline)) void pic_colours(const BoxScene *s, const Quad *o, uint16_t pal[PIC_COLOURS])
{
    const RBox *const b = o->b;
    const PicFace *const pf = o->pf;
    const int to[3] = {b->tr, b->tg, b->tb}, near = pic_near(o->dist);
    int mean[3];
    pic_mean(b, pf, mean);
    if (near <= 0) {
        const uint16_t one = box_colour(s, mean, o->shade, o->f, b->glow);
        for (int i = 0; i < pf->n; i++)
            pal[i] = one;
        return;
    }
    for (int i = pf->holes; i < pf->n; i++) {
        int c[3] = PARTS(pf->pal[i]);
        if (b->tint)
            for (int q = 0; q < 3; q++)
                c[q] += (to[q] - c[q]) * b->tint >> 8;
        if (near < 256)
            for (int q = 0; q < 3; q++)
                c[q] = mean[q] + (c[q] - mean[q]) * near / 256;
        pal[i] = box_colour(s, c, o->shade, o->f, b->glow);
    }
}
#undef PARTS

static void quads_paint(uint16_t *fb, const World *w, const BoxScene *s);
static uint16_t *quad_fb;        /* when there is no more room: what there is so far is painted here, or (0) quad_over */
static const World *quad_world;
static int quad_over;

/* room for one more; the caller fills in how it looks */
static Quad *quad_new(const BoxScene *s)
{
    if (quad_n == QUADS) {
        if (quad_fb)
            quads_paint(quad_fb, quad_world, s);
        else
            quad_over = 1, quad_n = 0;
    }
    Quad *const q = &quads[quad_n++];
    q->pf = 0, q->skin = 0, q->shape = -1, q->hid = 0, q->shadow = 0;
    return q;
}
static Quad *quad_note(const BoxScene *s, const int *qx, const int *qy)
{
    Quad *const q = quad_new(s);
    for (int i = 0; i < 4; i++)
        q->x[i] = (int16_t)qx[i], q->y[i] = (int16_t)qy[i];
    return q;
}

static void note_pic(const BoxScene *s, const RBox *b, const PicFace *pf, int k,
                     const int *qx, const int *qy, int shade, int f, fix dist)
{
    Quad *const o = quad_note(s, qx, qy);
    if (!pf->holes && pic_near(dist) <= 0) {
        int mean[3];
        pic_mean(b, pf, mean);
        o->pal[0] = box_colour(s, mean, shade, f, b->glow);
        return;
    }
    o->pf = pf, o->b = b, o->shade = (int16_t)shade, o->f = (int16_t)f, o->dist = dist;
    for (int c = 0; c < 3; c++)
        o->light[c] = (int16_t)s->light[c];
    static const uint8_t FACE[6][4] = {{0, 2, 6, 4}, {1, 5, 7, 3}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 6, 7, 5}};
    for (int i = 0; i < 4; i++) {
        const int at = FACE[k][i];
        o->u[i] = at & (k < 2 ? 4 : 1) ? FIX(pf->w) - 1 : 0;
        o->v[i] = k >> 1 == 1 ? (at & 4 ? FIX(pf->h) - 1 : 0) : at & 2 ? 0 : FIX(pf->h) - 1;
    }
}

/* A box, its sides noted down; look: whether to look along its own line first (else it is known clear) */
static void draw_box(const World *w, const BoxScene *s, const RBox *b, int look)
{
    const fix dx = b->x - s->ex, dy = b->y - s->ey, dz = b->z - s->ez;
    const uint64_t d2 = (uint64_t)((int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz);
    const fix dist = (fix)isqrt64(d2);
    if (b->hide == 63 || dist >= FIX(s->view) || dist < FIX_FRAC(1, 8))
        return;
    if (look && box_hidden(w, s, b))
        return;
    /* the box's own axes */
    const fix sn = fsin(b->yaw), cs = fcos(b->yaw);
    fix ax[3][3] = {{fmul(cs, b->hx), 0, -fmul(sn, b->hx)},            /* across */
                    {0, b->hy, 0},                                      /* up */
                    {fmul(sn, b->hz), 0, fmul(cs, b->hz)}};             /* forward */
    const fix st = b->tilt ? fsin(b->tilt) : 0, ct = b->tilt ? fcos(b->tilt) : FIX_ONE;
    if (b->tilt) {
        const fix up = fmul(st, b->hy), on = fmul(ct, b->hz);
        ax[1][0] = -fmul(sn, up), ax[1][1] = fmul(ct, b->hy), ax[1][2] = -fmul(cs, up);
        ax[2][0] = fmul(sn, on), ax[2][1] = fmul(st, b->hz), ax[2][2] = fmul(cs, on);
    }
    int px[8], py[8];
    for (int i = 0; i < 8; i++) {
        const int sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1, sz = i & 4 ? 1 : -1;
        const fix x = b->x + sx * ax[0][0] + sy * ax[1][0] + sz * ax[2][0];
        const fix y = b->y + sy * ax[1][1] + sz * ax[2][1];
        const fix z = b->z + sx * ax[0][2] + sy * ax[1][2] + sz * ax[2][2];
        if (!corner_px(s, x, y, z, &px[i], &py[i]))
            return;
    }
    /* fog by distance, as the bands do (none in the first part of the view) */
    const int start = s->cave ? 200 : 400, most = s->cave ? 240 : 216;
    int f = ((int)((dist >> 6) * 1000 / (FIX(s->view) >> 6)) - start) * 1000 / (1000 - start);
    f = f <= 0 ? 0 : f > 1000 ? most : most * f / 1000 * f / 1000;
#ifndef NO_FAR
    if (!s->cave && s->view >= VIEW_MOVE)
        f = open_fog((int)(dist >> 12));
#endif
    /* faces: 0 -x 1 +x 2 -y 3 +y 4 -z 5 +z; corners by bits (x, y, z) */
    static const uint8_t FACE[6][4] = {{0, 2, 6, 4}, {1, 5, 7, 3}, {0, 4, 5, 1},
                                       {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 6, 7, 5}};
    /* one with holes shows its far sides' insides through them: those first */
    const int through = b->pic && b->pic->flags & 2;
    for (int turn = through ? -6 : 0; turn < 6; turn++) {
        const int k = turn < 0 ? turn + 6 : turn;
        const int axis = k >> 1, sign = k & 1 ? 1 : -1;
        /* outward normal . (eye - face middle) > 0: facing the eye */
        const fix *n = ax[axis == 0 ? 0 : axis == 1 ? 1 : 2];
        const fix mx = b->x + sign * n[0] - s->ex, my = b->y + sign * n[1] - s->ey,
                  mz = b->z + sign * n[2] - s->ez;
        if (((int64_t)sign * ((int64_t)n[0] * -mx + (int64_t)n[1] * -my + (int64_t)n[2] * -mz) <= 0) != (turn < 0))
            continue;
        if (b->hide >> k & 1)
            continue;
        int shade;
        if (axis == 1 && !b->tilt)
            shade = sign > 0 ? 256 : 140;
        else {                          /* sides: lighter the more they face along x */
            const fix nx = n[0] < 0 ? -n[0] : n[0], nz = n[2] < 0 ? -n[2] : n[2];
            shade = 172 + (int)(36 * nx / (nx + nz + 1));   /* (half sizes: no overflow) */
            if (b->tilt && axis) {      /* and as it leans, toward a top's or an underside's */
                const fix up = sign * (axis == 1 ? ct : st);
                shade = up > 0 ? shade + fmul(256 - shade, up) : shade + fmul(shade - 140, up);
            }
        }
        int qx[4], qy[4];
        for (int i = 0; i < 4; i++)
            qx[i] = px[FACE[k][i]], qy[i] = py[FACE[k][i]];
        if (b->pic) {
            if (b->pic->face[k] != PIC_NONE)
                note_pic(s, b, &pic_faces[b->pic->face[k]], k, qx, qy, shade, f, dist);
            continue;
        }
        const Skin *sk = skin_of(k == 5 && b->front ? b->front : b->skin);
        int col[3] = {b->r, b->g, b->b};
        const int to[3] = {b->tr, b->tg, b->tb};
        if (sk->far) {
            /* its eight colours; further off they close in on what they come to together, and
             * from there on it is one colour (texels smaller than a pixel would shimmer) */
            const int near = 256 - (int)((dist - FIX(sk->far)) >> 8) / (sk->far * 3 / 4);
            int all[8][3], mean[3] = {0, 0, 0};
            for (int i = 0; i < 8; i++)
                for (int q = 0; q < 3; q++) {
                    const int own = col[q] * (i == 0 ? 256 : i == 1 ? 220 : 280) >> 8;
                    all[i][q] = i > 2 ? sk->own[i - 3][q] : own > 255 ? 255 : own;
                    all[i][q] += (to[q] - all[i][q]) * b->tint >> 8;
                    mean[q] += all[i][q] * sk->mean[i];
                }
            for (int q = 0; q < 3; q++)
                col[q] = mean[q] >> 8;
            if (near > 0) {
                Quad *const o = quad_note(s, qx, qy);
                for (int i = 0; i < 8; i++) {
                    if (near < 256)
                        for (int q = 0; q < 3; q++)
                            all[i][q] = col[q] + (all[i][q] - col[q]) * near / 256;
                    o->pal[i] = box_colour(s, all[i], shade, f, b->glow);
                }
                /* a texel to a sixteenth of a block, from the top left of each side */
                const int wide = (sk->w ? FIX(sk->w) : (axis ? b->hx : b->hz) * 32) - 1;
                const int tall = (sk->h ? FIX(sk->h) : (axis == 1 ? b->hz : b->hy) * 32) - 1;
                for (int i = 0; i < 4; i++) {
                    const int at = FACE[k][i];
                    o->u[i] = at & (axis ? 1 : 4) ? wide : 0;
                    o->v[i] = axis == 1 ? (at & 4 ? tall : 0) : at & 2 ? 0 : tall;
                }
                o->skin = sk->px;
                continue;
            }
        } else {
            for (int q = 0; q < 3; q++)
                col[q] += (to[q] - col[q]) * b->tint >> 8;
        }
        quad_note(s, qx, qy)->pal[0] = box_colour(s, col, shade, f, b->glow);
    }
    render_boxes_drawn++;
}

/* When each texel of a face cracks as the block breaks: stage 1 (the middle) .. 8. At every
 * stage the cracks so far lie evenly round the middle, within half a texel. */
static const char CRACKS[16][17] = {
    ".....88765......",
    "........65......",
    ".........46.....",
    "........346.....",
    "6.......3.......",
    "5543...24.4....5",
    "55.33211..4.3455",
    "8..54..111233...",
    "8..5...11.......",
    ".76...2112......",
    ".554.32..2445...",
    "7..43.4..33.6788",
    "......4...346..8",
    "......5....5....",
    "......6.....5...",
    "............6...",
};

/* (u, v) in texels on face k (as FACE's: 0 -x 1 +x 2 -y 3 +y 4 -z 5 +z), v down its sides.
 * Inside the face all of it sits a third of a texel up, or the lips under the cracks would
 * bring the whole down from the middle. */
static int crack_px(const BoxScene *s, int k, int u, int v, int *px, int *py)
{
    const fix a = u * (FIX_ONE / 16), b = v * (FIX_ONE / 16) - (v > 0 && v < 16 ? FIX_ONE / 48 : 0);
    const fix far_side = k & 1 ? FIX_ONE : 0;
    const fix x = FIX(crack.x), y = FIX(crack.y), z = FIX(crack.z);
    if (k < 2)
        return corner_px(s, x + far_side, y + FIX_ONE - b, z + a, px, py);
    if (k < 4)
        return corner_px(s, x + a, y + far_side, z + b, px, py);
    return corner_px(s, x + a, y + FIX_ONE - b, z + far_side, px, py);
}

/* Can the eye see (u, v) on face k, or is a block in the way? */
static int crack_seen(const World *w, const BoxScene *s, int k, int u, int v)
{
    const fix a = u * (FIX_ONE / 16), b = v * (FIX_ONE / 16);
    const fix off = k & 1 ? FIX_ONE + FIX_ONE / 128 : -FIX_ONE / 128;
    RBox at = {.x = FIX(crack.x) + a, .y = FIX(crack.y) + FIX_ONE - b, .z = FIX(crack.z) + a};
    if (k < 2)
        at.x = FIX(crack.x) + off;
    else if (k < 4)
        at.y = FIX(crack.y) + off, at.z = FIX(crack.z) + b;
    else
        at.z = FIX(crack.z) + off;
    return !box_hidden(w, s, &at);
}

/* The cracks of the block being broken, over what is drawn: dark lines with a light lip
 * under them (light lines on a dark block), only where the eye sees its faces. */
__attribute__((noinline)) static void draw_crack(uint16_t *fb, const World *w, const BoxScene *s)
{
    const int block = world_get(w, crack.x, crack.y, crack.z);
    const fix eye[3] = {s->ex - FIX(crack.x), s->ey - FIX(crack.y), s->ez - FIX(crack.z)};
    const char most = (char)('0' + crack.stage);
    if (!block_firm((Block)block) || block_shaped((Block)block))
        return;
    /* turned one of four ways, by where the block is */
    const int flip = (crack.x * 7 + crack.y * 5 + crack.z * 3) & 3;
    for (int k = 0; k < 6; k++) {
        const int axis = k >> 1, on = k & 1 ? 1 : -1;
        if (k & 1 ? eye[axis] <= FIX_ONE : eye[axis] >= 0)
            continue;                              /* turned away */
        const Block by = world_get(w, crack.x + (axis == 0 ? on : 0), crack.y + (axis == 1 ? on : 0),
                                     crack.z + (axis == 2 ? on : 0));
        if (block_firm(by) && !block_shaped(by))
            continue;                              /* against another block */
        const int whole = crack_seen(w, s, k, 1, 1) && crack_seen(w, s, k, 15, 1) &&
                          crack_seen(w, s, k, 1, 15) && crack_seen(w, s, k, 15, 15);
        const int t = BLOCK_TEX[block][k == 3 ? 0 : k == 2 ? 2 : 1];
        const int shade = k == 3 ? 256 : k == 2 ? 140 : axis == 0 ? 208 : 172;
        int col[2][3], high = 0;                   /* the lip's and the crack's */
        for (int c = 0; c < 3; c++)
            high = src[t][LOD_FLAT][0][c] > high ? src[t][LOD_FLAT][0][c] : high;
        for (int c = 0; c < 3; c++) {
            const int v = src[t][LOD_FLAT][0][c] * shade / 256;
            const int light = tex_glows(t) ? 256 : s->light[c];
            col[0][c] = (high < 80 ? v * 3 / 4 : v + (255 - v) / 4) * light / 256;
            col[1][c] = (high < 80 ? v * 2 + 34 : v * 5 / 16) * light / 256;
        }
        for (int pass = 0; pass < 2; pass++) {
            const uint16_t c = RGB(col[pass][0], col[pass][1], col[pass][2]);
            for (int v = 0; v < 16; v++) {
                const char *row = CRACKS[flip & 1 ? 15 - v : v];
                const char *above = v ? CRACKS[flip & 1 ? 16 - v : v - 1] : 0;
#define CRACKED(R, U) ((R)[flip & 2 ? 15 - (U) : (U)] <= most && (R)[flip & 2 ? 15 - (U) : (U)] != '.')
#define HERE(U) (pass ? CRACKED(row, U) : above && CRACKED(above, U) && !CRACKED(row, U))
                for (int u = 0; u < 16; u++) {
                    if (!HERE(u))
                        continue;
                    int e = u + 1;
                    while (e < 16 && HERE(e))
                        e++;
                    int qx[4], qy[4];
                    if ((whole || crack_seen(w, s, k, (u + e) / 2, v)) &&
                        crack_px(s, k, u, v, &qx[0], &qy[0]) && crack_px(s, k, e, v, &qx[1], &qy[1]) &&
                        crack_px(s, k, e, v + 1, &qx[2], &qy[2]) && crack_px(s, k, u, v + 1, &qx[3], &qy[3]))
                        fill_quad(fb, qx, qy, c);
                    u = e;
                }
#undef HERE
#undef CRACKED
            }
        }
    }
}

int render_spot(const Camera *cam, fix x, fix y, fix z, int *px, int *py)
{
    const fix sy = fsin(cam->yaw), cy = fcos(cam->yaw), sp = fsin(cam->pitch), cp = fcos(cam->pitch);
    const BoxScene s = {.v = {{fmul(sy, cp), sp, fmul(cy, cp)}, {cy, 0, -sy}, {-fmul(sy, sp), cp, -fmul(cy, sp)}},
                        .ex = cam->x, .ey = cam->y, .ez = cam->z};
    return corner_px(&s, x, y, z, px, py) && *px >= 0 && *px < SCREEN_W && *py >= 0 && *py < SCREEN_H;
}

/* An animal: box_list[at], its body, and the others of its group, each after what is behind it.
 * Of two boxes side by side the one on the eye's side of the plane between them is the nearer;
 * by their distances alone a head's side could come over its face. */
/* The shadow of an animal whose body is b and whose feet are at `feet`: on the ground straight under it, if
 * that is near. */
static int lies_on(Block b) { return block_firm(b) && !block_shaped(b); }
static void group_shadow(const World *w, const BoxScene *s, const RBox *b, fix feet)
{
    const int x = FLOOR(b->x), z = FLOOR(b->z);
    int y = FLOOR(feet + FIX_FRAC(3, 10)) - 1, fall = 0;
    for (; y > 0 && fall < 3 && (unsigned)y < WORLD_H && !lies_on(w->blocks[WIDX(x, y, z)]) && !block_liquid(w->blocks[WIDX(x, y, z)]); fall++)
        y--;
    if ((unsigned)y >= WORLD_H - 1 || fall == 3 || !lies_on(w->blocks[WIDX(x, y, z)]))
        return;
    const fix wide = b->hx > b->hz ? b->hx : b->hz, thin = b->hx > b->hz ? b->hz : b->hx;
    const fix r = clampi((wide + thin) * 5 / 8 + FIX_FRAC(15, 100), FIX_ONE / 8, FIX(2)), top = FIX(y + 1);
    /* (it must lie on ground all round, or it would hang over an edge) */
    for (int k = 0; k < 4; k++) {
        const int nx = FLOOR(b->x + (k & 1 ? r : -r) * 3 / 4), nz = FLOOR(b->z + (k & 2 ? r : -r) * 3 / 4);
        if ((nx != x || nz != z) && (!lies_on(w->blocks[WIDX(nx, y, nz)]) || lies_on(w->blocks[WIDX(nx, y + 1, nz)])))
            return;
    }
    /* away from you and to the right, along the ground */
    const fix ax = -s->v.r[2], az = s->v.r[0];
    int px[4], py[4];
    if (!corner_px(s, b->x + fmul(ax, r), top, b->z + fmul(az, r), &px[0], &py[0]) ||
        !corner_px(s, b->x + fmul(s->v.r[0], r), top, b->z + fmul(s->v.r[2], r), &px[1], &py[1]) ||
        !corner_px(s, b->x - fmul(ax, r), top, b->z - fmul(az, r), &px[2], &py[2]) ||
        !corner_px(s, b->x - fmul(s->v.r[0], r), top, b->z - fmul(s->v.r[2], r), &px[3], &py[3]))
        return;
    if (py[2] <= py[0] || px[1] - px[3] < 3)
        return;                          /* seen from under the ground, or too small to matter */
    Quad *const q = quad_new(s);
    for (int k = 0; k < 4; k++)
        q->x[k] = (int16_t)clampi(px[k], -2000, 2000), q->y[k] = (int16_t)clampi(py[k], -2000, 2000);
    q->shadow = fall > 1 ? 2 : 3;
}

static void draw_group(const World *w, const BoxScene *s, int at, int all, const fix *far)
{
    enum { MOST = 24 };
    const RBox *body = &box_list[at], *box[MOST];
    fix mid[MOST][3], half[MOST][3], off[MOST];
    uint32_t behind[MOST], left = 0;
    const fix sn = fsin(body->yaw), cs = fcos(body->yaw);
    int n = 0;
    for (int i = at; i < all && n < MOST; i++) {
        const RBox *b = &box_list[i];
        if (b->group != body->group)
            continue;
        /* along the body's own axes, from the eye: its middle, and how far it reaches */
        const fix dx = b->x - s->ex, dz = b->z - s->ez;
        fix hy = b->hy, hz = b->hz, hx = b->hx;
        if (b->tilt) {
            const fix st = fsin(b->tilt), ct = fcos(b->tilt), up = st < 0 ? -st : st;
            hy = fmul(ct, b->hy) + fmul(up, b->hz), hz = fmul(ct, b->hz) + fmul(up, b->hy);
        }
        if (b->yaw != body->yaw) {
            fix ts = fsin(b->yaw - body->yaw), tc = fcos(b->yaw - body->yaw);
            ts = ts < 0 ? -ts : ts, tc = tc < 0 ? -tc : tc;
            hx = fmul(tc, b->hx) + fmul(ts, hz), hz = fmul(tc, hz) + fmul(ts, b->hx);
        }
        mid[n][0] = fmul(dx, cs) - fmul(dz, sn), mid[n][1] = b->y - s->ey, mid[n][2] = fmul(dx, sn) + fmul(dz, cs);
        half[n][0] = hx, half[n][1] = hy, half[n][2] = hz;
        box[n] = b, off[n] = far[i], behind[n] = 0, left |= 1u << n;
        n++;
    }
    for (int i = 1; i < n; i++)
        for (int j = 0; j < i; j++) {
            fix best = -FIX_FRAC(26, 160);          /* they may stick into each other a little */
            int nearer = 0, ways = 0;
            for (int q = 0; q < 3; q++) {
                const fix d = mid[j][q] - mid[i][q];
                const fix gap = (d < 0 ? -d : d) - half[i][q] - half[j][q];
                if (gap <= -FIX_FRAC(26, 160))
                    continue;
                /* the plane between them, from the eye, on box i's way to j */
                const fix plane = d > 0 ? mid[i][q] + half[i][q] + gap / 2 : -(mid[i][q] - half[i][q] - gap / 2);
                ways |= plane > 0 ? 1 : 2;
                if (gap > best)
                    best = gap, nearer = plane > 0 ? 1 : -1;        /* 1: i is on the eye's side */
            }
            if (ways == 3 && best > FIX_FRAC(2, 16))
                continue;                           /* apart, and each before the other: neither covers any of it */
            /* one that goes right round the other, as a headband does, is nearer from all sides */
            const int o = half[i][0] > half[j][0] ? i : j, in = i + j - o;
            fix d[3];
            for (int q = 0; q < 3; q++)
                d[q] = mid[i][q] < mid[j][q] ? mid[j][q] - mid[i][q] : mid[i][q] - mid[j][q];
            if (d[0] + half[in][0] < half[o][0] - 64 && d[2] + half[in][2] < half[o][2] - 64 &&
                (!nearer || d[1] + half[o][1] <= half[in][1]))
                nearer = o == i ? 1 : -1;
            if (nearer > 0)
                behind[i] |= 1u << j;
            else if (nearer < 0)
                behind[j] |= 1u << i;
        }
    /* one look per animal, along the line to its body */
    const int blocked = box_hidden(w, s, body);
    if (!blocked) {
        fix feet = mid[0][1] - half[0][1];
        for (int i = 1; i < n; i++)
            feet = mid[i][1] - half[i][1] < feet ? mid[i][1] - half[i][1] : feet;
        group_shadow(w, s, body, feet + s->ey);
    }
    while (left) {
        int next = -1, free = 0;        /* how many still to come are behind it: none, unless they go in a ring */
        for (int i = 0; i < n; i++) {
            if (!(left >> i & 1))
                continue;
            int over = 0;
            for (uint32_t m = behind[i] & left; m; m &= m - 1)
                over++;
            if (next < 0 || over < free || (over == free && off[i] > off[next]))
                next = i, free = over;
        }
        left &= ~(1u << next);
        const RBox *b = box[next];
        if (!blocked)
            draw_box(w, s, b, 0);
        else if (b != body && b->y + b->hy > body->y + body->hy)
            draw_box(w, s, b, 1);   /* stands up above the body: may show over the top */
    }
}

/* ---- shaped blocks (shapes.h) ----
 *
 * The rays never meet these: their cells hold air. Each one in view is drawn over the land in
 * its turn among the boxes, from far to near (by the way from cell to cell, which is right for
 * things that keep to their cells), its parts from far to near too, and of each the sides that
 * face you. A side is filled row by row between its edges; where on it a pixel looks is worked
 * out exactly every SPAN pixels, and in even steps between. If a block may stand before it, the
 * way to the ends of every other row is looked along, and where that changes in between. (Every
 * pixel of each one's rectangle looked along by itself, a farm close by took 37 million
 * instructions, four times all the rest of a picture.) */
#define SPAN 16
typedef struct {
    uint8_t axis;                /* the coordinate it holds still: x, y, z; 3, 4: corner to corner */
    uint8_t keyed;               /* has see-through dots */
    uint8_t a, b;                /* the two it runs along */
    fix c;                       /* where it is, from the eye */
    fix lo[2], hi[2];            /* its reach along those, from the eye */
    fix from[2];                 /* its picture's first texel there */
    int8_t sa, sb;               /* a texel along a and b: how far on in px */
    int16_t base;
    const uint16_t *px;
    /* running water: how high its corners are (from the eye), (lo, lo) (hi, lo) (hi, hi) (lo, hi); a top (axis 5) lies on the
     * plane y + sx * x + sz * z = c nearest to them */
    const fix *skew;
    fix sx, sz;
} Side;

typedef struct { int x, y, z; fix far; Block id; } ShapeAt;
#define SHAPES_SEEN 320
static ShapeAt shapes[SHAPES_SEEN];
static int shapes_n;
static int32_t shape_target = -1;
int render_shapes_drawn;

/* a sprite in the light and the fog there; the last few kept (never one of this shape's own given up) */
static unsigned shape_now;
static const uint16_t *sprite_lit(const BoxScene *s, int spr, int shade, int f)
{
    enum { KEPT_LOG = 7, KEPT = 1 << KEPT_LOG };
    static struct { uint32_t key, air; unsigned by; uint16_t px[256]; } kept[KEPT];
    const int glow = spr == SPR_TORCH || spr == SPR_FLAME || spr == SPR_LANTERN || spr == SPR_LANTERN_TOP || spr == SPR_VINE_LIT;
    const uint32_t light = (uint32_t)s->light[0] | (uint32_t)s->light[1] << 10 | (uint32_t)s->light[2] << 20;
    const uint32_t air = light * 31u ^ (uint32_t)(s->fog[0] << 16 | s->fog[1] << 8 | s->fog[2]);
    f &= ~15;
    const uint32_t key = 1u << 31 | (uint32_t)spr << 20 | (uint32_t)shade << 9 | (uint32_t)f;
    int at = (int)(((key ^ air * 0x9E3779u) * 2654435761u) >> (32 - KEPT_LOG));
    while (kept[at].key && (kept[at].key != key || kept[at].air != air) && kept[at].by == shape_now)
        at = (at + 1) & (KEPT - 1);
    kept[at].by = shape_now;
    if (kept[at].key == key && kept[at].air == air)
        return kept[at].px;
    kept[at].key = key, kept[at].air = air;
    for (int i = 0; i < 256; i++) {
        const uint16_t p = SPRITE_PIXELS[spr][i];
        const int c[3] = {(p >> 11) << 3, ((p >> 5) & 63) << 2, (p & 31) << 3};
        uint16_t v = p == SPRITE_KEY ? SPRITE_KEY : box_colour(s, c, glow ? 256 : shade, f, glow);
        kept[at].px[i] = v;
    }
    return kept[at].px;
}

/* The sides of a part in the cell at (cx, cy, cz) from the eye that face it; returns how many. */
static int part_sides(const BoxScene *s, const ShapePart *p, const fix cell[3], int dist, int f, Side *out)
{
    int n = 0;
    fix lo[3], hi[3];
    for (int i = 0; i < 3; i++)
        lo[i] = cell[i] + p->lo[i] * (FIX_ONE / 16), hi[i] = cell[i] + p->hi[i] * (FIX_ONE / 16);
#define FROM(Q) (cell[Q] - p->shift[Q] * (FIX_ONE / 16))
    if (p->kind == PART_UP) {                      /* a rail up a block (one to a shape) */
        static fix top[4];
        Side *const o = &out[n++];
        const int x = p->turn < SIDE_N, more = p->turn & 1;
        static const uint8_t AT[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int q = 0; q < 4; q++)
            top[q] = cell[1] + FIX_ONE / 16 + (AT[q][!x] == more ? FIX_ONE : 0) * 15 / 16;
        *o = (Side){.axis = 5, .a = 0, .b = 2, .lo = {lo[0], lo[2]}, .hi = {hi[0], hi[2]}, .from = {cell[0], cell[2]}, .keyed = 1, .skew = top};
        o->sx = (top[0] + top[3] - top[1] - top[2]) / 2, o->sz = (top[0] + top[1] - top[2] - top[3]) / 2;
        o->c = (top[0] + top[2]) / 2 + fmul(o->sx, cell[0] + FIX_ONE / 2) + fmul(o->sz, cell[2] + FIX_ONE / 2);
        o->sa = x ? -16 : 1, o->sb = x ? 1 : 16, o->base = x ? 240 : 0;
        o->px = sprite_lit(s, p->tex[0] - SPRITE, FACE_SHADE[F_TOP], f);
        return n;
    }
    if (p->kind != PART_BOX) {
        Side *o = &out[n++];
        const int slant = p->kind >= PART_D1;
        o->axis = (uint8_t)(slant ? 3 + (p->kind == PART_D2) : p->kind == PART_X ? 0 : 2);
        o->a = p->kind == PART_X ? 2 : 0, o->b = 1;
        o->c = slant ? (p->kind == PART_D1 ? cell[0] - cell[2] : cell[0] + cell[2] + FIX_ONE) : lo[o->axis];
        o->keyed = 1;
        for (int q = 0; q < 2; q++) {
            const int w = q ? o->b : o->a;
            o->lo[q] = lo[w], o->hi[q] = hi[w], o->from[q] = FROM(w);
        }
        o->sa = 1, o->sb = -16, o->base = 240, o->skew = 0;
        o->px = sprite_lit(s, p->tex[1] - SPRITE, slant ? 224 : 208, f);
        return n;
    }
    for (int axis = 0; axis < 3; axis++) {
        if (lo[axis] <= 0 && hi[axis] >= 0)
            continue;                              /* the eye is between its two */
        const int far_one = hi[axis] < 0;          /* the side of its higher coordinate */
        const int tex = p->tex[axis != 1 ? 1 : far_one ? 0 : 2];
        const int face = axis == 0 ? F_X : axis == 2 ? F_Z : far_one ? F_TOP : F_BOTTOM;
        if (p->hide >> (2 * axis + far_one) & 1)
            continue;
        Side *o = &out[n++];
        o->axis = (uint8_t)axis, o->c = far_one ? hi[axis] : lo[axis];
        o->a = axis == 0 ? 2 : 0, o->b = axis == 1 ? 2 : 1;
        for (int q = 0; q < 2; q++) {
            const int w = q ? o->b : o->a;
            o->lo[q] = lo[w], o->hi[q] = hi[w], o->from[q] = FROM(w);
        }
        if (axis != 1)
            o->sa = 1, o->sb = -16, o->base = 240;
        else if (p->turn == SIDE_N)
            o->sa = 1, o->sb = 16, o->base = 0;
        else if (p->turn == SIDE_S)
            o->sa = -1, o->sb = -16, o->base = 255;
        else if (p->turn == SIDE_W)
            o->sa = 16, o->sb = -1, o->base = 15;
        else
            o->sa = -16, o->sb = 1, o->base = 240;
        o->keyed = tex >= SPRITE, o->skew = 0;
        o->px = tex >= SPRITE ? sprite_lit(s, tex - SPRITE, FACE_SHADE[face], f)
                              : lit_now[band_now[dist]][face][tex];
    }
#undef FROM
    return n;
}

/* The pixels the box lo .. hi (from the eye) can lie in, cut off just before the eye; 0: none. */
static int shape_rect(const BoxScene *s, const fix lo[3], const fix hi[3], int r[4])
{
    const fix near = FIX_ONE / 32;
    fix q[8][3];
    int in = 0;
    for (int i = 0; i < 8; i++) {
        const fix x = i & 1 ? hi[0] : lo[0], y = i & 2 ? hi[1] : lo[1], z = i & 4 ? hi[2] : lo[2];
        q[i][0] = fmul(x, s->v.r[0]) + fmul(z, s->v.r[2]);
        q[i][1] = fmul(x, s->v.u[0]) + fmul(y, s->v.u[1]) + fmul(z, s->v.u[2]);
        q[i][2] = fmul(x, s->v.f[0]) + fmul(y, s->v.f[1]) + fmul(z, s->v.f[2]);
        in |= (q[i][2] >= near) << i;
    }
    if (!in)
        return 0;
    r[0] = r[1] = 1 << 20, r[2] = r[3] = -(1 << 20);
#define SEEN(H, V, A) do {                                                                      \
        const int64_t by = (int64_t)(A) * PIX_K;                                                \
        const int px = SCREEN_W / 2 + (int)((int64_t)(H) * 65536 / by), py = SCREEN_H / 2 - (int)((int64_t)(V) * 65536 / by); \
        r[0] = px < r[0] ? px : r[0], r[2] = px > r[2] ? px : r[2];                             \
        r[1] = py < r[1] ? py : r[1], r[3] = py > r[3] ? py : r[3];                             \
    } while (0)
    for (int i = 0; i < 8; i++) {
        if (in >> i & 1)
            SEEN(q[i][0], q[i][1], q[i][2]);
        for (int b = 1; b < 8 && in != 255; b <<= 1) {       /* an edge through the plane before the eye */
            const int j = i | b;
            if (j == i || (in >> i & 1) == (in >> j & 1))
                continue;
            const fix t = (fix)((int64_t)(near - q[i][2]) * 65536 / (q[j][2] - q[i][2]));
            SEEN(q[i][0] + fmul(q[j][0] - q[i][0], t), q[i][1] + fmul(q[j][1] - q[i][1], t), near);
        }
    }
#undef SEEN
    return 1;
}

/* Is there no block at all between the eye and this cell, whichever part of it one looks at?
 * Slab by slab along the way it is farthest off: what lies between the eye and a cell is, in
 * each, a rectangle that grows evenly from the eye's point to the cell's side. */
static int all_clear(const World *w, const BoxScene *s, const int e[3], const int to[3], int water)
{
    const fix o[3] = {s->ex, s->ey, s->ez};
    int m = 0, far = 0;
    for (int i = 0; i < 3; i++) {
        const int n = to[i] < e[i] ? e[i] - to[i] : to[i] - e[i];
        if (n > far)
            far = n, m = i;
    }
    if (far < 2) {                                 /* next to it, or one across a corner */
        for (int x = e[0] < to[0] ? e[0] : to[0]; x <= (e[0] < to[0] ? to[0] : e[0]); x++)
            for (int y = e[1] < to[1] ? e[1] : to[1]; y <= (e[1] < to[1] ? to[1] : e[1]); y++)
                for (int z = e[2] < to[2] ? e[2] : to[2]; z <= (e[2] < to[2] ? to[2] : e[2]); z++) {
                    const uint8_t b = (unsigned)y < WORLD_H ? w->blocks[WIDX(x, y, z)] : 0;
                    if (b && (x != e[0] || y != e[1] || z != e[2]) && !(water && b == B_WATER))
                        return 0;
                }
        return 1;
    }
    const int up = to[m] > e[m], p = m == 0 ? 1 : 0, q = m == 2 ? 1 : 2;
    /* from the eye to the cell's far side along m, and how the four edges go per block of it */
    const fix deep = up ? FIX(to[m] + 1) - o[m] : o[m] - FIX(to[m]);
    const uint32_t near_inv = inverse(deep - FIX_ONE), far_inv = inverse(deep);
    fix at[4][2];                                  /* p low, p high, q low, q high: now, per block */
    for (int i = 0; i < 4; i++) {
        const int k = i < 2 ? p : q;
        const fix gap = FIX(to[k] + (i & 1)) - o[k];
        /* the edge that spreads the most: to the near side if it leads away, else to the far one */
        const uint32_t inv = (gap > 0) == (i & 1) ? near_inv : far_inv;
        at[i][1] = (fix)((int64_t)gap * inv >> 16);
        at[i][0] = o[k];
    }
    fix gone = 0, next = up ? FIX(e[m] + 1) - o[m] : o[m] - FIX(e[m]);
    int c[3];
    for (int n = 0; n <= far; n++, gone = next, next += FIX_ONE) {
        fix lo[2], hi[2];
        for (int k = 0; k < 2; k++) {
            const fix l = at[2 * k][1], h = at[2 * k + 1][1];
            /* (a hair in from the edge: rounding must not touch the block it stands on) */
            lo[k] = at[2 * k][0] + fmul(l, l < 0 ? next : gone) + FIX_ONE / 128;
            hi[k] = at[2 * k + 1][0] + fmul(h, h > 0 ? next : gone) - FIX_ONE / 128;
        }
        const int last = n == far;                 /* its own slab: not past itself */
        int p0 = FLOOR(lo[0]), p1 = FLOOR(hi[0]), q0 = FLOOR(lo[1]), q1 = FLOOR(hi[1]);
        if (last)
            p0 = clampi(p0, to[p] < e[p] ? to[p] : e[p], to[p]), p1 = clampi(p1, to[p], to[p] > e[p] ? to[p] : e[p]),
            q0 = clampi(q0, to[q] < e[q] ? to[q] : e[q], to[q]), q1 = clampi(q1, to[q], to[q] > e[q] ? to[q] : e[q]);
        c[m] = up ? e[m] + n : e[m] - n;
        for (c[p] = p0; c[p] <= p1; c[p]++)
            for (c[q] = q0; c[q] <= q1; c[q]++) {
                if ((unsigned)c[1] >= WORLD_H)
                    continue;
                const uint8_t b = w->blocks[WIDX(c[0], c[1], c[2])];
                if (b && !(water && b == B_WATER) && (n || c[0] != e[0] || c[1] != e[1] || c[2] != e[2]))
                    return 0;                      /* (the eye's own does not count) */
            }
    }
    return 1;
}

/* Does the ray along d from the eye reach the cell `to` with no block before it? */
static int way_clear(const World *w, const BoxScene *s, const int e[3], const fix d[3], const uint32_t inv[3],
                     const int to[3], int water)
{
    const fix o[3] = {s->ex, s->ey, s->ez};
    int left = 0, p[3] = {e[0], e[1], e[2]};
    uint32_t next[3];
    for (int i = 0; i < 3; i++) {
        const int n = to[i] - e[i];
        left += n < 0 ? -n : n;
        const fix frac = o[i] & (FIX_ONE - 1);
        const uint64_t t = (uint64_t)(uint32_t)(d[i] > 0 ? FIX_ONE - frac : frac) * inv[i] >> 16;
        next[i] = n == 0 ? T_INF : t > T_INF ? T_INF : (uint32_t)t;
    }
    while (--left > 0) {
        const int i = next[0] <= next[1] ? (next[0] <= next[2] ? 0 : 2) : (next[1] <= next[2] ? 1 : 2);
        p[i] += to[i] > e[i] ? 1 : -1;
        next[i] = p[i] == to[i] ? T_INF : next[i] + inv[i];
        if ((unsigned)p[1] < WORLD_H) {
            const uint8_t b = w->blocks[WIDX(p[0], p[1], p[2])];
            if (b && !(water && b == B_WATER))
                return 0;
        }
    }
    return 1;
}

/* One of them, and whether something can stand before it. */
typedef struct {
    const World *w;
    const BoxScene *s;
    const int *clip;
    int e[3], to[3];             /* the eye's cell and its own */
    int water, clear, lit;
    int near, past;              /* how far off its cell begins and ends, in quarters of a block (ray_far) */
    int wet;                     /* running water: what lies behind it shows through */
    int loose;                   /* far off: what hides a part of one row hides as much of the next (3: next three) */
} Sight;

static int sees(const Sight *g, int x, int y)
{
    const View *v = &g->s->v;
#ifdef SPLIT
    /* The rays that went by here: this pixel's, and the next one up or down, whichever is
     * nearer. Where they don't agree, at an edge or on ground seen flat, it is looked at (where the land was left out too). */
    const int row = y >> 1, by = y & 1 ? (row < SCREEN_H / 2 - 1 ? row + 1 : row) : (row > 0 ? row - 1 : 0);
    if (g->past && !(land_hidden && (land_hid[row >> 2][x >> 3] | land_hid[by >> 2][x >> 3]))) {
        const int far = ray_far[row][x >> 1], too = ray_far[by][x >> 1];
        if (far >= g->past && too >= g->past)
            return 1;
        if (far < g->near && too < g->near)
            return 0;
    }
#endif
    const fix hx = (x - SCREEN_W / 2) * PIX_K + PIX_K / 2, vy = (SCREEN_H / 2 - y) * PIX_K - PIX_K / 2;
    const fix d[3] = {v->f[0] + fmul(v->u[0], vy) + fmul(v->r[0], hx), v->f[1] + fmul(v->u[1], vy),
                      v->f[2] + fmul(v->u[2], vy) + fmul(v->r[2], hx)};
    const uint32_t inv[3] = {inverse(d[0]), inverse(d[1]), inverse(d[2])};
    return way_clear(g->w, g->s, g->e, d, inv, g->to, g->water);
}

/* where between a (seen or not) and b (the other) that changes: the first pixel like b */
static int change(const Sight *g, int a, int b, int y, int at_a)
{
    while (b - a > 1) {
        const int m = (a + b) / 2;
        if (sees(g, m, y) == at_a)
            a = m;
        else
            b = m;
    }
    return b;
}

/* the part of pixels *x0 .. *x1 - 1 of row y that is seen; 0: none */
static int seen_part(const Sight *g, int y, int *x0, int *x1)
{
    const int a = *x0, b = *x1 - 1, l = sees(g, a, y), r = b == a ? l : sees(g, b, y);
    if (l && r)
        return 1;
    if (l) {
        *x1 = change(g, a, b, y, 1);
    } else if (r) {
        *x0 = change(g, a, b, y, 0);
    } else {
        const int m = (a + b) / 2;
        if (b - a < 4 || !sees(g, m, y))
            return 0;
        *x0 = change(g, a, m, y, 0), *x1 = change(g, m, b, y, 1);
    }
    return *x0 < *x1;
}

typedef struct { fix x, y; } Spot;            /* on the screen, in pixels */

/* The pixels whose middles lie in the polygon p, by rows, within clip: from[y] .. to[y] - 1.
 * Those with a common edge neither overlap nor leave a gap. 0: none; the rows go to *y0, *y1. */
static __attribute__((noinline)) int polygon_rows(const Spot *p, int n, const int clip[4], int16_t *from, int16_t *to, int *y0, int *y1)
{
    fix lo = p[0].y, hi = p[0].y;
    for (int i = 1; i < n; i++)
        lo = p[i].y < lo ? p[i].y : lo, hi = p[i].y > hi ? p[i].y : hi;
    const int top = clampi(FLOOR(lo + FIX_ONE / 2 - 1), clip[1], clip[3] + 1);
    const int bottom = clampi(FLOOR(hi + FIX_ONE / 2 - 1), clip[1], clip[3] + 1);
    if (top >= bottom)
        return 0;
    for (int y = top; y < bottom; y++)
        from[y] = SCREEN_W, to[y] = 0;
    for (int i = 0; i < n; i++) {
        Spot a = p[i], b = p[i + 1 == n ? 0 : i + 1];
        if (a.y > b.y || (a.y == b.y && a.x > b.x)) {
            const Spot q = a;
            a = b, b = q;
        }
        const int e0 = clampi(FLOOR(a.y + FIX_ONE / 2 - 1), top, bottom), e1 = clampi(FLOOR(b.y + FIX_ONE / 2 - 1), top, bottom);
        if (e0 >= e1)
            continue;
        fix slope = 0, x = a.x / 2 + b.x / 2;
        if (b.y - a.y >= FIX_ONE) {
            slope = (fix)((int64_t)(b.x - a.x) * inverse(b.y - a.y) >> 16);
            x = a.x + (fix)((int64_t)slope * (FIX(e0) + FIX_ONE / 2 - a.y) >> 16);
        }
        for (int y = e0; y < e1; y++, x += slope) {
            const int at = clampi(FLOOR(x + FIX_ONE / 2 - 1), clip[0], clip[2] + 1);
            from[y] = at < from[y] ? (int16_t)at : from[y], to[y] = at > to[y] ? (int16_t)at : to[y];
        }
    }
    *y0 = top, *y1 = bottom;
    return 1;
}

/* A side's corners on the screen, what lies behind the eye cut off; how many (0: all of it). Six at most: water's top
 * isn't level, and two of its corners across from each other can lie behind you. */
static __attribute__((noinline)) int side_corners(const BoxScene *s, const Side *o, Spot out[6])
{
    const fix near = FIX_ONE / 16;
    fix q[4][3];
    for (int i = 0; i < 4; i++) {
        fix at[3];
        const fix a = i == 1 || i == 2 ? o->hi[0] : o->lo[0], b = i >= 2 ? o->hi[1] : o->lo[1];
        if (o->axis == 5)
            at[0] = a, at[1] = o->skew[i], at[2] = b;
        else if (o->axis < 3)
            at[o->axis] = o->c, at[o->a] = a, at[o->b] = o->skew ? o->skew[i] : b;
        else
            at[0] = a, at[1] = b, at[2] = o->axis == 3 ? a - o->c : o->c - a;
        q[i][0] = fmul(at[0], s->v.r[0]) + fmul(at[2], s->v.r[2]);
        q[i][1] = fmul(at[0], s->v.u[0]) + fmul(at[1], s->v.u[1]) + fmul(at[2], s->v.u[2]);
        q[i][2] = fmul(at[0], s->v.f[0]) + fmul(at[1], s->v.f[1]) + fmul(at[2], s->v.f[2]);
    }
    int n = 0;
#define ON_SCREEN(H, V, A) do {                                                                  \
        const uint32_t inv = inverse(A);                                                         \
        const fix h = (fix)((int64_t)(H) * inv >> 16), u = (fix)((int64_t)(V) * inv >> 16);      \
        out[n].x = FIX(SCREEN_W / 2) + (fix)((int64_t)h * (int)(65536ll * 65536 / PIX_K) >> 16); \
        out[n++].y = FIX(SCREEN_H / 2) - (fix)((int64_t)u * (int)(65536ll * 65536 / PIX_K) >> 16); \
    } while (0)
    for (int i = 0; i < 4; i++) {
        const fix *a = q[i], *b = q[(i + 1) & 3];
        if (a[2] >= near)
            ON_SCREEN(a[0], a[1], a[2]);
        if ((a[2] >= near) != (b[2] >= near)) {
            /* (always from the same end: the two sides of an edge are cut at one spot) */
            const fix *l = a[2] < b[2] ? a : b, *m = a[2] < b[2] ? b : a;
            const fix t = fdiv(near - l[2], m[2] - l[2]);
            ON_SCREEN(l[0] + fmul(m[0] - l[0], t), l[1] + fmul(m[1] - l[1], t), near);
        }
    }
#undef ON_SCREEN
    return n;
}

/* n pixels of a picture (16 x 16) from its row r and column c on, both 16.16 of all of it */
static __attribute__((noinline)) void span_fill(uint16_t *out, const uint16_t *px, uint32_t r, uint32_t c, int32_t dr, int32_t dc,
                             int n, int keyed, int lit)
{
    /* (both in one word, the column on top: the row stays within its half) */
    uint32_t w = c << 16 | (r & 0xFFFF);
    const uint32_t dw = ((uint32_t)dc << 16) + (uint32_t)dr;
#define TEXEL px[(w >> 8 & 0xF0) | w >> 28]
    if (!keyed) {
        typedef uint32_t __attribute__((may_alias)) Two;
        if (n > 0 && (uintptr_t)out & 2)
            *out++ = TEXEL, w += dw, n--;
        for (; n > 1; n -= 2, out += 2) {
            uint32_t p = TEXEL;
            w += dw;
            p |= (uint32_t)TEXEL << 16, w += dw;
            *(Two *)(void *)out = p;
        }
        if (n > 0)
            *out = TEXEL;
    } else if (!lit)
        for (; n > 0; n--, out++, w += dw) {
            const uint16_t q = TEXEL;
            if (q != SPRITE_KEY)
                *out = q;
        }
    else
        for (; n > 0; n--, out++, w += dw) {
            const uint16_t q = TEXEL;
            if (q != SPRITE_KEY)
                *out = lighten(q);
        }
#undef TEXEL
}

/* the same laid over what is there, half and half */
static __attribute__((noinline)) void span_wet(uint16_t *out, const uint16_t *px, uint32_t r, uint32_t c, int32_t dr, int32_t dc, int n)
{
    typedef uint32_t __attribute__((may_alias)) Two;
    uint32_t w = c << 16 | (r & 0xFFFF);
    const uint32_t dw = ((uint32_t)dc << 16) + (uint32_t)dr, half = 0x7BEF7BEF;
#define TEXEL ((uint32_t)px[(w >> 8 & 0xF0) | w >> 28])
#define OVER(P) (*(Two *)(void *)out = (*(Two *)(void *)out >> 1 & half) + ((P) >> 1 & half))
    if (n > 0 && (uintptr_t)out & 2)
        *out = (uint16_t)((*out >> 1 & 0x7BEF) + (TEXEL >> 1 & 0x7BEF)), out++, w += dw, n--;
    if (dr < 2048 && dr > -2048 && dc < 2048 && dc > -2048)    /* (close by: two pixels and more to one of the picture's) */
        for (; n > 1; n -= 2, out += 2) {
            uint32_t p = TEXEL;
            p |= p << 16, w += 2 * dw;
            OVER(p);
        }
    else
        for (; n > 1; n -= 2, out += 2) {
            uint32_t p = TEXEL;
            w += dw;
            p |= TEXEL << 16, w += dw;
            OVER(p);
        }
    if (n > 0)
        *out = (uint16_t)((*out >> 1 & 0x7BEF) + (TEXEL >> 1 & 0x7BEF));
#undef OVER
#undef TEXEL
}

static int draw_side(uint16_t *fb, const Sight *g, const Side *o)
{
    Spot p[6];
    int16_t from[SCREEN_H], to[SCREEN_H];
    int y0, y1;
    const int n = side_corners(g->s, o, p);
    if (n < 3 || !polygon_rows(p, n, g->clip, from, to, &y0, &y1))
        return 0;
    const View *v = &g->s->v;
    const uint32_t c = (uint32_t)(o->c < 0 ? -o->c : o->c);
    const fix per = o->axis == 5 ? fmul(v->r[0], o->sx) + fmul(v->r[2], o->sz) : o->axis < 3 ? v->r[o->axis] : o->axis == 3 ? v->r[0] - v->r[2] : v->r[0] + v->r[2];
    /* the picture's rows and columns along a and b, either way round */
    const int across = o->sa == 1 || o->sa == -1;             /* its columns run along a */
    const uint32_t flip_a = o->sa < 0 ? ~0u : 0, flip_b = o->sb < 0 ? ~0u : 0;
    const uint16_t *const px = o->px;
    const int keyed = o->keyed || g->lit, level = o->axis == 1;
    /* where the ray at pixel (X, Y) meets it: along a and b, from the eye */
    fix row[3], den0 = 0;
#define TO_ROW(Y) do {                                                                           \
        const fix vy = (SCREEN_H / 2 - (Y)) * PIX_K - PIX_K / 2;                                 \
        for (int k = 0; k < 3; k++)                                                              \
            row[k] = v->f[k] + fmul(v->u[k], vy);                                                \
        den0 = o->axis == 5 ? row[1] + fmul(row[0], o->sx) + fmul(row[2], o->sz)                 \
             : o->axis < 3 ? row[o->axis] : o->axis == 3 ? row[0] - row[2] : row[0] + row[2];    \
    } while (0)
#define MEET(X, T, PA, PB) do {                                                                  \
        const fix hx = ((X) - SCREEN_W / 2) * PIX_K + PIX_K / 2;                                 \
        const uint32_t t = (T);                                                                  \
        PA = (fix)((int64_t)(row[o->a] + fmul(v->r[o->a], hx)) * t >> 16);                       \
        PB = (fix)((int64_t)(o->b == 1 ? row[1] : row[2] + fmul(v->r[2], hx)) * t >> 16);        \
    } while (0)
#define DEN(X) (den0 + fmul(per, ((X) - SCREEN_W / 2) * PIX_K + PIX_K / 2))
    /* Nearly the same distance all over (a quarter more at most, less where its texels are
     * big): then the picture lies on it evenly, wrong by half a texel at most, and its slopes
     * are worked out once. */
    /* (over all of it on the screen, whatever part is drawn now: drawn again in part, it is the
     * same picture to the dot) */
    int even = 0;
    fix least_x = p[0].x, most_x = p[0].x, least_y = p[0].y, most_y = p[0].y;
    for (int i = 1; i < n; i++) {
        least_x = p[i].x < least_x ? p[i].x : least_x, most_x = p[i].x > most_x ? p[i].x : most_x;
        least_y = p[i].y < least_y ? p[i].y : least_y, most_y = p[i].y > most_y ? p[i].y : most_y;
    }
    const int xl = clampi(FLOOR(least_x + FIX_ONE / 2 - 1), 0, SCREEN_W), xr = clampi(FLOOR(most_x + FIX_ONE / 2 - 1), 0, SCREEN_W);
    const int yt = clampi(FLOOR(least_y + FIX_ONE / 2 - 1), 0, SCREEN_H), yb = clampi(FLOOR(most_y + FIX_ONE / 2 - 1), 0, SCREEN_H);
    if (xl >= xr)
        return 0;
    int32_t ax = 0, ay = 0, bx = 0, by = 0, a0 = 0, b0 = 0, along_r = 0, along_c = 0;
    {
        fix least = FIX(1000), most = 0;
        for (int i = 0; i < 4; i++) {
            if (!(i & 1))
                TO_ROW(i ? yb : yt - 1);
            fix d = DEN(i & 1 ? xr : xl - 1);
            d = (d ^ o->c) < 0 ? 0 : d < 0 ? -d : d;
            least = d < least ? d : least, most = d > most ? d : most;
        }
        even = least > 16 && most - least < least >> (xr - xl > 64 || yb - yt > 64 ? 5 : 2);
    }
    if (even) {
        const int xm = (xl + xr) / 2, ym = (yt + yb) / 2, w = (xr - xl) / 2 + 1, h = (yb - yt) / 2 + 1;
        fix p0, q0, p1, q1;
        TO_ROW(ym);
        MEET(xm, (uint32_t)((uint64_t)c * inverse(DEN(xm)) >> 16), a0, b0);
        MEET(xm - w, (uint32_t)((uint64_t)c * inverse(DEN(xm - w)) >> 16), p0, q0);
        MEET(xm + w, (uint32_t)((uint64_t)c * inverse(DEN(xm + w)) >> 16), p1, q1);
        ax = (p1 - p0) / (2 * w), bx = (q1 - q0) / (2 * w);
        TO_ROW(ym - h);
        MEET(xm, (uint32_t)((uint64_t)c * inverse(DEN(xm)) >> 16), p0, q0);
        TO_ROW(ym + h);
        MEET(xm, (uint32_t)((uint64_t)c * inverse(DEN(xm)) >> 16), p1, q1);
        ay = (p1 - p0) / (2 * h), by = (q1 - q0) / (2 * h);
        a0 -= ax * xm + ay * ym, b0 -= bx * xm + by * ym;       /* at pixel (0, 0) */
        along_r = across ? (flip_b ? -bx : bx) : (flip_a ? -ax : ax);
        along_c = across ? (flip_a ? -ax : ax) : (flip_b ? -bx : bx);
    }
    int cut0 = 0, cut1 = 0, cut = 0;                          /* loose: the part seen of the row before */
    int state = 2, any = 0;                                   /* the row before: 0 hidden, 1 seen, 2 look */
    for (int y = y0; y < y1; y++) {
        int x0 = from[y], x1 = to[y];
        if (x0 >= x1)
            continue;
        if (!g->clear) {
            const int with = y & (g->loose | 1);              /* goes with the row before */
            if (cut && with) {
                x0 = cut0 > x0 ? cut0 : x0, x1 = cut1 < x1 ? cut1 : x1;
                if (x0 >= x1)
                    continue;
            } else if ((state == 2 && !g->loose) || y == y0 || !with) {
                const int w0 = x0, w1 = x1;
                cut = 0;
                if (!seen_part(g, y, &x0, &x1)) {
                    state = 0;
                    continue;
                }
                state = x0 == w0 && x1 == w1 ? 1 : 2;
                cut = state == 2 && g->loose, cut0 = x0 == w0 ? 0 : x0, cut1 = x1 == w1 ? SCREEN_W : x1;
            } else if (!state) {
                continue;
            }
        }
        any = 1;
        uint32_t r0 = 0, c0 = 0, r1, c1;
        uint16_t *out = fb + y * SCREEN_W + x0;
        if (even) {
            /* both ends within the side, if need be by moving the row's picture a little */
            const int k = x1 - x0 - 1;
            fix pa = a0 + ax * x0 + ay * y, pb = b0 + bx * x0 + by * y;
            fix l = ax < 0 ? pa + ax * k : pa, h = ax < 0 ? pa : pa + ax * k;
            pa += h >= o->hi[0] ? o->hi[0] - 1 - h : l < o->lo[0] ? o->lo[0] - l : 0;
            l = bx < 0 ? pb + bx * k : pb, h = bx < 0 ? pb : pb + bx * k;
            pb += h >= o->hi[1] ? o->hi[1] - 1 - h : l < o->lo[1] ? o->lo[1] - l : 0;
            const uint32_t ua = (uint32_t)(pa - o->from[0]) ^ flip_a, ub = (uint32_t)(pb - o->from[1]) ^ flip_b;
            r0 = across ? ub : ua, c0 = across ? ua : ub;
            span_fill(out, px, r0, c0, along_r, along_c, k + 1, keyed, g->lit);
            continue;
        }
        TO_ROW(y);
        const uint32_t flat = level ? (uint32_t)((uint64_t)c * inverse(den0) >> 16) : 0;
        /* where the middle of pixel X looks, row and column of the picture in 16.16 of all of it */
#define LOOK(X, ROW, COL) do {                                                                   \
            fix pa, pb;                                                                          \
            MEET(X, level ? flat : (uint32_t)((uint64_t)c * inverse(DEN(X)) >> 16), pa, pb);     \
            pa = pa < o->lo[0] ? o->lo[0] : pa >= o->hi[0] ? o->hi[0] - 1 : pa;                  \
            pb = pb < o->lo[1] ? o->lo[1] : pb >= o->hi[1] ? o->hi[1] - 1 : pb;                  \
            const uint32_t ua = (uint32_t)(pa - o->from[0]) ^ flip_a, ub = (uint32_t)(pb - o->from[1]) ^ flip_b; \
            ROW = across ? ub : ua, COL = across ? ua : ub;                                      \
        } while (0)
        LOOK(x0, r0, c0);
        for (int x = x0; x < x1;) {
            int k = x1 - 1 - x;                               /* on to the last pixel, or SPAN further */
            int32_t dr = 0, dc = 0;
            r1 = r0, c1 = c0;
            if (k > SPAN && !level)
                k = SPAN;
            if (k > 0) {
                LOOK(x + k, r1, c1);
                if (k == SPAN)
                    dr = (int32_t)(r1 - r0) / SPAN, dc = (int32_t)(c1 - c0) / SPAN;
                else
                    dr = (int32_t)(r1 - r0) / k, dc = (int32_t)(c1 - c0) / k;
            }
            x += k;
            if (x == x1 - 1)
                k++, x++;                                     /* and that one too */
            span_fill(out, px, r0, c0, dr, dc, k, keyed, g->lit);
            out += k;
            r0 = r1, c0 = c1;
        }
#undef LOOK
#undef DEN
#undef MEET
#undef TO_ROW
    }
    return any;
}

/* Could part a hide some of part b (both from the eye)? Not if a plane lies between them with
 * the eye on b's side of it. Those that run into each other: the later in the list. */
static int may_hide(const fix a[2][3], const fix b[2][3], int later)
{
    int apart = 0;
    for (int k = 0; k < 3; k++) {
        if (a[0][k] >= b[1][k]) {
            if (a[0][k] >= 0)
                return 0;
            apart = 1;
        }
        if (a[1][k] <= b[0][k]) {
            if (a[1][k] <= 0)
                return 0;
            apart = 1;
        }
    }
    return apart || later;
}

/* A plant (or a window, a lamp) some way off: is all of it seen (1), or none (0)? Four looks at it, for they stand about
 * by the hundred; -1: some of it, so row by row. */
int render_plant_looks = 1;
static int plant_seen(const Sight *g, const fix cell[3])
{
    const fix in = FIX_ONE / 8, lo[3] = {cell[0] + in, cell[1], cell[2] + in},
              hi[3] = {cell[0] + FIX_ONE - in, cell[1] + FIX_FRAC(13, 16), cell[2] + FIX_ONE - in};
    int r[4], n = 0;
    if (!shape_rect(g->s, lo, hi, r))
        return -1;
    const int side = (r[2] - r[0]) / 5, top = r[1] + 1, low = r[3] - 1;
    if (r[0] < 0 || r[1] < 0 || r[2] >= SCREEN_W || r[3] >= SCREEN_H)
        return -1;                       /* (over the edge of the screen: as the near ones) */
    n = sees(g, r[0] + side, low) + sees(g, r[2] - side, low);
    if (n == 1)
        return -1;
    n += sees(g, r[0] + side, top);
    if (n == 1 || n == 2)
        return -1;
    n += sees(g, r[2] - side, top);
    return n == 4 ? 1 : n ? -1 : 0;
}

/* thin things that grow: two or four sheets, much air between them */
static int leafy(Block b)
{
    return shape_plant(b) || shape_wild(b) || shape_wheat(b) || shape_wart(b) || b == B_WHEAT || b == B_REEDS || b == B_BERRY_BUSH ||
           shape_vine(b) || b == S_ROOTS || b == S_WEB || shape_drip(b);
}

/* A side of running water: as draw_side, but only what water needs (its columns along a, never cut out). That one is so long
 * that it pushed itself and draw_flow out of the instruction cache for every cell of a stream. */
static __attribute__((noinline)) int draw_sheet(uint16_t *fb, const Sight *g, const Side *o)
{
    Spot p[6];
    int16_t from[SCREEN_H], to[SCREEN_H];
    int y0, y1;
    const int n = side_corners(g->s, o, p);
    if (n < 3 || !polygon_rows(p, n, g->clip, from, to, &y0, &y1))
        return 0;
    const View *const v = &g->s->v;
    const uint32_t c = (uint32_t)(o->c < 0 ? -o->c : o->c), flip = o->sb < 0 ? ~0u : 0;
    /* where a ray meets it, along a and b, is c * (at[0], at[1]) / at[2]: each so much, and so much more by the ray's way up
     * and across the picture */
    fix of[3][3];
    for (int k = 0; k < 3; k++) {
        const fix *const d = k == 0 ? v->f : k == 1 ? v->u : v->r;
        const fix dy = k == 2 ? 0 : d[1];
        of[0][k] = d[o->a], of[1][k] = o->b == 1 ? dy : d[2];
        of[2][k] = o->axis == 5 ? dy + fmul(d[0], o->sx) + fmul(d[2], o->sz) : d[o->axis];
    }
    int cut0 = 0, cut1 = 0, state = 0, like = -1, any = 0;    /* like: this row's picture runs along as the last one's did */
    int32_t dr = 0, dc = 0;
    for (int y = y0; y < y1; y++) {
        int x0 = from[y], x1 = to[y];
        if (x0 >= x1)
            continue;
        if (!g->clear) {
            if (y == y0 || !(y & (g->loose | 1)) || (state == 2 && !g->loose)) {
                const int w0 = x0, w1 = x1;
                state = seen_part(g, y, &x0, &x1) ? 1 + (x0 != w0 || x1 != w1) : 0;
                cut0 = x0 == w0 ? 0 : x0, cut1 = x1 == w1 ? SCREEN_W : x1;
            } else {
                x0 = cut0 > x0 ? cut0 : x0, x1 = cut1 < x1 ? cut1 : x1;
            }
            if (!state || x0 >= x1)
                continue;
        }
        any = 1;
        const fix vy = (SCREEN_H / 2 - y) * PIX_K - PIX_K / 2;
        const fix ra = of[0][0] + fmul(of[0][1], vy), rb = of[1][0] + fmul(of[1][1], vy), rd = of[2][0] + fmul(of[2][1], vy);
        uint32_t r0, c0, r1, c1;
#define LOOK(X, ROW, COL) do {                                                                   \
            const fix hx = ((X) - SCREEN_W / 2) * PIX_K + PIX_K / 2;                             \
            const uint32_t t = (uint32_t)((uint64_t)c * inverse(rd + fmul(of[2][2], hx)) >> 16); \
            fix pa = (fix)((int64_t)(ra + fmul(of[0][2], hx)) * t >> 16), pb = (fix)((int64_t)(rb + fmul(of[1][2], hx)) * t >> 16); \
            pa = pa < o->lo[0] ? o->lo[0] : pa >= o->hi[0] ? o->hi[0] - 1 : pa;                  \
            pb = pb < o->lo[1] ? o->lo[1] : pb >= o->hi[1] ? o->hi[1] - 1 : pb;                  \
            ROW = (uint32_t)(pb - o->from[1]) ^ flip, COL = (uint32_t)(pa - o->from[0]);         \
        } while (0)
        LOOK(x0, r0, c0);
        /* a row runs evenly if its two ends are about as far off (an eighth: wrong by half a texel at most); else by pieces */
        const fix turn = fmul(of[2][2], (x1 - x0) * PIX_K);
        const int straight = (turn < 0 ? -turn : turn) < (rd < 0 ? -rd : rd) >> 3;
        for (int x = x0; x < x1;) {
            const int all = x1 - x, k = straight || all <= SPAN ? all : SPAN;
            if (k > 1 && (!straight || y != like)) {          /* (what it is a pixel on: a division takes this processor long) */
                const int32_t part = (int32_t)inverse(FIX(k - (k == all)));
                LOOK(x + k - (k == all), r1, c1);
                dr = (int32_t)((int64_t)(int32_t)(r1 - r0) * part >> 16), dc = (int32_t)((int64_t)(int32_t)(c1 - c0) * part >> 16);
                like = straight ? y | 1 : -1;
            }
            uint16_t *const out = fb + y * SCREEN_W + x;
            if (g->wet)
                span_wet(out, o->px, r0, c0, dr, dc, k);
            else
                span_fill(out, o->px, r0, c0, dr, dc, k, 0, 0);
            x += k, r0 = r1, c0 = c1;
        }
#undef LOOK
    }
    return any;
}

/* Running water: its top, sloping from corner to corner as what runs round it lies, and its sides where it ends
 * in the open. A corner lies as high as what meets there on the whole (nothing, where the cell is open, too); a
 * source's, or under more of it, at the full height. */
static void draw_flow(uint16_t *fb, const World *w, const BoxScene *s, const ShapeAt *a, const fix cell[3], int dist, Sight *g)
{
    const int kind = liquid_kind(a->id), t = BLOCK_TEX[liquid_source(kind)][0];
    int high[3][3];                                /* in eighths; 16: up to the top; -1: rock */
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) {
            const int x = a->x + i - 1, z = a->z + k - 1;
            const Block b = i == 1 && k == 1 ? a->id : world_get(w, x, a->y, z);
            high[i][k] = liquid_kind(b) == kind ? liquid_high(b) == 8 || liquid_kind(world_get(w, x, a->y + 1, z)) == kind ? 16 : liquid_high(b)
                       : block_solid(b) ? -1 : 0;
        }
    static const uint8_t AT[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    fix top[4];
    for (int q = 0; q < 4; q++) {
        int sum = 0, n = 0, full = 0;
        for (int m = 0; m < 4; m++) {
            const int h = high[AT[q][0] + (m & 1)][AT[q][1] + (m >> 1)];
            full |= h == 16;
            if (h >= 0)
                sum += h, n++;
        }
        top[q] = cell[1] + (full ? FIX_ONE : sum * (FIX_ONE / 8) / (n ? n : 1));
    }
    Side side[5];
    fix edge[4][4];
    int n = 0;
    const Side base = {.lo = {cell[0], cell[2]}, .hi = {cell[0] + FIX_ONE, cell[2] + FIX_ONE}, .from = {cell[0], cell[2]}};
    const uint16_t (*const lit)[TEX_COUNT][TEX_SIZE * TEX_SIZE] = lit_now[band_now[dist]];
    {
        Side *const o = &side[n];
        *o = base;
        o->axis = 5, o->a = 0, o->b = 2, o->skew = top, o->sa = 1, o->sb = 16, o->px = lit[F_TOP][t];
        o->sx = (top[0] + top[3] - top[1] - top[2]) / 2, o->sz = (top[0] + top[1] - top[2] - top[3]) / 2;
        const fix mx = cell[0] + FIX_ONE / 2, mz = cell[2] + FIX_ONE / 2;
        o->c = (top[0] + top[1] + top[2] + top[3]) / 4 + fmul(o->sx, mx) + fmul(o->sz, mz);
        n += o->c < 0 && liquid_kind(world_get(w, a->x, a->y + 1, a->z)) != kind;
    }
    for (int k = 0; k < 4; k++) {
        static const uint8_t ENDS[4][2] = {{0, 3}, {1, 2}, {0, 1}, {3, 2}};
        const int axis = k < 2 ? 0 : 2, i = 1 + SIDE_STEP[k][0], j = 1 + SIDE_STEP[k][1];
        if ((k & 1 ? cell[axis] + FIX_ONE >= 0 : cell[axis] <= 0) || high[i][j])
            continue;                              /* turned away, or against something */
        Side *const o = &side[n++];
        *o = base;
        o->axis = (uint8_t)axis, o->a = (uint8_t)(2 - axis), o->b = 1, o->c = cell[axis] + (k & 1 ? FIX_ONE : 0);
        o->lo[0] = o->from[0] = cell[o->a], o->hi[0] = cell[o->a] + FIX_ONE;
        o->lo[1] = o->from[1] = cell[1], o->hi[1] = cell[1] + FIX_ONE;
        o->sa = 1, o->sb = -16, o->px = lit[axis ? F_Z : F_X][t];
        edge[k][0] = edge[k][1] = cell[1], edge[k][2] = top[ENDS[k][1]], edge[k][3] = top[ENDS[k][0]], o->skew = edge[k];
    }
    if (!n)
        return;
    g->clear = g->clear || all_clear(w, s, g->e, g->to, g->water);
    g->wet = kind != LIQUID_LAVA;
    int drawn = 0;
    for (int i = n - 1; i >= 0; i--)
        drawn |= draw_sheet(fb, g, &side[i]);
    render_shapes_drawn += drawn;
}

static void draw_shape(uint16_t *fb, const World *w, const BoxScene *s, const ShapeAt *a, const int clip[4])
{
    Sight g = {.w = w, .s = s, .clip = clip, .e = {FLOOR(s->ex), FLOOR(s->ey), FLOOR(s->ez)}, .to = {a->x, a->y, a->z}};
    const fix cell[3] = {FIX(a->x) - s->ex, FIX(a->y) - s->ey, FIX(a->z) - s->ez};
    /* the light and fog, by how far off its middle is */
    const fix mx = cell[0] + FIX_ONE / 2, my = cell[1] + FIX_ONE / 2, mz = cell[2] + FIX_ONE / 2;
    const fix dist = (fix)isqrt64((uint64_t)((int64_t)mx * mx + (int64_t)my * my + (int64_t)mz * mz));
    if (dist >= FIX(s->view))
        return;
    int f = ((int)((dist >> 6) * 1000 / (FIX(s->view) >> 6)) - 200) * 1000 / 800;
    f = f <= 0 ? 0 : 240 * f / 1000 * f / 1000;
#ifndef NO_FAR
    if (!s->cave && s->view >= VIEW_MOVE)
        f = open_fog((int)(dist >> 12));
#endif
    g.water = (unsigned)g.e[1] < WORLD_H && w->blocks[WIDX(g.e[0], g.e[1], g.e[2])] == B_WATER;
#ifdef SPLIT
    if (s->far_known) {
        const View *const v = &s->v;
        const fix mid = fmul(mx, v->f[0]) + fmul(my, v->f[1]) + fmul(mz, v->f[2]);
        const fix half = ((v->f[0] < 0 ? -v->f[0] : v->f[0]) + (v->f[1] < 0 ? -v->f[1] : v->f[1]) + (v->f[2] < 0 ? -v->f[2] : v->f[2])) / 2;
        g.near = (mid - half) >> 14, g.past = (mid + half + (1 << 14) - 1) >> 14;
        g.past = g.past < 1 ? 1 : g.past;
    }
#endif
    const int far_off = dist > FIX(8) && render_plant_looks, far_plant = far_off && leafy(a->id), look = far_off ? plant_seen(&g, cell) : -1;
    if (!look)
        return;
    g.loose = !render_plant_looks ? 0 : dist > FIX(16) ? 3 : dist > (leafy(a->id) ? FIX(4) : FIX(8));
    g.clear = look == 1;
    if (shape_flow(a->id)) {
        draw_flow(fb, w, s, a, cell, FLOOR(dist), &g);
        return;
    }
    g.clear = g.clear || all_clear(w, s, g.e, g.to, g.water);
    g.lit = (int32_t)WIDX(a->x, a->y, a->z) == shape_target;
    shape_now++;
    ShapePart part[SHAPE_PARTS];
    fix at[SHAPE_PARTS][2][3];
    int parts = shape_parts(a->id, world_joins(w, a->x, a->y, a->z, a->id), part);
    if (far_plant && parts == 4) {                      /* corn a way off: two sheets do for its four */
        for (int i = 0; i < 2; i++)
            part[i] = (ShapePart){(uint8_t)(PART_D1 + i), {0, 0, 0}, {16, 16, 16}, {0, part[0].tex[1], 0}, {0, 0, 0}, SIDE_N, 0};
        parts = 2;
    }
    for (int i = 0; i < parts; i++)
        for (int k = 0; k < 3; k++)
            at[i][0][k] = cell[k] + part[i].lo[k] * (FIX_ONE / 16), at[i][1][k] = cell[k] + part[i].hi[k] * (FIX_ONE / 16);
    int drawn = 0;
    if (part[0].kind == PART_D1 && far_plant) {         /* (so far off, whichever is in front looks the same) */
        for (int i = 0; i < 2; i++) {
            Side side;
            part_sides(s, &part[i], cell, FLOOR(dist), f, &side);
            drawn |= draw_side(fb, &g, &side);
        }
    } else if (part[0].kind == PART_D1) {
        /* two sheets through each other: their four halves, from far to near */
        Side half[4];
        fix far[4];
        int order[4];
        for (int i = 0; i < 4; i++) {
            part_sides(s, &part[i / 2], cell, FLOOR(dist), f, &half[i]);
            const fix mid = (half[i].lo[0] + half[i].hi[0]) / 2;
            half[i].lo[0] = i & 1 ? mid : half[i].lo[0], half[i].hi[0] = i & 1 ? half[i].hi[0] : mid;
            const fix x = (half[i].lo[0] + half[i].hi[0]) / 2, z = half[i].axis == 3 ? x - half[i].c : half[i].c - x;
            far[i] = fmul(x, x) + fmul(z, z);
            int j = i;
            for (; j > 0 && far[order[j - 1]] < far[i]; j--)
                order[j] = order[j - 1];
            order[j] = i;
        }
        for (int i = 0; i < 4; i++)
            drawn |= draw_side(fb, &g, &half[order[i]]);
    } else {
        for (unsigned left = (1u << parts) - 1; left;) {
            int next = -1;
            for (int i = 0; i < parts && next < 0; i++) {
                int hides = !(left >> i & 1);
                for (int k = 0; k < parts && !hides; k++)
                    hides = k != i && (left >> k & 1) && may_hide(at[i], at[k], i > k);
                next = hides ? next : i;
            }
            next = next < 0 ? __builtin_ctz(left) : next;
            left &= ~(1u << next);
            Side side[3];
            const int n = part_sides(s, &part[next], cell, FLOOR(dist), f, side);
            for (int i = 0; i < n; i++) {
                /* sheets farther off and nearly edge on: hardly a pixel wide */
                const fix c = side[i].c < 0 ? -side[i].c : side[i].c;
                if (part[next].kind == PART_BOX || dist < FIX(4) || c * 5 > dist)
                    drawn |= draw_side(fb, &g, &side[i]);
            }
        }
    }
    render_shapes_drawn += drawn;
}

/* Is the way along d (as far ahead as t) from the eye clear of blocks? */
static int open_to(const World *w, const BoxScene *s, const int e[3], const fix d[3], fix far, int water)
{
    const fix o[3] = {s->ex, s->ey, s->ez};
    uint32_t next[3], inv[3];
    int p[3] = {e[0], e[1], e[2]};
    for (int i = 0; i < 3; i++) {
        const fix frac = o[i] & (FIX_ONE - 1);
        inv[i] = inverse(d[i]);
        const uint64_t t = (uint64_t)(uint32_t)(d[i] > 0 ? FIX_ONE - frac : frac) * inv[i] >> 16;
        next[i] = t > T_INF ? T_INF : (uint32_t)t;
    }
    for (int n = 0; n < 200; n++) {
        const int i = next[0] <= next[1] ? (next[0] <= next[2] ? 0 : 2) : (next[1] <= next[2] ? 1 : 2);
        if (next[i] >= (uint32_t)far)
            return 1;
        p[i] += d[i] > 0 ? 1 : -1;
        next[i] += inv[i];
        if ((unsigned)p[1] < WORLD_H) {
            const uint8_t b = w->blocks[WIDX(p[0], p[1], p[2])];
            if (b && !(water && b == B_WATER))
                return 0;
        }
    }
    return 0;
}

static void draw_sprite(uint16_t *fb, const World *w, const BoxScene *s, const RSprite *p)
{
    const View *v = &s->v;
    const fix dx = p->x - s->ex, dy = p->y - s->ey, dz = p->z - s->ez;
    const fix a = fmul(dx, v->f[0]) + fmul(dy, v->f[1]) + fmul(dz, v->f[2]);
    if (a < FIX_ONE / 4 || a > FIX(s->view))
        return;
    const fix h = fmul(dx, v->r[0]) + fmul(dz, v->r[2]), u = fmul(dx, v->u[0]) + fmul(dy, v->u[1]) + fmul(dz, v->u[2]);
    const int64_t by = (int64_t)a * PIX_K;
    const int mx = SCREEN_W / 2 + (int)((int64_t)h * 65536 / by), my = SCREEN_H / 2 - (int)((int64_t)u * 65536 / by);
    const int wide = (int)((int64_t)p->size * 65536 / by);
    if (wide < 2 || mx + wide < 0 || mx - wide > SCREEN_W || my + wide < 0 || my - wide > SCREEN_H)
        return;
    int f = ((int)((a >> 6) * 1000 / (FIX(s->view) >> 6)) - 200) * 1000 / 800;
    f = f <= 0 ? 0 : 240 * f / 1000 * f / 1000;
    uint16_t lit[256];
    for (int i = 0; i < 256; i++) {
        const uint16_t q = p->px[i];
        const int c[3] = {(q >> 11) << 3, ((q >> 5) & 63) << 2, (q & 31) << 3};
        lit[i] = q == SPRITE_KEY ? SPRITE_KEY : box_colour(s, c, 256, f, p->glow);
    }
    const int e[3] = {FLOOR(s->ex), FLOOR(s->ey), FLOOR(s->ez)}, to[3] = {FLOOR(p->x), FLOOR(p->y), FLOOR(p->z)};
    const int water = (unsigned)e[1] < WORLD_H && w->blocks[WIDX(e[0], e[1], e[2])] == B_WATER;
    const int clear = all_clear(w, s, e, to, water);
    const int x0 = mx - wide / 2, y0 = my - wide / 2, step = FIX(16) / wide;
    for (int y = y0 < 0 ? 0 : y0; y < y0 + wide && y < SCREEN_H; y++)
        for (int x = x0 < 0 ? 0 : x0; x < x0 + wide && x < SCREEN_W; x++) {
            const uint16_t c = lit[((y - y0) * step >> 16) * 16 + ((x - x0) * step >> 16)];
            if (c == SPRITE_KEY)
                continue;
            if (!clear) {
                const fix vy = (SCREEN_H / 2 - y) * PIX_K - PIX_K / 2, hx = (x - SCREEN_W / 2) * PIX_K + PIX_K / 2;
                const fix d[3] = {v->f[0] + fmul(v->u[0], vy) + fmul(v->r[0], hx), v->f[1] + fmul(v->u[1], vy),
                                  v->f[2] + fmul(v->u[2], vy) + fmul(v->r[2], hx)};
                if (!open_to(w, s, e, d, a - FIX_ONE / 16, water))
                    continue;
            }
            fb[y * SCREEN_W + x] = c;
        }
}

/* A block that falls: as one of the shaped blocks, but between two cells (or four). */
static void draw_fall(uint16_t *fb, const World *w, const BoxScene *s, const RFall *a, const int clip[4])
{
    const fix cell[3] = {a->x - s->ex, a->y - s->ey, a->z - s->ez};
    const fix mx = cell[0] + FIX_ONE / 2, my = cell[1] + FIX_ONE / 2, mz = cell[2] + FIX_ONE / 2;
    const fix dist = (fix)isqrt64((uint64_t)((int64_t)mx * mx + (int64_t)my * my + (int64_t)mz * mz));
    if (dist >= FIX(s->view) || dist < FIX_ONE / 2)
        return;                                    /* (the eye in the middle of it sees through it) */
    const View *const v = &s->v;
    const fix mid = fmul(mx, v->f[0]) + fmul(my, v->f[1]) + fmul(mz, v->f[2]);
    const fix aside = fmul(mx, v->r[0]) + fmul(mz, v->r[2]), over = fmul(mx, v->u[0]) + fmul(my, v->u[1]) + fmul(mz, v->u[2]);
    /* behind you, or beside the picture (its corners' places on the screen would leave 32 bits) */
    if (mid < -FIX_ONE || (aside < 0 ? -aside : aside) - fmul(mid, SCREEN_W / 2 * PIX_K) > FIX(5) / 4 ||
        (over < 0 ? -over : over) - fmul(mid, SCREEN_H / 2 * PIX_K) > FIX(5) / 4)
        return;
    Sight g = {.w = w, .s = s, .clip = clip, .e = {FLOOR(s->ex), FLOOR(s->ey), FLOOR(s->ez)},
               .to = {FLOOR(a->x + FIX_ONE / 2), FLOOR(a->y + FIX_ONE / 2), FLOOR(a->z + FIX_ONE / 2)}, .lit = a->lit};
    g.water = (unsigned)g.e[1] < WORLD_H && w->blocks[WIDX(g.e[0], g.e[1], g.e[2])] == B_WATER;
#ifdef SPLIT
    if (s->far_known) {
        const fix half = ((v->f[0] < 0 ? -v->f[0] : v->f[0]) + (v->f[1] < 0 ? -v->f[1] : v->f[1]) + (v->f[2] < 0 ? -v->f[2] : v->f[2])) / 2;
        g.near = (mid - half) >> 14, g.past = (mid + half + (1 << 14) - 1) >> 14;
        g.past = g.past < 1 ? 1 : g.past;
    }
#endif
    g.loose = dist > FIX(16) ? 3 : dist > FIX(8);
    g.clear = all_clear(w, s, g.e, g.to, g.water);
    const uint8_t *const t = BLOCK_TEX[a->b];
    const ShapePart part = {PART_BOX, {0, 0, 0}, {16, 16, 16}, {t[0], t[1], t[2]}, {0, 0, 0}, SIDE_N, 0};
    Side side[3];
    shape_now++;
    const int n = part_sides(s, &part, cell, FLOOR(dist), 0, side);
    int drawn = 0;
    for (int i = 0; i < n; i++)
        drawn |= draw_side(fb, &g, &side[i]);
    render_shapes_drawn += drawn;
}

/* The things that face you, and the blocks that fall, put among the shaped blocks (id 0). */
static void sprites_find(const BoxScene *s)
{
    for (int i = 0; i < fall_n && shapes_n < SHAPES_SEEN; i++) {
        const fix dx = fall_list[i].x + FIX_ONE / 2 - s->ex, dy = fall_list[i].y + FIX_ONE / 2 - s->ey, dz = fall_list[i].z + FIX_ONE / 2 - s->ez;
        shapes[shapes_n++] = (ShapeAt){i, 1, 0, (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz), 0};
    }
    for (int i = 0; i < sprite_n && shapes_n < SHAPES_SEEN; i++) {
        const RSprite *p = &sprite_list[i];
        ShapeAt *o = &shapes[shapes_n++];
        const fix dx = p->x - s->ex, dy = p->y - s->ey, dz = p->z - s->ez;
        o->x = i, o->y = o->z = 0, o->id = 0;
        o->far = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz);
    }
}

/* The shaped blocks that could show, the farthest first. */
#ifndef PLANT_VIEW
#define PLANT_VIEW 11
#endif
#ifndef BURIED_NEAR
#define BURIED_NEAR 9
#endif
/* rock over it, and the land well above it on all four sides (world_in_dark, but quick) */
static int buried(const World *w, int x, int y, int z)
{
    const int up = y + 5;
    return w->cols[COL_IDX(x, z)] > up && w->cols[COL_IDX(x - 5, z)] > up && w->cols[COL_IDX(x + 5, z)] > up &&
           w->cols[COL_IDX(x, z - 5)] > up && w->cols[COL_IDX(x, z + 5)] > up && world_underground(w, x, y, z);
}
static void shapes_find(const World *w, const BoxScene *s, int view)
{
    const int cx = chunk_of(FLOOR(s->ex)), cz = chunk_of(FLOOR(s->ez)), n = view / CHUNK + 1;
    const View *v = &s->v;
    const fix tw = SCREEN_W / 2 * PIX_K, th = SCREEN_H / 2 * PIX_K, ball = FIX_FRAC(9, 10);
    const fix rw = fmul(ball, FIX_ONE + tw), rh = fmul(ball, FIX_ONE + th);
    const fix plants = FIX(view) * PLANT_VIEW / 16;      /* small plants: not quite so far (a few dots high there) */
    /* the four sides of the view, and what lies behind: a chunk wholly past one of them is left out at once */
    fix side[5][3], room[5];
    for (int c = 0; c < 3; c++) {
        const fix a = fmul(tw, v->f[c]), b = fmul(th, v->f[c]);
        side[0][c] = v->r[c] - a, side[1][c] = -v->r[c] - a, side[2][c] = v->u[c] - b, side[3][c] = -v->u[c] - b;
        side[4][c] = -v->f[c];
    }
    for (int p = 0; p < 5; p++) {
        /* (from its corner to the block's middle that lies farthest inside; a 64th of a block for rounding) */
        room[p] = (p < 2 ? rw : p < 4 ? rh : ball) + FIX_ONE / 64;
        for (int c = 0; c < 3; c++)
            room[p] -= side[p][c] < 0 ? side[p][c] * (c == 1 ? WORLD_H : CHUNK) : 0;
    }
    shapes_n = 0;
    for (int i = cx - n; i <= cx + n; i++)
        for (int k = cz - n; k <= cz + n; k++) {
            const ShapeSlot *q = &w->shapes[i & (SLOTS - 1)][k & (SLOTS - 1)];
            if (!q->n || w->slot_cx[i & (SLOTS - 1)][k & (SLOTS - 1)] != i || w->slot_cz[i & (SLOTS - 1)][k & (SLOTS - 1)] != k)
                continue;
            const fix ox = FIX(i * CHUNK) - s->ex, oz = FIX(k * CHUNK) - s->ez;
            int out = 0;
            for (int p = 0; p < 5 && !out; p++)
                out = fmul(ox, side[p][0]) - fmul(s->ey, side[p][1]) + fmul(oz, side[p][2]) > room[p];
            if (out)
                continue;
            for (int m = 0; m < q->n; m++) {
                const int x = i * CHUNK + (q->at[m] >> 10), z = k * CHUNK + (q->at[m] >> 6 & 15), y = q->at[m] & 63;
                const fix dx = FIX(x) + FIX_ONE / 2 - s->ex, dy = FIX(y) + FIX_ONE / 2 - s->ey, dz = FIX(z) + FIX_ONE / 2 - s->ez;
                const fix a = fmul(dx, v->f[0]) + fmul(dy, v->f[1]) + fmul(dz, v->f[2]);
                if (a < -ball || a > FIX(view) || (a > plants && leafy(q->id[m])))
                    continue;
                fix h = fmul(dx, v->r[0]) + fmul(dz, v->r[2]);
                h = h < 0 ? -h : h;
                if (h - fmul(tw, a) > rw)
                    continue;
                fix u = fmul(dx, v->u[0]) + fmul(dy, v->u[1]) + fmul(dz, v->u[2]);
                u = u < 0 ? -u : u;
                if (u - fmul(th, a) > rh)
                    continue;
                /* from outside, what grows in the caves under you: out of sight, but for what is near */
                if (!s->cave && a > FIX(BURIED_NEAR) && buried(w, x, y, z))
                    continue;
                if (shapes_n == SHAPES_SEEN) {
                    if (view > 6)
                        shapes_find(w, s, view * 2 / 3);       /* too many: the nearer ones */
                    return;
                }
                ShapeAt *o = &shapes[shapes_n++];
                o->x = x, o->y = y, o->z = z, o->id = q->id[m];
                o->far = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz);
                if (shape_rail(o->id))             /* before a cart that stands partly on it */
                    o->far += rail_way(o->id).up < 0 ? FIX_ONE * 7 / 4 : FIX_ONE;
            }
        }
}

static void shapes_sort(void)
{
    for (int gap = shapes_n > 40 ? 40 : shapes_n / 2; gap > 0; gap = gap == 40 ? 13 : gap > 4 ? 4 : gap > 1 ? 1 : 0)
        for (int i = gap; i < shapes_n; i++) {
            const ShapeAt q = shapes[i];
            int j = i;
            for (; j >= gap && shapes[j - gap].far < q.far; j -= gap)
                shapes[j] = shapes[j - gap];
            shapes[j] = q;
        }
}

/* The scene for something standing in cell (x, y, z): out of the sun's light, a darker one */
static const BoxScene *scene_at(const BoxScene *s, int x, int y, int z)
{
    static BoxScene in;
    if ((unsigned)y >= WORLD_H)
        return s;
    const uint32_t i = WIDX(x, y, z);
    const int dark = sun_map && !s->cave && light_shaded(sun_map->shade, i);
    const int lamp = lamps_on && abs(x - FLOOR(s->ex)) < VIEW_MOVE && abs(z - FLOOR(s->ez)) < VIEW_MOVE &&
                     lamp_map->any[LAMP_SLOT(LAMP_AT(i))] ? (lamp_gain[lamp_map->cell[LAMP_AT(i)]] + 1) & ~3 : 0;     /* (in steps: fewer pictures to make) */
    if (!dark && !lamp)
        return s;
    in = *s;
    for (int c = 0; c < 3; c++) {
        in.light[c] = dark ? s->light[c] * (int)sun_keep >> 5 : s->light[c];
        in.light[c] += (LAMP_LIGHT[c] - in.light[c]) * lamp / 32;
    }
    return &in;
}

/* All of it, far to near. clip (x0 y0 x1 y1, inclusive): where the shaped blocks may paint */
static void boxes_note(const World *w, const BoxScene *s)
{
    enum { MAXB = 432 };
    int order[MAXB], first[256];            /* (a group is a byte) */
    fix far[MAXB];
    const int all = box_n < MAXB ? box_n : MAXB;
    int n = 0;
    memset(first, -1, sizeof first);
    for (int i = 0; i < all; i++) {      /* far to near: nearer boxes drawn over */
        const RBox *b = &box_list[i];
        if (b->same && !b->group)
            continue;                    /* goes with the one before it */
        far[i] = (b->x - s->ex < 0 ? s->ex - b->x : b->x - s->ex) +
                 (b->y - s->ey < 0 ? s->ey - b->y : b->y - s->ey) +
                 (b->z - s->ez < 0 ? s->ez - b->z : b->z - s->ez);
        if (b->same)
            continue;                    /* (an animal in a cart: in its turn there) */
        if (b->group) {
            if (first[b->group] >= 0)
                continue;                /* goes with its animal's body */
            first[b->group] = i;
        }
        int j = n++;
        for (; j > 0 && far[order[j - 1]] < far[i]; j--)
            order[j] = order[j - 1];
        order[j] = i;
    }
    int next = 0;                        /* the shaped blocks in their turn */
    for (int i = 0; i <= n; i++) {
        for (; next < shapes_n && (i == n || shapes[next].far >= far[order[i]]); next++)
            quad_new(s)->shape = (int16_t)next;
        if (quad_fb && quad_n >= 8)
            quads_paint(quad_fb, w, s);     /* (few at a time, while the data cache still has them) */
        if (i == n)
            break;
        const RBox *b = &box_list[order[i]];
        const BoxScene *const at = scene_at(s, FLOOR(b->x), FLOOR(b->y), FLOOR(b->z));
        if (b->group) {
            draw_group(w, at, order[i], all, far);
            continue;
        }
        draw_box(w, at, b, 1);
        for (int k = order[i] + 1; k < all && box_list[k].same; k++)
            if (!box_list[k].group)
                draw_box(w, at, &box_list[k], 1);
            else if (box_list[k].group != box_list[k - 1].group)
                draw_group(w, at, k, all, far);
    }
}

static const int *shape_clip;     /* where the shaped blocks may paint (quads_paint) */

/* A shadow: the ground darker in an ellipse, from its far edge (corner 0) to its near one (2), as
 * wide as from corner 3 to corner 1; a paler rim round it. */
static __attribute__((noinline)) void fill_shadow(uint16_t *fb, const Quad *q)
{
    const int y0 = q->y[0], y1 = q->y[2], high = y1 - y0 + 1, half = (q->x[1] - q->x[3] + 1) / 2;
    const int mid = (q->x[1] + q->x[3]) / 2;
    if (high <= 0 || half <= 0)
        return;
    for (int y = clampi(y0, 0, SCREEN_H); y <= y1 && y < SCREEN_H; y++) {
        const int t = (2 * (y - y0) + 1) * 256 / high - 256;                  /* -256 .. 256 down it */
        const int out = (int)isqrt64((uint64_t)(65536 - t * t)) * half >> 8;
        const int in2 = 65536 * 9 / 16 - t * t, in = in2 > 0 ? (int)isqrt64((uint64_t)in2) * half >> 8 : 0;
        uint16_t *const row = fb + y * SCREEN_W;
        for (int x = clampi(mid - out, 0, SCREEN_W); x < mid + out && x < SCREEN_W; x++)
            row[x] = ao_dark(row[x], x >= mid - in && x < mid + in ? q->shadow : q->shadow - 1);
    }
}

/* What is noted down, onto the picture, in its order. s: the scene (for its fog). */
static void quads_paint(uint16_t *fb, const World *w, const BoxScene *s)
{
    BoxScene own = *s;
    for (int i = 0; i < quad_n; i++) {
        const Quad *const q = &quads[i];
        if (q->hid)
            continue;
        if (q->shape >= 0) {
            const ShapeAt *const o = &shapes[q->shape];
            if (o->id)
                draw_shape(fb, w, scene_at(s, o->x, o->y, o->z), o, shape_clip);
            else if (o->y) {
                const RFall *const p = &fall_list[o->x];
                draw_fall(fb, w, scene_at(s, FLOOR(p->x + FIX_ONE / 2), FLOOR(p->y + FIX_ONE / 2), FLOOR(p->z + FIX_ONE / 2)), p, shape_clip);
            } else {
                const RSprite *const p = &sprite_list[o->x];
                draw_sprite(fb, w, scene_at(s, FLOOR(p->x), FLOOR(p->y), FLOOR(p->z)), p);
            }
            continue;
        }
        const int x[4] = {q->x[0], q->x[1], q->x[2], q->x[3]}, y[4] = {q->y[0], q->y[1], q->y[2], q->y[3]};
        if (q->shadow) {
            fill_shadow(fb, q);
        } else if (q->pf) {
            uint16_t pal[PIC_COLOURS];
            for (int c = 0; c < 3; c++)
                own.light[c] = q->light[c];
            pic_colours(&own, q, pal);
            fill_pic(fb, x, y, q->u, q->v, q->pf, pal);
        } else if (q->skin)
            fill_skin(fb, x, y, q->u, q->v, q->skin, q->pal);
        else
            fill_quad(fb, x, y, q->pal[0]);
    }
    quad_n = 0;
}

/* Which sides nothing shows of, and which squares of land: of all that is noted down, the nearest first. */
static uint32_t cover[SCREEN_H][SCREEN_W / 32];         /* a bit a dot, the leftmost on top */
#define COVER_LEAST (SCREEN_W * SCREEN_H / 3)   /* dots, about, of all sides together: with less, looking costs more than it saves
                                                 * (three carts on rails: 1 ms) */

/* the dots of a side: any without one before it? They have now (keep: a side with holes, they haven't) */
static __attribute__((noinline)) int side_cover(const Quad *q, int keep)
{
    int y0 = q->y[0], y1 = q->y[0];
    for (int i = 1; i < 4; i++)
        y0 = q->y[i] < y0 ? q->y[i] : y0, y1 = q->y[i] > y1 ? q->y[i] : y1;
    if (y1 < 0 || y0 >= SCREEN_H)
        return 0;
    y0 = y0 < 0 ? 0 : y0, y1 = y1 >= SCREEN_H ? SCREEN_H - 1 : y1;
    int16_t span[SCREEN_H][2];                          /* (the same rows from end to end as fill_quad's and fill_map's) */
    for (int r = y0; r <= y1; r++)
        span[r][0] = SCREEN_W * 9, span[r][1] = -SCREEN_W * 9;
    for (int i = 0; i < 4; i++) {
        int a = i, b = (i + 1) & 3;
        if (q->y[a] > q->y[b])
            a = b, b = i;
        const int r0 = q->y[a] < y0 ? y0 : q->y[a], r1 = q->y[b] > y1 ? y1 : q->y[b], tall = q->y[b] - q->y[a];
        if (r0 > r1)
            continue;
        const int32_t dx = tall ? (q->x[b] - q->x[a]) * 65536 / tall : 0;
        for (int end = 0; end < (tall ? 1 : 2); end++) {
            int32_t xf = q->x[end ? b : a] * 65536 + dx * (r0 - q->y[a]);
            for (int16_t *o = span[r0]; o <= span[r1]; o += 2, xf += dx) {
                const int xx = xf >> 16;
                if (xx < o[0])
                    o[0] = (int16_t)xx;
                if (xx > o[1])
                    o[1] = (int16_t)xx;
            }
        }
    }
    uint32_t any = 0;
    for (int r = y0; r <= y1; r++) {
        int from = span[r][0], to = span[r][1];
        if (to < from || to < 0 || from >= SCREEN_W)
            continue;
        from = from < 0 ? 0 : from, to = to >= SCREEN_W ? SCREEN_W - 1 : to;
        uint32_t *bit = &cover[r][from >> 5], *const e = &cover[r][to >> 5];
        uint32_t m = 0xFFFFFFFFu >> (from & 31);
        const uint32_t last = 0xFFFFFFFFu << (31 - (to & 31));
        for (; bit < e; bit++, m = 0xFFFFFFFFu) {
            any |= m & ~*bit;
            if (!keep)
                *bit |= m;
        }
        any |= m & last & ~*bit;
        if (!keep)
            *bit |= m & last;
        else if (any)
            return 1;
    }
    return any != 0;
}

/* The part of the screen a shaped block (its cell and a little more) or a loose block may paint; 0: none */
static int shape_place(const BoxScene *s, const ShapeAt *o, int r[4])
{
    const RFall *const f = o->id ? 0 : &fall_list[o->x];
    const fix more = FIX_ONE / 4, at[3] = {(f ? f->x : FIX(o->x)) - s->ex, (f ? f->y : FIX(o->y)) - s->ey, (f ? f->z : FIX(o->z)) - s->ez};
    const fix lo[3] = {at[0] - more, at[1] - more, at[2] - more}, hi[3] = {at[0] + FIX_ONE + more, at[1] + FIX_ONE + more, at[2] + FIX_ONE + more};
    if (!shape_rect(s, lo, hi, r) || r[2] < -1 || r[3] < -1 || r[0] > SCREEN_W || r[1] > SCREEN_H)
        return 0;
    for (int c = 0; c < 4; c++)
        r[c] = clampi(r[c] + (c < 2 ? -2 : 2), 0, (c & 1 ? SCREEN_H : SCREEN_W) - 1);
    return 1;
}

/* a shaped block: is all of it behind what is nearer? */
static __attribute__((noinline)) int shape_covered(const BoxScene *s, const ShapeAt *o)
{
    int r[4], x, y;
    if (!corner_px(s, FIX(o->x) + FIX_ONE / 2, FIX(o->y) + FIX_ONE / 2, FIX(o->z) + FIX_ONE / 2, &x, &y) || (unsigned)x >= SCREEN_W ||
        (unsigned)y >= SCREEN_H || !(cover[y][x >> 5] << (x & 31) >> 31) || !shape_place(s, o, r))
        return 0;                                       /* (most of them: seen at once) */
    for (int k = r[1]; k <= r[3]; k++)
        for (int i = r[0] >> 5; i <= r[2] >> 5; i++) {
            uint32_t m = 0xFFFFFFFFu;
            if (i == r[0] >> 5)
                m >>= r[0] & 31;
            if (i == r[2] >> 5)
                m &= 0xFFFFFFFFu << (31 - (r[2] & 31));
            if (m & ~cover[k][i])
                return 0;
        }
    return 1;
}

/* One that shows looks up how far the land behind it is (sees): that land is needed. */
static __attribute__((noinline)) void land_keep(const BoxScene *s, const ShapeAt *o)
{
    int r[4];
    if (!shape_place(s, o, r))
        return;
    for (int k = r[1] >> 3; k <= r[3] >> 3; k++)
        for (int i = r[0] >> 3; i <= r[2] >> 3; i++)
            land_hid[k][i] = 0;
}

/* May the boxes hide enough of the land for boxes_cover? About how many dots their sides have, at most. */
static __attribute__((noinline)) int boxes_big(const Camera *cam, fix fx, fix fy, fix fz)
{
    int all = 0;
    for (int i = 0; i < box_n && all < COVER_LEAST; i++) {
        const RBox *const b = &box_list[i];
        const fix size = (b->hx + b->hy + b->hz) * 2 / 3, deep = fmul(b->x - cam->x, fx) + fmul(b->y - cam->y, fy) + fmul(b->z - cam->z, fz);
        if (deep < -size)
            continue;                                   /* behind the eye */
        const int wide = deep <= size ? SCREEN_W : (int)(228 * (int64_t)size / deep);
        all += wide * wide;
    }
    return all >= COVER_LEAST;
}

static void boxes_cover(const BoxScene *s)
{
    int32_t all = 0;
    for (int i = 0; i < quad_n; i++) {                  /* twice what they are big (as far as they are on the screen) */
        const Quad *const q = &quads[i];
        if (q->shape >= 0 || q->shadow || (q->pf && q->pf->holes))
            continue;
        int x[4], y[4];
        for (int c = 0; c < 4; c++)
            x[c] = clampi(q->x[c], 0, SCREEN_W), y[c] = clampi(q->y[c], 0, SCREEN_H);
        all += abs((x[2] - x[0]) * (y[3] - y[1]) - (x[3] - x[1]) * (y[2] - y[0]));
    }
    if (all < COVER_LEAST)                              /* (half of what they were taken for: many lie off the screen) */
        return;
    memset(cover, 0, sizeof cover);
    for (int i = quad_n - 1; i >= 0; i--)
        if (quads[i].shape >= 0)
            quads[i].hid = shapes[quads[i].shape].id && shape_covered(s, &shapes[quads[i].shape]);
        else
            quads[i].hid = !side_cover(&quads[i], quads[i].shadow || (quads[i].pf && quads[i].pf->holes));
    for (int g = 0; g < SCREEN_H / 8; g++)
        for (int i = 0; i < SCREEN_W / 32; i++) {
            uint32_t m = 0xFFFFFFFFu;
            for (int r = 0; r < 8 && m; r++)
                m &= cover[g * 8 + r][i];
            for (int k = 0; k < 4; k++)
                land_hid[g][i * 4 + k] = (m >> (24 - k * 8) & 255) == 255;
        }
    for (int i = 0; i < quad_n; i++)
        if (quads[i].shape >= 0 && !quads[i].hid && (shapes[quads[i].shape].id || shapes[quads[i].shape].y))
            land_keep(s, &shapes[quads[i].shape]);
    land_leave();
}

/* --- the far land (far.h) -------------------------------------------------------------- */

#ifndef NO_FAR
static const FarMap *far_map;
int render_far_part;
void render_set_far(const struct FarMap *m) { far_map = m; }

/* far_lit[band][block][face]: a block's average colour seen from far off, lit and fogged;
 * faces 0 top, 1 a side along x, 2 a side along z; its bands go from VIEW_MOVE to FAR_KEPT.
 * far_wide: the same from there to the far land's edge. Never 0, which far_draw keeps for a
 * pixel not painted. */
#define far_lit (hot->far_lit)
#define FAR_WIDE 24
static uint16_t far_wide[FAR_WIDE][B_FAR][4];
static int far_lit_level = -1, far_wide_level = -1;
/* far_lit's first bands (all of level 0) out of the sun's light, less and less so further off */
#define FAR_SHADED ((FAR_KEPT / 2 - VIEW_MOVE) * FAR_BANDS / (FAR_KEPT - VIEW_MOVE))
static uint16_t far_dark[FAR_BANDS][B_FAR][4];
static int far_dark_key = -1;


__attribute__((noinline)) static void far_colours(const DayColours *d, uint16_t (*lit)[B_FAR][4], int bands,
                                                  int from, int to)
{
    static const int shade[3] = {256, 208, 172};
    for (int b = 0; b < B_FAR; b++)
        for (int f = 0; f < 3; f++) {
            const int t = BLOCK_TEX[b][f == 0 ? 0 : 1];
            for (int band = 0; band < bands; band++) {
                const int dist = from + (to - from) * (2 * band + 1) / (2 * bands);
                const int fog = open_fog(dist * 16);
                /* a step's side runs into its top as it gets too small to see: dirt under
                 * grass or snow would else be stripes that shimmer (none of the top's
                 * colour at 50 blocks, two thirds from 130 on) */
                const int mix = clampi((dist - 50) * 2, 0, 170);
                int c[3];
                for (int k = 0; k < 3; k++) {
                    const int side = src[t][LOD_FLAT][0][k], top = src[BLOCK_TEX[b][0]][LOD_FLAT][0][k];
                    c[k] = clampi((side + (top - side) * mix / 256) * shade[f] / 256 * FACE_TINT[f ? f + 1 : 0][k] / 256, 0, 255);
                    if (!tex_glows(t))
                        c[k] = c[k] * (t == TEX_GLASS ? d->window : d->light)[k] / 256;
                    c[k] += (d->fog[k] - c[k]) * fog / 256;
                }
                const uint16_t v = RGB(c[0], c[1], c[2]);
                lit[band][b][f] = v ? v : 1;
            }
        }
}

/* What a cliff shows more than FAR_SKIN blocks under its top, by its top block. */
#define FAR_SKIN 3
static uint8_t far_under(uint32_t b)
{
    switch (b) {
    case B_GRASS: case B_DRY_GRASS: case B_SNOW: case B_SCREE: case B_GRAVEL: return B_STONE;
    case B_SAND: return B_SANDSTONE;
    case B_RED_SAND: return B_OCHRE_ROCK;
    case B_MUD: return B_PEAT;
    default: return (uint8_t)b;
    }
}

/* The far land (far.h). Each ray column walks out over the maps' cells, front to back,
 * from where the rays stopped to the far land's edge, along the column's level direction
 * (exact at the horizon; a little off in x for land far above or below it when looking up
 * or down), and paints upwards what each cell shows over the ones before it.
 *
 * No projecting: a surface h over the eye at s along the walk covers a render row when
 * h > s * slope[row], the row's own rise a step. So a cell that shows nothing new (most of
 * them) costs one product, and one that shows costs one more a row.
 *
 * Trees stand on trunks with the land behind showing under their crowns, so a crown is
 * painted above the land's edge (ybuf) and later cells fill only what is still 0.
 *
 * Only sky pixels are painted in the end (far_mask), so the near view stays in front. */
/* The far land's colours up the last eight columns walked, from the lowest sky (memory
 * order, as the walks go up a column), 0 where the sky still shows; each one's highest row
 * painted and lowest looked at. Eight at a time go on the screen, just walked and still in
 * the cache (all of them kept and copied row by row after the last: a cache miss a pixel,
 * up to 10 ms a frame on the calculator). */
#define far_cols (hot->far_cols)
static int16_t far_tops[8], far_lows[8];
static int far_deep;                     /* from this row down nothing of the sky is drawn: no clouds, no glow */

/* paint column rows upwards from y while a surface at rise h, seen at s, covers them */
#define FAR_PAINT(y, h, s, c)                                                      \
    while ((h) > fmul((s), slope[(y) - 1])) {                                      \
        --(y);                                                                     \
        if (!fcol[y])                                                              \
            fcol[y] = (c);                                                         \
    }

/* Put the walked columns x0 to x0 + 7 on the screen: each pixel only where the near view left
 * the sky. */
static __attribute__((noinline)) void far_strip(uint16_t *fb, int x0, int rh, int scale)
{
    const uint8_t *const mk = far_mask + (x0 >> 3) * rh;
    int r0 = 0x7FFF, r1 = -1;
    if (render_far_part == 2)
        return;
    for (int i = 0; i < 8; i++) {
        if (far_tops[i] == 0x7FFF)
            continue;                    /* nothing painted */
        r0 = far_tops[i] < r0 ? far_tops[i] : r0, r1 = far_lows[i] > r1 ? far_lows[i] : r1;
    }
    for (int row = r0; row <= r1; row++) {
        unsigned m = mk[row >> (scale - 1)];
        if (!m)
            continue;
        uint16_t *p = fb + row * SCREEN_W + x0 * scale;
        if (row >= far_deep && scale == 2) {
            for (int i = 0; m; i++, m >>= 1) {
                if (!(m & 1) || row < far_tops[i] || row > far_lows[i])
                    continue;
                const uint32_t c = far_cols[i][row];
                if (c)
                    ((uint32_t *)(void *)p)[i] = c | c << 16;
            }
            continue;
        }
        const uint16_t sky = row_sky[row];
        for (int i = 0; m; i++, m >>= 1) {
            /* (a column holds colours only from its top to its low: r0 to r1 is all eight's) */
            if (!(m & 1) || row < far_tops[i] || row > far_lows[i])
                continue;
            uint32_t c = far_cols[i][row];
            if (!c)
                continue;
            if (c == sky)                /* (or the clouds and the sun's glow would go over it: LAND) */
                c ^= 0x20;
            if (scale == 1)
                p[i] = (uint16_t)c;
            else                         /* two pixels as a word: fb is word-aligned */
                ((uint32_t *)(void *)p)[i] = c | c << 16;
        }
    }
}

/* a level 0 cell's column in the window (COL_IDX), from the walk's word */
#define FAR_COL(at) (((at) & 0xFF) << 8 | ((at) >> 16 & 0xFF))
/* What a walk out over the maps needs that is the same for every column: the maps, how far each
 * is made and drawn from here, the eye, the rows' slopes (slope[row]: what a surface at 1 must
 * rise over the eye to show in the row's middle; past top_sky, never), and how each row's
 * water mirrors the sky. */
typedef struct {
    const FarMap *m;
    int reach[FAR_LEVELS];
    fix x, z, eye, hmax;
    const fix *slope;
    int top_sky;
    const uint8_t *sheen;
    const uint16_t *refl;
    const uint8_t *shade;                /* light.h's, or 0 */
} FarWalk;

/* Walk levels l0 to l1 along (dx, dz), ilen one over its length, from s on, painting fcol
 * upwards from *low (rows from there down are all drawn, or near land) and *top, the highest
 * row painted. Returns whether land further on could show. ask: tiles hidden whole are crossed
 * without a look (from high up hardly any are, and the asking cost 0.4 ms). */
static inline __attribute__((always_inline)) int
far_walk(const int ask, const FarWalk *q0, uint16_t *fcol, fix dx, fix dz, fix ilen, fix s, int l0, int l1, int vs, int *low, int *top)
{
    const fix *const slope = q0->slope;
    const fix eye = q0->eye, hmax = q0->hmax;
    const int top_sky = q0->top_sky;
    const uint32_t stx = dx > 0 ? 1u : 0xFFFFFFFFu, stz = dz > 0 ? 0x10000u : 0xFFFF0000u;
    const uint32_t idx = inverse(dx), idz = inverse(dz);
    const fix cap = FIX(FAR_BLOCKS * 4);
    const uint16_t (*lit)[4] = 0, (*lit_end)[4] = 0;
    fix band_s = 0, band_next = 0;
    int ybuf = *low, high = *top;
    int face = 0;                        /* the side last crossed; none yet, so no shade */
    int more = 1;
    for (int l = l0; l <= l1 && ybuf > top_sky; l++) {
    /* the fog's bands along the walk */
    if (l == 0 || l == 2 || l == l0) {
        const int wide = l >= 2;
        lit = wide ? far_wide[0] : far_lit[0], lit_end = wide ? far_wide[FAR_WIDE - 1] : far_lit[FAR_BANDS - 1];
        band_s = fmul(wide ? FIX(FAR_BLOCKS - FAR_KEPT) / FAR_WIDE : FIX(FAR_KEPT - VIEW_MOVE) / FAR_BANDS, ilen);
        band_next = fmul(wide ? FIX(FAR_KEPT) : FIX(VIEW_MOVE), ilen) + band_s;
    }
        const fix s_lim = fmul(FIX(q0->reach[l]), ilen);
        if (s >= s_lim)
            continue;
        const FarLevel *const v = &q0->m->lv[l];
        const uint32_t *const map = v->cell;
        const int cs = l;
        /* the cells: where it starts, and when it crosses the next x and z cell edges */
        const fix px = q0->x + fmul(dx, s), pz = q0->z + fmul(dz, s);
        const int cx = px >> (FIX_SHIFT + cs), cz = pz >> (FIX_SHIFT + cs);
        const fix tcx = idx >= (uint32_t)cap >> cs ? cap : (fix)(idx << cs);
        const fix tcz = idz >= (uint32_t)cap >> cs ? cap : (fix)(idz << cs);
        const fix ex = dx > 0 ? (FIX((cx + 1) * (1 << cs)) - px) : (px - FIX(cx * (1 << cs)));
        const fix ez = dz > 0 ? (FIX((cz + 1) * (1 << cs)) - pz) : (pz - FIX(cz * (1 << cs)));
        fix snx = tcx >= cap ? cap : s + fmul(ex, (fix)idx);
        fix snz = tcz >= cap ? cap : s + fmul(ez, (fix)idz);
        /* the cell in one word, x below z, x with room under it to step down */
        uint32_t at = (uint32_t)(cz & (FAR_N - 1)) << 16 | (0x4000u + (uint32_t)(cx & (FAR_N - 1)));
        fix q = slope[ybuf - 1];     /* what a surface must rise over a step to show */
        fix s_stop = s_lim;          /* ... and past where not even the highest land does */
        if (q > 0 && hmax > 0) {
            /* (64 bits: a row right at the horizon gives more than a fix holds) */
            const int64_t e = (int64_t)hmax * (int32_t)(inverse(q) >> 1) >> FIX_SHIFT;
            s_stop = e < s_lim / 2 ? 2 * (fix)e + FIX_FRAC(1, 16) : s_lim;
        }
        while (s < s_stop) {
            /* most cells show nothing over the nearer ones: step over them quickly.
             * Going down (q < 0) a surface shows highest at its far edge. */
            uint32_t cell;
            fix s_next, h;
            if (!ask || q < 0) {         /* (looking down little is hidden: no use asking the tiles) */
                for (;;) {
                    s_next = snx < snz ? snx : snz;
                    cell = map[FAR_AT(at)];
                    h = (fix)(cell >> 25 << 16) - eye;
                    if (h > fmul(ask || q < 0 ? s_next : s, q))
                        break;
                    if (snx < snz)
                        snx += tcx, at += stx, face = 1;
                    else
                        snz += tcz, at += stz, face = 2;
                    s = s_next;
                    if (s >= s_stop)
                        goto level_done;
                }
            } else {
                /* a tile's highest surface tells whether all of it is hidden: then it is crossed without a look */
                const uint8_t *const highest = v->top;
                const uint32_t tile = l ? 0x00F800F8u : 0x00F000F0u;
                const int tl = FAR_TLOG[l];
                uint32_t seen = 0xFFFFFFFFu; /* the tile last asked (since something was painted: it may be hidden now) */
                for (;;) {
                s_next = snx < snz ? snx : snz;
                cell = map[FAR_AT(at)];
                h = (fix)(cell >> 25 << 16) - eye;               /* its highest */
                if (h > fmul(s, q))
                    break;
                if ((at ^ seen) & tile) {
                    seen = at;
                    const int t = highest[(at >> tl & (FAR_N - 1) >> tl) | (at >> (16 + tl) & (FAR_N - 1) >> tl) * FAR_TILES];
                    if (t && FIX(t) - eye <= fmul(s, q)) {
                        do {
                            if (snx < snz)
                                s = snx, snx += tcx, at += stx, face = 1;
                            else
                                s = snz, snz += tcz, at += stz, face = 2;
                        } while (s < s_stop && !((at ^ seen) & tile));
                        if (s >= s_stop)
                            goto level_done;
                        continue;
                    }
                }
                if (snx < snz)
                    snx += tcx, at += stx, face = 1;
                else
                    snz += tcz, at += stz, face = 2;
                s = s_next;
                if (s >= s_stop)
                    goto level_done;
                }
            }
            while (s >= band_next && lit != lit_end)
                band_next += band_s, lit += B_FAR;
            /* cells just like it that follow (water, plains, a hill's wide steps) are
             * drawn with it, as one: they show nothing but more of its top */
            int next_face;
            /* in the shade? its top, and the side towards us (the cell just crossed) */
            const uint8_t *const sh = l == 0 ? q0->shade : 0;
            const int up4 = (int)(cell >> 25) * 4 + 2;
            int top_dark = 0, side_dark = 0;
            if (sh) {
                top_dark = up4 < sh[FAR_COL(at)];
                side_dark = face && up4 - 4 < sh[FAR_COL(at - (face == 1 ? stx : stz))];
            }
            do {
                s_next = snx < snz ? snx : snz;
                if (snx < snz)
                    snx += tcx, at += stx, next_face = 1;
                else
                    snz += tcz, at += stz, next_face = 2;
            } while (s_next < s_stop && s_next < band_next && map[FAR_AT(at)] == cell &&
                     (!sh || (up4 < sh[FAR_COL(at)]) == top_dark));
            const uint16_t (*const tops)[4] = top_dark ? far_dark[0] + (lit - far_lit[0]) : lit;
            const uint16_t (*const sides)[4] = side_dark ? far_dark[0] + (lit - far_lit[0]) : lit;
            const uint32_t b = FAR_BLOCK(cell);
            int y = ybuf;
            if (!FAR_LO(cell) && high == ybuf && b != B_WATER) {
                /* most cells: no crown on it, none painted higher up: its side (what
                 * is deep under the top, then the top's own), then its top */
                if (h > fmul(s, q)) {
                    if (h - FIX(FAR_SKIN) > fmul(s, q)) {
                        const uint16_t c = sides[far_under(b)][face];
                        while (h - FIX(FAR_SKIN) > fmul(s, slope[y - 1]))
                            fcol[--y] = c;
                    }
                    const uint16_t c = sides[b][face];
                    while (h > fmul(s, slope[y - 1]))
                        fcol[--y] = c;
                }
                const uint16_t c = tops[b][0];
                while (h > fmul(s_next, slope[y - 1]))
                    fcol[--y] = c;
                high = y;
                goto painted;
            }
            const fix g = FIX(FAR_Y(cell) + 1) - eye;                /* the ground */
            /* the side towards us: what is deep under the top, then under it */
            if (g > fmul(s, q)) {
                if (g - FIX(FAR_SKIN) > fmul(s, q)) {
                    const uint16_t c = sides[far_under(b)][face];
                    FAR_PAINT(y, g - FIX(FAR_SKIN), s, c)
                }
                const uint16_t c = sides[b][face];
                FAR_PAINT(y, g, s, c)
            }
            if (FAR_LO(cell)) {
                /* a crown over it: its side, then its top; below it the trunk or a gap */
                const fix lo = g + FIX(FAR_LO(cell) - 1), up = FIX(FAR_TOP(cell)) - eye;
                const uint16_t *const leaf = sides[FAR_LEAF(cell)];
                int yc = y;
                if (FAR_TRUNK(cell)) {
                    const uint16_t c = sides[B_LOG][face];
                    FAR_PAINT(yc, lo, s, c)
                } else {
                    while (lo > fmul(s, slope[yc - 1]))
                        yc--;
                }
                const int y1 = yc;
                /* (every other height of tree a little darker, or a wood is all one colour) */
                const uint32_t clump = FAR_TOP(cell) & 1 ? 0x18E3u : 0;
                const uint32_t c0 = leaf[face], ct0 = tops[FAR_LEAF(cell)][0];
                const uint16_t c = (uint16_t)(c0 - (c0 >> 3 & clump)), ct = (uint16_t)(ct0 - (ct0 >> 3 & clump));
                FAR_PAINT(yc, up, s, c)
                FAR_PAINT(yc, up, s_next, ct)
                if (yc < y1 && yc < high)
                    high = yc;
            }
            if (g > fmul(s_next, slope[y - 1])) {
                if (b == B_WATER) {
                    while (g > fmul(s_next, slope[y - 1])) {
                        --y;
                        if (!fcol[y])
                            fcol[y] = q0->sheen[y >> vs] ? sheen_mix(tops[b][0], q0->refl[y >> vs], q0->sheen[y >> vs]) | 1
                                                      : tops[b][0];
                    }
                } else {
                    const uint16_t c = (sh && FAR_LO(cell) ? far_dark[0] + (lit - far_lit[0]) : tops)[b][0];
                    FAR_PAINT(y, g, s_next, c)
                }
            }
            if (y < high)
                high = y;
            while (y > high && fcol[y - 1])          /* up to a crown's rows, and past */
                y--;
painted:
            if (y != ybuf) {
                ybuf = y;
                if (y <= top_sky)
                    goto over;
                q = slope[y - 1];
                if (q > 0 && hmax > 0) {
                    /* (64 bits: a row right at the horizon gives more than a fix holds) */
                    const int64_t e = (int64_t)hmax * (int32_t)(inverse(q) >> 1) >> FIX_SHIFT;
                    s_stop = e < s_lim / 2 ? 2 * (fix)e + FIX_FRAC(1, 16) : s_lim;
                }
            }
            face = next_face;
            s = s_next;
        }
level_done:
        if (s < s_lim)
            goto over;             /* nothing further on could show */
    }
    goto done;
over:
    more = 0;
done:
    *low = ybuf, *top = high;
    return more;
}

/* The land past FAR_KEPT, kept. It hardly moves as you walk (a block sideways: a quarter of a
 * pixel on average), yet walking out to it costs as much as all the land before it. So it is
 * drawn into a ring all round you, KEPT_N directions by KEPT_ROWS slopes from the eye, and a
 * picture only looks up what its columns and rows see there. A direction is drawn when it is
 * first looked at; after that the ones in view are drawn afresh in turn, KEPT_TURN a frame,
 * whenever you have moved, the light has or more land is made. One sweep takes about half a
 * second, and directions side by side were always drawn a moment apart, so nothing jumps.
 * Sharpened pictures (a ray per pixel) walk all the way instead: they have the time, and
 * show a column for every pixel. */
#define KEPT_N 1024
#define KEPT_UP 70                       /* rows over the horizon: (WORLD_H - 0) / FAR_KEPT and a little */
#define KEPT_ROWS 192
#define KEPT_SLOPE 8                     /* a row: 1 / 256 of slope, a little less than a pixel */
#define KEPT_TURN 14
#define KEPT_MOST FIX(5)                 /* moved further than this: some more a frame */
#define KEPT_GONE FIX(24)                /* ... and than this: all of them, now */
int render_far_keep = 1;
unsigned render_far_behind;
static uint16_t kept[KEPT_N][KEPT_ROWS];
static struct Kept { fix x, z, y; unsigned made; int16_t level; uint8_t on, top; } kept_at[KEPT_N];
static fix kept_slope[KEPT_ROWS + 1];
static uint8_t kept_sheen[KEPT_ROWS];
static uint16_t kept_refl[KEPT_ROWS];
static int kept_level = -1, kept_next;
static const FarMap *kept_map;
static uint32_t kept_seed;

static __attribute__((noinline)) void kept_draw(const FarWalk *q, int i, int level)
{
    uint16_t *const fcol = kept[i];
    const int a = i * (4096 / KEPT_N) + 4096 / KEPT_N / 2;
    const fix dx = fsin(a), dz = fcos(a);
    int low = KEPT_ROWS, top = KEPT_ROWS;
    memset(fcol, 0, sizeof kept[i]);
    far_walk(1, q, fcol, dx ? dx : 1, dz ? dz : 1, FIX_ONE, FIX(FAR_KEPT), 2, 3, 0, &low, &top);
    kept_at[i] = (struct Kept){q->x, q->z, q->eye, q->m->made, (int16_t)level, 1, (uint8_t)top};
}

/* How far off direction i's drawing is: 0 not at all, else how far you moved since, and 1. */
static fix kept_off(const FarWalk *q, int i, int level)
{
    const struct Kept *const e = &kept_at[i];
    if (!e->on)
        return KEPT_GONE;
    const fix x = q->x - e->x, z = q->z - e->z, y = q->eye - e->y;
    const fix off = (x < 0 ? -x : x) + (z < 0 ? -z : z) + 2 * (y < 0 ? -y : y);
    return off || e->level != level || e->made != q->m->made ? (off < KEPT_GONE ? off : KEPT_GONE) + 1 : 0;
}

/* Bring directions from a to a + n - 1 up to date, as far as this frame's share goes. */
static __attribute__((noinline)) void kept_update(const FarMap *m, const Camera *cam, const DayColours *d, int a, int n)
{
    if (kept_map != m || kept_seed != m->seed) {
        for (int i = 0; i < KEPT_N; i++)
            kept_at[i].on = 0;
        kept_map = m, kept_seed = m->seed;
    }
    if (kept_level != day_level) {
        kept_level = day_level;
        for (int r = 0; r < KEPT_ROWS; r++) {
            const fix sl = ((KEPT_UP - r) * 2 - 1) * (1 << (KEPT_SLOPE - 1));
            kept_slope[r + 1] = sl;
            kept_sheen[r] = (uint8_t)(render_sheen ? sheen_of(sl) : 0);
            kept_refl[r] = sky_colour(-sl, d);
        }
        kept_slope[0] = FIX(100);        /* painting up a column stops here by itself */
    }
    FarWalk q = {m, {0}, cam->x, cam->z, cam->y, FIX(m->max_top) - cam->y, kept_slope + 1, 0, kept_sheen, kept_refl, 0};
    for (int l = 2; l < FAR_LEVELS; l++) {
        const int e = far_ready(m, l, cam->x, cam->z);
        q.reach[l] = e < FAR_REACH[l] ? e : FAR_REACH[l];
    }
    int turn = KEPT_TURN, most = 3 * KEPT_TURN;
    for (int i = 0; i < n; i++) {
        const int at = (a + i) & (KEPT_N - 1);
        const fix off = kept_off(&q, at, day_level);
        if (off >= KEPT_GONE || (off > KEPT_MOST && most > 0))
            kept_draw(&q, at, day_level), most--;
    }
    /* the rest in turn, going on from the last one drawn */
    int i = (kept_next - a) & (KEPT_N - 1);
    for (int k = 0; k < n && turn > 0; k++, i++) {
        if (i >= n)
            i = 0;
        const int at = (a + i) & (KEPT_N - 1);
        if (kept_off(&q, at, day_level))
            kept_draw(&q, at, day_level), turn--;
        kept_next = at + 1;
    }
    /* (counted: a picture standing still is drawn again until none is left) */
    if (turn <= 0)
        render_far_behind++;
}

/* Which direction screen column col looks in, by how far right it is at 1 ahead (x, up to 1). */
static int kept_dir(fix yaw, fix x)
{
    static const int C[6] = {65535, -21799, 12684, -7631, 3451, -779};      /* atan(x) / x */
    const fix x2 = fmul(x, x);
    fix a = C[5];
    for (int i = 4; i >= 0; i--)
        a = fmul(a, x2) + C[i];
    a = fmul(a, x);                             /* radians; below, in 64ths of a direction */
    return ((yaw * (KEPT_N / 64) + fmul(a, 10430 * (KEPT_N / 1024))) >> 6) & (KEPT_N - 1);
}

static int16_t kept_dirs[SCREEN_W];

static inline __attribute__((always_inline)) void far_draw_of(const int ask, uint16_t *fb, const FarMap *m, const Camera *cam, const DayColours *d, fix fx, fix fy,
                     fix fz, fix rx, fix rz, fix ux, fix uy, fix uz, fix k, int rw, int rh,
                     int scale, int view)
{
    if (uy < FIX_FRAC(1, 2))
        return;                          /* looking steeply up or down: no horizon in view */
    const fix vy0 = -fmul(fy, (fix)inverse(uy));      /* the horizon's vy */
    /* At half detail there is a walk for each of the rays' 2 x 2 dots across, but a colour
     * for every row of the screen (vs): walks cost far more than rows. (Averages in every
     * other screen column looked fuzzy.) */
    const int vs = scale == 2;
    const int fh = rh << vs;
    const fix fky = k >> vs;
    /* the lowest sky of each column, from the rays' notes; -1 none */
    int16_t *const far_pl = hot->far_pl;
    for (int i = 0; i < rw; i += 8) {
        const uint8_t *const mk = far_mask + (i >> 3) * rh;
        unsigned left = 0xFF;
        for (int row = rh - 1; row >= 0 && left; row--) {
            const unsigned now = mk[row] & left;
            if (!now)
                continue;
            left &= ~now;
            for (int j = 0; j < 8; j++)
                if (now >> j & 1)
                    far_pl[i + j] = (int16_t)row;
        }
        for (int j = 0; left; j++, left >>= 1)
            if (left & 1)
                far_pl[i + j] = -1;
    }
    if (render_far_part == 1)
        return;
    /* slope[row]: how much a ray in the middle of the row rises over a step of 1 along a
     * column's walk: (vy - vy0) / (uy - vy fy). Rows that look past straight up: never. */
    fix *const slope = hot->slope + 1;           /* (one before the first: see top_sky) */
    for (int row = 0; row < fh; row++) {
        const fix vy = (fh / 2 - row) * fky - fky / 2, flat = uy - fmul(vy, fy);
        const fix q = flat > FIX_FRAC(1, 16) ? (fix)inverse(flat) : FIX(16);
        slope[row] = flat > FIX_FRAC(1, 16) ? fmul(vy - vy0, q) : FIX(100);
    }
    far_deep = 0;
    while (far_deep < fh && fy + fmul(uy, (fh / 2 - far_deep) * fky) >= -FIX_FRAC(6, 100))
        far_deep++;
    const fix eye = cam->y, hmax = FIX(m->max_top) - eye;
    FarWalk q = {m, {0}, cam->x, cam->z, eye, hmax, slope, 0, row_sheen, row_refl, sun_map ? sun_map->shade : 0};
    /* how far each level is drawn: as far as it is made from here, up to its reach */
    for (int l = 0; l < FAR_LEVELS; l++) {
        const int e = far_ready(m, l, cam->x, cam->z);
        q.reach[l] = e < FAR_REACH[l] ? e : FAR_REACH[l];
    }
    /* the most distant land from the ring kept round you, once all before it is made; not from
     * so high up that it lies under the ring's lowest row */
    const int keep = render_far_keep && scale == 2 && q.reach[1] >= FAR_KEPT - 24 && q.reach[2] > FAR_KEPT &&
                     eye < FIX(100);
    if (far_lit_level != day_level)
        far_lit_level = day_level, far_colours(d, far_lit, FAR_BANDS, VIEW_MOVE, FAR_KEPT);
    else if (far_wide_level != day_level)
        far_wide_level = day_level, far_colours(d, far_wide, FAR_WIDE, FAR_KEPT, FAR_BLOCKS);
    if (sun_map && far_dark_key != day_level * 64 + (int)sun_keep) {
        far_dark_key = day_level * 64 + (int)sun_keep;
        const uint32_t was = sun_keep;
        for (int band = 0; band <= FAR_SHADED; band++) {
            sun_keep = 32 - (32 - was) * (uint32_t)(FAR_SHADED + 3 - band) / (FAR_SHADED + 3);
            for (int b = 0; b < B_FAR; b++)
                for (int i = 0; i < 3; i++) {
                    const uint16_t v = self_lit[b] ? far_lit[band][b][i] : (uint16_t)shade2(far_lit[band][b][i]);
                    far_dark[band][b][i] = v ? v : 1;
                }
        }
        sun_keep = was;
    }
    if (far_wide_level != day_level && (!keep || far_wide_level < 0))
        far_wide_level = day_level, far_colours(d, far_wide, FAR_WIDE, FAR_KEPT, FAR_BLOCKS);
    int16_t *const dir = kept_dirs;
    if (keep) {
        for (int col = 0; col < rw; col++)
            dir[col] = (int16_t)kept_dir(cam->yaw, fmul((2 * col + 1 - rw) * k / 2, uy));
        kept_update(m, cam, d, dir[0] - 2, ((dir[rw - 1] - dir[0]) & (KEPT_N - 1)) + 5);
    }
    fix *const ilens = hot->ilens;
    int top_sky = 0;                     /* no land reaches higher than this row */
    for (int col = 0; col < rw; col++) {
        if (!(col & 7) && col)
            far_strip(fb, col - 8, rh, scale);
        const fix hx = (2 * col + 1 - rw) * k / 2;
        const fix dx = fx + fmul(ux, vy0) + fmul(rx, hx), dz = fz + fmul(uz, vy0) + fmul(rz, hx);
        /* one over the direction's length: the same for the column as far right of the
         * middle as this one is left */
        if (col < rw / 2)
            ilens[col] = (fix)inverse((fix)isqrt64((uint64_t)((int64_t)dx * dx + (int64_t)dz * dz)));
        if (col == 0) {
            /* (the first column's walk has the shortest steps for a block, the middle's the
             * longest: near enough one over uy) */
            const fix at = hmax > 0 ? fmul(FIX(view), ilens[0])
                                    : fmul(FIX(FAR_BLOCKS), uy + FIX_FRAC(1, 64));
            while (top_sky < fh && hmax <= fmul(at, slope[top_sky]))
                top_sky++;
            slope[top_sky - 1] = FIX(100);       /* painting up a column stops here by itself */
            q.top_sky = top_sky;
        }
        const int low_sky = far_pl[col] < 0 ? -1 : (far_pl[col] << vs) + vs;
        far_tops[col & 7] = 0x7FFF, far_lows[col & 7] = -1;
        if (low_sky < top_sky)
            continue;
        const fix ilen = ilens[col < rw / 2 ? col : rw - 1 - col];
        const fix s_end = fmul(FIX(FAR_BLOCKS), ilen);
        fix s = fmul(FIX(view), ilen);
        /* the highest row any land could reach: below the eye at the far end, above it
         * right here */
        if (hmax <= fmul(hmax > 0 ? s : s_end, slope[low_sky]))
            continue;
        uint16_t *const fcol = far_cols[col & 7];
        memset(fcol + top_sky, 0, (size_t)(low_sky + 1 - top_sky) * sizeof *fcol);
        int ybuf = low_sky + 1;          /* rows from here down are all drawn (or near land) */
        int high = ybuf;                 /* the highest row painted */
        if (far_walk(ask, &q, fcol, dx, dz, ilen, s, 0, keep ? 1 : FAR_LEVELS - 1, vs, &ybuf, &high) && keep) {
            /* what lies past it, as it was drawn into the ring */
            const uint16_t *const c = kept[dir[col]];
            const int c_top = kept_at[dir[col]].top;
            while (ybuf > top_sky) {
                int r = KEPT_UP - 1 - (slope[ybuf - 1] >> KEPT_SLOPE);
                if (r < c_top)
                    break;
                r = r < KEPT_ROWS ? r : KEPT_ROWS - 1;
                --ybuf;
                if (!fcol[ybuf])
                    fcol[ybuf] = c[r];
            }
            high = ybuf < high ? ybuf : high;
        }
        if (high > low_sky)
            continue;                    /* nothing painted */
        far_tops[col & 7] = (int16_t)high, far_lows[col & 7] = (int16_t)low_sky;
    }
    far_strip(fb, rw - 8, rh, scale);
}

#define FAR_HIGH 40                      /* an eye above this looks down on nearly everything */
static __attribute__((noinline)) void far_draw_high(uint16_t *fb, const FarMap *m, const Camera *cam, const DayColours *d, fix fx, fix fy,
                     fix fz, fix rx, fix rz, fix ux, fix uy, fix uz, fix k, int rw, int rh,
                     int scale, int view)
{
    far_draw_of(0, fb, m, cam, d, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view);
}

static __attribute__((noinline)) void far_draw_low(uint16_t *fb, const FarMap *m, const Camera *cam, const DayColours *d, fix fx, fix fy,
                     fix fz, fix rx, fix rz, fix ux, fix uy, fix uz, fix k, int rw, int rh,
                     int scale, int view)
{
    far_draw_of(1, fb, m, cam, d, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view);
}

static void far_draw(uint16_t *fb, const FarMap *m, const Camera *cam, const DayColours *d, fix fx, fix fy,
                     fix fz, fix rx, fix rz, fix ux, fix uy, fix uz, fix k, int rw, int rh,
                     int scale, int view)
{
    (cam->y > FIX(FAR_HIGH) ? far_draw_high : far_draw_low)(fb, m, cam, d, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view);
}
#else
void render_set_far(const struct FarMap *m) { (void)m; }
#endif

int render_boxes_later, render_boxes_left;

static int boxes_noted;          /* (called with fb 0: only noted down, with what they hide, before the land is drawn; the next call paints them) */
static void boxes_now(uint16_t *fb, const World *w, const Camera *cam, int cave, int shut,
                      const DayColours *dc, fix fx, fix fy, fix fz, fix rx, fix rz, fix ux,
                      fix uy, fix uz, int over)
{
    BoxScene bs = {{{fx, fy, fz}, {rx, 0, rz}, {ux, uy, uz}}, cam->x, cam->y, cam->z,
                   {0}, {0}, cave ? cave_view() : shut ? WATER_BLOCKS : in_end ? VIEW_BLOCKS : VIEW_MOVE, cave, 0};
    for (int c = 0; c < 3; c++) {
        bs.light[c] = !cave ? dc->light[c] : cave_realm == REALM_SURFACE ? 256
                    : (cave_realm == REALM_HOLLOW ? HOLLOW_LIGHT : EMBER_LIGHT)[c];
        bs.fog[c] = cave ? CAVE_FOG[cave_realm][c] : dc->fog[c];
    }
#ifdef SPLIT
    bs.far_known = far_known && !memcmp(&far_from, cam, sizeof far_from);
#endif
    int clip[4] = {0, 0, SCREEN_W - 1, SCREEN_H - 1};
    render_shapes_drawn = 0;
    shape_clip = clip;
    if (boxes_noted) {
        boxes_noted = 0;
        if (crack.stage > 0)
            draw_crack(fb, w, &bs);
        quads_paint(fb, w, &bs);
        return;
    }
    shapes_find(w, &bs, bs.view);
    if (shapes_n && over) {
        /* over a picture that has the shaped blocks already: only those round the boxes again,
         * for the ones in front of them */
        clip[0] = SCREEN_W, clip[1] = SCREEN_H, clip[2] = clip[3] = -1;
        for (int i = 0; i < box_n + sprite_n + fall_n; i++) {
            const RFall *const q = i < box_n + sprite_n ? 0 : &fall_list[i - box_n - sprite_n];
            const RSprite whole = q ? (RSprite){q->x + FIX_ONE / 2, q->y + FIX_ONE / 2, q->z + FIX_ONE / 2, FIX_ONE / 2, 0, 0} : (RSprite){0};
            const RBox *b = &box_list[i];
            const RSprite *p = q ? &whole : i < box_n ? 0 : &sprite_list[i - box_n];
            const fix out = p ? p->size : b->hx + b->hy + b->hz;
            const fix mid[3] = {(p ? p->x : b->x) - bs.ex, (p ? p->y : b->y) - bs.ey, (p ? p->z : b->z) - bs.ez};
            const fix lo[3] = {mid[0] - out, mid[1] - out, mid[2] - out}, hi[3] = {mid[0] + out, mid[1] + out, mid[2] + out};
            int r[4];
            if (!shape_rect(&bs, lo, hi, r) || r[2] < 0 || r[3] < 0 || r[0] >= SCREEN_W || r[1] >= SCREEN_H)
                continue;
            clip[0] = r[0] < clip[0] ? r[0] : clip[0], clip[1] = r[1] < clip[1] ? r[1] : clip[1];
            clip[2] = r[2] > clip[2] ? r[2] : clip[2], clip[3] = r[3] > clip[3] ? r[3] : clip[3];
        }
        clip[0] = clip[0] < 0 ? 0 : clip[0], clip[1] = clip[1] < 0 ? 0 : clip[1];
        clip[2] = clip[2] >= SCREEN_W ? SCREEN_W - 1 : clip[2], clip[3] = clip[3] >= SCREEN_H ? SCREEN_H - 1 : clip[3];
        if (clip[0] > clip[2] || clip[1] > clip[3])
            shapes_n = 0;
    }
    sprites_find(&bs);
    if (shapes_n)
        shapes_sort();
    quad_fb = fb, quad_world = w, quad_over = 0;
    if (fb && crack.stage > 0)
        draw_crack(fb, w, &bs);
    boxes_note(w, &bs);
    if (fb) {
        quads_paint(fb, w, &bs);
    } else if (quad_over) {
        quad_n = 0;                      /* too many: as they are drawn, then */
    } else {
        boxes_noted = 1;
        boxes_cover(&bs);
    }
}

/* Is any shaped block near enough to be drawn? */
static int shapes_near(const World *w, const Camera *cam)
{
    const int cx = chunk_of(FLOOR(cam->x)), cz = chunk_of(FLOOR(cam->z)), n = (in_end ? VIEW_BLOCKS : VIEW_MOVE) / CHUNK + 1;
    for (int i = cx - n; i <= cx + n; i++)
        for (int k = cz - n; k <= cz + n; k++)
            if (w->shapes[i & (SLOTS - 1)][k & (SLOTS - 1)].n)
                return 1;
    return 0;
}

void render_boxes_over(uint16_t *fb, const World *w, const Camera *cam)
{
    render_boxes_drawn = 0;
    const int x = FLOOR(cam->x), y = FLOOR(cam->y), z = FLOOR(cam->z);
    if ((box_n > 0 || crack.stage || sprite_n || fall_n) && world_loaded(w, x, z) && y >= 0) {
        const int water = y < WORLD_H && w->blocks[WIDX(x, 0, z) + y] == B_WATER;
        const int cave = world_in_dark(w, x, y, z);
        DayColours dc;
        day_colours(day_level, &dc);
        fix sy = fsin(cam->yaw), cy = fcos(cam->yaw), sp = fsin(cam->pitch), cp = fcos(cam->pitch);
        boxes_now(fb, w, cam, cave, cave || water, &dc, fmul(sy, cp), sp, fmul(cy, cp), cy, -sy,
                  -fmul(sy, sp), cp, -fmul(cy, sp), 1);
    }
    box_n = sprite_n = fall_n = 0, crack.stage = 0;
}

/* How far rays may go from (x, z) now, in whole blocks: `most`, or to the nearest
 * chunk not made yet (VIEW_SURE at least while world_stream keeps up). A new world's far
 * chunks come one by one, and the far land stands in until then. */
int render_view(const World *w, fix x, fix z, int most)
{
    uint32_t best = (uint32_t)(most << 4) * (uint32_t)(most << 4);      /* (in 16ths, squared) */
    const int n = (most + CHUNK - 1) / CHUNK, cx = chunk_of(FLOOR(x)), cz = chunk_of(FLOOR(z));
    if (w->hand_built)
        return most;
    for (int i = -n; i <= n; i++)
        for (int k = -n; k <= n; k++) {
            const int sx = (cx + i) & (SLOTS - 1), sz = (cz + k) & (SLOTS - 1);
            if (w->slot_cx[sx][sz] == cx + i && w->slot_cz[sx][sz] == cz + k)
                continue;
            const int gx = i > 0 ? (FIX((cx + i) * CHUNK) - x) >> 12 : i < 0 ? (x - FIX((cx + i + 1) * CHUNK)) >> 12 : 0;
            const int gz = k > 0 ? (FIX((cz + k) * CHUNK) - z) >> 12 : k < 0 ? (z - FIX((cz + k + 1) * CHUNK)) >> 12 : 0;
            const uint32_t d = (uint32_t)(gx * gx + gz * gz);
            best = d < best ? d : best;
        }
    int v = most;
    while ((uint32_t)(v << 4) * (uint32_t)(v << 4) > best)
        v--;
    return v;
}

void render_world(uint16_t *fb, const World *w, const Camera *cam, int scale, int32_t target)
{
    render_world_part(fb, w, cam, scale, target, 0, 1);
}

static void draw_part(uint16_t *fb, const World *w, const Camera *cam, int scale, int32_t target, int part, int parts);

void render_world_part(uint16_t *fb, const World *w, const Camera *cam, int scale,
                       int32_t target, int part, int parts)
{
#ifdef _TINSPIRE
    /* the stack at the same place in the data cache however deep the caller is, and wherever
     * this build of the program was loaded */
    const uintptr_t here = (uintptr_t)__builtin_frame_address(0);
    char *const room = __builtin_alloca(((here - render_place() - (uintptr_t)render_lay_stack) & (CACHE_WAY - 32)) + 8);
    __asm__ volatile("" : : "r"(room) : "memory");
#endif
    draw_part(fb, w, cam, scale, target, part, parts);
#ifdef _TINSPIRE
    __asm__ volatile("" : : "r"(room) : "memory");      /* (so the call isn't made a jump, the room given back) */
#endif
}

static __attribute__((noinline)) void draw_part(uint16_t *fb, const World *w, const Camera *cam, int scale,
                                                int32_t target, int part, int parts)
{
#ifdef FLY_TRACE
    fly_fb = fb;
    fly_count = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H + 1; i++)
        fly_hitc[i] = fly_hitt[i] = 0xFFFFFFFFu;
#endif
    render_init();
    far_known = 0;
    /* day and night: bring half a band of the open-air table to the light asked for (3.7
     * ms on the calculator; all 12 bands in 24 frames), or more when it is well behind. The
     * parts of a sharpened picture leave the tables alone: render_day_idle sees to them */
    int day_work = 0;
    if (parts == 1) {
        int behind = 0;
        for (int h = 0; h < 2 * NBANDS; h++) {
            const int d = LIGHT_OF(band_level[h]) - LIGHT_OF(day_level) + 2 * (STORM_OF(band_level[h]) - STORM_OF(day_level));
            behind = d > behind ? d : -d > behind ? -d : behind;
        }
        if (behind)
            day_work = turn_halves(0, day_level, clampi(1 + behind / 3, 1, 4));
        day_rebuilt += day_work;
        idle_level = -1;
    }
    DayColours dc;
    day_colours(day_level, &dc);
    if (scale != 2)
        scale = 1;
    const int rw = SCREEN_W / scale, rh = SCREEN_H / scale;
    fix sy = fsin(cam->yaw), cy = fcos(cam->yaw), sp = fsin(cam->pitch), cp = fcos(cam->pitch);
    fix fx = fmul(sy, cp), fy = sp, fz = fmul(cy, cp);     /* forward */
    fix rx = cy, rz = -sy;                                  /* right (level) */
    fix ux = -fmul(sy, sp), uy = cp, uz = -fmul(cy, sp);    /* up */
    const fix k = PIX_K * scale;

    Ray r;
    r.blocks = w->blocks;
    for (int i = 0; i < TOP_LEVELS; i++)
        r.tops[i] = render_skip_empty ? w->tops[i] : no_skip;
    r.ox = cam->x, r.oy = cam->y, r.oz = cam->z;
    r.x = FLOOR(cam->x), r.y = FLOOR(cam->y), r.z = FLOOR(cam->z);
    r.fx = cam->x & (FIX_ONE - 1), r.fy = cam->y & (FIX_ONE - 1), r.fz = cam->z & (FIX_ONE - 1);
    r.top = w->top;
    r.cols = render_skip_empty ? w->cols : no_cols;
    r.target = target;
    r.shade = 0, r.split = 0, r.dark = 0;
    /* the window wraps round in memory, and its slots not yet made hold old blocks: rays
     * never reach either (render_view) */
    int inside = world_loaded(w, r.x, r.z) && r.y >= 0;
    r.base = inside ? WIDX(r.x, 0, r.z) : 0;
    r.skip_water = inside && r.y < WORLD_H && w->blocks[r.base + r.y] == B_WATER;
    /* Underground the view is short and fades into the dark. Under water it is as short
     * but fades into the open air's fog: the rays look through the water, but the height
     * maps count the sea as the ground, so no ray could fly over a patch and each stepped
     * every block to 48 (17-23 M instructions a frame against 8 on land; 107 ms on the
     * calculator, 2026-12-20). Murky water also looks more like water than clear. */
    const int cave = world_in_dark(w, FLOOR(cam->x), FLOOR(cam->y), FLOOR(cam->z));
    if (sun_map && inside && !cave && w->realm == REALM_SURFACE)
        r.shade = sun_map->shade;
    /* lamplight: all of it underground, less the brighter the day */
    const int gloom = gloom_of(dc.light, cave);
    lamps_on = lamp_map && lamp_map->cell && inside && (w->realm == REALM_SURFACE || w->realm == REALM_DEEPS) && gloom > 3;
    r.lamp = lamps_on ? lamp_map->cell : 0, r.lamp_any = lamps_on ? lamp_map->any : 0;
    if (lamps_on) {
        lamp_build(1);
        for (int l = 1; l < 16; l++)
            lamp_gain[l] = (uint8_t)lamp_share(l, gloom);
        const int end = cave ? cave_view() : VIEW_MOVE, from = end * 5 / 8;
        for (int d = 0; d <= VIEW_BLOCKS; d++) {
            /* (underground what is near is bright without it: there it only warms) */
            const int most = cave ? clampi(10 + 22 * d / (end * 2 / 5), 10, 32) : 32;
            lamp_far[d] = (uint8_t)(d <= from ? most : d >= end ? 0 : 32 * (end - d) / (end - from));
            lamp_band[d] = (scale == 1 ? d / 2 : d) >= LAMP_EDGE[1];
        }
    }
    r.dark = cave;
    const int deep = w->realm == REALM_DEEPS;       /* (over it is more rock, not the sky) */
    const int shut = cave || r.skip_water;  /* a short view, stepped in the plain loop */
    const int most = scale == 1 || in_end ? VIEW_BLOCKS : VIEW_MOVE;
    const int view = cave ? cave_view() : shut ? WATER_BLOCKS : inside ? render_view(w, cam->x, cam->z, most) : most;
    r.tmax = (uint32_t)view << 16;
    r.ao_t = (uint32_t)(!render_ao ? 0 : scale == 1 ? AO_BLOCKS1 : AO_BLOCKS) << 16;
    r.far_t = (uint32_t)LOD_FAR << 16;
    r.like = LIGHT_OF(day_level) * 2 > RENDER_LIGHTS ? 0xE71C : 0xF79E;
    r.sheen = 0, r.mirror = render_mirror && render_sheen && render_fill && inside && !cave && !r.skip_water;
    if (r.mirror && !part)
        memset(wet, 0, (size_t)(rw / 8 * rh));
    ao_key = 0xFFFFFFFFu;                   /* (blocks may have changed) */
    mix_start();
    memset(ao_memo, 0xFF, sizeof ao_memo);
#ifdef SPLIT
    sp_sx = (fix)((int64_t)rx * k >> 10), sp_sz = (fix)((int64_t)rz * k >> 10);
    sp_ex = (fix)((int64_t)-ux * k >> 10), sp_ey = (fix)((int64_t)-uy * k >> 10);
    sp_ez = (fix)((int64_t)-uz * k >> 10);
#endif
    if (cave)
        cave_all();                         /* underground before it was all built */
    else if (!day_work && cave_next < 2 * NBANDS && !in_end)
        cave_half();                        /* a little more of it, on a quiet frame */
    else if (!day_work && lamp_level < LAMP_BANDS * NFACES)
        lamp_build(0);
    else if (!day_work && scale == 2)
        sharp_half();
    lit_now = cave ? lit_cave : lit_open;
    /* (no skipping: plain stepping, for tests) */
    r.cave = !shut || !render_skip_empty ? 0 : cave && !r.skip_water && w->realm != REALM_SURFACE ? 24 : 16;
    r.gaps = w->gaps, r.bare = w->bare;
    band_now = cave ? (cave_realm == REALM_EMBER ? band_ember : band_cave) : r.skip_water ? band_water : in_end ? band_end : band_open;
    if (scale == 1 && !cave && !r.skip_water) {  /* a ray per pixel: lit_sharp */
        /* all bands the first time (about 55 ms on the calculator), after that a band a
         * frame as the light changes (but for a sharpened picture's parts, as above) */
        for (int h = 0; h < 2 * NBANDS; h++)
            if (sharp_level[h] < 0)
                build_faces(2, h / 2, day_level, h % 2 * (NFACES / 2), (h % 2 + 1) * (NFACES / 2));
        if (parts == 1)
            turn_halves(2, day_level, 2);
        lit_now = lit_sharp, band_now = in_end ? band_end : band_sharp;
        r.far_t = (uint32_t)LOD_FAR1 << 16;
    }

    /* this part's rows (steps, in the order below) */
    const int s0 = rh * part / parts, s1 = rh * (part + 1) / parts;
#ifndef NO_FAR
    far_rows = rh;
#ifndef FAR_NO_DRAW
    const int far_on = far_map && inside && !cave && !r.skip_water &&
                       w->realm == REALM_SURFACE && uy >= FIX_FRAC(1, 2);
#else
    const int far_on = 0;
#endif
#endif
#ifdef FILL_RAYS
    /* the order fill_row wants: 0, then 4 2 1 3, 8 6 5 7 ...; the last row stands in for the
     * one after it. rows[]: hits of the rows cast (in turn in two) and of the one between. */
    static RowHits rows[3];
#endif
#ifdef SPLIT
    if (scale == 2 && inside) {
        if (s1 < rh)
            return;                        /* (parts: all of it in the last) */
        RowRays *const rays = hot_rows->rays, *const half = hot_rows->half;
        const fix hx = -(rw / 2) * k + k / 2;
        for (int y = 0; y <= rh; y++) {
            RowRays *const w = &rays[y];
            const fix vy = (rh / 2 - y) * k - k / 2;
            const fix bx = fx + fmul(ux, vy), by = fy + fmul(uy, vy), bz = fz + fmul(uz, vy);
            w->dx = bx + fmul(rx, hx), w->dy = by, w->dz = bz + fmul(rz, hx);
            w->tdy = inverse(by);
            uint16_t sky = w->up_sky = sky_colour(by, &dc);
            if (cave)
                sky = CAVE_SKY, w->up_sky = deep ? sky : w->up_sky;
            else if (r.skip_water)
                sky = w->up_sky = RGB(dc.fog[0], dc.fog[1], dc.fog[2]);
            w->sky = sky;
            w->sheen = (uint8_t)(render_sheen && !cave && !r.skip_water ? sheen_of(by) : 0);
            w->refl = sky_colour(-by, &dc);
            if (y < rh) {
                row_sky[y * 2] = row_sky[y * 2 + 1] = sky;
                row_sheen[y] = w->sheen, row_refl[y] = w->refl;
            }
            for (int n = 0; n < 2; n++) {        /* its pixels: a quarter up and down, left */
                RowRays *const e = &half[y * 2 + n];
                const fix ve = vy + (n ? -k / 4 : k / 4);
                e->dx = fx + fmul(ux, ve) + fmul(rx, hx - k / 4);
                e->dz = fz + fmul(uz, ve) + fmul(rz, hx - k / 4);
                e->dy = fy + fmul(uy, ve), e->tdy = inverse(e->dy);
            }
        }
#ifndef NO_FAR
        memset(far_mask, 0, (size_t)(rw / 8 * rh));
#endif
        const Squares q = {&r, fb, fmul(rx, k), fmul(rz, k), rays, half, r.y >= WORLD_H};
        r.far_t = 0xFFFFFFFFu, r.split = 1;
        boxes_noted = land_hidden = render_squares_hidden = 0, render_boxes_drawn = 0;
        if (box_n > 0 && render_fill && !(render_boxes_later && !r.skip_water) && boxes_big(cam, fx, fy, fz))
            boxes_now(0, w, cam, cave, shut, &dc, fx, fy, fz, rx, rz, ux, uy, uz, 0);
        draw_squares(&q);
        far_from = *cam, far_known = render_fill;
    } else
#endif
    for (int step = s0; step < s1; step++) {
        int row = step;
#ifdef FILL_RAYS
        static const int8_t FROM[4] = {0, 2, 3, 1};
        const int group = (step + 3) >> 2, kind = step ? (step + 3) & 3 : 0;
        row = 4 * group - FROM[kind];
        if (row >= rh)
            row = rh - 1;
        RowHits *const before = &rows[(group + 1) & 1], *const after = &rows[group & 1];
#endif
        fix vy = (rh / 2 - row) * k - k / 2;
        fix bx = fx + fmul(ux, vy), by = fy + fmul(uy, vy), bz = fz + fmul(uz, vy);
        fix hx = -(rw / 2) * k + k / 2;
        fix dx = bx + fmul(rx, hx), dz = bz + fmul(rz, hx);
        const fix stx = fmul(rx, k), stz = fmul(rz, k);
        uint16_t sky = sky_colour(by, &dc);
        r.up_sky = sky;                    /* out of a cave mouth: still the sky */
        if (cave)                                /* the far end of a cave: darkness */
            sky = CAVE_SKY, r.up_sky = deep ? sky : r.up_sky;
        else if (r.skip_water)                   /* under water: the same murk all round */
            sky = r.up_sky = RGB(dc.fog[0], dc.fog[1], dc.fog[2]);
        row_sky[row * scale] = row_sky[row * scale + scale - 1] = sky;
        r.sheen = row_sheen[row] = (uint8_t)(render_sheen && !cave && !r.skip_water ? sheen_of(by) : 0);
        r.refl = row_refl[row] = sky_colour(-by, &dc);
        uint32_t tdy = inverse(by);
        uint16_t *out = fb + row * scale * SCREEN_W;
        if (!inside) {
            for (int i = 0; i < SCREEN_W * scale; i++)
                out[i] = sky;
            continue;
        }
#ifndef NO_FAR
        far_mark = far_mask + row;
#endif
        wet_row = wet + row * (rw / 32);
#ifdef FILL_RAYS
        if (render_fill) {
            r.dy = by, r.tdy = tdy;
            if (r.y >= WORLD_H && by >= 0) {       /* above the world looking up: all sky */
                cast_row(&r, out, rw, scale, dx, by, dz, stx, stz, tdy, sky);
                RowHits *const me = kind == 0 ? after : kind == 1 ? &rows[2] : 0;
                for (int i = 0; me && i < rw; i++)
                    me->hit[i] = NO_HIT, me->c[i] = sky;
            } else {
                fill_row(&r, out, rw, scale, dx, dz, stx, stz, sky,
                         kind == 0 ? after : kind == 1 ? &rows[2] : 0,
                         kind == 0 ? 0 : kind == 3 ? &rows[2] : before,
                         kind == 0 ? 0 : kind == 2 ? &rows[2] : after);
            }
            continue;
        }
#endif
#ifndef NO_FAR
        for (int i = 0; i < rw / 8; i++)
            far_mark[i * rh] = 0;
#endif
        cast_row(&r, out, rw, scale, dx, by, dz, stx, stz, tdy, sky);
    }
    if (s1 < rh)
        return;                            /* more parts to come */
    render_sky_shown = 0;
#ifndef NO_FAR
    if (far_on) {                           /* (FAR_NO_DRAW, a benchmark variant: the fog only) */
        far_draw(fb, far_map, cam, &dc, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view);
    }
#endif
    if (day_things && !cave && !r.skip_water) {
        const View v = {{fx, fy, fz}, {rx, 0, rz}, {ux, uy, uz}};
        if (render_clouds && w->realm == REALM_SURFACE)
            draw_clouds(fb, cam, &v, &dc);
        draw_sky_things(fb, &v, &dc);
    }
    if (r.mirror)
        mirror_draw(fb, rw, rh, scale);
    if (!boxes_noted)
        render_boxes_drawn = 0;
    /* the boxes: now, or left for render_boxes_over (not under water: the tint below goes
     * over them too) */
    render_boxes_left = render_boxes_later && !r.skip_water;
    if (render_boxes_left)
        box_n = sprite_n = fall_n = 0, crack.stage = 0;
    shape_target = target;
    if (inside && (box_n > 0 || crack.stage || sprite_n || fall_n || shapes_near(w, cam)))
        boxes_now(fb, w, cam, cave, shut, &dc, fx, fy, fz, rx, rz, ux, uy, uz, 0);
    box_n = sprite_n = fall_n = 0, crack.stage = 0;            /* each frame sets its own */
    if (r.skip_water) {                    /* under water: tint everything blue */
        const uint16_t tint = RGB(40 * dc.light[0] / 256, 90 * dc.light[1] / 256,
                                  200 * dc.light[2] / 256);
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
            fb[i] = (uint16_t)(((fb[i] >> 1) & 0x7BEF) + ((tint >> 1) & 0x7BEF));
    }
}

/* The hot tables' home: memory for render_hot_size() bytes (8-byte aligned), or 0 for their
 * own again. What is in them moves along, so it can be done at any time between frames. */
#ifdef SPLIT
typedef struct { Hot h; HotRows r; } HotBoth;
unsigned render_hot_size(void) { return sizeof(HotBoth); }
#else
unsigned render_hot_size(void) { return sizeof(Hot); }
#endif

void render_hot(void *to)
{
    Hot *const h = to ? to : &hot_own;
    if (h == hot)
        return;
    memcpy(h, hot, sizeof *h);
    hot = h;
#ifdef SPLIT
    HotRows *const r = to ? &((HotBoth *)to)->r : &hot_rows_own;
    memcpy(r, hot_rows, sizeof *r);
    hot_rows = r;
#endif
}

uintptr_t render_place(void) { return (uintptr_t)lit_open; }
int render_lay_stack = 1792, render_lay_hot = 1280;       /* (measured: make ... LAYOUT=1) */

void render_hot_in(void *room) { render_hot(cache_place(room, render_place(), render_lay_hot)); }
