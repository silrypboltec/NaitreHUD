/* Work done by other programs: text recognition, shell pipelines, saving
 * or copying screenshots and handing over their selection. The output is collected without
 * blocking the compositor. A cell has at most one job. */

#ifndef TESSERACT
#define TESSERACT "tesseract"
#endif

#ifndef WL_COPY
#define WL_COPY "wl-copy"
#endif

#ifndef GRIM
#define GRIM "grim"
#endif

#define CELL_OCR_MAX_PIXELS 9000000.0
#define CELL_OUTPUT_MAX (1024 * 1024)

enum CellStage {
	CELL_STAGE_OCR,
	CELL_STAGE_SHELL,
	CELL_STAGE_SAVE,
	CELL_STAGE_SELECTION,
	CELL_STAGE_PASTE,		/* clipboard for the prompt */
	CELL_STAGE_PASTE_TERM, /* and for the terminal */
	CELL_STAGE_SCREEN,	   /* picture of the screen for the clipboard */
};

struct CellJob {
	Cell *cell; /* cancelled together with it */
	enum CellStage stage;
	pid_t pid; /* 0 when a client writes the output */
	int32_t fd, err; /* output pipe, file collecting error messages */
	struct wl_event_source *source;
	GString *out;
};

static void cell_resume(Cell *cell, const char *text);
static void cell_pasted(Cell *cell, char *text, bool term);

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
static cairo_surface_t *cell_client_image(Client *c, double *scale) {
	struct wlr_surface *s = client_surface(c);
	struct wlr_texture *t = wlr_surface_get_texture(s);
	struct wlr_box g;
	if (!t || !s->current.width || !s->current.height)
		return NULL;
	client_get_geometry(c, &g);
	if (client_is_x11(c)) /* positions on the screen, not in the surface */
		g.x = g.y = 0;
	int32_t w = MIN(g.width,
					client_logical(c, c->geom.width - 2 * (int32_t)c->bw));
	int32_t h = MIN(g.height,
					client_logical(c, c->geom.height - 2 * (int32_t)c->bw -
										  cell_bar(c)));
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
	*scale /= c->ui_scale;
	return img;
}

static cairo_surface_t *cell_image(Cell *cell, double *scale) {
	if (cell->client)
		return cell_client_image(cell->client, scale);
	*scale = cell->view.scale * cell->view.zoom;
	return cell->image ? cairo_surface_reference(cell->image) : NULL;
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
	if (cell->job->pid)
		kill(-cell->job->pid, SIGTERM); /* it leads its own group */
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
	char *err = cell_job_error(job);
	char *text = g_utf8_make_valid(job->out->str, -1);
	cell_job_free(job);

	if (stage == CELL_STAGE_OCR) {
		if (text[0] == '\x01') /* see cell_ocr() */
			cell_fail(cell, "tesseract is not installed");
		else if (!*g_strstrip(text))
			cell_fail(cell, "no text found");
		else
			cell_resume(cell, text);
	} else if (stage == CELL_STAGE_PASTE || stage == CELL_STAGE_PASTE_TERM) {
		cell_pasted(cell, text, stage == CELL_STAGE_PASTE_TERM);
	} else if (stage == CELL_STAGE_SELECTION) {
		if (*text)
			cell_resume(cell, text);
		else
			cell_fail(cell, "nothing is selected");
	} else if (stage == CELL_STAGE_SHELL) {
		/* only trailing newlines: indentation may matter */
		for (size_t n = strlen(text); n && text[n - 1] == '\n'; n--)
			text[n - 1] = '\0';
		if (*text)
			cell_resume(cell, text);
		else
			cell_fail(cell, err ? err : "no output");
	} else {
		cell_stop(cell);
		bool ok = g_str_has_prefix(text, "saved") ||
				  g_str_has_prefix(text, "copied");
		cell_say(cell, !ok,
				 *text ? g_strchomp(text)
				 : err ? err
					   : "could not save the screenshot");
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
		if (job->pid)
			kill(-job->pid, SIGTERM); /* endless: keep what is there */
	}
	cell_job_finish(job);
	return 0;
}

/* Collects what is written to fd as the output of the cell's new job. */
static void cell_job_watch(Cell *cell, enum CellStage stage, pid_t pid,
						   int32_t fd, int32_t err) {
	CellJob *job = ecalloc(1, sizeof(*job));
	job->cell = cell;
	job->stage = stage;
	job->pid = pid;
	job->fd = fd;
	job->err = err;
	job->out = g_string_new(NULL);
	job->source = wl_event_loop_add_fd(event_loop, fd, WL_EVENT_READABLE,
									   cell_job_output, job);
	cell->job = job;
	if (stage < CELL_STAGE_PASTE)
		cell_say(cell, false, "working... (Escape cancels)");
}

