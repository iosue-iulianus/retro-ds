/* ChuChu Rocket!'s own pictures, from the disc (CCR-9): the pieces of its play
 * screens, its stage list and its goal cards, as one picture to draw from. */
#ifndef RETRODS_CHUCHU_ART_H
#define RETRODS_CHUCHU_ART_H

#include <stdint.h>

typedef enum {
	CA_SKY,                       /* the stars behind everything */
	CA_STAGE, CA_DIGIT,           /* "stage"; 0 to 9 */
	CA_SET = CA_DIGIT + 10,       /* Normal, Hard, Special, Mania, Original */
	CA_PANEL_L = CA_SET + 5, CA_PANEL_R, /* Available panels, in two halves */
	CA_ARROW,                     /* player 1's, by its way (CHU_DOWN ...) */
	CA_DASH = CA_ARROW + 4, CA_CANCEL,
	CA_NEXT,                      /* the buttons once a puzzle is solved */
	CA_LIST, CA_BLUE, CA_ORANGE, CA_NUMBERS, CA_TICK, /* the stage list: its panel, a stage, the one being played, the numbers, a tick */
	CA_BOX,                       /* a player's score */
	CA_TEAM = CA_BOX + 4,         /* a team's */
	CA_SCORE = CA_TEAM + 2,       /* 0 to 9, a score's */
	CA_CROWN = CA_SCORE + 10,     /* first to fourth */
	CA_COMPUTER = CA_CROWN + 4,   /* a computer player's name */
	CA_CARD,                      /* a challenge's goal, A to E */
	CA_CARD_NUMBER = CA_CARD + 5, /* 1 to 5 */
	CA_PLAYER_BOX = CA_CARD_NUMBER + 5, CA_COMPUTER_BOX, CA_MICE_L, CA_MICE_R,
	CA_COUNT
} ChuPiece;

typedef struct {
	uint32_t* px; /* 0xAABBGGRR */
	int w, h;
	struct { short x, y, w, h; } at[CA_COUNT];
} ChuArt;

/* NULL: a piece isn't where it should be. language: as ChuState's */
ChuArt* chu_art_load(const char* disc, int language);
void chu_art_free(ChuArt* a);

#endif
