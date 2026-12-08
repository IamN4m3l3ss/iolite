/*
 * iolite-wm: a small wlroots compositor for the Galaxy Note10+ (d2s).
 *
 * The compositor core (main.c, output.c, view.c, layer.c, input.c) is
 * plumbing: it shows apps full screen, routes touch and keys, and hosts
 * layer-shell clients. Everything the user sees and does that is not an app
 * lives in shell.c (see shell.h): gestures, home, switching, the look.
 */
#ifndef IOLITE_SERVER_H
#define IOLITE_SERVER_H

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <scenefx/render/fx_renderer/fx_renderer.h>
#include <scenefx/types/wlr_scene.h>	/* scenefx: wlr_scene plus blur, shadows, corners */
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/box.h>
#include <xkbcommon/xkbcommon.h>

/* Scene stacking, bottom to top. Apps sit between the layer-shell layers. */
enum iol_layer {
	IOL_LAYER_BACKGROUND,	/* layer-shell background */
	IOL_LAYER_SHELL_BACK,	/* shell.c: wallpaper, home screen */
	IOL_LAYER_BOTTOM,	/* layer-shell bottom */
	IOL_LAYER_APPS,		/* xdg toplevels */
	IOL_LAYER_TOP,		/* layer-shell top (status bar, keyboard) */
	IOL_LAYER_OVERLAY,	/* layer-shell overlay */
	IOL_LAYER_SHELL_FRONT,	/* shell.c: gesture feedback, switcher */
	IOL_LAYER_COUNT
};

#define IOL_MAX_TOUCH 10

struct iol_shell;

struct iol_server {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_session *session;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;

	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_output_layout *output_layout;
	struct wlr_scene_tree *layers[IOL_LAYER_COUNT];

	float scale;			/* output scale, -S or IOLITE_SCALE */
	int safe_top;			/* panel px kept free at the top, IOLITE_SAFE_TOP */
	bool debug_fps;			/* IOLITE_DEBUG_FPS=1 */

	struct wl_list outputs;		/* iol_output.link */
	struct iol_output *output;	/* the panel: the phone has one */
	struct wl_listener new_output;

	struct wlr_xdg_shell *xdg_shell;
	struct wl_listener new_xdg_toplevel;
	struct wl_listener new_xdg_popup;
	struct wl_list views;		/* iol_view.link, most recently focused first */

	struct wlr_layer_shell_v1 *layer_shell;
	struct wl_listener new_layer_surface;
	struct wl_list layer_surfaces;	/* iol_layer_surface.link */

	struct wlr_foreign_toplevel_manager_v1 *ftl_mgr;	/* app list for the shell (running apps) */
	struct wl_listener new_decoration;	/* xdg-decoration: always server side */
	struct wl_listener new_virtual_keyboard;	/* on-screen keyboards */

	struct wlr_xdg_activation_v1 *activation;
	struct wl_listener request_activate;

	struct wlr_seat *seat;
	struct wlr_cursor *cursor;	/* maps touch (and any pointer) to layout */
	struct wl_list keyboards;	/* iol_keyboard.link */
	bool has_touch, has_pointer;
	struct wl_listener new_input;
	struct wl_listener request_set_selection;
	struct wl_listener request_set_primary_selection;
	struct wl_listener touch_down, touch_up, touch_motion, touch_cancel, touch_frame;
	struct wl_listener cursor_motion, cursor_motion_absolute, cursor_button,
		cursor_axis, cursor_frame;

	/* Per touch point: owned by the shell (gesture) or forwarded to a
	 * client surface whose layout origin is ox, oy. */
	struct {
		bool active, shell;
		double ox, oy;
	} touch[IOL_MAX_TOUCH];

	struct iol_shell *shell;
};

struct iol_output {
	struct wl_list link;
	struct iol_server *server;
	struct wlr_output *wlr_output;
	struct wlr_scene_output *scene_output;
	struct wlr_box full;		/* layout coords, logical pixels */
	struct wlr_box usable;		/* full minus layer-shell exclusive zones */
	struct wl_listener frame, request_state, destroy, present;
	struct timespec commit_at;	/* for the commit-to-present time */
	double present_ms_sum, present_ms_max;
	uint32_t presents;
	uint32_t frames;		/* for IOLITE_DEBUG_FPS */
	double commit_ms_sum, commit_ms_max;
	struct timespec fps_since;
};

struct iol_view {
	struct wl_list link;		/* iol_server.views, only while mapped */
	struct iol_server *server;
	struct wlr_xdg_toplevel *xdg;
	struct wlr_scene_tree *tree;
	bool mapped, fullscreen;
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wlr_foreign_toplevel_handle_v1 *ftl;	/* while mapped */
	struct wl_listener ftl_activate, ftl_close;
	struct wl_listener map, unmap, commit, destroy;
	struct wl_listener request_fullscreen, request_maximize, request_minimize;
	struct wl_listener set_title, set_app_id;
};

struct iol_layer_surface {
	struct wl_list link;
	struct iol_server *server;
	struct wlr_layer_surface_v1 *layer;
	struct wlr_scene_layer_surface_v1 *scene;
	bool mapped;
	struct wl_listener map, unmap, commit, destroy, new_popup;
};

struct iol_keyboard {
	struct wl_list link;
	struct iol_server *server;
	struct wlr_keyboard *wlr_keyboard;
	bool is_virtual;		/* an on-screen keyboard client's */
	struct wl_listener modifiers, key, destroy;
};

/* output.c */
void output_init(struct iol_server *server);
void output_get_full(struct iol_server *server, struct wlr_box *box);
void output_get_usable(struct iol_server *server, struct wlr_box *box);

/* view.c */
void view_init(struct iol_server *server);
void view_focus(struct iol_view *view);
void view_configure(struct iol_view *view);
void views_reconfigure(struct iol_server *server);
struct iol_view *view_top(struct iol_server *server);
struct iol_view *view_from_node(struct wlr_scene_node *node);
void view_close(struct iol_view *view);
void popup_create(struct iol_server *server, struct wlr_xdg_popup *xdg_popup,
	struct wlr_scene_tree *parent);

/* layer.c */
void layer_init(struct iol_server *server);

/* effects.c: ext-background-effect-v1 (blur behind client surfaces) */
void effects_init(struct iol_server *server);
void layers_arrange(struct iol_server *server);

/* input.c */
void input_init(struct iol_server *server);
void focus_surface(struct iol_server *server, struct wlr_surface *surface);
struct wlr_surface *surface_at(struct iol_server *server, double lx, double ly,
	double *sx, double *sy, struct wlr_scene_node **node_out);

/* main.c */
void spawn(const char *cmd);

#endif
