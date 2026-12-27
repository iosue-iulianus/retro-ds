/* Pictures out of Donkey Kong Country 2's and 3's cartridges, kept the same
 * way in both: colours, tiles, the packed screens, a sprite put together from
 * its pieces, a coin's eight turns; and the one picture (the atlas) each
 * game's pages are drawn from. Where things are is each game's own file's
 * (dkc2.c, dkc3.c). */
#ifndef RETRODS_DKCART_H
#define RETRODS_DKCART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ART_ROM_SIZE 0x400000

typedef struct {
	int x, y, w, h;
	int dx, dy; /* a coin's: from the middle of the one facing us to its corner */
} ArtPic;
typedef struct {
	ArtPic turn[8], grey;
	int w, h; /* the one facing us */
} ArtCoin;
typedef struct {
	uint8_t* rom;         /* as played, ART_ROM_SIZE bytes */
	uint32_t poses;       /* the sprites' table: a sprite's number is its place in it */
	uint32_t* atlas;      /* w x h, ABGR as SDL's */
	int w, h;
	int penX, penY, penH; /* where the next picture goes */
} DkcArt;

/* the cartridge, by the address the CPU sees */
const uint8_t* art_at(const DkcArt* a, uint32_t cpu);
int art_u16(const uint8_t* p);
int art_word(const DkcArt* a, uint32_t cpu);
/* packed data into out, n at most; how many (0: not packed so) */
size_t art_unpack(const DkcArt* a, uint32_t cpu, uint8_t* out, size_t n);

/* ---- colours */
uint32_t art_colour(int c);                   /* the console's 15 bits */
uint32_t art_grey(uint32_t c, int percent);   /* its grey, for what isn't collected */
uint32_t art_shade(uint32_t c, int percent);  /* so much of itself */
void art_palette(const DkcArt* a, uint32_t cpu, uint32_t pal[16]); /* 15 colours, from 1 */

/* ---- pictures in the atlas; w 0: there was no room, or nothing to draw */
int art_texel(const uint8_t* t, int x, int y); /* a tile's pixel, four bits, planar */
ArtPic art_room(DkcArt* a, int w, int h);
uint32_t* art_px(DkcArt* a, ArtPic p, int x, int y);
void art_tile(DkcArt* a, ArtPic p, int x, int y, const uint8_t* t, const uint32_t* pal);
ArtPic art_greyed(DkcArt* a, ArtPic p, int percent);
/* w x h tiles whose rows are `row` bytes apart */
ArtPic art_block(DkcArt* a, const uint8_t* t, int w, int h, int row, const uint32_t* pal);
ArtPic art_trimmed(DkcArt* a, ArtPic p);      /* only what's drawn of it */
ArtPic art_pose(DkcArt* a, int number, const uint32_t* pal);
/* a coin's eight sprites, `step` apart in the table, and the one facing us in grey */
bool art_coin(DkcArt* a, ArtCoin* c, int number, int step, int face, const uint32_t* pal);

/* a screen of the console's, 32 tiles wide, into out (`pitch` a line): `n`
 * tiles of `table`, from line `y` and column `x` on (what falls outside 256 x
 * 224 is left out). Its first colour is drawn, or with `over` left clear */
void art_screen(const uint8_t* tiles, const uint8_t* table, int n, const uint8_t* colours, int percent, bool over, int x, int y, uint32_t* out, int pitch);

#endif
