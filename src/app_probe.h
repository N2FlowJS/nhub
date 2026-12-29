#ifndef NHUB_APP_PROBE_H
#define NHUB_APP_PROBE_H

#include "nhub.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

static inline bool nhub_probe_is_regular_file(const char *path) {
  if (!path || path[0] == '\0') return false;
#ifdef _WIN32
  struct _stat sb;
  return (_stat(path, &sb) == 0) && ((sb.st_mode & _S_IFMT) == _S_IFREG);
#else
  struct stat sb;
  return (stat(path, &sb) == 0) && S_ISREG(sb.st_mode);
#endif
}

static inline bool nhub_probe_regular_file_size(const char *path, uint64_t *out_size) {
  if (out_size) *out_size = 0ULL;
  if (!path || path[0] == '\0') return false;
#ifdef _WIN32
  struct _stat64 sb;
  if (_stat64(path, &sb) != 0 || ((sb.st_mode & _S_IFMT) != _S_IFREG) || sb.st_size < 0) {
    return false;
  }
  if (out_size) *out_size = (uint64_t)sb.st_size;
#else
  struct stat sb;
  if (stat(path, &sb) != 0 || !S_ISREG(sb.st_mode) || sb.st_size < 0) {
    return false;
  }
  if (out_size) *out_size = (uint64_t)sb.st_size;
#endif
  return true;
}

static inline bool nhub_probe_join_path(const char *dir, const char *name, char *out, size_t cap) {
  if (!dir || dir[0] == '\0' || !name || name[0] == '\0' || !out || cap == 0U) return false;
  size_t dlen = strlen(dir);
  bool has_sep = (dir[dlen - 1U] == '/' || dir[dlen - 1U] == '\\');
#ifdef _WIN32
  const char sep = '\\';
#else
  const char sep = '/';
#endif
  int n = has_sep ? snprintf(out, cap, "%s%s", dir, name)
                  : snprintf(out, cap, "%s%c%s", dir, sep, name);
  return n > 0 && (size_t)n < cap;
}

static inline bool nhub_probe_executable_dir(char *out, size_t cap) {
  if (!out || cap == 0U) return false;
  out[0] = '\0';
#ifdef _WIN32
  char buf[1024];
  DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)(sizeof(buf) - 1U));
  if (n > 0U && n < sizeof(buf)) {
    buf[n] = '\0';
    char *s1 = strrchr(buf, '\\');
    char *s2 = strrchr(buf, '/');
    char *sep = (s2 && (!s1 || s2 > s1)) ? s2 : s1;
    if (sep && (size_t)(sep - buf) < cap) {
      size_t len = (size_t)(sep - buf);
      memcpy(out, buf, len);
      out[len] = '\0';
      return true;
    }
  }
#else
  char buf[1024];
  ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1U);
  if (n > 0) {
    buf[(size_t)n] = '\0';
    char *sep = strrchr(buf, '/');
    if (sep && (size_t)(sep - buf) < cap) {
      size_t len = (size_t)(sep - buf);
      memcpy(out, buf, len);
      out[len] = '\0';
      return true;
    }
  }
#endif
  return false;
}

