#!/bin/sh
# RetroDS: fetch and build the libretro cores for the host, at pinned
# commits, into ../cores (beside the repo).
#
#   scripts/build-cores.sh            bsnes (the SNES core, patched) and
#                                     SwanStation (the PlayStation's)
#   scripts/build-cores.sh flycast    only Flycast (the Dreamcast's, patched;
#                                     host only so far: issue #171)
#   scripts/build-cores.sh snes9x     also snes9x (local prototyping only:
#                                     its licence is not GPL-compatible, so
#                                     it is never distributed)
#   scripts/build-cores.sh android    all three for Android (arm64-v8a, with the NDK
#                                     in ANDROID_NDK_HOME): ../cores/bsnes/android/libretro.so,
#                                     ../cores/swanstation/android/libretro.so
#   scripts/build-cores.sh watch [CORE]   the mapping kit's core (tools/ramkit.py,
#                                     docs/MAPPING.md, #213, #226): bsnes,
#                                     swanstation or flycast. For this checkout's harness
#                                     only, built whole in its build/watched/,
#                                     never in ../cores, never for Android,
#                                     never shipped
#   scripts/build-cores.sh link [DIR] builds nothing: links the host cores
#                                     already built into DIR's build/host/
#                                     (this checkout's by default), where a
#                                     link is missing; fails, naming it, when
#                                     a core isn't built (scripts/issue-start.sh
#                                     and the heavy run, #210)
#
# A core built for the host is linked into this checkout's build/host/, where
# the app, the harness and the suite read it.
#
# bsnes gets scripts/cores/bsnes-memory.patch: libretro's bsnes exposes no
# memory through retro_get_memory_data, and RetroDS reads work RAM and loads
# and saves cartridge RAM itself (bsnes writes it only when the game is
# unloaded; a Super FX or SA-1 cartridge's battery RAM, such as Yoshi's
# Island's, lives in the coprocessor and is given out the same way); video RAM too, read for maps assembled from the game's own
# screens (A Link to the Past). It also takes states for the same instance (rewind) without
# synchronizing, so they never move the emulation forward. And it has
# retrods_hide (exported beside retro_*): layer 3 left out of the picture's
# first lines and one sprite at a place, for a game's status bar the player
# hides (Super Mario World, SMW-21); only the picture, never the game.
# And a fix to its cheats: a code kept when the list is given again kept
# neither what it replaced nor that it was on, so with more than one code
# (one is given at a time) clearing them put back only the last, and the
# rest stayed in the game till it was loaded again (Yoshi's Island's YI-18
# sounds back on: half a change left in its code).
# And for run-ahead (#135): a frame the frontend flags as run ahead and
# taken back (GET_AUDIO_VIDEO_ENABLE with the fast-savestates flag) sends
# no sound to bsnes's resampler, which no state holds (so the real frames'
# sound stays whole), and draws nothing when no picture is wanted either.
# And scripts/cores/bsnes-threads.patch (#209, an exception written in
# docs/DECISIONS.md): each chip's stack (32 KB, 3 or 4 a copy) freed as the
# core is unloaded; it was lost with each game closed.
#
# The mapping kit's bsnes gets scripts/cores/bsnes-watch.patch as well (#213):
# retrods_watch, a function called for every instruction the processor runs
# and every byte it or DMA reads and writes. It only looks: the same input
# gives the same memory and pictures (`tools/ramkit.py watched` checks). A
# build of its own, as a call on every byte would slow the game's. Its
# SwanStation (scripts/cores/swanstation-watch.patch, #226) does the same for
# what the processor and DMA read and write, with the core's interpreter in
# place of its recompiler, whose code tells nothing. And its Flycast
# (flycast-watch.patch): the processor's store queues and what the other chips
# put in memory too, always by the interpreter and on the frontend's thread.
#
# SwanStation (GPLv3, its sources GPLv2 or later) is built with CMake and
# scripts/cores/swanstation-vram.patch: its libretro port exposes no video
# RAM, and RetroDS reads the PlayStation's (1 MB) for what the game itself
# has drawn there (Symphony of the Night's logo and map). RetroDS asks for
# its software renderer through the core options (src/emu.c), so its GL
# and Vulkan code is never used. And scripts/cores/swanstation-states.patch
# (#183, an exception written in docs/DECISIONS.md): one bound in its check
# of a state's timing events, from a frame to its own CPU slice, so it takes
# back every state it saves itself. With a frame it refused one it had just
# saved two seconds into Symphony of the Night, and a refused run-ahead or
# rewind state resets the console.
#
# Flycast (its licence the GPL version 2, its own sources "version 2 or
# later") gets scripts/cores/flycast-vmu.patch: retrods_vmu_screen, the
# VMU's screen as the game wrote it (48 x 32) and how often, read only; the
# core exports nothing but retro_* otherwise. It draws with the GPU, in a
# context RetroDS gives it (src/emu_gl.c). And scripts/cores/flycast-close.patch
# (#209, an exception written in docs/DECISIONS.md): the core frees what it
# kept each time it's unloaded, its texture lock table everywhere and, on
# desktop Linux, all it skipped there (Android's build already freed that).
set -eu

