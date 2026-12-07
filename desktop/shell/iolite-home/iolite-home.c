/*
 * iolite-home: home screen, app drawer and running apps. A layer-shell
 * client in the "bottom" layer, under the apps; iolite-wm hides the apps to
 * reveal it.
 *
 *   HOME     clock, date and a dock of pinned apps; swipe up for the drawer
 *   DRAWER   every app (.desktop files), tap to launch, drag to scroll,
 *            pull down at the top to go back
 *   RECENTS  running apps (wlr-foreign-toplevel), tap to switch, swipe a card
 *            sideways to close it
 *
 * The compositor picks the view with signals: SIGUSR2 = home, SIGUSR1 = recents.
 * Config (one desktop id per line, the file name without .desktop):
 *   ~/.config/iolite/home-dock     pinned apps (default: terminal + 3 more)
 *   ~/.config/iolite/home-hidden   apps to leave out
 *
 * Software rendered into wl_shm buffers at the output's buffer scale, with
 * the same palette and stb_truetype text as the rest of iolite. App icons come
 * from the hicolor theme and pixmaps (SVG via librsvg, PNG via cairo); apps
 * without one get a ring with their initial.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/signalfd.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <cairo.h>
#include <librsvg/rsvg.h>
#include <wayland-client.h>
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../../../third_party/stb_truetype.h"

#define C_BG     0x0c0d10	/* same as the compositor background */
#define C_FG     0xe9e6df
#define C_INFO   0x8a909a
#define C_LINE   0x1d2026
#define C_CARD   0x15171c
#define C_VIOLET 0x7b6cf0

/* layout, logical px */
#define MARGIN   20
#define COLS     4
#define ROW_H    112
#define DRAWER_Y 120	/* drawer grid top */
#define ICON_R   27
#define NAME_PT  13
#define TAP_SLOP 8
#define OPEN_DIST 60	/* swipe this far on home to open the drawer / back */
#define CARD_H   84
#define CARD_GAP 12
#define LIST_Y   120	/* recents list top */
#define DISMISS  110	/* swipe a card this far sideways to close it */
#define NDOCK    4

/* ------------------------------------------------------------ the picture */

static uint32_t *px;		/* current buffer, XRGB8888 */
static int W, H;		/* buffer size, physical px */
static int scale = 1;
#define U(v) ((int)lroundf((v) * scale))

static inline uint32_t mix(uint32_t a, uint32_t b, unsigned t)
{
	unsigned r = ((a >> 16 & 255) * (255 - t) + (b >> 16 & 255) * t) / 255;
	unsigned g = ((a >> 8 & 255) * (255 - t) + (b >> 8 & 255) * t) / 255;
	unsigned bl = ((a & 255) * (255 - t) + (b & 255) * t) / 255;
	return r << 16 | g << 8 | bl;
}

static inline void blend(int x, int y, uint32_t c, unsigned a)
{
	if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H || !a)
		return;
	uint32_t *p = &px[y * W + x];
	*p = a >= 255 ? c : mix(*p, c, a);
}

static void fill(int x, int y, int w, int h, uint32_t c)
{
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > W) w = W - x;
	if (y + h > H) h = H - y;
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++)
			px[(y + j) * W + x + i] = c;
}

static void rrect(int x, int y, int w, int h, int r, uint32_t c)
{
	for (int j = 0; j < h; j++) {
		if ((unsigned)(y + j) >= (unsigned)H) continue;
		for (int i = 0; i < w; i++) {
			float dx = 0, dy = 0;
			if (i < r) dx = r - i - 0.5f; else if (i >= w - r) dx = i - (w - r) + 0.5f;
			if (j < r) dy = r - j - 0.5f; else if (j >= h - r) dy = j - (h - r) + 0.5f;
			if (dx > 0 && dy > 0) {
				float d = sqrtf(dx * dx + dy * dy) - r;
				if (d >= 0.5f) continue;
				blend(x + i, y + j, c, d <= -0.5f ? 255 : (unsigned)((0.5f - d) * 255));
			} else {
				blend(x + i, y + j, c, 255);
			}
		}
	}
}

static void ring(int cx, int cy, float r, float w, uint32_t c)
{
	int R = (int)(r + w) + 2;
	for (int y = -R; y <= R; y++)
		for (int x = -R; x <= R; x++) {
			float d = fabsf(sqrtf((float)(x * x + y * y)) - r) - w / 2;
			if (d < 0.5f)
				blend(cx + x, cy + y, c, d <= -0.5f ? 255 : (unsigned)((0.5f - d) * 255));
		}
}

/* ------------------------------------------------------------------ text */

enum { F_SANS, F_BOLD, NFONT };
static const char *font_dirs[] = { "/usr/share/fonts/TTF", "/usr/share/fonts/dejavu", NULL };
static const char *font_file[NFONT] = { "DejaVuSans.ttf", "DejaVuSans-Bold.ttf" };
static stbtt_fontinfo font[NFONT];
static int have_font[NFONT];

static void load_fonts(void)
{
	for (int i = 0; i < NFONT; i++)
		for (int d = 0; font_dirs[d] && !have_font[i]; d++) {
			char p[256];
			snprintf(p, sizeof(p), "%s/%s", font_dirs[d], font_file[i]);
			FILE *f = fopen(p, "rb");
			if (!f) continue;
			fseek(f, 0, SEEK_END);
			long n = ftell(f);
			rewind(f);
			unsigned char *buf = malloc(n);
			if (buf && fread(buf, 1, n, f) == (size_t)n && stbtt_InitFont(&font[i], buf, 0))
				have_font[i] = 1;
			fclose(f);
		}
	if (!have_font[F_BOLD] && have_font[F_SANS]) { font[F_BOLD] = font[F_SANS]; have_font[F_BOLD] = 1; }
}

