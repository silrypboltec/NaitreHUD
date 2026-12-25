/* Painting cells. */

#define CELL_FONT "monospace"
#define CELL_FONT_PX 16
#define CELL_PAD 6
#define CELL_BORDER 2
#define CELL_MIN_W 300
#define CELL_TEXT_W 840
#define CELL_BOX_LINES 8
#define CELL_BLOCK_LINES 18
#define CELL_LINE_CHARS 200

typedef struct {
	struct wlr_buffer base;
	cairo_surface_t *surface;
} CellBuffer;

/* Title row, input line and text, each left out when NULL. */
typedef struct {
	const char *title, *button, *input, *text;
	int32_t caret;	   /* byte offset into input, -1 for none */
	int32_t highlight; /* line of text, -1 for none */
	PangoAttrList *attrs; /* set for a terminal, whose lines are never cut */
	int32_t cols, col, row; /* of a terminal and its cursor, row -1 for none */
	int32_t minw, maxw;
	bool failed;
	enum CellFilter filter;
	const CellView *view;
	cairo_surface_t **image; /* receives a reference to the picture */
} CellPaint;

static void cell_buffer_destroy(struct wlr_buffer *base) {
	CellBuffer *b = wl_container_of(base, b, base);
	wlr_buffer_finish(base);
	cairo_surface_destroy(b->surface);
	free(b);
}

static bool cell_buffer_begin(struct wlr_buffer *base, uint32_t flags,
							  void **data, uint32_t *format, size_t *stride) {
	CellBuffer *b = wl_container_of(base, b, base);
	if (flags & WLR_BUFFER_DATA_PTR_ACCESS_WRITE)
		return false;
	*data = cairo_image_surface_get_data(b->surface);
	*stride = cairo_image_surface_get_stride(b->surface);
	*format = DRM_FORMAT_ARGB8888;
	return true;
}

static void cell_buffer_end(struct wlr_buffer *base) {}

static const struct wlr_buffer_impl cell_buffer_impl = {
	.destroy = cell_buffer_destroy,
	.begin_data_ptr_access = cell_buffer_begin,
	.end_data_ptr_access = cell_buffer_end,
};

static void cell_rounded(cairo_t *cr, double x, double y, double w, double h,
						 double r) {
	r = MIN(MAX(r, 0), MIN(w, h) / 2);
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
	cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
	cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
	cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
	cairo_close_path(cr);
}

/* The dark, outlined inset behind the input and the text. Clips to it. */
static void cell_inset(cairo_t *cr, double x, double y, double w, double h,
					   double radius) {
	cell_rounded(cr, x + 0.5, y + 0.5, w - 1, h - 1, radius - 4);
	cairo_set_source_rgba(cr, 0.07, 0.08, 0.06, 0.9);
	cairo_fill_preserve(cr);
	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_rectangle(cr, x + 2, y, MAX(0, w - 4), h);
	cairo_clip(cr);
}

static PangoLayout *cell_layout(PangoContext *ctx, PangoFontDescription *font,
								const char *text, int32_t *w, int32_t *h) {
	PangoLayout *l = pango_layout_new(ctx);
	pango_layout_set_font_description(l, font);
	pango_layout_set_text(l, text && *text ? text : " ", -1);
	pango_layout_get_pixel_size(l, w, h);
	return l;
}

static PangoFontDescription *cell_font(void) {
	PangoFontDescription *font = pango_font_description_from_string(CELL_FONT);
	pango_font_description_set_absolute_size(font, CELL_FONT_PX * PANGO_SCALE);
	return font;
}

static int32_t cell_line_height(void) {
	PangoContext *ctx =
		pango_font_map_create_context(pango_cairo_font_map_get_default());
	PangoFontDescription *font = cell_font();
	int32_t w, h;
	g_object_unref(cell_layout(ctx, font, NULL, &w, &h));
	pango_font_description_free(font);
	g_object_unref(ctx);
	return h;
}

/* The cursor of a prompt or terminal; hollow while the keys go elsewhere. */
static void cell_paint_cursor(cairo_t *cr, double x, double y, double w,
							  double h, bool active) {
	if (active) {
		cairo_rectangle(cr, x, y, w, h);
		cairo_fill(cr);
	} else {
		cairo_set_line_width(cr, 1);
		cairo_rectangle(cr, x + 0.5, y + 1.5, h * 0.45, h - 3);
		cairo_stroke(cr);
	}
}

