/* The 3D consoles: see con3d.h. The light, the shadow and the plastic are
 * worked out as three.js does (MeshStandardMaterial), in which the look was
 * made and approved (tools/con3d_check.c draws a moment alone). */
#include "con3d.h"
#include "con3d_data.h"

#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS /* (SDL's own copy, as crt.c) */
#include <SDL_opengles2.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */

const float con3dGlow[CON_COUNT][3] = { { 0.9047f, 0.1714f, 0.0103f }, { 0.0284f, 0.1529f, 1.f }, { 0.7454f, 0.0052f, 0.0137f }, { 0.0742f, 1.f, 0.0423f }, { 0.9047f, 0.1714f, 0.0103f } };
const float con3dLight[CON_COUNT][3] = { { 1.f, 0.1441f, 0.0024f }, { 0.0356f, 1.f, 0.1221f }, { 1.f, 0.0103f, 0.0103f }, { 1.f, 1.f, 1.f }, { 1.f, 0.1441f, 0.0024f } };

/* ---- a console's file ---- */
#define MAX_PARTS 8
#define MAX_MATERIALS 24
#define MAX_PICTURES 8
#define MAX_DRAWS 32
enum { K_PLAIN, K_PICTURE, K_LIGHT, K_FOLD, K_CORE, K_WORN };
typedef struct {
	char name[16];
	float pivot[3];
} Part;
typedef struct {
	float color[4], rough, metal, coat, coatRough, specular, shade;
	Sint32 base, orm, normal, kind;
} Material;
typedef struct {
	Uint32 part, material, first, count;
} Draw;
typedef struct {
	Sint16 pos[4];
	Sint8 normal[4], tangent[4];
	Uint16 uv[2];
} Corner;
SDL_COMPILE_TIME_ASSERT(material_size, sizeof(Material) == 56);
SDL_COMPILE_TIME_ASSERT(corner_size, sizeof(Corner) == 20);
typedef struct {
	bool read, failed;
	bool given; /* the GPU has it, or some of it: only what drawing needs is still here */
	int parts, materials, pictures, corners, indices, draws;
	Part part[MAX_PARTS];
	Material material[MAX_MATERIALS];
	Draw draw[MAX_DRAWS];
	unsigned char* block; /* the unpacked file */
	const Corner* corner;
	const Uint16* index;
	SDL_Surface* picture[MAX_PICTURES]; /* (gone once the GPU has them) */
	int lid, disc, power, light, cart, open, flap; /* the parts that move, or -1 */
	float lightTop[3];                  /* the power light's middle, at its top */
} Model;
static Model models[CON_COUNT];
static SDL_mutex* readLock;

static Uint32 u32(const unsigned char* p) {
	return p[0] | p[1] << 8 | p[2] << 16 | (Uint32) p[3] << 24;
}

static bool read_model(Model* m, const unsigned char* b, const unsigned char* end) {
	if (end - b < 16 || memcmp(b, "RDSCON1", 8)) return false;
	uLongf size = u32(b + 12);
	Uint32 packed = u32(b + 8);
	if (packed > (size_t) (end - b) - 16 || !(m->block = malloc(size))) return false;
	if (uncompress(m->block, &size, b + 16, packed) != Z_OK || size != u32(b + 12) || size < 24) return false;
	const unsigned char* p = m->block;
	m->parts = (int) u32(p), m->materials = (int) u32(p + 4), m->pictures = (int) u32(p + 8), m->corners = (int) u32(p + 12), m->indices = (int) u32(p + 16),
	m->draws = (int) u32(p + 20);
	if (m->parts > MAX_PARTS || m->materials > MAX_MATERIALS || m->pictures > MAX_PICTURES || m->draws > MAX_DRAWS || m->corners > 65535) return false;
	if (size != 24 + m->parts * sizeof(Part) + m->materials * sizeof(Material) + m->draws * sizeof(Draw) + m->corners * sizeof(Corner) + m->indices * sizeof(Uint16)) return false;
	p += 24;
	memcpy(m->part, p, m->parts * sizeof(Part)), p += m->parts * sizeof(Part);
	memcpy(m->material, p, m->materials * sizeof(Material)), p += m->materials * sizeof(Material);
	memcpy(m->draw, p, m->draws * sizeof(Draw)), p += m->draws * sizeof(Draw);
	m->corner = (const Corner*) p, p += m->corners * sizeof(Corner);
	m->index = (const Uint16*) p;
	m->lid = m->disc = m->power = m->light = m->cart = m->open = m->flap = -1;
	for (int i = 0; i < m->parts; ++i) {
		const char* n = m->part[i].name;
		if (!strcmp(n, "lid")) m->lid = i;
		if (!strcmp(n, "disc-spin")) m->disc = i;
		if (!strcmp(n, "power")) m->power = i;
		if (!strcmp(n, "light")) m->light = i;
		if (!strcmp(n, "cartridge")) m->cart = i;
		if (!strcmp(n, "open")) m->open = i;
		if (!strcmp(n, "flap")) m->flap = i;
	}
	/* where the light is: the middle of its corners, at the top */
	float lo[3] = { 9, 9, 9 }, hi[3] = { -9, -9, -9 };
	for (int i = 0; i < m->draws; ++i) {
		if ((int) m->draw[i].part != m->light) continue;
		for (Uint32 k = 0; k < m->draw[i].count; ++k)
			for (int c = 0; c < 3; ++c) {
				float v = m->corner[m->index[m->draw[i].first + k]].pos[c] / 32767.f * 2 + m->part[m->light].pivot[c];
				lo[c] = SDL_min(lo[c], v), hi[c] = SDL_max(hi[c], v);
			}
	}
	for (int c = 0; c < 3; ++c) m->lightTop[c] = (lo[c] + hi[c]) / 2;
	bool front = false; /* (the Xbox's core, on its front) */
	for (int i = 0; i < m->materials; ++i) front |= m->material[i].kind == K_CORE;
	if (front) m->lightTop[2] = hi[2];
	else if (m->disc >= 0) m->lightTop[1] = hi[1] - 0.01f;
	const unsigned char* q = b + 16 + packed;
	for (int i = 0; i < m->pictures; ++i) {
		if (end - q < 4 || u32(q) > (size_t) (end - q) - 4) return false;
		if (!(m->picture[i] = image_load_mem(q + 4, u32(q)))) return false;
		q += 4 + u32(q);
	}
	return true;
}

static void free_model(Model* m) {
	free(m->block);
	for (int i = 0; i < MAX_PICTURES; ++i) SDL_FreeSurface(m->picture[i]);
	memset(m, 0, sizeof *m);
}

