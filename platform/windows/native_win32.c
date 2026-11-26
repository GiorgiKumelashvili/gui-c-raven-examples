/*
 * Windows: the life of the app, and what the windows need changed on Windows.
 *
 *   - COM, single-threaded apartment on the UI thread (the file dialogs, the
 *     shell, WinRT toasts need it; Raven uses the same apartment),
 *   - a message box when the app cannot start (Release builds have no console),
 *   - the shortcuts: the XML writes those of macOS (Super is Command); on
 *     Windows Super is the Windows key, whose shortcuts belong to the shell
 *     (Win+1 starts the first app of the taskbar, Win+W opens the widgets...).
 *     They become Ctrl ones, with the habits of Windows where they differ.
 *
 * The other services are in native_menu_win32.c, native_files_win32.c,
 * native_notify_win32.c and native_http_win32.c.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <objbase.h>
#include "win32_util.h"

void native_init(void) {
	HRESULT result = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	/* (COM stays initialized until the process ends: Raven keeps COM objects up to its shutdown) */
	if (FAILED(result)) fprintf(stderr, "[app] CoInitializeEx failed (0x%08lx): file dialogs and toasts may not work\n", (unsigned long)result);
}

void native_shutdown(void) {
	win32_http_shutdown();
}

void native_fatal_error(const char* message) {
	wchar_t* wide = win32_widen(message);
	fprintf(stderr, "[app] %s\n", message);
	MessageBoxW(NULL, wide ? wide : L"Raven Components cannot start.", L"Raven Components", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
	free(wide);
}

/* Raven already lays out and draws the window while its edge is dragged
 * (a timer during the modal loop of the resize, WM_ENTERSIZEMOVE). */
int native_live_resize_enable(Rid window) {
	(void)window;
	return R_FALSE;
}

/* ---------------------------------------------------------------------------
 *  Shortcuts
 * ------------------------------------------------------------------------- */

/* Where Windows has a habit of its own; the rest is Super -> Ctrl. Keyed by the
 * action (OnClicked of a MenuItem, Action of a <Shortcut>), so the XML stays
 * the one place of the shortcuts. */
static const struct {
	const char* action;
	const char* keys; /* "": no shortcut */
} k_windows_keys[] = {
	{ "menu.redo", "Ctrl+Y" },       /* Cmd+Shift+Z on macOS */
	{ "nav.back", "Alt+Left" },      /* Explorer, the browsers */
	{ "nav.forward", "Alt+Right" },
	{ "toggle:sidebar", "Ctrl+B" },  /* Ctrl+Alt is AltGr on many keyboards: it types letters */
	{ "window.minimize", "" },       /* none on Windows: Win+Down belongs to the system */
};

/* "Super+Shift+L" -> "Ctrl+Shift+L". R_FALSE when there is no Super in it. */
static int super_to_ctrl(const char* keys, char* out, size_t size) {
	const char* token = keys;
	size_t used = 0;
	int changed = 0;
	out[0] = '\0';
	while (*token) {
		size_t length = strcspn(token, "+");
		int written;
		/* "Super++": the last token is the plus key itself */
		if (length == 0 && token[0] == '+') length = 1;
		if ((length == 5 && _strnicmp(token, "Super", 5) == 0) || (length == 3 && _strnicmp(token, "Cmd", 3) == 0)) {
			changed = 1;
			written = snprintf(out + used, size - used, "%sCtrl", used ? "+" : "");
		} else {
			written = snprintf(out + used, size - used, "%s%.*s", used ? "+" : "", (int)length, token);
		}
		if (written < 0 || (size_t)written >= size - used) return R_FALSE;
		used += (size_t)written;
		token += length;
		if (*token == '+') token++;
	}
	return changed;
}

/* The shortcut Windows gets for `keys` written for macOS: R_FALSE when it stays as it is. */
static int windows_keys(const char* action, const char* keys, char* out, size_t size) {
	size_t i;
	if (!keys || !keys[0] || !super_to_ctrl(keys, out, size)) return R_FALSE;
	for (i = 0; action && i < sizeof(k_windows_keys) / sizeof(k_windows_keys[0]); i++) {
		if (strcmp(action, k_windows_keys[i].action) == 0) {
			snprintf(out, size, "%s", k_windows_keys[i].keys);
			break;
		}
	}
	return R_TRUE;
}

/* "Ctrl+Shift+S" as Raven reads it (src/widgets/menu.c, rvn_parse_shortcut),
 * for the shortcuts of a window, which are registered with a key and flags. */
static int parse_keys(const char* keys, RKey* key, Ruint* modifiers) {
	static const struct {
		const char* name;
		RKey key;
	} names[] = {
		{ "Space", R_KEY_SPACE }, { "Escape", R_KEY_ESCAPE }, { "Esc", R_KEY_ESCAPE }, { "Enter", R_KEY_ENTER },
		{ "Return", R_KEY_ENTER }, { "Tab", R_KEY_TAB }, { "Backspace", R_KEY_BACKSPACE }, { "Insert", R_KEY_INSERT },
		{ "Delete", R_KEY_DELETE }, { "Del", R_KEY_DELETE }, { "Right", R_KEY_RIGHT }, { "Left", R_KEY_LEFT },
		{ "Down", R_KEY_DOWN }, { "Up", R_KEY_UP }, { "PageUp", R_KEY_PAGE_UP }, { "PageDown", R_KEY_PAGE_DOWN },
		{ "Home", R_KEY_HOME }, { "End", R_KEY_END }, { "F1", R_KEY_F1 }, { "F2", R_KEY_F2 }, { "F3", R_KEY_F3 },
		{ "F4", R_KEY_F4 }, { "F5", R_KEY_F5 }, { "F6", R_KEY_F6 }, { "F7", R_KEY_F7 }, { "F8", R_KEY_F8 },
		{ "F9", R_KEY_F9 }, { "F10", R_KEY_F10 }, { "F11", R_KEY_F11 }, { "F12", R_KEY_F12 },
	};
	*key = R_KEY_UNKNOWN;
	*modifiers = 0;
	while (*keys) {
		char token[16];
		size_t length = strcspn(keys, "+"), i;
		if (length == 0 && keys[0] == '+') length = 1;
		if (length >= sizeof(token)) return R_FALSE;
		memcpy(token, keys, length);
		token[length] = '\0';
		keys += length;
		if (*keys == '+') keys++;
		if (_stricmp(token, "Ctrl") == 0 || _stricmp(token, "Control") == 0) *modifiers |= R_MOD_CTRL;
		else if (_stricmp(token, "Shift") == 0) *modifiers |= R_MOD_SHIFT;
		else if (_stricmp(token, "Alt") == 0) *modifiers |= R_MOD_ALT;
		else if (_stricmp(token, "Super") == 0 || _stricmp(token, "Cmd") == 0 || _stricmp(token, "Win") == 0) *modifiers |= R_MOD_SUPER;
		else {
			if (*key != R_KEY_UNKNOWN) return R_FALSE;
			for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
				if (_stricmp(token, names[i].name) == 0) *key = names[i].key;
			}
			/* printable keys are their upper-case ASCII code */
			if (*key == R_KEY_UNKNOWN && length == 1 && token[0] > 32 && token[0] < 127) {
				*key = (RKey)(token[0] >= 'a' && token[0] <= 'z' ? token[0] - 32 : token[0]);
			}
			if (*key == R_KEY_UNKNOWN) return R_FALSE;
		}
	}
	return *key != R_KEY_UNKNOWN;
}

