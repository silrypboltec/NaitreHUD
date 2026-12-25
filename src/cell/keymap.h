/* The action keymap: a block that lists the key bindings of the config. */

static struct {
	uint32_t block; /* id of the block that had the keys before, or 0 */
	bool active;	/* cell_active before */
} cell_keymap_from;

/* Lays out config.bind_list: a title for each group, and the keys in a column
 * of their own. */
static char *cell_keymap_text(const char *list) {
	char *valid = g_utf8_make_valid(list ? list : "", -1);
	char **lines = g_strsplit(valid, "\n", -1);
	GString *out = g_string_new(NULL);
	const char *group = "";
	long width = 0;

	for (int32_t pass = 0; pass < 2; pass++) {
		for (int32_t i = 0; lines[i] && *lines[i]; i++) {
			char **part = g_strsplit(lines[i], "\t", 3);
			long len = g_utf8_strlen(part[1], -1);
			if (pass == 0) {
				width = MAX(width, len);
			} else {
				size_t same = strlen(part[0]);
				if (strncmp(group, part[0], same) || group[same] != '\t')
					g_string_append_printf(out, "%s%s\n", i ? "\n" : "",
										   part[0]);
				group = lines[i];
				g_string_append_printf(out, "  %s%*s  %s\n", part[1],
									   (int)(width - len), "", part[2]);
			}
			g_strfreev(part);
		}
	}
	if (out->len)
		g_string_truncate(out, out->len - 1);
	else
		g_string_append(out, "no key bindings");
	char *text = strdup(out->str);
	g_string_free(out, true);
	g_strfreev(lines);
	g_free(valid);
	return text;
}

/* Gives the keys back to whoever had them. */
static void cell_keymap_close(Cell *cell) {
	bool focused = cell_block_focus == cell;
	cell_free(cell);
	if (focused) {
		Cell *before = cell_by_id(cell_keymap_from.block);
		cell_block_focus = before && !before->client ? before : NULL;
		cell_active = cell_keymap_from.active;
	}
	request_fresh_all_monitors();
}

/* A key while the list has the focus. May free the cell. */
static void cell_keymap_key(Cell *cell, xkb_keysym_t sym) {
	double *scroll = &cell->content.scroll; /* clamped when drawn */

	if (sym == XKB_KEY_Escape) {
		cell_keymap_close(cell);
		return;
	}
	if (sym == XKB_KEY_Up)
		*scroll -= 1;
	else if (sym == XKB_KEY_Down)
		*scroll += 1;
	else if (sym == XKB_KEY_Page_Up)
		*scroll -= cell->keymap;
	else if (sym == XKB_KEY_Page_Down)
		*scroll += cell->keymap;
	else if (sym == XKB_KEY_Home)
		*scroll = 0;
	else if (sym == XKB_KEY_End)
		*scroll = cell_count_lines(cell->content.text);
	else
		return;
	cell_changed(cell);
}

int32_t toggle_keymap(const Arg *arg) {
	Cell *b;

	if (!selmon || locked)
		return 0;
	if (cell_select.cell)
		cell_select_cancel();
	wl_list_for_each(b, &cells, link) {
		if (b->keymap) {
			cell_keymap_close(b);
			return 0;
		}
	}
	cell_keymap_from.block = cell_block_focus ? cell_block_focus->id : 0;
	cell_keymap_from.active = cell_active;
	b = cell_create_block("keymap", cell_keymap_text(config.bind_list));
	/* above fullscreen windows, on every workspace */
	wlr_scene_node_reparent(&b->tree->node, layers[LyrOverlay]);
	b->standalone = true;
	b->mon = selmon;
	b->tags = TAGMASK;
	b->keymap = MAX(1, selmon->w.height * 3 / 4 / cell_line_height());
	b->fit = true;
	cell_changed(b);
	return 0;
}
