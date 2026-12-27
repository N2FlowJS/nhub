# nhub — N2FlowJS Central Hub, Updater & Launcher

Central manager responsible for checking, verifying (SHA-256), installing, updating, and launching all **N2FlowJS** applications (`nbase`, `nflow`, and future tools) from one place.

## Features (Planned & Initial Core)

- **App Registry (`registry/apps.json`)** — Declarative catalog of N2FlowJS products, GitHub Release repositories, default ports, and binaries.
- **Pure C11 SemVer & Updater Core (`include/nhub.h`, `src/semver.c`)** — Zero-dependency version comparison (`cmp_semver`) and update eligibility logic with unit tests.
- **`nhub-cli` (`apps/nhub_cli.c`)** — Command-line entry point to inspect the app registry and compare versions.
- **Shared UI (`N2FlowJS/nui`)** — Upcoming desktop Hub (Win32 & Linux GTK3) styled directly with `nui`.

## Build & Test

```bash
cmake -S . -B /tmp/nhub-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/nhub-build -j
ctest --test-dir /tmp/nhub-build --output-on-failure
```

## Windows AV Safety Rules

- Never embed large static asset blobs (`RCDATA` fonts/images) into `.exe` binaries.
- Always attach PE `VERSIONINFO` (`COMPANY_NAME=N2FlowJS`) from `project.conf`.
- Download updates to `%TEMP%`, verify SHA-256 checksums, and launch visible installers cleanly.

## License

MIT License — © 2026 N2FlowJS
