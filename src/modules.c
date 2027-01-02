/* The table of game modules (modules.h, issue #14), and the two systems'
 * defaults that need no file of their own. */
#include "modules.h"

#include <string.h>

/* ---- A Super Nintendo game with no module of its own (a game RetroDS
 * doesn't know, another region's or a changed copy of one it does: a game
 * is its ROM's CRC32): its logo on the other screen (the player's own or a
 * scraped one; none is made from its title screen), else its name, as a
 * PlayStation game's (#208: the other screen was black, and read as RetroDS
 * broken). Only beside the game: with one screen it's as it was, the game
 * alone. Its picture: 256 across, a hi-res or interlaced one's lines halved. */
static void snes_picture(int w, int h, int* picW, int* picH) {
	(void) w;
	*picW = SNES_W;
	*picH = h > 240 ? h / 2 : h;
}
static const GameModule snesModule = {
	.sys = SYS_SNES,
	.name = "Super Nintendo",
	.logoScreen = true,
	.logoBeside = true,
	.picture = snes_picture,
};

/* ---- A PlayStation game with no module of its own: its logo on the
 * second screen (the player's own or a scraped one), else its name (the
 * owner, Nov 25, 2026). Its picture: as the console's, a hi-res one halved. */
static void psx_picture(int w, int h, int* picW, int* picH) {
	*picW = w >= 480 ? w / 2 : w;
	*picH = h > 288 ? h / 2 : h;
}
static const GameModule psxModule = {
	.sys = SYS_PSX,
	.name = "PlayStation",
	.logoScreen = true,
	.picture = psx_picture,
};

/* ---- The table. Its order is Help's Supported Games list's. */
static const GameModule* const modules[] = {
	&smModule,
	&alttpModule,
	&alttpRetranslationModule,
	&sotnModule,
	&smwModule,
	&dkcModule,
	&dkc2Module,
	&dkc3Module,
	&mmxModule,
	&yiModule,
	&ff6Module,
	&snesModule,
	&psxModule,
	&dcModule,
};
#define N_MODULES ((int) (sizeof(modules) / sizeof(*modules)))

const GameModule* module_at(int i) {
	return i >= 0 && i < N_MODULES ? modules[i] : NULL;
}

const GameModule* module_default(SysId sys) {
	for (int i = 0; i < N_MODULES; ++i) {
		if (modules[i]->sys == sys && !modules[i]->ids[0]) return modules[i];
	}
	return NULL;
}

const GameModule* module_own(const System* sys, const char* code) {
	for (int i = 0; code && i < N_MODULES; ++i) {
		if (sys && modules[i]->sys != sys->id) continue;
		for (int j = 0; j < 4 && modules[i]->ids[j]; ++j) {
			if (!strcmp(modules[i]->ids[j], code)) return modules[i];
		}
	}
	return NULL;
}

const GameModule* module_for(const System* sys, const char* code) {
	const GameModule* m = module_own(sys, code);
	return m ? m : sys ? module_default(sys->id) : NULL;
}

const GameModule* module_for_path(const char* path, const char* code) {
	return module_for(path ? system_for_path(path) : NULL, code);
}

/* (a hook added to GameModule: inherited here, and counted in MODULE_HOOKS) */
_Static_assert(sizeof(GameModule) - offsetof(GameModule, open) == MODULE_HOOKS * sizeof(void (*)(void)), "a hook was added: inherit it in module_session, count it in MODULE_HOOKS");

/* each hook m leaves NULL, base's */
static void base_hooks(GameModule* m, const GameModule* base) {
	const size_t hook = sizeof(void (*)(void));
	char* to = (char*) m + offsetof(GameModule, open);
	const char* from = (const char*) base + offsetof(GameModule, open);
	for (int i = 0; i < MODULE_HOOKS; ++i, to += hook, from += hook) {
		void (*f)(void);
		memcpy(&f, to, hook);
		if (!f) memcpy(to, from, hook);
	}
}

void module_session(GameModule* out, const GameModule* m, bool ownHooks) {
	GameModule withBase;
	if (m->base) {
		withBase = *m;
		base_hooks(&withBase, m->base);
		m = &withBase;
	}
	const GameModule* d = module_default(m->sys);
	*out = *m;
	if (!ownHooks) {
		/* (its open() said no: none of its own hooks, and nothing drawn to fit) */
		memset((char*) out + offsetof(GameModule, open), 0, sizeof(GameModule) - offsetof(GameModule, open));
		out->fitsScreen = false;
		out->settings = NULL; /* (its pages' own rows) */
		out->close = m->close; /* (still its to close: what open() began) */
		if (d && !out->logoScreen) {
			/* (a changed copy its module can't draw, a patched A Link to the
			 * Past: with no logo made, its name, not a black screen, #208) */
			out->logoScreen = d->logoScreen, out->logoBeside = d->logoBeside;
		}
	}
	if (!d || d == m) return;
	if (!out->screenKey) out->screenKey = d->screenKey;
#define INHERIT(hook) \
	if (!out->hook) out->hook = d->hook
	/* (open and close are a module's own: never inherited) */
	INHERIT(textures);
	INHERIT(cheat_codes);
	INHERIT(before_frame);
	INHERIT(keys);
	INHERIT(frozen);
	INHERIT(tick);
	INHERIT(before_draw);
	INHERIT(draw);
	INHERIT(draw_game);
	INHERIT(draw_over_game);
	INHERIT(touch);
	INHERIT(pinch);
	INHERIT(ahead_hold);
	INHERIT(scene_below);
	INHERIT(state_save);
	INHERIT(state_load);
	INHERIT(setting_changed);
	INHERIT(restart);
	INHERIT(run_ahead_note);
	INHERIT(logo_picture);
	INHERIT(core_options);
	INHERIT(picture);
	INHERIT(scale);
#undef INHERIT
}
