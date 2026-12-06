/*
 * shell.c: the iolite shell. This is the file to make your own.
 *
 * What is here is a placeholder that exercises every hook once. The bottom
 * bar works like a phone's gesture bar:
 *   - swipe up from the bar          -> home (apps hidden)
 *   - swipe sideways along the bar   -> previous / older app (also leaves home)
 *   - tap the bar                    -> toggle the on-screen keyboard (wvkbd)
 *   - tap the empty home screen      -> run IOLITE_HOME_CMD (default: foot)
 * The bar lifts and slides a little with the finger, with resistance.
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

#define EDGE		20	/* bottom gesture strip height, logical px */
#define HOME_DIST	50	/* swipe up at least this far for home */
#define SIDE_DIST	50	/* swipe sideways at least this far to switch apps */
#define TAP_SLOP	8	/* a tap moves less than this */
#define TAP_MS		300	/* and is shorter than this */
#define LIFT_MAX	14	/* how far the bar follows the finger, logical px */
#define SLIDE_MAX	30
#define PILL_W		120
#define PILL_H		5
#define KEYBOARD	"wvkbd-mobintl"

static const float c_background[4] = { 0x0c / 255.f, 0x0d / 255.f, 0x10 / 255.f, 1 };
static const float c_violet[4]     = { 0x7b / 255.f, 0x6c / 255.f, 0xf0 / 255.f, 1 };

struct iol_shell {
	struct iol_server *server;
	struct wlr_scene_rect *background;
	struct wlr_scene_rect *pill;
	bool home;			/* apps hidden, home screen showing */

	int32_t gesture_id;		/* touch id of the edge swipe, -1 if none */
	double start_x, start_y, x, y;
	uint32_t start_ms;

	int32_t tap_id;			/* touch id of a tap on the home screen */
};

/* Resistance: follows 1:1 at first, then flattens out toward max. */
static double rubber(double d, double max)
{
	double s = d < 0 ? -1 : 1;
	d = d < 0 ? -d : d;
	return s * max * d / (d + max);
}

static void place_pill(struct iol_shell *sh, double lift, double slide)
{
	struct wlr_box full;
	output_get_full(sh->server, &full);
	int x = full.x + (full.width - PILL_W) / 2 + (int)slide;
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

/* back: the previous app (second most recent); forward: the oldest one.
 * Repeating either walks through all apps. From home, shows the top app. */
static void switch_app(struct iol_shell *sh, bool back)
{
	struct iol_server *server = sh->server;
	if (sh->home) {
		show_home(sh, false);
		return;
	}
	if (wl_list_length(&server->views) < 2)
		return;
	struct wl_list *l = back ? server->views.next->next : server->views.prev;
	struct iol_view *view = wl_container_of(l, view, link);
	view_focus(view);
}

static void toggle_keyboard(void)
{
	/* SIGRTMIN toggles wvkbd; if it is not running, start it (visible). */
	spawn("pkill -RTMIN -x " KEYBOARD " || exec " KEYBOARD);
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
	place_pill(sh, 0, 0);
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
		sh->start_x = sh->x = lx;
		sh->start_y = sh->y = ly;
		sh->start_ms = time_msec;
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
	sh->x = lx;
	sh->y = ly;
	double up = sh->start_y - ly;
	place_pill(sh, up > 0 ? rubber(up, LIFT_MAX) : 0, rubber(lx - sh->start_x, SLIDE_MAX));
}

void shell_touch_up(struct iol_server *server, int32_t id, uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;

	if (id == sh->gesture_id) {
		double up = sh->start_y - sh->y, side = sh->x - sh->start_x;
		double aside = side < 0 ? -side : side;
		sh->gesture_id = -1;
		place_pill(sh, 0, 0);
		if (up >= HOME_DIST && up > aside) {
			if (!sh->home)
				show_home(sh, true);
		} else if (aside >= SIDE_DIST && aside > up) {
			switch_app(sh, side > 0);	/* rightward = back */
		} else if (up < TAP_SLOP && aside < TAP_SLOP &&
			   time_msec - sh->start_ms < TAP_MS) {
			toggle_keyboard();
		}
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
		place_pill(sh, 0, 0);
	}
	if (id == sh->tap_id)
		sh->tap_id = -1;
}
