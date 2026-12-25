/* Windows taking each other's place. A window launched in the cell of another
 * replaces it, and one launched from a prompt of its own takes that over. The
 * replaced windows are stowed away: neither in clients nor in fstack, like the
 * terminal of a window that swallowed it, and shown as a small gray picture. */

#define CELL_PREVIEW_W 200
#define CELL_PREVIEW_H 130
#define CELL_PREVIEW_MARGIN 8

/* The picture for the preview, or NULL. */
static cairo_surface_t *cell_shrink(Client *c, double scale) {
	double s;
	cairo_surface_t *img = cell_client_image(c, &s);
	if (!img)
		return NULL;
	double w = cairo_image_surface_get_width(img);
	double h = cairo_image_surface_get_height(img);
	double k = MIN(1, MIN(CELL_PREVIEW_W * scale / w, CELL_PREVIEW_H * scale / h));
	cairo_surface_t *out = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, MAX(1, (int32_t)(w * k)), MAX(1, (int32_t)(h * k)));
	cairo_t *cr = cairo_create(out);
	cairo_scale(cr, k, k);
	cairo_set_source_surface(cr, img, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(img);
	cell_filter_image(out, CELL_FILTER_MONOCHROME);
	return out;
}

/* Keeps the windows of a cell pointing at each other. */
static void cell_relink(Cell *cell) {
	CellStowed *s;
	cell->client->swallowedby = NULL;
	wl_list_for_each(s, &cell->stowed, link) {
		s->client->swallowing = cell->client;
		s->client->swallowedby = NULL;
		cell->client->swallowedby = s->client; /* the last one */
	}
	cell->preview_look = 0;
	cell_changed(cell);
}

static void cell_stow_free(CellStowed *s) {
	wl_list_remove(&s->link);
	if (s->image)
		cairo_surface_destroy(s->image);
	free(s);
}

static CellStowed *cell_stow(Cell *cell, Client *c, bool first) {
	CellStowed *s = ecalloc(1, sizeof(*s));
	s->client = c;
	wl_list_insert(first ? &cell->stowed : cell->stowed.prev, &s->link);
	return s;
}

/* Moves the cell to another window. */
static void cell_move_to(Cell *cell, Client *c) {
	cell_filter_clear(cell);
	cell->client->cell = NULL;
	cell->client = c;
	c->cell = cell;
	cell_read_name(c, cell->name, sizeof(cell->name));
	if (cell->tree)
		wlr_scene_node_reparent(&cell->tree->node, c->scene);
}

/* c has taken the place of the cell's window, which is stowed. */
static void cell_replaced(Cell *cell, Client *c, bool first) {
	Client *old = cell->client, *term = old->swallowedby;
	CellStowed *s;
	Monitor *m = c->mon ? c->mon : old->mon;
	double scale = m ? m->wlr_output->scale : 1;

	/* the terminal a window swallowed can come back as well */
	if (term && wl_list_empty(&cell->stowed)) {
		if (term->cell) {
			wl_list_insert_list(&cell->stowed, &term->cell->stowed);
			wl_list_init(&term->cell->stowed);
			cell_free(term->cell);
		}
		cell_stow(cell, term, false)->image = cell_shrink(term, scale);
	}
	cell_filter_clear(cell);
	s = cell_stow(cell, old, first);
	s->image = cell_shrink(old, scale);
	s->filter = cell->filter;
	cell->filter = CELL_FILTER_NONE;
	cell_move_to(cell, c);
	cell_relink(cell);

	client_set_suspended(old, true);
	old->next_in_stack = old->prev_in_stack = NULL;
	if (grabc == old) {
		grabc = NULL;
		cursor_mode = CurNormal;
	}
	wl_list_for_each(m, &mons, link) {
		if (m->prevsel == old)
			m->prevsel = NULL;
	}
}

/* ---- new windows ---- */

/* Whether the process, or the one that started it, came from this launch. */
static bool cell_launched(CellLaunch *l, Client *c) {
	char path[64], want[48], name[64], *env;
	gsize len;
	bool found = false;

	snprintf(path, sizeof(path), "/proc/%d/environ", (int32_t)c->pid);
	int32_t n = snprintf(want, sizeof(want), CELL_LAUNCH_ENV "=%u", l->id);
	if (c->pid > 0 && g_file_get_contents(path, &env, &len, NULL)) {
		for (char *p = env; p < env + len && !found; p += strlen(p) + 1)
			found = !strncmp(p, want, n + 1);
		g_free(env);
	}
	if (found)
		return true;
	/* opened by an instance that was running already */
	cell_read_name(c, name, sizeof(name));
	size_t same = MIN(strlen(name), strlen(l->name)); /* foot, footclient */
	return same > 2 && !strncmp(name, l->name, same) &&
		   get_now_in_ms() - l->time < CELL_LAUNCH_EXPIRE_MS;
}

