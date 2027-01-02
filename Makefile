# RetroDS build
#
#   scripts/setup-host.sh     first time: SDL2 into deps/, the cores into ../cores, then builds
#   make / make tools         host build (build/host/retrods, build/host/retrods-harness)
#   make CROSS=aarch64-linux-gnu- SDL_PREFIX=../sdl-aarch64
#
# SDL_PREFIX an SDL2 install prefix (include/SDL2, lib/libSDL2.so)
# The emulator is a libretro core loaded at run time (scripts/build-cores.sh):
# nothing of it is linked in.

CROSS      ?=
CC         := $(CROSS)gcc
SDL_PREFIX ?= deps/sdl-host
OUT        ?= build/$(if $(CROSS),$(patsubst %-,%,$(CROSS)),host)

VERSION    := $(shell cat VERSION 2>/dev/null || echo dev)
# SIDE=name: a side build, installed beside the main one to try a branch's
# work: its version is VERSION+name, with no updates
# SIDE_CODES: the game codes its game list shows (space-separated; the
# others aren't listed: only the game being worked on and its releases)
SIDE       ?=
SIDE_CODES ?=
ifneq ($(SIDE),)
VERSION    := $(VERSION)+$(SIDE)
SIDE_DEF   := -DRETRODS_SIDE='"$(SIDE)"'
ifneq ($(SIDE_CODES),)
SIDE_DEF   += -DRETRODS_SIDE_CODES='"$(SIDE_CODES)"'
endif
endif
OPTFLAGS   ?= -O2 -g
# LOCAL=1: a local build's extras (RETRODS_LOCAL_BUILD: HOME + SELECT saves a
# bug report); scripts/build-local.sh's APK has them, CI's builds never
LOCAL      ?=
ifneq ($(LOCAL),)
SIDE_DEF   += -DRETRODS_LOCAL_BUILD
endif

override CFLAGS := $(OPTFLAGS) -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
              -DRETRODS_VERSION='"$(VERSION)"' $(SIDE_DEF) -I$(SDL_PREFIX)/include/SDL2 -D_REENTRANT
LDFLAGS    += -L$(SDL_PREFIX)/lib -Wl,-rpath-link,$(SDL_PREFIX)/lib
# desktop builds: run with the SDL built into deps/, not an older system one
# (which may lack the offscreen driver the headless runs use)
ifeq ($(CROSS),)
LDFLAGS    += -Wl,-rpath,$(abspath $(SDL_PREFIX)/lib)
endif
# (EGL: a GPU core's own context, src/emu_gl.c)
LIBS       := -lSDL2 -lEGL -lz -ldl -lpthread -lm

