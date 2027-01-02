#pragma once

#include <stdbool.h>
#include <stddef.h>

/*
 * Reads JSON front to back without a token table: a scan message can be larger
 * than 200 KB. Every value must be read or skipped. After an error all calls
 * return false, so checking json_t.failed once at the end is enough.
 *
 *   for (json_open(&j, '{'); json_key(&j, key, sizeof(key));) ...one value...
 *   for (json_open(&j, '['); json_item(&j);) ...one value...
 */
typedef struct {
    const char *at, *end;
    bool failed;
    bool first; /* no comma expected */
    bool empty; /* json_open() found something else */
} json_t;

void json_begin(json_t *json, const char *text, size_t length);
/* Enters an object or array. If the value is something else, for example null,
 * it is skipped and the loop that follows ends at once. */
bool json_open(json_t *json, char bracket);
bool json_key(json_t *json, char *key, size_t capacity);
bool json_item(json_t *json);
/* These accept any value; the target keeps its content if the type is wrong. */
bool json_string(json_t *json, char *text, size_t capacity);
/* Keep line breaks between fields in the module map tooltips. */
bool json_lines(json_t *json, char *text, size_t capacity);
bool json_number(json_t *json, double *number);
bool json_bool(json_t *json, bool *value);
void json_skip(json_t *json);
