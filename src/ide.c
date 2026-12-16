/*
 * The classic IDE page (pages/custom.ideclassic.xml): a database IDE in the
 * dark look of the 2010s, made of Raven's own widgets under the theme
 * themes/ide_classic.xml.
 *
 * What is here: the SQL language of the editors, the database explorer
 * (a TreeView filled from the tables below, with icons), and a very small
 * "database": the statement under the caret is read just enough to pick a
 * table, its columns, one WHERE comparison, ORDER BY and LIMIT, and the
 * result goes to the grid. Nothing is sent anywhere.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "app.h"

#define W(name) ide_find(name)
#define MAX_COLUMNS 8
#define CELL_SIZE 64

/* ---------------------------------------------------------------------------
 *  The data
 * ------------------------------------------------------------------------- */

typedef struct IdeTable {
	const char* name;
	int is_view;
	const char* columns; /* "id|name|..." */
	const char* types;   /* the type of each column, for the explorer */
	unsigned numeric;    /* one bit per column: right aligned, compared as a number */
	const char* const* rows;
	int row_count;
} IdeTable;

static const char* const k_customers[] = {
	"1|Ada Lovelace|ada@example.com|GB|2026-01-04 09:12:00",
	"2|Grace Hopper|grace@example.com|US|2026-01-19 14:40:00",
	"3|Alan Turing|alan@example.com|GB|2026-02-02 11:05:00",
	"4|Edsger Dijkstra|edsger@example.com|NL|2026-02-21 08:30:00",
	"5|Barbara Liskov|barbara@example.com|US|2026-03-11 16:22:00",
	"6|Niklaus Wirth|niklaus@example.com|CH|2026-04-07 10:00:00",
	"7|Margaret Hamilton|margaret@example.com|US|2026-05-15 13:45:00",
	"8|Tamar Gelashvili|tamar@example.com|GE|2026-06-30 19:10:00",
	"9|Donald Knuth|don@example.com|US|2026-08-01 07:55:00",
	"10|Frances Allen|frances@example.com|US|2026-09-12 12:00:00",
};
static const char* const k_orders[] = {
	"1001|1|delivered|129.90|2026-12-10 09:14:22",
	"1002|3|delivered|54.00|2026-12-10 17:02:41",
	"1003|8|shipped|312.45|2026-12-11 08:47:03",
	"1004|2|shipped|18.99|2026-12-12 12:31:55",
	"1005|5|paid|76.50|2026-12-13 15:20:10",
	"1006|1|paid|240.00|2026-12-14 10:05:37",
	"1007|9|cancelled|99.00|2026-12-14 18:44:12",
	"1008|4|paid|64.20|2026-12-15 09:58:00",
	"1009|7|new|415.75|2026-12-16 11:11:11",
	"1010|8|new|23.40|2026-12-16 21:36:08",
	"1011|6|new|158.00|2026-12-17 08:02:19",
	"1012|10|new|47.30|2026-12-17 09:27:45",
};
static const char* const k_products[] = {
	"1|KB-101|Mechanical keyboard|129.90|42",
	"2|MS-220|Vertical mouse|54.00|8",
	"3|MN-270|27\" monitor|312.45|5",
	"4|CB-005|USB-C cable|18.99|240",
	"5|DS-310|Desk stand|76.50|17",
	"6|HP-900|Headphones|240.00|31",
	"7|LM-040|Desk lamp|64.20|12",
	"8|WC-180|Webcam|99.00|0",
};
static const char* const k_order_items[] = {
	"1001|1|1|129.90", "1002|2|1|54.00", "1003|3|1|312.45", "1004|4|1|18.99",
	"1005|5|1|76.50", "1006|6|1|240.00", "1007|8|1|99.00", "1008|7|1|64.20",
	"1009|3|1|312.45", "1009|7|1|64.20", "1010|4|1|18.99", "1011|6|1|158.00",
};
static const char* const k_order_totals[] = {
	"Ada Lovelace|2|369.90", "Tamar Gelashvili|2|335.85", "Margaret Hamilton|1|415.75",
	"Alan Turing|1|54.00", "Barbara Liskov|1|76.50", "Edsger Dijkstra|1|64.20",
	"Niklaus Wirth|1|158.00", "Frances Allen|1|47.30", "Grace Hopper|1|18.99",
};
/* the two queries of the editors that join tables */
static const char* const k_week[] = {
	"1012|Frances Allen|new|47.30|2026-12-17 09:27:45",
	"1011|Niklaus Wirth|new|158.00|2026-12-17 08:02:19",
	"1010|Tamar Gelashvili|new|23.40|2026-12-16 21:36:08",
	"1009|Margaret Hamilton|new|415.75|2026-12-16 11:11:11",
	"1008|Edsger Dijkstra|paid|64.20|2026-12-15 09:58:00",
	"1007|Donald Knuth|cancelled|99.00|2026-12-14 18:44:12",
	"1006|Ada Lovelace|paid|240.00|2026-12-14 10:05:37",
	"1005|Barbara Liskov|paid|76.50|2026-12-13 15:20:10",
	"1004|Grace Hopper|shipped|18.99|2026-12-12 12:31:55",
	"1003|Tamar Gelashvili|shipped|312.45|2026-12-11 08:47:03",
};
static const char* const k_monthly[] = {
	"2026-12-01 00:00:00|US|5|623.04", "2026-12-01 00:00:00|GB|3|423.90",
	"2026-12-01 00:00:00|GE|2|335.85", "2026-12-01 00:00:00|CH|1|158.00",
	"2026-12-01 00:00:00|NL|1|64.20",
};

