/* Only in naitre-hdr: stands in for scenefx, which cannot render HDR. Shadows
 * and blur are empty trees here, rounded corners are drawn by corners.h. */
#include <wlr/types/wlr_scene.h>
#include <wlr/util/addon.h>

enum corner_location {
	CORNER_LOCATION_NONE = 0,
	CORNER_LOCATION_TOP_LEFT = 1 << 0,
	CORNER_LOCATION_TOP_RIGHT = 1 << 1,
	CORNER_LOCATION_BOTTOM_RIGHT = 1 << 2,
	CORNER_LOCATION_BOTTOM_LEFT = 1 << 3,
	CORNER_LOCATION_TOP = CORNER_LOCATION_TOP_LEFT | CORNER_LOCATION_TOP_RIGHT,
	CORNER_LOCATION_BOTTOM =
		CORNER_LOCATION_BOTTOM_LEFT | CORNER_LOCATION_BOTTOM_RIGHT,
	CORNER_LOCATION_LEFT =
		CORNER_LOCATION_TOP_LEFT | CORNER_LOCATION_BOTTOM_LEFT,
	CORNER_LOCATION_RIGHT =
		CORNER_LOCATION_TOP_RIGHT | CORNER_LOCATION_BOTTOM_RIGHT,
	CORNER_LOCATION_ALL = CORNER_LOCATION_TOP | CORNER_LOCATION_BOTTOM,
};

struct clipped_region {
	struct wlr_box area;
	int corner_radius;
	enum corner_location corners;
};

/* parsed from the config, but unused */
struct blur_data {
	int num_passes;
	int radius;
	float noise;
	float brightness;
	float contrast;
	float saturation;
};

#define wlr_scene_shadow wlr_scene_tree
#define wlr_scene_shadow_create(parent, ...) wlr_scene_tree_create(parent)
#define wlr_scene_shadow_set_size(shadow, w, h) ((void)(w), (void)(h))
#define wlr_scene_shadow_set_clipped_region(shadow, ...) ((void)(__VA_ARGS__))
#define wlr_scene_optimized_blur wlr_scene_tree
#define wlr_scene_optimized_blur_create(parent, ...)                           \
	wlr_scene_tree_create(parent)
#define wlr_scene_optimized_blur_set_size(...) ((void)0)
#define wlr_scene_optimized_blur_mark_dirty(...) ((void)0)
#define wlr_scene_set_blur_data(...) ((void)0)
#define wlr_scene_buffer_set_backdrop_blur(...) ((void)0)
#define wlr_scene_buffer_set_backdrop_blur_optimized(...) ((void)0)
#define wlr_scene_buffer_set_backdrop_blur_ignore_transparent(...) ((void)0)
#define wlr_scene_buffer_set_corner_radius hdr_round_buffer

/* A rect with a hole and rounded corners: the straight sides are rects, and
 * pictures of the corners go between them. */
struct hdr_border {
	struct wlr_scene_tree *tree;
	struct wlr_scene_rect *side[4];
	struct wlr_scene_buffer *corner[4]; /* top left, clockwise as the enum */
	struct wlr_addon addon;
	int32_t width, height;
	struct wlr_box hole; /* relative to the tree */
	int32_t radius, hole_radius;
	enum corner_location corners, hole_corners;
	float color[4];
	struct hdr_corner_look { /* what a picture shows, to paint it only once */
		int32_t w, h, x, y, radius, hole_radius;
		float color[4], scale;
	} look[4];
};

static void hdr_border_layout(struct hdr_border *b);
static void hdr_round_buffer(struct wlr_scene_buffer *buffer, int32_t radius,
							 enum corner_location corners);
static void hdr_round_as(struct wlr_scene_buffer *buffer,
						 struct wlr_scene_buffer *other);

static void hdr_border_destroy(struct wlr_addon *addon) {
	struct hdr_border *b = wl_container_of(addon, b, addon);
	wlr_addon_finish(&b->addon);
	free(b);
}

static const struct wlr_addon_interface hdr_border_impl = {
	.name = "hdr_border",
	.destroy = hdr_border_destroy,
};

static struct hdr_border *hdr_border_from(struct wlr_scene_tree *tree) {
	struct wlr_addon *addon =
		wlr_addon_find(&tree->node.addons, NULL, &hdr_border_impl);
	struct hdr_border *b = wl_container_of(addon, b, addon);
	return b;
}

static bool hdr_is_border(struct wlr_scene_node *node) {
	return wlr_addon_find(&node->addons, NULL, &hdr_border_impl) != NULL;
}

static bool hdr_no_input(struct wlr_scene_buffer *buffer, double *sx,
						 double *sy) {
	return false;
}

static struct wlr_scene_tree *
hdr_border_create(struct wlr_scene_tree *parent, const float color[static 4]) {
	struct hdr_border *b = ecalloc(1, sizeof(*b));
	b->tree = wlr_scene_tree_create(parent);
	memcpy(b->color, color, sizeof(b->color));
	for (int32_t i = 0; i < 4; i++) {
		b->side[i] = wlr_scene_rect_create(b->tree, 0, 0, color);
		b->corner[i] = wlr_scene_buffer_create(b->tree, NULL);
		b->corner[i]->point_accepts_input = hdr_no_input;
	}
	wlr_addon_init(&b->addon, &b->tree->node.addons, NULL, &hdr_border_impl);
	return b->tree;
}

static void hdr_border_set_size(struct wlr_scene_tree *tree, int width,
								int height) {
	struct hdr_border *b = hdr_border_from(tree);
	b->width = width;
	b->height = height;
	hdr_border_layout(b);
}

static void hdr_border_set_color(struct wlr_scene_tree *tree,
								 const float color[static 4]) {
	struct hdr_border *b = hdr_border_from(tree);
	memcpy(b->color, color, sizeof(b->color));
	for (int32_t i = 0; i < 4; i++)
		wlr_scene_rect_set_color(b->side[i], color);
	hdr_border_layout(b);
}

static void wlr_scene_rect_set_clipped_region(struct wlr_scene_tree *tree,
											  struct clipped_region region) {
	struct hdr_border *b = hdr_border_from(tree);
	b->hole = region.area;
	b->hole_radius = region.corner_radius;
	b->hole_corners = region.corners;
	hdr_border_layout(b);
}

static void wlr_scene_rect_set_corner_radius(struct wlr_scene_tree *tree,
											 int radius,
											 enum corner_location corners) {
	struct hdr_border *b = hdr_border_from(tree);
	b->radius = radius;
	b->corners = corners;
	hdr_border_layout(b);
}

/* The compositor treats the border as any other rect. */
#define wlr_scene_rect_set_size(rect, w, h)                                    \
	_Generic((rect),                                                           \
		struct wlr_scene_tree *: hdr_border_set_size,                          \
		struct wlr_scene_rect *: wlr_scene_rect_set_size)(rect, w, h)
#define wlr_scene_rect_set_color(rect, color)                                  \
	_Generic((rect),                                                           \
		struct wlr_scene_tree *: hdr_border_set_color,                         \
		struct wlr_scene_rect *: wlr_scene_rect_set_color)(rect, color)
