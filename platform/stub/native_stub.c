/* Systems without an implementation of platform/native.h (Linux...): none of
 * the native services; the callers fall back on Raven where it has one. */
#include <stdio.h>
#include "app.h"

void native_init(void) {}
void native_shutdown(void) {}
void native_fatal_error(const char* message) { fprintf(stderr, "[app] %s\n", message); }
void native_adapt_shortcuts(Rid widget, const char* source) { (void)widget; (void)source; }
int native_live_resize_enable(Rid window) { (void)window; return R_FALSE; /* X11: Raven draws during resize */ }

int native_context_menu(Rid window, float x, float y, const char* const* items, int count) {
	(void)window; (void)x; (void)y; (void)items; (void)count;
	return -2;
}
int native_open_dialog(Rid window, const char* kind, NativePathsCallback callback, void* user_data) {
	(void)window; (void)kind; (void)callback; (void)user_data;
	return R_FALSE;
}
int native_save_dialog(Rid window, const char* file_name, NativePathsCallback callback, void* user_data) {
	(void)window; (void)file_name; (void)callback; (void)user_data;
	return R_FALSE;
}
int native_reveal_file(const char* path) { (void)path; return R_FALSE; }
int native_open_known_folder(NativeFolder folder) { (void)folder; return R_FALSE; }
int native_notify(const char* title, const char* subtitle, const char* body, int sound, double delay,
	NativeNotifyCallback callback, void* user_data) {
	(void)subtitle; (void)sound; (void)delay;
	/* Raven's own: the notification of the system where there is one */
	if (callback) callback(Rnotification_show(title, body, R_NOTIFICATION_NORMAL) ? "Shown by Raven" : "No notifications here", user_data);
	return R_TRUE;
}
int native_set_badge(const char* text) { return Rtaskbar_set_badge(text); }
int native_request_attention(void) { return Rwindow_request_attention(g_window, R_FALSE); }
int native_open_notification_settings(void) { return R_FALSE; }
int native_http(const char* method, const char* url, const char* const* names, const char* const* values, int count,
	const char* body, NativeHttpCallback callback, void* user_data) {
	(void)method; (void)url; (void)names; (void)values; (void)count; (void)body;
	callback(0, 0.0, "", NULL, "HTTP is wired to NSURLSession (macOS) and WinHTTP (Windows) only in this app.", user_data);
	return R_FALSE;
}
