/* A core's own GPU context (see emu_gl.h). */
#define _GNU_SOURCE /* (RTLD_DEFAULT) */
#include "emu_gl.h"

#include <EGL/egl.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (EGL 1.5's names, for headers that stop at 1.4) */
#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x0040
#endif
#ifndef EGL_CONTEXT_MAJOR_VERSION
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#define EGL_CONTEXT_OPENGL_PROFILE_MASK 0x30FD
#define EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT 0x00000001
#define EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT 0x00000002
#endif

/* The few GL names used here, by their numbers: the same in OpenGL and
 * OpenGL ES, so no GL header (and neither one's) is needed. */
enum {
	GL_TEXTURE_2D = 0x0DE1,
	GL_RGBA = 0x1908,
	GL_RGBA8 = 0x8058,
	GL_UNSIGNED_BYTE = 0x1401,
	GL_NEAREST = 0x2600,
	GL_TEXTURE_MAG_FILTER = 0x2800,
	GL_TEXTURE_MIN_FILTER = 0x2801,
	GL_FRAMEBUFFER = 0x8D40,
	GL_READ_FRAMEBUFFER = 0x8CA8,
	GL_READ_FRAMEBUFFER_BINDING = 0x8CAA,
	GL_FRAMEBUFFER_BINDING = 0x8CA6,
	GL_RENDERBUFFER = 0x8D41,
	GL_COLOR_ATTACHMENT0 = 0x8CE0,
	GL_DEPTH_STENCIL_ATTACHMENT = 0x821A,
	GL_DEPTH24_STENCIL8 = 0x88F0,
	GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
	GL_PIXEL_PACK_BUFFER = 0x88EB,
	GL_PIXEL_PACK_BUFFER_BINDING = 0x88ED,
	GL_PACK_ALIGNMENT = 0x0D05,
	GL_TEXTURE_BINDING_2D = 0x8069,
	GL_RENDERBUFFER_BINDING = 0x8CA7,
	GL_RENDERER = 0x1F01,
	GL_VERSION = 0x1F02,
};

struct EmuGl {
	EGLDisplay dpy;
	EGLSurface surf;
	EGLContext ctx;
	unsigned fbo, tex, depth;
	int w, h;
	uint8_t* row; /* the picture as read, bottom row first */
	size_t rowN;
	char renderer[96];

