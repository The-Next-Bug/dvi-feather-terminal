/*
 * z80pack platform functions for the terminal's Z80 machine: time and
 * waiting go through machine.c, which also ends the CPU's runs there
 * (runner.h paces them: z80pack's own speed limit, f_value, is off).
 */

#ifndef SIMPORT_INC
#define SIMPORT_INC

#include <stdint.h>

#include "sim.h"
#include "simdefs.h"

extern uint64_t machine_clock_us(void);
extern void machine_halt_wait(void);

static inline uint64_t get_clock_us(void) { return machine_clock_us(); }
static inline void sleep_for_us(unsigned long time) { UNUSED(time); } /* the speed limit's */
/* Only HALT waits in milliseconds (without a front panel). */
static inline void sleep_for_ms(unsigned time) { UNUSED(time); machine_halt_wait(); }

#endif /* !SIMPORT_INC */
