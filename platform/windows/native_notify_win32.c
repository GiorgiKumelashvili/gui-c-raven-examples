/*
 * Windows: notifications, the badge of the taskbar button, attention.
 *
 * Toasts are sent through WinRT (Windows.UI.Notifications) from plain C:
 * the interfaces are COM ones with a vtable, activated by RoGetActivationFactory.
 *
 * A toast belongs to an application identity, an AppUserModelID. A packaged
 * app has one; this .exe registers its own, per user and without admin
 * rights, under HKEY_CURRENT_USER\Software\Classes\AppUserModelId\Raven.Components
 * (DisplayName is what the toast shows as its sender). Windows then shows the
 * toasts of CreateToastNotifierWithId(L"Raven.Components").
 *
 * When the user turned the notifications off (for the app or for all apps),
 * the notifier says so and the status says where to turn them on. When WinRT
 * fails for another reason, Raven's own notification is shown instead: a
 * balloon of the notification area (Rnotification_show).
 *
 * The badge and the attention are Raven's (Rtaskbar_set_badge: an overlay icon
 * on the taskbar button; Rwindow_request_attention: FlashWindowEx).
 */

#define COBJMACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32_util.h"
#include <shellapi.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.ui.notifications.h>
#include <windows.data.xml.dom.h>

#define APP_USER_MODEL_ID L"Raven.Components"
#define APP_DISPLAY_NAME L"Raven Components"

typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotificationManagerStatics ToastManagerStatics;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotifier ToastNotifier;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotificationFactory ToastFactory;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotification Toast;
typedef __x_ABI_CWindows_CUI_CNotifications_CIScheduledToastNotificationFactory ScheduledToastFactory;
typedef __x_ABI_CWindows_CUI_CNotifications_CIScheduledToastNotification ScheduledToast;
typedef __x_ABI_CWindows_CData_CXml_CDom_CIXmlDocument XmlDocument;
typedef __x_ABI_CWindows_CData_CXml_CDom_CIXmlDocumentIO XmlDocumentIO;

/* The interface ids are only declared by the headers: defined here, from the .idl files of the SDK. */
static const IID k_iid_toast_manager_statics = { 0x50AC103F, 0xD235, 0x4598, { 0xBB, 0xEF, 0x98, 0xFE, 0x4D, 0x1A, 0x3A, 0xD4 } };
static const IID k_iid_toast_factory = { 0x04124B20, 0x82C6, 0x4229, { 0xB1, 0x09, 0xFD, 0x9E, 0xD4, 0x66, 0x2B, 0x53 } };
static const IID k_iid_scheduled_toast_factory = { 0xE7BED191, 0x0BB9, 0x4189, { 0x83, 0x94, 0x31, 0x76, 0x1B, 0x47, 0x6F, 0xD7 } };
static const IID k_iid_xml_document = { 0xF7F3A506, 0x1E87, 0x42D6, { 0xBC, 0xFB, 0xB8, 0xC8, 0x09, 0xFA, 0x54, 0x94 } };
static const IID k_iid_xml_document_io = { 0x6CD0E74E, 0xEE65, 0x4489, { 0x9E, 0xBF, 0xCA, 0x43, 0xE8, 0x7B, 0xA6, 0x37 } };

/* NotificationSetting */
enum { SETTING_ENABLED, SETTING_DISABLED_FOR_APP, SETTING_DISABLED_FOR_USER, SETTING_DISABLED_BY_POLICY, SETTING_DISABLED_BY_MANIFEST };

/* ---------------------------------------------------------------------------
 *  Status, on the UI thread after the call returned (as on macOS)
 * ------------------------------------------------------------------------- */

typedef struct NotifyReport {
	NativeNotifyCallback callback;
	void* user_data;
	char status[400];
} NotifyReport;

static void report_on_ui(void* data) {
	NotifyReport* report = (NotifyReport*)data;
	if (report->callback) report->callback(report->status, report->user_data);
	free(report);
}

