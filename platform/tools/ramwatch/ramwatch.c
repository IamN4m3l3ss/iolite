/*
 * ramwatch MB SECONDS [ROUNDS]: fill MB of anonymous memory with an
 * address-derived pattern, wait, verify; report corrupted words with their
 * physical address (via /proc/self/pagemap, needs root). Detects other bus
 * masters (GPU, firmware DMA) writing into RAM they do not own.
 */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static uint64_t pat(uint64_t i, unsigned r) { return (i * 0x9e3779b97f4a7c15ull) ^ (0xa5a5000000000000ull + r); }

static uint64_t phys(int pm, void *va)
{
	uint64_t e = 0;
	pread(pm, &e, 8, ((uintptr_t)va / 4096) * 8);
	return (e & (1ull << 63)) ? ((e & ((1ull << 55) - 1)) * 4096 + ((uintptr_t)va & 4095)) : 0;
}

int main(int argc, char **argv)
{
	size_t mb = argc > 1 ? atol(argv[1]) : 1024;
	int secs = argc > 2 ? atoi(argv[2]) : 30, rounds = argc > 3 ? atoi(argv[3]) : 1;
	size_t n = mb * 1024 * 1024 / 8;
	uint64_t *m = mmap(0, n * 8, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
	if (m == MAP_FAILED) { perror("mmap"); return 1; }
	mlock(m, n * 8);
	int pm = open("/proc/self/pagemap", O_RDONLY);
	long bad = 0;
	for (int r = 0; r < rounds; r++) {
		for (size_t i = 0; i < n; i++) m[i] = pat(i, r);
		sleep(secs);
		long rb = 0;
		for (size_t i = 0; i < n; i++) {
			uint64_t want = pat(i, r);
			if (m[i] != want) {
				if (rb < 40)
					printf("round %d: word %zu phys 0x%llx got %016llx want %016llx xor %016llx\n",
					       r, i, (unsigned long long)phys(pm, &m[i]), (unsigned long long)m[i],
					       (unsigned long long)want, (unsigned long long)(m[i] ^ want));
				rb++;
			}
		}
		printf("round %d: %zu MB, %d s, %ld bad words\n", r, mb, secs, rb);
		fflush(stdout);
		bad += rb;
	}
	return bad ? 2 : 0;
}
