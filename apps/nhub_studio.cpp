#include "nhub.h"
#include "studio_release.hpp"
#include "../src/app_installer.h"
#include "../src/app_probe.h"
#include "../src/port_probe.h"

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#ifdef NHUB_HAS_NUI
#include "nui_win32.hpp"
#endif
#else
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef NHUB_HAS_NUI
#include "nui_gtk3.hpp"
#endif
#endif

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace {

using namespace nhub_studio;

struct AppViewItem {
  std::string id;
  std::string repo;
  unsigned short port = 0U;
  bool port_open = false;
  size_t linux_bins = 0U;
  size_t win_bins = 0U;
  size_t installed_bins = 0U;
  size_t target_bins = 0U;
  std::vector<std::string> installed_names;
  std::vector<std::string> missing_names;
  std::string studio_bin;
  std::string studio_path;
  std::string daemon_bin;
  std::string daemon_path;
  std::string resolved_bin_dir;
  std::string installed_version;
  std::string description;
  std::string releases_url;
};

bool is_regular_file_path(const std::string &full) {
  return nhub_probe_is_regular_file(full.c_str());
}

std::string join_path_in_dir(const std::string &dir, const char *name) {
  char out[1200];
  if (!nhub_probe_join_path(dir.c_str(), name, out, sizeof(out))) return "";
  return std::string(out);
}

bool is_regular_file_in_dir(const std::string &dir, const char *name) {
  std::string full = join_path_in_dir(dir, name);
  return is_regular_file_path(full);
}

bool launch_executable_detached(const std::string &exe_path) {
  if (exe_path.empty() || !is_regular_file_path(exe_path)) return false;
#ifdef _WIN32
  STARTUPINFOA si;
  std::memset(&si, 0, sizeof(si));
  si.cb = static_cast<DWORD>(sizeof(si));
  PROCESS_INFORMATION pi;
  std::memset(&pi, 0, sizeof(pi));
  if (!CreateProcessA(exe_path.c_str(), nullptr, nullptr, nullptr, FALSE,
                      CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi)) {
    return false;
  }
  if (pi.hThread) CloseHandle(pi.hThread);
  if (pi.hProcess) CloseHandle(pi.hProcess);
  return true;
#else
  if (access(exe_path.c_str(), X_OK) != 0) return false;
  pid_t pid = fork();
  if (pid < 0) return false;
  if (pid == 0) {
    pid_t grand = fork();
    if (grand < 0) _exit(127);
    if (grand > 0) _exit(0);
    execl(exe_path.c_str(), exe_path.c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  int status = 0;
  (void)waitpid(pid, &status, 0);
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

std::string resolve_default_registry_path() {
  char out[1200];
  nhub_probe_default_registry(out, sizeof(out));
  return std::string(out);
}

std::string resolve_default_bin_dir() {
  char exe_dir[1024];
  if (nhub_probe_executable_dir(exe_dir, sizeof(exe_dir))) {
    return std::string(exe_dir);
  }
  return ".";
}

std::string join_names(const std::vector<std::string> &items) {
  std::string out;
  for (size_t i = 0U; i < items.size(); i++) {
    if (i > 0U) out += ", ";
    out += items[i];
  }
  return out;
}

std::string probe_binary_version(const std::string &exe_path) {
  if (exe_path.empty()) return "";
  uint64_t fsz = 0ULL;
  if (!nhub_probe_regular_file_size(exe_path.c_str(), &fsz) || fsz == 0ULL) {
    return "";
  }
#ifdef _WIN32
  SECURITY_ATTRIBUTES sa;
  std::memset(&sa, 0, sizeof(sa));
  sa.nLength = static_cast<DWORD>(sizeof(sa));
  sa.bInheritHandle = TRUE;
  HANDLE hread = nullptr;
  HANDLE hwrite = nullptr;
  if (!CreatePipe(&hread, &hwrite, &sa, 0)) return "";
  SetHandleInformation(hread, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOA si;
  std::memset(&si, 0, sizeof(si));
  si.cb = static_cast<DWORD>(sizeof(si));
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = hwrite;
  si.hStdError = hwrite;
  PROCESS_INFORMATION pi;
  std::memset(&pi, 0, sizeof(pi));
  std::string cmd = "\"" + exe_path + "\" --version";
  std::vector<char> cmd_buf(cmd.begin(), cmd.end());
  cmd_buf.push_back('\0');
  BOOL ok = CreateProcessA(
      exe_path.c_str(), cmd_buf.data(), nullptr, nullptr, TRUE,
      CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(hwrite);
  std::string captured;
  if (ok) {
    (void)WaitForSingleObject(pi.hProcess, 1500);
    char buf[256];
    DWORD avail = 0;
    while (PeekNamedPipe(hread, nullptr, 0, nullptr, &avail, nullptr) && avail > 0 &&
           captured.size() < 512U) {
      DWORD got = 0;
      DWORD to_read = avail < sizeof(buf) ? avail : static_cast<DWORD>(sizeof(buf));
      if (!ReadFile(hread, buf, to_read, &got, nullptr) || got == 0) break;
      captured.append(buf, got);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  }
  CloseHandle(hread);
  return extract_semver_from_version_output(captured);
#else
  if (access(exe_path.c_str(), X_OK) != 0) return "";
  int fds[2] = {-1, -1};
  if (pipe(fds) != 0) return "";
  pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    return "";
  }
  if (pid == 0) {
    close(fds[0]);
    (void)dup2(fds[1], STDOUT_FILENO);
    (void)dup2(fds[1], STDERR_FILENO);
    close(fds[1]);
    execl(exe_path.c_str(), exe_path.c_str(), "--version", static_cast<char *>(nullptr));
    _exit(127);
  }
  close(fds[1]);
  std::string captured;
  char buf[256];
  ssize_t n = 0;
  while (captured.size() < 512U && (n = read(fds[0], buf, sizeof(buf))) > 0) {
    captured.append(buf, static_cast<size_t>(n));
  }
  close(fds[0]);
  int status = 0;
  (void)waitpid(pid, &status, 0);
  return extract_semver_from_version_output(captured);
#endif
}

struct HubSnapshot {
  std::string organization = "N2FlowJS";
  std::string source = "built-in";
  std::string bin_dir = ".";
  size_t total_installed = 0U;
  size_t total_bins = 0U;
  size_t total_running = 0U;
  std::vector<AppViewItem> apps;
};

void populate_local_versions(
    HubSnapshot *snap,
    std::map<std::string, AppRowUpdateState> *row_updates) {
  if (row_updates) {
    auto &self_st = (*row_updates)["nhub"];
    self_st.local_version = NHUB_VERSION_STR;
  }
  if (!snap) return;
  for (auto &app : snap->apps) {
    std::string ver;
    if (app.installed_bins > 0U && !app.resolved_bin_dir.empty()) {
      for (const auto &bname : app.installed_names) {
        if (bname.find("-cli") != std::string::npos) {
          ver = probe_binary_version(join_path_in_dir(app.resolved_bin_dir, bname.c_str()));
          if (!ver.empty()) break;
        }
      }
      if (ver.empty() && !app.daemon_path.empty()) {
        ver = probe_binary_version(app.daemon_path);
      }
      if (ver.empty() && !app.studio_path.empty()) {
        ver = probe_binary_version(app.studio_path);
      }
    }
    app.installed_version = ver;
    if (row_updates) {
      auto &st = (*row_updates)[app.id];
      st.local_version = ver;
      if (app.installed_bins == 0U && st.phase == RowUpdatePhase::UP_TO_DATE) {
        st.phase = RowUpdatePhase::IDLE;
      }
    }
  }
}

void apply_row_check_result(
    std::map<std::string, AppRowUpdateState> *row_updates,
    const nhub_release_check_result_t &res,
    size_t installed_bins,
    bool is_self) {
  if (!row_updates || res.app_id[0] == '\0') return;
  auto &st = (*row_updates)[res.app_id];
  if (res.current_version[0] != '\0') {
    st.local_version = res.current_version;
  }
  if (!res.ok) {
    st.phase = RowUpdatePhase::FAILED;
    st.detail = res.error[0] ? res.error : "release check failed";
    return;
  }
  st.latest_tag = res.latest_tag;
  st.detail.clear();
  if (!is_self && installed_bins == 0U) {
    st.phase = RowUpdatePhase::UPDATE_AVAILABLE;
  } else if (res.update_available) {
    st.phase = RowUpdatePhase::UPDATE_AVAILABLE;
  } else {
    st.phase = RowUpdatePhase::UP_TO_DATE;
  }
}

std::string resolve_app_bin_dir(const nhub_registry_app_t *a, const std::string &primary_dir,
                                bool is_windows, bool allow_prefix_fallback) {
  char out[1200];
  nhub_probe_resolve_app_bin_dir(
      a, primary_dir.c_str(), is_windows, allow_prefix_fallback, out, sizeof(out));
  return std::string(out);
}

bool lookup_registry_app_for_install(const std::string &registry_path,
                                     const AppViewItem &item,
                                     nhub_registry_app_t *out_app) {
  if (!out_app || item.id.empty() || item.repo.empty()) return false;
  std::memset(out_app, 0, sizeof(*out_app));
  nhub_registry_t reg;
  if (!registry_path.empty() && nhub_registry_load_file(registry_path.c_str(), &reg)) {
    const nhub_registry_app_t *found = nhub_registry_find(&reg, item.id.c_str());
    if (found) {
      *out_app = *found;
      nhub_registry_free(&reg);
      return true;
    }
    nhub_registry_free(&reg);
  }
  std::snprintf(out_app->id, sizeof(out_app->id), "%s", item.id.c_str());
  std::snprintf(out_app->repo, sizeof(out_app->repo), "%s", item.repo.c_str());
  out_app->default_port = item.port;
  return true;
}

HubSnapshot load_hub_snapshot(const char *registry_path = "registry/apps.json",
                              const char *bin_dir = ".",
                              bool allow_prefix_fallback = false) {
  HubSnapshot snap;
  snap.bin_dir = (bin_dir && bin_dir[0] != '\0') ? bin_dir : ".";
#ifdef _WIN32
  const bool is_windows = true;
#else
  const bool is_windows = false;
#endif
  nhub_registry_t reg;
  if (nhub_registry_load_file(registry_path, &reg)) {
    snap.organization = reg.organization;
    snap.source = registry_path;
    for (size_t i = 0U; i < reg.app_count; i++) {
      const nhub_registry_app_t *a = &reg.apps[i];
      AppViewItem item;
      item.id = a->id;
      item.repo = a->repo;
      item.port = a->default_port;
      item.port_open = nhub_probe_localhost_port(item.port);
      item.linux_bins = a->linux_bin_count;
      item.win_bins = a->windows_bin_count;
      item.target_bins = is_windows ? a->windows_bin_count : a->linux_bin_count;
      const std::string app_dir = resolve_app_bin_dir(a, snap.bin_dir, is_windows, allow_prefix_fallback);
      item.resolved_bin_dir = app_dir;
      item.installed_bins = nhub_count_installed_bins(a, app_dir.c_str(), is_windows);
      for (size_t b = 0U; b < item.target_bins; b++) {
        const char *bname = is_windows ? a->windows_bins[b] : a->linux_bins[b];
        if (is_regular_file_in_dir(app_dir, bname)) {
          item.installed_names.emplace_back(bname);
          if (item.studio_bin.empty() && nhub_probe_is_studio_bin(bname)) {
            item.studio_bin = bname;
            item.studio_path = join_path_in_dir(app_dir, bname);
          }
          if (item.daemon_bin.empty() && nhub_probe_is_daemon_bin(item.id.c_str(), bname)) {
            item.daemon_bin = bname;
            item.daemon_path = join_path_in_dir(app_dir, bname);
          }
        } else {
          item.missing_names.emplace_back(bname);
        }
      }
      if (item.port_open) snap.total_running++;
      item.description = a->description;
      item.releases_url = std::string("https://github.com/") + a->repo + "/releases";
      snap.total_installed += item.installed_bins;
      snap.total_bins += item.target_bins;
      snap.apps.push_back(item);
    }
    nhub_registry_free(&reg);
    return snap;
  }

  size_t count = 0U;
  const nhub_app_entry_t *builtin = nhub_builtin_apps(&count);
  for (size_t i = 0U; i < count; i++) {
    AppViewItem item;
    item.id = builtin[i].id;
    item.repo = builtin[i].repo;
    item.port = builtin[i].default_port;
    item.port_open = nhub_probe_localhost_port(item.port);
    if (item.port_open) snap.total_running++;
    std::string fallback_studio = item.id + (is_windows ? "-studio.exe" : "-studio");
    if (is_regular_file_in_dir(snap.bin_dir, fallback_studio.c_str())) {
      item.studio_bin = fallback_studio;
      item.studio_path = join_path_in_dir(snap.bin_dir, fallback_studio.c_str());
    }
    std::string fallback_daemon = item.id + (is_windows ? "d.exe" : "d");
    if (is_regular_file_in_dir(snap.bin_dir, fallback_daemon.c_str())) {
      item.daemon_bin = fallback_daemon;
      item.daemon_path = join_path_in_dir(snap.bin_dir, fallback_daemon.c_str());
    }
    item.description = builtin[i].summary;
    item.releases_url = std::string("https://github.com/") + builtin[i].repo + "/releases";
    snap.apps.push_back(item);
  }
  return snap;
}

bool refresh_hub_ports(HubSnapshot *snap) {
  if (!snap) return false;
  bool changed = false;
  size_t running = 0U;
  for (auto &app : snap->apps) {
    bool open = nhub_probe_localhost_port(app.port);
    if (open != app.port_open) {
      app.port_open = open;
      changed = true;
    }
    if (open) running++;
  }
  if (running != snap->total_running) {
    snap->total_running = running;
    changed = true;
  }
  return changed;
}

size_t count_visible_apps(const HubSnapshot &snap, AppFilterMode mode, const std::string &query) {
  size_t visible = 0U;
  for (const auto &app : snap.apps) {
    if (app_matches_query(app.installed_bins, app.port_open, mode,
                          app.id, app.repo, app.description, app.port, query)) {
      visible++;
    }
  }
  return visible;
}

AppFilterCounts compute_app_filter_counts(const HubSnapshot &snap, const std::string &query) {
  AppFilterCounts counts;
  for (const auto &app : snap.apps) {
    tally_app_filter_counts(app.installed_bins, app.port_open,
                            app.id, app.repo, app.description, app.port, query, &counts);
  }
  return counts;
}

struct HubCliOptions {
  std::string registry_path = "registry/apps.json";
  std::string bin_dir = ".";
  std::string release_json_path;
  std::string current_version;
  std::string asset_name;
  std::string checksums_path;
  std::string verify_file_path;
  std::string search_query;
  bool custom_registry = false;
  bool custom_bin_dir = false;
  bool auto_asset = false;
  bool dump_status = false;
  bool show_help = false;
  bool show_version = false;
};

ReleaseViewState load_release_view(const HubCliOptions &opts) {
  ReleaseViewState rv;
  rv.current_version = opts.current_version;
  if (opts.release_json_path.empty() && opts.checksums_path.empty() && opts.verify_file_path.empty()) {
    return rv;
  }
  rv.active = true;
  rv.asset = opts.asset_name;
  if (rv.asset.empty() && !opts.verify_file_path.empty()) {
    rv.asset = path_basename(opts.verify_file_path);
  }
  rv.status = "pending";

  if (!opts.release_json_path.empty()) {
    if (!load_release_json_into_release_state(opts.release_json_path, rv.asset, opts.auto_asset, &rv)) {
      return rv;
    }
  }

  if (!opts.checksums_path.empty()) {
    if (!load_checksums_into_release_state(opts.checksums_path, opts.asset_name, &rv)) {
      return rv;
    }
  }

  if (!opts.verify_file_path.empty()) {
    (void)verify_file_into_release_state(opts.verify_file_path, &rv);
  }
  return rv;
}

bool parse_hub_args(int argc, char **argv, HubCliOptions *opts) {
  if (!opts) return false;
  bool got_positional_registry = false;
  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
      opts->show_help = true;
      return true;
    } else if (std::strcmp(arg, "--version") == 0 || std::strcmp(arg, "-v") == 0) {
      opts->show_version = true;
      return true;
    } else if (std::strcmp(arg, "--auto-asset") == 0) {
      opts->auto_asset = true;
    } else if (std::strcmp(arg, "--dump-status") == 0) {
      opts->dump_status = true;
    } else if (std::strcmp(arg, "--bin-dir") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --bin-dir\n");
        return false;
      }
      const char *val = argv[++i];
      if (val[0] == '\0') {
        std::fprintf(stderr, "Empty --bin-dir is not allowed\n");
        return false;
      }
      opts->bin_dir = val;
      opts->custom_bin_dir = true;
    } else if (std::strcmp(arg, "--registry") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --registry\n");
        return false;
      }
      const char *val = argv[++i];
      if (val[0] == '\0') {
        std::fprintf(stderr, "Empty --registry is not allowed\n");
        return false;
      }
      opts->registry_path = val;
      opts->custom_registry = true;
      got_positional_registry = true;
    } else if (std::strcmp(arg, "--release-json") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --release-json\n");
        return false;
      }
      const char *val = argv[++i];
      if (val[0] == '\0') {
        std::fprintf(stderr, "Empty --release-json is not allowed\n");
        return false;
      }
      opts->release_json_path = val;
    } else if (std::strcmp(arg, "--current-version") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --current-version\n");
        return false;
      }
      const char *val = argv[++i];
      if (!nhub_semver_is_valid(val)) {
        std::fprintf(stderr, "Invalid --current-version semver: %s\n", val);
        return false;
      }
      opts->current_version = val;
    } else if (std::strcmp(arg, "--asset") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --asset\n");
        return false;
      }
      const char *val = argv[++i];
      if (!nhub_valid_asset_name(val)) {
        std::fprintf(stderr, "Invalid --asset name: %s\n", val);
        return false;
      }
      opts->asset_name = val;
    } else if (std::strcmp(arg, "--checksums") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --checksums\n");
        return false;
      }
      const char *val = argv[++i];
      if (val[0] == '\0') {
        std::fprintf(stderr, "Empty --checksums is not allowed\n");
        return false;
      }
      opts->checksums_path = val;
    } else if (std::strcmp(arg, "--verify-file") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --verify-file\n");
        return false;
      }
      const char *val = argv[++i];
      if (val[0] == '\0') {
        std::fprintf(stderr, "Empty --verify-file is not allowed\n");
        return false;
      }
      opts->verify_file_path = val;
    } else if (std::strcmp(arg, "--search") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --search\n");
        return false;
      }
      opts->search_query = argv[++i];
    } else if (arg[0] == '-') {
      std::fprintf(stderr, "Unknown option: %s\n", arg);
      return false;
    } else if (!got_positional_registry) {
      if (arg[0] == '\0') {
        std::fprintf(stderr, "Empty registry path is not allowed\n");
        return false;
      }
      opts->registry_path = arg;
      opts->custom_registry = true;
      got_positional_registry = true;
    } else {
      std::fprintf(stderr, "Unexpected argument: %s\n", arg);
      return false;
    }
  }
  if (!opts->custom_registry) {
    opts->registry_path = resolve_default_registry_path();
  }
  if (!opts->custom_bin_dir) {
    opts->bin_dir = resolve_default_bin_dir();
  }
  return true;
}

void print_studio_usage(const char *prog) {
  std::printf(
      "nhub-studio v%s\n"
      "Usage: %s [apps.json | --registry <apps.json>] [--bin-dir <dir>] [--search <query>] [--dump-status]\n"
      "          [--release-json <file>] [--current-version <semver>] [--asset <name> | --auto-asset] [--checksums <SHA256SUMS>] [--verify-file <file>]\n",
      NHUB_VERSION_STR, prog ? prog : "nhub-studio");
}

void print_studio_version(void) {
  std::printf("nhub-studio %s\n", NHUB_VERSION_STR);
}

std::string json_escape(const std::string &s) {
  std::string out;
  out.reserve(s.size() + 8U);
  for (unsigned char ch : s) {
    switch (ch) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (ch < 0x20U) {
          char esc[8];
          std::snprintf(esc, sizeof(esc), "\\u%04x", static_cast<unsigned int>(ch));
          out += esc;
        } else {
          out += static_cast<char>(ch);
        }
        break;
    }
  }
  return out;
}

std::string format_app_detail(const AppViewItem &app) {
  std::string detail = app.description;
  if (app.port > 0U) {
    detail += "  [port :" + std::to_string(app.port) +
              (app.port_open ? " ONLINE]" : " offline]");
  }
  if (app.target_bins > 0U) {
    detail += "  [installed " + std::to_string(app.installed_bins) + "/" +
              std::to_string(app.target_bins) + "]";
    if (!app.installed_names.empty()) {
      detail += " [ok: " + join_names(app.installed_names) + "]";
    }
    if (!app.missing_names.empty()) {
      detail += " [missing: " + join_names(app.missing_names) + "]";
    }
  }
  if (!app.resolved_bin_dir.empty()) {
    detail += "  [dir: " + app.resolved_bin_dir + "]";
  }
  if (app.linux_bins > 0U || app.win_bins > 0U) {
    detail += "  [linux=" + std::to_string(app.linux_bins) +
              ", win=" + std::to_string(app.win_bins) + "]";
  }
  return detail;
}

void print_json_str_array(const std::vector<std::string> &items) {
  std::printf("[");
  for (size_t i = 0U; i < items.size(); i++) {
    std::string esc = json_escape(items[i]);
    std::printf("%s\"%s\"", i == 0U ? "" : ",", esc.c_str());
  }
  std::printf("]");
}

void print_hub_status_json(const HubSnapshot &snap,
                           const ReleaseViewState *rv = nullptr,
                           const std::string &search_query = "") {
  std::string esc_org = json_escape(snap.organization);
  std::string esc_src = json_escape(snap.source);
  std::string esc_bin = json_escape(snap.bin_dir);
  const std::string trimmed_q = trim_ascii_copy(search_query);
  std::string esc_search = json_escape(trimmed_q);
  const size_t visible_apps = count_visible_apps(snap, AppFilterMode::ALL, trimmed_q);
  const int install_pct = compute_install_percent_int(snap.total_installed, snap.total_bins);
  std::printf(
      "{\"organization\":\"%s\",\"source\":\"%s\",\"bin_dir\":\"%s\",\"search\":\"%s\","
      "\"app_count\":%llu,\"visible_apps\":%llu,"
      "\"total_installed\":%llu,\"total_bins\":%llu,\"install_percent\":%d,\"total_running\":%llu,\"apps\":[",
      esc_org.c_str(),
      esc_src.c_str(),
      esc_bin.c_str(),
      esc_search.c_str(),
      static_cast<unsigned long long>(snap.apps.size()),
      static_cast<unsigned long long>(visible_apps),
      static_cast<unsigned long long>(snap.total_installed),
      static_cast<unsigned long long>(snap.total_bins),
      install_pct,
      static_cast<unsigned long long>(snap.total_running));
  for (size_t i = 0U; i < snap.apps.size(); i++) {
    const auto &a = snap.apps[i];
    std::string esc_id = json_escape(a.id);
    std::string esc_repo = json_escape(a.repo);
    std::string esc_studio = json_escape(a.studio_bin);
    std::string esc_daemon = json_escape(a.daemon_bin);
    std::string esc_rdir = json_escape(a.resolved_bin_dir);
    std::string esc_detail = json_escape(format_app_detail(a));
    const int app_pct = compute_install_percent_int(a.installed_bins, a.target_bins);
    std::printf(
        "%s{\"id\":\"%s\",\"repo\":\"%s\",\"port\":%u,\"port_open\":%s,"
        "\"studio_bin\":\"%s\",\"studio_ready\":%s,"
        "\"daemon_bin\":\"%s\",\"daemon_ready\":%s,"
        "\"resolved_bin_dir\":\"%s\",\"detail\":\"%s\","
        "\"installed_bins\":%llu,\"target_bins\":%llu,\"install_percent\":%d,\"missing_bins\":%llu,\"installed\":",
        i == 0U ? "" : ",",
        esc_id.c_str(),
        esc_repo.c_str(),
        static_cast<unsigned>(a.port),
        a.port_open ? "true" : "false",
        esc_studio.c_str(),
        a.studio_bin.empty() ? "false" : "true",
        esc_daemon.c_str(),
        a.daemon_bin.empty() ? "false" : "true",
        esc_rdir.c_str(),
        esc_detail.c_str(),
        static_cast<unsigned long long>(a.installed_bins),
        static_cast<unsigned long long>(a.target_bins),
        app_pct,
        static_cast<unsigned long long>(a.missing_names.size()));
    print_json_str_array(a.installed_names);
    std::printf(",\"missing\":");
    print_json_str_array(a.missing_names);
    std::printf("}");
  }
  std::printf("]");
  if (rv && rv->active) {
    std::string esc_tag = json_escape(rv->tag);
    std::string esc_cur = json_escape(rv->current_version);
    std::string esc_asset = json_escape(rv->asset);
    std::string esc_status = json_escape(rv->status);
    std::string esc_tone = json_escape(release_status_tone(rv->status));
    std::string esc_exp = json_escape(rv->expected_sha256);
    std::string esc_act = json_escape(rv->actual_sha256);
    std::string esc_err = json_escape(rv->error);
    std::string esc_url = json_escape(rv->html_url);
    std::string esc_dl = json_escape(rv->download_url);
    std::string esc_sums = json_escape(rv->checksums_url);
    const ReleaseAlertCopy ralert = format_release_alert(*rv);
    std::string esc_atone = json_escape(ralert.tone);
    std::string esc_atitle = json_escape(ralert.title);
    std::string esc_adesc = json_escape(ralert.description);
    std::printf(
        ",\"release\":{\"tag\":\"%s\",\"current_version\":\"%s\",\"update_checked\":%s,\"update_available\":%s,"
        "\"asset\":\"%s\",\"asset_size\":%llu,\"file_size\":%llu,\"size_match\":%s,"
        "\"draft\":%s,\"prerelease\":%s,\"expected_sha256\":\"%s\","
        "\"actual_sha256\":\"%s\",\"status\":\"%s\",\"tone\":\"%s\",\"html_url\":\"%s\","
        "\"download_url\":\"%s\",\"checksums_url\":\"%s\","
        "\"alert\":{\"visible\":%s,\"tone\":\"%s\",\"title\":\"%s\",\"description\":\"%s\"},\"assets\":[",
        esc_tag.c_str(),
        esc_cur.c_str(),
        rv->update_checked ? "true" : "false",
        rv->update_available ? "true" : "false",
        esc_asset.c_str(),
        static_cast<unsigned long long>(rv->asset_size),
        static_cast<unsigned long long>(rv->file_size),
        release_size_matches(*rv) ? "true" : "false",
        rv->draft ? "true" : "false",
        rv->prerelease ? "true" : "false",
        esc_exp.c_str(),
        esc_act.c_str(),
        esc_status.c_str(),
        esc_tone.c_str(),
        esc_url.c_str(),
        esc_dl.c_str(),
        esc_sums.c_str(),
        ralert.visible ? "true" : "false",
        esc_atone.c_str(),
        esc_atitle.c_str(),
        esc_adesc.c_str());
    for (size_t i = 0U; i < rv->assets.size(); i++) {
      std::string esc_aname = json_escape(rv->assets[i].name);
      std::string esc_adl = json_escape(rv->assets[i].download_url);
      std::printf(
          "%s{\"name\":\"%s\",\"size\":%llu,\"download_url\":\"%s\"}",
          i == 0U ? "" : ",",
          esc_aname.c_str(),
          static_cast<unsigned long long>(rv->assets[i].size),
          esc_adl.c_str());
    }
    std::printf("],\"error\":\"%s\"}", esc_err.c_str());
  }
  std::printf("}\n");
}

