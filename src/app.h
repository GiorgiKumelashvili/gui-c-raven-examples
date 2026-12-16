#ifndef RAVEN_APP_H
#define RAVEN_APP_H

#include <Raven.h>
#include "native.h" /* platform/native.h: the services of the operating system */

/* where main.xml lives (CMake gives the source folder, so live reload follows it) */
#ifndef APP_UI_DIR
#define APP_UI_DIR "."
#endif
/* platform/<os>: where strings.csv, the wording of this system, lives */
#ifndef APP_PLATFORM_DIR
#define APP_PLATFORM_DIR "."
#endif

/* The main window. Widgets are looked up by name each time they are needed:
 * a live reload of the XML may have rebuilt them. */
extern Rid g_window;

/* Shows a short message in the toast of the window. */
void app_toast(const char* text, RToastKind kind);

/* "@key": the text of the key in platform/<os>/strings.csv (as XML attributes
 * do); any other text as it is. The result is valid until the next reload of
 * the strings: copy it to keep it. */
const char* app_text(const char* text);

/* Window event hooks: the window has one hook; the parts of the app that
 * need to see raw input (popover, data table column drag) chain here. */
typedef int (*AppEventHook)(const REvent* event);
void app_add_event_hook(AppEventHook hook);

/* nav.c: the sidebar tree and the page switcher */
void nav_init(void);
void nav_rebuild(const char* filter);
void nav_go(const char* page);

/* demos.c: actions of the demo pages */
void demos_init(void);
void demos_bind_widgets(void);

/* popover.c: a floating panel anchored to a widget */
void popover_init(void);
void popover_toggle(Rid anchor, const char* content_name);
void popover_close(void);

/* datatable.c: <DataTable/> tag */
void datatable_register(void);
int datatable_checked_count(Rid table);
int datatable_row_count(Rid table);
/* "check-all", "check-none", "invert", "expand-all", "collapse-all", "reset-columns" */
void datatable_command(Rid table, const char* command);

/* segmented.c: <SegmentedControl/> tag */
void segmented_register(void);
int segmented_get_selected(Rid control);
const char* segmented_get_item(Rid control, int index);

/* reorder.c: rows of a ListView or a Table dragged to another place, or moved with Alt+Up/Down */
void reorder_init(void);
void reorder_frame(void);

/* omnibar.c: the command palette (Cmd+K on macOS, Ctrl+K elsewhere) and the omni bar page */
void omnibar_init(void);
void omnibar_bind_widgets(void);
void omnibar_toggle(void);

/* nav.c: the pages, for the omni bar; history. A title may be an "@key": pass it to app_text. */
int nav_entry_count(void);
const char* nav_entry_id(int index);
const char* nav_entry_title(int index);
const char* nav_entry_section(int index);
void nav_back(void);
void nav_forward(void);

/* modal.c: a modal laid over the window, without Raven's dialog frame */
void app_modal_init(void);
int app_modal_open(const char* path);
void app_modal_close(void);
int app_modal_is_open(void);
int app_modal_contains(Rid widget);

/* tooltip.c: tooltips at the pointer (Raven's own are cleared) */
void tooltip_init(void);
void tooltip_scan(void);

/* vlist.c, canvas_demo.c, http.c: pages of the custom section */
void vlist_init(void);
void vlist_bind_widgets(void);
void canvas_demo_register(void);
void http_init(void);
void http_bind_widgets(void);

/* ide.c: the classic IDE page (SQL editor, database explorer, results grid) */
void ide_init(void);
void ide_bind_widgets(void);
void ide_frame(void);

/* roundlist.c: <RoundList>, rows with rounded corners (the omni bar) */
typedef void (*RoundListCallback)(Rid list, int index, void* user_data);
void roundlist_register(void);
void roundlist_set_items(Rid list, int count, const char* const* titles, const char* const* details);
int roundlist_get_selected(Rid list);
void roundlist_set_selected(Rid list, int index);
void roundlist_set_activate_callback(Rid list, RoundListCallback callback, void* user_data);

/* scroll_contain.c: the wheel stays in the widget that scrolls; Class="no-bounce" ScrollBoxes */
void scroll_contain_init(void);
void scroll_contain_bind(void);

/* multiwindow.c: one count shown in the page and in windows of their own */
void multiwindow_init(void);
void multiwindow_bind_widgets(void);
int multiwindow_count(void);
Rid multiwindow_window(int index);

/* selftest.c: debug, drives the window with injected input (APP_TEST) */
void selftest_run(const char* name);

#endif
