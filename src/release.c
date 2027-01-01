#include "nhub.h"
#include "json_min.h"
#include "release_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool is_safe_segment_char(unsigned char ch, bool allow_plus) {
  return isalnum(ch) || ch == '.' || ch == '_' || ch == '-' || (allow_plus && ch == '+');
}

bool nhub_valid_repo(const char *repo) {
  if (!repo || repo[0] == '\0') {
    return false;
  }
  size_t len = strlen(repo);
  if (len < 3U || len > 128U || strstr(repo, "..") != NULL) {
    return false;
  }
  const char *slash = strchr(repo, '/');
  if (!slash || slash == repo || slash[1] == '\0' || strchr(slash + 1, '/') != NULL) {
    return false;
  }
  if ((slash - repo == 1 && repo[0] == '.') || strcmp(slash + 1, ".") == 0) {
    return false;
  }
  for (const char *p = repo; *p != '\0'; p++) {
    if (*p == '/') {
      continue;
    }
    if (!is_safe_segment_char((unsigned char)*p, false)) {
      return false;
    }
  }
  return true;
}

bool nhub_valid_asset_name(const char *name) {
  if (!name || name[0] == '\0' || strcmp(name, ".") == 0) {
    return false;
  }
  size_t len = strlen(name);
  if (len > 128U || strstr(name, "..") != NULL) {
    return false;
  }
  for (const char *p = name; *p != '\0'; p++) {
    if (!is_safe_segment_char((unsigned char)*p, false)) {
      return false;
    }
  }
  return true;
}

bool nhub_valid_tag(const char *tag) {
  if (!tag || tag[0] == '\0' || strcmp(tag, ".") == 0) {
    return false;
  }
  size_t len = strlen(tag);
  if (len > 64U || strstr(tag, "..") != NULL) {
    return false;
  }
  for (const char *p = tag; *p != '\0'; p++) {
    if (!is_safe_segment_char((unsigned char)*p, true)) {
      return false;
    }
  }
  return true;
}

static bool is_hex_pair_ci(const char *s, char a, char b_lower) {
  char c1 = (char)tolower((unsigned char)s[0]);
  char c2 = (char)tolower((unsigned char)s[1]);
  return c1 == a && c2 == b_lower;
}

bool nhub_valid_github_url(const char *url) {
  if (!url || url[0] == '\0') {
    return false;
  }
  size_t len = strlen(url);
  if (len > 512U || strstr(url, "..") != NULL || strstr(url, "/./") != NULL) {
    return false;
  }
  if (len >= 2U && strcmp(url + len - 2U, "/.") == 0) {
    return false;
  }
  for (size_t i = 0U; i + 2U < len; i++) {
    if (url[i] == '%' &&
        (is_hex_pair_ci(url + i + 1U, '2', 'e') ||
         is_hex_pair_ci(url + i + 1U, '2', 'f') ||
         is_hex_pair_ci(url + i + 1U, '5', 'c'))) {
      return false;
    }
  }
  size_t origin_len = 0U;
  if (strncmp(url, "https://github.com/", 19U) == 0) {
    origin_len = 19U;
  } else if (strncmp(url, "https://objects.githubusercontent.com/", 38U) == 0) {
    origin_len = 38U;
  } else if (strncmp(url, "https://release-assets.githubusercontent.com/", 45U) == 0) {
    origin_len = 45U;
  } else if (strncmp(url, "https://api.github.com/", 23U) == 0) {
    origin_len = 23U;
  } else {
    return false;
  }
  if (url[origin_len] == '\0' || url[origin_len] == '?' || url[origin_len] == '#') {
    return false;
  }
  for (const char *p = url; *p != '\0'; p++) {
    unsigned char ch = (unsigned char)*p;
    if (ch <= 32U || ch >= 127U ||
        ch == '\'' || ch == '"' || ch == '`' || ch == '$' || ch == ';' ||
        ch == '|' || ch == '&' || ch == '<' || ch == '>' || ch == '\\') {
      return false;
    }
  }
  return true;
}

