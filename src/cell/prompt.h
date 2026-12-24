/* Cell prompts: a numbered command prompt on the top-left corner of every
 * window, styled after the cells of Arcan's Pipeworld.
 * The nodes live in the client's own scene tree, so they stack, move and hide
 * together with the window. */
#include "eval.h"
#include <drm_fourcc.h>
#include <fcntl.h>
#include <pango/pangocairo.h>
#include <sys/mman.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/render/wlr_texture.h>

#ifndef TESSERACT
#define TESSERACT "tesseract"
#endif

#define CELL_FONT "monospace"
#define CELL_FONT_PX 16
#define CELL_PAD 6
#define CELL_BORDER 2
#define CELL_MIN_W 300
#define CELL_BOX_LINES 8
#define CELL_INPUT_MAX 1024
#define CELL_TYPE_DELAY_MS 40
#define CELL_OCR_MAX_PIXELS 9000000.0

/* Everything the prompt picture depends on besides its text. */
typedef struct {
	int32_t number, maxw, radius;
	bool active, selected;
	double zoom, scale;
	float color[4];
} CellView;

struct Cell {
	struct wlr_scene_tree *tree;
	struct wlr_scene_shadow *shadow;
	struct wlr_scene_buffer *prompt;
	struct wlr_scene_buffer *box; /* result of `read`, draggable */
	CellView view;
	bool dirty;
	char name[64];
	char input[CELL_INPUT_MAX];
	size_t caret;
	char result[128]; /* shown in place of the input when set */
	bool failed;	  /* result is an error message */
	bool reading;
	char *text; /* text behind the box */
};

typedef struct {
	struct wlr_buffer base;
	cairo_surface_t *surface;
} CellBuffer;

typedef struct {
	const char *title, *body;
	int32_t caret; /* byte offset into body, -1 for none */
	int32_t minw, maxw, lines;
	bool failed;
	const CellView *view;
} CellPaint;

typedef struct {
	uint32_t client_id;
	int32_t fd;
	struct wl_event_source *source;
	GString *out;
} CellRead;

typedef struct {
	struct wlr_data_source base;
	char *text;
} CellSource;

typedef struct {
	int32_t fd;
	struct wl_event_source *source;
	char *text;
	size_t off;
} CellWrite;

static bool cell_prompt_on = false;
static bool cell_active = false; /* the focused window's prompt has the keys */
static uint32_t cell_held[32];	 /* keycodes whose release is ours too */

static struct {
	struct wl_event_source *timer;
	uint32_t client_id;
	bool pending, sent;
	char text[CELL_INPUT_MAX];
} cell_typing;

static struct {
	struct wl_listener drop, destroy;
	uint32_t client_id;
	bool dropped;
} cell_drag;

/* ---- numbering ---- */

static bool cell_has_number(Client *c) {
	return c->mon && !c->iskilling && !c->swallowedby &&
		   !client_is_unmanaged(c) && client_surface(c)->mapped;
}

/* Numbers are derived from the opening order, so closing a window never
 * leaves a gap and rearranging windows does not renumber them. */
static int32_t cell_number(Client *c) {
	Client *o;
	int32_t n = 1;
	wl_list_for_each(o, &clients, link) {
		if (cell_has_number(o) && o->ipc_id < c->ipc_id)
			n++;
	}
	return n;
}

static Client *cell_by_number(long number) {
	Client *c;
	wl_list_for_each(c, &clients, link) {
		if (cell_has_number(c) && cell_number(c) == number)
			return c;
	}
	return NULL;
}

static Client *cell_by_id(uint32_t id) {
	Client *c;
	wl_list_for_each(c, &clients, link) {
		if (cell_has_number(c) && c->ipc_id == id)
			return c;
	}
	return NULL;
}

/* Program name ("brave", "gnome-text-editor"), or the app id when the program
 * is an interpreter or unreadable. */
static void cell_read_name(Client *c, char *out, size_t size) {
	static const char *const generic[] = {"python", "electron", "java", "gjs",
										  "node",	"perl",		"wine", "bwrap"};
	char path[64], exe[PATH_MAX];
	const char *name = "";
	ssize_t len;

	snprintf(path, sizeof(path), "/proc/%d/exe", (int32_t)c->pid);
	if (c->pid > 0 && (len = readlink(path, exe, sizeof(exe) - 1)) > 0) {
		exe[len] = '\0';
		name = strrchr(exe, '/') ? strrchr(exe, '/') + 1 : exe;
		/* Nix wrappers: .kitty-wrapped */
		if (*name == '.')
			name++;
		char *suffix = strstr(name, "-wrapped");
		if (suffix)
			*suffix = '\0';
		for (size_t i = 0; i < LENGTH(generic); i++) {
			if (!strncmp(name, generic[i], strlen(generic[i])))
				name = "";
		}
	}
	if (!*name) {
		name = client_get_appid(c);
		if (strrchr(name, '.') && strrchr(name, '.')[1])
			name = strrchr(name, '.') + 1;
	}
	char *valid = g_utf8_make_valid(name, -1);
	g_utf8_strncpy(out, valid, (size - 1) / 4);
	g_free(valid);
}

