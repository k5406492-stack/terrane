#include "game.h"
#include "home.h"
#include "trove.h"
#include "machines.h"
#include "bag.h"
#include "runes.h"
#include "draw.h"
#include "worldgen.h"
#include "village.h"
#include "assets.h"
#include "save.h"
#include "items.h"
#include "ui.h"
#include "gait.h"
#include "icons.h"
#include "sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ACT_REPEAT_MS 200
const char *const DIFFICULTY_NAMES[DIFFICULTIES] = {"Peaceful", "Easy", "Normal", "Hard"};

#define FALL_SAFE FIX(3)          /* falls up to 3 blocks don't hurt; 1 point a block after */
#define REGEN_MS 4000             /* fed: a point of health back every 4 s, */
#define REGEN_FULL_MS 500         /* full and well fed: two a second */
#define DROWN_MS 1000             /* out of air: two points every second */
#define HURT_FLASH_MS 300
#define SAFE_MS 500               /* after a creature's blow none other counts */
#define FOE_SHOWN_MS 3000
#define FOE_DOWN_MS 700           /* its emptied bar, once it has fallen */
#define HEAL_TIRES 1500            /* a point of health back costs so much food (TIRED_POINT) */
#define STARVE_MS 4000

static const uint16_t *picture_of(int item);
static uint32_t rnd(Game *g)
{
    uint32_t x = g->rng ? g->rng : 0x9E3779B9u;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return g->rng = x;
}

static void game_reset(Game *g, int mode)
{
    static const Item start[HOTBAR_SLOTS] = {B_STONE, B_COBBLE, B_BRICKS, B_PLANKS,
                                                B_LOG,   B_DIRT,   B_GRASS,  B_SAND, B_GLASS};
    g->mode = mode;
    memset(g->inv, 0, sizeof g->inv), memset(g->worn, 0, sizeof g->worn);
    if (mode == MODE_CREATIVE)          /* creative: a block in every hotbar slot */
        for (int i = 0; i < HOTBAR_SLOTS; i++)
            g->inv[i].item = start[i], g->inv[i].count = 1;
    g->slot = 0;
    g->break_wait = g->place_wait = 0;
    g->break_done = g->break_need = 0;
    g->break_at = -1;
    g->name_ms = 0;
    g->note = 0, g->note_ms = 0;
    g->health = HEALTH_MAX, g->air_ms = AIR_MS;
    g->drown_ms = g->regen_ms = 0, g->stir = 0;
    g->hurt_ms = g->hurt_from = g->hurt_by = g->chill_by = g->hud_off = 0;
    g->night_was = 1;                   /* (nothing is said of a night you load into) */
    g->knocked_out = g->out_drawn = 0;
    g->bag_open = 0, g->bag_cur = 0, g->bag_held = -1, g->bag_drawn = 0;
    memset(g->grid, 0, sizeof g->grid);
    g->skip_ms = 0;
    g->chest = g->oven = -1, g->chest_new = g->chest_moved = g->runes = g->anvil = g->trade = g->bench = g->shelves = g->book_row = 0;
    g->box = BOX_CHEST, g->chest2 = g->sign = -1, g->sign_line = 0;
    g->food = FOOD_MAX, g->sated = SATED_MAX / 4, g->tired = g->eat_ms = g->draw_ms = g->spying = g->use_held = g->hurt_rest = g->tired_rest = 0;
    g->xp = 0, g->sleep_ms = 0;
    g->has_bed = g->bed_realm = g->bed_x = g->bed_y = g->bed_z = 0;
    drops_reset(&g->drops, g->world.seed), growth_reset(&g->growth, g->world.seed), leaves_reset(&g->leaves, g->world.seed);
    g->raining = 0, g->weather_ms = WEATHER_FIRST_MS;
    memset(&g->weather, 0, sizeof g->weather);
    g->rng = g->world.seed ^ 0xA5F00D, g->rune_seed = g->rng * 2654435761u;
    g->fps = 0;
    g->show_info = 0;
    g->frame = 0;
    g->changes = 0;
    g->target.hit = 0;
    g->day_ms = 0;                      /* a new world starts in the morning */
    water_reset(&g->water);
    g->rift_ms = 0, g->rift_armed = 1, g->travelling = 0;
    g->has_ring = 0, g->ring_x = g->ring_y = g->ring_z = 0;
    animals_reset(&g->animals, 0x5EED);
    g->view = CAM_EYES, g->view_out = 0, g->view_over = FIX_ONE, g->view_straight = 0, g->view_in_ms = 0, g->aim = REACH;
    g->animal_at = -1, g->scare_held = g->hit_held = 0;
    foes_reset(&g->foes, 0xF0E5), caves_reset(&g->caves);
    arrows_reset(&g->arrows);
    spark_reset(&g->spark);
    g->burn_ms = g->burn_rest = g->heal_ms = g->portal_ms = 0;
    g->difficulty = NORMAL, g->foe_at = -1, g->strike_ms = g->safe_ms = g->foe_ms = 0;
    chips_reset(&g->chips), motes_reset(&g->motes), storm_reset(&g->storm);
    horse_reset(&g->horse), raid_reset(&g->raid), boats_reset(&g->boats), carts_reset(&g->carts), fish_reset(&g->fishing), falls_reset(&g->falls);
    memset(&g->hunt, 0, sizeof g->hunt);
    g->map_open = g->map_drawn = 0;
    g->gate = (Gate){0}, dragon_reset(&g->dragon), memset(&g->blight, 0, sizeof g->blight), memset(&g->beacons, 0, sizeof g->beacons), memset(&g->trials, 0, sizeof g->trials), memset(&g->wilds, 0, sizeof g->wilds), memset(&g->manor, 0, sizeof g->manor), g->ending = g->wings_ms = 0;
    fx_clear(&g->fx), g->flasks = (Flasks){0}, g->stand = -1, g->guard_ms = g->load_ms = 0;
    g->clock_off = 0;
    memset(g->name, 0, sizeof g->name), g->drops_all = 0, g->days = g->played = g->slain = 0;
    memset(g->deeds, 0, sizeof g->deeds), memset(g->deed_new, 0, sizeof g->deed_new), g->deed_on = g->deed_ms = g->deed_wait = 0;
}

/* A world from before there were villages: none comes where its player was at work. */
static int keep_old_land(Game *g, const SaveInfo *s)
{
    const World *w = &g->world;
    const int away = w->realm != REALM_SURFACE, n = away ? w->kept[REALM_SURFACE].n : w->n_edits;
    const ChunkEdits *e = away ? w->kept[REALM_SURFACE].e : w->edits;
    int bad = worldgen_keep_land(FLOOR(s->x) >> AREA_LOG, FLOOR(s->z) >> AREA_LOG) |
              worldgen_keep_land(FLOOR(s->spawn_x) >> AREA_LOG, FLOOR(s->spawn_z) >> AREA_LOG);
    if (s->has_ring)
        bad |= worldgen_keep_land(s->ring_x >> AREA_LOG, s->ring_z >> AREA_LOG);
    for (int i = 0; i < n; i++)
        if (e[i].n)
            bad |= worldgen_keep_land(e[i].cx >> (AREA_LOG - CHUNK_LOG), e[i].cz >> (AREA_LOG - CHUNK_LOG));
    return bad;
}

int game_load(Game *g, const uint8_t *buf, long len)
{
    SaveInfo s;
    if (save_check(buf, len, &s))
        return -1;
    g->lamps.cell = 0;
    if (world_alloc(&g->world))
        return -2;
    memset(&g->chests, 0, sizeof g->chests), memset(&g->furnaces, 0, sizeof g->furnaces), memset(&g->brewers, 0, sizeof g->brewers);
    memset(&g->explored, 0, sizeof g->explored), memset(&g->signs, 0, sizeof g->signs);
    memset(&g->fixtures, 0, sizeof g->fixtures), g->world.fixtures = &g->fixtures;
    folk_init(&g->folk);
    memset(&g->died, 0, sizeof g->died), g->dark_ms = g->dark = g->dark_step = 0;
    render_picture = picture_of;
    worldgen_free_land();
    worldgen_set_land(s.land);          /* the land it was made with */
    world_to_realm(&g->world, s.realm); /* its changes are the ones in use */
    if (save_put_changes(&g->world, buf, len) || save_put_chests(&g->chests, buf, len) ||
        (s.version < 3 && keep_old_land(g, &s)) || (s.version < 9 && world_twin_edits(&g->world))) {
        game_free(g);
        return -2;
    }
    worldgen_at(&g->world, s.seed, FLOOR(s.x), FLOOR(s.z));
    far_reset(&g->far, s.seed);
    light_reset(&g->light);
    lamps_reset(&g->lamps);
    game_reset(g, s.mode);
    for (int i = 0; i < BAG_SLOTS; i++)
        g->inv[i] = s.inv[i];
    g->slot = s.slot;
    g->health = s.health;
    g->difficulty = s.difficulty, g->drops_all = s.drops_all, g->days = s.days, g->played = s.played, g->slain = s.slain;
    memcpy(g->name, s.name, sizeof g->name), memcpy(g->deeds, s.deeds, sizeof g->deeds);
    memcpy(g->worn, s.worn, sizeof g->worn);
    g->food = s.food, g->sated = s.sated, g->tired = s.tired, g->xp = s.xp;
    g->has_bed = s.has_bed, g->bed_realm = s.bed_realm, g->bed_x = s.bed_x, g->bed_y = s.bed_y, g->bed_z = s.bed_z;
    g->raining = s.raining, g->weather_ms = s.weather_ms, g->weather.level = s.raining ? 256 : 0;
    if (save_put_rest(g, buf, len) || save_put_late(g, buf, len)) {
        game_free(g);
        return -2;
    }
    g->spawn_x = s.spawn_x, g->spawn_y = s.spawn_y, g->spawn_z = s.spawn_z;
    player_place(&g->player, &g->world, s.x, s.y, s.z);
    g->player.yaw = s.yaw;
    g->player.pitch = s.pitch;
    g->day_ms = s.day_ms;
    g->dragon.hp = s.dragon, g->dragon.broken = (uint8_t)s.broken, g->dragon.beaten = s.beaten & 1, g->dragon.ended = s.beaten >> 1;
    if (s.realm == REALM_END)
        dragon_arrive(g);
    g->has_ring = s.has_ring, g->ring_x = s.ring_x, g->ring_y = s.ring_y, g->ring_z = s.ring_z;
    hand_reset(&g->hand, &g->player, game_held(g));
    you_reset(&g->you, &g->player);
    boats_loaded(g), carts_loaded(g), horse_loaded(g);
    water_wake(&g->water, &g->world);
    g->rift_armed = 0;                  /* loaded standing in a ring: step out first */
    if (s.version < 14 && g->mode == MODE_SURVIVAL)
        deeds_catch_up(g);
    render_set_realm(g->world.realm);
    render_set_day(day_light(g->day_ms, RENDER_LIGHTS), day_sun(g->day_ms), 1);
    render_day_now();                   /* not a band a frame from full day */
    return 0;
}

/* The sun's angle as the shadows see it (-1: the clock is off: a fixed one), and how dark they
 * are now: less in bad weather, none by night. */
static int sun_now(const Game *g) { return g->clock_off ? -1 : day_sun(g->day_ms); }
static int shade_now(const Game *g)
{
    if (g->world.realm != REALM_SURFACE || g->light.off)
        return 0;
    return (g->clock_off ? 12 : light_shade(sun_now(g))) * (256 - clampi(g->weather.level, 0, 256)) / 256;
}

/* Where to face at the start: the way with the most open land before you, looked along five
 * lines across the view (a world could start with your nose against a cliff). */
static int open_yaw(const Game *g)
{
    int best = -1, yaw = DEG(45);
    for (int k = 0; k < 16; k++) {
        const int at = (DEG(45) + k * (ANGLE_STEPS / 16)) & ANGLE_MASK;
        int sum = 0;
        for (int s = -2; s <= 2; s++) {
            Camera c = {g->player.x, g->player.y + P_EYE, g->player.z, (at + s * DEG(18)) & ANGLE_MASK, DEG(2), 0};
            fix x, y, z;
            camera_forward(&c, &x, &y, &z);
            const Pick p = world_pick(&g->world, c.x, c.y, c.z, x, y, z, FIX(40));
            const int dx = p.hit ? p.x - FLOOR(c.x) : 0, dz = p.hit ? p.z - FLOOR(c.z) : 0;
            const int far = !p.hit ? 40 : (dx < 0 ? -dx : dx) > (dz < 0 ? -dz : dz) ? (dx < 0 ? -dx : dx) : (dz < 0 ? -dz : dz);
            sum += far * (3 - (s < 0 ? -s : s));
        }
        if (sum > best)
            best = sum, yaw = at;
    }
    return yaw;
}

int game_init(Game *g, uint32_t seed, int mode)
{
    g->lamps.cell = 0;
    if (world_alloc(&g->world))
        return -1;
    memset(&g->chests, 0, sizeof g->chests), memset(&g->furnaces, 0, sizeof g->furnaces), memset(&g->brewers, 0, sizeof g->brewers);
    memset(&g->explored, 0, sizeof g->explored), memset(&g->signs, 0, sizeof g->signs);
    memset(&g->fixtures, 0, sizeof g->fixtures), g->world.fixtures = &g->fixtures;
    folk_init(&g->folk);
    memset(&g->died, 0, sizeof g->died), g->dark_ms = g->dark = g->dark_step = 0;
    render_picture = picture_of;
    worldgen_free_land();
    worldgen_set_land(LAND_NEW);
    worldgen(&g->world, seed);
    light_reset(&g->light);
    lamps_reset(&g->lamps);
    far_reset(&g->far, seed);          /* (the last game may have built in the same land) */
    render_set_realm(REALM_SURFACE);
    fix x, y, z;
    world_spawn(&g->world, &x, &y, &z);
    game_reset(g, mode);
    g->spawn_x = x, g->spawn_y = y, g->spawn_z = z;
    player_place(&g->player, &g->world, x, y, z);
    g->player.yaw = open_yaw(g);
    g->player.pitch = -DEG(6);
    hand_reset(&g->hand, &g->player, game_held(g));
    you_reset(&g->you, &g->player);
    return 0;
}

void game_free(Game *g)
{
    world_free(&g->world);
    lamps_free(&g->lamps);
    explored_free(&g->explored);
    chests_free(&g->chests);
    furnaces_free(&g->furnaces);
    brewers_free(&g->brewers);
    signs_free(&g->signs);
    fixtures_free(&g->fixtures);
}

int game_held(const Game *g) { return g->inv[g->slot].count ? g->inv[g->slot].item : 0; }

void game_note(Game *g, const char *s)
{
    g->note = s;
    g->note_ms = 1500;
    g->name_ms = 0;
}

/* Room to stand beside the bed at (x, y, z)? Then *px .. *pz is there. */
static int beside_bed(const World *w, int x, int y, int z, fix *px, fix *py, fix *pz)
{
    for (int dy = 0; dy >= -1; dy--)
        for (int k = 0; k < 25; k++) {
            const int bx = x + (k * 7 + 12) % 5 - 2, bz = z + (k * 7 + 12) / 5 % 5 - 2;
            if (!block_firm(world_get(w, bx, y + dy, bz)) && !block_firm(world_get(w, bx, y + dy + 1, bz)) &&
                !block_liquid(world_get(w, bx, y + dy, bz)) && block_solid(world_get(w, bx, y + dy - 1, bz))) {
                *px = FIX(bx) + FIX_ONE / 2, *py = FIX(y + dy), *pz = FIX(bz) + FIX_ONE / 2;
                return 1;
            }
        }
    return 0;
}

static void set_day(const Game *g);
/* The light of the realm you have come to, at once. */
static void day_now(const Game *g)
{
    set_day(g);
    render_day_now();
}

/* The window round (x, z) of that realm, made again if it has to be. */
static void go_to(Game *g, int realm, int x, int z)
{
    const int other = g->world.realm != realm;
    falls_down(g);
    if (other) {
        world_to_realm(&g->world, realm);
        render_set_realm(realm);
        water_reset(&g->water);
    }
    if (other || !world_loaded(&g->world, x, z) || !world_loaded(&g->world, x + 40, z + 40) ||
        !world_loaded(&g->world, x - 40, z - 40))
        worldgen_at(&g->world, g->world.seed, x, z);
}

/* Your bed, or where the world began: its window is made, and *x .. *z is the place there. */
static void to_bed(Game *g, fix *px, fix *py, fix *pz)
{
    fix x = g->spawn_x, y = g->spawn_y, z = g->spawn_z;
    int by_bed = 0;
    if (g->has_bed) {
        go_to(g, g->bed_realm, g->bed_x, g->bed_z);
        by_bed = shape_bed(world_get(&g->world, g->bed_x, g->bed_y, g->bed_z)) &&
                 beside_bed(&g->world, g->bed_x, g->bed_y, g->bed_z, &x, &y, &z);
        if (!by_bed)
            g->has_bed = 0, game_note(g, "Your bed is gone");
    }
    if (!by_bed)
        go_to(g, REALM_SURFACE, FLOOR(x), FLOOR(z));
    *px = x, *py = y, *pz = z;
}

void game_wake(Game *g)
{
    fix x, y, z;
    const int was = g->world.realm;
    boats_leave(g), carts_leave(g), horse_leave(g);
    to_bed(g, &x, &y, &z);
    if (was == REALM_END)
        day_now(g);
    g->rift_ms = 0, g->rift_armed = 1;
    animals_leave(&g->animals, g->frame);
    foes_reset(&g->foes, g->frame), caves_reset(&g->caves);
    arrows_reset(&g->arrows);
    g->foe_ms = g->safe_ms = 0;
    player_place(&g->player, &g->world, x, y, z);
    g->food = FOOD_MAX, g->sated = SATED_MAX / 4, g->tired = 0;
    g->sleep_ms = g->eat_ms = g->draw_ms = 0;
    g->health = HEALTH_MAX, g->air_ms = AIR_MS;
    g->drown_ms = g->regen_ms = g->hurt_ms = 0;
    g->burn_ms = g->burn_rest = g->heal_ms = g->portal_ms = 0;
    fx_clear(&g->fx), g->guard_ms = g->load_ms = 0;
    spark_reset(&g->spark);
    g->knocked_out = 0;
    g->break_at = -1;
}

int game_in_ring(const Game *g)
{
    const Player *p = &g->player;
    const int x = FLOOR(p->x), y = FLOOR(p->y), z = FLOOR(p->z);
    if (g->world.realm == REALM_DEEPS || g->world.realm == REALM_END)
        return 0;                       /* (the rifts are between the surface and the Netherglow) */
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++)
            if ((dx || dz) && world_get(&g->world, x + dx, y, z + dz) != B_RIFT_STONE)
                return 0;
    return 1;
}

/* Put block b at (x, y, z) unless it is there already (so arriving twice adds nothing). A
 * chest of yours beside the way back is left standing. */
static void edit_if(World *w, int x, int y, int z, Block b)
{
    const Block was = world_get(w, x, y, z);
    if (was != b && !is_chest(was))
        world_edit(w, x, y, z, b);
}

/* Arriving in the Netherglow at column (x, z): a cleared room with a cinder floor and a ring of
 * rift stones round the middle, so the way back is there. Returns the feet y. */
static int hollow_arrival(World *w, int x, int z)
{
    int y = worldgen_hollow_floor(w->seed, x, z);
    if (y < 8)
        y = 8;                          /* over any glowwater */
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++) {
            edit_if(w, x + dx, y - 1, z + dz, B_CINDER);
            for (int k = 0; k < 4; k++)
                edit_if(w, x + dx, y + k, z + dz,
                        k == 0 && (dx || dz) && dx >= -1 && dx <= 1 && dz >= -1 && dz <= 1
                            ? B_RIFT_STONE : B_AIR);
        }
    if (world_get(w, x, y, z) != B_AIR || world_get(w, x, y + 1, z) != B_AIR)
        for (int k = 0; k < 2; k++)     /* (one where you come to stand is not) */
            world_edit(w, x, y + k, z, B_AIR);
    return y;
}

/* Arrived in the realm in use at (px, py, pz). */
static void arrive(Game *g, fix px, fix py, fix pz, int yaw)
{
    boats_leave(g), carts_leave(g), horse_leave(g);
    player_place(&g->player, &g->world, px, py, pz);
    g->player.yaw = yaw;
    render_set_realm(g->world.realm);
    water_reset(&g->water), water_wake(&g->water, &g->world);
    spark_reset(&g->spark);
    animals_leave(&g->animals, g->frame);   /* the other realm's own come in */
    foes_reset(&g->foes, g->frame), caves_reset(&g->caves);
    arrows_reset(&g->arrows);
    g->rift_ms = 0, g->rift_armed = 0, g->travelling = 0, g->portal_ms = -1;
    g->gate = (Gate){0};
    g->break_at = -1;
    g->changes++;                       /* worth saving: where you are has changed */
}

/* ---- between the surface and the Deeps ----
 *
 * They share DEEP_BOTH layers. Your feet in the lowest few of the surface: the window is made
 * again as the Deeps, with everything that is near you, and the picture stays as it was; the
 * same going up, a few layers higher, so that it doesn't go to and fro. */
#define CROSS_DOWN 4
#define CROSS_UP (DEEP_UP + 12)

void game_cross(Game *g, int realm)
{
    World *const w = &g->world;
    const int was = w->realm, up = realm == REALM_DEEPS ? DEEP_UP : -DEEP_UP;
    const fix dy = up * FIX_ONE;
    Player *const p = &g->player;
    falls_cross(g, up);
    world_to_realm(w, realm);
    render_set_realm(realm);
    world_forget_window(w);
    world_stream_near(w, FLOOR(p->x), FLOOR(p->z));
    p->y += dy, p->fall_top += dy;
    g->animals.realm = g->drops.realm = (uint8_t)realm;       /* (whose are shown) */
    /* all that lies in the layers both have is there now, wherever it is */
    for (int i = 0; i < DROPS_MAX; i++) {
        Drop *const d = &g->drops.d[i];
        if (d->alive && d->realm == was && d->y + dy >= 0 && d->y + dy < FIX(WORLD_H))
            d->realm = (uint8_t)realm, d->y += dy;
    }
    for (int i = 0; i < BOATS_MAX; i++) {
        Boat *const b = &g->boats.b[i];
        if (b->alive && b->realm == was && b->y + dy >= 0 && b->y + dy < FIX(WORLD_H))
            b->realm = (uint8_t)realm, b->y += dy;
    }
    for (int i = 0; i < CARTS_MAX; i++) {
        Cart *const c = &g->carts.c[i];
        if (c->alive && c->realm == was && c->y + dy >= 0 && c->y + dy < FIX(WORLD_H))
            c->realm = (uint8_t)realm, c->y += dy, c->ry = (int16_t)(c->ry + FLOOR(dy));
    }
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *const a = &g->animals.a[i];
        if (!a->alive || a->realm != was)
            continue;
        const int fits = a->y + dy >= 0 && a->y + dy < FIX(WORLD_H);
        /* (yours that follow you do, from a little way off too) */
        const int comes = a->kept && !a->sits && !a->baby_ms && animal_pet(a) && abs(a->x - p->x) < FIX(24) &&
                          abs(a->z - p->z) < FIX(24);
        if (fits)
            a->realm = (uint8_t)realm, a->y += dy;
        else if (comes)
            a->realm = (uint8_t)realm, a->x = p->x, a->y = p->y, a->z = p->z;
        else if (!a->kept)
            a->alive = 0;
    }
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *const f = &g->foes.f[i];
        f->y += dy;
        if (f->y < 0 || f->y >= FIX(WORLD_H))
            f->alive = 0;
    }
    for (int i = 0; i < SHOTS_MAX; i++)
        g->foes.s[i].y += dy;
    for (int i = 0; i < ARROWS_MAX; i++)
        g->arrows.a[i].y += dy;
    for (int i = 0; i < CHIPS_MAX; i++)
        g->chips.c[i].y += dy;
    water_shift(&g->water, up);
    spark_reset(&g->spark);
    if (g->break_at >= 0)
        g->break_at = -1;
    /* the lamplight round you at once: it must not go out and come back */
    if (!g->light.off) {
        lamps_reset(&g->lamps);
        for (int k = 0; k < 400 && lamps_update(&g->lamps, w, FLOOR(p->x), FLOOR(p->z), 1 << 16); k++)
            ;
    }
    g->changes++;
}

/* Is it time to? Before the step that would take you below the world's edge, too. */
static void cross_over(Game *g, int dt_ms)
{
    const Player *const p = &g->player;
    if (g->world.hand_built)
        return;
    const fix next = p->vy < 0 ? p->y + fmul(p->vy, FIX_FRAC(dt_ms < 100 ? dt_ms : 100, 1000)) : p->y;
    if (g->world.realm == REALM_SURFACE && (p->y < FIX(CROSS_DOWN) || (next < FIX(CROSS_DOWN) && p->y < FIX(DEEP_BOTH - 2))))
        game_cross(g, REALM_DEEPS);
    else if (g->world.realm == REALM_DEEPS && p->y >= FIX(CROSS_UP))
        game_cross(g, REALM_SURFACE);
}

/* The portal of the realm in use nearest (x, z), of those that were opened within `reach` blocks:
 * its lowest cell. Portals are always changes of yours, so they are among those kept. */
static int known_portal(const World *w, int x, int z, int reach, int *px, int *py, int *pz)
{
    int best = 1 << 30;
    for (int i = 0; i < w->n_edits; i++) {
        const ChunkEdits *e = &w->edits[i];
        for (int k = 0; k < e->n; k++) {
            if (!shape_portal(e->block[k]))
                continue;
            const int ex = e->cx * CHUNK + (e->at[k] >> 10), ez = e->cz * CHUNK + (e->at[k] >> 6 & 15), ey = e->at[k] & 63;
            const int dx = ex < x ? x - ex : ex - x, dz = ez < z ? z - ez : ez - z, d = dx > dz ? dx : dz;
            if (d <= reach && (d * 64 + ey) < best)
                best = d * 64 + ey, *px = ex, *py = ey, *pz = ez;
        }
    }
    return best < 1 << 30;
}

/* Room for a portal with its corner on the ground at (x, y - 1, z): 4 x 5 and a step before and
 * behind it, with nothing there and nothing of yours. */
static int portal_room(const World *w, int x, int y, int z)
{
    if (y < 2 || y + 5 >= WORLD_H)
        return 0;
    for (int dx = 0; dx < 4; dx++)
        for (int dz = -1; dz <= 1; dz++)
            for (int dy = -1; dy < 5; dy++) {
                const Block b = world_get(w, x + dx, y + dy, z + dz);
                if (world_edited(w, x + dx, y + dy, z + dz) || (dy < 0 ? !block_solid(b) || block_shaped(b) : b != B_AIR && !shape_plant(b)))
                    return 0;
            }
    return 1;
}

/* A new portal in the ember world is at most so far from where it should be: eight times that is
 * within the search on the surface, so the way back always ends at the portal you built. */