#define ROWS(a) a, (int)(sizeof(a) / sizeof(a[0]))
static const IdeTable k_tables[] = {
	{ "customers", 0, "id|name|email|country|created_at", "serial|varchar(80)|varchar(120)|char(2)|timestamp", 0x1, ROWS(k_customers) },
	{ "orders", 0, "id|customer_id|status|total|ordered_at", "serial|integer|varchar(16)|numeric(10,2)|timestamp", 0xB, ROWS(k_orders) },
	{ "order_items", 0, "order_id|product_id|quantity|unit_price", "integer|integer|integer|numeric(10,2)", 0xF, ROWS(k_order_items) },
	{ "products", 0, "id|sku|name|price|stock", "serial|varchar(16)|varchar(120)|numeric(10,2)|integer", 0x19, ROWS(k_products) },
	{ "order_totals", 1, "customer|orders|revenue", "varchar(80)|bigint|numeric", 0x6, ROWS(k_order_totals) },
};
#define TABLE_COUNT ((int)(sizeof(k_tables) / sizeof(k_tables[0])))
static const IdeTable k_week_result = { "orders", 0, "id|name|status|total|ordered_at", "", 0x9, ROWS(k_week) };
static const IdeTable k_monthly_result = { "orders", 0, "month|country|orders|revenue", "", 0xC, ROWS(k_monthly) };

/* ---------------------------------------------------------------------------
 *  State
 * ------------------------------------------------------------------------- */

enum { ICON_DATASOURCE, ICON_DATABASE, ICON_SCHEMA, ICON_FOLDER, ICON_TABLE, ICON_VIEW, ICON_COLUMN,
	ICON_KEY, ICON_INDEX, ICON_ROUTINE, ICON_SEQUENCE, ICON_COUNT };
static const char* const k_icon_files[ICON_COUNT] = { "datasource", "database", "schema", "folder", "table", "view",
	"column", "key", "index", "routine", "sequence" };

/* One page wearing this IDE: the classic one and the modern one share the
 * code; their widgets and actions differ by a prefix (ide_status, idem_status;
 * ide.run, idem.run), and each keeps its own log, transaction and icons. */
typedef struct IdeView {
	const char* names;    /* prefix of the widget names: "ide_" or "idem_" */
	const char* actions;  /* prefix of the actions: "ide." or "idem." */
	const char* icon_dir; /* icons/<dir>/ */
	Rid icons[ICON_COUNT];
	char log[12288];
	char last_sql[1024]; /* what Reload and a live reload run again */
	int manual_tx;       /* Tx: Manual */
	int pending;         /* changes waiting for a commit */
	int caret_line, caret_column;
} IdeView;

static IdeView g_views[] = {
	{ "ide_", "ide.", "ide", { 0 }, "", "", 0, 0, -1, -1 },
	{ "idem_", "idem.", "idem", { 0 }, "", "", 0, 0, -1, -1 },
};
#define VIEW_COUNT ((int)(sizeof(g_views) / sizeof(g_views[0])))
/* the page being worked on, set where the work comes in (an action, a callback, a bind) */
static IdeView* g_view = &g_views[0];

/* W("ide_status"): the widget of that name on the page being worked on */
static Rid ide_find(const char* name) {
	char full[64];
	if (strncmp(name, "ide_", 4) == 0) {
		snprintf(full, sizeof(full), "%s%s", g_view->names, name + 4);
		name = full;
	}
	return Rwidget_find(g_window, name);
}

/* ---------------------------------------------------------------------------
 *  Small helpers
 * ------------------------------------------------------------------------- */

static void set_label(const char* name, const char* text) {
	Rid label = W(name);
	if (label != R_INVALID_ID) Rlabel_set_text(label, text);
}

