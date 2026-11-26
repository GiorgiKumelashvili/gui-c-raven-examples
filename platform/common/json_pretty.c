/* JSON: checked and indented again in one pass. See json_pretty.h. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "json_pretty.h"

#define MAX_DEPTH 256

typedef struct Json {
	const char* start;
	const char* cursor;
	const char* end;
	char* out;
	size_t used, capacity;
	const char* problem; /* NULL while all is well */
	const char* problem_at;
} Json;

static void fail(Json* j, const char* problem) {
	if (j->problem) return;
	j->problem = problem;
	j->problem_at = j->cursor;
}

static void put(Json* j, const char* text, size_t length) {
	if (j->problem) return;
	if (j->used + length + 1 > j->capacity) {
		size_t capacity = j->capacity ? j->capacity : 256;
		char* grown;
		while (j->used + length + 1 > capacity) capacity *= 2;
		grown = (char*)realloc(j->out, capacity);
		if (!grown) {
			fail(j, "out of memory");
			return;
		}
		j->out = grown;
		j->capacity = capacity;
	}
	memcpy(j->out + j->used, text, length);
	j->used += length;
	j->out[j->used] = '\0';
}

static void newline(Json* j, int depth) {
	static const char spaces[] = "                                                                ";
	put(j, "\n", 1);
	depth *= 2;
	while (depth > 0 && !j->problem) {
		int n = depth < (int)sizeof(spaces) - 1 ? depth : (int)sizeof(spaces) - 1;
		put(j, spaces, (size_t)n);
		depth -= n;
	}
}

static void skip_space(Json* j) {
	while (j->cursor < j->end && (*j->cursor == ' ' || *j->cursor == '\t' || *j->cursor == '\n' || *j->cursor == '\r')) j->cursor++;
}

static int is_digit(char c) {
	return c >= '0' && c <= '9';
}