/* ---- drawing ---- */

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

/* Draws a cell (title row above a dark body) into node, and returns its size
 * before zooming. */
static void cell_paint(struct wlr_scene_buffer *node, const CellPaint *p,
					   int32_t *w, int32_t *h) {
	const CellView *v = p->view;
	PangoContext *ctx =
		pango_font_map_create_context(pango_cairo_font_map_get_default());
	PangoFontDescription *font = pango_font_description_from_string(CELL_FONT);
	PangoLayout *title = pango_layout_new(ctx), *body = pango_layout_new(ctx);
	int32_t tw, th, bw, bh, edge = CELL_BORDER + CELL_PAD;
	double r = v->scale * v->zoom, bar = v->selected ? 0.9 : 0.75;
	const float *col = v->color;
	bool dark_ink = col[0] * 0.3 + col[1] * 0.59 + col[2] * 0.11 > 0.45;

	pango_font_description_set_absolute_size(font, CELL_FONT_PX * PANGO_SCALE);
	pango_layout_set_font_description(title, font);
	pango_layout_set_font_description(body, font);
	pango_layout_set_text(title, p->title, -1);
	pango_layout_set_text(body, *p->body ? p->body : " ", -1);
	pango_layout_set_single_paragraph_mode(title, true);
	pango_layout_get_pixel_size(title, &tw, &th);
	pango_layout_get_pixel_size(body, &bw, &bh);

	*w = MIN(MAX(MAX(tw, bw + CELL_PAD) + 2 * edge, p->minw), p->maxw);
	if (p->lines > 1) {
		pango_layout_set_height(body, -p->lines);
		pango_layout_set_ellipsize(body, PANGO_ELLIPSIZE_END);
		pango_layout_set_width(body, MAX(1, *w - 2 * edge) * PANGO_SCALE);
		/* the height limit is per paragraph: cut the rest by clipping */
		pango_layout_get_pixel_size(body, NULL, &bh);
		bh = MIN(bh, p->lines * th);
	} else {
		pango_layout_set_single_paragraph_mode(body, true);
		bh = th;
	}
	pango_layout_set_ellipsize(title, PANGO_ELLIPSIZE_END);
	pango_layout_set_width(title, MAX(1, *w - 2 * edge) * PANGO_SCALE);
	*h = th + bh + 2 * CELL_BORDER + 2 * CELL_PAD + 2;

	CellBuffer *b = ecalloc(1, sizeof(*b));
	int32_t pw = MAX(1, (int32_t)ceil(*w * r));
	int32_t ph = MAX(1, (int32_t)ceil(*h * r));
	b->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	cairo_t *cr = cairo_create(b->surface);
	cairo_scale(cr, (double)pw / *w, (double)ph / *h);
	pango_cairo_update_layout(cr, title);
	pango_cairo_update_layout(cr, body);

	/* frame and title row */
	double half = CELL_BORDER / 2.0;
	cell_rounded(cr, half, half, *w - CELL_BORDER, *h - CELL_BORDER, v->radius);
	cairo_set_source_rgba(cr, col[0] * bar, col[1] * bar, col[2] * bar, 0.88);
	cairo_fill_preserve(cr);
	cairo_set_source_rgb(cr, col[0], col[1], col[2]);
	cairo_set_line_width(cr, CELL_BORDER);
	cairo_stroke(cr);
	double ink = dark_ink ? 0.05 : 0.95;
	cairo_set_source_rgba(cr, ink, ink, ink, v->selected ? 1 : 0.8);
	cairo_move_to(cr, edge, CELL_BORDER + CELL_PAD / 2);
	pango_cairo_show_layout(cr, title);

	/* body */
	double bx = CELL_BORDER + 3, by = CELL_BORDER + CELL_PAD / 2 + th + 1;
	double biw = *w - 2 * bx, bih = *h - by - CELL_BORDER - 3;
	cell_rounded(cr, bx + 0.5, by + 0.5, biw - 1, bih - 1, v->radius - 4);
	cairo_set_source_rgba(cr, 0.07, 0.08, 0.06, 0.9);
	cairo_fill_preserve(cr);
	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);

	cairo_rectangle(cr, bx + 2, by, MAX(0, biw - 4), bih);
	cairo_clip(cr);
	double ty = by + (bih - bh) / 2, scroll = 0;
	PangoRectangle caret = {0};
	if (p->caret >= 0) {
		pango_layout_index_to_pos(body, p->caret, &caret);
		scroll = MAX(0, pango_units_to_double(caret.x) + 2 * edge - *w);
	}
	if (p->failed)
		cairo_set_source_rgb(cr, 1, 0.5, 0.45);
	else
		cairo_set_source_rgba(cr, 0.95, 0.95, 0.9, v->selected ? 1 : 0.75);
	cairo_move_to(cr, edge - scroll, ty);
	pango_cairo_show_layout(cr, body);
	if (p->caret >= 0) {
		double cx = edge - scroll + pango_units_to_double(caret.x);
		cairo_set_source_rgb(cr, col[0], col[1], col[2]);
		if (v->active) {
			cairo_rectangle(cr, cx, ty, 1.5, bh);
			cairo_fill(cr);
		} else { /* hollow while the keys go elsewhere */
			cairo_rectangle(cr, cx + 0.5, ty + 1.5, bh * 0.45, bh - 3);
			cairo_stroke(cr);
		}
	}

	cairo_destroy(cr);
	cairo_surface_flush(b->surface);
	g_object_unref(title);
	g_object_unref(body);
	g_object_unref(ctx);
	pango_font_description_free(font);

	wlr_buffer_init(&b->base, &cell_buffer_impl, pw, ph);
	wlr_scene_buffer_set_buffer(node, &b->base);
	wlr_buffer_drop(&b->base);
	wlr_scene_buffer_set_dest_size(node, MAX(1, (int32_t)round(*w * v->zoom)),
								   MAX(1, (int32_t)round(*h * v->zoom)));
}

