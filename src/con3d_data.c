/* The 3D consoles' files (tools/make_consoles.py's, assets/consoles) as they
 * are, in the program: the assembler takes them in, so there's no 20 MB of
 * numbers to compile. */
#include "con3d_data.h"

#ifndef CON3D_DIR
#define CON3D_DIR "assets/consoles"
#endif
#define FILE_IN(name, file)                                                                      \
	__asm__(".section .rodata\n.balign 16\n.global " #name "\n.global " #name "End\n" #name ":\n" \
	        ".incbin \"" CON3D_DIR "/" file "\"\n" #name "End:\n.byte 0\n.previous\n")

FILE_IN(con3dDreamcast, "dreamcast.con");
FILE_IN(con3dPlaystation, "playstation.con");
FILE_IN(con3dSnesUs, "super-nintendo-us.con");
FILE_IN(con3dXbox, "xbox-prototype.con");
FILE_IN(con3dVmu, "vmu.con");
FILE_IN(con3dRoom, "light.con");
FILE_IN(con3dLoft, "loft.con");