/* "a|b|c": the cells of a row, each cut to CELL_SIZE */
static int split_cells(const char* row, char cells[MAX_COLUMNS][CELL_SIZE]) {
	int count = 0;
	while (row && count < MAX_COLUMNS) {
		const char* bar = strchr(row, '|');
		size_t length = bar ? (size_t)(bar - row) : strlen(row);
		if (length >= CELL_SIZE) length = CELL_SIZE - 1;
		memcpy(cells[count], row, length);
		cells[count][length] = '\0';
		count++;
		row = bar ? bar + 1 : NULL;
	}
	return count;
}

static void lower_copy(char* out, size_t size, const char* text) {
	size_t i;
	for (i = 0; i + 1 < size && text[i]; i++) out[i] = (char)tolower((unsigned char)text[i]);
	out[i] = '\0';
}

static int is_word_char(char c) {
	return isalnum((unsigned char)c) || c == '_' || c == '.';
}

static const char* skip_space(const char* text) {
	while (*text && isspace((unsigned char)*text)) text++;
	return text;
}

/* the word that starts at text (letters, digits, '_' and '.'): its length */
static size_t word_at(const char* text, char* out, size_t size) {
	size_t length = 0;
	while (is_word_char(text[length])) {
		if (length + 1 < size) out[length] = text[length];
		length++;
	}
	out[length < size ? length : size - 1] = '\0';
	return length;
}

/* the keyword as a whole word in the (lower case) text, or NULL */
static const char* find_word(const char* text, const char* word) {
	size_t length = strlen(word);
	const char* at = text;
	while ((at = strstr(at, word)) != NULL) {
		int before = at == text || !is_word_char(at[-1]);
		int after = !is_word_char(at[length]);
		if (before && after) return at;
		at += length;
	}
	return NULL;
}

static void log_line(const char* text) {
	size_t length = strlen(g_view->log), add = strlen(text) + 1;
	Rid log = W("ide_log");
	/* full: forget the oldest half */
	if (length + add >= sizeof(g_view->log)) {
		const char* half = strchr(g_view->log + length / 2, '\n');
		if (half) memmove(g_view->log, half + 1, strlen(half + 1) + 1);
		else g_view->log[0] = '\0';
		length = strlen(g_view->log);
	}
	snprintf(g_view->log + length, sizeof(g_view->log) - length, "%s\n", text);
	if (log != R_INVALID_ID) Rtext_editor_set_text(log, g_view->log);
}

static void log_stamped(const char* text) {
	char line[600], stamp[32];
	time_t now = time(NULL);
	struct tm* local = localtime(&now);
	if (local) strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", local);
	else snprintf(stamp, sizeof(stamp), "now");
	snprintf(line, sizeof(line), "[%s] %s", stamp, text);
	log_line(line);
}

static void show_bottom(int index) {
	Rid tabs = W("ide_bottom"), result = W("ide_btn_result"), output = W("ide_btn_output");
	if (tabs != R_INVALID_ID) Rtab_view_set_active(tabs, index);
	if (result != R_INVALID_ID) Rwidget_set_attribute(result, "Class", index == 0 ? "stripe-on" : "");
	if (output != R_INVALID_ID) Rwidget_set_attribute(output, "Class", index == 1 ? "stripe-on" : "");
}

static void fail(const char* message) {
	log_stamped(message);
	set_label("ide_status", message);
	show_bottom(1);
}

/* ---------------------------------------------------------------------------
 *  Running a statement
 * ------------------------------------------------------------------------- */

static const IdeTable* table_named(const char* name) {
	int i;
	/* shop.public.orders, public.orders and orders are the same table */
	const char* dot = strrchr(name, '.');
	if (dot) name = dot + 1;
	for (i = 0; i < TABLE_COUNT; i++) {
		if (strcmp(k_tables[i].name, name) == 0) return &k_tables[i];
	}
	return NULL;
}

static int column_index(const IdeTable* table, const char* name) {
	char cells[MAX_COLUMNS][CELL_SIZE];
	int count = split_cells(table->columns, cells), i;
	const char* dot = strrchr(name, '.'); /* o.id */
	if (dot) name = dot + 1;
	for (i = 0; i < count; i++) {
		if (strcmp(cells[i], name) == 0) return i;
	}
	return -1;
}

/* WHERE <column> <op> <value>: does the row pass? */
static int row_passes(const char* cell, int numeric, const char* op, const char* value) {
	int order;
	if (numeric) {
		double a = atof(cell), b = atof(value);
		order = a < b ? -1 : a > b ? 1 : 0;
	} else {
		order = strcmp(cell, value);
	}
	if (strcmp(op, "=") == 0) return order == 0;
	if (strcmp(op, "<>") == 0 || strcmp(op, "!=") == 0) return order != 0;
	if (strcmp(op, "<") == 0) return order < 0;
	if (strcmp(op, ">") == 0) return order > 0;
	if (strcmp(op, "<=") == 0) return order <= 0;
	if (strcmp(op, ">=") == 0) return order >= 0;
	return 1;
}

