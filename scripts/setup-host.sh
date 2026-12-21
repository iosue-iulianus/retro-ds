#!/bin/bash
# Sets up the desktop (x86_64 Linux) build used for development and testing:
# SDL2 into ./deps, the libretro cores into ../cores (scripts/build-cores.sh),
# then the app (build/host/retrods, with the bsnes and SwanStation cores
# linked beside it) and the harness (build/host/retrods-harness). The
# PlayStation needs the player's BIOS in the data folder's bios/ (by
# default build/host/bios/scph5501.bin).
#
# Needs: git, cmake, make, gcc, g++, zlib and libpng headers.
#
# Run the app without a screen (saves in a folder of their own: by default
# they go beside the ROM):
#   SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy RETRODS_WINDOW=1024x1536 \
#     build/host/retrods --state-dir=/tmp/st --save_dir=/tmp/sav --input-script=script.txt GAME.sfc
# (script lines are "TICK BUTTONS" with buttons like A, B+UP or - for none,
#  "TICK SHOT:file.bmp", "TICK TAP:x,y" with x,y as fractions of the whole
#  window, "TICK QUIT")
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"
DEPS="$ROOT/deps"
mkdir -p "$DEPS"
SDL_BRANCH=${SDL_BRANCH:-release-2.30.x}

if [ ! -f "$DEPS/sdl-host/lib/libSDL2.so" ]; then
	[ -d "$DEPS/SDL2" ] || git clone --depth 1 -b "$SDL_BRANCH" https://github.com/libsdl-org/SDL.git "$DEPS/SDL2"
	cmake -S "$DEPS/SDL2" -B "$DEPS/SDL2/build-host" -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX="$DEPS/sdl-host" -DSDL_TEST=OFF -DSDL_STATIC=OFF
	make -C "$DEPS/SDL2/build-host" -j"$(nproc)" install
fi

scripts/build-cores.sh
CORES=${RETRODS_CORES:-$ROOT/../cores}

make -j"$(nproc)"
make -j"$(nproc)" tools
ln -sf "$CORES/bsnes/bsnes_libretro.so" build/host/bsnes_libretro.so
ln -sf "$CORES/swanstation/build-host/swanstation_libretro.so" build/host/swanstation_libretro.so
ln -sf "$CORES/flycast/build-host/flycast_libretro.so" build/host/flycast_libretro.so
echo "built build/host/retrods (cores: build/host/bsnes_libretro.so, swanstation_libretro.so, flycast_libretro.so) and build/host/retrods-harness"
