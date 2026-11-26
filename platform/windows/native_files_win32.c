/*
 * Windows: the file dialogs of Explorer and Explorer itself.
 *
 *   - IFileOpenDialog / IFileSaveDialog (the Common Item Dialog): navigation
 *     pane, previews, OneDrive, file type filters, folder picking,
 *   - Show in Explorer: a window of Explorer with the file selected
 *     (SHOpenFolderAndSelectItems),
 *   - the home and Downloads folders, wherever the user moved them
 *     (SHGetKnownFolderPath).
 *
 * The dialogs are modal: Show returns when the user is done, and the callback
 * runs right away, on the UI thread. COM is initialized by native_init.
 */

#define COBJMACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#include "win32_util.h"
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <knownfolders.h> /* FOLDERID_*: defined in uuid.lib (MSVC) and libuuid.a (MinGW) */

/* Gives the chosen paths (UTF-8) to the callback, then frees them. */
static void deliver(IShellItem** items, int count, NativePathsCallback callback, void* user_data) {
	char** paths = (char**)calloc((size_t)(count > 0 ? count : 1), sizeof(char*));
	int delivered = 0, i;
	if (!paths) {
		/* out of memory: the caller still hears back, as if cancelled */
		callback(0, NULL, user_data);
		return;
	}
	for (i = 0; i < count; i++) {
		PWSTR wide = NULL;
		if (SUCCEEDED(IShellItem_GetDisplayName(items[i], SIGDN_FILESYSPATH, &wide)) && wide) {
			paths[delivered] = win32_narrow(wide);
			if (paths[delivered]) delivered++;
			CoTaskMemFree(wide);
		}
	}
	callback(delivered, (const char* const*)paths, user_data);
	for (i = 0; i < delivered; i++) free(paths[i]);
	free(paths);
}

int native_open_dialog(Rid window, const char* kind, NativePathsCallback callback, void* user_data) {
	static const COMDLG_FILTERSPEC images[] = {
		{ L"Images", L"*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.webp;*.svg;*.ico;*.tif;*.tiff;*.heic;*.avif" },
	};
	static const COMDLG_FILTERSPEC documents[] = {
		{ L"Documents (PDF, text, Markdown, XML, JSON)", L"*.pdf;*.txt;*.md;*.markdown;*.xml;*.json" },
	};
	IFileOpenDialog* dialog = NULL;
	IShellItemArray* results = NULL;
	FILEOPENDIALOGOPTIONS options = 0;
	const wchar_t* title = L"Choose a file";
	HRESULT result;

	if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void**)&dialog))) return R_FALSE;
	IFileOpenDialog_GetOptions(dialog, &options);
	options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST;
	if (kind && strcmp(kind, "folder") == 0) {
		options = (options | FOS_PICKFOLDERS) & ~(FILEOPENDIALOGOPTIONS)FOS_FILEMUSTEXIST;
		title = L"Choose a folder";
	} else if (kind && strcmp(kind, "multi") == 0) {
		options |= FOS_ALLOWMULTISELECT;
		title = L"Choose one or more files (Ctrl+click for several)";
	} else if (kind && strcmp(kind, "images") == 0) {
		IFileOpenDialog_SetFileTypes(dialog, 1, images);
		title = L"Choose an image";
	} else if (kind && strcmp(kind, "documents") == 0) {
		IFileOpenDialog_SetFileTypes(dialog, 1, documents);
		title = L"Choose a document: PDF, text, Markdown, XML or JSON";
	}
	IFileOpenDialog_SetOptions(dialog, options);
	IFileOpenDialog_SetTitle(dialog, title);
	IFileOpenDialog_SetOkButtonLabel(dialog, L"Choose");

	result = IFileOpenDialog_Show(dialog, win32_hwnd(window));
	if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
		deliver(NULL, 0, callback, user_data);
	} else if (SUCCEEDED(result) && SUCCEEDED(IFileOpenDialog_GetResults(dialog, &results))) {
		DWORD count = 0, i;
		IShellItem** items;
		IShellItemArray_GetCount(results, &count);
		items = (IShellItem**)calloc(count ? count : 1, sizeof(IShellItem*));
		if (items) {
			DWORD got = 0;
			for (i = 0; i < count; i++) {
				if (SUCCEEDED(IShellItemArray_GetItemAt(results, i, &items[got]))) got++;
			}
			deliver(items, (int)got, callback, user_data);
			for (i = 0; i < got; i++) IShellItem_Release(items[i]);
			free(items);
		} else {
			deliver(NULL, 0, callback, user_data);
		}
		IShellItemArray_Release(results);
	} else {
		IFileOpenDialog_Release(dialog);
		return R_FALSE;
	}
	IFileOpenDialog_Release(dialog);
	return R_TRUE;
}

