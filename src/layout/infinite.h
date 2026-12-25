#define MAP_W 240
#define MAP_H 160
#define MAP_PAD 8
#define MAP_MARGIN 16

static uint64_t infinimap_mix(uint64_t h, double v) {
	int64_t i = (int64_t)llround(v);
	return (h ^ (uint64_t)i) * 1099511628211ULL;
}

static void infinimap_rect(struct wlr_scene_tree *t, int32_t x, int32_t y,
						   int32_t w, int32_t h, float r, float g, float b,
						   float a) {
	/* wlr_scene_rect colors are premultiplied */
	float col[4] = {r * a, g * a, b * a, a};
	struct wlr_scene_rect *rc =
		wlr_scene_rect_create(t, MAX(1, w), MAX(1, h), col);
	wlr_scene_node_set_position(&rc->node, x, y);
}

/* Translucent overview of every window on the canvas, bottom-right corner.
 * Rebuilt only when the camera/windows change (signature), so idle frames
 * stay undamaged. The tree lives outside layers[] so it never takes pointer
 * focus. */
void infinimap_update(Monitor *m) {
	Client *c;
	bool show = infinimap_on && is_infinite_layout(m);

	if (!m->infinimap) {
		if (!show)
			return;
		m->infinimap = wlr_scene_tree_create(&scene->tree);
		wlr_scene_node_place_below(&m->infinimap->node,
								   &layers[LyrBlock]->node);
	}
	wlr_scene_node_set_enabled(&m->infinimap->node, show);
	if (!show)
		return;

	InfCam *cam = &m->pertag->inf_cam[m->pertag->curtag];
	double z = infinite_zoom_of(m);
	double vx = (m->w.x - cam->ox) / z, vy = (m->w.y - cam->oy) / z;
	double vw = m->w.width / z, vh = m->w.height / z;
	double x0 = vx, y0 = vy, x1 = vx + vw, y1 = vy + vh;
	uint64_t sig = 14695981039346656037ULL;

	sig = infinimap_mix(infinimap_mix(sig, m->w.x), m->w.y);
	sig = infinimap_mix(infinimap_mix(sig, m->w.width), m->w.height);
	sig = infinimap_mix(infinimap_mix(sig, vx * 8), vy * 8);
	sig = infinimap_mix(infinimap_mix(sig, vw * 8), vh * 8);
	wl_list_for_each(c, &clients, link) {
		if (!VISIBLEON(c, m) || client_is_unmanaged(c))
			continue;
		x0 = MIN(x0, c->geom.x);
		y0 = MIN(y0, c->geom.y);
		x1 = MAX(x1, c->geom.x + c->geom.width);
		y1 = MAX(y1, c->geom.y + c->geom.height);
		sig = infinimap_mix(infinimap_mix(sig, c->geom.x), c->geom.y);
		sig = infinimap_mix(infinimap_mix(sig, c->geom.width), c->geom.height);
		sig = infinimap_mix(sig, c == m->sel);
	}
	sig |= 1; /* never 0 */
	if (sig == m->infinimap_sig)
		return;
	m->infinimap_sig = sig;

	struct wlr_scene_node *n, *tmp;
	wl_list_for_each_safe(n, tmp, &m->infinimap->children, link)
		wlr_scene_node_destroy(n);

	double s = MIN((MAP_W - 2.0 * MAP_PAD) / (x1 - x0),
				   (MAP_H - 2.0 * MAP_PAD) / (y1 - y0));
	int32_t mw = (int32_t)ceil((x1 - x0) * s) + 2 * MAP_PAD;
	int32_t mh = (int32_t)ceil((y1 - y0) * s) + 2 * MAP_PAD;

	wlr_scene_node_set_position(&m->infinimap->node,
								m->w.x + m->w.width - mw - MAP_MARGIN,
								m->w.y + m->w.height - mh - MAP_MARGIN);
	infinimap_rect(m->infinimap, 0, 0, mw, mh, 0, 0, 0, 0.35f);

	wl_list_for_each(c, &clients, link) {
		if (!VISIBLEON(c, m) || client_is_unmanaged(c))
			continue;
		bool sel = c == m->sel;
		infinimap_rect(m->infinimap,
					   MAP_PAD + (int32_t)round((c->geom.x - x0) * s),
					   MAP_PAD + (int32_t)round((c->geom.y - y0) * s),
					   (int32_t)round(c->geom.width * s),
					   (int32_t)round(c->geom.height * s), sel ? 0.3f : 1,
					   sel ? 0.6f : 1, 1, sel ? 0.7f : 0.45f);
	}

	/* viewport outline */
	int32_t rx = MAP_PAD + (int32_t)round((vx - x0) * s);
	int32_t ry = MAP_PAD + (int32_t)round((vy - y0) * s);
	int32_t rw = (int32_t)round(vw * s), rh = (int32_t)round(vh * s);
	infinimap_rect(m->infinimap, rx, ry, rw, 1, 1, 1, 1, 0.9f);
	infinimap_rect(m->infinimap, rx, ry + rh - 1, rw, 1, 1, 1, 1, 0.9f);
	infinimap_rect(m->infinimap, rx, ry, 1, rh, 1, 1, 1, 0.9f);
	infinimap_rect(m->infinimap, rx + rw - 1, ry, 1, rh, 1, 1, 1, 0.9f);
}

