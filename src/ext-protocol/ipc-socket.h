/*
 * Mango-compatible JSON-over-Unix-socket IPC.
 *
 * Shells such as DankMaterialShell/Dux detect "mango" through the
 * MANGO_INSTANCE_SIGNATURE environment variable, which holds the path of this
 * socket. One request per connection, one line:
 *
 *   watch all-monitors | watch all-clients   stream a full JSON snapshot on
 *                                            connect and after every change
 *   get all-monitors | all-clients | layouts reply with one snapshot, close
 *   get cursorpos                            {"x":,"y":,"monitor":,
 *                                            "left_button":}, the last one is
 *                                            not in Mango
 *   dispatch <name>[,arg1,...,arg5]          run a bind function, reply
 *                                            {"success":bool}, close
 *
 *   cell <command>                           run a cell command in the focused
 *                                            cell, reply when it ends, close
 *
 *   get all-layers                           the layout of every workspace, as
 *                                            text like a config.AKUTEN
 *   verify                                   what was wrong with the config when
 *                                            it was loaded
 *
 * Replies are newline-terminated JSON, except for all-layers, and for cell and
 * verify: a line with "ok" or "error", then the text as it is.
 */
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>

#define IPC_MAX_LINE 4096

enum { IPC_WATCH_NONE, IPC_WATCH_MONITORS, IPC_WATCH_CLIENTS, IPC_WAIT_CELL };

typedef struct {
	struct wl_list link;
	int32_t fd;
	struct wl_event_source *source;
	int32_t watch;
	size_t len;
	char buf[IPC_MAX_LINE];
} IpcConn;

static struct wl_list ipc_conns;
static int32_t ipc_listen_fd = -1;
static struct wl_event_source *ipc_listen_source;
static char ipc_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
static char *ipc_last_monitors, *ipc_last_clients;
static uint32_t ipc_next_client_id;

/* ---- tiny growable string builder ---- */

typedef struct {
	char *p;
	size_t len, cap;
} IpcBuf;

static void ipc_buf_put(IpcBuf *b, const char *fmt, ...)
	__attribute__((format(printf, 2, 3)));
static void ipc_buf_put(IpcBuf *b, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	int32_t n = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (b->len + n + 1 > b->cap) {
		size_t cap = b->cap ? b->cap : 1024;
		while (cap < b->len + n + 1)
			cap *= 2;
		char *p = realloc(b->p, cap);
		if (!p)
			return;
		b->p = p;
		b->cap = cap;
	}
	va_start(ap, fmt);
	vsnprintf(b->p + b->len, b->cap - b->len, fmt, ap);
	va_end(ap);
	b->len += n;
}

static void ipc_buf_str(IpcBuf *b, const char *s) {
	ipc_buf_put(b, "\"");
	for (; s && *s; s++) {
		unsigned char ch = *s;
		if (ch == '"' || ch == '\\')
			ipc_buf_put(b, "\\%c", ch);
		else if (ch < 0x20)
			ipc_buf_put(b, "\\u%04x", ch);
		else
			ipc_buf_put(b, "%c", ch);
	}
	ipc_buf_put(b, "\"");
}

/* ---- snapshots ---- */

