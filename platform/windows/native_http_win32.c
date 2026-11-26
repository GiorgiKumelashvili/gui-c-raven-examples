/*
 * Windows: an HTTP request with WinHTTP, JSON answers only (as on macOS).
 *
 * One WinHTTP session lives as long as the app: its connections are kept and
 * reused, HTTP/2 and gzip are on where Windows has them, the proxy is the one
 * of the system. Each request runs on a thread of its own (synchronous WinHTTP
 * there is simpler than its callbacks and costs nothing visible); the answer
 * comes back to the UI thread with Rtask_post.
 *
 * The body is checked and indented by platform/common/json_pretty.c (macOS
 * uses NSJSONSerialization, which also sorts the keys; here they keep their order).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#include "win32_util.h"
#include <winhttp.h>
#include "json_pretty.h"

/* (older MinGW headers lack these; the values are those of the SDK) */
#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#endif
#ifndef WINHTTP_DECOMPRESSION_FLAG_ALL
#define WINHTTP_DECOMPRESSION_FLAG_ALL 3
#endif
#ifndef WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL
#define WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL 133
#endif
#ifndef WINHTTP_PROTOCOL_FLAG_HTTP2
#define WINHTTP_PROTOCOL_FLAG_HTTP2 0x1
#endif

#define TIMEOUT_MS 20000
#define MAX_BODY (64u * 1024u * 1024u)
#define GLIMPSE 400

static HINTERNET g_session;
/* threads of requests still running; set once the app shuts down (then a
 * thread frees its answer instead of posting it to Raven) */
static volatile LONG g_in_flight;
static volatile LONG g_closing;

typedef struct HttpJob {
	/* the request (copied: the UI may change while the thread runs) */
	wchar_t* method;
	wchar_t* url;
	wchar_t* headers; /* "Name: value\r\n" each */
	char* body;
	DWORD body_length;
	NativeHttpCallback callback;
	void* user_data;
	/* the answer */
	int status;
	double ms;
	char* answer_headers;
	char* answer_body;
	char* error;
} HttpJob;

static char* copy_text(const char* text) {
	size_t length = strlen(text ? text : "");
	char* copy = (char*)malloc(length + 1);
	if (copy) memcpy(copy, text ? text : "", length + 1);
	return copy;
}

static void job_free(HttpJob* job) {
	free(job->method);
	free(job->url);
	free(job->headers);
	free(job->body);
	free(job->answer_headers);
	free(job->answer_body);
	free(job->error);
	free(job);
}

static void on_ui(void* data) {
	HttpJob* job = (HttpJob*)data;
	job->callback(job->status, job->ms, job->answer_headers, job->answer_body, job->error, job->user_data);
	job_free(job);
}

static void set_error(HttpJob* job, const char* text) {
	free(job->error);
	job->error = copy_text(text);
}

static void set_winhttp_error(HttpJob* job, const char* doing) {
	char message[400], text[512];
	DWORD code = GetLastError();
	win32_error_text(code, GetModuleHandleW(L"winhttp.dll"), message, sizeof(message));
	snprintf(text, sizeof(text), "%s: %s", doing, message);
	set_error(job, text);
}

/* ---------------------------------------------------------------------------
 *  The answer: headers sorted as on macOS, the body checked as JSON
 * ------------------------------------------------------------------------- */

static int compare_nocase(const void* a, const void* b) {
	return _stricmp(*(const char* const*)a, *(const char* const*)b);
}

