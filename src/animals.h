/* Friendly animals and folk: small block-built creatures that wander near the
 * player, run off when struck and, given the food they like, follow you for a minute.
 * Only a few live at once, all near you: they come and go as you move and aren't saved. One
 * that you have fed is yours: it stays where it is, and is saved. Two of a kind, both fed, have a
 * young one; struck often enough an animal dies, and leaves meat; a sheep can be shorn.
 *
 * On the grasslands: cows, pigs, sheep, chickens and tumblers (long-eared hoppers); on
 * shores and marshes the shellback, a slow, flat turtle. They are built of a few plain boxes each,
 * a sixteenth of a block to a texel, in the way block games build theirs; the skins on them (skins.h) are drawn here.
 *
 * 2.0: wolves in the cold lands (a bone or a few, and one is yours: it follows, fights what
 * comes near you, and sits when told to), cats in the villages, goats on the heights, squid in
 * deep water and bats in the caves; and in each village an iron guard, who keeps monsters off.
 *
 * And the hearthlings, who live in the villages (village.h): long-robed folk with folded
 * arms and big noses, some in straw hats, each with a lit lantern on their back. They come out
 * of the houses' doors, go about between the plots and the square, and stop to look at you. */
#ifndef TERRANE_ANIMALS_H
#define TERRANE_ANIMALS_H
#include "items.h"

#include <stdint.h>
#include "fixed.h"
#include "world.h"
#include "render.h"

#define ANIMALS_MAX 17           /* alive at once: */
#define WILD_MOST 6              /* that many come by themselves */
#define KEPT_MOST 8              /* and that many can be yours */
#define BEES_MOST 3              /* and besides them so many bees, round the nests near you (wilds.c brings them) */
#define ANIMAL_NEAR 40           /* they come no nearer than 14 blocks and go past 48 */
#define ANIMAL_FED_MS 60000      /* fed: follows you this long */
#define ANIMAL_BOXES 20          /* boxes in the biggest animal, with its heart */

enum { A_TUMBLER, A_SHELLBACK, A_FOLK, A_COW, A_PIG, A_SHEEP, A_CHICKEN,
       A_WOLF, A_CAT, A_GOAT, A_SQUID, A_BAT, A_GUARD, A_NEWT, A_COD, A_SALMON,              /* (the fish 3.0) */
       A_HORSE, A_DONKEY,                                                                          /* (to ride: horse.h) */
       A_PARROT, A_FOX,                                                                             /* (pets.h) */
       A_TRADER,                                                                                   /* (folk.h) */
       A_BEE, A_BEAR, A_FROG, A_WADER, A_KINDS };                                                  /* 3.2 (wilds.h) */
#define FOLK_ASTRAY INT16_MIN
#define FOLK_IDLE 64             /* in a villager's look: it has no work */
/* one of those who talk: nobody hurts them */
static inline int animal_folk(int kind) { return kind == A_FOLK || kind == A_TRADER; }
/* one that swims or flies about, and is not to be fed or led */
static inline int animal_drifts(int kind) { return kind == A_SQUID || kind == A_BAT || (kind >= A_NEWT && kind <= A_SALMON); }
static inline int animal_fish(int kind) { return kind == A_COD || kind == A_SALMON; }
static inline int animal_horse(int kind) { return kind == A_HORSE || kind == A_DONKEY; }

