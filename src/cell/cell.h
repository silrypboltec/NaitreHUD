/* Cell state. A cell is a window or a text block standing on its own; both
 * have a number and a command prompt, styled after Arcan's Pipeworld. */
#include "eval.h"
#ifndef NAITRE_HDR
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#endif
#include <drm_fourcc.h>
#include <fcntl.h>
#include <pango/pangocairo.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/render/drm_format_set.h>
#include <wlr/render/drm_syncobj.h>
#include <wlr/render/interface.h>
#include <wlr/render/pass.h>
#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_texture.h>

#define CELL_INPUT_MAX 1024
#define CELL_HINTS 15
#define CELL_CTRL_C 0x03
#define CELL_CTRL_V 0x16

enum CellFilter {
	CELL_FILTER_NONE,
	CELL_FILTER_MONOCHROME, /* same order as cell_filters */
	CELL_FILTER_INVERT,
	CELL_FILTER_RED,
	CELL_FILTER_GREEN,
	CELL_FILTER_BLUE,
};

typedef struct {
	char *text;
	double scroll; /* first visible line */
} CellText;

/* Everything a cell's picture depends on besides its text. */
typedef struct {
	int32_t number, maxw, radius;
	int32_t bar; /* height when painted as a title bar */
	bool active, selected, prompt;
	bool typing; /* the terminal has the keys */
	double zoom, scale;
	float color[4];
} CellView;

/* Unscaled sizes of a painted cell. */
typedef struct {
	int32_t w, h;
	int32_t bar;   /* bottom of the title row */
	int32_t body;  /* top of the text */
	int32_t field; /* left of the input */
} CellSize;

typedef struct {
	int32_t count;
	size_t start; /* of the word in the input they replace */
	char text[CELL_HINTS][64];
	const char *help[CELL_HINTS];
} CellHints;

typedef struct Cell Cell;
typedef struct CellJob CellJob;
typedef struct CellLaunch CellLaunch;

/* A window out of sight, because another one was launched in its cell. */
typedef struct {
	struct wl_list link; /* Cell::stowed */
	Client *client;
	cairo_surface_t *image; /* small and gray, or NULL */
	enum CellFilter filter;
} CellStowed;

struct Cell {
	struct wl_list link; /* cells */
	uint32_t id;		 /* opening order */
	Client *client;		 /* NULL for a block */
	char name[64];

	struct wlr_scene_tree *tree;
	struct wlr_scene_shadow *shadow;
	struct wlr_scene_buffer *prompt; /* a block's prompt includes its text */
	struct wlr_scene_buffer *box;	 /* output, not yet a block */
	struct wlr_scene_buffer *hints;
	CellView view;
	CellSize size;
	bool dirty;

	char input[CELL_INPUT_MAX];
	size_t caret;
	char result[256]; /* shown in place of the input when set */
	bool failed;	  /* result is an error message */
	bool list_all;	  /* Tab was pressed in an empty prompt */
	int32_t hint;	  /* highlighted suggestion */
	CellText out;	  /* text of the box */
	CellNode *program; /* running command, see run.h */
	CellJob *job;	   /* the part of it being waited for */
	char *piped;	   /* stdin: what a linked cell sent last */
	IpcConn *asker;	   /* waits for the end of the command, or NULL */
	uint32_t to;	   /* cell the output is linked to, or 0 */
	struct wlr_scene_tree *line; /* drawing of the link, see link.h */
	struct wlr_buffer *dash;
	float dash_look[6]; /* color, angle and scale of it */
	enum CellFilter filter;
	struct wl_list filtered; /* CellFiltered */
	size_t past;			 /* steps back in the history */
	char *draft;			 /* input before the first of them */

	/* windows only */
	struct wl_list stowed; /* CellStowed, the last one comes back first */
	struct wlr_scene_buffer *preview;
	double preview_look; /* scale it was painted for, 0 to repaint */
	double px, py; /* how far the preview was moved */

