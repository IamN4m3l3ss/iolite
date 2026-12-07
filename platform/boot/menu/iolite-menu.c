/*
 * iolite-menu: the iolite boot / recovery menu for the Note10+ (d2s).
 *
 * One static binary, used in two places:
 *
 *   iolite-menu flasher
 *       RECOVERY (stock 4.14 flasher): long-lived owner of /dev/fb0. Shows
 *       Start iolite / Boot options / Power off, and the flash progress that
 *       `iolite-flash msg` writes to /tmp/iolite-progress. (Samsung's DECON
 *       stops refreshing when any process closes fb0, so the flasher screen
 *       must have exactly one long-lived owner: this.)
 *
 *   iolite-menu pick [--title T] [--note N] [--mode M] [--default I]
 *                    [--timeout S] ITEM...
 *       mainline initramfs: show a menu, print the chosen index (0-based).
 *       ITEM is "Label" or "Label|caption".
 *   iolite-menu msg TITLE [NOTE]        draw a message screen and exit
 *   iolite-menu req ACTION              write a one-time boot request
 *                                       (menu|nbd) to the "cache" partition
 *   iolite-menu keyheld                 exit 0 if Volume Down is held now
 *   iolite-menu reboot [recovery|poweroff]
 *
 * Input: Volume Up/Down move, Power selects, a tap selects. Colours follow
 * iolite-ui; FB_SWAP_RB=1 (set by the flasher) swaps R/B for the DECON.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/reboot.h>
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
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../../../third_party/stb_truetype.h"

#define W 1440
#define H 3040
#define MX 90
#define MAXIN 16
#define MAXITEM 24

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

#define STATUS_FILE "/tmp/iolite-progress"
#define DAEMON_PID  "/tmp/iolite-fbd.pid"

static uint32_t px[W * H];

static double now_s(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* --------------------------------------------------------------- drawing */

static inline uint32_t mix(uint32_t a, uint32_t b, unsigned t)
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

static void rrect(int x, int y, int w, int h, int r, uint32_t c)
{
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++) {
			float dx = 0, dy = 0;
			if (i < r) dx = r - i - 0.5f; else if (i >= w - r) dx = i - (w - r) + 0.5f;
			if (j < r) dy = r - j - 0.5f; else if (j >= h - r) dy = j - (h - r) + 0.5f;
			if (dx > 0 && dy > 0) {
				float d = sqrtf(dx * dx + dy * dy) - r;
				if (d >= 0.5f) continue;
				blend(x + i, y + j, c, d <= -0.5f ? 255 : (unsigned)((0.5f - d) * 255));
			} else if ((unsigned)(x + i) < W && (unsigned)(y + j) < H) {
				px[(y + j) * W + x + i] = c;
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
static const char *font_dirs[] = { "/usr/share/fonts/TTF", "/fonts", NULL };
static const char *font_file[NFONT] = { "DejaVuSans.ttf", "DejaVuSans-Bold.ttf" };
static stbtt_fontinfo font[NFONT];
static int have_font[NFONT];

static int load_fonts(void)
{
	int ok = 0;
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
				have_font[i] = 1, ok++;
			fclose(f);
		}
	if (!have_font[F_BOLD] && have_font[F_SANS]) { font[F_BOLD] = font[F_SANS]; have_font[F_BOLD] = 1; }
	return ok ? 0 : -1;
}

struct glyph { int font, size, cp, w, h, xoff, yoff, adv; unsigned char *bmp; };
static struct glyph *gcache;
static int gcount, gcap;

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
	if (c >= 0xf0) { c = (c & 7) << 18 | (s[0] & 63) << 12 | (s[1] & 63) << 6 | (s[2] & 63); s += 3; }
	else if (c >= 0xe0) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; }
	else if (c >= 0xc0) { c = (c & 31) << 6 | (s[0] & 63); s += 1; }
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

/* -------------------------------------------------------------------- fb */

static int fbfd = -1, swap_rb;
static uint8_t *fbmem;
static struct fb_fix_screeninfo fix;
static struct fb_var_screeninfo var;