/* The input line, in a field with its top left corner at x, y. */
static void cell_paint_input(cairo_t *cr, const CellPaint *p,
							 PangoLayout *input, double x, double y, double w,
							 double h, int32_t lh) {
	const CellView *v = p->view;
	const float *col = v->color;
	double ty = y + (h - lh) / 2, scroll = 0;
	double pad = v->bar ? 8 : 3; /* the corners of a title bar are round */
	PangoRectangle caret = {0};

	cairo_save(cr);
	cell_inset(cr, x, y, w, h, v->radius);
	pango_layout_set_single_paragraph_mode(input, true);
	if (p->caret >= 0) {
		pango_layout_index_to_pos(input, p->caret, &caret);
		scroll = MAX(0, pango_units_to_double(caret.x) + 2 * pad - w);
	}
	if (p->failed)
		cairo_set_source_rgb(cr, 1, 0.5, 0.45);
	else
		cairo_set_source_rgba(cr, 0.95, 0.95, 0.9, v->selected ? 1 : 0.75);
	cairo_move_to(cr, x + pad - scroll, ty);
	pango_cairo_show_layout(cr, input);
	if (p->caret >= 0) {
		cairo_set_source_rgb(cr, col[0], col[1], col[2]);
		cell_paint_cursor(cr,
						  x + pad - scroll + pango_units_to_double(caret.x),
						  ty, 1.5, lh, v->active);
	}
	cairo_restore(cr);
}

