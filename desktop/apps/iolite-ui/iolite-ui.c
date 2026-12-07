/*
 * iolite-ui: the on-panel iolite screen for the Note10+ (d2s).
 *
 * Two tabs: "status" (the READY screen with live system info) and
 * "performance" (task-manager style graphs: CPU total + per core, memory,
 * GPU load, network, temperatures).  Switch tabs with Volume Up/Down or by
 * tapping the tab bar (any touchscreen that reports ABS_MT/ABS_X positions).
 *
 * Draws into a private buffer and copies it to /dev/fb0 (simpledrm fbdev),
 * then FBIOPAN_DISPLAY so the shadow buffer is flushed to the panel.
 *
 * usage: iolite-ui [--tab status|performance] [--once]
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../../../third_party/stb_truetype.h"

#define W 1440
#define H 3040
#define HIST 120		/* samples kept per graph (1 per second) */
#define MAXCPU 16
#define MAXIN 16

/* palette (same as the splash screens) */
#define C_BG     0x000000
#define C_FG     0xe9e6df
#define C_INFO   0x8a909a
#define C_FOOT   0x5a606a
#define C_LINE   0x1d2026
#define C_CARD   0x0c0d10
#define C_VIOLET 0x7b6cf0
#define C_AMBER  0xf0a030
#define C_TEAL   0x4fc3a8
#define C_ROSE   0xe0607a

static uint32_t px[W * H];

/* ---------------------------------------------------------------- drawing */

static inline uint32_t mix(uint32_t a, uint32_t b, unsigned t /* 0..255 of b */)
{
	unsigned r = ((a >> 16 & 255) * (255 - t) + (b >> 16 & 255) * t) / 255;
	unsigned g = ((a >> 8 & 255) * (255 - t) + (b >> 8 & 255) * t) / 255;
	unsigned bl = ((a & 255) * (255 - t) + (b & 255) * t) / 255;
	return r << 16 | g << 8 | bl;
}

static inline void blend(int x, int y, uint32_t c, unsigned a)
{
	if ((unsigned)x >= W || (unsigned)y >= H || !a)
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

/* rounded rectangle with antialiased corners */
static void rrect(int x, int y, int w, int h, int r, uint32_t c)
{
	for (int j = 0; j < h; j++) {
		for (int i = 0; i < w; i++) {
			float dx = 0, dy = 0;
			if (i < r) dx = r - i - 0.5f; else if (i >= w - r) dx = i - (w - r) + 0.5f;
			if (j < r) dy = r - j - 0.5f; else if (j >= h - r) dy = j - (h - r) + 0.5f;
			if (dx > 0 && dy > 0) {
				float d = sqrtf(dx * dx + dy * dy) - r;
				if (d >= 0.5f) continue;
				blend(x + i, y + j, c, d <= -0.5f ? 255 : (unsigned)((0.5f - d) * 255));
			} else {
				px[(y + j) * W + x + i] = c;
			}
		}
	}
}

/* antialiased ring (the iolite mark) */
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

static void disc(float cx, float cy, float r, uint32_t c)
{
	int x0 = (int)(cx - r - 1), x1 = (int)(cx + r + 1), y0 = (int)(cy - r - 1), y1 = (int)(cy + r + 1);
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++) {
			float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy)) - r;
			if (d < 0.5f)
				blend(x, y, c, d <= -0.5f ? 255 : (unsigned)((0.5f - d) * 255));
		}
}

/* ------------------------------------------------------------------ text */

enum { F_SANS, F_BOLD, F_MONO, NFONT };
static const char *font_path[NFONT] = {
	"/usr/share/fonts/TTF/DejaVuSans.ttf",
	"/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
	"/usr/share/fonts/TTF/DejaVuSansMono.ttf",
};
static stbtt_fontinfo font[NFONT];
static unsigned char *font_data[NFONT];

struct glyph { int font, size, cp, w, h, xoff, yoff, adv; unsigned char *bmp; };
static struct glyph *gcache;
static int gcount, gcap;

