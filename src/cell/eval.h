/* Cell prompt text parsing. Free of compositor state so tests can use it. */
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	const char *p;
	const char *err;
} CellExpr;

static double cell_expr_sum(CellExpr *e);

static char cell_expr_peek(CellExpr *e) {
	while (isspace((unsigned char)*e->p))
		e->p++;
	return *e->p;
}

static double cell_expr_atom(CellExpr *e) {
	char ch = cell_expr_peek(e);
	double v;

	if (ch == '-' || ch == '+') {
		e->p++;
		v = cell_expr_atom(e);
		return ch == '-' ? -v : v;
	}
	if (ch == '(') {
		e->p++;
		v = cell_expr_sum(e);
		if (cell_expr_peek(e) == ')')
			e->p++;
		else if (!e->err)
			e->err = "missing )";
		return v;
	}
	/* strtod alone would also accept "inf" and "nan" */
	if (isdigit((unsigned char)ch) ||
		(ch == '.' && isdigit((unsigned char)e->p[1]))) {
		char *end;
		v = strtod(e->p, &end);
		e->p = end;
		return v;
	}
	if (!e->err)
		e->err = "not a number or calculation";
	return 0;
}

static double cell_expr_product(CellExpr *e) {
	double v = cell_expr_atom(e);
	char op;

	while (!e->err && ((op = cell_expr_peek(e)) == '*' || op == '/' ||
					   op == '%')) {
		e->p++;
		double r = cell_expr_atom(e);
		if (op == '*')
			v *= r;
		else if (r == 0 && !e->err)
			e->err = "division by zero";
		else
			v = op == '/' ? v / r : fmod(v, r);
	}
	return v;
}

static double cell_expr_sum(CellExpr *e) {
	double v = cell_expr_product(e);
	char op;

	while (!e->err && ((op = cell_expr_peek(e)) == '+' || op == '-')) {
		e->p++;
		double r = cell_expr_product(e);
		v = op == '+' ? v + r : v - r;
	}
	return v;
}

/* Returns NULL on success, else a message for the user. */
static const char *cell_eval(const char *s, double *out) {
	CellExpr e = {.p = s};

	*out = cell_expr_sum(&e);
	if (!e.err && cell_expr_peek(&e))
		e.err = "not a number or calculation";
	return e.err;
}


/* ---- commands ----
 *
 * A command is a tree: type(2, pipe(read(1), !(sort))) is a type node with a
 * pipe node below it, which has a read node below it. Nodes are worked off
 * from the leaves up, each leaving its text in value (see run.h). */

enum CellKind {
	CELL_TEXT,	/* string(...), "..." or a piece of a calculation */
	CELL_STDIN, /* what another cell piped into this one */
	CELL_READ,
	CELL_SHELL, /* !(...) and pipe(...): text is run on the value of kids */
	CELL_CALC,
	CELL_SEND, /* pipe(..., <cell>): replaces the text of a block */
	/* the ones from here on give no text */
	CELL_TYPE,
	CELL_FILTER,
	CELL_ZOOM,
	CELL_LAUNCH,
	CELL_CAPTURE,
	CELL_RECOVER,
	CELL_EXIT,
};

#define CELL_ZOOM_MIN 0.5
#define CELL_ZOOM_MAX 3.0

enum CellPart { CELL_ALL, CELL_REGION, CELL_SELECTION };

typedef struct CellNode CellNode;
struct CellNode {
	enum CellKind kind;
	enum CellPart part; /* of what is read or captured */
	bool clipboard;		/* captured into it, not to a file */
	bool piece;			/* literal part of a calculation */
	long cell;			/* 0: the one it runs in; for capture, the screen */
	double scale;		/* of zoom */
	char *text;			/* shell command or filter name */
	char *value;		/* the result, NULL until there is one */
	CellNode *kids, *next;
};

typedef struct {
	const char *p;
	const char *err;
	int depth;
} CellParser;

static CellNode *cell_parse_expr(CellParser *s);

static void cell_node_free(CellNode *n) {
	while (n) {
		CellNode *next = n->next;
		cell_node_free(n->kids);
		free(n->text);
		free(n->value);
		free(n);
		n = next;
	}
}

