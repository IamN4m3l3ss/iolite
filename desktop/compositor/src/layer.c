/*
 * wlr-layer-shell: panels, docks, wallpapers and on-screen keyboards that
 * are separate client programs. A surface with an exclusive zone (say a
 * status bar anchored to the top) shrinks the usable area apps get.
 */
#include <stdlib.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/util/log.h>
#include "server.h"
#include "shell.h"

static enum iol_layer scene_layer(enum zwlr_layer_shell_v1_layer l)
{
	switch (l) {
	case ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND: return IOL_LAYER_BACKGROUND;
	case ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM: return IOL_LAYER_BOTTOM;
	case ZWLR_LAYER_SHELL_V1_LAYER_TOP: return IOL_LAYER_TOP;
	default: return IOL_LAYER_OVERLAY;
	}
}

/* Lay out all layer surfaces, then refit apps into what is left. */
void layers_arrange(struct iol_server *server)
{
	if (!server->output)
		return;
	struct iol_output *out = server->output;
	struct wlr_box full = out->full, usable = out->full;
	usable.height -= shell_reserved_bottom(server);
	struct iol_layer_surface *ls;

	/* Surfaces that reserve space go first, so the others see the rest.
	 * A top bar's exclusive zone and the safe area overlap: apps start
	 * below whichever reaches further down. */
	for (int pass = 0; pass < 2; pass++) {
		if (pass == 1) {
			int top = full.y + shell_reserved_top(server);
			if (usable.y < top) {
				usable.height -= top - usable.y;
				usable.y = top;
			}
		}
		wl_list_for_each(ls, &server->layer_surfaces, link) {
			struct wlr_layer_surface_v1 *l = ls->layer;
			if (!l->initialized)
				continue;
			bool exclusive = l->current.exclusive_zone > 0;
			if (exclusive != (pass == 0))
				continue;
			wlr_scene_layer_surface_v1_configure(ls->scene, &full, &usable);
		}
	}

	bool changed = !wlr_box_equal(&usable, &out->usable);
	out->usable = usable;
	if (changed)
		views_reconfigure(server);
	shell_output_changed(server);
}

static void layer_map(struct wl_listener *listener, void *data)
{
	struct iol_layer_surface *ls = wl_container_of(listener, ls, map);
	ls->mapped = true;
	layers_arrange(ls->server);
	/* A keyboard-interactive panel above the apps gets key focus. */
	if (ls->layer->current.keyboard_interactive != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE &&
	    ls->layer->current.layer >= ZWLR_LAYER_SHELL_V1_LAYER_TOP)
		focus_surface(ls->server, ls->layer->surface);
}

static void layer_unmap(struct wl_listener *listener, void *data)
{
	struct iol_layer_surface *ls = wl_container_of(listener, ls, unmap);
	struct iol_server *server = ls->server;
	ls->mapped = false;
	layers_arrange(server);
	if (server->seat->keyboard_state.focused_surface == ls->layer->surface) {
		struct iol_view *top = view_top(server);
		if (top)
			view_focus(top);
		else
			focus_surface(server, NULL);
	}
}

static void layer_commit(struct wl_listener *listener, void *data)
{
	struct iol_layer_surface *ls = wl_container_of(listener, ls, commit);
	struct wlr_layer_surface_v1 *l = ls->layer;

	if (l->current.committed & WLR_LAYER_SURFACE_V1_STATE_LAYER)
		wlr_scene_node_reparent(&ls->scene->tree->node,
			ls->server->layers[scene_layer(l->current.layer)]);
	/* Initial commit needs a configure; later state changes need a relayout. */
	if (l->initial_commit || l->current.committed)
		layers_arrange(ls->server);
}

static void layer_new_popup(struct wl_listener *listener, void *data)
{
	struct iol_layer_surface *ls = wl_container_of(listener, ls, new_popup);
	popup_create(ls->server, data, ls->scene->tree);
}

static void layer_destroy(struct wl_listener *listener, void *data)
{
	struct iol_layer_surface *ls = wl_container_of(listener, ls, destroy);
	struct iol_server *server = ls->server;
	wl_list_remove(&ls->link);
	wl_list_remove(&ls->map.link);
	wl_list_remove(&ls->unmap.link);
	wl_list_remove(&ls->commit.link);
	wl_list_remove(&ls->destroy.link);
	wl_list_remove(&ls->new_popup.link);
	free(ls);
	layers_arrange(server);
}

static void new_layer_surface(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, new_layer_surface);
	struct wlr_layer_surface_v1 *l = data;

	if (!server->output) {
		wlr_layer_surface_v1_destroy(l);
		return;
	}
	if (!l->output)
		l->output = server->output->wlr_output;

	struct iol_layer_surface *ls = calloc(1, sizeof(*ls));
	ls->server = server;
	ls->layer = l;
	ls->scene = wlr_scene_layer_surface_v1_create(
		server->layers[scene_layer(l->pending.layer)], l);
	l->data = ls;
	wlr_log(WLR_INFO, "layer surface: %s", l->namespace ? l->namespace : "?");

	ls->map.notify = layer_map;
	wl_signal_add(&l->surface->events.map, &ls->map);
	ls->unmap.notify = layer_unmap;
	wl_signal_add(&l->surface->events.unmap, &ls->unmap);
	ls->commit.notify = layer_commit;
	wl_signal_add(&l->surface->events.commit, &ls->commit);
	ls->destroy.notify = layer_destroy;
	wl_signal_add(&l->events.destroy, &ls->destroy);
	ls->new_popup.notify = layer_new_popup;
	wl_signal_add(&l->events.new_popup, &ls->new_popup);
	wl_list_insert(server->layer_surfaces.prev, &ls->link);
}

void layer_init(struct iol_server *server)
{
	wl_list_init(&server->layer_surfaces);
	server->layer_shell = wlr_layer_shell_v1_create(server->display, 4);
	server->new_layer_surface.notify = new_layer_surface;
	wl_signal_add(&server->layer_shell->events.new_surface, &server->new_layer_surface);
}
