/* Color filters. Windows are filtered on the GPU: whenever a surface shows a
 * new buffer, a recolored copy takes its place in the scene. */

/* A surface buffer node currently showing a recolored copy. */
typedef struct {
	struct wl_list link; /* Cell::filtered */
	struct wlr_scene_buffer *node;
	struct wl_listener node_destroy;
	struct wlr_swapchain *swapchain;
	struct wlr_buffer *shown; /* kept locked, so the node keeps pointing to it */
} CellFiltered;

static const char cell_vertex_src[] =
	"attribute vec2 pos; varying vec2 uv;\n"
	"void main() { uv = pos; gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0); }";

/* colors are premultiplied, so inverting means alpha - color */
static const char cell_fragment_src[] =
	"precision mediump float; varying vec2 uv; uniform TEX tex;\n"
	"uniform int mode; uniform bool opaque;\n"
	"void main() {\n"
	"	vec4 c = texture2D(tex, uv);\n"
	"	if (opaque) c.a = 1.0;\n"
	"	if (mode == 1) c.rgb = vec3(dot(c.rgb, vec3(0.299, 0.587, 0.114)));\n"
	"	else if (mode == 2) c.rgb = vec3(c.a) - c.rgb;\n"
	"	else if (mode == 3) c.gb = vec2(0.0);\n"
	"	else if (mode == 4) c.rb = vec2(0.0);\n"
	"	else if (mode == 5) c.rg = vec2(0.0);\n"
	"	gl_FragColor = c;\n"
	"}";

/* The same for pictures in memory (ARGB32, premultiplied). */
static void cell_filter_image(cairo_surface_t *img, enum CellFilter filter) {
	if (filter == CELL_FILTER_NONE)
		return;
	cairo_surface_flush(img);
	uint8_t *px = cairo_image_surface_get_data(img);
	int32_t stride = cairo_image_surface_get_stride(img);
	int32_t w = cairo_image_surface_get_width(img);
	int32_t h = cairo_image_surface_get_height(img);

	for (int32_t y = 0; y < h; y++) {
		uint32_t *row = (uint32_t *)(px + (size_t)y * stride);
		for (int32_t x = 0; x < w; x++) {
			uint32_t p = row[x], a = p >> 24;
			uint32_t r = (p >> 16) & 0xff, g = (p >> 8) & 0xff, b = p & 0xff;
			if (filter == CELL_FILTER_MONOCHROME) {
				r = g = b = (r * 77 + g * 150 + b * 29) >> 8;
			} else if (filter == CELL_FILTER_INVERT) {
				r = a - MIN(r, a);
				g = a - MIN(g, a);
				b = a - MIN(b, a);
			} else {
				r = filter == CELL_FILTER_RED ? r : 0;
				g = filter == CELL_FILTER_GREEN ? g : 0;
				b = filter == CELL_FILTER_BLUE ? b : 0;
			}
			row[x] = a << 24 | r << 16 | g << 8 | b;
		}
	}
	cairo_surface_mark_dirty(img);
}