static inline void nhub_probe_default_registry(char *out, size_t cap) {
  if (!out || cap == 0U) return;
  if (nhub_probe_is_regular_file("registry/apps.json")) {
    snprintf(out, cap, "%s", "registry/apps.json");
    return;
  }
  char exe_dir[1024];
  bool has_exe = nhub_probe_executable_dir(exe_dir, sizeof(exe_dir));
  const char *cands[4] = {NULL, NULL, NULL, NULL};
  char b0[1100], b1[1100], b2[1100];
  size_t cnt = 0U;
#ifdef _WIN32
  if (has_exe) {
    if (snprintf(b0, sizeof(b0), "%s\\..\\share\\nhub\\apps.json", exe_dir) > 0) cands[cnt++] = b0;
    if (snprintf(b1, sizeof(b1), "%s\\registry\\apps.json", exe_dir) > 0) cands[cnt++] = b1;
  }
  const char *local_app = getenv("LOCALAPPDATA");
  if (local_app && local_app[0] != '\0') {
    if (snprintf(b2, sizeof(b2), "%s\\nhub\\share\\nhub\\apps.json", local_app) > 0) cands[cnt++] = b2;
  }
#else
  if (has_exe) {
    if (snprintf(b0, sizeof(b0), "%s/../share/nhub/apps.json", exe_dir) > 0) cands[cnt++] = b0;
    if (snprintf(b1, sizeof(b1), "%s/registry/apps.json", exe_dir) > 0) cands[cnt++] = b1;
  }
  (void)b2;
  cands[cnt++] = "/usr/local/share/nhub/apps.json";
  cands[cnt++] = "/usr/share/nhub/apps.json";
#endif
  for (size_t i = 0U; i < cnt; i++) {
    if (cands[i] && nhub_probe_is_regular_file(cands[i])) {
      snprintf(out, cap, "%s", cands[i]);
      return;
    }
  }
  snprintf(out, cap, "%s", "registry/apps.json");
}

static inline bool nhub_probe_is_studio_bin(const char *bname) {
  return bname && bname[0] != '\0' && strstr(bname, "-studio") != NULL;
}

static inline bool nhub_probe_is_daemon_bin(const char *app_id, const char *bname) {
  if (!app_id || app_id[0] == '\0' || !bname || bname[0] == '\0') return false;
  if (strstr(bname, "-studio") != NULL ||
      strstr(bname, "-cli") != NULL ||
      strstr(bname, "-mcp") != NULL ||
      strstr(bname, "-backup") != NULL) {
    return false;
  }
  size_t idlen = strlen(app_id);
  if (strncmp(bname, app_id, idlen) != 0) return false;
  return strcmp(bname + idlen, "d") == 0 || strcmp(bname + idlen, "d.exe") == 0;
}

static inline bool nhub_probe_any_app_bin(const nhub_registry_app_t *a, const char *dir, bool is_windows) {
  if (!a || !dir || dir[0] == '\0') return false;
  size_t n = is_windows ? a->windows_bin_count : a->linux_bin_count;
  for (size_t i = 0U; i < n; i++) {
    const char *bname = is_windows ? a->windows_bins[i] : a->linux_bins[i];
    char full[1100];
    if (nhub_probe_join_path(dir, bname, full, sizeof(full)) && nhub_probe_is_regular_file(full)) {
      return true;
    }
  }
  return false;
}

static inline bool nhub_probe_find_in_path(
    const nhub_registry_app_t *a,
    bool is_windows,
    char *out_dir,
    size_t cap) {
  if (!a || !out_dir || cap == 0U) return false;
  const char *env_path = getenv("PATH");
  if (!env_path || env_path[0] == '\0') return false;
#ifdef _WIN32
  const char list_sep = ';';
#else
  const char list_sep = ':';
#endif
  const char *p = env_path;
  while (*p != '\0') {
    const char *end = strchr(p, list_sep);
    size_t seglen = end ? (size_t)(end - p) : strlen(p);
    if (seglen > 0U && seglen < 1024U) {
      char seg[1024];
      memcpy(seg, p, seglen);
      seg[seglen] = '\0';
      if (nhub_probe_any_app_bin(a, seg, is_windows)) {
        int wr = snprintf(out_dir, cap, "%s", seg);
        if (wr > 0 && (size_t)wr < cap) return true;
      }
    }
    if (!end) break;
    p = end + 1;
  }
  return false;
}

