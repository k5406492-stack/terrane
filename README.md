# Terrane

A first-person 3D block-building game for the TI-Nspire CX II calculator, written in C for
[Ndless](https://github.com/ndless-nspire/Ndless).

![The title screen](docs/title.png)

| | |
|---|---|
| ![A gnarl in the pale woods at night](docs/gnarl.png) | ![Bees at their nest, and tumblers](docs/bees.png) |
| ![The blue forest of the Ember](docs/blue_forest.png) | ![The broken rock, low over the lava](docs/broken_rock.png) |
| ![Riding a wader over the lava](docs/wader.png) | ![White bears in the snow](docs/bears.png) |
| ![Through a spyglass](docs/spyglass.png) | ![Frogs in the marsh](docs/frogs.png) |
| ![The Blight, come down](docs/blight.png) | ![The Blight above you, shooting skulls](docs/blight_sky.png) |
| ![A beacon's light over the hills](docs/beacon.png) | ![Choosing what a beacon gives](docs/beacon_screen.png) |
| ![The raiders' mansion](docs/mansion.png) | ![A raider in its corridor](docs/mansion_raider.png) |
| ![A mushroom garden in the mansion](docs/mansion_garden.png) | ![The hall of a trial chamber](docs/chamber.png) |
| ![A trial: its cage sends zombies](docs/trial.png) | ![The gale](docs/gale.png) |
| ![Brushing off loose sand under a pyramid](docs/dig.png) | ![Pots made of sherds](docs/pots.png) |
| ![A village street](docs/village.png) | ![A village seen from above](docs/village_above.png) |
| ![Horses, one of them in armour](docs/horses.png) | ![Riding](docs/riding.png) |
| ![Raiders come into a village](docs/raid.png) | ![A villager's trades](docs/trading.png) |
| ![An End city on its island](docs/end_city.png) | ![The ship moored beside it](docs/end_ship.png) |
| ![In the temple under the sea, its elder ahead](docs/sea_temple.png) | ![A coral reef](docs/reef.png) |
| ![The hold in the Ember](docs/keep.png) | ![The hall of a fortress](docs/fortress_hall.png) |
| ![The buried city, its hunter awake](docs/city_dark.png) | ![Northern lights over snow](docs/aurora.png) |
| ![Foxes, cats and a wolf](docs/pets.png) | ![Parrots, and pets told to sit](docs/pets_sitting.png) |
| ![Paintings and item frames](docs/paintings.png) | ![Beds, rugs and boxes in colours](docs/beds.png) |
| ![Villagers and a wandering trader](docs/folk.png) | ![A rainbow after the rain](docs/rainbow.png) |
| ![A meadow in the wind](docs/meadow.png) | ![Kelp](docs/kelp.png) |
| ![The sun coming up over the sea](docs/sunrise.png) | ![Trees and toadstools mirrored in a pond](docs/mirror.png) |
| ![A lake and its shore](docs/lake.png) | ![Hills over the water at dusk](docs/dusk.png) |
| ![Clouds from below](docs/clouds.png) | ![Creatures and their shadows at sunset](docs/shadows.png) |
| ![A brewing stand at work](docs/brewing.png) | ![Brewing stands and a bed of ember wart](docs/brewing_stands.png) |
| ![Holding up a shield](docs/shield.png) | ![A loaded crossbow, and the potions at work](docs/crossbow.png) |
| ![The dragon over the World's End](docs/dragon.png) | ![The dragon on its fountain, breathing](docs/dragon_breath.png) |
| ![The gate in a stronghold, open](docs/end_gate.png) | ![A violet tower on an outer island](docs/end_tower.png) |
| ![Books in a stronghold](docs/stronghold.png) | ![Gliding over the sea on wings](docs/wings.png) |
| ![Minecarts on a track, one with a pig in it](docs/carts.png) | ![Water running down a hill](docs/stream.png) |
| ![Sand and gravel coming down](docs/falling_sand.png) | ![A waterfall](docs/waterfall.png) |
| ![A lush cave, with glow berries](docs/lush_cave.png) | ![An old mine](docs/mine.png) |
| ![Inside a crystal hollow](docs/crystals.png) | ![The buried city](docs/buried_city.png) |
| ![A dripstone cave](docs/dripstone.png) | ![What the horns in the dark wake](docs/horns.png) |
| ![Rowing a boat](docs/boat.png) | ![Fishing: bubbles come to the float](docs/fishing.png) |
| ![The map, with a lot of the world seen](docs/map.png) | ![A treasure map: the cross is where to dig](docs/treasure_map.png) |
| ![A desert pyramid](docs/pyramid.png) | ![A temple in the rainforest](docs/jungle_temple.png) |
| ![A raiders' outpost](docs/outpost.png) | ![A broken gate and its chest](docs/broken_gate.png) |
| ![Wheat, berries and glass by a house](docs/farm.png) | ![The sand showing through shallow water](docs/shallows.png) |
| ![Monsters in the woods at night](docs/night.png) | ![Lanterns lighting a village by night](docs/lamplight.png) |
| ![Wiring: a lever, spark dust, lamps, pistons and kegs](docs/wiring.png) | ![Wolves among the ice spires](docs/spires.png) |
| ![A portal in the Ember, and a tusker](docs/portal.png) | ![An Ember fortress, a drifter and a cinder wisp](docs/fortress.png) |
| ![The bag, with what you wear and the recipes](docs/bag.png) | ![Crafting at a workbench](docs/crafting.png) |
| ![Goats in a blossom grove](docs/blossom.png) | ![Everything there is, in creative](docs/creative.png) |
| ![A bone knight in the Netherglow](docs/hollow.png) | ![Rockets bursting at night](docs/rockets.png) |

![All the animals and monsters](docs/creatures.png)

![The items](docs/items.png)

(Drawn by the PC build, which runs the same game code, with the creatures put in place for the
picture; shown at twice the calculator's 320 x 240. A few of them (riding, the raid, the dragon, the old mine, the crystal hollow, the farm, the
map, the wiring and four of the buildings) were made with earlier versions, whose textures were a little different.)

## What's in it

- An endless world from a seed: seas, rivers, mountain ranges, canyons, caves, sixteen kinds of
  land and villages.
- Buildings to find: desert pyramids, rainforest temples, snow huts, raiders' outposts, wrecks and
  broken gates. Tall grass, ferns, flowers, canes and big trees grow thick (in worlds made with 2.3 or later).
- Land drawn out to 960 blocks, the shadows of trees, houses and hills moving with the sun, and torches and lanterns that light what is round them.
- Water you can see the bottom of near the shore, and that mirrors the land and the sky further out; a sky that
  glows where the sun rises and sets, clouds with a thickness, and a shadow under every creature on the ground.
- Weather: rain, snow that settles and goes again, thunderstorms, now and then a rainbow; phases of the moon and northern
  lights over cold land. Water and lava move, plants lean with the wind, and there are sparks, smoke, petals and ash.
- Survival (gather, craft, eat, mind the drops) or creative (any block, any time, and flying), on four levels from Peaceful to Hard.
- Up to five worlds, each with a name, a seed you can type, and a choice whether you keep your things when you die; 64 advancements.
- Hunger, food and cooking; a furnace that smelts ore; beds, torches and four sets of armour.
- Farming: till, sow and reap wheat, carrots, potatoes, melons and pumpkins, plant saplings, breed animals and shear sheep.
- Slabs and stairs of seventeen materials, walls, fences and gates, trapdoors, doors and ladders, signs you can write on; broken blocks drop small items; rain and snow.
- Tools that wear out, a bow and arrows, experience points, a rune table that spends them, and an anvil
  that joins runes and mends.
- Potions: a brewing stand turns three bottles at a time into any of fourteen, for healing, speed, strength, seeing in the
  dark and more. Spark dust makes them last, glow dust makes them stronger, and blast powder makes them ones to throw.
- A shield that stops blows and arrows from in front, and a crossbow that stays loaded until you shoot.
- Wiring: spark dust, levers, buttons, plates, repeaters, comparators, observers, lamps, pistons, hoppers, dispensers and
  kegs that blow up.
- Villagers who trade for amber: a workstation gives each its work, more trades open over five levels, and what is sold
  out comes back. A trader passes by now and then, and iron guards keep the village safe.
- Raids: strike down a raiders' captain, and the next village you enter is attacked in waves.
- Horses and donkeys to tame, ride, saddle and breed; wolves, cats, foxes and parrots to win over.
- To furnish a house: item frames, paintings, banners, armour stands, flower pots, campfires, beds and rugs in colours.
- Bees with nests, and hives you build for their honey; white bears, which leave you alone unless you go near a cub or
  strike one; frogs; tumblers in coats to suit their land; shellbacks that lay eggs in the sand.
- Thirty kinds of monsters in survival: zombies, skeletons, spiders, slimes, witches and more, at night, in
  caves, in deep water and in the two worlds below. Lanterns, villages and closed houses keep them
  away, and the Peaceful level stops them. A puffcap's burst breaks blocks. Make a sword
  before the first night: bare hands hardly hold them off.
- Tools and swords of wood, stone, iron, umbrite and emberite, a recipe book, a 2 x 2 grid in the bag and 3 x 3 at a workbench, and chests.
- Things that move: sand and gravel fall when you dig under them, water and lava run downhill and dry up when
  their source is taken away, and running water carries you, animals, drops and boats along.
- Minecarts for you or an animal: rails join into bends and slopes by themselves, and powered rails speed a
  cart up with a spark and stop it without one.
- A last world: throw a Seeker's Eye and follow it to a stronghold deep under the land, fill the gate's frames, and
  step out onto pale islands in a dark sky, where a dragon flies, healed by crystals on tall pillars. Beating it brings
  an ending and opens a gateway to cities on islands further out; some have a ship moored by them, with wings to glide on.
- A second boss you call yourself, the Blight: four ash sand in a T and three dark skulls on top. The night star it
  leaves makes a beacon, which stands on a pyramid of iron, gold or crystal blocks, lights up the sky and makes you
  quicker, tougher or stronger nearby.
- The gnarl, in the pale woods at night: it moves only while you don't look at it, and no blow hurts it while its heart
  beats in a tree nearby. Break the heart.
- Rockets: they push you along on your wings, load a crossbow, and burst over the land in colours.
- A spyglass that brings far land six times nearer.
- A raiders' mansion in the dark woods, three floors of rooms, and a map to it from a villager.
- Trial chambers deep underground: cages that send monsters at you two at a time, vaults to open with the keys
  they pay, and a mace that strikes harder the further you fall.
- Old things to brush out of loose sand and gravel, under pyramids, in ruins, by wrecks and in buried villages. The
  sherds among them make pots with pictures.
- Slippery ice, slime blocks that throw you back up, hay that softens a fall, and blasts that throw things about.
- Boats to row over the sea, and a map that fills in as you walk: it shows the villages you have found, your bed
  and where you started. A compass points back there.
- A sea with kelp, coral reefs and schools of fish, and a temple on its floor with an elder in it and a trident to be won.
- Fishing with a rod, and treasure maps (look in wrecks) that lead to a chest buried under a shore.
- Animals to feed, villagers who go about their work and go home at night, a twenty-minute day.
- A deep underground: 48 more layers down to bedrock, with slate ores, lava and lakes. In worlds made with 2.5
  or later also ravines, lush caves with glow berries, dripstone caves, crystal hollows, old mines and rooms with
  monster cages, and a buried city in the dark, where horns and sensors listen for your steps: sneak, or something wakes.
- A second world below, the Netherglow: stand in a ring of eight rift stones for two seconds.
- A third one, the Ember: build a frame of obsidian (4 wide, 5 high), light it with a lighter and
  stand in it. Lava, fortresses, a hold full of tuskers, and folk who barter for gold. In worlds begun with 3.2 or later
  also a blue forest and broken black rock. Saddle a wader, hold a fungus on a rod, and it carries you over the lava.
- Texture packs: `tools/make_textures.py` turns a pack you have (or your own PNGs) into
  `terrane_textures.tns`; put it beside the game. Creatures wear the pack's pictures too. None comes with it, and one made from somebody's pack is for yourself.
- A first-person view, or your character seen from behind or in front.
- Your world is saved when you quit, and every five minutes while you're building.

There is no sound (the calculator has no speaker).

## Playing it

You need a calculator with Ndless installed. **Tested only on a TI-Nspire CX II CAS with OS 6.4.0.74
and Ndless r2022**; other models and versions may or may not work.

1. Download `terrane.tns` from the [latest release](../../releases/latest).
2. Send it to any folder on the calculator, for example with the TI-Nspire software.
3. Open it. If the calculator says the format isn't supported, Ndless isn't running: start it again.

The game writes its worlds next to itself, the first as `terrane_world.tns`. Worlds from older versions
open in this one, but once it has saved a world, no older version can open it any more: keep a copy if you
want to go back. New kinds of places come only in new worlds: the Ember's blue forest and
broken rock in worlds begun with 3.2 or later, the mansion, trial chambers and things to dig up
in worlds begun with 3.1 or later, and End cities, the temple under the sea, the hold and furnished village
houses in worlds begun with 3.0 or later.

The CX II runs at a lower clock after a USB cable has been plugged in. If the game feels slow,
unplug the cable and turn the calculator off and on.

| Key | What it does |
|---|---|
| Touchpad | drag to look, click to break (hold it) or to strike a monster |
| 8 4 6 2 | walk; 8 twice quickly to run |
| Shift, held | sneak: slowly, and never over an edge; down while flying; hold on to a ladder or a vine |
| 5 | jump, swim up, climb; in creative, twice quickly to fly and again to stop |
| Enter | place a block; use a door, bed, chest, lever, workbench, furnace, brewing stand or rune table; trade with a villager; feed, milk or shear an animal; put on armour |
| Enter, with a boat, rod or map | put the boat on water, and again to get in; throw the line, and pull it in when the float dips; look at the map |
| 8 4 6 2, in a boat | row and steer; Shift gets out |
| Enter, with a minecart | put it on rails, and again to get in (with an animal in it: let that out) |
| 8 4 6 2, in a minecart | 8 and 2 give it a push the way you look, 4 and 6 turn your head; Shift gets out |
| Enter, on a horse or donkey | get on (a wild one throws you until it trusts you) |
| 8 4 6 2, riding | trot and steer, with a saddle; 8 twice quickly to gallop; hold 5 and let go to leap; Shift gets off |
| Enter, riding a wader, with a fungus on a rod | faster for a while (it goes where you look as long as you hold the rod) |
| Enter, on a pet of yours | sit, or come along again; with Shift, a parrot gets on your shoulder |
| Letters, at a sign or a world's name | write |
| Enter, with a Seeker's Eye or a pearl | throw it: the eye flies towards a stronghold, the pearl takes you where it lands |
| 5 in a fall, with wings on | glide: look down to go faster, up to climb |
| Enter, at glow berries | pick them; with berries in hand, at the underside of a block: plant them |
| Enter, held | eat; drink; draw the bow (let go to shoot) |
| Enter, held, with a crossbow | load it; then a press shoots |
| Enter, held, with a brush | brush off loose sand or gravel, until what lies in it comes out |
| Enter, with a rocket | on your wings: a push; else at a block: it goes up and bursts. Beside a crossbow in the hotbar it is what gets loaded |
| Enter, held, with a spyglass | look through it |
| Enter, with shears or a bottle, at a nest or hive full of honey | take honeycomb, or honey (a campfire under it keeps the bees calm) |
| Enter, with a wind charge | throw it: at your feet it throws you up |
| Enter, at a beacon | choose what it gives |
| Enter, held, with a sword | block, if a shield is on your arm (put it there with Enter, or in the bag) |
| Enter, with a bottle | fill it at water; throw a potion made to be thrown |
| Shift + Enter | place a block against a chest |
| + and - | next and previous slot |
| Tab | the bag and recipes; in creative, everything there is |
| × and ÷ | creative: next and previous tab of that list; the next thing in your hand while it is closed |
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
  and toolchain on your `PATH`, `gcc-arm-linux-gnueabi`, which compiles the renderer, and `python3`. `make`
  builds `build/terrane.tns`.
- `tools/build.sh` builds everything and runs the groups of tests side by side.

All the art is made by scripts: `art/` draws the textures, items and creatures (Python with PySide6),
and `tools/gen_assets.py` and `tools/gen_title.py` (Pillow) turn pictures into C. The results are
in `src/`, so you only need them to change the art.

How it draws: a ray for each 2 x 2 pixels while you move and one for each pixel when you stand
still, through a grid of blocks, in fixed-point maths, as the calculator has no graphics chip and
no floating-point unit. `src/render.c` tells the rest.

## Licence

Terrane is under the [MIT licence](LICENSE). The ready-made program also contains parts of the
Ndless SDK and the C library, under their own licences: see [THIRD_PARTY.md](THIRD_PARTY.md).

Terrane is an original game with its own code and art: the look follows the block games it is
inspired by, but none of their files or pictures are in it. It is not an official Minecraft product,
and it is not approved by or associated with Mojang, Microsoft or Texas Instruments.
