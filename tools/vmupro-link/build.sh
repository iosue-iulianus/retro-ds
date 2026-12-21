#!/bin/bash
# Builds the VMU Pro test app (retrods-link.vmupack), or with PROBE=name one
# of the probes (probe-name.vmupack), into out/. Needs ESP-IDF 5.4 and
# 8BitMods' SDK, where the workspace keeps them unless told otherwise:
#   IDF=../toolchain/esp-idf  IDF_TOOLS_PATH=../toolchain/espressif  VMUPRO_SDK=../vmupro-sdk
#
#   tools/vmupro-link/build.sh                 the app
#   PROBE=readdir tools/vmupro-link/build.sh   one probe
#   tools/vmupro-link/build.sh all             the app and every probe
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
WS=$(cd "$HERE/../../.." && pwd)
IDF=${IDF:-$WS/toolchain/esp-idf}
export IDF_TOOLS_PATH=${IDF_TOOLS_PATH:-$WS/toolchain/espressif}
export VMUPRO_SDK=${VMUPRO_SDK:-$WS/vmupro-sdk}
PROBES="readdir stat udp listen select timeout clock rename"
if [ "${1:-}" = all ]; then
	PROBE= "$0"
	for p in $PROBES; do PROBE=$p "$0"; done
	exit 0
fi
. "$IDF/export.sh" > /dev/null 2>&1
name=${PROBE:+probe-$PROBE}
name=${name:-retrods-link}
# (a build folder for each: the probes differ only by a definition)
B="$HERE/build-$name"
cd "$HERE"
cp "$VMUPRO_SDK/examples/network/sdkconfig.defaults" "$HERE/sdkconfig.defaults"
mkdir -p "$B"
[ -f "$B/CMakeCache.txt" ] || idf.py -B "$B" -D SDKCONFIG="$B/sdkconfig" set-target esp32s3 > "$B.log" 2>&1
idf.py -B "$B" -D SDKCONFIG="$B/sdkconfig" build >> "$B.log" 2>&1 || { tail -30 "$B.log"; exit 1; }
# the packer wants the project's folder with build/<name>.app.elf, its
# metadata and a 76 x 76 icon (the SDK's default one)
P="$B/pack"
rm -rf "$P" && mkdir -p "$P/build" "$HERE/out"
cp "$B/retrods_link.app.elf" "$P/build/$name.app.elf"
cp "$VMUPRO_SDK/tools/packer/default_icon.bmp" "$P/icon.bmp"
if [ -n "${PROBE:-}" ]; then
	sed "s/RetroDS Link test/RetroDS probe: $PROBE/" metadata.json > "$P/metadata.json"
else
	cp metadata.json "$P/metadata.json"
fi
# (the system's Python: ESP-IDF's own has no Pillow)
/usr/bin/python3 "$VMUPRO_SDK/tools/packer/packer.py" --projectdir "$P" --appname "$name" --meta metadata.json --icon icon.bmp --sdkversion 2.0.0 >> "$B.log" 2>&1 || { tail -30 "$B.log"; exit 1; }
cp "$P/$name.vmupack" "$HERE/out/$name.vmupack"
ls -la "$HERE/out/$name.vmupack"
