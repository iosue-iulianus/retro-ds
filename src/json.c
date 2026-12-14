#include "json.h"

#include <stdio.h>
#include <string.h>

const char* json_skip_ws(const char* p) {
	while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') ++p;
	return p;
}

/* past a JSON value starting at p */
const char* json_skip_value(const char* p) {
	p = json_skip_ws(p);
	if (*p == '"') {
		for (++p; *p && *p != '"'; ++p) {
			if (*p == '\\' && p[1]) ++p;
		}
		return *p ? p + 1 : p;
	}
	if (*p == '{' || *p == '[') {
		int depth = 0;
		for (; *p; ++p) {
			if (*p == '"') {
				p = json_skip_value(p) - 1;
			} else if (*p == '{' || *p == '[') {
				++depth;
			} else if (*p == '}' || *p == ']') {
				if (--depth == 0) return p + 1;
			}
		}
		return p;
	}
	while (*p && *p != ',' && *p != '}' && *p != ']') ++p;
	return p;
}

/* The value of key in the object at obj (its own keys only), or NULL. */
const char* json_find(const char* obj, const char* key) {
	const char* p = json_skip_ws(obj);
	if (*p != '{') return NULL;
	++p;
	size_t kl = strlen(key);
	for (;;) {
		p = json_skip_ws(p);
		if (*p != '"') return NULL;
		const char* k = p + 1;
		p = json_skip_value(p);
		bool match = (size_t) (p - 1 - k) == kl && !strncmp(k, key, kl);
		p = json_skip_ws(p);
		if (*p != ':') return NULL;
		p = json_skip_ws(p + 1);
		if (match) return p;
		p = json_skip_ws(json_skip_value(p));
		if (*p != ',') return NULL;
		++p;
	}
}

/* A string value, unescaped (UTF-8 kept; \uXXXX as UTF-8). */
bool json_string(const char* v, char* out, size_t size) {
	if (!v || *v != '"' || !size) return false;
	size_t n = 0;
	for (++v; *v && *v != '"'; ++v) {
		unsigned c = (unsigned char) *v;
		if (c == '\\') {
			++v;
			c = *v == 'n' ? '\n' : *v == 't' ? '\t' : *v == 'r' ? '\r' : *v == 'b' || *v == 'f' ? ' ' : (unsigned char) *v;
			if (*v == 'u') {
				unsigned u = 0;
				sscanf(v + 1, "%4x", &u);
				v += 4;
				char tmp[4];
				int k = 0;
				if (u < 0x80) tmp[k++] = (char) u;
				else if (u < 0x800) tmp[k++] = (char) (0xC0 | u >> 6), tmp[k++] = (char) (0x80 | (u & 63));
				else tmp[k++] = (char) (0xE0 | u >> 12), tmp[k++] = (char) (0x80 | ((u >> 6) & 63)), tmp[k++] = (char) (0x80 | (u & 63));
				for (int i = 0; i < k && n + 1 < size; ++i) out[n++] = tmp[i];
				continue;
			}
		}
		if (n + 1 < size) out[n++] = (char) c;
	}
	out[n] = 0;
	return true;
}

const char* json_array_first(const char* arr) {
	const char* p = arr ? json_skip_ws(arr) : NULL;
	if (!p || *p != '[') return NULL;
	p = json_skip_ws(p + 1);
	return *p && *p != ']' ? p : NULL;
}

const char* json_array_next(const char* el) {
	const char* p = json_skip_ws(json_skip_value(el));
	if (*p != ',') return NULL;
	p = json_skip_ws(p + 1);
	return *p && *p != ']' ? p : NULL;
}
