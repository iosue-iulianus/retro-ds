/* A Link to the Past: Retranslation Redux (docs/games/a-link-to-the-past-retranslation-redux.md):
 * a changed copy of A Link to the Past, its second screen A Link to the
 * Past's (game_alttp.c, its base), told what this copy does its own way
 * (alttp_retranslation.c). Only Redux's Retranslation patch, v10.2.4, over
 * the USA ROM: its plain Redux patch, and either with Redux's optional
 * patches, make other ROMs, not known here. */
#include "game_screens.h"
#include "alttp_retranslation.h"
#include "i18n.h"

/* its title runs 51 frames ahead of the USA ROM's: the same picture at
 * frame 807 (but for the sparkle's 30 pixels); the rest as ALTTP-9, 14 */
static const LogoSteps retranslationLogo = { .wait = 806, .minX = 48, .minY = 36, .maxX = 226, .maxY = 168, .trimBlack = true,
	                                         .dropPokeAddr = 0x7E001C, .dropPokeVal = 0x10, .dropRects = { { 48, 62, 96, 78 }, { 64, 38, 80, 166 } } };

const GameModule alttpRetranslationModule = {
	.sys = SYS_SNES,
	.ids = { "CD1C51F4" }, /* Retranslation Redux v10.2.4 (the USA ROM with "Retranslation Redux.bps") */
	.name = "A Link to the Past: Retranslation Redux",
	.title = "The Legend of Zelda: A Link to the Past (Retranslation Redux)",
	.helpTitle = "The Legend of Zelda: A Link to the Past (Retranslation Redux v10.2.4)",
	.help = N_("Redux's own items screen (tap to choose, each bottle its own), the world map as far as you've explored it, your own markers on it, and the dungeon maps."),
	.secondScreen = true,
	.base = &alttpModule,
	.variant = &alttpRetranslationKind,
	.fitsScreen = true,
	.logo = &retranslationLogo,
	.scene = "the intro",
};
