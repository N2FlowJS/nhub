#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "nhub.h"
#include "../src/app_installer.h"
#include "../src/app_probe.h"
#include "../src/port_probe.h"
#include "../src/release_internal.h"
#include "../src/semver_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void print_usage(void) {
  printf("nhub-cli v%s — N2FlowJS Central Hub & Updater\n", NHUB_VERSION_STR);
  printf("Usage:\n");
  printf("  nhub-cli list [--registry <apps.json>] [--json]\n");
  printf("                                             List managed N2FlowJS apps\n");
  printf("  nhub-cli info <app-id> [--registry <apps.json>] [--json]\n");
  printf("                                             Show details for a managed app\n");
  printf("  nhub-cli registry [apps.json] [--json]     Load & validate JSON app registry\n");
  printf("  nhub-cli check <app> <cur> --latest <ver> [--registry <apps.json>] [--json]\n");
  printf("                                             Check if update is available for app\n");
  printf("  nhub-cli status [<apps.json> <bin-dir> | --registry <apps.json> --bin-dir <dir>] [--json]\n");
  printf("                                             Check installed binaries & live localhost ports\n");
  printf("  nhub-cli cmp <a> <b> [--json]              Compare two semver strings\n");
  printf("  nhub-cli sha256 <file> [--json]            Compute SHA-256 digest of a file\n");
  printf("  nhub-cli verify <file> <hex|SHA256SUMS> [--json]\n");
  printf("                                             Verify file against hex or SHA256SUMS.txt\n");
  printf("  nhub-cli release-urls <app|repo> <tag> <asset> [--registry <apps.json>] [--json]\n");
  printf("                                             Build validated GitHub Release URLs\n");
  printf("  nhub-cli api-url <app|repo> [tag] [--registry <apps.json>] [--json]\n");
  printf("                                             Build GitHub Releases API URL\n");
  printf("  nhub-cli parse-release <release.json> <asset> [--json]\n");
  printf("                                             Extract release tag & verified asset URLs\n");
  printf("  nhub-cli release-assets <release.json> [--json]\n");
  printf("                                             List all validated assets in a release JSON\n");
  printf("  nhub-cli inspect-release <app|repo> <release.json> [<asset>] <SHA256SUMS> <file> [--auto-asset] [--verify-size] [--registry <apps.json>] [--json]\n");
  printf("                                             Dry-run release metadata + SHA-256 verification\n");
  printf("  nhub-cli install <app-id> [--tag <ver>] [--dir <prefix>] [--registry <apps.json>] [--json]\n");
  printf("                                             Download, SHA-256 verify & install app from GitHub Releases\n");
  printf("  nhub-cli self-update [--check] [--force] [--tag <ver>] [--dir <prefix>] [--json]\n");
  printf("                                             Check & update nhub itself from GitHub Releases (SHA-256 verified)\n");
  printf("  nhub-cli --version                         Print version\n");
}

static bool is_hex64(const char *s) {
  if (!s || strlen(s) != NHUB_SHA256_HEX_LEN) {
    return false;
  }
  for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
    if (!isxdigit((unsigned char)s[i])) {
      return false;
    }
  }
  return true;
}

static bool equal_hex64_ci(const char *a, const char *b) {
  if (!is_hex64(a) || !is_hex64(b)) {
    return false;
  }
  unsigned char diff = 0U;
  for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
    diff |= (unsigned char)(tolower((unsigned char)a[i]) ^ tolower((unsigned char)b[i]));
  }
  return diff == 0U;
}

static const char *path_basename(const char *path) {
  if (!path) {
    return "";
  }
  const char *slash = strrchr(path, '/');
  const char *bslash = strrchr(path, '\\');
  const char *sep = slash;
  if (bslash && (!sep || bslash > sep)) {
    sep = bslash;
  }
  return sep ? (sep + 1) : path;
}

static void json_escape_print(const char *s) {
  putchar('"');
  if (s) {
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
      unsigned char c = *p;
      switch (c) {
        case '"':
          fputs("\\\"", stdout);
          break;
        case '\\':
          fputs("\\\\", stdout);
          break;
        case '\b':
          fputs("\\b", stdout);
          break;
        case '\f':
          fputs("\\f", stdout);
          break;
        case '\n':
          fputs("\\n", stdout);
          break;
        case '\r':
          fputs("\\r", stdout);
          break;
        case '\t':
          fputs("\\t", stdout);
          break;
        default:
          if (c < 0x20U) {
            printf("\\u%04x", (unsigned int)c);
          } else {
            putchar((int)c);
          }
          break;
      }
    }
  }
  putchar('"');
}

static char *read_small_text_file(const char *path) {
  if (!path || path[0] == '\0') {
    return NULL;
  }
#ifdef _WIN32
  struct _stat sb;
  if (_stat(path, &sb) != 0 || (sb.st_mode & _S_IFMT) != _S_IFREG) {
    return NULL;
  }
#else
  struct stat sb;
  if (stat(path, &sb) != 0 || !S_ISREG(sb.st_mode)) {
    return NULL;
  }
#endif
  FILE *fp = fopen(path, "rb");
  if (!fp) {
    return NULL;
  }
  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return NULL;
  }
  long sz = ftell(fp);
  if (sz < 0 || sz > 1048576L || fseek(fp, 0, SEEK_SET) != 0) {
    fclose(fp);
    return NULL;
  }
  char *buf = malloc((size_t)sz + 1U);
  if (!buf) {
    fclose(fp);
    return NULL;
  }
  size_t nr = (sz > 0L) ? fread(buf, 1U, (size_t)sz, fp) : 0U;
  fclose(fp);
  if (nr != (size_t)sz) {
    free(buf);
    return NULL;
  }
  buf[nr] = '\0';
  return buf;
}