#define EMBER_ASIDE 15
static void make_portal(World *w, int x, int z, int *px, int *py, int *pz)
{
    int cx = x, cy = -1, cz = z;
    for (int r = 0; r <= (w->realm == REALM_EMBER ? EMBER_ASIDE : 24) && cy < 0; r++)
        for (int k = 0; k < 8 * r + !r && cy < 0; k++) {
            const int side = r ? k / (2 * r) : 0, at = r ? k % (2 * r) - r : 0;
            const int tx = x + (side == 0 ? at : side == 1 ? r : side == 2 ? -at : -r);
            const int tz = z + (side == 0 ? -r : side == 1 ? at : side == 2 ? r : -at);
            int up;
            const int y = w->realm == REALM_EMBER ? worldgen_ember_floor(w->seed, tx, tz, &up) : world_ground(w, tx, tz) + 1;
            if (y > (w->realm == REALM_EMBER ? EMBER_LAVA : SEA_LEVEL) && portal_room(w, tx, y, tz))
                cx = tx, cy = y, cz = tz;
        }
    const int found = cy >= 0;
    if (!found) {                       /* nowhere: a ledge of its own, over the lava or the sea */
        cy = w->realm == REALM_EMBER ? 34 : 0;
        for (int dx = -1; dx < 5 && w->realm != REALM_EMBER; dx++)
            for (int dz = -2; dz <= 2; dz++) {
                const int y = world_ground(w, x + dx, z + dz) + 3;
                cy = y > cy ? y : cy;
            }
        cy = cy < SEA_LEVEL + 2 ? SEA_LEVEL + 2 : cy > WORLD_H - 6 ? WORLD_H - 6 : cy;
    }
    for (int dx = 0; dx < 4; dx++)
        for (int dy = -1; dy < 4; dy++) {
            for (int dz = -1; dz <= 1; dz += 2)
                if (dy >= 0 || !found)
                    edit_if(w, cx + dx, cy + dy, cz + dz, dy < 0 ? B_OBSIDIAN : B_AIR);
            const int frame = dx == 0 || dx == 3 || dy < 0 || dy == 3;
            world_edit(w, cx + dx, cy + dy, cz, frame ? B_OBSIDIAN : S_PORTAL);
        }
    *px = cx + 1, *py = cy, *pz = cz;
}

void game_portal(Game *g)
{
    World *w = &g->world;
    const int yaw = g->player.yaw, down = w->realm != REALM_EMBER;
    int x = FLOOR(g->player.x), z = FLOOR(g->player.z), px, py, pz;
    falls_down(g);
    x = down ? x >> 3 : clampi(x * 8, -29000, 29000), z = down ? z >> 3 : clampi(z * 8, -29000, 29000);
    world_to_realm(w, down ? REALM_EMBER : REALM_SURFACE);
    int known = known_portal(w, x, z, down ? EMBER_ASIDE + 6 : 8 * (EMBER_ASIDE + 3), &px, &py, &pz);
    if (!down) {                        /* or is the one you came by in the Deeps? */
        int dx, dy, dz;
        world_to_realm(w, REALM_DEEPS);
        const int deep = known_portal(w, x, z, 8 * (EMBER_ASIDE + 3), &dx, &dy, &dz);
#define ASIDE(X, Z) (abs((X) - x) > abs((Z) - z) ? abs((X) - x) : abs((Z) - z))
        if (deep && (!known || ASIDE(dx, dz) < ASIDE(px, pz)))
            known = 1, px = dx, py = dy, pz = dz;
        else
            world_to_realm(w, REALM_SURFACE);
#undef ASIDE
    }
    worldgen_at(w, w->seed, known ? px : x, known ? pz : z);
    if (!known || !shape_portal(world_get(w, px, py, pz)))
        make_portal(w, x, z, &px, &py, &pz);
    arrive(g, FIX(px) + FIX_ONE / 2, FIX(py), FIX(pz) + FIX_ONE / 2, yaw);
    game_note(g, down ? "The Ember" : w->realm == REALM_DEEPS ? "Back in the Deeps" : "Back under the sky");
}

void game_travel(Game *g)
{
    World *w = &g->world;
    const Player *p = &g->player;
    const int x = FLOOR(p->x), y = FLOOR(p->y), z = FLOOR(p->z);
    const int yaw = p->yaw;
    fix px, py, pz;
    falls_down(g);
    if (w->realm == REALM_SURFACE) {
        g->has_ring = 1, g->ring_x = x, g->ring_y = clampi(y, 0, WORLD_H - 1), g->ring_z = z;
        world_to_realm(w, REALM_HOLLOW);
        worldgen_at(w, w->seed, x, z);
        px = FIX(x) + FIX_ONE / 2, py = FIX(hollow_arrival(w, x, z)), pz = FIX(z) + FIX_ONE / 2;
        game_note(g, "The Netherglow");
    } else {
        world_to_realm(w, REALM_SURFACE);
        const int rx = g->has_ring ? g->ring_x : FLOOR(g->spawn_x);
        const int rz = g->has_ring ? g->ring_z : FLOOR(g->spawn_z);
        worldgen_at(w, w->seed, rx, rz);
        px = g->has_ring ? FIX(rx) + FIX_ONE / 2 : g->spawn_x;
        py = g->has_ring ? FIX(g->ring_y) : g->spawn_y;
        pz = g->has_ring ? FIX(rz) + FIX_ONE / 2 : g->spawn_z;
        game_note(g, "Back under the sky");
    }
    arrive(g, px, py, pz, yaw);
}

void game_gate(Game *g)
{
    World *w = &g->world;
    fix x, y, z;
    falls_down(g);
    if (w->realm != REALM_END) {
        world_to_realm(w, REALM_END);
        worldgen_at(w, w->seed, END_X, END_Z);
        for (int dx = -2; dx <= 2; dx++)            /* whatever became of it: something to stand on, and room */
            for (int dz = -2; dz <= 2; dz++)
                for (int k = -1; k < 3; k++)
                    edit_if(w, END_X + dx, END_FLOOR + k, END_Z + dz, k < 0 ? B_OBSIDIAN : B_AIR);
        arrive(g, FIX(END_X) + FIX_ONE / 2, FIX(END_FLOOR), FIX(END_Z) + FIX_ONE / 2, DEG(270));
        dragon_arrive(g);
        game_note(g, "The World's End");
        g->note_ms = 4000;
    } else {
        int yaw;
        const int way = city_way(g, &x, &y, &z, &yaw);
        if (way) {                      /* from one place at the World's End to the other */
            worldgen_at(w, w->seed, FLOOR(x), FLOOR(z));
            arrive(g, x, y, z, yaw);
            game_note(g, way == 1 ? "A city, far out" : "The great island");
            return;
        }
        boats_leave(g), carts_leave(g), horse_leave(g);
        to_bed(g, &x, &y, &z);
        arrive(g, x, y, z, g->player.yaw);
        game_note(g, w->realm == REALM_SURFACE ? "Back under the sky" : "Home again");
        if (g->dragon.beaten && !g->dragon.ended)
            g->dragon.ended = 1, g->ending = 1;
    }
    day_now(g);
}

Camera game_camera(const Game *g)
{
    Camera c = {g->player.x, g->player.y + player_eye(&g->player), g->player.z, g->player.yaw, g->player.pitch, 0};
    return c;
}

#define VIEW_AWAY FIX_FRAC(36, 10)         /* the outside camera's place: blocks back */
#define VIEW_SIDE FIX_FRAC(85, 100)        /* and right */
#define VIEW_UP FIX_FRAC(60, 100)          /* and up from the eyes */
#define VIEW_DOWN FIX_FRAC(3, 10)          /* the one in front: this much down */
#define VIEW_IN_MS 600
#define VIEW_NEAR FIX_FRAC(3, 10)          /* let less of the way out: the eyes */
#define VIEW_MS 350                        /* all the way out in this */

/* (the camera looks past the shaped ones: they have more air than block) */
static int blocks_view(Block b) { return block_firm(b) && !block_shaped(b); }

/* Is there room for the camera at (x, y, z), with a sixth of a block round it? */
static int view_fits(const World *w, fix x, fix y, fix z)
{
    static const int8_t ROOM[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};
    for (int k = 0; k < 6; k++)
        if (blocks_view(world_get(w, FLOOR(x + ROOM[k][0] * (FIX_ONE / 6)), FLOOR(y + ROOM[k][1] * (FIX_ONE / 6)),
                                 FLOOR(z + ROOM[k][2] * (FIX_ONE / 6)))))
            return 0;
    return 1;
}

/* How much of the way from c to c + off there is room for: 0 .. 1, looked at in so many
 * steps and then closer, so it changes smoothly as you turn by a wall. */
static fix view_room(const World *w, const Camera *c, const fix off[3], int steps)
{
#define FITS(T) view_fits(w, c->x + fmul(off[0], (T)), c->y + fmul(off[1], (T)), c->z + fmul(off[2], (T)))
    fix ok = 0;
    for (int i = 1; i <= steps; i++) {
        fix bad = FIX_ONE * i / steps;
        if (FITS(bad)) {
            ok = bad;
            continue;
        }
        while (bad - ok > FIX_ONE / 1024) {
            const fix mid = (ok + bad) / 2;
            if (FITS(mid))
                ok = mid;
            else
                bad = mid;
        }
        break;
    }
    return ok;
#undef FITS
}

/* Over your shoulder, up and then across as far as there is room, looking where that camera
 * looks (the steps' sway is left out: from here you see the steps); back: the way out from
 * there. over: how much of the way to the shoulder, 0 (straight behind your eyes) .. 1. */
static Camera view_shoulder(const Game *g, fix over, fix back[3])
{
    const Player *p = &g->player;
    Camera c = {p->x, p->y + P_EYE, p->z, p->yaw, p->pitch, 0};
    if (g->view == CAM_FRONT)
        c.yaw = (c.yaw + ANGLE_STEPS / 2) & ANGLE_MASK, c.pitch = -c.pitch / 2 - DEG(8);
    fix fx, fy, fz;
    camera_forward(&c, &fx, &fy, &fz);
    const fix away = g->horse.riding >= 0 ? VIEW_AWAY * 3 / 2 : VIEW_AWAY;      /* (a horse is long) */
    back[0] = -fmul(fx, away), back[1] = -fmul(fy, away), back[2] = -fmul(fz, away);
    if (g->view == CAM_FRONT) {
        c.y -= VIEW_DOWN;
    } else {
        const fix up[3] = {0, fmul(VIEW_UP, over), 0}, across = fmul(VIEW_SIDE, over);
        c.y += fmul(up[1], view_room(&g->world, &c, up, 3));
        const fix side[3] = {fmul(fcos(c.yaw), across), 0, -fmul(fsin(c.yaw), across)};
        const fix t = view_room(&g->world, &c, side, 4);
        c.x += fmul(side[0], t), c.z += fmul(side[2], t);
    }
    return c;
}

static fix view_clear(const Game *g, fix over)
{
    fix back[3];
    const Camera c = view_shoulder(g, over, back);
    return view_room(&g->world, &c, back, 24);
}

int game_view_camera(const Game *g, Camera *c)
{
    if (g->spying && !g->knocked_out) {
        *c = game_camera(g);
        c->zoom = SPY_ZOOM;
        return 0;
    }
    if (g->view != CAM_EYES && !g->knocked_out && !g->view_in_ms) {
        fix back[3];
        *c = view_shoulder(g, g->view_over, back);
        const fix room = view_room(&g->world, c, back, 24), out = g->view_out < room ? g->view_out : room;
        if (out >= VIEW_NEAR) {
            c->x += fmul(back[0], out), c->y += fmul(back[1], out), c->z += fmul(back[2], out);
            return 1;
        }
    }
    *c = game_camera(g);
    return 0;
}

/* Over the shoulder, or straight behind you where there is no room there (between trees, in a
 * tunnel); it goes back over only once there is clearly room, so it does not waver. */
static void view_side(Game *g)
{
    if (g->view != CAM_BEHIND)
        return;
    const fix over = view_clear(g, FIX_ONE);
    if (over >= FIX_ONE / 2) {
        g->view_straight = 0;
        return;
    }
    const fix straight = view_clear(g, 0);
    if (g->view_straight ? over >= straight : over < FIX_ONE * 2 / 5 && straight > over + FIX_ONE / 5)
        g->view_straight = !g->view_straight;
}

void game_next_view(Game *g)
{
    g->view = (g->view + 1) % CAMS;
    g->view_straight = 0, g->view_over = FIX_ONE;
    view_side(g);
    g->view_over = g->view_straight ? 0 : FIX_ONE;
    const fix room = g->view == CAM_EYES ? 0 : view_clear(g, g->view_over);
    g->view_out = room < VIEW_NEAR ? room : VIEW_NEAR;       /* and out from there */
    g->view_in_ms = room < VIEW_NEAR ? VIEW_IN_MS : 0;
}

/* Out as far as it can go: in at once, out again smoothly. Where it has no room at all it stays
 * in your eyes until there has been some for a while, so it does not jump in and out. */
static void view_update(Game *g, int dt_ms)
{
    if (g->view == CAM_EYES)
        return;
    view_side(g);
    const fix step = FIX_ONE / VIEW_MS * dt_ms, over = g->view_over + (g->view_straight ? -step : step);
    g->view_over = over < 0 ? 0 : over > FIX_ONE ? FIX_ONE : over;
    const fix room = view_clear(g, g->view_over);
    if (room < VIEW_NEAR)
        g->view_in_ms = VIEW_IN_MS;
    else if (g->view_in_ms && room >= VIEW_NEAR * 3 / 2)
        g->view_in_ms = g->view_in_ms > dt_ms ? g->view_in_ms - dt_ms : 0;
    const fix next = g->view_in_ms ? VIEW_NEAR : g->view_out + step;
    g->view_out = next < room ? next : room;
}

static void hurt(Game *g, int points, int by, int from);
static void find_target(Game *g)
{
    Camera c = game_camera(g);
    fix fx, fy, fz;
    camera_forward(&c, &fx, &fy, &fz);
    g->target = world_aim(&g->world, c.x, c.y, c.z, fx, fy, fz, g->mode == MODE_CREATIVE ? REACH : REACH_SURVIVAL);
    /* an animal in front of the block: it is what you act on */
    fix d;
    g->animal_at = animals_pick(&g->animals, c.x, c.y, c.z, fx, fy, fz, REACH, &d);
    if (g->animal_at >= 0 && g->target.hit && g->target.dist < d)
        g->animal_at = -1;
    if (g->animal_at >= 0)
        g->target.hit = 0;
    g->aim = g->animal_at >= 0 ? d : g->target.hit ? g->target.dist : REACH;
    /* a creature in front of all that */
    fix fd;
    g->foe_at = foes_pick(&g->foes, c.x, c.y, c.z, fx, fy, fz, g->aim < STRIKE_REACH ? g->aim : STRIKE_REACH, &fd);
    if (g->foe_at >= 0)
        g->aim = fd, g->target.hit = 0, g->animal_at = -1;
    boats_aim(g), carts_aim(g), dragon_aim(g), blight_aim(g);
}

/* Coming into a village: its name. */
/* The particles' step: what you do that makes some, and what they need to know (motes.h). */
static void motes(Game *g, int dt)
{
    const Player *const p = &g->player;
    Motes *const z = &g->motes;
    if (motes_level && !g->knocked_out) {
        const int under = world_get(&g->world, FLOOR(p->x), FLOOR(p->y - FIX_ONE / 16), FLOOR(p->z));
        if (p->landed > FIX_FRAC(3, 2) && under && under != B_WATER)
            motes_dust(z, under, p->x, p->y, p->z, 220, clampi(FLOOR(p->landed) * 3, 4, 20));
        if (p->running && p->on_ground && under && z->ms / 90 != (z->ms + dt) / 90)
            motes_dust(z, under, p->x - fsin(p->yaw) / 3, p->y, p->z - fcos(p->yaw) / 3, 70, 1);
        if (p->splash)
            motes_add(z, M_BUBBLE, p->x, p->y - FIX_ONE / 4, p->z, FIX_ONE / 2, 120, 0, 8);
        const int fx = brew_shown(&g->fx, z->ms / 400);
        if (fx >= 0 && z->ms / 400 != (z->ms + dt) / 400)
            motes_add(z, M_SWIRL, p->x, p->y + FIX_ONE, p->z, FIX_FRAC(6, 10), 20, fx, 1);
    }
    const int rain = g->weather.kind == FALLS_RAIN && g->world.realm == REALM_SURFACE ? g->weather.level : 0;
    motes_update(z, &(MotesAt){.w = &g->world, .lamps = &g->lamps, .x = p->x, .y = p->y, .z = p->z, .yaw = p->yaw, .under = p->head_in_water,
                               .raining = rain, .storm = 48 + rain / 2}, dt);
}

static void village_name_note(Game *g)
{
    const int x = FLOOR(g->player.x), z = FLOOR(g->player.z);
    const Village *v = g->world.realm == REALM_SURFACE && !g->world.hand_built ? village_at(g->world.seed, x, z) : 0;
    const int in = v && village_clear(v, x, z);
    if (in && !g->in_village) {
        static char note[40];
        snprintf(note, sizeof note, "Welcome to %s", village_name(v));
        game_note(g, note);
        g->note_ms = 3000;
    }
    g->in_village = in;
}

/* One of what you hold is used up (creative: never). */
static void use_one(Game *g)
{
    Slot *s = &g->inv[g->slot];
    if (g->mode == MODE_SURVIVAL && s->count && --s->count == 0)
        memset(s, 0, sizeof *s);
}

void game_use_one(Game *g) { use_one(g); }
void game_hurt(Game *g, int points, int by)
{
    if (g->mode == MODE_SURVIVAL && !g->knocked_out)
        hurt(g, points, by, FROM_NOWHERE);
}
uint32_t game_rnd(Game *g) { return rnd(g); }

/* What you hold wears; when it breaks, it says so. */
static void wear_held(Game *g, int by)
{
    Slot *s = &g->inv[g->slot];
    const int item = s->item;
    if (g->mode != MODE_SURVIVAL || !slot_wear(s, by, rnd(g) >> 4))
        return;
    static char note[40];
    snprintf(note, sizeof note, "Your %s broke", item_name(item));
    game_note(g, note);
}
void game_wear_held(Game *g, int by) { wear_held(g, by); }

/* Things lie down in the middle of block (x, y, z). */
static void spill(Game *g, int item, int n, int x, int y, int z)
{
    drops_item(&g->drops, item, n, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2);
}

static void spill_slot(Game *g, const Slot *s, int x, int y, int z)
{
    drops_thing(&g->drops, s, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2);
}

/* A word with a hearthling, or berries for a gift (one each minute). */
static void meet_folk(Game *g, int i, int item, char *note, size_t size)
{
    static const struct { Item item; uint8_t count; } GIFTS[] = {
        {B_LANTERN, 1}, {B_GLASS, 3}, {I_BREAD, 2}, {I_COAL, 3}, {I_COPPER, 2}, {I_IRON, 1}, {I_AMBER, 1},
        {B_BRICKS, 6}, {I_ARROW, 6}, {I_SEEDS, 4}};
    static const char *const WORDS[] = {
        "Good light to you, traveller", "Berries! I would trade for berries", "The store has two chests. Help yourself",
        "The forge is warm all night", "Shellbacks like reeds, you know", "Doors here need no key. Do close them",
        "The wheat is golden this year", "Mind the rifts. It is dim down there"};
    Animal *a = &g->animals.a[i];
    if (animal_likes(A_FOLK, item) && a->fed_ms > 0) {
        snprintf(note, size, "I am full. Come back in a while");
        return;
    }
    a->act = 0, a->greet_ms = 0, a->walk_ms = a->walk_ms > 0 ? a->walk_ms : 1;      /* stops, and looks at you */
    const uint32_t r = g->animals.rng = g->animals.rng * 1664525u + 1013904223u;
    if (animal_likes(A_FOLK, item)) {
        motes_add(&g->motes, M_HEART, a->x, a->y + FIX(2), a->z, FIX_ONE / 2, 10, 0, 5);
        const int k = (int)((r >> 16) % (sizeof GIFTS / sizeof *GIFTS)), gift = GIFTS[k].item, n = GIFTS[k].count;
        animals_feed(&g->animals, i, item);
        if (g->mode == MODE_SURVIVAL) {
            use_one(g);
            drops_item(&g->drops, gift, n, a->x, a->y + FIX_ONE, a->z);
            snprintf(note, size, "Thank you! Have %d %s", n, item_name(gift));
        } else {
            snprintf(note, size, "Thank you, traveller!");
        }
        return;
    }
    const int k = (int)((r >> 16) % (sizeof WORDS / sizeof *WORDS + 2));
    if (k >= (int)(sizeof WORDS / sizeof *WORDS)) {         /* the way to the next village */
        const int x = FLOOR(a->x), z = FLOOR(a->z);
        const Village *here = village_at(g->world.seed, x, z), *v = village_near(g->world.seed, x, z, here);
        if (v) {
            int vx, vz;
            village_middle(v, &vx, &vz);
            const int dx = vx - x, dz = vz - z, ax = abs(dx), az = abs(dz);
            snprintf(note, size, "%s is %d steps %s%s of here", village_name(v), (ax > az ? ax : az) / 10 * 10,
                     2 * az > ax ? dz > 0 ? "north" : "south" : "",
                     2 * ax > az ? dx < 0 ? (2 * az > ax ? "-west" : "west") : (2 * az > ax ? "-east" : "east") : "");
            return;
        }
    }
    snprintf(note, size, "%s", WORDS[k % (sizeof WORDS / sizeof *WORDS)]);
}

/* On your way down: a blow half as hard again. */
static int falls_on_it(const Player *p)
{
    return p->vy < -FIX_ONE && !p->on_ground && !p->on_ladder && !p->in_water && !p->flying && !p->running;
}

/* How hard you strike: the tool and its KEEN, and half as much again on your way down. */
static int blow_now(const Game *g, uint32_t rune)
{
    const Player *p = &g->player;
    const int keen = enchant_level(rune, E_KEEN), blow = item_blow(game_held(g)) + (keen + 1) / 2 + (keen == 2) +
              3 * fx_on(&g->fx, FX_STRENGTH) - 4 * fx_on(&g->fx, FX_WEAK);
    if (blow <= 0)
        return 0;
    return (falls_on_it(p) ? blow * 3 / 2 : blow) + (game_held(g) == I_MACE ? trials_mace(g) : 0);
}

/* Strike an animal (it runs off) or give it what you hold (its food: it follows you). */
static void animal_struck(Game *g, int i, int points, int plenty, fix px, fix pz);
static void held_becomes(Game *g, int item);

/* a bow, or a crossbow, loaded or not */
static int shoots(int item) { return item == I_BOW || item == I_CROSSBOW || item == I_LOADED || item == I_ROCKET_BOW || item == I_TRIDENT; }

static void act_on_animal(Game *g, const Input *in)
{
    const int i = g->animal_at;
    if (in->break_held && !g->scare_held) {
        const uint32_t rune = g->inv[g->slot].count ? g->inv[g->slot].enchant : 0;
        const int blow = g->mode == MODE_CREATIVE ? 99 : blow_now(g, rune);
        int level;
        if (falls_on_it(&g->player))
            motes_add(&g->motes, M_CRIT, g->animals.a[i].x, g->animals.a[i].y + FIX_ONE, g->animals.a[i].z, FIX_ONE / 3, 500, 0, 10);
        if (game_held(g) == I_MACE)
            trials_landed(g), wear_held(g, 1);
        animal_struck(g, i, blow, enchant_level(rune, E_PLENTY), g->player.x, g->player.z);
        if (!animal_folk(g->animals.a[i].kind) && g->animals.a[i].kind != A_GUARD && item_tool(game_held(g), &level))
            wear_held(g, 1);
        hand_do(&g->hand, HAND_SWING);
    }
    if (in->place_held && g->place_wait <= 0 && !shoots(game_held(g)) && !item_splash(game_held(g))) {
        const int kind = g->animals.a[i].kind, item = game_held(g);
        int fed;
        static char note[60];
        const char *say;
        if (pets_use(g, i, item, &say) || horse_use(g, i, item, &say)) {
            if (say)
                game_note(g, say);
            hand_do(&g->hand, HAND_PUT);
            g->place_wait = ACT_REPEAT_MS;
            return;
        }
        if (kind == A_FOLK) {
            meet_folk(g, i, item, note, sizeof note);
            if (!animal_likes(A_FOLK, item) && !folk_open(g, i)) {
                snprintf(note, sizeof note, "It has no work. Put a place to work near it");
            } else if (!animal_likes(A_FOLK, item)) {   /* and shows what it has to trade */
                g->trade_says = note, g->trade_top = 0;
                g->bag_open = 1, g->bag_cur = 0, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
                g->place_wait = ACT_REPEAT_MS;
                return;
            }
        } else if (kind == A_TRADER) {
            folk_open(g, i);
            g->trade_says = "Rare things from far away! Today only", g->trade_top = 0;
            g->bag_open = 1, g->bag_cur = 0, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
            g->place_wait = ACT_REPEAT_MS;
            return;
        } else if (kind == A_GUARD) {
            snprintf(note, sizeof note, "The iron guard watches over the village");
        } else if (item == I_BUCKET && (kind == A_COW || kind == A_GOAT)) {
            const int young = g->animals.a[i].baby_ms > 0;
            if (!young)
                held_becomes(g, I_MILK_BUCKET);
            snprintf(note, sizeof note, young ? "It is too young" : "A bucket of milk");
        } else if (item == I_SHEARS && kind == A_SHEEP) {
            const Animal *a = &g->animals.a[i];
            const int wool = animals_shear(&g->animals, i);
            if (g->mode == MODE_SURVIVAL)
                drops_item(&g->drops, B_WOOL, wool, a->x, a->y + FIX_ONE, a->z);
            if (wool)
                wear_held(g, 1);
            snprintf(note, sizeof note, wool ? "Shorn. It will grow back" : a->baby_ms ? "It is too young" : "Its wool is growing back");
        } else if ((fed = animals_feed(&g->animals, i, item)) != 0) {
            const Animal *a = &g->animals.a[i];
            const int pet = kind == A_WOLF || kind == A_CAT || kind == A_PARROT;
            use_one(g);
            g->changes++;
            snprintf(note, sizeof note, fed == 2 ? "The %s sniffs at you. Another?" : pet && !a->love_ms ? "The %s is yours. Use it: it sits" : !a->kept && kind != A_BEE ? "The %s follows you. You keep enough" : a->baby_ms ? "The young %s grows"
                     : a->love_ms ? "The %s follows you. Feed another" : "The %s follows you", animal_name(kind));
        } else if ((fed = animals_tell(&g->animals, i)) >= 0) {
            g->changes++;
            snprintf(note, sizeof note, fed ? "The %s stays here" : "The %s comes with you", animal_name(kind));
        } else if (animal_drifts(kind)) {
            snprintf(note, sizeof note, "A %s", animal_name(kind));
        } else if (kind == A_BEAR) {
            snprintf(note, sizeof note, "It growls. Keep away from its cubs");
        } else if (kind == A_SHELLBACK && g->animals.a[i].eggs) {
            snprintf(note, sizeof note, "She looks for sand to lay her eggs in");
        } else {
            snprintf(note, sizeof note, "It would like %s", item_name(animal_food(kind)));
        }
        game_note(g, note);
        hand_do(&g->hand, HAND_PUT);
        g->place_wait = ACT_REPEAT_MS;
    }
}

/* What you have falls where you died, and some of your experience with it. */
static void drop_all(Game *g)
{
    const fix x = g->player.x, y = g->player.y + FIX_ONE / 2, z = g->player.z;
    g->drops.realm = (uint8_t)g->world.realm;
    for (int i = 0; i < BAG_SLOTS; i++)
        drops_thing(&g->drops, &g->inv[i], x, y, z);
    for (int i = 0; i < WORN_SLOTS; i++)
        drops_thing(&g->drops, &g->worn[i], x, y, z);
    memset(g->inv, 0, sizeof g->inv), memset(g->worn, 0, sizeof g->worn);
    int into, of;
    const int xp = 7 * xp_level(g->xp, &into, &of);
    drops_xp(&g->drops, xp < 100 ? xp : 100, x, y, z);
    g->xp = 0;
}

/* A life charm in your hand or at your side breaks, and you live. */
static int charmed(Game *g)
{
    Slot *const s = g->inv[g->slot].count && g->inv[g->slot].item == I_CHARM ? &g->inv[g->slot] : &g->worn[WORN_ARM];
    if (!s->count || s->item != I_CHARM)
        return 0;
    *s = (Slot){0};
    fx_clear(&g->fx);
    fx_add(&g->fx, FX_REGEN, 2, 40000), fx_add(&g->fx, FX_FIRE, 1, 40000);
    g->health = 2, g->safe_ms = 1500, g->burn_ms = 0, g->changes++;
    chips_puff(&g->chips, g->player.x, g->player.y + FIX_ONE, g->player.z, FIX_ONE / 2, 250, 214, 92, 10);
    motes_add(&g->motes, M_SPARK, g->player.x, g->player.y + FIX_ONE, g->player.z, FIX_ONE, 700, RGB(120, 236, 120), 24);
    game_note(g, "The life charm breaks, and you live");
    deed_do(g, DEED_CHARM);
    return 1;
}

