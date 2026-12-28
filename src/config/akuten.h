/*
 * config.AKUTEN, the configuration format. The syntax is that of Akuma Tenshi
 * files:
 *
 *   !:=border.width=2=:!               option, or a variable if without a dot
 *   !:.scroller.presets=0.5,0.8.:!     list
 *   !:< apps:keys                      block, the word after ":" is its kind
 *     Alt + Return -> run kitty
 *   >:!
 *   !:< greet:sh                       function, its kind is a language
 *     echo hello
 *   >:!
 *   !:=greet=:! or $greet              reference to any of these
 *   ;; comment, and everything else is prose
 *
 * This file only knows syntax and names. The values go into Config by way of
 * parse_option and parse_func_name, under the internal names that hud-msg uses
 * as well. A new option or action needs a line in the tables below, which
 * tests/akuten.c checks.
 */

typedef struct {
	const char *name;	 /* in config.AKUTEN */
	const char *classic; /* for parse_option */
	/* b: on or off, !: the same but reversed, i: number, f: fraction,
	 * c: color, s: text, F: list of fractions, 4: list of four, L: layout,
	 * w: workspace, k: key combination, or the possible words "a=0|b=1" */
	const char *type;
} AkutenName;

#define AKUTEN_ANIMATIONS "slide=slide|zoom=zoom|fade=fade|none=none"

static const AkutenName akuten_options[] = {
	{"animation.enable", "animations", "b"},
	{"animation.open", "animation_type_open", AKUTEN_ANIMATIONS},
	{"animation.close", "animation_type_close", AKUTEN_ANIMATIONS},
	{"animation.fade.in", "animation_fade_in", "b"},
	{"animation.fade.out", "animation_fade_out", "b"},
	{"animation.fade.in.opacity", "fadein_begin_opacity", "f"},
	{"animation.fade.out.opacity", "fadeout_begin_opacity", "f"},
	{"animation.zoom.start", "zoom_initial_ratio", "f"},
	{"animation.zoom.end", "zoom_end_ratio", "f"},
	{"animation.workspace.direction", "tag_animation_direction",
	 "vertical=0|horizontal=1"},
	{"animation.duration.move", "animation_duration_move", "i"},
	{"animation.duration.open", "animation_duration_open", "i"},
	{"animation.duration.close", "animation_duration_close", "i"},
	{"animation.duration.focus", "animation_duration_focus", "i"},
	{"animation.duration.workspace", "animation_duration_tag", "i"},
	{"animation.curve.move", "animation_curve_move", "4"},
	{"animation.curve.open", "animation_curve_open", "4"},
	{"animation.curve.close", "animation_curve_close", "4"},
	{"animation.curve.focus", "animation_curve_focus", "4"},
	{"animation.curve.workspace", "animation_curve_tag", "4"},
	{"animation.curve.fade.in", "animation_curve_opafadein", "4"},
	{"animation.curve.fade.out", "animation_curve_opafadeout", "4"},
	{"animation.layer.enable", "layer_animations", "b"},
	{"animation.layer.open", "layer_animation_type_open", AKUTEN_ANIMATIONS},
	{"animation.layer.close", "layer_animation_type_close", AKUTEN_ANIMATIONS},

	{"blur.enable", "blur", "b"},
	{"blur.layers", "blur_layer", "b"},
	{"blur.optimized", "blur_optimized", "b"},
	{"blur.passes", "blur_params_num_passes", "i"},
	{"blur.radius", "blur_params_radius", "i"},
	{"blur.noise", "blur_params_noise", "f"},
	{"blur.brightness", "blur_params_brightness", "f"},
	{"blur.contrast", "blur_params_contrast", "f"},
	{"blur.saturation", "blur_params_saturation", "f"},

	{"border.width", "borderpx", "i"},
	{"border.radius", "border_radius", "i"},
	{"border.when.single", "no_border_when_single", "!"},
	{"border.radius.when.single", "no_radius_when_single", "!"},

	{"color.background", "rootcolor", "c"},
	{"color.border", "bordercolor", "c"},
	{"color.focused", "focuscolor", "c"},
	{"color.maximized", "maximizescreencolor", "c"},
	{"color.urgent", "urgentcolor", "c"},
	{"color.scratchpad", "scratchpadcolor", "c"},
	{"color.global", "globalcolor", "c"},
	{"color.overlay", "overlaycolor", "c"},
	{"color.shadow", "shadowscolor", "c"},

	{"cursor.size", "cursor_size", "i"},
	{"cursor.theme", "cursor_theme", "s"},
	{"cursor.hide.after", "cursor_hide_timeout", "i"},
	{"cursor.follows.focus", "warpcursor", "b"},

	{"focus.follows.cursor", "sloppyfocus", "b"},
	{"focus.on.activate", "focus_on_activate", "b"},
	{"focus.across.monitors", "focus_cross_monitor", "b"},
	{"focus.across.workspaces", "focus_cross_tag", "b"},
	{"swap.across.monitors", "exchange_cross_monitor", "b"},

	{"gaps.inner.horizontal", "gappih", "i"},
	{"gaps.inner.vertical", "gappiv", "i"},
	{"gaps.outer.horizontal", "gappoh", "i"},
	{"gaps.outer.vertical", "gappov", "i"},
	{"gaps.smart", "smartgaps", "b"},

	{"keyboard.layout", "xkb_rules_layout", "s"},
	{"keyboard.variant", "xkb_rules_variant", "s"},
	{"keyboard.options", "xkb_rules_options", "s"},
	{"keyboard.model", "xkb_rules_model", "s"},
	{"keyboard.rules", "xkb_rules_rules", "s"},
	{"keyboard.repeat.rate", "repeat_rate", "i"},
	{"keyboard.repeat.delay", "repeat_delay", "i"},
	{"keyboard.numlock", "numlockon", "b"},

	{"layout.cycle", "circle_layout", "s"},
	{"master.new", "new_is_master", "b"},
	{"master.size", "default_mfact", "f"},
	{"master.count", "default_nmaster", "i"},
	{"master.center.fill", "center_master_overspread", "b"},
	{"master.center.when.single", "center_when_single_stack", "b"},
	{"scroller.margin", "scroller_structs", "i"},
	{"scroller.width", "scroller_default_proportion", "f"},
	{"scroller.width.when.single", "scroller_default_proportion_single", "f"},
	{"scroller.width.ignore.single", "scroller_ignore_proportion_single", "b"},
	{"scroller.presets", "scroller_proportion_preset", "F"},
	{"scroller.focus.center", "scroller_focus_center", "b"},
	{"scroller.prefer.center", "scroller_prefer_center", "b"},
	{"scroller.focus.edge", "edge_scroller_pointer_focus", "b"},
	{"scroller.stack.loop", "stacker_loop", "b"},

	{"mouse.natural.scroll", "mouse_natural_scrolling", "b"},
	{"pointer.accel", "accel_profile", "flat=1|adaptive=2"},
	{"pointer.speed", "accel_speed", "f"},
	{"pointer.left.handed", "left_handed", "b"},
	{"pointer.middle.emulation", "middle_button_emulation", "b"},
	{"pointer.scroll.method", "scroll_method",
	 "none=0|two-finger=1|edge=2|button=4"},
	{"pointer.scroll.button", "scroll_button",
	 "left=272|right=273|middle=274|side=275|extra=276"},
	{"pointer.scroll.speed", "axis_scroll_factor", "f"},
	{"pointer.scroll.bind.delay", "axis_bind_apply_timeout", "i"},
	{"pointer.events", "send_events_mode",
	 "on=0|off=1|off-with-external-mouse=2"},
	{"touchpad.enable", "disable_trackpad", "!"},
	{"touchpad.tap", "tap_to_click", "b"},
	{"touchpad.tap.drag", "tap_and_drag", "b"},
	{"touchpad.tap.drag.lock", "drag_lock", "b"},
	{"touchpad.tap.buttons", "button_map",
	 "left-right-middle=0|left-middle-right=1"},
	{"touchpad.click", "click_method", "none=0|areas=1|fingers=2"},
	{"touchpad.natural.scroll", "trackpad_natural_scrolling", "b"},
	{"touchpad.while.typing", "disable_while_typing", "!"},
	{"touchpad.swipe.threshold", "swipe_min_threshold", "i"},

	{"opacity.focused", "focused_opacity", "f"},
	{"opacity.unfocused", "unfocused_opacity", "f"},

	{"overview.tab", "ov_tab_mode", "b"},
	{"overview.corner", "enable_hotarea", "b"},
	{"overview.corner.size", "hotarea_size", "i"},
	{"overview.gaps.inner", "overviewgappi", "i"},
	{"overview.gaps.outer", "overviewgappo", "i"},

	{"prompt.titlebar", "cell_swallows_window", "b"},

	{"scratchpad.width", "scratchpad_width_ratio", "f"},
	{"scratchpad.height", "scratchpad_height_ratio", "f"},
	{"scratchpad.single", "single_scratchpad", "b"},
	{"scratchpad.across.monitors", "scratchpad_cross_monitor", "b"},

	{"shadow.enable", "shadows", "b"},
	{"shadow.layers", "layer_shadows", "b"},
	{"shadow.floating.only", "shadow_only_floating", "b"},
	{"shadow.size", "shadows_size", "i"},
	{"shadow.blur", "shadows_blur", "f"},
	{"shadow.x", "shadows_position_x", "i"},
	{"shadow.y", "shadows_position_y", "i"},

	{"snap.enable", "enable_floating_snap", "b"},
	{"snap.distance", "snap_distance", "i"},
	{"drag.to.tile", "drag_tile_to_tile", "b"},

	{"system.adaptive.sync", "adaptive_sync", "b"},
	{"system.hdr", "hdr", "b"},
	{"system.explicit.sync", "syncobj_enable", "b"},
	{"system.tearing", "allow_tearing", "off=0|on=1|fullscreen=2"},
	{"system.xwayland.persist", "xwayland_persistence", "b"},
	{"system.shortcuts.inhibit", "allow_shortcuts_inhibit", "b"},
	{"system.lock.transparent", "allow_lock_transparent", "b"},
	{"system.idle.inhibit.hidden", "idleinhibit_ignore_visible", "b"},

	{"workspace.back.and.forth", "view_current_to_back", "b"},
};

