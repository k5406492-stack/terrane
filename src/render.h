/* The 3-D view: one ray per pixel (or per 2x2 block of pixels) stepped through the block grid.
 * Textures are 16x16 up close, 8x8 further out and a single colour far away, with fog
 * fading into the sky by MAX_VIEW blocks. */
#pragma once
#include <stdint.h>
#include "world.h"

/* How far the rays go, in blocks; the far land (far.h) begins there. A picture sharpened
 * while standing still (a ray per pixel) sees every block with its texture to VIEW_BLOCKS.
 * While moving, a ray per 2 x 2 pixels goes to VIEW_MOVE: past it the far land shows the
 * same blocks a pixel at a time, which looks sharper than such rays would. */
#ifndef VIEW_BLOCKS
#define VIEW_BLOCKS 80
#endif
#ifndef VIEW_MOVE
#define VIEW_MOVE 48
#endif
#define VIEW_SURE 48       /* ... at the least, in land still being made */

typedef struct {
    fix x, y, z;       /* eye position */
    int yaw;           /* 0 looks toward +z, a quarter turn (1024) looks toward +x */
    int pitch;         /* + looks up; keep within +-DEG(89) */
    int zoom;          /* so many times as near (a spyglass); 0 or 1: as the eye sees */
} Camera;

/* 1 (default): rays skimming over the ground jump across 16x16 patches (world.h).
 * 0: step every block (for tests). */
extern int render_skip_empty;
/* 1 (the default): fill in rays between others where it can (render.c); 0: cast every ray, for tests that compare two ways of stepping pixel for pixel. */
extern int render_fill;
extern int render_ao;      /* corner shading (render.c) */
extern int render_sheen;   /* water mirrors the sky (render.c) */
extern int render_mirror;  /* ... and what stands behind it */
extern int render_glow;    /* the light round the sun */
extern int render_clouds;  /* clouds, whenever the sun and stars are shown */

/* 2^32 / |d| from the renderer's lookup table (for tests; needs render_init). */
uint32_t render_inverse(fix d);
/* v / a without dividing, exactly; wide: in dots of the screen (for tests). */
int render_over(fix v, fix a, int wide);

/* The unit vector the camera looks along. */
void camera_forward(const Camera *c, fix *fx, fix *fy, fix *fz);
/* Could any of a ball (centre, radius) show on the screen from c? Errs towards yes: it is
 * for leaving out what surely can't (game_picture_key). */
int render_ball_seen(const Camera *c, fix x, fix y, fix z, fix radius);

/* Room for the colours the light tables are made from and for the lamplight's tables, two pieces of
 * memory of their own (500 and 660 KB): on the calculator the program and the world's 4 MB must share one free stretch, so what can lie
 * elsewhere does. 0 if there is room. render_init asks for it if nobody has; render_room_free
 * gives it back (then nothing may be drawn). */
int render_room(void);
void render_room_free(void);
/* Build the shaded texture tables (once; render_world calls it if needed). */
void render_init(void);
/* A checksum of the tables render_init builds (for tests). */
uint32_t render_table_sum(void);

/* Day and night. light: 0 (night) .. RENDER_LIGHTS - 1 (full day, the
 * default); sun: its angle round the sky (daytime.h); sky_things: draw the sun, moon and
 * stars (off by default, and for benchmarks). The open-air tables follow the light half
 * a distance band per frame drawn, going round them in turn (all take about 88 ms on the
 * calculator), so a step is drawn over 24 frames; far behind it (the time key), up to four
 * halves a frame. A step is less than one of the screen's own, so neither it nor the bands
 * it comes in can be seen. render_day_now rebuilds them at once (a new or loaded world). */
#define RENDER_LIGHTS 64
void render_set_day(int light, int sun, int sky_things);
/* Bad weather, 0 .. 256, for the next render_set_day: a grey sky and a duller light. */
void render_set_storm(int amount);
/* A rainbow opposite the sun: 0 none .. 8. (amount of render_set_storm past 256, to 384: a thunderstorm) */
void render_set_bow(int amount);
/* The moon's phase: 0 full, 1 to 3 waning, 4 new, 5 to 7 waxing. */
void render_set_moon(int phase);
/* Over the finished view, where it is still open sky (how many dots, or pairs of them, were drawn): a shooting star
 * that began that way and is `done` 256ths of its way; and the northern lights at the time ms, amount 0 .. 256. */
int render_shooting_star(uint16_t *fb, const Camera *c, int yaw, int up, int done);
int render_aurora(uint16_t *fb, const Camera *c, int amount, int ms);
/* Lamplight fades across the faces it falls on (0: each evenly lit; for comparing). */
extern int render_soft;
void render_day_now(void);
/* How many whole bands render_world rebuilt for the light since the last call (for logs). */
int render_day_work(void);
/* Are the open-air tables all built for the light last set? (Not yet: frames still change.) */
int render_day_settled(void);
/* While a still picture stays on the screen (no view drawn): build up to n halves of the
 * tables, the sharpened picture's too, for the light set. A light once begun is finished
 * before a newer one is begun. */
