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

/* the tree in a readable form */
static void show(const CellNode *n, char *out) {
	static const char *const kinds[] = {"text", "stdin",  "read",	"sh",
										"calc", "send",	  "type",	"filter",
										"zoom",	  "launch", "capture", "recover", "exit"};
	out += strlen(out);
	out += sprintf(out, "%s%s", kinds[n->kind],
				   n->part == CELL_REGION	   ? ":region"
				   : n->part == CELL_SELECTION ? ":selection"
											   : "");
	if (n->clipboard)
		out += sprintf(out, ":clipboard");
	if (n->cell)
		out += sprintf(out, "#%ld", n->cell);
	if (n->text)
		out += sprintf(out, "<%s>", n->text);
	if (n->scale)
		out += sprintf(out, "<%g>", n->scale);
	if (n->value)
		out += sprintf(out, "'%s'", n->value);
	for (const CellNode *kid = n->kids; kid; kid = kid->next) {
		strcat(out, kid == n->kids ? "[" : " ");
		show(kid, out);
	}
	if (n->kids)
		strcat(out, "]");
}

static void tree(const char *in, const char *want) {
	const char *err;
	char out[1024] = "";
	CellNode *n = cell_parse(in, &err);
	if (n)
		show(n, out);
	if (!n || strcmp(out, want)) {
		fprintf(stderr, "%s\n got %s\nwant %s\n", in, n ? out : err, want);
		abort();
	}
	cell_node_free(n);
}

static void bad_command(const char *in) {
	const char *err = NULL;
	assert(!cell_parse(in, &err) && err);
}

/* the word being completed at the end of in, and its first candidate */
static bool completes(const char *in, const char *word, const char *first,
					  bool want_programs) {
	size_t start;
	bool programs;
	const CellHint *h = cell_complete(in, &start, &programs);
	return !strcmp(in + start, word) && programs == want_programs &&
		   (first ? h && !strcmp(h[0].text, first) : !h);
}