/* what a window has to match, left of the arrow */
static const AkutenName akuten_window_matches[] = {
	{"app", "appid", "s"},
	{"title", "title", "s"},
};

static const AkutenName akuten_window_rules[] = {
	{"workspace", "tags", "w"},
	{"monitor", "monitor", "s"},
	{"float", "isfloating", "b"},
	{"fullscreen", "isfullscreen", "b"},
	{"global", "isglobal", "b"},
	{"unglobal", "isunglobal", "b"},
	{"overlay", "isoverlay", "b"},
	{"scratchpad", "isnamedscratchpad", "b"},
	{"private", "shield_when_capture", "b"},
	{"terminal", "isterm", "b"},
	{"x", "offsetx", "i"},
	{"y", "offsety", "i"},
	{"width", "width", "i"},
	{"height", "height", "i"},
	{"center", "no_force_center", "!"},
	{"border", "isnoborder", "!"},
	{"shadow", "isnoshadow", "!"},
	{"rounded", "isnoradius", "!"},
	{"blur", "noblur", "!"},
	{"animate", "isnoanimation", "!"},
	{"fade.in", "nofadein", "!"},
	{"fade.out", "nofadeout", "!"},
	{"open", "animation_type_open", AKUTEN_ANIMATIONS},
	{"close", "animation_type_close", AKUTEN_ANIMATIONS},
	{"opacity.focused", "focused_opacity", "f"},
	{"opacity.unfocused", "unfocused_opacity", "f"},
	{"scroller.width", "scroller_proportion", "f"},
	{"scroller.width.when.single", "scroller_proportion_single", "f"},
	{"focus", "nofocus", "!"},
	{"swallow", "noswallow", "!"},
	{"size.hints", "isnosizehint", "!"},
	{"decorations", "allow_csd", "b"},
	{"tearing", "force_tearing", "b"},
	{"shortcuts.inhibit", "allow_shortcuts_inhibit", "b"},
	{"open.silent", "isopensilent", "b"},
	{"workspace.silent", "istagsilent", "b"},
	{"force.maximize", "force_maximize", "b"},
	{"ignore.maximize", "ignore_maximize", "b"},
	{"ignore.minimize", "ignore_minimize", "b"},
	{"global.key", "globalkeybinding", "k"},
};

static const AkutenName akuten_layer_rules[] = {
	{"open", "animation_type_open", AKUTEN_ANIMATIONS},
	{"close", "animation_type_close", AKUTEN_ANIMATIONS},
	{"blur", "noblur", "!"},
	{"animate", "noanim", "!"},
	{"shadow", "noshadow", "!"},
};

static const AkutenName akuten_workspace_rules[] = {
	{"layout", "layout_name", "L"},
	{"monitor", "monitor_name", "s"},
	{"border", "no_render_border", "!"},
	{"always.shown", "no_hide", "b"},
};

static const AkutenName akuten_device_rules[] = {
	{"accel", "accel_profile", "flat=1|adaptive=2"},
	{"speed", "accel_speed", "f"},
};

typedef struct {
	const char *name;	 /* the longest one that fits is taken */
	const char *classic; /* for parse_func_name */
	/* d: direction, n: number, r: number that is an offset, f: fraction,
	 * w: workspace, W: one or more workspaces, L: layout, s: word,
	 * *: the rest of the line, ?f: optional fraction, ?word: optional word,
	 * =text: not written by the user */
	const char *args;
} AkutenAction;

static const AkutenAction akuten_actions[] = {
	{"run", "spawn_shell", "*"},
	{"spawn", "spawn", "*"},
	{"run on empty", "spawn_on_empty", "w *"},

	{"close", "killclient", ""},
	{"focus", "focusdir", "d"},
	{"focus next", "focusstack", "=next"},
	{"focus previous", "focusstack", "=prev"},
	{"focus last", "focuslast", ""},
	{"focus monitor", "focusmon", "s"},
	{"swap", "exchange_client", "d"},
	{"swap next", "exchange_stack_client", "=next"},
	{"swap previous", "exchange_stack_client", "=prev"},
	{"center", "centerwin", ""},
	{"minimize", "minimized", ""},
	{"restore", "restore_minimized", ""},
	{"move", "smartmovewin", "d"},
	{"move by", "movewin", "r r"},
	{"move to", "movewin", "n n"},
	{"resize", "smartresizewin", "d"},
	{"resize by", "resizewin", "r r"},
	{"resize to", "resizewin", "n n"},
	{"toggle floating", "togglefloating", ""},
	{"toggle fullscreen", "togglefullscreen", ""},
	{"toggle fake fullscreen", "togglefakefullscreen", ""},
	{"toggle maximized", "togglemaximizescreen", ""},
	{"toggle global", "toggleglobal", ""},
	{"toggle overlay", "toggleoverlay", ""},
	{"toggle border", "toggle_render_border", ""},
	{"toggle scratchpad", "toggle_scratchpad", ""},
	{"toggle scratchpad app", "toggle_named_scratchpad", "s s *"},

	{"workspace", "view", "W ?synced"},
	{"workspace left", "viewtoleft", "?synced"},
	{"workspace right", "viewtoright", "?synced"},
	{"workspace left occupied", "viewtoleft_have_client", "?synced"},
	{"workspace right occupied", "viewtoright_have_client", "?synced"},
	{"workspace on monitor", "viewcrossmon", "w s"},
	{"move to workspace", "tag", "w ?synced"},
	{"move to workspace left", "tagtoleft", "?synced"},
	{"move to workspace right", "tagtoright", "?synced"},
	{"move to workspace on monitor", "tagcrossmon", "w s"},
	{"move to monitor", "tagmon", "s ?keep"},
	{"send to workspace", "tagsilent", "w"},
	{"toggle workspace", "toggleview", "w"},
	{"toggle window on workspace", "toggletag", "w"},
	{"combine workspace", "comboview", "w"},

	{"layout", "setlayout", "L"},
	{"layout next", "switch_layout", ""},
	{"master promote", "zoom", ""},
	{"master count", "incnmaster", "r"},
	{"master size", "setmfact", "f"},
	{"column width", "set_proportion", "f"},
	{"column width next", "switch_proportion_preset", ""},
	{"stack left", "scroller_stack_left", ""},
	{"stack right", "scroller_stack_right", ""},
	{"unstack", "scroller_unstack", "d"},
	{"gaps", "incgaps", "r"},
	{"toggle gaps", "togglegaps", ""},
	{"toggle overview", "toggleoverview", "?always"},

	{"canvas pan", "infinite_pan", ""},
	{"canvas zoom", "infinite_zoom", "?f"},
	{"canvas zoom reset", "infinite_zoom_reset", ""},
	{"canvas center", "infinite_center", ""},
	{"canvas call window", "infinite_call_window", ""},
	{"canvas move", "infinite_move", ""},
	{"canvas move start", "infinite_move_start", ""},
	{"canvas move end", "infinite_move_end", ""},
	{"toggle minimap", "infinimap", ""},

	{"toggle prompts", "toggle_cell_prompt", ""},
	{"new prompt", "new_cell_prompt", ""},
	{"keymap", "keymap", ""},

	{"drag move", "moveresize", "=curmove"},
	{"drag resize", "moveresize", "=curresize"},

	{"monitor on", "enable_monitor", "s"},
	{"monitor off", "disable_monitor", "s"},
	{"toggle monitor", "toggle_monitor", "s"},
	{"virtual monitor new", "create_virtual_output", ""},
	{"virtual monitor remove all", "destroy_all_virtual_output", ""},

	{"set", "setoption", "s *"},
	{"mode", "setkeymode", "s"},
	{"keyboard layout next", "switch_keyboard_layout", ""},
	{"toggle touchpad", "toggle_trackpad_enable", ""},
	{"reload", "reload_config", ""},
	{"vt", "chvt", "n"},
	{"quit", "quit", ""},
};