static int is_hex(char c) {
	return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* The length of the UTF-8 character at p (1 to 4), 0 when the bytes are not
 * one: JSON is UTF-8 (RFC 8259, 8.1), without overlong forms or surrogates. */
static int utf8_length(const unsigned char* p, const unsigned char* end) {
	unsigned char c = p[0];
	if (c < 0x80) return 1;
	if (c >= 0xC2 && c <= 0xDF) return end - p >= 2 && (p[1] & 0xC0) == 0x80 ? 2 : 0;
	if (c >= 0xE0 && c <= 0xEF) {
		if (end - p < 3 || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) return 0;
		if (c == 0xE0 && p[1] < 0xA0) return 0;  /* overlong */
		if (c == 0xED && p[1] >= 0xA0) return 0; /* U+D800 to U+DFFF */
		return 3;
	}
	if (c >= 0xF0 && c <= 0xF4) {
		if (end - p < 4 || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80 || (p[3] & 0xC0) != 0x80) return 0;
		if (c == 0xF0 && p[1] < 0x90) return 0;  /* overlong */
		if (c == 0xF4 && p[1] >= 0x90) return 0; /* above U+10FFFF */
		return 4;
	}
	return 0;
}

/* The 4 hexadecimal digits after "\u" at `at` (which points at the 'u'); -1 when they are not. */
static long hex4(const Json* j, const char* at) {
	long value = 0;
	int i;
	for (i = 1; i <= 4; i++) {
		char c = at + i < j->end ? at[i] : '\0';
		if (!is_hex(c)) return -1;
		value = value * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
	}
	return value;
}

static void string(Json* j) {
	const char* begin = j->cursor++; /* the opening quote */
	while (j->cursor < j->end && *j->cursor != '"') {
		unsigned char c = (unsigned char)*j->cursor;
		if (c < 0x20) {
			fail(j, "a control character inside a string (it must be escaped)");
			return;
		}
		if (c == '\\') {
			j->cursor++;
			if (j->cursor >= j->end) break;
			if (*j->cursor == 'u') {
				long code = hex4(j, j->cursor);
				if (code < 0) {
					fail(j, "\\u must be followed by 4 hexadecimal digits");
					return;
				}
				j->cursor += 4;
				/* surrogates come in pairs, high (D800-DBFF) then low (DC00-DFFF) */
				if (code >= 0xDC00 && code <= 0xDFFF) {
					fail(j, "a low surrogate without the high one before it");
					return;
				}
				if (code >= 0xD800 && code <= 0xDBFF) {
					long low = j->cursor + 2 < j->end && j->cursor[1] == '\\' && j->cursor[2] == 'u' ? hex4(j, j->cursor + 2) : -1;
					if (low < 0xDC00 || low > 0xDFFF) {
						fail(j, "a high surrogate without the low one after it");
						return;
					}
					j->cursor += 6;
				}
			} else if (*j->cursor == '\0' || !strchr("\"\\/bfnrt", *j->cursor)) {
				fail(j, "an unknown escape in a string");
				return;
			}
		} else if (c >= 0x80) {
			int length = utf8_length((const unsigned char*)j->cursor, (const unsigned char*)j->end);
			if (!length) {
				fail(j, "a string is not valid UTF-8");
				return;
			}
			j->cursor += length;
			continue;
		}
		j->cursor++;
	}
	if (j->cursor >= j->end) {
		j->cursor = begin;
		fail(j, "a string is not closed");
		return;
	}
	j->cursor++; /* the closing quote */
	put(j, begin, (size_t)(j->cursor - begin));
}

static void number(Json* j) {
	const char* begin = j->cursor;
	if (*j->cursor == '-') j->cursor++;
	if (j->cursor < j->end && *j->cursor == '0') {
		j->cursor++;
	} else if (j->cursor < j->end && is_digit(*j->cursor)) {
		while (j->cursor < j->end && is_digit(*j->cursor)) j->cursor++;
	} else {
		fail(j, "a number is wrong");
		return;
	}
	if (j->cursor < j->end && *j->cursor == '.') {
		j->cursor++;
		if (j->cursor >= j->end || !is_digit(*j->cursor)) {
			fail(j, "a digit must follow the decimal point");
			return;
		}
		while (j->cursor < j->end && is_digit(*j->cursor)) j->cursor++;
	}
	if (j->cursor < j->end && (*j->cursor == 'e' || *j->cursor == 'E')) {
		j->cursor++;
		if (j->cursor < j->end && (*j->cursor == '+' || *j->cursor == '-')) j->cursor++;
		if (j->cursor >= j->end || !is_digit(*j->cursor)) {
			fail(j, "a digit must follow the exponent");
			return;
		}
		while (j->cursor < j->end && is_digit(*j->cursor)) j->cursor++;
	}
	put(j, begin, (size_t)(j->cursor - begin));
}

static void literal(Json* j, const char* word) {
	size_t length = strlen(word);
	if ((size_t)(j->end - j->cursor) < length || memcmp(j->cursor, word, length) != 0) {
		fail(j, "unexpected text (not a value)");
		return;
	}
	put(j, word, length);
	j->cursor += length;
}

static void value(Json* j, int depth);

/* An object or an array: { "key": value, ... } or [ value, ... ] */
static void container(Json* j, int depth) {
	char close = *j->cursor == '{' ? '}' : ']';
	int object = close == '}', count = 0;
	if (depth >= MAX_DEPTH) {
		fail(j, "nested too deep");
		return;
	}
	put(j, j->cursor, 1);
	j->cursor++;
	skip_space(j);
	if (j->cursor < j->end && *j->cursor == close) {
		j->cursor++;
		put(j, &close, 1);
		return;
	}
	while (!j->problem) {
		if (count++) put(j, ",", 1);
		newline(j, depth + 1);
		skip_space(j);
		if (object) {
			if (j->cursor >= j->end || *j->cursor != '"') {
				fail(j, "expected a key (a string)");
				return;
			}
			string(j);
			skip_space(j);
			if (j->cursor >= j->end || *j->cursor != ':') {
				fail(j, "expected ':' after the key");
				return;
			}
			j->cursor++;
			put(j, ": ", 2);
			skip_space(j);
		}
		value(j, depth + 1);
		skip_space(j);
		if (j->cursor < j->end && *j->cursor == ',') {
			j->cursor++;
			continue;
		}
		if (j->cursor < j->end && *j->cursor == close) {
			j->cursor++;
			newline(j, depth);
			put(j, &close, 1);
			return;
		}
		fail(j, object ? "expected ',' or '}'" : "expected ',' or ']'");
	}
}

static void value(Json* j, int depth) {
	skip_space(j);
	if (j->problem) return;
	if (j->cursor >= j->end) {
		fail(j, "a value is missing");
		return;
	}
	switch (*j->cursor) {
	case '{':
	case '[': container(j, depth); break;
	case '"': string(j); break;
	case 't': literal(j, "true"); break;
	case 'f': literal(j, "false"); break;
	case 'n': literal(j, "null"); break;
	default:
		if (*j->cursor == '-' || is_digit(*j->cursor)) number(j);
		else fail(j, "unexpected character (not a value)");
	}
}

char* json_pretty(const char* text, size_t length, char* error, size_t error_size) {
	Json j;
	memset(&j, 0, sizeof(j));
	j.start = j.cursor = text;
	j.end = text + length;
	/* a UTF-8 byte order mark is tolerated */
	if (length >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) j.cursor += 3;
	value(&j, 0);
	skip_space(&j);
	if (!j.problem && j.cursor < j.end) fail(&j, "unexpected text after the value");
	if (j.problem) {
		int line = 1, column = 1;
		const char* c;
		for (c = j.start; c < j.problem_at && c < j.end; c++) {
			if (*c == '\n') {
				line++;
				column = 1;
			} else if (((unsigned char)*c & 0xC0) != 0x80) {
				column++;
			}
		}
		if (error && error_size) snprintf(error, error_size, "line %d, column %d: %s", line, column, j.problem);
		free(j.out);
		return NULL;
	}
	if (!j.out) put(&j, "", 0);
	return j.out;
}
