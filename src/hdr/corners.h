/* Rounded corners without scenefx. wlroots cannot draw them, so naitre-hdr
 * defines two of its functions itself. The dynamic linker then uses these also
 * for the calls inside of wlroots. If it does not (a wlroots linked with
 * -Bsymbolic), the contents of windows have square corners. */
#include <dlfcn.h>
#ifndef RTLD_NEXT /* only declared with _GNU_SOURCE */
#define RTLD_NEXT ((void *)-1L)
#endif

/* What is behind the corners has to be drawn, but the scene skips everything
 * behind an opaque buffer. This makes it transparent, and is drawn as 1. */
#define HDR_OPAQUE 0.999f
#define HDR_LEVELS 8 /* of transparency along the edge */

struct hdr_round {
	struct wl_list link; /* hdr_rounds */
	struct wlr_addon addon;
	struct wlr_scene_buffer *buffer;
	int32_t radius;
	enum corner_location corners;
};

static struct wl_list hdr_rounds = {&hdr_rounds, &hdr_rounds};

static void hdr_round_destroy(struct wlr_addon *addon) {
	struct hdr_round *r = wl_container_of(addon, r, addon);
	wlr_addon_finish(&r->addon);
	wl_list_remove(&r->link);
	free(r);
}

static const struct wlr_addon_interface hdr_round_impl = {
	.name = "hdr_round",
	.destroy = hdr_round_destroy,
};

static struct hdr_round *hdr_round_of(struct wlr_scene_buffer *buffer) {
	struct wlr_addon *addon =
		wlr_addon_find(&buffer->node.addons, NULL, &hdr_round_impl);
	struct hdr_round *r = NULL;
	return addon ? wl_container_of(addon, r, addon) : NULL;
}

static void hdr_real_set_opacity(struct wlr_scene_buffer *buffer, float o) {
	static void (*real)(struct wlr_scene_buffer *, float);
	if (!real)
		*(void **)&real = dlsym(RTLD_NEXT, "wlr_scene_buffer_set_opacity");
	real(buffer, o);
}

/* Replaces the function of wlroots, which also calls it on every commit. */
void wlr_scene_buffer_set_opacity(struct wlr_scene_buffer *buffer,
								  float opacity) {
	hdr_real_set_opacity(
		buffer, opacity == 1 && hdr_round_of(buffer) ? HDR_OPAQUE : opacity);
}

static void hdr_round_buffer(struct wlr_scene_buffer *buffer, int32_t radius,
							 enum corner_location corners) {
	struct hdr_round *r = hdr_round_of(buffer);
	float opacity = buffer->opacity == HDR_OPAQUE ? 1 : buffer->opacity;

	if (radius <= 0 || corners == CORNER_LOCATION_NONE) {
		if (!r)
			return;
		hdr_round_destroy(&r->addon);
	} else {
		if (r && r->radius == radius && r->corners == corners)
			return;
		if (!r) {
			r = ecalloc(1, sizeof(*r));
			r->buffer = buffer;
			wlr_addon_init(&r->addon, &buffer->node.addons, NULL,
						   &hdr_round_impl);
			wl_list_insert(&hdr_rounds, &r->link);
		}
		r->radius = radius;
		r->corners = corners;
	}
	hdr_real_set_opacity(buffer, 0); /* so that all of it is drawn again */
	wlr_scene_buffer_set_opacity(buffer, opacity);
}

static void hdr_round_as(struct wlr_scene_buffer *buffer,
						 struct wlr_scene_buffer *other) {
	struct hdr_round *r = hdr_round_of(other);
	if (r)
		hdr_round_buffer(buffer, r->radius, r->corners);
}

/* Splits the corners of a box into regions of the same transparency. The first
 * one is not drawn at all. */
static void hdr_corner_regions(const struct wlr_box *box, double radius,
							   enum corner_location corners,
							   enum wl_output_transform transform,
							   pixman_region32_t levels[static HDR_LEVELS]) {
	static const struct {
		enum corner_location corner;
		int32_t x, y;
	} at[] = {{CORNER_LOCATION_TOP_LEFT, 0, 0},
			  {CORNER_LOCATION_TOP_RIGHT, 1, 0},
			  {CORNER_LOCATION_BOTTOM_RIGHT, 1, 1},
			  {CORNER_LOCATION_BOTTOM_LEFT, 0, 1}};
	int32_t size = (int32_t)ceil(radius);

	for (size_t i = 0; i < LENGTH(at); i++) {
		if (!(corners & at[i].corner))
			continue;
		/* where this corner is on a rotated monitor */
		struct wlr_box c = {at[i].x, at[i].y, 1, 1};
		wlr_box_transform(&c, &c, wlr_output_transform_invert(transform), 2, 2);
		for (int32_t y = 0; y < size; y++) {
			int32_t start = 0, last = 0;
			for (int32_t x = 0; x <= size; x++) {
				double in = radius + 0.5 -
							hypot(radius - x - 0.5, radius - y - 0.5);
				int32_t level =
					x == size
						? HDR_LEVELS
						: (int32_t)round(MIN(MAX(in, 0), 1) * HDR_LEVELS);
				if (x > 0 && level == last)
					continue;
				if (x > 0 && last < HDR_LEVELS)
					pixman_region32_union_rect(
						&levels[last], &levels[last],
						c.x ? box->x + box->width - x : box->x + start,
						c.y ? box->y + box->height - 1 - y : box->y + y,
						x - start, 1);
				start = x;
				last = level;
			}
		}
	}
}

