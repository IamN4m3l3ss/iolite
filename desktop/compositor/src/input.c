/*
 * Input: the sec_ts touchscreen, gpio-keys (power, volume) and, if one is
 * ever plugged in, a pointer. Every event is offered to the shell first.
 */
#include <stdlib.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_touch.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/util/log.h>
#include "server.h"
#include "shell.h"

static void update_caps(struct iol_server *server);

/* Topmost surface at a layout point, with surface-local coordinates. */
struct wlr_surface *surface_at(struct iol_server *server, double lx, double ly,
			       double *sx, double *sy, struct wlr_scene_node **node_out)
{
	struct wlr_scene_node *node = wlr_scene_node_at(&server->scene->tree.node, lx, ly, sx, sy);
	if (node_out)
		*node_out = node;
	if (!node || node->type != WLR_SCENE_NODE_BUFFER)
		return NULL;
	struct wlr_scene_surface *ss =
		wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
	return ss ? ss->surface : NULL;
}

void focus_surface(struct iol_server *server, struct wlr_surface *surface)
{
	struct wlr_seat *seat = server->seat;
	if (!surface) {
		wlr_seat_keyboard_notify_clear_focus(seat);
		return;
	}
	if (seat->keyboard_state.focused_surface == surface)
		return;
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(seat);
	if (kb)
		wlr_seat_keyboard_notify_enter(seat, surface, kb->keycodes,
					       kb->num_keycodes, &kb->modifiers);
	else
		wlr_seat_keyboard_notify_enter(seat, surface, NULL, 0, NULL);
}

/* ---- keys ---- */

static void kb_modifiers(struct wl_listener *listener, void *data)
{
	struct iol_keyboard *kb = wl_container_of(listener, kb, modifiers);
	wlr_seat_set_keyboard(kb->server->seat, kb->wlr_keyboard);
	wlr_seat_keyboard_notify_modifiers(kb->server->seat, &kb->wlr_keyboard->modifiers);
}

static void kb_key(struct wl_listener *listener, void *data)
{
	struct iol_keyboard *kb = wl_container_of(listener, kb, key);
	struct iol_server *server = kb->server;
	struct wlr_keyboard_key_event *ev = data;
	bool pressed = ev->state == WL_KEYBOARD_KEY_STATE_PRESSED;

	const xkb_keysym_t *syms;
	int n = xkb_state_key_get_syms(kb->wlr_keyboard->xkb_state, ev->keycode + 8, &syms);
	xkb_keysym_t sym = n > 0 ? syms[0] : XKB_KEY_NoSymbol;

	if (shell_key(server, ev->keycode, sym, pressed, ev->time_msec))
		return;
	wlr_seat_set_keyboard(server->seat, kb->wlr_keyboard);
	wlr_seat_keyboard_notify_key(server->seat, ev->time_msec, ev->keycode, ev->state);
}

static void kb_destroy(struct wl_listener *listener, void *data)
{
	struct iol_keyboard *kb = wl_container_of(listener, kb, destroy);
	wl_list_remove(&kb->modifiers.link);
	wl_list_remove(&kb->key.link);
	wl_list_remove(&kb->destroy.link);
	wl_list_remove(&kb->link);
	struct iol_server *server = kb->server;
	free(kb);
	update_caps(server);
}

/* virtual: an on-screen keyboard client that brings its own keymap */
static void new_keyboard(struct iol_server *server, struct wlr_input_device *dev, bool virtual)
{
	struct wlr_keyboard *wk = wlr_keyboard_from_input_device(dev);
	struct iol_keyboard *kb = calloc(1, sizeof(*kb));
	kb->server = server;
	kb->wlr_keyboard = wk;
	kb->is_virtual = virtual;

	if (!virtual) {
		struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		struct xkb_keymap *map = xkb_keymap_new_from_names(ctx, NULL,
								   XKB_KEYMAP_COMPILE_NO_FLAGS);
		wlr_keyboard_set_keymap(wk, map);
		xkb_keymap_unref(map);
		xkb_context_unref(ctx);
		wlr_keyboard_set_repeat_info(wk, 25, 600);
	}

	kb->modifiers.notify = kb_modifiers;
	wl_signal_add(&wk->events.modifiers, &kb->modifiers);
	kb->key.notify = kb_key;
	wl_signal_add(&wk->events.key, &kb->key);
	kb->destroy.notify = kb_destroy;
	wl_signal_add(&dev->events.destroy, &kb->destroy);
	wlr_seat_set_keyboard(server->seat, wk);
	wl_list_insert(&server->keyboards, &kb->link);
}

/* ---- touch ---- */