static bool cli_extract_flags_ex(
    int argc,
    char **argv,
    int max_pos,
    int *out_pargc,
    const char **pargv,
    const char **out_reg_path,
    bool *out_json_mode,
    const char **out_latest,
    const char **out_bin_dir,
    bool *out_auto_asset,
    bool *out_verify_size) {
  int pc = 0;
  if (out_reg_path) *out_reg_path = NULL;
  if (out_json_mode) *out_json_mode = false;
  if (out_latest) *out_latest = NULL;
  if (out_bin_dir) *out_bin_dir = NULL;
  if (out_auto_asset) *out_auto_asset = false;
  if (out_verify_size) *out_verify_size = false;
  for (int i = 2; i < argc; i++) {
    const char *a = argv[i];
    if (out_json_mode && strcmp(a, "--json") == 0) {
      *out_json_mode = true;
    } else if (out_auto_asset && strcmp(a, "--auto-asset") == 0) {
      *out_auto_asset = true;
    } else if (out_verify_size && strcmp(a, "--verify-size") == 0) {
      *out_verify_size = true;
    } else if (out_reg_path && strcmp(a, "--registry") == 0) {
      if (i + 1 >= argc || argv[i + 1][0] == '\0') {
        fprintf(stderr, "Missing or empty value for --registry\n");
        return false;
      }
      *out_reg_path = argv[++i];
    } else if (out_latest && strcmp(a, "--latest") == 0) {
      if (i + 1 >= argc || argv[i + 1][0] == '\0') {
        fprintf(stderr, "Missing or empty value for --latest\n");
        return false;
      }
      *out_latest = argv[++i];
    } else if (out_bin_dir && strcmp(a, "--bin-dir") == 0) {
      if (i + 1 >= argc || argv[i + 1][0] == '\0') {
        fprintf(stderr, "Missing or empty value for --bin-dir\n");
        return false;
      }
      *out_bin_dir = argv[++i];
    } else if (a[0] == '-') {
      fprintf(stderr, "Unknown option: %s\n", a);
      return false;
    } else if (pc < max_pos) {
      pargv[pc++] = a;
    } else {
      fprintf(stderr, "Unexpected argument: %s\n", a);
      return false;
    }
  }
  *out_pargc = pc;
  return true;
}

static bool cli_extract_flags(
    int argc,
    char **argv,
    int max_pos,
    int *out_pargc,
    const char **pargv,
    const char **out_reg_path,
    bool *out_json_mode,
    const char **out_latest,
    const char **out_bin_dir) {
  return cli_extract_flags_ex(
      argc, argv, max_pos, out_pargc, pargv, out_reg_path, out_json_mode, out_latest, out_bin_dir, NULL, NULL);
}

static bool cli_resolve_app(
    const char *app_or_repo,
    const char *reg_path,
    bool allow_raw_repo,
    nhub_registry_app_t *out_app) {
  memset(out_app, 0, sizeof(*out_app));
  if (!app_or_repo || app_or_repo[0] == '\0') {
    return false;
  }
  if (reg_path) {
    nhub_registry_t reg;
    if (!nhub_registry_load_file(reg_path, &reg)) {
      fprintf(stderr, "Failed to load or validate registry: %s\n", reg_path);
      return false;
    }
    const nhub_registry_app_t *found = nhub_registry_find(&reg, app_or_repo);
    if (found) {
      *out_app = *found;
      nhub_registry_free(&reg);
      return true;
    }
    nhub_registry_free(&reg);
  }
  const nhub_app_entry_t *builtin = nhub_find_app(app_or_repo);
  if (builtin) {
    snprintf(out_app->id, sizeof(out_app->id), "%s", builtin->id);
    snprintf(out_app->repo, sizeof(out_app->repo), "%s", builtin->repo);
    out_app->default_port = builtin->default_port;
    snprintf(out_app->description, sizeof(out_app->description), "%s", builtin->summary);
    return true;
  }
  if (allow_raw_repo && nhub_valid_repo(app_or_repo)) {
    snprintf(out_app->id, sizeof(out_app->id), "%s", app_or_repo);
    snprintf(out_app->repo, sizeof(out_app->repo), "%s", app_or_repo);
    return true;
  }
  return false;
}

