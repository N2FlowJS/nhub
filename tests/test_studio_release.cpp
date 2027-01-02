#include "../apps/studio_release.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

#ifdef _WIN32
#include <process.h>
#define getpid_compat _getpid
#else
#include <unistd.h>
#define getpid_compat getpid
#endif

#define CHECK(cond)                                                               \
  do {                                                                            \
    if (!(cond)) {                                                                \
      std::fprintf(stderr, "CHECK failed (%s:%d): %s\n", __FILE__, __LINE__, #cond); \
      return 1;                                                                   \
    }                                                                             \
  } while (0)

static std::string make_temp_path(const char *suffix) {
  const char *tmp = std::getenv("TMPDIR");
#ifdef _WIN32
  if (!tmp || tmp[0] == '\0') tmp = std::getenv("TEMP");
#endif
  if (!tmp || tmp[0] == '\0') tmp = "/tmp";
  return std::string(tmp) + "/nhub_test_sr_" + std::to_string(static_cast<long>(getpid_compat())) + "_" + suffix;
}

static void write_file_str(const std::string &path, const std::string &content) {
  FILE *fp = std::fopen(path.c_str(), "wb");
  if (!fp) std::abort();
  size_t n = std::fwrite(content.data(), 1U, content.size(), fp);
  if (n != content.size() || std::fclose(fp) != 0) std::abort();
}

int main() {
  using namespace nhub_studio;

  std::string rel_path = make_temp_path("release.json");
  std::string sums_path = make_temp_path("SHA256SUMS.txt");
  std::string win_file = make_temp_path("nbase-v1.0.0-windows-x64-setup.exe");
  std::string lin_file = make_temp_path("nbase-v1.0.0-linux-x64.tar.gz");
  std::string other_file = make_temp_path("local-other.bin");

  write_file_str(win_file, "win-payload");
  write_file_str(lin_file, "lin-payload");
  write_file_str(other_file, "other-payload");

  char win_hex[65] = {0};
  char lin_hex[65] = {0};
  CHECK(nhub_sha256_file(win_file.c_str(), win_hex));
  CHECK(nhub_sha256_file(lin_file.c_str(), lin_hex));

  std::string sums_content =
      std::string(win_hex) + "  " + path_basename(win_file) + "\n" +
      std::string(lin_hex) + "  " + path_basename(lin_file) + "\n";
  write_file_str(sums_path, sums_content);

  std::string rel_json =
      "{\"tag_name\":\"v1.0.0\",\"draft\":false,\"prerelease\":false,"
      "\"html_url\":\"https://github.com/N2FlowJS/nbase/releases/tag/v1.0.0\","
      "\"assets\":["
      "{\"name\":\"SHA256SUMS.txt\",\"size\":128,"
      "\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v1.0.0/SHA256SUMS.txt\"},"
      "{\"name\":\"" + path_basename(win_file) + "\",\"size\":4096,"
      "\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v1.0.0/" + path_basename(win_file) + "\"},"
      "{\"name\":\"" + path_basename(lin_file) + "\",\"size\":2048,"
      "\"browser_download_url\":\"https://github.com/N2FlowJS/nbase/releases/download/v1.0.0/" + path_basename(lin_file) + "\"}"
      "]}";
  write_file_str(rel_path, rel_json);

  ReleaseViewState rv;
  CHECK(load_release_json_into_release_state(rel_path, "", true, &rv));
  CHECK(rv.active);
  CHECK(rv.parsed);
  CHECK(rv.assets.size() == 2U);
#ifdef _WIN32
  CHECK(rv.asset == path_basename(win_file));
  CHECK(rv.asset_size == 4096U);
#else
  CHECK(rv.asset == path_basename(lin_file));
  CHECK(rv.asset_size == 2048U);
#endif
  CHECK(load_checksums_into_release_state(sums_path, "", &rv));
  CHECK(rv.status == "expected");

  std::string summary1 = format_release_summary(rv);
  CHECK(summary1.find("/2]") != std::string::npos);
  std::string tip = format_release_tooltip(summary1, rv);
  CHECK(tip.find("Assets (2):") != std::string::npos);
  CHECK(tip.find("* " + rv.asset) != std::string::npos);

  /* Cycle to the other asset and verify expected SHA-256 updates cleanly. */
  const std::string first_asset = rv.asset;
  CHECK(cycle_next_release_asset(&rv, sums_path));
  CHECK(rv.asset != first_asset);
  CHECK(rv.status == "expected");
  CHECK(rv.actual_sha256.empty());
#ifdef _WIN32
  CHECK(rv.asset == path_basename(lin_file));
  CHECK(rv.asset_size == 2048U);
  CHECK(equal_hex64_ci(rv.expected_sha256.c_str(), lin_hex));
#else
  CHECK(rv.asset == path_basename(win_file));
  CHECK(rv.asset_size == 4096U);
  CHECK(equal_hex64_ci(rv.expected_sha256.c_str(), win_hex));
#endif

  /* Verify matching file for first_asset syncs asset_size, download_url, and verified status. */
  const std::string match_file = (first_asset == path_basename(win_file)) ? win_file : lin_file;
  CHECK(verify_selected_file_into_release_state(match_file, "", sums_path, &rv));
  CHECK(rv.asset == first_asset);
  CHECK(rv.status == "verified");
  CHECK(!rv.download_url.empty());

  /* Verifying an unrelated local file clears stale download_url/asset_size and computes hash. */
  CHECK(verify_selected_file_into_release_state(other_file, "", sums_path, &rv));
  CHECK(rv.asset == path_basename(other_file));
  CHECK(rv.download_url.empty());
  CHECK(rv.asset_size == 0U);
  CHECK(rv.expected_sha256.empty());
  CHECK(rv.status == "hashed");

  /* Edge cases: invalid/empty cycle calls. */
  ReleaseViewState empty_rv;
  CHECK(!cycle_next_release_asset(&empty_rv, ""));
  CHECK(!cycle_next_release_asset(nullptr, ""));
  CHECK(!select_release_asset(&rv, "missing.tar.gz", ""));

  /* SemVer update checks against parsed release tag v1.0.0. */
  ReleaseViewState upd_rv;
  upd_rv.current_version = "0.9.0";
  CHECK(load_release_json_into_release_state(rel_path, "", true, &upd_rv));
  CHECK(upd_rv.update_checked);
  CHECK(upd_rv.update_available);
  std::string upd_sum = format_release_summary(upd_rv);
  CHECK(upd_sum.find("[UPDATE vs 0.9.0]") != std::string::npos);
  CHECK(format_release_tooltip(upd_sum, upd_rv).find("(update available)") != std::string::npos);

  evaluate_release_update(&upd_rv, "1.0.0-rc.1");
  CHECK(upd_rv.update_checked);
  CHECK(upd_rv.update_available);

  evaluate_release_update(&upd_rv, "1.0.0");
  CHECK(upd_rv.update_checked);
  CHECK(!upd_rv.update_available);
  CHECK(format_release_summary(upd_rv).find("[up-to-date vs 1.0.0]") != std::string::npos);

  evaluate_release_update(&upd_rv, "not-a-semver");
  CHECK(!upd_rv.update_checked);
  CHECK(!upd_rv.update_available);

  clear_parsed_release_metadata(&upd_rv);
  CHECK(!upd_rv.update_checked);
  CHECK(!upd_rv.update_available);

  /* Install coverage percentage calculations */
  CHECK(compute_install_percent_int(0U, 0U) == 0);
  CHECK(compute_install_percent_int(1U, 4U) == 25);
  CHECK(compute_install_percent_int(2U, 3U) == 67);
  CHECK(compute_install_percent_int(5U, 5U) == 100);
  CHECK(compute_install_percent_int(7U, 5U) == 100);

  /* Status tone & badge label mapping for nui toast/badge rendering */
  CHECK(std::string(release_status_tone("verified")) == "ok");
  CHECK(std::string(release_status_tone("mismatch")) == "err");
  CHECK(std::string(release_status_tone("error")) == "err");
  CHECK(std::string(release_status_tone("expected")) == "neutral");
  CHECK(std::string(release_status_tone("hashed")) == "neutral");
  CHECK(std::string(release_status_tone("pending")) == "neutral");
  CHECK(std::string(release_status_tone("none")) == "neutral");

  CHECK(std::string(release_status_badge_label("verified")) == "VERIFIED");
  CHECK(std::string(release_status_badge_label("mismatch")) == "MISMATCH");
  CHECK(std::string(release_status_badge_label("error")) == "ERROR");
  CHECK(std::string(release_status_badge_label("expected")) == "EXPECTED");
  CHECK(std::string(release_status_badge_label("hashed")) == "HASHED");
  CHECK(std::string(release_status_badge_label("pending")) == "PENDING");
  CHECK(std::string(release_status_badge_label("none")) == "IDLE");

  CHECK(std::string(action_result_tone(true)) == "ok");
  CHECK(std::string(action_result_tone(false)) == "err");

  const EmptyStateCopy ac = apps_empty_state_copy();
  const EmptyStateCopy rc_empty = release_empty_state_copy();
  CHECK(ac.title != nullptr && ac.title[0] != '\0');
  CHECK(ac.description != nullptr && ac.description[0] != '\0');
  CHECK(rc_empty.title != nullptr && rc_empty.title[0] != '\0');
  CHECK(rc_empty.description != nullptr && rc_empty.description[0] != '\0');

  /* Release metadata Key-Value fields formatting */
  ReleaseViewState inactive_rv;
  const ReleaseKvFields inactive_kv = format_release_kv_fields(inactive_rv);
  CHECK(inactive_kv.tag == "\xE2\x80\x94");
  CHECK(inactive_kv.asset_size == "\xE2\x80\x94");
  CHECK(inactive_kv.update == "\xE2\x80\x94");
  CHECK(inactive_kv.sha256_preview == "\xE2\x80\x94");

  CHECK(format_bytes_human(0U) == "\xE2\x80\x94");
  CHECK(format_bytes_human(512U) == "512 B");
  CHECK(format_bytes_human(2048U) == "2.0 KiB (2048 B)");
  CHECK(format_bytes_human(2U * 1048576U) == "2.00 MiB (2097152 B)");

  ReleaseViewState meta_rv = rv;
  meta_rv.draft = true;
  meta_rv.prerelease = true;
  meta_rv.asset_size = 4096U;
  evaluate_release_update(&meta_rv, "0.9.0");
  meta_rv.actual_sha256.clear();
  meta_rv.expected_sha256 = win_hex;
  const ReleaseKvFields meta_exp_kv = format_release_kv_fields(meta_rv);
  CHECK(meta_exp_kv.tag == "v1.0.0 [draft] [prerelease]");
  CHECK(meta_exp_kv.asset_size == "4.0 KiB (4096 B)");
  CHECK(meta_exp_kv.update == "Update vs 0.9.0");
  CHECK(meta_exp_kv.sha256_preview == std::string("exp ") + std::string(win_hex).substr(0U, 12U) + "...");

  meta_rv.actual_sha256 = win_hex;
  evaluate_release_update(&meta_rv, "1.0.0");
  const ReleaseKvFields meta_act_kv = format_release_kv_fields(meta_rv);
  CHECK(meta_act_kv.update == "Up to date vs 1.0.0");
  CHECK(meta_act_kv.sha256_preview == std::string(win_hex).substr(0U, 16U) + "...");

  /* SHA-256 verification digest block & copy target helper */
  CHECK(format_release_sha256_block(inactive_rv).empty());
  CHECK(primary_sha256_for_copy(inactive_rv).empty());

  meta_rv.actual_sha256.clear();
  meta_rv.expected_sha256 = win_hex;
  CHECK(format_release_sha256_block(meta_rv) == std::string("expected: ") + win_hex);
  CHECK(primary_sha256_for_copy(meta_rv) == win_hex);

  meta_rv.actual_sha256 = lin_hex;
  CHECK(format_release_sha256_block(meta_rv) ==
        std::string("expected: ") + win_hex + "\nactual:   " + lin_hex);
  CHECK(primary_sha256_for_copy(meta_rv) == lin_hex);

  meta_rv.expected_sha256.clear();
  CHECK(format_release_sha256_block(meta_rv) == std::string("actual:   ") + lin_hex);
  CHECK(primary_sha256_for_copy(meta_rv) == lin_hex);

  /* App filter mode helpers */
  CHECK(parse_app_filter_index(-1) == AppFilterMode::ALL);
  CHECK(parse_app_filter_index(0) == AppFilterMode::ALL);
  CHECK(parse_app_filter_index(1) == AppFilterMode::INSTALLED);
  CHECK(parse_app_filter_index(2) == AppFilterMode::RUNNING);
  CHECK(parse_app_filter_index(99) == AppFilterMode::ALL);

  CHECK(std::string(app_filter_label(AppFilterMode::ALL)) == "All Apps");
  CHECK(std::string(app_filter_label(AppFilterMode::INSTALLED)) == "Installed Only");
  CHECK(std::string(app_filter_label(AppFilterMode::RUNNING)) == "Running Only");

  CHECK(app_matches_filter(0U, false, AppFilterMode::ALL));
  CHECK(!app_matches_filter(0U, false, AppFilterMode::INSTALLED));
  CHECK(app_matches_filter(2U, false, AppFilterMode::INSTALLED));
  CHECK(!app_matches_filter(2U, false, AppFilterMode::RUNNING));
  CHECK(app_matches_filter(0U, true, AppFilterMode::RUNNING));

  const EmptyStateCopy fr = filtered_apps_empty_state_copy(AppFilterMode::RUNNING);
  const EmptyStateCopy fi = filtered_apps_empty_state_copy(AppFilterMode::INSTALLED);
  const EmptyStateCopy fa = filtered_apps_empty_state_copy(AppFilterMode::ALL);
  CHECK(std::string(fr.title) == "No Running Services");
  CHECK(std::string(fi.title) == "No Installed Apps Found");
  CHECK(std::string(fa.title) == apps_empty_state_copy().title);

  /* Release alert banner formatting helpers */
  CHECK(!format_release_alert(inactive_rv).visible);

  ReleaseViewState err_rv;
  err_rv.active = true;
  err_rv.status = "error";
  err_rv.error = "missing --asset for --release-json";
  const ReleaseAlertCopy err_al = format_release_alert(err_rv);
  CHECK(err_al.visible);
  CHECK(err_al.tone == "err");
  CHECK(err_al.title == "Release Verification Error");
  CHECK(err_al.description == "missing --asset for --release-json");

  ReleaseViewState mis_rv;
  mis_rv.active = true;
  mis_rv.asset = "nbase-linux.tar.gz";
  mis_rv.status = "mismatch";
  const ReleaseAlertCopy mis_al = format_release_alert(mis_rv);
  CHECK(mis_al.visible);
  CHECK(mis_al.tone == "err");
  CHECK(mis_al.title == "SHA-256 Checksum Mismatch");
  CHECK(mis_al.description.find("nbase-linux.tar.gz") != std::string::npos);

  ReleaseViewState ver_al_rv = rv;
  ver_al_rv.status = "verified";
  ver_al_rv.draft = false;
  ver_al_rv.prerelease = false;
  ver_al_rv.asset = "nbase-linux.tar.gz";
  evaluate_release_update(&ver_al_rv, "0.9.0");
  const ReleaseAlertCopy ver_al = format_release_alert(ver_al_rv);
  CHECK(ver_al.visible);
  CHECK(ver_al.tone == "ok");
  CHECK(ver_al.title == "SHA-256 Verified");
  CHECK(ver_al.description.find("Update v1.0.0 supersedes 0.9.0") != std::string::npos);

  ReleaseViewState draft_rv = upd_rv;
  draft_rv.status = "pending";
  draft_rv.draft = true;
  draft_rv.update_checked = false;
  draft_rv.update_available = false;
  const ReleaseAlertCopy draft_al = format_release_alert(draft_rv);
  CHECK(draft_al.visible);
  CHECK(draft_al.tone == "warn");
  CHECK(draft_al.title == "Draft Release Loaded");

  ReleaseViewState pre_rv = draft_rv;
  pre_rv.draft = false;
  pre_rv.prerelease = true;
  const ReleaseAlertCopy pre_al = format_release_alert(pre_rv);
  CHECK(pre_al.visible);
  CHECK(pre_al.tone == "warn");
  CHECK(pre_al.title == "Prerelease Build Loaded");

  /* App search & combined query helpers */
  CHECK(app_matches_search("nbase", "N2FlowJS/nbase", "Hybrid vector DB", 1307, ""));
  CHECK(app_matches_search("nbase", "N2FlowJS/nbase", "Hybrid vector DB", 1307, "  NBASE  "));
  CHECK(app_matches_search("nflow", "N2FlowJS/nflow", "AI Gateway", 3000, "gateway"));
  CHECK(app_matches_search("nbase", "N2FlowJS/nbase", "Hybrid vector DB", 1307, "1307"));
  CHECK(!app_matches_search("nbase", "N2FlowJS/nbase", "Hybrid vector DB", 1307, "missing"));

  CHECK(app_matches_query(1U, false, AppFilterMode::INSTALLED, "nbase", "N2FlowJS/nbase", "Vector DB", 1307, "nbase"));
  CHECK(!app_matches_query(0U, false, AppFilterMode::INSTALLED, "nbase", "N2FlowJS/nbase", "Vector DB", 1307, "nbase"));
  CHECK(!app_matches_query(1U, false, AppFilterMode::INSTALLED, "nbase", "N2FlowJS/nbase", "Vector DB", 1307, "nflow"));

  const EmptyStateCopy fs = filtered_apps_empty_state_copy(AppFilterMode::ALL, "zzz");
  CHECK(std::string(fs.title) == "No Matching Apps Found");

  /* Interactive registry manifest validation */
  const std::string valid_reg = make_temp_path("reg_valid.json");
  write_file_str(
      valid_reg,
      "{\"organization\":\"TestOrg\",\"apps\":[{"
      "\"id\":\"demo\",\"repo\":\"N2FlowJS/nbase\",\"default_port\":1999,"
      "\"description\":\"Demo\",\"linux_bins\":[\"demo\"],\"windows_bins\":[\"demo.exe\"]}]}");
  std::string reg_org, reg_err;
  size_t reg_cnt = 0U;
  CHECK(validate_registry_manifest_file(valid_reg, &reg_org, &reg_cnt, &reg_err));
  CHECK(reg_org == "TestOrg" && reg_cnt == 1U && reg_err.empty());

  const std::string bad_reg = make_temp_path("reg_bad.json");
  write_file_str(bad_reg, "{bad_json");
  CHECK(!validate_registry_manifest_file(bad_reg, &reg_org, &reg_cnt, &reg_err));
  CHECK(reg_err == "invalid registry JSON or duplicate app port");
  const std::string tmp_dir = valid_reg.substr(0U, valid_reg.find_last_of('/'));
  CHECK(!validate_registry_manifest_file(tmp_dir, &reg_org, &reg_cnt, &reg_err));
  CHECK(reg_err == "registry path is not a regular file");
  CHECK(!validate_registry_manifest_file("", &reg_org, &reg_cnt, &reg_err));
  CHECK(reg_err == "empty registry path");

  /* Cross-platform button role & Win32 classification parity */
  CHECK(is_primary_studio_button_role(StudioButtonRole::APP_RELEASES));
  CHECK(is_primary_studio_button_role(StudioButtonRole::APP_LAUNCH));
  CHECK(is_primary_studio_button_role(StudioButtonRole::APP_START_DAEMON));
  CHECK(is_primary_studio_button_role(StudioButtonRole::APP_INSTALL));
  CHECK(is_primary_studio_button_role(StudioButtonRole::RELEASE_OPEN));
  CHECK(is_primary_studio_button_role(StudioButtonRole::RELEASE_DOWNLOAD));
  CHECK(!is_primary_studio_button_role(StudioButtonRole::HEADER_TOOL));
  CHECK(!is_primary_studio_button_role(StudioButtonRole::RELEASE_CHECKSUMS));
  CHECK(!is_primary_studio_button_role(StudioButtonRole::RELEASE_NEXT_ASSET));
  CHECK(!is_primary_studio_button_role(StudioButtonRole::RELEASE_COPY_SHA256));
  CHECK(!is_primary_studio_button_role(StudioButtonRole::EMPTY_ACTION));

  CHECK(classify_win32_button_role(103, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::RELEASE_OPEN);
  CHECK(classify_win32_button_role(107, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::RELEASE_DOWNLOAD);
  CHECK(classify_win32_button_role(108, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::RELEASE_CHECKSUMS);
  CHECK(classify_win32_button_role(109, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::RELEASE_NEXT_ASSET);
  CHECK(classify_win32_button_role(110, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::RELEASE_COPY_SHA256);
  CHECK(classify_win32_button_role(202, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::APP_RELEASES);
  CHECK(classify_win32_button_role(301, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::APP_LAUNCH);
  CHECK(classify_win32_button_role(451, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::APP_START_DAEMON);
  CHECK(classify_win32_button_role(602, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::APP_INSTALL);
  CHECK(classify_win32_button_role(101, 103, 107, 108, 109, 110, 200, 300, 450, 600) == StudioButtonRole::HEADER_TOOL);

  CHECK(std::strcmp(app_install_button_label(0U, 0U), "Install") == 0);
  CHECK(std::strcmp(app_install_button_label(0U, 5U), "Install") == 0);
  CHECK(std::strcmp(app_install_button_label(3U, 5U), "Install") == 0);
  CHECK(std::strcmp(app_install_button_label(5U, 5U), "Update") == 0);

  CHECK(format_app_install_status("nbase", true, "v1.36.0", 5U, 5U, "/tmp/nbase", "") ==
        "Installed nbase v1.36.0 (SHA-256 verified, 5/5 bins) -> /tmp/nbase");
  CHECK(format_app_install_status("nflow", false, "", 0U, 4U, "", "SHA-256 checksum mismatch") ==
        "Install failed for nflow: SHA-256 checksum mismatch");

  CHECK(format_self_update_status(true, false, false, "0.1.2", "v0.1.2", "/tmp/nhub", "") ==
        "nhub v0.1.2 is already up to date (v0.1.2).");
  CHECK(format_self_update_status(true, false, true, "0.1.2", "v0.1.3", "/tmp/nhub", "") ==
        "Update available for nhub: 0.1.2 -> v0.1.3.");
  CHECK(format_self_update_status(true, true, true, "0.1.2", "v0.1.3", "/tmp/nhub", "") ==
        "Updated nhub to v0.1.3 (SHA-256 verified) -> /tmp/nhub. Restart nhub-studio to use the new version.");
  CHECK(format_self_update_status(false, false, false, "0.1.2", "", "", "SHA-256 mismatch") ==
        "Self-update failed: SHA-256 mismatch");

  /* Release assets table rows & sliding active window */
  {
    ReleaseViewState empty_rv;
    int sel = 99;
    CHECK(build_release_asset_table_rows(empty_rv, 4U, &sel).empty());
    CHECK(sel == -1);

    ReleaseViewState multi_rv;
    for (int k = 0; k < 5; k++) {
      ReleaseAssetItem item;
      item.name = "asset-" + std::to_string(k) + ".zip";
      item.size = static_cast<uint64_t>(1024 * (k + 1));
      multi_rv.assets.push_back(item);
    }
    multi_rv.asset = "asset-1.zip";
    auto w1 = build_release_asset_table_rows(multi_rv, 3U, &sel);
    CHECK(w1.size() == 3U && sel == 1);
    CHECK(w1[0].asset == "asset-0.zip" && w1[0].state == "AVAILABLE" && !w1[0].selected);
    CHECK(w1[1].asset == "asset-1.zip" && w1[1].state == "SELECTED" && w1[1].selected);
    CHECK(w1[2].asset == "asset-2.zip" && w1[2].size == "3.0 KiB (3072 B)");

    multi_rv.asset = "asset-4.zip";
    auto w2 = build_release_asset_table_rows(multi_rv, 3U, &sel);
    CHECK(w2.size() == 3U && sel == 2);
    CHECK(w2[0].asset == "asset-2.zip" && w2[2].asset == "asset-4.zip" && w2[2].selected);

    /* Release assets pagination & selected-asset page lookup */
    const auto p_empty = paginate_release_assets(empty_rv, 2U, 4U);
    CHECK(p_empty.rows.empty() && p_empty.total_assets == 0U && !p_empty.can_prev && !p_empty.can_next);
    CHECK(p_empty.selected_row == -1 && p_empty.info == "Page 0 of 0  (0 assets)");

    CHECK(find_selected_release_asset_page(multi_rv, 3U) == 1U);
    const auto p0 = paginate_release_assets(multi_rv, 0U, 3U);
    CHECK(p0.page == 0U && p0.total_pages == 2U && p0.total_assets == 5U);
    CHECK(p0.rows.size() == 3U && !p0.can_prev && p0.can_next && p0.selected_row == -1);
    CHECK(p0.info == "Page 1 of 2  (1-3 of 5)");
    CHECK(p0.rows[0].asset == "asset-0.zip" && p0.rows[2].asset == "asset-2.zip");

    const auto p1 = paginate_release_assets(multi_rv, 99U, 3U);
    CHECK(p1.page == 1U && p1.rows.size() == 2U && p1.can_prev && !p1.can_next);
    CHECK(p1.selected_row == 1 && p1.info == "Page 2 of 2  (4-5 of 5)");
    CHECK(p1.rows[0].asset == "asset-3.zip" && p1.rows[1].asset == "asset-4.zip" && p1.rows[1].selected);

    const auto p_zero = paginate_release_assets(multi_rv, 0U, 0U);
    CHECK(p_zero.page_size == 4U && p_zero.rows.size() == 4U);
  }

  /* Shared Studio section copy strings */
  {
    const HubSectionCopy sec = hub_section_copy();
    CHECK(sec.coverage_label && std::string(sec.coverage_label) == "Ecosystem Install Coverage");
    CHECK(sec.search_placeholder && std::string(sec.search_placeholder) == "Search apps...");
    CHECK(sec.filter_label && std::string(sec.filter_label) == "Filter:");
    CHECK(sec.release_divider && std::string(sec.release_divider) == "RELEASE VERIFICATION");
    CHECK(sec.release_card_title && std::string(sec.release_card_title) == "Release & Checksum Verification");
  }

  /* Release disk size telemetry and size-mismatch alert/KV coverage */
  {
    ReleaseViewState s_rv;
    CHECK(load_release_json_into_release_state(rel_path, path_basename(lin_file), false, &s_rv));
    CHECK(verify_file_into_release_state(lin_file, &s_rv));
    CHECK(s_rv.file_size == 11U && s_rv.asset_size == 2048U);
    CHECK(!release_size_matches(s_rv));
    const ReleaseKvFields skv = format_release_kv_fields(s_rv);
    CHECK(skv.asset_size == "2.0 KiB (2048 B)");
    CHECK(skv.disk_size == "11 B (!)");
    const std::string ssum = format_release_summary(s_rv);
    CHECK(ssum.find("[disk: 11 B != 2048 B]") != std::string::npos);
    CHECK(format_release_tooltip(ssum, s_rv).find("Disk file size: 11 B") != std::string::npos);
    const ReleaseAlertCopy sal = format_release_alert(s_rv);
    CHECK(sal.visible && sal.tone == "err" && sal.title == "Downloaded Size Mismatch");

    s_rv.asset_size = 11U;
    CHECK(release_size_matches(s_rv));
    CHECK(format_release_summary(s_rv).find("[disk:") == std::string::npos);
    const ReleaseKvFields mkv = format_release_kv_fields(s_rv);
    CHECK(mkv.asset_size == "11 B" && mkv.disk_size == "11 B");
  }

  /* Shared App Card list-item formatting */
  {
    const AppListItemCopy running = format_app_list_item(
        "nbase", "N2FlowJS/nbase", 1307U, true, 3U, 4U, "Vector & table engine");
    CHECK(running.title == "nbase  (N2FlowJS/nbase)  [3/4]");
    CHECK(running.subtitle == "Vector & table engine");
    CHECK(running.badge == ":1307 ONLINE");
    CHECK(std::strcmp(running.tone, "ok") == 0);
    CHECK(running.selected);

    const AppListItemCopy fallback = format_app_list_item("", "", 0U, false, 0U, 0U, "");
    CHECK(fallback.title == "app");
    CHECK(fallback.subtitle == "Registered N2FlowJS service");
    CHECK(fallback.badge == "OFFLINE");
    CHECK(std::strcmp(fallback.tone, "neutral") == 0);
    CHECK(!fallback.selected);
  }

  /* Shared App Search & Filter Chip telemetry */
  {
    CHECK(format_app_search_status(2U, 4U, AppFilterMode::ALL, " nbase ") ==
          "Showing 2 / 4 apps matching \"nbase\".");
    CHECK(format_app_search_status(1U, 4U, AppFilterMode::RUNNING, "") ==
          "Showing 1 / 4 apps (Running Only).");
    CHECK(format_app_search_status(0U, 4U, AppFilterMode::INSTALLED, "xyz") ==
          "Showing 0 / 4 apps (Installed Only) matching \"xyz\".");

    CHECK(app_filter_index(AppFilterMode::ALL) == 0);
    CHECK(app_filter_index(AppFilterMode::INSTALLED) == 1);
    CHECK(app_filter_index(AppFilterMode::RUNNING) == 2);
    CHECK(std::strcmp(app_filter_chip_label(0), "All Apps") == 0);
    CHECK(std::strcmp(app_filter_chip_label(1), "Installed") == 0);
    CHECK(std::strcmp(app_filter_chip_label(2), "Running") == 0);
    CHECK(std::strcmp(app_filter_chip_label(99), "All Apps") == 0);

    AppFilterCounts counts;
    tally_app_filter_counts(2U, true, "nbase", "N2FlowJS/nbase", "Vector DB", 1307U, "", &counts);
    tally_app_filter_counts(1U, false, "nflow", "N2FlowJS/nflow", "AI Gateway", 8080U, "", &counts);
    tally_app_filter_counts(0U, false, "nui", "N2FlowJS/nui", "Design System", 0U, "", &counts);
    CHECK(counts.all == 3U);
    CHECK(counts.installed == 2U);
    CHECK(counts.running == 1U);

    AppFilterCounts filtered;
    tally_app_filter_counts(2U, true, "nbase", "N2FlowJS/nbase", "Vector DB", 1307U, " nflow ", &filtered);
    tally_app_filter_counts(1U, false, "nflow", "N2FlowJS/nflow", "AI Gateway", 8080U, " nflow ", &filtered);
    CHECK(filtered.all == 1U);
    CHECK(filtered.installed == 1U);
    CHECK(filtered.running == 0U);

    CHECK(format_live_probe_status(true) == "Live localhost port probe enabled (3s interval).");
    CHECK(format_live_probe_status(false) ==
          "Live localhost port probe paused (click Reload for manual scan).");
    CHECK(std::strcmp(live_probe_status_tone(true), "ok") == 0);
    CHECK(std::strcmp(live_probe_status_tone(false), "warn") == 0);

    const auto dot_empty = summarize_hub_status_dot(true, 0U, 0U);
    CHECK(dot_empty.label == "No Apps");
    CHECK(std::strcmp(dot_empty.tone, "neutral") == 0);

    const auto dot_idle = summarize_hub_status_dot(true, 0U, 2U);
    CHECK(dot_idle.label == "0/2 Online");
    CHECK(std::strcmp(dot_idle.tone, "neutral") == 0);

    const auto dot_on = summarize_hub_status_dot(true, 1U, 2U);
    CHECK(dot_on.label == "1/2 Online");
    CHECK(std::strcmp(dot_on.tone, "ok") == 0);

    const auto dot_paused = summarize_hub_status_dot(false, 1U, 2U);
    CHECK(dot_paused.label == "Probe Paused (1/2)");
    CHECK(std::strcmp(dot_paused.tone, "warn") == 0);

    const auto busy_app = format_install_busy_copy("nbase", false);
    CHECK(busy_app.target == "nbase");
    CHECK(busy_app.badge_label == "Installing nbase...");
    CHECK(busy_app.status_banner == "Downloading & verifying nbase from GitHub Releases...");

    const auto busy_empty = format_install_busy_copy("", false);
    CHECK(busy_empty.target == "app");
    CHECK(busy_empty.badge_label == "Installing app...");

    const auto busy_hub = format_install_busy_copy("ignored", true);
    CHECK(busy_hub.target == "nhub");
    CHECK(busy_hub.badge_label == "Updating Hub...");
    CHECK(busy_hub.status_banner ==
          "Checking & verifying N2FlowJS/nhub GitHub Release (SHA-256)...");

    CHECK(is_app_install_busy(true, false, "nbase", "nbase"));
    CHECK(!is_app_install_busy(true, false, "nbase", "nflow"));
    CHECK(!is_app_install_busy(true, true, "nhub", "nbase"));
    CHECK(!is_app_install_busy(false, false, "nbase", "nbase"));

    /* Local version parsing & per-row update status formatting */
    CHECK(extract_semver_from_version_output("nbase-cli 1.35.54\n") == "1.35.54");
    CHECK(extract_semver_from_version_output("nflowd v2.4.35 (release)\n") == "2.4.35");
    CHECK(extract_semver_from_version_output("nhub-studio v0.1.2-rc.1") == "0.1.2-rc.1");
    CHECK(extract_semver_from_version_output("no version here").empty());

    AppRowUpdateState rst;
    rst.local_version = "0.1.2";
    const auto self_idle = format_row_update_status("nhub", true, 2U, 2U, rst);
    CHECK(self_idle.badge == "v0.1.2");
    CHECK(std::strcmp(self_idle.tone, "neutral") == 0);
    CHECK(self_idle.detail.find("N2FlowJS/nhub") != std::string::npos);

    rst.phase = RowUpdatePhase::CHECKING;
    const auto self_chk = format_row_update_status("nhub", true, 2U, 2U, rst);
    CHECK(self_chk.badge == "Checking...");
    CHECK(std::strcmp(self_chk.tone, "warn") == 0);

    rst.phase = RowUpdatePhase::UPDATE_AVAILABLE;
    rst.latest_tag = "v0.1.3";
    const auto self_upd = format_row_update_status("nhub", true, 2U, 2U, rst);
    CHECK(self_upd.badge == "Update v0.1.3");
    CHECK(self_upd.detail == "Update available: v0.1.2 -> v0.1.3");
    CHECK(std::strcmp(self_upd.tone, "warn") == 0);

    rst.phase = RowUpdatePhase::RESTART_REQUIRED;
    rst.detail.clear();
    const auto self_done = format_row_update_status("nhub", true, 2U, 2U, rst);
    CHECK(self_done.badge == "Restart Hub");
    CHECK(std::strcmp(self_done.tone, "ok") == 0);

    AppRowUpdateState app_st;
    app_st.phase = RowUpdatePhase::UP_TO_DATE;
    app_st.local_version = "1.35.54";
    app_st.latest_tag = "v1.35.54";
    const auto app_ok = format_row_update_status("nbase", false, 5U, 5U, app_st);
    CHECK(app_ok.badge == "Up to date");
    CHECK(app_ok.detail == "Up to date: v1.35.54 (latest v1.35.54)");
    CHECK(std::strcmp(app_ok.tone, "ok") == 0);

    app_st.phase = RowUpdatePhase::FAILED;
    app_st.detail = "timeout";
    const auto app_err = format_row_update_status("nflow", false, 0U, 4U, app_st);
    CHECK(app_err.badge == "Error");
    CHECK(app_err.detail == "timeout");
    CHECK(std::strcmp(app_err.tone, "err") == 0);

    CHECK(summarize_all_updates_toast(3U, 0U, 0U) == "Checked 3 items: all up to date.");
    CHECK(summarize_all_updates_toast(3U, 1U, 0U) == "Checked 3 items: 1 update available.");
    CHECK(summarize_all_updates_toast(3U, 2U, 1U) == "Checked 3 items: 2 updates available, 1 check failed.");

    const auto bc_def = format_hub_breadcrumbs(AppFilterMode::ALL, "", nullptr);
    CHECK(std::strcmp(bc_def.root_label, "N2FlowJS Hub") == 0);
    CHECK(bc_def.scope_label == "All Apps");
    CHECK(bc_def.leaf_label == "Managed Apps");

    const auto bc_srch = format_hub_breadcrumbs(AppFilterMode::INSTALLED, "  nbase ", nullptr);
    CHECK(bc_srch.scope_label == "Installed Only");
    CHECK(bc_srch.leaf_label == "Search: nbase");

    ReleaseViewState r_bc;
    r_bc.active = true;
    r_bc.tag = "v1.35.54";
    const auto bc_rel = format_hub_breadcrumbs(AppFilterMode::RUNNING, "ignored", &r_bc);
    CHECK(bc_rel.scope_label == "Running Only");
    CHECK(bc_rel.leaf_label == "Verify: v1.35.54");

    r_bc.tag.clear();
    r_bc.asset = "nbase.tar.gz";
    const auto bc_asset = format_hub_breadcrumbs(AppFilterMode::ALL, "", &r_bc);
    CHECK(bc_asset.leaf_label == "Verify: nbase.tar.gz");

    /* SHA-256 collapsible accordion copy formatting */
    ReleaseViewState sha_rv;
    const auto sha_empty = format_sha_accordion_copy(false, sha_rv);
    CHECK(!sha_empty.expanded && sha_empty.digest_count == 0U);
    CHECK(sha_empty.summary == "No digests");
    CHECK(sha_empty.title.find("No digests") != std::string::npos);

    sha_rv.active = true;
    sha_rv.expected_sha256 = win_hex;
    sha_rv.status = "expected";
    const auto sha_exp = format_sha_accordion_copy(false, sha_rv);
    CHECK(sha_exp.digest_count == 1U && sha_exp.summary == "Expected (1)");

    sha_rv.expected_sha256.clear();
    sha_rv.actual_sha256 = lin_hex;
    sha_rv.status = "hashed";
    const auto sha_act = format_sha_accordion_copy(true, sha_rv);
    CHECK(sha_act.expanded && sha_act.digest_count == 1U && sha_act.summary == "Computed (1)");

    sha_rv.expected_sha256 = win_hex;
    sha_rv.actual_sha256 = win_hex;
    sha_rv.status = "verified";
    const auto sha_ver = format_sha_accordion_copy(true, sha_rv);
    CHECK(sha_ver.digest_count == 2U && sha_ver.summary == "Verified (2)");
    CHECK(sha_ver.title.find("Verified (2)") != std::string::npos);

    sha_rv.actual_sha256 = lin_hex;
    sha_rv.status = "mismatch";
    const auto sha_mis = format_sha_accordion_copy(false, sha_rv);
    CHECK(sha_mis.digest_count == 2U && sha_mis.summary == "Mismatch (2)");

    sha_rv.status = "pending";
    const auto sha_two = format_sha_accordion_copy(false, sha_rv);
    CHECK(sha_two.digest_count == 2U && sha_two.summary == "2 digests");

    /* Self-update 3-step stepper mapping (0=PENDING, 1=ACTIVE, 2=DONE) */
    const auto stp_idle = format_self_update_stepper(RowUpdatePhase::IDLE, false, false);
    CHECK(!stp_idle.visible && stp_idle.states[0] == 0 && stp_idle.states[1] == 0 && stp_idle.states[2] == 0);
    CHECK(std::string(stp_idle.labels[0]) == "Check");
    CHECK(std::string(stp_idle.labels[1]) == "Verify SHA-256");
    CHECK(std::string(stp_idle.labels[2]) == "Install / Restart");

    const auto stp_not_inst = format_self_update_stepper(RowUpdatePhase::NOT_INSTALLED, false, false);
    CHECK(!stp_not_inst.visible);

    const auto stp_other_busy = format_self_update_stepper(RowUpdatePhase::IDLE, true, false);
    CHECK(!stp_other_busy.visible);

    const auto stp_chk = format_self_update_stepper(RowUpdatePhase::CHECKING, false, false);
    CHECK(stp_chk.visible && stp_chk.states[0] == 1 && stp_chk.states[1] == 0 && stp_chk.states[2] == 0);

    const auto stp_avail = format_self_update_stepper(RowUpdatePhase::UPDATE_AVAILABLE, false, false);
    CHECK(stp_avail.visible && stp_avail.states[0] == 2 && stp_avail.states[1] == 0 && stp_avail.states[2] == 0);

    const auto stp_upd = format_self_update_stepper(RowUpdatePhase::UPDATING, false, false);
    CHECK(stp_upd.visible && stp_upd.states[0] == 2 && stp_upd.states[1] == 1 && stp_upd.states[2] == 0);

    const auto stp_busy = format_self_update_stepper(RowUpdatePhase::IDLE, true, true);
    CHECK(stp_busy.visible && stp_busy.states[0] == 2 && stp_busy.states[1] == 1 && stp_busy.states[2] == 0);

    const auto stp_rst = format_self_update_stepper(RowUpdatePhase::RESTART_REQUIRED, false, false);
    CHECK(stp_rst.visible && stp_rst.states[0] == 2 && stp_rst.states[1] == 2 && stp_rst.states[2] == 1);

    const auto stp_done = format_self_update_stepper(RowUpdatePhase::UPDATED, false, false);
    CHECK(stp_done.visible && stp_done.states[0] == 2 && stp_done.states[1] == 2 && stp_done.states[2] == 2);

    const auto stp_ok = format_self_update_stepper(RowUpdatePhase::UP_TO_DATE, false, false);
    CHECK(stp_ok.visible && stp_ok.states[0] == 2 && stp_ok.states[1] == 2 && stp_ok.states[2] == 2);

    const auto stp_err = format_self_update_stepper(RowUpdatePhase::FAILED, false, false);
    CHECK(stp_err.visible && stp_err.states[0] == 2 && stp_err.states[1] == 0 && stp_err.states[2] == 0);

    /* Per-row & self-update activity spinner state mapping */
    const auto sp_idle = format_row_spinner_copy(RowUpdatePhase::IDLE, false, false, "nbase");
    CHECK(!sp_idle.active && sp_idle.label.empty());

    const auto sp_chk = format_row_spinner_copy(RowUpdatePhase::CHECKING, false, false, "nflow");
    CHECK(sp_chk.active && sp_chk.size_px == 14 && sp_chk.label == "Checking nflow...");

    const auto sp_upd = format_row_spinner_copy(RowUpdatePhase::UPDATING, false, false, "nhub");
    CHECK(sp_upd.active && sp_upd.label == "Verifying nhub SHA-256...");

    const auto sp_busy = format_row_spinner_copy(RowUpdatePhase::IDLE, true, true, "");
    CHECK(sp_busy.active && sp_busy.label == "Verifying app SHA-256...");

    const auto sp_other = format_row_spinner_copy(RowUpdatePhase::IDLE, true, false, "nbase");
    CHECK(!sp_other.active);

    /* Shared Kbd shortcut hint & resolver mapping */
    const HubShortcutHint *hints = hub_shortcut_hints();
    CHECK(hub_shortcut_hint_count() == 4U);
    CHECK(hints != nullptr);
    CHECK(std::strcmp(hints[0].label, "Reload") == 0);
    CHECK(std::strcmp(hints[1].label, "Updates") == 0);
    CHECK(std::strcmp(hints[2].label, "Search") == 0);
    CHECK(std::strcmp(hints[3].label, "Theme") == 0);

    CHECK(resolve_hub_shortcut(false, 'r', false) == HubShortcutAction::NONE);
    CHECK(resolve_hub_shortcut(false, 0U, true) == HubShortcutAction::RELOAD);
    CHECK(resolve_hub_shortcut(true, 'r', false) == HubShortcutAction::RELOAD);
    CHECK(resolve_hub_shortcut(true, 'U', false) == HubShortcutAction::CHECK_UPDATES);
    CHECK(resolve_hub_shortcut(true, 'f', false) == HubShortcutAction::FOCUS_SEARCH);
    CHECK(resolve_hub_shortcut(true, 'D', false) == HubShortcutAction::TOGGLE_THEME);
    CHECK(resolve_hub_shortcut(true, '1', false) == HubShortcutAction::FILTER_ALL);
    CHECK(resolve_hub_shortcut(true, '2', false) == HubShortcutAction::FILTER_INSTALLED);
    CHECK(resolve_hub_shortcut(true, '3', false) == HubShortcutAction::FILTER_RUNNING);
    CHECK(resolve_hub_shortcut(true, '9', false) == HubShortcutAction::NONE);
    CHECK(shortcut_target_filter(HubShortcutAction::FILTER_ALL) == 0);
    CHECK(shortcut_target_filter(HubShortcutAction::FILTER_INSTALLED) == 1);
    CHECK(shortcut_target_filter(HubShortcutAction::FILTER_RUNNING) == 2);
    CHECK(shortcut_target_filter(HubShortcutAction::RELOAD) == -1);

    /* Shared CopyButton label helper */
    CHECK(std::strcmp(format_copy_button_label("Copy SHA-256", false), "Copy SHA-256") == 0);
    CHECK(std::strcmp(format_copy_button_label("Copy SHA-256", true), "Copied!") == 0);
    CHECK(std::strcmp(format_copy_button_label("Copy", false), "Copy") == 0);
    CHECK(std::strcmp(format_copy_button_label(nullptr, false), "Copy") == 0);
    CHECK(std::strcmp(format_copy_button_label("", false), "Copy") == 0);
    CHECK(std::strcmp(format_copy_button_label(nullptr, true), "Copied!") == 0);

    /* Shared Tag filter summary helper */
    const auto ft_all = format_app_filter_tag(AppFilterMode::ALL, 3U, 3U);
    CHECK(ft_all.label == "All Apps: 3/3" && std::strcmp(ft_all.tone, "neutral") == 0);
    const auto ft_inst = format_app_filter_tag(AppFilterMode::INSTALLED, 2U, 3U);
    CHECK(ft_inst.label == "Installed: 2/3" && std::strcmp(ft_inst.tone, "warn") == 0);
    const auto ft_run = format_app_filter_tag(AppFilterMode::RUNNING, 1U, 3U);
    CHECK(ft_run.label == "Running: 1/3" && std::strcmp(ft_run.tone, "ok") == 0);

    /* Shared Avatar helper */
    const auto av_hub = format_hub_app_avatar("nhub", "ok");
    CHECK(av_hub.label == "N Hub" && std::strcmp(av_hub.tone, "ok") == 0);
    const auto av_base = format_hub_app_avatar("nbase", "warn");
    CHECK(av_base.label == "N Base" && std::strcmp(av_base.tone, "warn") == 0);
    const auto av_flow = format_hub_app_avatar("nflow", "err");
    CHECK(av_flow.label == "N Flow" && std::strcmp(av_flow.tone, "err") == 0);
    const auto av_fb = format_hub_app_avatar("", "invalid");
    CHECK(av_fb.label == "N Hub" && std::strcmp(av_fb.tone, "neutral") == 0);

    /* Shared SegmentedControl labels helper */
    size_t seg_cnt = 0U;
    const char *const *seg_lbls = app_filter_segmented_labels(&seg_cnt);
    CHECK(seg_cnt == 3U && seg_lbls != nullptr);
    CHECK(std::strcmp(seg_lbls[0], "All Apps") == 0);
    CHECK(std::strcmp(seg_lbls[1], "Installed") == 0);
    CHECK(std::strcmp(seg_lbls[2], "Running") == 0);

    /* Shared Timeline helper */
    const auto tl_empty = build_hub_timeline(0U, 0U, false, false);
    CHECK(tl_empty.size() == 3U);
    CHECK(tl_empty[0].title == "Registry" && tl_empty[0].meta == "0/0 online" && std::strcmp(tl_empty[0].tone, "neutral") == 0);
    CHECK(tl_empty[1].title == "Release SHA-256" && tl_empty[1].meta == "Unverified" && std::strcmp(tl_empty[1].tone, "neutral") == 0);
    CHECK(tl_empty[2].title == "Self Update" && tl_empty[2].meta == "Idle" && std::strcmp(tl_empty[2].tone, "ok") == 0);

    const auto tl_active = build_hub_timeline(3U, 2U, true, true);
    CHECK(tl_active.size() == 3U);
    CHECK(tl_active[0].meta == "2/3 online" && std::strcmp(tl_active[0].tone, "ok") == 0);
    CHECK(tl_active[1].meta == "Verified" && std::strcmp(tl_active[1].tone, "ok") == 0);
    CHECK(tl_active[2].meta == "In progress" && std::strcmp(tl_active[2].tone, "warn") == 0);

    const auto tl_offline = build_hub_timeline(2U, 0U, false, false);
    CHECK(tl_offline[0].meta == "0/2 online" && std::strcmp(tl_offline[0].tone, "warn") == 0);

    /* Shared Callout SHA-256 policy helper */
    const auto co_neutral = format_sha_policy_callout(false, false);
    CHECK(std::strcmp(co_neutral.tone, "neutral") == 0);
    CHECK(co_neutral.title == "Verify SHA-256 Before Running");
    CHECK(co_neutral.body.find("SHA256SUMS") != std::string::npos);

    const auto co_ok = format_sha_policy_callout(true, false);
    CHECK(std::strcmp(co_ok.tone, "ok") == 0);
    CHECK(co_ok.title == "SHA-256 Policy Satisfied");

    const auto co_err = format_sha_policy_callout(false, true);
    CHECK(std::strcmp(co_err.tone, "err") == 0);
    CHECK(co_err.title == "SHA-256 Verification Failed");

    const auto co_err_wins = format_sha_policy_callout(true, true);
    CHECK(std::strcmp(co_err_wins.tone, "err") == 0);
    CHECK(co_err_wins.title == "SHA-256 Verification Failed");
  }

  std::remove(valid_reg.c_str());
  std::remove(bad_reg.c_str());
  std::remove(rel_path.c_str());
  std::remove(sums_path.c_str());
  std::remove(win_file.c_str());
  std::remove(lin_file.c_str());
  std::remove(other_file.c_str());
  return 0;
}
