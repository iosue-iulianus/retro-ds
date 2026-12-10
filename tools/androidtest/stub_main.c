/* SDL's main, as android.c's Java side starts it: the cores where build.sh
 * put them (build/host/android-cores beside the program), unless
 * RETRODS_CORE_DIR says otherwise */
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int SDL_main(int, char**);
int main(int c, char** v) {
	char exe[PATH_MAX], dir[PATH_MAX + 32];
	ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	if (n > 0 && !getenv("RETRODS_CORE_DIR")) {
		exe[n] = 0;
		snprintf(dir, sizeof(dir), "%s/android-cores", dirname(exe));
		setenv("RETRODS_CORE_DIR", dir, 0);
	}
	return SDL_main(c, v);
}
