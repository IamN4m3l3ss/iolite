/* reg: 32-bit MMIO peek/poke via /dev/mem.
 *   reg ADDR [COUNT]      read COUNT words (default 1)
 *   reg ADDR = VALUE      write one word, then read it back */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: reg ADDR [COUNT | = VALUE]\n"); return 2; }
	uint64_t a = strtoull(argv[1], NULL, 0);
	int wr = argc > 3 && !strcmp(argv[2], "=");
	unsigned n = (!wr && argc > 2) ? strtoul(argv[2], NULL, 0) : 1;
	int fd = open("/dev/mem", (wr ? O_RDWR : O_RDONLY) | O_SYNC);
	if (fd < 0) { perror("/dev/mem"); return 1; }
	uint64_t base = a & ~0xfffULL, len = ((a + n * 4 - base) + 0xfff) & ~0xfffULL;
	volatile uint32_t *m = mmap(NULL, len, PROT_READ | (wr ? PROT_WRITE : 0), MAP_SHARED, fd, base);
	if (m == MAP_FAILED) { perror("mmap"); return 1; }
	volatile uint32_t *p = (volatile uint32_t *)((volatile char *)m + (a - base));
	if (wr) *p = (uint32_t)strtoul(argv[3], NULL, 0);
	for (unsigned i = 0; i < n; i++)
		printf("%#010llx: %#010x\n", (unsigned long long)(a + i * 4), p[i]);
	return 0;
}