/* by: HURT_*. The bag closes: behind it you would not see what is at you. */
static void hurt(Game *g, int points, int by, int from)
{
    if (points <= 0)
        return;
    if (by >= HURT_FOE || by == HURT_BLAST)
        points = g->difficulty <= EASY ? (points + 1) / 2 : g->difficulty == HARD ? points * 3 / 2 : points;
    if (by >= HURT_LAVA && by != HURT_POISON && by != HURT_MAGIC && by != HURT_BLIGHT && !g->through) {              /* armour: each of its points takes 4% off a blow */
        int off = 0, firm = 0;                   /* (and emberite a little more, whatever else is worn) */
        for (int i = 0; i < ARMOUR_SLOTS; i++)
            if (g->worn[i].count) {
                off += 4 * item_armour(g->worn[i].item) + 4 * enchant_level(g->worn[i].enchant, E_WARDING) + 2 * item_emberite(g->worn[i].item), firm += item_emberite(g->worn[i].item);
                const int item = g->worn[i].item;
                if (slot_wear(&g->worn[i], 1 + points / 5, rnd(g) >> 4)) {
                    static char note[40];
                    snprintf(note, sizeof note, "Your %s broke", item_name(item));
                    game_note(g, note);
                }
            }
        g->hurt_rest += points * (100 - (off < 80 + firm ? off : 80 + firm));
        points = g->hurt_rest / 100, g->hurt_rest %= 100;
    }
    g->through = 0;
    if (fx_on(&g->fx, FX_TOUGH) && by != HURT_HUNGER && by != HURT_VOID) {      /* toughness: a fifth off for each level, the rest kept for the next blow */
        const int left = points * (5 - fx_on(&g->fx, FX_TOUGH)) + g->tough_rest;
        points = left / 5, g->tough_rest = left % 5;
    }
    g->health -= points;
    g->tired += 25;
    g->sleep_ms = 0;
    g->hurt_by = by, g->hurt_from = from;
    if (g->bag_open)
        bag_close(g);
    g->regen_ms = 0;
    g->hurt_ms = HURT_FLASH_MS;
    player_knock(&g->player, FIX(3));
    if (g->health <= 0 && !charmed(g)) {
        g->health = 0;
        g->knocked_out = 1;
        g->died.on = 1, g->died.realm = g->world.realm, g->died.x = FLOOR(g->player.x), g->died.y = FLOOR(g->player.y), g->died.z = FLOOR(g->player.z);
        g->out_drawn = 0;
        if (g->drops_all)
            drop_all(g);
    }
}

/* do you stand on wool? No step is heard there */
static int on_wool(const Game *g)
{
    const Player *p = &g->player;
    const Block b = world_get(&g->world, FLOOR(p->x), FLOOR(p->y - FIX_ONE / 16), FLOOR(p->z)), at = world_get(&g->world, FLOOR(p->x), FLOOR(p->y + FIX_ONE / 32), FLOOR(p->z));
    return p->on_ground && (item_matches(ITEM_OF(b), RG_ANY_WOOL) || shape_rug(b) || shape_rug(at));
}

/* you, as they see you */
static Prey prey_now(const Game *g)
{
    const Player *p = &g->player;
    int worn = 0;
    for (int i = 0; i < ARMOUR_SLOTS; i++)
        worn += g->worn[i].count > 0;
    const Prey you = {.unseen = fx_on(&g->fx, FX_UNSEEN) ? 1 + worn : 0, .x = p->x, .y = p->y, .z = p->z, .eye = player_eye(p), .yaw = p->yaw, .in_water = p->in_water,
                      .prey = g->mode == MODE_SURVIVAL && g->difficulty && !g->clock_off, .night = g->animals.night, .hard = g->difficulty == HARD,
                      .quiet = (p->sneaking || on_wool(g) || (p->vx < FIX_ONE && p->vx > -FIX_ONE && p->vz < FIX_ONE && p->vz > -FIX_ONE && p->on_ground))};
    return you;
}

static void blast(Game *g, int bx, int by, int bz, int most);
static void hurt(Game *g, int points, int by, int from);

/* Something from (off) turned off the way you look: does your shield stop it? Then it wears. */
static int guarded(Game *g, int points, int off)
{
    Slot *const s = &g->worn[WORN_ARM];
    if (!game_guards(g) || !s->count || off > DEG(90) || off < -DEG(90))
        return 0;
    g->tired += 10;
    if (points >= 3 && g->mode == MODE_SURVIVAL && slot_wear(s, points + 1, rnd(g) >> 4))
        game_note(g, "Your shield broke"), g->guard_ms = 0;
    chips_puff(&g->chips, g->player.x + fsin(g->player.yaw) / 2, g->player.y + FIX_FRAC(13, 10), g->player.z + fcos(g->player.yaw) / 2, FIX_ONE / 6,
               150, 116, 72, 4);
    return 1;
}

/* The dark a horn's cry brings, and what it woke: it closes in while they are about. */
#define DARK_MS 6000
#define DARK_EVERY_MS 110
static void darkens(Game *g, int stir, int dt)
{
    int near = 0;
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *const f = &g->foes.f[i];
        near |= f->alive && f->kind == F_STONEGRIM && f->cross && !f->dying_ms && abs(FLOOR(f->x - g->player.x)) < 20 && abs(FLOOR(f->z - g->player.z)) < 20;
    }
    g->dark_ms = stir ? DARK_MS : near && g->dark_ms < 1500 ? 1500 : g->dark_ms > dt ? g->dark_ms - dt : 0;
    const int to = !g->dark_ms ? 0 : fx_on(&g->fx, FX_NIGHT) ? RENDER_DARKS / 3 : RENDER_DARKS;
    if (g->dark == to || (g->dark_step += dt) < DARK_EVERY_MS)
        return;
    g->dark_step = 0, g->dark += g->dark < to ? 1 : -1, g->stir++;
}

/* The hostile creatures: what they do, and what they do to you. */
static void foes(Game *g, int dt)
{
    const Player *p = &g->player;
    const Prey you = prey_now(g);
    foes_update(&g->foes, &g->world, &you, &g->chips, dt);
    const int dug = g->changes != g->heard;          /* (digging and building is heard too) */
    g->heard = g->changes;
    const int stir = caves_update(&g->caves, &g->world, &g->foes, &you, &g->chips, dug || !you.quiet, dt);
    if (stir)
        game_note(g, stir == CAVES_WOKEN ? "It has woken. Don't make a sound" : g->caves.cries > 1 ? "The horn cries again. It is near" : "A horn cries out in the dark");
    for (int i = 0; i < g->caves.sensors; i++)
        if (g->caves.felt >> i & 1)
            g->stir += (unsigned)spark_feel(&g->spark, &g->world, g->caves.sensor[i].x, g->caves.sensor[i].y, g->caves.sensor[i].z);
    if (g->foes.warns)
        game_note(g, "It draws breath. Get away from it");
    darkens(g, stir, dt);
    const Blow b = g->foes.blow.points ? g->foes.blow : g->blight.blow.points ? g->blight.blow : g->dragon.blow;
    if (g->foes.blast)
        blast(g, g->foes.blast_x, g->foes.blast_y, g->foes.blast_z, g->foes.blast == 2 ? 34 : g->foes.blast == 3 ? 160 : 105);
    g->safe_ms = g->safe_ms > dt ? g->safe_ms - dt : 0;
    g->strike_ms = g->strike_ms > dt ? g->strike_ms - dt : 0;
    g->foe_ms = g->foe_ms > dt ? g->foe_ms - dt : 0;
    if (!b.points || (g->safe_ms && !b.through) || (b.by == F_CINDER && fx_on(&g->fx, FX_FIRE)))
        return;
    /* the side it came from, against the way it throws you */
    const int off = turn_to(p->yaw, heading(-b.vx, -b.vz));
    g->safe_ms = SAFE_MS;
    if (b.by != F_DRAGON && !b.through && guarded(g, b.points, off)) {
        if (b.who)
            foes_stopped(&g->foes, b.who - 1, p->x, p->z);
        return;
    }
    int firm = 0;                                       /* emberite holds you to the ground */
    for (int i = 0; i < ARMOUR_SLOTS; i++)
        firm += g->worn[i].count && item_emberite(g->worn[i].item);
    player_push(&g->player, b.vx * (8 - firm) / 8, b.vy * (8 - firm) / 8, b.vz * (8 - firm) / 8);
    /* (a witch throws one of three: slowness, poison, or what only hurts) */
    const int brew = b.by != F_WITCH ? 0 : 1 + (int)(rnd(g) % 3);
    g->through = b.through;
    hurt(g, brew == 1 || brew == 2 ? 1 : b.points, HURT_FOE + b.by, FROM_FRONT + ((off + DEG(45)) & ANGLE_MASK) / DEG(90) % 4);
    if (g->mode != MODE_SURVIVAL || g->knocked_out)
        return;
    if (brew) {
        if (brew < 3)
            fx_add(&g->fx, brew == 1 ? FX_SLOW : FX_POISON, 1, 10000);
        game_note(g, brew == 1 ? "The brew slows you" : brew == 2 ? "The brew is poison" : "The brew burns");
    } else if (b.by == F_CAVE_SPIDER) {
        fx_add(&g->fx, FX_POISON, 1, 7000);
        game_note(g, "Its bite is poison. Milk helps");
    } else if (b.by == F_BLIGHT) {
        blight_bit(g);
    } else if (b.lift_ms) {
        g->player.lift_ms = b.lift_ms, g->player.gliding = 0;
        game_note(g, "It lifts you off your feet");
    } else if (b.chill_ms) {
        g->player.chill_ms = b.chill_ms, g->chill_by = b.by;
        game_note(g, "Chilled to the bone");
    }
}

/* What a fallen creature leaves, on the ground where it stood: its own, more with PLENTY, and
 * experience by how hard it was. */
static void foe_leaves(Game *g, int kind, int item, int n, int plenty, int whole, fix x, fix y, fix z)
{
    if (g->mode != MODE_SURVIVAL)
        return;
    if (n && plenty)
        n += (int)(rnd(g) % (uint32_t)(plenty + 1));
    y += FIX_ONE / 2;
    drops_item(&g->drops, item, n, x, y, z);
    if (kind == F_IMP)
        n = 0;
    if (kind == F_SKELETON || kind == F_FROST || kind == F_RAIDER)
        drops_item(&g->drops, I_ARROW, (int)(rnd(g) % 3), x, y, z);
    else if ((kind == F_SPIDER || kind == F_CAVE_SPIDER) && rnd(g) % 3)
        drops_item(&g->drops, I_STRING, 1 + (int)(rnd(g) % 2), x, y, z);
    else if (kind == F_GLOOMWING)
        drops_item(&g->drops, I_FEATHER, 1 + (int)(rnd(g) % 2), x, y, z);
    /* and what potions are brewed from (2.8) */
    static const Item BREWS_OF_HERS[] = {I_SUGAR, I_SPIDER_EYE, I_GLOW_DUST, I_POWDER, I_SPARK_DUST, I_STICK};
    const uint32_t r = rnd(g) >> 5;
    const int more = plenty ? (int)(rnd(g) % (uint32_t)(plenty + 1)) : 0;
    if ((kind == F_SPIDER || kind == F_CAVE_SPIDER) && (r % 3 == 0 || more))
        drops_item(&g->drops, I_SPIDER_EYE, 1, x, y, z);
    else if (kind == F_DRIFTER && (r % 2 || more))
        drops_item(&g->drops, I_TEAR, 1, x, y, z);
    else if (kind == F_MAGMA && whole >= 10 && (r % 2 || more))
        drops_item(&g->drops, I_MAGMA_CREAM, 1, x, y, z);
    else if (kind == F_GLOOMWING && (r % 2 || more))
        drops_item(&g->drops, I_MEMBRANE, 1, x, y, z);
    else if (kind == F_WITCH)
        drops_item(&g->drops, BREWS_OF_HERS[r % (sizeof BREWS_OF_HERS / sizeof *BREWS_OF_HERS)], 1 + (int)(r / 64 % 3) + more, x, y, z);
    else if (kind == F_RAIDER && r % 12 == 0) {
        const Slot bow = {.item = I_CROSSBOW, .count = 1, .wear = (uint16_t)(100 + r / 16 % 300)};
        drops_thing(&g->drops, &bow, x, y, z);
    }
    else if (kind == F_SENTINEL && (r % 5 < 2 || more))
        drops_item(&g->drops, I_SEA_CRYSTALS, 1, x, y, z);
    else if (kind == F_ELDER)
        drops_item(&g->drops, I_SEA_CRYSTALS, 2 + (int)(r % 3) + more, x, y, z);
    if (kind == F_ELDER || (kind == F_SEA_ZOMBIE && r % 12 == 0)) {
        const Slot trident = {.item = I_TRIDENT, .count = 1, .wear = (uint16_t)(kind == F_ELDER ? 0 : 60 + r / 16 % 150)};
        drops_thing(&g->drops, &trident, x, y, z);
    }
    if (kind == F_KNIGHT && (int)(r / 4 % 100) < 5 + 2 * plenty)
        drops_item(&g->drops, I_SKULL, 1, x, y, z);
    drops_xp(&g->drops, whole < 10 ? 1 : kind == F_IMP ? 3 : kind == F_CALLER ? 10 : whole >= 40 ? 20 : 5, x, y, z);
}

/* One of them struck for so many points from (px, pz): its bar, and what it leaves. 1: that was the end of it. */
static int foe_hit(Game *g, int i, int points, int force, int plenty, fix px, fix pz)
{
    const Foe *f = &g->foes.f[i];
    int item, n;
    const int kind = f->kind, whole = foe_health(f);
    const fix fx = f->x, fy = f->y, fz = f->z;
    if (wilds_tied(g, i, 1)) {                          /* a gnarl: it is its heart you have to find */
        g->foe_ms = FOE_SHOWN_MS, g->foe_kind = kind, g->foe_of = whole, g->foe_hp = f->hp;
        return 0;
    }
    const int gone = foes_strike(&g->foes, i, points, px, pz, &g->chips, &item, &n);
    if (force && !gone)
        foes_shove(&g->foes, i, force);
    g->foe_ms = gone ? FOE_DOWN_MS : FOE_SHOWN_MS, g->foe_kind = kind, g->foe_of = whole;
    g->foe_hp = gone || f->hp < 0 ? 0 : f->hp;
    if (gone)
        mansion_fell(g, i);
    if (gone && kind == F_LURKER)
        city_fell(g, FLOOR(fx), FLOOR(fy), FLOOR(fz));
    if (gone && kind == F_ELDER)
        temple_fell(g, FLOOR(fx), FLOOR(fz));
    if (gone)
        foe_leaves(g, kind, item, n, plenty, whole, fx, fy, fz), motes_add(&g->motes, M_CLOUD, fx, fy + FIX_ONE / 2, fz, FIX_ONE / 2, 60, 0, 9);
    return gone;
}

/* The same, and it was you. */
static void foe_struck(Game *g, int i, int points, int force, int plenty, fix px, fix pz)
{
    const int kind = g->foes.f[i].kind;
    if (!foe_hit(g, i, points, force, plenty, px, pz))
        return;
    g->slain++;
    deed_do(g, DEED_FOE);
    if (g->difficulty == HARD)
        deed_do(g, DEED_HARD);
    if (kind == F_STONEGRIM)
        deed_do(g, DEED_GRIM);
}

void game_strike_foe(Game *g, int i, int points, fix px, fix pz) { foe_struck(g, i, points, 0, 0, px, pz); }
void game_strike_animal(Game *g, int i, int points, fix px, fix pz) { animal_struck(g, i, points, 0, px, pz); }

/* Your wolves and the villages' guards: each goes for the nearest monster near it, and strikes it. */
static void defenders(Game *g)
{
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *a = &g->animals.a[i];
        if (!animal_fights(a) || a->realm != g->world.realm)
            continue;
        int at = -1;
        fix best = FIX(a->kind == A_GUARD ? 14 : 10);
        for (int k = 0; k < FOES_MAX; k++) {
            const Foe *f = &g->foes.f[k];
            const fix dx = f->x > a->x ? f->x - a->x : a->x - f->x, dz = f->z > a->z ? f->z - a->z : a->z - f->z;
            const fix dy = f->y > a->y ? f->y - a->y : a->y - f->y, d = dx > dz ? dx : dz;
            if (f->alive && !f->dying_ms && f->kind != F_PUFFCAP && f->kind != F_GNARL && (f->kind != F_TUSKER || f->cross) && d < best && dy < FIX(3))
                best = d, at = k;
        }
        if (at < 0)
            continue;
        a->chase_ms = 400, a->cx = g->foes.f[at].x, a->cz = g->foes.f[at].z;
        if (!a->bite_ms && best < FIX_FRAC(a->kind == A_GUARD ? 22 : 16, 10)) {
            a->bite_ms = 1000;
            if (!foe_hit(g, at, a->kind == A_GUARD ? 12 : a->kind == A_FOX ? 2 : 4, a->kind == A_GUARD ? 2 : 0, 0, a->x, a->z))
                pets_bitten(g, i, at);
        }
    }
}

/* An animal struck: what it leaves. */
static void animal_struck(Game *g, int i, int points, int plenty, fix px, fix pz)
{
    const Animal was = g->animals.a[i];
    Left left;
    if (!animals_strike(&g->animals, i, points, px, pz, plenty, &left))
        return;
    horse_spill(g, i);
    g->changes += was.kept;
    for (int k = 0; k < 2 && g->mode == MODE_SURVIVAL; k++)
        drops_item(&g->drops, left.item[k], left.n[k], was.x, was.y + FIX_ONE / 4, was.z);
    if (g->mode == MODE_SURVIVAL && was.kind == A_TUMBLER && !was.baby_ms && rnd(g) % 10 < 1u + (unsigned)plenty)
        drops_item(&g->drops, I_FOOT, 1, was.x, was.y + FIX_ONE / 4, was.z);
    if (g->mode == MODE_SURVIVAL && left.xp)
        drops_xp(&g->drops, left.xp, was.x, was.y + FIX_ONE / 4, was.z);
}

/* ---- fireworks (3.2) ---- */

static const uint8_t STARS[8][3] = {{255, 84, 64}, {255, 204, 72}, {120, 232, 110}, {96, 170, 255}, {214, 120, 255}, {250, 250, 250}, {255, 150, 60}, {110, 240, 236}};

/* One bursts: a ball of stars in two colours, and from a crossbow it hurts all that is near. */
static void rocket_bursts(Game *g, fix x, fix y, fix z, int shot)
{
    const uint32_t r = rnd(g) >> 6;
    const uint8_t *const a = STARS[r & 7], *const b = STARS[(r >> 3) % 3 ? r >> 5 & 7 : r & 7];
    motes_burst(&g->motes, x, y, z, shot ? 1000 : 1500, RGB(a[0], a[1], a[2]), RGB(b[0], b[1], b[2]), shot ? 32 : 60);
    for (int i = 0; i < FOES_MAX && shot; i++) {
        const Foe *f = &g->foes.f[i];
        const fix dx = f->x > x ? f->x - x : x - f->x, dy = f->y + FIX_ONE > y ? f->y + FIX_ONE - y : y - f->y - FIX_ONE, dz = f->z > z ? f->z - z : z - f->z;
        const fix d = dx > dz ? dx > dy ? dx : dy : dz > dy ? dz : dy;
        if (f->alive && !f->dying_ms && d < FIX(4))
            foe_struck(g, i, d < FIX(2) ? 11 : 7, 1, 0, x, z);
    }
}

/* One set off in your hand: on wings it takes you along, else it goes up from where you look. */
static void rocket_use(Game *g)
{
    const Pick *const t = &g->target;
    Player *const p = &g->player;
    g->place_wait = ACT_REPEAT_MS;
    if (p->gliding) {
        p->boost_ms = 1500;
        motes_add(&g->motes, M_CLOUD, p->x, p->y, p->z, FIX_ONE / 3, 120, 0, 6);
        deed_do(g, DEED_ROCKET);
    } else if (t->hit) {
        const fix x = FIX(t->x) + FIX_ONE / 2 + t->nx * FIX_FRAC(7, 10), z = FIX(t->z) + FIX_ONE / 2 + t->nz * FIX_FRAC(7, 10);
        const fix y = FIX(t->y) + (t->ny > 0 ? FIX_ONE + FIX_ONE / 4 : t->ny < 0 ? -FIX_ONE / 2 : FIX_ONE / 2);
        arrows_rocket(&g->arrows, x, y, z, (fix)(rnd(g) >> 8) % FIX_ONE - FIX_ONE / 2, FIX(8), (fix)(rnd(g) >> 8) % FIX_ONE - FIX_ONE / 2, 1,
                      1200 + (int)(rnd(g) >> 8) % 600);
    } else {
        return;
    }
    hand_do(&g->hand, HAND_PUT);
    use_one(g);
}

/* Their trails, and yours. */
static void rocket_trails(Game *g, int dt)
{
    for (int i = 0; i < ARROWS_MAX; i++) {
        const Arrow *const a = &g->arrows.a[i];
        if (a->ms && a->rocket)
            motes_add(&g->motes, M_SPARK, a->x, a->y - (a->rocket == 1 ? FIX_ONE / 4 : 0), a->z, FIX_ONE / 12, 160, 0, 1 + dt / 40);
    }
    if (g->player.boost_ms > 0)
        motes_add(&g->motes, M_SPARK, g->player.x, g->player.y + FIX_ONE / 4, g->player.z, FIX_ONE / 4, 300, 0, 1 + dt / 40);
}

/* your arrows: on their way, and what they hit */
static void arrows(Game *g, int dt)
{
    rocket_trails(g, dt);
    ArrowHit hit[ARROWS_MAX];
    trident_flies(g);
    const int n = arrows_update(&g->arrows, &g->world, &g->foes, &g->animals, dt, hit, ARROWS_MAX);
    for (int i = 0; i < n; i++) {
        const ArrowHit *h = &hit[i];
        if (h->rocket) {
            rocket_bursts(g, h->x, h->y, h->z, h->rocket == 2);
            continue;
        }
        if (h->foe >= 0 && g->foes.f[h->foe].kind == F_GALE && !h->trident) {          /* (it blows them back) */
            if (!foes_return(&g->foes, h->foe, g->player.x, g->player.y + FIX_ONE, g->player.z))
                drops_item(&g->drops, I_ARROW, 1, h->x, h->y, h->z);
        } else if (h->foe >= 0)
            foe_struck(g, h->foe, h->points, h->force, 0, h->from_x, h->from_z);
        else if (h->beast >= 0)
            animal_struck(g, h->beast, h->points, 0, h->from_x, h->from_z);
        else if (h->block && !h->trident && g->mode == MODE_SURVIVAL)
            drops_item(&g->drops, I_ARROW, 1, h->x, h->y, h->z);        /* to be used again */
        if (h->trident)
            trident_lands(g, h->at, h->x, h->y, h->z);
    }
    if (g->temple.thrown.count) {       /* (another realm, or you fell: what flew then is with you again) */
        int flies = 0;
        for (int i = 0; i < ARROWS_MAX; i++)
            flies |= g->arrows.a[i].ms && g->arrows.a[i].trident;
        if (!flies)
            trident_home(g);
    }
}

/* Strike the creature aimed at: at once when the key goes down, then again and again while
 * it is held. */
int game_strike(Game *g)
{
    g->strike_ms = item_blow_ms(game_held(g));
    hand_do(&g->hand, HAND_SWING);
    const uint32_t rune = g->inv[g->slot].count ? g->inv[g->slot].enchant : 0;
    const int points = blow_now(g, rune);
    int level;
    if (game_held(g) == I_MACE)
        trials_landed(g), wear_held(g, 1);
    const int tool = item_tool(game_held(g), &level);
    if (tool || game_held(g) == I_TRIDENT)
        wear_held(g, tool == TOOL_SWORD || !tool ? 1 : 2);
    g->tired += 25;
    return points;
}

static void strike(Game *g)
{
    if (g->strike_ms)
        return;
    const uint32_t rune = g->inv[g->slot].count ? g->inv[g->slot].enchant : 0;
    const int points = game_strike(g);
    if (falls_on_it(&g->player))
        motes_add(&g->motes, M_CRIT, g->foes.f[g->foe_at].x, g->foes.f[g->foe_at].y + FIX_ONE, g->foes.f[g->foe_at].z, FIX_ONE / 3, 500, 0, 10);
    const Foe *const at = &g->foes.f[g->foe_at];
    if ((at->kind == F_SENTINEL || at->kind == F_ELDER) && !at->dying_ms && at->mood != M_HUNT)      /* its spines are out */
        hurt(g, 2, HURT_FOE + at->kind, FROM_FRONT);
    foe_struck(g, g->foe_at, points, enchant_level(rune, E_FORCE), enchant_level(rune, E_PLENTY), g->player.x, g->player.z);
}

void game_strike_at(Game *g) { strike(g); }

/* survival: falls, air under water, food, health coming back */
static void body(Game *g, int dt)
{
    const Player *p = &g->player;
    const fix landed = trials_soft(g);
    if (landed > FALL_SAFE)
        hurt(g, (((landed - FALL_SAFE + FIX_ONE - FIX_ONE / 16) >> 16) * (100 - 12 * (g->worn[3].count ? enchant_level(g->worn[3].enchant, E_SOFT) : 0)) + 50) / 100,
             HURT_FALL, FROM_NOWHERE);
    if (p->in_lava)
        g->burn_ms = BURN_MS;
    else if (p->in_water)
        g->burn_ms = g->burn_rest = 0;
    if (g->burn_ms > 0) {               /* in lava two hearts every half second, then half a heart a second */
        const int each = p->in_lava ? 500 : 1000;
        g->burn_ms -= dt;
        for (g->burn_rest += dt; g->burn_rest >= each && !g->knocked_out; g->burn_rest -= each)
            if (!fx_on(&g->fx, FX_FIRE))
                hurt(g, p->in_lava ? 4 : 1, p->in_lava ? HURT_LAVA : HURT_FIRE, FROM_NOWHERE);
        if (rnd(g) % 4 == 0)
            chips_puff(&g->chips, p->x, p->y + FIX_ONE, p->z, FIX_ONE / 2, 250, 150, 40, 1);
    }
    if (g->heal_ms > 0) {
        if (g->heal_ms / 1250 != (g->heal_ms - dt) / 1250 && g->health < HEALTH_MAX)
            g->health++;
        g->heal_ms -= dt;
    }
    if (p->head_in_water && !p->in_lava && !fx_on(&g->fx, FX_GILLS)) {
        g->air_ms -= dt;
        if (g->air_ms <= 0) {
            g->air_ms = 0;
            for (g->drown_ms += dt; g->drown_ms >= DROWN_MS && !g->knocked_out; g->drown_ms -= DROWN_MS)
                hurt(g, 2, HURT_AIR, FROM_NOWHERE);
        }
    } else {
        g->air_ms += dt * 10;           /* back to full in a second */
        if (g->air_ms > AIR_MS)
            g->air_ms = AIR_MS;
        g->drown_ms = 0;
    }
    if (!g->difficulty) {               /* peaceful: you never go hungry, and mend by yourself */
        g->tired = 0;
        for (g->regen_ms += dt; g->regen_ms >= 1000; g->regen_ms -= 1000)
            g->health += g->health < HEALTH_MAX, g->food += g->food < FOOD_MAX;
        return;
    }
    /* food: what you do tires you, and that uses it up */
    const fix fast = (p->vx < 0 ? -p->vx : p->vx) + (p->vz < 0 ? -p->vz : p->vz);
    g->tired_rest += dt * (p->in_water ? fast > FIX(1) ? 6 : 0 : p->running && fast > FIX(2) ? 140 : 0);
    g->tired += p->jumped * (p->running ? 50 : 12);
    g->tired += g->tired_rest / 1000, g->tired_rest %= 1000;
    while (g->tired >= TIRED_POINT) {
        g->tired -= TIRED_POINT;
        if (g->sated >= TIRED_POINT)
            g->sated -= TIRED_POINT;
        else if (g->food > 0)
            g->food--, g->sated = 0;
    }
    if (g->knocked_out)
        return;
    const int starve = g->difficulty == EASY ? HEALTH_MAX / 2 : g->difficulty == HARD ? 0 : 1;      /* down to this */
    if (g->food >= FOOD_HEALS && g->health < HEALTH_MAX) {
        const int each = g->food == FOOD_MAX && g->sated > 0 ? REGEN_FULL_MS : REGEN_MS;
        for (g->regen_ms += dt; g->regen_ms >= each && g->health < HEALTH_MAX; g->regen_ms -= each)
            g->health++, g->tired += HEAL_TIRES;
    } else if (!g->food && g->health > starve) {   /* starving */
        for (g->regen_ms += dt; g->regen_ms >= STARVE_MS && g->health > starve && !g->knocked_out;) {
            const int ms = g->regen_ms - STARVE_MS;
            hurt(g, 1, HURT_HUNGER, FROM_NOWHERE);
            g->regen_ms = ms;
        }
    } else {
        g->regen_ms = 0;
    }
}

