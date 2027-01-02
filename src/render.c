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
#define STORMS_ALL 12                   /* past STORMS: a thunderstorm, darker still */
#define END_LEVEL (RENDER_LIGHTS * (STORMS_ALL + 1))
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
    const int bad = STORM_OF(level) > STORMS ? STORMS : STORM_OF(level), black = STORM_OF(level) - bad;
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
            d->fog[c] = d->fog[c] * (32 - 3 * black) / 32, d->mid[c] = d->mid[c] * (32 - 4 * black) / 32, d->top[c] = d->top[c] * (32 - 5 * black) / 32;
            d->light[c] = d->light[c] * (32 - 2 * black) / 32;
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
static int dark_now;                        /* render_set_dark */
#define DARK_BLOCKS 13
static int cave_whole(void) { return cave_realm == REALM_EMBER ? 44 : CAVE_BLOCKS; }
static int cave_view(void) { return cave_whole() - (cave_whole() - DARK_BLOCKS) * dark_now / RENDER_DARKS; }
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

/* lit[band][face][place][texel]: every texel already shaded, fogged and in RGB565, out
 * in the open and underground; the frame's pair is lit_now and band_now.
 * A texture takes 74 KB of these, and a window holds 40 to 110 of them: each that is in it has a place (places_seek),
 * and what draws goes by places: place_of for a TEX_*, block_place for BLOCK_TEX. */
#ifndef TEX_PLACES
#define TEX_PLACES 128
#endif
typedef uint16_t Lit[NBANDS][NFACES][TEX_PLACES][TEX_SIZE * TEX_SIZE];
static uint8_t place_of[TEX_COUNT];
static uint8_t tex_live[TEX_COUNT];          /* the textures in the window that have a place of their own, */
static int live_n;
static uint8_t own_place[TEX_COUNT];         /* theirs, and of those not in it now but still there; NO_PLACE */
#define NO_PLACE 255
_Static_assert(TEX_PLACES < NO_PLACE, "a place in a byte");
static Lit lit_open __attribute__((aligned(CACHE_WAY))), lit_cave, lit_sharp;  /* (lit_sharp: the open air at full detail) */
static int16_t sharp_level[2 * NBANDS];     /* the light each half band of lit_sharp was built for */
static uint8_t band_end[VIEW_BLOCKS + 1], band_open[VIEW_BLOCKS + 1], band_sharp[VIEW_BLOCKS + 1], band_cave[VIEW_BLOCKS + 1], band_ember[VIEW_BLOCKS + 1], band_dark[VIEW_BLOCKS + 1];
/* under water: the open air's bands (and its fog) squeezed into the short view */
static uint8_t band_water[VIEW_BLOCKS + 1];
static HOT_WORD const uint16_t (*lit_now)[NFACES][TEX_PLACES][TEX_SIZE * TEX_SIZE] = lit_open;
static HOT_WORD const uint8_t *band_now = band_open;
static int ready;
static int day_level = RENDER_LIGHTS - 1, day_sun_at, day_things;
static int16_t band_level[2 * NBANDS];   /* the light each half band of lit_open was built for */
static uint32_t built[3][NBANDS][NFACES / 2]; /* how often each table's band was built (0 open, 1 cave, 2 sharp), the flat faces and the sides */
static uint8_t band_detail[3][NBANDS][NFACES / 2];   /* the finer level in it: its rows of texels are all alike in 1 << that many */
static int day_rebuilt;             /* half bands rebuilt since render_day_work last asked */
static int idle_level = -1, light_shown = RENDER_LIGHTS - 1;    /* render_day_idle */
/* recip[i]: 2^16 / (1 + i / 256) less 1, and in the low half 16 times the fall to the next */
/*
 * The hot tables: small, and looked at so often, from so many places, that the processor's
 * 8 KB data cache loses them again and again within a frame. All of them lie together, so
 * the calculator can keep them in its on-chip memory, where a miss costs a fifth
 * (render_hot, onchip_nspire.h); until then, and on a PC, they lie in memory like any other. */
#define AO_MEMO 128
#define LAMP_MEMO 128
#define FAR_BANDS 16
/* The colours by lamplight, for two stretches of distance; a lit face is blended towards
 * them by lamp_gain 32nds, for the light in the cell before it, and lamp_far for how far off */
#define LAMP_BANDS 2
static HOT_WORD uint16_t (*lit_lamp)[NFACES][TEX_PLACES][TEX_SIZE * TEX_SIZE];      /* [LAMP_BANDS]: render_room */
static const int LAMP_EDGE[LAMP_BANDS + 1] = {0, 14, 44};
static int lamp_level = -1;                /* built? */
static uint8_t lamp_gain[16], lamp_far[VIEW_BLOCKS + 1], lamp_band[VIEW_BLOCKS + 1];
static HOT_WORD int lamps_on;                       /* seen in this picture */
static HOT_WORD const struct Lamps *lamp_map;
void render_set_lamps(const struct Lamps *l) { lamp_map = l && l->cell ? l : 0; }
#define MIX_FRONT 128
typedef struct {
    uint32_t recip[256];
    uint32_t ao_memo[AO_MEMO];
    struct { uint32_t key; const uint16_t *pix; } mix_front[MIX_FRONT];     /* this picture's last ones: mix_find */
    uint16_t ao_bits[256][8];           /* [mask][row]: 2 bits a column, 8 x 8 */
    uint8_t ao_blocks[256];             /* the blocks that shade (solid ones) */
    uint8_t row_sheen[SCREEN_H];
    uint16_t row_refl[SCREEN_H];
    uint16_t row_sky[SCREEN_H];         /* the sky colour of each screen row this frame */
    uint16_t far_cols[8][SCREEN_H];
    int16_t far_pl[SCREEN_W];
    fix slope[SCREEN_H + 1], ilens[SCREEN_W];
    uint8_t far_mask[SCREEN_W / 8 * SCREEN_H];
    uint32_t lamp_memo[LAMP_MEMO];      /* lamp_done: what lamplight the picture's last cells had */
    uint32_t parts_day[3][256];         /* build_some: a texel by daylight */
    uint8_t block_place[B_COUNT][3];    /* BLOCK_TEX's places (place_of) */
    uint8_t self_lit[256];              /* the blocks that glow */
} Hot;
static Hot hot_own;
static HOT_WORD Hot *hot = &hot_own;
#define recip (hot->recip)
#define block_place (hot->block_place)
#define self_lit (hot->self_lit)
#ifdef OLD_RECIP
static uint16_t recip_old[2048];
#endif
static uint8_t no_skip[TOP_SIZE(TOP_LEVELS - 1)]; /* all WORLD_H: height maps that never jump */
static uint8_t no_cols[WORLD_XZ * WORLD_XZ];      /* ... and columns that never say "open" */

/* tan(35 degrees) / 160 in 16.16: the ray spread per pixel for a 70-degree-wide view */
#define PIX_WIDE 287
/* (the same as a rule; less through a spyglass: Camera.zoom, see_through. The divisions by it are by the
 * plain number then, which the compiler does without dividing.) */
static HOT_WORD int pix_k = PIX_WIDE;
static HOT_WORD int pix_over = (int)(65536ll * 65536 / PIX_WIDE);
#define PIX_K pix_k
static void see_through(const Camera *c)
{
    const int k = c->zoom > 1 ? PIX_WIDE / c->zoom : PIX_WIDE;
    if (k != pix_k)
        pix_k = k, pix_over = (int)(65536ll * 65536 / k);
}
static inline int pix_of(fix h) { return __builtin_expect(pix_k == PIX_WIDE, 1) ? h / PIX_WIDE : h / pix_k; }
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
#define LOD_FAR1 88                     /* ... at full detail: past its end (or snow and grass left the steps there) */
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
    const int view = cave == 1 ? cave_whole() : VIEW_MOVE;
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

/* From where on (16.16) every side's rows of texels are alike in twos and in fours, and everything's in fours:
 * a pixel out there reads the first of them, so distant textures take a half or a quarter of the lines in the cache. */
static HOT_WORD uint32_t rows_two, rows_four, rows_flat;
static void rows_set(int set)
{
    int two = VIEW_BLOCKS, four = VIEW_BLOCKS, flat = VIEW_BLOCKS;
    for (int d = VIEW_BLOCKS; d >= 0; d--) {
        const uint8_t *const have = band_detail[set][band_now[d]];
        two = have[1] >= 1 && two == d ? d - 1 : two;
        four = have[1] >= 2 && four == d ? d - 1 : four;
        flat = have[0] >= 2 && (d < SPLIT_SIDE || have[1] >= 2) && flat == d ? d - 1 : flat;     /* (nearer, sides are not asked here) */
    }
    /* (d - 1 blocks is the last not so: from d on, then) */
    rows_two = (uint32_t)(two + 1) << 16, rows_four = (uint32_t)(four + 1) << 16, rows_flat = (uint32_t)(flat + 1) << 16;
}

/* ---- a still picture that moves (render_live_beat) ----
 *
 * The sharp picture stands, and only the dots of it that show something that moves are put anew, each by as much brighter or darker
 * as the texel it shows by now is than the one it was drawn with: so mirrors, shallows and shade stay as they were worked out. */
#define LIVE_DOTS (SCREEN_W * SCREEN_H * 3 / 4)
#define LIVE_FROM 48
#define LIVE_FAR 24                        /* blocks */
#define LIVE_LEAST 100                     /* fewer dots than this: not worth a picture */
typedef struct {                           /* what some dots show */
    const uint16_t *px;
    uint16_t base[TEX_SIZE * TEX_SIZE];
    uint32_t by[TEX_SIZE * TEX_SIZE];      /* how much brighter each texel is now, the channels apart, 32 up (LIVE_ZERO) */
    uint8_t kind, part, step;              /* part: eighths of it seen */
    uint16_t every;
} LiveFrom;
static struct {
    int on, n, froms, next, hit_ok;
    uint8_t *hit;                          /* while it is drawn: the liquid each dot shows, and how high (LIVE_HIT); 0: none */
    uint8_t *row;
    uint32_t *dot;                         /* 17 bits which, 8 its texel, 6 its LiveFrom */
    uint16_t *was;                         /* its colour in the picture */
    LiveFrom *from;
} live;

/* ---- what moves by itself: water, lava, portals (render_set_waves) ----
 *
 * A texture's own tables are written anew as it moves, near by only, each texel from where the map of its kind says
 * (WAVE_MAPS), out of a copy of the table as it was built (wave_room). So a ray costs what it did. A few tables a picture: every
 * band and face has its own beat. */
enum { WAVE_TOP, WAVE_FALL, WAVE_LAVA, WAVE_SWIRL, WAVE_DRIFT, WAVE_KINDS };
#define WAVE_STEPS 16
#define WAVE_BANDS 6
#define WAVE_FAR 13                        /* bands that begin nearer than this many blocks */
#define WAVE_NONE 255
static const uint8_t WAVE_TEX[3] = {TEX_WATER, TEX_GLOWWATER, TEX_LAVA};
#define WAVE_TEXES 3
static const uint8_t WAVE_KIND[WAVE_TEXES][NFACES] = {{WAVE_TOP, WAVE_TOP, WAVE_FALL, WAVE_FALL}, {WAVE_TOP, WAVE_TOP, WAVE_FALL, WAVE_FALL},
                                                      {WAVE_LAVA, WAVE_LAVA, WAVE_FALL, WAVE_FALL}};
static const uint16_t WAVE_MS[WAVE_TEXES][2] = {{200, 100}, {250, 100}, {375, 300}};      /* a step: tops, sides */
#define WAVE_SWIRL_MS 125
#define WAVE_DRIFT_MS 300
typedef uint16_t WaveRoom[3][WAVE_BANDS][NFACES][WAVE_TEXES][TEX_SIZE * TEX_SIZE];
static WaveRoom *wave_room;                 /* render_room */
static uint8_t (*WAVE_MAPS)[WAVE_STEPS][TEX_SIZE * TEX_SIZE];       /* [WAVE_KINDS]: which texel is seen at each */
static uint8_t wave_at[3][WAVE_BANDS][NFACES][WAVE_TEXES];     /* the step each table is at */
static uint32_t wave_turns[3][WAVE_BANDS][NFACES / 2];          /* how often written: mix_seek */
static int wave_ms = -1, wave_still[3];     /* wave_still: this set as it was built */
int render_waves = 1;

void render_set_waves(int ms) { wave_ms = render_waves ? ms : -1; }

static int wave_step(int ms, int every) { return (int)((uint32_t)ms / (uint32_t)every % WAVE_STEPS); }

static int wave_wanted(int set, int band, int face, int a)
{
    return wave_ms < 0 || wave_still[set] ? WAVE_NONE : wave_step(wave_ms + band * 37 + (face & 1) * 19, WAVE_MS[a][face >= NFACES / 2]);
}

static void waves_make(void)
{
    static const int8_t BIG[WAVE_STEPS] = {0, 1, 1, 2, 2, 2, 1, 1, 0, -1, -1, -2, -2, -2, -1, -1};
    static const int8_t LOW[WAVE_STEPS] = {0, 0, 1, 1, 1, 1, 1, 0, 0, 0, -1, -1, -1, -1, -1, 0};
    for (int p = 0; p < WAVE_STEPS; p++)
        for (int i = 0; i < TEX_SIZE * TEX_SIZE; i++) {
            const int x = i & 15, y = i >> 4;
#define FROM_TEXEL(X, Y) ((uint8_t)((((Y) & 15) << 4) | ((X) & 15)))
            WAVE_MAPS[WAVE_TOP][p][i] = FROM_TEXEL(x + LOW[(y + p) & 15], y + LOW[(x - p + 5) & 15]);
            WAVE_MAPS[WAVE_LAVA][p][i] = FROM_TEXEL(x + BIG[(y + p) & 15], y + LOW[(x + p + 3) & 15]);
            WAVE_MAPS[WAVE_FALL][p][i] = FROM_TEXEL(x, y - p);
            WAVE_MAPS[WAVE_DRIFT][p][i] = FROM_TEXEL(x + p, y - p);
            const fix sn = fsin(p * (ANGLE_STEPS / WAVE_STEPS)), cs = fcos(p * (ANGLE_STEPS / WAVE_STEPS));
            const int u = 2 * x - 15, v = 2 * y - 15;
            WAVE_MAPS[WAVE_SWIRL][p][i] = FROM_TEXEL((((u * cs - v * sn) >> 16) + 16) >> 1, (((u * sn + v * cs) >> 16) + 16) >> 1);
#undef FROM_TEXEL
        }
}

static void wave_write(uint16_t *out, const uint16_t *from, int kind, int step)
{
    if (step == WAVE_NONE) {
        memcpy(out, from, TEX_SIZE * TEX_SIZE * sizeof *out);
        return;
    }
    const uint8_t *m = WAVE_MAPS[kind][step];
    uint32_t *to = (uint32_t *)(void *)out;
    for (int i = 0; i < TEX_SIZE * TEX_SIZE / 2; i++, m += 2)
        *to++ = from[m[0]] | (uint32_t)from[m[1]] << 16;
}

static int wave_first(int set, int band)    /* its nearest block */
{
    return set == 1 ? band * cave_band() : in_end ? end_edge[band] : set == 2 ? sharp_edge[band] : open_edge[band];
}

/* texture t's table for this band and face has just been built, at out */
static void wave_built(int set, int band, int face, int t, uint16_t *out)
{
    const int a = t == WAVE_TEX[0] ? 0 : t == WAVE_TEX[1] ? 1 : 2;
    uint16_t *const keep = (*wave_room)[set][band][face][a];
    memcpy(keep, out, sizeof (*wave_room)[0][0][0][0]);
    const int step = wave_first(set, band) < WAVE_FAR ? wave_wanted(set, band, face, a) : WAVE_NONE;
    wave_at[set][band][face][a] = (uint8_t)step;
    if (step != WAVE_NONE)
        wave_write(out, keep, WAVE_KIND[a][face], step);
}

/* The table about to be drawn with, moved on. */
static void waves_step(int set, Lit lit)
{
    for (int a = 0; a < WAVE_TEXES; a++) {
        const int at = own_place[WAVE_TEX[a]];
        if (at == NO_PLACE)
            continue;
        for (int band = 0; band < WAVE_BANDS && wave_first(set, band) < WAVE_FAR; band++)
            for (int f = 0; f < NFACES; f++) {
                const int step = wave_wanted(set, band, f, a);
                if (step == wave_at[set][band][f][a])
                    continue;
                wave_at[set][band][f][a] = (uint8_t)step;
                wave_turns[set][band][f / 2]++;
                wave_write(lit[band][f][at], (*wave_room)[set][band][f][a], WAVE_KIND[a][f], step);
            }
    }
}

/* is it one of those that move, whose place this is? 0, or its number + 1 */
static int wave_of(int place)
{
    for (int a = 0; a < WAVE_TEXES; a++)
        if (own_place[WAVE_TEX[a]] == place)
            return a + 1;
    return 0;
}

/* One distance band of a table, for the light `level` (the cave table is always the same).
 * Shading, light, highlight and fog only change per band and face, so they are worked out
 * once there for every channel value 0..255, already in its RGB565 place; a texel is then
 * three lookups. (Doing the sums per texel, with the divisions the calculator has no
 * instruction for, made the first frame take a second.) */
static void build_some(int set, int band, int level, int f0, int f1, const uint8_t *list, int n)
{
    const int cave = set == 1;
    static const int shift[3] = {11, 5, 0}, drop[3] = {3, 2, 3};
    static uint32_t parts_other[2][3][256];
    uint32_t (*const parts2[3])[256] = {hot->parts_day, parts_other[0], parts_other[1]};      /* lit by the day, glowing, and windows; two faces', one over the other */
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
    int asked[3] = {0, 0, 0};                      /* (most lists hold nothing that glows, or no glass) */
    for (int q = 0; q < n; q++)
        asked[list[q] == TEX_GLASS ? 2 : tex_glows(list[q])] = 1;
    /* the top and bottom, or both sides, together: their detail is the same */
    for (int f = f0; f < f1; f += 2) {
        for (int j = 0; j < 2; j++)
            for (int glow = 0; glow < 3; glow++)
                for (int k = 0; k < 3 && asked[glow]; k++) {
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
        if (set < 3)
            band_detail[set][band][f / 2] = (uint8_t)lo;
        for (int q = 0; q < n; q++) {
            const int t = list[q], at = own_place[t];
            uint32_t mixed[TEX_SIZE * TEX_SIZE * 3 / 4];
            const uint8_t (*a)[3] = src[t][lo];
            if (blend) {
                blend_levels(mixed, (const uint32_t *)(const void *)src[t][lo], (const uint32_t *)(const void *)src[t][hi], blend);
                a = (const uint8_t (*)[3])(const void *)mixed;
            }
            /* two texels for two faces at once, each face's as one word */
            uint16_t (*const out)[TEX_PLACES][TEX_SIZE * TEX_SIZE] = (set == 0 ? lit_open : set == 1 ? lit_cave : set == 2 ? lit_sharp : lit_lamp)[band] + f;
            Pair *o0 = (Pair *)(void *)out[0][at], *o1 = (Pair *)(void *)out[1][at];
            const uint32_t (*const pt)[256] = parts2[t == TEX_GLASS ? 2 : tex_glows(t)];
            const uint32_t *const p0 = pt[0], *const p1 = pt[1], *const p2 = pt[2];
            for (int i = 0; i < 256; i += 2) {
                const uint32_t p = p0[a[i][0]] | p1[a[i][1]] | p2[a[i][2]];
                const uint32_t q = p0[a[i + 1][0]] | p1[a[i + 1][1]] | p2[a[i + 1][2]];
                *o0++ = (p & 0xFFFFu) | q << 16, *o1++ = p >> 16 | (q & 0xFFFF0000u);
            }
            if (set < 3 && band < WAVE_BANDS && (t == WAVE_TEX[0] || t == WAVE_TEX[1] || t == WAVE_TEX[2]))
                wave_built(set, band, f, t, out[0][at]), wave_built(set, band, f + 1, t, out[1][at]);
        }
    }
}

static uint32_t turns;                     /* how often any part of the tables was built: what has a place but isn't live missed that */
/* ... for all textures in the window */
static void build_faces(int set, int band, int level, int f0, int f1)
{
    build_some(set, band, level, f0, f1, tex_live, live_n);
    turns++;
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

/* ---- which textures have a place ----
 *
 * Textures new in the window are built for whatever the tables hold by then, a few halves a picture (job_step); until that is
 * done, and if there are no places left, the texture most like them stands in. One you put there yourself, or all of a world
 * you come to, are built at once, at first in the tables the picture needs (job_now). */
static uint8_t job_tex[TEX_COUNT];
static int job_n, job_now, job_at[4];      /* (job_at: the halves done of each set) */
static uint32_t left_turns[TEX_COUNT];     /* turns when it left the window */
static uint32_t seen_made, seen_put, need_more[TEX_WORDS];
static const void *seen_world;
static const int JOB_HALVES[4] = {2 * NBANDS, 2 * NBANDS, 2 * NBANDS, LAMP_BANDS * 2};

static void places_show(void)              /* place_of and block_place, as things are */
{
    uint8_t wait[TEX_COUNT] = {0};
    for (int i = 0; i < job_n && !job_now; i++)
        wait[job_tex[i]] = 1;
    const int first = own_place[BLOCK_TEX[B_STONE][1]];
    memset(place_of, first, sizeof place_of);
    for (int i = 0; i < live_n; i++)
        if (!wait[tex_live[i]])
            place_of[tex_live[i]] = own_place[tex_live[i]];
    for (int t = 0; t < TEX_COUNT; t++) {
        if (!(need_more[t >> 5] >> (t & 31) & 1) || (own_place[t] != NO_PLACE && !wait[t]))
            continue;
        long best = -1;
        for (int i = 0; i < live_n; i++) {
            const int o = tex_live[i];
            if (wait[o])
                continue;
            long far = tex_glows(t) != tex_glows(o) ? 4000 : 0;
            for (int k = 0; k < 3; k++) {
                const int d = src[t][LOD_FLAT][0][k] - src[o][LOD_FLAT][0][k];
                far += d * d;
            }
            if (best < 0 || far < best)
                best = far, place_of[t] = own_place[o];
        }
    }
    for (int b = 0; b < B_COUNT; b++)
        for (int k = 0; k < 3; k++)
            block_place[b][k] = place_of[BLOCK_TEX[b][k]];
}

/* up to n more halves of one set's tables for the textures that wait; how many it built */
static int job_set(int set, int n)
{
    int did = 0;
    while (did < n && job_at[set] < JOB_HALVES[set]) {
        const int h = job_at[set]++, band = h / 2, f0 = h % 2 ? NFACES / 2 : 0;
        const int level = set == 0 ? band_level[h] : set == 2 ? sharp_level[h] : RENDER_LIGHTS - 1;
        if ((set == 1 && h >= cave_next) || (set == 2 && level < 0) || (set == 3 && band * NFACES + f0 >= lamp_level))
            continue;                      /* (not built yet: they are among them when it is) */
        build_some(set, band, set == 3 ? 0 : level, f0, f0 + NFACES / 2, job_tex, job_n);
        did++;
    }
    return did;
}

static void job_step(int n)
{
    if (!job_n)
        return;
    for (int set = 0; set < 4; set++) {
        n -= job_set(set, n);
        if (job_at[set] < JOB_HALVES[set])
            return;
    }
    job_n = 0;
    if (!job_now)
        places_show();
    job_now = 0;
}

static void mix_forget(const uint32_t places[TEX_WORDS]);
/* The window's textures as they are now. all: nothing may wait */
static void places_seek(const World *w, int all, fix x, fix z)
{
    if (seen_world != w || seen_made != w->tex_made) {
        int now = all || seen_world != w || seen_put != w->tex_put;
        static const uint8_t ALWAYS[] = {B_STONE, B_WATER, B_GRAVEL, B_DIRT, B_PLANKS};
        uint32_t need[TEX_WORDS] = {0}, near[TEX_WORDS] = {0}, had[TEX_WORDS], fresh[TEX_WORDS] = {0};
        seen_world = w, seen_made = w->tex_made, seen_put = w->tex_put;
        for (int i = 0; i < SLOTS; i++)
            for (int k = 0; k < SLOTS; k++)
                if (w->slot_cx[i][k] != NO_CHUNK)
                    for (int q = 0, by = (unsigned)(w->slot_cx[i][k] - chunk_of(FLOOR(x)) + 3) < 7 && (unsigned)(w->slot_cz[i][k] - chunk_of(FLOOR(z)) + 3) < 7; q < TEX_WORDS; q++)
                        need[q] |= w->tex_in[i][k][q], near[q] |= by ? w->tex_in[i][k][q] : 0;
        for (unsigned i = 0; i < sizeof ALWAYS; i++)
            for (int q = 0; q < TEX_WORDS; q++)
                need[q] |= block_tex_bits(ALWAYS[i])[q];
        memcpy(had, need_more, sizeof had), memcpy(need_more, need, sizeof need);
        if (memcmp(had, need, sizeof had)) {
            uint8_t taken[TEX_PLACES] = {0}, wait[TEX_COUNT] = {0};
#define NEEDED(t) (need[(t) >> 5] >> ((t) & 31) & 1)
            for (int i = 0; i < job_n; i++)
                wait[job_tex[i]] = 1;
            for (int i = 0; i < live_n; i++)
                left_turns[tex_live[i]] = turns - wait[tex_live[i]];      /* (one that still waited isn't up to date) */
            for (int t = 0; t < TEX_COUNT; t++)
                if (own_place[t] != NO_PLACE)
                    taken[own_place[t]] = NEEDED(t) ? 2 : 1;
            const int before = job_n;
            live_n = job_n = 0;
            int more = 0;
            for (int t = 0; t < TEX_COUNT; t++) {
                if (!NEEDED(t))
                    continue;
                if (own_place[t] == NO_PLACE) {
                    int at = -1;           /* a free one, else one whose texture is gone */
                    for (int p = 0; p < TEX_PLACES && (at < 0 || taken[at]); p++)
                        if (!taken[p] || (taken[p] == 1 && at < 0))
                            at = p;
                    if (at < 0)
                        continue;          /* (none left: another stands in) */
                    for (int o = 0; o < TEX_COUNT && taken[at]; o++)
                        if (own_place[o] == at)
                            own_place[o] = NO_PLACE;
                    own_place[t] = (uint8_t)at, taken[at] = 2, left_turns[t] = turns - 1;
                    fresh[at >> 5] |= 1u << (at & 31);
                }
                tex_live[live_n++] = (uint8_t)t;
                if (left_turns[t] != turns)
                    job_tex[job_n++] = (uint8_t)t, more |= !wait[t], now |= near[t >> 5] >> (t & 31) & 1;
            }
#undef NEEDED
            if (more)
                memset(job_at, 0, sizeof job_at), mix_forget(fresh);
            job_now = job_n && (now || (before && job_now));
            places_show();
        }
    }
    if (all)
        job_step(1000);
}

void render_arrived(const World *w)
{
    if (!ready)
        render_init();
    places_seek(w, 1, 0, 0);
    if (!in_end)
        cave_all();
    lamp_build(1);
    while (!render_sharp_ready())
        sharp_half();
}

int render_sharp_ready(void)
{
    for (int h = 0; h < 2 * NBANDS; h++)
        if (sharp_level[h] < 0)
            return 0;
    return 1;
}

int render_places(int *waiting)
{
    if (waiting)
        *waiting = job_n;
    return live_n;
}

void render_set_storm(int amount) { storm = clampi(amount, 0, 384) * STORMS / 256; }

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

void render_set_dark(int amount)
{
    amount = clampi(amount, 0, RENDER_DARKS);
    if (amount == dark_now)
        return;
    dark_now = amount;
    for (int d = 0; d <= VIEW_BLOCKS; d++) {        /* the tables stay: each band only comes nearer */
        const int as = d * cave_whole() / cave_view() / cave_band();
        band_dark[d] = (uint8_t)(as < NBANDS ? as : NBANDS - 1);
    }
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
    job_step(n);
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
    if (!wave_room)
        wave_room = calloc(1, sizeof *wave_room);
    if (!WAVE_MAPS && (WAVE_MAPS = calloc(WAVE_KINDS, sizeof *WAVE_MAPS)) != 0)
        waves_make();
    return src && lit_lamp && wave_room && WAVE_MAPS ? 0 : -1;
}

void render_room_free(void)
{
    free(src), free(lit_lamp), free(wave_room), free(WAVE_MAPS), free(live.hit), free(live.dot), free(live.was), free(live.from);
    memset(&live, 0, sizeof live);
    src = 0, lit_lamp = 0, wave_room = 0, WAVE_MAPS = 0, ready = 0, lamp_level = -1;
}

static void parts_make(void);
void render_init(void)
{
    if (ready || render_room())
        return;
    parts_make();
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
    memset(own_place, NO_PLACE, sizeof own_place);
    live_n = job_n = job_now = 0, seen_world = 0, memset(need_more, 0, sizeof need_more);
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
    see_through(c);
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

/* v * 65536 / (a * by), rounded towards 0, for a > 0, inv its inverse and by 1 or PIX_K: just what dividing
 * gives, without it (64 bits by 64 are some 150 instructions, and there were 1800 of them in a village's picture, 2026-12-31).
 * The look-up comes within a few of it, multiplying back says how many. */
static inline __attribute__((always_inline)) int over_fix(fix v, fix a, uint32_t inv, int by)
{
    const uint32_t u = (uint32_t)(v < 0 ? -v : v), d = (uint32_t)a * (uint32_t)by;
    const uint64_t m = (uint64_t)u * inv;
    if (__builtin_expect(a >= FIX(56) || m >> 35, 0))         /* (far to the side, where it would be off by more) */
        return (int)((int64_t)v * 65536 / ((int64_t)a * by));
    uint32_t q = (uint32_t)(m >> 16);
    if (by != 1)
        q = (uint32_t)((uint64_t)q * (uint32_t)pix_over >> 32);
    int32_t left = (int32_t)((u << 16) - q * d);
    while (left < 0)
        q--, left += (int32_t)d;
    while (left >= (int32_t)d)
        q++, left -= (int32_t)d;
    return v < 0 ? -(int)q : (int)q;
}
int render_over(fix v, fix a, int wide) { return over_fix(v, a, inverse(a), wide ? PIX_K : 1); }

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
    /* (5/16 of the way: all three at once, far enough apart in a word) */
    const uint32_t m = 0x07E0F81Fu, p = (c | (uint32_t)c << 16) & m, q = p + ((((m - p) * 5 + 0x01004008u) >> 4) & m);
    return (uint16_t)(q | q >> 16);
}

/* two dots in a word */
static inline uint32_t lighten2(uint32_t c)
{
    const uint32_t m = 0x07E0F81Fu, n = 0x07C0F83Fu, p = c & m, q = c >> 5 & n;
    return (p + ((((m - p) * 5 + 0x01004008u) >> 4) & m)) | (q + ((((n - q) * 5 + 0x02004008u) >> 4) & n)) << 5;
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
    return (i & (WORLD_H - 1)) >= cols[col_place(i >> WORLD_H_LOG)] ? 0u : ao_blocks[blocks[i]];
}

/* The functions that draw the moving picture lie side by side in memory: together they just
 * about fill the calculator's 16 KB instruction cache, and spread out they pushed each other
 * out of it. */
#if defined NO_LAYOUT || defined CHIP_CODE       /* (CHIP_CODE: tools/chip_code.py puts them together, for the on-chip memory) */
#define DRAW_CODE __attribute__((noinline))
#else
#define DRAW_CODE __attribute__((noinline, section(".text.draw")))
#endif
#if defined RAYS_IN || defined CHIP_CODE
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
    n &= WORLD_VOLUME - 1;                 /* (on top of the world's highest block it is already in the next column) */
    /* the face's u and v steps: u along z (x faces) or x; v down (sides) or along z (over the top of the last column or
     * under the first one it would be outside the map) */
#define U(i, d) (face == F_X ? ao_z(i, d) : ao_x(i, d))
#define V(i, d) (face == F_X || face == F_Z ? ((i) - (uint32_t)(d)) & (WORLD_VOLUME - 1) : ao_z(i, d))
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
/* Where an island stands in a column with more water behind it (from row mirror_end up; -1: none),
 * its mirror goes on past the island with what stands behind that water, folded there (mirror_fold) */
static int16_t mirror_end[SCREEN_W], mirror_fold[SCREEN_W];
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
#define MIX_TINT 10                         /* (whose light: LAMP_WARM ...; not with MIX_BED) */
#define MIX_SLOPE 27                       /* (how it runs across the face: lamp_look; 0: evenly) */
#define MIX_KEPT 1536                      /* (lamplight that fades takes many: with half as many they were thrown away again) */
#define MIX_HASH 4096
static struct {
    /* (always in the same place in the data cache, however the program before it grows: 128 bytes short of
     * a way, where 2.8 happened to have them) */
    uint8_t lead[CACHE_WAY - 128];
    struct {                               /* (side by side: one line of the cache for a look) */
        uint32_t key;                      /* 0: free */
        uint32_t from;                     /* how often its table had been built, and sun_keep */
        uint32_t no, quick;                /* its pixels; its quick copy and 1, and the picture it was last asked for in */
    } at[MIX_HASH];
    uint16_t pix[MIX_KEPT][TEX_SIZE * TEX_SIZE];
} mix_room __attribute__((aligned(CACHE_WAY)));
#define MIX_PLAIN MIX_FAR                  /* (alone: a texture as it is, looked up here for its quick copy) */
#define mix_at (mix_room.at)
#define mix_pix (mix_room.pix)
static HOT_WORD int mix_n = MIX_KEPT;
static int mix_plain;                      /* entries without pixels of their own */
static HOT_WORD uint32_t mix_last;                  /* the last one asked for (without its table) */
static HOT_WORD const uint16_t *mix_was;

/* the bed's colour through the water, two pixels: the water takes out half the red */
#define BED2(p) ((p) - ((p) >> 1 & 0x78007800u))

/* The lamplight of lava, of portals and rifts, and of what grows glowing in the dark, two pixels: the torches' with
 * some of its colours taken out */
static inline uint32_t lamp_tint(uint32_t p, uint32_t whose)
{
    return whose == LAMP_ORANGE ? p - (p >> 3 & 0x00E000E0u) - (p >> 2 & 0x00070007u)
         : whose == LAMP_VIOLET ? p - (p >> 2 & 0x38E038E0u) + ((~p >> 2) & 0x00070007u)
         : p - (p >> 2 & 0x38003800u) + ((~p >> 3) & 0x00030003u);
}

#define LAMP_EVEN 12                       /* a slope of 0, 0 (lamp_look) */
static __attribute__((noinline)) void mix_make(uint32_t key, uint32_t *out)
{
    const int band = (int)(key >> MIX_BAND & 15), tex = (int)(key & 0xFF);
    const int face = key & MIX_BED ? F_TOP : (int)(key >> 8 & 3);
    const int own = key & MIX_BED ? block_place[B_WATER][0] : tex;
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
        const uint32_t *glow = (const uint32_t *)(const void *)lit_lamp[key & MIX_FAR ? 1 : 0][face][own];
        const int a = band < WAVE_BANDS ? wave_of(own) - 1 : -1, set = lit_now == lit_open ? 0 : lit_now == lit_sharp ? 2 : 1;
        uint32_t moved[TEX_SIZE * TEX_SIZE / 2];
        if (a >= 0 && wave_at[set][band][face][a] != WAVE_NONE) {          /* (its own light moves with it) */
            wave_write((uint16_t *)(void *)moved, (const uint16_t *)(const void *)glow, WAVE_KIND[a][face], wave_at[set][band][face][a]);
            glow = moved;
        }
        if (!(key & MIX_BED) && key >> MIX_TINT & 3) {
            for (int i = 0; i < TEX_SIZE * TEX_SIZE / 2; i++)
                moved[i] = lamp_tint(glow[i], key >> MIX_TINT & 3);
            glow = moved;
        }
        const int k = (int)(key >> MIX_LAMP & 63), run = (int)(key >> MIX_SLOPE) ^ LAMP_EVEN;
        if (run == LAMP_EVEN) {
            for (int i = 0; i < TEX_SIZE * TEX_SIZE / 2; i++)
                out[i] = blend2(glow[i], out[i], (uint32_t)k);
            return;
        }
        /* (what a level more or less makes, from the sum in lamp_share: 256ths of a 32nd; half of it a block a step) */
        const int level = (160 + 6 * k) * (160 + 6 * k) * 256 / 26400, su = (run / 5 - 2) * level / 32, sv = (run % 5 - 2) * level / 32;
        for (int v = 0; v < TEX_SIZE; v++) {
            int a = k * 256 + 128 + (2 * v - 15) * sv / 2 - 14 * su / 2;
            for (int u = 0; u < TEX_SIZE; u += 2, a += 2 * su, out++, glow++)
                *out = blend2(*glow, *out, (uint32_t)(a < 0 ? 0 : a > 32 * 256 ? 32 : a >> 8));
        }
    }
}

/* Quick copies: the textures the pictures ask for again and again, in memory that answers as fast as the chip's
 * (the calculator: the screen's own, which nothing shows while the game turns its pictures itself; screen_nspire.h).
 * Thirty of them are most of all a picture reads from the light tables. That memory gives a line's pixels back in
 * another order than they were written in, but always two alike side by side, so each is written twice. */
#define QUICK_STEP (2 * SCREEN_W * 2)       /* two rows of the screen's */
static HOT_WORD uint8_t *quick_mem;         /* this picture's: quick_room, or 0 */
static uint8_t *quick_room;
int render_quick_off;                       /* (for tests) */
static struct { uint32_t from, used; int at; } quick[RENDER_QUICK];
static uint32_t quick_now, quick_hand;
static int quick_left, quick_made;

static void quick_write(uint8_t *to, const uint32_t *px)
{
#ifdef _TINSPIRE
    uint32_t *a = (uint32_t *)(void *)to, *b = (uint32_t *)(void *)(to + SCREEN_W * 2);
    for (int i = 0; i < TEX_SIZE * TEX_SIZE / 2; i++) {
        const uint32_t p = px[i], lo = p & 0xFFFFu, hi = p >> 16;
        *b++ = lo | lo << 16, *a++ = hi | hi << 16;
    }
    /* all of it written, and the lines of what was there before out of the cache */
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
    for (int i = 0; i < TEX_SIZE * TEX_SIZE * 2; i += 32)
        __asm__ volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(to + i) : "memory");
#else
    memcpy(to, px, TEX_SIZE * TEX_SIZE * 2);
#endif
}

