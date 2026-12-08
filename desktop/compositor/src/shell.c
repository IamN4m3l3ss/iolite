/*
 * shell.c: the iolite shell. This is the file to make your own.
 *
 * Today it is a placeholder that exercises every hook. The bottom gesture
 * bar works like a phone's:
 *   - quick flick up from the bar        -> home
 *   - longer / slower swipe up           -> running apps
 *   - swipe sideways along the bar       -> previous / older app
 *   - tap the bar                        -> toggle the on-screen keyboard
 * The bar lifts a little (vertically only) while a swipe is in progress and
 * turns light once a swipe is far enough to open running apps.
 *
 * The status bar, quick settings, home, the app drawer and running apps are
 * iolite-shell (Quickshell, layer-shell clients); home sits under the apps
 * and this file hides the apps to reveal it, then tells it which view to
 * show with one line on $XDG_RUNTIME_DIR/iolite-shell.sock ("home",
 * "recents").
 *
 * Coordinates are logical pixels (panel 1440x3040 at scale 3 = 480x1013).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/input-event-codes.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wlr/util/log.h>
#include "shell.h"

#define BAR_W		120	/* the visible pill */
#define BAR_H		5
#define BAR_BOTTOM	8	/* gap below the pill */
#define HIT_PAD_X	40	/* touch target around the pill, logical px */
#define HIT_H		28	/* touch target height from the bottom edge */
#define HOME_DIST	40	/* swipe up at least this far for home */
#define RECENTS_DIST	170	/* ...this far, and slowly, for running apps */
#define FLICK_SPEED	0.6	/* logical px/ms: faster than this is a flick */
#define SIDE_DIST	50	/* sideways at least this far to switch apps */
#define TAP_SLOP	8
#define TAP_MS		300
#define LIFT_MAX	12	/* the pill lifts at most this much */
#define KEYBOARD	"wvkbd-mobintl"
#define SHELL_APP	"iolite-shell"

static const float c_background[4] = { 0x0c / 255.f, 0x0d / 255.f, 0x10 / 255.f, 1 };
static const float c_violet[4]     = { 0x7b / 255.f, 0x6c / 255.f, 0xf0 / 255.f, 1 };
static const float c_light[4]      = { 0xe9 / 255.f, 0xe6 / 255.f, 0xdf / 255.f, 1 };

#define NSAMPLES 8

struct iol_shell {
	struct iol_server *server;
	struct wlr_scene_rect *background;
	struct wlr_scene_rect *pill;
	bool home;			/* apps hidden, the shell home showing */

	int32_t gesture_id;		/* touch id of the bar swipe, -1 if none */
	double start_x, start_y, x, y;
	uint32_t start_ms;
	struct { double y; uint32_t ms; } samples[NSAMPLES];	/* for the release speed */
	int nsamples;

	struct wl_event_source *power_hold;	/* fires when the power key is held */
	bool power_down;
};

#define POWER_HOLD_MS	450
#define POWER_MENU	"iolite-power"

/* Resistance: follows 1:1 at first, then flattens out toward max. */
static double rubber(double d, double max)
{
	return d <= 0 ? 0 : max * d / (d + max);
}

static void place_pill(struct iol_shell *sh, double lift)
{
	struct wlr_box full;
	output_get_full(sh->server, &full);
	int x = full.x + (full.width - BAR_W) / 2;
	int y = full.y + full.height - BAR_BOTTOM - BAR_H - (int)lift;
	wlr_scene_node_set_position(&sh->pill->node, x, y);
}

/* One line to a resident Quickshell client's socket. 0 if sent. */
static int send_line(const char *sock, const char *line)
{
	const char *dir = getenv("XDG_RUNTIME_DIR");
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	if (!dir || snprintf(sa.sun_path, sizeof(sa.sun_path), "%s/%s", dir, sock) >= (int)sizeof(sa.sun_path))
		return -1;
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0)
		return -1;
	size_t n = strlen(line);
	int ok = connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0 &&
		 send(fd, line, n, MSG_NOSIGNAL) == (ssize_t)n;
	close(fd);
	return ok ? 0 : -1;
}

static void tell_home(const char *view)
{
	char line[32];
	snprintf(line, sizeof(line), "%s\n", view);
	if (send_line("iolite-shell.sock", line) < 0) {
		wlr_log(WLR_INFO, "shell not running, starting it");
		spawn("exec " SHELL_APP);
	}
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
}

static void go_home(struct iol_shell *sh)
{
	show_home(sh, true);
	tell_home("home");
}

static void go_recents(struct iol_shell *sh)
{
	show_home(sh, true);
	tell_home("recents");
}

/* back: the previous app (second most recent); forward: the oldest one.
 * Repeating either walks through all apps. From home, shows the top app. */
