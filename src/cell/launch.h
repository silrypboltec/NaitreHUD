/* Programs started with launch(). Each gets a terminal: one that turns out to
 * be interactive, such as a shell, is shown in a block. Windows are matched to
 * the cell they were launched in, see stow.h. */
#include <pty.h>
#include <termios.h>
#include <vterm.h>

#define CELL_TERM_COLS 80
#define CELL_TERM_ROWS 24
#define CELL_TERM_HISTORY 2000 /* lines */
#define CELL_LAUNCH_IDLE_MS 300
#define CELL_LAUNCH_EXPIRE_MS 15000 /* for matching windows by name */
#define CELL_LAUNCH_ENV "NAITRE_LAUNCH"

struct CellLaunch {
	struct wl_list link; /* cell_launches */
	uint32_t id;		 /* also in the program's environment */
	uint32_t cell;		 /* it was started in */
	uint32_t time;
	char name[64];
	bool claimed; /* its window was found */

	pid_t pid;
	int32_t fd; /* the terminal, -1 once the program is gone */
	struct wl_event_source *source, *timer;
	GString *out; /* keys the program did not read yet */

	Cell *shown; /* block of an interactive program */
	VTerm *vt;
	VTermScreen *screen;
	GPtrArray *history; /* lines scrolled off the top */
	VTermPos cursor;
	bool cursor_hidden, altscreen;
};

/* Readable on the dark background, unlike the usual blue. */
static const uint32_t cell_term_palette[16] = {
	0x2a2c26, 0xd9665b, 0x8fbf6a, 0xd9b45b, 0x6fa3dc, 0xc08ad0,
	0x6cc3c0, 0xd6d6cc, 0x73766a, 0xf08478, 0xaadb84, 0xf2d07c,
	0x92bff2, 0xdaa8e8, 0x8fe0dc, 0xf7f7ee,
};

static struct wl_list cell_launches = {&cell_launches, &cell_launches};

/* ---- the program ---- */

/* Forgets the launch; a program shown in a block is ended. */
static void cell_launch_end(CellLaunch *l) {
	if (l->shown) {
		l->shown->term = NULL;
		if (l->fd >= 0) {
			pid_t front = tcgetpgrp(l->fd);
			kill(-l->pid, SIGTERM);
			if (front > 1 && front != l->pid)
				kill(-front, SIGTERM);
		}
	}
	if (l->source)
		wl_event_source_remove(l->source);
	if (l->fd >= 0)
		close(l->fd);
	wl_event_source_remove(l->timer);
	wl_list_remove(&l->link);
	g_string_free(l->out, true);
	g_ptr_array_free(l->history, true);
	vterm_free(l->vt);
	free(l);
}

static void cell_launch_flush(CellLaunch *l) {
	ssize_t n = l->fd >= 0 && l->out->len
					? write(l->fd, l->out->str, l->out->len)
					: 0;
	if (n > 0)
		g_string_erase(l->out, 0, n);
	if (l->source)
		wl_event_source_fd_update(l->source,
								  WL_EVENT_READABLE |
									  (l->out->len ? WL_EVENT_WRITABLE : 0));
}

/* Input for the program, as if typed. */
static void cell_launch_send(CellLaunch *l, const char *text, size_t len) {
	if (l->fd < 0 || l->out->len > CELL_OUTPUT_MAX)
		return;
	g_string_append_len(l->out, text, len);
	cell_launch_flush(l);
}

/* Line breaks become Return. */
static void cell_launch_type(CellLaunch *l, const char *text) {
	char *keys = g_strdup(text);
	g_strdelimit(keys, "\n", '\r');
	cell_launch_send(l, keys, strlen(keys));
	g_free(keys);
}

/* ---- the terminal ---- */

static void cell_term_reply(const char *s, size_t len, void *user) {
	cell_launch_send(user, s, len);
}

static int cell_term_moved(VTermPos pos, VTermPos old, int visible,
						   void *user) {
	((CellLaunch *)user)->cursor = pos;
	return 1;
}