void render_day_idle(int n);
/* The last light render_day_idle finished: when it changes, a still picture is due again. */
int render_light_shown(void);
/* Are all the tables built for one light (render_day_idle, since the last view drawn)? */
int render_light_ready(void);
/* Is the cave table all built? (It is built after the first frame: render.c, cave_next.) */
int render_cave_ready(void);
/* And the sharpened picture's, after it? */
int render_sharp_ready(void);

/* The light things stand in, 256 full, for r g b: by day and night (light as above), in the
 * Netherglow, or in a cave (all of it: caves are dark only by their fog). */
void render_light_at(int light, int realm, int underground, int rgb[3]);

/* Which realm the cave tables are lit for (REALM_SURFACE or REALM_HOLLOW, world.h): the
 * Netherglow is dimmer and violet, with its glowing blocks at full colour. A change rebuilds
 * them at once (about 110 ms on the calculator; done while the loading screen is up). */
void render_set_realm(int realm);
/* You see in the dark (a potion of night sight): caves fade out far less. The day is render_set_day's. */
void render_set_sight(int on);
/* The dark closes in underground: 0 not at all .. RENDER_DARKS, where you see a dozen blocks. */
#define RENDER_DARKS 8
void render_set_dark(int amount);
/* Come to another realm, or to a world just made or read, the loading screen still up: build all the tables now rather than a piece a frame
 * (the first seconds ran at nine tenths of the speed, back from the Ember at two thirds). Not the caves' at the World's End. */
void render_arrived(const World *w);
/* how many textures have light tables now, and how many of them are still being built */
int render_places(int *waiting);

/* Water ripples and falls, lava heaves, portals turn: ms is where in time (it goes round every 1,200,000), below 0
 * all stand as their pictures are. render_waves 0: always. */
extern int render_waves;
void render_set_waves(int ms);
/* Small plants within 8 blocks lean with the wind at this time (ms; under 0: they stand), `wind` 256ths of a strong one.
 * A still picture keeps them as they last stood. render_wind 0 (Options): always as their pictures are. */
extern int render_wind;
void render_set_wind(int ms, int wind);
/* A picture made in parts keeps still when done, but for its dots of those: render_live_beat puts them in fb, that picture, as
 * they are at this time. render_live_key: changes when that would change something (0: nothing in it moves). */
int render_live_dots(void);
uint32_t render_live_key(void);
void render_live_beat(uint16_t *fb);

/* A box to draw over the world (animals, part G): centre, half sizes along its own axes
 * (x across, z forward) turned by yaw, and a colour; glow: not darkened by night. group:
 * boxes with the same non-zero group are one animal, the first of them its body. tilt: turned
 * about its own x too (+ swings what is low forward). same: drawn straight after the box
 * before it, whatever its distance (you.c puts its own in order). */
struct PicPart;
typedef struct {
    fix x, y, z, hx, hy, hz;
    int yaw, tilt;
    uint8_t r, g, b, glow : 2, hide : 6, group, same;     /* hide: sides never seen, a bit each: -x +x -y +y -z +z */
    uint8_t skin, front;         /* what covers it, and its forward face (skins.h; 0 nothing) */
    uint8_t tint, tr, tg, tb;    /* every colour of it mixed towards one, by tint / 256 */
    const struct PicPart *pic;   /* a texture pack's picture on each side instead (textures.h), or 0 */
} RBox;
/* A small picture (16 x 16, 0xF81F see-through) that faces you, size blocks across, its middle at
 * (x, y, z): things on the ground. Drawn with the boxes, and like them only once. */
typedef struct {
    fix x, y, z, size;
    const uint16_t *px;
    uint8_t glow;
} RSprite;
void render_set_sprites(const RSprite *s, int n);
/* A whole block that isn't in the world, its lowest corner at (x, y, z): one that falls. Drawn as the
 * shaped blocks are; lit: brighter. */
typedef struct { fix x, y, z; uint16_t b; int lit; } RFall;
void render_set_falls(const RFall *f, int n);
/* A beacon's light, from (x, y, z) up to the top of the sky; turn: how far round it is (an angle). Drawn with the sky:
 * hills and walls before it hide it. They stay until set again. */
typedef struct { fix x, y, z; uint8_t r, g, b; int turn; } RBeam;
#define BEAMS_MOST 4
void render_set_beams(const RBeam *b, int n);
/* Boxes for the next render_world to draw after the land. Each is drawn whole or hidden
 * (they are small): a box on its own by whether the line from the eye to its middle is
 * clear of blocks. In a group one line is looked along, to the body: clear, the whole animal is drawn; blocked, only the boxes that stand up above
 * the body (a head over a ridge) are looked at, each along its own line. */
