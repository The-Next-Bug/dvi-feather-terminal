#ifndef MD5_H
#define MD5_H

// MD5 (RFC 1321), for checking what the ESP32-C3's ROM loader wrote: its
// SPI_FLASH_MD5 reads a region of the module's flash back and digests it
// (espflash.c, bd xir.17.12.5). Not for anything secret. Portable C.

#include <stddef.h>
#include <stdint.h>

#define MD5_DIGEST 16

typedef struct {
	uint32_t state[4];
	uint64_t length; // bytes so far
	uint8_t block[64];
} md5_t;

void md5_init(md5_t *m);
void md5_update(md5_t *m, const void *data, size_t len);
void md5_final(md5_t *m, uint8_t digest[MD5_DIGEST]);

#endif
