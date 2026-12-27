/* config.AKUTEN has to give the same Config as config.conf, and to have a name
 * for everything in it. Argument: the source directory. */
#define main naitre_main
#include "../src/naitre.c"
#undef main
#undef NDEBUG
#include <assert.h>

/* only there in a build with sanitizers */
void __lsan_disable(void) __attribute__((weak));
void __lsan_enable(void) __attribute__((weak));

static char dir[] = "/tmp/akuten-test-XXXXXX";
static int32_t failed;

#define CHECK(cond, ...)                                                       \
	do {                                                                       \
		if (!(cond)) {                                                         \
			printf("FAILED line %d: ", __LINE__);                              \
			printf(__VA_ARGS__);                                               \
			putchar('\n');                                                     \
			failed++;                                                          \
		}                                                                      \
	} while (0)

static char *path_of(const char *name) {
	static char path[256];
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	return path;
}

static void put(const char *name, const char *text) {
	FILE *f = fopen(path_of(name), "w");
	assert(f && fputs(text, f) >= 0);
	fclose(f);
}

static char *slurp(const char *path) {
	FILE *f = fopen(path, "r");
	assert(f);
	char *s = calloc(1, 1 << 20);
	assert(fread(s, 1, (1 << 20) - 1, f) > 0);
	fclose(f);
	return s;
}

/* The values of preset.h, which override_config overwrites, stay the same
 * between two parses this way */
static void begin(Config *c) {
	set_value_default();
	*c = config;
	strcpy(c->keymode, "default");
}

static void akuten(Config *c, const char *text) {
	put("t.AKUTEN", text);
	begin(c);
	assert(akuten_parse_file(c, path_of("t.AKUTEN")));
}

static void classic(Config *c, const char *text) {
	put("t.conf", text);
	begin(c);
	parse_config_file(c, path_of("t.conf"));
}

static bool same_str(const char *a, const char *b) {
	return a == b || (a && b && strcmp(a, b) == 0);
}

static bool same_action(FuncType f, const Arg *a, FuncType g, const Arg *b) {
	/* "run" goes through the shell, "bind=...,spawn" does not */
	f = f == spawn ? spawn_shell : f;
	g = g == spawn ? spawn_shell : g;
	return f == g && a->i == b->i && a->i2 == b->i2 && a->f == b->f &&
		   a->ui == b->ui && a->ui2 == b->ui2 && same_str(a->v, b->v) &&
		   same_str(a->v2, b->v2) && same_str(a->v3, b->v3);
}

static bool same_key(const KeyBinding *a, const KeyBinding *b) {
	return a->mod == b->mod &&
		   xkb_keysym_to_lower(a->keysymcode.keysym) ==
			   xkb_keysym_to_lower(b->keysymcode.keysym) &&
		   a->isreleaseapply == b->isreleaseapply &&
		   a->islockapply == b->islockapply &&
		   a->ispassapply == b->ispassapply &&
		   a->iscommonmode == b->iscommonmode &&
		   a->isdefaultmode == b->isdefaultmode &&
		   strcmp(a->mode, b->mode) == 0 &&
		   same_action(a->func, &a->arg, b->func, &b->arg);
}

/* Every name config.conf knows has to be in one of the tables */
static void test_names(const char *source) {
	static const char *syntax[] = {
		"keymode", "tagrule", "devicerule", "layerrule", "windowrule",
		"monitorrule", "env", "exec", "exec-once", "mousebind", "axisbind",
		"switchbind", "gesturebind", "source", "id", "name", "layer_name",
		"isprivate" /* the same as shield_when_capture */};
	static const struct {
		const AkutenName *names;
		size_t count;
	} tables[] = {
		{akuten_options, LENGTH(akuten_options)},
		{akuten_window_matches, LENGTH(akuten_window_matches)},
		{akuten_window_rules, LENGTH(akuten_window_rules)},
		{akuten_layer_rules, LENGTH(akuten_layer_rules)},
		{akuten_workspace_rules, LENGTH(akuten_workspace_rules)},
		{akuten_device_rules, LENGTH(akuten_device_rules)},
	};
	char *text = slurp(source);
	int32_t found = 0;

	for (char *s = text; (s = strstr(s, "cmp(")); s++) {
		char name[64];
		bool action = sscanf(s, "cmp(func_name, \"%63[^\"]\"", name) == 1;
		if (!action && sscanf(s, "cmp(key, \"%63[^\"]\"", name) != 1)
			continue;
		bool known = false;
		found++;
		for (size_t i = 0; action && i < LENGTH(akuten_actions); i++)
			known |= strcmp(akuten_actions[i].classic, name) == 0;
		for (size_t i = 0; !action && i < LENGTH(syntax); i++)
			known |= strcmp(syntax[i], name) == 0;
		for (size_t t = 0; !action && t < LENGTH(tables); t++)
			for (size_t i = 0; i < tables[t].count; i++)
				known |= strcmp(tables[t].names[i].classic, name) == 0;
		CHECK(known, "%s %s of config.conf is missing in akuten.h",
			  action ? "action" : "option", name);
	}
	assert(found > 250);
	free(text);

	/* and the other way round: names in the tables have to exist */
	for (size_t i = 0; i < LENGTH(akuten_actions); i++) {
		Arg arg = {0};
		CHECK(parse_func_name((char *)akuten_actions[i].classic, &arg, "1", "1",
							  "1", "1", "1"),
			  "no action %s", akuten_actions[i].classic);
	}
	for (size_t t = 0; t < LENGTH(tables); t++)
		for (size_t i = 0; i < tables[t].count; i++)
			for (size_t j = 0; j < i; j++)
				CHECK(strcmp(tables[t].names[i].name, tables[t].names[j].name),
					  "%s is there twice", tables[t].names[i].name);
}