enum { AkutenVar, AkutenList, AkutenFunction, AkutenBlock };

typedef struct {
	int32_t type;
	char *name;
	char *value; /* AkutenBlock and AkutenFunction: its lines */
	char *kind;	 /* the same two: the word after ":" */
	bool ran;
	char *output; /* AkutenFunction: once it ran, NULL if it failed */
	char *file;
	int32_t line;
} AkutenItem;

typedef struct {
	AkutenItem *items;
	int32_t count;
	const char *file; /* where the text being worked on is, for messages */
	int32_t line;
} AkutenDoc;

static int32_t akuten_errors; /* in the last config, for the test */

static void akuten_error(const AkutenDoc *doc, const char *fmt, ...) {
	va_list ap;
	akuten_errors++;
	va_start(ap, fmt);
	config_error_at(doc->file, doc->line, fmt, ap);
	va_end(ap);
}

#define AKUTEN_APPEND(array, count, item)                                      \
	do {                                                                       \
		void *grown = realloc((array), ((count) + 1) * sizeof(*(array)));      \
		if (!grown)                                                            \
			die("realloc:");                                                   \
		(array) = grown;                                                       \
		(array)[(count)++] = (item);                                           \
	} while (0)

/* A growing string */
typedef struct {
	char *s;
	size_t len;
} AkutenText;

static void akuten_put(AkutenText *t, const char *s, size_t len) {
	char *grown = realloc(t->s, t->len + len + 1);
	if (!grown)
		die("realloc:");
	t->s = grown;
	memcpy(t->s + t->len, s, len);
	t->len += len;
	t->s[t->len] = '\0';
}

/* Adds s in single quotes, for the shell */
static void akuten_quote(AkutenText *t, const char *s) {
	akuten_put(t, "'", 1);
	for (; *s; s++)
		akuten_put(t, *s == '\'' ? "'\\''" : s, *s == '\'' ? 4 : 1);
	akuten_put(t, "'", 1);
}

static void akuten_add(AkutenDoc *doc, int32_t type, const char *name,
					   size_t len, char *value, char *kind) {
	AkutenItem item = {.type = type,
					   .name = strndup(name, len),
					   .value = value,
					   .kind = kind,
					   .file = strdup(doc->file),
					   .line = doc->line};
	AKUTEN_APPEND(doc->items, doc->count, item);
}

static void akuten_free(AkutenDoc *doc) {
	for (int32_t i = 0; i < doc->count; i++) {
		free(doc->items[i].name);
		free(doc->items[i].value);
		free(doc->items[i].kind);
		free(doc->items[i].output);
		free(doc->items[i].file);
	}
	free(doc->items);
}

/* Length of the name at s, 0 if there is none */
static size_t akuten_name_len(const char *s) {
	if (!isalpha((unsigned char)*s) && *s != '_')
		return 0;
	size_t n = 1;
	while (isalnum((unsigned char)s[n]) || s[n] == '_' || s[n] == '.')
		n++;
	return n;
}

static const char *akuten_kinds[] = {
	"keys",	   "mouse",	  "scroll",	  "swipe",	  "lid",	 "windows",
	"layers",  "devices", "monitors", "workspaces", "startup", "reload"};

/* Whether a block of this kind is a function: sh, python, or any program that
 * reads code from its standard input */
static bool akuten_is_language(const char *kind) {
	static const char *known[] = {"sh", "bash", "python", "py"};
	const char *path = getenv("PATH");
	char file[1024];

	if (strncmp(kind, "keys.", 5) == 0 || strchr(kind, '/'))
		return false;
	for (size_t i = 0; i < LENGTH(akuten_kinds); i++)
		if (strcmp(kind, akuten_kinds[i]) == 0)
			return false;
	for (size_t i = 0; i < LENGTH(known); i++)
		if (strcmp(kind, known[i]) == 0)
			return true;
	while (path && *path) {
		size_t len = strcspn(path, ":");
		snprintf(file, sizeof(file), "%.*s/%s", (int)len, path, kind);
		if (len && access(file, X_OK) == 0)
			return true;
		path += len + (path[len] == ':');
	}
	return false;
}

/* What a reference to this name means: the last definition of it */
static AkutenItem *akuten_lookup(const AkutenDoc *doc, const char *name,
								 size_t len) {
	for (int32_t i = doc->count - 1; len && i >= 0; i--) {
		AkutenItem *it = &doc->items[i];
		if (it->type <= AkutenFunction && strlen(it->name) == len &&
			strncmp(it->name, name, len) == 0)
			return it;
	}
	return NULL;
}

static char *akuten_join(const AkutenDoc *doc, const char *list,
						 int32_t depth, const char *separator, bool quote,
						 bool keep);
static char *akuten_output(const AkutenDoc *doc, AkutenItem *function);

/* Replaces $name, ${name} and !:=name=:! by what they stand for. A $name that
 * is not defined stays, as it is most likely meant for the shell. With keep,
 * functions do not run, and references to them become !:=name=:!. After a
 * mistake akuten_errors is higher than before. */
static char *akuten_expand(const AkutenDoc *doc, const char *s, int32_t depth,
						   bool keep) {
	AkutenText out = {0};
	akuten_put(&out, "", 0);

	while (*s) {
		bool ref = strncmp(s, "!:=", 3) == 0;
		const char *name = ref ? s + 3 : s + 1 + (s[0] == '$' && s[1] == '{');
		const char *end = NULL;
		size_t len = 0;

		if (ref) {
			len = akuten_name_len(name);
			if (len && strncmp(name + len, "=:!", 3) == 0)
				end = name + len + 3;
		} else if (*s == '$') {
			while (isalnum((unsigned char)name[len]) || name[len] == '_')
				len++;
			if (s[1] != '{' || name[len] == '}')
				end = name + len + (s[1] == '{');
		}

		AkutenItem *it =
			end && depth < 8 ? akuten_lookup(doc, name, len) : NULL;
		if (it) {
			char *inner;
			if (it->type == AkutenVar) {
				inner = akuten_expand(doc, it->value, depth + 1, keep);
			} else if (it->type == AkutenList) {
				inner = akuten_join(doc, it->value, depth + 1, ", ", false,
									keep);
			} else if (keep) {
				AkutenText text = {0};
				akuten_put(&text, "!:=", 3);
				akuten_put(&text, name, len);
				akuten_put(&text, "=:!", 3);
				inner = text.s;
			} else {
				inner = akuten_output(doc, it);
			}
			if (inner)
				akuten_put(&out, inner, strlen(inner));
			free(inner);
			s = end;
		} else {
			if (ref && end && depth < 8)
				akuten_error(doc, "nothing is called %.*s", (int)len, name);
			akuten_put(&out, s++, 1);
		}
	}
	return out.s;
}

/* A list as text. An item may be the name of a variable, as in every AKUTEN
 * file. */
static char *akuten_join(const AkutenDoc *doc, const char *list,
						 int32_t depth, const char *separator, bool quote,
						 bool keep) {
	AkutenText out = {0};
	char *copy = strdup(list), *save = NULL;

	akuten_put(&out, "", 0);
	for (char *p = strtok_r(copy, ",", &save); p;
		 p = strtok_r(NULL, ",", &save)) {
		trim_whitespace(p);
		AkutenItem *it = akuten_lookup(doc, p, strlen(p));
		char *item = akuten_expand(
			doc, it && it->type == AkutenVar ? it->value : p, depth, keep);
		if (out.len)
			akuten_put(&out, separator, strlen(separator));
		if (quote)
			akuten_quote(&out, item);
		else
			akuten_put(&out, item, strlen(item));
		free(item);
	}
	free(copy);
	return out.s;
}

/* The shell command that runs a function. As with the akuten program, it has
 * all variables in its environment, and bash gets lists as arrays. With exec
 * and the code as input, "pgrep -f" in a function does not find the function.
 * No line of the code can be ">:!", as that ends the block. */