double infinite_zoom_of(Monitor *m) {
	double z = m->pertag->inf_cam[m->pertag->curtag].zoom;
	return z > 0 ? z : 1.0;
}

/* screen (layout) coords -> canvas coords; identity outside infinite layout */
void infinite_to_world(Monitor *m, double sx, double sy, double *wx,
					   double *wy) {
	if (!m || !is_infinite_layout(m))
		return;
	InfCam *cam = &m->pertag->inf_cam[m->pertag->curtag];
	double z = infinite_zoom_of(m);
	*wx = (sx - cam->ox) / z;
	*wy = (sy - cam->oy) / z;
}

void infinite_view_changed(Monitor *m) {
	Client *c;
	wl_list_for_each(c, &clients, link) {
		if (VISIBLEON(c, m) && !client_is_unmanaged(c))
			c->need_output_flush = true;
	}
	request_fresh_all_monitors();
}

static void infinite_scale_buffer(struct wlr_scene_buffer *buffer, int32_t sx,
								  int32_t sy, void *data) {
	double z = *(double *)data;
	struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(buffer);

	if (!ss || wlr_xdg_popup_try_from_wlr_surface(ss->surface))
		return;
	wlr_scene_buffer_set_dest_size(
		buffer, MAX(1, (int32_t)round(ss->surface->current.width * z)),
		MAX(1, (int32_t)round(ss->surface->current.height * z)));
}

/* Final render step: map the client's canvas box through the camera.
 * shortcut: subsurface offsets and popups are not scaled, only main buffers. */
void infinite_apply_view(Client *c) {
	if (!c->mon || !is_infinite_layout(c->mon) || c->isfullscreen ||
		c->ismaximizescreen || c->iskilling || !client_surface(c)->mapped)
		return;

	InfCam *cam = &c->mon->pertag->inf_cam[c->mon->pertag->curtag];
	double z = infinite_zoom_of(c->mon);
	struct wlr_box b = c->animation.current;
	int32_t bw = c->bw ? MAX(1, (int32_t)round(c->bw * z)) : 0;
	int32_t top = bw + (int32_t)round(cell_bar(c) * z);
	int32_t w = MAX(1, (int32_t)round(b.width * z));
	int32_t h = MAX(1, (int32_t)round(b.height * z));

	wlr_scene_node_set_position(&c->scene->node, (int32_t)round(b.x * z + cam->ox),
								(int32_t)round(b.y * z + cam->oy));
	wlr_scene_node_set_position(&c->scene_surface->node, bw, top);
	/* while its size changes, it stays inside the border; clips do not zoom */
	if (!c->animation.running || z != 1.0)
		wlr_scene_subsurface_tree_set_clip(&c->scene_surface->node, NULL);

	wlr_scene_rect_set_size(c->border, bw ? w : 0, bw ? h : 0);
	wlr_scene_node_set_position(&c->border->node, 0, 0);
	wlr_scene_rect_set_clipped_region(
		c->border, (struct clipped_region){
					   .area = {bw, top, GEZERO(w - 2 * bw), GEZERO(h - bw - top)},
					   .corner_radius = border_radius,
					   .corners = set_client_corner_location(c)});

	if (c->shield && c->shield->node.enabled) {
		wlr_scene_node_set_position(&c->shield->node, bw, top);
		wlr_scene_rect_set_size(c->shield, GEZERO(w - 2 * bw),
								GEZERO(h - bw - top));
	}

	if (z != 1.0) {
		wlr_scene_node_set_enabled(&c->shadow->node, false);
		wlr_scene_node_for_each_buffer(&c->scene_surface->node,
									   infinite_scale_buffer, &z);
	}
}

void infinite_layout(Monitor *m) {
	Client *c = NULL;
	bool prev_suppress = suppress_setfloating_arrange;

	if (!m)
		return;

	wl_list_for_each(c, &clients, link) {
		if (!VISIBLEON(c, m) || client_is_unmanaged(c))
			continue;

		if (!c->isfloating && !c->isfullscreen && !c->ismaximizescreen) {
			suppress_setfloating_arrange = true;
			c->iscustompos = 1;
			c->iscustomsize = 1;
			c->float_geom = c->geom;
			setfloating(c, 1);
			suppress_setfloating_arrange = prev_suppress;
		} else {
			// For already floating windows, use float_geom if valid to preserve
			// position across workspace switches. This ensures windows moved
			// outside the view remain at their correct positions.
			if (c->isfloating && c->float_geom.width > 0 && c->float_geom.height > 0) {
				// Keep geom and float_geom in sync, and update pending for animation system
				c->geom = c->float_geom;
				c->pending = c->float_geom;
				c->animation.current = c->float_geom;
				resize(c, c->float_geom, 0);
			} else {
				// For fullscreen/maximized windows or if float_geom is invalid, use geom
				resize(c, c->geom, 0);
			}
		}
	}

	suppress_setfloating_arrange = prev_suppress;
}