#ifdef NHUB_HAS_NUI
nui_tone_t nui_tone_from_name(const char *tone) {
  if (!tone) return NUI_TONE_NEUTRAL;
  if (std::strcmp(tone, "ok") == 0) return NUI_TONE_OK;
  if (std::strcmp(tone, "err") == 0) return NUI_TONE_ERR;
  if (std::strcmp(tone, "warn") == 0) return NUI_TONE_WARN;
  return NUI_TONE_NEUTRAL;
}
#endif

}  // namespace

#ifdef _WIN32

namespace {

constexpr int ID_BTN_THEME = 101;
constexpr int ID_BTN_RELOAD = 102;
constexpr int ID_BTN_OPEN_RELEASE = 103;
constexpr int ID_BTN_VERIFY_FILE = 104;
constexpr int ID_BTN_LOAD_CHECKSUMS = 105;
constexpr int ID_BTN_LOAD_RELEASE_JSON = 106;
constexpr int ID_BTN_OPEN_DOWNLOAD = 107;
constexpr int ID_BTN_OPEN_CHECKSUMS = 108;
constexpr int ID_BTN_NEXT_ASSET = 109;
constexpr int ID_BTN_COPY_SHA256 = 110;
constexpr int ID_CMB_APP_FILTER = 111;
constexpr int ID_EDT_SEARCH = 112;
constexpr int ID_BTN_LOAD_REGISTRY = 113;
constexpr int ID_BTN_ASSET_PREV = 114;
constexpr int ID_BTN_ASSET_NEXT = 115;
constexpr int ID_BTN_LIVE_PROBE_SWITCH = 116;
constexpr int ID_BTN_SELF_UPDATE = 117;
constexpr int ID_BTN_CHECK_ALL = 118;
constexpr int ID_BTN_SELF_CHECK = 119;
constexpr int ID_BTN_SELF_RELEASES = 120;
constexpr int ID_BTN_BASE = 200;
constexpr int ID_BTN_LAUNCH_BASE = 300;
constexpr int ID_BTN_DAEMON_BASE = 450;
constexpr int ID_BTN_INSTALL_BASE = 600;
constexpr int ID_BTN_CHECK_BASE = 750;
constexpr UINT_PTR ID_TIMER_REFRESH = 401;
constexpr UINT_PTR ID_TIMER_QUICK_PROBE = 402;
constexpr UINT_PTR ID_TIMER_SPINNER = 403;
constexpr UINT_PTR ID_TIMER_COPY_SHA256 = 404;
constexpr UINT WM_APP_INSTALL_DONE = WM_APP + 1;
constexpr UINT WM_APP_SELF_UPDATE_DONE = WM_APP + 2;
constexpr UINT WM_APP_ROW_CHECK_DONE = WM_APP + 3;

struct WinInstallDonePayload {
  std::string app_id;
  nhub_install_result_t result;
};

struct WinSelfUpdateDonePayload {
  nhub_self_update_result_t result;
};

struct WinRowCheckDonePayload {
  nhub_release_check_result_t result;
  bool is_self = false;
  bool from_check_all = false;
  bool is_last_in_batch = false;
  size_t batch_total = 0U;
  size_t batch_updates = 0U;
  size_t batch_errors = 0U;
};

struct WinState {
  bool dark = false;
  bool live_probe_enabled = true;
  bool sha_expanded = false;
  bool install_busy = false;
  bool check_all_busy = false;
  bool busy_self_update = false;
  int spinner_phase = 0;
  std::string busy_target;
  std::map<std::string, AppRowUpdateState> row_updates;
  std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
  HubCliOptions opts;
  HubSnapshot snap;
  ReleaseViewState release;
#ifdef NHUB_HAS_NUI
  nui::win32::Win32Theme theme;
#endif
  AppFilterMode app_filter = AppFilterMode::ALL;
  std::string search_query;
  std::string status_text = "Ready.";
  std::string status_tone = "neutral";
  HWND edt_search = nullptr;
  HWND cmb_app_filter = nullptr;
  HWND btn_live_probe = nullptr;
  HWND btn_release_json = nullptr;
  HWND btn_checksums = nullptr;
  HWND btn_verify = nullptr;
  HWND btn_registry = nullptr;
  HWND btn_reload = nullptr;
  HWND btn_check_all = nullptr;
  HWND btn_self_check = nullptr;
  HWND btn_self_update = nullptr;
  HWND btn_self_releases = nullptr;
  HWND btn_theme = nullptr;
  HWND btn_open_release = nullptr;
  HWND btn_open_download = nullptr;
  HWND btn_open_checksums = nullptr;
  HWND btn_next_asset = nullptr;
  HWND btn_copy_sha256 = nullptr;
  bool sha256_copied = false;
  HWND btn_asset_prev = nullptr;
  HWND btn_asset_next = nullptr;
  size_t asset_page = 0U;
  bool asset_can_prev = false;
  bool asset_can_next = false;
  static constexpr size_t kWinAssetPageSize = 3U;
  std::vector<HWND> btn_releases;
  std::vector<HWND> btn_installs;
  std::vector<HWND> btn_checks;
  std::vector<HWND> btn_launches;
  std::vector<HWND> btn_daemons;
};

static WinState g_win;

bool pick_open_file_win32(HWND hwnd, const wchar_t *title, const wchar_t *filter, std::string *out_path) {
  if (!out_path) return false;
  wchar_t wpath[MAX_PATH] = {0};
  OPENFILENAMEW ofn;
  std::memset(&ofn, 0, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = hwnd;
  ofn.lpstrFilter = filter;
  ofn.lpstrFile = wpath;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrTitle = title;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetOpenFileNameW(&ofn)) return false;
  char narrow[MAX_PATH * 3] = {0};
  int n = WideCharToMultiByte(CP_ACP, 0, wpath, -1, narrow, static_cast<int>(sizeof(narrow)), nullptr, nullptr);
  if (n <= 0 || narrow[0] == '\0') return false;
  *out_path = narrow;
  return true;
}

[[maybe_unused]] std::wstring utf8_to_wide(const std::string &s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  if (n <= 1) return std::wstring();
  std::wstring out(static_cast<size_t>(n - 1), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], n);
  return out;
}

