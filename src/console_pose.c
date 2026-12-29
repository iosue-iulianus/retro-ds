/* The start animation's motion: see console_pose.h. */
#include "console_pose.h"

#include <math.h>
#include <string.h>

static float clamp01(float v) {
	return v < 0 ? 0 : v > 1 ? 1 : v;
}
/* smooth in and out (the band's own easing, wipe.c) */
static float ease(double t) {
	float v = clamp01((float) t);
	return v * v * (3 - 2 * v);
}
/* quick, then settling */
static float settle(double t) {
	float v = 1 - clamp01((float) t);
	return 1 - v * v * v;
}
static float mix(float a, float b, float k) {
	return a + (b - a) * k;
}
#define PI_F 3.14159265f
#define SPIN_LEN 0.95 /* a console closing spins away */

typedef struct {
	float from, to, high;         /* the camera: how far it starts and ends, the height it looks at */
	float press[3];               /* the power button's way in */
	float disc, open, clear;      /* a disc's radius, how far the lid opens, the room kept between them */
	float lid[3], home[3];        /* the lid's hinge, the disc on its spindle */
} Console;
static const Console consoles[CON_COUNT] = {
	[CON_DREAMCAST] = { 7.4f, 5.9f, 0.16f, { 0, -0.022f, 0 }, 0.615f, 1.216f, 0.116f, { 0, 0.0297f, -0.8967f }, { 0, -0.0402f, -0.0165f } },
	[CON_PLAYSTATION] = { 6.2f, 4.5f, 0.1f, { 0, -0.02f, 0 }, 0.45f, 1.2f, 0.03f, { 0, 0.135f, -0.585f }, { 0, 0.163f, 0 } },
	/* (its power switch slides back) */
	[CON_SNES_US] = { 7, 5.3f, 0.2f, { 0, 0.008f, -0.05f } },
	/* (its disc goes down through a slot, and nothing is pressed: xbox_pose) */
	[CON_XBOX] = { .from = 6.7f, .to = 5.25f, .high = 0.2f, .disc = 0.3255f },
};

/* the button that opens a console: how far down it goes, or is tipped (a
 * lever, the Super Nintendo's); down quickly, held, and up again */
static const float openDown[CON_COUNT] = { 0.045f, 0.045f, 0 }, openTilt[CON_COUNT] = { 0, 0, 0.09f };
static float pressed(double t) {
	return ease(t / 0.08) * (1 - ease((t - 0.2) / 0.16));
}

/* the console stands there a moment, its open button is pressed and the lid
 * comes up; a disc comes down in front of the lid, onto its spindle, and spins
 * up; the lid shuts, a moment more, the power button is pressed, the light
 * comes on (the owner, Dec 27, 2026: the button seen before the lid moves, and
 * a hold before the power) */
