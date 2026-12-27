/* Running commands. A command is a tree (see eval.h) whose nodes are worked
 * off one after the other; the cell waits wherever one needs a job. */

/* ---- input ---- */

/* Replaces the bytes from start to the caret. */
static void cell_insert(Cell *cell, size_t start, const char *text) {
	size_t n = strlen(text), rest = strlen(cell->input + cell->caret) + 1;
	if (start + n + rest > CELL_INPUT_MAX)
		return;
	memmove(cell->input + start + n, cell->input + cell->caret, rest);
	memcpy(cell->input + start, text, n);
	cell->caret = start + n;
}

/* As much of text as fits into room bytes of a prompt, on one line. */
static char *cell_one_line(const char *text, size_t room) {
	char *line = g_strndup(text, room), *bad;
	/* do not cut a character in half */
	if (!g_utf8_validate(line, -1, (const char **)&bad))
		*bad = '\0';
	for (char *p = line; *p; p++) {
		if ((uint8_t)*p < ' ')
			*p = ' ';
	}
	return line;
}

/* The clipboard's text arrived. Frees nothing. */
static void cell_pasted(Cell *cell, char *text, bool term) {
	if (term && cell->term) {
		vterm_keyboard_start_paste(cell->term->vt);
		cell_launch_type(cell->term, text);
		vterm_keyboard_end_paste(cell->term->vt);
		return;
	}
	if (*cell->result) { /* like typing: starts a new command */
		cell->input[0] = cell->result[0] = '\0';
		cell->caret = 0;
	}
	char *line = cell_one_line(g_strchomp(text),
							   CELL_INPUT_MAX - 1 - strlen(cell->input));
	cell_insert(cell, cell->caret, line);
	g_free(line);
	cell_changed(cell);
}

/* Text from a linked cell: becomes stdin, and is put into the prompt unless a
 * command there uses stdin. */
static void cell_receive(Cell *cell, const char *text) {
	char *old = cell->piped ? cell_one_line(cell->piped, CELL_INPUT_MAX - 1)
							: g_strdup("");
	free(cell->piped);
	cell->piped = strdup(text);
	if (!cell->program) {
		if (!cell_wants_stdin(cell->input)) {
			/* replaces a finished command or the text sent before */
			if (*cell->result || !strcmp(cell->input, old)) {
				cell->input[0] = '\0';
				cell->caret = 0;
			}
			char *line = cell_one_line(
				text, CELL_INPUT_MAX - 1 - strlen(cell->input));
			cell_insert(cell, cell->caret, line);
			g_free(line);
		}
		cell->result[0] = '\0'; /* back to the command, ready to run */
	}
	g_free(old);
	cell_changed(cell);
}

/* ---- history ---- */

#define CELL_HISTORY_MAX 500

static GPtrArray *cell_history; /* commands run in any cell, oldest first */

static void cell_remember(Cell *cell) {
	if (!cell_history)
		cell_history = g_ptr_array_new_with_free_func(g_free);
	guint n = cell_history->len;
	if (!n || strcmp(g_ptr_array_index(cell_history, n - 1), cell->input))
		g_ptr_array_add(cell_history, g_strdup(cell->input));
	if (cell_history->len > CELL_HISTORY_MAX)
		g_ptr_array_remove_index(cell_history, 0);
	cell->past = 0;
}

/* Goes back in the history, or forward to what was being typed. */
static void cell_recall(Cell *cell, bool back) {
	size_t count = cell_history ? cell_history->len : 0;
	if (back ? cell->past >= count : !cell->past)
		return;
	if (!cell->past) {
		g_free(cell->draft);
		/* a command that was run is the newest entry already */
		cell->draft = g_strdup(*cell->result ? "" : cell->input);
	}
	cell->past += back ? 1 : -1;
	const char *text = cell->past ? g_ptr_array_index(cell_history,
													  count - cell->past)
								  : cell->draft;
	g_strlcpy(cell->input, text, sizeof(cell->input));
	cell->caret = strlen(cell->input);
}

/* ---- commands ---- */

static void cell_set_text(Cell *block, char *text) {
	free(block->content.text);
	block->content = (CellText){.text = text};
	cell_changed(block);
}

/* May free the cell. */
static void cell_run_exit(Cell *cell, long number) {
	Cell *target = cell_named(cell, number);
	if (!target)
		return;
	cell_stop(cell);
	if (target == cell) {
		cell->input[0] = '\0';
		cell->result[0] = '\0';
		cell->caret = 0;
		cell_changed(cell);
		cell_answer(cell, false, "closed");
	} else {
		cell_say(cell, false, "closed");
	}
	if (target->client) {
		pending_kill_client(target->client);
	} else {
		cell_free(target);
		request_fresh_all_monitors();
	}
}