static int fb_open(void)
{
	swap_rb = getenv("FB_SWAP_RB") && atoi(getenv("FB_SWAP_RB"));
	fbfd = open("/dev/fb0", O_RDWR);
	if (fbfd < 0) { perror("/dev/fb0"); return -1; }
	if (ioctl(fbfd, FBIOGET_FSCREENINFO, &fix) || ioctl(fbfd, FBIOGET_VSCREENINFO, &var))
		goto fail;
	if (var.xres != W || var.yres < H || var.bits_per_pixel != 32) {
		fprintf(stderr, "fb0 is %ux%u@%u\n", var.xres, var.yres, var.bits_per_pixel);
		goto fail;
	}
	ioctl(fbfd, FBIOBLANK, FB_BLANK_UNBLANK);
	size_t len = fix.smem_len ? fix.smem_len : (size_t)fix.line_length * var.yres_virtual;
	fbmem = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
	if (fbmem != MAP_FAILED)
		return 0;
fail:
	close(fbfd);	/* never present() into an unusable fb */
	fbfd = -1;
	return -1;
}

static void present(void)
{
	const char *dump = getenv("IOLITE_DUMP");	/* PC preview: raw XRGB */
	if (dump) {
		FILE *f = fopen(dump, "wb");
		if (f) { fwrite(px, 4, (size_t)W * H, f); fclose(f); }
	}
	if (fbfd < 0) return;
	uint8_t *base = fbmem + (size_t)var.yoffset * fix.line_length;
	for (int y = 0; y < H; y++) {
		uint32_t *d = (uint32_t *)(base + (size_t)y * fix.line_length), *s = &px[y * W];
		for (int x = 0; x < W; x++) {
			uint32_t c = s[x];
			if (swap_rb) c = (c & 0x00ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16;
			d[x] = c | 0xff000000u;
		}
	}
	ioctl(fbfd, FBIOPAN_DISPLAY, &var);	/* flush shadow buffer / command-mode panel */
}

/* ----------------------------------------------------------------- input */

struct indev { int fd, absx_max, absy_max, mt, x, y; };
static struct indev in[MAXIN];
static int nin;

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
		char p[300];
		snprintf(p, sizeof(p), "/dev/input/%s", e->d_name);
		int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) continue;
		struct indev *v = &in[nin++];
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
	}
	closedir(d);
}

enum { EV_NONE, EV_UP, EV_DOWN, EV_SELECT, EV_TAP };
static int tap_x, tap_y;

/* wait up to ms for one user action */
static int input_wait(int ms)
{
	struct pollfd pfd[MAXIN];
	for (int i = 0; i < nin; i++) pfd[i] = (struct pollfd){ .fd = in[i].fd, .events = POLLIN };
	if (poll(pfd, nin, ms) <= 0) return EV_NONE;
	for (int i = 0; i < nin; i++) {
		if (!(pfd[i].revents & POLLIN)) continue;
		struct indev *v = &in[i];
		struct input_event ev;
		while (read(v->fd, &ev, sizeof(ev)) == sizeof(ev)) {
			if (ev.type == EV_KEY && ev.value >= 1 && ev.code == KEY_VOLUMEUP) return EV_UP;
			if (ev.type == EV_KEY && ev.value >= 1 && ev.code == KEY_VOLUMEDOWN) return EV_DOWN;
			if (ev.type == EV_KEY && ev.value == 1 && ev.code == KEY_POWER) return EV_SELECT;
			if (ev.type == EV_ABS) {
				if (ev.code == ABS_MT_POSITION_X || (!v->mt && ev.code == ABS_X)) v->x = ev.value;
				if (ev.code == ABS_MT_POSITION_Y || (!v->mt && ev.code == ABS_Y)) v->y = ev.value;
			}
			if (ev.type == EV_KEY && ev.value == 0 && ev.code == BTN_TOUCH &&
			    v->absx_max > 0 && v->absy_max > 0) {
				tap_x = (int)((long long)v->x * (W - 1) / v->absx_max);
				tap_y = (int)((long long)v->y * (H - 1) / v->absy_max);
				return EV_TAP;
			}
		}
	}
	return EV_NONE;
}

/* ---------------------------------------------------------------- screen */

struct item { char label[96], caption[128]; };
static struct item items[MAXITEM];
static int nitems;

#define LIST_Y 820
#define ITEM_H 200
#define ITEM_GAP 28

static void parse_item(struct item *it, const char *s)
{
	const char *bar = strchr(s, '|');
	if (bar) {
		snprintf(it->label, sizeof(it->label), "%.*s", (int)(bar - s), s);
		snprintf(it->caption, sizeof(it->caption), "%s", bar + 1);
	} else {
		snprintf(it->label, sizeof(it->label), "%s", s);
		it->caption[0] = 0;
	}
}

static int list_top(void)
{
	/* center short lists a little lower, keep long lists on screen */
	int h = nitems * (ITEM_H + ITEM_GAP);
	return h < 1400 ? LIST_Y : 690;
}

