/*
 * backarrow.c: see backarrow.h. Scene nodes only (scenefx rect with corner
 * radius, scenefx shadow, one small buffer for the chevron), so it costs
 * nothing while hidden and a few small quads while shown.
 */
#include <drm_fourcc.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <wlr/interfaces/wlr_buffer.h>
#include "backarrow.h"

#define ARROW		20	/* chevron canvas, logical px */
#define W_MIN		24	/* capsule width at rest ... */
#define W_MAX		40	/* ... and fully pulled */
#define H_REST		64	/* capsule height at rest ... */
#define H_PULLED	52	/* ... and fully pulled (it squeezes a little) */
#define GAP		14	/* capsule to screen edge, fully out */
#define SHADOW		7.f	/* shadow blur sigma */
#define RETREAT_MS	170

/* premultiplied */
static const float c_pill[4]   = { 0x2e / 255.f * .97f, 0x2f / 255.f * .97f, 0x3a / 255.f * .97f, .97f };
static const float c_armed[4]  = { 0x7b / 255.f, 0x6c / 255.f, 0xf0 / 255.f, 1 };
static const float c_shadow[4] = { 0, 0, 0, .45f };
static const float rgb_light[3] = { 0xe9 / 255.f, 0xe6 / 255.f, 0xdf / 255.f };
static const float rgb_dark[3]  = { 0x17 / 255.f, 0x10 / 255.f, 0x3a / 255.f };

struct iol_back_arrow {
	struct wlr_scene_tree *tree;
	struct wlr_scene_shadow *shadow;
	struct wlr_scene_rect *pill;
	struct wlr_scene_buffer *arrow;
	struct wlr_buffer *chev[2][2];		/* [points right][armed] */
	float chev_scale;
	struct wl_event_source *timer;

	/* last state, for the retreat */
	int side, top, bottom;
	double edge_x, y, pull;
	bool armed, retreating;
	double retreat_from;
	uint32_t retreat_start;
};

/* ---- a read-only pixel buffer ---- */

struct pixbuf {
	struct wlr_buffer base;
	uint32_t *data;
	size_t stride;
};

static void pixbuf_destroy(struct wlr_buffer *b)
{
	struct pixbuf *p = wl_container_of(b, p, base);
	free(p->data);
	free(p);
}

static bool pixbuf_begin(struct wlr_buffer *b, uint32_t flags, void **data,
			 uint32_t *format, size_t *stride)
{
	struct pixbuf *p = wl_container_of(b, p, base);
	if (flags & WLR_BUFFER_DATA_PTR_ACCESS_WRITE)
		return false;
	*data = p->data;
	*format = DRM_FORMAT_ARGB8888;
	*stride = p->stride;
	return true;
}

static void pixbuf_end(struct wlr_buffer *b) { (void)b; }

static const struct wlr_buffer_impl pixbuf_impl = {
	.destroy = pixbuf_destroy,
	.begin_data_ptr_access = pixbuf_begin,
	.end_data_ptr_access = pixbuf_end,
};

static double seg_dist(double px, double py, double ax, double ay, double bx, double by)
{
	double vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
	double t = (wx * vx + wy * vy) / (vx * vx + vy * vy);
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	double dx = wx - vx * t, dy = wy - vy * t;
	return sqrt(dx * dx + dy * dy);
}

/* A round-capped chevron, antialiased from its distance field. */
static struct wlr_buffer *chevron(int size, bool right, const float rgb[3])
{
	struct pixbuf *p = calloc(1, sizeof(*p));
	p->stride = (size_t)size * 4;
	p->data = calloc((size_t)size * size, 4);
	double s = size, tx = .34 * s, ax = .62 * s, half = .085 * s;
	for (int y = 0; y < size; y++)
		for (int x = 0; x < size; x++) {
			double px = x + .5, py = y + .5;
			if (right)
				px = s - px;
			double d = fmin(seg_dist(px, py, tx, .5 * s, ax, .2 * s),
					seg_dist(px, py, tx, .5 * s, ax, .8 * s));
			double a = half + .5 - d;
			a = a < 0 ? 0 : a > 1 ? 1 : a;
			uint32_t A = (uint32_t)lround(a * 255);
			uint32_t R = (uint32_t)lround(rgb[0] * A), G = (uint32_t)lround(rgb[1] * A),
				 B = (uint32_t)lround(rgb[2] * A);
			p->data[y * size + x] = A << 24 | R << 16 | G << 8 | B;
		}
	wlr_buffer_init(&p->base, &pixbuf_impl, size, size);
	return &p->base;
}

static void drop_chevrons(struct iol_back_arrow *ba)
{
	for (int r = 0; r < 2; r++)
		for (int a = 0; a < 2; a++)
			if (ba->chev[r][a]) {
				wlr_buffer_drop(ba->chev[r][a]);
				ba->chev[r][a] = NULL;
			}
}