static int load_fonts(void)
{
	for (int i = 0; i < NFONT; i++) {
		FILE *f = fopen(font_path[i], "rb");
		if (!f) { perror(font_path[i]); return -1; }
		fseek(f, 0, SEEK_END);
		long n = ftell(f);
		rewind(f);
		font_data[i] = malloc(n);
		if (fread(font_data[i], 1, n, f) != (size_t)n) { fclose(f); return -1; }
		fclose(f);
		if (!stbtt_InitFont(&font[i], font_data[i], 0)) return -1;
	}
	return 0;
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
	float s = stbtt_ScaleForPixelHeight(&font[fi], size);
	int adv, lsb;
	stbtt_GetCodepointHMetrics(&font[fi], cp, &adv, &lsb);
	g->font = fi; g->size = size; g->cp = cp;
	g->adv = (int)lroundf(adv * s);
	g->bmp = stbtt_GetCodepointBitmap(&font[fi], s, s, cp, &g->w, &g->h, &g->xoff, &g->yoff);
	return g;
}

/* decode one UTF-8 codepoint */
static int utf8(const char **p)
{
	const unsigned char *s = (const unsigned char *)*p;
	int c = *s++;
	if (c >= 0xf0) { c = (c & 7) << 18 | (s[0] & 63) << 12 | (s[1] & 63) << 6 | (s[2] & 63); s += 3; }
	else if (c >= 0xe0) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; }
	else if (c >= 0xc0) { c = (c & 31) << 6 | (s[0] & 63); s += 1; }
	*p = (const char *)s;
	return c;
}

static int text_w(int fi, int size, const char *t, int spacing)
{
	int w = 0, n = 0;
	while (*t) { w += glyph(fi, size, utf8(&t))->adv; n++; }
	return w + (n > 1 ? spacing * (n - 1) : 0);
}

enum { AL_LEFT, AL_CENTER, AL_RIGHT };
/* y is the baseline */
static int text(int x, int y, int fi, int size, uint32_t c, int align, int spacing, const char *t)
{
	if (align == AL_CENTER) x -= text_w(fi, size, t, spacing) / 2;
	else if (align == AL_RIGHT) x -= text_w(fi, size, t, spacing);
	while (*t) {
		struct glyph *g = glyph(fi, size, utf8(&t));
		for (int j = 0; j < g->h; j++)
			for (int i = 0; i < g->w; i++)
				blend(x + g->xoff + i, y + g->yoff + j, c, g->bmp[j * g->w + i]);
		x += g->adv + spacing;
	}
	return x;
}

static int textf(int x, int y, int fi, int size, uint32_t c, int align, const char *fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	return text(x, y, fi, size, c, align, 0, buf);
}

/* ----------------------------------------------------------------- stats */

static char *slurp(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY);
	if (fd < 0) { buf[0] = 0; return NULL; }
	ssize_t r = read(fd, buf, n - 1);
	close(fd);
	buf[r > 0 ? r : 0] = 0;
	return r > 0 ? buf : NULL;
}

static long long read_ll(const char *path, long long def)
{
	char b[64];
	return slurp(path, b, sizeof(b)) ? atoll(b) : def;
}

struct hist { float v[HIST]; int n; };
static void push(struct hist *h, float v)
{
	memmove(h->v, h->v + 1, (HIST - 1) * sizeof(float));
	h->v[HIST - 1] = v;
	if (h->n < HIST) h->n++;
}

static int ncpu;
static unsigned long long cpu_prev[MAXCPU + 1][2];	/* busy, total */
static float cpu_now[MAXCPU + 1];			/* [0] = all */
static struct hist h_cpu, h_mem, h_gpu, h_rx, h_tx;
static double mem_used, mem_total;			/* GiB */
static float gpu_busy = -1;
static unsigned long long gpu_prev_ns;
static double gpu_prev_t;
static unsigned long long net_prev[2];
static double net_rate[2];				/* bytes/s */
static char netif[32];

