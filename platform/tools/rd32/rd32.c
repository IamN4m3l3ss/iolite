/* rd32 ADDR... : read 32-bit words from /dev/mem with single volatile loads. Read-only. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
int main(int argc, char **argv)
{
	int fd = open("/dev/mem", O_RDONLY | O_SYNC);
	if (fd < 0) { perror("/dev/mem"); return 1; }
	for (int i = 1; i < argc; i++) {
		unsigned long a = strtoul(argv[i], NULL, 16), pg = a & ~0xfffUL;
		volatile uint32_t *p = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, pg);
		if (p == MAP_FAILED) { perror(argv[i]); continue; }
		printf("%08lx: %08x\n", a, p[(a - pg) / 4]);
		munmap((void *)p, 4096);
	}
	return 0;
}
