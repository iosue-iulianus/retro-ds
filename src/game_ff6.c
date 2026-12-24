/* Final Fantasy VI's second screen in a play session (FF6-2 to 5,
 * docs/games/final-fantasy-vi.md): the game's own battle windows and main
 * menu moved over from the game screen (as Symphony of the Night's menu
 * is), touch on the battle commands done with the game's own buttons;
 * src/ff6.c reads the game. */
#include "game_screens.h"
#include "i18n.h"
#include "ff6.h"
#include "android.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool f6; /* this game is Final Fantasy VI (its module is open) */

static Ff6Part part = FF6_OTHER;
/* the pictures moved over: the battle strip, the whole menu screen */
static SDL_Texture* stripTex[2];
static SDL_Texture* menuTex[2];
static int texW, texH;
static bool stripDirty, menuDirty;

/* FF6-5: the party screen RetroDS draws (src/ff6.c), while walking */
static Ff6Rom* rom6;
static Ff6Party party, partyDrawn;
static bool partyValid, partyDirty;
static int bright = 15; /* FF6-5: the game's own brightness now (its fades), for the party screen */
static int logoBright = 15; /* FF6-4: the logo's, with the menu as it comes up and as it leaves */
static bool menuUp;         /* the menu has been at its full brightness since it opened */
static int menuPeak, menuStall; /* the brightest its picture has been (a dark window style and font never reach 15); frames it hasn't risen */
static Ff6Out out;     /* FF6-6: a tap outside battle (the dialogue's A) */
static bool dark;      /* FF6-1: the logo held back: black till the game's title has shown it (ff6_dark) */
static Ff6Walk walk;   /* FF6-5: control and scenes (ff6_walk_tick) */
static bool walkShown; /* the party screen shows now: not during the opening or a long scene */
static uint32_t* partyPx;
static SDL_Texture* partyTex[2];

/* FF6-2, FF6-3: the battle screen RetroDS draws and its taps (src/ff6.c's
 * Ff6Play: the page, the list's scroll, the presses a tap makes) */
static Ff6Play play;
static bool held;             /* a finger is down on the battle page */
static int heldX, heldY, heldFrames; /* where (the page's pixels), and for how long */
static bool bviewDirty;
static uint32_t* battlePx;
static SDL_Texture* battleTex[2];
/* FF6-2: the party on the game screen, where the battle windows were */
static uint32_t* stripPx;
static SDL_Texture* partyStripTex[2];
static bool stripPxDirty, stripValid;
static uint32_t hintPx[FF6_HINT_W * FF6_HINT_H]; /* FF6-2: "Tap or press A" (Slot's reels stopped) */
static SDL_Texture* hintTex[2];
static bool hintMade;
static Ff6BattleView stripDrawn;
/* FF6-7: the opening's march, its ground carried on down this screen */
static Ff6MarchView march; /* read after each frame (ff6_march_tick) */
static bool marchOn;       /* the march is on, and what the game's picture shows is known */
static int marchFrames;    /* frames of the march so far (the log's) */
static uint32_t* marchPx;   /* (the march's picture, and the title's sky's: never both) */
static SDL_Texture* marchTex[2];
static int marchW, marchH; /* the texture's size: the lines and columns this screen takes */
/* FF6-8: the title's sky, carried on over this screen */
static Ff6MarchView title; /* read after each frame (ff6_title_tick) */
static bool titleOn;       /* the title's picture is up, and what the game's picture shows is known */
static int titleFrames;    /* frames of it so far (the log's) */
static Ff6Bolts bolts;     /* the lightning's bolts here too (the owner's exception) */
/* FF6-9: the opening narration's scenes carried on over this screen, their
 * people as RetroDS stages them past the game's screen and the mountaintop's
 * descent. RETRODS_FF6_NARRATION, for mockups: `off` none of it (black),
 * `bg` the backgrounds alone, `people` the people as the game's object table
 * has them */
static Ff6FieldView* field; /* read after each frame of the narration (ff6_field_tick) */
static bool narrOn;         /* the narration's script is running */
static bool fieldOn;        /* and what its picture shows is known */
static int fieldWhat = -1;  /* what to draw of it (FF6_FIELD_BG, FF6_FIELD_OBJS); 0: nothing; -1: not asked yet */
static int fieldFrames;     /* frames of it so far (the log's) */

