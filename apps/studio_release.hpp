#ifndef NHUB_STUDIO_RELEASE_HPP
#define NHUB_STUDIO_RELEASE_HPP

#include "nhub.h"
#include "../src/app_probe.h"
extern "C" {
#include "../src/release_internal.h"
#include "../src/semver_internal.h"
}

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace nhub_studio {

struct ReleaseAssetItem {
  std::string name;
  std::string download_url;
  uint64_t size = 0U;
};

struct ReleaseViewState {
  bool active = false;
  bool parsed = false;
  bool draft = false;
  bool prerelease = false;
  bool update_checked = false;
  bool update_available = false;
  uint64_t asset_size = 0U;
  uint64_t file_size = 0U;
  std::string tag;
  std::string current_version;
  std::string asset;
  std::string html_url;
  std::string download_url;
  std::string checksums_url;
  std::string expected_sha256;
  std::string actual_sha256;
  std::string status = "none"; /* none | pending | expected | hashed | verified | mismatch | error */
  std::string error;
  std::vector<ReleaseAssetItem> assets;
};

inline bool read_text_file_bounded(const std::string &path, size_t max_bytes, std::string *out_text) {
  if (!out_text || !nhub_probe_is_regular_file(path.c_str())) return false;
  FILE *fp = std::fopen(path.c_str(), "rb");
  if (!fp) return false;
  out_text->clear();
  char buf[4096];
  size_t total = 0U;
  while (true) {
    size_t n = std::fread(buf, 1U, sizeof(buf), fp);
    if (n == 0U) break;
    if (total + n > max_bytes) {
      std::fclose(fp);
      out_text->clear();
      return false;
    }
    out_text->append(buf, n);
    total += n;
  }
  bool ok = !std::ferror(fp);
  std::fclose(fp);
  return ok;
}

inline bool equal_hex64_ci(const char *a, const char *b) {
  if (!a || !b || std::strlen(a) != NHUB_SHA256_HEX_LEN || std::strlen(b) != NHUB_SHA256_HEX_LEN) {
    return false;
  }
  unsigned char diff = 0U;
  for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
    auto ca = static_cast<unsigned char>(a[i]);
    auto cb = static_cast<unsigned char>(b[i]);
    if (!std::isxdigit(ca) || !std::isxdigit(cb)) return false;
    diff |= static_cast<unsigned char>(std::tolower(ca) ^ std::tolower(cb));
  }
  return diff == 0U;
}

inline std::string path_basename(const std::string &path) {
  size_t pos = path.find_last_of("/\\");
  if (pos == std::string::npos) return path;
  return path.substr(pos + 1U);
}

inline double compute_install_percent(size_t installed, size_t total) {
  if (total == 0U) return 0.0;
  if (installed >= total) return 100.0;
  return (static_cast<double>(installed) * 100.0) / static_cast<double>(total);
}

inline int compute_install_percent_int(size_t installed, size_t total) {
  return static_cast<int>(compute_install_percent(installed, total) + 0.5);
}

inline const char *release_status_tone(const std::string &status) {
  if (status == "verified") return "ok";
  if (status == "mismatch" || status == "error") return "err";
  return "neutral";
}

inline const char *release_status_badge_label(const std::string &status) {
  if (status == "verified") return "VERIFIED";
  if (status == "mismatch") return "MISMATCH";
  if (status == "error") return "ERROR";
  if (status == "expected") return "EXPECTED";
  if (status == "hashed") return "HASHED";
  if (status == "pending") return "PENDING";
  return "IDLE";
}

inline const char *action_result_tone(bool ok) {
  return ok ? "ok" : "err";
}

inline void recompute_release_status(ReleaseViewState *rv) {
  if (!rv) return;
  if (!rv->actual_sha256.empty() && !rv->expected_sha256.empty()) {
    rv->status = equal_hex64_ci(rv->actual_sha256.c_str(), rv->expected_sha256.c_str())
                     ? "verified"
                     : "mismatch";
  } else if (!rv->actual_sha256.empty()) {
    rv->status = "hashed";
  } else if (!rv->expected_sha256.empty()) {
    rv->status = "expected";
  } else {
    rv->status = "pending";
  }
}

inline void clear_parsed_release_metadata(ReleaseViewState *rv) {
  if (!rv) return;
  rv->parsed = false;
  rv->tag.clear();
  rv->html_url.clear();
  rv->download_url.clear();
  rv->checksums_url.clear();
  rv->asset_size = 0U;
  rv->draft = false;
  rv->prerelease = false;
  rv->update_checked = false;
  rv->update_available = false;
  rv->assets.clear();
}

inline void evaluate_release_update(ReleaseViewState *rv, const std::string &current_ver) {
  if (!rv) return;
  rv->current_version = current_ver;
  rv->update_checked = false;
  rv->update_available = false;
  if (!rv->parsed || rv->tag.empty() || rv->current_version.empty()) return;
  if (nhub_semver_is_valid(rv->current_version.c_str()) && nhub_semver_is_valid(rv->tag.c_str())) {
    rv->update_checked = true;
    rv->update_available = nhub_is_update_available(rv->current_version.c_str(), rv->tag.c_str());
  }
}

inline bool verify_file_into_release_state(const std::string &file_path, ReleaseViewState *rv) {
  if (!rv || file_path.empty()) return false;
  rv->active = true;
  if (rv->asset.empty()) {
    rv->asset = path_basename(file_path);
  }
  uint64_t disk_size = 0ULL;
  char actual[65];
  if (!nhub_probe_regular_file_size(file_path.c_str(), &disk_size) ||
      !nhub_sha256_file(file_path.c_str(), actual)) {
    rv->file_size = 0U;
    rv->actual_sha256.clear();
    rv->status = "error";
    rv->error = "failed to hash verify file";
    return false;
  }
  rv->error.clear();
  rv->file_size = disk_size;
  rv->actual_sha256 = actual;
  recompute_release_status(rv);
  return true;
}

inline bool load_checksums_into_release_state(const std::string &checksums_path,
                                              const std::string &preferred_asset,
                                              ReleaseViewState *rv) {
  if (!rv || checksums_path.empty()) return false;
  rv->active = true;
  if (!preferred_asset.empty()) {
    rv->asset = preferred_asset;
  }
  if (rv->asset.empty()) {
    rv->expected_sha256.clear();
    rv->status = "error";
    rv->error = "missing --asset for --checksums";
    return false;
  }
  std::string sums;
  if (!read_text_file_bounded(checksums_path, 1U * 1024U * 1024U, &sums)) {
    rv->expected_sha256.clear();
    rv->status = "error";
    rv->error = "failed to read checksums file";
    return false;
  }
  char hex[65];
  if (!nhub_lookup_sha256sums(sums.c_str(), rv->asset.c_str(), hex)) {
    rv->expected_sha256.clear();
    rv->status = "error";
    rv->error = "asset checksum not found";
    return false;
  }
  rv->error.clear();
  rv->expected_sha256 = hex;
  recompute_release_status(rv);
  return true;
}

inline bool contains_ci(const std::string &haystack, const char *needle) {
  if (!needle || needle[0] == '\0') return false;
  std::string low;
  low.reserve(haystack.size());
  for (unsigned char ch : haystack) {
    low.push_back(static_cast<char>(std::tolower(ch)));
  }
  return low.find(needle) != std::string::npos;
}

