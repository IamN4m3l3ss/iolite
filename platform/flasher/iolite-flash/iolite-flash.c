/*
 * iolite-flash: flasher-side helper for flash-net.sh with an on-panel
 * progress bar (drawn over the RECOVERY splash on /dev/fb0).
 *
 *   iolite-flash recv PORT SIZE OUT      receive SIZE bytes over TCP into OUT
 *   iolite-flash write SRC DEV NAME      write SRC to DEV, zero the rest, fsync
 *   iolite-flash msg TEXT [PERCENT] [ok|fail]
 *   iolite-flash daemon SPLASH.bgra      own the screen (flasher init)
 *
 * Samsung's DECON stops refreshing the panel when a process that opened
 * /dev/fb0 closes it, so in the flasher one long-lived daemon owns the
 * screen and the other modes only write the status file it watches.
 *
 * write only accepts /dev/sda14 (BOOT) and /dev/sda15 (RECOVERY): nothing
 * else on this phone may ever be written by the bring-up tools.
 */
#include <arpa/inet.h>
#include <ctype.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/fs.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define W 1440
#define H 3040
#define BAR_X 160
#define BAR_W (W - 2 * BAR_X)
#define BAR_Y 2560
#define BAR_H 44
#define TXT_Y 2420
#define SC 8			/* 5x7 font scale */

#define C_BG     0xff000000u
#define C_TRACK  0xff1d2026u
#define C_TEXT   0xffe9e6dfu
#define C_AMBER  0xfff0a030u
#define C_OK     0xff4fc3a8u
#define C_FAIL   0xffe0607au