static bool ff6_open(const char* rom, const char* code) {
	(void) code;
	f6 = true;
	if (f6 && !rom6) rom6 = ff6_rom_load(rom);
	if (f6 && !partyPx) partyPx = malloc(sizeof(uint32_t) * FF6_PIC_W * FF6_PIC_H);
	if (f6 && !battlePx) battlePx = malloc(sizeof(uint32_t) * FF6_BATTLE_W * FF6_BATTLE_H);
	if (f6 && !stripPx) stripPx = malloc(sizeof(uint32_t) * FF6_STRIP_W * FF6_STRIP_H);
	ff6_play_reset(&play);
	ff6_out_reset(&out);
	stripValid = false;
	partyValid = false;
	part = FF6_OTHER;
	/* (from power-on nothing has run yet: black, not a frame of the logo) */
	dark = f6 && rom6 && ff6_dark(&emu, rom6);
	memset(&walk, 0, sizeof walk), walkShown = false;
	if (f6 && !marchPx) marchPx = malloc(sizeof(uint32_t) * FF6_MARCH_MAX_W * FF6_MARCH_MAX_H);
	memset(&march, 0, sizeof march), marchOn = false, marchFrames = 0;
	memset(&title, 0, sizeof title), titleOn = false, titleFrames = 0;
	memset(&bolts, 0, sizeof bolts);
	if (f6) fprintf(stderr, "ff6: Final Fantasy VI (FF6-1 to 7)\n");
	return true;
}

static void free_tex(SDL_Texture** t) {
	for (int i = 0; i < 2; ++i) {
		if (t[i]) SDL_DestroyTexture(t[i]);
		t[i] = NULL;
	}
}

static void ff6_free(void) {
	free_tex(partyTex);
	ff6_rom_free(rom6), rom6 = NULL;
	free(partyPx), partyPx = NULL;
	free_tex(battleTex);
	free(battlePx), battlePx = NULL;
	free_tex(partyStripTex);
	free(stripPx), stripPx = NULL;
	ff6_play_reset(&play);
	ff6_out_reset(&out);
	dark = false;
	partyValid = false;
	free_tex(stripTex);
	free_tex(menuTex);
	free_tex(hintTex);
	free_tex(marchTex);
	free(marchPx), marchPx = NULL;
	marchOn = titleOn = false;
	texW = texH = 0;
	f6 = false;
}

static void ff6_textures(void) {
	free_tex(partyTex);
	partyDirty = true;
	free_tex(battleTex);
	bviewDirty = true;
	free_tex(partyStripTex);
	stripPxDirty = true;
	free_tex(stripTex);
	free_tex(menuTex);
	free_tex(hintTex);
	free_tex(marchTex);
	texW = texH = 0; /* (made again with the next frame) */
}

static bool march_shown(void);
static bool title_shown(void);
static bool carry_on(int s, float* top, float* left, float* sx, float* sy);

