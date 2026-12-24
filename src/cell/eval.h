/* Cell prompt text parsing. Free of compositor state so tests can use it. */
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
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

/* Parses `<cell> <text>`; text may be "quoted", with \n \t \" \\ escapes.
 * out must hold strlen(s) + 1 bytes. */
static const char *cell_parse_type(const char *s, long *cell, char *out) {
	static const char usage[] = "usage: type <cell> <text>";
	char *end;

	*cell = strtol(s, &end, 10);
	if (end == s || *cell < 1 || !isspace((unsigned char)*end))
		return usage;
	for (s = end; isspace((unsigned char)*s); s++)
		;
	if (!*s)
		return usage;
	if (*s != '"') {
		strcpy(out, s);
		return NULL;
	}
	for (s++; *s && *s != '"'; s++) {
		if (*s == '\\' && s[1] && strchr("nt\"\\", s[1])) {
			s++;
			*out++ = *s == 'n' ? '\n' : *s == 't' ? '\t' : *s;
		} else {
			*out++ = *s;
		}
	}
	*out = '\0';
	if (!*s)
		return "missing closing \"";
	for (s++; isspace((unsigned char)*s); s++)
		;
	return *s ? usage : NULL;
}
