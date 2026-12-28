#ifndef NHUB_JSON_MIN_H
#define NHUB_JSON_MIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct nhub_json_cursor {
  const char *p;
} nhub_json_cursor_t;

void nhub_json_skip_ws(nhub_json_cursor_t *c);
bool nhub_json_parse_string(nhub_json_cursor_t *c, char *out, size_t cap);
bool nhub_json_parse_u64(nhub_json_cursor_t *c, uint64_t *out);
bool nhub_json_parse_bool(nhub_json_cursor_t *c, bool *out);
bool nhub_json_skip_value(nhub_json_cursor_t *c, int depth);

#endif /* NHUB_JSON_MIN_H */
