#ifndef APP_WIN32_UTIL_H
#define APP_WIN32_UTIL_H

/*
 * Helpers shared by the Windows implementation of platform/native.h.
 *
 * Raven and the app speak UTF-8; Windows speaks UTF-16 (the W functions).
 * Every string crosses here. Only W functions are called: the ANSI ones
 * would depend on the code page of the user.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "app.h"

/* UTF-8 to a new UTF-16 string (free with free). NULL text gives "". NULL on failure. */
wchar_t* win32_widen(const char* text);
/* UTF-16 to a new UTF-8 string (free with free). NULL text gives "". NULL on failure. */
char* win32_narrow(const wchar_t* text);

/* The HWND of a Raven window, NULL when it has none (not created, not Win32). */
HWND win32_hwnd(Rid window);

/* The build of Windows: 19045 for Windows 10 22H2, 22000 and later for 11. 0 when unknown.
 * Read from ntdll (RtlGetVersion), which tells the truth whatever the manifest says. */
DWORD win32_build(void);

/* "<message of the system> (error N)" in UTF-8, for the status shown to the user.
 * `module`: where the messages live (winhttp.dll), or NULL for the system ones. */
void win32_error_text(DWORD code, HMODULE module, char* out, size_t size);

/* native_http_win32.c, from native_shutdown: cancels the requests still
 * running and waits a little for their threads, before Raven shuts down. */
void win32_http_shutdown(void);

#endif
