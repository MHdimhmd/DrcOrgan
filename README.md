# DexOrgan 2.0 (development preview)

Offline, rule-based desktop organizer for Windows 10/11, written in C++20 (Qt 6 Widgets, SQLite, Win32).

## Status
| Part | State |
|---|---|
| Core: rules, scan, preview plan, safe moves, history, undo, recovery, icons | Built with GCC on Linux, automated tests pass |
| Qt user interface | Written, **never compiled or run**. Expect compile fixes on the first build |
| Windows platform code | Written, **never compiled or run** |
| EXE, performance figures | Not produced, not measured |

## Get a Windows build without installing tools
Push this folder to a GitHub repository, open **Actions → Windows build → Run workflow**, then download the `DexOrgan-win64` artifact. If it fails, the log shows the first error.

## Build locally
See [docs/build.md](docs/build.md). Short form: set `QT_DIR` and `VCPKG_ROOT`, then run `scripts\package_windows.bat`.

## Use
Organize → Scan Desktop → review → Organize Selected → confirm. Files go to `Desktop\DexOrgan\...`. Undo is in History. Data lives in `%LOCALAPPDATA%\DexOrgan`. Try it on copies of files first.

## Not implemented
- Applications page: Start Menu / Registry shortcut discovery (desktop .lnk and .url files are categorized)
- Duplicate Detector, Storage Analyzer, Batch Rename, Desktop Monitor, Scheduled Scan
- Multiple profiles, subfolder scanning, creation-date rules
- DWM blur backdrop (the glass uses per-pixel transparency only, the desktop behind is not blurred)
- Organic morphing beyond the opening animation, panel morphing, closing morph (closing is a fade)
- Installer, schema migrations beyond version 1, database restore screen
- UI tests, performance tests, memory-leak runs
- "Modify destination" edits a folder, not the new file name (conflicts get an automatic " (1)" suffix)