CORE_SRC   := src/emu.c src/emu_gl.c src/system.c src/disc.c src/sotn.c src/ff6.c src/patch.c src/mapcap.c src/profiles.c src/smmap.c src/alttp.c src/alttp_dungeon.c src/smw.c src/dkc.c src/dkcart.c src/dkc2.c src/dkc3.c src/mmx.c src/recv.c src/recv_page.c src/drill.c src/chuchu.c src/chuchu_art.c src/yi.c
# RetroAchievements: rcheevos (MIT), vendored in third_party/rcheevos
RC_DIR     := third_party/rcheevos
RC_SRC     := $(wildcard $(RC_DIR)/src/*.c $(RC_DIR)/src/rapi/*.c $(RC_DIR)/src/rcheevos/*.c) $(RC_DIR)/src/rhash/md5.c
RC_OBJ     := $(patsubst $(RC_DIR)/src/%.c,$(OUT)/rcheevos/%.o,$(RC_SRC))
# WebP logos: libwebp's decoder (BSD), vendored in third_party/libwebp
WEBP_DIR   := third_party/libwebp
WEBP_SRC   := $(wildcard $(WEBP_DIR)/src/dec/*.c $(WEBP_DIR)/src/dsp/*.c $(WEBP_DIR)/src/utils/*.c)
WEBP_OBJ   := $(patsubst $(WEBP_DIR)/src/%.c,$(OUT)/libwebp/%.o,$(WEBP_SRC))
# .chd discs: libchdr (BSD), vendored in third_party/libchdr, built as one file
# with the system's zlib and its symbols hidden (the SwanStation core has its own)
CHDR_DIR   := third_party/libchdr
CHDR_OBJ   := $(OUT)/libchdr.o
CHDR_FLAGS := -fvisibility=hidden -DWANT_RAW_DATA_SECTOR=1 -DWANT_SUBCODE=1 -DVERIFY_BLOCK_CRC=1 -DCHDR_SYSTEM_ZLIB \
              -DZSTDLIB_VISIBLE= -DZSTDERRORLIB_VISIBLE=

APP_SRC    := src/main.c src/config.c src/i18n.c src/i18n_data.c src/font.c src/ui.c src/library.c src/mapper.c src/hotkeys.c src/folderpick.c src/page.c src/scroll.c src/gamepage.c src/gamesettings.c src/game.c src/pause_menu.c src/game_sm.c src/game_alttp.c src/game_sotn.c src/game_smw.c src/game_dkc.c src/game_dkc2.c src/game_dkc3.c src/game_mmx.c src/game_recv.c src/game_drill.c src/game_chuchu.c src/game_yi.c src/game_ff6.c src/game_dc.c src/modules.c src/paths.c src/image.c src/brand_data.c src/icons_data.c src/menus_data.c src/menus_ra_data.c src/haptics.c src/sound.c src/audiorate.c src/sound_green_common.c src/sound_green_rare.c src/sound_blue_common.c src/sound_blue_rare.c src/bezel.c src/bezel_logo.c src/logo.c src/cheats.c src/textfont.c src/fonts_data.c src/ra.c src/ra_game.c src/http.c src/sha256.c src/json.c src/retrodx.c src/update.c src/version.c src/clocks.c src/clip.c src/crt.c src/crt_data.c src/con3d.c src/con3d_data.c src/console_pose.c src/console_launch.c src/consoles.c src/conlogo.c src/conmenu.c src/gamepic.c src/folders.c src/sgdb.c src/sgdb_ui.c src/secret.c src/cocoon.c src/esde.c src/wipe.c src/vmucard.c src/vmusync.c src/vmusync_page.c src/vmushow.c src/vmupro.c src/discset.c src/discpick.c src/blow.c src/mic.c src/netgate.c src/startvoice.c src/sap.c $(CORE_SRC)
# ANDROIDTEST=1: the desktop Android build (tools/androidtest/build.sh runs
# it, OUT=build/androidtest): the app compiled as for Android, with the
# stand-ins for src/android.c's Java glue, and stubs_clip.c for clip.c's
# media codecs; ANDROIDTEST_FLAGS (its sanitizers) and ANDROIDTEST_LIBS
# (the system's EGL, GLES and curl) from build.sh
ifneq ($(ANDROIDTEST),)
AT_DIR     := tools/androidtest
APP_SRC    := $(AT_DIR)/stubs_gpu.c $(AT_DIR)/stubs_ra.c $(AT_DIR)/stubs_extra.c $(AT_DIR)/stub_main.c $(AT_DIR)/stubs_update.c $(AT_DIR)/stubs_clip.c $(AT_DIR)/stubs_mic.c \
              $(filter-out src/clip.c,$(APP_SRC))
APP_EXTRA  := $(ANDROIDTEST_FLAGS) -D__ANDROID__ -Isrc -I$(AT_DIR)/include
LIBS       += $(ANDROIDTEST_LIBS)
endif

all: $(OUT)/retrods

# Each source compiles to an object of its own, then one link: a change
# compiles the files it touches, and a build from nothing uses every core
# with make -j (#217). Each kind of build has its own folder of objects:
# $(OUT)/app (build/host, build/local, build/asan), build/host/harness and
# build/host/harness-asan.
# - Headers: the compiler writes the ones each file includes into a .d
#   beside its object (-MMD -MP), so a changed header rebuilds the files
#   that include it, and no others.
# - The command: each folder keeps the command its files compile with in a
#   .cmd file, written again only when it changes (OPTFLAGS, VERSION, SIDE,
#   LOCAL, the compiler), and its objects depend on it: a new command
#   rebuilds them all, and never leaves old ones in.
# $(call cmd-file,FILE,COMMAND): FILE holds COMMAND (written when it differs)
cmd-file = $(if $(subst x$(2),,x$(file <$(1)))$(subst x$(file <$(1)),,x$(2)),$(shell mkdir -p $(dir $(1)))$(file >$(1),$(2)))
# $(call objects,DIR,COMMAND-VARIABLE): DIR/x/y.o from x/y.c, and DIR/.cmd
define objects
$(1)/.cmd: FORCE
	@:$$(call cmd-file,$$@,$$($(2)))
$(1)/%.o: %.c $(1)/.cmd
	@mkdir -p $$(dir $$@)
	$$($(2)) -MMD -MP -c $$< -o $$@
endef
FORCE:

APP_CC     = $(CC) $(CFLAGS) -DRETRODS_RA -I$(RC_DIR)/include -I$(RC_DIR)/src -I$(WEBP_DIR) -I$(CHDR_DIR)/include $(APP_EXTRA)
APP_OBJ    := $(patsubst %.c,$(OUT)/app/%.o,$(APP_SRC))
$(eval $(call objects,$(OUT)/app,APP_CC))
-include $(APP_OBJ:.o=.d)
APP_LINK   = $(CC) $(CFLAGS) $(APP_EXTRA) -o $(OUT)/retrods $(APP_OBJ) $(RC_OBJ) $(WEBP_OBJ) $(CHDR_OBJ) $(LDFLAGS) $(LIBS)
# (the 3D consoles' files are in it: con3d_data.c)
$(OUT)/app/src/con3d_data.o: $(wildcard assets/consoles/*.con)
# (and which disc or cartridge picture is whose)
$(OUT)/app/src/gamepic.o: assets/launchbox.table
$(OUT)/app/.link: FORCE
	@:$(call cmd-file,$@,$(APP_LINK))

$(OUT)/retrods: $(APP_OBJ) $(RC_OBJ) $(WEBP_OBJ) $(CHDR_OBJ) $(OUT)/app/.link
	$(APP_LINK)

# the vendored libraries: the same, with the command in $(OUT)/lib.cmd
LIB_CC     = $(CC) $(OPTFLAGS) -std=gnu11
# rcheevos and libchdr shift a byte into an int's top bits, which every compiler
# here does as meant: not a reason to stop a sanitizers' run (#290; without the
# sanitizers the flag does nothing)
SHIFT_CC   = $(LIB_CC) -fno-sanitize=shift
$(OUT)/lib.cmd: FORCE
	@:$(call cmd-file,$@,$(SHIFT_CC))

$(OUT)/rcheevos/%.o: $(RC_DIR)/src/%.c $(OUT)/lib.cmd
	@mkdir -p $(dir $@)
	$(SHIFT_CC) -I$(RC_DIR)/include -MMD -MP -c $< -o $@

$(OUT)/libwebp/%.o: $(WEBP_DIR)/src/%.c $(OUT)/lib.cmd
	@mkdir -p $(dir $@)
	$(LIB_CC) -I$(WEBP_DIR) -MMD -MP -c $< -o $@

$(CHDR_OBJ): $(CHDR_DIR)/retrods_unity.c $(OUT)/lib.cmd
	@mkdir -p $(dir $@)
	$(SHIFT_CC) $(CHDR_FLAGS) -I$(CHDR_DIR)/include -MMD -MP -c $< -o $@

-include $(RC_OBJ:.o=.d) $(WEBP_OBJ:.o=.d) $(CHDR_OBJ:.o=.d)

# development tools (host only; need libpng): the harness (tools/retrods-harness.c)
tools: build/host/retrods-harness build/host/gamepic-check build/host/con3d-check

# The harness (tools/retrods-harness.c): two copies of the core driven by a
# script, for finding a game's addresses and timing captures; each game's
# own commands in tools/harness_<game>.c. Needs libpng.
HARNESS_SRC := tools/retrods-harness.c tools/harness_alttp.c tools/harness_dkc.c tools/harness_dkc2.c tools/harness_dkc3.c tools/harness_drill.c tools/harness_ff6.c tools/harness_mmx.c tools/harness_ra.c tools/harness_recv.c tools/harness_sm.c tools/harness_smw.c tools/harness_sotn.c tools/harness_watch.c tools/harness_watch_disc.c tools/harness_yi.c tools/png.c \
               src/emu.c src/emu_gl.c src/system.c src/disc.c src/sotn.c src/ff6.c src/patch.c src/smmap.c src/alttp.c src/alttp_dungeon.c src/smw.c src/dkc.c src/dkcart.c src/dkc2.c src/dkc3.c src/mmx.c src/recv.c src/recv_page.c src/drill.c src/yi.c src/ra_game.c
HARNESS_LIBS := $(RC_OBJ) build/host/libchdr.o -lpng -lEGL -lz -ldl -lpthread -lm
HARNESS_CC   = $(CC) $(CFLAGS) -I$(RC_DIR)/include -I$(RC_DIR)/src -I$(CHDR_DIR)/include
HARNESS_OBJ  := $(patsubst %.c,build/host/harness/%.o,$(HARNESS_SRC))
$(eval $(call objects,build/host/harness,HARNESS_CC))
-include $(HARNESS_OBJ:.o=.d)
build/host/retrods-harness: $(HARNESS_OBJ) $(RC_OBJ) build/host/libchdr.o
	$(CC) $(CFLAGS) -o $@ $(HARNESS_OBJ) $(HARNESS_LIBS)

# The disc and cartridge pictures made ready, and the 3D consoles drawn, without
# the app (tools/gamepic_check.c, con3d_check.c; #267)
CHECK_CC = $(CC) $(CFLAGS) $(APP_EXTRA) -I$(WEBP_DIR) -Wl,--gc-sections -ffunction-sections
build/host/gamepic-check: tools/gamepic_check.c src/gamepic.c src/gamepic.h src/image.c src/system.c src/disc.c assets/launchbox.table $(WEBP_OBJ) $(CHDR_OBJ)
	$(CHECK_CC) -I$(CHDR_DIR)/include -o $@ $(filter %.c %.o,$^) $(LDFLAGS) $(LIBS)
build/host/con3d-check: tools/con3d_check.c src/con3d.c src/con3d_data.c src/console_pose.c src/image.c src/con3d.h src/console_pose.h $(wildcard assets/consoles/*.con) $(WEBP_OBJ)
	$(CHECK_CC) -o $@ $(filter %.c %.o,$^) $(LDFLAGS) $(LIBS)

# The harness with the address and undefined-behaviour sanitizers (the
# soak runs: check_games.py's ff6soak uses it when it's built)
tools-asan: build/host/retrods-harness-asan build/host/lsan-keep.so
ASAN_FLAGS   := -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
HARNESS_ASAN_CC = $(CC) $(CFLAGS) $(ASAN_FLAGS) -I$(RC_DIR)/include -I$(RC_DIR)/src -I$(CHDR_DIR)/include
HARNESS_ASAN_OBJ := $(patsubst %.c,build/host/harness-asan/%.o,$(HARNESS_SRC))
$(eval $(call objects,build/host/harness-asan,HARNESS_ASAN_CC))
-include $(HARNESS_ASAN_OBJ:.o=.d)
build/host/retrods-harness-asan: $(HARNESS_ASAN_OBJ) $(RC_OBJ) build/host/libchdr.o
	$(CC) $(CFLAGS) $(ASAN_FLAGS) -o $@ $(HARNESS_ASAN_OBJ) $(HARNESS_LIBS)

# Preloaded into the sanitizers' runs so a leak's stack names its library
# when the cores and the GPU driver have been closed by exit
# (tools/lsan_keep.c, tests/lsan.supp, issue #166)
build/host/lsan-keep.so: tools/lsan_keep.c
	@mkdir -p build/host
	$(CC) -O1 -fPIC -shared -o $@ $< -ldl -lpthread

# The app with the address and undefined-behaviour sanitizers, in
# build/asan (the suite's soak cases run it when it's built: regress.py)
app-asan: build/host/lsan-keep.so
	$(MAKE) OUT=build/asan OPTFLAGS="$(ASAN_FLAGS)"

# The app as a local build (LOCAL=1), in build/local (the suite's cases
# with "app": "local" run it)
app-local:
	$(MAKE) OUT=build/local LOCAL=1

m0: build/host/retrods-harness

clean:
	rm -rf build

.PHONY: test-mic test-sap test-esde test-audiorate test-version test-vmu all tools tools-asan app-asan app-local m0 clean FORCE

# tests for RetroDS in ES-DE (tools/test_esde.c, issue #53): esde.c's edits, and its
# copies of ES-DE's own systems against ES-DE's lists (ESDE_DIR: es_systems.xml and
# es_systems_saf.xml from ES-DE's APK; skipped if they aren't there)
ESDE_DIR ?= ../test-data/es-de/3.5.0
test-esde: tools/test_esde.c src/esde.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $(OUT)/test-esde $^
	$(OUT)/test-esde $(ESDE_DIR)

# tests for keeping the sound queue level (tools/test_audiorate.c, issue #75): the
# owner's Final Fantasy VI at 59.8 frames a second on the Duo, simulated for half an hour
test-audiorate: tools/test_audiorate.c src/audiorate.c src/audiorate.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $(OUT)/test-audiorate tools/test_audiorate.c src/audiorate.c -lm
	$(OUT)/test-audiorate

# tests for the updater's versions (tools/test_version.c, issue #159): a beta is
# offered its release, a test build isn't offered the one it was made from
test-version: tools/test_version.c src/version.c src/version.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $(OUT)/test-version tools/test_version.c src/version.c
	$(OUT)/test-version

# tests for a game's voice read from its disc (tools/test_sap.py, issue #263): on a made-up
# disc, compared sample for sample, the reader and the decoder under the sanitizers
test-sap: tools/sap_check.c src/disc.c src/sap.c src/disc.h src/sap.h $(CHDR_OBJ)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover -I$(CHDR_DIR)/include -o $(OUT)/sap-check tools/sap_check.c src/disc.c src/sap.c $(CHDR_OBJ) -lz
	python3 tools/test_sap.py

# The microphone's file with made-up sound (#268): what's a blow, that nothing of the
# sound is left once it's closed, that it stays shut while the network may be in use.
test-mic: tools/test_mic.c src/mic.c src/mic.h src/netgate.c src/netgate.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $(OUT)/test-mic tools/test_mic.c -lm -lpthread
	$(OUT)/test-mic

# tests for reading VMU cards, the VMU Pro sync's rule, records and backups, and the
# link against the VMU Pro app's own code (tools/test_vmu.c, issue #175); VMU_CARDS: the real cards from the device test,
# never committed (skipped if they aren't there)
VMU_CARDS ?= ../test-data/dreamcast
VMU_SRC := src/vmucard.c src/vmusync.c src/vmupro.c src/netgate.c src/sha256.c tools/vmupro-link/main/sync_proto.c
test-vmu: tools/test_vmu.c $(VMU_SRC) src/vmucard.h src/vmusync.h src/vmupro.h src/sha256.h tools/vmupro-link/main/sync_proto.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $(OUT)/test-vmu tools/test_vmu.c $(VMU_SRC) -lpthread
	$(OUT)/test-vmu $(VMU_CARDS)

# tests for the interface's language and its fonts (tools/test_i18n.c); DejaVu Sans is
# only the stand-in fallback face for the font part
test-i18n: tools/test_i18n.c src/i18n.c src/textfont.c src/fonts_data.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $(OUT)/test-i18n $^ -lm -lpthread
	$(OUT)/test-i18n $(firstword $(wildcard /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf))
