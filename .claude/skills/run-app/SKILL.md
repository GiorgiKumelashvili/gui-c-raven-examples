---
name: run-app
description: Build, launch and visually verify the Raven Components app on Windows (MSVC or MinGW) or macOS - headless screenshots of a page after driving it (APP_PAGE / APP_TEST / APP_SHOT), PNG conversion, and captures of OS popups such as the native context menu or file dialogs. Use after changing C, XML, strings or platform code, or when asked to run, screenshot or check the app.
---

# Run and verify the app

## 1. Build

Windows, from the repository root (Git Bash paths shown):

```sh
cmake --preset windows-msvc                       # first time only
cmake --build --preset windows-msvc-debug --parallel 2>&1 | grep -E " error |warning C|raven_app.vcxproj ->" | grep -v third_party
```

- Exe: `build/windows-msvc/Debug/raven_app.exe` (Release: `.../Release/`, GUI subsystem, prints nothing).
- Touched `platform/windows/`? Also `cmake --preset windows-mingw-debug` + `cmake --build --preset windows-mingw-debug` (exe in `build/windows-mingw-debug/`). Both must build.
- Changed a `strings.csv`? The build reconfigures; a FATAL_ERROR lists missing keys per OS.
- Raven's own warnings (`third_party\Raven\...`) are known noise: filter them, never fix them.

macOS: `./run.sh` builds `build/raven_app.app`. Not buildable from Windows.

## 2. Look at a page (headless)

`APP_SHOT` renders about 2.5 s, writes the window to a 32-bit TGA and quits. Put shots in the session scratchpad, never in the repo.

```sh
SHOT="<scratchpad>/home.tga"
APP_PAGE=custom.http APP_TEST=http APP_SHOT="$SHOT" timeout 60 ./build/windows-msvc/Debug/raven_app.exe
python .claude/skills/run-app/tga2png.py "$SHOT"      # prints the PNG path: open it with Read
```

- `APP_PAGE`: a page id from `src/nav.c` (`home`, `custom.nativemenu`, `nav.menubar`...).
- `APP_THEME`: a look (`WindowsLight`, `MacOSDark`, `RavenLight`...).
- `APP_TEST` (`src/selftest.c`):
  - `action:<name>`: fires an action (`notify.simple`, `finder.save`, `native.open`...). With `APP_TEST_LABEL=<label name>` it prints `[selftest] <label> = <text>` on stderr: use it to read a status without a screenshot.
  - `click:X,Y`: a click in logical units. Screenshot pixels / `Rwindow_get_scale` (1.25 on this laptop) give logical units. The menu bar items on Windows sit at y=14 (Edit x=64, Go x=154, Window x=205).
  - `wheel:N`: N wheel notches over the middle of the page (negative scrolls down).
  - named scenarios: `datatable`, `popover`, `omni`, `http`, `multiwindow`... (read the file).

## 3. OS popups (APP_SHOT cannot see them)

The native context menu, the file dialogs and toasts are windows of the system. Start the app in the background with a test that opens one, capture the screen area of the app's top window, then kill it:

```sh
(APP_PAGE=custom.nativemenu APP_TEST=action:native.open APP_SHOT="<scratchpad>/x.tga" ./build/windows-msvc/Debug/raven_app.exe > /dev/null 2>&1 &)
sleep 4
powershell -NoProfile -ExecutionPolicy Bypass -File .claude/skills/run-app/window-shot.ps1 -Process raven_app -Out "<scratchpad>/menu.png"
taskkill //IM raven_app.exe //F
```

`window-shot.ps1` reads only that window's rectangle, never the whole desktop. Do not screenshot file dialogs: they show the user's folders. Check a dialog by its title instead (foreground window: `GetForegroundWindow` + `GetWindowText` from PowerShell), as the class `#32770` with the expected title.

## 4. Side effects to know

- `notify.*` actions show real toasts and, the first time, write `HKCU\Software\Classes\AppUserModelId\Raven.Components` (by design).
- `finder.home`, `finder.downloads`, `finder.reveal` open Explorer windows: do not run them unasked, and never kill `explorer.exe`.
- The helpers name their output `[ai_gen_ed]-<name>` (the user's rule for files written by generated code).

## 5. Report

Say what was built (preset, warnings in app code), what was run and seen, and what could not be checked (macOS, anything needing a human: sound, a toast actually appearing).