static double now_s(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void sample_cpu(void)
{
	static char buf[8192];
	if (!slurp("/proc/stat", buf, sizeof(buf))) return;
	char *line = buf;
	while (line && !strncmp(line, "cpu", 3)) {
		int idx = 0;
		char *p = line + 3;
		if (isdigit((unsigned char)*p)) idx = atoi(p) + 1;
		while (*p && *p != ' ') p++;
		unsigned long long f[10] = {0}, tot = 0;
		for (int i = 0; i < 10; i++) { f[i] = strtoull(p, &p, 10); tot += f[i]; }
		unsigned long long idle = f[3] + f[4];
		if (idx <= MAXCPU) {
			if (idx > ncpu) ncpu = idx;
			unsigned long long dt = tot - cpu_prev[idx][1], db = (tot - idle) - cpu_prev[idx][0];
			cpu_now[idx] = (cpu_prev[idx][1] && dt) ? 100.0f * db / dt : 0;
			cpu_prev[idx][0] = tot - idle;
			cpu_prev[idx][1] = tot;
		}
		line = strchr(line, '\n');
		if (line) line++;
	}
	push(&h_cpu, cpu_now[0]);
}

static void sample_mem(void)
{
	static char buf[4096];
	if (!slurp("/proc/meminfo", buf, sizeof(buf))) return;
	long long total = 0, avail = 0;
	char *p;
	if ((p = strstr(buf, "MemTotal:"))) total = atoll(p + 9);
	if ((p = strstr(buf, "MemAvailable:"))) avail = atoll(p + 13);
	mem_total = total / 1048576.0;
	mem_used = (total - avail) / 1048576.0;
	push(&h_mem, total ? 100.0 * (total - avail) / total : 0);
}

/*
 * GPU busy time from DRM fdinfo (needs panfrost "profiling" on).  Sum the
 * per-client engine time over all open panfrost clients, deduplicated by
 * drm-client-id, and turn the delta into a percentage of wall time.
 */
static unsigned long long gpu_engine_ns(int *clients)
{
	static char buf[4096];
	unsigned long long sum = 0, seen[64];
	int nseen = 0;
	DIR *proc = opendir("/proc");
	struct dirent *pe;
	*clients = 0;
	if (!proc) return 0;
	while ((pe = readdir(proc))) {
		if (!isdigit((unsigned char)pe->d_name[0])) continue;
		char path[300];
		snprintf(path, sizeof(path), "/proc/%s/fdinfo", pe->d_name);
		DIR *fdi = opendir(path);
		if (!fdi) continue;
		struct dirent *fe;
		while ((fe = readdir(fdi))) {
			if (fe->d_name[0] == '.') continue;
			char fp[600];
			snprintf(fp, sizeof(fp), "%s/%s", path, fe->d_name);
			if (!slurp(fp, buf, sizeof(buf)) || !strstr(buf, "drm-driver:\tpanfrost")) continue;
			char *c = strstr(buf, "drm-client-id:");
			unsigned long long id = c ? strtoull(c + 14, NULL, 10) : 0;
			int dup = 0;
			for (int i = 0; i < nseen; i++) dup |= seen[i] == id;
			if (dup) continue;
			if (nseen < 64) seen[nseen++] = id;
			(*clients)++;
			/* fragment and vertex-tiler run concurrently; take the larger */
			unsigned long long fr = 0, vt = 0;
			if ((c = strstr(buf, "drm-engine-fragment:"))) fr = strtoull(c + 20, NULL, 10);
			if ((c = strstr(buf, "drm-engine-vertex-tiler:"))) vt = strtoull(c + 24, NULL, 10);
			sum += fr > vt ? fr : vt;
		}
		closedir(fdi);
	}
	closedir(proc);
	return sum;
}

static int gpu_clients;
static void sample_gpu(void)
{
	double t = now_s();
	unsigned long long ns = gpu_engine_ns(&gpu_clients);
	if (gpu_prev_t > 0 && ns >= gpu_prev_ns) {
		float b = (ns - gpu_prev_ns) / ((t - gpu_prev_t) * 1e9) * 100.0f;
		gpu_busy = b > 100 ? 100 : b;
	} else {
		gpu_busy = 0;	/* a client went away: restart the delta */
	}
	gpu_prev_ns = ns;
	gpu_prev_t = t;
	push(&h_gpu, gpu_busy);
}

static void pick_netif(void)
{
	DIR *d = opendir("/sys/class/net");
	struct dirent *e;
	netif[0] = 0;
	if (!d) return;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.' && strcmp(e->d_name, "lo") &&
		    (!netif[0] || !strncmp(e->d_name, "usb", 3)))
			snprintf(netif, sizeof(netif), "%s", e->d_name);
	closedir(d);
}

