/*
 * The context menu of Windows (TrackPopupMenuEx), opened over a Raven window.
 *
 * Raven draws its own menus; this one is the menu of the system: its font,
 * its keyboard navigation (arrows, Enter, Escape, the first letter of an
 * item), its rounded corners and shadow on Windows 11. Raven gives the HWND
 * (Rwindow_get_native_handle); the menu is tracked by Windows in its own
 * modal loop until the user picks or dismisses it. Raven keeps drawing
 * meanwhile (it runs a timer on WM_ENTERMENULOOP).
 *
 * An item is "Title", "symbol|Title" or "-". The symbol is an SF Symbol name
 * (what macOS shows); here it picks the matching glyph of Segoe Fluent Icons
 * (Windows 11) or Segoe MDL2 Assets (Windows 10), the icon fonts of the
 * system, drawn into a small bitmap at the DPI of the monitor.
 *
 * Dark: Win32 menus are light unless the process opts in through uxtheme
 * (SetPreferredAppMode, not documented but stable since Windows 10 1903 and
 * used by Explorer, Notepad++, Windows Terminal...). The menu follows the
 * look of the app (Rtheme_is_dark). Older builds keep the light menu.
 */

#include <stdlib.h>
#include <string.h>
#include "win32_util.h"

/* SF Symbol -> Segoe Fluent Icons / Segoe MDL2 Assets (same code points) */
static const struct {
	const char* symbol;
	WCHAR glyph;
} k_glyphs[] = {
	{ "doc.on.doc", 0xE8C8 },            /* Copy */
	{ "doc.on.clipboard", 0xE77F },      /* Paste */
	{ "scissors", 0xE8C6 },              /* Cut */
	{ "pencil", 0xE8AC },                /* Rename */
	{ "square.and.arrow.up", 0xE72D },   /* Share */
	{ "square.and.arrow.down", 0xE896 }, /* Download */
	{ "tag", 0xE8EC },                   /* Tag */
	{ "star", 0xE734 },                  /* FavoriteStar */
	{ "info.circle", 0xE946 },           /* Info */
	{ "trash", 0xE74D },                 /* Delete */
	{ "folder", 0xE8B7 },                /* Folder */
	{ "doc", 0xE8A5 },                   /* Document */
	{ "link", 0xE71B },                  /* Link */
	{ "gearshape", 0xE713 },             /* Settings */
	{ "magnifyingglass", 0xE721 },       /* Search */
	{ "plus", 0xE710 },                  /* Add */
	{ "xmark", 0xE711 },                 /* Cancel */
	{ "arrow.clockwise", 0xE72C },       /* Refresh */
	{ "printer", 0xE749 },               /* Print */
};

static WCHAR glyph_of(const char* symbol, size_t length) {
	size_t i;
	for (i = 0; i < sizeof(k_glyphs) / sizeof(k_glyphs[0]); i++) {
		if (strlen(k_glyphs[i].symbol) == length && strncmp(k_glyphs[i].symbol, symbol, length) == 0) return k_glyphs[i].glyph;
	}
	return 0;
}

/* ---------------------------------------------------------------------------
 *  Icons: a glyph of the icon font, as a premultiplied 32-bit bitmap
 * ------------------------------------------------------------------------- */

static int CALLBACK on_font_found(const LOGFONTW* font, const TEXTMETRICW* metrics, DWORD type, LPARAM found) {
	(void)font;
	(void)metrics;
	(void)type;
	*(int*)found = 1;
	return 0;
}

/* "Segoe Fluent Icons" (Windows 11), else "Segoe MDL2 Assets" (Windows 10), else NULL. */
static const wchar_t* icon_font_face(void) {
	static const wchar_t* const faces[] = { L"Segoe Fluent Icons", L"Segoe MDL2 Assets" };
	static int checked;
	static const wchar_t* face;
	if (!checked) {
		HDC screen = GetDC(NULL);
		size_t i;
		checked = 1;
		for (i = 0; screen && i < sizeof(faces) / sizeof(faces[0]) && !face; i++) {
			LOGFONTW query;
			int found = 0;
			memset(&query, 0, sizeof(query));
			query.lfCharSet = DEFAULT_CHARSET;
			wcsncpy(query.lfFaceName, faces[i], LF_FACESIZE - 1);
			EnumFontFamiliesExW(screen, &query, on_font_found, (LPARAM)&found, 0);
			if (found) face = faces[i];
		}
		if (screen) ReleaseDC(NULL, screen);
	}
	return face;
}