/* After a frame, the core idle: where the game is, its battle menu */
static void ff6_tick(void) {
	if (!f6 || !emu.fb) return;
	part = ff6_part(&emu);
	/* (FF6-4: the menu program running the ending's cinematics isn't a menu) */
	if (part == FF6_MENU && rom6 && ff6_ending(&emu, rom6)) part = FF6_OTHER;
	/* FF6-1: the title hasn't shown the logo yet */
	dark = rom6 && ff6_dark(&emu, rom6);
	/* FF6-2: the D-pad follows the target page only while the page is on show */
	play.padOff = nScreens != 2;
	/* FF6-2: the battle screen, drawn again when anything on it changes */
	if (part == FF6_BATTLE && rom6 && battlePx) {
		if (ff6_play_tick(&play, &emu, rom6, battlePx)) bviewDirty = true;
		/* (FF6-2: what the game's picture shows where the party's list goes) */
		ff6_play_look(&play, rom6, emu.fb, emu.w, emu.h);
		/* (FF6-2: a finger held on a list's page arrow keeps turning pages) */
		if (held && ff6_play_hold(&play, &emu, rom6, heldX, heldY, ++heldFrames)) bviewDirty = true;
		/* the party on the game screen: as it is */
		if (play.valid && stripPx && (!stripValid || memcmp(&play.view, &stripDrawn, sizeof(stripDrawn)))) {
			ff6_strip_draw(rom6, &play.view, stripPx);
			stripDrawn = play.view, stripValid = stripPxDirty = true;
		}
		if (!play.valid) stripValid = false;
	} else {
		ff6_play_idle(&play);
		stripValid = false;
		held = false;
	}
	walkShown = ff6_walk_tick(&walk, &emu, part);
	/* FF6-7: the march's centre, scroll, brightness and palette, each frame
	 * (the game's picture of a frame is drawn with those of FF6_MARCH_LAG
	 * frames before) */
	marchOn = ff6_march_tick(&march, &emu);
	/* FF6-1: the march's first frames, before what its picture shows is known: black, not two frames of the logo */
	static int marchStart;
	if (!rom6 || !ff6_march_starting(&emu, rom6)) marchStart = 0;
	else if (!marchOn && !marchFrames && marchStart < 8) ++marchStart, dark = true;
	if (marchOn) {
		if (++marchFrames == 1) fprintf(stderr, "ff6: the march's ground %s (FF6-7)\n", march_shown() ? "on the second screen" : "not shown (the game isn't on the screen above)");
	} else if (march.n == 0) {
		if (marchFrames) fprintf(stderr, "ff6: the march's ground off after %d frames\n", marchFrames);
		marchFrames = 0;
	}
	/* FF6-9: the narration's scenes, read each frame while its script runs */
	if (fieldWhat < 0) {
		const char* v = getenv("RETRODS_FF6_NARRATION");
		fieldWhat = !v || !strcmp(v, "staged") ? FF6_FIELD_BG | FF6_FIELD_OBJS | FF6_FIELD_STAGED | FF6_FIELD_GROUND : !strcmp(v, "people") ? FF6_FIELD_BG | FF6_FIELD_OBJS : !strcmp(v, "bg") ? FF6_FIELD_BG : 0;
		if (fieldWhat && !field) field = calloc(1, sizeof *field);
	}
	narrOn = fieldWhat && field && rom6 && ff6_narration(&emu, rom6);
	if (narrOn) {
		/* (the second screen's first row of the game's picture when it is below the game: the armors' staging goes by it) */
		int line0 = 0;
		if (nScreens == 2 && game_screen() == 0 && picW > 0 && picH > 0) {
			float top = 0, left, sx, sy = 0;
			if (carry_on(1, &top, &left, &sx, &sy)) line0 = (int) floorf(top);
		}
		fieldOn = ff6_field_tick(field, &emu, rom6, line0);
		/* (the log's: each time RetroDS stages someone where the game's object table doesn't have them) */
		static int held, gone;
		if (fieldOn && (fieldWhat & FF6_FIELD_STAGED) && (field->held != held || field->gone != gone)) {
			held = field->held, gone = field->gone;
			fprintf(stderr, "ff6: the narration's people as staged, frame %d of it: %d stopped where the map bars the way, %d armor(s) walking on\n", fieldFrames, held, gone);
		}
		/* (and each map whose rows past the game's own screen are RetroDS's arrangement of its tiles) */
		static int arranged = -1;
		int map = fieldOn && (fieldWhat & FF6_FIELD_GROUND) && field->groundOn ? field->shown.map : -1;
		if (map != arranged) {
			if (map >= 0) fprintf(stderr, "ff6: the narration's map %d carried on past its own rows: %d rows of its tiles from row %d\n", map, field->groundRows, field->groundRow0);
			arranged = map;
		}
		if (++fieldFrames == 1) {
			fprintf(stderr, "ff6: the narration's scenes %s (FF6-9)\n", nScreens != 2 ? "not shown (one screen)" : game_screen() == 0 ? "on the second screen, below the game" : "on the second screen, above the game");
			if (line0) fprintf(stderr, "ff6: the second screen's first row is the game's row %d (the gap %g mm)\n", line0, (double) ui_screen_gap_mm());
		}
	} else {
		if (fieldFrames) fprintf(stderr, "ff6: the narration's scenes off after %d frames\n", fieldFrames);
		fieldOn = false, fieldFrames = 0;
		if (field) field->n = 0;
	}
	/* FF6-8: the title's scroll, palette and brightness, each frame */
	titleOn = rom6 && ff6_title_tick(&title, &emu, rom6);
	if (title.n > 0) {
		/* (the lines of the game's picture the second screen shows: a bolt keeps to the clouds on them) */
		float top = 0, left, sx, sy = 0;
		int s2 = 1 - game_screen();
		bool shown = title_shown() && picW > 0 && picH > 0 && carry_on(s2, &top, &left, &sx, &sy);
		ff6_bolts_tick(&bolts, &title, &emu, shown ? (int) floorf(top) : 0, shown ? (int) ceilf(screens[s2].rect.h / sy) : 0);
	}
	if (titleOn) {
		if (++titleFrames == 1) fprintf(stderr, "ff6: the title's sky %s (FF6-8)\n", !title_shown() ? "not shown (one screen)" : game_screen() == 0 ? "on the second screen, below the game" : "on the second screen, above the game");
	} else if (title.n == 0) {
		if (titleFrames) fprintf(stderr, "ff6: the title's sky off after %d frames, %d bolts of its own for %d flashes\n", titleFrames, bolts.started, bolts.flashes);
		titleFrames = 0;
		memset(&bolts, 0, sizeof bolts);
	}
	bright = ff6_bright(&emu, part, emu.fb, emu.w, emu.h);
	/* (the logo fades in with the menu's first picture and out with its last;
	 * steady through the fades between the menu's own pages) */
	if (part != FF6_MENU) {
		menuUp = false, logoBright = 15, menuPeak = menuStall = 0;
	} else {
		/* (up: at full, or no brighter for six frames: the player's own
		 * window and font colours may have nothing white in them) */
		menuStall = bright > menuPeak ? 0 : menuStall + 1;
		if (bright > menuPeak) menuPeak = bright;
		if (bright == 15 || (menuPeak > 0 && menuStall >= 6)) menuUp = true;
		if (!menuUp) logoBright = bright;
		else if (ff6_menu_closing(&emu)) logoBright = bright >= menuPeak ? 15 : bright * 15 / menuPeak;
		else logoBright = 15;
	}
	/* FF6-5: the party, drawn again when anything it shows has changed */
	if ((part == FF6_FIELD || part == FF6_WORLD) && rom6 && partyPx) {
		ff6_party_read(&emu, &party);
		bool any = false;
		for (int i = 0; i < 4; ++i) any |= party.m[i].here;
		if (any && (!partyValid || memcmp(&party, &partyDrawn, sizeof(party)))) {
			ff6_party_draw(rom6, &party, partyPx);
			partyDrawn = party, partyValid = partyDirty = true;
		} else if (!any) {
			partyValid = false;
		}
	}
	stripDirty = menuDirty = true;
}