	void (*GenFramebuffers)(int, unsigned*);
	void (*BindFramebuffer)(unsigned, unsigned);
	void (*DeleteFramebuffers)(int, const unsigned*);
	void (*FramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
	void (*FramebufferRenderbuffer)(unsigned, unsigned, unsigned, unsigned);
	unsigned (*CheckFramebufferStatus)(unsigned);
	void (*GenRenderbuffers)(int, unsigned*);
	void (*BindRenderbuffer)(unsigned, unsigned);
	void (*DeleteRenderbuffers)(int, const unsigned*);
	void (*RenderbufferStorage)(unsigned, unsigned, int, int);
	void (*GenTextures)(int, unsigned*);
	void (*BindTexture)(unsigned, unsigned);
	void (*DeleteTextures)(int, const unsigned*);
	void (*TexImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*);
	void (*TexParameteri)(unsigned, unsigned, int);
	void (*ReadPixels)(int, int, int, int, unsigned, unsigned, void*);
	void (*GetIntegerv)(unsigned, int*);
	void (*PixelStorei)(unsigned, int);
	void (*BindBuffer)(unsigned, unsigned);
	void (*Finish)(void);
	const unsigned char* (*GetString)(unsigned);
};

void* emu_gl_proc(const char* name) {
	void* p = (void*) eglGetProcAddress(name);
	/* (EGL 1.4 need only give extension functions this way: the rest from
	 * whatever GL library the process has loaded) */
	if (!p) p = dlsym(RTLD_DEFAULT, name);
	return p;
}

#define PROC(g, name)                                             \
	do {                                                          \
		*(void**) &(g)->name = emu_gl_proc("gl" #name);           \
		if (!(g)->name) {                                         \
			fprintf(stderr, "emu_gl: no gl" #name "\n");          \
			goto fail;                                            \
		}                                                         \
	} while (0)

EmuGl* emu_gl_open(EmuGlApi api, int major, int minor, int w, int h) {
	EmuGl* g = calloc(1, sizeof(*g));
	if (!g) return NULL;
	g->dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	EGLint eglMajor = 0, eglMinor = 0;
	if (g->dpy == EGL_NO_DISPLAY || !eglInitialize(g->dpy, &eglMajor, &eglMinor)) {
		fprintf(stderr, "emu_gl: no EGL display (0x%x)\n", eglGetError());
		free(g);
		return NULL;
	}
	const bool es = api == EMU_GL_ES;
	if (!eglBindAPI(es ? EGL_OPENGL_ES_API : EGL_OPENGL_API)) {
		fprintf(stderr, "emu_gl: EGL here has no %s (0x%x)\n", es ? "OpenGL ES" : "OpenGL", eglGetError());
		free(g);
		return NULL;
	}
	const EGLint cfgAttrs[] = { EGL_SURFACE_TYPE,    EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
		                        es ? (major >= 3 ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_ES2_BIT) : EGL_OPENGL_BIT,
		                        EGL_RED_SIZE,        8,               EGL_GREEN_SIZE,
		                        8,                   EGL_BLUE_SIZE,   8,
		                        EGL_NONE };
	EGLConfig cfg;
	EGLint n = 0;
	if (!eglChooseConfig(g->dpy, cfgAttrs, &cfg, 1, &n) || n < 1) {
		fprintf(stderr, "emu_gl: no EGL config (0x%x)\n", eglGetError());
		free(g);
		return NULL;
	}
	/* (a surface only because a context wants one: nothing is drawn to it) */
	const EGLint pb[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
	g->surf = eglCreatePbufferSurface(g->dpy, cfg, pb);
	EGLint ctxAttrs[8];
	int k = 0;
	if (es) {
		ctxAttrs[k++] = EGL_CONTEXT_CLIENT_VERSION, ctxAttrs[k++] = major >= 3 ? 3 : 2;
	} else {
		ctxAttrs[k++] = EGL_CONTEXT_MAJOR_VERSION, ctxAttrs[k++] = major > 0 ? major : 3;
		ctxAttrs[k++] = EGL_CONTEXT_MINOR_VERSION, ctxAttrs[k++] = major > 0 ? minor : 0;
		ctxAttrs[k++] = EGL_CONTEXT_OPENGL_PROFILE_MASK;
		ctxAttrs[k++] = api == EMU_GL_CORE ? EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT : EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT;
	}
	ctxAttrs[k] = EGL_NONE;
	g->ctx = eglCreateContext(g->dpy, cfg, EGL_NO_CONTEXT, ctxAttrs);
	if (g->surf == EGL_NO_SURFACE || g->ctx == EGL_NO_CONTEXT || !eglMakeCurrent(g->dpy, g->surf, g->surf, g->ctx)) {
		fprintf(stderr, "emu_gl: no %s %d.%d context (0x%x)\n", es ? "OpenGL ES" : "OpenGL", major, minor, eglGetError());
		goto fail;
	}
	PROC(g, GenFramebuffers);
	PROC(g, BindFramebuffer);
	PROC(g, DeleteFramebuffers);
	PROC(g, FramebufferTexture2D);
	PROC(g, FramebufferRenderbuffer);
	PROC(g, CheckFramebufferStatus);
	PROC(g, GenRenderbuffers);
	PROC(g, BindRenderbuffer);
	PROC(g, DeleteRenderbuffers);
	PROC(g, RenderbufferStorage);
	PROC(g, GenTextures);
	PROC(g, BindTexture);
	PROC(g, DeleteTextures);
	PROC(g, TexImage2D);
	PROC(g, TexParameteri);
	PROC(g, ReadPixels);
	PROC(g, GetIntegerv);
	PROC(g, PixelStorei);
	PROC(g, BindBuffer);
	PROC(g, Finish);
	PROC(g, GetString);
	snprintf(g->renderer, sizeof(g->renderer), "%s, %s", (const char*) g->GetString(GL_RENDERER), (const char*) g->GetString(GL_VERSION));

	g->w = w, g->h = h;
	g->GenTextures(1, &g->tex);
	g->BindTexture(GL_TEXTURE_2D, g->tex);
	g->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	g->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	g->GenRenderbuffers(1, &g->depth);
	g->BindRenderbuffer(GL_RENDERBUFFER, g->depth);
	g->RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
	g->GenFramebuffers(1, &g->fbo);
	g->BindFramebuffer(GL_FRAMEBUFFER, g->fbo);
	g->FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->tex, 0);
	g->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g->depth);
	unsigned st = g->CheckFramebufferStatus(GL_FRAMEBUFFER);
	g->BindFramebuffer(GL_FRAMEBUFFER, 0);
	g->BindTexture(GL_TEXTURE_2D, 0);
	g->BindRenderbuffer(GL_RENDERBUFFER, 0);
	if (st != GL_FRAMEBUFFER_COMPLETE) {
		fprintf(stderr, "emu_gl: the %dx%d framebuffer isn't complete (0x%x)\n", w, h, st);
		goto fail;
	}
	g->rowN = (size_t) w * h * 4;
	g->row = malloc(g->rowN);
	if (!g->row) goto fail;
	return g;
fail:
	emu_gl_close(g);
	return NULL;
}

void emu_gl_close(EmuGl* g) {
	if (!g) return;
	if (g->ctx != EGL_NO_CONTEXT && g->DeleteFramebuffers && g->DeleteTextures && g->DeleteRenderbuffers) {
		if (g->fbo) g->DeleteFramebuffers(1, &g->fbo);
		if (g->tex) g->DeleteTextures(1, &g->tex);
		if (g->depth) g->DeleteRenderbuffers(1, &g->depth);
	}
	eglMakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
	if (g->ctx != EGL_NO_CONTEXT) eglDestroyContext(g->dpy, g->ctx);
	if (g->surf != EGL_NO_SURFACE) eglDestroySurface(g->dpy, g->surf);
	/* (the display is the process's: SDL may be using it too; never
	 * eglTerminate) */
	free(g->row);
	free(g);
}

uintptr_t emu_gl_framebuffer(const EmuGl* g) {
	return g ? g->fbo : 0;
}

const char* emu_gl_renderer(const EmuGl* g) {
	return g ? g->renderer : "";
}

bool emu_gl_read(EmuGl* g, int w, int h, uint32_t* out) {
	if (!g || w <= 0 || h <= 0 || w > g->w || h > g->h) return false;
	/* the core keeps track of what it has bound: put everything back */
	int readFb = 0, packBuf = 0, align = 4;
	g->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFb);
	g->GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuf);
	g->GetIntegerv(GL_PACK_ALIGNMENT, &align);
	g->BindFramebuffer(GL_READ_FRAMEBUFFER, g->fbo);
	if (packBuf) g->BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	if (align != 4) g->PixelStorei(GL_PACK_ALIGNMENT, 4);
	g->ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, g->row);
	if (align != 4) g->PixelStorei(GL_PACK_ALIGNMENT, align);
	if (packBuf) g->BindBuffer(GL_PIXEL_PACK_BUFFER, (unsigned) packBuf);
	g->BindFramebuffer(GL_READ_FRAMEBUFFER, (unsigned) readFb);
	for (int y = 0; y < h; ++y) {
		const uint32_t* src = (const uint32_t*) (g->row + (size_t) (h - 1 - y) * w * 4);
		uint32_t* dst = out + (size_t) y * w;
		for (int x = 0; x < w; ++x) dst[x] = src[x] | 0xFF000000u;
	}
	return true;
}