BSNES_URL=https://github.com/libretro/bsnes.git
BSNES_REV=63ee22f7af8f5d1ada295c2c98fd7bf261fa62a7
SWANSTATION_URL=https://github.com/libretro/swanstation.git
SWANSTATION_REV=631f0fb31b809e0f889d7c551fe695788e39c1d3
FLYCAST_URL=https://github.com/flyinghead/flycast.git
FLYCAST_REV=ec8e7148994762bc5f6778add4f460558a19c96a
SNES9X_URL=https://github.com/libretro/snes9x.git
SNES9X_REV=204ea1c0b851f960cbf223075eb1c25641cb483c

HERE=$(cd "$(dirname "$0")/.." && pwd)
CORES=${RETRODS_CORES:-$HERE/../cores}
JOBS=$(nproc 2>/dev/null || echo 4)

# the host cores, as built: name, then where in $CORES
HOST_CORES="bsnes:bsnes/bsnes_libretro.so
swanstation:swanstation/build-host/swanstation_libretro.so
flycast:flycast/build-host/flycast_libretro.so"

if [ "${1:-}" = link ]; then
	to=${2:-$HERE}/build/host
	missing=""
	mkdir -p "$to"
	for c in $HOST_CORES; do
		l="$to/${c%%:*}_libretro.so" so="$CORES/${c#*:}"
		[ -e "$l" ] && continue
		if [ -e "$so" ]; then ln -sf "$(realpath "$so")" "$l"; else missing="$missing $so"; fi
	done
	[ -z "$missing" ] && exit 0
	echo "build-cores: not built:$missing (scripts/build-cores.sh from the main checkout builds them)" >&2
	exit 1
fi
mkdir -p "$CORES"

linked() { # name: the core just built, into this checkout
	mkdir -p "$HERE/build/host"
	for c in $HOST_CORES; do
		[ "${c%%:*}" != "$1" ] || ln -sf "$(realpath "$CORES/${c#*:}")" "$HERE/build/host/$1_libretro.so"
	done
}

fetch() { # dir url rev
	if [ ! -d "$CORES/$1/.git" ]; then
		git clone -q "$2" "$CORES/$1"
	fi
	git -C "$CORES/$1" fetch -q origin
	git -C "$CORES/$1" checkout -q "$3"
}

flycast() { # [android]
	fetch flycast "$FLYCAST_URL" "$FLYCAST_REV"
	git -C "$CORES/flycast" submodule update -q --init --recursive --depth 1 -j "$JOBS"
	git -C "$CORES/flycast" checkout -q -- .
	git -C "$CORES/flycast" apply "$HERE/scripts/cores/flycast-vmu.patch"
	git -C "$CORES/flycast" apply "$HERE/scripts/cores/flycast-close.patch"
	if [ "${1:-}" = android ]; then
		# (OpenGL ES 3 on Android: the core's own choice there)
		cmake -S "$CORES/flycast" -B "$CORES/flycast/build-android" -G Ninja -DLIBRETRO=ON -DCMAKE_BUILD_TYPE=Release \
			-DCMAKE_TOOLCHAIN_FILE="${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME to an Android NDK}/build/cmake/android.toolchain.cmake" \
			-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 > /dev/null
		cmake --build "$CORES/flycast/build-android" -j"$JOBS"
		mkdir -p "$CORES/flycast/android"
		cp "$CORES/flycast/build-android/flycast_libretro.so" "$CORES/flycast/android/libretro.so"
		echo "Flycast (Android, arm64-v8a): $CORES/flycast/android/libretro.so"
		return
	fi
	cmake -S "$CORES/flycast" -B "$CORES/flycast/build-host" -G Ninja -DLIBRETRO=ON -DCMAKE_BUILD_TYPE=Release > /dev/null
	cmake --build "$CORES/flycast/build-host" -j"$JOBS"
	linked flycast
	echo "Flycast: $CORES/flycast/build-host/flycast_libretro.so"
}
if [ "${1:-}" = flycast ]; then
	flycast
	exit 0
fi
if [ "${1:-}" = watch ]; then
	# (its sources from ../cores when they're there, which only reads them)
	W="$HERE/build/watched" core=${2:-bsnes}
	mkdir -p "$W" "$HERE/build/host"
	watched() { # url rev patch...: the core's sources, patched, in $W/$core
		if [ ! -d "$W/$core/.git" ]; then
			from="$1"
			[ ! -d "$CORES/$core/.git" ] || from="$CORES/$core"
			git clone -q --no-hardlinks "$from" "$W/$core"
		fi
		git -C "$W/$core" checkout -q -f "$2"
		shift 2
		for p in "$@"; do git -C "$W/$core" apply "$HERE/scripts/cores/$core-$p.patch"; done
	}
	failed() { tail -40 "$W/$core.log" >&2; exit 1; }
	case $core in
	bsnes)
		watched "$BSNES_URL" "$BSNES_REV" memory threads watch
		find "$W/bsnes/bsnes" "$W/bsnes/libco" -name '*.o' -not -path '*/obj/*' -delete
		make -C "$W/bsnes" -j"$JOBS" target=libretro binary=library > "$W/$core.log" 2>&1 || failed
		so=bsnes/bsnes_libretro.so ;;
	swanstation)
		watched "$SWANSTATION_URL" "$SWANSTATION_REV" vram states watch
		{ cmake -S "$W/$core" -B "$W/$core/build-host" -DCMAKE_BUILD_TYPE=Release &&
			cmake --build "$W/$core/build-host" --target swanstation_libretro -j"$JOBS"; } > "$W/$core.log" 2>&1 || failed
		so=swanstation/build-host/swanstation_libretro.so ;;
	flycast)
		# (with its submodules, which a clone of ../cores' would fetch again)
		if [ ! -d "$W/$core/.git" ] && [ -d "$CORES/$core/.git" ]; then
			mkdir -p "$W/$core"
			tar -C "$CORES/$core" --exclude=./build-host --exclude=./build-android --exclude=./android -cf - . | tar -C "$W/$core" -xf -
		fi
		rm -f "$W/$core/core/hw/sh4/retrods_watch.h" # (the patch makes it)
		watched "$FLYCAST_URL" "$FLYCAST_REV" vmu close watch
		{ git -C "$W/$core" submodule update -q --init --recursive --depth 1 &&
			cmake -S "$W/$core" -B "$W/$core/build-host" -G Ninja -DLIBRETRO=ON -DCMAKE_BUILD_TYPE=Release &&
			cmake --build "$W/$core/build-host" -j"$JOBS"; } > "$W/$core.log" 2>&1 || failed
		so=flycast/build-host/flycast_libretro.so ;;
	*) echo "build-cores: watch bsnes, swanstation or flycast, not $core" >&2; exit 2 ;;
	esac
	ln -sf "../watched/$so" "$HERE/build/host/$core-watch_libretro.so"
	echo "$core, watched (the mapping kit's harness only): $W/$so"
	exit 0