static void report(NativeNotifyCallback callback, void* user_data, const char* status) {
	NotifyReport* data;
	if (!callback) return;
	data = (NotifyReport*)calloc(1, sizeof(NotifyReport));
	if (!data) return;
	data->callback = callback;
	data->user_data = user_data;
	snprintf(data->status, sizeof(data->status), "%s", status);
	Rtask_post(report_on_ui, data);
}

/* ---------------------------------------------------------------------------
 *  WinRT toasts
 * ------------------------------------------------------------------------- */

static int register_app_id(void) {
	static int registered;
	HKEY key;
	if (registered) return R_TRUE;
	if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\AppUserModelId\\" APP_USER_MODEL_ID, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS) {
		return R_FALSE;
	}
	registered = RegSetValueExW(key, L"DisplayName", 0, REG_SZ, (const BYTE*)APP_DISPLAY_NAME, (DWORD)sizeof(APP_DISPLAY_NAME)) == ERROR_SUCCESS;
	RegCloseKey(key);
	return registered;
}

/* Appends text to the XML of the toast, with & < > " ' written as entities.
 * (the buffer is sized for the worst case: 6 bytes per character) */
static void xml_append(char* out, size_t size, const char* text) {
	size_t used = strlen(out);
	for (; text && *text && used + 7 < size; text++) {
		const char* entity = NULL;
		switch (*text) {
		case '&': entity = "&amp;"; break;
		case '<': entity = "&lt;"; break;
		case '>': entity = "&gt;"; break;
		case '"': entity = "&quot;"; break;
		case '\'': entity = "&apos;"; break;
		default: break;
		}
		if (entity) {
			memcpy(out + used, entity, strlen(entity));
			used += strlen(entity);
		} else {
			out[used++] = *text;
		}
	}
	out[used] = '\0';
}

static HSTRING hstring(const wchar_t* text) {
	HSTRING result = NULL;
	if (FAILED(WindowsCreateString(text, (UINT32)wcslen(text), &result))) return NULL;
	return result;
}

/* The XmlDocument of the toast: ToastGeneric, a line per text, silent or not. */
static HRESULT toast_document(const char* title, const char* subtitle, const char* body, int sound, XmlDocument** document) {
	size_t size = 6 * (strlen(title) + (subtitle ? strlen(subtitle) : 0) + strlen(body)) + 192;
	char* xml = (char*)malloc(size);
	wchar_t* wide;
	HSTRING class_name, content;
	IInspectable* instance = NULL;
	XmlDocumentIO* io = NULL;
	HRESULT result;

	*document = NULL;
	if (!xml) return E_OUTOFMEMORY;
	strcpy(xml, "<toast><visual><binding template=\"ToastGeneric\"><text>");
	xml_append(xml, size, title);
	strcat(xml, "</text>");
	if (subtitle && subtitle[0]) {
		strcat(xml, "<text>");
		xml_append(xml, size, subtitle);
		strcat(xml, "</text>");
	}
	strcat(xml, "<text>");
	xml_append(xml, size, body);
	strcat(xml, "</text></binding></visual>");
	strcat(xml, sound ? "</toast>" : "<audio silent=\"true\"/></toast>");

	class_name = hstring(L"Windows.Data.Xml.Dom.XmlDocument");
	result = RoActivateInstance(class_name, &instance);
	WindowsDeleteString(class_name);
	if (FAILED(result)) {
		free(xml);
		return result;
	}
	result = instance->lpVtbl->QueryInterface(instance, &k_iid_xml_document_io, (void**)&io);
	if (SUCCEEDED(result)) {
		wide = win32_widen(xml);
		content = wide ? hstring(wide) : NULL;
		result = content ? io->lpVtbl->LoadXml(io, content) : E_OUTOFMEMORY;
		WindowsDeleteString(content);
		free(wide);
		io->lpVtbl->Release(io);
	}
	if (SUCCEEDED(result)) result = instance->lpVtbl->QueryInterface(instance, &k_iid_xml_document, (void**)document);
	instance->lpVtbl->Release(instance);
	free(xml);
	return result;
}