HWND make_win_button(HWND hwnd, const wchar_t *text, int id, int x, int y, int w, int h) {
#ifdef NHUB_HAS_NUI
  const DWORD style = WS_CHILD | WS_VISIBLE | BS_OWNERDRAW;
#else
  const DWORD style = WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON;
#endif
  return CreateWindowW(L"BUTTON", text, style, x, y, w, h, hwnd,
                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
}

inline RECT win_search_box_rect(int w) {
  const int sx = (w > 370) ? (w - 354) : 28;
  return RECT{sx, 154, sx + 168, 178};
}

#ifdef NHUB_HAS_NUI
inline RECT win_search_clear_rect(const RECT &box) {
  return RECT{box.right - 22, box.top, box.right, box.bottom};
}

inline void compute_win_app_chip_rects(RECT out_rc[3]) {
  static constexpr int kChipWidths[3] = {118, 118, 112};
  int x = 20;
  for (int i = 0; i < 3; i++) {
    out_rc[i] = RECT{x, 188, x + kChipWidths[i], 214};
    x += kChipWidths[i] + 8;
  }
}
#endif

[[maybe_unused]] inline int win_sha_section_height(bool has_sha, bool expanded) {
  if (!has_sha) return 0;
  return expanded ? 104 : 34; /* 28px header + (4px gap + 66px code block) + 6px bottom gap */
}

inline int win_release_card_top_y() {
  int y = 336;
  for (size_t i = 0; i < g_win.snap.apps.size(); i++) {
    const auto &app = g_win.snap.apps[i];
    if (!app_matches_query(app.installed_bins, app.port_open, g_win.app_filter,
                           app.id, app.repo, app.description, app.port, g_win.search_query)) {
      continue;
    }
    y += 132;
  }
  return y + 20;
}

inline RECT win_sha_accordion_header_rect(int client_w) {
  const int y = win_release_card_top_y();
  const ReleaseAlertCopy ralert = format_release_alert(g_win.release);
  const int draw_y = y + 112 + (ralert.visible ? 60 : 0);
  const int right = (client_w > 72) ? (client_w - 36) : 280;
  RECT rc = {36, draw_y, right, draw_y + 28};
  return rc;
}

void layout_win_controls(HWND hwnd) {
  RECT rc;
  GetClientRect(hwnd, &rc);
  int w = rc.right - rc.left;
  if (w < 320) w = 320;
  if (g_win.btn_release_json) {
    MoveWindow(g_win.btn_release_json, w - 608, 22, 76, 26, TRUE);
  }
  if (g_win.btn_checksums) {
    MoveWindow(g_win.btn_checksums, w - 526, 22, 84, 26, TRUE);
  }
  if (g_win.btn_verify) {
    MoveWindow(g_win.btn_verify, w - 436, 22, 82, 26, TRUE);
  }
  if (g_win.btn_registry) {
    MoveWindow(g_win.btn_registry, w - 348, 22, 74, 26, TRUE);
  }
  if (g_win.btn_reload) {
    MoveWindow(g_win.btn_reload, w - 278, 22, 72, 26, TRUE);
  }
  if (g_win.btn_check_all) {
    MoveWindow(g_win.btn_check_all, w - 200, 22, 100, 26, TRUE);
    EnableWindow(g_win.btn_check_all, g_win.check_all_busy ? FALSE : TRUE);
  }
  if (g_win.btn_theme) {
    MoveWindow(g_win.btn_theme, w - 94, 22, 74, 26, TRUE);
  }
  if (g_win.edt_search) {
    const RECT sbox = win_search_box_rect(w);
#ifdef NHUB_HAS_NUI
    const int right_pad = g_win.search_query.empty() ? 6 : 22;
    MoveWindow(g_win.edt_search, sbox.left + 26, sbox.top + 4,
               (sbox.right - sbox.left) - 26 - right_pad, 16, TRUE);
#else
    MoveWindow(g_win.edt_search, sbox.left, sbox.top,
               sbox.right - sbox.left, sbox.bottom - sbox.top, TRUE);
#endif
  }
  if (g_win.cmb_app_filter) {
    MoveWindow(g_win.cmb_app_filter, (w > 200) ? (w - 178) : 28, 154, 148, 120, TRUE);
  }
  if (g_win.btn_live_probe) {
    const int sw_x = 404;
    const int sw_show = (w >= 640) ? SW_SHOW : SW_HIDE;
    ShowWindow(g_win.btn_live_probe, sw_show);
    MoveWindow(g_win.btn_live_probe, sw_x, 189, 156, 24, TRUE);
  }
  /* Dedicated Self Card for nhub itself (y = 224..326) */
  if (g_win.btn_self_releases) {
    MoveWindow(g_win.btn_self_releases, w - 126, 244, 90, 28, TRUE);
  }
  if (g_win.btn_self_update) {
    MoveWindow(g_win.btn_self_update, w - 210, 244, 78, 28, TRUE);
    EnableWindow(g_win.btn_self_update, g_win.install_busy ? FALSE : TRUE);
  }
  if (g_win.btn_self_check) {
    const auto sit = g_win.row_updates.find("nhub");
    const bool self_checking = (sit != g_win.row_updates.end() && sit->second.phase == RowUpdatePhase::CHECKING);
    MoveWindow(g_win.btn_self_check, w - 286, 244, 70, 28, TRUE);
    EnableWindow(g_win.btn_self_check, (self_checking || g_win.install_busy) ? FALSE : TRUE);
  }
  int y = 336;
  int visible_count = 0;
  for (size_t i = 0; i < g_win.btn_releases.size(); i++) {
    if (!g_win.btn_releases[i]) continue;
    visible_count++;
    MoveWindow(g_win.btn_releases[i], w - 126, y + 18, 90, 28, TRUE);
    int bx = w - 126;
    if (i < g_win.btn_installs.size() && g_win.btn_installs[i]) {
      bx -= 84;
      MoveWindow(g_win.btn_installs[i], bx, y + 18, 78, 28, TRUE);
      EnableWindow(g_win.btn_installs[i], g_win.install_busy ? FALSE : TRUE);
    }
    if (i < g_win.btn_checks.size() && g_win.btn_checks[i]) {
      bx -= 76;
      MoveWindow(g_win.btn_checks[i], bx, y + 18, 70, 28, TRUE);
      bool row_checking = false;
      if (i < g_win.snap.apps.size()) {
        const auto rit = g_win.row_updates.find(g_win.snap.apps[i].id);
        row_checking = (rit != g_win.row_updates.end() && rit->second.phase == RowUpdatePhase::CHECKING);
      }
      EnableWindow(g_win.btn_checks[i], row_checking ? FALSE : TRUE);
    }
    if (i < g_win.btn_launches.size() && g_win.btn_launches[i]) {
      bx -= 88;
      MoveWindow(g_win.btn_launches[i], bx, y + 18, 82, 28, TRUE);
    }
    if (i < g_win.btn_daemons.size() && g_win.btn_daemons[i]) {
      bx -= 80;
      MoveWindow(g_win.btn_daemons[i], bx, y + 18, 74, 28, TRUE);
    }
    y += 132;
  }
  if (visible_count == 0) {
    y += 116;
  }
  y += 20;
  int rx = w - 36;
  if (g_win.btn_open_release) {
    rx -= 110;
    MoveWindow(g_win.btn_open_release, rx, y + 20, 110, 28, TRUE);
    rx -= 6;
  }
  if (g_win.btn_open_checksums) {
    rx -= 98;
    MoveWindow(g_win.btn_open_checksums, rx, y + 20, 98, 28, TRUE);
    rx -= 6;
  }
  if (g_win.btn_open_download) {
    rx -= 86;
    MoveWindow(g_win.btn_open_download, rx, y + 20, 86, 28, TRUE);
    rx -= 6;
  }
  if (g_win.btn_next_asset) {
    rx -= 86;
    MoveWindow(g_win.btn_next_asset, rx, y + 20, 86, 28, TRUE);
  }
  if (g_win.btn_copy_sha256) {
    const ReleaseAlertCopy ralert = format_release_alert(g_win.release);
    int sha_top = y + (ralert.visible ? 172 : 112);
    int cw = (w > 160) ? 98 : 74;
    if (g_win.sha_expanded) {
      ShowWindow(g_win.btn_copy_sha256, SW_SHOW);
      MoveWindow(g_win.btn_copy_sha256, w - 36 - cw - 6, sha_top + 32 + 2, cw, 22, TRUE);
    } else {
      ShowWindow(g_win.btn_copy_sha256, SW_HIDE);
    }
  }
  if (g_win.btn_asset_prev || g_win.btn_asset_next) {
    const ReleaseAlertCopy ralert = format_release_alert(g_win.release);
    const std::string sha_block = format_release_sha256_block(g_win.release);
    const ReleaseAssetPage apg = paginate_release_assets(
        g_win.release, g_win.asset_page, WinState::kWinAssetPageSize);
    int tbl_y = y + 112 + (ralert.visible ? 60 : 0) +
                win_sha_section_height(!sha_block.empty(), g_win.sha_expanded);
    int pg_y = tbl_y + 22 + static_cast<int>(apg.rows.size()) * 22 + 4;
    int bw = 64;
    if (g_win.btn_asset_next) {
      MoveWindow(g_win.btn_asset_next, w - 36 - bw, pg_y, bw, 24, TRUE);
      EnableWindow(g_win.btn_asset_next, g_win.asset_can_next ? TRUE : FALSE);
    }
    if (g_win.btn_asset_prev) {
      MoveWindow(g_win.btn_asset_prev, w - 36 - bw * 2 - 6, pg_y, bw, 24, TRUE);
      EnableWindow(g_win.btn_asset_prev, g_win.asset_can_prev ? TRUE : FALSE);
    }
  }
}

void rebuild_release_buttons(HWND hwnd) {
  for (HWND b : g_win.btn_releases) {
    if (b) DestroyWindow(b);
  }
  g_win.btn_releases.clear();
  for (HWND b : g_win.btn_installs) {
    if (b) DestroyWindow(b);
  }
  g_win.btn_installs.clear();
  for (HWND b : g_win.btn_checks) {
    if (b) DestroyWindow(b);
  }
  g_win.btn_checks.clear();
  for (HWND b : g_win.btn_launches) {
    if (b) DestroyWindow(b);
  }
  g_win.btn_launches.clear();
  for (HWND b : g_win.btn_daemons) {
    if (b) DestroyWindow(b);
  }
  g_win.btn_daemons.clear();
  if (g_win.btn_open_release) {
    DestroyWindow(g_win.btn_open_release);
    g_win.btn_open_release = nullptr;
  }
  if (g_win.btn_open_download) {
    DestroyWindow(g_win.btn_open_download);
    g_win.btn_open_download = nullptr;
  }
  if (g_win.btn_open_checksums) {
    DestroyWindow(g_win.btn_open_checksums);
    g_win.btn_open_checksums = nullptr;
  }
  if (g_win.btn_next_asset) {
    DestroyWindow(g_win.btn_next_asset);
    g_win.btn_next_asset = nullptr;
  }
  if (g_win.btn_copy_sha256) {
    DestroyWindow(g_win.btn_copy_sha256);
    g_win.btn_copy_sha256 = nullptr;
  }
  if (g_win.btn_asset_prev) {
    DestroyWindow(g_win.btn_asset_prev);
    g_win.btn_asset_prev = nullptr;
  }
  if (g_win.btn_asset_next) {
    DestroyWindow(g_win.btn_asset_next);
    g_win.btn_asset_next = nullptr;
  }
  RECT rc;
  GetClientRect(hwnd, &rc);
  int w = rc.right - rc.left;
  if (w < 320) w = 320;
  int y = 336;
  for (size_t i = 0; i < g_win.snap.apps.size(); i++) {
    const auto &app = g_win.snap.apps[i];
    if (!app_matches_query(app.installed_bins, app.port_open, g_win.app_filter,
                           app.id, app.repo, app.description, app.port, g_win.search_query)) {
      g_win.btn_daemons.push_back(nullptr);
      g_win.btn_launches.push_back(nullptr);
      g_win.btn_checks.push_back(nullptr);
      g_win.btn_installs.push_back(nullptr);
      g_win.btn_releases.push_back(nullptr);
      continue;
    }
    const bool has_launch = !g_win.snap.apps[i].studio_path.empty();
    HWND db = nullptr;
    if (!g_win.snap.apps[i].daemon_path.empty() && !g_win.snap.apps[i].port_open) {
      db = make_win_button(hwnd, L"Start", ID_BTN_DAEMON_BASE + static_cast<int>(i),
                           w - (has_launch ? 458 : 368), y + 18, 74, 28);
    }
    g_win.btn_daemons.push_back(db);
    HWND lb = nullptr;
    if (has_launch) {
      lb = make_win_button(hwnd, L"Launch", ID_BTN_LAUNCH_BASE + static_cast<int>(i),
                           w - 374, y + 18, 82, 28);
    }
    g_win.btn_launches.push_back(lb);
    HWND cb = make_win_button(hwnd, L"Check", ID_BTN_CHECK_BASE + static_cast<int>(i),
                              w - 286, y + 18, 70, 28);
    g_win.btn_checks.push_back(cb);
    const std::wstring w_inst_lbl =
        utf8_to_wide(app_install_button_label(app.installed_bins, app.target_bins));
    HWND ib = make_win_button(hwnd, w_inst_lbl.c_str(), ID_BTN_INSTALL_BASE + static_cast<int>(i),
                              w - 210, y + 18, 78, 28);
    if (ib && g_win.install_busy) EnableWindow(ib, FALSE);
    g_win.btn_installs.push_back(ib);
    HWND b = make_win_button(hwnd, L"Releases", ID_BTN_BASE + static_cast<int>(i),
                             w - 126, y + 18, 90, 28);
    g_win.btn_releases.push_back(b);
    y += 132;
  }
  y += 20;
  if (g_win.release.active) {
    int rx = w - 36;
    if (!g_win.release.html_url.empty()) {
      rx -= 110;
      g_win.btn_open_release = make_win_button(hwnd, L"Open Release", ID_BTN_OPEN_RELEASE, rx, y + 20, 110, 28);
      rx -= 6;
    }
    if (!g_win.release.checksums_url.empty()) {
      rx -= 98;
      g_win.btn_open_checksums = make_win_button(hwnd, L"SHA256SUMS", ID_BTN_OPEN_CHECKSUMS, rx, y + 20, 98, 28);
      rx -= 6;
    }
    if (!g_win.release.download_url.empty()) {
      rx -= 86;
      g_win.btn_open_download = make_win_button(hwnd, L"Download", ID_BTN_OPEN_DOWNLOAD, rx, y + 20, 86, 28);
      rx -= 6;
    }
    if (g_win.release.assets.size() > 1U) {
      rx -= 86;
      g_win.btn_next_asset = make_win_button(hwnd, L"Next Asset", ID_BTN_NEXT_ASSET, rx, y + 20, 86, 28);
    }
    if (!format_release_sha256_block(g_win.release).empty()) {
      int cw = (w > 160) ? 98 : 74;
      g_win.btn_copy_sha256 = make_win_button(hwnd, L"Copy SHA-256", ID_BTN_COPY_SHA256, w - 36 - cw - 6, y + 114, cw, 22);
    }
    const ReleaseAssetPage apg = paginate_release_assets(
        g_win.release, g_win.asset_page, WinState::kWinAssetPageSize);
    g_win.asset_page = apg.page;
    g_win.asset_can_prev = apg.can_prev;
    g_win.asset_can_next = apg.can_next;
    if (!apg.rows.empty()) {
      g_win.btn_asset_prev = make_win_button(hwnd, L"< Prev", ID_BTN_ASSET_PREV, 0, 0, 64, 24);
      g_win.btn_asset_next = make_win_button(hwnd, L"Next >", ID_BTN_ASSET_NEXT, 0, 0, 64, 24);
      if (g_win.btn_asset_prev) EnableWindow(g_win.btn_asset_prev, g_win.asset_can_prev ? TRUE : FALSE);
      if (g_win.btn_asset_next) EnableWindow(g_win.btn_asset_next, g_win.asset_can_next ? TRUE : FALSE);
    }
  } else {
    g_win.asset_page = 0U;
    g_win.asset_can_prev = false;
    g_win.asset_can_next = false;
  }
}

void paint_hub_window(HWND hwnd, HDC hdc) {
  RECT rc;
  GetClientRect(hwnd, &rc);
  int w = rc.right - rc.left;
#ifdef NHUB_HAS_NUI
  const nui::Palette &p = g_win.theme.palette;
  FillRect(hdc, &rc, g_win.theme.br_bg);
  nui::draw_stripe(hdc, w, p);

  RECT header = {0, 4, w, 68};
  nui::win32::draw_header(hdc, header, L"nhub \x2014 N2FlowJS Hub", L"Central Updater, SHA-256 Verifier & Launcher", g_win.theme);

  SetBkMode(hdc, TRANSPARENT);
  HFONT oldf = reinterpret_cast<HFONT>(SelectObject(hdc, g_win.theme.font_ui));

  if (w >= 1020) {
    const HubStatusDotCopy hs = summarize_hub_status_dot(
        g_win.live_probe_enabled, g_win.snap.total_running, g_win.snap.apps.size());
    if (g_win.install_busy && g_win.busy_self_update) {
      const std::wstring wupd = L"Updating Hub...";
      RECT dot_rc = {w - 740, 22, w - 616, 48};
      nui::win32::draw_status_dot(hdc, dot_rc, wupd.c_str(), NUI_TONE_WARN, g_win.theme);
    } else {
      RECT dot_rc = {w - 740, 22, w - 616, 48};
      const std::wstring wdot = utf8_to_wide(hs.label);
      nui::win32::draw_status_dot(hdc, dot_rc, wdot.c_str(), nui_tone_from_name(hs.tone), g_win.theme);
    }
  }

  /* 4-card KPI row matching GTK3 Studio */
  int inner_w = (w > 40) ? (w - 40) : 300;
  int gap = 12;
  int card_w = (inner_w - 3 * gap) / 4;
  std::string installed_str =
      std::to_string(g_win.snap.total_installed) + " / " + std::to_string(g_win.snap.total_bins);
  std::string running_str =
      std::to_string(g_win.snap.total_running) + " / " + std::to_string(g_win.snap.apps.size());
  std::string count_str = std::to_string(g_win.snap.apps.size());
  const char *kpi_labels[4] = {"MANAGED APPS", "RUNNING SERVICES", "INSTALLED BINS", "REGISTRY SOURCE"};
  const std::string kpi_vals[4] = {count_str, running_str, installed_str, g_win.snap.source};
  for (int k = 0; k < 4; k++) {
    int x0 = 20 + k * (card_w + gap);
    RECT krc = {x0, 82, x0 + card_w, 144};
    nui::win32::draw_card(hdc, krc, p);
    SelectObject(hdc, g_win.theme.font_bold);
    SetTextColor(hdc, p.text_muted);
    TextOutA(hdc, x0 + 14, 92, kpi_labels[k], static_cast<int>(std::strlen(kpi_labels[k])));
    SelectObject(hdc, g_win.theme.font_ui);
    SetTextColor(hdc, p.accent_text);
    RECT vrc = {x0 + 14, 114, x0 + card_w - 10, 138};
    DrawTextA(hdc, kpi_vals[k].c_str(), -1, &vrc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
  }

  RECT tb_rc = {20, 148, w - 20, 184};
  nui::win32::draw_toolbar(hdc, tb_rc, g_win.theme);
  RECT prog_rc = {30, 152, (w > 390) ? (w - 366) : (w - 30), 180};
  if (g_win.install_busy && g_win.busy_self_update) {
    RECT sk_rc = {prog_rc.left, prog_rc.top + 2, prog_rc.right, prog_rc.bottom - 2};
    nui::win32::draw_skeleton_lines(hdc, sk_rc, 2U, g_win.theme, 10, 4);
  } else {
    nui::win32::draw_progress_bar(
        hdc, prog_rc, L"Ecosystem Install Coverage",
        compute_install_percent(g_win.snap.total_installed, g_win.snap.total_bins),
        g_win.theme);
  }
  nui::win32::draw_search_box(
      hdc, win_search_box_rect(w), L"",
      g_win.search_query.empty() ? L"" : L" ", g_win.theme);

  {
    const AppFilterCounts counts = compute_app_filter_counts(g_win.snap, g_win.search_query);
    const size_t cnts[3] = {counts.all, counts.installed, counts.running};
    RECT chip_rc[3];
    compute_win_app_chip_rects(chip_rc);
    const int active_ci = app_filter_index(g_win.app_filter);
    std::wstring wseg[3];
    const wchar_t *wseg_ptrs[3];
    for (int ci = 0; ci < 3; ci++) {
      const std::string lbl =
          std::string(app_filter_chip_label(ci)) + " (" + std::to_string(cnts[ci]) + ")";
      wseg[ci] = utf8_to_wide(lbl);
      wseg_ptrs[ci] = wseg[ci].c_str();
    }
    RECT seg_rc = {chip_rc[0].left, chip_rc[0].top, chip_rc[2].right, chip_rc[2].bottom};
    nui::win32::draw_segmented(hdc, seg_rc, wseg_ptrs, 3U, active_ci, g_win.theme, true, false);
    const size_t vis = count_visible_apps(g_win.snap, g_win.app_filter, g_win.search_query);
    if (w >= 860) {
      const HubBreadcrumbCopy bc =
          format_hub_breadcrumbs(g_win.app_filter, g_win.search_query, &g_win.release);
      const std::wstring w_root = utf8_to_wide(bc.root_label ? bc.root_label : "");
      const std::wstring w_scope = utf8_to_wide(bc.scope_label);
      const std::wstring w_leaf = utf8_to_wide(bc.leaf_label);
      const wchar_t *bc_items[3] = {w_root.c_str(), w_scope.c_str(), w_leaf.c_str()};
      RECT bc_rc = {572, 188, w - 120, 214};
      nui::win32::draw_breadcrumbs(hdc, bc_rc, bc_items, 3U, g_win.theme);
    }
    const int summary_left = (w >= 860) ? (w - 116) : ((w >= 640) ? 568 : (chip_rc[2].right + 12));
    if (w - 20 > summary_left) {
      const AppFilterTagCopy ftag =
          format_app_filter_tag(g_win.app_filter, vis, g_win.snap.apps.size());
      const std::wstring wftag = utf8_to_wide(ftag.label);
      const int avail_w = (w - 20) - summary_left;
      const int tag_w = (avail_w > 112) ? 112 : avail_w;
      RECT trc = {(w - 20) - tag_w, 190, w - 20, 212};
      nui::win32::draw_tag(hdc, trc, wftag.c_str(), g_win.theme, nui_tone_from_name(ftag.tone), false);
    }
  }

  /* Dedicated Self Card for nhub itself (y = 224..326) */
  {
    RECT scard = {20, 224, w - 20, 326};
    nui::win32::draw_card(hdc, scard, p);
    AppRowUpdateState self_st;
    auto sit = g_win.row_updates.find("nhub");
    if (sit != g_win.row_updates.end()) {
      self_st = sit->second;
    } else {
      self_st.local_version = NHUB_VERSION_STR;
    }
    const RowUpdateBadgeCopy scopy = format_row_update_status("nhub", true, 2U, 2U, self_st);
    const int sright = (w > 360) ? (w - 298) : (w - 36);
    const HubAppAvatarCopy sav = format_hub_app_avatar("nhub", scopy.tone);
    const std::wstring w_sav = utf8_to_wide(sav.label);
    RECT sav_rc = {32, 241, 66, 275};
    nui::win32::draw_avatar(hdc, sav_rc, w_sav.c_str(), g_win.theme, nui_tone_from_name(sav.tone));
    RECT sitem_rc = {74, 232, sright, 284};
    std::wstring sw_title = utf8_to_wide("nhub (This App)  \xE2\x80\x94  N2FlowJS/nhub");
    std::wstring sw_sub = utf8_to_wide(scopy.detail);
    std::wstring sw_badge = utf8_to_wide(scopy.badge);
    nui::win32::draw_list_item(
        hdc,
        sitem_rc,
        sw_title.c_str(),
        sw_sub.c_str(),
        sw_badge.c_str(),
        nui_tone_from_name(scopy.tone),
        g_win.theme,
        self_st.phase == RowUpdatePhase::UPDATE_AVAILABLE ||
            self_st.phase == RowUpdatePhase::RESTART_REQUIRED);
    const SelfUpdateStepperState stp = format_self_update_stepper(
        self_st.phase, g_win.install_busy, g_win.busy_self_update);
    if (stp.visible) {
      const bool busy_step =
          (self_st.phase == RowUpdatePhase::CHECKING || self_st.phase == RowUpdatePhase::UPDATING ||
           (g_win.install_busy && g_win.busy_self_update));
      const int step_right = (busy_step && w >= 760) ? 510 : (w - 36);
      RECT step_rc = {36, 289, step_right, 315};
#ifdef NHUB_HAS_NUI
      const std::wstring w_l0 = utf8_to_wide(stp.labels[0]);
      const std::wstring w_l1 = utf8_to_wide(stp.labels[1]);
      const std::wstring w_l2 = utf8_to_wide(stp.labels[2]);
      const wchar_t *slabels[3] = {w_l0.c_str(), w_l1.c_str(), w_l2.c_str()};
      nui::win32::draw_stepper(hdc, step_rc, slabels, stp.states, 3U, g_win.theme);
#else
      std::string ftxt;
      for (int k = 0; k < 3; ++k) {
        if (k > 0) ftxt += "  >  ";
        ftxt += std::to_string(k + 1) + ". " + stp.labels[k];
        if (stp.states[k] == 2) ftxt += " [ok]";
        else if (stp.states[k] == 1) ftxt += " [...]";
      }
      std::wstring w_ftxt = utf8_to_wide(ftxt);
      DrawTextW(hdc, w_ftxt.c_str(), -1, &step_rc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
#endif
      if (busy_step && w >= 760) {
        const HubSpinnerCopy hsp = format_row_spinner_copy(
            self_st.phase, g_win.install_busy, g_win.busy_self_update, "nhub");
        RECT ssk = {524, 291, w - 36, 313};
        if (hsp.active) {
          std::wstring wsp = utf8_to_wide(hsp.label);
#ifdef NHUB_HAS_NUI
          nui::win32::draw_spinner(hdc, ssk, g_win.spinner_phase, wsp.c_str(), g_win.theme, hsp.size_px);
#else
          DrawTextW(hdc, wsp.c_str(), -1, &ssk, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
#endif
        } else {
          nui::win32::draw_skeleton_lines(hdc, ssk, 1U, g_win.theme, 10, 2);
        }
      }
    } else if (self_st.phase == RowUpdatePhase::CHECKING || self_st.phase == RowUpdatePhase::UPDATING) {
      const HubSpinnerCopy hsp = format_row_spinner_copy(
          self_st.phase, g_win.install_busy, g_win.busy_self_update, "nhub");
      RECT ssk = {36, 291, w - 36, 313};
      std::wstring wsp = utf8_to_wide(hsp.label);
#ifdef NHUB_HAS_NUI
      nui::win32::draw_spinner(hdc, ssk, g_win.spinner_phase, wsp.c_str(), g_win.theme, hsp.size_px);
#else
      DrawTextW(hdc, wsp.c_str(), -1, &ssk, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
#endif
    }
  }

  int y = 336;
  int visible_apps = static_cast<int>(count_visible_apps(g_win.snap, g_win.app_filter, g_win.search_query));
  if (g_win.snap.apps.empty() || visible_apps == 0) {
    const EmptyStateCopy ac = g_win.snap.apps.empty()
                                  ? apps_empty_state_copy()
                                  : filtered_apps_empty_state_copy(g_win.app_filter, g_win.search_query);
    RECT empty_rc = {20, y, w - 20, y + 102};
    std::wstring wt = utf8_to_wide(ac.title);
    std::wstring wd = utf8_to_wide(ac.description);
    nui::win32::draw_empty_state(hdc, empty_rc, wt.c_str(), wd.c_str(), g_win.theme);
    y += 116;
  } else {
    for (size_t i = 0; i < g_win.snap.apps.size(); i++) {
      if (!app_matches_query(g_win.snap.apps[i].installed_bins, g_win.snap.apps[i].port_open,
                             g_win.app_filter, g_win.snap.apps[i].id, g_win.snap.apps[i].repo,
                             g_win.snap.apps[i].description, g_win.snap.apps[i].port, g_win.search_query)) {
        continue;
      }
      const auto &app = g_win.snap.apps[i];
      RECT card = {20, y, w - 20, y + 122};
      nui::win32::draw_card(hdc, card, p);
      const bool has_launch = !app.studio_path.empty();
      const bool has_start = (!app.daemon_path.empty() && !app.port_open);
      int right_pad = 300 + (has_launch ? 90 : 0) + (has_start ? 82 : 0);
      int dright = (w > right_pad + 96) ? (w - right_pad) : (w - 36);
      const AppListItemCopy item = format_app_list_item(
          app.id, app.repo, app.port, app.port_open, app.installed_bins, app.target_bins,
          format_app_detail(app));
      RECT item_rc = {32, y + 6, (dright > 64) ? (dright - 4) : (w - 32), y + 54};
      std::wstring w_title = utf8_to_wide(item.title);
      std::wstring w_sub = utf8_to_wide(item.subtitle);
      std::wstring w_badge = utf8_to_wide(item.badge);
      nui::win32::draw_list_item(
          hdc,
          item_rc,
          w_title.c_str(),
          w_sub.empty() ? nullptr : w_sub.c_str(),
          w_badge.empty() ? nullptr : w_badge.c_str(),
          nui_tone_from_name(item.tone),
          g_win.theme,
          item.selected);
      /* Per-row independent update status line */
      AppRowUpdateState rst;
      auto rit = g_win.row_updates.find(app.id);
      if (rit != g_win.row_updates.end()) {
        rst = rit->second;
      } else {
        rst.local_version = app.installed_version;
      }
      const RowUpdateBadgeCopy rcopy = format_row_update_status(
          app.id, false, app.installed_bins, app.target_bins, rst);
      RECT rbadge_rc = {36, y + 58, 162, y + 80};
      std::wstring w_rbadge = utf8_to_wide(rcopy.badge);
      nui::win32::draw_badge_tone(
          hdc, rbadge_rc, w_rbadge.c_str(), g_win.theme.font_bold, p,
          nui_tone_from_name(rcopy.tone));
      const bool busy_this = is_app_install_busy(
          g_win.install_busy, g_win.busy_self_update, g_win.busy_target, app.id);
      const HubSpinnerCopy rsp = format_row_spinner_copy(
          rst.phase, g_win.install_busy, busy_this, app.id.c_str());
      if (rsp.active) {
        RECT rsk = {172, y + 58, w - 36, y + 80};
        std::wstring wrsp = utf8_to_wide(rsp.label);
#ifdef NHUB_HAS_NUI
        nui::win32::draw_spinner(hdc, rsk, g_win.spinner_phase, wrsp.c_str(), g_win.theme, rsp.size_px);
#else
        DrawTextW(hdc, wrsp.c_str(), -1, &rsk, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
#endif
      } else {
        RECT rtxt = {172, y + 58, w - 36, y + 80};
        SelectObject(hdc, g_win.theme.font_ui);
        SetTextColor(hdc, p.text_muted);
        std::wstring w_rdet = utf8_to_wide(rcopy.detail);
        DrawTextW(hdc, w_rdet.c_str(), -1, &rtxt,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
      }
      wchar_t w_plbl[64] = {0};
      std::swprintf(w_plbl, sizeof(w_plbl) / sizeof(w_plbl[0]), L"Installed Bins (%llu/%llu)",
                    static_cast<unsigned long long>(app.installed_bins),
                    static_cast<unsigned long long>(app.target_bins));
      RECT aprog = {36, y + 86, w - 36, y + 114};
      if (is_app_install_busy(g_win.install_busy, g_win.busy_self_update, g_win.busy_target, app.id)) {
        RECT sk_rc = {aprog.left, aprog.top + 2, aprog.right, aprog.bottom - 2};
        nui::win32::draw_skeleton_lines(hdc, sk_rc, 2U, g_win.theme, 9, 4);
      } else {
        nui::win32::draw_progress_bar(
            hdc, aprog, w_plbl,
            compute_install_percent(app.installed_bins, app.target_bins),
            g_win.theme);
      }
      y += 132;
    }
  }
  {
    const HubSectionCopy sec = hub_section_copy();
    std::wstring wdiv = utf8_to_wide(sec.release_divider);
    RECT div_rc = {20, y - 2, w - 20, y + 16};
    nui::win32::draw_divider(hdc, div_rc, g_win.theme, wdiv.c_str());
  }
  y += 20;
  if (g_win.release.active) {
    const std::string sha_block = format_release_sha256_block(g_win.release);
    const ReleaseAlertCopy ralert = format_release_alert(g_win.release);
    const ReleaseAssetPage apg = paginate_release_assets(
        g_win.release, g_win.asset_page, WinState::kWinAssetPageSize);
    const std::vector<ReleaseAssetTableRow> &asset_rows = apg.rows;
    int rel_next_y = y + 112;
    if (ralert.visible) {
      rel_next_y += 60;
    }
    if (!sha_block.empty()) {
      rel_next_y += win_sha_section_height(true, g_win.sha_expanded);
    }
    const int rcard_h = (rel_next_y - y) + (asset_rows.empty() ? 8 : (62 + static_cast<int>(asset_rows.size()) * 22));
    RECT rcard = {20, y, w - 20, y + rcard_h};
    nui::win32::draw_card(hdc, rcard, p);
    SelectObject(hdc, g_win.theme.font_bold);
    SetTextColor(hdc, p.accent_text);
    TextOutA(hdc, 36, y + 12, "Release & Checksum Verification", 31);
    const char *rbadge_lbl = release_status_badge_label(g_win.release.status);
    const char *rbadge_tone_str = release_status_tone(g_win.release.status);
    if (w >= 460) {
      RECT rbadge_rc = {284, y + 9, 380, y + 31};
      std::wstring w_rbadge = utf8_to_wide(rbadge_lbl);
      nui::win32::draw_badge_tone(
          hdc, rbadge_rc, w_rbadge.c_str(), g_win.theme.font_bold, p,
          nui_tone_from_name(rbadge_tone_str));
    }
    SelectObject(hdc, g_win.theme.font_mono);
    SetTextColor(hdc, std::strcmp(rbadge_tone_str, "err") == 0 ? p.err_text : p.text);
    std::string rsum = format_release_summary(g_win.release);
    int rel_pad = 44 +
                  (g_win.btn_open_release != nullptr ? 116 : 0) +
                  (g_win.btn_open_checksums != nullptr ? 104 : 0) +
                  (g_win.btn_open_download != nullptr ? 92 : 0) +
                  (g_win.btn_next_asset != nullptr ? 92 : 0);
    int rright = (w > rel_pad + 80) ? (w - rel_pad) : (w - 36);
    RECT rrc = {36, y + 36, rright, y + 58};
    DrawTextA(hdc, rsum.c_str(), -1, &rrc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    const ReleaseKvFields rkv = format_release_kv_fields(g_win.release);
    const int kv_inner = (w > 88) ? (w - 72) : 280;
    const int kv_gap = 8;
    const int kv_w = (kv_inner - 4 * kv_gap) / 5;
    const wchar_t *kv_keys[5] = {
        L"RELEASE TAG", L"ASSET SIZE", L"DISK SIZE", L"VERSION CHECK", L"SHA-256 DIGEST"};
    const std::string kv_vals[5] = {
        rkv.tag, rkv.asset_size, rkv.disk_size, rkv.update, rkv.sha256_preview};
    for (int k = 0; k < 5; k++) {
      int kx = 36 + k * (kv_w + kv_gap);
      RECT kv_rc = {kx, y + 64, kx + kv_w, y + 106};
      std::wstring w_kval = utf8_to_wide(kv_vals[k]);
      nui::win32::draw_kv_item(hdc, kv_rc, kv_keys[k], w_kval.c_str(), g_win.theme);
    }
    int draw_y = y + 112;
    if (ralert.visible) {
      RECT alert_rc = {36, draw_y, w - 36, draw_y + 54};
      std::wstring w_atitle = utf8_to_wide(ralert.title);
      std::wstring w_adesc = utf8_to_wide(ralert.description);
      nui::win32::draw_alert(
          hdc, alert_rc, w_atitle.c_str(), w_adesc.c_str(), g_win.theme,
          nui_tone_from_name(ralert.tone.c_str()));
      draw_y += 60;
    }
    if (!sha_block.empty()) {
      const ShaAccordionCopy sha_acc = format_sha_accordion_copy(g_win.sha_expanded, g_win.release);
      RECT hdr_rc = {36, draw_y, w - 36, draw_y + 28};
      std::wstring w_sum = utf8_to_wide(sha_acc.summary);
#ifdef NHUB_HAS_NUI
      nui::win32::draw_accordion_header(
          hdc, hdr_rc, L"SHA-256 Verification Digests", g_win.sha_expanded, g_win.theme, w_sum.c_str());
#else
      HBRUSH hbr = CreateSolidBrush(RGB(238, 242, 246));
      HPEN hpen = CreatePen(PS_SOLID, 1, RGB(203, 213, 225));
      HGDIOBJ obr = SelectObject(hdc, hbr);
      HGDIOBJ op = SelectObject(hdc, hpen);
      Rectangle(hdc, hdr_rc.left, hdr_rc.top, hdr_rc.right, hdr_rc.bottom);
      SelectObject(hdc, op);
      SelectObject(hdc, obr);
      DeleteObject(hpen);
      DeleteObject(hbr);
      std::wstring w_title = utf8_to_wide((g_win.sha_expanded ? "v  " : ">  ") + sha_acc.title);
      RECT trc = {hdr_rc.left + 10, hdr_rc.top, hdr_rc.right - 10, hdr_rc.bottom};
      DrawTextW(hdc, w_title.c_str(), -1, &trc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
#endif
      if (g_win.sha_expanded) {
        RECT sha_rc = {36, draw_y + 32, w - 36, draw_y + 98};
        std::wstring w_sha = utf8_to_wide(sha_block);
        nui::win32::draw_code_block(
            hdc, sha_rc, L"SHA-256 Verification Digests", w_sha.c_str(), g_win.theme);
      }
      draw_y += win_sha_section_height(true, g_win.sha_expanded);
    }
    if (!asset_rows.empty() && w > 140) {
      const wchar_t *tbl_hdr[3] = {L"RELEASE ASSET", L"SIZE", L"STATE"};
      RECT h_rc = {36, draw_y, w - 36, draw_y + 22};
      nui::win32::draw_table_row(hdc, h_rc, tbl_hdr, 3U, g_win.theme, true, false);
      int row_y = draw_y + 22;
      for (const auto &ar : asset_rows) {
        std::wstring wa = utf8_to_wide(ar.asset);
        std::wstring ws = utf8_to_wide(ar.size);
        std::wstring wt = utf8_to_wide(ar.state);
        const wchar_t *cells[3] = {wa.c_str(), ws.c_str(), wt.c_str()};
        RECT r_rc = {36, row_y, w - 36, row_y + 22};
        nui::win32::draw_table_row(hdc, r_rc, cells, 3U, g_win.theme, false, ar.selected);
        row_y += 22;
      }
      if (w > 220) {
        RECT pg_rc = {36, row_y + 4, w - 176, row_y + 28};
        std::wstring w_pg = utf8_to_wide(apg.info);
        nui::win32::draw_pagination(hdc, pg_rc, w_pg.c_str(), g_win.theme);
      }
    }
  } else {
    const EmptyStateCopy rc_empty = release_empty_state_copy();
    RECT rempty = {20, y, w - 20, y + 68};
    std::wstring wt = utf8_to_wide(rc_empty.title);
    std::wstring wd = utf8_to_wide(rc_empty.description);
    nui::win32::draw_empty_state(hdc, rempty, wt.c_str(), wd.c_str(), g_win.theme);
  }
  int h = rc.bottom - rc.top;
#ifdef NHUB_HAS_NUI
  if (!g_win.release.active && h > y + 168) {
    const HubCalloutCopy co = format_sha_policy_callout(
        g_win.release.status == "verified",
        g_win.release.status == "mismatch");
    const std::wstring wco_t = utf8_to_wide(co.title);
    const std::wstring wco_b = utf8_to_wide(co.body);
    const int co_top = y + 76;
    const int co_bot = co_top + 52;
    if (co_bot <= h - 42) {
      RECT co_rc = {28, co_top, w - 28, co_bot};
      nui::win32::draw_callout(
          hdc, co_rc, wco_t.c_str(), wco_b.c_str(),
          g_win.theme, nui_tone_from_name(co.tone));
    }
    const std::vector<HubTimelineEntry> tl = build_hub_timeline(
        g_win.snap.apps.size(),
        g_win.snap.total_running,
        g_win.release.status == "verified",
        g_win.install_busy && g_win.busy_self_update);
    std::vector<std::wstring> wtitles, wmetas, wdescs;
    std::vector<nui::win32::TimelineItem> titems;
    wtitles.reserve(tl.size());
    wmetas.reserve(tl.size());
    wdescs.reserve(tl.size());
    titems.reserve(tl.size());
    for (const auto &e : tl) {
      wtitles.push_back(utf8_to_wide(e.title));
      wmetas.push_back(utf8_to_wide(e.meta));
      wdescs.push_back(utf8_to_wide(e.desc));
      nui::win32::TimelineItem ti;
      ti.title = wtitles.back().c_str();
      ti.meta = wmetas.back().c_str();
      ti.desc = wdescs.back().c_str();
      ti.tone = nui_tone_from_name(e.tone);
      titems.push_back(ti);
    }
    const int tl_top = co_bot + 10;
    const int tl_bot = h - 42;
    if (tl_bot - tl_top >= 150) {
      RECT tl_rc = {28, tl_top, w - 28, tl_bot};
      nui::win32::draw_timeline(hdc, tl_rc, titems.data(), titems.size(), g_win.theme);
    }
  }
#endif
  if (h > 40) {
    RECT ftr = {0, h - 30, w, h};
    FillRect(hdc, &ftr, g_win.theme.br_surface);
    RECT fline = {0, h - 30, w, h - 29};
    HBRUSH br_f = CreateSolidBrush(p.border);
    FillRect(hdc, &fline, br_f);
    DeleteObject(br_f);
    int toast_right = (w > 240) ? (w - 220) : (w - 20);
    std::wstring w_status = utf8_to_wide(g_win.status_text);
    if (w >= 960) {
      SelectObject(hdc, g_win.theme.font_ui);
      RECT sm = {0, 0, 0, 0};
      DrawTextW(hdc, w_status.c_str(), -1, &sm, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
      const int kbd_min_left = 20 + (sm.right - sm.left) + 32;
      int right_x = toast_right - 8;
      const HubShortcutHint *hints = hub_shortcut_hints();
      const size_t nhints = hub_shortcut_hint_count();
      for (size_t idx = nhints; idx > 0U; --idx) {
        const HubShortcutHint &sh = hints[idx - 1U];
        const std::wstring wlbl = utf8_to_wide(sh.label);
        SelectObject(hdc, g_win.theme.font_ui);
        RECT lm = {0, 0, 0, 0};
        DrawTextW(hdc, wlbl.c_str(), -1, &lm, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        const int lbl_w = lm.right - lm.left;
        std::vector<std::wstring> wk;
        std::vector<const wchar_t *> wp;
        wk.reserve(sh.key_count);
        wp.reserve(sh.key_count);
        HFONT kf = g_win.theme.font_mono ? g_win.theme.font_mono : g_win.theme.font_ui;
        int kbd_w = 0;
        for (size_t ki = 0U; ki < sh.key_count; ++ki) {
          if (ki > 0U) {
            SelectObject(hdc, g_win.theme.font_ui);
            RECT msep = {0, 0, 0, 0};
            DrawTextW(hdc, L"+", -1, &msep, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
            kbd_w += (msep.right - msep.left) + 6;
          }
          wk.push_back(utf8_to_wide(sh.keys[ki]));
          wp.push_back(wk.back().c_str());
          SelectObject(hdc, kf);
          RECT mk = {0, 0, 0, 0};
          DrawTextW(hdc, wp.back(), -1, &mk, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
          int kw = (mk.right - mk.left) + 12;
          if (kw < 20) kw = 20;
          kbd_w += kw + ((ki + 1U < sh.key_count) ? 3 : 0);
        }
        const int total_w = kbd_w + 5 + lbl_w;
        if (right_x - total_w < kbd_min_left) break;
        RECT krc = {right_x - total_w, h - 26, right_x - total_w + kbd_w, h - 4};
        nui::win32::draw_kbd(hdc, krc, wp.data(), wp.size(), g_win.theme, L"+");
        SelectObject(hdc, g_win.theme.font_ui);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, p.text_muted);
        RECT lrc = {right_x - lbl_w, h - 26, right_x, h - 4};
        DrawTextW(hdc, wlbl.c_str(), -1, &lrc, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        right_x -= (total_w + 12);
      }
      if (right_x < toast_right - 8) {
        toast_right = right_x;
      }
    }
    RECT toast_rc = {20, h - 27, toast_right, h - 3};
    nui::win32::draw_toast(
        hdc, toast_rc, w_status.c_str(), g_win.theme,
        nui_tone_from_name(g_win.status_tone.c_str()));
    SelectObject(hdc, g_win.theme.font_mono);
    SetTextColor(hdc, p.text_muted);
    if (w >= 400) {
      RECT sr_rc = {w - 210, h - 27, w - 20, h - 3};
      DrawTextA(hdc, NHUB_COMPANY_NAME "  |  " NHUB_LICENSE_NAME, -1, &sr_rc,
                DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }
  }
  SelectObject(hdc, oldf);
#else
  (void)hwnd;
  (void)w;
  HBRUSH br = CreateSolidBrush(RGB(243, 245, 248));
  FillRect(hdc, &rc, br);
  DeleteObject(br);
#endif
}

void apply_win_app_filter(HWND hwnd, AppFilterMode mode) {
  g_win.app_filter = mode;
  if (g_win.cmb_app_filter) {
    SendMessageW(g_win.cmb_app_filter, CB_SETCURSEL, app_filter_index(mode), 0);
  }
  const size_t visible = count_visible_apps(g_win.snap, g_win.app_filter, g_win.search_query);
  g_win.status_text = format_app_search_status(
      visible, g_win.snap.apps.size(), g_win.app_filter, g_win.search_query);
  g_win.status_tone = (visible == 0U && !g_win.snap.apps.empty()) ? "warn" : "neutral";
  rebuild_release_buttons(hwnd);
  layout_win_controls(hwnd);
  InvalidateRect(hwnd, nullptr, TRUE);
}

LRESULT CALLBACK hub_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
#ifdef NHUB_HAS_NUI
      g_win.theme.init("nhub");
#endif
      g_win.btn_release_json = make_win_button(hwnd, L"Release", ID_BTN_LOAD_RELEASE_JSON, 0, 0, 82, 26);
      g_win.btn_checksums = make_win_button(hwnd, L"Checksums", ID_BTN_LOAD_CHECKSUMS, 0, 0, 88, 26);
      g_win.btn_verify = make_win_button(hwnd, L"Verify File", ID_BTN_VERIFY_FILE, 0, 0, 82, 26);
      g_win.btn_registry = make_win_button(hwnd, L"Registry", ID_BTN_LOAD_REGISTRY, 0, 0, 74, 26);
      g_win.btn_reload = make_win_button(hwnd, L"Reload", ID_BTN_RELOAD, 0, 0, 72, 26);
      g_win.btn_check_all = make_win_button(hwnd, L"Check Updates", ID_BTN_CHECK_ALL, 0, 0, 100, 26);
      g_win.btn_self_check = make_win_button(hwnd, L"Check", ID_BTN_SELF_CHECK, 0, 0, 70, 28);
      g_win.btn_self_update = make_win_button(hwnd, L"Update", ID_BTN_SELF_UPDATE, 0, 0, 78, 28);
      g_win.btn_self_releases = make_win_button(hwnd, L"Releases", ID_BTN_SELF_RELEASES, 0, 0, 90, 28);
      g_win.btn_theme = make_win_button(hwnd, L"Dark", ID_BTN_THEME, 0, 0, 90, 26);
#ifdef NHUB_HAS_NUI
      g_win.edt_search = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                       0, 0, 136, 16, hwnd,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDT_SEARCH)), nullptr, nullptr);
      if (g_win.edt_search && g_win.theme.font_ui) {
        SendMessageW(g_win.edt_search, WM_SETFONT, reinterpret_cast<WPARAM>(g_win.theme.font_ui), TRUE);
      }
#else
      g_win.edt_search = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                       0, 0, 168, 24, hwnd,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDT_SEARCH)), nullptr, nullptr);
#endif
      if (g_win.edt_search) {
        std::wstring wph = utf8_to_wide(hub_section_copy().search_placeholder);
        SendMessageW(g_win.edt_search, 0x1501 /* EM_SETCUEBANNER */, FALSE,
                     reinterpret_cast<LPARAM>(wph.c_str()));
        if (!g_win.search_query.empty()) {
          std::wstring wq = utf8_to_wide(g_win.search_query);
          SetWindowTextW(g_win.edt_search, wq.c_str());
        }
      }
      g_win.cmb_app_filter = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                           0, 0, 148, 120, hwnd,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CMB_APP_FILTER)), nullptr, nullptr);
      if (g_win.cmb_app_filter) {
        SendMessageW(g_win.cmb_app_filter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"All Apps"));
        SendMessageW(g_win.cmb_app_filter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Installed Only"));
        SendMessageW(g_win.cmb_app_filter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Running Only"));
        SendMessageW(g_win.cmb_app_filter, CB_SETCURSEL, 0, 0);
      }
      g_win.btn_live_probe = make_win_button(
          hwnd, L"Live Probe (3s)", ID_BTN_LIVE_PROBE_SWITCH, 404, 189, 156, 24);
      rebuild_release_buttons(hwnd);
      layout_win_controls(hwnd);
      SetTimer(hwnd, ID_TIMER_REFRESH, 3000, nullptr);
      return 0;
    }
    case WM_TIMER:
      if (wp == ID_TIMER_SPINNER) {
        bool any_busy = g_win.install_busy || g_win.check_all_busy;
        if (!any_busy) {
          for (const auto &kv : g_win.row_updates) {
            if (kv.second.phase == RowUpdatePhase::CHECKING ||
                kv.second.phase == RowUpdatePhase::UPDATING) {
              any_busy = true;
              break;
            }
          }
        }
        if (any_busy) {
          g_win.spinner_phase = (g_win.spinner_phase + 24) % 360;
          InvalidateRect(hwnd, nullptr, FALSE);
        } else {
          KillTimer(hwnd, ID_TIMER_SPINNER);
        }
        return 0;
      }
      if (wp == ID_TIMER_COPY_SHA256) {
        g_win.sha256_copied = false;
        KillTimer(hwnd, ID_TIMER_COPY_SHA256);
        if (g_win.btn_copy_sha256) {
          InvalidateRect(g_win.btn_copy_sha256, nullptr, FALSE);
        }
        return 0;
      }
      if (wp == ID_TIMER_QUICK_PROBE) {
        KillTimer(hwnd, ID_TIMER_QUICK_PROBE);
      }
      if ((wp == ID_TIMER_QUICK_PROBE || (wp == ID_TIMER_REFRESH && g_win.live_probe_enabled)) &&
          refresh_hub_ports(&g_win.snap)) {
        rebuild_release_buttons(hwnd);
        layout_win_controls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
      }
      return 0;
    case WM_SIZE:
      layout_win_controls(hwnd);
      InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    case WM_COMMAND: {
      int id = LOWORD(wp);
      if (id == ID_EDT_SEARCH && HIWORD(wp) == EN_CHANGE && g_win.edt_search) {
        wchar_t wbuf[256] = {0};
        GetWindowTextW(g_win.edt_search, wbuf, static_cast<int>(sizeof(wbuf) / sizeof(wbuf[0])));
        char u8[512] = {0};
        WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, u8, static_cast<int>(sizeof(u8)), nullptr, nullptr);
        g_win.search_query = u8;
        const size_t visible = count_visible_apps(g_win.snap, g_win.app_filter, g_win.search_query);
        g_win.status_text = format_app_search_status(
            visible, g_win.snap.apps.size(), g_win.app_filter, g_win.search_query);
        g_win.status_tone = (visible == 0U && !g_win.snap.apps.empty()) ? "warn" : "neutral";
        rebuild_release_buttons(hwnd);
        layout_win_controls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_CMB_APP_FILTER && HIWORD(wp) == CBN_SELCHANGE && g_win.cmb_app_filter) {
        int sel = static_cast<int>(SendMessageW(g_win.cmb_app_filter, CB_GETCURSEL, 0, 0));
        apply_win_app_filter(hwnd, parse_app_filter_index(sel));
        return 0;
      }
      if (id == ID_BTN_LIVE_PROBE_SWITCH) {
        g_win.live_probe_enabled = !g_win.live_probe_enabled;
        if (g_win.live_probe_enabled) {
          SetTimer(hwnd, ID_TIMER_REFRESH, 3000, nullptr);
          if (refresh_hub_ports(&g_win.snap)) {
            rebuild_release_buttons(hwnd);
            layout_win_controls(hwnd);
          }
        } else {
          KillTimer(hwnd, ID_TIMER_REFRESH);
        }
        g_win.status_text = format_live_probe_status(g_win.live_probe_enabled);
        g_win.status_tone = live_probe_status_tone(g_win.live_probe_enabled);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_LOAD_RELEASE_JSON) {
        std::string rel_path;
        if (pick_open_file_win32(hwnd, L"Select GitHub Release JSON File",
                                 L"JSON Files\0*.json\0All Files\0*.*\0",
                                 &rel_path)) {
          g_win.opts.release_json_path = rel_path;
          std::string pref = g_win.opts.asset_name;
          if (pref.empty() && !g_win.opts.verify_file_path.empty()) {
            pref = path_basename(g_win.opts.verify_file_path);
          }
          std::string prev_asset = g_win.release.asset;
          if (pref.empty()) g_win.release.asset.clear();
          if (load_release_json_into_release_state(rel_path, pref, pref.empty(), &g_win.release)) {
            if (g_win.release.asset != prev_asset && !g_win.opts.checksums_path.empty()) {
              (void)load_checksums_into_release_state(g_win.opts.checksums_path, "", &g_win.release);
            }
            g_win.asset_page = find_selected_release_asset_page(g_win.release, WinState::kWinAssetPageSize);
            g_win.status_text = "Loaded release " + g_win.release.tag + " (" + g_win.release.asset +
                                ", " + std::to_string(g_win.release.asset_size) + " B).";
            g_win.status_tone = release_status_tone(g_win.release.status);
          } else {
            g_win.status_text = "Release JSON failed: " + g_win.release.error;
            g_win.status_tone = "err";
          }
          rebuild_release_buttons(hwnd);
          layout_win_controls(hwnd);
          InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
      }
      if (id == ID_BTN_LOAD_CHECKSUMS) {
        std::string sums_path;
        if (pick_open_file_win32(hwnd, L"Select SHA256SUMS File",
                                 L"Checksums Files\0*SHA256*;*.txt;*.sha256\0All Files\0*.*\0",
                                 &sums_path)) {
          g_win.opts.checksums_path = sums_path;
          if (load_checksums_into_release_state(sums_path, g_win.opts.asset_name, &g_win.release)) {
            g_win.status_text = "[" + g_win.release.status + "] " + g_win.release.asset +
                                " expected=" + g_win.release.expected_sha256;
            g_win.status_tone = release_status_tone(g_win.release.status);
          } else {
            g_win.status_text = "Checksums failed: " + g_win.release.error;
            g_win.status_tone = "err";
          }
          rebuild_release_buttons(hwnd);
          layout_win_controls(hwnd);
          InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
      }
      if (id == ID_BTN_VERIFY_FILE) {
        std::string narrow;
        if (pick_open_file_win32(hwnd, L"Select File for SHA-256 Verification",
                                 L"All Files\0*.*\0Executables & Archives\0*.exe;*.msi;*.zip;*.tar.gz\0",
                                 &narrow)) {
          g_win.opts.verify_file_path = narrow;
          if (verify_selected_file_into_release_state(narrow, g_win.opts.asset_name,
                                                       g_win.opts.checksums_path, &g_win.release)) {
            g_win.status_text = "[" + g_win.release.status + "] " + g_win.release.asset +
                                " sha256=" + g_win.release.actual_sha256;
            g_win.status_tone = release_status_tone(g_win.release.status);
          } else {
            g_win.status_text = "Verify failed: " + g_win.release.error;
            g_win.status_tone = "err";
          }
          rebuild_release_buttons(hwnd);
          layout_win_controls(hwnd);
          InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
      }
      if (id == ID_BTN_LOAD_REGISTRY) {
        std::string reg_path;
        if (pick_open_file_win32(hwnd, L"Select App Registry Manifest (apps.json)",
                                 L"JSON Files\0*.json\0All Files\0*.*\0",
                                 &reg_path)) {
          std::string org, rerr;
          size_t app_cnt = 0U;
          if (validate_registry_manifest_file(reg_path, &org, &app_cnt, &rerr)) {
            g_win.opts.registry_path = reg_path;
            g_win.opts.custom_registry = true;
            g_win.snap = load_hub_snapshot(g_win.opts.registry_path.c_str(), g_win.opts.bin_dir.c_str(), !g_win.opts.custom_bin_dir);
            g_win.status_text = "Loaded registry (" + org + ", " + std::to_string(app_cnt) + " apps).";
            g_win.status_tone = "ok";
            rebuild_release_buttons(hwnd);
            layout_win_controls(hwnd);
          } else {
            g_win.status_text = "Registry load failed: " + rerr;
            g_win.status_tone = "err";
          }
          InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
      }
      if (id == ID_BTN_RELOAD) {
        g_win.snap = load_hub_snapshot(g_win.opts.registry_path.c_str(), g_win.opts.bin_dir.c_str(), !g_win.opts.custom_bin_dir);
        populate_local_versions(&g_win.snap, &g_win.row_updates);
        g_win.release = load_release_view(g_win.opts);
        g_win.asset_page = find_selected_release_asset_page(g_win.release, WinState::kWinAssetPageSize);
        g_win.status_text = "Reloaded registry and probed localhost service ports.";
        g_win.status_tone = "neutral";
        rebuild_release_buttons(hwnd);
        layout_win_controls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_SELF_RELEASES) {
#ifdef NHUB_HAS_NUI
        (void)nui::win32::open_url_safe("https://github.com/N2FlowJS/nhub/releases");
#endif
        g_win.status_text = "Opened nhub releases page.";
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_SELF_CHECK) {
        auto &self_st = g_win.row_updates["nhub"];
        if (self_st.phase == RowUpdatePhase::CHECKING || g_win.install_busy) return 0;
        self_st.local_version = NHUB_VERSION_STR;
        self_st.phase = RowUpdatePhase::CHECKING;
        self_st.detail.clear();
        SetTimer(hwnd, ID_TIMER_SPINNER, 80, nullptr);
        g_win.status_text = "Checking N2FlowJS/nhub for updates...";
        g_win.status_tone = "neutral";
        layout_win_controls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        auto alive = g_win.alive;
        std::thread([hwnd, alive]() {
          nhub_registry_app_t self_app;
          nhub_self_app_entry(&self_app);
          auto *payload = new WinRowCheckDonePayload();
          payload->is_self = true;
          (void)nhub_check_app_release(&self_app, NHUB_VERSION_STR, nullptr, &payload->result);
          if (alive && alive->load()) {
            if (!PostMessageW(hwnd, WM_APP_ROW_CHECK_DONE, 0, reinterpret_cast<LPARAM>(payload))) {
              delete payload;
            }
          } else {
            delete payload;
          }
        }).detach();
        return 0;
      }
      if (id == ID_BTN_CHECK_ALL) {
        if (g_win.check_all_busy) return 0;
        g_win.check_all_busy = true;
        SetTimer(hwnd, ID_TIMER_SPINNER, 80, nullptr);
        auto &self_st = g_win.row_updates["nhub"];
        self_st.local_version = NHUB_VERSION_STR;
        if (self_st.phase != RowUpdatePhase::UPDATING) {
          self_st.phase = RowUpdatePhase::CHECKING;
          self_st.detail.clear();
        }
        struct CheckItem {
          nhub_registry_app_t reg_app;
          std::string cur_ver;
          bool is_self = false;
        };
        std::vector<CheckItem> items;
        {
          CheckItem ci;
          nhub_self_app_entry(&ci.reg_app);
          ci.cur_ver = NHUB_VERSION_STR;
          ci.is_self = true;
          items.push_back(ci);
        }
        for (const auto &app : g_win.snap.apps) {
          auto &rst = g_win.row_updates[app.id];
          rst.local_version = app.installed_version;
          if (rst.phase != RowUpdatePhase::UPDATING) {
            rst.phase = RowUpdatePhase::CHECKING;
            rst.detail.clear();
          }
          CheckItem ci;
          if (lookup_registry_app_for_install(g_win.opts.registry_path, app, &ci.reg_app)) {
            ci.cur_ver = app.installed_version;
            ci.is_self = false;
            items.push_back(ci);
          }
        }
        g_win.status_text = "Checking GitHub Releases for nhub and all apps...";
        g_win.status_tone = "neutral";
        layout_win_controls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        auto alive = g_win.alive;
        std::thread([hwnd, alive, items]() {
          size_t updates = 0U;
          size_t errs = 0U;
          for (size_t idx = 0U; idx < items.size(); ++idx) {
            auto *payload = new WinRowCheckDonePayload();
            payload->is_self = items[idx].is_self;
            payload->from_check_all = true;
            payload->is_last_in_batch = (idx + 1U == items.size());
            payload->batch_total = items.size();
            const char *cv = items[idx].cur_ver.empty() ? nullptr : items[idx].cur_ver.c_str();
            (void)nhub_check_app_release(&items[idx].reg_app, cv, nullptr, &payload->result);
            if (!payload->result.ok) {
              errs++;
            } else if (payload->result.update_available) {
              updates++;
            }
            payload->batch_updates = updates;
            payload->batch_errors = errs;
            if (alive && alive->load()) {
              if (!PostMessageW(hwnd, WM_APP_ROW_CHECK_DONE, 0, reinterpret_cast<LPARAM>(payload))) {
                delete payload;
              }
            } else {
              delete payload;
              return;
            }
          }
        }).detach();
        return 0;
      }
      if (id == ID_BTN_SELF_UPDATE) {
        if (g_win.install_busy) return 0;
        g_win.install_busy = true;
        g_win.busy_self_update = true;
        g_win.busy_target = "nhub";
        SetTimer(hwnd, ID_TIMER_SPINNER, 80, nullptr);
        auto &self_st = g_win.row_updates["nhub"];
        self_st.local_version = NHUB_VERSION_STR;
        self_st.phase = RowUpdatePhase::UPDATING;
        self_st.detail.clear();
        if (g_win.btn_self_update) EnableWindow(g_win.btn_self_update, FALSE);
        if (g_win.btn_self_check) EnableWindow(g_win.btn_self_check, FALSE);
        for (HWND b : g_win.btn_installs) {
          if (b) EnableWindow(b, FALSE);
        }
        const InstallBusyCopy bc = format_install_busy_copy("nhub", true);
        g_win.status_text = bc.status_banner;
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);

        auto alive = g_win.alive;
        std::thread([hwnd, alive]() {
          nhub_self_update_opts_t sopts;
          std::memset(&sopts, 0, sizeof(sopts));
          sopts.is_windows = true;
          auto *payload = new WinSelfUpdateDonePayload();
          (void)nhub_self_update(&sopts, &payload->result);
          if (alive && alive->load()) {
            if (!PostMessageW(hwnd, WM_APP_SELF_UPDATE_DONE, 0, reinterpret_cast<LPARAM>(payload))) {
              delete payload;
            }
          } else {
            delete payload;
          }
        }).detach();
        return 0;
      }
      if (id == ID_BTN_OPEN_RELEASE && nhub_valid_github_url(g_win.release.html_url.c_str())) {
#ifdef NHUB_HAS_NUI
        (void)nui::win32::open_url_safe(g_win.release.html_url.c_str());
#endif
        g_win.status_text = "Opened release page in browser.";
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_OPEN_DOWNLOAD && nhub_valid_github_url(g_win.release.download_url.c_str())) {
#ifdef NHUB_HAS_NUI
        (void)nui::win32::open_url_safe(g_win.release.download_url.c_str());
#endif
        g_win.status_text = "Opened asset download URL in browser.";
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_OPEN_CHECKSUMS && nhub_valid_github_url(g_win.release.checksums_url.c_str())) {
#ifdef NHUB_HAS_NUI
        (void)nui::win32::open_url_safe(g_win.release.checksums_url.c_str());
#endif
        g_win.status_text = "Opened SHA256SUMS URL in browser.";
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_NEXT_ASSET && cycle_next_release_asset(&g_win.release, g_win.opts.checksums_path)) {
        g_win.asset_page = find_selected_release_asset_page(g_win.release, WinState::kWinAssetPageSize);
        g_win.status_text = "Selected asset " + g_win.release.asset + " (" +
                            std::to_string(g_win.release.asset_size) + " B).";
        g_win.status_tone = release_status_tone(g_win.release.status);
        rebuild_release_buttons(hwnd);
        layout_win_controls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_ASSET_PREV || id == ID_BTN_ASSET_NEXT) {
        if (id == ID_BTN_ASSET_PREV && g_win.asset_page > 0U) {
          g_win.asset_page--;
        } else if (id == ID_BTN_ASSET_NEXT && g_win.asset_can_next) {
          g_win.asset_page++;
        }
        rebuild_release_buttons(hwnd);
        layout_win_controls(hwnd);
        const ReleaseAssetPage apg = paginate_release_assets(
            g_win.release, g_win.asset_page, WinState::kWinAssetPageSize);
        g_win.status_text = "Release assets: " + apg.info;
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id == ID_BTN_COPY_SHA256) {
        const std::string digest = primary_sha256_for_copy(g_win.release);
#ifdef NHUB_HAS_NUI
        const bool copied = !digest.empty() && nui::win32::copy_utf8_to_clipboard(hwnd, digest.c_str());
#else
        const bool copied = false;
#endif
        g_win.status_text = copied ? ("Copied SHA-256 digest: " + digest)
                                   : "Failed to copy SHA-256 digest.";
        g_win.status_tone = action_result_tone(copied);
        if (copied) {
          g_win.sha256_copied = true;
          SetTimer(hwnd, ID_TIMER_COPY_SHA256, 1500, nullptr);
          if (g_win.btn_copy_sha256) InvalidateRect(g_win.btn_copy_sha256, nullptr, FALSE);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
      }
      if (id == ID_BTN_THEME) {
        g_win.dark = !g_win.dark;
#ifdef NHUB_HAS_NUI
        g_win.theme.set_dark(g_win.dark);
#endif
        SetWindowTextW(g_win.btn_theme, g_win.dark ? L"Light" : L"Dark");
        g_win.status_text = g_win.dark ? "Switched to Dark theme." : "Switched to Light theme.";
        g_win.status_tone = "neutral";
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        return 0;
      }
      if (id >= ID_BTN_BASE && static_cast<size_t>(id - ID_BTN_BASE) < g_win.snap.apps.size()) {
        const auto &app = g_win.snap.apps[static_cast<size_t>(id - ID_BTN_BASE)];
#ifdef NHUB_HAS_NUI
        (void)nui::win32::open_url_safe(app.releases_url.c_str());
#else
        (void)app;
#endif
        g_win.status_text = "Opened " + app.id + " releases page.";
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id >= ID_BTN_LAUNCH_BASE &&
          static_cast<size_t>(id - ID_BTN_LAUNCH_BASE) < g_win.snap.apps.size()) {
        const auto &app = g_win.snap.apps[static_cast<size_t>(id - ID_BTN_LAUNCH_BASE)];
        bool ok = launch_executable_detached(app.studio_path);
        g_win.status_text = ok ? ("Launched " + app.studio_bin + ".") : ("Failed to launch " + app.studio_bin + ".");
        g_win.status_tone = action_result_tone(ok);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id >= ID_BTN_DAEMON_BASE &&
          static_cast<size_t>(id - ID_BTN_DAEMON_BASE) < g_win.snap.apps.size()) {
        const auto &app = g_win.snap.apps[static_cast<size_t>(id - ID_BTN_DAEMON_BASE)];
        bool ok = launch_executable_detached(app.daemon_path);
        g_win.status_text = ok ? ("Started " + app.daemon_bin + " (probing :" + std::to_string(app.port) + ")...")
                               : ("Failed to start " + app.daemon_bin + ".");
        g_win.status_tone = action_result_tone(ok);
        if (ok) {
          SetTimer(hwnd, ID_TIMER_QUICK_PROBE, 200, nullptr);
        }
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id >= ID_BTN_CHECK_BASE &&
          static_cast<size_t>(id - ID_BTN_CHECK_BASE) < g_win.snap.apps.size()) {
        const AppViewItem app = g_win.snap.apps[static_cast<size_t>(id - ID_BTN_CHECK_BASE)];
        auto &rst = g_win.row_updates[app.id];
        if (rst.phase == RowUpdatePhase::CHECKING || rst.phase == RowUpdatePhase::UPDATING) return 0;
        nhub_registry_app_t reg_app;
        if (!lookup_registry_app_for_install(g_win.opts.registry_path, app, &reg_app)) {
          rst.phase = RowUpdatePhase::FAILED;
          rst.detail = "Cannot resolve registry entry for " + app.id + ".";
          InvalidateRect(hwnd, nullptr, TRUE);
          return 0;
        }
        rst.local_version = app.installed_version;
        rst.phase = RowUpdatePhase::CHECKING;
        rst.detail.clear();
        SetTimer(hwnd, ID_TIMER_SPINNER, 80, nullptr);
        g_win.status_text = "Checking GitHub Releases for " + app.id + "...";
        g_win.status_tone = "neutral";
        layout_win_controls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        auto alive = g_win.alive;
        std::string cur_ver = app.installed_version;
        std::thread([hwnd, alive, reg_app, cur_ver]() {
          auto *payload = new WinRowCheckDonePayload();
          payload->is_self = false;
          const char *cv = cur_ver.empty() ? nullptr : cur_ver.c_str();
          (void)nhub_check_app_release(&reg_app, cv, nullptr, &payload->result);
          if (alive && alive->load()) {
            if (!PostMessageW(hwnd, WM_APP_ROW_CHECK_DONE, 0, reinterpret_cast<LPARAM>(payload))) {
              delete payload;
            }
          } else {
            delete payload;
          }
        }).detach();
        return 0;
      }
      if (id >= ID_BTN_INSTALL_BASE &&
          static_cast<size_t>(id - ID_BTN_INSTALL_BASE) < g_win.snap.apps.size()) {
        if (g_win.install_busy) return 0;
        const AppViewItem app = g_win.snap.apps[static_cast<size_t>(id - ID_BTN_INSTALL_BASE)];
        nhub_registry_app_t reg_app;
        if (!lookup_registry_app_for_install(g_win.opts.registry_path, app, &reg_app)) {
          g_win.status_text = "Cannot resolve registry entry for " + app.id + ".";
          g_win.status_tone = "err";
          InvalidateRect(hwnd, nullptr, TRUE);
          return 0;
        }
        g_win.install_busy = true;
        g_win.busy_self_update = false;
        g_win.busy_target = app.id;
        SetTimer(hwnd, ID_TIMER_SPINNER, 80, nullptr);
        auto &rst = g_win.row_updates[app.id];
        rst.phase = RowUpdatePhase::UPDATING;
        rst.detail.clear();
        if (g_win.btn_self_update) EnableWindow(g_win.btn_self_update, FALSE);
        for (HWND b : g_win.btn_installs) {
          if (b) EnableWindow(b, FALSE);
        }
        const InstallBusyCopy bc = format_install_busy_copy(app.id, false);
        g_win.status_text = bc.status_banner;
        g_win.status_tone = "neutral";
        InvalidateRect(hwnd, nullptr, TRUE);

        auto alive = g_win.alive;
        std::thread([hwnd, alive, reg_app, app_id = app.id]() {
          nhub_install_opts_t iopts;
          std::memset(&iopts, 0, sizeof(iopts));
          iopts.is_windows = true;
          auto *payload = new WinInstallDonePayload();
          payload->app_id = app_id;
          (void)nhub_install_app_from_release(&reg_app, &iopts, &payload->result);
          if (alive && alive->load()) {
            if (!PostMessageW(hwnd, WM_APP_INSTALL_DONE, 0, reinterpret_cast<LPARAM>(payload))) {
              delete payload;
            }
          } else {
            delete payload;
          }
        }).detach();
        return 0;
      }
      break;
    }
    case WM_APP_INSTALL_DONE: {
      std::unique_ptr<WinInstallDonePayload> payload(reinterpret_cast<WinInstallDonePayload *>(lp));
      g_win.install_busy = false;
      g_win.busy_self_update = false;
      g_win.busy_target.clear();
      if (payload) {
        const auto &r = payload->result;
        g_win.snap = load_hub_snapshot(
            g_win.opts.registry_path.c_str(), g_win.opts.bin_dir.c_str(), !g_win.opts.custom_bin_dir);
        populate_local_versions(&g_win.snap, &g_win.row_updates);
        const std::string msg = format_app_install_status(
            payload->app_id, r.ok, r.tag, r.installed_bins, r.target_bins, r.install_dir, r.error);
        auto &rst = g_win.row_updates[payload->app_id];
        rst.latest_tag = r.tag;
        rst.detail = msg;
        rst.phase = r.ok ? RowUpdatePhase::UPDATED : RowUpdatePhase::FAILED;
        g_win.status_text = msg;
        g_win.status_tone = action_result_tone(r.ok);
      }
      rebuild_release_buttons(hwnd);
      layout_win_controls(hwnd);
      InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    }
    case WM_APP_SELF_UPDATE_DONE: {
      std::unique_ptr<WinSelfUpdateDonePayload> payload(reinterpret_cast<WinSelfUpdateDonePayload *>(lp));
      g_win.install_busy = false;
      g_win.busy_self_update = false;
      g_win.busy_target.clear();
      if (payload) {
        const auto &r = payload->result;
        const std::string msg = format_self_update_status(
            r.ok, r.updated, r.update_available, r.current_version, r.latest_tag, r.install_dir, r.error);
        auto &self_st = g_win.row_updates["nhub"];
        self_st.local_version = r.current_version[0] ? r.current_version : NHUB_VERSION_STR;
        if (r.latest_tag[0]) self_st.latest_tag = r.latest_tag;
        self_st.detail = msg;
        if (!r.ok) {
          self_st.phase = RowUpdatePhase::FAILED;
        } else if (r.updated) {
          self_st.phase = RowUpdatePhase::RESTART_REQUIRED;
        } else if (r.update_available) {
          self_st.phase = RowUpdatePhase::UPDATE_AVAILABLE;
        } else {
          self_st.phase = RowUpdatePhase::UP_TO_DATE;
        }
        g_win.status_text = msg;
        g_win.status_tone = action_result_tone(r.ok);
      }
      rebuild_release_buttons(hwnd);
      layout_win_controls(hwnd);
      InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    }
    case WM_APP_ROW_CHECK_DONE: {
      std::unique_ptr<WinRowCheckDonePayload> payload(reinterpret_cast<WinRowCheckDonePayload *>(lp));
      if (payload) {
        size_t inst_bins = payload->is_self ? 2U : 0U;
        if (!payload->is_self) {
          for (const auto &a : g_win.snap.apps) {
            if (a.id == payload->result.app_id) {
              inst_bins = a.installed_bins;
              break;
            }
          }
        }
        apply_row_check_result(&g_win.row_updates, payload->result, inst_bins, payload->is_self);
        if (payload->from_check_all) {
          if (payload->is_last_in_batch) {
            g_win.check_all_busy = false;
            g_win.status_text = summarize_all_updates_toast(
                payload->batch_total, payload->batch_updates, payload->batch_errors);
            g_win.status_tone = payload->batch_errors > 0U
                                    ? "err"
                                    : (payload->batch_updates > 0U ? "warn" : "ok");
          }
        } else {
          const RowUpdateBadgeCopy rcopy = format_row_update_status(
              payload->result.app_id, payload->is_self, inst_bins, 0U,
              g_win.row_updates[payload->result.app_id]);
          g_win.status_text = std::string(payload->result.app_id) + ": " + rcopy.detail;
          g_win.status_tone = rcopy.tone;
        }
      }
      layout_win_controls(hwnd);
      InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    }
#ifdef NHUB_HAS_NUI
    case WM_CTLCOLOREDIT: {
      if (reinterpret_cast<HWND>(lp) == g_win.edt_search) {
        HDC ehdc = reinterpret_cast<HDC>(wp);
        SetTextColor(ehdc, g_win.theme.palette.text);
        SetBkColor(ehdc, g_win.theme.palette.surface);
        return reinterpret_cast<LRESULT>(g_win.theme.br_surface);
      }
      break;
    }
    case WM_LBUTTONDOWN: {
      const int mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
      const int my = static_cast<int>(static_cast<short>(HIWORD(lp)));
      {
        RECT chip_rc[3];
        compute_win_app_chip_rects(chip_rc);
        for (int ci = 0; ci < 3; ci++) {
          if (mx >= chip_rc[ci].left && mx <= chip_rc[ci].right &&
              my >= chip_rc[ci].top && my <= chip_rc[ci].bottom) {
            apply_win_app_filter(hwnd, parse_app_filter_index(ci));
            return 0;
          }
        }
      }
      if (!g_win.search_query.empty() && g_win.edt_search) {
        RECT crc;
        GetClientRect(hwnd, &crc);
        const RECT clear_rc = win_search_clear_rect(win_search_box_rect(crc.right - crc.left));
        if (mx >= clear_rc.left && mx <= clear_rc.right &&
            my >= clear_rc.top && my <= clear_rc.bottom) {
          SetWindowTextW(g_win.edt_search, L"");
          SetFocus(g_win.edt_search);
          return 0;
        }
      }
      if (g_win.release.active && !format_release_sha256_block(g_win.release).empty()) {
        RECT crc;
        GetClientRect(hwnd, &crc);
        const RECT sha_hdr = win_sha_accordion_header_rect(crc.right - crc.left);
        if (mx >= sha_hdr.left && mx <= sha_hdr.right &&
            my >= sha_hdr.top && my <= sha_hdr.bottom) {
          g_win.sha_expanded = !g_win.sha_expanded;
          layout_win_controls(hwnd);
          InvalidateRect(hwnd, nullptr, TRUE);
          return 0;
        }
      }
      break;
    }
    case WM_DRAWITEM: {
      const DRAWITEMSTRUCT *dis = reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
      if (!dis || dis->CtlType != ODT_BUTTON) break;
      if (static_cast<int>(dis->CtlID) == ID_BTN_COPY_SHA256) {
        const std::wstring wlbl = utf8_to_wide(
            format_copy_button_label("Copy SHA-256", g_win.sha256_copied));
        nui::win32::draw_copy_button(
            dis->hDC,
            dis->rcItem,
            wlbl.c_str(),
            g_win.sha256_copied,
            g_win.theme,
            (dis->itemState & ODS_DISABLED) != 0U);
        return TRUE;
      }
      if (static_cast<int>(dis->CtlID) == ID_BTN_LIVE_PROBE_SWITCH) {
        FillRect(dis->hDC, &dis->rcItem, g_win.theme.br_bg);
        nui::win32::draw_switch(
            dis->hDC, dis->rcItem, L"Live Probe (3s)", g_win.live_probe_enabled,
            g_win.theme, (dis->itemState & ODS_DISABLED) != 0U);
        return TRUE;
      }
      wchar_t wtxt[64] = {0};
      GetWindowTextW(dis->hwndItem, wtxt, static_cast<int>(sizeof(wtxt) / sizeof(wtxt[0])));
      const StudioButtonRole role = classify_win32_button_role(
          static_cast<int>(dis->CtlID),
          ID_BTN_OPEN_RELEASE,
          ID_BTN_OPEN_DOWNLOAD,
          ID_BTN_OPEN_CHECKSUMS,
          ID_BTN_NEXT_ASSET,
          ID_BTN_COPY_SHA256,
          ID_BTN_BASE,
          ID_BTN_LAUNCH_BASE,
          ID_BTN_DAEMON_BASE,
          ID_BTN_INSTALL_BASE,
          ID_BTN_CHECK_BASE,
          ID_BTN_SELF_UPDATE);
      const nui_button_variant_t variant =
          is_primary_studio_button_role(role) ? NUI_BTN_PRIMARY : NUI_BTN_SECONDARY;
      nui::win32::draw_button(dis->hDC, dis->rcItem, wtxt, variant, g_win.theme,
                              (dis->itemState & ODS_DISABLED) != 0U);
      return TRUE;
    }
#endif
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC hdc = BeginPaint(hwnd, &ps);
      paint_hub_window(hwnd, hdc);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_DESTROY:
      if (g_win.alive) g_win.alive->store(false);
      KillTimer(hwnd, ID_TIMER_REFRESH);
      KillTimer(hwnd, ID_TIMER_QUICK_PROBE);
      KillTimer(hwnd, ID_TIMER_SPINNER);
      KillTimer(hwnd, ID_TIMER_COPY_SHA256);
#ifdef NHUB_HAS_NUI
      g_win.theme.destroy();
#endif
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nShow) {
  HubCliOptions opts;
  if (__argc > 1 && __argv != nullptr) {
    if (!parse_hub_args(__argc, __argv, &opts)) {
      return 1;
    }
  } else {
    opts.registry_path = resolve_default_registry_path();
    opts.bin_dir = resolve_default_bin_dir();
  }
  if (opts.show_help) {
    print_studio_usage((__argc > 0 && __argv && __argv[0]) ? __argv[0] : "nhub-studio");
    return 0;
  }
  if (opts.show_version) {
    print_studio_version();
    return 0;
  }
  if (opts.dump_status) {
    HubSnapshot snap = load_hub_snapshot(opts.registry_path.c_str(), opts.bin_dir.c_str(), !opts.custom_bin_dir);
    ReleaseViewState rv = load_release_view(opts);
    print_hub_status_json(snap, &rv, opts.search_query);
    return 0;
  }
  g_win.opts = opts;
  g_win.search_query = opts.search_query;
  g_win.snap = load_hub_snapshot(g_win.opts.registry_path.c_str(), g_win.opts.bin_dir.c_str(), !g_win.opts.custom_bin_dir);
  populate_local_versions(&g_win.snap, &g_win.row_updates);
  g_win.release = load_release_view(g_win.opts);
  g_win.alive = std::make_shared<std::atomic<bool>>(true);
  HICON hicon_big = static_cast<HICON>(LoadImageW(
      hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
      GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
  HICON hicon_small = static_cast<HICON>(LoadImageW(
      hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
  WNDCLASSW wc = {};
  wc.lpfnWndProc = hub_wndproc;
  wc.hInstance = hInst;
  wc.lpszClassName = L"NHubStudioWindow";
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hIcon = hicon_big ? hicon_big : LoadIconW(hInst, MAKEINTRESOURCEW(1));
  RegisterClassW(&wc);

  HWND hwnd = CreateWindowW(
      L"NHubStudioWindow",
      L"nhub \x2014 N2FlowJS Hub v" NHUB_VERSION_STR,
      WS_OVERLAPPEDWINDOW,
      CW_USEDEFAULT, CW_USEDEFAULT, 1100, 1010,
      nullptr, nullptr, hInst, nullptr);
  if (!hwnd) return 1;
  if (hicon_big) {
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hicon_big));
  }
  if (hicon_small) {
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hicon_small));
  }
  ShowWindow(hwnd, nShow);
  UpdateWindow(hwnd);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (msg.message == WM_KEYDOWN) {
      const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      const bool is_f5 = (msg.wParam == VK_F5);
      if (ctrl || is_f5) {
        const unsigned int key_code =
            (msg.wParam >= '0' && msg.wParam <= 'Z') ? static_cast<unsigned int>(msg.wParam) : 0U;
        const HubShortcutAction act = resolve_hub_shortcut(ctrl, key_code, is_f5);
        if (act != HubShortcutAction::NONE) {
          const int flt = shortcut_target_filter(act);
          if (flt >= 0) {
            apply_win_app_filter(hwnd, parse_app_filter_index(flt));
          } else if (act == HubShortcutAction::RELOAD) {
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(ID_BTN_RELOAD, 0), 0);
          } else if (act == HubShortcutAction::CHECK_UPDATES) {
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(ID_BTN_CHECK_ALL, 0), 0);
          } else if (act == HubShortcutAction::TOGGLE_THEME) {
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(ID_BTN_THEME, 0), 0);
          } else if (act == HubShortcutAction::FOCUS_SEARCH && g_win.edt_search) {
            SetFocus(g_win.edt_search);
            SendMessageW(g_win.edt_search, EM_SETSEL, 0, -1);
          }
          continue;
        }
      }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return static_cast<int>(msg.wParam);
}

#else

namespace {

struct GtkHubState {
  bool dark = false;
  bool live_probe_enabled = true;
  bool sha_expanded = false;
  bool install_busy = false;
  bool check_all_busy = false;
  bool busy_self_update = false;
  int spinner_phase = 0;
  std::string busy_target;
  std::map<std::string, AppRowUpdateState> row_updates;
  std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
  AppFilterMode app_filter = AppFilterMode::ALL;
  std::string search_query;
  HubCliOptions opts;
  GtkWidget *window = nullptr;
  GtkWidget *header_dot_slot = nullptr;
  GtkWidget *breadcrumb_slot = nullptr;
  GtkWidget *check_all_btn = nullptr;
  GtkWidget *self_card_slot = nullptr;
  GtkWidget *hub_timeline_slot = nullptr;
  GtkWidget *self_update_btn = nullptr;
  GtkWidget *theme_btn = nullptr;
  GtkWidget *search_entry = nullptr;
  GtkWidget *filter_combo = nullptr;
  std::vector<GtkWidget *> filter_chips;
  GtkWidget *live_probe_switch = nullptr;
  GtkWidget *app_filter_tag_slot = nullptr;
  GtkWidget *app_match_lbl = nullptr;
  GtkWidget *apps_box = nullptr;
  GtkWidget *kpi_count = nullptr;
  GtkWidget *kpi_running = nullptr;
  GtkWidget *kpi_source = nullptr;
  GtkWidget *kpi_installed = nullptr;
  GtkWidget *install_prog_bar = nullptr;
  GtkWidget *install_prog_val = nullptr;
  GtkWidget *release_card = nullptr;
  GtkWidget *release_empty_card = nullptr;
  GtkWidget *sha_callout_slot = nullptr;
  GtkWidget *release_label = nullptr;
  GtkWidget *release_badge_slot = nullptr;
  GtkWidget *release_kv_slot = nullptr;
  GtkWidget *release_alert_slot = nullptr;
  GtkWidget *release_sha_slot = nullptr;
  GtkWidget *release_assets_slot = nullptr;
  GtkWidget *release_assets_pg_slot = nullptr;
  GtkWidget *release_next_btn = nullptr;
  GtkWidget *release_dl_btn = nullptr;
  GtkWidget *release_sums_btn = nullptr;
  GtkWidget *release_open_btn = nullptr;
  GtkWidget *status_toast_slot = nullptr;
  HubSnapshot snap;
  ReleaseViewState release;
  size_t release_asset_page = 0U;
  static constexpr size_t kGtkAssetPageSize = 4U;
  guint quick_timer_id = 0U;
};

void on_release_assets_prev(GtkButton *, gpointer data);
void on_release_assets_next(GtkButton *, gpointer data);

void clear_gtk_container(GtkWidget *box) {
  if (!box) return;
  GList *children = gtk_container_get_children(GTK_CONTAINER(box));
  for (GList *it = children; it != nullptr; it = it->next) {
    gtk_widget_destroy(GTK_WIDGET(it->data));
  }
  g_list_free(children);
}

void set_gtk_status(GtkHubState *st, const std::string &msg, const char *tone = "neutral") {
  if (!st || !st->status_toast_slot) return;
  clear_gtk_container(st->status_toast_slot);
#ifdef NHUB_HAS_NUI
  GtkWidget *toast = nui::gtk3::make_toast(msg.c_str(), nui_tone_from_name(tone));
#else
  (void)tone;
  GtkWidget *toast = gtk_label_new(msg.c_str());
  gtk_widget_set_halign(toast, GTK_ALIGN_START);
#endif
  gtk_box_pack_start(GTK_BOX(st->status_toast_slot), toast, TRUE, TRUE, 0);
  gtk_widget_show_all(st->status_toast_slot);
}

void update_gtk_header_dot(GtkHubState *st) {
  if (!st || !st->header_dot_slot) return;
  clear_gtk_container(st->header_dot_slot);
  const HubStatusDotCopy hs = summarize_hub_status_dot(
      st->live_probe_enabled, st->snap.total_running, st->snap.apps.size());
#ifdef NHUB_HAS_NUI
  GtkWidget *dot = nui::gtk3::make_status_dot(hs.label.c_str(), nui_tone_from_name(hs.tone));
#else
  GtkWidget *dot = gtk_label_new(hs.label.c_str());
#endif
  gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(st->header_dot_slot), dot, FALSE, FALSE, 0);
  gtk_widget_show_all(st->header_dot_slot);
}

void update_gtk_breadcrumbs(GtkHubState *st) {
  if (!st || !st->breadcrumb_slot) return;
  clear_gtk_container(st->breadcrumb_slot);
  const HubBreadcrumbCopy bc =
      format_hub_breadcrumbs(st->app_filter, st->search_query, &st->release);
#ifdef NHUB_HAS_NUI
  const nui::gtk3::BreadcrumbItem items[3] = {
      {bc.root_label ? bc.root_label : "", false},
      {bc.scope_label.c_str(), false},
      {bc.leaf_label.c_str(), true},
  };
  GtkWidget *w = nui::gtk3::make_breadcrumbs(items, 3U);
#else
  const std::string line = std::string(bc.root_label ? bc.root_label : "") + " / " +
                           bc.scope_label + " / " + bc.leaf_label;
  GtkWidget *w = gtk_label_new(line.c_str());
#endif
  gtk_widget_set_halign(w, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(st->breadcrumb_slot), w, FALSE, FALSE, 0);
  gtk_widget_show_all(st->breadcrumb_slot);
}

void free_g_string(gpointer data, GClosure *) {
  g_free(data);
}

void on_open_releases(GtkButton *, gpointer data) {
  const char *url = static_cast<const char *>(data);
#ifdef NHUB_HAS_NUI
  nui::gtk3::open_url_safe(url);
#else
  if (url && url[0] != '\0') {
    (void)gtk_show_uri_on_window(nullptr, url, GDK_CURRENT_TIME, nullptr);
  }
#endif
}

void on_open_release_state(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !nhub_valid_github_url(st->release.html_url.c_str())) return;
  on_open_releases(nullptr, const_cast<char *>(st->release.html_url.c_str()));
  set_gtk_status(st, "Opened release page in browser.");
}

void on_open_release_download(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !nhub_valid_github_url(st->release.download_url.c_str())) return;
  on_open_releases(nullptr, const_cast<char *>(st->release.download_url.c_str()));
  set_gtk_status(st, "Opened asset download URL in browser.");
}

void on_open_release_checksums(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !nhub_valid_github_url(st->release.checksums_url.c_str())) return;
  on_open_releases(nullptr, const_cast<char *>(st->release.checksums_url.c_str()));
  set_gtk_status(st, "Opened SHA256SUMS URL in browser.");
}

void on_sha_accordion_expanded(GObject *obj, GParamSpec *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !obj) return;
  st->sha_expanded = (gtk_expander_get_expanded(GTK_EXPANDER(obj)) != FALSE);
  const ShaAccordionCopy acc = format_sha_accordion_copy(st->sha_expanded, st->release);
  gtk_expander_set_label(GTK_EXPANDER(obj), acc.title.c_str());
}

[[maybe_unused]] void on_copy_release_sha256(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st) return;
  const std::string digest = primary_sha256_for_copy(st->release);
  if (digest.empty()) {
    set_gtk_status(st, "No SHA-256 digest available to copy.", "err");
    return;
  }
#ifndef NHUB_HAS_NUI
  GtkClipboard *clip = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
  if (!clip) {
    set_gtk_status(st, "Clipboard unavailable.", "err");
    return;
  }
  gtk_clipboard_set_text(clip, digest.c_str(), static_cast<gint>(digest.size()));
#endif
  set_gtk_status(st, "Copied SHA-256 digest: " + digest, "ok");
}