typedef struct {
    fix x, y, z;                 /* feet, the middle of the body */
    int yaw, want;               /* facing: (sin yaw, cos yaw) on the ground; turning to */
    uint8_t kind, alive;
    int walk_ms;                 /* > 0 walking for this long, else resting for -walk_ms */
    int fed_ms, flee_ms, heart_ms;
    int dodge_ms;                /* going round something: want stays as it is this long */
    fix speed;                   /* now (the tumbler: of its next hop) */
    fix rise;                    /* drawn this much over y: a step up or down is not at once */
    int stride;                  /* where the legs are in a stride, angle steps */
    fix gait;                    /* how much of one they take: 0 standing, 1 walking */
    int hop_ms, hop_len, hop_rest;   /* the tumbler: into a hop, how long, and the wait after */
    fix hop_v, hop_h;            /* its speed and height */
    int joy;                     /* hops on the spot still to do (fed) */
    int head;                    /* the head turned this far from the body */
    int act, act_ms, act_len, act_side;  /* standing about: a look, a twitch (animals.c) */
    uint8_t look, going;         /* folk: their work (JOB_*) | their village's style << 3 (eight of each); 1: on the way to nx, nz */
    uint8_t spot;                /* the spot they are off to (village_spot; HOME: their house) */
    uint8_t home;                /* the plot they live on */
    int16_t vx, vz;              /* the area of their village (FOLK_ASTRAY: none) */
    int nx, nz;                  /* the next column on the way */
    int greet_ms;                /* until they stop for you again */
    fix tuck;                    /* the shellback: drawn into its shell, 0 .. 1 */
    uint8_t kept, realm;         /* yours (fed once, or born here): it stays, and is saved */
    int hp, hit_ms, dying_ms;    /* 0: gone; the red flash; it shrinks away */
    int baby_ms, love_ms, shorn_ms;     /* until it is grown; wants a mate; until the wool is back */
    int wait_ms;                 /* until it can have young again */
    uint8_t sits;                /* a wolf or a cat of yours, told to stay */
    int chase_ms, bite_ms;       /* a wolf or a guard after a monster at (cx, cz): so long; until it strikes again */
    fix cx, cz;
    fix tx, ty, tz;              /* thrown by a burst: so fast */
    uint8_t air;
    uint8_t rides;               /* in a cart (cart.c moves it) */
    /* horses and donkeys (horse.h); look: its coat, 7 of them, + 7 * its marking (0 plain, 1 socks, 2 patches) */
    uint8_t whole;               /* its health when whole, 15 .. 30 */
    uint8_t pace, leap;          /* at a gallop, tenths of a block a second (48 .. 145); its highest jump, tenths of a block (12 .. 50) */
    uint8_t temper;              /* it trusts you so far, of 100 */
    uint8_t tame, saddle, clad;  /* clad: 0 nothing, 1 iron, 2 gold, 3 umbrite */
    uint8_t pack;                /* a donkey's chest: its number (chests.h, PACK_Y), 0 none */
    uint8_t ridden;              /* by you (horse.c moves it) */
    uint8_t tied;                /* on a lead: TIED_* */
    int px, py, pz;              /* the post it is tied to */
    /* pets (pets.h); look: a cat's coat (4), a parrot's colours (5), a fox white or red */
    uint8_t collar;              /* 0 as it came; 1 + WOOL_* */
    uint8_t plate;               /* a wolf's armour: blows it still takes (WOLF_PLATE new), 0 none */
    uint8_t perch;               /* a parrot on your shoulder (pets.c moves it): 1 while you still hold Shift, 2 */
    /* 3.2. A bee's look: 1 with pollen, 2 cross; a tumbler's the coat of its land; a wader's 1 off the lava. A bee's
     * home is (px, py, pz) while `spot` is set, its flower (nx, home, nz) while it is `going`. */
    int cross_ms;                /* a bee or a bear: after you for so long */
    uint8_t eggs;                /* a shellback looks for sand to lay them in */
} Animal;

enum { TIED_NOT, TIED_YOU, TIED_POST };
enum { WOOL_WHITE, WOOL_RED, WOOL_YELLOW, WOOL_BLUE, WOOL_GREEN, WOOL_BLACK, WOOLS };
#define WOLF_PLATE 64
#define PET_LOOKS_CAT 4
#define PET_LOOKS_PARROT 5
/* yours to tell what to do: a wolf, a cat or a parrot won over, a fox born to two you fed */
static inline int animal_pet(const Animal *a) { return a->kept && (a->kind == A_WOLF || a->kind == A_CAT || a->kind == A_PARROT || (a->kind == A_FOX && a->tame)); }

typedef struct {
    Animal a[ANIMALS_MAX];
    int spawn_ms;
    uint32_t rng;
    int fed_total;               /* how many times one was fed (for the log) */
    int night;                   /* set by the game: folk go home, and stay in */
    int alarm;                   /* ... and the same by day: a raid, or the bell */
    struct { int32_t vx, vz; uint32_t plots; } bare[4];      /* villages with houses nobody lives in now (raid.h) */
    uint8_t realm;               /* where you are (animals_update): only these are seen */
    int born;                    /* in the last update, at bx .. bz */
    int loose;                   /* so many leads came off in it */
    int hush;                    /* set by the game: you sneak, so a fox stays */
    int shed;                    /* a shellback grew up in it, at sx .. sz: it leaves a scute */
    fix sx, sy, sz;
    /* 3.2 (wilds.c reads and sets these) */
    int wet;                     /* set: it rains, so bees stay in */
    int hunted;                  /* set: you can be hurt */
    int honey, hon_x, hon_y, hon_z;      /* a bee brought pollen home to that nest in the last update */
    int laid, laid_x, laid_y, laid_z;    /* eggs, there */
    int bites, biter;            /* so many points you were bitten for, by that one */
    fix bx, by, bz;
} Animals;

