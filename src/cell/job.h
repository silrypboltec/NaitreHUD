/* Work done by other programs: text recognition, shell pipelines and saving
 * screenshots. Each runs in a child process whose output is collected without
 * blocking the compositor. A cell has at most one job. */

#ifndef TESSERACT
#define TESSERACT "tesseract"
#endif

#define CELL_OCR_MAX_PIXELS 9000000.0
#define CELL_OUTPUT_MAX (1024 * 1024)

enum CellStage { CELL_STAGE_OCR, CELL_STAGE_SHELL, CELL_STAGE_SAVE };

struct CellJob {
	Cell *cell; /* cancelled together with it */
	enum CellStage stage;
	CellPlan plan;
	pid_t pid;
	int32_t fd, err; /* output pipe, file collecting error messages */
	struct wl_event_source *source;
	GString *out;
};

static void cell_plan_input(Cell *cell, const CellPlan *plan,
							const char *text);
static void cell_plan_done(Cell *cell, const CellPlan *plan, const char *text);

/* Anonymous file in memory, or -1. */
static int32_t cell_memory_file(void) {
	static uint32_t serial;
	char name[64];
	snprintf(name, sizeof(name), "/naitre-cell-%d-%u", (int32_t)getpid(),
			 serial++);
	int32_t fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
	if (fd >= 0)
		shm_unlink(name);
	return fd;
}

/* ---- pictures ---- */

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

/* The unfiltered contents of a cell in full resolution, or NULL.
 * *scale is the number of pixels per unit of its unzoomed size. */
static cairo_surface_t *cell_image(Cell *cell, double *scale) {
	Client *c = cell->client;
	if (!c) {
		*scale = cell->view.scale * cell->view.zoom;
		return cell->image ? cairo_surface_reference(cell->image) : NULL;
	}

	struct wlr_surface *s = client_surface(c);
	struct wlr_texture *t = wlr_surface_get_texture(s);
	struct wlr_box g;
	if (!t || !s->current.width || !s->current.height)
		return NULL;
	client_get_geometry(c, &g);
	if (client_is_x11(c)) /* positions on the screen, not in the surface */
		g.x = g.y = 0;
	int32_t w = MIN(g.width, c->geom.width - 2 * (int32_t)c->bw);
	int32_t h = MIN(g.height, c->geom.height - 2 * (int32_t)c->bw);
	if (w <= 0 || h <= 0)
		return NULL;

	*scale = (double)t->width / s->current.width;
	cairo_surface_t *img = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, (int32_t)ceil(w * *scale),
		(int32_t)ceil(h * *scale));
	CellGrab grab = {.cr = cairo_create(img)};
	cairo_scale(grab.cr, *scale, *scale);
	cairo_translate(grab.cr, -g.x, -g.y);
	wlr_surface_for_each_surface(s, cell_grab_surface, &grab);
	cairo_destroy(grab.cr);
	if (!grab.ok || cairo_surface_status(img) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(img);
		return NULL;
	}
	return img;
}

/* A region of a cell as a PGM image in a memory file, or -1. Enlarged and
 * dark-on-light, which is what tesseract reads best. */