/* The block aimed at is gone. */
static void broken(Game *g, int block, int x, int y, int z)
{
    folk_broken(g, (Block)block, x, y, z);
    chips_burst(&g->chips, block, x, y, z);
}

/* The other half of a door or a bed: *x, *y, *z moved to it; 0 for anything else. */
static int other_half(Block b, int *x, int *y, int *z)
{
    if (shape_door(b)) {
        *y += (b - S_DOOR) & 4 ? -1 : 1;
        return 1;
    }
    if (shape_bed(b)) {
        const int8_t *d = SIDE_STEP[bed_bits(b) & 3];
        const int way = bed_bits(b) & 4 ? -1 : 1;
        *x += way * d[0], *z += way * d[1];
        return 1;
    }
    if (shape_banner(b) || shape_stand(b)) {
        *y += (shape_banner(b) ? (b - S_BANNER) & 4 : (b - S_STAND) & 2) ? -1 : 1;
        return 1;
    }
    if (shape_head(b) || (shape_piston(b) && piston_out(b))) {
        const int w = piston_way(b), to = shape_head(b) ? -1 : 1;
        if (w == DIR_UP)
            *y += to;
        else
            *x += to * SIDE_STEP[w][0], *z += to * SIDE_STEP[w][1];
        return 1;
    }
    return 0;
}

/* a whole block (or the whole side of one) a torch or a ladder can hang on */
static int holds(Block b)
{
    return (block_solid(b) && !block_shaped(b)) || (shape_slab(b) && slab_up(b)) || (shape_stairs(b) && stairs_down(b)) ||
           shape_observer(b) || shape_dispenser(b);
}

/* A big chest's other half beside (x, z). */
static int twin_beside(const World *w, Block b, int *x, int y, int *z)
{
    const int side = (b - S_TWIN) & 3;
    *x += SIDE_STEP[side][0], *z += SIDE_STEP[side][1];
    const Block o = world_get(w, *x, y, *z);
    return shape_twin(o) && ((o - S_TWIN) & 3) == side_across(side) && twin_looks(o) == twin_looks(b);
}

/* half a big chest, its other half at `side`, looking to `looks` */
static Block twin_of(int side, int looks) { return (Block)(S_TWIN + side + (looks & 1 ? 4 : 0)); }

/* Has the shaped block b at (x, y, z) all that it needs round it? */
static int stands(const World *w, Block b, int x, int y, int z)
{
    const Block under = world_get(w, x, y - 1, z);
    if (shape_home(b) && !shape_bed(b))
        return home_stands(w, b, x, y, z);
    if (b == S_TORCH)
        return block_solid(under) && !shape_bed(under);
    if (shape_torch(b) || shape_ladder(b)) {
        const int8_t *d = SIDE_STEP[shape_torch(b) ? b - S_TORCH - 1 : b - S_LADDER];
        return holds(world_get(w, x + d[0], y, z + d[1]));
    }
    if (shape_wheat(b) || shape_sapling(b) || shape_plant(b) || shape_wart(b))
        return growth_holds(b, under);
    if (b == B_REEDS)
        return under == B_REEDS || block_solid(under);
    if (b == S_WILD + WILD_TALL_TOP)
        return under == S_WILD + WILD_TALL;
    if (b == S_WILD + WILD_TALL && world_get(w, x, y + 1, z) != S_WILD + WILD_TALL_TOP)
        return 0;
    if (shape_wild(b))
        return growth_holds(S_PLANT + PLANT_TUFT, under);
    if (b == B_BERRY_BUSH || b == B_WHEAT || shape_snow(b))
        return block_solid(under);
    if (shape_wire(b) || shape_plate(b) || shape_repeater(b))
        return holds(under);
    if (shape_rail(b)) {
        const int up = rail_way(b).up;
        return holds(under) && (up < 0 || holds(world_get(w, x + SIDE_STEP[up][0], y, z + SIDE_STEP[up][1])));
    }
    if (b == S_CARPET || b == S_BROADLEAF)
        return b == S_CARPET ? under != B_AIR : holds(under);
    if (b == S_ROOTS || shape_vine(b) || (shape_drip(b) && b >= S_DRIP + DRIP_DOWN_TIP)) {
        const Block over = world_get(w, x, y + 1, z);
        return holds(over) || (shape_vine(b) && shape_vine(over)) || (shape_drip(b) && over == S_DRIP + DRIP_DOWN_BODY);
    }
    if (shape_drip(b))
        return holds(under) || under == S_DRIP + DRIP_BODY;
    if (shape_stuck(b) >= 0) {
        const int at = shape_stuck(b);
        return holds(!at ? under : at == 5 ? world_get(w, x, y + 1, z) : world_get(w, x + SIDE_STEP[at - 1][0], y, z + SIDE_STEP[at - 1][1]));
    }
    if (shape_lever(b) || shape_button(b) || shape_spark_torch(b)) {
        const int at = shape_button(b) ? 1 + ((b - S_BUTTON) & 3) : (shape_lever(b) ? b - S_LEVER : b - S_SPARK_TORCH) % 5;
        return at ? holds(world_get(w, x + SIDE_STEP[at - 1][0], y, z + SIDE_STEP[at - 1][1])) : holds(under);
    }
    if (shape_sign(b)) {
        const int behind = side_across((b - S_SIGN) & 3);
        return block_solid((b - S_SIGN) & 4 ? world_get(w, x + SIDE_STEP[behind][0], y, z + SIDE_STEP[behind][1]) : under);
    }
    if (shape_compare(b))
        return holds(under);
    if (shape_crop(b))
        return growth_holds(b, under);
    if (shape_sea(b)) {                     /* in water, on the bottom or on more of itself */
        const Block low = world_thing(w, x, y - 1, z);
        if (world_get(w, x, y, z) != B_WATER)
            return 0;
        if (b == S_SEA_TALL_TOP)
            return low == S_SEA_TALL;
        if (b == S_SEA_TALL && world_thing(w, x, y + 1, z) != S_SEA_TALL_TOP)
            return 0;
        return ((b == S_KELP || b == S_KELP_TOP) && (low == S_KELP || low == S_KELP_TOP)) || (!shape_sea(low) && holds(low));
    }
    if (shape_portal(b)) {              /* the frame round it, or more of it */
        const int along = b > S_PORTAL;
        const Block by[4] = {under, world_get(w, x, y + 1, z), world_get(w, x - !along, y, z - along), world_get(w, x + !along, y, z + along)};
        for (int k = 0; k < 4; k++)
            if (by[k] != B_OBSIDIAN && by[k] != b)
                return 0;
        return 1;
    }
    if (shape_door(b) && !((b - S_DOOR) & 4) && !block_solid(under))
        return 0;
    int ox = x, oy = y, oz = z;
    if (other_half(b, &ox, &oy, &oz)) {
        const Block o = world_get(w, ox, oy, oz);
        return shape_door(b) ? shape_door(o) : shape_bed(b) ? shape_bed(o) : shape_head(b) ? shape_piston(o) && piston_out(o) : shape_head(o);
    }
    return 1;
}

/* Something changed at (x, y, z): what hung on it or stood on it falls off. */
static void settle(Game *g, int x, int y, int z, int deep)
{
    static const int8_t NEXT[6][3] = {{0, 1, 0}, {-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {0, -1, 0}};
    spark_poke(&g->spark, x, y, z);
    falls_poke(&g->falls, &g->world, x, y, z);
    water_opened(&g->water, &g->world, x, y, z);
    if (!block_solid(world_get(&g->world, x, y, z)))
        leaves_poke(&g->leaves, &g->world, x, y, z);
    for (int k = 0; k < 6 && deep; k++) {
        const int nx = x + NEXT[k][0], ny = y + NEXT[k][1], nz = z + NEXT[k][2];
        const Block b = world_thing(&g->world, nx, ny, nz);
        if (b == S_KELP && k == 5)          /* cut off over it: it is the end now, and grows on */
            world_edit(&g->world, nx, ny, nz, S_KELP_TOP);
        if (shape_twin(b)) {            /* half a big chest is a chest */
            int tx = nx, tz = nz;
            if (!twin_beside(&g->world, b, &tx, ny, &tz))
                world_edit(&g->world, nx, ny, nz, B_CHEST);
            continue;
        }
        if (!block_shaped(b) || stands(&g->world, b, nx, ny, nz))
            continue;
        if (shape_sign(b))
            signs_drop(&g->signs, signs_find(&g->signs, g->world.realm, nx, ny, nz));
        if (shape_home(b))
            home_lost(g, b, nx, ny, nz, g->mode == MODE_SURVIVAL);
        int ox = nx, oy = ny, oz = nz;
        world_edit(&g->world, nx, ny, nz, shape_sea(b) ? B_WATER : B_AIR);
        if (other_half(b, &ox, &oy, &oz) && block_shaped(world_get(&g->world, ox, oy, oz)))
            world_edit(&g->world, ox, oy, oz, B_AIR), settle(g, ox, oy, oz, deep - 1);
        if (g->mode == MODE_SURVIVAL)
            spill(g, item_drop(b, nx, ny, nz), 1, nx, ny, nz);
        settle(g, nx, ny, nz, deep - 1);
    }
}

/* Block (x, y, z) taken away, and the other half of a door or a bed with it. */
static void take_out(Game *g, int block, int x, int y, int z)
{
    int ox = x, oy = y, oz = z;
    world_edit(&g->world, x, y, z, shape_sea((Block)block) ? B_WATER : B_AIR);
    if (other_half((Block)block, &ox, &oy, &oz) && block_shaped(world_get(&g->world, ox, oy, oz)))
        world_edit(&g->world, ox, oy, oz, B_AIR), settle(g, ox, oy, oz, 4);
    settle(g, x, y, z, 6);
}

/* The hand while break is held: swing after swing at a block, a chip flying off it each
 * time; one swing for a press at nothing. */
static void swing(Game *g, const Input *in)
{
    const Pick *t = &g->target;
    if (in->break_held && g->foe_at < 0 && !g->dragon.at && !g->blight.at && g->hand.act != HAND_SWING &&
        (t->hit || (!g->hit_held && g->animal_at < 0))) {
        hand_do(&g->hand, HAND_SWING);
        if (t->hit && g->mode == MODE_SURVIVAL)
            chips_block(&g->chips, world_thing(&g->world, t->x, t->y, t->z), t->x, t->y, t->z,
                        t->nx, t->ny, t->nz, 2);
    }
    g->hit_held = in->break_held;
}

void game_chest_things(const Game *g, int x, int y, int z, Slot s[CHEST_SLOTS])
{
    const int i = chests_find(&g->chests, g->world.realm, x, y, z);
    if (i >= 0)
        memcpy(s, g->chests.all[i].s, sizeof g->chests.all[i].s);
    else if (world_edited(&g->world, x, y, z))
        memset(s, 0, CHEST_SLOTS * sizeof *s);      /* one you put there */
    else
        chest_loot(g->world.seed, worldgen_loot(g->world.seed, g->world.realm, x, y, z), x, y, z, s);
}

/* The chest at (x, y, z), kept from now on with what lies in it: its number, -1: no memory. */
static int keep_chest(Game *g, int x, int y, int z, int *is_new)
{
    int i = chests_find(&g->chests, g->world.realm, x, y, z);
    *is_new = i < 0;
    if (i < 0) {
        Slot s[CHEST_SLOTS];
        game_chest_things(g, x, y, z, s);
        i = chests_add(&g->chests, g->world.realm, x, y, z);
        if (i >= 0)
            memcpy(g->chests.all[i].s, s, sizeof s);
    }
    return i;
}

int game_keep_chest(Game *g, int x, int y, int z)
{
    int is_new;
    return keep_chest(g, x, y, z, &is_new);
}

/* What lay there is kept no more. (Another chest takes its number: the open one stays the open one.) */
static void drop_chest(Game *g, int x, int y, int z)
{
    const int i = chests_find(&g->chests, g->world.realm, x, y, z), last = g->chests.n - 1;
    if (i < 0)
        return;
    if (g->chest == i || g->chest2 == i)
        bag_close(g);
    const int now = chests_find(&g->chests, g->world.realm, x, y, z);      /* (closing may have dropped it) */
    if (now < 0)
        return;
    chests_drop(&g->chests, now);
    g->chest = g->chest == last ? now : g->chest, g->chest2 = g->chest2 == last ? now : g->chest2;
}

/* Enter at a chest opens it; and so a hopper, a dispenser or a dropper. */
/* In the Ember: gold dug or a chest opened. The tuskers who see it mind, unless you wear gold as they do. */
static void theirs(Game *g)
{
    if (g->world.realm != REALM_EMBER || g->mode != MODE_SURVIVAL || (g->worn[0].count && g->worn[0].item == I_GOLD_HELM))
        return;
    const Prey you = prey_now(g);
    foes_anger(&g->foes, &g->world, &you);
}

static void open_chest(Game *g, Block b)
{
    const Pick *t = &g->target;
    int x = t->x, z = t->z, new1 = 0, new2 = 0, i, k = -1;
    const int big = shape_twin(b) && twin_beside(&g->world, b, &x, t->y, &z);
    if (big && x + z > t->x + t->z)                     /* the half to the west or north has the upper rows */
        x = t->x, z = t->z;
    i = keep_chest(g, big ? x : t->x, t->y, big ? z : t->z, &new1);
    if (big && i >= 0)
        k = keep_chest(g, 2 * t->x + SIDE_STEP[(b - S_TWIN) & 3][0] - x, t->y, 2 * t->z + SIDE_STEP[(b - S_TWIN) & 3][1] - z, &new2);
    if (i < 0 || (big && k < 0)) {
        game_note(g, "Not enough memory");
        return;
    }
    g->box = big ? BOX_BIG : shape_hopper(b) ? BOX_HOPPER : shape_dispenser(b) ? (shape_dropper(b) ? BOX_DROPPER : BOX_DISPENSER) : BOX_CHEST;
    g->chest = i, g->chest2 = k, g->chest_moved = 0, g->chest_new = new1 | new2 << 1;
    g->bag_open = 1, g->bag_cur = BAG_AT_CHEST, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
    if (b == B_CHEST)
        hunt_opened(g, t->x, t->y, t->z), theirs(g);
    hand_do(&g->hand, HAND_PUT);
}

/* Enter at a sign, or a new one put up: you write on it. */
static void open_sign(Game *g, int x, int y, int z)
{
    int i = signs_find(&g->signs, g->world.realm, x, y, z);
    if (i < 0)
        i = signs_add(&g->signs, g->world.realm, x, y, z);
    if (i < 0) {
        game_note(g, "Not enough memory");
        return;
    }
    g->sign = i, g->sign_line = 0;
    g->bag_open = 1, g->bag_cur = 0, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
}

/* What is in the chest or furnace at (x, y, z), about to be taken away, falls out (creative:
 * is gone). */
static void empty_out(Game *g, int block, int x, int y, int z)
{
    const Block b = (Block)block;
    if (b == B_CHEST)
        hunt_opened(g, x, y, z);
    if (is_chest(b) || shape_hopper(b) || shape_dispenser(b)) {
        Slot s[CHEST_SLOTS];
        game_chest_things(g, x, y, z, s);
        for (int i = 0; i < CHEST_SLOTS && g->mode == MODE_SURVIVAL; i++)
            spill_slot(g, &s[i], x, y, z);
        drop_chest(g, x, y, z);
    } else if (shape_sign(b)) {
        signs_drop(&g->signs, signs_find(&g->signs, g->world.realm, x, y, z));
    } else if (shape_home(b) && !shape_smoker(b)) {
        home_lost(g, b, x, y, z, g->mode == MODE_SURVIVAL);
    } else if (b == B_FURNACE || b == B_FURNACE_LIT || shape_smoker(b)) {
        const int i = furnaces_find(&g->furnaces, g->world.realm, x, y, z);
        for (int k = 0; k < OVEN_SLOTS && i >= 0 && g->mode == MODE_SURVIVAL; k++)
            spill_slot(g, &g->furnaces.all[i].s[k], x, y, z);
        furnaces_drop(&g->furnaces, i);
    } else if (shape_brewer(b)) {
        const int i = brewers_find(&g->brewers, g->world.realm, x, y, z);
        for (int k = 0; k < BREW_SLOTS && i >= 0 && g->mode == MODE_SURVIVAL; k++)
            spill_slot(g, &g->brewers.all[i].s[k], x, y, z);
        brewers_drop(&g->brewers, i);
    }
}

/* Experience picked up mends what has MENDING, in your hand or worn: two of its life a point. */
static void mend(Game *g, int points)
{
    while (points > 0) {
        Slot *can[1 + WORN_SLOTS];
        int n = 0;
        for (int i = 0; i <= WORN_SLOTS; i++) {
            Slot *const s = i ? &g->worn[i - 1] : &g->inv[g->slot];
            if (s->count && s->wear && !item_potion(s->item) && enchant_level(s->enchant, E_MEND))
                can[n++] = s;
        }
        if (!n)
            return;
        Slot *const s = can[rnd(g) % (uint32_t)n];
        const int by = s->wear < 2 * points ? s->wear : 2 * points;
        s->wear = (uint16_t)(s->wear - by), points -= (by + 1) / 2, g->xp -= (by + 1) / 2;
    }
}

/* It wears, one of three ways it looks at a time; then it is gone, and the screen closes. */
void game_anvil_worn(Game *g)
{
    g->anvil = 2;                       /* (sparks once you see it again: game_anvil_sparks) */
    const int x = g->anvil_x, y = g->anvil_y, z = g->anvil_z;
    const Block b = world_get(&g->world, x, y, z);
    if (!shape_anvil(b))
        return;
    if ((b - S_ANVIL) % 3 < 2) {
        world_edit(&g->world, x, y, z, (Block)(b + 1));
        return;
    }
    world_edit(&g->world, x, y, z, B_AIR);
    broken(g, b, x, y, z);
    bag_close(g);
    game_note(g, "The anvil broke");
}

void game_anvil_sparks(Game *g)
{
    motes_add(&g->motes, M_SPARK, FIX(g->anvil_x) + FIX_ONE / 2, FIX(g->anvil_y + 1) + FIX_ONE / 16, FIX(g->anvil_z) + FIX_ONE / 2, FIX_ONE / 8, 620, 0, 18);
}

/* What the block at the target leaves, on the ground: with PLENTY ore leaves more. */
static void leave(Game *g, int block, int x, int y, int z)
{
    const uint32_t rune = g->inv[g->slot].count ? g->inv[g->slot].enchant : 0;
    int n = 1, xp = 0;
    if (!block_gives(block, game_held(g)))
        return;
    if (block == S_PLANT + PLANT_TUFT || block == S_PLANT + PLANT_DEAD || (block_plant((Block)block) && item_drop(block, x, y, z) != ITEM_OF(block)))
        if (game_held(g) == I_SHEARS) {     /* cut whole */
            spill(g, block_shaped((Block)block) ? I_PLANT + block - S_PLANT : ITEM_OF(block), 1, x, y, z);
            return;
        }
    if (block >= S_SEAGRASS && block <= S_SEA_TALL_TOP) {
        if (game_held(g) == I_SHEARS)
            spill(g, I_SEAGRASS, block == S_SEAGRASS ? 1 : 2, x, y, z);
        return;
    }
    if (game_held(g) == I_SHEARS && (block == S_WEB || block == S_ROOTS || shape_lichen((Block)block))) {
        spill(g, block == S_WEB ? I_WEB : block == S_ROOTS ? I_ROOTS : I_LICHEN, 1, x, y, z);
        return;
    }
    if (enchant_level(rune, E_SILK) && item_whole(block)) {
        spill(g, item_whole(block), 1, x, y, z);
        return;
    }
    const int ore = block == B_COAL_ORE || block == B_IRON_ORE || block == B_COPPER_ORE || block == B_AMBER_ORE ||
                    block == B_CRYSTAL_ORE || block == B_UMBRITE_ORE || block == B_GOLD_ORE || block == B_QUARTZ_ORE || block == B_SPARK_ORE ||
                    IN_RANGE(block, B_SLATE_COAL, B_SLATE_AMBER - B_SLATE_COAL + 1) || shape_cluster((Block)block);
    switch (block) {
    case B_CAGE: xp = 15 + (int)(rnd(g) % 29); break;
    case B_COAL_ORE: case B_SLATE_COAL: xp = (int)(rnd(g) % 3); break;
    case B_AMBER_ORE: case B_SLATE_AMBER: case B_CRYSTAL_ORE: case B_QUARTZ_ORE: xp = 2 + (int)(rnd(g) % 4); break;
    case B_MURK: case B_MURK_HORN: xp = 1; break;
    case B_SPARK_ORE: case B_SLATE_SPARK: xp = 1 + (int)(rnd(g) % 5); break;
    case B_UMBRITE_ORE: xp = 3 + (int)(rnd(g) % 5); break;
    case B_WHEAT: spill(g, I_SEEDS, 1 + (int)(rnd(g) % 3), x, y, z); break;
    case B_BERRY_BUSH: spill(g, I_BERRIES, 2 + (int)(rnd(g) % 2), x, y, z); break;
    default: break;
    }
    if (ore) {
        const int more = (int)(rnd(g) % (uint32_t)(enchant_level(rune, E_PLENTY) + 2));
        n = enchant_level(rune, E_PLENTY) && more > 1 ? more : 1;
    }
    int least;
    const int most = item_drop_most(block, &least);
    n = most > 1 ? least + (int)(rnd(g) % (uint32_t)(most - least + 1)) + n - 1 : n;
    if (xp) {
        drops_xp(&g->drops, xp, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 4, FIX(z) + FIX_ONE / 2);
    }
    spill(g, item_drop(block, x, y, z), n, x, y, z);
}

static void break_survival(Game *g, const Input *in, int dt)
{
    const Pick *t = &g->target;
    if (!in->break_held || !t->hit || t->y < world_lowest(&g->world)) {
        g->break_at = -1, g->break_done = 0;
        return;
    }
    const int block = world_thing(&g->world, t->x, t->y, t->z);
    const int32_t at = (int32_t)WIDX(t->x, t->y, t->z);
    if (at != g->break_at) {
        g->break_at = at;
        g->break_done = 0;
        g->break_need = break_ms_rune(block, game_held(g), g->inv[g->slot].count ? enchant_level(g->inv[g->slot].enchant, E_SWIFT) : 0);
        if (fx_on(&g->fx, FX_HASTE) && g->break_need > 50)          /* quick hands: a fifth quicker a level */
            g->break_need = g->break_need * 5 / (5 + fx_on(&g->fx, FX_HASTE));
        if (g->temple.sapped && g->break_need > 0 && g->mode == MODE_SURVIVAL)
            g->break_need *= TEMPLE_SAPS;
        if (!block_gives(block, game_held(g))) {
            static const char *const need[5] = {"", "Gives nothing without a pick", "Gives nothing without a stone pick",
                                                "Gives nothing without an iron pick", "Gives nothing without an umbrite pick"};
            game_note(g, need[block_needs(block)]);
        }
    }
    if (g->break_need < 0)
        return;
    g->break_done += dt;
    if (g->break_done < g->break_need)
        return;
    const int x = t->x, y = t->y, z = t->z;
    int leaves = block;                 /* a piston's head: the piston */
    if (shape_head((Block)block)) {
        int px = x, py = y, pz = z;
        other_half((Block)block, &px, &py, &pz);
        leaves = world_get(&g->world, px, py, pz);
    }
    empty_out(g, block, x, y, z);
    take_out(g, block, x, y, z);
    if (block == B_GOLD_ORE || block == B_GOLD_BLOCK || block == B_CHEST)
        theirs(g);
    broken(g, block, x, y, z);
    water_opened(&g->water, &g->world, x, y, z);
    leave(g, leaves, x, y, z);
    g->changes++;
    g->tired += 1;
    if (g->break_need > 60)
        wear_held(g, 1);
    g->break_at = -1, g->break_done = 0;
    find_target(g);
}

/* A keg is lit: ms until it bursts. It is no block any more: it hops, falls and can be thrown. */
static void light_keg(Game *g, int x, int y, int z, int ms)
{
    if (world_get(&g->world, x, y, z) != B_KEG || !falls_keg(&g->falls, FIX(x) + FIX_ONE / 2, FIX(y), FIX(z) + FIX_ONE / 2, ms))
        return;
    world_edit(&g->world, x, y, z, B_AIR);
    settle(g, x, y, z, 6);
    g->changes++;
}

/* A burst: what stands within three or four blocks (most: in tenths of a block, squared) and isn't
 * too hard is gone, a third of it left lying (the shape wavers). Water swallows it. */
static void blast(Game *g, int bx, int by, int bz, int most)
{
    if (block_wet(world_get(&g->world, bx, by, bz)))
        return;
    for (int dy = -4; dy <= 4; dy++)
        for (int dx = -4; dx <= 4; dx++)
            for (int dz = -4; dz <= 4; dz++) {
                const int x = bx + dx, y = by + dy, z = bz + dz;
                if (y < world_lowest(&g->world) || y >= WORLD_H || !world_loaded(&g->world, x, z))
                    continue;
                const Block b = world_get(&g->world, x, y, z);
                const int hard = shape_only(b) ? 10 : BLOCK_HARDNESS[b];
                /* in tenths of a block: so far, and so much more for a hard one */
                if (!b || !hard || block_liquid(b) ||
                    (dx * dx + dy * dy + dz * dz) * 10 + hard * 2 + (int)(rnd(g) >> 8 & 31) > most)
                    continue;
                if (b == B_KEG && (dx || dy || dz)) {
                    light_keg(g, x, y, z, 200 + (int)(rnd(g) % 600));
                    continue;
                }
                empty_out(g, b, x, y, z);
                take_out(g, b, x, y, z);
                water_opened(&g->water, &g->world, x, y, z);
                if (rnd(g) % 3 == 0 && !block_shaped(b))
                    spill(g, item_drop(b, x, y, z), 1, x, y, z);
            }
    g->changes++;
    find_target(g);
}

int blast_push(fix ox, fix oy, fix oz, fix *vx, fix *vy, fix *vz)
{
    if (ox > FIX(8) || ox < -FIX(8) || oy > FIX(8) || oy < -FIX(8) || oz > FIX(8) || oz < -FIX(8))
        return 0;
    const fix far = fsqrt(fmul(ox, ox) + fmul(oy, oy) + fmul(oz, oz)), near = FIX_ONE - far / 8;
    if (near <= 0)
        return 0;
    const fix by = far > FIX_ONE / 8 ? fdiv(14 * near, far) : 0;
    *vx = fmul(ox, by), *vz = fmul(oz, by), *vy = fmul(oy, by) / 2 + 10 * near;
    return 1;
}

int blast_throw(const World *w, fix x, fix y, fix z, fix ax, fix ay, fix az, fix *vx, fix *vy, fix *vz)
{
    const fix ox = ax - x, oy = ay - y, oz = az - z;
    if (!blast_push(ox, oy, oz, vx, vy, vz))
        return 0;
    const fix far = fsqrt(fmul(ox, ox) + fmul(oy, oy) + fmul(oz, oz));
    if (far > FIX_ONE && world_pick(w, x, y, z, fdiv(ox, far), fdiv(oy, far), fdiv(oz, far), far - FIX_ONE / 4).hit)
        *vx /= 4, *vy /= 4, *vz /= 4;
    return 1;
}

static int use_block(Game *g, int press);
int game_work(Game *g, int x, int y, int z)
{
    const Block b = world_get(&g->world, x, y, z);
    if (!shape_lever(b) && !shape_button(b) && !shape_door(b) && !shape_trap(b) && !shape_fgate(b))
        return 0;
    const Pick was = g->target;
    g->target = (Pick){.hit = 1, .x = x, .y = y, .z = z};
    use_block(g, 1);
    g->target = was;
    return 1;
}

void game_tear(Game *g, int x, int y, int z)
{
    const Block b = world_thing(&g->world, x, y, z);
    if (b == B_KEG) {
        light_keg(g, x, y, z, 200 + (int)(rnd(g) % 600));
        return;
    }
    empty_out(g, b, x, y, z);
    take_out(g, b, x, y, z);
    water_opened(&g->water, &g->world, x, y, z);
}

/* A keg bursts: what is near is thrown and hurt. */
void game_burst(Game *g, fix mx, fix my, fix mz)
{
    const int x = FLOOR(mx), y = FLOOR(my), z = FLOOR(mz);
    blast(g, x, y, z, 160);
    settle(g, x, y, z, 6);
    falls_thrown(&g->falls, mx, my, mz);
    drops_blast(&g->drops, &g->world, mx, my, mz), boats_blast(g, mx, my, mz), carts_blast(g, mx, my, mz), dragon_blast(g, mx, my, mz);
    chips_puff(&g->chips, mx, my, mz, FIX(2), 250, 220, 160, 12);
    motes_add(&g->motes, M_CLOUD, mx, my, mz, FIX(2), 300, 0, 22), motes_add(&g->motes, M_SMOKE, mx, my, mz, FIX(2), 200, 0, 10);
    for (int k = -1; k < FOES_MAX + ANIMALS_MAX; k++) {
        const Foe *f = k >= 0 && k < FOES_MAX ? &g->foes.f[k] : 0;
        const Animal *a = k >= FOES_MAX ? &g->animals.a[k - FOES_MAX] : 0;
        if ((f && (!f->alive || f->dying_ms)) || (a && (!a->alive || a->realm != g->world.realm)))
            continue;
        const fix ox = (f ? f->x : a ? a->x : g->player.x) - mx, oy = (f ? f->y : a ? a->y : g->player.y) + FIX_ONE - my;
        const fix oz = (f ? f->z : a ? a->z : g->player.z) - mz;
        if (ox > FIX(8) || ox < -FIX(8) || oy > FIX(8) || oy < -FIX(8) || oz > FIX(8) || oz < -FIX(8))
            continue;
        const fix far = fsqrt(fmul(ox, ox) + fmul(oy, oy) + fmul(oz, oz)), near = FIX_ONE - far / 8;
        const int points = near > 0 ? 1 + FLOOR(fmul(fmul(near, near) + near, FIX(28))) : 0;
        if (points <= 0)
            continue;
        if (f)
            foe_struck(g, k, points, 0, 0, mx, mz);
        else if (a)
            animal_struck(g, k - FOES_MAX, points, 0, mx, mz);
        else if (g->mode == MODE_SURVIVAL)
            hurt(g, points, HURT_BLAST, FROM_NOWHERE);
        fix vx, vy, vz;
        if (!blast_throw(&g->world, mx, my, mz, mx + ox, my + oy, mz + oz, &vx, &vy, &vz))
            continue;
        if (f)
            foes_throw(&g->foes, k, vx, vy, vz);
        else if (a)
            animals_throw(&g->animals, k - FOES_MAX, vx, vy, vz);
        else if (g->boats.riding < 0 && g->carts.riding < 0 && g->horse.riding < 0 && !g->player.flying)
            player_push(&g->player, vx, vy, vz);
    }
}

/* Something so wide (half of it) at (x, y, z) is in the cell. */
static int in_cell(fix x, fix y, fix z, fix half, fix high, int cx, int cy, int cz)
{
    return x + half > FIX(cx) && x - half < FIX(cx + 1) && z + half > FIX(cz) && z - half < FIX(cz + 1) && y + high > FIX(cy) && y < FIX(cy + 1);
}

int game_make_room(Game *g, int x, int y, int z)
{
    enum { POINTS = 2 };
    const World *const w = &g->world;
    Player *const p = &g->player;
    if (player_overlaps(p, x, y, z)) {
        if (g->mode == MODE_SURVIVAL && !g->safe_ms && !p->flying)
            g->safe_ms = SAFE_MS, hurt(g, POINTS, HURT_BLOCK, FROM_NOWHERE);
        if (g->boats.riding >= 0 || g->carts.riding >= 0 || g->horse.riding >= 0 || body_touches(w, p->x, FIX(y + 1), p->z, P_HALF, P_HEIGHT, 0))
            return 0;
        p->dip -= FIX(y + 1) - p->y;            /* (the eyes come up after it) */
        p->y = p->fall_top = FIX(y + 1), p->vy = 0;
    }
    for (int i = 0; i < FOES_MAX; i++) {
        Foe *const f = &g->foes.f[i];
        if (!f->alive || f->dying_ms || !in_cell(f->x, f->y, f->z, FIX_ONE / 4, FIX_ONE, x, y, z))
            continue;
        if (!block_solid(world_get(w, x, y + 1, z)))
            f->y = FIX(y + 1);
        foe_struck(g, i, POINTS, 0, 0, f->x, f->z);
    }
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *const a = &g->animals.a[i];
        if (!a->alive || a->realm != w->realm || !in_cell(a->x, a->y, a->z, FIX_ONE / 4, FIX_ONE, x, y, z))
            continue;
        if (!block_solid(world_get(w, x, y + 1, z)))
            a->y = FIX(y + 1);
        animal_struck(g, i, POINTS, 0, a->x, a->z);
    }
    return 1;
}