static int cell_term_prop(VTermProp prop, VTermValue *val, void *user) {
	CellLaunch *l = user;
	if (prop == VTERM_PROP_CURSORVISIBLE)
		l->cursor_hidden = !val->boolean;
	else if (prop == VTERM_PROP_ALTSCREEN)
		l->altscreen = val->boolean;
	return 1;
}

static void cell_term_add(GString *line, const VTermScreenCell *c) {
	if (!c->chars[0])
		g_string_append_c(line, ' ');
	for (int32_t i = 0; i < VTERM_MAX_CHARS_PER_CELL && c->chars[i]; i++) {
		if (g_unichar_validate(c->chars[i]))
			g_string_append_unichar(line, c->chars[i]);
	}
}

static int cell_term_push(int cols, const VTermScreenCell *cells, void *user) {
	CellLaunch *l = user;
	GString *line = g_string_new(NULL);
	for (int32_t x = 0; x < cols; x += MAX(1, cells[x].width))
		cell_term_add(line, &cells[x]);
	g_ptr_array_add(l->history, g_strchomp(g_string_free(line, false)));
	if (l->history->len > CELL_TERM_HISTORY)
		g_ptr_array_remove_range(l->history, 0, CELL_TERM_HISTORY / 4);
	else if (l->shown && l->shown->content.scroll > 0)
		l->shown->content.scroll++; /* stay at the same line */
	return 1;
}

static const VTermScreenCallbacks cell_term_callbacks = {
	.movecursor = cell_term_moved,
	.settermprop = cell_term_prop,
	.sb_pushline = cell_term_push,
};

static void cell_term_color(PangoAttrList *attrs, bool back, uint16_t r,
							uint16_t g, uint16_t b, guint from, guint to) {
	PangoAttribute *a =
		back ? pango_attr_background_new(r * 257, g * 257, b * 257)
			 : pango_attr_foreground_new(r * 257, g * 257, b * 257);
	a->start_index = from;
	a->end_index = to;
	pango_attr_list_insert(attrs, a);
}

static void cell_term_style(CellLaunch *l, PangoAttrList *attrs,
							VTermScreenCell *c, guint from, guint to) {
	bool fg = !VTERM_COLOR_IS_DEFAULT_FG(&c->fg);
	bool bg = !VTERM_COLOR_IS_DEFAULT_BG(&c->bg);
	VTermColor front = c->fg, back = c->bg;
	PangoAttribute *a = NULL;

	vterm_screen_convert_color_to_rgb(l->screen, &front);
	vterm_screen_convert_color_to_rgb(l->screen, &back);
	if (!fg)
		vterm_color_rgb(&front, 242, 242, 230);
	if (!bg)
		vterm_color_rgb(&back, 18, 20, 15);
	if (c->attrs.reverse) {
		VTermColor swap = front;
		front = back;
		back = swap;
		fg = bg = true;
	}
	if (fg)
		cell_term_color(attrs, false, front.rgb.red, front.rgb.green,
						front.rgb.blue, from, to);
	if (bg)
		cell_term_color(attrs, true, back.rgb.red, back.rgb.green,
						back.rgb.blue, from, to);
	for (int32_t i = 0; i < 3; i++) {
		if (i == 0 && c->attrs.bold)
			a = pango_attr_weight_new(PANGO_WEIGHT_BOLD);
		else if (i == 1 && c->attrs.italic)
			a = pango_attr_style_new(PANGO_STYLE_ITALIC);
		else if (i == 2 && c->attrs.underline)
			a = pango_attr_underline_new(PANGO_UNDERLINE_SINGLE);
		else
			continue;
		a->start_index = from;
		a->end_index = to;
		pango_attr_list_insert(attrs, a);
	}
}

/* The visible lines. With p they are padded to the full width, and it receives
 * the colors and the cursor. */