/* Replaces the function of wlroots. The scene hands it the address of the
 * opacity of the buffer it draws, which tells which buffer that is. */
void wlr_render_pass_add_texture(
	struct wlr_render_pass *pass,
	const struct wlr_render_texture_options *options) {
	static void (*real)(struct wlr_render_pass *,
						const struct wlr_render_texture_options *);
	struct hdr_round *r, *found = NULL;

	if (!real)
		*(void **)&real = dlsym(RTLD_NEXT, "wlr_render_pass_add_texture");
	if (options->alpha && options->clip && hdr_output) {
		wl_list_for_each(r, &hdr_rounds, link) {
			if (options->alpha == &r->buffer->opacity)
				found = r;
		}
	}
	if (!found) {
		real(pass, options);
		return;
	}

	const struct wlr_box *box = &options->dst_box;
	double radius = MIN(found->radius * hdr_output->scale,
						MIN(box->width, box->height) / 2.0);
	float alpha = *options->alpha == HDR_OPAQUE ? 1 : *options->alpha, part;
	struct wlr_render_texture_options o = *options;
	pixman_region32_t levels[HDR_LEVELS], clip;

	for (int32_t i = 0; i < HDR_LEVELS; i++)
		pixman_region32_init(&levels[i]);
	hdr_corner_regions(box, radius, found->corners, hdr_output->transform,
					   levels);
	pixman_region32_init(&clip);
	pixman_region32_copy(&clip, options->clip);
	for (int32_t i = 0; i < HDR_LEVELS; i++)
		pixman_region32_subtract(&clip, &clip, &levels[i]);
	o.clip = &clip;
	o.alpha = &alpha;
	real(pass, &o);

	o.alpha = &part;
	o.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED;
	for (int32_t i = 1; i < HDR_LEVELS; i++) {
		part = alpha * i / HDR_LEVELS;
		pixman_region32_intersect(&clip, &levels[i], options->clip);
		if (pixman_region32_not_empty(&clip))
			real(pass, &o);
	}
	for (int32_t i = 0; i < HDR_LEVELS; i++)
		pixman_region32_fini(&levels[i]);
	pixman_region32_fini(&clip);
}

/* A rect with some of its corners rounded. */
static void hdr_path(cairo_t *cr, const struct wlr_box *b, double radius,
					 enum corner_location corners) {
	double r = MIN(MAX(radius, 0), MIN(b->width, b->height) / 2.0);
	double x1 = b->x, y1 = b->y, x2 = x1 + b->width, y2 = y1 + b->height;
	double tl = corners & CORNER_LOCATION_TOP_LEFT ? r : 0;
	double tr = corners & CORNER_LOCATION_TOP_RIGHT ? r : 0;
	double br = corners & CORNER_LOCATION_BOTTOM_RIGHT ? r : 0;
	double bl = corners & CORNER_LOCATION_BOTTOM_LEFT ? r : 0;

	cairo_new_sub_path(cr);
	cairo_arc(cr, x1 + tl, y1 + tl, tl, G_PI, 1.5 * G_PI);
	cairo_arc(cr, x2 - tr, y1 + tr, tr, 1.5 * G_PI, 2 * G_PI);
	cairo_arc(cr, x2 - br, y2 - br, br, 0, 0.5 * G_PI);
	cairo_arc(cr, x1 + bl, y2 - bl, bl, 0.5 * G_PI, G_PI);
	cairo_close_path(cr);
}