bool nhub_build_release_urls(
    const char *repo,
    const char *tag,
    const char *asset_name,
    char *out_release_url,
    size_t release_cap,
    char *out_download_url,
    size_t download_cap,
    char *out_checksums_url,
    size_t checksums_cap) {
  if (out_release_url && release_cap > 0U) {
    out_release_url[0] = '\0';
  }
  if (out_download_url && download_cap > 0U) {
    out_download_url[0] = '\0';
  }
  if (out_checksums_url && checksums_cap > 0U) {
    out_checksums_url[0] = '\0';
  }
  if (!nhub_valid_repo(repo) || !nhub_valid_tag(tag) || !nhub_valid_asset_name(asset_name)) {
    return false;
  }
  if (out_release_url && release_cap > 0U) {
    int n = snprintf(out_release_url, release_cap, "https://github.com/%s/releases/tag/%s", repo, tag);
    if (n < 0 || (size_t)n >= release_cap || !nhub_valid_github_url(out_release_url)) {
      out_release_url[0] = '\0';
      return false;
    }
  }
  if (out_download_url && download_cap > 0U) {
    int n = snprintf(out_download_url, download_cap, "https://github.com/%s/releases/download/%s/%s", repo, tag, asset_name);
    if (n < 0 || (size_t)n >= download_cap || !nhub_valid_github_url(out_download_url)) {
      if (out_release_url && release_cap > 0U) out_release_url[0] = '\0';
      out_download_url[0] = '\0';
      return false;
    }
  }
  if (out_checksums_url && checksums_cap > 0U) {
    int n = snprintf(out_checksums_url, checksums_cap, "https://github.com/%s/releases/download/%s/SHA256SUMS.txt", repo, tag);
    if (n < 0 || (size_t)n >= checksums_cap || !nhub_valid_github_url(out_checksums_url)) {
      if (out_release_url && release_cap > 0U) out_release_url[0] = '\0';
      if (out_download_url && download_cap > 0U) out_download_url[0] = '\0';
      out_checksums_url[0] = '\0';
      return false;
    }
  }
  return true;
}

bool nhub_build_api_release_url(
    const char *repo,
    const char *tag_or_null,
    char *out_url,
    size_t out_cap) {
  if (!out_url || out_cap == 0U || !nhub_valid_repo(repo)) {
    return false;
  }
  int n = -1;
  if (tag_or_null && tag_or_null[0] != '\0') {
    if (!nhub_valid_tag(tag_or_null)) {
      out_url[0] = '\0';
      return false;
    }
    n = snprintf(out_url, out_cap, "https://api.github.com/repos/%s/releases/tags/%s", repo, tag_or_null);
  } else {
    n = snprintf(out_url, out_cap, "https://api.github.com/repos/%s/releases/latest", repo);
  }
  if (n < 0 || (size_t)n >= out_cap || !nhub_valid_github_url(out_url)) {
    out_url[0] = '\0';
    return false;
  }
  return true;
}

static bool append_release_asset(
    nhub_release_assets_info_t *list,
    size_t *cap,
    const char *name,
    const char *url,
    uint64_t sz) {
  if (!list || !cap || list->asset_count >= NHUB_MAX_RELEASE_ASSETS) {
    return false;
  }
  if (list->asset_count == *cap) {
    size_t next_cap = (*cap == 0U) ? 8U : (*cap * 2U);
    if (next_cap > NHUB_MAX_RELEASE_ASSETS) {
      next_cap = NHUB_MAX_RELEASE_ASSETS;
    }
    nhub_release_asset_t *next = (nhub_release_asset_t *)realloc(
        list->assets, next_cap * sizeof(nhub_release_asset_t));
    if (!next) {
      return false;
    }
    list->assets = next;
    *cap = next_cap;
  }
  nhub_release_asset_t *slot = &list->assets[list->asset_count++];
  memset(slot, 0, sizeof(*slot));
  snprintf(slot->name, sizeof(slot->name), "%s", name);
  snprintf(slot->download_url, sizeof(slot->download_url), "%s", url);
  slot->size = sz;
  return true;
}

static bool parse_release_asset(
    nhub_json_cursor_t *c,
    const char *target_asset,
    nhub_release_info_t *info,
    nhub_release_assets_info_t *list,
    size_t *list_cap) {
  nhub_json_skip_ws(c);
  if (*c->p != '{') {
    return false;
  }
  c->p++;
  nhub_json_skip_ws(c);
  if (*c->p == '}') {
    c->p++;
    return true;
  }

  char name[129] = "";
  char url[513] = "";
  uint64_t sz = 0ULL;
  bool has_name = false;
  bool has_url = false;

  for (;;) {
    char key[64];
    if (!nhub_json_parse_string(c, key, sizeof(key))) {
      return false;
    }
    nhub_json_skip_ws(c);
    if (*c->p != ':') {
      return false;
    }
    c->p++;
    if (strcmp(key, "name") == 0) {
      if (!nhub_json_parse_string(c, name, sizeof(name))) {
        return false;
      }
      has_name = true;
    } else if (strcmp(key, "browser_download_url") == 0) {
      if (!nhub_json_parse_string(c, url, sizeof(url))) {
        return false;
      }
      has_url = true;
    } else if (strcmp(key, "size") == 0) {
      if (!nhub_json_parse_u64(c, &sz)) {
        return false;
      }
    } else {
      if (!nhub_json_skip_value(c, 1)) {
        return false;
      }
    }
    nhub_json_skip_ws(c);
    if (*c->p == ',') {
      c->p++;
      continue;
    }
    if (*c->p == '}') {
      c->p++;
      break;
    }
    return false;
  }

  if (info && target_asset && has_name && has_url) {
    if (strcmp(name, target_asset) == 0) {
      if (!nhub_valid_github_url(url)) {
        return false;
      }
      snprintf(info->download_url, sizeof(info->download_url), "%s", url);
      info->asset_size = sz;
    } else if (strcmp(name, "SHA256SUMS.txt") == 0 ||
               (strcmp(name, "SHA256SUMS") == 0 && info->checksums_url[0] == '\0')) {
      if (!nhub_valid_github_url(url)) {
        return false;
      }
      snprintf(info->checksums_url, sizeof(info->checksums_url), "%s", url);
    }
  }
  if (list && (has_name || has_url)) {
    if (!has_name || !has_url || !nhub_valid_asset_name(name) || !nhub_valid_github_url(url)) {
      return false;
    }
    if (!append_release_asset(list, list_cap, name, url, sz)) {
      return false;
    }
  }
  return true;
}