static char *cell_term_text(Cell *cell, CellPaint *p) {
	CellLaunch *l = cell->term;
	GString *text = g_string_new(NULL);
	int32_t back, old = l->history->len;

	cell->content.scroll = MAX(0, MIN(cell->content.scroll, old));
	back = (int32_t)cell->content.scroll;
	if (p) {
		p->attrs = pango_attr_list_new();
		p->cols = CELL_TERM_COLS;
		p->col = MIN(l->cursor.col, CELL_TERM_COLS - 1);
		p->row = l->cursor_hidden || l->cursor.row + back >= CELL_TERM_ROWS
					 ? -1
					 : l->cursor.row + back;
	}
	for (int32_t i = 0; i < CELL_TERM_ROWS; i++) {
		gsize start = text->len;
		if (i)
			g_string_append_c(text, '\n');
		if (i < back) {
			g_string_append(text,
							g_ptr_array_index(l->history, old - back + i));
			continue;
		}
		VTermPos pos = {.row = i - back};
		VTermScreenCell c;
		while (pos.col < CELL_TERM_COLS) {
			gsize from = text->len;
			if (!vterm_screen_get_cell(l->screen, pos, &c))
				break;
			cell_term_add(text, &c);
			if (p)
				cell_term_style(l, p->attrs, &c, from, text->len);
			pos.col += MAX(1, c.width);
		}
		while (!p && text->len > start + (i > 0) &&
			   text->str[text->len - 1] == ' ')
			g_string_truncate(text, text->len - 1);
	}
	char *ret = g_string_free(text, false);
	return p ? ret : g_strchomp(ret);
}

/* Down for positive numbers. Pagers and the like get arrow keys. */
static void cell_term_scroll(CellLaunch *l, double lines) {
	if (!l->altscreen) {
		l->shown->content.scroll -= lines;
		return;
	}
	for (int32_t i = 0; i < (int32_t)ceil(fabs(lines)); i++)
		vterm_keyboard_key(l->vt, lines < 0 ? VTERM_KEY_UP : VTERM_KEY_DOWN,
						   VTERM_MOD_NONE);
}

/* ---- finding out what it is ---- */

/* It wants keys instead of lines or hides a password, or it stopped behind a
 * question. */
static bool cell_launch_asks(CellLaunch *l) {
	struct termios t;
	if (l->fd < 0)
		return false;
	if (tcgetattr(l->fd, &t) == 0 && (t.c_lflag & (ICANON | ECHO)) !=
										 (ICANON | ECHO))
		return true;
	return l->cursor.col > 0;
}

/* In the prompt it was launched from, or in a block below the window. */
static void cell_launch_show(CellLaunch *l) {
	Cell *from = cell_by_id(l->cell), *focus = cell_block_focus, *b = from;
	bool active = cell_active, follow = !from || cell_selected(from);

	if (!from || from->client || from->term || *from->content.text) {
		b = cell_create_block(l->name, strdup(""));
		b->temporary = b->standalone = true;
		if (from) {
			b->parent = from->id;
			b->mon = from->client ? from->client->mon : from->mon;
			b->tags = from->client ? from->client->tags : from->tags;
		} else {
			cell_center_block(b);
		}
	} else {
		g_strlcpy(b->name, l->name, sizeof(b->name));
		b->collapsed = false;
	}
	b->term = l;
	b->fit = true;
	b->content.scroll = 0;
	l->shown = b;
	/* its keys go to the program, unless something else was focused since */
	cell_block_focus = follow ? b : focus;
	cell_active = follow ? false : active;
	if (from) {
		cell_say(from, false, "");
		if (from == b)
			from->input[0] = from->caret = 0;
	}
	cell_changed(b);
}

static int32_t cell_launch_tick(void *data) {
	CellLaunch *l = data;
	uint32_t age = get_now_in_ms() - l->time;

	if (!l->claimed && !l->shown && cell_launch_asks(l))
		cell_launch_show(l);
	if (l->fd < 0 && age >= CELL_LAUNCH_EXPIRE_MS)
		cell_launch_end(l);
	return 0;
}

