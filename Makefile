# Builds the portable core as a static library plus the text test driver.
CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
CPPFLAGS += -Iinclude -D_POSIX_C_SOURCE=200809L
LDLIBS  += -lm

CORE = src/data.c src/exedata.c src/text.c src/state.c src/script.c src/month.c src/army.c src/units.c src/battle.c src/world.c src/pics.c src/render.c src/sound.c
OBJS = $(CORE:.c=.o)

FE = frontend/fe.c frontend/gfx.c frontend/battle_ui.c frontend/units_ui.c frontend/tutorial.c frontend/modern.c
FE_H = frontend/fe.h frontend/fe_internal.h frontend/gfx.h frontend/font8x16.h include/soa.h

all: libsoa.a soa_cli soa_headless

# The graphical game (needs SDL2: brew install sdl2 / apt install libsdl2-dev)
soa: $(FE) frontend/plat_sdl2.c $(FE_H) libsoa.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $$(sdl2-config --cflags) -o $@ $(FE) frontend/plat_sdl2.c libsoa.a $$(sdl2-config --libs) $(LDLIBS)

# The front end without a window: scripted keys in, screenshots out (for tests)
soa_headless: $(FE) frontend/plat_headless.c $(FE_H) libsoa.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(FE) frontend/plat_headless.c libsoa.a $(LDLIBS)

libsoa.a: $(OBJS)
	$(AR) rcs $@ $^

soa_cli: cli/soa_cli.c libsoa.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< libsoa.a $(LDLIBS)

src/%.o: src/%.c include/soa.h src/internal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) libsoa.a soa_cli soa_headless soa

.PHONY: all clean
