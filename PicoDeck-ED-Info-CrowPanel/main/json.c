#include "json.h"

#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 32

void json_begin(json_t *json, const char *text, size_t length) {
    *json = (json_t){.at = text, .end = text + length, .first = true};
}

static char peek(json_t *json) {
    while (!json->failed && json->at < json->end &&
           (*json->at == ' ' || *json->at == '\n' || *json->at == '\r' ||
            *json->at == '\t'))
        ++json->at;
    if (json->failed || json->at >= json->end) {
        json->failed = true;
        return 0;
    }
    return *json->at;
}

static bool fail(json_t *json) {
    json->failed = true;
    return false;
}

bool json_open(json_t *json, char bracket) {
    if (peek(json) != bracket) {
        json_skip(json);
        json->empty = true;
        return false;
    }
    ++json->at;
    json->first = true;
    return true;
}

/* Reads the opening quote to the closing quote. */
static bool read_string(json_t *json, char *text, size_t capacity, bool lines) {
    if (peek(json) != '"') return fail(json);
    ++json->at;
    size_t length = 0;
    while (json->at < json->end && *json->at != '"') {
        char c = *json->at++;
        if (c == '\\' && json->at < json->end) {
            c = *json->at++;
            if (lines && c == 'n') {
                c = '\n';
            } else if (c == 'n' || c == 'r' || c == 't') {
                c = ' ';
            } else if (c == 'u') {
                char digits[5] = {0};
                for (int i = 0; i < 4 && json->at < json->end; ++i)
                    digits[i] = *json->at++;
                long code = strtol(digits, NULL, 16);
                c = code >= 32 && code < 127 ? (char)code : '?';
            }
        } else if ((unsigned char)c >= 0x80) {
            /* One mark for each UTF-8 character */
            while (json->at < json->end &&
                   ((unsigned char)*json->at & 0xc0) == 0x80)
                ++json->at;
            c = '?';
        }
        if (length + 1 < capacity) text[length++] = c;
    }
    if (json->at >= json->end) return fail(json);
    ++json->at;
    if (capacity) text[length] = 0;
    return true;
}

static bool next(json_t *json, char close) {
    if (json->empty) {
        json->empty = false;
        return false;
    }
    char c = peek(json);
    if (json->failed) return false;
    if (c == close) {
        ++json->at;
        json->first = false;
        return false;
    }
    if (!json->first) {
        if (c != ',') return fail(json);
        ++json->at;
    }
    json->first = false;
    return true;
}

bool json_key(json_t *json, char *key, size_t capacity) {
    if (!next(json, '}') || !read_string(json, key, capacity, false)) return false;
    if (peek(json) != ':') return fail(json);
    ++json->at;
    return true;
}

bool json_item(json_t *json) { return next(json, ']'); }

void json_skip(json_t *json) {
    int depth = 0;
    do {
        char c = peek(json);
        if (json->failed) return;
        if (c == '"') {
            char nothing[1];
            read_string(json, nothing, 0, false);
        } else if (c == '{' || c == '[') {
            if (++depth > MAX_DEPTH) json->failed = true;
            ++json->at;
        } else if (c == '}' || c == ']') {
            if (--depth < 0) json->failed = true;
            ++json->at;
        } else if (c == ',' || c == ':') {
            if (!depth) json->failed = true;
            ++json->at;
        } else {
            while (json->at < json->end && !strchr(",:]} \r\n\t", *json->at))
                ++json->at;
        }
    } while (depth > 0 && !json->failed);
    json->first = false;
}

static bool string_value(json_t *json, char *text, size_t capacity, bool lines) {
    if (peek(json) != '"') {
        json_skip(json);
        return false;
    }
    bool ok = read_string(json, text, capacity, lines);
    json->first = false;
    return ok;
}

bool json_string(json_t *json, char *text, size_t capacity) {
    return string_value(json, text, capacity, false);
}

bool json_lines(json_t *json, char *text, size_t capacity) {
    return string_value(json, text, capacity, true);
}

bool json_number(json_t *json, double *number) {
    char c = peek(json);
    if (c != '-' && (c < '0' || c > '9')) {
        json_skip(json);
        return false;
    }
    char digits[40];
    size_t length = 0;
    while (json->at < json->end && !strchr(",:]} \r\n\t", *json->at)) {
        if (length + 1 < sizeof(digits)) digits[length++] = *json->at;
        ++json->at;
    }
    digits[length] = 0;
    *number = strtod(digits, NULL);
    json->first = false;
    return true;
}

bool json_bool(json_t *json, bool *value) {
    char c = peek(json);
    bool found = c == 't' || c == 'f';
    json_skip(json);
    if (found && !json->failed) *value = c == 't';
    return found;
}
