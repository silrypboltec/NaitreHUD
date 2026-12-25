/* Drawing the surfaces of a window at a scale: its own (the zoom command)
 * times that of the infinite layout. The scene only knows surfaces in their
 * own size and resets them to it on every commit, so this runs before each
 * frame and before looking for what is below the pointer. */

/* Whether the camera of the infinite layout applies to the window. */
static bool client_on_canvas(Client *c) {
	return is_infinite_layout(c->mon) && !c->isfullscreen &&
		   !c->ismaximizescreen && !client_is_unmanaged(c);
}

/* Pixels on the screen (layout) per unit of the client's surface. */
static double client_view_scale(Client *c) {
	return c->ui_scale * (client_on_canvas(c) ? infinite_zoom_of(c->mon) : 1);
}

/* Layout coordinates to those of the client's main surface. */
static void client_to_surface(Client *c, double lx, double ly, double *sx,
							  double *sy) {
	struct wlr_box clip;
	client_get_clip(c, &clip);
	if (client_on_canvas(c))
		infinite_to_world(c->mon, lx, ly, &lx, &ly);
	*sx = (lx - c->geom.x - (int32_t)c->bw) / c->ui_scale + clip.x;
	*sy = (ly - c->geom.y - (int32_t)c->bw - cell_bar(c)) / c->ui_scale +
		  clip.y;
}

/* The scene's own function for this, see client_scale_buffer. */
static wlr_scene_buffer_point_accepts_input_func_t scene_accepts_input;

/* Also turns the position into surface coordinates, as the original does. */
static bool client_scaled_accepts_input(struct wlr_scene_buffer *buffer,
										double *sx, double *sy) {
	struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(buffer);
	struct wlr_scene_node *node = &buffer->node;
	while (!node->data && node->parent)
		node = &node->parent->node;
	Client *c = node->data;
	if (!ss || !c)
		return false;
	double k = client_view_scale(c);
	*sx = (*sx + buffer->node.x) / k;
	*sy = (*sy + buffer->node.y) / k;
	return wlr_surface_point_accepts_input(ss->surface, *sx, *sy);
}