#define DISC_PRESS 0.78
#define DISC_LID 0.9   /* the lid begins to open */
#define DISC_SHUT 2.24 /* it's shut */
#define DISC_POWER 2.48
static void with_disc(const Console* c, double t, Con3DPose* p) {
	p->open = openDown[p->kind] * pressed(t - DISC_PRESS);
	p->lid = c->open * ease((t - DISC_LID) / 0.32) * (1 - ease((t - DISC_SHUT + 0.26) / 0.26));
	double in = t - DISC_LID - 0.28; /* (the disc's own time) */
	float d = ease(in / 0.62), up = c->disc * 2.7f * (1 - d), front = c->disc * 0.9f * (1 - d) * (1 - d);
	p->discTilt = 1.15f * (1 - ease((in - 0.02) / 0.56));
	/* never through the lid: how far its nearest edge is from the lid's plane */
	float sn = sinf(p->lid), cs = cosf(p->lid);
	if (d < 0.999f && sn > 0.3f) {
		float near = (c->home[2] + front - c->lid[2]) * sn - (c->home[1] + up - c->lid[1]) * cs - c->disc * fabsf(sinf(p->discTilt + p->lid));
		float need = c->clear + 0.05f * c->disc;
		if (near < need) front += (need - near) / sn * (1 - ease((d - 0.9) / 0.1));
	}
	p->disc = in > -0.02;
	p->discMove[1] = up, p->discMove[2] = front;
	p->discTurn = mix(-0.5f, 0, d);
	p->discScale = mix(0.75f, 1, clamp01((float) ((in + 0.02) / 0.12)));
	float spun = (float) (in > 0.58 ? in - 0.58 : 0);
	/* (faster and faster, to 7 turns a second: past that it only flickers) */
	float full = 0.62f, angle = spun < full ? spun * spun * 36 : full * full * 36 + (spun - full) * full * 72;
	p->discSpin = -(0.35f * (1 - d) + angle);
	double on = t - DISC_POWER;
	float press = ease(on / 0.09) * (1 - 0.45f * ease((on - 0.12) / 0.1));
	for (int i = 0; i < 3; ++i) p->power[i] = c->press[i] * press;
	p->light = ease((on - 0.07) / 0.07);
	float all = 0.35f * ease((in - 0.62) / 0.3) + 0.65f * p->light;
	p->glow = 2.1f * all, p->glowAt[1] = 0.95f, p->glowAt[2] = 0.1f;
	p->floor = (0.14f + 0.75f * all) * ease((t - CONSOLE_IN) / 0.4);
	p->halo = p->light * (0.5f + 0.5f * expf((float) -(on > 0.14 ? on - 0.14 : 0) * 9));
}

/* a cartridge comes down to the slot, waits a moment and is pushed home, the
 * console giving a little; the switch slides, the light comes on */
static void with_cartridge(const Console* c, double t, Con3DPose* p) {
	float push = ease((t - 1.27) / 0.12);
	p->cart = t > 0.7;
	p->sink = 0.035f * sinf(PI_F * clamp01((float) ((t - 1.33) / 0.2)));
	p->cartUp = mix(1.25f, 0.17f, ease((t - 0.75) / 0.42)) - 0.17f * push;
	float press = ease((t - 1.48) / 0.1);
	for (int i = 0; i < 3; ++i) p->power[i] = c->press[i] * press;
	p->light = ease((t - 1.56) / 0.07);
	float all = 0.2f * push + 0.8f * p->light;
	p->glow = 1.5f * all, p->glowAt[1] = -0.05f, p->glowAt[2] = 1.5f;
	p->floor = (0.14f + 0.75f * all) * ease((t - CONSOLE_IN) / 0.4);
	p->halo = p->light * (0.5f + 0.5f * expf((float) -(t > 1.63 ? t - 1.63 : 0) * 9));
}

/* ---- the Xbox (#277): the prototype, a chrome X. The disc comes down to the slot in
 * its top right arm, waits a moment and is drawn in; then the core lights. The places and
 * times are the owner's approved mockup's (Dec 28, 2026; the workspace's ui-mockups/xbox-model).
 * u: the start's moment; in: how far the camera has come in; since: seconds it has drifted */
