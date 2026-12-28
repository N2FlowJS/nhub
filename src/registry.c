#include "nhub.h"
#include "json_min.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool parse_json_u32(nhub_json_cursor_t *c, uint32_t *out) {
  uint64_t val = 0ULL;
  if (!nhub_json_parse_u64(c, &val) || val > UINT32_MAX) {
    return false;
  }
  *out = (uint32_t)val;
  return true;
}

static bool valid_app_id(const char *id) {
  if (!id || id[0] == '\0') return false;
  for (const char *p = id; *p != '\0'; p++) {
    unsigned char ch = (unsigned char)*p;
    if (!(isalnum(ch) || ch == '-' || ch == '_')) return false;
  }
  return true;
}

static bool parse_binary_list(nhub_json_cursor_t *c, char bins[NHUB_MAX_BINARIES][64], size_t *out_cnt) {
  nhub_json_skip_ws(c);
  if (*c->p != '[') return false;
  c->p++;
  nhub_json_skip_ws(c);
  *out_cnt = 0U;
  if (*c->p == ']') {
    c->p++;
    return true;
  }
  for (;;) {
    if (*out_cnt >= NHUB_MAX_BINARIES) return false;
    if (!nhub_json_parse_string(c, bins[*out_cnt], 64U)) return false;
    if (!nhub_valid_asset_name(bins[*out_cnt])) return false;
    (*out_cnt)++;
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

static bool parse_binaries_obj(nhub_json_cursor_t *c, nhub_registry_app_t *app) {
  nhub_json_skip_ws(c);
  if (*c->p != '{') return false;
  c->p++;
  nhub_json_skip_ws(c);
  if (*c->p == '}') {
    c->p++;
    return true;
  }
  for (;;) {
    char key[32];
    if (!nhub_json_parse_string(c, key, sizeof(key))) return false;
    nhub_json_skip_ws(c);
    if (*c->p != ':') return false;
    c->p++;
    if (strcmp(key, "linux") == 0) {
      if (!parse_binary_list(c, app->linux_bins, &app->linux_bin_count)) return false;
    } else if (strcmp(key, "windows") == 0) {
      if (!parse_binary_list(c, app->windows_bins, &app->windows_bin_count)) return false;
    } else {
      if (!nhub_json_skip_value(c, 1)) return false;
    }
    nhub_json_skip_ws(c);
    if (*c->p == ',') {
      c->p++;
      continue;
    }
    if (*c->p == '}') {
      c->p++;
      return true;
    }
    return false;
  }
}

static bool parse_app_obj(nhub_json_cursor_t *c, nhub_registry_app_t *app) {
  memset(app, 0, sizeof(*app));
  nhub_json_skip_ws(c);
  if (*c->p != '{') return false;
  c->p++;
  nhub_json_skip_ws(c);
  if (*c->p == '}') {
    return false;
  }
  for (;;) {
    char key[32];
    if (!nhub_json_parse_string(c, key, sizeof(key))) return false;
    nhub_json_skip_ws(c);
    if (*c->p != ':') return false;
    c->p++;
    if (strcmp(key, "id") == 0) {
      if (!nhub_json_parse_string(c, app->id, sizeof(app->id))) return false;
    } else if (strcmp(key, "name") == 0) {
      if (!nhub_json_parse_string(c, app->name, sizeof(app->name))) return false;
    } else if (strcmp(key, "description") == 0) {
      if (!nhub_json_parse_string(c, app->description, sizeof(app->description))) return false;
    } else if (strcmp(key, "repo") == 0) {
      if (!nhub_json_parse_string(c, app->repo, sizeof(app->repo))) return false;
    } else if (strcmp(key, "default_port") == 0) {
      uint32_t p32 = 0U;
      if (!parse_json_u32(c, &p32) || p32 == 0U || p32 > 65535U) return false;
      app->default_port = (unsigned short)p32;
    } else if (strcmp(key, "binaries") == 0) {
      if (!parse_binaries_obj(c, app)) return false;
    } else {
      if (!nhub_json_skip_value(c, 1)) return false;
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

  if (!valid_app_id(app->id) || !nhub_valid_repo(app->repo) || app->default_port == 0U) {
    return false;
  }
  if (app->name[0] == '\0') {
    snprintf(app->name, sizeof(app->name), "%s", app->id);
  }
  return true;
}

bool nhub_registry_parse(const char *json_text, nhub_registry_t *out_reg) {
  if (!out_reg) {
    return false;
  }
  memset(out_reg, 0, sizeof(*out_reg));
  if (!json_text || json_text[0] == '\0') {
    return false;
  }

  out_reg->apps = calloc(NHUB_MAX_REGISTRY_APPS, sizeof(nhub_registry_app_t));
  if (!out_reg->apps) {
    return false;
  }

  nhub_json_cursor_t c = {json_text};
  nhub_json_skip_ws(&c);
  if (*c.p != '{') {
    nhub_registry_free(out_reg);
    return false;
  }
  c.p++;
  nhub_json_skip_ws(&c);
  if (*c.p == '}') {
    nhub_registry_free(out_reg);
    return false;
  }

  bool saw_apps = false;
  for (;;) {
    char key[32];
    if (!nhub_json_parse_string(&c, key, sizeof(key))) {
      nhub_registry_free(out_reg);
      return false;
    }
    nhub_json_skip_ws(&c);
    if (*c.p != ':') {
      nhub_registry_free(out_reg);
      return false;
    }
    c.p++;
    if (strcmp(key, "organization") == 0) {
      if (!nhub_json_parse_string(&c, out_reg->organization, sizeof(out_reg->organization))) {
        nhub_registry_free(out_reg);
        return false;
      }
    } else if (strcmp(key, "apps") == 0) {
      saw_apps = true;
      nhub_json_skip_ws(&c);
      if (*c.p != '[') {
        nhub_registry_free(out_reg);
        return false;
      }
      c.p++;
      nhub_json_skip_ws(&c);
      if (*c.p != ']') {
        for (;;) {
          if (out_reg->app_count >= NHUB_MAX_REGISTRY_APPS) {
            nhub_registry_free(out_reg);
            return false;
          }
          nhub_registry_app_t *slot = &out_reg->apps[out_reg->app_count];
          if (!parse_app_obj(&c, slot)) {
            nhub_registry_free(out_reg);
            return false;
          }
          for (size_t i = 0U; i < out_reg->app_count; i++) {
            if (strcmp(out_reg->apps[i].id, slot->id) == 0) {
              nhub_registry_free(out_reg);
              return false;
            }
          }
          out_reg->app_count++;
          nhub_json_skip_ws(&c);
          if (*c.p == ',') {
            c.p++;
            continue;
          }
          if (*c.p == ']') {
            c.p++;
            break;
          }
          nhub_registry_free(out_reg);
          return false;
        }
      } else {
        c.p++;
      }
    } else {
      if (!nhub_json_skip_value(&c, 1)) {
        nhub_registry_free(out_reg);
        return false;
      }
    }
    nhub_json_skip_ws(&c);
    if (*c.p == ',') {
      c.p++;
      continue;
    }
    if (*c.p == '}') {
      c.p++;
      break;
    }
    nhub_registry_free(out_reg);
    return false;
  }

  nhub_json_skip_ws(&c);
  if (*c.p != '\0' || !saw_apps || out_reg->organization[0] == '\0' || out_reg->app_count == 0U) {
    nhub_registry_free(out_reg);
    return false;
  }
  return true;
}

bool nhub_registry_load_file(const char *path, nhub_registry_t *out_reg) {
  if (out_reg) {
    memset(out_reg, 0, sizeof(*out_reg));
  }
  if (!path || path[0] == '\0' || !out_reg) {
    return false;
  }
#ifdef _WIN32
  struct _stat sb;
  if (_stat(path, &sb) != 0 || (sb.st_mode & _S_IFMT) != _S_IFREG) {
    return false;
  }
#else
  struct stat sb;
  if (stat(path, &sb) != 0 || !S_ISREG(sb.st_mode)) {
    return false;
  }
#endif
  FILE *fp = fopen(path, "rb");
  if (!fp) {
    return false;
  }
  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return false;
  }
  long sz = ftell(fp);
  if (sz <= 0 || sz > 1048576L || fseek(fp, 0, SEEK_SET) != 0) {
    fclose(fp);
    return false;
  }
  char *buf = malloc((size_t)sz + 1U);
  if (!buf) {
    fclose(fp);
    return false;
  }
  size_t nr = fread(buf, 1U, (size_t)sz, fp);
  fclose(fp);
  if (nr != (size_t)sz) {
    free(buf);
    return false;
  }
  buf[nr] = '\0';
  bool ok = nhub_registry_parse(buf, out_reg);
  free(buf);
  return ok;
}

const nhub_registry_app_t *nhub_registry_find(const nhub_registry_t *reg, const char *id) {
  if (!reg || !reg->apps || !id || id[0] == '\0') {
    return NULL;
  }
  for (size_t i = 0U; i < reg->app_count; i++) {
    if (strcmp(reg->apps[i].id, id) == 0) {
      return &reg->apps[i];
    }
  }
  return NULL;
}

void nhub_registry_free(nhub_registry_t *reg) {
  if (!reg) {
    return;
  }
  free(reg->apps);
  memset(reg, 0, sizeof(*reg));
}

static bool valid_semver_input(const char *s) {
  if (!s) {
    return false;
  }
  while (*s == ' ' || *s == '\t') {
    s++;
  }
  if (*s == 'v' || *s == 'V') {
    s++;
  }
  return isdigit((unsigned char)*s) != 0;
}

bool nhub_check_update(const char *app_id, const char *current, const char *latest, nhub_update_status_t *out_status) {
  if (!out_status) {
    return false;
  }
  memset(out_status, 0, sizeof(*out_status));
  if (!app_id || !valid_semver_input(current) || !valid_semver_input(latest)) {
    return false;
  }
  const nhub_app_entry_t *app = nhub_find_app(app_id);
  if (!app) {
    return false;
  }
  int cmp = nhub_cmp_semver(current, latest);
  out_status->app_id = app->id;
  out_status->repo = app->repo;
  out_status->semver_cmp = cmp;
  out_status->update_available = (cmp < 0);
  return true;
}

size_t nhub_count_installed_bins(const nhub_registry_app_t *app, const char *bin_dir, bool is_windows) {
  if (!app || !bin_dir || bin_dir[0] == '\0') {
    return 0U;
  }
  size_t total = is_windows ? app->windows_bin_count : app->linux_bin_count;
  size_t found = 0U;
#ifdef _WIN32
  const char sep = '\\';
#else
  const char sep = '/';
#endif
  size_t dir_len = strlen(bin_dir);
  bool has_trailing_sep = (dir_len > 0U && (bin_dir[dir_len - 1U] == '/' || bin_dir[dir_len - 1U] == '\\'));
  for (size_t i = 0U; i < total; i++) {
    const char *bname = is_windows ? app->windows_bins[i] : app->linux_bins[i];
    if (!nhub_valid_asset_name(bname)) {
      continue;
    }
    char full[512];
    int n = has_trailing_sep
                ? snprintf(full, sizeof(full), "%s%s", bin_dir, bname)
                : snprintf(full, sizeof(full), "%s%c%s", bin_dir, sep, bname);
    if (n <= 0 || (size_t)n >= sizeof(full)) {
      continue;
    }
#ifdef _WIN32
    struct _stat sb;
    if (_stat(full, &sb) == 0 && (sb.st_mode & _S_IFMT) == _S_IFREG) {
      found++;
    }
#else
    struct stat sb;
    if (stat(full, &sb) == 0 && S_ISREG(sb.st_mode)) {
      found++;
    }
#endif
  }
  return found;
}
