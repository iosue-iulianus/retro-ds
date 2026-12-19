/* Video clips (issue #28): see clip.h. */
#include "clip.h"

#ifndef __ANDROID__

bool clip_available(void) { return false; }
bool clip_screen_place(int screen, float out[4]) { (void) screen, (void) out; return false; }
void clip_start(int seconds, int audioRate, int rate) { (void) seconds, (void) audioRate, (void) rate; }
void clip_stop(void) {}
bool clip_running(void) { return false; }
void clip_advance(int64_t us) { (void) us; }
void clip_audio(const int16_t* stereo, int frames) { (void) stereo, (void) frames; }
int clip_frame_mode(void) { return 0; }
void clip_grab(int screen, int x, int y, int w, int h) { (void) screen, (void) x, (void) y, (void) w, (void) h; }
bool clip_screen_stale(int screen) { (void) screen; return false; }
void clip_compose(int screens) { (void) screens; }
void clip_log(int frames, int forced) { (void) frames, (void) forced; }
bool clip_save(const char* path) { (void) path; return false; }
int clip_poll(char* path, int size) { (void) path, (void) size; return 0; }
double clip_saved_seconds(void) { return 0; }

#else

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <android/native_window.h>
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "android.h"

/* the clip's frames a second (30 or 60, clip_start) and the time between them */
static int fps = 30, frameUs = 1000000 / 30;
#define VIDEO_BITRATE(fps) ((fps) > 30 ? 12000000 : 8000000)
#define AUDIO_BITRATE 128000
#define KEY_FRAME 1          /* MediaCodec's BUFFER_FLAG_KEY_FRAME (the NDK names it only from API 34) */
#define COLOR_SURFACE 0x7F000789 /* MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface */
#define MAX_SCREENS 2
#define A_POS 6 /* the attribute slots the composing program uses: SDL's renderer never touches these */
#define A_UV 7

/* ---- what's kept: encoded packets, oldest first */
typedef struct {
	int64_t pts;
	uint32_t flags, size;
	uint8_t* data;
} Pkt;
typedef struct {
	Pkt* p;
	int n, cap;
} Track;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; /* the tracks and the formats */
static Track tracks[2]; /* 0 video, 1 audio */
static AMediaFormat* formats[2];

static bool on, failed;
static int keepSec, audioRate;
static int64_t gameUs, nextUs;

/* the screens' pictures, copied as they're drawn */
static GLuint tex[MAX_SCREENS];
static int texW[MAX_SCREENS], texH[MAX_SCREENS];
static bool stale[MAX_SCREENS];
static GLuint prog;

/* the encoders */
static AMediaCodec* venc;
static AMediaCodec* aenc;
static ANativeWindow* vwin;
static EGLDisplay vdpy = EGL_NO_DISPLAY;
static EGLSurface vsurf = EGL_NO_SURFACE;
static EGLContext vctx = EGL_NO_CONTEXT; /* the encoder's own, sharing SDL's textures */
static volatile int vOut, vErr;
/* the encoder is made on a thread of its own (about 100 ms on the Duo: a
 * hitch on the game's thread): 0 nothing, 1 being made, 2 made, 3 failed */
static pthread_t maker;
static volatile int makeState;
static AMediaCodec* madeEnc;
static ANativeWindow* madeWin;
static int makeW, makeH, makeFullW, makeFullH, makeN, makeLW[MAX_SCREENS], makeLH[MAX_SCREENS];         /* the video encoder's frames out, and its last error (the log) */
static int encW, encH, fullW, fullH, layoutN, layoutW[MAX_SCREENS], layoutH[MAX_SCREENS];
static PFNEGLPRESENTATIONTIMEANDROIDPROC presentTime;
static pthread_t drainer;
static volatile bool draining;

/* the sound waiting for the audio encoder */
static int16_t* pend;
static int pendN, pendCap;
static int64_t audioBase, audioFrames; /* the time of the first sample since the last resync, and the frames since */

/* the cost, for the log (clip_log): the CPU's time in the calls (the GPU's work isn't in these) */
static int64_t grabNs, composeNs, composeMax;
static int grabs, composed;

static int64_t now_ns(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t) t.tv_sec * 1000000000 + t.tv_nsec;
}