#define XBOX_SLOT 0.699f /* the slot's height */
#define XBOX_WIPE 2.8
static Con3DPose xbox_at(double u, float in, float since) {
	Con3DPose p;
	memset(&p, 0, sizeof p);
	const Console* c = &consoles[CON_XBOX];
	p.kind = CON_XBOX;
	float high = mix(10, 17, in) * PI_F / 180, far = mix(c->from, c->to, in), round = (mix(-44, -17, in) + 4 * since) * PI_F / 180;
	p.eye[0] = far * cosf(high) * sinf(round), p.eye[1] = far * sinf(high) + 0.18f, p.eye[2] = far * cosf(high) * cosf(round);
	p.look[1] = c->high;
	p.exposure = 0.95f;
	float gone = 1 - ease((u - 0.78) / 0.5), pull = 0.16f * ease((u - 1.42) / 0.14) + 0.84f * ease((u - 1.52) / 0.5);
	p.disc = u > 0.76 && pull < 0.999f;
	p.slot = XBOX_SLOT;
	p.discMove[1] = c->disc * (1.02f + 2.6f * gone - 2.1f * pull);
	/* (standing, its face to the player) */
	p.discTilt = PI_F / 2 - 0.35f * gone, p.discTurn = -0.5f * gone, p.discSpin = -0.25f * gone + 0.06f * (1 - pull), p.discScale = 1;
	float on = ease((u - 2.12) / 0.16), lit = on * (1 + 0.35f * expf((float) -(u > 2.25 ? u - 2.25 : 0) * 7));
	p.light = lit, p.glow = 3 * lit, p.glowAt[1] = -0.05f, p.glowAt[2] = 1.05f;
	p.halo = 0.22f * clamp01(lit), p.floor = 0.08f + 0.95f * lit, p.behind = 0.55f * lit;
	return p;
}
static Con3DPose xbox_pose(double t) {
	Con3DPose p = xbox_at(t, settle((t - CONSOLE_IN) / 0.6), (float) (t - 0.9));
	p.exposure *= ease((t - CONSOLE_IN) / 0.35), p.floor *= ease((t - CONSOLE_IN) / 0.4);
	return p;
}
/* the band back; the core goes dark, the disc comes up and leaves by the top, and it spins away */
#define XBOX_BACK 0.55
#define XBOX_SPIN 1.75
static Con3DPose xbox_pose_close(double t) {
	double u = t < XBOX_BACK ? 2.7 : 2.35 - (t - XBOX_BACK) * 1.25;
	Con3DPose p = xbox_at(u, 1, (float) (t + 1));
	p.discMove[1] += consoles[CON_XBOX].disc * 3 * ease((1.2 - u) / 0.4);
	float k = clamp01((float) ((t - XBOX_SPIN) / SPIN_LEN)), left = 1 - ease((k - 0.5) / 0.5);
	p.turn = -2 * PI_F * 1.25f * k * k;
	if (k > 0) p.halo = 0;
	p.exposure *= left, p.floor *= left, p.behind *= left;
	return p;
}

/* ---- the disc or cartridge alone: it comes up large in the middle, facing the
 * player; a disc lies back and spins up over its light, a cartridge is lifted
 * and pushed down as into a slot. The mockup's places are pixels of a picture
 * 675 high, from its middle; its eye is far enough for them to be the same here. */