static void *cell_alloc(size_t size) {
	void *p = calloc(1, size);
	if (!p)
		abort();
	return p;
}

static CellNode *cell_node(enum CellKind kind) {
	CellNode *n = cell_alloc(sizeof(*n));
	n->kind = kind;
	return n;
}

static bool cell_gives_text(const CellNode *n) { return n->kind < CELL_TYPE; }

/* The next node to work on: one whose kids are done. NULL at the end. */
static CellNode *cell_next(CellNode *n) {
	if (n->value)
		return NULL;
	for (CellNode *kid = n->kids; kid; kid = kid->next) {
		CellNode *next = cell_next(kid);
		if (next)
			return next;
	}
	return n;
}

/* The values of all kids in a row. Within calculations they count as if they
 * were in parentheses. */
static char *cell_join(const CellNode *n) {
	size_t size = 1;
	for (const CellNode *kid = n->kids; kid; kid = kid->next)
		size += strlen(kid->value) + 2;
	char *out = cell_alloc(size), *end = out;
	for (const CellNode *kid = n->kids; kid; kid = kid->next)
		end += sprintf(end, n->kind == CELL_CALC && !kid->piece ? "(%s)" : "%s",
					   kid->value);
	return out;
}

static void *cell_error(CellParser *s, const char *msg) {
	if (!s->err)
		s->err = msg;
	return NULL;
}

static void cell_skip_space(const char **s) {
	while (isspace((unsigned char)**s))
		(*s)++;
}

/* Consumes ch (after spaces) if it comes next. */
static bool cell_accept(CellParser *s, char ch) {
	cell_skip_space(&s->p);
	if (*s->p != ch)
		return false;
	s->p++;
	return true;
}

static bool cell_expect(CellParser *s, char ch, const char *msg) {
	if (!cell_accept(s, ch))
		cell_error(s, msg);
	return !s->err;
}

static size_t cell_word(const char *p) {
	size_t n = 0;
	while (isalnum((unsigned char)p[n]) || p[n] == '_')
		n++;
	return n;
}

static bool cell_is_word(const char *p, size_t n, const char *want) {
	return n == strlen(want) && !strncmp(p, want, n);
}

static bool cell_accept_number(CellParser *s, long *out) {
	char *end;
	cell_skip_space(&s->p);
	if (!isdigit((unsigned char)*s->p))
		return false;
	*out = strtol(s->p, &end, 10);
	s->p = end;
	if (*out < 1)
		cell_error(s, "cells are numbered from 1");
	return true;
}

/* Finds the ) that belongs to the ( before p. Inside a shell command, quoted
 * ones do not count. */
static const char *cell_raw_end(const char *p, bool shell) {
	int depth = 0;
	char quote = 0;
	for (; *p; p++) {
		if (*p == '\\' && quote != '\'' && p[1])
			p++;
		else if (quote)
			quote = *p == quote ? 0 : quote;
		else if (shell && (*p == '"' || *p == '\''))
			quote = *p;
		else if (*p == '(')
			depth++;
		else if (*p == ')' && depth-- == 0)
			return p;
	}
	return NULL;
}

/* The length of the opening of a section that is not parsed any further:
 * `"`, `!(` or `string(`. 0 when there is none at p. */
static size_t cell_raw_open(const char *p) {
	return *p == '"'				   ? 1
		   : !strncmp(p, "!(", 2)	   ? 2
		   : !strncmp(p, "string(", 7) ? 7
									   : 0;
}

/* The closing character of the section, or NULL. */
static const char *cell_raw_close(const char *p, size_t open) {
	if (open > 1)
		return cell_raw_end(p + open, open == 2);
	for (p++; *p && *p != '"'; p++) {
		if (*p == '\\' && p[1])
			p++;
	}
	return *p ? p : NULL;
}

