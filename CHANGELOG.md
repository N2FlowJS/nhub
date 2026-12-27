# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed
- **Reject Single-Dot Asset Name (`src/release.c`, `tests/test_nhub.c`)**: Guard `nhub_valid_asset_name()` against `"."` (as well as `".."`, slashes, and backslashes) and expand `nhub_registry_parse()` rejection tests (missing/empty `organization`, invalid app `id`, port `65536`, backslash Windows binary, `"."` asset, trailing JSON tokens, and `NULL` output).
- **Host Path Separator in `nhub_count_installed_bins()` (`src/registry.c`, `tests/test_nhub.c`)**: Use host OS path separator (`\` on `_WIN32`, `/` on POSIX, avoiding duplicate trailing separators) instead of switching on `is_windows`, so probing `windows_bins` works cleanly on POSIX/WSL too.

### Added
- **Android NDK CMake Guard (`CMakeLists.txt`, `tests/test_nhub_cli.cmake`)**: Skip desktop GTK3/Win32 `nhub-studio` cleanly when `ANDROID` is defined (`NHUB_BUILD_STUDIO AND NOT ANDROID`); expanded `nhub_cli_smoke` to verify `nhub-cli verify` rejects missing `SHA256SUMS.txt` filenames and `nhub-cli registry` rejects malformed JSON (`port=0`, traversal repo `../evil`).
- **SemVer 2.0.0 Prerelease Precedence (`src/semver.c`, `tests/test_nhub.c`, `tests/test_nhub_cli.cmake`)**: Extended `nhub_cmp_semver()` (used by `nhub_is_update_available()` and `nhub_check_update()`) to compare `-prerelease` dotted numeric/lexicographic identifiers and treat prereleases (e.g. `1.35.52-rc.1`) as strictly lower than final releases while ignoring `+build` metadata, with expanded unit and `nhub-cli cmp` / `check` / `release-urls` / `verify` tests (covering `NULL`/leading-zero prerelease, `+build` metadata equality, Windows `windows_bins` & `NULL`/empty `bin_dir` probes, buffer-truncation, traversal-tag, mixed-case hex, and multi-line CRLF `*./` `SHA256SUMS.txt` checks).
- **`nhub-studio` Installed-Binary Probe & Headless Smoke Test (`apps/nhub_studio.cpp`, `CMakeLists.txt`, `tests/test_nhub_studio.cmake`)**: Integrated `nhub_count_installed_bins()` into `HubSnapshot` across Linux GTK3 (new `Installed Bins` KPI card, per-app `[installed X/Y]`, reload preserving custom paths) and Win32 (`[installed X/Y]` on app cards), plus `--registry <path>`, `--bin-dir <dir>`, `--version`/`--help`, strict flag error checks, and headless `--dump-status` verified by `nhub_studio_smoke` in CTest (including empty `bin-dir`, missing-registry `built-in` fallback, missing `--bin-dir`/`--registry` values, and unknown options).
- **Update Check & Installed-Binary Status (`include/nhub.h`, `src/registry.c`, `apps/nhub_cli.c`, `tests/test_nhub.c`, `tests/test_nhub_cli.cmake`)**: Added `nhub_check_update()` and cross-platform `nhub_count_installed_bins()`, plus CLI commands `nhub-cli check <app> <cur> --latest <ver>` and `nhub-cli status <apps.json> <bin-dir>` with unit and smoke tests (including missing `bin-dir` reporting `installed=0/`, missing registry rejection, and missing argument failure).
- **Native Desktop Hub (`apps/nhub_studio.cpp`, `CMakeLists.txt`)**: Added optional `NHUB_BUILD_STUDIO=ON` target (`nhub-studio`) for both Linux GTK3 and Windows Win32 GDI built directly on shared **`nui`** headers (`nui_gtk3.hpp`, `nui_win32.hpp`, `nui_tokens.h`) with Light/Dark toggle, KPI row, `registry/apps.json` loading (`nhub_registry_load_file()` with built-in fallback), and safe Releases launcher.
- **Pure C11 JSON App Registry Loader & Validator (`include/nhub.h`, `src/registry.c`, `apps/nhub_cli.c`, `tests/test_nhub.c`, `tests/test_nhub_cli.cmake`)**: Added `nhub_registry_parse()`, `nhub_registry_load_file()`, `nhub_registry_find()`, and `nhub_registry_free()` to parse and validate `registry/apps.json` (organization, unique app IDs, `nhub_valid_repo`, ports `1..65535`, safe per-OS binary names via `nhub_valid_asset_name`), exposed `nhub-cli registry [apps.json]`, and verified valid and malformed/path-traversal inputs with unit and CLI tests.
- **GitHub Actions CI (`.github/workflows/ci.yml`)**: Added CI workflow covering `linux-release`, `linux-asan` (ASan + UBSan), and `windows-msvc` Release builds with CTest execution and concurrency cancel-in-progress.
- **Pure C11 SHA-256 & Checksum Verification (`include/nhub.h`, `src/sha256.c`, `tests/test_nhub.c`, `tests/test_nhub_cli.cmake`)**: Added zero-dependency FIPS 180-4 SHA-256 (`nhub_sha256_bytes`, `nhub_sha256_hex`, `nhub_sha256_file`), `SHA256SUMS.txt` line parsing/lookup (`nhub_parse_sha256sums_line`, `nhub_lookup_sha256sums`), and constant-time-style case-insensitive file verification (`nhub_verify_file_sha256`), with edge-case unit and CLI tests covering comments/comment-only files, empty/NULL inputs, trailing whitespace, empty registry files, short/invalid hex, `*./` prefix stripping, and tiny output buffers.
- **GitHub Release URL & Registry Validation (`src/release.c`, `src/semver.c`)**: Added `nhub_find_app()`, `nhub_valid_repo()`, `nhub_valid_tag()`, `nhub_valid_asset_name()`, `nhub_valid_github_url()`, and `nhub_build_release_urls()`.
- **CLI Commands & Tests (`apps/nhub_cli.c`, `tests/test_nhub.c`, `tests/test_nhub_cli.cmake`)**: Added `info`, `sha256`, `verify`, `release-urls`, and `--version`/`--help` commands to `nhub-cli`, enabled `-Wshadow -Wconversion -Werror`, and added NIST SHA-256 test vectors + CLI CTest smoke tests (`nhub_suite`, `nhub_cli_smoke`).

## [0.1.0] - 2026-12-27

### Added
- Initial `nhub` C11 scaffold (`nhub_cmp_semver`, `nhub_is_update_available`, `nhub_builtin_apps`, `nhub-cli`, and `registry/apps.json`).