#define ALONE_FAR 3.325f
#define PX (ALONE_FAR * 0.26795f / 337.5f)
#define RAD (PI_F / 180)
#define CART_GROW 1.345f  /* (560 px wide) */
#define DISC_FACING 82.f  /* degrees up from flat */
#define DISC_LAID 22.f
static float disc_grow(int kind) {
	return 235 * PX / consoles[kind].disc;
}
static Con3DPose alone_at(int kind) {
	Con3DPose p;
	memset(&p, 0, sizeof p);
	p.kind = kind, p.alone = true;
	p.eye[2] = ALONE_FAR, p.exposure = 0.95f, p.cover = 1;
	return p;
}
/* where it stands and how it's lit: a disc laid back (0 to 1) and lit; a cartridge down (0 to 1) and lit */
static void alone_place(Con3DPose* p, float down, float lit) {
	if (consoles[p->kind].disc > 0) {
		p->grow = disc_grow(p->kind) * (1 + 26 / 235.f * down);
		p->lean = mix(DISC_FACING, DISC_LAID, down) * RAD;
		p->at[1] = mix(20, -54, down) * PX;
		p->back[0] = -90 * PX, p->back[1] = 1150 * PX, p->back[2] = 620 * PX;
		p->glowAt[1] = 0.9f, p->glowAt[2] = 0.5f, p->glow = 0.5f * lit;
	} else {
		p->grow = CART_GROW;
		p->at[1] = mix(40, -255, down) * PX;
		/* (as wide as the picture: it reaches the bottom corners, as the owner asked) */
		p->back[0] = -345 * PX, p->back[1] = 1350 * PX, p->back[2] = 820 * PX;
		p->glowAt[1] = -0.2f, p->glowAt[2] = 1.5f, p->glow = 0.7f * lit;
	}
	p->floor = lit;
}
#define ALONE_SPIN 1.0 /* a disc begins to spin */
#define ALONE_HIT 1.02 /* a cartridge is home */
static Con3DPose alone_pose(int kind, double t) {
	Con3DPose p = alone_at(kind);
	bool disc = consoles[kind].disc > 0;
	float in = settle(t / 0.55), dim = 0.16f * ease((t - 0.2) / 0.4);
	if (disc) {
		double s = t > ALONE_SPIN ? t - ALONE_SPIN : 0;
		alone_place(&p, ease((t - 0.62) / 0.55), dim + 0.84f * clamp01((float) (s / 0.7)));
		p.grow *= mix(0.35f, 1, in);
		/* (faster and faster, to 5 turns a second) */
		float full = 1.2f, v = (float) s;
		p.discSpin = 25 * RAD * (1 - in) - 1500 * RAD * (v < full ? v * v / 2 : full * full / 2 + full * (v - full));
	} else {
		float hit = clamp01((float) ((t - 1) / 0.09)), fall = clamp01((float) ((t - 0.82) / 0.2)), lift = ease((t - 0.6) / 0.2);
		float over = hit * 0.3f * expf((float) -(t > 1.06 ? t - 1.06 : 0) * 9);
		alone_place(&p, 0, dim + 0.84f * hit + over);
		p.at[1] += (34 * lift * (1 - fall * fall) - 295 * fall * fall + (t > ALONE_HIT ? 9 * sinf(PI_F * clamp01((float) ((t - ALONE_HIT) / 0.16))) : 0)) * PX;
		p.lean = -10 * RAD * (1 - lift);
		p.grow *= mix(0.4f, 1, in);
	}
	p.turn = (disc ? -38 : 38) * RAD * (1 - in);
	p.cover = settle(t / 0.25);
	return p;
}

double console_wipe_at(int kind, bool alone) {
	if (alone) return consoles[kind].disc > 0 ? 1.85 : 1.3;
	if (kind == CON_XBOX) return XBOX_WIPE;
	return kind == CON_SNES_US ? 2.22 : DISC_POWER + 0.7; /* (a third of a second more of it lit and turning: the owner, Dec 27, 2026, "a bit short") */
}

Con3DPose console_pose(int kind, bool alone, double t) {
	if (alone) return alone_pose(kind, t);
	if (kind == CON_XBOX) return xbox_pose(t);
	Con3DPose p;
	memset(&p, 0, sizeof p);
	p.kind = kind;
	const Console* c = &consoles[kind];
	/* the camera comes in and round, then drifts on, 4 degrees a second */
	float in = settle((t - CONSOLE_IN) / 0.6), high = c->disc > 0 ? mix(26, 44, in) : mix(18, 27, in), far = mix(c->from, c->to, in);
	float round = (mix(-42, -14, in) + 4 * (float) (t - 0.9)) * PI_F / 180, up = high * PI_F / 180;
	p.eye[0] = far * cosf(up) * sinf(round), p.eye[1] = far * sinf(up) + c->high, p.eye[2] = far * cosf(up) * cosf(round);
	p.look[1] = c->high;
	p.exposure = 0.95f * ease((t - CONSOLE_IN) / 0.35);
	if (c->disc > 0) with_disc(c, t, &p);
	else with_cartridge(c, t, &p);
	return p;
}

/* Closing: what the start did goes back from CLOSE_AT, from which of its
 * moments, how fast; at one of them, the power off, it waits a beat and the
 * button that opens the console goes down (how far), the lid or the cartridge
 * coming up with it; and the moment the console starts to spin away */
