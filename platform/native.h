#ifndef APP_NATIVE_H
#define APP_NATIVE_H

/*
 * The services of the operating system that Raven does not wrap.
 *
 * Every function here is implemented once per system, in its own folder:
 *
 *   platform/macos/     AppKit, UserNotifications, NSURLSession (Objective-C)
 *   platform/windows/   Win32, COM, WinRT toasts, WinHTTP (C)
 *   platform/stub/      anything else: "not supported", the callers fall back on Raven
 *
 * CMakeLists.txt compiles only the folder of the system being built. The
 * wording that differs between systems (page titles, "Finder" or "Explorer",
 * Cmd or Ctrl) is in platform/<os>/strings.csv, shown with @keys in the XML
 * and Rtr() in C.
 *
 * All functions are called on the UI thread, and every callback runs on the
 * UI thread. Each returns R_FALSE when the system has no such service.
 */

#include <Raven.h>

/* ---------------------------------------------------------------------------
 *  Life of the app (main.c)
 * ------------------------------------------------------------------------- */

/* Before Rinit: COM on Windows. Nothing elsewhere. */
void native_init(void);
/* Before Rshutdown: stops what still runs (HTTP requests) so that nothing
 * posts to Raven once it is gone. */
void native_shutdown(void);
/* The app cannot start (no Vulkan driver...): tell the user, even without a console. */
void native_fatal_error(const char* message);

/* The shortcuts of the MenuItems in `widget` and everything inside it, and the
 * <Shortcut>s of its window, made those of the system. The XML writes them as
 * on macOS (Super is Command); on Windows Super is the Windows key, so they
 * become Ctrl ones there. `source`: what the widget was built from, a file
 * (its <Include>s followed) or XML text (starting with '<'): Raven does not
 * give a shortcut back, so the original ones are read there. Called on window
 * contents after they are built and after each live reload, and on menus
 * built from XML in C. */
void native_adapt_shortcuts(Rid widget, const char* source);

/* macOS: draw the window while its edge is dragged (instead of stretching the
 * last frame). Raven already does it on Windows. */
int native_live_resize_enable(Rid window);

/* ---------------------------------------------------------------------------
 *  Context menu
 * ------------------------------------------------------------------------- */

/* The context menu of the system at (x, y), Raven logical units from the
 * top-left corner of the client area. An item is "Title", "symbol|Title"
 * (an SF Symbol name; Windows shows the matching Segoe Fluent icon) or "-"
 * (a separator). Returns the index chosen, -1 when dismissed, -2 when the
 * system has no native menu. */
int native_context_menu(Rid window, float x, float y, const char* const* items, int count);

/* ---------------------------------------------------------------------------
 *  Files
 * ------------------------------------------------------------------------- */

/* count 0: cancelled. The paths are those of the system (backslashes on Windows). */
typedef void (*NativePathsCallback)(int count, const char* const* paths, void* user_data);

/* kind: NULL or "" any file, "images", "documents", "multi", "folder" */
int native_open_dialog(Rid window, const char* kind, NativePathsCallback callback, void* user_data);
int native_save_dialog(Rid window, const char* file_name, NativePathsCallback callback, void* user_data);
/* A window of the file manager (Finder, Explorer) with the file selected. */
int native_reveal_file(const char* path);

typedef enum NativeFolder {
	NATIVE_FOLDER_HOME,
	NATIVE_FOLDER_DOWNLOADS
} NativeFolder;
/* Opens the folder in the file manager. */
int native_open_known_folder(NativeFolder folder);

/* ---------------------------------------------------------------------------
 *  Notifications, badge, attention
 * ------------------------------------------------------------------------- */

/* status: a sentence for the user (delivered, refused and why...). */
typedef void (*NativeNotifyCallback)(const char* status, void* user_data);

/* A notification of the system (Notification Center, Windows toast). delay > 0:
 * scheduled that many seconds later. sound: R_TRUE plays the sound of the system. */
int native_notify(const char* title, const char* subtitle, const char* body, int sound, double delay,
	NativeNotifyCallback callback, void* user_data);
/* The settings of the system where the user allows the notifications of the app. */
int native_open_notification_settings(void);
/* A short text on the icon of the app (Dock, taskbar button). NULL or "": none. */
int native_set_badge(const char* text);
/* The icon bounces (Dock) or flashes (taskbar) while the app is not in front. */
int native_request_attention(void);

/* ---------------------------------------------------------------------------
 *  HTTP
 * ------------------------------------------------------------------------- */

/* An HTTP request, on a thread of its own; the answer comes on the UI thread.
 * JSON only: `body` is the answer pretty-printed, or NULL with `error` set.
 * `headers`: one "Name: value" per line. */
typedef void (*NativeHttpCallback)(int status, double ms, const char* headers, const char* body, const char* error, void* user_data);
int native_http(const char* method, const char* url, const char* const* names, const char* const* values, int count,
	const char* body, NativeHttpCallback callback, void* user_data);

#endif