static CellSize cell_paint(struct wlr_scene_buffer *node, const CellPaint *p) {
	const CellView *v = p->view;
	PangoContext *ctx =
		pango_font_map_create_context(pango_cairo_font_map_get_default());
	PangoFontDescription *font = cell_font();
	int32_t tw, bw, iw, cw, lh, th, unused, edge = CELL_BORDER + CELL_PAD;
	PangoLayout *title = cell_layout(ctx, font, p->title, &tw, &lh);
	PangoLayout *button = cell_layout(ctx, font, p->button, &bw, &unused);
	PangoLayout *input = cell_layout(ctx, font, p->input, &iw, &unused);
	PangoLayout *text = cell_layout(ctx, font, p->text, &cw, &th);
	if (p->attrs)
		pango_layout_set_attributes(text, p->attrs);

	CellSize s = {0};
	bw = p->button ? bw + CELL_PAD : 0;
	int32_t want = MAX(p->title ? tw + bw : 0, p->input ? iw + CELL_PAD : 0);
	s.w = MIN(MAX(MAX(want, p->text ? cw : 0) + 2 * edge, p->minw), p->maxw);
	int32_t inner = MAX(1, s.w - 2 * edge);
	s.h = CELL_BORDER + 3;
	if (p->title)
		s.h += lh + 1;
	s.bar = s.h;
	if (p->input)
		s.h += lh + CELL_PAD + 1;
	s.body = s.h;
	if (p->text)
		s.h += th + CELL_PAD + 1;
	s.h += CELL_BORDER + 3;
	s.field = CELL_BORDER + 3;
	if (v->bar) { /* a single row; the window's border is the background */
		s.w = p->maxw;
		s.h = s.bar = s.body = v->bar;
		edge = MAX(CELL_PAD, v->radius / 2);
		inner = p->input ? MIN(tw, s.w * 45 / 100) : s.w - 2 * edge;
		inner = MAX(1, inner);
		s.field = edge + inner + CELL_PAD;
	}
	double title_y = v->bar ? (s.h - lh) / 2.0 : CELL_BORDER + 3;

	double r = v->scale * v->zoom, bar = v->selected ? 0.9 : 0.75;
	const float *col = v->color;
	CellBuffer *b = ecalloc(1, sizeof(*b));
	int32_t pw = MAX(1, (int32_t)ceil(s.w * r));
	int32_t ph = MAX(1, (int32_t)ceil(s.h * r));
	b->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	cairo_t *cr = cairo_create(b->surface);
	cairo_scale(cr, (double)pw / s.w, (double)ph / s.h);
	pango_cairo_update_layout(cr, title);
	pango_cairo_update_layout(cr, input);
	pango_cairo_update_layout(cr, text);

	/* frame and title row */
	if (!v->bar) {
		cell_rounded(cr, CELL_BORDER / 2.0, CELL_BORDER / 2.0,
					 s.w - CELL_BORDER, s.h - CELL_BORDER, v->radius);
		cairo_set_source_rgba(cr, col[0] * bar, col[1] * bar, col[2] * bar,
							  0.88);
		cairo_fill_preserve(cr);
		cairo_set_source_rgb(cr, col[0], col[1], col[2]);
		cairo_set_line_width(cr, CELL_BORDER);
		cairo_stroke(cr);
	}
	double ink =
		col[0] * 0.3 + col[1] * 0.59 + col[2] * 0.11 > 0.45 ? 0.05 : 0.95;
	cairo_set_source_rgba(cr, ink, ink, ink, v->selected ? 1 : 0.8);
	if (p->title) {
		pango_layout_set_single_paragraph_mode(title, true);
		pango_layout_set_ellipsize(title, PANGO_ELLIPSIZE_END);
		pango_layout_set_width(title, MAX(1, inner - bw) * PANGO_SCALE);
		cairo_move_to(cr, edge, title_y);
		pango_cairo_show_layout(cr, title);
	}
	if (p->button) {
		cairo_move_to(cr, s.w - edge - bw + CELL_PAD, CELL_BORDER + 3);
		pango_cairo_show_layout(cr, button);
	}

	if (p->input)
		cell_paint_input(cr, p, input, s.field, v->bar ? 2 : s.bar,
						 s.w - s.field - (v->bar ? edge : s.field),
						 v->bar ? s.h - 4 : lh + CELL_PAD + 1, lh);

	if (p->text) {
		cairo_save(cr);
		cell_inset(cr, s.field, s.body, s.w - 2 * s.field, th + CELL_PAD + 1,
				   v->radius);
		if (p->highlight >= 0) {
			cairo_set_source_rgba(cr, col[0], col[1], col[2], 0.35);
			cairo_rectangle(cr, 0, s.body + CELL_PAD / 2 + p->highlight * lh,
							s.w, lh);
			cairo_fill(cr);
		}
		/* with an ellipsis, every line stays on one row */
		if (!p->attrs) {
			pango_layout_set_ellipsize(text, PANGO_ELLIPSIZE_END);
			pango_layout_set_width(text, inner * PANGO_SCALE);
		}
		cairo_set_source_rgba(cr, 0.95, 0.95, 0.9, v->selected ? 1 : 0.75);
		cairo_move_to(cr, edge, s.body + CELL_PAD / 2 + 0.5);
		pango_cairo_show_layout(cr, text);
		if (p->attrs && p->row >= 0) {
			cairo_set_source_rgba(cr, 0.95, 0.95, 0.9, 0.6);
			cell_paint_cursor(cr, edge + (double)cw / p->cols * p->col,
							  s.body + CELL_PAD / 2 + 0.5 + p->row * lh,
							  (double)cw / p->cols, lh, v->typing);
		}
		cairo_restore(cr);
	}

	cairo_destroy(cr);
	cairo_surface_flush(b->surface);
	cell_filter_image(b->surface, p->filter);
	if (p->image) {
		if (*p->image)
			cairo_surface_destroy(*p->image);
		*p->image = cairo_surface_reference(b->surface);
	}
	g_object_unref(title);
	g_object_unref(button);
	g_object_unref(input);
	g_object_unref(text);
	g_object_unref(ctx);
	pango_font_description_free(font);

	wlr_buffer_init(&b->base, &cell_buffer_impl, pw, ph);
	wlr_scene_buffer_set_buffer(node, &b->base);
	wlr_buffer_drop(&b->base);
	wlr_scene_buffer_set_dest_size(node, MAX(1, (int32_t)round(s.w * v->zoom)),
								   MAX(1, (int32_t)round(s.h * v->zoom)));
	return s;
}

static int32_t cell_count_lines(const char *text) {
	int32_t n = 1;
	while ((text = strchr(text, '\n'))) {
		text++;
		n++;
	}
	return n;
}