	/* blocks only */
	bool standalone; /* has a prompt even while they are toggled off; kept by
						a window opened from it */
	CellText content;
	bool collapsed;
	uint32_t parent; /* cell it is attached below, 0 once moved */
	Monitor *mon;
	uint32_t tags;
	double x, y; /* canvas position */
	cairo_surface_t *image;
	CellLaunch *term; /* interactive program shown in it, see launch.h */
	bool fit;		  /* move it onto the screen once its size is known */
	bool temporary;	  /* made for one program or command, closed with it */
	int32_t keymap;	  /* lines shown of the list of keys, 0 for other cells */
};

/* Of a line of text in a cell. */
static int32_t cell_line_height(void);

static struct wl_list cells = {.prev = &cells, .next = &cells};
static bool cell_prompt_on = false;
static bool cell_active = false;	 /* the focused cell's prompt has the keys */
static Cell *cell_block_focus = NULL; /* else the focused window is meant */
static uint32_t cell_selection_owner; /* window text was last selected in */

static void cell_job_cancel(Cell *cell);
static void cell_launch_end(CellLaunch *l);
static void cell_term_scroll(CellLaunch *l, double lines);
static void cell_unlink(Cell *cell);
static void cell_center_block(Cell *b);
static bool cell_is_selecting(Cell *cell);
static void cell_pointer_forget(Cell *cell);
static void cell_filter_clear(Cell *cell);
static void cell_answer(Cell *cell, bool failed, const char *text);

static bool cell_has_number(Client *c) {
	return c->mon && !c->iskilling && !c->swallowing &&
		   !client_is_unmanaged(c) && client_surface(c)->mapped;
}

/* Whether its prompt is shown. */
static bool cell_prompting(Cell *cell) {
	return cell_prompt_on || (cell && cell->standalone);
}