static char *ipc_monitors_json(void) {
	IpcBuf b = {0};
	Monitor *m;
	bool first_mon = true;
	char kb_layout[32] = "";

	if (kb_group) {
		struct wlr_keyboard *kb = &kb_group->wlr_group->keyboard;
		xkb_layout_index_t cur =
			xkb_state_serialize_layout(kb->xkb_state, XKB_STATE_LAYOUT_EFFECTIVE);
		get_layout_abbr(kb_layout, xkb_keymap_layout_get_name(kb->keymap, cur));
	}

	ipc_buf_put(&b, "{\"monitors\":[");
	wl_list_for_each(m, &mons, link) {
		const Layout *lt = m->pertag->ltidxs[m->pertag->curtag];
		bool first = true;
		Client *focused = focustop(m);
		(void)focused;

		ipc_buf_put(&b, "%s{\"name\":", first_mon ? "" : ",");
		first_mon = false;
		ipc_buf_str(&b, m->wlr_output->name);
		ipc_buf_put(&b,
					",\"active\":%s,\"x\":%d,\"y\":%d,\"width\":%d,"
					"\"height\":%d,\"scale\":%g,\"layout_index\":%d,"
					"\"layout_symbol\":",
					m == selmon ? "true" : "false", m->m.x, m->m.y, m->m.width,
					m->m.height, m->wlr_output->scale, (int32_t)(lt - layouts));
		ipc_buf_str(&b, m->isoverview ? overviewlayout.symbol : lt->symbol);
		ipc_buf_put(&b, ",\"last_open_surface\":");
		ipc_buf_str(&b, m->last_surface_ws_name);
		ipc_buf_put(&b, ",\"keymode\":");
		ipc_buf_str(&b, keymode.mode);
		ipc_buf_put(&b, ",\"keyboardlayout\":");
		ipc_buf_str(&b, kb_layout);

		/* Tags are 1-based; [0] means overview (no real tag selected). */
		ipc_buf_put(&b, ",\"active_tags\":[");
		if (m->isoverview) {
			ipc_buf_put(&b, "0");
		} else {
			for (int32_t t = 0; t < LENGTH(tags); t++) {
				if (m->tagset[m->seltags] & (1 << t)) {
					ipc_buf_put(&b, "%s%d", first ? "" : ",", t + 1);
					first = false;
				}
			}
		}
		ipc_buf_put(&b, "],\"tags\":[");
		for (int32_t t = 0; t < LENGTH(tags); t++) {
			uint32_t mask = 1 << t;
			int32_t count = 0;
			bool urgent = false;
			Client *c;
			wl_list_for_each(c, &clients, link) {
				if (c->mon != m || !(c->tags & mask))
					continue;
				count++;
				if (c->isurgent)
					urgent = true;
			}
			const Layout *tl = m->pertag->ltidxs[t + 1];
			ipc_buf_put(&b, "%s{\"index\":%d,\"is_active\":%s,"
							"\"is_urgent\":%s,\"client_count\":%d,\"layout\":",
						t ? "," : "", t + 1,
						(m->tagset[m->seltags] & mask) ? "true" : "false",
						urgent ? "true" : "false", count);
			ipc_buf_str(&b, tl ? tl->symbol : "");
			ipc_buf_put(&b, "}");
		}
		ipc_buf_put(&b, "]}");
	}
	ipc_buf_put(&b, "]}");
	return b.p;
}

static char *ipc_clients_json(void) {
	IpcBuf b = {0};
	Client *c;
	bool first = true;
	Client *focused = selmon ? focustop(selmon) : NULL;

	ipc_buf_put(&b, "{\"clients\":[");
	wl_list_for_each(c, &clients, link) {
		if (!c->mon)
			continue;
		if (!c->ipc_id)
			c->ipc_id = ++ipc_next_client_id;

		ipc_buf_put(&b, "%s{\"id\":%u,\"pid\":%d,\"appid\":", first ? "" : ",",
					c->ipc_id, (int32_t)c->pid);
		first = false;
		ipc_buf_str(&b, client_get_appid(c));
		ipc_buf_put(&b, ",\"title\":");
		ipc_buf_str(&b, client_get_title(c));
		ipc_buf_put(&b, ",\"monitor\":");
		ipc_buf_str(&b, c->mon->wlr_output->name);
		ipc_buf_put(&b, ",\"tags\":[");
		bool first_tag = true;
		for (int32_t t = 0; t < LENGTH(tags); t++) {
			if (c->tags & (1 << t)) {
				ipc_buf_put(&b, "%s%d", first_tag ? "" : ",", t + 1);
				first_tag = false;
			}
		}
		ipc_buf_put(&b,
					"],\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,"
					"\"is_focused\":%s,\"is_visible\":%s,\"is_floating\":%s,"
					"\"is_fullscreen\":%s,\"is_minimized\":%s,"
					"\"is_urgent\":%s,\"is_global\":%s}",
					c->geom.x, c->geom.y, c->geom.width, c->geom.height,
					c == focused ? "true" : "false",
					(VISIBLEON(c, c->mon) && !c->isminimized) ? "true"
															   : "false",
					c->isfloating ? "true" : "false",
					c->isfullscreen ? "true" : "false",
					c->isminimized ? "true" : "false",
					c->isurgent ? "true" : "false",
					c->isglobal ? "true" : "false");
	}
	ipc_buf_put(&b, "]}");
	return b.p;
}

