#ifndef APP_JSON_PRETTY_H
#define APP_JSON_PRETTY_H

#include <stddef.h>

/*
 * Checks a JSON text (RFC 8259; any value at the top, as NSJSONSerialization
 * with FragmentsAllowed) and writes it again, indented by two spaces.
 * Strings and numbers are copied as they came; the order of the keys is kept.
 *
 * Returns a new string (free it), or NULL with a message in `error`
 * ("line 3, column 14: expected ',' or '}'").
 *
 * For the systems whose HTTP stack has no JSON of its own (Windows: WinHTTP).
 */
char* json_pretty(const char* text, size_t length, char* error, size_t error_size);

#endif