void game_settle(Game *g, int x, int y, int z)
{
    settle(g, x, y, z, 6);
}

/* Running water took b away: it lies there (lava burns it), and what hung on it falls. */
/* (A machine's harvest: the things lie there in creative too.) */
static void broken_off(Game *g, Block b, int x, int y, int z)
{
    int least;
    const int most = item_drop_most(b, &least);
    if (b == B_WHEAT)
        spill(g, I_SEEDS, 1 + (int)(rnd(g) % 3), x, y, z);
    if (b == B_BERRY_BUSH)
        spill(g, I_BERRIES, 2 + (int)(rnd(g) % 2), x, y, z);
    spill(g, item_drop(b, x, y, z), most > 1 ? least + (int)(rnd(g) % (uint32_t)(most - least + 1)) : 1, x, y, z);
}

static void washed(void *of, Block b, int x, int y, int z, int burnt)
{
    Game *const g = of;
    if (g->mode == MODE_SURVIVAL && !burnt)
        broken_off(g, b, x, y, z);
    settle(g, x, y, z, 6);
}

/* Running water takes the creatures in it along. */
static void drift(const World *w, fix *x, fix y, fix *z, int dt)
{
    fix vx, vz;
    if (!world_loaded(w, FLOOR(*x), FLOOR(*z)) || !water_drift(w, *x, y + FIX_ONE / 16, *z, &vx, &vz))
        return;
    const fix nx = *x + (fix)((int64_t)vx * dt / 1000), nz = *z + (fix)((int64_t)vz * dt / 1000);
    if (!block_solid(world_get(w, FLOOR(nx + (vx > 0 ? FIX_ONE / 3 : -FIX_ONE / 3)), FLOOR(y), FLOOR(*z))))
        *x = nx;
    if (!block_solid(world_get(w, FLOOR(*x), FLOOR(y), FLOOR(nz + (vz > 0 ? FIX_ONE / 3 : -FIX_ONE / 3)))))
        *z = nz;
}

static void drifts(Game *g, int dt)
{
    for (int i = 0; i < ANIMALS_MAX; i++) {
        Animal *const a = &g->animals.a[i];
        if (a->alive && a->realm == g->world.realm)
            drift(&g->world, &a->x, a->y, &a->z, dt);
    }
    for (int i = 0; i < FOES_MAX; i++)
        if (g->foes.f[i].alive)
            drift(&g->world, &g->foes.f[i].x, g->foes.f[i].y, &g->foes.f[i].z, dt);
}

/* The wiring, and what comes of it. */
static void sparks(Game *g, int dt)
{
    SparkCell feet[1 + ANIMALS_MAX + FOES_MAX];
    int n = 0;
    World *const w = &g->world;
    feet[n++] = (SparkCell){FLOOR(g->player.x), FLOOR(g->player.y), FLOOR(g->player.z)};
    for (int i = 0; i < ANIMALS_MAX; i++)
        if (g->animals.a[i].alive && g->animals.a[i].realm == w->realm)
            feet[n++] = (SparkCell){FLOOR(g->animals.a[i].x), FLOOR(g->animals.a[i].y), FLOOR(g->animals.a[i].z)};
    for (int i = 0; i < FOES_MAX; i++)
        if (g->foes.f[i].alive)
            feet[n++] = (SparkCell){FLOOR(g->foes.f[i].x), FLOOR(g->foes.f[i].y), FLOOR(g->foes.f[i].z)};
    g->spark.full = machines_full, g->spark.of = g;
    g->stir += (unsigned)spark_update(&g->spark, w, feet, n, FLOOR(g->player.x), FLOOR(g->player.z), dt);
    const SparkOut out = g->spark.out;
    for (int i = 0; i < out.n_lit; i++)
        light_keg(g, out.lit[i].x, out.lit[i].y, out.lit[i].z, KEG_MS);
    for (int i = 0; i < out.n_broke; i++)
        broken_off(g, out.broke[i].block, out.broke[i].at.x, out.broke[i].at.y, out.broke[i].at.z);
    for (int i = 0; i < out.n_push; i++)                /* you, if you stood there: along with them */
        for (int k = 0; k < out.push[i].n; k++) {
            static const int8_t WAY[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, -1, 0}};
            const int8_t *const d = WAY[out.push[i].way];
            const int x = out.push[i].from.x + k * d[0], y = out.push[i].from.y + k * d[1], z = out.push[i].from.z + k * d[2];
            Player *const p = &g->player;
            if (!player_overlaps(p, x, y, z))
                continue;
            const fix nx = d[0] ? FIX(x) + (d[0] > 0 ? FIX_ONE + FIX_FRAC(31, 100) : -FIX_FRAC(31, 100)) : p->x;
            const fix nz = d[2] ? FIX(z) + (d[2] > 0 ? FIX_ONE + FIX_FRAC(31, 100) : -FIX_FRAC(31, 100)) : p->z;
            const fix ny = d[1] ? FIX(y + 1) : p->y;
            if (!block_solid(world_get(w, FLOOR(nx), FLOOR(ny), FLOOR(nz))) && !block_solid(world_get(w, FLOOR(nx), FLOOR(ny + FIX_ONE), FLOOR(nz))))
                p->x = nx, p->y = ny, p->z = nz;
        }
    for (int i = 0; i < out.n_moved; i++) {
        settle(g, out.moved[i].x, out.moved[i].y, out.moved[i].z, 4);
    }
}

/* Enter at a furnace opens it. */
static void open_furnace(Game *g)
{
    const Pick *t = &g->target;
    int i = furnaces_find(&g->furnaces, g->world.realm, t->x, t->y, t->z);
    if (i < 0)
        i = furnaces_add(&g->furnaces, g->world.realm, t->x, t->y, t->z);
    if (i < 0) {
        game_note(g, "Not enough memory");
        return;
    }
    g->oven = i;
    g->bag_open = 1, g->bag_cur = BAG_AT_SLOTS, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
    hand_do(&g->hand, HAND_PUT);
}

/* And at a brewing stand. */
static void open_stand(Game *g)
{
    const Pick *t = &g->target;
    int i = brewers_find(&g->brewers, g->world.realm, t->x, t->y, t->z);
    if (i < 0)
        i = brewers_add(&g->brewers, g->world.realm, t->x, t->y, t->z);
    if (i < 0) {
        game_note(g, "Not enough memory");
        return;
    }
    g->stand = i;
    g->bag_open = 1, g->bag_cur = BAG_AT_SLOTS, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
    hand_do(&g->hand, HAND_PUT);
}

/* The side you look towards. */
static int facing(const Game *g)
{
    const fix x = fsin(g->player.yaw), z = fcos(g->player.yaw), ax = x < 0 ? -x : x, az = z < 0 ? -z : z;
    return ax > az ? (x < 0 ? SIDE_W : SIDE_E) : z < 0 ? SIDE_N : SIDE_S;
}

/* Enter at a bed: you wake there from now on, and at night you sleep till morning. */
static void lie_down(Game *g)
{
    const Pick *t = &g->target;
    if (g->world.realm == REALM_EMBER) {
        game_note(g, "Too hot to sleep here");
        return;
    }
    if (g->world.realm == REALM_END) {
        game_note(g, "There is no night here to sleep through");
        return;
    }
    g->has_bed = 1, g->bed_realm = g->world.realm, g->bed_x = t->x, g->bed_y = t->y, g->bed_z = t->z;
    g->changes++;
    if (!g->animals.night) {
        game_note(g, "You will wake here. You can sleep at night");
        return;
    }
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *f = &g->foes.f[i];
        const fix dx = f->x - g->player.x, dy = f->y - g->player.y, dz = f->z - g->player.z;
        if (f->alive && !f->dying_ms && dx > -FIX(10) && dx < FIX(10) && dz > -FIX(10) && dz < FIX(10) &&
            dy > -FIX(5) && dy < FIX(5)) {
            game_note(g, "Not with monsters near");
            return;
        }
    }
    g->sleep_ms = SLEEP_MS;
}

/* Enter at something that does something: 1 if it was that. */
/* bookshelves two blocks off, level with it or one up, with nothing between */
static int shelves_near(const Game *g, int x, int y, int z)
{
    int n = 0;
    for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++)
            for (int dy = 0; dy < 2; dy++)
                if ((dx * dx == 4 || dz * dz == 4) && world_get(&g->world, x + dx, y + dy, z + dz) == B_BOOKSHELF &&
                    world_get(&g->world, x + dx / 2, y + dy, z + dz / 2) == B_AIR)
                    n++;
    return n;
}

static int use_block(Game *g, int press)
{
    const Pick *t = &g->target;
    const Block b = world_thing(&g->world, t->x, t->y, t->z);
    if (shape_box(b) && home_use(g, b, press))
        return 1;
    if (is_chest(b) || shape_hopper(b) || shape_dispenser(b) || b == B_FURNACE || b == B_FURNACE_LIT || b == B_RUNE_TABLE || b == B_WORKBENCH || shape_brewer(b) || shape_anvil(b) ||
        shape_box(b) || shape_smoker(b) || b == S_CUTTER || b == S_SMITHING || b == S_MAPPING) {
        if (press && (is_chest(b) || shape_hopper(b) || shape_dispenser(b) || shape_box(b)))
            open_chest(g, b);
        else if (press && shape_brewer(b))
            open_stand(g);
        else if (press && shape_anvil(b))
            g->anvil = 1, g->anvil_x = t->x, g->anvil_y = t->y, g->anvil_z = t->z,
            g->bag_open = 1, g->bag_cur = BAG_AT_GRID, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
        else if (press && b == B_RUNE_TABLE)
            g->runes = 1, g->shelves = shelves_near(g, t->x, t->y, t->z),
            g->bag_open = 1, g->bag_cur = 0, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
        else if (press && (b == B_WORKBENCH || b == S_CUTTER || b == S_SMITHING || b == S_MAPPING))
            g->bench = b != S_CUTTER, g->trade = b == S_CUTTER ? TRADE_CUTTER : 0, g->trade_says = 0, g->trade_top = 0, g->bag_open = 1, g->bag_cur = 0, g->book_row = 0, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
        else if (press)
            open_furnace(g);
        return 1;
    }
    if (shape_home(b) && !shape_bed(b))
        return home_use(g, b, press);
    if (b == B_BELL) {
        if (press) {
            raid_bell(g);
            chips_puff(&g->chips, FIX(t->x) + FIX_ONE / 2, FIX(t->y) + FIX_ONE / 3, FIX(t->z) + FIX_ONE / 2, FIX_ONE / 2, 240, 204, 96, 4);
            hand_do(&g->hand, HAND_PUT);
        }
        return 1;
    }
    if (shape_lever(b) || shape_button(b)) {
        if (press) {
            if (shape_lever(b) || !((b - S_BUTTON) & 4))
                world_edit(&g->world, t->x, t->y, t->z, (Block)(shape_button(b) ? b + 4 : b - S_LEVER >= 5 ? b - 5 : b + 5));
            spark_poke(&g->spark, t->x, t->y, t->z);
            g->changes++;
            hand_do(&g->hand, HAND_PUT);
        }
        return 1;
    }
    if (shape_compare(b)) {                 /* it compares, or takes away */
        if (press) {
            world_edit(&g->world, t->x, t->y, t->z, (Block)(S_COMPARE + ((b - S_COMPARE) ^ 4)));
            spark_poke(&g->spark, t->x, t->y, t->z);
            g->changes++;
            hand_do(&g->hand, HAND_PUT);
            game_note(g, (b - S_COMPARE) & 4 ? "It lets the back through if no side is stronger" : "It takes the sides away from the back");
        }
        return 1;
    }
    if (shape_door(b)) {
        int x = t->x, y = t->y, z = t->z;
        if (press) {
            world_edit(&g->world, x, y, z, door_swung(b));
            other_half(b, &x, &y, &z);
            const Block o = world_get(&g->world, x, y, z);
            if (shape_door(o))
                world_edit(&g->world, x, y, z, door_swung(o));
            g->changes++;
            hand_do(&g->hand, HAND_PUT);
            find_target(g);
        }
        return 1;
    }
    if (shape_trap(b) || shape_fgate(b)) {
        if (press) {
            Block be = (Block)(shape_trap(b) ? S_TRAP + ((b - S_TRAP) ^ 4) : S_FGATE + ((b - S_FGATE) ^ 4));
            if (shape_fgate(b) && !((b - S_FGATE) & 4) && ((b - S_FGATE) & 3) == side_across(facing(g)))
                be = (Block)(S_FGATE + 4 + facing(g));          /* away from you */
            world_edit(&g->world, t->x, t->y, t->z, be);
            g->changes++;
            hand_do(&g->hand, HAND_PUT);
            find_target(g);
        }
        return 1;
    }
    if (shape_sign(b)) {
        if (press)
            open_sign(g, t->x, t->y, t->z);
        return 1;
    }
    if (shape_bed(b)) {
        if (press)
            lie_down(g);
        return 1;
    }
    if (b == S_VINE + 1 && press) {
        world_edit(&g->world, t->x, t->y, t->z, S_VINE);
        spill(g, I_GLOW_BERRIES, 1, t->x, t->y, t->z);
        g->changes++;
        hand_do(&g->hand, HAND_PUT);
        return 1;
    }
    return 0;
}

/* grass and dry twigs give way to what is put there */
int block_soft(Block b)
{
    return b == S_PLANT + PLANT_TUFT || b == S_PLANT + PLANT_DEAD || shape_snow(b) || b == S_WILD + WILD_FERN ||
           b == S_WILD + WILD_TALL || b == S_WILD + WILD_TALL_TOP || b == S_ROOTS || shape_lichen(b) ||
           (b >= S_SEAGRASS && b <= S_SEA_TALL_TOP);
}

/* Could block b go there: the cell free, nobody in it? */
static int fits(const Game *g, Block b, int x, int y, int z)
{
    if ((unsigned)y >= WORLD_H || !world_loaded(&g->world, x, z) ||
        (block_firm(world_get(&g->world, x, y, z)) && !block_soft(world_get(&g->world, x, y, z))))
        return 0;
    if (block_shaped(b))
        return !player_in_shape(&g->player, &g->world, x, y, z, b) && !(shape_solid(b) && foes_in(&g->foes, x, y, z));
    return !player_overlaps(&g->player, x, y, z) && !foes_in(&g->foes, x, y, z);
}

/* One of what you hold is put down there. */
static void put_down(Game *g, Block b, int x, int y, int z)
{
    if (b == B_CHEST || shape_hopper(b) || shape_dispenser(b) || shape_box(b))      /* a new one is empty, whatever stood there once */
        drop_chest(g, x, y, z);
    if (shape_sign(b))
        signs_drop(&g->signs, signs_find(&g->signs, g->world.realm, x, y, z));
    for (int k = 0, side = facing(g); k < 2 && b == B_CHEST && !g->player.sneaking; k++) {      /* two side by side are one big chest */
        const int to = (side < SIDE_N ? SIDE_N : SIDE_W) + k, nx = x + SIDE_STEP[to][0], nz = z + SIDE_STEP[to][1];
        int is_new;
        if (world_get(&g->world, nx, y, nz) != B_CHEST || keep_chest(g, nx, y, nz, &is_new) < 0)
            continue;
        world_edit(&g->world, nx, y, nz, twin_of(side_across(to), side_across(side)));
        b = twin_of(to, side_across(side));
    }
    if (leaf_kind(b) >= 0)                  /* (these never fall) */
        b = (Block)(S_KEPT + leaf_kind(b));
    if (b == B_FURNACE || shape_smoker(b))
        furnaces_drop(&g->furnaces, furnaces_find(&g->furnaces, g->world.realm, x, y, z));
    if (shape_brewer(b))
        brewers_drop(&g->brewers, brewers_find(&g->brewers, g->world.realm, x, y, z));
    world_edit(&g->world, x, y, z, b);
    if (shape_rail(b))
        rails_join(&g->world, x, y, z);
    const Block under = world_get(&g->world, x, y - 1, z);
    if ((under == B_SOIL || under == B_WET_SOIL) && block_solid(b))
        world_edit(&g->world, x, y - 1, z, B_DIRT);          /* trodden flat */
    g->home_put = g->inv[g->slot];
    home_laid(g, b, game_held(g), x, y, z);
    settle(g, x, y, z, 6);
    g->changes++;
    hand_do(&g->hand, HAND_PUT);
    g->place_wait = ACT_REPEAT_MS;
    use_one(g);
    find_target(g);
}

/* An item that stands in the world as a shape: which way, and is there what it needs? */
static void put_shape_down(Game *g, int item)
{
    const Pick *t = &g->target;
    const World *w = &g->world;
    const Block at = world_thing(w, t->x, t->y, t->z);
    const int in = block_soft(at);            /* into the grass itself */
    int x = t->x + (in ? 0 : t->nx), y = t->y + (in ? 0 : t->ny), z = t->z + (in ? 0 : t->nz), b = item_shape(item);
    const int side = facing(g);
    const int against = t->nx > 0 ? SIDE_W : t->nx < 0 ? SIDE_E : t->nz > 0 ? SIDE_N : SIDE_S;
    const Camera c = game_camera(g);
    fix fx, fy, fz;
    camera_forward(&c, &fx, &fy, &fz);
    const int upper = !in && (t->ny < 0 || (!t->ny && ((c.y + fmul(fy, t->dist)) & (FIX_ONE - 1)) > FIX_ONE / 2));
    if (shape_home((Block)b) && !shape_bed((Block)b)) {
        const char *note = 0;
        if (!fits(g, (Block)b, x, y, z))
            return;
        b = home_lay(g, item, x, y, z, side, against, in || t->ny > 0 ? 1 : t->ny < 0 ? -1 : 0, &note);
        if (note)
            game_note(g, note);
        if (b >= 0)
            put_down(g, (Block)b, x, y, z);
        return;
    } else if (shape_slab((Block)b)) {
        /* onto the other half of the same: a whole block */
        if (shape_slab(at) && slab_mat(at) == slab_mat((Block)b) && t->ny == (slab_up(at) ? -1 : 1)) {
            const Block full = shape_like((Block)b);
            world_edit(&g->world, t->x, t->y, t->z, B_AIR);
            if (fits(g, full, t->x, t->y, t->z))
                put_down(g, full, t->x, t->y, t->z);
            else
                world_edit(&g->world, t->x, t->y, t->z, at);
            return;
        }
        b = slab_of(slab_mat((Block)b), upper);
    } else if (shape_stairs((Block)b)) {
        b = stairs_of(stairs_mat((Block)b), side, upper);
    } else if (shape_trap((Block)b)) {        /* it hangs on what you put it against, or lies away from you */
        b += (t->ny || in ? side : against) + (upper ? 8 : 0);
    } else if (shape_fgate((Block)b)) {
        b += side;
    } else if (shape_sign((Block)b)) {
        if (t->ny < 0 && !in)
            return;
        b += t->ny || in ? side_across(side) : 4 + side_across(against);
    } else if (shape_anvil((Block)b)) {
        b += side < SIDE_N ? 3 : 0;
    } else if (shape_hopper((Block)b)) {
        b += t->ny || in ? 4 : against;
    } else if (shape_observer((Block)b)) {    /* it watches what lies beyond it, and tells you */
        b += g->player.pitch < -DEG(50) ? DIR_DOWN : g->player.pitch > DEG(50) ? DIR_UP : side;
    } else if (shape_dispenser((Block)b)) {   /* it looks at you */
        b += g->player.pitch < -DEG(50) ? DIR_UP : g->player.pitch > DEG(50) ? DIR_DOWN : side_across(side);
    } else if (shape_compare((Block)b)) {
        b += side;
    } else if (b == S_TORCH || b == S_SPARK_TORCH || b == S_LEVER) {
        if (!in && (t->ny < 0 || (!t->ny && !holds(at))))
            return;
        b += t->ny || in ? 0 : 1 + against;
    } else if (b == S_BUTTON) {
        if (t->ny || !holds(at)) {
            game_note(g, "A button goes on a wall");
            return;
        }
        b += against;
    } else if (b == S_REPEATER) {
        b += side;
    } else if (b == S_RAIL || b == S_POWER_RAIL) {      /* (it turns to those round it: put_down) */
        b += side >= SIDE_N;
    } else if (b == S_CLUSTER || b == S_LICHEN) {
        b += in || t->ny > 0 ? 0 : t->ny < 0 ? 5 : 1 + against;
    } else if (b == S_VINE) {           /* (berries: held under a ceiling or a vine, they grow there) */
        b += (int)(rnd(g) % 4 == 0);
    } else if (b == S_DRIP) {           /* longer: what was its point becomes its body */
        const int down = !in && (t->ny < 0 || (!t->ny && !holds(world_get(w, x, y - 1, z)) && world_get(w, x, y - 1, z) != S_DRIP));
        b += down ? DRIP_DOWN_TIP : DRIP_TIP;
        const int from = y + (down ? 1 : -1);
        if (world_get(w, x, from, z) == b && fits(g, (Block)b, x, y, z))
            world_edit(&g->world, x, from, z, (Block)(b + 1));
    } else if (shape_piston((Block)b)) {      /* it looks at you, or up when you look down at it */
        b += g->player.pitch < -DEG(50) ? DIR_UP : side_across(side);
    } else if (b == S_LADDER) {
        if (t->ny || !holds(at)) {
            game_note(g, "A ladder hangs on a wall");
            return;
        }
        b += against;
    } else if (b == S_DOOR) {
        b += side_across(side);
        if (!block_solid(world_get(w, x, y - 1, z)) || !fits(g, (Block)b, x, y, z) || !fits(g, (Block)(b + 4), x, y + 1, z))
            return;
        world_edit(&g->world, x, y + 1, z, (Block)(b + 4));
        put_down(g, (Block)b, x, y, z);
        return;
    } else if (shape_bed((Block)b)) {
        const int hx = x + SIDE_STEP[side][0], hz = z + SIDE_STEP[side][1];
        b += side;
        if (!block_solid(world_get(w, x, y - 1, z)) || !block_solid(world_get(w, hx, y - 1, hz)) ||
            !fits(g, (Block)b, x, y, z) || !fits(g, (Block)(b + 4), hx, y, hz)) {
            game_note(g, "No room for a bed");
            return;
        }
        world_edit(&g->world, hx, y, hz, (Block)(b + 4));
        put_down(g, (Block)b, x, y, z);
        return;
    } else if (shape_wheat((Block)b) || shape_sapling((Block)b) || shape_plant((Block)b) || shape_wart((Block)b) || shape_crop((Block)b)) {
        if (!growth_holds((Block)b, world_get(w, x, y - 1, z))) {
            game_note(g, shape_wart((Block)b) ? "It grows on ash sand, out of the Ember" : shape_wheat((Block)b) || shape_crop((Block)b) ? "It needs tilled soil: use a hoe" : "It needs earth or grass");
            return;
        }
    }
    if (shape_sea((Block)b) && (world_get(w, x, y, z) != B_WATER || !stands(w, (Block)b, x, y, z))) {
        game_note(g, "It grows on the bottom of the water");
        return;
    }
    if (shape_sea((Block)b) && world_thing(w, x, y - 1, z) == S_KELP_TOP)
        world_edit(&g->world, x, y - 1, z, S_KELP);
    if (fits(g, (Block)b, x, y, z) && stands(w, (Block)b, x, y, z)) {
        put_down(g, (Block)b, x, y, z);
        if (shape_sign((Block)b))
            open_sign(g, x, y, z);
    }
}