/* FF6-2: the battle screen RetroDS draws, but while one of the game's own
 * windows is open (Slot's reels: the game's windows moved over instead) */
static bool battle_drawn(void) {
	return ff6_play_drawn(&play);
}

/* FF6-2: the battle windows are the second screen's */
static bool battle_shown(void) {
	return f6 && nScreens == 2 && part == FF6_BATTLE;
}

/* FF6-4: the main menu is the second screen's (the game screen: the logo) */
static bool menu_shown(void) {
	return f6 && nScreens == 2 && part == FF6_MENU;
}

/* FF6-5: the party screen while walking */
static bool party_shown(void) {
	return f6 && nScreens == 2 && (part == FF6_FIELD || part == FF6_WORLD) && partyValid && walkShown;
}

/* FF6-7: the march's ground on the second screen: with the game on the
 * screen above it (the first), and the march read long enough to draw the
 * frame the game's picture shows */
static bool march_shown(void) {
	return f6 && nScreens == 2 && game_screen() == 0 && marchOn && marchPx;
}

/* FF6-8: the title's sky on the second screen, whichever side of the game
 * it is on: below the game the lines after its last, above it the lines
 * before its first */
static bool title_shown(void) {
	return f6 && nScreens == 2 && titleOn && marchPx;
}

/* FF6-9: the narration's scenes on the second screen, whichever side of the
 * game it is on; black between them */
static bool narration_shown(void) {
	return f6 && nScreens == 2 && narrOn && marchPx;
}

/* FF6-1: black, not the logo, till the game's own title has shown it */
static bool dark_shown(void) {
	return f6 && nScreens == 2 && dark;
}

static bool ff6_screen_shown(void) {
	return battle_shown() || menu_shown() || party_shown() || march_shown() || title_shown() || narration_shown() || dark_shown();
}

static bool ff6_cover_game(void) {
	return menu_shown();
}

/* #135: in a battle the party's list lies over the game's windows as they
 * open and close (FF6-2), the menu is the second screen's (FF6-4), and the
 * march, the title and the narration carry the game's picture past its
 * screen (FF6-7 to 9): each placed from the real frame, with the game's
 * picture, so the game's screen shows that frame there. Walking the field
 * and the world, run-ahead is on. */
static bool ff6_ahead_hold(void) {
	return battle_shown() || menu_shown() || march_shown() || title_shown() || narration_shown();
}

/* FF6-4: the logo on the game screen comes up with the game's menu below
 * and goes with it */
static void ff6_dim_logo(int s) {
	if (menu_shown() && logoBright < 15) ui_dim(s, (Uint8) (255 - logoBright * 17));
}

static void make_tex(SDL_Texture** t, int w, int h);

/* FF6-2: the strip covered on the game screen (img: where the game's
 * picture is) */
