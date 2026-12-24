#include "game.h"
#include "bag.h"
#include "draw.h"
#include "worldgen.h"
#include "village.h"
#include "assets.h"
#include "save.h"
#include "items.h"
#include "ui.h"
#include "gait.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ACT_REPEAT_MS 250
#define FALL_SAFE FIX(3)          /* falls up to 3 blocks don't hurt; 1 point a block after */
#define CALM_MS 6000              /* not hurt for this long: health starts coming back */
#define REGEN_MS 3000             /* then a point every 3 s */
#define DROWN_MS 1000             /* out of air: a point every second */
#define HURT_FLASH_MS 300
#define SAFE_MS 600               /* after a creature's blow none other counts */
#define STRIKE_MS 420
#define FOE_SHOWN_MS 3000
#define FOE_DOWN_MS 700           /* its emptied bar, once it has fallen */

static void game_reset(Game *g, int mode)
{
    static const uint8_t start[HOTBAR_SLOTS] = {B_STONE, B_COBBLE, B_BRICKS, B_PLANKS,
                                                B_LOG,   B_DIRT,   B_GRASS,  B_SAND};
    g->mode = mode;
    for (int i = 0; i < BAG_SLOTS; i++)
        g->inv[i].item = g->inv[i].count = 0;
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
    g->calm_ms = g->drown_ms = g->regen_ms = 0;
    g->hurt_ms = g->hurt_from = g->hurt_by = g->chill_by = g->hud_off = 0;
    g->night_was = 1;                   /* (nothing is said of a night you load into) */
    g->knocked_out = g->out_drawn = 0;
    g->bag_open = 0, g->bag_cur = 0, g->bag_held = -1, g->bag_drawn = 0;
    memset(g->grid, 0, sizeof g->grid);
    g->skip_ms = 0;
    g->chest = -1, g->chest_new = g->chest_moved = 0;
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
    foes_reset(&g->foes, 0xF0E5);
    g->peaceful = 0, g->foe_at = -1, g->strike_ms = g->safe_ms = g->foe_ms = 0;
    chips_reset(&g->chips);
    g->clock_off = 0;
}

/* A world from before there were villages: none comes where its player was at work. */
static int keep_old_land(Game *g, const SaveInfo *s)
{
    const World *w = &g->world;
    const int hollow = w->realm == REALM_HOLLOW, n = hollow ? w->n_other : w->n_edits;
    const ChunkEdits *e = hollow ? w->other : w->edits;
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
    if (world_alloc(&g->world))
        return -2;
    memset(&g->chests, 0, sizeof g->chests);
    worldgen_free_land();
    worldgen_set_land(s.land);          /* the land it was made with */
    if (s.realm == REALM_HOLLOW)
        world_swap_realm(&g->world);    /* the Hollow's changes are the ones in use */
    if (save_put_changes(&g->world, buf, len) || save_put_chests(&g->chests, buf, len) ||
        (s.version < 3 && keep_old_land(g, &s))) {
        game_free(g);
        return -2;
    }
    worldgen_at(&g->world, s.seed, FLOOR(s.x), FLOOR(s.z));
    far_reset(&g->far, s.seed);
    game_reset(g, s.mode);
    for (int i = 0; i < BAG_SLOTS; i++)
        g->inv[i] = s.inv[i];
    g->slot = s.slot;
    g->health = s.health;
    g->peaceful = s.peaceful;
    g->spawn_x = s.spawn_x, g->spawn_y = s.spawn_y, g->spawn_z = s.spawn_z;
    player_place(&g->player, &g->world, s.x, s.y, s.z);
    g->player.yaw = s.yaw;
    g->player.pitch = s.pitch;
    g->day_ms = s.day_ms;
    g->has_ring = s.has_ring, g->ring_x = s.ring_x, g->ring_y = s.ring_y, g->ring_z = s.ring_z;
    hand_reset(&g->hand, &g->player, game_held(g));
    you_reset(&g->you, &g->player);
    g->rift_armed = 0;                  /* loaded standing in a ring: step out first */
    render_set_realm(g->world.realm);
    render_set_day(day_light(g->day_ms, RENDER_LIGHTS), day_sun(g->day_ms), 1);
    render_day_now();                   /* not a band a frame from full day */
    return 0;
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
            Camera c = {g->player.x, g->player.y + P_EYE, g->player.z, (at + s * DEG(18)) & ANGLE_MASK, DEG(2)};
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
    if (world_alloc(&g->world))
        return -1;
    memset(&g->chests, 0, sizeof g->chests);
    worldgen_free_land();
    worldgen_set_land(LAND_NEW);
    worldgen(&g->world, seed);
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
    chests_free(&g->chests);
}

int game_held(const Game *g) { return g->inv[g->slot].count ? g->inv[g->slot].item : 0; }

void game_note(Game *g, const char *s)
{
    g->note = s;
    g->note_ms = 1500;
    g->name_ms = 0;
}

void game_wake(Game *g)
{
    const int x = FLOOR(g->spawn_x), z = FLOOR(g->spawn_z);
    const int hollow = g->world.realm == REALM_HOLLOW;
    if (hollow) {                       /* knocked out in the Hollow: wake on the surface */
        world_swap_realm(&g->world);
        render_set_realm(REALM_SURFACE);
        water_reset(&g->water);
    }
    if (hollow || !world_loaded(&g->world, x, z) || !world_loaded(&g->world, x + 40, z + 40) ||
        !world_loaded(&g->world, x - 40, z - 40))
        worldgen_at(&g->world, g->world.seed, x, z);
    g->rift_ms = 0, g->rift_armed = 1;
    animals_reset(&g->animals, g->frame);
    foes_reset(&g->foes, g->frame);
    g->foe_ms = g->safe_ms = 0;
    player_place(&g->player, &g->world, g->spawn_x, g->spawn_y, g->spawn_z);
    g->health = HEALTH_MAX, g->air_ms = AIR_MS;
    g->calm_ms = g->drown_ms = g->regen_ms = g->hurt_ms = 0;
    g->knocked_out = 0;
    g->break_at = -1;
}

