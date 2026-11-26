# Raven Components

A gallery app that shows what [Raven](https://github.com/oscar-soirey/Raven) (a lightweight GUI library in C) can do. Each component has its own page, and the ones Raven doesn't ship are built here on top of it and listed in a separate **Custom** section.

![Welcome page](docs/images/welcome.png)

## Build

Raven is a git submodule, so clone with `--recursive`:

```sh
git clone --recursive https://github.com/GiorgiKumelashvili/gui-c-raven-examples.git
cd gui-c-raven-examples
```

Already cloned without it?

```sh
git submodule update --init --recursive
```

**Requirements (macOS):**

- Xcode command line tools: `xcode-select --install`
- CMake: `brew install cmake`
- Vulkan through MoltenVK: `brew install molten-vk`
- Internet on the first configure (Raven downloads the Vulkan headers)

**Requirements (Windows 10 or 11):**

- Visual Studio 2022 or 2026 with the "Desktop development with C++" workload (MSVC and the Windows SDK)
- CMake 3.21 or newer: `winget install Kitware.CMake`
- A GPU driver with Vulkan (every current Intel, AMD and NVIDIA driver has it)
- Internet on the first configure (Raven downloads the Vulkan headers)
- Optional: MinGW-w64 GCC and Ninja, for the `windows-mingw-*` presets

Each system gets its own native services: the context menu, file dialogs, notifications, the badge of the app icon and HTTP (see [Native services](#native-services)). On other systems the app falls back to Raven's own widgets where it can.

## Run

macOS, or Git Bash on Windows:

```sh
./run.sh
```

Windows (Command Prompt or PowerShell):

```bat
.\run.bat               :: Debug with Visual C++ (a console shows the log)
.\run.bat release       :: Release: a window only, no console
.\run.bat mingw         :: Debug with MinGW-w64 GCC + Ninja
```

The scripts configure and build when needed, then start the app. On macOS it is built into `build/` as an app bundle (`build/raven_app.app`) because notifications only work for bundles. On Windows the CMake presets build into `build/<preset>/` (`build/windows-msvc/Debug/raven_app.exe`); the presets also work from VS Code's CMake Tools or `cmake --preset windows-msvc && cmake --build --preset windows-msvc-debug`. A Windows Release build links the C runtime statically: the `.exe` runs on any Windows 10 or 11 without the Visual C++ redistributable.

Pages are XML files in `src/pages/`: save one while the app is running and the window reloads. So does `platform/<os>/strings.csv`.

Optional environment variables for debugging:

| Variable | Effect |
|---|---|
| `APP_PAGE=custom.datatable` | Open on that page |
| `APP_THEME=MacOSLight` | Start with another look |
| `APP_SHOT=/tmp/x.tga` | Save a screenshot of the window and quit |
| `APP_TEST=action:notify.simple` | With `APP_SHOT`: fire an action first (`APP_TEST_LABEL=notify_status` prints a label after it); also `click:X,Y`, `wheel:N` and the scenarios of `src/selftest.c` |

## Native services

`platform/native.h` lists what the app asks of the operating system; each system implements it in its own folder, and CMake compiles only the folder of the system being built:

| Service | macOS (`platform/macos/`) | Windows (`platform/windows/`) |
|---|---|---|
| Context menu | NSMenu with SF Symbols | `TrackPopupMenuEx` with Segoe Fluent icons, dark or light with the app |
| File dialogs | NSOpenPanel / NSSavePanel as sheets | `IFileOpenDialog` / `IFileSaveDialog` |
| Show the file, open a folder | Finder (NSWorkspace) | Explorer (`SHOpenFolderAndSelectItems`, known folders) |
| Notifications | UNUserNotificationCenter (the app is a bundle) | WinRT toasts from C (the app registers its AppUserModelID under `HKEY_CURRENT_USER`) |
| Badge, attention | Dock badge, bounce | taskbar overlay icon, `FlashWindowEx` |
| HTTP (JSON) | NSURLSession | WinHTTP on a thread (`platform/common/json_pretty.c` checks the JSON) |
| Shortcuts | as written in `main.xml` (Super is Command) | made Ctrl ones, with the habits of Windows (Ctrl+Y, Alt+Left / Alt+Right) |

The wording that differs between systems ("Finder" or "Explorer", Cmd or Ctrl) is in `platform/<os>/strings.csv`: the XML shows a key with `Text="@key"`, C with `Rtr("key")`. The tables must have the same keys: CMake stops with the list of what is missing. They live outside of `src/` because Raven loads every string table it finds next to `main.xml`.

## Examples

Pages tagged **RAVEN** use only what the library provides. Pages tagged **CUSTOM** are made in this app, either painted with Raven's drawing API or composed from its widgets.

![Dock area with a terminal over the content](docs/images/dock-area.png)

![Choice and lists: combo boxes and a reorderable list](docs/images/choice-lists.png)

| Section | Pages |
|---|---|
| Getting started | Welcome, Themes & looks (macOS, Liquid Glass, Windows 11, GNOME, Raven) |
| Layout | Boxes & grids, Splitter, Tabs, Collapse, Dock area, Surfaces & effects |
| Buttons & inputs | Buttons, Checks & switches, Text fields, Numbers & sliders, Choice & lists, Color picker |
| Navigation | Menu bar, Context menu, Breadcrumbs, Pagination |
| Data | Tree, Table |
| Date & time | Date picker, Time picker |
| Overlays & feedback | Alert, Modal, Toast, Tooltip, Progress |
| Text & code | Typography & Markdown, Code editor |
| Tools | Node graph, Timeline |
| **Custom** | Native context menu (NSMenu, Win32), Finder panels / Explorer dialogs, native notifications, Data table, Button group, Segmented control, Popover, Omni bar (Cmd+K, Ctrl+K on Windows), File input, Plain textarea, Virtual list (1M rows), Canvas, Accordion (native and neobrutalism), Simple HTTP, Scroll speeds, Windows & shared state |

Where to find the code:

- `src/main.xml`: the window (menu bar, sidebar, page switcher)
- `src/widgets.xml`: tags declared in XML (`Page`, `Demo`, `ButtonGroup`, `FileInput`, ...)
- `src/pages/*.xml`: one file per page
- `src/*.c`: custom widgets and the actions of the pages (`datatable.c`, `segmented.c`, `popover.c`, `omnibar.c`, ...)
- `platform/native.h`: the native services; `platform/macos/`, `platform/windows/`, `platform/stub/`: their implementations, the wording of each system (`strings.csv`) and its resources (`Info.plist.in`, `app.rc`, `app.manifest`)

## License

This repository has no license file yet. Raven has its own license: see `third_party/Raven/LICENSE`.