/* saving */
static pthread_t saver;
static bool saverOn;
static volatile int saveResult; /* 0 nothing new, 1 written, -1 failed */
static char savePath[1100];
static double savedSeconds;

double clip_saved_seconds(void) {
	return savedSeconds;
}

bool clip_available(void) {
	return true;
}

bool clip_screen_place(int screen, float out[4]) {
	/* (as clip_compose stacks them: each centred across, the band between two) */
	if (screen < 0 || screen >= layoutN || fullW <= 0 || fullH <= 0) return false;
	int top = 0;
	for (int i = 0; i < screen; ++i) top += layoutH[i] + CLIP_BAND;
	out[0] = (float) ((fullW - layoutW[screen]) / 2) / fullW, out[1] = (float) top / fullH;
	out[2] = (float) layoutW[screen] / fullW, out[3] = (float) layoutH[screen] / fullH;
	return true;
}

bool clip_running(void) {
	return on && !failed;
}

/* ---------------------------------------------------------------- tracks */

static void track_free(Track* t) {
	for (int i = 0; i < t->n; ++i) free(t->p[i].data);
	free(t->p);
	memset(t, 0, sizeof *t);
}

static void track_drop(Track* t, int k) {
	if (k <= 0) return;
	for (int i = 0; i < k; ++i) free(t->p[i].data);
	memmove(t->p, t->p + k, (size_t) (t->n - k) * sizeof *t->p);
	t->n -= k;
}

/* only the last keepSec seconds, from the key frame at or before their start */
static void prune(void) {
	Track* v = &tracks[0];
	if (!v->n) return;
	int64_t from = v->p[v->n - 1].pts - (int64_t) keepSec * 1000000;
	int k = -1;
	for (int i = 0; i < v->n && v->p[i].pts <= from; ++i) {
		if (v->p[i].flags & KEY_FRAME) k = i;
	}
	if (k > 0) track_drop(v, k);
	Track* a = &tracks[1];
	int64_t start = v->p[0].pts - 100000;
	int d = 0;
	while (d < a->n && a->p[d].pts < start) ++d;
	track_drop(a, d);
}

static void push(int track, const uint8_t* data, const AMediaCodecBufferInfo* info) {
	uint8_t* copy = malloc((size_t) info->size);
	if (!copy) return;
	memcpy(copy, data + info->offset, (size_t) info->size);
	pthread_mutex_lock(&lock);
	Track* t = &tracks[track];
	if (t->n == t->cap) {
		int cap = t->cap ? t->cap * 2 : 256;
		Pkt* p = realloc(t->p, (size_t) cap * sizeof *p);
		if (!p) {
			pthread_mutex_unlock(&lock);
			free(copy);
			return;
		}
		t->p = p, t->cap = cap;
	}
	t->p[t->n++] = (Pkt) { info->presentationTimeUs, info->flags, (uint32_t) info->size, copy };
	prune();
	bool first = track == 0 && t->n == 1 && !(info->flags & 0x8000);
	pthread_mutex_unlock(&lock);
	if (first) fprintf(stderr, "clips: the encoder's first frame (%d bytes)\n", info->size);
}

/* ---------------------------------------------------------------- the encoders' output */

static void drain_one(AMediaCodec* c, int track, int64_t timeoutUs) {
	AMediaCodecBufferInfo info;
	ssize_t i = AMediaCodec_dequeueOutputBuffer(c, &info, timeoutUs);
	if (i == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
		AMediaFormat* f = AMediaCodec_getOutputFormat(c);
		pthread_mutex_lock(&lock);
		if (!formats[track]) formats[track] = f, f = NULL; /* (kept until clip_stop: a save may be using it) */
		pthread_mutex_unlock(&lock);
		if (f) AMediaFormat_delete(f);
		return;
	}
	if (i < 0) {
		if (i != AMEDIACODEC_INFO_TRY_AGAIN_LATER && i != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED && track == 0) vErr = (int) i;
		return;
	}
	if (track == 0) ++vOut;
	size_t cap = 0;
	uint8_t* buf = AMediaCodec_getOutputBuffer(c, (size_t) i, &cap);
	if (buf && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) push(track, buf, &info);
	AMediaCodec_releaseOutputBuffer(c, (size_t) i, false);
}

/* The thread that takes what the encoders have made. venc and aenc only
 * change while it's stopped (drain_stop, drain_start): it reads them once.
 * (Dec 3, 2026: started before the video encoder existed and reading the
 * global unguarded, it never saw it; the encoder filled up and the game
 * froze handing it the next frame.) */
