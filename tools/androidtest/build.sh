#!/bin/sh
# Builds build/host/retrods-android: the desktop app compiled as for Android
# (__ANDROID__ on), with these stand-ins for src/android.c's glue, so the
# Android-only code in the shared files (library.c's Settings and Folders,
# ui.c's second display, update.c's APK path...) can be run and looked at
# headless. See README.md beside this file. Run from anywhere after `make`.
# `build.sh asan`: the same under the address and undefined-behaviour
# sanitizers, build/host/retrods-android-asan (a pointer the recorded draws
# kept past its time reads fine without them more often than not, #120).
# `build.sh plain asan`: both, side by side (scripts/pr-check.sh).
set -e
cd "$(dirname "$0")/../.."
[ $# -gt 0 ] || set -- plain
for v in "$@"; do
	case $v in plain | asan) ;; *) echo "usage: build.sh [plain] [asan]" >&2; exit 2 ;; esac
done
libs=""
for l in libEGL.so.1 libGLESv2.so.2 libcurl.so.4; do
	p=$(ls /usr/lib/*/"$l" /usr/lib/"$l" 2>/dev/null | head -1)
	[ -n "$p" ] && libs="$libs $p"
done
# each through the Makefile (ANDROIDTEST=1: the stand-ins here, and
# stubs_clip.c for src/clip.c's Android half, the NDK's media codecs),
# file by file in a folder of its own (#217), then beside build/host's app
pids=""
for v in "$@"; do
	out=build/host/retrods-android dir=build/androidtest san=""
	[ "$v" = plain ] || out=$out-asan dir=$dir-asan san="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer"
	( make -j"$(nproc)" OUT=$dir ANDROIDTEST=1 ANDROIDTEST_FLAGS="$san" ANDROIDTEST_LIBS="$libs" >/dev/null &&
	  cp -p $dir/retrods $out && echo "built $out" ) &
	pids="$pids $!"
done
ok=1
for p in $pids; do wait "$p" || ok=0; done
[ "$ok" = 1 ] || exit 1
# the cores as the APK has them (scripts/build-android.sh): bsnes three times
# under its own names, SwanStation once; copies, so each loads apart.
# stub_main.c points RETRODS_CORE_DIR here unless it's set.
mkdir -p build/host/android-cores
for c in a b c; do cp -u build/host/bsnes_libretro.so build/host/android-cores/libsnes_$c.so; done
cp -u build/host/swanstation_libretro.so build/host/android-cores/libswanstation.so
echo "the cores: build/host/android-cores"