static char *ipc_layouts_json(void) {
	IpcBuf b = {0};
	ipc_buf_put(&b, "{\"layouts\":[");
	for (int32_t i = 0; i < LENGTH(layouts); i++) {
		ipc_buf_put(&b, "%s{\"name\":", i ? "," : "");
		ipc_buf_str(&b, layouts[i].name);
		ipc_buf_put(&b, ",\"symbol\":");
		ipc_buf_str(&b, layouts[i].symbol);
		ipc_buf_put(&b, "}");
	}
	ipc_buf_put(&b, "]}");
	return b.p;
}

/* The layout of every workspace. Neighbours with the same one share a line. */
static char *ipc_layers_text(void) {
	IpcBuf b = {0};
	Monitor *m;
	int32_t monitors = 0;

	wl_list_for_each(m, &mons, link) monitors += m->wlr_output->enabled;

	ipc_buf_put(&b, ";; AKUTEN 1");
	wl_list_for_each(m, &mons, link) {
		char keys[LENGTH(tags)][24];
		const Layout *used[LENGTH(tags)];
		int32_t lines = 0, width = 0;

		if (!m->wlr_output->enabled)
			continue;
		for (int32_t t = 1, last; t <= LENGTH(tags); t = last + 1) {
			const Layout *lt = m->pertag->ltidxs[t];
			for (last = t; last < LENGTH(tags) &&
						   m->pertag->ltidxs[last + 1] == lt;)
				last++;
			int32_t len = last > t ? snprintf(keys[lines], sizeof(keys[0]),
											  "%d..%d", t, last)
								   : snprintf(keys[lines], sizeof(keys[0]),
											  "%d", t);
			width = MAX(width, len);
			used[lines++] = lt;
		}

		ipc_buf_put(&b, "\n!:< layouts");
		if (monitors > 1) {
			/* names of blocks have no "-" */
			ipc_buf_put(&b, "_");
			for (const char *s = m->wlr_output->name; *s; s++)
				ipc_buf_put(&b, "%c", isalnum((unsigned char)*s) ? *s : '_');
		}
		ipc_buf_put(&b, ":workspaces\n");
		for (int32_t i = 0; i < lines; i++)
			ipc_buf_put(&b, "  %-*s -> %s\n", width, keys[i],
						used[i]->symbol);
		ipc_buf_put(&b, ">:!");
	}
	return b.p;
}

/* ---- connections ---- */

static void cell_asker_gone(IpcConn *conn);
static const char *cell_run_for(IpcConn *conn, const char *command);

static void ipc_conn_close(IpcConn *conn) {
	cell_asker_gone(conn);
	wl_event_source_remove(conn->source);
	wl_list_remove(&conn->link);
	close(conn->fd);
	free(conn);
}

/* shortcut: a client that does not drain its socket is dropped instead of
 * buffered; fine for local shells, upgrade if a slow consumer ever matters. */
static bool ipc_send_line(IpcConn *conn, const char *json) {
	size_t n = strlen(json), off = 0;
	char nl = '\n';
	while (off < n) {
		ssize_t w = send(conn->fd, json + off, n - off, MSG_NOSIGNAL);
		if (w <= 0)
			return false;
		off += w;
	}
	return send(conn->fd, &nl, 1, MSG_NOSIGNAL) == 1;
}

static bool ipc_dispatch(char *line) {
	char *fields[6] = {NULL};
	int32_t n = 0;
	char *p = line;

	/* name,arg1..arg5; the last field keeps any remaining commas */
	while (n < 6) {
		fields[n++] = p;
		if (n == 6 || !(p = strchr(p, ',')))
			break;
		*p++ = '\0';
	}
	for (int32_t i = n; i < 6; i++)
		fields[i] = (char *)"";

	char *name = fields[0];
	while (*name == ' ')
		name++;
	if (!strcmp(name, "sleep_monitor"))
		name = "disable_monitor";
	else if (!strcmp(name, "wakeup_monitor"))
		name = "enable_monitor";

	Arg arg;
	FuncType func = parse_func_name(name, &arg, fields[1], fields[2],
									fields[3], fields[4], fields[5]);
	if (func)
		func(&arg);
	free(arg.v);
	free(arg.v2);
	free(arg.v3);
	return func != NULL;
}