static void* drain(void* arg) {
	(void) arg;
	AMediaCodec* v = venc;
	AMediaCodec* a = aenc;
	while (draining) {
		if (v) drain_one(v, 0, 5000);
		if (a) drain_one(a, 1, v ? 0 : 5000);
		if (!v && !a) usleep(5000);
	}
	return NULL;
}

static void drain_start(void) {
	if (draining) return;
	draining = true;
	if (pthread_create(&drainer, NULL, drain, NULL) != 0) {
		draining = false;
		failed = true;
	}
}

static void drain_stop(void) {
	if (!draining) return;
	draining = false;
	pthread_join(drainer, NULL);
}

static void make_end(void);

/* ---------------------------------------------------------------- start, stop */

static AMediaCodec* audio_encoder(int rate) {
	AMediaCodec* c = AMediaCodec_createEncoderByType("audio/mp4a-latm");
	if (!c) return NULL;
	AMediaFormat* f = AMediaFormat_new();
	AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, rate);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, AUDIO_BITRATE);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_AAC_PROFILE, 2); /* AAC-LC */
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, 16384);
	media_status_t st = AMediaCodec_configure(c, f, NULL, NULL, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
	AMediaFormat_delete(f);
	if (st != AMEDIA_OK || AMediaCodec_start(c) != AMEDIA_OK) {
		fprintf(stderr, "clips: no sound (the AAC encoder wouldn't start: %d)\n", (int) st);
		AMediaCodec_delete(c);
		return NULL;
	}
	return c;
}

void clip_start(int seconds, int rate, int framesPerSecond) {
	clip_stop();
	if (seconds <= 0) return;
	fps = framesPerSecond > 30 ? 60 : 30;
	/* (a whole number of microseconds: the game's 60 frames a second (16666
	 * each, game.c) meet the clip's every frame) */
	frameUs = 1000000 / fps;
	keepSec = seconds, audioRate = rate;
	on = true, failed = false;
	gameUs = 0, nextUs = 0;
	audioBase = 0, audioFrames = -1;
	pendN = 0;
	for (int i = 0; i < MAX_SCREENS; ++i) stale[i] = true;
	aenc = rate > 0 ? audio_encoder(rate) : NULL;
	drain_start();
	fprintf(stderr, "clips: keeping the last %d s at %d fps%s\n", seconds, fps, aenc ? ", with the sound" : "");
}

static void video_stop(void) {
	if (prog) glDeleteProgram(prog); /* (programs are shared with SDL's context, which is current here) */
	prog = 0;
	if (vsurf != EGL_NO_SURFACE) {
		eglDestroySurface(vdpy, vsurf);
		vsurf = EGL_NO_SURFACE;
	}
	if (vctx != EGL_NO_CONTEXT) {
		eglDestroyContext(vdpy, vctx);
		vctx = EGL_NO_CONTEXT;
	}
	if (venc) {
		AMediaCodec_stop(venc);
		AMediaCodec_delete(venc);
		venc = NULL;
	}
	if (vwin) {
		ANativeWindow_release(vwin);
		vwin = NULL;
	}
	layoutN = 0;
}

void clip_stop(void) {
	if (saverOn) {
		pthread_join(saver, NULL);
		saverOn = false;
	}
	drain_stop();
	make_end();
	video_stop();
	if (aenc) {
		AMediaCodec_stop(aenc);
		AMediaCodec_delete(aenc);
		aenc = NULL;
	}
	pthread_mutex_lock(&lock);
	for (int i = 0; i < 2; ++i) {
		track_free(&tracks[i]);
		if (formats[i]) AMediaFormat_delete(formats[i]);
		formats[i] = NULL;
	}
	pthread_mutex_unlock(&lock);
	if (on) {
		for (int i = 0; i < MAX_SCREENS; ++i) {
			if (tex[i]) glDeleteTextures(1, &tex[i]);
			tex[i] = 0, texW[i] = texH[i] = 0;
		}
	}
	free(pend);
	pend = NULL, pendN = pendCap = 0;
	on = false;
}

void clip_advance(int64_t us) {
	if (on) gameUs += us;
}

/* ---------------------------------------------------------------- sound */