static void switch_app(struct iol_shell *sh, bool back)
{
	struct iol_server *server = sh->server;
	if (wl_list_empty(&server->views))
		return;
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

/* Finger speed upward over the last ~80 ms, logical px per ms. */
static double release_speed(struct iol_shell *sh)
{
	if (sh->nsamples < 2)
		return 0;
	int last = (sh->nsamples - 1) % NSAMPLES;
	int first = last;
	for (int i = 1; i < sh->nsamples && i < NSAMPLES; i++) {
		int k = (last - i + NSAMPLES) % NSAMPLES;
		if (sh->samples[last].ms - sh->samples[k].ms > 80)
			break;
		first = k;
	}
	uint32_t dt = sh->samples[last].ms - sh->samples[first].ms;
	return dt ? (sh->samples[first].y - sh->samples[last].y) / dt : 0;
}

static void add_sample(struct iol_shell *sh, double y, uint32_t ms)
{
	sh->samples[sh->nsamples % NSAMPLES].y = y;
	sh->samples[sh->nsamples % NSAMPLES].ms = ms;
	sh->nsamples++;
}

/* Ask the resident power menu to open. 0 if sent. */
static int power_menu_open(void)
{
	return send_line("iolite-power.sock", "open\n");
}

static int power_held(void *data)
{
	struct iol_shell *sh = data;
	if (!sh->power_down)
		return 0;
	if (power_menu_open() < 0) {
		wlr_log(WLR_INFO, "power menu not running, starting it");
		spawn("exec " POWER_MENU);	/* starts it already open */
	}
	return 0;
}

/* ---- hooks ---- */

void shell_init(struct iol_server *server)
{
	struct iol_shell *sh = calloc(1, sizeof(*sh));
	sh->server = server;
	sh->gesture_id = -1;
	server->shell = sh;
	sh->power_hold = wl_event_loop_add_timer(wl_display_get_event_loop(server->display),
						 power_held, sh);

	sh->background = wlr_scene_rect_create(server->layers[IOL_LAYER_SHELL_BACK], 0, 0, c_background);
	sh->pill = wlr_scene_rect_create(server->layers[IOL_LAYER_SHELL_FRONT], BAR_W, BAR_H, c_violet);
	show_home(sh, true);		/* start on the home screen */
}

void shell_ready(struct iol_server *server)
{
	/* WAYLAND_DISPLAY is set now: start the shell's own clients. */
	spawn("exec " SHELL_APP);
	spawn("exec " KEYBOARD " --hidden");
	spawn("exec " POWER_MENU " --daemon");	/* resident, so holding power opens it at once */
}

int shell_reserved_top(struct iol_server *server)
{
	return (int)ceilf(server->safe_top / server->scale);
}

int shell_reserved_bottom(struct iol_server *server)
{
	return BAR_BOTTOM * 2 + BAR_H;	/* the pill with even space around it */
}

void shell_destroy(struct iol_server *server)
{
	wl_event_source_remove(server->shell->power_hold);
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
	if (wl_list_empty(&server->views) && !server->shell->home)
		go_home(server->shell);			/* last app closed */
}

void shell_activate_view(struct iol_server *server, struct iol_view *view)
{
	/* An app picked in running apps (or asking for attention). */
	if (server->shell->home)
		show_home(server->shell, false);
	view_focus(view);
}

bool shell_key(struct iol_server *server, uint32_t keycode, xkb_keysym_t sym,
	       bool pressed, uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;

	/* Power: hold for the power menu. A short press does nothing yet (later:
	 * screen off). Apps never see it. Volume keys still go to the app. */
	if (keycode == KEY_POWER) {
		if (pressed && !sh->power_down)
			wl_event_source_timer_update(sh->power_hold, POWER_HOLD_MS);
		else if (!pressed)
			wl_event_source_timer_update(sh->power_hold, 0);
		sh->power_down = pressed;
		return true;
	}
	return false;
}

bool shell_touch_down(struct iol_server *server, int32_t id, double lx, double ly,
		      uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;
	struct wlr_box full;
	output_get_full(server, &full);
	double cx = full.x + full.width / 2.0;

	if (sh->gesture_id >= 0 || ly < full.y + full.height - HIT_H ||
	    lx < cx - BAR_W / 2.0 - HIT_PAD_X || lx > cx + BAR_W / 2.0 + HIT_PAD_X)
		return false;
	sh->gesture_id = id;
	sh->start_x = sh->x = lx;
	sh->start_y = sh->y = ly;
	sh->start_ms = time_msec;
	sh->nsamples = 0;
	add_sample(sh, ly, time_msec);
	return true;
}

void shell_touch_motion(struct iol_server *server, int32_t id, double lx, double ly,
			uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;
	if (id != sh->gesture_id)
		return;
	sh->x = lx;
	sh->y = ly;
	add_sample(sh, ly, time_msec);
	double up = sh->start_y - ly;
	place_pill(sh, rubber(up, LIFT_MAX));
	/* light pill = "let go here for running apps" (if you are not flicking) */
	wlr_scene_rect_set_color(sh->pill, up >= RECENTS_DIST ? c_light : c_violet);
}

void shell_touch_up(struct iol_server *server, int32_t id, uint32_t time_msec)
{
	struct iol_shell *sh = server->shell;
	if (id != sh->gesture_id)
		return;

	double up = sh->start_y - sh->y, side = sh->x - sh->start_x;
	double aside = side < 0 ? -side : side;
	double speed = release_speed(sh);
	sh->gesture_id = -1;
	place_pill(sh, 0);
	wlr_scene_rect_set_color(sh->pill, c_violet);

	if (up >= HOME_DIST && up > aside) {
		if (up >= RECENTS_DIST && speed < FLICK_SPEED)
			go_recents(sh);
		else
			go_home(sh);
	} else if (aside >= SIDE_DIST && aside > up) {
		switch_app(sh, side > 0);	/* rightward = back */
	} else if (up < TAP_SLOP && aside < TAP_SLOP && time_msec - sh->start_ms < TAP_MS) {
		toggle_keyboard();
	}
}

void shell_touch_cancel(struct iol_server *server, int32_t id)
{
	struct iol_shell *sh = server->shell;
	if (id == sh->gesture_id) {
		sh->gesture_id = -1;
		place_pill(sh, 0);
		wlr_scene_rect_set_color(sh->pill, c_violet);
	}
}