static void sample_net(void)
{
	char p[128];
	unsigned long long v[2];
	if (!netif[0]) pick_netif();
	for (int i = 0; i < 2; i++) {
		snprintf(p, sizeof(p), "/sys/class/net/%s/statistics/%s_bytes", netif, i ? "tx" : "rx");
		v[i] = read_ll(p, 0);
		net_rate[i] = net_prev[i] && v[i] >= net_prev[i] ? (double)(v[i] - net_prev[i]) : 0;
		net_prev[i] = v[i];
	}
	push(&h_rx, net_rate[0]);
	push(&h_tx, net_rate[1]);
}

static void sample_all(void)
{
	sample_cpu();
	sample_mem();
	sample_gpu();
	sample_net();
}

static void gpu_enable_profiling(void)
{
	DIR *d = opendir("/sys/bus/platform/drivers/panfrost");
	struct dirent *e;
	if (!d) return;
	while ((e = readdir(d))) {
		char p[300];
		snprintf(p, sizeof(p), "/sys/bus/platform/drivers/panfrost/%s/profiling", e->d_name);
		int fd = open(p, O_WRONLY);
		if (fd >= 0) { if (write(fd, "1", 1) < 0) {} close(fd); }
	}
	closedir(d);
}

/* ------------------------------------------------------------------ info */

static const char *human_rate(double b, char *out)
{
	if (b >= 1048576) sprintf(out, "%.1f MB/s", b / 1048576);
	else if (b >= 1024) sprintf(out, "%.0f kB/s", b / 1024);
	else sprintf(out, "%.0f B/s", b);
	return out;
}

static void uptime_str(char *out)
{
	char b[64];
	double up = slurp("/proc/uptime", b, sizeof(b)) ? atof(b) : 0;
	int u = (int)up;
	if (u >= 86400) sprintf(out, "%dd %dh", u / 86400, u % 86400 / 3600);
	else if (u >= 3600) sprintf(out, "%dh %dm", u / 3600, u % 3600 / 60);
	else sprintf(out, "%dm %ds", u / 60, u % 60);
}

static void kv(const char *file, const char *key, char *out, size_t n)
{
	char buf[2048];
	out[0] = 0;
	if (!slurp(file, buf, sizeof(buf))) return;
	char *p = strstr(buf, key);
	if (!p) return;
	p += strlen(key);
	if (*p == '"') p++;
	size_t i = 0;
	while (p[i] && p[i] != '\n' && p[i] != '"' && i < n - 1) { out[i] = p[i]; i++; }
	out[i] = 0;
}

static int zone_temp(int i, char *type, size_t n)
{
	char p[96];
	snprintf(p, sizeof(p), "/sys/class/thermal/thermal_zone%d/type", i);
	if (!slurp(p, type, n)) return INT32_MIN;
	type[strcspn(type, "\n")] = 0;
	snprintf(p, sizeof(p), "/sys/class/thermal/thermal_zone%d/temp", i);
	return (int)read_ll(p, INT32_MIN);
}

static const char *root_source(char *out)
{
	char buf[8192];
	strcpy(out, "?");
	if (!slurp("/proc/mounts", buf, sizeof(buf))) return out;
	for (char *l = buf; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
		char dev[128], mnt[128];
		if (sscanf(l, "%127s %127s", dev, mnt) == 2 && !strcmp(mnt, "/")) {
			if (strstr(dev, "nbd")) strcpy(out, "nbd from pc 172.16.42.2");
			else if (!strcmp(dev, "overlay")) strcpy(out, "snapshot (temporary, changes discarded)");
			else if (!strncmp(dev, "/dev/sda", 8)) snprintf(out, 128, "phone ufs (userdata, %s)", dev + 5);
			else snprintf(out, 128, "%s", dev);
			break;
		}
	}
	return out;
}

/* ----------------------------------------------------------------- layout */

enum { TAB_STATUS, TAB_PERF, NTAB };
static const char *tab_name[NTAB] = { "status", "performance" };
static int tab = TAB_STATUS;

#define MX 90			/* side margin */
#define TAB_Y 250
#define TAB_H 130