struct glyph { int font, size, cp, w, h, xoff, yoff, adv; unsigned char *bmp; };
static struct glyph *gcache;
static int gcount, gcap;

static void glyphs_flush(void)	/* the scale changed */
{
	for (int i = 0; i < gcount; i++)
		stbtt_FreeBitmap(gcache[i].bmp, NULL);
	gcount = 0;
}

static struct glyph *glyph(int fi, int size, int cp)
{
	for (int i = 0; i < gcount; i++)
		if (gcache[i].font == fi && gcache[i].size == size && gcache[i].cp == cp)
			return &gcache[i];
	if (gcount == gcap) {
		gcap = gcap ? gcap * 2 : 256;
		gcache = realloc(gcache, gcap * sizeof(*gcache));
	}
	struct glyph *g = &gcache[gcount++];
	memset(g, 0, sizeof(*g));
	g->font = fi; g->size = size; g->cp = cp;
	if (!have_font[fi]) return g;
	float s = stbtt_ScaleForPixelHeight(&font[fi], size);
	int adv, lsb;
	stbtt_GetCodepointHMetrics(&font[fi], cp, &adv, &lsb);
	g->adv = (int)lroundf(adv * s);
	g->bmp = stbtt_GetCodepointBitmap(&font[fi], s, s, cp, &g->w, &g->h, &g->xoff, &g->yoff);
	return g;
}

static int utf8(const char **p)
{
	const unsigned char *s = (const unsigned char *)*p;
	int c = *s++;
	if (c >= 0xf0 && s[0] && s[1] && s[2]) { c = (c & 7) << 18 | (s[0] & 63) << 12 | (s[1] & 63) << 6 | (s[2] & 63); s += 3; }
	else if (c >= 0xe0 && s[0] && s[1]) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; }
	else if (c >= 0xc0 && s[0]) { c = (c & 31) << 6 | (s[0] & 63); s += 1; }
	*p = (const char *)s;
	return c;
}

static int text_w(int fi, int size, const char *t)
{
	int w = 0;
	while (*t) w += glyph(fi, size, utf8(&t))->adv;
	return w;
}

enum { AL_LEFT, AL_CENTER, AL_RIGHT };
static void text(int x, int y, int fi, int size, uint32_t c, int align, const char *t)
{
	if (align == AL_CENTER) x -= text_w(fi, size, t) / 2;
	else if (align == AL_RIGHT) x -= text_w(fi, size, t);
	while (*t) {
		struct glyph *g = glyph(fi, size, utf8(&t));
		for (int j = 0; j < g->h; j++)
			for (int i = 0; i < g->w; i++)
				blend(x + g->xoff + i, y + g->yoff + j, c, g->bmp[j * g->w + i]);
		x += g->adv;
	}
}

/* Text cut to fit maxw, with an ellipsis. */
static void text_fit(int x, int y, int fi, int size, uint32_t c, int align, const char *t, int maxw)
{
	if (text_w(fi, size, t) <= maxw) {
		text(x, y, fi, size, c, align, t);
		return;
	}
	char buf[256];
	int n = snprintf(buf, sizeof(buf) - 4, "%s", t);
	while (n > 0) {
		do n--; while (n > 0 && (buf[n] & 0xc0) == 0x80);	/* whole UTF-8 chars */
		strcpy(buf + n, "\xe2\x80\xa6");
		if (text_w(fi, size, buf) <= maxw) break;
	}
	text(x, y, fi, size, c, align, buf);
}

/* ------------------------------------------------------------------- apps */

struct app { char *id, *name, *exec, *icon, *wmclass; bool terminal; };
static struct app *apps;
static int napps;

/* Is id listed in ~/.config/iolite/NAME? -1 if the file does not exist. */
static int listed(const char *name, const char *id)
{
	char p[512], line[256];
	snprintf(p, sizeof(p), "%s/.config/iolite/%s", getenv("HOME") ? getenv("HOME") : "", name);
	FILE *f = fopen(p, "r");
	if (!f)
		return -1;
	int hit = 0;
	while (!hit && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		hit = line[0] && !strcmp(line, id);
	}
	fclose(f);
	return hit;
}

static bool hidden(const char *id)
{
	static const char *defaults[] = { "foot-server", "footclient", "xdg-desktop-portal-gtk",
					  "org.gnupg.pinentry-qt", NULL };
	char p[512];
	snprintf(p, sizeof(p), "%s/.config/iolite/home-hidden", getenv("HOME") ? getenv("HOME") : "");
	FILE *f = fopen(p, "r");
	if (!f) {
		for (int i = 0; defaults[i]; i++)
			if (!strcmp(id, defaults[i])) return true;
		return false;
	}
	char line[256];
	bool hit = false;
	while (!hit && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		hit = line[0] && !strcmp(line, id);
	}
	fclose(f);
	return hit;
}

/* Exec without %f/%U-style field codes ("%%" is a literal %). */
static char *clean_exec(const char *e)
{
	char *out = malloc(strlen(e) + 1), *o = out;
	for (; *e; e++) {
		if (*e == '%' && e[1]) {
			if (e[1] == '%') *o++ = '%';
			e++;
			continue;
		}
		*o++ = *e;
	}
	*o = 0;
	return out;
}

