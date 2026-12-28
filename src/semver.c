#include "nhub.h"
#include "semver_internal.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool parse_semver_idents(const char **ps, bool stop_at_plus) {
  const char *s = *ps;
  bool need_ident = true;
  while (*s != '\0' && *s != ' ' && *s != '\t' && !(stop_at_plus && *s == '+')) {
    if (*s == '.') {
      if (need_ident) {
        return false;
      }
      need_ident = true;
    } else if (isalnum((unsigned char)*s) || *s == '-') {
      need_ident = false;
    } else {
      return false;
    }
    s++;
  }
  if (need_ident) {
    return false;
  }
  *ps = s;
  return true;
}

static bool parse_semver_strict(const char *s, long out[3], const char **out_pre, size_t *out_pre_len) {
  out[0] = out[1] = out[2] = 0L;
  *out_pre = NULL;
  *out_pre_len = 0U;
  if (!s) {
    return false;
  }
  while (*s == ' ' || *s == '\t') {
    s++;
  }
  if (*s == 'v' || *s == 'V') {
    s++;
  }
  for (int i = 0; i < 3; i++) {
    if (!isdigit((unsigned char)*s)) {
      return false;
    }
    uint64_t val = 0U;
    while (isdigit((unsigned char)*s)) {
      val = val * (uint64_t)10U + (uint64_t)(unsigned char)(*s - '0');
      if (val > (uint64_t)2147483647U) {
        return false;
      }
      s++;
    }
    out[i] = (long)val;
    if (*s == '.') {
      if (i == 2) {
        return false;
      }
      s++;
    } else {
      break;
    }
  }
  if (*s == '-') {
    s++;
    const char *start = s;
    if (!parse_semver_idents(&s, true)) {
      return false;
    }
    *out_pre = start;
    *out_pre_len = (size_t)(s - start);
  }
  if (*s == '+') {
    s++;
    if (!parse_semver_idents(&s, false)) {
      return false;
    }
  }
  while (*s == ' ' || *s == '\t') {
    s++;
  }
  return *s == '\0';
}

static void parse_semver(const char *s, long out[3], const char **out_pre, size_t *out_pre_len) {
  if (!parse_semver_strict(s, out, out_pre, out_pre_len)) {
    out[0] = out[1] = out[2] = 0L;
    *out_pre = NULL;
    *out_pre_len = 0U;
  }
}

bool nhub_semver_is_valid(const char *s) {
  long v[3];
  const char *pre = NULL;
  size_t pre_len = 0U;
  return parse_semver_strict(s, v, &pre, &pre_len);
}

static bool ident_is_numeric(const char *s, size_t len) {
  if (len == 0U) {
    return false;
  }
  for (size_t i = 0U; i < len; i++) {
    if (!isdigit((unsigned char)s[i])) {
      return false;
    }
  }
  return true;
}

static int cmp_prerelease_ident(const char *a, size_t alen, const char *b, size_t blen) {
  bool anum = ident_is_numeric(a, alen);
  bool bnum = ident_is_numeric(b, blen);
  if (anum && bnum) {
    size_t ai = 0U;
    size_t bi = 0U;
    while (ai < alen && a[ai] == '0') ai++;
    while (bi < blen && b[bi] == '0') bi++;
    size_t adig = alen - ai;
    size_t bdig = blen - bi;
    if (adig != bdig) {
      return (adig < bdig) ? -1 : 1;
    }
    for (size_t i = 0U; i < adig; i++) {
      if (a[ai + i] != b[bi + i]) {
        return ((unsigned char)a[ai + i] < (unsigned char)b[bi + i]) ? -1 : 1;
      }
    }
    return 0;
  }
  if (anum != bnum) {
    return anum ? -1 : 1;
  }
  size_t min_len = (alen < blen) ? alen : blen;
  for (size_t i = 0U; i < min_len; i++) {
    if (a[i] != b[i]) {
      return ((unsigned char)a[i] < (unsigned char)b[i]) ? -1 : 1;
    }
  }
  if (alen != blen) {
    return (alen < blen) ? -1 : 1;
  }
  return 0;
}

static int cmp_prerelease(const char *a, size_t alen, const char *b, size_t blen) {
  size_t ia = 0U;
  size_t ib = 0U;
  while (ia < alen && ib < blen) {
    size_t sa = ia;
    while (ia < alen && a[ia] != '.') ia++;
    size_t sb = ib;
    while (ib < blen && b[ib] != '.') ib++;
    int c = cmp_prerelease_ident(a + sa, ia - sa, b + sb, ib - sb);
    if (c != 0) {
      return c;
    }
    if (ia < alen && a[ia] == '.') ia++;
    if (ib < blen && b[ib] == '.') ib++;
  }
  if (ia < alen) return 1;
  if (ib < blen) return -1;
  return 0;
}

int nhub_cmp_semver(const char *a, const char *b) {
  long va[3];
  long vb[3];
  const char *pre_a = NULL;
  const char *pre_b = NULL;
  size_t pre_a_len = 0U;
  size_t pre_b_len = 0U;
  parse_semver(a, va, &pre_a, &pre_a_len);
  parse_semver(b, vb, &pre_b, &pre_b_len);
  for (int i = 0; i < 3; i++) {
    if (va[i] < vb[i]) return -1;
    if (va[i] > vb[i]) return 1;
  }
  if (pre_a_len == 0U && pre_b_len == 0U) return 0;
  if (pre_a_len > 0U && pre_b_len == 0U) return -1;
  if (pre_a_len == 0U && pre_b_len > 0U) return 1;
  return cmp_prerelease(pre_a, pre_a_len, pre_b, pre_b_len);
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