/* Every option, with a value of its type */
static void test_options(void) {
	for (size_t i = 0; i < LENGTH(akuten_options); i++) {
		const AkutenName *o = &akuten_options[i];
		const char *in = "1", *out = "1";
		char text[256];
		Config a, b;

		if (strchr(o->type, '=')) {
			const char *last = strrchr(o->type, '|') + 1;
			in = strndup(last, strcspn(last, "="));
			out = strchr(last, '=') + 1;
		} else if (*o->type == 'b') {
			in = "on";
		} else if (*o->type == '!') {
			in = "off";
		} else if (*o->type == 'f') {
			in = out = "0.25";
		} else if (*o->type == 'i') {
			in = out = "7";
		} else if (*o->type == 'c') {
			in = "#12ab34";
			out = "0x12ab34ff";
		} else if (*o->type == 'F' || *o->type == '4') {
			in = "0.1, 0.2, 0.3, 0.4";
			out = "0.1,0.2,0.3,0.4";
		} else {
			in = out = "tile,grid";
		}
		bool list = *o->type == 'F' || *o->type == '4';
		snprintf(text, sizeof(text), "text !:%s%s=%s%s:! text\n",
				 list ? "." : "=", o->name, in, list ? "." : "=");
		akuten(&a, text);
		CHECK(akuten_errors == 0, "%s", text);
		snprintf(text, sizeof(text), "%s=%s\n", o->classic, out);
		classic(&b, text);

		/* what is behind a pointer first, then the rest */
		CHECK(same_str(a.cursor_theme, b.cursor_theme), "%s", o->name);
		CHECK(a.scroller_proportion_preset_count ==
					  b.scroller_proportion_preset_count &&
				  (!a.scroller_proportion_preset_count ||
				   memcmp(a.scroller_proportion_preset,
						  b.scroller_proportion_preset,
						  a.scroller_proportion_preset_count *
							  sizeof(float)) == 0),
			  "%s", o->name);
		for (int32_t j = 0; j < a.circle_layout_count; j++)
			CHECK(same_str(a.circle_layout[j], b.circle_layout[j]), "%s",
				  o->name);
		a.cursor_theme = b.cursor_theme;
		a.scroller_proportion_preset = b.scroller_proportion_preset;
		a.circle_layout = b.circle_layout;
		CHECK(memcmp(&a, &b, sizeof(a)) == 0, "%s differs from %s", o->name,
			  o->classic);
	}
}

static void test_actions(void) {
	static const char *pairs[][2] = {
		{"run a, b | c", NULL}, /* longer than config.conf can have it */
		{"spawn foot -e x", "spawn,foot -e x"},
		{"run on empty 3 foot -e x", "spawn_on_empty,foot -e x,3"},
		{"close", "killclient"},
		{"focus left", "focusdir,left"},
		{"focus next", "focusstack,next"},
		{"focus previous", "focusstack,prev"},
		{"focus last", "focuslast"},
		{"focus monitor right", "focusmon,right"},
		{"focus monitor DP-1", "focusmon,DP-1"},
		{"swap up", "exchange_client,up"},
		{"swap previous", "exchange_stack_client,prev"},
		{"move down", "smartmovewin,down"},
		{"move by 10 -5", "movewin,+10,-5"},
		{"move to 10 +5", "movewin,10,+5"},
		{"resize by -10 5", "resizewin,-10,+5"},
		{"resize to 800 600", "resizewin,800,600"},
		{"toggle scratchpad app foot \"my title\" foot -a x",
		 "toggle_named_scratchpad,foot,my title,foot -a x"},
		{"workspace 3", "view,3"},
		{"workspace 1|3 synced", "view,1|3,1"},
		{"workspace all", "view,0"},
		{"workspace left", "viewtoleft"},
		{"workspace right occupied synced", "viewtoright_have_client,1"},
		{"workspace on monitor 2 DP-1", "viewcrossmon,2,DP-1"},
		{"move to workspace 4 synced", "tag,4,1"},
		{"move to workspace left", "tagtoleft"},
		{"move to workspace on monitor 2 DP-1", "tagcrossmon,2,DP-1"},
		{"move to monitor left keep", "tagmon,left,1"},
		{"send to workspace 5", "tagsilent,5"},
		{"toggle workspace 5", "toggleview,5"},
		{"toggle window on workspace 5", "toggletag,5"},
		{"combine workspace 5", "comboview,5"},
		{"layout grid", "setlayout,grid"},
		{"layout next", "switch_layout"},
		{"master count 1", "incnmaster,+1"},
		{"master size -0.05", "setmfact,-0.05"},
		{"column width 0.5", "set_proportion,0.5"},
		{"column width next", "switch_proportion_preset"},
		{"unstack right", "scroller_unstack,right"},
		{"gaps -2", "incgaps,-2"},
		{"toggle overview always", "toggleoverview,1"},
		{"canvas zoom", "infinite_zoom"},
		{"canvas zoom -1", "infinite_zoom,-1"},
		{"canvas zoom reset", "infinite_zoom_reset"},
		{"drag resize", "moveresize,curresize"},
		{"monitor off eDP-1", "disable_monitor,eDP-1"},
		{"set border.width 3", "setoption,borderpx,3"},
		{"set touchpad.enable off", "setoption,disable_trackpad,1"},
		{"set color.focused #112233", "setoption,focuscolor,0x112233ff"},
		{"set animation.curve.open 0.1,0.2,0.3,0.4",
		 "setoption,animation_curve_open,0.1,0.2,0.3,0.4"},
		{"mode resize", "setkeymode,resize"},
		{"vt 3", "chvt,3"},
	};
	Config a, b;
	char text[512];

	for (size_t i = 0; i < LENGTH(pairs); i++) {
		snprintf(text, sizeof(text), "!:< t:keys\n Super + x -> %s\n>:!\n",
				 pairs[i][0]);
		akuten(&a, text);
		CHECK(akuten_errors == 0 && a.key_bindings_count == 1, "%s", text);
		if (!pairs[i][1]) {
			CHECK(same_str(a.key_bindings[0].arg.v, "a, b | c"), "%s", text);
			continue;
		}
		snprintf(text, sizeof(text), "bind=SUPER,x,%s\n", pairs[i][1]);
		classic(&b, text);
		/* the value of setoption gets ",0" appended for missing arguments */
		if (b.key_bindings_count == 1 && b.key_bindings[0].func == setoption) {
			char *v = a.key_bindings[0].arg.v2, *w = b.key_bindings[0].arg.v2;
			CHECK(strncmp(v, w, strlen(v)) == 0, "%s", text);
			w[strlen(v)] = '\0';
		}
		CHECK(b.key_bindings_count == 1 &&
				  same_key(a.key_bindings, b.key_bindings),
			  "%s is not %s", pairs[i][0], pairs[i][1]);
	}
}

