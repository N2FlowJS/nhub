#include "nhub.h"

#include <ctype.h>
#include <stdio.h>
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

bool nhub_valid_github_url(const char *url) {
  if (!url || url[0] == '\0') {
    return false;
  }
  size_t len = strlen(url);
  if (len > 512U) {
    return false;
  }
  if (strncmp(url, "https://github.com/", 19U) != 0 &&
      strncmp(url, "https://objects.githubusercontent.com/", 38U) != 0 &&
      strncmp(url, "https://release-assets.githubusercontent.com/", 45U) != 0 &&
      strncmp(url, "https://api.github.com/", 23U) != 0) {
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
      out_download_url[0] = '\0';
      return false;
    }
  }
  if (out_checksums_url && checksums_cap > 0U) {
    int n = snprintf(out_checksums_url, checksums_cap, "https://github.com/%s/releases/download/%s/SHA256SUMS.txt", repo, tag);
    if (n < 0 || (size_t)n >= checksums_cap || !nhub_valid_github_url(out_checksums_url)) {
      out_checksums_url[0] = '\0';
      return false;
    }
  }
  return true;
}
