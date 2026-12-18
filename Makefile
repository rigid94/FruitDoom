# make                 build/fruitdoom.elf (needs FruitBasket running on the console)
# make release         build/install-fruitdoom.elf, the installer
# make test            the PC tests: every level, the pad, sound, saves, and the app on the desktop phone
APP := fruitdoom
# page 0 is the live page: its two pictures are repainted, and the pad is read there
APP_CFLAGS := -DPHONE_LIVE_PAGE=0 -DPHONE_LIVE_PAD=1 -DPHONE_LIVE_TILES=1 -DPHONE_LIVE_OPTIONS=1 -I.
ENGINE := $(wildcard engine/*.c)
MUSIC := $(wildcard music/*.c)
PORT := $(wildcard port/*.c)
HEADERS := $(wildcard engine/*.h music/*.h port/*.h)
# Old C: signed overflow wraps, and memory is read as more than one type
DOOM_CFLAGS := -std=gnu11 -fwrapv -fno-strict-aliasing -w -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -Iengine -Imusic
APP_SRCS := $(PORT) res.S
APP_LIBS := build/ps5/libdoom.a -Wl,-s
APP_TEST := test-pc
# FruitBasket's source (its SDK builds the app): a clone next to this folder, or FRUITBASKET=/path/to/FruitBasket
FRUITBASKET ?= ../FruitBasket
ifeq ($(wildcard $(FRUITBASKET)/sdk/app.mk),)
$(error FruitBasket not found at $(FRUITBASKET): git clone --branch v0.3.3 https://github.com/hadobedo/FruitBasket next to this folder, or set FRUITBASKET=)
endif
export FRUITBASKET
include $(FRUITBASKET)/sdk/app.mk

# ---- the engine and the music player as a library, once for the PS5 and once for the PC tests
SAN ?= -fsanitize=address,undefined -fno-sanitize=alignment,shift,signed-integer-overflow,function,bounds -fno-omit-frame-pointer
PCFLAGS := -g -O1 -D_GNU_SOURCE $(SAN)
OBJ = $(patsubst %.c,build/$(1)/%.o,$(ENGINE) $(MUSIC))
build/ps5/%.o: %.c $(HEADERS)
	@mkdir -p $(@D)
	$(CC) -target x86_64-sie-ps5 -O2 $(DOOM_CFLAGS) -c -o $@ $<
build/pc/%.o: %.c $(HEADERS)
	@mkdir -p $(@D)
	@clang $(PCFLAGS) $(DOOM_CFLAGS) -c -o $@ $<
build/ps5/libdoom.a: $(call OBJ,ps5)
	rm -f $@; llvm-ar-18 rcs $@ $^
build/pc/libdoom.a: $(call OBJ,pc)
	rm -f $@; ar rcs $@ $^

freedoom/freedoom1.wad: tools/fetch_freedoom.py
	python3 -I tools/fetch_freedoom.py freedoom

PCAPP := clang $(PCFLAGS) -std=gnu11 -Wall -Wno-unused-parameter -DCMAP256 -I$(RT) -I$(B)
build/levels: tests/levels.c $(PORT) build/pc/libdoom.a $(HEADERS)
	$(PCAPP) -o $@ tests/levels.c $(PORT) build/pc/libdoom.a -lm -pthread
levels: build/levels freedoom/freedoom1.wad
	tr -d '\r' < tests/levels.sh | sh
.PHONY: levels

# ---- the bundled Freedoom, inside the app (res.S)
$(B)/freedoom1.wad.z $(B)/freedoom_gen.h &: freedoom/freedoom1.wad tools/pack_wad.py
	python3 -I tools/pack_wad.py freedoom $(B)
$(B)/$(APP).elf: build/ps5/libdoom.a $(B)/freedoom1.wad.z $(B)/freedoom_gen.h port/fd_app.h
# (in place of the SDK's own rule, which make says it is overriding: see tools/installer.py)
$(B)/install_gen.h: tools/installer.py
	python3 tools/installer.py $(FRUITBASKET) $(B)

# ---- PC tests
T := build/test
test-pc: levels build/test_parts build/test_app
	mkdir -p $(T)/parts && build/test_parts $(T)/parts freedoom/freedoom1.wad
	rm -rf $(T)/app && mkdir -p $(T)/app && cd $(T)/app && ../../test_app
	python3 tools/frames.py $(T)/app
build/test_parts: tests/test_parts.c $(PORT) build/pc/libdoom.a $(HEADERS)
	$(PCAPP) -o $@ tests/test_parts.c $(PORT) build/pc/libdoom.a -lm -pthread
build/test_app: tests/test_app.c app.c res.S $(PORT) build/pc/libdoom.a $(HEADERS) $(LAYOUT_OUTPUTS) $(B)/freedoom_gen.h $(B)/freedoom1.wad.z $(DESKTOP)/phone.c
	$(PCAPP) -I$(DESKTOP) $(APP_CFLAGS) -o $@ tests/test_app.c app.c res.S $(PORT) $(DESKTOP)/phone.c build/pc/libdoom.a -lm -pthread
.PHONY: test-pc
# the home icon is baked into the layout (build/icon.bc7)
$(LAYOUT_OUTPUTS): icon.png
icon.png: tools/make_icon.py
	python3 -I tools/make_icon.py icon.png
