#ifndef NHUB_H
#define NHUB_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NHUB_VERSION_STR "0.1.0"

typedef struct nhub_app_entry {
  const char *id;
  const char *repo;
  unsigned short default_port;
  const char *summary;
} nhub_app_entry_t;

/* Compare two semver strings (leading 'v'/'V' allowed).
 * Returns <0 if a<b, 0 if a==b, >0 if a>b. */
int nhub_cmp_semver(const char *a, const char *b);

/* True when latest is strictly newer than current. */
bool nhub_is_update_available(const char *current, const char *latest);

/* Built-in registry of managed N2FlowJS applications. */
const nhub_app_entry_t *nhub_builtin_apps(size_t *out_count);

#ifdef __cplusplus
}
#endif

#endif /* NHUB_H */
