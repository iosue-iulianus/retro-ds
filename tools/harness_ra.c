/* RetroAchievements' part of the harness (tools/retrods-harness.c): the script's
 * commands for it, in a file of its own so that a change here runs its own
 * cases, not every game's (tools/regress_changed.py, #215).
 *
 *   ra hash [FILE]         RetroAchievements: the game's hash (src/ra_game.c),
 *                          or another file's of the same system
 *   ra peek ADDR [LEN]     LEN bytes of memory as the achievements address
 *                          it (hex: SNES 0 work RAM, 20000 save RAM; PSX 0
 *                          RAM, 200000 scratchpad; Dreamcast 0 RAM)
 *   ra load PATCH          rcheevos' client with an offline server: signs in
 *                          as a made-up user and loads the game from PATCH
 *                          (an achievementsets response: the set as JSON);
 *                          from now on it runs after each of A's frames and
 *                          prints each unlock ("ra: unlocked ID at frame N")
 *   ra list                each achievement's state (and progress) */
#include "harness.h"
#include "../src/ra_game.h"

#include "rc_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ RetroAchievements, offline */

static rc_client_t* raClient;
static Emu* raEmu;
static char* raPatch; /* the achievementsets response */
static int raLeft;     /* achievements not unlocked yet (the server counts them) */

static uint32_t ra_read(uint32_t addr, uint8_t* buf, uint32_t n, rc_client_t* c) {
	(void) c;
	return raEmu ? ra_game_read(raEmu, addr, buf, n) : 0;
}

/* The server, answered here at once by the request's r= (no network: the
 * made-up user's sign-in, the set from the file, nothing unlocked yet). */
static void ra_server(const rc_api_request_t* req, rc_client_server_callback_t cb, void* cbData, rc_client_t* c) {
	(void) c;
	const char* q = req->post_data ? req->post_data : req->url;
	const char* r = strstr(q, "r=");
	const char* body = "{\"Success\":true}";
	if (r && !strncmp(r + 2, "login2", 6))
		body = "{\"Success\":true,\"User\":\"Harness\",\"Token\":\"offline\",\"Score\":0,\"SoftcoreScore\":0,\"Messages\":0}";
	else if (r && !strncmp(r + 2, "achievementsets", 15)) body = raPatch;
	else if (r && !strncmp(r + 2, "startsession", 12)) body = "{\"Success\":true,\"Unlocks\":[],\"HardcoreUnlocks\":[],\"ServerNow\":0}";
	else if (r && !strncmp(r + 2, "awardachievement", 16)) {
		static char award[160];
		const char* id = strstr(q, "&a=");
		if (raLeft > 0) --raLeft;
		snprintf(award, sizeof award, "{\"Success\":true,\"Score\":0,\"SoftcoreScore\":1,\"AchievementID\":%lu,\"AchievementsRemaining\":%d}",
		         id ? strtoul(id + 3, NULL, 10) : 0ul, raLeft);
		body = award;
	}
	else if (r) printf("ra: server %.*s: answered with success\n", (int) strcspn(r + 2, "&"), r + 2);
	rc_api_server_response_t resp = { body, strlen(body), 200 };
	cb(&resp, cbData);
}

static void ra_event(const rc_client_event_t* ev, rc_client_t* c) {
	(void) c;
	if (ev->type == RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED)
		printf("ra: unlocked %u \"%s\" at frame %lu\n", ev->achievement->id, ev->achievement->title, raEmu ? raEmu->frames : 0);
	else if (ev->type == RC_CLIENT_EVENT_GAME_COMPLETED) printf("ra: game completed\n");
}

static void ra_log(const char* msg, const rc_client_t* c) {
	(void) c;
	printf("ra: rcheevos: %s\n", msg);
}

static void ra_done(int result, const char* error, rc_client_t* c, void* ud) {
	(void) c;
	printf("ra: %s: %s\n", (const char*) ud, result == RC_OK ? "ok" : (error ? error : rc_error_str(result)));
}

/* line: the whole command (a set's path can be longer than the fields
 * the script's other commands are parsed into) */
static void ra_cmd(Emu* e, const char* romPath, const char* line, const char* sub, const char* a, const char* b) {
	if (!strcmp(sub, "hash")) {
		const char* path = strstr(line, "hash") + 4;
		path += strspn(path, " \t");
		char h[33];
		printf("ra hash %s\n", ra_game_hash(e, *path ? path : romPath, h) ? h : "(none)");
	} else if (!strcmp(sub, "peek")) {
		uint32_t addr = (uint32_t) strtoul(a, NULL, 16);
		int len = *b ? atoi(b) : 1;
		uint8_t buf[256];
		if (len < 1 || len > 256) len = 1;
		uint32_t got = ra_game_read(e, addr, buf, (uint32_t) len);
		printf("ra peek %06X:", addr);
		for (uint32_t i = 0; i < got; ++i) printf(" %02X", buf[i]);
		if (got < (uint32_t) len) printf(" (%u past the map)", (uint32_t) len - got);
		printf("\n");
	} else if (!strcmp(sub, "load")) {
		const char* path = strstr(line, "load") + 4;
		path += strspn(path, " \t");
		size_t n = 0;
		FILE* f = fopen(path, "rb");
		free(raPatch);
		raPatch = NULL;
		if (f && fseek(f, 0, SEEK_END) == 0 && (n = (size_t) ftell(f)) > 0 && (raPatch = malloc(n + 1))) {
			rewind(f);
			raPatch[fread(raPatch, 1, n, f)] = 0;
		}
		if (f) fclose(f);
		if (!raPatch) {
			printf("ra: can't read %s\n", path);
			return;
		}
		if (raClient) rc_client_destroy(raClient);
		raLeft = 0;
		for (const char* m = raPatch; (m = strstr(m, "\"MemAddr\"")); ++m) ++raLeft;
		raEmu = e;
		raClient = rc_client_create(ra_read, ra_server);
		rc_client_enable_logging(raClient, RC_CLIENT_LOG_LEVEL_WARN, ra_log);
		rc_client_set_event_handler(raClient, ra_event);
		rc_client_set_hardcore_enabled(raClient, 0); /* casual, as RetroDS plays */
		rc_client_begin_login_with_token(raClient, "Harness", "offline", ra_done, "sign-in");
		char h[33];
		if (!ra_game_hash(e, romPath, h)) snprintf(h, sizeof h, "0");
		rc_client_begin_load_game(raClient, h, ra_done, "load");
	} else if (!strcmp(sub, "list")) {
		if (!raClient) return;
		rc_client_achievement_list_t* list = rc_client_create_achievement_list(raClient, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE_AND_UNOFFICIAL, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
		static const char* states[] = { "inactive", "active", "unlocked", "disabled" };
		for (uint32_t i = 0; list && i < list->num_buckets; ++i) {
			for (uint32_t j = 0; j < list->buckets[i].num_achievements; ++j) {
				const rc_client_achievement_t* x = list->buckets[i].achievements[j];
				printf("ra: %u \"%s\" %s%s%s\n", x->id, x->title, x->state < 4 ? states[x->state] : "?", x->measured_progress[0] ? " " : "", x->measured_progress);
			}
		}
		if (list) rc_client_destroy_achievement_list(list);
	} else {
		fprintf(stderr, "ra: hash, peek, load or list\n");
	}
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "ra")) return HARNESS_NOT_MINE;
	ra_cmd(e, rom, l->p, l->s1, l->s2, l->s3);
	return 0;
}

static void after_frame(Emu* e) {
	if (raClient && e == raEmu) rc_client_do_frame(raClient);
}

const HarnessGame harnessRa = { .script = script, .frame = after_frame };