/* ---- the game's picture ---- */
static SDL_Surface *faceWant, *foldWant;
static bool pictureNew = true;
void con3d_picture(const SDL_Surface* face, const SDL_Surface* fold) {
	SDL_FreeSurface(faceWant), SDL_FreeSurface(foldWant);
	faceWant = face ? SDL_ConvertSurfaceFormat((SDL_Surface*) face, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
	foldWant = fold ? SDL_ConvertSurfaceFormat((SDL_Surface*) fold, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
	pictureNew = true;
}

/* ---- the GPU's side ---- */
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#define GL_RGBA8_ 0x8058
#define GL_DEPTH24_ 0x81A6
#define GL_MAX_SAMPLES_ 0x8D57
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
	F(void, glUniform1f, (GLint, GLfloat)) \
	F(void, glUniform3fv, (GLint, GLsizei, const GLfloat*)) \
	F(void, glUniform4fv, (GLint, GLsizei, const GLfloat*)) \
	F(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*)) \
	F(void, glGetIntegerv, (GLenum, GLint*)) \
	F(void, glGetFloatv, (GLenum, GLfloat*)) \
	F(GLboolean, glIsEnabled, (GLenum)) \
	F(void, glEnable, (GLenum)) \
	F(void, glDisable, (GLenum)) \
	F(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
	F(void, glScissor, (GLint, GLint, GLsizei, GLsizei)) \
	F(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
	F(void, glClear, (GLbitfield)) \
	F(void, glDepthMask, (GLboolean)) \
	F(void, glDepthFunc, (GLenum)) \
	F(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
	F(void, glGenBuffers, (GLsizei, GLuint*)) \
	F(void, glDeleteBuffers, (GLsizei, const GLuint*)) \
	F(void, glBindBuffer, (GLenum, GLuint)) \
	F(void, glBufferData, (GLenum, GLsizeiptr, const void*, GLenum)) \
	F(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
	F(void, glEnableVertexAttribArray, (GLuint)) \
	F(void, glDisableVertexAttribArray, (GLuint)) \
	F(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
	F(void, glDrawElements, (GLenum, GLsizei, GLenum, const void*)) \
	F(void, glActiveTexture, (GLenum)) \
	F(void, glGenTextures, (GLsizei, GLuint*)) \
	F(void, glDeleteTextures, (GLsizei, const GLuint*)) \
	F(void, glBindTexture, (GLenum, GLuint)) \
	F(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
	F(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
	F(void, glTexParameteri, (GLenum, GLenum, GLint)) \
	F(void, glGenerateMipmap, (GLenum)) \
	F(void, glGenFramebuffers, (GLsizei, GLuint*)) \
	F(void, glDeleteFramebuffers, (GLsizei, const GLuint*)) \
	F(void, glBindFramebuffer, (GLenum, GLuint)) \
	F(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
	F(GLenum, glCheckFramebufferStatus, (GLenum)) \
	F(void, glGenRenderbuffers, (GLsizei, GLuint*)) \
	F(void, glDeleteRenderbuffers, (GLsizei, const GLuint*)) \
	F(void, glBindRenderbuffer, (GLenum, GLuint)) \
	F(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) \
	F(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
	F(const GLubyte*, glGetString, (GLenum))
#define F(ret, name, args) ret(GL_APIENTRY* name) args;
static struct {
	GL_FUNCS(F)
	/* (OpenGL ES 3's, where the context has them: smooth edges for little) */
	void(GL_APIENTRY* glRenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
	void(GL_APIENTRY* glBlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
} gl;
#undef F

/* the attribute slots: SDL's renderer has 0 to 2 */
enum { A_POS = 4, A_NORMAL = 5, A_TANGENT = 6, A_UV = 7 };
/* the texture units: SDL has 0, and remembers what's bound there */
enum { U_BASE = 1, U_ORM, U_NORMAL, U_ROOM, U_SHADOW, U_LAST };

#define SHADOW 2048
#define SHADOW_NEAR 0.5f
#define SHADOW_FAR 7.5f
typedef struct {
	GLuint id;
	GLint view, model, eye, lightView, color, surface, surface2, emit, glow, glowAt, exposure, has, soft, roomSize, lamp, slot, uvWide, rooms, soften;
} Program;
static struct {
	SDL_Renderer* ren;
	bool ready, unusable;
	Program shade, depth, flat, show;
	GLuint room, loft, white, shadowTex, shadowFb, shadowRb;
	int roomW, roomH, roomN;
	GLuint sceneTex, sceneFb, sceneRb, msFb, msColor, msDepth;
	int w, h, samples;
	GLuint buf[CON_COUNT][2], pic[CON_COUNT][MAX_PICTURES];
	bool up[CON_COUNT], warm[CON_COUNT];
	int sent[CON_COUNT]; /* how many of its pictures the GPU has so far, */
	int part[CON_COUNT]; /* and how many parts of the next one */
	GLuint face, fold, quad;
} g;
static double lastMs;

/* the Xbox's room, larger, its chrome shows it (make_consoles.py's loft): all eight of its
 * pictures one size, a row of them on the GPU. Slow, so where the console is read */
#define LOFT_W 512
#define LOFT_H 256
#define LOFT_N 8
static unsigned char* loftPx; /* (gone once the GPU has it) */
static void read_loft(void) {
	const unsigned char* f = con3dLoft;
	size_t all = 0;
	for (int k = 0; k < LOFT_N; ++k) all += (size_t) LOFT_W * LOFT_H * 4 >> (k < 2 ? 0 : k == 2 ? 2 : 4);
	uLongf size = all;
	unsigned char* b = malloc(all);
	unsigned char* o = malloc((size_t) LOFT_W * LOFT_H * LOFT_N * 4);
	if (b && o && !memcmp(f, "RDSLIT2", 8) && u32(f + 8) == LOFT_W && u32(f + 12) == LOFT_H && u32(f + 16) == LOFT_N && uncompress(b, &size, f + 24, u32(f + 20)) == Z_OK && size == all) {
		const unsigned char* q = b;
		for (int k = 0; k < LOFT_N; ++k) {
			int by = k < 2 ? 1 : k == 2 ? 2 : 4, w = LOFT_W / by, h = LOFT_H / by;
			unsigned char* to = o + (size_t) k * LOFT_W * LOFT_H * 4;
			float* small = malloc((size_t) w * h * 3 * sizeof(float));
			if (!small) break;
			for (int y = 0; y < h; ++y) {
				unsigned char v[4] = { 0 };
				for (int x = 0; x < w; ++x) {
					for (int c = 0; c < 4; ++c) v[c] = (unsigned char) (v[c] + q[((size_t) c * h + y) * w + x]);
					if (by == 1) memcpy(to + ((size_t) y * w + x) * 4, v, 4);
					for (int c = 0; c < 3; ++c) small[((size_t) y * w + x) * 3 + c] = (float) v[c] * v[3];
				}
			}
			q += (size_t) w * h * 4;
			/* (a smaller one up to size, smoothly, round the seam too) */
			for (int y = 0; by > 1 && y < LOFT_H; ++y) {
				float fy = SDL_clamp((y + 0.5f) / by - 0.5f, 0, (float) (h - 1));
				int y0 = (int) fy, y1 = SDL_min(y0 + 1, h - 1);
				for (int x = 0; x < LOFT_W; ++x) {
					float fx = (x + 0.5f) / by - 0.5f + w, rgb[3], most = 1;
					int x0 = (int) fx, x1 = (x0 + 1) % w;
					float ty = fy - y0, tx = fx - x0;
					x0 %= w;
					for (int c = 0; c < 3; ++c) {
						float up = small[(y0 * w + x0) * 3 + c] * (1 - tx) + small[(y0 * w + x1) * 3 + c] * tx, low = small[(y1 * w + x0) * 3 + c] * (1 - tx) + small[(y1 * w + x1) * 3 + c] * tx;
						rgb[c] = up * (1 - ty) + low * ty, most = SDL_max(most, rgb[c]);
					}
					float m = SDL_clamp(ceilf(most / 255 / 8) * 8, 8, 255);
					unsigned char* d = to + ((size_t) y * LOFT_W + x) * 4;
					for (int c = 0; c < 3; ++c) d[c] = (unsigned char) SDL_min(255, rgb[c] / m + 0.5f);
					d[3] = (unsigned char) m;
				}
			}
			free(small);
		}
		loftPx = o, o = NULL;
	} else {
		fprintf(stderr, "console: the Xbox's room couldn't be read\n");
	}
	free(b), free(o);
}

void con3d_read(int kind) {
	static const unsigned char* const file[CON_COUNT][2] = { { con3dDreamcast, con3dDreamcastEnd }, { con3dPlaystation, con3dPlaystationEnd }, { con3dSnesUs, con3dSnesUsEnd }, { con3dXbox, con3dXboxEnd }, { con3dVmu, con3dVmuEnd } };
	if (kind < 0 || kind >= CON_COUNT) return;
	if (!readLock) readLock = SDL_CreateMutex();
	SDL_LockMutex(readLock);
	Model* m = &models[kind];
	if (m->given && !g.up[kind] && !g.sent[kind]) free_model(m); /* (given to a context that's gone) */
	if (!m->read && !m->failed) {
		Uint64 t = SDL_GetPerformanceCounter();
		if (kind == CON_XBOX && !loftPx && !g.loft) read_loft();
		if (read_model(m, file[kind][0], file[kind][1])) {
			m->read = true;
			fprintf(stderr, "console: %d read, %d triangles, in %.0f ms\n", kind, m->indices / 3, (double) (SDL_GetPerformanceCounter() - t) * 1000. / (double) SDL_GetPerformanceFrequency());
		} else {
			free_model(m);
			m->failed = true;
			fprintf(stderr, "console: %d couldn't be read\n", kind);
		}
	}
	SDL_UnlockMutex(readLock);
}

static bool load_gl(void) {
	bool ok = true;
#define F(ret, name, args) ok &= (*(void**) &gl.name = SDL_GL_GetProcAddress(#name)) != NULL;
	GL_FUNCS(F)
#undef F
	return ok;
}

static const char vertexShade[] =
    "attribute vec3 aPos; attribute vec3 aNormal; attribute vec4 aTangent; attribute vec2 aUv;\n"
    "uniform mat4 uView, uModel, uLightView; uniform float uUvWide;\n"
    "varying highp vec3 vAt; varying highp vec3 vN; varying highp vec4 vT; varying highp vec2 vUv; varying highp vec4 vL;\n"
    "void main() {\n"
    "  vec4 at = uModel * vec4(aPos * 2.0, 1.0);\n"
    "  vAt = at.xyz; vN = mat3(uModel) * aNormal; vT = vec4(mat3(uModel) * aTangent.xyz, aTangent.w); vUv = aUv * uUvWide;\n"
    "  vL = uLightView * at; gl_Position = uView * at;\n"
    "}\n";

static const char fragmentShade[] =
    "#ifdef GL_OES_standard_derivatives\n#extension GL_OES_standard_derivatives : enable\n#endif\n"
    "precision highp float; precision highp int;\n"
    "varying vec3 vAt; varying vec3 vN; varying vec4 vT; varying vec2 vUv; varying vec4 vL;\n"
    "uniform sampler2D uBase, uOrm, uNormal, uRoom, uShadow;\n"
    "uniform vec3 uEye, uEmit, uGlow, uGlowAt; uniform vec4 uColor, uSurface, uSurface2; uniform float uExposure, uSlot; uniform vec4 uHas, uLamp;\n"
    "uniform vec4 uRoomSize;\n" /* one room's rows, the picture's, how bright, rooms for each 1 of roughness */
    "uniform float uRooms, uSoft;\n" /* the last of them; the glow's least roughness */
    "const float PI = 3.14159265;\n"
    "vec3 linear(vec3 c) { return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, step(c, vec3(0.04045))); }\n"
    "vec3 srgb(vec3 c) { return mix(1.055 * pow(max(c, 0.0), vec3(1.0 / 2.4)) - 0.055, c * 12.92, step(c, vec3(0.0031308))); }\n"
    /* (three.js's ACES filmic curve) */
    "vec3 film(vec3 c) {\n"
    "  c *= uExposure / 0.6;\n"
    "  c = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777) * c;\n"
    "  c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);\n"
    "  return clamp(mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602) * c, 0.0, 1.0);\n"
    "}\n"
    "vec3 roomAt(vec2 uv, float level) {\n"
    "  vec4 c = texture2D(uRoom, vec2(uv.x, (level * uRoomSize.x + clamp(uv.y * uRoomSize.x, 0.5, uRoomSize.x - 0.5)) / uRoomSize.y));\n"
    "  return c.rgb * c.a * 16.0;\n"
    "}\n"
    "vec3 room(vec3 d, float rough) {\n"
    "  vec2 uv = vec2(atan(d.x, -d.z) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI);\n"
    "  float l = min(rough * uRoomSize.w, uRooms), f = floor(l);\n"
    "  return mix(roomAt(uv, f), roomAt(uv, min(f + 1.0, uRooms)), l - f) * uRoomSize.z;\n"
    "}\n"
    "vec2 dfg(float nv, float rough) {\n"
    "  vec4 r = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);\n"
    "  float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;\n"
    "  return vec2(-1.04, 1.04) * a + r.zw;\n"
    "}\n"
    "float shine(vec3 n, vec3 l, vec3 v, float rough) {\n" /* D x V, GGX */
    "  vec3 h = normalize(l + v); float a = rough * rough, a2 = a * a;\n"
    "  float nl = clamp(dot(n, l), 0.0, 1.0), nv = clamp(dot(n, v), 0.0, 1.0), nh = clamp(dot(n, h), 0.0, 1.0);\n"
    "  float gv = nl * sqrt(a2 + (1.0 - a2) * nv * nv), gl = nv * sqrt(a2 + (1.0 - a2) * nl * nl);\n"
    "  float d = nh * nh * (a2 - 1.0) + 1.0;\n"
    "  return 0.5 / max(gv + gl, 1e-6) * a2 / (PI * d * d);\n"
    "}\n"
    "vec3 schlick(vec3 f0, float f90, vec3 l, vec3 v) {\n"
    "  float x = exp2((-5.55473 * clamp(dot(v, normalize(l + v)), 0.0, 1.0) - 6.98316) * clamp(dot(v, normalize(l + v)), 0.0, 1.0));\n"
    "  return f0 * (1.0 - x) + f90 * x;\n"
    "}\n"
    "float depthAt(vec2 uv) { return dot(texture2D(uShadow, uv), vec4(1.0, 1.0 / 255.0, 1.0 / 65025.0, 1.0 / 16581375.0)); }\n"
    "float lit(vec3 n, vec3 l) {\n" /* 0 in the shadow */
    "  vec3 p = vL.xyz / vL.w * 0.5 + 0.5;\n"
    "  if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0) return 1.0;\n"
    "  float z = p.z - 0.0009 - 0.0016 * (1.0 - clamp(dot(n, l), 0.0, 1.0)), s = 0.0, t = 1.0 / 2048.0;\n"
    "  vec2 at = p.xy / t - 0.5, f = fract(at); at = (floor(at) + 0.5) * t;\n"
    "  for (int y = -1; y <= 2; ++y) for (int x = -1; x <= 2; ++x) {\n"
    "    float wx = x == -1 ? 1.0 - f.x : x == 2 ? f.x : 1.0, wy = y == -1 ? 1.0 - f.y : y == 2 ? f.y : 1.0;\n"
    "    s += wx * wy * step(z, depthAt(at + vec2(float(x), float(y)) * t));\n"
    "  }\n"
    "  return s / 9.0;\n"
    "}\n"
    "void main() {\n"
    "  vec4 base = uColor;\n"
    "  if (uHas.x > 0.5) { vec4 c = texture2D(uBase, vUv); base *= vec4(linear(c.rgb), c.a); }\n"
    "  base.a *= step(uSlot, vAt.y);\n" /* (see-through, not discarded: that would cost every console the GPU's early depth test) */
    "  float rough = uSurface.x, metal = uSurface.y, shade = 1.0;\n"
    "  if (uHas.y > 0.5) { vec3 o = texture2D(uOrm, vUv).rgb; rough *= o.g; metal *= o.b; shade = (o.r - 1.0) * uSurface2.y + 1.0; }\n"
    "  vec3 v = normalize(uEye - vAt), n0 = normalize(vN); if (!gl_FrontFacing) n0 = -n0; vec3 n = n0;\n"
    "  if (uHas.z > 0.0) {\n"
    "    vec3 m = texture2D(uNormal, vUv).rgb * 2.0 - 1.0; m.xy *= uHas.z; vec3 t = normalize(vT.xyz), b = cross(normalize(vN), t) * sign(vT.w); if (!gl_FrontFacing) { t = -t; b = -b; }\n"
    "    n = normalize(t * m.x + b * m.y + n0 * m.z);\n"
    "  }\n"
    "#ifdef GL_OES_standard_derivatives\n"
    "  vec3 dn = max(abs(dFdx(n0)), abs(dFdy(n0))); float more = max(max(dn.x, dn.y), dn.z);\n"
    "#else\n"
    "  float more = 0.0;\n"
    "#endif\n"
    "  rough = min(max(rough, 0.0525) + more, 1.0);\n"
    "  vec3 diffuse = base.rgb * (1.0 - metal), f0 = mix(vec3(0.04) * uSurface2.x, base.rgb, metal); float f90 = mix(uSurface2.x, 1.0, metal);\n"
    "  float coat = uSurface.z, coatRough = min(max(uSurface.w, 0.0525) + more, 1.0);\n"
    "  vec3 dif = vec3(0.0), spec = vec3(0.0), top = vec3(0.0);\n"
    /* the lamp above, and the glow's own */
    "  vec3 l = normalize(uLamp.xyz); float nl = clamp(dot(n, l), 0.0, 1.0); vec3 e = vec3(uLamp.w * nl * lit(n0, l));\n"
    "  dif += e * diffuse / PI; spec += e * schlick(f0, f90, l, v) * shine(n, l, v, rough);\n"
    "  if (coat > 0.0) top += vec3(uLamp.w * clamp(dot(n0, l), 0.0, 1.0)) * schlick(vec3(0.04), 1.0, l, v) * shine(n0, l, v, coatRough);\n"
    "  vec3 to = uGlowAt - vAt; float far = length(to); l = to / max(far, 1e-4);\n"
    "  float fall = clamp(1.0 - pow(far / 3.0, 4.0), 0.0, 1.0); fall *= fall / max(far * far, 0.01);\n"
    "  e = uGlow * fall * clamp(dot(n, l), 0.0, 1.0);\n"
    "  dif += e * diffuse / PI; spec += e * schlick(f0, f90, l, v) * shine(n, l, v, max(rough, uSoft));\n" /* (never a hard spot of it: the owner's clip had one on the PlayStation's lid) */
    /* the room */
    "  float nv = clamp(dot(n, v), 0.0, 1.0); vec3 round = room(n, 1.0);\n"
    "  vec2 ab = dfg(nv, rough); vec3 one = f0 * ab.x + f90 * ab.y; float ess = ab.x + ab.y; vec3 avg = f0 + (1.0 - f0) * 0.047619;\n"
    "  vec3 many = one * avg / (1.0 - (1.0 - ess) * avg) * (1.0 - ess), all = one + many;\n"
    "  vec3 r = normalize(mix(reflect(-v, n), n, rough * rough));\n"
    "  float so = clamp(pow(nv + shade, exp2(-16.0 * rough - 1.0)) - 1.0 + shade, 0.0, 1.0);\n"
    "  dif += diffuse * (1.0 - max(max(all.r, all.g), all.b)) * round * shade;\n"
    "  spec += (room(r, rough) * one + many * round) * so;\n"
    "  vec3 c = dif + spec + (uHas.w > 0.5 ? linear(texture2D(uNormal, vUv).rgb) * uEmit : uEmit);\n"
    "  if (coat > 0.0) {\n"
    "    float cv = clamp(dot(n0, v), 0.0, 1.0); vec2 cd = dfg(cv, coatRough); float cf = 0.04 * cd.x + cd.y;\n"
    "    top += room(normalize(mix(reflect(-v, n0), n0, coatRough * coatRough)), coatRough) * cf;\n"
    "    float fc = 0.04 + 0.96 * pow(1.0 - cv, 5.0); c = c * (1.0 - coat * fc) + top * coat;\n"
    "  }\n"
    /* a clear plastic window over a screen (the VMU's, #207): a little domed, a slanted light in it
     * that slides as it's turned, wide and a thin one beside it */
    "  if (uSurface2.z > 0.0) {\n"
    "    vec3 t = normalize(vT.xyz), w = normalize(n0 + (t * (vUv.x - 0.5) + cross(n0, t) * (0.5 - vUv.y)) * 0.14), m = reflect(-v, w);\n"
    "    float q = mod(atan(m.x, m.z) + m.y * 0.75 + 0.89, 1.1) - 0.55;\n"
    "    float wide = smoothstep(-0.13, -0.10, q) * (1.0 - smoothstep(0.03, 0.06, q)), thin = smoothstep(0.085, 0.10, q) * (1.0 - smoothstep(0.125, 0.14, q));\n"
    "    float edge = pow(1.0 - clamp(dot(w, v), 0.0, 1.0), 3.0);\n"
    "    c += uSurface2.z * (wide * (0.55 + 0.45 * vUv.y) + thin * 0.6 + edge * 2.0);\n"
    "  }\n"
    "  gl_FragColor = vec4(srgb(film(c)) * base.a, base.a);\n"
    "}\n";

static const char vertexDepth[] =
    "attribute vec3 aPos; uniform mat4 uView, uModel; varying highp float vZ;\n"
    "void main() { vec4 at = uModel * vec4(aPos * 2.0, 1.0); gl_Position = uView * at; vZ = gl_Position.z * 0.5 + 0.5; }\n";
static const char fragmentDepth[] =
    "precision highp float; varying float vZ;\n"
    "void main() { vec4 c = fract(clamp(vZ, 0.0, 0.99999) * vec4(1.0, 255.0, 65025.0, 16581375.0)); gl_FragColor = c - vec4(c.yzw / 255.0, 0.0); }\n";

/* a soft round light: on the ground, and round the power light */
static const char vertexFlat[] =
    "attribute vec3 aPos; attribute vec2 aUv; uniform mat4 uView; varying highp vec2 vUv; void main() { vUv = aUv; gl_Position = uView * vec4(aPos, 1.0); }\n";
static const char fragmentFlat[] =
    "precision highp float; varying vec2 vUv; uniform vec4 uColor; uniform float uExposure;\n"
    "vec3 srgb(vec3 c) { return mix(1.055 * pow(max(c, 0.0), vec3(1.0 / 2.4)) - 0.055, c * 12.92, step(c, vec3(0.0031308))); }\n"
    "vec3 film(vec3 c) {\n"
    "  c *= uExposure / 0.6;\n"
    "  c = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777) * c;\n"
    "  c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);\n"
    "  return clamp(mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602) * c, 0.0, 1.0);\n"
    "}\n"
    "void main() {\n"
    "  float d = length(vUv);\n"
    "  float a = d >= 1.0 ? 0.0 : d < 0.45 ? mix(0.5, 0.16, d / 0.45) : mix(0.16, 0.0, (d - 0.45) / 0.55);\n"
    "  gl_FragColor = vec4(srgb(film(uColor.rgb)) * a * uColor.a, 0.0);\n"
    "}\n";

/* the finished picture onto the screen, with a little noise in it: dark steps don't show */
static const char vertexShow[] = "attribute vec3 aPos; varying highp vec2 vUv; void main() { vUv = aPos.xy * 0.5 + 0.5; gl_Position = vec4(aPos.xy, 0.0, 1.0); }\n";
static const char fragmentShow[] =
    "precision highp float; varying vec2 vUv; uniform sampler2D uBase; uniform vec4 uColor, uSurface;\n" /* (x: how much of it; y: and of what it covers; uSurface: the cut) */
    "void main() {\n"
    "  if (vUv.x < mix(uSurface.y, uSurface.x, vUv.y)) discard;\n"
    "  vec4 at = texture2D(uBase, vUv); vec3 c = at.rgb * uColor.x;\n"
    "  float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;\n"
    "  gl_FragColor = vec4(c + step(0.002, c) * n * 1.6 / 255.0, at.a * uColor.y);\n"
    "}\n";

static GLuint compile(GLenum type, const char* src, const char* what) {
	GLuint id = gl.glCreateShader(type);
	gl.glShaderSource(id, 1, &src, NULL);
	gl.glCompileShader(id);
	GLint ok = 0;
	gl.glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
	if (ok) return id;
	char log[600] = "";
	gl.glGetShaderInfoLog(id, sizeof log, NULL, log);
	fprintf(stderr, "console: its %s shader didn't compile: %s\n", what, log);
	gl.glDeleteShader(id);
	return 0;
}

static bool program(Program* p, const char* vs, const char* fs, const char* what) {
	GLuint v = compile(GL_VERTEX_SHADER, vs, what), f = v ? compile(GL_FRAGMENT_SHADER, fs, what) : 0;
	if (!f) return false;
	p->id = gl.glCreateProgram();
	gl.glAttachShader(p->id, v), gl.glAttachShader(p->id, f);
	gl.glBindAttribLocation(p->id, A_POS, "aPos"), gl.glBindAttribLocation(p->id, A_NORMAL, "aNormal");
	gl.glBindAttribLocation(p->id, A_TANGENT, "aTangent"), gl.glBindAttribLocation(p->id, A_UV, "aUv");
	gl.glLinkProgram(p->id);
	gl.glDeleteShader(v), gl.glDeleteShader(f);
	GLint ok = 0;
	gl.glGetProgramiv(p->id, GL_LINK_STATUS, &ok);
	if (!ok) {
		char log[600] = "";
		gl.glGetProgramInfoLog(p->id, sizeof log, NULL, log);
		fprintf(stderr, "console: its %s shader didn't link: %s\n", what, log);
		return false;
	}
#define AT(field, name) p->field = gl.glGetUniformLocation(p->id, name)
	AT(view, "uView"), AT(model, "uModel"), AT(eye, "uEye"), AT(lightView, "uLightView"), AT(color, "uColor"), AT(surface, "uSurface"), AT(surface2, "uSurface2");
	AT(emit, "uEmit"), AT(glow, "uGlow"), AT(glowAt, "uGlowAt"), AT(exposure, "uExposure"), AT(has, "uHas");
	AT(roomSize, "uRoomSize"), AT(lamp, "uLamp"), AT(slot, "uSlot"), AT(uvWide, "uUvWide"), AT(rooms, "uRooms"), AT(soften, "uSoft");
#undef AT
	gl.glUseProgram(p->id);
	static const struct { const char* name; int unit; } unit[] = { { "uBase", U_BASE }, { "uOrm", U_ORM }, { "uNormal", U_NORMAL }, { "uRoom", U_ROOM }, { "uShadow", U_SHADOW } };
	for (int i = 0; i < 5; ++i) {
		GLint at = gl.glGetUniformLocation(p->id, unit[i].name);
		if (at >= 0) gl.glUniform1i(at, unit[i].unit);
	}
	return true;
}

static GLuint texture(int unit, int w, int h, const void* px, bool mips, bool repeat) {
	GLuint id = 0;
	gl.glActiveTexture((GLenum) (GL_TEXTURE0 + unit));
	gl.glGenTextures(1, &id);
	gl.glBindTexture(GL_TEXTURE_2D, id);
	gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
	gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
	gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	if (mips) gl.glGenerateMipmap(GL_TEXTURE_2D);
	return id;
}

static GLuint surface_texture(int unit, SDL_Surface* s, bool mips, bool repeat) {
	SDL_Surface* c = s->format->format == SDL_PIXELFORMAT_RGBA32 && s->pitch == s->w * 4 ? s : SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
	if (!c) return 0;
	GLuint id = texture(unit, c->w, c->h, c->pixels, mips, repeat);
	if (c != s) SDL_FreeSurface(c);
	return id;
}

static void bind(int unit, GLuint id);
static bool make(SDL_Renderer* ren) {
	if (g.ren != ren) memset(&g, 0, sizeof g), g.ren = ren, pictureNew = true;
	if (g.ready || g.unusable) return g.ready;
	g.unusable = true;
	if (!load_gl()) return fprintf(stderr, "console: not drawn: OpenGL ES functions missing\n"), false;
	if (!program(&g.shade, vertexShade, fragmentShade, "plastic") || !program(&g.depth, vertexDepth, fragmentDepth, "shadow") ||
	    !program(&g.flat, vertexFlat, fragmentFlat, "glow") || !program(&g.show, vertexShow, fragmentShow, "last"))
		return false;
	const unsigned char* r = con3dRoom;
	if (memcmp(r, "RDSLIT1", 8)) return false;
	g.roomW = (int) u32(r + 8), g.roomH = (int) u32(r + 12), g.roomN = (int) u32(r + 16);
	/* (its width repeats, so both sizes are a power of two: 64 x 256, the last of it empty) */
	unsigned char* px = calloc((size_t) g.roomW * 256, 4);
	if (!px || g.roomW != 64 || g.roomH != 32 || g.roomN != 6) return free(px), false;
	memcpy(px, r + 20, (size_t) g.roomW * g.roomH * g.roomN * 4);
	g.room = texture(U_ROOM, g.roomW, 256, px, false, true);
	free(px);
	static const unsigned char white[4] = { 255, 255, 255, 255 };
	g.white = texture(U_BASE, 1, 1, white, false, false);
	g.shadowTex = texture(U_SHADOW, SHADOW, SHADOW, NULL, false, false);
	gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	gl.glGenFramebuffers(1, &g.shadowFb), gl.glGenRenderbuffers(1, &g.shadowRb);
	gl.glBindRenderbuffer(GL_RENDERBUFFER, g.shadowRb);
	gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, SHADOW, SHADOW);
	gl.glBindFramebuffer(GL_FRAMEBUFFER, g.shadowFb);
	gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.shadowTex, 0);
	gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g.shadowRb);
	if (gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return fprintf(stderr, "console: not drawn: no room for its shadow\n"), false;
	gl.glGenBuffers(1, &g.quad);
	g.unusable = false, g.ready = true;
	return true;
}

/* the picture it's drawn in, before the screen: with smooth edges where the
 * context is OpenGL ES 3, else twice as large */
static bool scene(int w, int h) {
	if (g.sceneTex && g.w == w && g.h == h) return true;
	if (g.sceneTex) {
		gl.glDeleteTextures(1, &g.sceneTex), gl.glDeleteFramebuffers(1, &g.sceneFb);
		if (g.sceneRb) gl.glDeleteRenderbuffers(1, &g.sceneRb);
		if (g.msFb) gl.glDeleteFramebuffers(1, &g.msFb), gl.glDeleteRenderbuffers(1, &g.msColor), gl.glDeleteRenderbuffers(1, &g.msDepth);
	}
	g.sceneRb = g.msFb = 0, g.samples = 0;
	const char* ver = (const char*) gl.glGetString(GL_VERSION);
	const char* es = ver ? strstr(ver, "OpenGL ES ") : NULL;
	if (es && es[10] >= '3') {
		*(void**) &gl.glRenderbufferStorageMultisample = SDL_GL_GetProcAddress("glRenderbufferStorageMultisample");
		*(void**) &gl.glBlitFramebuffer = SDL_GL_GetProcAddress("glBlitFramebuffer");
		GLint most = 0;
		gl.glGetIntegerv(GL_MAX_SAMPLES_, &most);
		if (gl.glRenderbufferStorageMultisample && gl.glBlitFramebuffer) g.samples = SDL_min(4, most);
	}
	int k = g.samples > 1 ? 1 : 2;
	g.sceneTex = texture(U_BASE, w * k, h * k, NULL, false, false);
	gl.glGenFramebuffers(1, &g.sceneFb);
	gl.glBindFramebuffer(GL_FRAMEBUFFER, g.sceneFb);
	gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.sceneTex, 0);
	if (g.samples > 1) {
		gl.glGenFramebuffers(1, &g.msFb), gl.glGenRenderbuffers(1, &g.msColor), gl.glGenRenderbuffers(1, &g.msDepth);
		gl.glBindRenderbuffer(GL_RENDERBUFFER, g.msColor), gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, g.samples, GL_RGBA8_, w, h);
		gl.glBindRenderbuffer(GL_RENDERBUFFER, g.msDepth), gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, g.samples, GL_DEPTH24_, w, h);
		gl.glBindFramebuffer(GL_FRAMEBUFFER, g.msFb);
		gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g.msColor);
		gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g.msDepth);
	} else {
		gl.glGenRenderbuffers(1, &g.sceneRb);
		gl.glBindRenderbuffer(GL_RENDERBUFFER, g.sceneRb), gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w * k, h * k);
		gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g.sceneRb);
	}
	bool ok = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	g.w = w, g.h = h;
	fprintf(stderr, "console: drawn at %d x %d, %s (%s)\n", w * k, h * k, g.samples > 1 ? "4 samples a pixel" : "twice the size", ver ? ver : "?");
	if (!ok) fprintf(stderr, "console: not drawn: no room for its picture\n"), g.unusable = true, g.ready = false;
	return ok;
}

/* A picture in PICTURE_PARTS strips, then its smaller copies: 20 ms at once on the
 * Duo, longer than a frame. True: all of it is there */
#define PICTURE_PARTS 6
static bool picture_part(GLuint* id, SDL_Surface* s, int part) {
	if (s->format->format != SDL_PIXELFORMAT_RGBA32 || s->pitch != s->w * 4) return *id = surface_texture(U_BASE, s, true, true), true;
	if (!part) *id = texture(U_BASE, s->w, s->h, NULL, false, true);
	bind(U_BASE, *id);
	if (part == PICTURE_PARTS) {
		gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), gl.glGenerateMipmap(GL_TEXTURE_2D);
		return true;
	}
	int y = s->h * part / PICTURE_PARTS, end = s->h * (part + 1) / PICTURE_PARTS;
	gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y, s->w, end - y, GL_RGBA, GL_UNSIGNED_BYTE, (const Uint8*) s->pixels + y * s->pitch);
	return false;
}

/* a part of one of its pictures given to the GPU, or its shape once those are there; true: that was all */
static bool upload_step(int kind) {
	Model* m = &models[kind];
	if (g.up[kind]) return true;
	int i = g.sent[kind];
	if (i < m->pictures) {
		if (!picture_part(&g.pic[kind][i], m->picture[i], g.part[kind]++)) return false;
		g.part[kind] = 0;
		SDL_FreeSurface(m->picture[i]), m->picture[i] = NULL;
		m->given = true;
		++g.sent[kind];
		return false;
	}
	if (kind == CON_XBOX && loftPx) g.loft = texture(U_ROOM, LOFT_W, LOFT_H * LOFT_N, loftPx, false, true), free(loftPx), loftPx = NULL;
	gl.glGenBuffers(2, g.buf[kind]);
	gl.glBindBuffer(GL_ARRAY_BUFFER, g.buf[kind][0]), gl.glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (m->corners * sizeof(Corner)), m->corner, GL_STATIC_DRAW);
	gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.buf[kind][1]), gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (m->indices * sizeof(Uint16)), m->index, GL_STATIC_DRAW);
	return g.up[kind] = true;
}