inline int score_release_asset_for_host(const char *name) {
  if (!name || name[0] == '\0' || !nhub_valid_asset_name(name)) return -1;
  if (std::strcmp(name, "SHA256SUMS") == 0 || std::strcmp(name, "SHA256SUMS.txt") == 0) {
    return -1;
  }
  std::string s(name);
  if (s.size() > 7U && contains_ci(s.substr(s.size() - 7U), ".sha256")) {
    return -1;
  }
#ifdef _WIN32
  if (contains_ci(s, ".exe") || contains_ci(s, ".msi")) return 4;
  if (contains_ci(s, "windows") || contains_ci(s, "win64")) return 3;
  if (contains_ci(s, ".zip")) return 2;
  return 1;
#else
  if (contains_ci(s, "linux")) return 4;
  if (contains_ci(s, ".tar.gz") || contains_ci(s, ".tgz") ||
      contains_ci(s, ".deb") || contains_ci(s, ".rpm")) {
    return 3;
  }
  if (!contains_ci(s, ".exe") && !contains_ci(s, ".msi") &&
      !contains_ci(s, "windows") && !contains_ci(s, "win64") &&
      !contains_ci(s, "macos") && !contains_ci(s, "darwin")) {
    return 2;
  }
  return 1;
#endif
}

inline bool collect_release_assets_from_json(const std::string &json_text,
                                             std::vector<ReleaseAssetItem> *out_assets,
                                             std::string *out_best_asset) {
  if (out_assets) out_assets->clear();
  if (out_best_asset) out_best_asset->clear();
  if (json_text.empty()) return false;
  nhub_release_assets_info_t info;
  if (!nhub_parse_release_assets(json_text.c_str(), &info)) return false;

  std::string best_name;
  int best_score = -1;
  for (size_t i = 0U; i < info.asset_count; i++) {
    int sc = score_release_asset_for_host(info.assets[i].name);
    if (sc >= 0 && out_assets) {
      ReleaseAssetItem item;
      item.name = info.assets[i].name;
      item.download_url = info.assets[i].download_url;
      item.size = info.assets[i].size;
      out_assets->push_back(item);
    }
    if (sc > best_score) {
      best_score = sc;
      best_name = info.assets[i].name;
    }
  }
  nhub_release_assets_free(&info);
  if (best_name.empty()) return false;
  if (out_best_asset) *out_best_asset = best_name;
  return true;
}

inline bool select_release_asset(ReleaseViewState *rv,
                                 const std::string &asset_name,
                                 const std::string &checksums_path) {
  if (!rv || asset_name.empty()) return false;
  for (const auto &a : rv->assets) {
    if (a.name == asset_name) {
      bool switched = (rv->asset != a.name);
      rv->asset = a.name;
      rv->download_url = a.download_url;
      rv->asset_size = a.size;
      if (switched) {
        rv->file_size = 0U;
        rv->expected_sha256.clear();
        rv->actual_sha256.clear();
        rv->error.clear();
        if (!checksums_path.empty()) {
          (void)load_checksums_into_release_state(checksums_path, "", rv);
        }
        if (rv->error.empty()) {
          recompute_release_status(rv);
        }
      }
      return true;
    }
  }
  return false;
}

inline bool cycle_next_release_asset(ReleaseViewState *rv, const std::string &checksums_path) {
  if (!rv || rv->assets.size() <= 1U) return false;
  size_t next_idx = 0U;
  for (size_t i = 0U; i < rv->assets.size(); i++) {
    if (rv->assets[i].name == rv->asset) {
      next_idx = (i + 1U) % rv->assets.size();
      break;
    }
  }
  return select_release_asset(rv, rv->assets[next_idx].name, checksums_path);
}

inline bool verify_selected_file_into_release_state(const std::string &file_path,
                                                    const std::string &cli_asset_name,
                                                    const std::string &checksums_path,
                                                    ReleaseViewState *rv) {
  if (!rv || file_path.empty()) return false;
  std::string base = path_basename(file_path);
  bool switched_asset = cli_asset_name.empty() && !rv->asset.empty() && rv->asset != base;
  if (cli_asset_name.empty()) {
    if (!select_release_asset(rv, base, checksums_path)) {
      rv->asset = base;
      if (switched_asset) {
        rv->download_url.clear();
        rv->asset_size = 0U;
        rv->file_size = 0U;
        rv->expected_sha256.clear();
        if (!checksums_path.empty()) {
          (void)load_checksums_into_release_state(checksums_path, "", rv);
        }
      }
    }
  }
  return verify_file_into_release_state(file_path, rv);
}

inline bool load_release_json_into_release_state(const std::string &release_json_path,
                                                 const std::string &preferred_asset,
                                                 bool auto_infer_asset,
                                                 ReleaseViewState *rv) {
  if (!rv || release_json_path.empty()) return false;
  const std::string prev_asset = rv->asset;
  rv->active = true;
  clear_parsed_release_metadata(rv);
  if (!preferred_asset.empty()) {
    rv->asset = preferred_asset;
  }
  std::string json;
  if (!read_text_file_bounded(release_json_path, 4U * 1024U * 1024U, &json)) {
    rv->status = "error";
    rv->error = "failed to read release json";
    return false;
  }
  std::vector<ReleaseAssetItem> parsed_assets;
  std::string inferred;
  bool has_downloadable = collect_release_assets_from_json(json, &parsed_assets, &inferred);
  if (rv->asset.empty() && auto_infer_asset) {
    if (!has_downloadable || inferred.empty()) {
      rv->status = "error";
      rv->error = "no downloadable asset found in release json";
      return false;
    }
    rv->asset = inferred;
  }
  if (rv->asset != prev_asset) {
    rv->expected_sha256.clear();
  }
  if (rv->asset.empty()) {
    rv->status = "error";
    rv->error = "missing --asset for --release-json";
    return false;
  }
  nhub_release_info_t info;
  if (!nhub_parse_release_json(json.c_str(), rv->asset.c_str(), &info)) {
    rv->status = "error";
    rv->error = "invalid release json or asset not found";
    return false;
  }
  rv->error.clear();
  rv->parsed = true;
  rv->tag = info.tag_name;
  rv->html_url = info.html_url;
  rv->download_url = info.download_url;
  rv->checksums_url = info.checksums_url;
  rv->asset_size = info.asset_size;
  rv->draft = info.draft;
  rv->prerelease = info.prerelease;
  rv->assets = std::move(parsed_assets);
  evaluate_release_update(rv, rv->current_version);
  recompute_release_status(rv);
  return true;
}

inline std::string format_release_summary(const ReleaseViewState &rv) {
  if (!rv.active) return "";
  std::string out;
  if (!rv.tag.empty()) {
    out += "tag=" + rv.tag;
    if (rv.draft) out += " [draft]";
    if (rv.prerelease) out += " [prerelease]";
    if (rv.update_checked) {
      out += rv.update_available ? (" [UPDATE vs " + rv.current_version + "]")
                                 : (" [up-to-date vs " + rv.current_version + "]");
    }
  }
  if (!rv.asset.empty()) {
    if (!out.empty()) out += "  ";
    out += "asset=" + rv.asset;
    if (rv.assets.size() > 1U) {
      for (size_t i = 0U; i < rv.assets.size(); i++) {
        if (rv.assets[i].name == rv.asset) {
          out += " [" + std::to_string(i + 1U) + "/" + std::to_string(rv.assets.size()) + "]";
          break;
        }
      }
    }
    if (rv.asset_size > 0U) {
      out += " (" + std::to_string(rv.asset_size) + " B)";
    }
    if (rv.file_size > 0U && rv.asset_size > 0U && rv.file_size != rv.asset_size) {
      out += " [disk: " + std::to_string(rv.file_size) + " B != " + std::to_string(rv.asset_size) + " B]";
    }
  }
  if (!rv.expected_sha256.empty()) {
    if (!out.empty()) out += "  ";
    out += "expected=" + rv.expected_sha256.substr(0U, 12) + "...";
  }
  if (!rv.actual_sha256.empty()) {
    if (!out.empty()) out += "  ";
    out += "actual=" + rv.actual_sha256.substr(0U, 12) + "...";
  }
  if (!out.empty()) out += "  ";
  out += "status=" + rv.status;
  if (!rv.error.empty()) {
    out += " (" + rv.error + ")";
  }
  return out;
}

