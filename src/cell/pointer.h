/* Mouse handling: clicking prompts, dragging text into applications, moving
 * blocks and selecting regions. */

typedef struct {
	struct wlr_data_source base;
	char *text;
} CellSource;

typedef struct {
	int32_t fd;
	struct wl_event_source *source;
	char *text;
	size_t off;
} CellWrite;

static struct {
	struct wl_listener drop, destroy;
	struct wlr_scene_buffer *icon;
	Cell *cell;
	bool box; /* dragging the cell's box, not a block */
	bool dropped;
} cell_drag;

static struct {
	Cell *cell;
	double dx, dy; /* from the cursor to the block's corner */
	bool preview;  /* moving the preview in a window, not a block */
} cell_move;

static struct {
	Cell *cell;	  /* that waits for it, NULL when not selecting */
	Cell *source; /* to select in, NULL for the whole screen */
	bool dragging;
	double x, y; /* where the drag began */
	struct wlr_box box;
	struct wlr_scene_tree *tree;
	struct wlr_scene_rect *rects[5]; /* fill, then the four edges */
} cell_select;

/* ---- dragging text ---- */

static int32_t cell_write_text(int32_t fd, uint32_t mask, void *data) {
	CellWrite *w = data;
	size_t left = strlen(w->text + w->off);
	ssize_t n = left ? write(fd, w->text + w->off, left) : 0;

	if (n < 0 && (errno == EAGAIN || errno == EINTR))
		return 0;
	if (n > 0 && (size_t)n < left) {
		w->off += n;
		return 0;
	}
	wl_event_source_remove(w->source);
	close(w->fd);
	free(w->text);
	free(w);
	return 0;
}

/* Writes text to fd in the background, then closes it. */
static void cell_write(int32_t fd, const char *text) {
	CellWrite *w = ecalloc(1, sizeof(*w));

	/* the receiver may read slowly: never block the compositor on it */
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	w->fd = fd;
	w->text = strdup(text);
	w->source = wl_event_loop_add_fd(event_loop, fd, WL_EVENT_WRITABLE,
									 cell_write_text, w);
	if (!w->source) {
		close(fd);
		free(w->text);
		free(w);
	}
}

static void cell_source_send(struct wlr_data_source *base, const char *mime,
							 int32_t fd) {
	CellSource *s = wl_container_of(base, s, base);
	cell_write(fd, s->text);
}

static void cell_source_destroy(struct wlr_data_source *base) {
	CellSource *s = wl_container_of(base, s, base);
	free(s->text);
	free(s);
}

static const struct wlr_data_source_impl cell_source_impl = {
	.send = cell_source_send,
	.destroy = cell_source_destroy,
};

/* Offers a copy of text to other clients. */
static CellSource *cell_source_create(const char *text) {
	static const char *const mimes[] = {"text/plain;charset=utf-8",
										"text/plain", "UTF8_STRING", "TEXT",
										"STRING"};
	CellSource *s = ecalloc(1, sizeof(*s));
	wlr_data_source_init(&s->base, &cell_source_impl);
	s->text = strdup(text);
	for (size_t i = 0; i < LENGTH(mimes); i++) {
		char **mime = wl_array_add(&s->base.mime_types, sizeof(*mime));
		if (mime)
			*mime = strdup(mimes[i]);
	}
	return s;
}

/* Puts text into the clipboard. */
static void cell_copy(const char *text) {
	if (*text)
		wlr_seat_set_selection(seat, &cell_source_create(text)->base,
							   wl_display_next_serial(dpy));
}

static void cell_drag_dropped(struct wl_listener *l, void *data) {
	cell_drag.dropped = true;
}

/* Keyboard enter events are suppressed during a drag, so catch up after it. */
static void cell_refocus(void *data) {
	Client *c = NULL;
	if (cell_drag.dropped) /* keep typing where the text went */
		xytonode(cursor->x, cursor->y, NULL, &c, NULL, NULL, NULL);
	focusclient(c ? c : focustop(selmon), 1);
	motionnotify(0, NULL, 0, 0, 0, 0);
}