void clip_audio(const int16_t* s, int frames) {
	if (!on || !aenc || frames <= 0) return;
	/* (its time: running on from the last block, unless it's drifted off the game's) */
	int64_t t = audioBase + audioFrames * 1000000 / audioRate;
	if (audioFrames < 0 || llabs(t - gameUs) > 200000) audioBase = gameUs, audioFrames = 0;
	if (pendN + frames > pendCap) {
		int cap = (pendN + frames) * 2;
		int16_t* p = realloc(pend, (size_t) cap * 4);
		if (!p) return;
		pend = p, pendCap = cap;
	}
	memcpy(pend + pendN * 2, s, (size_t) frames * 4);
	pendN += frames;
	audioFrames += frames;
	while (pendN > 0) {
		ssize_t i = AMediaCodec_dequeueInputBuffer(aenc, 0);
		if (i < 0) break;
		size_t cap = 0;
		uint8_t* b = AMediaCodec_getInputBuffer(aenc, (size_t) i, &cap);
		int n = b ? (int) (cap / 4) : 0;
		if (n > pendN) n = pendN;
		int64_t pts = audioBase + (audioFrames - pendN) * 1000000 / audioRate;
		if (n) memcpy(b, pend, (size_t) n * 4);
		AMediaCodec_queueInputBuffer(aenc, (size_t) i, 0, (size_t) n * 4, (uint64_t) pts, 0);
		memmove(pend, pend + n * 2, (size_t) (pendN - n) * 4);
		pendN -= n;
	}
	/* (the encoder behind: no more than a second waits, the oldest goes) */
	if (pendN > audioRate) {
		int d = pendN - audioRate;
		memmove(pend, pend + d * 2, (size_t) (pendN - d) * 4);
		pendN -= d;
	}
}

/* ---------------------------------------------------------------- pictures */

int clip_frame_mode(void) {
	if (!on || failed) return 0;
	return gameUs >= nextUs ? 2 : 1;
}

void clip_grab(int s, int x, int y, int w, int h) {
	if (!on || failed || s < 0 || s >= MAX_SCREENS || w <= 0 || h <= 0) return;
	if (clip_frame_mode() != 2) {
		stale[s] = true; /* (copied when the next clip frame is due) */
		return;
	}
	int64_t t0 = now_ns();
	GLint active = 0, bound = 0, align = 4;
	glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
	glActiveTexture(GL_TEXTURE0);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
	if (!tex[s]) {
		glGenTextures(1, &tex[s]);
		glBindTexture(GL_TEXTURE_2D, tex[s]);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	} else {
		glBindTexture(GL_TEXTURE_2D, tex[s]);
	}
	if (texW[s] != w || texH[s] != h) {
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		/* RGB: a copy from the window may not ask for alpha it hasn't got */
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
		glPixelStorei(GL_UNPACK_ALIGNMENT, align);
		texW[s] = w, texH[s] = h;
	}
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x, y, w, h);
	glBindTexture(GL_TEXTURE_2D, (GLuint) bound);
	glActiveTexture((GLenum) active);
	stale[s] = false;
	grabNs += now_ns() - t0;
	++grabs;
}

bool clip_screen_stale(int s) {
	return s >= 0 && s < MAX_SCREENS && stale[s];
}