static bool parse_release_assets_array(
    nhub_json_cursor_t *c,
    const char *target_asset,
    nhub_release_info_t *info,
    nhub_release_assets_info_t *list) {
  nhub_json_skip_ws(c);
  if (*c->p != '[') {
    return false;
  }
  c->p++;
  nhub_json_skip_ws(c);
  if (*c->p == ']') {
    c->p++;
    return true;
  }
  size_t cap = 0U;
  for (;;) {
    if (!parse_release_asset(c, target_asset, info, list, &cap)) {
      return false;
    }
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

static bool parse_release_document(
    const char *json_text,
    const char *target_asset,
    nhub_release_info_t *out_info,
    nhub_release_assets_info_t *out_list) {
  if (!json_text || (!out_info && !out_list)) {
    return false;
  }
  nhub_json_cursor_t cur = {json_text};
  nhub_json_skip_ws(&cur);
  if (*cur.p != '{') {
    return false;
  }
  cur.p++;
  nhub_json_skip_ws(&cur);
  if (*cur.p == '}') {
    return false;
  }

  for (;;) {
    char key[64];
    if (!nhub_json_parse_string(&cur, key, sizeof(key))) {
      return false;
    }
    nhub_json_skip_ws(&cur);
    if (*cur.p != ':') {
      return false;
    }
    cur.p++;
    if (strcmp(key, "tag_name") == 0) {
      char *dst = out_info ? out_info->tag_name : out_list->tag_name;
      size_t cap = out_info ? sizeof(out_info->tag_name) : sizeof(out_list->tag_name);
      if (!nhub_json_parse_string(&cur, dst, cap) || !nhub_valid_tag(dst)) {
        return false;
      }
    } else if (strcmp(key, "html_url") == 0) {
      char *dst = out_info ? out_info->html_url : out_list->html_url;
      size_t cap = out_info ? sizeof(out_info->html_url) : sizeof(out_list->html_url);
      if (!nhub_json_parse_string(&cur, dst, cap) || !nhub_valid_github_url(dst)) {
        return false;
      }
    } else if (strcmp(key, "draft") == 0) {
      bool *dst = out_info ? &out_info->draft : &out_list->draft;
      if (!nhub_json_parse_bool(&cur, dst)) {
        return false;
      }
    } else if (strcmp(key, "prerelease") == 0) {
      bool *dst = out_info ? &out_info->prerelease : &out_list->prerelease;
      if (!nhub_json_parse_bool(&cur, dst)) {
        return false;
      }
    } else if (strcmp(key, "assets") == 0) {
      if (!parse_release_assets_array(&cur, target_asset, out_info, out_list)) {
        return false;
      }
    } else {
      if (!nhub_json_skip_value(&cur, 1)) {
        return false;
      }
    }
    nhub_json_skip_ws(&cur);
    if (*cur.p == ',') {
      cur.p++;
      continue;
    }
    if (*cur.p == '}') {
      cur.p++;
      break;
    }
    return false;
  }

  nhub_json_skip_ws(&cur);
  if (*cur.p != '\0') {
    return false;
  }
  if (out_info) {
    return out_info->tag_name[0] != '\0' && out_info->download_url[0] != '\0';
  }
  return out_list->tag_name[0] != '\0';
}

bool nhub_parse_release_json(
    const char *json_text,
    const char *asset_name,
    nhub_release_info_t *out_info) {
  if (!json_text || !nhub_valid_asset_name(asset_name) || !out_info) {
    return false;
  }
  memset(out_info, 0, sizeof(*out_info));
  return parse_release_document(json_text, asset_name, out_info, NULL);
}

bool nhub_parse_release_assets(
    const char *json_text,
    nhub_release_assets_info_t *out_info) {
  if (!json_text || !out_info) {
    return false;
  }
  memset(out_info, 0, sizeof(*out_info));
  if (!parse_release_document(json_text, NULL, NULL, out_info)) {
    nhub_release_assets_free(out_info);
    return false;
  }
  return true;
}

void nhub_release_assets_free(nhub_release_assets_info_t *info) {
  if (!info) {
    return;
  }
  free(info->assets);
  info->assets = NULL;
  info->asset_count = 0U;
}
