/*
 * fbgrab: stream the d2s panel to the PC viewer (platform/tools/fbview/view.py).
 *
 *   fbgrab --listen PORT [SCALE] [FPS]   serve forever, one client at a time
 *   fbgrab [SCALE] [FPS]                 old mode: raw BGRA frames on stdout
 *
 * Sources, best first, re-chosen while streaming:
 *  1. wlr-screencopy from the running compositor (only when built with
 *     -DFBGRAB_WAYLAND, i.e. the native build on the phone, see build-phone.sh;
 *     into a linear dmabuf when the compositor offers one: a GPU blit, where a
 *     wl_shm copy is a glReadPixels that stalls the compositor ~100 ms a frame;
 *     the scanout buffers of the exynos9825-decon driver are ordinary RAM
 *     that /dev/mem may not map under STRICT_DEVMEM)
 *  2. /dev/fb0 when it is exynos9825-decon's fbdev (fbcon, no compositor)
 *  3. the boot framebuffer at 0xca000000 via /dev/mem (initramfs, simpledrm)
 *  4. any /dev/fb0 at its pan offset (Samsung 4.14 flasher: no /dev/mem)
 *
 * Wire format (TCP): a 64-byte header
 *   "IOLFB2\0\0", u16 width, u16 height, u16 fps, u16 0, char label[48]
 * then per frame: u32 nrows, followed by nrows * (u16 y, u16 0, width*4 bytes
 * BGRX).  Only rows that changed since the last frame are sent; the first
 * frame is complete.  nrows == 0 is a keepalive.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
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

static double now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* ---- framebuffer sources (2-4) ---- */

static const uint8_t *fb;	/* first visible pixel row */
static size_t stride = W * 4;
static int fbfd = -1, from_devmem;
static size_t fb_len;
static uint8_t *fb_base;
static struct fb_var_screeninfo var;
static int swap_rb;	/* FB_SWAP_RB=1: the panel shows these bytes as RGBA */
static int debug;	/* FBGRAB_DEBUG=1: log every frame and its source */

static int fb0_open(void)
{
	struct fb_fix_screeninfo fix;
	fbfd = open("/dev/fb0", O_RDWR);	/* RDWR: Samsung DECON refuses RDONLY mmap */
	if (fbfd < 0) fbfd = open("/dev/fb0", O_RDONLY);
	if (fbfd < 0) return -1;
	if (ioctl(fbfd, FBIOGET_FSCREENINFO, &fix) || ioctl(fbfd, FBIOGET_VSCREENINFO, &var)) goto fail;
	stride = fix.line_length;
	fb_len = fix.smem_len ? fix.smem_len : stride * var.yres_virtual;
	fb_base = mmap(NULL, fb_len, PROT_READ, MAP_SHARED, fbfd, 0);
	if (fb_base == MAP_FAILED) goto fail;
	fb = fb_base;
	return 0;
fail:
	close(fbfd);
	fbfd = -1;
	return -1;
}

static int devmem_open(void)
{
	int fd = open("/dev/mem", O_RDONLY | O_SYNC);
	if (fd < 0) return -1;
	void *m = mmap(NULL, (size_t)W * 4 * H, PROT_READ, MAP_SHARED, fd, FB_PHYS);
	if (m == MAP_FAILED) { close(fd); return -1; }
	fb = m;
	from_devmem = 1;
	return 0;
}

static int fb0_is_decon(void)
{
	char id[32] = "";
	FILE *f = fopen("/sys/class/graphics/fb0/name", "r");
	if (!f) return 0;
	if (!fgets(id, sizeof(id), f)) id[0] = 0;
	fclose(f);
	return !strncmp(id, "exynos9825-deco", 15);	/* fb id is cut at 15 chars */
}

static const char *fbsrc_open(void)
{
	if (fb0_is_decon() && !fb0_open()) return "/dev/fb0 (exynos9825-decon fbdev)";
	if (!devmem_open()) return "/dev/mem 0xca000000";
	if (!fb0_open()) return "/dev/fb0";
	return NULL;
}

/* follow page flips on the fbdev path */
static void fbsrc_update(void)
{
	if (from_devmem || ioctl(fbfd, FBIOGET_VSCREENINFO, &var)) return;
	size_t off = (size_t)var.yoffset * stride + (size_t)var.xoffset * 4;
	if (off + stride * H <= fb_len) fb = fb_base + off;
}

