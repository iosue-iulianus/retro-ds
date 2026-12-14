/* JSON, just enough: the values in GitHub's answers (the updater, RetroDX's
 * releases), read in place without building a tree. */
#ifndef RETRODS_JSON_H
#define RETRODS_JSON_H

#include <stdbool.h>
#include <stddef.h>

const char* json_skip_ws(const char* p);
/* past the JSON value starting at p */
const char* json_skip_value(const char* p);
/* The value of key in the object at obj (its own keys only), or NULL. */
const char* json_find(const char* obj, const char* key);
/* A string value, unescaped (UTF-8 kept; \uXXXX as UTF-8). */
bool json_string(const char* v, char* out, size_t size);
/* The array at arr's elements one by one: the first (arr itself), then the
 * one after el; NULL past the last or if arr isn't an array. */
const char* json_array_first(const char* arr);
const char* json_array_next(const char* el);

#endif