void on_launch_app(GtkButton *btn, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  const char *exe = btn ? static_cast<const char *>(g_object_get_data(G_OBJECT(btn), "studio-path")) : nullptr;
  if (!exe || exe[0] == '\0') return;
  bool ok = launch_executable_detached(exe);
  set_gtk_status(st,
                 ok ? (std::string("Launched ") + exe + ".") : (std::string("Failed to launch ") + exe + "."),
                 action_result_tone(ok));
}

void set_gtk_window_icon(GtkWidget *win) {
  if (!win) return;
  char exe_dir[1024];
  std::vector<std::string> candidates;
  if (nhub_probe_executable_dir(exe_dir, sizeof(exe_dir))) {
    candidates.push_back(std::string(exe_dir) + "/../share/icons/hicolor/256x256/apps/nhub.png");
    candidates.push_back(std::string(exe_dir) + "/../assets/nhub-256.png");
    candidates.push_back(std::string(exe_dir) + "/assets/nhub-256.png");
  }
  candidates.emplace_back("assets/nhub-256.png");
  candidates.emplace_back("/usr/local/share/icons/hicolor/256x256/apps/nhub.png");
  candidates.emplace_back("/usr/share/icons/hicolor/256x256/apps/nhub.png");
  for (const auto &path : candidates) {
    if (is_regular_file_path(path)) {
      if (gtk_window_set_icon_from_file(GTK_WINDOW(win), path.c_str(), nullptr)) {
        return;
      }
    }
  }
  gtk_window_set_icon_name(GTK_WINDOW(win), "nhub");
}

