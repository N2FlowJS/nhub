#ifndef NHUB_SEMVER_INTERNAL_H
#define NHUB_SEMVER_INTERNAL_H

#include <stdbool.h>

/* Strictly validate semver string:
 * optional whitespace, optional v/V, 1..3 non-overflowing decimal parts,
 * optional -prerelease identifiers, optional +build identifiers. */
bool nhub_semver_is_valid(const char *s);

#endif