static struct Cell *cell_get(Client *c) {
	struct Cell *cell = c->cell;
	if (cell)
		return cell;

	cell = c->cell = ecalloc(1, sizeof(*cell));
	cell->tree = wlr_scene_tree_create(c->scene);
	cell->shadow = wlr_scene_shadow_create(cell->tree, 0, 0, 0, 8,
										   (float[4]){0, 0, 0, 0.6f});
	cell->prompt = wlr_scene_buffer_create(cell->tree, NULL);
	cell->dirty = true;
	cell_read_name(c, cell->name, sizeof(cell->name));
	return cell;
}

static void cell_drop_box(struct Cell *cell) {
	if (cell->box)
		wlr_scene_node_destroy(&cell->box->node);
	cell->box = NULL;
	free(cell->text);
	cell->text = NULL;
}

/* Must run before the client's scene tree is snapshotted or destroyed. */
static void cell_destroy(Client *c) {
	if (!c->cell)
		return;
	cell_drop_box(c->cell); /* may currently hang off the drag icon */
	wlr_scene_node_destroy(&c->cell->tree->node);
	free(c->cell);
	c->cell = NULL;
}

static void cell_changed(struct Cell *cell) {
	cell->dirty = true;
	request_fresh_all_monitors();
}

/* Called for every client on every frame; repaints only on changes. */
static void cell_draw(Client *c) {
	if (!cell_prompt_on || !cell_has_number(c)) {
		if (c->cell)
			wlr_scene_node_set_enabled(&c->cell->tree->node, false);
		return;
	}

	struct Cell *cell = cell_get(c);
	Monitor *m = c->mon;
	bool infinite =
		is_infinite_layout(m) && !c->isfullscreen && !c->ismaximizescreen;
	double z = infinite ? infinite_zoom_of(m) : 1.0;
	int32_t x = 0, y = 0, vis = (int32_t)(c->animation.current.width * z);

	/* keep the prompt on the visible part of a window scrolled off-screen */
	if (!infinite) {
		int32_t left = MAX(c->scene->node.x, m->m.x);
		int32_t right = MIN(c->scene->node.x + vis, m->m.x + m->m.width);
		x = left - c->scene->node.x;
		y = MAX(0, m->m.y - c->scene->node.y);
		vis = right - left;
	}
	wlr_scene_node_set_enabled(&cell->tree->node, vis > 0);
	if (vis <= 0)
		return;
	wlr_scene_node_set_position(&cell->tree->node, x, y);

	CellView v;
	memset(&v, 0, sizeof(v)); /* padding takes part in the memcmp below */
	v.number = cell_number(c);
	v.maxw = MAX(40, (int32_t)(vis / z));
	v.radius = border_radius;
	v.selected = selmon && selmon->sel == c;
	v.active = v.selected && cell_active;
	v.zoom = z;
	v.scale = m->wlr_output->scale;
	memcpy(v.color, v.selected ? focuscolor : bordercolor, sizeof(v.color));
	if (!cell->dirty && !memcmp(&v, &cell->view, sizeof(v)))
		return;
	cell->view = v;
	cell->dirty = false;

	char title[sizeof(cell->name) + CELL_INPUT_MAX + 32];
	bool done = *cell->result;
	int32_t w, h, bw, bh;
	snprintf(title, sizeof(title), "%s[%d]: %s", cell->name, v.number,
			 done		? cell->input
			 : v.active ? "(edit)"
						: "");
	cell_paint(cell->prompt,
			   &(CellPaint){.title = title,
							.body = done ? cell->result : cell->input,
							.caret = done ? -1 : (int32_t)cell->caret,
							.minw = CELL_MIN_W,
							.maxw = v.maxw,
							.lines = 1,
							.failed = done && cell->failed,
							.view = &v},
			   &w, &h);

	int32_t sw = (int32_t)round(w * z), sh = (int32_t)round(h * z);
	wlr_scene_shadow_set_size(cell->shadow, sw + 16, sh + 16);
	wlr_scene_node_set_position(&cell->shadow->node, -4, -4);
	wlr_scene_shadow_set_clipped_region(
		cell->shadow,
		(struct clipped_region){.area = {4, 4, sw, sh},
								.corner_radius = v.radius,
								.corners = CORNER_LOCATION_ALL});

	if (cell->box) {
		snprintf(title, sizeof(title), "%s[%d] text: drag me", cell->name,
				 v.number);
		cell_paint(cell->box,
				   &(CellPaint){.title = title,
								.body = cell->text,
								.caret = -1,
								.minw = 200,
								.maxw = 420,
								.lines = CELL_BOX_LINES,
								.view = &v},
				   &bw, &bh);
		if (!seat->drag)
			wlr_scene_node_set_position(&cell->box->node, sw + 8, 0);
	}
}

