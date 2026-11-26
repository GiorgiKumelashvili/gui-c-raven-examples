/* Helpers of the Windows implementation: see win32_util.h. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32_util.h"

wchar_t* win32_widen(const char* text) {
	int length;
	wchar_t* wide;
	if (!text) text = "";
	length = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
	if (length <= 0) return NULL;
	wide = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)length);
	if (wide && MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, length) <= 0) {
		free(wide);
		return NULL;
	}
	return wide;
}

char* win32_narrow(const wchar_t* text) {
	int length;
	char* narrow;
	if (!text) text = L"";
	length = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
	if (length <= 0) return NULL;
	narrow = (char*)malloc((size_t)length);
	if (narrow && WideCharToMultiByte(CP_UTF8, 0, text, -1, narrow, length, NULL, NULL) <= 0) {
		free(narrow);
		return NULL;
	}
	return narrow;
}

HWND win32_hwnd(Rid window) {
	RNativeWindow native;
	memset(&native, 0, sizeof(native));
	if (!Rwindow_get_native_handle(window, &native) || native.system != R_WINDOW_SYSTEM_WIN32) return NULL;
	return (HWND)native.window;
}

DWORD win32_build(void) {
	/* RTL_OSVERSIONINFOW has the layout of OSVERSIONINFOW */
	typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW*);
	static DWORD build = (DWORD)-1;
	if (build == (DWORD)-1) {
		HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
		RtlGetVersionFn get_version = ntdll ? (RtlGetVersionFn)(void*)GetProcAddress(ntdll, "RtlGetVersion") : NULL;
		OSVERSIONINFOW info;
		memset(&info, 0, sizeof(info));
		info.dwOSVersionInfoSize = sizeof(info);
		build = get_version && get_version(&info) == 0 ? info.dwBuildNumber : 0;
	}
	return build;
}

void win32_error_text(DWORD code, HMODULE module, char* out, size_t size) {
	wchar_t* message = NULL;
	DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_FROM_SYSTEM;
	char* narrow;
	if (module) flags |= FORMAT_MESSAGE_FROM_HMODULE;
	if (!FormatMessageW(flags, module, code, 0, (LPWSTR)&message, 0, NULL) || !message) {
		snprintf(out, size, "error %lu", (unsigned long)code);
		return;
	}
	narrow = win32_narrow(message);
	LocalFree(message);
	if (!narrow) {
		snprintf(out, size, "error %lu", (unsigned long)code);
		return;
	}
	/* the messages of the system end with a line break */
	{
		size_t length = strlen(narrow);
		while (length > 0 && (narrow[length - 1] == '\n' || narrow[length - 1] == '\r' || narrow[length - 1] == ' ')) narrow[--length] = '\0';
	}
	snprintf(out, size, "%s (error %lu)", narrow, (unsigned long)code);
	free(narrow);
}