static char *akuten_call(const AkutenDoc *doc, const AkutenItem *function) {
	const char *kind = function->kind;
	bool bash = strcmp(kind, "sh") == 0 || strcmp(kind, "bash") == 0;
	bool python = strcmp(kind, "python") == 0 || strcmp(kind, "py") == 0;
	AkutenText code = {0}, out = {0};

	akuten_put(&code, "", 0);
	akuten_put(&out, "exec env", 8);
	for (int32_t i = 0; i < doc->count; i++) {
		const AkutenItem *it = &doc->items[i];
		size_t len = strlen(it->name);
		if ((it->type != AkutenVar && it->type != AkutenList) ||
			akuten_lookup(doc, it->name, len) != it)
			continue;

		char *value = it->type == AkutenVar
						  ? akuten_expand(doc, it->value, 0, true)
						  : akuten_join(doc, it->value, 0, "\n", false, true);
		AkutenText set = {0};
		akuten_put(&set, it->name, len);
		akuten_put(&set, "=", 1);
		akuten_put(&set, value, strlen(value));
		akuten_put(&out, " ", 1);
		akuten_quote(&out, set.s);
		free(set.s);
		free(value);

		if (bash && it->type == AkutenList && !strchr(it->name, '.')) {
			char *items = akuten_join(doc, it->value, 0, " ", true, true);
			akuten_put(&code, it->name, len);
			akuten_put(&code, "=(", 2);
			akuten_put(&code, items, strlen(items));
			akuten_put(&code, ")\n", 2);
			free(items);
		}
	}
	akuten_put(&code, function->value, strlen(function->value));

	const char *program = bash ? "bash" : python ? "python3" : kind;
	akuten_put(&out, " ", 1);
	akuten_put(&out, program, strlen(program));
	akuten_put(&out, " - <<'>:!'\n", 11);
	akuten_put(&out, code.s, code.len);
	akuten_put(&out, ">:!\n", 4);
	free(code.s);
	return out.s;
}

/* What a function prints, or NULL after an error. It runs once per reading of
 * the config.
 * shortcut: NaitreHUD stands still meanwhile, for AKUTEN_TIMEOUT at most. Read
 * the output in the event loop if functions need longer. */
#define AKUTEN_TIMEOUT 2000 /* ms */
#define AKUTEN_OUTPUT_MAX (1 << 20)

static char *akuten_output(const AkutenDoc *doc, AkutenItem *function) {
	int32_t fds[2], status = -1;

	if (!function->ran && pipe(fds) == 0) {
		char *command = akuten_call(doc, function), buf[4096];
		AkutenText out = {0};
		struct timespec start, now;
		sigset_t child, old;
		ssize_t got = -1;

		akuten_put(&out, "", 0);
		clock_gettime(CLOCK_MONOTONIC, &start);
		/* handlesig would take the exit status */
		sigemptyset(&child);
		sigaddset(&child, SIGCHLD);
		sigprocmask(SIG_BLOCK, &child, &old);

		pid_t pid = fork();
		if (pid == 0) {
			sigprocmask(SIG_SETMASK, &old, NULL);
			setsid();
			dup2(fds[1], STDOUT_FILENO);
			close(fds[0]);
			close(fds[1]);
			execlp("sh", "sh", "-c", command, (char *)NULL);
			_exit(127);
		}
		close(fds[1]);
		fcntl(fds[0], F_SETFL, O_NONBLOCK);

		/* until it ends, not until the pipe closes: a program that it started
		 * in the background may keep that open */
		while (pid > 0) {
			bool ended = waitpid(pid, &status, WNOHANG) != 0;
			while (out.len < AKUTEN_OUTPUT_MAX &&
				   (got = read(fds[0], buf, sizeof(buf))) > 0)
				akuten_put(&out, buf, got);
			if (ended)
				break;

			clock_gettime(CLOCK_MONOTONIC, &now);
			if (out.len >= AKUTEN_OUTPUT_MAX ||
				(now.tv_sec - start.tv_sec) * 1000 +
						(now.tv_nsec - start.tv_nsec) / 1000000 >=
					AKUTEN_TIMEOUT) {
				kill(-pid, SIGKILL);
				waitpid(pid, NULL, 0);
				status = -1;
				break;
			}
			struct pollfd in = {.fd = fds[0], .events = POLLIN};
			poll(&in, got != 0, 10); /* got == 0: it closed its output */
		}
		sigprocmask(SIG_SETMASK, &old, NULL);
		close(fds[0]);
		free(command);

		function->ran = true;
		while (out.len && isspace((unsigned char)out.s[out.len - 1]))
			out.s[--out.len] = '\0';
		if (status == 0)
			function->output = out.s;
		else
			free(out.s);
	}
	if (!function->output) {
		akuten_error(doc, "the function %s failed or took over %d seconds",
					 function->name, AKUTEN_TIMEOUT / 1000);
		return NULL;
	}
	return strdup(function->output);
}

/* A shell command from the config. A function that is all of the command runs
 * whenever the command does, any other is replaced by its output now. */
static char *akuten_command(const AkutenDoc *doc, const char *s) {
	size_t len = strncmp(s, "!:=", 3) == 0 ? akuten_name_len(s + 3) : 0;
	AkutenItem *it = len && strcmp(s + 3 + len, "=:!") == 0
						 ? akuten_lookup(doc, s + 3, len)
						 : NULL;

	if (it && it->type == AkutenFunction)
		return akuten_call(doc, it);
	return akuten_expand(doc, s, 0, false);
}

static bool akuten_read(AkutenDoc *doc, const char *path, int32_t depth);

static void akuten_include(AkutenDoc *doc, const char *list, int32_t depth) {
	int32_t errors = akuten_errors;
	char *paths = akuten_expand(doc, list, 0, false), *save = NULL;

	for (char *p = errors == akuten_errors ? strtok_r(paths, ",", &save) : NULL;
		 p;
		 p = strtok_r(NULL, ",", &save)) {
		const char *home = getenv("HOME");
		char full[1024];

		trim_whitespace(p);
		if (*p == '/') {
			snprintf(full, sizeof(full), "%s", p);
		} else if (strncmp(p, "~/", 2) == 0) {
			snprintf(full, sizeof(full), "%s%s", home ? home : "", p + 1);
		} else {
			const char *slash = strrchr(doc->file, '/');
			snprintf(full, sizeof(full), "%.*s/%s",
					 slash ? (int)(slash - doc->file) : 1,
					 slash ? doc->file : ".", p);
		}

		size_t len = strlen(full);
		if (len < 7 || strcasecmp(full + len - 7, ".akuten") != 0)
			akuten_error(doc, "%s is not an .AKUTEN file", full);
		else if (depth >= 8)
			akuten_error(doc, "too many files including each other: %s", p);
		else if (!akuten_read(doc, full, depth + 1))
			akuten_error(doc, "cannot read %s", full);
	}
	free(paths);
}

/* Finds the definitions in a line of text */
static void akuten_scan(AkutenDoc *doc, const char *s, int32_t depth) {
	while (*s) {
		const char *end;

		if (*s == '`' && (end = strchr(s + 1, '`')) && end > s + 1) {
			s = end + 1;
			continue;
		}
		if (strncmp(s, "!:=", 3) != 0 && strncmp(s, "!:.", 3) != 0) {
			s++;
			continue;
		}

		bool list = s[2] == '.';
		const char *name = s + 3;
		size_t len = akuten_name_len(name);

		if (len && !list && strncmp(name + len, "=:!", 3) == 0) {
			s = name + len + 3; /* a reference, only for readers */
			continue;
		}
		if (!len || name[len] != '=' ||
			!(end = strstr(name + len + 1, list ? ".:!" : "=:!"))) {
			akuten_error(doc, "expected %s: %s",
						 list ? "!:.name=item,item.:!" : "!:=name=value=:!", s);
			return;
		}

		const char *value = name + len + 1;
		char *copy = strndup(value, end - value);
		if (len == 7 && strncmp(name, "include", len) == 0) {
			akuten_include(doc, copy, depth);
			free(copy);
		} else {
			akuten_add(doc, list ? AkutenList : AkutenVar, name, len, copy,
					   NULL);
		}
		s = end + 3;
	}
}

static bool akuten_is_block_end(const char *line) {
	line += strspn(line, " \t");
	return strncmp(line, ">:!", 3) == 0 && !line[3 + strspn(line + 3, " \t")];
}

