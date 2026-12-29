#!/usr/bin/env bash
# No game data in the repository (it is public): fails when the files a
# change adds or changes include games' files (ROMs, discs, BIOS, states,
# saves) by name, or by their first bytes whatever the name; a picture or
# clip outside the allowlist (scripts/ci/game-data-allow.txt), since a new
# screenshot of a game is a choice the owner makes; or a file over 2 MB
# outside the allowlist. Run by CI on every pull request into retrods
# (.github/workflows/checks.yml). The same check as hakux-ds's
# ds/ci/no-game-data.sh, with RetroDS's systems.
#
#   scripts/ci/no-game-data.sh BASE [HEAD]   the files changed from BASE to HEAD (default HEAD)
#   scripts/ci/no-game-data.sh all           every file in the work tree that git tracks
#   scripts/ci/no-game-data.sh test          its self-test, on a repository built in the test
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
allow=$here/game-data-allow.txt

# games' files by name (lower case): Super Nintendo ROMs, PlayStation discs
# and BIOS (.bin: a disc track, a BIOS or a RAM dump), archives (ROMs come
# zipped), states, saves and memory cards, RetroDS's seen record
rom_ext='sfc|smc|swc|fig|bs|st|bin|cue|iso|img|chd|pbp|ccd|sub|mds|mdf|ecm|cdi|zip|7z|rar'
save_ext='state|rzip|srm|sav|mcd|mcr|mc|gme|vmp|psv|alttp1|ss[0-9]|state[0-9]+|auto'
media_ext='png|jpg|jpeg|gif|webp|bmp|tga|dds|avif|heic|mp4|webm|mkv|mov|avi'
max_kb=2048

