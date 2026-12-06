/*
 * shell.c: the iolite shell. This is the file to make your own.
 *
 * What is here is a placeholder that exercises every hook once:
 *   - a background colour (the "home screen" for now)
 *   - a home indicator pill at the bottom that follows the finger
 *   - bottom-edge swipe up: short = previous app, long = home
 *   - tapping the empty home screen runs IOLITE_HOME_CMD (default: foot)
 * Keys all pass through to apps.
 *
 * Coordinates are logical pixels (panel 1440x3040 at scale 3 = 480x1013).
 * Things you can draw with directly: wlr_scene_rect (solid colour) and
 * wlr_scene_buffer (any pixels, e.g. rendered with cairo or stb_truetype into
 * a wlr_buffer). Bigger pieces of UI are often easier as separate
 * layer-shell clients; the core already places them (layer.c).
 */
#include <stdlib.h>
#include <linux/input-event-codes.h>
#include <wlr/util/log.h>
#include "shell.h"

#define EDGE		14	/* bottom gesture strip height, logical px */
#define SWITCH_DIST	60	/* swipe at least this far for "previous app" */
#define HOME_FRAC	0.30	/* swipe this fraction of the panel for "home" */
#define PILL_W		120
#define PILL_H		5

static const float c_background[4] = { 0x0c / 255.f, 0x0d / 255.f, 0x10 / 255.f, 1 };
static const float c_violet[4]     = { 0x7b / 255.f, 0x6c / 255.f, 0xf0 / 255.f, 1 };

struct iol_shell {
	struct iol_server *server;
	struct wlr_scene_rect *background;
	struct wlr_scene_rect *pill;
	bool home;			/* apps hidden, home screen showing */

	int32_t gesture_id;		/* touch id of the edge swipe, -1 if none */
	double start_y, y;

	int32_t tap_id;			/* touch id of a tap on the home screen */
};

static void place_pill(struct iol_shell *sh, double lift)
{
	struct wlr_box full;
	output_get_full(sh->server, &full);
	int x = full.x + (full.width - PILL_W) / 2;
	int y = full.y + full.height - 8 - PILL_H - (int)lift;
	wlr_scene_node_set_position(&sh->pill->node, x, y);
}

static void show_home(struct iol_shell *sh, bool home)
{
	struct iol_server *server = sh->server;
	sh->home = home;
	wlr_scene_node_set_enabled(&server->layers[IOL_LAYER_APPS]->node, !home);
	if (home) {
		focus_surface(server, NULL);
	} else {
		struct iol_view *top = view_top(server);
		if (top)
			view_focus(top);
	}
	wlr_log(WLR_INFO, "shell: %s", home ? "home" : "apps");
}

static void switch_to_previous_app(struct iol_shell *sh)
{
	struct iol_server *server = sh->server;
	if (wl_list_length(&server->views) < 2)
		return;
	/* views is most-recent first: the second entry is the previous app */
	struct iol_view *prev = wl_container_of(server->views.next->next, prev, link);
	view_focus(prev);
}

void shell_init(struct iol_server *server)
{
	struct iol_shell *sh = calloc(1, sizeof(*sh));
	sh->server = server;
	sh->gesture_id = -1;
	sh->tap_id = -1;
	server->shell = sh;

	sh->background = wlr_scene_rect_create(server->layers[IOL_LAYER_SHELL_BACK], 0, 0, c_background);
	sh->pill = wlr_scene_rect_create(server->layers[IOL_LAYER_SHELL_FRONT], PILL_W, PILL_H, c_violet);
}

void shell_destroy(struct iol_server *server)
{
	free(server->shell);
	server->shell = NULL;
}

void shell_output_changed(struct iol_server *server)
{
	struct iol_shell *sh = server->shell;
	struct wlr_box full;
	output_get_full(server, &full);
	wlr_scene_node_set_position(&sh->background->node, full.x, full.y);
	wlr_scene_rect_set_size(sh->background, full.width, full.height);
	place_pill(sh, 0);
}

void shell_view_mapped(struct iol_server *server, struct iol_view *view)
{
	if (server->shell->home)
		show_home(server->shell, false);	/* a new app comes to the front */
}

void shell_view_unmapped(struct iol_server *server, struct iol_view *view)
{
}

bool shell_key(struct iol_server *server, uint32_t keycode, xkb_keysym_t sym,
	       bool pressed, uint32_t time_msec)
{
	/* KEY_POWER, KEY_VOLUMEUP, KEY_VOLUMEDOWN: all go to the app for now. */
	return false;
}

bool shell_touch_down(struct iol_server *server, int32_t id, double lx, double ly,
		      uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;
	struct wlr_box full;
	output_get_full(server, &full);

	if (sh->gesture_id < 0 && ly >= full.y + full.height - EDGE) {
		sh->gesture_id = id;
		sh->start_y = sh->y = ly;
		return true;
	}
	if (sh->home && sh->tap_id < 0) {
		sh->tap_id = id;
		return true;
	}
	return false;
}

void shell_touch_motion(struct iol_server *server, int32_t id, double lx, double ly,
			uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;
	if (id != sh->gesture_id)
		return;
	sh->y = ly;
	double lift = sh->start_y - ly;
	place_pill(sh, lift > 0 ? lift * 0.5 : 0);	/* the pill follows, damped */
}

void shell_touch_up(struct iol_server *server, int32_t id, uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;
	struct wlr_box full;
	output_get_full(server, &full);

	if (id == sh->gesture_id) {
		double dist = sh->start_y - sh->y;
		sh->gesture_id = -1;
		place_pill(sh, 0);
		if (dist >= full.height * HOME_FRAC)
			show_home(sh, !sh->home);
		else if (dist >= SWITCH_DIST && !sh->home)
			switch_to_previous_app(sh);
		return;
	}
	if (id == sh->tap_id) {
		sh->tap_id = -1;
		const char *cmd = getenv("IOLITE_HOME_CMD");
		spawn(cmd && *cmd ? cmd : "foot");
	}
}

void shell_touch_cancel(struct iol_server *server, int32_t id)
{
	struct iol_shell *sh = server->shell;
	if (id == sh->gesture_id) {
		sh->gesture_id = -1;
		place_pill(sh, 0);
	}
	if (id == sh->tap_id)
		sh->tap_id = -1;
}