static bool upload(int kind) {
	if (g.up[kind]) return true;
	con3d_read(kind);
	if (!models[kind].read) return false;
	Uint64 t = SDL_GetPerformanceCounter();
	while (!upload_step(kind)) {
	}
	fprintf(stderr, "console: %d given to the GPU in %.0f ms\n", kind, (double) (SDL_GetPerformanceCounter() - t) * 1000. / (double) SDL_GetPerformanceFrequency());
	return true;
}

/* ---- got ready a little at a time (#269): read on a thread, then a step a frame */
static unsigned wanted;
static SDL_Thread* ahead;
static SDL_atomic_t aheadDone;
static int read_ahead(void* kind) {
	con3d_read((int) (intptr_t) kind);
	SDL_AtomicSet(&aheadDone, 1);
	return 0;
}
static void ahead_end(void) {
	if (ahead) SDL_WaitThread(ahead, NULL), ahead = NULL;
}
/* hurry: as many steps as a part of a frame has room for (nothing is there yet that would stand still) */
static bool ready_step(int kind, bool hurry) {
	if (g.up[kind]) return true;
	if (ahead) {
		if (!SDL_AtomicGet(&aheadDone)) return false;
		ahead_end();
	}
	Model* m = &models[kind];
	if (m->failed) return false;
	if (!m->read || (m->given && !g.sent[kind])) {
		if (!readLock) readLock = SDL_CreateMutex();
		SDL_AtomicSet(&aheadDone, 0);
		ahead = SDL_CreateThread(read_ahead, "console", (void*) (intptr_t) kind);
		if (!ahead) con3d_read(kind);
		return false;
	}
	static double most;
	if (!g.sent[kind] && !g.part[kind]) most = 0;
	Uint64 t = SDL_GetPerformanceCounter();
	bool all = upload_step(kind);
	while (!all && hurry && (double) (SDL_GetPerformanceCounter() - t) < 0.008 * (double) SDL_GetPerformanceFrequency()) all = upload_step(kind);
	most = SDL_max(most, (double) (SDL_GetPerformanceCounter() - t) * 1000. / (double) SDL_GetPerformanceFrequency());
	if (all) fprintf(stderr, "console: %d given to the GPU in steps, %.0f ms the longest\n", kind, most);
	return all;
}
void con3d_want(unsigned kinds) {
	wanted = kinds;
}
bool con3d_ready(int kind) {
	return kind >= 0 && kind < CON_COUNT && g.up[kind];
}

