/* HTTP GETs for the updater and SteamGridDB (Linux): the curl program, or libcurl loaded at
 * run time where there's no program (BananaOS). Blocking: call from a
 * worker thread. */
#ifndef RETRODS_HTTP_H
#define RETRODS_HTTP_H

#include <stdbool.h>
#include <stddef.h>

/* GET url. With outPath, the body goes to outPath (written as
 * outPath.part, renamed when complete); else to *body (malloc'd, NUL
 * terminated) and *len. Returns the HTTP status (200...), or -1 if the
 * request failed; *err (if given) says why. *cancel, if set during a
 * download, stops it (libcurl) or is checked after (curl). */
int http_get(const char* url, const char* userAgent, int timeoutSec, const char* outPath, char** body, size_t* len,
             char* err, size_t errSize, volatile bool* cancel);

/* The same with request headers: "Name: value" lines, each ending in a
 * newline (an Authorization header too: given to curl on its stdin, never
 * on its command line, and never logged). No GitHub Accept header. Android:
 * Http.java, without the updater's cancel. */
int http_request(const char* url, const char* userAgent, const char* headers, int timeoutSec, const char* outPath, char** body,
                 size_t* len, char* err, size_t errSize, volatile bool* cancel);

/* A credential (an API key, a password, a sign-in token) may go to url:
 * it's https, or plain http to this machine only (the tests' stand-in
 * servers). http_request refuses headers to any other url, and RetroDS's
 * requests over https never follow a redirect to plain http (#90). */
bool http_secure_url(const char* url);

#endif
