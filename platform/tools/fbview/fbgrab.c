/*
 * fbgrab: stream the d2s panel to the PC viewer (tools/fbview/view.py).
 *
 *   fbgrab --listen PORT [SCALE] [FPS]   serve forever, one client at a time
 *   fbgrab [SCALE] [FPS]                 old mode: raw BGRA frames on stdout
 *
 * Source: the physical framebuffer at 0xca000000 via /dev/mem when available
 * (mainline: shows exactly what the panel shows, whoever draws it), else an
 * mmap of /dev/fb0 at the current pan offset (Samsung 4.14 flasher: no
 * /dev/mem).  Works in both Arch and the flasher.
 *
 * Wire format (TCP): a 64-byte header
 *   "IOLFB2\0\0", u16 width, u16 height, u16 fps, u16 0, char label[48]
 * then per frame: u32 nrows, followed by nrows * (u16 y, u16 0, width*4 bytes
 * BGRX).  Only rows that changed since the last frame are sent; the first
 * frame is complete.  nrows == 0 is a keepalive.
 */
#include <arpa/inet.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define FB_PHYS 0xca000000UL
#define W 1440
#define H 3040

static const uint8_t *fb;	/* first visible pixel row */
static size_t stride = W * 4;
static int fbfd = -1, from_devmem;
static size_t fb_len;
static uint8_t *fb_base;
static struct fb_var_screeninfo var;

static double now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static int src_open(void)
{
	int fd = open("/dev/mem", O_RDONLY | O_SYNC);
	if (fd >= 0) {
		void *m = mmap(NULL, (size_t)W * 4 * H, PROT_READ, MAP_SHARED, fd, FB_PHYS);
		if (m != MAP_FAILED) {
			fb = m;
			from_devmem = 1;
			return 0;
		}
		close(fd);
	}
	struct fb_fix_screeninfo fix;
	fbfd = open("/dev/fb0", O_RDWR);	/* RDWR: DECON refuses RDONLY mmap */
	if (fbfd < 0) fbfd = open("/dev/fb0", O_RDONLY);
	if (fbfd < 0) { perror("no /dev/mem and no /dev/fb0"); return -1; }
	if (ioctl(fbfd, FBIOGET_FSCREENINFO, &fix) || ioctl(fbfd, FBIOGET_VSCREENINFO, &var)) { perror("fb ioctl"); return -1; }
	stride = fix.line_length;
	fb_len = fix.smem_len ? fix.smem_len : stride * var.yres_virtual;
	fb_base = mmap(NULL, fb_len, PROT_READ, MAP_SHARED, fbfd, 0);
	if (fb_base == MAP_FAILED) { perror("fb mmap"); return -1; }
	fb = fb_base;
	return 0;
}

/* follow page flips on the fbdev path */
static void src_update(void)
{
	if (from_devmem || ioctl(fbfd, FBIOGET_VSCREENINFO, &var)) return;
	size_t off = (size_t)var.yoffset * stride + (size_t)var.xoffset * 4;
	if (off + stride * H <= fb_len) fb = fb_base + off;
}

static int write_all(int fd, const void *buf, size_t n)
{
	const uint8_t *p = buf;
	while (n) {
		ssize_t r = write(fd, p, n);
		if (r <= 0) return -1;
		p += r;
		n -= r;
	}
	return 0;
}

/* grab one downscaled row into dst (ow pixels) */
static int swap_rb;	/* FB_SWAP_RB=1: the panel shows these bytes as RGBA */

static void grab_row(uint32_t *dst, int sy, int s, int ow, uint8_t *tmp)
{
	memcpy(tmp, fb + (size_t)sy * stride, W * 4);	/* one sequential read */
	const uint32_t *src = (const uint32_t *)tmp;
	for (int x = 0; x < ow; x++) {
		uint32_t c = src[x * s];
		if (swap_rb)
			c = (c & 0x0000ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16;
		dst[x] = c | 0xff000000u;
	}
}

static int serve(int out, int s, double fps, int framed)
{
	int ow = W / s, oh = H / s;
	uint32_t *cur = malloc((size_t)ow * oh * 4), *prev = calloc((size_t)ow * oh, 4);
	uint8_t *tmp = malloc(W * 4), *pkt = malloc(4 + (size_t)oh * (4 + ow * 4));
	int first = 1;
	double keep = now();

	if (framed) {
		uint8_t hdr[64] = "IOLFB2";
		struct utsname u;
		uname(&u);
		uint16_t v[4] = { ow, oh, (uint16_t)fps, 0 };
		memcpy(hdr + 8, v, 8);
		snprintf((char *)hdr + 16, 48, "%s %s", u.nodename, u.release);
		if (write_all(out, hdr, sizeof(hdr))) return -1;
	}
	for (;;) {
		double t0 = now();
		src_update();
		uint8_t *p = pkt + 4;
		uint32_t n = 0;
		for (int y = 0; y < oh; y++) {
			uint32_t *row = cur + (size_t)y * ow;
			grab_row(row, y * s, s, ow, tmp);
			if (!framed) continue;
			if (!first && !memcmp(row, prev + (size_t)y * ow, ow * 4)) continue;
			uint16_t yy[2] = { y, 0 };
			memcpy(p, yy, 4);
			memcpy(p + 4, row, ow * 4);
			p += 4 + ow * 4;
			n++;
		}
		if (!framed) {
			if (write_all(out, cur, (size_t)ow * oh * 4)) return 0;
		} else if (n || now() - keep > 1.0) {
			memcpy(pkt, &n, 4);
			if (write_all(out, pkt, p - pkt)) return 0;
			keep = now();
			uint32_t *t = prev; prev = cur; cur = t;
		}
		first = 0;
		double dt = now() - t0, want = 1.0 / fps;
		if (dt < want) usleep((useconds_t)((want - dt) * 1e6));
	}
}

int main(int argc, char **argv)
{
	int port = 0, a = 1;
	if (argc > 2 && !strcmp(argv[1], "--listen")) { port = atoi(argv[2]); a = 3; }
	int s = argc > a ? atoi(argv[a]) : (port ? 3 : 2);
	double fps = argc > a + 1 ? atof(argv[a + 1]) : 20;
	if (s < 1 || s > 8) s = 2;
	if (fps < 1) fps = 1;
	signal(SIGPIPE, SIG_IGN);
	swap_rb = getenv("FB_SWAP_RB") && atoi(getenv("FB_SWAP_RB"));
	if (src_open()) return 1;
	fprintf(stderr, "fbgrab: %dx%d, scale 1/%d, <=%.0f fps, from %s\n",
		W / s, H / s, s, fps, from_devmem ? "/dev/mem" : "/dev/fb0");
	if (!port) return serve(1, s, fps, 0);

	int ls = socket(AF_INET, SOCK_STREAM, 0), one = 1;
	setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	struct sockaddr_in sa = { .sin_family = AF_INET, .sin_port = htons(port) };
	if (bind(ls, (struct sockaddr *)&sa, sizeof(sa)) || listen(ls, 1)) { perror("listen"); return 1; }
	for (;;) {
		int c = accept(ls, NULL, NULL);
		if (c < 0) continue;
		setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
		/* a dead client (phone side never sees a FIN) must not wedge us */
		struct timeval tv = { .tv_sec = 5 };
		setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
		serve(c, s, fps, 1);
		close(c);
	}
}
