/* CRT shaders: see crt.h. */
#include "crt.h"

#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS /* (SDL's own copy: a PC may have no GLES headers) */
#include <SDL_opengles2.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* The attribute slots the shaders' own names go in: SDL's renderer uses 0 to
 * 2, clip.c 6 and 7 in a context of its own. COLOR's stays switched off (no
 * shader here uses its value). */
enum { A_COLOR = 5, A_POS = 6, A_UV = 7 };

/* (asked of SDL, not linked: the desktop build has no GLES library to link) */
#define GL_FUNCS(F) \
	F(GLuint, glCreateShader, (GLenum)) \
	F(void, glShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
	F(void, glCompileShader, (GLuint)) \
	F(void, glGetShaderiv, (GLuint, GLenum, GLint*)) \
	F(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
	F(void, glDeleteShader, (GLuint)) \
	F(GLuint, glCreateProgram, (void)) \
	F(void, glAttachShader, (GLuint, GLuint)) \
	F(void, glBindAttribLocation, (GLuint, GLuint, const GLchar*)) \
	F(void, glLinkProgram, (GLuint)) \
	F(void, glGetProgramiv, (GLuint, GLenum, GLint*)) \
	F(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
	F(void, glDeleteProgram, (GLuint)) \
	F(GLint, glGetUniformLocation, (GLuint, const GLchar*)) \
	F(void, glUseProgram, (GLuint)) \
	F(void, glUniform1i, (GLint, GLint)) \
	F(void, glUniform2f, (GLint, GLfloat, GLfloat)) \
	F(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*)) \
	F(void, glGetIntegerv, (GLenum, GLint*)) \
	F(GLboolean, glIsEnabled, (GLenum)) \
	F(void, glEnable, (GLenum)) \
	F(void, glDisable, (GLenum)) \
	F(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
	F(void, glScissor, (GLint, GLint, GLsizei, GLsizei)) \
	F(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
	F(void, glBindBuffer, (GLenum, GLuint)) \
	F(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
	F(void, glEnableVertexAttribArray, (GLuint)) \
	F(void, glDisableVertexAttribArray, (GLuint)) \
	F(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
	F(const GLubyte*, glGetString, (GLenum))
#define F(ret, name, args) ret(GL_APIENTRY* name) args;
static struct {
	GL_FUNCS(F)
} gl;
#undef F

typedef struct {
	GLuint id;
	bool failed; /* (it didn't compile here: not tried again) */
} Program;
/* one for each renderer: the game's window's and, where the second screen has
 * its own (Android's software one, when the GPU can't draw there), that one's */
typedef struct {
	SDL_Renderer* ren;
	bool unusable;                  /* it can't run them */
	Program programs[CRT_COUNT][2]; /* the game's picture's, a page's */
} Maker;
static Maker makers[2];

void crt_drop(void) {
	/* (not deleted: the context may be gone already, and its programs with it) */
	memset(makers, 0, sizeof makers);
}

static bool load_gl(void) {
	bool ok = true;
#define F(ret, name, args) ok &= (*(void**) &gl.name = SDL_GL_GetProcAddress(#name)) != NULL;
	GL_FUNCS(F)
#undef F
	return ok;
}

static GLuint compile(const CrtShader* s, GLenum type, bool page) {
	const GLchar* src[3] = { type == GL_VERTEX_SHADER ? "#define VERTEX\n" : "#define FRAGMENT\n", page ? "#define PAGE\n" : "", s->source };
	GLuint sh = gl.glCreateShader(type);
	gl.glShaderSource(sh, 3, src, NULL);
	gl.glCompileShader(sh);
	GLint ok = 0;
	gl.glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (ok) return sh;
	char log[512] = "";
	gl.glGetShaderInfoLog(sh, sizeof log, NULL, log);
	fprintf(stderr, "shader %s: its %s part didn't compile: %s\n", s->name, type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
	gl.glDeleteShader(sh);
	return 0;
}

/* the shader's program, compiled the first time it's used; 0: it can't be */
static GLuint program(Maker* m, int shader, bool page) {
	Program* p = &m->programs[shader][page];
	if (p->id || p->failed) return p->id;
	const CrtShader* s = &crtShaders[shader];
	Uint64 t0 = SDL_GetPerformanceCounter();
	p->failed = true;
	GLuint vs = compile(s, GL_VERTEX_SHADER, page), fs = vs ? compile(s, GL_FRAGMENT_SHADER, page) : 0;
	if (!vs || !fs) {
		if (vs) gl.glDeleteShader(vs);
		return 0;
	}
	GLuint id = gl.glCreateProgram();
	gl.glAttachShader(id, vs);
	gl.glAttachShader(id, fs);
	gl.glBindAttribLocation(id, A_POS, "VertexCoord");
	gl.glBindAttribLocation(id, A_COLOR, "COLOR");
	gl.glBindAttribLocation(id, A_UV, "TexCoord");
	gl.glLinkProgram(id);
	gl.glDeleteShader(vs);
	gl.glDeleteShader(fs);
	GLint ok = 0;
	gl.glGetProgramiv(id, GL_LINK_STATUS, &ok);
	if (!ok) {
		char log[512] = "";
		gl.glGetProgramInfoLog(id, sizeof log, NULL, log);
		fprintf(stderr, "shader %s: it didn't link: %s\n", s->name, log);
		gl.glDeleteProgram(id);
		return 0;
	}
	p->id = id, p->failed = false;
	fprintf(stderr, "shader %s: compiled in %.0f ms (%s)%s\n", s->name,
	        (double) (SDL_GetPerformanceCounter() - t0) * 1000 / (double) SDL_GetPerformanceFrequency(), (const char*) gl.glGetString(GL_VERSION), page ? ", for the second screen's page" : "");
	return id;
}

static Maker* maker(SDL_Renderer* ren, int shader) {
	Maker* m = makers[0].ren == ren || !makers[0].ren ? &makers[0] : &makers[1];
	if (m->ren == ren) return m;
	memset(m, 0, sizeof *m);
	m->ren = ren;
	SDL_RendererInfo ri;
	m->unusable = SDL_GetRendererInfo(ren, &ri) != 0 || strcmp(ri.name, "opengles2") != 0;
	if (m->unusable) fprintf(stderr, "shader %s: not drawn: it needs OpenGL ES 2 (this renderer is %s)\n", crtShaders[shader].name, ri.name);
	return m;
}

/* What a shader is told: the picture's size and its lines (w, h), how large
 * they're drawn (ow, oh), the part of that drawn (v0 to v1 of its height);
 * a page: the picture's first row and height in the texture's */
typedef struct {
	float w, h, ow, oh, v0, v1;
	bool page;
	float pageY, pageH;
} Lines;

static bool draw(SDL_Renderer* ren, SDL_Texture* src, SDL_Rect dst, SDL_Rect clip, int shader, const Lines* l) {
	if (shader < 0 || shader >= CRT_COUNT || !SDL_IntersectRect(&clip, &dst, &clip)) return false;
	Maker* m = maker(ren, shader);
	if (m->unusable) return false;
	/* everything SDL still has queued goes first; then its texture bound the
	 * way SDL keeps track of (and its context current) */
	SDL_RenderFlush(ren);
	SDL_SetTextureScaleMode(src, SDL_ScaleModeLinear); /* (what all three are written for) */
	if (SDL_GL_BindTexture(src, NULL, NULL) != 0) return false;
	if (!gl.glDrawArrays && !load_gl()) {
		memset(&gl, 0, sizeof gl);
		m->unusable = true;
		fprintf(stderr, "shader %s: not drawn: OpenGL ES functions missing\n", crtShaders[shader].name);
	}
	GLuint prog = m->unusable ? 0 : program(m, shader, l->page);
	if (!prog) {
		SDL_GL_UnbindTexture(src);
		return false;
	}
	/* SDL's renderer remembers what it last set and doesn't set it again:
	 * all of it is put back */
	GLint oldProg = 0, oldBuf = 0, oldView[4], oldScissor[4];
	gl.glGetIntegerv(GL_CURRENT_PROGRAM, &oldProg);
	gl.glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuf);
	gl.glGetIntegerv(GL_VIEWPORT, oldView);
	gl.glGetIntegerv(GL_SCISSOR_BOX, oldScissor);
	GLboolean blend = gl.glIsEnabled(GL_BLEND), scissor = gl.glIsEnabled(GL_SCISSOR_TEST);

	/* GL counts rows from the bottom of the window. The second display's
	 * viewport is at the window's bottom left (ui.c's sw_render), so this
	 * holds there too. */
	SDL_Rect vp;
	int ow = 0, oh = 0;
	SDL_RenderGetViewport(ren, &vp);
	SDL_GetRendererOutputSize(ren, &ow, &oh);
	gl.glViewport(vp.x + dst.x, oh - (vp.y + dst.y + dst.h), dst.w, dst.h);
	gl.glScissor(vp.x + clip.x, oh - (vp.y + clip.y + clip.h), clip.w, clip.h);
	gl.glEnable(GL_SCISSOR_TEST);
	gl.glDisable(GL_BLEND);
	gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE); /* (crt-gdv-mini never writes its alpha: the screen's stays solid) */

	static const GLfloat same[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	static const GLfloat pos[] = { -1, 1, 1, 1, -1, -1, 1, -1 };
	const GLfloat uv[] = { 0, l->v0, 1, l->v0, 0, l->v1, 1, l->v1 };
	gl.glUseProgram(prog);
	gl.glUniformMatrix4fv(gl.glGetUniformLocation(prog, "MVPMatrix"), 1, GL_FALSE, same);
	gl.glUniform1i(gl.glGetUniformLocation(prog, "Texture"), 0);
	gl.glUniform2f(gl.glGetUniformLocation(prog, "TextureSize"), l->w, l->h);
	gl.glUniform2f(gl.glGetUniformLocation(prog, "InputSize"), l->w, l->h);
	gl.glUniform2f(gl.glGetUniformLocation(prog, "OutputSize"), l->ow, l->oh);
	if (l->page) gl.glUniform2f(gl.glGetUniformLocation(prog, "PageY"), l->pageY, l->pageH);
	gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
	gl.glVertexAttribPointer(A_POS, 2, GL_FLOAT, GL_FALSE, 0, pos);
	gl.glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, 0, uv);
	gl.glEnableVertexAttribArray(A_POS);
	gl.glEnableVertexAttribArray(A_UV);
	gl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

	gl.glDisableVertexAttribArray(A_POS);
	gl.glDisableVertexAttribArray(A_UV);
	gl.glBindBuffer(GL_ARRAY_BUFFER, (GLuint) oldBuf);
	gl.glUseProgram((GLuint) oldProg);
	gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (blend) gl.glEnable(GL_BLEND);
	if (!scissor) gl.glDisable(GL_SCISSOR_TEST);
	gl.glViewport(oldView[0], oldView[1], oldView[2], oldView[3]);
	gl.glScissor(oldScissor[0], oldScissor[1], oldScissor[2], oldScissor[3]);
	SDL_GL_UnbindTexture(src);
	return true;
}

bool crt_draw(SDL_Renderer* ren, SDL_Texture* src, int w, int h, SDL_Rect dst, SDL_Rect clip, int shader) {
	Lines l = { (float) w, (float) h, (float) dst.w, (float) dst.h, 0, 1, false, 0, 1 };
	return draw(ren, src, dst, clip, shader, &l);
}

bool crt_draw_page(SDL_Renderer* ren, SDL_Texture* src, int w, int h, SDL_Point at, SDL_Rect over, SDL_Rect part, int lines, int shader) {
	if (lines <= 0 || part.h <= 0 || w <= 0 || h <= 0) return false;
	/* the page's lines, and as many whole ones above and below as take the
	 * picture past the screen's edges (a shader leaves its picture's own edge black) */
	float each = (float) part.h / (float) lines;
	int above = SDL_max(0, (int) ceilf((float) part.y / each)) + 1, below = SDL_max(0, (int) ceilf((float) (h - part.y - part.h) / each)) + 1;
	int n = above + lines + below;
	float y0 = (float) part.y - (float) above * each, hh = (float) n * each;
	Lines l = { (float) w, (float) n, (float) w, hh, -y0 / hh, ((float) h - y0) / hh, true, y0 / (float) h, hh / (float) h };
	SDL_Rect dst = { at.x, at.y, w, h }, clip = { at.x + over.x, at.y + over.y, over.w, over.h };
	return draw(ren, src, dst, clip, shader, &l);
}
