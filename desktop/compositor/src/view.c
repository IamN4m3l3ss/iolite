/*
 * App windows (xdg toplevels) and their popups.
 *
 * Phone policy: every app fills the usable area (the panel minus exclusive
 * layer-shell zones such as a status bar), or the whole panel when it asks
 * for fullscreen. One app is on top and focused; the rest wait behind it.
 */
#include <stdlib.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/edges.h>
#include <wlr/util/log.h>
#include "server.h"
#include "shell.h"

struct iol_popup {
	struct iol_server *server;
	struct wlr_xdg_popup *xdg_popup;
	struct wl_listener commit, destroy;
};

struct iol_view *view_top(struct iol_server *server)
{
	if (wl_list_empty(&server->views))
		return NULL;
	struct iol_view *view = wl_container_of(server->views.next, view, link);
	return view;
}

/* The view a scene node (any surface, subsurface or popup of it) belongs to. */
struct iol_view *view_from_node(struct wlr_scene_node *node)
{
	struct wlr_scene_tree *tree = node ? node->parent : NULL;
	if (node && node->type == WLR_SCENE_NODE_TREE)
		tree = wlr_scene_tree_from_node(node);
	while (tree && !tree->node.data)
		tree = tree->node.parent;
	return tree ? tree->node.data : NULL;
}

void view_configure(struct iol_view *view)
{
	struct wlr_box box;
	if (view->fullscreen)
		output_get_full(view->server, &box);
	else
		output_get_usable(view->server, &box);
	if (box.width <= 0 || box.height <= 0)
		return;		/* no output yet: configured again when it appears */

	wlr_scene_node_set_position(&view->tree->node, box.x, box.y);
	wlr_xdg_toplevel_set_size(view->xdg, box.width, box.height);
	wlr_xdg_toplevel_set_fullscreen(view->xdg, view->fullscreen);
	wlr_xdg_toplevel_set_maximized(view->xdg, !view->fullscreen);
	wlr_xdg_toplevel_set_tiled(view->xdg, WLR_EDGE_TOP | WLR_EDGE_BOTTOM |
					      WLR_EDGE_LEFT | WLR_EDGE_RIGHT);
}

void views_reconfigure(struct iol_server *server)
{
	struct iol_view *view;
	wl_list_for_each(view, &server->views, link)
		view_configure(view);
}

void view_focus(struct iol_view *view)
{
	if (!view || !view->mapped)
		return;
	struct iol_server *server = view->server;
	struct iol_view *prev = view_top(server);
	if (prev && prev != view) {
		wlr_xdg_toplevel_set_activated(prev->xdg, false);
		if (prev->ftl)
			wlr_foreign_toplevel_handle_v1_set_activated(prev->ftl, false);
	}
	if (view->ftl)
		wlr_foreign_toplevel_handle_v1_set_activated(view->ftl, true);

	wlr_scene_node_raise_to_top(&view->tree->node);
	wl_list_remove(&view->link);
	wl_list_insert(&server->views, &view->link);
	wlr_xdg_toplevel_set_activated(view->xdg, true);
	focus_surface(server, view->xdg->base->surface);
}

void view_close(struct iol_view *view)
{
	if (view)
		wlr_xdg_toplevel_send_close(view->xdg);
}

static void ftl_activate(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, ftl_activate);
	shell_activate_view(view->server, view);
}

static void ftl_close(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, ftl_close);
	view_close(view);
}

static void ftl_create(struct iol_view *view)
{
	view->ftl = wlr_foreign_toplevel_handle_v1_create(view->server->ftl_mgr);
	if (!view->ftl)
		return;
	if (view->xdg->title)
		wlr_foreign_toplevel_handle_v1_set_title(view->ftl, view->xdg->title);
	if (view->xdg->app_id)
		wlr_foreign_toplevel_handle_v1_set_app_id(view->ftl, view->xdg->app_id);
	view->ftl_activate.notify = ftl_activate;
	wl_signal_add(&view->ftl->events.request_activate, &view->ftl_activate);
	view->ftl_close.notify = ftl_close;
	wl_signal_add(&view->ftl->events.request_close, &view->ftl_close);
}

static void ftl_destroy(struct iol_view *view)
{
	if (!view->ftl)
		return;
	wl_list_remove(&view->ftl_activate.link);
	wl_list_remove(&view->ftl_close.link);
	wlr_foreign_toplevel_handle_v1_destroy(view->ftl);
	view->ftl = NULL;
}

static void view_map(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, map);
	view->mapped = true;
	ftl_create(view);
	wl_list_insert(&view->server->views, &view->link);
	wlr_log(WLR_INFO, "app mapped: %s (%s)",
		view->xdg->app_id ? view->xdg->app_id : "?",
		view->xdg->title ? view->xdg->title : "");
	view_focus(view);
	shell_view_mapped(view->server, view);
}