static void header(void)
{
	char t[16];
	time_t now = time(NULL);
	strftime(t, sizeof(t), "%H:%M", localtime(&now));
	ring(MX + 30, 160, 22, 9, C_VIOLET);
	text(MX + 80, 178, F_SANS, 52, C_FG, AL_LEFT, 4, "iolite");
	text(W - MX, 178, F_MONO, 48, C_INFO, AL_RIGHT, 0, t);

	/* tab bar: two equal segments in a rounded track */
	int x = MX, w = W - 2 * MX, seg = w / NTAB;
	rrect(x, TAB_Y, w, TAB_H, TAB_H / 2, C_CARD);
	for (int i = 0; i < NTAB; i++) {
		int sx = x + i * seg;
		if (i == tab)
			rrect(sx + 10, TAB_Y + 10, seg - 20, TAB_H - 20, (TAB_H - 20) / 2, C_VIOLET);
		text(sx + seg / 2, TAB_Y + TAB_H / 2 + 17, F_SANS, 48, i == tab ? 0x0a0a0f : C_INFO,
		     AL_CENTER, 2, tab_name[i]);
	}
}

static void footer(const char *hint)
{
	text(W / 2, H - 110, F_MONO, 38, C_FOOT, AL_CENTER, 0, hint);
}

static void draw_status(void)
{
	char a[160], b[160], osname[96], ver[64], build[64], root[128], up[32];
	struct utsname u;
	uname(&u);
	ring(W / 2, 1000, 118, 26, C_VIOLET);
	text(W / 2, 1300, F_SANS, 112, C_FG, AL_CENTER, 10, "iolite");
	text(W / 2 + 11, 1530, F_BOLD, 72, C_VIOLET, AL_CENTER, 22, "READY");

	kv("/etc/iolite-release", "IOLITE_VERSION=", ver, sizeof(ver));
	kv("/etc/iolite-release", "IOLITE_BUILD=", build, sizeof(build));
	kv("/etc/os-release", "PRETTY_NAME=", osname, sizeof(osname));
	for (char *p = osname; *p; p++) *p = tolower((unsigned char)*p);
	char tz[64];
	int t = zone_temp(0, tz, sizeof(tz));
	char tbuf[32] = "";
	if (t != INT32_MIN) snprintf(tbuf, sizeof(tbuf), " · %d°C", t / 1000);
	uptime_str(up);

	const char *lines[8];
	char l0[160], l1[160], l3[160], l4[160], l6[160], l7[160];
	snprintf(l0, sizeof(l0), "iolite %s · %s", ver[0] ? ver : "?", build[0] ? build : "?");
	snprintf(l1, sizeof(l1), "linux %s", u.release);
	snprintf(l3, sizeof(l3), "%d cpu · %.1f/%.1f GiB%s", ncpu, mem_used, mem_total, tbuf);
	snprintf(l4, sizeof(l4), "%s", access("/sys/bus/platform/drivers/panfrost", F_OK) ? "no gpu" : "mali-g76 mc12 (panfrost)");
	snprintf(l6, sizeof(l6), "usb 172.16.42.1 · %s", u.nodename);
	snprintf(l7, sizeof(l7), "up %s", up);
	snprintf(a, sizeof(a), "root: %s", root_source(root));
	(void)b;
	lines[0] = l0; lines[1] = l1; lines[2] = osname[0] ? osname : "arch linux arm";
	lines[3] = l3; lines[4] = l4; lines[5] = a; lines[6] = l6; lines[7] = l7;
	for (int i = 0; i < 8; i++)
		text(W / 2, 1730 + i * 76, F_MONO, 44, C_INFO, AL_CENTER, 0, lines[i]);
}

/* filled line graph of h (values 0..maxv) in the box */
static void graph(int x, int y, int w, int h, const struct hist *hs, float maxv, uint32_t c)
{
	rrect(x, y, w, h, 28, C_CARD);
	int pad = 24, gx = x + pad, gy = y + pad, gw = w - 2 * pad, gh = h - 2 * pad;
	for (int q = 1; q < 4; q++)
		fill(gx, gy + gh * q / 4, gw, 2, C_LINE);
	if (hs->n < 2 || maxv <= 0) return;
	float step = (float)gw / (HIST - 1);
	int first = HIST - hs->n;
	float py = -1;
	for (int i = (int)(first * step); i < gw; i++) {
		float fi = i / step;
		int i0 = (int)fi;
		if (i0 >= HIST - 1) i0 = HIST - 2;
		if (i0 < first) continue;
		float t = fi - i0, v = hs->v[i0] * (1 - t) + hs->v[i0 + 1] * t;
		if (v < 0) v = 0;
		if (v > maxv) v = maxv;
		float yy = gy + gh - v / maxv * gh;
		for (int yy2 = (int)yy; yy2 < gy + gh; yy2++)
			blend(gx + i, yy2, c, 60);
		/* line: discs along the curve, filling vertical gaps */
		if (py < 0) py = yy;
		float lo = py < yy ? py : yy, hi = py < yy ? yy : py;
		for (float s = lo; s <= hi; s += 1.5f) disc(gx + i, s, 3.2f, c);
		disc(gx + i, yy, 3.2f, c);
		py = yy;
	}
}