static int slot(int32_t id)
{
	return id >= 0 && id < IOL_MAX_TOUCH ? id : -1;
}

static void touch_down(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, touch_down);
	struct wlr_touch_down_event *ev = data;
	int s = slot(ev->touch_id);
	double lx, ly, sx, sy;

	if (s < 0)
		return;
	wlr_cursor_absolute_to_layout_coords(server->cursor, &ev->touch->base,
					     ev->x, ev->y, &lx, &ly);
	server->touch[s].active = true;
	server->touch[s].shell = shell_touch_down(server, ev->touch_id, lx, ly, ev->time_msec);
	if (server->touch[s].shell)
		return;

	struct wlr_scene_node *node;
	struct wlr_surface *surface = surface_at(server, lx, ly, &sx, &sy, &node);
	if (!surface) {
		server->touch[s].active = false;
		return;
	}
	struct iol_view *view = view_from_node(node);
	if (view && view != view_top(server))
		view_focus(view);
	server->touch[s].ox = lx - sx;
	server->touch[s].oy = ly - sy;
	wlr_seat_touch_notify_down(server->seat, surface, ev->time_msec, ev->touch_id, sx, sy);
}

static void touch_motion(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, touch_motion);
	struct wlr_touch_motion_event *ev = data;
	int s = slot(ev->touch_id);
	double lx, ly;

	if (s < 0 || !server->touch[s].active)
		return;
	wlr_cursor_absolute_to_layout_coords(server->cursor, &ev->touch->base,
					     ev->x, ev->y, &lx, &ly);
	if (server->touch[s].shell) {
		shell_touch_motion(server, ev->touch_id, lx, ly, ev->time_msec);
		return;
	}
	/* Motion stays relative to the surface the finger went down on. */
	wlr_seat_touch_notify_motion(server->seat, ev->time_msec, ev->touch_id,
				     lx - server->touch[s].ox, ly - server->touch[s].oy);
}

static void touch_up(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, touch_up);
	struct wlr_touch_up_event *ev = data;
	int s = slot(ev->touch_id);

	if (s < 0 || !server->touch[s].active)
		return;
	server->touch[s].active = false;
	if (server->touch[s].shell)
		shell_touch_up(server, ev->touch_id, ev->time_msec);
	else
		wlr_seat_touch_notify_up(server->seat, ev->time_msec, ev->touch_id);
}

static void touch_cancel(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, touch_cancel);
	struct wlr_touch_cancel_event *ev = data;
	int s = slot(ev->touch_id);

	if (s < 0 || !server->touch[s].active)
		return;
	server->touch[s].active = false;
	if (server->touch[s].shell) {
		shell_touch_cancel(server, ev->touch_id);
		return;
	}
	struct wlr_touch_point *p = wlr_seat_touch_get_point(server->seat, ev->touch_id);
	if (p && p->client)
		wlr_seat_touch_notify_cancel(server->seat, p->client);
}

static void touch_frame(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, touch_frame);
	wlr_seat_touch_notify_frame(server->seat);
}

/* ---- pointer (debugging aid: a USB mouse; the phone itself has none) ---- */

static void pointer_motion_common(struct iol_server *server, uint32_t time)
{
	double sx, sy;
	struct wlr_surface *surface = surface_at(server, server->cursor->x, server->cursor->y,
						 &sx, &sy, NULL);
	if (surface) {
		wlr_seat_pointer_notify_enter(server->seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(server->seat, time, sx, sy);
	} else {
		wlr_seat_pointer_clear_focus(server->seat);
	}
}

static void cursor_motion(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, cursor_motion);
	struct wlr_pointer_motion_event *ev = data;
	wlr_cursor_move(server->cursor, &ev->pointer->base, ev->delta_x, ev->delta_y);
	pointer_motion_common(server, ev->time_msec);
}

static void cursor_motion_absolute(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, cursor_motion_absolute);
	struct wlr_pointer_motion_absolute_event *ev = data;
	wlr_cursor_warp_absolute(server->cursor, &ev->pointer->base, ev->x, ev->y);
	pointer_motion_common(server, ev->time_msec);
}

static void cursor_button(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, cursor_button);
	struct wlr_pointer_button_event *ev = data;
	if (ev->state == WL_POINTER_BUTTON_STATE_PRESSED) {
		double sx, sy;
		struct wlr_scene_node *node;
		surface_at(server, server->cursor->x, server->cursor->y, &sx, &sy, &node);
		struct iol_view *view = view_from_node(node);
		if (view)
			view_focus(view);
	}
	wlr_seat_pointer_notify_button(server->seat, ev->time_msec, ev->button, ev->state);
}

