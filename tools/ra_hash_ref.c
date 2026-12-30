/* rcheevos' own hash of Dreamcast discs (.gdi), for tools/checks_ra.py's rahash:
 * built there from the rcheevos in Flycast's source, never shipped. */
#include "rc_consoles.h"
#include "rc_hash.h"

#include <stdio.h>

int main(int argc, char** argv) {
	struct rc_hash_cdreader reader;
	rc_hash_get_default_cdreader(&reader);
	rc_hash_init_custom_cdreader(&reader);
	for (int i = 1; i < argc; ++i) {
		char hash[33];
		if (!rc_hash_generate_from_file(hash, RC_CONSOLE_DREAMCAST, argv[i])) snprintf(hash, sizeof hash, "none");
		printf("%s\t%s\n", hash, argv[i]);
	}
	return 0;
}