/* Height of the title bar between the top border and the window, or 0. */
static int32_t cell_bar(Client *c) {
	static int32_t height;
	if (!cell_swallows_window || c->isfullscreen || !cell_prompting(c->cell) ||
		client_is_unmanaged(c) || client_is_x11_popup(c))
		return 0;
	if (!height)
		height = cell_line_height() + 8;
	return height;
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

static Cell *cell_create(struct wlr_scene_tree *parent, uint32_t id) {
	Cell *cell = ecalloc(1, sizeof(*cell));
	cell->id = id;
	cell->tree = wlr_scene_tree_create(parent);
	cell->shadow = wlr_scene_shadow_create(cell->tree, 0, 0, 0, 8,
										   (float[4]){0, 0, 0, 0.6f});
	cell->prompt = wlr_scene_buffer_create(cell->tree, NULL);
	cell->dirty = true;
	wl_list_init(&cell->filtered);
	wl_list_init(&cell->stowed);
	wl_list_insert(cells.prev, &cell->link);
	return cell;
}

static Cell *cell_get(Client *c) {
	if (!c->cell) {
		c->cell = cell_create(c->scene, c->ipc_id);
		c->cell->client = c;
		cell_read_name(c, c->cell->name, sizeof(c->cell->name));
	}
	return c->cell;
}

static void cell_drop_box(Cell *cell) {
	if (cell->box)
		wlr_scene_node_destroy(&cell->box->node);
	cell->box = NULL;
	free(cell->out.text);
	cell->out = (CellText){0};
}

/* Takes the prompt out of the scene, before the window is snapshotted. */
static void cell_hide(Cell *cell) {
	if (!cell)
		return;
	cell_drop_box(cell);
	wlr_scene_node_destroy(&cell->tree->node);
	cell->tree = NULL;
	cell->hints = NULL;
	cell->preview = NULL;
}

/* Ends the running command. */
static void cell_stop(Cell *cell) {
	cell_job_cancel(cell);
	cell_node_free(cell->program);
	cell->program = NULL;
}

static void cell_free(Cell *cell) {
	if (!cell)
		return;
	cell_stop(cell);
	cell_answer(cell, true, "the cell was closed");
	cell_pointer_forget(cell);
	cell_unlink(cell);
	cell_filter_clear(cell);
	cell_drop_box(cell);
	if (cell->term)
		cell_launch_end(cell->term);
	if (cell_block_focus == cell)
		cell_block_focus = NULL;
	if (cell->client)
		cell->client->cell = NULL;
	if (cell->tree)
		wlr_scene_node_destroy(&cell->tree->node);
	if (cell->image)
		cairo_surface_destroy(cell->image);
	wl_list_remove(&cell->link);
	free(cell->content.text);
	free(cell->piped);
	g_free(cell->draft);
	free(cell);
}

static void cell_changed(Cell *cell) {
	cell->dirty = true;
	request_fresh_all_monitors();
}

static void cell_say(Cell *cell, bool failed, const char *msg) {
	snprintf(cell->result, sizeof(cell->result), "%s", msg);
	cell->failed = failed;
	cell_changed(cell);
	if (!cell->program)
		cell_answer(cell, failed, msg);
}

static void cell_fail(Cell *cell, const char *msg) {
	cell_stop(cell);
	cell_say(cell, true, msg);
}

/* The cell that is selected, whether or not its prompt has the keys. */
static bool cell_selected(Cell *cell) {
	return cell_block_focus ? cell_block_focus == cell
							: cell->client && selmon &&
								  selmon->sel == cell->client;
}

/* A cell keeps its id when another window takes its place. */
static uint32_t cell_client_id(Client *c) {
	return c->cell ? c->cell->id : c->ipc_id;
}

/* Numbers are derived from the opening order, so closing a cell never leaves
 * a gap and rearranging windows does not renumber them. */
static int32_t cell_number(uint32_t id) {
	Client *c;
	Cell *b;
	int32_t n = 1;
	wl_list_for_each(c, &clients, link) {
		if (cell_has_number(c) && cell_client_id(c) < id)
			n++;
	}
	wl_list_for_each(b, &cells, link) {
		if (!b->client && b->id < id)
			n++;
	}
	return n;
}

static Cell *cell_by_number(long number) {
	Client *c;
	Cell *b;
	wl_list_for_each(c, &clients, link) {
		if (cell_has_number(c) && cell_number(cell_client_id(c)) == number)
			return cell_get(c);
	}
	wl_list_for_each(b, &cells, link) {
		if (!b->client && cell_number(b->id) == number)
			return b;
	}
	return NULL;
}

static Cell *cell_by_id(uint32_t id) {
	Cell *cell;
	wl_list_for_each(cell, &cells, link) {
		if (cell->id == id && (!cell->client || cell_has_number(cell->client)))
			return cell;
	}
	return NULL;
}

static bool cell_infinite(Cell *cell) {
	Client *c = cell->client;
	if (cell->keymap) /* stays on the screen */
		return false;
	return is_infinite_layout(c ? c->mon : cell->mon) &&
		   !(c && (c->isfullscreen || c->ismaximizescreen));
}

static double cell_zoom(Cell *cell) {
	return cell_infinite(cell)
			   ? infinite_zoom_of(cell->client ? cell->client->mon : cell->mon)
			   : 1.0;
}

/* Where the contents of a cell are on the screen, without window borders. */
static struct wlr_box cell_screen_box(Cell *cell) {
	double z = cell_zoom(cell);
	Client *c = cell->client;
	if (!c)
		return (struct wlr_box){cell->tree->node.x, cell->tree->node.y,
								(int32_t)round(cell->size.w * z),
								(int32_t)round(cell->size.h * z)};
	int32_t bw = (int32_t)round(c->bw * z);
	int32_t bar = (int32_t)round(cell_bar(c) * z);
	return (struct wlr_box){
		c->scene->node.x + bw, c->scene->node.y + bw + bar,
		(int32_t)round(c->animation.current.width * z) - 2 * bw,
		(int32_t)round(c->animation.current.height * z) - 2 * bw - bar};
}

/* The cell a command names, 0 being the one it runs in. Fails it if there is
 * none. */
static Cell *cell_named(Cell *cell, long number) {
	char msg[64];
	Cell *named = number ? cell_by_number(number) : cell;
	if (!named) {
		snprintf(msg, sizeof(msg), "no cell %ld", number);
		cell_fail(cell, msg);
	}
	return named;
}

/* Remembers which window the primary selection comes from: the source itself
 * does not tell. */
static void cell_note_selection(struct wl_listener *listener, void *data) {
	Client *c = NULL;
	LayerSurface *l = NULL;
	toplevel_from_wlr_surface(seat->keyboard_state.focused_surface, &c, &l);
	cell_selection_owner = c ? c->ipc_id : 0;
}
