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
	int32_t w = MAX(1, (int32_t)round(b.width * z));
	int32_t h = MAX(1, (int32_t)round(b.height * z));

	wlr_scene_node_set_position(&c->scene->node, (int32_t)round(b.x * z + cam->ox),
								(int32_t)round(b.y * z + cam->oy));
	wlr_scene_node_set_position(&c->scene_surface->node, bw, bw);
	wlr_scene_subsurface_tree_set_clip(&c->scene_surface->node, NULL);

	wlr_scene_rect_set_size(c->border, bw ? w : 0, bw ? h : 0);
	wlr_scene_node_set_position(&c->border->node, 0, 0);
	wlr_scene_rect_set_clipped_region(
		c->border, (struct clipped_region){
					   .area = {bw, bw, GEZERO(w - 2 * bw), GEZERO(h - 2 * bw)},
					   .corner_radius = border_radius,
					   .corners = set_client_corner_location(c)});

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
