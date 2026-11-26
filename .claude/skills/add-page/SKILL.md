---
name: add-page
description: Add a new page (component demo) to the Raven Components gallery - the XML page, its include in main.xml, its sidebar entry in nav.c, its actions in C, and per-OS wording through strings.csv when the text differs between macOS and Windows. Use when asked to add, create or scaffold a page, demo or component in the gallery.
---

# Add a page to the gallery

A page has an id `<section>.<name>` (e.g. `custom.stepper`); everything keys off it.

## 1. The XML: `src/pages/<id>.xml`

```xml
<?xml version="1.0" encoding="UTF-8"?>
<Page Name="page.<id>" Kind="Custom" Title="Stepper" Subtitle="What it shows and how it is made (which files).">
	<Demo Title="Stepper" Note="One line about this demo.">
		<!-- widgets -->
	</Demo>
</Page>
```

- `Name` must be `page.<id>`: `nav.c` finds the page by it.
- `Kind="Custom"` for anything built in this app (orange CUSTOM pill); omit it for pure Raven widgets.
- `<Page>`, `<Demo>`, `<Field>`, `<Pill>`, `<QuickLink>`... are declared in `src/widgets.xml`. Raven's tags and attributes: `third_party/Raven/docs/XML.md`, `third_party/Raven/include/raven/raven_xml.h`.
- Give a `Name` to every widget C must find (`Rwidget_find(g_window, "name")`).
- Save the file LF (the repo's `.gitattributes` does it; Markdown tables break on CRLF).

## 2. Include it: `src/main.xml`

Add `<Include Source="pages/<id>.xml"/>` inside `<Switcher Name="pages">`, next to its section.

## 3. The sidebar: `src/nav.c`

Add `{ "<id>", "Title" }` to the section's table (`k_layout`, `k_custom`...). A title that differs per OS is `"@nav.<name>"` (read with `app_text`). New sections go in `k_sections` with an icon name from `src/icons/`.

## 4. Actions in C

- Page logic in an existing module (`src/demos.c` for small ones) or a new `src/<name>.c` with its declarations in `src/app.h` and its file in `APP_SOURCES` (`CMakeLists.txt`).
- Bind actions once at init (`Raction_bind("x.do", on_x, NULL)`); re-find widgets after a live reload: add a `*_bind_widgets()` call to `on_reload` in `src/main.c` if the page keeps widget handles or callbacks.
- Custom-painted tags: `Rxml_register_tag` before the window is built (see `segmented.c`, `datatable.c`).

## 5. Wording that differs per OS

If a text names an OS thing (Finder/Explorer, Cmd/Ctrl, NSMenu/Win32): write `Text="@page.<name>.<what>"` (also Title, Subtitle, Note, Tooltip, Placeholder; not Shortcut) and add the key to **all three** `platform/{macos,windows,stub}/strings.csv`. CMake fails the configure if one is missing. Shortcuts stay mac-style (`Super+...`) in XML; Windows converts them.

## 6. Verify

Build, then `APP_PAGE=<id> APP_SHOT=... ` (see the `run-app` skill) and look at the PNG. Check the sidebar entry, the breadcrumb, and the omni bar (`APP_TEST=omni`).
