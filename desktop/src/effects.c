/*
 * ext-background-effect-v1: a client asks for blur behind parts of its
 * surface (Quickshell: `BackgroundEffect.blurRegion: Region { ... }`).
 *
 * Done with a scenefx blur node under the surface, covering the region's
 * bounds and masked by the surface's own pixels (transparency mask), so a
 * rounded, translucent panel gets frosted glass exactly behind what it draws.
 */
#include <stdlib.h>
#include <pixman.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/addon.h>
#include <wlr/util/log.h>
#include "ext-background-effect-v1-protocol.h"
#include "server.h"

struct iol_blur_surface {
	struct wl_resource *resource;
	struct wlr_surface *surface;	/* NULL once the surface is gone */
	struct wlr_addon addon;		/* on surface->addons: one effect per surface */
	pixman_region32_t pending;
	bool pending_set;		/* set_blur_region since the last commit */
	bool has_region;		/* current state: blur wanted */
	pixman_box32_t extents;		/* current region bounds, surface-local */
	struct wlr_scene_blur *blur;	/* lives in the surface's scene tree */
	struct wl_listener commit, blur_destroy;
};

static const struct ext_background_effect_surface_v1_interface surface_impl;

static struct iol_blur_surface *from_resource(struct wl_resource *resource)
{
	wl_resource_instance_of(resource, &ext_background_effect_surface_v1_interface, &surface_impl);
	return wl_resource_get_user_data(resource);
}

/* The scene tree iolite-wm made for this surface (layer surface, app, popup). */
static struct wlr_scene_tree *surface_tree(struct wlr_surface *surface)
{
	struct wlr_layer_surface_v1 *l = wlr_layer_surface_v1_try_from_wlr_surface(surface);
	if (l)
		return l->data ? ((struct iol_layer_surface *)l->data)->scene->tree : NULL;
	struct wlr_xdg_surface *x = wlr_xdg_surface_try_from_wlr_surface(surface);
	if (x)
		return x->data;
	return NULL;
}

struct find_buffer { struct wlr_surface *surface; struct wlr_scene_buffer *found; };

static void find_buffer_iter(struct wlr_scene_buffer *buffer, int sx, int sy, void *data)
{
	struct find_buffer *f = data;
	struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(buffer);
	if (!f->found && ss && ss->surface == f->surface)
		f->found = buffer;
}

static void blur_node_destroyed(struct wl_listener *listener, void *data)
{
	struct iol_blur_surface *bs = wl_container_of(listener, bs, blur_destroy);
	wl_list_remove(&bs->blur_destroy.link);
	bs->blur = NULL;
}

static void drop_blur(struct iol_blur_surface *bs)
{
	if (!bs->blur)
		return;
	struct wlr_scene_blur *blur = bs->blur;
	blur_node_destroyed(&bs->blur_destroy, NULL);
	wlr_scene_node_destroy(&blur->node);
}

/* Make the blur node match the current region and the surface's position. */
static void update_blur(struct iol_blur_surface *bs)
{
	if (!bs->surface || !bs->has_region) {
		drop_blur(bs);
		return;
	}
	struct wlr_scene_tree *tree = surface_tree(bs->surface);
	struct find_buffer f = { bs->surface, NULL };
	if (tree)
		wlr_scene_node_for_each_buffer(&tree->node, find_buffer_iter, &f);
	if (!f.found) {
		drop_blur(bs);		/* not in the scene (yet): try again next commit */
		return;
	}

	if (bs->blur && bs->blur->node.parent != tree)
		drop_blur(bs);
	if (!bs->blur) {
		bs->blur = wlr_scene_blur_create(tree, 0, 0);
		if (!bs->blur)
			return;
		bs->blur_destroy.notify = blur_node_destroyed;
		wl_signal_add(&bs->blur->node.events.destroy, &bs->blur_destroy);
	}

	/* surface-local -> tree-local: the surface buffer may sit at an offset */
	int bx, by, tx, ty;
	wlr_scene_node_coords(&f.found->node, &bx, &by);
	wlr_scene_node_coords(&tree->node, &tx, &ty);
	pixman_box32_t e = bs->extents;
	wlr_scene_node_set_position(&bs->blur->node, bx - tx + e.x1, by - ty + e.y1);
	wlr_scene_blur_set_size(bs->blur, e.x2 - e.x1, e.y2 - e.y1);
	wlr_scene_blur_set_transparency_mask_source(bs->blur, f.found);
	wlr_scene_node_lower_to_bottom(&bs->blur->node);
}

