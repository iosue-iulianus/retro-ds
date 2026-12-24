# CRT shaders

Three one-pass CRT shaders from libretro's GLSL collection
(https://github.com/libretro/glsl-shaders, `crt/shaders/`, commit
69d34290a8bb300764b7fcf4171c820874c6e09a, December 24, 2026), as they are there:

| File | By | License, as its header says |
|---|---|---|
| `crt-gdv-mini.glsl` | guest(r), edited by metallic77 | GPL, version 2 or later |
| `crt-pi.glsl` | davej | GPL, version 2 or later |
| `zfast_crt.glsl` | Greg Hogan (SoltanGris42) | GPL, version 2 or later |

`tools/embed_shaders.py` puts them in `src/crt_data.c`, notices and all. The
one change it makes: each setting's value is the default its
`#pragma parameter` line gives (what RetroArch shows), written in as a
constant.
