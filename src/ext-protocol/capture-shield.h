/* shield_when_capture: while a screen-capture client is active, clients with
 * the rule are covered by an opaque rect (as in Mango). wlroots 0.19 exposes
 * no capture-session signal, so live capture protocol objects are counted via
 * libwayland instead: ext-image-copy-capture sessions, wlr-screencopy frames
 * and wlr-export-dmabuf frames. */

typedef struct {
	struct wl_listener created;
	struct wl_listener destroy;
	struct wl_client *client;
} CapClient;

typedef struct {
	struct wl_listener destroy;
} CapRes;

static struct wl_listener capture_client_created;

static void capture_refresh(void) {
	Client *c;
	wl_list_for_each(c, &clients, link) {
		if (c->shield_when_capture && !c->iskilling && c->mon)
			c->need_output_flush = true;
	}
	request_fresh_all_monitors();
}

static void capture_res_destroyed(struct wl_listener *l, void *data) {
	CapRes *r = wl_container_of(l, r, destroy);
	wl_list_remove(&l->link);
	free(r);
	if (--active_capture_count < 0)
		active_capture_count = 0;
	capture_refresh();
}

static void capture_res_created(struct wl_listener *l, void *data) {
	struct wl_resource *res = data;
	const char *cls = wl_resource_get_class(res);
	CapRes *r;

	if (!cls || (strcmp(cls, "ext_image_copy_capture_session_v1") &&
				 strcmp(cls, "zwlr_screencopy_frame_v1") &&
				 strcmp(cls, "zwlr_export_dmabuf_frame_v1")))
		return;
	r = ecalloc(1, sizeof(*r));
	r->destroy.notify = capture_res_destroyed;
	wl_resource_add_destroy_listener(res, &r->destroy);
	active_capture_count++;
	capture_refresh();
}

static void capture_client_gone(struct wl_listener *l, void *data) {
	CapClient *cc = wl_container_of(l, cc, destroy);
	wl_list_remove(&cc->created.link);
	wl_list_remove(&cc->destroy.link);
	free(cc);
}

static void capture_new_client(struct wl_listener *l, void *data) {
	struct wl_client *client = data;
	CapClient *cc = ecalloc(1, sizeof(*cc));

	cc->client = client;
	cc->created.notify = capture_res_created;
	wl_client_add_resource_created_listener(client, &cc->created);
	cc->destroy.notify = capture_client_gone;
	wl_client_add_destroy_listener(client, &cc->destroy);
}

void capture_track_init(struct wl_display *display) {
	capture_client_created.notify = capture_new_client;
	wl_display_add_client_created_listener(display, &capture_client_created);
}

/* Place the cover over the client's surface, honoring the same clip offsets
 * as the surface (off is {0} when unclipped). */
void client_draw_shield(Client *c, struct ivec2 off) {
	int32_t x, y, w, h;

	if (!c || !c->shield)
		return;

	if (active_capture_count <= 0 || !c->shield_when_capture) {
		if (c->shield->node.enabled) {
			wlr_scene_node_lower_to_bottom(&c->shield->node);
			wlr_scene_node_set_enabled(&c->shield->node, false);
		}
		return;
	}

	x = off.x + (int32_t)c->bw;
	y = off.y + (int32_t)c->bw + cell_bar(c);
	w = c->animation.current.width - 2 * (int32_t)c->bw - off.width - off.x;
	h = c->animation.current.height - 2 * (int32_t)c->bw - cell_bar(c) -
		off.height - off.y;
	if (w <= 0 || h <= 0) {
		wlr_scene_node_set_enabled(&c->shield->node, false);
		return;
	}

	wlr_scene_node_raise_to_top(&c->shield->node);
	wlr_scene_node_set_position(&c->shield->node, x, y);
	wlr_scene_rect_set_size(c->shield, w, h);
	wlr_scene_node_set_enabled(&c->shield->node, true);
}