# allowed: a path matching a line of the allowlist (shell globs, * crosses
# folders; # comments)
allowed() {
  local path=$1 pat
  while IFS= read -r pat; do
    pat=${pat%%#*}
    pat=${pat#"${pat%%[![:space:]]*}"}
    pat=${pat%"${pat##*[![:space:]]}"}
    [ -z "$pat" ] && continue
    # shellcheck disable=SC2053
    [[ $path == $pat ]] && return 0
  done < "$allow"
  return 1
}

# N bytes of FILE from offset AT, as unsigned decimals on one line
bytes() { od -An -v -tu1 -j "$2" -N "$3" "$1" | tr -s ' \n' ' '; }

# whether FILE (SIZE bytes) has a Super Nintendo cartridge header: the
# checksum and its complement at LoROM's, HiROM's or ExHiROM's place (after
# a 512-byte copier header if there is one), and a map mode byte
snes_rom() {
  local f=$1 size=$2 skip=0 at map comp sum
  [ "$size" -ge 131072 ] || return 1
  [ $((size % 1024)) = 512 ] && skip=512
  for at in $((0x7FC0)) $((0xFFC0)) $((0x40FFC0)); do
    [ $((skip + at + 32)) -le "$size" ] || continue
    read -r -a b <<< "$(bytes "$f" $((skip + at)) 32)"
    [ "${#b[@]}" = 32 ] || continue
    map=${b[21]}
    comp=$(( b[28] | b[29] << 8 ))
    sum=$(( b[30] | b[31] << 8 ))
    if [ $((comp ^ sum)) = 65535 ] && [ $((map & 0xE0)) = 32 ]; then return 0; fi
  done
  return 1
}

# why FILE (a file in the work tree) is game data, or nothing
verdict() {
  local path=$1 lower name ext size head12 vendored=0
  lower=$(echo "$path" | tr 'A-Z' 'a-z')
  name=${lower##*/}
  ext=${name##*.}
  [ "$ext" = "$name" ] && ext=
  # vendored libraries: only the first bytes are checked
  case $path in third_party/*) vendored=1 ;; esac
  if [ "$vendored" = 0 ]; then
    if [[ $ext =~ ^($rom_ext)$ ]]; then echo "a game, disc, BIOS or archive by its name (.$ext)"; return 0; fi
    if [[ $ext =~ ^($save_ext)$ ]] || [[ $name =~ \.state([0-9.]|$) ]]; then echo "a state or save by its name (.$ext)"; return 0; fi
  fi
  [ -f "$path" ] || return 0
  size=$(wc -c < "$path")
  head12=$(od -An -v -tx1 -N 12 "$path" | tr -d ' \n')
  case $head12 in
    00ffffffffffffffffffff00) echo "a disc image by its first bytes (a CD sector's sync)"; return 0 ;;
    4d436f6d70724844*) echo "a CHD disc by its first bytes (MComprHD)"; return 0 ;;
    00504250*) echo "a PBP disc by its first bytes"; return 0 ;;
    52415354415445*) echo "a state by its first bytes (RASTATE)"; return 0 ;;
    23525a4950760123*) echo "a compressed state by its first bytes (#RZIPv1#)"; return 0 ;;
    3132332d3435362d535444*) echo "a memory card by its first bytes (DexDrive)"; return 0 ;;
    00504d56*) echo "a memory card by its first bytes (VMP)"; return 0 ;;
  esac
  if [ "$size" = 131072 ] && [ "${head12:0:4}" = 4d43 ]; then
    echo "a PlayStation memory card by its first bytes (MC, 128 KB)"; return 0
  fi
  if [ "$size" -ge 32774 ] && [ "$(head -c 32774 "$path" | tail -c 5 | tr -d '\0')" = CD001 ]; then
    echo "a disc image by its ISO 9660 header (CD001)"; return 0
  fi
  if [ "$size" = 524288 ] && [ "$(head -c 291 "$path" | tail -c 27 | tr -d '\0')" = "Sony Computer Entertainment" ]; then
    echo "a PlayStation BIOS by its bytes"; return 0
  fi
  if snes_rom "$path" "$size"; then echo "a Super Nintendo ROM by its cartridge header"; return 0; fi
  [ "$vendored" = 1 ] && return 0
  if [[ $ext =~ ^($media_ext)$ ]] && ! allowed "$path"; then
    echo "a picture or clip not in scripts/ci/game-data-allow.txt"; return 0
  fi
  if [ $(( (size + 1023) / 1024 )) -gt "$max_kb" ] && ! allowed "$path"; then
    echo "over 2 MB ($(( (size + 1023) / 1024 )) KB) and not in scripts/ci/game-data-allow.txt"; return 0
  fi
}

# the verdicts for the paths on stdin (NUL-separated)
judge() {
  local bad=0 path why
  while IFS= read -r -d '' path; do
    why=$(verdict "$path")
    if [ -n "$why" ]; then
      echo "::error file=$path::game data? $path: $why"
      bad=1
    fi
  done
  if [ "$bad" = 1 ]; then
    echo "The repository is public: no ROMs, discs, BIOS, states, saves or screenshots in it (CLAUDE.md, Rules: Never committed)." >&2
    echo "If a file is the project's own (an icon, the owner's art, a README picture), add it to scripts/ci/game-data-allow.txt." >&2
    return 1
  fi
  echo "no game data in the files checked"
}

check() { git diff -z --name-only --diff-filter=AMR "$1" "${2:-HEAD}" | judge; }

selftest() {
  local t fails=0
  t=$(mktemp -d)
  trap 'rm -rf "$t"' RETURN
  (
    cd "$t"
    git init -q && git config user.email t@t && git config user.name t
    mkdir -p scripts/ci
    printf 'android/app/src/main/res/*\n# the README'"'"'s own\ndocs/media/mine.webp\nsrc/big_table.c\n' > scripts/ci/game-data-allow.txt
    echo base > README.md
    git add -A && git commit -qm base
  )
  allow=$t/scripts/ci/game-data-allow.txt
  # FILE's verdict against WANT (ok or bad)
  judge1() {
    local file=$1 want=$2 why=${3:-} got
    got=$(cd "$t" && verdict "$file")
    if { [ "$want" = ok ] && [ -n "$got" ]; } || { [ "$want" = bad ] && [ -z "$got" ]; }; then
      echo "FAIL $file${why:+ ($why)}: wanted $want, got '${got:-ok}'"; fails=$((fails + 1))
    else
      echo "ok   $file${why:+ ($why)} ($want${got:+: $got})"
    fi
  }
  # one case: FILE written with CONTENT (printf's escapes), expected ok or bad
  case1() {
    mkdir -p "$t/$(dirname "$1")"
    printf "$2" > "$t/$1"
    judge1 "$1" "$3"
  }
  case1 "roms/Super Metroid (USA).sfc" "x" bad
  case1 "roms/game.SMC" "x" bad
  case1 "psx/sotn.cue" "FILE x" bad
  case1 "psx/Track 01.bin" "x" bad
  case1 "bios/scph5501.bin" "x" bad
  case1 "disc.chd" "x" bad
  case1 "roms/game.zip" "x" bad
  case1 "states/sm.state" "x" bad
  case1 "states/sm.slot2.state" "x" bad
  case1 "states/sm.state3" "x" bad
  case1 "states/sm.state.auto" "x" bad
  case1 "states/old.gbadual.ss0" "x" bad
  case1 "saves/alttp.srm" "x" bad
  case1 "saves/yi.sav" "x" bad
  case1 "cards/epsxe000.mcd" "x" bad
  case1 "test-data/duo-seen.alttp1" "x" bad
  case1 "third_party/lib/table.bin" "x" ok
  case1 "renamed.txt" "RASTATE\001MEM " bad
  case1 "renamed.dat" "#RZIPv\001#xxxx" bad
  case1 "track.raw" "\000\377\377\377\377\377\377\377\377\377\377\000\002" bad
  case1 "disc.dat" "MComprHD\000\000\000\174" bad
  case1 "docs/screenshot.png" "x" bad
  case1 "docs/media/new-shot.webp" "x" bad
  case1 "shots/both-screens.bmp" "x" bad
  case1 "clips/reel.mp4" "x" bad
  case1 "android/app/src/main/res/mipmap-hdpi/icon.png" "x" ok
  case1 "docs/media/mine.webp" "x" ok
  case1 "src/code.c" "int main(void) { return 0; }" ok
  case1 "docs/notes.md" "notes" ok
  case1 "tools/ra/smw-check.json" "{}" ok
  # a Super Nintendo ROM renamed: a LoROM header (map mode 0x20, checksum
  # 0x1234 and its complement), plain and behind a copier header; then a
  # HiROM one; and the same size of zeros, which is no ROM
  rom() {
    local f=$t/$1 skip=$2 at=$3
    head -c $((262144 + skip)) /dev/zero > "$f"
    printf '\040' | dd of="$f" bs=1 seek=$((skip + at + 0x15)) conv=notrunc status=none
    printf '\313\355\064\022' | dd of="$f" bs=1 seek=$((skip + at + 0x1C)) conv=notrunc status=none
  }
  rom lorom.dat 0 $((0x7FC0)); judge1 lorom.dat bad "a LoROM"
  rom copier.txt 512 $((0x7FC0)); judge1 copier.txt bad "a LoROM with a copier header"
  rom hirom.dat 0 $((0xFFC0)); judge1 hirom.dat bad "a HiROM"
  head -c 262144 /dev/zero > "$t/zeros.dat"; judge1 zeros.dat ok "256 KB of zeros"
  # a memory card: MC and 128 KB
  { printf 'MC'; head -c $((131072 - 2)) /dev/zero; } > "$t/card.dat"; judge1 card.dat bad "a memory card"
  # a cooked disc image: CD001 at 0x8001
  { head -c 32769 /dev/zero; printf 'CD001'; } > "$t/cooked.dat"; judge1 cooked.dat bad "an ISO 9660 image"
  # a BIOS: Sony's name at 0x108, 512 KB
  { head -c 264 /dev/zero; printf 'Sony Computer Entertainment Inc.'; head -c $((524288 - 264 - 32)) /dev/zero; } > "$t/b.dat"
  judge1 b.dat bad "a BIOS"
  # over 2 MB, and the same allowed
  head -c $((3 * 1024 * 1024)) /dev/zero | tr '\0' 'x' > "$t/big.dat"; judge1 big.dat bad "over 2 MB"
  mkdir -p "$t/src" && cp "$t/big.dat" "$t/src/big_table.c"; judge1 src/big_table.c ok "over 2 MB, allowed"
  rm -rf "$t"/* && (cd "$t" && git checkout -q -- . )
  # the whole check over commits: a good change passes, a bad one fails, a deletion passes
  (cd "$t" && echo x > ok.c && git add -A && git commit -qm good)
  if (cd "$t" && check HEAD~1 HEAD > /dev/null); then echo "ok   check passes a good change"; else echo "FAIL check refused a good change"; fails=$((fails + 1)); fi
  (cd "$t" && echo x > game.sfc && git add -A && git commit -qm bad)
  if (cd "$t" && check HEAD~1 HEAD > /dev/null 2>&1); then echo "FAIL check passed game.sfc"; fails=$((fails + 1)); else echo "ok   check refuses a change adding game.sfc"; fi
  (cd "$t" && git rm -q game.sfc && git commit -qm gone)
  if (cd "$t" && check HEAD~1 HEAD > /dev/null); then echo "ok   a deleted file passes"; else echo "FAIL a deletion was refused"; fails=$((fails + 1)); fi
  (cd "$t" && git mv ok.c ok.state && git commit -qm renamed)
  if (cd "$t" && check HEAD~1 HEAD > /dev/null 2>&1); then echo "FAIL check passed a rename to .state"; fails=$((fails + 1)); else echo "ok   check refuses a rename to .state"; fi
  [ "$fails" = 0 ] && echo "self-test: all passed" || { echo "self-test: $fails failed"; return 1; }
}

case ${1:-} in
  test) selftest ;;
  all) git ls-files -z | judge ;;
  "") echo "usage: scripts/ci/no-game-data.sh BASE [HEAD] | all | test" >&2; exit 2 ;;
  *) check "$@" ;;
esac