/* ---- matrices, column by column ---- */
typedef struct {
	float m[16];
} Mat;
static Mat mul(Mat a, Mat b) {
	Mat r;
	for (int c = 0; c < 4; ++c)
		for (int i = 0; i < 4; ++i) {
			float v = 0;
			for (int k = 0; k < 4; ++k) v += a.m[k * 4 + i] * b.m[c * 4 + k];
			r.m[c * 4 + i] = v;
		}
	return r;
}
static Mat move(float x, float y, float z) {
	return (Mat) { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1 } };
}
static Mat turn(int axis, float a) {
	Mat r = move(0, 0, 0);
	int i = (axis + 1) % 3, j = (axis + 2) % 3;
	r.m[i * 4 + i] = r.m[j * 4 + j] = cosf(a), r.m[i * 4 + j] = sinf(a), r.m[j * 4 + i] = -sinf(a);
	return r;
}
static Mat scale(float k) {
	return (Mat) { { k, 0, 0, 0, 0, k, 0, 0, 0, 0, k, 0, 0, 0, 0, 1 } };
}
static void norm(float v[3]) {
	float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	for (int i = 0; i < 3; ++i) v[i] /= l > 0 ? l : 1;
}
static void cross(const float a[3], const float b[3], float o[3]) {
	o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0];
}
static Mat look_at(const float eye[3], const float at[3], float right[3], float up[3]) {
	float f[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
	const float y[3] = { 0, 1, 0 };
	norm(f), cross(f, y, right), norm(right), cross(right, f, up);
	Mat r = { { right[0], up[0], -f[0], 0, right[1], up[1], -f[1], 0, right[2], up[2], -f[2], 0, 0, 0, 0, 1 } };
	return mul(r, move(-eye[0], -eye[1], -eye[2]));
}

/* The flap over the Super Nintendo's slot: shut (flat, 0) with no cartridge at it, pushed down and back
 * by one going in, up again as it comes out (a spring's): only where the cartridge is says how far.
 * (Its foot is 0.32 under the flap when it's home; it meets it a little in front of the hinge.) */
#define FLAP_FOOT 0.32f
static float flap_down(const Con3DPose* p) {
	float in = p->cart ? FLAP_FOOT - p->cartUp : 0;
	return in <= 0 ? 0 : SDL_min(atan2f(in, 0.045f) * 1.09f, (float) M_PI / 2);
}
static Mat part_in(const Model* m, int part, const Con3DPose* p) {
	const float* v = m->part[part].pivot;
	float x = v[0], y = v[1] - p->sink, z = v[2];
	if (part == m->lid) return mul(move(x, y, z), turn(0, -p->lid));
	if (part == m->disc)
		return mul(mul(move(x + p->discMove[0], y + p->discMove[1], z + p->discMove[2]), mul(turn(0, p->discTilt), turn(2, p->discTurn))), mul(scale(p->discScale), turn(1, p->discSpin)));
	if (part == m->power) return move(x + p->power[0], y + p->power[1], z + p->power[2]);
	if (part == m->open) {
		/* (the eject lever's bar runs across the top end of it, in front of the cartridge: the front goes down) */
		static const float bar[2] = { 0.1f, 0.12f };
		return mul(mul(move(0, bar[0] - p->sink - p->open, bar[1]), turn(0, p->openTilt)), move(x, v[1] - bar[0], z - bar[1]));
	}
	if (part == m->flap) return mul(move(x, y, z), turn(0, flap_down(p) - (float) M_PI / 2)); /* (it hangs down as it's read) */
	if (part == m->cart) return move(x, y + p->cartUp, z);
	return move(x, y, z);
}
static Mat part_at(const Model* m, int part, const Con3DPose* p) {
	if (p->alone) return mul(mul(move(p->at[0], p->at[1], p->at[2]), mul(turn(1, p->turn), turn(0, p->lean))), mul(scale(p->grow), part == m->disc ? turn(1, p->discSpin) : turn(2, p->roll)));
	Mat at = part_in(m, part, p);
	return p->turn != 0 ? mul(turn(1, p->turn), at) : at;
}
static bool part_shown(const Model* m, int part, const Con3DPose* p) {
	if (p->alone) return part == m->disc || part == m->cart;
	return (part != m->disc || p->disc) && (part != m->cart || p->cart);
}

static void corners_bound(int kind, bool all) {
	gl.glBindBuffer(GL_ARRAY_BUFFER, g.buf[kind][0]), gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.buf[kind][1]);
	gl.glVertexAttribPointer(A_POS, 3, GL_SHORT, GL_TRUE, sizeof(Corner), (void*) 0), gl.glEnableVertexAttribArray(A_POS);
	if (!all) return;
	gl.glVertexAttribPointer(A_NORMAL, 3, GL_BYTE, GL_TRUE, sizeof(Corner), (void*) 8), gl.glEnableVertexAttribArray(A_NORMAL);
	gl.glVertexAttribPointer(A_TANGENT, 4, GL_BYTE, GL_TRUE, sizeof(Corner), (void*) 12), gl.glEnableVertexAttribArray(A_TANGENT);
	gl.glVertexAttribPointer(A_UV, 2, GL_UNSIGNED_SHORT, GL_TRUE, sizeof(Corner), (void*) 16), gl.glEnableVertexAttribArray(A_UV);
}
static void bind(int unit, GLuint id) {
	gl.glActiveTexture((GLenum) (GL_TEXTURE0 + unit)), gl.glBindTexture(GL_TEXTURE_2D, id);
}

