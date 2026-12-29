/* The VMU shown while VMU Manager is open (#207; docs/games/dreamcast.md,
 * DC-24): in 3D (con3d.c's CON_VMU), the chosen save's icon in its screen's dots,
 * swaying, and turned by a finger. And its sign, on the game list's button and the
 * game page's key. */
#ifndef RETRODS_VMUSHOW_H
#define RETRODS_VMUSHOW_H

#include "ui.h"
#include "vmucard.h"

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

/* A save's icon (vmucard_icon's) as the VMU's one color has it: true, a dark dot.
 * The two tones are parted where they differ most. */
void vmushow_dots(const uint32_t icon[VMU_ICON * VMU_ICON], bool dark[VMU_ICON][VMU_ICON]);

/* What its screen shows: a save's icon (NULL: nothing). Cheap when it's the same */
void vmushow_icon(const uint32_t* icon);
/* The VMU on a black screen, at its right */
void vmushow_draw(int scr);
/* A touch on that screen: turns it */
void vmushow_touch(const Pointer* p);
/* As it stands at first */
void vmushow_rest(void);
/* Its page is closed: its memory given back */
void vmushow_close(void);

/* The sign in b (square): ink, its cut-outs in mid, the color behind it */
void vmushow_sign(int scr, SDL_Rect b, SDL_Color ink, SDL_Color mid);

#endif
