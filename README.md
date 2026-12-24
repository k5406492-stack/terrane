# Terrane

A first-person 3D block-building game for the TI-Nspire CX II calculator, written in C for
[Ndless](https://github.com/ndless-nspire/Ndless).

![The title screen](docs/title.png)

| | |
|---|---|
| ![A village by day](docs/village.png) | ![The same kind of place at night](docs/night.png) |
| ![A river from above](docs/river.png) | ![Crafting](docs/crafting.png) |
| ![Dusk over a snowy village](docs/snow_dusk.png) | ![The Hollow](docs/hollow.png) |

![The sixteen monsters, and four places they live](docs/monsters.png)

(Drawn by the PC build, which runs the same game code; most of them at twice the calculator's
320 x 240.)

## What's in it

- An endless world from a seed: seas, rivers, mountain ranges, canyons, caves, eleven kinds of land
  and villages.
- Survival (gather, craft, mind the drops) or creative (any block, any time).
- Sixteen monsters in survival: zombies, skeletons, spiders, slimes, witches and more, at night, in
  caves, in deep water and in the Hollow. Lanterns, villages and closed houses keep them away, and
  MONSTERS: OFF in the options stops them. Make a sword before the first night: bare hands hardly
  hold them off.
- Tools and swords of wood, stone, iron and umbrite, a 3 x 3 crafting grid with a recipe book, and chests.
- Animals to feed, villagers who go about their work and go home at night, a ten-minute day.
- A second world below, the Hollow: stand in a ring of eight rift stones for two seconds.
- A first-person view, or your character seen from behind or in front.
- Your world is saved when you quit, and every five minutes while you're building.

There is no sound (the calculator has no speaker).

## Playing it

You need a calculator with Ndless installed. **Tested only on a TI-Nspire CX II CAS with OS 6.4.0.74
and Ndless r2022**; other models and versions may or may not work.

1. Download `terrane.tns` from the [latest release](../../releases/latest).
2. Send it to any folder on the calculator, for example with the TI-Nspire software.
3. Open it. If the calculator says the format isn't supported, Ndless isn't running: start it again.

The game writes its world next to itself, as `terrane_world.tns`. Starting a new world keeps the
one before as `terrane_world_old.tns`. Worlds from versions 1.0 and 1.1 open in 1.1.1, but once you
have saved with a sword in the world, 1.0 can't open it any more.

The CX II runs at a lower clock after a USB cable has been plugged in. If the game feels slow,
unplug the cable and turn the calculator off and on.

| Key | What it does |
|---|---|
| Touchpad | drag to look, click to break (hold it) or to strike a monster |
| 8 4 6 2 | walk; 8 twice quickly, or Shift with 8, to run |
| 5 | jump, swim up |
| Enter | place a block, open a chest, feed an animal |
| Shift + Enter | place a block against a chest |
| + and - | next and previous slot |
| Tab | the bag and recipes; in creative, every block |
| 7 9 1 3 | turn left and right, look down and up |
| V | the camera: your eyes, behind you, in front of you |
| T | creative: move the time of day on |
| Ctrl | full or half detail |
| Menu | pause, options, save |
| Esc | save and quit |

## Building it

On Linux, or Ubuntu under WSL:

- **PC version and tests:** `gcc`, `make` and `libsdl2-dev`. `make pc` builds `build/terrane_pc`
  (keys at the top of [pc/main_sdl.c](pc/main_sdl.c)); `make test` runs the engine's tests.
- **Calculator version:** the [Ndless SDK](https://github.com/ndless-nspire/Ndless) with its `bin`
  and toolchain on your `PATH`, and `gcc-arm-linux-gnueabi`, which compiles the renderer. `make`
  builds `build/terrane.tns`.
- `tools/build.sh` builds everything and runs the groups of tests side by side.

All the art is made by scripts: `art/` draws the textures, items and skins (Python with PySide6),
and `tools/gen_assets.py` and `tools/gen_title.py` (Pillow) turn pictures into C. The results are
in `src/`, so you only need them to change the art.

How it draws: a ray for each 2 x 2 pixels while you move and one for each pixel when you stand
still, through a grid of blocks, in fixed-point maths, as the calculator has no graphics chip and
no floating-point unit. `src/render.c` tells the rest.

## Licence

Terrane is under the [MIT licence](LICENSE). The ready-made program also contains parts of the
Ndless SDK and the C library, under their own licences: see [THIRD_PARTY.md](THIRD_PARTY.md).

Terrane is an original game with its own code and art. It is not an official Minecraft product, and
it is not approved by or associated with Mojang, Microsoft or Texas Instruments.