struct GtkInstallDonePayload {
  GtkHubState *st = nullptr;
  std::shared_ptr<std::atomic<bool>> alive;
  std::string app_id;
  nhub_install_result_t result;
};

struct GtkSelfUpdateDonePayload {
  GtkHubState *st = nullptr;
  std::shared_ptr<std::atomic<bool>> alive;
  nhub_self_update_result_t result;
};

struct GtkRowCheckDonePayload {
  GtkHubState *st = nullptr;
  std::shared_ptr<std::atomic<bool>> alive;
  nhub_release_check_result_t result;
  bool is_self = false;
  bool from_check_all = false;
  bool is_last_in_batch = false;
  size_t batch_total = 0U;
  size_t batch_updates = 0U;
  size_t batch_errors = 0U;
};

size_t populate_apps(GtkHubState *st);
void populate_self_card(GtkHubState *st);
void update_gtk_hub_timeline(GtkHubState *st);

gboolean on_gtk_row_check_done(gpointer data) {
  std::unique_ptr<GtkRowCheckDonePayload> payload(static_cast<GtkRowCheckDonePayload *>(data));
  if (!payload || !payload->alive || !payload->alive->load() || !payload->st) {
    return G_SOURCE_REMOVE;
  }
  GtkHubState *st = payload->st;
  size_t inst_bins = payload->is_self ? 2U : 0U;
  if (!payload->is_self) {
    for (const auto &a : st->snap.apps) {
      if (a.id == payload->result.app_id) {
        inst_bins = a.installed_bins;
        break;
      }
    }
  }
  apply_row_check_result(&st->row_updates, payload->result, inst_bins, payload->is_self);
  if (payload->is_self) {
    populate_self_card(st);
  } else {
    populate_apps(st);
  }
  if (payload->from_check_all) {
    if (payload->is_last_in_batch) {
      st->check_all_busy = false;
      if (st->check_all_btn) gtk_widget_set_sensitive(st->check_all_btn, TRUE);
      set_gtk_status(
          st,
          summarize_all_updates_toast(payload->batch_total, payload->batch_updates, payload->batch_errors),
          payload->batch_errors > 0U ? "err" : (payload->batch_updates > 0U ? "warn" : "ok"));
    }
  } else {
    const RowUpdateBadgeCopy rcopy = format_row_update_status(
        payload->result.app_id, payload->is_self, inst_bins, 0U,
        st->row_updates[payload->result.app_id]);
    set_gtk_status(st, std::string(payload->result.app_id) + ": " + rcopy.detail, rcopy.tone);
  }
  return G_SOURCE_REMOVE;
}