static void ff6_draw_game_cover(int s, SDL_Rect img) {
	if (!battle_shown() || picH <= 0) return;
	/* (only while the game's picture shows there what RetroDS shows itself:
	 * not as a battle starts, not over a boss speaking, not over anything
	 * unrecognized: the game screen stays the game's) */
	if (!ff6_play_cover(&play) || !cfg->ff6PartyList) return; /* (or the player has it off) */
	/* (from the first row the game's windows draw on, never the row of
	 * battlefield above it, to the picture's bottom: below the windows only
	 * their edges' shadow) */
	int y0 = img.y + (FF6_COVER_Y0 * img.h + picH - 1) / picH, y1 = img.y + img.h;
	ui_fill(s, (SDL_Rect) { img.x, y0, img.w, y1 - y0 }, (SDL_Color) { 0, 0, 0, 255 });
	/* the party, drawn where the windows were */
	if (!stripValid || !stripPx) return;
	make_tex(partyStripTex, FF6_STRIP_W, FF6_STRIP_H);
	if (stripPxDirty) {
		for (int i = 0; i < nViews; ++i) {
			if (partyStripTex[i]) ui_update_texture(partyStripTex[i], stripPx, FF6_STRIP_W * 4);
		}
		stripPxDirty = false;
	}
	int x0 = img.x + (picW - FF6_STRIP_W) / 2 * img.w / picW;
	SDL_Rect to = { x0, y0, FF6_STRIP_W * img.w / picW, FF6_STRIP_H * img.h / picH };
	ui_image_part(s, partyStripTex, (SDL_Rect) { 0, 0, FF6_STRIP_W, FF6_STRIP_H }, to);
	/* (FF6-2: paused, as dim as the game's own picture) */
	if (bright < 15) ui_fill(s, to, (SDL_Color) { 0, 0, 0, (Uint8) (255 - bright * 17) });
	if (SHADER_ON) ui_shader_over(s, to, FF6_STRIP_H);
}