/* "HTTP/1.1 200 OK\r\nB: 2\r\nA: 1\r\n\r\n" -> "A: 1\nB: 2\n"; `content_type` gets its value. */
static char* format_headers(const char* raw, char* content_type, size_t type_size) {
	char* copy = copy_text(raw);
	char** lines;
	char* line;
	char* next;
	size_t count = 0, capacity = 32, i, total = 1;
	char* out;
	content_type[0] = '\0';
	if (!copy) return NULL;
	lines = (char**)malloc(sizeof(char*) * capacity);
	if (!lines) {
		free(copy);
		return NULL;
	}
	/* the first line is the status line */
	line = strstr(copy, "\r\n");
	line = line ? line + 2 : copy + strlen(copy);
	for (; *line; line = next) {
		next = strstr(line, "\r\n");
		if (next) {
			*next = '\0';
			next += 2;
		} else {
			next = line + strlen(line);
		}
		if (!line[0]) continue;
		if (_strnicmp(line, "Content-Type:", 13) == 0) {
			const char* value = line + 13;
			while (*value == ' ') value++;
			snprintf(content_type, type_size, "%s", value);
		}
		if (count == capacity) {
			char** grown = (char**)realloc(lines, sizeof(char*) * capacity * 2);
			if (!grown) break;
			lines = grown;
			capacity *= 2;
		}
		lines[count++] = line;
		total += strlen(line) + 1;
	}
	qsort(lines, count, sizeof(char*), compare_nocase);
	out = (char*)malloc(total);
	if (out) {
		size_t used = 0;
		for (i = 0; i < count; i++) {
			size_t length = strlen(lines[i]);
			memcpy(out + used, lines[i], length);
			used += length;
			out[used++] = '\n';
		}
		out[used] = '\0';
	}
	free(lines);
	free(copy);
	return out;
}

static int mentions_json(const char* content_type) {
	for (; *content_type; content_type++) {
		if (_strnicmp(content_type, "json", 4) == 0) return 1;
	}
	return 0;
}

static void read_answer(HttpJob* job, const char* data, size_t length, const char* content_type) {
	char message[256];
	if (length == 0) {
		job->answer_body = copy_text("");
		return;
	}
	if (!mentions_json(content_type)) {
		/* JSON only: anything else is refused, with a glimpse of what came */
		char text[GLIMPSE + 256];
		size_t shown = length < GLIMPSE ? length : GLIMPSE;
		int binary = memchr(data, '\0', shown) != NULL;
		/* not in the middle of a UTF-8 character */
		while (shown > 0 && shown < length && ((unsigned char)data[shown] & 0xC0) == 0x80) shown--;
		snprintf(text, sizeof(text), "Refused: the answer is not JSON (Content-Type: %s).\n\n%.*s%s", content_type[0] ? content_type : "none",
			binary ? 8 : (int)shown, binary ? "(binary)" : data, length > GLIMPSE ? "\n..." : "");
		set_error(job, text);
		return;
	}
	job->answer_body = json_pretty(data, length, message, sizeof(message));
	if (!job->answer_body) {
		char text[320];
		snprintf(text, sizeof(text), "The answer says JSON but does not parse: %s", message);
		set_error(job, text);
	}
}

/* ---------------------------------------------------------------------------
 *  The thread of a request
 * ------------------------------------------------------------------------- */