static bool akuten_read(AkutenDoc *doc, const char *path, int32_t depth) {
	FILE *file = fopen(path, "r");
	if (!file)
		return false;

	config_report_add("Loaded %s\n", path);
	const char *outer_file = doc->file;
	int32_t outer_line = doc->line;
	char **lines = NULL, *line = NULL;
	int32_t count = 0;
	size_t size = 0;
	ssize_t got;
	bool code = false;

	while ((got = getline(&line, &size, file)) != -1) {
		while (got > 0 && (line[got - 1] == '\n' || line[got - 1] == '\r'))
			line[--got] = '\0';
		AKUTEN_APPEND(lines, count, strdup(line));
	}
	free(line);
	fclose(file);

	doc->file = path;
	for (int32_t i = 0; i < count; i++) {
		char *s = lines[i];
		doc->line = i + 1;

		if (strncmp(s, "```", 3) == 0) {
			code = !code;
			continue;
		}
		if (code || strncmp(s + strspn(s, " \t"), ";;", 2) == 0)
			continue;
		if (strncmp(s, "!:<", 3) != 0) {
			akuten_scan(doc, s, depth);
			continue;
		}

		char *name = s + 3 + strspn(s + 3, " \t");
		size_t len = akuten_name_len(name);
		char *kind = name + len + 1;
		int32_t end = i + 1;

		trim_whitespace(name);
		if (!len || name[len] != ':' || !*kind || strpbrk(kind, " \t")) {
			akuten_error(doc, "expected !:< name:kind");
			continue;
		}
		while (end < count && !akuten_is_block_end(lines[end]))
			end++;
		if (end == count) {
			akuten_error(doc, "no line with >:! ends this block");
			continue;
		}

		AkutenText body = {0};
		akuten_put(&body, "", 0);
		for (int32_t j = i + 1; j < end; j++) {
			akuten_put(&body, lines[j], strlen(lines[j]));
			akuten_put(&body, "\n", 1);
		}
		akuten_add(doc, akuten_is_language(kind) ? AkutenFunction : AkutenBlock,
				   name, len, body.s, strdup(kind));
		i = end;
	}

	for (int32_t i = 0; i < count; i++)
		free(lines[i]);
	free(lines);
	doc->file = outer_file;
	doc->line = outer_line;
	return true;
}

static bool akuten_is_number(const char *s, bool fraction) {
	char *end;
	if (!*s || isspace((unsigned char)*s))
		return false;
	if (fraction)
		return isfinite(strtod(s, &end)) && !*end;
	strtol(s, &end, 10);
	return !*end;
}

/* 0 if it is none */
static int32_t akuten_workspace(const char *s) {
	int32_t n = akuten_is_number(s, false) ? atoi(s) : 0;
	return n >= 1 && n <= (int32_t)LENGTH(tags) ? n : 0;
}

static bool akuten_is_layout(const char *s) {
	for (size_t i = 0; i < LENGTH(layouts); i++)
		if (strcmp(layouts[i].name, s) == 0)
			return true;
	return false;
}

/* "Super + Shift" to modifiers. Cuts the parts out of s, and leaves those that
 * are not modifiers in rest. */
static uint32_t akuten_combo(char *s, char **rest, int32_t max, int32_t *n) {
	static const struct {
		const char *name;
		uint32_t mod;
	} mods[] = {{"super", WLR_MODIFIER_LOGO}, {"ctrl", WLR_MODIFIER_CTRL},
				{"shift", WLR_MODIFIER_SHIFT}, {"alt", WLR_MODIFIER_ALT},
				{"hyper", WLR_MODIFIER_MOD3}};
	uint32_t mod = 0;

	*n = 0;
	while (s) {
		char *next = strchr(s, '+');
		if (next)
			*next++ = '\0';
		trim_whitespace(s);

		uint32_t found = strncmp(s, "code:", 5) == 0 ? parse_mod(s) : 0;
		for (size_t i = 0; i < LENGTH(mods); i++) {
			size_t len = strlen(mods[i].name);
			if (strncasecmp(s, mods[i].name, len) == 0 &&
				(!s[len] || strcasecmp(s + len, "_l") == 0 ||
				 strcasecmp(s + len, "_r") == 0))
				found = mods[i].mod;
		}
		/* the last part of a key combination is the key */
		if (found && (next || max != 1))
			mod |= found;
		else if (*n < max)
			rest[(*n)++] = s;
		else
			*n = max + 1; /* too many */
		s = next;
		if (*n > max)
			break;
	}
	return mod;
}

static bool akuten_key(const AkutenDoc *doc, const char *s, bool symbol,
					   KeySymCode *key) {
	char name[64];

	if (strncmp(s, "code:", 5) == 0) {
		if (!akuten_is_number(s + 5, false) || atoi(s + 5) <= 0) {
			akuten_error(doc, "bad key code \"%s\"", s);
			return false;
		}
		*key = parse_key(s, symbol);
		return true;
	}

	xkb_keysym_t sym = xkb_keysym_from_name(s, XKB_KEYSYM_NO_FLAGS);
	if (sym == XKB_KEY_NoSymbol)
		sym = xkb_keysym_from_name(s, XKB_KEYSYM_CASE_INSENSITIVE);
	if (!symbol)
		sym = xkb_keysym_to_lower(sym); /* Alt + Q is Alt + q */
	if (sym == XKB_KEY_NoSymbol ||
		xkb_keysym_get_name(sym, name, sizeof(name)) <= 0) {
		akuten_error(doc, "unknown key \"%s\"", s);
		return false;
	}
	*key = parse_key(name, symbol);
	return true;
}

/* A value as parse_option takes it, or NULL after an error */
static char *akuten_value(const AkutenDoc *doc, const AkutenName *opt,
						  const char *value) {
	const char *type = opt->type;
	const char *want = NULL;
	char buf[64];

	switch (strchr(type, '=') ? '|' : *type) {
	case 'b':
	case '!': {
		static const char *words[] = {"off", "on",	 "no", "yes",
									  "false", "true", "0",	 "1"};
		for (size_t i = 0; i < LENGTH(words); i++)
			if (strcasecmp(value, words[i]) == 0)
				return strdup((i % 2 == 1) == (*type == 'b') ? "1" : "0");
		want = "on or off";
		break;
	}
	case '|': {
		size_t len = strlen(value);
		for (const char *p = type; p; p = strchr(p, '|')) {
			p += *p == '|';
			const char *eq = strchr(p, '=');
			size_t end = strcspn(eq, "|");
			if (((size_t)(eq - p) == len && strncasecmp(p, value, len) == 0) ||
				(end - 1 == len && strncmp(eq + 1, value, len) == 0))
				return strndup(eq + 1, end - 1);
		}
		AkutenText words = {0};
		for (const char *p = type; p; p = strchr(p, '|')) {
			p += *p == '|';
			if (words.s)
				akuten_put(&words, ", ", 2);
			akuten_put(&words, p, strcspn(p, "="));
		}
		akuten_error(doc, "%s is one of %s, not \"%s\"", opt->name, words.s,
					 value);
		free(words.s);
		return NULL;
	}
	case 'i':
		if (akuten_is_number(value, false))
			return strdup(value);
		want = "a whole number";
		break;
	case 'f':
		if (akuten_is_number(value, true))
			return strdup(value);
		want = "a number";
		break;
	case 'w':
		if (akuten_workspace(value))
			return strdup(value);
		want = "a workspace from 1 to 9";
		break;
	case 'L':
		if (akuten_is_layout(value))
			return strdup(value);
		want = "a layout such as scroller, tile or infinite";
		break;
	case 'c': {
		const char *hex = value;
		if (*hex == '#')
			hex++;
		else if (strncasecmp(hex, "0x", 2) == 0)
			hex += 2;
		size_t len = strspn(hex, "0123456789abcdefABCDEF");
		if (hex != value && !hex[len] && (len == 6 || len == 8)) {
			snprintf(buf, sizeof(buf), "0x%s%s", hex, len == 6 ? "ff" : "");
			return strdup(buf);
		}
		want = "a color such as #ff2a54 or #ff2a54ff";
		break;
	}
	case 'F':
	case '4': {
		char *copy = strdup(value), *save = NULL;
		int32_t n = 0;
		bool ok = true;
		for (char *p = strtok_r(copy, ",", &save); p;
			 p = strtok_r(NULL, ",", &save)) {
			trim_whitespace(p);
			ok = ok && akuten_is_number(p, true);
			n++;
		}
		free(copy);
		if (ok && n > 0 && (*type == 'F' || n == 4))
			return strdup(value);
		want = *type == '4' ? "a list of four numbers" : "a list of numbers";
		break;
	}
	case 'k': {
		char *copy = strdup(value), *key;
		int32_t n;
		KeySymCode code;
		uint32_t mod = akuten_combo(copy, &key, 1, &n);
		char *last = strrchr(value, '+');
		/* parse_option only takes letters here, and splits at the "-" */
		bool ok = mod && n == 1 && last && *key &&
				  !key[strspn(key, "abcdefghijklmnopqrstuvwxyz"
								   "ABCDEFGHIJKLMNOPQRSTUVWXYZ")];
		AkutenText out = {0};
		if (ok && akuten_key(doc, key, false, &code)) {
			akuten_put(&out, value, last - value);
			akuten_put(&out, "-", 1);
			akuten_put(&out, key, strlen(key));
		}
		free(copy);
		if (ok)
			return out.s;
		want = "modifiers and a key with a name of letters, as in Ctrl + Alt + o";
		break;
	}
	default:
		return strdup(value);
	}

	akuten_error(doc, "%s needs %s, not \"%s\"", opt->name, want, value);
	return NULL;
}