/* Copies a section, resolving escapes unless it is a !(shell command). */
static char *cell_parse_raw(CellParser *s) {
	size_t open = cell_raw_open(s->p);
	const char *end = cell_raw_close(s->p, open), *p = s->p + open;
	if (!end)
		return cell_error(s, open == 1 ? "missing closing \"" : "missing )");
	char *out = cell_alloc(end - p + 1), *to = out;
	for (; p < end; p++) {
		if (open != 2 && *p == '\\' && strchr("nt\"\\()", p[1])) {
			p++;
			*to++ = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p;
		} else {
			*to++ = *p;
		}
	}
	s->p = end + 1;
	return out;
}

/* Adds "command" or !(command) to the pipeline of n. */
static void cell_parse_stage(CellParser *s, CellNode *n) {
	cell_skip_space(&s->p);
	size_t open = cell_raw_open(s->p);
	char *cmd = open == 1 || open == 2
					? cell_parse_raw(s)
					: cell_error(s, "pipe into !(command) or a cell number");
	if (!cmd)
		return;
	if (cmd[strspn(cmd, " \t\n")]) {
		const char *old = n->text ? n->text : "";
		size_t size = strlen(old) + strlen(cmd) + 16;
		char *all = cell_alloc(size);
		/* the newline keeps a trailing # comment from eating the brace */
		snprintf(all, size, "%s%s{ %s\n}", old, *old ? " | " : "", cmd);
		free(n->text);
		n->text = all;
	} else {
		cell_error(s, "empty command");
	}
	free(cmd);
}

/* An argument that has to give text. NULL after an error. */
static CellNode *cell_parse_text(CellParser *s) {
	cell_skip_space(&s->p);
	if (isdigit((unsigned char)*s->p))
		return cell_error(s, "use string(5) for the text, read(5) for a cell");
	CellNode *n = cell_parse_expr(s);
	if (n && !cell_gives_text(n)) {
		cell_error(s, "only commands that give text can be used here");
		cell_node_free(n);
		return NULL;
	}
	return n;
}

/* Text arguments up to the ). */
static void cell_parse_texts(CellParser *s, CellNode *n) {
	CellNode **last = &n->kids;
	do {
		if (!(*last = cell_parse_text(s)))
			return;
		last = &(*last)->next;
	} while (cell_accept(s, ','));
	cell_expect(s, ')', "missing )");
}

static CellNode *cell_parse_pipe(CellParser *s) {
	CellNode *n = cell_node(CELL_SHELL);
	long number = 0;

	if (!cell_expect(s, '(', "usage: pipe(read, !(command))"))
		return n;
	cell_skip_space(&s->p);
	size_t open = cell_raw_open(s->p);
	if (open == 1 || open == 2) {
		cell_parse_stage(s, n);
	} else if (cell_accept_number(s, &number)) {
		n->kids = cell_node(CELL_READ);
		n->kids->cell = number;
	} else {
		n->kids = cell_parse_text(s);
	}
	while (!s->err && cell_accept(s, ',')) {
		if (n->kind == CELL_SEND) {
			cell_error(s, "a target cell has to come last");
		} else if (cell_accept_number(s, &number)) {
			CellNode *send = cell_node(CELL_SEND);
			send->cell = number;
			send->kids = n;
			n = send;
		} else {
			cell_parse_stage(s, n);
		}
	}
	cell_expect(s, ')', "missing )");
	return n;
}

static CellNode *cell_parse_read(CellParser *s) {
	static const char usage[] =
		"usage: read, read(region), read(selection) or read(<cell>)";
	CellNode *n = cell_node(CELL_READ);

	if (!cell_accept(s, '('))
		return n;
	bool number = cell_accept_number(s, &n->cell);
	if (!number || cell_accept(s, ',')) {
		cell_skip_space(&s->p);
		size_t len = cell_word(s->p);
		if (cell_is_word(s->p, len, "region"))
			n->part = CELL_REGION;
		else if (cell_is_word(s->p, len, "selection"))
			n->part = CELL_SELECTION;
		else
			cell_error(s, usage);
		s->p += len;
	}
	cell_expect(s, ')', usage);
	return n;
}