/* Forks. Returns 0 in the child, with input and output connected, and 1 in the
 * parent or -1 after an error, which is shown in the cell. Closes in. */
static int32_t cell_job_fork(Cell *cell, enum CellStage stage, int32_t in) {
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
		cell_fail(cell, strerror(errno));
		if (err >= 0)
			close(err);
		return -1;
	}
	close(out[1]);

	cell_job_watch(cell, stage, pid, out[0], err);
	return 1;
}

/* Recognizes the text of source for a command run in cell. */
static void cell_ocr(Cell *cell, Cell *source, const struct wlr_box *region) {
	int32_t img = cell_grab_text(source, region);
	if (img < 0) {
		cell_fail(cell, "could not capture this window");
		return;
	}
	lseek(img, 0, SEEK_SET);
	if (cell_job_fork(cell, CELL_STAGE_OCR, img) != 0)
		return;
	/* shortcut: English model only, add an option when needed */
	execlp(TESSERACT, "tesseract", "stdin", "stdout", "-l", "eng", "-c",
		   "preserve_interword_spaces=1", "-c", "page_separator=",
		   (char *)NULL);
	_exit(write(STDOUT_FILENO, "\x01", 1) == 1 ? 127 : 126);
}

/* Runs command with text as its input. */
static void cell_shell(Cell *cell, const char *command, const char *text) {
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
		cell_fail(cell, "out of memory");
		return;
	}
	lseek(in, 0, SEEK_SET);
	if (cell_job_fork(cell, CELL_STAGE_SHELL, in) != 0)
		return;
	execlp("sh", "sh", "-c", command, (char *)NULL);
	_exit(127);
}

/* The best type of text on offer, or NULL. */
static const char *cell_text_type(struct wl_array *types) {
	static const char *const wanted[] = {"text/plain;charset=utf-8",
										 "UTF8_STRING", "text/plain", "STRING"};
	char **offer;
	for (size_t i = 0; i < LENGTH(wanted); i++) {
		wl_array_for_each(offer, types) {
			if (!strcmp(*offer, wanted[i]))
				return wanted[i];
		}
	}
	return NULL;
}

/* Starts a job that reads what a client writes to the returned pipe, or fails
 * the cell and returns -1. */
static int32_t cell_job_pipe(Cell *cell, enum CellStage stage) {
	int32_t fds[2];
	if (pipe(fds) != 0) {
		cell_fail(cell, strerror(errno));
		return -1;
	}
	fcntl(fds[0], F_SETFD, FD_CLOEXEC);
	fcntl(fds[1], F_SETFD, FD_CLOEXEC);
	fcntl(fds[0], F_SETFL, O_NONBLOCK);
	cell_job_watch(cell, stage, 0, fds[0], -1);
	return fds[1];
}

/* Asks the application for the text selected in the window. */
static void cell_read_selection(Cell *cell, Cell *source) {
	struct wlr_primary_selection_source *sel = seat->primary_selection_source;
	const char *mime = sel ? cell_text_type(&sel->mime_types) : NULL;
	int32_t fd;

	if (!source->client) {
		cell_fail(cell, "only windows have a selection");
		return;
	}
	if (!mime || source->client->ipc_id != cell_selection_owner) {
		cell_fail(cell, "nothing is selected in this window");
		return;
	}
	if ((fd = cell_job_pipe(cell, CELL_STAGE_SELECTION)) >= 0)
		wlr_primary_selection_source_send(sel, mime, fd); /* closes it */
}

/* Asks for the text in the clipboard. */
static void cell_paste(Cell *cell, bool term) {
	struct wlr_data_source *sel = seat->selection_source;
	const char *mime = sel ? cell_text_type(&sel->mime_types) : NULL;
	int32_t fd;

	if (!mime || cell->program)
		return;
	cell_job_cancel(cell);
	fd = cell_job_pipe(cell, term ? CELL_STAGE_PASTE_TERM : CELL_STAGE_PASTE);
	if (fd >= 0)
		wlr_data_source_send(sel, mime, fd); /* closes it */
}

/* The part of img inside region, or NULL. Frees img. */
static cairo_surface_t *cell_crop(cairo_surface_t *img, double scale,
								  const struct wlr_box *region) {
	struct wlr_box all = {0, 0, cairo_image_surface_get_width(img),
						  cairo_image_surface_get_height(img)};
	struct wlr_box b = {(int32_t)round(region->x * scale),
						(int32_t)round(region->y * scale),
						(int32_t)round(region->width * scale),
						(int32_t)round(region->height * scale)};
	cairo_surface_t *part = NULL;
	if (wlr_box_intersection(&b, &b, &all)) {
		part = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, b.width,
										  b.height);
		cairo_t *cr = cairo_create(part);
		cairo_set_source_surface(cr, img, -b.x, -b.y);
		cairo_paint(cr);
		cairo_destroy(cr);
	}
	cairo_surface_destroy(img);
	return part;
}

