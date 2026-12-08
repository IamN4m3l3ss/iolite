/*
 * iolite-touch: inject touch gestures through a uinput touchscreen, for
 * testing the shell's gestures without a finger. Panel pixels (1440x3040).
 *
 *   iolite-touch tap X Y
 *   iolite-touch swipe X1 Y1 X2 Y2 [MS [HOLD]]  (300 ms, 60 Hz steps; HOLD ms
 *                                         before lifting the finger)
 *   iolite-touch hold X Y MS
 *
 * Needs /dev/uinput (root). Waits 400 ms after creating the device so the
 * compositor (libinput) has picked it up.
 */
#include <fcntl.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define W 1440
#define H 3040

static int fd;

static void emit(int type, int code, int val)
{
	struct input_event ev = { .type = type, .code = code, .value = val };
	if (write(fd, &ev, sizeof(ev)) != sizeof(ev))
		perror("write");
}

static void sleep_ms(int ms)
{
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
	nanosleep(&ts, NULL);
}

static void down(int x, int y)
{
	emit(EV_ABS, ABS_MT_SLOT, 0);
	emit(EV_ABS, ABS_MT_TRACKING_ID, 1);
	emit(EV_ABS, ABS_MT_POSITION_X, x);
	emit(EV_ABS, ABS_MT_POSITION_Y, y);
	emit(EV_KEY, BTN_TOUCH, 1);
	emit(EV_ABS, ABS_X, x);
	emit(EV_ABS, ABS_Y, y);
	emit(EV_SYN, SYN_REPORT, 0);
}

static void move(int x, int y)
{
	emit(EV_ABS, ABS_MT_POSITION_X, x);
	emit(EV_ABS, ABS_MT_POSITION_Y, y);
	emit(EV_ABS, ABS_X, x);
	emit(EV_ABS, ABS_Y, y);
	emit(EV_SYN, SYN_REPORT, 0);
}

static void up(void)
{
	emit(EV_ABS, ABS_MT_TRACKING_ID, -1);
	emit(EV_KEY, BTN_TOUCH, 0);
	emit(EV_SYN, SYN_REPORT, 0);
}

static void absinfo(int code, int max)
{
	struct uinput_abs_setup a = { .code = code, .absinfo = { .maximum = max } };
	ioctl(fd, UI_ABS_SETUP, &a);
}

int main(int argc, char **argv)
{
	if (argc < 4) {
		fprintf(stderr, "usage: %s tap X Y | swipe X1 Y1 X2 Y2 [MS [HOLD]] | hold X Y MS\n", argv[0]);
		return 2;
	}
	fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
	if (fd < 0) { perror("/dev/uinput"); return 1; }
	ioctl(fd, UI_SET_EVBIT, EV_KEY);
	ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH);
	ioctl(fd, UI_SET_EVBIT, EV_ABS);
	ioctl(fd, UI_SET_ABSBIT, ABS_X);
	ioctl(fd, UI_SET_ABSBIT, ABS_Y);
	ioctl(fd, UI_SET_ABSBIT, ABS_MT_SLOT);
	ioctl(fd, UI_SET_ABSBIT, ABS_MT_TRACKING_ID);
	ioctl(fd, UI_SET_ABSBIT, ABS_MT_POSITION_X);
	ioctl(fd, UI_SET_ABSBIT, ABS_MT_POSITION_Y);
	ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
	absinfo(ABS_X, W - 1);
	absinfo(ABS_Y, H - 1);
	absinfo(ABS_MT_POSITION_X, W - 1);
	absinfo(ABS_MT_POSITION_Y, H - 1);
	absinfo(ABS_MT_SLOT, 9);
	absinfo(ABS_MT_TRACKING_ID, 65535);
	struct uinput_setup us = { .id = { .bustype = BUS_VIRTUAL, .vendor = 0x1d6b, .product = 0x0104 } };
	strcpy(us.name, "iolite-touch");
	ioctl(fd, UI_DEV_SETUP, &us);
	ioctl(fd, UI_DEV_CREATE);
	sleep_ms(400);

	if (!strcmp(argv[1], "tap")) {
		down(atoi(argv[2]), atoi(argv[3]));
		sleep_ms(60);
		up();
	} else if (!strcmp(argv[1], "hold") && argc >= 5) {
		down(atoi(argv[2]), atoi(argv[3]));
		sleep_ms(atoi(argv[4]));
		up();
	} else if (!strcmp(argv[1], "swipe") && argc >= 6) {
		int x1 = atoi(argv[2]), y1 = atoi(argv[3]), x2 = atoi(argv[4]), y2 = atoi(argv[5]);
		int ms = argc > 6 ? atoi(argv[6]) : 300, steps = ms / 16 > 2 ? ms / 16 : 2;
		down(x1, y1);
		for (int i = 1; i <= steps; i++) {
			sleep_ms(16);
			move(x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps);
		}
		sleep_ms(argc > 7 ? atoi(argv[7]) : 16);
		up();
	} else {
		fprintf(stderr, "bad arguments\n");
		return 2;
	}
	sleep_ms(100);
	ioctl(fd, UI_DEV_DESTROY);
	close(fd);
	return 0;
}