/* at: the part of the border that the picture shows */
static void hdr_corner_paint(struct hdr_border *b, int32_t i,
							 const struct wlr_box *at,
							 const struct wlr_box *hole) {
	struct hdr_corner_look look;
	bool right = i == 1 || i == 2, bottom = i >= 2;
	Monitor *m;

	wlr_scene_node_set_position(&b->corner[i]->node, at->x, at->y);
	memset(&look, 0, sizeof(look)); /* padding takes part in a memcmp */
	look.w = at->width;
	look.h = at->height;
	/* how thick the two sides are */
	look.x = right ? b->width - hole->x - hole->width : hole->x;
	look.y = bottom ? b->height - hole->y - hole->height : hole->y;
	look.radius = MIN(b->radius, MIN(b->width, b->height) / 2);
	look.hole_radius = b->hole_corners & (1 << i) ? b->hole_radius : 0;
	look.hole_radius =
		MIN(look.hole_radius, MIN(hole->width, hole->height) / 2);
	memcpy(look.color, b->color, sizeof(look.color));
	look.scale = 1;
	wl_list_for_each(m, &mons, link) {
		look.scale = MAX(look.scale, m->wlr_output->scale);
	}
	if (!memcmp(&look, &b->look[i], sizeof(look)))
		return;
	b->look[i] = look;

	CellBuffer *buf = ecalloc(1, sizeof(*buf));
	int32_t pw = (int32_t)ceil(look.w * look.scale);
	int32_t ph = (int32_t)ceil(look.h * look.scale);
	buf->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	cairo_t *cr = cairo_create(buf->surface);
	cairo_scale(cr, (double)pw / look.w, (double)ph / look.h);
	cairo_translate(cr, -at->x, -at->y);
	hdr_path(cr, &(struct wlr_box){0, 0, b->width, b->height}, look.radius,
			 b->corners);
	if (!wlr_box_empty(hole))
		hdr_path(cr, hole, look.hole_radius, b->hole_corners);
	cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
	/* the colors of rects are premultiplied, those of cairo are not */
	float a = look.color[3];
	if (a > 0)
		cairo_set_source_rgba(cr, look.color[0] / a, look.color[1] / a,
							  look.color[2] / a, a);
	else
		cairo_set_source_rgba(cr, 0, 0, 0, 0);
	cairo_fill(cr);
	cairo_destroy(cr);
	cairo_surface_flush(buf->surface);

	wlr_buffer_init(&buf->base, &cell_buffer_impl, pw, ph);
	wlr_scene_buffer_set_buffer(b->corner[i], &buf->base);
	wlr_buffer_drop(&buf->base);
	wlr_scene_buffer_set_dest_size(b->corner[i], look.w, look.h);
}

static void hdr_border_layout(struct hdr_border *b) {
	struct wlr_box all = {0, 0, b->width, b->height}, in;
	enum corner_location corners = b->corners;
	if (!wlr_box_intersection(&in, &all, &b->hole)) {
		in = (struct wlr_box){0, b->height, b->width, 0};
		corners &= CORNER_LOCATION_TOP; /* only a title bar is without a hole */
	}
	int32_t right = in.x + in.width, bottom = in.y + in.height;
	int32_t radius = MIN(b->radius, MIN(b->width, b->height) / 2);
	int32_t hole = MIN(b->hole_radius, MIN(in.width, in.height) / 2);
	int32_t w[4] = {0}, h[4] = {0}; /* of the pictures */

	for (int32_t i = 0; i < 4; i++) {
		int32_t sx = i == 1 || i == 2 ? b->width - right : in.x;
		int32_t sy = i >= 2 ? b->height - bottom : in.y;
		if (corners & (1 << i) && radius > 0 && (sx > 0 || sy > 0)) {
			w[i] = MIN(MAX(radius, sx + hole), (b->width + 1) / 2);
			h[i] = MIN(MAX(radius, sy + hole), b->height);
			hdr_corner_paint(
				b, i,
				&(struct wlr_box){i == 1 || i == 2 ? b->width - w[i] : 0,
								  i >= 2 ? b->height - h[i] : 0, w[i], h[i]},
				&in);
		}
		wlr_scene_node_set_enabled(&b->corner[i]->node, w[i] > 0);
	}

	int32_t left_y = MAX(in.y, h[0]), right_y = MAX(in.y, h[1]);
	struct wlr_box sides[4] = {
		{w[0], 0, b->width - w[0] - w[1], in.y},
		{w[3], bottom, b->width - w[3] - w[2], b->height - bottom},
		{0, left_y, in.x, MIN(bottom, b->height - h[3]) - left_y},
		{right, right_y, b->width - right,
		 MIN(bottom, b->height - h[2]) - right_y},
	};
	for (int32_t i = 0; i < 4; i++) {
		wlr_scene_node_set_position(&b->side[i]->node, sides[i].x, sides[i].y);
		wlr_scene_rect_set_size(b->side[i], GEZERO(sides[i].width),
								GEZERO(sides[i].height));
	}
}
