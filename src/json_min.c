#include "json_min.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

void nhub_json_skip_ws(nhub_json_cursor_t *c) {
  while (*c->p == ' ' || *c->p == '\t' || *c->p == '\r' || *c->p == '\n') {
    c->p++;
  }
}

bool nhub_json_parse_string(nhub_json_cursor_t *c, char *out, size_t cap) {
  nhub_json_skip_ws(c);
  if (*c->p != '"') {
    return false;
  }
  c->p++;
  size_t len = 0U;
  while (*c->p != '\0' && *c->p != '"') {
    unsigned char ch = (unsigned char)*c->p;
    if (ch < 0x20U) {
      return false;
    }
    if (*c->p == '\\') {
      c->p++;
      if (*c->p == '\0') {
        return false;
      }
      char decoded = *c->p;
      switch (*c->p) {
        case '"': decoded = '"'; break;
        case '\\': decoded = '\\'; break;
        case '/': decoded = '/'; break;
        case 'b': decoded = '\b'; break;
        case 'f': decoded = '\f'; break;
        case 'n': decoded = '\n'; break;
        case 'r': decoded = '\r'; break;
        case 't': decoded = '\t'; break;
        case 'u': {
          unsigned int code = 0U;
          for (int i = 0; i < 4; i++) {
            c->p++;
            unsigned char hx = (unsigned char)*c->p;
            if (!isxdigit(hx)) {
              return false;
            }
            code <<= 4U;
            if (hx >= '0' && hx <= '9') code |= (unsigned int)(hx - '0');
            else if (hx >= 'a' && hx <= 'f') code |= (unsigned int)(hx - 'a' + 10);
            else code |= (unsigned int)(hx - 'A' + 10);
          }
          decoded = (code >= 0x20U && code < 0x7FU) ? (char)code : '?';
          break;
        }
        default:
          return false;
      }
      if (out && len + 1U < cap) {
        out[len++] = decoded;
      } else if (out) {
        return false;
      }
      c->p++;
    } else {
      if (out) {
        if (len + 1U >= cap) {
          return false;
        }
        out[len++] = *c->p;
      }
      c->p++;
    }
  }
  if (*c->p != '"') {
    return false;
  }
  c->p++;
  if (out && cap > 0U) {
    out[len] = '\0';
  }
  return true;
}

bool nhub_json_parse_u64(nhub_json_cursor_t *c, uint64_t *out) {
  nhub_json_skip_ws(c);
  if (!isdigit((unsigned char)*c->p)) {
    return false;
  }
  errno = 0;
  char *end = NULL;
  unsigned long long val = strtoull(c->p, &end, 10);
  if (errno != 0 || end == c->p) {
    return false;
  }
  if (*end == '.' || *end == 'e' || *end == 'E') {
    return false;
  }
  c->p = end;
  *out = (uint64_t)val;
  return true;
}

static bool match_json_literal(nhub_json_cursor_t *c, const char *kw, size_t len) {
  if (strncmp(c->p, kw, len) == 0 && !isalnum((unsigned char)c->p[len]) && c->p[len] != '_') {
    c->p += len;
    return true;
  }
  return false;
}

bool nhub_json_parse_bool(nhub_json_cursor_t *c, bool *out) {
  nhub_json_skip_ws(c);
  if (match_json_literal(c, "true", 4U)) {
    *out = true;
    return true;
  }
  if (match_json_literal(c, "false", 5U)) {
    *out = false;
    return true;
  }
  return false;
}

static bool skip_json_array(nhub_json_cursor_t *c, int depth) {
  if (depth > 32) return false;
  c->p++;
  nhub_json_skip_ws(c);
  if (*c->p == ']') {
    c->p++;
    return true;
  }
  for (;;) {
    if (!nhub_json_skip_value(c, depth + 1)) return false;
    nhub_json_skip_ws(c);
    if (*c->p == ',') {
      c->p++;
      continue;
    }
    if (*c->p == ']') {
      c->p++;
      return true;
    }
    return false;
  }
}

static bool skip_json_object(nhub_json_cursor_t *c, int depth) {
  if (depth > 32) return false;
  c->p++;
  nhub_json_skip_ws(c);
  if (*c->p == '}') {
    c->p++;
    return true;
  }
  for (;;) {
    if (!nhub_json_parse_string(c, NULL, 0U)) return false;
    nhub_json_skip_ws(c);
    if (*c->p != ':') return false;
    c->p++;
    if (!nhub_json_skip_value(c, depth + 1)) return false;
    nhub_json_skip_ws(c);
    if (*c->p == ',') {
      c->p++;
      continue;
    }
    if (*c->p == '}') {
      c->p++;
      return true;
    }
    return false;
  }
}

bool nhub_json_skip_value(nhub_json_cursor_t *c, int depth) {
  nhub_json_skip_ws(c);
  if (*c->p == '"') return nhub_json_parse_string(c, NULL, 0U);
  if (*c->p == '{') return skip_json_object(c, depth);
  if (*c->p == '[') return skip_json_array(c, depth);
  if (match_json_literal(c, "true", 4U)) return true;
  if (match_json_literal(c, "false", 5U)) return true;
  if (match_json_literal(c, "null", 4U)) return true;
  if (*c->p == '-' || isdigit((unsigned char)*c->p)) {
    if (*c->p == '-') c->p++;
    if (!isdigit((unsigned char)*c->p)) return false;
    while (isdigit((unsigned char)*c->p)) c->p++;
    if (*c->p == '.') {
      c->p++;
      if (!isdigit((unsigned char)*c->p)) return false;
      while (isdigit((unsigned char)*c->p)) c->p++;
    }
    if (*c->p == 'e' || *c->p == 'E') {
      c->p++;
      if (*c->p == '+' || *c->p == '-') c->p++;
      if (!isdigit((unsigned char)*c->p)) return false;
      while (isdigit((unsigned char)*c->p)) c->p++;
    }
    return true;
  }
  return false;
}