#ifndef NAITRE_HDR /* the GPU part needs GLES2, naitre-hdr uses Vulkan */
static GLuint cell_filter_compile(GLenum type, const char *prefix,
								  const char *src) {
	GLuint shader = glCreateShader(type);
	GLint ok;
	glShaderSource(shader, 2, (const char *[]){prefix, src}, NULL);
	glCompileShader(shader);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[512];
		glGetShaderInfoLog(shader, sizeof(log), NULL, log);
		wlr_log(WLR_ERROR, "cell filter shader: %s", log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

/* Needs a current GL context. Compiled once per kind of texture. */
static GLuint cell_filter_program(GLenum target) {
	static GLuint programs[2];
	static struct wlr_renderer *owner;
	bool external = target == GL_TEXTURE_EXTERNAL_OES;

	if (owner != drw) { /* the renderer is replaced after a GPU reset */
		owner = drw;
		programs[0] = programs[1] = 0;
	}
	if (programs[external])
		return programs[external];

	GLuint vs = cell_filter_compile(GL_VERTEX_SHADER, "", cell_vertex_src);
	GLuint fs = cell_filter_compile(
		GL_FRAGMENT_SHADER,
		external ? "#extension GL_OES_EGL_image_external : require\n"
				   "#define TEX samplerExternalOES\n"
				 : "#define TEX sampler2D\n",
		cell_fragment_src);
	GLuint prog = 0;
	GLint ok = 0;
	if (vs && fs) {
		prog = glCreateProgram();
		glAttachShader(prog, vs);
		glAttachShader(prog, fs);
		glBindAttribLocation(prog, 0, "pos");
		glLinkProgram(prog);
		glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	}
	glDeleteShader(vs);
	glDeleteShader(fs);
	if (!ok) {
		glDeleteProgram(prog);
		return 0;
	}
	return programs[external] = prog;
}

static bool cell_filter_render(struct wlr_surface *s, struct wlr_texture *tex,
							   struct wlr_buffer *dst, enum CellFilter filter) {
	static const GLfloat quad[] = {0, 0, 1, 0, 0, 1, 1, 1};
	/* the pass keeps the renderer's GL context current until submitted */
	struct wlr_render_pass *pass =
		wlr_renderer_begin_buffer_pass(drw, dst, NULL);
	if (!pass)
		return false;

	struct wlr_linux_drm_syncobj_surface_v1_state *sync =
		wlr_linux_drm_syncobj_v1_get_surface_state(s);
	if (sync && sync->acquire_timeline) {
		/* drawing through the pass makes the GPU wait for the client */
		wlr_render_pass_add_texture(
			pass, &(struct wlr_render_texture_options){
					  .texture = tex,
					  .dst_box = {0, 0, 1, 1},
					  .wait_timeline = sync->acquire_timeline,
					  .wait_point = sync->acquire_point});
	}

	struct fx_texture_attribs attr;
	fx_texture_get_attribs(tex, &attr);
	GLuint prog = cell_filter_program(attr.target);
	if (prog) {
		glDisable(GL_BLEND);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_STENCIL_TEST);
		glViewport(0, 0, dst->width, dst->height);
		glUseProgram(prog);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(attr.target, attr.tex);
		glTexParameteri(attr.target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(attr.target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glUniform1i(glGetUniformLocation(prog, "tex"), 0);
		glUniform1i(glGetUniformLocation(prog, "mode"), filter);
		glUniform1i(glGetUniformLocation(prog, "opaque"), !attr.has_alpha);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
		glEnableVertexAttribArray(0);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glDisableVertexAttribArray(0);
		glBindTexture(attr.target, 0);
		glUseProgram(0);
	}
	return wlr_render_pass_submit(pass) && prog;
}
#endif

static void cell_filtered_free(CellFiltered *f) {
	wl_list_remove(&f->link);
	wl_list_remove(&f->node_destroy.link);
	if (f->shown)
		wlr_buffer_unlock(f->shown);
	wlr_swapchain_destroy(f->swapchain);
	free(f);
}

static void cell_filtered_gone(struct wl_listener *l, void *data) {
	CellFiltered *f = wl_container_of(l, f, node_destroy);
	cell_filtered_free(f);
}

#ifndef NAITRE_HDR
/* The output's buffers show which memory layouts can be rendered to. */
static struct wlr_swapchain *cell_filter_swapchain(Monitor *m, int32_t w,
												   int32_t h) {
	if (!m->wlr_output->swapchain)
		return NULL;
	struct wlr_drm_format format = m->wlr_output->swapchain->format;
	format.format = DRM_FORMAT_ARGB8888;
	return wlr_swapchain_create(alloc, w, h, &format);
}

static void cell_filter_node(struct wlr_scene_buffer *node, int32_t sx,
							 int32_t sy, void *data) {
	Cell *cell = data;
	CellFiltered *f, *found = NULL;
	struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(node);
	struct wlr_texture *tex = ss ? wlr_surface_get_texture(ss->surface) : NULL;
	if (!tex)
		return;

	wl_list_for_each(f, &cell->filtered, link) {
		if (f->node == node)
			found = f;
	}
	f = found;
	if (f && f->shown && node->buffer == f->shown)
		return; /* no commit since */
	if (!f) {
		f = ecalloc(1, sizeof(*f));
		f->node = node;
		f->node_destroy.notify = cell_filtered_gone;
		wl_signal_add(&node->node.events.destroy, &f->node_destroy);
		wl_list_insert(&cell->filtered, &f->link);
	}
	if (!f->swapchain || f->swapchain->width != (int32_t)tex->width ||
		f->swapchain->height != (int32_t)tex->height) {
		wlr_swapchain_destroy(f->swapchain);
		f->swapchain = cell_filter_swapchain(cell->client->mon, tex->width,
											 tex->height);
	}
	struct wlr_buffer *buf =
		f->swapchain ? wlr_swapchain_acquire(f->swapchain) : NULL;
	if (!buf)
		return;
	if (!cell_filter_render(ss->surface, tex, buf, cell->filter)) {
		wlr_buffer_unlock(buf);
		return;
	}
	wlr_scene_buffer_set_buffer(node, buf);
	if (f->shown)
		wlr_buffer_unlock(f->shown);
	f->shown = buf;
}

#endif

/* Runs before every frame, so new contents never show unfiltered. */
static void cell_filter_update(Cell *cell) {
#ifndef NAITRE_HDR
	if (cell->client && cell->filter != CELL_FILTER_NONE)
		wlr_scene_node_for_each_buffer(&cell->client->scene_surface->node,
									   cell_filter_node, cell);
#endif
}

/* Shows the original buffers again. */
static void cell_filter_clear(Cell *cell) {
	CellFiltered *f, *tmp;
	wl_list_for_each_safe(f, tmp, &cell->filtered, link) {
		struct wlr_scene_surface *ss =
			wlr_scene_surface_try_from_buffer(f->node);
		if (ss && ss->surface->buffer)
			wlr_scene_buffer_set_buffer(f->node, &ss->surface->buffer->base);
		cell_filtered_free(f);
	}
}

/* Returns whether there is such a filter. */
static bool cell_filter_toggle(Cell *cell, const char *name) {
	char msg[64];
	size_t n = strlen(name);

	for (int32_t i = 0; cell_filters[i].text; i++) {
		/* the suggestions include the closing parenthesis */
		if (strncmp(cell_filters[i].text, name, n) ||
			cell_filters[i].text[n] != ')')
			continue;
		bool on = (int32_t)cell->filter != i + 1;
		cell_filter_clear(cell);
		cell->filter = on ? i + 1 : CELL_FILTER_NONE;
		snprintf(msg, sizeof(msg), "%s %s", name,
				 on ? "on" : "off");
		cell_say(cell, false, msg);
		return true;
	}
	return false;
}