static int32_t cell_grab_text(Cell *cell, const struct wlr_box *region) {
	double s;
	cairo_surface_t *src = cell_image(cell, &s);
	if (!src)
		return -1;
	double lw = region ? region->width
					   : cairo_image_surface_get_width(src) / s;
	double lh = region ? region->height
					   : cairo_image_surface_get_height(src) / s;
	double k = MIN(2.0, sqrt(CELL_OCR_MAX_PIXELS / (lw * lh)));
	/* tesseract misses text touching the border */
	int32_t margin = region ? 20 : 0;
	int32_t w = MAX(1, (int32_t)(lw * k)) + 2 * margin;
	int32_t h = MAX(1, (int32_t)(lh * k)) + 2 * margin;

	cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
	cairo_t *cr = cairo_create(img);
	cairo_translate(cr, margin, margin);
	cairo_scale(cr, k, k);
	cairo_rectangle(cr, 0, 0, lw, lh); /* nothing from around the region */
	cairo_clip(cr);
	if (region)
		cairo_translate(cr, -region->x, -region->y);
	cairo_scale(cr, 1 / s, 1 / s);
	cairo_set_source_surface(cr, src, 0, 0);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(src);
	cairo_surface_flush(img);

	char header[64];
	int32_t hl = snprintf(header, sizeof(header), "P5\n%d %d\n255\n", w, h);
	size_t size = hl + (size_t)w * h;
	uint8_t *out = MAP_FAILED;
	int32_t fd = cairo_surface_status(img) == CAIRO_STATUS_SUCCESS
					 ? cell_memory_file()
					 : -1;
	if (fd >= 0 && ftruncate(fd, size) == 0)
		out = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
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
	uint32_t seen[256] = {0}, common = 0;
	for (int32_t y = 0; y < h; y++) {
		const uint32_t *row = (const uint32_t *)(px + (size_t)y * stride);
		for (int32_t x = 0; x < w; x++) {
			uint32_t p = row[x];
			uint8_t l = (((p >> 16) & 0xff) * 77 + ((p >> 8) & 0xff) * 150 +
						 (p & 0xff) * 29) >>
						8;
			gray[(size_t)y * w + x] = l;
			if (x < margin || y < margin || x >= w - margin || y >= h - margin)
				continue;
			sum += l;
			if (++seen[l] > seen[common])
				common = l;
		}
	}
	/* the margin gets the background's color */
	for (int32_t y = 0; margin && y < h; y++) {
		for (int32_t x = 0; x < w; x++) {
			if (x < margin || y < margin || x >= w - margin || y >= h - margin)
				gray[(size_t)y * w + x] = common;
		}
	}
	if (sum / ((uint64_t)(w - 2 * margin) * (h - 2 * margin)) < 128) {
		for (size_t i = 0; i < (size_t)w * h; i++)
			gray[i] = 255 - gray[i];
	}
	munmap(out, size);
	cairo_surface_destroy(img);
	return fd;
}

/* ---- jobs ---- */

static void cell_job_free(CellJob *job) {
	job->cell->job = NULL;
	wl_event_source_remove(job->source);
	close(job->fd);
	if (job->err >= 0)
		close(job->err);
	g_string_free(job->out, true);
	free(job);
}

static void cell_job_cancel(Cell *cell) {
	if (!cell->job)
		return;
	kill(-cell->job->pid, SIGTERM); /* it leads its own process group */
	cell_job_free(cell->job);
}

/* The last line of the error output, or NULL. */
static char *cell_job_error(CellJob *job) {
	char buf[512];
	ssize_t n = -1;
	off_t end = job->err >= 0 ? lseek(job->err, 0, SEEK_END) : 0;
	if (end > 0)
		n = pread(job->err, buf, sizeof(buf) - 1,
				  MAX(0, end - (off_t)sizeof(buf) + 1));
	if (n <= 0)
		return NULL;
	char *text = g_strstrip(g_utf8_make_valid(buf, n));
	char *line = strrchr(text, '\n');
	char *ret = *text ? g_strdup(line ? line + 1 : text) : NULL;
	g_free(text);
	return ret;
}

static void cell_job_finish(CellJob *job) {
	Cell *cell = job->cell;
	enum CellStage stage = job->stage;
	CellPlan plan = job->plan;
	char *err = cell_job_error(job);
	char *text = g_utf8_make_valid(job->out->str, -1);
	cell_job_free(job);

	if (stage == CELL_STAGE_OCR) {
		if (text[0] == '\x01') /* see cell_ocr() */
			cell_say(cell, true, "tesseract is not installed");
		else if (!*g_strstrip(text))
			cell_say(cell, true, "no text found");
		else
			cell_plan_input(cell, &plan, text);
	} else if (stage == CELL_STAGE_SHELL) {
		/* only trailing newlines: indentation may matter */
		for (size_t n = strlen(text); n && text[n - 1] == '\n'; n--)
			text[n - 1] = '\0';
		if (*text)
			cell_plan_done(cell, &plan, text);
		else
			cell_say(cell, err != NULL, err ? err : "no output");
	} else {
		cell_say(cell, strncmp(text, "saved", 5) != 0,
				 *text ? text : "could not save the screenshot");
	}
	g_free(text);
	g_free(err);
}