#define CLOSE_AT 0.5
#define BEAT 0.08     /* power off, then the button */
typedef struct {
	double from, rate, open, spin;
	double lead; /* the button on its way, then what it opens */
	double out;  /* the moment from which it leaves by the top */
} Back;
static const Back backs[2] = {
	{ 1.75, 1.25, 1.41, 0.9, 0.06, 1.08 },                                                     /* a cartridge */
	{ DISC_POWER + 0.26, 1.4, DISC_SHUT, DISC_LID + 0.36, 0.12, DISC_LID + 0.62 }, /* a disc: longer from the power to the button, as at the start */
};
static const Back* back_of(int kind) {
	return &backs[consoles[kind].disc > 0];
}
static double open_at(int kind) {
	const Back* b = back_of(kind);
	return CLOSE_AT + (b->from - b->open) / b->rate + BEAT;
}
static double spin_at(int kind) {
	const Back* b = back_of(kind);
	return open_at(kind) + b->lead + (b->open - b->spin) / b->rate;
}

/* Alone, the start the other way (the owner, Dec 28, 2026: "after it stops spinning
 * show the face again and then slide it off screen in an arc like the disc is being
 * yanked away"): the light goes and a disc slows to a stop where it lies, its label
 * upright; it stands up to face the player, a cartridge comes up out of its slot; a
 * moment, and it's pulled away, faster and faster, on an arc off the right */
static const double aloneStops[2] = { 0.3, 0.7 }; /* a cartridge's light gone; a disc still */
#define ALONE_FACE 0.42 /* up to the middle */
#define ALONE_HOLD 0.16 /* its face seen */
#define ALONE_YANK 0.5
static double alone_faces_at(int kind) {
	return CLOSE_AT + aloneStops[consoles[kind].disc > 0];
}
static double alone_yank_at(int kind) {
	return alone_faces_at(kind) + ALONE_FACE + ALONE_HOLD;
}
static Con3DPose alone_pose_close(int kind, double t) {
	Con3DPose p = alone_at(kind);
	double stops = CLOSE_AT + aloneStops[1];
	alone_place(&p, 1 - ease((t - alone_faces_at(kind)) / ALONE_FACE), 1 - ease((t - CLOSE_AT) / 0.32));
	if (consoles[kind].disc > 0) {
		float left = (float) (t < stops ? stops - t : 0), slow = (float) aloneStops[1], fast = 5 * 2 * PI_F;
		p.discSpin = left < slow ? fast * left * left / (2 * slow) : fast * (left - slow / 2);
	}
	/* the arc: round a point above it, to the right and up, turning as it's pulled and coming nearer */
	float k = clamp01((float) ((t - alone_yank_at(kind)) / ALONE_YANK)), far = 78 * RAD * k * k, reach = 2.5f;
	p.at[0] = reach * sinf(far), p.at[1] += reach * (1 - cosf(far)), p.at[2] = 0.35f * k * k;
	p.turn = 38 * RAD * k;
	if (consoles[kind].disc > 0) p.discSpin += far * 0.8f;
	return p;
}

double console_close_len(int kind, bool alone) {
	if (alone) return alone_yank_at(kind) + ALONE_YANK;
	return (kind == CON_XBOX ? XBOX_SPIN : spin_at(kind)) + SPIN_LEN;
}

Con3DPose console_pose_close(int kind, bool alone, double t) {
	if (alone) return alone_pose_close(kind, t);
	if (kind == CON_XBOX) return xbox_pose_close(t);
	const Console* c = &consoles[kind];
	const Back* b = back_of(kind);
	/* the start's moment, going back */
	double opens = open_at(kind), was = t < CLOSE_AT ? b->from : t < opens + b->lead ? b->from - (t - CLOSE_AT) * b->rate : b->open - (t - opens - b->lead) * b->rate;
	if (t < opens + b->lead && was < b->open) was = b->open;
	Con3DPose p = console_pose(kind, false, was);
	float press = pressed(t - opens);
	p.open = openDown[kind] * press, p.openTilt = openTilt[kind] * press;
	p.sink = kind == CON_SNES_US ? 0.012f * press : 0;
	/* the disc slows the way it turned; it and the cartridge leave by the top */
	p.discSpin = -p.discSpin;
	float out = clamp01((float) ((b->out - was) / 0.36));
	p.discMove[1] += c->disc * 4.5f * out * out, p.cartUp += 2.4f * out * out;
	p.discScale = 1;
	p.halo = 0.5f * p.light;
	/* the camera stays, drifting; then the console spins round, faster and faster, and is gone */
	float k = clamp01((float) ((t - spin_at(kind)) / SPIN_LEN)), high = (c->disc > 0 ? 44 : 27) * PI_F / 180, round = (float) (-9 + 4 * t) * PI_F / 180;
	float far = mix(c->to, c->from, k * k);
	p.eye[0] = far * cosf(high) * sinf(round), p.eye[1] = far * sinf(high) + c->high, p.eye[2] = far * cosf(high) * cosf(round);
	p.turn = -2 * PI_F * 1.25f * k * k; /* (clockwise from above, as it drifts: the owner) */
	float left = 1 - ease((k - 0.5) / 0.5);
	p.exposure = 0.95f * left;
	p.floor = (0.14f + 0.36f * p.glow) * left;
	return p;
}

