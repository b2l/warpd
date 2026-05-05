/*
 * warpd - A modal keyboard-driven pointing system.
 *
 * © 2019 Raheman Vaiya (see also: LICENSE).
 */
#include "wayland.h"

static uint8_t active_mods = 0;

static void noop() {}
struct keymap_entry keymap[256] = {0};

static void update_mods(const char *name, uint8_t pressed)
{
	if (!name)
		return;

	if (strstr(name, "Control") == name) {
		if (pressed)
			active_mods |= PLATFORM_MOD_CONTROL;
		else
			active_mods &= ~PLATFORM_MOD_CONTROL;
	}

	if (strstr(name, "Shift") == name) {
		if (pressed)
			active_mods |= PLATFORM_MOD_SHIFT;
		else
			active_mods &= ~PLATFORM_MOD_SHIFT;
	}

	if (strstr(name, "Super") == name) {
		if (pressed)
			active_mods |= PLATFORM_MOD_META;
		else
			active_mods &= ~PLATFORM_MOD_META;
	}

	if (strstr(name, "Alt") == name) {
		if (pressed)
			active_mods |= PLATFORM_MOD_ALT;
		else
			active_mods &= ~PLATFORM_MOD_ALT;
	}
}

static void handle_keymap(void *data,
			  struct wl_keyboard *wl_keyboard,
			  uint32_t format, int32_t fd, uint32_t size)
{
	size_t i;
	char *buf;
	struct xkb_context *ctx;
	struct xkb_keymap *xkbmap;
	struct xkb_state *xkbstate;

	assert(format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1);

	buf = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
	assert(buf);

	ctx = xkb_context_new(0);
	assert(ctx);

	xkbmap = xkb_keymap_new_from_string(ctx, buf, XKB_KEYMAP_FORMAT_TEXT_V1, 0);

	assert(xkbmap);
	xkbstate = xkb_state_new(xkbmap);
	assert(xkbstate);

	for (i = 0; i < 248; i++) {
		const xkb_keysym_t *syms;
		if (xkb_keymap_key_get_syms_by_level(xkbmap, i+8,
						     xkb_state_key_get_layout(xkbstate, i+8),
						     0, &syms)) {
			xkb_keysym_get_name(syms[0], keymap[i].name, sizeof keymap[i].name);
		}

		if (xkb_keymap_key_get_syms_by_level(xkbmap, i+8,
						     xkb_state_key_get_layout(xkbstate, i+8),
						     1,
						     &syms)) {
			xkb_keysym_get_name(syms[0], keymap[i].shifted_name, sizeof keymap[i].shifted_name);
		}
	}
	xkb_state_unref(xkbstate);
	xkb_keymap_unref(xkbmap);
	xkb_context_unref(ctx);
}

static struct wl_keyboard_listener wl_keyboard_listener = {
	.key = noop,
	.keymap = handle_keymap,
	.enter = noop,
	.leave = noop,
	.modifiers = noop,
	.repeat_info = noop,
};

void way_input_grab_keyboard()
{
	active_mods = 0;

	/* Flush surface creation requests — they'll be configured
	 * asynchronously via wl_dispatch_nonblock() in next_event. */
	wl_display_flush(wl.dpy);

	if (evdev_grab() < 0) {
		fprintf(stderr, "fatal: failed to grab keyboard via evdev\n");
		exit(1);
	}
}

void way_input_ungrab_keyboard()
{
	evdev_ungrab();
}

static void wl_dispatch_nonblock(void)
{
	struct pollfd pfd = {
		.fd = wl_display_get_fd(wl.dpy),
		.events = POLLIN,
	};

	wl_display_flush(wl.dpy);

	if (poll(&pfd, 1, 0) > 0)
		wl_display_dispatch(wl.dpy);
	else
		wl_display_dispatch_pending(wl.dpy);
}

struct input_event *way_input_next_event(int timeout)
{
	static struct input_event ev;
	uint8_t code, pressed;

	wl_dispatch_nonblock();

	while (!evdev_next_event(timeout ? timeout : 10, &code, &pressed)) {
		if (timeout)
			return NULL;
		wl_dispatch_nonblock();
	}

	update_mods(way_input_lookup_name(code, 0), pressed);

	ev.code = code;
	ev.pressed = pressed;
	ev.mods = active_mods;

	return &ev;
}

void init_input()
{
	wl_keyboard_add_listener(wl_seat_get_keyboard(wl.seat), &wl_keyboard_listener, NULL);
}