/* A hoe turns the earth over; now and then there are seeds in the grass. */
static int till(Game *g)
{
    const Pick *t = &g->target;
    const Block b = world_thing(&g->world, t->x, t->y, t->z);
    if ((b != B_GRASS && b != B_DRY_GRASS && b != B_DIRT && b != B_PATH) || t->ny < 0 ||
        block_firm(world_get(&g->world, t->x, t->y + 1, t->z)))
        return 0;
    world_edit(&g->world, t->x, t->y, t->z, growth_wet(&g->world, t->x, t->y, t->z) ? B_WET_SOIL : B_SOIL);
    if ((b == B_GRASS || b == B_DRY_GRASS) && rnd(g) % 5 < 2)
        spill(g, I_SEEDS, 1, t->x, t->y + 1, t->z);
    chips_block(&g->chips, B_DIRT, t->x, t->y, t->z, 0, 1, 0, 3);
    g->changes++;
    hand_do(&g->hand, HAND_SWING);
    g->place_wait = ACT_REPEAT_MS;
    wear_held(g, 1);
    find_target(g);
    return 1;
}

/* Food: held up for EAT_MS, and it is eaten. */
static void eat(Game *g, int item, int dt)
{
    if (g->food >= FOOD_MAX && item != I_VOID_FRUIT) {
        g->eat_ms = 0;
        if (!g->use_held)
            game_note(g, "You are not hungry");
        return;
    }
    if (g->eat_ms / 220 != (g->eat_ms + dt) / 220)
        hand_do(&g->hand, HAND_PUT);
    g->eat_ms += dt;
    if (g->eat_ms < EAT_MS)
        return;
    const int points = item_food(item);
    g->eat_ms = 0;
    g->food = g->food + points < FOOD_MAX ? g->food + points : FOOD_MAX;
    g->sated += item_sates(item);        /* never more than the food itself */
    g->sated = g->sated < g->food * TIRED_POINT ? g->sated : g->food * TIRED_POINT;
    if (item == I_SPIDER_EYE)
        fx_add(&g->fx, FX_POISON, 1, 5000);
    if (item == I_PUFFER)
        fx_add(&g->fx, FX_POISON, 2, 60000), game_note(g, "That was poison. Milk helps");
    if (item == I_HONEY && fx_on(&g->fx, FX_POISON))
        g->fx.ms[FX_POISON] = 0, game_note(g, "The poison is gone");
    if (item == I_HONEY && g->mode == MODE_SURVIVAL && inv_add(g->inv, I_BOTTLE, 1))      /* (the bottle is left) */
        drops_item(&g->drops, I_BOTTLE, 1, g->player.x, g->player.y + FIX_ONE, g->player.z);
    if (item == I_VOID_FRUIT)
        city_fruit(g);
    if (item == I_GOLD_APPLE)            /* health comes back quicker for a while */
        g->heal_ms = 10000;
    use_one(g);
}

/* A potion: the same, and the bottle is left. */
static void drink(Game *g, int item, int dt)
{
    if (g->eat_ms / 220 != (g->eat_ms + dt) / 220)
        hand_do(&g->hand, HAND_PUT);
    g->eat_ms += dt;
    if (g->eat_ms < EAT_MS)
        return;
    static char note[60];
    const int brew = item_brew(item), variant = g->inv[g->slot].enchant;
    int level;
    int32_t ms;
    const int fx = brew_effect(brew, variant, &level, &ms);
    g->eat_ms = 0;
    brew_drink(g, brew, variant);
    if (fx >= 0)
        snprintf(note, sizeof note, "%s%s", FX_NAMES[fx], level > 1 ? " II" : "");
    else
        snprintf(note, sizeof note, "%s", brew == BREW_HEALING ? "That does you good" : brew == BREW_HARMING ? "That was no good idea" : "It tastes of nothing much");
    game_note(g, note);
    held_becomes(g, I_BOTTLE);
    g->place_wait = ACT_REPEAT_MS;
}

/* The first liquid you look at, before any block: 1 and its place. */
static int liquid_seen(const Game *g, int *x, int *y, int *z, int source)
{
    const Camera c = game_camera(g);
    fix fx, fy, fz;
    camera_forward(&c, &fx, &fy, &fz);
    const fix most = g->target.hit ? g->target.dist : REACH_SURVIVAL;
    for (fix t = 0; t < most; t += FIX_ONE / 8) {
        *x = FLOOR(c.x + fmul(fx, t)), *y = FLOOR(c.y + fmul(fy, t)), *z = FLOOR(c.z + fmul(fz, t));
        const Block b = *y >= 0 && *y < WORLD_H ? world_get(&g->world, *x, *y, *z) : B_AIR;
        if (source ? b == B_WATER || b == B_GLOWWATER || b == B_LAVA : block_liquid(b))
            return 1;
    }
    return 0;
}

int game_liquid_seen(const Game *g, int *x, int *y, int *z) { return liquid_seen(g, x, y, z, 0); }

/* What you hold turned into something else: a bucket filled or emptied. */
static void held_becomes(Game *g, int item)
{
    if (g->mode != MODE_SURVIVAL)
        return;
    Slot *s = &g->inv[g->slot];
    use_one(g);
    if (!s->count)
        s->item = (Item)item, s->count = 1;
    else if (inv_add(g->inv, item, 1))
        drops_item(&g->drops, item, 1, g->player.x, g->player.y + FIX_ONE, g->player.z);
}

/* A bucket: it takes a liquid up, or pours it out. */
static void bucket(Game *g, int item)
{
    const Pick *t = &g->target;
    World *const w = &g->world;
    int x, y, z;
    hand_do(&g->hand, HAND_PUT);
    g->place_wait = ACT_REPEAT_MS;
    if (item == I_BUCKET) {
        if (!liquid_seen(g, &x, &y, &z, 1))
            return;
        const Block b = world_get(w, x, y, z);
        if (b == B_GLOWWATER) {
            game_note(g, "The glow runs out of the bucket");
            return;
        }
        world_edit(w, x, y, z, B_AIR);
        water_opened(&g->water, w, x, y, z);
        held_becomes(g, b == B_LAVA ? I_LAVA_BUCKET : I_WATER_BUCKET);
        g->changes++;
        return;
    }
    if (!t->hit)
        return;
    const int in = block_soft(world_thing(w, t->x, t->y, t->z));
    x = t->x + (in ? 0 : t->nx), y = t->y + (in ? 0 : t->ny), z = t->z + (in ? 0 : t->nz);
    const Block was = world_get(w, x, y, z);
    if ((unsigned)y >= WORLD_H || !world_loaded(w, x, z) || (block_firm(was) && !block_soft(was)))
        return;
    held_becomes(g, I_BUCKET);
    if (item == I_WATER_BUCKET && w->realm == REALM_EMBER)
        game_note(g, "The water boils away");
    game_pour(g, item == I_LAVA_BUCKET ? B_LAVA : B_WATER, x, y, z);
}

void game_pour(Game *g, Block liquid, int x, int y, int z)
{
    if (liquid == B_WATER && g->world.realm == REALM_EMBER) {
        chips_puff(&g->chips, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 2, FIX(z) + FIX_ONE / 2, FIX_ONE / 2, 230, 230, 235, 6);
        motes_add(&g->motes, M_CLOUD, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 2, FIX(z) + FIX_ONE / 2, FIX_ONE / 2, 40, 0, 10);
        return;
    }
    world_edit(&g->world, x, y, z, liquid);
    water_poured(&g->water, &g->world, x, y, z);
    g->changes++;
}

/* An obsidian frame round the open cell (x, y, z), 2 to 21 wide and 3 to 21 high: a portal opens
 * in it. 1 if one did. */
#define FRAME_MOST 21
int game_open_portal(Game *g, int x, int y, int z)
{
    World *const w = &g->world;
    for (int along = 0; along < 2; along++) {
        const int dx = !along, dz = along;
        int bx = x, by = y, bz = z, n = 0, wide = 0, high = 0, ok = 1;
        while (n < FRAME_MOST && by > 0 && world_get(w, bx, by - 1, bz) == B_AIR)
            by--, n++;
        for (n = 0; n < FRAME_MOST && world_get(w, bx - dx, by, bz - dz) == B_AIR; n++)
            bx -= dx, bz -= dz;
        while (wide <= FRAME_MOST && world_get(w, bx + wide * dx, by, bz + wide * dz) == B_AIR)
            wide++;
        while (high <= FRAME_MOST && world_get(w, bx, by + high, bz) == B_AIR)
            high++;
        if (wide < 2 || wide > FRAME_MOST || high < 3 || high > FRAME_MOST)
            continue;
        for (int i = -1; i <= wide && ok; i++)
            for (int k = -1; k <= high && ok; k++) {
                const int edge = (i < 0 || i == wide) + (k < 0 || k == high);
                const Block b = world_get(w, bx + i * dx, by + k, bz + i * dz);
                ok = edge == 2 || b == (edge ? B_OBSIDIAN : B_AIR);
            }
        if (!ok)
            continue;
        for (int i = 0; i < wide; i++)
            for (int k = 0; k < high; k++)
                world_edit(w, bx + i * dx, by + k, bz + i * dz, (Block)(S_PORTAL + along));
        g->changes++;
        return 1;
    }
    return 0;
}

/* Flint and steel: it lights a keg, or a frame of obsidian. */
static void strike_fire(Game *g)
{
    const Pick *t = &g->target;
    hand_do(&g->hand, HAND_PUT);
    g->place_wait = ACT_REPEAT_MS;
    game_light(g, t->x + t->nx, t->y + t->ny, t->z + t->nz, t->x, t->y, t->z);
    wear_held(g, 1);
}

void game_light(Game *g, int x, int y, int z, int bx, int by, int bz)
{
    if (world_get(&g->world, bx, by, bz) == B_KEG || world_get(&g->world, x, y, z) == B_KEG) {
        if (world_get(&g->world, x, y, z) == B_KEG)
            bx = x, by = y, bz = z;
        light_keg(g, bx, by, bz, KEG_MS);
    } else {
        chips_puff(&g->chips, FIX(x) + FIX_ONE / 2, FIX(y) + FIX_ONE / 2, FIX(z) + FIX_ONE / 2, FIX_ONE / 4, 255, 170, 60, 4);
        if (g->world.realm != REALM_HOLLOW && g->world.realm != REALM_END && world_get(&g->world, bx, by, bz) == B_OBSIDIAN && game_open_portal(g, x, y, z))
            game_note(g, "A portal opens");
    }
}

/* Bones, ground up, make things grow: 1 if they did. */
static int feed_plant(Game *g)
{
    const Pick *t = &g->target;
    if (!game_feed(g, t->x, t->y, t->z, t->ny > 0))
        return 0;
    use_one(g);
    g->place_wait = ACT_REPEAT_MS;
    hand_do(&g->hand, HAND_PUT);
    find_target(g);
    return 1;
}

int game_feed(Game *g, int px, int py, int pz, int top)
{
    World *const w = &g->world;
    const Block b = world_thing(w, px, py, pz);
    if (shape_wheat(b)) {
        const int to = b - S_WHEAT + 1 + (int)(rnd(g) % 2);
        world_edit(w, px, py, pz, to < WHEAT_STAGES ? (Block)(S_WHEAT + to) : B_WHEAT);
    } else if (shape_crop(b) && crop_stage(b) < CROP_STAGES - 1) {
        const int to = crop_stage(b) + 1 + (int)(rnd(g) % 2);
        world_edit(w, px, py, pz, (Block)(b - crop_stage(b) + (to < CROP_STAGES ? to : CROP_STAGES - 1)));
    } else if (b == S_KELP_TOP && world_thing(w, px, py + 1, pz) == B_WATER) {
        world_edit(w, px, py, pz, S_KELP), world_edit(w, px, py + 1, pz, S_KELP_TOP);
    } else if (b == S_SEAGRASS && world_thing(w, px, py + 1, pz) == B_WATER) {
        world_edit(w, px, py, pz, S_SEA_TALL), world_edit(w, px, py + 1, pz, S_SEA_TALL_TOP);
    } else if (top && world_get(w, px, py + 1, pz) == B_WATER && holds(b)) {       /* a meadow comes up on the bottom */
        for (int k = 0; k < 14; k++) {
            const int x = px + (int)(rnd(g) % 5) - 2, z = pz + (int)(rnd(g) % 5) - 2;
            for (int y = py - 1; y <= py + 1; y++)
                if (holds(world_get(w, x, y, z)) && world_thing(w, x, y + 1, z) == B_WATER) {
                    world_edit(w, x, y + 1, z, S_SEAGRASS);
                    break;
                }
        }
    } else if (shape_sapling(b)) {
        if (rnd(g) % 100 < 45)
            growth_tree(w, px, py, pz, b - S_SAPLING, rnd(g));
    } else if (b == S_SPROUT + SPROUT_BLUE_FUNGUS || b == S_SPROUT + SPROUT_EMBER_FUNGUS) {
        const int blue = b == S_SPROUT + SPROUT_BLUE_FUNGUS;        /* (only in its own moss) */
        if (world_get(w, px, py - 1, pz) != (blue ? B_GLOW_MOSS : B_EMBER_MOSS))
            return 0;
        if (rnd(g) % 100 < 40)
            growth_fungus(w, px, py, pz, blue, rnd(g));
    } else if ((b == B_GLOW_MOSS || b == B_EMBER_MOSS) && top) {
        for (int k = 0; k < 12; k++) {
            const int x = px + (int)(rnd(g) % 5) - 2, z = pz + (int)(rnd(g) % 5) - 2;
            for (int y = py - 1; y <= py + 1; y++)
                if (world_get(w, x, y, z) == b && world_thing(w, x, y + 1, z) == B_AIR && y + 1 < WORLD_H) {
                    const unsigned r = rnd(g) % 12;
                    world_edit(w, x, y + 1, z, (Block)(S_SPROUT + (b == B_EMBER_MOSS ? r ? SPROUT_EMBER_ROOTS : SPROUT_EMBER_FUNGUS
                                                                  : !r ? SPROUT_BLUE_FUNGUS : r < 6 ? SPROUT_LOW : SPROUT_BLUE_ROOTS)));
                }
        }
    } else if (b == B_GRASS && top) {      /* grass and flowers come up round it */
        for (int k = 0; k < 12; k++) {
            const int x = px + (int)(rnd(g) % 5) - 2, z = pz + (int)(rnd(g) % 5) - 2;
            for (int y = py - 1; y <= py + 1; y++)
                if (world_get(w, x, y, z) == B_GRASS && world_get(w, x, y + 1, z) == B_AIR && y + 1 < WORLD_H) {
                    const unsigned r = rnd(g) % 8;
                    world_edit(w, x, y + 1, z, (Block)(S_PLANT + (r == 0 ? PLANT_RED : r == 1 ? PLANT_YELLOW : PLANT_TUFT)));
                }
        }
    } else {
        return 0;
    }
    chips_puff(&g->chips, FIX(px) + FIX_ONE / 2, FIX(py) + FIX_ONE, FIX(pz) + FIX_ONE / 2, FIX_ONE / 2, 110, 220, 90, 5);
    motes_add(&g->motes, M_CRIT, FIX(px) + FIX_ONE / 2, FIX(py) + FIX_ONE, FIX(pz) + FIX_ONE / 2, FIX_ONE, 0, RGB(60, 220, 70), 8);
    g->changes++;
    return 1;
}

/* Enter: use what you look at, or what you hold. */
/* The bow: Enter held draws it, let go it shoots. 1 while it is in use. */
static int crossbow(Game *g, const Input *in, int press, int dt)
{
    Slot *const s = &g->inv[g->slot];
    const int free = g->mode == MODE_CREATIVE;
    if (s->item == I_LOADED || s->item == I_ROCKET_BOW) {       /* a press, and it is off */
        g->load_ms = g->draw_ms = 0;
        if (!press)
            return 0;
        const Camera c = game_camera(g);
        fix fx, fy, fz;
        camera_forward(&c, &fx, &fy, &fz);
        if (s->item == I_ROCKET_BOW)
            arrows_rocket(&g->arrows, c.x + fcos(c.yaw) / 8 + fx / 2, c.y - FIX_ONE / 10 + fy / 2, c.z - fsin(c.yaw) / 8 + fz / 2, 26 * fx, 26 * fy, 26 * fz, 2, 1100);
        else
            arrows_shoot(&g->arrows, c.x + fcos(c.yaw) / 8, c.y - FIX_ONE / 10, c.z - fsin(c.yaw) / 8, c.yaw, c.pitch, 288, 9 + 2 * enchant_level(s->enchant, E_KEEN),
                     enchant_level(s->enchant, E_FORCE));
        s->item = I_CROSSBOW;
        wear_held(g, 1);
        hand_do(&g->hand, HAND_PUT);
        return 1;
    }
    if (!in->place_held || (!g->load_ms && !press)) {
        g->load_ms = g->draw_ms = 0;    /* (let go too soon: from the start again) */
        return 0;
    }
    /* a rocket, if they lie right beside it in the hotbar or you have no arrows */
    const Slot *const by = g->slot + 1 < HOTBAR_SLOTS ? s + 1 : s;
    const int rocket = (by->count && by->item == I_ROCKET) || (!free && !inv_count(g->inv, I_ARROW) && inv_count(g->inv, I_ROCKET));
    if (!free && !rocket && !inv_count(g->inv, I_ARROW)) {
        game_note(g, "You have no arrows");
        g->load_ms = g->draw_ms = 0;
        return 0;
    }
    const int needs = LOAD_MS - 250 * enchant_level(s->enchant, E_SWIFT);
    g->load_ms += dt;
    g->draw_ms = g->load_ms < needs ? 1 + g->load_ms * (DRAW_MS - 1) / needs : DRAW_MS;
    if (g->load_ms >= needs) {
        g->load_ms = g->draw_ms = 0;
        s->item = rocket ? I_ROCKET_BOW : I_LOADED;
        if (!free)
            inv_take(g->inv, rocket ? I_ROCKET : I_ARROW, 1);
        hand_do(&g->hand, HAND_PUT);
    }
    return 1;
}

static int bow(Game *g, const Input *in, int press, int dt)
{
    const int item = game_held(g);
    if (item == I_CROSSBOW || item == I_LOADED || item == I_ROCKET_BOW)
        return crossbow(g, in, press, dt);
    g->load_ms = 0;
    if (item != I_BOW && item != I_TRIDENT) {
        g->draw_ms = 0;
        return 0;
    }
    const int free = g->mode == MODE_CREATIVE;
    if (in->place_held && (g->draw_ms || press)) {
        if (item == I_BOW && !free && !inv_count(g->inv, I_ARROW)) {
            game_note(g, "You have no arrows");
            return 0;
        }
        g->draw_ms = g->draw_ms + dt < DRAW_MS ? g->draw_ms + dt : DRAW_MS;
        if (g->draw_ms == DRAW_MS && item == I_BOW)
            deed_do(g, DEED_BOW);
        return 1;
    }
    if (!in->place_held && g->draw_ms) {
        const int draw = g->draw_ms * 256 / DRAW_MS;
        g->draw_ms = 0;
        if (draw < 50)
            return 0;                   /* (a tap) */
        if (item == I_TRIDENT) {
            hand_do(&g->hand, HAND_PUT);
            return trident_throw(g, draw);
        }
        const uint32_t rune = g->inv[g->slot].enchant;
        const Camera c = game_camera(g);
        const int points = 1 + 6 * draw / 256 + (draw == 256 ? 2 : 0) + 2 * enchant_level(rune, E_KEEN);
        arrows_shoot(&g->arrows, c.x + fcos(c.yaw) / 8, c.y - FIX_ONE / 10, c.z - fsin(c.yaw) / 8, c.yaw, c.pitch, draw, points,
                     enchant_level(rune, E_FORCE));
        if (!free)
            inv_take(g->inv, I_ARROW, 1), wear_held(g, 1);
        hand_do(&g->hand, HAND_PUT);
    }
    return 0;
}

/* The deep horn, from an older game's bag: what it called is no more. */
static void blow_horn(Game *g)
{
    game_note(g, "It echoes far below. Nobody answers");
    hand_do(&g->hand, HAND_PUT);
}

/* Something Enter does nothing with: it raises the shield then. (Bare hands, most tools, plain stuff.) */
static int idle(int item)
{
    int level;
    if (!item || item == I_STICK)
        return 1;
    const int tool = item_tool(item, &level);
    return tool != TOOL_NONE && tool != TOOL_HOE;
}

/* A glass bottle, dipped in water. */
static int fill_bottle(Game *g)
{
    int x, y, z;
    if (!liquid_seen(g, &x, &y, &z, 0))
        return 0;
    const Block b = world_get(&g->world, x, y, z);
    if (!block_wet(b))
        return 0;
    held_becomes(g, I_POTION + BREW_WATER);
    hand_do(&g->hand, HAND_PUT);
    g->place_wait = ACT_REPEAT_MS;
    return 1;
}

static void place(Game *g, const Input *in, int dt)
{
    g->place_wait = in->place_held ? g->place_wait : 0;
    const Pick *t = &g->target;
    const int item = game_held(g), press = in->place_held && !g->use_held;
    int eats = 0, guards = 0;
    if (in->place_held && item == I_SPYGLASS && g->spying) {    /* (it stays at your eye, whatever you look at) */
        g->spying = 2;
        return;
    }
    /* at a chest, a door, a bed .. Enter uses it; with Shift it puts a block against it */
    if (g->boats.at < 0 && g->carts.at < 0 && (g->draw_ms || g->animal_at >= 0 || !t->hit || in->sneak) && bow(g, in, press, dt)) {
        ;
    } else if (g->animal_at >= 0) {
        ;                               /* (act_on_animal saw to it) */
    } else if (press && in->ok && g->boats.riding < 0 && g->carts.riding < 0 && g->horse.riding < 0 && (carts_use(g, item) || boats_use(g, item))) {
        g->place_wait = ACT_REPEAT_MS;
    } else if (press && t->hit && !in->sneak && animals_led(&g->animals) && horse_tie(g, t->x, t->y, t->z)) {
        g->place_wait = ACT_REPEAT_MS;
    } else if (in->place_held && item == I_BRUSH && trove_brush(g, press, dt)) {
        ;
    } else if (t->hit && !in->sneak && in->place_held && use_block(g, press && in->ok)) {
        g->place_wait = ACT_REPEAT_MS;
    } else if (in->place_held && item_food(item) && g->mode == MODE_SURVIVAL && !(item == I_GLOW_BERRIES && t->hit && t->ny < 0) &&
               !(shape_crop((Block)item_shape(item)) && t->hit && t->ny > 0 && !g->eat_ms && growth_holds((Block)item_shape(item), world_thing(&g->world, t->x, t->y, t->z)))) {
        eat(g, item, dt), eats = 1;
    } else if (in->place_held && item_potion(item) && !item_splash(item)) {
        if (g->eat_ms || g->place_wait <= 0)
            drink(g, item, dt), eats = 1;
    } else if (press && item == I_SPYGLASS) {
        g->spying = 2;
        deed_do(g, DEED_SPY);
    } else if (press && item == I_ROCKET && (g->player.gliding || t->hit)) {
        rocket_use(g);
    } else if (press && item == I_CHARGE) {
        trials_throw(g);
        g->place_wait = ACT_REPEAT_MS;
    } else if (press && item_splash(item)) {
        brew_throw(g, &g->inv[g->slot]);
        g->place_wait = ACT_REPEAT_MS;
    } else if (press && item == I_BOTTLE && fill_bottle(g)) {
        ;
    } else if (shoots(item) && !g->draw_ms) {
        bow(g, in, press, dt);
    } else if (press && in->ok && (gate_use(g, item) || map_use(g, item) || fish_use(g, item) || hunt_use(g, item))) {
        g->place_wait = ACT_REPEAT_MS;
    } else if (press && item == I_HORN) {
        blow_horn(g);
    } else if (press && item == I_WINGS && g->mode == MODE_CREATIVE) {      /* (on or off: nothing is used up) */
        const int on = g->worn[1].count;
        g->worn[1] = on ? (Slot){0} : (Slot){.item = I_WINGS, .count = 1};
        hand_do(&g->hand, HAND_PUT);
        game_note(g, on ? "You take them off" : "Jump as you fall, and glide");
    } else if (press && item_worn(item) && g->mode == MODE_SURVIVAL) {
        Slot *a = &g->inv[g->slot], *b = &g->worn[item_worn(item) - 1];
        const Slot was = *b;
        *b = *a, *a = was;
        hand_do(&g->hand, HAND_PUT);
        game_note(g, item == I_WINGS ? "Jump as you fall, and glide" : item == I_SHIELD ? "Hold Enter with a sword to block" : item == I_CHARM ? "It hangs at your side" : was.count ? "You change armour" : "You put it on");
    } else if (press && (item == I_BUCKET || item == I_WATER_BUCKET || item == I_LAVA_BUCKET)) {
        bucket(g, item);
    } else if (press && item == I_MILK_BUCKET) {
        g->player.chill_ms = 0, fx_clear(&g->fx);         /* (it cures what ails you, and takes what helps too) */
        held_becomes(g, I_BUCKET);
        hand_do(&g->hand, HAND_PUT);
        game_note(g, "Fresh milk");
    } else if (press && item == I_LIGHTER && t->hit) {
        strike_fire(g);
    } else if (press && item == I_BONES && t->hit && feed_plant(g)) {
        ;
    } else if (in->place_held && g->worn[WORN_ARM].count && g->worn[WORN_ARM].item == I_SHIELD && idle(item)) {
        guards = 1;
    } else if (in->place_held && g->place_wait <= 0 && t->hit) {
        int level;
        if (item_tool(item, &level) == TOOL_HOE) {
            till(g);
        } else if (item == B_WHEAT && g->mode == MODE_SURVIVAL) {
            game_note(g, "Plant seeds on tilled soil instead");
            g->place_wait = 2000;
        } else if (item_shape(item)) {
            put_shape_down(g, item);
        } else if (item_is_block(item)) {
            const int in_grass = block_soft(world_thing(&g->world, t->x, t->y, t->z));
            const int x = t->x + (in_grass ? 0 : t->nx), y = t->y + (in_grass ? 0 : t->ny), z = t->z + (in_grass ? 0 : t->nz);
            const Block b = (uint8_t)item_cube(item);
            if (fits(g, b, x, y, z))
                put_down(g, b, x, y, z);
        }
    }
    if (!in->place_held)
        g->brush_ms = 0;
    if (!eats)
        g->eat_ms = 0;
    g->guard_ms = !guards || g->hand.act == HAND_SWING ? 0 : g->guard_ms + dt < GUARD_MS ? g->guard_ms + dt : GUARD_MS;
    g->hand.draw = g->draw_ms * 256 / DRAW_MS;
    g->hand.shield = g->worn[WORN_ARM].count && g->worn[WORN_ARM].item == I_SHIELD ? 1 + g->guard_ms * 256 / GUARD_MS : 0;
    g->hand.unseen = g->you.unseen = fx_on(&g->fx, FX_UNSEEN);
    g->use_held = in->place_held;
}

