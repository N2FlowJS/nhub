#include "nhub.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void print_usage(void) {
  printf("nhub-cli v%s — N2FlowJS Central Hub & Updater\n", NHUB_VERSION_STR);
  printf("Usage:\n");
  printf("  nhub-cli list [--json]                     List managed N2FlowJS apps\n");
  printf("  nhub-cli info <app-id> [--json]            Show details for a managed app\n");
  printf("  nhub-cli registry [apps.json] [--json]     Load & validate JSON app registry\n");
  printf("  nhub-cli check <app> <cur> --latest <ver> [--json]\n");
  printf("                                             Check if update is available for app\n");
  printf("  nhub-cli status <apps.json> <bin-dir> [--json]\n");
  printf("                                             Check installed binaries in directory\n");
  printf("  nhub-cli cmp <a> <b> [--json]              Compare two semver strings\n");
  printf("  nhub-cli sha256 <file> [--json]            Compute SHA-256 digest of a file\n");
  printf("  nhub-cli verify <file> <hex|SHA256SUMS> [--json]\n");
  printf("                                             Verify file against hex or SHA256SUMS.txt\n");
  printf("  nhub-cli release-urls <app|repo> <tag> <asset> [--json]\n");
  printf("                                             Build validated GitHub Release URLs\n");
  printf("  nhub-cli api-url <app|repo> [tag] [--json] Build GitHub Releases API URL\n");
  printf("  nhub-cli parse-release <release.json> <asset> [--json]\n");
  printf("                                             Extract release tag & verified asset URLs\n");
  printf("  nhub-cli inspect-release <app|repo> <release.json> <asset> <SHA256SUMS> <file> [--json]\n");
  printf("                                             Dry-run release metadata + SHA-256 verification\n");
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
  if ((argc == 2 || (argc == 3 && strcmp(argv[2], "--json") == 0)) &&
      strcmp(argv[1], "list") == 0) {
    const bool json_mode = (argc == 3);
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
  if ((argc == 3 || (argc == 4 && strcmp(argv[3], "--json") == 0)) &&
      strcmp(argv[1], "info") == 0) {
    const bool json_mode = (argc == 4);
    const nhub_app_entry_t *app = nhub_find_app(argv[2]);
    if (!app) {
      fprintf(stderr, "Unknown app: %s\n", argv[2]);
      return 1;
    }
    if (json_mode) {
      fputs("{\"id\":", stdout);
      json_escape_print(app->id);
      fputs(",\"repo\":", stdout);
      json_escape_print(app->repo);
      printf(",\"default_port\":%u,\"summary\":", (unsigned int)app->default_port);
      json_escape_print(app->summary);
      fputs("}\n", stdout);
    } else {
      printf("id=%s\nrepo=%s\ndefault_port=%u\nsummary=%s\n",
             app->id, app->repo, (unsigned int)app->default_port, app->summary);
    }
    return 0;
  }
  if ((argc == 4 || (argc == 5 && strcmp(argv[4], "--json") == 0)) &&
      strcmp(argv[1], "cmp") == 0) {
    const bool json_mode = (argc == 5);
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
  if (argc >= 3 && argc <= 5 && strcmp(argv[1], "api-url") == 0) {
    bool json_mode = false;
    const char *tag = NULL;
    if (argc == 4) {
      if (strcmp(argv[3], "--json") == 0) {
        json_mode = true;
      } else if (argv[3][0] == '-') {
        fprintf(stderr, "Unknown option: %s\n", argv[3]);
        return 1;
      } else {
        tag = argv[3];
      }
    } else if (argc == 5) {
      if (strcmp(argv[4], "--json") != 0 || argv[3][0] == '-') {
        fprintf(stderr, "Invalid api-url arguments\n");
        return 1;
      }
      tag = argv[3];
      json_mode = true;
    }
    const char *repo = argv[2];
    const nhub_app_entry_t *app = nhub_find_app(argv[2]);
    if (app) {
      repo = app->repo;
    }
    char api_url[512];
    if (!nhub_build_api_release_url(repo, tag, api_url, sizeof(api_url))) {
      fprintf(stderr, "Invalid api-url parameters\n");
      return 1;
    }
    if (json_mode) {
      fputs("{\"repo\":", stdout);
      json_escape_print(repo);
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
  if ((argc == 5 || (argc == 6 && strcmp(argv[5], "--json") == 0)) &&
      strcmp(argv[1], "release-urls") == 0) {
    const bool json_mode = (argc == 6);
    const char *repo = argv[2];
    const nhub_app_entry_t *app = nhub_find_app(argv[2]);
    if (app) {
      repo = app->repo;
    }
    char rel[512], dl[512], sums[512];
    if (!nhub_build_release_urls(repo, argv[3], argv[4], rel, sizeof(rel), dl, sizeof(dl), sums, sizeof(sums))) {
      fprintf(stderr, "Invalid release parameters\n");
      return 1;
    }
    if (json_mode) {
      printf("{\"repo\":");
      json_escape_print(repo);
      printf(",\"tag\":");
      json_escape_print(argv[3]);
      printf(",\"asset\":");
      json_escape_print(argv[4]);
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
  if ((argc == 6 || (argc == 7 && strcmp(argv[6], "--json") == 0)) &&
      strcmp(argv[1], "check") == 0 && strcmp(argv[4], "--latest") == 0) {
    const bool json_mode = (argc == 7);
    nhub_update_status_t st;
    if (!nhub_check_update(argv[2], argv[3], argv[5], &st)) {
      fprintf(stderr, "Unknown app or invalid arguments: %s\n", argv[2]);
      return 1;
    }
    if (json_mode) {
      fputs("{\"app\":", stdout);
      json_escape_print(st.app_id);
      fputs(",\"repo\":", stdout);
      json_escape_print(st.repo);
      fputs(",\"current\":", stdout);
      json_escape_print(argv[3]);
      fputs(",\"latest\":", stdout);
      json_escape_print(argv[5]);
      printf(",\"update_available\":%s,\"cmp\":%d}\n",
             st.update_available ? "true" : "false", st.semver_cmp);
    } else {
      printf("app=%s repo=%s current=%s latest=%s update_available=%s cmp=%d\n",
             st.app_id, st.repo, argv[3], argv[5],
             st.update_available ? "true" : "false", st.semver_cmp);
    }
    return 0;
  }
  if ((argc == 4 || (argc == 5 && strcmp(argv[4], "--json") == 0)) &&
      strcmp(argv[1], "status") == 0) {
    const bool json_mode = (argc == 5);
    nhub_registry_t reg;
    if (!nhub_registry_load_file(argv[2], &reg)) {
      fprintf(stderr, "Failed to load or validate registry: %s\n", argv[2]);
      return 1;
    }
#ifdef _WIN32
    const bool is_win = true;
#else
    const bool is_win = false;
#endif
    if (json_mode) {
      fputs("{\"organization\":", stdout);
      json_escape_print(reg.organization);
      fputs(",\"bin_dir\":", stdout);
      json_escape_print(argv[3]);
      fputs(",\"apps\":[", stdout);
      for (size_t i = 0U; i < reg.app_count; i++) {
        const nhub_registry_app_t *a = &reg.apps[i];
        size_t total = is_win ? a->windows_bin_count : a->linux_bin_count;
        size_t found = nhub_count_installed_bins(a, argv[3], is_win);
        if (i > 0U) {
          putchar(',');
        }
        fputs("{\"id\":", stdout);
        json_escape_print(a->id);
        printf(",\"installed\":%llu,\"total\":%llu}",
               (unsigned long long)found,
               (unsigned long long)total);
      }
      fputs("]}\n", stdout);
    } else {
      for (size_t i = 0U; i < reg.app_count; i++) {
        const nhub_registry_app_t *a = &reg.apps[i];
        size_t total = is_win ? a->windows_bin_count : a->linux_bin_count;
        size_t found = nhub_count_installed_bins(a, argv[3], is_win);
        printf("%-8s  installed=%llu/%llu\n",
               a->id, (unsigned long long)found, (unsigned long long)total);
      }
    }
    nhub_registry_free(&reg);
    return 0;
  }

  if ((argc == 7 || (argc == 8 && strcmp(argv[7], "--json") == 0)) &&
      strcmp(argv[1], "inspect-release") == 0) {
    const bool json_mode = (argc == 8);
    const nhub_app_entry_t *app = nhub_find_app(argv[2]);
    const char *repo = app ? app->repo : argv[2];
    const char *json_path = argv[3];
    const char *asset = argv[4];
    const char *sums_path = argv[5];
    const char *file_path = argv[6];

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
    if (!nhub_sha256_file(file_path, actual_hex)) {
      fprintf(stderr, "Failed to hash file: %s\n", file_path);
      return 1;
    }
    bool verified = equal_hex64_ci(actual_hex, expected_hex);
    if (json_mode) {
      fputs("{\"repo\":", stdout);
      json_escape_print(repo);
      fputs(",\"api_url\":", stdout);
      json_escape_print(api_url);
      fputs(",\"tag\":", stdout);
      json_escape_print(info.tag_name);
      fputs(",\"asset\":", stdout);
      json_escape_print(asset);
      printf(",\"asset_size\":%llu,\"download\":", (unsigned long long)info.asset_size);
      json_escape_print(info.download_url);
      fputs(",\"checksums\":", stdout);
      json_escape_print(info.checksums_url);
      fputs(",\"expected_sha256\":", stdout);
      json_escape_print(expected_hex);
      fputs(",\"actual_sha256\":", stdout);
      json_escape_print(actual_hex);
      fputs(",\"status\":", stdout);
      json_escape_print(verified ? "verified" : "mismatch");
      fputs("}\n", stdout);
    } else {
      printf("repo=%s\n", repo);
      printf("api_url=%s\n", api_url);
      printf("tag=%s\n", info.tag_name);
      printf("asset=%s\n", asset);
      printf("asset_size=%llu\n", (unsigned long long)info.asset_size);
      printf("download=%s\n", info.download_url);
      printf("checksums=%s\n", info.checksums_url);
      printf("expected_sha256=%s\n", expected_hex);
      printf("actual_sha256=%s\n", actual_hex);
      printf("status=%s\n", verified ? "verified" : "mismatch");
    }
    return verified ? 0 : 1;
  }

  print_usage();
  return (argc > 1) ? 1 : 0;
}
