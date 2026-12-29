# Version from file
VERSION := $(shell cat version.txt)
VERSION_MAJOR := $(shell echo $(VERSION) | awk -F'.' '{print $$1}')
VERSION_MINOR := $(shell echo $(VERSION) | awk -F'.' '{print $$2}')
VERSION_PATCH := $(shell echo $(VERSION) | awk -F'.' '{print $$3}')


# GEMDOS Date: YYYYMMDD format
YEAR = $(shell date +'%Y')
MONTH = $(shell date +'%-m')   # %-m gives the month without leading zeros
DAY = $(shell date +'%-d')     # %-d gives the day without leading zeros


# Create the GEMDOS date format
GEMDOS_DATE_FORMATTED := $(shell echo "$$(($(YEAR) - 1980 << 9 | $(MONTH) << 5 | $(DAY)))")


# GEMDOS Time: HHMMSS format
HOUR = $(shell date +'%-H')    # %-H gives the hour without leading zeros
MINUTE = $(shell date +'%-M')  # %-M gives the minute without leading zeros
SECOND = $(shell date +'%-S')  # %-S gives the second without leading zeros

# Halve the seconds for GEMDOS format
HALVED_SECOND = $(shell echo "$$(( $(SECOND) / 2 ))")


# Create the GEMDOS time format
GEMDOS_TIME_FORMATTED :=  $(shell echo "$$(( $(HOUR) << 11 | $(MINUTE) << 5 | $(HALVED_SECOND) ))")

# Folder and file names
ODIR = ./obj
SOURCES_DIR = ./src
BUILD_DIR = ./build
DIST_DIR = ./dist
BIN = BOOT.BIN

# VASM PARAMETERS
# _DEBUG: 1 to enable debug, 0 to disable them
# To disable debug, make target DEBUG_MODE=0
DEBUG_MODE = 1
# Audio is auto-detected at runtime (STE DMA sound vs YM). FORCE_NO_DMA=1
# forces detection to report "no DMA" so the YM fallback can be tested on
# an STE without a plain ST. Override on the make command line (build.sh
# passes FORCE_NO_DMA through).
FORCE_NO_DMA ?= 0
# Which game it is built for, which build.sh passes through too: only the
# names differ, its own and that of the file the desktop shows on the
# cartridge's drive.
GAME ?= doom
NAMES_doom = MD/DOOM MDDOOM.TOS
NAMES_hexen = MD/Hexen MDHEXEN.TOS
NAMES_heretic = MD/Heretic MDHERTIC.TOS
NAMES_strife = MD/Strife MDSTRIFE.TOS
VASMFLAGS=-Faout -quiet -x -m68000 -spaces -showopt -devpac -D_DEBUG=$(DEBUG_MODE) -DFORCE_NO_DMA=$(FORCE_NO_DMA) -DGEMDOS_DATE=$(GEMDOS_DATE_FORMATTED) -DGEMDOS_TIME=$(GEMDOS_TIME_FORMATTED) -DVERSION_MAJOR=\"$(VERSION_MAJOR)\" -DVERSION_MINOR=\"$(VERSION_MINOR)\" -DVERSION_PATCH=\"$(VERSION_PATCH)\"
VASM = vasm
VLINK =  vlink
LINKER_SCRIPT = $(SOURCES_DIR)/userfw.ld
VLINKFLAGS = -brawbin1 -T $(LINKER_SCRIPT)

.PHONY: all
all: prepare dist

.PHONY: release
release: prepare dist

.PHONY: prepare
prepare: clean
	mkdir -p $(BUILD_DIR)

clean-compile : clean main.o userfw.o

# main.s prints the names and a boot banner, so write version.inc from them
# and version.txt for it to include, as macros. Done here rather than through
# the -D string macros above, which vasm will not concatenate inside a dc.b,
# so the banner the user reads always matches the build.
main.o: prepare
	printf '%s\tmacro\n\tdc.b "%s"\n\tendm\n' \
	    game_name '$(word 1,$(NAMES_$(GAME)))' \
	    tos_name '$(word 2,$(NAMES_$(GAME)))' \
	    game_version '$(VERSION)' > $(SOURCES_DIR)/version.inc
	$(VASM) $(VASMFLAGS) $(SOURCES_DIR)/main.s -o $(BUILD_DIR)/main.o

userfw.o: prepare
	$(VASM) $(VASMFLAGS) $(SOURCES_DIR)/userfw.s -o $(BUILD_DIR)/userfw.o

# (fbdrv.s used to be a separate object built here; its body is now
# the FBDRV_INLINE macro in userfw.s and the standalone file + linker
# section are gone.)

.PHONY: build
build: main.o userfw.o
	$(VLINK) $(addprefix $(BUILD_DIR)/,$^) $(VLINKFLAGS) -o $(BUILD_DIR)/$(BIN)


.PHONY: dist
dist: build
	mkdir -p $(DIST_DIR)
	cp $(BUILD_DIR)/$(BIN) $(DIST_DIR) 	

.PHONY: clean
clean:
	rm -rf $(BUILD_DIR)
	rm -rf $(DIST_DIR)

## Tag this version
.PHONY: tag
tag:
	git tag v$(VERSION) && git push origin v$(VERSION) && \
	echo "Tagged: $(VERSION)"
