/* Cell prompts: a numbered command prompt on the top-left corner of every
 * window. Running commands and editing the input line. */
#include "cell.h"
#include "filter.h"
#include "draw.h"
#include "type.h"
static void cell_select_start(Cell *cell, const CellPlan *plan);
#include "job.h"
#include "pointer.h"

static uint32_t cell_held[32]; /* keycodes whose release is ours too */

/* ---- commands ---- */

static const char *cell_run_type(const char *args) {
	static char err[64];
	char text[CELL_INPUT_MAX];
	long number;
	const char *msg = cell_parse_type(args, &number, text);
	if (msg)
		return msg;
	Cell *target = cell_by_number(number);
	if (!target) {
		snprintf(err, sizeof(err), "no cell %ld", number);
		return err;
	}
	if (target->client)
		return cell_type_text(target, text);
	char *joined = g_strconcat(target->content.text, text, NULL);
	cell_set_text(target, strdup(joined));
	g_free(joined);
	return NULL;
}

static const char *cell_run_launch(const char *args) {
	static char err[CELL_INPUT_MAX + 32];
	char cmd[CELL_INPUT_MAX], word[CELL_INPUT_MAX];
	const char *msg = cell_parse_launch(args, cmd);
	if (msg)
		return msg;
	/* a plain first word has to be a program; leave the rest to the shell */
	size_t n = strspn(cmd, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
						   "0123456789_.+-/");
	if (n && (!cmd[n] || cmd[n] == ' ')) {
		g_strlcpy(word, cmd, n + 1);
		char *path = g_find_program_in_path(word);
		if (!path) {
			snprintf(err, sizeof(err), "%s: not found", word);
			return err;
		}
		g_free(path);
	}
	spawn_shell(&(Arg){.v = cmd});
	return NULL;
}

/* May free the cell. */
static void cell_run(Cell *cell) {
	const char *cmd = cell->input, *err;
	char msg[64];
	double v;

	g_strstrip(cell->input);
	cell->caret = strlen(cell->input);
	if (!*cmd || cell->job)
		return;
	if (!strcmp(cmd, "exit")) {
		if (!cell->client) {
			cell_free(cell);
			request_fresh_all_monitors();
			return;
		}
		cell->input[0] = '\0';
		cell->result[0] = '\0';
		cell->caret = 0;
		cell_changed(cell);
		pending_kill_client(cell->client);
	} else if (!strcmp(cmd, "capture")) {
		cell_capture(cell);
	} else if (!strncmp(cmd, "filter", 6)) {
		cell_filter_toggle(cell, cmd + 6);
	} else if (!strncmp(cmd, "launch", 6)) {
		err = cell_run_launch(cmd + 6);
		cell_say(cell, err, err ? err : "launched");
	} else if (!strncmp(cmd, "type", 4)) {
		err = cell_run_type(cmd + 4);
		cell_say(cell, err, err ? err : "typed");
	} else if (!strncmp(cmd, "read", 4) || !strncmp(cmd, "pipe", 4)) {
		CellPlan plan;
		if ((err = cell_parse_plan(cmd, &plan)))
			cell_say(cell, true, err);
		else
			cell_plan_start(cell, &plan);
	} else if ((err = cell_eval(cmd, &v))) {
		cell_say(cell, true, err);
	} else {
		snprintf(msg, sizeof(msg), "%.15g", v == 0 ? 0.0 : v);
		cell_say(cell, false, msg);
	}
}

/* ---- input line ---- */

/* Replaces the bytes from start to the caret. */
static void cell_insert(Cell *cell, size_t start, const char *text) {
	size_t n = strlen(text), rest = strlen(cell->input + cell->caret) + 1;
	if (start + n + rest > CELL_INPUT_MAX)
		return;
	memmove(cell->input + start + n, cell->input + cell->caret, rest);
	memcpy(cell->input + start, text, n);
	cell->caret = start + n;
}

/* Tab, Up and Down. True when there was something to do. */
static bool cell_use_hints(Cell *cell, xkb_keysym_t sym) {
	CellHints h;
	if (sym == XKB_KEY_Tab && !*cell->input) {
		if (!cell->list_all) {
			cell->list_all = true;
			cell->hint = 0;
			return true;
		}
	}
	cell_get_hints(cell, &h);
	if (!h.count)
		return false;
	cell->hint = MIN(cell->hint, h.count - 1);
	if (sym == XKB_KEY_Down) {
		cell->hint = (cell->hint + 1) % h.count;
	} else if (sym == XKB_KEY_Up || sym == XKB_KEY_ISO_Left_Tab) {
		cell->hint = (cell->hint + h.count - 1) % h.count;
	} else {
		cell_insert(cell, h.start, h.text[cell->hint]);
		cell->hint = 0;
	}
	return true;
}