/* The night goes by in bed; anything that hurts you wakes you (hurt). */
static void sleep_on(Game *g, int dt)
{
    g->sleep_ms -= dt;
    if (g->sleep_ms > 0)
        return;
    g->sleep_ms = 0;
    g->day_ms = 0, g->skip_ms = 0, g->days++;
    g->raining = 0, g->weather_ms = WEATHER_FIRST_MS;
    foes_reset(&g->foes, rnd(g)), caves_reset(&g->caves);
    g->night_was = 1;
    g->changes++;
    game_note(g, "Good morning");
}

/* In the open gate: through it at once. And at the World's End, under everything: the void. */
static void gate_near(Game *g)
{
    const Player *const p = &g->player;
    const int x = FLOOR(p->x), y = FLOOR(p->y), z = FLOOR(p->z);
    if (world_get(&g->world, x, y, z) == S_GATE || world_get(&g->world, x, y + 1, z) == S_GATE) {
        g->travelling = 3;
    } else if (g->world.realm == REALM_END && y < 2) {
        if (g->mode == MODE_SURVIVAL) {
            hurt(g, HEALTH_MAX, HURT_VOID, FROM_NOWHERE);
        } else {
            player_place(&g->player, &g->world, FIX(END_X) + FIX_ONE / 2, FIX(END_FLOOR), FIX(END_Z) + FIX_ONE / 2);
            game_note(g, "The void gives you back");
        }
    }
    for (int i = 0; i < DROPS_MAX && g->world.realm == REALM_END; i++)
        if (g->drops.d[i].alive && g->drops.d[i].realm == REALM_END && g->drops.d[i].y < FIX(2))
            g->drops.d[i].alive = 0;
}

void game_update(Game *g, const Input *in, int dt_ms)
{
    static const Input none;
    if (g->travelling) {                /* the loading screen is up: go now */
        g->travelling == 3 ? game_gate(g) : g->travelling == 2 ? game_portal(g) : game_travel(g);
        render_arrived(&g->world);
        g->frame++;
        return;
    }
    const uint32_t day_was = g->day_ms;
    if (!g->clock_off) {
        g->day_ms = (g->day_ms + (uint32_t)(dt_ms > 0 ? dt_ms : 0)) % DAY_MS;
        if (in->skip_time && g->mode == MODE_CREATIVE)
            g->skip_ms = (g->skip_ms + SKIP_TIME_MS) % DAY_MS;
        uint32_t on = (uint32_t)(dt_ms > 0 ? dt_ms : 0) * SKIP_RATE;
        on = on < g->skip_ms ? on : g->skip_ms;
        g->skip_ms -= on;               /* (the sun races on: at once, it was a flash) */
        g->day_ms = (g->day_ms + on) % DAY_MS;
        g->days += g->day_ms < day_was;
    }
    deeds_update(g, dt_ms);
    if (g->knocked_out) {
        if (in->ok)
            game_wake(g);
        g->frame++;
        return;
    }
    if (g->ending) {
        ending_update(g, in, dt_ms);
        g->frame++;
        return;
    }
    if (g->map_open) {
        map_keys(g, in);
        in = &none;                     /* (the keys were for the map) */
    }
    if (in->bag) {
        if (g->bag_open)
            bag_close(g);
        else
            g->bag_open = 1, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
    } else if (g->bag_open && in->back) {
        bag_close(g);
    }
    if (g->bag_open)
        bag_update(g, in);
    if (g->sleep_ms > 0)
        sleep_on(g, dt_ms);
    /* with the Tab screen open you stand still (but still fall, swim and run out of air) */
    const Input *move = g->bag_open || g->sleep_ms > 0 ? &none : in;
    g->player.can_fly = g->mode == MODE_CREATIVE;
    g->spying -= g->spying > 0;
    g->player.slowed = g->eat_ms > 0 || g->draw_ms > 0 || g->guard_ms > 0 || g->spying;
    g->player.scope = g->spying ? SPY_ZOOM : 1;
    brew_player(g);
    g->player.hush = g->worn[2].count ? enchant_level(g->worn[2].enchant, E_HUSH) : 0;
    g->player.winged = g->worn[1].count && g->worn[1].item == I_WINGS;
    g->player.hungry = g->mode == MODE_SURVIVAL && g->food <= FOOD_RUNS;
    if (!boats_ride(g, move, dt_ms) && !carts_ride(g, move, dt_ms) && !horse_ride(g, move, dt_ms)) {
        cross_over(g, dt_ms);
        player_update(&g->player, &g->world, move, dt_ms);
    }
    if (g->player.gliding && (g->wings_ms += dt_ms) >= 1000) {      /* a second in the air wears them */
        g->wings_ms -= 1000;
        if (g->mode == MODE_SURVIVAL && slot_wear(&g->worn[1], 1, rnd(g) >> 4))
            game_note(g, "Your wings are worn through");
    }
    boats_update(g, dt_ms), carts_update(g, dt_ms);
    fish_update(g, dt_ms);
    if (g->world.realm == REALM_SURFACE)
        map_walked(g), hunt_update(g);
    if (move->view)
        game_next_view(g);
    view_update(g, dt_ms);
    you_update(&g->you, &g->player, dt_ms);
    /* keep the window centred on the player: one new chunk a frame, out of sight */
    fix ax, az;
    const int px = FLOOR(g->player.x), pz = FLOOR(g->player.z);
    int wait = 0;
    if (horse_ahead(g, &ax, &az))             /* (at a gallop more of it, where you are going) */
        wait = world_stream_on(&g->world, px, pz, FLOOR(ax), FLOOR(az)) && !g->far_waited;
    else
        world_stream(&g->world, px, pz, 1);
    g->far_waited = (uint8_t)wait;
    if (g->world.realm == REALM_SURFACE)      /* the far land: a few cells a frame */
        wait ? 0 : far_update(&g->far, &g->world, px, pz, FAR_BUDGET),
        light_update(&g->light, &g->world, FLOOR(g->player.x), FLOOR(g->player.z), sun_now(g), 1);
    else if (g->light.step >= 0)              /* (made anew on the way back) */
        light_reset(&g->light);
    if (g->world.realm == REALM_SURFACE || g->world.realm == REALM_DEEPS)
        lamps_update(&g->lamps, &g->world, FLOOR(g->player.x), FLOOR(g->player.z), LAMP_BUDGET);
    else if (g->lamps.chunks_made)
        lamps_reset(&g->lamps);
    g->changes += (unsigned)water_update(&g->water, &g->world, dt_ms, washed, g);
    drifts(g, dt_ms);
    const int dark = !g->clock_off && day_light(g->day_ms, RENDER_LIGHTS) < RENDER_LIGHTS / 3;
    g->foes.full_moon = !(g->days & 7);
    g->animals.night = dark || g->storm.level > 160;         /* (a thunderstorm is as good to monsters, and to a sleeper) */
    if (dark && !g->night_was && g->mode == MODE_SURVIVAL && g->difficulty &&
        g->world.realm == REALM_SURFACE) {
        game_note(g, "Night falls. Monsters are about");
        g->note_ms = 3000;
    }
    g->night_was = dark;
    animals_update(&g->animals, &g->world, g->player.x, g->player.y, g->player.z,
                   g->player.yaw, dt_ms);
    pets_update(g, dt_ms);
    folk_update(g, dt_ms > 0 ? dt_ms : 0);
    for (; g->animals.loose > 0 && g->mode == MODE_SURVIVAL; g->animals.loose--)      /* a lead came off: you have it again */
        if (inv_add(g->inv, I_LEAD, 1))
            drops_item(&g->drops, I_LEAD, 1, g->player.x, g->player.y + FIX_ONE, g->player.z);
    if (g->animals.born) {
        g->changes++;
        if (g->mode == MODE_SURVIVAL)
            drops_xp(&g->drops, 1 + (int)(rnd(g) % 7), g->animals.bx, g->animals.by + FIX_ONE / 2, g->animals.bz);
        game_note(g, "A young one is born");
        motes_add(&g->motes, M_HEART, g->animals.bx, g->animals.by + FIX_ONE, g->animals.bz, FIX_ONE * 2 / 3, 10, 0, 6);
    }
    if (!g->clock_off)
        weather_update(&g->weather, &g->world, &g->raining, &g->weather_ms, rnd(g) >> 3, FLOOR(g->player.x), FLOOR(g->player.z), dt_ms);
    storm_update(g, dt_ms);
    chips_update(&g->chips, &g->world, dt_ms);
    motes(g, dt_ms);
    g->changes += (unsigned)growth_update(&g->growth, &g->world, FLOOR(g->player.x), FLOOR(g->player.z), g->raining, dt_ms);
    int lx, ly, lz;
    Block leaf;
    if (leaves_update(&g->leaves, &g->world, dt_ms, &lx, &ly, &lz, &leaf)) {
        world_edit(&g->world, lx, ly, lz, B_AIR);
        chips_burst(&g->chips, leaf, lx, ly, lz);
        if (g->mode == MODE_SURVIVAL)
            spill(g, item_drop(leaf, lx, ly, lz), 1, lx, ly, lz);
        settle(g, lx, ly, lz, 6);
        g->changes++;
    }
    home_update(g, dt_ms);
    g->stir += (unsigned)furnaces_update(&g->furnaces, &g->world, dt_ms);
    const int xp_was = g->xp;
    drops_update(&g->drops, &g->world, g->player.x, g->player.y, g->player.z, g->mode == MODE_SURVIVAL ? g->inv : 0,
                 &g->xp, dt_ms);
    if (g->xp > xp_was)
        mend(g, g->xp - xp_was);
    g->xp = g->xp > XP_MAX ? XP_MAX : g->xp;
    if (g->player.splash)
        chips_splash(&g->chips, g->player.x, FIX(FLOOR(g->player.y) + 1), g->player.z,
                     clampi(FLOOR(g->player.splash), 5, 10));
    /* the rift: stand in a ring for RIFT_MS (after stepping out of the one you came by) */
    if (game_in_ring(g) && g->player.on_ground && !g->bag_open) {
        if (g->rift_armed) {
            if (g->rift_ms == 0)
                game_note(g, "The rift is opening");
            g->rift_ms += dt_ms;
            if (g->rift_ms >= RIFT_MS)
                g->travelling = 1;
        }
    } else {
        g->rift_ms = 0;
        g->rift_armed = 1;
    }
    /* a portal: stand in it for PORTAL_MS (creative: a moment) */
    {
        const int x = FLOOR(g->player.x), y = FLOOR(g->player.y), z = FLOOR(g->player.z);
        if (!shape_portal(world_get(&g->world, x, y, z)) && !shape_portal(world_get(&g->world, x, y + 1, z))) {
            g->portal_ms = 0;
        } else if (g->portal_ms >= 0 && !g->bag_open) {
            if (g->portal_ms == 0)
                game_note(g, "The portal draws you in");
            g->portal_ms += dt_ms;
            if (g->portal_ms >= (g->mode == MODE_CREATIVE ? 800 : PORTAL_MS))
                g->travelling = 2;
        }
    }
    gate_near(g);
    gate_update(g, dt_ms);
    brew_update(g, dt_ms);
    find_target(g);
    if (g->mode == MODE_SURVIVAL && !g->knocked_out)
        body(g, dt_ms);
    if (!g->knocked_out)
        dragon_update(g, dt_ms), blight_update(g, dt_ms), beacons_update(g, dt_ms), trials_update(g, dt_ms), mansion_update(g, dt_ms), wilds_update(g, dt_ms), foes(g, dt_ms), defenders(g);
    raid_update(g, dt_ms);
    temple_update(g, dt_ms), city_update(g, dt_ms);
    dragon_arrows(g, dt_ms), blight_arrows(g, dt_ms);
    arrows(g, dt_ms);
    falls_update(g, dt_ms);
    sparks(g, dt_ms);
    machines_update(g, dt_ms);
    if (g->hurt_ms > 0)
        g->hurt_ms -= dt_ms;
    if (g->note_ms > 0)
        g->note_ms -= dt_ms;
    village_name_note(g);

    int old = g->slot;
    if (move->hotbar_slot >= 1 && move->hotbar_slot <= HOTBAR_SLOTS)
        g->slot = move->hotbar_slot - 1;
    g->slot = (g->slot + move->hotbar_delta + HOTBAR_SLOTS) % HOTBAR_SLOTS;
    if (move->block_delta && g->mode == MODE_CREATIVE) {   /* any block or thing */
        int b = g->inv[g->slot].item;
        do
            b = (b + move->block_delta + I_END) % I_END;
        while (!item_valid(b));
        memset(&g->inv[g->slot], 0, sizeof g->inv[g->slot]);
        g->inv[g->slot].item = (Item)b, g->inv[g->slot].count = 1;
        old = -1;                       /* show the new name */
    }
    if (g->slot != old)
        g->name_ms = 1500, g->note_ms = 0;
    else if (g->name_ms > 0)
        g->name_ms -= dt_ms;

    if (g->knocked_out)                 /* a fall or the water just now */
        return;
    g->place_wait -= dt_ms;
    if (g->foe_at >= 0 && !g->foes.f[g->foe_at].alive)
        g->foe_at = -1;
    if (g->foe_at >= 0 && move->break_held)
        strike(g);
    if (move->break_held && !g->strike_ms && g->world.realm == REALM_END) {      /* a lurker's bolt struck down */
        const Camera c = game_camera(g);
        if (foes_swat(&g->foes, c.x, c.y, c.z, c.yaw, c.pitch, &g->chips))
            game_strike(g);
    }
    if (g->foe_at >= 0 && move->place_held && g->place_wait <= 0 && g->foes.f[g->foe_at].kind == F_TUSKER && game_held(g) == I_GOLD) {
        const Foe *f = &g->foes.f[g->foe_at];
        int item, n;
        if (foes_barter(&g->foes, g->foe_at, &item, &n)) {
            static char note[60];
            use_one(g);
            if (g->mode == MODE_SURVIVAL)
                drops_item(&g->drops, item, n, f->x, f->y + FIX_ONE, f->z);
            snprintf(note, sizeof note, "The Tusker gives you %d %s", n, item_name(item));
            game_note(g, note);
            deed_do(g, DEED_BARTER);
            hand_do(&g->hand, HAND_PUT);
        }
        g->place_wait = ACT_REPEAT_MS;
    }
    if (g->animal_at >= 0)
        act_on_animal(g, move);
    g->scare_held = g->animal_at >= 0 && move->break_held;
    swing(g, move);
    if (boats_struck(g, move) || carts_struck(g, move) || dragon_struck(g, move) || blight_struck(g, move)) {
        ;
    } else if (g->mode == MODE_SURVIVAL) {
        break_survival(g, move, dt_ms);
    } else {
        /* creative: holding break acts at once, then again every ACT_REPEAT_MS */
        g->break_wait = move->break_held ? g->break_wait - dt_ms : 0;
        Pick *t = &g->target;
        if (move->break_held && g->break_wait <= 0 && t->hit && t->y >= world_lowest(&g->world)) {
            const int block = world_thing(&g->world, t->x, t->y, t->z);
            empty_out(g, block, t->x, t->y, t->z);
            take_out(g, block, t->x, t->y, t->z);
            broken(g, block, t->x, t->y, t->z);
            water_opened(&g->water, &g->world, t->x, t->y, t->z);
            g->changes++;
            g->break_wait = ACT_REPEAT_MS;
            find_target(g);
        }
    }
    place(g, move, dt_ms);
    /* the hand, in the light where you stand */
    int light[3];
    const int ex = FLOOR(g->player.x), ey = FLOOR(g->player.y + P_EYE), ez = FLOOR(g->player.z);
    render_light_at(g->clock_off || fx_on(&g->fx, FX_NIGHT) ? RENDER_LIGHTS - 1 : day_light(g->day_ms, RENDER_LIGHTS), g->world.realm,
                    world_in_dark(&g->world, ex, ey, ez), light);
    if ((g->world.realm == REALM_SURFACE || g->world.realm == REALM_DEEPS) && !g->light.off)
        render_lamp_light(lamps_at(&g->lamps, &g->world, ex, ey, ez), world_in_dark(&g->world, ex, ey, ez), light);
    if (g->player.head_in_water)
        light[0] = light[0] * 5 / 8, light[1] = light[1] * 3 / 4;
    hand_update(&g->hand, &g->player, game_held(g), light, dt_ms);
    g->frame++;
}

static void append(char *buf, int *i, const char *s)
{
    while (*s)
        buf[(*i)++] = *s++;
    buf[*i] = 0;
}

/* the count in a slot's corner */
void game_draw_count(uint16_t *fb, int n, int x, int y)
{
    char num[12];
    const char *s = fmt_int(num, n);
    ui_text(fb, s, x + 18 - draw_text_width(s, 1), y + 10, UI_WHITE);
}

/* what Enter would do here */
static const char *hint(const Game *g)
{
    const Block b = g->target.hit ? world_get(&g->world, g->target.x, g->target.y, g->target.z) : B_AIR;
    return is_chest(b) ? "Enter: open the chest" : shape_hopper(b) ? "Enter: open the hopper" : shape_sign(b) ? "Enter: write on the sign"
         : shape_dispenser(b) ? shape_dropper(b) ? "Enter: open the dropper" : "Enter: open the dispenser"
         : b == B_WORKBENCH ? "Enter: make things" : b == B_FURNACE || b == B_FURNACE_LIT ? "Enter: use the furnace"
         : b == B_RUNE_TABLE ? "Enter: put a rune on what you hold" : shape_brewer(b) ? "Enter: brew potions" : shape_anvil(b) ? "Enter: mend and join things" : shape_compare(b) ? "Enter: compare, or take away"
         : b == S_VINE + 1 ? "Enter: pick the berries" : b == B_BELL ? "Enter: ring the bell"
         : shape_home(b) && !shape_bed(b) ? home_hint(g, b)
         : shape_bed(b) ? g->animals.night ? "Enter: sleep" : "Enter: wake here from now on" : 0;
}

/* how much of a thing's life is left, along the bottom of its slot */
void game_draw_wear(uint16_t *fb, const Slot *s, int x, int y)
{
    const int life = s->count ? item_life(s->item) : 0;
    if (s->count && s->enchant && !item_tagged(s->item))         /* a glint in the corner */
        draw_fill(fb, x + 15, y + 1, 1, 3, RGB(210, 150, 255)), draw_fill(fb, x + 14, y + 2, 3, 1, RGB(210, 150, 255));
    if (!life || !s->wear)
        return;
    const int left = 14 * (life - s->wear) / life, green = 255 * (life - s->wear) / life;
    draw_fill(fb, x + 2, y + 14, 14, 2, RGB(20, 20, 24));
    draw_fill(fb, x + 2, y + 14, left ? left : 1, 1, RGB(255 - green, green, 40));
}

/* The picture of a thing, 16 x 16: its icon, or its block drawn as in a slot (the last few kept). */
static const uint16_t *picture_of(int item)
{
    enum { KEPT = 16 };
    static struct { int item; uint16_t px[256]; } kept[KEPT];
    static uint16_t room[SCREEN_W * 16];
    const uint16_t *icon = item_icon(item);
    if (icon)
        return icon;
    int at = item % KEPT;
    for (int k = 0; k < KEPT && kept[at].item && kept[at].item != item; k++)
        at = (at + 1) % KEPT;
    if (kept[at].item != item) {
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                room[y * SCREEN_W + x] = ICON_KEY;
        draw_item(room, item, 0, 0);
        for (int i = 0; i < 256; i++)
            kept[at].px[i] = room[i / 16 * SCREEN_W + i % 16];
        kept[at].item = item;
    }
    return kept[at].px;
}

static void draw_kept(uint16_t *fb, const uint16_t *t, int x, int y)
{
    for (int ty = 0; ty < 16; ty++) {
        uint16_t *const row = fb + (y + ty) * SCREEN_W + x;
        for (int tx = 0; tx < 16; tx++, t++)
            if (*t != ICON_KEY)
                row[tx] = *t;
    }
}

/* a line at the top left on a darker strip; row: where, moved on to the next */
static void info_line(uint16_t *fb, const char *s, int *row)
{
    draw_dim(fb, 1, *row - 1, draw_text_width(s, 1) + 3, 9);
    draw_text(fb, s, 2, *row, 1, RGB(224, 224, 224));
    *row += 9;
}

/* Round the picture through a spyglass: its tube, dark, and a rim of brass. */
static void spy_rim(uint16_t *fb)
{
    for (int y = 0; y < SCREEN_H; y++) {
        uint16_t *const row = fb + y * SCREEN_W;
        const int dy = 2 * y + 1 - SCREEN_H;
        for (int x = 0; x < SCREEN_W / 2; x++) {
            const int dx = 2 * x + 1 - SCREEN_W, d = dx * dx + dy * dy;
            if (d < 228 * 228)
                break;
            const uint16_t c = d < 232 * 232 ? RGB(40, 28, 20) : d < 238 * 238 ? dy < 0 ? RGB(236, 176, 92) : RGB(176, 112, 52) : d < 242 * 242 ? RGB(108, 62, 30) : RGB(10, 9, 10);
            row[x] = row[SCREEN_W - 1 - x] = c;
        }
    }
}