static void test_bindings(void) {
	Config a, b;

	begin(&a);
	parse_option(&a, "accel_profile", (char[]){"flat,0,0,0"});
	CHECK(a.accel_profile == 1, "setoption,accel_profile,flat");

	akuten(&a, "!:=term=foot=:!\n"
			   "!:< a:keys\n"
			   "  ;; comment\n"
			   "\n"
			   "  Alt + Return          -> run $term -e $SHELL ${term}x\n"
			   "  XF86AudioMute (locked, release) -> close\n"
			   "  super+SHIFT+Q -> close\n"
			   "  Ctrl + code:24 (passthrough) -> close\n"
			   "  Hyper + space (symbol) -> close\n"
			   "  Alt + F1..3 -> workspace 4..6\n"
			   ">:!\n"
			   "!:< b:keys.resize\n Escape -> mode default\n>:!\n"
			   "!:< c:keys.common\n x -> quit\n>:!\n"
			   "!:< d:mouse\n Alt + Left + Side -> canvas pan\n"
			   " Middle -> close\n>:!\n"
			   "!:< e:scroll\n Super + Down -> close\n>:!\n"
			   "!:< f:swipe\n Super + 3 fingers left -> close\n>:!\n"
			   "!:< g:lid\n close -> run lock\n open -> reload\n>:!\n"
			   "!:< h:startup\n one $term, two\n three\n>:!\n"
			   "!:< i:reload\n four\n>:!\n"
			   "!:=env.A_B=1,2=:!\n");
	CHECK(akuten_errors == 0, "%d errors", akuten_errors);
	classic(&b, "bind=Alt,Return,spawn,foot -e $SHELL footx\n"
				"bindlr=NONE,XF86AudioMute,killclient\n"
				"bind=SUPER+SHIFT,q,killclient\n"
				"bindp=CTRL,code:24,killclient\n"
				"binds=HYPER,space,killclient\n"
				"bind=Alt,F1,view,4\nbind=Alt,F2,view,5\nbind=Alt,F3,view,6\n"
				"keymode=resize\nbind=NONE,Escape,setkeymode,default\n"
				"keymode=common\nbind=NONE,x,quit\n"
				"mousebind=Alt,btn_left+btn_side,infinite_pan\n"
				"mousebind=NONE,btn_middle,killclient\n"
				"axisbind=SUPER,DOWN,killclient\n"
				"gesturebind=SUPER,left,3,killclient\n"
				"switchbind=fold,spawn,lock\nswitchbind=unfold,reload_config,0\n"
				"exec-once=one foot, two\nexec-once=three\nexec=four\n"
				"env=A_B,1,2\n");
	CHECK(a.key_bindings_count == 10 && b.key_bindings_count == 10, "%d keys",
		  a.key_bindings_count);
	for (int32_t i = 0; i < 10; i++) {
		CHECK(same_key(&a.key_bindings[i], &b.key_bindings[i]), "key %d", i);
		CHECK(memcmp(&a.key_bindings[i].keysymcode,
					 &b.key_bindings[i].keysymcode, sizeof(KeySymCode)) == 0,
			  "key code %d", i);
	}
	CHECK(a.mouse_bindings_count == 2 && b.mouse_bindings_count == 2, "mouse");
	for (int32_t i = 0; i < 2; i++)
		CHECK(a.mouse_bindings[i].button == b.mouse_bindings[i].button &&
				  a.mouse_bindings[i].button2 == b.mouse_bindings[i].button2 &&
				  a.mouse_bindings[i].mod == b.mouse_bindings[i].mod &&
				  a.mouse_bindings[i].func == b.mouse_bindings[i].func,
			  "mouse %d", i);
	CHECK(a.axis_bindings_count == 1 && a.axis_bindings[0].dir == DOWN &&
			  a.axis_bindings[0].mod == b.axis_bindings[0].mod,
		  "scroll");
	CHECK(a.gesture_bindings_count == 1 && b.gesture_bindings_count == 1 &&
			  memcmp(a.gesture_bindings, b.gesture_bindings,
					 offsetof(GestureBinding, func)) == 0,
		  "swipe");
	CHECK(a.switch_bindings_count == 2 && b.switch_bindings_count == 2, "lid");
	for (int32_t i = 0; i < 2; i++)
		CHECK(a.switch_bindings[i].fold == b.switch_bindings[i].fold &&
				  same_action(a.switch_bindings[i].func, &a.switch_bindings[i].arg,
							  b.switch_bindings[i].func,
							  &b.switch_bindings[i].arg),
			  "lid %d", i);
	CHECK(a.exec_once_count == 2 && a.exec_count == 1 &&
			  same_str(a.exec_once[0], b.exec_once[0]) &&
			  same_str(a.exec_once[1], b.exec_once[1]) &&
			  same_str(a.exec[0], b.exec[0]),
		  "commands");
	CHECK(a.env_count == 1 && same_str(a.env[0]->type, b.env[0]->type) &&
			  same_str(a.env[0]->value, b.env[0]->value),
		  "env");
}