/* S_OK: shown or scheduled. S_FALSE: refused by the settings of the user (`why` says which). */
static HRESULT toast_send(const char* title, const char* subtitle, const char* body, int sound, double delay, const char** why) {
	HSTRING class_name = NULL, app_id = NULL;
	ToastManagerStatics* manager = NULL;
	ToastNotifier* notifier = NULL;
	XmlDocument* document = NULL;
	__x_ABI_CWindows_CUI_CNotifications_CNotificationSetting setting;
	HRESULT result;

	*why = NULL;
	if (!register_app_id()) return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
	class_name = hstring(L"Windows.UI.Notifications.ToastNotificationManager");
	result = RoGetActivationFactory(class_name, &k_iid_toast_manager_statics, (void**)&manager);
	if (FAILED(result)) goto done;
	app_id = hstring(APP_USER_MODEL_ID);
	result = manager->lpVtbl->CreateToastNotifierWithId(manager, app_id, &notifier);
	if (FAILED(result)) goto done;

	/* only what the user or an administrator decided is a refusal; anything
	 * else (DisabledByManifest, a value of a later Windows) is tried anyway */
	if (SUCCEEDED(notifier->lpVtbl->get_Setting(notifier, &setting)) && (int)setting >= SETTING_DISABLED_FOR_APP &&
		(int)setting <= SETTING_DISABLED_BY_POLICY) {
		switch ((int)setting) {
		case SETTING_DISABLED_FOR_APP: *why = "they are turned off for Raven Components"; break;
		case SETTING_DISABLED_FOR_USER: *why = "they are turned off for every app"; break;
		default: *why = "a policy of the administrator turned them off"; break;
		}
		result = S_FALSE;
		goto done;
	}

	result = toast_document(title, subtitle, body, sound, &document);
	if (FAILED(result)) goto done;

	if (delay > 0.0) {
		HSTRING scheduled_class = hstring(L"Windows.UI.Notifications.ScheduledToastNotification");
		ScheduledToastFactory* factory = NULL;
		ScheduledToast* toast = NULL;
		__x_ABI_CWindows_CFoundation_CDateTime when;
		FILETIME now;
		ULARGE_INTEGER ticks;
		/* DateTime: 100 ns since 1601, as FILETIME */
		GetSystemTimeAsFileTime(&now);
		ticks.LowPart = now.dwLowDateTime;
		ticks.HighPart = now.dwHighDateTime;
		when.UniversalTime = (INT64)ticks.QuadPart + (INT64)(delay * 10000000.0);
		result = RoGetActivationFactory(scheduled_class, &k_iid_scheduled_toast_factory, (void**)&factory);
		if (SUCCEEDED(result)) result = factory->lpVtbl->CreateScheduledToastNotification(factory, document, when, &toast);
		if (SUCCEEDED(result)) result = notifier->lpVtbl->AddToSchedule(notifier, toast);
		if (toast) toast->lpVtbl->Release(toast);
		if (factory) factory->lpVtbl->Release(factory);
		WindowsDeleteString(scheduled_class);
	} else {
		HSTRING toast_class = hstring(L"Windows.UI.Notifications.ToastNotification");
		ToastFactory* factory = NULL;
		Toast* toast = NULL;
		result = RoGetActivationFactory(toast_class, &k_iid_toast_factory, (void**)&factory);
		if (SUCCEEDED(result)) result = factory->lpVtbl->CreateToastNotification(factory, document, &toast);
		if (SUCCEEDED(result)) result = notifier->lpVtbl->Show(notifier, toast);
		if (toast) toast->lpVtbl->Release(toast);
		if (factory) factory->lpVtbl->Release(factory);
		WindowsDeleteString(toast_class);
	}

done:
	if (document) document->lpVtbl->Release(document);
	if (notifier) notifier->lpVtbl->Release(notifier);
	if (manager) manager->lpVtbl->Release(manager);
	WindowsDeleteString(app_id);
	WindowsDeleteString(class_name);
	return result;
}