static void view_unmap(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, unmap);
	struct iol_server *server = view->server;
	bool was_top = view_top(server) == view;

	view->mapped = false;
	ftl_destroy(view);
	wl_list_remove(&view->link);
	shell_view_unmapped(server, view);
	if (was_top) {
		struct iol_view *next = view_top(server);
		if (next)
			view_focus(next);
		else
			focus_surface(server, NULL);
	}
}

static void view_commit(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, commit);
	/* The first commit needs a configure before the app can map. */
	if (view->xdg->base->initial_commit) {
		view->fullscreen = view->xdg->requested.fullscreen;
		if (view->decoration)
			wlr_xdg_toplevel_decoration_v1_set_mode(view->decoration,
				WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
		view_configure(view);
	}
}

static void view_request_fullscreen(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, request_fullscreen);
	view->fullscreen = view->xdg->requested.fullscreen;
	if (view->xdg->base->initialized)
		view_configure(view);
}

/* Maximize/minimize mean nothing here, but xdg-shell wants a reply. */
static void view_request_noop(struct wl_listener *listener, void *data)
{
	struct wlr_xdg_toplevel *xdg = data;
	if (xdg && xdg->base->initialized)
		wlr_xdg_surface_schedule_configure(xdg->base);
}

static void view_request_maximize(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, request_maximize);
	view_request_noop(listener, view->xdg);
}

static void view_request_minimize(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, request_minimize);
	view_request_noop(listener, view->xdg);
}

static void view_set_title(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, set_title);
	if (view->ftl && view->xdg->title)
		wlr_foreign_toplevel_handle_v1_set_title(view->ftl, view->xdg->title);
}

static void view_set_app_id(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, set_app_id);
	if (view->ftl && view->xdg->app_id)
		wlr_foreign_toplevel_handle_v1_set_app_id(view->ftl, view->xdg->app_id);
}

static void view_destroy(struct wl_listener *listener, void *data)
{
	struct iol_view *view = wl_container_of(listener, view, destroy);
	wl_list_remove(&view->map.link);
	wl_list_remove(&view->unmap.link);
	wl_list_remove(&view->commit.link);
	wl_list_remove(&view->destroy.link);
	wl_list_remove(&view->request_fullscreen.link);
	wl_list_remove(&view->request_maximize.link);
	wl_list_remove(&view->request_minimize.link);
	wl_list_remove(&view->set_title.link);
	wl_list_remove(&view->set_app_id.link);
	free(view);
}

static void new_xdg_toplevel(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, new_xdg_toplevel);
	struct wlr_xdg_toplevel *xdg = data;

	struct iol_view *view = calloc(1, sizeof(*view));
	view->server = server;
	view->xdg = xdg;
	view->tree = wlr_scene_xdg_surface_create(server->layers[IOL_LAYER_APPS], xdg->base);
	view->tree->node.data = view;		/* view_from_node() looks for this */
	xdg->base->data = view->tree;		/* popups parent themselves here */

	view->map.notify = view_map;
	wl_signal_add(&xdg->base->surface->events.map, &view->map);
	view->unmap.notify = view_unmap;
	wl_signal_add(&xdg->base->surface->events.unmap, &view->unmap);
	view->commit.notify = view_commit;
	wl_signal_add(&xdg->base->surface->events.commit, &view->commit);
	view->destroy.notify = view_destroy;
	wl_signal_add(&xdg->events.destroy, &view->destroy);
	view->request_fullscreen.notify = view_request_fullscreen;
	wl_signal_add(&xdg->events.request_fullscreen, &view->request_fullscreen);
	view->request_maximize.notify = view_request_maximize;
	wl_signal_add(&xdg->events.request_maximize, &view->request_maximize);
	view->request_minimize.notify = view_request_minimize;
	wl_signal_add(&xdg->events.request_minimize, &view->request_minimize);
	view->set_title.notify = view_set_title;
	wl_signal_add(&xdg->events.set_title, &view->set_title);
	view->set_app_id.notify = view_set_app_id;
	wl_signal_add(&xdg->events.set_app_id, &view->set_app_id);
}

/* ---- xdg-decoration: we draw no title bars, so ask apps for none ---- */

struct iol_decoration {
	struct wlr_xdg_toplevel_decoration_v1 *deco;
	struct wl_listener request_mode, destroy;
};

