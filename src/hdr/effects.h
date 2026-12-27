/* Only in naitre-hdr: stands in for scenefx, which cannot render HDR. Shadows
 * and blur are empty trees here, and rounded corners are left out. */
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
#define wlr_scene_buffer_set_corner_radius(...) ((void)0)
#define wlr_scene_rect_set_corner_radius(...) ((void)0)

/* A rect with a hole, made of the four rects around the hole. */
struct hdr_border {
	struct wlr_scene_tree *tree;
	struct wlr_scene_rect *part[4];
	struct wlr_addon addon;
	int32_t width, height;
	struct wlr_box hole; /* relative to the tree */
};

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

static struct wlr_scene_tree *
hdr_border_create(struct wlr_scene_tree *parent, const float color[static 4]) {
	struct hdr_border *b = ecalloc(1, sizeof(*b));
	b->tree = wlr_scene_tree_create(parent);
	for (int32_t i = 0; i < 4; i++)
		b->part[i] = wlr_scene_rect_create(b->tree, 0, 0, color);
	wlr_addon_init(&b->addon, &b->tree->node.addons, NULL, &hdr_border_impl);
	return b->tree;
}

static void hdr_border_layout(struct hdr_border *b) {
	struct wlr_box all = {0, 0, b->width, b->height}, in;
	if (!wlr_box_intersection(&in, &all, &b->hole))
		in = (struct wlr_box){0, b->height, b->width, 0};
	int32_t right = in.x + in.width, bottom = in.y + in.height;
	struct wlr_box parts[4] = {
		{0, 0, b->width, in.y},
		{0, bottom, b->width, b->height - bottom},
		{0, in.y, in.x, in.height},
		{right, in.y, b->width - right, in.height},
	};
	for (int32_t i = 0; i < 4; i++) {
		wlr_scene_node_set_position(&b->part[i]->node, parts[i].x, parts[i].y);
		wlr_scene_rect_set_size(b->part[i], parts[i].width, parts[i].height);
	}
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
	for (int32_t i = 0; i < 4; i++)
		wlr_scene_rect_set_color(b->part[i], color);
}

static void wlr_scene_rect_set_clipped_region(struct wlr_scene_tree *tree,
											  struct clipped_region region) {
	struct hdr_border *b = hdr_border_from(tree);
	b->hole = region.area;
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
