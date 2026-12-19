#ifndef SDSTUB_SPI_H
#define SDSTUB_SPI_H

// See pico/stdlib.h here.

#include <stddef.h>
#include <stdint.h>

#define SPI_CPOL_0 0
#define SPI_CPHA_0 0
#define SPI_MSB_FIRST 1

int spi_write_read_blocking(int spi, const uint8_t *src, uint8_t *dst, size_t n);
int spi_write_blocking(int spi, const uint8_t *src, size_t n);
int spi_read_blocking(int spi, uint8_t tx, uint8_t *dst, size_t n);
static inline void spi_init(int spi, unsigned hz) { (void)spi, (void)hz; }
static inline void spi_set_baudrate(int spi, unsigned hz) { (void)spi, (void)hz; }
static inline void spi_set_format(int spi, int bits, int pol, int pha, int order) {
	(void)spi, (void)bits, (void)pol, (void)pha, (void)order;
}

#endif
