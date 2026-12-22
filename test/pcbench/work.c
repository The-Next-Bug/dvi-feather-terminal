// letni-pc's CPU benchmark (bd adn.13): the work, built twice by build.sh,
// as 16-bit real-mode code (gcc -m16, as DOS programs) and as 32-bit
// protected-mode code (gcc -m32, as DOS extenders' games). Freestanding:
// no C library. A mix of what programs do: table and bit arithmetic (a
// CRC), block moves and fills, string search, a sort (calls and the
// stack), a byte-code interpreter (branches through a table), multiply
// and divide. bench_run returns a checksum, the same for both builds.

#include <stddef.h>
#include <stdint.h>

#ifndef REPS
#define REPS 24 // about 30 million instructions a phase
#endif

void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
uint32_t bench_run(void);

void *memcpy(void *d, const void *s, size_t n) {
	uint8_t *dp = d;
	const uint8_t *sp = s;
	while (n--) {
		*dp++ = *sp++;
	}
	return d;
}

void *memset(void *d, int c, size_t n) {
	uint8_t *dp = d;
	while (n--) {
		*dp++ = (uint8_t)c;
	}
	return d;
}

#define BUF 4096
#define ITEMS 512

static uint8_t buf[BUF], buf2[BUF];
static uint32_t items[ITEMS];
static uint32_t seed;

static uint32_t rnd(void) {
	seed = seed * 1103515245u + 12345u;
	return seed >> 8;
}

static uint32_t crc32(const uint8_t *p, size_t n) {
	uint32_t c = 0xffffffffu;
	while (n--) {
		c ^= *p++;
		for (int k = 0; k < 8; ++k) {
			c = c & 1 ? (c >> 1) ^ 0xedb88320u : c >> 1;
		}
	}
	return ~c;
}

static void sort(uint32_t *a, int lo, int hi) {
	while (lo < hi) {
		uint32_t pivot = a[(lo + hi) / 2];
		int i = lo, j = hi;
		while (i <= j) {
			while (a[i] < pivot) {
				++i;
			}
			while (a[j] > pivot) {
				--j;
			}
			if (i <= j) {
				uint32_t t = a[i];
				a[i++] = a[j];
				a[j--] = t;
			}
		}
		if (j - lo < hi - i) {
			sort(a, lo, j);
			lo = i;
		} else {
			sort(a, i, hi);
			hi = j;
		}
	}
}

static int search(const uint8_t *hay, int n, const uint8_t *needle, int m) {
	int found = 0;
	for (int i = 0; i + m <= n; ++i) {
		int k = 0;
		while (k < m && hay[i + k] == needle[k]) {
			++k;
		}
		found += k == m;
	}
	return found;
}

// A stack machine: the primes below 200 (46), by trial division. JZ pops
// and jumps when the value is 0.
enum { PUSH, LOAD, STORE, ADD, MOD, JZ, JMP, LT, HALT };
static const uint8_t program[] = {
	PUSH, 0, STORE, 2,                        //  0: count = 0
	PUSH, 2, STORE, 0,                        //  4: n = 2
	LOAD, 0, PUSH, 200, LT, JZ, 58,           //  8: while n < 200
	PUSH, 2, STORE, 1,                        // 15:   d = 2
	LOAD, 1, LOAD, 0, LT, JZ, 42,             // 19:   while d < n
	LOAD, 0, LOAD, 1, MOD, JZ, 49,            // 26:     n % d == 0: not prime
	LOAD, 1, PUSH, 1, ADD, STORE, 1, JMP, 19, // 33:     d++
	LOAD, 2, PUSH, 1, ADD, STORE, 2,          // 42:   count++
	LOAD, 0, PUSH, 1, ADD, STORE, 0, JMP, 8,  // 49:   n++
	LOAD, 2, HALT,                            // 58: count
};

static uint32_t interpret(void) {
	int32_t stack[16], vars[4] = {0};
	int sp = 0, pc = 0;
	for (;;) {
		switch (program[pc++]) {
		case PUSH: stack[sp++] = program[pc++]; break;
		case LOAD: stack[sp++] = vars[program[pc++]]; break;
		case STORE: vars[program[pc++]] = stack[--sp]; break;
		case ADD: --sp; stack[sp - 1] += stack[sp]; break;
		case MOD: --sp; stack[sp - 1] %= stack[sp]; break;
		case LT: --sp; stack[sp - 1] = stack[sp - 1] < stack[sp]; break;
		case JZ: pc = stack[--sp] ? pc + 1 : program[pc]; break;
		case JMP: pc = program[pc]; break;
		default: return (uint32_t)stack[sp - 1];
		}
	}
}

static uint32_t arith(void) {
	uint32_t s = 0;
	for (uint32_t i = 1; i < 2000; ++i) {
		s += (i * i) / (i % 13 + 1) + (s >> 3) % (i | 1);
	}
	return s;
}

uint32_t bench_run(void) {
	uint32_t sum = 0;
	seed = 1;
	for (int r = 0; r < REPS; ++r) {
		for (int i = 0; i < BUF; ++i) {
			buf[i] = (uint8_t)rnd();
		}
		sum += crc32(buf, BUF);
		memcpy(buf2, buf, BUF);
		memset(buf, 'a', BUF / 2);
		sum += (uint32_t)search(buf2, BUF, buf2 + 100, 3);
		sum += (uint32_t)search(buf, BUF, (const uint8_t *)"aaaa", 4);
		for (int i = 0; i < ITEMS; ++i) {
			items[i] = rnd();
		}
		sort(items, 0, ITEMS - 1);
		for (int i = 1; i < ITEMS; ++i) {
			sum += items[i] < items[i - 1]; // 0 when sorted
		}
		sum += items[ITEMS / 2];
		sum += interpret();
		sum += arith();
	}
	return sum;
}