static void section_title(int y, const char *title, uint32_t dot, const char *big, const char *sub)
{
	disc(MX + 14, y - 16, 12, dot);
	text(MX + 44, y, F_SANS, 46, C_INFO, AL_LEFT, 2, title);
	if (sub) text(W - MX, y, F_MONO, 38, C_FOOT, AL_RIGHT, 0, sub);
	if (big) text(MX, y + 108, F_SANS, 92, C_FG, AL_LEFT, 0, big);
}

static void draw_perf(void)
{
	char big[64], sub[96], r1[32], r2[32];
	int y = 500;

	/* CPU */
	snprintf(big, sizeof(big), "%.0f%%", cpu_now[0]);
	double load[3] = {0};
	char lb[128];
	if (slurp("/proc/loadavg", lb, sizeof(lb))) sscanf(lb, "%lf %lf %lf", &load[0], &load[1], &load[2]);
	snprintf(sub, sizeof(sub), "%d cores · load %.2f %.2f %.2f", ncpu, load[0], load[1], load[2]);
	section_title(y, "cpu", C_VIOLET, big, sub);
	graph(MX, y + 150, W - 2 * MX, 380, &h_cpu, 100, C_VIOLET);
	/* per-core bars */
	int by = y + 560, bw = (W - 2 * MX - (ncpu - 1) * 18) / (ncpu ? ncpu : 1), bh = 170;
	for (int i = 0; i < ncpu; i++) {
		int bx = MX + i * (bw + 18);
		rrect(bx, by, bw, bh, 16, C_CARD);
		int fh = (int)(cpu_now[i + 1] / 100 * (bh - 12));
		if (fh > 0) rrect(bx + 6, by + bh - 6 - fh, bw - 12, fh, fh > 20 ? 10 : fh / 2, mix(C_CARD, C_VIOLET, 210));
		textf(bx + bw / 2, by + bh + 56, F_MONO, 34, C_FOOT, AL_CENTER, "%d", i);
	}
	y += 860;

	/* memory */
	snprintf(big, sizeof(big), "%.1f / %.1f GiB", mem_used, mem_total);
	snprintf(sub, sizeof(sub), "%.0f%% used", h_mem.n ? h_mem.v[HIST - 1] : 0);
	section_title(y, "memory", C_TEAL, big, sub);
	graph(MX, y + 150, W - 2 * MX, 300, &h_mem, 100, C_TEAL);
	y += 530;

	/* GPU */
	if (gpu_busy >= 0) snprintf(big, sizeof(big), "%.0f%%", gpu_busy);
	else snprintf(big, sizeof(big), "-");
	snprintf(sub, sizeof(sub), "mali-g76 mc12 · %d client%s", gpu_clients, gpu_clients == 1 ? "" : "s");
	section_title(y, "gpu", C_AMBER, big, sub);
	graph(MX, y + 150, W - 2 * MX, 300, &h_gpu, 100, C_AMBER);
	y += 530;

	/* network: rx and tx share one box, scaled to the larger peak */
	float peak = 64 * 1024;
	for (int i = 0; i < HIST; i++) {
		if (h_rx.v[i] > peak) peak = h_rx.v[i];
		if (h_tx.v[i] > peak) peak = h_tx.v[i];
	}
	snprintf(big, sizeof(big), "↓ %s   ↑ %s", human_rate(net_rate[0], r1), human_rate(net_rate[1], r2));
	snprintf(sub, sizeof(sub), "%s", netif[0] ? netif : "no network");
	section_title(y, "network", C_ROSE, NULL, sub);
	text(MX, y + 90, F_SANS, 60, C_FG, AL_LEFT, 0, big);
	graph(MX, y + 130, W - 2 * MX, 200, &h_rx, peak, C_ROSE);
	{	/* tx as a thin second line on the same box */
		struct hist tx = h_tx;
		int pad = 24, gx = MX + pad, gy = y + 130 + pad, gw = W - 2 * MX - 2 * pad, gh = 200 - 2 * pad;
		float step = (float)gw / (HIST - 1);
		for (int i = HIST - tx.n; i < HIST; i++) {
			float v = tx.v[i] > peak ? peak : tx.v[i];
			disc(gx + i * step, gy + gh - v / peak * gh, 2.5f, C_FG);
		}
	}
	y += 380;

	/* temperatures + uptime */
	char tl[256] = "", type[64], up[32];
	int n = 0;
	for (int i = 0; i < 8 && n < 4; i++) {
		int t = zone_temp(i, type, sizeof(type));
		if (t == INT32_MIN) continue;
		char *s = strstr(type, "-thermal"); if (s) *s = 0;
		char item[80];
		snprintf(item, sizeof(item), "%s%s %d°C", n ? " · " : "", type, t / 1000);
		strncat(tl, item, sizeof(tl) - strlen(tl) - 1);
		n++;
	}
	uptime_str(up);
	text(MX, y, F_MONO, 40, C_INFO, AL_LEFT, 0, n ? tl : "no thermal zones");
	textf(MX, y + 64, F_MONO, 40, C_INFO, AL_LEFT, "up %s", up);
}

