#include "nhub.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "list") == 0) {
    size_t n = 0U;
    const nhub_app_entry_t *apps = nhub_builtin_apps(&n);
    for (size_t i = 0U; i < n; i++) {
      printf("%-8s  %-16s  :%u  %s\n",
             apps[i].id, apps[i].repo, (unsigned int)apps[i].default_port, apps[i].summary);
    }
    return 0;
  }
  if (argc == 4 && strcmp(argv[1], "cmp") == 0) {
    int c = nhub_cmp_semver(argv[2], argv[3]);
    printf("%d\n", c);
    return 0;
  }
  printf("nhub-cli v%s — N2FlowJS Central Hub & Updater\n", NHUB_VERSION_STR);
  printf("Usage:\n");
  printf("  nhub-cli list               List managed N2FlowJS apps\n");
  printf("  nhub-cli cmp <a> <b>        Compare two semver strings\n");
  return 0;
}
