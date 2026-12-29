/* The 3D consoles, and their discs and cartridge alone (#267, #269, #273): the models tools/make_consoles.py bakes
 * (assets/consoles), drawn live with a game's own disc or cartridge label on
 * them, by SDL's OpenGL ES 2 renderer, as the CRT shaders are (crt.h).
 * What moves is worked out by the caller (console_launch.c): a Con3DPose is
 * one moment. Sizes: a console is 2 across, its middle at 0; x right, y up,
 * z to the player; angles in radians. */
#ifndef RETRODS_CON3D_H
#define RETRODS_CON3D_H

#include <SDL.h>
#include <stdbool.h>

typedef enum { CON_DREAMCAST, CON_PLAYSTATION, CON_SNES_US, CON_XBOX, CON_VMU /* the VMU, its screen the picture (#207) */, CON_COUNT } Con3DKind;

typedef struct {
	int kind;              /* Con3DKind */
	float eye[3], look[3]; /* the camera, 30 degrees high */
	float exposure;        /* 0: black */
	float lid;             /* how far it's open */
	bool disc;             /* the disc is there */
	float discMove[3], discTilt, discTurn, discSpin, discScale;
	float slot;            /* above 0: a disc that goes down through a slot this high, none of it seen below */
	bool cart;             /* the cartridge is there */
	float cartUp;          /* how far above its place in the slot */
	float power[3];        /* how far the power button is moved */
	float open, openTilt;  /* the one that opens the lid moved down; or, the Super Nintendo's, tipped on its bar */
	float sink;            /* the whole console moved down (the cartridge's push) */
	float turn;            /* the whole console turned round, under the same light */
	float light, halo;     /* the power light, and what's round it: 0 to 1 */
	float glow, glowAt[3]; /* the lamp in the console's color */
	float floor;           /* the glow on the ground under it: 0 to 1 */
	float behind;          /* and behind it, the Xbox's: 0 to 1 */
	/* the disc or the cartridge alone, large (#273): no console, the light behind it.
	 * Turned by turn, a disc also by discSpin; the rest above is the console's */
	bool alone;
	float at[3], lean, grow; /* its middle, how far its top comes to the player (a disc lies flat at 0), its size */
	float roll;              /* a cartridge tipped to one side (#268) */
	float cover;             /* how much of it there is: 0 to 1, what's behind hidden as much */
	float back[3];           /* the light behind: its middle's height, half its width and height */
	float cut[2];            /* nothing left of a slanted line: its place at the picture's top and bottom, 0 to 1 across (the wipe's band) */
	int wait;                /* not 0: a console that isn't ready isn't drawn, a little more of it is got ready instead
	                          * (con3d_want; another number each frame, so the frame counts as a new one) */
} Con3DPose;

/* the console's color (its glow, the wipe's band), 0 to 1 in linear light; its power light's */
extern const float con3dGlow[CON_COUNT][3], con3dLight[CON_COUNT][3];

/* This renderer can draw them (OpenGL ES 2). The log says why not, once. */
bool con3d_can(SDL_Renderer* ren);
/* Reads a console's file: slow (its pictures unpacked), no drawing, any thread.
 * con3d_draw does it itself for one that isn't read yet. */
void con3d_read(int kind);
/* The game's own picture on the disc or in the label's slot (RGBA32, copied;
 * NULL: none, plain grey), and for a cartridge the row of colors its label
 * folds over the top with (RGBA32, one row) */
void con3d_picture(const SDL_Surface* face, const SDL_Surface* fold);
/* The console menu's (#269), a bit each: got ready a step a frame, while a moment
 * with `wait` is drawn, so moving from one to the next never holds a frame up. */
void con3d_want(unsigned kinds);
bool con3d_ready(int kind);
/* Draws a moment into dst (the renderer's coordinates, its viewport's), added
 * to what's there: on black it's the picture itself (a disc or cartridge alone
 * covers what's there). False: nothing drawn. */
bool con3d_draw(SDL_Renderer* ren, SDL_Rect dst, const Con3DPose* p);
/* how long the last con3d_draw's own work took, ms (the log) */
double con3d_ms(void);
/* the renderer is going, or its context was lost: made again when next used */
void con3d_drop(void);
/* Done with them for now. The one of this kind stays on the GPU, for a game's
 * closing and the next start (-1: none); the rest's memory is given back. */
void con3d_keep(int kind);
/* This one's memory alone (the VMU's, its page closed) */
void con3d_let_go(int kind);

#endif