static void load_desktop(const char *dir, const char *file)
{
	size_t l = strlen(file);
	if (l < 9 || strcmp(file + l - 8, ".desktop"))
		return;
	char id[256];
	snprintf(id, sizeof(id), "%.*s", (int)(l - 8), file);
	for (int i = 0; i < napps; i++)
		if (!strcmp(apps[i].id, id)) return;	/* user dir wins, read first */
	if (hidden(id))
		return;

	char p[768], line[1024];
	snprintf(p, sizeof(p), "%s/%s", dir, file);
	FILE *f = fopen(p, "r");
	if (!f) return;
	char name[256] = "", exec[1024] = "", icon[256] = "", wmclass[256] = "";
	bool in_entry = false, app = false, nodisplay = false, terminal = false;
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[') { in_entry = !strcmp(line, "[Desktop Entry]"); continue; }
		if (!in_entry) continue;
		char *eq = strchr(line, '=');
		if (!eq) continue;
		*eq = 0;
		const char *k = line, *v = eq + 1;
		if (!strcmp(k, "Name")) snprintf(name, sizeof(name), "%s", v);
		else if (!strcmp(k, "Exec")) snprintf(exec, sizeof(exec), "%s", v);
		else if (!strcmp(k, "Type")) app = !strcmp(v, "Application");
		else if (!strcmp(k, "NoDisplay") || !strcmp(k, "Hidden")) nodisplay |= !strcmp(v, "true");
		else if (!strcmp(k, "Terminal")) terminal = !strcmp(v, "true");
		else if (!strcmp(k, "Icon")) snprintf(icon, sizeof(icon), "%s", v);
		else if (!strcmp(k, "StartupWMClass")) snprintf(wmclass, sizeof(wmclass), "%s", v);
	}
	fclose(f);
	/* terminal programs (vim, htop, ...) belong in the terminal, not here */
	if (!app || nodisplay || terminal || !name[0] || !exec[0])
		return;
	apps = realloc(apps, (napps + 1) * sizeof(*apps));
	apps[napps++] = (struct app){ strdup(id), strdup(name), clean_exec(exec), strdup(icon),
				      strdup(wmclass), terminal };
}

static int app_cmp(const void *a, const void *b)
{
	return strcasecmp(((const struct app *)a)->name, ((const struct app *)b)->name);
}

static void load_apps(void)
{
	for (int i = 0; i < napps; i++) {
		free(apps[i].id); free(apps[i].name); free(apps[i].exec);
		free(apps[i].icon); free(apps[i].wmclass);
	}
	napps = 0;
	char user[512];
	snprintf(user, sizeof(user), "%s/.local/share/applications", getenv("HOME") ? getenv("HOME") : "");
	const char *dirs[] = { user, "/usr/local/share/applications", "/usr/share/applications", NULL };
	for (int d = 0; dirs[d]; d++) {
		DIR *dp = opendir(dirs[d]);
		if (!dp) continue;
		struct dirent *e;
		while ((e = readdir(dp)))
			load_desktop(dirs[d], e->d_name);
		closedir(dp);
	}
	qsort(apps, napps, sizeof(*apps), app_cmp);
}

static void launch(const struct app *a)
{
	char cmd[1200];
	if (a->terminal) snprintf(cmd, sizeof(cmd), "exec foot -e %s", a->exec);
	else snprintf(cmd, sizeof(cmd), "exec %s", a->exec);
	pid_t pid = fork();
	if (pid == 0) {
		setsid();
		if (fork() == 0) {
			execl("/bin/sh", "/bin/sh", "-c", cmd, (char *)NULL);
			_exit(127);
		}
		_exit(0);
	}
	if (pid > 0) waitpid(pid, NULL, 0);
	fprintf(stderr, "iolite-home: launch %s: %s\n", a->id, cmd);
}

/* ------------------------------------------------------------------ icons */

struct icon { char *name; int size; uint32_t *argb; };	/* premultiplied, size x size */
static struct icon *icons;
static int nicons;

static void icons_flush(void)
{
	for (int i = 0; i < nicons; i++) {
		free(icons[i].name);
		free(icons[i].argb);
	}
	nicons = 0;
}

static bool exists(const char *p)
{
	return access(p, R_OK) == 0;
}

/* The best file for an icon name: scalable first, then the biggest PNG. */
static bool icon_path(const char *name, char *out, size_t n)
{
	if (name[0] == '/') {
		snprintf(out, n, "%s", name);
		return exists(out);
	}
	static const int sizes[] = { 512, 256, 192, 128, 96, 72, 64, 48, 36, 32, 24 };
	char user[512];
	snprintf(user, sizeof(user), "%s/.local/share/icons", getenv("HOME") ? getenv("HOME") : "");
	const char *bases[] = { user, "/usr/local/share/icons", "/usr/share/icons", NULL };
	for (int b = 0; bases[b]; b++) {
		snprintf(out, n, "%s/hicolor/scalable/apps/%s.svg", bases[b], name);
		if (exists(out)) return true;
		for (size_t k = 0; k < sizeof(sizes) / sizeof(*sizes); k++) {
			snprintf(out, n, "%s/hicolor/%dx%d/apps/%s.png", bases[b], sizes[k], sizes[k], name);
			if (exists(out)) return true;
		}
	}
	snprintf(out, n, "/usr/share/pixmaps/%s.svg", name);
	if (exists(out)) return true;
	snprintf(out, n, "/usr/share/pixmaps/%s.png", name);
	return exists(out);
}