static void header(const char *mode)
{
	ring(MX + 30, 160, 22, 9, C_VIOLET);
	text(MX + 80, 178, F_SANS, 52, C_FG, AL_LEFT, "iolite");
	if (mode) text(W - MX, 178, F_SANS, 44, C_INFO, AL_RIGHT, mode);
}

static void draw_list(const char *title, const char *note, int sel)
{
	if (title) text(MX, 520, F_SANS, 76, C_FG, AL_LEFT, title);
	if (note) text(MX, 600, F_SANS, 42, C_INFO, AL_LEFT, note);
	int y = list_top();
	for (int i = 0; i < nitems; i++, y += ITEM_H + ITEM_GAP) {
		int on = i == sel;
		rrect(MX, y, W - 2 * MX, ITEM_H, 36, on ? C_LINE : C_CARD);
		if (on) rrect(MX + 26, y + 50, 12, ITEM_H - 100, 6, C_VIOLET);
		int ty = items[i].caption[0] ? y + 92 : y + ITEM_H / 2 + 22;
		text(MX + 80, ty, on ? F_BOLD : F_SANS, 60, on ? C_FG : 0xb9b6af, AL_LEFT, items[i].label);
		if (items[i].caption[0])
			text(MX + 80, y + 152, F_SANS, 40, C_INFO, AL_LEFT, items[i].caption);
	}
}

static void footer(const char *hint)
{
	text(W / 2, H - 110, F_SANS, 38, C_FOOT, AL_CENTER, hint);
}

static int item_at(int x, int y)
{
	int top = list_top();
	if (x < MX || x >= W - MX || y < top) return -1;
	int i = (y - top) / (ITEM_H + ITEM_GAP);
	if (i >= nitems || (y - top) % (ITEM_H + ITEM_GAP) >= ITEM_H) return -1;
	return i;
}

static const char *HINT = "volume  move    \xc2\xb7    power  select    \xc2\xb7    or tap";

static void draw_message(const char *mode, const char *title, const char *note, uint32_t accent)
{
	fill(0, 0, W, H, C_BG);
	header(mode);
	ring(W / 2, 1250, 150, 30, accent);
	if (title) text(W / 2, 1600, F_SANS, 72, C_FG, AL_CENTER, title);
	if (note) text(W / 2, 1690, F_SANS, 44, C_INFO, AL_CENTER, note);
	present();
}

/* -------------------------------------------------------------- requests */

static int find_part(const char *name, char *dev, size_t n)
{
	DIR *d = opendir("/sys/class/block");
	struct dirent *e;
	int found = 0;
	if (!d) return -1;
	while (!found && (e = readdir(d))) {
		char p[512], line[128];
		snprintf(p, sizeof(p), "/sys/class/block/%s/uevent", e->d_name);
		FILE *f = fopen(p, "r");
		if (!f) continue;
		while (fgets(line, sizeof(line), f)) {
			line[strcspn(line, "\n")] = 0;
			if (!strncmp(line, "PARTNAME=", 9) && !strcmp(line + 9, name)) {
				snprintf(dev, n, "/dev/%s", e->d_name);
				found = 1;
			}
		}
		fclose(f);
	}
	closedir(d);
	return found ? 0 : -1;
}

/* one 4 KiB block at the start of Android's (unused) cache partition */
static int write_req(const char *action)
{
	char dev[64], blk[4096] = {0};
	unsigned long long nonce = 0;
	if (strcmp(action, "menu") && strcmp(action, "nbd")) return -1;
	if (find_part("cache", dev, sizeof(dev))) { fprintf(stderr, "no cache partition\n"); return -1; }
	int r = open("/dev/urandom", O_RDONLY);
	if (r < 0 || read(r, &nonce, sizeof(nonce)) != sizeof(nonce)) nonce = (unsigned long long)time(NULL) * 2654435761u;
	if (r >= 0) close(r);
	snprintf(blk, sizeof(blk), "IOLREQ1 %016llx %s\n", nonce, action);
	int fd = open(dev, O_WRONLY | O_SYNC);
	if (fd < 0 || pwrite(fd, blk, sizeof(blk), 0) != (ssize_t)sizeof(blk) || fsync(fd)) {
		perror(dev);
		return -1;
	}
	close(fd);
	return 0;
}