static void quick_forget(void)
{
    for (int i = 0; i < RENDER_QUICK; i++)
        quick[i].at = -1, quick[i].used = 0;
}

int render_quick(void *mem)
{
    quick_forget();
    mix_last = 0;
    memset(hot->mix_front, 0, sizeof hot->mix_front);
    quick_mem = quick_room = 0;
    if (!mem)
        return 0;
    static uint32_t px[TEX_SIZE * TEX_SIZE / 2];
    for (int turn = 0; turn < 2; turn++) {          /* does it keep what is written, all of it? */
        for (int i = 0; i < RENDER_QUICK; i++) {
            for (int k = 0; k < TEX_SIZE * TEX_SIZE / 2; k++)
                px[k] = (uint32_t)(i * 128 + k + turn) * 2654435761u;
            quick_write((uint8_t *)mem + i * QUICK_STEP, px);
        }
        for (int i = 0; i < RENDER_QUICK; i++)
            for (int k = 0; k < TEX_SIZE * TEX_SIZE / 2; k++)
                if (((const volatile uint32_t *)(void *)((uint8_t *)mem + i * QUICK_STEP))[k] != (uint32_t)(i * 128 + k + turn) * 2654435761u)
                    return 0;
    }
    quick_mem = quick_room = mem;
    return 1;
}

int render_quick_made(void) { return quick_made; }

/* The copy of entry h's texture, whose pixels are px as made `from`; px itself if it hasn't got one. The same
 * answer all through a picture: whether to make one is settled the first time it is asked for in it. */
static const uint16_t *quick_of(uint32_t h, uint32_t from, const uint16_t *px)
{
    const uint32_t was = mix_at[h].quick >> 8, first = was != quick_now;
    int s = (int)(mix_at[h].quick & 255) - 1;
    if (s >= 0 && quick[s].at != (int)h)
        s = -1;                             /* (another's by now) */
    if (s >= 0 && quick[s].from == from) {
        mix_at[h].quick = quick_now << 8 | (uint32_t)(s + 1), quick[s].used = quick_now;
        return (const uint16_t *)(const void *)(quick_mem + s * QUICK_STEP);
    }
    mix_at[h].quick = quick_now << 8 | (uint32_t)(s + 1);
    if (!first || quick_left <= 0 || was != ((quick_now - 1) & 0xFFFFFFu))
        return px;                          /* (only what the last picture wanted too) */
    for (int k = 0; s < 0 && k < 16; k++) {
        const uint32_t i = quick_hand++ % RENDER_QUICK;
        if (quick[i].at < 0 || quick_now - quick[i].used > 1)
            s = (int)i;
    }
    if (s < 0)
        return px;
    quick_left--, quick_made++;
    quick_write(quick_mem + s * QUICK_STEP, (const uint32_t *)(const void *)px);
    quick[s].at = (int)h, quick[s].from = from, quick[s].used = quick_now;
    mix_at[h].quick = quick_now << 8 | (uint32_t)(s + 1);
    return (const uint16_t *)(const void *)(quick_mem + s * QUICK_STEP);
}

static __attribute__((noinline)) const uint16_t *mix_seek(uint32_t key)
{
    const uint32_t set = lit_now == lit_open ? 0 : lit_now == lit_sharp ? 2 : 1, full = key | set << 16;
    const int band = (int)(key >> MIX_BAND & 15), tex = (int)(key & 0xFF);
    const int face = key & MIX_BED ? F_TOP : (int)(key >> 8 & 3);
    uint32_t from = built[set][band][face / 2] << 6 | (key & MIX_SHADE ? sun_keep : 0);
    if (band < WAVE_BANDS && (key & MIX_BED || wave_of(tex)))
        from ^= wave_turns[set][band][face / 2] * 2654435761u;
    uint32_t h = (full * 2654435761u) >> 20;
    while (mix_at[h].key && mix_at[h].key != full)
        h = (h + 1) & (MIX_HASH - 1);
    if ((key & ~0xFFFFu) == MIX_PLAIN) {
        const uint16_t *const px = lit_now[band][face][tex];
        if (!mix_at[h].key) {
            if (mix_plain == MIX_KEPT)
                return px;
            mix_at[h].key = full, mix_at[h].quick = 0, mix_plain++;
        }
        return quick_of(h, from, px);
    }
    if (!mix_at[h].key) {
        if (mix_n == MIX_KEPT)             /* (never seen: a picture needs far fewer) */
            return lit_now[band][face][key & MIX_BED ? block_place[B_WATER][0] : tex];
        mix_at[h].key = full, mix_at[h].no = (uint32_t)mix_n++, mix_at[h].from = ~from, mix_at[h].quick = 0;
    }
    uint16_t *const pix = mix_pix[mix_at[h].no];
    if (mix_at[h].from != from) {
        mix_at[h].from = from;
        mix_make(key, (uint32_t *)(void *)pix);
        if (mix_at[h].quick & 255 && quick[(mix_at[h].quick & 255) - 1].at == (int)h)
            quick[(mix_at[h].quick & 255) - 1].from = ~from;
    }
    return quick_mem ? quick_of(h, from, pix) : pix;
}

/* A picture comes back to the same few again and again: those it has asked for are looked up here first */
static DRAW_CODE const uint16_t *mix_find(uint32_t key)
{
    const uint32_t h = (key * 2654435761u) >> 25;
    _Static_assert(MIX_FRONT == 128, "as many as h can be");
    mix_last = key;
    if (hot->mix_front[h].key != key)
        hot->mix_front[h].pix = mix_seek(key), hot->mix_front[h].key = key;
    return mix_was = hot->mix_front[h].pix;
}

/* these places hold other textures now: what was mixed from them is of no use */
static void mix_forget(const uint32_t places[TEX_WORDS])
{
    for (int i = 0; i < MIX_HASH; i++)
        if (mix_at[i].key && places[(mix_at[i].key & 0xFF) >> 5] >> (mix_at[i].key & 31) & 1)
            mix_at[i].from = ~0u;
    for (int i = 0; i < RENDER_QUICK; i++)
        if (quick[i].at >= 0 && places[(mix_at[quick[i].at].key & 0xFF) >> 5] >> (mix_at[quick[i].at].key & 31) & 1)
            quick[i].at = -1;
}

static HOT_WORD uint32_t near_far;
static HOT_WORD uint32_t bed_for, bed_was;          /* the last block of water asked about, and the answer */

static void mix_start(void)                /* a new picture: room for its own */
{
    mix_last = 0, bed_for = near_far = 0xFFFFFFFFu, render_pieces = 0;
    for (int i = 0; i < MIX_FRONT; i++)
        hot->mix_front[i].key = 0;
    memset(hot->lamp_memo, 0, sizeof hot->lamp_memo);
    quick_mem = render_quick_off ? 0 : quick_room;
    if (quick_mem)
        quick_now = (quick_now + 1) & 0xFFFFFFu, quick_left = 10;
    if (mix_n > MIX_KEPT * 5 / 8 || mix_plain > MIX_KEPT * 5 / 8)
        mix_n = mix_plain = 0, memset(mix_at, 0, sizeof mix_at), quick_forget();
}

/* the texture tex of a face in this band, with done done to it */
static inline const uint16_t *mix_tex(uint32_t done, int face, int tex, int band)
{
    if (!done) {
        if (!quick_mem)
            return lit_now[band][face][tex];
        done = MIX_PLAIN;
    }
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
    const int under = blocks[idx - 1], bed = block_place[under ? under : B_GRAVEL][0];
    const int k = ((far <= CLEAR_NEAR ? SHOWS[deep] : SHOWS[deep] * (CLEAR_FAR - far) / (CLEAR_FAR - CLEAR_NEAR)) + 1) / 2;
    return k ? MIX_BED | (uint32_t)k << 8 | (uint32_t)bed : 0;
}

/* Lamplight that fades across a face instead of stopping at its edge: half of what the open cells beside the one before
 * it have more or less, a level a block. A cell without any beside one with two levels or more is a solid block: it says
 * nothing. So each face has its level, whose light it is, and one of 3 x 3 slopes (5 x 5 took five times as many textures), and what comes of it is one of the
 * textures mix_make keeps: a dot costs what it did before. The last cells asked about are kept (and lie on the chip: the
 * light itself is a megabyte). */
HOT_WORD int render_soft = 1;
#define SOFT_FAR 16                        /* blocks; past it a face is evenly lit */
static HOT_WORD uint32_t soft_far = SOFT_FAR;
static __attribute__((noinline)) uint32_t lamp_look(const Ray *r, uint32_t n, uint32_t i, int face)
{
    if (!r->lamp_any[LAMP_SLOT(i)])
        return 0;
    const uint32_t here = r->lamp[i], l = here & 15;
    if (!l)
        return 0;
    int run[2] = {0, 0};
    if (render_soft && l > 1)
        for (int k = 0; k < 4; k++) {
            const int d = k & 1 ? 1 : -1;
            const uint32_t m = k < 2 ? face == F_X ? ao_z(n, d) : ao_x(n, d) : face >= F_X ? n - (uint32_t)d : ao_z(n, d);
            if (k >= 2 && face >= F_X && (n & (WORLD_H - 1)) - (uint32_t)d >= WORLD_H)
                continue;
            const uint32_t at = LAMP_AT(m), v = r->lamp_any[LAMP_SLOT(at)] ? r->lamp[at] & 15 : 0;
            if (v)
                run[k >> 1] += d * ((int)v - (int)l);
        }
    const uint32_t slope = (uint32_t)((run[0] < 0 ? 0 : run[0] ? 4 : 2) * 5 + (run[1] < 0 ? 0 : run[1] ? 4 : 2)) ^ LAMP_EVEN;
    return l | (here >> 4 & 3) << 4 | slope << 6;
}

/* ... and what the lamplight in the open cell n before a face does to it */
static DRAW_CODE uint32_t lamp_done(const Ray *r, uint32_t n, int far, int face, int own)
{
    const uint32_t i = LAMP_AT(n), name = 1u << 26 | (uint32_t)face << 24 | i >> 7 << 11;
    uint32_t *const memo = &hot->lamp_memo[(i ^ i >> 6 ^ i >> 12 ^ (uint32_t)face * 37) & (LAMP_MEMO - 1)];
    uint32_t w = *memo;
    if (w >> 11 != (name | (i & 127) << 27) >> 11)
        *memo = w = name | (i & 127) << 27 | lamp_look(r, n, i, face);
    if (!(w & 15))
        return 0;
    const uint32_t k = ((uint32_t)(lamp_gain[w & 15] * lamp_far[far] >> 5) + 1) & ~1u;
    return k ? k << MIX_LAMP | (lamp_band[far] ? MIX_FAR : 0) | (own ? 0 : (w >> 4 & 3) << MIX_TINT) |
               ((uint32_t)far < soft_far ? (w >> 6 & 31) << MIX_SLOPE : 0) : 0;
}