inline std::string format_release_tooltip(const std::string &rsum, const ReleaseViewState &rv) {
  std::string tip = rsum;
  if (rv.update_checked) {
    tip += "\nCurrent version: " + rv.current_version +
           (rv.update_available ? " (update available)" : " (up to date)");
  }
  if (!rv.expected_sha256.empty()) {
    tip += "\nExpected SHA-256: " + rv.expected_sha256;
  }
  if (!rv.actual_sha256.empty()) {
    tip += "\nActual SHA-256:   " + rv.actual_sha256;
  }
  if (rv.assets.size() > 1U) {
    tip += "\nAssets (" + std::to_string(rv.assets.size()) + "):";
    for (const auto &a : rv.assets) {
      tip += "\n";
      tip += (a.name == rv.asset ? "* " : "  ");
      tip += a.name + " (" + std::to_string(a.size) + " B)";
    }
  }
  if (rv.file_size > 0U) {
    tip += "\nDisk file size: " + std::to_string(rv.file_size) + " B";
  }
  return tip;
}

inline bool release_size_matches(const ReleaseViewState &rv) {
  return rv.file_size == 0U || rv.asset_size == 0U || rv.file_size == rv.asset_size;
}

struct EmptyStateCopy {
  const char *title;
  const char *description;
};

inline EmptyStateCopy apps_empty_state_copy() {
  return {"No Ecosystem Apps Configured",
          "Load a valid apps.json registry or click Reload to inspect N2FlowJS services."};
}

inline EmptyStateCopy release_empty_state_copy() {
  return {"No Release Loaded",
          "Load a local GitHub Release JSON, SHA256SUMS.txt, or artifact file to verify checksums and SemVer."};
}

struct ReleaseKvFields {
  std::string tag = "\xE2\x80\x94";
  std::string asset_size = "\xE2\x80\x94";
  std::string disk_size = "\xE2\x80\x94";
  std::string update = "\xE2\x80\x94";
  std::string sha256_preview = "\xE2\x80\x94";
};

inline std::string format_bytes_human(uint64_t bytes) {
  if (bytes == 0U) return "\xE2\x80\x94";
  char buf[64];
  if (bytes >= 1048576ULL) {
    std::snprintf(buf, sizeof(buf), "%.2f MiB (%llu B)",
                  static_cast<double>(bytes) / 1048576.0,
                  static_cast<unsigned long long>(bytes));
  } else if (bytes >= 1024ULL) {
    std::snprintf(buf, sizeof(buf), "%.1f KiB (%llu B)",
                  static_cast<double>(bytes) / 1024.0,
                  static_cast<unsigned long long>(bytes));
  } else {
    std::snprintf(buf, sizeof(buf), "%llu B",
                  static_cast<unsigned long long>(bytes));
  }
  return buf;
}

inline ReleaseKvFields format_release_kv_fields(const ReleaseViewState &rv) {
  ReleaseKvFields kv;
  if (!rv.active) return kv;
  if (!rv.tag.empty()) {
    kv.tag = rv.tag;
    if (rv.draft) kv.tag += " [draft]";
    if (rv.prerelease) kv.tag += " [prerelease]";
  }
  if (rv.asset_size > 0U) {
    kv.asset_size = format_bytes_human(rv.asset_size);
  } else if (rv.file_size > 0U) {
    kv.asset_size = format_bytes_human(rv.file_size);
  }
  if (rv.file_size > 0U) {
    kv.disk_size = format_bytes_human(rv.file_size);
    if (!rv.actual_sha256.empty() && !release_size_matches(rv)) {
      kv.disk_size += " (!)";
    }
  }
  if (rv.update_checked) {
    kv.update = (rv.update_available ? "Update vs " : "Up to date vs ") + rv.current_version;
  } else if (!rv.current_version.empty()) {
    kv.update = rv.current_version;
  }
  if (!rv.actual_sha256.empty()) {
    kv.sha256_preview = rv.actual_sha256.substr(0U, 16U) + "...";
  } else if (!rv.expected_sha256.empty()) {
    kv.sha256_preview = "exp " + rv.expected_sha256.substr(0U, 12U) + "...";
  }
  return kv;
}

inline std::string primary_sha256_for_copy(const ReleaseViewState &rv) {
  if (!rv.active) return "";
  if (!rv.actual_sha256.empty()) return rv.actual_sha256;
  return rv.expected_sha256;
}

inline std::string format_release_sha256_block(const ReleaseViewState &rv) {
  if (!rv.active) return "";
  std::string out;
  if (!rv.expected_sha256.empty()) {
    out += "expected: " + rv.expected_sha256;
  }
  if (!rv.actual_sha256.empty()) {
    if (!out.empty()) out += "\n";
    out += "actual:   " + rv.actual_sha256;
  }
  return out;
}

enum class AppFilterMode {
  ALL = 0,
  INSTALLED = 1,
  RUNNING = 2,
};

struct AppFilterCounts {
  size_t all = 0U;
  size_t installed = 0U;
  size_t running = 0U;
};

inline int app_filter_index(AppFilterMode mode) {
  if (mode == AppFilterMode::INSTALLED) return 1;
  if (mode == AppFilterMode::RUNNING) return 2;
  return 0;
}

inline AppFilterMode parse_app_filter_index(int index) {
  if (index == 1) return AppFilterMode::INSTALLED;
  if (index == 2) return AppFilterMode::RUNNING;
  return AppFilterMode::ALL;
}

inline const char *app_filter_label(AppFilterMode mode) {
  if (mode == AppFilterMode::INSTALLED) return "Installed Only";
  if (mode == AppFilterMode::RUNNING) return "Running Only";
  return "All Apps";
}

inline const char *app_filter_chip_label(int index) {
  if (index == 1) return "Installed";
  if (index == 2) return "Running";
  return "All Apps";
}

inline const char *const *app_filter_segmented_labels(size_t *out_count = nullptr) {
  static const char *const kLabels[3] = {
      app_filter_chip_label(0),
      app_filter_chip_label(1),
      app_filter_chip_label(2),
  };
  if (out_count) *out_count = 3U;
  return kLabels;
}

inline bool app_matches_filter(size_t installed_bins, bool port_open, AppFilterMode mode) {
  if (mode == AppFilterMode::INSTALLED) return installed_bins > 0U;
  if (mode == AppFilterMode::RUNNING) return port_open;
  return true;
}

inline std::string trim_ascii_copy(const std::string &s) {
  size_t start = 0U;
  while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
    start++;
  }
  size_t end = s.size();
  while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1U]))) {
    end--;
  }
  return s.substr(start, end - start);
}