static void deco_apply(struct wlr_xdg_toplevel_decoration_v1 *deco)
{
	if (deco->toplevel->base->initialized)
		wlr_xdg_toplevel_decoration_v1_set_mode(deco,
			WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

static struct iol_view *deco_view(struct wlr_xdg_toplevel_decoration_v1 *deco)
{
	struct wlr_scene_tree *tree = deco->toplevel->base->data;
	return tree ? tree->node.data : NULL;
}

static void deco_request_mode(struct wl_listener *listener, void *data)
{
	struct iol_decoration *d = wl_container_of(listener, d, request_mode);
	deco_apply(d->deco);
}

static void deco_destroy(struct wl_listener *listener, void *data)
{
	struct iol_decoration *d = wl_container_of(listener, d, destroy);
	struct iol_view *view = deco_view(d->deco);
	if (view && view->decoration == d->deco)
		view->decoration = NULL;
	wl_list_remove(&d->request_mode.link);
	wl_list_remove(&d->destroy.link);
	free(d);
}

static void new_decoration(struct wl_listener *listener, void *data)
{
	struct wlr_xdg_toplevel_decoration_v1 *deco = data;
	struct iol_decoration *d = calloc(1, sizeof(*d));
	d->deco = deco;
	struct iol_view *view = deco_view(deco);
	if (view)
		view->decoration = deco;
	d->request_mode.notify = deco_request_mode;
	wl_signal_add(&deco->events.request_mode, &d->request_mode);
	d->destroy.notify = deco_destroy;
	wl_signal_add(&deco->events.destroy, &d->destroy);
	deco_apply(deco);
}

/* ---- popups (menus, tooltips) of apps and of layer-shell surfaces ---- */

/* Scene tree of the toplevel or layer surface a popup chain hangs off. */
static struct wlr_scene_tree *popup_root_tree(struct wlr_surface *parent)
{
	while (parent) {
		struct wlr_xdg_surface *x = wlr_xdg_surface_try_from_wlr_surface(parent);
		if (x) {
			if (x->role == WLR_XDG_SURFACE_ROLE_POPUP && x->popup) {
				parent = x->popup->parent;
				continue;
			}
			return x->data;
		}
		struct wlr_layer_surface_v1 *l = wlr_layer_surface_v1_try_from_wlr_surface(parent);
		if (l && l->data)
			return ((struct iol_layer_surface *)l->data)->scene->tree;
		return NULL;
	}
	return NULL;
}

static void popup_commit(struct wl_listener *listener, void *data)
{
	struct iol_popup *popup = wl_container_of(listener, popup, commit);
	struct wlr_xdg_popup *xp = popup->xdg_popup;
	if (!xp->base->initial_commit)
		return;

	/* Keep menus on the panel: the constraint box is the panel, expressed
	 * relative to the toplevel (or layer surface) the popup belongs to. */
	struct wlr_box box;
	struct wlr_scene_tree *root = popup_root_tree(xp->parent);
	int lx = 0, ly = 0;
	if (root)
		wlr_scene_node_coords(&root->node, &lx, &ly);
	output_get_full(popup->server, &box);
	box.x -= lx;
	box.y -= ly;
	wlr_xdg_popup_unconstrain_from_box(xp, &box);
	wlr_xdg_surface_schedule_configure(xp->base);
}

static void popup_destroy(struct wl_listener *listener, void *data)
{
	struct iol_popup *popup = wl_container_of(listener, popup, destroy);
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->destroy.link);
	free(popup);
}

void popup_create(struct iol_server *server, struct wlr_xdg_popup *xdg_popup,
		  struct wlr_scene_tree *parent)
{
	struct iol_popup *popup = calloc(1, sizeof(*popup));
	popup->server = server;
	popup->xdg_popup = xdg_popup;
	xdg_popup->base->data = wlr_scene_xdg_surface_create(parent, xdg_popup->base);
	popup->commit.notify = popup_commit;
	wl_signal_add(&xdg_popup->base->surface->events.commit, &popup->commit);
	popup->destroy.notify = popup_destroy;
	wl_signal_add(&xdg_popup->events.destroy, &popup->destroy);
}

static void new_xdg_popup(struct wl_listener *listener, void *data)
{
	struct iol_server *server = wl_container_of(listener, server, new_xdg_popup);
	struct wlr_xdg_popup *xdg_popup = data;
	/* Layer-shell popups have no parent yet: layer.c adopts them. */
	if (!xdg_popup->parent)
		return;
	struct wlr_xdg_surface *parent = wlr_xdg_surface_try_from_wlr_surface(xdg_popup->parent);
	if (!parent || !parent->data)
		return;
	popup_create(server, xdg_popup, parent->data);
}

void view_init(struct iol_server *server)
{
	wl_list_init(&server->views);
	server->xdg_shell = wlr_xdg_shell_create(server->display, 6);
	server->new_xdg_toplevel.notify = new_xdg_toplevel;
	wl_signal_add(&server->xdg_shell->events.new_toplevel, &server->new_xdg_toplevel);
	server->new_xdg_popup.notify = new_xdg_popup;
	wl_signal_add(&server->xdg_shell->events.new_popup, &server->new_xdg_popup);

	server->ftl_mgr = wlr_foreign_toplevel_manager_v1_create(server->display);

	struct wlr_xdg_decoration_manager_v1 *deco_mgr =
		wlr_xdg_decoration_manager_v1_create(server->display);
	server->new_decoration.notify = new_decoration;
	wl_signal_add(&deco_mgr->events.new_toplevel_decoration, &server->new_decoration);
}
