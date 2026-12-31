/* Terrane on the calculator: keys and touchpad in, the screen buffer out.
 *
 * Files: up to five worlds are saved next to the program as terrane_world.tns, terrane_world2.tns .. (savefile.h:
 * each written as .._new.tns first; the one deleted last is kept as
 * terrane_world_old.tns). A texture pack, terrane_textures.tns, is read if there is one. When it is run from a folder under /nm-test it also writes
 * terrane_log.txt.tns there (see gamelog.h). It touches no other file.
 *
 * The title screen offers Continue (the world played last) and the list of worlds. The world is saved when you quit, and every 5 minutes while you have changed
 * blocks since the last save.
 *
 *   touchpad: drag to look, click to break (hold it)     8 / 4 / 6 / 2: walk     5: jump
 *   8 twice quickly: run; shift: sneak
 *   enter: place     + / -: hotbar     7 / 9: turn     1 / 3: look down / up
 *   tab: the bag and recipes (creative: every block)  in it: 8 4 6 2 or arrows, enter
 *   x / divide: change the slot's block (creative)
 *   ctrl: full or half detail (starts in half)     var: position
 *   V: the camera: your eyes, behind you, in front of you
 *   menu: pause (resume, save now, detail, shading, step sway, view, position, save
 *         and quit)
 *   esc: close the bag; otherwise save and quit
 */
#include <libndls.h>
#include <string.h>
#include "draw.h"
#include "game.h"
#include "still.h"
#include "gamelog.h"
#include "clock_nspire.h"
#include "save.h"
#include "savefile.h"
#include "worlds.h"
#include "title.h"
#include "version.h"
#include "pause.h"
#include "screen_nspire.h"
#include "onchip_nspire.h"
#include "chipcode_nspire.h"
#include <stdlib.h>

/* parts a still picture is sharpened in (0: never; NO_SHARPEN) */
#ifdef NO_SHARPEN
#define SHARP_PARTS 0
#elif !defined SHARP_PARTS
#define SHARP_PARTS 8
#endif


static uint16_t *fb;                    /* where the next picture is drawn (screen_nspire.h) */
/* 1.2 MB: in a piece of its own (3.0), so that the program leaves one large enough for the world */
static Game *game_at;
#define game (*game_at)
static GameLog glog;
static SavePaths paths;
static int have_paths;

#define AUTOSAVE_S 300

static unsigned picture;                /* behind the title this time */

static void message(const char *line1, const char *line2)
{
    title_message(fb, line1, line2);
    screen_show();
}

static void wait_release(void)
{
    while (any_key_pressed())
        msleep(10);
}

/* The log goes next to the program, and only if the program is in a test folder. */
static void open_log(const char *self)
{
    static char path[256];
    const char *slash = self ? strrchr(self, '/') : 0;
    if (!slash || !strstr(self, "/nm-test/") || (size_t)(slash - self) + 32 > sizeof path)
        return;
    memcpy(path, self, (size_t)(slash - self) + 1);
    strcpy(path + (slash - self) + 1, "terrane_log.txt.tns");
    glog_open(&glog, path);
}

/* the key pressed this frame and not the last (bit per key in *held) */
static int pressed(int key_down, int bit, int *held)
{
    const int was = *held & bit;
    *held = key_down ? *held | bit : *held & ~bit;
    return key_down && !was;
}

