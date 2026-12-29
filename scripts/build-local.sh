#!/bin/bash
# Builds the Android APK here, as CI does (scripts/build-android.sh), for
# trying a change on the Duo without a push: dist/retrods-vX.Y.Z-android.apk.
# Then scripts/install-duo.sh puts it on the Duo. Unlike CI's, it has the
# local build's extras: HOME + SELECT (Back + Select) saves a bug report.
#
# The tools sit beside the repo, in ../toolchain (RETRODS_TOOLCHAIN to put
# them elsewhere): jdk (a JDK 17 or newer), android-sdk (platform 34 and
# build-tools 34), android-ndk, gradle-8.10.2 (CI's Gradle). Setting them up
# once is in docs/DEVICE.md ("Building and installing"). The cores are built for Android into
# ../cores the first time (about 10 minutes), after that only what changed.
#
# Signed with the release key in ~/.config/snes-ds-signing (RETRODS_KEYDIR)
# when it's there, so the APK installs over a CI build, data and settings
# kept; else debug-signed (which won't install over a release one). Its
# version code is the one installed on the Duo, when the Duo is connected
# (Android refuses a lower one; the next CI build's is higher again);
# GITHUB_RUN_NUMBER sets it by hand.
set -euo pipefail
cd "$(dirname "$0")/.."
# What's built is a commit: the tree must be clean (nothing else is asked:
# no suite run, no notes file, #147).
[ "${1:-}" != "--force" ] || { echo "build-local: --force is gone: the build asks only for a clean tree (commit, then build)" >&2; exit 2; }
[ -z "$(git status --porcelain)" ] || { echo "build-local: the tree has uncommitted changes (commit them: what's built must be a commit)" >&2; git status --short >&2; exit 1; }
T=$(cd "${RETRODS_TOOLCHAIN:-$PWD/../toolchain}" && pwd)
export JAVA_HOME="$T/jdk"
export ANDROID_HOME="$T/android-sdk" ANDROID_SDK_ROOT="$T/android-sdk"
export ANDROID_NDK_HOME="${ANDROID_NDK_HOME:-$T/android-ndk}"
export PATH="$T/gradle-8.10.2/bin:$JAVA_HOME/bin:$PATH"
for need in "$JAVA_HOME/bin/java" "$ANDROID_HOME/platforms/android-34" "$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" "$T/gradle-8.10.2/bin/gradle"; do
	[ -e "$need" ] || { echo "build-local: missing $need (see docs/DEVICE.md, Building and installing)" >&2; exit 1; }
done

KEYDIR="${RETRODS_KEYDIR:-$HOME/.config/snes-ds-signing}"
if [ -f "$KEYDIR/snes-ds-release.jks" ] && [ -f "$KEYDIR/password.txt" ]; then
	pw=$(head -n 1 "$KEYDIR/password.txt")
	export RETRODS_KEYSTORE="$KEYDIR/snes-ds-release.jks" RETRODS_KEY_ALIAS=snesds
	export RETRODS_KEYSTORE_PASSWORD="$pw" RETRODS_KEY_PASSWORD="$pw"
else
	echo "build-local: no release key in $KEYDIR: the APK is debug-signed and won't install over a release one" >&2
fi

if [ -z "${GITHUB_RUN_NUMBER:-}" ]; then
	ADB="${ADB:-/mnt/c/ProgramData/chocolatey/bin/adb.exe}"
	vc=
	if [ -x "$ADB" ]; then
		serial="${RETRODS_DUO:-$("$ADB" devices 2>/dev/null | tr -d '\r' | awk 'NR > 1 && $2 == "device" { print $1; exit }')}"
		[ -n "$serial" ] && vc=$("$ADB" -s "$serial" shell dumpsys package io.github.iosue_iulianus.retrods 2>/dev/null |
			tr -d '\r' | sed -n 's/.*versionCode=\([0-9]*\).*/\1/p' | head -n 1) || true
	fi
	export GITHUB_RUN_NUMBER="${vc:-1}"
	echo "build-local: version code $GITHUB_RUN_NUMBER${vc:+, as installed on the Duo}" >&2
fi

# a local build: HOME + SELECT (Back + Select) saves a bug report
RETRODS_LOCAL_BUILD=1 scripts/build-android.sh