static void make_tex(SDL_Texture** t, int w, int h) {
	for (int i = 0; i < nViews; ++i) {
		if (t[i]) continue;
		t[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (!t[i]) continue;
		SDL_SetTextureBlendMode(t[i], SDL_BLENDMODE_NONE);
		SDL_SetTextureScaleMode(t[i], SDL_ScaleModeNearest);
	}
}

/* the game's picture rows y0 .. y1 (its pixels) into t */
static void upload_rows(SDL_Texture** t, int y0, int y1) {
	int k = picH > 0 ? emu.h / picH : 1; /* (interlaced: two lines a pixel) */
	if (k < 1) k = 1;
	for (int i = 0; i < nViews; ++i) {
		if (t[i]) ui_update_texture(t[i], emu.fb + (size_t) y0 * k * emu.w, emu.w * 4);
	}
	(void) y1;
}

/* where a picture goes on the second screen: as the game's own picture is
 * shown (its Scale: 4:3, a TV's shape, or Pixel Perfect, whole pixels),
 * so the two screens match. A picture the game's size (the party screen,
 * the menu) or 4:3 (the battle screen's 320 x 240) */
static SDL_Rect place(int s, int w, int h) {
	return ui_image_rect(s, w, h, cfg->scale);
}

/* rows y0 .. y0 + h of the game's picture, where they'd be were the whole
 * picture placed (the moved battle strip), in the middle */
static SDL_Rect place_rows(int s, int h) {
	SDL_Rect r = place(s, picW, picH);
	int hh = h * r.h / picH;
	return (SDL_Rect) { r.x, r.y + (r.h - hh) / 2, r.w, hh };
}

/* The game's picture carried on over the second screen, the two screens in
 * millimetres, as A Link to the Past's title sword (ALTTP-14): a game
 * pixel as large here as on the game's screen (each display's pixels per
 * inch), the margin beside the game's picture and the gap between the
 * screens (screen_gap_mm) skipped, the screens taken as centred over each
 * other. Gives the game's line at this screen's top edge (below the game:
 * past its last line; above it: before its first, negative) and its column
 * at the left edge, and this screen's pixels to a game pixel. */
static bool carry_on(int s, float* top, float* left, float* sx, float* sy) {
	int g = game_screen();
	SDL_Rect img = ui_image_rect(g, picW, picH, cfg->scale), rs = screens[s].rect, rg = screens[g].rect;
	float ky = img.h / (float) picH, kx = img.w / (float) picW;
	float ps = ui_screen_ppi(s), pg = ui_screen_ppi(g), gap = ui_screen_gap_mm();
	float ratio = ps > 0 && pg > 0 ? ps / pg : 1, gapPx = ps > 0 ? gap / 25.4f * ps : 0;
	*sy = ky * ratio, *sx = kx * ratio;
	if (*sy <= 0 || *sx <= 0) return false;
	if (s > g) *top = picH + ((rg.h - img.y - img.h) * ratio + gapPx) / *sy;
	else *top = -(img.y * ratio + gapPx + rs.h) / *sy;
	*left = (rg.w / 2.0f - img.x - rs.w / 2.0f / ratio) / kx;
	return true;
}

/* the lines and columns this screen takes, whole, and the picture's place for them */
static bool carry_size(int s, float top, float left, float sx, float sy, int* line0, int* col0, int* w, int* h) {
	SDL_Rect rs = screens[s].rect;
	*line0 = (int) floorf(top), *col0 = (int) floorf(left);
	*h = (int) ceilf(top + rs.h / sy) - *line0, *w = (int) ceilf(left + rs.w / sx) - *col0;
	if (*w > FF6_MARCH_MAX_W) *col0 += (*w - FF6_MARCH_MAX_W) / 2, *w = FF6_MARCH_MAX_W; /* (never, on a handheld: the middle) */
	if (*h > FF6_MARCH_MAX_H) *h = FF6_MARCH_MAX_H;
	if (*w <= 0 || *h <= 0) return false;
	if (*w != marchW || *h != marchH) free_tex(marchTex), marchW = *w, marchH = *h;
	make_tex(marchTex, *w, *h);
	return true;
}

static void carry_show(int s, float top, float left, float sx, float sy, int line0, int col0, int w, int h) {
	SDL_Rect rs = screens[s].rect;
	for (int i = 0; i < nViews; ++i) {
		if (marchTex[i]) ui_update_texture(marchTex[i], marchPx, w * 4);
	}
	ui_fill(s, (SDL_Rect) { 0, 0, rs.w, rs.h }, (SDL_Color) { 0, 0, 0, 255 });
	/* (drawn as the game's picture is, the shader's pattern too: one picture on two screens) */
	ui_image_pixels_to(s, marchTex, w, h,
	                   (SDL_Rect) { (int) lroundf((col0 - left) * sx), (int) lroundf((line0 - top) * sy), (int) lroundf(w * sx), (int) lroundf(h * sy) },
	                   SHADER_ON);
}

/* FF6-7: the field carried on from the game screen's last line */
static void draw_march(int s) {
	float top, left, sx, sy;
	int line0, col0, w, h;
	if (!carry_on(s, &top, &left, &sx, &sy) || !carry_size(s, top, left, sx, sy, &line0, &col0, &w, &h)) return;
	ff6_march_draw(&emu, &march.shown, col0, line0, w, h, marchPx);
	carry_show(s, top, left, sx, sy, line0, col0, w, h);
	/* The logo over the ground, the same logo as on a black screen and no
	 * brighter (the owner, Dec 9, 2026). It first shows here (FF6-1), so it
	 * comes up with the march's own fade in; it stays as it is through the
	 * march's fade out */
	draw_logo_over(s, (Uint8) ff6_march_rise(&march));
}

/* FF6-8: the title's sky carried on from the game screen's edge: no logo (FF6-1) */
static void draw_title(int s) {
	float top, left, sx, sy;
	int line0, col0, w, h;
	if (!carry_on(s, &top, &left, &sx, &sy) || !carry_size(s, top, left, sx, sy, &line0, &col0, &w, &h)) return;
	ff6_title_draw(&emu, &title.shown, col0, line0, w, h, marchPx);
	ff6_bolts_draw(&emu, &bolts, &title.shown, col0, w, h, marchPx);
	carry_show(s, top, left, sx, sy, line0, col0, w, h);
}

/* FF6-9: a narration scene carried on from the game screen's edge */
static void draw_narration(int s) {
	float top, left, sx, sy;
	int line0, col0, w, h;
	if (!fieldOn || !carry_on(s, &top, &left, &sx, &sy) || !carry_size(s, top, left, sx, sy, &line0, &col0, &w, &h)) return;
	ff6_field_draw(&emu, rom6, field, col0, line0, w, h, fieldWhat, marchPx);
	/* (kept to this screen: the picture's first line starts a little above
	 * it, and on the PC, where both screens are one window, that would lie
	 * over the game screen's last rows, which the field leaves black) */
	SDL_Rect clip = screens[s].rect;
	ui_clip(s, &clip);
	carry_show(s, top, left, sx, sy, line0, col0, w, h);
	ui_clip(s, NULL);
}

static void draw_ff6(int s) {
	if (title_shown() && emu.fb && picW > 0 && picH > 0) {
		draw_title(s);
		return;
	}
	if (narration_shown() && !menu_shown() && emu.fb && picW > 0 && picH > 0) {
		draw_narration(s);
		return;
	}
	if (dark_shown() && !menu_shown()) return; /* (the screen is black already) */
	if (!emu.fb || picW <= 0 || picH <= 0) {
		draw_logo_at(s, 0);
		return;
	}
	if (march_shown()) {
		draw_march(s);
		return;
	}
	if (texW != emu.w || texH != emu.h) {
		free_tex(stripTex);
		free_tex(menuTex);
		texW = emu.w, texH = emu.h;
	}
	int kh = emu.h / picH;
	if (kh < 1) kh = 1;
	if (party_shown()) {
		make_tex(partyTex, FF6_PIC_W, FF6_PIC_H);
		if (partyDirty) {
			for (int i = 0; i < nViews; ++i) {
				if (partyTex[i]) ui_update_texture(partyTex[i], partyPx, FF6_PIC_W * 4);
			}
			partyDirty = false;
		}
		SDL_Rect pr = place(s, FF6_PIC_W, FF6_PIC_H);
		ui_image_part(s, partyTex, (SDL_Rect) { 0, 0, FF6_PIC_W, FF6_PIC_H }, pr);
		/* (FF6-5: as bright as the game, through its fades to the menu and back) */
		if (bright < 15) ui_fill(s, pr, (SDL_Color) { 0, 0, 0, (Uint8) (255 - bright * 17) });
		if (SHADER_ON) ui_shader_over(s, pr, FF6_PIC_H);
		return;
	}
	if (battle_shown() && !play.valid) {
		/* (the battle starting: nothing to show yet) */
		draw_logo_at(s, 0);
		return;
	}
	if (battle_shown() && battle_drawn()) {
		make_tex(battleTex, FF6_BATTLE_W, FF6_BATTLE_H);
		if (bviewDirty) {
			for (int i = 0; i < nViews; ++i) {
				if (battleTex[i]) ui_update_texture(battleTex[i], battlePx, FF6_BATTLE_W * 4);
			}
			bviewDirty = false;
		}
		SDL_Rect br = place(s, FF6_BATTLE_W, FF6_BATTLE_H);
		ui_image_part(s, battleTex, (SDL_Rect) { 0, 0, FF6_BATTLE_W, FF6_BATTLE_H }, br);
		if (bright < 15) ui_fill(s, br, (SDL_Color) { 0, 0, 0, (Uint8) (255 - bright * 17) }); /* (FF6-2: paused) */
		if (SHADER_ON) ui_shader_over(s, br, FF6_BATTLE_H);
		return;
	}
	if (battle_shown()) {
		int rows = FF6_STRIP_Y1 - FF6_STRIP_Y0;
		make_tex(stripTex, emu.w, rows * kh);
		if (stripDirty) upload_rows(stripTex, FF6_STRIP_Y0, FF6_STRIP_Y1), stripDirty = false;
		SDL_Rect r = place_rows(s, rows);
		ui_image_part(s, stripTex, (SDL_Rect) { 0, 0, emu.w, rows * kh }, r);
		/* (the one addition to the game's own picture, FF6-2: Slot's reels
		 * stopped and the game waiting for an A it doesn't ask for) */
		if (rom6 && ff6_play_slot_waits(&play)) {
			for (int i = 0; i < nViews; ++i) {
				if (hintTex[i]) continue;
				hintTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, FF6_HINT_W, FF6_HINT_H);
				if (!hintTex[i]) continue;
				SDL_SetTextureBlendMode(hintTex[i], SDL_BLENDMODE_BLEND);
				SDL_SetTextureScaleMode(hintTex[i], SDL_ScaleModeNearest);
				hintMade = false;
			}
			if (!hintMade) {
				ff6_slot_hint_draw(rom6, &play.view, hintPx);
				for (int i = 0; i < nViews; ++i) {
					if (hintTex[i]) ui_update_texture(hintTex[i], hintPx, FF6_HINT_W * 4);
				}
				hintMade = true;
			}
			ui_image_part(s, hintTex, (SDL_Rect) { 0, 0, FF6_HINT_W, FF6_HINT_H },
			              (SDL_Rect) { r.x + FF6_HINT_X * r.w / picW, r.y + (FF6_HINT_Y - FF6_STRIP_Y0) * r.h / rows, FF6_HINT_W * r.w / picW, FF6_HINT_H * r.h / rows });
		}
		if (SHADER_ON) ui_shader_over(s, r, rows);
	} else if (menu_shown()) {
		make_tex(menuTex, emu.w, emu.h);
		if (menuDirty) upload_rows(menuTex, 0, picH), menuDirty = false;
		ui_image_part(s, menuTex, (SDL_Rect) { 0, 0, emu.w, emu.h }, place(s, picW, picH));
		if (SHADER_ON) ui_shader_over(s, place(s, picW, picH), picH);
	} else {
		draw_logo_at(s, 0);
	}
}

