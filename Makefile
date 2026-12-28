# MD/DOOM's version, which is the one that is tagged
VERSION := $(shell cat version-doom.txt)
DEFAULT_APP_UUID_KEY := 44444444-4444-4444-8444-444444444444
# Four games, each an app of its own: MD/DOOM, or with HEXEN=1 MD/Hexen, with
# HERETIC=1 MD/Heretic or with STRIFE=1 MD/Strife. make doom, make hexen, make
# heretic and make strife build one, plain make all but MD/Strife, which has
# no release yet, and the other targets go by HEXEN, HERETIC and STRIFE. A
# game's version is in version-GAME.txt, its UUID in uuid-GAME.txt (not
# committed) or, before that, in APP_UUID_KEY, HEXEN_APP_UUID_KEY,
# HERETIC_APP_UUID_KEY or STRIFE_APP_UUID_KEY, and what is built in dist/GAME.
export HEXEN HERETIC STRIFE
GAME := $(if $(filter 1,$(HEXEN)),hexen,$(if $(filter 1,$(HERETIC)),heretic,$(if $(filter 1,$(STRIFE)),strife,doom)))
UUID_FILE := uuid-$(GAME).txt
UUID_VAR_doom := APP_UUID_KEY
UUID_VAR_hexen := HEXEN_APP_UUID_KEY
UUID_VAR_heretic := HERETIC_APP_UUID_KEY
UUID_VAR_strife := STRIFE_APP_UUID_KEY
UUID_FROM_ENV := $(strip $($(UUID_VAR_$(GAME))))
UUID_FROM_FILE := $(strip $(shell [ -f $(UUID_FILE) ] && tr -d '\r\n' < $(UUID_FILE)))
APP_UUID_KEY_RESOLVED := $(if $(UUID_FROM_ENV),$(UUID_FROM_ENV),$(if $(UUID_FROM_FILE),$(UUID_FROM_FILE),$(DEFAULT_APP_UUID_KEY)))
UART_BAUD ?= 115200
UART_DEV ?=

export STCMD_NO_TTY = 1

## All that are released. One after the other even with -j, as they are built in the same
## folders, and MD/DOOM last: the version.txt copies and target_firmware.h that
## a build leaves behind are committed, and are MD/DOOM's.
.PHONY: all
all: hexen heretic doom
.NOTPARALLEL:

## Build production firmware for pico_w. Does NOT bump the version — it releases
## the game's as-is (set it in its file / bump manually before releasing).
## Uses the UUID env var, then the UUID file, then default.
.PHONY: build
build:
	@echo "Using APP_UUID_KEY: $(APP_UUID_KEY_RESOLVED)"
	SKIP_VERSION_BUMP=1 ./build.sh pico_w release "$(APP_UUID_KEY_RESOLVED)"

## make build for one of the games, whatever HEXEN, HERETIC and STRIFE are.
.PHONY: doom hexen heretic strife
doom:
	@$(MAKE) --no-print-directory build HEXEN=0 HERETIC=0 STRIFE=0
hexen:
	@$(MAKE) --no-print-directory build HEXEN=1 HERETIC=0 STRIFE=0
heretic:
	@$(MAKE) --no-print-directory build HEXEN=0 HERETIC=1 STRIFE=0
strife:
	@$(MAKE) --no-print-directory build HEXEN=0 HERETIC=0 STRIFE=1

## Build debug firmware for pico_w, which does bump the version. The UUID as above
.PHONY: debug
debug:
	@echo "Using APP_UUID_KEY: $(APP_UUID_KEY_RESOLVED)"
	./build.sh pico_w debug "$(APP_UUID_KEY_RESOLVED)"

## The SD card data -- level packs and music -- as the release ships it:
## dist/doom/mddoom-level-packs.zip, or with HEXEN=1
## dist/hexen/mdhexen-level-packs.zip, or with HERETIC=1
## dist/heretic/mdheretic-level-packs.zip, or with STRIFE=1
## dist/strife/mdstrife-level-packs.zip (tools/build_data.sh fetches what
## it needs). After building the game, which empties its folder.
.PHONY: packs
packs:
	tools/build_data.sh

## make emu: run it in Hatari on this computer (emu/emu.mk)
include emu/emu.mk

## Tag this version (MD/DOOM's: the others' have no tags)
.PHONY: tag
tag:
	git tag $(VERSION) && git push origin $(VERSION) && \
	echo "Tagged: $(VERSION)"

## List candidate UART devices (macOS + Linux)
.PHONY: uart-list
uart-list:
	@for p in /dev/cu.usbmodem* /dev/cu.usbserial* /dev/tty.usbmodem* /dev/tty.usbserial* /dev/ttyACM* /dev/ttyUSB* /dev/cu.J* /dev/tty.J*; do \
		[ -e "$$p" ] && echo "$$p"; \
	done

## Open UART console on the first matching serial device using screen.
## Override with: make uart UART_DEV=/dev/cu.usbmodemXXXX
.PHONY: uart
uart:
	@dev="$(UART_DEV)"; \
	if [ -z "$$dev" ]; then \
		dev="$$(for p in /dev/cu.usbmodem* /dev/cu.usbserial* /dev/tty.usbmodem* /dev/tty.usbserial* /dev/ttyACM* /dev/ttyUSB* /dev/cu.J* /dev/tty.J*; do [ -e "$$p" ] && echo "$$p"; done | head -n 1)"; \
	fi; \
	if [ -z "$$dev" ]; then \
		echo "No serial device found. Run: make uart-list"; \
		exit 1; \
	fi; \
	echo "Opening UART on $$dev at $(UART_BAUD) baud"; \
	echo "Detach with Ctrl-A then K (or Ctrl-A then \\)"; \
	screen "$$dev" $(UART_BAUD)
