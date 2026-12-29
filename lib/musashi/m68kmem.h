#ifndef M68KMEM_H
#define M68KMEM_H

// The CPU's memory, inlined in Musashi's handlers (ours, not upstream's: there
// each access is a call to the machine). MIT, as Musashi.
//
// Pages of 64 KB by 24 bits of address and A31, the bits a Mac LC's V8 looks
// at: 256 with A31 clear, then 256 with it set. A page is plain memory, the
// guest's bytes in its own order (high byte first), or NULL: the machine's
// functions below. Reads and writes have a table each, so ROM is a page to read and a
// function to write. An access over a page's end is always a function's,
// which may split it.

#include <stdint.h>
#include <string.h>

#define M68K_PAGE_BITS 16u
#define M68K_PAGE_SIZE (1u << M68K_PAGE_BITS)
#define M68K_PAGES 512u

extern const uint8_t *m68k_read_page[M68K_PAGES];
extern uint8_t *m68k_write_page[M68K_PAGES];

unsigned int m68k_slow_read_8(unsigned int address);
unsigned int m68k_slow_read_16(unsigned int address);
unsigned int m68k_slow_read_32(unsigned int address);
void m68k_slow_write_8(unsigned int address, unsigned int value);
void m68k_slow_write_16(unsigned int address, unsigned int value);
void m68k_slow_write_32(unsigned int address, unsigned int value);

#define M68K_PAGE_OF(a) (((a) >> M68K_PAGE_BITS & 0xffu) + ((a) >> 31 << 8))
#define M68K_IN_PAGE(a) ((a) & (M68K_PAGE_SIZE - 1u))

static inline unsigned int m68k_fast_read_8(unsigned int a) {
	const uint8_t *p = m68k_read_page[M68K_PAGE_OF(a)];
	return __builtin_expect(p != NULL, 1) ? p[M68K_IN_PAGE(a)] : m68k_slow_read_8(a);
}

static inline unsigned int m68k_fast_read_16(unsigned int a) {
	const uint8_t *p = m68k_read_page[M68K_PAGE_OF(a)];
	if (__builtin_expect(p != NULL && M68K_IN_PAGE(a) <= M68K_PAGE_SIZE - 2u, 1)) {
		uint16_t v;
		memcpy(&v, p + M68K_IN_PAGE(a), sizeof v);
		return __builtin_bswap16(v);
	}
	return m68k_slow_read_16(a);
}

static inline unsigned int m68k_fast_read_32(unsigned int a) {
	const uint8_t *p = m68k_read_page[M68K_PAGE_OF(a)];
	if (__builtin_expect(p != NULL && M68K_IN_PAGE(a) <= M68K_PAGE_SIZE - 4u, 1)) {
		uint32_t v;
		memcpy(&v, p + M68K_IN_PAGE(a), sizeof v);
		return __builtin_bswap32(v);
	}
	return m68k_slow_read_32(a);
}

static inline void m68k_fast_write_8(unsigned int a, unsigned int value) {
	uint8_t *p = m68k_write_page[M68K_PAGE_OF(a)];
	if (__builtin_expect(p != NULL, 1)) {
		p[M68K_IN_PAGE(a)] = (uint8_t)value;
	} else {
		m68k_slow_write_8(a, value);
	}
}

static inline void m68k_fast_write_16(unsigned int a, unsigned int value) {
	uint8_t *p = m68k_write_page[M68K_PAGE_OF(a)];
	if (__builtin_expect(p != NULL && M68K_IN_PAGE(a) <= M68K_PAGE_SIZE - 2u, 1)) {
		const uint16_t v = __builtin_bswap16((uint16_t)value);
		memcpy(p + M68K_IN_PAGE(a), &v, sizeof v);
	} else {
		m68k_slow_write_16(a, value);
	}
}

static inline void m68k_fast_write_32(unsigned int a, unsigned int value) {
	uint8_t *p = m68k_write_page[M68K_PAGE_OF(a)];
	if (__builtin_expect(p != NULL && M68K_IN_PAGE(a) <= M68K_PAGE_SIZE - 4u, 1)) {
		const uint32_t v = __builtin_bswap32(value);
		memcpy(p + M68K_IN_PAGE(a), &v, sizeof v);
	} else {
		m68k_slow_write_32(a, value);
	}
}

#define m68k_read_memory_8(a) m68k_fast_read_8(a)
#define m68k_read_memory_16(a) m68k_fast_read_16(a)
#define m68k_read_memory_32(a) m68k_fast_read_32(a)
#define m68k_write_memory_8(a, v) m68k_fast_write_8(a, v)
#define m68k_write_memory_16(a, v) m68k_fast_write_16(a, v)
#define m68k_write_memory_32(a, v) m68k_fast_write_32(a, v)

#endif