/* ---------------------------------------------------------------------------
 *  Fallback: Raven's balloon of the notification area, later if asked
 * ------------------------------------------------------------------------- */

typedef struct Balloon {
	char title[128];
	char body[512];
	int sound;
} Balloon;

static int balloon_show(const Balloon* balloon) {
	return Rnotification_show(balloon->title, balloon->body, balloon->sound ? R_NOTIFICATION_NORMAL : R_NOTIFICATION_LOW);
}

/* (a timer that does not repeat deletes itself) */
static void on_balloon_timer(Rid timer, void* user_data) {
	Balloon* balloon = (Balloon*)user_data;
	(void)timer;
	(void)balloon_show(balloon);
	free(balloon);
}

/* R_TRUE when shown, or scheduled (whether a later one shows cannot be known now). */
static int balloon(const char* title, const char* subtitle, const char* body, int sound, double delay) {
	Balloon* data = (Balloon*)calloc(1, sizeof(Balloon));
	int shown;
	if (!data) return R_FALSE;
	snprintf(data->title, sizeof(data->title), "%s", title ? title : "");
	/* a balloon has no subtitle: it opens the body */
	if (subtitle && subtitle[0]) snprintf(data->body, sizeof(data->body), "%s\n%s", subtitle, body ? body : "");
	else snprintf(data->body, sizeof(data->body), "%s", body ? body : "");
	data->sound = sound;
	if (delay > 0.0 && Rtimer_create(delay, R_FALSE, on_balloon_timer, data) != R_INVALID_ID) return R_TRUE;
	shown = balloon_show(data);
	free(data);
	return shown;
}

/* ---------------------------------------------------------------------------
 *  native.h
 * ------------------------------------------------------------------------- */

int native_notify(const char* title, const char* subtitle, const char* body, int sound, double delay,
	NativeNotifyCallback callback, void* user_data) {
	const char* why = NULL;
	char status[400];
	HRESULT result = toast_send(title ? title : "", subtitle, body ? body : "", sound, delay, &why);

	if (result == S_OK) {
		if (delay > 0.0) snprintf(status, sizeof(status), "Scheduled in %.0f s: Windows shows it even if the app is closed by then.", delay);
		else snprintf(status, sizeof(status), "Delivered to the notifications of Windows (Notification Center keeps it).");
		report(callback, user_data, status);
		return R_TRUE;
	}
	if (result == S_FALSE) {
		snprintf(status, sizeof(status), "Windows refused the toast: %s. Turn them on in Settings, System, Notifications (button below), and Do not disturb off.", why);
		report(callback, user_data, status);
		return R_FALSE;
	}
	if (balloon(title, subtitle, body, sound, delay)) {
		snprintf(status, sizeof(status), "WinRT toast failed (HRESULT 0x%08lX): %s as a balloon of the notification area instead.",
			(unsigned long)result, delay > 0.0 ? "scheduled" : "shown");
		report(callback, user_data, status);
		return R_TRUE;
	}
	snprintf(status, sizeof(status), "WinRT toast failed (HRESULT 0x%08lX), and the balloon of the notification area too.", (unsigned long)result);
	report(callback, user_data, status);
	return R_FALSE;
}

int native_open_notification_settings(void) {
	return (INT_PTR)ShellExecuteW(NULL, L"open", L"ms-settings:notifications", NULL, NULL, SW_SHOWNORMAL) > 32;
}

int native_set_badge(const char* text) {
	return Rtaskbar_set_badge(text);
}

int native_request_attention(void) {
	return Rwindow_request_attention(g_window, R_FALSE);
}