static GLuint shader(GLenum type, const char* src) {
	GLuint sh = glCreateShader(type);
	glShaderSource(sh, 1, &src, NULL);
	glCompileShader(sh);
	GLint ok = 0;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[256] = "";
		glGetShaderInfoLog(sh, sizeof log, NULL, log);
		fprintf(stderr, "clips: shader: %s\n", log);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

static bool program(void) {
	if (prog) return true;
	GLuint vs = shader(GL_VERTEX_SHADER, "attribute vec2 p; attribute vec2 t; varying vec2 v;\n"
	                                     "void main() { v = t; gl_Position = vec4(p, 0.0, 1.0); }\n");
	GLuint fs = shader(GL_FRAGMENT_SHADER, "precision mediump float; varying vec2 v; uniform sampler2D s;\n"
	                                       "void main() { gl_FragColor = vec4(texture2D(s, v).rgb, 1.0); }\n");
	if (!vs || !fs) return false;
	GLuint pr = glCreateProgram();
	glAttachShader(pr, vs);
	glAttachShader(pr, fs);
	glBindAttribLocation(pr, A_POS, "p");
	glBindAttribLocation(pr, A_UV, "t");
	glLinkProgram(pr);
	glDeleteShader(vs);
	glDeleteShader(fs);
	GLint ok = 0;
	glGetProgramiv(pr, GL_LINK_STATUS, &ok);
	if (!ok) {
		fprintf(stderr, "clips: the composing program didn't link\n");
		glDeleteProgram(pr);
		return false;
	}
	prog = pr;
	return true;
}

/* a config the encoder's surface can be made with: 8 bits a colour,
 * recordable (one that isn't gives the encoder pictures it can't read: on
 * the Duo it made nothing, Dec 3, 2026) */
static EGLConfig recordable_config(EGLDisplay d) {
	EGLint want[] = { EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
		              EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RECORDABLE_ANDROID, EGL_TRUE, EGL_NONE };
	EGLConfig list[32];
	EGLint n = 0;
	if (!eglChooseConfig(d, want, list, 32, &n) || n < 1) return NULL;
	for (int i = 0; i < n; ++i) {
		EGLint r = 0, g = 0, b = 0;
		eglGetConfigAttrib(d, list[i], EGL_RED_SIZE, &r);
		eglGetConfigAttrib(d, list[i], EGL_GREEN_SIZE, &g);
		eglGetConfigAttrib(d, list[i], EGL_BLUE_SIZE, &b);
		if (r == 8 && g == 8 && b == 8) return list[i];
	}
	return list[0];
}

/* the encoder, on the maker thread: makeW x makeH */
static void* make_encoder(void* arg) {
	(void) arg;
	AMediaCodec* c = AMediaCodec_createEncoderByType("video/avc");
	ANativeWindow* win = NULL;
	media_status_t st = AMEDIA_ERROR_UNKNOWN;
	const char* step = "no H.264 encoder";
	if (c) {
		AMediaFormat* f = AMediaFormat_new();
		AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, "video/avc");
		AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_WIDTH, makeW);
		AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_HEIGHT, makeH);
		AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, VIDEO_BITRATE(fps));
		AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_FRAME_RATE, fps);
		AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);
		AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, COLOR_SURFACE);
		st = AMediaCodec_configure(c, f, NULL, NULL, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
		AMediaFormat_delete(f);
		step = "it won't take the size";
		if (st == AMEDIA_OK) st = AMediaCodec_createInputSurface(c, &win), step = "no input surface";
		if (st == AMEDIA_OK && win) st = AMediaCodec_start(c), step = "it won't start";
	}
	if (!c || st != AMEDIA_OK || !win) {
		fprintf(stderr, "clips: the H.264 encoder at %dx%d: %s (%d)\n", makeW, makeH, step, (int) st);
		if (win) ANativeWindow_release(win);
		if (c) AMediaCodec_delete(c);
		makeState = 3;
		return NULL;
	}
	madeEnc = c, madeWin = win;
	makeState = 2;
	return NULL;
}

/* the encoder for n screens of these sizes starts being made */
static void make_start(int n) {
	int W = 0, H = 0;
	for (int i = 0; i < n; ++i) {
		if (texW[i] > W) W = texW[i];
		H += texH[i];
		makeLW[i] = texW[i], makeLH[i] = texH[i];
	}
	if (n > 1) H += CLIP_BAND * (n - 1);
	/* (two thirds of the Duo's 1920 x 2064: 1280 x 1376) */
	double k = H > 1500 ? 2.0 / 3.0 : 1.0;
	makeW = (int) (W * k + 1) / 2 * 2, makeH = (int) (H * k + 1) / 2 * 2;
	makeFullW = W, makeFullH = H, makeN = n;
	madeEnc = NULL, madeWin = NULL;
	makeState = 1;
	if (pthread_create(&maker, NULL, make_encoder, NULL) != 0) makeState = 3;
}

/* the maker thread done with: its encoder (if any) put away */
static void make_end(void) {
	if (makeState) pthread_join(maker, NULL);
	if (madeWin) ANativeWindow_release(madeWin);
	if (madeEnc) {
		AMediaCodec_stop(madeEnc);
		AMediaCodec_delete(madeEnc);
	}
	madeEnc = NULL, madeWin = NULL;
	makeState = 0;
}

/* on the game's thread, the encoder made: its surface with a context of
 * its own (sharing the screens' copies with SDL's, current here) */