/* downscale one source row (W BGRX pixels) into dst (ow pixels) */
static void scale_row(uint32_t *dst, const uint32_t *src, int s, int ow, int swap)
{
	for (int x = 0; x < ow; x++) {
		uint32_t c = src[x * s];
		if (swap)
			c = (c & 0x0000ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16;
		dst[x] = c | 0xff000000u;
	}
}

static void fbsrc_grab(uint32_t *cur, int s, uint8_t *tmp)
{
	int ow = W / s, oh = H / s;
	fbsrc_update();
	for (int y = 0; y < oh; y++) {
		memcpy(tmp, fb + (size_t)y * s * stride, W * 4);	/* one sequential read */
		scale_row(cur + (size_t)y * ow, (const uint32_t *)tmp, s, ow, swap_rb);
	}
}

/* ---- source 1: wlr-screencopy ---- */

#ifdef FBGRAB_WAYLAND
#include <wayland-client.h>
#include <gbm.h>
#include <drm_fourcc.h>
#include <linux/dma-buf.h>
#include "wlr-screencopy-unstable-v1-client-protocol.h"
#include "linux-dmabuf-v1-client-protocol.h"

static int dma_disabled;	/* the dmabuf path failed once: shm from then on */

static struct {
	struct wl_display *dpy;
	struct wl_registry *reg;
	struct wl_shm *shm;
	struct wl_output *output;
	struct zwlr_screencopy_manager_v1 *mgr;
	struct wl_buffer *buf;
	uint8_t *data;
	size_t size;
	uint32_t format, w, h, stride, flags;
	struct zwlr_screencopy_frame_v1 *frame;
	int state;		/* 0 idle, 1 waiting, 2 ready, -1 failed */
	double next_try;
	uint32_t mgr_version;

	/* what the compositor offered for the current frame */
	uint32_t shm_fmt, shm_w, shm_h, shm_stride, dma_fmt, dma_w, dma_h;
	int shm_offered, dma_offered;

	/* dmabuf target: a linear gbm buffer, mapped for reading */
	struct zwp_linux_dmabuf_v1 *dmabuf;
	int gbm_fd;
	struct gbm_device *gbm;
	struct gbm_bo *bo;
	struct wl_buffer *dbuf;
	int bo_fd;
	uint8_t *dmap;
	size_t dsize;
	uint32_t dfmt, dstride, doff;

	int using_dma, swap;		/* the frame in flight */
	uint8_t row[W * 4];		/* one row copied out of uncached dmabuf memory */
} wl = { .gbm_fd = -1, .bo_fd = -1 };

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, wl_shm_interface.name))
		wl.shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, wl_output_interface.name) && !wl.output)
		wl.output = wl_registry_bind(r, name, &wl_output_interface, 1);
	else if (!strcmp(iface, zwlr_screencopy_manager_v1_interface.name)) {
		/* v2: copy_with_damage, so a static screen costs the compositor nothing */
		wl.mgr_version = ver < 3 ? ver : 3;
		wl.mgr = wl_registry_bind(r, name, &zwlr_screencopy_manager_v1_interface, wl.mgr_version);
	} else if (!strcmp(iface, zwp_linux_dmabuf_v1_interface.name) && ver >= 3)
		wl.dmabuf = wl_registry_bind(r, name, &zwp_linux_dmabuf_v1_interface, 3);
}

static void dma_free(void)
{
	if (wl.dbuf) wl_buffer_destroy(wl.dbuf);
	if (wl.dmap) munmap(wl.dmap, wl.dsize);
	if (wl.bo_fd >= 0) close(wl.bo_fd);
	if (wl.bo) gbm_bo_destroy(wl.bo);
	wl.dbuf = NULL, wl.dmap = NULL, wl.bo = NULL, wl.bo_fd = -1;
}

static void dma_off(const char *why)
{
	if (!dma_disabled) fprintf(stderr, "fbgrab: dmabuf capture off (%s), using shm\n", why);
	dma_disabled = 1;
	dma_free();
}

