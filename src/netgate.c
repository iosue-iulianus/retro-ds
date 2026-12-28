/* The gate over RetroDS's own network work: see netgate.h. */
#include "netgate.h"

#include <pthread.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t opened = PTHREAD_COND_INITIALIZER;
static bool held;
static pthread_t holder;
static int going;
static _Thread_local int inside;

bool net_begin(void) {
	if (inside) return ++inside, true;
	pthread_mutex_lock(&lock);
	if (held && pthread_equal(holder, pthread_self())) return pthread_mutex_unlock(&lock), false;
	while (held) pthread_cond_wait(&opened, &lock);
	++going;
	pthread_mutex_unlock(&lock);
	inside = 1;
	return true;
}

void net_end(void) {
	if (!inside || --inside) return;
	pthread_mutex_lock(&lock);
	--going;
	pthread_mutex_unlock(&lock);
}

void net_hold(void) {
	pthread_mutex_lock(&lock);
	held = true, holder = pthread_self();
	pthread_mutex_unlock(&lock);
}

bool net_quiet(void) {
	pthread_mutex_lock(&lock);
	bool q = held && !going;
	pthread_mutex_unlock(&lock);
	return q;
}

void net_release(void) {
	pthread_mutex_lock(&lock);
	held = false;
	pthread_cond_broadcast(&opened);
	pthread_mutex_unlock(&lock);
}
