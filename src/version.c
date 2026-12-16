#include "version.h"

#include <stdio.h>
#include <string.h>

/* what follows the numbers, ordered: a release (no suffix) after its
 * release candidates, which come after its betas; a test build's suffix
 * sorts first, as any suffix did before betas */
enum { SUFFIX_TEST, SUFFIX_BETA, SUFFIX_RC, SUFFIX_NONE };

typedef struct {
	int num[4]; /* up to four numbers, the missing ones 0 */
	int kind;   /* SUFFIX_* */
	int pre;    /* a beta's or release candidate's N (-beta.N), 0 if none */
} Version;

/* -beta.N or -rc.N (or -beta, -rc, -beta2): the name, then a dot, a digit
 * or nothing */
static bool prerelease_suffix(const char* s, const char* name, int* n) {
	size_t len = strlen(name);
	if (strncmp(s, name, len)) return false;
	s += len;
	if (*s == '.') ++s;
	if (*s && (*s < '0' || *s > '9')) return false;
	*n = 0;
	sscanf(s, "%d", n);
	return true;
}

/* "v1.3.1", "1.3", "2.0.0-beta.1", "1.5.1.1". Versions before 1.5.2 read
 * only three numbers, so they'd see 1.5.1.1 as 1.5.1: a four-number
 * release is only offered from 1.5.2 on. */
static Version parse_version(const char* s) {
	Version v = {{0, 0, 0, 0}, SUFFIX_NONE, 0};
	if (*s == 'v' || *s == 'V') ++s;
	sscanf(s, "%d.%d.%d.%d", &v.num[0], &v.num[1], &v.num[2], &v.num[3]);
	const char* dash = strchr(s, '-');
	if (dash) {
		if (prerelease_suffix(dash + 1, "beta", &v.pre)) v.kind = SUFFIX_BETA;
		else if (prerelease_suffix(dash + 1, "rc", &v.pre)) v.kind = SUFFIX_RC;
		else v.kind = SUFFIX_TEST;
	}
	return v;
}

bool version_newer(const char* release, const char* mine) {
	Version r = parse_version(release), m = parse_version(mine);
	for (int i = 0; i < 4; ++i) {
		if (r.num[i] != m.num[i]) return r.num[i] > m.num[i];
	}
	/* the same numbers. A test build (1.2.0-ff6, made from 1.2.0 with more
	 * in it) is never older than the release it was made from, so it isn't
	 * offered that release (the Duo's test build was, each time the game
	 * list opened) */
	if (m.kind == SUFFIX_TEST) return false;
	if (r.kind != m.kind) return r.kind > m.kind;
	return (r.kind == SUFFIX_BETA || r.kind == SUFFIX_RC) && r.pre > m.pre;
}

bool version_offered(const char* release, bool prerelease, const char* mine) {
	return !prerelease && version_newer(release, mine);
}