static void draw_hud(Game *g, uint16_t *fb)
{
    if (g->hud_off)
        return;
    const uint16_t dark = RGB(0, 0, 0);
    /* crosshair: from outside, on the spot your eyes look at */
    int cx = SCREEN_W / 2, cy = SCREEN_H / 2, aim = 1;
    Camera c;
    if (game_view_camera(g, &c)) {
        const Camera e = game_camera(g);
        fix fx, fy, fz;
        camera_forward(&e, &fx, &fy, &fz);
        aim = g->view != CAM_FRONT && render_spot(&c, e.x + fmul(fx, g->aim), e.y + fmul(fy, g->aim),
                                                  e.z + fmul(fz, g->aim), &cx, &cy);
        aim = aim && cx > 16 && cx < SCREEN_W - 17 && cy > 16 && cy < SCREEN_H - 17;
    } else {
        if (g->spying)
            spy_rim(fb), aim = 0;
        else
            hand_draw(fb, &g->hand);
    }
    map_hud(g, fb);
    brew_hud(g, fb);
    if (aim)                             /* the view turned inside out, so it shows on anything */
        for (int k = -4; k <= 4; k++)
            for (int up = 0; up < 2; up++) {
                uint16_t *const p = &fb[(up ? cy + k : cy) * SCREEN_W + (up ? cx : cx + k)];
                if (up && !k)
                    continue;
                const int g6 = *p >> 5 & 63;
                *p = g6 > 22 && g6 < 42 ? RGB(255, 255, 255) : (uint16_t)~*p;     /* (grey turned round is grey) */
            }

    /* a bow, how far it is drawn */
    if (aim && g->draw_ms) {
        draw_fill(fb, cx - 9, cy + 9, 18, 4, dark);
        draw_fill(fb, cx - 8, cy + 10, 16 * g->draw_ms / DRAW_MS, 2, g->draw_ms < DRAW_MS ? RGB(236, 236, 236) : RGB(128, 255, 32));
    }
    /* the creature you are fighting: its name and what health it has left */
    const char *raid = 0;
    int full = 0;
    const int down = raid_bar(g, &raid, &full) ? 19 : 0;      /* what you fight comes under the raid's bar */
    if (down) {
        const int w = 182, x = (SCREEN_W - w) / 2, left = (w * full + 255) >> 8;
        ui_centred(fb, raid, SCREEN_W / 2, 3, UI_WHITE);
        draw_fill(fb, x, 13, w, 5, RGB(72, 10, 10)), draw_fill(fb, x + 1, 14, w - 2, 1, RGB(104, 20, 20));
        if (left)
            draw_fill(fb, x, 13, left, 5, RGB(214, 46, 36)), draw_fill(fb, x, 14, left, 1, RGB(255, 128, 110));
        for (int k = 1; k < 10; k++)
            draw_fill(fb, x + k * w / 10, 13, 1, 5, RGB(48, 6, 6));
    }
    const int blight = blight_here(g), dragon = !blight && dragon_here(g) && !(g->foe_ms > 0 && g->foe_of);
    if ((g->foe_ms > 0 && g->foe_of) || dragon || blight) {
        const char *s = foe_name(blight ? F_BLIGHT : dragon ? F_DRAGON : g->foe_kind);
        const int w = 182, x = (SCREEN_W - w) / 2, left = blight ? (w * g->blight.hp + BLIGHT_HP - 1) / BLIGHT_HP : dragon ? (w * g->dragon.hp + DRAGON_HP - 1) / DRAGON_HP : w * (g->foe_hp > 0 ? g->foe_hp : 0) / g->foe_of;
        ui_centred(fb, s, SCREEN_W / 2, down + 3, UI_WHITE);
        draw_fill(fb, x, down + 13, w, 5, RGB(76, 0, 8)), draw_fill(fb, x + 1, down + 14, w - 2, 1, RGB(110, 8, 20));
        if (left)
            draw_fill(fb, x, down + 13, left, 5, RGB(200, 10, 40)), draw_fill(fb, x, down + 14, left, 1, RGB(255, 90, 110));
        for (int k = 1; k < 10; k++)                  /* in ten parts */
            draw_fill(fb, x + k * w / 10, down + 13, 1, 5, RGB(50, 0, 6));
    }

    /* hotbar, hearts and air */
    const int n = HOTBAR_SLOTS, x0 = (SCREEN_W - n * UI_BAR_CELL - 2) / 2, y0 = SCREEN_H - UI_BAR_CELL - 2;
    ui_hotbar(fb, x0, y0, n);
    for (int i = 0; i < n; i++) {
        const int x = x0 + 2 + i * UI_BAR_CELL;
        if (g->inv[i].count) {
            draw_kept(fb, picture_of(g->inv[i].item), x + 1, y0 + 3);
            if (g->mode == MODE_SURVIVAL && g->inv[i].count > 1)
                game_draw_count(fb, g->inv[i].count, x, y0 + 2);
            game_draw_wear(fb, &g->inv[i], x, y0 + 2);
        }
    }
    ui_hotbar_pick(fb, x0, y0, g->slot);
    if (g->mode == MODE_SURVIVAL) {
        /* experience, over the hotbar; hearts left, food right; armour and air over them */
        int into, of;
        const int level = xp_level(g->xp, &into, &of);
        draw_fill(fb, x0, y0 - 7, 182, 5, RGB(0, 0, 0)), draw_fill(fb, x0 + 1, y0 - 6, 180, 3, RGB(48, 60, 36));
        const Animal *const horse = g->horse.riding >= 0 ? &g->animals.a[g->horse.riding] : 0;
        if (horse && horse->saddle)                   /* riding: how far it has gathered for a jump */
            draw_fill(fb, x0 + 1, y0 - 6, 180 * g->horse.gather_ms / GATHER_MS, 3, g->horse.gather_ms == GATHER_MS ? RGB(255, 214, 90) : RGB(90, 170, 240));
        else if (into)
            draw_fill(fb, x0 + 1, y0 - 6, 180 * into / of, 3, RGB(128, 255, 32)),
            draw_fill(fb, x0 + 1, y0 - 4, 180 * into / of, 1, RGB(80, 180, 20));
        for (int k = 1; k < 18; k++)                  /* in eighteen parts */
            draw_fill(fb, x0 + k * 182 / 18, y0 - 6, 1, 3, RGB(20, 40, 10));
        if (horse)                                    /* (and its health where your food is) */
            ui_hearts(fb, x0 + 101, y0 - 17, (horse->hp * 20 + horse->whole - 1) / horse->whole, HEARTS_MOUNT);
        else
            ui_row(fb, x0 + 101, y0 - 17, g->food, ROW_FOOD);
        int points = 0;
        for (int i = 0; i < ARMOUR_SLOTS; i++)
            points += g->worn[i].count ? item_armour(g->worn[i].item) : 0;
        if (points)
            ui_row(fb, x0, y0 - 27, points, ROW_ARMOUR);
        ui_hearts(fb, x0, y0 - 17, g->health,
                  g->hurt_ms > 0 ? HEARTS_HURT : fx_on(&g->fx, FX_BLIGHT) ? HEARTS_WITHERED : fx_on(&g->fx, FX_POISON) ? HEARTS_BREWED : g->player.chill_ms ? HEARTS_CHILLED : HEARTS);
        if (g->air_ms < AIR_MS)
            ui_hearts(fb, x0 + 101, y0 - 27, (g->air_ms * 20 + AIR_MS - 1) / AIR_MS, BUBBLES);
        if (level) {                                  /* its number, over the bar */
            char lv[12];
            const char *l = fmt_int(lv, level);
            const int lx = (SCREEN_W - draw_text_width(l, 1)) / 2, ly = y0 - 13;
            for (int k = 0; k < 4; k++)
                draw_text(fb, l, lx + (k == 0) - (k == 1), ly + (k == 2) - (k == 3), 1, dark);
            draw_text(fb, l, lx, ly, 1, RGB(128, 255, 32));
        }
    }
    /* the sign you look at, near enough to read */
    if (g->target.hit && shape_sign(world_get(&g->world, g->target.x, g->target.y, g->target.z))) {
        const int i = signs_find(&g->signs, g->world.realm, g->target.x, g->target.y, g->target.z);
        if (i >= 0)
            sign_board(fb, &g->signs.all[i], -1, SCREEN_W / 2, 34);
    }
    const char *line = g->note_ms > 0 && g->note ? g->note
                     : g->name_ms > 0 ? item_name(game_held(g))
                     : hint(g);
    if (line && *line)
        ui_centred(fb, line, SCREEN_W / 2, y0 - (g->mode == MODE_SURVIVAL ? 38 : 18), g->note_ms > 0 ? RGB(255, 236, 190) : UI_WHITE);

    /* frame rate, and position when asked: each line on a grey strip */
    char buf[48], num[12];
    int row = (g->foe_ms > 0 && g->foe_of ? 21 : 2) + down;    /* (under the bar of what you fight) */
    if (g->fps > 0) {
        int i = 0;
        append(buf, &i, fmt_int(num, g->fps));
        append(buf, &i, " fps");
        info_line(fb, buf, &row);
    }
    if (g->show_info) {
        static const char *const WAY[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
        /* (counted from the surface's lowest layer on down) */
        const int vals[3] = {FLOOR(g->player.x), FLOOR(g->player.y) - (g->world.realm == REALM_DEEPS ? DEEP_UP : 0), FLOOR(g->player.z)};
        const int turn = g->player.yaw * 360 / ANGLE_STEPS;
        int i = 0;
        for (int k = 0; k < 3; k++) {
            append(buf, &i, k ? " / " : "XYZ: ");
            append(buf, &i, fmt_int(num, vals[k]));
        }
        info_line(fb, buf, &row);
        i = 0;
        append(buf, &i, "Facing: "), append(buf, &i, WAY[(turn + 22) / 45 & 7]);
        append(buf, &i, " ("), append(buf, &i, fmt_int(num, turn)), append(buf, &i, ")");
        info_line(fb, buf, &row);
    }
    deeds_hud(g, fb);
    /* the rift opening: a violet edge that grows */
    if (g->rift_ms > 0) {
        const int t = 2 + g->rift_ms * 14 / RIFT_MS;
        const uint16_t v = RGB(150, 110, 240);
        draw_fill(fb, 0, 0, SCREEN_W, t, v), draw_fill(fb, 0, SCREEN_H - t, SCREEN_W, t, v);
        draw_fill(fb, 0, 0, t, SCREEN_H, v), draw_fill(fb, SCREEN_W - t, 0, t, SCREEN_H, v);
    }
    /* hurt: a red edge for a moment, broad on the side the blow came from (the camera in
     * front of you sees it the other way round) */
    if (g->hurt_ms > 0) {
        const uint16_t red = RGB(200, 40, 40);
        draw_fill(fb, 0, 0, SCREEN_W, 3, red), draw_fill(fb, 0, SCREEN_H - 3, SCREEN_W, 3, red);
        draw_fill(fb, 0, 0, 3, SCREEN_H, red), draw_fill(fb, SCREEN_W - 3, 0, 3, SCREEN_H, red);
        const int from = !g->hurt_from ? FROM_NOWHERE
                       : g->view == CAM_FRONT ? (g->hurt_from + 1) % 4 + 1 : g->hurt_from;
        if (from == FROM_FRONT)
            draw_fill(fb, 0, 0, SCREEN_W, 10, red);
        else if (from == FROM_BEHIND)
            draw_fill(fb, 0, SCREEN_H - 10, SCREEN_W, 10, red);
        else if (from)
            draw_fill(fb, from == FROM_LEFT ? 0 : SCREEN_W - 10, 0, 10, SCREEN_H, red);
    }
}

static void draw_knocked_out(const Game *g, uint16_t *fb)
{
    char by[48];
    if (g->hurt_by >= HURT_BEAST)
        snprintf(by, sizeof by, "A %s got you", animal_name(g->hurt_by - HURT_BEAST));
    else if (g->hurt_by >= HURT_FOE)
        snprintf(by, sizeof by, "A %s got you", foe_name(g->hurt_by - HURT_FOE));
    else
        snprintf(by, sizeof by, "%s", g->hurt_by == HURT_AIR ? "You ran out of air" : g->hurt_by == HURT_HUNGER ? "You had nothing to eat"
                 : g->hurt_by == HURT_LAVA ? "You fell in the lava" : g->hurt_by == HURT_FIRE ? "You burned up"
                 : g->hurt_by == HURT_BOLT ? "Lightning struck you" : g->hurt_by == HURT_BLAST ? "You were too near the blast" : g->hurt_by == HURT_BLOCK ? "A block fell on you" : g->hurt_by == HURT_VOID ? "You fell into the void"
                 : g->hurt_by == HURT_POISON ? "The poison got you" : g->hurt_by == HURT_MAGIC ? "A potion was your end" : g->hurt_by == HURT_BLIGHT ? "The blight got you" : "You fell too far");
    /* the view, red: a third of it, more red further down */
    for (int y = 0; y < SCREEN_H; y++) {
        const uint16_t red = (uint16_t)((7 + y * 7 / SCREEN_H) << 11);
        for (uint16_t *p = fb + y * SCREEN_W, *const end = p + SCREEN_W; p < end; p++)
            *p = (uint16_t)((*p >> 2 & 0x39E7) + (*p >> 3 & 0x18E3) + red);
    }
    const char *const title = "You Died!";
    draw_text_shadow(fb, title, (SCREEN_W - draw_text_width(title, 2)) / 2, 58, 2, UI_WHITE, DRAW_SHADE(UI_WHITE));
    ui_centred(fb, by, SCREEN_W / 2, 86, UI_WHITE);
    ui_centred(fb, g->has_bed ? "You wake up by your bed," : "You wake up where the world started,", SCREEN_W / 2, 102, UI_GREY);
    ui_centred(fb, g->drops_all ? "and your things lie where you fell." : "with everything still in your bag.", SCREEN_W / 2, 112, UI_GREY);
    ui_button(fb, 60, 132, 200, 20, "Enter: Wake Up", 1);
    ui_button(fb, 60, 156, 200, 20, "Esc: Save and Quit", 0);
}

/* Can animal i be on the screen? A ball 2 blocks round it, its heart too; a squid or a fish only
 * with your eyes under water as well: from above the water hides it. */
static int animal_shows(const Game *g, const Camera *c, int i)
{
    const Animal *a = &g->animals.a[i];
    return a->alive && ((a->kind != A_SQUID && !animal_fish(a->kind)) || world_get(&g->world, FLOOR(c->x), FLOOR(c->y), FLOOR(c->z)) == B_WATER) &&
           render_ball_seen(c, a->x, a->y + a->rise + FIX_ONE, a->z, FIX(2));
}

/* All that is drawn as boxes: the animals, the chips in the air, and you from outside. */
#define GAME_BOXES (ANIMALS_MAX * ANIMAL_BOXES + FOES_BOXES + ARROWS_MAX + ARROW_BOXES - 1 + CHIPS_MAX + YOU_BOXES + BOATS_BOXES + CARTS_BOXES + FISH_BOXES + DRAGON_BOXES + BLIGHT_BOXES + CHARGES + HORSE_BOXES + YOU_BOXES)
static int game_boxes(const Game *g, const Camera *eye, int out_of_you, RBox *out)
{
    const Camera *outside = out_of_you ? eye : 0;
    unsigned skip = 0;                  /* (yours can be anywhere: only those in view are built) */
    for (int i = 0; i < ANIMALS_MAX; i++)
        if (g->animals.a[i].rides || g->animals.a[i].ridden || (g->animals.a[i].perch && !outside) || !animal_shows(g, eye, i))
            skip |= 1u << i;
    int n = animals_boxes_but(&g->animals, skip, out, ANIMALS_MAX * ANIMAL_BOXES);
    n += foes_boxes(&g->foes, ANIMALS_MAX + 1, out + n, FOES_BOXES);
    n += dragon_boxes(g, eye, out + n, DRAGON_BOXES);
    n += blight_boxes(g, eye, out + n, BLIGHT_BOXES);
    n += trials_boxes(g, out + n, CHARGES);
    n += arrows_boxes(&g->arrows, out + n, ARROWS_MAX + ARROW_BOXES - 1);
    n += chips_boxes(&g->chips, out + n, CHIPS_MAX);
    n += boats_boxes(g, eye, out + n, BOATS_BOXES);
    n += carts_boxes(g, eye, out + n, GAME_BOXES - 2 * YOU_BOXES - FISH_BOXES - HORSE_BOXES - n);
    n += fish_boxes(g, eye, outside != 0, out + n, FISH_BOXES);
    n += horse_boxes(g, eye, outside != 0, out + n, HORSE_BOXES + YOU_BOXES);
    if (g->horse.riding >= 0)
        return n;
    if (g->carts.riding >= 0)
        n += carts_yours(g, eye, outside != 0, out + n, YOU_BOXES + CART_BOXES);
    else if (outside || g->boats.riding >= 0)
        n += boats_yours(g, eye, outside != 0, out + n, YOU_BOXES + BOAT_BOXES);
    return n;
}

/* What lies on the ground, bobbing. */
static int game_sprites(const Game *g, RSprite *out)
{
    int n = 0;
    for (int i = 0; i < DROPS_MAX; i++) {
        const Drop *d = &g->drops.d[i];
        if (!d->alive || d->realm != g->world.realm)
            continue;
        const int step = d->still ? (d->age_ms / 200 + i * 3) % 10 : 0;       /* (a few steps a second) */
        RSprite *s = &out[n++];
        s->x = d->x, s->z = d->z;
        s->size = d->s.count ? FIX_FRAC(38, 100) : FIX_FRAC(d->xp > 10 ? 40 : 26, 100);
        s->y = d->y + s->size / 2 + FIX_ONE / 64 + FIX_FRAC(step < 5 ? step : 10 - step, 50);
        s->px = d->s.count ? picture_of(d->s.item) : SPRITE_PIXELS[SPR_ORB];
        s->glow = !d->s.count;
    }
    n += gate_sprites(g, out + n);
    return n + brew_sprites(g, out + n);
}

/* How cracked the block being broken looks: 1 .. CRACK_STAGES, 0 none. */
static int crack_stage(const Game *g)
{
    if (g->mode != MODE_SURVIVAL || g->break_at < 0 || g->break_need <= 0 || !g->target.hit)
        return 0;
    const int at = 1 + g->break_done * CRACK_STAGES / g->break_need;
    return at > CRACK_STAGES ? CRACK_STAGES : at;
}

/* the boxes in the picture (31 KB: also to see whether they have changed; they are drawn from here) */
static RBox boxes[GAME_BOXES];

static int waves_ms(const Game *g) { return g->clock_off ? -1 : (int)g->day_ms; }

void game_picture_keys(const Game *g, int scale, uint32_t key[GAME_KEYS])
{
    uint32_t h;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    /* the camera, the detail and the block aimed at */
    h = 2166136261u;
    Camera c;
    const int outside = game_view_camera(g, &c);
    MIX(c.x), MIX(c.y), MIX(c.z), MIX(c.yaw), MIX(c.pitch), MIX(scale), MIX(c.zoom);
    MIX(g->target.hit), MIX(g->target.x), MIX(g->target.y), MIX(g->target.z);
    key[KEY_CAMERA] = h;
    /* the world in view: blocks, and the day in fast motion */
    h = 2166136261u;
    MIX(g->clock_off), MIX(g->skip_ms);
    MIX(g->changes), MIX(g->stir), MIX(g->world.shapes_made), MIX(g->world.realm);
    key[KEY_WORLD] = h;
    h = 2166136261u;
    /* the animals that could be on the screen (a ball 2 blocks round each, its heart too) */
    int seen[ANIMALS_MAX + FOES_MAX];
    for (int i = 0; i < ANIMALS_MAX; i++)
        seen[i] = animal_shows(g, &c, i);
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *f = &g->foes.f[i];
        seen[ANIMALS_MAX + i] = f->alive && render_ball_seen(&c, f->x, f->y + f->rise + FIX_ONE, f->z, f->kind == F_DRIFTER ? FIX(4) : FIX(2));
    }
    const int nb = game_boxes(g, &c, outside, boxes);
    for (int i = 0; i < nb; i++) {
        const RBox *b = &boxes[i];
        if (b->group && b->group <= ANIMALS_MAX + FOES_MAX && !seen[b->group - 1])
            continue;
        MIX(b->x), MIX(b->y), MIX(b->z), MIX((uint32_t)b->yaw | (uint32_t)b->tilt << 16), MIX((uint32_t)b->hx | (uint32_t)b->hy << 16);
        MIX(b->r | b->g << 8 | b->b << 16 | (uint32_t)b->tint << 24);
    }
    MIX(crack_stage(g));                /* (drawn with the boxes) */
    static RFall falls[FALLS_MAX];
    const int nf = falls_shown(&g->falls, falls);
    for (int i = 0; i < nf; i++)
        if (render_ball_seen(&c, falls[i].x + FIX_ONE / 2, falls[i].y + FIX_ONE / 2, falls[i].z + FIX_ONE / 2, FIX_ONE))
            MIX(falls[i].x), MIX(falls[i].y), MIX(falls[i].z), MIX(falls[i].b | falls[i].lit << 16);
    static RSprite sprites[DROPS_MAX + GATE_SPRITES + FLASKS];
    const int ns = game_sprites(g, sprites);
    for (int i = 0; i < ns; i++)
        if (render_ball_seen(&c, sprites[i].x, sprites[i].y, sprites[i].z, FIX_ONE / 2))
            MIX(sprites[i].x), MIX(sprites[i].y), MIX(sprites[i].z), MIX((uint32_t)(uintptr_t)sprites[i].px);
    if (weather_shows(&g->weather, &g->world, c.x, c.y, c.z))
        MIX(g->weather.ms / 66 + 1);    /* (the drops move 15 times a second) */
    MIX(storm_key(&g->storm)), MIX(storm_night_key(g));
    if (g->motes.n)
        MIX(motes_key(&((Game *)(uintptr_t)g)->motes, &c));
    key[KEY_ANIMALS] = h;
    /* slow things: the sun, moon and stars (their angle only when the last picture showed
     * one: it steps every 0.17 s), chunks and far land being made */
    h = 2166136261u;
    MIX(render_sky_shown ? day_sun(g->day_ms) : -1), MIX(g->days & 7), MIX(g->weather.level < 128), MIX(g->storm.bow_ms > 0 ? 1 + clampi(g->storm.bow_ms / 1000, 0, 8) + clampi((BOW_MS - g->storm.bow_ms) / 1000, 0, 8) : 0);
    MIX(g->world.chunks_made), MIX(g->far.made), MIX(render_far_behind);
    MIX(g->light.changed), MIX(shade_now(g)), MIX(g->lamps.changed);
    if (g->beacons.n) {
        RBeam beams[BEAMS_MOST];
        const int lit = beacons_shown(g, c.x, c.z, beams, BEAMS_MOST);
        for (int i = 0; i < lit; i++)
            MIX(beams[i].x), MIX(beams[i].y), MIX(beams[i].z), MIX(beams[i].r << 8 | beams[i].b);
    }
    key[KEY_SLOW] = h;
    /* the HUD (not the frame rate: a picture standing still keeps the number it was drawn
     * with, or it would be drawn again every second) */
    h = 2166136261u;
    MIX(g->mode), MIX(g->slot), MIX(g->health), MIX(g->air_ms < AIR_MS ? g->air_ms * 20 / AIR_MS : -1);
    for (int i = 0; i < HOTBAR_SLOTS; i++)
        MIX(g->inv[i].item), MIX(g->inv[i].count), MIX(g->inv[i].wear), MIX(g->inv[i].enchant);
    for (int i = 0; i < WORN_SLOTS; i++)
        MIX(g->worn[i].item);
    MIX(g->food), MIX(g->xp), MIX(horse_hud_key(g));
    MIX(g->note_ms > 0 ? (uint32_t)(uintptr_t)g->note : 0), MIX(g->name_ms > 0);
    MIX(g->show_info), MIX(g->rift_ms), MIX(g->hurt_ms > 0 ? 1 + g->hurt_from : 0);
    MIX(g->player.chill_ms ? 1 + g->chill_by : 0), MIX(g->hud_off);
    MIX(g->foe_ms > 0 ? 1 + g->foe_kind + g->foe_hp * 16 : 0), MIX(dragon_here(g) ? 1 + g->dragon.hp : 0), MIX(blight_here(g) ? 1 + g->blight.hp : 0);
    const char *raid;
    int full = 0;
    MIX(raid_bar(g, &raid, &full) ? 1 + g->raid.on + g->raid.wave * 8 + full * 64 : 0);
    MIX(g->draw_ms), MIX(map_hud_key(g)), MIX(brew_hud_key(g)), MIX(fx_on(&g->fx, FX_POISON) | fx_on(&g->fx, FX_BLIGHT) << 1), MIX(deeds_hud_key(g));
    MIX(g->break_at), MIX(g->break_done), MIX(g->break_need), MIX(g->spying > 0), MIX(outside ? (uint32_t)g->aim : hand_key(&g->hand));
    key[KEY_HUD] = h;
    /* the daylight, once the tables are all built for it (game_light_idle) */
    key[KEY_LIGHT] = (uint32_t)render_light_shown();
    render_set_waves(waves_ms(g));
    key[KEY_LIVE] = render_live_key();
#undef MIX
}

uint32_t game_picture_key(const Game *g, int scale)
{
    uint32_t key[GAME_KEYS], h = 2166136261u;
    game_picture_keys(g, scale, key);
    for (int i = 0; i < GAME_KEYS; i++)
        h = (h ^ key[i]) * 16777619u;
    return h;
}

static void set_day(const Game *g)
{
    render_set_storm(g->weather.level + g->storm.level / 2);
    render_set_bow(g->storm.bow_ms > 0 ? clampi(BOW_MS - g->storm.bow_ms < g->storm.bow_ms ? BOW_MS - g->storm.bow_ms : g->storm.bow_ms, 0, 8000) / 1000 : 0);
    render_set_moon((int)(g->days & 7));
    render_set_sight(fx_on(&g->fx, FX_NIGHT));
    render_set_dark(g->dark);
    if (g->clock_off)
        render_set_day(RENDER_LIGHTS - 1, 0, 0);
    else if (fx_on(&g->fx, FX_NIGHT))
        render_set_day(RENDER_LIGHTS - 1, day_sun(g->day_ms), g->weather.level < 128);
    else
        render_set_day(day_light(g->day_ms, RENDER_LIGHTS), day_sun(g->day_ms), g->weather.level < 128);
}

/* rain or snow over the finished view, and the particles */
static void draw_weather(Game *g, uint16_t *fb, const Camera *c)
{
    const int light = g->clock_off ? 256 : fx_on(&g->fx, FX_NIGHT) ? 256 : day_light(g->day_ms, 257);
    if (!g->player.head_in_water)
        storm_night_draw(g, fb, c);
    motes_draw(&g->motes, fb, &g->world, c, g->world.realm == REALM_SURFACE || g->world.realm == REALM_DEEPS ? &g->lamps : 0, light, g->player.head_in_water);
    if (g->weather.level && !g->player.head_in_water)
        weather_draw(&g->weather, fb, &g->world, c, g->clock_off ? 256 : day_light(g->day_ms, 257));
    if (g->storm.bolt_ms && !g->player.head_in_water)
        storm_draw(&g->storm, fb, &g->world, c, weather_shows(&g->weather, &g->world, c->x, c->y, c->z));
}

void game_light_idle(const Game *g)
{
    set_day(g);
    render_day_idle(4);                 /* (up to about 15 ms on the calculator) */
}

/* The camera, the day, the boxes and the far land for drawing the view; returns the block
 * to highlight (WIDX) or -1. */
static int32_t view_setup(Game *g, Camera *c)
{
    const int outside = game_view_camera(g, c);
    set_day(g);
    render_set_waves(waves_ms(g));
    render_set_wind(waves_ms(g), g->world.realm == REALM_SURFACE ? g->weather.level : 0);
    render_set_boxes(boxes, game_boxes(g, c, outside, boxes));
    static RSprite sprites[DROPS_MAX + GATE_SPRITES + FLASKS];
    render_set_sprites(sprites, game_sprites(g, sprites));
    static RFall falls[FALLS_MAX];
    render_set_falls(falls, falls_shown(&g->falls, falls));
    RBeam beams[BEAMS_MOST];
    const int lit = beacons_shown(g, c->x, c->z, beams, BEAMS_MOST);
    for (int i = 0; i < lit; i++)
        beams[i].turn = waves_ms(g) < 0 ? 0 : waves_ms(g) / 4;
    render_set_beams(beams, lit);
    render_set_crack(g->target.x, g->target.y, g->target.z, crack_stage(g));
    render_set_light(&g->light, shade_now(g));
    render_set_lamps((g->world.realm == REALM_SURFACE || g->world.realm == REALM_DEEPS) && !g->light.off ? &g->lamps : 0);
    render_set_far(g->world.realm == REALM_SURFACE && g->far.on && g->far.seed == g->world.seed ? &g->far : 0);
    return g->target.hit && !g->knocked_out
         ? (int32_t)WIDX(g->target.x, g->target.y, g->target.z) : -1;
}

int game_bag_still(const Game *g)
{
    if (g->map_open && !g->knocked_out)
        return g->map_drawn && g->map_shown == map_key(g);
    return g->bag_open && !g->knocked_out && g->bag_drawn && g->bag_shown == bag_key(g);
}

void game_draw(Game *g, uint16_t *fb, int scale)
{
    if (!g->ending && game_bag_still(g))
        return;
    if (g->ending) {
        ending_draw(g, fb);
        g->map_drawn = g->bag_drawn = 0;
        return;
    }
    const int beacon = g->map_open == MAP_BEACON;
    if (g->map_open && !beacon && !g->knocked_out) {
        g->map_drawn = map_draw(g, fb);
        if (g->map_drawn)
            g->map_shown = map_key(g);
        g->bag_drawn = 0;
        return;
    }
    g->map_drawn = 0;
    if ((g->bag_open || beacon) && !g->knocked_out) {
        /* the view once, dimmed and kept, and the Tab screen over it; after that only that, when
         * something in it changes */
        static uint16_t under_bag[SCREEN_W * SCREEN_H];
        if (!g->bag_drawn) {
            Camera c;
            view_setup(g, &c);
            render_world(fb, &g->world, &c, scale, -1);
            draw_dim(fb, 0, 0, SCREEN_W, SCREEN_H), draw_dim(fb, 0, 0, SCREEN_W, SCREEN_H);
            memcpy(under_bag, fb, sizeof under_bag);
        } else {
            memcpy(fb, under_bag, sizeof under_bag);
        }
        if (beacon)
            beacon_draw(g, fb), g->map_drawn = 1, g->map_shown = map_key(g);
        else
            bag_draw(g, fb);
        g->bag_drawn = 1, g->bag_shown = bag_key(g);
        return;
    }
    g->bag_drawn = 0;
    if (g->knocked_out && g->out_drawn)
        return;                         /* still on screen: it cost 114 ms a frame redrawn */
    if (g->sleep_ms > 0) {
        draw_fill(fb, 0, 0, SCREEN_W, SCREEN_H, RGB(8, 10, 22));
        ui_centred(fb, "Sleeping...", SCREEN_W / 2, 104, UI_WHITE);
        ui_centred(fb, "The night goes by", SCREEN_W / 2, 122, UI_GREY);
        return;
    }
    if (g->travelling) {                /* shown while the other realm is made */
        const int ember = g->travelling == 2, gate = g->travelling == 3;
        ui_dirt(fb, 0, SCREEN_H, 4);
        ui_centred(fb, gate ? g->world.realm == REALM_END ? abs(FLOOR(g->player.x)) < 8 && abs(FLOOR(g->player.z)) < 8 ? "Home" : "Across the void" : "To the World's End" : g->world.realm != REALM_SURFACE ? "Back to the surface" : ember ? "Into the Ember" : "Into the Netherglow", SCREEN_W / 2, 100, UI_WHITE);
        ui_centred(fb, gate ? "Through the gate..." : ember ? "Through the portal..." : "Through the rift...", SCREEN_W / 2, 122, ember ? RGB(200, 130, 240) : RGB(140, 220, 210));
        return;
    }
    Camera c;
    const int32_t target = view_setup(g, &c);
    render_world(fb, &g->world, &c, scale, target);
    draw_weather(g, fb, &c);
    if (g->knocked_out) {
        draw_knocked_out(g, fb);
        g->out_drawn = 1;
    }
    else
        draw_hud(g, fb);
}

void game_draw_plain(Game *g, uint16_t *fb, int scale)
{
    g->hud_off = 1;
    game_draw(g, fb, scale);
    g->hud_off = 0;
}

int game_draw_sharp(Game *g, uint16_t *fb, int part, int parts)
{
    Camera c;
    const int32_t target = view_setup(g, &c);
    render_boxes_later = 1;
    render_world_part(fb, &g->world, &c, 1, target, part, parts);
    render_boxes_later = 0;
    return part == parts - 1 && render_boxes_left;
}

void game_draw_over(Game *g, uint16_t *fb, uint16_t *sharp, int no_animals)
{
    Camera c;
    render_set_waves(waves_ms(g));
    render_live_beat(sharp);
    memcpy(fb, sharp, SCREEN_W * SCREEN_H * sizeof *fb);
    if (no_animals) {
        view_setup(g, &c);
        render_boxes_over(fb, &g->world, &c);
    } else {
        game_view_camera(g, &c);
    }
    draw_weather(g, fb, &c);
    draw_hud(g, fb);
}