int main(int argc, char **argv) {
  if (argc >= 2 && (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0 ||
                    strcmp(argv[1], "version") == 0)) {
    printf("nhub-cli %s\n", NHUB_VERSION_STR);
    return 0;
  }
  if (argc >= 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
    print_usage();
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "list") == 0) {
    const char *reg_path = NULL;
    bool json_mode = false;
    int pargc = 0;
    const char *pargv[1];
    if (!cli_extract_flags(argc, argv, 0, &pargc, pargv, &reg_path, &json_mode, NULL, NULL)) {
      return 1;
    }
    if (reg_path) {
      nhub_registry_t reg;
      if (!nhub_registry_load_file(reg_path, &reg)) {
        fprintf(stderr, "Failed to load or validate registry: %s\n", reg_path);
        return 1;
      }
      if (json_mode) {
        putchar('[');
        for (size_t i = 0U; i < reg.app_count; i++) {
          const nhub_registry_app_t *a = &reg.apps[i];
          if (i > 0U) putchar(',');
          fputs("{\"id\":", stdout);
          json_escape_print(a->id);
          fputs(",\"repo\":", stdout);
          json_escape_print(a->repo);
          printf(",\"default_port\":%u,\"summary\":", (unsigned int)a->default_port);
          json_escape_print(a->description);
          putchar('}');
        }
        fputs("]\n", stdout);
      } else {
        for (size_t i = 0U; i < reg.app_count; i++) {
          const nhub_registry_app_t *a = &reg.apps[i];
          printf("%-8s  %-16s  :%u  %s\n",
                 a->id, a->repo, (unsigned int)a->default_port, a->description);
        }
      }
      nhub_registry_free(&reg);
      return 0;
    }
    size_t n = 0U;
    const nhub_app_entry_t *apps = nhub_builtin_apps(&n);
    if (json_mode) {
      putchar('[');
      for (size_t i = 0U; i < n; i++) {
        if (i > 0U) {
          putchar(',');
        }
        fputs("{\"id\":", stdout);
        json_escape_print(apps[i].id);
        fputs(",\"repo\":", stdout);
        json_escape_print(apps[i].repo);
        printf(",\"default_port\":%u,\"summary\":", (unsigned int)apps[i].default_port);
        json_escape_print(apps[i].summary);
        putchar('}');
      }
      fputs("]\n", stdout);
    } else {
      for (size_t i = 0U; i < n; i++) {
        printf("%-8s  %-16s  :%u  %s\n",
               apps[i].id, apps[i].repo, (unsigned int)apps[i].default_port, apps[i].summary);
      }
    }
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "info") == 0) {
    const char *reg_path = NULL;
    bool json_mode = false;
    int pargc = 0;
    const char *pargv[1];
    if (!cli_extract_flags(argc, argv, 1, &pargc, pargv, &reg_path, &json_mode, NULL, NULL) || pargc != 1) {
      if (pargc != 1) fprintf(stderr, "Usage: nhub-cli info <app-id> [--registry <apps.json>] [--json]\n");
      return 1;
    }
    nhub_registry_app_t app;
    if (!cli_resolve_app(pargv[0], reg_path, false, &app)) {
      fprintf(stderr, "Unknown app: %s\n", pargv[0]);
      return 1;
    }
    if (json_mode) {
      fputs("{\"id\":", stdout);
      json_escape_print(app.id);
      fputs(",\"repo\":", stdout);
      json_escape_print(app.repo);
      printf(",\"default_port\":%u,\"summary\":", (unsigned int)app.default_port);
      json_escape_print(app.description);
      fputs("}\n", stdout);
    } else {
      printf("id=%s\nrepo=%s\ndefault_port=%u\nsummary=%s\n",
             app.id, app.repo, (unsigned int)app.default_port, app.description);
    }
    return 0;
  }
  if ((argc == 4 || (argc == 5 && strcmp(argv[4], "--json") == 0)) &&
      strcmp(argv[1], "cmp") == 0) {
    const bool json_mode = (argc == 5);
    if (!nhub_semver_is_valid(argv[2]) || !nhub_semver_is_valid(argv[3])) {
      fprintf(stderr, "Invalid semver argument\n");
      return 1;
    }
    int c = nhub_cmp_semver(argv[2], argv[3]);
    if (json_mode) {
      fputs("{\"a\":", stdout);
      json_escape_print(argv[2]);
      fputs(",\"b\":", stdout);
      json_escape_print(argv[3]);
      printf(",\"cmp\":%d,\"update_available\":%s}\n", c, (c < 0) ? "true" : "false");
    } else {
      printf("%d\n", c);
    }
    return 0;
  }
  if ((argc == 3 || (argc == 4 && strcmp(argv[3], "--json") == 0)) &&
      strcmp(argv[1], "sha256") == 0) {
    const bool json_mode = (argc == 4);
    char hex[65];
    if (!nhub_sha256_file(argv[2], hex)) {
      fprintf(stderr, "Failed to hash file: %s\n", argv[2]);
      return 1;
    }
    if (json_mode) {
      fputs("{\"file\":", stdout);
      json_escape_print(argv[2]);
      fputs(",\"sha256\":", stdout);
      json_escape_print(hex);
      fputs("}\n", stdout);
    } else {
      printf("%s  %s\n", hex, argv[2]);
    }
    return 0;
  }
  if ((argc == 4 || (argc == 5 && strcmp(argv[4], "--json") == 0)) &&
      strcmp(argv[1], "verify") == 0) {
    const bool json_mode = (argc == 5);
    const char *file_path = argv[2];
    const char *target = argv[3];
    char expected[65];
    if (is_hex64(target)) {
      memcpy(expected, target, 65U);
    } else {
      char *sums = read_small_text_file(target);
      if (!sums) {
        fprintf(stderr, "Failed to read checksums file: %s\n", target);
        return 1;
      }
      const char *base = path_basename(file_path);
      bool found = nhub_lookup_sha256sums(sums, base, expected);
      free(sums);
      if (!found) {
        fprintf(stderr, "Asset '%s' not found in %s\n", base, target);
        return 1;
      }
    }
    char actual[65];
    if (!nhub_sha256_file(file_path, actual)) {
      fprintf(stderr, "Failed to hash file: %s\n", file_path);
      return 1;
    }
    bool verified = equal_hex64_ci(actual, expected);
    if (json_mode) {
      fputs("{\"file\":", stdout);
      json_escape_print(file_path);
      fputs(",\"expected_sha256\":", stdout);
      json_escape_print(expected);
      fputs(",\"actual_sha256\":", stdout);
      json_escape_print(actual);
      fputs(",\"status\":", stdout);
      json_escape_print(verified ? "verified" : "mismatch");
      fputs("}\n", stdout);
    } else if (verified) {
      printf("OK: %s (%s)\n", file_path, actual);
    } else {
      fprintf(stderr, "SHA-256 verification failed for %s\n", file_path);
    }
    return verified ? 0 : 1;
  }
  if (argc >= 2 && strcmp(argv[1], "api-url") == 0) {
    const char *reg_path = NULL;
    bool json_mode = false;
    int pargc = 0;
    const char *pargv[2];
    if (!cli_extract_flags(argc, argv, 2, &pargc, pargv, &reg_path, &json_mode, NULL, NULL) || pargc < 1) {
      fprintf(stderr, "Invalid api-url arguments\n");
      return 1;
    }
    const char *tag = (pargc == 2) ? pargv[1] : NULL;
    nhub_registry_app_t app;
    if (!cli_resolve_app(pargv[0], reg_path, true, &app)) {
      fprintf(stderr, "Invalid api-url parameters\n");
      return 1;
    }
    char api_url[512];
    if (!nhub_build_api_release_url(app.repo, tag, api_url, sizeof(api_url))) {
      fprintf(stderr, "Invalid api-url parameters\n");
      return 1;
    }
    if (json_mode) {
      fputs("{\"repo\":", stdout);
      json_escape_print(app.repo);
      fputs(",\"tag\":", stdout);
      if (tag) {
        json_escape_print(tag);
      } else {
        fputs("null", stdout);
      }
      fputs(",\"api_url\":", stdout);
      json_escape_print(api_url);
      fputs("}\n", stdout);
    } else {
      printf("%s\n", api_url);
    }
    return 0;
  }
  if ((argc == 4 || (argc == 5 && strcmp(argv[4], "--json") == 0)) &&
      strcmp(argv[1], "parse-release") == 0) {
    const bool json_mode = (argc == 5);
    char *json_text = read_small_text_file(argv[2]);
    if (!json_text) {
      fprintf(stderr, "Failed to read release JSON: %s\n", argv[2]);
      return 1;
    }
    nhub_release_info_t info;
    bool ok = nhub_parse_release_json(json_text, argv[3], &info);
    free(json_text);
    if (!ok) {
      fprintf(stderr, "Invalid release JSON or asset '%s' not found\n", argv[3]);
      return 1;
    }
    if (json_mode) {
      fputs("{\"tag\":", stdout);
      json_escape_print(info.tag_name);
      printf(",\"draft\":%s,\"prerelease\":%s,\"html_url\":",
             info.draft ? "true" : "false",
             info.prerelease ? "true" : "false");
      json_escape_print(info.html_url);
      fputs(",\"download\":", stdout);
      json_escape_print(info.download_url);
      fputs(",\"checksums\":", stdout);
      json_escape_print(info.checksums_url);
      printf(",\"asset_size\":%llu}\n", (unsigned long long)info.asset_size);
    } else {
      printf("tag=%s\ndraft=%s\nprerelease=%s\nhtml_url=%s\ndownload=%s\nchecksums=%s\nasset_size=%llu\n",
             info.tag_name,
             info.draft ? "true" : "false",
             info.prerelease ? "true" : "false",
             info.html_url,
             info.download_url,
             info.checksums_url,
             (unsigned long long)info.asset_size);
    }
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "release-assets") == 0) {
    bool json_mode = false;
    int pargc = 0;
    const char *pargv[1];
    if (!cli_extract_flags(argc, argv, 1, &pargc, pargv, NULL, &json_mode, NULL, NULL) || pargc != 1) {
      fprintf(stderr, "Usage: nhub-cli release-assets <release.json> [--json]\n");
      return 1;
    }
    char *json_text = read_small_text_file(pargv[0]);
    if (!json_text) {
      fprintf(stderr, "Failed to read release JSON: %s\n", pargv[0]);
      return 1;
    }
    nhub_release_assets_info_t info;
    bool ok = nhub_parse_release_assets(json_text, &info);
    free(json_text);
    if (!ok) {
      fprintf(stderr, "Invalid release JSON or unsafe asset metadata\n");
      return 1;
    }
    if (json_mode) {
      fputs("{\"tag\":", stdout);
      json_escape_print(info.tag_name);
      printf(",\"draft\":%s,\"prerelease\":%s,\"html_url\":",
             info.draft ? "true" : "false",
             info.prerelease ? "true" : "false");
      json_escape_print(info.html_url);
      printf(",\"asset_count\":%llu,\"assets\":[", (unsigned long long)info.asset_count);
      for (size_t i = 0U; i < info.asset_count; i++) {
        const nhub_release_asset_t *a = &info.assets[i];
        fputs(i == 0U ? "{\"name\":" : ",{\"name\":", stdout);
        json_escape_print(a->name);
        printf(",\"size\":%llu,\"download_url\":", (unsigned long long)a->size);
        json_escape_print(a->download_url);
        putchar('}');
      }
      fputs("]}\n", stdout);
    } else {
      printf("tag=%s\ndraft=%s\nprerelease=%s\nhtml_url=%s\nassets=%llu\n",
             info.tag_name,
             info.draft ? "true" : "false",
             info.prerelease ? "true" : "false",
             info.html_url,
             (unsigned long long)info.asset_count);
      for (size_t i = 0U; i < info.asset_count; i++) {
        const nhub_release_asset_t *a = &info.assets[i];
        printf("%s\tsize=%llu\turl=%s\n",
               a->name, (unsigned long long)a->size, a->download_url);
      }
    }
    nhub_release_assets_free(&info);
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "release-urls") == 0) {
    const char *reg_path = NULL;
    bool json_mode = false;
    int pargc = 0;
    const char *pargv[3];
    if (!cli_extract_flags(argc, argv, 3, &pargc, pargv, &reg_path, &json_mode, NULL, NULL) || pargc != 3) {
      fprintf(stderr, "Invalid release parameters\n");
      return 1;
    }
    nhub_registry_app_t app;
    if (!cli_resolve_app(pargv[0], reg_path, true, &app)) {
      fprintf(stderr, "Invalid release parameters\n");
      return 1;
    }
    char rel[512], dl[512], sums[512];
    if (!nhub_build_release_urls(app.repo, pargv[1], pargv[2], rel, sizeof(rel), dl, sizeof(dl), sums, sizeof(sums))) {
      fprintf(stderr, "Invalid release parameters\n");
      return 1;
    }
    if (json_mode) {
      printf("{\"repo\":");
      json_escape_print(app.repo);
      printf(",\"tag\":");
      json_escape_print(pargv[1]);
      printf(",\"asset\":");
      json_escape_print(pargv[2]);
      printf(",\"release\":");
      json_escape_print(rel);
      printf(",\"download\":");
      json_escape_print(dl);
      printf(",\"checksums\":");
      json_escape_print(sums);
      printf("}\n");
    } else {
      printf("release=%s\ndownload=%s\nchecksums=%s\n", rel, dl, sums);
    }
    return 0;
  }
  if (argc >= 2 && argc <= 4 && strcmp(argv[1], "registry") == 0) {
    bool json_mode = false;
    const char *path = "registry/apps.json";
    if (argc == 3) {
      if (strcmp(argv[2], "--json") == 0) {
        json_mode = true;
      } else if (argv[2][0] == '-') {
        fprintf(stderr, "Unknown option: %s\n", argv[2]);
        return 1;
      } else {
        path = argv[2];
      }
    } else if (argc == 4) {
      if (strcmp(argv[3], "--json") != 0 || argv[2][0] == '-') {
        fprintf(stderr, "Invalid registry arguments\n");
        return 1;
      }
      path = argv[2];
      json_mode = true;
    }
    nhub_registry_t reg;
    if (!nhub_registry_load_file(path, &reg)) {
      fprintf(stderr, "Failed to load or validate registry: %s\n", path);
      return 1;
    }
    if (json_mode) {
      printf("{\"organization\":");
      json_escape_print(reg.organization);
      printf(",\"app_count\":%llu,\"apps\":[", (unsigned long long)reg.app_count);
      for (size_t i = 0U; i < reg.app_count; i++) {
        const nhub_registry_app_t *a = &reg.apps[i];
        printf("%s{\"id\":", i == 0U ? "" : ",");
        json_escape_print(a->id);
        printf(",\"repo\":");
        json_escape_print(a->repo);
        printf(",\"default_port\":%u,\"linux_bins\":%llu,\"windows_bins\":%llu,\"description\":",
               (unsigned int)a->default_port,
               (unsigned long long)a->linux_bin_count,
               (unsigned long long)a->windows_bin_count);
        json_escape_print(a->description);
        printf("}");
      }
      printf("]}\n");
    } else {
      printf("organization=%s\napps=%llu\n", reg.organization, (unsigned long long)reg.app_count);
      for (size_t i = 0U; i < reg.app_count; i++) {
        const nhub_registry_app_t *a = &reg.apps[i];
        printf("%-8s  %-16s  :%-5u  linux=%llu  windows=%llu  %s\n",
               a->id,
               a->repo,
               (unsigned int)a->default_port,
               (unsigned long long)a->linux_bin_count,
               (unsigned long long)a->windows_bin_count,
               a->description);
      }
    }
    nhub_registry_free(&reg);
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "check") == 0) {
    const char *reg_path = NULL;
    const char *latest_ver = NULL;
    bool json_mode = false;
    int pargc = 0;
    const char *pargv[2];
    if (!cli_extract_flags(argc, argv, 2, &pargc, pargv, &reg_path, &json_mode, &latest_ver, NULL) ||
        pargc != 2 || !latest_ver) {
      fprintf(stderr, "Usage: nhub-cli check <app> <cur> --latest <ver> [--registry <apps.json>] [--json]\n");
      return 1;
    }
    if (!nhub_semver_is_valid(pargv[1]) || !nhub_semver_is_valid(latest_ver)) {
      fprintf(stderr, "Invalid semver argument\n");
      return 1;
    }
    nhub_registry_app_t app;
    if (!cli_resolve_app(pargv[0], reg_path, false, &app)) {
      fprintf(stderr, "Unknown app or invalid arguments: %s\n", pargv[0]);
      return 1;
    }
    int cmp = nhub_cmp_semver(pargv[1], latest_ver);
    bool upd = (cmp < 0);
    if (json_mode) {
      fputs("{\"app\":", stdout);
      json_escape_print(app.id);
      fputs(",\"repo\":", stdout);
      json_escape_print(app.repo);
      fputs(",\"current\":", stdout);
      json_escape_print(pargv[1]);
      fputs(",\"latest\":", stdout);
      json_escape_print(latest_ver);
      printf(",\"update_available\":%s,\"cmp\":%d}\n", upd ? "true" : "false", cmp);
    } else {
      printf("app=%s repo=%s current=%s latest=%s update_available=%s cmp=%d\n",
             app.id, app.repo, pargv[1], latest_ver, upd ? "true" : "false", cmp);
    }
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "status") == 0) {
    const char *reg_path = NULL;
    const char *bin_dir = NULL;
    bool json_mode = false;
    bool allow_prefix_fallback = false;
    char auto_reg[1200];
    char auto_bin[1024];
    int pargc = 0;
    const char *pargv[2];
    if (!cli_extract_flags(argc, argv, 2, &pargc, pargv, &reg_path, &json_mode, NULL, &bin_dir)) {
      return 1;
    }
    if (pargc == 1) {
      fprintf(stderr, "Usage: nhub-cli status [<apps.json> <bin-dir> | --registry <apps.json> --bin-dir <dir>] [--json]\n");
      return 1;
    }
    if (pargc == 2) {
      if (reg_path || bin_dir) {
        fprintf(stderr, "Cannot mix positional args with --registry/--bin-dir in status\n");
        return 1;
      }
      reg_path = pargv[0];
      bin_dir = pargv[1];
    } else {
      if (!reg_path) {
        nhub_probe_default_registry(auto_reg, sizeof(auto_reg));
        reg_path = auto_reg;
      }
      if (!bin_dir) {
        allow_prefix_fallback = true;
        if (nhub_probe_executable_dir(auto_bin, sizeof(auto_bin))) {
          bin_dir = auto_bin;
        } else {
          bin_dir = ".";
        }
      }
    }
    nhub_registry_t reg;
    if (!nhub_registry_load_file(reg_path, &reg)) {
      fprintf(stderr, "Failed to load or validate registry: %s\n", reg_path);
      return 1;
    }
#ifdef _WIN32
    const bool is_win = true;
#else
    const bool is_win = false;
#endif
    size_t total_installed = 0U;
    size_t total_bins = 0U;
    size_t total_running = 0U;
    if (json_mode) {
      fputs("{\"organization\":", stdout);
      json_escape_print(reg.organization);
      fputs(",\"source\":", stdout);
      json_escape_print(reg_path);
      fputs(",\"bin_dir\":", stdout);
      json_escape_print(bin_dir);
      fputs(",\"apps\":[", stdout);
      for (size_t i = 0U; i < reg.app_count; i++) {
        const nhub_registry_app_t *a = &reg.apps[i];
        size_t total = is_win ? a->windows_bin_count : a->linux_bin_count;
        char app_dir[1200];
        nhub_probe_resolve_app_bin_dir(
            a, bin_dir, is_win, allow_prefix_fallback, app_dir, sizeof(app_dir));
        size_t found = 0U;
        char studio_bin[64], daemon_bin[64];
        nhub_probe_app_roles(
            a, app_dir, is_win, &found,
            studio_bin, sizeof(studio_bin), daemon_bin, sizeof(daemon_bin));
        bool running = nhub_probe_localhost_port(a->default_port);
        total_installed += found;
        total_bins += total;
        if (running) total_running++;
        if (i > 0U) {
          putchar(',');
        }
        fputs("{\"id\":", stdout);
        json_escape_print(a->id);
        printf(",\"installed\":%llu,\"total\":%llu,\"default_port\":%u,\"running\":%s",
               (unsigned long long)found,
               (unsigned long long)total,
               (unsigned int)a->default_port,
               running ? "true" : "false");
        fputs(",\"daemon_bin\":", stdout);
        json_escape_print(daemon_bin);
        printf(",\"daemon_ready\":%s,\"studio_bin\":", daemon_bin[0] ? "true" : "false");
        json_escape_print(studio_bin);
        fputs(",\"studio_ready\":", stdout);
        fputs(studio_bin[0] ? "true" : "false", stdout);
        fputs(",\"resolved_bin_dir\":", stdout);
        json_escape_print(app_dir);
        fputs(",\"installed_list\":[", stdout);
        bool first_inst = true;
        for (size_t b = 0U; b < total; b++) {
          const char *bname = is_win ? a->windows_bins[b] : a->linux_bins[b];
          char bpath[1200];
          if (nhub_probe_join_path(app_dir, bname, bpath, sizeof(bpath)) &&
              nhub_probe_is_regular_file(bpath)) {
            if (!first_inst) putchar(',');
            json_escape_print(bname);
            first_inst = false;
          }
        }
        fputs("],\"missing_list\":[", stdout);
        bool first_miss = true;
        for (size_t b = 0U; b < total; b++) {
          const char *bname = is_win ? a->windows_bins[b] : a->linux_bins[b];
          char bpath[1200];
          if (!nhub_probe_join_path(app_dir, bname, bpath, sizeof(bpath)) ||
              !nhub_probe_is_regular_file(bpath)) {
            if (!first_miss) putchar(',');
            json_escape_print(bname);
            first_miss = false;
          }
        }
        fputs("]}", stdout);
      }
      printf("],\"total_installed\":%llu,\"total_bins\":%llu,\"total_running\":%llu}\n",
             (unsigned long long)total_installed,
             (unsigned long long)total_bins,
             (unsigned long long)total_running);
    } else {
      for (size_t i = 0U; i < reg.app_count; i++) {
        const nhub_registry_app_t *a = &reg.apps[i];
        size_t total = is_win ? a->windows_bin_count : a->linux_bin_count;
        char app_dir[1200];
        nhub_probe_resolve_app_bin_dir(
            a, bin_dir, is_win, allow_prefix_fallback, app_dir, sizeof(app_dir));
        size_t found = 0U;
        char studio_bin[64], daemon_bin[64];
        nhub_probe_app_roles(
            a, app_dir, is_win, &found,
            studio_bin, sizeof(studio_bin), daemon_bin, sizeof(daemon_bin));
        bool running = nhub_probe_localhost_port(a->default_port);
        printf("%-8s  installed=%llu/%llu  port=%u  running=%s  daemon=%s  studio=%s  dir=%s\n",
               a->id, (unsigned long long)found, (unsigned long long)total,
               (unsigned int)a->default_port, running ? "true" : "false",
               daemon_bin[0] ? daemon_bin : "none",
               studio_bin[0] ? studio_bin : "none",
               app_dir);
      }
    }
    nhub_registry_free(&reg);
    return 0;
  }

  if (argc >= 2 && strcmp(argv[1], "inspect-release") == 0) {
    const char *reg_path = NULL;
    bool json_mode = false;
    bool auto_asset = false;
    bool verify_size = false;
    int pargc = 0;
    const char *pargv[5];
    if (!cli_extract_flags_ex(argc, argv, 5, &pargc, pargv, &reg_path, &json_mode, NULL, NULL, &auto_asset, &verify_size) ||
        (auto_asset ? (pargc != 4) : (pargc != 5))) {
      fprintf(stderr, "Invalid inspect-release arguments\n");
      return 1;
    }
    nhub_registry_app_t app;
    if (!cli_resolve_app(pargv[0], reg_path, true, &app)) {
      fprintf(stderr, "Unknown app or invalid repo: %s\n", pargv[0]);
      return 1;
    }
    const char *repo = app.repo;
    const char *json_path = pargv[1];
    const char *asset = NULL;
    const char *sums_path = NULL;
    const char *file_path = NULL;
    if (auto_asset) {
      sums_path = pargv[2];
      file_path = pargv[3];
      asset = path_basename(file_path);
    } else {
      asset = pargv[2];
      sums_path = pargv[3];
      file_path = pargv[4];
    }

    if (!nhub_valid_repo(repo) || !nhub_valid_asset_name(asset)) {
      fprintf(stderr, "Invalid repo or asset name\n");
      return 1;
    }
    char *json_text = read_small_text_file(json_path);
    if (!json_text) {
      fprintf(stderr, "Failed to read release JSON: %s\n", json_path);
      return 1;
    }
    nhub_release_info_t info;
    bool parsed = nhub_parse_release_json(json_text, asset, &info);
    free(json_text);
    if (!parsed) {
      fprintf(stderr, "Invalid release JSON or asset not found: %s\n", asset);
      return 1;
    }
    char api_url[512];
    if (!nhub_build_api_release_url(repo, info.tag_name, api_url, sizeof(api_url))) {
      fprintf(stderr, "Failed to build API URL for %s %s\n", repo, info.tag_name);
      return 1;
    }
    char *sums_text = read_small_text_file(sums_path);
    if (!sums_text) {
      fprintf(stderr, "Failed to read SHA256SUMS file: %s\n", sums_path);
      return 1;
    }
    char expected_hex[65];
    bool found_sum = nhub_lookup_sha256sums(sums_text, asset, expected_hex);
    free(sums_text);
    if (!found_sum) {
      fprintf(stderr, "Asset checksum not found in %s: %s\n", sums_path, asset);
      return 1;
    }
    char actual_hex[65];
    uint64_t file_size = 0ULL;
    if (!nhub_probe_regular_file_size(file_path, &file_size) || !nhub_sha256_file(file_path, actual_hex)) {
      fprintf(stderr, "Failed to hash file: %s\n", file_path);
      return 1;
    }
    bool size_known = (info.asset_size > 0ULL);
    bool size_match = size_known ? (file_size == info.asset_size) : true;
    bool size_ok = !verify_size || (size_known && file_size == info.asset_size);
    bool verified = equal_hex64_ci(actual_hex, expected_hex);
    const char *status_str = !verified ? "mismatch" : (!size_ok ? "size_mismatch" : "verified");
    if (json_mode) {
      fputs("{\"repo\":", stdout);
      json_escape_print(repo);
      fputs(",\"api_url\":", stdout);
      json_escape_print(api_url);
      fputs(",\"tag\":", stdout);
      json_escape_print(info.tag_name);
      fputs(",\"asset\":", stdout);
      json_escape_print(asset);
      printf(",\"asset_size\":%llu,\"file_size\":%llu,\"size_match\":%s,\"download\":",
             (unsigned long long)info.asset_size,
             (unsigned long long)file_size,
             size_match ? "true" : "false");
      json_escape_print(info.download_url);
      fputs(",\"checksums\":", stdout);
      json_escape_print(info.checksums_url);
      fputs(",\"expected_sha256\":", stdout);
      json_escape_print(expected_hex);
      fputs(",\"actual_sha256\":", stdout);
      json_escape_print(actual_hex);
      fputs(",\"status\":", stdout);
      json_escape_print(status_str);
      fputs("}\n", stdout);
    } else {
      printf("repo=%s\n", repo);
      printf("api_url=%s\n", api_url);
      printf("tag=%s\n", info.tag_name);
      printf("asset=%s\n", asset);
      printf("asset_size=%llu\n", (unsigned long long)info.asset_size);
      printf("file_size=%llu\n", (unsigned long long)file_size);
      printf("size_match=%s\n", size_match ? "true" : "false");
      printf("download=%s\n", info.download_url);
      printf("checksums=%s\n", info.checksums_url);
      printf("expected_sha256=%s\n", expected_hex);
      printf("actual_sha256=%s\n", actual_hex);
      printf("status=%s\n", status_str);
    }
    return (verified && size_ok) ? 0 : 1;
  }

  if (argc >= 2 && strcmp(argv[1], "install") == 0) {
    const char *app_id = NULL;
    const char *reg_path = NULL;
    const char *tag = NULL;
    const char *install_dir = NULL;
    const char *local_rel = NULL;
    const char *local_sums = NULL;
    const char *local_arch = NULL;
    bool json_mode = false;

    for (int i = 2; i < argc; i++) {
      const char *a = argv[i];
      if (strcmp(a, "--json") == 0) {
        json_mode = true;
      } else if (strcmp(a, "--registry") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --registry\n");
          return 1;
        }
        reg_path = argv[++i];
      } else if (strcmp(a, "--tag") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --tag\n");
          return 1;
        }
        tag = argv[++i];
      } else if (strcmp(a, "--dir") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --dir\n");
          return 1;
        }
        install_dir = argv[++i];
      } else if (strcmp(a, "--release-json") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --release-json\n");
          return 1;
        }
        local_rel = argv[++i];
      } else if (strcmp(a, "--checksums") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --checksums\n");
          return 1;
        }
        local_sums = argv[++i];
      } else if (strcmp(a, "--archive") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --archive\n");
          return 1;
        }
        local_arch = argv[++i];
      } else if (a[0] == '-') {
        fprintf(stderr, "Unknown option: %s\n", a);
        return 1;
      } else if (!app_id) {
        app_id = a;
      } else {
        fprintf(stderr, "Unexpected argument: %s\n", a);
        return 1;
      }
    }
    if (!app_id) {
      fprintf(stderr, "Usage: nhub-cli install <app-id> [--tag <ver>] [--dir <prefix>] [--registry <apps.json>] [--json]\n");
      return 1;
    }

    nhub_registry_app_t app;
    bool resolved = false;
    if (reg_path) {
      resolved = cli_resolve_app(app_id, reg_path, false, &app);
    } else {
      char auto_reg[1200];
      nhub_probe_default_registry(auto_reg, sizeof(auto_reg));
      nhub_registry_t reg;
      if (nhub_registry_load_file(auto_reg, &reg)) {
        const nhub_registry_app_t *found = nhub_registry_find(&reg, app_id);
        if (found) {
          app = *found;
          resolved = true;
        }
        nhub_registry_free(&reg);
      }
      if (!resolved) {
        resolved = cli_resolve_app(app_id, NULL, false, &app);
      }
    }
    if (!resolved) {
      fprintf(stderr, "Unknown app: %s\n", app_id);
      return 1;
    }

    nhub_install_opts_t iopts;
    memset(&iopts, 0, sizeof(iopts));
    iopts.tag = tag;
    iopts.install_dir = install_dir;
    iopts.local_release_json = local_rel;
    iopts.local_checksums = local_sums;
    iopts.local_archive = local_arch;