inline bool app_matches_search(const std::string &id,
                               const std::string &repo,
                               const std::string &description,
                               unsigned short port,
                               const std::string &query) {
  const std::string q = trim_ascii_copy(query);
  if (q.empty()) return true;
  std::string low_q;
  low_q.reserve(q.size());
  for (unsigned char ch : q) {
    low_q.push_back(static_cast<char>(std::tolower(ch)));
  }
  if (contains_ci(id, low_q.c_str()) ||
      contains_ci(repo, low_q.c_str()) ||
      contains_ci(description, low_q.c_str())) {
    return true;
  }
  if (port > 0U && std::to_string(port).find(low_q) != std::string::npos) {
    return true;
  }
  return false;
}

inline bool app_matches_query(size_t installed_bins,
                              bool port_open,
                              AppFilterMode mode,
                              const std::string &id,
                              const std::string &repo,
                              const std::string &description,
                              unsigned short port,
                              const std::string &query) {
  return app_matches_filter(installed_bins, port_open, mode) &&
         app_matches_search(id, repo, description, port, query);
}

inline void tally_app_filter_counts(size_t installed_bins,
                                    bool port_open,
                                    const std::string &id,
                                    const std::string &repo,
                                    const std::string &description,
                                    unsigned short port,
                                    const std::string &query,
                                    AppFilterCounts *out_counts) {
  if (!out_counts) return;
  if (!app_matches_search(id, repo, description, port, query)) return;
  out_counts->all++;
  if (app_matches_filter(installed_bins, port_open, AppFilterMode::INSTALLED)) {
    out_counts->installed++;
  }
  if (app_matches_filter(installed_bins, port_open, AppFilterMode::RUNNING)) {
    out_counts->running++;
  }
}

inline EmptyStateCopy filtered_apps_empty_state_copy(AppFilterMode mode, const std::string &query = "") {
  if (!trim_ascii_copy(query).empty()) {
    return {"No Matching Apps Found",
            "Clear the search query or switch filter to All Apps."};
  }
  if (mode == AppFilterMode::RUNNING) {
    return {"No Running Services",
            "Start an installed daemon below or switch filter to All Apps."};
  }
  if (mode == AppFilterMode::INSTALLED) {
    return {"No Installed Apps Found",
            "Set --bin-dir to your installed prefix or switch filter to All Apps."};
  }
  return apps_empty_state_copy();
}

struct ReleaseAlertCopy {
  bool visible = false;
  std::string tone = "neutral";
  std::string title;
  std::string description;
};

inline ReleaseAlertCopy format_release_alert(const ReleaseViewState &rv) {
  ReleaseAlertCopy a;
  if (!rv.active || rv.status == "none") {
    return a;
  }
  a.visible = true;
  if (rv.status == "error") {
    a.tone = "err";
    a.title = "Release Verification Error";
    a.description = !rv.error.empty()
                        ? rv.error
                        : "Check the release JSON, SHA256SUMS, or target file path and retry.";
    return a;
  }
  if (rv.status == "mismatch") {
    a.tone = "err";
    a.title = "SHA-256 Checksum Mismatch";
    a.description = "Do NOT execute " + (!rv.asset.empty() ? rv.asset : std::string("this artifact")) +
                    ": computed digest does not match SHA256SUMS.";
    return a;
  }
  if (!rv.actual_sha256.empty() && !release_size_matches(rv)) {
    a.tone = "err";
    a.title = "Downloaded Size Mismatch";
    a.description = "Artifact " + (!rv.asset.empty() ? rv.asset : std::string("file")) + " is " +
                    std::to_string(rv.file_size) + " B on disk vs " +
                    std::to_string(rv.asset_size) + " B in release metadata.";
    return a;
  }
  if (rv.status == "verified") {
    a.tone = "ok";
    a.title = "SHA-256 Verified";
    if (rv.draft) {
      a.title += " (Draft Release)";
    } else if (rv.prerelease) {
      a.title += " (Prerelease)";
    }
    a.description = "Artifact " + (!rv.asset.empty() ? rv.asset : std::string("file")) +
                    " matches the expected SHA-256 digest.";
    if (rv.update_checked && rv.update_available && !rv.tag.empty()) {
      a.description += " Update " + rv.tag + " supersedes " + rv.current_version + ".";
    } else if (rv.draft || rv.prerelease) {
      a.description += " Pre-production build; validate before rollout.";
    }
    return a;
  }
  if (rv.update_checked && rv.update_available && !rv.tag.empty()) {
    a.tone = "ok";
    a.title = "Update Available: " + rv.tag;
    a.description = "Installed " + rv.current_version + " can be updated to " + rv.tag +
                    ". Verify SHA256SUMS before launching.";
    return a;
  }
  a.tone = (rv.draft || rv.prerelease) ? "warn" : "neutral";
  if (rv.draft) {
    a.title = "Draft Release Loaded";
    a.description = "Draft metadata (" + (!rv.tag.empty() ? rv.tag : std::string("untagged")) +
                    ") is unpublished; verify SHA-256 checksums before use.";
  } else if (rv.prerelease) {
    a.title = "Prerelease Build Loaded";
    a.description = "Pre-production tag (" + (!rv.tag.empty() ? rv.tag : std::string("untagged")) +
                    ") may change; verify SHA-256 checksums before use.";
  } else if (rv.status == "expected") {
    a.title = "Expected SHA-256 Loaded";
    a.description = "Use Verify File to hash the downloaded artifact and confirm integrity.";
  } else if (rv.status == "hashed") {
    a.title = "Local SHA-256 Computed";
    a.description = "Load SHA256SUMS via Checksums to verify the computed digest.";
  } else {
    a.title = "Release Metadata Loaded";
    a.description = "Load SHA256SUMS or select Verify File to verify the selected artifact.";
  }
  return a;
}

inline bool validate_registry_manifest_file(
    const std::string &path,
    std::string *out_org,
    size_t *out_app_count,
    std::string *out_err) {
  if (out_org) out_org->clear();
  if (out_app_count) *out_app_count = 0U;
  if (out_err) out_err->clear();
  if (path.empty()) {
    if (out_err) *out_err = "empty registry path";
    return false;
  }
  if (!nhub_probe_is_regular_file(path.c_str())) {
    if (out_err) *out_err = "registry path is not a regular file";
    return false;
  }
  nhub_registry_t reg;
  if (!nhub_registry_load_file(path.c_str(), &reg)) {
    if (out_err) *out_err = "invalid registry JSON or duplicate app port";
    return false;
  }
  if (out_org) *out_org = reg.organization;
  if (out_app_count) *out_app_count = reg.app_count;
  nhub_registry_free(&reg);
  return true;
}

enum class StudioButtonRole {
  HEADER_TOOL = 0,
  APP_RELEASES = 1,
  APP_LAUNCH = 2,
  APP_START_DAEMON = 3,
  RELEASE_OPEN = 4,
  RELEASE_DOWNLOAD = 5,
  RELEASE_CHECKSUMS = 6,
  RELEASE_NEXT_ASSET = 7,
  RELEASE_COPY_SHA256 = 8,
  EMPTY_ACTION = 9,
  APP_INSTALL = 10,
  APP_CHECK = 11,
  SELF_UPDATE = 12
};