static void render(void)
{
	fill(0, 0, W, H, C_BG);
	header();
	if (tab == TAB_STATUS) draw_status();
	else draw_perf();
	footer("vol up / down or tap a tab");
}

/* ------------------------------------------------------------ framebuffer */

static int fbfd = -1;
static uint8_t *fbmem;
static struct fb_fix_screeninfo fix;
static struct fb_var_screeninfo var;

static int fb_open(void)
{
	fbfd = open("/dev/fb0", O_RDWR);
	if (fbfd < 0) { perror("/dev/fb0"); return -1; }
	if (ioctl(fbfd, FBIOGET_FSCREENINFO, &fix) || ioctl(fbfd, FBIOGET_VSCREENINFO, &var)) { perror("fb ioctl"); return -1; }
	if (var.xres != W || var.yres != H || var.bits_per_pixel != 32) {
		fprintf(stderr, "fb0 is %ux%u@%u, want %dx%d@32\n", var.xres, var.yres, var.bits_per_pixel, W, H);
		return -1;
	}
	ioctl(fbfd, FBIOBLANK, FB_BLANK_UNBLANK);
	size_t len = fix.smem_len ? fix.smem_len : (size_t)fix.line_length * var.yres_virtual;
	fbmem = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
	if (fbmem == MAP_FAILED) { perror("fb mmap"); return -1; }
	return 0;
}

static void present(void)
{
	for (int y = 0; y < H; y++)
		memcpy(fbmem + (size_t)y * fix.line_length, &px[y * W], W * 4);
	var.xoffset = 0;
	var.yoffset = 0;
	ioctl(fbfd, FBIOPAN_DISPLAY, &var);
}

/* ------------------------------------------------------------------ input */

struct indev { int fd; int absx_max, absy_max, mt; int x, y, down, moved; };
static struct indev in[MAXIN];
static int nin;
static double in_rescan;

static int test_bit(const unsigned long *b, int n) { return b[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long))) & 1; }

static void input_scan(void)
{
	for (int i = 0; i < nin; i++) close(in[i].fd);
	nin = 0;
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	if (!d) return;
	while ((e = readdir(d)) && nin < MAXIN) {
		if (strncmp(e->d_name, "event", 5)) continue;
		char p[64];
		snprintf(p, sizeof(p), "/dev/input/%s", e->d_name);
		int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) continue;
		struct indev *v = &in[nin];
		memset(v, 0, sizeof(*v));
		v->fd = fd;
		unsigned long absb[(ABS_CNT + 63) / 64] = {0};
		ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absb)), absb);
		struct input_absinfo ai;
		int ax = test_bit(absb, ABS_MT_POSITION_X) ? ABS_MT_POSITION_X : test_bit(absb, ABS_X) ? ABS_X : -1;
		int ay = test_bit(absb, ABS_MT_POSITION_Y) ? ABS_MT_POSITION_Y : test_bit(absb, ABS_Y) ? ABS_Y : -1;
		v->mt = ax == ABS_MT_POSITION_X;
		if (ax >= 0 && !ioctl(fd, EVIOCGABS(ax), &ai)) v->absx_max = ai.maximum;
		if (ay >= 0 && !ioctl(fd, EVIOCGABS(ay), &ai)) v->absy_max = ai.maximum;
		nin++;
	}
	closedir(d);
	in_rescan = now_s();
}