/* The list for the action keymap: only what works, in the words of the user */
static void test_keymap(void) {
	Config a;

	put("part.conf", "bind=SUPER+SHIFT,q,killclient\nbindr=NONE,F1,spawn,a -b, c\n"
					 "bind=Alt,x,nonsense\nkeymode=resize\n"
					 "bind=NONE,h,resizewin,-10,+0\n"
					 "mousebind=Alt,btn_left+btn_right,infinite_pan\n"
					 "gesturebind=SUPER,left,3,killclient\n");
	akuten(&a, "!:.include=./part.conf.:!\n!:=term=foot=:!\n"
			   "!:< apps:keys\n Alt + Return -> run $term\n"
			   " Alt + 1..9 -> workspace 1..9\n Alt + y -> nonsense\n>:!\n"
			   "!:< apps.more:keys\n Alt + z -> close\n>:!\n"
			   "!:< m:keys.resize\n h (release) -> close\n>:!\n"
			   "!:< r:windows\n app=x -> float\n>:!\n"
			   "!:< w:scroll\n Alt + Up -> canvas zoom\n>:!\n");
	char *text = cell_keymap_text(a.bind_list);
	const char *want = "keys\n"
					   "  SUPER + SHIFT + q         killclient\n"
					   "  F1 (release)              spawn a -b, c\n\n"
					   "keys (mode resize)\n"
					   "  h                         resizewin -10,+0\n\n"
					   "mouse\n"
					   "  Alt + btn_left+btn_right  infinite_pan\n\n"
					   "swipe\n"
					   "  SUPER + 3 fingers left    killclient\n\n"
					   "apps\n"
					   "  Alt + Return              run foot\n"
					   "  Alt + 1..9                workspace 1..9\n\n"
					   "apps.more\n"
					   "  Alt + z                   close\n\n"
					   "m (mode resize)\n"
					   "  h (release)               close\n\n"
					   "w (scroll)\n"
					   "  Alt + Up                  canvas zoom";
	CHECK(same_str(text, want), "keymap:\n%s", text);
	free(text);
	text = cell_keymap_text(NULL);
	CHECK(same_str(text, "no key bindings"), "empty keymap: %s", text);
	free(text);
}

static bool same_window_rule(ConfigWinRule a, ConfigWinRule b) {
	bool same = same_str(a.id, b.id) && same_str(a.title, b.title) &&
				same_str(a.monitor, b.monitor) &&
				same_str(a.animation_type_open, b.animation_type_open) &&
				same_str(a.animation_type_close, b.animation_type_close);
	a.id = b.id, a.title = b.title, a.monitor = b.monitor;
	a.animation_type_open = b.animation_type_open;
	a.animation_type_close = b.animation_type_close;
	return same && memcmp(&a, &b, sizeof(a)) == 0;
}

