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
here=tools/androidtest
[ $# -gt 0 ] || set -- plain
for v in "$@"; do
	case $v in plain | asan) ;; *) echo "usage: build.sh [plain] [asan]" >&2; exit 2 ;; esac
done
# the app as one command, every source on it (the Makefile's app-command)
cmd=$(make -s app-command 2>/dev/null | grep -- "-o build/host/retrods" | head -1)
[ -n "$cmd" ] || { echo "no command from make app-command (run scripts/setup-host.sh and make first)" >&2; exit 1; }
extra=""
for f in src/http.c src/update.c src/sha256.c src/esde.c; do
	case " $cmd " in *" $f "*) ;; *) extra="$extra $f" ;; esac
done
libs=""
for l in libEGL.so.1 libGLESv2.so.2 libcurl.so.4; do
	p=$(ls /usr/lib/*/"$l" /usr/lib/"$l" 2>/dev/null | head -1)
	[ -n "$p" ] && libs="$libs $p"
done
# src/clip.c's Android half is the NDK's media codecs: stubs_clip.c stands in
cmd=$(printf '%s' "$cmd" | sed "s# src/clip\.c # #")
case " $cmd " in *" src/clip.c "*) echo "build.sh: src/clip.c still in the link command" >&2; exit 1 ;; esac
pids=""
for v in "$@"; do
	out=build/host/retrods-android san=""
	[ "$v" = plain ] || out=$out-asan san="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer "
	one=$(printf '%s' "$cmd" | sed "s#-o build/host/retrods#$san-D__ANDROID__ -Isrc -I$here/include -o $out $here/stubs_gpu.c $here/stubs_ra.c $here/stubs_extra.c $here/stub_main.c $here/stubs_update.c $here/stubs_clip.c$extra#")
	( eval "$one $libs" && echo "built $out" ) &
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
