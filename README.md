# nhub — N2FlowJS Central Hub, Updater & Launcher

Central manager responsible for discovering, verifying (SHA-256), checking updates, and launching **N2FlowJS** applications (`nbase`, `nflow`, and custom registry tools) from one place.

## Features

- **App Registry (`registry/apps.json`)** — Declarative catalog of N2FlowJS products, GitHub Release repositories, default loopback ports, and per-platform binaries (`--registry <apps.json>`).
- **Pure C11 SemVer, Release & SHA-256 Core (`include/nhub.h`, `src/`)** — Zero-dependency SemVer comparison (`nhub_cmp_semver`), FIPS 180-4 SHA-256 verification (`SHA256SUMS.txt` / hex), GitHub Release JSON parsing & URL safety validators, and non-blocking `127.0.0.1` service port probing.
- **`nhub-cli` (`apps/nhub_cli.c`)** — Command-line hub with full `--json` parity across all commands (`list`, `info`, `registry`, `check`, `status`, `cmp`, `sha256`, `verify`, `release-urls`, `api-url`, `parse-release`, `release-assets`, `inspect-release`, `install`, `self-update`), AV-safe SHA-256-verified per-user app installer and self-updater, automatic prefix/registry discovery, and `daemon_ready`/`studio_ready` reporting.
- **Native Desktop Hub (`nhub-studio`, `apps/nhub_studio.cpp`)** — Cross-platform GTK3 (Linux) and Win32 (Windows) desktop application styled with shared `../nui/include` Light/Dark design tokens, official N2FlowJS desktop/PE/NSIS icons (`assets/nhub.ico`, `assets/nhub-256.png`, `packaging/linux/nhub-studio.desktop`), live localhost service status badges, one-click **`Update Hub`** self-update, app `Install`/`Update` (SHA-256 verified), daemon `Start`, and Studio `Launch`, release verification inspector, and headless `--dump-status` JSON output.

## Build & Test

```bash
# Headless CLI & library tests
cmake -S . -B /tmp/nhub-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/nhub-build -j
ctest --test-dir /tmp/nhub-build --output-on-failure

# With native desktop nhub-studio (GTK3 on Linux, Win32 on Windows)
cmake -S . -B /tmp/nhub-studio -DCMAKE_BUILD_TYPE=Release -DNHUB_BUILD_STUDIO=ON
cmake --build /tmp/nhub-studio -j
ctest --test-dir /tmp/nhub-studio --output-on-failure
```

## Windows AV Safety Rules

See [AGENTS.md](AGENTS.md) for permanent rules:
- Never embed large static asset blobs (`RCDATA` fonts/images) into `.exe` binaries.
- Never combine `WinHttp*` + writing `.exe` to `%TEMP%` + silent `ShellExecuteA(..., "/S", ...)`.
- Always attach PE `VERSIONINFO` (`COMPANY_NAME=N2FlowJS`) from `project.conf` and `taskkill` shipped binaries in `packaging/windows/nhub.nsi`.

## License

MIT License — © 2026 N2FlowJS
