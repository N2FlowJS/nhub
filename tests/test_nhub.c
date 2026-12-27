#include "nhub.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                          \
  do {                                                                       \
    if (!(cond)) {                                                           \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
      return 1;                                                              \
    }                                                                        \
  } while (0)

int main(void) {
  CHECK(nhub_cmp_semver("1.35.51", "1.35.52") < 0);
  CHECK(nhub_cmp_semver("v2.4.34", "2.4.34") == 0);
  CHECK(nhub_cmp_semver("2.5.0", "2.4.99") > 0);
  CHECK(nhub_is_update_available("1.35.51", "v1.35.52") == true);
  CHECK(nhub_is_update_available("1.35.52", "v1.35.52") == false);

  size_t count = 0U;
  const nhub_app_entry_t *apps = nhub_builtin_apps(&count);
  CHECK(apps != NULL && count == 2U);
  CHECK(strcmp(apps[0].id, "nbase") == 0);
  CHECK(strcmp(apps[1].id, "nflow") == 0);
  printf("nhub tests passed (%zu apps verified)\n", count);
  return 0;
}