inline bool is_primary_studio_button_role(StudioButtonRole role) {
  return role == StudioButtonRole::APP_RELEASES ||
         role == StudioButtonRole::APP_LAUNCH ||
         role == StudioButtonRole::APP_START_DAEMON ||
         role == StudioButtonRole::APP_INSTALL ||
         role == StudioButtonRole::SELF_UPDATE ||
         role == StudioButtonRole::RELEASE_OPEN ||
         role == StudioButtonRole::RELEASE_DOWNLOAD;
}

inline StudioButtonRole classify_win32_button_role(
    int id,
    int open_release_id,
    int open_download_id,
    int open_checksums_id,
    int next_asset_id,
    int copy_sha256_id,
    int app_base,
    int launch_base,
    int daemon_base,
    int install_base = -1,
    int check_base = -1,
    int self_update_id = -1) {
  if (id == open_release_id) return StudioButtonRole::RELEASE_OPEN;
  if (id == open_download_id) return StudioButtonRole::RELEASE_DOWNLOAD;
  if (id == open_checksums_id) return StudioButtonRole::RELEASE_CHECKSUMS;
  if (id == next_asset_id) return StudioButtonRole::RELEASE_NEXT_ASSET;
  if (id == copy_sha256_id) return StudioButtonRole::RELEASE_COPY_SHA256;
  if (self_update_id >= 0 && id == self_update_id) return StudioButtonRole::SELF_UPDATE;
  if (id >= app_base && id < app_base + 100) return StudioButtonRole::APP_RELEASES;
  if (id >= launch_base && id < launch_base + 100) return StudioButtonRole::APP_LAUNCH;
  if (id >= daemon_base && id < daemon_base + 100) return StudioButtonRole::APP_START_DAEMON;
  if (install_base >= 0 && id >= install_base && id < install_base + 100) {
    return StudioButtonRole::APP_INSTALL;
  }
  if (check_base >= 0 && id >= check_base && id < check_base + 100) {
    return StudioButtonRole::APP_CHECK;
  }
  return StudioButtonRole::HEADER_TOOL;
}

inline const char *app_install_button_label(size_t installed_bins, size_t target_bins) {
  return (target_bins > 0U && installed_bins >= target_bins) ? "Update" : "Install";
}

struct InstallBusyCopy {
  std::string target;
  std::string badge_label;
  std::string status_banner;
};

inline InstallBusyCopy format_install_busy_copy(
    const std::string &target,
    bool is_self_update) {
  InstallBusyCopy out;
  if (is_self_update) {
    out.target = "nhub";
    out.badge_label = "Updating Hub...";
    out.status_banner = "Checking & verifying N2FlowJS/nhub GitHub Release (SHA-256)...";
    return out;
  }
  out.target = target.empty() ? std::string("app") : target;
  out.badge_label = "Installing " + out.target + "...";
  out.status_banner = "Downloading & verifying " + out.target + " from GitHub Releases...";
  return out;
}

inline bool is_app_install_busy(
    bool install_busy,
    bool is_self_update,
    const std::string &busy_target,
    const std::string &app_id) {
  return install_busy && !is_self_update && !app_id.empty() && busy_target == app_id;
}

inline std::string extract_semver_from_version_output(const std::string &output) {
  size_t i = 0U;
  while (i < output.size()) {
    while (i < output.size() &&
           (output[i] == ' ' || output[i] == '\t' || output[i] == '\r' || output[i] == '\n' ||
            output[i] == '(' || output[i] == ')' || output[i] == ',' || output[i] == ';')) {
      i++;
    }
    size_t start = i;
    while (i < output.size() &&
           output[i] != ' ' && output[i] != '\t' && output[i] != '\r' && output[i] != '\n' &&
           output[i] != '(' && output[i] != ')' && output[i] != ',' && output[i] != ';') {
      i++;
    }
    if (i <= start) continue;
    std::string tok = output.substr(start, i - start);
    if (!tok.empty() && (tok[0] == 'v' || tok[0] == 'V')) {
      tok.erase(0, 1);
    }
    if (tok.find('.') != std::string::npos && nhub_semver_is_valid(tok.c_str())) {
      return tok;
    }
  }
  return "";
}

enum class RowUpdatePhase {
  IDLE = 0,
  CHECKING = 1,
  UP_TO_DATE = 2,
  UPDATE_AVAILABLE = 3,
  NOT_INSTALLED = 4,
  UPDATING = 5,
  UPDATED = 6,
  RESTART_REQUIRED = 7,
  FAILED = 8
};

struct AppRowUpdateState {
  RowUpdatePhase phase = RowUpdatePhase::IDLE;
  std::string local_version;
  std::string latest_tag;
  std::string detail;
};

struct RowUpdateBadgeCopy {
  std::string badge;
  std::string detail;
  const char *tone = "neutral";
};

inline RowUpdateBadgeCopy format_row_update_status(
    const std::string &app_id,
    bool is_self,
    size_t installed_bins,
    size_t target_bins,
    const AppRowUpdateState &st) {
  (void)target_bins;
  RowUpdateBadgeCopy out;
  const std::string name = app_id.empty() ? (is_self ? std::string("nhub") : std::string("app")) : app_id;
  switch (st.phase) {
    case RowUpdatePhase::CHECKING:
      out.badge = "Checking...";
      out.detail = "Checking GitHub Releases for " + name + "...";
      out.tone = "warn";
      return out;
    case RowUpdatePhase::UPDATING:
      out.badge = is_self ? "Updating..." : "Installing...";
      out.detail = is_self
                       ? "Downloading & verifying N2FlowJS/nhub (SHA-256)..."
                       : ("Downloading & verifying " + name + " (SHA-256)...");
      out.tone = "warn";
      return out;
    case RowUpdatePhase::RESTART_REQUIRED:
      out.badge = "Restart Hub";
      out.detail = !st.detail.empty()
                       ? st.detail
                       : ("Updated " + name + " to " + st.latest_tag + " — restart nhub-studio.");
      out.tone = "ok";
      return out;
    case RowUpdatePhase::UPDATED:
      out.badge = "Updated";
      out.detail = !st.detail.empty()
                       ? st.detail
                       : ("Installed " + name +
                          (!st.latest_tag.empty() ? (" " + st.latest_tag) : std::string("")) +
                          " (SHA-256 verified).");
      out.tone = "ok";
      return out;
    case RowUpdatePhase::UP_TO_DATE:
      out.badge = "Up to date";
      out.detail = "Up to date: " +
                   (!st.local_version.empty() ? ("v" + st.local_version) : std::string("installed")) +
                   (!st.latest_tag.empty() ? (" (latest " + st.latest_tag + ")") : std::string(""));
      out.tone = "ok";
      return out;
    case RowUpdatePhase::UPDATE_AVAILABLE:
      out.badge = !st.latest_tag.empty() ? ("Update " + st.latest_tag) : "Update Ready";
      if (!is_self && installed_bins == 0U) {
        out.detail = "Not installed — latest release: " +
                     (!st.latest_tag.empty() ? st.latest_tag : std::string("available"));
      } else if (!st.local_version.empty() && !st.latest_tag.empty()) {
        out.detail = "Update available: v" + st.local_version + " -> " + st.latest_tag;
      } else if (!st.latest_tag.empty()) {
        out.detail = "Latest release: " + st.latest_tag + " — click Update";
      } else {
        out.detail = "Update available — click Update";
      }
      out.tone = "warn";
      return out;
    case RowUpdatePhase::NOT_INSTALLED:
      out.badge = "Not installed";
      out.detail = !st.latest_tag.empty()
                       ? ("Not installed — latest release: " + st.latest_tag)
                       : "Not installed locally — click Check or Install";
      out.tone = "neutral";
      return out;
    case RowUpdatePhase::FAILED:
      out.badge = "Error";
      out.detail = !st.detail.empty() ? st.detail : ("Update check failed for " + name + ".");
      out.tone = "err";
      return out;
    case RowUpdatePhase::IDLE:
    default:
      if (is_self) {
        out.badge = !st.local_version.empty() ? ("v" + st.local_version) : "Hub";
        out.detail = "Current " + out.badge + " (N2FlowJS/nhub) — click Check to verify updates";
        out.tone = "neutral";
        return out;
      }
      if (installed_bins == 0U) {
        out.badge = "Not installed";
        out.detail = "Not installed locally — click Check or Install";
        out.tone = "neutral";
        return out;
      }
      out.badge = !st.local_version.empty() ? ("v" + st.local_version) : "Installed";
      out.detail = (!st.local_version.empty() ? ("Installed v" + st.local_version) : "Installed locally") +
                   " — click Check to verify updates";
      out.tone = "neutral";
      return out;
  }
}