/* May free the cell. */
static void cell_edit(Cell *cell, struct xkb_state *state, uint32_t keycode,
					  uint32_t mods) {
	xkb_keysym_t sym = xkb_state_key_get_one_sym(state, keycode);
	char *in = cell->input, *at = in + cell->caret, utf8[16];
	size_t len = strlen(in);
	int32_t n;

	if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) {
		cell_run(cell);
		return;
	}
	if (sym == XKB_KEY_Tab || sym == XKB_KEY_ISO_Left_Tab ||
		sym == XKB_KEY_Up || sym == XKB_KEY_Down) {
		if (cell_use_hints(cell, sym))
			cell_changed(cell);
		return;
	}
	if (sym == XKB_KEY_Escape) {
		/* first stops or clears the cell, then hands the keys back */
		if (cell->job) {
			cell_job_cancel(cell);
			cell_say(cell, false, "cancelled");
			return;
		}
		if (*cell->result || len || cell->box || cell->list_all) {
			cell_drop_box(cell);
			in[0] = '\0';
			cell->caret = 0;
		} else {
			cell_active = false;
		}
	} else if (cell->job) {
		return;
	} else if (sym == XKB_KEY_BackSpace) {
		if (cell->caret)
			cell_insert(cell, g_utf8_prev_char(at) - in, "");
	} else if (sym == XKB_KEY_Delete) {
		if (*at) {
			char *next = g_utf8_next_char(at);
			memmove(at, next, strlen(next) + 1);
		}
	} else if (sym == XKB_KEY_Left) {
		if (cell->caret)
			cell->caret = g_utf8_prev_char(at) - in;
	} else if (sym == XKB_KEY_Right) {
		if (*at)
			cell->caret = g_utf8_next_char(at) - in;
	} else if (sym == XKB_KEY_Home) {
		cell->caret = 0;
	} else if (sym == XKB_KEY_End) {
		cell->caret = len;
	} else {
		/* shortcut: no dead keys/compose or input methods in the prompt */
		n = xkb_state_key_get_utf8(state, keycode, utf8, sizeof(utf8));
		if (n <= 0 || n >= (int32_t)sizeof(utf8) || (uint8_t)utf8[0] < ' ' ||
			utf8[0] == 0x7f ||
			(mods & (WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT | WLR_MODIFIER_LOGO)))
			return;
		if (*cell->result) { /* typing over a result starts a new command */
			in[0] = '\0';
			cell->caret = 0;
		}
		cell_insert(cell, cell->caret, utf8);
	}
	cell->result[0] = '\0';
	cell->list_all = false;
	cell->hint = 0;
	cell_changed(cell);
}

static Cell *cell_key_target(void) {
	Client *c = selmon ? selmon->sel : NULL;
	struct wlr_surface *focused = seat->keyboard_state.focused_surface;
	if (c && !cell_has_number(c))
		c = NULL;
	if (!cell_prompt_on || !cell_active || locked || exclusive_focus)
		return NULL;
	/* launchers, popups and the like keep their keyboard focus */
	if (!cell_typing.pending && focused && !(c && focused == client_surface(c)))
		return NULL;
	if (cell_block_focus)
		return cell_block_focus->tree->node.enabled ? cell_block_focus : NULL;
	return c && (focused || cell_typing.pending) ? cell_get(c) : NULL;
}

static bool cell_key_held(uint32_t keycode) {
	for (size_t i = 0; i < LENGTH(cell_held); i++) {
		if (cell_held[i] == keycode)
			return true;
	}
	return false;
}

/* A key no binding wanted. True when a prompt used it. */
static bool cell_key(struct wlr_keyboard *kb, uint32_t keycode, uint32_t mods,
					 bool pressed) {
	size_t i;

	if (!pressed) { /* releases go to whoever got the press */
		for (i = 0; i < LENGTH(cell_held); i++) {
			if (cell_held[i] == keycode) {
				cell_held[i] = 0;
				return true;
			}
		}
		return false;
	}
	Cell *cell = cell_select.cell ? cell_select.cell : cell_key_target();
	if (!cell)
		return false;
	for (i = 0; i < LENGTH(cell_held); i++) {
		if (!cell_held[i]) {
			cell_held[i] = keycode;
			break;
		}
	}
	if (!cell_select.cell)
		cell_edit(cell, kb->xkb_state, keycode, mods);
	else if (xkb_state_key_get_one_sym(kb->xkb_state, keycode) ==
			 XKB_KEY_Escape)
		cell_select_cancel();
	return true;
}

static void cell_key_repeat(struct wlr_keyboard *kb, uint32_t keycode,
							uint32_t mods) {
	xkb_keysym_t sym = xkb_state_key_get_one_sym(kb->xkb_state, keycode);
	Cell *cell = cell_select.cell ? NULL : cell_key_target();
	/* holding Return must not run a command over and over */
	if (cell && sym != XKB_KEY_Return && sym != XKB_KEY_KP_Enter)
		cell_edit(cell, kb->xkb_state, keycode, mods);
}

int32_t toggle_cell_prompt(const Arg *arg) {
	if (cell_select.cell)
		cell_select_cancel();
	cell_prompt_on = !cell_prompt_on;
	cell_active = cell_prompt_on;
	cell_block_focus = NULL;
	cell_forget_programs(); /* new ones may have been installed */
	request_fresh_all_monitors();
	return 0;
}
