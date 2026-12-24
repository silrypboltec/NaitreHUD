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
		e->err = "not a command or calculation";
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
		e.err = "not a command or calculation";
	return e.err;
}

static void cell_skip_space(const char **s) {
	while (isspace((unsigned char)**s))
		(*s)++;
}

/* Consumes ch (after spaces) if it comes next. */
static bool cell_accept(const char **s, char ch) {
	cell_skip_space(s);
	if (**s != ch)
		return false;
	(*s)++;
	return true;
}

/* Consumes the whole word w if it comes next. */
static bool cell_accept_word(const char **s, const char *w) {
	size_t n = strlen(w);
	cell_skip_space(s);
	if (strncmp(*s, w, n) || isalnum((unsigned char)(*s)[n]) || (*s)[n] == '_')
		return false;
	*s += n;
	return true;
}

/* Parses a "quoted" string with \n \t \" \\ escapes; out must hold
 * strlen(*s) + 1 bytes. */
static const char *cell_parse_string(const char **s, char *out) {
	const char *p;

	if (!cell_accept(s, '"'))
		return "expected a \"quoted\" text";
	for (p = *s; *p && *p != '"'; p++) {
		if (*p == '\\' && p[1] && strchr("nt\"\\", p[1])) {
			p++;
			*out++ = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p;
		} else {
			*out++ = *p;
		}
	}
	*out = '\0';
	if (!*p)
		return "missing closing \"";
	*s = p + 1;
	return NULL;
}

/* Parses `<cell> <text>`; text may be a quoted string.
 * out must hold strlen(s) + 1 bytes. */
static const char *cell_parse_type(const char *s, long *cell, char *out) {
	static const char usage[] = "usage: type <cell> <text>";
	char *end;

	*cell = strtol(s, &end, 10);
	if (end == s || *cell < 1 || !isspace((unsigned char)*end))
		return usage;
	s = end;
	cell_skip_space(&s);
	if (!*s)
		return usage;
	if (*s != '"') {
		strcpy(out, s);
		return NULL;
	}
	const char *err = cell_parse_string(&s, out);
	cell_skip_space(&s);
	return err ? err : *s ? usage : NULL;
}

/* Parses the `("command")` of launch. */
static const char *cell_parse_launch(const char *s, char *out) {
	static const char usage[] = "usage: launch(\"command\")";
	if (!cell_accept(&s, '('))
		return usage;
	const char *err = cell_parse_string(&s, out);
	if (err)
		return err;
	if (!cell_accept(&s, ')'))
		return "missing )";
	cell_skip_space(&s);
	return *s || !out[strspn(out, " \t\n")] ? usage : NULL;
}

/* ---- read and pipe ---- */

enum CellSource {
	CELL_FROM_COMMAND, /* the shell pipeline makes its own input */
	CELL_FROM_READ,	   /* text of the cell itself */
	CELL_FROM_REGION,  /* text of a region the user selects */
	CELL_FROM_CELL,	   /* text of another cell */
};

/* What a read or pipe expression amounts to:
 * source text -> shell pipeline (may be empty) -> new block or target cell */
typedef struct {
	enum CellSource source;
	long cell;	 /* for CELL_FROM_CELL */
	long target; /* 0 for a new block */
	char shell[8192];
} CellPlan;

static const char *cell_parse_pipe(const char **s, CellPlan *p, int depth);

static bool cell_accept_number(const char **s, long *out) {
	char *end;
	cell_skip_space(s);
	if (!isdigit((unsigned char)**s))
		return false;
	*out = strtol(*s, &end, 10);
	*s = end;
	return *out > 0;
}

static const char *cell_parse_source(const char **s, CellPlan *p, int depth) {
	if (cell_accept_word(s, "read")) {
		p->source = CELL_FROM_READ;
		if (!cell_accept(s, '('))
			return NULL;
		if (cell_accept_word(s, "region"))
			p->source = CELL_FROM_REGION;
		else if (cell_accept_number(s, &p->cell))
			p->source = CELL_FROM_CELL;
		else
			return "usage: read, read(region) or read(<cell>)";
		return cell_accept(s, ')') ? NULL : "missing )";
	}
	if (cell_accept_word(s, "pipe"))
		return cell_parse_pipe(s, p, depth + 1);
	if (cell_accept_number(s, &p->cell)) {
		p->source = CELL_FROM_CELL;
		return NULL;
	}
	return "pipe from read, read(region), a cell or a \"command\"";
}