static char *ipc_cursor_json(void) {
	IpcBuf b = {0};
	Monitor *m = xytomon(cursor->x, cursor->y);

	ipc_buf_put(&b, "{\"x\":%.2f,\"y\":%.2f,\"monitor\":", cursor->x, cursor->y);
	if (m)
		ipc_buf_str(&b, m->wlr_output->name);
	else
		ipc_buf_put(&b, "null");
	ipc_buf_put(&b, ",\"left_button\":%s}", left_button_held ? "true" : "false");
	return b.p;
}

static void ipc_handle_line(IpcConn *conn, char *line) {
	char *reply = NULL;
	bool ok = true;

	while (*line == ' ')
		line++;

	if (!strncmp(line, "cell ", 5)) {
		conn->watch = IPC_WAIT_CELL;
		const char *err = cell_run_for(conn, line + 5);
		if (err) {
			ipc_send_line(conn, "error");
			ipc_send_line(conn, err);
			ipc_conn_close(conn);
		}
		return;
	}
	if (!strcmp(line, "verify")) {
		IpcBuf b = {0};
		ipc_buf_put(&b, "%s\n%s", config_errors ? "error" : "ok",
					config_report ? config_report : "");
		if (config_errors)
			ipc_buf_put(&b, "%d error%s", config_errors,
						config_errors == 1 ? "" : "s");
		else
			ipc_buf_put(&b, "No errors");
		reply = b.p;
	} else if (!strncmp(line, "dispatch ", 9)) {
		ok = ipc_dispatch(line + 9);
		reply = strdup(ok ? "{\"success\":true}"
						  : "{\"success\":false,\"error\":\"unknown dispatch\"}");
	} else if (!strncmp(line, "watch ", 6) || !strncmp(line, "get ", 4)) {
		bool watch = line[0] == 'w';
		char *target = line + (watch ? 6 : 4);
		if (!strcmp(target, "all-monitors") || !strcmp(target, "monitors")) {
			reply = ipc_monitors_json();
			if (watch)
				conn->watch = IPC_WATCH_MONITORS;
		} else if (!strcmp(target, "all-clients") || !strcmp(target, "clients")) {
			reply = ipc_clients_json();
			if (watch)
				conn->watch = IPC_WATCH_CLIENTS;
		} else if (!watch && !strcmp(target, "cursorpos")) {
			reply = ipc_cursor_json();
		} else if (!watch && !strcmp(target, "layouts")) {
			reply = ipc_layouts_json();
		} else if (!watch && !strcmp(target, "all-layers")) {
			reply = ipc_layers_text();
		}
	}
	if (!reply)
		reply = strdup("{\"success\":false,\"error\":\"unknown command\"}");

	bool sent = reply && ipc_send_line(conn, reply);
	free(reply);
	if (!sent || conn->watch == IPC_WATCH_NONE)
		ipc_conn_close(conn);
}

static int32_t ipc_conn_readable(int32_t fd, uint32_t mask, void *data) {
	IpcConn *conn = data;

	if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
		ipc_conn_close(conn);
		return 0;
	}
	ssize_t r = recv(fd, conn->buf + conn->len, sizeof(conn->buf) - conn->len - 1,
					 MSG_DONTWAIT);
	if (r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR)) {
		ipc_conn_close(conn);
		return 0;
	}
	if (r < 0)
		return 0;
	conn->len += r;
	conn->buf[conn->len] = '\0';

	char *nl = strchr(conn->buf, '\n');
	if (!nl) {
		if (conn->len >= sizeof(conn->buf) - 1)
			ipc_conn_close(conn); /* overlong line */
		return 0;
	}
	*nl = '\0';
	if (nl > conn->buf && nl[-1] == '\r')
		nl[-1] = '\0';
	conn->len = 0;
	if (conn->watch == IPC_WATCH_NONE)
		ipc_handle_line(conn, conn->buf); /* may free conn */
	return 0;
}

