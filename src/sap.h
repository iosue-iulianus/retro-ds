/* The Dreamcast's sounds as Resident Evil 2 keeps them (.SAP, #263): a
 * count (32 bits; 3 where there are two), 4 bytes of 0, then WAVE files one after
 * another, each one channel of Yamaha's 4-bit ADPCM (format 0x20, the
 * console's sound chip's own), the low half of each byte first. */
#ifndef RETRODS_SAP_H
#define RETRODS_SAP_H

#include <stddef.h>
#include <stdint.h>

/* One sound's samples decoded, 16-bit, two for each byte */
void sap_adpcm(const uint8_t* data, size_t n, int16_t* out);
/* The first two, left and right (one alone: on both), as stereo frames,
 * malloc'd: how many, and their rate. NULL for anything else. */
int16_t* sap_decode(const uint8_t* file, size_t n, int* frames, int* rate);

#endif