/* fail pending user-helper firmware loads: they block kernel_restart() */
static void abort_fw_loads(void)
{
	DIR *d = opendir("/sys/class/firmware");
	struct dirent *e;
	if (!d) return;
	while ((e = readdir(d))) {
		char p[300];
		if (e->d_name[0] == '.' || !strcmp(e->d_name, "timeout")) continue;
		snprintf(p, sizeof(p), "/sys/class/firmware/%s/loading", e->d_name);
		int fd = open(p, O_WRONLY);
		if (fd >= 0) { (void)!write(fd, "-1", 2); close(fd); }
	}
	closedir(d);
}

static void do_reboot(const char *arg)
{
	abort_fw_loads();
	sync();
	if (arg && !strcmp(arg, "poweroff"))
		reboot(RB_POWER_OFF);
	else if (arg && *arg)
		syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
			LINUX_REBOOT_CMD_RESTART2, arg);
	reboot(RB_AUTOBOOT);
}

/* ---------------------------------------------------------------- pick */

static int pick(const char *mode, const char *title, const char *note, int sel, int timeout)
{
	double deadline = timeout > 0 ? now_s() + timeout : 0;
	for (;;) {
		fill(0, 0, W, H, C_BG);
		header(mode);
		draw_list(title, note, sel);
		if (deadline) {
			char t[64];
			snprintf(t, sizeof(t), "continuing in %d s", (int)ceil(deadline - now_s()));
			text(W / 2, H - 200, F_SANS, 40, C_INFO, AL_CENTER, t);
		}
		footer(HINT);
		present();
		int ev = input_wait(deadline ? 250 : 5000);
		if (ev != EV_NONE) deadline = 0;	/* any input cancels the countdown */
		if (deadline && now_s() >= deadline) return sel;
		if (ev == EV_UP) sel = (sel + nitems - 1) % nitems;
		else if (ev == EV_DOWN) sel = (sel + 1) % nitems;
		else if (ev == EV_SELECT) return sel;
		else if (ev == EV_TAP) {
			int i = item_at(tap_x, tap_y);
			if (i >= 0) return i;
		}
	}
}

/* -------------------------------------------------------------- flasher */

struct progress { int pct; uint32_t col; char label[128]; double t; int final; };

static int read_progress(struct progress *p)
{
	char line[192];
	struct stat st;
	FILE *f = fopen(STATUS_FILE, "r");
	if (!f) return 0;
	int ok = fgets(line, sizeof(line), f) != NULL;
	fclose(f);
	if (!ok || stat(STATUS_FILE, &st)) return 0;
	unsigned col;
	p->label[0] = 0;
	if (sscanf(line, "%d %x %127[^\n]", &p->pct, &col, p->label) < 2) return 0;
	p->col = col & 0xffffff;
	p->t = st.st_mtime;
	p->final = p->col == 0x4fc3a8 || p->col == 0xe0607a;	/* ok / fail colours */
	return 1;
}

static void draw_progress(const struct progress *p)
{
	int x = MX, w = W - 2 * MX, y = 2440;
	rrect(x, y, w, 300, 36, C_CARD);
	text(x + 60, y + 100, F_SANS, 50, C_FG, AL_LEFT, p->label);
	if (p->pct >= 0) {
		char t[16];
		snprintf(t, sizeof(t), "%d%%", p->pct > 100 ? 100 : p->pct);
		text(x + w - 60, y + 100, F_SANS, 50, p->col, AL_RIGHT, t);
		rrect(x + 60, y + 170, w - 120, 36, 18, C_LINE);
		int fw = (w - 120) * (p->pct > 100 ? 100 : p->pct) / 100;
		if (fw > 36) rrect(x + 60, y + 170, fw, 36, 18, p->col);
	}
}

