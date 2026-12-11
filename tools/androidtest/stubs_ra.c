/* desktop stand-ins for android.c's RetroAchievements parts: HTTP through
 * the curl command, a "dialog" that answers with RA_USER / RA_PASS */
#include "android.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int android_http(const char* url, const char* ctype, const char* post, const char* ua, const char* headers, const char* outPath, char** body,
                 size_t* len) {
	if (body) *body = NULL;
	if (len) *len = 0;
	char postFile[] = "/tmp/retrods-rapostXXXXXX", headFile[] = "/tmp/retrods-raheadXXXXXX", head[64] = "", cmd[4096];
	if (post) {
		int fd = mkstemp(postFile);
		if (write(fd, post, strlen(post)) < 0) {}
		close(fd);
	}
	if (headers && *headers) { /* (a file of its own, mode 600: never on the command line, as http.c) */
		int fd = mkstemp(headFile);
		if (write(fd, headers, strlen(headers)) < 0) {}
		close(fd);
		snprintf(head, sizeof head, "-H @%s ", headFile);
	}
	if (outPath) {
		snprintf(cmd, sizeof cmd, "curl -sS -f -L -A '%s' %s-o '%s' '%s' -w '%%{http_code}'", ua, head, outPath, url);
	} else {
		snprintf(cmd, sizeof cmd, "curl -sS -A '%s' %s%s%s%s%s -w '\\n%%{http_code}' '%s'", ua, head, post ? "-H 'Content-Type: " : "", post ? ctype : "",
		         post ? "' --data-binary @" : "", post ? postFile : "", url);
	}
	FILE* p = popen(cmd, "r");
	size_t cap = 1 << 16, n = 0;
	char* buf = malloc(cap + 1);
	size_t r;
	while (p && (r = fread(buf + n, 1, cap - n, p)) > 0) n += r;
	if (p) pclose(p);
	if (post) unlink(postFile);
	if (head[0]) unlink(headFile);
	buf[n] = 0;
	int code = -1;
	char* nl = strrchr(buf, '\n');
	if (outPath) code = atoi(buf);
	else if (nl) code = atoi(nl + 1), *nl = 0, n = (size_t) (nl - buf);
	if (body && !outPath) *body = buf, *len = n;
	else free(buf);
	return code > 0 ? code : -1;
}
static int asked;
bool android_ra_dialog(const char* user) { (void) user; asked = 1; return true; }
int android_take_ra_credentials(char* u, size_t un, char* p, size_t pn) {
	if (!asked) return 0;
	asked = 0;
	snprintf(u, un, "%s", getenv("RA_USER"));
	snprintf(p, pn, "%s", getenv("RA_PASS"));
	return 1;
}