static void cell_drag_ended(struct wl_listener *l, void *data) {
	Cell *cell = cell_drag.cell;

	wl_list_remove(&cell_drag.drop.link);
	wl_list_remove(&cell_drag.destroy.link);
	wlr_scene_node_destroy(&cell_drag.icon->node);
	cell_drag.cell = NULL;
	if (cell && cell_drag.box) {
		if (cell_drag.dropped)
			cell_drop_box(cell);
		cell_changed(cell); /* else shows the box again */
	}
	if (cell_drag.dropped)
		cell_active = false;
	wl_event_loop_add_idle(event_loop, cell_refocus, NULL);
}

static void cell_start_drag(Cell *cell, bool box,
							struct wlr_pointer_button_event *event) {
	CellText *text = box ? &cell->out : &cell->content;
	/* only consulted for drags without a source, any client will do */
	if (seat->drag || wl_list_empty(&seat->clients))
		return;
	struct wlr_seat_client *sc =
		wl_container_of(seat->clients.next, sc, link);

	CellSource *s = cell_source_create(text->text);
	s->base.actions = WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;

	struct wlr_drag *drag = wlr_drag_create(sc, &s->base, NULL);
	if (!drag) {
		wlr_data_source_destroy(&s->base);
		return;
	}
	cell_drag.cell = cell;
	cell_drag.box = box;
	cell_drag.dropped = false;
	cell_drag.drop.notify = cell_drag_dropped;
	cell_drag.destroy.notify = cell_drag_ended;
	wl_signal_add(&drag->events.drop, &cell_drag.drop);
	wl_signal_add(&drag->events.destroy, &cell_drag.destroy);

	int32_t lines;
	char *shown = cell_visible_text(text, CELL_BOX_LINES, &lines);
	cell_drag.icon = wlr_scene_buffer_create(drag_icon, NULL);
	wlr_scene_node_set_position(&cell_drag.icon->node, 12, 12);
	cell_paint(cell_drag.icon, &(CellPaint){.text = shown,
											.caret = -1,
											.highlight = -1,
											.minw = 60,
											.maxw = CELL_TEXT_W,
											.view = &cell->view});
	g_free(shown);
	if (box)
		wlr_scene_node_set_enabled(&cell->box->node, false);

	/* The seat ends the drag on release of the button it saw pressed last;
	 * without pointer focus no client receives this press. */
	wlr_seat_pointer_notify_clear_focus(seat);
	wlr_seat_pointer_notify_button(seat, event->time_msec, event->button,
								   event->state);
	wlr_seat_start_pointer_drag(seat, drag, wl_display_next_serial(dpy));
	motionnotify(0, NULL, 0, 0, 0, 0);
}

/* ---- selecting a region ---- */

static bool cell_is_selecting(Cell *cell) {
	return cell_select.cell && cell_select.source == cell;
}

static void cell_select_show(struct wlr_box b) {
	const struct wlr_box parts[] = {
		b,
		{b.x, b.y, b.width, 2},
		{b.x, b.y + b.height - 2, b.width, 2},
		{b.x, b.y, 2, b.height},
		{b.x + b.width - 2, b.y, 2, b.height},
	};
	for (size_t i = 0; i < LENGTH(parts); i++) {
		wlr_scene_node_set_position(&cell_select.rects[i]->node, parts[i].x,
									parts[i].y);
		wlr_scene_rect_set_size(cell_select.rects[i], MAX(0, parts[i].width),
								MAX(0, parts[i].height));
	}
}

static struct wlr_box cell_select_area(Cell *source) {
	return source ? cell_screen_box(source) : sgeom;
}