static void fill_grid(const IdeTable* table, const int* picked, int picked_count, int where_column, const char* op,
	const char* value, int limit, int order_column, int descending, const char* title) {
	Rid grid = W("ide_grid"), tabs = W("ide_bottom"), page = W("ide_result_page");
	char headers[MAX_COLUMNS][CELL_SIZE], types[MAX_COLUMNS][CELL_SIZE], cells[MAX_COLUMNS][CELL_SIZE];
	char row_text[512], text[256];
	int i, c, shown = 0;
	int execution = 2 + rand() % 14, fetching = 4 + table->row_count * 2 + rand() % 9;
	if (grid == R_INVALID_ID) return;
	split_cells(table->columns, headers);
	if (table->types[0]) split_cells(table->types, types);
	else memset(types, 0, sizeof(types));

	Rtable_clear_columns(grid);
	for (c = 0; c < picked_count; c++) {
		int column = picked[c], numeric = (table->numeric >> column) & 1;
		const char* name = headers[column];
		float width = numeric ? 92.0f : (strstr(name, "_at") || strcmp(name, "month") == 0 ? 160.0f : 140.0f);
		Rtable_add_column(grid, name, width);
		if (numeric) Rtable_set_column_align(grid, c, 1.0f);
	}
	if (picked_count > 0) Rtable_set_column_fill(grid, picked_count - 1, 1.0f);

	for (i = 0; i < table->row_count && (limit < 0 || shown < limit); i++) {
		size_t length = 0;
		split_cells(table->rows[i], cells);
		if (where_column >= 0 && !row_passes(cells[where_column], (table->numeric >> where_column) & 1, op, value)) continue;
		row_text[0] = '\0';
		for (c = 0; c < picked_count; c++) {
			length += (size_t)snprintf(row_text + length, sizeof(row_text) - length, "%s%s", c ? "|" : "", cells[picked[c]]);
			if (length >= sizeof(row_text)) break;
		}
		Rtable_add_row(grid, row_text);
		shown++;
	}
	if (order_column >= 0) {
		for (c = 0; c < picked_count; c++) {
			if (picked[c] == order_column) Rtable_sort(grid, c, descending);
		}
	}

	snprintf(text, sizeof(text), "%d row%s", shown, shown == 1 ? "" : "s");
	set_label("ide_rows", text);
	snprintf(text, sizeof(text), "%d row%s retrieved starting from 1 in %d ms (execution: %d ms, fetching: %d ms)",
		shown, shown == 1 ? "" : "s", execution + fetching, execution, fetching);
	set_label("ide_status", text);
	log_stamped(text);
	if (tabs != R_INVALID_ID && page != R_INVALID_ID) Rtab_view_set_tab_title(tabs, page, title);
	show_bottom(0);
}