static void test_rules(void) {
	Config a, b;

	akuten(&a,
		   "!:< a:windows\n"
		   " app=mpv, title=^a=b$ -> float, border=off, x=-10, width=800,"
		   " opacity.focused=0.9, workspace=3, monitor=DP-1, private,"
		   " global.key=Ctrl + Alt + o, open=zoom\n>:!\n"
		   "!:< b:layers\n rofi.* -> open=zoom, blur=off, shadow\n>:!\n"
		   "!:< c:workspaces\n 1..2 -> layout=grid, border=off\n"
		   " 9 -> layout=infinite, monitor=DP-1, always.shown\n>:!\n"
		   "!:< d:devices\n TPPS/2 IBM -> accel=flat, speed=-0.5\n>:!\n"
		   "!:< e:monitors\n"
		   " eDP-1 -> size=1920x1080@59.9, x=10, y=-20, scale=1.25,"
		   " transform=flipped-90, layout=tile, master.size=0.6,"
		   " master.count=2\n"
		   " DP-1 -> scale=2\n>:!\n"
		   "!:=master.size=0.7=:!\n");
	CHECK(akuten_errors == 0, "%d errors", akuten_errors);
	classic(&b,
			"windowrule=appid:mpv,title:^a=b$,isfloating:1,isnoborder:1,"
			"offsetx:-10,width:800,focused_opacity:0.9,tags:3,monitor:DP-1,"
			"isprivate:1,globalkeybinding:ctrl+alt-o,animation_type_open:zoom\n"
			"monitorrule=eDP-1,0.6,2,tile,5,1.25,10,-20,1920,1080,59.9\n"
			"tagrule=id:1,layout_name:grid,no_render_border:1\n");
	CHECK(a.window_rules_count == 1 &&
			  same_window_rule(a.window_rules[0], b.window_rules[0]),
		  "window");
	CHECK(a.layer_rules_count == 1 && a.layer_rules[0].noblur == 1 &&
			  a.layer_rules[0].noshadow == 0 &&
			  same_str(a.layer_rules[0].layer_name, "rofi.*"),
		  "layer");
	CHECK(a.tag_rules_count == 3 && a.tag_rules[1].id == 2 &&
			  a.tag_rules[1].no_render_border == 1 &&
			  same_str(a.tag_rules[1].layout_name, "grid") &&
			  a.tag_rules[2].no_hide == 1 &&
			  same_str(a.tag_rules[2].monitor_name, "DP-1"),
		  "workspaces");
	CHECK(a.device_rules_count == 1 && a.device_rules[0].accel_profile == 1 &&
			  a.device_rules[0].accel_speed == -0.5,
		  "device");
	ConfigMonitorRule m = a.monitor_rules[0], n = b.monitor_rules[0];
	CHECK(same_str(m.name, n.name) && same_str(m.layout, n.layout), "monitor");
	m.name = n.name, m.layout = n.layout;
	CHECK(memcmp(&m, &n, sizeof(m)) == 0, "monitor");
	CHECK(a.monitor_rules_count == 2 && a.monitor_rules[1].scale == 2 &&
			  a.monitor_rules[1].width == 0 && a.monitor_rules[1].mfact == 0.7f,
		  "monitor defaults");
}

static void test_text(void) {
	Config a;

	akuten(&a, "# Heading !:=border.width=5=:!\n"
			   "It is !:=border.width=:! and `!:=border.width=6=:!`.\n"
			   ";; !:=border.width=7=:!\n"
			   "```\n!:=border.width=8=:!\n```\r\n"
			   "!:=a=$b=:! !:=b=2$c=:!\r\n!:=c=1=:!\n"
			   "!:=gaps.inner.vertical=$a=:!\n"
			   "!:=x=0.5=:! !:.scroller.presets=x, 1.:!\n"
			   "!:=loop=$loop=:!\n!:=snap.distance=1=:!!:=snap.distance=2=:!");
	CHECK(akuten_errors == 0 && a.borderpx == 5 && a.gappiv == 21 &&
			  a.scroller_proportion_preset_count == 2 &&
			  a.scroller_proportion_preset[0] == 0.5f && a.snap_distance == 2,
		  "text: %d errors, border %d, gaps %d", akuten_errors, a.borderpx,
		  a.gappiv);

	put("part.AKUTEN", "!:=gaps.inner.vertical=9=:!\n!:=mine=4=:!\n");
	put("part.conf", "gappih=8\nborderpx=1\n");
	akuten(&a, "!:.include=part.AKUTEN, ./part.conf.:!\n"
			   "!:=border.width=$mine=:!\n");
	CHECK(akuten_errors == 0 && a.gappiv == 9 && a.gappih == 8 &&
			  a.borderpx == 4,
		  "include");
	akuten(&a, "!:=include=t.AKUTEN=:!\n!:=border.width=3=:!\n");
	CHECK(akuten_errors > 0 && a.borderpx == 3, "a file including itself");
}

/* Each of these is one mistake, and must not change or crash anything */
/* What the shell prints for a command of the config */
static const char *output_of(const char *command) {
	static char out[256];
	FILE *p = popen(command, "r");
	assert(p);
	out[fread(out, 1, sizeof(out) - 1, p)] = '\0';
	pclose(p);
	return out;
}