static DWORD WINAPI request_thread(void* data) {
	HttpJob* job = (HttpJob*)data;
	URL_COMPONENTS parts;
	HINTERNET connection = NULL, request = NULL;
	wchar_t* host = NULL;
	wchar_t* path = NULL;
	LARGE_INTEGER frequency, start, now;
	char* body = NULL;
	size_t body_length = 0, body_capacity = 0;
	DWORD status = 0, size;

	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&start);

	memset(&parts, 0, sizeof(parts));
	parts.dwStructSize = sizeof(parts);
	parts.dwSchemeLength = parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = (DWORD)-1;
	if (!WinHttpCrackUrl(job->url, 0, 0, &parts) || parts.dwHostNameLength == 0 ||
		(parts.nScheme != INTERNET_SCHEME_HTTP && parts.nScheme != INTERNET_SCHEME_HTTPS)) {
		set_error(job, "Not a valid URL: it needs a scheme and a host (https://example.com/...)");
		goto done;
	}
	host = (wchar_t*)calloc(parts.dwHostNameLength + 1, sizeof(wchar_t));
	if (!host) goto done;
	memcpy(host, parts.lpszHostName, parts.dwHostNameLength * sizeof(wchar_t));
	/* the path and the query, "/" first when the URL has no path ("https://x?q=1") */
	path = (wchar_t*)calloc(parts.dwUrlPathLength + parts.dwExtraInfoLength + 2, sizeof(wchar_t));
	if (!path) goto done;
	if (parts.dwUrlPathLength == 0) path[0] = L'/';
	if (parts.dwUrlPathLength) wcsncat(path, parts.lpszUrlPath, parts.dwUrlPathLength);
	if (parts.dwExtraInfoLength) wcsncat(path, parts.lpszExtraInfo, parts.dwExtraInfoLength);
	/* a #fragment is for the browser, never sent */
	if (wcschr(path, L'#')) *wcschr(path, L'#') = 0;

	connection = WinHttpConnect(g_session, host, parts.nPort, 0);
	if (!connection) {
		set_winhttp_error(job, "Could not connect");
		goto done;
	}
	request = WinHttpOpenRequest(connection, job->method, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
		parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
	if (!request) {
		set_winhttp_error(job, "Could not open the request");
		goto done;
	}
	WinHttpSetTimeouts(request, TIMEOUT_MS, TIMEOUT_MS, TIMEOUT_MS, TIMEOUT_MS);
	if (!WinHttpSendRequest(request, job->headers, (DWORD)-1L, job->body_length ? job->body : WINHTTP_NO_REQUEST_DATA,
			job->body_length, job->body_length, 0) ||
		!WinHttpReceiveResponse(request, NULL)) {
		set_winhttp_error(job, "The request failed");
		goto done;
	}

	size = sizeof(status);
	WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
	job->status = (int)status;

	for (;;) {
		DWORD available = 0, got = 0;
		if (!WinHttpQueryDataAvailable(request, &available)) {
			set_winhttp_error(job, "Reading the answer failed");
			goto done;
		}
		if (available == 0) break;
		if (body_length + available > MAX_BODY) {
			set_error(job, "Refused: the answer is larger than 64 MB.");
			goto done;
		}
		if (body_length + available + 1 > body_capacity) {
			size_t capacity = body_capacity ? body_capacity : 16384;
			char* grown;
			while (capacity < body_length + available + 1) capacity *= 2;
			grown = (char*)realloc(body, capacity);
			if (!grown) goto done;
			body = grown;
			body_capacity = capacity;
		}
		if (!WinHttpReadData(request, body + body_length, available, &got)) {
			set_winhttp_error(job, "Reading the answer failed");
			goto done;
		}
		body_length += got;
	}

	QueryPerformanceCounter(&now);
	job->ms = (double)(now.QuadPart - start.QuadPart) * 1000.0 / (double)frequency.QuadPart;
	{
		wchar_t* raw = NULL;
		char content_type[256] = "";
		size = 0;
		WinHttpQueryHeaders(request, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, NULL, &size, WINHTTP_NO_HEADER_INDEX);
		if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && size > 0) raw = (wchar_t*)malloc(size + sizeof(wchar_t));
		if (raw && WinHttpQueryHeaders(request, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, raw, &size, WINHTTP_NO_HEADER_INDEX)) {
			char* narrow = win32_narrow(raw);
			job->answer_headers = narrow ? format_headers(narrow, content_type, sizeof(content_type)) : NULL;
			free(narrow);
		}
		free(raw);
		read_answer(job, body ? body : "", body_length, content_type);
	}

done:
	if (!job->ms) {
		QueryPerformanceCounter(&now);
		job->ms = (double)(now.QuadPart - start.QuadPart) * 1000.0 / (double)frequency.QuadPart;
	}
	if (!job->error && !job->answer_body) set_error(job, "Out of memory.");
	free(body);
	free(host);
	free(path);
	if (request) WinHttpCloseHandle(request);
	if (connection) WinHttpCloseHandle(connection);
	if (InterlockedCompareExchange(&g_closing, 0, 0)) job_free(job);
	else Rtask_post(on_ui, job);
	InterlockedDecrement(&g_in_flight);
	return 0;
}

