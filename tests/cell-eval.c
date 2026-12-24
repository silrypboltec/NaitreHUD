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
	return 0;
}