/* The letter pressed since the last look, with shift a capital, '\b' to take one back; 0: none. */
static char letter_pressed(void)
{
    static const struct { const t_key *key; char c; } KEYS[] = {
        {&KEY_NSPIRE_A, 'a'}, {&KEY_NSPIRE_B, 'b'}, {&KEY_NSPIRE_C, 'c'}, {&KEY_NSPIRE_D, 'd'}, {&KEY_NSPIRE_E, 'e'}, {&KEY_NSPIRE_F, 'f'},
        {&KEY_NSPIRE_G, 'g'}, {&KEY_NSPIRE_H, 'h'}, {&KEY_NSPIRE_I, 'i'}, {&KEY_NSPIRE_J, 'j'}, {&KEY_NSPIRE_K, 'k'}, {&KEY_NSPIRE_L, 'l'},
        {&KEY_NSPIRE_M, 'm'}, {&KEY_NSPIRE_N, 'n'}, {&KEY_NSPIRE_O, 'o'}, {&KEY_NSPIRE_P, 'p'}, {&KEY_NSPIRE_Q, 'q'}, {&KEY_NSPIRE_R, 'r'},
        {&KEY_NSPIRE_S, 's'}, {&KEY_NSPIRE_T, 't'}, {&KEY_NSPIRE_U, 'u'}, {&KEY_NSPIRE_V, 'v'}, {&KEY_NSPIRE_W, 'w'}, {&KEY_NSPIRE_X, 'x'},
        {&KEY_NSPIRE_Y, 'y'}, {&KEY_NSPIRE_Z, 'z'}, {&KEY_NSPIRE_0, '0'}, {&KEY_NSPIRE_1, '1'}, {&KEY_NSPIRE_2, '2'}, {&KEY_NSPIRE_3, '3'},
        {&KEY_NSPIRE_4, '4'}, {&KEY_NSPIRE_5, '5'}, {&KEY_NSPIRE_6, '6'}, {&KEY_NSPIRE_7, '7'}, {&KEY_NSPIRE_8, '8'}, {&KEY_NSPIRE_9, '9'},
        {&KEY_NSPIRE_SPACE, ' '}, {&KEY_NSPIRE_PERIOD, '.'}, {&KEY_NSPIRE_COMMA, ','}, {&KEY_NSPIRE_PLUS, '+'}, {&KEY_NSPIRE_MINUS, '-'},
        {&KEY_NSPIRE_QUESEXCL, '?'}, {&KEY_NSPIRE_DEL, '\b'}};
    static int down;                        /* 1 + the key held last */
    int now = 0;
    for (int i = 0; i < (int)(sizeof KEYS / sizeof *KEYS) && !now; i++)
        now = isKeyPressed(*KEYS[i].key) ? i + 1 : 0;
    const char c = now && now != down ? KEYS[now - 1].c : 0;
    down = now;
    if (isKeyPressed(KEY_NSPIRE_SHIFT))
        return c >= 'a' && c <= 'z' ? (char)(c - 32) : c == '?' ? '!' : c;
    return c;
}

/* Title screen: TITLE_PLAY, TITLE_NEW or TITLE_QUIT; what is done to a world's file is done here. */
static int title_screen(Title *t, const char *self)
{
    int held = ~0;                      /* keys down on arrival count as already pressed */
    int drawn = 0;                      /* drawn again only after a key */
    letter_pressed();
    for (;;) {
        if (!drawn) {
            title_draw(fb, t);
            screen_show();
            drawn = 1;
        }
        msleep(20);
        const int typing = title_typing(t);      /* (the digits are digits then) */
        const int up = pressed(isKeyPressed(KEY_NSPIRE_UP) || (!typing && isKeyPressed(KEY_NSPIRE_8)), 1, &held);
        const int down = pressed(isKeyPressed(KEY_NSPIRE_DOWN) || (!typing && isKeyPressed(KEY_NSPIRE_2)), 2, &held);
        const int ok = pressed(isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_CLICK), 4, &held);
        const int esc = pressed(isKeyPressed(KEY_NSPIRE_ESC), 8, &held);
        const int left = pressed(isKeyPressed(KEY_NSPIRE_LEFT) || (!typing && isKeyPressed(KEY_NSPIRE_4)), 16, &held);
        const int right = pressed(isKeyPressed(KEY_NSPIRE_RIGHT) || (!typing && isKeyPressed(KEY_NSPIRE_6)), 32, &held);
        const int key = up ? TK_UP : down ? TK_DOWN : ok ? TK_OK : esc ? TK_BACK : left ? TK_LEFT : right ? TK_RIGHT : 0;
        const int letter = letter_pressed();
        if (!key && !(typing && letter))
            continue;
        const int r = title_key(t, key, key ? 0 : letter);
        drawn = 0;
        if (r >= TITLE_RENAME) {
            title_notice(fb, "One moment...");
            screen_show();
            worlds_do(t, self, r);
            glog_line(&glog, clock_ms(), "%s world %d: %s", r == TITLE_RENAME ? "renaming" : r == TITLE_COPY ? "copying" : "deleting", t->at + 1, t->say);
        } else if (r) {
            return r;
        }
    }
}