/* ---- the console menu (#269): the approved mockup's camera (the workspace's
 * ui-mockups/console-menu-269), the Xbox's from its own start */
#define HALF_VIEW 0.26795f /* con3d.c's: 15 degrees */
static const struct {
	float far, high, look; /* how far the camera is, degrees up, the height it looks at */
} menus[CON_COUNT] = {
	[CON_DREAMCAST] = { 5.9f, 38, 0.1f },
	[CON_PLAYSTATION] = { 4.5f, 38, 0.08f },
	[CON_SNES_US] = { 5.3f, 27, 0.08f },
	[CON_XBOX] = { 6.2f, 17, 0.05f },
};
Con3DPose console_pose_menu(int kind, float turn, float tilt, float zoom, float aspect, float much) {
	Con3DPose p = kind == CON_XBOX ? xbox_at(XBOX_WIPE, 1, 0) : console_pose(kind, false, console_wipe_at(kind, false) - 0.02);
	p.cart = p.disc = false, p.sink = 0;
	float far = menus[kind].far / (1.02f * zoom), high = menus[kind].high * PI_F / 180 + tilt, round = -20 * PI_F / 180;
	high = high < 0.1f ? 0.1f : high > 1.35f ? 1.35f : high;
	/* (a hundredth of the picture up, nine to the right: the camera moved the other way) */
	float down = 0.01f * far * 2 * HALF_VIEW, left = 0.09f * far * 2 * HALF_VIEW * aspect;
	float at[3] = { -left * cosf(round), menus[kind].look - down * cosf(high), left * sinf(round) + down * sinf(high) };
	for (int i = 0; i < 3; ++i) p.look[i] = at[i];
	p.eye[0] = at[0] + far * cosf(high) * sinf(round), p.eye[1] = at[1] + far * sinf(high), p.eye[2] = at[2] + far * cosf(high) * cosf(round);
	p.turn = turn;
	p.exposure = 0.95f * much, p.floor *= 0.8f * much, p.behind *= much;
	return p;
}
float console_menu_reach(int kind, float zoom) {
	return 0.85f * 1.02f * zoom / (menus[kind].far * 2 * HALF_VIEW);
}

/* ---- the VMU (#207): 2 high, its middle at 0; the camera level with it, or it leans */
Con3DPose console_pose_vmu(float turn, float tilt, float x, float y, float high, float aspect, float much) {
	Con3DPose p = { .kind = CON_VMU, .turn = turn, .exposure = 0.95f * much, .discScale = 1 };
	float far = 2 / (high * 2 * HALF_VIEW), up = tilt < -1.2f ? -1.2f : tilt > 1.2f ? 1.2f : tilt;
	float right = x * far * 2 * HALF_VIEW * aspect, top = y * far * 2 * HALF_VIEW;
	float at[3] = { -right, -top * cosf(up), top * sinf(up) };
	for (int i = 0; i < 3; ++i) p.look[i] = at[i];
	p.eye[0] = at[0], p.eye[1] = at[1] + far * sinf(up), p.eye[2] = at[2] + far * cosf(up);
	return p;
}