void win32_http_shutdown(void) {
	DWORD start = GetTickCount();
	InterlockedExchange(&g_closing, 1);
	if (g_session) {
		WinHttpCloseHandle(g_session);
		g_session = NULL;
	}
	/* a request waits 20 s at most; the app does not: what is still running
	 * after this frees its answer itself */
	while (InterlockedCompareExchange(&g_in_flight, 0, 0) > 0 && GetTickCount() - start < 2000) Sleep(10);
}

/* ---------------------------------------------------------------------------
 *  native.h
 * ------------------------------------------------------------------------- */

static int open_session(void) {
	DWORD option;
	if (g_session) return R_TRUE;
	g_session = WinHttpOpen(L"RavenComponents/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!g_session) return R_FALSE;
	/* each may be missing on an older Windows 10: the request works without */
	option = WINHTTP_DECOMPRESSION_FLAG_ALL;
	WinHttpSetOption(g_session, WINHTTP_OPTION_DECOMPRESSION, &option, sizeof(option));
	option = WINHTTP_PROTOCOL_FLAG_HTTP2;
	WinHttpSetOption(g_session, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &option, sizeof(option));
	return R_TRUE;
}

/* "  https://x  " -> "https://x" */
static wchar_t* widen_trimmed(const char* text) {
	wchar_t* wide = win32_widen(text);
	size_t start = 0, end;
	if (!wide) return NULL;
	end = wcslen(wide);
	while (start < end && iswspace(wide[start])) start++;
	while (end > start && iswspace(wide[end - 1])) end--;
	memmove(wide, wide + start, (end - start) * sizeof(wchar_t));
	wide[end - start] = 0;
	return wide;
}

int native_http(const char* method, const char* url, const char* const* names, const char* const* values, int count,
	const char* body, NativeHttpCallback callback, void* user_data) {
	HttpJob* job = (HttpJob*)calloc(1, sizeof(HttpJob));
	char* headers;
	size_t length = 64, used = 0;
	int has_accept = 0, i;
	HANDLE thread;
	char verb[16];

	if (!job) return R_FALSE;
	job->callback = callback;
	job->user_data = user_data;

	snprintf(verb, sizeof(verb), "%s", method && method[0] ? method : "GET");
	for (i = 0; verb[i]; i++) {
		if (verb[i] >= 'a' && verb[i] <= 'z') verb[i] = (char)(verb[i] - 32);
	}
	for (i = 0; i < count; i++) length += strlen(names[i] ? names[i] : "") + strlen(values[i] ? values[i] : "") + 4;
	headers = (char*)malloc(length);
	if (headers) {
		headers[0] = '\0';
		for (i = 0; i < count; i++) {
			if (!names[i] || !names[i][0]) continue;
			if (_stricmp(names[i], "Accept") == 0) has_accept = 1;
			used += (size_t)snprintf(headers + used, length - used, "%s: %s\r\n", names[i], values[i] ? values[i] : "");
		}
		if (!has_accept) snprintf(headers + used, length - used, "Accept: application/json\r\n");
		job->headers = win32_widen(headers);
		free(headers);
	}
	job->method = win32_widen(verb);
	job->url = widen_trimmed(url);
	if (body && body[0] && strcmp(verb, "GET") != 0 && strcmp(verb, "HEAD") != 0) {
		job->body = copy_text(body);
		job->body_length = job->body ? (DWORD)strlen(job->body) : 0;
	}

	if (!job->method || !job->url || !job->headers) {
		set_error(job, "Out of memory.");
		Rtask_post(on_ui, job);
		return R_TRUE;
	}
	if (!open_session()) {
		set_winhttp_error(job, "WinHTTP could not start");
		Rtask_post(on_ui, job);
		return R_TRUE;
	}
	InterlockedIncrement(&g_in_flight);
	thread = CreateThread(NULL, 0, request_thread, job, 0, NULL);
	if (!thread) {
		InterlockedDecrement(&g_in_flight);
		set_error(job, "Could not start the thread of the request.");
		Rtask_post(on_ui, job);
		return R_TRUE;
	}
	CloseHandle(thread);
	return R_TRUE;
}