/* In the whole screen when source is NULL. */
static void cell_select_start(Cell *cell, Cell *source) {
	float fill[4], edge[4];
	int32_t x, y;

	if (cell_select.cell) {
		cell_fail(cell, "a region is being selected already");
		return;
	}
	if (source &&
		!wlr_scene_node_coords(source->client ? &source->client->scene->node
											  : &source->tree->node,
							   &x, &y)) {
		cell_fail(cell, "this cell is not visible");
		return;
	}
	cell_select.cell = cell;
	cell_select.source = source;
	cell_select.dragging = false;
	for (size_t i = 0; i < 4; i++) { /* premultiplied */
		edge[i] = i < 3 ? focuscolor[i] : 1;
		fill[i] = edge[i] * 0.15f;
	}
	cell_select.tree = wlr_scene_tree_create(&scene->tree);
	wlr_scene_node_place_below(&cell_select.tree->node,
							   &layers[LyrBlock]->node);
	for (size_t i = 0; i < LENGTH(cell_select.rects); i++)
		cell_select.rects[i] =
			wlr_scene_rect_create(cell_select.tree, 0, 0, i ? edge : fill);
	cell_select_show(cell_select_area(source));
	wlr_seat_pointer_notify_clear_focus(seat);
	wlr_cursor_set_xcursor(cursor, cursor_mgr, "crosshair");
	cell_say(cell, false, "select a region (Escape cancels)");
}

static void cell_select_stop(void) {
	cell_select.cell = NULL;
	wlr_scene_node_destroy(&cell_select.tree->node);
	motionnotify(0, NULL, 0, 0, 0, 0);
	request_fresh_all_monitors();
}

static void cell_select_cancel(void) {
	cell_stop(cell_select.cell);
	cell_say(cell_select.cell, false, "cancelled");
	cell_select_stop();
}

static void cell_select_motion(void) {
	struct wlr_box in = cell_select_area(cell_select.source), b;
	if (!cell_select.dragging)
		return;
	b.x = (int32_t)MIN(cursor->x, cell_select.x);
	b.y = (int32_t)MIN(cursor->y, cell_select.y);
	b.width = (int32_t)fabs(cursor->x - cell_select.x);
	b.height = (int32_t)fabs(cursor->y - cell_select.y);
	if (!wlr_box_intersection(&b, &b, &in))
		b = (struct wlr_box){0};
	cell_select.box = b;
	cell_select_show(b);
}

static void cell_select_finish(void) {
	Cell *cell = cell_select.cell, *source = cell_select.source;
	struct wlr_box in = cell_select_area(source), b = cell_select.box;

	if (b.width < 5 || b.height < 5) {
		cell_select_cancel();
		return;
	}
	if (!source) {
		cell_select_stop();
		cell_capture_screen(cell, &b);
		return;
	}
	double z = cell_zoom(source);
	struct wlr_box region = {(int32_t)((b.x - in.x) / z),
							 (int32_t)((b.y - in.y) / z),
							 (int32_t)ceil(b.width / z),
							 (int32_t)ceil(b.height / z)};
	cell_select_stop();
	CellNode *n = cell_next(cell->program); /* what the region is for */
	if (n->kind == CELL_CAPTURE)
		cell_capture(cell, source, &region, n->clipboard);
	else
		cell_ocr(cell, source, &region);
}

/* ---- events ---- */

static void cell_pointer_forget(Cell *cell) {
	if (cell_drag.cell == cell)
		cell_drag.cell = NULL;
	if (cell_move.cell == cell)
		cell_move.cell = NULL;
	if (cell_linking.from == cell)
		cell_linking.from = NULL;
	if (cell_select.cell &&
		(cell_select.cell == cell || cell_select.source == cell)) {
		wlr_scene_node_destroy(&cell_select.tree->node);
		if (cell_select.cell != cell)
			cell_fail(cell_select.cell, "the window was closed");
		cell_select.cell = NULL;
	}
}