static const char *cell_parse_stage(const char **s, CellPlan *p) {
	char cmd[4096];
	size_t used = strlen(p->shell);

	if (strlen(*s) >= sizeof(cmd))
		return "too long";
	const char *err = cell_parse_string(s, cmd);
	if (err)
		return err;
	if (!cmd[strspn(cmd, " \t\n")])
		return "empty command";
	/* the newline keeps a trailing # comment from eating the brace */
	int n = snprintf(p->shell + used, sizeof(p->shell) - used, "%s{ %s\n}",
					 used ? " | " : "", cmd);
	return n < 0 || (size_t)n >= sizeof(p->shell) - used ? "too long" : NULL;
}

static const char *cell_parse_pipe(const char **s, CellPlan *p, int depth) {
	const char *err;

	if (depth > 16)
		return "nested too deeply";
	if (!cell_accept(s, '('))
		return "usage: pipe(read, \"command\")";
	cell_skip_space(s);
	if (**s == '"') {
		p->source = CELL_FROM_COMMAND;
		err = cell_parse_stage(s, p);
	} else {
		err = cell_parse_source(s, p, depth);
	}
	while (!err && cell_accept(s, ',')) {
		if (p->target)
			err = "a target cell has to come last";
		else if (!cell_accept_number(s, &p->target))
			err = cell_parse_stage(s, p);
	}
	if (err)
		return err;
	return cell_accept(s, ')') ? NULL : "missing )";
}

static const char *cell_parse_plan(const char *s, CellPlan *p) {
	memset(p, 0, sizeof(*p));
	const char *err = cell_parse_source(&s, p, 0);
	cell_skip_space(&s);
	return err ? err : *s ? "unexpected text at the end" : NULL;
}

/* ---- completion ---- */

typedef struct {
	const char *text, *help;
} CellHint;

static const CellHint cell_commands[] = {
	{"capture", "save a screenshot to $HOME"},
	{"exit", "close this cell"},
	{"filter ", "toggle a color filter"},
	{"launch(\"", "start an application"},
	{"pipe(", "pipe text through commands"},
	{"read", "extract the text"},
	{"read(region)", "extract text of a region"},
	{"type ", "type <cell> \"text\""},
	{0},
};
static const CellHint cell_sources[] = {
	{"read", "text of this cell"},
	{"read(region)", "text of a region"},
	{"pipe(", "another pipe"},
	{0},
};
static const CellHint cell_filters[] = {
	{"monochrome", "black and white"},
	{"invert", "invert all colors"},
	{"red", "red channel only"},
	{"green", "green channel only"},
	{"blue", "blue channel only"},
	{0},
};

/* Finds what can be completed at the caret. Returns the fixed candidates, or
 * NULL; *programs is set when it is the name of a program instead. *start is
 * where the word to replace begins. */
static const CellHint *cell_complete(const char *in, size_t caret,
									 size_t *start, bool *programs) {
	const char *lead = in;
	bool quoted = false;
	size_t open = 0, arg = 0;

	*programs = false;
	cell_skip_space(&lead);
	*start = lead - in;
	if (*start > caret)
		*start = caret;
	bool pipe = !strncmp(lead, "pipe(", 5);
	bool launch = !strncmp(lead, "launch(", 7);

	if (pipe || launch) {
		for (size_t i = 0; i < caret; i++) {
			if (quoted && in[i] == '\\' && i + 1 < caret) {
				i++;
			} else if (in[i] == '"') {
				quoted = !quoted;
				open = i + 1;
			} else if (!quoted && (in[i] == '(' || in[i] == ',')) {
				/* read( takes no source */
				if (!(in[i] == '(' && i >= 4 && !strncmp(in + i - 4, "read", 4)))
					arg = i + 1;
			}
		}
		if (quoted) {
			*start = open;
			*programs = !memchr(in + open, ' ', caret - open);
			return NULL;
		}
		if (pipe && arg) {
			while (arg < caret && isspace((unsigned char)in[arg]))
				arg++;
			*start = arg;
			return cell_sources;
		}
	}
	if (!strncmp(lead, "filter ", 7) && caret >= *start + 7) {
		*start += 7;
		return cell_filters;
	}
	return cell_commands;
}