static void run_select(const char* lower) {
	const IdeTable* table;
	const char *from, *where, *limit_at, *order_at;
	char name[64], title[96], word[64], message[200];
	int picked[MAX_COLUMNS], picked_count = 0, where_column = -1, limit = -1, order_column = -1, descending = 0;
	char op[3] = "", value[CELL_SIZE] = "";

	/* the two queries written in the editors, which join tables */
	if (strstr(lower, "date_trunc")) {
		int all[4] = { 0, 1, 2, 3 };
		fill_grid(&k_monthly_result, all, 4, -1, "", "", -1, -1, 0, "Result: monthly");
		return;
	}
	if (find_word(lower, "join") && strstr(lower, "customers")) {
		int all[5] = { 0, 1, 2, 3, 4 };
		fill_grid(&k_week_result, all, 5, -1, "", "", -1, -1, 0, "Result: orders");
		return;
	}

	from = find_word(lower, "from");
	if (!from) {
		fail("[42601] ERROR: SELECT without FROM is not part of this demo");
		return;
	}
	word_at(skip_space(from + 4), name, sizeof(name));
	table = table_named(name);
	if (!table) {
		snprintf(message, sizeof(message), "[42P01] ERROR: relation \"%s\" does not exist", name);
		fail(message);
		return;
	}

	/* the columns between SELECT and FROM */
	{
		const char* at = skip_space(find_word(lower, "select") + 6);
		char alias[64];
		size_t alias_length = word_at(at, alias, sizeof(alias));
		/* "*" and "t.*" are every column */
		if (*at == '*' || (alias_length > 0 && alias[alias_length - 1] == '.' && at[alias_length] == '*')) {
			char cells[MAX_COLUMNS][CELL_SIZE];
			int count = split_cells(table->columns, cells);
			for (picked_count = 0; picked_count < count; picked_count++) picked[picked_count] = picked_count;
		} else {
			while (at < from && picked_count < MAX_COLUMNS) {
				int index;
				size_t length = word_at(at, word, sizeof(word));
				if (length == 0) {
					at++;
					continue;
				}
				index = column_index(table, word);
				if (index < 0) {
					snprintf(message, sizeof(message), "[42703] ERROR: column \"%s\" does not exist", word);
					fail(message);
					return;
				}
				picked[picked_count++] = index;
				at = skip_space(at + length);
				/* an alias (AS x, or a bare word) is skipped up to the next comma */
				while (at < from && *at != ',') at++;
			}
		}
	}

	where = find_word(lower, "where");
	if (where) {
		const char* at = skip_space(where + 5);
		size_t length = word_at(at, word, sizeof(word)), n = 0;
		where_column = column_index(table, word);
		if (where_column < 0) {
			snprintf(message, sizeof(message), "[42703] ERROR: column \"%s\" does not exist", word);
			fail(message);
			return;
		}
		at = skip_space(at + length);
		while ((*at == '<' || *at == '>' || *at == '=' || *at == '!') && n < 2) op[n++] = *at++;
		op[n] = '\0';
		at = skip_space(at);
		if (*at == '\'') {
			/* a text: the original case counts, but the statement here is lower case; good enough for a demo */
			size_t v = 0;
			at++;
			while (*at && *at != '\'' && v + 1 < sizeof(value)) value[v++] = *at++;
			value[v] = '\0';
		} else {
			word_at(at, value, sizeof(value));
		}
	}
	order_at = find_word(lower, "order");
	if (order_at && find_word(order_at, "by")) {
		const char* at = skip_space(find_word(order_at, "by") + 2);
		size_t length = word_at(at, word, sizeof(word));
		order_column = column_index(table, word);
		descending = find_word(skip_space(at + length), "desc") == skip_space(at + length);
	}
	limit_at = find_word(lower, "limit");
	if (limit_at) limit = atoi(skip_space(limit_at + 5));

	snprintf(title, sizeof(title), "shop.public.%s", table->name);
	fill_grid(table, picked, picked_count, where_column, op, value, limit, order_column, descending, title);
}

static void run_change(const char* lower) {
	char text[160];
	int rows = find_word(lower, "where") ? 1 : 3;
	int took = 3 + rand() % 9;
	snprintf(text, sizeof(text), "%d row%s affected in %d ms", rows, rows == 1 ? "" : "s", took);
	log_stamped(text);
	if (g_view->manual_tx) {
		g_view->pending++;
		Rwidget_set_enabled(W("ide_commit"), R_TRUE);
		Rwidget_set_enabled(W("ide_rollback"), R_TRUE);
		snprintf(text, sizeof(text), "%d row%s affected; %d change%s waiting for a commit", rows, rows == 1 ? "" : "s",
			g_view->pending, g_view->pending == 1 ? "" : "s");
	}
	set_label("ide_status", text);
	show_bottom(1);
}

static void run_sql(const char* sql) {
	char lower[1024], echo[1100];
	const char* start;
	/* comments before the statement do not count */
	lower_copy(lower, sizeof(lower), sql);
	start = skip_space(lower);
	for (;;) {
		if (start[0] == '-' && start[1] == '-') {
			const char* end = strchr(start, '\n');
			start = end ? skip_space(end) : start + strlen(start);
		} else if (start[0] == '/' && start[1] == '*') {
			const char* end = strstr(start + 2, "*/");
			start = end ? skip_space(end + 2) : start + strlen(start);
		} else {
			break;
		}
	}
	if (!*start) {
		set_label("ide_status", "Nothing to run here: put the caret in a statement");
		return;
	}
	snprintf(g_view->last_sql, sizeof(g_view->last_sql), "%s", sql);
	snprintf(echo, sizeof(echo), "shop.public> %s", skip_space(sql));
	log_line(echo);

	if (strncmp(start, "select", 6) == 0) run_select(start);
	else if (strncmp(start, "update", 6) == 0 || strncmp(start, "insert", 6) == 0 || strncmp(start, "delete", 6) == 0) run_change(start);
	else fail("[0A000] ERROR: only SELECT, INSERT, UPDATE and DELETE are understood here");
}

/* The editor of the active tab. */
static Rid active_editor(void) {
	Rid tabs = W("ide_tabs");
	return tabs != R_INVALID_ID && Rtab_view_get_active(tabs) == 1 ? W("ide_editor2") : W("ide_editor");
}

