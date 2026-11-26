---
name: add-native-service
description: Add or change a native OS service of the Raven Components app (something Raven does not wrap, like a system dialog, notification, clipboard format, shell action) across platform/native.h, the macOS (Objective-C), Windows (Win32/COM/WinRT C) and stub implementations, plus per-OS strings. Use when asked to add a native feature, call a Windows or macOS API, or port a macOS-only feature to Windows.
---

# Add a native service

The contract is `platform/native.h`. Each OS implements all of it; CMake compiles one folder. A service missing on one OS must still exist there and return `R_FALSE` (or call the callback with a status), so callers can fall back on Raven.

## 1. First check Raven

Raven may already wrap it on every OS: `third_party/Raven/include/raven/raven_shell.h` (taskbar, tray, badge, attention), `raven_dialogs.h` (file dialogs, message boxes, notifications), `raven_core.h` (`Ropen_url`, timers, `Rtask_post`). Prefer Raven's call; a native one is only for what Raven lacks.

## 2. The contract: `platform/native.h`

- `native_<verb>_<thing>(...)`, returns `int` (`R_TRUE` / `R_FALSE`), UTF-8 strings, Raven ids (`Rid`) for windows.
- Results that come later go through a callback typedef; the comment says it runs on the UI thread.
- Neutral names and comments: no "Finder", "Dock", "Explorer" in the contract.

## 3. Implementations

**Windows** (`platform/windows/`, C, Windows 10/11):

- New file `native_<area>_win32.c` (add it to the `WIN32` list in `CMakeLists.txt`, with its import library in `target_link_libraries` if new).
- `#include "win32_util.h"` (`win32_widen`/`win32_narrow`, `win32_hwnd(Rid)`, `win32_build()`, `win32_error_text`). W functions only.
- APIs newer than Windows 10 1507: `GetProcAddress` + fallback, or gate on `win32_build()`. Undocumented ones (uxtheme ordinals): build-gated, failure tolerated.
- COM: STA already initialized on the UI thread (`native_init`); `#define COBJMACROS` before the headers, or `obj->lpVtbl->Method(obj, ...)`. Release every interface on every path (`goto done` cleanup). WinRT from C: define IIDs locally from the SDK `.idl` (`C:/Program Files (x86)/Windows Kits/10/Include/<ver>/winrt/*.idl`), `RoGetActivationFactory` / `RoActivateInstance`, `HSTRING` via `WindowsCreateString` / `WindowsDeleteString`.
- Blocking work (network, disk, slow COM) on a thread (`CreateThread`), result back with `Rtask_post`. Never touch Raven widgets off the UI thread.
- Statuses meant for the user: post them (`Rtask_post`) rather than calling back inside the call: callers often write a label right after calling.

**macOS** (`platform/macos/native_macos.m`, Objective-C, ARC): AppKit on the main thread; completion handlers hop back with `Rtask_post`. It cannot be compiled from Windows: keep it small, mirror existing patterns, and report it untested.

**Stub** (`platform/stub/native_stub.c`): `return R_FALSE;` or a Raven fallback.

## 4. Caller, page and wording

- Call from `src/` (usually `src/demos.c`), handling `R_FALSE` with a visible fallback or message.
- OS-specific wording through keys in all three `platform/*/strings.csv` (`Rtr("key")` in C, `@key` in XML). CMake fails if one table lacks a key.
- Update the page that shows the service and the "Native services" table of `README.md`.

## 5. Verify

Build `windows-msvc-debug` **and** `windows-mingw-debug`; then a strict pass on the new file:

```sh
gcc -std=c11 -fsyntax-only -Wall -Wextra -Wshadow -Wno-unused-parameter -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 \
  -Isrc -Iplatform -Iplatform/common -Iplatform/windows -Ithird_party/Raven/include -Ithird_party/Raven/web/include <file>.c
```

Run it with `APP_TEST=action:<name>` (+ `APP_TEST_LABEL`) and the `run-app` skill. For a Release build, `dumpbin /dependents` must list system DLLs only.
