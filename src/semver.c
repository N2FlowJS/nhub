#include "nhub.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static void parse_semver_triplet(const char *s, long out[3]) {
  out[0] = out[1] = out[2] = 0L;
  if (!s) {
    return;
  }
  while (*s == ' ' || *s == '\t') {
    s++;
  }
  if (*s == 'v' || *s == 'V') {
    s++;
  }
  for (int i = 0; i < 3 && *s != '\0'; i++) {
    if (!isdigit((unsigned char)*s)) {
      break;
    }
    char *end = NULL;
    out[i] = strtol(s, &end, 10);
    s = end;
    if (*s == '.') {
      s++;
    } else {
      break;
    }
  }
}

int nhub_cmp_semver(const char *a, const char *b) {
  long va[3];
  long vb[3];
  parse_semver_triplet(a, va);
  parse_semver_triplet(b, vb);
  for (int i = 0; i < 3; i++) {
    if (va[i] < vb[i]) return -1;
    if (va[i] > vb[i]) return 1;
  }
  return 0;
}

bool nhub_is_update_available(const char *current, const char *latest) {
  return nhub_cmp_semver(current, latest) < 0;
}

static const nhub_app_entry_t k_apps[] = {
    {"nbase", "N2FlowJS/nbase", 1307U, "Pure C11/C++17 vector, graph & BM25 full-text engine"},
    {"nflow", "N2FlowJS/nflow", 8787U, "Pure C11 AI Gateway, semantic cache & eval control plane"},
};

const nhub_app_entry_t *nhub_builtin_apps(size_t *out_count) {
  if (out_count) {
    *out_count = sizeof(k_apps) / sizeof(k_apps[0]);
  }
  return k_apps;
}

const nhub_app_entry_t *nhub_find_app(const char *id) {
  if (!id || id[0] == '\0') {
    return NULL;
  }
  size_t count = sizeof(k_apps) / sizeof(k_apps[0]);
  for (size_t i = 0U; i < count; i++) {
    if (strcmp(k_apps[i].id, id) == 0) {
      return &k_apps[i];
    }
  }
  return NULL;
}
