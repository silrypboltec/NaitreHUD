/* Cell prompts: a numbered command prompt on the top-left corner of every
 * window, and on blocks. Editing the input line. */
#include "cell.h"
#include "filter.h"
#include "draw.h"
#include "type.h"
#include "job.h"
#include "link.h"
#include "pointer.h"
#include "launch.h"
#include "stow.h"
#include "run.h"
#include "keymap.h"

static uint32_t cell_held[32]; /* keycodes whose release is ours too */

/* ---- input line ---- */

/* Tab and Shift+Tab. True when there was something to do. */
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
	if (sym == XKB_KEY_ISO_Left_Tab) {
		cell->hint = (cell->hint + 1) % h.count;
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

	if (cell->keymap) {
		cell_keymap_key(cell, sym);
		return;
	}
	if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) {
		cell_run(cell);
		return;
	}
	n = xkb_state_key_get_utf8(state, keycode, utf8, sizeof(utf8));
	if ((mods & WLR_MODIFIER_CTRL) && n == 1) {
		if (utf8[0] == CELL_CTRL_C) /* what is shown: output or input */
			cell_copy(cell->box ? cell->out.text
					  : *cell->result ? cell->result
									  : in);
		else if (utf8[0] == CELL_CTRL_V)
			cell_paste(cell, false);
	}
	if (sym == XKB_KEY_Tab || sym == XKB_KEY_ISO_Left_Tab) {
		if (cell_use_hints(cell, sym))
			cell_changed(cell);
		return;
	}
	if (sym == XKB_KEY_Escape) {
		/* first stops or clears the cell, then hands the keys back */
		if (cell->program) {
			cell_stop(cell);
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
	} else if (cell->program) {
		return;
	} else if (sym == XKB_KEY_Up || sym == XKB_KEY_Down) {
		cell_recall(cell, sym == XKB_KEY_Up);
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

/* The cell whose prompt gets the keys, or with term, whose terminal. */
static Cell *cell_key_target(bool term) {
	Client *c = selmon ? selmon->sel : NULL;
	struct wlr_surface *focused = seat->keyboard_state.focused_surface;
	if (c && !cell_has_number(c))
		c = NULL;
	if (cell_active == term || locked || exclusive_focus)
		return NULL;
	/* launchers, popups and the like keep their keyboard focus */
	if (!cell_typing.pending && focused && !(c && focused == client_surface(c)))
		return NULL;
	if (cell_block_focus)
		return cell_block_focus->tree->node.enabled &&
					   (term ? cell_block_focus->term != NULL
							 : cell_prompting(cell_block_focus))
				   ? cell_block_focus
				   : NULL;
	return !term && c && cell_prompting(c->cell) &&
				   (focused || cell_typing.pending)
			   ? cell_get(c)
			   : NULL;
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
	Cell *cell = cell_select.cell ? cell_select.cell : cell_key_target(false);
	Cell *term = cell ? NULL : cell_key_target(true);
	if (!cell && !term)
		return false;
	for (i = 0; i < LENGTH(cell_held); i++) {
		if (!cell_held[i]) {
			cell_held[i] = keycode;
			break;
		}
	}
	if (term)
		cell_term_key(term, kb->xkb_state, keycode, mods);
	else if (!cell_select.cell)
		cell_edit(cell, kb->xkb_state, keycode, mods);
	else if (xkb_state_key_get_one_sym(kb->xkb_state, keycode) ==
			 XKB_KEY_Escape)
		cell_select_cancel();
	return true;
}

static void cell_key_repeat(struct wlr_keyboard *kb, uint32_t keycode,
							uint32_t mods) {
	xkb_keysym_t sym = xkb_state_key_get_one_sym(kb->xkb_state, keycode);
	Cell *cell = cell_select.cell ? NULL : cell_key_target(false);
	Cell *term = cell_select.cell ? NULL : cell_key_target(true);
	if (term)
		cell_term_key(term, kb->xkb_state, keycode, mods);
	/* holding Return must not run a command over and over */
	if (cell && sym != XKB_KEY_Return && sym != XKB_KEY_KP_Enter)
		cell_edit(cell, kb->xkb_state, keycode, mods);
}

/* Fits the windows to title bars that came or went. */
static void cell_bars_changed(void) {
	Client *c;
	wl_list_for_each(c, &clients, link) {
		if (!c->mon || c->iskilling || client_is_unmanaged(c) ||
			!client_surface(c)->mapped)
			continue;
		if (VISIBLEON(c, c->mon))
			resize(c, c->geom, 0);
		else
			client_set_size(c, c->geom.width - 2 * c->bw,
							c->geom.height - 2 * c->bw - cell_bar(c));
	}
	request_fresh_all_monitors();
}

int32_t toggle_cell_prompt(const Arg *arg) {
	Client *c;
	if (cell_select.cell)
		cell_select_cancel();
	cell_prompt_on = !cell_prompt_on;
	cell_active = cell_prompt_on;
	/* a terminal hands its keys to its prompt */
	if (cell_block_focus && !cell_block_focus->term)
		cell_block_focus = NULL;
	wl_list_for_each(c, &clients, link) {
		if (!cell_prompt_on && c->cell)
			c->cell->standalone = false;
	}
	cell_bars_changed();
	cell_forget_programs(); /* new ones may have been installed */
	request_fresh_all_monitors();
	return 0;
}

/* A prompt of its own in the middle of the screen, bound to no window. */
int32_t new_cell_prompt(const Arg *arg) {
	Cell *cell;

	if (!selmon || locked)
		return 0;
	if (cell_select.cell)
		cell_select_cancel();
	cell = cell_create_block("cell", strdup(""));
	cell->standalone = true;
	cell_center_block(cell);
	return 0;
}