int game_in_ring(const Game *g)
{
    const Player *p = &g->player;
    const int x = FLOOR(p->x), y = FLOOR(p->y), z = FLOOR(p->z);
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++)
            if ((dx || dz) && world_get(&g->world, x + dx, y, z + dz) != B_RIFT_STONE)
                return 0;
    return 1;
}

/* Put block b at (x, y, z) unless it is there already (so arriving twice adds nothing). A
 * chest of yours beside the way back is left standing. */
static void edit_if(World *w, int x, int y, int z, uint8_t b)
{
    const uint8_t was = world_get(w, x, y, z);
    if (was != b && was != B_CHEST)
        world_edit(w, x, y, z, b);
}

/* Arriving in the Hollow at column (x, z): a cleared room with a cinder floor and a ring of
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

void game_travel(Game *g)
{
    World *w = &g->world;
    const Player *p = &g->player;
    const int x = FLOOR(p->x), y = FLOOR(p->y), z = FLOOR(p->z);
    const int yaw = p->yaw;
    fix px, py, pz;
    if (w->realm == REALM_SURFACE) {
        g->has_ring = 1, g->ring_x = x, g->ring_y = y, g->ring_z = z;
        world_swap_realm(w);
        worldgen_at(w, w->seed, x, z);
        px = FIX(x) + FIX_ONE / 2, py = FIX(hollow_arrival(w, x, z)), pz = FIX(z) + FIX_ONE / 2;
        game_note(g, "THE HOLLOW");
    } else {
        world_swap_realm(w);
        const int rx = g->has_ring ? g->ring_x : FLOOR(g->spawn_x);
        const int rz = g->has_ring ? g->ring_z : FLOOR(g->spawn_z);
        worldgen_at(w, w->seed, rx, rz);
        px = g->has_ring ? FIX(rx) + FIX_ONE / 2 : g->spawn_x;
        py = g->has_ring ? FIX(g->ring_y) : g->spawn_y;
        pz = g->has_ring ? FIX(rz) + FIX_ONE / 2 : g->spawn_z;
        game_note(g, "BACK UNDER THE SKY");
    }
    player_place(&g->player, w, px, py, pz);
    g->player.yaw = yaw;
    render_set_realm(w->realm);
    water_reset(&g->water);
    animals_reset(&g->animals, g->frame);   /* the other realm's own come in */
    foes_reset(&g->foes, g->frame);
    g->rift_ms = 0, g->rift_armed = 0, g->travelling = 0;
    g->break_at = -1;
    g->changes++;                       /* worth saving: where you are has changed */
}

Camera game_camera(const Game *g)
{
    Camera c = {g->player.x, g->player.y + player_eye(&g->player), g->player.z, g->player.yaw, g->player.pitch};
    return c;
}

#define VIEW_AWAY FIX_FRAC(36, 10)         /* the outside camera's place: blocks back */
#define VIEW_SIDE FIX_FRAC(85, 100)        /* and right */
#define VIEW_UP FIX_FRAC(60, 100)          /* and up from the eyes */
#define VIEW_DOWN FIX_FRAC(3, 10)          /* the one in front: this much down */
#define VIEW_IN_MS 600
#define VIEW_NEAR FIX_FRAC(3, 10)          /* let less of the way out: the eyes */
#define VIEW_MS 350                        /* all the way out in this */