static int set_tab(int t)
{
	t = (t + NTAB) % NTAB;
	if (t == tab) return 0;
	tab = t;
	return 1;
}

/* a tap that lands in the tab bar picks that tab */
static int tap(int sx, int sy)
{
	if (sy >= TAB_Y - 40 && sy <= TAB_Y + TAB_H + 40 && sx >= MX && sx < W - MX)
		return set_tab((sx - MX) * NTAB / (W - 2 * MX));
	return 0;
}

/* returns 1 when the screen needs a redraw */
static int input_read(struct indev *v)
{
	struct input_event ev;
	int redraw = 0;
	while (read(v->fd, &ev, sizeof(ev)) == sizeof(ev)) {
		if (ev.type == EV_KEY && ev.value == 1) {
			if (ev.code == KEY_VOLUMEUP) redraw |= set_tab(tab - 1);
			else if (ev.code == KEY_VOLUMEDOWN) redraw |= set_tab(tab + 1);
			else if (ev.code == BTN_TOUCH) v->down = 1;
		} else if (ev.type == EV_KEY && ev.value == 0 && ev.code == BTN_TOUCH) {
			v->down = 0;
			if (v->absx_max > 0 && v->absy_max > 0)
				redraw |= tap((int)((long long)v->x * (W - 1) / v->absx_max),
					      (int)((long long)v->y * (H - 1) / v->absy_max));
		} else if (ev.type == EV_ABS) {
			if (ev.code == ABS_MT_POSITION_X || (!v->mt && ev.code == ABS_X)) v->x = ev.value;
			if (ev.code == ABS_MT_POSITION_Y || (!v->mt && ev.code == ABS_Y)) v->y = ev.value;
		}
	}
	if (errno == ENODEV) input_scan();
	return redraw;
}

/* ------------------------------------------------------------------- main */

static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }

int main(int argc, char **argv)
{
	int once = 0;
	const char *dump = NULL;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--once")) once = 1;
		else if (!strcmp(argv[i], "--dump") && i + 1 < argc) dump = argv[++i];
		else if (!strcmp(argv[i], "--tab") && i + 1 < argc)
			tab = !strcmp(argv[++i], "performance") || !strcmp(argv[i], "perf") ? TAB_PERF : TAB_STATUS;
	}
	if (load_fonts()) return 1;
	if (dump) {	/* render a few samples and write raw BGRX, for previews */
		for (int i = 0; i < 4; i++) { sample_all(); usleep(250000); }
		render();
		FILE *f = fopen(dump, "wb");
		if (!f || fwrite(px, 4, W * H, f) != W * H) { perror(dump); return 1; }
		fclose(f);
		return 0;
	}
	if (fb_open()) return 1;
	signal(SIGTERM, on_sig);
	signal(SIGINT, on_sig);
	gpu_enable_profiling();
	input_scan();
	sample_all();

	double next = now_s();
	while (!quit) {
		double t = now_s();
		if (t >= next) {
			sample_all();
			next += 1.0;
			if (next < t) next = t + 1.0;
		}
		render();
		present();
		if (once) break;

		/* sleep until the next sample or an input event */
		for (;;) {
			struct pollfd pfd[MAXIN];
			for (int i = 0; i < nin; i++) { pfd[i].fd = in[i].fd; pfd[i].events = POLLIN; }
			int ms = (int)((next - now_s()) * 1000);
			if (ms <= 0) break;
			int r = poll(pfd, nin, ms);
			if (quit) break;
			if (r <= 0) break;
			int redraw = 0;
			for (int i = 0; i < nin; i++)
				if (pfd[i].revents & POLLIN) redraw |= input_read(&in[i]);
			if (redraw) break;
		}
		/* pick up input devices that appear later (e.g. touch module) */
		if (now_s() - in_rescan > 10) input_scan();
	}
	return 0;
}