static UINT dpi_of(HWND window) {
	typedef UINT(WINAPI * GetDpiForWindowFn)(HWND);
	static GetDpiForWindowFn get_dpi;
	static int loaded;
	UINT dpi = 0;
	if (!loaded) {
		/* Windows 10 1607 and later */
		HMODULE user32 = GetModuleHandleW(L"user32.dll");
		get_dpi = user32 ? (GetDpiForWindowFn)(void*)GetProcAddress(user32, "GetDpiForWindow") : NULL;
		loaded = 1;
	}
	if (get_dpi) dpi = get_dpi(window);
	if (!dpi) {
		HDC screen = GetDC(NULL);
		dpi = screen ? (UINT)GetDeviceCaps(screen, LOGPIXELSY) : 96;
		if (screen) ReleaseDC(NULL, screen);
	}
	return dpi ? dpi : 96;
}

/* The glyph in white on black with grayscale antialiasing gives its coverage;
 * the coverage becomes the alpha of `color`, premultiplied as menus want it. */
static HBITMAP glyph_bitmap(HDC screen, HFONT font, WCHAR glyph, int size, COLORREF color) {
	BITMAPINFO info;
	void* bits = NULL;
	HBITMAP bitmap;
	HDC dc;
	HGDIOBJ old_bitmap, old_font;
	RECT rect;
	BYTE* pixel;
	int i;

	memset(&info, 0, sizeof(info));
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = size;
	info.bmiHeader.biHeight = -size; /* top-down */
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;
	bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, NULL, 0);
	if (!bitmap || !bits) return NULL;
	dc = CreateCompatibleDC(screen);
	if (!dc) {
		DeleteObject(bitmap);
		return NULL;
	}
	old_bitmap = SelectObject(dc, bitmap);
	old_font = SelectObject(dc, font);
	memset(bits, 0, (size_t)size * (size_t)size * 4);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, RGB(255, 255, 255));
	SetRect(&rect, 0, 0, size, size);
	DrawTextW(dc, &glyph, 1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	GdiFlush();

	pixel = (BYTE*)bits;
	for (i = 0; i < size * size; i++, pixel += 4) {
		BYTE alpha = pixel[0] > pixel[1] ? (pixel[0] > pixel[2] ? pixel[0] : pixel[2]) : (pixel[1] > pixel[2] ? pixel[1] : pixel[2]);
		pixel[0] = (BYTE)(GetBValue(color) * alpha / 255);
		pixel[1] = (BYTE)(GetGValue(color) * alpha / 255);
		pixel[2] = (BYTE)(GetRValue(color) * alpha / 255);
		pixel[3] = alpha;
	}
	SelectObject(dc, old_font);
	SelectObject(dc, old_bitmap);
	DeleteDC(dc);
	return bitmap;
}

/* ---------------------------------------------------------------------------
 *  Dark menus
 * ------------------------------------------------------------------------- */

enum { APP_MODE_DEFAULT, APP_MODE_ALLOW_DARK, APP_MODE_FORCE_DARK, APP_MODE_FORCE_LIGHT };