static int flasher(void)
{
	FILE *f = fopen(DAEMON_PID, "w");
	if (f) { fprintf(f, "%d\n", getpid()); fclose(f); }
	signal(SIGTERM, SIG_IGN);
	nitems = 3;
	parse_item(&items[0], "Start iolite|normal boot");
	parse_item(&items[1], "Boot options|snapshots, rollback, start from PC, shell");
	parse_item(&items[2], "Power off|");
	int sel = 0, busy_msg = 0;
	double last_scan = now_s();
	for (;;) {
		struct progress p;
		int have = read_progress(&p);
		/* a flash is running while progress is fresh and not final */
		int flashing = have && !p.final && time(NULL) - (time_t)p.t < 20;

		fill(0, 0, W, H, C_BG);
		header("flasher");
		draw_list("Recovery", "this phone is ready to be flashed from the PC", sel);
		int y = list_top() + nitems * (ITEM_H + ITEM_GAP) + 40;
		text(MX + 10, y + 40, F_SANS, 40, C_INFO, AL_LEFT, "usb network   172.16.42.1");
		text(MX + 10, y + 100, F_SANS, 40, C_INFO, AL_LEFT, "shell   telnet 172.16.42.1");
		if (have) draw_progress(&p);
		if (busy_msg) text(W / 2, 2380, F_SANS, 42, C_AMBER, AL_CENTER, "flashing - please wait until it finishes");
		footer(HINT);
		present();

		int ev = input_wait(400);
		if (ev == EV_NONE) {
			if (now_s() - last_scan > 10) { input_scan(); last_scan = now_s(); }
			continue;
		}
		busy_msg = 0;
		int act = -1;
		if (ev == EV_UP) sel = (sel + nitems - 1) % nitems;
		else if (ev == EV_DOWN) sel = (sel + 1) % nitems;
		else if (ev == EV_SELECT) act = sel;
		else if (ev == EV_TAP && (act = item_at(tap_x, tap_y)) >= 0) sel = act;
		if (act < 0) continue;
		if (flashing) { busy_msg = 1; continue; }
		if (act == 0) {
			draw_message("flasher", "Starting iolite", NULL, C_VIOLET);
			do_reboot(NULL);
		} else if (act == 1) {
			if (write_req("menu")) {
				draw_message("flasher", "Could not save the request", "cache partition not writable", C_ROSE);
				sleep(3);
				continue;
			}
			draw_message("flasher", "Opening boot options", NULL, C_VIOLET);
			do_reboot(NULL);
		} else if (act == 2) {
			struct item save[MAXITEM];
			memcpy(save, items, sizeof(items));
			nitems = 2;
			parse_item(&items[0], "Power off|");
			parse_item(&items[1], "Cancel|");
			int c = pick("flasher", "Power off?", NULL, 1, 0);
			memcpy(items, save, sizeof(items));
			nitems = 3;
			if (c == 0) {
				draw_message("flasher", "Powering off", NULL, C_INFO);
				do_reboot("poweroff");
			}
		}
	}
	return 0;
}

/* ------------------------------------------------------------------ main */

static int keyheld(void)
{
	input_scan();
	for (int i = 0; i < nin; i++) {
		unsigned long keys[(KEY_CNT + 63) / 64] = {0};
		if (!ioctl(in[i].fd, EVIOCGKEY(sizeof(keys)), keys) && test_bit(keys, KEY_VOLUMEDOWN))
			return 0;
	}
	return 1;
}

int main(int argc, char **argv)
{
	if (argc < 2) goto usage;
	const char *cmd = argv[1];
	if (!strcmp(cmd, "req")) return argc == 3 && !write_req(argv[2]) ? 0 : 1;
	if (!strcmp(cmd, "keyheld")) return keyheld();
	if (!strcmp(cmd, "reboot")) { do_reboot(argc > 2 ? argv[2] : NULL); return 1; }

	load_fonts();
	if (fb_open()) fprintf(stderr, "iolite-menu: no usable fb0\n");
	input_scan();

	if (!strcmp(cmd, "flasher")) return flasher();
	if (!strcmp(cmd, "msg")) {
		draw_message(getenv("IOLITE_MODE"), argc > 2 ? argv[2] : "", argc > 3 ? argv[3] : NULL, C_VIOLET);
		return 0;
	}
	if (!strcmp(cmd, "pick")) {
		const char *title = NULL, *note = NULL, *mode = "boot options";
		int def = 0, timeout = 0, i;
		for (i = 2; i < argc; i++) {
			if (!strcmp(argv[i], "--title") && i + 1 < argc) title = argv[++i];
			else if (!strcmp(argv[i], "--note") && i + 1 < argc) note = argv[++i];
			else if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
			else if (!strcmp(argv[i], "--default") && i + 1 < argc) def = atoi(argv[++i]);
			else if (!strcmp(argv[i], "--timeout") && i + 1 < argc) timeout = atoi(argv[++i]);
			else if (nitems < MAXITEM) parse_item(&items[nitems++], argv[i]);
		}
		if (!nitems) goto usage;
		if (def < 0 || def >= nitems) def = 0;
		printf("%d\n", pick(mode, title, note, def, timeout));
		return 0;
	}
usage:
	fprintf(stderr, "usage: iolite-menu flasher | pick [opts] ITEM... | msg T [N] | req menu|nbd | keyheld | reboot [arg]\n");
	return 2;
}