static void client_scale_buffer(Client *c, struct wlr_scene_buffer *buffer,
								struct wlr_surface *s, double k, bool scaled) {
	struct wlr_scene_node *tree = &buffer->node.parent->node;
	struct wlr_subsurface *sub = wlr_subsurface_try_from_wlr_surface(s), *up;
	struct wlr_surface *root = s;
	int32_t x = 0, y = 0;

	/* the position in the window or popup. Edges are rounded, not sizes, so
	 * that surfaces next to each other stay without a gap */
	while ((up = wlr_subsurface_try_from_wlr_surface(root))) {
		x += up->current.x;
		y += up->current.y;
		root = up->parent;
	}
	struct wlr_xdg_surface *xdg = wlr_xdg_surface_try_from_wlr_surface(root);
	struct wlr_xdg_popup *popup = wlr_xdg_popup_try_from_wlr_surface(root);
	int32_t gx = xdg ? (int32_t)round(xdg->geometry.x * k) : 0;
	int32_t gy = xdg ? (int32_t)round(xdg->geometry.y * k) : 0;
	int32_t left = (int32_t)round(x * k), top = (int32_t)round(y * k);

	if (sub) {
		wlr_scene_node_set_position(
			tree, left - (int32_t)round((x - sub->current.x) * k),
			top - (int32_t)round((y - sub->current.y) * k));
	} else if (xdg) {
		wlr_scene_node_set_position(tree, -gx, -gy);
		if (popup)
			wlr_scene_node_set_position(
				&tree->parent->node,
				(int32_t)round(popup->current.geometry.x * k),
				(int32_t)round(popup->current.geometry.y * k));
	}

	struct wlr_box full = {
		left - gx, top - gy,
		(int32_t)round((x + s->current.width) * k) - left,
		(int32_t)round((y + s->current.height) * k) - top};
	if (s->current.width > 0 && s->current.height > 0) {
		full.width = MAX(1, full.width);
		full.height = MAX(1, full.height);
	}
	struct wlr_box seen = full;
	bool shown = popup ? !wlr_box_empty(&full)
					   : wlr_box_intersection(&seen, &full, &c->content_crop);
	wlr_scene_node_set_enabled(&buffer->node, shown);
	if (!shown)
		return;

	struct wlr_fbox src;
	enum wl_output_transform transform = s->current.transform;
	int32_t bw = s->current.buffer_width, bh = s->current.buffer_height;
	wlr_surface_get_buffer_source_box(s, &src);
	wlr_fbox_transform(&src, &src, transform, bw, bh);
	wlr_output_transform_coords(transform, &bw, &bh);
	src.x += src.width * (seen.x - full.x) / full.width;
	src.y += src.height * (seen.y - full.y) / full.height;
	src.width *= (double)seen.width / full.width;
	src.height *= (double)seen.height / full.height;
	wlr_fbox_transform(&src, &src, wlr_output_transform_invert(transform), bw,
					   bh);

	/* the client's opaque region has the wrong scale; none is always right */
	pixman_region32_t opaque;
	pixman_region32_init(&opaque);
	wlr_scene_buffer_set_opaque_region(buffer, &opaque);
	pixman_region32_fini(&opaque);

	wlr_scene_node_set_position(&buffer->node, seen.x - full.x,
								seen.y - full.y);
	wlr_scene_buffer_set_source_box(buffer, &src);
	wlr_scene_buffer_set_dest_size(buffer, seen.width, seen.height);

	if (buffer->point_accepts_input != client_scaled_accepts_input)
		scene_accepts_input = buffer->point_accepts_input;
	buffer->point_accepts_input =
		scaled ? client_scaled_accepts_input : scene_accepts_input;

	/* so that it draws sharply; the scene sends that of the output alone */
	struct wlr_output *output = buffer->primary_output
									? buffer->primary_output->output
									: c->mon->wlr_output;
	client_set_scale(s, output->scale * c->ui_scale);
}

static void client_scale_tree(Client *c, struct wlr_scene_tree *tree, double k,
							  bool scaled) {
	struct wlr_scene_node *node;
	wl_list_for_each(node, &tree->children, link) {
		if (node->type == WLR_SCENE_NODE_TREE) {
			client_scale_tree(c, wlr_scene_tree_from_node(node), k, scaled);
		} else if (node->type == WLR_SCENE_NODE_BUFFER) {
			struct wlr_scene_buffer *b = wlr_scene_buffer_from_node(node);
			struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(b);
			if (ss)
				client_scale_buffer(c, b, ss->surface, k, scaled);
		}
	}
}

/* shortcut: while a window shrinks in an animation its contents are not
 * stretched to the border, add that here if the gap is noticed. */
static void client_apply_scale(Client *c) {
	if (!c->mon || c->iskilling || !client_surface(c)->mapped ||
		!c->scene->node.enabled)
		return;

	double k = client_view_scale(c);
	bool scaled = k != 1 || c->ui_scale != 1;
	if (!scaled && !c->is_scaled)
		return;
	if (scaled) /* clips do not scale, content_crop does their work */
		wlr_scene_subsurface_tree_set_clip(&c->scene_surface->node, NULL);
	client_scale_tree(c, c->scene, k, scaled);
	if (!scaled) { /* back to the scene's own clip */
		c->need_output_flush = true;
		request_fresh_all_monitors();
	}
	c->is_scaled = scaled;
}

/* The window keeps its size and its contents get larger or smaller. */
static void client_set_ui_scale(Client *c, double scale) {
	c->ui_scale = round(scale * 120) / 120; /* what the protocol can express */
	resize(c, c->geom, 0);
	client_apply_scale(c); /* sends the scale together with the size */
}