inline std::string summarize_all_updates_toast(size_t checked, size_t updates_found, size_t errors) {
  std::string msg = "Checked " + std::to_string(static_cast<unsigned long long>(checked)) +
                    (checked == 1U ? " item: " : " items: ");
  if (updates_found == 0U && errors == 0U) {
    return msg + "all up to date.";
  }
  if (updates_found > 0U) {
    msg += std::to_string(static_cast<unsigned long long>(updates_found)) +
           (updates_found == 1U ? " update available" : " updates available");
  }
  if (errors > 0U) {
    if (updates_found > 0U) msg += ", ";
    msg += std::to_string(static_cast<unsigned long long>(errors)) +
           (errors == 1U ? " check failed" : " checks failed");
  }
  msg += ".";
  return msg;
}

inline std::string format_app_install_status(
    const std::string &app_id,
    bool ok,
    const std::string &tag,
    size_t installed_bins,
    size_t target_bins,
    const std::string &install_dir,
    const std::string &err) {
  const std::string name = app_id.empty() ? std::string("app") : app_id;
  if (!ok) {
    return "Install failed for " + name + ": " +
           (!err.empty() ? err : std::string("unknown error"));
  }
  std::string msg = "Installed " + name;
  if (!tag.empty()) {
    msg += " " + tag;
  }
  msg += " (SHA-256 verified";
  if (target_bins > 0U) {
    msg += ", " + std::to_string(installed_bins) + "/" + std::to_string(target_bins) + " bins";
  }
  msg += ")";
  if (!install_dir.empty()) {
    msg += " -> " + install_dir;
  }
  return msg;
}

inline std::string format_self_update_status(
    bool ok,
    bool updated,
    bool update_available,
    const std::string &current_ver,
    const std::string &latest_tag,
    const std::string &install_dir,
    const std::string &err) {
  if (!ok) {
    return "Self-update failed: " + (!err.empty() ? err : std::string("unknown error"));
  }
  if (updated) {
    std::string msg = "Updated nhub to " + latest_tag + " (SHA-256 verified)";
    if (!install_dir.empty()) {
      msg += " -> " + install_dir;
    }
    msg += ". Restart nhub-studio to use the new version.";
    return msg;
  }
  if (update_available) {
    return "Update available for nhub: " + current_ver + " -> " + latest_tag + ".";
  }
  return "nhub v" + current_ver + " is already up to date (" +
         (!latest_tag.empty() ? latest_tag : std::string("latest")) + ").";
}

struct ReleaseAssetTableRow {
  std::string asset;
  std::string size;
  std::string state;
  bool selected = false;
};

inline size_t find_active_release_asset_index(const ReleaseViewState &rv) {
  for (size_t i = 0U; i < rv.assets.size(); i++) {
    if (rv.assets[i].name == rv.asset) return i;
  }
  return rv.assets.size();
}

inline void append_release_asset_table_rows(
    const ReleaseViewState &rv,
    size_t start,
    size_t end,
    size_t active_idx,
    std::vector<ReleaseAssetTableRow> *rows,
    int *out_selected_row) {
  if (!rows) return;
  rows->reserve(end - start);
  for (size_t i = start; i < end; i++) {
    ReleaseAssetTableRow r;
    r.asset = rv.assets[i].name;
    r.size = format_bytes_human(rv.assets[i].size);
    r.selected = (i == active_idx);
    r.state = r.selected ? "SELECTED" : "AVAILABLE";
    if (r.selected && out_selected_row) {
      *out_selected_row = static_cast<int>(rows->size());
    }
    rows->push_back(r);
  }
}

inline std::vector<ReleaseAssetTableRow> build_release_asset_table_rows(
    const ReleaseViewState &rv,
    size_t max_rows = 4U,
    int *out_selected_row = nullptr) {
  if (out_selected_row) *out_selected_row = -1;
  std::vector<ReleaseAssetTableRow> rows;
  if (rv.assets.empty() || max_rows == 0U) return rows;

  const size_t active_idx = find_active_release_asset_index(rv);
  size_t start = 0U;
  if (active_idx < rv.assets.size() && rv.assets.size() > max_rows && active_idx >= max_rows) {
    start = active_idx - max_rows + 1U;
  }
  const size_t end = (start + max_rows < rv.assets.size()) ? (start + max_rows) : rv.assets.size();
  append_release_asset_table_rows(rv, start, end, active_idx, &rows, out_selected_row);
  return rows;
}

struct ReleaseAssetPage {
  std::vector<ReleaseAssetTableRow> rows;
  std::string info;
  size_t page = 0U;
  size_t page_size = 4U;
  size_t total_assets = 0U;
  size_t total_pages = 1U;
  int selected_row = -1;
  bool can_prev = false;
  bool can_next = false;
};

inline size_t find_selected_release_asset_page(
    const ReleaseViewState &rv,
    size_t page_size = 4U) {
  const size_t eff_size = (page_size == 0U) ? 4U : page_size;
  const size_t active_idx = find_active_release_asset_index(rv);
  return (active_idx < rv.assets.size()) ? (active_idx / eff_size) : 0U;
}

inline ReleaseAssetPage paginate_release_assets(
    const ReleaseViewState &rv,
    size_t page,
    size_t page_size = 4U) {
  ReleaseAssetPage pg;
  pg.page_size = (page_size == 0U) ? 4U : page_size;
  pg.total_assets = rv.assets.size();
  pg.info = "Page 0 of 0  (0 assets)";
  if (rv.assets.empty()) return pg;

  pg.total_pages = (pg.total_assets + pg.page_size - 1U) / pg.page_size;
  pg.page = (page >= pg.total_pages) ? (pg.total_pages - 1U) : page;
  const size_t start = pg.page * pg.page_size;
  const size_t end = (start + pg.page_size < pg.total_assets) ? (start + pg.page_size) : pg.total_assets;
  const size_t active_idx = find_active_release_asset_index(rv);
  append_release_asset_table_rows(rv, start, end, active_idx, &pg.rows, &pg.selected_row);
  pg.can_prev = (pg.page > 0U);
  pg.can_next = (pg.page + 1U < pg.total_pages);
  pg.info = "Page " + std::to_string(pg.page + 1U) + " of " + std::to_string(pg.total_pages) +
            "  (" + std::to_string(start + 1U) + "-" + std::to_string(end) +
            " of " + std::to_string(pg.total_assets) + ")";
  return pg;
}