/* FF6-3: a tap on the drawn battle screen (on the moved windows, the
 * stopgap while one of the game's own is open: Slot's reels, a tap is A) */
static int ff6_touch(const Pointer* p) {
	if (!f6 || nScreens != 2 || p->screen == game_screen()) return 0;
	/* (FF6-6: the second screen never opens RetroDS's menu. Outside battle
	 * a tap on it is the game's A while its dialogue waits for a button;
	 * else nothing: the party screen, the game's menu, the logo) */
	if (!battle_shown()) {
		if (p->kind == 1) ff6_out_tap(&out, &emu, part);
		return 1;
	}
	SDL_Rect d = place(p->screen, FF6_BATTLE_W, FF6_BATTLE_H);
	bool inside = p->x >= d.x && p->y >= d.y && p->x < d.x + d.w && p->y < d.y + d.h;
	int bx = inside ? (p->x - d.x) * FF6_BATTLE_W / d.w : 0, by = inside ? (p->y - d.y) * FF6_BATTLE_H / d.h : 0;
	/* (the finger while it stays down: a held page arrow, ff6_tick) */
	if (p->kind == 2 || !inside) held = false;
	else if (p->kind == 3 && held) heldX = bx, heldY = by;
	if (p->kind != 1) return 1;
	/* (beside the page nothing, but while the game waits for a button on
	 * its words: a tap anywhere on this screen is A, FF6-3) */
	if (battle_drawn() && !inside && !play.waitKey) return 1;
	held = inside, heldX = bx, heldY = by, heldFrames = 0;
	ff6_play_tap(&play, &emu, rom6, bx, by, NULL);
	return 1;
}

