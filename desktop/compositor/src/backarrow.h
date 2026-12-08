/*
 * backarrow: the indicator of the back gesture. A capsule with a shadow and
 * a chevron comes out of the screen edge with the finger, stretches as it is
 * pulled, turns violet once letting go means Back, and eases back into the
 * edge when the finger lifts.
 */
#ifndef IOLITE_BACKARROW_H
#define IOLITE_BACKARROW_H

#include <stdbool.h>
#include <wayland-server-core.h>
#include <scenefx/types/wlr_scene.h>

struct iol_back_arrow;

struct iol_back_arrow *back_arrow_create(struct wlr_scene_tree *parent,
					 struct wl_event_loop *loop);
void back_arrow_destroy(struct iol_back_arrow *ba);

/* Finger moved. side: +1 from the left edge, -1 from the right; edge_x: that
 * edge's x; y: the finger's; pull: px pulled in; armed: releasing = Back.
 * top/bottom clamp the capsule vertically. scale: the output's. */
void back_arrow_update(struct iol_back_arrow *ba, int side, double edge_x,
		       double y, double pull, bool armed, int top, int bottom,
		       float scale);
/* Finger lifted (or cancelled): ease back into the edge. */
void back_arrow_release(struct iol_back_arrow *ba);

#endif