static void surface_commit(struct wl_listener *listener, void *data)
{
	struct iol_blur_surface *bs = wl_container_of(listener, bs, commit);
	if (bs->pending_set) {
		bs->pending_set = false;
		bs->has_region = pixman_region32_not_empty(&bs->pending);
		bs->extents = *pixman_region32_extents(&bs->pending);
	}
	update_blur(bs);
}

static void detach_surface(struct iol_blur_surface *bs)
{
	if (!bs->surface)
		return;
	wl_list_remove(&bs->commit.link);
	wlr_addon_finish(&bs->addon);
	bs->surface = NULL;
	drop_blur(bs);
}

static void addon_destroy(struct wlr_addon *addon)
{
	struct iol_blur_surface *bs = wl_container_of(addon, bs, addon);
	detach_surface(bs);
}

static const struct wlr_addon_interface addon_impl = {
	.name = "iolite_background_effect",
	.destroy = addon_destroy,
};

static void handle_destroy(struct wl_client *client, struct wl_resource *resource)
{
	wl_resource_destroy(resource);
}

static void handle_set_blur_region(struct wl_client *client, struct wl_resource *resource,
				   struct wl_resource *region)
{
	struct iol_blur_surface *bs = from_resource(resource);
	if (!bs->surface) {
		wl_resource_post_error(resource, EXT_BACKGROUND_EFFECT_SURFACE_V1_ERROR_SURFACE_DESTROYED,
				       "the surface was destroyed");
		return;
	}
	if (region)
		pixman_region32_copy(&bs->pending, wlr_region_from_resource(region));
	else
		pixman_region32_clear(&bs->pending);
	bs->pending_set = true;
}

static const struct ext_background_effect_surface_v1_interface surface_impl = {
	.destroy = handle_destroy,
	.set_blur_region = handle_set_blur_region,
};

static void effect_resource_destroy(struct wl_resource *resource)
{
	struct iol_blur_surface *bs = from_resource(resource);
	detach_surface(bs);
	pixman_region32_fini(&bs->pending);
	free(bs);
}

static void handle_get_background_effect(struct wl_client *client, struct wl_resource *resource,
					 uint32_t id, struct wl_resource *surface_resource)
{
	struct wlr_surface *surface = wlr_surface_from_resource(surface_resource);
	if (wlr_addon_find(&surface->addons, NULL, &addon_impl)) {
		wl_resource_post_error(resource, EXT_BACKGROUND_EFFECT_MANAGER_V1_ERROR_BACKGROUND_EFFECT_EXISTS,
				       "the surface already has a background effect object");
		return;
	}
	struct iol_blur_surface *bs = calloc(1, sizeof(*bs));
	if (!bs) {
		wl_client_post_no_memory(client);
		return;
	}
	bs->resource = wl_resource_create(client, &ext_background_effect_surface_v1_interface,
					  wl_resource_get_version(resource), id);
	if (!bs->resource) {
		free(bs);
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(bs->resource, &surface_impl, bs, effect_resource_destroy);
	pixman_region32_init(&bs->pending);
	bs->surface = surface;
	wlr_addon_init(&bs->addon, &surface->addons, NULL, &addon_impl);
	bs->commit.notify = surface_commit;
	wl_signal_add(&surface->events.commit, &bs->commit);
}

static void manager_destroy(struct wl_client *client, struct wl_resource *resource)
{
	wl_resource_destroy(resource);
}

static const struct ext_background_effect_manager_v1_interface manager_impl = {
	.destroy = manager_destroy,
	.get_background_effect = handle_get_background_effect,
};

static void manager_bind(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *resource = wl_resource_create(client,
		&ext_background_effect_manager_v1_interface, version, id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &manager_impl, data, NULL);
	ext_background_effect_manager_v1_send_capabilities(resource,
		EXT_BACKGROUND_EFFECT_MANAGER_V1_CAPABILITY_BLUR);
}

void effects_init(struct iol_server *server)
{
	/* the frosted-glass look: a soft, slightly darkened, saturated blur */
	wlr_scene_set_blur_num_passes(server->scene, 3);
	wlr_scene_set_blur_radius(server->scene, 6);
	wlr_scene_set_blur_noise(server->scene, 0.02f);
	wlr_scene_set_blur_brightness(server->scene, 0.9f);
	wlr_scene_set_blur_contrast(server->scene, 0.95f);
	wlr_scene_set_blur_saturation(server->scene, 1.15f);

	wl_global_create(server->display, &ext_background_effect_manager_v1_interface, 1,
			 server, manager_bind);
}