static const AkutenName *akuten_find(const AkutenName *names, size_t count,
									 const char *name) {
	for (size_t i = 0; i < count; i++)
		if (strcmp(names[i].name, name) == 0)
			return &names[i];
	return NULL;
}

/* Cuts the next word off *s, "in quotes" if it has spaces */
static char *akuten_word(char **s) {
	char *word = *s + strspn(*s, " \t"), *end;

	if (!*word)
		return NULL;
	if (*word == '"' && (end = strchr(word + 1, '"'))) {
		word++;
	} else {
		end = word + strcspn(word, " \t");
	}
	*s = *end ? end + 1 : end;
	*end = '\0';
	return word;
}

/* "move to workspace 3" to a function and its argument */
static FuncType akuten_action(const AkutenDoc *doc, char *text, Arg *arg) {
	const AkutenAction *action = NULL;
	size_t longest = 0;
	char *args[5], *values[5] = {0};
	int32_t count = 0;
	const char *missing = "0";
	FuncType func = NULL;
	int32_t errors = akuten_errors;

	for (size_t i = 0; i < LENGTH(akuten_actions); i++) {
		size_t len = strlen(akuten_actions[i].name);
		if (len > longest && strncmp(text, akuten_actions[i].name, len) == 0 &&
			(!text[len] || isspace((unsigned char)text[len]))) {
			action = &akuten_actions[i];
			longest = len;
		}
	}
	if (!action) {
		akuten_error(doc, "unknown action \"%s\"", text);
		return NULL;
	}

	bool shell = strcmp(action->classic, "spawn_shell") == 0 ||
				 strcmp(action->classic, "spawn_on_empty") == 0;
	char *expanded =
		shell ? NULL : akuten_expand(doc, text + longest, 0, false);
	char *rest = shell ? text + longest : expanded;
	char *specs = strdup(action->args), *save = NULL;
	if (errors != akuten_errors)
		goto done;
	for (char *spec = strtok_r(specs, " ", &save); spec;
		 spec = strtok_r(NULL, " ", &save)) {
		const char *want = NULL;
		char *word;

		if (*spec == '=') {
			values[count++] = strdup(spec + 1);
			continue;
		}
		if (*spec == '*') {
			rest += strspn(rest, " \t");
			if (!*rest) {
				akuten_error(doc, "\"%s\" needs something after it",
							 action->name);
				goto done;
			}
			values[count++] =
				shell ? akuten_command(doc, rest) : strdup(rest);
			rest += strlen(rest);
			if (errors != akuten_errors)
				goto done;
			continue;
		}

		word = akuten_word(&rest);
		if (*spec == '?') {
			if (!word) {
				values[count++] = strdup("0");
			} else if (strcmp(spec, "?f") == 0 && akuten_is_number(word, true)) {
				values[count++] = strdup(word);
			} else if (strcmp(spec + 1, word) == 0) {
				values[count++] = strdup("1");
			} else {
				akuten_error(doc, "\"%s\" does not take \"%s\"", action->name,
							 word);
				goto done;
			}
			continue;
		}

		const char *w = word ? word : "";
		switch (*spec) {
		case 'd':
			if (parse_direction(w) == UNDIR)
				want = "left, right, up or down";
			break;
		case 'n':
		case 'r':
			if (!akuten_is_number(w, false))
				want = "a whole number";
			break;
		case 'f':
			if (!akuten_is_number(w, true))
				want = "a number";
			break;
		case 'L':
			if (!akuten_is_layout(w))
				want = "a layout such as scroller, tile or infinite";
			break;
		case 'w':
			if (!akuten_workspace(w))
				want = "a workspace from 1 to 9";
			break;
		case 'W': {
			bool ok = *w;
			for (const char *p = w; ok && *p; p++)
				ok = p[0] >= '1' && p[0] - '0' <= (int32_t)LENGTH(tags) &&
					 (!p[1] || (*++p == '|' && p[1]));
			if (!ok && strcmp(w, "all") != 0)
				want = "a workspace from 1 to 9, several as in 1|2, or all";
			break;
		}
		default:
			if (!word)
				want = "a word";
		}
		if (want) {
			akuten_error(doc, "\"%s\" needs %s%s%s", action->name, want,
						 word ? ", not " : "", w);
			goto done;
		}

		AkutenText value = {0};
		if (*spec == 'r' && isdigit((unsigned char)*word))
			akuten_put(&value, "+", 1);
		if (*spec == 'W' && strcmp(word, "all") == 0)
			word = "0";
		akuten_put(&value, word, strlen(word));
		values[count++] = value.s;
	}

	if (rest[strspn(rest, " \t")]) {
		akuten_error(doc, "\"%s\" does not take \"%s\"", action->name,
					 rest + strspn(rest, " \t"));
		goto done;
	}

	if (strcmp(action->classic, "setoption") == 0) {
		const AkutenName *opt =
			akuten_find(akuten_options, LENGTH(akuten_options), values[0]);
		if (!opt) {
			akuten_error(doc, "unknown option \"%s\"", values[0]);
			goto done;
		}
		char *value = akuten_value(doc, opt, values[1]);
		if (!value)
			goto done;
		free(values[0]);
		free(values[1]);
		values[0] = strdup(opt->classic);
		values[1] = value;
		missing = ""; /* parse_func_name joins all of them to one value */
	} else if (strcmp(action->classic, "spawn_on_empty") == 0) {
		/* the command comes last here, but first in Arg */
		char *workspace = values[0];
		values[0] = values[1];
		values[1] = workspace;
	}

	for (int32_t i = 0; i < 5; i++)
		args[i] = values[i] ? values[i] : (char *)missing;
	func = parse_func_name((char *)action->classic, arg, args[0], args[1],
						   args[2], args[3], args[4]);
done:
	for (int32_t i = 0; i < 5; i++)
		free(values[i]);
	free(specs);
	free(expanded);
	return func;
}

static void akuten_bind_key(const AkutenDoc *doc, Config *config, char *left,
							char *right, const char *mode) {
	KeyBinding bind = {0};
	bool symbol = false;
	char *key, *flags = strchr(left, '(');
	int32_t n;

	if (flags) {
		char *save = NULL;
		*flags++ = '\0';
		flags[strcspn(flags, ")")] = '\0';
		for (char *f = strtok_r(flags, ",", &save); f;
			 f = strtok_r(NULL, ",", &save)) {
			trim_whitespace(f);
			if (strcmp(f, "release") == 0) {
				bind.isreleaseapply = true;
			} else if (strcmp(f, "locked") == 0) {
				bind.islockapply = true;
			} else if (strcmp(f, "passthrough") == 0) {
				bind.ispassapply = true;
			} else if (strcmp(f, "symbol") == 0) {
				symbol = true;
			} else {
				akuten_error(doc,
							 "\"%s\" is not one of release, locked, "
							 "passthrough, symbol",
							 f);
				return;
			}
		}
	}

	bind.mod = akuten_combo(left, &key, 1, &n);
	if (n != 1 || !*key) {
		akuten_error(doc, "expected modifiers and one key, as in "
						  "Alt + Shift + q (the + key is called plus)");
		return;
	}
	if (!akuten_key(doc, key, symbol, &bind.keysymcode))
		return;

	snprintf(bind.mode, sizeof(bind.mode), "%s", mode);
	bind.iscommonmode = strcmp(mode, "common") == 0;
	bind.isdefaultmode = strcmp(mode, "default") == 0;
	bind.func = akuten_action(doc, right, &bind.arg);
	if (bind.func)
		AKUTEN_APPEND(config->key_bindings, config->key_bindings_count, bind);
}

static void akuten_bind_mouse(const AkutenDoc *doc, Config *config, char *left,
							  char *right) {
	MouseBinding bind = {0};
	char *names[2];
	uint32_t buttons[2] = {0};
	int32_t n;

	bind.mod = akuten_combo(left, names, 2, &n);
	for (int32_t i = 0; i < n && i < 2; i++) {
		char button[32];
		snprintf(button, sizeof(button), "btn_%s", names[i]);
		buttons[i] = parse_button(button);
		if (!buttons[i]) {
			akuten_error(doc,
						 "\"%s\" is not one of the mouse buttons Left, Right, "
						 "Middle, Side, Extra, Forward, Back, Task",
						 names[i]);
			return;
		}
	}
	if (n < 1 || n > 2) {
		akuten_error(doc, "expected one or two mouse buttons");
		return;
	}
	bind.button = buttons[0];
	bind.button2 = buttons[1];
	bind.func = akuten_action(doc, right, &bind.arg);
	if (bind.func)
		AKUTEN_APPEND(config->mouse_bindings, config->mouse_bindings_count,
					  bind);
}