/* Text for a cell named in the command. */
static bool cell_run_type(Cell *cell, CellNode *n, const char *text) {
	Cell *target = cell_named(cell, n->cell);
	if (!target)
		return false;
	if (target->client) {
		const char *err = cell_type_text(target, text);
		if (err) {
			cell_fail(cell, err);
			return false;
		}
		cell_say(cell, false, "typed");
		return true;
	}
	if (target->term) {
		cell_launch_type(target->term, text);
		cell_say(cell, false, "typed");
		return true;
	}
	char *all = g_strconcat(n->kind == CELL_TYPE ? target->content.text : "",
							text, NULL);
	cell_set_text(target, strdup(all));
	g_free(all);
	cell_say(cell, false, "done");
	return true;
}

static void cell_run_read(Cell *cell, CellNode *n) {
	Cell *source = cell_named(cell, n->cell);
	if (!source)
		return;
	if (n->part == CELL_REGION)
		cell_select_start(cell, source);
	else if (n->part == CELL_SELECTION)
		cell_read_selection(cell, source);
	else if (source->client)
		cell_ocr(cell, source, NULL);
	else if (source->term)
		n->value = cell_term_text(source, NULL);
	else if (*source->content.text)
		n->value = strdup(source->content.text);
	else
		cell_fail(cell, "there is no text in this cell");
}

static void cell_run_capture(Cell *cell, CellNode *n) {
	Cell *source = NULL;
	if (n->cell && !(source = cell_named(cell, n->cell)))
		return; /* n is gone */
	if (n->part == CELL_REGION)
		cell_select_start(cell, source);
	else if (!source)
		cell_capture_screen(cell, NULL);
	else
		cell_capture(cell, source, NULL, n->clipboard);
}

/* Works on a node whose kids are done. When it has no value afterwards, the
 * command has ended or waits for a job. May free the cell. */
static void cell_run_node(Cell *cell, CellNode *n) {
	const char *err;
	char *text = NULL;
	char number[32];
	double v;

	switch (n->kind) {
	case CELL_TEXT:
		break; /* has its value from the start */
	case CELL_STDIN:
		if (cell->piped)
			n->value = strdup(cell->piped);
		else
			cell_fail(cell, "nothing was piped into this cell yet");
		break;
	case CELL_READ:
		cell_run_read(cell, n);
		break;
	case CELL_SHELL:
		if (n->text)
			cell_shell(cell, n->text, n->kids ? n->kids->value : "");
		else
			n->value = strdup(n->kids->value);
		break;
	case CELL_CALC:
		text = cell_join(n);
		if ((err = cell_eval(text, &v))) {
			cell_fail(cell, err);
		} else {
			snprintf(number, sizeof(number), "%.15g", v == 0 ? 0.0 : v);
			n->value = strdup(number);
		}
		break;
	case CELL_SEND:
	case CELL_TYPE:
		text = cell_join(n);
		if (cell_run_type(cell, n, text))
			n->value = strdup(text);
		break;
	case CELL_FILTER:
#ifdef NAITRE_HDR
		if (cell->client) {
			cell_fail(cell, "windows cannot be filtered while HDR is on");
			break;
		}
#endif
		if (cell_filter_toggle(cell, n->text))
			n->value = strdup("");
		else
			cell_fail(cell, "monochrome, invert, red, green or blue");
		break;
	case CELL_ZOOM:
		if (cell->client) {
			client_set_ui_scale(cell->client, n->scale);
			n->value = strdup("");
			snprintf(number, sizeof(number), "zoom %g", n->scale);
			cell_say(cell, false, number);
		} else {
			cell_fail(cell, "only windows can be zoomed");
		}
		break;
	case CELL_LAUNCH:
		text = cell_join(n);
		if ((err = cell_run_launch(cell, text))) {
			cell_fail(cell, err);
		} else {
			n->value = strdup("");
			cell_say(cell, false, "launched");
		}
		break;
	case CELL_CAPTURE:
		cell_run_capture(cell, n);
		break;
	case CELL_RECOVER:
		if (cell_recover(cell)) {
			n->value = strdup("");
			cell_say(cell, false, "recovered");
		} else {
			cell_fail(cell, "no window was replaced here");
		}
		break;
	case CELL_EXIT:
		cell_run_exit(cell, n->cell);
		break;
	}
	free(text);
}