static uint32_t *icon_render(const char *path, int size)
{
	cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
	cairo_t *cr = cairo_create(surf);
	bool ok = false;
	size_t l = strlen(path);
	if (l > 4 && !strcmp(path + l - 4, ".svg")) {
		RsvgHandle *h = rsvg_handle_new_from_file(path, NULL);
		if (h) {
			RsvgRectangle vp = { 0, 0, size, size };
			ok = rsvg_handle_render_document(h, cr, &vp, NULL);
			g_object_unref(h);
		}
	} else {
		cairo_surface_t *img = cairo_image_surface_create_from_png(path);
		if (cairo_surface_status(img) == CAIRO_STATUS_SUCCESS) {
			int w = cairo_image_surface_get_width(img), h = cairo_image_surface_get_height(img);
			double sc = (double)size / (w > h ? w : h);
			cairo_scale(cr, sc, sc);
			cairo_set_source_surface(cr, img, (size / sc - w) / 2, (size / sc - h) / 2);
			cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
			cairo_paint(cr);
			ok = true;
		}
		cairo_surface_destroy(img);
	}
	cairo_destroy(cr);
	cairo_surface_flush(surf);
	uint32_t *argb = NULL;
	if (ok) {
		int stride = cairo_image_surface_get_stride(surf);
		unsigned char *data = cairo_image_surface_get_data(surf);
		argb = malloc((size_t)size * size * 4);
		for (int y = 0; y < size; y++)
			memcpy(argb + y * size, data + y * stride, size * 4);
	}
	cairo_surface_destroy(surf);
	return argb;
}

/* Cached by name and pixel size; NULL (also cached) when there is none. */
static uint32_t *icon_get(const char *name, int size)
{
	if (!name || !*name)
		return NULL;
	for (int i = 0; i < nicons; i++)
		if (icons[i].size == size && !strcmp(icons[i].name, name))
			return icons[i].argb;
	char path[768];
	uint32_t *argb = icon_path(name, path, sizeof(path)) ? icon_render(path, size) : NULL;
	icons = realloc(icons, (nicons + 1) * sizeof(*icons));
	icons[nicons++] = (struct icon){ strdup(name), size, argb };
	return argb;
}

static void blit_icon(const uint32_t *src, int size, int x0, int y0)
{
	for (int y = 0; y < size; y++) {
		if ((unsigned)(y0 + y) >= (unsigned)H) continue;
		for (int x = 0; x < size; x++) {
			uint32_t s = src[y * size + x];
			unsigned a = s >> 24;
			if (!a || (unsigned)(x0 + x) >= (unsigned)W) continue;
			uint32_t *d = &px[(y0 + y) * W + x0 + x];
			if (a == 255) { *d = s & 0xffffff; continue; }
			unsigned r = (s >> 16 & 255) + (*d >> 16 & 255) * (255 - a) / 255;
			unsigned g = (s >> 8 & 255) + (*d >> 8 & 255) * (255 - a) / 255;
			unsigned b = (s & 255) + (*d & 255) * (255 - a) / 255;
			*d = r << 16 | g << 8 | b;
		}
	}
}

/* The app a running window belongs to, by app_id. */
static struct app *app_for(const char *app_id)
{
	if (!app_id)
		return NULL;
	for (int i = 0; i < napps; i++)
		if (!strcmp(apps[i].id, app_id) || !strcasecmp(apps[i].wmclass, app_id))
			return &apps[i];
	return NULL;
}

/* Pinned apps: ~/.config/iolite/home-dock in file order, else a terminal
 * first and then the first others alphabetically. */
static int dock[NDOCK], ndock;

static int app_index(const char *id)
{
	for (int i = 0; i < napps; i++)
		if (!strcmp(apps[i].id, id)) return i;
	return -1;
}

static void load_dock(void)
{
	ndock = 0;
	char p[512], line[256];
	snprintf(p, sizeof(p), "%s/.config/iolite/home-dock", getenv("HOME") ? getenv("HOME") : "");
	FILE *f = fopen(p, "r");
	if (f) {
		while (ndock < NDOCK && fgets(line, sizeof(line), f)) {
			line[strcspn(line, "\r\n")] = 0;
			int i = app_index(line);
			if (i >= 0) dock[ndock++] = i;
		}
		fclose(f);
		return;
	}
	int t = app_index("foot");
	if (t >= 0) dock[ndock++] = t;
	for (int i = 0; i < napps && ndock < NDOCK; i++)
		if (i != t) dock[ndock++] = i;
}

/* ---------------------------------------------------------------- wayland */

static struct wl_display *display;
static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct wl_seat *seat;
static struct wl_touch *touch;
static struct zwlr_layer_shell_v1 *layer_shell;
static struct zwlr_foreign_toplevel_manager_v1 *ftl_mgr;
static struct wl_surface *surface;
static struct zwlr_layer_surface_v1 *layer;
static int lw, lh;			/* logical size from configure */
static bool configured, dirty = true;

struct buffer { struct wl_buffer *wl; uint32_t *data; size_t size; int w, h; bool busy; };
static struct buffer bufs[2];

enum mode { HOME, DRAWER, RECENTS };
static enum mode mode = HOME;

/* running apps, most recently active first */
struct top {
	struct zwlr_foreign_toplevel_handle_v1 *h;
	char *title, *app_id;
	bool active;
	uint64_t last_active;
};
static struct top *tops;
static int ntops;
static uint64_t active_clock;

static int top_cmp(const void *a, const void *b)
{
	const struct top *x = a, *y = b;
	return x->last_active < y->last_active ? 1 : x->last_active > y->last_active ? -1 : 0;
}

/* interaction state */
static double scroll;			/* drawer: logical px scrolled */
static int pressed = -1;		/* index of the item under the finger */
static int32_t touch_id = -1;
static double t_x0, t_y0, t_x, t_y, scroll0;
static bool dragging, drag_h;		/* drag_h: a sideways card drag */

static void set_mode(enum mode m)
{
	mode = m;
	scroll = 0;
	pressed = -1;
	dirty = true;
}