/* The cell a new window was launched in, or NULL. Dialogs and splash screens
 * leave it to the main window. */
static Cell *cell_launched_in(Client *c) {
	CellLaunch *l;
	if (client_is_float_type(c))
		return NULL;
	wl_list_for_each(l, &cell_launches, link) {
		if (l->claimed || l->shown || !cell_launched(l, c))
			continue;
		l->claimed = true;
		Cell *cell = cell_by_id(l->cell);
		if (l->fd < 0)
			cell_launch_end(l);
		if (cell && cell_selected(cell))
			cell_active = false; /* the keys go to the window */
		return cell;
	}
	return NULL;
}

/* Lets the window grow out of a block. An empty prompt becomes its own. */
static void cell_grow(Cell *b, Client *c) {
	Monitor *m = cell_block_monitor(b);
	struct wlr_box *g = &c->geom;
	if (!m)
		return;
	c->grow_from = (struct wlr_box){(int32_t)round(b->x), (int32_t)round(b->y),
									b->size.w, b->size.h};
	if (!b->term && !*b->content.text) {
		int32_t bar = cell_bar(c);
		if (cell_block_focus == b)
			cell_block_focus = NULL;
		b->client = c;
		cell_move_to(b, c);
		b->input[0] = b->result[0] = '\0';
		b->caret = 0;
		b->parent = 0;
		g->height += cell_bar(c) - bar;
	}
	g->x = c->grow_from.x;
	g->y = c->grow_from.y;
	if (!is_infinite_layout(m)) {
		g->x = MAX(m->w.x, MIN(g->x, m->w.x + m->w.width - g->width));
		g->y = MAX(m->w.y, MIN(g->y, m->w.y + m->w.height - g->height));
	}
	c->float_geom = *g;
}

/* ---- closed windows ---- */

/* A window is going away. Puts the last stowed one into its cell, to be shown
 * in its place (c->swallowedby). */
static void cell_unmap(Client *c) {
	Client *over = c->swallowing;
	CellStowed *s, *tmp;
	Cell *cell;

	if (over) { /* it was not visible */
		c->mon = over->mon;
		wl_list_for_each(cell, &cells, link) {
			wl_list_for_each_safe(s, tmp, &cell->stowed, link) {
				if (s->client != c)
					continue;
				cell_stow_free(s);
				cell_relink(cell);
			}
		}
		if (over->swallowedby == c) { /* a terminal: leave it what c covered */
			over->swallowedby = c->swallowedby;
			if (c->swallowedby)
				c->swallowedby->swallowing = over;
			if (c->cell && !wl_list_empty(&c->cell->stowed)) {
				cell = cell_get(over);
				wl_list_insert_list(&cell->stowed, &c->cell->stowed);
				wl_list_init(&c->cell->stowed);
				cell_relink(cell);
			}
		}
		c->swallowedby = NULL;
	} else if (c->cell && !wl_list_empty(&c->cell->stowed)) {
		cell = c->cell;
		s = wl_container_of(cell->stowed.prev, s, link);
		Client *next = s->client;
		cell->filter = s->filter;
		cell_stow_free(s);
		cell_move_to(cell, next);
		cell_relink(cell);
		next->swallowing = c; /* until the end of unmapnotify() */
		c->swallowedby = next;
		client_set_suspended(next, false);
	}
	cell_hide(c->cell);
}

/* ---- recover ---- */

/* Swaps the window for the last one it replaced. */
static bool cell_recover(Cell *cell) {
	Client *old = cell->client, *c;
	enum CellFilter filter;
	CellStowed *s;

	if (!old || wl_list_empty(&cell->stowed))
		return false;
	s = wl_container_of(cell->stowed.prev, s, link);
	c = s->client;
	filter = s->filter;
	bool focused = selmon && selmon->sel == old && !cell_block_focus;
	bool active = cell_active;

	cell_stow_free(s);
	cell_relink(cell); /* c is no longer below old */
	c->swallowing = NULL;
	c->mon = old->mon;
	if (old->isfloating && !old->isfullscreen && !old->ismaximizescreen)
		old->float_geom = old->geom;
	swallow(c, old);
	wl_list_remove(&old->link);
	wl_list_remove(&old->flink);
	cell_replaced(cell, c, true);
	cell->filter = filter;

	client_set_suspended(c, false);
	c->animation.tagouting = c->animation.tagouted = c->animation.tagining =
		false;
	c->animation.action = MOVE;
	c->animation.current = c->animainit_geom = old->animation.current;
	c->is_clip_to_hide = old->is_clip_to_hide;
	wlr_scene_node_reparent(&c->scene->node, old->scene->node.parent);
	client_set_fullscreen(c, c->isfullscreen);
	client_set_maximized(c, c->ismaximizescreen);
	resize(c, c->geom, 0);
	arrange(c->mon, false, false);
	wlr_scene_node_set_enabled(&c->scene->node,
							   VISIBLEON(c, c->mon) && !c->isminimized);
	if (focused) {
		focusclient(c, 1);
		cell_active = active;
	}
	Monitor *m;
	wl_list_for_each(m, &mons, link) {
		if (m->sel == old)
			m->sel = c;
		if (m->prevsel == old)
			m->prevsel = NULL;
	}
	return true;
}

