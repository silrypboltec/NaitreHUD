/* ---- type: simulated keyboard input ---- */

#define CELL_TYPE_DELAY_MS 40
#define CELL_TYPE_MAX 2000 /* more could overflow a slow client's socket */

static struct {
	struct wl_event_source *timer;
	uint32_t id;
	bool pending, sent;
	char *text;
} cell_typing;

/* Finds the key (evdev code) and modifiers that produce cp. */
static bool cell_find_key(struct xkb_keymap *km, xkb_layout_index_t layout,
						  uint32_t cp, uint32_t *key, xkb_mod_mask_t *mods) {
	xkb_keysym_t want = cp == '\n'	 ? XKB_KEY_Return
						: cp == '\t' ? XKB_KEY_Tab
									 : XKB_KEY_NoSymbol;
	xkb_mod_index_t lock = xkb_keymap_mod_get_index(km, XKB_MOD_NAME_CAPS);

	for (xkb_keycode_t kc = xkb_keymap_min_keycode(km);
		 kc <= xkb_keymap_max_keycode(km); kc++) {
		xkb_layout_index_t n = xkb_keymap_num_layouts_for_key(km, kc);
		if (!n)
			continue;
		xkb_layout_index_t l = layout % n;
		xkb_level_index_t levels = xkb_keymap_num_levels_for_key(km, kc, l);
		for (xkb_level_index_t lv = 0; lv < levels; lv++) {
			const xkb_keysym_t *syms;
			xkb_mod_mask_t masks[16];
			if (xkb_keymap_key_get_syms_by_level(km, kc, l, lv, &syms) != 1)
				continue;
			if (want ? syms[0] != want : xkb_keysym_to_utf32(syms[0]) != cp)
				continue;
			size_t count = xkb_keymap_key_get_mods_for_level(
				km, kc, l, lv, masks, LENGTH(masks));
			for (size_t i = 0; i < count; i++) {
				if (lock != XKB_MOD_INVALID && (masks[i] & (1u << lock)))
					continue;
				*key = kc - 8;
				*mods = masks[i];
				return true;
			}
		}
	}
	return false;
}

static void cell_send_text(const char *text) {
	struct wlr_keyboard *kb = &kb_group->wlr_group->keyboard;
	xkb_layout_index_t layout =
		xkb_state_serialize_layout(kb->xkb_state, XKB_STATE_LAYOUT_EFFECTIVE);
	struct wlr_keyboard_modifiers m = {.group = layout};
	struct timespec now;
	uint32_t key;
	xkb_mod_mask_t mods;

	wlr_seat_set_keyboard(seat, kb);
	wlr_seat_keyboard_notify_modifiers(seat, &m);
	for (const char *p = text; *p; p = g_utf8_next_char(p)) {
		if (!cell_find_key(kb->keymap, layout, g_utf8_get_char(p), &key, &mods))
			continue;
		if (mods != m.depressed) {
			m.depressed = mods;
			wlr_seat_keyboard_notify_modifiers(seat, &m);
		}
		clock_gettime(CLOCK_MONOTONIC, &now);
		uint32_t ms = now.tv_sec * 1000 + now.tv_nsec / 1000000;
		wlr_seat_keyboard_notify_key(seat, ms, key,
									 WL_KEYBOARD_KEY_STATE_PRESSED);
		wlr_seat_keyboard_notify_key(seat, ms, key,
									 WL_KEYBOARD_KEY_STATE_RELEASED);
	}
	wlr_seat_keyboard_notify_modifiers(seat, &kb->modifiers);
}

static void cell_enter(Client *c) {
	wlr_seat_set_keyboard(seat, &kb_group->wlr_group->keyboard);
	/* no pressed keys: Return is usually still down from the prompt */
	wlr_seat_keyboard_notify_enter(
		seat, client_surface(c), NULL, 0,
		&kb_group->wlr_group->keyboard.modifiers);
	client_activate_surface(client_surface(c), 1);
}

/* Focus the target, type, give the focus back. The pauses let X11 windows
 * follow, whose focus travels on a different connection than the keys. */
static int32_t cell_type_step(void *data) {
	Cell *target = cell_by_id(cell_typing.id);
	Client *c = target ? target->client : NULL;
	Client *sel = selmon ? selmon->sel : NULL;

	if (!locked && c && !cell_typing.sent) {
		cell_typing.sent = true;
		if (seat->keyboard_state.focused_surface == client_surface(c))
			cell_send_text(cell_typing.text);
		wl_event_source_timer_update(cell_typing.timer, CELL_TYPE_DELAY_MS);
		return 0;
	}
	cell_typing.pending = false;
	g_free(cell_typing.text);
	cell_typing.text = NULL;
	if (locked || exclusive_focus)
		return 0;
	if (c && c != sel)
		client_activate_surface(client_surface(c), 0);
	if (sel && cell_has_number(sel))
		cell_enter(sel);
	return 0;
}

/* Types text into a window. Returns an error message or NULL. */
static const char *cell_type_text(Cell *target, const char *text) {
	struct wlr_keyboard *kb = &kb_group->wlr_group->keyboard;
	static char err[64];
	uint32_t key;
	xkb_mod_mask_t mods;

	if (cell_typing.pending)
		return "still typing";
	if (strlen(text) > CELL_TYPE_MAX)
		return "too long to type, drag it instead";
	xkb_layout_index_t layout =
		xkb_state_serialize_layout(kb->xkb_state, XKB_STATE_LAYOUT_EFFECTIVE);
	/* shortcut: limited to characters of the current keyboard layout, needs a
	 * generated keymap when text from elsewhere has to be typed */
	for (const char *p = text; *p; p = g_utf8_next_char(p)) {
		if (!cell_find_key(kb->keymap, layout, g_utf8_get_char(p), &key,
						   &mods)) {
			snprintf(err, sizeof(err), "no key for \"%.*s\" in this layout",
					 (int32_t)(g_utf8_next_char(p) - p), p);
			return err;
		}
	}

	if (!cell_typing.timer)
		cell_typing.timer =
			wl_event_loop_add_timer(event_loop, cell_type_step, NULL);
	cell_typing.id = target->id;
	cell_typing.text = g_strdup(text);
	cell_typing.pending = true;
	cell_typing.sent = false;
	cell_enter(target->client);
	wl_event_source_timer_update(cell_typing.timer, CELL_TYPE_DELAY_MS);
	return NULL;
}