static void akuten_bind_scroll(const AkutenDoc *doc, Config *config, char *left,
							   char *right) {
	AxisBinding bind = {0};
	char *dir;
	int32_t n;

	bind.mod = akuten_combo(left, &dir, 1, &n);
	bind.dir = n == 1 ? parse_direction(dir) : UNDIR;
	if (bind.dir == UNDIR) {
		akuten_error(doc, "expected a direction, as in Super + Up");
		return;
	}
	bind.func = akuten_action(doc, right, &bind.arg);
	if (bind.func)
		AKUTEN_APPEND(config->axis_bindings, config->axis_bindings_count, bind);
}

static void akuten_bind_swipe(const AkutenDoc *doc, Config *config, char *left,
							  char *right) {
	GestureBinding bind = {0};
	char *what, dir[16] = "";
	int32_t n, end = 0;

	bind.mod = akuten_combo(left, &what, 1, &n);
	if (n == 1)
		sscanf(what, "%2u fingers %15s%n", &bind.fingers_count, dir, &end);
	bind.motion = parse_direction(dir);
	if (!end || what[end] || bind.motion == UNDIR) {
		akuten_error(doc, "expected a swipe, as in Super + 3 fingers left");
		return;
	}
	bind.func = akuten_action(doc, right, &bind.arg);
	if (bind.func)
		AKUTEN_APPEND(config->gesture_bindings, config->gesture_bindings_count,
					  bind);
}

static void akuten_bind_lid(const AkutenDoc *doc, Config *config, char *left,
							char *right) {
	SwitchBinding bind = {0};

	if (strcmp(left, "close") != 0 && strcmp(left, "open") != 0) {
		akuten_error(doc, "expected open or close, not \"%s\"", left);
		return;
	}
	bind.fold = strcmp(left, "close") == 0 ? FOLD : UNFOLD;
	bind.func = akuten_action(doc, right, &bind.arg);
	if (bind.func)
		AKUTEN_APPEND(config->switch_bindings, config->switch_bindings_count,
					  bind);
}

/* Adds "float, x=10" to out as "isfloating:1,offsetx:10," */
static bool akuten_rule(const AkutenDoc *doc, AkutenText *out, char *text,
						const AkutenName *names, size_t count) {
	char *save = NULL;

	for (char *key = strtok_r(text, ",", &save); key;
		 key = strtok_r(NULL, ",", &save)) {
		char *value = strchr(key, '=');
		if (value)
			*value++ = '\0';
		trim_whitespace(key);

		const AkutenName *name = akuten_find(names, count, key);
		if (!name) {
			akuten_error(doc, "\"%s\" is not known here", key);
			return false;
		}
		/* "float" is short for "float=on" */
		bool flag = strcmp(name->type, "b") == 0 || strcmp(name->type, "!") == 0;
		if (value)
			trim_whitespace(value);
		if (value ? !*value : !flag) {
			akuten_error(doc, "\"%s\" needs a value", key);
			return false;
		}
		char *classic = akuten_value(doc, name, value ? value : "on");
		if (!classic)
			return false;
		akuten_put(out, name->classic, strlen(name->classic));
		akuten_put(out, ":", 1);
		akuten_put(out, classic, strlen(classic));
		akuten_put(out, ",", 1);
		free(classic);
	}
	return true;
}

/* A rule about something with a name: layer, workspace, device */
static void akuten_named_rule(const AkutenDoc *doc, Config *config, char *rule,
							  const char *key, char *left, char *right,
							  const AkutenName *names, size_t count) {
	AkutenText out = {0};

	if (strchr(left, ',')) {
		akuten_error(doc, "write . in place of the comma in \"%s\"", left);
		return;
	}
	akuten_put(&out, key, strlen(key));
	akuten_put(&out, ":", 1);
	akuten_put(&out, left, strlen(left));
	akuten_put(&out, ",", 1);
	if (akuten_rule(doc, &out, right, names, count))
		parse_option(config, rule, out.s);
	free(out.s);
}

static void akuten_window(const AkutenDoc *doc, Config *config, char *left,
						  char *right) {
	AkutenText out = {0};

	if (akuten_rule(doc, &out, left, akuten_window_matches,
					LENGTH(akuten_window_matches)) &&
		akuten_rule(doc, &out, right, akuten_window_rules,
					LENGTH(akuten_window_rules)))
		parse_option(config, "windowrule", out.s);
	free(out.s);
}

static void akuten_monitor(const AkutenDoc *doc, Config *config, char *left,
						   char *right) {
	static const AkutenName names[] = {
		{"size", "", "s"},		  {"scale", "", "f"},
		{"x", "", "i"},			  {"y", "", "i"},
		{"layout", "", "L"},	  {"master.size", "", "f"},
		{"master.count", "", "i"},
		{"transform", "",
		 "normal=0|90=1|180=2|270=3|flipped=4|flipped-90=5|flipped-180=6|"
		 "flipped-270=7"},
	};
	ConfigMonitorRule rule = {.mfact = config->default_mfact,
							  .nmaster = config->default_nmaster,
							  .scale = 1};
	char *save = NULL, *layout = NULL;

	for (char *key = strtok_r(right, ",", &save); key;
		 key = strtok_r(NULL, ",", &save)) {
		char *value = strchr(key, '=');
		if (value)
			*value++ = '\0';
		trim_whitespace(key);
		const AkutenName *name = akuten_find(names, LENGTH(names), key);
		if (!name || !value) {
			akuten_error(doc, name ? "\"%s\" needs a value"
								   : "\"%s\" is not known here", key);
			goto fail;
		}
		trim_whitespace(value);
		char *v = akuten_value(doc, name, value);
		if (!v)
			goto fail;

		bool ok = true;
		int32_t end = 0;
		if (strcmp(key, "size") == 0) {
			ok = sscanf(v, "%dx%d@%f%n", &rule.width, &rule.height,
						&rule.refresh, &end) == 3 &&
				 !v[end];
			if (!ok)
				akuten_error(doc, "size is written as 1920x1080@60");
		} else if (strcmp(key, "scale") == 0) {
			rule.scale = atof(v);
			ok = rule.scale > 0;
			if (!ok)
				akuten_error(doc, "scale has to be more than 0");
		} else if (strcmp(key, "x") == 0) {
			rule.x = atoi(v);
		} else if (strcmp(key, "y") == 0) {
			rule.y = atoi(v);
		} else if (strcmp(key, "layout") == 0) {
			free(layout);
			layout = strdup(v);
		} else if (strcmp(key, "master.size") == 0) {
			rule.mfact = atof(v);
		} else if (strcmp(key, "master.count") == 0) {
			rule.nmaster = atoi(v);
		} else {
			rule.rr = atoi(v);
		}
		free(v);
		if (!ok)
			goto fail;
	}
	rule.name = strdup(left);
	rule.layout = layout;
	AKUTEN_APPEND(config->monitor_rules, config->monitor_rules_count, rule);
	return;
fail:
	free(layout);
}

/* The next "1..9" in s */
static const char *akuten_range(const char *s, int32_t *from, int32_t *to,
								int32_t *len) {
	for (; *s; s++)
		if (isdigit((unsigned char)*s)) {
			*len = 0;
			if (sscanf(s, "%4d..%4d%n", from, to, len) == 2 && *len)
				return s;
			s += strspn(s, "0123456789") - 1;
		}
	return NULL;
}

/* s with every range replaced by its number at step, NULL if one is not size
 * numbers long */
static char *akuten_step(const char *s, int32_t step, int32_t size) {
	AkutenText out = {0};
	int32_t from, to, len;
	const char *range;

	while ((range = akuten_range(s, &from, &to, &len))) {
		char number[16];
		if (to - from != size) {
			free(out.s);
			return NULL;
		}
		snprintf(number, sizeof(number), "%d", from + step);
		akuten_put(&out, s, range - s);
		akuten_put(&out, number, strlen(number));
		s = range + len;
	}
	akuten_put(&out, s, strlen(s));
	return out.s;
}

static void akuten_block_line(const AkutenDoc *doc, Config *config,
							  const char *kind, char *left, char *right) {
	if (strcmp(kind, "keys") == 0) {
		akuten_bind_key(doc, config, left, right, "default");
	} else if (strncmp(kind, "keys.", 5) == 0) {
		akuten_bind_key(doc, config, left, right, kind + 5);
	} else if (strcmp(kind, "mouse") == 0) {
		akuten_bind_mouse(doc, config, left, right);
	} else if (strcmp(kind, "scroll") == 0) {
		akuten_bind_scroll(doc, config, left, right);
	} else if (strcmp(kind, "swipe") == 0) {
		akuten_bind_swipe(doc, config, left, right);
	} else if (strcmp(kind, "lid") == 0) {
		akuten_bind_lid(doc, config, left, right);
	} else if (strcmp(kind, "windows") == 0) {
		akuten_window(doc, config, left, right);
	} else if (strcmp(kind, "layers") == 0) {
		akuten_named_rule(doc, config, "layerrule", "layer_name", left, right,
						  akuten_layer_rules, LENGTH(akuten_layer_rules));
	} else if (strcmp(kind, "devices") == 0) {
		akuten_named_rule(doc, config, "devicerule", "name", left, right,
						  akuten_device_rules, LENGTH(akuten_device_rules));
	} else if (strcmp(kind, "monitors") == 0) {
		akuten_monitor(doc, config, left, right);
	} else if (!akuten_workspace(left)) {
		akuten_error(doc, "\"%s\" is not a workspace from 1 to 9", left);
	} else {
		akuten_named_rule(doc, config, "tagrule", "id", left, right,
						  akuten_workspace_rules,
						  LENGTH(akuten_workspace_rules));
	}
}