/* Functions and references, as the akuten program has them */
static void test_functions(void) {
	Config a;

	akuten(&a, "!:=who=it's me=:! !:=hello=hi $who=:! !:=one=1=:!\n"
			   "!:.all=one, who, 3.:! !:.scroller.presets=0.5.:!\n"
			   "!:< vars:sh\n"
			   "  # -> 1..9 is only text here, !:=who=:! too\n"
			   "  if [ -n \"$hello\" ]; then\n"
			   "    echo \"$hello,${all[0]}${all[1]}${#all[@]}\"\n"
			   "  fi\n>:!\n"
			   "!:< py:python\nimport os\n"
			   "print(os.environ['all'].split('\\n'))\n>:!\n"
			   "!:< other:cat\nas it is\n>:!\n"
			   "!:< r:reload\n!:=vars=:!\n$py\n${other}\n"
			   "echo !:=who=:! | tr -d \\'\necho '!:=all=:!'\n>:!\n"
			   "!:< k:keys\nAlt + 1..2 -> run !:=vars=:!\n"
			   "Alt + x -> run on empty 3 $vars\n>:!\n");
	CHECK(akuten_errors == 0 && a.exec_count == 5 &&
			  a.key_bindings_count == 3,
		  "functions: %d errors", akuten_errors);
	const char *vars = "hi it's me,1it's me3\n";
	CHECK(strcmp(output_of(a.exec[0]), vars) == 0, "sh");
	CHECK(strcmp(output_of(a.exec[1]), "['1', \"it's me\", '3']\n") == 0,
		  "python");
	CHECK(strcmp(a.exec[3], "echo it's me | tr -d \\'") == 0, "reference");
	CHECK(strcmp(a.exec[4], "echo '1, it's me, 3'") == 0, "list");
	for (int32_t i = 0; i < 3; i++)
		CHECK(strcmp(output_of(a.key_bindings[i].arg.v), vars) == 0, "key %d",
			  i);
	CHECK(strstr(a.bind_list, "Alt + 1..2\trun !:=vars=:!\n"), "keymap: %s",
		  a.bind_list);

	/* a function that looks for a program must not find itself */
	akuten(&a, "!:< find:sh\n pgrep -f akuten_find_me || echo none\n>:!\n"
			   "!:< r:reload\n!:=find=:!\n>:!\n");
	CHECK(strcmp(output_of(a.exec[0]), "none\n") == 0, "found itself");

	/* the output as a value. The later definition counts, and a function runs
	 * once, even if something it started keeps running */
	put("count", "");
	char text[1024];
	snprintf(text, sizeof(text),
			 "!:=border.width=$n=:! !:=border.radius=$n=:!\n"
			 "!:< n:sh\n echo 5\n>:!\n"
			 "!:< n:sh\n echo x >> %s\n sleep 5 &\n echo 7\n>:!\n"
			 "!:< k:keys\nAlt + a -> set border.width $n\n"
			 "Alt + b -> run echo a$n\n>:!\n",
			 path_of("count"));
	akuten(&a, text);
	CHECK(akuten_errors == 0 && a.borderpx == 7 && a.border_radius == 7,
		  "output: %d errors, %d", akuten_errors, a.borderpx);
	CHECK(strcmp(slurp(path_of("count")), "x\n") == 0, "ran more than once");
	CHECK(a.key_bindings_count == 2 &&
			  strcmp(a.key_bindings[1].arg.v, "echo a7") == 0,
		  "output in a command");

	/* failing, too slow, unknown: the line is skipped, with one message */
	int32_t before = config.borderpx;
	akuten(&a, "!:=border.width=$bad=:! !:=border.radius=$slow=:!\n"
			   "!:< bad:sh\n echo 9\n exit 1\n>:!\n"
			   "!:< slow:sh\n echo 9\n sleep 60\n>:!\n"
			   "!:< r:reload\necho !:=nothing=:!\necho $bad\n>:!\n"
			   "!:< k:keys\nAlt + a -> run echo $bad\n>:!\n"
			   "!:< u:no_such_program\nx\n>:!\n");
	CHECK(akuten_errors == 6 && a.borderpx == before && a.exec_count == 0 &&
			  a.key_bindings_count == 0,
		  "failures: %d errors", akuten_errors);
}

static void test_mistakes(void) {
	static const char *texts[] = {
		"!:=border.width=two=:!", "!:=border.width==:!", "!:=border.with=2=:!",
		"!:=borderpx=2=:!", "!:=border.width=2", "!:.scroller.presets=1=:!",
		"!:.scroller.presets=a,b.:!", "!:.animation.curve.open=1,2,3.:!",
		"!:=blur.enable=maybe=:!", "!:=pointer.accel=fast=:!",
		"!:=color.border=red=:!", "!:=color.border=#123=:!", "!:=1a=2=:!",
		"!:=include=/nonexistent.AKUTEN=:!", "!:< a:keys\nx -> close",
		"!:< a:kyes\necho\n>:!", "!:< :keys\n>:!", "!:< a:keys.\n x -> close\n>:!",
		"!:< a:keys\n x close\n>:!", "!:< a:keys\n x ->\n>:!",
		"!:< a:keys\n -> close\n>:!", "!:< a:keys\n Alt + -> close\n>:!",
		"!:< a:keys\n Alt -> close\n>:!", "!:< a:keys\n a + b -> close\n>:!",
		"!:< a:keys\n Alt + nokey -> close\n>:!",
		"!:< a:keys\n code:x -> close\n>:!",
		"!:< a:keys\n x (often) -> close\n>:!", "!:< a:keys\n x -> clos\n>:!",
		"!:< a:keys\n x -> closed\n>:!", "!:< a:keys\n x -> close it\n>:!",
		"!:< a:keys\n x -> focus\n>:!", "!:< a:keys\n x -> focus lefft\n>:!",
		"!:< a:keys\n x -> run\n>:!", "!:< a:keys\n x -> workspace 10\n>:!",
		"!:< a:keys\n x -> workspace 1|\n>:!", "!:< a:keys\n x -> move by 1\n>:!",
		"!:< a:keys\n x -> layout tiles\n>:!",
		"!:< a:keys\n x -> set border.with 1\n>:!",
		"!:< a:keys\n x -> set border.width a\n>:!",
		"!:< a:keys\n 1..3 -> workspace 1..4\n>:!",
		"!:< a:keys\n 3..1 -> workspace 3..1\n>:!",
		"!:< a:mouse\n Wheel -> close\n>:!", "!:< a:mouse\n Alt -> close\n>:!",
		"!:< a:mouse\n Left + Right + Side -> close\n>:!",
		"!:< a:scroll\n Alt -> close\n>:!", "!:< a:swipe\n Left -> close\n>:!",
		"!:< a:swipe\n 3 fingers -> close\n>:!", "!:< a:lid\n shut -> close\n>:!",
		"!:< a:windows\n mpv -> float\n>:!",
		"!:< a:windows\n app=x -> floaty\n>:!",
		"!:< a:windows\n app=x -> width\n>:!",
		"!:< a:windows\n app=x -> workspace=0\n>:!",
		"!:< a:windows\n app=x -> global.key=o\n>:!",
		"!:< a:windows\n app=x -> global.key=Alt + F1\n>:!",
		"!:< a:layers\n a, b -> blur=off\n>:!",
		"!:< a:workspaces\n 10 -> layout=tile\n>:!",
		"!:< a:workspaces\n 1 -> layout=tiles\n>:!",
		"!:< a:monitors\n DP-1 -> size=1920x1080\n>:!",
		"!:< a:monitors\n DP-1 -> scale=0\n>:!",
		"!:< a:monitors\n DP-1 -> layout\n>:!",
	};
	Config a, b;

	for (size_t i = 0; i < LENGTH(texts); i++) {
		begin(&b);
		akuten(&a, texts[i]);
		CHECK(akuten_errors == 1, "%d errors for: %s", akuten_errors, texts[i]);
		CHECK(memcmp(&a, &b, sizeof(a)) == 0, "changed by: %s", texts[i]);
	}
	akuten(&a, "!:< a:keys\n x -> close\n>:!\n!:< a:keys\n y -> quit\n>:!\n");
	CHECK(akuten_errors == 1 && a.key_bindings_count == 1 &&
			  a.key_bindings[0].func == quit,
		  "a later block replaces an earlier one");
}