/* ---- read: OCR of the window contents ---- */

typedef struct {
	cairo_t *cr;
	bool ok;
} CellGrab;

static void cell_grab_surface(struct wlr_surface *s, int32_t sx, int32_t sy,
							  void *data) {
	CellGrab *g = data;
	struct wlr_texture *t = wlr_surface_get_texture(s);
	if (!t || !s->current.width || !s->current.height)
		return;

	cairo_surface_t *img =
		cairo_image_surface_create(CAIRO_FORMAT_ARGB32, t->width, t->height);
	if (cairo_surface_status(img) == CAIRO_STATUS_SUCCESS &&
		wlr_texture_read_pixels(
			t, &(struct wlr_texture_read_pixels_options){
				   .data = cairo_image_surface_get_data(img),
				   .format = DRM_FORMAT_ARGB8888,
				   .stride = cairo_image_surface_get_stride(img)})) {
		cairo_surface_mark_dirty(img);
		cairo_save(g->cr);
		cairo_translate(g->cr, sx, sy);
		cairo_scale(g->cr, (double)s->current.width / t->width,
					(double)s->current.height / t->height);
		cairo_set_source_surface(g->cr, img, 0, 0);
		cairo_paint(g->cr);
		cairo_restore(g->cr);
		g->ok = true;
	}
	cairo_surface_destroy(img);
}

/* The window as a PGM image in anonymous memory, or -1. Doubled in size and
 * dark-on-light, which is what tesseract reads best. */
static int32_t cell_grab_window(Client *c) {
	static uint32_t serial;
	struct wlr_surface *s = client_surface(c);
	int32_t lw = s->current.width, lh = s->current.height;
	if (lw <= 0 || lh <= 0)
		return -1;

	double k = MIN(2.0, sqrt(CELL_OCR_MAX_PIXELS / ((double)lw * lh)));
	int32_t w = MAX(1, (int32_t)(lw * k)), h = MAX(1, (int32_t)(lh * k));
	cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
	CellGrab g = {.cr = cairo_create(img)};
	cairo_scale(g.cr, k, k);
	wlr_surface_for_each_surface(s, cell_grab_surface, &g);
	cairo_destroy(g.cr);
	cairo_surface_flush(img);

	char name[64], header[64];
	int32_t fd = -1;
	int32_t hl = snprintf(header, sizeof(header), "P5\n%d %d\n255\n", w, h);
	size_t size = hl + (size_t)w * h;
	uint8_t *out = MAP_FAILED;
	if (g.ok && cairo_surface_status(img) == CAIRO_STATUS_SUCCESS) {
		snprintf(name, sizeof(name), "/naitre-cell-%d-%u", (int32_t)getpid(),
				 serial++);
		fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
		if (fd >= 0) {
			shm_unlink(name);
			if (ftruncate(fd, size) == 0)
				out = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
						   0);
		}
	}
	if (out == MAP_FAILED) {
		if (fd >= 0)
			close(fd);
		cairo_surface_destroy(img);
		return -1;
	}

	memcpy(out, header, hl);
	const uint8_t *px = cairo_image_surface_get_data(img);
	int32_t stride = cairo_image_surface_get_stride(img);
	uint8_t *gray = out + hl;
	uint64_t sum = 0;
	for (int32_t y = 0; y < h; y++) {
		const uint32_t *row = (const uint32_t *)(px + (size_t)y * stride);
		for (int32_t x = 0; x < w; x++) {
			uint32_t p = row[x];
			uint8_t l = (((p >> 16) & 0xff) * 77 + ((p >> 8) & 0xff) * 150 +
						 (p & 0xff) * 29) >>
						8;
			gray[(size_t)y * w + x] = l;
			sum += l;
		}
	}
	if (sum / ((uint64_t)w * h) < 128) {
		for (size_t i = 0; i < (size_t)w * h; i++)
			gray[i] = 255 - gray[i];
	}
	munmap(out, size);
	cairo_surface_destroy(img);
	return fd;
}

static void cell_say(struct Cell *cell, bool failed, const char *msg) {
	snprintf(cell->result, sizeof(cell->result), "%s", msg);
	cell->failed = failed;
	cell_changed(cell);
}