/* Pointer moved. True while a selection or a moving block follows it. */
static bool cell_motion(void) {
	if (cell_select.cell) {
		cell_select_motion();
		return true;
	}
	if (cell_linking.from) { /* drawn up to the cursor */
		request_fresh_all_monitors();
		return true;
	}
	Cell *b = cell_move.cell;
	if (!b)
		return false;
	Monitor *m = xytomon(cursor->x, cursor->y);
	if (cell_move.preview) {
		b->px = (cursor->x + cell_move.dx) / b->view.zoom;
		b->py = (cursor->y + cell_move.dy) / b->view.zoom;
		request_fresh_all_monitors();
	} else if (m) {
		b->parent = 0;
		b->mon = m;
		if (!b->keymap)
			b->tags = m->tagset[m->seltags];
		b->x = cursor->x + cell_move.dx;
		b->y = cursor->y + cell_move.dy;
		if (cell_infinite(b))
			infinite_to_world(m, b->x, b->y, &b->x, &b->y);
		request_fresh_all_monitors();
	}
	return true;
}

static Cell *cell_create_block(const char *name, char *text) {
	Cell *b = cell_create(layers[LyrTop], ++ipc_next_client_id);
	g_strlcpy(b->name, name, sizeof(b->name));
	b->content.text = text;
	cell_block_focus = b;
	cell_active = true;
	return b;
}

/* In the middle of the screen, or beside the ones already there. */
static void cell_center_block(Cell *b) {
	Cell *o;
	int32_t shift = 0;
	wl_list_for_each(o, &cells, link) {
		if (o != b && !o->client && o->standalone)
			shift += 30;
	}
	b->mon = selmon;
	b->tags = selmon->tagset[selmon->seltags];
	b->x = selmon->m.x + (selmon->m.width - CELL_MIN_W) / 2 + shift % 240;
	b->y = selmon->m.y + selmon->m.height / 3 + shift % 240;
	infinite_to_world(selmon, b->x, b->y, &b->x, &b->y);
	cell_changed(b);
}

/* Turns the box into a block of its own, attached below the cell. */
static void cell_promote(Cell *cell) {
	Cell *b = cell_create_block("text", cell->out.text);
	cell->out.text = NULL;
	cell_drop_box(cell);
	b->parent = cell->id;
	b->mon = cell->client ? cell->client->mon : cell->mon;
	b->tags = cell->client ? cell->client->tags : cell->tags;
	cell_changed(cell);
}

static void cell_click_block(Cell *b, struct wlr_pointer_button_event *event,
							 double x, double y) {
	Cell *o;
	wlr_scene_node_raise_to_top(&b->tree->node);
	if (cell_prompting(b)) {
		cell_block_focus = b;
		cell_active = !b->term || b->collapsed || y < b->size.body;
	}
	if (event->button != BTN_LEFT)
		return;
	if ((b->term || *b->content.text) && y < b->size.bar && x > b->size.w - 44) {
		b->collapsed = !b->collapsed;
		cell_changed(b);
	} else if (y < b->size.bar) {
		cell_move.cell = b;
		cell_move.preview = false;
		cell_move.dx = b->tree->node.x - cursor->x;
		cell_move.dy = b->tree->node.y - cursor->y;
	} else if (y >= b->size.body && *b->content.text && !b->collapsed) {
		cell_start_drag(b, false, event);
	}
	wl_list_for_each(o, &cells, link) o->dirty = true;
}

/* The cell drawn at the cursor, and the node of it that was hit. */
static Cell *cell_at_cursor(struct wlr_scene_node **node, double *nx,
							double *ny) {
	Cell *cell;
	*node =
		wlr_scene_node_at(&scene->tree.node, cursor->x, cursor->y, nx, ny);
	wl_list_for_each(cell, &cells, link) {
		if (*node && cell->tree && (*node)->parent == cell->tree)
			return cell;
	}
	return NULL;
}