/* The visible lines, shortened: laying out megabytes of text would freeze the
 * screen. Clamps the scroll position. */
static char *cell_visible_text(CellText *t, int32_t rows, int32_t *lines) {
	GString *out = g_string_new(NULL);
	const char *p = t->text;

	*lines = cell_count_lines(p);
	t->scroll = MAX(0, MIN(t->scroll, *lines - rows));
	for (int32_t i = 0; i < (int32_t)t->scroll; i++)
		p = strchr(p, '\n') + 1;
	for (int32_t i = 0; p && i < rows; i++) {
		size_t len = strcspn(p, "\n");
		const char *end = p;
		for (int32_t n = 0; n < CELL_LINE_CHARS && end < p + len; n++)
			end = g_utf8_next_char(end);
		if (i)
			g_string_append_c(out, '\n');
		g_string_append_len(out, p, end - p);
		p = p[len] ? p + len + 1 : NULL;
	}
	return g_string_free(out, false);
}

/* ---- suggestions ---- */

static GPtrArray *cell_programs;

static int cell_compare_names(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* Sorted names of everything in $PATH; read once per use of the prompts. */
static GPtrArray *cell_list_programs(void) {
	if (cell_programs)
		return cell_programs;
	cell_programs = g_ptr_array_new_with_free_func(g_free);
	const char *path = getenv("PATH");
	char **dirs = g_strsplit(path ? path : "", ":", -1);
	for (int32_t i = 0; dirs[i]; i++) {
		GDir *dir = g_dir_open(dirs[i], 0, NULL);
		const char *name;
		while (dir && (name = g_dir_read_name(dir))) {
			if (*name != '.' && g_utf8_validate(name, -1, NULL))
				g_ptr_array_add(cell_programs, g_strdup(name));
		}
		if (dir)
			g_dir_close(dir);
	}
	g_strfreev(dirs);
	g_ptr_array_sort(cell_programs, cell_compare_names);
	return cell_programs;
}

static void cell_forget_programs(void) {
	if (cell_programs)
		g_ptr_array_free(cell_programs, true);
	cell_programs = NULL;
}

static void cell_get_hints(Cell *cell, CellHints *h) {
	bool programs;
	memset(h, 0, sizeof(*h));
	if (*cell->result || (!*cell->input && !cell->list_all))
		return;

	char before[CELL_INPUT_MAX];
	g_strlcpy(before, cell->input, cell->caret + 1);
	const CellHint *fixed =
		cell_complete(before, &h->start, &programs);
	const char *word = cell->input + h->start;
	size_t len = cell->caret - h->start;
	for (; fixed && fixed->text && h->count < CELL_HINTS; fixed++) {
		if (strncmp(fixed->text, word, len))
			continue;
		h->help[h->count] = fixed->help;
		g_strlcpy(h->text[h->count++], fixed->text, sizeof(h->text[0]));
	}
	if (programs && len) {
		GPtrArray *all = cell_list_programs();
		for (guint i = 0; i < all->len && h->count < CELL_HINTS; i++) {
			const char *name = g_ptr_array_index(all, i);
			if (strncmp(name, word, len) || strlen(name) >= sizeof(h->text[0]) ||
				(h->count && !strcmp(name, h->text[h->count - 1])))
				continue;
			h->help[h->count] = "";
			g_strlcpy(h->text[h->count++], name, sizeof(h->text[0]));
		}
	}
	/* nothing left to complete */
	if (h->count == 1 && strlen(h->text[0]) == len)
		h->count = 0;
}

static void cell_draw_hints(Cell *cell) {
	CellHints h = {0};
	if (cell->view.active)
		cell_get_hints(cell, &h);
	if (!h.count) {
		if (cell->hints)
			wlr_scene_node_destroy(&cell->hints->node);
		cell->hints = NULL;
		return;
	}
	GString *text = g_string_new(NULL);
	for (int32_t i = 0; i < h.count; i++)
		g_string_append_printf(text, "%s%-*s%s", i ? "\n" : "",
							   *h.help[i] ? 12 : 0, h.text[i], h.help[i]);
	cell->hint = MIN(cell->hint, h.count - 1);
	CellView look = cell->view;
	look.bar = 0;
	if (!cell->hints)
		cell->hints = wlr_scene_buffer_create(cell->tree, NULL);
	wlr_scene_node_raise_to_top(&cell->hints->node);
	cell_paint(cell->hints, &(CellPaint){.text = text->str,
										 .caret = -1,
										 .highlight = cell->hint,
										 .minw = 120,
										 .maxw = CELL_TEXT_W,
										 .view = &look});
	/* below the input line */
	wlr_scene_node_set_position(
		&cell->hints->node,
		(int32_t)((cell->view.bar ? cell->size.field : CELL_PAD) *
				  cell->view.zoom),
		(int32_t)round((cell->size.body + 2) * cell->view.zoom));
	g_string_free(text, true);
}

/* ---- cells ---- */

static char *cell_term_text(Cell *cell, CellPaint *p);
static void cell_draw_preview(Cell *cell, int32_t x, int32_t y, int32_t w,
							  int32_t h);

/* Repaints the cell if v or its text changed. */
static void cell_draw_contents(Cell *cell, CellView *v) {
	v->number = cell_number(cell->id);
	v->radius = border_radius;
	v->selected = cell_selected(cell);
	v->prompt = cell_prompting(cell);
	v->active = v->selected && cell_active && v->prompt;
	v->typing = cell->term && v->selected && !v->active;
	v->bar = cell->client ? cell_bar(cell->client) : 0;
	memcpy(v->color,
		   v->bar		 ? get_border_color(cell->client)
		   : v->selected ? focuscolor
						 : bordercolor,
		   sizeof(v->color));
	if (!cell->dirty && !memcmp(v, &cell->view, sizeof(*v)))
		return;
	cell->view = *v;
	cell->dirty = false;

	char title[sizeof(cell->name) + CELL_INPUT_MAX + 64], range[64] = "";
	bool block = !cell->client && (cell->term || *cell->content.text), done = *cell->result && v->prompt;
	char *text = NULL;
	int32_t lines;
	CellPaint p = {.row = -1};

	if (cell->term && !cell->collapsed) {
		text = cell_term_text(cell, &p);
	} else if (block && !cell->collapsed) {
		int32_t rows = cell->keymap ? cell->keymap : CELL_BLOCK_LINES;
		const char *keys = cell->keymap && v->active ? "Escape closes" : "";
		text = cell_visible_text(&cell->content, rows, &lines);
		if (lines > rows)
			snprintf(range, sizeof(range), "%s%slines %d-%d of %d", keys,
					 *keys ? ", " : "", (int32_t)cell->content.scroll + 1,
					 (int32_t)cell->content.scroll + rows, lines);
		else
			snprintf(range, sizeof(range), "%s", keys);
	}
	if (cell->piped && cell_wants_stdin(cell->input))
		snprintf(range, sizeof(range), "stdin: %ld characters",
				 g_utf8_strlen(cell->piped, -1));
	snprintf(title, sizeof(title), "%s[%d]: %s", cell->name, v->number,
			 done							   ? cell->input
			 : v->active && !v->bar && !*range ? "(edit)"
											   : range);
	p.title = title;
	p.button = !block ? NULL : cell->collapsed ? "[+]" : "[-]";
	p.input = done ? cell->result : cell->input;
	if (!v->prompt || cell->keymap || (v->bar && !v->active && !*p.input))
		p.input = NULL;
	p.caret = done ? -1 : (int32_t)cell->caret;
	p.failed = done && cell->failed;
	p.text = text;
	p.highlight = -1;
	p.minw = cell->client || cell->standalone ? CELL_MIN_W : 200;
	p.maxw = v->maxw;
	p.filter = cell->client ? CELL_FILTER_NONE : cell->filter;
	p.image = cell->client ? NULL : &cell->image;
	p.view = v;
	cell->size = cell_paint(cell->prompt, &p);
	g_free(text);
	if (p.attrs)
		pango_attr_list_unref(p.attrs);

	int32_t sw = (int32_t)round(cell->size.w * v->zoom);
	int32_t sh = (int32_t)round(cell->size.h * v->zoom);
	wlr_scene_node_set_enabled(&cell->shadow->node, !v->bar);
	wlr_scene_shadow_set_size(cell->shadow, sw + 16, sh + 16);
	wlr_scene_node_set_position(&cell->shadow->node, -4, -4);
	wlr_scene_shadow_set_clipped_region(
		cell->shadow,
		(struct clipped_region){.area = {4, 4, sw, sh},
								.corner_radius = v->radius,
								.corners = CORNER_LOCATION_ALL});

	if (cell->box) {
		CellView look = *v;
		look.bar = 0;
		wlr_scene_node_set_enabled(&cell->box->node, v->prompt);
		text = cell_visible_text(&cell->out, CELL_BOX_LINES, &lines);
		snprintf(title, sizeof(title), "%s[%d] text: drag, or right-click",
				 cell->name, v->number);
		cell_paint(cell->box, &(CellPaint){.title = title,
										   .text = text,
										   .caret = -1,
										   .highlight = -1,
										   .minw = 200,
										   .maxw = CELL_TEXT_W,
										   .view = &look});
		g_free(text);
	}
	cell_draw_hints(cell);
}

/* Right of the prompt, or where it covers neither the prompt nor the text when
 * the screen ends there. */
static void cell_place_box(Cell *cell, Monitor *m) {
	int32_t cx, cy;
	double z = cell->view.zoom;

	if (!cell->box)
		return;
	wlr_scene_node_coords(&cell->tree->node, &cx, &cy);
	int32_t x = (int32_t)round(cell->size.w * z) + 8, y = 0;
	int32_t room = m->m.x + m->m.width - cx - cell->box->dst_width;
	if ((!cell_infinite(cell) || cell->view.bar) && x > room) {
		x = MIN(0, room);
		if (cell->view.bar) /* over the right edge of the window */
			x = MAX(0, MIN((int32_t)round(cell->size.w * z) -
							   cell->box->dst_width - 8,
						   room));
		y = cell->client ? (int32_t)round(cell->size.h * z) + 8
						 : -cell->box->dst_height - 8;
	}
	wlr_scene_node_set_position(&cell->box->node, x, y);
}

/* Called for every client on every frame; repaints only on changes. */
static void cell_draw(Client *c) {
	if (c->cell && cell_has_number(c))
		cell_filter_update(c->cell);
	if (!cell_prompting(c->cell) || !cell_has_number(c)) {
		if (c->cell && c->cell->tree)
			wlr_scene_node_set_enabled(&c->cell->tree->node, false);
		return;
	}

	Cell *cell = cell_get(c);
	Monitor *m = c->mon;
	double z = cell_zoom(cell);
	int32_t x = 0, y = 0, vis = (int32_t)(c->animation.current.width * z);

	/* keep the prompt on the visible part of a window scrolled off-screen */
	if (!cell_infinite(cell)) {
		int32_t left = MAX(c->scene->node.x, m->m.x);
		int32_t right = MIN(c->scene->node.x + vis, m->m.x + m->m.width);
		x = left - c->scene->node.x;
		y = MAX(0, m->m.y - c->scene->node.y);
		vis = right - left;
	}
	int32_t bar = cell_bar(c);
	bool show = vis > 0;
	if (bar) { /* between the borders, and never outside the monitor */
		int32_t bw = (int32_t)round(c->bw * z);
		show = show && (y == 0 || cell_infinite(cell));
		if (x == 0) {
			x = bw;
			vis -= bw;
		}
		if (cell_infinite(cell) ||
			c->scene->node.x + x + vis < m->m.x + m->m.width)
			vis -= bw;
		y = bw;
	} else if (cell_is_selecting(cell)) {
		show = false; /* the prompt would cover what is being selected */
	} else if (cell_swallows_window) {
		/* no title bar in fullscreen: only shown while it has the keys */
		show = show && cell_active && cell_selected(cell);
	}
	wlr_scene_node_set_enabled(&cell->tree->node, show);
	if (!show)
		return;
	wlr_scene_node_set_position(&cell->tree->node, x, y);

	CellView v;
	memset(&v, 0, sizeof(v)); /* padding takes part in a memcmp */
	v.maxw = MAX(40, (int32_t)(vis / z));
	v.zoom = z;
	v.scale = m->wlr_output->scale;
	cell_draw_contents(cell, &v);
	cell_place_box(cell, m);
	cell_draw_preview(cell, 0, (int32_t)round(cell->size.h * z), vis,
					  (int32_t)round(c->animation.current.height * z) - y);
}

/* The monitor may be gone since the last frame. */
static Monitor *cell_block_monitor(Cell *b) {
	Monitor *m;
	wl_list_for_each(m, &mons, link) {
		if (m == b->mon && m->wlr_output->enabled)
			return m;
	}
	b->mon = selmon;
	if (selmon)
		b->tags = selmon->tagset[selmon->seltags];
	return selmon;
}

/* Below its parent, right of blocks already there; inside the parent's bottom
 * edge when the screen ends there. */
static void cell_place_attached(Cell *b, Cell *parent) {
	struct wlr_box pb = cell_screen_box(parent);
	Monitor *m = b->mon;
	double z = b->view.zoom;
	int32_t h = (int32_t)round(b->size.h * z), bw = 0;
	int32_t x = pb.x, y = pb.y + pb.height;
	Cell *o;

	if (parent->client)
		bw = (int32_t)round(parent->client->bw * z);
	wl_list_for_each(o, &cells, link) {
		if (o == b)
			break;
		if (!o->client && o->parent == b->parent)
			x += (int32_t)round((o->size.w + 6) * z);
	}
	y += bw + 4;
	if (y + h > m->m.y + m->m.height)
		y = MIN(pb.y + pb.height, m->m.y + m->m.height) - h - 4;
	if (cell_infinite(b)) /* leaves the screen together with its parent */
		y = MAX(y, pb.y);
	else
		x = MIN(x, m->m.x + m->m.width - (int32_t)round(b->size.w * z));
	b->x = x;
	b->y = y;
	infinite_to_world(m, x, y, &b->x, &b->y);
	wlr_scene_node_set_position(&b->tree->node, x, y);
}

static void cell_draw_block(Cell *b) {
	Cell *parent = b->parent ? cell_by_id(b->parent) : NULL;
	Monitor *m;
	bool show;

	if (!parent)
		b->parent = 0;
	if (parent && parent->client) {
		b->mon = parent->client->mon;
		b->tags = parent->client->tags;
	} else if (parent) {
		b->mon = parent->mon;
		b->tags = parent->tags;
	}
	if (!(m = cell_block_monitor(b)))
		return;
	show = (b->tags & m->tagset[m->seltags]) &&
		   (!m->isoverview || b->keymap) &&
		   !(parent && parent->client && !parent->client->scene->node.enabled);
	wlr_scene_node_set_enabled(&b->tree->node, show);
	if (!show)
		return;

	CellView v;
	memset(&v, 0, sizeof(v));
	v.maxw = CELL_TEXT_W;
	v.zoom = cell_zoom(b);
	v.scale = m->wlr_output->scale;
	cell_draw_contents(b, &v);

	if (parent) {
		cell_place_attached(b, parent);
		cell_place_box(b, m);
		return;
	}
	double x = b->x, y = b->y;
	if (cell_infinite(b)) {
		InfCam *cam = &m->pertag->inf_cam[m->pertag->curtag];
		x = x * v.zoom + cam->ox;
		y = y * v.zoom + cam->oy;
	}
	if (b->fit) {
		if (b->keymap) { /* in the middle */
			x = m->w.x + (m->w.width - b->size.w) / 2.0;
			y = m->w.y + (m->w.height - b->size.h) / 2.0;
		}
		x = MAX(m->w.x, MIN(x, m->w.x + m->w.width - b->size.w * v.zoom));
		y = MAX(m->w.y, MIN(y, m->w.y + m->w.height - b->size.h * v.zoom));
		b->x = x;
		b->y = y;
		if (cell_infinite(b))
			infinite_to_world(m, x, y, &b->x, &b->y);
		b->fit = false;
	}
	wlr_scene_node_set_position(&b->tree->node, (int32_t)round(x),
								(int32_t)round(y));
	cell_place_box(b, m);
}

static void cell_draw_blocks(void) {
	Cell *b;
	wl_list_for_each(b, &cells, link) {
		if (!b->client)
			cell_draw_block(b);
	}
}