static bool video_start(void) {
	pthread_join(maker, NULL);
	venc = madeEnc, vwin = madeWin;
	madeEnc = NULL, madeWin = NULL;
	makeState = 0;
	vdpy = eglGetCurrentDisplay();
	EGLContext c = eglGetCurrentContext();
	EGLSurface d0 = eglGetCurrentSurface(EGL_DRAW), r0 = eglGetCurrentSurface(EGL_READ);
	EGLConfig cfg = recordable_config(vdpy);
	if (!cfg) {
		fprintf(stderr, "clips: no recordable EGL config\n");
		return false;
	}
	EGLint ctxAttrs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	vctx = eglCreateContext(vdpy, cfg, c, ctxAttrs);
	vsurf = vctx != EGL_NO_CONTEXT ? eglCreateWindowSurface(vdpy, cfg, vwin, NULL) : EGL_NO_SURFACE;
	bool ok = vsurf != EGL_NO_SURFACE && eglMakeCurrent(vdpy, vsurf, vsurf, vctx);
	EGLint err = eglGetError();
	if (ok) {
		/* (never waits for the encoder: a frame it isn't ready for is dropped, not waited on) */
		eglSwapInterval(vdpy, 0);
		ok = program();
	}
	eglMakeCurrent(vdpy, d0, r0, c);
	if (!ok) {
		fprintf(stderr, "clips: the encoder's EGL surface didn't work (context %s, surface %s, 0x%x)\n", vctx != EGL_NO_CONTEXT ? "made" : "not made",
		        vsurf != EGL_NO_SURFACE ? "made" : "not made", err);
		return false;
	}
	if (!presentTime) presentTime = (PFNEGLPRESENTATIONTIMEANDROIDPROC) eglGetProcAddress("eglPresentationTimeANDROID");
	encW = makeW, encH = makeH, fullW = makeFullW, fullH = makeFullH, layoutN = makeN;
	for (int i = 0; i < makeN; ++i) layoutW[i] = makeLW[i], layoutH[i] = makeLH[i];
	vOut = 0, vErr = 0;
	fprintf(stderr, "clips: %d screen%s, %dx%d at %d fps\n", makeN, makeN > 1 ? "s" : "", encW, encH, fps);
	return true;
}