static int32_t cell_read_output(int32_t fd, uint32_t mask, void *data) {
	CellRead *job = data;
	char buf[4096];
	ssize_t n = read(fd, buf, sizeof(buf));

	if (n > 0) {
		g_string_append_len(job->out, buf, n);
		return 0;
	}
	if (n < 0 && (errno == EINTR || errno == EAGAIN))
		return 0;

	Client *c = cell_by_id(job->client_id);
	if (c && c->cell) {
		struct Cell *cell = c->cell;
		char msg[64];
		cell->reading = false;
		if (job->out->str[0] == '\x01') { /* see cell_read() */
			cell_say(cell, true, "tesseract is not installed");
		} else {
			char *text = g_strstrip(g_utf8_make_valid(job->out->str, -1));
			if (*text) {
				cell_drop_box(cell);
				cell->text = strdup(text);
				cell->box = wlr_scene_buffer_create(cell->tree, NULL);
				/* the box can reach past the window's edge */
				wlr_scene_node_raise_to_top(&c->scene->node);
				snprintf(msg, sizeof(msg), "%ld characters",
						 g_utf8_strlen(text, -1));
				cell_say(cell, false, msg);
			} else {
				cell_say(cell, true, "no text found");
			}
			g_free(text);
		}
	}
	wl_event_source_remove(job->source);
	close(job->fd);
	g_string_free(job->out, true);
	free(job);
	return 0;
}

static void cell_read(Client *c) {
	struct Cell *cell = c->cell;
	int32_t out[2], img;

	if (cell->reading)
		return;
	if ((img = cell_grab_window(c)) < 0) {
		cell_say(cell, true, "could not capture this window");
		return;
	}
	if (pipe(out) < 0) {
		close(img);
		cell_say(cell, true, strerror(errno));
		return;
	}
	fcntl(out[0], F_SETFD, FD_CLOEXEC);

	pid_t pid = fork();
	if (pid == 0) {
		lseek(img, 0, SEEK_SET);
		dup2(img, STDIN_FILENO);
		dup2(out[1], STDOUT_FILENO);
		close(img);
		close(out[1]);
		/* shortcut: English model only, add an option when needed */
		execlp(TESSERACT, "tesseract", "stdin", "stdout", "-l", "eng", "-c",
			   "preserve_interword_spaces=1", "-c", "page_separator=",
			   (char *)NULL);
		if (write(STDOUT_FILENO, "\x01", 1) < 0)
			_exit(126);
		_exit(127);
	}
	close(img);
	close(out[1]);
	if (pid < 0) {
		close(out[0]);
		cell_say(cell, true, strerror(errno));
		return;
	}

	CellRead *job = ecalloc(1, sizeof(*job));
	job->client_id = c->ipc_id;
	job->fd = out[0];
	job->out = g_string_new(NULL);
	job->source = wl_event_loop_add_fd(event_loop, out[0], WL_EVENT_READABLE,
									   cell_read_output, job);
	cell->reading = true;
	cell_say(cell, false, "reading...");
}

/* ---- dragging the box ---- */

static int32_t cell_write_text(int32_t fd, uint32_t mask, void *data) {
	CellWrite *w = data;
	size_t left = strlen(w->text + w->off);
	ssize_t n = left ? write(fd, w->text + w->off, left) : 0;

	if (n < 0 && (errno == EAGAIN || errno == EINTR))
		return 0;
	if (n > 0 && (size_t)n < left) {
		w->off += n;
		return 0;
	}
	wl_event_source_remove(w->source);
	close(w->fd);
	free(w->text);
	free(w);
	return 0;
}

static void cell_source_send(struct wlr_data_source *base, const char *mime,
							 int32_t fd) {
	CellSource *s = wl_container_of(base, s, base);
	CellWrite *w = ecalloc(1, sizeof(*w));

	/* the receiver may read slowly: never block the compositor on it */
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	w->fd = fd;
	w->text = strdup(s->text);
	w->source = wl_event_loop_add_fd(event_loop, fd, WL_EVENT_WRITABLE,
									 cell_write_text, w);
	if (!w->source) {
		close(fd);
		free(w->text);
		free(w);
	}
}

static void cell_source_destroy(struct wlr_data_source *base) {
	CellSource *s = wl_container_of(base, s, base);
	free(s->text);
	free(s);
}

static const struct wlr_data_source_impl cell_source_impl = {
	.send = cell_source_send,
	.destroy = cell_source_destroy,
};

static void cell_drag_dropped(struct wl_listener *l, void *data) {
	cell_drag.dropped = true;
}

/* Keyboard enter events are suppressed during a drag, so catch up after it. */
static void cell_refocus(void *data) {
	Client *c = NULL;
	if (cell_drag.dropped) /* keep typing where the text went */
		xytonode(cursor->x, cursor->y, NULL, &c, NULL, NULL, NULL);
	focusclient(c ? c : focustop(selmon), 1);
	motionnotify(0, NULL, 0, 0, 0, 0);
}

