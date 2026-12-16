/* Versions, as the updater compares them (src/update.c; its tests:
 * tools/test_version.c, make test-version). A version is up to four numbers
 * and maybe a -suffix: "2.0.0", "v1.5.1.1", "2.0.0-beta.1", "1.2.0-ff6".
 *
 * Two kinds of suffix (issue #159):
 * - a beta or release candidate, -beta.N or -rc.N, is older than the
 *   release with the same numbers: 2.0.0-beta.1 is offered 2.0.0;
 * - any other is a test build (1.2.0-ff6, 2.0.0-dev), made from the
 *   release with its numbers and holding more: it is never offered that
 *   release, only one with higher numbers. */
#ifndef RETRODS_VERSION_H
#define RETRODS_VERSION_H

#include <stdbool.h>

/* Is release newer than mine, the version running? */
bool version_newer(const char* release, const char* mine);

/* Is a release offered to mine? Newer, and not a pre-release (GitHub's
 * flag: betas reach their testers by hand, not through the updater). */
bool version_offered(const char* release, bool prerelease, const char* mine);

#endif
