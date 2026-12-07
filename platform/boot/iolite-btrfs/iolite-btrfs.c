/*
 * iolite-btrfs: the few btrfs operations the d2s initramfs needs for
 * snapshots and rollback, without shipping btrfs-progs (static, tiny).
 *
 *   iolite-btrfs snap SRC DST [ro]   snapshot subvolume SRC as DST
 *   iolite-btrfs ro PATH 0|1         clear/set the read-only flag
 *   iolite-btrfs isro PATH           exit 0 if read-only
 *   iolite-btrfs del PATH            delete subvolume PATH
 */
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <linux/btrfs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int open_parent(const char *path, char *name, size_t n)
{
	char a[4096], b[4096];
	snprintf(a, sizeof(a), "%s", path);
	snprintf(b, sizeof(b), "%s", path);
	snprintf(name, n, "%s", basename(a));
	return open(dirname(b), O_RDONLY | O_DIRECTORY);
}

static int die(const char *what, const char *path)
{
	fprintf(stderr, "iolite-btrfs: %s %s: %s\n", what, path, strerror(errno));
	return 1;
}

int main(int argc, char **argv)
{
	if (argc >= 4 && !strcmp(argv[1], "snap")) {
		struct btrfs_ioctl_vol_args_v2 args = {0};
		int src = open(argv[2], O_RDONLY | O_DIRECTORY);
		if (src < 0) return die("open", argv[2]);
		int dst = open_parent(argv[3], args.name, sizeof(args.name));
		if (dst < 0) return die("open parent of", argv[3]);
		args.fd = src;
		if (argc >= 5 && !strcmp(argv[4], "ro")) args.flags = BTRFS_SUBVOL_RDONLY;
		if (ioctl(dst, BTRFS_IOC_SNAP_CREATE_V2, &args)) return die("snapshot to", argv[3]);
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "ro")) {
		int fd = open(argv[2], O_RDONLY | O_DIRECTORY);
		__u64 f;
		if (fd < 0) return die("open", argv[2]);
		if (ioctl(fd, BTRFS_IOC_SUBVOL_GETFLAGS, &f)) return die("getflags", argv[2]);
		f = atoi(argv[3]) ? f | BTRFS_SUBVOL_RDONLY : f & ~(__u64)BTRFS_SUBVOL_RDONLY;
		if (ioctl(fd, BTRFS_IOC_SUBVOL_SETFLAGS, &f)) return die("setflags", argv[2]);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "isro")) {
		int fd = open(argv[2], O_RDONLY | O_DIRECTORY);
		__u64 f;
		if (fd < 0 || ioctl(fd, BTRFS_IOC_SUBVOL_GETFLAGS, &f)) return 2;
		return f & BTRFS_SUBVOL_RDONLY ? 0 : 1;
	}
	if (argc == 3 && !strcmp(argv[1], "del")) {
		struct btrfs_ioctl_vol_args args = {0};
		int dir = open_parent(argv[2], args.name, sizeof(args.name));
		if (dir < 0) return die("open parent of", argv[2]);
		if (ioctl(dir, BTRFS_IOC_SNAP_DESTROY, &args)) return die("delete", argv[2]);
		return 0;
	}
	fprintf(stderr, "usage: iolite-btrfs snap SRC DST [ro] | ro PATH 0|1 | isro PATH | del PATH\n");
	return 2;
}