/* The game's keys for the next frame: the queued presses while they play
 * (the player's own buttons held back meanwhile) */
static uint32_t ff6_keys(uint32_t keys) {
	if (!f6) return keys;
	keys = ff6_play_keys(&play, &emu, keys);
	return ff6_out_keys(&out, &emu, part, keys);
}

/* ---- the module (modules.h) */

/* the second screen: the battle pages, the game's own menu, the pictures
 * carried past its screen (FF6-2 to 9), on black; else the logo (FF6-1) */
static bool ff6_draw(int s) {
	if (!ff6_screen_shown()) return false;
	ui_fill(s, (SDL_Rect) { 0, 0, screens[s].rect.w, screens[s].rect.h }, (SDL_Color) { 0, 0, 0, 255 });
	draw_ff6(s);
	return true;
}

/* FF6-4: the game's menu is the second screen's: on the game's, the logo, as bright as the menu (its fades) */
static bool ff6_draw_game(int s) {
	if (!ff6_cover_game()) return false;
	draw_logo_at(s, 0);
	ff6_dim_logo(s);
	return true;
}

/* FF6-2: the battle windows covered on the game's screen (a cover: not with covers off) */
static void ff6_over_game(int s, SDL_Rect img, bool covers) {
	if (covers) ff6_draw_game_cover(s, img);
}

/* FF6-1: the US splash's lettering (power-on to frame 500), its navy round
 * it trimmed */
static const LogoSteps ff6Logo = { .wait = 500, .minX = 24, .minY = 60, .maxX = 237, .maxY = 130, .rev = 1, .trimBlack = true, .trimRgb = 0x181821 };

/* Final Fantasy VI, as Final Fantasy III in the USA
 * (docs/games/final-fantasy-vi.md): its battle windows as touch pages and
 * its main menu moved to the second screen, the logo elsewhere */
static const char* const ff6Settings[] = { "ff6_party_list", NULL }; /* FF6-2: the player's way out */
const GameModule ff6Module = {
	.sys = SYS_SNES,
	.ids = { "A27F1C7A", "C0FA0464" }, /* USA 1.0, 1.1 (Rev 1: its battle code moved, not what RetroDS reads) */
	.name = "Final Fantasy VI",
	.title = "Final Fantasy III",
	.helpTitle = "Final Fantasy III (VI)",
	.help = N_("Battles drawn from the game on the second screen: the party's status, the commands and every list, tap to fight. Outside battle the game's own menus move to the second screen."),
	.secondScreen = true,
	.logoScreen = true,
	.gameFirst = true, /* FF6-6: the game above, its windows below */
	.noticesOnGame = true, /* FF6-6: its second screen is the page being touched */
	.settings = ff6Settings,
	.logo = &ff6Logo,
	.open = ff6_open,
	.close = ff6_free,
	.textures = ff6_textures,
	.keys = ff6_keys, /* FF6-3: the presses a tap makes */
	.tick = ff6_tick,
	.draw = ff6_draw,
	.draw_game = ff6_draw_game,
	.draw_over_game = ff6_over_game,
	.touch = ff6_touch, /* FF6-3 */
	.ahead_hold = ff6_ahead_hold,
};
