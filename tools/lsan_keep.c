/* lsan_keep.c: preloaded into the suite's runs under the sanitizers
 * (tools/games.py's sanitizer_env, issue #166), so every leak LeakSanitizer
 * reports names the library it came from.
 *
 * LeakSanitizer reports at exit. By then the cores are gone (emu.c closes
 * each copy with its game) and so is the GPU driver (SDL_Quit closes it): a
 * stack frame in code no longer loaded reads "<unknown module>", and a
 * suppression (tests/lsan.supp) has nothing to match. So here:
 *
 *  - dlclose does nothing: every library stays loaded until the process
 *    exits;
 *  - a dlopen of a path this file "closed" (a core copy opened again: emu.c
 *    reuses core-a.so, core-b.so...) loads a fresh copy of the file,
 *    PATH.keepN beside it, so the core starts from fresh globals as after a
 *    real dlclose (bsnes keeps its state in globals).
 *
 * Only for the sanitizers' runs on the PC: never in the app. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/sendfile.h>
#include <sys/stat.h>
#include <unistd.h>

#define KEPT 1024
static void* kept[KEPT]; /* handles dlclose was asked to close */
static int nKept, nCopies;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void* (*real_dlopen)(const char*, int);

static void find_real(void) {
	if (!real_dlopen) *(void**) &real_dlopen = dlsym(RTLD_NEXT, "dlopen");
}

int dlclose(void* h) {
	pthread_mutex_lock(&lock);
	if (nKept < KEPT) kept[nKept++] = h;
	pthread_mutex_unlock(&lock);
	return 0;
}

static int was_closed(void* h) {
	for (int i = 0; i < nKept; ++i)
		if (kept[i] == h) return 1;
	return 0;
}

static int copy_file(const char* from, const char* to) {
	int in = open(from, O_RDONLY), out = -1, ok = 0;
	struct stat st;
	if (in >= 0 && fstat(in, &st) == 0 && (out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0755)) >= 0) {
		off_t at = 0;
		while (at < st.st_size && sendfile(out, in, &at, (size_t) (st.st_size - at)) > 0) {}
		ok = at == st.st_size;
	}
	if (in >= 0) close(in);
	if (out >= 0) close(out);
	return ok;
}

void* dlopen(const char* path, int flags) {
	find_real();
	if (!path) return real_dlopen(path, flags);
	pthread_mutex_lock(&lock);
	void* old = real_dlopen(path, RTLD_LAZY | RTLD_NOLOAD);
	void* h = NULL;
	if (old && was_closed(old)) {
		/* opened again after a "close": a fresh copy of the library */
		char copy[4200];
		snprintf(copy, sizeof(copy), "%s.keep%d", path, ++nCopies);
		if (copy_file(path, copy)) h = real_dlopen(copy, flags);
	}
	pthread_mutex_unlock(&lock);
	return h ? h : real_dlopen(path, flags);
}