/* a soft light of color (its alpha how strong), on four points in the world */
static void soft_light(const Mat* view, const float at[4][3], const float color[3], float strength, float exposure) {
	if (strength <= 0) return;
	static const float uv[4][2] = { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
	float v[4][5];
	for (int i = 0; i < 4; ++i) memcpy(v[i], at[i], 12), memcpy(v[i] + 3, uv[i], 8);
	gl.glBindBuffer(GL_ARRAY_BUFFER, g.quad), gl.glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_DYNAMIC_DRAW);
	gl.glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, 20, (void*) 0), gl.glEnableVertexAttribArray(A_POS);
	gl.glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, 20, (void*) 12), gl.glEnableVertexAttribArray(A_UV);
	gl.glUseProgram(g.flat.id);
	gl.glUniformMatrix4fv(g.flat.view, 1, GL_FALSE, view->m);
	const float c[4] = { color[0], color[1], color[2], strength };
	gl.glUniform4fv(g.flat.color, 1, c), gl.glUniform1f(g.flat.exposure, exposure);
	gl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* the light on the ground, or behind what's alone. (Each the color of its band; purer and brighter
 * than the glow on the console, or it's dark and the Dreamcast's brown: the owner, Dec 27, 2026) */
static const float con3dBelow[CON_COUNT][3] = { { 1.2f, 0.103f, 0 }, { 0.0284f, 0.1529f, 1.f }, { 0.7454f, 0.0052f, 0.0137f }, { 0.0284f, 0.6308f, 0.0144f }, { 1.2f, 0.103f, 0 } };
/* where the ground is, how far its glow reaches and how strong it is; how large the glow round the light */
static const float con3dGround[CON_COUNT][4] = { { -0.7225f, 4.2f, 2.3f, 0.17f }, { -0.215f, 4.2f, 2.3f, 0.17f }, { -0.285f, 4.2f, 2.3f, 0.17f }, { -0.687f, 4.5f, 1, 0.575f }, { -1.05f, 4.2f, 2.3f, 0 } };

