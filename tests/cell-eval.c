#undef NDEBUG
#include "../src/cell/eval.h"
#include <assert.h>

static void ok(const char *s, double want) {
	double v;
	assert(!cell_eval(s, &v));
	assert(fabs(v - want) < 1e-9);
}

static void bad(const char *s) {
	double v;
	assert(cell_eval(s, &v));
}

static CellPlan plan(const char *s) {
	CellPlan p;
	assert(!cell_parse_plan(s, &p));
	return p;
}

static void bad_plan(const char *s) {
	CellPlan p;
	assert(cell_parse_plan(s, &p));
}

/* the word being completed at the end of in, and its first candidate */
static bool completes(const char *in, const char *word, const char *first,
					  bool want_programs) {
	size_t start;
	bool programs;
	const CellHint *h = cell_complete(in, strlen(in), &start, &programs);
	return !strcmp(in + start, word) && programs == want_programs &&
		   (first ? h && !strcmp(h[0].text, first) : !h);
}

int main(void) {
	char out[128];
	long n;

	ok("12 + 13", 25);
	ok("1+1", 2);
	ok("12*15", 180);
	ok("100/20", 5);
	ok("(1*10)*(2.5*4)", 100);
	ok("2+3*4-1", 13);
	ok("10-3-2", 5);
	ok("-(2+3)*-2", 10);
	ok(" 7 % 4 ", 3);
	bad("");
	bad("1/0");
	bad("5%0");
	bad("(1+2");
	bad("1+");
	bad("1 2");
	bad("inf");
	bad("hello");

	assert(!cell_parse_type("2 \"Hello World\"", &n, out));
	assert(n == 2 && !strcmp(out, "Hello World"));
	assert(!cell_parse_type("13 plain text", &n, out));
	assert(n == 13 && !strcmp(out, "plain text"));
	assert(!cell_parse_type("1 \"a\\n\\\"b\\\"\\\\\"", &n, out));
	assert(!strcmp(out, "a\n\"b\"\\"));
	assert(cell_parse_type("", &n, out));
	assert(cell_parse_type("2", &n, out));
	assert(cell_parse_type("0 x", &n, out));
	assert(cell_parse_type("x y", &n, out));
	assert(cell_parse_type("2 \"open", &n, out));
	assert(cell_parse_type("2 \"a\" b", &n, out));

	assert(!cell_parse_launch("(\"firefox --private-window\")", out));
	assert(!strcmp(out, "firefox --private-window"));
	assert(cell_parse_launch(" brave", out));
	assert(cell_parse_launch("(\"\")", out));
	assert(cell_parse_launch("(\"a\"", out));

	assert(plan("read").source == CELL_FROM_READ);
	assert(plan("read(region)").source == CELL_FROM_REGION);
	assert(plan("read( 3 )").cell == 3);
	CellPlan p = plan("pipe(read(region), \"figlet\")");
	assert(p.source == CELL_FROM_REGION && !p.target);
	assert(!strcmp(p.shell, "{ figlet\n}"));
	p = plan("pipe(pipe(4, \"sort\"), \"uniq -c\", 2)");
	assert(p.source == CELL_FROM_CELL && p.cell == 4 && p.target == 2);
	assert(!strcmp(p.shell, "{ sort\n} | { uniq -c\n}"));
	assert(plan("pipe(\"ls\")").source == CELL_FROM_COMMAND);
	bad_plan("pipe");
	bad_plan("pipe(read, \"\")");
	bad_plan("pipe(read, \"a\"");
	bad_plan("pipe(read, 2, \"a\")");
	bad_plan("pipe(foo, \"a\")");
	bad_plan("read(0)");
	bad_plan("read(region) x");
	bad_plan("reader");

	assert(completes("", "", "capture", false));
	assert(completes("  re", "re", "capture", false));
	assert(completes("filter in", "in", "monochrome", false));
	assert(completes("pipe(re", "re", "read", false));
	assert(completes("pipe(read, \"fig", "fig", NULL, true));
	assert(completes("pipe(read, \"figlet -f", "figlet -f", NULL, false));
	assert(completes("launch(\"bra", "bra", NULL, true));
	return 0;
}
