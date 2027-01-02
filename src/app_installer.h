#ifndef NHUB_APP_INSTALLER_H
#define NHUB_APP_INSTALLER_H

#include "nhub.h"
#include "app_probe.h"
#include "release_internal.h"
#include "semver_internal.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nhub_install_opts {
  const char *tag;                /* optional release tag (NULL => latest) */
  const char *install_dir;        /* optional install prefix (NULL => per-user default) */
  const char *local_release_json; /* optional local release.json (offline/test mode) */
  const char *local_checksums;    /* optional local SHA256SUMS.txt (offline/test mode) */
  const char *local_archive;      /* optional local archive file (offline/test mode) */
  bool is_windows;                /* target OS selection (defaults to host OS) */
} nhub_install_opts_t;

typedef struct nhub_install_result {
  bool ok;
  char app_id[64];
  char repo[129];
  char tag[65];
  char asset_name[129];
  char sha256[65];
  char install_dir[1024];
  char bin_dir[1100];
  size_t installed_bins;
  size_t target_bins;
  char error[256];
} nhub_install_result_t;

typedef struct nhub_self_update_opts {
  const char *tag;                /* optional release tag (NULL => latest) */
  const char *install_dir;        /* optional install prefix (NULL => auto-detected prefix) */
  const char *current_version;    /* optional override for current semver (NULL => NHUB_VERSION_STR) */
  bool check_only;                /* true => only check latest version without installing */
  bool force;                     /* true => reinstall even if already up to date */
  const char *local_release_json; /* optional local release.json (offline/test mode) */
  const char *local_checksums;    /* optional local SHA256SUMS.txt (offline/test mode) */
  const char *local_archive;      /* optional local archive file (offline/test mode) */
  bool is_windows;                /* target OS selection (defaults to host OS) */
} nhub_self_update_opts_t;

typedef struct nhub_self_update_result {
  bool ok;
  bool update_available;
  bool updated;
  bool restart_required;
  char current_version[65];
  char latest_tag[65];
  char asset_name[129];
  char sha256[65];
  char install_dir[1024];
  char bin_dir[1100];
  size_t installed_bins;
  size_t target_bins;
  char error[256];
} nhub_self_update_result_t;

typedef struct nhub_release_check_result {
  bool ok;
  bool update_available;
  char app_id[65];
  char repo[129];
  char current_version[65];
  char latest_tag[65];
  char html_url[513];
  char error[256];
} nhub_release_check_result_t;

static inline bool nhub_inst_ends_with_ci(const char *s, const char *suffix) {
  if (!s || !suffix) return false;
  size_t slen = strlen(s);
  size_t tlen = strlen(suffix);
  if (tlen > slen) return false;
  for (size_t i = 0U; i < tlen; i++) {
    if (tolower((unsigned char)s[slen - tlen + i]) != tolower((unsigned char)suffix[i])) {
      return false;
    }
  }
  return true;
}

static inline bool nhub_inst_contains_ci(const char *hay, const char *needle) {
  if (!hay || !needle || needle[0] == '\0') return false;
  size_t hlen = strlen(hay);
  size_t nlen = strlen(needle);
  if (nlen > hlen) return false;
  for (size_t i = 0U; i + nlen <= hlen; i++) {
    size_t j = 0U;
    while (j < nlen && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) {
      j++;
    }
    if (j == nlen) return true;
  }
  return false;
}

static inline bool nhub_inst_valid_app_id(const char *app_id) {
  if (!app_id || app_id[0] == '\0' || strlen(app_id) > 63U) return false;
  for (const char *p = app_id; *p != '\0'; p++) {
    unsigned char c = (unsigned char)*p;
    if (!(isalnum(c) || c == '-' || c == '_')) return false;
  }
  return true;
}

static inline bool nhub_install_default_prefix(const char *app_id, char *out, size_t cap) {
  if (!nhub_inst_valid_app_id(app_id) || !out || cap == 0U) return false;
#ifdef _WIN32
  const char *local_app = getenv("LOCALAPPDATA");
  if (!local_app || local_app[0] == '\0') return false;
  int n = snprintf(out, cap, "%s\\%s", local_app, app_id);
#else
  const char *home = getenv("HOME");
  if (!home || home[0] == '\0') return false;
  int n = snprintf(out, cap, "%s/.local/share/%s", home, app_id);
#endif
  return n > 0 && (size_t)n < cap;
}

static inline bool nhub_install_download_dir(const char *app_id, char *out, size_t cap) {
  if (!nhub_inst_valid_app_id(app_id) || !out || cap == 0U) return false;
#ifdef _WIN32
  const char *local_app = getenv("LOCALAPPDATA");
  if (!local_app || local_app[0] == '\0') return false;
  int n = snprintf(out, cap, "%s\\nhub\\downloads\\%s", local_app, app_id);
#else
  const char *home = getenv("HOME");
  if (!home || home[0] == '\0') return false;
  int n = snprintf(out, cap, "%s/.local/share/nhub/downloads/%s", home, app_id);
#endif
  return n > 0 && (size_t)n < cap;
}

