/* RetroDC's start animation's art (#171), baked by tools/make_retrodc_launch.py
 * into retrodc_launch_data.c. Laid out in the Duo's top screen (1920 x 1080,
 * RDC_FRAME_W x RDC_FRAME_H), the logo at its full size in the middle. */
#ifndef RETRODS_RETRODC_LAUNCH_DATA_H
#define RETRODS_RETRODC_LAUNCH_DATA_H

#include <stddef.h>

#define RDC_FRAME_W 1920
#define RDC_FRAME_H 1080
#define RDC_SEGS 5      /* the paint's pieces: the top box, the bottom box, D, C, beta */
#define RDC_ROUTE_N 240
#define RDC_D_OFF 16     /* the map's distances: (value / 4) - 16 px */
#define RDC_UNIT 1.16592f /* a unit of the mockup's drawing (its logo 892 x 367), in px */

/* a PNG and where it sits on the frame */
typedef struct {
	const unsigned char* png;
	size_t size;
	int x, y, w, h;
} RdcImage;

extern const RdcImage rdcRetro;       /* RETRO, the logo's red */
extern const RdcImage rdcRetroOrange; /* the same in RetroDC's orange */
extern const RdcImage rdcDs;          /* the boxed DS */
extern const RdcImage rdcPaint;       /* the boxes, D, C and beta in orange, finished */
extern const RdcImage rdcMap;         /* the same crop: red the piece (1-based, 0 none), green and blue its distance */
extern const unsigned char rdcOrange[3];
extern const float rdcLen[RDC_SEGS];  /* each piece's length: round a box, across a letter (px) */
/* the dot's route, x, y and how far along (px); and along it: where the top
 * box starts and ends, where the bottom box starts, the end */
extern const float rdcRoute[RDC_ROUTE_N][3];
extern const float rdcMarks[4];

#endif