/* The window or block at the cursor, if its prompt is shown. */
static Cell *cell_under_cursor(void) {
	struct wlr_scene_node *node;
	double nx, ny;
	Client *c = NULL;
	Cell *cell = cell_at_cursor(&node, &nx, &ny);
	if (!cell) {
		xytonode(cursor->x, cursor->y, NULL, &c, NULL, NULL, NULL);
		cell = c && cell_has_number(c) ? cell_get(c) : NULL;
	}
	return cell && cell_prompting(cell) ? cell : NULL;
}

/* A selection, a link or a moving block takes all buttons. */
static bool cell_grabbed_button(struct wlr_pointer_button_event *event) {
	bool pressed = event->state == WL_POINTER_BUTTON_STATE_PRESSED;

	if (cell_move.cell && !pressed) {
		cell_move.cell = NULL;
		cursor_mode = CurNormal;
		motionnotify(0, NULL, 0, 0, 0, 0);
		return true;
	}
	if (cell_linking.from) {
		cell_link_drop(pressed || locked ? NULL : cell_under_cursor());
		cursor_mode = CurNormal;
		motionnotify(0, NULL, 0, 0, 0, 0);
		return true;
	}
	if (!cell_select.cell)
		return false;
	if (locked || (pressed && event->button != BTN_LEFT)) {
		cell_select_cancel();
	} else if (pressed) {
		cell_select.dragging = true;
		cell_select.x = cursor->x;
		cell_select.y = cursor->y;
		cell_select.box = (struct wlr_box){0};
	} else if (cell_select.dragging) {
		cell_select_finish();
	}
	return true;
}

/* A button press no mouse binding wanted. True when a cell used it. */
static bool cell_button(struct wlr_pointer_button_event *event,
						struct wlr_surface *surface, uint32_t mods) {
	struct wlr_scene_node *node;
	double nx, ny;

	if (locked)
		return false;
	if (event->button == BTN_LEFT && CLEANMASK(mods) == WLR_MODIFIER_SHIFT &&
		(cell_linking.from = cell_under_cursor())) {
		wlr_seat_pointer_notify_clear_focus(seat);
		request_fresh_all_monitors();
		return true;
	}
	if (surface) { /* clicked into a window: it gets the keys back */
		cell_block_focus = NULL;
		cell_active = false;
		request_fresh_all_monitors();
		return false;
	}
	Cell *cell = cell_at_cursor(&node, &nx, &ny);
	if (!cell)
		return false;
	bool box = cell->box && node == &cell->box->node;
	bool preview = cell->preview && node == &cell->preview->node;
	if (cell->client) {
		focusclient(cell->client, 1);
		cell_block_focus = NULL;
		cell_active = !preview;
	}
	if (preview && event->button == BTN_LEFT) {
		cell_move.cell = cell;
		cell_move.preview = true;
		cell_move.dx = cell->px * cell->view.zoom - cursor->x;
		cell_move.dy = cell->py * cell->view.zoom - cursor->y;
	} else if (box && event->button == BTN_LEFT)
		cell_start_drag(cell, true, event);
	else if (box && event->button == BTN_RIGHT)
		cell_promote(cell);
	else if (!cell->client && node == &cell->prompt->node)
		cell_click_block(cell, event, nx / cell->view.zoom,
						 ny / cell->view.zoom);
	request_fresh_all_monitors();
	return true;
}

/* The wheel scrolls text longer than its block. */
static bool cell_scroll(struct wlr_pointer_axis_event *event) {
	struct wlr_scene_node *node;
	double nx, ny;

	if (locked || event->orientation != WL_POINTER_AXIS_VERTICAL_SCROLL)
		return false;
	Cell *cell = cell_at_cursor(&node, &nx, &ny);
	if (!cell)
		return false;
	bool box = cell->box && node == &cell->box->node;
	if (!box && cell->client)
		return false;
	if (!box && cell->term)
		cell_term_scroll(cell->term, event->delta / 5);
	else
		(box ? &cell->out : &cell->content)->scroll += event->delta / 5;
	cell_changed(cell);
	return true;
}