/* The selection, or else the statement around the caret (between two ';'). */
static void statement_at_caret(Rid editor, char* out, size_t size) {
	const char* selected = Rtext_editor_get_selected_text(editor);
	const char* text = Rtext_editor_get_text(editor);
	const char *at, *begin, *end;
	int line = 0, column = 0, l = 0;
	size_t length;
	out[0] = '\0';
	if (selected && *selected) {
		snprintf(out, size, "%s", selected);
		return;
	}
	if (!text) return;
	Rtext_editor_get_cursor(editor, &line, &column);
	at = text;
	while (l < line && *at) {
		if (*at++ == '\n') l++;
	}
	while (column-- > 0 && *at && *at != '\n') at++;
	/* the caret just after a ';' still means the statement before it */
	if (at > text && at[-1] == ';' && (*at == '\n' || *at == '\0')) at--;
	begin = at;
	while (begin > text && begin[-1] != ';') begin--;
	end = strchr(at, ';');
	if (!end) end = at + strlen(at);
	/* the caret on an empty line between statements: the next one */
	if (*skip_space(begin) == '\0' || skip_space(begin) >= end) return;
	length = (size_t)(end - begin);
	if (length >= size) length = size - 1;
	memcpy(out, begin, length);
	out[length] = '\0';
}

/* ---------------------------------------------------------------------------
 *  The explorer
 * ------------------------------------------------------------------------- */

static Rid add_item(Rid tree, Rid parent, const char* text, int icon) {
	Rid item = Rtree_view_add_item(tree, parent, text);
	if (icon >= 0 && g_view->icons[icon] != R_INVALID_ID) Rtree_item_set_icon(item, g_view->icons[icon], 0.0f, 0.0f, 1.0f, 1.0f);
	return item;
}

static Rid add_grey(Rid tree, Rid parent, const char* text, int icon) {
	Rid item = add_item(tree, parent, text, icon);
	Rtree_item_set_text_color(item, 0.55f, 0.55f, 0.55f, 1.0f);
	return item;
}

static void add_table(Rid tree, Rid parent, const IdeTable* table, int expanded) {
	char headers[MAX_COLUMNS][CELL_SIZE], types[MAX_COLUMNS][CELL_SIZE], text[160];
	int count = split_cells(table->columns, headers), i;
	Rid item = add_item(tree, parent, table->name, table->is_view ? ICON_VIEW : ICON_TABLE);
	Rid columns = add_item(tree, item, "columns", ICON_FOLDER);
	split_cells(table->types, types);
	Rtree_item_set_user_handle(item, (void*)table);
	for (i = 0; i < count; i++) {
		int key = !table->is_view && i == 0;
		snprintf(text, sizeof(text), "%s   %s%s", headers[i], types[i], key ? " (PK)" : "");
		add_item(tree, columns, text, key ? ICON_KEY : ICON_COLUMN);
	}
	if (!table->is_view) {
		Rid keys = add_item(tree, item, "keys", ICON_FOLDER);
		snprintf(text, sizeof(text), "%s_pkey   (%s)", table->name, headers[0]);
		add_item(tree, keys, text, ICON_KEY);
		if (strcmp(table->name, "customers") == 0) {
			Rid indexes = add_item(tree, item, "indexes", ICON_FOLDER);
			add_item(tree, indexes, "customers_email_key   (email) UNIQUE", ICON_INDEX);
		}
	}
	Rtree_item_set_expanded(columns, expanded);
	Rtree_item_set_expanded(item, expanded);
}

static void build_tree(void) {
	Rid tree = W("ide_tree"), source, shop, pub, folder, audit;
	int i;
	if (tree == R_INVALID_ID) return;
	Rtree_view_clear_items(tree);
	source = add_item(tree, R_INVALID_ID, "postgres@localhost   1 of 3", ICON_DATASOURCE);
	shop = add_item(tree, source, "shop", ICON_DATABASE);
	pub = add_item(tree, shop, "public", ICON_SCHEMA);
	folder = add_item(tree, pub, "tables   4", ICON_FOLDER);
	for (i = 0; i < TABLE_COUNT; i++) {
		if (!k_tables[i].is_view) add_table(tree, folder, &k_tables[i], strcmp(k_tables[i].name, "orders") == 0);
	}
	Rtree_item_set_expanded(folder, R_TRUE);
	folder = add_item(tree, pub, "views   1", ICON_FOLDER);
	add_table(tree, folder, &k_tables[TABLE_COUNT - 1], R_FALSE);
	folder = add_item(tree, pub, "routines   1", ICON_FOLDER);
	add_item(tree, folder, "refresh_stats()   void", ICON_ROUTINE);
	folder = add_item(tree, pub, "sequences   3", ICON_FOLDER);
	add_item(tree, folder, "customers_id_seq", ICON_SEQUENCE);
	add_item(tree, folder, "orders_id_seq", ICON_SEQUENCE);
	add_item(tree, folder, "products_id_seq", ICON_SEQUENCE);
	audit = add_item(tree, shop, "audit", ICON_SCHEMA);
	folder = add_item(tree, audit, "tables   1", ICON_FOLDER);
	add_item(tree, folder, "events", ICON_TABLE);
	add_grey(tree, source, "postgres", ICON_DATABASE);
	add_grey(tree, source, "template1", ICON_DATABASE);
	add_grey(tree, R_INVALID_ID, "mysql@staging", ICON_DATASOURCE);
	Rtree_item_set_expanded(pub, R_TRUE);
	Rtree_item_set_expanded(shop, R_TRUE);
	Rtree_item_set_expanded(source, R_TRUE);
}