/* what the light does to a face of block b at idx, far blocks off, n the open cell before it */
static inline __attribute__((always_inline)) uint32_t
light_done(const Ray *r, uint32_t n, uint32_t idx, int face, Block b, uint32_t far)
{
    uint32_t done = IN_SHADE(r, n, b) ? MIX_SHADE : 0;
    if (__builtin_expect(r->lamp != 0, 0))
        done |= lamp_done(r, n, (int)far, face, self_lit[b]);
    if (face == F_TOP && __builtin_expect(b == B_WATER, 0) && far < CLEAR_FAR && render_clear) {
        if (bed_for != (idx << 6 | far))   /* (neighbours look at the same block) */
            bed_for = idx << 6 | far, bed_was = bed_done(r->blocks, idx, (int)far);
        done = bed_was ? (done & ~(3u << MIX_TINT)) | bed_was : done;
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
        tex = block_place[b][1];
    } else if (face == F_Z) {
        hu = r->ox + fmul(dx, (fix)t), hv = ~(r->oy + fmul(dy, (fix)t));
        tex = block_place[b][1];
    } else {
        hu = r->ox + fmul(dx, (fix)t), hv = r->oz + fmul(dz, (fix)t);
        tex = block_place[b][face == F_TOP ? 0 : 2];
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
#define COL_OPEN(base, y) ((unsigned)(y) >= cols[col_place((base) >> WORLD_H_LOG)])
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
    if (r->cave ? !BARE(base, y, r->skip_water ? 0x7Fu : 0xFFu) : (unsigned)y < r->cols[col_place(base >> WORLD_H_LOG)]) {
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
                           block_place[b][face == F_TOP ? 0 : face == F_BOTTOM ? 2 : 1], band_now[t >> 16]);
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
/* A number the compiler isn't to know: kept in a register, the ARM takes it together with a shift in one
 * instruction, where it would shift first and then use the number in a second one */
#if defined __arm__
#define IN_REG(name, value) uint32_t name = (value); __asm__("" : "+r"(name))
#define ONE_COUNTER(name) __asm__("" : "+r"(name))       /* (or it makes one for every multiple of the step, in memory) */
#else
#define IN_REG(name, value) const uint32_t name = (value)
#define ONE_COUNTER(name) (void)0
#endif

/* Two pixels along a face, and on to the next two (two_texels) */
#define TWO_ON(to, tex, w, dw, line) do {                                                        \
        uint32_t i_ = (w) >> 7 & (line), j_ = (w) >> 28, p_, q_;                                 \
        (w) += (dw);                                                                             \
        ONE_COUNTER(w);                                                                          \
        p_ = *(const uint16_t *)((const char *)(tex) + i_ + j_ * 2);                             \
        i_ = (w) >> 7 & (line), j_ = (w) >> 28;                                                  \
        (w) += (dw);                                                                             \
        ONE_COUNTER(w);                                                                          \
        q_ = *(const uint16_t *)((const char *)(tex) + i_ + j_ * 2);                             \
        (to) = p_ | q_ << 16;                                                                    \
    } while (0)

/* Two pixels along a face: w: u in the top half, v in the bottom one (16ths bits of a
 * block), dw a pixel's step; line: 0x1E0 (IN_REG) */
static inline __attribute__((always_inline)) uint32_t two_texels(const uint16_t *tex, uint32_t w, uint32_t dw, uint32_t line)
{
    const uint32_t a = *(const uint16_t *)((const char *)tex + (w >> 28) * 2 + (w >> 7 & line));
    w += dw;
    const uint32_t b = *(const uint16_t *)((const char *)tex + (w >> 28) * 2 + (w >> 7 & line));
    return a | b << 16;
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
        p = q = o->tex[((o->v >> 8) & (t > rows_flat ? 0xC0 : 0xF0)) | ((o->u >> 12) & 15)] * 0x10001u;
        goto shade;
    }
    if (face & 2 && t > (uint32_t)SPLIT_NEAR(0) << 16) {
        /* far off only the upper and the lower two differ: along the face's height, and as if
         * it were square on (sideways, a pixel's step would have to be divided for) */
        const uint16_t *const tex = o->tex + ((o->u >> 12) & 15);
        /* (out here its rows repeat in twos, further on in fours (blur_at): the first of them, so fewer lines of the cache) */
        const int rows = t > rows_four ? 0xC0 : t > rows_two ? 0xE0 : 0xF0;
        const fix v = o->v & 0xFFFF;
        dv = fmul((fix)t, sp_ey) >> 8;
        const fix va = v + dv, vb = v - dv;
        p = tex[((va >> 16 ? v : va) >> 8) & rows] * 0x10001u;
        q = tex[((vb >> 16 ? v : vb) >> 8) & rows] * 0x10001u;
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
        IN_REG(low, 0xFFFF);
        const fix u = (fix)((uint32_t)o->u & low), v = (fix)((uint32_t)o->v & low);
        /* how far off the furthest of the four are, each way */
        const fix eu = (du < 0 ? -du : du) + (ru < 0 ? -ru : ru), ev = (dv < 0 ? -dv : dv) + (rv < 0 ? -rv : rv);
        if (!(((u - eu) | (u + eu) | (v - ev) | (v + ev)) >> 16)) {
            /* all on the block: u and v go together in one word (two_texels) */
            const uint32_t right = ((uint32_t)ru << 16) + (uint32_t)rv, down = ((uint32_t)du << 16) + (uint32_t)dv;
            const uint32_t left = ((uint32_t)u << 16 | (uint32_t)v) - right;
            IN_REG(line, 0x1E0);
            p = two_texels(tex, left - down, right * 2, line);
            q = two_texels(tex, left + down, right * 2, line);
        } else {
            const fix u0 = u - du, v0 = v - dv, u1 = u + du, v1 = v + dv;
            const fix ua = u0 - ru, va = v0 - rv, ub = u0 + ru, vb = v0 + rv;
            const fix uc = u1 - ru, vc = v1 - rv, ud = u1 + ru, vd = v1 + rv;
#define TEXEL(u, v) tex[((v) >> 8 & 0xF0) | (u) >> 12]
            const uint32_t m = TEXEL(u, v);
#define EDGE(u, v) (((u) | (v)) >> 16 ? m : TEXEL(u, v))
            p = EDGE(ua, va) | EDGE(ub, vb) << 16;
            q = EDGE(uc, vc) | EDGE(ud, vd) << 16;
#undef EDGE
#undef TEXEL
        }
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
        p = lighten2(p),
        q = lighten2(q);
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

#define LIVE_HIT(y, a) ((uint8_t)(1 + (y) * WAVE_TEXES + (a)))
static __attribute__((noinline)) void live_note(int i, uint32_t h)
{
    const int b = h & 0xFF, a = b == B_WATER ? 0 : b == B_GLOWWATER ? 1 : b == B_LAVA ? 2 : -1;
    if (a >= 0)
        live.row[i] = LIVE_HIT(h >> 10 & (WORLD_H - 1), a);
}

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
#define WET_IF(i) if (__builtin_expect(r->sheen, 0) && r->mirror && IS_WET(hit)) WET_NOTE(i);     \
                  if (live.row && hit < FAR_WET && (hit >> 8 & 3) == F_TOP) live_note(i, hit);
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

/* n rows of eight dots, u and v in one word (two_texels): from w on, dw a dot, down a row, and ddown more of dw; bits: the
 * corner shading, or 0. (By itself: in `square` there are not enough registers for it.) */
static __attribute__((noinline)) void square_rows(uint32_t *out, const uint16_t *tex, uint32_t w, uint32_t dw, uint32_t down, uint32_t ddown,
                                                  const uint16_t *bits, int n)
{
    IN_REG(line, 0x1E0);
    do {
        uint32_t a = w, b = w + 4 * dw;
        ONE_COUNTER(a);
        if (bits && (bits[a >> 13 & 7] | bits[b >> 13 & 7] | bits[(b + 3 * dw) >> 13 & 7])) {
            for (int k = 0; k < 4; k++) {
                const uint32_t l = bits[a >> 13 & 7] >> (a >> 28 & ~1u) & 3;
                uint32_t p;
                TWO_ON(p, tex, a, dw, line);
                if (l)
                    p = dark2(p, (int)l);
                out[k] = p;
            }
        } else {
            TWO_ON(out[0], tex, a, dw, line);
            TWO_ON(out[1], tex, a, dw, line);
            TWO_ON(out[2], tex, a, dw, line);
            TWO_ON(out[3], tex, a, dw, line);
        }
        w += down, dw += ddown, out += SCREEN_W / 2;
        ONE_COUNTER(w);
        ONE_COUNTER(dw);
    } while (--n);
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
    const int kind = block_place[blk][face == F_TOP ? 0 : flat ? 2 : 1];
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
    const int which = !one && (mask | mixed);           /* a row has to look which block it is on */
    const int wet_look = water && !r->mirror;
    int m = masks[0];
    fix wu = bu - au, wv = bv - av;                     /* a side's row, eight pixels long */
    eu -= du, ev -= dv;
    IN_REG(line, 0x1E0);
    if (!which && !wet_look) {
        /* where its corner dots look: if that is all on its blocks, so is the rest, and u and v go together in one word from row
         * to row too (two_texels) */
        fix pu, pv, eu_, ev_, qu, qv, fu, fv;              /* the first row's ends and the last's */
        uint32_t w, dw, down, ddown, wm = 0, dwm = 0, downm = 0, ddownm = 0;
#define TWO(U, V) (((uint32_t)(U) << 16) + (uint32_t)(V))
#define TWO_AT(U, V) ((uint32_t)(U) << 16 | ((uint32_t)(V) & 0xFFFF))    /* a place: no whole blocks of v, or how high it is would move u */
        if (flat) {
            pu = gu, pv = gv, eu_ = gu + 7 * gsu, ev_ = gv + 7 * gsv;
            qu = end_u, qv = end_v, fu = end_u + 7 * lsu, fv = end_v + 7 * lsv;
            w = TWO_AT(gu, gv), dw = TWO(gsu, gsv), down = TWO(gdu, gdv), ddown = TWO(gdsu, gdsv);
            wm = TWO_AT(mu, mv), dwm = TWO(msu, msv);
            downm = TWO((end_u - mu) * 85 >> 8, (end_v - mv) * 85 >> 8), ddownm = TWO((lsu - msu) * 85 >> 8, (lsv - msv) * 85 >> 8);
        } else {
            const fix lwu = wu + 7 * eu, lwv = wv + 7 * ev;
            pu = au - (wu >> 4), pv = av - (wv >> 4), eu_ = pu + 7 * (wu >> 3), ev_ = pv + 7 * (wv >> 3);
            qu = au + 7 * du - (lwu >> 4), qv = av + 7 * dv - (lwv >> 4), fu = qu + 7 * (lwu >> 3), fv = qv + 7 * (lwv >> 3);
            w = TWO_AT(pu, pv), dw = TWO(wu >> 3, wv >> 3), down = TWO(du - (eu >> 4), dv - (ev >> 4)), ddown = TWO(eu >> 3, ev >> 3);
        }
#undef TWO_AT
#undef TWO
        const uint32_t ru = (uint32_t)nu, rv = (uint32_t)nv;
        if ((uint32_t)(pu - lu) < ru && (uint32_t)(eu_ - lu) < ru && (uint32_t)(qu - lu) < ru && (uint32_t)(fu - lu) < ru &&
            (uint32_t)(pv - lv) < rv && (uint32_t)(ev_ - lv) < rv && (uint32_t)(qv - lv) < rv && (uint32_t)(fv - lv) < rv) {
            const uint16_t *const bits = m ? ao_bits[m] : 0;
            if (flat) {
                square_rows(out, tex, w, dw, down, ddown, bits, 4);
                square_rows(out + 4 * (SCREEN_W / 2), lower, wm, dwm, downm, ddownm, bits, 4);
            } else {
                square_rows(out, tex, w, dw, down, ddown, bits, 8);
            }
            if (water)                                       /* (mirror: wet_look is off) */
                wet_square(row, i);
            return 1;
        }
    }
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
            su = wu >> 3, sv = wv >> 3;
            u = au - (wu >> 4), v = av - (wv >> 4);     /* (half a pixel back) */
            au += du, av += dv, wu += eu, wv += ev;
        }
        u = into(u, lu, nu), v = into(v, lv, nv);
        uint32_t w = (uint32_t)u << 16 | (v & 0xFFFF);
        const uint32_t dw = ((uint32_t)su << 16) + (uint32_t)sv;
        if (which) {
            /* which block: the same for most rows from end to end */
            fix pu = u - lu, pv = v - lv;
            const int at = (into(pu, 0, nu) >> 16) + (into(pv, 0, nv) >> 16) * across;
            if (at != (into(pu + su * 6, 0, nu) >> 16) + (into(pv + sv * 6, 0, nv) >> 16) * across) {
                for (int k = 0; k < 4; k++, w += dw * 2, pu += su * 2, pv += sv * 2) {
                    const int in = (into(pu, 0, nu) >> 16) + (into(pv, 0, nv) >> 16) * across;
                    uint32_t p = two_texels(mixed ? each[y >> 2][in] : tex, w, dw, line);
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
        if (m) {
            const uint16_t *const bits = ao_bits[m];
            IN_REG(even, 14);
            IN_REG(three, 3);
            for (int k = 0; k < 4; k++) {
                const uint32_t col = w >> 28;
                const uint32_t l = *(const uint16_t *)((const char *)bits + (w >> 12 & even)) >> (col & ~1u) & three;
                uint32_t p = *(const uint16_t *)((const char *)tex + col * 2 + (w >> 7 & line));
                w += dw;
                p |= (uint32_t)*(const uint16_t *)((const char *)tex + (w >> 28) * 2 + (w >> 7 & line)) << 16;
                w += dw;
                if (l)
                    p = dark2(p, (int)l);
                out[k] = p;
            }
        } else {
            out[0] = two_texels(tex, w, dw, line), w += dw * 2;
            out[1] = two_texels(tex, w, dw, line), w += dw * 2;
            out[2] = two_texels(tex, w, dw, line), w += dw * 2;
            out[3] = two_texels(tex, w, dw, line);
        }
drawn:
        if (wet_look) {
            const RowRays *const at = &q->rows[row + (y >> 1)];
            if (at->sheen)
                sheen_four(out, at->refl * 0x10001u, at->sheen);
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

/* So many rows of squares are drawn at a time, before the rays between them (even; draw_squares) */
#ifndef AT_ONCE
#define AT_ONCE 6
#endif

/* The moving picture's own hot tables (Hot): they follow the others */
typedef struct {
    Post posts[AT_ONCE + 1][POSTS];
    uint32_t before[POSTS];             /* the hits of the row of posts above */
    uint8_t done[AT_ONCE + 1][POSTS];
    uint8_t far[AT_ONCE + 1][4][SCREEN_W / 2 + 4] __attribute__((aligned(4)));   /* FAR_OF every ray of a row of squares, and of the one above */
    RowNote notes[2], mid;
    RowRays rays[SCREEN_H / 2 + 1];
} HotRows;
static RowRays row_half[SCREEN_H + 8];  /* (not on the chip: a few reads a row) */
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
/* The nearest and the farthest of them by eights of dots each way, made when first asked for: whether all of a thing is
 * seen, or nothing of it, at one look. most 0: not made yet */
static struct { uint8_t least, most; } ray_tile[SCREEN_H / 8][SCREEN_W / 8];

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
/* ... and the squares that a roof close by covers all of (roofs_cover): how far off that is, in quarters of a block, and its
 * colour, about. 0: none does */
static uint8_t roof_deep[SCREEN_H / 8][SCREEN_W / 8];
static uint16_t roof_hue[SCREEN_H / 8][SCREEN_W / 8];
static int roof_squares;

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

/* is any water in the picture? (its first n words) */
static int wet_any(int n)
{
    uint32_t any = 0;
    for (int i = 0; i < n; i++)
        any |= wet[i];
    return any != 0;
}

/* After the land: the squares a roof covers have a distance of their own, so that what stands there knows whether it shows
 * as anywhere. wet: water mirrors what is over it */
static __attribute__((noinline)) void roofs_far(uint16_t *fb, int mirror)
{
    int left = 0;
    for (int g = 0; g < SCREEN_H / 8; g++)
        for (int i = 0; i < SCREEN_W / 8; i++) {
            if (!land_hid[g][i])
                continue;
            if (!roof_deep[g][i]) {
                left++;
                continue;
            }
            const uint32_t far = roof_deep[g][i] * 0x01010101u;
            for (int y = 0; y < 4; y++)
                *(uint32_t *)(void *)&ray_far[g * 4 + y][i * 4] = far;
            ray_tile[g][i].least = ray_tile[g][i].most = roof_deep[g][i], land_hid[g][i] = 0;
            for (int y = 0; y < 8 && mirror; y++)
                for (int x = 0; x < 8; x++)
                    fb[(g * 8 + y) * SCREEN_W + i * 8 + x] = roof_hue[g][i];
        }
    land_hidden = left, roof_squares = 0;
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

/* The squares between two rows of posts (done: which) */
static DRAW_CODE void squares_row(const Squares *q, int g, const Post *p, const Post *n, uint8_t *dn, uint8_t (*far)[SCREEN_W / 2 + 4])
{
    const uint8_t *const hid = land_hidden ? land_hid[g] : 0;
    row_of(q, g * 4);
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
    enum { RING = AT_ONCE + 1 };
    for (int g = 0; g <= rh / 4; g++) {
        Post *const p = posts[g % RING];
        uint8_t *const dn = done[g % RING], *const du = done[(g + AT_ONCE) % RING];
        uint8_t (*const far)[SCREEN_W / 2 + 4] = hot_rows->far[g % RING], (*const up)[SCREEN_W / 2 + 4] = hot_rows->far[(g + AT_ONCE) % RING];
        if (g < rh / 4) {
            if (!(g % AT_ONCE)) {
                /* the next rows' posts (two rows on, then the one between) and squares, all at once: their
                 * code and the other rays' don't fit in the cache together */
                const int e = g + AT_ONCE < rh / 4 ? g + AT_ONCE : rh / 4;
                for (int k = g; k < e; k += 2) {
                    cast_posts(q, k * 4 + 8, posts[(k + 2) % RING], 0, 0);
                    cast_posts(q, k * 4 + 4, posts[(k + 1) % RING], posts[k % RING], posts[(k + 2) % RING]);
                }
                for (int k = g; k < e; k++)
                    squares_row(q, k, posts[k % RING], posts[(k + 1) % RING], done[k % RING], hot_rows->far[k % RING]);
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
            rows_between(q, g * 4 - 4, du, &notes[~g & 1], &notes[g & 1], before, up, far[0]);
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
        const int wave = WAVE[row & 15], seen = row && row_sheen[row - 1];     /* (rows that mirror nothing are left out) */
        for (int w = 0; w < words; w++) {
            uint32_t m = now[w];
            if (!m)
                continue;
            for (uint32_t first = seen ? m & ~now[w - words] : m; first; first &= first - 1)
                fold[w * 32 + __builtin_ctz(first)] = (int16_t)(2 * row - 1);
            for (int i = w * 32; m; i++, m >>= 1) {
                if (!(m & 1))
                    continue;
                int from = fold[i] - row;
                const int col = clampi(i + wave, 0, rw - 1);
                if (from <= mirror_end[i])
                    from = mirror_fold[i] - row;
                from = from > row ? row : from;          /* (a shore lower than this: nothing under the picture is read) */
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
    const uint32_t inv = inverse(a);
    const fix h = over_fix(fmul(d[0], v->r[0]) + fmul(d[2], v->r[2]), a, inv, 1);
    const fix w = over_fix(fmul(d[0], v->u[0]) + fmul(d[1], v->u[1]) + fmul(d[2], v->u[2]), a, inv, 1);
    *px = SCREEN_W / 2 + pix_of(h);
    *py = SCREEN_H / 2 - pix_of(w);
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
 * inside its edge; the moon has darker patches, two pixels to each, and a phase (moon - 1: 0 full, 4 new): what of it
 * is out of the light hardly shows. */
static void sky_square(uint16_t *fb, int cx, int cy, int rad, int glow, const int col[3],
                       int glow_amount, int moon)
{
    static const uint8_t PATCH[8] = {0x00, 0x0C, 0x4C, 0x40, 0x02, 0x36, 0x30, 0x00};
    /* which of its 8 x 8 are in the light, for the phases as it wanes; they come back mirrored as it waxes */
    static const uint8_t LIT[5][8] = {{255, 255, 255, 255, 255, 255, 255, 255}, {0x7F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x7F},
                                      {15, 15, 15, 15, 15, 15, 15, 15}, {15, 7, 3, 3, 3, 3, 7, 15}, {0}};
    const int phase = moon ? moon - 1 : 0, wane = phase > 4 ? 8 - phase : phase;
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
            else {
                const int row = (y - cy + rad) * 8 / (2 * rad + 1), at = (x - cx + rad) * 8 / (2 * rad + 1);
                amount = !(LIT[wane][row] >> (phase > 4 ? 7 - at : at) & 1) ? 22 : PATCH[row] >> at & 1 ? 196 : 256;
            }
            fb[y * SCREEN_W + x] = mix565(row_sky[y], col[0] + (255 - col[0]) * pale / 64,
                                          col[1] + (255 - col[1]) * pale / 64,
                                          col[2] + (255 - col[2]) * pale / 64, amount);
        }
    }
}

int render_sky_shown;
static int moon_phase;
void render_set_moon(int phase) { moon_phase = phase & 7; }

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
    static int x2_k;
    if (x2_k != PIX_K)
        for (int i = 0; i < SCREEN_W / 8; i++) {
            const fix hx = (8 * i + 4 - SCREEN_W / 2) * PIX_K;
            x2[i] = (int16_t)(fmul(hx, hx) >> 6), x2_k = PIX_K;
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

/* A rainbow: a bow 42 degrees round the way opposite the sun, six bands of it, on dots that are still the sky's, two by
 * two. How far round one is comes from the cosine, as in sky_glow. */
static int bow;
void render_set_bow(int amount) { bow = amount; }
#define BOW_IN 790                       /* cosines in 1024ths: 39.5 degrees and 44.5 */
#define BOW_OUT 730
static __attribute__((noinline)) void draw_bow(uint16_t *fb, const View *v, const fix sun[3])
{
    static const uint8_t BAND[6][3] = {{250, 80, 70}, {255, 160, 60}, {250, 232, 90}, {70, 210, 120}, {70, 120, 250}, {150, 90, 230}};
    const fix along = -fmul(sun[0], v->f[0]) - fmul(sun[1], v->f[1]) - fmul(sun[2], v->f[2]);
    const fix right = -fmul(sun[0], v->r[0]) - fmul(sun[2], v->r[2]);
    const fix up = -fmul(sun[0], v->u[0]) - fmul(sun[1], v->u[1]) - fmul(sun[2], v->u[2]);
    for (int y = 0; y < SCREEN_H; y += 2) {
        const fix vy = (SCREEN_H / 2 - 1 - y) * PIX_K;
        if (v->f[1] + fmul(v->u[1], vy) < 0)
            break;
        uint16_t to[6];
        unsigned made = 0;
        const int y2 = fmul(vy, vy) >> 6;
        fix c = along + fmul(up, vy) + fmul(right, (1 - SCREEN_W / 2) * PIX_K), hx = (1 - SCREEN_W / 2) * PIX_K;
        const fix step = fmul(right, 2 * PIX_K);
        for (int x = 0; x < SCREEN_W; x += 2, c += step, hx += 2 * PIX_K) {
            const int at = c >> 6;
            if (at < BOW_OUT)
                continue;                /* (the way to look is never shorter than 1) */
            const int l2 = (int)(((hx >> 4) * (hx >> 4)) >> 14) + y2;
            const int q = at * (1024 - (l2 * 502 >> 10) + (l2 * l2 * 225 >> 20)) >> 10;
            if (q < BOW_OUT || q >= BOW_IN)
                continue;
            const int b = (q - BOW_OUT) / ((BOW_IN - BOW_OUT) / 6);
            if (!(made >> b & 1))
                made |= 1u << b, to[b] = mix565(row_sky[y], BAND[b][0], BAND[b][1], BAND[b][2], bow * 9);
            for (int e = 0; e < 4; e++) {
                uint16_t *const p = &fb[(y + (e >> 1)) * SCREEN_W + x + (e & 1)];
                if (*p == row_sky[y + (e >> 1)])
                    *p = to[b];
            }
        }
    }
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
    if (bow > 0 && d[1] > 0)
        draw_bow(fb, v, d);
    if (render_glow && (dc->wide | dc->close) && d[1] > -FIX_FRAC(3, 10))
        sky_glow(fb, v, dc, d);
    for (int k = 0; k < 3; k++)
        d[k] = -d[k];                                 /* the moon, opposite the sun */
    if (d[1] > -FIX_FRAC(1, 10) && to_screen(v, d, &px, &py)) {
        static const int moon[3] = {222, 226, 236};
        render_sky_shown |= disc_on_screen(px, py, 16);
        const int full = moon_phase > 4 ? moon_phase - 4 : 4 - moon_phase;      /* (4: full, 0: new) */
        sky_square(fb, px, py, 8, 16, moon, 6 + 7 * full, 1 + moon_phase);
    }
}

/* ---- what lights the night sky for a while: drawn over the finished view, on dots that are still the sky's ---- */

static View view_from(const Camera *c)
{
    see_through(c);
    const fix sy = fsin(c->yaw), cy = fcos(c->yaw), sp = fsin(c->pitch), cp = fcos(c->pitch);
    return (View){{fmul(sy, cp), sp, fmul(cy, cp)}, {cy, 0, -sy}, {-fmul(sy, sp), cp, -fmul(cy, sp)}};
}

static void sky_way(int yaw, int up, fix d[3])
{
    const fix c = fcos(up);
    d[0] = fmul(fsin(yaw), c), d[1] = fsin(up), d[2] = fmul(fcos(yaw), c);
}

int render_shooting_star(uint16_t *fb, const Camera *c, int yaw, int up, int done)
{
    const View v = view_from(c);
    fix d[3];
    int x0, y0, x1, y1, drawn = 0;
    /* it falls twenty degrees along and ten down; its tail is a third of that */
    const int from = done > 85 ? done - 85 : 0;
    sky_way(yaw + DEG(20) * from / 256, up - DEG(10) * from / 256, d);
    if (!to_screen(&v, d, &x0, &y0))
        return 0;
    sky_way(yaw + DEG(20) * done / 256, up - DEG(10) * done / 256, d);
    if (!to_screen(&v, d, &x1, &y1))
        return 0;
    const int dx = x1 - x0, dy = y1 - y0, n = 1 + (abs(dx) > abs(dy) ? abs(dx) : abs(dy)), bright = done > 200 ? (256 - done) * 256 / 56 : 256;
    for (int i = 0; i <= n; i++) {
        const int x = x0 + dx * i / n, y = y0 + dy * i / n;
        if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H && fb[y * SCREEN_W + x] == row_sky[y])
            fb[y * SCREEN_W + x] = mix565(row_sky[y], 236, 242, 255, bright * i / n), drawn++;
    }
    return drawn;
}

/* The northern lights: three curtains hanging in the north, green low down and violet above, that wander and flicker.
 * Each is strips a degree and a half wide; a strip has one colour every two rows, so most of the work is looking
 * whether two dots at a time are still the sky's. */
int render_aurora(uint16_t *fb, const Camera *c, int amount, int ms)
{
    enum { WIDE = 100, EACH = DEG(3) / 2, HIGH = 16 };
    static const uint8_t SHOWS[HIGH] = {10, 20, 26, 28, 27, 25, 23, 20, 17, 15, 12, 10, 7, 5, 3, 1};
    const View v = view_from(c);
    uint32_t col[HIGH];
    for (int h = 0; h < HIGH; h++)
        col[h] = (uint32_t)RGB(40 + h * 9, 250 - h * 12, 130 + h * 6) * 0x10001u;
    int drawn = 0;
    for (int s = 0; s < 3; s++) {
        int had = 0, hx = 0, hb = 0, ht = 0;
        for (int i = 0; i <= WIDE; i++) {
            const int yaw = (i - WIDE / 2) * EACH, off = (((yaw - c->yaw) & ANGLE_MASK) + ANGLE_STEPS / 2) & ANGLE_MASK;
            if (abs(off - ANGLE_STEPS / 2) > DEG(62)) {
                had = 0;
                continue;
            }
            const int turn = ms * (s + 2) / 90, way = i * DEG(5 + s) + s * DEG(100);
            const int low = DEG(9 + s * 9) + (int)((DEG(5) * (int64_t)fsin((way + turn) & ANGLE_MASK)) >> 16);
            const int tall = DEG(17) + (int)((DEG(5) * (int64_t)fsin((i * DEG(23) + turn * 2) & ANGLE_MASK)) >> 16);
            fix d[3];
            int x, x2, base, top;
            sky_way(yaw, low, d);
            const int one = to_screen(&v, d, &x, &base);
            sky_way(yaw, low + tall, d);
            if (!one || !to_screen(&v, d, &x2, &top)) {
                if (!one || c->pitch < 0) {
                    had = 0;
                    continue;
                }
                top = base - tall * SCREEN_W / DEG(70);
            }
            const int edge = clampi((WIDE / 2 - abs(i - WIDE / 2)) * 16, 0, 256);
            const int light = (int)(140 + (90 * (int64_t)fsin((i * DEG(31) - turn * 5 + s * DEG(70)) & ANGLE_MASK) >> 16) +
                                    (90 * (int64_t)fsin((i * DEG(4) + turn + s * DEG(140)) & ANGLE_MASK) >> 16));
            const int k = clampi(light, 0, 256) * edge / 256 * amount / 256;
            if (had && k > 12 && base > top + 4) {
                const int a = (hx < x ? hx : x) & ~1, b = ((hx > x ? hx : x) + 1) & ~1, x0 = a < 0 ? 0 : a, x3 = b > SCREEN_W ? SCREEN_W : b;
                const int y1 = (base + hb) / 2, y0 = (top + ht) / 2, step = HIGH * 65536 / (y1 - y0 > 8 ? y1 - y0 : 8);
                for (int y = (y0 < 0 ? 0 : y0) & ~1; y < y1 && y < SCREEN_H - 1; y += 2) {
                    const int h = clampi((y1 - y) * step >> 16, 0, HIGH - 1), a32 = SHOWS[h] * k >> 8;
                    if (!a32)
                        continue;
                    for (int q = y; q < y + 2; q++) {
                        const uint32_t sky = row_sky[q] * 0x10001u, to = blend2(col[h], sky, (uint32_t)a32);
                        uint32_t *p = (uint32_t *)(void *)(fb + q * SCREEN_W + x0);
                        for (int n = (x3 - x0) >> 1; n > 0; n--, p++)
                            if (*p == sky)
                                *p = to, drawn++;
                    }
                }
            }
            had = 1, hx = x, hb = base, ht = top;
        }
    }
    return drawn;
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
        const fix t = over_fix(rise, by, inverse(by), 1);    /* squares along the ray, for one of its length */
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

static RBeam beam_list[BEAMS_MOST];
static int beam_n;
void render_set_beams(const RBeam *list, int n)
{
    beam_n = n < BEAMS_MOST ? n : BEAMS_MOST;
    for (int i = 0; i < beam_n; i++)
        beam_list[i] = list[i];
}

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

/* The rows of a convex four-cornered side (in pixels, in order round it), from its top corner down its left and down its
 * right: where each begins and ends, and with `on` where in its picture that is. One walk for all that fill or cover sides,
 * so that they agree on every dot. (Small creatures are many short rows: looking for each row's ends among all four edges
 * was most of what they cost.) */
typedef struct { int x; uint32_t at; } RowEnd;
static int32_t one_part[SCREEN_W + 1];                  /* 2^31 / n */
static void parts_make(void)
{
    one_part[0] = INT32_MAX;
    for (int n = 1; n <= SCREEN_W; n++)
        one_part[n] = INT32_MAX / n;
}
static inline __attribute__((always_inline)) int high_part(int a, int32_t part) { return (int)((int64_t)(a * 2) * part >> 32); }      /* a / n */

/* 0: none of it is on the screen */
static inline __attribute__((always_inline)) int side_rows(const int *x, const int *y, const uint32_t *on, RowEnd *lo, RowEnd *hi, int *top, int *end)
{
    int t = 0, most = y[0];
    for (int i = 1; i < 4; i++)
        t = y[i] < y[t] ? i : t, most = y[i] > most ? y[i] : most;
    const int y0 = y[t] < 0 ? 0 : y[t], y1 = most >= SCREEN_H ? SCREEN_H - 1 : most;
    *top = y0, *end = y1;
    if (y1 < y0)
        return 0;
    if (y[t] == most) {                                 /* all of it on one row */
        int a = 0, b = 0;
        for (int i = 1; i < 4; i++)
            a = x[i] < x[a] ? i : a, b = x[i] > x[b] ? i : b;
        lo[y0].x = x[a], hi[y0].x = x[b], lo[y0].at = on ? on[a] : 0, hi[y0].at = on ? on[b] : 0;
        return 1;
    }
    /* which way round its corners go: on the screen the right side is a step on or a step back */
    const int turn = (x[2] - x[0]) * (y[3] - y[1]) - (x[3] - x[1]) * (y[2] - y[0]);
    for (int side = 0; side < 2; side++) {
        RowEnd *const out = side ? hi : lo;
        const int step = (turn > 0) == side ? 1 : 3;
        for (int a = t; ; ) {
            const int b = (a + step) & 3, tall = y[b] - y[a];
            if (tall > 0 && y[b] >= y0 && y[a] <= y1) {
                const int r0 = y[a] < y0 ? y0 : y[a], r1 = y[b] > y1 ? y1 : y[b];
                const int32_t part = tall <= SCREEN_W ? one_part[tall] : INT32_MAX / tall;
                const int32_t dx = high_part((x[b] - x[a]) * 65536 / 4, part) * 4;
                int32_t xf = x[a] * 65536 + dx * (r0 - y[a]);
                RowEnd *o = out + r0, *const last = out + r1;
                if (on) {
                    const int du = high_part((int)(on[b] & 0xFFFF) - (int)(on[a] & 0xFFFF), part), dv = high_part((int)(on[b] >> 16) - (int)(on[a] >> 16), part);
                    const uint32_t d = ((uint32_t)dv << 16) + (uint32_t)du;
                    uint32_t at = on[a] + d * (uint32_t)(r0 - y[a]);
                    for (; o <= last; o++, xf += dx, at += d)
                        o->x = xf >> 16, o->at = at;
                } else {
                    for (; o <= last; o++, xf += dx)
                        o->x = xf >> 16;
                }
            }
            a = b;
            if (y[a] == most)
                break;
        }
    }
    return 1;
}

/* Fill the convex quad (x[i], y[i]) (full-detail pixels, in order round it) with c. */
static void fill_quad(uint16_t *fb, const int *x, const int *y, uint16_t c)
{
    RowEnd lo[SCREEN_H], hi[SCREEN_H];
    int y0, y1;
    if (!side_rows(x, y, 0, lo, hi, &y0, &y1))
        return;
    typedef uint32_t pair __attribute__((may_alias));   /* two pixels a store */
    const uint32_t cc = c | (uint32_t)c << 16;
    for (int r = y0; r <= y1; r++) {
        int a = lo[r].x < 0 ? 0 : lo[r].x, b = hi[r].x >= SCREEN_W ? SCREEN_W - 1 : hi[r].x;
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

/* The same with a picture on it: (u[i], v[i]) in its texels (16.16) at the corners, straight across between them (these
 * are small and never far from flat on the screen). Both go in one word: v's texel in the top sv bits, u's in the top su
 * of the lower half. */
static inline __attribute__((always_inline)) void fill_map(uint16_t *fb, const int *x, const int *y, const int *u, const int *v,
                                                           const uint8_t *px, const uint16_t *col, int su, int sv, int holes)
{
    RowEnd lo[SCREEN_H], hi[SCREEN_H];
    int y0, y1;
    uint32_t on[4];
    const int mu = u[0] / 2 + u[2] / 2, mv = v[0] / 2 + v[2] / 2;
    for (int i = 0; i < 4; i++)                         /* (a hair in from its edges: no step comes out past them) */
        on[i] = (uint32_t)(v[i] - (v[i] - mv) / 48) << (16 - sv) >> 16 << 16 | (uint32_t)(u[i] - (u[i] - mu) / 48) >> su;
    if (!side_rows(x, y, on, lo, hi, &y0, &y1))
        return;
    const int top = 32 - sv, left = 16 - su;
    const uint32_t um = (1u << su) - 1;
    for (int r = y0; r <= y1; r++) {
        int from = lo[r].x, to = hi[r].x;
        const int wide = to - from;
        if (wide < 0 || to < 0 || from >= SCREEN_W)
            continue;
        uint32_t at = lo[r].at, d = 0;
        if (wide) {
            const int32_t part = wide <= SCREEN_W ? one_part[wide] : INT32_MAX / wide;
            const uint32_t far = hi[r].at;
            d = ((uint32_t)high_part((int)(far >> 16) - (int)(at >> 16), part) << 16) + (uint32_t)high_part((int)(far & 0xFFFF) - (int)(at & 0xFFFF), part);
        }
        if (from < 0)
            at += d * (uint32_t)-from, from = 0;
        to = to >= SCREEN_W ? SCREEN_W - 1 : to;
        uint16_t *p = fb + r * SCREEN_W + from, *const e = fb + r * SCREEN_W + to;
#define DOT px[(at >> top << su) | (at >> left & um)]
        if (!holes) {
            typedef uint32_t __attribute__((may_alias)) Two;
            if ((uintptr_t)p & 2)
                *p++ = col[DOT], at += d;
            for (; p < e; p += 2) {
                uint32_t both = col[DOT];
                at += d;
                both |= (uint32_t)col[DOT] << 16, at += d;
                *(Two *)(void *)p = both;
            }
            if (p == e)
                *p = col[DOT];
        } else {
            for (; p <= e; p++, at += d) {
                const int i = DOT;
                if (i)
                    *p = col[i];
            }
        }
#undef DOT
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
    const int sv = f->sv ? f->sv : 1;                    /* (one row: the first of two) */
    if (f->holes)
        fill_map(fb, x, y, u, v, f->px, col, f->su, sv, 1);
    else
        fill_map(fb, x, y, u, v, f->px, col, f->su, sv, 0);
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
    *px = SCREEN_W / 2 + pix_of(h);
    *py = SCREEN_H / 2 - pix_of(w);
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
    if (near >= 256 && !b->tint && !b->glow) {              /* (most: each part of it times one number, and one more) */
        int by[3], more[3];
        for (int q = 0; q < 3; q++)
            by[q] = (o->shade * s->light[q] >> 8) * (256 - o->f) * (q == 1 ? 259 : 263) >> (q == 1 ? 6 : 5), more[q] = s->fog[q] * o->f << 8;
        for (int i = pf->holes; i < pf->n; i++) {
            const int c = pf->pal[i];
            pal[i] = (uint16_t)(((c >> 11) * by[0] + more[0]) >> 19 << 11 | ((c >> 5 & 63) * by[1] + more[1]) >> 18 << 5 | ((c & 31) * by[2] + more[2]) >> 19);
        }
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
    see_through(cam);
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

#define TALL_FROM FIX_FRAC(23, 10)
#define TALL_TO FIX_FRAC(32, 10)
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
    /* one look per animal, along the line to its body; one as tall as a low branch (TALL_FROM) is looked for piece by piece,
     * or a leaf before its head would hide the whole of it */
    if (!n)
        return;
    fix feet = mid[0][1] - half[0][1], top = mid[0][1] + half[0][1];
    int low = 0;
    for (int i = 1; i < n; i++) {
        top = mid[i][1] + half[i][1] > top ? mid[i][1] + half[i][1] : top;
        if (mid[i][1] - half[i][1] < feet)
            feet = mid[i][1] - half[i][1], low = i;
    }
    const int tall = n > 3 && top - feet > TALL_FROM && top - feet < TALL_TO;
    const int blocked = box_hidden(w, s, tall ? box[low] : body);
    if (!blocked) {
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
        if (!blocked || tall)
            draw_box(w, s, b, tall);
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

/* more: so many of the same follow along x (along: 0) or z (2), drawn as one. clear: draw_roof
 * draws it. look: of slabs and stairs, world_joins and << 8 the sides of it that needn't be drawn (as world_buried).
 * dist: how far off its middle is; seen (shapes_look): 1 all of it, 0 nothing, -1 perhaps. A line of the data cache each */
typedef struct { int x, y, z; fix far; Block id; uint8_t more, along, clear; int8_t seen; uint32_t look; fix dist; } ShapeAt;
#define SHAPES_SEEN 320
static ShapeAt shapes_in[2][SHAPES_SEEN] __attribute__((aligned(32)));
static ShapeAt *shapes = shapes_in[0];
static const int *shape_clip;     /* where they may paint (quads_paint) */
_Static_assert(sizeof(ShapeAt) == 32, "a line of the data cache");
static int shapes_n;
static int32_t shape_target = -1;
int render_shapes_drawn;

/* how a thing looks in a frame (an item's picture, see-through where SPRITE_KEY is): the game gives it */
const uint16_t *(*render_picture)(int item);
_Static_assert(SPRITES <= SPRITE_ITEM - SPRITE, "sprites would run into the items' pictures");

/* a picture on a side: how its texels run along a and b (up), turned by quarters, and mirrored (ShapePart.turn) */
static inline void picture_lies(Side *o, int turn)
{
    static const struct { int16_t base; int8_t sa, sb; } LIES[8] = {{240, 1, -16}, {255, -16, -1}, {15, -1, 16}, {0, 16, 1},
                                                                    {255, -1, -16}, {15, 16, -1}, {0, 1, 16}, {240, -16, 1}};
    const int k = (turn >> 3 & 3) | (turn & 4);
    o->base = LIES[k].base, o->sa = LIES[k].sa, o->sb = LIES[k].sb;
}

/* a sprite in the light and the fog there; the last few kept (never one of this shape's own given up) */
static unsigned shape_now;
static const uint8_t *sprite_ink;              /* of the one last asked for: its first and last row and column with anything in them */
static const uint16_t *sprite_lit(const BoxScene *s, int spr, int shade, int f)
{
    enum { KEPT_LOG = 7, KEPT = 1 << KEPT_LOG };
    static struct { uint32_t key, air; unsigned by; uint8_t ink[4]; uint16_t px[256]; } kept[KEPT];
    const int glow = spr == SPR_TORCH || spr == SPR_FLAME || spr == SPR_LANTERN || spr == SPR_LANTERN_TOP || spr == SPR_VINE_LIT ||
                     spr == SPR_FIRE || spr == SPR_FIRE_LOG_LIT || spr == SPR_VOID_ROD || spr == SPR_FEELER_ON;
    const uint32_t light = (uint32_t)s->light[0] | (uint32_t)s->light[1] << 10 | (uint32_t)s->light[2] << 20;
    uint32_t air = light * 31u ^ (uint32_t)(s->fog[0] << 16 | s->fog[1] << 8 | s->fog[2]);
    f &= ~15;
    const int moves = spr == SPR_PORTAL || spr == SPR_GATE ? spr == SPR_PORTAL ? WAVE_SWIRL : WAVE_DRIFT : -1;
    const uint8_t *map = 0;
    uint32_t step = 0;
    if (moves >= 0 && wave_ms >= 0 && !live.on)
        step = (uint32_t)wave_step(wave_ms, moves == WAVE_SWIRL ? WAVE_SWIRL_MS : WAVE_DRIFT_MS), map = WAVE_MAPS[moves][step++], air ^= step << 26;
    const uint32_t key = 1u << 31 | (uint32_t)spr << 20 | (uint32_t)shade << 9 | (uint32_t)f;
    int at = (int)(((key ^ air * 0x9E3779u) * 2654435761u) >> (32 - KEPT_LOG));
    while (kept[at].key && (kept[at].key != key || kept[at].air != air) && kept[at].by == shape_now)
        at = (at + 1) & (KEPT - 1);
    kept[at].by = shape_now, sprite_ink = kept[at].ink;
    if (kept[at].key == key && kept[at].air == air)
        return kept[at].px;
    kept[at].key = key, kept[at].air = air;
    uint8_t *const ink = kept[at].ink;
    static uint16_t none[256];
    const uint16_t *const picture = spr < SPRITES ? SPRITE_PIXELS[spr] : render_picture ? render_picture(spr + SPRITE - SPRITE_ITEM) : none;
    ink[0] = ink[2] = 15, ink[1] = ink[3] = 0;
    for (int i = 0; i < 256; i++) {
        const uint16_t p = picture[map ? map[i] : i];
        const int c[3] = {(p >> 11) << 3, ((p >> 5) & 63) << 2, (p & 31) << 3};
        uint16_t v = p == SPRITE_KEY ? SPRITE_KEY : box_colour(s, c, glow ? 256 : shade, f, glow);
        kept[at].px[i] = v;
        if (v != SPRITE_KEY) {
            const uint8_t r = (uint8_t)(i >> 4), c = i & 15;
            ink[0] = r < ink[0] ? r : ink[0], ink[1] = r, ink[2] = c < ink[2] ? c : ink[2], ink[3] = c > ink[3] ? c : ink[3];
        }
    }
    return kept[at].px;
}

/* The sides of a part in the cell at (cx, cy, cz) from the eye that face it; returns how many. */
static int part_sides(const BoxScene *s, const ShapePart *p, const fix cell[3], int dist, int f, const fix more[3], Side *out)
{
    int n = 0;
    fix lo[3], hi[3];
    for (int i = 0; i < 3; i++)
        lo[i] = cell[i] + p->lo[i] * (FIX_ONE / 16), hi[i] = cell[i] + p->hi[i] * (FIX_ONE / 16) + more[i];   /* (its picture goes on by itself) */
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
        picture_lies(o, p->turn), o->skew = 0;
        o->px = sprite_lit(s, p->tex[1] - SPRITE, slant ? 224 : 208, f);
        if (p->turn > 3)
            return n;
        /* without the empty margins of its picture: up to a quarter less to go over */
        const fix l = o->from[0] + sprite_ink[2] * (FIX_ONE / 16), h = o->from[0] + (sprite_ink[3] + 1) * (FIX_ONE / 16);
        const fix d = o->from[1] + (15 - sprite_ink[1]) * (FIX_ONE / 16), u = o->from[1] + (16 - sprite_ink[0]) * (FIX_ONE / 16);
        o->lo[0] = l > o->lo[0] ? l : o->lo[0], o->hi[0] = h < o->hi[0] ? h : o->hi[0];
        o->lo[1] = d > o->lo[1] ? d : o->lo[1], o->hi[1] = u < o->hi[1] ? u : o->hi[1];
        return o->lo[0] < o->hi[0] && o->lo[1] < o->hi[1] ? n : 0;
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
            picture_lies(o, p->turn);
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
                              : lit_now[band_now[dist]][face][place_of[tex]];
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
    for (int k = 0; k < 3; k++) {                            /* (the corners' sums share their parts) */
        const fix *const to = k == 0 ? s->v.r : k == 1 ? s->v.u : s->v.f;
        const fix xl = fmul(lo[0], to[0]), xh = fmul(hi[0], to[0]), zl = fmul(lo[2], to[2]), zh = fmul(hi[2], to[2]);
        const fix yl = k ? fmul(lo[1], to[1]) : 0, yh = k ? fmul(hi[1], to[1]) : 0;
        const fix a = yl + zl, b = yh + zl, c = yl + zh, d = yh + zh;
        q[0][k] = xl + a, q[1][k] = xh + a, q[2][k] = xl + b, q[3][k] = xh + b;
        q[4][k] = xl + c, q[5][k] = xh + c, q[6][k] = xl + d, q[7][k] = xh + d;
    }
    for (int i = 0; i < 8; i++)
        in |= (q[i][2] >= near) << i;
    if (!in)
        return 0;
    r[0] = r[1] = 1 << 20, r[2] = r[3] = -(1 << 20);
#define SEEN(H, V, A) do {                                                                      \
        const uint32_t inv = inverse(A);                                                        \
        const int px = SCREEN_W / 2 + over_fix(H, A, inv, PIX_K), py = SCREEN_H / 2 - over_fix(V, A, inv, PIX_K); \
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

#ifdef SPLIT
/* ... and nothing is nearer than `open` along it (the land's rays went by here): from there on */
static int way_clear_from(const World *w, const BoxScene *s, const int e[3], const fix d[3], const uint32_t inv[3],
                          const int to[3], int water, fix open)
{
    const fix o[3] = {s->ex, s->ey, s->ez};
    int left = 0, p[3];
    uint32_t next[3];
    for (int i = 0; i < 3; i++) {
        const int q = FLOOR(o[i] + fmul(d[i], open));
        const int up = to[i] > e[i];
        p[i] = up ? q < e[i] ? e[i] : q > to[i] ? to[i] : q : q > e[i] ? e[i] : q < to[i] ? to[i] : q;
        left += up ? to[i] - p[i] : p[i] - to[i];
        if (p[i] == to[i]) {
            next[i] = T_INF;
            continue;
        }
        const uint64_t t = (uint64_t)(uint32_t)(up ? FIX(p[i] + 1) - o[i] : o[i] - FIX(p[i])) * inv[i] >> 16;
        next[i] = t > T_INF ? T_INF : (uint32_t)t;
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
#endif

/* One of them, and whether something can stand before it. */
typedef struct {
    const World *w;
    const BoxScene *s;
    const int *clip;
    int e[3], to[3];             /* the eye's cell and its own */
    int water, clear, lit;
    int near, past;              /* how far off its cell begins and ends, in quarters of a block (ray_far) */
    int wet;                     /* running water: what lies behind it shows through */
    int twice;                   /* close by and on the move: two rows at once (a dot is three pixels high and more) */
    int loose;                   /* far off: what hides a part of one row hides as much of the next (3: next three) */
    int32_t foot, lean;          /* a plant in the wind: its picture's bottom row this far along, in 16.16 of the picture, and its top so much more */
    int drifts;                  /* and one under water: its place in the current, 1 and up */
} Sight;

#ifdef SPLIT
static __attribute__((noinline)) int tile_make(int k, int i)
{
    typedef uint32_t __attribute__((may_alias)) Four;
    const uint8_t *at = &ray_far[k * 4][i * 4];
    uint32_t a = *(const Four *)(const void *)at, b = *(const Four *)(const void *)(at + SCREEN_W / 2);
    uint32_t c = *(const Four *)(const void *)(at + SCREEN_W), d = *(const Four *)(const void *)(at + 3 * (SCREEN_W / 2)), l, h;
    /* four of them in a word: the smaller of each four pairs, and the larger */
#define PAIR(A, B, LOW, HIGH) do {                                                               \
        const uint32_t top_ = 0x80808080u, x_ = (A) ^ (B), t_ = ((A) | top_) - ((B) & ~top_);    \
        const uint32_t ge = (((A) & x_) | (t_ & ~x_)) & top_, m_ = x_ & (ge | (ge - (ge >> 7))); \
        LOW = (A) ^ m_, HIGH = (B) ^ m_;                                                         \
    } while (0)
    PAIR(a, b, l, h);
    PAIR(c, d, a, b);
    PAIR(l, a, c, d);
    PAIR(h, b, a, d);
    PAIR(c, c >> 16, l, h);
    PAIR(d, d >> 16, a, h);
#undef PAIR
    const int l0 = (int)(l & 255), l1 = (int)(l >> 8 & 255), h0 = (int)(h & 255), h1 = (int)(h >> 8 & 255), most = h0 > h1 ? h0 : h1;
    const int left_out = land_hidden && land_hid[k][i];         /* (what was left out says nothing) */
    ray_tile[k][i].least = left_out ? 0 : (uint8_t)(l0 < l1 ? l0 : l1), ray_tile[k][i].most = left_out ? 255 : (uint8_t)(most | !most);
    return ray_tile[k][i].most;
}

/* The dots x0 .. x1 of rows y0 .. y1 (within the screen): 1: the land is `past` away or farther at all of them, 0: nearer than
 * `near` at all, -1: neither (or not known). `sees` says the same of each of them, then */
static __attribute__((noinline)) int tiles_see(int x0, int y0, int x1, int y1, int near, int past)
{
    int may = 3;                                        /* 1: all seen, 2: none */
    y0 = y0 > 2 ? y0 - 2 : 0, y1 = y1 < SCREEN_H - 3 ? y1 + 2 : SCREEN_H - 1;       /* (a dot looks at two rows of rays) */
    for (int k = y0 >> 3; k <= y1 >> 3; k++)
        for (int i = x0 >> 3; i <= x1 >> 3; i++) {
            const int most = ray_tile[k][i].most ? ray_tile[k][i].most : tile_make(k, i);
            may &= (ray_tile[k][i].least >= past ? 1 : 0) | (most < near ? 2 : 0);
            if (!may)
                return -1;
        }
    return may & 1;
}
#endif

static int sees(const Sight *g, int x, int y)
{
    const View *v = &g->s->v;
#ifdef SPLIT
    int far = -1, too = -1;
    /* The rays that went by here: this pixel's, and the next one up or down, whichever is
     * nearer. Where they don't agree, at an edge or on ground seen flat, it is looked at (where the land was left out too). */
    const int row = y >> 1, by = y & 1 ? (row < SCREEN_H / 2 - 1 ? row + 1 : row) : (row > 0 ? row - 1 : 0);
    if (g->past && !(land_hidden && (land_hid[row >> 2][x >> 3] | land_hid[by >> 2][x >> 3]))) {
        far = ray_far[row][x >> 1], too = ray_far[by][x >> 1];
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
#ifdef SPLIT
    /* Mostly the land behind a plant is the ground it stands on, in its own cell: not as far as that one ends, but farther than
     * where this dot's way comes into it. The same question once more, with that (a way goes one block ahead for each of t). */
    if (far >= 0) {
        uint32_t in = 0;
        for (int i = 0; i < 3; i++)
            if (g->to[i] != g->e[i]) {
                const fix o = i == 0 ? g->s->ex : i == 1 ? g->s->ey : g->s->ez;
                const uint32_t gap = (uint32_t)(g->to[i] > g->e[i] ? FIX(g->to[i]) - o : o - FIX(g->to[i] + 1));
                const uint32_t t = (uint32_t)((uint64_t)gap * inv[i] >> 30);
                in = t > in ? t : in;
            }
        if (far > (int)in && too > (int)in)
            return 1;
        if (far < (int)in && too < (int)in)
            return 0;
        far = (far < too ? far : too) - 1;              /* (nothing before that, by a quarter of a block to be sure) */
        if (far > 8)
            return way_clear_from(g->w, g->s, g->e, d, inv, g->to, g->water, far << 14);
    }
#endif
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
        x += FIX_ONE / 2 - 1;
        const fix last = x + slope * (e1 - 1 - e0);
        int16_t *l = from + e0, *r = to + e0;
        const int16_t *const end = from + e1;
        if (((x < last ? x : last) >> 16) >= clip[0] && ((x < last ? last : x) >> 16) <= clip[2] + 1)
            for (; l < end; l++, r++, x += slope) {         /* (mostly: nothing of it off the screen) */
                const int at = x >> 16, a_ = *l, b_ = *r;
                if (at < a_)
                    *l = (int16_t)at;
                if (at > b_)
                    *r = (int16_t)at;
            }
        else
            for (; l < end; l++, r++, x += slope) {
                const int at = clampi(x >> 16, clip[0], clip[2] + 1);
                *l = at < *l ? (int16_t)at : *l, *r = at > *r ? (int16_t)at : *r;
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
    const fix *const r = s->v.r, *const up = s->v.u, *const f = s->v.f;
    if (!o->skew && o->axis > 2) {                     /* (a plant's: a across, b up, and its corners' sums share their parts) */
        const int turned = o->axis != 3;
        for (int i = 0; i < 2; i++) {
            const fix x = i ? o->hi[0] : o->lo[0], z = turned ? o->c - x : x - o->c;
            q[i][0] = q[3 - i][0] = fmul(x, r[0]) + fmul(z, r[2]);
            q[i][1] = q[3 - i][1] = fmul(x, up[0]) + fmul(z, up[2]);
            q[i][2] = q[3 - i][2] = fmul(x, f[0]) + fmul(z, f[2]);
        }
        const fix ul = fmul(o->lo[1], up[1]), uh = fmul(o->hi[1], up[1]), fl = fmul(o->lo[1], f[1]), fh = fmul(o->hi[1], f[1]);
        q[0][1] += ul, q[1][1] += ul, q[2][1] += uh, q[3][1] += uh, q[0][2] += fl, q[1][2] += fl, q[2][2] += fh, q[3][2] += fh;
    } else for (int i = 0; i < 4; i++) {
        fix at[3];
        const fix a = i == 1 || i == 2 ? o->hi[0] : o->lo[0], b = i >= 2 ? o->hi[1] : o->lo[1];
        if (o->axis == 5)
            at[0] = a, at[1] = o->skew[i], at[2] = b;
        else if (o->axis < 3)
            at[o->axis] = o->c, at[o->a] = a, at[o->b] = o->skew ? o->skew[i] : b;
        else
            at[0] = a, at[1] = b, at[2] = o->axis == 3 ? a - o->c : o->c - a;
        q[i][0] = fmul(at[0], r[0]) + fmul(at[2], r[2]);
        q[i][1] = fmul(at[0], up[0]) + fmul(at[1], up[1]) + fmul(at[2], up[2]);
        q[i][2] = fmul(at[0], f[0]) + fmul(at[1], f[1]) + fmul(at[2], f[2]);
    }
    int n = 0;
#define ON_SCREEN(H, V, A) do {                                                                  \
        const uint32_t inv = inverse(A);                                                         \
        const fix h = (fix)((int64_t)(H) * inv >> 16), u = (fix)((int64_t)(V) * inv >> 16);      \
        out[n].x = FIX(SCREEN_W / 2) + (fix)((int64_t)h * pix_over >> 16); \
        out[n++].y = FIX(SCREEN_H / 2) - (fix)((int64_t)u * pix_over >> 16); \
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

/* The same close by, where a dot of the picture is some pixels wide: four that show one dot (the first and the last do, and
 * the steps are small) are looked up once, and passed over at once where it is empty. two: the row below as well. */
static inline __attribute__((always_inline)) void span_dots(uint16_t *out, const uint16_t *px, uint32_t w, uint32_t dw, int n, const int two)
{
    const uint32_t dw3 = 3 * dw;
#define TEXEL px[(w >> 8 & 0xF0) | w >> 28]
#define PUT(I) (out[I] = q, two ? (void)(out[(I) + SCREEN_W] = q) : (void)0)
    while (n > 0) {
        const uint16_t q = TEXEL;
        if (n < 4 || (w ^ (w + dw3)) & 0xF000F000u) {
            if (q != SPRITE_KEY)
                PUT(0);
            out++, w += dw, n--;
            continue;
        }
        const uint32_t at = w;
        if (q == SPRITE_KEY)
            do
                out += 4, w += dw3 + dw, n -= 4;
            while (n >= 4 && !((at ^ (w + dw3)) & 0xF000F000u));
        else
            do
                PUT(0), PUT(1), PUT(2), PUT(3), out += 4, w += dw3 + dw, n -= 4;
            while (n >= 4 && !((at ^ (w + dw3)) & 0xF000F000u));
    }
#undef PUT
#undef TEXEL
}
static __attribute__((noinline)) void span_near(uint16_t *out, const uint16_t *px, uint32_t w, uint32_t dw, int n)
{
    span_dots(out, px, w, dw, n, 0);
}
static __attribute__((noinline)) void span_twice(uint16_t *out, const uint16_t *px, uint32_t r, uint32_t c, int32_t dr, int32_t dc, int n)
{
    span_dots(out, px, c << 16 | (r & 0xFFFF), ((uint32_t)dc << 16) + (uint32_t)dr, n, 1);
}

/* n pixels of a picture (16 x 16) from its row r and column c on, both 16.16 of all of it */
static __attribute__((noinline)) void span_fill(uint16_t *out, const uint16_t *px, uint32_t r, uint32_t c, int32_t dr, int32_t dc,
                             int n, int keyed)
{
    /* (both in one word, the column on top: the row stays within its half) */
    uint32_t w = c << 16 | (r & 0xFFFF);
    const uint32_t dw = ((uint32_t)dc << 16) + (uint32_t)dr;
#define TEXEL px[(w >> 8 & 0xF0) | w >> 28]
    if (!keyed) {
        typedef uint32_t __attribute__((may_alias)) Two;
        if (n > 0 && (uintptr_t)out & 2)
            *out++ = TEXEL, w += dw, n--;
        IN_REG(line, 0x1E0);
        for (; n > 7; n -= 8, out += 8) {
            Two *const to = (Two *)(void *)out;
            TWO_ON(to[0], px, w, dw, line);
            TWO_ON(to[1], px, w, dw, line);
            TWO_ON(to[2], px, w, dw, line);
            TWO_ON(to[3], px, w, dw, line);
        }
        for (; n > 1; n -= 2, out += 2)
            TWO_ON(*(Two *)(void *)out, px, w, dw, line);
        if (n > 0)
            *out = TEXEL;
    } else if (dr < 1024 && dr > -1024 && dc < 1024 && dc > -1024)
        span_near(out, px, w, dw, n);
    else
        for (; n > 0; n--, out++, w += dw) {
            const uint16_t q = TEXEL;
            if (q != SPRITE_KEY)
                *out = q;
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

/* The dots px shows from now on: which LiveFrom, or -1. part: eighths of it seen */
static int live_from(const uint16_t *px, int kind, int every, int part)
{
    for (int i = 0; i < live.froms; i++)
        if (live.from[i].px == px && live.from[i].part == part)
            return i;
    if (live.froms == LIVE_FROM)
        return -1;
    LiveFrom *const f = &live.from[live.froms];
    f->px = px, f->kind = (uint8_t)kind, f->every = (uint16_t)every, f->part = (uint8_t)part, f->step = WAVE_NONE;
    memcpy(f->base, px, sizeof f->base);
    return live.froms++;
}

static void live_put(uint32_t dot, int texel, int from, uint16_t c)
{
    if (live.n < LIVE_DOTS)
        live.dot[live.n] = dot | (uint32_t)texel << 17 | (uint32_t)from << 25, live.was[live.n++] = c;
}

/* the liquids' tops, from what fill_row noted: all rows of the picture, its mirrors in it already, nothing yet over it */
static void live_tops(const uint16_t *fb, const Ray *r, const Camera *cam, fix fx, fix fy, fix fz, fix rx, fix rz, fix ux, fix uy, fix uz)
{
    const fix hx = -(SCREEN_W / 2) * PIX_K + PIX_K / 2;
    for (int row = 0; row < SCREEN_H; row++) {
        const uint8_t *const h = live.hit + row * SCREEN_W;
        const fix vy = (SCREEN_H / 2 - row) * PIX_K - PIX_K / 2, dy = fy + fmul(uy, vy);
        if (dy >= 0)
            continue;
        const fix dx = fx + fmul(ux, vy) + fmul(rx, hx), dz = fz + fmul(uz, vy) + fmul(rz, hx);
        int had = 0, from[9], tex = 0, far = 0, wet_far = 0;
        uint32_t t = 0, cell = 0, bed = 0;
        for (int i = 0; i < SCREEN_W; i++) {
            if (!h[i])
                continue;
            if (h[i] != had) {             /* (a row looks level: the same height is as far off all along it) */
                had = h[i], tex = (had - 1) % WAVE_TEXES;
                const fix down = cam->y - FIX((had - 1) / WAVE_TEXES + 1);
                t = down > 0 ? (uint32_t)(((uint64_t)(uint32_t)down * inverse(dy)) >> 16) : 0xFFFFFFFFu;
                far = (int)(t >> 16), wet_far = tex == 0 && far < CLEAR_FAR && render_clear && !r->dark;
                memset(from, -1, sizeof from), cell = 0;
            }
            if (t >= (uint32_t)LIVE_FAR << 16)
                continue;
            const fix x = cam->x + (fix)((int64_t)(dx + i * fmul(rx, PIX_K)) * t >> 16), z = cam->z + (fix)((int64_t)(dz + i * fmul(rz, PIX_K)) * t >> 16);
            if (wet_far) {                 /* how much of it is its bed */
                const uint32_t c = WIDX(FLOOR(x), (had - 1) / WAVE_TEXES, FLOOR(z));
                if (c != cell)
                    cell = c, bed = bed_done(r->blocks, c, far) >> 8 & 15;
            }
            const int part = clampi((int)((16 - bed) * (32u - (tex ? 0 : row_sheen[row])) + 32) >> 6, 0, 8);
            if (!part)
                continue;
            if (from[part] < 0)
                from[part] = live_from(lit_now[band_now[far]][F_TOP][own_place[WAVE_TEX[tex]]], WAVE_KIND[tex][F_TOP], WAVE_MS[tex][0], part);
            if (from[part] >= 0)
                live_put((uint32_t)(row * SCREEN_W + i), (z >> 12 & 15) << 4 | (x >> 12 & 15), from[part], fb[row * SCREEN_W + i]);
        }
    }
}

/* a run of running water's or a portal's dots, just drawn (as span_fill was told) */
static __attribute__((noinline)) void live_span(const uint16_t *fb, const uint16_t *out, uint32_t r, uint32_t c, int32_t dr, int32_t dc, int n, int from)
{
    uint32_t w = c << 16 | (r & 0xFFFF);
    const uint32_t dw = ((uint32_t)dc << 16) + (uint32_t)dr;
    for (int i = 0; i < n && from >= 0; i++, w += dw)
        live_put((uint32_t)(out - fb) + (uint32_t)i, (int)((w >> 8 & 0xF0) | w >> 28), from, out[i]);
}

/* the picture is done: what something was drawn over is out */
static void live_done(const uint16_t *fb)
{
    int n = 0;
    memset(live.hit, 0, SCREEN_W * SCREEN_H);
    for (int i = live.n - 1; i >= 0; i--) {        /* (of two for one dot, the one drawn last) */
        const uint32_t at = live.dot[i] & 0x1FFFF;
        if (live.hit[at] || fb[at] != live.was[i])
            live.dot[i] = ~0u;
        else
            live.hit[at] = 1;
    }
    for (int i = 0; i < live.n; i++)
        if (live.dot[i] != ~0u)
            live.dot[n] = live.dot[i], live.was[n++] = live.was[i];
    live.n = n < LIVE_LEAST ? 0 : n;
    live.on = 0, live.row = 0;
}

int render_live_dots(void) { return live.n; }

/* room for it; 0, or -1: still pictures stand still then */
static int live_room(void)
{
    if (!live.hit)
        live.hit = malloc(SCREEN_W * SCREEN_H);
    if (!live.dot)
        live.dot = malloc(LIVE_DOTS * sizeof *live.dot);
    if (!live.was)
        live.was = malloc(LIVE_DOTS * sizeof *live.was);
    if (!live.from)
        live.from = malloc(LIVE_FROM * sizeof *live.from);
    return live.hit && live.dot && live.was && live.from ? 0 : -1;
}

/* the steps that show at this time, as one number (0: nothing moves in it) */
uint32_t render_live_key(void)
{
    uint32_t h = 0;
    for (int i = 0; i < live.froms && live.n && wave_ms >= 0; i++)
        h = h * 31u + 1u + (uint32_t)wave_step(wave_ms, live.from[i].every);
    return h;
}

#define LIVE_FIELDS 0x07E0F81Fu            /* two of a colour's channels below, one above: room between them */
#define LIVE_ZERO (64u << 21 | 32u << 11 | 32u)
void render_live_beat(uint16_t *fb)
{
    uint8_t moved[LIVE_FROM];
    int any = 0;
    for (int i = 0; i < live.froms && live.n && wave_ms >= 0; i++) {
        LiveFrom *const f = &live.from[i];
        const int step = wave_step(wave_ms, f->every);
        any |= moved[i] = step != f->step;
        if (!moved[i])
            continue;
        f->step = (uint8_t)step;
        const uint8_t *const map = WAVE_MAPS[f->kind][step];
        for (int k = 0; k < TEX_SIZE * TEX_SIZE; k++) {
            const int a = f->base[k], c = f->base[map[k]], b = a == SPRITE_KEY || c == SPRITE_KEY ? a : c;      /* (a hole stays where it is) */
            const int dr = ((b >> 11) - (a >> 11)) * f->part / 8, dg = ((b >> 5 & 63) - (a >> 5 & 63)) * f->part / 8, db = ((b & 31) - (a & 31)) * f->part / 8;
            f->by[k] = (uint32_t)(dg + 64) << 21 | (uint32_t)(dr + 32) << 11 | (uint32_t)(db + 32);
        }
    }
    for (int i = 0; i < live.n && any; i++) {
        const uint32_t d = live.dot[i];
        if (!moved[d >> 25])
            continue;
        const uint32_t p = live.was[i];
        uint32_t v = ((p | p << 16) & LIVE_FIELDS) + live.from[d >> 25].by[d >> 17 & 255];
        if (__builtin_expect((v & (LIVE_ZERO | LIVE_ZERO << 1)) != LIVE_ZERO, 0)) {          /* past black or white somewhere */
            const int g = clampi((int)(v >> 21 & 255) - 64, 0, 63), q = clampi((int)(v >> 11 & 127) - 32, 0, 31), b = clampi((int)(v & 127) - 32, 0, 31);
            v = (uint32_t)g << 21 | (uint32_t)q << 11 | (uint32_t)b;
        }
        v &= LIVE_FIELDS;
        fb[d & 0x1FFFF] = (uint16_t)(v | v >> 16);
    }
}

/* ---- plants in the wind (3.0) ----
 * A plant's sheet is drawn row by row; in the wind each row starts a little further along its picture, the more the higher
 * it is. What leaves the picture on one side comes in on the other: with leaves so thin nobody sees it, and nothing is drawn
 * outside the plant's own cell. The wind goes over the land in waves (wind_at), so that neighbours lean one after the other. */
int render_wind = 1;
static int wind_ms = -1, wind_now, wind_held_ms = -1, wind_held;      /* held: what the last picture on the move showed */
#define WIND_FAR FIX(8)

void render_set_wind(int ms, int wind) { wind_ms = render_wind ? ms : -1, wind_now = wind; }

/* how far the wind leans what grows at (x, z), in 256ths of its most */
static int wind_at(int x, int z)
{
    const uint32_t t = (uint32_t)wind_held_ms;
    const int gust = fsin((int)(t * 7 / 8 + (uint32_t)(x * 260 + z * 170)) & ANGLE_MASK), shiver = fsin((int)(t * 3 + (uint32_t)(x * 1130 - z * 790)) & ANGLE_MASK);
    return (gust + gust / 4 + shiver / 3) >> 8;
}

static int bends(Block b)
{
    return (shape_plant(b) && b != S_PLANT + PLANT_TOAD_BROWN && b != S_PLANT + PLANT_TOAD_RED && b != S_PLANT + PLANT_DEAD) || shape_wild(b) ||
           shape_wheat(b) || shape_crop(b) || shape_sapling(b) || b == B_WHEAT || (shape_sea(b) && b < S_CORAL);
}

/* how plant a stands now */
static void bend(Sight *g, const ShapeAt *a, fix dist)
{
    g->foot = g->lean = g->drifts = 0;
    if (wind_held_ms < 0 || dist >= WIND_FAR || !bends(a->id))
        return;
    const int near = dist < FIX(6) ? 256 : (int)((WIND_FAR - dist) >> 9);
    if (shape_sea(a->id)) {
        g->drifts = 1 + (int)(((uint32_t)wind_held_ms / 2 + (uint32_t)(a->x * 700 + a->z * 430 + a->y * 900)) & ANGLE_MASK), g->lean = near * 24;
        return;
    }
    /* two texels at its top in a strong wind, half as much in a mild one */
    const int most = wind_at(a->x, a->z) * (70 + wind_held * 186 / 256) / 256 * near / 256 * 32;
    g->lean = a->id >= S_WILD + WILD_TALL && shape_wild(a->id) ? most * 3 / 4 : most;
    g->foot = a->id == S_WILD + WILD_TALL_TOP ? most * 3 / 4 : 0;
}

/* and how far along the row of the picture starts that is r (0 .. 65535) from its top */
static inline int32_t bent(const Sight *g, uint32_t r)
{
    const int32_t up = 0x10000 - (int32_t)(r & 0xFFFF);
    return g->drifts ? (fsin((g->drifts + (up * 900 >> 16)) & ANGLE_MASK) >> 8) * g->lean >> 8 : g->foot + (int32_t)((int64_t)g->lean * up >> 16);
}

/* the picture of a side of what you aim at (the last one kept: all of a fence has the same; sides_paint starts afresh) */
static const uint16_t *aimed_of;
static __attribute__((noinline)) const uint16_t *aimed_px(const uint16_t *px)
{
    static uint16_t own[TEX_SIZE * TEX_SIZE];
    for (int i = 0; i < TEX_SIZE * TEX_SIZE && aimed_of != px; i++)
        own[i] = px[i] == SPRITE_KEY ? SPRITE_KEY : lighten(px[i]);
    aimed_of = px;
    return own;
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
    /* the picture's rows and columns along a and b, either way round */
    const int across = o->sa == 1 || o->sa == -1;             /* its columns run along a */
    const uint32_t flip_a = o->sa < 0 ? ~0u : 0, flip_b = o->sb < 0 ? ~0u : 0;
    const uint16_t *const px = g->lit ? aimed_px(o->px) : o->px;
    const int keyed = o->keyed || g->lit, level = o->axis == 1;
    /* The ray at pixel (X, Y) meets it c * (its way along a, along b) / (its way across) from the eye: each grows evenly along
     * a row and from row to row (4.28; at dot 0 of row 0, half a dot in) */
#define ACROSS(V) (o->axis == 5 ? V[1] + fmul(V[0], o->sx) + fmul(V[2], o->sz) : o->axis < 3 ? V[o->axis] : o->axis == 3 ? V[0] - V[2] : V[0] + V[2])
#define WAY(AT, X, Y, F, U, R)                                                                   \
    const int32_t X = (R) * PIX_K >> 4, Y = -((U) * PIX_K >> 4);                                 \
    const int32_t AT = (F) * 4096 - X * (SCREEN_W / 2) + X / 2 - Y * (SCREEN_H / 2) + Y / 2;
    const fix flat_r[3] = {v->r[0], 0, v->r[2]};
    WAY(n0, nx, ny, ACROSS(v->f), ACROSS(v->u), ACROSS(flat_r))
    WAY(ma, max_, may_, v->f[o->a], v->u[o->a], flat_r[o->a])
    WAY(mb, mbx, mby, v->f[o->b], v->u[o->b], flat_r[o->b])
#undef WAY
#undef ACROSS
    int32_t rn = 0, ra = 0, rb = 0;                           /* ... at dot 0 of this row */
#define TO_ROW(Y) (rn = n0 + ny * (Y), ra = ma + may_ * (Y), rb = mb + mby * (Y))
#define DEN(X) ((rn + nx * (X)) >> 12)
#define MEET(X, T, PA, PB) do {                                                                  \
        const uint32_t t = (T);                                                                  \
        PA = (fix)((int64_t)(ra + max_ * (X)) * t >> 28), PB = (fix)((int64_t)(rb + mbx * (X)) * t >> 28); \
    } while (0)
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
    const int leans = g->lean && across && o->b == 1, x_mid = (xl + xr) / 2;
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
        const int twice = g->twice && o->keyed && !(y & 1) && y + 1 < y1 && from[y + 1] - x0 + 1u <= 2 && to[y + 1] - x1 + 1u <= 2;
        y += twice;
        if (even) {
            /* both ends within the side, if need be by moving the row's picture a little */
            const int k = x1 - x0 - 1;
            fix pa = a0 + ax * x0 + ay * y, pb = b0 + bx * x0 + by * y;     /* (of two rows the second) */
            fix l = ax < 0 ? pa + ax * k : pa, h = ax < 0 ? pa : pa + ax * k;
            pa += h >= o->hi[0] ? o->hi[0] - 1 - h : l < o->lo[0] ? o->lo[0] - l : 0;
            l = bx < 0 ? pb + bx * k : pb, h = bx < 0 ? pb : pb + bx * k;
            pb += h >= o->hi[1] ? o->hi[1] - 1 - h : l < o->lo[1] ? o->lo[1] - l : 0;
            const uint32_t ua = (uint32_t)(pa - o->from[0]) ^ flip_a, ub = (uint32_t)(pb - o->from[1]) ^ flip_b;
            r0 = across ? ub : ua, c0 = across ? ua : ub;
            if (leans)
                c0 += (uint32_t)bent(g, (uint32_t)(clampi(b0 + bx * x_mid + by * y, o->lo[1], o->hi[1] - 1) - o->from[1]) ^ flip_b);
            if (twice)
                span_twice(out, px, r0, c0, along_r, along_c, k + 1);
            else
                span_fill(out, px, r0, c0, along_r, along_c, k + 1, keyed);
            if (live.on && live.next >= 0)
                for (int i = 0; i <= twice; i++)
                    live_span(fb, out + i * SCREEN_W, r0, c0, along_r, along_c, k + 1, live.next);
            continue;
        }
        TO_ROW(y);
        int32_t aside = 0;
        if (leans) {                                          /* (by its height in the middle of the row: the same whatever part is drawn) */
            fix pa, pb;
            MEET(x_mid, (uint32_t)((uint64_t)c * inverse(DEN(x_mid)) >> 16), pa, pb);
            (void)pa, aside = bent(g, (uint32_t)(clampi(pb, o->lo[1], o->hi[1] - 1) - o->from[1]) ^ flip_b);
        }
        const uint32_t flat = level ? (uint32_t)((uint64_t)c * inverse(rn >> 12) >> 16) : 0;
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
        int step = x1 - x0;
        if (step > SPAN && !level) {                          /* (it hardly gets farther along the row: in one go) */
            const int32_t here = rn + nx * x0, by = nx * step, d = here < 0 ? -here : here, turn = by < 0 ? -by : by;
            step = turn < d >> 5 ? step : turn < d >> 3 ? 2 * SPAN : SPAN;
        }
        for (int x = x0; x < x1;) {
            int k = x1 - 1 - x;                               /* on to the last pixel, or a step further */
            int32_t dr = 0, dc = 0;
            r1 = r0, c1 = c0;
            if (k > step)
                k = step;
            if (k > 0) {
                LOOK(x + k, r1, c1);
                if (k == SPAN)
                    dr = (int32_t)(r1 - r0) / SPAN, dc = (int32_t)(c1 - c0) / SPAN;
                else {                                        /* (a division takes this processor long) */
                    const int32_t part = (int32_t)inverse(FIX(k));
                    dr = (int32_t)((int64_t)(int32_t)(r1 - r0) * part >> 16), dc = (int32_t)((int64_t)(int32_t)(c1 - c0) * part >> 16);
                }
            }
            x += k;
            if (x == x1 - 1)
                k++, x++;                                     /* and that one too */
            if (twice)
                span_twice(out, px, r0, c0 + (uint32_t)aside, dr, dc, k);
            else
                span_fill(out, px, r0, c0 + (uint32_t)aside, dr, dc, k, keyed);
            if (live.on && live.next >= 0)
                for (int i = 0; i <= twice; i++)
                    live_span(fb, out + i * SCREEN_W, r0, c0, dr, dc, k, live.next);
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

#ifdef SPLIT
/* is the land t away (in quarters of a block) or farther at all of a .. b of two rows of rays? Four of them at once, and some
 * beside them: a no may be wrong */
typedef uint32_t __attribute__((may_alias)) Four;
static inline int all_past(const uint8_t *far, const uint8_t *too, int a, int b, int t)
{
    const uint32_t top = 0x80808080u, least = (uint32_t)(t & 127) * 0x01010101u;
    if (t > 255)
        return 0;
    for (int i = a & ~3; i <= b; i += 4) {
        const uint32_t p = *(const Four *)(const void *)(far + i), q = *(const Four *)(const void *)(too + i);
        const uint32_t lp = (p | top) - least, lq = (q | top) - least;      /* the top bit: its other seven are enough */
        if (((t & 128 ? lp & p & lq & q : (lp | p) & (lq | q)) & top) != top)
            return 0;
    }
    return 1;
}

/* one row of dots of draw_roof, and what of it is looked at one by one */
typedef struct {
    const Sight *g;
    const uint8_t *far, *too, *hid, *hid_too;           /* how far the land is, here and in the next row; what of it was left out */
    fix row[3];
    const uint16_t *px;
    uint16_t *out;                                      /* dot 0 of the row */
    int along, more, any;
} RoofRow;

static __attribute__((noinline)) int roof_look_at(const RoofRow *q, int x, uint32_t t)
{
    const Sight *const g = q->g;
    const fix *const r = g->s->v.r, hx = (x - SCREEN_W / 2) * PIX_K + PIX_K / 2;
    const fix d[3] = {q->row[0] + fmul(r[0], hx), q->row[1], q->row[2] + fmul(r[2], hx)};
    const uint32_t inv[3] = {inverse(d[0]), inverse(d[1]), inverse(d[2])};
    int cell[3] = {g->to[0], g->to[1], g->to[2]};
    if (q->more)                                        /* (which one of the row it is) */
        cell[q->along] = clampi(FLOOR((q->along ? g->s->ez : g->s->ex) + (fix)((int64_t)d[q->along] * t >> 16)), cell[q->along], cell[q->along] + q->more);
    return way_clear(g->w, g->s, g->e, d, inv, cell, g->water);
}

/* m dots from x on, some of them perhaps hidden */
static __attribute__((noinline)) void roof_part(RoofRow *q, int x, int m, uint32_t t, int32_t dt, uint32_t r, uint32_t c, int32_t dr, int32_t dc)
{
    int seen = -1;
    for (int i = 0; i < m; i += 2 - ((x + i) & 1)) {
        const int at = (x + i) >> 1, by = (int)((t + (uint32_t)(i * dt)) >> 14);
        int see = q->far[at] >= by;
        if ((q->too[at] >= by) != see || (q->hid && (q->hid[at >> 2] | q->hid_too[at >> 2])))
            see = roof_look_at(q, x + i, t + (uint32_t)(i * dt));
        if (see) {
            seen = seen < 0 ? i : seen;
        } else if (seen >= 0) {
            span_fill(q->out + x + seen, q->px, r + (uint32_t)(seen * dr), c + (uint32_t)(seen * dc), dr, dc, i - seen, 0);
            q->any = 1, seen = -1;
        }
    }
    if (seen >= 0)
        span_fill(q->out + x + seen, q->px, r + (uint32_t)(seen * dr), c + (uint32_t)(seen * dc), dr, dc, m - seen, 0), q->any = 1;
}

/* draw_roof's rows for a side seen so nearly edge on that only its own dots will do: worked out for each row */
static __attribute__((noinline)) int roof_edge_on(uint16_t *fb, const Sight *g, const Side *o, int along, int more, const int16_t *from, const int16_t *to, int y0, int y1)
{
    const View *const v = &g->s->v;
    const uint32_t c = (uint32_t)(o->c < 0 ? -o->c : o->c);
    const int across = o->sa == 1 || o->sa == -1, level = o->axis == 1, la = o->a;
    const uint32_t flip_a = o->sa < 0 ? ~0u : 0, flip_b = o->sb < 0 ? ~0u : 0;
    /* where a ray meets it is c * (its way along a, along b) / (its way across), each growing evenly along a row: in 4.28 */
    const int32_t step_n = level ? 0 : v->r[o->axis] * PIX_K >> 4, step_a = v->r[la] * PIX_K >> 4, step_b = level ? v->r[2] * PIX_K >> 4 : 0;
    RoofRow q = {.g = g, .px = o->px, .along = along, .more = more};
#define LOOK(X, T, ROW, COL) do {                                                                \
        T = level ? flat : (uint32_t)((uint64_t)c * inverse((at_n + step_n * (X)) >> 12) >> 16); \
        const fix pa = (fix)((int64_t)((at_a + step_a * (X)) >> 12) * (T) >> 16), pb = (fix)((int64_t)((at_b + step_b * (X)) >> 12) * (T) >> 16); \
        const uint32_t ua = (uint32_t)((pa < o->lo[0] ? o->lo[0] : pa >= o->hi[0] ? o->hi[0] - 1 : pa) - o->from[0]) ^ flip_a; \
        const uint32_t ub = (uint32_t)((pb < o->lo[1] ? o->lo[1] : pb >= o->hi[1] ? o->hi[1] - 1 : pb) - o->from[1]) ^ flip_b; \
        ROW = across ? ub : ua, COL = across ? ua : ub;                                          \
    } while (0)
    for (int y = y0; y < y1; y++) {
        int x = from[y];
        const int end = to[y] - 1;
        if (x > end)
            continue;
        const fix vy = (SCREEN_H / 2 - y) * PIX_K - PIX_K / 2;
        q.row[0] = v->f[0] + fmul(v->u[0], vy), q.row[1] = v->f[1] + fmul(v->u[1], vy), q.row[2] = v->f[2] + fmul(v->u[2], vy);
        const int half = y >> 1, by = y & 1 ? (half < SCREEN_H / 2 - 1 ? half + 1 : half) : (half > 0 ? half - 1 : 0);
        q.far = ray_far[half], q.too = ray_far[by], q.out = fb + y * SCREEN_W;
        q.hid = land_hidden ? land_hid[half >> 2] : 0, q.hid_too = land_hidden ? land_hid[by >> 2] : 0;
        /* (at dot 0, half a dot in from the picture's left side) */
        const int32_t at_n = level ? 0 : q.row[o->axis] * 4096 - step_n * (SCREEN_W / 2) + step_n / 2;
        const int32_t at_a = q.row[la] * 4096 - step_a * (SCREEN_W / 2) + step_a / 2;
        const int32_t at_b = level ? q.row[2] * 4096 - step_b * (SCREEN_W / 2) + step_b / 2 : q.row[1] * 4096;
        const uint32_t flat = level ? (uint32_t)((uint64_t)c * inverse(q.row[1]) >> 16) : 0;
        uint32_t r0, c0, t0, r1, c1, t1, rn, cn, tn;
        LOOK(x, t0, r0, c0);
        LOOK(end, tn, rn, cn);
        int step = end - x;
        if (step > SPAN && !level) {                          /* (it hardly gets farther along the row: in one go) */
            const uint32_t by_t = tn > t0 ? tn - t0 : t0 - tn;
            step = by_t < t0 >> 5 ? step : by_t < t0 >> 3 ? 2 * SPAN : SPAN;
        }
        for (;;) {
            int k = end - x, m = k + 1;                       /* on to the last dot, or a step further */
            int32_t dr = 0, dc = 0, dt = 0;
            if (k > step) {
                k = m = step;
                LOOK(x + k, t1, r1, c1);
            } else {
                r1 = rn, c1 = cn, t1 = tn;
            }
            if (k == SPAN) {
                dr = (int32_t)(r1 - r0) / SPAN, dc = (int32_t)(c1 - c0) / SPAN, dt = (int32_t)(t1 - t0) / SPAN;
            } else if (k > 0) {
                const int32_t part = (int32_t)inverse(FIX(k));
                dr = (int32_t)((int64_t)(int32_t)(r1 - r0) * part >> 16), dc = (int32_t)((int64_t)(int32_t)(c1 - c0) * part >> 16);
                dt = (int32_t)((int64_t)(int32_t)(t1 - t0) * part >> 16);
            }
            if (!q.hid && all_past(q.far, q.too, x >> 1, (x + m - 1) >> 1, (int)((t1 > t0 ? t1 : t0) >> 14)))
                span_fill(q.out + x, q.px, r0, c0, dr, dc, m, 0), q.any = 1;
            else
                roof_part(&q, x, m, t0, dt, r0, c0, dr, dc);
            if (m > k)
                break;
            x += k, r0 = r1, c0 = c1, t0 = t1;
        }
    }
#undef LOOK
    return q.any;
}

/* A side of a row of slabs or stairs, however long, and whatever stands before a part of it: dot by dot against how far off
 * the land is there, and where that is on the edge, along the ray. Its picture has no holes.
 * Where on it a dot looks is worked out at the corners of a net (as wide and high as the side, or in halves, quarters .. of
 * that, so that it gets a sixteenth farther at most from one to the next), and in even steps between: wrong by a tenth of a
 * texel at most. */
typedef struct {
    int32_t r, c, down_r, down_c;                        /* row and column of its picture (10.22), so much more a row further down */
    int32_t step_r, step_c, turn_r, turn_c;              /* the same of what they grow a dot */
    int32_t t, down_t;                                   /* how far off (12.20) */
    int past;                                            /* the farthest of all of the net's cell, in quarters of a block */
} RoofAt;
static __attribute__((noinline)) int draw_roof(uint16_t *fb, const Sight *g, const Side *o, int along, int more)
{
    Spot p[6];
    int16_t from[SCREEN_H], to[SCREEN_H];
    int y0, y1;
    const int n = side_corners(g->s, o, p);
    if (n < 3)
        return 0;
    fix least_x = p[0].x, most_x = p[0].x, least_y = p[0].y, most_y = p[0].y;
    for (int i = 1; i < n; i++) {
        least_x = p[i].x < least_x ? p[i].x : least_x, most_x = p[i].x > most_x ? p[i].x : most_x;
        least_y = p[i].y < least_y ? p[i].y : least_y, most_y = p[i].y > most_y ? p[i].y : most_y;
    }
    y0 = clampi(FLOOR(least_y + FIX_ONE / 2 - 1), g->clip[1], g->clip[3] + 1), y1 = clampi(FLOOR(most_y + FIX_ONE / 2 - 1), g->clip[1], g->clip[3] + 1);
    if (y0 >= y1)                                       /* (as polygon_rows has them; its rows only once it is known that it shows) */
        return 0;
    const int xl = clampi(FLOOR(least_x + FIX_ONE / 2 - 1), g->clip[0], g->clip[2]), xr = clampi(FLOOR(most_x + FIX_ONE / 2 - 1), g->clip[0], g->clip[2]);
    const View *const v = &g->s->v;
    const int la = o->a, lb = o->b, axis = o->axis;
    const fix c = o->c < 0 ? -o->c : o->c;
    /* a ray meets it c * (its way along a, along b) / (its way across) away: each grows evenly along a row and from row to row
     * (4.28; at dot 0 of row 0, half a dot in) */
#define WAY(K, AT, ACROSS, DOWN)                                                                 \
    const int32_t ACROSS = K == 1 ? 0 : v->r[K] * PIX_K >> 4, DOWN = -(v->u[K] * PIX_K >> 4);    \
    const int32_t AT = v->f[K] * 4096 - ACROSS * (SCREEN_W / 2) + ACROSS / 2 - DOWN * (SCREEN_H / 2) + DOWN / 2;
    WAY(axis, n0, nx, ny)
    WAY(la, a0, ax, ay)
    WAY(lb, b0, bx, by)
#undef WAY
    const int back = o->c < 0;
    int32_t least = 0x7FFFFFFF, most = 0;
    for (int i = 0; i < 4; i++) {
        const int32_t at = n0 + nx * (i & 1 ? xr : xl) + ny * (i & 2 ? y1 - 1 : y0), q = back ? -at : at;
        least = q < least ? q : least, most = q > most ? q : most;
    }
    const int32_t ex = nx < 0 ? -nx : nx, ey = ny < 0 ? -ny : ny;
    if (least < 1 << 16 || ex * 16 > least >> 1 || (c >> 8) > (least >> 12) * 2)          /* (or more than 500 blocks at a corner of it) */
        return tiles_see(xl, y0, xr, y1 - 1, g->near, g->past) && polygon_rows(p, n, g->clip, from, to, &y0, &y1) ?
                   roof_edge_on(fb, g, o, along, more, from, to, y0, y1) : 0;
    const uint32_t t_far = (uint32_t)((uint64_t)(uint32_t)c * inverse(least >> 12) >> 16), t_near = (uint32_t)((uint64_t)(uint32_t)c * inverse((most >> 12) + 1) >> 16);
    const int past = (int)(t_far >> 14) + 1, near = (int)(t_near >> 14);
    int see = tiles_see(xl, y0, xr, y1 - 1, near, past);
    if (!see || !polygon_rows(p, n, g->clip, from, to, &y0, &y1))
        return 0;
    const int whole = see > 0;                               /* 1: all of it is seen */
    int wl = 4, hl = 0;                                  /* the net's cells: so many dots, in powers of two */
    while (1 << wl <= xr - xl && ex << (wl + 1) <= least >> 4)
        wl++;
    while (hl < 4 && 1 << hl < y1 - y0 && ey << (hl + 1) <= least >> 4)
        hl++;
    const int across = o->sa == 1 || o->sa == -1, cells = ((xr - xl) >> wl) + 1;
    /* its picture's rows and columns along a and b, either way round, and what of them is on it */
    const fix off_a = o->from[0], off_b = o->from[1];
    const fix a_lo = o->sa < 0 ? off_a - o->hi[0] : o->lo[0] - off_a, a_hi = o->sa < 0 ? off_a - o->lo[0] - 1 : o->hi[0] - off_a - 1;
    const fix b_lo = o->sb < 0 ? off_b - o->hi[1] : o->lo[1] - off_b, b_hi = o->sb < 0 ? off_b - o->lo[1] - 1 : o->hi[1] - off_b - 1;
    const fix r_lo = across ? b_lo : a_lo, r_hi = across ? b_hi : a_hi, c_lo = across ? a_lo : b_lo, c_hi = across ? a_hi : b_hi;
    RoofAt net[SCREEN_W / 16 + 2];
    RoofRow q = {.g = g, .px = o->px, .along = along, .more = more};
    int start = y0, stop = y0, band = -1;                /* the rows the net is for */
    for (int y = y0; y < y1; y++) {
        const int x0 = from[y], end = to[y] - 1;
        if (x0 > end)
            continue;
        if (!whole && y >> 3 != band) {                  /* these eight rows of it */
            band = y >> 3, see = tiles_see(xl, y, xr, (y | 7) < y1 ? y | 7 : y1 - 1, near, past);
            if (!see) {
                y |= 7;
                continue;
            }
        }
        if (y >= stop) {
            start = y, stop = y + (1 << hl);
            for (int k = 0; k <= (hl > 0); k++) {
                const int at = k ? stop : start;
                int32_t an = n0 + nx * xl + ny * at, aa = a0 + ax * xl + ay * at, ab = b0 + bx * xl + by * at;
                RoofAt *e = net;
                for (int i = 0; i <= cells; i++, e++, an += nx * (1 << wl), aa += ax * (1 << wl), ab += bx * (1 << wl)) {
                    const uint32_t t = (uint32_t)((uint64_t)(uint32_t)c * inverse(an >> 12) >> 12);       /* 12.20 */
                    int32_t pa = (int32_t)((int64_t)aa * t >> 26) - off_a * 64, pb = (int32_t)((int64_t)ab * t >> 26) - off_b * 64;
                    pa = o->sa < 0 ? -pa - 64 : pa, pb = o->sb < 0 ? -pb - 64 : pb;
                    const int32_t r = across ? pb : pa, col = across ? pa : pb;
                    if (k)
                        e->down_r = (r - e->r) >> hl, e->down_c = (col - e->c) >> hl, e->down_t = ((int32_t)t - e->t) >> hl;
                    else
                        e->r = r, e->c = col, e->t = (int32_t)t, e->down_r = e->down_c = e->down_t = 0;
                }
            }
            for (int i = 0; i < cells; i++) {
                RoofAt *const e = &net[i];
                e->step_r = (e[1].r - e->r) >> wl, e->step_c = (e[1].c - e->c) >> wl;
                e->turn_r = (e[1].down_r - e->down_r) >> wl, e->turn_c = (e[1].down_c - e->down_c) >> wl;
                const int32_t l = e->down_t > 0 ? e->t + (e->down_t << hl) : e->t, r = e[1].down_t > 0 ? e[1].t + (e[1].down_t << hl) : e[1].t;
                e->past = (l > r ? l : r) >> 18;
            }
        }
        const int down = y - start;
        q.out = fb + y * SCREEN_W;
        if (see < 0) {
            const int half = y >> 1, by_ = y & 1 ? (half < SCREEN_H / 2 - 1 ? half + 1 : half) : (half > 0 ? half - 1 : 0);
            q.far = ray_far[half], q.too = ray_far[by_];
            q.hid = land_hidden ? land_hid[half >> 2] : 0, q.hid_too = land_hidden ? land_hid[by_ >> 2] : 0;
        }
        const RoofAt *e = &net[(x0 - xl) >> wl];
        int in = (x0 - xl) & ((1 << wl) - 1);
        for (int x = x0; x <= end; e++, in = 0) {
            const int room = (1 << wl) - in, m = end + 1 - x < room ? end + 1 - x : room;
            const int32_t sr = e->step_r + e->turn_r * down, sc = e->step_c + e->turn_c * down;
            /* both ends within the side, if need be by moving the row's picture a little */
            fix r = (e->r + e->down_r * down + sr * in) >> 6, col = (e->c + e->down_c * down + sc * in) >> 6;
            const fix dr = sr >> 6, dc = sc >> 6, er = r + dr * (m - 1), ec = col + dc * (m - 1);
            const fix r_most = r > er ? r : er, r_least = r > er ? er : r, c_most = col > ec ? col : ec, c_least = col > ec ? ec : col;
            if (r_most > r_hi)
                r += r_hi - r_most;
            else if (r_least < r_lo)
                r += r_lo - r_least;
            if (c_most > c_hi)
                col += c_hi - c_most;
            else if (c_least < c_lo)
                col += c_lo - c_least;
            if (see > 0 || (!q.hid && all_past(q.far, q.too, x >> 1, (x + m - 1) >> 1, e->past))) {
                span_fill(q.out + x, q.px, (uint32_t)r, (uint32_t)col, dr, dc, m, 0), q.any = 1;
            } else {
                const int32_t tl = e->t + e->down_t * down, dt = (e[1].t + e[1].down_t * down - tl) >> wl;
                const fix vy = (SCREEN_H / 2 - y) * PIX_K - PIX_K / 2;
                q.row[0] = v->f[0] + fmul(v->u[0], vy), q.row[1] = v->f[1] + fmul(v->u[1], vy), q.row[2] = v->f[2] + fmul(v->u[2], vy);
                roof_part(&q, x, m, (uint32_t)(tl + dt * in) >> 4, dt >> 4, (uint32_t)r, (uint32_t)col, dr, dc);
            }
            x += m;
        }
    }
    return q.any;
}
#endif

/* Sides to paint, in their order, of a few shaped blocks at a time: finding a block's sides and painting them are two lots of
 * code that don't fit in the instruction cache together, and took turns there for every block. */
enum { LATER = 32 };
static struct { Side o; const Sight *g; int next; uint8_t roof, along, more; } later[LATER];
static Sight later_sight[LATER];
static int later_n, later_sights, later_shapes;
int render_later = LATER;        /* (1: each side at once, for tests) */

static __attribute__((noinline)) void sides_paint(uint16_t *fb)
{
    const Sight *of = 0;
    aimed_of = 0;
    for (int i = 0; i < later_n; i++) {
        const Sight *const g = later[i].g;
        live.next = later[i].next;
#ifdef SPLIT
        const int drawn = later[i].roof ? draw_roof(fb, g, &later[i].o, later[i].along, later[i].more) : draw_side(fb, g, &later[i].o);
#else
        const int drawn = draw_side(fb, g, &later[i].o);
#endif
        if (drawn && g != of)
            of = g, render_shapes_drawn++;
    }
    later_n = later_sights = 0;
}

/* first: of another block than the last one */
static void side_later(uint16_t *fb, const Sight *g, const Side *o, int first, int roof, int along, int more)
{
    if (later_n >= render_later)
        sides_paint(fb), first = 1;
    if (first || !later_sights)
        later_sight[later_sights++] = *g;
    later[later_n].o = *o, later[later_n].g = &later_sight[later_sights - 1], later[later_n].next = live.next;
    later[later_n].roof = (uint8_t)roof, later[later_n].along = (uint8_t)along, later[later_n++].more = (uint8_t)more;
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
    if (r[0] < 0 || r[1] < 0 || r[2] >= SCREEN_W || r[3] >= SCREEN_H)      /* over the edge of the screen: as the near ones */
        return -1;
    n = sees(g, r[0] + side, low) + sees(g, r[2] - side, low);
    if (n == 1)
        return -1;
    n += sees(g, r[0] + side, top);
    if (n == 1 || n == 2)
        return -1;
    n += sees(g, r[2] - side, top);
    return n == 4 ? 1 : n ? -1 : 0;
}

#ifdef SPLIT
/* ... or something close by: all of its cell in one look */
static __attribute__((noinline)) int near_seen(const Sight *g, const fix cell[3], const fix more[3])
{
    int r[4];
    const fix end[3] = {cell[0] + FIX_ONE + more[0], cell[1] + FIX_ONE, cell[2] + FIX_ONE + more[2]};
    if (!shape_rect(g->s, cell, end, r))
        return -1;
    const int x0 = r[0] > 0 ? r[0] - 1 : 0, y0 = r[1] > 0 ? r[1] - 1 : 0, x1 = r[2] < SCREEN_W - 1 ? r[2] + 1 : SCREEN_W - 1, y1 = r[3] < SCREEN_H - 1 ? r[3] + 1 : SCREEN_H - 1;
    return x0 > x1 || y0 > y1 ? 0 : tiles_see(x0, y0, x1, y1, g->near, g->past);
}
#endif

/* thin things that grow: two or four sheets, much air between them */
static int leafy(Block b)
{
    return shape_plant(b) || shape_wild(b) || shape_wheat(b) || shape_wart(b) || b == B_WHEAT || b == B_REEDS || b == B_BERRY_BUSH ||
           shape_vine(b) || b == S_ROOTS || b == S_WEB || shape_drip(b) || shape_sea(b);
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
                span_fill(out, o->px, r0, c0, dr, dc, k, 0);
            if (live.on)
                live_span(fb, out, r0, c0, dr, dc, k, live.next);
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
    const int kind = liquid_kind(a->id), t = block_place[liquid_source(kind)][0];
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
    const uint16_t (*const lit)[TEX_PLACES][TEX_SIZE * TEX_SIZE] = lit_now[band_now[dist]];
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
    for (int i = n - 1; i >= 0; i--) {
        if (live.on) {
            const int tex = kind == LIQUID_LAVA ? 2 : 0, up = side[i].axis == 5;
            live.next = dist >= LIVE_FAR ? -1 : live_from(side[i].px, up ? WAVE_KIND[tex][F_TOP] : WAVE_FALL, WAVE_MS[tex][!up], kind == LIQUID_LAVA ? 8 : 4);
        }
        drawn |= draw_sheet(fb, g, &side[i]);
    }
    render_shapes_drawn += drawn;
}

/* room for a leaning picture: two texels more to each side of what is on it, if its cell has them */
static void widen(Side *o)
{
    const fix l = o->lo[0] - FIX_ONE / 8, h = o->hi[0] + FIX_ONE / 8;
    o->lo[0] = l > o->from[0] ? l : o->from[0], o->hi[0] = h < o->from[0] + FIX_ONE ? h : o->from[0] + FIX_ONE;
}

/* the eye under water? and how far off a cell with its middle at (mx, my, mz) begins and ends */
static void sight_far(Sight *g, fix mx, fix my, fix mz)
{
    g->water = (unsigned)g->e[1] < WORLD_H && g->w->blocks[WIDX(g->e[0], g->e[1], g->e[2])] == B_WATER;
#ifdef SPLIT
    if (g->s->far_known) {
        const View *const v = &g->s->v;
        const fix mid = fmul(mx, v->f[0]) + fmul(my, v->f[1]) + fmul(mz, v->f[2]);
        const fix half = ((v->f[0] < 0 ? -v->f[0] : v->f[0]) + (v->f[1] < 0 ? -v->f[1] : v->f[1]) + (v->f[2] < 0 ? -v->f[2] : v->f[2])) / 2;
        g->near = (mid - half) >> 14, g->past = (mid + half + (1 << 14) - 1) >> 14;
        g->past = g->past < 1 ? 1 : g->past;
    }
#else
    (void)mx, (void)my, (void)mz;
#endif
}

#ifdef SPLIT
/* where slabs and stairs have their sides, in no order (roof_shape has them from far to near) */
static int roof_sides(const BoxScene *s, const ShapeAt *a, const fix cell[3], const fix more[3], Side out[6])
{
    ShapePart part[SHAPE_PARTS];
    const int stairs = shape_stairs(a->id), joins = (int)(a->look & 255), hide = (int)(a->look >> 8), half = stairs && !joins ? stairs_side(a->id) : -1;
    const int parts = shape_parts(a->id, joins, part);
    int n = 0;
    for (int i = 0; i < parts && n <= 3; i++) {
        for (int k = 0; k < 3; k++)
            part[i].hide |= (uint8_t)((part[i].lo[k] == 0 ? hide >> (i ? 8 : 0) & 1 << (2 * k) : 0) | (part[i].hi[k] == 16 ? hide >> (i ? 8 : 0) & 2 << (2 * k) : 0));
        Side *const side = &out[n];
        const int m = part_sides(s, &part[i], cell, 4, 0, more, side);
        for (int k = 0; k < m && !i; k++)
            if (half >= 0 && side[k].axis == 1 && (side[k].c < 0) == !stairs_down(a->id)) {
                const int q = half >= SIDE_N;
                if (half & 1)
                    side[k].hi[q] -= FIX_ONE / 2;
                else
                    side[k].lo[q] += FIX_ONE / 2;
            }
        n += m;
    }
    return n;
}

/* slabs and stairs, one or a row of them (shapes_join) */
static void roof_shape(uint16_t *fb, const BoxScene *s, const Sight *g, const ShapeAt *a, const fix cell[3], const fix more[3], fix dist, int f)
{
    ShapePart part[SHAPE_PARTS];
    fix at[SHAPE_PARTS][2][3];
    const int stairs = shape_stairs(a->id), joins = (int)(a->look & 255), hide = (int)(a->look >> 8), half = stairs && !joins ? stairs_side(a->id) : -1;
    const int parts = shape_parts(a->id, joins, part);
    for (int i = 0; i < parts; i++)
        for (int k = 0; k < 3; k++) {
            part[i].hide |= (uint8_t)((part[i].lo[k] == 0 ? hide >> (i ? 8 : 0) & 1 << (2 * k) : 0) | (part[i].hi[k] == 16 ? hide >> (i ? 8 : 0) & 2 << (2 * k) : 0));
            at[i][0][k] = cell[k] + part[i].lo[k] * (FIX_ONE / 16), at[i][1][k] = cell[k] + part[i].hi[k] * (FIX_ONE / 16) + more[k];
        }
    int noted = 0;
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
        const int n = part_sides(s, &part[next], cell, FLOOR(dist), f, more, side);
        for (int i = 0; i < n; i++) {
            if (half >= 0 && !next && side[i].axis == 1 && (side[i].c < 0) == !stairs_down(a->id)) {
                const int q = half >= SIDE_N;       /* the tread: under the other half stands what is on it */
                if (half & 1)
                    side[i].hi[q] -= FIX_ONE / 2;
                else
                    side[i].lo[q] += FIX_ONE / 2;
            }
            side_later(fb, g, &side[i], !noted++, 1, a->along, a->more);
        }
    }
}
#endif

/* What of the shaped blocks shows, all of them at one go: little code for the many that don't. (Once the land is drawn.) */
static __attribute__((noinline)) void shapes_look(const World *w, const BoxScene *s)
{
    Sight g = {.w = w, .s = s, .clip = shape_clip, .e = {FLOOR(s->ex), FLOOR(s->ey), FLOOR(s->ez)}};
#ifdef SPLIT
    /* half a cell's reach ahead, across and up the picture */
    const View *const v = &s->v;
    const fix in = (abs(v->f[0]) + abs(v->f[1]) + abs(v->f[2])) / 2, wide = (abs(v->r[0]) + abs(v->r[2])) / 2, high = (abs(v->u[0]) + abs(v->u[1]) + abs(v->u[2])) / 2;
#endif
    for (int i = 0; i < shapes_n; i++) {
        ShapeAt *const a = &shapes[i];
        if (!a->id)
            continue;
        const fix cell[3] = {FIX(a->x) - s->ex, FIX(a->y) - s->ey, FIX(a->z) - s->ez};
        const fix more[3] = {a->along ? 0 : FIX(a->more), 0, a->along ? FIX(a->more) : 0};
        const fix mx = cell[0] + (FIX_ONE + more[0]) / 2, my = cell[1] + FIX_ONE / 2, mz = cell[2] + (FIX_ONE + more[2]) / 2;
        a->dist = (fix)isqrt64((uint64_t)((int64_t)mx * mx + (int64_t)my * my + (int64_t)mz * mz));
        a->seen = 0;
        if (a->dist >= FIX(s->view))
            continue;
        g.to[0] = a->x, g.to[1] = a->y, g.to[2] = a->z;
        sight_far(&g, mx, my, mz);
        a->seen = -1;
#ifdef SPLIT
        if (g.past && !a->more && render_plant_looks) {
            /* first by a rectangle somewhat too large: it takes one division, not eight */
            const fix near = fmul(mx, v->f[0]) + fmul(my, v->f[1]) + fmul(mz, v->f[2]) - in;
            if (near > FIX_ONE) {
                const uint32_t inv = inverse(near);
                const fix h = fmul(mx, v->r[0]) + fmul(mz, v->r[2]), u = fmul(mx, v->u[0]) + fmul(my, v->u[1]) + fmul(mz, v->u[2]);
                /* (to a dot or two; between where it would be at its near end and at its far one) */
#define DOTS(V, INV) (int)(((int64_t)(V) * (INV) >> 16) * pix_over >> 32)
                const uint32_t far_inv = inverse(near + 2 * in);
                const int px = SCREEN_W / 2 + DOTS(h, inv), py = SCREEN_H / 2 - DOTS(u, inv), qx = SCREEN_W / 2 + DOTS(h, far_inv), qy = SCREEN_H / 2 - DOTS(u, far_inv);
                const int ow = DOTS(wide, inv) + 2, oh = DOTS(high, inv) + 2;
#undef DOTS
                const int x0 = (px < qx ? px : qx) - ow, x1 = (px > qx ? px : qx) + ow, y0 = (py < qy ? py : qy) - oh, y1 = (py > qy ? py : qy) + oh;
                if (x1 < 0 || y1 < 0 || x0 >= SCREEN_W || y0 >= SCREEN_H) {
                    a->seen = 0;
                    continue;
                }
                const int see = tiles_see(x0 > 0 ? x0 : 0, y0 > 0 ? y0 : 0, x1 < SCREEN_W ? x1 : SCREEN_W - 1, y1 < SCREEN_H ? y1 : SCREEN_H - 1, g.near, g.past);
                if (!see || (see > 0 && x0 >= 0 && y0 >= 0 && x1 < SCREEN_W && y1 < SCREEN_H)) {
                    a->seen = (int8_t)see;
                    continue;
                }
                if (a->clear || a->dist <= FIX(8))       /* (some of it: then its sides look for themselves) */
                    continue;
            }
        }
#endif
        if (!a->clear && a->dist > FIX(8) && render_plant_looks)
            a->seen = (int8_t)plant_seen(&g, cell);
#ifdef SPLIT
        else if (g.past)                                /* (in a street most roofs lie behind the houses' walls) */
            a->seen = (int8_t)near_seen(&g, cell, more);
#endif
    }
}

static void draw_shape(uint16_t *fb, const World *w, const BoxScene *s, const ShapeAt *a, const int clip[4])
{
    Sight g = {.w = w, .s = s, .clip = clip, .e = {FLOOR(s->ex), FLOOR(s->ey), FLOOR(s->ez)}, .to = {a->x, a->y, a->z}};
    const fix cell[3] = {FIX(a->x) - s->ex, FIX(a->y) - s->ey, FIX(a->z) - s->ez};
    /* the light and fog, by how far off its middle is */
    const fix more[3] = {a->along ? 0 : FIX(a->more), 0, a->along ? FIX(a->more) : 0};
    const fix mx = cell[0] + (FIX_ONE + more[0]) / 2, my = cell[1] + FIX_ONE / 2, mz = cell[2] + (FIX_ONE + more[2]) / 2;
    const fix dist = a->dist;
    int f = ((int)((dist >> 6) * 1000 / (FIX(s->view) >> 6)) - 200) * 1000 / 800;
    f = f <= 0 ? 0 : 240 * f / 1000 * f / 1000;
#ifndef NO_FAR
    if (!s->cave && s->view >= VIEW_MOVE)
        f = open_fog((int)(dist >> 12));
#endif
    sight_far(&g, mx, my, mz);
#ifdef SPLIT
    if (a->clear) {
        roof_shape(fb, s, &g, a, cell, more, dist, f);
        return;
    }
#endif
    const int far_plant = dist > FIX(8) && render_plant_looks && leafy(a->id), look = a->seen;
    g.loose = !render_plant_looks ? 0 : dist > FIX(16) ? 3 : dist > (leafy(a->id) ? FIX(4) : FIX(8));
    g.clear = look == 1;
    if (shape_flow(a->id)) {
        sides_paint(fb);
        draw_flow(fb, w, s, a, cell, FLOOR(dist), &g);
        return;
    }
    g.clear = g.clear || all_clear(w, s, g.e, g.to, g.water);
    g.lit = (int32_t)WIDX(a->x, a->y, a->z) == shape_target;
    g.twice = s->far_known && g.clear && !g.lit && dist < FIX(3);
    bend(&g, a, dist);
    /* (the sprites of all that waits are kept: four a block at most, and there is room for 128) */
    if (later_shapes == 24)
        sides_paint(fb);
    if (!later_n)                                       /* (not while a side of the last one waits: its picture could go) */
        shape_now++, later_shapes = 0;
    later_shapes++;
    live.next = -1;
    ShapePart part[SHAPE_PARTS];
    fix at[SHAPE_PARTS][2][3];
    const int stairs = shape_stairs(a->id), roof = stairs || shape_slab(a->id), joins = roof ? (int)(a->look & 255) : world_joins(w, a->x, a->y, a->z, a->id);
    int parts = shape_parts(a->id, joins, part), half = -1;
    if (roof) {                                         /* (a roof is nothing but these: six sides each, and two or three of them show) */
        const int buried = (int)(a->look >> 8);
        for (int i = 0; i < parts; i++)
            for (int k = 0; k < 6; k++)
                if ((k & 1 ? part[i].hi[k >> 1] == 16 : part[i].lo[k >> 1] == 0) && buried >> (i ? 8 : 0) >> k & 1)
                    part[i].hide |= (uint8_t)(1 << k);
        half = stairs && !joins ? stairs_side(a->id) : -1;
    }
    if (far_plant && parts == 4) {                      /* corn a way off: two sheets do for its four */
        for (int i = 0; i < 2; i++)
            part[i] = (ShapePart){(uint8_t)(PART_D1 + i), {0, 0, 0}, {16, 16, 16}, {0, part[0].tex[1], 0}, {0, 0, 0}, SIDE_N, 0};
        parts = 2;
    }
    for (int i = 0; i < parts; i++)
        for (int k = 0; k < 3; k++)
            at[i][0][k] = cell[k] + part[i].lo[k] * (FIX_ONE / 16), at[i][1][k] = cell[k] + part[i].hi[k] * (FIX_ONE / 16) + more[k];
    int noted = 0;
    if (part[0].kind == PART_D1 && far_plant) {         /* (so far off, whichever is in front looks the same) */
        for (int i = 0; i < 2; i++) {
            Side side;
            if (part_sides(s, &part[i], cell, FLOOR(dist), f, more, &side))
                side_later(fb, &g, &side, !noted++, 0, 0, 0);
        }
    } else if (part[0].kind == PART_D1) {
        /* two sheets through each other: their four halves, from far to near */
        Side half[4];
        fix far[4];
        int order[4], n = 0;
        for (int i = 0; i < 4; i++) {
            if (!part_sides(s, &part[i / 2], cell, FLOOR(dist), f, more, &half[i]))
                continue;
            if (g.lean)
                widen(&half[i]);
            const fix mid = cell[0] + (part[i / 2].lo[0] + part[i / 2].hi[0]) * (FIX_ONE / 32);       /* (where they cross) */
            if (i & 1)
                half[i].lo[0] = mid > half[i].lo[0] ? mid : half[i].lo[0];
            else
                half[i].hi[0] = mid < half[i].hi[0] ? mid : half[i].hi[0];
            if (half[i].lo[0] >= half[i].hi[0])
                continue;
            const fix x = (half[i].lo[0] + half[i].hi[0]) / 2, z = half[i].axis == 3 ? x - half[i].c : half[i].c - x;
            far[i] = fmul(x, x) + fmul(z, z);
            int j = n++;
            for (; j > 0 && far[order[j - 1]] < far[i]; j--)
                order[j] = order[j - 1];
            order[j] = i;
        }
        for (int i = 0; i < n; i++)
            side_later(fb, &g, &half[order[i]], !noted++, 0, 0, 0);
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
            const int n = part_sides(s, &part[next], cell, FLOOR(dist), f, more, side);
            if (g.lean && n == 1 && part[next].kind != PART_BOX)
                widen(&side[0]);
            if (half >= 0 && !next)                     /* the tread: under the other half stands what is on it */
                for (int i = 0; i < n; i++)
                    if (side[i].axis == 1 && (side[i].c < 0) == !stairs_down(a->id)) {
                        const int q = half >= SIDE_N;
                        if (half & 1)
                            side[i].hi[q] -= FIX_ONE / 2;
                        else
                            side[i].lo[q] += FIX_ONE / 2;
                    }
            for (int i = 0; i < n; i++) {
                /* sheets farther off and nearly edge on: hardly a pixel wide */
                const fix c = side[i].c < 0 ? -side[i].c : side[i].c;
                if (live.on)
                    live.next = shape_portal(a->id) ? live_from(side[i].px, WAVE_SWIRL, WAVE_SWIRL_MS, 8) : a->id == S_GATE ? live_from(side[i].px, WAVE_DRIFT, WAVE_DRIFT_MS, 8) : -1;
                if (part[next].kind == PART_BOX || dist < FIX(4) || c * 5 > dist)
                    side_later(fb, &g, &side[i], !noted++, 0, 0, 0);
            }
        }
    }
    if (part[0].kind == PART_UP)                        /* (its corners' table is the next one's too) */
        sides_paint(fb);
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
    const int n = part_sides(s, &part, cell, FLOOR(dist), 0, (fix[3]){0}, side);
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
        shapes[shapes_n++] = (ShapeAt){.x = i, .y = 1, .far = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz)};
    }
    for (int i = 0; i < sprite_n && shapes_n < SHAPES_SEEN; i++) {
        const RSprite *p = &sprite_list[i];
        ShapeAt *o = &shapes[shapes_n++];
        const fix dx = p->x - s->ex, dy = p->y - s->ey, dz = p->z - s->ez;
        o->x = i, o->y = o->z = 0, o->id = 0;
        o->far = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz);
        o->more = o->along = o->clear = 0;
    }
}

/* The shaped blocks that could show, the farthest first. */
#ifndef PLANT_VIEW
#define PLANT_VIEW 11
#define SEA_VIEW 13                      /* the same of what grows under water, where you see 16 blocks */
#endif
#ifndef BURIED_NEAR
#define BURIED_NEAR 9
#endif
/* rock over it, and the land well above it on all four sides (world_in_dark, but quick) */
static int buried(const World *w, int x, int y, int z)
{
    const int up = y + 5;
    return w->cols[COL_AT(x, z)] > up && w->cols[COL_AT(x - 5, z)] > up && w->cols[COL_AT(x + 5, z)] > up &&
           w->cols[COL_AT(x, z - 5)] > up && w->cols[COL_AT(x, z + 5)] > up && world_underground(w, x, y, z);
}
static void shapes_find(const World *w, const BoxScene *s, int view)
{
    const int cx = chunk_of(FLOOR(s->ex)), cz = chunk_of(FLOOR(s->ez)), n = view / CHUNK + 1;
    const int wet = world_get(w, FLOOR(s->ex), FLOOR(s->ey), FLOOR(s->ez)) == B_WATER;
    const View *v = &s->v;
    const fix tw = SCREEN_W / 2 * PIX_K, th = SCREEN_H / 2 * PIX_K, ball = FIX_FRAC(9, 10);
    const fix rw = fmul(ball, FIX_ONE + tw), rh = fmul(ball, FIX_ONE + th);
    const fix plants = FIX(view) * (wet ? SEA_VIEW : PLANT_VIEW) / 16;      /* small plants: not quite so far (a few dots high there) */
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
            /* how far ahead, across and up the middle of its lowest corner's block is; the others are whole blocks on */
            const fix hx = ox + FIX_ONE / 2, hy = FIX_ONE / 2 - s->ey, hz = oz + FIX_ONE / 2;
            const fix ahead = fmul(hx, v->f[0]) + fmul(hy, v->f[1]) + fmul(hz, v->f[2]);
            const fix across = fmul(hx, v->r[0]) + fmul(hz, v->r[2]);
            const fix up = fmul(hx, v->u[0]) + fmul(hy, v->u[1]) + fmul(hz, v->u[2]);
            fix a0 = 0, h = 0, u0 = 0;
            const fix rise = v->f[1] > 0 ? (WORLD_H - 1) * v->f[1] : 0;
            for (int m = 0, column = -1, in_x = 0, in_z = 0; m < q->n; m++) {
                const int at = q->at[m], y = at & 63;
                if (at >> 6 != column) {                    /* (they lie in columns: much of it is the same all the way up) */
                    column = at >> 6, in_x = at >> 10, in_z = at >> 6 & 15;
                    a0 = ahead + in_x * v->f[0] + in_z * v->f[2];
                    h = across + in_x * v->r[0] + in_z * v->r[2];
                    h = h < 0 ? -h : h;
                    if (a0 + rise < -ball || h - fmul(tw, a0 + rise) > rw) {     /* (none of it, however high) */
                        while (m + 1 < q->n && q->at[m + 1] >> 6 == column)
                            m++;
                        continue;
                    }
                    u0 = up + in_x * v->u[0] + in_z * v->u[2];
                }
                const fix a = a0 + y * v->f[1];
                if (a < -ball || a > FIX(view) || h - fmul(tw, a) > rw)
                    continue;
                fix u = u0 + y * v->u[1];
                u = u < 0 ? -u : u;
                if (u - fmul(th, a) > rh || (a > plants && leafy(q->id[m])) || (!wet && shape_sea(q->id[m])))   /* (from above the water hides those) */
                    continue;
                const int x = i * CHUNK + in_x, z = k * CHUNK + in_z;
                const fix dx = FIX(in_x) + hx, dy = FIX(y) + hy, dz = FIX(in_z) + hz;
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
                o->more = o->along = o->clear = 0;
                if (shape_rail(o->id))             /* before a cart that stands partly on it */
                    o->far += rail_way(o->id).up < 0 ? FIX_ONE * 7 / 4 : FIX_ONE;
            }
        }
}

static fix turn_far[SHAPES_SEEN];       /* the shapes' far, close together (320 of them by themselves are more than the data cache holds) */
static void shapes_sort(void)
{
    /* by keys of a word (how far, which): the things themselves are eight each, and are moved once */
    uint32_t key[SHAPES_SEEN];
    for (int i = 0; i < shapes_n; i++)
        key[i] = (0x7FFFFFu - (uint32_t)clampi(shapes[i].far >> 1, 0, 0x7FFFFF)) << 9 | (uint32_t)i;
    for (int gap = shapes_n > 40 ? 40 : shapes_n / 2; gap > 0; gap = gap == 40 ? 13 : gap > 4 ? 4 : gap > 1 ? 1 : 0)
        for (int i = gap; i < shapes_n; i++) {
            const uint32_t q = key[i];
            int j = i;
            for (; j >= gap && key[j - gap] > q; j -= gap)
                key[j] = key[j - gap];
            key[j] = q;
        }
    ShapeAt *const to = shapes == shapes_in[0] ? shapes_in[1] : shapes_in[0];
    for (int i = 0; i < shapes_n; i++)
        to[i] = shapes[key[i] & 511], turn_far[i] = to[i].far;
    shapes = to;
}

/* ---- slabs and stairs in rows (3.0) ----
 * A roof is long rows of the same stairs. Each on its own costs far more to get ready than to paint, so that a row that is
 * wholly in view is drawn as one long one. */
int render_rows = 1, render_rows_joined;

/* what stands round stairs or a slab, kept as long as nothing in the world changes: finding a shaped block takes a walk
 * through its chunk's list */
static uint32_t roof_look(const World *w, int x, int y, int z, Block b)
{
    enum { KEPT = 1024 };
    static struct { uint32_t cell, look; uint16_t made; } kept[KEPT];
    static const World *of;
    if (of != w)
        memset(kept, 0, sizeof kept), of = w;
    const uint32_t cell = (WIDX(x, y, z) << 10 | b) + 1u;               /* (its place and id: 22 and 10 bits) */
    const uint16_t made = w->stirred[chunk_of(x) & (SLOTS - 1)][chunk_of(z) & (SLOTS - 1)];
    const int at = (x * 67 + z * 31 + y * 5) & (KEPT - 1);
    if (kept[at].cell != cell || kept[at].made != made) {
        const int joins = world_joins(w, x, y, z, b);
        kept[at].cell = cell, kept[at].made = made;
        kept[at].look = (uint32_t)joins | (uint32_t)world_buried(w, x, y, z, b, joins) << 8;
    }
    return kept[at].look;
}

/* Its look for an eye at (gx, gy, gz) from its corner: sides that face away count as hidden (so that all of a row look
 * alike). ~0: nothing of it shows */
static uint32_t roof_seen(uint32_t look, Block b, fix gx, fix gy, fix gz)
{
    const int stairs = shape_stairs(b), side = stairs ? stairs_side(b) : -1, down = stairs ? stairs_down(b) : slab_up(b);
    const fix g[3] = {gx, gy, gz};
    uint32_t hide = look >> 8 & 0x3F3F, joins = look & 255;
    for (int c = 0; c < 3; c++)
        hide |= (g[c] >= FIX_ONE ? 0x101u << (2 * c) : 0) | (g[c] <= 0 ? 0x202u << (2 * c) : 0);
    look = joins | hide << 8;
    if (joins || (down ? gy < FIX_ONE / 2 : gy > FIX_ONE / 2))
        return look;                                                    /* (its tread) */
    if (stairs) {                                                       /* its riser */
        const fix up = side < SIDE_N ? gx : gz;
        if (side & 1 ? up < FIX_ONE / 2 : up > FIX_ONE / 2)
            return look;
    }
    /* what of its slab lies at the cell's edge, and of its step */
    const uint32_t low = 0x33u | (down ? 8 : 4), high = stairs ? (0x33u & ~(1u << ((side < 2 ? side : side + 2) ^ 1))) | (down ? 4 : 8) : 0;
    return low & ~hide || high & ~(hide >> 8) ? look : ~0u;
}

/* the room a noted thing takes, from the eye */
static void item_room(const BoxScene *s, const ShapeAt *a, fix at[2][3])
{
    if (a->id) {
        at[0][0] = FIX(a->x) - s->ex, at[0][1] = FIX(a->y) - s->ey, at[0][2] = FIX(a->z) - s->ez;
        for (int c = 0; c < 3; c++)
            at[1][c] = at[0][c] + FIX_ONE + (c == a->along ? FIX(a->more) : 0);
        return;
    }
    const RSprite *const p = a->y ? 0 : &sprite_list[a->x];
    const RFall *const q = a->y ? &fall_list[a->x] : 0;
    const fix out = p ? p->size / 2 : FIX_ONE / 2, mid[3] = {(p ? p->x : q->x + out) - s->ex, (p ? p->y : q->y + out) - s->ey, (p ? p->z : q->z + out) - s->ez};
    for (int c = 0; c < 3; c++)
        at[0][c] = mid[c] - out, at[1][c] = mid[c] + out;
}

#define TURN_BOXES 432
/* When row a is to be painted among all the others (its far), if there is a time for it: what it may hide before it, what may
 * hide it after it. 0: there is none */
static struct { fix at[2][3], far; } turn_box[TURN_BOXES];      /* the boxes' room, and how far off */
static int turn_n;
static void turns_ready(const BoxScene *s)
{
    turn_n = 0;
    for (int i = 0; i < box_n && turn_n < TURN_BOXES; i++) {
        const RBox *const b = &box_list[i];
        if (b->same || (b->group && i > 0 && b[-1].group == b->group))
            continue;
        const fix m[3] = {b->x - s->ex, b->y - s->ey, b->z - s->ez};
        fix far = 0;
        for (int c = 0; c < 3; c++)
            turn_box[turn_n].at[0][c] = m[c] - FIX_ONE / 3, turn_box[turn_n].at[1][c] = m[c] + FIX_ONE / 3, far += m[c] < 0 ? -m[c] : m[c];
        turn_box[turn_n++].far = far;
    }
}

static int row_turn(const BoxScene *s, ShapeAt *a)
{
    fix room[2][3], at[2][3], least = 0, most = FIX(4096), own = 0;
    item_room(s, a, room);
    for (int c = 0; c < 3; c++)
        own += abs((room[0][c] + room[1][c]) / 2);
    const fix out = FIX(a->more) / 2 + FIX(3);          /* (what is this much nearer or farther off is in its place anyhow) */
    const fix from = own - out > 0 ? own - out : 0, to = own + out;                      /* (below 0: a row still to come) */
    for (int i = 0; i < shapes_n + turn_n; i++) {
        fix far;
        const fix (*it)[3] = at;
        if (i < shapes_n) {
            far = turn_far[i];
            if (far < from || far > to || &shapes[i] == a)
                continue;
            item_room(s, &shapes[i], at);
        } else {
            it = turn_box[i - shapes_n].at, far = turn_box[i - shapes_n].far;
        }
        if (may_hide(room, it, 0))
            most = far < most ? far : most;
        else if (may_hide(it, room, 0))
            least = far > least ? far : least;
        if (least + 6 > most)
            return 0;
    }
    a->far = own <= least + 1 ? least + 2 : own >= most - 1 ? most - 2 : own;           /* (shapes_sort goes by halves of it) */
    turn_far[a - shapes] = a->far;
    return 1;
}

static void shapes_join(const World *w, const BoxScene *s)
{
    enum { PLACES = 1024 };
    int16_t of[PLACES], may[SHAPES_SEEN];               /* (may: those that could be part of a row) */
    int n = 0, mays = 0;
    render_rows_joined = 0;
#define PLACE(X, Y, Z) (((X) * 67 + (Z) * 131 + (Y) * 13) & (PLACES - 1))
    for (int i = 0; i < shapes_n; i++) {
        ShapeAt *const a = &shapes[i];
        if (!a->id || !(shape_stairs(a->id) || shape_slab(a->id)))
            continue;
        const fix c[3] = {FIX(a->x) - s->ex, FIX(a->y) - s->ey, FIX(a->z) - s->ez}, m[3] = {c[0] + FIX_ONE / 2, c[1] + FIX_ONE / 2, c[2] + FIX_ONE / 2};
        const int64_t far = (int64_t)m[0] * m[0] + (int64_t)m[1] * m[1] + (int64_t)m[2] * m[2];
        a->look = roof_seen(roof_look(w, a->x, a->y, a->z, a->id), a->id, -c[0], -c[1], -c[2]);
        if (a->look == ~0u || far >= (int64_t)FIX(s->view) * FIX(s->view)) {
            a->far = -2;
            continue;
        }
#ifdef SPLIT
        if (!render_rows || !s->far_known || (int32_t)WIDX(a->x, a->y, a->z) == shape_target)
#endif
            continue;
        a->clear = 1;
        if (a->look & 255)
            continue;
        may[mays++] = (int16_t)i;
        if (fmul(m[0], s->v.f[0]) + fmul(m[1], s->v.f[1]) + fmul(m[2], s->v.f[2]) < FIX_FRAC(3, 2))     /* (a row past the eye: too long for the screen's numbers) */
            continue;
        if (!n++)
            memset(of, -1, sizeof of);
        int k = PLACE(a->x, a->y, a->z);
        while (of[k] >= 0)
            k = (k + 1) & (PLACES - 1);
        of[k] = (int16_t)i;
    }
    for (int i = 0; i < mays && n > 1; i++) {
        ShapeAt *const a = &shapes[may[i]];
        if (a->far < 0)
            continue;
        const int stairs = shape_stairs(a->id), z = !stairs || stairs_side(a->id) < SIDE_N;
        const uint32_t ends = (z ? 0x3030u : 0x0303u) << 8;
        /* back to where it begins, then on to its end */
        ShapeAt *at = a, *first = a;
        for (int back = 1; back >= 0; back--) {
            for (at = first;;) {
                const int x = at->x + (z ? 0 : back ? -1 : 1), q = at->z + (!z ? 0 : back ? -1 : 1);
                int k = PLACE(x, a->y, q);
                for (; of[k] >= 0; k = (k + 1) & (PLACES - 1)) {
                    const ShapeAt *const o = &shapes[of[k]];
                    if (o->x == x && o->z == q && o->y == a->y)
                        break;
                }
                ShapeAt *const o = of[k] < 0 ? 0 : &shapes[of[k]];
                if (!o || o->id != a->id || o->far < 0 || ((o->look ^ a->look) & ~ends))
                    break;
                if (back)
                    first = o;
                else
                    first->more++, first->look = (first->look & ~(ends & 0x2222u << 8)) | (o->look & (ends & 0x2222u << 8)), o->far = -2;
                at = o;
            }
        }
        if (first->more)
            first->far = -1, first->along = z ? 2 : 0;
    }
    /* those in a row out of the list */
    int to = 0, r = 0;
    int16_t *const head = may;                          /* (done with) */
    for (int i = 0; i < shapes_n; i++)
        if (shapes[i].far != -2) {
            if (shapes[i].far == -1)
                head[r++] = (int16_t)to;
            turn_far[to] = shapes[i].far;
            if (to != i)
                shapes[to] = shapes[i];
            to++;
        }
    shapes_n = to;
    if (r)
        turns_ready(s);
    for (int i = 0; i < r; i++) {
        ShapeAt *const a = &shapes[head[i]];
        const uint32_t look = a->look;
        if (row_turn(s, a)) {
            render_rows_joined += a->more;
            continue;
        }
        const int more = a->more;                       /* one by one, then */
        a->more = 0;
        for (int k = 0; k <= more; k++) {
            ShapeAt *const o = k ? &shapes[shapes_n++] : a;
            *o = *a;
            o->x += a->along ? 0 : k, o->z += a->along ? k : 0;
            o->look = look;                             /* (what lies between two of them is drawn too: nobody sees it) */
            o->far = abs(FIX(o->x) + FIX_ONE / 2 - s->ex) + abs(FIX(o->y) + FIX_ONE / 2 - s->ey) + abs(FIX(o->z) + FIX_ONE / 2 - s->ez);
            turn_far[o - shapes] = o->far;
        }
    }
#undef PLACE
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
                     lamp_map->any[LAMP_SLOT(LAMP_AT(i))] ? (lamp_gain[lamp_map->cell[LAMP_AT(i)] & 15] + 1) & ~3 : 0;     /* (in steps: fewer pictures to make) */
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
    static int order[MAXB], first[256];     /* (a group is a byte; off the stack, which is short on the chip) */
    static fix far[MAXB];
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
        for (; next < shapes_n && (i == n || turn_far[next] >= far[order[i]]); next++)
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

int render_pieces;
/* What is noted down, onto the picture, in its order. s: the scene (for its fog). */
static void quads_paint(uint16_t *fb, const World *w, const BoxScene *s)
{
    BoxScene own = *s;
    for (int i = 0; i < quad_n; i++) {
        const Quad *const q = &quads[i];
        if (q->hid || (q->shape >= 0 && shapes[q->shape].id && !shapes[q->shape].seen))
            continue;
        render_pieces++;
        if (q->shape < 0 || !shapes[q->shape].id)
            sides_paint(fb);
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
    sides_paint(fb);
    quad_n = 0;
}

/* Which sides nothing shows of, and which squares of land: of all that is noted down, the nearest first. */
static uint32_t cover[SCREEN_H][SCREEN_W / 32];         /* a bit a dot, the leftmost on top */
#define COVER_LEAST (SCREEN_W * SCREEN_H / 3)   /* dots, about, of all sides together: with less, looking costs more than it saves
                                                 * (three carts on rails: 1 ms) */

/* the dots of a side: any without one before it? They have now (keep: a side with holes, they haven't) */
static __attribute__((noinline)) int side_cover(const Quad *q, int keep)
{
    const int x[4] = {q->x[0], q->x[1], q->x[2], q->x[3]}, y[4] = {q->y[0], q->y[1], q->y[2], q->y[3]};
    RowEnd lo[SCREEN_H], hi[SCREEN_H];                  /* (the same rows from end to end as fill_quad's and fill_map's) */
    int y0, y1;
    if (!side_rows(x, y, 0, lo, hi, &y0, &y1))
        return 0;
    uint32_t any = 0;
    for (int r = y0; r <= y1; r++) {
        int from = lo[r].x, to = hi[r].x;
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
    const fix lo[3] = {at[0] - more, at[1] - more, at[2] - more}, hi[3] = {at[0] + FIX_ONE + more + (o->along ? 0 : FIX(o->more)), at[1] + FIX_ONE + more, at[2] + FIX_ONE + more + (o->along ? FIX(o->more) : 0)};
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
    land_hidden = 1;
}

/* Roofs close by: the squares of the picture they fill, with no block before them, whose land is left out (half the picture,
 * among the houses of a village). A side counts if nothing at all stands between the eye and its cell. */
int render_roofs = 1, render_roof_squares;
#ifdef SPLIT
#define ROOF_NEAR FIX(9)
static __attribute__((noinline)) void roof_cover(const BoxScene *s, const Side *o, int past)
{
    Spot p[6];
    int16_t from[SCREEN_H], to[SCREEN_H];
    int y0, y1;
    const int n = side_corners(s, o, p);
    if (n < 3 || !polygon_rows(p, n, shape_clip, from, to, &y0, &y1))
        return;
    for (int g = y0 >> 3; g <= (y1 - 1) >> 3; g++) {
        int least = SCREEN_W, most = 0;
        for (int y = g * 8 > y0 ? g * 8 : y0; y < g * 8 + 8 && y < y1; y++) {
            const int a = from[y], b = to[y] - 1;
            if (a > b)
                continue;
            least = a < least ? a : least, most = b > most ? b : most;
            uint32_t *bit = &cover[y][a >> 5], *const e = &cover[y][b >> 5], m = 0xFFFFFFFFu >> (a & 31);
            for (; bit < e; bit++, m = 0xFFFFFFFFu)
                *bit |= m;
            *bit |= m & 0xFFFFFFFFu << (31 - (b & 31));
        }
        for (int i = least >> 3; i <= most >> 3; i++)
            if (roof_deep[g][i] < past)
                roof_deep[g][i] = (uint8_t)past, roof_hue[g][i] = o->px[0x88];
    }
}

static __attribute__((noinline)) void roofs_cover(const World *w, const BoxScene *s)
{
    int any = 0;
    const int e[3] = {FLOOR(s->ex), FLOOR(s->ey), FLOOR(s->ez)};
    roof_squares = 0;
    for (int i = shapes_n - 1; i >= 0; i--) {
        const ShapeAt *const a = &shapes[i];
        if (a->far > ROOF_NEAR + FIX(a->more) / 2)
            break;
        if (!a->id || !(shape_stairs(a->id) || shape_slab(a->id)) || (int32_t)WIDX(a->x, a->y, a->z) == shape_target)
            continue;
        Sight g = {.w = w, .s = s, .e = {e[0], e[1], e[2]}};
        const fix cell[3] = {FIX(a->x) - s->ex, FIX(a->y) - s->ey, FIX(a->z) - s->ez};
        const fix more[3] = {a->along ? 0 : FIX(a->more), 0, a->along ? FIX(a->more) : 0};
        sight_far(&g, cell[0] + (FIX_ONE + more[0]) / 2, cell[1] + FIX_ONE / 2, cell[2] + (FIX_ONE + more[2]) / 2);
        int clear = 1;
        for (int k = 0; k <= a->more && clear; k++) {
            const int to[3] = {a->x + (a->along ? 0 : k), a->y, a->z + (a->along ? k : 0)};
            clear = all_clear(w, s, g.e, to, g.water);
        }
        if (!clear)
            continue;
        if (!any++)
            memset(cover, 0, sizeof cover), memset(roof_deep, 0, sizeof roof_deep);
        Side side[6];
        const int n = roof_sides(scene_at(s, a->x, a->y, a->z), a, cell, more, side);
        for (int k = 0; k < n; k++)
            if (!side[k].keyed)
                roof_cover(s, &side[k], clampi(g.past + 8, 1, 255));
    }
    if (!any)
        return;
    int all = 0;
    for (int g = 0; g < SCREEN_H / 8; g++)
        for (int i = 0; i < SCREEN_W / 32; i++) {
            uint32_t m = 0xFFFFFFFFu;
            for (int r = 0; r < 8 && m; r++)
                m &= cover[g * 8 + r][i];
            for (int k = 0; k < 4; k++) {
                const int full = (m >> (24 - k * 8) & 255) == 255;
                if (!full)
                    roof_deep[g][i * 4 + k] = 0;
                all += full;
                if (!land_hidden)
                    land_hid[g][i * 4 + k] = (uint8_t)full;
                else
                    land_hid[g][i * 4 + k] |= (uint8_t)full;
            }
        }
    render_roof_squares = roof_squares = all, land_hidden |= all;
}
#endif

/* --- the far land (far.h) -------------------------------------------------------------- */

#ifndef NO_FAR
static const FarMap *far_map;
int render_far_part;
void render_set_far(const struct FarMap *m) { far_map = m; }

/* far_lit[band][block][face]: a block's average colour seen from far off, lit and fogged;
 * faces 0 top, 1 a side along x, 2 a side along z; its bands go from VIEW_MOVE to FAR_KEPT.
 * far_wide: the same from there to the far land's edge. Never 0, which far_draw keeps for a
 * pixel not painted. */
static uint16_t far_lit[FAR_BANDS][B_FAR][4];     /* (not on the chip: 16 KB, and only what flies high reads much of it) */
#define FAR_WIDE 24
static uint16_t far_wide[FAR_WIDE][B_FAR][4];
static int far_lit_level = -1, far_wide_level = -1;
/* far_lit's first bands (all of level 0) out of the sun's light, less and less so further off */
#define FAR_SHADED ((FAR_KEPT / 2 - VIEW_MOVE) * FAR_BANDS / (FAR_KEPT - VIEW_MOVE))
static uint16_t far_dark[FAR_BANDS][B_FAR][4];
static int far_dark_key = -1;


static inline int far_leaf(uint32_t b)
{
    return b == B_LEAVES || b == B_NEEDLES || (b >= B_PALE_LEAVES && b <= B_RUST_LEAVES) || b == B_BLOSSOM_LEAVES || b == B_DARK_LEAVES;
}

/* Does its top hang over its sides, by a row where a step has two or more? */
static inline int far_lip(uint32_t b)
{
    return b == B_GRASS || b == B_SNOW || b == B_DRY_GRASS;
}

/* The tables' colours are of the lightest a block gets: FAR_EVEN steps over its average. A
 * place is 0 to FAR_STEPS steps darker than that, by its own grain (0 to 2) and by how the
 * land lies to the light (0 to 3). Its fourth colour is that step, to take away as a whole:
 * so no part of it may be more than any of the three has, FAR_STEPS times over. */
#define FAR_EVEN 2
#define FAR_STEPS 5
#define FAR_ROOM 8                       /* (and no darker than three eighths of it) */
static uint16_t far_step(const uint16_t *c, const int *step, int band, int b0)
{
    /* (rounded a little differently from one stretch of distance to the next, and from block to
     * block: at dusk they lose a step one after the other, not all at once) */
    const int odd = (((band >> 1) * 3 + b0 * 5) & 7) * 6 - 21;
    int top[3] = {31, 63, 31}, best = 1 << 30;
    for (int i = 0; i < 3; i++) {
        const int now[3] = {c[i] >> 11, c[i] >> 5 & 63, c[i] & 31};
        for (int k = 0; k < 3; k++)
            top[k] = now[k] / FAR_ROOM < top[k] ? now[k] / FAR_ROOM : top[k];
    }
    /* so few bits a colour: of a little more and a little less, the one that keeps its hue
     * (or grey rock's shades were purple and green) */
    uint16_t found = 0;
    for (int t = 6; t <= 11; t++) {                     /* in eighths of the step asked for */
        const int r = (step[0] * t + 32 + odd) >> 6, g = (step[1] * t + 16 + odd / 2) >> 5, b = (step[2] * t + 32 + odd) >> 6;
        if (r > top[0] || g > top[1] || b > top[2])
            break;
        const int er = r * 64 - step[0] * t, eg = g * 32 - step[1] * t, eb = b * 64 - step[2] * t;
        const int off = 2 * (abs(er - eg) + abs(eg - eb) + abs(er - eb)) + abs(t - 8) * (step[1] + 2);
        if (off < best)
            best = off, found = (uint16_t)(r << 11 | g << 5 | b);
    }
    return found;
}

/* c FAR_EVEN steps lighter, as far as there is room */
static inline uint16_t far_lighter(uint32_t c, uint32_t step)
{
    const uint32_t r = (c >> 11) + FAR_EVEN * (step >> 11), g = (c >> 5 & 63) + FAR_EVEN * (step >> 5 & 63),
                   b = (c & 31) + FAR_EVEN * (step & 31);
    return (uint16_t)((r < 31 ? r : 31) << 11 | (g < 63 ? g : 63) << 5 | (b < 31 ? b : 31));
}

__attribute__((noinline)) static void far_colours(const DayColours *d, uint16_t (*lit)[B_FAR][4], int bands,
                                                  int from, int to)
{
    static const int shade[3] = {256, 208, 172};
    int step[FAR_WIDE][3], fog[FAR_WIDE], blend[2][FAR_WIDE], tint[3][3];
    for (int band = 0; band < bands; band++) {
        const int dist = from + (to - from) * (2 * band + 1) / (2 * bands);
        fog[band] = open_fog(dist * 16);
        /* a step's side runs into its top as it gets too small to see: dirt under
         * grass or snow would else be stripes that shimmer (none of the top's
         * colour at 50 blocks, two thirds from 130 on; later where it hangs over
         * the side and is drawn so, far_lip) */
        blend[0][band] = clampi((dist - 50) * 2, 0, 170), blend[1][band] = clampi((dist - 88) * 4, 0, 170);
    }
    for (int f = 0; f < 3; f++)
        for (int k = 0; k < 3; k++)
            tint[f][k] = FACE_TINT[f ? f + 1 : 0][k];
    for (int b = 0; b < B_FAR; b++) {
        const int *const mixes = blend[far_lip(b)], leafs = far_leaf(b);
        int tops[3], sides[3];
        for (int k = 0; k < 3; k++)
            sides[k] = src[BLOCK_TEX[b][1]][LOD_FLAT][0][k], tops[k] = src[BLOCK_TEX[b][0]][LOD_FLAT][0][k];
        for (int f = 0; f < 3; f++) {
            const int t = BLOCK_TEX[b][f == 0 ? 0 : 1], glows = tex_glows(t) != 0;
            const int *const light = t == TEX_GLASS ? d->window : d->light;
            int mix = -1, own[3] = {0, 0, 0}, dark[3] = {0, 0, 0};    /* without the fog: the same for most bands */
            for (int band = 0; band < bands; band++) {
                const int haze = fog[band];
                int c[3];
                for (int k = 0; k < 3 && mix != mixes[band]; k++) {
                    const int side = sides[k], top = tops[k], mixed = side + (top - side) * mixes[band] / 256;
                    if (f || mix < 0) {
                        own[k] = clampi((f ? mixed : top) * shade[f] / 256 * tint[f][k] / 256, 0, 255);
                        if (!glows)
                            own[k] = own[k] * light[k] / 256;
                    }
                    if (f == 0) {
                        /* a step darker or lighter: a thirteenth (leaves: a seventeenth) of the top's colour and the side's,
                         * halfway (less of what is near white) */
                        const int room = clampi((255 - own[k]) / 2, 8, 255);
                        const int both = own[k] + (glows ? own[k] : mixed * d->light[k] / 256);
                        const int s = leafs ? both / 34 : both / 26;         /* (by what is known here: a division by either is a call) */
                        dark[k] = b == B_WATER ? 0 : s < room ? s : room;
                    }
                }
                mix = mixes[band];
                for (int k = 0; k < 3; k++) {
                    if (f == 0 && !(band & 1))
                        step[band][k] = dark[k] * (256 - haze) / 256;        /* (each does for two: they take the time) */
                    c[k] = own[k] + (d->fog[k] - own[k]) * haze / 256;
                }
                const uint16_t v = RGB(c[0], c[1], c[2]);
                lit[band][b][f] = v;
                if (f == 2) {
                    /* (the average is as it was, whatever the step: or it would jump at dusk) */
                    const uint16_t s = band & 1 ? lit[band - 1][b][3] : far_step(lit[band][b], step[band], band, b);
                    for (int i = 0; i < 3; i++) {
                        const uint16_t on = far_lighter(lit[band][b][i], s);
                        lit[band][b][i] = on ? on : 1;
                    }
                    lit[band][b][3] = s;
                }
            }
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

/* The slope of a row no land reaches: over the highest land from the nearest far cell, and times
 * FAR_BLOCKS still a fix (100 went round to less than nothing past 327 blocks: from high up the
 * land was painted on over the top of the screen, into whatever lay before it). */
#define FAR_NEVER FIX(16)

/* paint column rows upwards from y while a surface at rise h, seen at s, covers them */
#define FAR_PAINT(y, h, s, c)                                                      \
    while ((h) > fmul((s), slope[(y) - 1])) {                                      \
        --(y);                                                                     \
        if (!fcol[y])                                                              \
            fcol[y] = (c);                                                         \
    }
/* ... a side: each block up it by its own grain, d a step */
#define FAR_PAINT_SIDE(y, h, s, c, d)                                              \
    for (fix up_; (h) > (up_ = fmul((s), slope[(y) - 1]));) {                      \
        --(y);                                                                     \
        if (!fcol[y])                                                              \
            fcol[y] = (uint16_t)((c) - (d) * FAR_GRAIN(up_));                      \
    }
/* the grain, 0 to 2, of the block at rise up of the cell whose dice are thrown */
#define FAR_GRAIN(up) (((dice >> (((up) + eye) >> (FIX_SHIFT - 1 + cs) & 30) & 3) + 1) >> 1)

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

/* a level 0 cell's column in the shade (shade_at), from the walk's word */
#define FAR_COL(at) (((at) & 0xFC) << 8 | ((at) >> 16 & 0xE7) | ((at) & 3) << 3 | ((at) >> 11 & 0x300))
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
 * row painted. *sea: down to it from *low there is nothing but water (*low: none), and that is
 * painted without the sky in it when plain: mirror_draw does it. sea[1], sea[2]: the lowest and
 * the highest row of water behind an island (0: none). Returns whether land further on could show. ask: tiles hidden whole are crossed
 * without a look (from over all the land hardly any are, and the asking costs: two copies, for a question more
 * in this loop is a register less all through it). */
static inline __attribute__((always_inline)) int
far_walk(const int ask, const FarWalk *q0, uint16_t *fcol, fix dx, fix dz, fix ilen, fix s, int l0, int l1, int vs, int *low, int *top,
         int *sea, const int plain)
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
        const int cs = l, tl = FAR_TLOG[l];
#define FAR_TILE_OF(AT, TL) (((AT) >> (TL) & (FAR_N - 1) >> (TL)) | ((AT) >> (16 + (TL)) & (FAR_N - 1) >> (TL)) * FAR_TILES)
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
            if (!ask) {
                for (;;) {
                    s_next = snx < snz ? snx : snz;
                    cell = map[FAR_AT(at)];
                    h = (fix)(cell >> 25 << 16) - eye;
                    if (h > fmul(q < 0 ? s_next : s, q))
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
                const int short_steps = (tcx | tcz) < 1 << 26;      /* (sixteen of them fit in a fix) */
                uint32_t seen = 0xFFFFFFFFu; /* the tile last asked (since something was painted: it may be hidden now) */
                for (;;) {
                s_next = snx < snz ? snx : snz;
                cell = map[FAR_AT(at)];
                h = (fix)(cell >> 25 << 16) - eye;               /* its highest */
                if (h > fmul(q < 0 ? s_next : s, q))
                    break;
                if ((at ^ seen) & tile) {
                    seen = at;
                    const int t = highest[FAR_TILE_OF(at, tl)];
                    const fix rise = FIX(t) - eye;
                    if (t && rise <= fmul(s, q)) {
                        if (short_steps) {
                            /* where it leaves the tile: only the crossings the other way have to be counted */
                            const int in = (1 << tl) - 1, jx = at & in, jz = at >> 16 & in;
                            const int nx = dx > 0 ? in - jx : jx, nz = dz > 0 ? in - jz : jz;
                            const fix lx = snx + nx * tcx, lz = snz + nz * tcz;
                            if (q < 0 && rise > fmul(lx < lz ? lx : lz, q))
                                goto cell_done;              /* (looking down, its far end has to be hidden too) */
                            if (lx < lz) {
                                if (lx < s_stop) {
                                    for (; snz <= lx; snz += tcz)
                                        at += stz;
                                    at += (uint32_t)(nx + 1) * stx, s = lx, snx = lx + tcx, face = 1;
                                    continue;
                                }
                            } else if (lz < s_stop) {
                                for (; snx < lz; snx += tcx)
                                    at += stx;
                                at += (uint32_t)(nz + 1) * stz, s = lz, snz = lz + tcz, face = 2;
                                continue;
                            }
                        } else if (q < 0) {
                            goto cell_done;
                        }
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
cell_done:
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
            int next_face;
            uint32_t dice = (at & 0x00FF00FFu) * 0x9E3779B1u;     /* (the same from wherever it is walked to) */
            dice ^= dice >> 16;
            /* in the shade? its top, and the side towards us (the cell just crossed) */
            const uint8_t *const sh = l == 0 ? q0->shade : 0;
            const int up4 = (int)(cell >> 25) * 4 + 2;
            int top_dark = 0, side_dark = 0;
            if (sh) {
                top_dark = up4 < sh[FAR_COL(at)];
                side_dark = face && up4 - 4 < sh[FAR_COL(at - (face == 1 ? stx : stz))];
            }
            const uint32_t b = FAR_BLOCK(cell);
            /* water just like it that follows is drawn with it, as one */
            #define FAR_ALIKE (s_next < s_stop && s_next < band_next && map[FAR_AT(at)] == cell &&   \
                               (!sh || (up4 < sh[FAR_COL(at)]) == top_dark))
            #define FAR_STEP                                                       \
                s_next = snx < snz ? snx : snz;                                    \
                if (snx < snz)                                                     \
                    snx += tcx, at += stx, next_face = 1;                          \
                else                                                               \
                    snz += tcz, at += stz, next_face = 2;
            FAR_STEP
            if (b == B_WATER)
                while (FAR_ALIKE) {
                    FAR_STEP
                }
            const uint16_t (*const tops)[4] = top_dark ? far_dark[0] + (lit - far_lit[0]) : lit;
            const uint16_t (*const sides)[4] = side_dark ? far_dark[0] + (lit - far_lit[0]) : lit;
            int y = ybuf;
            if (!FAR_LO(cell) && high == ybuf && b != B_WATER) {
                /* most cells: no crown on it, none painted higher up: its side (what
                 * is deep under the top, then the top's own), then its top */
                if (h > fmul(s, q)) {
                    fix up;
                    if (h - FIX(FAR_SKIN) > fmul(s, q)) {
                        const uint16_t *const k = sides[far_under(b)];
                        const uint32_t d = k[3], c = k[face] - d * FAR_LIE(cell);
                        while (h - FIX(FAR_SKIN) > (up = fmul(s, slope[y - 1])))
                            fcol[--y] = (uint16_t)(c - d * FAR_GRAIN(up));
                    }
                    const uint16_t *const k = sides[b];
                    const uint32_t d = k[3], c = k[face] - d * FAR_LIE(cell);
                    const int foot = y - 1;
                    while (h > (up = fmul(s, slope[y - 1])))
                        fcol[--y] = (uint16_t)(c - d * FAR_GRAIN(up));
                    if (y < foot && l == 0 && far_lip(b))    /* grass and snow hang over it */
                        fcol[y] = (uint16_t)(tops[b][0] - tops[b][3] * FAR_EVEN);
                }
                const uint16_t *const k = tops[b];
                const uint32_t d = k[3], c = k[0] - d * FAR_LIE(cell);
                fix rise = slope[y - 1];
                for (;;) {
                    if (h > fmul(s_next, rise)) {
                        const uint16_t own = (uint16_t)(c - d * (((dice & 3) + 1) >> 1));
                        do {
                            fcol[--y] = own;
                            rise = slope[y - 1];
                        } while (h > fmul(s_next, rise));
                    }
                    /* cells just like it that follow (plains, a hill's wide steps) show
                     * nothing but more of its top, each with a grain of its own */
                    if (!FAR_ALIKE)
                        break;
                    dice = (at & 0x00FF00FFu) * 0x9E3779B1u;
                    dice ^= dice >> 16;
                    FAR_STEP
                }
                high = y;
                goto painted;
            }
            const fix g = FIX(FAR_Y(cell) + 1) - eye;                /* the ground */
            /* the side towards us: what is deep under the top, then under it (water's is never seen:
             * where the rays stopped in the middle of it, it drew a dark line across the sea) */
            if (b != B_WATER && g > fmul(s, q)) {
                const uint32_t lie = FAR_LO(cell) ? FAR_LEVEL : FAR_LIE(cell);
                if (g - FIX(FAR_SKIN) > fmul(s, q)) {
                    const uint16_t *const k = sides[far_under(b)];
                    FAR_PAINT_SIDE(y, g - FIX(FAR_SKIN), s, k[face] - k[3] * lie, k[3])
                }
                const uint16_t *const k = sides[b];
                FAR_PAINT_SIDE(y, g, s, k[face] - k[3] * lie, k[3])
            }
            if (FAR_LO(cell)) {
                /* a crown over it: its side, then its top; below it the trunk or a gap */
                const fix lo = g + FIX(FAR_LO(cell) - 1), up = FIX(FAR_TOP(cell)) - eye;
                const uint16_t *const leaf = sides[FAR_LEAF(cell)];
                int yc = y;
                if (FAR_TRUNK(cell)) {
                    const uint16_t c = (uint16_t)(sides[B_LOG][face] - FAR_EVEN * sides[B_LOG][3]);
                    FAR_PAINT(yc, lo, s, c)
                } else {
                    while (lo > fmul(s, slope[yc - 1]))
                        yc--;
                }
                const int y1 = yc;
                /* (every other height of tree a little darker, or a wood is all one colour) */
                const uint32_t clump = FAR_TOP(cell) & 1 ? 2 : 1, d = leaf[3];
                const uint16_t *const kt = tops[FAR_LEAF(cell)];
                const uint16_t ct = (uint16_t)(kt[0] - kt[3] * (clump + (((dice & 3) + 1) >> 1)));
                FAR_PAINT_SIDE(yc, up, s, leaf[face] - d * clump, d)
                FAR_PAINT(yc, up, s_next, ct)
                if (yc < y1 && yc < high)
                    high = yc;
            }
            if (g > fmul(s_next, slope[y - 1])) {
                if (b == B_WATER) {
                    const int open = y == *sea;
                    while (g > fmul(s_next, slope[y - 1])) {
                        --y;
                        if (!fcol[y])
                            fcol[y] = q0->sheen[y >> vs] && !(plain && open) ? sheen_mix(tops[b][0], q0->refl[y >> vs], q0->sheen[y >> vs]) | 1
                                                      : tops[b][0];
                    }
                    if (open)
                        *sea = y;
                    else if (y < ybuf)
                        sea[1] = sea[1] ? sea[1] : ybuf - 1, sea[2] = y;
                } else {
                    const uint16_t *const k = (sh && FAR_LO(cell) ? far_dark[0] + (lit - far_lit[0]) : tops)[b];
                    const uint16_t c = (uint16_t)(k[0] - k[3] * ((FAR_LO(cell) ? FAR_LEVEL : FAR_LIE(cell)) + (((dice & 3) + 1) >> 1)));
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
static struct Kept { fix x, z, y; unsigned made; int16_t level; uint8_t on, top, sea; } kept_at[KEPT_N];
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
    int low = KEPT_ROWS, top = KEPT_ROWS, sea[3] = {KEPT_ROWS, 0, 0};
    memset(fcol, 0, sizeof kept[i]);
    far_walk(1, q, fcol, dx ? dx : 1, dz ? dz : 1, FIX_ONE, FIX(FAR_KEPT), 2, 3, 0, &low, &top, sea, 0);
    kept_at[i] = (struct Kept){q->x, q->z, q->eye, q->m->made, (int16_t)level, 1, (uint8_t)top, (uint8_t)sea[0]};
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
                     int scale, int view, int mirror)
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
        slope[row] = flat > FIX_FRAC(1, 16) ? fmul(vy - vy0, q) : FAR_NEVER;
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
                for (int i = 0; i < 3; i++) {           /* (their averages, till below) */
                    const uint32_t v = far_lit[band][b][i] - FAR_EVEN * far_lit[band][b][3];
                    far_dark[band][b][i] = self_lit[b] ? (uint16_t)v : (uint16_t)shade2(v);
                }
        }
        for (int band = 0; band <= FAR_SHADED; band++)
            for (int b = 0; b < B_FAR; b++) {
                const uint32_t s = far_lit[band][b][3];
                const int step[3] = {(int)(s >> 11) << 3, (int)(s >> 5 & 63) << 2, (int)(s & 31) << 3};
                const uint16_t t = band & 1 ? far_dark[band - 1][b][3] : far_step(far_dark[band][b], step, band, b);
                for (int i = 0; i < 3; i++) {
                    const uint16_t on = far_lighter(far_dark[band][b][i], t);
                    far_dark[band][b][i] = on ? on : 1;
                }
                far_dark[band][b][3] = t;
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
            slope[top_sky - 1] = FAR_NEVER;       /* painting up a column stops here by itself */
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
        int sea[3] = {ybuf, 0, 0};
        if (far_walk(ask, &q, fcol, dx, dz, ilen, s, 0, keep ? 1 : FAR_LEVELS - 1, vs, &ybuf, &high, sea, mirror) && keep) {
            /* what lies past it, as it was drawn into the ring */
            const uint16_t *const c = kept[dir[col]];
            const int c_top = kept_at[dir[col]].top, c_sea = kept_at[dir[col]].sea;
            while (ybuf > top_sky) {
                int r = KEPT_UP - 1 - (slope[ybuf - 1] >> KEPT_SLOPE);
                if (r < c_top)
                    break;
                r = r < KEPT_ROWS ? r : KEPT_ROWS - 1;
                if (r >= c_sea) {
                    if (ybuf == sea[0])
                        sea[0]--;
                    else
                        sea[1] = sea[1] ? sea[1] : ybuf - 1, sea[2] = ybuf - 1;
                }
                --ybuf;
                if (!fcol[ybuf])
                    fcol[ybuf] = c[r];
            }
            high = ybuf < high ? ybuf : high;
        }
        if (high > low_sky)
            continue;                    /* nothing painted */
        if (mirror && sea[0] <= low_sky) {
            /* the sea out there mirrors its shore as the water near by does (mirror_draw) */
            const uint8_t *const mk = far_mask + (col >> 3) * rh;
            uint32_t *const to = wet + (col >> 5);
            if (sea[1])
                mirror_end[col] = (int16_t)(sea[1] >> vs), mirror_fold[col] = (int16_t)(2 * (sea[2] >> vs) - 1);
            for (int row = (sea[0] + vs) >> vs; row <= low_sky >> vs; row++)
                to[row * (rw / 32)] |= (uint32_t)(mk[row] >> (col & 7) & 1) << (col & 31);
            if (vs && (sea[0] & 1))      /* (half a row of it: by itself) */
                fcol[sea[0]] = sheen_mix(fcol[sea[0]], row_refl[sea[0] >> 1], row_sheen[sea[0] >> 1]) | 1;
        }
        far_tops[col & 7] = (int16_t)high, far_lows[col & 7] = (int16_t)low_sky;
    }
    far_strip(fb, rw - 8, rh, scale);
}

/* An eye well over the land looks down on nearly everything; one on high ground (a meadow on a plateau) doesn't: there the
 * hills hide as much as anywhere (25,000 cells walked for the 1,900 that showed) */
#define FAR_HIGH 40
#define FAR_ALOFT 12
static __attribute__((noinline)) void far_draw_high(uint16_t *fb, const FarMap *m, const Camera *cam, const DayColours *d, fix fx, fix fy,
                     fix fz, fix rx, fix rz, fix ux, fix uy, fix uz, fix k, int rw, int rh,
                     int scale, int view, int mirror)
{
    far_draw_of(0, fb, m, cam, d, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view, mirror);
}

static __attribute__((noinline)) void far_draw_low(uint16_t *fb, const FarMap *m, const Camera *cam, const DayColours *d, fix fx, fix fy,
                     fix fz, fix rx, fix rz, fix ux, fix uy, fix uz, fix k, int rw, int rh,
                     int scale, int view, int mirror)
{
    far_draw_of(1, fb, m, cam, d, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view, mirror);
}

static void far_draw(const World *w, uint16_t *fb, const FarMap *m, const Camera *cam, const DayColours *d, fix fx, fix fy,
                     fix fz, fix rx, fix rz, fix ux, fix uy, fix uz, fix k, int rw, int rh,
                     int scale, int view, int mirror)
{
    const int gx = FLOOR(cam->x), gz = FLOOR(cam->z), ground = world_loaded(w, gx, gz) ? w->cols[COL_AT(gx, gz)] : 0;
    (cam->y > FIX(FAR_HIGH) && cam->y > FIX(ground + FAR_ALOFT) ? far_draw_high : far_draw_low)(fb, m, cam, d, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view, mirror);
}
#else
void render_set_far(const struct FarMap *m) { (void)m; }
#endif

int render_boxes_later, render_boxes_left;

static int shapes_ready;         /* found, joined and sorted already, before the land */
static BoxScene early;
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
    bs.far_known = (far_known && !memcmp(&far_from, cam, sizeof far_from)) || over < 0 || !fb;       /* (it will be, by the time they are painted) */
#endif
    static int clip[4];
    clip[0] = clip[1] = 0, clip[2] = SCREEN_W - 1, clip[3] = SCREEN_H - 1;
    render_shapes_drawn = 0;
    shape_clip = clip;
    if (boxes_noted) {
        boxes_noted = 0;
        if (crack.stage > 0)
            draw_crack(fb, w, &bs);
        shapes_look(w, &bs);
        quads_paint(fb, w, &bs);
        return;
    }
    if (!shapes_ready)
        shapes_find(w, &bs, bs.view);
    if (shapes_n && over > 0) {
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
    if (!shapes_ready) {
        sprites_find(&bs);
        if (shapes_n)
            shapes_join(w, &bs), shapes_sort();
    }
#ifdef SPLIT
    if (over < 0) {
        shapes_ready = 1, early = bs;
        return;
    }
#endif
    shapes_ready = 0;
    quad_fb = fb, quad_world = w, quad_over = 0;
    if (fb && crack.stage > 0)
        draw_crack(fb, w, &bs);
    if (fb)
        shapes_look(w, &bs);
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

/* ---- the beacons' lights ---- */

typedef struct {
    const World *w;
    const Camera *cam;
    const View *v;
    fix dx, dz;                          /* to its foot, across the land */
    fix fa, ua;                          /* ... along the view and up it */
    fix low, high;                       /* what is to be seen of it, from the eye's height */
    fix flat;                            /* how far, across the land */
    fix part;                            /* this strip of it: so far to the right of its middle, in blocks */
} BeamSight;
#define BEAM_NEAR FIX(24)                /* so far blocks are looked for one by one; past it by the columns' heights */
#define BEAM_HIGH FIX(420)

/* where row y meets it: how high over the eye, and how far along the view; 0: nowhere */
static int beam_at(const BeamSight *s, int y, fix *up, fix *along)
{
    const fix t = (SCREEN_H / 2 - y) * PIX_K - PIX_K / 2;
    const fix den = s->v->u[1] - fmul(t, s->v->f[1]), num = fmul(t, s->fa) - s->ua;
    if ((den < 0 ? -den : den) < FIX_FRAC(1, 16))
        return 0;
    const fix h = over(den < 0 ? -num : num, box_recip(den < 0 ? -den : den));
    *up = h, *along = s->fa + fmul(h, s->v->f[1]);
    return h >= s->low && h <= s->high && *along > FIX_FRAC(1, 8);
}

/* is row y of it in sight, past the blocks close by? */
static int beam_seen(const BeamSight *s, int y)
{
    fix up, along;
    if (!beam_at(s, y, &up, &along))
        return 0;
    const fix x = s->dx + fmul(s->v->r[0], s->part), z = s->dz + fmul(s->v->r[2], s->part);
    const fix far = (fix)isqrt64((uint64_t)((int64_t)x * x + (int64_t)up * up + (int64_t)z * z));
    fix reach = far - FIX_ONE / 2;
    if (reach <= 0)
        return 1;
    const uint32_t r = box_recip(far);
    if (reach > BEAM_NEAR)
        reach = BEAM_NEAR;
    return !world_pick(s->w, s->cam->x, s->cam->y, s->cam->z, over(x, r), over(up, r), over(z, r), reach).hit;
}

/* how high over the eye the land up to it hides it, past `from` */
static fix beam_over_land(const BeamSight *s, fix from)
{
    fix best = -FIX(WORLD_H * 4);
    if (s->flat <= from)
        return best;
    const uint32_t r = box_recip(s->flat);
    const fix ux = over(s->dx, r), uz = over(s->dz, r);
    for (fix t = from; t < s->flat - FIX_ONE; t += FIX_ONE) {
        const int x = FLOOR(s->cam->x + fmul(ux, t)), z = FLOOR(s->cam->z + fmul(uz, t));
        int top;
        if (world_loaded(s->w, x, z))
            top = s->w->cols[COL_AT(x, z)];
#ifndef NO_FAR
        else if (far_map && far_ready(far_map, 1, s->cam->x, s->cam->z) > FLOOR(t))
            top = FAR_TOP(far_map->lv[1].cell[far_slot(x >> 1, z >> 1)]);
#endif
        else
            continue;
        const fix lift = fmul(over(FIX(top) - s->cam->y, box_recip(t)), s->flat);
        if (lift > best)
            best = lift;
    }
    return best;
}

static __attribute__((noinline)) void draw_beam(uint16_t *fb, const World *w, const Camera *cam, const View *v, const RBeam *b)
{
    BeamSight s = {.w = w, .cam = cam, .v = v, .dx = b->x - cam->x, .dz = b->z - cam->z};
    s.flat = (fix)isqrt64((uint64_t)((int64_t)s.dx * s.dx + (int64_t)s.dz * s.dz));
    const int clear = 256 - clampi((FLOOR(s.flat) - 112) * 256 / 48, 0, 256);      /* (it fades out far off) */
    s.fa = fmul(s.dx, v->f[0]) + fmul(s.dz, v->f[2]), s.ua = fmul(s.dx, v->u[0]) + fmul(s.dz, v->u[2]);
    const fix side = fmul(s.dx, v->r[0]) + fmul(s.dz, v->r[2]);
    if (!clear || s.flat < FIX_ONE / 2 || (s.fa < FIX(-1) && (v->f[1] < 0 ? -v->f[1] : v->f[1]) < FIX_FRAC(1, 4)))
        return;
    /* on the move the rays know how far the land is at every dot (63 blocks at most): nothing else to look along */
#ifdef SPLIT
    const int known = far_known && !memcmp(&far_from, cam, sizeof far_from);
#else
    const int known = 0;
#endif
    const fix land = beam_over_land(&s, known ? (fix)(far_end << 14) - FIX_ONE : BEAM_NEAR);      /* (past the rays' end: the columns) */
    s.low = b->y - cam->y, s.high = BEAM_HIGH;
    if (land > s.low)
        s.low = land;
    /* it is square: how wide that looks from here, and where the edge between its two sides is */
    const uint32_t rf = box_recip(s.flat);
    const fix east = over(s.dx, rf), north = over(s.dz, rf), ct = fcos(b->turn), st = fsin(b->turn);
    const fix c = fmul(ct, north) + fmul(st, east), n = fmul(st, north) - fmul(ct, east), ac = c < 0 ? -c : c, an = n < 0 ? -n : n;
    const fix half = ac + an, edge = (c < 0) == (n < 0) ? an - ac : ac - an;           /* (in halves of its width) */
    const int strips = known ? 1 : s.flat < FIX(4) ? 5 : s.flat < FIX(10) ? 3 : 1;
    int8_t seen[5], next[5];
#define WIDE(R, G, B) ((RGB(R, G, B) | (uint32_t)RGB(R, G, B) << 16) & 0x07E0F81Fu)
    const int lr = (b->r * 2 + 255) / 3, lg = (b->g * 2 + 255) / 3, lb = (b->b * 2 + 255) / 3;
    const uint32_t pale = WIDE(b->r, b->g, b->b), left = WIDE(lr, lg, lb), right = WIDE(lr - 12, lg - 12, lb - 12);
#undef WIDE
    for (int q = 0; q < strips; q++)
        seen[q] = -1;
    for (int y = 0; y < SCREEN_H; y++) {
        if (y % 4 == 0 && !known) {
            for (int q = 0; q < strips; q++) {
                s.part = strips > 1 ? fmul(half, FIX_FRAC(3, 10)) * (2 * q - strips + 1) / strips : 0;
                if (seen[q] < 0)
                    seen[q] = (int8_t)beam_seen(&s, y);
                else
                    seen[q] = next[q];
                next[q] = (int8_t)beam_seen(&s, y + 4);
            }
        }
        fix up, along;
        if (!beam_at(&s, y, &up, &along))
            continue;
        const uint32_t r = box_recip(along);
        const fix across = over(side, r);
        if (across > FIX(3) || across < -FIX(3))
            continue;
        const int mid = SCREEN_W / 2 + pix_of(across);
        int out = pix_of(over(fmul(half, FIX_FRAC(3, 10)), r)), in = pix_of(over(fmul(half, FIX_FRAC(2, 10)), r));
        const int fold = mid + pix_of(over(fmul(edge, FIX_FRAC(2, 10)), r));
        if (out < 1)
            out = 1;
        /* light runs up it, near by */
        static const uint8_t RUN[8] = {0, 10, 22, 12, 4, 18, 8, 26};
        const int run = along < FIX(40) ? RUN[(FLOOR(up + cam->y) * 2 - b->turn / 64) & 7] : 12;
        uint16_t *const row = fb + y * SCREEN_W;
        const uint32_t rim = (uint32_t)((84 + run) * clear) >> 11, core = (uint32_t)((204 + run) * clear) >> 11;     /* (of 32) */
        const int c0 = mid - in, c1 = mid + in;
#define GLOW(X) do {                                                                             \
            const int in_ = (X) >= c0 && (X) <= c1;                                              \
            const uint32_t a_ = in_ ? core : rim, d_ = row[X];                                   \
            const uint32_t p_ = (((d_ | d_ << 16) & 0x07E0F81Fu) * (32 - a_) + (in_ ? (X) < fold ? left : right : pale) * a_) >> 5 & 0x07E0F81Fu; \
            row[X] = (uint16_t)(p_ | p_ >> 16);                                                  \
        } while (0)
#ifdef SPLIT
        if (known) {
            const int x1 = clampi(mid + out + 1, 0, SCREEN_W), least = clampi((along - FIX_ONE / 2) >> 14, 0, (int)far_end);
            const uint8_t *const far = ray_far[y >> 1];
            for (int x = clampi(mid - out, 0, SCREEN_W); x < x1; x++)
                if (far[x >> 1] >= least)
                    GLOW(x);
            continue;
        }
#endif
        for (int q = 0; q < strips; q++) {
            int now = seen[q];
            if (seen[q] != next[q] && y % 4) {
                s.part = strips > 1 ? fmul(half, FIX_FRAC(3, 10)) * (2 * q - strips + 1) / strips : 0;
                now = beam_seen(&s, y);
            }
            if (!now)
                continue;
            const int x0 = clampi(mid - out + 2 * out * q / strips, 0, SCREEN_W), x1 = clampi(mid - out + 2 * out * (q + 1) / strips + (q == strips - 1), 0, SCREEN_W);
            for (int x = x0; x < x1; x++)
                GLOW(x);
        }
#undef GLOW
    }
}

void render_boxes_over(uint16_t *fb, const World *w, const Camera *cam)
{
    see_through(cam);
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

int render_stack_full;
/* The stack a picture is drawn with is on the chip as well, when the hot tables are: its top KB or two is
 * missed as often as they are. The deepest there is takes 9.0 KB (gcc -fcallgraph-info=su), and a word at the
 * far end tells if it was ever more. */
#if defined __arm__ && defined _TINSPIRE && defined SPLIT
#define CHIP_STACK 10240
#define STACK_END 0x57ACCE5Du
#define UNUSED __attribute__((unused))
static uint32_t *chip_stack;
typedef struct { uint16_t *fb; const World *w; const Camera *cam; int scale; int32_t target; int part, parts; } PartArgs;

static __attribute__((noinline)) void part_on_chip(const PartArgs *a) { draw_part(a->fb, a->w, a->cam, a->scale, a->target, a->part, a->parts); }

static __attribute__((naked, noinline)) void on_stack(UNUSED uint32_t *top, UNUSED void (*f)(const PartArgs *), UNUSED const PartArgs *a)
{
    __asm__ volatile("push {r4, lr}\n"
                     "mov r4, sp\n"
                     "mov sp, r0\n"
                     "mov r0, r2\n"
                     "blx r1\n"
                     "mov sp, r4\n"
                     "pop {r4, pc}");
}
#endif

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
#ifdef CHIP_STACK
    if (chip_stack) {
        const PartArgs a = {fb, w, cam, scale, target, part, parts};
        chip_stack[0] = STACK_END;
        on_stack(chip_stack + (CHIP_STACK - render_lay_chip_stack) / 4, part_on_chip, &a);
        if (chip_stack[0] != STACK_END)
            render_stack_full = 1, chip_stack = 0;
        return;
    }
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
    see_through(cam);
    if (!part)
        places_seek(w, scale != 2, cam->x, cam->z);        /* (a picture that stays up is right from the start) */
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
        soft_far = scale == 1 ? 3 * SOFT_FAR : SOFT_FAR;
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
        memset(wet, 0, (size_t)(rw / 8 * rh)), memset(mirror_end, 0x80, sizeof mirror_end);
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
    else if (!day_work && job_n)
        job_step(4);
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
    band_now = cave && dark_now ? band_dark : cave ? (cave_realm == REALM_EMBER ? band_ember : band_cave) : r.skip_water ? band_water : in_end ? band_end : band_open;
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
    rows_set(lit_now == lit_open ? 0 : lit_now == lit_sharp ? 2 : 1);
    {
        /* a picture made in parts is one to stand still: its tables as they were built, and its own dots move (live) */
        const int set = lit_now == lit_open ? 0 : lit_now == lit_sharp ? 2 : 1;
        const int stays = parts > 1 || render_boxes_later;
        wave_still[set] = stays;
        if (!stays || wind_ms < 0)
            wind_held_ms = wind_ms, wind_held = wind_now;
        waves_step(set, set == 0 ? lit_open : set == 1 ? lit_cave : lit_sharp);
        if (!part)
            live.hit_ok = stays && scale == 1 && wave_ms >= 0 && inside && !r.skip_water && !live_room();
        if (!part && live.hit_ok)
            memset(live.hit, 0, SCREEN_W * SCREEN_H);
        live.hit_ok &= stays && wave_ms >= 0 && inside;
    }
    if (job_n && job_now) {
        job_set(lit_now == lit_open ? 0 : lit_now == lit_sharp ? 2 : 1, 1000);
        if (lamps_on)
            job_set(3, 1000);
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
        RowRays *const rays = hot_rows->rays, *const half = row_half;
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
        const int now = render_fill && !(render_boxes_later && !r.skip_water);
        shape_target = target, render_roof_squares = 0;
        const int roofs = now && render_roofs && !r.skip_water && shapes_near(w, cam);
        if (roofs)
            boxes_now(0, w, cam, cave, shut, &dc, fx, fy, fz, rx, rz, ux, uy, uz, -1);
        if (box_n > 0 && now && boxes_big(cam, fx, fy, fz))
            boxes_now(0, w, cam, cave, shut, &dc, fx, fy, fz, rx, rz, ux, uy, uz, 0);
        if (roofs)
            roofs_cover(w, &early);
        if (land_hidden)
            land_leave();
        draw_squares(&q);
        far_from = *cam, far_known = render_fill, memset(ray_tile, 0, sizeof ray_tile);
        if (roof_squares)
            roofs_far(fb, r.mirror && wet_any(rw * rh / 32));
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
        live.row = live.hit_ok ? live.hit + row * SCREEN_W : 0;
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
    live.row = 0;
    if (s1 < rh)
        return;                            /* more parts to come */
    render_sky_shown = 0;
#ifndef NO_FAR
    if (far_on) {                           /* (FAR_NO_DRAW, a benchmark variant: the fog only) */
        far_draw(w, fb, far_map, cam, &dc, fx, fy, fz, rx, rz, ux, uy, uz, k, rw, rh, scale, view, r.mirror);
    }
#endif
    if (day_things && !cave && !r.skip_water) {
        const View v = {{fx, fy, fz}, {rx, 0, rz}, {ux, uy, uz}};
        if (render_clouds && w->realm == REALM_SURFACE)
            draw_clouds(fb, cam, &v, &dc);
        draw_sky_things(fb, &v, &dc);
    }
    if (beam_n && !cave && !r.skip_water && inside) {
        const View v = {{fx, fy, fz}, {rx, 0, rz}, {ux, uy, uz}};
        for (int i = beam_n - 1; i >= 0; i--)
            draw_beam(fb, w, cam, &v, &beam_list[i]);
    }
    if (r.mirror)
        mirror_draw(fb, rw, rh, scale);
    if (live.hit_ok) {
        live.on = 1, live.n = live.froms = 0;
        live_tops(fb, &r, cam, fx, fy, fz, rx, rz, ux, uy, uz);
    } else if (parts > 1 || render_boxes_later) {
        live.n = 0;
    }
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
    if (live.on)
        live_done(fb);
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
typedef struct {
    Hot h;
    HotRows r;
#ifdef CHIP_STACK
    uint32_t stack[CHIP_STACK / 4] __attribute__((aligned(8)));
#endif
} HotBoth;
#if defined __arm__
_Static_assert(SCREEN_W * SCREEN_H * 2 + sizeof(HotBoth) + CACHE_WAY <= 0x34000, "the picture and these fit on the chip (ONCHIP_BYTES)");
#endif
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
#ifdef CHIP_STACK
    chip_stack = to ? ((HotBoth *)to)->stack : 0;
#endif
#endif
}

uintptr_t render_place(void) { return (uintptr_t)lit_open; }
int render_lay_stack = 1792, render_lay_hot = 1280, render_lay_chip_stack = 256;       /* (measured: make ... LAYOUT=1) */

void render_hot_in(void *room) { render_hot(cache_place(room, render_place(), render_lay_hot)); }