fi

fetch bsnes "$BSNES_URL" "$BSNES_REV"
git -C "$CORES/bsnes" checkout -q -- .
git -C "$CORES/bsnes" apply "$HERE/scripts/cores/bsnes-memory.patch"
git -C "$CORES/bsnes" apply "$HERE/scripts/cores/bsnes-threads.patch"
fetch swanstation "$SWANSTATION_URL" "$SWANSTATION_REV"
git -C "$CORES/swanstation" checkout -q -- .
git -C "$CORES/swanstation" apply "$HERE/scripts/cores/swanstation-vram.patch"
git -C "$CORES/swanstation" apply "$HERE/scripts/cores/swanstation-states.patch"
if [ "${1:-}" = android ]; then
	NDK="${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME to an Android NDK}"
	J="$CORES/bsnes/bsnes/target-libretro"
	# (newer NDKs' clang rejects nall's own std::is_signed specialization:
	# -Winvalid-specialization, an error by default)
	"$NDK/ndk-build" -C "$J/jni" -j"$JOBS" APP_ABI=arm64-v8a APP_PLATFORM=android-26 NDK_PROJECT_PATH="$J" \
		APP_CPPFLAGS="-Wno-invalid-specialization -Wno-unknown-warning-option"
	mkdir -p "$CORES/bsnes/android"
	cp "$J/libs/arm64-v8a/libretro.so" "$CORES/bsnes/android/libretro.so"
	echo "bsnes (Android, arm64-v8a): $CORES/bsnes/android/libretro.so"
	B="$CORES/swanstation/build-android"
	cmake -S "$CORES/swanstation" -B "$B" -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
		-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26
	cmake --build "$B" --target swanstation_libretro -j"$JOBS"
	mkdir -p "$CORES/swanstation/android"
	cp "$B/swanstation_libretro_android.so" "$CORES/swanstation/android/libretro.so"
	echo "SwanStation (Android, arm64-v8a): $CORES/swanstation/android/libretro.so"
	flycast android
	exit 0
fi
# (all of it, every time: its makefile doesn't follow headers, so a patch to
# one, bsnes-threads.patch, was left out of the objects already built)
find "$CORES/bsnes/bsnes" "$CORES/bsnes/libco" -name '*.o' -not -path '*/obj/*' -delete
make -C "$CORES/bsnes" -j"$JOBS" target=libretro binary=library
linked bsnes
echo "bsnes: $CORES/bsnes/bsnes_libretro.so"
cmake -S "$CORES/swanstation" -B "$CORES/swanstation/build-host" -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "$CORES/swanstation/build-host" --target swanstation_libretro -j"$JOBS"
linked swanstation
echo "SwanStation: $CORES/swanstation/build-host/swanstation_libretro.so"
flycast

if [ "${1:-}" = snes9x ]; then
	fetch snes9x "$SNES9X_URL" "$SNES9X_REV"
	make -C "$CORES/snes9x/libretro" -j"$JOBS"
	echo "snes9x: $CORES/snes9x/libretro/snes9x_libretro.so"
fi