/* below it, a disc on its way in isn't seen */
static float slot_at(const Model* m, const Draw* d, const Con3DPose* p) {
	return (int) d->part == m->disc && p->slot > 0 && !p->alone ? p->slot : -99;
}

static void draw_scene(const Con3DPose* p, float aspect) {
	const Model* m = &models[p->kind];
	/* the shadow the lamp above casts */
	bool loft = p->kind == CON_XBOX && !p->alone && g.loft; /* (the Xbox has light of its own: its chrome is what's round it, #277) */
	const float lamp[4] = { loft ? -1.8f : -1.6f, loft ? 2.6f : 3.2f, loft ? 3 : 1.8f, loft ? 1.6f : 1.5f };
	static const float zero[3] = { 0, 0, 0 };
	float right[3], up[3];
	Mat ortho = { { 1 / 1.6f, 0, 0, 0, 0, 1 / 1.6f, 0, 0, 0, 0, -2 / (SHADOW_FAR - SHADOW_NEAR), 0, 0, 0, -(SHADOW_FAR + SHADOW_NEAR) / (SHADOW_FAR - SHADOW_NEAR), 1 } };
	Mat lightView = mul(ortho, look_at(lamp, zero, right, up));
	GLint target = 0, port[4];
	gl.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target), gl.glGetIntegerv(GL_VIEWPORT, port);
	bind(U_SHADOW, g.white); /* (not read while it's drawn) */
	gl.glBindFramebuffer(GL_FRAMEBUFFER, g.shadowFb);
	gl.glViewport(0, 0, SHADOW, SHADOW);
	gl.glDisable(GL_BLEND); /* (what's written is a depth, not a color) */
	gl.glClearColor(1, 1, 1, 1), gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	gl.glUseProgram(g.depth.id);
	gl.glUniformMatrix4fv(g.depth.view, 1, GL_FALSE, lightView.m);
	corners_bound(p->kind, false);
	for (int i = 0; i < m->draws; ++i) {
		const Draw* d = &m->draw[i];
		if (!part_shown(m, (int) d->part, p) || m->material[d->material].kind == K_FOLD) continue;
		Mat at = part_at(m, (int) d->part, p);
		gl.glUniformMatrix4fv(g.depth.model, 1, GL_FALSE, at.m);
		gl.glDrawElements(GL_TRIANGLES, (GLsizei) d->count, GL_UNSIGNED_SHORT, (void*) (size_t) (d->first * 2));
	}
	gl.glEnable(GL_BLEND);
	gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) target);
	gl.glViewport(port[0], port[1], port[2], port[3]);
	bind(U_SHADOW, g.shadowTex), bind(U_ROOM, loft ? g.loft : g.room);

	const float n = 0.5f, f = 20, cot = 1 / tanf(15 * (float) M_PI / 180);
	Mat proj = { { cot / aspect, 0, 0, 0, 0, cot, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0 } };
	Mat view = mul(proj, look_at(p->eye, p->look, right, up));
	gl.glUseProgram(g.shade.id);
	gl.glUniformMatrix4fv(g.shade.view, 1, GL_FALSE, view.m), gl.glUniformMatrix4fv(g.shade.lightView, 1, GL_FALSE, lightView.m);
	gl.glUniform3fv(g.shade.eye, 1, p->eye), gl.glUniform3fv(g.shade.glowAt, 1, p->glowAt), gl.glUniform1f(g.shade.exposure, p->exposure);
	float glow[3];
	for (int c = 0; c < 3; ++c) glow[c] = con3dGlow[p->kind][c] * p->glow;
	gl.glUniform3fv(g.shade.glow, 1, glow);
	gl.glUniform4fv(g.shade.lamp, 1, lamp), gl.glUniform1f(g.shade.uvWide, p->kind == CON_XBOX ? 4 : 2);
	gl.glUniform1f(g.shade.rooms, loft ? 7 : 5), gl.glUniform1f(g.shade.soften, loft ? 0 : 0.32f);
	corners_bound(p->kind, true);
	for (int pass = 0; pass < 2; ++pass) { /* (the label last: its round corners are see-through) */
		for (int i = 0; i < m->draws; ++i) {
			const Draw* d = &m->draw[i];
			const Material* a = &m->material[d->material];
			if (!part_shown(m, (int) d->part, p) || (a->kind == K_PICTURE) != (pass == 1)) continue;
			Mat at = part_at(m, (int) d->part, p);
			gl.glUniformMatrix4fv(g.shade.model, 1, GL_FALSE, at.m);
			float color[4] = { a->color[0], a->color[1], a->color[2], 1 }, emit[3] = { 0, 0, 0 };
			if (a->kind == K_LIGHT)
				for (int c = 0; c < 3; ++c) color[c] *= 1 - 0.97f * p->light, emit[c] = 1.5f * p->light * con3dLight[p->kind][c];
			if (a->kind == K_CORE)
				for (int c = 0; c < 3; ++c) color[c] = 0.6f - 0.3f * SDL_min(1, p->light), emit[c] = 0.03f + 0.95f * p->light;
			/* (a disc alone turns its back: a PlayStation's black, a Dreamcast's a mirror) */
			bool under = p->alone && a->kind == K_PLAIN && (int) d->part == m->disc;
			if (under) memcpy(color, p->kind == CON_PLAYSTATION ? (const float[]) { 0.13f, 0.13f, 0.2f } : (const float[]) { 0.55f, 0.53f, 0.62f }, 12);
			GLuint base = a->base >= 0 ? g.pic[p->kind][a->base] : 0;
			if (a->kind == K_PICTURE) base = g.face;
			if (a->kind == K_FOLD) base = g.fold;
			if (a->kind == K_PICTURE || a->kind == K_FOLD) color[0] = color[1] = color[2] = base ? 1 : 0.45f;
			const float surface[4] = { under ? 0.22f : a->rough, under ? 1 : a->metal, a->coat, a->coatRough }, surface2[4] = { a->specular, a->shade, p->kind == CON_VMU && a->kind == K_PICTURE ? 0.12f : 0, 0 };
			const float has[4] = { base != 0, a->orm >= 0, a->kind == K_CORE || a->normal < 0 ? 0 : a->kind == K_WORN ? 0.25f : 1, a->kind == K_CORE };
			const float room[4] = { loft ? LOFT_H : 32, loft ? LOFT_H * LOFT_N : 256, !loft ? 0.42f : a->kind == K_PICTURE ? 0.3f : 1, loft ? 10 : 5 };
			gl.glUniform4fv(g.shade.roomSize, 1, room), gl.glUniform1f(g.shade.slot, slot_at(m, d, p));
			gl.glUniform4fv(g.shade.color, 1, color), gl.glUniform4fv(g.shade.surface, 1, surface), gl.glUniform4fv(g.shade.surface2, 1, surface2);
			gl.glUniform3fv(g.shade.emit, 1, emit), gl.glUniform4fv(g.shade.has, 1, has);
			bind(U_BASE, base ? base : g.white), bind(U_ORM, a->orm >= 0 ? g.pic[p->kind][a->orm] : g.white), bind(U_NORMAL, a->normal >= 0 ? g.pic[p->kind][a->normal] : g.white);
			gl.glDrawElements(GL_TRIANGLES, (GLsizei) d->count, GL_UNSIGNED_SHORT, (void*) (size_t) (d->first * 2));
		}
	}
	gl.glDisableVertexAttribArray(A_NORMAL), gl.glDisableVertexAttribArray(A_TANGENT);

	if (p->alone) {
		/* the light behind it: wide, and a smaller one on it */
		gl.glDepthMask(GL_FALSE);
		gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
		for (int i = 0; i < 2; ++i) {
			const float k = i ? 0.5f : 1, x = p->back[1] * k, h = p->back[2] * k, y = p->back[0], z = -1.2f;
			const float wall[4][3] = { { -x, y - h, z }, { x, y - h, z }, { -x, y + h, z }, { x, y + h, z } };
			soft_light(&view, wall, con3dBelow[p->kind], p->floor * (i ? 0.7f : 1.6f), p->exposure);
		}
		return;
	}

	/* the glow on the ground, and round the power light */
	const float* under = con3dGround[p->kind];
	gl.glDepthMask(GL_FALSE);
	gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
	const float y = under[0], s = under[1], ground[4][3] = { { -s, y, s }, { s, y, s }, { -s, y, -s }, { s, y, -s } };
	soft_light(&view, ground, con3dBelow[p->kind], p->floor * under[2], p->exposure);
	if (p->behind > 0) {
		/* (upright behind it, facing the camera) */
		float wall[4][3];
		for (int i = 0; i < 4; ++i)
			for (int k = 0; k < 3; ++k) wall[i][k] = (k == 2 ? -1.6f : 0) + (i & 1 ? 3.2f : -3.2f) * right[k] + (i & 2 ? 2.1f : -2.1f) * up[k];
		soft_light(&view, wall, con3dBelow[p->kind], p->behind, p->exposure);
	}
	gl.glDisable(GL_DEPTH_TEST);
	/* (round with the console; one on its front gone as that turns away) */
	const float *l = m->lightTop, sn = sinf(p->turn), cs = cosf(p->turn), c[3] = { l[0] * cs + l[2] * sn, l[1], l[2] * cs - l[0] * sn };
	bool front = p->kind == CON_XBOX || p->kind == CON_SNES_US;
	float out[2] = { p->eye[0] - c[0], p->eye[2] - c[2] }, seen = (sn * out[0] + cs * out[1]) / SDL_max(0.01f, sqrtf(out[0] * out[0] + out[1] * out[1])) * 4;
	float halo = p->halo * (front && p->turn != 0 ? SDL_clamp(seen, 0.f, 1.f) : 1);
	float ring[4][3];
	for (int i = 0; i < 4; ++i)
		for (int k = 0; k < 3; ++k) ring[i][k] = c[k] - (k == 1 ? p->sink : 0) + under[3] * ((i & 1 ? 1.f : -1.f) * right[k] + (i & 2 ? 1.f : -1.f) * up[k]);
	soft_light(&view, ring, p->kind == CON_PLAYSTATION ? con3dLight[p->kind] : con3dGlow[p->kind], halo, p->exposure);
}