/* What the source says, in document order. Raven gives neither the shortcut
 * nor the node of a built item back, so the items are found again among the
 * widgets by their action and their text, the k-th widget with the k-th node:
 * an item without a shortcut keeps none even when an item of the same action
 * and text elsewhere has one. */
typedef struct SourceItem {
	int window_shortcut; /* a <Shortcut Keys Action> of the <Window>, not a MenuItem */
	int used;
	char action[64];
	char text[128]; /* as written: "@key" is read with app_text */
	char keys[48];  /* "" when the item has no shortcut */
} SourceItem;

typedef struct SourceItems {
	SourceItem* items;
	int count, capacity;
} SourceItems;

#define MAX_INCLUDE_DEPTH 4

static void collect_text(const char* text, size_t size, const char* folder, SourceItems* out, int depth);

static void collect_file(const char* path, SourceItems* out, int depth) {
	wchar_t* wide = win32_widen(path);
	FILE* file = wide ? _wfopen(wide, L"rb") : NULL;
	char* folder = NULL;
	char* text = NULL;
	long size;
	free(wide);
	if (!file) return;
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	fseek(file, 0, SEEK_SET);
	if (size > 0) text = (char*)malloc((size_t)size + 1);
	folder = (char*)malloc(strlen(path) + 2);
	if (text && folder && fread(text, 1, (size_t)size, file) == (size_t)size) {
		const char* slash = strrchr(path, '/');
		const char* backslash = strrchr(path, '\\');
		if (backslash > slash) slash = backslash;
		text[size] = '\0';
		if (slash) {
			memcpy(folder, path, (size_t)(slash - path));
			folder[slash - path] = '\0';
		} else {
			strcpy(folder, ".");
		}
		collect_text(text, (size_t)size, folder, out, depth);
	}
	free(folder);
	free(text);
	fclose(file);
}

static void add_item(SourceItems* out, int window_shortcut, const char* action, const char* text, const char* keys) {
	SourceItem* item;
	if (out->count == out->capacity) {
		int capacity = out->capacity ? out->capacity * 2 : 64;
		SourceItem* grown = (SourceItem*)realloc(out->items, sizeof(SourceItem) * (size_t)capacity);
		if (!grown) return;
		out->items = grown;
		out->capacity = capacity;
	}
	item = &out->items[out->count++];
	memset(item, 0, sizeof(*item));
	item->window_shortcut = window_shortcut;
	snprintf(item->action, sizeof(item->action), "%s", action);
	snprintf(item->text, sizeof(item->text), "%s", text ? text : "");
	snprintf(item->keys, sizeof(item->keys), "%s", keys ? keys : "");
}