static inline bool nhub_inst_mkdir_one(const char *path) {
  if (!path || path[0] == '\0') return false;
#ifdef _WIN32
  if (_mkdir(path) == 0 || errno == EEXIST) return true;
  DWORD attr = GetFileAttributesA(path);
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0U;
#else
  if (mkdir(path, 0755) == 0 || errno == EEXIST) return true;
  struct stat sb;
  return stat(path, &sb) == 0 && S_ISDIR(sb.st_mode);
#endif
}

static inline bool nhub_inst_mkdir_p(const char *path) {
  if (!path || path[0] == '\0') return false;
  size_t len = strlen(path);
  if (len >= 1024U) return false;
  char buf[1024];
  memcpy(buf, path, len + 1U);
  for (size_t i = 1U; i < len; i++) {
    if (buf[i] == '/' || buf[i] == '\\') {
#ifdef _WIN32
      if (i == 2U && buf[1] == ':') continue;
#endif
      char saved = buf[i];
      buf[i] = '\0';
      if (!nhub_inst_mkdir_one(buf)) return false;
      buf[i] = saved;
    }
  }
  return nhub_inst_mkdir_one(buf);
}

static inline char *nhub_inst_read_text_file(const char *path, size_t max_bytes) {
  if (!nhub_probe_is_regular_file(path)) return NULL;
  FILE *fp = fopen(path, "rb");
  if (!fp) return NULL;
  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return NULL;
  }
  long sz = ftell(fp);
  if (sz < 0 || (size_t)sz > max_bytes) {
    fclose(fp);
    return NULL;
  }
  if (fseek(fp, 0, SEEK_SET) != 0) {
    fclose(fp);
    return NULL;
  }
  size_t n = (size_t)sz;
  char *buf = (char *)malloc(n + 1U);
  if (!buf) {
    fclose(fp);
    return NULL;
  }
  size_t got = (n > 0U) ? fread(buf, 1U, n, fp) : 0U;
  fclose(fp);
  if (got != n) {
    free(buf);
    return NULL;
  }
  buf[n] = '\0';
  return buf;
}

/* Select an extractable per-user archive asset (.tar.gz on Linux, .zip on Windows). */
static inline const nhub_release_asset_t *nhub_install_select_archive_asset(
    const nhub_release_asset_t *assets,
    size_t count,
    bool is_windows) {
  if (!assets || count == 0U) return NULL;
  const nhub_release_asset_t *best = NULL;
  int best_score = 0;
  for (size_t i = 0U; i < count; i++) {
    const nhub_release_asset_t *a = &assets[i];
    if (!nhub_valid_asset_name(a->name) || !nhub_valid_github_url(a->download_url)) continue;
    if (nhub_inst_contains_ci(a->name, "sha256sums") || nhub_inst_ends_with_ci(a->name, ".vsix")) {
      continue;
    }
    int score = 0;
#if defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
    const bool host_arm64 = true;
#else
    const bool host_arm64 = false;
#endif
    const bool asset_arm64 =
        nhub_inst_contains_ci(a->name, "arm64") || nhub_inst_contains_ci(a->name, "aarch64");
    const bool asset_x64 =
        nhub_inst_contains_ci(a->name, "x86_64") || nhub_inst_contains_ci(a->name, "amd64") ||
        nhub_inst_contains_ci(a->name, "x64") || nhub_inst_contains_ci(a->name, "win64");
    if (is_windows) {
      if (!nhub_inst_ends_with_ci(a->name, ".zip")) continue;
      score = 10;
      if (nhub_inst_contains_ci(a->name, "windows") || nhub_inst_contains_ci(a->name, "win64")) {
        score += 50;
      }
      if (host_arm64 ? asset_arm64 : asset_x64) {
        score += 20;
      } else if (host_arm64 ? asset_x64 : asset_arm64) {
        score -= 5;
      }
    } else {
      if (!nhub_inst_ends_with_ci(a->name, ".tar.gz") && !nhub_inst_ends_with_ci(a->name, ".tgz")) {
        continue;
      }
      score = 10;
      if (nhub_inst_contains_ci(a->name, "linux")) score += 50;
      if (host_arm64 ? asset_arm64 : asset_x64) {
        score += 20;
      } else if (host_arm64 ? asset_x64 : asset_arm64) {
        score -= 5;
      }
    }
    if (score > best_score) {
      best_score = score;
      best = a;
    }
  }
  return best;
}