static void cell_drag_ended(struct wl_listener *l, void *data) {
	Client *c = cell_by_id(cell_drag.client_id);

	wl_list_remove(&cell_drag.drop.link);
	wl_list_remove(&cell_drag.destroy.link);
	if (c && c->cell && c->cell->box) {
		if (cell_drag.dropped)
			cell_drop_box(c->cell);
		else
			wlr_scene_node_reparent(&c->cell->box->node, c->cell->tree);
		cell_changed(c->cell);
	}
	if (cell_drag.dropped)
		cell_active = false;
	wl_event_loop_add_idle(event_loop, cell_refocus, NULL);
}

static void cell_start_drag(Client *c, struct wlr_pointer_button_event *event) {
	static const char *const mimes[] = {"text/plain;charset=utf-8",
										"text/plain", "UTF8_STRING", "TEXT",
										"STRING"};
	struct wlr_seat_client *sc = wlr_seat_client_for_wl_client(
		seat, wl_resource_get_client(client_surface(c)->resource));
	if (!sc || seat->drag)
		return;

	CellSource *s = ecalloc(1, sizeof(*s));
	wlr_data_source_init(&s->base, &cell_source_impl);
	s->base.actions = WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;
	s->text = strdup(c->cell->text);
	for (size_t i = 0; i < LENGTH(mimes); i++) {
		char **mime = wl_array_add(&s->base.mime_types, sizeof(*mime));
		if (mime)
			*mime = strdup(mimes[i]);
	}

	struct wlr_drag *drag = wlr_drag_create(sc, &s->base, NULL);
	if (!drag) {
		wlr_data_source_destroy(&s->base);
		return;
	}
	cell_drag.client_id = c->ipc_id;
	cell_drag.dropped = false;
	cell_drag.drop.notify = cell_drag_dropped;
	cell_drag.destroy.notify = cell_drag_ended;
	wl_signal_add(&drag->events.drop, &cell_drag.drop);
	wl_signal_add(&drag->events.destroy, &cell_drag.destroy);

	/* The seat ends the drag on release of the button it saw pressed last;
	 * without pointer focus no client receives this press. */
	wlr_seat_pointer_notify_clear_focus(seat);
	wlr_seat_pointer_notify_button(seat, event->time_msec, event->button,
								   event->state);
	wlr_seat_start_pointer_drag(seat, drag, wl_display_next_serial(dpy));

	wlr_scene_node_reparent(&c->cell->box->node, drag_icon);
	wlr_scene_node_set_position(&c->cell->box->node, 12, 12);
	motionnotify(0, NULL, 0, 0, 0, 0);
}

/* A button press no mouse binding wanted. True when a prompt or box used it. */
static bool cell_button(struct wlr_pointer_button_event *event,
						struct wlr_surface *surface) {
	double nx, ny;
	Client *c;

	if (!cell_prompt_on || locked)
		return false;
	if (surface) { /* clicked into a window: it gets the keys back */
		cell_active = false;
		request_fresh_all_monitors();
		return false;
	}
	struct wlr_scene_node *node =
		wlr_scene_node_at(&scene->tree.node, cursor->x, cursor->y, &nx, &ny);
	wl_list_for_each(c, &clients, link) {
		if (!node || !c->cell)
			continue;
		bool box = c->cell->box && node == &c->cell->box->node;
		if (!box && node != &c->cell->prompt->node)
			continue;
		focusclient(c, 1);
		cell_active = true;
		if (box && event->button == BTN_LEFT)
			cell_start_drag(c, event);
		request_fresh_all_monitors();
		return true;
	}
	return false;
}

/* ---- type: simulated keyboard input ---- */

/* Finds the key (evdev code) and modifiers that produce cp. */
static bool cell_find_key(struct xkb_keymap *km, xkb_layout_index_t layout,
						  uint32_t cp, uint32_t *key, xkb_mod_mask_t *mods) {
	xkb_keysym_t want = cp == '\n'	 ? XKB_KEY_Return
						: cp == '\t' ? XKB_KEY_Tab
									 : XKB_KEY_NoSymbol;
	xkb_mod_index_t lock = xkb_keymap_mod_get_index(km, XKB_MOD_NAME_CAPS);

	for (xkb_keycode_t kc = xkb_keymap_min_keycode(km);
		 kc <= xkb_keymap_max_keycode(km); kc++) {
		xkb_layout_index_t n = xkb_keymap_num_layouts_for_key(km, kc);
		if (!n)
			continue;
		xkb_layout_index_t l = layout % n;
		xkb_level_index_t levels = xkb_keymap_num_levels_for_key(km, kc, l);
		for (xkb_level_index_t lv = 0; lv < levels; lv++) {
			const xkb_keysym_t *syms;
			xkb_mod_mask_t masks[16];
			if (xkb_keymap_key_get_syms_by_level(km, kc, l, lv, &syms) != 1)
				continue;
			if (want ? syms[0] != want : xkb_keysym_to_utf32(syms[0]) != cp)
				continue;
			size_t count = xkb_keymap_key_get_mods_for_level(
				km, kc, l, lv, masks, LENGTH(masks));
			for (size_t i = 0; i < count; i++) {
				if (lock != XKB_MOD_INVALID && (masks[i] & (1u << lock)))
					continue;
				*key = kc - 8;
				*mods = masks[i];
				return true;
			}
		}
	}
	return false;
}