static CellNode *cell_parse_capture(CellParser *s) {
	static const char usage[] =
		"usage: capture, capture(region) or "
		"capture(<cell>, full or region, save or clipboard)";
	CellNode *n = cell_node(CELL_CAPTURE);

	n->clipboard = true;
	if (!cell_accept(s, '('))
		return n;
	cell_skip_space(&s->p);
	size_t len = cell_word(s->p);
	if (cell_is_word(s->p, len, "region")) {
		n->part = CELL_REGION;
		s->p += len;
		cell_expect(s, ')', usage);
		return n;
	}
	if (!cell_accept_number(s, &n->cell))
		cell_error(s, usage);
	cell_expect(s, ',', usage);
	cell_skip_space(&s->p);
	len = cell_word(s->p);
	if (cell_is_word(s->p, len, "region"))
		n->part = CELL_REGION;
	else if (!cell_is_word(s->p, len, "full"))
		cell_error(s, usage);
	s->p += len;
	cell_expect(s, ',', usage);
	cell_skip_space(&s->p);
	len = cell_word(s->p);
	if (cell_is_word(s->p, len, "save"))
		n->clipboard = false;
	else if (!cell_is_word(s->p, len, "clipboard"))
		cell_error(s, usage);
	s->p += len;
	cell_expect(s, ')', usage);
	return n;
}

/* Numbers and operators are kept as they are, anything else is a command
 * whose text takes its place. */
static CellNode *cell_parse_calc(CellParser *s) {
	CellNode *n = cell_node(CELL_CALC), **last = &n->kids;
	int depth = 0;

	if (!cell_expect(s, '(', "usage: calc(1 + 2)"))
		return n;
	while (!s->err) {
		const char *from = s->p;
		while (*s->p && !isalpha((unsigned char)*s->p) &&
			   !cell_raw_open(s->p) && !(*s->p == ')' && !depth)) {
			char *end = NULL;
			if (isdigit((unsigned char)*s->p)) /* 1e5 is no command */
				strtod(s->p, &end);
			else
				depth += *s->p == '(' ? 1 : *s->p == ')' ? -1 : 0;
			s->p = end ? end : s->p + 1;
		}
		if (s->p > from) {
			*last = cell_node(CELL_TEXT);
			(*last)->piece = true;
			(*last)->value = cell_alloc(s->p - from + 1);
			memcpy((*last)->value, from, s->p - from);
			last = &(*last)->next;
		}
		if (!*s->p)
			cell_error(s, "missing )");
		else if (*s->p == ')')
			break;
		else if ((*last = cell_parse_text(s)))
			last = &(*last)->next;
	}
	cell_expect(s, ')', "missing )");
	return n;
}