/* a double click (or Enter) on a table opens its rows */
static void on_tree_activated(Rid tree, Rid item, void* user_data) {
	const IdeTable* table = (const IdeTable*)Rtree_item_get_user_handle(item);
	char sql[128];
	(void)tree;
	g_view = (IdeView*)user_data;
	if (!table) return;
	snprintf(sql, sizeof(sql), "SELECT t.* FROM shop.public.%s t", table->name);
	run_sql(sql);
}

/* ---------------------------------------------------------------------------
 *  Actions
 * ------------------------------------------------------------------------- */

static void on_ide(Rid sender, const char* page_action, void* user_data) {
	char action[64];
	g_view = (IdeView*)user_data;
	/* idem.run and ide.run are the same action, on their own page */
	snprintf(action, sizeof(action), "ide.%s", page_action + strlen(g_view->actions));
	if (strcmp(action, "ide.run") == 0) {
		char sql[1024];
		statement_at_caret(active_editor(), sql, sizeof(sql));
		run_sql(sql);
	} else if (strcmp(action, "ide.run.again") == 0) {
		if (g_view->last_sql[0]) run_sql(g_view->last_sql);
	} else if (strcmp(action, "ide.refresh") == 0) {
		build_tree();
		log_stamped("Synchronized postgres@localhost: 5 tables, 1 view, 1 routine");
		set_label("ide_status", "Synchronized postgres@localhost");
	} else if (strcmp(action, "ide.collapse") == 0) {
		Rid tree = W("ide_tree");
		int i;
		for (i = 0; tree != R_INVALID_ID && i < Rtree_view_get_item_count(tree); i++) Rtree_item_set_expanded(Rtree_view_get_item(tree, i), R_FALSE);
	} else if (strcmp(action, "ide.tx") == 0) {
		g_view->manual_tx = Rcombo_box_get_selected(sender) == 1;
		set_label("ide_tx_status", g_view->manual_tx ? "Tx: Manual" : "Tx: Auto");
		if (!g_view->manual_tx && g_view->pending) {
			log_stamped("Switching to auto-commit: pending changes committed");
			g_view->pending = 0;
		}
		Rwidget_set_enabled(W("ide_commit"), g_view->manual_tx && g_view->pending);
		Rwidget_set_enabled(W("ide_rollback"), g_view->manual_tx && g_view->pending);
	} else if (strcmp(action, "ide.commit") == 0 || strcmp(action, "ide.rollback") == 0) {
		int commit = strcmp(action, "ide.commit") == 0;
		char text[96];
		snprintf(text, sizeof(text), "%s: %d change%s", commit ? "COMMIT" : "ROLLBACK", g_view->pending, g_view->pending == 1 ? "" : "s");
		log_line(commit ? "shop.public> COMMIT" : "shop.public> ROLLBACK");
		log_stamped(text);
		set_label("ide_status", text);
		g_view->pending = 0;
		Rwidget_set_enabled(W("ide_commit"), R_FALSE);
		Rwidget_set_enabled(W("ide_rollback"), R_FALSE);
	} else if (strcmp(action, "ide.row.add") == 0) {
		Rid grid = W("ide_grid");
		int row;
		if (grid == R_INVALID_ID || Rtable_get_column_count(grid) == 0) return;
		row = Rtable_add_row(grid, NULL);
		Rtable_set_cell(grid, row, 0, "<generated>");
		Rtable_set_selected(grid, row);
		Rtable_scroll_to_row(grid, row);
		set_label("ide_status", "A new row: a demo, it is not saved");
	} else if (strcmp(action, "ide.row.delete") == 0) {
		Rid grid = W("ide_grid");
		int row = grid != R_INVALID_ID ? Rtable_get_selected(grid) : -1;
		if (row < 0) {
			set_label("ide_status", "Select a row to delete first");
			return;
		}
		Rtable_remove_row(grid, row);
		set_label("ide_status", "Row deleted: a demo, nothing is saved");
	} else if (strcmp(action, "ide.show.result") == 0) {
		show_bottom(0);
	} else if (strcmp(action, "ide.show.output") == 0) {
		show_bottom(1);
	} else if (strcmp(action, "ide.stripe.db") == 0) {
		/* the left stripe hides and shows the Database tool window */
		Rid pane = W("ide_dbpane");
		int shown = pane != R_INVALID_ID && Rwidget_get_visibility(pane) == R_VISIBLE;
		if (pane != R_INVALID_ID) Rwidget_set_visibility(pane, shown ? R_COLLAPSED : R_VISIBLE);
		Rwidget_set_attribute(sender, "Class", shown ? "" : "stripe-on");
	} else {
		app_toast("Not part of this demo", R_TOAST_INFO);
	}
}