static void buffer_release(void *data, struct wl_buffer *b)
{
	((struct buffer *)data)->busy = false;	/* the main loop redraws if dirty */
}
static const struct wl_buffer_listener buffer_listener = { buffer_release };

static struct buffer *get_buffer(int w, int h)
{
	for (int i = 0; i < 2; i++) {
		struct buffer *b = &bufs[i];
		if (b->busy) continue;
		if (b->wl && (b->w != w || b->h != h)) {
			wl_buffer_destroy(b->wl);
			munmap(b->data, b->size);
			b->wl = NULL;
		}
		if (!b->wl) {
			int stride = w * 4;
			b->size = (size_t)stride * h;
			int fd = memfd_create("iolite-home", MFD_CLOEXEC);
			if (fd < 0 || ftruncate(fd, b->size) < 0) { if (fd >= 0) close(fd); return NULL; }
			b->data = mmap(NULL, b->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
			struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, b->size);
			b->wl = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_XRGB8888);
			wl_shm_pool_destroy(pool);
			close(fd);
			wl_buffer_add_listener(b->wl, &buffer_listener, b);
			b->w = w;
			b->h = h;
		}
		return b;
	}
	return NULL;
}

/* ---- layout + hit testing (logical px) ---- */

static double cell_w(void) { return (lw - 2.0 * MARGIN) / COLS; }
static double dock_y(void) { return lh - ROW_H - 16; }

static int max_scroll(void)
{
	int rows = (napps + COLS - 1) / COLS;
	int content = DRAWER_Y + rows * ROW_H + 24;
	return content > lh ? content - lh : 0;
}

static int hit(double x, double y)
{
	double cw = cell_w();
	if (x < MARGIN || x >= lw - MARGIN)
		return -1;
	int col = (int)((x - MARGIN) / cw);
	switch (mode) {
	case HOME:
		if (y < dock_y() || y >= dock_y() + ROW_H)
			return -1;
		/* the dock is centred: ndock cells */
		col = (int)((x - (lw - ndock * cw) / 2) / cw);
		return x >= (lw - ndock * cw) / 2 && col >= 0 && col < ndock ? dock[col] : -1;
	case DRAWER: {
		double gy = y - DRAWER_Y + scroll;
		if (y < DRAWER_Y - 10 || gy < 0)
			return -1;
		int i = (int)(gy / ROW_H) * COLS + col;
		return i < napps ? i : -1;
	}
	case RECENTS: {
		if (y < LIST_Y)
			return -1;
		int i = (int)((y - LIST_Y) / (CARD_H + CARD_GAP));
		if (i < ntops && y - LIST_Y - i * (CARD_H + CARD_GAP) < CARD_H)
			return i;
		/* "Close all" under the list */
		double cy = LIST_Y + ntops * (CARD_H + CARD_GAP) + 10;
		return ntops && y >= cy && y < cy + 44 ? 1000 : -1;
	}
	}
	return -1;
}

/* ---- drawing ---- */

static void draw_icon(double cx, double cy, const char *icon, const char *name, uint32_t ring_c)
{
	int size = U(2 * ICON_R + 4);
	uint32_t *argb = icon_get(icon, size);
	if (argb) {
		blit_icon(argb, size, U(cx) - size / 2, U(cy) - size / 2);
		return;
	}
	ring(U(cx), U(cy), U(ICON_R), U(2.5f), ring_c);
	char initial[8] = { 0 };
	const char *n = name;
	int cp = utf8(&n);
	if (cp < 128) initial[0] = (char)toupper(cp);
	else snprintf(initial, sizeof(initial), "%.*s", (int)(n - name), name);
	text(U(cx), U(cy + 9), F_BOLD, U(26), C_FG, AL_CENTER, initial);
}

static void draw_app(int i, double x0, double y0)
{
	double cw = cell_w();
	if (i == pressed)
		rrect(U(x0 + 4), U(y0 - 4), U(cw - 8), U(ROW_H - 8), U(14), C_CARD);
	draw_icon(x0 + cw / 2, y0 + ICON_R + 6, apps[i].icon, apps[i].name, C_VIOLET);
	text_fit(U(x0 + cw / 2), U(y0 + 2 * ICON_R + 30), F_SANS, U(NAME_PT), C_FG, AL_CENTER,
		 apps[i].name, U(cw - 10));
}

static void draw_home(void)
{
	time_t t = time(NULL);
	struct tm tm;
	localtime_r(&t, &tm);
	char hm[16], date[64];
	strftime(hm, sizeof(hm), "%H:%M", &tm);
	strftime(date, sizeof(date), "%A, %-d %B", &tm);
	text(W / 2, U(150), F_BOLD, U(76), C_FG, AL_CENTER, hm);
	text(W / 2, U(190), F_SANS, U(16), C_INFO, AL_CENTER, date);

	double cw = cell_w(), x0 = (lw - ndock * cw) / 2, y0 = dock_y();
	fill(U(MARGIN + 30), U(y0 - 22), U(lw - 2 * MARGIN - 60), U(1) ? U(1) : 1, C_LINE);
	text(W / 2, U(y0 - 36), F_SANS, U(12), C_INFO, AL_CENTER, "swipe up for apps");
	for (int k = 0; k < ndock; k++)
		draw_app(dock[k], x0 + k * cw, y0);
}

