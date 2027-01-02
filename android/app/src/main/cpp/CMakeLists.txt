# Native part of the Android app: libSDL2.so (built from source) and
# libmain.so (RetroDS itself, the same sources as the desktop build, plus
# src/android.c). The emulator isn't linked in: it's the libretro core
# scripts/build-android.sh puts beside them (libsnes_a.so ...), loaded at
# run time (src/emu.c).
#
# Set by android/app/build.gradle from Gradle properties:
#   RETRODS_SDL_SRC     SDL2 source tree
#   RETRODS_VERSION     version string
#   RETRODS_LOCAL_BUILD ON in scripts/build-local.sh's builds (never CI's)
cmake_minimum_required(VERSION 3.18)
project(retrods C CXX)

get_filename_component(RETRODS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)
if(NOT RETRODS_SDL_SRC)
	message(FATAL_ERROR "RETRODS_SDL_SRC is not set (build with scripts/build-android.sh)")
endif()

# --- SDL2 (shared: SDLActivity loads libSDL2.so, then libmain.so) ---
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory("${RETRODS_SDL_SRC}" SDL)

# --- rcheevos (RetroAchievements, MIT), vendored; the same files as the Makefile's RC_SRC ---
set(RC "${RETRODS_ROOT}/third_party/rcheevos")
file(GLOB RC_SRC "${RC}/src/*.c" "${RC}/src/rapi/*.c" "${RC}/src/rcheevos/*.c")
add_library(rcheevos STATIC ${RC_SRC} "${RC}/src/rhash/md5.c")
set_target_properties(rcheevos PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(rcheevos PUBLIC "${RC}/include" PRIVATE "${RC}/src")

# --- libwebp's decoder (WebP logos, BSD), vendored; the same files as the Makefile's WEBP_SRC ---
set(WEBP "${RETRODS_ROOT}/third_party/libwebp")
file(GLOB WEBP_SRC "${WEBP}/src/dec/*.c" "${WEBP}/src/dsp/*.c" "${WEBP}/src/utils/*.c")
add_library(webpdec STATIC ${WEBP_SRC})
set_target_properties(webpdec PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(webpdec PUBLIC "${WEBP}")

# --- libchdr (.chd discs, BSD), vendored; one file as the Makefile's CHDR_OBJ, the same flags ---
set(CHDR "${RETRODS_ROOT}/third_party/libchdr")
add_library(chdr STATIC "${CHDR}/retrods_unity.c")
set_target_properties(chdr PROPERTIES C_STANDARD 11 C_EXTENSIONS ON C_VISIBILITY_PRESET hidden)
target_compile_definitions(chdr PRIVATE WANT_RAW_DATA_SECTOR=1 WANT_SUBCODE=1 VERIFY_BLOCK_CRC=1 CHDR_SYSTEM_ZLIB
	ZSTDLIB_VISIBLE= ZSTDERRORLIB_VISIBLE=)
target_include_directories(chdr PUBLIC "${CHDR}/include")

# --- RetroDS ---
set(S "${RETRODS_ROOT}/src")
add_library(main SHARED
	${S}/main.c ${S}/config.c ${S}/font.c ${S}/ui.c ${S}/library.c ${S}/game.c ${S}/pause_menu.c ${S}/game_sm.c ${S}/game_alttp.c ${S}/game_sotn.c ${S}/game_smw.c ${S}/game_dkc.c ${S}/game_dkc2.c ${S}/game_dkc3.c ${S}/game_mmx.c ${S}/game_recv.c ${S}/game_drill.c ${S}/game_chuchu.c ${S}/game_yi.c ${S}/game_ff6.c ${S}/game_dc.c ${S}/modules.c ${S}/paths.c ${S}/image.c ${S}/mapper.c ${S}/hotkeys.c ${S}/folderpick.c ${S}/page.c ${S}/scroll.c ${S}/gamepage.c ${S}/gamesettings.c
	${S}/brand_data.c ${S}/icons_data.c ${S}/menus_data.c ${S}/menus_ra_data.c ${S}/haptics.c ${S}/sound.c ${S}/audiorate.c ${S}/sound_green_common.c ${S}/sound_green_rare.c ${S}/sound_blue_common.c ${S}/sound_blue_rare.c ${S}/bezel.c ${S}/bezel_logo.c ${S}/logo.c ${S}/cheats.c ${S}/esde.c ${S}/wipe.c ${S}/vmucard.c ${S}/vmusync.c ${S}/vmusync_page.c ${S}/vmushow.c ${S}/vmupro.c ${S}/discset.c ${S}/discpick.c ${S}/blow.c ${S}/mic.c ${S}/netgate.c ${S}/startvoice.c ${S}/sap.c ${S}/textfont.c ${S}/fonts_data.c ${S}/i18n.c ${S}/i18n_data.c
	${S}/emu.c ${S}/emu_gl.c ${S}/system.c ${S}/disc.c ${S}/sotn.c ${S}/ff6.c ${S}/patch.c ${S}/mapcap.c ${S}/smmap.c ${S}/alttp.c ${S}/alttp_dungeon.c ${S}/smw.c ${S}/dkc.c ${S}/dkcart.c ${S}/dkc2.c ${S}/dkc3.c ${S}/mmx.c ${S}/recv.c ${S}/recv_page.c ${S}/drill.c ${S}/chuchu.c ${S}/chuchu_art.c ${S}/yi.c ${S}/profiles.c ${S}/ra.c ${S}/ra_game.c ${S}/json.c ${S}/retrodx.c ${S}/update.c ${S}/version.c ${S}/http.c ${S}/sha256.c
	${S}/android.c ${S}/clip.c ${S}/crt.c ${S}/crt_data.c ${S}/con3d.c ${S}/con3d_data.c ${S}/console_pose.c ${S}/console_launch.c ${S}/consoles.c ${S}/conlogo.c ${S}/conmenu.c ${S}/gamepic.c ${S}/folders.c ${S}/sgdb.c ${S}/sgdb_ui.c ${S}/secret.c ${S}/cocoon.c)
set_target_properties(main PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
# the 3D consoles' files, taken in by the assembler (con3d_data.c)
set_source_files_properties("${S}/con3d_data.c" PROPERTIES COMPILE_DEFINITIONS "CON3D_DIR=\"${RETRODS_ROOT}/assets/consoles\""
	OBJECT_DEPENDS "${RETRODS_ROOT}/assets/consoles/dreamcast.con;${RETRODS_ROOT}/assets/consoles/playstation.con;${RETRODS_ROOT}/assets/consoles/super-nintendo-us.con;${RETRODS_ROOT}/assets/consoles/xbox-prototype.con;${RETRODS_ROOT}/assets/consoles/light.con;${RETRODS_ROOT}/assets/consoles/loft.con;${RETRODS_ROOT}/assets/consoles/vmu.con")
set_source_files_properties("${S}/gamepic.c" PROPERTIES COMPILE_DEFINITIONS "LAUNCHBOX_FILE=\"${RETRODS_ROOT}/assets/launchbox.table\""
	OBJECT_DEPENDS "${RETRODS_ROOT}/assets/launchbox.table")
target_compile_options(main PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
target_compile_definitions(main PRIVATE RETRODS_VERSION="${RETRODS_VERSION}" RETRODS_RA)
if(RETRODS_LOCAL_BUILD)
	target_compile_definitions(main PRIVATE RETRODS_LOCAL_BUILD)
endif()
target_include_directories(main PRIVATE "${RC}/src")
target_link_libraries(main PRIVATE SDL2::SDL2 rcheevos webpdec chdr z dl android log aaudio EGL GLESv2 mediandk m)
# (libchdr's own API is exported by its header: kept inside libmain.so, apart from the SwanStation core's libchdr)
target_link_options(main PRIVATE "-Wl,--exclude-libs,libchdr.a")