/* Is there room for the camera at (x, y, z), with a sixth of a block round it? */
static int view_fits(const World *w, fix x, fix y, fix z)
{
    static const int8_t ROOM[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};
    for (int k = 0; k < 6; k++)
        if (block_firm(world_get(w, FLOOR(x + ROOM[k][0] * (FIX_ONE / 6)), FLOOR(y + ROOM[k][1] * (FIX_ONE / 6)),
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
    Camera c = {p->x, p->y + P_EYE, p->z, p->yaw, p->pitch};
    if (g->view == CAM_FRONT)
        c.yaw = (c.yaw + ANGLE_STEPS / 2) & ANGLE_MASK, c.pitch = -c.pitch / 2 - DEG(8);
    fix fx, fy, fz;
    camera_forward(&c, &fx, &fy, &fz);
    back[0] = -fmul(fx, VIEW_AWAY), back[1] = -fmul(fy, VIEW_AWAY), back[2] = -fmul(fz, VIEW_AWAY);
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

static void find_target(Game *g)
{
    Camera c = game_camera(g);
    fix fx, fy, fz;
    camera_forward(&c, &fx, &fy, &fz);
    g->target = world_pick(&g->world, c.x, c.y, c.z, fx, fy, fz, REACH);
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
}

/* Coming into a village: its name. */
static void village_name_note(Game *g)
{
    const int x = FLOOR(g->player.x), z = FLOOR(g->player.z);
    const Village *v = g->world.realm == REALM_SURFACE && !g->world.hand_built ? village_at(g->world.seed, x, z) : 0;
    const int in = v && village_clear(v, x, z);
    if (in && !g->in_village) {
        static char note[40];
        snprintf(note, sizeof note, "WELCOME TO %s", village_name(v));
        game_note(g, note);
        g->note_ms = 3000;
    }
    g->in_village = in;
}

/* A word with a hearthling, or berries for a gift (one each minute). */
static void meet_folk(Game *g, int i, int item, char *note, size_t size)
{
    static const Slot GIFTS[] = {{B_LANTERN, 1}, {B_GLASS, 3}, {B_CLAY_TILES, 6}, {I_COAL, 3},
                                 {I_COPPER, 2}, {I_IRON, 1}, {I_AMBER, 1}, {B_BRICKS, 6}};
    static const char *const WORDS[] = {
        "GOOD LIGHT TO YOU, TRAVELLER", "BERRIES! I WOULD TRADE FOR BERRIES", "THE STORE HAS TWO CHESTS. HELP YOURSELF",
        "THE FORGE IS WARM ALL NIGHT", "SHELLBACKS LIKE REEDS, YOU KNOW", "DOORS HERE NEED NO KEY. JUST WALK IN",
        "THE WHEAT IS GOLDEN THIS YEAR", "MIND THE RIFTS. IT IS DIM DOWN THERE"};
    Animal *a = &g->animals.a[i];
    if (item == B_BERRY_BUSH && a->fed_ms > 0) {
        snprintf(note, size, "I AM FULL. COME BACK IN A WHILE");
        return;
    }
    a->act = 0, a->greet_ms = 0, a->walk_ms = a->walk_ms > 0 ? a->walk_ms : 1;      /* stops, and looks at you */
    const uint32_t r = g->animals.rng = g->animals.rng * 1664525u + 1013904223u;
    if (item == B_BERRY_BUSH) {
        const Slot gift = GIFTS[(r >> 16) % (sizeof GIFTS / sizeof *GIFTS)];
        if (g->mode == MODE_SURVIVAL && inv_room(g->inv, gift.item) < gift.count) {
            snprintf(note, size, "YOUR BAG IS FULL");
            return;
        }
        animals_feed(&g->animals, i, item);
        if (g->mode == MODE_SURVIVAL) {
            if (--g->inv[g->slot].count == 0)
                g->inv[g->slot].item = 0;
            inv_add(g->inv, gift.item, gift.count);
            snprintf(note, size, "THANK YOU! HAVE %d %s", gift.count, item_name(gift.item));
        } else {
            snprintf(note, size, "THANK YOU, TRAVELLER!");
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
            snprintf(note, size, "%s IS %d STEPS %s%s OF HERE", village_name(v), (ax > az ? ax : az) / 10 * 10,
                     2 * az > ax ? dz > 0 ? "NORTH" : "SOUTH" : "",
                     2 * ax > az ? dx < 0 ? (2 * az > ax ? "-WEST" : "WEST") : (2 * az > ax ? "-EAST" : "EAST") : "");
            return;
        }
    }
    snprintf(note, size, "%s", WORDS[k % (sizeof WORDS / sizeof *WORDS)]);
}

/* Strike an animal (it runs off) or give it what you hold (its food: it follows you). */
static void act_on_animal(Game *g, const Input *in)
{
    const int i = g->animal_at;
    if (in->break_held && !g->scare_held) {
        animals_scare(&g->animals, i, g->player.x, g->player.z);
        hand_do(&g->hand, HAND_SWING);
    }
    if (in->place_held && g->place_wait <= 0) {
        const int kind = g->animals.a[i].kind, item = game_held(g);
        static char note[60];
        if (kind == A_FOLK) {
            meet_folk(g, i, item, note, sizeof note);
        } else if (animals_feed(&g->animals, i, item)) {
            if (g->mode == MODE_SURVIVAL && --g->inv[g->slot].count == 0)
                g->inv[g->slot].item = 0;
            snprintf(note, sizeof note, "THE %s FOLLOWS YOU", animal_name(kind));
        } else {
            snprintf(note, sizeof note, "IT WOULD LIKE %s", item_name(animal_food(kind)));
        }
        game_note(g, note);
        hand_do(&g->hand, HAND_PUT);
        g->place_wait = ACT_REPEAT_MS;
    }
}

/* by: HURT_*. The bag closes: behind it you would not see what is at you. */
static void hurt(Game *g, int points, int by, int from)
{
    if (points <= 0)
        return;
    g->health -= points;
    g->hurt_by = by, g->hurt_from = from;
    if (g->bag_open)
        bag_close(g);
    g->calm_ms = g->regen_ms = 0;
    g->hurt_ms = HURT_FLASH_MS;
    player_knock(&g->player, FIX(3));
    if (g->health <= 0) {
        g->health = 0;
        g->knocked_out = 1;
        g->out_drawn = 0;
    }
}

/* The hostile creatures: what they do, and what they do to you. */
static void foes(Game *g, int dt)
{
    const Player *p = &g->player;
    const Prey you = {.x = p->x, .y = p->y, .z = p->z, .eye = player_eye(p), .yaw = p->yaw, .in_water = p->in_water,
                      .prey = g->mode == MODE_SURVIVAL && !g->peaceful && !g->clock_off, .night = g->animals.night};
    foes_update(&g->foes, &g->world, &you, &g->chips, dt);
    const Blow b = g->foes.blow;
    g->safe_ms = g->safe_ms > dt ? g->safe_ms - dt : 0;
    g->strike_ms = g->strike_ms > dt ? g->strike_ms - dt : 0;
    g->foe_ms = g->foe_ms > dt ? g->foe_ms - dt : 0;
    if (!b.points || g->safe_ms)
        return;
    player_push(&g->player, b.vx, b.vy, b.vz);
    g->safe_ms = SAFE_MS;
    /* the side it came from, against the way it throws you */
    const int off = turn_to(p->yaw, heading(-b.vx, -b.vz));
    hurt(g, b.points, HURT_FOE + b.by, FROM_FRONT + ((off + DEG(45)) & ANGLE_MASK) / DEG(90) % 4);
    if (b.chill_ms) {
        g->player.chill_ms = b.chill_ms, g->chill_by = b.by;
        game_note(g, b.by == F_WITCH ? "THE BREW SLOWS YOU" : "CHILLED TO THE BONE");
    }
}

/* Strike the creature aimed at: at once when the key goes down, then again and again while
 * it is held. What it leaves goes in the bag. */
static void strike(Game *g)
{
    const Foe *f = &g->foes.f[g->foe_at];
    if (g->strike_ms)
        return;
    g->strike_ms = STRIKE_MS;
    hand_do(&g->hand, HAND_SWING);
    int item, n;
    const int kind = f->kind, whole = foe_health(f);
    const int gone = foes_strike(&g->foes, g->foe_at, item_blow(game_held(g)), g->player.x, g->player.z, &g->chips,
                                 &item, &n);
    g->foe_ms = gone ? FOE_DOWN_MS : FOE_SHOWN_MS, g->foe_kind = kind, g->foe_of = whole;
    g->foe_hp = gone || f->hp < 0 ? 0 : f->hp;
    if (gone && n) {
        static char note[48];
        const int left = inv_add(g->inv, item, n);
        if (left < n)
            snprintf(note, sizeof note, "%s: %d %s", foe_name(kind), n - left, item_name(item));
        else
            snprintf(note, sizeof note, "YOUR BAG IS FULL");
        game_note(g, note);
    }
}

/* survival: falls, air under water, health coming back */
static void body(Game *g, int dt)
{
    const Player *p = &g->player;
    if (p->landed > FALL_SAFE)
        hurt(g, (p->landed - FALL_SAFE + FIX_ONE / 2) >> 16, HURT_FALL, FROM_NOWHERE);
    if (p->head_in_water) {
        g->air_ms -= dt;
        if (g->air_ms <= 0) {
            g->air_ms = 0;
            for (g->drown_ms += dt; g->drown_ms >= DROWN_MS && !g->knocked_out; g->drown_ms -= DROWN_MS)
                hurt(g, 1, HURT_AIR, FROM_NOWHERE);
        }
    } else {
        g->air_ms += dt * 10;           /* back to full in a second */
        if (g->air_ms > AIR_MS)
            g->air_ms = AIR_MS;
        g->drown_ms = 0;
    }
    g->calm_ms += dt;
    if (g->calm_ms >= CALM_MS && g->health < HEALTH_MAX && !g->knocked_out)
        for (g->regen_ms += dt; g->regen_ms >= REGEN_MS && g->health < HEALTH_MAX; g->regen_ms -= REGEN_MS)
            g->health++;
}

/* The block aimed at is gone. */
static void broken(Game *g, int block, int x, int y, int z)
{
    chips_burst(&g->chips, block, x, y, z);
}

/* Block (x, y, z) taken away, and the other half of a door with it. */
static void take_out(Game *g, int block, int x, int y, int z)
{
    world_edit(&g->world, x, y, z, B_AIR);
    if (block_door((uint8_t)block)) {
        const int other = y + (block == B_DOOR ? 1 : -1);
        if (world_get(&g->world, x, other, z) == (block == B_DOOR ? B_DOOR_TOP : B_DOOR))
            world_edit(&g->world, x, other, z, B_AIR);
    }
}

/* The hand while break is held: swing after swing at a block, a chip flying off it each
 * time; one swing for a press at nothing. */
static void swing(Game *g, const Input *in)
{
    const Pick *t = &g->target;
    if (in->break_held && g->foe_at < 0 && g->hand.act != HAND_SWING &&
        (t->hit || (!g->hit_held && g->animal_at < 0))) {
        hand_do(&g->hand, HAND_SWING);
        if (t->hit && g->mode == MODE_SURVIVAL)
            chips_block(&g->chips, world_get(&g->world, t->x, t->y, t->z), t->x, t->y, t->z,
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
        chest_loot(g->world.seed, worldgen_loot(g->world.seed, g->world.realm, x, z), x, y, z, s);
}

/* Enter at a chest opens it. */
static void open_chest(Game *g)
{
    const Pick *t = &g->target;
    const int realm = g->world.realm;
    int i = chests_find(&g->chests, realm, t->x, t->y, t->z);
    g->chest_new = i < 0;
    if (i < 0) {
        Slot s[CHEST_SLOTS];
        game_chest_things(g, t->x, t->y, t->z, s);
        i = chests_add(&g->chests, realm, t->x, t->y, t->z);
        if (i < 0) {
            game_note(g, "NOT ENOUGH MEMORY");
            return;
        }
        memcpy(g->chests.all[i].s, s, sizeof s);
    }
    g->chest = i, g->chest_moved = 0;
    g->bag_open = 1, g->bag_cur = BAG_AT_CHEST, g->bag_held = -1, g->bag_drawn = 0, g->note_ms = 0;
    hand_do(&g->hand, HAND_PUT);
}

/* The chest at the target is taken away: what is in it goes in the bag with it (creative:
 * is gone). 0, or -1 if there is no room, and then it stays. */
static int empty_chest(Game *g)
{
    const Pick *t = &g->target;
    if (g->mode == MODE_SURVIVAL) {
        Slot s[CHEST_SLOTS];
        game_chest_things(g, t->x, t->y, t->z, s);
        if (chest_into_bag(s, B_CHEST, g->inv)) {
            game_note(g, "NO ROOM FOR WHAT IS IN IT");
            return -1;
        }
    }
    chests_drop(&g->chests, chests_find(&g->chests, g->world.realm, t->x, t->y, t->z));
    return 0;
}

static void break_survival(Game *g, const Input *in, int dt)
{
    const Pick *t = &g->target;
    if (!in->break_held || !t->hit || t->y <= 0) {
        g->break_at = -1, g->break_done = 0;
        return;
    }
    const int block = world_get(&g->world, t->x, t->y, t->z);
    const int32_t at = (int32_t)WIDX(t->x, t->y, t->z);
    if (at != g->break_at) {
        g->break_at = at;
        g->break_done = 0;
        g->break_need = break_ms(block, game_held(g));
    }
    if (g->break_need < 0) {
        static const char *const need[4] = {"", "NEEDS A WOOD PICK", "NEEDS A STONE PICK",
                                            "NEEDS AN IRON PICK"};
        game_note(g, need[block_needs(block)]);
        return;
    }
    g->break_done += dt;
    if (g->break_done < g->break_need)
        return;
    const int drop = item_drop(block, t->x, t->y, t->z);
    if (block == B_CHEST ? empty_chest(g) : drop && inv_room(g->inv, drop) < 1) {
        if (block != B_CHEST)
            game_note(g, "YOUR BAG IS FULL");
        g->break_done = g->break_need;
        return;
    }
    take_out(g, block, t->x, t->y, t->z);
    broken(g, block, t->x, t->y, t->z);
    water_opened(&g->water, &g->world, t->x, t->y, t->z);
    g->changes++;
    if (drop && block != B_CHEST)       /* (a chest is in the bag already, with its things) */
        inv_add(g->inv, drop, 1);
    g->break_at = -1, g->break_done = 0;
    find_target(g);
}

static void place(Game *g, const Input *in)
{
    g->place_wait = in->place_held ? g->place_wait : 0;
    const Pick *t = &g->target;
    const int item = game_held(g);
    /* at a chest Enter opens it; with Shift it puts a block against it */
    if (t->hit && !in->run && world_get(&g->world, t->x, t->y, t->z) == B_CHEST) {
        if (in->ok)
            open_chest(g);
        return;
    }
    if (!in->place_held || g->place_wait > 0 || !t->hit || !item_is_block(item))
        return;
    int x = t->x + t->nx, y = t->y + t->ny, z = t->z + t->nz;
    const int tall = item == B_DOOR;    /* two blocks high */
    if (!block_firm(world_get(&g->world, x, y, z)) && (unsigned)(y + tall) < WORLD_H &&
        (!tall || !block_firm(world_get(&g->world, x, y + 1, z))) &&
        world_loaded(&g->world, x, z) && !player_overlaps(&g->player, x, y, z) &&
        !foes_in(&g->foes, x, y, z) && !(tall && foes_in(&g->foes, x, y + 1, z))) {
        if (item == B_CHEST)            /* a new one is empty, whatever stood there once */
            chests_drop(&g->chests, chests_find(&g->chests, g->world.realm, x, y, z));
        world_edit(&g->world, x, y, z, (uint8_t)item);
        if (tall)
            world_edit(&g->world, x, y + 1, z, B_DOOR_TOP);
        g->changes++;
        hand_do(&g->hand, HAND_PUT);
        g->place_wait = ACT_REPEAT_MS;
        if (g->mode == MODE_SURVIVAL && --g->inv[g->slot].count == 0)
            g->inv[g->slot].item = 0;
        find_target(g);
    }
}

void game_update(Game *g, const Input *in, int dt_ms)
{
    static const Input none;
    if (g->travelling) {                /* the loading screen is up: go now */
        game_travel(g);
        g->frame++;
        return;
    }
    if (!g->clock_off) {
        g->day_ms = (g->day_ms + (uint32_t)(dt_ms > 0 ? dt_ms : 0)) % DAY_MS;
        if (in->skip_time && g->mode == MODE_CREATIVE)
            g->skip_ms = (g->skip_ms + SKIP_TIME_MS) % DAY_MS;
        uint32_t on = (uint32_t)(dt_ms > 0 ? dt_ms : 0) * SKIP_RATE;
        on = on < g->skip_ms ? on : g->skip_ms;
        g->skip_ms -= on;               /* (the sun races on: at once, it was a flash) */
        g->day_ms = (g->day_ms + on) % DAY_MS;
    }
    if (g->knocked_out) {
        if (in->ok)
            game_wake(g);
        g->frame++;
        return;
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
    /* with the Tab screen open you stand still (but still fall, swim and run out of air) */
    const Input *move = g->bag_open ? &none : in;

    player_update(&g->player, &g->world, move, dt_ms);
    if (move->view)
        game_next_view(g);
    view_update(g, dt_ms);
    you_update(&g->you, &g->player, dt_ms);
    /* keep the window centred on the player: one new chunk a frame, out of sight */
    world_stream(&g->world, FLOOR(g->player.x), FLOOR(g->player.z), 1);
    if (g->world.realm == REALM_SURFACE)      /* the far land: a few cells a frame */
        far_update(&g->far, &g->world, FLOOR(g->player.x), FLOOR(g->player.z), FAR_BUDGET);
    g->changes += (unsigned)water_update(&g->water, &g->world, dt_ms);
    g->animals.night = !g->clock_off && day_light(g->day_ms, RENDER_LIGHTS) < RENDER_LIGHTS / 3;
    if (g->animals.night && !g->night_was && g->mode == MODE_SURVIVAL && !g->peaceful &&
        g->world.realm == REALM_SURFACE) {
        game_note(g, "NIGHT FALLS. MONSTERS ARE ABOUT");
        g->note_ms = 3000;
    }
    g->night_was = g->animals.night;
    animals_update(&g->animals, &g->world, g->player.x, g->player.y, g->player.z,
                   g->player.yaw, dt_ms);
    chips_update(&g->chips, &g->world, dt_ms);
    if (g->player.splash)
        chips_splash(&g->chips, g->player.x, FIX(FLOOR(g->player.y) + 1), g->player.z,
                     clampi(FLOOR(g->player.splash), 5, 10));
    /* the rift: stand in a ring for RIFT_MS (after stepping out of the one you came by) */
    if (game_in_ring(g) && g->player.on_ground && !g->bag_open) {
        if (g->rift_armed) {
            if (g->rift_ms == 0)
                game_note(g, "THE RIFT IS OPENING");
            g->rift_ms += dt_ms;
            if (g->rift_ms >= RIFT_MS)
                g->travelling = 1;
        }
    } else {
        g->rift_ms = 0;
        g->rift_armed = 1;
    }
    find_target(g);
    if (g->mode == MODE_SURVIVAL)
        body(g, dt_ms);
    if (!g->knocked_out)
        foes(g, dt_ms);
    if (g->hurt_ms > 0)
        g->hurt_ms -= dt_ms;
    if (g->note_ms > 0)
        g->note_ms -= dt_ms;
    village_name_note(g);

    int old = g->slot;
    if (move->hotbar_slot >= 1 && move->hotbar_slot <= HOTBAR_SLOTS)
        g->slot = move->hotbar_slot - 1;
    g->slot = (g->slot + move->hotbar_delta + HOTBAR_SLOTS) % HOTBAR_SLOTS;
    if (move->block_delta && g->mode == MODE_CREATIVE) {   /* any block but air and water */
        int b = g->inv[g->slot].item;
        do
            b = (b + move->block_delta + B_COUNT) % B_COUNT;
        while (!item_valid(b));
        g->inv[g->slot].item = (uint8_t)b, g->inv[g->slot].count = 1;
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
    if (g->animal_at >= 0)
        act_on_animal(g, move);
    g->scare_held = g->animal_at >= 0 && move->break_held;
    swing(g, move);
    if (g->mode == MODE_SURVIVAL) {
        break_survival(g, move, dt_ms);
    } else {
        /* creative: holding break acts at once, then again every ACT_REPEAT_MS */
        g->break_wait = move->break_held ? g->break_wait - dt_ms : 0;
        Pick *t = &g->target;
        if (move->break_held && g->break_wait <= 0 && t->hit && t->y > 0) {
            const int block = world_get(&g->world, t->x, t->y, t->z);
            if (block == B_CHEST)
                empty_chest(g);
            take_out(g, block, t->x, t->y, t->z);
            broken(g, block, t->x, t->y, t->z);
            water_opened(&g->water, &g->world, t->x, t->y, t->z);
            g->changes++;
            g->break_wait = ACT_REPEAT_MS;
            find_target(g);
        }
    }
    place(g, move);
    /* the hand, in the light where you stand */
    int light[3];
    const int ex = FLOOR(g->player.x), ey = FLOOR(g->player.y + P_EYE), ez = FLOOR(g->player.z);
    render_light_at(g->clock_off ? RENDER_LIGHTS - 1 : day_light(g->day_ms, RENDER_LIGHTS), g->world.realm,
                    world_underground(&g->world, ex, ey, ez), light);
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
    draw_text_shadow(fb, s, x + 19 - draw_text_width(s, 1), y + 12, 1, RGB(255, 255, 255),
                     RGB(30, 30, 40));
}

static int at_chest(const Game *g)
{
    return g->target.hit && world_get(&g->world, g->target.x, g->target.y, g->target.z) == B_CHEST;
}

static void draw_hud(Game *g, uint16_t *fb)
{
    if (g->hud_off)
        return;
    const uint16_t white = RGB(255, 255, 255), dark = RGB(30, 30, 40);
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
        hand_draw(fb, &g->hand);
    }
    if (aim) {
        draw_fill(fb, cx - 5, cy, 11, 2, dark);
        draw_fill(fb, cx, cy - 5, 2, 11, dark);
        draw_fill(fb, cx - 5, cy - 1, 11, 2, white);
        draw_fill(fb, cx - 1, cy - 5, 2, 11, white);
    }
    /* how far a block is broken */
    if (aim && g->mode == MODE_SURVIVAL && g->break_at >= 0 && g->break_need > 0) {
        const int w = 30 * (g->break_done < g->break_need ? g->break_done : g->break_need) /
                      g->break_need;
        draw_fill(fb, cx - 16, cy + 10, 32, 5, dark);
        draw_fill(fb, cx - 15, cy + 11, w, 3, RGB(255, 236, 160));
    }

    /* the creature you are fighting: its name and what health it has left */
    if (g->foe_ms > 0 && g->foe_of) {
        const char *s = foe_name(g->foe_kind);
        const int w = 60, x = (SCREEN_W - w) / 2, left = (w - 2) * (g->foe_hp > 0 ? g->foe_hp : 0) / g->foe_of;
        draw_text_shadow(fb, s, (SCREEN_W - draw_text_width(s, 1)) / 2, 8, 1, white, dark);
        draw_fill(fb, x, 19, w, 5, dark);
        if (g->foe_hp > 0)
            draw_fill(fb, x + 1, 20, left ? left : 1, 3, RGB(226, 70, 56));
    }

    /* hotbar, hearts and air */
    const int n = HOTBAR_SLOTS, x0 = (SCREEN_W - n * UI_CELL - 2) / 2, y0 = SCREEN_H - UI_CELL - 5;
    ui_hotbar(fb, x0, y0, n);
    for (int i = 0; i < n; i++) {
        const int x = x0 + 1 + i * UI_CELL;
        if (g->inv[i].count) {
            draw_item(fb, g->inv[i].item, x + 2, y0 + 3);
            if (g->mode == MODE_SURVIVAL && g->inv[i].count > 1)
                game_draw_count(fb, g->inv[i].count, x, y0 + 1);
        }
    }
    ui_hotbar_pick(fb, x0, y0, g->slot);
    if (g->mode == MODE_SURVIVAL) {
        ui_hearts(fb, x0, y0 - 11, g->health,
                  g->hurt_ms > 0 ? HEARTS_HURT : !g->player.chill_ms ? HEARTS
                  : g->chill_by == F_WITCH ? HEARTS_BREWED : HEARTS_CHILLED);
        if (g->air_ms < AIR_MS)
            ui_hearts(fb, x0, y0 - 21, (g->air_ms * 20 + AIR_MS - 1) / AIR_MS, BUBBLES);
    }
    const char *line = g->note_ms > 0 && g->note ? g->note
                     : g->name_ms > 0 ? item_name(game_held(g))
                     : at_chest(g) ? "ENTER: OPEN THE CHEST" : 0;
    if (line && *line)
        draw_text_shadow(fb, line, (SCREEN_W - draw_text_width(line, 1)) / 2,
                         y0 - (g->mode == MODE_SURVIVAL && g->air_ms < AIR_MS ? 34 : 24), 1,
                         g->note_ms > 0 ? RGB(255, 220, 160) : white, dark);

    /* frame rate, and position when asked */
    char buf[48], num[12];
    if (g->fps > 0) {
        int i = 0;
        append(buf, &i, "FPS ");
        append(buf, &i, fmt_int(num, g->fps));
        draw_text_shadow(fb, buf, 4, 4, 1, white, dark);
    }
    if (g->show_info) {
        const int vals[4] = {FLOOR(g->player.x), FLOOR(g->player.y), FLOOR(g->player.z),
                             g->player.yaw * 360 / ANGLE_STEPS};
        const char *names[4] = {"X ", " Y ", " Z ", " FACING "};
        int i = 0;
        for (int k = 0; k < 4; k++) {
            append(buf, &i, names[k]);
            append(buf, &i, fmt_int(num, vals[k]));
        }
        draw_text_shadow(fb, buf, 4, 14, 1, white, dark);
    }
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
    char by[40];
    if (g->hurt_by >= HURT_FOE)
        snprintf(by, sizeof by, "BY A %s", foe_name(g->hurt_by - HURT_FOE));
    else
        snprintf(by, sizeof by, "%s", g->hurt_by == HURT_AIR ? "OUT OF AIR" : "BY A LONG FALL");
    draw_dim(fb, 0, 0, SCREEN_W, SCREEN_H);
    draw_dim(fb, 0, 0, SCREEN_W, SCREEN_H);
    draw_label(fb, "KNOCKED OUT", 58, 3, RGB(255, 200, 180));
    draw_label(fb, by, 88, 2, RGB(255, 200, 180));
    draw_label(fb, "YOU WAKE UP WHERE THE WORLD STARTED,", 124, 1, RGB(240, 240, 250));
    draw_label(fb, "WITH EVERYTHING IN YOUR BAG", 136, 1, RGB(240, 240, 250));
    draw_label(fb, "ENTER: WAKE UP      ESC: SAVE AND QUIT", 170, 1, RGB(255, 236, 160));
}

/* All that is drawn as boxes: the animals, the chips in the air, and you from outside. */
#define GAME_BOXES (ANIMALS_MAX * ANIMAL_BOXES + FOES_BOXES + CHIPS_MAX + YOU_BOXES)
static int game_boxes(const Game *g, const Camera *outside, RBox *out)
{
    int n = animals_boxes(&g->animals, out, ANIMALS_MAX * ANIMAL_BOXES);
    n += foes_boxes(&g->foes, ANIMALS_MAX + 1, out + n, FOES_BOXES);
    n += chips_boxes(&g->chips, out + n, CHIPS_MAX);
    if (outside)
        n += you_boxes(&g->you, &g->player, &g->hand, g->hurt_ms > 0, &g->world, outside,
                       out + n, YOU_BOXES);
    return n;
}

/* How cracked the block being broken looks: 1 .. CRACK_STAGES, 0 none. */
static int crack_stage(const Game *g)
{
    if (g->mode != MODE_SURVIVAL || g->break_at < 0 || g->break_need <= 0 || !g->target.hit)
        return 0;
    const int at = 1 + g->break_done * CRACK_STAGES / g->break_need;
    return at > CRACK_STAGES ? CRACK_STAGES : at;
}

void game_picture_keys(const Game *g, int scale, uint32_t key[GAME_KEYS])
{
    uint32_t h;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    /* the camera, the detail and the block aimed at */
    h = 2166136261u;
    Camera c;
    const int outside = game_view_camera(g, &c);
    MIX(c.x), MIX(c.y), MIX(c.z), MIX(c.yaw), MIX(c.pitch), MIX(scale);
    MIX(g->target.hit), MIX(g->target.x), MIX(g->target.y), MIX(g->target.z);
    key[KEY_CAMERA] = h;
    /* the world in view: blocks, and the day in fast motion */
    h = 2166136261u;
    MIX(g->clock_off), MIX(g->skip_ms);
    MIX(g->changes), MIX(g->world.realm);
    key[KEY_WORLD] = h;
    h = 2166136261u;
    /* the animals that could be on the screen (a ball 2 blocks round each, its heart too) */
    int seen[ANIMALS_MAX + FOES_MAX];
    for (int i = 0; i < ANIMALS_MAX; i++) {
        const Animal *a = &g->animals.a[i];
        seen[i] = a->alive && render_ball_seen(&c, a->x, a->y + a->rise + FIX_ONE, a->z, FIX(2));
    }
    for (int i = 0; i < FOES_MAX; i++) {
        const Foe *f = &g->foes.f[i];
        seen[ANIMALS_MAX + i] = f->alive && render_ball_seen(&c, f->x, f->y + f->rise + FIX_ONE, f->z, FIX(2));
    }
    static RBox boxes[GAME_BOXES];
    const int nb = game_boxes(g, outside ? &c : 0, boxes);
    for (int i = 0; i < nb; i++) {
        const RBox *b = &boxes[i];
        if (b->group && b->group <= ANIMALS_MAX + FOES_MAX && !seen[b->group - 1])
            continue;
        MIX(b->x), MIX(b->y), MIX(b->z), MIX(b->yaw | b->tilt << 16), MIX(b->hx | b->hy << 16);
        MIX(b->r | b->g << 8 | b->b << 16 | (uint32_t)b->tint << 24);
    }
    MIX(crack_stage(g));                /* (drawn with the boxes) */
    key[KEY_ANIMALS] = h;
    /* slow things: the sun, moon and stars (their angle only when the last picture showed
     * one: it steps every 0.17 s), chunks and far land being made */
    h = 2166136261u;
    MIX(render_sky_shown ? day_sun(g->day_ms) : -1);
    MIX(g->world.chunks_made), MIX(g->far.made);
    key[KEY_SLOW] = h;
    /* the HUD (not the frame rate: a picture standing still keeps the number it was drawn
     * with, or it would be drawn again every second) */
    h = 2166136261u;
    MIX(g->mode), MIX(g->slot), MIX(g->health), MIX(g->air_ms < AIR_MS ? g->air_ms * 20 / AIR_MS : -1);
    for (int i = 0; i < HOTBAR_SLOTS; i++)
        MIX(g->inv[i].item), MIX(g->inv[i].count);
    MIX(g->note_ms > 0 ? (uint32_t)(uintptr_t)g->note : 0), MIX(g->name_ms > 0);
    MIX(g->show_info), MIX(g->rift_ms), MIX(g->hurt_ms > 0 ? 1 + g->hurt_from : 0);
    MIX(g->player.chill_ms ? 1 + g->chill_by : 0), MIX(g->hud_off);
    MIX(g->foe_ms > 0 ? 1 + g->foe_kind + g->foe_hp * 16 : 0);
    MIX(g->break_at), MIX(g->break_done), MIX(g->break_need), MIX(outside ? (uint32_t)g->aim : hand_key(&g->hand));
    key[KEY_HUD] = h;
    /* the daylight, once the tables are all built for it (game_light_idle) */
    key[KEY_LIGHT] = (uint32_t)render_light_shown();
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
    if (g->clock_off)
        render_set_day(RENDER_LIGHTS - 1, 0, 0);
    else
        render_set_day(day_light(g->day_ms, RENDER_LIGHTS), day_sun(g->day_ms), 1);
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
    static RBox boxes[GAME_BOXES];
    render_set_boxes(boxes, game_boxes(g, outside ? c : 0, boxes));
    render_set_crack(g->target.x, g->target.y, g->target.z, crack_stage(g));
    render_set_far(g->world.realm == REALM_SURFACE && g->far.on && g->far.seed == g->world.seed ? &g->far : 0);
    return g->target.hit && !g->knocked_out
         ? (int32_t)WIDX(g->target.x, g->target.y, g->target.z) : -1;
}

int game_bag_still(const Game *g)
{
    return g->bag_open && !g->knocked_out && g->bag_drawn && g->bag_shown == bag_key(g);
}

void game_draw(Game *g, uint16_t *fb, int scale)
{
    if (game_bag_still(g))
        return;
    if (g->bag_open && !g->knocked_out) {
        /* the view once, dimmed, and the Tab screen's boxes over it; after that only the
         * boxes, when something in them changes */
        if (!g->bag_drawn) {
            Camera c;
            view_setup(g, &c);
            render_world(fb, &g->world, &c, scale, -1);
            draw_dim(fb, 0, 0, SCREEN_W, SCREEN_H);
        }
        bag_draw(g, fb);
        g->bag_drawn = 1, g->bag_shown = bag_key(g);
        return;
    }
    g->bag_drawn = 0;
    if (g->knocked_out && g->out_drawn)
        return;                         /* still on screen: it cost 114 ms a frame redrawn */
    if (g->travelling) {                /* shown while the other realm is made */
        draw_fill(fb, 0, 0, SCREEN_W, SCREEN_H, RGB(18, 12, 30));
        draw_label(fb, g->world.realm == REALM_SURFACE ? "INTO THE HOLLOW" : "BACK TO THE SURFACE",
                   104, 2, RGB(190, 160, 250));
        draw_label(fb, "THE RIFT IS OPEN", 132, 1, RGB(140, 220, 210));
        return;
    }
    Camera c;
    const int32_t target = view_setup(g, &c);
    render_world(fb, &g->world, &c, scale, target);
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

void game_draw_over(Game *g, uint16_t *fb, const uint16_t *sharp, int no_animals)
{
    memcpy(fb, sharp, SCREEN_W * SCREEN_H * sizeof *fb);
    if (no_animals) {
        Camera c;
        view_setup(g, &c);
        render_boxes_over(fb, &g->world, &c);
    }
    draw_hud(g, fb);
}