static void draw_drawer(void)
{
	text(U(MARGIN + 6), U(78), F_BOLD, U(26), C_FG, AL_LEFT, "Apps");
	double cw = cell_w();
	int clip = U(DRAWER_Y - 12);
	for (int i = 0; i < napps; i++) {
		double x0 = MARGIN + (i % COLS) * cw, y0 = DRAWER_Y + (i / COLS) * ROW_H - scroll;
		if (U(y0) < clip || U(y0) > H)
			continue;
		draw_app(i, x0, y0);
	}
	if (!napps)
		text(W / 2, U(DRAWER_Y + 40), F_SANS, U(15), C_INFO, AL_CENTER, "no apps found");
}

static void draw_recents(void)
{
	text(U(MARGIN + 6), U(78), F_BOLD, U(26), C_FG, AL_LEFT, "Running");
	if (!ntops) {
		text(W / 2, U(LIST_Y + 60), F_SANS, U(15), C_INFO, AL_CENTER, "nothing running");
		return;
	}
	for (int i = 0; i < ntops; i++) {
		double y0 = LIST_Y + i * (CARD_H + CARD_GAP);
		double dx = (drag_h && i == pressed) ? t_x - t_x0 : 0;
		unsigned fade = dx ? (unsigned)fmin(200, fabs(dx) * 1.6) : 0;
		uint32_t card = mix(C_CARD, C_BG, fade);
		rrect(U(MARGIN + dx), U(y0), U(lw - 2 * MARGIN), U(CARD_H), U(16),
		      i == pressed && !drag_h ? mix(C_CARD, C_LINE, 160) : card);
		const char *name = tops[i].title && *tops[i].title ? tops[i].title :
				   tops[i].app_id ? tops[i].app_id : "?";
		struct app *app = app_for(tops[i].app_id);
		draw_icon(MARGIN + dx + 18 + ICON_R, y0 + CARD_H / 2.0,
			  app ? app->icon : tops[i].app_id,
			  app ? app->name : tops[i].app_id && *tops[i].app_id ? tops[i].app_id : name,
			  tops[i].active ? C_VIOLET : C_INFO);
		int tx = U(MARGIN + dx + 36 + 2 * ICON_R);
		text_fit(tx, U(y0 + CARD_H / 2.0 - 4), F_BOLD, U(16), C_FG, AL_LEFT, name,
			 U(lw - 2 * MARGIN - 60 - 2 * ICON_R));
		if (tops[i].app_id)
			text_fit(tx, U(y0 + CARD_H / 2.0 + 18), F_SANS, U(12), C_INFO, AL_LEFT,
				 tops[i].app_id, U(lw - 2 * MARGIN - 60 - 2 * ICON_R));
	}
	double cy = LIST_Y + ntops * (CARD_H + CARD_GAP) + 10;
	rrect(U(lw / 2.0 - 70), U(cy), U(140), U(44), U(22), pressed == 1000 ? C_LINE : C_CARD);
	text(W / 2, U(cy + 28), F_SANS, U(14), C_FG, AL_CENTER, "Close all");
}

static void draw(void)
{
	if (!configured || lw <= 0 || lh <= 0)
		return;
	struct buffer *b = get_buffer(lw * scale, lh * scale);
	if (!b) { dirty = true; return; }	/* both in use: redraw on release */
	px = b->data;
	W = b->w;
	H = b->h;

	fill(0, 0, W, H, C_BG);
	switch (mode) {
	case HOME: draw_home(); break;
	case DRAWER: draw_drawer(); break;
	case RECENTS: draw_recents(); break;
	}

	wl_surface_set_buffer_scale(surface, scale);
	wl_surface_attach(surface, b->wl, 0, 0);
	wl_surface_damage_buffer(surface, 0, 0, W, H);
	wl_surface_commit(surface);
	b->busy = true;
	dirty = false;
}

/* ---- layer surface ---- */

static void layer_configure(void *data, struct zwlr_layer_surface_v1 *l, uint32_t serial,
			    uint32_t w, uint32_t h)
{
	zwlr_layer_surface_v1_ack_configure(l, serial);
	lw = w;
	lh = h;
	configured = true;
	dirty = true;
}

static void layer_closed(void *data, struct zwlr_layer_surface_v1 *l)
{
	exit(0);
}

static const struct zwlr_layer_surface_v1_listener layer_listener = { layer_configure, layer_closed };

static void surface_enter(void *d, struct wl_surface *s, struct wl_output *o) {}
static void surface_leave(void *d, struct wl_surface *s, struct wl_output *o) {}
static void surface_preferred_scale(void *d, struct wl_surface *s, int32_t f)
{
	if (f > 0 && f != scale) {
		scale = f;
		glyphs_flush();
		icons_flush();
		dirty = true;
	}
}
static void surface_preferred_transform(void *d, struct wl_surface *s, uint32_t t) {}
static const struct wl_surface_listener surface_listener = {
	surface_enter, surface_leave, surface_preferred_scale, surface_preferred_transform,
};

/* ---- running apps (wlr-foreign-toplevel) ---- */

static struct top *top_of(struct zwlr_foreign_toplevel_handle_v1 *h)
{
	for (int i = 0; i < ntops; i++)
		if (tops[i].h == h) return &tops[i];
	return NULL;
}

static void ftl_title(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, const char *t)
{
	struct top *tp = top_of(h);
	if (tp) { free(tp->title); tp->title = strdup(t); dirty = true; }
}

static void ftl_app_id(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, const char *a)
{
	struct top *tp = top_of(h);
	if (tp) { free(tp->app_id); tp->app_id = strdup(a); dirty = true; }
}

static void ftl_output_enter(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_output *o) {}
static void ftl_output_leave(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_output *o) {}

static void ftl_state(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_array *st)
{
	struct top *tp = top_of(h);
	if (!tp) return;
	bool active = false;
	uint32_t *e;
	wl_array_for_each(e, st)
		if (*e == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED) active = true;
	if (active && !tp->active)
		tp->last_active = ++active_clock;
	tp->active = active;
}