static CellNode *cell_parse_command(CellParser *s) {
	CellNode *n = NULL;
	cell_skip_space(&s->p);
	size_t open = cell_raw_open(s->p), len = cell_word(s->p);
	const char *word = s->p;

	if (open == 2) {
		n = cell_node(CELL_SHELL);
		cell_parse_stage(s, n);
		return n;
	}
	if (open) {
		n = cell_node(CELL_TEXT);
		n->value = cell_parse_raw(s);
		return n;
	}
	s->p += len;
	if (cell_is_word(word, len, "pipe"))
		return cell_parse_pipe(s);
	if (cell_is_word(word, len, "read"))
		return cell_parse_read(s);
	if (cell_is_word(word, len, "calc"))
		return cell_parse_calc(s);
	if (cell_is_word(word, len, "stdin"))
		return cell_node(CELL_STDIN);
	if (cell_is_word(word, len, "capture"))
		return cell_parse_capture(s);
	if (cell_is_word(word, len, "recover"))
		return cell_node(CELL_RECOVER);
	if (cell_is_word(word, len, "exit")) {
		static const char usage[] = "usage: exit or exit(<cell>)";
		n = cell_node(CELL_EXIT);
		if (cell_accept(s, '(')) {
			if (!cell_accept_number(s, &n->cell))
				cell_error(s, usage);
			cell_expect(s, ')', usage);
		}
	} else if (cell_is_word(word, len, "filter")) {
		static const char usage[] = "usage: filter(invert)";
		n = cell_node(CELL_FILTER);
		if (cell_expect(s, '(', usage)) {
			cell_skip_space(&s->p);
			len = cell_word(s->p);
			n->text = cell_alloc(len + 1);
			memcpy(n->text, s->p, len);
			s->p += len;
			cell_expect(s, ')', usage);
		}
	} else if (cell_is_word(word, len, "zoom")) {
		static const char usage[] = "usage: zoom(1.25), from 0.5 to 3";
		char *end = NULL;
		n = cell_node(CELL_ZOOM);
		if (cell_expect(s, '(', usage)) {
			cell_skip_space(&s->p);
			if (isdigit((unsigned char)*s->p) || *s->p == '.')
				n->scale = strtod(s->p, &end);
			if (n->scale < CELL_ZOOM_MIN || n->scale > CELL_ZOOM_MAX)
				cell_error(s, usage);
			s->p = end ? end : s->p;
			cell_expect(s, ')', usage);
		}
	} else if (cell_is_word(word, len, "launch")) {
		n = cell_node(CELL_LAUNCH);
		if (cell_expect(s, '(', "usage: launch(!(command))")) {
			cell_skip_space(&s->p);
			if (cell_raw_open(s->p) == 2) { /* not run for its output */
				n->kids = cell_node(CELL_TEXT);
				n->kids->value = cell_parse_raw(s);
				cell_expect(s, ')', "missing )");
			} else {
				cell_parse_texts(s, n);
			}
		}
	} else if (cell_is_word(word, len, "type")) {
		static const char usage[] = "usage: type(<cell>, string(text))";
		n = cell_node(CELL_TYPE);
		if (cell_expect(s, '(', usage)) {
			if (!cell_accept_number(s, &n->cell))
				cell_error(s, usage);
			if (cell_expect(s, ',', usage))
				cell_parse_texts(s, n);
		}
	} else if (cell_is_word(word, len, "string")) {
		cell_error(s, "usage: string(text)");
	} else if (isdigit((unsigned char)*word) || strchr("(+-.", *word)) {
		cell_error(s, "to calculate, use calc(1 + 2)");
	} else {
		cell_error(s, "unknown command, Tab lists them all");
	}
	return n;
}

static CellNode *cell_parse_expr(CellParser *s) {
	if (s->depth >= 32)
		return cell_error(s, "nested too deeply");
	s->depth++;
	CellNode *n = cell_parse_command(s);
	s->depth--;
	if (s->err) {
		cell_node_free(n);
		return NULL;
	}
	return n;
}

/* Returns NULL after setting a message for the user. */
static CellNode *cell_parse(const char *in, const char **err) {
	CellParser s = {.p = in};
	CellNode *n = cell_parse_expr(&s);
	cell_skip_space(&s.p);
	if (n && *s.p) {
		cell_error(&s, "unexpected text at the end");
		cell_node_free(n);
		n = NULL;
	}
	*err = s.err;
	return n;
}

/* Whether a command, finished or not, uses stdin. */
static bool cell_wants_stdin(const char *in) {
	while (*in) {
		size_t open = cell_raw_open(in), len = cell_word(in);
		if (open) {
			if (!(in = cell_raw_close(in, open)))
				return false;
			in++;
		} else if (cell_is_word(in, len, "stdin")) {
			return true;
		} else {
			in += len ? len : 1;
		}
	}
	return false;
}

/* ---- completion ---- */

typedef struct {
	const char *text, *help;
} CellHint;