static inline void nhub_probe_resolve_app_bin_dir(
    const nhub_registry_app_t *a,
    const char *primary_dir,
    bool is_windows,
    bool allow_prefix_fallback,
    char *out_dir,
    size_t cap) {
  if (!out_dir || cap == 0U) return;
  const char *base = (primary_dir && primary_dir[0] != '\0') ? primary_dir : ".";
  snprintf(out_dir, cap, "%s", base);
  if (!a || nhub_probe_any_app_bin(a, base, is_windows) || !allow_prefix_fallback) {
    return;
  }
  char exe_dir[1024];
  bool has_exe = nhub_probe_executable_dir(exe_dir, sizeof(exe_dir));
  char cand[1200];
#ifdef _WIN32
  const char *local_app = getenv("LOCALAPPDATA");
  if (local_app && local_app[0] != '\0' &&
      snprintf(cand, sizeof(cand), "%s\\%s\\bin", local_app, a->id) > 0 &&
      nhub_probe_any_app_bin(a, cand, is_windows)) {
    snprintf(out_dir, cap, "%s", cand);
    return;
  }
  if (has_exe &&
      snprintf(cand, sizeof(cand), "%s\\..\\..\\%s\\bin", exe_dir, a->id) > 0 &&
      nhub_probe_any_app_bin(a, cand, is_windows)) {
    snprintf(out_dir, cap, "%s", cand);
    return;
  }
  if (nhub_probe_find_in_path(a, is_windows, out_dir, cap)) {
    return;
  }
  if (local_app && local_app[0] != '\0' &&
      snprintf(cand, sizeof(cand), "%s\\Programs\\%s\\bin", local_app, a->id) > 0 &&
      nhub_probe_any_app_bin(a, cand, is_windows)) {
    snprintf(out_dir, cap, "%s", cand);
    return;
  }
#else
  const char *home = getenv("HOME");
  if (home && home[0] != '\0' &&
      snprintf(cand, sizeof(cand), "%s/.local/share/%s/bin", home, a->id) > 0 &&
      nhub_probe_any_app_bin(a, cand, is_windows)) {
    snprintf(out_dir, cap, "%s", cand);
    return;
  }
  if (has_exe &&
      snprintf(cand, sizeof(cand), "%s/../../%s/bin", exe_dir, a->id) > 0 &&
      nhub_probe_any_app_bin(a, cand, is_windows)) {
    snprintf(out_dir, cap, "%s", cand);
    return;
  }
  if (nhub_probe_find_in_path(a, is_windows, out_dir, cap)) {
    return;
  }
#endif
}

static inline void nhub_probe_app_roles(
    const nhub_registry_app_t *a,
    const char *app_dir,
    bool is_windows,
    size_t *out_installed,
    char *out_studio_bin,
    size_t studio_cap,
    char *out_daemon_bin,
    size_t daemon_cap) {
  if (out_installed) *out_installed = 0U;
  if (out_studio_bin && studio_cap > 0U) out_studio_bin[0] = '\0';
  if (out_daemon_bin && daemon_cap > 0U) out_daemon_bin[0] = '\0';
  if (!a || !app_dir) return;
  size_t total = is_windows ? a->windows_bin_count : a->linux_bin_count;
  size_t found = 0U;
  for (size_t i = 0U; i < total; i++) {
    const char *bname = is_windows ? a->windows_bins[i] : a->linux_bins[i];
    char full[1100];
    if (nhub_probe_join_path(app_dir, bname, full, sizeof(full)) && nhub_probe_is_regular_file(full)) {
      found++;
      if (out_studio_bin && out_studio_bin[0] == '\0' && nhub_probe_is_studio_bin(bname)) {
        snprintf(out_studio_bin, studio_cap, "%s", bname);
      }
      if (out_daemon_bin && out_daemon_bin[0] == '\0' && nhub_probe_is_daemon_bin(a->id, bname)) {
        snprintf(out_daemon_bin, daemon_cap, "%s", bname);
      }
    }
  }
  if (out_installed) *out_installed = found;
}

#endif /* NHUB_APP_PROBE_H */