static void cell_send_text(const char *text) {
	struct wlr_keyboard *kb = &kb_group->wlr_group->keyboard;
	xkb_layout_index_t layout =
		xkb_state_serialize_layout(kb->xkb_state, XKB_STATE_LAYOUT_EFFECTIVE);
	struct wlr_keyboard_modifiers m = {.group = layout};
	struct timespec now;
	uint32_t key;
	xkb_mod_mask_t mods;

	wlr_seat_set_keyboard(seat, kb);
	wlr_seat_keyboard_notify_modifiers(seat, &m);
	for (const char *p = text; *p; p = g_utf8_next_char(p)) {
		if (!cell_find_key(kb->keymap, layout, g_utf8_get_char(p), &key, &mods))
			continue;
		if (mods != m.depressed) {
			m.depressed = mods;
			wlr_seat_keyboard_notify_modifiers(seat, &m);
		}
		clock_gettime(CLOCK_MONOTONIC, &now);
		uint32_t ms = now.tv_sec * 1000 + now.tv_nsec / 1000000;
		wlr_seat_keyboard_notify_key(seat, ms, key,
									 WL_KEYBOARD_KEY_STATE_PRESSED);
		wlr_seat_keyboard_notify_key(seat, ms, key,
									 WL_KEYBOARD_KEY_STATE_RELEASED);
	}
	wlr_seat_keyboard_notify_modifiers(seat, &kb->modifiers);
}

static void cell_enter(Client *c) {
	wlr_seat_set_keyboard(seat, &kb_group->wlr_group->keyboard);
	/* no pressed keys: Return is usually still down from the prompt */
	wlr_seat_keyboard_notify_enter(
		seat, client_surface(c), NULL, 0,
		&kb_group->wlr_group->keyboard.modifiers);
	client_activate_surface(client_surface(c), 1);
}

/* Focus the target, type, give the focus back. The pauses let X11 windows
 * follow, whose focus travels on a different connection than the keys. */
static int32_t cell_type_step(void *data) {
	Client *c = cell_by_id(cell_typing.client_id);
	Client *sel = selmon ? selmon->sel : NULL;

	if (!locked && c && !cell_typing.sent) {
		cell_typing.sent = true;
		if (seat->keyboard_state.focused_surface == client_surface(c))
			cell_send_text(cell_typing.text);
		wl_event_source_timer_update(cell_typing.timer, CELL_TYPE_DELAY_MS);
		return 0;
	}
	cell_typing.pending = false;
	if (locked || exclusive_focus)
		return 0;
	if (c && c != sel)
		client_activate_surface(client_surface(c), 0);
	if (sel && cell_has_number(sel))
		cell_enter(sel);
	return 0;
}

static const char *cell_type(const char *args) {
	struct wlr_keyboard *kb = &kb_group->wlr_group->keyboard;
	static char err[64];
	long number;
	uint32_t key;
	xkb_mod_mask_t mods;

	if (cell_typing.pending)
		return "still typing";
	const char *msg = cell_parse_type(args, &number, cell_typing.text);
	if (msg)
		return msg;
	Client *c = cell_by_number(number);
	if (!c) {
		snprintf(err, sizeof(err), "no cell %ld", number);
		return err;
	}
	xkb_layout_index_t layout =
		xkb_state_serialize_layout(kb->xkb_state, XKB_STATE_LAYOUT_EFFECTIVE);
	/* shortcut: limited to characters of the current keyboard layout, needs a
	 * generated keymap when text from elsewhere has to be typed */
	for (const char *p = cell_typing.text; *p; p = g_utf8_next_char(p)) {
		if (!cell_find_key(kb->keymap, layout, g_utf8_get_char(p), &key,
						   &mods)) {
			snprintf(err, sizeof(err), "no key for \"%.*s\" in this layout",
					 (int32_t)(g_utf8_next_char(p) - p), p);
			return err;
		}
	}

	if (!cell_typing.timer)
		cell_typing.timer =
			wl_event_loop_add_timer(event_loop, cell_type_step, NULL);
	cell_typing.client_id = c->ipc_id;
	cell_typing.pending = true;
	cell_typing.sent = false;
	cell_enter(c);
	wl_event_source_timer_update(cell_typing.timer, CELL_TYPE_DELAY_MS);
	return NULL;
}

/* ---- input line ---- */