/* The two files that come with NaitreHUD */
static void test_examples(const char *source_dir) {
	Config a, b;
	char path[1024];

	begin(&a);
	snprintf(path, sizeof(path), "%s/config.AKUTEN", source_dir);
	assert(akuten_parse_file(&a, path));
	CHECK(akuten_errors == 0, "%d errors in config.AKUTEN", akuten_errors);
	begin(&b);
	snprintf(path, sizeof(path), "%s/config.conf", source_dir);
	parse_config_file(&b, path);

	for (int32_t i = 0; i < b.key_bindings_count; i++) {
		const KeyBinding *k = &b.key_bindings[i];
		bool found = k->keysymcode.keysym == XKB_KEY_NoSymbol;
		for (int32_t j = 0; !found && j < a.key_bindings_count; j++)
			found = same_key(&a.key_bindings[j], k);
		CHECK(found, "config.AKUTEN lacks key binding %d of config.conf", i);
	}
	CHECK(a.mouse_bindings_count == b.mouse_bindings_count, "mouse");
	CHECK(a.axis_bindings_count == b.axis_bindings_count, "scroll");
	CHECK(a.env_count == b.env_count, "env");
	CHECK(a.tag_rules_count == b.tag_rules_count, "workspaces");
	CHECK(a.window_rules_count == b.window_rules_count, "windows");
	CHECK(a.exec_count == b.exec_count, "reload");
	CHECK(a.exec_once_count == b.exec_once_count, "startup");
	for (int32_t i = 0; i < a.exec_once_count && i < b.exec_once_count; i++)
		CHECK(same_str(a.exec_once[i], b.exec_once[i]), "startup %d", i);

	/* the options: both through the clamping into the globals of preset.h */
	Config *both[] = {&a, &b};
	for (size_t i = 0; i < 2; i++) {
		Config *c = both[i];
		c->exec = c->exec_once = NULL;
		c->tag_rules = NULL, c->layer_rules = NULL, c->window_rules = NULL;
		c->key_bindings = NULL, c->mouse_bindings = NULL;
		c->axis_bindings = NULL, c->env = NULL, c->bind_list = NULL;
		c->scroller_proportion_preset = NULL, c->circle_layout = NULL;
		c->key_bindings_count = c->layer_rules_count = 0;
	}
	const unsigned char *x = (void *)&a, *y = (void *)&b;
	for (size_t i = 0; i < sizeof(a); i++)
		if (x[i] != y[i]) {
			CHECK(false, "options differ, first at byte %zu of Config", i);
			break;
		}
}

/* AKUTEN.md: the examples have to work, the defaults to be right, and nothing
 * may be missing */