/* Bindings that the action keymap lists */
static int32_t akuten_bound(const Config *config) {
	return config->key_bindings_count + config->mouse_bindings_count +
		   config->axis_bindings_count + config->gesture_bindings_count;
}

/* Notes a line of a block, with its ranges as they are */
static void akuten_note(Config *config, const AkutenItem *block, char *keys,
						const char *action) {
	char group[256];
	bool mode = strncmp(block->kind, "keys.", 5) == 0;

	if (strcmp(block->kind, "keys") == 0)
		snprintf(group, sizeof(group), "%s", block->name);
	else
		snprintf(group, sizeof(group), "%s (%s%s)", block->name,
				 mode ? "mode " : "", block->kind + (mode ? 5 : 0));
	for (char *s = keys; *s; s++)
		if (*s == '\t')
			*s = ' ';
	bind_list_add(config, group, keys, action);
}

static void akuten_block(AkutenDoc *doc, Config *config,
						 const AkutenItem *item) {
	const char *kind = item->kind;
	bool known = strncmp(kind, "keys.", 5) == 0 && kind[5] &&
				 strlen(kind + 5) < sizeof(keymode.mode);
	bool commands = strcmp(kind, "startup") == 0 || strcmp(kind, "reload") == 0;
	bool ranges = strncmp(kind, "keys", 4) == 0 || strcmp(kind, "workspaces") == 0;
	/* akuten_action and akuten_command take care of the functions in these */
	bool keep = commands || strncmp(kind, "keys", 4) == 0 ||
				strcmp(kind, "mouse") == 0 || strcmp(kind, "scroll") == 0 ||
				strcmp(kind, "swipe") == 0 || strcmp(kind, "lid") == 0;

	for (size_t i = 0; i < LENGTH(akuten_kinds); i++)
		known = known || strcmp(akuten_kinds[i], kind) == 0;
	if (!known) {
		akuten_error(doc, "block %s is of the unknown kind \"%s\"", item->name,
					 kind);
		return;
	}

	for (const char *s = item->value; *s; s += strcspn(s, "\n") + 1) {
		doc->line++;
		char *raw = strndup(s, strcspn(s, "\n"));
		trim_whitespace(raw);
		bool note = !*raw || strncmp(raw, ";;", 2) == 0;
		int32_t errors = akuten_errors;
		char *line = note ? strdup("") : akuten_expand(doc, raw, 0, keep);
		trim_whitespace(line);

		char *right = strstr(line, "->");
		if (note || errors != akuten_errors) {
			/* nothing to do */
		} else if (commands) {
			char *command = akuten_command(doc, line);
			if (errors != akuten_errors)
				free(command);
			else if (strcmp(kind, "startup") == 0)
				AKUTEN_APPEND(config->exec_once, config->exec_once_count,
							  command);
			else
				AKUTEN_APPEND(config->exec, config->exec_count, command);
		} else if (!right) {
			akuten_error(doc, "expected -> in \"%s\"", line);
		} else {
			int32_t from = 0, to = 0, len;
			*right = '\0';
			right += 2;
			trim_whitespace(line);
			trim_whitespace(right);
			ranges = ranges && *line && *right;
			char *keys = strdup(line), *action = strdup(right);
			int32_t bound = akuten_bound(config);
			if (!*line || !*right) {
				akuten_error(doc, "nothing on one side of ->");
			} else if (!ranges || !akuten_range(line, &from, &to, &len)) {
				akuten_block_line(doc, config, kind, line, right);
			} else if (to < from) {
				akuten_error(doc, "%d..%d counts down", from, to);
			} else {
				for (int32_t i = 0; i <= to - from; i++) {
					char *l = akuten_step(line, i, to - from);
					char *r = akuten_step(right, i, to - from);
					if (l && r)
						akuten_block_line(doc, config, kind, l, r);
					else
						akuten_error(doc, "the ranges differ in length");
					bool stop = !l || !r;
					free(l);
					free(r);
					if (stop)
						break;
				}
			}
			if (akuten_bound(config) > bound)
				akuten_note(config, item, keys, action);
			free(keys);
			free(action);
			ranges = strncmp(kind, "keys", 4) == 0 ||
					 strcmp(kind, "workspaces") == 0;
		}
		free(raw);
		free(line);
	}
}

static void akuten_option(AkutenDoc *doc, Config *config,
						  const AkutenItem *item) {
	/* functions are for those who use the variable */
	bool keep = !strchr(item->name, '.');
	int32_t errors = akuten_errors;
	char *value = item->type == AkutenList
					  ? akuten_join(doc, item->value, 0, ",", false, keep)
					  : akuten_expand(doc, item->value, 0, keep);
	trim_whitespace(value);

	if (errors != akuten_errors) {
		/* nothing to do */
	} else if (strncmp(item->name, "env.", 4) == 0 && item->name[4]) {
		ConfigEnv *env = ecalloc(1, sizeof(*env));
		env->type = strdup(item->name + 4);
		env->value = strdup(value);
		AKUTEN_APPEND(config->env, config->env_count, env);
	} else if (!strchr(item->name, '.')) {
		/* a variable, unless someone used the internal name */
		for (size_t i = 0; i < LENGTH(akuten_options); i++)
			if (strcmp(akuten_options[i].classic, item->name) == 0)
				akuten_error(doc, "%s is called %s in this file", item->name,
							 akuten_options[i].name);
	} else {
		const AkutenName *opt =
			akuten_find(akuten_options, LENGTH(akuten_options), item->name);
		char *classic = opt ? akuten_value(doc, opt, value) : NULL;
		if (!opt)
			akuten_error(doc, "unknown option %s", item->name);
		if (classic && *classic)
			parse_option(config, (char *)opt->classic, classic);
		free(classic);
	}
	free(value);
}

/* A later definition replaces an earlier one */
static const AkutenItem *akuten_replaced(const AkutenDoc *doc, int32_t i) {
	const AkutenItem *it = &doc->items[i];
	for (int32_t j = i + 1; j < doc->count; j++)
		if (doc->items[j].type == it->type &&
			strcmp(doc->items[j].name, it->name) == 0)
			return &doc->items[j];
	return NULL;
}

static bool akuten_parse_file(Config *config, const char *path) {
	AkutenDoc doc = {.file = path};

	akuten_errors = 0;
	if (!akuten_read(&doc, path, 0))
		return false;

	/* blocks last: monitors take their defaults from the options */
	for (int32_t blocks = 0; blocks < 2; blocks++) {
		for (int32_t i = 0; i < doc.count; i++) {
			const AkutenItem *it = &doc.items[i], *by;
			if (it->type == AkutenFunction ||
				(it->type == AkutenBlock) != blocks)
				continue;
			doc.file = config_file = it->file;
			doc.line = config_line = it->line;
			if ((by = akuten_replaced(&doc, i))) {
				if (blocks)
					akuten_error(&doc,
								 "block %s is replaced by the one at %s:%d, "
								 "give them different names",
								 it->name, by->file, by->line);
			} else if (blocks) {
				akuten_block(&doc, config, it);
			} else {
				akuten_option(&doc, config, it);
			}
		}
	}
	config_file = NULL;
	akuten_free(&doc);
	return true;
}

/* Reads the file given with -c. Without one, home-manager.AKUTEN, which the
 * Home Manager module writes, and then config.AKUTEN. */
static void akuten_parse_config(Config *config) {
	const char *home = getenv("HOME");
	char path[1024] = "";

	if (cli_config_path) {
		snprintf(path, sizeof(path), "%s", cli_config_path);
	} else {
		if (home) {
			snprintf(path, sizeof(path),
					 "%s/.config/naitre/home-manager.AKUTEN", home);
			if (access(path, F_OK) == 0 && !akuten_parse_file(config, path))
				config_error("cannot read %s: %s", path, strerror(errno));
			snprintf(path, sizeof(path), "%s/.config/naitre/config.AKUTEN",
					 home);
		}
		if (access(path, F_OK) != 0)
			snprintf(path, sizeof(path), "%s/naitre/config.AKUTEN",
					 SYSCONFDIR);
	}
	if (!akuten_parse_file(config, path))
		config_error("cannot read %s: %s", path, strerror(errno));
}