/* A linear buffer the compositor can render into; 1 when ready. */
static int dma_setup(uint32_t fmt)
{
	if (dma_disabled || !wl.dmabuf) return 0;
	if (fmt != DRM_FORMAT_XRGB8888 && fmt != DRM_FORMAT_ARGB8888 &&
	    fmt != DRM_FORMAT_XBGR8888 && fmt != DRM_FORMAT_ABGR8888) return 0;
	if (!wl.gbm) {
		wl.gbm_fd = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
		if (wl.gbm_fd < 0 || !(wl.gbm = gbm_create_device(wl.gbm_fd))) { dma_off("no gbm device"); return 0; }
	}
	if (wl.dbuf && wl.dfmt == fmt) return 1;
	dma_free();
	wl.bo = gbm_bo_create(wl.gbm, W, H, fmt, GBM_BO_USE_LINEAR | GBM_BO_USE_RENDERING);
	if (!wl.bo) { dma_off("gbm_bo_create"); return 0; }
	wl.bo_fd = gbm_bo_get_fd(wl.bo);
	wl.dstride = gbm_bo_get_stride(wl.bo);
	uint32_t off = gbm_bo_get_offset(wl.bo, 0);
	wl.dsize = (size_t)off + (size_t)wl.dstride * H;
	wl.dmap = mmap(NULL, wl.dsize, PROT_READ, MAP_SHARED, wl.bo_fd, 0);
	if (wl.bo_fd < 0 || wl.dmap == MAP_FAILED) { wl.dmap = NULL; dma_off("mmap"); return 0; }
	struct zwp_linux_buffer_params_v1 *pr = zwp_linux_dmabuf_v1_create_params(wl.dmabuf);
	zwp_linux_buffer_params_v1_add(pr, wl.bo_fd, 0, off, wl.dstride,
				       DRM_FORMAT_MOD_LINEAR >> 32, DRM_FORMAT_MOD_LINEAR & 0xffffffff);
	wl.dbuf = zwp_linux_buffer_params_v1_create_immed(pr, W, H, fmt, 0);
	zwp_linux_buffer_params_v1_destroy(pr);
	wl.dfmt = fmt;
	wl.doff = off;
	fprintf(stderr, "fbgrab: capturing into a dmabuf (%.4s, stride %u)\n", (char *)&fmt, wl.dstride);
	return 1;
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener reg_listener = { reg_global, reg_remove };

static void wl_drop(void)
{
	if (!wl.dpy) return;
	/* a protocol error during a dmabuf copy: the compositor refused our
	 * buffer, use shm from now on. A compositor that went away (restart)
	 * says nothing about dmabuf. */
	if (wl.using_dma && wl_display_get_error(wl.dpy) == EPROTO)
		dma_off("protocol error during a dmabuf copy");
	dma_free();
	if (wl.dmabuf) zwp_linux_dmabuf_v1_destroy(wl.dmabuf);
	if (wl.gbm) gbm_device_destroy(wl.gbm);
	if (wl.gbm_fd >= 0) close(wl.gbm_fd);
	if (wl.frame) zwlr_screencopy_frame_v1_destroy(wl.frame);
	if (wl.buf) wl_buffer_destroy(wl.buf);
	if (wl.data) munmap(wl.data, wl.size);
	wl_display_disconnect(wl.dpy);
	memset(&wl, 0, sizeof(wl));
	wl.gbm_fd = wl.bo_fd = -1;
	wl.next_try = now() + 2;
	fprintf(stderr, "fbgrab: compositor gone, back to the framebuffer\n");
}

static int wl_up(void)
{
	if (wl.dpy) return 1;
	if (now() < wl.next_try) return 0;
	wl.next_try = now() + 2;
	if (!(wl.dpy = wl_display_connect(NULL))) return 0;
	wl.reg = wl_display_get_registry(wl.dpy);
	wl_registry_add_listener(wl.reg, &reg_listener, NULL);
	if (wl_display_roundtrip(wl.dpy) < 0 || !wl.shm || !wl.output || !wl.mgr) {
		wl_drop();
		return 0;
	}
	fprintf(stderr, "fbgrab: capturing from the compositor (wlr-screencopy)\n");
	return 1;
}

static int copy_shm(struct zwlr_screencopy_frame_v1 *f)
{
	uint32_t fmt = wl.shm_fmt, w = wl.shm_w, h = wl.shm_h, st = wl.shm_stride;
	if (w != W || h != H || st < W * 4 ||
	    (fmt != WL_SHM_FORMAT_XRGB8888 && fmt != WL_SHM_FORMAT_ARGB8888 &&
	     fmt != WL_SHM_FORMAT_XBGR8888 && fmt != WL_SHM_FORMAT_ABGR8888))
		return -1;
	if (!wl.buf || wl.format != fmt || wl.stride != st) {
		if (wl.buf) { wl_buffer_destroy(wl.buf); munmap(wl.data, wl.size); wl.buf = NULL; }
		size_t size = (size_t)st * h;
		int fd = memfd_create("fbgrab", MFD_CLOEXEC);
		if (fd < 0 || ftruncate(fd, size)) { if (fd >= 0) close(fd); return -1; }
		wl.data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (wl.data == MAP_FAILED) { wl.data = NULL; close(fd); return -1; }
		struct wl_shm_pool *pool = wl_shm_create_pool(wl.shm, fd, size);
		wl.buf = wl_shm_pool_create_buffer(pool, 0, w, h, st, fmt);
		wl_shm_pool_destroy(pool);
		close(fd);
		wl.size = size, wl.format = fmt, wl.w = w, wl.h = h, wl.stride = st;
	}
	wl.using_dma = 0;
	wl.swap = fmt == WL_SHM_FORMAT_XBGR8888 || fmt == WL_SHM_FORMAT_ABGR8888;
	if (wl.mgr_version >= 2)
		zwlr_screencopy_frame_v1_copy_with_damage(f, wl.buf);
	else
		zwlr_screencopy_frame_v1_copy(f, wl.buf);
	return 0;
}

/* All buffer offers are in: dmabuf when possible, else shm. */
static void fr_buffer_done(void *d, struct zwlr_screencopy_frame_v1 *f)
{
	if (wl.dma_offered && wl.dma_w == W && wl.dma_h == H && dma_setup(wl.dma_fmt)) {
		wl.using_dma = 1;
		wl.swap = wl.dma_fmt == DRM_FORMAT_XBGR8888 || wl.dma_fmt == DRM_FORMAT_ABGR8888;
		zwlr_screencopy_frame_v1_copy_with_damage(f, wl.dbuf);
		return;
	}
	if (!wl.shm_offered || copy_shm(f)) wl.state = -1;
}

static void fr_buffer(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t fmt, uint32_t w, uint32_t h, uint32_t st)
{
	wl.shm_fmt = fmt, wl.shm_w = w, wl.shm_h = h, wl.shm_stride = st, wl.shm_offered = 1;
	if (wl.mgr_version < 3 && copy_shm(f))	/* no buffer_done before v3 */
		wl.state = -1;
}
static void fr_dmabuf(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t fmt, uint32_t w, uint32_t h)
{
	wl.dma_fmt = fmt, wl.dma_w = w, wl.dma_h = h, wl.dma_offered = 1;
}
static void fr_flags(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t flags) { wl.flags = flags; }
static void fr_ready(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t a, uint32_t b, uint32_t c) { wl.state = 2; }
static void fr_failed(void *d, struct zwlr_screencopy_frame_v1 *f)
{
	if (wl.using_dma) dma_off("copy failed");
	wl.state = -1;
}
static void fr_damage(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {}
static const struct zwlr_screencopy_frame_v1_listener fr_listener = {
	.buffer = fr_buffer, .flags = fr_flags, .ready = fr_ready, .failed = fr_failed,
	.damage = fr_damage, .linux_dmabuf = fr_dmabuf, .buffer_done = fr_buffer_done,
};

/* 1: cur holds a new frame; 0: none within timeout; -1: lost the compositor */
static int wl_grab(uint32_t *cur, int s, double timeout)
{
	if (!wl.frame) {
		wl.frame = zwlr_screencopy_manager_v1_capture_output(wl.mgr, 0, wl.output);
		zwlr_screencopy_frame_v1_add_listener(wl.frame, &fr_listener, NULL);
		wl.state = 1;
		wl.shm_offered = wl.dma_offered = wl.using_dma = 0;
	}
	double end = now() + timeout;
	while (wl.state == 1) {
		while (wl_display_prepare_read(wl.dpy))
			if (wl_display_dispatch_pending(wl.dpy) < 0) goto lost;
		if (wl_display_flush(wl.dpy) < 0 && errno != EAGAIN) { wl_display_cancel_read(wl.dpy); goto lost; }
		int ms = (int)((end - now()) * 1000);
		struct pollfd p = { wl_display_get_fd(wl.dpy), POLLIN, 0 };
		if (ms <= 0 || poll(&p, 1, ms) <= 0) { wl_display_cancel_read(wl.dpy); return 0; }
		if (wl_display_read_events(wl.dpy) < 0 || wl_display_dispatch_pending(wl.dpy) < 0) goto lost;
	}
	zwlr_screencopy_frame_v1_destroy(wl.frame);
	wl.frame = NULL;
	if (wl.state < 0) {
		if (wl.using_dma || dma_disabled) { wl.state = 0; wl.using_dma = 0; return 0; }	/* retry with shm */
		goto lost;
	}
	int ow = W / s, oh = H / s;
	int inv = wl.flags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT;
	if (wl.using_dma) {
		/* waits for the compositor's blit (implicit fence), then reads the
		 * rows we need: the mapping is uncached, so copy each row out whole */
		struct dma_buf_sync sync = { DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ };
		ioctl(wl.bo_fd, DMA_BUF_IOCTL_SYNC, &sync);
		for (int y = 0; y < oh; y++) {
			int sy = inv ? H - 1 - y * s : y * s;
			memcpy(wl.row, wl.dmap + wl.doff + (size_t)sy * wl.dstride, W * 4);
			scale_row(cur + (size_t)y * ow, (const uint32_t *)wl.row, s, ow, wl.swap);
		}
		sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
		ioctl(wl.bo_fd, DMA_BUF_IOCTL_SYNC, &sync);
	} else {
		for (int y = 0; y < oh; y++) {
			int sy = inv ? H - 1 - y * s : y * s;
			scale_row(cur + (size_t)y * ow, (const uint32_t *)(wl.data + (size_t)sy * wl.stride), s, ow, wl.swap);
		}
	}
	wl.using_dma = 0;
	wl.state = 0;
	return 1;
lost:
	wl_drop();
	return -1;
}
#endif

/* Fill cur with the next frame. 1: new frame, 0: nothing new within timeout. */
static int grab(uint32_t *cur, int s, uint8_t *tmp, double timeout)
{
#ifdef FBGRAB_WAYLAND
	if (wl_up()) {
		int r = wl_grab(cur, s, timeout);
		if (debug) fprintf(stderr, "%.3f screencopy %s\n", now(), r > 0 ? "frame" : r ? "lost" : "no change");
		if (r >= 0) return r;
	}
#else
	(void)timeout;
#endif
	if (!fb) return 0;
	if (debug) fprintf(stderr, "%.3f framebuffer frame\n", now());
	fbsrc_grab(cur, s, tmp);
	return 1;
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
		/* a static screen produces no compositor frames: wait at most until
		 * the next keepalive is due */
		if (grab(cur, s, tmp, 1.0)) {
			uint8_t *p = pkt + 4;
			uint32_t n = 0;
			for (int y = 0; framed && y < oh; y++) {
				uint32_t *row = cur + (size_t)y * ow;
				if (!first && !memcmp(row, prev + (size_t)y * ow, ow * 4)) continue;
				uint16_t yy[2] = { y, 0 };
				memcpy(p, yy, 4);
				memcpy(p + 4, row, ow * 4);
				p += 4 + ow * 4;
				n++;
			}
			if (!framed) {
				if (write_all(out, cur, (size_t)ow * oh * 4)) return 0;
			} else if (n) {
				memcpy(pkt, &n, 4);
				if (write_all(out, pkt, p - pkt)) return 0;
				keep = now();
				uint32_t *t = prev; prev = cur; cur = t;
			}
			first = 0;
		}
		if (framed && now() - keep > 1.0) {
			uint32_t n = 0;
			if (write_all(out, &n, 4)) return 0;
			keep = now();
		}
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
	debug = getenv("FBGRAB_DEBUG") && atoi(getenv("FBGRAB_DEBUG"));
	const char *src = fbsrc_open();
#ifdef FBGRAB_WAYLAND
	fprintf(stderr, "fbgrab: %dx%d, scale 1/%d, <=%.0f fps, compositor if running, else %s\n",
		W / s, H / s, s, fps, src ? src : "nothing");
#else
	if (!src) { perror("no /dev/mem and no /dev/fb0"); return 1; }
	fprintf(stderr, "fbgrab: %dx%d, scale 1/%d, <=%.0f fps, from %s\n", W / s, H / s, s, fps, src);
#endif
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
