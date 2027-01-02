# Terrane. Run inside Ubuntu (WSL) with the Ndless SDK on PATH (see README.md).
#   make            build/terrane.tns, terrane_hello.tns and terrane_bench.tns for the calculator
#   make bench2     build/terrane_bench2.tns: the benchmark with rays flying over 2 x 2 patches
#   make pc         build/terrane_pc (test window) and build/shot (pictures)
#   make test       engine tests with the address/undefined-behaviour checkers
#   make bench      build/bench for ARM926 Linux, to time under QEMU (tools/speed.sh)
#   make clean

ENGINE = src/assets.c src/draw.c src/world.c src/worldgen.c src/render.c src/player.c src/game.c \
         src/gamelog.c src/ticker.c src/save.c src/savefile.c src/title.c src/title_art.c src/items.c src/bag.c src/ui.c src/icons.c \
         src/daytime.c src/water.c src/animals.c src/foes.c src/caves.c src/pause.c src/far.c src/light.c src/lamps.c src/still.c \
         src/hand.c src/chips.c src/motes.c src/storm.c src/you.c src/chests.c src/village.c src/turn.c src/skins.c src/shapes.c src/sprites.c src/furnace.c src/drops.c src/growth.c src/weather.c src/arrows.c src/spark.c src/textures.c src/creatures.c src/boat.c src/horse.c src/pets.c src/raid.c src/temple.c src/city.c src/map.c src/fish.c src/hunt.c src/falling.c src/cart.c src/gate.c src/dragon.c src/beacons.c src/blight.c src/ending.c src/brew.c src/signs.c src/fixtures.c src/home.c src/trove.c src/trials.c src/mansion.c src/wilds.c src/folk.c src/runes.c src/machines.c src/deeds.c src/worlds.c