static void quad(void) {
	static const GLfloat pos[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	static const GLfloat uv[] = { 0, 0, 1, 0, 0, 1, 1, 1 };
	glVertexAttribPointer(A_POS, 2, GL_FLOAT, GL_FALSE, 0, pos);
	glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, 0, uv);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void clip_compose(int n) {
	if (clip_frame_mode() != 2) return;
	if (n > MAX_SCREENS) n = MAX_SCREENS;
	if (n < 1) return;
	for (int i = 0; i < n; ++i) {
		if (!texW[i]) return; /* (not every screen drawn yet) */
	}
	/* the clip's time for this frame, the next one a 30th of a second on */
	int64_t pts = gameUs;
	nextUs = gameUs - nextUs > 4 * frameUs ? gameUs + frameUs : nextUs + frameUs;
	bool same = layoutN == n;
	for (int i = 0; same && i < n; ++i) same = layoutW[i] == texW[i] && layoutH[i] == texH[i];
	if (!same) {
		/* (a new size: the clip so far can't go on in it. The encoder is made
		 * on a thread of its own, no clip frames meanwhile; the drain thread
		 * stopped while the encoder changes) */
		if (makeState == 0) {
			drain_stop();
			video_stop();
			pthread_mutex_lock(&lock);
			track_free(&tracks[0]);
			track_free(&tracks[1]);
			if (formats[0]) AMediaFormat_delete(formats[0]);
			formats[0] = NULL;
			pthread_mutex_unlock(&lock);
			drain_start();
			make_start(n);
			return;
		}
		if (makeState == 1) return;
		bool ok = makeState == 2;
		if (ok) {
			drain_stop();
			ok = video_start(); /* (its program made in its own context) */
			if (!ok) video_stop();
			drain_start();
		} else {
			make_end();
		}
		if (!ok) {
			failed = true;
			fprintf(stderr, "clips: off for this game\n");
			return;
		}
		return; /* (the first frame next time) */
	}
	int64_t t0 = now_ns();
	EGLContext c = eglGetCurrentContext();
	EGLSurface d0 = eglGetCurrentSurface(EGL_DRAW), r0 = eglGetCurrentSurface(EGL_READ);
	/* (the encoder's own context: SDL's state isn't touched; switching
	 * flushes SDL's, so the copies just made are there to draw) */
	if (!eglMakeCurrent(vdpy, vsurf, vsurf, vctx)) {
		failed = true;
		fprintf(stderr, "clips: can't draw to the encoder (0x%x): off for this game\n", eglGetError());
		eglMakeCurrent(vdpy, d0, r0, c);
		return;
	}
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_BLEND);
	glViewport(0, 0, encW, encH);
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	double kx = (double) encW / fullW, ky = (double) encH / fullH;
	glUseProgram(prog);
	glUniform1i(glGetUniformLocation(prog, "s"), 0);
	glActiveTexture(GL_TEXTURE0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glEnableVertexAttribArray(A_POS);
	glEnableVertexAttribArray(A_UV);
	int top = 0; /* from the top, full size */
	for (int i = 0; i < n; ++i) {
		if (i > 0) {
			/* the band between the screens */
			int y0 = (int) (top * ky + 0.5), y1 = (int) ((top + CLIP_BAND) * ky + 0.5);
			glEnable(GL_SCISSOR_TEST);
			glScissor(0, encH - y1, encW, y1 - y0);
			glClearColor((CLIP_BAND_RGB >> 16 & 255) / 255.0f, (CLIP_BAND_RGB >> 8 & 255) / 255.0f, (CLIP_BAND_RGB & 255) / 255.0f, 1);
			glClear(GL_COLOR_BUFFER_BIT);
			glDisable(GL_SCISSOR_TEST);
			top += CLIP_BAND;
		}
		int x0 = (int) ((fullW - texW[i]) / 2 * kx + 0.5), x1 = (int) (((fullW - texW[i]) / 2 + texW[i]) * kx + 0.5);
		int y0 = (int) (top * ky + 0.5), y1 = (int) ((top + texH[i]) * ky + 0.5);
		glViewport(x0, encH - y1, x1 - x0, y1 - y0);
		glBindTexture(GL_TEXTURE_2D, tex[i]);
		quad();
		top += texH[i];
	}
	if (presentTime) presentTime(vdpy, vsurf, (EGLnsecsANDROID) pts * 1000);
	if (!eglSwapBuffers(vdpy, vsurf)) {
		static int logged;
		if (logged++ < 3) fprintf(stderr, "clips: the encoder's swap failed (0x%x)\n", eglGetError());
	}
	eglMakeCurrent(vdpy, d0, r0, c);
	int64_t dt = now_ns() - t0;
	composeNs += dt;
	if (dt > composeMax) composeMax = dt;
	++composed;
}

void clip_log(int frames, int forced) {
	if (!on) return;
	if (failed) {
		fprintf(stderr, "clips: off (failed)\n");
		return;
	}
	pthread_mutex_lock(&lock);
	int64_t bytes = 0, span = 0;
	for (int t = 0; t < 2; ++t) {
		for (int i = 0; i < tracks[t].n; ++i) bytes += tracks[t].p[i].size;
	}
	if (tracks[0].n) span = tracks[0].p[tracks[0].n - 1].pts - tracks[0].p[0].pts;
	pthread_mutex_unlock(&lock);
	fprintf(stderr, "clips: encoder %d out%s, ", vOut, vErr ? " (an error)" : "");
	if (vErr) fprintf(stderr, "error %d, ", vErr);
	vOut = 0;
	fprintf(stderr, "%d frames in %d, copying a screen %.2f ms (%d), the clip's frame %.2f ms (most %.2f), %d screen redraws for it; %.1f s kept, %.1f MB\n",
	        composed, frames, grabs ? grabNs / 1e6 / grabs : 0.0, grabs, composed ? composeNs / 1e6 / composed : 0.0, composeMax / 1e6, forced,
	        span / 1e6, bytes / 1048576.0);
	grabNs = composeNs = composeMax = 0;
	grabs = composed = 0;
}

/* ---------------------------------------------------------------- saving */

static bool copy_track(const Track* t, int from, Track* out) {
	out->n = out->cap = t->n - from;
	out->p = out->n ? calloc((size_t) out->n, sizeof *out->p) : NULL;
	if (out->n && !out->p) return false;
	for (int i = 0; i < out->n; ++i) {
		out->p[i] = t->p[from + i];
		out->p[i].data = malloc(out->p[i].size);
		if (!out->p[i].data) {
			out->n = i;
			return false;
		}
		memcpy(out->p[i].data, t->p[from + i].data, out->p[i].size);
	}
	return true;
}

static void* save_thread(void* arg) {
	(void) arg;
	Track v = { 0 }, a = { 0 };
	AMediaFormat *vf = NULL, *af = NULL;
	bool ok = false;
	pthread_mutex_lock(&lock);
	vf = formats[0], af = formats[1];
	const Track* tv = &tracks[0];
	int from = -1;
	if (tv->n) {
		/* the key frame at or before the start of the last keepSec seconds */
		int64_t start = tv->p[tv->n - 1].pts - (int64_t) keepSec * 1000000;
		for (int i = 0; i < tv->n; ++i) {
			if (!(tv->p[i].flags & KEY_FRAME)) continue;
			if (from < 0 || tv->p[i].pts <= start) from = i;
			if (tv->p[i].pts > start) break;
		}
	}
	bool copied = vf && from >= 0 && copy_track(tv, from, &v);
	if (copied && af) {
		int k = 0;
		while (k < tracks[1].n && tracks[1].p[k].pts < v.p[0].pts) ++k;
		if (!copy_track(&tracks[1], k, &a)) track_free(&a);
	}
	pthread_mutex_unlock(&lock);
	if (copied) {
		int fd = open(savePath, O_CREAT | O_TRUNC | O_RDWR, 0644);
		AMediaMuxer* m = fd >= 0 ? AMediaMuxer_new(fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4) : NULL;
		if (m) {
			ssize_t vi = AMediaMuxer_addTrack(m, vf);
			ssize_t ai = a.n && af ? AMediaMuxer_addTrack(m, af) : -1;
			if (vi >= 0 && AMediaMuxer_start(m) == AMEDIA_OK) {
				int64_t t0 = v.p[0].pts;
				int iv = 0, ia = 0;
				ok = true;
				while (ok && (iv < v.n || (ai >= 0 && ia < a.n))) {
					bool video = iv < v.n && (ai < 0 || ia >= a.n || v.p[iv].pts <= a.p[ia].pts);
					Pkt* p = video ? &v.p[iv++] : &a.p[ia++];
					AMediaCodecBufferInfo info = { 0, (int32_t) p->size, p->pts - t0, p->flags };
					ok = AMediaMuxer_writeSampleData(m, (size_t) (video ? vi : ai), p->data, &info) == AMEDIA_OK;
				}
				if (AMediaMuxer_stop(m) != AMEDIA_OK) ok = false;
				savedSeconds = v.n ? (v.p[v.n - 1].pts - t0) / 1e6 : 0;
			}
			AMediaMuxer_delete(m);
		}
		if (fd >= 0) close(fd);
		if (ok) android_media_scan(savePath, "video/mp4");
		else unlink(savePath);
		fprintf(stderr, "clips: %s %s (%d frames, %d sound blocks)\n", ok ? "saved" : "couldn't write", savePath, v.n, a.n);
	} else {
		fprintf(stderr, "clips: nothing to save yet\n");
	}
	track_free(&v);
	track_free(&a);
	saveResult = ok ? 1 : -1;
	return NULL;
}

bool clip_save(const char* path) {
	if (!on || failed) return false;
	if (saverOn) {
		if (!saveResult) return false; /* (one at a time) */
		pthread_join(saver, NULL);
		saverOn = false;
	}
	pthread_mutex_lock(&lock);
	bool have = tracks[0].n > 0 && formats[0];
	pthread_mutex_unlock(&lock);
	if (!have) return false;
	snprintf(savePath, sizeof savePath, "%s", path);
	saveResult = 0;
	if (pthread_create(&saver, NULL, save_thread, NULL) != 0) return false;
	saverOn = true;
	return true;
}

int clip_poll(char* path, int size) {
	if (!saverOn || !saveResult) return 0;
	pthread_join(saver, NULL);
	saverOn = false;
	if (path && size > 0) snprintf(path, (size_t) size, "%s", savePath);
	int r = saveResult;
	saveResult = 0;
	return r;
}

#endif