bool con3d_can(SDL_Renderer* ren) {
	SDL_RendererInfo ri;
	bool can = ren && SDL_GetRendererInfo(ren, &ri) == 0 && !strcmp(ri.name, "opengles2") && !(g.ren == ren && g.unusable);
	static bool said;
	if (!can && !said) said = true, fprintf(stderr, "console: not drawn: it needs OpenGL ES 2 (this renderer is %s)\n", ren && SDL_GetRendererInfo(ren, &ri) == 0 ? ri.name : "none");
	return can;
}

bool con3d_draw(SDL_Renderer* ren, SDL_Rect dst, const Con3DPose* p) {
	if (p->kind < 0 || p->kind >= CON_COUNT || dst.w < 1 || dst.h < 1 || !con3d_can(ren)) return false;
	Uint64 t0 = SDL_GetPerformanceCounter();
	SDL_RenderFlush(ren);
	/* (its context current: a texture of SDL's own bound and let go) */
	static SDL_Texture* any;
	static SDL_Renderer* anyRen;
	if (anyRen != ren) any = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 1, 1), anyRen = ren;
	if (!any || SDL_GL_BindTexture(any, NULL, NULL) != 0) return false;
	/* SDL's renderer remembers what it last set and doesn't set it again: all
	 * of it is put back (it was never set yet where the functions aren't there) */
	if (!gl.glGetIntegerv && !load_gl()) return SDL_GL_UnbindTexture(any), false;
	GLint prog, abuf, fb, port[4], cut[4], unit, blend[4];
	GLfloat clear[4];
	gl.glGetIntegerv(GL_CURRENT_PROGRAM, &prog), gl.glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &abuf), gl.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
	gl.glGetIntegerv(GL_VIEWPORT, port), gl.glGetIntegerv(GL_SCISSOR_BOX, cut), gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &unit), gl.glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
	gl.glGetIntegerv(GL_BLEND_SRC_RGB, &blend[0]), gl.glGetIntegerv(GL_BLEND_DST_RGB, &blend[1]), gl.glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend[2]), gl.glGetIntegerv(GL_BLEND_DST_ALPHA, &blend[3]);
	GLboolean blends = gl.glIsEnabled(GL_BLEND), cuts = gl.glIsEnabled(GL_SCISSOR_TEST);
	gl.glDisable(GL_SCISSOR_TEST);

	bool made = make(ren), ok = made && (p->wait ? ready_step(p->kind, true) : upload(p->kind)) && scene(dst.w, dst.h);
	if (ok && pictureNew) {
		if (g.face) gl.glDeleteTextures(1, &g.face);
		if (g.fold) gl.glDeleteTextures(1, &g.fold);
		/* (its smaller copies need sizes that are powers of two on ES 2) */
		SDL_Surface* f = faceWant;
		SDL_Surface* sq = f ? SDL_CreateRGBSurfaceWithFormat(0, 1024, f->w > f->h * 3 / 2 ? 512 : 1024, 32, SDL_PIXELFORMAT_RGBA32) : NULL;
		if (sq) SDL_SetSurfaceBlendMode(f, SDL_BLENDMODE_NONE), SDL_SoftStretchLinear(f, NULL, sq, NULL);
		g.face = sq ? surface_texture(U_BASE, sq, true, false) : 0;
		SDL_FreeSurface(sq);
		g.fold = foldWant ? surface_texture(U_BASE, foldWant, false, false) : 0;
		pictureNew = false;
	}
	if (ok) {
		int k = g.samples > 1 ? 1 : 2;
		gl.glBindFramebuffer(GL_FRAMEBUFFER, g.samples > 1 ? g.msFb : g.sceneFb);
		gl.glViewport(0, 0, g.w * k, g.h * k);
		gl.glEnable(GL_DEPTH_TEST), gl.glDepthFunc(GL_LEQUAL), gl.glDepthMask(GL_TRUE);
		gl.glClearColor(0, 0, 0, 0), gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		gl.glEnable(GL_BLEND), gl.glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		/* (its first is drawn twice: WSL's driver, D3D12, takes its first picture's texture
		 * coordinates wrong; elsewhere it only gets the shaders ready) */
		if (!g.warm[p->kind]) g.warm[p->kind] = true, draw_scene(p, (float) dst.w / (float) dst.h), gl.glEnable(GL_DEPTH_TEST), gl.glDepthMask(GL_TRUE), gl.glClearColor(0, 0, 0, 0), gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT), gl.glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		draw_scene(p, (float) dst.w / (float) dst.h);
		if (g.samples > 1) {
			gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, g.msFb), gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.sceneFb);
			gl.glBlitFramebuffer(0, 0, g.w, g.h, 0, 0, g.w, g.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		}
		/* onto the screen, added (GL counts rows from the bottom: crt.c's note) */
		SDL_Rect vp;
		int ow = 0, oh = 0;
		SDL_RenderGetViewport(ren, &vp), SDL_GetRendererOutputSize(ren, &ow, &oh);
		gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) fb);
		gl.glViewport(vp.x + dst.x, oh - (vp.y + dst.y + dst.h), dst.w, dst.h);
		static const float full[4][3] = { { -1, -1, 0 }, { 1, -1, 0 }, { -1, 1, 0 }, { 1, 1, 0 } };
		gl.glBindBuffer(GL_ARRAY_BUFFER, g.quad), gl.glBufferData(GL_ARRAY_BUFFER, sizeof full, full, GL_DYNAMIC_DRAW);
		gl.glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, 12, (void*) 0), gl.glEnableVertexAttribArray(A_POS);
		gl.glDisableVertexAttribArray(A_UV);
		gl.glDisable(GL_DEPTH_TEST), gl.glEnable(GL_BLEND), gl.glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
		bind(U_BASE, g.sceneTex);
		gl.glUseProgram(g.show.id);
		const float much[4] = { p->alone ? p->cover : 1, p->alone ? p->cover : 0, 0, 0 };
		gl.glUniform4fv(g.show.color, 1, much);
		const float cut[4] = { p->cut[0], p->cut[1], 0, 0 };
		gl.glUniform4fv(g.show.surface, 1, cut);
		gl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		gl.glDisableVertexAttribArray(A_POS);
		/* (the other consoles wanted, one step of one of them) */
		for (int k = 0, step = p->wait; step && k < CON_COUNT; ++k)
			if ((wanted >> k & 1) && !g.up[k] && !models[k].failed) ready_step(k, false), step = 0;
	}
	gl.glDepthMask(GL_TRUE), gl.glDisable(GL_DEPTH_TEST);
	gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) fb);
	gl.glBindBuffer(GL_ARRAY_BUFFER, (GLuint) abuf), gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
	gl.glUseProgram((GLuint) prog);
	gl.glActiveTexture((GLenum) unit);
	gl.glClearColor(clear[0], clear[1], clear[2], clear[3]);
	gl.glBlendFuncSeparate((GLenum) blend[0], (GLenum) blend[1], (GLenum) blend[2], (GLenum) blend[3]);
	if (blends) gl.glEnable(GL_BLEND);
	else gl.glDisable(GL_BLEND);
	if (cuts) gl.glEnable(GL_SCISSOR_TEST);
	gl.glViewport(port[0], port[1], port[2], port[3]), gl.glScissor(cut[0], cut[1], cut[2], cut[3]);
	SDL_GL_UnbindTexture(any);
	lastMs = (double) (SDL_GetPerformanceCounter() - t0) * 1000. / (double) SDL_GetPerformanceFrequency();
	return ok;
}