static inline bool nhub_inst_run_process(const char *const *argv) {
  if (!argv || !argv[0]) return false;
#ifdef _WIN32
  char cmdline[4096];
  size_t pos = 0U;
  for (size_t i = 0U; argv[i] != NULL; i++) {
    if (i > 0U) {
      if (pos + 1U >= sizeof(cmdline)) return false;
      cmdline[pos++] = ' ';
    }
    if (pos + 1U >= sizeof(cmdline)) return false;
    cmdline[pos++] = '"';
    for (const char *p = argv[i]; *p != '\0'; p++) {
      if (*p == '"') {
        if (pos + 2U >= sizeof(cmdline)) return false;
        cmdline[pos++] = '\\';
        cmdline[pos++] = '"';
      } else {
        if (pos + 1U >= sizeof(cmdline)) return false;
        cmdline[pos++] = *p;
      }
    }
    if (pos + 1U >= sizeof(cmdline)) return false;
    cmdline[pos++] = '"';
  }
  cmdline[pos] = '\0';

  SECURITY_ATTRIBUTES sa;
  memset(&sa, 0, sizeof(sa));
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;
  HANDLE hnull = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

  STARTUPINFOA si;
  PROCESS_INFORMATION pi;
  memset(&si, 0, sizeof(si));
  memset(&pi, 0, sizeof(pi));
  si.cb = sizeof(si);
  if (hnull != INVALID_HANDLE_VALUE) {
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = hnull;
    si.hStdError = hnull;
  }
  BOOL ok = CreateProcessA(NULL, cmdline, NULL, NULL, hnull != INVALID_HANDLE_VALUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
  if (hnull != INVALID_HANDLE_VALUE) CloseHandle(hnull);
  if (!ok) return false;
  DWORD wr = WaitForSingleObject(pi.hProcess, 180000U);
  DWORD code = 1U;
  if (wr == WAIT_OBJECT_0) {
    (void)GetExitCodeProcess(pi.hProcess, &code);
  } else {
    TerminateProcess(pi.hProcess, 1U);
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return wr == WAIT_OBJECT_0 && code == 0U;
#else
  pid_t pid = fork();
  if (pid < 0) return false;
  if (pid == 0) {
    int devnull = open("/dev/null", O_WRONLY);
    if (devnull >= 0) {
      (void)dup2(devnull, STDOUT_FILENO);
      (void)dup2(devnull, STDERR_FILENO);
      close(devnull);
    }
    execvp(argv[0], (char *const *)(uintptr_t)argv);
    _exit(127);
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) return false;
  }
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

static inline bool nhub_inst_copy_path(const char *src, char *dst, size_t cap) {
  if (!src || src[0] == '\0' || !dst || cap == 0U) return false;
  size_t len = strlen(src);
  if (len >= cap) {
    dst[0] = '\0';
    return false;
  }
  memcpy(dst, src, len + 1U);
  return true;
}

static inline bool nhub_inst_download_url(const char *url, const char *dest_path, bool github_api_accept) {
  if (!nhub_valid_github_url(url) || !dest_path || dest_path[0] == '\0') return false;
#ifdef _WIN32
  const char *curl_bin = "curl.exe";
#else
  const char *curl_bin = "curl";
#endif
  bool ok = false;
  if (github_api_accept) {
    const char *argv[15];
    argv[0] = curl_bin;
    argv[1] = "-fsSL";
    argv[2] = "--proto";
    argv[3] = "=https";
    argv[4] = "--tlsv1.2";
    argv[5] = "--max-time";
    argv[6] = "30";
    argv[7] = "-A";
    argv[8] = "nhub-installer/1.0";
    argv[9] = "-H";
    argv[10] = "Accept: application/vnd.github+json";
    argv[11] = "-o";
    argv[12] = dest_path;
    argv[13] = url;
    argv[14] = NULL;
    ok = nhub_inst_run_process(argv);
  } else {
    const char *argv[13];
    argv[0] = curl_bin;
    argv[1] = "-fsSL";
    argv[2] = "--proto";
    argv[3] = "=https";
    argv[4] = "--tlsv1.2";
    argv[5] = "--max-time";
    argv[6] = "120";
    argv[7] = "-A";
    argv[8] = "nhub-installer/1.0";
    argv[9] = "-o";
    argv[10] = dest_path;
    argv[11] = url;
    argv[12] = NULL;
    ok = nhub_inst_run_process(argv);
  }
  if (!ok) (void)remove(dest_path);
  return ok;
}

static inline bool nhub_inst_extract_archive(const char *archive_path, const char *install_dir, bool strip_first) {
  if (!archive_path || !install_dir) return false;
#ifdef _WIN32
  const char *tar_bin = "tar.exe";
  const char *flag = "-xf";
#else
  const char *tar_bin = "tar";
  const char *flag = nhub_inst_ends_with_ci(archive_path, ".zip") ? "-xf" : "-xzf";
#endif
  if (strip_first) {
    const char *argv[8];
    argv[0] = tar_bin;
    argv[1] = flag;
    argv[2] = archive_path;
    argv[3] = "-C";
    argv[4] = install_dir;
    argv[5] = "--strip-components=1";
    argv[6] = NULL;
    return nhub_inst_run_process(argv);
  } else {
    const char *argv[7];
    argv[0] = tar_bin;
    argv[1] = flag;
    argv[2] = archive_path;
    argv[3] = "-C";
    argv[4] = install_dir;
    argv[5] = NULL;
    return nhub_inst_run_process(argv);
  }
}

static inline bool nhub_inst_rename_replace(const char *src, const char *dst) {
  if (!src || !dst) return false;
#ifdef _WIN32
  return MoveFileExA(src, dst, MOVEFILE_REPLACE_EXISTING) != 0;
#else
  return rename(src, dst) == 0;
#endif
}

static inline void nhub_inst_cleanup_old_bins(
    const nhub_registry_app_t *app,
    const char *bin_dir,
    bool is_win) {
  if (!app || !bin_dir || bin_dir[0] == '\0') return;
  size_t n = is_win ? app->windows_bin_count : app->linux_bin_count;
  if (n > NHUB_MAX_BINARIES) n = NHUB_MAX_BINARIES;
  for (size_t i = 0U; i < n; i++) {
    const char *bname = is_win ? app->windows_bins[i] : app->linux_bins[i];
    char bpath[1200];
    char old_path[1216];
    if (nhub_probe_join_path(bin_dir, bname, bpath, sizeof(bpath)) &&
        snprintf(old_path, sizeof(old_path), "%s.old", bpath) > 0) {
      (void)remove(old_path);
    }
  }
}

static inline void nhub_inst_backup_running_bins(
    const nhub_registry_app_t *app,
    const char *bin_dir,
    bool is_win,
    bool backed_up[NHUB_MAX_BINARIES]) {
  if (!backed_up) return;
  for (size_t i = 0U; i < NHUB_MAX_BINARIES; i++) backed_up[i] = false;
  if (!app || !bin_dir || bin_dir[0] == '\0') return;
  size_t n = is_win ? app->windows_bin_count : app->linux_bin_count;
  if (n > NHUB_MAX_BINARIES) n = NHUB_MAX_BINARIES;
  for (size_t i = 0U; i < n; i++) {
    const char *bname = is_win ? app->windows_bins[i] : app->linux_bins[i];
    char bpath[1200];
    char old_path[1216];
    if (nhub_probe_join_path(bin_dir, bname, bpath, sizeof(bpath)) &&
        nhub_probe_is_regular_file(bpath) &&
        snprintf(old_path, sizeof(old_path), "%s.old", bpath) > 0) {
      (void)remove(old_path);
      if (nhub_inst_rename_replace(bpath, old_path)) {
        backed_up[i] = true;
      }
    }
  }
}

static inline void nhub_inst_restore_backup_bins(
    const nhub_registry_app_t *app,
    const char *bin_dir,
    bool is_win,
    const bool backed_up[NHUB_MAX_BINARIES]) {
  if (!app || !bin_dir || !backed_up) return;
  size_t n = is_win ? app->windows_bin_count : app->linux_bin_count;
  if (n > NHUB_MAX_BINARIES) n = NHUB_MAX_BINARIES;
  for (size_t i = 0U; i < n; i++) {
    if (!backed_up[i]) continue;
    const char *bname = is_win ? app->windows_bins[i] : app->linux_bins[i];
    char bpath[1200];
    char old_path[1216];
    if (nhub_probe_join_path(bin_dir, bname, bpath, sizeof(bpath)) &&
        snprintf(old_path, sizeof(old_path), "%s.old", bpath) > 0) {
      (void)nhub_inst_rename_replace(old_path, bpath);
    }
  }
}

static inline void nhub_self_app_entry(nhub_registry_app_t *out) {
  if (!out) return;
  memset(out, 0, sizeof(*out));
  snprintf(out->id, sizeof(out->id), "nhub");
  snprintf(out->repo, sizeof(out->repo), "N2FlowJS/nhub");
  snprintf(out->description, sizeof(out->description), "N2FlowJS Central Hub, Updater & Launcher");
  out->default_port = 0U;
  out->linux_bin_count = 2U;
  snprintf(out->linux_bins[0], sizeof(out->linux_bins[0]), "nhub-cli");
  snprintf(out->linux_bins[1], sizeof(out->linux_bins[1]), "nhub-studio");
  out->windows_bin_count = 2U;
  snprintf(out->windows_bins[0], sizeof(out->windows_bins[0]), "nhub-cli.exe");
  snprintf(out->windows_bins[1], sizeof(out->windows_bins[1]), "nhub-studio.exe");
}

static inline bool nhub_self_default_install_dir(char *out, size_t cap) {
  if (!out || cap == 0U) return false;
  char exe_dir[1024];
  if (nhub_probe_executable_dir(exe_dir, sizeof(exe_dir))) {
    size_t len = strlen(exe_dir);
    while (len > 1U && (exe_dir[len - 1U] == '/' || exe_dir[len - 1U] == '\\')) {
      exe_dir[--len] = '\0';
    }
    if (len > 4U &&
        (exe_dir[len - 4U] == '/' || exe_dir[len - 4U] == '\\') &&
        nhub_inst_ends_with_ci(exe_dir + len - 3U, "bin")) {
      exe_dir[len - 4U] = '\0';
#ifdef _WIN32
      int n = snprintf(out, cap, "%s", exe_dir);
      if (n > 0 && (size_t)n < cap) return true;
#else
      if (exe_dir[0] != '\0' && access(exe_dir, W_OK) == 0) {
        int n = snprintf(out, cap, "%s", exe_dir);
        if (n > 0 && (size_t)n < cap) return true;
      }
#endif
    }
  }
  return nhub_install_default_prefix("nhub", out, cap);
}

static inline bool nhub_install_app_from_release(
    const nhub_registry_app_t *app,
    const nhub_install_opts_t *opts,
    nhub_install_result_t *out) {
  if (!out) return false;
  memset(out, 0, sizeof(*out));
  if (!app || !nhub_inst_valid_app_id(app->id) || !nhub_valid_repo(app->repo)) {
    snprintf(out->error, sizeof(out->error), "invalid app registry entry");
    return false;
  }
  const bool is_win = opts ? opts->is_windows
#ifdef _WIN32
                           : true;
#else
                           : false;
#endif
  const char *tag = (opts && opts->tag && opts->tag[0] != '\0') ? opts->tag : NULL;
  if (tag && !nhub_valid_tag(tag)) {
    snprintf(out->error, sizeof(out->error), "invalid release tag");
    return false;
  }

  snprintf(out->app_id, sizeof(out->app_id), "%s", app->id);
  snprintf(out->repo, sizeof(out->repo), "%s", app->repo);
  out->target_bins = is_win ? app->windows_bin_count : app->linux_bin_count;

  if (opts && opts->install_dir && opts->install_dir[0] != '\0') {
    if (strlen(opts->install_dir) >= sizeof(out->install_dir)) {
      snprintf(out->error, sizeof(out->error), "install path too long");
      return false;
    }
    snprintf(out->install_dir, sizeof(out->install_dir), "%s", opts->install_dir);
  } else if (!nhub_install_default_prefix(app->id, out->install_dir, sizeof(out->install_dir))) {
    snprintf(out->error, sizeof(out->error), "cannot resolve default per-user install prefix");
    return false;
  }
  if (!nhub_probe_join_path(out->install_dir, "bin", out->bin_dir, sizeof(out->bin_dir))) {
    snprintf(out->error, sizeof(out->error), "install path too long");
    return false;
  }

  char dl_dir[1024];
  if (opts && opts->local_release_json && opts->local_checksums && opts->local_archive) {
    snprintf(dl_dir, sizeof(dl_dir), "%s", out->install_dir);
  } else if (!nhub_install_download_dir(app->id, dl_dir, sizeof(dl_dir)) || !nhub_inst_mkdir_p(dl_dir)) {
    snprintf(out->error, sizeof(out->error), "cannot create download directory");
    return false;
  }

  /* 1. Acquire release JSON */
  char rel_path[1100];
  bool rel_downloaded = false;
  if (opts && opts->local_release_json && opts->local_release_json[0] != '\0') {
    if (!nhub_inst_copy_path(opts->local_release_json, rel_path, sizeof(rel_path))) {
      snprintf(out->error, sizeof(out->error), "local release JSON path too long");
      return false;
    }
  } else {
    char api_url[512];
    if (!nhub_build_api_release_url(app->repo, tag, api_url, sizeof(api_url))) {
      snprintf(out->error, sizeof(out->error), "cannot build GitHub Releases API URL");
      return false;
    }
    if (!nhub_probe_join_path(dl_dir, "release.json", rel_path, sizeof(rel_path))) {
      snprintf(out->error, sizeof(out->error), "download path too long");
      return false;
    }
    if (!nhub_inst_download_url(api_url, rel_path, true)) {
      snprintf(out->error, sizeof(out->error), "failed to fetch GitHub release metadata (check network/curl)");
      return false;
    }
    rel_downloaded = true;
  }

  char *rel_json = nhub_inst_read_text_file(rel_path, 1024U * 1024U);
  if (rel_downloaded) (void)remove(rel_path);
  if (!rel_json) {
    snprintf(out->error, sizeof(out->error), "failed to read release metadata JSON");
    return false;
  }

  nhub_release_assets_info_t rinfo;
  memset(&rinfo, 0, sizeof(rinfo));
  bool parsed = nhub_parse_release_assets(rel_json, &rinfo);
  free(rel_json);
  if (!parsed || rinfo.draft || rinfo.asset_count == 0U) {
    const bool is_draft = parsed && rinfo.draft;
    nhub_release_assets_free(&rinfo);
    snprintf(out->error, sizeof(out->error), "%s",
             is_draft ? "release is marked as draft" : "no valid release assets found in metadata");
    return false;
  }
  snprintf(out->tag, sizeof(out->tag), "%s", rinfo.tag_name);

  const nhub_release_asset_t *chosen = nhub_install_select_archive_asset(rinfo.assets, rinfo.asset_count, is_win);
  if (!chosen) {
    nhub_release_assets_free(&rinfo);
    snprintf(out->error, sizeof(out->error),
             is_win ? "no Windows .zip archive found in release" : "no Linux .tar.gz archive found in release");
    return false;
  }
  snprintf(out->asset_name, sizeof(out->asset_name), "%s", chosen->name);
  const uint64_t expected_size = chosen->size;

  char asset_url[513];
  snprintf(asset_url, sizeof(asset_url), "%s", chosen->download_url);

  char sums_url[513];
  sums_url[0] = '\0';
  for (size_t i = 0U; i < rinfo.asset_count; i++) {
    if (strcmp(rinfo.assets[i].name, "SHA256SUMS.txt") == 0 &&
        nhub_valid_github_url(rinfo.assets[i].download_url)) {
      snprintf(sums_url, sizeof(sums_url), "%s", rinfo.assets[i].download_url);
      break;
    }
  }
  if (sums_url[0] == '\0') {
    char dummy_rel[513], dummy_dl[513];
    (void)nhub_build_release_urls(
        app->repo, out->tag, out->asset_name,
        dummy_rel, sizeof(dummy_rel), dummy_dl, sizeof(dummy_dl), sums_url, sizeof(sums_url));
  }
  nhub_release_assets_free(&rinfo);

  /* 2. Acquire SHA256SUMS.txt & lookup expected digest */
  char sums_path[1100];
  bool sums_downloaded = false;
  if (opts && opts->local_checksums && opts->local_checksums[0] != '\0') {
    if (!nhub_inst_copy_path(opts->local_checksums, sums_path, sizeof(sums_path))) {
      snprintf(out->error, sizeof(out->error), "local checksums path too long");
      return false;
    }
  } else {
    if (!nhub_valid_github_url(sums_url) ||
        !nhub_probe_join_path(dl_dir, "SHA256SUMS.txt", sums_path, sizeof(sums_path)) ||
        !nhub_inst_download_url(sums_url, sums_path, false)) {
      snprintf(out->error, sizeof(out->error), "failed to download SHA256SUMS.txt");
      return false;
    }
    sums_downloaded = true;
  }

  char *sums_text = nhub_inst_read_text_file(sums_path, 512U * 1024U);
  if (sums_downloaded) (void)remove(sums_path);
  if (!sums_text) {
    snprintf(out->error, sizeof(out->error), "failed to read SHA256SUMS.txt");
    return false;
  }
  char expected_hex[65];
  bool has_sum = nhub_lookup_sha256sums(sums_text, out->asset_name, expected_hex);
  free(sums_text);
  if (!has_sum) {
    snprintf(out->error, sizeof(out->error), "SHA-256 entry missing for %s", out->asset_name);
    return false;
  }

  /* 3. Acquire archive & verify size + SHA-256 */
  char archive_path[1100];
  bool archive_downloaded = false;
  if (opts && opts->local_archive && opts->local_archive[0] != '\0') {
    if (!nhub_inst_copy_path(opts->local_archive, archive_path, sizeof(archive_path))) {
      snprintf(out->error, sizeof(out->error), "local archive path too long");
      return false;
    }
  } else {
    if (!nhub_probe_join_path(dl_dir, out->asset_name, archive_path, sizeof(archive_path)) ||
        !nhub_inst_download_url(asset_url, archive_path, false)) {
      snprintf(out->error, sizeof(out->error), "failed to download %s", out->asset_name);
      return false;
    }
    archive_downloaded = true;
  }

  uint64_t disk_size = 0ULL;
  if (!nhub_probe_regular_file_size(archive_path, &disk_size)) {
    if (archive_downloaded) (void)remove(archive_path);
    snprintf(out->error, sizeof(out->error), "archive file missing or not a regular file");
    return false;
  }
  if (expected_size > 0ULL && disk_size != expected_size) {
    if (archive_downloaded) (void)remove(archive_path);
    snprintf(out->error, sizeof(out->error), "archive size mismatch (%llu != %llu)",
             (unsigned long long)disk_size, (unsigned long long)expected_size);
    return false;
  }

  char actual_hex[65];
  if (!nhub_sha256_file(archive_path, actual_hex)) {
    if (archive_downloaded) (void)remove(archive_path);
    snprintf(out->error, sizeof(out->error), "failed to compute SHA-256 for %s", out->asset_name);
    return false;
  }
  for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
    if (tolower((unsigned char)actual_hex[i]) != tolower((unsigned char)expected_hex[i])) {
      if (archive_downloaded) (void)remove(archive_path);
      snprintf(out->error, sizeof(out->error), "SHA-256 checksum mismatch for %s", out->asset_name);
      return false;
    }
  }
  snprintf(out->sha256, sizeof(out->sha256), "%s", actual_hex);

  /* 4. Extract verified archive into per-user install prefix (safely staging running bins as .old) */
  if (!nhub_inst_mkdir_p(out->install_dir)) {
    snprintf(out->error, sizeof(out->error), "failed to create install directory: %.180s", out->install_dir);
    return false;
  }

  bool backed_up[NHUB_MAX_BINARIES];
  nhub_inst_backup_running_bins(app, out->bin_dir, is_win, backed_up);

  const bool prefer_strip = !nhub_inst_ends_with_ci(out->asset_name, ".zip");
  bool extracted = nhub_inst_extract_archive(archive_path, out->install_dir, prefer_strip);
  bool has_bins = extracted && (out->target_bins == 0U || nhub_probe_any_app_bin(app, out->bin_dir, is_win));
  if (!has_bins) {
    if (nhub_inst_extract_archive(archive_path, out->install_dir, !prefer_strip)) {
      extracted = true;
      has_bins = (out->target_bins == 0U || nhub_probe_any_app_bin(app, out->bin_dir, is_win));
    }
  }
  if (archive_downloaded) (void)remove(archive_path);
  if (!extracted || !has_bins) {
    nhub_inst_restore_backup_bins(app, out->bin_dir, is_win, backed_up);
    snprintf(out->error, sizeof(out->error),
             !extracted ? "failed to extract %.180s via tar"
                        : "extracted %.180s missing expected binaries in bin/",
             out->asset_name);
    return false;
  }

  /* Clean up .old backups where OS permits (succeeds immediately on POSIX; on Windows locked running .exe cleans on next run) */
  nhub_inst_cleanup_old_bins(app, out->bin_dir, is_win);

  out->installed_bins = nhub_count_installed_bins(app, out->bin_dir, is_win);
  out->ok = true;
  return true;
}

static inline bool nhub_self_update(
    const nhub_self_update_opts_t *opts,
    nhub_self_update_result_t *out) {
  if (!out) return false;
  memset(out, 0, sizeof(*out));

  nhub_registry_app_t self_app;
  nhub_self_app_entry(&self_app);

  const bool is_win = opts ? opts->is_windows
#ifdef _WIN32
                           : true;
#else
                           : false;
#endif
  const char *cur_ver = (opts && opts->current_version && opts->current_version[0] != '\0')
                            ? opts->current_version
                            : NHUB_VERSION_STR;
  const char *tag = (opts && opts->tag && opts->tag[0] != '\0') ? opts->tag : NULL;
  if (tag && !nhub_valid_tag(tag)) {
    snprintf(out->error, sizeof(out->error), "invalid release tag");
    return false;
  }

  snprintf(out->current_version, sizeof(out->current_version), "%s", cur_ver);
  out->target_bins = is_win ? self_app.windows_bin_count : self_app.linux_bin_count;

  if (opts && opts->install_dir && opts->install_dir[0] != '\0') {
    if (strlen(opts->install_dir) >= sizeof(out->install_dir)) {
      snprintf(out->error, sizeof(out->error), "install path too long");
      return false;
    }
    snprintf(out->install_dir, sizeof(out->install_dir), "%s", opts->install_dir);
  } else if (!nhub_self_default_install_dir(out->install_dir, sizeof(out->install_dir))) {
    snprintf(out->error, sizeof(out->error), "cannot resolve nhub install prefix");
    return false;
  }
  if (!nhub_probe_join_path(out->install_dir, "bin", out->bin_dir, sizeof(out->bin_dir))) {
    snprintf(out->error, sizeof(out->error), "install path too long");
    return false;
  }

  /* Sweep any leftover .old binaries from a previous Windows self-update */
  nhub_inst_cleanup_old_bins(&self_app, out->bin_dir, is_win);

  char rel_path[1100];
  bool rel_downloaded = false;
  if (opts && opts->local_release_json && opts->local_release_json[0] != '\0') {
    if (!nhub_inst_copy_path(opts->local_release_json, rel_path, sizeof(rel_path))) {
      snprintf(out->error, sizeof(out->error), "local release JSON path too long");
      return false;
    }
  } else {
    char dl_dir[1024];
    if (!nhub_install_download_dir("nhub", dl_dir, sizeof(dl_dir)) || !nhub_inst_mkdir_p(dl_dir)) {
      snprintf(out->error, sizeof(out->error), "cannot create download directory");
      return false;
    }
    char api_url[512];
    if (!nhub_build_api_release_url(self_app.repo, tag, api_url, sizeof(api_url))) {
      snprintf(out->error, sizeof(out->error), "cannot build GitHub Releases API URL");
      return false;
    }
    if (!nhub_probe_join_path(dl_dir, "self-release.json", rel_path, sizeof(rel_path))) {
      snprintf(out->error, sizeof(out->error), "download path too long");
      return false;
    }
    if (!nhub_inst_download_url(api_url, rel_path, true)) {
      snprintf(out->error, sizeof(out->error), "failed to fetch N2FlowJS/nhub release metadata (check network/curl)");
      return false;
    }
    rel_downloaded = true;
  }

  char *rel_json = nhub_inst_read_text_file(rel_path, 1024U * 1024U);
  if (!rel_json) {
    if (rel_downloaded) (void)remove(rel_path);
    snprintf(out->error, sizeof(out->error), "failed to read release metadata JSON");
    return false;
  }

  nhub_release_assets_info_t rinfo;
  memset(&rinfo, 0, sizeof(rinfo));
  bool parsed = nhub_parse_release_assets(rel_json, &rinfo);
  free(rel_json);
  if (!parsed || rinfo.draft || rinfo.tag_name[0] == '\0') {
    const bool is_draft = parsed && rinfo.draft;
    nhub_release_assets_free(&rinfo);
    if (rel_downloaded) (void)remove(rel_path);
    snprintf(out->error, sizeof(out->error), "%s",
             is_draft ? "release is marked as draft" : "invalid N2FlowJS/nhub release metadata");
    return false;
  }
  snprintf(out->latest_tag, sizeof(out->latest_tag), "%s", rinfo.tag_name);
  nhub_release_assets_free(&rinfo);

  out->update_available = nhub_is_update_available(cur_ver, out->latest_tag);
  if (opts && opts->check_only) {
    if (rel_downloaded) (void)remove(rel_path);
    out->installed_bins = nhub_count_installed_bins(&self_app, out->bin_dir, is_win);
    out->ok = true;
    return true;
  }

  if (!out->update_available && !(opts && opts->force) && !tag) {
    if (rel_downloaded) (void)remove(rel_path);
    out->installed_bins = nhub_count_installed_bins(&self_app, out->bin_dir, is_win);
    out->ok = true;
    out->updated = false;
    return true;
  }

  nhub_install_opts_t iopts;
  memset(&iopts, 0, sizeof(iopts));
  iopts.tag = tag;
  iopts.install_dir = out->install_dir;
  iopts.local_release_json = rel_path;
  iopts.local_checksums = opts ? opts->local_checksums : NULL;
  iopts.local_archive = opts ? opts->local_archive : NULL;
  iopts.is_windows = is_win;

  nhub_install_result_t ires;
  bool ok = nhub_install_app_from_release(&self_app, &iopts, &ires);
  if (rel_downloaded) (void)remove(rel_path);

  snprintf(out->asset_name, sizeof(out->asset_name), "%s", ires.asset_name);
  snprintf(out->sha256, sizeof(out->sha256), "%s", ires.sha256);
  out->installed_bins = ires.installed_bins;
  out->target_bins = ires.target_bins;
  if (!ok) {
    snprintf(out->error, sizeof(out->error), "%s", ires.error[0] ? ires.error : "self-update failed");
    return false;
  }

  out->ok = true;
  out->updated = true;
  out->restart_required = true;
  return true;
}

static inline bool nhub_check_app_release(
    const nhub_registry_app_t *app,
    const char *current_version,
    const char *local_release_json,
    nhub_release_check_result_t *out) {
  if (!out) return false;
  memset(out, 0, sizeof(*out));
  if (!app || !nhub_inst_valid_app_id(app->id) || !nhub_valid_repo(app->repo)) {
    snprintf(out->error, sizeof(out->error), "invalid app registry entry");
    return false;
  }
  snprintf(out->app_id, sizeof(out->app_id), "%s", app->id);
  snprintf(out->repo, sizeof(out->repo), "%s", app->repo);
  if (current_version && current_version[0] != '\0') {
    snprintf(out->current_version, sizeof(out->current_version), "%s", current_version);
  }

  char rel_path[1100];
  bool rel_downloaded = false;
  if (local_release_json && local_release_json[0] != '\0') {
    if (!nhub_inst_copy_path(local_release_json, rel_path, sizeof(rel_path))) {
      snprintf(out->error, sizeof(out->error), "local release JSON path too long");
      return false;
    }
  } else {
    char dl_dir[1024];
    if (!nhub_install_download_dir(app->id, dl_dir, sizeof(dl_dir)) || !nhub_inst_mkdir_p(dl_dir)) {
      snprintf(out->error, sizeof(out->error), "cannot create download directory");
      return false;
    }
    char api_url[512];
    if (!nhub_build_api_release_url(app->repo, NULL, api_url, sizeof(api_url))) {
      snprintf(out->error, sizeof(out->error), "cannot build GitHub Releases API URL");
      return false;
    }
    char fname[96];
    snprintf(fname, sizeof(fname), "check-%s.json", app->id);
    if (!nhub_probe_join_path(dl_dir, fname, rel_path, sizeof(rel_path))) {
      snprintf(out->error, sizeof(out->error), "download path too long");
      return false;
    }
    if (!nhub_inst_download_url(api_url, rel_path, true)) {
      snprintf(out->error, sizeof(out->error), "failed to fetch %s latest release (check network/curl)", app->repo);
      return false;
    }
    rel_downloaded = true;
  }

  char *rel_json = nhub_inst_read_text_file(rel_path, 1024U * 1024U);
  if (rel_downloaded) (void)remove(rel_path);
  if (!rel_json) {
    snprintf(out->error, sizeof(out->error), "failed to read release metadata JSON");
    return false;
  }

  nhub_release_assets_info_t rinfo;
  memset(&rinfo, 0, sizeof(rinfo));
  bool parsed = nhub_parse_release_assets(rel_json, &rinfo);
  free(rel_json);
  if (!parsed || rinfo.draft || rinfo.tag_name[0] == '\0') {
    const bool is_draft = parsed && rinfo.draft;
    nhub_release_assets_free(&rinfo);
    snprintf(out->error, sizeof(out->error),
             is_draft ? "release is marked as draft for %s" : "invalid release metadata for %s",
             app->repo);
    return false;
  }
  snprintf(out->latest_tag, sizeof(out->latest_tag), "%s", rinfo.tag_name);
  snprintf(out->html_url, sizeof(out->html_url), "%s", rinfo.html_url);
  nhub_release_assets_free(&rinfo);

  if (out->current_version[0] != '\0' && nhub_semver_is_valid(out->current_version)) {
    out->update_available = nhub_is_update_available(out->current_version, out->latest_tag);
  } else {
    out->update_available = true;
  }
  out->ok = true;
  return true;
}

#ifdef __cplusplus
}
#endif

#endif /* NHUB_APP_INSTALLER_H */
