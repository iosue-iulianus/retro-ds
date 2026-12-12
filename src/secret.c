/* Secrets kept for the player: secret.h. */
#include "secret.h"
#include "android.h"
#include "sha256.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* a file's text (at most n - 1 bytes), or false */
static bool file_read(const char* path, char* out, size_t n) {
	out[0] = 0;
	int fd = open(path, O_RDONLY);
	if (fd < 0) return false;
	size_t got = 0;
	ssize_t r;
	while (got + 1 < n && (r = read(fd, out + got, n - 1 - got)) > 0) got += (size_t) r;
	close(fd);
	out[got] = 0;
	return true;
}

/* the whole text to path, readable by its owner only, or nothing */
static bool file_write(const char* path, const char* text) {
	char tmp[1300];
	if ((size_t) snprintf(tmp, sizeof(tmp), "%s.new", path) >= sizeof(tmp)) return false;
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0) return false;
	fchmod(fd, 0600); /* (a file left from before with wider rights) */
	size_t n = strlen(text), done = 0;
	ssize_t w = 0;
	while (done < n && (w = write(fd, text + done, n - done)) > 0) done += (size_t) w;
	bool ok = done == n && fsync(fd) == 0;
	ok = close(fd) == 0 && ok;
	if (ok && rename(tmp, path) != 0) ok = false;
	if (!ok) unlink(tmp);
	return ok;
}

#ifdef __ANDROID__
/* the secret's name in the app's storage: name and the folder it belongs to
 * (path's, a hash), so a Duo test run's own folder (RetroDS/test-run) never
 * reads the player's sign-in */
static void secret_id(const char* name, const char* path, char* id, size_t n) {
	Sha256 h;
	uint8_t d[32];
	sha256_init(&h);
	sha256_update(&h, path ? path : "", path ? strlen(path) : 0);
	sha256_final(&h, d);
	snprintf(id, n, "%s-%02x%02x%02x%02x%02x%02x%02x%02x", name, d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7]);
}

bool secret_read(const char* name, const char* path, char* out, size_t n) {
	char id[120];
	secret_id(name, path, id, sizeof(id));
	if (android_secret_load(id, out, n)) return true;
	/* (an older RetroDS kept it as a plain file in the RetroDS folder: moved in, then deleted) */
	if (!path || !file_read(path, out, n) || !out[0]) return out[0] = 0, false;
	if (android_secret_save(id, out)) {
		unlink(path);
		fprintf(stderr, "secret: %s moved into the app's own encrypted storage\n", name);
	} else {
		fprintf(stderr, "secret: %s couldn't be moved into encrypted storage (left where it was)\n", name);
	}
	return true;
}

bool secret_write(const char* name, const char* path, const char* text) {
	char id[120];
	secret_id(name, path, id, sizeof(id));
	if (path) unlink(path); /* (never left in the RetroDS folder) */
	bool ok = android_secret_save(id, text);
	if (!ok) fprintf(stderr, "secret: %s couldn't be %s\n", name, text[0] ? "kept" : "forgotten");
	return ok;
}
#else
bool secret_read(const char* name, const char* path, char* out, size_t n) {
	(void) name;
	struct stat st;
	if (path && stat(path, &st) == 0 && (st.st_mode & 077)) chmod(path, 0600); /* (one from before, readable by others) */
	return path && file_read(path, out, n) && out[0];
}

bool secret_write(const char* name, const char* path, const char* text) {
	if (!path) return false;
	if (!text[0]) return unlink(path) == 0 || errno == ENOENT;
	bool ok = file_write(path, text);
	if (!ok) fprintf(stderr, "secret: %s couldn't be kept\n", name);
	return ok;
}
#endif