int native_save_dialog(Rid window, const char* file_name, NativePathsCallback callback, void* user_data) {
	IFileSaveDialog* dialog = NULL;
	IShellItem* item = NULL;
	FILEOPENDIALOGOPTIONS options = 0;
	wchar_t* name = win32_widen(file_name);
	const wchar_t* dot = name ? wcsrchr(name, L'.') : NULL;
	wchar_t pattern[32], label[48];
	HRESULT result;

	if (FAILED(CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileSaveDialog, (void**)&dialog))) {
		free(name);
		return R_FALSE;
	}
	IFileSaveDialog_GetOptions(dialog, &options);
	IFileSaveDialog_SetOptions(dialog, options | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT);
	/* "report.pdf": a filter "PDF file (*.pdf)" first, so that the extension stays */
	if (dot && dot[1] && wcslen(dot + 1) < 10) {
		COMDLG_FILTERSPEC types[2];
		size_t i;
		_snwprintf(pattern, sizeof(pattern) / sizeof(pattern[0]) - 1, L"*.%ls", dot + 1);
		pattern[sizeof(pattern) / sizeof(pattern[0]) - 1] = 0;
		_snwprintf(label, sizeof(label) / sizeof(label[0]) - 1, L"%ls file", dot + 1);
		label[sizeof(label) / sizeof(label[0]) - 1] = 0;
		for (i = 0; label[i] && label[i] != L' '; i++) label[i] = (wchar_t)towupper(label[i]);
		types[0].pszName = label;
		types[0].pszSpec = pattern;
		types[1].pszName = L"All files";
		types[1].pszSpec = L"*.*";
		IFileSaveDialog_SetFileTypes(dialog, 2, types);
		IFileSaveDialog_SetDefaultExtension(dialog, dot + 1);
	}
	if (name) IFileSaveDialog_SetFileName(dialog, name);

	result = IFileSaveDialog_Show(dialog, win32_hwnd(window));
	if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
		deliver(NULL, 0, callback, user_data);
	} else if (SUCCEEDED(result) && SUCCEEDED(IFileSaveDialog_GetResult(dialog, &item))) {
		deliver(&item, 1, callback, user_data);
		IShellItem_Release(item);
	} else {
		IFileSaveDialog_Release(dialog);
		free(name);
		return R_FALSE;
	}
	IFileSaveDialog_Release(dialog);
	free(name);
	return R_TRUE;
}

int native_reveal_file(const char* path) {
	wchar_t* wide;
	PIDLIST_ABSOLUTE item = NULL;
	SFGAOF attributes = 0;
	HRESULT result = E_FAIL;
	wchar_t* cursor;
	if (!path || !path[0]) return R_FALSE;
	wide = win32_widen(path);
	if (!wide) return R_FALSE;
	/* the shell parses backslashes only */
	for (cursor = wide; *cursor; cursor++) {
		if (*cursor == L'/') *cursor = L'\\';
	}
	if (SUCCEEDED(SHParseDisplayName(wide, NULL, &item, 0, &attributes))) {
		result = SHOpenFolderAndSelectItems(item, 0, NULL, 0);
		CoTaskMemFree(item);
	}
	free(wide);
	return SUCCEEDED(result) ? R_TRUE : R_FALSE;
}

int native_open_known_folder(NativeFolder folder) {
	PWSTR path = NULL;
	int ok = R_FALSE;
	if (SUCCEEDED(SHGetKnownFolderPath(folder == NATIVE_FOLDER_DOWNLOADS ? &FOLDERID_Downloads : &FOLDERID_Profile, KF_FLAG_DEFAULT, NULL, &path))) {
		ok = (INT_PTR)ShellExecuteW(NULL, L"open", path, NULL, NULL, SW_SHOWNORMAL) > 32;
	}
	CoTaskMemFree(path);
	return ok;
}
