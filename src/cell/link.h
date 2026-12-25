/* Links: the output of one cell goes into the prompt of another. Drawn as a
 * dashed line that moves toward the receiving cell. */

#define CELL_DASH_LENGTH 16
#define CELL_DASH_WIDTH 4
#define CELL_DASH_PERIOD 28
#define CELL_DASH_SPEED 60 /* pixels per second */
#define CELL_DASH_MAX 200

static struct {
	Cell *from; /* NULL when no link is being dragged */
} cell_linking;

static void cell_line_clear(Cell *cell) {
	if (cell->line)
		wlr_scene_node_destroy(&cell->line->node);
	cell->line = NULL;
	if (cell->dash)
		wlr_buffer_drop(cell->dash);
	cell->dash = NULL;
}

static void cell_unlink(Cell *cell) {
	cell->to = 0;
	cell_line_clear(cell);
	request_fresh_all_monitors();
}

/* Ends the drag over target, which may be NULL. */
static void cell_link_drop(Cell *target) {
	Cell *from = cell_linking.from;
	cell_linking.from = NULL;
	if (target == from)
		cell_unlink(from);
	else if (target)
		from->to = target->id;
	request_fresh_all_monitors();
}

/* Clicks go to what is below the line. */
static bool cell_line_input(struct wlr_scene_buffer *buffer, double *sx,
							double *sy) {
	return false;
}

/* One dash, turned into the direction of the line. All dashes share it. */
static struct wlr_buffer *cell_paint_dash(const float look[6], int32_t size) {
	CellBuffer *b = ecalloc(1, sizeof(*b));
	int32_t px = MAX(1, (int32_t)ceil(size * look[5]));
	b->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, px, px);
	cairo_t *cr = cairo_create(b->surface);
	cairo_scale(cr, (double)px / size, (double)px / size);
	cairo_translate(cr, size / 2.0, size / 2.0);
	cairo_rotate(cr, look[4]);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	double half = (CELL_DASH_LENGTH - CELL_DASH_WIDTH) / 2.0;
	cairo_move_to(cr, -half, 0);
	cairo_line_to(cr, half, 0);
	/* a dark edge, to stay visible on bright windows */
	cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
	cairo_set_line_width(cr, CELL_DASH_WIDTH + 2);
	cairo_stroke_preserve(cr);
	cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
	cairo_set_source_rgba(cr, look[0], look[1], look[2], 0.65);
	cairo_set_line_width(cr, CELL_DASH_WIDTH);
	cairo_stroke(cr);
	cairo_destroy(cr);
	cairo_surface_flush(b->surface);
	wlr_buffer_init(&b->base, &cell_buffer_impl, px, px);
	return &b->base;
}

static void cell_draw_line(Cell *cell, double x, double y, double tx,
						   double ty) {
	double len = hypot(tx - x, ty - y);
	int32_t count = MIN((int32_t)(len / CELL_DASH_PERIOD) + 1, CELL_DASH_MAX);
	double period = MAX(CELL_DASH_PERIOD, len / count), step = 0;
	int32_t size = CELL_DASH_LENGTH + CELL_DASH_WIDTH, i = 0;
	Monitor *m = xytomon(x, y);
	float look[6] = {focuscolor[0],
					 focuscolor[1],
					 focuscolor[2],
					 0,
					 (float)atan2(ty - y, tx - x),
					 m ? m->wlr_output->scale : 1};
	struct wlr_scene_node *node, *tmp;

	if (!cell->line) {
		cell->line = wlr_scene_tree_create(&scene->tree);
		wlr_scene_node_place_below(&cell->line->node, &layers[LyrBlock]->node);
	}
	bool repaint = !cell->dash || memcmp(look, cell->dash_look, sizeof(look));
	if (repaint) {
		if (cell->dash)
			wlr_buffer_drop(cell->dash);
		cell->dash = cell_paint_dash(look, size);
		memcpy(cell->dash_look, look, sizeof(look));
	}
	for (int32_t have = wl_list_length(&cell->line->children); have < count;
		 have++) {
		struct wlr_scene_buffer *b =
			wlr_scene_buffer_create(cell->line, cell->dash);
		wlr_scene_buffer_set_dest_size(b, size, size);
		b->point_accepts_input = cell_line_input;
	}
	step = fmod(get_now_in_ms() * (CELL_DASH_SPEED / 1000.0), period);
	wl_list_for_each_safe(node, tmp, &cell->line->children, link) {
		double at = len > 0 ? MIN(1, (step + i * period) / len) : 0;
		if (i++ >= count) {
			wlr_scene_node_destroy(node);
			continue;
		}
		if (repaint)
			wlr_scene_buffer_set_buffer(wlr_scene_buffer_from_node(node),
										cell->dash);
		wlr_scene_node_set_position(
			node, (int32_t)round(x + (tx - x) * at - size / 2.0),
			(int32_t)round(y + (ty - y) * at - size / 2.0));
	}
	wlr_scene_node_set_enabled(&cell->line->node, true);
}

/* The middle of a cell's prompt. False when it is not on the screen. */
static bool cell_line_end(Cell *cell, double *x, double *y, double *hw,
						  double *hh) {
	int32_t sx, sy;
	if (!cell->tree || !wlr_scene_node_coords(&cell->tree->node, &sx, &sy))
		return false;
	*hw = cell->size.w * cell->view.zoom / 2;
	*hh = cell->size.h * cell->view.zoom / 2;
	*x = sx + *hw;
	*y = sy + *hh;
	return true;
}

/* Which part of a line of dx, dy a box around its end covers. */
static double cell_line_cover(double dx, double dy, double hw, double hh) {
	return MIN(dx ? hw / fabs(dx) : 1, dy ? hh / fabs(dy) : 1);
}

/* True while a line is visible, since it needs the next frame to move. */
static bool cell_draw_link(Cell *cell) {
	bool dragging = cell_linking.from == cell;
	Cell *to = cell->to && !dragging ? cell_by_id(cell->to) : NULL;
	double x, y, tx = cursor->x, ty = cursor->y, hw, hh, thw = 0, thh = 0;

	if (!to && !dragging) {
		cell->to = 0;
		cell_line_clear(cell);
		return false;
	}
	if (!cell_line_end(cell, &x, &y, &hw, &hh) ||
		(to && !cell_line_end(to, &tx, &ty, &thw, &thh))) {
		if (cell->line)
			wlr_scene_node_set_enabled(&cell->line->node, false);
		return false;
	}
	/* from edge to edge, unless the prompts are too close for that */
	double dx = tx - x, dy = ty - y;
	double start = cell_line_cover(dx, dy, hw, hh);
	double end = 1 - (to ? cell_line_cover(dx, dy, thw, thh) : 0);
	if ((end - start) * hypot(dx, dy) < 2 * CELL_DASH_PERIOD) {
		start = 0;
		end = 1;
	}
	cell_draw_line(cell, x + dx * start, y + dy * start, x + dx * end,
				   y + dy * end);
	return true;
}

static bool cell_draw_links(void) {
	Cell *cell;
	bool moving = false;
	wl_list_for_each(cell, &cells, link) {
		if (cell->to || cell_linking.from == cell || cell->line)
			moving = cell_draw_link(cell) || moving;
	}
	return moving;
}