#define BABY_MS 1200000
#define LOVE_MS 30000            /* fed: looks for a mate this long */
#define SHORN_MS 120000
#define BREED_WAIT_MS 300000
#define ANIMAL_DYING_MS 350
/* What one leaves behind: up to two things, and experience. */
typedef struct { Item item[2]; uint8_t n[2]; int xp; } Left;
/* Struck for `points` from (px, pz): it runs off (folk only that: nobody hurts them). 1 if that
 * was the end of it, then *left (bigger by up to `plenty`). */
int animals_strike(Animals *z, int i, int points, fix px, fix pz, int plenty, Left *left);
/* What the coat, the marking, the health and the speed of a new one are. like: as in the herd it is born to (or 0). */
void animals_horse(Animals *z, int i, const Animal *like);
/* On a lead of yours, off it (1: it was on one), or tied to a post those you lead (how many). */
int animals_lead(Animals *z, int i);
int animals_unlead(Animals *z, int i);
int animals_tie(Animals *z, int x, int y, int z_);
int animals_led(const Animals *z);
/* Yours, and one that can be told to sit or come along (use it with nothing it eats): 1 sits, 0 not, -1 can't. */
int animals_tell(Animals *z, int i);
/* Those that fight for you: they are after a monster now (game.c finds it). */
int animal_fights(const Animal *a);
/* It is yours now: a wolf is four times as hard then. */
void animals_won(Animal *a);
/* Shorn: how much wool (0: not a sheep, or none on it). It grows back. */
int animals_shear(Animals *z, int i);
/* All but yours go (you leave, or wake). */
void animals_leave(Animals *z, uint32_t seed);
/* How many of them are yours. */
int animals_kept(const Animals *z);
void animals_reset(Animals *z, uint32_t seed);
/* Wander, follow, flee; bring new ones in out of sight and let far ones go. */
/* A burst throws one so fast. */
void animals_throw(Animals *z, int i, fix vx, fix vy, fix vz);
void animals_update(Animals *z, const World *w, fix px, fix py, fix pz, int player_yaw,
                    int dt_ms);
/* Put one at (x, y, z) facing yaw (tests and pictures); its index, or -1 if all in use. */
int animals_put(Animals *z, int kind, fix x, fix y, fix z_, int yaw);
int animals_count(const Animals *z);
int animals_of(const Animals *z, int kind);      /* how many of a kind are about */
/* Struck, or its nest broken: a bee or a bear is after you for so long. */
void animals_cross(Animals *z, int i, int ms);
/* The animal a ray from the eye (direction unit length) meets first within max_dist, and
 * how far; -1 if none. */
int animals_pick(const Animals *z, fix ox, fix oy, fix oz, fix dx, fix dy, fix dz,
                 fix max_dist, fix *dist);
/* Feed animal i with item: 1 if it eats it (then it follows you), 0 if not its food; 2 a wild
 * wolf or cat took it, and isn't yours yet. */
int animals_feed(Animals *z, int i, int item);
/* Folk: put one at home in the village of area (vx, vz) (tests; animals_update does so). */
#define FOLK_MOST 4
enum { JOB_FARMER, JOB_LIBRARIAN, JOB_CLERIC, JOB_SMITH, JOB_COOK, JOB_MAPPER, JOB_FLETCHER, JOB_MASON, FOLK_JOBS };
/* which look that is (textures.h): the first five jobs of each style first, as packs made before 3.0 have them */
static inline int folk_look(int look) { if (look & FOLK_IDLE) return 64 + (look >> 3 & 7); const int job = look & 7, style = look >> 3 & 7; return job < 5 ? job + style * 5 : 40 + job - 5 + style * 3; }
/* A wandering trader, near you but out of sight: its index, or -1. */
int animals_put_trader(Animals *z, const World *w, fix px, fix pz, int player_yaw);
int animals_put_folk(Animals *z, const World *w, int vx, int vz, int plot);
/* Struck: it runs away from (px, pz) for a few seconds. */
void animals_scare(Animals *z, int i, fix px, fix pz);
/* The food each kind likes, and its name. */
int animal_food(int kind);
int animal_likes(int kind, int item);
const char *animal_name(int kind);
/* Every animal's boxes, for render_set_boxes; how many (at most max). */
int animals_boxes(const Animals *z, RBox *out, int max);
/* Is it a part of the head (or the neck)? */
int animal_head_part(const struct PicPart *p);
/* The same without those whose bit (1 << i) is in skip. */
int animals_boxes_but(const Animals *z, unsigned skip, RBox *out, int max);

#endif