static void ftl_done(void *d, struct zwlr_foreign_toplevel_handle_v1 *h)
{
	qsort(tops, ntops, sizeof(*tops), top_cmp);
	dirty = true;
}

static void ftl_closed(void *d, struct zwlr_foreign_toplevel_handle_v1 *h)
{
	for (int i = 0; i < ntops; i++)
		if (tops[i].h == h) {
			free(tops[i].title);
			free(tops[i].app_id);
			memmove(&tops[i], &tops[i + 1], (ntops - i - 1) * sizeof(*tops));
			ntops--;
			break;
		}
	zwlr_foreign_toplevel_handle_v1_destroy(h);
	pressed = -1;
	dirty = true;
}

static void ftl_parent(void *d, struct zwlr_foreign_toplevel_handle_v1 *h,
		       struct zwlr_foreign_toplevel_handle_v1 *p) {}

static const struct zwlr_foreign_toplevel_handle_v1_listener ftl_listener = {
	ftl_title, ftl_app_id, ftl_output_enter, ftl_output_leave, ftl_state, ftl_done,
	ftl_closed, ftl_parent,
};

static void ftl_toplevel(void *d, struct zwlr_foreign_toplevel_manager_v1 *m,
			 struct zwlr_foreign_toplevel_handle_v1 *h)
{
	tops = realloc(tops, (ntops + 1) * sizeof(*tops));
	tops[ntops++] = (struct top){ .h = h, .last_active = ++active_clock };
	zwlr_foreign_toplevel_handle_v1_add_listener(h, &ftl_listener, NULL);
}

static void ftl_finished(void *d, struct zwlr_foreign_toplevel_manager_v1 *m) {}

static const struct zwlr_foreign_toplevel_manager_v1_listener ftl_mgr_listener = {
	ftl_toplevel, ftl_finished,
};

/* ---- touch ---- */

static void tap(int i)
{
	switch (mode) {
	case HOME:
	case DRAWER:
		launch(&apps[i]);
		if (mode == DRAWER)
			set_mode(HOME);		/* come back to home, not the drawer */
		break;
	case RECENTS:
		if (i == 1000) {
			for (int k = 0; k < ntops; k++)
				zwlr_foreign_toplevel_handle_v1_close(tops[k].h);
		} else if (seat) {
			zwlr_foreign_toplevel_handle_v1_activate(tops[i].h, seat);
			set_mode(HOME);
		}
		break;
	}
}

static void touch_down(void *d, struct wl_touch *t, uint32_t serial, uint32_t time,
		       struct wl_surface *s, int32_t id, wl_fixed_t x, wl_fixed_t y)
{
	if (touch_id >= 0)
		return;
	touch_id = id;
	t_x0 = t_x = wl_fixed_to_double(x);
	t_y0 = t_y = wl_fixed_to_double(y);
	scroll0 = scroll;
	dragging = drag_h = false;
	pressed = hit(t_x0, t_y0);
	if (pressed >= 0)
		dirty = true;
}

static void touch_motion(void *d, struct wl_touch *t, uint32_t time, int32_t id,
			 wl_fixed_t x, wl_fixed_t y)
{
	if (id != touch_id)
		return;
	t_x = wl_fixed_to_double(x);
	t_y = wl_fixed_to_double(y);
	double dx = t_x - t_x0, dy = t_y - t_y0;
	if (!dragging && (fabs(dx) > TAP_SLOP || fabs(dy) > TAP_SLOP)) {
		dragging = true;
		/* sideways on a recents card = dismiss drag; else drop the press */
		drag_h = mode == RECENTS && pressed >= 0 && pressed < 1000 && fabs(dx) > fabs(dy);
		if (!drag_h && pressed >= 0) {
			pressed = -1;
			dirty = true;
		}
	}
	/* redraw only when the picture changes: each frame is a full repaint */
	if (dragging && mode == DRAWER) {
		double sc = scroll0 - dy;
		int m = max_scroll();
		sc = sc < 0 ? 0 : sc > m ? m : sc;
		if ((int)(sc * scale) != (int)(scroll * scale)) {
			scroll = sc;
			dirty = true;
		}
	}
	if (drag_h)
		dirty = true;
}

static void touch_up(void *d, struct wl_touch *t, uint32_t serial, uint32_t time, int32_t id)
{
	if (id != touch_id)
		return;
	touch_id = -1;
	double dx = t_x - t_x0, dy = t_y - t_y0;
	if (!dragging) {
		if (pressed >= 0)
			tap(pressed);
	} else if (drag_h) {
		if (fabs(dx) >= DISMISS && pressed >= 0 && pressed < ntops)
			zwlr_foreign_toplevel_handle_v1_close(tops[pressed].h);
	} else if (mode == HOME && -dy >= OPEN_DIST && fabs(dy) > fabs(dx)) {
		set_mode(DRAWER);
	} else if (mode == DRAWER && scroll0 <= 0 && dy >= OPEN_DIST && fabs(dy) > fabs(dx)) {
		set_mode(HOME);
	} else if (mode == RECENTS && fabs(dy) >= OPEN_DIST && fabs(dy) > fabs(dx)) {
		set_mode(HOME);
	}
	pressed = -1;
	drag_h = false;
	dirty = true;
}

