/*
 * The panel. On d2s this is simpledrm (card0): one 1440x3040 XRGB8888 plane,
 * no vblank, no DPMS. wlroots renders with panfrost (Mesa picks it for card0
 * through GBM) into linear buffers that simpledrm copies to the framebuffer.
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <wlr/types/wlr_output.h>
#include <wlr/util/log.h>
#include "server.h"
#include "shell.h"

static void update_boxes(struct iol_output *out)
{
	wlr_output_layout_get_box(out->server->output_layout, out->wlr_output, &out->full);
	/* layers_arrange() narrows usable from here */
	out->usable = out->full;
}

void output_get_full(struct iol_server *server, struct wlr_box *box)
{
	if (server->output) *box = server->output->full;
	else *box = (struct wlr_box){0};
}

void output_get_usable(struct iol_server *server, struct wlr_box *box)
{
	if (server->output) *box = server->output->usable;
	else *box = (struct wlr_box){0};
}

static void output_frame(struct wl_listener *listener, void *data)
{
	struct iol_output *out = wl_container_of(listener, out, frame);
	struct timespec t0, now;

	/* Renders only if something is damaged, then commits to the panel
	 * (on simpledrm the commit copies the damage to the framebuffer). */
	clock_gettime(CLOCK_MONOTONIC, &t0);
	bool committed = wlr_scene_output_commit(out->scene_output, NULL);
	clock_gettime(CLOCK_MONOTONIC, &now);
	if (committed) {
		out->commit_at = now;
		double ms = (now.tv_sec - t0.tv_sec) * 1e3 + (now.tv_nsec - t0.tv_nsec) / 1e6;
		out->frames++;
		out->commit_ms_sum += ms;
		if (ms > out->commit_ms_max)
			out->commit_ms_max = ms;
	}
	wlr_scene_output_send_frame_done(out->scene_output, &now);

	if (out->server->debug_fps) {
		double dt = (now.tv_sec - out->fps_since.tv_sec) +
			    (now.tv_nsec - out->fps_since.tv_nsec) / 1e9;
		if (dt >= 5.0) {
			if (out->frames)
				wlr_log(WLR_INFO, "fps: %.1f committed frames/s, render+commit avg %.1f max %.1f ms, "
					"to panel avg %.1f max %.1f ms",
					out->frames / dt, out->commit_ms_sum / out->frames, out->commit_ms_max,
					out->presents ? out->present_ms_sum / out->presents : 0, out->present_ms_max);
			out->frames = out->presents = 0;
			out->commit_ms_sum = out->commit_ms_max = 0;
			out->present_ms_sum = out->present_ms_max = 0;
			out->fps_since = now;
		}
	}
}

/* The frame reached the panel (simpledrm: its copy finished). */
static void output_present(struct wl_listener *listener, void *data)
{
	struct iol_output *out = wl_container_of(listener, out, present);
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	double ms = (now.tv_sec - out->commit_at.tv_sec) * 1e3 +
		    (now.tv_nsec - out->commit_at.tv_nsec) / 1e6;
	out->presents++;
	out->present_ms_sum += ms;
	if (ms > out->present_ms_max)
		out->present_ms_max = ms;
}

static void output_request_state(struct wl_listener *listener, void *data)
{
	struct iol_output *out = wl_container_of(listener, out, request_state);
	const struct wlr_output_event_request_state *event = data;
	wlr_output_commit_state(out->wlr_output, event->state);
}

static void output_destroy(struct wl_listener *listener, void *data)
{
	struct iol_output *out = wl_container_of(listener, out, destroy);
	struct iol_server *server = out->server;

	wl_list_remove(&out->frame.link);
	wl_list_remove(&out->request_state.link);
	wl_list_remove(&out->present.link);
	wl_list_remove(&out->destroy.link);
	wl_list_remove(&out->link);
	if (server->output == out)
		server->output = wl_list_empty(&server->outputs) ? NULL :
			wl_container_of(server->outputs.next, server->output, link);
	free(out);
}

static void new_output(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, new_output);
	struct wlr_output *wlr_output = data;

	if (!wlr_output_init_render(wlr_output, server->allocator, server->renderer)) {
		wlr_log(WLR_ERROR, "output %s: cannot init rendering", wlr_output->name);
		return;
	}

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
	if (mode)
		wlr_output_state_set_mode(&state, mode);
	wlr_output_state_set_scale(&state, server->scale);
	if (!wlr_output_commit_state(wlr_output, &state))
		wlr_log(WLR_ERROR, "output %s: modeset failed", wlr_output->name);
	wlr_output_state_finish(&state);

	struct iol_output *out = calloc(1, sizeof(*out));
	out->server = server;
	out->wlr_output = wlr_output;
	clock_gettime(CLOCK_MONOTONIC, &out->fps_since);
	out->frame.notify = output_frame;
	wl_signal_add(&wlr_output->events.frame, &out->frame);
	out->request_state.notify = output_request_state;
	wl_signal_add(&wlr_output->events.request_state, &out->request_state);
	out->present.notify = output_present;
	wl_signal_add(&wlr_output->events.present, &out->present);
	out->destroy.notify = output_destroy;
	wl_signal_add(&wlr_output->events.destroy, &out->destroy);
	wl_list_insert(server->outputs.prev, &out->link);

	struct wlr_output_layout_output *lo =
		wlr_output_layout_add_auto(server->output_layout, wlr_output);
	out->scene_output = wlr_scene_output_create(server->scene, wlr_output);
	wlr_scene_output_layout_add_output(server->scene_layout, lo, out->scene_output);

	if (!server->output)
		server->output = out;
	update_boxes(out);
	wlr_log(WLR_INFO, "output %s: %dx%d px, scale %.2f -> %dx%d logical",
		wlr_output->name, wlr_output->width, wlr_output->height,
		wlr_output->scale, out->full.width, out->full.height);

	/* Touch was mapped before the output existed: map it now. */
	wlr_cursor_map_to_output(server->cursor, server->output->wlr_output);

	layers_arrange(server);		/* also reconfigures views + tells the shell */
}

void output_init(struct iol_server *server)
{
	wl_list_init(&server->outputs);
	server->new_output.notify = new_output;
	wl_signal_add(&server->backend->events.new_output, &server->new_output);
}