static void test_handbook(const char *source_dir) {
	char path[1024], row[256];
	Config a, b;
	int32_t examples = 0;

	snprintf(path, sizeof(path), "%s/AKUTEN.md", source_dir);
	char *text = slurp(path);

	for (size_t i = 0; i < LENGTH(akuten_actions); i++) {
		const char *name = akuten_actions[i].name;
		bool found = false;
		snprintf(row, sizeof(row), "\n| `%s", name);
		for (char *s = text; !found && (s = strstr(s, row)); s++) {
			/* behind the name only what the user has to fill in */
			const char *rest = s + strlen(row);
			found = *rest == '`' || (*rest == ' ' && !islower(rest[1]));
		}
		CHECK(found, "AKUTEN.md lacks the action %s", name);
	}
	for (size_t i = 0; i < LENGTH(akuten_window_rules); i++) {
		snprintf(row, sizeof(row), "\n| `%s` |", akuten_window_rules[i].name);
		CHECK(strstr(text, row), "AKUTEN.md lacks the window setting %s",
			  akuten_window_rules[i].name);
	}
	for (size_t i = 0; i < LENGTH(akuten_options); i++) {
		const AkutenName *o = &akuten_options[i];
		char line[256], value[128];
		snprintf(row, sizeof(row), "\n| `%s` | ", o->name);
		char *s = strstr(text, row);
		/* a window setting may have the same name */
		while (s && s[strlen(row)] == '`' && strstr(s, "### Borders"))
			s = strstr(s + 1, row);
		CHECK(s, "AKUTEN.md lacks the option %s", o->name);
		/* preset.h has no default for texts */
		if (!s || sscanf(s + strlen(row), "`%127[^`]`", value) != 1 ||
			strcmp(o->type, AKUTEN_ANIMATIONS) == 0)
			continue;
		bool list = *o->type == '4';
		snprintf(line, sizeof(line), "!:%s%s=%s%s:!", list ? "." : "=", o->name,
				 value, list ? "." : "=");
		akuten(&a, line);
		begin(&b);
		CHECK(akuten_errors == 0 && memcmp(&a, &b, sizeof(a)) == 0,
			  "%s is not the default of %s", value, o->name);
	}

	/* code blocks without a language are examples */
	for (char *s = text, *end; (s = strstr(s, "\n```")); s = end + 4) {
		end = strstr(s + 4, "\n```");
		assert(end);
		if (s[4] != '\n')
			continue;
		char *example = strndup(s + 5, end - s - 4);
		akuten(&a, example);
		CHECK(akuten_errors == 0, "example in AKUTEN.md:\n%s", example);
		free(example);
		examples++;
	}
	assert(examples > 20);
	free(text);
}

/* When the file is used at all */
static void test_switch(void) {
	Config a;

	setenv("HOME", dir, 1);
	begin(&a);
	mkdir(path_of(".config"), 0700);
	mkdir(path_of(".config/naitre"), 0700);
	put(".config/naitre/config.AKUTEN", "!:=border.width=9=:!\n");
	CHECK(!akuten_parse_config(&a), "used without akuma.enable");
	put(".config/naitre/akuma.enable", "");
	CHECK(akuten_parse_config(&a) && a.borderpx == 9, "not used");
	unlink(path_of(".config/naitre/config.AKUTEN"));
	CHECK(!akuten_parse_config(&a), "no fallback to config.conf");
}

/* Loading and reloading as naitre does it, with the leak check on */
static void test_reload(const char *source_dir) {
	char path[1024];
	snprintf(path, sizeof(path), "%s/config.AKUTEN", source_dir);
	char *text = slurp(path);
	size_t len = strlen(text);
	snprintf(text + len, (1 << 20) - len,
			 "\n!:=cursor.theme=x=:! !:=layout.cycle=tile,grid=:!\n"
			 "!:=no.such=1=:! !:=blur.enable=maybe=:! !:=broken\n"
			 "!:< bad:keys\n x -> workspace 10\n x -> toggle workspace 1 2\n"
			 " 1..2 -> workspace 1..3\n x -> set border.width x\n"
			 " x -> toggle scratchpad app a b c\n x -> run on empty 1 c\n"
			 " Alt (often) -> close\n>:!\n"
			 "!:< rules:windows\n app=a -> float, width=x\n"
			 " app=a, title=b -> monitor=c, open=zoom, close=zoom\n>:!\n"
			 "!:< screens:monitors\n a -> layout=tile, scale=0\n"
			 " a -> layout=tile\n>:!\n"
			 "!:< size:sh\n echo 1\n>:!\n!:=animation.duration.open=$size=:!\n"
			 "!:< again:reload\n !:=size=:!\n>:!\n"
			 "!:< mice:devices\n a -> speed=1\n a -> speed=x\n>:!\n");
	put(".config/naitre/config.AKUTEN", text);
	free(text);
	for (int32_t i = 0; i < 3; i++) {
		parse_config();
		CHECK(akuten_errors == 11, "%d errors", akuten_errors);
		CHECK(borderpx == 4 && config.monitor_rules_count == 1, "reload");
	}
	free_config();
}

int main(int argc, char **argv) {
	char source[1024];
	if (__lsan_disable)
		__lsan_disable(); /* the tests do not free every Config */
	assert(argc == 2 && mkdtemp(dir));
	setenv("HOME", dir, 1);
	memset(&config, 0, sizeof(config));
	create_config_keymap();
	assert(config.keymap);
	snprintf(source, sizeof(source), "%s/src/config/parse_config.h", argv[1]);

	test_names(source);
	test_options();
	test_actions();
	test_bindings();
	test_keymap();
	test_rules();
	test_text();
	test_functions();
	test_mistakes();
	test_examples(argv[1]);
	test_handbook(argv[1]);
	test_switch();
	if (__lsan_enable)
		__lsan_enable();
	test_reload(argv[1]);

	char command[64];
	snprintf(command, sizeof(command), "rm -r '%s'", dir);
	if (system(command) != 0)
		printf("cannot remove %s\n", dir);
	printf(failed ? "%d failed\n" : "ok\n", failed);
	return failed != 0;
}
