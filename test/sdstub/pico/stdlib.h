#ifndef SDSTUB_STDLIB_H
#define SDSTUB_STDLIB_H

// What src/storage/sdcard.c takes from the pico-sdk, for test_sdcard.c: its
// card is at the other end of the SPI, its clock counts the bytes sent.

#include <stdbool.h>
#include <stdint.h>

typedef uint64_t absolute_time_t;

absolute_time_t make_timeout_time_ms(uint32_t ms);
bool time_reached(absolute_time_t t);
void busy_wait_ms(uint32_t ms);

#define GPIO_FUNC_SPI 1
#define GPIO_OUT 1

void gpio_put(unsigned pin, bool value);
static inline void gpio_init(unsigned pin) { (void)pin; }
static inline void gpio_set_dir(unsigned pin, int dir) { (void)pin, (void)dir; }
static inline void gpio_pull_up(unsigned pin) { (void)pin; }
static inline void gpio_set_function(unsigned pin, int f) { (void)pin, (void)f; }

#endif
