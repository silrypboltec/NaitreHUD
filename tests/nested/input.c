/* Types and clicks in the compositor at WAYLAND_DISPLAY. Arguments, in order:
 *   t:<text>     type ASCII text        s:<ms>      wait
 *   k:<keysym>   press a key            m:<mask>    hold modifiers (1 Shift,
 *   a:<keysym>   the same with Alt                  4 Ctrl, 8 Alt; 0 releases)
 *   h:<keysym>:<ms>  hold a key
 *   move <x> <y>, down, up (left button), rdown, rup (right button), wheel,
 *   wheelup */
#define _GNU_SOURCE
#include "virtual-keyboard.h"
#include "virtual-pointer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#define SCREEN_W 1280
#define SCREEN_H 720
#define BTN_LEFT 0x110
#define BTN_RIGHT 0x111

static struct wl_display *display;
static struct wl_seat *seat;
static struct zwp_virtual_keyboard_manager_v1 *keyboards;
static struct zwlr_virtual_pointer_manager_v1 *pointers;
static struct zwp_virtual_keyboard_v1 *kb;
static struct zwlr_virtual_pointer_v1 *ptr;
static struct xkb_keymap *keymap;

static void fail(const char *what, const char *arg) {
	fprintf(stderr, "input: %s: %s\n", what, arg);
	exit(1);
}

static void wait_ms(long ms) {
	nanosleep(&(struct timespec){ms / 1000, ms % 1000 * 1000000}, NULL);
}

static uint32_t now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void global(void *data, struct wl_registry *r, uint32_t name,
				   const char *iface, uint32_t version) {
	if (!strcmp(iface, wl_seat_interface.name))
		seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
	else if (!strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name))
		keyboards = wl_registry_bind(
			r, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
	else if (!strcmp(iface, zwlr_virtual_pointer_manager_v1_interface.name))
		pointers = wl_registry_bind(
			r, name, &zwlr_virtual_pointer_manager_v1_interface, 1);
}
static void global_remove(void *data, struct wl_registry *r, uint32_t name) {}

/* Both devices are made on first use: a new keyboard changes the seat's. */
static void need_keyboard(void) {
	if (kb)
		return;
	if (!keyboards || !seat)
		fail("not supported", "virtual keyboard");
	keymap = xkb_keymap_new_from_names(
		xkb_context_new(0), &(struct xkb_rule_names){.layout = "us"}, 0);
	if (!keymap)
		fail("no keymap", "us");
	char *text = xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
	size_t size = strlen(text) + 1;
	int fd = memfd_create("keymap", 0);
	if (fd < 0 || write(fd, text, size) != (ssize_t)size)
		fail("no memory", "keymap");
	kb = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(keyboards, seat);
	zwp_virtual_keyboard_v1_keymap(kb, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd,
								   size);
	wl_display_roundtrip(display);
	wait_ms(30);
}

static void modifiers(uint32_t mask) {
	need_keyboard();
	zwp_virtual_keyboard_v1_modifiers(kb, mask, 0, 0, 0);
	wl_display_roundtrip(display);
}

static void press(xkb_keysym_t want, uint32_t mods, long hold) {
	const xkb_keysym_t *syms;
	need_keyboard();
	for (xkb_keycode_t code = 9; code < 130; code++) {
		for (xkb_level_index_t level = 0; level < 2; level++) {
			if (xkb_keymap_key_get_syms_by_level(keymap, code, 0, level,
												 &syms) != 1 ||
				syms[0] != want)
				continue;
			mods |= level; /* the second level is Shift, which is bit 0 */
			if (mods)
				modifiers(mods);
			zwp_virtual_keyboard_v1_key(kb, now(), code - 8, 1);
			wl_display_roundtrip(display);
			wait_ms(4 + hold);
			zwp_virtual_keyboard_v1_key(kb, now(), code - 8, 0);
			wl_display_roundtrip(display);
			wait_ms(4);
			if (mods)
				modifiers(0);
			return;
		}
	}
	fail("no key for", xkb_keysym_to_utf32(want) ? "character" : "keysym");
}

static xkb_keysym_t keysym(const char *name) {
	xkb_keysym_t sym = xkb_keysym_from_name(name, 0);
	if (sym == XKB_KEY_NoSymbol)
		fail("unknown keysym", name);
	return sym;
}

int main(int argc, char **argv) {
	static const struct wl_registry_listener listener = {global, global_remove};

	if (!(display = wl_display_connect(NULL)))
		fail("cannot connect", "WAYLAND_DISPLAY");
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &listener, NULL);
	wl_display_roundtrip(display);

	for (int i = 1; i < argc; i++) {
		char *arg = argv[i];
		if (arg[0] && arg[1] == ':') {
			char *value = arg + 2, *hold;
			switch (arg[0]) {
			case 's':
				wait_ms(atol(value));
				break;
			case 'm':
				modifiers(atoi(value));
				break;
			case 'k':
				press(keysym(value), 0, 0);
				break;
			case 'a':
				press(keysym(value), 8, 0);
				break;
			case 'h':
				if (!(hold = strchr(value, ':')))
					fail("no duration", arg);
				*hold++ = '\0';
				press(keysym(value), 0, atol(hold));
				break;
			case 't':
				for (; *value; value++)
					press(xkb_utf32_to_keysym((unsigned char)*value), 0, 0);
				break;
			default:
				fail("unknown argument", arg);
			}
			continue;
		}

		if (!ptr) {
			if (!pointers)
				fail("not supported", "virtual pointer");
			ptr = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(
				pointers, NULL);
		}
		if (!strcmp(arg, "move") && i + 2 < argc) {
			zwlr_virtual_pointer_v1_motion_absolute(ptr, now(), atoi(argv[i + 1]),
													atoi(argv[i + 2]), SCREEN_W,
													SCREEN_H);
			i += 2;
		} else if (!strcmp(arg, "down") || !strcmp(arg, "up")) {
			zwlr_virtual_pointer_v1_button(ptr, now(), BTN_LEFT, arg[0] == 'd');
		} else if (!strcmp(arg, "rdown") || !strcmp(arg, "rup")) {
			zwlr_virtual_pointer_v1_button(ptr, now(), BTN_RIGHT, arg[1] == 'd');
		} else if (!strcmp(arg, "wheel") || !strcmp(arg, "wheelup")) {
			zwlr_virtual_pointer_v1_axis(ptr, now(), 0,
										 wl_fixed_from_int(arg[5] ? -15 : 15));
		} else {
			fail("unknown argument", arg);
		}
		zwlr_virtual_pointer_v1_frame(ptr);
		wl_display_roundtrip(display);
		wait_ms(80);
	}
	/* the devices vanish with us, so let the last event be handled first */
	wait_ms(80);
	return 0;
}
