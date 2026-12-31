/* A GPU context for a core that draws with one (libretro's hardware
 * rendering: Flycast, the Dreamcast's). The context is the core's own: an
 * EGL context with no window, apart from SDL's, with a framebuffer the core
 * draws into; each finished frame is read back as pixels, so the rest of
 * RetroDS sees the picture it always has (Emu.fb).
 *
 * EGL is what Android has and what Mesa gives on the desktop, so this is
 * the same code on both. Every call is made on the one thread the context
 * is current on (emu.c's thread for the core). */
#ifndef RETRODS_EMU_GL_H
#define RETRODS_EMU_GL_H

#include <stdbool.h>
#include <stdint.h>

typedef struct EmuGl EmuGl;

typedef enum {
	EMU_GL_ES,     /* OpenGL ES (major 2 or 3) */
	EMU_GL_CORE,   /* desktop OpenGL, core profile */
	EMU_GL_COMPAT, /* desktop OpenGL, compatibility profile */
} EmuGlApi;

/* A context of this kind, current on the calling thread, with a
 * framebuffer w x h (colour, and depth and stencil). NULL if the system
 * can't give one (logged). */
EmuGl* emu_gl_open(EmuGlApi api, int major, int minor, int w, int h);
void emu_gl_close(EmuGl* g);
/* The framebuffer the core draws its frames into. */
uintptr_t emu_gl_framebuffer(const EmuGl* g);
/* A GL function by name, for the core. */
void* emu_gl_proc(const char* name);
/* The frame's picture, w x h from the framebuffer's bottom left (libretro's
 * origin), into out: outW pixels a row, the top row first, each pixel bytes
 * R, G, B, 255; shrunk by the GPU, smoothed, when outW x outH is smaller.
 * The core's own bindings are left as they were. False with no picture: a
 * frame larger than the framebuffer, which grows for the next one. */
bool emu_gl_read(EmuGl* g, int w, int h, int outW, int outH, uint32_t* out);
/* "D3D12 (...)", "Adreno ...": the GPU's name, for the log. */
const char* emu_gl_renderer(const EmuGl* g);

#endif
