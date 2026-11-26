# Raven Components

A gallery app for [Raven](third_party/Raven), a C11 GUI library: windows in XML, Vulkan rendering, live reload. One page per component. Targets: **macOS** and **Windows 10/11**; other systems build against a stub.

## Build, run, verify

Windows (MSVC is the default; MinGW-w64 GCC is the cross-check):

- `.\run.bat` · `.\run.bat release` · `.\run.bat mingw` · `.\run.bat --build-only`: configure on first use, build, start (`./run.sh` in Git Bash hands over to it). Write the `.\`: PowerShell, and shells with `NoDefaultCurrentDirectoryInExePath`, do not look in the current folder.
- By hand: `cmake --preset windows-msvc` once, then `cmake --build --preset windows-msvc-debug` (or `-release`). Exe: `build/windows-msvc/<Config>/raven_app.exe`.
- After touching `platform/windows/`, also build `windows-mingw-debug`: the toolchains disagree in places (MinGW's libuuid already defines `FOLDERID_*`).
- Debug has a console (stderr logs); Release is GUI-subsystem with a static CRT, so it prints nothing.

macOS: `./run.sh` (bundle in `build/raven_app.app`). It cannot be built from Windows: keep `.m` edits minimal and say they are untested.

Verify without clicking: `APP_PAGE=<page id> APP_TEST=<scenario> APP_SHOT=<file>.tga <exe>` renders about 2.5 s, writes the window and quits. Scenarios (`src/selftest.c`): `action:<name>` (with `APP_TEST_LABEL=<label>` it prints that label), `click:X,Y`, `wheel:N`, and named ones. The `/run-app` skill converts shots to PNG and captures OS popups (native menu, dialogs), which `APP_SHOT` cannot see.

## Layout

- `src/`: the portable app. C modules (one per custom widget or page family) and XML (`main.xml`, `widgets.xml`, `pages/*.xml`), all live-reloaded.
- `platform/native.h`: everything the app asks of the OS. `platform/macos/` (Objective-C), `platform/windows/` (C: Win32, COM, WinRT, WinHTTP), `platform/stub/` implement it; CMake compiles one. `platform/common/`: portable helpers for platform code.
- `platform/<os>/strings.csv`: the wording that differs per OS ("Finder" / "Explorer", Cmd / Ctrl).
- `third_party/Raven`: git submodule. Never edit it. API: `third_party/Raven/include/raven/*.h`; XML rules: `third_party/Raven/docs/XML.md`.

## Rules that are easy to get wrong

- **Platform wording**: XML `Text="@key"`; C `Rtr("key")`; static C tables hold `"@key"` and read it with `app_text()` at use time. Never keep an `Rtr` pointer: the table reloads when the CSV is saved.
- Every key must be in all three `strings.csv`; CMake stops with the list of what is missing, and also checks each `@key` / `Rtr("key")` used in `src/`. A line inside a multi-line CSV value must not start with `word,`.
- `@key` does not apply to `Shortcut`, `Name`, `On*` and other non-text attributes (Raven `src/core/locale.c`, `rvn_locale_attribute_is_text`).
- **Never add a `*.csv` or a `<Widgets>` XML under `src/` unless it is for every OS**: Raven auto-loads them from the folder of `main.xml` and all its subfolders.
- **Shortcuts** are written as on macOS (`Super+K`). On Windows, `native_adapt_shortcuts()` (`platform/windows/native_win32.c`) makes the MenuItem and window `<Shortcut>` ones Ctrl ones, with per-action exceptions in `k_windows_keys` (Ctrl+Y, Alt+Left...). Raven gives no shortcut back from a built widget, so it re-reads the XML source and pairs items by action + text in document order. Every window built from its own file (`multiwindow.c`) and every menu built from an XML string in C must call it, again after a live reload.
- `native_shutdown()` runs **before** `Rshutdown()`: it stops HTTP threads so nothing posts to Raven once it is gone.
- A live reload rebuilds widgets: whatever binds to them runs again in `on_reload` (`src/main.c`).
- Native callbacks run on the UI thread. Worker threads hand results back with `Rtask_post`; asynchronous OS calls post their status too (callers write labels right after calling).
- XML and CSV stay LF (`.gitattributes`): Raven's Markdown tables break on CRLF.

## Windows code

- Windows 10/11 only. Headers target `_WIN32_WINNT=0x0A00`, but anything newer than Windows 10 1507 is looked up with `GetProcAddress` (`GetDpiForWindow`) or gated by build (`win32_build()`; the uxtheme dark-mode ordinals need 18362+).
- W functions only, through `win32_widen` / `win32_narrow` (UTF-8 to UTF-16 and back; free with `free`).
- COM is a single-threaded apartment on the UI thread (`native_init`). C COM uses `COBJMACROS` or `lpVtbl`; WinRT interface ids are defined locally (no import library has them).
- `app.rc` embeds `app.manifest` (Windows 10/11, UTF-8 code page, Common Controls 6); the linker's manifest is off (`/MANIFEST:NO`).

## Style

C11, tabs, braces on the same line, `snake_case`, `g_` for globals and `k_` for constant tables. Comments are short plain sentences saying why, in the tone of the existing code.