/* Save the world now; returns 0 if it was saved. */
static int save_world(const char *why)
{
    if (!have_paths) {
        glog_line(&glog, clock_ms(), "%s: no folder to save in", why);
        return -1;
    }
    title_notice(fb, "Saving...");
    screen_show();
    const uint32_t t0 = clock_us();
    const long size = save_size(&game);
    uint8_t *buf = malloc((size_t)size);
    int rc = -4;
    if (buf) {                          /* (one that wouldn't be read again must not take the place of a good one) */
        SaveInfo info;
        const long len = save_write(&game, buf);
        rc = save_check(buf, len, &info) ? -5 : savefile_write(&paths, buf, len);
    }
    free(buf);
    static const char *const how[] = {"", ": couldn't write it", ": it read back wrong",
                                      ": COULDN'T REPLACE THE OLD SAVE (kept as terrane_world_new)",
                                      ": not enough memory", ": IT WOULDN'T BE READ AGAIN (the old save stays)"};
    glog_line(&glog, clock_ms(), "%s: saved %ld bytes, %d blocks changed, in %u ms%s", why,
              size, world_edit_count(&game.world), (unsigned)((clock_us() - t0) / 1000u),
              how[-rc]);
    return rc;
}

/* The pause menu, until Resume (0) or Save and quit (1). The game stands still: nothing
 * updates, and the screen is drawn again only after a key (the world only when what it
 * shows changes). *saved_changes is brought up to date when the menu saves. */
static int pause_menu(int *scale, unsigned *saved_changes)
{
    Pause p = {0};
    p.full_detail = *scale == 1;
    p.shading = render_ao;
    const unsigned t0 = clock_rtc();
    glog_line(&glog, clock_ms(), "paused");
    int held = ~0, world = 1, result = -1;    /* keys down on arrival: already pressed */
    while (result < 0) {
        if (world) {
            game.bag_drawn = game.map_drawn = 0;      /* (the Tab screen may be under the menu) */
            game_draw_plain(&game, fb, *scale);
            pause_dim(fb);
            world = 0;
        }
        pause_draw(fb, &p, &game);
        screen_show();                  /* the next goes over this one */
        int key = 0;
        while (!key) {
            msleep(20);
            const int up = pressed(isKeyPressed(KEY_NSPIRE_8) || isKeyPressed(KEY_NSPIRE_UP), 1, &held);
            const int down = pressed(isKeyPressed(KEY_NSPIRE_2) || isKeyPressed(KEY_NSPIRE_DOWN), 2, &held);
            const int ok = pressed(isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_CLICK), 4, &held);
            const int back = pressed(isKeyPressed(KEY_NSPIRE_ESC) || isKeyPressed(KEY_NSPIRE_MENU), 8, &held);
            const int left = pressed(isKeyPressed(KEY_NSPIRE_4) || isKeyPressed(KEY_NSPIRE_LEFT), 16, &held);
            const int right = pressed(isKeyPressed(KEY_NSPIRE_6) || isKeyPressed(KEY_NSPIRE_RIGHT), 32, &held);
            key = up ? TK_UP : down ? TK_DOWN : left ? TK_LEFT : right ? TK_RIGHT : ok ? TK_OK : back ? TK_BACK : 0;
        }
        switch (pause_key(&p, key)) {
        case PAUSE_RESUME:
            result = 0;
            break;
        case PAUSE_SAVE:
            if (save_world("menu") == 0) {
                p.message = "Saved";
                *saved_changes = game.changes;
            } else {
                p.message = "Not saved!";
            }
            world = 1;                    /* the SAVING notice covered part of it */
            break;
        case PAUSE_DETAIL:
            *scale = 3 - *scale;
            p.full_detail = *scale == 1;
            world = 1;
            break;
        case PAUSE_SHADING:
            render_ao = !render_ao;
            p.shading = render_ao;
            world = 1;
            break;
        case PAUSE_SWAY:
            player_bob = !player_bob;
            world = 1;
            break;
        case PAUSE_MOTES:
            motes_level = (motes_level + 2) % 3;
            world = 1;
            break;
        case PAUSE_WIND:
            render_wind = !render_wind;
            world = 1;
            break;
        case PAUSE_VIEW:
            game_next_view(&game);
            world = 1;
            break;
        case PAUSE_DIFFICULTY:
            if (game.mode == MODE_SURVIVAL)
                game.difficulty = (game.difficulty + 1) % DIFFICULTIES, game.changes++;    /* (worth saving) */
            world = 1;
            break;
        case PAUSE_POSITION:
            game.show_info = !game.show_info;
            world = 1;
            break;
        case PAUSE_QUIT:
            result = 1;
            break;
        case PAUSE_TURNED:
            world = 1;
            break;
        default:
            break;
        }
    }
    glog_line(&glog, clock_ms(), "%s after %u s", result ? "quit from the pause menu" : "back to the game",
              clock_rtc() - t0);
    wait_release();                       /* the enter that chose doesn't place a block */
    return result;
}