/* The program and everything it started are gone. */
static void cell_launch_exited(CellLaunch *l) {
	Cell *b = l->shown;
	char msg[96];

	wl_event_source_remove(l->source);
	l->source = NULL;
	close(l->fd);
	l->fd = -1;
	if (b) {
		cell_launch_end(l);
		if (b->temporary) {
			cell_free(b);
			request_fresh_all_monitors();
			return;
		}
		snprintf(msg, sizeof(msg), "%s ended", b->name);
		g_strlcpy(b->name, "cell", sizeof(b->name));
		cell_active = cell_active || cell_block_focus == b;
		cell_say(b, false, msg);
	} else if (l->claimed) {
		cell_launch_end(l);
	} else { /* it may have asked a running instance for the window */
		wl_event_source_timer_update(l->timer, CELL_LAUNCH_EXPIRE_MS);
	}
}

static int32_t cell_launch_event(int32_t fd, uint32_t mask, void *data) {
	CellLaunch *l = data;
	char buf[16384];

	if (mask & WL_EVENT_WRITABLE)
		cell_launch_flush(l);
	if (!(mask & (WL_EVENT_READABLE | WL_EVENT_HANGUP | WL_EVENT_ERROR)))
		return 0;
	ssize_t n = read(fd, buf, sizeof(buf));
	if (n < 0 && (errno == EINTR || errno == EAGAIN))
		return 0;
	if (n <= 0) {
		cell_launch_exited(l);
		return 0;
	}
	if (l->claimed)
		return 0; /* log messages of an application */
	vterm_input_write(l->vt, buf, n);
	if (l->shown)
		cell_changed(l->shown);
	else
		wl_event_source_timer_update(l->timer, CELL_LAUNCH_IDLE_MS);
	return 0;
}