/* ---------------------------------------------------------------------------
 *  Init
 * ------------------------------------------------------------------------- */

void ide_init(void) {
	static const char* const actions[] = { "run", "run.again", "refresh", "collapse", "tx", "commit", "rollback",
		"row.add", "row.delete", "show.result", "show.output", "stripe.db", "stripe.files", "stripe.structure", "stub" };
	RLanguageDesc sql;
	char path[512];
	size_t i;
	int v;
	/* SQL is not built into Raven's editor: declared here, before the page is built */
	memset(&sql, 0, sizeof(sql));
	sql.name = "SQL";
	sql.extensions = "sql";
	sql.keywords = "select from where and or not in is like ilike between join inner left right full outer cross on as "
		"group by order having limit offset distinct union all insert into values update set delete create alter drop "
		"table view index sequence schema database primary key foreign references unique default check constraint "
		"begin commit rollback case when then else end asc desc with returning interval exists cascade grant revoke";
	sql.types = "integer int bigint smallint serial bigserial numeric decimal real varchar char text boolean bool "
		"timestamp timestamptz date time uuid json jsonb bytea";
	sql.constants = "true false null";
	sql.line_comment = "--";
	sql.block_comment_start = "/*";
	sql.block_comment_end = "*/";
	sql.string_quotes = "'\"";
	sql.flags = R_LANGUAGE_IGNORE_CASE;
	Rlanguage_register(&sql);

	for (v = 0; v < VIEW_COUNT; v++) {
		IdeView* view = &g_views[v];
		for (i = 0; i < ICON_COUNT; i++) {
			snprintf(path, sizeof(path), "%s/icons/%s/%s.svg", APP_UI_DIR, view->icon_dir, k_icon_files[i]);
			view->icons[i] = Rtexture_create_from_file(path);
		}
		for (i = 0; i < sizeof(actions) / sizeof(actions[0]); i++) {
			char name[64];
			snprintf(name, sizeof(name), "%s%s", view->actions, actions[i]);
			Raction_bind(name, on_ide, view);
		}
	}
	srand((unsigned)time(NULL));
}

static void bind_view(void) {
	Rid tree = W("ide_tree"), grid = W("ide_grid");
	if (tree == R_INVALID_ID) return;
	build_tree();
	Rtree_view_set_activated_callback(tree, on_tree_activated, g_view);
	if (grid != R_INVALID_ID) Rtable_set_grid_lines(grid, R_TRUE);
	/* a reload rebuilt the log and the grid empty: fill them again */
	if (g_view->log[0]) Rtext_editor_set_text(W("ide_log"), g_view->log);
	else log_stamped("Connected to postgres@localhost (PostgreSQL 16.4)");
	run_sql(g_view->last_sql[0] ? g_view->last_sql : "SELECT t.* FROM shop.public.orders t");
	g_view->caret_line = g_view->caret_column = -1;
}

void ide_bind_widgets(void) {
	int v;
	for (v = 0; v < VIEW_COUNT; v++) {
		g_view = &g_views[v];
		bind_view();
	}
}

/* The caret position in the status bar, as it moves. */
static void frame_view(void) {
	Rid editor, label = W("ide_caret");
	int line = 0, column = 0;
	char text[32];
	if (label == R_INVALID_ID) return;
	editor = active_editor();
	if (editor == R_INVALID_ID) return;
	Rtext_editor_get_cursor(editor, &line, &column);
	if (line == g_view->caret_line && column == g_view->caret_column) return;
	g_view->caret_line = line;
	g_view->caret_column = column;
	snprintf(text, sizeof(text), "%d:%d", line + 1, column + 1);
	Rlabel_set_text(label, text);
}

void ide_frame(void) {
	int v;
	for (v = 0; v < VIEW_COUNT; v++) {
		g_view = &g_views[v];
		frame_view();
	}
}