#ifdef _WIN32
    iopts.is_windows = true;
#else
    iopts.is_windows = false;
#endif

    nhub_install_result_t res;
    bool ok = nhub_install_app_from_release(&app, &iopts, &res);
    if (json_mode) {
      fputs("{\"app\":", stdout);
      json_escape_print(res.app_id);
      fputs(",\"repo\":", stdout);
      json_escape_print(res.repo);
      fputs(",\"tag\":", stdout);
      json_escape_print(res.tag);
      fputs(",\"asset\":", stdout);
      json_escape_print(res.asset_name);
      fputs(",\"sha256\":", stdout);
      json_escape_print(res.sha256);
      fputs(",\"install_dir\":", stdout);
      json_escape_print(res.install_dir);
      fputs(",\"bin_dir\":", stdout);
      json_escape_print(res.bin_dir);
      printf(",\"installed_bins\":%llu,\"target_bins\":%llu,\"status\":",
             (unsigned long long)res.installed_bins,
             (unsigned long long)res.target_bins);
      json_escape_print(ok ? "installed" : "error");
      fputs(",\"error\":", stdout);
      json_escape_print(res.error);
      fputs("}\n", stdout);
    } else if (ok) {
      printf("status=installed\napp=%s\nrepo=%s\ntag=%s\nasset=%s\nsha256=%s\ninstall_dir=%s\nbin_dir=%s\ninstalled_bins=%llu/%llu\n",
             res.app_id,
             res.repo,
             res.tag,
             res.asset_name,
             res.sha256,
             res.install_dir,
             res.bin_dir,
             (unsigned long long)res.installed_bins,
             (unsigned long long)res.target_bins);
    } else {
      fprintf(stderr, "Install failed for %s: %s\n", app.id, res.error[0] ? res.error : "unknown error");
    }
    return ok ? 0 : 1;
  }

  if (argc >= 2 && strcmp(argv[1], "self-update") == 0) {
    nhub_self_update_opts_t sopts;
    memset(&sopts, 0, sizeof(sopts));
#ifdef _WIN32
    sopts.is_windows = true;
#else
    sopts.is_windows = false;
#endif
    bool json_mode = false;
    for (int i = 2; i < argc; i++) {
      const char *a = argv[i];
      if (strcmp(a, "--json") == 0) {
        json_mode = true;
      } else if (strcmp(a, "--check") == 0) {
        sopts.check_only = true;
      } else if (strcmp(a, "--force") == 0) {
        sopts.force = true;
      } else if (strcmp(a, "--tag") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --tag\n");
          return 1;
        }
        sopts.tag = argv[++i];
      } else if (strcmp(a, "--dir") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --dir\n");
          return 1;
        }
        sopts.install_dir = argv[++i];
      } else if (strcmp(a, "--current-version") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --current-version\n");
          return 1;
        }
        sopts.current_version = argv[++i];
      } else if (strcmp(a, "--release-json") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --release-json\n");
          return 1;
        }
        sopts.local_release_json = argv[++i];
      } else if (strcmp(a, "--checksums") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --checksums\n");
          return 1;
        }
        sopts.local_checksums = argv[++i];
      } else if (strcmp(a, "--archive") == 0) {
        if (i + 1 >= argc || argv[i + 1][0] == '\0') {
          fprintf(stderr, "Missing or empty value for --archive\n");
          return 1;
        }
        sopts.local_archive = argv[++i];
      } else {
        fprintf(stderr, "Unknown option or argument: %s\n", a);
        return 1;
      }
    }

    nhub_self_update_result_t res;
    bool ok = nhub_self_update(&sopts, &res);
    const char *st_str = !ok ? "error"
                             : (res.updated ? "updated"
                                            : (res.update_available ? "update_available" : "up_to_date"));
    if (json_mode) {
      fputs("{\"current\":", stdout);
      json_escape_print(res.current_version);
      fputs(",\"latest\":", stdout);
      json_escape_print(res.latest_tag);
      printf(",\"update_available\":%s,\"updated\":%s,\"restart_required\":%s,\"asset\":",
             res.update_available ? "true" : "false",
             res.updated ? "true" : "false",
             res.restart_required ? "true" : "false");
      json_escape_print(res.asset_name);
      fputs(",\"sha256\":", stdout);
      json_escape_print(res.sha256);
      fputs(",\"install_dir\":", stdout);
      json_escape_print(res.install_dir);
      fputs(",\"bin_dir\":", stdout);
      json_escape_print(res.bin_dir);
      printf(",\"installed_bins\":%llu,\"target_bins\":%llu,\"status\":",
             (unsigned long long)res.installed_bins,
             (unsigned long long)res.target_bins);
      json_escape_print(st_str);
      fputs(",\"error\":", stdout);
      json_escape_print(res.error);
      fputs("}\n", stdout);
    } else if (ok) {
      printf("status=%s\ncurrent=%s\nlatest=%s\nupdate_available=%s\nupdated=%s\nrestart_required=%s\ninstall_dir=%s\n",
             st_str,
             res.current_version,
             res.latest_tag,
             res.update_available ? "true" : "false",
             res.updated ? "true" : "false",
             res.restart_required ? "true" : "false",
             res.install_dir);
      if (res.updated) {
        printf("asset=%s\nsha256=%s\ninstalled_bins=%llu/%llu\n",
               res.asset_name,
               res.sha256,
               (unsigned long long)res.installed_bins,
               (unsigned long long)res.target_bins);
      }
    } else {
      fprintf(stderr, "Self-update failed: %s\n", res.error[0] ? res.error : "unknown error");
    }
    return ok ? 0 : 1;
  }

  print_usage();
  return (argc > 1) ? 1 : 0;
}
