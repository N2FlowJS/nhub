# Repository Rules — `nhub`

## Language & Architecture
- Core library (`nhub_static`), CLI (`nhub-cli`), tests (`test_nhub`), and native desktop Studio (`nhub-studio`) are pure **C11 / C++17** with zero third-party runtime dependencies (desktop Studio uses native GTK3 on Linux, Win32 GDI on Windows, and shared `../nui/include` headers when present).
- Never commit `dataset/` or generated release artifacts to Git.

## Windows AV / Heuristic Safety Rules (Permanent)
To prevent false-positive heuristic detections (e.g. Symantec `Heur.AdvML.B`) on unsigned open-source Windows binaries:
1. **Never embed large static asset blobs** (JS/CSS/TTF/PNG arrays or `RCDATA` fonts) into `.exe` binaries.
2. **Never combine `WinHttp*` + writing an `.exe` to `%TEMP%` + `ShellExecuteA(..., "/S", ...)`** inside `nhub-cli.exe` or `nhub-studio.exe`. Inspect releases, verify SHA-256 checksums, open official GitHub Release pages in the user's browser, or launch already-installed local binaries cleanly via `CreateProcessA`.
3. **Always keep `VERSIONINFO` (`packaging/windows/nhub.rc.in`)** attached to every Windows `.exe` target, reading metadata and `VERSION` from `project.conf`.
4. **Always `taskkill` all shipped binaries** (`nhub-studio.exe`, `nhub-cli.exe`) in `packaging/windows/nhub.nsi` before overwriting or uninstalling.