static int32_t cell_job_output(int32_t fd, uint32_t mask, void *data) {
	CellJob *job = data;
	char buf[16384];
	ssize_t n = read(fd, buf, sizeof(buf));

	if (n < 0 && (errno == EINTR || errno == EAGAIN))
		return 0;
	if (n > 0) {
		g_string_append_len(job->out, buf, n);
		if (job->out->len < CELL_OUTPUT_MAX)
			return 0;
		kill(-job->pid, SIGTERM); /* endless output: keep what is there */
	}
	cell_job_finish(job);
	return 0;
}

/* Forks. Returns 0 in the child, with input and output connected, and 1 in the
 * parent or -1 after an error, which is shown in the cell. Closes in. */
static int32_t cell_job_fork(Cell *cell, const CellPlan *plan,
							 enum CellStage stage, int32_t in) {
	int32_t out[2], err = cell_memory_file();
	pid_t pid = -1;

	if (pipe(out) == 0) {
		fcntl(out[0], F_SETFD, FD_CLOEXEC);
		if ((pid = fork()) < 0) {
			close(out[0]);
			close(out[1]);
		}
	}
	if (pid == 0) {
		setsid();
		if (in >= 0) {
			dup2(in, STDIN_FILENO);
			close(in);
		}
		dup2(out[1], STDOUT_FILENO);
		close(out[1]);
		if (err >= 0) {
			dup2(err, STDERR_FILENO);
			close(err);
		}
		return 0;
	}
	if (in >= 0)
		close(in);
	if (pid < 0) {
		cell_say(cell, true, strerror(errno));
		if (err >= 0)
			close(err);
		return -1;
	}
	close(out[1]);

	CellJob *job = ecalloc(1, sizeof(*job));
	job->cell = cell;
	job->stage = stage;
	if (plan)
		job->plan = *plan;
	job->pid = pid;
	job->fd = out[0];
	job->err = err;
	job->out = g_string_new(NULL);
	job->source = wl_event_loop_add_fd(event_loop, out[0], WL_EVENT_READABLE,
									   cell_job_output, job);
	cell->job = job;
	cell_say(cell, false, "working... (Escape cancels)");
	return 1;
}

/* Recognizes the text of source for a plan started from cell. */
static void cell_ocr(Cell *cell, const CellPlan *plan, Cell *source,
					 const struct wlr_box *region) {
	int32_t img = cell_grab_text(source, region);
	if (img < 0) {
		cell_say(cell, true, "could not capture this window");
		return;
	}
	lseek(img, 0, SEEK_SET);
	if (cell_job_fork(cell, plan, CELL_STAGE_OCR, img) != 0)
		return;
	/* shortcut: English model only, add an option when needed */
	execlp(TESSERACT, "tesseract", "stdin", "stdout", "-l", "eng", "-c",
		   "preserve_interword_spaces=1", "-c", "page_separator=",
		   (char *)NULL);
	_exit(write(STDOUT_FILENO, "\x01", 1) == 1 ? 127 : 126);
}

static void cell_shell(Cell *cell, const CellPlan *plan, const char *text) {
	int32_t in = cell_memory_file();
	size_t left = strlen(text);
	while (in >= 0 && left) {
		ssize_t n = write(in, text, left);
		if (n <= 0) {
			close(in);
			in = -1;
		} else {
			text += n;
			left -= n;
		}
	}
	if (in < 0) {
		cell_say(cell, true, "out of memory");
		return;
	}
	lseek(in, 0, SEEK_SET);
	if (cell_job_fork(cell, plan, CELL_STAGE_SHELL, in) != 0)
		return;
	execlp("sh", "sh", "-c", plan->shell, (char *)NULL);
	_exit(127);
}