static void cell_run(Client *c) {
	struct Cell *cell = c->cell;
	const char *cmd = cell->input, *err;
	char msg[64];
	double v;

	g_strstrip(cell->input);
	cell->caret = strlen(cell->input);
	if (!*cmd)
		return;
	if (!strcmp(cmd, "exit")) {
		cell->input[0] = '\0';
		cell->caret = 0;
		pending_kill_client(c);
	} else if (!strcmp(cmd, "read")) {
		cell_read(c);
	} else if (!strncmp(cmd, "type", 4) && (!cmd[4] || cmd[4] == ' ')) {
		err = cell_type(cmd + 4);
		cell_say(cell, err, err ? err : "typed");
	} else if ((err = cell_eval(cmd, &v))) {
		cell_say(cell, true, err);
	} else {
		snprintf(msg, sizeof(msg), "%.15g", v == 0 ? 0.0 : v);
		cell_say(cell, false, msg);
	}
}

static void cell_edit(Client *c, struct xkb_state *state, uint32_t keycode,
					  uint32_t mods) {
	struct Cell *cell = cell_get(c);
	xkb_keysym_t sym = xkb_state_key_get_one_sym(state, keycode);
	char *in = cell->input, *at = in + cell->caret, utf8[16];
	bool done = *cell->result;
	size_t len = strlen(in);
	int32_t n;

	if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) {
		if (!done)
			cell_run(c);
	} else if (sym == XKB_KEY_Escape) {
		/* first clears the cell, then hands the keys back to the window */
		if (done || len || cell->box) {
			cell_drop_box(cell);
			in[0] = '\0';
			cell->caret = 0;
		} else {
			cell_active = false;
		}
	} else if (sym == XKB_KEY_BackSpace) {
		if (cell->caret) {
			char *prev = g_utf8_prev_char(at);
			memmove(prev, at, strlen(at) + 1);
			cell->caret = prev - in;
		}
	} else if (sym == XKB_KEY_Delete) {
		if (*at) {
			char *next = g_utf8_next_char(at);
			memmove(at, next, strlen(next) + 1);
		}
	} else if (sym == XKB_KEY_Left) {
		if (cell->caret)
			cell->caret = g_utf8_prev_char(at) - in;
	} else if (sym == XKB_KEY_Right) {
		if (*at)
			cell->caret = g_utf8_next_char(at) - in;
	} else if (sym == XKB_KEY_Home) {
		cell->caret = 0;
	} else if (sym == XKB_KEY_End) {
		cell->caret = len;
	} else {
		/* shortcut: no dead keys/compose or input methods in the prompt */
		n = xkb_state_key_get_utf8(state, keycode, utf8, sizeof(utf8));
		if (n <= 0 || n >= (int32_t)sizeof(utf8) || (uint8_t)utf8[0] < ' ' ||
			utf8[0] == 0x7f ||
			(mods & (WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT | WLR_MODIFIER_LOGO)))
			return;
		if (done) { /* typing over a result starts a new command */
			in[0] = '\0';
			len = cell->caret = 0;
			at = in;
		}
		if (len + n >= CELL_INPUT_MAX)
			return;
		memmove(at + n, at, strlen(at) + 1);
		memcpy(at, utf8, n);
		cell->caret += n;
	}
	if (sym != XKB_KEY_Return && sym != XKB_KEY_KP_Enter)
		cell->result[0] = '\0';
	cell_changed(cell);
}

static Client *cell_key_target(void) {
	Client *c = selmon ? selmon->sel : NULL;
	if (!cell_prompt_on || !cell_active || locked || exclusive_focus || !c ||
		!cell_has_number(c))
		return NULL;
	/* launchers, popups and the like keep their keyboard focus */
	return cell_typing.pending ||
				   seat->keyboard_state.focused_surface == client_surface(c)
			   ? c
			   : NULL;
}

static bool cell_key_held(uint32_t keycode) {
	for (size_t i = 0; i < LENGTH(cell_held); i++) {
		if (cell_held[i] == keycode)
			return true;
	}
	return false;
}

/* A key no binding wanted. True when a prompt used it. */
static bool cell_key(struct wlr_keyboard *kb, uint32_t keycode, uint32_t mods,
					 bool pressed) {
	size_t i;

	if (!pressed) { /* releases go to whoever got the press */
		for (i = 0; i < LENGTH(cell_held); i++) {
			if (cell_held[i] == keycode) {
				cell_held[i] = 0;
				return true;
			}
		}
		return false;
	}
	Client *c = cell_key_target();
	if (!c)
		return false;
	for (i = 0; i < LENGTH(cell_held); i++) {
		if (!cell_held[i]) {
			cell_held[i] = keycode;
			break;
		}
	}
	cell_edit(c, kb->xkb_state, keycode, mods);
	return true;
}

static void cell_key_repeat(struct wlr_keyboard *kb, uint32_t keycode,
							uint32_t mods) {
	Client *c = cell_key_target();
	if (c)
		cell_edit(c, kb->xkb_state, keycode, mods);
}

int32_t toggle_cell_prompt(const Arg *arg) {
	cell_prompt_on = !cell_prompt_on;
	cell_active = cell_prompt_on;
	request_fresh_all_monitors();
	return 0;
}