void on_check_self_update(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || st->install_busy) return;
  auto &self_st = st->row_updates["nhub"];
  if (self_st.phase == RowUpdatePhase::CHECKING) return;
  self_st.local_version = NHUB_VERSION_STR;
  self_st.phase = RowUpdatePhase::CHECKING;
  self_st.detail.clear();
  populate_self_card(st);
  set_gtk_status(st, "Checking N2FlowJS/nhub for updates...", "neutral");

  auto alive = st->alive;
  std::thread([st, alive]() {
    nhub_registry_app_t self_app;
    nhub_self_app_entry(&self_app);
    auto *payload = new GtkRowCheckDonePayload();
    payload->st = st;
    payload->alive = alive;
    payload->is_self = true;
    (void)nhub_check_app_release(&self_app, NHUB_VERSION_STR, nullptr, &payload->result);
    if (alive && alive->load()) {
      g_idle_add(on_gtk_row_check_done, payload);
    } else {
      delete payload;
    }
  }).detach();
}

void on_check_app_update(GtkButton *btn, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !btn) return;
  const char *app_id_c = static_cast<const char *>(g_object_get_data(G_OBJECT(btn), "app-id"));
  if (!app_id_c || app_id_c[0] == '\0') return;
  const AppViewItem *found = nullptr;
  for (const auto &a : st->snap.apps) {
    if (a.id == app_id_c) {
      found = &a;
      break;
    }
  }
  if (!found) return;
  auto &rst = st->row_updates[found->id];
  if (rst.phase == RowUpdatePhase::CHECKING || rst.phase == RowUpdatePhase::UPDATING) return;
  nhub_registry_app_t reg_app;
  if (!lookup_registry_app_for_install(st->opts.registry_path, *found, &reg_app)) {
    rst.phase = RowUpdatePhase::FAILED;
    rst.detail = "Cannot resolve registry entry for " + found->id + ".";
    populate_apps(st);
    return;
  }
  rst.local_version = found->installed_version;
  rst.phase = RowUpdatePhase::CHECKING;
  rst.detail.clear();
  populate_apps(st);
  set_gtk_status(st, "Checking GitHub Releases for " + found->id + "...", "neutral");

  auto alive = st->alive;
  std::string cur_ver = found->installed_version;
  std::thread([st, alive, reg_app, cur_ver]() {
    auto *payload = new GtkRowCheckDonePayload();
    payload->st = st;
    payload->alive = alive;
    payload->is_self = false;
    const char *cv = cur_ver.empty() ? nullptr : cur_ver.c_str();
    (void)nhub_check_app_release(&reg_app, cv, nullptr, &payload->result);
    if (alive && alive->load()) {
      g_idle_add(on_gtk_row_check_done, payload);
    } else {
      delete payload;
    }
  }).detach();
}

void on_check_all_updates(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || st->check_all_busy) return;
  st->check_all_busy = true;
  if (st->check_all_btn) gtk_widget_set_sensitive(st->check_all_btn, FALSE);

  struct CheckItem {
    nhub_registry_app_t reg_app;
    std::string cur_ver;
    bool is_self = false;
  };
  std::vector<CheckItem> items;
  {
    auto &self_st = st->row_updates["nhub"];
    self_st.local_version = NHUB_VERSION_STR;
    if (self_st.phase != RowUpdatePhase::UPDATING) {
      self_st.phase = RowUpdatePhase::CHECKING;
      self_st.detail.clear();
    }
    CheckItem ci;
    nhub_self_app_entry(&ci.reg_app);
    ci.cur_ver = NHUB_VERSION_STR;
    ci.is_self = true;
    items.push_back(ci);
  }
  for (const auto &app : st->snap.apps) {
    auto &rst = st->row_updates[app.id];
    rst.local_version = app.installed_version;
    if (rst.phase != RowUpdatePhase::UPDATING) {
      rst.phase = RowUpdatePhase::CHECKING;
      rst.detail.clear();
    }
    CheckItem ci;
    if (lookup_registry_app_for_install(st->opts.registry_path, app, &ci.reg_app)) {
      ci.cur_ver = app.installed_version;
      ci.is_self = false;
      items.push_back(ci);
    }
  }
  populate_self_card(st);
  populate_apps(st);
  set_gtk_status(st, "Checking GitHub Releases for nhub and all apps...", "neutral");

  auto alive = st->alive;
  std::thread([st, alive, items]() {
    size_t updates = 0U;
    size_t errs = 0U;
    for (size_t idx = 0U; idx < items.size(); ++idx) {
      auto *payload = new GtkRowCheckDonePayload();
      payload->st = st;
      payload->alive = alive;
      payload->is_self = items[idx].is_self;
      payload->from_check_all = true;
      payload->is_last_in_batch = (idx + 1U == items.size());
      payload->batch_total = items.size();
      const char *cv = items[idx].cur_ver.empty() ? nullptr : items[idx].cur_ver.c_str();
      (void)nhub_check_app_release(&items[idx].reg_app, cv, nullptr, &payload->result);
      if (!payload->result.ok) {
        errs++;
      } else if (payload->result.update_available) {
        updates++;
      }
      payload->batch_updates = updates;
      payload->batch_errors = errs;
      if (alive && alive->load()) {
        g_idle_add(on_gtk_row_check_done, payload);
      } else {
        delete payload;
        return;
      }
    }
  }).detach();
}

gboolean on_gtk_self_update_done(gpointer data) {
  std::unique_ptr<GtkSelfUpdateDonePayload> payload(static_cast<GtkSelfUpdateDonePayload *>(data));
  if (!payload || !payload->alive || !payload->alive->load() || !payload->st) {
    return G_SOURCE_REMOVE;
  }
  GtkHubState *st = payload->st;
  st->install_busy = false;
  st->busy_self_update = false;
  st->busy_target.clear();
  const auto &r = payload->result;
  const std::string msg = format_self_update_status(
      r.ok, r.updated, r.update_available, r.current_version, r.latest_tag, r.install_dir, r.error);
  auto &self_st = st->row_updates["nhub"];
  self_st.local_version = r.current_version[0] ? r.current_version : NHUB_VERSION_STR;
  if (r.latest_tag[0]) self_st.latest_tag = r.latest_tag;
  self_st.detail = msg;
  if (!r.ok) {
    self_st.phase = RowUpdatePhase::FAILED;
  } else if (r.updated) {
    self_st.phase = RowUpdatePhase::RESTART_REQUIRED;
  } else if (r.update_available) {
    self_st.phase = RowUpdatePhase::UPDATE_AVAILABLE;
  } else {
    self_st.phase = RowUpdatePhase::UP_TO_DATE;
  }
  populate_self_card(st);
  populate_apps(st);
  set_gtk_status(st, msg, action_result_tone(r.ok));
  return G_SOURCE_REMOVE;
}

void on_self_update_hub(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || st->install_busy) return;
  st->install_busy = true;
  st->busy_self_update = true;
  st->busy_target = "nhub";
  auto &self_st = st->row_updates["nhub"];
  self_st.local_version = NHUB_VERSION_STR;
  self_st.phase = RowUpdatePhase::UPDATING;
  self_st.detail.clear();
  const InstallBusyCopy bc = format_install_busy_copy("nhub", true);
  set_gtk_status(st, bc.status_banner, "neutral");
  populate_self_card(st);
  populate_apps(st);

  auto alive = st->alive;
  std::thread([st, alive]() {
    nhub_self_update_opts_t sopts;
    std::memset(&sopts, 0, sizeof(sopts));
    sopts.is_windows = false;
    auto *payload = new GtkSelfUpdateDonePayload();
    payload->st = st;
    payload->alive = alive;
    (void)nhub_self_update(&sopts, &payload->result);
    if (alive && alive->load()) {
      g_idle_add(on_gtk_self_update_done, payload);
    } else {
      delete payload;
    }
  }).detach();
}

gboolean on_gtk_install_done(gpointer data) {
  std::unique_ptr<GtkInstallDonePayload> payload(static_cast<GtkInstallDonePayload *>(data));
  if (!payload || !payload->alive || !payload->alive->load() || !payload->st) {
    return G_SOURCE_REMOVE;
  }
  GtkHubState *st = payload->st;
  st->install_busy = false;
  st->busy_self_update = false;
  st->busy_target.clear();
  st->snap = load_hub_snapshot(
      st->opts.registry_path.c_str(), st->opts.bin_dir.c_str(), !st->opts.custom_bin_dir);
  populate_local_versions(&st->snap, &st->row_updates);
  const auto &r = payload->result;
  const std::string msg = format_app_install_status(
      payload->app_id, r.ok, r.tag, r.installed_bins, r.target_bins, r.install_dir, r.error);
  auto &rst = st->row_updates[payload->app_id];
  rst.latest_tag = r.tag;
  rst.detail = msg;
  rst.phase = r.ok ? RowUpdatePhase::UPDATED : RowUpdatePhase::FAILED;
  populate_self_card(st);
  populate_apps(st);
  set_gtk_status(st, msg, action_result_tone(r.ok));
  return G_SOURCE_REMOVE;
}

void on_install_app(GtkButton *btn, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !btn || st->install_busy) return;
  const char *app_id_c = static_cast<const char *>(g_object_get_data(G_OBJECT(btn), "app-id"));
  if (!app_id_c || app_id_c[0] == '\0') return;

  const AppViewItem *found = nullptr;
  for (const auto &a : st->snap.apps) {
    if (a.id == app_id_c) {
      found = &a;
      break;
    }
  }
  if (!found) return;

  nhub_registry_app_t reg_app;
  if (!lookup_registry_app_for_install(st->opts.registry_path, *found, &reg_app)) {
    set_gtk_status(st, "Cannot resolve registry entry for " + found->id + ".", "err");
    return;
  }

  st->install_busy = true;
  st->busy_self_update = false;
  st->busy_target = found->id;
  auto &rst = st->row_updates[found->id];
  rst.phase = RowUpdatePhase::UPDATING;
  rst.detail.clear();
  const InstallBusyCopy bc = format_install_busy_copy(found->id, false);
  set_gtk_status(st, bc.status_banner, "neutral");
  populate_self_card(st);
  populate_apps(st);

  auto alive = st->alive;
  std::string app_id = found->id;
  std::thread([st, alive, reg_app, app_id]() {
    nhub_install_opts_t iopts;
    std::memset(&iopts, 0, sizeof(iopts));
    iopts.is_windows = false;
    auto *payload = new GtkInstallDonePayload();
    payload->st = st;
    payload->alive = alive;
    payload->app_id = app_id;
    (void)nhub_install_app_from_release(&reg_app, &iopts, &payload->result);
    if (alive && alive->load()) {
      g_idle_add(on_gtk_install_done, payload);
    } else {
      delete payload;
    }
  }).detach();
}

gboolean on_quick_probe_timer(gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (st) {
    st->quick_timer_id = 0U;
    if (refresh_hub_ports(&st->snap)) {
      populate_apps(st);
    }
  }
  return G_SOURCE_REMOVE;
}

void on_start_daemon(GtkButton *btn, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  const char *exe = btn ? static_cast<const char *>(g_object_get_data(G_OBJECT(btn), "daemon-path")) : nullptr;
  const char *bname = btn ? static_cast<const char *>(g_object_get_data(G_OBJECT(btn), "daemon-bin")) : nullptr;
  if (!exe || exe[0] == '\0') return;
  const std::string label = (bname && bname[0] != '\0') ? bname : exe;
  bool ok = launch_executable_detached(exe);
  set_gtk_status(st,
                 ok ? ("Started " + label + " (probing port)...") : ("Failed to start " + label + "."),
                 action_result_tone(ok));
  if (ok && st) {
    if (st->quick_timer_id != 0U) {
      g_source_remove(st->quick_timer_id);
      st->quick_timer_id = 0U;
    }
    st->quick_timer_id = g_timeout_add(200, on_quick_probe_timer, st);
  }
}

void on_toggle_theme(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  st->dark = !st->dark;
#ifdef NHUB_HAS_NUI
  nui::gtk3::set_dark_mode(st->window, st->dark);
#endif
  gtk_button_set_label(GTK_BUTTON(st->theme_btn), st->dark ? "Light" : "Dark");
  set_gtk_status(st, st->dark ? "Switched to Dark theme." : "Switched to Light theme.");
}

void on_reload_registry(GtkButton *, gpointer data);

void sync_gtk_app_filter_chips(GtkHubState *st, size_t visible) {
  if (!st) return;
  const AppFilterCounts counts = compute_app_filter_counts(st->snap, st->search_query);
  const size_t cnts[3] = {counts.all, counts.installed, counts.running};
  const size_t active_ci = static_cast<size_t>(app_filter_index(st->app_filter));
  for (size_t i = 0U; i < st->filter_chips.size() && i < 3U; i++) {
    if (!st->filter_chips[i]) continue;
    std::string txt = app_filter_chip_label(static_cast<int>(i));
    txt += "  (" + std::to_string(cnts[i]) + ")";
    gtk_button_set_label(GTK_BUTTON(st->filter_chips[i]), txt.c_str());
  }
#ifdef NHUB_HAS_NUI
  if (!st->filter_chips.empty()) {
    nui::gtk3::set_segmented_active(st->filter_chips.data(), st->filter_chips.size(), static_cast<int>(active_ci));
  }
#else
  for (size_t i = 0U; i < st->filter_chips.size(); i++) {
    if (!st->filter_chips[i]) continue;
    gtk_widget_set_sensitive(st->filter_chips[i], i != active_ci ? TRUE : FALSE);
  }
#endif
  if (st->app_match_lbl) {
    std::string mlbl = std::to_string(visible) + " / " + std::to_string(st->snap.apps.size()) + " apps";
    gtk_label_set_text(GTK_LABEL(st->app_match_lbl), mlbl.c_str());
  }
  if (st->app_filter_tag_slot) {
    clear_gtk_container(st->app_filter_tag_slot);
    const AppFilterTagCopy ftag =
        format_app_filter_tag(st->app_filter, visible, st->snap.apps.size());
#ifdef NHUB_HAS_NUI
    GtkWidget *tw = nui::gtk3::make_tag(ftag.label.c_str(), nui_tone_from_name(ftag.tone), false, nullptr);
#else
    GtkWidget *tw = gtk_label_new(ftag.label.c_str());
#endif
    gtk_widget_set_valign(tw, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(st->app_filter_tag_slot), tw, FALSE, FALSE, 0);
    gtk_widget_show_all(st->app_filter_tag_slot);
  }
}

void on_filter_changed(GtkComboBox *combo, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !combo) return;
  st->app_filter = parse_app_filter_index(gtk_combo_box_get_active(combo));
  const size_t visible = populate_apps(st);
  set_gtk_status(
      st,
      format_app_search_status(visible, st->snap.apps.size(), st->app_filter, st->search_query),
      (visible == 0U && !st->snap.apps.empty()) ? "warn" : "neutral");
}

void on_gtk_filter_chip_clicked(GtkWidget *btn, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !btn) return;
  int picked = -1;
  for (size_t i = 0U; i < st->filter_chips.size(); i++) {
    if (st->filter_chips[i] == btn) {
      picked = static_cast<int>(i);
      break;
    }
  }
  if (picked < 0) return;
  if (st->filter_combo && gtk_combo_box_get_active(GTK_COMBO_BOX(st->filter_combo)) != picked) {
    gtk_combo_box_set_active(GTK_COMBO_BOX(st->filter_combo), picked);
    return;
  }
  st->app_filter = parse_app_filter_index(picked);
  const size_t visible = populate_apps(st);
  set_gtk_status(
      st,
      format_app_search_status(visible, st->snap.apps.size(), st->app_filter, st->search_query),
      (visible == 0U && !st->snap.apps.empty()) ? "warn" : "neutral");
}

void on_search_changed(GtkEditable *editable, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !editable) return;
  const char *txt = gtk_entry_get_text(GTK_ENTRY(editable));
  st->search_query = txt ? txt : "";
  const size_t visible = populate_apps(st);
  set_gtk_status(
      st,
      format_app_search_status(visible, st->snap.apps.size(), st->app_filter, st->search_query),
      (visible == 0U && !st->snap.apps.empty()) ? "warn" : "neutral");
}

[[maybe_unused]] void on_show_all_apps(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st) return;
  st->app_filter = AppFilterMode::ALL;
  st->search_query.clear();
  if (st->search_entry) {
    gtk_entry_set_text(GTK_ENTRY(st->search_entry), "");
  }
  if (st->filter_combo) {
    gtk_combo_box_set_active(GTK_COMBO_BOX(st->filter_combo), 0);
  } else {
    populate_apps(st);
  }
}

void populate_self_card(GtkHubState *st) {
  if (!st || !st->self_card_slot) return;
  clear_gtk_container(st->self_card_slot);
  st->self_update_btn = nullptr;

  AppRowUpdateState self_st;
  auto sit = st->row_updates.find("nhub");
  if (sit != st->row_updates.end()) {
    self_st = sit->second;
  } else {
    self_st.local_version = NHUB_VERSION_STR;
  }
  const RowUpdateBadgeCopy scopy = format_row_update_status("nhub", true, 2U, 2U, self_st);
  std::string heading = "nhub — N2FlowJS Hub (This App)  v" NHUB_VERSION_STR;
#ifdef NHUB_HAS_NUI
  GtkWidget *card = nui::gtk3::make_card(heading.c_str());
#else
  GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *h = gtk_label_new(heading.c_str());
  gtk_widget_set_halign(h, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(card), h, FALSE, FALSE, 0);
#endif
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
  const HubAppAvatarCopy sav = format_hub_app_avatar("nhub", scopy.tone);
#ifdef NHUB_HAS_NUI
  GtkWidget *self_av = nui::gtk3::make_avatar(sav.label.c_str(), nui_tone_from_name(sav.tone), 36);
  gtk_widget_set_valign(self_av, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(row), self_av, FALSE, FALSE, 0);
  GtkWidget *summary = nui::gtk3::make_list_item(
      "nhub  (N2FlowJS/nhub)",
      scopy.detail.c_str(),
      scopy.badge.c_str(),
      nui_tone_from_name(scopy.tone),
      self_st.phase == RowUpdatePhase::UPDATE_AVAILABLE ||
          self_st.phase == RowUpdatePhase::RESTART_REQUIRED);
  gtk_box_pack_start(GTK_BOX(row), summary, TRUE, TRUE, 0);
  GtkWidget *rbtn = nui::gtk3::make_button("Releases", NUI_BTN_SECONDARY);
  st->self_update_btn = nui::gtk3::make_button("Update", NUI_BTN_PRIMARY);
  GtkWidget *cbtn = nui::gtk3::make_button("Check", NUI_BTN_SECONDARY);
#else
  GtkWidget *desc = gtk_label_new(scopy.detail.c_str());
  gtk_widget_set_halign(desc, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(row), desc, TRUE, TRUE, 0);
  GtkWidget *rbtn = gtk_button_new_with_label("Releases");
  st->self_update_btn = gtk_button_new_with_label("Update");
  GtkWidget *cbtn = gtk_button_new_with_label("Check");
#endif
  g_signal_connect_data(rbtn, "clicked", G_CALLBACK(on_open_releases),
                        g_strdup("https://github.com/N2FlowJS/nhub/releases"), free_g_string,
                        static_cast<GConnectFlags>(0));
  gtk_widget_set_sensitive(st->self_update_btn, st->install_busy ? FALSE : TRUE);
  g_signal_connect(st->self_update_btn, "clicked", G_CALLBACK(on_self_update_hub), st);
  gtk_widget_set_sensitive(
      cbtn, (self_st.phase == RowUpdatePhase::CHECKING || st->install_busy) ? FALSE : TRUE);
  g_signal_connect(cbtn, "clicked", G_CALLBACK(on_check_self_update), st);
  gtk_box_pack_end(GTK_BOX(row), rbtn, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(row), st->self_update_btn, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(row), cbtn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(card), row, FALSE, FALSE, 0);
  const SelfUpdateStepperState stp = format_self_update_stepper(
      self_st.phase, st->install_busy, st->busy_self_update);
  if (stp.visible) {
#ifdef NHUB_HAS_NUI
    nui::gtk3::StepperItem sitems[3] = {
        {stp.labels[0], static_cast<nui::gtk3::StepState>(stp.states[0])},
        {stp.labels[1], static_cast<nui::gtk3::StepState>(stp.states[1])},
        {stp.labels[2], static_cast<nui::gtk3::StepState>(stp.states[2])}};
    gtk_box_pack_start(GTK_BOX(card), nui::gtk3::make_stepper(sitems, 3U), FALSE, FALSE, 0);
#else
    std::string ftxt;
    for (int k = 0; k < 3; ++k) {
      if (k > 0) ftxt += "  >  ";
      ftxt += std::to_string(k + 1) + ". " + stp.labels[k];
      if (stp.states[k] == 2) ftxt += " [ok]";
      else if (stp.states[k] == 1) ftxt += " [...]";
    }
    GtkWidget *slbl = gtk_label_new(ftxt.c_str());
    gtk_widget_set_halign(slbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(card), slbl, FALSE, FALSE, 0);
#endif
  }
  const HubSpinnerCopy self_sp = format_row_spinner_copy(
      self_st.phase, st->install_busy, st->busy_self_update, "nhub");
  if (self_sp.active) {
#ifdef NHUB_HAS_NUI
    gtk_box_pack_start(
        GTK_BOX(card),
        nui::gtk3::make_spinner(self_sp.label.c_str(), self_sp.size_px, true),
        FALSE, FALSE, 0);
#else
    GtkWidget *sbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *spw = gtk_spinner_new();
    gtk_spinner_start(GTK_SPINNER(spw));
    gtk_box_pack_start(GTK_BOX(sbox), spw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sbox), gtk_label_new(self_sp.label.c_str()), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), sbox, FALSE, FALSE, 0);
#endif
  }
  gtk_box_pack_start(GTK_BOX(st->self_card_slot), card, TRUE, TRUE, 0);
  gtk_widget_show_all(st->self_card_slot);
  update_gtk_hub_timeline(st);
}

