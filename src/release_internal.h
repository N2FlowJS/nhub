#ifndef NHUB_RELEASE_INTERNAL_H
#define NHUB_RELEASE_INTERNAL_H

#include "nhub.h"

#define NHUB_MAX_RELEASE_ASSETS 256U

typedef struct nhub_release_asset {
  char name[129];
  char download_url[513];
  uint64_t size;
} nhub_release_asset_t;

typedef struct nhub_release_assets_info {
  char tag_name[65];
  char html_url[513];
  bool draft;
  bool prerelease;
  nhub_release_asset_t *assets;
  size_t asset_count;
} nhub_release_assets_info_t;

bool nhub_parse_release_assets(
    const char *json_text,
    nhub_release_assets_info_t *out_info);

void nhub_release_assets_free(nhub_release_assets_info_t *info);

#endif /* NHUB_RELEASE_INTERNAL_H */