void render_set_boxes(const RBox *boxes, int n);
/* The far land (far.h) drawn past the rays' reach this frame and on, or 0 for none. It is
 * drawn only out in the open on the surface (not underground or under water). */
struct FarMap;
void render_set_far(const struct FarMap *m);
/* The sun's light on the land (light.h) from this picture on, shade `dark` 32nds darker; 0: none. */
struct Light;
void render_set_light(const struct Light *l, int dark);
/* rgb (as render_light_at gives it) with lamplight of a level (lamps.h) on it */
void render_lamp_light(int level, int underground, int rgb[3]);
/* The light of torches and lamps (lamps.h), seen at night and underground; 0: none. */
struct Lamps;
void render_set_lamps(const struct Lamps *l);
/* 1: the bed shows through shallow water */
extern int render_clear;
/* 1: the land past FAR_KEPT is drawn into a ring round the player that lasts from picture to
 * picture (see KEPT_N); 0: walked out to for every picture (tests). */
extern int render_far_keep;
/* Counts the pictures that may have left some of that ring for the next one to draw. */
extern unsigned render_far_behind;

/* Where the small tables every ray looks at lie: in render_hot_size() bytes at `to` (faster
 * memory, say), or 0: back in their own. Between frames. */
unsigned render_hot_size(void);
void render_hot(void *to);
/* The same, at the right place for the data cache in room, which has CACHE_WAY bytes more. */
void render_hot_in(void *room);
/* The renderer's own tables, for world_lay_from; and how far past it (world.h, CACHE_WAY) the
 * stack and the hot tables are put. */
uintptr_t render_place(void);
extern int render_pieces;               /* how many shaped blocks, creatures' sides and the like the last picture had */
/* RENDER_QUICK * 1280 bytes that answer quicker than ordinary memory, for copies of the textures asked for most, or 0
 * for none; 1 if it is used (it is tried out first). render_quick_made: copies made so far. */
#define RENDER_QUICK 120
int render_quick(void *mem);
int render_quick_made(void);
extern int render_quick_off;            /* pictures without them for now (tests) */
extern int render_stack_full;           /* a picture needed more stack than there is on the chip: never seen */
extern int render_lay_stack, render_lay_hot, render_lay_chip_stack;       /* (the last: 0 to 1024 lower than it could be) */
/* For the benchmark: 0 draws the far land whole, 1 only looks for the sky it would fill,
 * 2 walks it too but puts nothing on the screen. */
extern int render_far_part;
/* How far rays meant to go `most` blocks (up to VIEW_BLOCKS) can go from (x, z): as far as
 * the world is made */
int render_view(const World *w, fix x, fix z, int most);
/* Cracks over the open faces of block (x, y, z) in the next picture, under its boxes: how
 * far it is broken, 1 .. CRACK_STAGES (0: none). */
#define CRACK_STAGES 8
void render_set_crack(int x, int y, int z, int stage);
/* Where a point is on the screen; 0 if it isn't. */
int render_spot(const Camera *cam, fix x, fix y, fix z, int *px, int *py);
extern int render_boxes_drawn;      /* boxes the last frame drew */
extern int render_shapes_drawn;
/* How a thing looks flat (16 x 16, see-through where SPRITE_KEY is), for frames and fires: the game sets it. */
extern const uint16_t *(*render_picture)(int item);     /* and shaped blocks (shapes.h) */
/* whether the last frame showed the sun, the moon or a star (so their moving matters) */
extern int render_sky_shown;
/* render_boxes_later set: the next picture is drawn without its boxes (render_boxes_left
 * says so; not under water, where the tint goes over them), for render_boxes_over to put
 * on later, over a copy of it (render_set_boxes again first): the animals can then move
 * over a sharpened picture without drawing it again. */
extern int render_boxes_later, render_boxes_left;
void render_boxes_over(uint16_t *fb, const World *w, const Camera *cam);

/* Draw the world into fb (320x240 RGB565). scale 1: a ray per pixel; scale 2: a ray per
 * 2x2 block, about three times faster; near by, each pixel still gets a texel of its own.
 * target: WIDX of the block to highlight, or -1. */
void render_world(uint16_t *fb, const World *w, const Camera *cam, int scale, int32_t target);
/* The same picture drawn in parts (part 0 .. parts - 1, in that order, with nothing else
 * drawn between them): each part draws its share of the rows; the last also puts on the
 * far land, the sky's sun and stars, the boxes and any tint. Together the parts make
 * exactly render_world's picture. For sharpening the view while the player stands still:
 * a ray per pixel spread over a few frames. */
void render_world_part(uint16_t *fb, const World *w, const Camera *cam, int scale,
                       int32_t target, int part, int parts);
