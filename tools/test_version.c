/* tests for the updater's versions (src/version.c, issue #159): which
 * release a build is offered. A beta (2.0.0-beta.1) is offered its release
 * (2.0.0), so its testers reach 2.0 through the updater; a test build
 * (1.2.0-ff6) isn't offered the release it was made from, only a higher one;
 * a pre-release is offered to no one.
 *
 *   make test-version */
#include "../src/version.h"

#include <stdio.h>

static int failures, total;

static void offered(const char* release, bool prerelease, const char* mine, bool want, const char* why) {
	bool got = version_offered(release, prerelease, mine);
	++total;
	if (got != want) ++failures;
	printf("%s: %s%s to %s: %s (%s)\n", got == want ? "ok" : "FAIL", release, prerelease ? " (a pre-release)" : "", mine,
	       got ? "offered" : "not offered", why);
}

int main(void) {
	/* a beta and its release */
	offered("2.0.0", false, "2.0.0-beta.1", true, "a beta, its release");
	offered("2.0.0", false, "2.0.0-beta.3", true, "a later beta, its release");
	offered("2.0.0", false, "2.0.0-rc.1", true, "a release candidate, its release");
	offered("2.0.1", false, "2.0.0-beta.1", true, "a beta, a release after its own");
	offered("1.2.0", false, "2.0.0-beta.1", false, "a beta, the release before it");
	offered("2.0.0-beta.2", true, "2.0.0-beta.1", false, "a beta, a later beta: a pre-release");
	offered("2.0.0-rc.1", true, "2.0.0-beta.1", false, "a beta, a release candidate: a pre-release");
	offered("2.0.0-beta.2", true, "1.2.0", false, "a release, a beta: a pre-release");
	/* the ordering itself, should a pre-release ever be asked about */
	offered("2.0.0-beta.2", false, "2.0.0-beta.1", true, "beta.2 after beta.1");
	offered("2.0.0-beta.1", false, "2.0.0-beta.2", false, "beta.1 before beta.2");
	offered("2.0.0-rc.1", false, "2.0.0-beta.4", true, "a release candidate after the betas");
	offered("2.0.0-beta.1", false, "2.0.0", false, "a release, its own beta");

	/* a test build and its release */
	offered("1.2.0", false, "1.2.0-ff6", false, "a test build, the release it was made from");
	offered("2.0.0", false, "2.0.0-dev", false, "a test build, the release it was made from");
	offered("1.2.1", false, "1.2.0-ff6", true, "a test build, a higher release");
	offered("2.0.0", false, "1.2.0-ff6", true, "a test build, a higher release");
	offered("1.1.9", false, "1.2.0-ff6", false, "a test build, a lower release");
	offered("2.0.0", false, "2.0.0-betamax", false, "a test build named like a beta");

	/* releases */
	offered("1.2.1", false, "1.2.0", true, "a higher release");
	offered("v1.2.1", false, "1.2.0", true, "a tag's v");
	offered("1.2.0", false, "1.2.0", false, "the same release");
	offered("1.1.0", false, "1.2.0", false, "a lower release");
	offered("1.5.1.1", false, "1.5.1", true, "a fourth number");
	offered("1.3", false, "1.2.9", true, "two numbers");
	offered("1.3.0", true, "1.2.0", false, "a pre-release, if GitHub ever listed one");

	printf("%d of %d passed\n", total - failures, total);
	return failures != 0;
}
