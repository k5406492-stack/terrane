/* Terrane test window for the PC: the same game code as the calculator, shown 3x larger.
 *
 *   W A S D  or keypad 8 4 6 2: walk       Space or keypad 5: jump
 *   W twice quickly: run; left Shift: sneak
 *   arrow keys: look (like the touchpad)   click in the window: mouse look (F2 lets go)
 *   Tab: the bag and recipes (creative: every block); in it arrows or WASD, Enter, Esc,
 *        X or keypad *: make many / send across, +: put one, /: put half
 *   left mouse or C: break                 right mouse or Enter: place
 *   Q / E: change the slot's block (creative)
 *   1-9 or wheel or + -: hotbar             F1: half detail   F3: position   Esc: save, quit
 *   V or F5: the camera: your eyes, behind you, in front of you
 *   P or the Menu key: pause (resume, save now, detail, shading, step sway, view, position,
 *      save and quit)
 *
 *   terrane_pc [--seed N] [--scale 1|2] [--frames N] [--log FILE]
 *   (--frames: run N frames and exit; --log: the game log, default terrane_log.txt)
 *
 * Played by hand it starts on the title screen and saves the world next to itself as
 * terrane_world.tns, as the calculator does (savefile.h); --seed skips the title screen
 * for a new world with that seed (--creative: in creative). Scripted runs (--frames)
 * play creative and neither read nor write a save.
 */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/draw.h"
#include "../src/game.h"
#include "../src/gamelog.h"
#include "../src/save.h"
#include "../src/savefile.h"
#include "../src/worlds.h"
#include "../src/title.h"
#include "../src/pause.h"

static uint16_t fb[SCREEN_W * SCREEN_H];
static Game game;
static GameLog glog;
static Uint64 t0;

static uint32_t clock_us(void)
{
    return (uint32_t)((SDL_GetPerformanceCounter() - t0) * 1000000u / SDL_GetPerformanceFrequency());
}

static SDL_Renderer *ren;
static SDL_Texture *tex;
static SavePaths paths;
static int have_paths;

static void show(void)
{
    SDL_UpdateTexture(tex, 0, fb, SCREEN_W * 2);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, 0, 0);
    SDL_RenderPresent(ren);
}

/* TITLE_PLAY, TITLE_NEW or TITLE_QUIT */
static int title_screen(Title *t, const char *self)
{
    for (;;) {
        title_draw(fb, t);
        show();
        SDL_Event e;
        while (SDL_WaitEventTimeout(&e, 50)) {
            if (e.type == SDL_QUIT)
                return TITLE_QUIT;
            if (e.type != SDL_KEYDOWN || e.key.repeat)
                continue;
            const SDL_Keycode k = e.key.keysym.sym;
            const int typing = title_typing(t);
            const int key = k == SDLK_UP || (!typing && (k == SDLK_KP_8 || k == SDLK_w)) ? TK_UP
                          : k == SDLK_DOWN || (!typing && (k == SDLK_KP_2 || k == SDLK_s)) ? TK_DOWN
                          : k == SDLK_LEFT ? TK_LEFT : k == SDLK_RIGHT ? TK_RIGHT
                          : k == SDLK_RETURN || k == SDLK_KP_ENTER ? TK_OK
                          : k == SDLK_ESCAPE ? TK_BACK : 0;
            const int letter = k == SDLK_BACKSPACE ? '\b' : k >= ' ' && k <= '~' ? (int)k - (k >= 'a' && k <= 'z' && (e.key.keysym.mod & KMOD_SHIFT) ? 32 : 0) : 0;
            const int r = title_key(t, key, key || !typing ? 0 : letter);
            if (r >= TITLE_RENAME)
                worlds_do(t, self, r);
            else if (r)
                return r;
            break;
        }
    }
}

static int save_world(const char *why)
{
    if (!have_paths)
        return -1;
    title_notice(fb, "Saving...");
    show();
    const uint32_t a = clock_us();
    const long size = save_size(&game);
    uint8_t *buf = malloc((size_t)size);
    const int rc = buf ? savefile_write(&paths, buf, save_write(&game, buf)) : -4;
    free(buf);
    glog_line(&glog, clock_us() / 1000, "%s: saved %ld bytes, %d blocks changed, in %u ms%s", why,
              size, world_edit_count(&game.world), (clock_us() - a) / 1000,
              rc ? ": not saved" : "");
    if (rc)
        fprintf(stderr, "the world wasn't saved (%d): %s\n", rc, paths.save);
    return rc;
}