/* ~/<application>-<date>-<32 random symbols>.png */
static void cell_capture(Cell *cell) {
	static const char symbols[] =
		"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	uint8_t rnd[32];
	char id[sizeof(rnd) + 1] = "", date[16], path[PATH_MAX], app[64];
	const char *home = getenv("HOME");
	time_t now = time(NULL);
	double scale;

	if (!home || getrandom(rnd, sizeof(rnd), 0) != sizeof(rnd)) {
		cell_say(cell, true, "$HOME is not set");
		return;
	}
	cairo_surface_t *img = cell_image(cell, &scale);
	if (!img) {
		cell_say(cell, true, "could not capture this window");
		return;
	}
	if (cell->client) /* a block's picture is filtered already */
		cell_filter_image(img, cell->filter);

	for (size_t i = 0; i < sizeof(rnd); i++)
		id[i] = symbols[rnd[i] % (sizeof(symbols) - 1)];
	strftime(date, sizeof(date), "%Y-%m-%d", localtime(&now));
	g_strlcpy(app, cell->name, sizeof(app));
	g_strdelimit(app, "/ ", '_');
	snprintf(path, sizeof(path), "%s/%s-%s-%s.png", home, app, date, id);

	if (cell_job_fork(cell, NULL, CELL_STAGE_SAVE, -1) == 0) {
		cairo_status_t status = cairo_surface_write_to_png(img, path);
		if (status == CAIRO_STATUS_SUCCESS)
			dprintf(STDOUT_FILENO, "saved ~/%s", strrchr(path, '/') + 1);
		else
			dprintf(STDOUT_FILENO, "%s", cairo_status_to_string(status));
		_exit(0);
	}
	cairo_surface_destroy(img);
}

/* ---- read and pipe ---- */

/* Text of source, which belongs to cell or was named in its prompt. */
static void cell_plan_read(Cell *cell, const CellPlan *plan, Cell *source) {
	if (source->client)
		cell_ocr(cell, plan, source, NULL);
	else
		cell_plan_input(cell, plan, source->content.text);
}

static void cell_plan_input(Cell *cell, const CellPlan *plan,
							const char *text) {
	if (*plan->shell)
		cell_shell(cell, plan, text);
	else
		cell_plan_done(cell, plan, text);
}

static void cell_set_text(Cell *block, char *text) {
	free(block->content.text);
	block->content = (CellText){.text = text};
	cell_changed(block);
}

static void cell_plan_done(Cell *cell, const CellPlan *plan,
						   const char *text) {
	char msg[64];
	if (plan->target) {
		Cell *t = cell_by_number(plan->target);
		if (!t) {
			snprintf(msg, sizeof(msg), "no cell %ld", plan->target);
			cell_say(cell, true, msg);
		} else if (t->client) {
			const char *err = cell_type_text(t, text);
			cell_say(cell, err, err ? err : "typed");
		} else {
			cell_set_text(t, strdup(text));
			cell_say(cell, false, "done");
		}
		return;
	}
	cell_drop_box(cell);
	cell->out.text = strdup(text);
	cell->box = wlr_scene_buffer_create(cell->tree, NULL);
	/* the box can reach past the window's edge */
	if (cell->client)
		wlr_scene_node_raise_to_top(&cell->client->scene->node);
	snprintf(msg, sizeof(msg), "%ld characters", g_utf8_strlen(text, -1));
	cell_say(cell, false, msg);
}

static void cell_plan_start(Cell *cell, const CellPlan *plan) {
	char msg[64];
	Cell *source = cell;

	switch (plan->source) {
	case CELL_FROM_COMMAND:
		cell_plan_input(cell, plan, "");
		return;
	case CELL_FROM_REGION:
		cell_select_start(cell, plan);
		return;
	case CELL_FROM_CELL:
		if (!(source = cell_by_number(plan->cell))) {
			snprintf(msg, sizeof(msg), "no cell %ld", plan->cell);
			cell_say(cell, true, msg);
			return;
		}
		break;
	case CELL_FROM_READ:
		break;
	}
	cell_plan_read(cell, plan, source);
}