struct HubSectionCopy {
  const char *coverage_label;
  const char *search_placeholder;
  const char *filter_label;
  const char *release_divider;
  const char *release_card_title;
};

inline HubSectionCopy hub_section_copy() {
  return {
      "Ecosystem Install Coverage",
      "Search apps...",
      "Filter:",
      "RELEASE VERIFICATION",
      "Release & Checksum Verification"};
}

struct AppListItemCopy {
  std::string title;
  std::string subtitle;
  std::string badge;
  const char *tone = "neutral";
  bool selected = false;
};

inline AppListItemCopy format_app_list_item(
    const std::string &id,
    const std::string &repo,
    uint16_t port,
    bool port_open,
    size_t installed_bins,
    size_t target_bins,
    const std::string &detail) {
  AppListItemCopy item;
  const std::string safe_id = id.empty() ? std::string("app") : id;
  item.title = safe_id;
  if (!repo.empty()) {
    item.title += "  (" + repo + ")";
  }
  if (target_bins > 0U) {
    item.title += "  [" + std::to_string(installed_bins) + "/" + std::to_string(target_bins) + "]";
  }
  item.subtitle = !detail.empty() ? detail : std::string("Registered N2FlowJS service");
  if (port > 0U) {
    item.badge = ":" + std::to_string(port) + (port_open ? " ONLINE" : " OFFLINE");
  } else {
    item.badge = port_open ? "ONLINE" : "OFFLINE";
  }
  item.tone = port_open ? "ok" : "neutral";
  item.selected = port_open;
  return item;
}

inline std::string format_app_search_status(
    size_t visible,
    size_t total,
    AppFilterMode mode,
    const std::string &query) {
  const std::string q = trim_ascii_copy(query);
  std::string msg = "Showing " + std::to_string(visible) + " / " + std::to_string(total) + " apps";
  if (mode != AppFilterMode::ALL) {
    msg += std::string(" (") + app_filter_label(mode) + ")";
  }
  if (!q.empty()) {
    msg += " matching \"" + q + "\"";
  }
  msg += ".";
  return msg;
}

inline std::string format_live_probe_status(bool enabled) {
  return enabled
             ? std::string("Live localhost port probe enabled (3s interval).")
             : std::string("Live localhost port probe paused (click Reload for manual scan).");
}

inline const char *live_probe_status_tone(bool enabled) {
  return enabled ? "ok" : "warn";
}

struct HubStatusDotCopy {
  std::string label;
  const char *tone = "neutral";
};

inline HubStatusDotCopy summarize_hub_status_dot(
    bool live_probe_enabled,
    size_t total_running,
    size_t total_apps) {
  HubStatusDotCopy out;
  if (!live_probe_enabled) {
    out.label = "Probe Paused (" +
                std::to_string(static_cast<unsigned long long>(total_running)) + "/" +
                std::to_string(static_cast<unsigned long long>(total_apps)) + ")";
    out.tone = "warn";
    return out;
  }
  if (total_apps == 0U) {
    out.label = "No Apps";
    out.tone = "neutral";
    return out;
  }
  out.label = std::to_string(static_cast<unsigned long long>(total_running)) + "/" +
              std::to_string(static_cast<unsigned long long>(total_apps)) + " Online";
  out.tone = (total_running > 0U) ? "ok" : "neutral";
  return out;
}

struct HubBreadcrumbCopy {
  const char *root_label = "N2FlowJS Hub";
  std::string scope_label;
  std::string leaf_label;
};

inline HubBreadcrumbCopy format_hub_breadcrumbs(
    AppFilterMode mode,
    const std::string &query,
    const ReleaseViewState *release = nullptr) {
  HubBreadcrumbCopy out;
  out.root_label = "N2FlowJS Hub";
  out.scope_label = app_filter_label(mode);
  const std::string q = trim_ascii_copy(query);
  if (release && release->active) {
    if (!release->tag.empty()) {
      out.leaf_label = std::string("Verify: ") + release->tag;
    } else if (!release->asset.empty()) {
      out.leaf_label = std::string("Verify: ") + release->asset;
    } else {
      out.leaf_label = "Release Verification";
    }
  } else if (!q.empty()) {
    out.leaf_label = std::string("Search: ") + q;
  } else {
    out.leaf_label = "Managed Apps";
  }
  return out;
}

struct ShaAccordionCopy {
  std::string title;
  std::string summary;
  size_t digest_count = 0U;
  bool expanded = false;
};

inline ShaAccordionCopy format_sha_accordion_copy(
    bool expanded,
    const ReleaseViewState &release) {
  ShaAccordionCopy out;
  out.expanded = expanded;
  const bool has_exp = !release.expected_sha256.empty();
  const bool has_act = !release.actual_sha256.empty();
  out.digest_count = (has_exp ? 1U : 0U) + (has_act ? 1U : 0U);
  if (out.digest_count == 0U) {
    out.summary = "No digests";
  } else if (release.status == "verified") {
    out.summary = "Verified (" + std::to_string(out.digest_count) + ")";
  } else if (release.status == "mismatch") {
    out.summary = "Mismatch (" + std::to_string(out.digest_count) + ")";
  } else if (out.digest_count == 2U) {
    out.summary = "2 digests";
  } else if (has_exp) {
    out.summary = "Expected (1)";
  } else {
    out.summary = "Computed (1)";
  }
  out.title = "SHA-256 Verification Digests  [" + out.summary + "]";
  return out;
}

struct SelfUpdateStepperState {
  bool visible = false;
  const char *labels[3] = {"Check", "Verify SHA-256", "Install / Restart"};
  int states[3] = {0, 0, 0}; /* 0=PENDING, 1=ACTIVE, 2=DONE (matches nui StepState) */
};

inline SelfUpdateStepperState format_self_update_stepper(
    RowUpdatePhase phase,
    bool install_busy,
    bool busy_self_update) {
  SelfUpdateStepperState out;
  if (install_busy && busy_self_update) {
    out.visible = true;
    out.states[0] = 2;
    out.states[1] = 1;
    out.states[2] = 0;
    return out;
  }
  switch (phase) {
    case RowUpdatePhase::CHECKING:
      out.visible = true;
      out.states[0] = 1;
      out.states[1] = 0;
      out.states[2] = 0;
      return out;
    case RowUpdatePhase::UPDATE_AVAILABLE:
      out.visible = true;
      out.states[0] = 2;
      out.states[1] = 0;
      out.states[2] = 0;
      return out;
    case RowUpdatePhase::UPDATING:
      out.visible = true;
      out.states[0] = 2;
      out.states[1] = 1;
      out.states[2] = 0;
      return out;
    case RowUpdatePhase::RESTART_REQUIRED:
      out.visible = true;
      out.states[0] = 2;
      out.states[1] = 2;
      out.states[2] = 1;
      return out;
    case RowUpdatePhase::UPDATED:
    case RowUpdatePhase::UP_TO_DATE:
      out.visible = true;
      out.states[0] = 2;
      out.states[1] = 2;
      out.states[2] = 2;
      return out;
    case RowUpdatePhase::FAILED:
      out.visible = true;
      out.states[0] = 2;
      out.states[1] = 0;
      out.states[2] = 0;
      return out;
    case RowUpdatePhase::IDLE:
    case RowUpdatePhase::NOT_INSTALLED:
    default:
      out.visible = false;
      out.states[0] = 0;
      out.states[1] = 0;
      out.states[2] = 0;
      return out;
  }
}