/* ---- preview ---- */

static void cell_paint_preview(Cell *cell) {
	CellStowed *s = wl_container_of(cell->stowed.prev, s, link);
	double r = cell->view.scale;
	int32_t more = wl_list_length(&cell->stowed) - 1;
	int32_t iw = s->image ? cairo_image_surface_get_width(s->image) : 0;
	int32_t ih = s->image ? cairo_image_surface_get_height(s->image) : 0;
	int32_t lh = cell_line_height(), tw, th;
	int32_t w = MAX(120, (int32_t)(iw / r)) + 2 * CELL_BORDER;
	int32_t h = MAX(30, (int32_t)(ih / r)) + 2 * CELL_BORDER + lh;
	char name[64], label[96];

	cell_read_name(s->client, name, sizeof(name));
	if (more)
		snprintf(label, sizeof(label), "%s (+%d)", name, more);
	else
		snprintf(label, sizeof(label), "%s", name);

	CellBuffer *b = ecalloc(1, sizeof(*b));
	int32_t pw = (int32_t)ceil(w * r), ph = (int32_t)ceil(h * r);
	b->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	cairo_t *cr = cairo_create(b->surface);
	cairo_scale(cr, r, r);
	cell_rounded(cr, 0, 0, w, h, MIN(border_radius, 8));
	cairo_clip(cr);
	cairo_set_source_rgba(cr, 0.35, 0.35, 0.35, 0.95);
	cairo_paint(cr);
	if (s->image) {
		cairo_save(cr);
		cairo_translate(cr, (w - iw / r) / 2, CELL_BORDER + lh);
		cairo_scale(cr, 1 / r, 1 / r);
		cairo_set_source_surface(cr, s->image, 0, 0);
		cairo_paint_with_alpha(cr, 0.8);
		cairo_restore(cr);
	}
	PangoContext *ctx = pango_cairo_create_context(cr);
	PangoFontDescription *font = cell_font();
	PangoLayout *text = cell_layout(ctx, font, label, &tw, &th);
	pango_layout_set_ellipsize(text, PANGO_ELLIPSIZE_END);
	pango_layout_set_width(text, (w - 2 * CELL_PAD) * PANGO_SCALE);
	cairo_set_source_rgb(cr, 0.85, 0.85, 0.85);
	cairo_move_to(cr, CELL_PAD, 1);
	pango_cairo_show_layout(cr, text);
	g_object_unref(text);
	g_object_unref(ctx);
	pango_font_description_free(font);
	cairo_destroy(cr);
	cairo_surface_flush(b->surface);

	wlr_buffer_init(&b->base, &cell_buffer_impl, pw, ph);
	wlr_scene_buffer_set_buffer(cell->preview, &b->base);
	wlr_buffer_drop(&b->base);
	wlr_scene_buffer_set_dest_size(
		cell->preview, MAX(1, (int32_t)round(w * cell->view.zoom)),
		MAX(1, (int32_t)round(h * cell->view.zoom)));
}

/* In the top right corner of the area, plus where it was moved to. */
static void cell_draw_preview(Cell *cell, int32_t x, int32_t y, int32_t w,
							  int32_t h) {
	double z = cell->view.zoom, look = z * 1000 + cell->view.scale;

	if (wl_list_empty(&cell->stowed)) {
		if (cell->preview)
			wlr_scene_node_destroy(&cell->preview->node);
		cell->preview = NULL;
		return;
	}
	if (!cell->preview) {
		cell->preview = wlr_scene_buffer_create(cell->tree, NULL);
		wlr_scene_node_place_below(&cell->preview->node, &cell->shadow->node);
		cell->preview_look = 0;
	}
	if (cell->preview_look != look)
		cell_paint_preview(cell);
	cell->preview_look = look;

	int32_t margin = (int32_t)round(CELL_PREVIEW_MARGIN * z);
	int32_t right = x + w - margin - cell->preview->dst_width;
	int32_t bottom = h - margin - cell->preview->dst_height;
	wlr_scene_node_set_position(
		&cell->preview->node,
		MAX(x, MIN(right, right + (int32_t)round(cell->px * z))),
		MAX(y, MIN(bottom, y + margin + (int32_t)round(cell->py * z))));
}