/* The pause menu, as on the calculator: 0 back to the game, 1 save and quit. */
static int pause_menu(int *scale, int saving, unsigned *saved_changes)
{
    Pause p = {0};
    p.full_detail = *scale == 1;
    p.shading = render_ao;
    glog_line(&glog, clock_us() / 1000, "paused");
    int world = 1;
    for (;;) {
        if (world) {
            game.bag_drawn = 0;
            game_draw_plain(&game, fb, *scale);
            pause_dim(fb);
            world = 0;
        }
        pause_draw(fb, &p, &game);
        show();
        SDL_Event e;
        int key = 0;
        while (!key && SDL_WaitEvent(&e)) {
            if (e.type == SDL_QUIT)
                return 1;
            if (e.type != SDL_KEYDOWN || e.key.repeat)
                continue;
            const SDL_Keycode k = e.key.keysym.sym;
            key = k == SDLK_UP || k == SDLK_KP_8 || k == SDLK_w ? TK_UP
                : k == SDLK_DOWN || k == SDLK_KP_2 || k == SDLK_s ? TK_DOWN
                : k == SDLK_RETURN || k == SDLK_KP_ENTER ? TK_OK
                : k == SDLK_LEFT || k == SDLK_KP_4 || k == SDLK_a ? TK_LEFT
                : k == SDLK_RIGHT || k == SDLK_KP_6 || k == SDLK_d ? TK_RIGHT
                : k == SDLK_ESCAPE || k == SDLK_p || k == SDLK_APPLICATION ? TK_BACK : 0;
        }
        switch (pause_key(&p, key)) {
        case PAUSE_RESUME:
            glog_line(&glog, clock_us() / 1000, "back to the game");
            return 0;
        case PAUSE_SAVE:
            if (saving && save_world("menu") == 0) {
                p.message = "Saved";
                *saved_changes = game.changes;
            } else {
                p.message = saving ? "Not saved!" : "Can't save here";
            }
            world = 1;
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
            return 1;
        case PAUSE_TURNED:
            world = 1;
            break;
        default:
            break;
        }
    }
}