void update_gtk_hub_timeline(GtkHubState *st) {
  if (!st || !st->hub_timeline_slot) return;
  clear_gtk_container(st->hub_timeline_slot);
  const std::vector<HubTimelineEntry> tl = build_hub_timeline(
      st->snap.apps.size(),
      st->snap.total_running,
      st->release.status == "verified",
      st->install_busy && st->busy_self_update);
#ifdef NHUB_HAS_NUI
  std::vector<nui::gtk3::TimelineItem> items;
  items.reserve(tl.size());
  for (const auto &e : tl) {
    nui::gtk3::TimelineItem it;
    it.title = e.title.c_str();
    it.meta = e.meta.c_str();
    it.desc = e.desc.c_str();
    it.tone = nui_tone_from_name(e.tone);
    items.push_back(it);
  }
  GtkWidget *tw = nui::gtk3::make_timeline(items.data(), items.size());
  gtk_box_pack_start(GTK_BOX(st->hub_timeline_slot), tw, TRUE, TRUE, 0);
#else
  std::string line;
  for (size_t i = 0U; i < tl.size(); ++i) {
    if (i > 0U) line += "  |  ";
    line += tl[i].title + ": " + tl[i].meta;
  }
  GtkWidget *lbl = gtk_label_new(line.c_str());
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
  gtk_box_pack_start(GTK_BOX(st->hub_timeline_slot), lbl, TRUE, TRUE, 0);
#endif
  gtk_widget_show_all(st->hub_timeline_slot);
}

void update_gtk_sha_callout(GtkHubState *st) {
  if (!st || !st->sha_callout_slot) return;
  clear_gtk_container(st->sha_callout_slot);
  const HubCalloutCopy co = format_sha_policy_callout(
      st->release.status == "verified",
      st->release.status == "mismatch");
#ifdef NHUB_HAS_NUI
  GtkWidget *cw = nui::gtk3::make_callout(
      co.title.c_str(),
      co.body.c_str(),
      nui_tone_from_name(co.tone));
  gtk_box_pack_start(GTK_BOX(st->sha_callout_slot), cw, TRUE, TRUE, 0);
#else
  std::string line = co.title + ": " + co.body;
  GtkWidget *lbl = gtk_label_new(line.c_str());
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
  gtk_box_pack_start(GTK_BOX(st->sha_callout_slot), lbl, TRUE, TRUE, 0);
#endif
  gtk_widget_show_all(st->sha_callout_slot);
}

size_t populate_apps(GtkHubState *st) {
  GList *children = gtk_container_get_children(GTK_CONTAINER(st->apps_box));
  for (GList *it = children; it != nullptr; it = it->next) {
    gtk_widget_destroy(GTK_WIDGET(it->data));
  }
  g_list_free(children);

  std::string count_str = std::to_string(st->snap.apps.size());
  std::string running_str =
      std::to_string(st->snap.total_running) + " / " + std::to_string(st->snap.apps.size());
  std::string installed_str =
      std::to_string(st->snap.total_installed) + " / " + std::to_string(st->snap.total_bins);
  gtk_label_set_text(GTK_LABEL(st->kpi_count), count_str.c_str());
  if (st->kpi_running) gtk_label_set_text(GTK_LABEL(st->kpi_running), running_str.c_str());
  gtk_label_set_text(GTK_LABEL(st->kpi_source), st->snap.source.c_str());
  gtk_label_set_text(GTK_LABEL(st->kpi_installed), installed_str.c_str());
#ifdef NHUB_HAS_NUI
  if (st->install_prog_bar || st->install_prog_val) {
    nui::gtk3::set_progress_bar(
        st->install_prog_bar,
        st->install_prog_val,
        compute_install_percent(st->snap.total_installed, st->snap.total_bins));
  }
#endif
  update_gtk_breadcrumbs(st);

  if (st->snap.apps.empty()) {
    const EmptyStateCopy ac = apps_empty_state_copy();
#ifdef NHUB_HAS_NUI
    GtkWidget *reload_empty_btn = nui::gtk3::make_button("Reload Registry", NUI_BTN_SECONDARY);
    g_signal_connect(reload_empty_btn, "clicked", G_CALLBACK(on_reload_registry), st);
    GtkWidget *empty_box = nui::gtk3::make_empty_state(ac.title, ac.description, reload_empty_btn);
#else
    GtkWidget *empty_box = gtk_label_new(ac.title);
#endif
    gtk_box_pack_start(GTK_BOX(st->apps_box), empty_box, TRUE, TRUE, 0);
  }

  size_t visible_apps = 0U;
  for (const auto &app : st->snap.apps) {
    if (!app_matches_query(app.installed_bins, app.port_open, st->app_filter,
                           app.id, app.repo, app.description, app.port, st->search_query)) {
      continue;
    }
    visible_apps++;
    std::string heading = app.id + "  (" + app.repo + ")  :" + std::to_string(app.port);
#ifdef NHUB_HAS_NUI
    GtkWidget *card = nui::gtk3::make_card(heading.c_str());
#else
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *h = gtk_label_new(heading.c_str());
    gtk_widget_set_halign(h, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(card), h, FALSE, FALSE, 0);
#endif
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    std::string detail = format_app_detail(app);
    const AppListItemCopy item = format_app_list_item(
        app.id, app.repo, app.port, app.port_open, app.installed_bins, app.target_bins, detail);
#ifdef NHUB_HAS_NUI
    GtkWidget *summary = nui::gtk3::make_list_item(
        item.title.c_str(),
        item.subtitle.c_str(),
        item.badge.c_str(),
        nui_tone_from_name(item.tone),
        item.selected);
    gtk_widget_set_tooltip_text(summary, detail.c_str());
    gtk_box_pack_start(GTK_BOX(row), summary, TRUE, TRUE, 0);
    GtkWidget *btn = nui::gtk3::make_button("Releases", NUI_BTN_PRIMARY);
#else
    GtkWidget *desc = gtk_label_new(item.subtitle.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(desc), TRUE);
    gtk_widget_set_halign(desc, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(desc, detail.c_str());
    gtk_box_pack_start(GTK_BOX(row), desc, TRUE, TRUE, 0);
    GtkWidget *btn = gtk_button_new_with_label("Releases");
#endif
    g_signal_connect_data(btn, "clicked", G_CALLBACK(on_open_releases),
                          g_strdup(app.releases_url.c_str()), free_g_string,
                          static_cast<GConnectFlags>(0));
    gtk_box_pack_end(GTK_BOX(row), btn, FALSE, FALSE, 0);

    const char *inst_lbl = app_install_button_label(app.installed_bins, app.target_bins);
#ifdef NHUB_HAS_NUI
    GtkWidget *ibtn = nui::gtk3::make_button(inst_lbl, NUI_BTN_PRIMARY);
#else
    GtkWidget *ibtn = gtk_button_new_with_label(inst_lbl);
#endif
    g_object_set_data_full(G_OBJECT(ibtn), "app-id", g_strdup(app.id.c_str()), g_free);
    gtk_widget_set_sensitive(ibtn, st->install_busy ? FALSE : TRUE);
    g_signal_connect(ibtn, "clicked", G_CALLBACK(on_install_app), st);
    gtk_box_pack_end(GTK_BOX(row), ibtn, FALSE, FALSE, 0);

    AppRowUpdateState rst;
    auto rit = st->row_updates.find(app.id);
    if (rit != st->row_updates.end()) {
      rst = rit->second;
    } else {
      rst.local_version = app.installed_version;
    }
#ifdef NHUB_HAS_NUI
    GtkWidget *cbtn = nui::gtk3::make_button("Check", NUI_BTN_SECONDARY);
#else
    GtkWidget *cbtn = gtk_button_new_with_label("Check");
#endif
    g_object_set_data_full(G_OBJECT(cbtn), "app-id", g_strdup(app.id.c_str()), g_free);
    gtk_widget_set_sensitive(
        cbtn, (rst.phase == RowUpdatePhase::CHECKING || rst.phase == RowUpdatePhase::UPDATING) ? FALSE : TRUE);
    g_signal_connect(cbtn, "clicked", G_CALLBACK(on_check_app_update), st);
    gtk_box_pack_end(GTK_BOX(row), cbtn, FALSE, FALSE, 0);

    if (!app.studio_path.empty()) {
#ifdef NHUB_HAS_NUI
      GtkWidget *lbtn = nui::gtk3::make_button("Launch", NUI_BTN_PRIMARY);
#else
      GtkWidget *lbtn = gtk_button_new_with_label("Launch");
#endif
      g_object_set_data_full(G_OBJECT(lbtn), "studio-path", g_strdup(app.studio_path.c_str()), g_free);
      g_signal_connect(lbtn, "clicked", G_CALLBACK(on_launch_app), st);
      gtk_box_pack_end(GTK_BOX(row), lbtn, FALSE, FALSE, 0);
    }

    if (!app.daemon_path.empty() && !app.port_open) {
#ifdef NHUB_HAS_NUI
      GtkWidget *dbtn = nui::gtk3::make_button("Start", NUI_BTN_PRIMARY);
#else
      GtkWidget *dbtn = gtk_button_new_with_label("Start");
#endif
      g_object_set_data_full(G_OBJECT(dbtn), "daemon-path", g_strdup(app.daemon_path.c_str()), g_free);
      g_object_set_data_full(G_OBJECT(dbtn), "daemon-bin", g_strdup(app.daemon_bin.c_str()), g_free);
      g_signal_connect(dbtn, "clicked", G_CALLBACK(on_start_daemon), st);
      gtk_box_pack_end(GTK_BOX(row), dbtn, FALSE, FALSE, 0);
    }

    gtk_box_pack_start(GTK_BOX(card), row, FALSE, FALSE, 0);
    /* Per-row independent update status line */
    const RowUpdateBadgeCopy rcopy = format_row_update_status(
        app.id, false, app.installed_bins, app.target_bins, rst);
    GtkWidget *upd_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const HubSpinnerCopy row_sp = format_row_spinner_copy(
        rst.phase, st->install_busy,
        !st->busy_self_update && st->busy_target == app.id, app.id.c_str());
#ifdef NHUB_HAS_NUI
    gtk_box_pack_start(
        GTK_BOX(upd_row),
        nui::gtk3::make_badge_tone(rcopy.badge.c_str(), nui_tone_from_name(rcopy.tone)),
        FALSE, FALSE, 0);
    if (row_sp.active) {
      gtk_box_pack_start(
          GTK_BOX(upd_row),
          nui::gtk3::make_spinner(row_sp.label.c_str(), row_sp.size_px, true),
          TRUE, TRUE, 0);
    } else {
      GtkWidget *udesc = gtk_label_new(rcopy.detail.c_str());
      gtk_widget_set_halign(udesc, GTK_ALIGN_START);
      gtk_label_set_line_wrap(GTK_LABEL(udesc), TRUE);
      gtk_style_context_add_class(gtk_widget_get_style_context(udesc), "nui-muted");
      gtk_box_pack_start(GTK_BOX(upd_row), udesc, TRUE, TRUE, 0);
    }
#else
    std::string uplain = "[" + rcopy.badge + "] " + rcopy.detail;
    GtkWidget *udesc = gtk_label_new(uplain.c_str());
    gtk_widget_set_halign(udesc, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(upd_row), udesc, TRUE, TRUE, 0);
#endif
    gtk_box_pack_start(GTK_BOX(card), upd_row, FALSE, FALSE, 0);
#ifdef NHUB_HAS_NUI
    if (is_app_install_busy(st->install_busy, st->busy_self_update, st->busy_target, app.id)) {
      gtk_box_pack_start(GTK_BOX(card), nui::gtk3::make_skeleton_line(14, -1), FALSE, FALSE, 0);
    } else {
      std::string app_prog_lbl = "Installed (" + std::to_string(app.installed_bins) + "/" +
                                 std::to_string(app.target_bins) + ")";
      gtk_box_pack_start(
          GTK_BOX(card),
          nui::gtk3::make_progress_bar(
              app_prog_lbl.c_str(),
              compute_install_percent(app.installed_bins, app.target_bins)),
          FALSE, FALSE, 0);
    }
#endif
    gtk_box_pack_start(GTK_BOX(st->apps_box), card, FALSE, FALSE, 0);
  }
  if (!st->snap.apps.empty() && visible_apps == 0U) {
    const EmptyStateCopy fc = filtered_apps_empty_state_copy(st->app_filter, st->search_query);
#ifdef NHUB_HAS_NUI
    GtkWidget *show_all_btn = nui::gtk3::make_button("Show All Apps", NUI_BTN_SECONDARY);
    g_signal_connect(show_all_btn, "clicked", G_CALLBACK(on_show_all_apps), st);
    GtkWidget *empty_box = nui::gtk3::make_empty_state(fc.title, fc.description, show_all_btn);
#else
    GtkWidget *empty_box = gtk_label_new(fc.title);
#endif
    gtk_box_pack_start(GTK_BOX(st->apps_box), empty_box, TRUE, TRUE, 0);
  }
  sync_gtk_app_filter_chips(st, visible_apps);
  update_gtk_header_dot(st);
  gtk_widget_show_all(st->apps_box);
  return visible_apps;
}

void update_gtk_release_card(GtkHubState *st) {
  if (!st) return;
  update_gtk_breadcrumbs(st);
  if (st->release_badge_slot) {
    clear_gtk_container(st->release_badge_slot);
    if (st->release.active) {
      const char *blbl = release_status_badge_label(st->release.status);
      const char *btone = release_status_tone(st->release.status);
#ifdef NHUB_HAS_NUI
      GtkWidget *badge = (std::strcmp(btone, "neutral") == 0)
                             ? nui::gtk3::make_neutral_badge(blbl)
                             : nui::gtk3::make_badge_tone(blbl, nui_tone_from_name(btone));
#else
      (void)btone;
      GtkWidget *badge = gtk_label_new(blbl);
#endif
      gtk_box_pack_start(GTK_BOX(st->release_badge_slot), badge, FALSE, FALSE, 0);
      gtk_widget_show_all(st->release_badge_slot);
    }
  }
  if (st->release_label) {
    std::string rsum = format_release_summary(st->release);
    gtk_label_set_text(GTK_LABEL(st->release_label), rsum.c_str());
    gtk_widget_set_tooltip_text(st->release_label, rsum.empty() ? nullptr : format_release_tooltip(rsum, st->release).c_str());
  }
  if (st->release_kv_slot) {
    clear_gtk_container(st->release_kv_slot);
    if (st->release.active) {
      const ReleaseKvFields rkv = format_release_kv_fields(st->release);
#ifdef NHUB_HAS_NUI
      const nui::gtk3::KvEntry entries[5] = {
          {"RELEASE TAG", rkv.tag.c_str()},
          {"ASSET SIZE", rkv.asset_size.c_str()},
          {"DISK SIZE", rkv.disk_size.c_str()},
          {"VERSION CHECK", rkv.update.c_str()},
          {"SHA-256 DIGEST", rkv.sha256_preview.c_str()}};
      gtk_box_pack_start(GTK_BOX(st->release_kv_slot), nui::gtk3::make_kv_grid(entries, 5U, 5), TRUE, TRUE, 0);
#else
      std::string plain = "tag=" + rkv.tag + "  size=" + rkv.asset_size +
                          "  disk=" + rkv.disk_size + "  ver=" + rkv.update +
                          "  sha=" + rkv.sha256_preview;
      GtkWidget *lbl = gtk_label_new(plain.c_str());
      gtk_widget_set_halign(lbl, GTK_ALIGN_START);
      gtk_box_pack_start(GTK_BOX(st->release_kv_slot), lbl, TRUE, TRUE, 0);
#endif
      gtk_widget_show_all(st->release_kv_slot);
    }
  }
  if (st->release_alert_slot) {
    clear_gtk_container(st->release_alert_slot);
    const ReleaseAlertCopy ralert = format_release_alert(st->release);
    if (ralert.visible) {
#ifdef NHUB_HAS_NUI
      gtk_box_pack_start(
          GTK_BOX(st->release_alert_slot),
          nui::gtk3::make_alert(
              ralert.title.c_str(),
              ralert.description.c_str(),
              nui_tone_from_name(ralert.tone.c_str())),
          TRUE, TRUE, 0);
#else
      std::string plain = ralert.title + ": " + ralert.description;
      GtkWidget *lbl = gtk_label_new(plain.c_str());
      gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
      gtk_widget_set_halign(lbl, GTK_ALIGN_START);
      gtk_box_pack_start(GTK_BOX(st->release_alert_slot), lbl, TRUE, TRUE, 0);
#endif
      gtk_widget_show_all(st->release_alert_slot);
    }
  }
  if (st->release_sha_slot) {
    clear_gtk_container(st->release_sha_slot);
    const std::string sha_block = format_release_sha256_block(st->release);
    if (!sha_block.empty()) {
      const ShaAccordionCopy acc = format_sha_accordion_copy(st->sha_expanded, st->release);
#ifdef NHUB_HAS_NUI
      const std::string copy_digest = primary_sha256_for_copy(st->release);
      GtkWidget *copy_btn =
          nui::gtk3::make_copy_button(copy_digest.c_str(), "Copy SHA-256", "Copied!");
      g_signal_connect(copy_btn, "clicked", G_CALLBACK(on_copy_release_sha256), st);
      GtkWidget *code_blk =
          nui::gtk3::make_code_block("SHA-256 Verification Digests", sha_block.c_str(), copy_btn);
      GtkWidget *acc_w = nui::gtk3::make_accordion(acc.title.c_str(), code_blk, st->sha_expanded);
#else
      GtkWidget *acc_w = gtk_expander_new(acc.title.c_str());
      gtk_expander_set_expanded(GTK_EXPANDER(acc_w), st->sha_expanded ? TRUE : FALSE);
      GtkWidget *lbl = gtk_label_new(sha_block.c_str());
      gtk_label_set_selectable(GTK_LABEL(lbl), TRUE);
      gtk_widget_set_halign(lbl, GTK_ALIGN_START);
      gtk_container_add(GTK_CONTAINER(acc_w), lbl);
#endif
      g_signal_connect(acc_w, "notify::expanded", G_CALLBACK(on_sha_accordion_expanded), st);
      gtk_box_pack_start(GTK_BOX(st->release_sha_slot), acc_w, TRUE, TRUE, 0);
      gtk_widget_show_all(st->release_sha_slot);
    }
  }
  if (st->release_assets_slot) {
    clear_gtk_container(st->release_assets_slot);
    if (st->release_assets_pg_slot) clear_gtk_container(st->release_assets_pg_slot);
    const ReleaseAssetPage apg = paginate_release_assets(
        st->release, st->release_asset_page, GtkHubState::kGtkAssetPageSize);
    st->release_asset_page = apg.page;
    const std::vector<ReleaseAssetTableRow> &asset_rows = apg.rows;
    if (!asset_rows.empty()) {
#ifdef NHUB_HAS_NUI
      const char *headers[3] = {"RELEASE ASSET", "SIZE", "STATE"};
      std::vector<const char *> cell_ptrs(asset_rows.size() * 3U);
      std::vector<const char *const *> row_ptrs(asset_rows.size());
      for (size_t i = 0U; i < asset_rows.size(); i++) {
        cell_ptrs[i * 3U + 0U] = asset_rows[i].asset.c_str();
        cell_ptrs[i * 3U + 1U] = asset_rows[i].size.c_str();
        cell_ptrs[i * 3U + 2U] = asset_rows[i].state.c_str();
        row_ptrs[i] = &cell_ptrs[i * 3U];
      }
      gtk_box_pack_start(
          GTK_BOX(st->release_assets_slot),
          nui::gtk3::make_table(headers, 3U, row_ptrs.data(), row_ptrs.size(), apg.selected_row),
          TRUE, TRUE, 0);
#else
      GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
      for (const auto &ar : asset_rows) {
        std::string line = ar.asset + " (" + ar.size + ") [" + ar.state + "]";
        GtkWidget *lbl = gtk_label_new(line.c_str());
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
      }
      gtk_box_pack_start(GTK_BOX(st->release_assets_slot), box, TRUE, TRUE, 0);
#endif
      gtk_widget_show_all(st->release_assets_slot);
      if (st->release_assets_pg_slot) {
        GtkWidget *prev_btn = nullptr;
        GtkWidget *next_btn = nullptr;
#ifdef NHUB_HAS_NUI
        GtkWidget *pg = nui::gtk3::make_pagination(
            apg.info.c_str(), apg.can_prev, apg.can_next, &prev_btn, &next_btn);
#else
        GtkWidget *pg = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *info_lbl = gtk_label_new(apg.info.c_str());
        gtk_widget_set_halign(info_lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(pg), info_lbl, TRUE, TRUE, 0);
        prev_btn = gtk_button_new_with_label("Prev");
        gtk_widget_set_sensitive(prev_btn, apg.can_prev ? TRUE : FALSE);
        next_btn = gtk_button_new_with_label("Next");
        gtk_widget_set_sensitive(next_btn, apg.can_next ? TRUE : FALSE);
        gtk_box_pack_end(GTK_BOX(pg), next_btn, FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(pg), prev_btn, FALSE, FALSE, 0);
#endif
        if (prev_btn) g_signal_connect(prev_btn, "clicked", G_CALLBACK(on_release_assets_prev), st);
        if (next_btn) g_signal_connect(next_btn, "clicked", G_CALLBACK(on_release_assets_next), st);
        gtk_box_pack_start(GTK_BOX(st->release_assets_pg_slot), pg, TRUE, TRUE, 0);
        gtk_widget_show_all(st->release_assets_pg_slot);
      }
    }
  }
  if (st->release_empty_card) {
    if (st->release.active) {
      gtk_widget_set_no_show_all(st->release_empty_card, TRUE);
      gtk_widget_hide(st->release_empty_card);
    } else {
      gtk_widget_set_no_show_all(st->release_empty_card, FALSE);
      gtk_widget_show_all(st->release_empty_card);
    }
  }
  if (st->release_card) {
    if (st->release.active) {
      gtk_widget_set_no_show_all(st->release_card, FALSE);
      gtk_widget_show_all(st->release_card);
      if (st->release_next_btn && st->release.assets.size() <= 1U) {
        gtk_widget_hide(st->release_next_btn);
      }
      if (st->release_dl_btn && st->release.download_url.empty()) {
        gtk_widget_hide(st->release_dl_btn);
      }
      if (st->release_sums_btn && st->release.checksums_url.empty()) {
        gtk_widget_hide(st->release_sums_btn);
      }
      if (st->release_open_btn && st->release.html_url.empty()) {
        gtk_widget_hide(st->release_open_btn);
      }
    } else {
      gtk_widget_set_no_show_all(st->release_card, TRUE);
      gtk_widget_hide(st->release_card);
    }
  }
  update_gtk_sha_callout(st);
  update_gtk_hub_timeline(st);
}

void on_release_assets_prev(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || st->release.assets.empty()) return;
  if (st->release_asset_page > 0U) st->release_asset_page--;
  update_gtk_release_card(st);
  const ReleaseAssetPage apg = paginate_release_assets(
      st->release, st->release_asset_page, GtkHubState::kGtkAssetPageSize);
  set_gtk_status(st, "Release assets: " + apg.info, "neutral");
}

void on_release_assets_next(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || st->release.assets.empty()) return;
  st->release_asset_page++;
  update_gtk_release_card(st);
  const ReleaseAssetPage apg = paginate_release_assets(
      st->release, st->release_asset_page, GtkHubState::kGtkAssetPageSize);
  set_gtk_status(st, "Release assets: " + apg.info, "neutral");
}

void on_next_release_asset(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !cycle_next_release_asset(&st->release, st->opts.checksums_path)) return;
  st->release_asset_page = find_selected_release_asset_page(st->release, GtkHubState::kGtkAssetPageSize);
  update_gtk_release_card(st);
  set_gtk_status(st,
                 "Selected asset " + st->release.asset + " (" +
                     std::to_string(st->release.asset_size) + " B).",
                 release_status_tone(st->release.status));
}

void on_load_release_json(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !st->window) return;
  GtkWidget *dlg = gtk_file_chooser_dialog_new(
      "Select GitHub Release JSON File",
      GTK_WINDOW(st->window),
      GTK_FILE_CHOOSER_ACTION_OPEN,
      "_Cancel", GTK_RESPONSE_CANCEL,
      "_Load", GTK_RESPONSE_ACCEPT,
      nullptr);
  GtkFileFilter *flt = gtk_file_filter_new();
  gtk_file_filter_set_name(flt, "JSON Files (*.json)");
  gtk_file_filter_add_pattern(flt, "*.json");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
    char *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    if (fname && fname[0] != '\0') {
      st->opts.release_json_path = fname;
      std::string pref = st->opts.asset_name;
      if (pref.empty() && !st->opts.verify_file_path.empty()) {
        pref = path_basename(st->opts.verify_file_path);
      }
      std::string prev_asset = st->release.asset;
      if (pref.empty()) st->release.asset.clear();
      bool ok = load_release_json_into_release_state(st->opts.release_json_path, pref, pref.empty(), &st->release);
      if (ok && st->release.asset != prev_asset && !st->opts.checksums_path.empty()) {
        (void)load_checksums_into_release_state(st->opts.checksums_path, "", &st->release);
      }
      st->release_asset_page = find_selected_release_asset_page(st->release, GtkHubState::kGtkAssetPageSize);
      update_gtk_release_card(st);
      if (ok) {
        set_gtk_status(st,
                       "Loaded release " + st->release.tag + " (" + st->release.asset +
                           ", " + std::to_string(st->release.asset_size) + " B).",
                       release_status_tone(st->release.status));
      } else {
        set_gtk_status(st, "Release JSON failed: " + st->release.error, "err");
      }
    }
    if (fname) g_free(fname);
  }
  gtk_widget_destroy(dlg);
}

