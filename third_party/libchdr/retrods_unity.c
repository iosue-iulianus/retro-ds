/* libchdr in one file for RetroDS (src/disc.c reads .chd discs with it):
 * the decoders only, zlib the system's. Built with libchdr's own defaults
 * (WANT_RAW_DATA_SECTOR=1, WANT_SUBCODE=1, VERIFY_BLOCK_CRC=1: without the
 * subcode decoded, the hunk's CRC is checked over bytes nobody wrote),
 * CHDR_SYSTEM_ZLIB and symbols hidden but chd.h's own (the Makefile, the
 * Android CMakeLists.txt, which hides those too with --exclude-libs). The
 * SwanStation core carries a libchdr too: the desktop program exports
 * nothing and libmain.so exports none of it, so neither binds to the
 * other's. */
#include "deps/lzma-25.01/src/LzmaDec.c"
#include "deps/zstd-1.5.7/zstddeclib.c"

#include "src/libchdr_bitstream.c"
#include "src/libchdr_cdrom.c"
#include "src/libchdr_chd.c"
#include "src/libchdr_codec_cdfl.c"
#include "src/libchdr_codec_cdlz.c"
#include "src/libchdr_codec_cdzl.c"
#include "src/libchdr_codec_cdzs.c"
#include "src/libchdr_codec_flac.c"
#include "src/libchdr_codec_huff.c"
#include "src/libchdr_codec_lzma.c"
#include "src/libchdr_codec_zlib.c"
#include "src/libchdr_codec_zstd.c"
#include "src/libchdr_flac.c"
#include "src/libchdr_huffman.c"
