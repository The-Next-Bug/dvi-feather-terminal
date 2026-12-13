#ifndef TRS80_H
#define TRS80_H

// A TRS-80 Model 4 (bd k3o; docs/ideas/trs80.md), which starts in its Model
// III mode: z80pack's Z80 core, run by the runner. One machine, as the
// core's state is globals; a program links this library or dvt_machine,
// never both.
//
// Portable C, host-tested (test_trs80).

#include <stdint.h>

#define TRS80_ROM_SIZE 0x3800u

typedef struct {
	uint64_t (*clock_us)(void); // the platform's clock
	uint8_t *rom;    // TRS80_ROM_SIZE bytes
	uint8_t *ram;    // ram_kb KB
	unsigned ram_kb; // 64 or 128
} trs80_config_t;

// Switch it on: the ROM is loaded. The memory stays the machine's.
void trs80_start(const trs80_config_t *config);

// The reset button: the RAM stays. Between runs, as all of these.
void trs80_reset(void);

// As from power-on: the RAM cleared.
void trs80_cold_boot(void);

// Run what is due, for at most about max_us; never waits.
void trs80_run(uint32_t max_us);

#endif