/* The command is done and gave text. */
static void cell_output(Cell *cell, enum CellKind kind, const char *text) {
	Cell *to = cell->to ? cell_by_id(cell->to) : NULL;
	bool calc = kind == CELL_CALC;
	char msg[128];

	if (to) {
		cell_drop_box(cell);
		snprintf(msg, sizeof(msg), "%s%ssent to %d", calc ? text : "",
				 calc ? ", " : "", cell_number(to->id));
		cell_receive(to, text);
	} else if (calc) {
		snprintf(msg, sizeof(msg), "%s", text);
	} else {
		cell_drop_box(cell);
		cell->out.text = strdup(text);
		cell->box = wlr_scene_buffer_create(cell->tree, NULL);
		/* the box can reach past the window's edge */
		if (cell->client)
			wlr_scene_node_raise_to_top(&cell->client->scene->node);
		snprintf(msg, sizeof(msg), "%ld characters", g_utf8_strlen(text, -1));
		cell_answer(cell, false, text);
	}
	cell_say(cell, false, msg);
}

/* Continues the command as far as possible. May free the cell. */
static void cell_step(Cell *cell) {
	CellNode *n;
	while ((n = cell_next(cell->program))) {
		CellNode *root = cell->program;
		/* these end the command, and exit even the cell */
		bool last = n->kind == CELL_EXIT;
		cell_run_node(cell, n);
		if (last || cell->program != root || !n->value)
			return;
	}
	n = cell->program;
	cell->program = NULL;
	if (n->kind < CELL_SEND)
		cell_output(cell, n->kind, n->value);
	else
		cell_answer(cell, false, cell->result);
	cell_node_free(n);
}

/* The job the command waited for is done. */
static void cell_resume(Cell *cell, const char *text) {
	cell_next(cell->program)->value = strdup(text);
	cell_step(cell);
}

/* May free the cell. */
static void cell_run(Cell *cell) {
	const char *err;

	g_strstrip(cell->input);
	cell->caret = strlen(cell->input);
	if (!*cell->input || cell->program)
		return;
	cell_job_cancel(cell); /* a paste */
	cell_remember(cell);
	if ((cell->program = cell_parse(cell->input, &err)))
		cell_step(cell);
	else
		cell_say(cell, true, err);
}

/* ---- commands from hud-msg ---- */

static void cell_free_finished(void *data) {
	Cell *cell, *tmp;
	wl_list_for_each_safe(cell, tmp, &cells, link) {
		if (cell->temporary && !cell->client && !cell->term && !cell->program)
			cell_free(cell);
	}
}

/* A command has ended: tells whoever sent it through the socket. */
static void cell_answer(Cell *cell, bool failed, const char *text) {
	IpcConn *conn = cell->asker;
	if (cell->temporary && !cell->client && !cell->term)
		wl_event_loop_add_idle(event_loop, cell_free_finished, NULL);
	if (!conn)
		return;
	cell->asker = NULL;
	int32_t fd = fcntl(conn->fd, F_DUPFD_CLOEXEC, 3);
	ipc_conn_close(conn);
	if (fd < 0)
		return;
	char *reply = g_strconcat(failed ? "error\n" : "ok\n", text, NULL);
	cell_write(fd, reply);
	g_free(reply);
}

static void cell_asker_gone(IpcConn *conn) {
	Cell *cell;
	wl_list_for_each(cell, &cells, link) {
		if (cell->asker == conn)
			cell->asker = NULL;
	}
}

/* The focused cell. Without one, a new prompt; screenshots use an invisible
 * one, so that it is not in the picture. */
static Cell *cell_for_command(const char *command) {
	Client *c = selmon->sel;
	if (cell_block_focus && cell_block_focus->tree->node.enabled)
		return cell_block_focus;
	if (c && cell_has_number(c))
		return cell_get(c);
	if (!g_str_has_prefix(command, "capture")) {
		new_cell_prompt(NULL);
		return cell_block_focus;
	}
	Cell *cell = cell_create(layers[LyrTop], ++ipc_next_client_id);
	g_strlcpy(cell->name, "cell", sizeof(cell->name));
	cell->content.text = strdup("");
	cell->temporary = true;
	cell->mon = selmon;
	return cell;
}

/* Runs a command as if it was entered in the focused cell. Returns an error, or
 * NULL when conn is answered and closed by cell_answer, maybe already. */
static const char *cell_run_for(IpcConn *conn, const char *command) {
	command += strspn(command, " \t");
	if (!*command)
		return "no command given";
	if (strlen(command) >= CELL_INPUT_MAX)
		return "the command is too long";
	if (locked || !selmon)
		return "the screen is locked or off";
	Cell *cell = cell_for_command(command);
	if (cell->program)
		return "the focused cell is still running a command";
	g_strlcpy(cell->input, command, sizeof(cell->input));
	cell->result[0] = '\0';
	cell->list_all = false;
	cell->asker = conn;
	cell_run(cell);
	return NULL;
}