double con3d_ms(void) {
	return lastMs;
}

void con3d_drop(void) {
	/* (not deleted: the context may be gone already) */
	memset(&g, 0, sizeof g);
	pictureNew = true;
}

static void let_go(int k) {
	if (g.ready && k == CON_XBOX && g.loft) gl.glDeleteTextures(1, &g.loft), g.loft = 0;
	if (g.ready && (g.up[k] || g.sent[k] || g.part[k])) {
		gl.glDeleteTextures(g.sent[k] + (g.part[k] > 0), g.pic[k]);
		if (g.up[k]) gl.glDeleteBuffers(2, g.buf[k]);
		g.up[k] = false, g.sent[k] = g.part[k] = 0;
	}
	free_model(&models[k]);
}

void con3d_let_go(int kind) {
	ahead_end();
	if (readLock) SDL_LockMutex(readLock);
	let_go(kind);
	if (readLock) SDL_UnlockMutex(readLock);
}

void con3d_keep(int kind) {
	ahead_end();
	if (readLock) SDL_LockMutex(readLock);
	for (int k = 0; k < CON_COUNT; ++k) {
		Model* m = &models[k];
		if (k == kind && g.ready && g.up[k]) {
			for (int i = 0; i < MAX_PICTURES; ++i) SDL_FreeSurface(m->picture[i]), m->picture[i] = NULL;
			free(m->block), m->block = NULL, m->corner = NULL, m->index = NULL;
			m->given = true;
			continue;
		}
		let_go(k);
	}
	if (readLock) SDL_UnlockMutex(readLock);
}
