/* fbsplash: show a raw BGRA image on /dev/fb0 and keep the fd open.
 * Samsung DECON (4.14) has no kernel mapping (write() -> ENODEV) and turns
 * the panel off when the last fd is closed, so: mmap + pan, then stay alive.
 * usage: fbsplash IMAGE.bgra [--info]   (IMAGE = width*height*4 bytes) */
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	struct fb_fix_screeninfo fix;
	struct fb_var_screeninfo var;
	int fd = open("/dev/fb0", O_RDWR);
	if (fd < 0) { perror("open fb0"); return 1; }
	if (ioctl(fd, FBIOGET_FSCREENINFO, &fix) || ioctl(fd, FBIOGET_VSCREENINFO, &var)) { perror("ioctl get"); return 1; }
	printf("id=%.16s smem_start=%#lx smem_len=%u line_length=%u\n", fix.id, fix.smem_start, fix.smem_len, fix.line_length);
	printf("xres=%u yres=%u xvirt=%u yvirt=%u bpp=%u off=(%u,%u) R%u/%u G%u/%u B%u/%u A%u/%u\n",
	       var.xres, var.yres, var.xres_virtual, var.yres_virtual, var.bits_per_pixel, var.xoffset, var.yoffset,
	       var.red.offset, var.red.length, var.green.offset, var.green.length, var.blue.offset, var.blue.length,
	       var.transp.offset, var.transp.length);
	fflush(stdout);
	if (argc < 2 || (argc > 2 && !strcmp(argv[2], "--info"))) return 0;

	if (ioctl(fd, FBIOBLANK, FB_BLANK_UNBLANK)) perror("FBIOBLANK unblank (continuing)");
	size_t len = fix.smem_len ? fix.smem_len : (size_t)fix.line_length * var.yres_virtual;
	unsigned char *fb = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (fb == MAP_FAILED) { perror("mmap"); return 1; }

	int img = open(argv[1], O_RDONLY);
	struct stat st;
	if (img < 0 || fstat(img, &st)) { perror("image"); return 1; }
	size_t row = (size_t)var.xres * 4, rows = st.st_size / row;
	if (rows > var.yres) rows = var.yres;
	unsigned char *line = malloc(row);
	/* Samsung 4.14 DECON reports BGRA but scans out RGBA: the flasher init
	 * exports FB_SWAP_RB=1 so images keep their colours on the panel */
	int swap = getenv("FB_SWAP_RB") && atoi(getenv("FB_SWAP_RB"));
	for (size_t y = 0; y < rows; y++) {
		if (read(img, line, row) != (ssize_t)row) break;
		if (swap)
			for (size_t x = 0; x < row; x += 4) {
				unsigned char t = line[x]; line[x] = line[x + 2]; line[x + 2] = t;
			}
		memcpy(fb + y * fix.line_length, line, row);
	}
	close(img);
	msync(fb, len, MS_SYNC);
	var.xoffset = 0; var.yoffset = 0;
	if (ioctl(fd, FBIOPAN_DISPLAY, &var)) perror("FBIOPAN_DISPLAY");
	printf("drawn %zu rows; holding /dev/fb0 open\n", rows);
	fflush(stdout);
	if (argc > 2 && !strcmp(argv[2], "--exit")) return 0;
	for (;;) pause();
}