/* Returns an error message or NULL. */
static const char *cell_run_launch(Cell *cell, const char *cmd) {
	static char err[CELL_INPUT_MAX + 32];
	static uint32_t serial;
	struct winsize size = {.ws_row = CELL_TERM_ROWS, .ws_col = CELL_TERM_COLS};
	char word[CELL_INPUT_MAX] = "", id[16];
	int32_t fd;

	cmd += strspn(cmd, " \t\n");
	if (!*cmd)
		return "nothing to launch";
	/* a plain first word has to be a program; leave the rest to the shell */
	size_t n = strspn(cmd, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
						   "0123456789_.+-/");
	if (n && n < sizeof(word) && (!cmd[n] || cmd[n] == ' ')) {
		g_strlcpy(word, cmd, n + 1);
		char *path = g_find_program_in_path(word);
		if (!path) {
			snprintf(err, sizeof(err), "%s: not found", word);
			return err;
		}
		g_free(path);
	}

	snprintf(id, sizeof(id), "%u", ++serial);
	pid_t pid = forkpty(&fd, NULL, NULL, &size);
	if (pid < 0)
		return strerror(errno);
	if (pid == 0) {
		/* applications outlive the shell that started them */
		signal(SIGHUP, SIG_IGN);
		setenv(CELL_LAUNCH_ENV, id, 1);
		setenv("TERM", "xterm-256color", 1);
		setenv("COLORTERM", "truecolor", 1);
		execlp("sh", "sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, O_NONBLOCK);

	CellLaunch *l = ecalloc(1, sizeof(*l));
	l->id = serial;
	l->cell = cell->id;
	l->time = get_now_in_ms();
	g_strlcpy(l->name, *word ? strrchr(word, '/') ? strrchr(word, '/') + 1 : word
							 : "sh",
			  sizeof(l->name));
	l->pid = pid;
	l->fd = fd;
	l->out = g_string_new(NULL);
	l->history = g_ptr_array_new_with_free_func(g_free);
	l->vt = vterm_new(CELL_TERM_ROWS, CELL_TERM_COLS);
	vterm_set_utf8(l->vt, 1);
	vterm_output_set_callback(l->vt, cell_term_reply, l);
	l->screen = vterm_obtain_screen(l->vt);
	vterm_screen_set_callbacks(l->screen, &cell_term_callbacks, l);
	vterm_screen_enable_altscreen(l->screen, 1);
	for (int32_t i = 0; i < 16; i++) {
		VTermColor color;
		uint32_t rgb = cell_term_palette[i];
		vterm_color_rgb(&color, rgb >> 16, (rgb >> 8) & 0xff, rgb & 0xff);
		vterm_state_set_palette_color(vterm_obtain_state(l->vt), i, &color);
	}
	vterm_screen_reset(l->screen, 1);
	l->timer = wl_event_loop_add_timer(event_loop, cell_launch_tick, l);
	l->source = wl_event_loop_add_fd(event_loop, fd, WL_EVENT_READABLE,
									 cell_launch_event, l);
	wl_list_insert(&cell_launches, &l->link);
	return NULL;
}

/* ---- keyboard ---- */

/* A key for the program. */
static void cell_term_key(Cell *cell, struct xkb_state *state,
						  uint32_t keycode, uint32_t mods) {
	static const struct {
		xkb_keysym_t sym;
		VTermKey key;
	} keys[] = {
		{XKB_KEY_Return, VTERM_KEY_ENTER},
		{XKB_KEY_KP_Enter, VTERM_KEY_ENTER},
		{XKB_KEY_Tab, VTERM_KEY_TAB},
		{XKB_KEY_ISO_Left_Tab, VTERM_KEY_TAB},
		{XKB_KEY_BackSpace, VTERM_KEY_BACKSPACE},
		{XKB_KEY_Escape, VTERM_KEY_ESCAPE},
		{XKB_KEY_Up, VTERM_KEY_UP},
		{XKB_KEY_Down, VTERM_KEY_DOWN},
		{XKB_KEY_Left, VTERM_KEY_LEFT},
		{XKB_KEY_Right, VTERM_KEY_RIGHT},
		{XKB_KEY_Insert, VTERM_KEY_INS},
		{XKB_KEY_Delete, VTERM_KEY_DEL},
		{XKB_KEY_Home, VTERM_KEY_HOME},
		{XKB_KEY_End, VTERM_KEY_END},
		{XKB_KEY_Page_Up, VTERM_KEY_PAGEUP},
		{XKB_KEY_Page_Down, VTERM_KEY_PAGEDOWN},
	};
	CellLaunch *l = cell->term;
	xkb_keysym_t sym = xkb_state_key_get_one_sym(state, keycode);
	VTermModifier mod =
		(mods & WLR_MODIFIER_SHIFT ? VTERM_MOD_SHIFT : 0) |
		(mods & WLR_MODIFIER_CTRL ? VTERM_MOD_CTRL : 0) |
		(mods & WLR_MODIFIER_ALT ? VTERM_MOD_ALT : 0);
	char utf8[16];

	int32_t n = xkb_state_key_get_utf8(state, keycode, utf8, sizeof(utf8));
	if ((mods & WLR_MODIFIER_CTRL) && (mods & WLR_MODIFIER_SHIFT) && n == 1 &&
		(utf8[0] == CELL_CTRL_C || utf8[0] == CELL_CTRL_V)) {
		if (utf8[0] == CELL_CTRL_V) {
			cell_paste(cell, true);
			return;
		}
		char *text = cell_term_text(cell, NULL);
		cell_copy(text);
		g_free(text);
		return;
	}
	cell->content.scroll = 0;
	cell_changed(cell);
	for (size_t i = 0; i < LENGTH(keys); i++) {
		if (keys[i].sym == sym) {
			vterm_keyboard_key(l->vt, keys[i].key, mod);
			return;
		}
	}
	if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F12) {
		vterm_keyboard_key(l->vt, VTERM_KEY_FUNCTION(sym - XKB_KEY_F1 + 1),
						   mod);
		return;
	}
	if (n <= 0 || n >= (int32_t)sizeof(utf8) || (mods & WLR_MODIFIER_LOGO))
		return;
	if (mods & WLR_MODIFIER_ALT)
		cell_launch_send(l, "\x1b", 1);
	cell_launch_send(l, utf8, n);
}