struct HubSpinnerCopy {
  bool active = false;
  int size_px = 14;
  std::string label;
};

inline HubSpinnerCopy format_row_spinner_copy(
    RowUpdatePhase phase,
    bool install_busy,
    bool busy_this_row,
    const char *target_id) {
  HubSpinnerCopy out;
  const char *id = (target_id && target_id[0] != '\0') ? target_id : "app";
  if (phase == RowUpdatePhase::CHECKING) {
    out.active = true;
    out.size_px = 14;
    out.label = std::string("Checking ") + id + "...";
    return out;
  }
  if (phase == RowUpdatePhase::UPDATING || (install_busy && busy_this_row)) {
    out.active = true;
    out.size_px = 14;
    out.label = std::string("Verifying ") + id + " SHA-256...";
    return out;
  }
  return out;
}

enum class HubShortcutAction {
  NONE = 0,
  RELOAD,
  CHECK_UPDATES,
  FOCUS_SEARCH,
  TOGGLE_THEME,
  FILTER_ALL,
  FILTER_INSTALLED,
  FILTER_RUNNING
};

struct HubShortcutHint {
  const char *keys[2];
  size_t key_count;
  const char *label;
};

inline size_t hub_shortcut_hint_count() {
  return 4U;
}

inline const HubShortcutHint *hub_shortcut_hints() {
  static const HubShortcutHint kHints[4] = {
      {{"Ctrl", "R"}, 2U, "Reload"},
      {{"Ctrl", "U"}, 2U, "Updates"},
      {{"Ctrl", "F"}, 2U, "Search"},
      {{"Ctrl", "D"}, 2U, "Theme"},
  };
  return kHints;
}

inline HubShortcutAction resolve_hub_shortcut(
    bool ctrl,
    unsigned int key_code,
    bool is_f5 = false) {
  if (is_f5) return HubShortcutAction::RELOAD;
  if (!ctrl) return HubShortcutAction::NONE;
  if (key_code >= 'a' && key_code <= 'z') {
    key_code -= static_cast<unsigned int>('a' - 'A');
  }
  switch (key_code) {
    case 'R': return HubShortcutAction::RELOAD;
    case 'U': return HubShortcutAction::CHECK_UPDATES;
    case 'F': return HubShortcutAction::FOCUS_SEARCH;
    case 'D': return HubShortcutAction::TOGGLE_THEME;
    case '1': return HubShortcutAction::FILTER_ALL;
    case '2': return HubShortcutAction::FILTER_INSTALLED;
    case '3': return HubShortcutAction::FILTER_RUNNING;
    default: return HubShortcutAction::NONE;
  }
}

inline int shortcut_target_filter(HubShortcutAction action) {
  switch (action) {
    case HubShortcutAction::FILTER_ALL: return 0;
    case HubShortcutAction::FILTER_INSTALLED: return 1;
    case HubShortcutAction::FILTER_RUNNING: return 2;
    default: return -1;
  }
}

inline const char *format_copy_button_label(const char *idle_label, bool copied) {
  if (copied) return "Copied!";
  return (idle_label && idle_label[0] != '\0') ? idle_label : "Copy";
}

struct AppFilterTagCopy {
  std::string label;
  const char *tone;
};

inline AppFilterTagCopy format_app_filter_tag(
    AppFilterMode mode,
    size_t visible,
    size_t total) {
  AppFilterTagCopy out;
  const char *name = app_filter_chip_label(app_filter_index(mode));
  out.label = std::string(name) + ": " + std::to_string(visible) + "/" + std::to_string(total);
  if (mode == AppFilterMode::RUNNING) {
    out.tone = "ok";
  } else if (mode == AppFilterMode::INSTALLED) {
    out.tone = "warn";
  } else {
    out.tone = "neutral";
  }
  return out;
}

struct HubAppAvatarCopy {
  std::string label;
  const char *tone;
};

inline HubAppAvatarCopy format_hub_app_avatar(
    const std::string &app_id,
    const char *tone) {
  HubAppAvatarCopy out;
  if (app_id == "nhub") {
    out.label = "N Hub";
  } else if (app_id == "nbase") {
    out.label = "N Base";
  } else if (app_id == "nflow") {
    out.label = "N Flow";
  } else if (app_id == "nui") {
    out.label = "N UI";
  } else {
    out.label = app_id.empty() ? "N Hub" : app_id;
  }
  out.tone = (tone && (std::strcmp(tone, "ok") == 0 ||
                       std::strcmp(tone, "warn") == 0 ||
                       std::strcmp(tone, "err") == 0))
                 ? tone
                 : "neutral";
  return out;
}

struct HubTimelineEntry {
  std::string title;
  std::string meta;
  std::string desc;
  const char *tone;
};

inline std::vector<HubTimelineEntry> build_hub_timeline(
    size_t total_apps,
    size_t running_apps,
    bool release_verified,
    bool self_busy) {
  std::vector<HubTimelineEntry> out;
  out.reserve(3U);

  HubTimelineEntry reg;
  reg.title = "Registry";
  reg.meta = std::to_string(running_apps) + "/" + std::to_string(total_apps) + " online";
  reg.desc = (total_apps == 0U)
                 ? "No ecosystem apps registered."
                 : ((running_apps > 0U)
                        ? "Live services detected on localhost."
                        : "Registry loaded; services currently offline.");
  reg.tone = (total_apps == 0U) ? "neutral" : ((running_apps > 0U) ? "ok" : "warn");
  out.push_back(std::move(reg));

  HubTimelineEntry rel;
  rel.title = "Release SHA-256";
  rel.meta = release_verified ? "Verified" : "Unverified";
  rel.desc = release_verified
                 ? "Artifact digest matches SHA256SUMS."
                 : "Load release metadata and verify SHA-256 before running.";
  rel.tone = release_verified ? "ok" : "neutral";
  out.push_back(std::move(rel));

  HubTimelineEntry self_ev;
  self_ev.title = "Self Update";
  self_ev.meta = self_busy ? "In progress" : "Idle";
  self_ev.desc = self_busy
                     ? "Checking or verifying N2FlowJS/nhub release..."
                     : "Ready to check for nhub updates.";
  self_ev.tone = self_busy ? "warn" : "ok";
  out.push_back(std::move(self_ev));

  return out;
}

struct HubCalloutCopy {
  std::string title;
  std::string body;
  const char *tone;
};

inline HubCalloutCopy format_sha_policy_callout(bool verified, bool has_mismatch) {
  HubCalloutCopy out;
  if (has_mismatch) {
    out.title = "SHA-256 Verification Failed";
    out.body = "Do not run or install this artifact until the checksum matches SHA256SUMS.";
    out.tone = "err";
    return out;
  }
  if (verified) {
    out.title = "SHA-256 Policy Satisfied";
    out.body = "Artifact digest matches SHA256SUMS and is verified for install or launch.";
    out.tone = "ok";
    return out;
  }
  out.title = "Verify SHA-256 Before Running";
  out.body = "Load a release JSON and SHA256SUMS or verify the local file before installing or launching.";
  out.tone = "neutral";
  return out;
}

}  // namespace nhub_studio

#endif /* NHUB_STUDIO_RELEASE_HPP */