/* The calculator's memory is often in pieces, and the world's blocks need one of 4 MB. That place
 * is held from the start, so that the two things below go elsewhere, and let go just before the
 * world is made. */
static void *held;
static uint16_t *sharp_room;            /* two pictures: standing still, sharpened */

static int take_room(void)
{
    held = malloc(WORLD_VOLUME + CACHE_WAY);
    sharp_room = malloc(2 * SCREEN_W * SCREEN_H * sizeof *sharp_room);
    game_at = calloc(1, sizeof *game_at);
    return render_room() || !sharp_room || !game_at ? -1 : 0;
}

/* The screen's own memory back, and what the on-chip memory held: before every way out (our own memory too: the OS doesn't take it back by itself) */
static void leave_screen(void)
{
    free(held), held = 0;
    free(sharp_room), sharp_room = 0;
    free(game_at), game_at = 0;
    render_room_free();
    render_quick(0);
    screen_stop();
    chip_lay(0);
    onchip_stop();
    cache_as_it_was();
}

static int no_room(void)
{
    glog_close(&glog, clock_ms(), "not enough memory");
    clock_restore();
    message("Not enough memory", "Press Esc");
    while (!isKeyPressed(KEY_NSPIRE_ESC))
        msleep(20);
    leave_screen();
    lcd_init(SCR_TYPE_INVALID);
    wait_release();
    return 1;
}

/* Writing on a sign: the letter pressed since the last look, with shift a capital. The keys that
 * move about elsewhere are digits here; the touchpad's arrows go up and down the lines. */
static void sign_keys(Input *in)
{
    in->typed = letter_pressed();
    if (in->typed)
        in->nav_x = in->nav_y = in->view = in->skip_time = 0;
}