int main(void) {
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

	/* strings */
	tree("string(Hello how are you)", "text'Hello how are you'");
	tree("string( it's (really) \"ok\" )", "text' it's (really) \"ok\" '");
	tree("string(a\\)b\\nc\\\\)", "text'a)b\nc\\'");
	tree("\"a\\n\\\"b\\\" (\"", "text'a\n\"b\" ('");
	tree("string()", "text''");
	bad_command("string(open");
	bad_command("string(a) b");
	bad_command("\"open");
	bad_command("string");

	/* every command has the same form */
	tree("type(1, string(Hello))", "type#1[text'Hello']");
	tree("type(2, \"Hi \", stdin)", "type#2[text'Hi ' stdin]");
	tree("filter(invert)", "filter<invert>");
	tree("filter( \tred )", "filter<red>");
	tree("zoom(1.15)", "zoom<1.15>");
	tree("zoom( .5 )", "zoom<0.5>");
	tree("zoom(3.0)", "zoom<3>");
	tree("exit", "exit");
	tree("exit(2)", "exit#2");
	tree("capture", "capture:clipboard");
	tree("capture( region )", "capture:region:clipboard");
	tree("capture(1, full, save)", "capture#1");
	tree("capture( 2,region ,save )", "capture:region#2");
	tree("capture(1, full, clipboard)", "capture:clipboard#1");
	tree("capture(3, region, clipboard)", "capture:region:clipboard#3");
	bad_command("capture()");
	bad_command("capture(full)");
	bad_command("capture(region, save)");
	bad_command("capture(1)");
	bad_command("capture(1, full)");
	bad_command("capture(full, save)");
	bad_command("capture(0, full, save)");
	bad_command("capture(1, selection, save)");
	bad_command("capture(1, full, file)");
	bad_command("capture(1, full, save");
	bad_command("capture(1, full, save, save)");
	bad_command("type(1, capture(1, full, save))");
	tree("recover", "recover");
	tree("launch(\"firefox --private-window\")",
		 "launch[text'firefox --private-window']");
	tree("launch(!(brave))", "launch[text'brave']");
	bad_command("type 1 \"Hello\"");
	bad_command("type(1)");
	bad_command("type(0, string(x))");
	bad_command("type(1, 5)");
	bad_command("type(1, exit)");
	bad_command("filter invert");
	bad_command("zoom");
	bad_command("zoom()");
	bad_command("zoom(0.49)");
	bad_command("zoom(3.01)");
	bad_command("zoom(-1)");
	bad_command("zoom(nan)");
	bad_command("zoom(1,5)");
	bad_command("zoom(1");
	bad_command("exit(");
	bad_command("exit(0)");
	bad_command("exit()");
	bad_command("launch()");
	bad_command("1+1");
	bad_command("");
	bad_command("reader");

	/* shell commands without quotes */
	tree("!(ls ~)", "sh<{ ls ~\n}>");
	tree("pipe(1, !(grep -E \"[fF]ax\"))", "sh<{ grep -E \"[fF]ax\"\n}>[read#1]");
	tree("pipe(1, !(tr '[:lower:]' '[:upper:]'))",
		 "sh<{ tr '[:lower:]' '[:upper:]'\n}>[read#1]");
	tree("!(echo \"a)\" ')' \\) $(date))",
		 "sh<{ echo \"a)\" ')' \\) $(date)\n}>");
	bad_command("!(ls");
	bad_command("!( )");

	/* reading */
	tree("read", "read");
	tree("read(region)", "read:region");
	tree("read(selection)", "read:selection");
	tree("read( 3 )", "read#3");
	tree("read(1, selection)", "read:selection#1");
	bad_command("read(0)");
	bad_command("read(foo)");
	bad_command("read(region) x");

	/* chains */
	tree("pipe(read(region), \"figlet\")", "sh<{ figlet\n}>[read:region]");
	tree("pipe(\"ls\", !(sort))", "sh<{ ls\n} | { sort\n}>");
	tree("pipe(pipe(4, \"sort\"), \"uniq -c\", 2)",
		 "send#2[sh<{ uniq -c\n}>[sh<{ sort\n}>[read#4]]]");
	tree("type(2, pipe(read(1), !(grep -E \"SKILL\"), !(awk '{print $2}')))",
		 "type#2[sh<{ grep -E \"SKILL\"\n} | { awk '{print $2}'\n}>[read#1]]");
	bad_command("pipe");
	bad_command("pipe(read, \"\")");
	bad_command("pipe(read, \"a\"");
	bad_command("pipe(read, 2, \"a\")");
	bad_command("pipe(foo, \"a\")");
	bad_command("pipe(read, string(a))");
	char deep[401] = "";
	for (int i = 0; i < 80; i++)
		strcat(deep, "pipe(");
	bad_command(deep);

	/* calculations */
	tree("calc(1+1*(4*5))", "calc[text'1+1*(4*5)']");
	tree("calc(1e2*stdin)", "calc[text'1e2*' stdin]");
	const char *err;
	CellNode *n = cell_parse("calc(2 * stdin - 1)", &err);
	assert(cell_next(n)->kind == CELL_STDIN);
	cell_next(n)->value = strdup("1+2");
	assert(cell_next(n) == n);
	char *joined = cell_join(n);
	ok(joined, 5);
	free(joined);
	cell_node_free(n);
	bad_command("calc(1+1");
	bad_command("calc 1");
	bad_command("calc(foo)");

	assert(cell_wants_stdin("pipe(stdin, !(sort))"));
	assert(cell_wants_stdin("type(2, stdi, stdin"));
	assert(!cell_wants_stdin("string(stdin)"));
	assert(!cell_wants_stdin("!(cat stdin"));
	assert(!cell_wants_stdin("mystdin"));

	assert(completes("", "", "!(", false));
	assert(completes("  re", "re", "!(", false));
	assert(completes("filter(in", "in", "monochrome)", false));
	assert(completes("read(sel", "sel", "region)", false));
	assert(completes("capture(", "", "region)", false));
	assert(completes("capture(1, ", "", "full, ", false));
	assert(completes("capture(1, full, cl", "cl", "save)", false));
	assert(completes("capture(1, full, save)", "", NULL, false));
	assert(completes("pipe(re", "re", "read", false));
	assert(completes("pipe(read, ", "", "!(", false));
	assert(completes("pipe(read, \"fig", "fig", NULL, true));
	assert(completes("pipe(read(1), !(fig", "fig", NULL, true));
	assert(completes("pipe(read, \"figlet -f", "figlet -f", NULL, false));
	assert(completes("type(2, st", "st", "read", false));
	assert(completes("type(2", "2", NULL, false));
	assert(completes("type(2, string(pi", "pi", NULL, false));
	assert(completes("launch(\"bra", "bra", NULL, true));
	assert(completes("launch(string(bra", "bra", NULL, true));
	assert(completes("read(region)", "", NULL, false));
	assert(completes("calc(1+", "", NULL, false));
	assert(completes("calc(1+std", "std", "read", false));
	return 0;
}