static void ensure_chevrons(struct iol_back_arrow *ba, float scale)
{
	if (ba->chev[0][0] && ba->chev_scale == scale)
		return;
	wlr_scene_buffer_set_buffer(ba->arrow, NULL);
	drop_chevrons(ba);
	int px = (int)lroundf(ARROW * (scale > 0 ? scale : 1));
	for (int r = 0; r < 2; r++)
		for (int a = 0; a < 2; a++)
			ba->chev[r][a] = chevron(px, r, a ? rgb_dark : rgb_light);
	ba->chev_scale = scale;
}

/* ---- layout ---- */

static double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

static void layout(struct iol_back_arrow *ba, double pull)
{
	double d = pull <= 0 ? 0 : 110 * pull / (pull + 110);	/* resistance */
	if (d < 2) {
		wlr_scene_node_set_enabled(&ba->tree->node, false);
		return;
	}
	double p = clampd(d / 60, 0, 1);
	int w = (int)lround(W_MIN + (W_MAX - W_MIN) * p);
	int h = (int)lround(H_REST - (H_REST - H_PULLED) * p);
	double out = fmin(d * .85, w + GAP);		/* how far it has come out */
	int x = ba->side > 0 ? (int)lround(ba->edge_x - w + out)
			     : (int)lround(ba->edge_x - out);
	int y = (int)lround(clampd(ba->y - h / 2.0, ba->top, ba->bottom - h));
	int r = (w < h ? w : h) / 2;

	wlr_scene_node_set_position(&ba->tree->node, x, y);
	wlr_scene_rect_set_size(ba->pill, w, h);
	wlr_scene_rect_set_corner_radius(ba->pill, r);
	wlr_scene_rect_set_color(ba->pill, ba->armed ? c_armed : c_pill);
	int sp = (int)SHADOW * 2;
	wlr_scene_shadow_set_size(ba->shadow, w + sp * 2, h + sp * 2);
	wlr_scene_shadow_set_corner_radius(ba->shadow, r);
	wlr_scene_node_set_position(&ba->shadow->node, -sp, -sp + 3);

	wlr_scene_buffer_set_buffer(ba->arrow, ba->chev[ba->side < 0][ba->armed]);
	wlr_scene_buffer_set_dest_size(ba->arrow, ARROW, ARROW);
	wlr_scene_buffer_set_opacity(ba->arrow, (float)clampd((d - 8) / 28, 0, 1));
	wlr_scene_node_set_position(&ba->arrow->node, (w - ARROW) / 2, (h - ARROW) / 2);
	wlr_scene_node_set_enabled(&ba->tree->node, true);
}

static uint32_t now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static int retreat_step(void *data)
{
	struct iol_back_arrow *ba = data;
	if (!ba->retreating)
		return 0;
	double t = (now_ms() - ba->retreat_start) / (double)RETREAT_MS;
	if (t >= 1) {
		ba->retreating = false;
		wlr_scene_node_set_enabled(&ba->tree->node, false);
		return 0;
	}
	double e = 1 - t;
	layout(ba, ba->retreat_from * e * e);		/* ease in: fast at the end */
	wl_event_source_timer_update(ba->timer, 16);
	return 0;
}

/* ---- API ---- */

struct iol_back_arrow *back_arrow_create(struct wlr_scene_tree *parent, struct wl_event_loop *loop)
{
	struct iol_back_arrow *ba = calloc(1, sizeof(*ba));
	ba->tree = wlr_scene_tree_create(parent);
	ba->shadow = wlr_scene_shadow_create(ba->tree, 1, 1, 0, SHADOW, c_shadow);
	ba->pill = wlr_scene_rect_create(ba->tree, W_MIN, H_REST, c_pill);
	ba->arrow = wlr_scene_buffer_create(ba->tree, NULL);
	ba->timer = wl_event_loop_add_timer(loop, retreat_step, ba);
	wlr_scene_node_set_enabled(&ba->tree->node, false);
	return ba;
}

void back_arrow_destroy(struct iol_back_arrow *ba)
{
	wl_event_source_remove(ba->timer);
	wlr_scene_node_destroy(&ba->tree->node);
	drop_chevrons(ba);
	free(ba);
}

void back_arrow_update(struct iol_back_arrow *ba, int side, double edge_x, double y,
		       double pull, bool armed, int top, int bottom, float scale)
{
	ensure_chevrons(ba, scale);
	ba->retreating = false;
	ba->side = side;
	ba->edge_x = edge_x;
	ba->y = y;
	ba->pull = pull;
	ba->armed = armed;
	ba->top = top;
	ba->bottom = bottom;
	layout(ba, pull);
}

void back_arrow_release(struct iol_back_arrow *ba)
{
	if (ba->pull < 2) {
		wlr_scene_node_set_enabled(&ba->tree->node, false);
		return;
	}
	ba->retreating = true;
	ba->retreat_from = ba->pull;
	ba->retreat_start = now_ms();
	ba->pull = 0;
	wl_event_source_timer_update(ba->timer, 16);
}
