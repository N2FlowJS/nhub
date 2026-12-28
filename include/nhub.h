#ifndef NHUB_H
#define NHUB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef NHUB_VERSION_STR
#define NHUB_VERSION_STR "0.1.1"
#endif
#define NHUB_SHA256_HEX_LEN 64U
#define NHUB_MAX_REGISTRY_APPS 32U
#define NHUB_MAX_BINARIES 16U

typedef struct nhub_app_entry {
  const char *id;
  const char *repo;
  unsigned short default_port;
  const char *summary;
} nhub_app_entry_t;

typedef struct nhub_registry_app {
  char id[64];
  char name[64];
  char description[256];
  char repo[129];
  unsigned short default_port;
  char linux_bins[NHUB_MAX_BINARIES][64];
  size_t linux_bin_count;
  char windows_bins[NHUB_MAX_BINARIES][64];
  size_t windows_bin_count;
} nhub_registry_app_t;

typedef struct nhub_registry {
  char organization[64];
  nhub_registry_app_t *apps;
  size_t app_count;
} nhub_registry_t;

typedef struct nhub_update_status {
  const char *app_id;
  const char *repo;
  bool update_available;
  int semver_cmp;
} nhub_update_status_t;

/* Compare two semver strings (leading 'v'/'V' allowed).
 * Returns <0 if a<b, 0 if a==b, >0 if a>b. */
int nhub_cmp_semver(const char *a, const char *b);

/* True when latest is strictly newer than current. */
bool nhub_is_update_available(const char *current, const char *latest);

/* Built-in registry of managed N2FlowJS applications. */
const nhub_app_entry_t *nhub_builtin_apps(size_t *out_count);

/* Look up a managed application by ID (returns NULL if not found). */
const nhub_app_entry_t *nhub_find_app(const char *id);

/* Pure C11 SHA-256 hashing & checksum verification (FIPS 180-4). */
void nhub_sha256_bytes(const void *data, size_t len, uint8_t out_digest[32]);
void nhub_sha256_hex(const uint8_t digest[32], char out_hex[65]);
bool nhub_sha256_file(const char *path, char out_hex[65]);
bool nhub_parse_sha256sums_line(const char *line, char out_hex[65], char *out_name, size_t name_cap);
bool nhub_lookup_sha256sums(const char *sums_text, const char *asset_name, char out_hex[65]);
bool nhub_verify_file_sha256(const char *file_path, const char *expected_hex);

/* GitHub Release input & URL safety validators. */
bool nhub_valid_repo(const char *repo);
bool nhub_valid_asset_name(const char *name);
bool nhub_valid_tag(const char *tag);
bool nhub_valid_github_url(const char *url);
bool nhub_build_release_urls(
    const char *repo,
    const char *tag,
    const char *asset_name,
    char *out_release_url,
    size_t release_cap,
    char *out_download_url,
    size_t download_cap,
    char *out_checksums_url,
    size_t checksums_cap);

typedef struct nhub_release_info {
  char tag_name[65];
  char html_url[513];
  char download_url[513];
  char checksums_url[513];
  uint64_t asset_size;
  bool draft;
  bool prerelease;
} nhub_release_info_t;

/* Build validated GitHub Releases API URL (/releases/latest or /releases/tags/<tag>). */
bool nhub_build_api_release_url(
    const char *repo,
    const char *tag_or_null,
    char *out_url,
    size_t out_cap);

/* Parse GitHub Release API JSON to extract tag, flags, asset URL, and SHA256SUMS URL. */
bool nhub_parse_release_json(
    const char *json_text,
    const char *asset_name,
    nhub_release_info_t *out_info);

/* JSON App Registry loader & validator (registry/apps.json). */
bool nhub_registry_parse(const char *json_text, nhub_registry_t *out_reg);
bool nhub_registry_load_file(const char *path, nhub_registry_t *out_reg);
const nhub_registry_app_t *nhub_registry_find(const nhub_registry_t *reg, const char *id);
void nhub_registry_free(nhub_registry_t *reg);

/* Update eligibility check & local installed-binary probe. */
bool nhub_check_update(const char *app_id, const char *current, const char *latest, nhub_update_status_t *out_status);
size_t nhub_count_installed_bins(const nhub_registry_app_t *app, const char *bin_dir, bool is_windows);

#ifdef __cplusplus
}
#endif

#endif /* NHUB_H */