static void touch_frame(void *d, struct wl_touch *t) {}
static void touch_cancel(void *d, struct wl_touch *t)
{
	touch_id = -1;
	pressed = -1;
	drag_h = false;
	dirty = true;
}
static void touch_shape(void *d, struct wl_touch *t, int32_t id, wl_fixed_t a, wl_fixed_t b) {}
static void touch_orientation(void *d, struct wl_touch *t, int32_t id, wl_fixed_t o) {}
static const struct wl_touch_listener touch_listener = {
	touch_down, touch_up, touch_motion, touch_frame, touch_cancel, touch_shape, touch_orientation,
};

static void seat_caps(void *d, struct wl_seat *s, uint32_t caps)
{
	if ((caps & WL_SEAT_CAPABILITY_TOUCH) && !touch) {
		touch = wl_seat_get_touch(s);
		wl_touch_add_listener(touch, &touch_listener, NULL);
	} else if (!(caps & WL_SEAT_CAPABILITY_TOUCH) && touch) {
		wl_touch_release(touch);
		touch = NULL;
	}
}
static void seat_name(void *d, struct wl_seat *s, const char *n) {}
static const struct wl_seat_listener seat_listener = { seat_caps, seat_name };

static void global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, wl_compositor_interface.name))
		compositor = wl_registry_bind(r, name, &wl_compositor_interface, ver < 6 ? ver : 6);
	else if (!strcmp(iface, wl_shm_interface.name))
		shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, wl_seat_interface.name) && !seat) {
		seat = wl_registry_bind(r, name, &wl_seat_interface, ver < 7 ? ver : 7);
		wl_seat_add_listener(seat, &seat_listener, NULL);
	} else if (!strcmp(iface, zwlr_layer_shell_v1_interface.name))
		layer_shell = wl_registry_bind(r, name, &zwlr_layer_shell_v1_interface, ver < 4 ? ver : 4);
	else if (!strcmp(iface, zwlr_foreign_toplevel_manager_v1_interface.name)) {
		ftl_mgr = wl_registry_bind(r, name, &zwlr_foreign_toplevel_manager_v1_interface,
					   ver < 3 ? ver : 3);
		zwlr_foreign_toplevel_manager_v1_add_listener(ftl_mgr, &ftl_mgr_listener, NULL);
	}
}
static void global_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener registry_listener = { global, global_remove };

/* Fires at every minute boundary, for the clock. */
static int minute_timer(void)
{
	int fd = timerfd_create(CLOCK_REALTIME, TFD_CLOEXEC);
	struct itimerspec its = { .it_interval = { 60, 0 } };
	its.it_value.tv_sec = (time(NULL) / 60 + 1) * 60;
	timerfd_settime(fd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &its, NULL);
	return fd;
}

int main(void)
{
	signal(SIGCHLD, SIG_IGN);
	sigset_t sigs;
	sigemptyset(&sigs);
	sigaddset(&sigs, SIGUSR1);
	sigaddset(&sigs, SIGUSR2);
	sigprocmask(SIG_BLOCK, &sigs, NULL);
	int sfd = signalfd(-1, &sigs, SFD_CLOEXEC);

	load_fonts();
	load_apps();
	load_dock();
	/* IOLITE_HOME_VIEW=home|drawer|recents: a preview over everything, for development */
	const char *v = getenv("IOLITE_HOME_VIEW");
	if (v && !strcmp(v, "drawer")) mode = DRAWER;
	else if (v && !strcmp(v, "recents")) mode = RECENTS;

	display = wl_display_connect(NULL);
	if (!display) {
		fprintf(stderr, "iolite-home: no wayland display\n");
		return 1;
	}
	struct wl_registry *reg = wl_display_get_registry(display);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(display);
	if (!compositor || !shm || !layer_shell) {
		fprintf(stderr, "iolite-home: compositor lacks wl_shm or layer-shell\n");
		return 1;
	}

	surface = wl_compositor_create_surface(compositor);
	wl_surface_add_listener(surface, &surface_listener, NULL);
	layer = zwlr_layer_shell_v1_get_layer_surface(layer_shell, surface, NULL,
		v ? ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY : ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM, "iolite-home");
	zwlr_layer_surface_v1_set_anchor(layer,
		ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
		ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
	zwlr_layer_surface_v1_set_size(layer, 0, 0);
	zwlr_layer_surface_v1_add_listener(layer, &layer_listener, NULL);
	wl_surface_commit(surface);
	wl_display_roundtrip(display);

	int tfd = minute_timer();
	struct pollfd fds[3] = {
		{ wl_display_get_fd(display), POLLIN, 0 },
		{ tfd, POLLIN, 0 },
		{ sfd, POLLIN, 0 },
	};
	for (;;) {
		if (dirty)
			draw();
		while (wl_display_prepare_read(display) != 0)
			wl_display_dispatch_pending(display);
		wl_display_flush(display);
		if (poll(fds, 3, -1) < 0 && errno != EINTR) {
			wl_display_cancel_read(display);
			break;
		}
		if (fds[0].revents & POLLIN) {
			if (wl_display_read_events(display) < 0)
				break;
		} else {
			wl_display_cancel_read(display);
		}
		if (wl_display_dispatch_pending(display) < 0)
			break;
		if (fds[1].revents & POLLIN) {
			uint64_t n;
			if (read(tfd, &n, sizeof(n)) < 0 && errno == ECANCELED) {
				close(tfd);			/* clock was set: re-arm */
				tfd = fds[1].fd = minute_timer();
			}
			load_apps();			/* pick up new installs too */
			load_dock();
			dirty = true;
		}
		if (fds[2].revents & POLLIN) {
			struct signalfd_siginfo si;
			if (read(sfd, &si, sizeof(si)) == sizeof(si))
				set_mode(si.ssi_signo == SIGUSR1 ? RECENTS : HOME);
		}
	}
	return 0;
}
