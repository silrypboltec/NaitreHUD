/* HDR needs wlroots 0.20 and its Vulkan renderer, which scenefx cannot use.
 * With hdr=1, naitre therefore replaces itself with naitre-hdr, the same source
 * built with -Dhdr=true. If that finds no usable Vulkan, it goes back. */

static char **hdr_argv; /* of main */

#ifndef NAITRE_HDR

static void hdr_start(void) {
	bool failed = getenv("NAITRE_HDR_FAILED") != NULL;
	char self[PATH_MAX];

	unsetenv("NAITRE_HDR_FAILED"); /* not for the programs started later */
	if (!hdr)
		return;
	if (failed) {
		fprintf(stderr, "naitre: no Vulkan renderer, starting without HDR\n");
		return;
	}
	ssize_t len = readlink("/proc/self/exe", self, sizeof(self) - 1);
	if (len > 0) {
		self[len] = '\0';
		setenv("NAITRE_WITHOUT_HDR", self, 1);
	}
	execvp(NAITRE_HDR_PROGRAM, hdr_argv);
	fprintf(stderr, "naitre: starting without HDR, cannot run %s: %s\n",
			NAITRE_HDR_PROGRAM, strerror(errno));
	unsetenv("NAITRE_WITHOUT_HDR");
}

#else
#include "corners.h"

static char *hdr_fallback; /* path of naitre */

static void hdr_start(void) {
	const char *path = getenv("NAITRE_WITHOUT_HDR");
	hdr_fallback = path ? strdup(path) : NULL;
	unsetenv("NAITRE_WITHOUT_HDR");
	/* Loads the fonts. The first time, the newer fontconfig reads all of them
	 * for seconds, and a key held down meanwhile would repeat. */
	cell_line_height();
}

static struct wlr_renderer *hdr_renderer_create(struct wlr_backend *backend) {
	const char *env = getenv("WLR_RENDERER");
	char *old = env ? strdup(env) : NULL;

	setenv("WLR_RENDERER", "vulkan", 1);
	struct wlr_renderer *renderer = wlr_renderer_autocreate(backend);
	if (old)
		setenv("WLR_RENDERER", old, 1);
	else
		unsetenv("WLR_RENDERER");
	free(old);
	return renderer;
}

/* Only returns if there is no naitre to go back to. */
static void hdr_give_up(void) {
	if (!hdr_fallback)
		return;
	wlr_backend_destroy(backend);
	wl_display_destroy(dpy); /* also gives the session back */
	setenv("NAITRE_HDR_FAILED", "1", 1);
	execv(hdr_fallback, hdr_argv);
}

/* Lets clients say which colors their buffers have. */
static void hdr_create_globals(void) {
	size_t tf_len = 0, primaries_len = 0;
	enum wp_color_manager_v1_transfer_function *tf =
		wlr_color_manager_v1_transfer_function_list_from_renderer(drw, &tf_len);
	enum wp_color_manager_v1_primaries *primaries =
		wlr_color_manager_v1_primaries_list_from_renderer(drw, &primaries_len);
	const enum wp_color_manager_v1_render_intent intent =
		WP_COLOR_MANAGER_V1_RENDER_INTENT_PERCEPTUAL;

	struct wlr_color_manager_v1 *manager = wlr_color_manager_v1_create(
		dpy, 2,
		&(struct wlr_color_manager_v1_options){
			.features = {.parametric = true,
						 .set_mastering_display_primaries = true},
			.render_intents = &intent,
			.render_intents_len = 1,
			.transfer_functions = tf,
			.transfer_functions_len = tf_len,
			.primaries = primaries,
			.primaries_len = primaries_len,
		});
	free(tf);
	free(primaries);
	if (manager)
		wlr_scene_set_color_manager_v1(scene, manager);
	else
		wlr_log(WLR_ERROR, "hdr: failed to create the color manager");
	wlr_color_representation_manager_v1_create_with_renderer(dpy, 1, drw);
}

static bool hdr_commit(Monitor *m, uint32_t format,
					   const struct wlr_output_image_description *desc) {
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	state.allow_reconfiguration = true;
	wlr_output_state_set_render_format(&state, format);
	/* tested before the scene, which keeps the color transform it is given */
	bool ok = wlr_output_state_set_image_description(&state, desc) &&
			  wlr_output_test_state(m->wlr_output, &state) &&
			  wlr_scene_output_build_state(m->scene_output, &state, NULL) &&
			  wlr_output_commit_state(m->wlr_output, &state);
	wlr_output_state_finish(&state);
	return ok;
}

static void hdr_enable_output(Monitor *m) {
	struct wlr_output *o = m->wlr_output;
	const struct wlr_output_image_description pq = {
		.primaries = WLR_COLOR_NAMED_PRIMARIES_BT2020,
		.transfer_function = WLR_COLOR_TRANSFER_FUNCTION_ST2084_PQ,
	};

	if (!(o->supported_primaries & pq.primaries) ||
		!(o->supported_transfer_functions & pq.transfer_function) ||
		!drw->features.output_color_transform) {
		wlr_log(WLR_INFO, "hdr: not supported by output %s", o->name);
		return;
	}
	if (hdr_commit(m, DRM_FORMAT_XRGB2101010, &pq) ||
		hdr_commit(m, DRM_FORMAT_XBGR2101010, &pq)) {
		wlr_log(WLR_INFO, "hdr: enabled for output %s", o->name);
		return;
	}
	wlr_log(WLR_ERROR, "hdr: output %s refused it", o->name);
	hdr_commit(m, DRM_FORMAT_XRGB8888, NULL);
}

#endif