int main(int argc, char **argv)
{
    uint32_t seed = 20261218u;
    int scale = 1, max_frames = 0, seed_given = 0, mode = MODE_SURVIVAL;
    const char *log_path = "terrane_log.txt";
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--creative"))
            mode = MODE_CREATIVE;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--creative")) {
            i--;
            continue;
        }
        if (!strcmp(argv[i], "--seed")) seed = (uint32_t)strtoul(argv[i + 1], 0, 10), seed_given = 1;
        else if (!strcmp(argv[i], "--scale")) scale = atoi(argv[i + 1]) == 2 ? 2 : 1;
        else if (!strcmp(argv[i], "--frames")) max_frames = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--log")) log_path = argv[i + 1];
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Window *win = SDL_CreateWindow("Terrane (PC test window)", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, SCREEN_W * 3, SCREEN_H * 3,
                                       SDL_WINDOW_RESIZABLE);
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : 0;
    if (!ren && win)
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565,
                                               SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H) : 0;
    if (!tex) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_RenderSetLogicalSize(ren, SCREEN_W, SCREEN_H);

    t0 = SDL_GetPerformanceCounter();
    glog_open(&glog, log_path);
    glog_line(&glog, 0, "Terrane %s (PC test window), seed %u, view %d blocks", TERRANE_BUILD,
              (unsigned)seed, VIEW_BLOCKS);
    const int saving = !max_frames && !seed_given;
    if (max_frames)
        mode = MODE_CREATIVE;           /* the scripted walk builds and digs at once */
    have_paths = saving && savefile_paths(&paths, argv[0]) == 0;
    SavePaths here;
    const int pictures = savefile_paths(&here, argv[0]) == 0 ? savefile_textures(&here) : 0;
    if (pictures)
        glog_line(&glog, 0, "texture pack: %d pictures", pictures);
    int choice = 0;
    Title t;
    uint8_t *save = 0;
    long save_len = 0;
    if (saving) {
        t = (Title){.picture = (unsigned)SDL_GetPerformanceCounter() >> 4, .splash = (unsigned)SDL_GetPerformanceCounter() >> 9};
        int which;
        if (have_paths)
            worlds_look(&t, argv[0]);
        choice = title_screen(&t, argv[0]);
        if (choice == TITLE_QUIT) {
            glog_close(&glog, clock_us() / 1000, "esc on the title screen");
            SDL_Quit();
            return 0;
        }
        savefile_world(&paths, argv[0], t.at);
        if (choice == TITLE_PLAY)
            savefile_find(&paths, &save, &save_len, &which);
    }
    uint32_t gen0 = clock_us();
    if (choice ? worlds_start(&game, &t, choice, save, save_len, (uint32_t)SDL_GetPerformanceCounter() * 2654435761u) : game_init(&game, seed, mode)) {
        fprintf(stderr, "not enough memory for the world\n");
        glog_close(&glog, clock_us() / 1000, "not enough memory");
        return 1;
    }
    free(save);
    glog_line(&glog, clock_us() / 1000, "world made in %u ms, seed %u%s", (clock_us() - gen0) / 1000,
              (unsigned)game.world.seed, choice == TITLE_PLAY ? " (saved world)" : "");
    unsigned saved_changes = 0;
    Uint64 saved_at = SDL_GetTicks64();
    uint32_t frame_start = clock_us();
    int running = 1, mouse_look = 0, frames = 0, fps_frames = 0;
    Uint64 last = SDL_GetTicks64(), fps_start = last;
    while (running) {
        Input in = {0};
        int mouse_dx = 0, mouse_dy = 0;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT)
                running = 0;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                SDL_Keycode k = e.key.keysym.sym;
                if (game.bag_open || game.map_open || game.knocked_out || game.ending) {   /* the Tab screen's keys */
                    if (k == SDLK_ESCAPE && (game.bag_open || game.map_open || game.ending)) in.back = 1;
                    else if (k == SDLK_ESCAPE) running = 0;
                    else if (k == SDLK_TAB) in.bag = 1;
                    else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) in.ok = 1;
                    else if (k == SDLK_LEFT || k == SDLK_a || k == SDLK_KP_4) in.nav_x = -1;
                    else if (k == SDLK_RIGHT || k == SDLK_d || k == SDLK_KP_6) in.nav_x = 1;
                    else if (k == SDLK_UP || k == SDLK_w || k == SDLK_KP_8) in.nav_y = -1;
                    else if (k == SDLK_DOWN || k == SDLK_s || k == SDLK_KP_2) in.nav_y = 1;
                    else if (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS) in.hotbar_delta = 1;
                    else if (k == SDLK_MINUS || k == SDLK_KP_MINUS) in.hotbar_delta = -1;
                    else if (k == SDLK_x || k == SDLK_KP_MULTIPLY) in.block_delta = 1;
                    else if (k == SDLK_SLASH || k == SDLK_KP_DIVIDE) in.block_delta = -1;
                    continue;
                }
                if (k == SDLK_ESCAPE) running = 0;
                else if ((k == SDLK_p || k == SDLK_APPLICATION) && !game.travelling) {
                    mouse_look = 0;
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                    if (pause_menu(&scale, saving, &saved_changes))
                        running = 0;
                    game.bag_drawn = 0;
                    last = SDL_GetTicks64();      /* the pause isn't a frame */
                    frame_start = clock_us();
                }
                else if (k == SDLK_TAB) {
                    in.bag = 1;
                    mouse_look = 0;
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                }
                else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) in.ok = 1;
                else if (k == SDLK_F2) { mouse_look = 0; SDL_SetRelativeMouseMode(SDL_FALSE); }
                else if (k == SDLK_F1) scale = 3 - scale;
                else if (k == SDLK_F3) game.show_info = !game.show_info;
                else if (k == SDLK_t) in.skip_time = 1;
                else if (k == SDLK_v || k == SDLK_F5) in.view = 1;
                else if (k >= SDLK_1 && k <= SDLK_9) in.hotbar_slot = k - SDLK_1 + 1;
                else if (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS) in.hotbar_delta = 1;
                else if (k == SDLK_MINUS || k == SDLK_KP_MINUS) in.hotbar_delta = -1;
                else if (k == SDLK_e || k == SDLK_RIGHTBRACKET) in.block_delta = 1;
                else if (k == SDLK_q || k == SDLK_LEFTBRACKET) in.block_delta = -1;
            } else if (e.type == SDL_MOUSEBUTTONDOWN && !mouse_look && !game.bag_open && !game.map_open) {
                mouse_look = 1;
                SDL_SetRelativeMouseMode(SDL_TRUE);
            } else if (e.type == SDL_MOUSEBUTTONDOWN && mouse_look && e.button.button == SDL_BUTTON_RIGHT) {
                in.ok = 1;                /* (as Enter: it opens a chest) */
            } else if (e.type == SDL_MOUSEMOTION && mouse_look) {
                mouse_dx += e.motion.xrel;
                mouse_dy += e.motion.yrel;
            } else if (e.type == SDL_MOUSEWHEEL) {
                in.hotbar_delta = e.wheel.y > 0 ? -1 : e.wheel.y < 0 ? 1 : 0;
            }
        }
        const Uint8 *key = SDL_GetKeyboardState(0);
        Uint32 buttons = mouse_look ? SDL_GetMouseState(0, 0) : 0;
        Uint64 now = SDL_GetTicks64();
        int dt = max_frames ? 50 : (int)(now - last);
        last = now;

        in.move_z = (key[SDL_SCANCODE_W] || key[SDL_SCANCODE_KP_8]) -
                    (key[SDL_SCANCODE_S] || key[SDL_SCANCODE_KP_2]);
        in.move_x = (key[SDL_SCANCODE_D] || key[SDL_SCANCODE_KP_6]) -
                    (key[SDL_SCANCODE_A] || key[SDL_SCANCODE_KP_4]);
        in.jump = key[SDL_SCANCODE_SPACE] || key[SDL_SCANCODE_KP_5];
        in.break_held = key[SDL_SCANCODE_C] || (buttons & SDL_BUTTON_LMASK);
        in.place_held = key[SDL_SCANCODE_RETURN] || key[SDL_SCANCODE_KP_ENTER] ||
                        (buttons & SDL_BUTTON_RMASK);
        in.sneak = key[SDL_SCANCODE_LSHIFT];
        in.turn_x = key[SDL_SCANCODE_RIGHT] - key[SDL_SCANCODE_LEFT];
        in.turn_y = key[SDL_SCANCODE_UP] - key[SDL_SCANCODE_DOWN];
        in.look_dx = mouse_dx * 3, in.look_dy = -mouse_dy * 3;
        if (max_frames) {                 /* scripted run: walk, turn, jump, dig, build */
            in.move_z = 1;
            in.look_dx = frames % 40 < 20 ? 8 : -8;
            in.jump = frames % 25 == 0;
            in.break_held = frames % 30 == 10;
            in.place_held = frames % 30 == 20;
        }

        uint32_t t_update = clock_us();
        game_update(&game, &in, dt);
        uint32_t t_draw = clock_us();
        game_draw(&game, fb, scale);
        uint32_t t_blit = clock_us();
        show();
        uint32_t t_end = clock_us();
        FrameTimes ft = {t_draw - t_update, t_blit - t_draw, t_end - t_blit, t_end - frame_start};
        frame_start = t_end;
        glog_frame(&glog, &game, scale, t_end / 1000, &ft, clock_us);

        frames++, fps_frames++;
        if (now - fps_start >= 1000) {
            game.fps = fps_frames;
            fps_frames = 0;
            fps_start = now;
        }
        if (max_frames && frames >= max_frames)
            running = 0;
        if (saving && game.changes != saved_changes && now - saved_at >= 300000) {
            save_world("autosave");
            saved_changes = game.changes, saved_at = SDL_GetTicks64();
        }
    }
    if (saving)
        save_world("quit");
    if (max_frames)
        printf("ran %d frames; player at %d %d %d\n", frames, FLOOR(game.player.x),
               FLOOR(game.player.y), FLOOR(game.player.z));
    glog_close(&glog, clock_us() / 1000, max_frames ? "frames done" : "window closed");
    game_free(&game);
    SDL_Quit();
    return 0;
}