static void cursor_axis(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, cursor_axis);
	struct wlr_pointer_axis_event *ev = data;
	wlr_seat_pointer_notify_axis(server->seat, ev->time_msec, ev->orientation, ev->delta,
				     ev->delta_discrete, ev->source, ev->relative_direction);
}

static void cursor_frame(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, cursor_frame);
	wlr_seat_pointer_notify_frame(server->seat);
}

/* ---- devices ---- */

static void new_input(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, new_input);
	struct wlr_input_device *dev = data;

	switch (dev->type) {
	case WLR_INPUT_DEVICE_KEYBOARD:
		new_keyboard(server, dev, false);
		break;
	case WLR_INPUT_DEVICE_TOUCH:
		wlr_cursor_attach_input_device(server->cursor, dev);
		if (server->output)
			wlr_cursor_map_input_to_output(server->cursor, dev,
						       server->output->wlr_output);
		server->has_touch = true;
		break;
	case WLR_INPUT_DEVICE_POINTER:
		wlr_cursor_attach_input_device(server->cursor, dev);
		server->has_pointer = true;
		break;
	default:
		break;
	}
	wlr_log(WLR_INFO, "input: %s (type %d)", dev->name ? dev->name : "?", dev->type);
	update_caps(server);
}

static void new_virtual_keyboard(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, new_virtual_keyboard);
	struct wlr_virtual_keyboard_v1 *vk = data;
	new_keyboard(server, &vk->keyboard.base, true);
	wlr_log(WLR_INFO, "input: virtual keyboard");
	update_caps(server);
}

static void update_caps(struct iol_server *server)
{
	uint32_t caps = 0;
	if (!wl_list_empty(&server->keyboards))
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	if (server->has_touch)
		caps |= WL_SEAT_CAPABILITY_TOUCH;
	if (server->has_pointer)
		caps |= WL_SEAT_CAPABILITY_POINTER;
	wlr_seat_set_capabilities(server->seat, caps);
}

static void request_set_selection(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, request_set_selection);
	struct wlr_seat_request_set_selection_event *ev = data;
	wlr_seat_set_selection(server->seat, ev->source, ev->serial);
}

static void request_set_primary_selection(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, request_set_primary_selection);
	struct wlr_seat_request_set_primary_selection_event *ev = data;
	wlr_seat_set_primary_selection(server->seat, ev->source, ev->serial);
}

void input_init(struct iol_server *server)
{
	wl_list_init(&server->keyboards);
	server->seat = wlr_seat_create(server->display, "seat0");
	server->cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(server->cursor, server->output_layout);

	struct wlr_virtual_keyboard_manager_v1 *vk_mgr =
		wlr_virtual_keyboard_manager_v1_create(server->display);
	server->new_virtual_keyboard.notify = new_virtual_keyboard;
	wl_signal_add(&vk_mgr->events.new_virtual_keyboard, &server->new_virtual_keyboard);

	server->new_input.notify = new_input;
	wl_signal_add(&server->backend->events.new_input, &server->new_input);
	server->request_set_selection.notify = request_set_selection;
	wl_signal_add(&server->seat->events.request_set_selection, &server->request_set_selection);
	server->request_set_primary_selection.notify = request_set_primary_selection;
	wl_signal_add(&server->seat->events.request_set_primary_selection,
		      &server->request_set_primary_selection);

	server->touch_down.notify = touch_down;
	wl_signal_add(&server->cursor->events.touch_down, &server->touch_down);
	server->touch_motion.notify = touch_motion;
	wl_signal_add(&server->cursor->events.touch_motion, &server->touch_motion);
	server->touch_up.notify = touch_up;
	wl_signal_add(&server->cursor->events.touch_up, &server->touch_up);
	server->touch_cancel.notify = touch_cancel;
	wl_signal_add(&server->cursor->events.touch_cancel, &server->touch_cancel);
	server->touch_frame.notify = touch_frame;
	wl_signal_add(&server->cursor->events.touch_frame, &server->touch_frame);

	server->cursor_motion.notify = cursor_motion;
	wl_signal_add(&server->cursor->events.motion, &server->cursor_motion);
	server->cursor_motion_absolute.notify = cursor_motion_absolute;
	wl_signal_add(&server->cursor->events.motion_absolute, &server->cursor_motion_absolute);
	server->cursor_button.notify = cursor_button;
	wl_signal_add(&server->cursor->events.button, &server->cursor_button);
	server->cursor_axis.notify = cursor_axis;
	wl_signal_add(&server->cursor->events.axis, &server->cursor_axis);
	server->cursor_frame.notify = cursor_frame;
	wl_signal_add(&server->cursor->events.frame, &server->cursor_frame);
}