static int high_contrast(void) {
	HIGHCONTRASTW contrast;
	memset(&contrast, 0, sizeof(contrast));
	contrast.cbSize = sizeof(contrast);
	return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) && (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

/* Returns R_TRUE when the menu will be dark (so are its icons drawn light). */
static int apply_menu_theme(HWND window, int dark) {
	typedef int(WINAPI * SetPreferredAppModeFn)(int);
	typedef void(WINAPI * FlushMenuThemesFn)(void);
	typedef BOOL(WINAPI * AllowDarkModeForWindowFn)(HWND, BOOL);
	static SetPreferredAppModeFn set_mode;
	static FlushMenuThemesFn flush;
	static AllowDarkModeForWindowFn allow_window;
	static int loaded;
	if (!loaded) {
		loaded = 1;
		/* the ordinals mean these functions from Windows 10 1903 (build 18362) on only */
		if (win32_build() >= 18362) {
			HMODULE uxtheme = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
			if (uxtheme) {
				allow_window = (AllowDarkModeForWindowFn)(void*)GetProcAddress(uxtheme, MAKEINTRESOURCEA(133));
				set_mode = (SetPreferredAppModeFn)(void*)GetProcAddress(uxtheme, MAKEINTRESOURCEA(135));
				flush = (FlushMenuThemesFn)(void*)GetProcAddress(uxtheme, MAKEINTRESOURCEA(136));
			}
		}
	}
	if (!set_mode || !flush) return R_FALSE;
	/* high contrast: the colors are the user's, not the app's */
	if (high_contrast()) {
		set_mode(APP_MODE_DEFAULT);
		flush();
		return R_FALSE;
	}
	if (allow_window) allow_window(window, TRUE);
	set_mode(dark ? APP_MODE_FORCE_DARK : APP_MODE_FORCE_LIGHT);
	flush();
	return dark;
}

/* ---------------------------------------------------------------------------
 *  The menu
 * ------------------------------------------------------------------------- */

/* "&" is the mark of a mnemonic in Win32 menus: a title shows it as "&&". */
static wchar_t* menu_title(const char* utf8) {
	wchar_t* wide = win32_widen(utf8);
	wchar_t* escaped;
	size_t length, amps = 0, i, j;
	if (!wide) return NULL;
	length = wcslen(wide);
	for (i = 0; i < length; i++) amps += wide[i] == L'&';
	if (!amps) return wide;
	escaped = (wchar_t*)malloc(sizeof(wchar_t) * (length + amps + 1));
	if (escaped) {
		for (i = 0, j = 0; i < length; i++) {
			escaped[j++] = wide[i];
			if (wide[i] == L'&') escaped[j++] = L'&';
		}
		escaped[j] = 0;
	}
	free(wide);
	return escaped;
}

int native_context_menu(Rid window, float x, float y, const char* const* items, int count) {
	HWND hwnd = win32_hwnd(window);
	HMENU menu;
	MENUINFO menu_info;
	HBITMAP* icons;
	HFONT font = NULL;
	HDC screen;
	const wchar_t* face;
	POINT point;
	float scale;
	int dark, icon_size, chosen, i;
	UINT flags;

	if (!hwnd || count <= 0) return -2;
	/* first: whether the menu really turns dark decides the color of the icons
	 * (an older Windows 10 or high contrast keeps it light) */
	dark = apply_menu_theme(hwnd, Rtheme_is_dark());
	menu = CreatePopupMenu();
	if (!menu) return -2;
	icons = (HBITMAP*)calloc((size_t)count, sizeof(HBITMAP));
	if (!icons) {
		DestroyMenu(menu);
		return -2;
	}

	/* the icons share the column of the check marks */
	memset(&menu_info, 0, sizeof(menu_info));
	menu_info.cbSize = sizeof(menu_info);
	menu_info.fMask = MIM_STYLE;
	menu_info.dwStyle = MNS_CHECKORBMP;
	SetMenuInfo(menu, &menu_info);

	screen = GetDC(NULL);
	icon_size = MulDiv(16, (int)dpi_of(hwnd), 96);
	face = icon_font_face();
	if (face && screen) {
		font = CreateFontW(-icon_size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
			CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
	}

	for (i = 0; i < count; i++) {
		const char* spec = items[i] ? items[i] : "";
		const char* bar = strchr(spec, '|');
		MENUITEMINFOW item;
		wchar_t* title;
		if (strcmp(spec, "-") == 0) {
			AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
			continue;
		}
		title = menu_title(bar ? bar + 1 : spec);
		if (!title) continue;
		memset(&item, 0, sizeof(item));
		item.cbSize = sizeof(item);
		item.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE;
		item.fType = MFT_STRING;
		item.wID = (UINT)(i + 1); /* 0 is "nothing chosen" */
		item.dwTypeData = title;
		if (bar && font) {
			WCHAR glyph = glyph_of(spec, (size_t)(bar - spec));
			if (glyph) icons[i] = glyph_bitmap(screen, font, glyph, icon_size, dark ? RGB(255, 255, 255) : GetSysColor(COLOR_MENUTEXT));
			if (icons[i]) {
				item.fMask |= MIIM_BITMAP;
				item.hbmpItem = icons[i];
			}
		}
		InsertMenuItemW(menu, (UINT)GetMenuItemCount(menu), TRUE, &item);
		free(title);
	}
	if (screen) ReleaseDC(NULL, screen);

	/* Raven: logical units from the top-left corner of the client area */
	scale = Rwindow_get_scale(window);
	if (scale <= 0.0f) scale = 1.0f;
	point.x = (LONG)(x * scale + 0.5f);
	point.y = (LONG)(y * scale + 0.5f);
	ClientToScreen(hwnd, &point);

	/* TPM_RETURNCMD sends no WM_COMMAND; no TPM_NONOTIFY: it would also keep
	 * WM_ENTERMENULOOP from Raven, whose drawing would stop while the menu is open */
	flags = TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_TOPALIGN;
	flags |= GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
	/* a menu of a window that is not in front does not close when clicked outside */
	SetForegroundWindow(hwnd);
	chosen = (int)TrackPopupMenuEx(menu, flags, point.x, point.y, hwnd, NULL);

	DestroyMenu(menu);
	for (i = 0; i < count; i++) {
		if (icons[i]) DeleteObject(icons[i]);
	}
	free(icons);
	if (font) DeleteObject(font);
	return chosen > 0 ? chosen - 1 : -1;
}