static int32_t ipc_accept(int32_t fd, uint32_t mask, void *data) {
	int32_t cfd = accept(fd, NULL, NULL);
	if (cfd < 0)
		return 0;
	fcntl(cfd, F_SETFD, FD_CLOEXEC);
	fcntl(cfd, F_SETFL, fcntl(cfd, F_GETFL) | O_NONBLOCK);
	IpcConn *conn = ecalloc(1, sizeof(*conn));
	conn->fd = cfd;
	conn->source = wl_event_loop_add_fd(event_loop, cfd, WL_EVENT_READABLE,
										ipc_conn_readable, conn);
	wl_list_insert(&ipc_conns, &conn->link);
	return 0;
}

/* Called from handle_print_status: push snapshots that actually changed. */
void ipc_broadcast(void) {
	IpcConn *conn, *tmp;
	bool want_mon = false, want_cl = false;

	if (ipc_listen_fd < 0)
		return;
	wl_list_for_each(conn, &ipc_conns, link) {
		want_mon |= conn->watch == IPC_WATCH_MONITORS;
		want_cl |= conn->watch == IPC_WATCH_CLIENTS;
	}

	char *mon = NULL, *cl = NULL;
	if (want_mon) {
		mon = ipc_monitors_json();
		if (ipc_last_monitors && !strcmp(mon, ipc_last_monitors)) {
			free(mon);
			mon = NULL;
		} else {
			free(ipc_last_monitors);
			ipc_last_monitors = mon;
		}
	}
	if (want_cl) {
		cl = ipc_clients_json();
		if (ipc_last_clients && !strcmp(cl, ipc_last_clients)) {
			free(cl);
			cl = NULL;
		} else {
			free(ipc_last_clients);
			ipc_last_clients = cl;
		}
	}

	wl_list_for_each_safe(conn, tmp, &ipc_conns, link) {
		const char *msg = conn->watch == IPC_WATCH_MONITORS ? mon
						  : conn->watch == IPC_WATCH_CLIENTS ? cl
															  : NULL;
		if (msg && !ipc_send_line(conn, msg))
			ipc_conn_close(conn);
	}
}

void ipc_init(void) {
	struct sockaddr_un addr = {.sun_family = AF_UNIX};
	const char *rundir = getenv("XDG_RUNTIME_DIR");

	wl_list_init(&ipc_conns);
	if (!rundir)
		return;
	snprintf(ipc_path, sizeof(ipc_path), "%s/naitre-%d.sock", rundir,
			 (int32_t)getpid());
	if (strlen(ipc_path) >= sizeof(addr.sun_path))
		return;
	strcpy(addr.sun_path, ipc_path);

	ipc_listen_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (ipc_listen_fd < 0)
		return;
	unlink(ipc_path);
	if (bind(ipc_listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
		listen(ipc_listen_fd, 8) < 0) {
		wlr_log(WLR_ERROR, "ipc: cannot listen on %s", ipc_path);
		close(ipc_listen_fd);
		ipc_listen_fd = -1;
		return;
	}
	ipc_listen_source = wl_event_loop_add_fd(event_loop, ipc_listen_fd,
											 WL_EVENT_READABLE, ipc_accept, NULL);
	/* Shells look for the compositor through this Mango variable. */
	setenv("MANGO_INSTANCE_SIGNATURE", ipc_path, 1);
	setenv("NAITRE_INSTANCE_SIGNATURE", ipc_path, 1);
}

void ipc_cleanup(void) {
	IpcConn *conn, *tmp;
	if (ipc_listen_fd < 0)
		return;
	wl_list_for_each_safe(conn, tmp, &ipc_conns, link) ipc_conn_close(conn);
	wl_event_source_remove(ipc_listen_source);
	close(ipc_listen_fd);
	ipc_listen_fd = -1;
	unlink(ipc_path);
	free(ipc_last_monitors);
	free(ipc_last_clients);
}