static cairo_status_t cell_write_png(void *fd, const unsigned char *data,
									 unsigned int left) {
	while (left) {
		ssize_t n = write(*(int32_t *)fd, data, left);
		if (n <= 0)
			return CAIRO_STATUS_WRITE_ERROR;
		data += n;
		left -= n;
	}
	return CAIRO_STATUS_SUCCESS;
}

/* In the job's process: hands the picture to wl-copy. */
static void cell_copy_image(cairo_surface_t *img) {
	int32_t fd = cell_memory_file();
	cairo_status_t status =
		cairo_surface_write_to_png_stream(img, cell_write_png, &fd);
	if (status != CAIRO_STATUS_SUCCESS) {
		dprintf(STDOUT_FILENO, "%s", cairo_status_to_string(status));
		return;
	}
	lseek(fd, 0, SEEK_SET);
	dup2(fd, STDIN_FILENO);
	close(fd);
	/* wl-copy stays in the background and must not keep the output open */
	execlp("sh", "sh", "-c",
		   "\"$0\" --type image/png >/dev/null && echo copied to the clipboard",
		   WL_COPY, (char *)NULL);
}

/* A picture of source, or of a region of it, for a command run in cell. Goes to
 * the clipboard or ~/<application>-<date>-<32 random symbols>.png */
static void cell_capture(Cell *cell, Cell *source,
						 const struct wlr_box *region, bool clipboard) {
	static const char symbols[] =
		"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	uint8_t rnd[32];
	char id[sizeof(rnd) + 1] = "", date[16], path[PATH_MAX], app[64];
	const char *home = getenv("HOME");
	time_t now = time(NULL);
	double scale;

	if (!home || getrandom(rnd, sizeof(rnd), 0) != sizeof(rnd)) {
		cell_fail(cell, "$HOME is not set");
		return;
	}
	cairo_surface_t *img = cell_image(source, &scale);
	if (img && region)
		img = cell_crop(img, scale, region);
	if (!img) {
		cell_fail(cell, "could not capture this window");
		return;
	}
	if (source->client) /* a block's picture is filtered already */
		cell_filter_image(img, source->filter);

	for (size_t i = 0; i < sizeof(rnd); i++)
		id[i] = symbols[rnd[i] % (sizeof(symbols) - 1)];
	strftime(date, sizeof(date), "%Y-%m-%d", localtime(&now));
	g_strlcpy(app, source->name, sizeof(app));
	g_strdelimit(app, "/ ", '_');
	snprintf(path, sizeof(path), "%s/%s-%s-%s.png", home, app, date, id);

	if (cell_job_fork(cell, CELL_STAGE_SAVE, -1) == 0) {
		if (clipboard) {
			cell_copy_image(img);
			_exit(127);
		}
		cairo_status_t status = cairo_surface_write_to_png(img, path);
		if (status == CAIRO_STATUS_SUCCESS)
			dprintf(STDOUT_FILENO, "saved ~/%s", strrchr(path, '/') + 1);
		else
			dprintf(STDOUT_FILENO, "%s", cairo_status_to_string(status));
		_exit(0);
	}
	cairo_surface_destroy(img);
}

/* Copies a picture of the screen, or of a region of it. An outside program is
 * used so that hidden windows stay hidden, see capture-shield.h. */
static void cell_capture_screen(Cell *cell, const struct wlr_box *region) {
	char area[64] = "";
	int32_t img = cell_memory_file();

	if (region)
		snprintf(area, sizeof(area), "%d,%d %dx%d", region->x, region->y,
				 region->width, region->height);
	if (img < 0) {
		cell_fail(cell, "out of memory");
		return;
	}
	cell->result[0] = '\0'; /* no status message in the picture */
	cell_changed(cell);
	if (cell_job_fork(cell, CELL_STAGE_SCREEN, img) != 0)
		return;
	/* the picture is kept in stdin, a file in memory */
	execlp("sh", "sh", "-c",
		   "\"$0\" ${2:+-g \"$2\"} - >&0 && "
		   "\"$1\" --type image/png </proc/self/fd/0 >/dev/null && "
		   "echo copied to the clipboard",
		   GRIM, WL_COPY, area, (char *)NULL);
	_exit(127);
}