int main(int argc, char **argv)
{
    clock_start();
    open_log(argc > 0 ? argv[0] : 0);
    have_paths = savefile_paths(&paths, argc > 0 ? argv[0] : 0) == 0;
    glog_line(&glog, 0, "Terrane %s (%s), built %s %s", TERRANE_VERSION, TERRANE_BUILD, __DATE__, __TIME__);
    glog_line(&glog, 0, "calculator: hwtype %d%s", hwtype(), is_cx2 ? " (CX II)" : "");
    glog_line(&glog, 0, "view %d blocks (%d standing still), starts in half detail", VIEW_MOVE, VIEW_BLOCKS);
    if (!lcd_init(SCR_320x240_565)) {
        glog_close(&glog, 0, "the screen wouldn't start");
        return 1;
    }
    world_lay_from = render_place();
    cache_in_turn();
    /* the drawing code or the picture, and the renderer's small tables, in the fast on-chip memory */
    chip_lay(onchip_start());
    glog_line(&glog, 0, "%s", onchip_info());
    glog_line(&glog, 0, "%s", chip_lay_info());
    const int pictures = have_paths ? savefile_textures(&paths) : 0;      /* (before the first of them is drawn) */
    if (pictures)
        glog_line(&glog, 0, pictures > 0 ? "texture pack: %d pictures" : "the texture pack ISN'T WHOLE: not used (%d)", pictures);
    fb = screen_buffer();
    picture = clock_rtc();
    message("Getting ready...", "Timing the clock");
    clock_setup(&glog);
    screen_start();                     /* after the clock: it times the screen's refresh */
    glog_line(&glog, clock_ms(), "%s", screen_info());
    glog_line(&glog, clock_ms(), "quick copies of textures: %s", render_quick(screen_idle()) ? "in the screen's own memory" : "none");
    if (take_room())
        return no_room();

    /* the saved worlds, if there are any */
    const char *const self = have_paths ? argv[0] : 0;
    Title t = {.picture = picture, .splash = picture / TITLE_PICTURES};
    if (have_paths)
        worlds_look(&t, self);
    else
        glog_line(&glog, clock_ms(), "no folder to save in");
    for (int i = 0; i < WORLDS; i++)
        if (t.w[i].state)
            glog_line(&glog, clock_ms(), "world %d: %s, %ld bytes, day %u", i + 1, t.w[i].state == WORLD_FINE ? "right" : "DIDN'T READ RIGHT: not used",
                      t.w[i].bytes, (unsigned)t.w[i].day);
    const int choice = title_screen(&t, self);
    if (choice == TITLE_QUIT) {
        glog_close(&glog, clock_ms(), "esc on the title screen");
        clock_restore();
        leave_screen();
        lcd_init(SCR_TYPE_INVALID);
        wait_release();
        return 0;
    }
    message(choice == TITLE_PLAY ? "Loading your world..." : "Making a new world...", "This takes a few seconds");
    uint32_t gen0 = clock_us();
    unsigned gen_rtc = clock_rtc();
    uint8_t *save = 0;
    long save_len = 0;
    int which = 0;
    if (have_paths)
        savefile_world(&paths, self, t.at);
    if (choice == TITLE_PLAY) {
        const int found = savefile_find(&paths, &save, &save_len, &which);
        glog_line(&glog, clock_ms(), "world %d read%s: %ld bytes%s", t.at + 1, which == 2 ? " (from strata_world)" : which ? " (from its _new file)" : "",
                  save_len, found ? ": COULDN'T BE READ" : "");
    }
    free(held), held = 0;               /* (the world's blocks go here) */
    const int failed = worlds_start(&game, &t, choice, save, save_len, (uint32_t)clock_rtc() * 2654435761u ^ clock_us());
    free(save);
    if (!failed)
        glog_line(&glog, clock_ms(), "%s world, seed %u, %s, day %u", game.mode ? "creative" : "survival", (unsigned)game.world.seed,
                  DIFFICULTY_NAMES[game.difficulty], (unsigned)game.days + 1);
    if (!failed)                        /* the far land too, so none of it pops up in play */
        far_update(&game.far, &game.world, FLOOR(game.player.x), FLOOR(game.player.z), FAR_ALL);
    if (!failed)
        render_arrived(&game.world);
    uint32_t gen_us = clock_catch_up(clock_us() - gen0, clock_rtc() - gen_rtc);
    glog_line(&glog, clock_ms(), "world made in %u ms%s", (unsigned)(gen_us / 1000u),
              failed ? ": not enough memory" : "");
    if (failed)
        return no_room();

    touchpad_info_t *pad = touchpad_getinfo();
    int pad_w = pad && pad->width ? pad->width : 2000;
    int had_contact = 0, last_x = 0, last_y = 0, scale = 2, ctrl_was = 0, var_was = 0;
    int plus_was = 0, minus_was = 0, mul_was = 0, div_was = 0, keys_held = ~0, menu_was = 1;
    int was_out = 0, was_hurt_health = game.health;
    Still still;                        /* the picture on the screen, and sharpening it */
    still_start(&still, SHARP_PARTS);
    /* the sharp picture shown (no HUD, perhaps no animals), and one being made */
    uint16_t *sharp_clean = sharp_room, *sharp_work = sharp_room + SCREEN_W * SCREEN_H;
    int draw_ms = 30;                   /* how long drawing the view took */
    unsigned idle_frames = 0;           /* frames the picture was left as it was */
    unsigned sharp_shown = 0;
    unsigned second = clock_rtc(), frames = 0;
    /* the game's step: the last frame's own time when there's a timer. (It used to be
     * worked out once a second from the frame rate, which lagged a second behind: opening
     * the Tab screen took frames from 111 to 9 ms while each still counted 111, so air and
     * health ran 13 times too fast; 2026-12-20 log.) */
    int dt = 100;
    uint32_t step_us = 0;               /* what whole ms leave over, kept for the next frame */
    /* checking the frame timer against the real-time clock */
    uint64_t tick_at_second = clock_has_timer() ? clock_ticks() : 0;
    unsigned rtc_seconds_seen = 0, tps_min = ~0u, tps_max = 0;
    unsigned saved_changes = game.changes, saved_at = clock_rtc();
    wait_release();                     /* the enter that chose doesn't place a block */
    uint32_t frame_start = clock_us();  /* after it: waiting for enter to lift isn't a frame */
    unsigned frame_rtc = clock_rtc();

    for (;;) {
        Input in = {0};
        /* keys that act once per press: the bag, and moving about in it */
        if (pressed(isKeyPressed(KEY_NSPIRE_ESC), 1, &keys_held)) {
            if (!game.bag_open && !game.map_open && !game.ending)
                break;
            in.back = 1;
        }
        in.bag = pressed(isKeyPressed(KEY_NSPIRE_TAB), 2, &keys_held);
        in.ok = pressed(isKeyPressed(KEY_NSPIRE_ENTER), 4, &keys_held);
        in.skip_time = pressed(isKeyPressed(KEY_NSPIRE_T), 128, &keys_held);
        in.view = pressed(isKeyPressed(KEY_NSPIRE_V), 256, &keys_held);
        in.nav_x = pressed(isKeyPressed(KEY_NSPIRE_6) || isKeyPressed(KEY_NSPIRE_RIGHT), 8, &keys_held) -
                   pressed(isKeyPressed(KEY_NSPIRE_4) || isKeyPressed(KEY_NSPIRE_LEFT), 16, &keys_held);
        in.nav_y = pressed(isKeyPressed(KEY_NSPIRE_2) || isKeyPressed(KEY_NSPIRE_DOWN), 32, &keys_held) -
                   pressed(isKeyPressed(KEY_NSPIRE_8) || isKeyPressed(KEY_NSPIRE_UP), 64, &keys_held);
        in.move_z = isKeyPressed(KEY_NSPIRE_8) - isKeyPressed(KEY_NSPIRE_2);
        in.move_x = isKeyPressed(KEY_NSPIRE_6) - isKeyPressed(KEY_NSPIRE_4);
        in.jump = isKeyPressed(KEY_NSPIRE_5);
        in.place_held = isKeyPressed(KEY_NSPIRE_ENTER);

        in.sneak = isKeyPressed(KEY_NSPIRE_SHIFT);
        in.turn_x = isKeyPressed(KEY_NSPIRE_9) - isKeyPressed(KEY_NSPIRE_7);
        in.turn_y = isKeyPressed(KEY_NSPIRE_3) - isKeyPressed(KEY_NSPIRE_1);

        if (game.bag_open && game.sign >= 0)
            sign_keys(&in);

        touchpad_report_t tp;
        if (touchpad_scan(&tp) == 0) {
            if (tp.contact && had_contact && !tp.pressed) {
                /* dragging across the whole pad turns you half way round */
                in.look_dx += (tp.x - last_x) * (ANGLE_STEPS / 2) / pad_w;
                in.look_dy += (tp.y - last_y) * (ANGLE_STEPS / 2) / pad_w;
            }
            had_contact = tp.contact;
            last_x = tp.x, last_y = tp.y;
            in.break_held = tp.pressed;
        }

        int plus = isKeyPressed(KEY_NSPIRE_PLUS), minus = isKeyPressed(KEY_NSPIRE_MINUS);
        in.hotbar_delta = (plus && !plus_was) - (minus && !minus_was);
        plus_was = plus, minus_was = minus;
        int mul = isKeyPressed(KEY_NSPIRE_MULTIPLY), dv = isKeyPressed(KEY_NSPIRE_DIVIDE);
        in.block_delta = (mul && !mul_was) - (dv && !div_was);
        mul_was = mul, div_was = dv;
        int ctrl = isKeyPressed(KEY_NSPIRE_CTRL), var = isKeyPressed(KEY_NSPIRE_VAR);
        if (ctrl && !ctrl_was)
            scale = 3 - scale;
        if (var && !var_was)
            game.show_info = !game.show_info;
        ctrl_was = ctrl, var_was = var;
        const int menu = isKeyPressed(KEY_NSPIRE_MENU);
        if (menu && !menu_was && !game.knocked_out && !game.travelling && !game.ending) {
            if (pause_menu(&scale, &saved_changes))
                break;                    /* save and quit: as Esc does */
            menu_was = 1, keys_held = ~0;
            still_forget(&still);         /* the menu is on the screen: draw the view again */
            game.bag_drawn = game.map_drawn = 0;
            frame_start = clock_us(), frame_rtc = clock_rtc();   /* the pause isn't a frame */
            continue;
        }
        menu_was = menu;

        uint32_t t_update = clock_us();
        game_update(&game, &in, dt);
        uint32_t t_draw = clock_us();
        /* Standing still: if the picture would be the one on
         * the screen, leave it there and nap for as long as drawing it took (clock_nap: the
         * processor halted between the OS's ticks), so the game keeps its pace and a pause
         * in play costs little battery. NO_STAND_STILL draws every frame as before. */
        uint32_t key[GAME_KEYS];
        game_picture_keys(&game, scale, key);
#ifndef NO_STAND_STILL
        const int plain = !game.bag_open && !game.map_open && !game.knocked_out && !game.travelling && !game.ending;
#else
        const int plain = 0;
#endif
        uint32_t t_blit;
        const int next = still_next(&still, key, plain, scale != 2 ? 0
                                    : render_light_ready() ? STILL_READY : STILL_WAIT);
        const int bag_still = game_bag_still(&game);       /* the Tab screen, nothing new in it */
        if (bag_still || next != STILL_DRAW)
            game_light_idle(&game);     /* dusk and dawn go on behind a still picture */
        switch (bag_still ? STILL_NAP : next) {
        case STILL_DRAW:
            if (chip_lay_for(render_pieces))
                fb = screen_buffer();
            game_draw(&game, fb, scale);
            t_blit = clock_us();
            /* the Tab screen and the knocked-out screen are drawn over the last picture */
            screen_show();
            draw_ms = clampi((int)((clock_us() - t_draw) / 1000u), 1, 100);
            break;
        case STILL_OVER:
            game_draw_over(&game, fb, sharp_clean, still.no_animals);
            t_blit = clock_us();
            screen_show();
            idle_frames++;
            break;
        case STILL_SHARPEN: {
            const int no_animals = game_draw_sharp(&game, sharp_work, still.part - 1, still.parts);
            if (still.part == still.parts) {
                uint16_t *t = sharp_clean;
                sharp_clean = sharp_work, sharp_work = t;
                still.no_animals = no_animals;
                game_draw_over(&game, fb, sharp_clean, no_animals);
                screen_show();
                sharp_shown++;
            }
            t_blit = clock_us();
            idle_frames++;
            break;
        }
        default:
            clock_nap(bag_still ? 15000u : (uint32_t)draw_ms * 1000u);
            t_blit = clock_us();
            idle_frames++;
            break;
        }
        uint32_t t_end = clock_us();

        frames++;
        unsigned now = clock_rtc();
        if (now != second) {
            game.fps = (int)frames;
            if (!clock_has_timer())     /* whole seconds only: share them out */
                dt = clampi(1000 / (frames ? (int)frames : 1), 15, 250);
            if (clock_has_timer()) {   /* keep checking the clock's speed */
                uint64_t t = clock_ticks();
                unsigned tps = (unsigned)(t - tick_at_second);
                tick_at_second = t;
                /* the first clock second started part way through, so skip it */
                if (++rtc_seconds_seen >= 2) {
                    tps_min = tps < tps_min ? tps : tps_min;
                    tps_max = tps > tps_max ? tps : tps_max;
                }
            }
            frames = 0;
            second = now;
        }

        FrameTimes ft;
        if (clock_has_timer()) {
            ft.update_us = t_draw - t_update;
            ft.draw_us = t_blit - t_draw;
            ft.blit_us = t_end - t_blit;
            ft.frame_us = t_end - frame_start;
            /* a frame so long the timer went all the way round: the real-time clock knows */
            uint32_t fixed = clock_catch_up(ft.frame_us, now - frame_rtc);
            if (fixed != ft.frame_us) {
                glog_line(&glog, clock_ms(), "the frame clock went round during a %u+ s frame",
                          (unsigned)(fixed / 1000000u));
                ft.frame_us = fixed;
            }
            /* whole ms, the fraction carried on (rounding 8.6 ms frames to 9 ran the
             * clock 4% fast: drowning went a point every 0.965 s; 2026-12-20 log) */
            step_us += ft.frame_us < 250000u ? ft.frame_us : 250000u;
            dt = (int)(step_us / 1000u);
            step_us -= (uint32_t)dt * 1000u;
            dt = clampi(dt, 1, 250);
        } else {                        /* whole seconds only: share them out evenly */
            ft.update_us = ft.draw_us = ft.blit_us = 0;
            ft.frame_us = 1000000u / (unsigned)(game.fps > 0 ? game.fps : 10);
        }
        frame_start = t_end;
        frame_rtc = now;
        glog_frame(&glog, &game, scale, clock_ms(), &ft, clock_has_timer() ? clock_us : 0);
        if (game.health < was_hurt_health)
            glog_line(&glog, clock_ms(), "hurt: health %d of %d", game.health, HEALTH_MAX);
        was_hurt_health = game.health;
        if (game.knocked_out != was_out)
            glog_line(&glog, clock_ms(), game.knocked_out ? "knocked out" : "woke up at the start");
        was_out = game.knocked_out;
        if (game.changes != saved_changes && now - saved_at >= AUTOSAVE_S) {
            save_world("autosave");
            saved_changes = game.changes, saved_at = clock_rtc();
            game.out_drawn = game.bag_drawn = game.map_drawn = 0;     /* the notice covered those screens */
            still_forget(&still);        /* and the view */
            frame_start = clock_us(), frame_rtc = clock_rtc();   /* not a slow frame */
        }
    }
    const int save_failed = save_world("quit") != 0;
    if (tps_max)
        glog_line(&glog, clock_ms(), "frame clock check: %u to %u counts a real second (%u at the "
                  "start)", tps_min, tps_max, (unsigned)clock_rate_hz());
    glog_line(&glog, clock_ms(), "screen: %u pictures replaced before the screen took them up; "
              "%u frames standing still (the picture left as it was, or sharpened: %u pictures "
              "sharpened)", screen_skipped(), idle_frames, sharp_shown);
    glog_close(&glog, clock_ms(), "esc pressed");
    clock_restore();
    game_free(&game);
    if (save_failed) {                  /* say so plainly rather than quit quietly */
        message("Your world wasn't saved", have_paths ? "Press Esc" : "No folder to save in - press Esc");
        wait_release();
        while (!isKeyPressed(KEY_NSPIRE_ESC))
            msleep(20);
    }
    leave_screen();
    lcd_init(SCR_TYPE_INVALID);         /* give the screen back to the OS */
    wait_release();                     /* don't let esc reach the OS on the way out */
    return 0;
}
