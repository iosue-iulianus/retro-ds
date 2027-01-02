/* ChuChu Rocket!'s own pictures, from the disc (CCR-9): the pieces of its play
 * screens and its goal cards, as one picture to draw from. */
#ifndef RETRODS_CHUCHU_ART_H
#define RETRODS_CHUCHU_ART_H

#include <stdint.h>

typedef enum {
	CA_SKY,                       /* the stars behind everything */
	CA_STAGE, CA_DIGIT,           /* "stage"; 0 to 9 */
	CA_SET = CA_DIGIT + 10,       /* Normal, Hard, Special, Mania, Original */
	CA_PANEL = CA_SET + 5,        /* Available panels */
	CA_ARROW,                     /* player 1's, by its way (CHU_DOWN ...) */
	CA_DASH = CA_ARROW + 4, CA_CANCEL, /* without the triggers' names over them */
	CA_NEXT,                      /* the buttons once a puzzle is solved */
	CA_BOX,                       /* a player's score */
	CA_TEAM = CA_BOX + 4,         /* a team's */
	CA_SCORE = CA_TEAM + 2,       /* 0 to 9, a score's */
	CA_CROWN = CA_SCORE + 10,     /* first to fourth */
	CA_COMPUTER = CA_CROWN + 4,   /* a computer player's name */
	CA_CARD,                      /* a challenge's goal, A to E */
	CA_CARD_NUMBER = CA_CARD + 5, /* 1 to 5 */
	CA_PLAYER_BOX = CA_CARD_NUMBER + 5, CA_COMPUTER_BOX, CA_MICE,
	CA_BAND,                      /* the banner's band */
	CA_STAGE_WORD, CA_STAGE_CLEARED, CA_CHALLENGE_WORD, CA_CHALLENGE_CLEARED, CA_CHALLENGE_FAILED, CA_EXCELLENT,
	CA_LETTER,                    /* A to E, as the banner has them */
	CA_ROCKET = CA_LETTER + 5,    /* an option: not lit, lit; not lit and flying the other way. Its body starts CA_ROCKET_LEFT in from the piece's left (the last: right) */
	CA_TRY_AGAIN = CA_ROCKET + 3, CA_STAGE_SELECT,
	CA_TIMES,                     /* the total before, this stage's, the total now */
	CA_PAUSED = CA_TIMES + 3, CA_RESUME, CA_QUIT,
	CA_SAYS,                      /* a speech bubble: not lit, lit */
	CA_TAIL_R = CA_SAYS + 2,      /* ... its tail, to the right */
	CA_TAIL_L = CA_TAIL_R + 2,    /* ... to the left */
	CA_CAT = CA_TAIL_L + 2,
	CA_TAP_START,                 /* "TAP OR PRESS START BUTTON!" (CCR-18) */
	CA_TAP_SET, CA_TAP_POINTS,    /* the hint under a list of stages, saying to tap; w 0: not in this language */
	/* words in white, to lie on a rocket (CCR-19); w 0: not in this language */
	CA_SAY_PREVIOUS, CA_SAY_ENTER, CA_SAY_START, CA_SAY_START_GAME, CA_SAY_CANCEL, CA_SAY_NEXT, CA_SAY_HELP,
	CA_PAUSE,                     /* a button with "Pause" */
	/* Puzzle Edit's (CCR-20): its tools' names and Exit, on its own green; what
	 * File's and Play's buttons say, on white */
	CA_TOOL, CA_EXIT = CA_TOOL + 8, CA_DO_FILE, CA_DO_PLAY = CA_DO_FILE + 4,
	CA_SAVE_OK = CA_DO_PLAY + 3,
	CA_SAY_YES, CA_SAY_NO, CA_SAY_DONE, CA_SAY_SYMBOLS,
	CA_COUNT
} ChuPiece;

#define CA_ROCKET_LEFT 3

typedef struct {
	uint32_t* px; /* 0xAABBGGRR */
	int w, h;
	struct { short x, y, w, h; } at[CA_COUNT];
} ChuArt;

/* NULL: a piece isn't where it should be. language: as ChuState's */
ChuArt* chu_art_load(const char* disc, int language);
void chu_art_free(ChuArt* a);

#endif