static const CellHint cell_commands[] = {
	{"!(", "run a shell command"},
	{"calc(", "calculate"},
	{"capture", "copy a picture of the whole screen"},
	{"capture(", "a region or a cell, to the clipboard or a file"},
	{"exit", "close this cell"},
	{"exit(", "close another cell"},
	{"filter(", "toggle a color filter"},
	{"launch(", "start an application"},
	{"pipe(", "pipe text through commands"},
	{"read", "extract the text"},
	{"read(", "a region, the selection, a cell"},
	{"recover", "bring back a replaced window"},
	{"stdin", "text piped in from a linked cell"},
	{"string(", "text as it is"},
	{"type(", "type text into a cell"},
	{"zoom(", "scale the contents, 0.5 to 3"},
	{0},
};
static const CellHint cell_texts[] = {
	{"read", "text of this cell"},
	{"read(", "a region, the selection, a cell"},
	{"stdin", "text piped in from a linked cell"},
	{"string(", "text as it is"},
	{"!(", "output of a shell command"},
	{"pipe(", "text piped through commands"},
	{"calc(", "result of a calculation"},
	{0},
};
static const CellHint cell_parts[] = {
	{"region)", "draw a rectangle"},
	{"selection)", "what is selected in the window"},
	{0},
};
static const CellHint cell_screen_parts[] = {
	{"region)", "draw a rectangle on the screen"},
	{0},
};
static const CellHint cell_areas[] = {
	{"full, ", "everything in the window"},
	{"region, ", "draw a rectangle"},
	{0},
};
static const CellHint cell_targets[] = {
	{"save)", "a file in $HOME"},
	{"clipboard)", "copy the picture"},
	{0},
};
static const CellHint cell_stages[] = {
	{"!(", "run a shell command"},
	{0},
};
static const CellHint cell_filters[] = {
	{"monochrome)", "black and white"},
	{"invert)", "invert all colors"},
	{"red)", "red channel only"},
	{"green)", "green channel only"},
	{"blue)", "blue channel only"},
	{0},
};

/* Finds what can be completed at the end of in. Returns the fixed candidates,
 * or NULL; *programs is set when it is the name of a program instead. *start
 * is where the word to replace begins. */
static const CellHint *cell_complete(const char *in, size_t *start,
									 bool *programs) {
	struct {
		const char *name;
		size_t len;
		int arg;
	} stack[40] = {{"", 0, 0}}, *f = stack;
	const char *p = in, *last = NULL;
	bool complete = false; /* right behind a value, nothing fits here */

	*programs = false;
	while (*p) {
		size_t open = cell_raw_open(p), len = cell_word(p);
		last = NULL;
		if (open) {
			const char *end = cell_raw_close(p, open);
			if (!end) {
				bool launch = cell_is_word(f->name, f->len, "launch");
				bool pipe = cell_is_word(f->name, f->len, "pipe");
				p += open;
				cell_skip_space(&p);
				*start = p - in;
				*programs = (open == 2 || launch || (pipe && open == 1)) &&
							!strpbrk(p, " \t");
				return NULL;
			}
			p = end + 1;
			complete = true;
		} else if (len || *p == '!') {
			last = p;
			p += len ? len : 1;
			complete = true;
			if (*p == '(' && f < stack + 39) {
				*++f = (typeof(*f)){last, len, 0};
				p++;
				last = NULL;
				complete = false;
			}
		} else {
			if (*p == '(' && f < stack + 39)
				*++f = (typeof(*f)){"", 0, 0};
			else if (*p == ')' && f > stack)
				f--;
			else if (*p == ',')
				f->arg++;
			if (!isspace((unsigned char)*p))
				complete = *p == ')';
			p++;
		}
	}
	*start = (last ? last : p) - in;
	if (complete && !last)
		return NULL;
	if (f == stack)
		return cell_commands;
	if (cell_is_word(f->name, f->len, "filter"))
		return cell_filters;
	if (cell_is_word(f->name, f->len, "read"))
		return cell_parts;
	if (cell_is_word(f->name, f->len, "capture"))
		return f->arg == 1	 ? cell_areas
			   : f->arg == 2 ? cell_targets
			   : f->arg == 0 ? cell_screen_parts
							 : NULL;
	if (cell_is_word(f->name, f->len, "pipe"))
		return f->arg ? cell_stages : cell_texts;
	if (cell_is_word(f->name, f->len, "launch"))
		return cell_stages;
	if (cell_is_word(f->name, f->len, "type"))
		return f->arg ? cell_texts : NULL;
	/* a calculation is mostly numbers: do not suggest without a letter */
	return !cell_is_word(f->name, f->len, "exit") &&
				   !cell_is_word(f->name, f->len, "zoom") && last
			   ? cell_texts
			   : NULL;
}