static void collect_node(Rid node, const char* folder, SourceItems* out, int depth) {
	const char* tag = Rxml_node_is_comment(node) ? NULL : Rxml_node_get_tag(node);
	int i, count;
	if (tag && strcmp(tag, "MenuItem") == 0) {
		const char* action = Rxml_node_get_attribute(node, "OnClicked");
		const char* text = Rxml_node_get_attribute(node, "Text");
		if (action && text) add_item(out, R_FALSE, action, text, Rxml_node_get_attribute(node, "Shortcut"));
	} else if (tag && strcmp(tag, "Shortcut") == 0) {
		const char* action = Rxml_node_get_attribute(node, "Action");
		const char* keys = Rxml_node_get_attribute(node, "Keys");
		if (action && keys) add_item(out, R_TRUE, action, NULL, keys);
	} else if (tag && strcmp(tag, "Include") == 0 && depth < MAX_INCLUDE_DEPTH) {
		const char* source = Rxml_node_get_attribute(node, "Source");
		if (source && source[0]) {
			char* path = (char*)malloc(strlen(folder) + strlen(source) + 2);
			if (path) {
				sprintf(path, "%s/%s", folder, source);
				collect_file(path, out, depth + 1);
				free(path);
			}
		}
	}
	count = Rxml_node_get_child_count(node);
	for (i = 0; i < count; i++) collect_node(Rxml_node_get_child(node, i), folder, out, depth);
}

static void collect_text(const char* text, size_t size, const char* folder, SourceItems* out, int depth) {
	RXmlError error;
	Rid document;
	/* most pages have none of these: not even parsed */
	if (!strstr(text, "<MenuItem") && !strstr(text, "<Shortcut") && !strstr(text, "<Include")) return;
	/* (an error is kept here: Raven already reports it when it builds the file) */
	document = Rxml_document_parse(text, size, &error);
	if (document == R_INVALID_ID) return;
	collect_node(Rxml_document_get_root(document), folder, out, depth);
	Rxml_document_destroy(document);
}

static SourceItem* next_source(SourceItems* sources, const char* action, const char* text) {
	int i;
	for (i = 0; action && text && i < sources->count; i++) {
		SourceItem* item = &sources->items[i];
		if (item->used || item->window_shortcut) continue;
		if (strcmp(item->action, action) == 0 && strcmp(app_text(item->text), text) == 0) return item;
	}
	return NULL;
}

static void adapt_item(Rid widget, SourceItems* sources) {
	const char* action = Rwidget_get_action(widget);
	SourceItem* source = next_source(sources, action, Rmenu_item_get_text(widget));
	char keys[48];
	if (!source) return;
	source->used = R_TRUE;
	if (!windows_keys(action, source->keys, keys, sizeof(keys))) return;
	if (keys[0]) Rwidget_set_attribute(widget, "Shortcut", keys);
	else Rmenu_item_set_shortcut(widget, R_KEY_UNKNOWN, 0);
}

static void adapt_tree(Rid widget, SourceItems* sources) {
	int i, count;
	if (widget == R_INVALID_ID) return;
	if (Rwidget_get_type(widget) == R_WIDGET_MENU_ITEM) adapt_item(widget, sources);
	count = Rwidget_get_child_count(widget);
	for (i = 0; i < count; i++) adapt_tree(Rwidget_get_child(widget, i), sources);
}

/* <Shortcut Keys="Super+W" Action="window.close"/>: registered by Raven with the
 * Windows key, which the shell keeps for itself. Ctrl+W instead. */
static void adapt_window_shortcuts(Rid window, const SourceItems* sources) {
	int i;
	for (i = 0; window != R_INVALID_ID && i < sources->count; i++) {
		const SourceItem* item = &sources->items[i];
		char keys[48];
		RKey key;
		Ruint modifiers;
		if (!item->window_shortcut || !windows_keys(item->action, item->keys, keys, sizeof(keys))) continue;
		if (parse_keys(item->keys, &key, &modifiers)) Rwindow_unregister_shortcut(window, key, modifiers);
		if (keys[0] && parse_keys(keys, &key, &modifiers)) Rwindow_register_shortcut(window, key, modifiers, item->action);
	}
}

void native_adapt_shortcuts(Rid widget, const char* source) {
	SourceItems sources;
	memset(&sources, 0, sizeof(sources));
	if (!source || widget == R_INVALID_ID) return;
	if (source[0] == '<') collect_text(source, strlen(source), APP_UI_DIR, &sources, 0);
	else collect_file(source, &sources, 0);
	adapt_tree(widget, &sources);
	adapt_window_shortcuts(Rwidget_get_window(widget), &sources);
	free(sources.items);
}