/* 5x7 glyphs, one byte per row, bit4 = leftmost column */
static const struct { char c; uint8_t r[7]; } font[] = {
	{' ', {0, 0, 0, 0, 0, 0, 0}},
	{'%', {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}},
	{'.', {0, 0, 0, 0, 0, 0x0c, 0x0c}},
	{'/', {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}},
	{'-', {0, 0, 0, 0x1f, 0, 0, 0}},
	{'0', {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e}},
	{'1', {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e}},
	{'2', {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f}},
	{'3', {0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e}},
	{'4', {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02}},
	{'5', {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e}},
	{'6', {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e}},
	{'7', {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
	{'8', {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e}},
	{'9', {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c}},
	{'A', {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}},
	{'B', {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e}},
	{'C', {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e}},
	{'D', {0x1c, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1c}},
	{'E', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f}},
	{'F', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10}},
	{'G', {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f}},
	{'H', {0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}},
	{'I', {0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e}},
	{'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c}},
	{'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
	{'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f}},
	{'M', {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11}},
	{'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
	{'O', {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
	{'P', {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10}},
	{'Q', {0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d}},
	{'R', {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11}},
	{'S', {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e}},
	{'T', {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
	{'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
	{'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04}},
	{'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a}},
	{'X', {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11}},
	{'Y', {0x11, 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04}},
	{'Z', {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f}},
};

static int fbfd = -1;
static uint8_t *fbm;
static uint32_t *fb;		/* visible page */
static size_t stride;		/* in pixels */
static struct fb_var_screeninfo var;

static int fb_open(void)
{
	struct fb_fix_screeninfo fix;
	fbfd = open("/dev/fb0", O_RDWR);
	if (fbfd < 0 || ioctl(fbfd, FBIOGET_FSCREENINFO, &fix) || ioctl(fbfd, FBIOGET_VSCREENINFO, &var))
		return -1;
	if (var.xres != W || var.yres < H || var.bits_per_pixel != 32)
		return -1;
	size_t len = fix.smem_len ? fix.smem_len : (size_t)fix.line_length * var.yres_virtual;
	fbm = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
	if (fbm == MAP_FAILED) return -1;
	stride = fix.line_length / 4;
	fb = (uint32_t *)(fbm + (size_t)var.yoffset * fix.line_length);
	return 0;
}

static int swap_rb;	/* FB_SWAP_RB=1: panel scans out RGBA (flasher DECON) */

static void rect(int x, int y, int w, int h, uint32_t c)
{
	if (swap_rb)
		c = (c & 0xff00ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16;
	for (int j = y; j < y + h; j++)
		for (int i = x; i < x + w; i++)
			fb[(size_t)j * stride + i] = c;
}

static int glyph_w(const char *s) { return (int)strlen(s) * 6 * SC - SC; }

static void text(int x, int y, const char *s, uint32_t c)
{
	for (; *s; s++, x += 6 * SC) {
		int ch = toupper((unsigned char)*s);
		for (unsigned g = 0; g < sizeof(font) / sizeof(font[0]); g++) {
			if (font[g].c != ch) continue;
			for (int r = 0; r < 7; r++)
				for (int b = 0; b < 5; b++)
					if (font[g].r[r] & (0x10 >> b))
						rect(x + b * SC, y + r * SC, SC, SC, c);
			break;
		}
	}
}

static void flush(void)
{
	ioctl(fbfd, FBIOPAN_DISPLAY, &var);	/* command-mode panel: push frame */
}

/* label on the left, percentage on the right, bar below */
#define STATUS_FILE "/tmp/iolite-progress"
#define DAEMON_PID  "/tmp/iolite-fbd.pid"

static void draw_fb(const char *label, int pct, uint32_t col)
{
	char p[16] = "";
	if (pct >= 0) snprintf(p, sizeof(p), "%d%%", pct > 100 ? 100 : pct);
	rect(0, TXT_Y - 20, W, BAR_Y + BAR_H + 40 - (TXT_Y - 20), C_BG);
	text(BAR_X, TXT_Y, label, C_TEXT);
	text(BAR_X + BAR_W - glyph_w(p), TXT_Y, p, col);
	rect(BAR_X, BAR_Y, BAR_W, BAR_H, C_TRACK);
	if (pct > 0) rect(BAR_X, BAR_Y, BAR_W * (pct > 100 ? 100 : pct) / 100, BAR_H, col);
	flush();
}

static int daemon_running(void)
{
	char b[32] = "";
	FILE *f = fopen(DAEMON_PID, "r");
	if (!f) return 0;
	int ok = fgets(b, sizeof(b), f) != NULL;
	fclose(f);
	return ok && atoi(b) > 0 && kill(atoi(b), 0) == 0;
}

/* status line: "PCT COLOR LABEL", replaced atomically */
static void draw(const char *label, int pct, uint32_t col)
{
	static int have_daemon = -1;
	if (have_daemon < 0) have_daemon = daemon_running();
	if (have_daemon) {
		FILE *f = fopen(STATUS_FILE ".tmp", "w");
		if (!f) return;
		fprintf(f, "%d %08x %s\n", pct, col, label);
		fclose(f);
		rename(STATUS_FILE ".tmp", STATUS_FILE);
		return;
	}
	if (fbfd >= 0) draw_fb(label, pct, col);
}

static int do_daemon(const char *splash)
{
	if (fbfd < 0) return 1;
	FILE *f = fopen(DAEMON_PID, "w");
	if (f) { fprintf(f, "%d\n", getpid()); fclose(f); }
	int img = open(splash, O_RDONLY);
	if (img >= 0) {
		static uint32_t row[W];
		for (int y = 0; y < H; y++) {
			if (read(img, row, sizeof(row)) != (ssize_t)sizeof(row)) break;
			for (int x = 0; x < W; x++) {
				uint32_t c = row[x];
				if (swap_rb) c = (c & 0xff00ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16;
				fb[(size_t)y * stride + x] = c;
			}
		}
		close(img);
	}
	ioctl(fbfd, FBIOBLANK, FB_BLANK_UNBLANK);
	flush();
	char last[160] = "";
	for (;;) {
		char cur[160] = "";
		FILE *s = fopen(STATUS_FILE, "r");
		if (s) {
			if (!fgets(cur, sizeof(cur), s)) cur[0] = 0;
			fclose(s);
		}
		if (cur[0] && strcmp(cur, last)) {
			int pct; unsigned col; char label[128] = "";
			if (sscanf(cur, "%d %x %127[^\n]", &pct, &col, label) >= 2)
				draw_fb(label, pct, col);
			snprintf(last, sizeof(last), "%s", cur);
		}
		usleep(50000);
	}
}

static double now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static int do_recv(int port, long long size, const char *out)
{
	int ls = socket(AF_INET, SOCK_STREAM, 0), one = 1;
	setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	struct sockaddr_in sa = { .sin_family = AF_INET, .sin_port = htons(port) };
	if (bind(ls, (struct sockaddr *)&sa, sizeof(sa)) || listen(ls, 1)) { perror("listen"); return 1; }
	draw("WAITING FOR PC", 0, C_AMBER);
	int c = accept(ls, NULL, NULL);
	int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (c < 0 || fd < 0) { perror("recv"); return 1; }
	static char buf[1 << 20];
	long long got = 0;
	double t = 0;
	for (;;) {
		ssize_t n = read(c, buf, sizeof(buf));
		if (n <= 0) break;
		if (write(fd, buf, n) != n) { perror(out); return 1; }
		got += n;
		if (now() - t > 0.1) { draw("RECEIVING", (int)(got * 100 / size), C_AMBER); t = now(); }
	}
	close(fd);
	close(c);
	if (got != size) {
		draw("TRANSFER FAILED", (int)(got * 100 / size), C_FAIL);
		fprintf(stderr, "got %lld of %lld bytes\n", got, size);
		return 1;
	}
	draw("RECEIVED", 100, C_AMBER);
	return 0;
}

static int do_write(const char *src, const char *dev, const char *name)
{
	if (strcmp(dev, "/dev/sda14") && strcmp(dev, "/dev/sda15")) {
		fprintf(stderr, "refusing to write %s: only BOOT (sda14) and RECOVERY (sda15)\n", dev);
		return 2;
	}
	int in = open(src, O_RDONLY), out = open(dev, O_WRONLY);
	unsigned long long psize = 0;
	if (in < 0 || out < 0 || ioctl(out, BLKGETSIZE64, &psize) || !psize) { perror("open"); return 1; }
	long long isize = lseek(in, 0, SEEK_END);
	lseek(in, 0, SEEK_SET);
	if (isize <= 0 || (unsigned long long)isize > psize) { fprintf(stderr, "image does not fit\n"); return 1; }

	char label[64];
	snprintf(label, sizeof(label), "WRITING %s", name);
	for (char *p = label; *p; p++) *p = toupper((unsigned char)*p);
	static char buf[1 << 20];
	unsigned long long done = 0;
	double t = 0;
	/* image first, then zeros to the end: same result as zero-then-write */
	while (done < psize) {
		size_t want = psize - done < sizeof(buf) ? psize - done : sizeof(buf);
		ssize_t n = 0;
		if (done < (unsigned long long)isize) {
			n = read(in, buf, want < (unsigned long long)isize - done ? want : isize - done);
			if (n <= 0) { perror("read"); return 1; }
		} else {
			memset(buf, 0, want);
			n = want;
		}
		if (write(out, buf, n) != n) { perror("write"); draw("WRITE FAILED", -1, C_FAIL); return 1; }
		done += n;
		if (now() - t > 0.1) { draw(label, (int)(done * 99 / psize), C_AMBER); t = now(); }
	}
	draw("SYNCING", 99, C_AMBER);
	if (fsync(out)) { perror("fsync"); draw("SYNC FAILED", -1, C_FAIL); return 1; }
	close(out);
	draw("WRITTEN", 100, C_AMBER);
	return 0;
}

int main(int argc, char **argv)
{
	swap_rb = getenv("FB_SWAP_RB") && atoi(getenv("FB_SWAP_RB"));
	if ((argc > 1 && !strcmp(argv[1], "daemon")) || !daemon_running())
		if (fb_open()) fprintf(stderr, "iolite-flash: no usable fb0, no progress bar\n");
	if (argc == 3 && !strcmp(argv[1], "daemon")) return do_daemon(argv[2]);
	if (argc == 5 && !strcmp(argv[1], "recv")) return do_recv(atoi(argv[2]), atoll(argv[3]), argv[4]);
	if (argc == 5 && !strcmp(argv[1], "write")) return do_write(argv[2], argv[3], argv[4]);
	if (argc >= 3 && !strcmp(argv[1], "msg")) {
		uint32_t c = C_AMBER;
		if (argc > 4) c = !strcmp(argv[4], "ok") ? C_OK : !strcmp(argv[4], "fail") ? C_FAIL : C_AMBER;
		draw(argv[2], argc > 3 ? atoi(argv[3]) : -1, c);
		return 0;
	}
	fprintf(stderr, "usage: iolite-flash recv PORT SIZE OUT | write SRC DEV NAME | msg TEXT [PCT] [ok|fail]\n");
	return 2;
}