void on_load_checksums(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !st->window) return;
  GtkWidget *dlg = gtk_file_chooser_dialog_new(
      "Select SHA256SUMS File",
      GTK_WINDOW(st->window),
      GTK_FILE_CHOOSER_ACTION_OPEN,
      "_Cancel", GTK_RESPONSE_CANCEL,
      "_Load", GTK_RESPONSE_ACCEPT,
      nullptr);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
    char *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    if (fname && fname[0] != '\0') {
      st->opts.checksums_path = fname;
      bool ok = load_checksums_into_release_state(st->opts.checksums_path, st->opts.asset_name, &st->release);
      update_gtk_release_card(st);
      if (ok) {
        set_gtk_status(st,
                       "[" + st->release.status + "] " + st->release.asset +
                           " expected=" + st->release.expected_sha256,
                       release_status_tone(st->release.status));
      } else {
        set_gtk_status(st, "Checksums failed: " + st->release.error, "err");
      }
    }
    if (fname) g_free(fname);
  }
  gtk_widget_destroy(dlg);
}

void on_verify_file(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !st->window) return;
  GtkWidget *dlg = gtk_file_chooser_dialog_new(
      "Select File for SHA-256 Verification",
      GTK_WINDOW(st->window),
      GTK_FILE_CHOOSER_ACTION_OPEN,
      "_Cancel", GTK_RESPONSE_CANCEL,
      "_Verify", GTK_RESPONSE_ACCEPT,
      nullptr);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
    char *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    if (fname && fname[0] != '\0') {
      st->opts.verify_file_path = fname;
      bool ok = verify_selected_file_into_release_state(st->opts.verify_file_path, st->opts.asset_name,
                                                        st->opts.checksums_path, &st->release);
      update_gtk_release_card(st);
      if (ok) {
        set_gtk_status(st,
                       "[" + st->release.status + "] " + st->release.asset +
                           " sha256=" + st->release.actual_sha256,
                       release_status_tone(st->release.status));
      } else {
        set_gtk_status(st, "Verify failed: " + st->release.error, "err");
      }
    }
    if (fname) g_free(fname);
  }
  gtk_widget_destroy(dlg);
}

void on_load_registry_file(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !st->window) return;
  GtkWidget *dlg = gtk_file_chooser_dialog_new(
      "Select App Registry Manifest (apps.json)",
      GTK_WINDOW(st->window),
      GTK_FILE_CHOOSER_ACTION_OPEN,
      "_Cancel", GTK_RESPONSE_CANCEL,
      "_Load", GTK_RESPONSE_ACCEPT,
      nullptr);
  GtkFileFilter *flt = gtk_file_filter_new();
  gtk_file_filter_set_name(flt, "JSON Files (*.json)");
  gtk_file_filter_add_pattern(flt, "*.json");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
    char *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    if (fname && fname[0] != '\0') {
      std::string org, rerr;
      size_t app_cnt = 0U;
      if (validate_registry_manifest_file(fname, &org, &app_cnt, &rerr)) {
        st->opts.registry_path = fname;
        st->opts.custom_registry = true;
        st->snap = load_hub_snapshot(st->opts.registry_path.c_str(), st->opts.bin_dir.c_str(), !st->opts.custom_bin_dir);
        populate_apps(st);
        set_gtk_status(st,
                       "Loaded registry (" + org + ", " + std::to_string(app_cnt) + " apps).",
                       "ok");
      } else {
        set_gtk_status(st, "Registry load failed: " + rerr, "err");
      }
    }
    if (fname) g_free(fname);
  }
  gtk_widget_destroy(dlg);
}

void on_reload_registry(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  st->snap = load_hub_snapshot(st->opts.registry_path.c_str(), st->opts.bin_dir.c_str(), !st->opts.custom_bin_dir);
  populate_local_versions(&st->snap, &st->row_updates);
  st->release = load_release_view(st->opts);
  update_gtk_release_card(st);
  populate_self_card(st);
  populate_apps(st);
  set_gtk_status(st, "Reloaded registry and probed localhost service ports.");
}

gboolean on_refresh_timer(gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (st && st->live_probe_enabled && refresh_hub_ports(&st->snap)) {
    populate_apps(st);
  }
  return G_SOURCE_CONTINUE;
}

#ifdef NHUB_HAS_NUI
void on_gtk_live_probe_notify(GObject *obj, GParamSpec *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !obj) return;
  const bool enabled = gtk_switch_get_active(GTK_SWITCH(obj)) != FALSE;
  if (enabled == st->live_probe_enabled) return;
  st->live_probe_enabled = enabled;
  if (enabled && refresh_hub_ports(&st->snap)) {
    populate_apps(st);
  } else {
    update_gtk_header_dot(st);
  }
  set_gtk_status(st, format_live_probe_status(enabled), live_probe_status_tone(enabled));
}
#else
void on_gtk_live_probe_toggled(GtkToggleButton *btn, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (!st || !btn) return;
  const bool enabled = gtk_toggle_button_get_active(btn) != FALSE;
  if (enabled == st->live_probe_enabled) return;
  st->live_probe_enabled = enabled;
  if (enabled && refresh_hub_ports(&st->snap)) {
    populate_apps(st);
  } else {
    update_gtk_header_dot(st);
  }
  set_gtk_status(st, format_live_probe_status(enabled), live_probe_status_tone(enabled));
}
#endif

void on_gtk_window_destroy(GtkWidget *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  if (st && st->alive) st->alive->store(false);
  gtk_main_quit();
}

}  // namespace

int main(int argc, char **argv) {
  HubCliOptions opts;
  if (!parse_hub_args(argc, argv, &opts)) {
    return 1;
  }
  if (opts.show_help) {
    print_studio_usage(argv[0]);
    return 0;
  }
  if (opts.show_version) {
    print_studio_version();
    return 0;
  }
  if (opts.dump_status) {
    HubSnapshot snap = load_hub_snapshot(opts.registry_path.c_str(), opts.bin_dir.c_str(), !opts.custom_bin_dir);
    ReleaseViewState rv = load_release_view(opts);
    print_hub_status_json(snap, &rv, opts.search_query);
    return 0;
  }

  gtk_init(&argc, &argv);
#ifdef NHUB_HAS_NUI
  nui::gtk3::apply_studio_theme("nhub");
#endif

  GtkHubState st;
  st.opts = opts;
  st.search_query = opts.search_query;
  st.snap = load_hub_snapshot(st.opts.registry_path.c_str(), st.opts.bin_dir.c_str(), !st.opts.custom_bin_dir);
  populate_local_versions(&st.snap, &st.row_updates);
  st.release = load_release_view(st.opts);

  st.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(st.window), "nhub — N2FlowJS Hub v" NHUB_VERSION_STR);
  gtk_window_set_default_size(GTK_WINDOW(st.window), 1040, 680);
  set_gtk_window_icon(st.window);
  g_signal_connect(st.window, "destroy", G_CALLBACK(on_gtk_window_destroy), &st);
  g_signal_connect(
      st.window,
      "key-press-event",
      G_CALLBACK(+[](GtkWidget *, GdkEventKey *ev, gpointer data) -> gboolean {
        auto *hst = static_cast<GtkHubState *>(data);
        if (!hst || !ev) return FALSE;
        const bool ctrl = (ev->state & GDK_CONTROL_MASK) != 0;
        const bool is_f5 = (ev->keyval == GDK_KEY_F5);
        if (!ctrl && !is_f5) return FALSE;
        const unsigned int code = static_cast<unsigned int>(gdk_keyval_to_unicode(ev->keyval));
        const HubShortcutAction act = resolve_hub_shortcut(ctrl, code, is_f5);
        if (act == HubShortcutAction::NONE) return FALSE;
        const int flt = shortcut_target_filter(act);
        if (flt >= 0) {
          if (hst->filter_combo) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(hst->filter_combo), flt);
          } else {
            hst->app_filter = parse_app_filter_index(flt);
            populate_apps(hst);
          }
          return TRUE;
        }
        if (act == HubShortcutAction::RELOAD) {
          on_reload_registry(nullptr, hst);
          return TRUE;
        }
        if (act == HubShortcutAction::CHECK_UPDATES) {
          on_check_all_updates(nullptr, hst);
          return TRUE;
        }
        if (act == HubShortcutAction::TOGGLE_THEME) {
          on_toggle_theme(nullptr, hst);
          return TRUE;
        }
        if (act == HubShortcutAction::FOCUS_SEARCH && hst->search_entry) {
          gtk_widget_grab_focus(hst->search_entry);
          gtk_editable_select_region(GTK_EDITABLE(hst->search_entry), 0, -1);
          return TRUE;
        }
        return FALSE;
      }),
      &st);

  GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(st.window), root);

#ifdef NHUB_HAS_NUI
  gtk_box_pack_start(GTK_BOX(root), nui::gtk3::make_stripe(), FALSE, FALSE, 0);
#endif

  GtkWidget *right_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  st.header_dot_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_valign(st.header_dot_slot, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(right_box), st.header_dot_slot, FALSE, FALSE, 4);
#ifdef NHUB_HAS_NUI
  GtkWidget *rel_btn = nui::gtk3::make_button("Release JSON", NUI_BTN_SECONDARY);
  GtkWidget *sums_btn = nui::gtk3::make_button("Checksums", NUI_BTN_SECONDARY);
  GtkWidget *verify_btn = nui::gtk3::make_button("Verify File", NUI_BTN_SECONDARY);
  GtkWidget *registry_btn = nui::gtk3::make_button("Registry", NUI_BTN_SECONDARY);
  GtkWidget *reload_btn = nui::gtk3::make_button("Reload", NUI_BTN_SECONDARY);
  st.check_all_btn = nui::gtk3::make_button("Check Updates", NUI_BTN_PRIMARY);
  st.theme_btn = nui::gtk3::make_button("Dark", NUI_BTN_SECONDARY);
#else
  GtkWidget *rel_btn = gtk_button_new_with_label("Release JSON");
  GtkWidget *sums_btn = gtk_button_new_with_label("Checksums");
  GtkWidget *verify_btn = gtk_button_new_with_label("Verify File");
  GtkWidget *registry_btn = gtk_button_new_with_label("Registry");
  GtkWidget *reload_btn = gtk_button_new_with_label("Reload");
  st.check_all_btn = gtk_button_new_with_label("Check Updates");
  st.theme_btn = gtk_button_new_with_label("Dark");
#endif
  g_signal_connect(rel_btn, "clicked", G_CALLBACK(on_load_release_json), &st);
  gtk_box_pack_start(GTK_BOX(right_box), rel_btn, FALSE, FALSE, 0);
  g_signal_connect(sums_btn, "clicked", G_CALLBACK(on_load_checksums), &st);
  gtk_box_pack_start(GTK_BOX(right_box), sums_btn, FALSE, FALSE, 0);
  g_signal_connect(verify_btn, "clicked", G_CALLBACK(on_verify_file), &st);
  gtk_box_pack_start(GTK_BOX(right_box), verify_btn, FALSE, FALSE, 0);
  g_signal_connect(registry_btn, "clicked", G_CALLBACK(on_load_registry_file), &st);
  gtk_box_pack_start(GTK_BOX(right_box), registry_btn, FALSE, FALSE, 0);
  g_signal_connect(reload_btn, "clicked", G_CALLBACK(on_reload_registry), &st);
  gtk_box_pack_start(GTK_BOX(right_box), reload_btn, FALSE, FALSE, 0);
  g_signal_connect(st.check_all_btn, "clicked", G_CALLBACK(on_check_all_updates), &st);
  gtk_box_pack_start(GTK_BOX(right_box), st.check_all_btn, FALSE, FALSE, 0);
  g_signal_connect(st.theme_btn, "clicked", G_CALLBACK(on_toggle_theme), &st);
  gtk_box_pack_start(GTK_BOX(right_box), st.theme_btn, FALSE, FALSE, 0);

#ifdef NHUB_HAS_NUI
  gtk_box_pack_start(
      GTK_BOX(root),
      nui::gtk3::make_header("nhub — N2FlowJS Hub", "Central Updater, SHA-256 Verifier & Launcher", right_box),
      FALSE, FALSE, 0);
#else
  gtk_box_pack_start(GTK_BOX(root), right_box, FALSE, FALSE, 8);
#endif

  GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  gtk_container_set_border_width(GTK_CONTAINER(body), 16);
  gtk_box_pack_start(GTK_BOX(root), body, TRUE, TRUE, 0);

  GtkWidget *bc_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  st.breadcrumb_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_halign(st.breadcrumb_slot, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(bc_row), st.breadcrumb_slot, FALSE, FALSE, 0);
  update_gtk_breadcrumbs(&st);

  GtkWidget *kbd_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
  const HubShortcutHint *kbd_hints = hub_shortcut_hints();
  const size_t n_kbd = hub_shortcut_hint_count();
  for (size_t i = 0U; i < n_kbd; ++i) {
    GtkWidget *item = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
#ifdef NHUB_HAS_NUI
    GtkWidget *kg = nui::gtk3::make_kbd_group(kbd_hints[i].keys, kbd_hints[i].key_count, "+");
#else
    std::string ktxt;
    for (size_t ki = 0U; ki < kbd_hints[i].key_count; ++ki) {
      if (ki > 0U) ktxt += "+";
      ktxt += std::string("[") + kbd_hints[i].keys[ki] + "]";
    }
    GtkWidget *kg = gtk_label_new(ktxt.c_str());
#endif
    gtk_box_pack_start(GTK_BOX(item), kg, FALSE, FALSE, 0);
    GtkWidget *hlbl = gtk_label_new(kbd_hints[i].label);
    gtk_box_pack_start(GTK_BOX(item), hlbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(kbd_bar), item, FALSE, FALSE, 0);
  }
  gtk_box_pack_end(GTK_BOX(bc_row), kbd_bar, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body), bc_row, FALSE, FALSE, 0);

  GtkWidget *kpi_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_box_set_homogeneous(GTK_BOX(kpi_row), TRUE);
#ifdef NHUB_HAS_NUI
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("Managed Apps", "0", &st.kpi_count), TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("Running Services", "0 / 0", &st.kpi_running), TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("Installed Bins", "0 / 0", &st.kpi_installed), TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("Registry Source", "-", &st.kpi_source), TRUE, TRUE, 0);
#else
  st.kpi_count = gtk_label_new("0");
  st.kpi_running = gtk_label_new("0 / 0");
  st.kpi_installed = gtk_label_new("0 / 0");
  st.kpi_source = gtk_label_new("-");
  gtk_box_pack_start(GTK_BOX(kpi_row), st.kpi_count, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), st.kpi_running, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), st.kpi_installed, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), st.kpi_source, TRUE, TRUE, 0);
#endif
  gtk_box_pack_start(GTK_BOX(body), kpi_row, FALSE, FALSE, 0);

  {
    const HubSectionCopy sec = hub_section_copy();
    GtkWidget *cov_right = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    static const char *const kFilterLabels[3] = {"All Apps", "Installed Only", "Running Only"};
#ifdef NHUB_HAS_NUI
    GtkWidget *cov_left = nui::gtk3::make_progress_bar(
        sec.coverage_label, 0.0, &st.install_prog_bar, &st.install_prog_val);
    st.filter_combo = nui::gtk3::make_select(kFilterLabels, 3U, 0);
#else
    GtkWidget *cov_left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    st.filter_combo = gtk_combo_box_text_new();
    for (size_t fi = 0U; fi < 3U; fi++) {
      gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.filter_combo), kFilterLabels[fi]);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(st.filter_combo), 0);
#endif
    g_signal_connect(st.filter_combo, "changed", G_CALLBACK(on_filter_changed), &st);
    GtkWidget *flt_lbl = gtk_label_new(sec.filter_label);
#ifdef NHUB_HAS_NUI
    gtk_style_context_add_class(gtk_widget_get_style_context(flt_lbl), "nui-label");
#endif
#ifdef NHUB_HAS_NUI
    st.search_entry = nui::gtk3::make_search_input(sec.search_placeholder, st.search_query.c_str());
#else
    st.search_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(st.search_entry), sec.search_placeholder);
    if (!st.search_query.empty()) {
      gtk_entry_set_text(GTK_ENTRY(st.search_entry), st.search_query.c_str());
    }
#endif
    gtk_widget_set_size_request(st.search_entry, 180, -1);
    g_signal_connect(st.search_entry, "changed", G_CALLBACK(on_search_changed), &st);
    gtk_box_pack_start(GTK_BOX(cov_right), st.search_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cov_right), flt_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cov_right), st.filter_combo, FALSE, FALSE, 0);
#ifdef NHUB_HAS_NUI
    GtkWidget *cov_row = nui::gtk3::make_toolbar(cov_left, cov_right);
#else
    GtkWidget *cov_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(cov_row), cov_left, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(cov_row), cov_right, FALSE, FALSE, 0);
#endif
    gtk_box_pack_start(GTK_BOX(body), cov_row, FALSE, FALSE, 0);

    static const char *const kChipLabels[3] = {
        app_filter_chip_label(0), app_filter_chip_label(1), app_filter_chip_label(2)};
    st.app_match_lbl = gtk_label_new("0 / 0 apps");
    st.app_filter_tag_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *chip_right = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
#ifdef NHUB_HAS_NUI
    GtkWidget *chip_group = nui::gtk3::make_segmented(kChipLabels, 3U, 0, &st.filter_chips, true);
    GtkWidget *probe_sw = nui::gtk3::make_switch("Live Probe (3s)", true, &st.live_probe_switch);
    g_signal_connect(st.live_probe_switch, "notify::active", G_CALLBACK(on_gtk_live_probe_notify), &st);
    gtk_style_context_add_class(gtk_widget_get_style_context(st.app_match_lbl), "nui-muted");
    gtk_box_pack_start(GTK_BOX(chip_right), probe_sw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(chip_right), st.app_filter_tag_slot, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(chip_right), st.app_match_lbl, FALSE, FALSE, 0);
    GtkWidget *chip_row = nui::gtk3::make_toolbar(chip_group, chip_right);
#else
    GtkWidget *chip_group = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    st.filter_chips.clear();
    for (size_t ci = 0U; ci < 3U; ci++) {
      GtkWidget *chip = gtk_button_new_with_label(kChipLabels[ci]);
      gtk_box_pack_start(GTK_BOX(chip_group), chip, FALSE, FALSE, 0);
      st.filter_chips.push_back(chip);
    }
    st.live_probe_switch = gtk_check_button_new_with_label("Live Probe (3s)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st.live_probe_switch), TRUE);
    g_signal_connect(st.live_probe_switch, "toggled", G_CALLBACK(on_gtk_live_probe_toggled), &st);
    gtk_box_pack_start(GTK_BOX(chip_right), st.live_probe_switch, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(chip_right), st.app_match_lbl, FALSE, FALSE, 0);
    GtkWidget *chip_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(chip_row), chip_group, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(chip_row), chip_right, FALSE, FALSE, 0);
#endif
    for (size_t ci = 0U; ci < st.filter_chips.size(); ci++) {
      g_signal_connect(st.filter_chips[ci], "clicked", G_CALLBACK(on_gtk_filter_chip_clicked), &st);
    }
    gtk_box_pack_start(GTK_BOX(body), chip_row, FALSE, FALSE, 0);
  }

  GtkWidget *list_scroll = gtk_scrolled_window_new(nullptr, nullptr);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(list_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_widget_set_size_request(list_scroll, -1, 280);
  GtkWidget *list_inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  st.self_card_slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_pack_start(GTK_BOX(list_inner), st.self_card_slot, FALSE, FALSE, 0);
  st.apps_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_box_pack_start(GTK_BOX(list_inner), st.apps_box, FALSE, FALSE, 0);
  st.hub_timeline_slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_margin_top(st.hub_timeline_slot, 6);
  gtk_box_pack_start(GTK_BOX(list_inner), st.hub_timeline_slot, FALSE, FALSE, 0);
  gtk_container_add(GTK_CONTAINER(list_scroll), list_inner);
  gtk_box_pack_start(GTK_BOX(body), list_scroll, TRUE, TRUE, 0);

  populate_self_card(&st);
  populate_apps(&st);
  {
    const HubSectionCopy sec = hub_section_copy();
#ifdef NHUB_HAS_NUI
    gtk_box_pack_start(GTK_BOX(body), nui::gtk3::make_divider(sec.release_divider), FALSE, FALSE, 2);
#endif
    std::string rtitle = sec.release_card_title;
#ifdef NHUB_HAS_NUI
    st.release_card = nui::gtk3::make_card(rtitle.c_str());
#else
    st.release_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *rh = gtk_label_new(rtitle.c_str());
    gtk_widget_set_halign(rh, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(st.release_card), rh, FALSE, FALSE, 0);
#endif
    GtkWidget *rrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    st.release_badge_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(rrow), st.release_badge_slot, FALSE, FALSE, 0);
    std::string rsum = format_release_summary(st.release);
    st.release_label = gtk_label_new(rsum.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(st.release_label), TRUE);
    gtk_widget_set_halign(st.release_label, GTK_ALIGN_START);
    if (!rsum.empty()) {
      gtk_widget_set_tooltip_text(st.release_label, format_release_tooltip(rsum, st.release).c_str());
    }
    gtk_box_pack_start(GTK_BOX(rrow), st.release_label, TRUE, TRUE, 0);
#ifdef NHUB_HAS_NUI
    st.release_next_btn = nui::gtk3::make_button("Next Asset", NUI_BTN_SECONDARY);
    st.release_dl_btn = nui::gtk3::make_button("Download", NUI_BTN_PRIMARY);
    st.release_sums_btn = nui::gtk3::make_button("SHA256SUMS", NUI_BTN_SECONDARY);
    st.release_open_btn = nui::gtk3::make_button("Open Release", NUI_BTN_PRIMARY);
#else
    st.release_next_btn = gtk_button_new_with_label("Next Asset");
    st.release_dl_btn = gtk_button_new_with_label("Download");
    st.release_sums_btn = gtk_button_new_with_label("SHA256SUMS");
    st.release_open_btn = gtk_button_new_with_label("Open Release");
#endif
    g_signal_connect(st.release_next_btn, "clicked", G_CALLBACK(on_next_release_asset), &st);
    g_signal_connect(st.release_dl_btn, "clicked", G_CALLBACK(on_open_release_download), &st);
    g_signal_connect(st.release_sums_btn, "clicked", G_CALLBACK(on_open_release_checksums), &st);
    g_signal_connect(st.release_open_btn, "clicked", G_CALLBACK(on_open_release_state), &st);
    gtk_box_pack_end(GTK_BOX(rrow), st.release_open_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(rrow), st.release_sums_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(rrow), st.release_dl_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(rrow), st.release_next_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(st.release_card), rrow, FALSE, FALSE, 0);
    st.release_kv_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(st.release_card), st.release_kv_slot, FALSE, FALSE, 4);
    st.release_alert_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(st.release_card), st.release_alert_slot, FALSE, FALSE, 2);
    st.release_sha_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(st.release_card), st.release_sha_slot, FALSE, FALSE, 2);
    st.release_assets_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(st.release_card), st.release_assets_slot, FALSE, FALSE, 2);
    st.release_assets_pg_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(st.release_card), st.release_assets_pg_slot, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(body), st.release_card, FALSE, FALSE, 0);
    {
      const EmptyStateCopy rc_empty = release_empty_state_copy();
#ifdef NHUB_HAS_NUI
      GtkWidget *empty_verify_btn = nui::gtk3::make_button("Verify File", NUI_BTN_SECONDARY);
      g_signal_connect(empty_verify_btn, "clicked", G_CALLBACK(on_verify_file), &st);
      st.release_empty_card = nui::gtk3::make_empty_state(rc_empty.title, rc_empty.description, empty_verify_btn);
#else
      st.release_empty_card = gtk_label_new(rc_empty.title);
#endif
      gtk_box_pack_start(GTK_BOX(body), st.release_empty_card, FALSE, FALSE, 0);
    }
    st.sha_callout_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(body), st.sha_callout_slot, FALSE, FALSE, 4);
    update_gtk_release_card(&st);
  }

  GtkWidget *ftr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_container_set_border_width(GTK_CONTAINER(ftr), 8);
#ifdef NHUB_HAS_NUI
  gtk_style_context_add_class(gtk_widget_get_style_context(ftr), "nui-surface-muted");
#endif
  st.status_toast_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  set_gtk_status(&st, "Ready.", "neutral");
  GtkWidget *ftr_dev = gtk_label_new(NHUB_COMPANY_NAME "  |  " NHUB_LICENSE_NAME);
  gtk_widget_set_halign(ftr_dev, GTK_ALIGN_END);
#ifdef NHUB_HAS_NUI
  gtk_style_context_add_class(gtk_widget_get_style_context(ftr_dev), "nui-text-muted");
#endif
  gtk_box_pack_start(GTK_BOX(ftr), st.status_toast_slot, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(ftr), ftr_dev, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(root), ftr, FALSE, FALSE, 0);

  guint timer_id = g_timeout_add(3000, on_refresh_timer, &st);
  gtk_widget_show_all(st.window);
  update_gtk_release_card(&st);
  gtk_main();
  g_source_remove(timer_id);
  if (st.quick_timer_id != 0U) {
    g_source_remove(st.quick_timer_id);
    st.quick_timer_id = 0U;
  }
  return 0;
}

#endif
