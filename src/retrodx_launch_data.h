/* RetroDX's launch animation's art (#130), baked by tools/make_retrodx_launch.py
 * into retrodx_launch_data.c. Laid out in the Duo's top screen (1920 x 1080,
 * RDX_FRAME_W x RDX_FRAME_H), the logo at its full size in the middle. */
#ifndef RETRODS_RETRODX_LAUNCH_DATA_H
#define RETRODS_RETRODX_LAUNCH_DATA_H

#include <stddef.h>

#define RDX_FRAME_W 1920
#define RDX_FRAME_H 1080
#define RDX_SEGS 28 /* (the tool keeps it right) */
#define RDX_STROKES 14
#define RDX_PATH_N 32
#define RDX_D_OFF 64 /* the map's distances: (value / 4) - 64 px */

/* a PNG and where it sits on the frame */
typedef struct {
	const unsigned char* png;
	size_t size;
	int x, y, w, h;
} RdxImage;

enum { RDX_STROKE, RDX_DRIP };
typedef struct {
	unsigned char kind;
	unsigned char stroke; /* a drip: the stroke it hangs from (0-based) */
	float len;            /* px along it (a drip: down it) */
	float hw;             /* a stroke: half its width (px) */
	float path[RDX_PATH_N][2]; /* a stroke: the nozzle along it, in the paint's crop */
} RdxSeg;

extern const RdxImage rdxLogo;  /* the RetroDS logo at its full size */
extern const RdxImage rdxPaint; /* the paint: its colour, how opaque */
extern const RdxImage rdxMap;   /* the same crop: red the segment (1-based, 0 none), green and blue its distance */
extern const unsigned char rdxGreen[3]; /* the paint's own green (the mist) */
/* the strokes in the order they're sprayed (RDX_STROKES of them), then the drips */
extern const RdxSeg rdxSegs[RDX_SEGS];

#endif