HELLO  = src/assets.c src/draw.c src/hello_draw.c
HDRS   = $(wildcard src/*.h)
# (the checkout is shared with Windows git: match its line-ending and file-mode view)
BUILD_ID := $(shell git -c core.filemode=false -c core.autocrlf=true describe --always --dirty 2>/dev/null || echo unknown)
WARN   = -Wall -Wextra -Werror -std=c11 -DTERRANE_BUILD='"$(BUILD_ID)"'
# build/build_id.txt changes only when BUILD_ID does, so the files that print it are compiled
# again then (otherwise a log can name an older commit than the program it came from)
$(shell mkdir -p build; [ "$$(cat build/build_id.txt 2>/dev/null)" = "$(BUILD_ID)" ] || echo "$(BUILD_ID)" > build/build_id.txt)

# --- calculator ---------------------------------------------------------------------------
NSP_CFLAGS = $(WARN) -O2 -marm -falign-functions=32
# lcd_blit converts for 240x320 (HW-W) screens, so the programs support both
ZEHN = --author "Terrane" --version 1 --240x320-support true --uses-lcd-blit true

all: build/terrane.tns build/terrane_hello.tns build/terrane_bench.tns

build/nspire/%.o: src/%.c $(HDRS)
	@mkdir -p $(@D)
	nspire-gcc $(NSP_CFLAGS) -c $< -o $@

# The renderer is built by Ubuntu's GCC 15 rather than the SDK's GCC 14. It calls no C library but memset,
# so the object links into the Ndless program like the others; its flags make it match
# them: no position-independent code, no stack checks or fortified calls (glibc's), and
# small enums as arm-none-eabi uses (the linker warns if they differ).
GCC15 = arm-linux-gnueabi-gcc
GCC15_FLAGS = $(WARN) -O2 -marm -mcpu=arm926ej-s -D_TINSPIRE -fno-pie -fno-pic -fshort-enums \
              -fno-stack-protector -fno-stack-clash-protection -U_FORTIFY_SOURCE \
              -D_FORTIFY_SOURCE=0 -fno-asynchronous-unwind-tables -fno-unwind-tables
# ... and its busiest functions are put together in one piece that can run from the on-chip memory (tools/chip_code.py)
build/nspire/render.o: src/render.c $(HDRS) tools/chip_code.py tools/chip_code.txt
	@mkdir -p $(@D)
	$(GCC15) $(GCC15_FLAGS) -DCHIP_CODE -ffunction-sections -falign-functions=32 -S $< -o build/nspire/render_c.s
	python3 tools/chip_code.py tools/chip_code.txt build/nspire/render_c.s build/nspire/render.s
	$(GCC15) -c -mcpu=arm926ej-s build/nspire/render.s -o $@

build/nspire/main_game_nspire.o build/nspire/main_bench_nspire.o \
build/nspire_fly2/main_bench_nspire.o: build/build_id.txt

build/terrane.elf: $(ENGINE:src/%.c=build/nspire/%.o) build/nspire/clock_nspire.o \
                  build/nspire/screen_nspire.o build/nspire/onchip_nspire.o build/nspire/chipcode_nspire.o build/nspire/main_game_nspire.o
	nspire-ld $^ -o $@ -Wl,--gc-sections

# other renderers for the benchmark to compare: render.c built again and renamed (each
# adds 3.8 MB of light tables; see main_bench_nspire.c)
rename = -Drender_world=rw_$(1) -Drender_init=ri_$(1) -Drender_inverse=rinv_$(1) \
         -Dcamera_forward=cf_$(1) -Drender_skip_empty=rse_$(1) -Drender_table_sum=rts_$(1) \
         -Drender_set_day=rsd_$(1) -Drender_set_storm=rsts_$(1) -Drender_set_realm=rsr_$(1) -Drender_day_now=rdn_$(1) \
         -Drender_day_work=rdw_$(1) -Drender_cave_ready=rcr_$(1) -Drender_set_boxes=rsb_$(1) -Drender_set_crack=rscr_$(1) -Drender_spot=rspot_$(1) \
         -Drender_boxes_drawn=rbd_$(1) -Drender_shapes_drawn=rshd_$(1) -Drender_set_sprites=rss_$(1) -Drender_fill=rfill_$(1) -Drender_ao=rao_$(1) -Drender_sheen=rsheen_$(1) -Drender_clouds=rcl_$(1) \
         -Drender_day_settled=rdset_$(1) -Drender_ball_seen=rbs_$(1) -Drender_set_far=rsfar_$(1) -Drender_world_part=rwp_$(1) -Drender_sky_shown=rss_$(1) -Drender_boxes_later=rbl_$(1) -Drender_boxes_left=rbleft_$(1) -Drender_boxes_over=rbo_$(1) -Drender_view=rview_$(1) -Drender_far_part=rfpart_$(1) -Drender_light_at=rla_$(1) -Drender_sharp_ready=rsr2_$(1) \
         -Drender_day_idle=rdi_$(1) -Drender_light_shown=rls_$(1) -Drender_light_ready=rlr_$(1) -Drender_hot=rhot_$(1) -Drender_hot_size=rhsz_$(1)

# A trial renderer timed beside the game's in the benchmark:
# render.c built again with VARIANT's flags (by VCC, nspire-gcc unless given) and renamed.
# A VNAME starting with ~ draws a different picture on purpose: the log counts the pixels.
#   make build/terrane_bench.tns VARIANT="-DFILL_RAYS" VNAME="~fill"
VARIANT ?=
VNAME ?= var
VCC ?= $(GCC15)
VCFLAGS ?= $(GCC15_FLAGS)
VSTAMP = $(VCC) $(VCFLAGS) $(VARIANT) $(VNAME)
$(shell mkdir -p build; [ "$$(cat build/variant.txt 2>/dev/null)" = "$(VSTAMP)" ] || echo "$(VSTAMP)" > build/variant.txt)
ifneq ($(strip $(VARIANT)),)
BENCH_VAR_O = build/nspire/render_var.o
build/nspire/main_bench_nspire.o: NSP_CFLAGS += -DBENCH_VARIANT='"$(VNAME)"'
endif
# make build/terrane_bench.tns MEM=1: only whether there is room for the world
ifneq ($(strip $(MEM)),)
build/nspire/main_bench_nspire.o: NSP_CFLAGS += -DBENCH_MEM
endif
# make build/terrane_bench.tns PONDS=1: only the ponds and the Netherglow
ifneq ($(strip $(PONDS)),)
build/nspire/main_bench_nspire.o: NSP_CFLAGS += -DBENCH_PONDS
endif

# make build/terrane_bench.tns MOVING=1: only what moves (2.6)
ifneq ($(strip $(MOVING)),)
build/nspire/main_bench_nspire.o: NSP_CFLAGS += -DBENCH_MOVING
endif
# make build/terrane_bench.tns LAYOUT=1: only the trial of places in the data cache
ifneq ($(strip $(LAYOUT)),)
build/nspire/main_bench_nspire.o: NSP_CFLAGS += -DBENCH_LAYOUT
endif
# make build/terrane_bench.tns PLAY=1: the whole game as it is played, seven scenes
ifneq ($(strip $(PLAY)),)
build/nspire/main_bench_nspire.o: NSP_CFLAGS += -DBENCH_PLAY=$(PLAY)
endif
# make build/terrane_bench.tns CAVES=1: only the caves
ifneq ($(strip $(CAVES)),)
build/nspire/main_bench_nspire.o: NSP_CFLAGS += -DBENCH_CAVES
endif
build/nspire/main_bench_nspire.o: build/variant.txt
build/nspire/render_var.o: src/render.c $(HDRS) build/variant.txt
	@mkdir -p $(@D)
	$(VCC) $(VCFLAGS) $(VARIANT) $(call rename,var) -c $< -o $@
build/nspire/render_call.o: src/render.c $(HDRS)
	@mkdir -p $(@D)
	nspire-gcc $(NSP_CFLAGS) -DSHADE_CALL $(call rename,call) -c $< -o $@
build/nspire/render_up8.o: src/render.c $(HDRS)
	@mkdir -p $(@D)
	nspire-gcc $(NSP_CFLAGS) -DFLY_UP_LEVEL=1 $(call rename,up8) -c $< -o $@

build/terrane_bench.elf: $(ENGINE:src/%.c=build/nspire/%.o) build/nspire/clock_nspire.o \
                        build/nspire/screen_nspire.o build/nspire/onchip_nspire.o build/nspire/chipcode_nspire.o build/nspire/main_bench_nspire.o $(BENCH_VAR_O)
	nspire-ld $^ -o $@ -Wl,--gc-sections

# the benchmark again with a fourth, 2 x 2 height map that rays fly over (world.h, render.c);
# the whole program is built with it, as it changes the world's height maps
FLY2 = -DTOP_LEVELS=4 -DFLY_LEVEL=3
build/nspire_fly2/%.o: src/%.c $(HDRS)
	@mkdir -p $(@D)
	nspire-gcc $(NSP_CFLAGS) $(FLY2) -c $< -o $@

build/terrane_bench2.elf: $(ENGINE:src/%.c=build/nspire_fly2/%.o) build/nspire_fly2/clock_nspire.o \
                         build/nspire_fly2/screen_nspire.o build/nspire_fly2/onchip_nspire.o build/nspire_fly2/chipcode_nspire.o build/nspire_fly2/main_bench_nspire.o
	nspire-ld $^ -o $@ -Wl,--gc-sections

bench2: build/terrane_bench2.tns

build/terrane_bench2.tns: build/terrane_bench2.elf
	genzehn --input $< --output $@.zehn --name "Terrane benchmark 2x2" $(ZEHN)
	make-prg $@.zehn $@
	rm $@.zehn

build/terrane_hello.elf: $(HELLO:src/%.c=build/nspire/%.o) build/nspire/main_hello_nspire.o
	nspire-ld $^ -o $@ -Wl,--gc-sections

build/terrane.tns: build/terrane.elf
	genzehn --input $< --output $@.zehn --name "Terrane" $(ZEHN)
	make-prg $@.zehn $@
	rm $@.zehn

build/terrane_bench.tns: build/terrane_bench.elf
	genzehn --input $< --output $@.zehn --name "Terrane benchmark" $(ZEHN)
	make-prg $@.zehn $@
	rm $@.zehn

build/terrane_hello.tns: build/terrane_hello.elf
	genzehn --input $< --output $@.zehn --name "Terrane hello" $(ZEHN)
	make-prg $@.zehn $@
	rm $@.zehn

# --- PC -----------------------------------------------------------------------------------
PC_CFLAGS = $(WARN) -O2 -g
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null)

pc: build/terrane_pc build/shot

build/pc/%.o: src/%.c $(HDRS)
	@mkdir -p $(@D)
	gcc $(PC_CFLAGS) -c $< -o $@

build/terrane_pc: pc/main_sdl.c $(ENGINE:src/%.c=build/pc/%.o)
	gcc $(PC_CFLAGS) $(SDL_CFLAGS) $^ -o $@ $(SDL_LIBS)

build/shot: pc/shot.c src/hello_draw.c $(ENGINE:src/%.c=build/pc/%.o)
	gcc $(PC_CFLAGS) $^ -o $@

# --- tests --------------------------------------------------------------------------------
SAN = -fsanitize=address,undefined -ftrivial-auto-var-init=pattern -fno-sanitize-recover=undefined

build/san/%.o: src/%.c $(HDRS)
	@mkdir -p $(@D)
	gcc $(WARN) -O1 -g $(SAN) -c $< -o $@

build/test_engine: tests/test_engine.c $(ENGINE:src/%.c=build/san/%.o)
	gcc $(WARN) -O1 -g $(SAN) $^ -o $@

test: build/test_engine
	@mkdir -p build/test_tmp
	./build/test_engine

# --- speed benchmark: same code, ARM926 instructions, run under QEMU ------------------------
ARM_CFLAGS = $(WARN) -O2 -marm -mcpu=arm926ej-s

build/arm/%.o: src/%.c $(HDRS)
	@mkdir -p $(@D)
	arm-linux-gnueabi-gcc $(ARM_CFLAGS) -c $< -o $@

bench: build/bench

build/bench: pc/bench.c $(ENGINE:src/%.c=build/arm/%.o)
	arm-linux-gnueabi-gcc $(ARM_CFLAGS) -static $^ -o $@

clean:
	rm -rf build

.PHONY: all pc test bench clean
